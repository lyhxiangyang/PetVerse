//! Shared, offline behaviour and storage for the native PetVerse clients.

mod action;
mod api;
mod flags;
mod life;
mod pack;
mod pet;
mod physics;
mod proactive;
mod routine;
mod store;
#[cfg(test)]
mod tests;
mod transition;
mod windows;

use std::ffi::{CStr, c_char, c_void};
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::ptr;

use action::Event;
use api::Ticket;
use pack::Pack;
use pet::Pet;
use physics::Bounds;
use std::sync::Arc;
use store::{Store, nickname};
use windows::{MAX_WINDOWS, PvWindow, Windows};

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
struct PvFrame {
    x: f64,
    y: f64,
    size: f64,
    action: u32,
    tile: u32,
    facing_left: u32,
    next_ms: u32,
    mood: u32,
    adopted: u32,
    paused: u32,
    reduced: u32,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
struct PvFrameEx {
    base: PvFrame,
    physical: u32,
    clip: u32,
    flags: u32,
    zone_set: u32,
}

struct Session {
    pack: Arc<Pack>,
    tickets: [Option<Ticket>; 2],
    store: Store,
    pet: Option<Pet>,
    area: Option<Bounds>,
    pending_windows: Windows,
    host: life::Host,
    proactive: proactive::Proactive,
}

impl Session {
    fn open(path: &str) -> Option<Self> {
        Self::with_pack(path, pack::bundled()?)
    }

    fn with_pack(path: &str, pack: Arc<Pack>) -> Option<Self> {
        if path.trim().is_empty() {
            return None;
        }
        let store = Store::open(path).ok()?;
        let pet = store
            .load_with_life()
            .ok()?
            .map(|(p, life)| Pet::restore(p, life, None, false, pack.clone()));
        let proactive = proactive::Proactive::load(&store, pet.as_ref());
        Some(Self {
            proactive,
            store,
            pet,
            area: None,
            pending_windows: Windows::new(pack.info),
            pack,
            tickets: [None; 2],
            host: life::Host::default(),
        })
    }

    fn step(&mut self, ms: u32) -> PvFrameEx {
        if let Some(pet) = &mut self.pet {
            pet.advance(ms);
            if ms != 0 && !pet.silent {
                self.host.checkpoint(pet, &mut self.store);
                if self.proactive.round_active() {
                    self.check_speech();
                    return self.pet.as_ref().unwrap().display();
                }
            }
            pet.display()
        } else {
            PvFrameEx {
                base: PvFrame {
                    action: self.pack.clips[self.pack.key(Event::Stand)].code,
                    size: 96.,
                    ..PvFrame::default()
                },
                physical: u32::MAX,
                clip: u32::MAX,
                ..PvFrameEx::default()
            }
        }
    }

    fn reward(&mut self, hit: bool) {
        let Some(pet) = self.pet.as_mut() else { return };
        let Some((mood, habit, mut life)) = pet.reward_candidate(hit) else {
            return;
        };
        life.away = false;
        if self.store.save_life(mood, habit, &life).is_ok() {
            pet.profile.mood = mood;
            pet.profile.habit = habit;
            pet.apply_record(life);
            self.host.saved(pet);
        }
    }

