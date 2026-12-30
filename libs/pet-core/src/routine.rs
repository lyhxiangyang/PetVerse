//! Only semantic deadlines draw from the persisted decision stream. The two
//! immutable temperament axes use a separate, stateless mapping of the seed.
use crate::{
    action::{Event, Key},
    pack::Pack,
    store::{LifeRecord, Profile},
};
use std::sync::Arc;

mod idle;
pub(crate) use idle::Intent;

pub(crate) const CALM: u32 = 0;
pub(crate) const PLAYFUL: u32 = 1;
pub(crate) const RESTING: u32 = 2;

pub(crate) enum Decision {
    Pose(Event),
    Trip(Event),
    Show(Event, Key, bool),
    Wait,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) struct Temperament {
    pub activity: u32,
    pub curiosity: u32,
}

impl Temperament {
    pub fn from_seed(mut seed: u64) -> Self {
        // SplitMix64. Keep these two draws independent of the number of
        // times the pet has been loaded, renamed, or changed screens.
        let mut axis = || {
            seed = seed.wrapping_add(0x9e3779b97f4a7c15);
            let mut z = seed;
            z = (z ^ (z >> 30)).wrapping_mul(0xbf58476d1ce4e5b9);
            z = (z ^ (z >> 27)).wrapping_mul(0x94d049bb133111eb);
            ((z ^ (z >> 31)) % 101) as u32
        };
        Self {
            activity: axis(),
            curiosity: axis(),
        }
    }

    pub fn mind(self, prior: u32, mood: u32, energy: u32) -> u32 {
        if energy <= 24 || (prior == RESTING && energy < 45) {
            RESTING
        } else if 2 * self.activity + mood + energy >= if prior == PLAYFUL { 230 } else { 260 } {
            PLAYFUL
        } else {
            CALM
        }
    }
}

// Applied exactly once, after eligibility and all other utility terms.
fn prefer(base: u64, strength: u32) -> u64 {
    base + base * u64::from(strength.min(20)) / 100
}

pub(crate) struct Routine {
    pub life: LifeRecord,
    pub traits: Temperament,
    pub pose: Event,
    pose_at: u64,
    play_at: u64,
    ground_play: bool,
    move_at: u64,
    pub quiet_until: u64,
    pack: Arc<Pack>,
    last_run: bool,
    variants: [usize; 6],
}

impl Routine {
    #[cfg(test)]
    pub fn new(seed: u64, pack: Arc<Pack>) -> Self {
        Self::restore(seed, LifeRecord::new(seed, 1), pack)
    }

    pub fn restore(seed: u64, life: LifeRecord, pack: Arc<Pack>) -> Self {
        let mut variants = [0; 6];
        for item in &pack.activities {
            if let Some(intent) = Intent::from_event(item.event) {
                variants[intent as usize] += 1;
            }
        }
        Self {
            life,
            traits: Temperament::from_seed(seed),
            pose: Event::Front,
            pose_at: u64::MAX,
            play_at: u64::MAX,
            ground_play: false,
            move_at: u64::MAX,
            quiet_until: life.quiet_left_ms.into(),
            pack,
            last_run: false,
            variants,
        }
    }

    pub fn refresh_mind(&mut self, mood: u32) {
        self.life.mind = self.traits.mind(self.life.mind, mood, self.life.energy);
    }

    /// Only called for elapsed autonomous time, split on mode boundaries.
    /// A draw wakeup or a status read never changes these remainders.
    pub fn accrue(&mut self, elapsed: u64, repose: bool, profile: &mut Profile) {
        if profile.mood > 65 {
            let total = u64::from(self.life.mood_ms) + elapsed;
            let loss = (total / 900_000).min(u64::from(profile.mood - 65));
            profile.mood -= loss as u32;
            self.life.mood_ms = if profile.mood == 65 {
                0
            } else {
                (total % 900_000) as u32
            };
        }
        if repose {
            // Stillness restores one point every two seconds. While
            // resting it is twice as fast, strictly up to 45. Splitting
            // this interval with an extra sync must earn no extra time.
            let credit = u64::from(self.life.rest_ms);
            let bonus = if self.life.mind == RESTING {
                let needed = (u64::from(45u32.saturating_sub(self.life.energy)) * 2000)
                    .saturating_sub(credit);
                elapsed.min(needed.div_ceil(2))
            } else {
                0
            };
            let total = credit + elapsed + bonus;
            self.life.energy = (u64::from(self.life.energy) + total / 2000).min(100) as u32;
            self.life.rest_ms = if self.life.energy == 100 {
                0
            } else {
                (total % 2000) as u32
            };
        }
        self.refresh_mind(profile.mood);
    }

    pub fn spend(&mut self, delta: i32, mood: u32) {
        self.life.energy = (self.life.energy as i32 + delta).clamp(0, 100) as u32;
        if self.life.energy == 100 {
            self.life.rest_ms = 0;
        }
        self.refresh_mind(mood);
    }

    fn draw(&mut self, total: u64) -> u64 {
        Self::draw_from(&mut self.life.rng_state, total)
    }

    fn draw_from(rng: &mut u64, total: u64) -> u64 {
        *rng = rng.wrapping_mul(6364136223846793005).wrapping_add(1);
        ((u128::from(*rng >> 32) * u128::from(total)) >> 32) as u64
    }

    pub fn quiet_until(&mut self, deadline: u64) {
        self.quiet_until = deadline;
        // A pat may interrupt Land before settle() can schedule a fresh trip.
        if self.pack.binding(Event::Walk).is_some() {
            self.move_at = deadline + 12_000;
        }
    }

