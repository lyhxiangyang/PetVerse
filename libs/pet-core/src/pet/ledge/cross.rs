//! Three independent synchronous checks spend the menu and preparation
//! tickets. Once airborne geometry may deny success, never steer the arc.
use super::*;
use crate::pet::companion::CROSS;
use crate::{api::INTERNAL, physics::crossing_ms, windows::Contact};

type Plans = [Option<Crossing>; 2];

#[derive(Default)]
pub(super) struct Banks {
    stable: [Option<(Crossing, u64)>; 2],
    last: u64,
    single_since: Option<u64>,
}

#[derive(Clone, Copy)]
pub(super) struct Launch {
    pub(super) plan: Crossing,
    manual: bool,
}

#[derive(Default)]
pub(super) enum Stage {
    #[default]
    Idle,
    Menu(u64, Box<Plans>, u64),
    Point(u64, Crossing, u64),
    PointDue(u64, Crossing, u64),
    Ready(u64, Launch, u64),
    Due(u64, Launch, u64),
    Corner(u64, u64),
}

fn mask(plans: Plans) -> u32 {
    (u32::from(plans[0].is_some()) * DIR_LEFT) | (u32::from(plans[1].is_some()) * DIR_RIGHT)
}

fn direction(plan: Crossing) -> u32 {
    if plan.left() { DIR_LEFT } else { DIR_RIGHT }
}

impl Stage {
    pub(super) fn deadline(&self) -> u64 {
        match *self {
            Self::Idle => u64::MAX,
            Self::Menu(_, _, until) | Self::Point(_, _, until) | Self::Ready(_, _, until) => until,
            Self::Due(_, _, at) | Self::PointDue(_, _, at) | Self::Corner(_, at) => {
                at + VERIFY_MS + 1
            }
        }
    }

    pub(super) fn matches(&self, plans: Plans) -> bool {
        match *self {
            Self::Menu(_, ref locked, _) => locked
                .iter()
                .zip(plans)
                .all(|(a, b)| a.is_none_or(|a| b.is_some_and(|b| a.same(b)))),
            Self::Point(_, p, _) | Self::PointDue(_, p, _) => {
                mask(plans) == direction(p) && plans.into_iter().flatten().any(|b| p.same(b))
            }
            Self::Ready(_, launch, _) | Self::Due(_, launch, _) => {
                let p = launch.plan;
                (launch.manual || mask(plans) == direction(p))
                    && plans[usize::from(!p.left())].is_some_and(|b| p.same(b))
            }
            _ => true,
        }
    }
}

#[derive(Clone, Copy, Debug)]
pub(in crate::pet) struct Air {
    token: u64,
    plan: Crossing,
    hit: Option<Contact>,
    sampled: u64,
    promised: bool,
    manual: bool,
}

impl Air {
    pub(in crate::pet) fn end(self, floor: f64) -> u64 {
        self.hit.map_or_else(
            || crossing_ms(self.plan.route.descent(floor).unwrap().0),
            |h| h.ms,
        )
    }
}

impl Pet {
    pub(super) fn ledge_state(&self) -> PvLedgeState {
        let (token, phase, directions, contact_ms) = match self.mode {
            Mode::Cross(air) => {
                let contact = air
                    .hit
                    .map_or(0, |hit| (self.since + hit.ms - self.now) as u32);
                (air.token, PHASE_AIR, direction(air.plan), contact)
            }
            _ => match self.ledge.stage {
                Stage::Idle => (0, PHASE_IDLE, 0, 0),
                Stage::Menu(t, ref plans, _) => (t, PHASE_MENU, mask(**plans), 0),
                Stage::Point(t, p, at) => (t, PHASE_POINT, direction(p), (at - self.now) as u32),
                Stage::PointDue(t, p, _) => (t, PHASE_POINT_DUE, direction(p), 0),
                Stage::Ready(t, launch, _) => (t, PHASE_READY, direction(launch.plan), 0),
                Stage::Due(t, launch, _) => (t, PHASE_DUE, direction(launch.plan), 0),
                Stage::Corner(t, _) => (t, PHASE_CORNER, 0, 0),
            },
        };
        PvLedgeState {
            token,
            phase,
            directions,
            contact_ms,
            reserved: 0,
        }
    }

    pub(in crate::pet) fn auto_preflight(&self) -> bool {
        match self.ledge.stage {
            Stage::Point(..) | Stage::PointDue(..) => true,
            Stage::Ready(_, launch, _) | Stage::Due(_, launch, _) => !launch.manual,
            _ => false,
        }
    }

