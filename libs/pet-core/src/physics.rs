#[derive(Clone, Copy, Debug, PartialEq)]
pub(crate) struct Bounds {
    pub left: f64,
    pub top: f64,
    pub right: f64,
    pub bottom: f64,
}

impl Bounds {
    pub fn valid(self) -> bool {
        self.left < self.right
            && self.top < self.bottom
            && [self.left, self.top, self.right, self.bottom]
                .iter()
                .all(|n| n.abs() <= f64::from(i32::MAX))
    }

    pub fn floor(self, size: f64) -> f64 {
        self.top.max(self.bottom - size)
    }

    pub fn end(self, size: f64) -> f64 {
        self.left.max(self.right - size)
    }
}

const SPREAD_MS: u64 = 167;
// 追扑的前三格蓄力完成后，飞行时钟从零开始。
pub(crate) const MISS_MS: u64 = 417;
pub(crate) const LEDGE_MS: u64 = 500;

/// Round forward to a tick. A fractional display origin can turn an exact
/// 600 ms crossing into 600.0000000000001 ms after subtracting coordinates.
pub(crate) fn crossing_ms(seconds: f64) -> u64 {
    if seconds > 0. {
        (seconds * 1_000. - 1e-9).ceil().max(1.) as u64
    } else {
        0
    }
}

fn drop_time(distance_in_bodies: f64, glide: bool) -> f64 {
    let spread = SPREAD_MS as f64 / 1_000.;
    if glide && distance_in_bodies > 10. * spread * spread {
        spread + (distance_in_bodies - 10. * spread * spread) / 2.4
    } else {
        (distance_in_bodies / 10.).sqrt()
    }
}

pub(crate) fn body(size: f64) -> f64 {
    size * 5. / 6.
}

// 在前后各五分之一的时间加速、减速，追跑、前扑与越窗共用。
pub(crate) fn ease(t: f64) -> f64 {
    if t < 0.2 {
        t * t / 0.32
    } else if t < 0.8 {
        (t - 0.1) / 0.8
    } else {
        1. - (1. - t).powi(2) / 0.32
    }
}

#[derive(Clone, Copy, Debug)]
enum Path {
    Drop { body: f64, vx: f64, glide: bool },
    Toss(Toss),
    Leap(Leap),
}

// 越窗后坐标固定在屏幕上。离地后 250ms 达峰，500ms 穿过原窗沿的高度，
// 不在原高度收脚。交点只在起跳和窗口快照变动时求一次。
#[derive(Clone, Copy, Debug)]
struct Leap {
    dx: f64,
    rise: f64,
    glide: f64,
}

impl Leap {
    fn dy(self, t: f64) -> f64 {
        if t >= 0.5 {
            return (t - 0.5) * self.glide;
        }
        let u = (4. * t - 1.).abs();
        let height = self.rise * (1. - u).powi(2) * (1. + 2. * u);
        if t < 0.25 {
            -height
        } else {
            // 下降末段保留滑翔初速，极低净空下限制末端斜率，保持单调。
            -height - (0.25 * self.glide).min(2. * self.rise) * u * u * (1. - u)
        }
    }

    fn descent(self, dy: f64) -> Option<f64> {
        if dy < -self.rise {
            return None;
        }
        if dy >= 0. {
            return Some(0.5 + dy / self.glide);
        }
        let (mut lo, mut hi) = (0.25, 0.5);
        for _ in 0..42 {
            let t = (lo + hi) / 2.;
            if self.dy(t) < dy {
                lo = t;
            } else {
                hi = t;
            }
        }
        Some(hi)
    }
}

// 甩出后以身位、秒计算。纵向按展翼时刻分段，窗沿求交和画面使用同一条曲线。
#[derive(Clone, Copy, Debug)]
struct Toss {
    body: f64,
    vx: f64,
    vy: f64,
    spread: f64,
    reach: f64,
}

