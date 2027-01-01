//! Rectangles are ephemeral. Retain only the connected, unobstructed
//! interval of full sprite origins on the current horizontal line.
use super::*;
use crate::{
    physics::Bounds,
    windows::{PvWindow, Windows},
};

#[derive(Clone, Copy, Debug, Default, PartialEq)]
#[repr(C)]
pub(crate) struct Rect {
    pub left: f64,
    pub top: f64,
    pub right: f64,
    pub bottom: f64,
}
impl Rect {
    fn valid(self) -> bool {
        Bounds {
            left: self.left,
            top: self.top,
            right: self.right,
            bottom: self.bottom,
        }
        .valid()
    }

    fn contains(self, r: Rect) -> bool {
        self.left <= r.left && self.right >= r.right && self.top <= r.top && self.bottom >= r.bottom
    }
}

#[derive(Clone, Copy)]
pub(super) struct Lane {
    pub left: f64,
    pub right: f64,
    pub y: f64,
}
impl Lane {
    pub fn admits(self, x: f64, y: f64) -> bool {
        x >= self.left && x <= self.right && self.y == y
    }
}

impl Input {
    pub(super) fn validate(self, fixture: bool, rows: &[PvWindow]) -> Result<(), i32> {
        let f = self.flags;
        let precise = f & PRECISE != 0;
        if self.token != 0
            || self.arg != 0
            || self.gate > 3
            || f & !2047 != 0
            || !Windows::reliable(rows)
            || f & (MINIMIZED | CLOSED) == (MINIMIZED | CLOSED)
            || (self.front != 0 && rows.first().map(|r| r.id) != Some(self.front))
            || (!precise
                && (f & (TYPING | PAUSE | BEAT | IME) != 0
                    || self.editor != Rect::default()
                    || self.caret != Rect::default()))
            || (precise
                && (!self.editor.valid()
                    || !self.caret.valid()
                    || !self.editor.contains(self.caret)
                    || !matches!(f & (TYPING | PAUSE), TYPING | PAUSE)
                    || (f & BEAT != 0 && f & TYPING == 0)))
            || (if f & IME != 0 {
                !self.candidate.valid()
            } else {
                self.candidate != Rect::default()
            })
        {
            return Err(INVALID);
        }
        if !fixture && f & !(FRESH | READY | RISK | SECURE) != 0 {
            return Err(REJECTED);
        }
        Ok(())
    }

    pub(super) fn lane(self, p: &Pet, rows: &[PvWindow]) -> Option<Lane> {
        let (x, y, size) = (p.x, p.y, p.size());
        let area = p.area;
        if !area.valid() || area.right - area.left < size || y < area.top || y + size > area.bottom
        {
            return None;
        }
        if self.flags & PRECISE != 0
            && !(Rect {
                left: area.left,
                top: area.top,
                right: area.right,
                bottom: area.bottom,
            })
            .contains(self.caret)
        {
            return None;
        }
        let mut lane = Lane {
            left: area.left,
            right: area.end(size),
            y,
        };
        let protected = [self.editor, self.caret, self.candidate];
        for r in rows
            .iter()
            .map(|w| Rect {
                left: w.left,
                top: w.top,
                right: w.right,
                bottom: w.bottom,
            })
            .chain(protected.into_iter().filter(|r| r.valid()))
        {
            // A guard band also covers sub-point raster rounding at mixed DPI.
            let gap = 8.;
            if r.top >= y + size + gap || r.bottom + gap <= y {
                continue;
            }
            if r.right + gap <= x {
                lane.left = lane.left.max(r.right + gap);
            } else if r.left >= x + size + gap {
                lane.right = lane.right.min(r.left - size - gap);
            } else {
                return None;
            }
        }
        lane.admits(x, y).then_some(lane)
    }
}
