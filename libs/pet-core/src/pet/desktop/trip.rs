//! Collection is settled independently of display. A committed pending
//! gift survives cancellation or process death, and the same transaction
//! clears the pending pair and increments exactly one collection counter.
use super::*;
use crate::{
    Session,
    store::{Store, StoreError},
};
use Event::*;

const JOURNEY: u64 = 12_000;
const COOLDOWN: u64 = 60_000;

#[derive(Default)]
pub(super) struct Trip {
    clock: Option<(i64, u64)>,
    due: Option<u64>,
    retry: u64,
    next: u64,
    pub(super) last: u32,
}

impl Trip {
    fn unix(&self, now: u64) -> Option<i64> {
        let (ms, at) = self.clock?;
        ms.checked_add(i64::try_from(now - at).ok()?)
    }
}

impl Pet {
    pub(crate) fn desktop_clock(&mut self, ms: i64) {
        let trip = &mut self.desktop.trip;
        trip.clock = Some((ms, self.now));
        let row = &self.desktop.record;
        if row.gift != 0 {
            // A clock rollback cannot strand an item. A forward jump can
            // complete only the already recorded outing, never another one.
            let left = (row.due_ms - ms).clamp(0, JOURNEY as i64) as u64;
            trip.due = Some(trip.due.unwrap_or(u64::MAX).min(self.now + left));
        }
    }

    pub(super) fn trip_state(&self, s: &mut State) {
        let d = &self.desktop;
        [s.stars, s.leaves, s.letters] = d.record.items;
        if d.record.gift != 0 {
            s.flags |= PENDING;
            if d.trip.retry != 0 {
                s.flags |= DIRTY;
            }
            if let Some(due) = d
                .trip
                .due
                .filter(|_| !self.silent && d.trip.retry != u64::MAX)
            {
                let left = due.max(d.trip.retry).saturating_sub(self.now).max(1) as u32;
                if s.next_ms == 0 || left < s.next_ms {
                    s.next_ms = left;
                }
            }
        } else if s.scene == TRIP
            || d.context
                .is_some_and(|(scene, until)| scene == TRIP && self.now < until)
        {
            s.gift = d.trip.last;
        }
    }

    fn supports_trip(&self) -> bool {
        [IdleHop, IdleLook, IdleWave, IdleTidy]
            .into_iter()
            .all(|e| self.has_motion(e))
    }

    pub(super) fn explore(&mut self, store: &mut Store, automatic: bool) -> Result<(), i32> {
        let d = &self.desktop;
        let limit = 20 * 60_000 + u64::from(100 - self.routine.traits.curiosity) * 6000;
        if (automatic
            && (self.now < d.after
                || self.now < d.trip.next + limit
                || d.busy()
                || self.routine.life.energy < 55))
            || d.record.options & TRIPS == 0
            || d.exact
            || d.dirty
            || !d.safe(self)
            || d.record.gift != 0
            || self.now < d.trip.next
            || d.dialogue.is_some()
            || self.now < d.env.quiet_until
            || !self.available_for_desktop()
            || !self.supports_trip()
        {
            return Err(REJECTED);
        }
        let mut row = d.record;
        let stamp = d.trip.unix(self.now).ok_or(REJECTED)?;
        row.due_ms = stamp
            .checked_add(JOURNEY as i64)
            .filter(|ms| *ms <= 253_402_300_799_999)
            .ok_or(REJECTED)?;
        let n = row.items.map(u64::from).into_iter().sum::<u64>();
        let first = (n
            + u64::from(self.routine.traits.curiosity)
            + u64::from(self.routine.traits.activity))
            % 3;
        let k = (0..3)
            .map(|k| ((first + k) % 3) as usize)
            .find(|&k| row.items[k] < u32::MAX)
            .ok_or(REJECTED)?;
        row.gift = k as u32 + 1;
        self.desktop.record = store.save_desktop(row).map_err(|_| STORAGE)?;
        self.desktop.trip.due = Some(self.now + JOURNEY);
        self.desktop.trip.last = 0;
        self.finish_desktop();
        self.desktop.context = None;
        self.present_beat(TRIP, AWAY, 1, IdleHop, 1000);
        Ok(())
    }

    pub(super) fn trip_beat(&mut self, b: Beat) {
        match b.phase {
            AWAY if b.stage == 1 => self.present_beat(TRIP, AWAY, 2, IdleLook, JOURNEY - 1_000),
            RETURN => self.present_beat(TRIP, GIFT, 4, IdleWave, 3500),
            GIFT => self.present_beat(TRIP, KEEP, 5, IdleTidy, 1300),
            _ => self.finish_desktop(),
        }
    }

    fn settle_trip(&mut self, store: &mut Store) {
        let d = &self.desktop;
        if !d.enabled
            || d.record.gift == 0
            || d.trip.due.is_none_or(|t| self.now < t)
            || self.now < d.trip.retry
        {
            return;
        }
        let mut row = d.record;
        let gift = row.gift;
        let Some(total) = row.items[(gift - 1) as usize].checked_add(1) else {
            return;
        };
        row.items[(gift - 1) as usize] = total;
        row.gift = 0;
        row.due_ms = 0;
        match store.save_desktop(row) {
            Err(err) => {
                self.desktop.trip.retry = match err {
                    StoreError::Busy | StoreError::Storage => self.now + 2000,
                    _ => u64::MAX,
                };
                return;
            }
            Ok(saved) => self.desktop.record = saved,
        }
        self.desktop.dirty = false;
        self.desktop.trip.due = None;
        self.desktop.trip.retry = 0;
        self.desktop.trip.next = self.now + COOLDOWN;
        self.desktop.trip.last = gift;
        if self.desktop.current.is_some_and(|b| b.phase == AWAY) {
            self.finish_desktop();
        }
        if self.desktop.safe(self)
            && !self.desktop.exact
            && self.desktop.record.options & TRIPS != 0
            && self.available_for_desktop()
            && !self.desktop.busy()
            && self.supports_trip()
        {
            self.present_beat(TRIP, RETURN, 3, IdleHop, 1200);
        }
    }
}

impl Session {
    pub(crate) fn settle_trip(&mut self) {
        if let Some(p) = &mut self.pet {
            p.settle_trip(&mut self.store);
        }
    }
}
