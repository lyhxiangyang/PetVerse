//! A single seeded decision stream. Changes of posture, short activities and
//! trips have independent clocks. Rendering and pointer sampling never draw.
use crate::{action::Action, store::Profile};

const MAX_GAP: u8 = 12;

pub(crate) struct Routine {
    rng: u64,
    // pose 记实际落座姿势。原计划的周期仍决定习惯加时和精力，
    // 避免表演的收势改变下一次走跑或活动抽选。
    pub pose: Action,
    planned_pose: Action,
    pose_at: u64,
    play_at: u64,
    move_at: u64,
    quiet_until: u64,
    play_rest_until: u64,
    walks_before_run: u32,
    gaps: [u8; 9],
    energy: u32,
}

impl Routine {
    pub fn new(seed: u64) -> Self {
        Self {
            rng: seed,
            pose: Action::Front,
            planned_pose: Action::Front,
            pose_at: u64::MAX,
            play_at: u64::MAX,
            move_at: u64::MAX,
            quiet_until: 0,
            play_rest_until: 0,
            walks_before_run: 1 + (seed % 3) as u32,
            gaps: [MAX_GAP; 9],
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
        self.move_at = deadline + 12_000 + u64::from(self.random(12_001));
    }

    // 逗玩只推迟眼前的一次走跑。保留原来的较晚计划，连越窗落地或被
    // 聊天打断重新排程也不能改写手动放置的五分钟期限。
    pub fn rest_after_play(&mut self, end: u64) {
        self.move_at = self.move_at.max(end + 12_000);
        self.play_rest_until = self.move_at;
    }

    pub fn settle(&mut self, now: u64, habit: u32) {
        self.set_pose(Action::Front, now, habit);
        self.play_at = now + 3_000;
        let walk = now.max(self.quiet_until) + 12_000 + u64::from(self.random(12_001));
        self.move_at = walk.max(self.play_rest_until);
    }

    pub fn set_pose(&mut self, pose: Action, now: u64, habit: u32) {
        self.pose = pose;
        self.schedule_pose(pose, now, habit);
    }

    fn schedule_pose(&mut self, pose: Action, now: u64, habit: u32) {
        self.planned_pose = pose;
        let extra = if pose == Action::Front {
            u64::from(habit) * 250
        } else {
            0
        };
        self.pose_at = now + 9_000 + u64::from(self.random(5_001)) + extra;
    }

    pub fn rest(&mut self, now: u64) {
        if !matches!(self.pose, Action::Front | Action::Loaf) {
            self.face_front();
        }
        // Avoid queuing back-to-back antics or a split-second resting pose.
        self.pose_at = self.pose_at.max(now + 3_000);
        self.play_at = self.play_at.max(now + 2_000);
        self.move_at = self.move_at.max(now + 2_000);
    }

    pub fn face_front(&mut self) {
        self.pose = Action::Front;
        self.planned_pose = Action::Front;
    }

    pub fn next(&self) -> u64 {
        self.pose_at.min(self.play_at).min(self.move_at)
    }

    pub fn decide(&mut self, now: u64, profile: &Profile) -> Action {
        if self.move_at <= now {
            self.move_at = now + 18_000 + u64::from(self.random(12_001));
            self.energy = self.energy.saturating_sub(22);
            if self.walks_before_run == 0 {
                self.walks_before_run = 2 + self.random(3);
                return Action::Run;
            }
            self.walks_before_run -= 1;
            return Action::Walk;
        }
        if self.play_at <= now {
            self.play_at = now + 14_000 + u64::from(self.random(6_001));
            return self.activity(profile.mood);
        }
        let alternate = |pose| {
            if pose == Action::Front {
                Action::Loaf
            } else {
                Action::Front
            }
        };
        let planned = alternate(self.planned_pose);
        self.energy = (self.energy + if planned == Action::Loaf { 12 } else { 4 }).min(100);
        self.schedule_pose(planned, now, profile.habit);
        self.pose = alternate(self.pose);
        self.pose
    }

    fn activity(&mut self, mood: u32) -> Action {
        let mut choices = [
            (Action::Look, 32),
            (Action::StarPlay, 10 + self.energy / 6 + mood / 3),
            (Action::Rest, 14 + (100 - self.energy) / 3),
            (Action::Pounce, 14 + mood / 8 + self.energy / 5),
            (Action::Wash, 20 + (100 - self.energy) / 6),
            (Action::Yawn, 12 + (100 - self.energy) / 4),
            (Action::Roll, 12 + mood / 5 + self.energy / 6),
            (Action::Flutter, 12 + self.energy / 4 + mood / 10),
            (Action::Sneeze, 20),
        ];
        let oldest = *self.gaps.iter().max().unwrap();
        for ((_, weight), gap) in choices.iter_mut().zip(self.gaps) {
            // Unseen clips go first, in a weighted random order. After the
            // opening round, protect long absences and exclude the last two.
            if gap < 2 || (oldest >= MAX_GAP && gap < oldest) {
                *weight = 0;
            }
        }
        let mut roll = self.random(choices.iter().map(|(_, w)| w).sum());
        for (index, (action, weight)) in choices.into_iter().enumerate() {
            if roll < weight {
                self.gaps = self.gaps.map(|n| n + 1);
                self.gaps[index] = 0;
                self.energy = match action {
                    Action::StarPlay | Action::Pounce | Action::Roll | Action::Flutter => {
                        self.energy.saturating_sub(12)
                    }
                    Action::Rest | Action::Yawn => (self.energy + 20).min(100),
                    _ => self.energy,
                };
                return action;
            }
            roll -= weight;
        }
        unreachable!("at least one stationary activity is eligible")
    }

    pub fn trip_ms(&mut self, action: Action, manual: bool) -> u64 {
        match (action, manual) {
            (Action::Run, true) => 1_000,
            (Action::Run, false) => 800 + u64::from(self.random(301)),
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
                    let mut r = Routine::new(seed);
                    r.energy = energy;
                    matches!(
                        r.activity(mood),
                        Action::StarPlay | Action::Roll | Action::Pounce | Action::Flutter
                    )
                })
                .count()
        };
        assert!(playful(100, 50) > playful(0, 50));
        assert!(playful(50, 100) > playful(50, 0));
    }

    #[test]
    fn weighted_draws_exclude_the_last_two_and_bound_each_absence() {
        for seed in 0..64 {
            let mut r = Routine::new(seed);
            let mut last = [None; 27];
            for turn in 0..500 {
                let action = r.activity((turn * 37) % 101);
                assert!(!matches!(
                    action,
                    Action::HighFive | Action::Chase | Action::Hover
                ));
                if let Some(previous) = last[action as usize].replace(turn) {
                    assert!(turn - previous >= 3);
                }
                if turn >= 8 {
                    assert_eq!(last.iter().flatten().count(), 9);
                    for seen in last.iter().flatten() {
                        assert!(turn - seen <= u32::from(MAX_GAP));
                    }
                }
            }
        }
    }
}
