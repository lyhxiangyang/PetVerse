//! Per-session simulation. Movement and semantic deadlines advance only
//! here. Inputs issue commands, rendering only samples the resulting state.
pub(crate) mod bubble;
pub(crate) mod chain;
pub(crate) mod companion;
pub(crate) mod desktop;
mod display;
pub(crate) mod echo;
#[cfg(test)]
mod events;
mod input;
pub(crate) mod ledge;
mod life;
mod motion;
mod play;
mod proactive;
mod roam;

use crate::action::{Event, Invitation, Join, Key};
use crate::pack::Pack;
use crate::physics::roam::{Lift, Route};
use crate::physics::{Bounds, Climb, Flight, Trip, body};
use crate::routine::{Decision, Routine};
use crate::store::{LifeRecord, Preferences, Profile};
use crate::transition::{Gait, Transition};
use crate::windows::{Contact, PvWindow, Support, Windows};
use motion::{Cause, Cue};
use play::{Panel, Ride, Swing};
use roam::LiftLoss;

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
    Feedback,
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
    Air(Flight, Option<Contact>, Cause),
    Prepare(Event),
    Roam(Route, u64),
    Cross(ledge::Air),
    Land(Event),
    Show(Event, Key, Origin),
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
    adjusted: bool,
    cue: Option<Cue>,
    ride: Ride,
    swing: Swing,
    panel: Option<Panel>,
    dismissed_bubble: Option<crate::PvFrameEx>,
    entering: bool,
    left: bool,
    x: f64,
    y: f64,
    mode: Mode,
    transition: Transition,
    pub(super) now: u64,
    pub(super) since: u64,
    routine: Routine,
    roam: roam::Roam,
    ledge: ledge::Ledge,
    chain: chain::Chain,
    companion: companion::Companion,
    desktop: desktop::Desktop,
    last_accrual: u64,
    pub last_decision: u64,
    pub silent: bool,
    reunion_at: Option<u64>,
    reward_after: u64,
    hover_after: u64,
    invite_after: u64,
    hovering: bool,
    pending: Option<PendingHover>,
    pub input_stamp: u64,
    pub pack: Arc<Pack>,
    pub(super) chat: bool,
    speaking: bool,
    speech_prepared: bool,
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
        let routine = Routine::restore(profile.seed, life, pack.clone());
        let mut pet = Self {
            ledge: ledge::Ledge::default(),
            chain: chain::Chain::default(),
            companion: companion::Companion::default(),
            desktop: desktop::Desktop::default(),
            roam: roam::Roam::new(routine.traits.curiosity),
            routine,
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
            adjusted: false,
            cue: None,
            ride: Ride::default(),
            swing: Swing::default(),
            panel: None,
            dismissed_bubble: None,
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
            input_stamp: crate::api::next_token().unwrap_or(0),
            chat: false,
            speaking: false,
            speech_prepared: false,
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
        self.refresh(false);
    }

    pub fn windows(&mut self, snapshot: &[PvWindow]) {
        if self.roaming_air() || matches!(self.mode, Mode::Cross(_)) || self.roam.surveying() {
            return;
        }
        // A replan that ends a trip cannot itself count as idle motion.
        let prior = self.support.filter(|_| matches!(self.mode, Mode::Still(_)));
        let x = self.x;
        self.update_windows(snapshot);
        self.sample_ride(prior, x);
        if prior.is_some()
            && self.roam.enabled
            && self.roam.remaining == 0
            && Windows::reliable(snapshot)
        {
            self.depart_if_due();
        }
    }

    // A live ticket still follows or loses support without reacting.
    pub fn windows_during_press(&mut self, snapshot: &[PvWindow]) {
        self.cancel_ride();
        self.ride.skip = false;
        self.update_windows(snapshot);
    }

    fn update_windows(&mut self, snapshot: &[PvWindow]) {
        if self.windows.update(snapshot) {
            self.refresh(true);
        }
    }

    fn refresh(&mut self, report: bool) {
        if let Some(old) = self.support {
            if let Some((support, x)) = self.windows.follow(old, self.area, self.size(), self.x) {
                if old != support || self.x != x {
                    self.clear_withdrawn();
                    self.reset_chain();
                }
                let dx = support.window.left - old.window.left;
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
                let event = if self.windows.contains(old.window.id) {
                    Event::LedgeBlocked
                } else {
                    Event::LedgeLost
                };
                self.lose_support(report.then_some(event));
            }
        } else if let Mode::Air(flight, _, cause) = self.mode {
            let age = self.now - self.since;
            let hit = match cause {
                Cause::Depart(id) => {
                    self.windows
                        .catch_except(flight, age, self.area, self.size(), id)
                }
                _ => self.windows.catch(flight, age, self.area, self.size()),
            };
            self.mode = Mode::Air(flight, hit, cause);
        }
    }

    fn lose_support(&mut self, event: Option<Event>) {
        self.leave_window(self.support());
        self.interrupt();
        self.support = None;
        self.clamp();
        self.drop(
            0.,
            false,
            if event.is_some() {
                Cause::Drop
            } else {
                Cause::Reset
            },
        );
        if let Some(event) = event {
            self.cue(event);
        }
    }

    fn has_room(&self) -> bool {
        let (lo, hi) = self.limits();
        (self.x - lo).max(hi - self.x) >= 1.
    }

    fn limits(&self) -> (f64, f64) {
        self.support
            .map_or((self.area.left, self.end()), |s| (s.left, s.right))
    }

    fn set_mode(&mut self, mode: Mode) {
        self.begin(mode, self.approach(mode));
    }

    fn begin(&mut self, mode: Mode, transition: Transition) {
        self.finish_desktop();
        self.accrue();
        self.cancel_play();
        self.chain.mode_change();
        self.ledge_change(mode);
        self.swing = Swing::default();
        self.cue = None;
        self.transition = transition;
        self.mode = mode;
        self.since = self.now;
    }

    fn event(mode: Mode, age: u64) -> Event {
        use Event::*;
        match mode {
            Mode::Show(event, ..) | Mode::Prepare(event) => event,
            Mode::Cross(_) => CrossAir,
            Mode::Roam(route, _) => match (route.goal.lift, age < route.apex_ms()) {
                (Lift::Fly, true) => RoamFlyUp,
                (Lift::Fly, false) => RoamFlyDown,
                (Lift::Hop, true) => RoamHopUp,
                (Lift::Hop, false) => RoamHopDown,
            },
            Mode::Still(event) | Mode::Travel { action: event, .. } => event,
            Mode::Land(event) => event,
            Mode::Held => Hold,
            Mode::Air(f, ..) if age >= f.glide_at() => Glide,
            Mode::Air(f, ..) if f.vertical() < 0. && age < f.apex_ms() => Rise,
            Mode::Air(..) => Fall,
            Mode::Pat | Mode::PatReturn => Pat,
            Mode::Hover { .. } => Hover,
            Mode::HighFive(Invitation::Offer) => Offer,
            Mode::HighFive(Invitation::Hit) => Hit,
            Mode::Peek(_) => Peek,
            Mode::Climb(_) => Climb,
            Mode::Hang(_) => Hang,
        }
    }

    fn key(&self, mode: Mode, age: u64) -> Key {
        match mode {
            Mode::Show(_, key, _) => key,
            _ => self.pack.key(Self::event(mode, age)),
        }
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
        if let Mode::Land(event) = mode {
            if self.pack.binding(event).is_none() && self.pack.binding(Event::Land).is_none() {
                return Transition::default();
            }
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
            Mode::Show(_, k, Origin::Auto { .. } | Origin::Reunion) => self.pack.clips[k].auto_join,
            Mode::Show(_, k, Origin::Manual) if self.autonomous() => self.pack.clips[k].manual_join,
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
            Mode::Show(_, _, Origin::Auto { previous: true }) | Mode::Travel { manual: false, .. }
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
        self.reset_ledge();
        self.interrupt();
        // A visit belongs to the surface on which it began. Geometry
        // changes cannot complete a pending dwell or a withdrawn offer.
        self.hovering = false;
        if matches!(
            self.mode,
            Mode::Hover { .. } | Mode::HighFive(Invitation::Offer)
        ) {
            self.rest();
            self.transition = Transition::default();
        }
        if self.support.is_some() {
            self.refresh(false);
            return;
        }
        self.clamp();
        match self.mode {
            Mode::Held => (),
            Mode::Roam(..) => self.stop_lift(LiftLoss::Reset),
            Mode::Air(f, _, Cause::CrossReset) => self.drop(0., f.manual, Cause::CrossReset),
            Mode::Air(f, ..) => self.drop(0., f.manual, Cause::Reset),
            Mode::Peek(_) | Mode::Climb(_) | Mode::Hang(_) => self.drop(0., true, Cause::Reset),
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
        self.reset_desktop();
        if !first {
            self.desktop_space();
        }
        self.area = area;
        if first {
            let pending = self.reunion_at.take();
            self.recover();
            if pending.is_some() {
                self.queue_reunion();
            }
            if self.entering && !self.profile.prefs.reduced {
                self.y = (self.y - self.body() * 0.6).max(self.area.top);
                self.drop(0., false, Cause::Entry);
            }
            self.entering = false;
        } else {
            // Existing support is rechecked against the new work area.
            // Never project an old screen's airborne catches onto the new one.
            if self.support.is_none() {
                self.windows.update(&[]);
            }
            self.reflow();
        }
    }

    pub fn recover(&mut self) {
        self.take_desktop_control();
        self.interrupt();
        self.discard_cross();
        self.discard_lift();
        self.support = None;
        self.x = self.area.left + (self.end() - self.area.left) * 0.82;
        self.y = self.floor();
        self.left = true;
        self.settle();
    }

    fn autonomous(&self) -> bool {
        !self.silent && !self.chat && !self.profile.prefs.paused && !self.profile.prefs.reduced
    }

    fn sync_autonomy(&mut self) {
        self.reset_ledge();
        self.interrupt();
        self.stop_lift(LiftLoss::Reset);
        if let Mode::Air(mut f, _, cause) = self.mode {
            f.grip(self.now - self.since, self.can_grip(), self.floor());
            self.mode = Mode::Air(f, None, cause);
            self.refresh(false);
        }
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
                Mode::Peek(_) | Mode::Climb(_) | Mode::Hang(_) => self.drop(0., true, Cause::Reset),
                _ => (),
            }
        }
    }

    pub fn preferences(&mut self, prefs: Preferences) {
        self.reset_desktop();
        self.accrue();
        self.interrupt();
        let active = self.autonomous();
        let before = self.profile.prefs;
        if (before.paused != prefs.paused || before.reduced != prefs.reduced)
            && matches!(
                self.mode,
                Mode::Show(
                    _,
                    _,
                    Origin::Manual
                        | Origin::Touch
                        | Origin::Reply
                        | Origin::Proactive
                        | Origin::Feedback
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
        } else if prefs.reduced && !before.reduced {
            if let Mode::Air(f, ..) = self.mode {
                self.drop(0., f.manual, Cause::Reset);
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
        if !open
            && matches!(
                self.mode,
                Mode::Show(_, _, Origin::Reply | Origin::Feedback)
            )
        {
            self.rest();
        }
        self.accrue();
        self.chat = open;
        self.sync_autonomy();
        if open && matches!(self.mode, Mode::Still(_)) && !self.silent {
            self.show(Event::ChatOpen, Origin::Feedback);
        }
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
        let eligible = self.ground_opportunity();
        let decision = self
            .routine
            .decide_with(self.now, &self.profile, |routine| {
                eligible
                    && self
                        .companion
                        .offer(self.now, &self.profile, routine, &self.pack)
            });
        if self.companion.active() {
            self.renew_stamp();
        }
        match decision {
            Decision::Wait => (),
            Decision::Pose(action) => self.set_mode(Mode::Still(action)),
            Decision::Trip(action) => self.start_trip(action, false),
            Decision::Show(event, key, previous) => {
                self.set_mode(Mode::Show(event, key, Origin::Auto { previous }))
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
            Mode::Prepare(_) => u64::MAX,
            Mode::Cross(air) => self.since + air.end(self.floor()),
            Mode::Still(_) if self.companion.active() => self.companion.end(),
            Mode::Still(_) if self.desktop.busy() || self.desktop.quiet_input() => u64::MAX,
            Mode::Still(_) if self.chain.active() => u64::MAX,
            Mode::Still(_) | Mode::Hover { .. } if self.hold_routine() => u64::MAX,
            Mode::Roam(route, _) => self.since + route.duration_ms(),
            Mode::Still(_) if self.speaking || self.panel.is_some() || self.roam.surveying() => {
                u64::MAX
            }
            Mode::Still(_) if self.autonomous() => self
                .reunion_at
                .filter(|_| self.area.valid())
                .unwrap_or_else(|| self.routine.next())
                .max(self.now),
            Mode::Still(_) | Mode::Held => u64::MAX,
            Mode::Pat => self.pat_deadline(),
            Mode::PatReturn => self.since + PAT_RETURN_MS,
            Mode::Land(_) => self.since + LAND_MS,
            Mode::Travel { trip, .. } => trip.until,
            Mode::Air(f, hit, _) => self.since + hit.map_or(f.duration_ms, |c| c.ms),
            Mode::Hang(_) => self.since + HANG_MS,
            Mode::Peek(_) => self.since + PEEK_MS,
            Mode::Climb(c) => self.since + c.duration_ms,
            Mode::Show(event, key, _) => {
                self.since
                    + self.pack.clips[key].duration.min(match event {
                        Event::InviteTimeout => 600,
                        Event::ChatOpen => 1_000,
                        _ => u64::MAX,
                    })
            }
            Mode::Hover { .. } => (self.since + GREET_MS).max(self.now),
            Mode::HighFive(Invitation::Offer) => self.since + self.offer_timing().end,
            Mode::HighFive(Invitation::Hit) => self.since + self.offer_timing().hit_end,
        }
    }

    /// Advance across decisions, contacts and the entry gate, without
    /// simulating any missed draw calls. Reading a frame never advances time.
    pub fn advance(&mut self, elapsed_ms: u32) {
        if self.silent {
            return;
        }
        let target = self.now + u64::from(elapsed_ms);
        self.check_cross_step(target);
        if elapsed_ms > 150 {
            self.stop_lift(LiftLoss::Stale);
        }
        if elapsed_ms > 0 {
            self.dismissed_bubble = None;
        }
        while self.now < target {
            if matches!(self.mode, Mode::Roam(_, expires) if expires <= self.now) {
                self.stop_lift(LiftLoss::Stale);
                continue;
            }
            let survey = self.roam_deadline();
            let boundary = self.deadline();
            let reaction = self.reaction_at();
            let next = target
                .min(self.desktop.deadline())
                .min(boundary)
                .min(survey)
                .min(self.hover_deadline())
                .min(self.play_deadline())
                .min(self.ledge_deadline())
                .min(self.chain.deadline())
                .min(reaction);
            self.charge_roam(next - self.now);
            self.charge_ledge(next - self.now);
            self.now = next;
            self.advance_desktop();
            self.chain.expire(next);
            self.advance_play();
            self.advance_ledge();
            if self.cue.is_some_and(|c| c.end <= next) {
                self.cue = None;
            }
            if next == boundary || next == self.hover_deadline() || next == survey {
                self.accrue();
            }
            if next == survey && !self.roaming_air() {
                self.advance_survey();
            }
            let age = self.now - self.since;
            let attach = |from: f64, to: f64| {
                let u = age.min(ATTACH_MS) as f64 / ATTACH_MS as f64;
                to + (from - to) * (1. - u).powi(2)
            };
            match self.mode {
                Mode::Cross(air) => self.advance_cross(air, age, next == boundary),
                Mode::Roam(route, _) => {
                    (self.x, self.y) = route.position(age);
                    if next == boundary {
                        self.arrive(route);
                    }
                }
                Mode::Air(f, hit, cause) => {
                    (self.x, self.y) = f.position(age);
                    self.clamp();
                    if next == boundary {
                        self.touch_down(f, hit, cause);
                    }
                }
                Mode::Hang(start) => {
                    self.y = attach(start, self.area.top);
                    if next == boundary {
                        self.drop(0., true, Cause::Drop);
                        self.cue(Event::HangDrop);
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
                        self.land(true, Event::LandClimb);
                    }
                }
                Mode::Travel { trip, .. } => {
                    (self.x, self.left) = trip.sample(self.now);
                    let (left, right) = self.limits();
                    self.x = self.x.clamp(left, right);
                    self.track_corner();
                    if next == boundary {
                        self.rest();
                        if self.support.is_none() {
                            self.start_visit();
                        }
                    }
                }
                Mode::Hover { invite: true } if next == boundary => {
                    self.routine.rest(self.now);
                    self.invite(true);
                }
                Mode::HighFive(Invitation::Offer) if next == boundary => {
                    if !self.show(Event::InviteTimeout, Origin::Feedback) {
                        self.rest();
                    }
                }
                Mode::Pat if next == boundary && age < PAT_MS => self.set_mode(Mode::PatReturn),
                Mode::Show(Event::Part, _, Origin::Touch) if next == boundary => self.finish_part(),
                Mode::Show(..)
                | Mode::HighFive(_)
                | Mode::Hover { .. }
                | Mode::Pat
                | Mode::PatReturn
                    if next == boundary =>
                {
                    self.rest()
                }
                Mode::Land(_) if next == boundary => {
                    self.settle();
                    self.start_visit();
                }
                Mode::Still(_) if self.companion.active() && next == boundary => {
                    self.advance_companion()
                }
                Mode::Still(_)
                    if next == boundary
                        && next != self.hover_deadline()
                        && !self.roam.surveying()
                        && !self.hold_routine() =>
                {
                    self.decide()
                }
                _ => (),
            }
            if next == reaction && next < boundary {
                self.react();
            }
            if next == self.hover_deadline() {
                self.greet();
            }
        }
    }
}
