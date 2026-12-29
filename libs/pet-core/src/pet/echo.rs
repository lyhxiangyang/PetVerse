//! Session-local drum panel. Only step advances the clock. The input API
//! and renderer share the same absolute beat boundaries, even after a stall.
use super::{Cue, Event, Mode, Pet, Transition};
use crate::{Handle, INTERNAL, INVALID, REJECTED, Session, api::next_token, with_epoch};

pub(crate) const OPEN: u32 = 1;
pub(crate) const TAP: u32 = 2;
pub(crate) const CLOSE: u32 = 3;
pub(crate) const STATE: u32 = 4;

pub(crate) const LISTENING: u32 = 1;
pub(crate) const PAUSING: u32 = 2;
pub(crate) const REPLAYING: u32 = 3;
pub(crate) const READY: u32 = 4;

pub(crate) const AVAILABLE: u32 = 1;
pub(crate) const CAN_OPEN: u32 = 2;
pub(crate) const CAN_TAP: u32 = 4;
pub(crate) const REDUCED: u32 = 8;

const IDLE: u64 = 12_000;
const MIN: u64 = 180;
const MAX: u64 = 1_500;

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub(crate) struct PvEchoState {
    pub token: u64,
    pub phase: u32,
    pub input_count: u32,
    pub replay_count: u32,
    pub flags: u32,
}

#[derive(Clone, Copy)]
enum Round {
    Listening,
    First(u64),
    Second { last: u64, gap: u64 },
    Reply([u64; 3]),
    Ready,
}

pub(super) struct Echo {
    token: u64,
    idle_at: u64,
    round: Round,
}

impl Echo {
    fn tap(&mut self, now: u64) -> bool {
        self.round = match self.round {
            Round::Listening | Round::Ready => Round::First(now),
            Round::First(last) | Round::Second { last, .. } if now - last < MIN => return true,
            Round::First(last) => Round::Second {
                last: now,
                gap: now - last,
            },
            Round::Second { last, gap } => {
                let first = now + 300;
                Round::Reply([first, first + gap, first + gap + (now - last)])
            }
            Round::Reply(_) => return false,
        };
        self.idle_at = now + IDLE;
        true
    }

    pub(super) fn deadline(&self, now: u64) -> u64 {
        match self.round {
            Round::First(last) | Round::Second { last, .. } => last + MAX + 1,
            Round::Reply(beats) => beats
                .into_iter()
                .find(|&t| t > now)
                .unwrap_or(beats[2] + MIN),
            Round::Ready | Round::Listening => self.idle_at,
        }
    }

    fn state(&self, now: u64, flags: u32) -> PvEchoState {
        let (phase, input_count, replay_count) = match self.round {
            Round::Listening => (LISTENING, 0, 0),
            Round::First(_) => (LISTENING, 1, 0),
            Round::Second { .. } => (LISTENING, 2, 0),
            Round::Reply(beats) => {
                let count = beats.partition_point(|&t| t <= now) as u32;
                (if count == 0 { PAUSING } else { REPLAYING }, 3, count)
            }
            Round::Ready => (READY, 3, 3),
        };
        let flags = if matches!(phase, LISTENING | READY) {
            flags | CAN_TAP
        } else {
            flags
        };
        PvEchoState {
            token: self.token,
            phase,
            input_count,
            replay_count,
            flags,
        }
    }
}

impl Pet {
    fn can_open_echo(&self) -> bool {
        self.echo.is_none()
            && self.area.valid()
            && self.area.right - self.area.left >= self.size()
            && self.area.bottom - self.area.top >= self.size()
            && !self.silent
            && !self.profile.prefs.paused
            && !self.chat
            && !self.speaking
            && matches!(self.mode, Mode::Still(_) | Mode::Hover { .. })
    }

    fn open_echo(&mut self, token: u64) {
        self.interrupt();
        self.hovering = false;
        self.routine.face_front();
        self.begin(Mode::Still(Event::Front), Transition::default());
        self.echo = Some(Echo {
            token,
            round: Round::Listening,
            idle_at: self.now + IDLE,
        });
    }

