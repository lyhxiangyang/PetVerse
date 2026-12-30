//! Geometry in logical points. Window order is z order, independent of the
//! order in which the feet cross their top edges.
mod cross;
mod roam;
use crate::physics::{Bounds, Flight, body, crossing_ms};
pub(crate) use cross::Crossing;
pub(crate) use roam::Survey;

pub(crate) const MAX_WINDOWS: usize = 256;
// 104 点的半个身位是循环小数。同一实际边界经中心、宽度或边距换算
// 会相差几个 ulp。仅合并重合端点，不借用轻放的 8 点纵向余量。
const EDGE_EPS: f64 = 1e-9;

#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq)]
pub(crate) struct PvWindow {
    pub id: u64,
    pub left: f64,
    pub top: f64,
    pub right: f64,
    pub bottom: f64,
}

impl PvWindow {
    fn valid(self) -> bool {
        self.id != 0
            && Bounds {
                left: self.left,
                top: self.top,
                right: self.right,
                bottom: self.bottom,
            }
            .valid()
    }
}

#[cfg(test)]
pub(crate) fn foot(size: f64) -> f64 {
    Windows::new(crate::pack::bundled().unwrap().info).foot(size)
}

/// A contiguous interval of safe frame origins on a single window.
#[derive(Clone, Copy, Debug, PartialEq)]
pub(crate) struct Support {
    pub window: PvWindow,
    pub left: f64,
    pub right: f64,
    pub y: f64,
}

impl Support {
    pub fn nearest(self, x: f64) -> f64 {
        x.clamp(self.left, self.right)
    }
}

#[derive(Clone, Copy, Debug)]
pub(crate) struct Contact {
    pub support: Support,
    pub x: f64,
    pub ms: u64,
}

pub(crate) struct Windows(Vec<PvWindow>, f64);

impl Windows {
    pub fn new(info: crate::pack::PvPackInfo) -> Self {
        Self(Vec::new(), f64::from(info.baseline) / f64::from(info.cell))
    }

    pub fn foot(&self, size: f64) -> f64 {
        self.1 * size
    }

    pub fn reliable(rows: &[PvWindow]) -> bool {
        rows.len() < MAX_WINDOWS
            && rows
                .iter()
                .enumerate()
                .all(|(i, row)| row.valid() && !rows[..i].iter().any(|prior| prior.id == row.id))
    }

    pub fn update(&mut self, snapshot: &[PvWindow]) -> bool {
        let snapshot = &snapshot[..snapshot.len().min(MAX_WINDOWS)];
        if self.0 == snapshot {
            return false;
        }
        self.0.clear();
        for &window in snapshot {
            if window.valid() && !self.0.iter().any(|w| w.id == window.id) {
                self.0.push(window);
            }
        }
        true
    }

    fn open_span(
        &self,
        index: usize,
        area: Bounds,
        size: f64,
        target: f64,
        reach: f64,
    ) -> Option<Support> {
        let mut best = None;
        let mut distance = reach;
        self.spans(index, area, size, (target, reach), 0., |lane| {
            let delta = (lane.nearest(target) - target).abs();
            if delta <= distance {
                distance = delta;
                best = Some(lane);
            }
        });
        best
    }

