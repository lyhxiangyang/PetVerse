use crate::PvFrame;
use crate::action::Action;
use crate::physics::{Bounds, Climb, Flight, SPREAD_MS, body};
use crate::store::{Preferences, Profile};
use crate::windows::{Contact, PvWindow, Support, Windows};

const STABLE_MS: u64 = 300;
const QUIET_MS: u64 = 300_000;
const DECISION_MS: u64 = 15_000;
const FIRST_IDLE_MS: u64 = 3_000;
const EDGE: f64 = 10.;
const ATTACH_MS: u64 = 125;
const HANG_MS: u64 = 4_000;

#[derive(Clone, Copy, Debug)]
enum Mode {
    Stand,
    Sit,
    Walk {
        manual: bool,
        start: f64,
        duration_ms: u64,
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
    walk_after: u64,
    reward_after: u64,
    decide_after: u64,
    first_idle: bool,
    idle_gaps: [u8; 3],
    last_walk: bool,
    chat: bool,
    energy: u32,
    rng: u64,
}

impl Pet {
    pub fn new(profile: Profile, bounds: Option<Bounds>, entering: bool) -> Self {
        let mut pet = Self {
            rng: profile.seed,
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
            mode: Mode::Stand,
            now: 0,
            since: 0,
            walk_after: 0,
            reward_after: 0,
            decide_after: DECISION_MS,
            first_idle: false,
            idle_gaps: [1; 3],
            last_walk: false,
            chat: false,
            energy: 75,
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
                if let Mode::Walk { start, .. } = &mut self.mode {
                    *start += x - self.x;
                }
                self.support = Some(support);
                self.x = x;
                self.y = support.y;
            } else {
                self.support = None;
                self.clamp();
                self.drop(0., false);
            }
        } else if let Mode::Air(flight, _) = self.mode {
            let age = self.now - self.since;
            let hit = self.windows.catch(flight, age, self.area, self.size());
            if hit.is_some_and(|c| c.ms <= age) {
                self.touch_down(flight, hit);
            } else {
                self.mode = Mode::Air(flight, hit);
            }
        }
    }

    fn limits(&self) -> (f64, f64) {
        self.support
            .map_or((self.area.left, self.end()), |s| (s.left, s.right))
    }

    fn set_mode(&mut self, mode: Mode) {
        self.mode = mode;
        self.since = self.now;
        self.first_idle = false;
        self.decide_after = self.now + DECISION_MS;
    }

    fn settle(&mut self) {
        self.set_mode(Mode::Stand);
        if self.autonomous() {
            self.first_idle = true;
            self.decide_after = self.now + FIRST_IDLE_MS;
        }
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
                if matches!(self.mode, Mode::Walk { .. }) {
                    self.set_mode(Mode::Stand);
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
            self.decide_after = self.now
                + if self.first_idle {
                    FIRST_IDLE_MS
                } else {
                    DECISION_MS
                };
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
            self.drop(vx, true);
        }
    }

    pub fn release_2d(&mut self, vx: f64, vy: f64) {
        if !matches!(self.mode, Mode::Held) {
            return;
        }
        if self.profile.prefs.reduced || !vx.is_finite() || !vy.is_finite() {
            self.drop(0., true);
            return;
        }
        let body = self.body();
        if vx.hypot(vy) >= 3. * body {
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
            self.walk_after = self.now + STABLE_MS + QUIET_MS;
        }
        self.set_mode(Mode::Land);
    }

    fn autonomous(&self) -> bool {
        !self.chat && !self.profile.prefs.paused && !self.profile.prefs.reduced
    }

    fn sync_autonomy(&mut self) {
        if self.autonomous() && self.first_idle {
            // Size-only changes keep the pending stationary introduction.
            return;
        }
        if !self.autonomous() {
            match self.mode {
                Mode::Walk { manual: false, .. } | Mode::Idle(_) => self.set_mode(Mode::Stand),
                Mode::Peek(_) | Mode::Climb(_) | Mode::Hang(_) => self.drop(0., true),
                _ => (),
            }
        }
        self.first_idle = false;
        self.decide_after = self.now + DECISION_MS;
    }

    pub fn preferences(&mut self, prefs: Preferences) {
        let delta = self.size() - f64::from(prefs.size);
        self.profile.prefs = prefs;
        if delta != 0. {
            self.x += delta / 2.;
            self.y += delta;
            self.reflow();
        } else if prefs.reduced {
            if let Mode::Air(f, _) = self.mode {
                self.drop(0., f.manual);
            }
        }
        self.sync_autonomy();
    }

