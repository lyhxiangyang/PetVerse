use crate::PvFrame;
use crate::action::Action;
use crate::physics::{Bounds, Climb, Flight, SPREAD_MS, Trip, body};
use crate::routine::Routine;
use crate::store::{Preferences, Profile};
use crate::windows::{Contact, PvWindow, Support, Windows};

const LAND_MS: u64 = 350;
const QUIET_MS: u64 = 300_000;
const HOVER_COOLDOWN_MS: u64 = 6_000;
const EDGE: f64 = 10.;
const ATTACH_MS: u64 = 125;
const HANG_MS: u64 = 4_000;

#[derive(Clone, Copy, Debug)]
enum Mode {
    Still,
    Travel {
        action: Action,
        manual: bool,
        trip: Trip,
    },
    Pat,
    Held,
    Air(Flight, Option<Contact>),
    Land,
    Idle(Action),
    Peek(f64),
    Climb(Climb),
    Hang(f64),
}

pub(crate) struct Pet {
    pub profile: Profile,
    pub replies: [usize; 3],
    area: Bounds,
    windows: Windows,
    support: Option<Support>,
    entering: bool,
    left: bool,
    x: f64,
    y: f64,
    mode: Mode,
    now: u64,
    since: u64,
    routine: Routine,
    reward_after: u64,
    hover_after: u64,
    hovering: bool,
    chat: bool,
}

impl Pet {
    pub fn new(profile: Profile, bounds: Option<Bounds>, entering: bool) -> Self {
        let mut pet = Self {
            routine: Routine::new(profile.seed),
            profile,
            replies: [0; 3],
            area: Bounds {
                left: 0.,
                top: 0.,
                right: 0.,
                bottom: 0.,
            },
            entering,
            windows: Windows::default(),
            support: None,
            left: true,
            x: 0.,
            y: 0.,
            mode: Mode::Still,
            now: 0,
            since: 0,
            reward_after: 0,
            hover_after: 0,
            hovering: false,
            chat: false,
        };
        if let Some(area) = bounds {
            pet.bounds(area);
        }
        pet
    }

    fn size(&self) -> f64 {
        f64::from(self.profile.prefs.size)
    }

    fn body(&self) -> f64 {
        body(self.size())
    }

    fn floor(&self) -> f64 {
        self.area.floor(self.size())
    }

    fn end(&self) -> f64 {
        self.area.end(self.size())
    }

    pub fn support(&self) -> u64 {
        self.support.map_or(0, |s| s.window.id)
    }

    pub fn set_windows(&mut self, windows: Windows) {
        self.windows = windows;
        self.refresh();
    }

    pub fn windows(&mut self, snapshot: &[PvWindow]) {
        if self.windows.update(snapshot) {
            self.refresh();
        }
    }

    fn refresh(&mut self) {
        if let Some(old) = self.support {
            if let Some((support, x)) = self.windows.follow(old, self.area, self.size(), self.x) {
                self.support = Some(support);
                self.x = x;
                self.y = support.y;
                if let Mode::Travel {
                    action,
                    manual,
                    trip,
                } = &mut self.mode
                {
                    let dx = support.window.left - old.window.left;
                    // A translation must not restart a trip or turn around
                    // early just because another snapshot arrived mid-stride.
                    if (support.left - old.left - dx).abs() < 1e-6
                        && (support.right - old.right - dx).abs() < 1e-6
                    {
                        trip.translate(dx);
                    } else {
                        let (action, manual, ms) = (*action, *manual, trip.until - self.now);
                        self.travel(action, manual, ms);
                    }
                }
            } else {
                self.support = None;
                self.clamp();
                self.drop(0., false);
            }
        } else if let Mode::Air(flight, _) = self.mode {
            let age = self.now - self.since;
            let hit = self.windows.catch(flight, age, self.area, self.size());
            self.mode = Mode::Air(flight, hit);
        }
    }

    fn limits(&self) -> (f64, f64) {
        self.support
            .map_or((self.area.left, self.end()), |s| (s.left, s.right))
    }

    fn set_mode(&mut self, mode: Mode) {
        self.mode = mode;
        self.since = self.now;
    }

    fn settle(&mut self) {
        self.routine.settle(self.now, self.profile.habit);
        self.set_mode(Mode::Still);
    }

