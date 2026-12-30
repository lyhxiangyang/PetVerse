//! Panel and round lifetimes are independent. Only simulation steps spend
//! time. Size sampling and authored beats never feed back into the clock.
mod api;
pub(crate) use api::*;

use super::{Cue, Event, Pack, Panel, Pet, Transition};
use crate::{INTERNAL, REJECTED};

const IDLE_MS: u64 = 12_000;
const HOLD_MS: u64 = 5_000;
const WIND_MS: u64 = 2_400;
const SMALL_MS: u64 = 180;
const FULL_MS: u64 = 1_600;

#[derive(Clone, Copy)]
enum Stage {
    Idle { expired: bool },
    Blowing,
    WaitWind(u32),
    Outcome { event: Event, size: u32 },
    Ready,
}

pub(super) struct Bubble {
    token: u64,
    round: u32,
    stage: Stage,
    since: u64,
}

fn size(age: u64, reduced: bool) -> u32 {
    if reduced {
        match age {
            0..600 => 250,
            600..1200 => 600,
            _ => 1000,
        }
    } else {
        let growth = age.clamp(SMALL_MS, FULL_MS) - SMALL_MS;
        250 + (750 * growth / (FULL_MS - SMALL_MS)) as u32
    }
}

impl Bubble {
    fn new(token: u64, now: u64) -> Self {
        Self {
            token,
            round: 0,
            stage: Stage::Idle { expired: false },
            since: now,
        }
    }

    pub(super) fn deadline(&self, pack: &Pack) -> u64 {
        self.since
            + match self.stage {
                Stage::Idle { .. } | Stage::Ready => IDLE_MS,
                Stage::Blowing => HOLD_MS,
                Stage::WaitWind(_) => WIND_MS,
                Stage::Outcome { event, .. } => pack.clips[pack.key(event)].duration,
            }
    }

    fn input(&mut self, op: u32, now: u64, reduced: bool) -> Result<(), i32> {
        self.stage = match (self.stage, op) {
            (Stage::Idle { .. } | Stage::Ready, BEGIN | FIXED) => {
                self.round = self.round.checked_add(1).ok_or(INTERNAL)?;
                if op == BEGIN {
                    Stage::Blowing
                } else {
                    Stage::WaitWind(600)
                }
            }
            (Stage::Blowing, RELEASE) => Stage::WaitWind(size(now - self.since, reduced)),
            (Stage::WaitWind(size), WIND) => Stage::Outcome {
                event: Event::BubbleLift,
                size,
            },
            (Stage::Blowing | Stage::WaitWind(_), RESET) => Stage::Idle { expired: false },
            _ => return Err(REJECTED),
        };
        self.since = now;
        Ok(())
    }

    fn state(&self, now: u64, mut flags: u32) -> PvBubbleState {
        if matches!(self.stage, Stage::Idle { .. } | Stage::Ready) && self.round < u32::MAX {
            flags |= CAN_BLOW;
        }
        let (phase, size_permille) = match self.stage {
            Stage::Idle { expired } => {
                if expired {
                    flags |= HOLD_EXPIRED;
                }
                (IDLE, 0)
            }
            Stage::Blowing => (BLOWING, size(now - self.since, flags & REDUCED != 0)),
            Stage::WaitWind(size) => {
                flags |= CAN_WIND;
                (WAIT_WIND, size)
            }
            Stage::Outcome { event, size } => (
                if event == Event::BubbleLift {
                    LIFTING
                } else {
                    POPPING
                },
                size,
            ),
            Stage::Ready => (READY, 0),
        };
        PvBubbleState {
            token: self.token,
            round: self.round,
            phase,
            size_permille,
            flags,
        }
    }
}

impl Pet {
    fn clear_bubble_overlays(&mut self) {
        self.cue = None;
        self.transition = Transition::default();
    }

    // Pet::advance stops at every semantic deadline, even during a stall.
    // Use that deadline as the next origin. No missed frame is enqueued.
    pub(super) fn advance_bubble(&mut self) {
        let Some(Panel::Bubble(b)) = &mut self.panel else {
            return;
        };
        let end = b.deadline(&self.pack);
        if self.now < end {
            return;
        }
        b.since = end;
        match b.stage {
            Stage::Idle { .. } | Stage::Ready => self.close_panel(),
            Stage::Blowing => b.stage = Stage::Idle { expired: true },
            Stage::WaitWind(size) => {
                b.stage = Stage::Outcome {
                    event: Event::BubblePop,
                    size,
                };
                self.clear_bubble_overlays();
            }
            Stage::Outcome { .. } => b.stage = Stage::Ready,
        }
    }

    pub(super) fn bubble_cue(&self) -> Option<Cue> {
        let Panel::Bubble(b) = self.panel.as_ref()? else {
            return None;
        };
        let Stage::Outcome { event, .. } = b.stage else {
            return None;
        };
        Some(Cue {
            event,
            start: b.since,
            end: b.deadline(&self.pack),
        })
    }

    // Drawing needs extra samples only during growth. In particular a long
    // step never has to simulate the intermediate 30 Hz panel repaints.
    pub(super) fn growth_deadline(&self) -> u64 {
        let Some(Panel::Bubble(b)) = &self.panel else {
            return u64::MAX;
        };
        if !matches!(b.stage, Stage::Blowing) {
            return u64::MAX;
        }
        let age = self.now - b.since;
        let next = if self.profile.prefs.reduced {
            match age {
                0..600 => 600,
                600..1200 => 1200,
                _ => HOLD_MS,
            }
        } else if age < SMALL_MS {
            SMALL_MS
        } else if age < FULL_MS {
            (age + 33).min(FULL_MS)
        } else {
            HOLD_MS
        };
        b.since + next
    }
}

#[cfg(test)]
#[test]
fn final_round_cannot_wrap_or_reuse_the_initial_counter() {
    // Only a unit test can exercise the entire u32 range without four
    // billion public calls. The same transition runs for both start ops.
    for op in [BEGIN, FIXED] {
        let mut b = Bubble::new(5, 0);
        b.round = u32::MAX - 1;
        b.input(op, 0, false).unwrap();
        assert_eq!(b.round, u32::MAX);
        b.input(RESET, 100, false).unwrap();
        let last = b.state(100, AVAILABLE);
        assert_eq!(last.flags & CAN_BLOW, 0);
        assert_eq!(b.input(op, 200, false), Err(INTERNAL));
        assert_eq!(b.state(200, AVAILABLE), last);
        assert_eq!(b.since, 100);
    }
}
