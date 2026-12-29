//! Select an exposed landing interval once. Subsequent observations only
//! validate that exact destination, never pick another point on the window.
use super::{EDGE_EPS, Windows};
use crate::physics::{
    Bounds, body,
    roam::{Goal, Lift, Route},
};

const MARGIN: f64 = 0.09;
const MAX_TRIALS: usize = 24;

#[derive(Clone, Copy)]
pub(crate) struct Survey {
    pub area: Bounds,
    pub size: f64,
    pub x: f64,
    pub fly: bool,
    pub hop: bool,
    pub last: u64,
}

impl Survey {
    pub fn fits(area: Bounds, size: f64, fly: bool) -> bool {
        let b = body(size);
        area.valid()
            && area.right - area.left + EDGE_EPS >= size + 2. * MARGIN * b
            && area.floor(size) - area.top + EDGE_EPS >= b * if fly { 0.30 } else { 0.60 }
    }
}

impl Windows {
    pub fn destination(&self, survey: Survey) -> Option<Route> {
        let Survey {
            area,
            size,
            x,
            fly,
            hop,
            last,
        } = survey;
        let b = body(size);
        let origin = (x, area.floor(size));
        let center = (area.left + area.end(size)) / 2.;
        let reach = (0.65 * (area.right - area.left)).min(12. * b);
        let mut candidates = Vec::new();
        for (i, &window) in self.0.iter().enumerate() {
            let y = window.top - self.foot(size);
            let rise = origin.1 - y;
            if rise + EDGE_EPS < 0.30 * b || rise > 18. * b + EDGE_EPS || y < area.top {
                continue;
            }
            for lift in [Lift::Hop, Lift::Fly] {
                let (above, limit) = match lift {
                    Lift::Hop
                        if hop
                            && rise <= 0.50 * b + EDGE_EPS
                            && origin.1 - 0.60 * b >= area.top =>
                    {
                        (0.60 * b - rise, reach.min(2.25 * b))
                    }
                    Lift::Fly if fly => ((y - area.top).min(0.30 * b), reach),
                    _ => continue,
                };
                self.spans(i, area, size, (x, limit), above, |lane| {
                    let left = lane.left + MARGIN * b;
                    let right = lane.right - MARGIN * b;
                    if left > right {
                        return;
                    }
                    // An overlong low ledge can cover the launch point even
                    // if neither of its ends is within jumping distance.
                    for point in [left, right, x.clamp(left, right)] {
                        let dx = (point - x).abs();
                        if dx > limit + EDGE_EPS {
                            continue;
                        }
                        let goal = Goal {
                            window,
                            x: point,
                            y,
                            lift,
                        };
                        let score = (
                            window.id == last,
                            lift == Lift::Fly,
                            point != left && point != right,
                            (x - center) * (point - center) < 0.,
                            dx - 0.25 * (point - center).abs(),
                        );
                        candidates.push((score, goal));
                    }
                });
            }
        }
        // All coordinates are bounded by Bounds::valid. Preserve front to
        // back order for equal scores and bound the costly full collision pass.
        candidates.sort_by(|a, b| a.0.partial_cmp(&b.0).expect("finite coordinates"));
        candidates
            .into_iter()
            .take(MAX_TRIALS)
            .find_map(|(_, goal)| {
                let route = Route::new(origin, goal, area, b);
                self.confirm(route, area, size).then_some(route)
            })
    }

    pub fn confirm(&self, route: Route, area: Bounds, size: f64) -> bool {
        let goal = route.goal;
        let Some(i) = self.0.iter().position(|&row| row == goal.window) else {
            return false;
        };
        // A hop is still travelling sideways at the apex. A narrow
        // foreground window can cover its head without covering the goal.
        if goal.lift == Lift::Hop {
            let left = route.apex_x() + (size - body(size)) / 2.;
            let right = left + body(size);
            if self.0[..i].iter().any(|w| {
                w.top <= route.peak + self.foot(size)
                    && w.bottom > route.peak
                    && w.left < right
                    && w.right > left
            }) {
                return false;
            }
        }
        let margin = MARGIN * body(size);
        let mut safe = false;
        self.spans(i, area, size, (goal.x, 0.), goal.y - route.peak, |lane| {
            safe |=
                lane.left + margin <= goal.x + EDGE_EPS && lane.right - margin >= goal.x - EDGE_EPS;
        });
        safe && self
            .first_contact(0, area, size, 0, |y| route.crossing(y))
            .is_some_and(|hit| hit.support.window.id == goal.window.id)
    }

    pub fn landing(&self, route: Route, area: Bounds, size: f64) -> Option<super::Support> {
        let goal = route.goal;
        let i = self.0.iter().position(|&row| row == goal.window)?;
        self.open_span(i, area, size, goal.x, 0.)
    }
}