    fn rest(&mut self) {
        self.routine.rest(self.now);
        self.set_mode(Mode::Still);
    }

    fn clamp(&mut self) {
        self.x = self.x.clamp(self.area.left, self.end());
        self.y = self.y.clamp(self.area.top, self.floor());
    }

    // A new display or size invalidates absolute launch points and edges.
    // Keep the current visible position and discard any stale destination.
    fn reflow(&mut self) {
        if self.support.is_some() {
            self.refresh();
            return;
        }
        self.clamp();
        match self.mode {
            Mode::Held => (),
            Mode::Air(f, _) => self.drop(0., f.manual),
            Mode::Peek(_) | Mode::Climb(_) | Mode::Hang(_) => self.drop(0., true),
            _ => {
                self.y = self.floor();
                if matches!(self.mode, Mode::Travel { .. }) {
                    self.rest();
                }
            }
        }
    }

    pub fn bounds(&mut self, area: Bounds) {
        if area == self.area {
            return;
        }
        let first = !self.area.valid();
        self.area = area;
        if first {
            self.recover();
            if self.entering && !self.profile.prefs.reduced {
                self.y = (self.y - self.body() * 0.6).max(self.area.top);
                self.drop(0., false);
            }
            self.entering = false;
        } else {
            self.reflow();
        }
    }

    pub fn recover(&mut self) {
        self.support = None;
        self.x = self.area.left + (self.end() - self.area.left) * 0.82;
        self.y = self.floor();
        self.left = true;
        self.settle();
    }

    pub fn drag(&mut self, x: f64, y: f64) {
        if !x.is_finite() || !y.is_finite() || !self.area.valid() {
            return;
        }
        if !matches!(self.mode, Mode::Held) {
            self.support = None;
            self.set_mode(Mode::Held);
        }
        self.x = x;
        self.y = y;
        self.clamp();
    }

    pub fn release(&mut self, vx: f64) {
        if matches!(self.mode, Mode::Held) {
            if vx.abs() < 3. * self.body() {
                self.place();
            } else {
                self.drop(vx, true);
            }
        }
    }

    pub fn release_2d(&mut self, vx: f64, vy: f64) {
        if !matches!(self.mode, Mode::Held) {
            return;
        }
        if !vx.is_finite() || !vy.is_finite() {
            self.drop(0., true);
            return;
        }
        let body = self.body();
        if vx.hypot(vy) >= 3. * body {
            if self.profile.prefs.reduced {
                self.drop(0., true);
                return;
            }
            let axis = |v: f64| {
                if v.abs() < 1.5 * body {
                    0.
                } else {
                    v.clamp(-8. * body, 8. * body)
                }
            };
            let f = Flight::toss((self.x, self.y), self.size(), self.area, axis(vx), axis(vy));
            self.launch(f);
            return;
        }
        let height = self.floor() - self.y;
        let left = self.x - self.area.left;
        let right = self.end() - self.x;
        if self.autonomous() && height > EDGE && self.y - self.area.top <= EDGE {
            self.left = right < left;
            self.set_mode(Mode::Hang(self.y));
        } else if self.autonomous() && left.min(right) <= EDGE && height > EDGE {
            self.left = right < left;
            self.set_mode(Mode::Peek(self.x));
        } else if height <= EDGE && left.min(right) <= EDGE {
            self.land(true);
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
            self.land(true);
        } else {
            self.drop(0., true);
        }
    }

    fn drop(&mut self, vx: f64, manual: bool) {
        let flight = Flight::drop(
            (self.x, self.y),
            self.body(),
            self.floor() - self.y,
            vx,
            manual,
        );
        self.launch(flight);
    }

    fn launch(&mut self, flight: Flight) {
        if flight.duration_ms == 0 {
            self.land(flight.manual);
            return;
        }
        if flight.horizontal() != 0. {
            self.left = flight.horizontal() < 0.;
        }
        self.set_mode(Mode::Air(flight, None));
        self.refresh();
    }

    fn touch_down(&mut self, flight: Flight, hit: Option<Contact>) {
        if let Some(hit) = hit {
            self.x = hit.x;
            self.support = Some(hit.support);
        }
        self.land(flight.manual);
    }