    // A declined jump also draws 1711. It has no flight ticket but the
    // already painted body still owns its one ordinary touch response.
    pub(in crate::pet) fn pointing_only(&self) -> bool {
        self.companion.enabled & CROSS != 0
            && self
                .ledge
                .drawing
                .is_some_and(|(cue, _)| cue.event == Event::CrossPoint)
    }

    pub(in crate::pet) fn withdraw_preflight(&mut self, handoff: bool) {
        let auto = self.auto_preflight();
        if !auto && !self.pointing_only() {
            return;
        }
        let old = handoff.then(|| self.display());
        if auto {
            self.ledge.stage = Stage::Idle;
            self.companion.leave_stage(self.now);
        }
        self.ledge.drawing = None;
        self.renew_stamp();
        if let Some(frame) = old {
            self.remember_frame(frame);
        }
    }

    pub(super) fn cross_available(&self) -> bool {
        self.has_motion(Event::CrossReady)
            && self.can_observe()
            && matches!(self.mode, Mode::Still(_) | Mode::Hover { .. })
            && self.cue.is_none()
            && self.ride.cue().is_none()
            && self.current_transition().is_none()
    }

    pub(super) fn observe_banks(&mut self, plans: Plans) {
        self.ledge.banks.last = self.now;
        for (slot, plan) in self.ledge.banks.stable.iter_mut().zip(plans) {
            if !slot.is_some_and(|(a, _)| plan.is_some_and(|b| a.same(b))) {
                *slot = plan.map(|p| (p, self.now));
            }
        }
    }

    pub(super) fn point(&mut self, plans: Plans) {
        if !self.has_motion(Event::CrossPoint) {
            return;
        }
        // Both directions can be open for a long time. That evidence
        // suffices for the menu, but never for a unilateral suggestion.
        let banks = &mut self.ledge.banks;
        let single = match plans {
            [Some(_), None] => Some(0),
            [None, Some(_)] => Some(1),
            _ => None,
        };
        banks.single_since = single.and_then(|i| {
            let (_, at) = banks.stable[i]?;
            Some(banks.single_since.unwrap_or(self.now).max(at))
        });
        let confirmed = banks.single_since.is_some_and(|at| self.now >= at + 1_000);
        if let Some((cue, left)) = self.ledge.drawing {
            if cue.event == Event::CrossPoint
                && (single != Some(usize::from(!left)) || !self.still_scene() || !confirmed)
            {
                self.ledge.drawing = None;
            }
        }
        let Some(i) = single else {
            return;
        };
        if self.ledge.visit.pointed || !confirmed {
            return;
        }
        // Preserve the original path unless this epoch opted into crossing.
        if self.companion.enabled & CROSS == 0 {
            self.ledge.visit.pointed = true;
        } else if !self.companion.can_point() || self.speech_prepared {
            return;
        }
        if self.still_scene() && self.ledge.drawing.is_none() {
            self.ledge.visit.pointed = true;
            if self.companion.can_point() {
                self.accrue();
                if self.choose_cross() {
                    if let (Some(plan), Some(token)) = (plans[i], next_token()) {
                        let at =
                            self.now + self.pack.clips[self.pack.key(Event::CrossPoint)].duration;
                        self.ledge.stage = Stage::Point(token, plan, at);
                        self.renew_stamp();
                        return;
                    }
                }
            }
            self.draw_scene(Event::CrossPoint, i == 0);
        }
    }

    pub(super) fn menu(&mut self, plans: Plans) -> Result<(), i32> {
        self.interrupt_ledge();
        if self.roam.enabled || !self.cross_available() {
            return Err(REJECTED);
        }
        let mut available = [None; 2];
        for (i, prior) in self.ledge.banks.stable.iter_mut().enumerate() {
            if let Some((p, at)) = *prior {
                if !plans[i].is_some_and(|b| p.same(b)) {
                    *prior = None;
                } else if self.ledge.banks.last >= at + 300
                    && self.now - self.ledge.banks.last <= SAMPLE_GAP
                {
                    available[i] = Some(p);
                }
            }
        }
        if mask(available) == 0 {
            return Err(REJECTED);
        }
        self.pending = None;
        self.hovering = false;
        if let Mode::Hover { invite } = &mut self.mode {
            *invite = false;
        }
        self.ledge.stage = Stage::Menu(
            next_token().ok_or(INTERNAL)?,
            Box::new(available),
            self.now + 12_000,
        );
        Ok(())
    }