    fn event(&mut self, kind: u32) {
        let Some(pet) = self.pet.as_mut() else { return };
        if pet.silent && !matches!(kind, 5..=10 | 12 | 15) {
            return;
        }
        match kind {
            1 | 28..=31 => {
                let hit = kind == 1 && pet.accepting().is_some();
                let accepted = if kind == 1 {
                    pet.pat()
                } else {
                    let gestures = [Event::Face, Event::Belly, Event::Wing, Event::Paw];
                    pet.touch(gestures[kind as usize - 28])
                };
                if accepted {
                    pet.interrupt();
                    self.reward(hit);
                    self.contact(true);
                }
            }
            2..=4 => {
                if pet.gesture([Event::Walk, Event::Front, Event::Stand][kind as usize - 2])
                    && kind == 2
                {
                    self.contact(false);
                }
            }
            5..=10 => {
                let mut prefs = pet.profile.prefs;
                match kind {
                    5 | 6 => prefs.paused = kind == 5,
                    7 | 8 => prefs.size = if kind == 7 { 96 } else { 104 },
                    _ => prefs.reduced = kind == 9,
                }
                if prefs != pet.profile.prefs && self.store.set_preferences(prefs) {
                    pet.preferences(prefs);
                    if matches!(kind, 5 | 6) {
                        self.proactive.reset(pet);
                    }
                }
            }
            11 | 12 if pet.chat != (kind == 11) => {
                pet.chat(kind == 11);
                self.contact(kind == 11);
            }
            13 => pet.recover(),
            14 | 15 => pet.hover(kind == 14),
            16 => {
                if pet.gesture(Event::Run) {
                    self.contact(false);
                }
            }
            21..=26 => {
                if pet.legacy(kind) {
                    self.contact(false);
                }
            }
            _ => (),
        }
        self.check_speech();
    }
}

// C callers own all argument storage and serialize calls on each live handle.
// A non-null string must be readable through its NUL. A non-null output must
// be writable for the declared capacity. No borrowed pointer escapes a call.
type Handle = *mut c_void;

fn guard<T>(fallback: T, run: impl FnOnce() -> T) -> T {
    catch_unwind(AssertUnwindSafe(run)).unwrap_or(fallback)
}

fn with_session<T>(ctx: Handle, fallback: T, run: impl FnOnce(&mut Session) -> T) -> T {
    // SAFETY: The C session is exclusively borrowed until the call returns.
    let Some(session) = (unsafe { ctx.cast::<Session>().as_mut() }) else {
        return fallback;
    };
    guard(fallback, || run(session))
}

unsafe fn input<'a>(s: *const c_char) -> Option<&'a str> {
    if s.is_null() {
        return None;
    }
    unsafe { CStr::from_ptr(s) }.to_str().ok()
}

unsafe fn output(s: &str, buf: *mut c_char, capacity: u32) -> u32 {
    if buf.is_null() || capacity == 0 {
        return 0;
    }
    if s.len() >= capacity as usize {
        unsafe { buf.write(0) };
        return 0;
    }
    unsafe {
        ptr::copy_nonoverlapping(s.as_ptr(), buf.cast(), s.len());
        buf.add(s.len()).write(0);
    }
    s.len() as u32
}

#[unsafe(no_mangle)]
extern "C" fn pv_version() -> u32 {
    1
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_open(path: *const c_char) -> Handle {
    guard(ptr::null_mut(), || {
        let session = unsafe { input(path) }.and_then(Session::open);
        session.map_or(ptr::null_mut(), |s| Box::into_raw(Box::new(s)).cast())
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_close(ctx: Handle) {
    if !ctx.is_null() {
        guard((), || drop(unsafe { Box::from_raw(ctx.cast::<Session>()) }));
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_adopt(ctx: Handle, name: *const c_char) -> i32 {
    with_session(ctx, -1, |s| {
        let Some(name) =
            unsafe { input(name) }.and_then(|n| nickname(n, Some(s.pack.default_name())))
        else {
            return -1;
        };
        if s.pet.is_some() || s.host.silent() {
            return -1;
        }
        let Ok((profile, life)) = s.store.adopt_with_life(name, s.host.clock) else {
            return -1;
        };
        let mut pet = Pet::restore(profile, life, s.area, true, s.pack.clone());
        pet.set_windows(std::mem::replace(
            &mut s.pending_windows,
            Windows::new(s.pack.info),
        ));
        s.pet = Some(pet);
        s.proactive = proactive::Proactive::load(&s.store, s.pet.as_ref());
        s.speech_sync(false, false);
        0
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_rename(ctx: Handle, name: *const c_char) -> i32 {
    with_session(ctx, -1, |s| {
        let Some(name) = unsafe { input(name) }.and_then(|n| nickname(n, None)) else {
            return -1;
        };
        let Some(pet) = s.pet.as_mut() else { return -1 };
        if !s.store.rename(name) {
            return -1;
        }
        pet.profile.name = name.to_owned();
        0
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_name(ctx: Handle, buf: *mut c_char, capacity: u32) -> u32 {
    with_session(ctx, 0, |s| {
        let name = s.pet.as_ref().map_or("", |p| &p.profile.name);
        unsafe { output(name, buf, capacity) }
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_bounds(ctx: Handle, left: f64, top: f64, right: f64, bottom: f64) {
    with_session(ctx, (), |s| {
        let area = Bounds {
            left,
            top,
            right,
            bottom,
        };
        if area.valid() {
            s.area = Some(area);
            if let Some(p) = &mut s.pet {
                p.bounds(area);
                s.check_speech();
            }
        }
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_windows(ctx: Handle, windows: *const PvWindow, count: u32) {
    with_session(ctx, (), |s| {
        let snapshot = if windows.is_null() || count == 0 {
            &[]
        } else {
            // SAFETY: Caller provides this many initialized rectangles for
            // the duration of the call. The session keeps only owned copies.
            unsafe { std::slice::from_raw_parts(windows, (count as usize).min(MAX_WINDOWS)) }
        };
        if let Some(p) = &mut s.pet {
            p.windows(snapshot);
            s.check_speech();
        } else {
            s.pending_windows.update(snapshot);
        }
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_support(ctx: Handle) -> u64 {
    with_session(ctx, 0, |s| s.pet.as_ref().map_or(0, Pet::support))
}

#[unsafe(no_mangle)]
extern "C" fn pv_pointer(_ctx: Handle, _x: f64, _y: f64, _valid: u32) {}

#[unsafe(no_mangle)]
extern "C" fn pv_pointer_delay(_ctx: Handle) -> u32 {
    0
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_drag(ctx: Handle, x: f64, y: f64) {
    with_session(ctx, (), |s| {
        if let Some(p) = &mut s.pet {
            p.drag(x, y);
            s.check_speech();
        }
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_release(ctx: Handle, vx: f64) {
    with_session(ctx, (), |s| {
        if let Some(p) = &mut s.pet {
            p.release(vx)
        }
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_release_2d(ctx: Handle, vx: f64, vy: f64) {
    with_session(ctx, (), |s| {
        if let Some(p) = &mut s.pet {
            p.release_2d(vx, vy)
        }
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_event(ctx: Handle, kind: u32) {
    with_session(ctx, (), |s| s.event(kind))
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_reply(ctx: Handle, category: u32, buf: *mut c_char, capacity: u32) -> u32 {
    let mut ignored = 0;
    unsafe { pv_reply_ex(ctx, category, buf, capacity, &mut ignored) }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_reply_ex(
    ctx: Handle,
    category: u32,
    buf: *mut c_char,
    capacity: u32,
    bubble_out: *mut u32,
) -> u32 {
    if bubble_out.is_null() {
        return 0;
    }
    with_session(ctx, 0, |s| {
        let Some(pet) = s.pet.as_mut() else { return 0 };
        if pet.silent {
            return 0;
        }
        let index = category as usize;
        let Some(variants) = s.pack.replies.get(index) else {
            return 0;
        };
        let line = &variants[pet.replies[index]];
        let text = line.text.replace("{name}", &pet.profile.name);
        let bytes = unsafe { output(&text, buf, capacity) };
        if bytes > 0 {
            pet.replies[index] = (pet.replies[index] + 1) % variants.len();
            pet.reply(line.motion);
            unsafe { bubble_out.write(line.bubble as u32) };
            if pet.chat {
                s.contact(true);
            } else {
                s.check_speech();
            }
        }
        bytes
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_step(ctx: Handle, elapsed_ms: u32, out: *mut PvFrame) -> i32 {
    if out.is_null() {
        return -1;
    }
    with_session(ctx, -1, |s| {
        let frame = s.step(elapsed_ms).base;
        unsafe { out.write(frame) };
        0
    })
}
