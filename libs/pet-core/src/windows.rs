//! Geometry in logical points. Window order is z order, independent of the
//! order in which the feet cross their top edges.
use crate::physics::{Bounds, Flight, body, crossing_ms};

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

pub(crate) fn foot(size: f64) -> f64 {
    size * 250. / 256.
}

/// A contiguous interval of safe frame origins on a single window.
#[derive(Clone, Copy, Debug)]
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

    // 只允许从窗口本身露出的自由端起跳。遮挡造成的区段尽头和屏幕边界
    // 仍是硬限制，即便指针已经越过被遮住的那一段。
    pub fn free_end(self, left: bool, area: Bounds, size: f64) -> bool {
        let inset = (size - body(size)) / 2.;
        if left {
            self.left > area.left && (self.left - (self.window.left - inset)).abs() < EDGE_EPS
        } else {
            self.right < area.end(size)
                && (self.right - (self.window.right - size + inset)).abs() < EDGE_EPS
        }
    }
}

#[derive(Clone, Copy, Debug)]
pub(crate) struct Contact {
    pub support: Support,
    pub x: f64,
    pub ms: u64,
}

#[derive(Default)]
pub(crate) struct Windows(Vec<PvWindow>);

impl Windows {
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
        let window = self.0[index];
        let y = window.top - foot(size);
        if area.right - area.left < size || y < area.top || y + size > area.bottom {
            return None;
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
            return None;
        }

        // Project nearer windows across the whole band from head to feet,
        // including the contact line itself. Union their forbidden intervals
        // from left to right, retaining the closest gap on either side.
        let mut blocked = Vec::new();
        for w in &self.0[..index] {
            if w.top <= window.top && w.bottom > y {
                let start = snap(w.left - (size - inset));
                let end = snap(w.right - inset);
                if end > left && start < right {
                    if start < target - reach && end > target + reach {
                        return None;
                    }
                    blocked.push((start, end));
                }
            }
        }
        blocked.sort_unstable_by(|a, b| a.0.total_cmp(&b.0));
        let mut best = None;
        let mut distance = reach;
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
                let delta = (lane.nearest(target) - target).abs();
                if delta <= distance {
                    distance = delta;
                    best = Some(lane);
                }
            }
            left = left.max(end);
        }
        best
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

    /// The support interval already protects the grounded body. Also check
    /// the air above the entire reach against windows in front of this one.
    pub fn headroom(&self, s: Support, size: f64, x: f64, dx: f64) -> f64 {
        let inset = (size - body(size)) / 2.;
        let left = x + dx.min(0.) + inset;
        let right = x + dx.max(0.) + size - inset;
        self.0
            .iter()
            .take_while(|w| w.id != s.window.id)
            .filter(|w| w.left < right && w.right > left && w.bottom <= s.y)
            .map(|w| s.y - w.bottom)
            .fold(f64::INFINITY, f64::min)
    }

    pub fn leap_limits(&self, s: Support, area: Bounds, size: f64, left: bool) -> (f64, f64) {
        if !s.free_end(left, area, size) {
            return (s.left, s.right);
        }
        let inset = (size - body(size)) / 2.;
        let mut limits = (area.left, area.end(size));
        for w in self.0.iter().take_while(|w| w.id != s.window.id) {
            if w.top < s.window.top && w.bottom > s.y {
                if left && w.right <= s.window.left {
                    limits.0 = limits.0.max(w.right - inset);
                } else if !left && w.left >= s.window.right {
                    limits.1 = limits.1.min(w.left - size + inset);
                }
            }
        }
        limits
    }

    // Only a direct gentle release may correct a few points of undershoot.
    // A new snapshot, a lost perch or a fast throw must never pull upward.
    pub fn placement(&self, x: f64, y: f64, area: Bounds, size: f64) -> Option<Support> {
        self.0
            .iter()
            .enumerate()
            .filter_map(|(i, w)| {
                if !(0.0..=8.).contains(&(y + foot(size) - w.top)) {
                    return None;
                }
                self.open_span(i, area, size, x, 0.)
            })
            .max_by(|a, b| a.y.total_cmp(&b.y))
    }

    pub fn catch(&self, flight: Flight, age: u64, area: Bounds, size: f64) -> Option<Contact> {
        let mut first = None;
        let mut top = f64::INFINITY;
        for (i, window) in self.0.iter().enumerate() {
            if window.top >= top {
                continue;
            }
            let Some(t) = flight.descent(window.top - foot(size)) else {
                continue;
            };
            // Only a future crossing counts. A surface moved out from under
            // the pet must not catch it again at the old point at t = 0.
            let ms = crossing_ms(t);
            if ms <= age {
                continue;
            }
            let x = flight.at(t).0.clamp(area.left, area.end(size));
            if let Some(support) = self.open_span(i, area, size, x, 0.) {
                top = window.top;
                first = Some(Contact { support, x, ms });
            }
        }
        first
    }
}
