//! The C pack handle owns a single Arc. Each session clones it exactly once
//! at open. The caller owns the bytes only for the duration of create().
use super::*;
use crate::pack::{PvPackInfo, Touch};
use std::sync::atomic::{AtomicU64, Ordering};

type PackHandle = *mut Arc<Pack>;
const INVALID: i32 = -1;
const REJECTED: i32 = -7;
const INTERNAL: i32 = -8;

#[unsafe(no_mangle)]
extern "C" fn pv_pack_api_version() -> u32 {
    1
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_pack_create(
    json: *const u8,
    len: u32,
    out: *mut PackHandle,
    info: *mut PvPackInfo,
    error: *mut c_char,
    capacity: u32,
) -> i32 {
    guard(INTERNAL, || {
        if !out.is_null() {
            unsafe { out.write(ptr::null_mut()) };
        }
        if !info.is_null() {
            unsafe { info.write(PvPackInfo::default()) };
        }
        let fail = |code, message: &str| {
            unsafe { output(message, error, capacity) };
            code
        };
        if out.is_null()
            || info.is_null()
            || json.is_null()
            || len == 0
            || (error.is_null() && capacity != 0)
        {
            return fail(INVALID, "invalid argument");
        }
        if len > 1_048_576 {
            return fail(-4, "manifest too large");
        }
        let bytes = unsafe { std::slice::from_raw_parts(json, len as usize) };
        match Pack::parse(bytes) {
            Ok(pack) => {
                let pack = Arc::new(pack);
                unsafe {
                    output("", error, capacity);
                    info.write(pack.info);
                    out.write(Box::into_raw(Box::new(pack)));
                }
                0
            }
            Err(pack::Error(code, msg)) => fail(code, msg),
        }
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_pack_close(pack: PackHandle) {
    if !pack.is_null() {
        guard((), || drop(unsafe { Box::from_raw(pack) }));
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_pack_uses_tile(pack: *const Arc<Pack>, physical: u32) -> u32 {
    guard(0, || {
        u32::from(
            unsafe { pack.as_ref() }
                .and_then(|p| p.used.get(physical as usize))
                .copied()
                .unwrap_or(false),
        )
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_pack_text(
    pack: *const Arc<Pack>,
    field: u32,
    index: u32,
    buf: *mut c_char,
    capacity: u32,
) -> u32 {
    guard(0, || {
        let text = unsafe { pack.as_ref() }
            .and_then(|p| p.text(field, index))
            .unwrap_or("");
        unsafe { output(text, buf, capacity) }
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_pack_welcome_bubble(pack: *const Arc<Pack>) -> u32 {
    guard(0, || {
        unsafe { pack.as_ref() }.map_or(0, |p| p.welcome_bubble as u32)
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_open_pack(
    path: *const c_char,
    pack: *const Arc<Pack>,
) -> Handle {
    guard(ptr::null_mut(), || {
        let (Some(path), Some(pack)) = (unsafe { input(path) }, unsafe { pack.as_ref() }) else {
            return ptr::null_mut();
        };
        Session::with_pack(path, pack.clone())
            .map_or(ptr::null_mut(), |s| Box::into_raw(Box::new(s)).cast())
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_step_ex(ctx: Handle, elapsed: u32, out: *mut PvFrameEx) -> i32 {
    if out.is_null() || ctx.is_null() {
        return INVALID;
    }
    with_session(ctx, INTERNAL, |s| {
        unsafe { out.write(s.step(elapsed)) };
        0
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_perform(ctx: Handle, index: u32) -> i32 {
    if ctx.is_null() {
        return INVALID;
    }
    with_session(ctx, INTERNAL, |s| {
        if index >= s.pack.info.menu_count {
            return INVALID;
        }
        if s.pet.as_mut().is_some_and(|p| p.perform(index as usize)) {
            s.contact(false);
            0
        } else {
            REJECTED
        }
    })
}

#[derive(Clone, Copy)]
pub(super) struct Ticket {
    token: u64,
    revision: u64,
    support: u64,
    touch: Touch,
}

// Shared namespace prevents a speech receipt from ever being a touch.
pub(super) fn next_token() -> Option<u64> {
    static SERIAL: AtomicU64 = AtomicU64::new(0x1_0001_0000);
    SERIAL
        .fetch_update(Ordering::Relaxed, Ordering::Relaxed, |n| n.checked_add(1))
        .ok()
}

impl Session {
    pub(super) fn pending_touch(&self) -> bool {
        self.pet.as_ref().is_some_and(|p| {
            self.tickets
                .iter()
                .flatten()
                .any(|t| t.revision == p.revision && t.support == p.support())
        })
    }

    fn take_ticket(&mut self, token: u64) -> Option<Ticket> {
        self.tickets
            .iter_mut()
            .find(|t| t.is_some_and(|t| t.token == token))?
            .take()
    }

    fn probe(&mut self, displayed: &PvFrameEx, u: f64, v: f64) -> Option<u64> {
        let pet = self.pet.as_mut()?;
        let f = pet.display();
        let relevant = flags::TAPPABLE
            | flags::CAN_ACCEPT
            | flags::INVITING
            | flags::TRANSITION
            | flags::IDLE
            | flags::STANDING
            | flags::HOVER_GREETING
            | flags::PAT;
        if f.flags & flags::TAPPABLE == 0
            || (displayed.flags ^ f.flags) & relevant != 0
            || displayed.clip != f.clip
            || displayed.physical != f.physical
            || displayed.zone_set != f.zone_set
            || displayed.base.tile != f.base.tile
            || displayed.base.facing_left != f.base.facing_left
            || displayed.base.size != f.base.size
            || displayed.base.adopted != 1
            || displayed.base.paused != f.base.paused
            || displayed.base.reduced != f.base.reduced
            || displayed.base.action != f.base.action
        {
            return None;
        }
        let support = pet.support();
        let revision = pet.revision;
        let slot = self
            .tickets
            .iter_mut()
            .find(|slot| slot.is_none_or(|t| t.support != support || t.revision != revision))?;
        let touch = pet.accepting().map_or_else(
            || self.pack.touch(f.zone_set, f.base.facing_left != 0, u, v),
            Touch::Accept,
        );
        // Keep even the first ticket outside legacy command and menu ranges.
        let token = next_token()?;
        *slot = Some(Ticket {
            token,
            touch,
            support,
            revision,
        });
        // A verified press ends this visit before the click is classified.
        // The native leave event, if sent immediately afterward, is idempotent.
        pet.hover(false);
        pet.cancel_reunion();
        self.check_speech();
        Some(token)
    }
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_probe_touch(
    ctx: Handle,
    displayed: *const PvFrameEx,
    u: f64,
    v: f64,
) -> u64 {
    let Some(frame) = (unsafe { displayed.as_ref() }) else {
        return 0;
    };
    if !(0.0..1.0).contains(&u) || !(0.0..1.0).contains(&v) {
        return 0;
    }
    with_session(ctx, 0, |s| s.probe(frame, u, v).unwrap_or(0))
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_commit_touch(ctx: Handle, token: u64) -> i32 {
    if ctx.is_null() || token == 0 {
        return INVALID;
    }
    with_session(ctx, INTERNAL, |s| {
        let Some(t) = s.take_ticket(token) else {
            return REJECTED;
        };
        let Some(pet) = s.pet.as_mut() else {
            return REJECTED;
        };
        if t.revision != pet.revision || t.support != pet.support() {
            return REJECTED;
        }
        let Some(pat) = pet.commit(t.touch) else {
            return REJECTED;
        };
        s.reward(matches!(t.touch, Touch::Accept(_)));
        s.contact(true);
        i32::from(pat)
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn pv_cancel_touch(ctx: Handle, token: u64) {
    with_session(ctx, (), |s| {
        s.take_ticket(token);
    });
}