    pub fn chat(&mut self, open: bool) {
        if self.chat == open {
            return;
        }
        self.chat = open;
        self.sync_autonomy();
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
            Action::Sit => self.set_mode(Mode::Sit),
            Action::Stand => self.set_mode(Mode::Stand),
            Action::Walk => self.start_walk(true),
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

    fn start_walk(&mut self, manual: bool) {
        let (left, right) = self.limits();
        let left_room = self.x - left;
        let right_room = right - self.x;
        if left_room.max(right_room) < 1.0 {
            self.set_mode(Mode::Stand);
            return;
        }
        if (if self.left { left_room } else { right_room }) < self.body() {
            self.left = left_room > right_room;
        }
        let room = if self.left { left_room } else { right_room };
        let duration_ms = ((room / self.body() * 1_000.).ceil() as u64).min(1_250);
        self.set_mode(Mode::Walk {
            manual,
            start: self.x,
            duration_ms,
        });
    }

    fn random(&mut self) -> u32 {
        // One reproducible stream per adoption. Only decisions advance it.
        self.rng = self.rng.wrapping_mul(6364136223846793005).wrapping_add(1);
        (self.rng >> 32) as u32
    }

    fn choose(&mut self) -> Action {
        let sitting = matches!(self.mode, Mode::Sit);
        self.energy = (self.energy + if sitting { 12 } else { 3 }).min(100);
        let first = self.first_idle;
        let can_walk = !first
            && !self.last_walk
            && self.now >= self.walk_after
            && self.end() - self.area.left >= self.body();
        let mut choices = [
            (Action::Look, 32),
            (
                Action::StarPlay,
                8 + self.energy / 5 + self.profile.mood / 4,
            ),
            (Action::Rest, 12 + (100 - self.energy) / 2),
            (
                Action::Sit,
                if first || sitting {
                    0
                } else {
                    16 + self.profile.habit * 2
                },
            ),
            (
                Action::Walk,
                if can_walk {
                    4 + self.energy / 6 + self.profile.mood / 10
                } else {
                    0
                },
            ),
        ];
        // Keep the last vignette out of the draw. After four missed draws
        // give a neglected one priority, avoiding long A-B-A-B runs.
        let due = self.idle_gaps.contains(&4);
        for ((_, weight), gap) in choices.iter_mut().zip(self.idle_gaps) {
            if gap == 0 || (due && gap < 4) {
                *weight = 0;
            }
        }
        let mut roll = self.random() % choices.iter().map(|(_, w)| w).sum::<u32>();
        for (index, (action, weight)) in choices.into_iter().enumerate() {
            if roll >= weight {
                roll -= weight;
                continue;
            }
            if index < self.idle_gaps.len() {
                self.idle_gaps = self.idle_gaps.map(|n| n + 1);
                self.idle_gaps[index] = 0;
            }
            return action;
        }
        unreachable!("at least one idle action is always eligible")
    }

    fn decide(&mut self) {
        let first = self.first_idle;
        let action = self.choose();
        self.last_walk = action == Action::Walk;
        match action {
            Action::Walk => {
                self.energy = self.energy.saturating_sub(25);
                self.start_walk(false);
            }
            Action::Sit => self.set_mode(Mode::Sit),
            _ => {
                self.energy = match action {
                    Action::StarPlay => self.energy.saturating_sub(12),
                    Action::Rest => (self.energy + 20).min(100),
                    _ => self.energy,
                };
                self.set_mode(Mode::Idle(action));
                // The first full decision is 15s from settling. Subsequent
                // intervals vary independently of the animation speed.
                self.decide_after = self.now
                    + if first {
                        DECISION_MS - FIRST_IDLE_MS
                    } else {
                        12_000 + u64::from(self.random() % 6_001)
                    };
            }
        }
    }

    // The clock runs through pause/chat. Hard constraints only gate choices.
    // Advance from boundary to boundary without simulating missed render frames.
    pub fn advance(&mut self, elapsed_ms: u32) {
        let target = self.now + u64::from(elapsed_ms);
        if elapsed_ms > 5_000 {
            self.now = target;
            match self.mode {
                Mode::Held => (),
                Mode::Air(f, hit) => self.touch_down(f, hit),
                Mode::Peek(_) | Mode::Climb(_) | Mode::Hang(_) => self.land(true),
                Mode::Stand | Mode::Sit => {
                    self.first_idle = false;
                    self.decide_after = target + DECISION_MS;
                }
                _ => self.set_mode(Mode::Stand),
            }
            return;
        }
        while self.now < target {
            let boundary = match self.mode {
                Mode::Stand | Mode::Sit if self.autonomous() => self.decide_after,
                Mode::Stand | Mode::Sit | Mode::Held => u64::MAX,
                Mode::Pat => self.since + 700,
                Mode::Land => self.since + 350,
                Mode::Walk { duration_ms, .. } => self.since + duration_ms,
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
                Mode::Walk { start, .. } => {
                    let dx = self.body() * age as f64 / 1_000.;
                    self.x = start + if self.left { -dx } else { dx };
                    let (left, right) = self.limits();
                    self.x = self.x.clamp(left, right);
                    if next == boundary {
                        self.set_mode(Mode::Stand);
                    }
                }
                Mode::Idle(_) if next == boundary => {
                    self.mode = Mode::Stand;
                    self.since = self.now;
                }
                Mode::Land if next == boundary => self.settle(),
                Mode::Pat if next == boundary => self.set_mode(Mode::Stand),
                Mode::Stand | Mode::Sit if next == boundary => self.decide(),
                _ => (),
            }
        }
    }

    pub fn frame(&self) -> PvFrame {
        let prefs = self.profile.prefs;
        let mut age = self.now - self.since;
        // A 4 fps idle tick must not skip the first tile of a faster gesture.
        let idle_ms = if self.autonomous() {
            self.decide_after.saturating_sub(self.now).clamp(1, 250) as u32
        } else {
            0
        };
        let (action, next_ms) = match self.mode {
            Mode::Stand => (Action::Stand, idle_ms),
            Mode::Sit => (Action::Sit, idle_ms),
            Mode::Walk { .. } => (Action::Walk, 16),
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
