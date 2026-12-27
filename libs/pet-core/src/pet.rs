use crate::PvFrame;
use crate::action::Action;
use crate::physics::{Bounds, Flight, SPREAD_MS};
use crate::store::{Preferences, Profile};

const STABLE_MS: u64 = 300;
const QUIET_MS: u64 = 300_000;
const DECISION_MS: u64 = 15_000;

#[derive(Clone, Copy, Debug)]
enum Mode {
    Stand,
    Sit,
    Walk { manual: bool },
    Pat,
    Held,
    Air(Flight),
    Land,
}

pub(crate) struct Pet {
    pub profile: Profile,
    pub replies: [usize; 3],
    area: Bounds,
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
            left: true,
            x: 0.,
            y: 0.,
            mode: Mode::Stand,
            now: 0,
            since: 0,
            walk_after: 0,
            reward_after: 0,
            decide_after: DECISION_MS,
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
        self.size() * 5.0 / 6.0
    }

    fn floor(&self) -> f64 {
        self.area.floor(self.size())
    }

    fn end(&self) -> f64 {
        self.area.end(self.size())
    }

    fn set_mode(&mut self, mode: Mode) {
        self.mode = mode;
        self.since = self.now;
        self.decide_after = self.now + DECISION_MS;
    }

    fn clamp(&mut self) {
        self.x = self.x.clamp(self.area.left, self.end());
        self.y = match self.mode {
            Mode::Held | Mode::Air(_) => self.y.clamp(self.area.top, self.floor()),
            _ => self.floor(),
        };
        if let Mode::Air(flight) = self.mode {
            if self.y >= self.floor() {
                self.land(flight.manual);
            }
        }
    }

    pub fn bounds(&mut self, area: Bounds) {
        let first = !self.area.valid();
        self.area = area;
        if first {
            self.recover();
            if self.entering && !self.profile.prefs.reduced {
                self.y = (self.y - self.body() * 0.6).max(self.area.top);
                if self.y < self.floor() {
                    let drop = Flight::new(self.body(), self.floor() - self.y, 0., false);
                    self.set_mode(Mode::Air(drop));
                }
            }
            self.entering = false;
        } else {
            self.clamp();
        }
    }

    pub fn recover(&mut self) {
        self.x = self.area.left + (self.end() - self.area.left) * 0.82;
        self.y = self.floor();
        self.left = true;
        self.set_mode(Mode::Stand);
    }

    pub fn drag(&mut self, x: f64, y: f64) {
        if !x.is_finite() || !y.is_finite() || !self.area.valid() {
            return;
        }
        if !matches!(self.mode, Mode::Held) {
            self.set_mode(Mode::Held);
        }
        self.x = x;
        self.y = y;
        self.clamp();
    }

    pub fn release(&mut self, vx: f64) {
        if !matches!(self.mode, Mode::Held) {
            return;
        }
        let height = self.floor() - self.y;
        if height <= 0. {
            self.land(true);
            return;
        }
        let flight = Flight::new(self.body(), height, vx, true);
        if flight.drift(250) != 0. {
            self.left = vx < 0.;
        }
        self.set_mode(Mode::Air(flight));
    }

    fn land(&mut self, manual: bool) {
        self.y = self.floor();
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
        if !self.autonomous() && matches!(self.mode, Mode::Walk { manual: false }) {
            self.set_mode(Mode::Stand);
        }
        self.decide_after = self.now + DECISION_MS;
    }

    pub fn preferences(&mut self, prefs: Preferences) {
        let delta = self.size() - f64::from(prefs.size);
        self.profile.prefs = prefs;
        self.x += delta / 2.;
        self.y += delta;
        self.clamp();
        self.sync_autonomy();
    }

    pub fn chat(&mut self, open: bool) {
        self.chat = open;
        self.sync_autonomy();
    }

    pub fn gesture(&mut self, action: Action) -> bool {
        if matches!(self.mode, Mode::Held | Mode::Air(_)) {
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
        let left_room = self.x - self.area.left;
        let right_room = self.end() - self.x;
        if left_room.max(right_room) < 1.0 {
            self.set_mode(Mode::Stand);
            return;
        }
        if (if self.left { left_room } else { right_room }) < self.body() {
            self.left = left_room > right_room;
        }
        self.set_mode(Mode::Walk { manual });
    }

    fn random(&mut self) -> u32 {
        // One reproducible stream per adoption. Only decisions advance it.
        self.rng = self.rng.wrapping_mul(6364136223846793005).wrapping_add(1);
        (self.rng >> 32) as u32
    }

    fn decide(&mut self) {
        let sitting = matches!(self.mode, Mode::Sit);
        self.energy = (self.energy + if sitting { 12 } else { 3 }).min(100);
        let stand = 45 + self.energy / 5 + self.random() % 35;
        let sit = 45 + (100 - self.energy) / 4 + self.profile.habit + self.random() % 35;
        let can_walk = self.now >= self.walk_after && self.end() - self.area.left >= self.body();
        let walk = if can_walk {
            25 + self.energy / 4 + self.profile.mood / 5 + self.random() % 35
        } else {
            0
        };
        if walk > stand.max(sit) {
            self.energy = self.energy.saturating_sub(25);
            self.start_walk(false);
        } else {
            self.set_mode(if sit > stand { Mode::Sit } else { Mode::Stand });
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
                Mode::Air(f) => self.land(f.manual),
                Mode::Stand | Mode::Sit => self.decide_after = target + DECISION_MS,
                _ => self.set_mode(Mode::Stand),
            }
            return;
        }
        while self.now < target {
            let age = self.now - self.since;
            let boundary = match self.mode {
                Mode::Stand | Mode::Sit if self.autonomous() => self.decide_after,
                Mode::Stand | Mode::Sit | Mode::Held => u64::MAX,
                Mode::Pat => self.since + 700,
                Mode::Land => self.since + 350,
                Mode::Walk { .. } => self.since + 1_250,
                Mode::Air(f) => self.since + f.contact_ms(age, self.floor() - self.y),
            };
            let next = target.min(boundary);
            let dt = next - self.now;
            self.now = next;
            match self.mode {
                Mode::Air(f) => {
                    self.x += f.drift(age + dt) - f.drift(age);
                    self.x = self.x.clamp(self.area.left, self.end());
                    self.y += f.drop(age + dt) - f.drop(age);
                    if next == boundary || self.y >= self.floor() {
                        self.land(f.manual);
                    }
                }
                Mode::Walk { .. } => {
                    let dx = self.body() * dt as f64 / 1_000.;
                    self.x += if self.left { -dx } else { dx };
                    self.clamp();
                    if next == boundary || self.x == self.area.left || self.x == self.end() {
                        self.set_mode(Mode::Stand);
                    }
                }
                Mode::Land | Mode::Pat if next == boundary => self.set_mode(Mode::Stand),
                Mode::Stand | Mode::Sit if next == boundary => self.decide(),
                _ => (),
            }
        }
    }

    pub fn frame(&self) -> PvFrame {
        let prefs = self.profile.prefs;
        let mut age = self.now - self.since;
        let idle_ms = if self.autonomous() { 250 } else { 0 };
        let (action, next_ms) = match self.mode {
            Mode::Stand => (Action::Stand, idle_ms),
            Mode::Sit => (Action::Sit, idle_ms),
            Mode::Walk { .. } => (Action::Walk, 16),
            Mode::Pat => (Action::Pat, 42),
            Mode::Held => (Action::Hold, if prefs.reduced { 0 } else { 42 }),
            Mode::Air(f) if f.glide && age >= SPREAD_MS => {
                age -= SPREAD_MS;
                (Action::Glide, 16)
            }
            Mode::Air(_) => (Action::Fall, 16),
            Mode::Land => (Action::Land, 42),
        };
        PvFrame {
            x: self.x,
            y: self.y,
            size: self.size(),
            action: action as u32,
            tile: action.tile(age, prefs.reduced),
            facing_left: self.left.into(),
            next_ms,
            mood: self.profile.mood,
            adopted: 1,
            paused: prefs.paused.into(),
            reduced: prefs.reduced.into(),
        }
    }
}
