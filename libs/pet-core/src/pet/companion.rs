//! Autonomous ground play borrows a settled Front pose. Only a scheduled
//! play opportunity may open it, only the host's real touch can join it.
mod api;
mod policy;

use super::{
    Cue, Event, Mode, Pack, Pet, Support,
    echo::{self, Round as Taps},
};
use crate::{INTERNAL, INVALID, PvFrameEx, REJECTED, api::next_token, flags::CAN_PAT};
pub(crate) use api::*;

#[derive(Default)]
pub(super) struct Companion {
    opted_in: bool,
    pub(super) enabled: u32,
    budget: policy::Budget,
    round: Option<Round>,
    withdrawn: Option<(PvFrameEx, Option<Support>)>,
}

#[derive(Clone, Copy)]
enum Game {
    Bubble,
    Rhythm,
}

#[derive(Clone, Copy)]
enum Stage {
    Offer(Game),
    Held(Game),
    Bubble(Event),
    Demo([u64; 3]),
    Listen(Taps),
    Reply([u64; 3]),
}

#[derive(Clone, Copy)]
struct Round {
    token: u64,
    ticket: Option<u64>,
    stage: Stage,
    start: u64,
    end: u64,
}

impl Round {
    fn new(token: u64, now: u64, stage: Stage, duration: u64) -> Self {
        Self {
            token,
            ticket: None,
            stage,
            start: now,
            end: now + duration,
        }
    }

    fn phase(self, now: u64) -> (u32, u32) {
        match self.stage {
            Stage::Offer(Game::Bubble) => (PHASE_BUBBLE_OFFER, 0),
            Stage::Held(Game::Bubble) => (PHASE_BUBBLE_HELD, 0),
            Stage::Bubble(Event::BubbleLift) => (PHASE_BUBBLE_LIFT, 0),
            Stage::Bubble(_) => (PHASE_BUBBLE_POP, 0),
            Stage::Demo(beats) => (
                PHASE_RHYTHM_DEMO,
                beats.partition_point(|&at| at <= now) as u32,
            ),
            Stage::Offer(Game::Rhythm) => (PHASE_RHYTHM_OFFER, 0),
            Stage::Held(Game::Rhythm) => (PHASE_RHYTHM_HELD, 0),
            Stage::Listen(taps) => (
                PHASE_RHYTHM_LISTEN,
                match taps {
                    Taps::First(_) => 1,
                    Taps::Second { .. } => 2,
                    _ => 0,
                },
            ),
            Stage::Reply(beats) => (
                PHASE_RHYTHM_REPLY,
                beats.partition_point(|&at| at <= now) as u32,
            ),
        }
    }
}

impl Companion {
    pub(super) fn active(&self) -> bool {
        self.round.is_some()
    }

    pub(super) fn offering(&self) -> bool {
        self.round
            .is_some_and(|r| matches!(r.stage, Stage::Offer(_) | Stage::Demo(_)))
    }

    pub(super) fn end(&self) -> u64 {
        self.round.map_or(u64::MAX, |round| round.end)
    }

    pub(super) fn wake(&self, now: u64) -> u64 {
        match self.round.map(|r| r.stage) {
            Some(Stage::Offer(_) | Stage::Listen(_)) => now + 50,
            Some(Stage::Demo(beats) | Stage::Reply(beats)) => {
                beats.into_iter().find(|&at| at > now).unwrap_or(self.end())
            }
            _ => u64::MAX,
        }
    }

    pub(super) fn cue(&self, now: u64) -> Option<Cue> {
        let round = self.round?;
        match round.stage {
            Stage::Bubble(event) => Some(Cue {
                event,
                start: round.start,
                end: round.end,
            }),
            Stage::Demo(beats) | Stage::Reply(beats) => echo::beat_cue(beats, now, round.end),
            _ => None,
        }
    }
}

impl Pet {
    pub(super) fn renew_stamp(&mut self) {
        self.clear_withdrawn();
        self.input_stamp = next_token().unwrap_or(0);
    }

    pub(crate) fn clear_withdrawn(&mut self) {
        self.companion.withdrawn = None;
    }

    // Save a single synchronous ordinary handoff. An old frame can never
    // enter PRESS, match after support changes, or start a new phase.
    pub(super) fn remember_frame(&mut self, frame: PvFrameEx) {
        self.companion.withdrawn = Some((frame, self.support));
    }

    pub(super) fn withdrawn_frame(&self, displayed: &PvFrameEx) -> Option<PvFrameEx> {
        let (frame, support) = self.companion.withdrawn?;
        (frame == *displayed
            && support == self.support
            && frame.base.x == self.x
            && frame.base.y == self.y
            && frame.flags & CAN_PAT != 0)
            .then_some(frame)
    }

