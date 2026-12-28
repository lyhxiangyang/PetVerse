use crate::PvFrame;
use crate::action::{Action, HighFive};
use crate::physics::{Bounds, Climb, Flight, LEDGE_MS, MISS_MS, Trip, body};
use crate::pointer::{Play, Pointer, SAFETY, TAKEOFF_MS};
use crate::routine::Routine;
use crate::store::{Preferences, Profile};
use crate::transition::{Gait, Pose, Transition};
use crate::windows::{Contact, PvWindow, Support, Windows};

const LAND_MS: u64 = 350;
const LAND_TURN_MS: u64 = LAND_MS - 167;
const PAT_MS: u64 = 700;
const PAT_RETURN_MS: u64 = 84;
const QUIET_MS: u64 = 300_000;
const HOVER_COOLDOWN_MS: u64 = 6_000;
const INVITE_COOLDOWN_MS: u64 = 45_000;
const DWELL_MS: u64 = 200; // After the one-second greeting.
const EDGE: f64 = 10.;
const ATTACH_MS: u64 = 125;
const HANG_MS: u64 = 4_000;

#[derive(Clone, Copy, Debug)]
enum Mode {
    Still(Action),
    Travel {
        action: Action,
        manual: bool,
        trip: Trip,
        gait: Gait,
    },
    Pat,
    PatReturn,
    Held,
    Air(Flight, Option<Contact>),
    Land,
    Idle(Action),
    Perform(Action),
    Hover {
        invite: bool,
    },
    Dwell,
    HighFive(HighFive),
    Play(Play),
    Peek(f64),
    Climb(Climb),
    Hang(f64),
}

