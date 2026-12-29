//! A store transaction selects the only active snapshot. No animation,
//! window, clock deadline or pending input belongs to a pack.
use super::*;
use crate::store::{Snapshot, StoreError};

pub(super) fn error_code(error: StoreError) -> i32 {
    match error {
        StoreError::Invalid => INVALID,
        StoreError::NotFound => -11,
        StoreError::PackMismatch => -12,
        StoreError::Conflict => -13,
        StoreError::Stale => STALE,
        StoreError::Busy => -15,
        StoreError::Corrupt => -16,
        StoreError::Version => -17,
        StoreError::Storage => STORAGE,
    }
}

impl Session {
    #[cfg(test)]
    pub(super) fn open(path: &str) -> Option<Self> {
        Self::with_pack(path, pack::bundled()?, false).ok()
    }

    pub(super) fn with_pack(path: &str, pack: Arc<Pack>, preview: bool) -> Result<Self, i32> {
        if path.trim().is_empty() || (preview && path != ":memory:") {
            return Err(INVALID);
        }
        // Check before SQLite sees the path, including when it doesn't exist.
        if !preview && pack.stamp() != pack::bundled().ok_or(INTERNAL)?.stamp() {
            return Err(-12);
        }
        let (store, snapshot) = Store::open(path, pack.stamp(), preview).map_err(error_code)?;
        let mut s = Self {
            epoch: store.identity().epoch,
            preview,
            store,
            pet: None,
            area: None,
            pending_windows: Windows::new(pack.info),
            pack,
            tickets: [None; 2],
            host: life::Host::default(),
            proactive: proactive::Proactive::default(),
        };
        if let Some(snapshot) = snapshot {
            s.restore(snapshot, false);
        }
        Ok(s)
    }

    fn restore(&mut self, snapshot: Snapshot, entering: bool) {
        let mut pet = Pet::restore(
            snapshot.profile,
            snapshot.life,
            self.area,
            entering,
            self.pack.clone(),
        );
        pet.set_windows(std::mem::replace(
            &mut self.pending_windows,
            Windows::new(self.pack.info),
        ));
        self.proactive =
            proactive::Proactive::from_snapshot(snapshot.proactive, Some(&pet), self.preview);
        self.pet = Some(pet);
        self.epoch = self.store.identity().epoch;
        self.tickets = [None; 2];
    }

    pub(super) fn change(&mut self, pack: Arc<Pack>, change: Change<'_>) -> i32 {
        let first = matches!(change, Change::First(_));
        let entering = !matches!(change, Change::Select(_));
        if self.host.silent() || first != self.pet.is_none() {
            return REJECTED;
        }
        if !first && (self.preview || self.host.clock.is_none()) {
            return REJECTED;
        }
        if pack.stamp() != self.pack.stamp() {
            return -12;
        }
        if !first {
            if let Err(status) = self.flush_speech() {
                return status;
            }
            if self.proactive.dirty() {
                return STORAGE;
            }
        }
        let clock = self.host.clock;
        // The departing record includes any checkpoint that was blocked by
        // a write lock. Store::change saves it in the switch transaction.
        // A failure leaves this Host, including save_pending, in place.
        let departing = self.pet.as_mut().map(|p| {
            p.accrue();
            (p.profile.mood, p.profile.habit, p.record())
        });
        let snapshot = match self
            .store
            .change(self.epoch, pack.stamp(), change, clock, departing)
        {
            Err(error) => return error_code(error),
            Ok(None) => return 0, // already current: keep its timers and input
            Ok(Some(snapshot)) => snapshot,
        };
        // After COMMIT nothing below needs a second read or write. In
        // particular, the selected pet's absence was consumed in change().
        self.pack = pack;
        if !first {
            self.host = life::Host::active(clock);
            self.pending_windows = Windows::new(self.pack.info);
        }
        self.restore(snapshot, entering);
        self.speech_sync(false, false);
        0
    }
}
