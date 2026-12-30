//! Analytic paths for voluntary ascent. The time parameter is seconds from
//! liftoff. Only the descending branch can make contact with a ledge.
use super::{Bounds, crossing_ms};
use crate::windows::PvWindow;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Lift {
    Fly,
    Hop,
}

#[derive(Clone, Copy, Debug)]
pub(crate) struct Goal {
    pub window: PvWindow,
    pub x: f64,
    pub y: f64,
    pub lift: Lift,
}

#[derive(Clone, Copy, Debug)]
pub(crate) struct Route {
    pub goal: Goal,
    from: (f64, f64),
    body: f64,
    pub peak: f64,
    up: f64,
    end: f64,
}

impl Route {
    pub fn new(from: (f64, f64), goal: Goal, area: Bounds, body: f64) -> Self {
        let (peak, up) = match goal.lift {
            Lift::Fly => {
                let peak = (goal.y - 0.30 * body).max(area.top);
                let length = (goal.x - from.0).hypot(from.1 - peak);
                let ms = (1000. * length / (6. * body)).ceil().max(640.);
                (peak, ms / 1000.)
            }
            Lift::Hop => (from.1 - 0.6 * body, 24_f64.sqrt() / 20.),
        };
        let end = up + ((goal.y - peak) / (10. * body)).sqrt();
        Self {
            goal,
            from,
            body,
            peak,
            up,
            end,
        }
    }

    pub fn apex_ms(self) -> u64 {
        crossing_ms(self.up)
    }

    pub fn duration_ms(self) -> u64 {
        crossing_ms(self.end)
    }

    pub fn position(self, age: u64) -> (f64, f64) {
        let t = age as f64 / 1000.;
        if t >= self.end {
            return (self.goal.x, self.goal.y);
        }
        if self.goal.lift == Lift::Fly && t < self.up {
            let u = t / self.up;
            let smooth = u * u * (3. - 2. * u);
            return (
                self.from.0 + (self.goal.x - self.from.0) * smooth,
                self.from.1 + (self.peak - self.from.1) * smooth,
            );
        }
        self.parabola(t)
    }

    // Writing the hop around its vertex gives the same expression as the
    // flight's short settling arc. The hop keeps moving horizontally.
    fn parabola(self, t: f64) -> (f64, f64) {
        let x = match self.goal.lift {
            Lift::Fly => self.goal.x,
            Lift::Hop => self.from.0 + (self.goal.x - self.from.0) * (t / self.end),
        };
        (x, self.peak + 10. * self.body * (t - self.up).powi(2))
    }

    pub fn end(self) -> f64 {
        self.end
    }

    /// Cross keeps the original parabola and horizontal velocity even
    /// beyond its planned landing. Only real contact can end this motion.
    pub fn arc(self, age: u64) -> (f64, f64) {
        debug_assert_eq!(self.goal.lift, Lift::Hop);
        self.parabola(age as f64 / 1000.)
    }

    pub fn descent(self, y: f64) -> Option<(f64, f64)> {
        if y < self.peak {
            return None;
        }
        let t = self.up + ((y - self.peak) / (10. * self.body)).sqrt();
        Some((t, self.parabola(t).0))
    }

    /// The ascending fly segment is straight in space despite its easing.
    /// Parameterize it by displacement. Hops use seconds, as their x is
    /// affine in time. Intersect that parameter interval with the expanded
    /// horizontal obstacle before finding the exact swept vertical range.
    pub fn sweeps(
        self,
        w: PvWindow,
        size: f64,
        foot: f64,
        start: f64,
        end: f64,
        landing: bool,
    ) -> bool {
        let fly = self.goal.lift == Lift::Fly;
        let (mut lo, mut hi) = if fly { (0., 1.) } else { (start, end) };
        let inset = (size - self.body) / 2.;
        let a = w.left - (size - inset) - self.from.0;
        let b = w.right - inset - self.from.0;
        let dx = (self.goal.x - self.from.0) / if fly { 1. } else { self.end };
        if dx == 0. {
            if a > 0. || b < 0. {
                return false;
            }
        } else {
            lo = lo.max((a / dx).min(b / dx));
            hi = hi.min((a / dx).max(b / dx));
            if lo > hi {
                return false;
            }
        }
        let (top, bottom) = if fly {
            let y = |p| self.from.1 + (self.peak - self.from.1) * p;
            (
                y(hi),
                if hi == 1. {
                    y(lo).max(self.goal.y)
                } else {
                    y(lo)
                },
            )
        } else {
            let y = |t| self.parabola(t).1;
            (y(self.up.clamp(lo, hi)), y(lo).max(y(hi)))
        };
        // A supporting top can touch the sole at takeoff or touchdown.
        top <= w.bottom
            && if landing {
                bottom + foot > w.top + 1e-9
            } else {
                bottom + foot >= w.top
            }
    }

    pub fn crossing(self, y: f64) -> Option<(f64, f64)> {
        if y > self.goal.y {
            return None;
        }
        self.descent(y)
    }
}
