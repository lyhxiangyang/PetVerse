//! One synchronous survey at a time. Eligibility counts down in awake
//! simulation time. No geometry, host availability or visit counter is saved.
use super::{Cause, Event, Flight, Mode, Origin, Pet, Transition};
use crate::{
    physics::roam::{Lift, Route},
    routine::RESTING,
    windows::{PvWindow, Survey},
};

const FRESH_MS: u64 = 150;
const RETRY_MS: u64 = 30_000;

pub(super) enum LiftLoss {
    Reset,
    Stale,
    Changed,
}

#[derive(Clone, Copy)]
enum Stage {
    Find,
    Verify(Route),
    Launch(Route),
}

#[derive(Clone, Copy)]
struct Check {
    stage: Stage,
    requested: bool,
    deadline: u64,
}

pub(super) struct Roam {
    pub(super) enabled: bool,
    pub(super) pressed: bool,
    pub(super) remaining: u64,
    check: Option<Check>,
    last: u64,
    visits: u64,
}

impl Roam {
    pub fn new(curiosity: u32) -> Self {
        Self {
            enabled: false,
            pressed: false,
            remaining: 25_000 + 100 * u64::from(100 - curiosity),
            check: None,
            last: 0,
            visits: 0,
        }
    }

    pub fn surveying(&self) -> bool {
        self.check.is_some()
    }

    pub fn requested(&self) -> bool {
        self.check.is_some_and(|check| check.requested)
    }
}

impl Pet {
    pub fn roaming_air(&self) -> bool {
        matches!(self.mode, Mode::Roam(..))
    }

    pub fn roam_enabled(&mut self, enabled: bool) {
        if self.roam.enabled != enabled {
            self.accrue();
            if !enabled {
                self.withdraw_preflight(true);
            }
            self.roam.enabled = enabled;
            if !enabled {
                self.pause_scene();
                self.cancel_survey();
            }
        }
    }

    pub fn roam_press(&mut self, pressed: bool) {
        self.roam.pressed = pressed;
        if pressed {
            self.interrupt_ledge();
            self.cancel_survey();
        }
    }

    pub(super) fn can_roam(&self) -> bool {
        self.has_motion(Event::RoamFlyReady) || self.has_motion(Event::RoamHopReady)
    }

    fn available(&self) -> bool {
        self.roam.enabled
            && !self.roam.pressed
            && !self.companion.active()
            && self.can_roam()
            && self.autonomous()
            && Survey::fits(self.area, self.size(), self.has_motion(Event::RoamFlyReady))
            && !self.hovering
            && self.pending.is_none()
            && !self.speaking
            && self.panel.is_none()
            && self.reunion_at.is_none()
            && matches!(
                self.mode,
                Mode::Still(_)
                    | Mode::Prepare(_)
                    | Mode::Show(_, _, Origin::Auto { .. })
                    | Mode::Travel { manual: false, .. }
            )
    }

    fn rested(&self) -> bool {
        let life = &self.routine.life;
        life.energy >= 35 && life.mind != RESTING
    }

    fn clear_to_move(&self) -> bool {
        self.available()
            && !self.chain.active()
            && !self.awaiting_ledge()
            && (self.support.is_some() || !self.ledge_busy())
            && self.rested()
            && self.now >= self.routine.quiet_until
            && matches!(self.mode, Mode::Still(_) | Mode::Prepare(_))
            && self.current_transition().is_none()
            && self.cue.is_none()
            && self.ride.cue().is_none()
    }

    pub(super) fn charge_roam(&mut self, elapsed: u64) {
        if self.roam.remaining != 0
            && self.available()
            && self.rested()
            && self.now >= self.routine.quiet_until
        {
            self.roam.remaining = self.roam.remaining.saturating_sub(elapsed);
        }
    }

    pub(super) fn roam_deadline(&self) -> u64 {
        if let Mode::Roam(_, expires) = self.mode {
            return expires;
        }
        if let Some(check) = self.roam.check {
            return check.deadline;
        }
        if !self.available() {
            return u64::MAX;
        }
        if self.now < self.routine.quiet_until {
            return self.routine.quiet_until;
        }
        if !self.rested() {
            // A fly-only stationary character may have no ordinary wakeups.
            if !matches!(self.mode, Mode::Still(_)) {
                return u64::MAX;
            }
            let life = &self.routine.life;
            let resting = life.mind == RESTING;
            let need = if resting { 45u32 } else { 35 };
            let credit = u64::from(need.saturating_sub(life.energy)) * 2000;
            let wait = credit
                .saturating_sub(u64::from(life.rest_ms))
                .div_ceil(if resting { 2 } else { 1 });
            return (self.last_accrual + wait).max(self.now + 1);
        }
        if self.roam.remaining > 0 {
            return self.now + self.roam.remaining;
        }
        // On a support only a later real pv_windows call can authorize exit.
        if self.support.is_none() && self.clear_to_move() {
            return self.now + 1;
        }
        u64::MAX
    }

    pub(super) fn advance_survey(&mut self) {
        if let Some(check) = &mut self.roam.check {
            if check.requested {
                self.cancel_survey();
            } else {
                check.requested = true;
                check.deadline = self.now + FRESH_MS;
            }
        } else if self.support.is_none() && self.roam.remaining == 0 && self.clear_to_move() {
            self.roam.check = Some(Check {
                stage: Stage::Find,
                requested: true,
                deadline: self.now + FRESH_MS,
            });
        }
    }

