//! Count qualified awake time independently of posture, six-intent
//! decisions and return travel. Window time commits on a fresh sample.
use super::*;
use crate::routine::{PLAYFUL, RESTING};

#[derive(Default)]
pub(super) struct Visit {
    place: Option<Place>,
    threshold: u64,
    elapsed: u64,
    pending: u64,
    wide: bool,
    spent: bool,
    pub(super) pointed: bool,
}

#[derive(Clone, Copy, PartialEq)]
enum Place {
    Window(u64),
    Corner(bool),
}

impl Visit {
    pub(super) fn interrupted(&mut self) {
        if self.elapsed + self.pending >= self.threshold {
            self.spent = true;
        }
    }

    pub(super) fn gap(&mut self) {
        self.interrupted();
        self.pending = 0;
        self.wide = false;
    }

    pub(super) fn cancel(&mut self) {
        self.spent = true;
        self.pointed = true;
    }

    fn due(&self) -> bool {
        self.place.is_some() && !self.spent && self.elapsed + self.pending >= self.threshold
    }
}

impl Pet {
    fn night(&self) -> bool {
        self.ledge.local.is_some_and(|base| {
            let hour = (base + self.now as i64).rem_euclid(86_400_000) / 3_600_000;
            !(7..21).contains(&hour)
        })
    }

    fn corner(&self) -> Option<bool> {
        let left = self.x - self.area.left;
        let right = self.end() - self.x;
        (self.support.is_none()
            && self.area.valid()
            && self.y == self.floor()
            && self.area.bottom - self.area.top >= self.size()
            && self.area.right - self.area.left >= self.size()
            && left.min(right) >= 0.
            && left.min(right) <= 0.25 * self.body() + EPS)
            .then_some(right < left)
    }

    pub(in crate::pet) fn at_corner(&self) -> bool {
        self.corner().is_some()
    }

    // Called only on a settled landing or travel stop, not on recover,
    // reflow, wall grip, pose change, or a repeated host observation.
    pub(in crate::pet) fn start_visit(&mut self) {
        if !self.ledge.enabled {
            return;
        }
        let place = self
            .support
            .map(|s| Place::Window(s.window.id))
            .or_else(|| self.corner().map(Place::Corner));
        if self.ledge.visit.place == place {
            return;
        }
        let available = match place {
            Some(Place::Window(_)) => {
                self.has_motion(Event::LedgeFish) || self.has_motion(Event::LedgeNap)
            }
            Some(Place::Corner(_)) => self.has_motion(Event::CornerNest),
            None => false,
        };
        let traits = self.routine.traits;
        let threshold = 7_000
            + 15 * u64::from(100 - traits.curiosity)
            + 5 * u64::from(100 - traits.activity)
            + 1_000 * u64::from(self.night());
        self.ledge.visit = Visit {
            place,
            threshold,
            spent: !available,
            wide: self
                .support
                .is_some_and(|s| s.right - s.left + EPS >= 0.60 * self.body()),
            ..Visit::default()
        };
        if self.support.is_some() {
            self.ledge.sampled = Some(self.now);
        }
    }

    fn qualifying(&self) -> bool {
        let visit = &self.ledge.visit;
        if visit.spent || !self.quiet_scene() || self.play_cue().is_some() || self.cue.is_some() {
            return false;
        }
        match visit.place {
            Some(Place::Window(id)) => {
                self.support() == id
                    && visit.wide
                    && matches!(
                        self.mode,
                        Mode::Still(_)
                            | Mode::Travel { manual: false, .. }
                            | Mode::Show(_, _, Origin::Auto { .. })
                    )
            }
            Some(Place::Corner(left)) => {
                self.corner() == Some(left)
                    && matches!(
                        self.mode,
                        Mode::Still(_) | Mode::Show(_, _, Origin::Auto { .. })
                    )
            }
            None => false,
        }
    }

    pub(in crate::pet) fn charge_ledge(&mut self, dt: u64) {
        if !self.ledge.enabled || !self.qualifying() {
            return;
        }
        let visit = &mut self.ledge.visit;
        if self.support.is_some() {
            if self
                .ledge
                .sampled
                .is_some_and(|at| self.now + dt <= at + SAMPLE_GAP)
            {
                visit.pending += dt;
            }
        } else {
            visit.elapsed += dt;
        }
    }