    fn land(&mut self, manual: bool) {
        self.y = self.support.map_or(self.floor(), |s| s.y);
        if manual {
            // Independent of the landing clip. A pat can interrupt the clip.
            self.routine.quiet_until(self.now + LAND_MS + QUIET_MS);
        }
        self.set_mode(Mode::Land);
    }

    fn autonomous(&self) -> bool {
        !self.chat && !self.profile.prefs.paused && !self.profile.prefs.reduced
    }

    fn sync_autonomy(&mut self) {
        if self.autonomous() {
            self.routine.settle(self.now, self.profile.habit);
        } else {
            match self.mode {
                Mode::Travel { manual: false, .. } | Mode::Idle(_) => self.rest(),
                Mode::Peek(_) | Mode::Climb(_) | Mode::Hang(_) => self.drop(0., true),
                _ => (),
            }
        }
    }

    pub fn preferences(&mut self, prefs: Preferences) {
        let active = self.autonomous();
        let delta = self.size() - f64::from(prefs.size);
        self.profile.prefs = prefs;
        if delta != 0. {
            self.x += delta / 2.;
            self.y += if self.support.is_some() {
                crate::windows::foot(delta)
            } else {
                delta
            };
            self.reflow();
        } else if prefs.reduced {
            if let Mode::Air(f, _) = self.mode {
                self.drop(0., f.manual);
            }
        }
        if active != self.autonomous() {
            self.sync_autonomy();
        }
    }

    pub fn chat(&mut self, open: bool) {
        if self.chat == open {
            return;
        }
        self.chat = open;
        self.sync_autonomy();
    }

    pub fn hover(&mut self, inside: bool) {
        if self.hovering == inside {
            return;
        }
        self.hovering = inside;
        if !inside || !self.autonomous() || self.now < self.hover_after {
            return;
        }
        if matches!(
            self.mode,
            Mode::Still | Mode::Idle(_) | Mode::Travel { manual: false, .. }
        ) {
            self.hover_after = self.now + HOVER_COOLDOWN_MS;
            self.set_mode(Mode::Idle(Action::Hover));
        }
    }

    pub fn gesture(&mut self, action: Action) -> bool {
        if matches!(
            self.mode,
            Mode::Held | Mode::Air(..) | Mode::Peek(_) | Mode::Climb(_) | Mode::Hang(_)
        ) {
            return false;
        }
        match action {
            Action::Pat => self.set_mode(Mode::Pat),
            Action::Front | Action::Sit | Action::Stand => {
                self.routine.rest(self.now);
                self.routine.set_pose(action, self.now, self.profile.habit);
                self.set_mode(Mode::Still);
            }
            Action::Walk | Action::Run => self.start_trip(action, true),
            _ => return false,
        }
        true
    }

    pub fn reward_due(&mut self) -> bool {
        if self.now < self.reward_after {
            return false;
        }
        self.reward_after = self.now + 5_000;
        true
    }

    fn start_trip(&mut self, action: Action, manual: bool) {
        let ms = self.routine.trip_ms(action, manual);
        self.since = self.now;
        self.travel(action, manual, ms);
    }

    fn travel(&mut self, action: Action, manual: bool, ms: u64) {
        let speed = self.body() * if action == Action::Run { 2.5 } else { 1. };
        if let Some(trip) = Trip::new((self.x, self.left), self.limits(), speed, self.now, ms) {
            self.left = trip.sample(self.now).1;
            self.mode = Mode::Travel {
                action,
                manual,
                trip,
            };
        } else {
            self.rest();
        }
    }

    fn decide(&mut self) {
        let action = self.routine.decide(self.now, &self.profile);
        match action {
            Action::Walk | Action::Run => self.start_trip(action, false),
            Action::Front | Action::Loaf => self.set_mode(Mode::Still),
            _ => self.set_mode(Mode::Idle(action)),
        }
    }