impl Mode {
    fn pose(self) -> Pose {
        match self {
            Self::Still(action) | Self::Idle(action) | Self::Perform(action) => Pose::of(action),
            Self::Travel { .. } | Self::Pat | Self::Land => Pose::Side,
            Self::Play(play) => Pose::of(play.action),
            _ => Pose::Front,
        }
    }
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
    now: u64,
    since: u64,
    routine: Routine,
    reward_after: u64,
    hover_after: u64,
    invite_after: u64,
    hovering: bool,
    pointer: Pointer,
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
            mode: Mode::Still(Action::Front),
            transition: Transition::default(),
            now: 0,
            since: 0,
            reward_after: 0,
            hover_after: 0,
            invite_after: 0,
            hovering: false,
            pointer: Pointer::default(),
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
                // 窗口缩到空中脚掌以内时，不把整只猫横向拖回新端点。纯平移和
                // 前景遮挡仍走原先的跟随、限制逻辑。
                if matches!(self.mode, Mode::Play(play) if play.action == Action::Chase
                    && (TAKEOFF_MS..625).contains(&(self.now - self.since)))
                    && support.window.right - support.window.left
                        < old.window.right - old.window.left - 1e-8
                    && ((self.x < support.left - 1e-8
                        && support.free_end(true, self.area, self.size()))
                        || (self.x > support.right + 1e-8
                            && support.free_end(false, self.area, self.size())))
                {
                    self.lose_support();
                    return;
                }
                if (x, support.y) != (self.x, self.y)
                    || (support.left, support.right) != (old.left, old.right)
                {
                    self.pointer.clear();
                }
                self.support = Some(support);
                self.x = x;
                self.y = support.y;
                if let Mode::Play(mut play) = self.mode {
                    self.fit_play(&mut play, self.now - self.since);
                    self.mode = Mode::Play(play);
                }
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
        if let Mode::Play(play) = self.mode {
            self.y -= play.height(self.now - self.since);
        }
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
        self.transition = transition;
        self.pointer.clear();
        self.mode = mode;
        self.since = self.now;
    }

    fn current_transition(&self) -> Option<(u32, u32)> {
        if self.profile.prefs.reduced {
            return None;
        }
        if let Some(frame) = self.transition.sample(self.now) {
            return Some(frame);
        }
        if let Mode::Travel {
            action, trip, gait, ..
        } = self.mode
        {
            if self.now < trip.until {
                let frame = gait.frame(action, self.now, trip);
                return (frame.0 >= 223).then_some(frame);
            }
        }
        None
    }

    fn approach(&self, mode: Mode) -> Transition {
        if self.profile.prefs.reduced {
            return Transition::default();
        }
        if matches!(mode, Mode::Land) {
            return Transition::join(
                Pose::Side,
                Pose::Front,
                None,
                self.now + LAND_TURN_MS,
                4,
                24,
            );
        }
        let (limit, fps) = match mode {
            Mode::Still(_) if self.autonomous() => (4, 24),
            Mode::Idle(Action::Rest | Action::Pounce | Action::StarPlay | Action::Look) => (4, 48),
            Mode::Idle(action) => match action.next_tile_ms(0) {
                125 => (2, 24),
                _ => (1, 24),
            },
            Mode::Perform(Action::Wash | Action::Yawn) if self.autonomous() => (2, 24),
            // 悬停从趴卧起身完整经过四格，84 ms 内抬头，首个动作格仍有 41 ms。
            Mode::Hover { .. } | Mode::PatReturn => (4, 48),
            Mode::Pat => (2, 48),
            // 拖起、飞行、攀爬、分区、逗玩和击掌直接使用本动作的第一格。
            _ => return Transition::default(),
        };
        Transition::join(
            self.mode.pose(),
            mode.pose(),
            self.current_transition(),
            self.now,
            limit,
            fps,
        )
    }

    fn settle(&mut self) {
        self.routine.settle(self.now, self.profile.habit);
        self.begin(Mode::Still(Action::Front), Transition::default());
    }

    fn rest(&mut self) {
        self.routine.rest(self.now);
        // 正坐收势与交互都留在正坐。自主计划的姿势和下一次决策时刻仍然独立。
        if !matches!(
            self.mode,
            Mode::Idle(Action::Look | Action::StarPlay | Action::Rest | Action::Pounce)
                | Mode::Travel { manual: false, .. }
        ) {
            self.routine.pose = Action::Front;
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
        self.pointer.clear();
        if matches!(self.mode, Mode::Play(_)) {
            self.rest();
        }
        if self.support.is_some() {
            self.refresh();
            return;
        }
        self.clamp();
        match self.mode {
            Mode::Held => (),
            Mode::Air(f, _) => self.interrupt_flight(f),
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

    fn interrupt_flight(&mut self, flight: Flight) {
        // 在离地的精确时刻打断时脚底可能仍接触窗沿。只接触同高处，
        // 不能用拖放的 8 点宽限把已经下落的身体吸上去。
        if flight.is_leap() {
            if let Some(s) = self
                .windows
                .placement(self.x, self.y, self.area, self.size())
                .filter(|s| (s.y - self.y).abs() < 1e-9)
            {
                self.support = Some(s);
                self.land(false);
                return;
            }
        }
        self.drop(0., flight.manual);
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
        !self.chat && !self.profile.prefs.paused && !self.profile.prefs.reduced
    }

    fn sync_autonomy(&mut self) {
        self.pointer.clear();
        if self.autonomous() {
            self.routine.settle(self.now, self.profile.habit);
            if matches!(self.mode, Mode::Still(_)) {
                self.begin(Mode::Still(Action::Front), Transition::default());
            }
        } else {
            match self.mode {
                Mode::Still(_) => self.transition = Transition::default(),
                Mode::Air(f, _) if f.is_leap() => self.interrupt_flight(f),
                Mode::Travel { manual: false, .. }
                | Mode::Idle(_)
                | Mode::Play(_)
                | Mode::Hover { .. }
                | Mode::Dwell
                | Mode::Perform(_)
                | Mode::HighFive(_) => self.rest(),
                Mode::Peek(_) | Mode::Climb(_) | Mode::Hang(_) => self.drop(0., true),
                _ => (),
            }
        }
    }

    pub fn preferences(&mut self, prefs: Preferences) {
        let active = self.autonomous();
        let before = self.profile.prefs;
        if (before.paused != prefs.paused || before.reduced != prefs.reduced)
            && matches!(self.mode, Mode::Perform(_) | Mode::HighFive(_))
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
            self.x += delta / 2.;
            self.y += if self.support.is_some() {
                crate::windows::foot(delta)
            } else {
                delta
            };
            self.reflow();
        } else if prefs.reduced {
            if let Mode::Air(f, _) = self.mode {
                self.interrupt_flight(f);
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

    pub fn pointer_delay(&self) -> u32 {
        if self.autonomous()
            && !self.hovering
            && (matches!(
                self.mode,
                Mode::Still(Action::Front | Action::Loaf)
                    | Mode::Travel { manual: false, .. }
                    | Mode::Idle(_)
                    | Mode::Play(_)
            ) || matches!(self.mode, Mode::Air(f, _) if f.is_leap() && self.now - self.since < MISS_MS))
            && self.area.right - self.area.left >= self.size()
            && self.area.bottom - self.area.top >= self.size()
        {
            self.pointer.delay(self.now)
        } else {
            0
        }
    }

    fn headroom(&self, dx: f64) -> f64 {
        let screen = self.y - self.area.top;
        self.support.map_or(screen, |s| {
            screen.min(self.windows.headroom(s, self.size(), self.x, dx))
        })
    }

    fn fit_play(&self, play: &mut Play, age: u64) {
        let limits = match self.support {
            Some(s) if play.exit => self
                .windows
                .leap_limits(s, self.area, self.size(), play.left),
            _ => self.limits(),
        };
        let forward = play.forward();
        let reach = play.constrain(self.x, limits, age);
        play.exit &= self.support.is_some_and(|s| {
            let end = self.x + reach;
            end < s.left - 1e-6 || end > s.right + 1e-6
        });
        play.rise = play.rise.min(self.headroom(reach));
        if age == 0
            && (play.action == Action::Swat
                || (play.action == Action::Chase && play.rise < 0.1 * self.body())
                || (!play.exit
                    && (limits.1 - limits.0 < 0.1 * self.body()
                        || (forward && reach.abs() < 0.05 * self.body()))))
        {
            play.swat(self.x);
        }
    }

    fn start_play(&mut self, mut play: Play) {
        self.fit_play(&mut play, 0);
        self.left = play.left;
        if play.forward() {
            self.routine
                .rest_after_play(self.now + play.action.cycle_ms());
        }
        self.pointer.start(play.action);
        self.transition = Transition::default();
        self.mode = Mode::Play(play);
        self.since = self.now;
    }

    fn track_play(&mut self, mut play: Play, next: Option<Play>, target: (f64, f64)) {
        let age = self.now - self.since;
        if let Some(mut aim) = next {
            // 跑动中可以直接折返、起跳。蓄力中继续向外引可延长扑距，
            // 不重播前三拍，也不在腾空后反向瞬移。
            if play.action == Action::Run
                && age >= 120
                && (aim.left != play.left || aim.exit || aim.action == Action::Chase)
            {
                self.start_play(aim);
                return;
            }
            if play.action == Action::Chase
                && age < TAKEOFF_MS
                && aim.action == Action::Chase
                && aim.left == play.left
                && aim.distance().abs() > play.distance().abs()
                && target.0.abs() >= 1.65 * self.body()
            {
                self.fit_play(&mut aim, 0);
                if aim.action == Action::Chase {
                    play = aim;
                }
            }
        }
        let clearance = SAFETY * self.body();
        if play.forward() && (target.0 < 0.) == play.left && target.1 > -play.rise - clearance {
            let room = (target.0.abs() - clearance).max(0.);
            if (play.x(play.action.cycle_ms()) - self.x).abs() > room + 1e-8 {
                play.constrain(self.x, (self.x - room, self.x + room), age);
                if play.exit {
                    self.fit_play(&mut play, age);
                }
            }
        }
        self.mode = Mode::Play(play);
    }

    fn cancel_pointer(&mut self, stop: bool) {
        self.pointer.clear();
        if let Mode::Play(play) = self.mode {
            if stop
                && (play.action == Action::Run
                    || (play.action == Action::Chase && self.now - self.since < TAKEOFF_MS))
            {
                self.rest();
            }
        }
        if stop {
            self.pointer.guard_crossing(self.now);
        }
    }

    pub fn pointer(&mut self, x: f64, y: f64, valid: u32) {
        if valid != 1
            || self.pointer_delay() == 0
            || !(self.area.left..=self.area.right).contains(&x)
            || !(self.area.top..=self.area.bottom).contains(&y)
        {
            self.cancel_pointer(valid != 2);
            return;
        }
        let height = match self.mode {
            Mode::Play(play) => play.height(self.now - self.since),
            _ => 0.,
        };
        let base_y = self.y + self.size() / 2.;
        let center = (self.x + self.size() / 2., base_y - height);
        let left = x < center.0;
        let outside = self.support.is_some_and(|s| {
            s.free_end(left, self.area, self.size())
                && (if left {
                    x < s.window.left
                } else {
                    x > s.window.right
                })
        });
        let next = self
            .pointer
            .observe(self.now, (x, y), center, self.body(), outside);
        match self.mode {
            Mode::Play(play) => self.track_play(play, next, (x - center.0, y - base_y)),
            Mode::Air(mut flight, _) => {
                let room = ((x - center.0).abs() - SAFETY * self.body()).max(0.);
                if left == self.left && flight.brake_leap(self.now - self.since, self.x, room) {
                    self.mode = Mode::Air(flight, None);
                    self.refresh();
                }
            }
            _ => {
                if let Some(play) = next {
                    self.start_play(play)
                }
            }
        }
    }

    pub fn hover(&mut self, inside: bool) {
        if self.hovering == inside {
            return;
        }
        self.hovering = inside;
        self.pointer.clear();
        if !inside {
            match &mut self.mode {
                Mode::Hover { invite } => *invite = false,
                Mode::Dwell => self.rest(),
                _ => (),
            }
            return;
        }
        if !self.autonomous() || self.now < self.hover_after {
            return;
        }
        if matches!(
            self.mode,
            Mode::Still(_) | Mode::Idle(_) | Mode::Play(_) | Mode::Travel { manual: false, .. }
        ) {
            self.hover_after = self.now + HOVER_COOLDOWN_MS;
            self.set_mode(Mode::Hover {
                invite: self.now >= self.invite_after,
            });
        }
    }

    // Only a physical single click can answer the invitation. Reply animations
    // may use Pat too and must not count as either a hit or a reward.
    pub fn pat(&mut self) -> bool {
        match self.mode {
            Mode::HighFive(HighFive::Hit) => false,
            Mode::HighFive(HighFive::Offer)
                if HighFive::waiting(self.now - self.since, self.profile.prefs.reduced) =>
            {
                self.set_mode(Mode::HighFive(HighFive::Hit));
                true
            }
            _ => self.gesture(Action::Pat),
        }
    }

    fn invite(&mut self) {
        self.invite_after = self.now + INVITE_COOLDOWN_MS;
        self.set_mode(Mode::HighFive(HighFive::Offer));
    }

    // 按下时尚未举爪的分区单击，不能在延迟确认时替用户接掌或打断击掌反馈。
    pub fn touch(&mut self, action: Action) -> bool {
        if self.chat {
            return self.pat();
        }
        !matches!(self.mode, Mode::HighFive(_)) && self.gesture(action)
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
            Action::Front | Action::Stand => {
                self.routine.rest(self.now);
                self.routine.set_pose(action, self.now, self.profile.habit);
                self.set_mode(Mode::Still(action));
            }
            Action::Walk | Action::Run => self.start_trip(action, true),
            Action::HighFive if !self.chat => self.invite(),
            Action::Swat
            | Action::Wash
            | Action::Yawn
            | Action::Roll
            | Action::Flutter
            | Action::Sneeze
                if !self.chat =>
            {
                self.set_mode(Mode::Perform(action))
            }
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
        self.travel(action, manual, ms);
    }

    fn travel(&mut self, action: Action, manual: bool, ms: u64) {
        let speed = self.body() * if action == Action::Run { 2.5 } else { 1. };
        if let Some(trip) = Trip::new((self.x, self.left), self.limits(), speed, self.now, ms) {
            let left = trip.sample(self.now).1;
            // 同向重新规划时，保留已经迈出的那一拍及剩余的过渡。
            let (entry, gait) = match self.mode {
                Mode::Travel {
                    action: old,
                    trip: prior,
                    gait,
                    ..
                } if old == action && self.left == left => {
                    (self.transition, gait.current(action, self.now, prior))
                }
                // 遮挡突然迫使它转向，已没有进弯距离，只接出弯的三拍。
                Mode::Travel { .. } if self.left != left && !self.profile.prefs.reduced => (
                    Transition::default(),
                    Gait::after_turn(action, self.now, trip),
                ),
                _ => {
                    let entry = self.start_step(action, left);
                    (entry, Gait::new(action, entry.end().max(self.now), trip))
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

    fn start_step(&self, action: Action, left: bool) -> Transition {
        if self.profile.prefs.reduced {
            return Transition::default();
        }
        let from = if left != self.left && matches!(self.mode.pose(), Pose::Side | Pose::Crouch) {
            Pose::Front
        } else {
            self.mode.pose()
        };
        let fps = if action == Action::Run { 64 } else { 48 };
        Transition::join(
            from,
            Pose::Side,
            self.current_transition(),
            self.now,
            2,
            fps,
        )
    }

    fn decide(&mut self) {
        let action = self.routine.decide(self.now, &self.profile);
        match action {
            Action::Walk | Action::Run => self.start_trip(action, false),
            Action::Front | Action::Loaf => self.set_mode(Mode::Still(action)),
            _ => self.set_mode(Mode::Idle(action)),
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

    // The clock runs through pause/chat. Hard constraints only gate choices.
    // Advance from boundary to boundary without simulating missed render frames.
    pub fn advance(&mut self, elapsed_ms: u32) {
        let target = self.now + u64::from(elapsed_ms);
        while self.now < target {
            let boundary = match self.mode {
                Mode::Still(_) if self.autonomous() => self.routine.next().max(self.now),
                Mode::Still(_) | Mode::Held => u64::MAX,
                Mode::Pat => self.pat_deadline(),
                Mode::PatReturn => self.since + PAT_RETURN_MS,
                Mode::Land => self.since + LAND_MS,
                Mode::Travel { trip, .. } => trip.until,
                Mode::Air(f, hit) => self.since + hit.map_or(f.duration_ms, |c| c.ms),
                Mode::Hang(_) => self.since + HANG_MS,
                Mode::Peek(_) => self.since + Action::Peek.cycle_ms(),
                Mode::Climb(c) => self.since + c.duration_ms,
                Mode::Idle(action) | Mode::Perform(action) => self.since + action.cycle_ms(),
                Mode::Hover { .. } => self.since + Action::Hover.cycle_ms(),
                Mode::Dwell => self.since + DWELL_MS,
                Mode::HighFive(phase) => self.since + phase.duration(self.profile.prefs.reduced),
                Mode::Play(play) if play.exit => self.since + TAKEOFF_MS,
                Mode::Play(play) => self.since + play.action.cycle_ms(),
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
                    self.set_mode(Mode::Dwell);
                }
                Mode::Dwell if next == boundary => self.invite(),
                Mode::Play(play) => {
                    // 横坐标只在推进时写入一次，点击中断、支撑移动都从当前点继续。
                    let (left, right) = self.limits();
                    self.x = play.x(age).clamp(left, right);
                    if next == boundary && play.exit {
                        let pointer = std::mem::take(&mut self.pointer);
                        self.support = None;
                        self.launch(Flight::leap(
                            (self.x, self.y),
                            self.body(),
                            self.floor(),
                            play.distance(),
                            play.rise,
                        ));
                        self.pointer = pointer;
                    } else if next == boundary {
                        if play.action == Action::Chase {
                            // 末格 150 与正坐 95 同画。
                            self.routine.face_front();
                        }
                        let mut pointer = std::mem::take(&mut self.pointer);
                        self.rest();
                        pointer.resume(self.now);
                        self.pointer = pointer;
                    }
                }
                Mode::Pat if next == boundary && age < PAT_MS => self.set_mode(Mode::PatReturn),
                Mode::Idle(_)
                | Mode::Perform(_)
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
        }
        self.pointer.expire(self.now);
    }

    pub fn frame(&self) -> PvFrame {
        let prefs = self.profile.prefs;
        let mut age = self.now - self.since;
        let mut y = self.y;
        // A 4 fps idle tick must not skip the first tile of a faster gesture.
        let idle_ms = if self.autonomous() {
            self.routine.next().saturating_sub(self.now).clamp(1, 250) as u32
        } else {
            0
        };
        let mut special_tile = None;
        let mut left = self.left;
        let (action, mut next_ms) = match self.mode {
            Mode::Still(pose) => {
                let mut next = idle_ms.min(pose.next_tile_ms(age));
                if let Some((tile, delay, facing)) = self.pointer.stalk(self.now) {
                    left = facing;
                    special_tile = Some(tile);
                    next = next.min(delay);
                }
                (pose, next)
            }
            Mode::Travel {
                action, trip, gait, ..
            } => {
                let start = self.transition.end().max(self.since);
                if prefs.reduced || self.now < start {
                    (action, 16.min((trip.until - self.now) as u32))
                } else {
                    let (tile, delay) = gait.frame(action, self.now, trip);
                    special_tile = Some(tile);
                    (action, delay)
                }
            }
            Mode::Pat => (
                Action::Pat,
                Action::Pat
                    .next_tile_ms(age)
                    .min((self.pat_deadline() - self.now) as u32),
            ),
            Mode::PatReturn => {
                // 中途开关减弱动效时也不重播摸头的第一拍。
                special_tile = Some(Action::Pat.tile(0, true));
                (Action::Pat, (PAT_RETURN_MS - age).min(42) as u32)
            }
            Mode::Held => (Action::Hold, if prefs.reduced { 0 } else { 42 }),
            Mode::Air(f, _) if age >= f.glide_at() => {
                age -= f.glide_at();
                (Action::Glide, 16)
            }
            Mode::Air(f, hit) if f.is_leap() => {
                let until = hit.map_or(f.duration_ms, |c| c.ms);
                let next = (until - age).min(16) as u32;
                if until <= LEDGE_MS || age < 209 {
                    age += TAKEOFF_MS;
                    (Action::Chase, next.min(Action::Chase.next_tile_ms(age)))
                } else if age < MISS_MS {
                    // 只在确定扑空时延长伸爪三拍。省去闭眼收腿的 146、147，
                    // 仍用原来的位移时钟。每次直接唤醒到下一格或位移截止。
                    let (tile, end) = match age {
                        ..279 => (143, 279),
                        279..348 => (144, 348),
                        _ => (145, MISS_MS),
                    };
                    special_tile = Some(tile);
                    (Action::Chase, next.min((end - age) as u32))
                } else {
                    age -= MISS_MS;
                    special_tile = Some(235 + (age * 24 / 1_000) as u32);
                    (Action::Fall, next.min(Action::Fall.next_tile_ms(age)))
                }
            }
            Mode::Air(..) => (Action::Fall, 16),
            Mode::Land => {
                let delay = if prefs.reduced || self.transition.end() == 0 {
                    special_tile = Some(Action::Land.tile(0, true));
                    42
                } else if age < LAND_TURN_MS {
                    special_tile = Some(42 + (age * 24 / 1_000).min(3) as u32);
                    if age < 125 {
                        Action::Land.next_tile_ms(age)
                    } else {
                        (LAND_TURN_MS - age) as u32
                    }
                } else {
                    42
                };
                (Action::Land, delay.min((LAND_MS - age) as u32))
            }
            Mode::Perform(action) if prefs.reduced => {
                (action, (action.cycle_ms() - age).min(250) as u32)
            }
            Mode::Idle(action) | Mode::Perform(action) => (action, action.next_tile_ms(age)),
            Mode::Hover { .. } => (Action::Hover, Action::Hover.next_tile_ms(age)),
            Mode::Dwell => (Action::Front, (DWELL_MS - age) as u32),
            Mode::HighFive(phase) => {
                let (tile, delay) = phase.frame(age, prefs.reduced);
                special_tile = Some(tile);
                (Action::HighFive, delay)
            }
            Mode::Play(play) => {
                y -= play.height(age);
                let next = play.action.next_tile_ms(age);
                (
                    play.action,
                    if play.action == Action::Run
                        || (play.action == Action::Chase && (125..625).contains(&age))
                    {
                        next.min(16)
                    } else {
                        next
                    },
                )
            }
            Mode::Peek(_) if self.x > self.area.left && self.x < self.end() => (Action::Peek, 16),
            Mode::Peek(_) => (Action::Peek, Action::Peek.next_tile_ms(age)),
            Mode::Hang(_) if self.y > self.area.top => (Action::Hang, 16),
            Mode::Hang(_) => (Action::Hang, Action::Hang.next_tile_ms(age)),
            Mode::Climb(_) => (Action::Climb, 16),
        };
        if !prefs.reduced && next_ms != 0 {
            if let Some((tile, delay)) = self.transition.sample(self.now) {
                special_tile = Some(tile);
                next_ms = next_ms.min(delay);
            }
        }
        PvFrame {
            x: self.x,
            y,
            size: self.size(),
            action: action as u32,
            tile: special_tile.unwrap_or_else(|| action.tile(age, prefs.reduced || next_ms == 0)),
            facing_left: left.into(),
            next_ms,
            mood: self.profile.mood,
            adopted: 1,
            paused: prefs.paused.into(),
            reduced: prefs.reduced.into(),
        }
    }
}