    pub(super) fn visit_deadline(&self) -> u64 {
        if !self.qualifying() {
            return u64::MAX;
        }
        let visit = &self.ledge.visit;
        if let Some(at) = self.ledge.sampled.filter(|_| self.support.is_some()) {
            // No polling. A due opportunity can briefly defer a regular
            // decision only until the existing support lease runs out.
            if visit.due() && self.now <= at + SAMPLE_GAP {
                return at + SAMPLE_GAP + 1;
            }
            return u64::MAX;
        }
        if self.support.is_some() {
            return u64::MAX;
        }
        if visit.elapsed < visit.threshold {
            return self.now + visit.threshold - visit.elapsed;
        }
        if self.still_scene() && self.ledge.drawing.is_none() {
            return self
                .now
                .max(self.ledge.after)
                .min(self.now + 16_000u64.saturating_sub(visit.elapsed));
        }
        if matches!(self.mode, Mode::Still(_)) && self.current_transition().is_some() {
            return self.transition.end();
        }
        u64::MAX
    }

    pub(in crate::pet) fn hold_routine(&self) -> bool {
        self.ledge_busy()
            || (self.ledge.enabled
                && self.ledge.visit.due()
                && self.still_scene()
                && self.ledge.after <= self.now
                && self
                    .ledge
                    .sampled
                    .is_some_and(|at| self.now <= at + SAMPLE_GAP))
    }

    pub(super) fn corner_due(&mut self) {
        if self.support.is_some() || !self.ledge.visit.due() {
            return;
        }
        if self.ledge.visit.elapsed >= 16_000 {
            self.ledge.visit.spent = true;
        } else if self.ledge.after <= self.now
            && self.still_scene()
            && self.ledge.drawing.is_none()
            && matches!(self.ledge.visit.place, Some(Place::Corner(_)))
        {
            self.ledge.visit.spent = true;
            if let Some(token) = next_token() {
                self.ledge.stage = Stage::Corner(token, self.now);
            }
        }
    }

    pub(super) fn verify_corner(&mut self) -> Result<(), i32> {
        self.ledge.stage = Stage::Idle;
        let left = self.corner().ok_or(REJECTED)?;
        if !self.still_scene() || self.ledge.visit.place != Some(Place::Corner(left)) {
            return Err(REJECTED);
        }
        self.perform_scene(Event::CornerNest, left);
        Ok(())
    }

    fn window_event(&self) -> Option<Event> {
        use Event::{LedgeFish as Fish, LedgeNap as Nap};
        let energy = self.routine.life.energy as i32;
        let mind = self.routine.life.mind;
        let night = self.night();
        let event = if energy <= 55 || mind == RESTING || (!self.has_motion(Fish) && night) {
            Nap
        } else if energy >= 75 || !self.has_motion(Nap) {
            Fish
        } else {
            let seed = self.profile.seed;
            let bias = ((seed ^ seed.rotate_left(29)) % 7) as i32 - 3;
            let score = energy
                + (self.profile.mood as i32 - 65).div_euclid(5)
                + 4 * i32::from(mind == PLAYFUL)
                - 5 * i32::from(night)
                + bias;
            if score >= 65 { Fish } else { Nap }
        };
        self.has_motion(event).then_some(event)
    }

    fn perform_scene(&mut self, event: Event, left: bool) {
        self.ledge.visit.spent = true;
        self.ledge.after = self.now + 20_000;
        self.ledge.sides.clear(self.now);
        self.draw_scene(event, left);
    }

    pub(super) fn observe_visit(&mut self, s: Support, still: bool) {
        let wide = s.right - s.left + EPS >= 0.60 * self.body();
        let visit = &mut self.ledge.visit;
        if visit.place != Some(Place::Window(s.window.id)) {
            return;
        }
        if !still || !wide {
            visit.gap();
            if self
                .ledge
                .drawing
                .is_some_and(|(c, _)| matches!(c.event, Event::LedgeNap | Event::LedgeFish))
            {
                self.ledge.drawing = None;
            }
        } else {
            visit.elapsed += std::mem::take(&mut visit.pending);
        }
        visit.wide = wide;
        if visit.elapsed >= 16_000 {
            visit.spent = true;
        }
        if !visit.due()
            || !still
            || !wide
            || self.now < self.ledge.after
            || !self.still_scene()
            || self.ledge.drawing.is_some()
        {
            return;
        }
        self.accrue();
        self.ledge.visit.spent = true;
        if let Some(event) = self.window_event() {
            let diff = (self.x - s.left) - (s.right - self.x);
            self.perform_scene(
                event,
                if diff.abs() <= EPS {
                    self.left
                } else {
                    diff > 0.
                },
            );
        }
    }
}
