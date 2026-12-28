//! Recognize activity from one short-lived sample. No pointer history, clock
//! source or platform callbacks live here. All times use the pv_step clock.

const NEAR_MS: u32 = 60;
const FAR_MS: u32 = 180;
const EXPIRE_MS: u64 = 240;
const STILL_MS: u64 = 360;
const COOLDOWN_MS: u64 = 6_000;

struct Sample {
    x: f64,
    y: f64,
    at: u64,
    moved_at: u64,
    interested: bool,
}

#[derive(Default)]
pub(crate) struct Pointer {
    last: Option<Sample>,
    ready_at: u64,
    needs_exit: bool,
}

impl Pointer {
    pub fn clear(&mut self) {
        self.last = None;
    }

    pub fn departed(&mut self) {
        self.clear();
        self.needs_exit = false;
    }

    pub fn expire(&mut self, now: u64) {
        if self.last.as_ref().is_some_and(|p| now - p.at > EXPIRE_MS) {
            self.clear();
        }
    }

    pub fn delay(&self, now: u64) -> u32 {
        if now < self.ready_at {
            0
        } else if self
            .last
            .as_ref()
            .is_some_and(|p| now - p.moved_at < STILL_MS)
        {
            NEAR_MS
        } else {
            FAR_MS
        }
    }

    pub fn launched(&mut self, now: u64) {
        self.clear();
        self.ready_at = now + COOLDOWN_MS;
        self.needs_exit = true;
    }

    pub fn observe(
        &mut self,
        now: u64,
        (x, y): (f64, f64),
        (cx, cy): (f64, f64),
        body: f64,
    ) -> Option<Leap> {
        let dx = (x - cx) / body;
        let dy = (y - cy) / body;
        let radius = dx.hypot(dy);
        if radius >= 2.25 {
            self.needs_exit = false;
        }
        if self.needs_exit || !(0.8..=3.).contains(&radius) || dx.abs().max(dy.abs()) < 0.66 {
            self.clear();
            return None;
        }

        // Compare absolute pointer positions, using the *same* current center
        // for both. A pet or supporting window moving under a cursor does not
        // count as pointer motion.
        let mut sample = Sample {
            x,
            y,
            at: now,
            moved_at: now,
            interested: false,
        };
        let mut confirmed = false;
        if let Some(last) = &self.last {
            let elapsed = now - last.at;
            let step = (x - last.x).hypot(y - last.y) / body;
            if step < 0.035 {
                sample.moved_at = last.moved_at;
            }
            let speed = step * 1_000. / elapsed.max(1) as f64;
            if (32..=EXPIRE_MS).contains(&elapsed)
                && (0.035..=1.2).contains(&step)
                && (0.45..=8.).contains(&speed)
                && radius <= 1.9
                && dy <= 0.55
            {
                let previous = (last.x - cx).hypot(last.y - cy) / body;
                let gain = previous - radius;
                let approaching = gain >= 0.035 && gain >= 0.35 * step;
                let waving = previous <= 1.9 && step >= 0.06 && gain.abs() <= 0.65 * step;
                sample.interested = approaching || waving;
                confirmed = sample.interested && last.interested;
            }
        }
        self.last = Some(sample);
        confirmed.then(|| Leap::towards(dx, dy, body))
    }
}

/// A render offset on the original footing. Neither this target nor the
/// current airborne position is ever fed back into the grounded simulation.
#[derive(Clone, Copy, Debug)]
pub(crate) struct Leap {
    pub dx: f64,
    pub rise: f64,
    pub left: bool,
}

impl Leap {
    fn towards(dx: f64, dy: f64, body: f64) -> Self {
        let mut reach = (dx.abs() * 0.52).min(0.82);
        let mut rise = (0.44 - 0.42 * dy).clamp(0.33, 0.94);
        // Half the frame is 0.60 bodies. Keep a further 0.06 clear on the
        // dominant axis so a stopped pointer can still click behind the pet.
        if dx.abs() >= -dy {
            reach = reach.min((dx.abs() - 0.66).max(0.));
        } else {
            rise = rise.min((-dy - 0.66).max(0.));
        }
        Self {
            dx: dx.signum() * reach * body,
            rise: rise * body,
            left: dx < 0.,
        }
    }

    pub fn offset(self, age: u64) -> (f64, f64) {
        // Three beats to crouch. The paws land at the start of beat 15.
        // Reach a little after the apex, then draw back into the last tile.
        let t = (age.saturating_sub(125) as f64 / 500.).min(1.);
        let reach = (t / 0.56).min((1. - t) / 0.44);
        let arc = 4. * t * (1. - t);
        (
            self.dx * reach * reach * (3. - 2. * reach),
            -self.rise * arc * arc * (2. - arc),
        )
    }
}
