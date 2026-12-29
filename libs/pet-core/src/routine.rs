//! Only semantic deadlines draw from the persisted decision stream. The two
//! immutable temperament axes use a separate, stateless mapping of the seed.
use crate::{
    action::{Event, Key},
    pack::{Category, Pack},
    store::{LifeRecord, Profile},
};
use std::sync::Arc;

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
    move_at: u64,
    pub quiet_until: u64,
    pack: Arc<Pack>,
    last_run: bool,
    gaps: Vec<u32>,
    weights: Vec<u64>,
}

impl Routine {
    #[cfg(test)]
    pub fn new(seed: u64, pack: Arc<Pack>) -> Self {
        Self::restore(seed, LifeRecord::new(seed, 1), pack)
    }

    pub fn restore(seed: u64, life: LifeRecord, pack: Arc<Pack>) -> Self {
        let n = pack.activities.len();
        Self {
            life,
            traits: Temperament::from_seed(seed),
            pose: Event::Front,
            pose_at: u64::MAX,
            play_at: u64::MAX,
            move_at: u64::MAX,
            quiet_until: life.quiet_left_ms.into(),
            pack,
            last_run: false,
            weights: vec![0; n],
            gaps: vec![2; n],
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
        let rng = &mut self.life.rng_state;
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

    pub fn settle(&mut self, now: u64, habit: u32) {
        self.set_pose(Event::Front, now, habit);
        if !self.gaps.is_empty() {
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

    pub fn face_front(&mut self) {
        self.pose = Event::Front;
    }

    pub fn next(&self) -> u64 {
        self.pose_at.min(self.play_at).min(self.move_at)
    }

    pub fn decide(&mut self, now: u64, profile: &Profile) -> Decision {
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
            let Some(i) = self.activity(profile.mood, profile.habit) else {
                return Decision::Wait;
            };
            let item = &self.pack.activities[i];
            return Decision::Show(item.event, item.clip, item.previous);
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

    fn weight(&self, i: usize, mood: u32, habit: u32) -> u64 {
        let item = &self.pack.activities[i];
        let energy = self.life.energy;
        let [m, e, f] = item.divisors;
        let base = item.base
            + mood.checked_div(m).unwrap_or(0)
            + energy.checked_div(e).unwrap_or(0)
            + (100 - energy).checked_div(f).unwrap_or(0);
        let activity = self.traits.activity;
        let calm = habit.saturating_sub(self.life.play_habit);
        let (factor, strength) = match item.category {
            Category::Play => (
                25 + activity * activity / 32 + 120 * u32::from(self.life.mind == PLAYFUL),
                self.life.play_habit,
            ),
            Category::Rest => (
                25 + 3 * (100 - activity) + 160 * u32::from(self.life.mind == RESTING),
                calm,
            ),
            Category::Idle => (
                90 + self.traits.curiosity + 30 * u32::from(self.life.mind == CALM),
                calm,
            ),
        };
        prefer(u64::from(base * factor), strength)
    }

    fn activity(&mut self, mood: u32, habit: u32) -> Option<usize> {
        let n = self.gaps.len() as u32;
        let recent = 2.min(n.saturating_sub(1));
        let mut oldest = 0;
        for i in 0..self.gaps.len() {
            let allowed = self.gaps[i] >= recent
                && (self.life.mind != RESTING || self.pack.activities[i].delta >= 0);
            self.weights[i] = if allowed {
                oldest = oldest.max(self.gaps[i]);
                self.weight(i, mood, habit)
            } else {
                0
            };
        }
        // The guard only compares eligible candidates. A recovering pet
        // can skip a turn even if the only clip is long overdue.
        if oldest >= 24.max(3 * n) {
            for (&gap, w) in self.gaps.iter().zip(&mut self.weights) {
                if gap < oldest {
                    *w = 0;
                }
            }
        }
        let total = self.weights.iter().sum();
        if total == 0 {
            return None;
        }
        let mut roll = self.draw(total);
        for (i, &w) in self.weights.iter().enumerate() {
            if roll < w {
                for gap in &mut self.gaps {
                    *gap = gap.saturating_add(1);
                }
                self.gaps[i] = 0;
                self.spend(self.pack.activities[i].delta, mood);
                return Some(i);
            }
            roll -= w;
        }
        unreachable!("weighted roll is less than total")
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
mod tests {
    use super::*;

    #[test]
    fn mood_and_energy_influence_which_clips_appear_early() {
        let playful = |energy, mood| {
            (0..4_096)
                .filter(|&seed| {
                    let mut r = Routine::new(seed, crate::pack::bundled().unwrap());
                    r.life.energy = energy;
                    let i = r.activity(mood, 0).unwrap();
                    r.pack.activities[i].delta < 0
                })
                .count()
        };
        assert!(playful(100, 50) > playful(0, 50));
        assert!(playful(50, 100) > playful(50, 0));
    }

    #[test]
    fn weighted_draws_exclude_the_last_two_and_bound_each_absence() {
        for seed in 0..64 {
            let mut r = Routine::new(seed, crate::pack::bundled().unwrap());
            let count = r.pack.activities.len();
            assert_eq!(count, 9);
            let mut last = vec![None; count];
            for turn in 0..500 {
                r.life.energy = 75;
                r.life.mind = CALM;
                let action = r.activity((turn * 37) % 101, 0).unwrap();
                if let Some(previous) = last[action].replace(turn) {
                    assert!(turn - previous >= 3);
                }
                if turn >= 36 {
                    assert_eq!(last.iter().flatten().count(), count);
                    for seen in last.iter().flatten() {
                        assert!(turn - seen <= 24.max(3 * count as u32));
                    }
                }
            }
        }
    }

    #[test]
    fn preference_is_one_bounded_bonus_for_each_eligible_category() {
        let mut r = Routine::new(3, crate::pack::bundled().unwrap());
        for energy in [0, 24, 45, 75, 100] {
            for mood in [0, 65, 100] {
                r.life.energy = energy;
                r.refresh_mind(mood);
                for play in 0..=20 {
                    r.life.play_habit = 0;
                    let base: Vec<_> = (0..r.gaps.len()).map(|i| r.weight(i, mood, 0)).collect();
                    r.life.play_habit = play;
                    for (i, &u) in base.iter().enumerate() {
                        let h = if r.pack.activities[i].category == Category::Play {
                            play
                        } else {
                            20 - play
                        };
                        let w = r.weight(i, mood, 20);
                        assert_eq!(w, u + u * u64::from(h) / 100);
                        assert!(w >= u && 100 * (w - u) <= 20 * u);
                    }
                }
            }
        }
    }

    #[test]
    fn training_changes_activity_and_reunion_draws_at_fixed_temperament_and_energy() {
        use crate::pack::BUNDLED;
        use serde_json::{Value, json};
        let mut v: Value = serde_json::from_slice(BUNDLED).unwrap();
        v["events"]["reunion.calm"] = json!("idle.yawn");
        v["events"]["reunion.play"] = json!("h.flutter");
        let pack = Arc::new(Pack::parse(&serde_json::to_vec(&v).unwrap()).unwrap());
        let (quiet, lively) = (Event::ReunionCalm, Event::ReunionPlay);
        assert_ne!(pack.key(quiet), pack.key(lively));
        let draws = |seed, play| {
            let mut active = 0;
            let mut greeting = 0;
            let mut r = Routine::new(seed, pack.clone());
            for stream in 1..=4096 {
                r.life = LifeRecord::new(stream, 1);
                r.life.play_habit = play;
                r.refresh_mind(65);
                r.gaps.fill(2);
                let i = r.activity(65, 20).unwrap();
                active += u32::from(r.pack.activities[i].category == Category::Play);
                r.life.rng_state = stream;
                greeting += u32::from(r.reunion(20) == Some(lively));
            }
            (active, greeting)
        };
        let pats = draws(3, 0);
        let hits = draws(3, 20);
        println!("paired first draws, pats {pats:?}, hits {hits:?} across 4096 streams");
        assert!(hits.0 > pats.0 && hits.1 > pats.1);
        assert!(draws(20, 0).1 > draws(11, 20).1);
        v["events"]["reunion.calm"] = json!("h.flutter");
        v["events"]["reunion.play"] = json!("idle.yawn");
        let swapped = Arc::new(Pack::parse(&serde_json::to_vec(&v).unwrap()).unwrap());
        let mut a = Routine::new(3, pack);
        let mut b = Routine::new(3, swapped);
        for _ in 0..100 {
            let event = a.reunion(0).unwrap();
            assert_eq!(Some(event), b.reunion(0));
            assert_ne!(a.pack.key(event), b.pack.key(event));
        }
    }

    #[test]
    fn a_resting_pet_skips_ineligible_draws_until_recovery_even_if_overdue() {
        use crate::pack::BUNDLED;
        let mut v: serde_json::Value = serde_json::from_slice(BUNDLED).unwrap();
        // Keep only energy-consuming framework activities. A pack cannot
        // override their costs or force an activity during recovery.
        v["events"].as_object_mut().unwrap().retain(|key, _| {
            !key.starts_with("idle.") || matches!(key.as_str(), "idle.play" | "idle.hop")
        });
        let pack = Arc::new(Pack::parse(&serde_json::to_vec(&v).unwrap()).unwrap());
        let mut r = Routine::new(3, pack);
        assert_eq!(r.gaps.len(), 2);
        assert!(r.pack.activities.iter().all(|a| a.delta < 0));
        r.gaps.fill(40);
        r.life.energy = 20;
        r.refresh_mind(65);
        assert_eq!(r.life.mind, RESTING);
        let state = r.life.rng_state;
        assert_eq!(r.activity(65, 20), None);
        assert_eq!(r.life.rng_state, state);
        r.spend(24, 65);
        assert_eq!(r.life.mind, RESTING);
        r.spend(1, 65);
        assert_ne!(r.life.mind, RESTING);
        assert!(r.activity(65, 20).is_some());
    }

    #[test]
    fn inconsistent_resting_values_cannot_underflow_recovery_credit() {
        let mut profile = Profile {
            name: String::new(),
            seed: 1,
            mood: 65,
            habit: 0,
            prefs: crate::store::Preferences {
                paused: false,
                reduced: false,
                size: 96,
            },
        };
        for (energy, credit) in [(45, 1), (100, 1999), (u32::MAX, u32::MAX), (44, u32::MAX)] {
            let mut r = Routine::new(1, crate::pack::bundled().unwrap());
            r.life.energy = energy;
            r.life.rest_ms = credit;
            r.life.mind = RESTING;
            r.accrue(1, true, &mut profile);
            assert!((45..=100).contains(&r.life.energy));
            assert!(r.life.rest_ms < 2000);
            assert_ne!(r.life.mind, RESTING);
        }
    }
}