impl Toss {
    const GRAVITY: f64 = 20.;
    const TERMINAL: f64 = 2.2;
    const RAMP: f64 = 0.2;
    // 快甩时两轴共用同一比例。先除后乘，即使传入最大有限 double 也不溢出。
    fn velocity(vx: f64, vy: f64, body: f64) -> (f64, f64) {
        let peak = vx.abs().max(vy.abs());
        let s = peak / body;
        if s <= 4. {
            return (vx / body, vy / body);
        }
        let m = 4. + 6. * ((s - 4.) / (s + 2.));
        (vx / peak * m, vy / peak * m)
    }

    fn free_fall(self, t: f64) -> f64 {
        t * (self.vy + 0.5 * Self::GRAVITY * t)
    }

    fn spread_speed(self) -> f64 {
        (self.vy + Self::GRAVITY * self.spread).max(0.)
    }

    fn dy(self, t: f64) -> f64 {
        if t <= self.spread {
            return self.free_fall(t);
        }
        // 在最高点从静止慢慢加速；向下甩时则从原速度逐渐减速。
        let elapsed = t - self.spread;
        let ramp = elapsed.min(Self::RAMP);
        self.free_fall(self.spread)
            + Self::TERMINAL * elapsed
            + (self.spread_speed() - Self::TERMINAL) * ramp * (1. - 0.5 * ramp / Self::RAMP)
    }

    fn descent(self, dy: f64) -> Option<f64> {
        let apex = (-self.vy / Self::GRAVITY).max(0.);
        let distance = dy - self.free_fall(apex);
        if distance < -1e-12 {
            return None;
        }
        if distance.abs() <= 1e-12 {
            return Some(apex);
        }
        if !self.spread.is_finite() || dy <= self.free_fall(self.spread) {
            let v = self.vy.max(0.);
            let speed = (v * v + 2. * Self::GRAVITY * distance.max(0.)).sqrt();
            return Some(apex + (speed - v) / Self::GRAVITY);
        }
        let remaining = dy - self.free_fall(self.spread);
        let v = self.spread_speed();
        let ramp = 0.5 * (v + Self::TERMINAL) * Self::RAMP;
        let elapsed = if remaining >= ramp {
            Self::RAMP + (remaining - ramp) / Self::TERMINAL
        } else {
            let a = (Self::TERMINAL - v) / Self::RAMP;
            2. * remaining / (v + (v * v + 2. * a * remaining).sqrt())
        };
        Some(self.spread + elapsed)
    }

    // 前半程保持初速，之后平顺刹停在本次甩动的最大距离。屏幕宽度不改变出手速度。
    fn dx(self, t: f64) -> f64 {
        if self.reach == 0. {
            return 0.;
        }
        let travel = self.vx.abs() * t;
        let coast = 0.5 * self.reach;
        if travel <= coast {
            return self.vx * t;
        }
        let left = (1.5 * self.reach - travel).max(0.);
        self.vx.signum() * (self.reach - 0.5 * (left / self.reach) * left)
    }

    fn wall_time(self, distance: f64) -> Option<f64> {
        if self.vx == 0. || distance > self.reach {
            return None;
        }
        let travel = if distance <= 0.5 * self.reach {
            distance
        } else {
            1.5 * self.reach - (2. * self.reach * (self.reach - distance)).sqrt()
        };
        Some(travel / self.vx.abs())
    }
}

/// Sample from the release point and elapsed time. Neither the arc nor its
/// contact time depends on when a platform happened to render the last frame.
#[derive(Clone, Copy, Debug)]
pub(crate) struct Flight {
    pub manual: bool,
    pub duration_ms: u64,
    pub wall: Option<f64>,
    end: f64,
    start: (f64, f64),
    path: Path,
}

impl Flight {
    /// 只缩短尚未飞完的部分，保持当前点、垂直速度和下落时间。
    pub fn brake_leap(&mut self, age: u64, x: f64, room: f64) -> bool {
        let Path::Leap(leap) = &mut self.path else {
            return false;
        };
        let progress = ease((age as f64 / LEDGE_MS as f64).min(1.));
        if leap.dx.abs() * (1. - progress) <= room + 1e-8 {
            return false;
        }
        leap.dx = leap.dx.signum() * room / (1. - progress);
        self.start.0 = x - leap.dx * progress;
        true
    }

