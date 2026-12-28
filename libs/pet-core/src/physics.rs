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

pub(crate) const SPREAD_MS: u64 = 167;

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

#[derive(Clone, Copy, Debug)]
enum Path {
    Drop {
        body: f64,
        vx: f64,
    },
    Toss {
        dx: f64,
        vy: f64,
        gravity: f64,
        time: f64,
    },
}

/// Sample from the release point and elapsed time. Neither the arc nor its
/// contact time depends on when a platform happened to render the last frame.
#[derive(Clone, Copy, Debug)]
pub(crate) struct Flight {
    pub manual: bool,
    pub glide: bool,
    pub duration_ms: u64,
    start: (f64, f64),
    path: Path,
}

impl Flight {
    /// The original horizontal release and straight, feathered descent.
    pub fn drop(start: (f64, f64), body: f64, height: f64, vx: f64, manual: bool) -> Self {
        let glide = height > 1.5 * body;
        let vx = if vx.is_finite() && vx.abs() >= 4. * body {
            vx.clamp(-8. * body, 8. * body)
        } else {
            0.
        };
        Self {
            start,
            manual,
            glide,
            duration_ms: crossing_ms(drop_time(height / body, glide)),
            path: Path::Drop { body, vx },
        }
    }

    pub fn toss((x, y): (f64, f64), size: f64, area: Bounds, vx: f64, vy: f64) -> Self {
        let body = body(size);
        let height = area.floor(size) - y;
        let gravity = 20. * body;
        // Fit the apex to available headroom before launch. Clamping a free
        // arc at render time would make the pet stick to the ceiling.
        let vy = vy.max(-(2. * gravity * (y - area.top)).sqrt());
        let rise = vy.min(0.).powi(2) / (2. * gravity);
        let time = ((vy * vy + 2. * gravity * height).sqrt() - vy) / gravity;
        // Spread the available distance over the full arc, even near a wall.
        // This keeps horizontal speed constant right up to contact.
        let reach = 5. * body;
        let dx = (vx * 0.8 * time)
            .clamp(-reach, reach)
            .clamp(area.left - x, area.end(size) - x);
        Self {
            start: (x, y),
            manual: true,
            glide: height + rise > 1.5 * body,
            duration_ms: crossing_ms(time),
            path: Path::Toss {
                dx,
                vy,
                gravity,
                time,
            },
        }
    }

    pub fn horizontal(self) -> f64 {
        match self.path {
            Path::Drop { vx, .. } => vx,
            Path::Toss { dx, .. } => dx,
        }
    }

    /// Seconds from launch at the descending crossing of this frame origin.
    /// The smaller root of a toss would catch the pet on its way up.
    pub fn descent(self, y: f64) -> Option<f64> {
        let height = y - self.start.1;
        let t = match self.path {
            Path::Drop { body, .. } => drop_time(height / body, self.glide),
            Path::Toss { vy, gravity, .. } => {
                ((vy * vy + 2. * gravity * height).sqrt() - vy) / gravity
            }
        };
        (t >= 0.).then_some(t)
    }

    pub fn position(self, ms: u64) -> (f64, f64) {
        self.at(ms as f64 / 1_000.)
    }

    pub fn at(self, seconds: f64) -> (f64, f64) {
        let (dx, dy) = match self.path {
            Path::Drop { body, vx } => {
                let drift = seconds.min(0.25);
                let t = if self.glide {
                    seconds.min(SPREAD_MS as f64 / 1_000.)
                } else {
                    seconds
                };
                (
                    vx * drift * (1. - 2. * drift),
                    body * (10. * t * t + 2.4 * (seconds - t)),
                )
            }
            Path::Toss {
                dx,
                vy,
                gravity,
                time,
            } => {
                let t = seconds.min(time);
                (
                    if time > 0. { dx * (t / time) } else { 0. },
                    t * (vy + 0.5 * gravity * t),
                )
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