    // Resolve the displayed pixels before withdrawing a performance.
    // Direct body contact also vetoes flight on a pack with no Pat.
    pub(crate) fn ordinary_press(
        &mut self,
        displayed: &PvFrameEx,
        direct: bool,
    ) -> Option<PvFrameEx> {
        if self.desktop.hidden {
            return None;
        }
        if self.companion.active() || self.auto_preflight() || self.pointing_only() {
            if self.companion.round.is_some_and(|r| r.ticket.is_some()) {
                return None;
            }
            let current = self.display();
            if current != *displayed || current.input_stamp == 0 {
                return None;
            }
            if direct || current.flags & CAN_PAT != 0 {
                self.end_companion();
                self.withdraw_preflight(false);
            }
            return (current.flags & CAN_PAT != 0).then_some(current);
        }
        if direct {
            if let Some(frame) = self.withdrawn_frame(displayed) {
                self.clear_withdrawn();
                return Some(frame);
            }
        }
        self.press_frame(displayed)
    }

    pub(crate) fn has_companion_ticket(&self, ticket: u64) -> bool {
        self.companion
            .round
            .is_some_and(|r| r.ticket == Some(ticket))
    }

    pub(crate) fn end_companion(&mut self) {
        if let Some(round) = self.companion.round.take() {
            if round.ticket.is_some() {
                self.roam.pressed = false;
            }
            self.companion.leave_stage(self.now);
            self.routine.after_scene(self.now);
            self.renew_stamp();
        }
    }

    fn change_round(&mut self, stage: Stage, duration: u64) -> Result<(), i32> {
        let token = next_token().ok_or(INTERNAL)?;
        self.companion.round = Some(Round::new(token, self.now, stage, duration));
        self.renew_stamp();
        Ok(())
    }

    fn outcome(&mut self, event: Event) -> Result<(), i32> {
        let duration = self.pack.clips[self.pack.key(event)].duration;
        self.change_round(Stage::Bubble(event), duration)
    }

    pub(super) fn advance_companion(&mut self) {
        let Some(round) = self.companion.round else {
            return;
        };
        let result = match round.stage {
            Stage::Offer(Game::Bubble) => self.outcome(Event::BubblePop),
            Stage::Demo(_) => self.change_round(Stage::Offer(Game::Rhythm), 4_500),
            _ => return self.end_companion(),
        };
        if result.is_err() {
            self.end_companion();
        }
    }

    fn join(
        &mut self,
        displayed: &PvFrameEx,
        arg: u32,
        u: f64,
        v: f64,
        ticket: u64,
    ) -> Result<(), i32> {
        let round = self.companion.round.ok_or(REJECTED)?;
        if round.ticket.is_some()
            || self.support.is_some()
            || self.display() != *displayed
            || displayed.flags & CAN_PAT == 0
            || displayed.event != Event::Front.code()
        {
            return Err(REJECTED);
        }
        match round.stage {
            Stage::Offer(game) => {
                if !(1..=2_000).contains(&arg) {
                    return Err(INVALID);
                }
                // The host owns down/up, long press and double click timing.
                // Even with 100 ms unsettled at PRESS this leaves 50 ms slack.
                self.change_round(Stage::Held(game), 600 + u64::from(arg) + 150)?;
            }
            Stage::Listen(_) => {
                if arg != 0 {
                    return Err(INVALID);
                }
                let center = if displayed.base.facing_left != 0 {
                    1. - 0.55
                } else {
                    0.55
                };
                if (u - center).hypot(v - 0.72) * self.size() > 10. + 1e-9 {
                    return Err(REJECTED);
                }
            }
            _ => return Err(REJECTED),
        }
        self.companion.round.as_mut().ok_or(REJECTED)?.ticket = Some(ticket);
        self.roam_press(true);
        Ok(())
    }

    pub(crate) fn discard_join(&mut self, ticket: u64) {
        if let Some(round) = &mut self.companion.round {
            if round.ticket == Some(ticket) {
                if matches!(round.stage, Stage::Held(_)) {
                    self.end_companion();
                } else {
                    round.ticket = None;
                }
            }
        }
    }

    // The reward belongs to the one irrevocable transition. Playing,
    // reading, interrupting or finishing its animation cannot award again.
    pub(crate) fn commit_join(&mut self) -> Result<bool, i32> {
        let round = self.companion.round.as_mut().ok_or(REJECTED)?;
        round.ticket = None;
        match round.stage {
            Stage::Held(Game::Bubble) => {
                self.outcome(Event::BubbleLift)?;
                return Ok(true);
            }
            Stage::Held(Game::Rhythm) => {
                self.change_round(Stage::Listen(Taps::Listening), 3_000)?
            }
            Stage::Listen(prior) => match prior.tap(self.now) {
                Some(Taps::Reply(beats)) => {
                    self.change_round(Stage::Reply(beats), beats[2] + echo::MIN - self.now)?;
                    return Ok(true);
                }
                Some(taps) => self.change_round(Stage::Listen(taps), echo::MAX + 1)?,
                None => (), // Too early. Spend only the ticket, never renew the deadline.
            },
            _ => return Err(REJECTED),
        }
        Ok(false)
    }
}
