//! Serialized semantic inputs. CLOSE belongs to the whole panel. No
//! round-level operation may acquire a later round by re-reading STATE.
use super::{Bubble, Event, Panel, Pet};
use crate::{Handle, INTERNAL, INVALID, REJECTED, Session, api::next_token, with_epoch};

pub(crate) const OPEN: u32 = 1;
pub(crate) const BEGIN: u32 = 2;
pub(crate) const RELEASE: u32 = 3;
pub(crate) const FIXED: u32 = 4;
pub(crate) const WIND: u32 = 5;
pub(crate) const RESET: u32 = 6;
pub(crate) const CLOSE: u32 = 7;
pub(crate) const STATE: u32 = 8;

pub(crate) const CLOSED: u32 = 0;
pub(crate) const IDLE: u32 = 1;
pub(crate) const BLOWING: u32 = 2;
pub(crate) const WAIT_WIND: u32 = 3;
pub(crate) const LIFTING: u32 = 4;
pub(crate) const POPPING: u32 = 5;
pub(crate) const READY: u32 = 6;

pub(crate) const AVAILABLE: u32 = 1;
pub(crate) const CAN_OPEN: u32 = 2;
pub(crate) const CAN_BLOW: u32 = 4;
pub(crate) const CAN_WIND: u32 = 8;
pub(crate) const REDUCED: u32 = 16;
pub(crate) const HOLD_EXPIRED: u32 = 32;

#[repr(C)]
#[derive(Default, Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) struct PvBubbleState {
    pub token: u64,
    pub round: u32,
    pub phase: u32,
    pub size_permille: u32,
    pub flags: u32,
}

impl Session {
    fn bubble_state(&self) -> PvBubbleState {
        let mut flags = if self.pack.binding(Event::BubbleLift).is_some() {
            AVAILABLE
        } else {
            0
        };
        if let Some(p) = &self.pet {
            if p.profile.prefs.reduced {
                flags |= REDUCED;
            }
            if let Some(Panel::Bubble(b)) = &p.panel {
                return b.state(p.now, flags);
            }
            if flags & AVAILABLE != 0 && p.can_open_panel() && !self.pending_touch() {
                flags |= CAN_OPEN;
            }
        }
        PvBubbleState {
            phase: CLOSED,
            flags,
            ..PvBubbleState::default()
        }
    }

    fn bubble_command(&mut self, token: u64, round: u32, op: u32) -> Result<PvBubbleState, i32> {
        match op {
            STATE => (),
            OPEN if self.bubble_state().flags & CAN_OPEN != 0 => {
                let token = next_token().ok_or(INTERNAL)?;
                let p = self.pet.as_mut().ok_or(REJECTED)?;
                p.open_panel(Panel::Bubble(Bubble::new(token, p.now)));
                self.check_speech();
            }
            BEGIN..=CLOSE => {
                let pressed = self.pending_touch();
                let p = self.pet.as_mut().ok_or(REJECTED)?;
                p.bubble_input(token, round, op, pressed)?;
            }
            _ => return Err(REJECTED),
        }
        Ok(self.bubble_state())
    }
}

impl Pet {
    fn bubble_input(&mut self, token: u64, round: u32, op: u32, pressed: bool) -> Result<(), i32> {
        let Some(Panel::Bubble(b)) = &mut self.panel else {
            return Err(REJECTED);
        };
        if b.token != token {
            return Err(REJECTED);
        }
        if op == CLOSE {
            // A focus-loss callback may precede the pet mouse-down in the
            // same dispatch. Keep only its exact last pose for that probe.
            self.dismissed_bubble = (!pressed).then(|| self.display());
            self.close_panel();
        } else {
            if b.round != round || pressed {
                return Err(REJECTED);
            }
            b.input(op, self.now, self.profile.prefs.reduced)?;
            if op == WIND {
                self.clear_bubble_overlays();
            }
        }
        Ok(())
    }
}

#[unsafe(no_mangle)]
pub(crate) extern "C" fn pv_bubble_api_version() -> u32 {
    1
}

#[unsafe(no_mangle)]
pub(crate) unsafe extern "C" fn pv_bubble(
    ctx: Handle,
    epoch: u64,
    token: u64,
    round: u32,
    op: u32,
    out: *mut PvBubbleState,
) -> i32 {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(PvBubbleState::default()) };
    if !(OPEN..=STATE).contains(&op)
        || (token == 0) != matches!(op, OPEN | STATE)
        || (round != 0 && matches!(op, OPEN | STATE | CLOSE))
    {
        return INVALID;
    }
    with_epoch(ctx, epoch, |s| match s.bubble_command(token, round, op) {
        Ok(state) => {
            unsafe { out.write(state) };
            0
        }
        Err(error) => error,
    })
}
