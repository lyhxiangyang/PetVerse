//! The C pack handle owns a single Arc. Each session clones it exactly once
//! at open. The caller owns the bytes only for the duration of create().
use super::*;
use crate::pack::{PvPackInfo, Touch};
use crate::session::error_code;
use crate::store::{Identity, InstanceId, Mode};
use std::sync::atomic::{AtomicU64, Ordering};

type PackHandle = *mut Arc<Pack>;
pub(super) const INVALID: i32 = -1;
pub(super) const REJECTED: i32 = -7;
pub(super) const INTERNAL: i32 = -8;
pub(super) const STORAGE: i32 = -9;
pub(super) const STALE: i32 = -14;
pub(super) const LOCAL: u32 = 1;
pub(super) const PREVIEW: u32 = 2;
pub(super) const SINGLE: u32 = 3;
const BUFFER_TOO_SMALL: i32 = -10;

#[unsafe(no_mangle)]
extern "C" fn pv_pack_api_version() -> u32 {
    6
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
pub(super) unsafe extern "C" fn pv_pack_is_bundled(pack: *const Arc<Pack>) -> u32 {
    guard(0, || {
        u32::from(unsafe { pack.as_ref() }.is_some_and(|p| pack::is_bundled(p.stamp())))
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
pub(super) unsafe extern "C" fn pv_pack_text(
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
pub(super) unsafe extern "C" fn pv_pack_capability(
    pack: *const Arc<Pack>,
    code: u32,
    out: *mut u32,
) -> i32 {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(0) };
    guard(INTERNAL, || {
        let (Some(pack), Some(event)) = (unsafe { pack.as_ref() }, Event::from_code(code)) else {
            return INVALID;
        };
        unsafe { out.write(pack.capability(event) as u32) };
        0
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_open_pack_ex(
    path: *const c_char,
    pack: *const Arc<Pack>,
    mode: u32,
    out: *mut Handle,
) -> i32 {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(ptr::null_mut()) };
    guard(INTERNAL, || {
        let (Some(path), Some(pack)) = (unsafe { input(path) }, unsafe { pack.as_ref() }) else {
            return INVALID;
        };
        let mode = match mode {
            LOCAL => Mode::Local,
            PREVIEW => Mode::Preview,
            SINGLE => Mode::Single,
            _ => return INVALID,
        };
        match Session::with_pack(path, pack.clone(), mode) {
            Ok(session) => {
                unsafe { out.write(Box::into_raw(Box::new(session)).cast()) };
                0
            }
            Err(code) => code,
        }
    })
}

#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) struct PvIdentity {
    pub epoch: u64,
    pub pack_id: [u8; 37],
    pub instance_id: [u8; 37],
    pub reserved: [u8; 6],
}

impl Default for PvIdentity {
    fn default() -> Self {
        Self {
            epoch: 0,
            pack_id: [0; 37],
            instance_id: [0; 37],
            reserved: [0; 6],
        }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub(crate) struct PvInstanceRow {
    pub adopted_at: i64,
    pub flags: u32,
    pub pack_id: [u8; 37],
    pub instance_id: [u8; 37],
    pub nickname: [u8; 97],
    pub reserved: u8,
}

// Validated UUIDs have 36 bytes, and 24 Unicode scalar values occupy at most
// 96 bytes. Always overwrite the entire destination including the unused tail.
fn field<const N: usize>(s: &str) -> [u8; N] {
    let mut bytes = [0; N];
    assert!(s.len() < N);
    bytes[..s.len()].copy_from_slice(s.as_bytes());
    bytes
}

impl From<Identity> for PvIdentity {
    fn from(id: Identity) -> Self {
        Self {
            epoch: id.epoch,
            pack_id: field(id.pack_id.as_str()),
            instance_id: id.instance_id.map_or([0; 37], |i| field(i.as_str())),
            reserved: [0; 6],
        }
    }
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_local_identity(
    path: *const c_char,
    out: *mut PvIdentity,
) -> i32 {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(PvIdentity::default()) };
    guard(INTERNAL, || {
        let Some(path) = (unsafe { input(path) }) else {
            return INVALID;
        };
        match Store::local_identity(path) {
            Ok(Some(id)) => unsafe { out.write(id.into()) },
            Ok(None) => (),
            Err(error) => return error_code(error),
        }
        0
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_identity(ctx: Handle, out: *mut PvIdentity) -> i32 {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(PvIdentity::default()) };
    if ctx.is_null() {
        return INVALID;
    }
    with_session(ctx, INTERNAL, |s| {
        unsafe { out.write(s.store.identity().into()) };
        0
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_list_instances(
    ctx: Handle,
    rows: *mut PvInstanceRow,
    capacity: u32,
    count: *mut u32,
) -> i32 {
    if count.is_null() {
        return INVALID;
    }
    unsafe { count.write(0) };
    if ctx.is_null() || (rows.is_null() && capacity != 0) {
        return INVALID;
    }
    with_session(ctx, INTERNAL, |s| {
        let items = match s.store.roster() {
            Ok(items) => items,
            Err(err) => return error_code(err),
        };
        let Ok(len) = u32::try_from(items.len()) else {
            return -4;
        };
        unsafe { count.write(len) };
        if rows.is_null() {
            return 0;
        }
        if capacity < len {
            return BUFFER_TOO_SMALL;
        }
        for (index, item) in items.iter().enumerate() {
            let row = PvInstanceRow {
                adopted_at: item.adopted_at,
                flags: u32::from(item.active),
                pack_id: field(item.pack_id.as_str()),
                instance_id: field(item.instance_id.as_str()),
                nickname: field(&item.name),
                reserved: 0,
            };
            // SAFETY: capacity counts caller-owned, non-overlapping whole rows.
            unsafe { rows.add(index).write(row) };
        }
        0
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_adopt_new(
    ctx: Handle,
    epoch: u64,
    pack: *const Arc<Pack>,
    name: *const c_char,
) -> i32 {
    with_epoch(ctx, epoch, |s| {
        let Some(pack) = (unsafe { pack.as_ref() }) else {
            return INVALID;
        };
        let Some(name) =
            (unsafe { input(name) }).and_then(|n| nickname(n, Some(pack.default_name())))
        else {
            return INVALID;
        };
        s.change(pack.clone(), Change::New(name))
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_select_instance(
    ctx: Handle,
    epoch: u64,
    pack: *const Arc<Pack>,
    id: *const c_char,
) -> i32 {
    with_epoch(ctx, epoch, |s| {
        let Some(pack) = (unsafe { pack.as_ref() }) else {
            return INVALID;
        };
        let Some(id) = (unsafe { input(id) }).and_then(InstanceId::parse) else {
            return INVALID;
        };
        s.change(pack.clone(), Change::Select(id))
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_step_v2(ctx: Handle, elapsed: u32, out: *mut PvFrameEx) -> i32 {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(PvFrameEx::default()) };
    if ctx.is_null() {
        return INVALID;
    }
    with_session(ctx, INTERNAL, |s| {
        unsafe { out.write(s.step(elapsed)) };
        0
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_perform(ctx: Handle, epoch: u64, index: u32) -> i32 {
    with_epoch(ctx, epoch, |s| {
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

enum Press {
    Body(f64, f64),
    Pat,
    Accept,
}

#[derive(Clone, Copy)]
pub(super) struct Ticket {
    token: u64,
    stamp: u64,
    support: u64,
    claim: Claim,
    direct: bool,
}

#[derive(Clone, Copy)]
enum Claim {
    Ordinary(Touch),
    Companion,
}

impl Ticket {
    pub(super) fn companion(pet: &Pet, token: u64) -> Self {
        Self {
            token,
            stamp: pet.input_stamp,
            support: pet.support(),
            claim: Claim::Companion,
            direct: true,
        }
    }

    fn valid(&self, pet: &Pet) -> bool {
        self.stamp == pet.input_stamp
            && self.support == pet.support()
            && match self.claim {
                Claim::Ordinary(Touch::Accept(since)) => pet.accepting() == Some(since),
                Claim::Ordinary(_) => true,
                Claim::Companion => pet.has_companion_ticket(self.token),
            }
    }
}

// Shared namespace prevents a speech receipt from ever being a touch.
// Also used for nonpersistent input stamps. Do not wrap into a live token.
pub(super) fn next_token() -> Option<u64> {
    static SERIAL: AtomicU64 = AtomicU64::new(0x1_0001_0000);
    SERIAL
        .fetch_update(Ordering::Relaxed, Ordering::Relaxed, |n| n.checked_add(1))
        .ok()
}

impl PvFrameEx {
    pub(crate) fn matches_press(&self, displayed: &Self) -> bool {
        // Check the displayed pose, not the elapsed time or passive window
        // translation. Input stamps reject even identical frames after ABA.
        !(self.input_stamp == 0
            || self.input_stamp != displayed.input_stamp
            || displayed.reserved != 0
            || self.flags & flags::TAPPABLE == 0
            || (self.flags ^ displayed.flags) & !(flags::SCENE_DUE | flags::LEDGE_DUE) != 0
            || self.event != displayed.event
            || self.clip != displayed.clip
            || self.physical != displayed.physical
            || self.zone_set != displayed.zone_set
            || self.base.tile != displayed.base.tile
            || self.base.facing_left != displayed.base.facing_left
            || self.base.size != displayed.base.size
            || displayed.base.adopted != 1
            || self.base.paused != displayed.base.paused
            || self.base.reduced != displayed.base.reduced)
    }
}

impl Session {
    pub(super) fn pending_touch(&self) -> bool {
        self.pet
            .as_ref()
            .is_some_and(|p| self.tickets.iter().flatten().any(|t| t.valid(p)))
    }

    fn take_ticket(&mut self, token: u64) -> Option<Ticket> {
        let ticket = self
            .tickets
            .iter_mut()
            .find(|slot| slot.is_some_and(|t| t.token == token))?
            .take();
        let pressed = self.pending_touch();
        if let Some(pet) = &mut self.pet {
            pet.roam_press(pressed);
        }
        ticket
    }

    fn probe(&mut self, displayed: &PvFrameEx, press: Press) -> Option<u64> {
        let pet = self.pet.as_mut()?;
        if matches!(press, Press::Accept) && pet.accepting().is_none() {
            return None;
        }
        let direct = matches!(press, Press::Body(..));
        let f = pet.ordinary_press(displayed, direct)?;
        let touch = match press {
            Press::Accept if f.flags & flags::CAN_ACCEPT != 0 => Touch::Accept(pet.accepting()?),
            Press::Pat if f.flags & flags::CAN_PAT != 0 => {
                Touch::Pat(self.pack.binding(Event::Pat)?)
            }
            Press::Body(..) if f.flags & flags::CAN_ACCEPT != 0 => Touch::Accept(pet.accepting()?),
            Press::Body(u, v) => self.pack.touch(f.zone_set, f.base.facing_left != 0, u, v)?,
            _ => return None,
        };
        if pet.chat && matches!(touch, Touch::Part(..)) {
            return None;
        }
        let other = self.tickets.iter().flatten().any(|t| t.valid(pet));
        let slot = self
            .tickets
            .iter_mut()
            .find(|slot| slot.is_none_or(|t| !t.valid(pet)))?;
        let token = next_token()?;
        *slot = Some(Ticket {
            token,
            claim: Claim::Ordinary(touch),
            direct,
            stamp: pet.input_stamp,
            support: pet.support(),
        });
        // A miss must never cancel a reunion or change speech timing.
        pet.finish_desktop();
        pet.consume_press_frame();
        pet.chain_press(token, touch, &f, other);
        pet.roam_press(true);
        pet.hover(false);
        pet.cancel_ride();
        pet.cancel_reunion();
        self.check_speech();
        Some(token)
    }
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_probe_touch_v2(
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
    with_session(ctx, 0, |s| s.probe(frame, Press::Body(u, v)).unwrap_or(0))
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_probe_intent(
    ctx: Handle,
    displayed: *const PvFrameEx,
    intent: u32,
) -> u64 {
    let Some(frame) = (unsafe { displayed.as_ref() }) else {
        return 0;
    };
    let press = match intent {
        1 => Press::Pat,
        2 => Press::Accept,
        _ => return 0,
    };
    with_session(ctx, 0, |s| s.probe(frame, press).unwrap_or(0))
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
        if !t.valid(pet) {
            pet.cancel_chain_press(token);
            return REJECTED;
        }
        let Claim::Ordinary(touch) = t.claim else {
            match pet.commit_join() {
                Ok(true) => s.reward(true),
                Ok(false) => (),
                Err(code) => return code,
            }
            return 0;
        };
        let Some(commit) = pet.commit_ticket(touch, token) else {
            return REJECTED;
        };
        // Accessibility can accept a real offer. A menu pat has no authority
        // to grant a direct contact reward or synthesize a hit effect.
        if t.direct && !matches!(touch, Touch::Accept(_)) {
            pet.desktop_touch();
        }
        if t.direct || matches!(touch, Touch::Accept(_)) {
            if let Some(kind) = commit.reward {
                s.reward(matches!(kind, action::RewardKind::Play));
            }
            s.contact(true);
        } else {
            s.check_speech();
        }
        if t.direct { commit.effect as i32 } else { 0 }
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_cancel_touch(ctx: Handle, token: u64) {
    with_session(ctx, (), |s| {
        if s.take_ticket(token).is_some() {
            if let Some(pet) = &mut s.pet {
                pet.cancel_chain_press(token);
                pet.discard_join(token);
            }
        }
    });
}
