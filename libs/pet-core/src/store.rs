//! Local, single-active-instance storage. A session owns its connection and
//! keeps the binding it opened, never following an external pointer change.
mod desktop;
mod identity;
mod life;
mod proactive;
mod record;
mod registry;
mod schema;
#[cfg(test)]
mod tests;

use rusqlite::{
    Connection, Error, ErrorCode, OptionalExtension, Result, TransactionBehavior::Immediate, params,
};

pub(crate) use desktop::DesktopRecord;
pub(crate) use identity::{Identity, Instance, InstanceId, PackId, PackStamp};
pub(crate) use life::LifeRecord;
pub(crate) use proactive::ProactiveRecord;
pub(crate) use record::Snapshot;
use record::Stored;

#[derive(Clone, Debug, PartialEq)]
pub(crate) struct Profile {
    pub name: String,
    pub seed: u64,
    pub mood: u32,
    pub habit: u32,
    pub prefs: Preferences,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub(crate) struct Preferences {
    pub paused: bool,
    pub reduced: bool,
    pub size: u32,
}

pub(crate) fn nickname<'a>(input: &'a str, default: Option<&'a str>) -> Option<&'a str> {
    let name = input.trim();
    if name.is_empty() {
        return default;
    }
    if name.chars().count() > 24 || name.chars().any(char::is_control) {
        return None;
    }
    Some(name)
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) enum StoreError {
    Invalid,
    NotFound,
    PackMismatch,
    Conflict,
    Stale,
    Busy,
    Corrupt,
    Version,
    Storage,
}

impl From<Error> for StoreError {
    fn from(e: Error) -> Self {
        match e.sqlite_error_code() {
            Some(ErrorCode::DatabaseBusy | ErrorCode::DatabaseLocked) => Self::Busy,
            Some(
                ErrorCode::CannotOpen
                | ErrorCode::ReadOnly
                | ErrorCode::DiskFull
                | ErrorCode::SystemIoFailure
                | ErrorCode::PermissionDenied,
            ) => Self::Storage,
            _ => Self::Corrupt,
        }
    }
}

fn ensure(valid: bool) -> Result<()> {
    valid.then_some(()).ok_or(Error::InvalidQuery)
}

pub(crate) enum Change<'a> {
    First(&'a str),
    New(&'a str),
    Select(InstanceId),
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub(crate) enum Mode {
    Local,
    Preview,
    Single,
    #[cfg(test)]
    Fixture,
}

impl Mode {
    fn authorize(self, stamp: &PackStamp) -> Result<(), StoreError> {
        let allowed = match self {
            Self::Local => crate::pack::bundled().is_some_and(|p| p.stamp() == stamp),
            Self::Single => crate::pack::is_bundled(stamp),
            Self::Preview => true,
            #[cfg(test)]
            Self::Fixture => true,
        };
        if !allowed {
            return Err(StoreError::PackMismatch);
        }
        Ok(())
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
struct Active {
    id: Option<InstanceId>,
    epoch: i64,
}

impl Active {
    fn read(db: &Connection) -> Result<Self> {
        db.query_one(
            "SELECT singleton,active_instance_id,epoch,EXISTS(SELECT 1 FROM pet) FROM app_state",
            [],
            |r| {
                let id = r
                    .get::<_, Option<String>>(1)?
                    .map(|s| InstanceId::parse(&s).ok_or(Error::InvalidQuery))
                    .transpose()?;
                let epoch: i64 = r.get(2)?;
                ensure(
                    r.get::<_, i64>(0)? == 1
                        && epoch >= 0
                        && (epoch > 0) == id.is_some()
                        && id.is_some() == r.get::<_, bool>(3)?,
                )?;
                Ok(Self { id, epoch })
            },
        )
    }

    fn replace(self, db: &Connection, id: InstanceId) -> Result<Self, StoreError> {
        let epoch = self.epoch.checked_add(1).ok_or(StoreError::Conflict)?;
        let count = db.execute(
            "UPDATE app_state SET active_instance_id=?1,epoch=?2
             WHERE singleton=1 AND epoch=?3 AND active_instance_id IS ?4",
            params![
                id.as_str(),
                epoch,
                self.epoch,
                self.id.as_ref().map(InstanceId::as_str)
            ],
        )?;
        if count != 1 {
            return Err(StoreError::Stale);
        }
        Ok(Self {
            id: Some(id),
            epoch,
        })
    }
}

pub(crate) struct Store {
    db: Connection,
    mode: Mode,
    stamp: PackStamp,
    active: Active,
    expected: Option<Stored>,
}

impl Store {
    // A probe and a real open must agree even about an apparently empty
    // profile. Only the real open may publish a new database.
    fn read_profile(
        db: &Connection,
        mode: Mode,
    ) -> Result<(Active, Option<Stored>, bool), StoreError> {
        let speech = schema::inspect(db, mode)?;
        schema::check_links(db)?;
        let active = Active::read(db)?;
        let pet = active.id.map(|id| Stored::read(db, id)).transpose()?;
        if mode == Mode::Single {
            if let Some(row) = &pet {
                let stamp = row.pack.stamp;
                let trusted =
                    crate::pack::bundled_stamp(stamp.pack_id).ok_or(StoreError::PackMismatch)?;
                if trusted != stamp {
                    return Err(StoreError::Conflict);
                }
            } else if !speech {
                // A new adoption must be able to initialize consent.
                return Err(StoreError::Corrupt);
            }
        }
        Ok((active, pet, speech))
    }

    pub fn local_identity(path: &str) -> Result<Option<Identity>, StoreError> {
        let Some(mut db) = schema::probe(path)? else {
            return Ok(None);
        };
        let tx = db.transaction()?;
        let (active, pet, _) = Self::read_profile(&tx, Mode::Single)?;
        tx.commit()?;
        Ok(pet.map(|p| Identity {
            pack_id: p.pack.stamp.pack_id,
            instance_id: active.id,
            epoch: active.epoch as u64,
        }))
    }

    #[cfg(test)]
    pub fn open_fixture(
        path: &str,
        stamp: &PackStamp,
    ) -> Result<(Self, Option<Snapshot>), StoreError> {
        Self::open(path, stamp, Mode::Fixture)
    }

    pub fn open(
        path: &str,
        stamp: &PackStamp,
        mode: Mode,
    ) -> Result<(Self, Option<Snapshot>), StoreError> {
        // Reject unauthorized definitions before any file operation.
        mode.authorize(stamp)?;
        let mut db = schema::open(path, mode)?;
        let tx = db.transaction_with_behavior(Immediate)?;
        let (mut active, mut expected, speech) = Self::read_profile(&tx, mode)?;
        if let Some(pet) = &mut expected {
            if pet.pack.stamp.pack_id != stamp.pack_id {
                return Err(StoreError::PackMismatch);
            }
            if pet.pack.stamp != *stamp {
                if mode == Mode::Single {
                    return Err(StoreError::Conflict);
                }
                registry::register(&tx, stamp)?;
                active = active.replace(&tx, pet.id)?;
                *pet = Stored::read(&tx, pet.id)?;
            }
        }
        let snapshot = expected
            .as_ref()
            .map(|p| p.snapshot(&tx, speech))
            .transpose()?;
        tx.commit()?;
        Ok((
            Self {
                db,
                mode,
                stamp: *stamp,
                active,
                expected,
            },
            snapshot,
        ))
    }

    pub fn identity(&self) -> Identity {
        Identity {
            pack_id: self.stamp.pack_id,
            instance_id: self.active.id,
            epoch: self.active.epoch as u64,
        }
    }

    pub fn is_single(&self) -> bool {
        self.mode == Mode::Single
    }

    pub fn is_preview(&self) -> bool {
        self.mode == Mode::Preview
    }

    pub fn allows_change(&self, first: bool, has_clock: bool) -> bool {
        match self.mode {
            Mode::Single => first && has_clock,
            Mode::Preview => first,
            _ => first || has_clock,
        }
    }

    fn bound(
        db: &Connection,
        mode: Mode,
        active: Active,
        expected: Option<&Stored>,
    ) -> Result<(Option<Stored>, bool), StoreError> {
        let speech = schema::inspect(db, mode)?;
        if Active::read(db)? != active {
            return Err(StoreError::Stale);
        }
        let current = if let Some(old) = expected {
            let current = Stored::read(db, old.id)?;
            if !current.same_instance(old) {
                return Err(StoreError::Stale);
            }
            Some(current)
        } else {
            None
        };
        Ok((current, speech))
    }

    pub fn roster(&self) -> Result<Vec<Instance>, StoreError> {
        let tx = self.db.unchecked_transaction()?;
        Self::bound(&tx, self.mode, self.active, self.expected.as_ref())?;
        schema::check_links(&tx)?;
        let rows = tx
            .prepare(
                "SELECT pack_id,instance_id,adopted_at,nickname FROM pet
                 ORDER BY adopted_at,instance_id",
            )?
            .query_map([], |r| {
                let id = InstanceId::parse(&r.get::<_, String>(1)?).ok_or(Error::InvalidQuery)?;
                let name: String = r.get(3)?;
                let adopted_at: i64 = r.get(2)?;
                ensure(
                    nickname(&name, None) == Some(name.as_str())
                        && (1..=253_402_300_799).contains(&adopted_at),
                )?;
                Ok(Instance {
                    pack_id: PackId::parse(&r.get::<_, String>(0)?).ok_or(Error::InvalidQuery)?,
                    instance_id: id,
                    adopted_at,
                    name,
                    active: self.active.id == Some(id),
                })
            })?
            .collect::<Result<Vec<_>>>()?;
        tx.commit()?;
        Ok(rows)
    }

    pub fn change(
        &mut self,
        epoch: u64,
        stamp: &PackStamp,
        change: Change<'_>,
        clock: Option<(i64, i32)>,
        departing: Option<(u32, u32, LifeRecord)>,
    ) -> Result<Option<Snapshot>, StoreError> {
        if epoch != self.active.epoch as u64 {
            return Err(StoreError::Stale);
        }
        self.mode.authorize(stamp)?;
        let first = matches!(change, Change::First(_));
        if !self.allows_change(first, clock.is_some())
            || clock.is_some_and(|(ms, offset)| !crate::life::valid_clock(ms, offset))
            || departing.is_some() != self.expected.is_some()
            || first != self.expected.is_none()
        {
            return Err(StoreError::Invalid);
        }
        if self.stamp.pack_id == stamp.pack_id && self.stamp != *stamp {
            return Err(StoreError::Conflict);
        }
        if self.expected.is_none() && self.stamp != *stamp {
            return Err(StoreError::PackMismatch);
        }
        let tx = self.db.transaction_with_behavior(Immediate)?;
        let (current, speech) = Self::bound(&tx, self.mode, self.active, self.expected.as_ref())?;
        schema::check_links(&tx)?;
        if let Change::Select(id) = change {
            if self.active.id == Some(id) {
                if self.stamp != *stamp {
                    return Err(StoreError::PackMismatch);
                }
                tx.commit()?;
                return Ok(None);
            }
        }
        if let (Some(mut old), Some((mood, habit, mut life)), Some(clock)) =
            (current, departing, clock)
        {
            if life.away || !old.same_life(self.expected.as_ref().ok_or(StoreError::Stale)?) {
                return Err(StoreError::Stale);
            }
            crate::life::sync_record(&mut life, clock, true, old.profile.seed, mood);
            old.update_life(&tx, mood, habit, life)?;
        }
        let target = match change {
            Change::First(name) | Change::New(name) => {
                if !speech {
                    return Err(StoreError::Corrupt);
                }
                Stored::adopt(&tx, stamp, name, clock)?
            }
            Change::Select(id) => {
                let mut pet = Stored::read(&tx, id)
                    .optional()?
                    .ok_or(StoreError::NotFound)?;
                if pet.pack.stamp.pack_id != stamp.pack_id {
                    return Err(StoreError::PackMismatch);
                }
                if pet.pack.stamp != *stamp {
                    registry::register(&tx, stamp)?;
                    pet = Stored::read(&tx, id)?;
                }
                // Settle the selected companion's absence *in this transaction*.
                // No missed invitation or reunion is queued by an explicit switch.
                ensure(pet.life.away)?;
                let mut life = pet.life;
                crate::life::sync_record(
                    &mut life,
                    clock.ok_or(StoreError::Invalid)?,
                    false,
                    pet.profile.seed,
                    pet.profile.mood,
                );
                pet.update_life(&tx, pet.profile.mood, pet.profile.habit, life)?;
                pet
            }
        };
        let active = self.active.replace(&tx, target.id)?;
        let snapshot = target.snapshot(&tx, speech)?;
        tx.commit()?;
        self.expected = Some(target);
        self.active = active;
        self.stamp = *stamp;
        Ok(Some(snapshot))
    }

    // The existing life and proactive interfaces distinguish transient SQL
    // lock failures. Identity or format conflicts are never retryable as busy.
    fn current(
        db: &Connection,
        mode: Mode,
        active: Active,
        expected: Option<&Stored>,
    ) -> Result<(Stored, bool)> {
        match Self::bound(db, mode, active, expected) {
            Ok((Some(row), speech)) => Ok((row, speech)),
            Err(StoreError::Busy) => Err(Error::SqliteFailure(
                rusqlite::ffi::Error::new(rusqlite::ffi::SQLITE_BUSY),
                None,
            )),
            _ => Err(Error::InvalidQuery),
        }
    }

    pub fn try_rename(&mut self, name: &str) -> Result<(), StoreError> {
        if nickname(name, None) != Some(name) {
            return Err(StoreError::Invalid);
        }
        self.edit_profile(Some(name), None)
    }

    pub fn try_set_preferences(&mut self, prefs: Preferences) -> Result<(), StoreError> {
        if !matches!(prefs.size, 96 | 104) {
            return Err(StoreError::Invalid);
        }
        self.edit_profile(None, Some(prefs))
    }

    fn edit_profile(
        &mut self,
        name: Option<&str>,
        prefs: Option<Preferences>,
    ) -> Result<(), StoreError> {
        let tx = self.db.transaction_with_behavior(Immediate)?;
        let old = self.expected.as_mut().ok_or(StoreError::Invalid)?;
        let (current, _) = Self::bound(&tx, self.mode, self.active, Some(old))?;
        let current = current.ok_or(StoreError::Stale)?;
        if current.profile_rev != old.profile_rev
            || current.profile.name != old.profile.name
            || current.profile.prefs != old.profile.prefs
        {
            return Err(StoreError::Stale);
        }
        let name = name.unwrap_or(&old.profile.name).to_owned();
        let prefs = prefs.unwrap_or(old.profile.prefs);
        let rev = old.profile_rev.checked_add(1).ok_or(StoreError::Conflict)?;
        if tx.execute(
            "UPDATE pet SET nickname=?1,paused=?2,reduced=?3,size=?4,profile_rev=?5
                 WHERE instance_id=?6 AND profile_rev=?7",
            params![
                name,
                prefs.paused,
                prefs.reduced,
                prefs.size,
                rev,
                old.id.as_str(),
                old.profile_rev
            ],
        )? != 1
        {
            return Err(StoreError::Stale);
        }
        tx.commit()?;
        old.profile.name = name;
        old.profile.prefs = prefs;
        old.profile_rev = rev;
        Ok(())
    }

    pub fn save_life(&mut self, mood: u32, habit: u32, life: &LifeRecord) -> Result<()> {
        let tx = self.db.transaction_with_behavior(Immediate)?;
        let old = self.expected.as_mut().ok_or(Error::InvalidQuery)?;
        let (mut current, _) = Self::current(&tx, self.mode, self.active, Some(old))?;
        ensure(current.same_life(old))?;
        current.update_life(&tx, mood, habit, *life)?;
        tx.commit()?;
        old.profile.mood = mood;
        old.profile.habit = habit;
        old.life = *life;
        old.life_rev = current.life_rev;
        Ok(())
    }

    fn speech(
        db: &Connection,
        mode: Mode,
        active: Active,
        expected: Option<&Stored>,
    ) -> Result<(InstanceId, ProactiveRecord)> {
        let (pet, valid) = Self::current(db, mode, active, expected)?;
        ensure(valid)?;
        Ok((pet.id, ProactiveRecord::read(db, pet.id)?))
    }

    #[cfg(test)]
    pub fn load_proactive(&self) -> Result<ProactiveRecord> {
        let tx = self.db.unchecked_transaction()?;
        let (_, record) = Self::speech(&tx, self.mode, self.active, self.expected.as_ref())?;
        tx.commit()?;
        Ok(record)
    }

    // VERIFY takes no reservation across a host callback. SHOWN checks the
    // binding and the same per-instance revision again in its own transaction.
    pub fn check_proactive(&mut self, expected_revision: i64) -> Result<()> {
        ensure(!self.is_preview())?;
        let tx = self.db.transaction_with_behavior(Immediate)?;
        let (_, record) = Self::speech(&tx, self.mode, self.active, self.expected.as_ref())?;
        ensure(record.revision == expected_revision && record.revision < i64::MAX)?;
        tx.commit()
    }

    pub fn save_proactive(&mut self, next: &ProactiveRecord) -> Result<i64> {
        ensure(!self.is_preview())?;
        let tx = self.db.transaction_with_behavior(Immediate)?;
        let (id, record) = Self::speech(&tx, self.mode, self.active, self.expected.as_ref())?;
        let revision = next.write(&tx, id, &record)?;
        tx.commit()?;
        Ok(revision)
    }

    #[cfg(test)]
    pub fn load_with_life(&self) -> Result<Option<(Profile, LifeRecord)>> {
        let tx = self.db.unchecked_transaction()?;
        let (row, _) = Self::bound(&tx, self.mode, self.active, self.expected.as_ref())
            .map_err(|_| Error::InvalidQuery)?;
        tx.commit()?;
        Ok(row.map(|p| (p.profile, p.life)))
    }
}
