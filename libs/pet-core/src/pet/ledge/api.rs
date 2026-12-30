//! Serialized C entry points. Check ownership and phase before reading a
//! snapshot: an old callback may neither refresh nor revoke a newer ticket.
use super::*;
use crate::{
    Handle, Pack, Session, guard,
    windows::{MAX_WINDOWS, Windows},
    with_epoch,
};
use std::sync::Arc;

pub(crate) const STATE: u32 = 1;
pub(crate) const ENABLE: u32 = 2;
pub(crate) const FIXTURE: u32 = 3;
pub(crate) const RESET: u32 = 4;
pub(crate) const SAMPLE: u32 = 5;
pub(crate) const MISS: u32 = 6;
pub(crate) const OPEN: u32 = 7;
pub(crate) const LEFT: u32 = 8;
pub(crate) const RIGHT: u32 = 9;
pub(crate) const VERIFY: u32 = 10;
pub(crate) const AIR: u32 = 11;
pub(crate) const CANCEL: u32 = 12;

pub(crate) const PHASE_IDLE: u32 = 0;
pub(crate) const PHASE_MENU: u32 = 1;
pub(crate) const PHASE_READY: u32 = 2;
pub(crate) const PHASE_DUE: u32 = 3;
pub(crate) const PHASE_AIR: u32 = 4;
pub(crate) const PHASE_CORNER: u32 = 5;
pub(crate) const PHASE_POINT: u32 = 6;
pub(crate) const PHASE_POINT_DUE: u32 = 7;
pub(crate) const DIR_LEFT: u32 = 1;
pub(crate) const DIR_RIGHT: u32 = 2;

#[derive(Default, Clone, Copy, Debug, PartialEq, Eq)]
#[repr(C)]
pub(crate) struct PvLedgeState {
    pub token: u64,
    pub phase: u32,
    pub directions: u32,
    pub contact_ms: u32,
    pub reserved: u32,
}

impl PvLedgeState {
    fn accepts(self, token: u64, op: u32) -> Result<bool, i32> {
        if !(STATE..=CANCEL).contains(&op)
            || (op != MISS && (token == 0) != matches!(op, STATE..=SAMPLE | OPEN))
        {
            return Err(INVALID);
        }
        if matches!(op, MISS | LEFT..=CANCEL) && token != self.token {
            return Err(REJECTED);
        }
        match op {
            STATE | RESET | MISS => Ok(false),
            ENABLE | FIXTURE if self.phase == PHASE_IDLE => Ok(false),
            SAMPLE | OPEN if self.phase != PHASE_AIR => Ok(true),
            LEFT | RIGHT if self.phase == PHASE_MENU => Ok(true),
            VERIFY if matches!(self.phase, PHASE_DUE | PHASE_POINT_DUE) => Ok(true),
            VERIFY if self.phase == PHASE_CORNER => Ok(false),
            AIR if self.phase == PHASE_AIR => Ok(true),
            CANCEL if !matches!(self.phase, PHASE_IDLE | PHASE_AIR) => Ok(false),
            _ => Err(REJECTED),
        }
    }
}

impl Session {
    unsafe fn ledge_command(
        &mut self,
        token: u64,
        op: u32,
        rows: *const PvWindow,
        count: u32,
    ) -> Result<PvLedgeState, i32> {
        let state = self
            .pet
            .as_ref()
            .map_or_else(PvLedgeState::default, Pet::ledge_state);
        let sample = state.accepts(token, op)?;
        if !sample && (count != 0 || !rows.is_null()) {
            return Err(INVALID);
        }
        if op == STATE {
            return Ok(state);
        }
        if self.host.exited() || (op == ENABLE && !self.store.is_single()) {
            return Err(REJECTED);
        }
        let pressed = self.pending_touch();
        let pet = self.pet.as_mut().ok_or(REJECTED)?;
        if matches!(op, ENABLE | FIXTURE) {
            if !pet.ledge.enabled {
                pet.ledge.enabled = true;
                if pet.support.is_some() && !matches!(pet.mode, Mode::Land(_)) {
                    pet.start_visit();
                }
            }
            return Ok(state);
        }
        if !pet.ledge.enabled {
            return Err(REJECTED);
        }
        // Only hosts in isolated, explicitly injected environments may
        // choose FIXTURE. The core has no desktop source or sampling API.
        let rows = if count == 0 {
            &[][..]
        } else if count as usize >= MAX_WINDOWS || rows.is_null() {
            pet.miss();
            return Err(INVALID);
        } else {
            // SAFETY: counted initialized rows are borrowed for this call.
            let slice = unsafe { std::slice::from_raw_parts(rows, count as usize) };
            if !Windows::reliable(slice) {
                pet.miss();
                return Err(INVALID);
            }
            slice
        };
        match op {
            RESET => pet.reset_ledge(),
            CANCEL => pet.interrupt_ledge(),
            MISS => pet.miss(),
            AIR => pet.refresh_cross(rows),
            VERIFY if state.phase == PHASE_CORNER => pet.verify_corner()?,
            _ => {
                if pet.roaming_air() || pet.roam.surveying() {
                    return Err(REJECTED);
                }
                if op == OPEN {
                    pet.reset_chain();
                }
                let plans = pet.observe(rows, pressed, op);
                match op {
                    OPEN => pet.menu(plans)?,
                    LEFT | RIGHT => pet.pick(plans, op)?,
                    VERIFY => pet.launch_cross(plans)?,
                    SAMPLE => (),
                    _ => return Err(REJECTED),
                }
            }
        }
        Ok(pet.ledge_state())
    }
}

#[unsafe(no_mangle)]
pub(crate) extern "C" fn pv_ledge_api_version() -> u32 {
    1
}

#[unsafe(no_mangle)]
pub(crate) unsafe extern "C" fn pv_ledge(
    ctx: Handle,
    epoch: u64,
    token: u64,
    op: u32,
    rows: *const PvWindow,
    count: u32,
    out: *mut PvLedgeState,
) -> i32 {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(PvLedgeState::default()) };
    with_epoch(ctx, epoch, |s| {
        let result = unsafe { s.ledge_command(token, op, rows, count) };
        if op != STATE && result.is_ok() {
            s.check_speech();
        }
        match result {
            Ok(state) => {
                unsafe { out.write(state) };
                0
            }
            Err(error) => error,
        }
    })
}

#[unsafe(no_mangle)]
pub(crate) unsafe extern "C" fn pv_ledge_pair(
    pack: *const Arc<Pack>,
    event: u32,
    cells: *mut u32,
) -> i32 {
    if cells.is_null() {
        return INVALID;
    }
    unsafe { cells.cast::<[u32; 2]>().write([0; 2]) };
    guard(crate::api::INTERNAL, || {
        let Some(pack) = (unsafe { pack.as_ref() }) else {
            return INVALID;
        };
        let Some(event) = Event::from_code(event).filter(|e| e.ledge()) else {
            return INVALID;
        };
        let Some(binding) = pack.binding(event) else {
            return REJECTED;
        };
        let frames = &pack.clips[binding.clip].frames;
        let pair = [
            pack.cells[frames[0] as usize],
            pack.cells[frames[1] as usize],
        ];
        unsafe { cells.cast::<[u32; 2]>().write(pair) };
        0
    })
}
