//! Serialized per-epoch hint operations. No caller-owned pointer escapes.
use super::*;
use crate::{Handle, INVALID, REJECTED, with_epoch};

pub(crate) const STATE: u32 = 0;
pub(crate) const ENABLE: u32 = 1;
pub(crate) const PRESENT: u32 = 2;
pub(crate) const DISMISS: u32 = 3;
pub(crate) const RESET: u32 = 4;

#[cfg(test)]
pub(crate) const PHASE_IDLE: u32 = 0;
pub(crate) const PHASE_READY: u32 = 1;
pub(crate) const PHASE_SHOWN: u32 = 2;

#[repr(C)]
#[derive(Default, Clone, Copy, Debug, PartialEq)]
pub(crate) struct PvChainState {
    pub token: u64,
    pub u: f64,
    pub v: f64,
    pub phase: u32,
    pub mark: u32,
    pub event: u32,
    pub left_ms: u32,
}

#[unsafe(no_mangle)]
pub(crate) extern "C" fn pv_chain_api_version() -> u32 {
    1
}

#[unsafe(no_mangle)]
pub(crate) unsafe extern "C" fn pv_chain(
    ctx: Handle,
    epoch: u64,
    token: u64,
    op: u32,
    displayed: *const PvFrameEx,
    out: *mut PvChainState,
) -> i32 {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(PvChainState::default()) };
    if op > RESET
        || (token == 0) != matches!(op, STATE | ENABLE | RESET)
        || (op == PRESENT) == displayed.is_null()
    {
        return INVALID;
    }
    with_epoch(ctx, epoch, |session| {
        if op != STATE && session.host.exited() {
            return REJECTED;
        }
        let Some(pet) = session.pet.as_mut() else {
            return if op == STATE { 0 } else { REJECTED };
        };
        match op {
            STATE => (),
            ENABLE => pet.chain.enabled = true,
            RESET => pet.reset_chain(),
            PRESENT | DISMISS => {
                let Some(state) = pet.hint().filter(|s| s.token == token) else {
                    return REJECTED;
                };
                if op == DISMISS {
                    pet.chain.stage = Stage::Dismissed;
                } else if state.phase != PHASE_READY || !pet.present(unsafe { &*displayed }) {
                    return REJECTED;
                }
            }
            _ => return INVALID,
        }
        if let Some(hint) = pet.hint() {
            unsafe { out.write(hint) };
        }
        0
    })
}
