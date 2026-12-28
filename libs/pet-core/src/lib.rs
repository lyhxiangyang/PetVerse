//! Shared, offline behaviour and storage for the native PetVerse clients.

mod action;
mod pet;
mod physics;
mod pointer;
mod routine;
mod store;
#[cfg(test)]
mod tests;
mod transition;
mod windows;

use std::ffi::{CStr, c_char, c_void};
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::ptr;

use action::Action;
use pet::Pet;
use physics::Bounds;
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

struct Session {
    store: Store,
    pet: Option<Pet>,
    area: Option<Bounds>,
    pending_windows: Windows,
}

impl Session {
    fn open(path: &str) -> Option<Self> {
        if path.trim().is_empty() {
            return None;
        }
        let store = Store::open(path).ok()?;
        let pet = store.load().ok()?.map(|p| Pet::new(p, None, false));
        Some(Self {
            store,
            pet,
            area: None,
            pending_windows: Windows::default(),
        })
    }

    fn event(&mut self, kind: u32) {
        let Some(pet) = self.pet.as_mut() else { return };
        match kind {
            1 | 28..=31 => {
                let accepted = if kind == 1 {
                    pet.pat()
                } else {
                    let gestures = [Action::Sneeze, Action::Roll, Action::Flutter, Action::Swat];
                    pet.touch(gestures[kind as usize - 28])
                };
                if accepted && pet.reward_due() {
                    let mood = (pet.profile.mood + 5).min(100);
                    let habit = (pet.profile.habit + 1).min(20);
                    if (mood != pet.profile.mood || habit != pet.profile.habit)
                        && self.store.reward(mood, habit)
                    {
                        pet.profile.mood = mood;
                        pet.profile.habit = habit;
                    }
                }
            }
            2..=4 => {
                pet.gesture([Action::Walk, Action::Front, Action::Stand][kind as usize - 2]);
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
                }
            }
            11 | 12 => pet.chat(kind == 11),
            13 => pet.recover(),
            14 | 15 => pet.hover(kind == 14),
            16 => {
                pet.gesture(Action::Run);
            }
            21..=26 => {
                let shows = [
                    Action::HighFive,
                    Action::Wash,
                    Action::Yawn,
                    Action::Roll,
                    Action::Flutter,
                    Action::Sneeze,
                ];
                pet.gesture(shows[kind as usize - 21]);
            }
            _ => (),
        }
    }
}

const REPLIES: [[(&str, Action); 4]; 3] = [
    [
        ("我叫{}。我的尾巴也想跟你打个招呼！", Action::Pat),
        ("嗨，给你留了个位置，挨着我的小翅膀。", Action::Front),
        ("听见啦！两只耳朵一起答的。", Action::Pat),
        ("你好呀。今天的第一颗星，咱们一起找吧。", Action::Front),
    ],
    [
        ("头顶还有一小撮毛，想让你顺一顺。", Action::Pat),
        ("挨着你坐会儿，尾巴就不乱跑啦。", Action::Front),
        ("嘘，听见呼噜声了吗？是我偷偷开的。", Action::Pat),
        ("我把爪子捂热了，分你一只。", Action::Front),
    ],
    [
        ("我以为月亮是块饼，咬了一口……月牙就有啦！", Action::Front),
        ("我给影子放了一天假。它非要跟我去玩。", Action::Front),
        ("月亮问我几斤重。我说，得先把月光抖掉。", Action::Pat),
        ("我数羊数到一半，羊说，轮到我数龙猫了。", Action::Front),
    ],
];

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
        let Some(name) = unsafe { input(name) }.and_then(|n| nickname(n, true)) else {
            return -1;
        };
        if s.pet.is_some() {
            return -1;
        }
        let Ok(profile) = s.store.adopt(name) else {
            return -1;
        };
        let mut pet = Pet::new(profile, s.area, true);
        pet.set_windows(std::mem::take(&mut s.pending_windows));
        s.pet = Some(pet);
        0
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_rename(ctx: Handle, name: *const c_char) -> i32 {
    with_session(ctx, -1, |s| {
        let Some(name) = unsafe { input(name) }.and_then(|n| nickname(n, false)) else {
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
                p.bounds(area)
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
unsafe extern "C" fn pv_pointer(ctx: Handle, x: f64, y: f64, valid: u32) {
    with_session(ctx, (), |s| {
        if let Some(pet) = &mut s.pet {
            pet.pointer(x, y, valid);
        }
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_pointer_delay(ctx: Handle) -> u32 {
    with_session(ctx, 0, |s| s.pet.as_ref().map_or(0, Pet::pointer_delay))
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_drag(ctx: Handle, x: f64, y: f64) {
    with_session(ctx, (), |s| {
        if let Some(p) = &mut s.pet {
            p.drag(x, y)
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
    with_session(ctx, 0, |s| {
        let Some(pet) = s.pet.as_mut() else { return 0 };
        let index = category as usize;
        let Some(variants) = REPLIES.get(index) else {
            return 0;
        };
        let (line, action) = variants[pet.replies[index]];
        let text = line.replace("{}", &pet.profile.name);
        let bytes = unsafe { output(&text, buf, capacity) };
        if bytes > 0 {
            pet.replies[index] = (pet.replies[index] + 1) % variants.len();
            pet.gesture(action);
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
        let frame = if let Some(p) = &mut s.pet {
            p.advance(elapsed_ms);
            p.frame()
        } else {
            PvFrame {
                action: Action::Stand as u32,
                size: 96.,
                ..PvFrame::default()
            }
        };
        unsafe { out.write(frame) };
        0
    })
}