    // A drag or recovery takes over immediately, without starting a fall.
    // The next ordinary release needs a new passive window measurement.
    pub(super) fn discard_lift(&mut self) {
        if self.roaming_air() {
            self.windows.update(&[]);
            self.roam.remaining = RETRY_MS;
        }
    }

    pub fn cancel_survey(&mut self) {
        if self.roam.check.take().is_none() {
            return;
        }
        self.windows.update(&[]);
        self.roam.remaining = RETRY_MS;
        if matches!(self.mode, Mode::Prepare(_)) {
            self.begin(Mode::Still(self.routine.pose), Transition::default());
        }
    }

    pub fn expects_scene(&self) -> bool {
        self.roaming_air() || (self.roam.requested() && self.clear_to_move())
    }

    pub fn scene(&mut self, rows: Option<&[PvWindow]>) {
        let Some(rows) = rows else {
            self.cancel_survey();
            self.stop_lift(LiftLoss::Stale);
            return;
        };
        // A successful measurement refreshes the lease even for equal rows.
        self.windows.update(rows);
        let valid = |route| self.windows.confirm(route, self.area, self.size());
        if let Mode::Roam(route, _) = self.mode {
            if valid(route) {
                self.mode = Mode::Roam(route, self.now + FRESH_MS);
            } else {
                self.stop_lift(LiftLoss::Changed);
            }
            return;
        }
        let Some(check) = self.roam.check else { return };
        let (stage, delay) = match check.stage {
            Stage::Find => {
                let Some(route) = self.windows.destination(Survey {
                    area: self.area,
                    size: self.size(),
                    x: self.x,
                    fly: self.has_motion(Event::RoamFlyReady),
                    hop: self.has_motion(Event::RoamHopReady),
                    last: self.roam.last,
                }) else {
                    self.cancel_survey();
                    return;
                };
                (Stage::Verify(route), 350)
            }
            Stage::Verify(route) if valid(route) => {
                if route.goal.x != self.x {
                    self.left = route.goal.x < self.x;
                }
                let ready = match route.goal.lift {
                    Lift::Fly => Event::RoamFlyReady,
                    Lift::Hop => Event::RoamHopReady,
                };
                self.set_mode(Mode::Prepare(ready));
                (Stage::Launch(route), 620)
            }
            Stage::Launch(route) if valid(route) => {
                self.roam.check = None;
                self.interrupt();
                self.set_mode(Mode::Roam(route, self.now + FRESH_MS));
                let cost = match route.goal.lift {
                    Lift::Fly => 10,
                    Lift::Hop => 6,
                };
                self.routine.spend(-cost, self.profile.mood);
                return;
            }
            _ => {
                self.cancel_survey();
                return;
            }
        };
        // Never offer a ground survey's old list to a subsequent manual drop.
        self.windows.update(&[]);
        self.roam.check = Some(Check {
            stage,
            requested: false,
            deadline: self.now + delay,
        });
    }

    pub(super) fn stop_lift(&mut self, loss: LiftLoss) {
        if !self.roaming_air() {
            return;
        }
        // Only a reliable changed scene may still catch the fall. A
        // preference or screen reset uses the ordinary neutral landing.
        if !matches!(loss, LiftLoss::Changed) {
            self.windows.update(&[]);
        }
        self.roam.remaining = RETRY_MS;
        let cause = match loss {
            LiftLoss::Reset => Cause::Reset,
            LiftLoss::Stale | LiftLoss::Changed => Cause::Drop,
        };
        self.drop(0., false, cause);
    }

    pub(super) fn arrive(&mut self, route: Route) {
        if let Some(support) = self.windows.landing(route, self.area, self.size()) {
            self.support = Some(support);
            self.land(false, Event::LandCatchLedge);
        } else {
            self.stop_lift(LiftLoss::Changed);
        }
    }

    // Stable, bounded jitter independent of the persisted life RNG.
    fn delay(&self, min: u64, spread: u64) -> u64 {
        let n = self
            .profile
            .seed
            .wrapping_add(self.roam.visits.wrapping_mul(0x9e3779b97f4a7c15))
            .wrapping_add(u64::from(self.routine.traits.curiosity));
        min + (n ^ n.rotate_left(29)) % (spread + 1)
    }

    pub(super) fn visit(&mut self) {
        self.roam.visits = self.roam.visits.wrapping_add(1);
        self.roam.remaining = self.delay(35_000, 40_000);
    }

    pub(super) fn leave_window(&mut self, id: u64) {
        self.roam.last = id;
        self.roam.remaining = self.delay(90_000, 60_000);
    }

    pub(super) fn depart_if_due(&mut self) {
        let Some(support) = self.support else { return };
        if self.roam.remaining != 0 || !self.clear_to_move() || self.floor() <= self.y {
            return;
        }
        let left = self.x - self.area.left;
        let right = self.end() - self.x;
        self.left = left < right;
        let room = if self.left { -left } else { right };
        let flight = Flight::depart(
            (self.x, self.y),
            self.body(),
            self.floor() - self.y,
            room,
            self.can_glide(),
        );
        self.interrupt();
        self.leave_window(support.window.id);
        self.support = None;
        self.launch(flight, Cause::Depart(support.window.id));
    }
}
