//! C boundary. All mutations require the current generation and, for
//! gestures, the exact phase. Only PRESS can disclose a ticket.
use super::*;
use crate::{Handle, Session, with_epoch};

pub(crate) const STATE: u32 = 1;
pub(crate) const ENABLE: u32 = 2;
pub(crate) const FIXTURE: u32 = 3;
pub(crate) const CANCEL: u32 = 4;
pub(crate) const PRESS: u32 = 5;

pub(crate) const CROSS: u32 = 1;
pub(crate) const BUBBLE: u32 = 2;
pub(crate) const RHYTHM: u32 = 4;

pub(crate) const PHASE_IDLE: u32 = 0;
pub(crate) const PHASE_BUBBLE_OFFER: u32 = 1;
pub(crate) const PHASE_BUBBLE_HELD: u32 = 2;
pub(crate) const PHASE_BUBBLE_LIFT: u32 = 3;
pub(crate) const PHASE_BUBBLE_POP: u32 = 4;
pub(crate) const PHASE_RHYTHM_DEMO: u32 = 5;
pub(crate) const PHASE_RHYTHM_OFFER: u32 = 6;
pub(crate) const PHASE_RHYTHM_HELD: u32 = 7;
pub(crate) const PHASE_RHYTHM_LISTEN: u32 = 8;
pub(crate) const PHASE_RHYTHM_REPLY: u32 = 9;

#[repr(C)]
#[derive(Default, Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) struct PvCompanionState {
    pub token: u64,
    pub ticket: u64,
    pub phase: u32,
    pub enabled: u32,
    pub left_ms: u32,
    pub count: u32,
}

impl Pet {
    fn companion_state(&self) -> PvCompanionState {
        let mut state = PvCompanionState {
            enabled: self.companion.enabled,
            phase: PHASE_IDLE,
            ..Default::default()
        };
        if let Some(round) = self.companion.round {
            state.token = round.token;
            state.left_ms = (round.end - self.now) as u32;
            (state.phase, state.count) = round.phase(self.now);
        }
        state
    }
}

impl Session {
    fn companion_command(
        &mut self,
        token: u64,
        op: u32,
        arg: u32,
        press: Option<(&PvFrameEx, f64, f64)>,
    ) -> Result<PvCompanionState, i32> {
        if op == STATE {
            return Ok(self
                .pet
                .as_ref()
                .map(Pet::companion_state)
                .unwrap_or_default());
        }
        if self.host.exited()
            || (op == ENABLE && !self.store.is_single())
            || (op == FIXTURE && !self.store.is_preview())
            || (op == PRESS && self.pending_touch())
        {
            return Err(REJECTED);
        }
        let pet = self.pet.as_mut().ok_or(REJECTED)?;
        let mut ticket = 0;
        if matches!(op, ENABLE | FIXTURE) {
            if pet.companion.opted_in {
                return Err(REJECTED);
            }
            let enabled = pet.verified_abilities(arg);
            pet.companion.opted_in = true;
            pet.companion.enabled = enabled;
            if enabled & (BUBBLE | RHYTHM) != 0 {
                pet.routine.enable_ground_play(pet.now);
            }
        } else {
            let round = pet
                .companion
                .round
                .filter(|r| r.token == token)
                .ok_or(REJECTED)?;
            if let Some((displayed, u, v)) = press {
                ticket = next_token().ok_or(INTERNAL)?;
                pet.join(displayed, arg, u, v, ticket)?;
                // No valid ticket was pending. Reclaim a slot in the same
                // pool, including an expired press awaiting a stale up.
                self.tickets[0] = Some(crate::api::Ticket::companion(pet, ticket));
            } else {
                let old = round.ticket.is_none().then(|| pet.display());
                pet.end_companion();
                if let Some(frame) = old {
                    pet.remember_frame(frame);
                }
            }
        }
        Ok(PvCompanionState {
            ticket,
            ..pet.companion_state()
        })
    }
}

#[unsafe(no_mangle)]
pub(crate) extern "C" fn pv_companion_api_version() -> u32 {
    1
}

#[unsafe(no_mangle)]
pub(crate) unsafe extern "C" fn pv_companion(
    ctx: Handle,
    epoch: u64,
    token: u64,
    op: u32,
    arg: u32,
    displayed: *const PvFrameEx,
    u: f64,
    v: f64,
    out: *mut PvCompanionState,
) -> i32 {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(PvCompanionState::default()) };
    if !(STATE..=PRESS).contains(&op)
        || (token != 0) != matches!(op, CANCEL | PRESS)
        || (matches!(op, ENABLE | FIXTURE) && arg & !(CROSS | BUBBLE | RHYTHM) != 0)
        || (matches!(op, STATE | CANCEL) && arg != 0)
        || (op != PRESS && (!displayed.is_null() || u != 0. || v != 0.))
        || (op == PRESS
            && (displayed.is_null() || !(0.0..1.0).contains(&u) || !(0.0..1.0).contains(&v)))
    {
        return INVALID;
    }
    with_epoch(ctx, epoch, |session| {
        // SAFETY: PRESS borrows the caller's initialized displayed frame
        // for this call only. Other operations require a null pointer.
        let press = unsafe { displayed.as_ref() }.map(|frame| (frame, u, v));
        match session.companion_command(token, op, arg, press) {
            Ok(state) => {
                unsafe { out.write(state) };
                0
            }
            Err(code) => code,
        }
    })
}
