//! Per-session simulation. Movement and semantic deadlines advance only
//! here. Inputs issue commands, rendering only samples the resulting state.
mod display;
mod input;
mod life;
mod proactive;

use crate::action::{Event, Invitation, Join, Key};
use crate::pack::Pack;
use crate::physics::{Bounds, Climb, Flight, Trip, body};
use crate::routine::{Decision, Routine};
use crate::store::{LifeRecord, Preferences, Profile};
use crate::transition::{Gait, Transition};
use crate::windows::{Contact, PvWindow, Support, Windows};

use std::sync::Arc;

const LAND_MS: u64 = 350;
const LAND_TURN_MS: u64 = LAND_MS - 167;
const PAT_MS: u64 = 700;
const PAT_RETURN_MS: u64 = 84;
const QUIET_MS: u64 = 300_000;
const HOVER_COOLDOWN_MS: u64 = 6_000;
const INVITE_COOLDOWN_MS: u64 = 45_000;
const DWELL_MS: u64 = 200;
const GREET_MS: u64 = 1000;
const PEEK_MS: u64 = 2000;
const EDGE: f64 = 10.;
const ATTACH_MS: u64 = 125;
const HANG_MS: u64 = 4_000;

#[derive(Clone, Copy, Debug)]
enum Origin {
    Auto { previous: bool },
    Reunion,
    Manual,
    Touch,
    Reply,
    Proactive,
}

#[derive(Clone, Copy)]
struct PendingHover {
    entered: u64,
    invite: bool,
}

#[derive(Clone, Copy, Debug)]
enum Mode {
    Still(Event),
    Travel {
        action: Event,
        manual: bool,
        trip: Trip,
        gait: Gait,
    },
    Pat,
    PatReturn,
    Held,
    Air(Flight, Option<Contact>),
    Land,
    Show(Key, Origin),
    Hover {
        invite: bool,
    },
    HighFive(Invitation),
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
    transition: Transition,
    pub(super) now: u64,
    pub(super) since: u64,
    routine: Routine,
    last_accrual: u64,
    pub last_decision: u64,
    pub silent: bool,
    reunion_at: Option<u64>,
    reward_after: u64,
    hover_after: u64,
    invite_after: u64,
    hovering: bool,
    pending: Option<PendingHover>,
    pub revision: u64,
    pub pack: Arc<Pack>,
    pub(super) chat: bool,
    speaking: bool,
}

impl Pet {
    #[cfg(test)]
    pub fn new(profile: Profile, bounds: Option<Bounds>, entering: bool) -> Self {
        Self::with_pack(profile, bounds, entering, crate::pack::bundled().unwrap())
    }
    #[cfg(test)]
    pub fn with_pack(
        profile: Profile,
        bounds: Option<Bounds>,
        entering: bool,
        pack: Arc<Pack>,
    ) -> Self {
        let life = LifeRecord::new(profile.seed, 1);
        Self::restore(profile, life, bounds, entering, pack)
    }

