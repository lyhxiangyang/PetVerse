//! A single seeded decision stream. Changes of posture, short activities and
//! trips have independent clocks. Rendering and touch probes never draw.
use crate::{
    action::{Event, Key},
    pack::Pack,
    store::Profile,
};
use std::sync::Arc;

pub(crate) enum Decision {
    Pose(Event),
    Trip(Event),
    Show(Key, bool),
}

pub(crate) struct Routine {
    rng: u64,
    // pose 记实际落座姿势。原计划的周期仍决定习惯加时和精力，
    // 避免表演的收势改变下一次走跑或活动抽选。
    pub pose: Event,
    planned_pose: Event,
    pose_at: u64,
    play_at: u64,
    move_at: u64,
    quiet_until: u64,
    pack: Arc<Pack>,
    walks_before_run: u32,
    gaps: Vec<u32>,
    weights: Vec<u32>,
    energy: u32,
}

impl Routine {
    pub fn new(seed: u64, pack: Arc<Pack>) -> Self {
        let n = pack.activities.len();
        Self {
            rng: seed,
            pose: Event::Front,
            planned_pose: Event::Front,
            pose_at: u64::MAX,
            play_at: u64::MAX,
            move_at: u64::MAX,
            quiet_until: 0,
            pack,
            walks_before_run: 1 + (seed % 3) as u32,
            weights: vec![0; n],
            gaps: vec![12.max(n.saturating_sub(1) as u32); n],
            energy: 75,
        }
    }

    fn random(&mut self, choices: u32) -> u32 {
        self.rng = self.rng.wrapping_mul(6364136223846793005).wrapping_add(1);
        (self.rng >> 32) as u32 % choices
    }

    pub fn quiet_until(&mut self, deadline: u64) {
        // Even interrupting Land with a pat or a manual trip must respect it.
        self.quiet_until = deadline;
        self.schedule_walk(deadline);
    }

    pub fn settle(&mut self, now: u64, habit: u32) {
        self.set_pose(Event::Front, now, habit);
        if !self.gaps.is_empty() {
            self.play_at = now + 3000;
        }
        self.schedule_walk(now.max(self.quiet_until));
    }

    fn schedule_walk(&mut self, now: u64) {
        if self.pack.binding(Event::Walk).is_some() {
            self.move_at = now + 12_000 + u64::from(self.random(12_001));
        }
    }

    pub fn set_pose(&mut self, pose: Event, now: u64, habit: u32) {
        self.pose = pose;
        self.schedule_pose(pose, now, habit);
    }

    fn schedule_pose(&mut self, pose: Event, now: u64, habit: u32) {
        if self.pack.binding(Event::Loaf).is_none() {
            return;
        }
        self.planned_pose = pose;
        let extra = if pose == Event::Front {
            u64::from(habit) * 250
        } else {
            0
        };
        self.pose_at = now + 9_000 + u64::from(self.random(5_001)) + extra;
    }

    pub fn rest(&mut self, now: u64) {
        if !matches!(self.pose, Event::Front | Event::Loaf) {
            self.face_front();
        }
        // Avoid queuing back-to-back antics or a split-second resting pose.
        self.pose_at = self.pose_at.max(now + 3_000);
        self.play_at = self.play_at.max(now + 2_000);
        self.move_at = self.move_at.max(now + 2_000);
    }

    pub fn face_front(&mut self) {
        self.pose = Event::Front;
        self.planned_pose = Event::Front;
    }

    pub fn next(&self) -> u64 {
        self.pose_at.min(self.play_at).min(self.move_at)
    }

    pub fn decide(&mut self, now: u64, profile: &Profile) -> Decision {
        if self.move_at <= now {
            self.move_at = now + 18_000 + u64::from(self.random(12_001));
            self.energy = self.energy.saturating_sub(22);
            if self.walks_before_run == 0 {
                self.walks_before_run = 2 + self.random(3);
                return Decision::Trip(Event::Run);
            }
            self.walks_before_run -= 1;
            return Decision::Trip(Event::Walk);
        }
        if self.play_at <= now {
            self.play_at = now + 14_000 + u64::from(self.random(6_001));
            let i = self.activity(profile.mood);
            let item = &self.pack.activities[i];
            return Decision::Show(item.clip, item.previous);
        }
        let alternate = |pose| {
            if pose == Event::Front {
                Event::Loaf
            } else {
                Event::Front
            }
        };
        let planned = alternate(self.planned_pose);
        self.energy = (self.energy + if planned == Event::Loaf { 12 } else { 4 }).min(100);
        self.schedule_pose(planned, now, profile.habit);
        self.pose = alternate(self.pose);
        Decision::Pose(self.pose)
    }

    fn activity(&mut self, mood: u32) -> usize {
        let n = self.gaps.len() as u32;
        let oldest = *self.gaps.iter().max().expect("nonempty pool has a clock");
        let energy = self.energy;
        let weights = |gaps: &[u32], index: usize| {
            let gap = gaps[index];
            if gap < 2.min(n - 1) || (oldest >= 12.max(n - 1) && gap < oldest) {
                return 0;
            }
            let item = &self.pack.activities[index];
            let [m, e, f] = item.divisors;
            item.base
                + mood.checked_div(m).unwrap_or(0)
                + energy.checked_div(e).unwrap_or(0)
                + (100 - energy).checked_div(f).unwrap_or(0)
        };
        for (i, w) in self.weights.iter_mut().enumerate() {
            *w = weights(&self.gaps, i);
        }
        let total = self.weights.iter().sum();
        let mut roll = self.random(total);
        for (i, &weight) in self.weights.iter().enumerate() {
            if roll < weight {
                for gap in &mut self.gaps {
                    *gap += 1;
                }
                self.gaps[i] = 0;
                self.energy = (energy as i32 + self.pack.activities[i].delta).clamp(0, 100) as u32;
                return i;
            }
            roll -= weight;
        }
        unreachable!("at least one activity is eligible")
    }

    pub fn trip_ms(&mut self, action: Event, manual: bool) -> u64 {
        match (action, manual) {
            (Event::Run, true) => 1_000,
            (Event::Run, false) => 800 + u64::from(self.random(301)),
            (_, true) => 1_250,
            (_, false) => 1_100 + u64::from(self.random(701)),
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
                    r.energy = energy;
                    let i = r.activity(mood);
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
            let mut last = [None; 9];
            for turn in 0..500 {
                let action = r.activity((turn * 37) % 101);
                if let Some(previous) = last[action].replace(turn) {
                    assert!(turn - previous >= 3);
                }
                if turn >= 8 {
                    assert_eq!(last.iter().flatten().count(), 9);
                    for seen in last.iter().flatten() {
                        assert!(turn - seen <= 12);
                    }
                }
            }
        }
    }
}
