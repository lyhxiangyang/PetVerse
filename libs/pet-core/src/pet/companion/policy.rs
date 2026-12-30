//! A shared stage and separate opportunity counters. None of these draws
//! use the persisted life stream, the actor's name, or the frame cadence.
use super::*;
use crate::{
    action::Capability,
    routine::{RESTING, Routine},
    store::Profile,
};

const SPACE: u64 = 15_000;

#[derive(Default)]
pub(super) struct Budget {
    after: u64,
    play_after: u64,
    play_trials: u64,
    plays: u64,
    last: Option<Game>,
    cross_after: u64,
    cross_trials: u64,
    crossed: bool,
    flying: bool,
}

// Domain-separated SplitMix64 finalizer. Retrying a sample, reading a
// deadline or failing the eligibility gate cannot spend another trial.
fn draw(seed: u64, series: u64, index: u64) -> u64 {
    let mut z = (seed ^ series).wrapping_add(index.wrapping_mul(0x9e3779b97f4a7c15));
    z = (z ^ (z >> 30)).wrapping_mul(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)).wrapping_mul(0x94d049bb133111eb);
    z ^ (z >> 31)
}

impl Pet {
    pub(super) fn verified_abilities(&self, requested: u32) -> u32 {
        use Event::*;
        let direct = |events: &[Event]| {
            events
                .iter()
                .all(|&event| self.pack.capability(event) == Capability::Direct)
        };
        let mut mask = 0;
        if self.ledge.enabled
            && self.can_roam()
            && direct(&[CrossPoint, CrossReady, CrossAir, CrossLand])
        {
            mask |= CROSS;
        }
        if self.has_motion(Pat) {
            if direct(&[BubbleLift, BubblePop]) {
                mask |= BUBBLE;
            }
            if direct(&[EchoFirst, EchoSecond, EchoThird]) {
                mask |= RHYTHM;
            }
        }
        requested & mask
    }

    fn stage_free(&self) -> bool {
        self.now >= self.companion.budget.after
            && self.now >= self.routine.quiet_until
            && self.routine.life.mind != RESTING
            && self.autonomous()
            && self.roam.enabled
            && self.area.valid()
            && self.area.right - self.area.left >= self.size()
            && self.area.bottom - self.area.top >= self.size()
            && !self.roam.pressed
            && !self.roam.surveying()
            && !self.chain.active()
            && !self.hovering
            && self.pending.is_none()
            && !self.speaking
            && !self.speech_prepared
            && self.panel.is_none()
            && self.reunion_at.is_none()
            && self.cue.is_none()
            && self.play_cue().is_none()
            && self.current_transition().is_none()
            && !self.companion.active()
    }

    pub(in crate::pet) fn ground_opportunity(&self) -> bool {
        self.companion.enabled & (BUBBLE | RHYTHM) != 0
            && self.now >= 45_000
            && self.now >= self.companion.budget.play_after
            && self.routine.life.energy >= 40
            && self.support.is_none()
            && self.y == self.floor()
            && matches!(self.mode, Mode::Still(Event::Front))
            && !self.hold_routine()
            && self.tappable()
            && self.input_stamp != 0
            && self.stage_free()
    }

    // Also used at both preflight checks. The active ledge stage itself
    // intentionally isn't an exclusion here.
    pub(in crate::pet) fn may_cross(&self) -> bool {
        self.companion.can_point()
            && self.now >= self.companion.budget.cross_after
            && self.routine.life.energy >= 45
            && self.support.is_some()
            && self.roam.remaining > 0
            && self.floor() > self.y
            && matches!(self.mode, Mode::Still(_))
            && self.stage_free()
    }

    pub(in crate::pet) fn choose_cross(&mut self) -> bool {
        if !self.may_cross() {
            return false;
        }
        let traits = self.routine.traits;
        let score = (traits.activity + 2 * traits.curiosity + self.profile.mood) / 5
            + self.routine.life.play_habit;
        let chance = score.saturating_sub(10).clamp(5, 90);
        let budget = &mut self.companion.budget;
        budget.cross_trials += 1;
        draw(self.profile.seed, 0x63726f7373, budget.cross_trials) % 100 < u64::from(chance)
    }
}

impl Companion {
    pub(in crate::pet) fn can_point(&self) -> bool {
        self.enabled & CROSS != 0 && !self.budget.crossed
    }

    pub(in crate::pet) fn took_off(&mut self, now: u64) {
        self.budget.cross_after = now + 120_000;
        self.budget.crossed = true;
        self.budget.flying = true;
    }

    pub(in crate::pet) fn landed(&mut self, now: u64, floor: bool) {
        self.finish_flight(now);
        if floor {
            self.budget.crossed = false;
        }
    }

    pub(in crate::pet) fn finish_flight(&mut self, now: u64) {
        if std::mem::take(&mut self.budget.flying) {
            self.leave_stage(now);
        }
    }

    pub(in crate::pet) fn leave_stage(&mut self, now: u64) {
        self.budget.after = now + SPACE;
    }

    // Called inside play_at, after scheduling its next ordinary deadline.
    pub(in crate::pet) fn offer(
        &mut self,
        now: u64,
        profile: &Profile,
        routine: &Routine,
        pack: &Pack,
    ) -> bool {
        let seed = profile.seed;
        let traits = routine.traits;
        let habit = routine.life.play_habit;
        let chance = (25 + (traits.activity + traits.curiosity + profile.mood) / 6 + habit).min(85);
        let budget = &mut self.budget;
        budget.play_trials += 1;
        if draw(seed, 0x706c6179, budget.play_trials) % 100 >= u64::from(chance) {
            return false;
        }
        let game = match self.enabled & (BUBBLE | RHYTHM) {
            BUBBLE => Game::Bubble,
            RHYTHM => Game::Rhythm,
            _ => match budget.last {
                Some(Game::Bubble) => Game::Rhythm,
                Some(Game::Rhythm) => Game::Bubble,
                None => {
                    let bubble = 40 + traits.curiosity + profile.mood / 4;
                    let rhythm = 40 + traits.activity + 2 * habit;
                    if draw(seed, 0x67616d65, budget.play_trials) % u64::from(bubble + rhythm)
                        < u64::from(bubble)
                    {
                        Game::Bubble
                    } else {
                        Game::Rhythm
                    }
                }
            },
        };
        let Some(token) = next_token() else {
            return false;
        };
        let (stage, duration) = match game {
            Game::Bubble => (Stage::Offer(game), 4_000),
            Game::Rhythm => (
                Stage::Demo([now, now + 420, now + 960]),
                960 + pack.clips[pack.key(Event::EchoThird)].duration,
            ),
        };
        self.round = Some(Round::new(token, now, stage, duration));
        budget.last = Some(game);
        budget.plays += 1;
        // Even at the minimum delay a third start needs at least six minutes.
        budget.play_after = now + 180_000 + draw(seed, 0x72657374, budget.plays) % 120_001;
        true
    }
}