    // The clock runs through pause/chat. Hard constraints only gate choices.
    // Advance from boundary to boundary without simulating missed render frames.
    pub fn advance(&mut self, elapsed_ms: u32) {
        let target = self.now + u64::from(elapsed_ms);
        while self.now < target {
            let boundary = match self.mode {
                Mode::Still if self.autonomous() => self.routine.next().max(self.now),
                Mode::Still | Mode::Held => u64::MAX,
                Mode::Pat => self.since + 700,
                Mode::Land => self.since + LAND_MS,
                Mode::Travel { trip, .. } => trip.until,
                Mode::Air(f, hit) => self.since + hit.map_or(f.duration_ms, |c| c.ms),
                Mode::Hang(_) => self.since + HANG_MS,
                Mode::Peek(_) => self.since + Action::Peek.cycle_ms(),
                Mode::Climb(c) => self.since + c.duration_ms,
                Mode::Idle(action) => self.since + action.cycle_ms(),
            };
            let next = target.min(boundary);
            self.now = next;
            let age = self.now - self.since;
            let attach = |from: f64, to: f64| {
                let u = age.min(ATTACH_MS) as f64 / ATTACH_MS as f64;
                to + (from - to) * (1. - u).powi(2)
            };
            match self.mode {
                Mode::Air(f, hit) => {
                    (self.x, self.y) = f.position(age);
                    self.clamp();
                    if next == boundary {
                        self.touch_down(f, hit);
                    }
                }
                Mode::Hang(start) => {
                    self.y = attach(start, self.area.top);
                    if next == boundary {
                        self.drop(0., true);
                    }
                }
                Mode::Peek(start) => {
                    self.x = attach(
                        start,
                        if self.left {
                            self.end()
                        } else {
                            self.area.left
                        },
                    );
                    if next == boundary {
                        if self.floor() - self.y >= 0.5 * self.body() {
                            self.set_mode(Mode::Climb(Climb::new(
                                self.y,
                                self.floor(),
                                self.body(),
                            )));
                        } else {
                            self.drop(0., true);
                        }
                    }
                }
                Mode::Climb(c) => {
                    self.y = c.position(age).min(self.floor());
                    if next == boundary {
                        self.land(true);
                    }
                }
                Mode::Travel { trip, .. } => {
                    (self.x, self.left) = trip.sample(self.now);
                    let (left, right) = self.limits();
                    self.x = self.x.clamp(left, right);
                    if next == boundary {
                        self.rest();
                    }
                }
                Mode::Idle(_) | Mode::Pat if next == boundary => self.rest(),
                Mode::Land if next == boundary => self.settle(),
                Mode::Still if next == boundary => self.decide(),
                _ => (),
            }
        }
    }

    pub fn frame(&self) -> PvFrame {
        let prefs = self.profile.prefs;
        let mut age = self.now - self.since;
        // A 4 fps idle tick must not skip the first tile of a faster gesture.
        let idle_ms = if self.autonomous() {
            self.routine.next().saturating_sub(self.now).clamp(1, 250) as u32
        } else {
            0
        };
        let (action, next_ms) = match self.mode {
            Mode::Still => (self.routine.pose, idle_ms),
            Mode::Travel { action, .. } => (action, 16),
            Mode::Pat => (Action::Pat, 42),
            Mode::Held => (Action::Hold, if prefs.reduced { 0 } else { 42 }),
            Mode::Air(f, _) if f.glide && age >= SPREAD_MS => {
                age -= SPREAD_MS;
                (Action::Glide, 16)
            }
            Mode::Air(..) => (Action::Fall, 16),
            Mode::Land => (Action::Land, 42),
            Mode::Idle(action) => (action, action.next_tile_ms(age)),
            Mode::Peek(_) if self.x > self.area.left && self.x < self.end() => (Action::Peek, 16),
            Mode::Peek(_) => (Action::Peek, Action::Peek.next_tile_ms(age)),
            Mode::Hang(_) if self.y > self.area.top => (Action::Hang, 16),
            Mode::Hang(_) => (Action::Hang, Action::Hang.next_tile_ms(age)),
            Mode::Climb(_) => (Action::Climb, 16),
        };
        PvFrame {
            x: self.x,
            y: self.y,
            size: self.size(),
            action: action as u32,
            tile: action.tile(age, prefs.reduced || next_ms == 0),
            facing_left: self.left.into(),
            next_ms,
            mood: self.profile.mood,
            adopted: 1,
            paused: prefs.paused.into(),
            reduced: prefs.reduced.into(),
        }
    }
}
