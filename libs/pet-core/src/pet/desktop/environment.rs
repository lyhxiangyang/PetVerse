//! Only consecutive reliable samples can describe a change. Losing a
//! window ID says nothing about the reason for its disappearance.
use super::*;

#[derive(Default)]
pub(super) struct Environment {
    front: Option<PvWindow>,
    moving: Option<u64>,
    switched: Option<u64>,
    pub(super) quiet_until: u64,
    space: bool,
    corner: bool,
    last_touch: Option<u64>,
    reaction: Option<(u64, u32)>,
    after: u64,
}

impl Environment {
    pub(super) fn invalidate(&mut self) {
        self.front = None;
        self.moving = None;
        self.corner = false;
    }
    fn change(&mut self, row: Option<PvWindow>, flags: u32, now: u64, corner: bool) -> Option<u32> {
        let prior = std::mem::replace(&mut self.front, row);
        let entered = !std::mem::replace(&mut self.corner, corner) && corner;
        if std::mem::take(&mut self.space) {
            return Some(SPACE);
        }
        match (prior, row) {
            (Some(w), next) if next.map(|r| r.id) != Some(w.id) => {
                self.moving = None;
                let frequent = self.switched.replace(now).is_some_and(|t| now - t < 2_000);
                if frequent {
                    self.quiet_until = now + 6_000;
                    return None;
                }
                Some(if flags & MINIMIZED != 0 {
                    SHRINK
                } else if flags & CLOSED != 0 {
                    CLOSE
                } else if next.is_none() {
                    GONE
                } else {
                    SWITCH
                })
            }
            (Some(w), Some(f)) => {
                let width = |r: PvWindow| r.right - r.left;
                let height = |r: PvWindow| r.bottom - r.top;
                if width(f) < width(w) - 8. || height(f) < height(w) - 8. {
                    self.moving = None;
                    return Some(SHRINK);
                }
                if (w.left - f.left).hypot(w.top - f.top) >= 4. {
                    if self.moving.replace(now).is_none() {
                        return Some(MOVE);
                    }
                } else if self.moving.is_some_and(|t| now - t >= 200) {
                    self.moving = None;
                    return Some(STOP);
                }
                entered.then_some(CORNER)
            }
            _ => entered.then_some(CORNER),
        }
    }
}

impl Pet {
    pub(in crate::pet) fn desktop_space(&mut self) {
        if self.desktop.enabled {
            self.desktop.env.space = true;
        }
    }

    // Observe successful body commits, never downs, cancelled doubles or
    // generated accessibility actions. The old touch animation runs first.
    pub(crate) fn desktop_touch(&mut self) {
        if self.desktop.enabled && self.desktop.record.options & ENV != 0 && self.autonomous() {
            let env = &mut self.desktop.env;
            let repeat = env
                .last_touch
                .replace(self.now)
                .is_some_and(|t| self.now - t <= 2_000);
            env.reaction = Some((self.now + 3_000, if repeat { REPEAT } else { STROKE }));
        }
    }

    pub(super) fn observe_environment(&mut self, rows: &[PvWindow], i: Input) -> Option<u32> {
        if self.desktop.record.options & ENV == 0 || i.flags & PRECISE != 0 {
            return None;
        }
        let corner = (self.x - self.area.left).min(self.end() - self.x) <= self.size() * 0.4;
        self.desktop
            .env
            .change(rows.first().copied(), i.flags, self.now, corner)
    }

    pub(super) fn react_environment(&mut self, signal: Option<u32>) {
        if self.desktop.record.options & ENV == 0 || self.desktop.exact {
            return;
        }
        let env = &mut self.desktop.env;
        let Some(id) = signal.or_else(|| {
            env.reaction
                .take()
                .filter(|(until, _)| self.now < *until)
                .map(|r| r.1)
        }) else {
            return;
        };
        let event = match id {
            MOVE | GONE | SPACE | SWITCH => Event::IdleLook,
            STOP | CLOSE | SHRINK => Event::IdleSurprise,
            CORNER => Event::IdleTidy,
            REPEAT => Event::IdleWave,
            STROKE => Event::IdleStretch,
            _ => return,
        };
        let braking = id == STOP
            && self
                .desktop
                .current
                .is_some_and(|b| b.phase == REACT && b.scene == MOVE);
        if !braking && (self.now < env.after || self.desktop.busy()) {
            return;
        }
        if self.has_motion(event) {
            self.desktop.env.after = self.now + 3_000;
            self.present_beat(id, REACT, 1, event, 900);
        }
    }
}
