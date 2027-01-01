//! Only motion decides contacts. An optional reaction can temporarily
//! replace the drawing, but cannot change the trajectory or its clock.
use super::{ATTACH_MS, Climb, Contact, EDGE, Event, Flight, LAND_MS, Mode, Pet, QUIET_MS};

const WAIT_MS: u64 = 1200;

#[derive(Clone, Copy, Debug)]
pub(super) enum Cause {
    Entry,
    Place { soft: bool },
    Throw,
    Drop,
    Depart(u64),
    Reset,
    CrossReset,
}

#[derive(Clone, Copy)]
pub(super) struct Cue {
    pub event: Event,
    pub start: u64,
    pub end: u64,
}

impl Pet {
    pub(super) fn cue(&mut self, event: Event) {
        self.cue = None;
        if self.silent || self.profile.prefs.reduced || matches!(self.mode, Mode::Land(_)) {
            return;
        }
        let Some(binding) = self.pack.binding(event) else {
            return;
        };
        let limit = match self.mode {
            Mode::Peek(_) | Mode::Hang(_) => ATTACH_MS,
            Mode::Climb(_) => 200,
            Mode::Travel { .. } => 80,
            _ => 180,
        };
        let duration = self.pack.clips[binding.clip].duration.min(limit);
        self.cue = Some(Cue {
            event,
            start: self.now,
            end: self.now + duration,
        });
    }

    // A deadline strictly after the current sample is consumed once even
    // when advancing a long interval. Hard contacts win on the same tick.
    pub(super) fn reaction_at(&self) -> u64 {
        let future = |t: u64| if t > self.now { t } else { u64::MAX };
        match self.mode {
            Mode::Air(f, ..) => {
                let at = |t| future(self.since.saturating_add(t));
                at(f.apex_ms()).min(at(f.wall_ms()))
            }
            Mode::Held
                if !self.swing.used
                    && !self.profile.prefs.reduced
                    && self.has_motion(Event::DragWait) =>
            {
                future(self.since + WAIT_MS)
            }
            Mode::Travel { action, trip, .. }
                if !self.profile.prefs.reduced && self.has_motion(Event::TravelTurn) =>
            {
                trip.turn_at()
                    .map_or(u64::MAX, |t| future(t + self.pack.steps(action).turn_ms()))
            }
            _ => u64::MAX,
        }
    }

    fn wall_event(f: Flight) -> Event {
        if f.wall_rising() {
            Event::AirWallUp
        } else {
            Event::AirWallDown
        }
    }

    pub(super) fn react(&mut self) {
        let event = match self.mode {
            Mode::Air(f, ..) if self.now - self.since == f.wall_ms() => Self::wall_event(f),
            Mode::Air(f, ..) if f.ceiling() => Event::AirCeiling,
            Mode::Air(..) => Event::AirApex,
            Mode::Held => Event::DragWait,
            Mode::Travel { .. } => Event::TravelTurn,
            _ => return,
        };
        self.cue(event);
    }

    pub fn drag(&mut self, x: f64, y: f64) {
        if self.silent || !x.is_finite() || !y.is_finite() || !self.area.valid() {
            return;
        }
        if !matches!(self.mode, Mode::Held) {
            self.take_desktop_control();
            let event = match self.mode {
                Mode::Air(..) | Mode::Roam(..) | Mode::Cross(_) => Some(Event::DragCatch),
                Mode::Peek(_) | Mode::Hang(_) | Mode::Climb(_) => Some(Event::DragUnhook),
                _ if self.support.is_some() => Some(Event::DragLift),
                _ => None,
            };
            self.interrupt();
            self.discard_lift();
            self.discard_cross();
            self.support = None;
            self.set_mode(Mode::Held);
            if let Some(event) = event {
                self.cue(event);
            }
        }
        self.x = x;
        self.y = y;
        self.clamp();
        self.sample_swing();
    }

    pub fn cancel_drag(&mut self) {
        if matches!(self.mode, Mode::Held) {
            self.drop(0., true, Cause::Reset);
        }
    }

    // The legacy horizontal samples remain useful to check the independent
    // drop curve. Capture loss and real releases use distinct public inputs.
    #[cfg(test)]
    pub fn release(&mut self, vx: f64) {
        if matches!(self.mode, Mode::Held) {
            if vx.abs() < 3. * self.body() {
                self.place();
            } else {
                self.drop(vx, true, Cause::Drop);
            }
        }
    }

