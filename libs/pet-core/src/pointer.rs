//! 只保存一个短时绝对坐标。方向和节拍用来区分逗引、路过和连续接招。
use crate::{action::Action, physics::ease};

const NEAR_MS: u32 = 60;
const FAR_MS: u32 = 180;
const EXPIRE_MS: u64 = 240;
const STILL_MS: u64 = 360;
const BOUT_MS: u64 = 1_200;
const MIN_STEP: f64 = 0.06;
pub const SAFETY: f64 = 0.66;
pub const TAKEOFF_MS: u64 = 125;

struct Sample {
    x: f64,
    y: f64,
    at: u64,
    moved_at: u64,
    motion: Option<Motion>,
}

#[derive(Clone, Copy)]
struct Motion {
    unit: (f64, f64),
    retreat: bool,
    speed: f64,
    segments: u8,
}

impl Motion {
    fn confirms(
        self,
        prior: Self,
        dx: f64,
        dy: f64,
        close: bool,
        outside: bool,
        following: bool,
    ) -> bool {
        let dot = self.unit.0 * prior.unit.0 + self.unit.1 * prior.unit.1;
        let peak = self.speed.max(prior.speed);
        let vertical = self.unit.1.abs().min(prior.unit.1.abs());
        // 允许快速画弧、折返和上挑。单向急扫不能只因经过几个采样点就起扑。
        if dot < 0.4
            || (dot < 0.87 && self.unit.1.abs().max(prior.unit.1.abs()) > 0.55)
            || (vertical > 0.55 && (peak <= 4.5 || outside))
            || (vertical > 0.9 && peak <= 8.5)
        {
            return true;
        }
        if following && peak <= 4.5 {
            return true;
        }
        if self.retreat && prior.retreat && self.unit.0 * dx > 0. {
            return outside
                || (dx.abs() >= 1.65 && peak <= 4.5)
                || (self.segments >= 3 && peak <= 4.);
        }
        let slowing = self.speed + 0.3 < prior.speed;
        !self.retreat
            && ((outside && self.speed <= 4.)
                || (dy <= -0.6 && dx.hypot(dy) <= 3. && self.speed <= 3.5)
                || (close
                    && (self.speed < 4.25 || slowing || (self.segments == 2 && self.speed <= 4.5))))
    }
}

#[derive(Default)]
struct Rhythm {
    swats: u8,
    jumps: u8,
    running: bool,
}

impl Rhythm {
    fn rest(&self) -> u64 {
        if self.running {
            return 0;
        }
        match self.swats.max(self.jumps) {
            0 | 1 => 180,
            n if n % 2 == 0 => 480,
            _ => 240,
        }
    }
}

#[derive(Default)]
pub(crate) struct Pointer {
    last: Option<Sample>,
    stalk: Option<(u64, bool)>,
    crossing_until: u64,
    playing: bool,
    landed: Option<u64>,
    rhythm: Rhythm,
}

impl Pointer {
    pub fn clear(&mut self) {
        *self = Self::default();
    }

    // 横穿身体时宿主会清空坐标，下一次观察可能已经过了窗角。仅留一个
    // 截止时间，避免把同一次快速离开误当成在窗外起手的逗引。
    pub fn guard_crossing(&mut self, now: u64) {
        self.crossing_until = now + 2 * EXPIRE_MS;
    }

    pub fn start(&mut self, action: Action) {
        self.playing = true;
        self.landed = None;
        self.stalk = None;
        self.rhythm.running = action == Action::Run;
        self.rhythm.swats = if action == Action::Swat {
            self.rhythm.swats.saturating_add(1)
        } else {
            0
        };
        self.rhythm.jumps = if action == Action::Chase {
            self.rhythm.jumps.saturating_add(1)
        } else {
            0
        };
    }

    pub fn resume(&mut self, now: u64) {
        if self.playing {
            self.playing = false;
            self.landed = Some(now);
        }
        self.stalk = None;
    }

    pub fn expire(&mut self, now: u64) {
        if self.last.as_ref().is_some_and(|p| now - p.at > EXPIRE_MS) {
            self.last = None;
        }
        if self.landed.is_some_and(|t| now - t > BOUT_MS) {
            self.landed = None;
            self.rhythm = Rhythm::default();
        }
    }