    pub(super) fn pick(&mut self, plans: Plans, op: u32) -> Result<(), i32> {
        let stage = std::mem::take(&mut self.ledge.stage);
        let Stage::Menu(_, ref locked, _) = stage else {
            return Err(REJECTED);
        };
        if self.roam.enabled || !stage.matches(plans) || !self.cross_available() {
            self.forget_evidence();
            return Err(REJECTED);
        }
        let plan = locked[usize::from(op == RIGHT)].ok_or(REJECTED)?;
        self.ledge.stage = Stage::Ready(
            next_token().ok_or(INTERNAL)?,
            Launch { plan, manual: true },
            self.now + 420,
        );
        Ok(())
    }

    pub(super) fn launch_cross(&mut self, plans: Plans) -> Result<(), i32> {
        let auto = self.auto_preflight();
        if !self.ledge.stage.matches(plans)
            || !self.cross_available()
            || (auto && !self.may_cross())
        {
            self.withdraw_preflight(false);
            self.ledge.stage = Stage::Idle;
            self.forget_evidence();
            return Err(REJECTED);
        }
        let token = next_token().ok_or(INTERNAL)?;
        let Launch { plan, manual } = match std::mem::take(&mut self.ledge.stage) {
            Stage::PointDue(_, plan, _) => {
                let launch = Launch {
                    plan,
                    manual: false,
                };
                self.ledge.stage = Stage::Ready(token, launch, self.now + 420);
                self.renew_stamp();
                return Ok(());
            }
            Stage::Due(_, launch, _) => launch,
            _ => return Err(REJECTED),
        };
        if !manual {
            self.companion.took_off(self.now);
        }
        let hit = self.windows.cross_contact(plan, 0, self.area, self.size());
        self.interrupt();
        self.leave_window(self.support());
        self.support = None;
        self.left = plan.left();
        self.set_mode(Mode::Cross(Air {
            token,
            plan,
            hit,
            sampled: self.now,
            promised: true,
            manual,
        }));
        Ok(())
    }

    pub(super) fn clear_prediction(&mut self) {
        if let Mode::Cross(air) = &mut self.mode {
            self.windows.update(&[]);
            air.hit = None;
            air.promised = false;
        }
    }

    pub(in crate::pet) fn check_cross_step(&mut self, target: u64) {
        if let Mode::Cross(air) = self.mode {
            let crossing = air.hit.is_some_and(|hit| target >= self.since + hit.ms);
            if target - air.sampled > VERIFY_MS || (crossing && air.sampled != self.now) {
                self.clear_prediction();
            }
        }
    }

    pub(super) fn refresh_cross(&mut self, rows: &[PvWindow]) {
        let Mode::Cross(mut air) = self.mode else {
            return;
        };
        self.windows.update(rows);
        let age = self.now - self.since;
        let hit = self
            .windows
            .cross_contact(air.plan, age, self.area, self.size());
        if self.windows.cross_blocked(air.plan, age, hit, self.size()) {
            self.stop_cross();
            return;
        }
        air.sampled = self.now;
        air.hit = hit;
        air.promised &= hit.is_some_and(|h| air.plan.lands(h));
        self.mode = Mode::Cross(air);
    }

    pub(in crate::pet) fn advance_cross(&mut self, air: Air, age: u64, touchdown: bool) {
        let route = air.plan.route;
        (self.x, self.y) = route.arc(age);
        self.clamp();
        if !touchdown {
            return;
        }
        let event = if let Some(hit) = air.hit {
            self.x = hit.x;
            self.support = Some(hit.support);
            if air.promised && air.plan.lands(hit) {
                Event::CrossLand
            } else {
                Event::LandCatchLedge
            }
        } else {
            let (t, x) = route.descent(self.floor()).unwrap();
            self.x = x.clamp(self.area.left, self.end());
            if 20. * t - 24_f64.sqrt() >= 5. {
                Event::LandHard
            } else {
                Event::Land
            }
        };
        self.land(air.manual, event);
    }

    pub(in crate::pet) fn stop_cross(&mut self) {
        if let Mode::Cross(air) = self.mode {
            self.windows.update(&[]);
            self.clamp();
            self.drop(0., air.manual, Cause::CrossReset);
        }
    }
}
