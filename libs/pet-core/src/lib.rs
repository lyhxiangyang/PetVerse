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
mod session;
mod speech;
mod store;
#[cfg(test)]
mod tests;
mod transition;
mod windows;

use std::ffi::{CStr, c_char, c_void};
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::ptr;

use action::Event;
use api::{INTERNAL, INVALID, REJECTED, STALE, STORAGE, Ticket};
use pack::Pack;
use pet::Pet;
use physics::Bounds;
use std::sync::Arc;
use store::{Change, Store, nickname};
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
    pub event: u32,
    pub reserved: u32,
    pub input_stamp: u64,
}

struct Session {
    epoch: u64,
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
    fn step(&mut self, ms: u32) -> PvFrameEx {
        // Handing a fresh frame to the host supersedes the synchronous
        // old-frame exception, even on a zero-time redraw.
        if let Some(pet) = &mut self.pet {
            pet.clear_withdrawn();
        }
        if ms != 0 {
            let pressed = self.pending_touch();
            if let Some(pet) = &mut self.pet {
                pet.roam_press(pressed);
                pet.advance(ms);
                if !pet.silent {
                    self.host.checkpoint(pet, &mut self.store);
                }
            }
            self.settle_trip();
            self.check_speech();
        }
        if let Some(pet) = &self.pet {
            pet.display()
        } else {
            PvFrameEx {
                base: PvFrame {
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
        self.remember_interaction(hit);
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

    // This is deliberately a closed list of host requests. In particular,
    // a semantic event, menu item or body part is never an input command.
    fn command(&mut self, kind: u32) -> i32 {
        if !(2..=16).contains(&kind) {
            return INVALID;
        }
        let Some(pet) = self.pet.as_mut() else {
            return REJECTED;
        };
        if self.host.exited() || (pet.silent && !matches!(kind, 5..=10 | 12 | 15)) {
            return REJECTED;
        }
        match kind {
            2..=4 | 16 => {
                let event = match kind {
                    2 => Event::Walk,
                    3 => Event::Front,
                    4 => Event::Stand,
                    _ => Event::Run,
                };
                if !pet.gesture(event) {
                    return REJECTED;
                }
                if matches!(event, Event::Walk | Event::Run) {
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
                if prefs != pet.profile.prefs {
                    if let Err(error) = self.store.try_set_preferences(prefs) {
                        return session::error_code(error);
                    }
                    pet.preferences(prefs);
                    if matches!(kind, 5 | 6) {
                        self.proactive.reset(pet);
                    }
                }
            }
            11 | 12 => {
                if pet.chat != (kind == 11) {
                    pet.chat(kind == 11);
                    self.contact(kind == 11);
                }
            }
            13 => pet.recover(),
            14 | 15 => pet.hover(kind == 14),
            _ => return INVALID,
        }
        self.check_speech();
        0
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

fn with_epoch(ctx: Handle, epoch: u64, run: impl FnOnce(&mut Session) -> i32) -> i32 {
    if ctx.is_null() {
        return INVALID;
    }
    with_session(
        ctx,
        INTERNAL,
        |s| {
            if epoch != s.epoch { STALE } else { run(s) }
        },
    )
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
    2
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_close(ctx: Handle) {
    if !ctx.is_null() {
        guard((), || drop(unsafe { Box::from_raw(ctx.cast::<Session>()) }));
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_adopt(ctx: Handle, name: *const c_char) -> i32 {
    with_epoch(ctx, 0, |s| {
        let pack = s.pack.clone();
        let Some(name) =
            (unsafe { input(name) }).and_then(|n| nickname(n, Some(pack.default_name())))
        else {
            return INVALID;
        };
        s.change(s.pack.clone(), Change::First(name))
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_rename(ctx: Handle, epoch: u64, name: *const c_char) -> i32 {
    with_epoch(ctx, epoch, |s| {
        let Some(name) = (unsafe { input(name) }).and_then(|n| nickname(n, None)) else {
            return INVALID;
        };
        let Some(pet) = s.pet.as_mut() else {
            return REJECTED;
        };
        if s.host.exited() {
            return REJECTED;
        }
        if let Err(error) = s.store.try_rename(name) {
            return session::error_code(error);
        }
        pet.profile.name = name.to_owned();
        0
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_name(ctx: Handle, buf: *mut c_char, capacity: u32) -> u32 {
    if !buf.is_null() && capacity != 0 {
        unsafe { buf.write(0) };
    }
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
        let pressed = s.pending_touch();
        if let Some(p) = &mut s.pet {
            p.legacy_observation(snapshot);
            if pressed {
                p.windows_during_press(snapshot);
            } else {
                p.windows(snapshot);
            }
            s.check_speech();
        } else {
            s.pending_windows.update(snapshot);
        }
    })
}

// A ground request has exactly one synchronous answer. In autonomous flight
// the host sends current geometry before advancing the simulation instead.
#[unsafe(no_mangle)]
unsafe extern "C" fn pv_roam_scene(
    ctx: Handle,
    epoch: u64,
    op: u32,
    windows: *const PvWindow,
    count: u32,
) -> i32 {
    const READY: u32 = 1;
    const BUSY: u32 = 2;
    const FRESH: u32 = 3;
    const FAILED: u32 = 4;
    with_epoch(ctx, epoch, |s| {
        if !(READY..=FAILED).contains(&op) || (op != FRESH && (!windows.is_null() || count != 0)) {
            return INVALID;
        }
        let Some(pet) = s.pet.as_mut() else {
            return REJECTED;
        };
        if s.host.exited() {
            return REJECTED;
        }
        if matches!(op, READY | BUSY) {
            pet.roam_enabled(op == READY);
            return 0;
        }
        if !pet.expects_scene() {
            return REJECTED;
        }
        // Reject malformed buffers before forming a slice. An incomplete
        // observation must also invalidate the previous predicted contact.
        let rows = if count == 0 {
            Some(&[][..])
        } else if count as usize >= MAX_WINDOWS || windows.is_null() {
            None
        } else {
            // SAFETY: The host supplies count initialized rows for this call.
            Some(unsafe { std::slice::from_raw_parts(windows, count as usize) })
                .filter(|rows| Windows::reliable(rows))
        };
        pet.scene(if op == FRESH { rows } else { None });
        s.check_speech();
        if rows.is_none() { INVALID } else { 0 }
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_support(ctx: Handle) -> u64 {
    with_session(ctx, 0, |s| s.pet.as_ref().map_or(0, Pet::support))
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
unsafe extern "C" fn pv_cancel_drag(ctx: Handle) {
    with_session(ctx, (), |s| {
        if let Some(p) = &mut s.pet {
            p.cancel_drag();
            s.check_speech();
        }
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_release_2d(ctx: Handle, vx: f64, vy: f64) {
    with_session(ctx, (), |s| {
        if let Some(p) = &mut s.pet {
            p.release_2d(vx, vy);
            s.check_speech();
        }
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_command(ctx: Handle, epoch: u64, kind: u32) -> i32 {
    with_epoch(ctx, epoch, |s| s.command(kind))
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_reply_ex(
    ctx: Handle,
    epoch: u64,
    category: u32,
    buf: *mut c_char,
    capacity: u32,
    bubble_out: *mut u32,
) -> u32 {
    if buf.is_null() || capacity == 0 {
        return 0;
    }
    unsafe { buf.write(0) };
    if bubble_out.is_null() {
        return 0;
    }
    with_session(ctx, 0, |s| {
        let Some(pet) = s.pet.as_mut() else { return 0 };
        if pet.silent || s.epoch != epoch {
            return 0;
        }
        let Some(cursor) = pet.replies.get_mut(category as usize) else {
            return 0;
        };
        let Some(line) = speech::reply(category, *cursor) else {
            return 0;
        };
        let bytes = unsafe { output(&line.text, buf, capacity) };
        if bytes > 0 {
            *cursor = (*cursor + 1) % speech::REPLIES_PER_CATEGORY;
            pet.reply(line.event);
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