    pub fn delay(&self, now: u64) -> u32 {
        if self.playing
            || self.landed.is_some_and(|t| now - t < STILL_MS)
            || self
                .last
                .as_ref()
                .is_some_and(|p| now - p.moved_at < STILL_MS)
        {
            NEAR_MS
        } else {
            FAR_MS
        }
    }

    // 不占用动作时钟。确认下一段就可以直接接跑、扑、拨或手势。
    pub fn stalk(&self, now: u64) -> Option<(u32, u32, bool)> {
        let (start, left) = self.stalk?;
        let age = now - start;
        let beat = age * 24 / 1_000;
        let tile = *[231, 232, 233, 234, 233, 232, 231, 230, 229, 228].get(beat as usize)?;
        Some((tile, Action::Chase.next_tile_ms(age), left))
    }

    pub fn observe(
        &mut self,
        now: u64,
        (x, y): (f64, f64),
        (cx, cy): (f64, f64),
        body: f64,
        outside: bool,
    ) -> Option<Play> {
        let dx = (x - cx) / body;
        let dy = (y - cy) / body;
        let radius = dx.hypot(dy);
        if radius > 4. {
            self.clear();
            return None;
        }
        if radius < 0.7 || dx.abs().max(dy.abs()) < SAFETY {
            self.last = None;
            self.stalk = None;
            self.guard_crossing(now);
            return None;
        }

        let mut sample = Sample {
            x,
            y,
            at: now,
            moved_at: now,
            motion: None,
        };
        let mut play = None;
        if let Some(last) = &self.last {
            let elapsed = now - last.at;
            let delta = ((x - last.x) / body, (y - last.y) / body);
            let step = delta.0.hypot(delta.1);
            if elapsed < 32 || (step < MIN_STEP && elapsed < 120) {
                return None;
            }
            if step < MIN_STEP {
                sample.moved_at = last.moved_at;
            }
            let speed = step * 1_000. / elapsed as f64;
            let outward = outside && delta.0 * dx > 0. && (last.x - cx) * dx > 0.;
            if speed > 4.5
                && delta.0.abs() > 0.9 * step
                && delta.0 * dx > 0.
                && (now < self.crossing_until
                    || (last.x - cx) * dx <= 0.
                    || (last.x - cx).abs() < 1.2 * body)
            {
                self.guard_crossing(now);
                self.stalk = None;
                self.last = Some(sample);
                return None;
            }
            let max_speed = if outward || delta.1.abs() > step * 0.45 {
                12.
            } else {
                6.25
            };
            if elapsed <= EXPIRE_MS
                && (MIN_STEP..=0.9).contains(&step)
                && (0.45..=max_speed).contains(&speed)
                && (dy <= 0.55 || outside)
            {
                // 两个半径相对同一个当前中心，自己的移动不是指针动作。
                let previous = (last.x - cx).hypot(last.y - cy) / body;
                let retreat = radius - previous > 0.65 * step;
                let unit = (delta.0 / step, delta.1 / step);
                let segments = last.motion.map_or(1, |m| m.segments.saturating_add(1));
                let motion = Motion {
                    unit,
                    retreat,
                    speed,
                    segments,
                };
                sample.motion = Some(motion);
                if !self.playing
                    && self.landed.is_none()
                    && self.stalk(now).is_none()
                    && (speed <= 4.5 || unit.1.abs() > 0.9 || outward)
                {
                    self.stalk = Some((now, dx < 0.));
                }
                if let Some(prior) = last.motion {
                    let close = radius.max(previous) <= 1.9;
                    let following = self.landed.is_some() || self.playing;
                    let rest = if dx.abs() >= 2.2 {
                        self.rhythm.rest().min(60)
                    } else {
                        self.rhythm.rest()
                    };
                    if self.landed.is_none_or(|t| now - t >= rest)
                        && motion.confirms(prior, dx, dy, close, outside, following)
                    {
                        let high = dy <= -0.35
                            || (speed >= 4.25 && (unit.1.abs() > 0.5 || dx.abs() < 1.65));
                        play = Some(Play::towards(dx, dy, body, high, outside, &self.rhythm));
                    }
                }
            } else if step >= MIN_STEP {
                self.stalk = None;
            }
        }
        self.last = Some(sample);
        play
    }
}

/// 动作 2、18、20 共用追逗时钟。真正离开窗沿后改由 Flight 处理落点。
#[derive(Clone, Copy, Debug)]
pub(crate) struct Play {
    pub action: Action,
    origin: f64,
    dx: f64,
    pub rise: f64,
    pub left: bool,
    pub exit: bool,
}