    // The ordinary catch has no extra headroom requirement. A survey
    // projects foreground blockers to the peak of its intended trajectory.
    fn spans(
        &self,
        index: usize,
        area: Bounds,
        size: f64,
        (target, reach): (f64, f64),
        above: f64,
        mut visit: impl FnMut(Support),
    ) {
        let window = self.0[index];
        let y = window.top - self.foot(size);
        if area.right - area.left < size || y < area.top || y + size > area.bottom {
            return;
        }
        // The entire body must fit on one exposed segment. The transparent
        // margins can overhang a window, but the frame stays on screen.
        let inset = (size - body(size)) / 2.;
        let snap = |edge: f64| {
            if (edge - target).abs() <= EDGE_EPS {
                target
            } else {
                edge
            }
        };
        let mut left = area.left.max(snap(window.left - inset));
        let right = area.end(size).min(snap(window.right - (size - inset)));
        if left > right + EDGE_EPS || left > target + reach || right < target - reach {
            return;
        }

        // Project nearer windows across the whole band from head to feet,
        // including the contact line itself. Union their forbidden intervals
        // from left to right, retaining the closest gap on either side.
        let mut blocked = Vec::new();
        for w in &self.0[..index] {
            if w.top <= window.top && w.bottom > y - above {
                let start = snap(w.left - (size - inset));
                let end = snap(w.right - inset);
                if end > left && start < right {
                    if start < target - reach && end > target + reach {
                        return;
                    }
                    blocked.push((start, end));
                }
            }
        }
        blocked.sort_unstable_by(|a, b| a.0.total_cmp(&b.0));
        for (start, end) in blocked.into_iter().chain([(right, right)]) {
            if left <= start + EDGE_EPS {
                let (min, max) = if left > start {
                    let point = left.clamp(area.left, area.end(size));
                    (point, point)
                } else {
                    (left, start)
                };
                let lane = Support {
                    window,
                    left: min,
                    right: max,
                    y,
                };
                visit(lane);
            }
            left = left.max(end);
        }
    }

    pub fn contains(&self, id: u64) -> bool {
        self.0.iter().any(|w| w.id == id)
    }

    pub fn follow(
        &self,
        previous: Support,
        area: Bounds,
        size: f64,
        x: f64,
    ) -> Option<(Support, f64)> {
        let i = self.0.iter().position(|w| w.id == previous.window.id)?;
        // Keep the local coordinate relative to the *unclipped* window.
        let target = x + (self.0[i].left - previous.window.left);
        let support = self.open_span(i, area, size, target, body(size))?;
        Some((support, support.nearest(target)))
    }

    // Only a direct gentle release may correct a few points of undershoot.
    // A new snapshot, a lost perch or a fast throw must never pull upward.
    pub fn placement(&self, x: f64, y: f64, area: Bounds, size: f64) -> Option<Support> {
        self.0
            .iter()
            .enumerate()
            .filter_map(|(i, w)| {
                if !(0.0..=8.).contains(&(y + self.foot(size) - w.top)) {
                    return None;
                }
                self.open_span(i, area, size, x, 0.)
            })
            .max_by(|a, b| a.y.total_cmp(&b.y))
    }

    pub fn catch(&self, flight: Flight, age: u64, area: Bounds, size: f64) -> Option<Contact> {
        self.catch_except(flight, age, area, size, 0)
    }

    pub fn catch_except(
        &self,
        flight: Flight,
        age: u64,
        area: Bounds,
        size: f64,
        skip: u64,
    ) -> Option<Contact> {
        self.first_contact(age, area, size, skip, |y| {
            let t = flight.descent(y)?;
            Some((t, flight.at(t).0))
        })
    }

    fn first_contact(
        &self,
        age: u64,
        area: Bounds,
        size: f64,
        skip: u64,
        crossing: impl Fn(f64) -> Option<(f64, f64)>,
    ) -> Option<Contact> {
        let mut first = None;
        let mut top = f64::INFINITY;
        for (i, window) in self.0.iter().enumerate() {
            if window.id == skip || window.top >= top {
                continue;
            }
            let Some((t, x)) = crossing(window.top - self.foot(size)) else {
                continue;
            };
            // Only a future crossing counts. A surface moved out from under
            // the pet must not catch it again at the old point at t = 0.
            let ms = crossing_ms(t);
            if ms <= age {
                continue;
            }
            let x = x.clamp(area.left, area.end(size));
            if let Some(support) = self.open_span(i, area, size, x, 0.) {
                top = window.top;
                first = Some(Contact { support, x, ms });
            }
        }
        first
    }
}
