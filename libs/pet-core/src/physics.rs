pub(crate) mod roam;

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
// Ledge roots and wall intersections are solved independently. Treat
// sub-picosecond disagreement as equality, before millisecond rounding.
const CONTACT_EPS_S: f64 = 1e-12;
/// Round forward to a tick. A fractional display origin can turn an exact
/// 600 ms crossing into 600.0000000000001 ms after subtracting coordinates.
pub(crate) fn crossing_ms(seconds: f64) -> u64 {
    if seconds > 0. {
        ((seconds - CONTACT_EPS_S) * 1_000.).ceil().max(1.) as u64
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

#[derive(Clone, Copy, Debug)]
enum Path {
    Drop { body: f64, vx: f64, glide: bool },
    Toss(Toss),
}

// 甩出后以身位、秒计算。纵向按展翼时刻分段，窗沿求交和画面使用同一条曲线。
#[derive(Clone, Copy, Debug)]
struct Toss {
    body: f64,
    vx: f64,
    vy: f64,
    spread: f64,
    edge: f64,
    drift: Drift,
    ceiling: bool,
}

#[derive(Clone, Copy, Debug)]
enum Drift {
    Glide,
    Brake { reach: f64 },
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

    fn dx(self, t: f64) -> f64 {
        let d = self.vx * t;
        let Drift::Brake { reach } = self.drift else {
            // 斜上甩只看出手速度和已飞时间。瞬时速度为初速的
            // 0.2 + 0.8 / (1 + (d / 4.25)²)^(3/2)，平滑降至 20%，不提前刹停。
            return d * (0.2 + 0.8 / (1. + (d / 4.25).powi(2)).sqrt());
        };
        // 平甩和下甩保留前半程匀速、后半程减速至停的原曲线。
        if reach == 0. {
            return 0.;
        }
        if d.abs() <= 0.5 * reach {
            return d;
        }
        let left = (1.5 * reach - d.abs()).max(0.);
        self.vx.signum() * (reach - 0.5 * (left / reach) * left)
    }

    fn wall_time(self, x: f64, end: f64) -> Option<f64> {
        let distance = (self.edge - x).abs() / self.body;
        if self.vx == 0. || distance > self.dx(end).abs() {
            return None;
        }
        if let Drift::Brake { reach } = self.drift {
            let travel = if distance <= 0.5 * reach {
                distance
            } else {
                1.5 * reach - (2. * reach * (reach - distance)).sqrt()
            };
            return Some(travel / self.vx.abs());
        }
        // 只在出手时求一次滑翔曲线的交点，保留亚毫秒精度与窗沿比较。
        let (mut lo, mut hi) = (0., end);
        for _ in 0..64 {
            let t = (lo + hi) / 2.;
            if self.dx(t).abs() < distance {
                lo = t;
            } else {
                hi = t;
            }
        }
        Some(hi)
    }
}

/// Sample from the release point and elapsed time. Neither the arc nor its
/// contact time depends on when a platform happened to render the last frame.
#[derive(Clone, Copy, Debug)]
pub(crate) struct Flight {
    pub manual: bool,
    pub duration_ms: u64,
    // Only a gripping wall terminates flight. The first lateral collision
    // still exists on a ballistic trajectory, even without a grip.
    pub wall: Option<f64>,
    wall_at: Option<f64>,
    end: f64,
    start: (f64, f64),
    path: Path,
}

impl Flight {
    pub fn vertical(self) -> f64 {
        match self.path {
            Path::Drop { .. } => 0.,
            Path::Toss(t) => t.vy,
        }
    }

    pub fn apex_ms(self) -> u64 {
        if self.vertical() < 0. {
            crossing_ms(-self.vertical() / Toss::GRAVITY)
        } else {
            u64::MAX
        }
    }

    pub fn ceiling(self) -> bool {
        matches!(self.path, Path::Toss(t) if t.ceiling)
    }

    pub fn wall_ms(self) -> u64 {
        self.wall_at.map_or(u64::MAX, crossing_ms)
    }

    pub fn wall_rising(self) -> bool {
        self.wall_at
            .is_some_and(|t| t + CONTACT_EPS_S < -self.vertical() / Toss::GRAVITY)
    }

    // Use the left derivative at contact, in bodies per second. An
    // instantaneous release on the floor has no landing impulse.
    pub fn impact(self) -> (f64, bool) {
        if self.end == 0. {
            return (0., false);
        }
        match self.path {
            Path::Drop { glide: true, .. } if self.end > SPREAD_MS as f64 / 1000. => (2.4, true),
            Path::Drop { .. } => (Toss::GRAVITY * self.end, false),
            Path::Toss(t) if self.end > t.spread => {
                let u = ((self.end - t.spread) / Toss::RAMP).min(1.);
                let speed = t.spread_speed() * (1. - u) + Toss::TERMINAL * u;
                (speed, true)
            }
            Path::Toss(t) => (t.vy + Toss::GRAVITY * self.end, false),
        }
    }

    /// The original horizontal release and straight, feathered descent.
    pub fn drop(
        start: (f64, f64),
        body: f64,
        height: f64,
        vx: f64,
        manual: bool,
        allow_glide: bool,
    ) -> Self {
        let glide = allow_glide && height > 1.5 * body;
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
            wall_at: None,
            duration_ms: crossing_ms(end),
            path: Path::Drop { body, vx, glide },
        }
    }

    // Ease outwards by at most a quarter body. Unlike a release, this is
    // not subject to the user's minimum throw speed or a wall grip.
    pub fn depart(start: (f64, f64), body: f64, height: f64, room: f64, glide: bool) -> Self {
        let mut flight = Self::drop(start, body, height, 0., false, glide);
        if let Path::Drop { vx, .. } = &mut flight.path {
            // The integral of the 250 ms linear slowdown is 1/8 second.
            *vx = (8. * room).clamp(-2. * body, 2. * body);
        }
        flight
    }

    #[cfg(test)]
    pub fn toss(start: (f64, f64), size: f64, area: Bounds, vx: f64, vy: f64) -> Self {
        Self::project(start, size, area, (vx, vy), true, true)
    }

    pub fn project(
        (x, y): (f64, f64),
        size: f64,
        area: Bounds,
        (vx, vy): (f64, f64),
        allow_glide: bool,
        allow_grip: bool,
    ) -> Self {
        let body = body(size);
        let height = (area.floor(size) - y) / body;
        let (vx, vy) = Toss::velocity(vx, vy, body);
        let drift = if allow_glide && vy < 0. {
            Drift::Glide
        } else {
            let u = vx.abs() / 10.;
            Drift::Brake {
                reach: 5. * (u + 0.5 * u * (1. - u)),
            }
        };
        // 上方空间不够就降低起跳速度，避免在天花板平移。
        let limit = -(2. * Toss::GRAVITY * (y - area.top) / body).sqrt();
        let ceiling = vy <= limit && limit < 0.;
        let vy = vy.max(limit);
        let spread = if !allow_glide {
            f64::INFINITY
        } else if vy < 0. {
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
            drift,
            ceiling,
            edge: if vx < 0. { area.left } else { area.end(size) },
        };
        let end = toss.descent(height).unwrap_or_default();
        let wall_at = toss
            .wall_time(x, end)
            .filter(|&t| t > 0. && t + CONTACT_EPS_S < end);
        let mut flight = Self {
            start: (x, y),
            manual: true,
            end,
            wall: None,
            wall_at,
            duration_ms: crossing_ms(end),
            path: Path::Toss(toss),
        };
        flight.grip(0, allow_grip, area.floor(size));
        flight
    }

    // Pausing or opening chat can withdraw permission before contact.
    // Keep the original floor time so this never has to relaunch the pet.
    pub fn grip(&mut self, age: u64, enabled: bool, floor: f64) {
        let (Path::Toss(toss), Some(t)) = (self.path, self.wall_at) else {
            return;
        };
        let height = (floor - self.start.1) / toss.body - toss.dy(t);
        self.wall = (enabled && self.wall_ms() > age && height >= 0.5).then_some(toss.edge);
        self.duration_ms = crossing_ms(self.stop());
    }

    fn stop(self) -> f64 {
        self.wall.and(self.wall_at).unwrap_or(self.end)
    }

    pub fn glide_at(self) -> u64 {
        match self.path {
            Path::Drop { glide: true, .. } => SPREAD_MS,
            Path::Toss(toss) if toss.spread.is_finite() => crossing_ms(toss.spread),
            _ => u64::MAX,
        }
    }

    pub fn horizontal(self) -> f64 {
        match self.path {
            Path::Drop { vx, .. } => vx,
            Path::Toss(toss) => toss.vx * toss.body,
        }
    }

    /// Seconds from launch at the descending crossing of this frame origin.
    /// The smaller root of a toss would catch the pet on its way up.
    pub fn descent(self, y: f64) -> Option<f64> {
        let height = y - self.start.1;
        let t = match self.path {
            Path::Drop { body, glide, .. } => drop_time(height / body, glide),
            Path::Toss(toss) => toss.descent(height / toss.body)?,
        };
        // 先按真实交点排序，再量化到毫秒。同一毫秒内撞墙之后的窗沿不能抢先。
        let stop = self.stop();
        (t >= 0. && t <= stop + CONTACT_EPS_S).then_some(t.min(stop))
    }

    pub fn position(self, ms: u64) -> (f64, f64) {
        self.at((ms as f64 / 1_000.).min(self.stop()))
    }

    pub fn at(self, seconds: f64) -> (f64, f64) {
        let (dx, dy) = match self.path {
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
            Path::Toss(toss) => {
                // 贴墙落地时纵向时钟继续，窗沿取样与画面都停在同一侧边。
                let x = self.start.0 + toss.body * toss.dx(seconds);
                let x = if toss.vx < 0. {
                    x.max(toss.edge)
                } else {
                    x.min(toss.edge)
                };
                return (x, self.start.1 + toss.body * toss.dy(seconds));
            }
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

/// A descent consists of a first grip, zero or more middle steps, and
/// up to two braking steps. A complete middle cycle is skipped arithmetically,
/// so neither long drops nor late wakeups require a per-step replay.
#[derive(Clone, Copy, Debug)]
pub(crate) struct Climb {
    y: f64,
    floor: f64,
    stride: f64,
    steps: u64,
    pub duration_ms: u64,
}

#[derive(Clone, Copy, Debug)]
pub(crate) struct ClimbPhase {
    pub step: u64,
    pub hold_left: u64,
    pub sliding: u64,
    pub slide_ms: u64,
}

#[derive(Clone, Copy)]
struct Step {
    hold: u64,
    slide: u64,
}

impl Step {
    const fn duration(self) -> u64 {
        self.hold + self.slide
    }

    fn phase(self, step: u64, age: u64) -> ClimbPhase {
        ClimbPhase {
            step,
            hold_left: self.hold.saturating_sub(age),
            sliding: age.saturating_sub(self.hold),
            slide_ms: self.slide,
        }
    }
}

const FIRST: Step = Step {
    hold: 200,
    slide: 220,
};
const MIDDLE: [Step; 4] = [
    Step {
        hold: 55,
        slide: 205,
    },
    Step {
        hold: 40,
        slide: 190,
    },
    Step {
        hold: 55,
        slide: 205,
    },
    Step {
        hold: 175,
        slide: 225,
    },
];
const CYCLE_MS: u64 =
    MIDDLE[0].duration() + MIDDLE[1].duration() + MIDDLE[2].duration() + MIDDLE[3].duration();
const BRAKE: Step = Step {
    hold: 70,
    slide: 230,
};
const LAST: Step = Step {
    hold: 110,
    slide: 290,
};

impl Climb {
    pub fn new(y: f64, floor: f64, body: f64) -> Self {
        let steps = ((floor - y) / (0.5 * body)).ceil().max(1.) as u64;
        let brake = u64::from(steps >= 4);
        let last = u64::from(steps >= 2);
        let middle = steps - 1 - brake - last;
        let cycles = middle / MIDDLE.len() as u64;
        let extra = middle % MIDDLE.len() as u64;
        let duration_ms = FIRST.duration()
            + cycles * CYCLE_MS
            + MIDDLE[..extra as usize]
                .iter()
                .map(|s| s.duration())
                .sum::<u64>()
            + brake * BRAKE.duration()
            + last * LAST.duration();
        Self {
            y,
            floor,
            stride: (floor - y) / steps as f64,
            steps,
            duration_ms,
        }
    }

    /// The same half-open phase drives placement and frame selection.
    pub fn phase(self, ms: u64) -> ClimbPhase {
        let ms = ms.min(self.duration_ms - 1);
        if ms < FIRST.duration() {
            return FIRST.phase(0, ms);
        }
        let last_at = self.duration_ms - LAST.duration();
        if ms >= last_at {
            return LAST.phase(self.steps - 1, ms - last_at);
        }
        if self.steps >= 4 && ms >= last_at - BRAKE.duration() {
            return BRAKE.phase(self.steps - 2, ms - (last_at - BRAKE.duration()));
        }
        let middle_ms = ms - FIRST.duration();
        let first_index = 1 + middle_ms / CYCLE_MS * MIDDLE.len() as u64;
        let mut local = middle_ms % CYCLE_MS;
        for (i, beat) in MIDDLE.iter().enumerate() {
            if local < beat.duration() {
                return beat.phase(first_index + i as u64, local);
            }
            local -= beat.duration();
        }
        unreachable!("remainder is shorter than one middle cycle")
    }

    pub fn position(self, ms: u64) -> f64 {
        if ms >= self.duration_ms {
            return self.floor;
        }
        let phase = self.phase(ms);
        let u = phase.sliding as f64 / phase.slide_ms as f64;
        // Accelerate on release, then spend longer braking into a firm grip.
        let w = u * (1.35 - 0.35 * u);
        let progress = w * w * (3. - 2. * w);
        self.y + self.stride * (phase.step as f64 + progress)
    }
}