impl Play {
    fn towards(dx: f64, dy: f64, body: f64, high: bool, outside: bool, rhythm: &Rhythm) -> Self {
        let distance = dx.abs();
        let overhead = distance < -dy && (!outside || distance < SAFETY);
        let eager = rhythm.swats >= 2;
        let run = !outside && !high && (1.65..2.5).contains(&distance);
        let jump = outside
            || distance >= 2.5
            || eager
            || (high && !(rhythm.jumps >= 2 && dy > -0.60 && (0.8..1.5).contains(&distance)));
        let scale = if rhythm.jumps % 2 == 0 { 1. } else { 0.88 };
        let mut rise = (0.44 - 0.42 * dy).clamp(0.33, 0.94) * scale;
        // 常规高位侧扑在 1 至 1.5 B 间逐渐减小留爪距离。
        // 连扑的节拍只改变高度，不能缩短相同目标的横向落点。
        let mut reach = if run {
            (distance - 0.78).min(1.25)
        } else if outside {
            (distance - SAFETY).clamp(0., 2.8)
        } else if overhead && distance < 1.9 {
            distance * 0.52 * scale
        } else if !high && distance < 1.65 {
            // 身旁的两拨一小扑保留原节奏，更远的低位引导直接小跑。
            (distance - 1.02).clamp(0., 0.18)
        } else {
            let gap = 0.96 - 0.18 * ((distance - 1.) / 0.5).clamp(0., 1.);
            (distance - gap).clamp(0., 2.8)
        };
        if run {
            rise = 0.;
        } else {
            let far = (0.46 + 0.32 * reach - 0.28 * dy.min(0.)).clamp(0.52, 1.65);
            let t = if outside {
                1.
            } else {
                ((distance - 1.55) / 0.35).clamp(0., 1.)
            };
            rise += (far - rise) * t * t * (3. - 2. * t);
        }
        if overhead {
            rise = rise.min((-dy - SAFETY).max(0.));
            if dy > -1. {
                // 抵近后原地向上够，避免同侧短摆被追成反向。
                reach = reach.min((distance - SAFETY).max(0.));
            }
            if reach < 0.05 {
                reach = 0.;
            }
        }
        // 同侧高低摆动中，已经抵近也能在安全线外收爪再纵身，不必挤向鼠标。
        let spring = rhythm.swats > 0 && dy <= -0.5 && distance >= SAFETY;
        let action = if run {
            Action::Run
        } else if jump && (reach >= 0.05 || overhead || outside || spring) {
            Action::Chase
        } else {
            Action::Swat
        };
        Self {
            action,
            origin: 0.,
            dx: dx.signum() * reach * body,
            rise: rise * body,
            left: dx < 0.,
            exit: outside,
        }
    }

    pub fn forward(self) -> bool {
        self.dx != 0.
    }

    pub fn distance(self) -> f64 {
        self.dx
    }

    fn progress(self, age: u64) -> f64 {
        let t = if self.action == Action::Run {
            age as f64 / Action::Run.cycle_ms() as f64
        } else {
            age.saturating_sub(TAKEOFF_MS) as f64 / 458.
        };
        ease(t.min(1.))
    }

    // 按当前实际横坐标约束尚未走完的路程，窗口平移不重算已经走过的部分。
    pub fn constrain(&mut self, x: f64, (left, right): (f64, f64), age: u64) -> f64 {
        let progress = self.progress(age);
        if progress >= 1. {
            self.origin = x;
            self.dx = 0.;
            return 0.;
        }
        let wanted = self.dx * (1. - progress);
        let remaining = wanted.clamp(left - x, right - x);
        if remaining != wanted {
            self.dx = remaining / (1. - progress);
        }
        self.origin = x - self.dx * progress;
        remaining
    }

    pub fn swat(&mut self, x: f64) {
        self.action = Action::Swat;
        self.origin = x;
        self.dx = 0.;
        self.rise = 0.;
        self.exit = false;
    }

    pub fn x(self, age: u64) -> f64 {
        self.origin + self.dx * self.progress(age)
    }

    pub fn height(self, age: u64) -> f64 {
        let t = (age.saturating_sub(TAKEOFF_MS) as f64 / 500.).min(1.);
        let arc = 4. * t * (1. - t);
        self.rise * arc * arc * (2. - arc)
    }
}
