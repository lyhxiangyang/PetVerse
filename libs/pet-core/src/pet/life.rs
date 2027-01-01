//! Business state at input and semantic boundaries. Rendering is read-only.
use super::{Cause, Event, LifeRecord, Mode, Origin, Pet};
use crate::life::PvLifeSnapshot;

impl Pet {
    pub fn updated_mind(&self, prior: u32, mood: u32, energy: u32) -> u32 {
        self.routine.traits.mind(prior, mood, energy)
    }
    pub fn accrue(&mut self) {
        let elapsed = self.now - self.last_accrual;
        self.last_accrual = self.now;
        if elapsed > 0 && self.autonomous() {
            self.routine.accrue(
                elapsed,
                matches!(self.mode, Mode::Still(_)),
                &mut self.profile,
            );
        }
    }

    pub fn record(&self) -> LifeRecord {
        LifeRecord {
            quiet_left_ms: self.routine.quiet_until.saturating_sub(self.now) as u32,
            reward_left_ms: self.reward_after.saturating_sub(self.now) as u32,
            ..self.routine.life
        }
    }

    pub fn apply_record(&mut self, life: LifeRecord) {
        self.reward_after = self.now + u64::from(life.reward_left_ms);
        let until = self.now + u64::from(life.quiet_left_ms);
        self.routine.shorten_quiet(self.now, until);
        self.routine.life = life;
    }

    /// A confirmed hit grows the play share. A pat grows the remaining
    /// share, including when an older client has advanced the total.
    pub fn reward_candidate(&self, hit: bool) -> Option<(u32, u32, LifeRecord)> {
        if !self.reward_due() {
            return None;
        }
        let mood = (self.profile.mood + 5).min(100);
        let habit = (self.profile.habit + 1).min(20);
        let mut life = self.record();
        let before = life.play_habit;
        if hit {
            life.play_habit = (before + 1).min(habit);
        } else if habit == self.profile.habit {
            life.play_habit = before.saturating_sub(1);
        }
        if (mood, habit, life.play_habit) == (self.profile.mood, self.profile.habit, before) {
            return None;
        }
        life.mind = self.routine.traits.mind(life.mind, mood, life.energy);
        life.reward_left_ms = 5000;
        life.mood_ms = 0;
        Some((mood, habit, life))
    }

    pub fn snapshot(&self, save_pending: bool) -> PvLifeSnapshot {
        let life = self.record();
        PvLifeSnapshot {
            days: life.days,
            phase: match life.days {
                1..=90 => 1,
                91..=365 => 2,
                _ => 3,
            },
            activity: self.routine.traits.activity,
            curiosity: self.routine.traits.curiosity,
            mood: self.profile.mood,
            energy: life.energy,
            calm_habit: self.profile.habit - life.play_habit,
            play_habit: life.play_habit,
            mind: life.mind,
            flags: u32::from(self.reunion_at.is_some())
                | (u32::from(matches!(self.mode, Mode::Show(_, _, Origin::Reunion))) << 1)
                | (u32::from(self.silent) << 2)
                | (u32::from(save_pending) << 3),
            quiet_left_ms: life.quiet_left_ms,
            reward_left_ms: life.reward_left_ms,
        }
    }

    pub fn set_silent(&mut self, silent: bool) {
        if self.silent == silent {
            return;
        }
        self.accrue();
        self.interrupt();
        self.hovering = false;
        self.reset_desktop();
        self.silent = silent;
        if silent {
            self.reset_ledge();
            self.stop_lift(super::LiftLoss::Reset);
            match self.mode {
                Mode::Held | Mode::Hang(_) | Mode::Peek(_) | Mode::Climb(_) => {
                    self.drop(0., true, Cause::Reset)
                }
                Mode::Air(..) | Mode::Land(_) | Mode::Still(_) => (),
                _ => self.rest(),
            }
            // Do not expose or resume a discarded overlay while all
            // frame flags (including TRANSITION) are suppressed.
            self.transition = Default::default();
        } else {
            self.routine.rest(self.now);
        }
    }

    pub fn can_reunite(&self) -> bool {
        self.autonomous()
            && !self.desktop.busy()
            && !self.chain.active()
            && !self.companion.active()
            && self.panel.is_none()
            && !self.roam.surveying()
            && (self.has_motion(Event::ReunionCalm) || self.has_motion(Event::ReunionPlay))
            && self.now >= self.routine.quiet_until
            && (!self.hovering || (self.pending.is_some() && self.hover_deadline() > self.now))
            && matches!(self.mode, Mode::Still(_))
    }

    pub fn queue_reunion(&mut self) {
        if self.can_reunite() {
            self.reunion_at = Some(self.now + 750);
        }
    }

    pub fn cancel_reunion(&mut self) {
        self.reunion_at = None;
        if matches!(self.mode, Mode::Show(_, _, Origin::Reunion)) {
            self.rest();
        }
    }

    pub(super) fn start_reunion(&mut self) -> bool {
        if self.reunion_at.take().is_none() {
            return false;
        }
        if self.area.valid() && self.can_reunite() {
            if let Some(event) = self
                .preferred_reunion()
                .or_else(|| self.routine.reunion(self.profile.habit))
            {
                self.show(event, Origin::Reunion);
            }
        }
        true
    }
}