    pub fn leap(start: (f64, f64), body: f64, floor: f64, dx: f64, rise: f64) -> Self {
        let leap = Leap {
            dx,
            rise,
            glide: 2.4 * body,
        };
        let end = leap.descent(floor - start.1).unwrap_or_default();
        Self {
            start,
            manual: false,
            end,
            duration_ms: crossing_ms(end),
            wall: None,
            path: Path::Leap(leap),
        }
    }

    pub fn is_leap(self) -> bool {
        matches!(self.path, Path::Leap(_))
    }

    /// The original horizontal release and straight, feathered descent.
    pub fn drop(start: (f64, f64), body: f64, height: f64, vx: f64, manual: bool) -> Self {
        let glide = height > 1.5 * body;
        let vx = if vx.is_finite() && vx.abs() >= 4. * body {
            vx.clamp(-8. * body, 8. * body)
        } else {
            0.
        };
        let end = drop_time(height / body, glide);
        Self {
            start,
            manual,
            end,
            wall: None,
            duration_ms: crossing_ms(end),
            path: Path::Drop { body, vx, glide },
        }
    }

    pub fn toss((x, y): (f64, f64), size: f64, area: Bounds, vx: f64, vy: f64) -> Self {
        let body = body(size);
        let height = (area.floor(size) - y) / body;
        let (vx, vy) = Toss::velocity(vx, vy, body);
        let u = vx.abs() / 10.;
        let reach = 5. * (u + 0.5 * u * (1. - u));
        // 上方空间不够就降低起跳速度，避免在天花板平移。
        let vy = vy.max(-(2. * Toss::GRAVITY * (y - area.top) / body).sqrt());
        let spread = if vy < 0. {
            -vy / Toss::GRAVITY
        } else if height > 1.5 {
            SPREAD_MS as f64 / 1_000.
        } else {
            f64::INFINITY
        };
        let toss = Toss {
            body,
            vx: 0.8 * vx,
            vy,
            spread,
            reach,
        };
        let mut end = toss.descent(height).unwrap_or_default();
        let edge = if vx < 0. { area.left } else { area.end(size) };
        let mut wall = None;
        if let Some(t) = toss.wall_time((edge - x).abs() / body).filter(|&t| t < end) {
            // 下降时若连一步的余高都没有，就沿边保持原来的垂直速度直到落地。
            if vy + Toss::GRAVITY * t < 0. || height - toss.dy(t) >= 0.5 {
                wall = Some(edge);
                end = t;
            }
        }
        Self {
            start: (x, y),
            manual: true,
            end,
            wall,
            duration_ms: crossing_ms(end),
            path: Path::Toss(toss),
        }
    }

    pub fn glide_at(self) -> u64 {
        match self.path {
            Path::Leap(_) => MISS_MS + SPREAD_MS,
            Path::Drop { glide: true, .. } => SPREAD_MS,
            Path::Toss(toss) if toss.spread.is_finite() => crossing_ms(toss.spread),
            _ => u64::MAX,
        }
    }

    pub fn horizontal(self) -> f64 {
        match self.path {
            Path::Leap(leap) => leap.dx * 2.,
            Path::Drop { vx, .. } => vx,
            Path::Toss(toss) => toss.vx * toss.body,
        }
    }

    /// Seconds from launch at the descending crossing of this frame origin.
    /// The smaller root of a toss would catch the pet on its way up.
    pub fn descent(self, y: f64) -> Option<f64> {
        let height = y - self.start.1;
        let t = match self.path {
            Path::Leap(leap) => leap.descent(height)?,
            Path::Drop { body, glide, .. } => drop_time(height / body, glide),
            Path::Toss(toss) => toss.descent(height / toss.body)?,
        };
        // 先按真实交点排序，再量化到毫秒。同一毫秒内撞墙之后的窗沿不能抢先。
        (t >= 0. && t <= self.end).then_some(t)
    }

