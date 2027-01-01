//! Desktop v1 leases the current safe position. Cancellation and expiry
//! precede drawing. A user hold always takes precedence over this layer.
mod api;
mod geometry;
use super::{Mode, Pet, PvWindow};
use crate::{
    api::{INVALID, REJECTED, STORAGE},
    store::DesktopRecord,
};
pub(crate) use api::*;
use geometry::Lane;
pub(crate) use geometry::Rect;

#[derive(Default)]
pub(super) struct Desktop {
    enabled: bool,
    record: DesktopRecord,
    dirty: bool,
    until: u64,
    lane: Option<Lane>,
    exact: bool,
    pub(super) hidden: bool,
}

impl Desktop {
    fn safe(&self, p: &Pet) -> bool {
        self.until > p.now && !self.hidden && self.lane.is_some_and(|l| l.admits(p.x, p.y))
    }
    pub(super) fn busy(&self) -> bool {
        self.hidden
    }
    pub(super) fn deadline(&self) -> u64 {
        if self.until == 0 {
            u64::MAX
        } else {
            self.until
        }
    }
}

impl Pet {
    pub(crate) fn restore_desktop(&mut self, record: DesktopRecord) {
        self.desktop.record = record;
    }

    pub(super) fn take_desktop_control(&mut self) {
        self.reset_desktop();
        self.desktop.hidden = false;
    }

    pub(super) fn reset_desktop(&mut self) {
        self.desktop.until = 0;
        self.desktop.lane = None;
        self.desktop.exact = false;
    }

    pub(super) fn advance_desktop(&mut self) {
        if self.desktop.deadline() <= self.now {
            self.reset_desktop();
        }
    }

    fn observe_desktop(&mut self, i: Input, rows: &[PvWindow], muted: bool) {
        let precise = i.flags & PRECISE != 0;
        let risk = i.flags & (RISK | SECURE | IME) != 0;
        let gate = i.gate == 2 || (i.gate == 3 && !precise);
        if self.silent
            || i.age_ms > 100
            || !gate
            || i.flags & (FRESH | READY) != (FRESH | READY)
            || !self.autonomous()
            || muted
            || self.now < self.routine.quiet_until
            || !matches!(self.mode, Mode::Still(_))
            || self.support.is_some()
        {
            self.reset_desktop();
            return;
        }
        let lane = i.lane(self, rows);
        if risk || lane.is_none() {
            self.reset_desktop();
            if risk
                && !self.roam.pressed
                && !self.speaking
                && !self.companion.active()
                && !self.chain.active()
                && self.panel.is_none()
                && self.desktop.record.options != 0
            {
                self.desktop.hidden = true;
            }
            return;
        }
        self.desktop.hidden = false;
        self.desktop.lane = lane;
        self.desktop.until = self.now + 500 - u64::from(i.age_ms);
        self.desktop.exact = precise;
    }
}