    pub fn restore(
        profile: Profile,
        life: LifeRecord,
        bounds: Option<Bounds>,
        entering: bool,
        pack: Arc<Pack>,
    ) -> Self {
        let mut pet = Self {
            routine: Routine::restore(profile.seed, life, pack.clone()),
            profile,
            replies: [0; 3],
            area: Bounds {
                left: 0.,
                top: 0.,
                right: 0.,
                bottom: 0.,
            },
            entering,
            windows: Windows::new(pack.info),
            support: None,
            left: true,
            x: 0.,
            y: 0.,
            mode: Mode::Still(Event::Front),
            transition: Transition::default(),
            now: 0,
            since: 0,
            last_accrual: 0,
            last_decision: 0,
            silent: false,
            reunion_at: None,
            reward_after: life.reward_left_ms.into(),
            hover_after: 0,
            invite_after: 0,
            hovering: false,
            pack,
            pending: None,
            revision: 0,
            chat: false,
            speaking: false,
        };
        pet.routine.refresh_mind(pet.profile.mood);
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
                    ..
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
                self.lose_support();
            }
        } else if let Mode::Air(flight, _) = self.mode {
            let age = self.now - self.since;
            let hit = self.windows.catch(flight, age, self.area, self.size());
            self.mode = Mode::Air(flight, hit);
        }
    }

    fn lose_support(&mut self) {
        self.interrupt();
        self.support = None;
        self.clamp();
        self.drop(0., false);
    }

    fn limits(&self) -> (f64, f64) {
        self.support
            .map_or((self.area.left, self.end()), |s| (s.left, s.right))
    }

    fn set_mode(&mut self, mode: Mode) {
        self.begin(mode, self.approach(mode));
    }

    fn begin(&mut self, mode: Mode, transition: Transition) {
        self.accrue();
        self.transition = transition;
        self.mode = mode;
        self.since = self.now;
    }

    fn key(&self, mode: Mode, age: u64) -> Key {
        use Event::*;
        let event = match mode {
            Mode::Show(key, _) => return key,
            Mode::Still(event) | Mode::Travel { action: event, .. } => event,
            Mode::Land => Land,
            Mode::Held => Hold,
            Mode::Air(f, _) if age >= f.glide_at() => Glide,
            Mode::Air(f, _) if f.rising() => Rise,
            Mode::Air(..) => Fall,
            Mode::Pat | Mode::PatReturn => Pat,
            Mode::Hover { .. } => Hover,
            Mode::HighFive(Invitation::Offer) => Offer,
            Mode::HighFive(Invitation::Hit) => Hit,
            Mode::Peek(_) => Peek,
            Mode::Climb(_) => Climb,
            Mode::Hang(_) => Hang,
        };
        self.pack.key(event)
    }

    fn pose(&self, mode: Mode) -> usize {
        let key = if matches!(mode, Mode::PatReturn) {
            self.pack.key(Event::Front)
        } else {
            self.key(mode, 0)
        };
        self.pack.clips[key].pose
    }

    fn current_transition(&self) -> Option<(usize, u32)> {
        if self.profile.prefs.reduced {
            return None;
        }
        if let Some(current) = self.transition.sample(self.now) {
            return Some(current);
        }
        if let Mode::Travel {
            action, trip, gait, ..
        } = self.mode
        {
            if self.now < trip.until {
                let (_, delay, index) = self.pack.steps(action).frame(gait, self.now, trip);
                return index.map(|i| (i, delay));
            }
        }
        None
    }

    fn approach(&self, mode: Mode) -> Transition {
        if self.profile.prefs.reduced || self.pack.path.tiles.is_empty() {
            return Transition::default();
        }
        let path = &self.pack.path;
        if matches!(mode, Mode::Land) {
            return path.join(
                self.pose(mode),
                self.pose(Mode::Still(Event::Front)),
                None,
                self.now + LAND_TURN_MS,
                Join { limit: 4, fps: 24 },
            );
        }
        let join = match mode {
            Mode::Still(_) if self.autonomous() => Some(Join { limit: 4, fps: 24 }),
            Mode::Show(k, Origin::Auto { .. } | Origin::Reunion) => self.pack.clips[k].auto_join,
            Mode::Show(k, Origin::Manual) if self.autonomous() => self.pack.clips[k].manual_join,
            Mode::Hover { .. } | Mode::PatReturn => Some(Join { limit: 4, fps: 48 }),
            Mode::Pat => Some(Join { limit: 2, fps: 48 }),
            _ => None,
        };
        join.map_or_else(Transition::default, |j| {
            path.join(
                self.pose(self.mode),
                self.pose(mode),
                self.current_transition(),
                self.now,
                j,
            )
        })
    }

    fn settle(&mut self) {
        self.routine.settle(self.now, self.profile.habit);
        self.begin(Mode::Still(Event::Front), Transition::default());
    }

    fn rest(&mut self) {
        self.routine.rest(self.now);
        // 正坐收势保留原有截止时间，下一次换姿从实际姿势开始。
        if !matches!(
            self.mode,
            Mode::Show(_, Origin::Auto { previous: true }) | Mode::Travel { manual: false, .. }
        ) {
            self.routine.face_front();
        }
        self.set_mode(Mode::Still(self.routine.pose));
    }

    fn clamp(&mut self) {
        self.x = self.x.clamp(self.area.left, self.end());
        self.y = self.y.clamp(self.area.top, self.floor());
    }

    // A new display or size invalidates absolute launch points and edges.
    // Keep the current visible position and discard any stale destination.
    fn reflow(&mut self) {
        self.interrupt();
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
            let pending = self.reunion_at.take();
            self.recover();
            if pending.is_some() {
                self.queue_reunion();
            }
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
        self.interrupt();
        self.support = None;
        self.x = self.area.left + (self.end() - self.area.left) * 0.82;
        self.y = self.floor();
        self.left = true;
        self.settle();
    }

    pub fn drag(&mut self, x: f64, y: f64) {
        if self.silent || !x.is_finite() || !y.is_finite() || !self.area.valid() {
            return;
        }
        if !matches!(self.mode, Mode::Held) {
            self.interrupt();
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
            let axis = |v: f64| if v.abs() < 0.35 * body { 0. } else { v };
            // 已贴边时向外甩没有横向飞行空间，保留竖直动量，不把松手当成撞墙。
            let outward = (vx < 0. && self.x - self.area.left <= EDGE)
                || (vx > 0. && self.end() - self.x <= EDGE);
            let vx = if outward { 0. } else { axis(vx) };
            let f = Flight::toss((self.x, self.y), self.size(), self.area, vx, axis(vy));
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
        if flight.horizontal() != 0. {
            self.left = flight.horizontal() < 0.;
        }
        if flight.duration_ms == 0 {
            self.touch_down(flight, None);
            return;
        }
        self.set_mode(Mode::Air(flight, None));
        self.refresh();
    }

    fn touch_down(&mut self, flight: Flight, hit: Option<Contact>) {
        if let Some(hit) = hit {
            self.x = hit.x;
            self.support = Some(hit.support);
        } else if let Some(edge) = flight.wall {
            self.x = edge;
            self.left = flight.horizontal() > 0.;
            self.climb_or_drop();
            return;
        }
        self.land(flight.manual);
    }

    fn climb_or_drop(&mut self) {
        if self.autonomous() && self.floor() - self.y >= 0.5 * self.body() {
            self.set_mode(Mode::Climb(Climb::new(self.y, self.floor(), self.body())));
        } else {
            // 余高不足一步，保留接触点，垂直落稳。
            self.drop(0., true);
        }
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
        !self.silent && !self.chat && !self.profile.prefs.paused && !self.profile.prefs.reduced
    }

    fn sync_autonomy(&mut self) {
        self.interrupt();
        if self.autonomous() {
            self.routine.settle(self.now, self.profile.habit);
            if matches!(self.mode, Mode::Still(_)) {
                self.begin(Mode::Still(Event::Front), Transition::default());
            }
        } else {
            match self.mode {
                Mode::Still(_) => self.transition = Transition::default(),
                Mode::Travel { manual: false, .. }
                | Mode::Show(..)
                | Mode::Hover { .. }
                | Mode::HighFive(_) => self.rest(),
                Mode::Peek(_) | Mode::Climb(_) | Mode::Hang(_) => self.drop(0., true),
                _ => (),
            }
        }
    }

    pub fn preferences(&mut self, prefs: Preferences) {
        self.accrue();
        self.interrupt();
        let active = self.autonomous();
        let before = self.profile.prefs;
        if (before.paused != prefs.paused || before.reduced != prefs.reduced)
            && matches!(
                self.mode,
                Mode::Show(
                    _,
                    Origin::Manual | Origin::Touch | Origin::Reply | Origin::Proactive
                ) | Mode::HighFive(_)
            )
        {
            self.rest();
        }
        let delta = self.size() - f64::from(prefs.size);
        self.profile.prefs = prefs;
        if prefs.reduced && !before.reduced {
            // 手动走跑和抚摸仍可继续。取消当前起势，恢复动效时不回放。
            self.transition = Transition::default();
            if let Mode::Travel { gait, .. } = &mut self.mode {
                gait.cancel_entry(self.now);
            }
        }
        if delta != 0. {
            // Releasing a grip starts a vertical drop at the current origin.
            // Grounded poses keep their contact line instead.
            if !matches!(self.mode, Mode::Climb(_)) {
                self.x += delta / 2.;
                self.y += if self.support.is_some() {
                    self.windows.foot(delta)
                } else {
                    delta
                };
            }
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
        if !open && matches!(self.mode, Mode::Show(_, Origin::Reply)) {
            self.rest();
        }
        self.accrue();
        self.chat = open;
        self.sync_autonomy();
    }

    fn start_trip(&mut self, action: Event, manual: bool) {
        let ms = self.routine.trip_ms(action, manual);
        self.travel(action, manual, ms);
        if !manual && matches!(self.mode, Mode::Travel { .. }) {
            self.routine.spend(
                if action == Event::Run { -12 } else { -8 },
                self.profile.mood,
            );
        }
    }

    fn travel(&mut self, action: Event, manual: bool, ms: u64) {
        let speed = self.body() * if action == Event::Run { 2.5 } else { 1. };
        if let Some(trip) = Trip::new((self.x, self.left), self.limits(), speed, self.now, ms) {
            let left = trip.sample(self.now).1;
            // 同向重新规划时，保留已经迈出的那一拍及剩余的过渡。
            let (entry, gait) = match self.mode {
                Mode::Travel {
                    action: old,
                    trip: prior,
                    gait,
                    ..
                } if old == action && self.left == left => (
                    self.transition,
                    self.pack.steps(action).current(gait, self.now, prior),
                ),
                // 遮挡突然迫使它转向，已没有进弯距离，只接出弯的三拍。
                Mode::Travel { .. } if self.left != left && !self.profile.prefs.reduced => (
                    Transition::default(),
                    self.pack.steps(action).after_turn(self.now, trip),
                ),
                _ => {
                    let entry = self.start_step(action, left);
                    (
                        entry,
                        self.pack
                            .steps(action)
                            .begin(entry.end().max(self.now), trip),
                    )
                }
            };
            self.left = left;
            self.begin(
                Mode::Travel {
                    action,
                    manual,
                    trip,
                    gait,
                },
                entry,
            );
        } else {
            self.rest();
        }
    }

    fn start_step(&self, action: Event, left: bool) -> Transition {
        let path = &self.pack.path;
        if self.profile.prefs.reduced || path.tiles.is_empty() {
            return Transition::default();
        }
        let front = self.pose(Mode::Still(Event::Front));
        let to = self.pack.clips[self.pack.key(action)].pose;
        let mut from = self.pose(self.mode);
        if left != self.left
            && path.poses[from].abs_diff(path.poses[to])
                < path.poses[front].abs_diff(path.poses[to])
        {
            from = front;
        }
        let fps = if action == Event::Run { 64 } else { 48 };
        path.join(
            from,
            to,
            self.current_transition(),
            self.now,
            Join { limit: 2, fps },
        )
    }

    fn decide(&mut self) {
        self.last_decision = self.now;
        if self.start_reunion() {
            return;
        }
        match self.routine.decide(self.now, &self.profile) {
            Decision::Wait => (),
            Decision::Pose(action) => self.set_mode(Mode::Still(action)),
            Decision::Trip(action) => self.start_trip(action, false),
            Decision::Show(key, previous) => {
                self.set_mode(Mode::Show(key, Origin::Auto { previous }))
            }
        }
    }

    fn pat_deadline(&self) -> u64 {
        let end = self.since + PAT_MS;
        let returning = end - PAT_RETURN_MS;
        if !self.autonomous() && !self.profile.prefs.reduced && self.now < returning {
            returning
        } else {
            end
        }
    }

    fn deadline(&self) -> u64 {
        match self.mode {
            Mode::Still(_) if self.speaking => u64::MAX,
            Mode::Still(_) if self.autonomous() => self
                .reunion_at
                .filter(|_| self.area.valid())
                .unwrap_or_else(|| self.routine.next())
                .max(self.now),
            Mode::Still(_) | Mode::Held => u64::MAX,
            Mode::Pat => self.pat_deadline(),
            Mode::PatReturn => self.since + PAT_RETURN_MS,
            Mode::Land => self.since + LAND_MS,
            Mode::Travel { trip, .. } => trip.until,
            Mode::Air(f, hit) => self.since + hit.map_or(f.duration_ms, |c| c.ms),
            Mode::Hang(_) => self.since + HANG_MS,
            Mode::Peek(_) => self.since + PEEK_MS,
            Mode::Climb(c) => self.since + c.duration_ms,
            Mode::Show(key, _) => self.since + self.pack.clips[key].duration,
            Mode::Hover { .. } => self.since + GREET_MS,
            Mode::HighFive(phase) => self.since + phase.duration(self.profile.prefs.reduced),
        }
    }

    /// Advance across decisions, contacts and the entry gate, without
    /// simulating any missed draw calls. Reading a frame never advances time.
    pub fn advance(&mut self, elapsed_ms: u32) {
        if self.silent {
            return;
        }
        let target = self.now + u64::from(elapsed_ms);
        while self.now < target {
            let boundary = self.deadline();
            let next = target.min(boundary).min(self.hover_deadline());
            self.now = next;
            if next == boundary || next == self.hover_deadline() {
                self.accrue();
            }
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
                        self.climb_or_drop();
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
                Mode::Hover { invite: true } if next == boundary => {
                    self.routine.rest(self.now);
                    self.invite();
                }
                Mode::Pat if next == boundary && age < PAT_MS => self.set_mode(Mode::PatReturn),
                Mode::Show(..)
                | Mode::HighFive(_)
                | Mode::Hover { .. }
                | Mode::Pat
                | Mode::PatReturn
                    if next == boundary =>
                {
                    self.rest()
                }
                Mode::Land if next == boundary => self.settle(),
                Mode::Still(_) if next == boundary => self.decide(),
                _ => (),
            }
            if next == self.hover_deadline() {
                self.greet();
            }
        }
    }
}
