//! A ticket describes two exact exposed banks. No later sample may
//! substitute a nearby point, a different span or a second solution.
use super::{Contact, EDGE_EPS, PvWindow, Support, Windows};
use crate::physics::{
    Bounds, body,
    roam::{Goal, Lift, Route},
};

#[derive(Clone, Copy, Debug)]
pub(crate) struct Crossing {
    source: Support,
    target: Support,
    x: f64,
    pub route: Route,
}

impl Crossing {
    pub fn same(self, other: Self) -> bool {
        self.source == other.source && self.target == other.target && self.x == other.x
    }

    pub fn left(self) -> bool {
        self.route.goal.x < self.x
    }

    pub fn lands(self, hit: Contact) -> bool {
        self.target == hit.support && (self.route.goal.x - hit.x).abs() <= EDGE_EPS
    }
}

impl Windows {
    /// Ordered left, right. Never stop a search after the first success:
    /// an ambiguous direction must stay closed. Broad-phase filtering
    /// precedes projection and the continuous sweep.
    pub fn crossings(
        &self,
        source: Support,
        x: f64,
        area: Bounds,
        size: f64,
    ) -> [Option<Crossing>; 2] {
        let b = body(size);
        let margin = 0.09 * b;
        let mut result = [None, None];
        if (x - source.left).min(source.right - x) + EDGE_EPS < margin
            || source.y - 0.60 * b < area.top
        {
            return result;
        }
        let mut ambiguous = [false; 2];
        let reach = 2.25 * b;
        for (index, &window) in self.0.iter().enumerate() {
            if window.id == source.window.id
                || (window.top - source.window.top).abs() > 0.10 * b + EDGE_EPS
                || window.right - window.left + EDGE_EPS < b + 2. * margin
                || window.right < x - reach
                || window.left > x + size + reach
            {
                continue;
            }
            self.spans(index, area, size, (x, reach + EDGE_EPS), 0., |target| {
                if target.right - target.left + EDGE_EPS < 2. * margin {
                    return;
                }
                // Origins already include the transparent margins. Subtract
                // one body width to get the actual edge-to-edge gap.
                let (side, gap, to) = if target.left > x {
                    (1, target.left - source.right - b, target.left + margin)
                } else {
                    (0, source.left - target.right - b, target.right - margin)
                };
                if ambiguous[side]
                    || gap < -EDGE_EPS
                    || gap > 0.75 * b + EDGE_EPS
                    || (to - x).abs() > reach + EDGE_EPS
                {
                    return;
                }
                let goal = Goal {
                    window,
                    x: to,
                    y: target.y,
                    lift: Lift::Hop,
                };
                let route = Route::new((x, source.y), goal, area, b);
                let plan = Crossing {
                    source,
                    target,
                    x,
                    route,
                };
                let hit = self.cross_contact(plan, 0, area, size);
                if hit.is_some_and(|h| plan.lands(h)) && !self.cross_blocked(plan, 0, hit, size) {
                    ambiguous[side] = result[side].is_some();
                    result[side] = (!ambiguous[side]).then_some(plan);
                }
            });
        }
        result
    }

    pub fn cross_contact(
        &self,
        plan: Crossing,
        age: u64,
        area: Bounds,
        size: f64,
    ) -> Option<Contact> {
        self.first_contact(age, area, size, 0, |y| plan.route.descent(y))
    }

    /// Only scan the remaining path, up to the earlier of the original
    /// appointment and the next complete catch. A lost goal alone doesn't
    /// cancel velocity. The cleared air beyond it is not a promised route.
    pub fn cross_blocked(&self, plan: Crossing, age: u64, hit: Option<Contact>, size: f64) -> bool {
        let route = plan.route;
        let start = age as f64 / 1000.;
        let end = hit
            .and_then(|h| route.descent(h.support.y))
            .map_or(route.end(), |(t, _)| route.end().min(t));
        if start >= end {
            return false;
        }
        let source = plan.source.window;
        let goal = plan.target.window;
        let index = |id| self.0.iter().position(|w| w.id == id);
        let last = match (index(source.id), index(goal.id)) {
            (Some(a), Some(b)) => a.max(b),
            _ => self.0.len(),
        };
        self.0.iter().enumerate().any(|(i, &w)| {
            if i > last {
                return false;
            }
            let bank = w.id == source.id
                || w.id == goal.id
                || hit.is_some_and(|h| w.id == h.support.window.id);
            route.sweeps(w, size, self.foot(size), start, end, bank)
        })
    }

    pub fn rows(&self) -> &[PvWindow] {
        &self.0
    }
}
