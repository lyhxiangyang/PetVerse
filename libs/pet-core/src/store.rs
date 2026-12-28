mod life;
mod proactive;
#[cfg(test)]
mod tests;

use std::cell::RefCell;
use std::time::Duration;

use rusqlite::{
    Connection, Error, OpenFlags, OptionalExtension, Result, TransactionBehavior, params,
};
use uuid::Uuid;

pub(crate) use life::LifeRecord;
pub(crate) use proactive::ProactiveRecord;

const SCHEMA: i64 = 2;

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

#[derive(Clone)]
struct Stored {
    id: String,
    profile: Profile,
    life: LifeRecord,
}

pub(crate) struct Store {
    db: Connection,
    // Baseline for a conditional save, refreshed only after a successful
    // load or commit. A second handle may have consumed the same absence.
    expected: RefCell<Option<Stored>>,
}

impl Store {
    pub fn open(path: &str) -> Result<Self> {
        // A path is literal (in particular, do not interpret SQLite URI options).
        let mut db = Connection::open_with_flags(
            path,
            OpenFlags::SQLITE_OPEN_READ_WRITE
                | OpenFlags::SQLITE_OPEN_CREATE
                | OpenFlags::SQLITE_OPEN_NO_MUTEX,
        )?;
        // Calls run on the host event thread. Never sleep or retry a busy
        // write here; the next explicit event can retry after the lock clears.
        db.busy_timeout(Duration::ZERO)?;
        let tx = db.transaction_with_behavior(TransactionBehavior::Immediate)?;
        let version: i64 = tx.pragma_query_value(None, "user_version", |r| r.get(0))?;
        if !(0..=SCHEMA).contains(&version) {
            return Err(Error::InvalidQuery);
        }
        if version == 0 {
            let occupied: bool = tx.query_row(
                "SELECT EXISTS(SELECT 1 FROM sqlite_schema WHERE name NOT GLOB 'sqlite_*')",
                [],
                |r| r.get(0),
            )?;
            if occupied {
                return Err(Error::InvalidQuery);
            }
            tx.execute_batch(
                "CREATE TABLE pet (
                    slot INTEGER PRIMARY KEY CHECK (slot = 1),
                    pet_id TEXT NOT NULL UNIQUE,
                    adopted_at INTEGER NOT NULL DEFAULT (unixepoch()),
                    seed INTEGER NOT NULL DEFAULT (random()),
                    nickname TEXT NOT NULL CHECK (length(nickname) BETWEEN 1 AND 24),
                    mood INTEGER NOT NULL DEFAULT 65 CHECK (mood BETWEEN 0 AND 100)
                ) STRICT;",
            )?;
        }
        if version < 2 {
            tx.execute_batch(
                "ALTER TABLE pet ADD COLUMN habit INTEGER NOT NULL DEFAULT 0 CHECK (habit BETWEEN 0 AND 20);
                 ALTER TABLE pet ADD COLUMN paused INTEGER NOT NULL DEFAULT 0 CHECK (paused IN (0,1));
                 ALTER TABLE pet ADD COLUMN reduced INTEGER NOT NULL DEFAULT 0 CHECK (reduced IN (0,1));
                 ALTER TABLE pet ADD COLUMN size INTEGER NOT NULL DEFAULT 96 CHECK (size IN (96,104));",
            )?;
            tx.pragma_update(None, "user_version", SCHEMA)?;
        }
        // Even a v2 file can be a first migration or a damaged rollback.
        tx.execute_batch(life::CREATE)?;
        let valid_schema: bool = tx.query_row(
            "SELECT EXISTS(SELECT 1 FROM pragma_table_list('pet')
                WHERE schema='main' AND type='table')
             AND EXISTS(SELECT 1 FROM pragma_table_list('pet_life')
                WHERE schema='main' AND type='table' AND strict=1 AND ncol=14)
             AND NOT EXISTS(SELECT 1 FROM pragma_table_info('pet_life')
                WHERE pk != (name='pet_id') OR [notnull] != (name!='offset_min')
                   OR type != CASE name WHEN 'pet_id' THEN 'TEXT' ELSE 'INTEGER' END)",
            [],
            |r| r.get(0),
        )?;
        if !valid_schema {
            return Err(Error::InvalidQuery);
        }
        let stored = Self::read(&tx, true)?;
        tx.commit()?;
        Ok(Self {
            db,
            expected: RefCell::new(stored),
        })
    }

    fn read_pet(db: &Connection) -> Result<Option<Stored>> {
        db.query_one(
            "SELECT nickname,seed,mood,habit,paused,reduced,size,pet_id,adopted_at,slot FROM pet LIMIT 2",
            [],
            |r| {
                let name: String = r.get(0)?;
                let id: String = r.get(7)?;
                let adopted_at: i64 = r.get(8)?;
                let mood: u32 = r.get(2)?;
                let habit: u32 = r.get(3)?;
                let paused: u32 = r.get(4)?;
                let reduced: u32 = r.get(5)?;
                let size: u32 = r.get(6)?;
                // Older or externally damaged files may lack CHECK constraints.
                if r.get::<_, i64>(9)? != 1
                    || nickname(&name, None) != Some(&name)
                    || Uuid::parse_str(&id).is_err()
                    || adopted_at <= 0
                    || mood > 100
                    || habit > 20
                    || paused > 1
                    || reduced > 1
                    || !matches!(size, 96 | 104)
                {
                    return Err(Error::InvalidQuery);
                }
                let profile = Profile {
                    name,
                    seed: r.get::<_, i64>(1)? as u64,
                    mood,
                    habit,
                    prefs: Preferences { paused: paused == 1, reduced: reduced == 1, size },
                };
                Ok(Stored {
                    id,
                    life: LifeRecord::new(profile.seed, adopted_at),
                    profile,
                })
            },
        ).optional()
    }

    fn read(db: &Connection, migrate: bool) -> Result<Option<Stored>> {
        if !migrate
            && db.pragma_query_value(None, "user_version", |r| r.get::<_, i64>(0))? != SCHEMA
        {
            return Err(Error::InvalidQuery);
        }
        let mut stored = Self::read_pet(db)?;
        let life = LifeRecord::read(db, stored.as_ref())?;
        if let Some(pet) = &mut stored {
            match life {
                Some(record) => pet.life = record,
                None if migrate => pet.life.write(db, &pet.id, pet.profile.habit)?,
                None => return Err(Error::InvalidQuery),
            }
        }
        Ok(stored)
    }

    pub fn load_with_life(&self) -> Result<Option<(Profile, LifeRecord)>> {
        let tx = self.db.unchecked_transaction()?;
        let stored = Self::read(&tx, false)?;
        tx.commit()?;
        self.expected.replace(stored.clone());
        Ok(stored.map(|pet| (pet.profile, pet.life)))
    }

    pub fn load_proactive(&self) -> Result<ProactiveRecord> {
        let tx = self.db.unchecked_transaction()?;
        let expected = self.expected.borrow();
        let pet = expected.as_ref().ok_or(Error::InvalidQuery)?;
        let record = ProactiveRecord::read(&tx, pet, false)?;
        tx.commit()?;
        Ok(record)
    }

    // VERIFY takes no reservation across a host callback. SHOWN must still
    // compare the same revision in its own write transaction.
    pub fn check_proactive(&mut self, expected_revision: i64) -> Result<()> {
        let pet = self
            .expected
            .get_mut()
            .as_ref()
            .ok_or(Error::InvalidQuery)?;
        let tx = self
            .db
            .transaction_with_behavior(TransactionBehavior::Immediate)?;
        let revision = ProactiveRecord::read(&tx, pet, false)?.revision;
        // A saturated revision cannot be committed by SHOWN.
        if revision != expected_revision || revision == i64::MAX {
            return Err(Error::InvalidQuery);
        }
        tx.commit()
    }

    pub fn save_proactive(&mut self, next: &ProactiveRecord) -> Result<i64> {
        let pet = self
            .expected
            .get_mut()
            .as_ref()
            .ok_or(Error::InvalidQuery)?;
        let tx = self
            .db
            .transaction_with_behavior(TransactionBehavior::Immediate)?;
        let current = ProactiveRecord::read(&tx, pet, true)?;
        let revision = next.write(&tx, &pet.id, &current)?;
        tx.commit()?;
        Ok(revision)
    }

    #[cfg(test)]
    pub fn load(&self) -> Result<Option<Profile>> {
        Ok(self.load_with_life()?.map(|(profile, _)| profile))
    }

    #[cfg(test)]
    pub fn adopt(&mut self, name: &str) -> Result<Profile> {
        Ok(self.adopt_with_life(name, None)?.0)
    }

    pub fn adopt_with_life(
        &mut self,
        name: &str,
        clock: Option<(i64, i32)>,
    ) -> Result<(Profile, LifeRecord)> {
        let tx = self
            .db
            .transaction_with_behavior(TransactionBehavior::Immediate)?;
        if Self::read(&tx, false)?.is_some() {
            return Err(Error::InvalidQuery);
        }
        tx.execute(
            "INSERT INTO pet(slot,pet_id,nickname,adopted_at,seed,mood)
             VALUES (1,?1,?2,coalesce(?3,unixepoch()),random(),65)",
            params![
                Uuid::new_v4().to_string(),
                name,
                clock.map(|(ms, _)| ms / 1000)
            ],
        )?;
        let mut pet = Self::read_pet(&tx)?.ok_or(Error::QueryReturnedNoRows)?;
        if let Some((ms, offset)) = clock {
            pet.life.last_seen_ms = ms;
            pet.life.offset_min = Some(offset);
        }
        pet.life.write(&tx, &pet.id, pet.profile.habit)?;
        tx.commit()?;
        *self.expected.get_mut() = Some(pet.clone());
        Ok((pet.profile, pet.life))
    }

    pub fn rename(&self, name: &str) -> bool {
        nickname(name, None) == Some(name)
            && self
                .edit_profile("UPDATE pet SET nickname=?1 WHERE slot=1", [name])
                .is_ok()
    }

    pub fn set_preferences(&self, prefs: Preferences) -> bool {
        matches!(prefs.size, 96 | 104)
            && self
                .edit_profile(
                    "UPDATE pet SET paused=?1,reduced=?2,size=?3 WHERE slot=1",
                    params![prefs.paused, prefs.reduced, prefs.size],
                )
                .is_ok()
    }

    fn edit_profile(&self, sql: &str, values: impl rusqlite::Params) -> Result<()> {
        let tx = self.db.unchecked_transaction()?;
        let current = Self::read(&tx, false)?.ok_or(Error::QueryReturnedNoRows)?;
        let expected = self.expected.borrow();
        if expected.as_ref().is_none_or(|pet| pet.id != current.id) || tx.execute(sql, values)? != 1
        {
            return Err(Error::InvalidQuery);
        }
        tx.commit()
    }

    pub fn save_life(&mut self, mood: u32, habit: u32, life: &LifeRecord) -> Result<()> {
        let expected = self
            .expected
            .get_mut()
            .as_ref()
            .ok_or(Error::InvalidQuery)?;
        if mood > 100
            || habit > 20
            || life.adopted_at != expected.life.adopted_at
            || life.days < expected.life.days
            || life.last_seen_ms < expected.life.last_seen_ms
            || (expected.life.offset_min.is_some() && expected.life.offset_min != life.offset_min)
        {
            return Err(Error::InvalidQuery);
        }
        let tx = self
            .db
            .transaction_with_behavior(TransactionBehavior::Immediate)?;
        let mut pet = Self::read(&tx, false)?.ok_or(Error::QueryReturnedNoRows)?;
        // Preserve edits to names/preferences by 0.6. A concurrent reward or
        // changed identity needs a fresh load instead of a stale overwrite.
        if pet.id != expected.id
            || pet.profile.seed != expected.profile.seed
            || pet.profile.mood != expected.profile.mood
            || pet.profile.habit != expected.profile.habit
            || pet.life != expected.life
        {
            return Err(Error::InvalidQuery);
        }
        if (mood, habit) != (pet.profile.mood, pet.profile.habit) {
            let changed = tx.execute(
                "UPDATE pet SET mood=?1,habit=?2 WHERE slot=1",
                params![mood, habit],
            )?;
            if changed != 1 {
                return Err(Error::InvalidQuery);
            }
        }
        if *life != pet.life {
            life.write(&tx, &pet.id, habit)?;
        } else if life.play_habit > habit {
            return Err(Error::InvalidQuery);
        }
        tx.commit()?;
        pet.profile.mood = mood;
        pet.profile.habit = habit;
        pet.life = *life;
        *self.expected.get_mut() = Some(pet);
        Ok(())
    }
}