    pub fn release_2d(&mut self, vx: f64, vy: f64) {
        if !matches!(self.mode, Mode::Held) {
            return;
        }
        if !vx.is_finite() || !vy.is_finite() {
            self.cancel_drag();
            return;
        }
        let body = self.body();
        if vx.hypot(vy) >= 3. * body {
            if self.profile.prefs.reduced {
                self.cancel_drag();
                return;
            }
            let axis = |v: f64| if v.abs() < 0.35 * body { 0. } else { v };
            let outward = (vx < 0. && self.x - self.area.left <= EDGE)
                || (vx > 0. && self.end() - self.x <= EDGE);
            let vx = if outward { 0. } else { axis(vx) };
            let f = Flight::project(
                (self.x, self.y),
                self.size(),
                self.area,
                (vx, axis(vy)),
                self.can_glide(),
                self.can_grip(),
            );
            let event = if f.vertical() < 0. {
                Some(Event::ThrowUp)
            } else if f.vertical() > 0. {
                Some(Event::ThrowDown)
            } else if f.horizontal() != 0. {
                Some(Event::ThrowLevel)
            } else {
                None
            };
            self.launch(
                f,
                if event.is_some() {
                    Cause::Throw
                } else {
                    Cause::Drop
                },
            );
            if let Some(event) = event {
                self.cue(event);
            }
            return;
        }

        let left = self.x - self.area.left;
        let right = self.end() - self.x;
        let high = self.floor() - self.y > EDGE;
        let top = self.y - self.area.top <= EDGE;
        let side = left.min(right) <= EDGE;
        if !high && side {
            self.land(true, Event::LandSoft);
        } else if high && (top || side) {
            // Top has exclusive priority, even for an actor without Hang.
            let skill = if top { Event::Hang } else { Event::Peek };
            if self.autonomous() && self.has_motion(skill) {
                self.left = right < left;
                self.set_mode(if top {
                    Mode::Hang(self.y)
                } else {
                    Mode::Peek(self.x)
                });
            } else {
                self.place();
            }
            self.cue(if top {
                Event::PlaceTop
            } else {
                Event::PlaceSide
            });
        } else {
            self.place();
        }
    }

    fn place(&mut self) {
        if let Some(s) = self
            .windows
            .placement(self.x, self.y, self.area, self.size())
        {
            self.support = Some(s);
            self.land(true, Event::LandPlaceLedge);
        } else {
            let soft = self.floor() - self.y <= EDGE;
            self.drop(0., true, Cause::Place { soft });
        }
    }

    pub(super) fn can_glide(&self) -> bool {
        !self.profile.prefs.reduced && self.has_motion(Event::Glide)
    }

    pub(super) fn can_grip(&self) -> bool {
        self.autonomous() && self.has_motion(Event::Climb)
    }

    pub(super) fn drop(&mut self, vx: f64, manual: bool, cause: Cause) {
        let f = Flight::drop(
            (self.x, self.y),
            self.body(),
            (self.floor() - self.y).max(0.),
            vx,
            manual,
            !matches!(cause, Cause::CrossReset) && self.can_glide(),
        );
        self.launch(f, cause);
    }

    pub(super) fn launch(&mut self, flight: Flight, cause: Cause) {
        if flight.horizontal() != 0. {
            self.left = flight.horizontal() < 0.;
        }
        if flight.duration_ms == 0 {
            self.touch_down(flight, None, cause);
            return;
        }
        self.set_mode(Mode::Air(flight, None, cause));
        self.refresh(false);
    }

    pub(super) fn touch_down(&mut self, flight: Flight, hit: Option<Contact>, cause: Cause) {
        if let Some(hit) = hit {
            self.x = hit.x;
            self.support = Some(hit.support);
        } else if let Some(edge) = flight.wall {
            self.x = edge;
            self.left = flight.horizontal() > 0.;
            self.climb();
            self.cue(Self::wall_event(flight));
            return;
        }

        let (speed, glided) = flight.impact();
        let event = match cause {
            Cause::Entry => Event::LandEntry,
            Cause::Reset | Cause::CrossReset => Event::Land,
            _ if hit.is_some() => Event::LandCatchLedge,
            _ if speed >= 5. => Event::LandHard,
            _ if glided => Event::LandGlide,
            Cause::Place { soft: true } => Event::LandSoft,
            Cause::Throw if flight.duration_ms > 0 => Event::LandThrow,
            _ => Event::Land,
        };
        self.land(flight.manual, event);
    }

    fn climb(&mut self) {
        self.set_mode(Mode::Climb(Climb::new(self.y, self.floor(), self.body())));
    }

    pub(super) fn climb_or_drop(&mut self) {
        if self.can_grip() && self.floor() - self.y >= 0.5 * self.body() {
            self.climb();
        } else {
            self.drop(0., true, Cause::Drop);
        }
    }

    pub(super) fn land(&mut self, manual: bool, event: Event) {
        self.companion.landed(self.now, self.support.is_none());
        self.y = self.support.map_or(self.floor(), |s| s.y);
        self.adjusted = false;
        if self.support.is_some() {
            self.visit();
        }
        if manual {
            self.routine.quiet_until(self.now + LAND_MS + QUIET_MS);
        }
        self.set_mode(Mode::Land(event));
    }
}
