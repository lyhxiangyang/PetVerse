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

/// Analytical motion against the M1 desktop floor. Travel is a function of
/// elapsed time, so a late render can't change the throw or skip a collision.
#[derive(Clone, Copy, Debug)]
pub(crate) struct Flight {
    pub manual: bool,
    pub glide: bool,
    body: f64,
    vx: f64,
}

impl Flight {
    pub fn new(body: f64, height: f64, vx: f64, manual: bool) -> Self {
        Self {
            body,
            manual,
            glide: height > 1.5 * body,
            vx: if vx.is_finite() && vx.abs() >= 4.0 * body {
                vx.clamp(-8.0 * body, 8.0 * body)
            } else {
                0.0
            },
        }
    }

    pub fn drift(self, ms: u64) -> f64 {
        // A triangle under the velocity curve, at most 8 body/s * .25s / 2.
        let t = ms.min(250) as f64 / 1_000.0;
        self.vx * t * (1.0 - 2.0 * t)
    }

    pub fn drop(self, ms: u64) -> f64 {
        let free = if self.glide { ms.min(SPREAD_MS) } else { ms };
        let t = free as f64 / 1_000.0;
        self.body * (10.0 * t * t + 2.4 * (ms - free) as f64 / 1_000.0)
    }

    pub fn contact_ms(self, age: u64, remaining: f64) -> u64 {
        let distance = self.drop(age) + remaining;
        let spread = self.drop(SPREAD_MS);
        let time = if self.glide && distance > spread {
            SPREAD_MS as f64 + 1_000.0 * (distance - spread) / (2.4 * self.body)
        } else {
            1_000.0 * (distance / (10.0 * self.body)).sqrt()
        };
        (time.ceil() as u64).max(age)
    }
}