    pub fn position(self, ms: u64) -> (f64, f64) {
        self.at((ms as f64 / 1_000.).min(self.end))
    }

    pub fn at(self, seconds: f64) -> (f64, f64) {
        let (dx, dy) = match self.path {
            Path::Leap(leap) => (leap.dx * ease((seconds * 2.).min(1.)), leap.dy(seconds)),
            Path::Drop { body, vx, glide } => {
                let drift = seconds.min(0.25);
                let t = if glide {
                    seconds.min(SPREAD_MS as f64 / 1_000.)
                } else {
                    seconds
                };
                (
                    vx * drift * (1. - 2. * drift),
                    body * (10. * t * t + 2.4 * (seconds - t)),
                )
            }
            Path::Toss(toss) => (toss.body * toss.dx(seconds), toss.body * toss.dy(seconds)),
        };
        (self.start.0 + dx, self.start.1 + dy)
    }
}

/// A short walk or run with at most one turnaround. Re-plan the remaining
/// time when a supporting window moves or its exposed segment changes.
#[derive(Clone, Copy, Debug)]
pub(crate) struct Trip {
    start: f64,
    speed: f64,
    room: f64,
    distance: f64,
    at: u64,
    pub until: u64,
}

impl Trip {
    // 第一次越过折返点的整毫秒。移动窗沿平移时这个时刻不变。
    pub fn turn_at(self) -> Option<u64> {
        if self.distance <= self.room {
            return None;
        }
        let tick = (self.room * 1_000. / self.speed.abs()) as u64;
        let passed = self.speed.abs() * tick as f64 / 1_000. > self.room;
        Some(self.at + tick + u64::from(!passed))
    }

    pub fn translate(&mut self, dx: f64) {
        self.start += dx;
    }

    pub fn new(
        (x, mut left): (f64, bool),
        (min, max): (f64, f64),
        speed: f64,
        now: u64,
        ms: u64,
    ) -> Option<Self> {
        let a = x - min;
        let b = max - x;
        if a.max(b) < 1. || ms == 0 {
            return None;
        }
        if (if left { a } else { b }) < speed * 0.4 {
            left = a > b;
        }
        let room = if left { a } else { b };
        let wanted = speed * ms as f64 / 1_000.;
        let distance = if wanted > room + speed * 0.2 && max - min > speed * 0.4 {
            wanted.min(room + max - min)
        } else {
            wanted.min(room)
        };
        Some(Self {
            start: x,
            speed: if left { -speed } else { speed },
            room,
            distance,
            at: now,
            until: now + ms.min(crossing_ms(distance / speed)),
        })
    }

    pub fn sample(self, now: u64) -> (f64, bool) {
        let dx = (self.speed.abs() * (now - self.at) as f64 / 1_000.).min(self.distance);
        let turned = dx > self.room;
        let progress = if turned { 2. * self.room - dx } else { dx };
        (
            self.start + self.speed.signum() * progress,
            (self.speed < 0.) != turned,
        )
    }
}

#[derive(Clone, Copy, Debug)]
pub(crate) struct Climb {
    y: f64,
    stride: f64,
    pub duration_ms: u64,
}

impl Climb {
    pub fn new(y: f64, floor: f64, body: f64) -> Self {
        let steps = ((floor - y) / (0.5 * body)).ceil().max(1.);
        Self {
            y,
            stride: (floor - y) / steps,
            duration_ms: (steps as u64 * 1_000).div_ceil(3),
        }
    }

    pub fn position(self, ms: u64) -> f64 {
        // Four frames per paw at 12 fps. Grip for the first frame, then
        // ease down one equal stride over the next three.
        let beats = ms as f64 * 3. / 1_000.;
        let u = ((beats.fract() - 0.25) / 0.75).max(0.);
        self.y + self.stride * (beats.floor() + u * u * (3. - 2. * u))
    }
}
