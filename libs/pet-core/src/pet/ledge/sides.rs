//! Evidence is per side and per fixed contact. Neither elapsed time on
//! its own nor a z-order change is a moving occluder.
use super::*;

#[derive(Default, Clone, Copy, PartialEq)]
enum Width {
    #[default]
    Unknown,
    Wide,
    Middle,
    Narrow,
}

#[derive(Default)]
struct Side {
    width: Width,
    since: u64,
    armed: bool,
    until: u64,
    baseline: Vec<PvWindow>,
}

impl Side {
    fn observe(&mut self, now: u64, margin: f64, b: f64, rows: &[PvWindow]) {
        let width = if margin > 0.65 * b + EPS {
            Width::Wide
        } else if margin < 0.25 * b - EPS {
            Width::Narrow
        } else {
            Width::Middle
        };
        if width != self.width {
            if self.width == Width::Wide && self.armed {
                self.until = now + 2_000;
            }
            if width == Width::Wide {
                self.armed = false;
            }
            self.since = now;
            self.width = width;
        }
        if self.stable(now, Width::Wide) {
            self.armed = true;
            if self.baseline != rows {
                self.baseline.clear();
                self.baseline.extend_from_slice(rows);
            }
        } else if now > self.until {
            self.armed = false;
        }
    }

    fn stable(&self, now: u64, width: Width) -> bool {
        self.width == width && now >= self.since + 300
    }

    fn closed(&self, s: Support, rows: &[PvWindow], left: bool, size: f64) -> bool {
        let Some(i) = self.baseline.iter().position(|w| w.id == s.window.id) else {
            return false;
        };
        let inset = (size - crate::physics::body(size)) / 2.;
        let edge = if left {
            s.left + inset
        } else {
            s.right + size - inset
        };
        let bank = self.baseline[i];
        if (left && (s.window.left - edge).abs() <= EPS && edge > bank.left + EPS)
            || (!left && (s.window.right - edge).abs() <= EPS && edge < bank.right - EPS)
        {
            return true;
        }
        rows.iter().take_while(|w| w.id != s.window.id).any(|w| {
            let limit = if left { w.right } else { w.left };
            if (edge - limit).abs() > EPS || w.bottom <= s.y || w.top > s.window.top {
                return false;
            }
            match self.baseline.iter().position(|prior| prior.id == w.id) {
                None => true, // newly observed foreground rectangle
                Some(j) if j < i => {
                    let old = self.baseline[j];
                    old.bottom <= s.y
                        || old.top > s.window.top
                        || if left {
                            w.right > old.right + EPS
                        } else {
                            w.left < old.left - EPS
                        }
                }
                _ => false,
            }
        })
    }
}

#[derive(Default)]
pub(super) struct Sides {
    sides: [Side; 2],
    hidden: Option<(usize, u64)>,
    after: u64,
}

impl Sides {
    pub(super) fn clear(&mut self, now: u64) {
        if self.hidden.take().is_some() {
            self.after = now + 3_000;
        }
        self.sides = Default::default();
    }
}

impl Pet {
    pub(super) fn observe_sides(&mut self, s: Support, fixed: bool) {
        use Event::{LedgeBalance as Balance, LedgeHide as Hide, LedgeReveal as Reveal};
        let now = self.now;
        let hide = self.has_motion(Hide);
        let balance = self.has_motion(Balance);
        if !hide && !balance {
            return;
        }
        let drawing = self.ledge.drawing.map(|(cue, _)| cue.event);
        // A wide sample may qualify after 300 ms while a slow second
        // beat is still visible. Require a fresh wide sample at its end.
        let hiding = self.ledge.drawing.is_some_and(|(cue, _)| {
            if cue.event != Hide {
                return false;
            }
            let clip = &self.pack.clips[self.pack.key(Hide)];
            let first = u64::from(clip.beat(0).1);
            now < cue.start + first + u64::from(clip.beat(first).1)
        });
        if !fixed || !self.still_scene() || drawing.is_some_and(|event| event != Hide) {
            self.ledge.sides.clear(now);
            return;
        }
        let rows = self.windows.rows();
        let b = self.body();
        let size = self.size();
        let view = &mut self.ledge.sides;
        if now < view.after {
            return;
        }
        for (side, margin) in view
            .sides
            .iter_mut()
            .zip([self.x - s.left, s.right - self.x])
        {
            side.observe(now, margin, b, rows);
        }
        if let Some((index, until)) = view.hidden {
            if now > until {
                view.clear(now);
            } else if !hiding && view.sides[index].stable(now, Width::Wide) {
                view.clear(now);
                self.draw_scene(Reveal, index == 0);
            }
            return;
        }
        let both = view.sides.iter().all(|side| side.width == Width::Narrow);
        if both
            && !view
                .sides
                .iter()
                .all(|side| side.stable(now, Width::Narrow))
        {
            return;
        }
        let Some(index) = view.sides.iter().enumerate().position(|(i, side)| {
            side.armed && side.stable(now, Width::Narrow) && side.closed(s, rows, i == 0, size)
        }) else {
            return;
        };
        if both && balance {
            view.clear(now);
            view.after = now + 3_000;
            self.draw_scene(Balance, index == 0);
        } else if hide {
            view.hidden = Some((index, now + 5_000));
            self.draw_scene(Hide, index == 0);
        }
    }
}