    pub fn shorten_quiet(&mut self, now: u64, until: u64) {
        if until < self.quiet_until {
            if self.move_at != u64::MAX {
                self.move_at = self
                    .move_at
                    .saturating_sub(self.quiet_until - until)
                    .max(now + 12_000);
            }
            self.quiet_until = until;
        }
    }

    // Even a pack without idle shows may opt into the same play cadence.
    pub fn enable_ground_play(&mut self, now: u64) {
        self.ground_play = true;
        if self.play_at == u64::MAX {
            self.play_at = now + 3000;
        }
    }

    pub fn settle(&mut self, now: u64, habit: u32) {
        self.set_pose(Event::Front, now, habit);
        if self.ground_play || !self.pack.activities.is_empty() {
            self.play_at = now + 3000;
        }
        if self.pack.binding(Event::Walk).is_some() {
            self.move_at = now.max(self.quiet_until) + 12_000 + self.draw(12_001);
        }
    }

    pub fn set_pose(&mut self, pose: Event, now: u64, habit: u32) {
        self.pose = pose;
        self.schedule_pose(pose, now, habit);
    }

    fn schedule_pose(&mut self, pose: Event, now: u64, habit: u32) {
        if self.pack.binding(Event::Rest).is_none() {
            return;
        }
        let duration = if pose == Event::Front {
            prefer(
                5000 + 100 * u64::from(self.traits.activity) + self.draw(3001),
                habit.saturating_sub(self.life.play_habit),
            )
        } else {
            3500 + 180 * u64::from(100 - self.traits.activity)
                + self.draw(3001)
                + if self.life.mind == RESTING { 4000 } else { 0 }
        };
        self.pose_at = now + duration;
    }

    pub fn rest(&mut self, now: u64) {
        if !matches!(self.pose, Event::Front | Event::Rest) {
            self.face_front();
        }
        self.pose_at = self.pose_at.max(now + 3_000);
        self.play_at = self.play_at.max(now + 2_000);
        self.move_at = self.move_at.max(now + 2_000);
    }

    // A completed scenery clip defers only imminent ordinary deadlines.
    // Keep the selected posture, life, RNG and intent order intact.
    pub fn after_scene(&mut self, now: u64) {
        self.pose_at = self.pose_at.max(now + 2_000);
        self.play_at = self.play_at.max(now + 2_000);
        self.move_at = self.move_at.max(now + 2_000);
    }

    pub fn face_front(&mut self) {
        self.pose = Event::Front;
    }

    pub fn next(&self) -> u64 {
        self.pose_at.min(self.play_at).min(self.move_at)
    }

    #[cfg(test)]
    pub fn decide(&mut self, now: u64, profile: &Profile) -> Decision {
        self.decide_with(now, profile, |_| false)
    }

    pub fn decide_with(
        &mut self,
        now: u64,
        profile: &Profile,
        play: impl FnOnce(&Self) -> bool,
    ) -> Decision {
        self.refresh_mind(profile.mood);
        let activity = self.traits.activity;
        let pace = u64::from(100 - activity);
        if self.move_at <= now {
            self.move_at = now.max(self.quiet_until) + 16_000 + 290 * pace + self.draw(4001);
            if self.life.mind == RESTING || now < self.quiet_until {
                return Decision::Wait;
            }
            self.last_run = !self.last_run
                && self.pack.binding(Event::Run).is_some()
                && self.draw(100) < u64::from(5 + activity / 4);
            return Decision::Trip(if self.last_run {
                Event::Run
            } else {
                Event::Walk
            });
        }
        if self.play_at <= now {
            let delay = if now < self.quiet_until {
                18_000 + 5 * pace
            } else {
                14_000 + 45 * pace
            };
            self.play_at = now + delay + self.draw(1501);
            // Share one scheduled opportunity. Only a real idle show spends
            // its intent history, energy and selection draw.
            if play(self) {
                return Decision::Wait;
            }
            return self.show(profile).unwrap_or(Decision::Wait);
        }
        // A clip can end facing front partway through a loaf. Preserve
        // the outstanding deadline but time the next pose from what is
        // actually visible, without a second drifting pose cycle.
        let next = if self.pose == Event::Front {
            Event::Rest
        } else {
            Event::Front
        };
        self.set_pose(next, now, profile.habit);
        Decision::Pose(next)
    }

    // A reunion is never an invitation. Its only draw is at the actual
    // visible start, after the one-shot deadline and all input gates.
    pub fn reunion(&mut self, habit: u32) -> Option<Event> {
        let (calm, play) = (Event::ReunionCalm, Event::ReunionPlay);
        match (self.pack.binding(calm), self.pack.binding(play)) {
            (None, None) => return None,
            (Some(_), None) => return Some(calm),
            (None, Some(_)) => return Some(play),
            (Some(a), Some(b)) if a.clip == b.clip => return Some(calm),
            _ => (),
        }
        let drive = u64::from(self.traits.activity + self.traits.curiosity);
        let quiet = prefer(225 - drive, habit.saturating_sub(self.life.play_habit));
        let lively = prefer(25 + drive, self.life.play_habit);
        Some(if self.draw(quiet + lively) < quiet {
            calm
        } else {
            play
        })
    }

    pub fn trip_ms(&mut self, action: Event, manual: bool) -> u64 {
        match (action, manual) {
            (Event::Run, true) => 1_000,
            (Event::Run, false) => 800 + self.draw(301),
            (_, true) => 1_250,
            (_, false) => 1_100 + self.draw(701),
        }
    }
}

#[cfg(test)]
mod tests;
