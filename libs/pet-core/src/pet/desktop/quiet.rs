//! K01–K06. A change of cadence may get one glance, never a new
//! destination. General companionship is stationary, with no input inference.
use super::*;

#[derive(Default)]
pub(super) struct Visit {
    started: bool,
    pub(super) paused: bool,
    beat: bool,
    pub(super) approached: bool,
    after: u64,
}
impl Visit {
    pub fn interrupt(&mut self) {
        self.started = false;
        self.paused = false;
        self.beat = false;
    }
}

impl Pet {
    fn quiet_pose(&self) -> Event {
        if (self.desktop.record.preference() == CALM || self.routine.traits.activity < 55)
            && self.has_motion(Event::Rest)
        {
            Event::Rest
        } else {
            Event::Front
        }
    }

    fn lie_down(&mut self, scene: u32) {
        let hold = if scene == WRITING { 12_000 } else { 3_500 };
        self.present_beat(scene, REST, 3, self.quiet_pose(), hold);
    }

    pub(super) fn observe_quiet(&mut self, i: Input, lane: Lane) {
        if self.desktop.record.options & QUIET == 0 {
            return;
        }
        let pause = i.flags & PAUSE != 0;
        let paused = self.desktop.quiet.paused;
        self.desktop.quiet.paused = pause;
        if self.desktop.quiet.started {
            if self
                .desktop
                .current
                .is_some_and(|b| b.phase == REST && b.scene == WRITING)
            {
                if pause && !paused && self.has_motion(Event::IdleLook) {
                    self.present_beat(WRITING, LOOK, 4, Event::IdleLook, 600);
                } else if !pause
                    && !self.desktop.quiet.beat
                    && i.flags & BEAT != 0
                    && self.has_motion(Event::IdleWave)
                {
                    self.desktop.quiet.beat = true;
                    self.present_beat(WRITING, LOOK, 5, Event::IdleWave, 500);
                }
            } else if !pause && paused && self.desktop.current.is_some_and(|b| b.stage == 4) {
                self.lie_down(WRITING);
            }
            return;
        }
        if pause {
            self.desktop.since = self.now;
            return;
        }
        let precise = self.desktop.exact;
        let delay = match (precise, self.desktop.record.preference()) {
            (true, CALM) => 1600,
            (true, PLAY) => 1000,
            (true, _) => 1200,
            (false, CALM) => 2200,
            (false, PLAY) => 1500,
            _ => 1800,
        };
        if self.desktop.busy()
            || (precise && self.desktop.quiet.approached)
            || self.now < self.desktop.quiet.after
            || self.now - self.desktop.since < delay
            || !self.has_motion(Event::IdleLook)
        {
            return;
        }
        // Charge the opportunity at onset, even if the user interrupts
        // immediately. No new destination in one continuous writing run.
        let rest = match self.desktop.record.preference() {
            PLAY => 0,
            CALM => 60_000,
            _ => 30_000,
        };
        self.desktop.quiet.after =
            self.now + 120_000 + rest + 1000 * u64::from(100 - self.routine.traits.curiosity);
        self.desktop.quiet.started = true;
        self.desktop.quiet.approached = precise;
        let scene = if precise { WRITING } else { NEAR };
        self.present_beat(scene, LOOK, 1, Event::IdleLook, 800);
        if precise && self.has_motion(Event::Walk) && self.routine.life.energy >= 35 {
            let range = self.body() * (0.55 + f64::from(self.routine.traits.curiosity) / 200.);
            // Keep the whole swept square in one verified lane. Do not
            // recompute the target as the caret wraps or the user resumes.
            let center = (i.caret.left + i.caret.right - self.size()) / 2.;
            let target = center
                .clamp(self.x - range, self.x + range)
                .clamp(lane.left, lane.right);
            if (target - self.x).abs() >= 8. {
                if let Some(b) = &mut self.desktop.current {
                    b.end_x = target;
                }
            }
        }
    }

    pub(super) fn advance_quiet(&mut self, b: Beat) {
        match b.phase {
            LOOK if b.stage == 1 && b.end_x != b.start_x && !self.desktop.quiet.paused => {
                self.left = b.end_x < b.start_x;
                self.present_beat(b.scene, WALK, 2, Event::Walk, 1000);
                if let Some(step) = &mut self.desktop.current {
                    step.end_x = b.end_x;
                }
            }
            LOOK | WALK => self.lie_down(b.scene),
            _ => {
                self.finish_desktop();
            }
        }
    }
}