    // Do not interrupt here. A press against the panel's last visible pet
    // frame may still be waiting for its single/double-click decision.
    pub(super) fn close_echo(&mut self) {
        if self.echo.take().is_some() {
            self.routine.rest(self.now);
        }
    }

    pub(super) fn advance_echo(&mut self) {
        let Some(echo) = &mut self.echo else { return };
        match echo.round {
            Round::First(last) | Round::Second { last, .. } if self.now - last > MAX => {
                echo.round = Round::Listening;
            }
            Round::Reply(beats) if self.now >= beats[2] + MIN => {
                echo.round = Round::Ready;
                echo.idle_at = self.now + IDLE;
            }
            _ if self.now >= echo.idle_at => self.close_echo(),
            _ => (),
        }
    }

    pub(super) fn echo_cue(&self) -> Option<Cue> {
        let echo = self.echo.as_ref()?;
        if self.profile.prefs.reduced {
            return None;
        }
        let Round::Reply(beats) = echo.round else {
            return None;
        };
        let index = beats.partition_point(|&t| t <= self.now).checked_sub(1)?;
        // The last frame is the resting rebound, held up to the next beat.
        let event = [Event::EchoFirst, Event::EchoSecond, Event::EchoThird][index];
        Some(Cue {
            event,
            start: beats[index],
            end: echo.deadline(self.now),
        })
    }
}

impl Session {
    fn echo_state(&self) -> PvEchoState {
        let mut flags = 0;
        if self.pack.binding(Event::EchoFirst).is_some() {
            flags |= AVAILABLE;
        }
        if let Some(p) = &self.pet {
            if p.profile.prefs.reduced {
                flags |= REDUCED;
            }
            if let Some(echo) = &p.echo {
                return echo.state(p.now, flags);
            }
            if flags & AVAILABLE != 0 && p.can_open_echo() && !self.pending_touch() {
                flags |= CAN_OPEN;
            }
        }
        PvEchoState {
            flags,
            ..PvEchoState::default()
        }
    }

    fn echo_command(&mut self, token: u64, op: u32) -> Result<PvEchoState, i32> {
        match op {
            STATE => (),
            OPEN if self.echo_state().flags & CAN_OPEN != 0 => {
                let token = next_token().ok_or(INTERNAL)?;
                self.pet.as_mut().ok_or(REJECTED)?.open_echo(token);
                self.check_speech();
            }
            TAP | CLOSE => {
                let p = self.pet.as_mut().ok_or(REJECTED)?;
                let echo = p
                    .echo
                    .as_mut()
                    .filter(|e| e.token == token)
                    .ok_or(REJECTED)?;
                if op == CLOSE {
                    p.close_echo();
                } else if !echo.tap(p.now) {
                    return Err(REJECTED);
                }
            }
            _ => return Err(REJECTED),
        }
        Ok(self.echo_state())
    }
}

#[unsafe(no_mangle)]
pub(crate) extern "C" fn pv_echo_api_version() -> u32 {
    1
}

#[unsafe(no_mangle)]
pub(crate) unsafe extern "C" fn pv_echo(
    ctx: Handle,
    epoch: u64,
    token: u64,
    op: u32,
    out: *mut PvEchoState,
) -> i32 {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(PvEchoState::default()) };
    if !matches!(op, OPEN | TAP | CLOSE | STATE) || (token == 0) != matches!(op, OPEN | STATE) {
        return INVALID;
    }
    with_epoch(ctx, epoch, |s| match s.echo_command(token, op) {
        Ok(state) => {
            unsafe { out.write(state) };
            0
        }
        Err(code) => code,
    })
}

#[unsafe(no_mangle)]
pub(crate) extern "C" fn pv_play_reset(ctx: Handle, epoch: u64) -> i32 {
    with_epoch(ctx, epoch, |s| {
        if let Some(p) = &mut s.pet {
            p.pause_scene();
            p.cancel_play();
            p.ride.skip = true;
        }
        0
    })
}
