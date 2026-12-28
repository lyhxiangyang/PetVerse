use std::time::Duration;

use rusqlite::{Connection, OpenFlags, OptionalExtension, Result, TransactionBehavior, params};
use uuid::Uuid;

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

pub(crate) struct Store(Connection);

impl Store {
    pub fn open(path: &str) -> Result<Self> {
        // A path is literal (in particular, do not interpret SQLite URI options).
        let mut db = Connection::open_with_flags(
            path,
            OpenFlags::SQLITE_OPEN_READ_WRITE
                | OpenFlags::SQLITE_OPEN_CREATE
                | OpenFlags::SQLITE_OPEN_NO_MUTEX,
        )?;
        db.busy_timeout(Duration::from_millis(50))?;
        let tx = db.transaction_with_behavior(TransactionBehavior::Immediate)?;
        let version: i64 = tx.pragma_query_value(None, "user_version", |r| r.get(0))?;
        if !(0..=SCHEMA).contains(&version) {
            return Err(rusqlite::Error::InvalidQuery);
        }
        if version == 0 {
            let occupied: bool = tx.query_row(
                "SELECT EXISTS(SELECT 1 FROM sqlite_schema WHERE name NOT LIKE 'sqlite_%')",
                [],
                |r| r.get(0),
            )?;
            if occupied {
                return Err(rusqlite::Error::InvalidQuery);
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
        // Validate the migrated row before committing any change to an old file.
        if version < SCHEMA {
            Self::read(&tx)?;
        }
        tx.commit()?;
        Ok(Self(db))
    }

    fn read(db: &Connection) -> Result<Option<Profile>> {
        db.query_row(
            "SELECT nickname,seed,mood,habit,paused,reduced,size,pet_id,adopted_at FROM pet WHERE slot=1",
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
                if nickname(&name, None) != Some(&name)
                    || Uuid::parse_str(&id).is_err()
                    || adopted_at <= 0
                    || mood > 100
                    || habit > 20
                    || paused > 1
                    || reduced > 1
                    || !matches!(size, 96 | 104)
                {
                    return Err(rusqlite::Error::InvalidQuery);
                }
                Ok(Profile {
                    name,
                    seed: r.get::<_, i64>(1)? as u64,
                    mood,
                    habit,
                    prefs: Preferences { paused: paused == 1, reduced: reduced == 1, size },
                })
            },
        ).optional()
    }

    pub fn load(&self) -> Result<Option<Profile>> {
        Self::read(&self.0)
    }

    pub fn adopt(&mut self, name: &str) -> Result<Profile> {
        let tx = self
            .0
            .transaction_with_behavior(TransactionBehavior::Immediate)?;
        tx.execute(
            "INSERT INTO pet(slot,pet_id,nickname) VALUES (1,?1,?2)",
            params![Uuid::new_v4().to_string(), name],
        )?;
        let profile = Self::read(&tx)?.ok_or(rusqlite::Error::QueryReturnedNoRows)?;
        tx.commit()?;
        Ok(profile)
    }

    pub fn rename(&self, name: &str) -> bool {
        self.0
            .execute("UPDATE pet SET nickname=?1 WHERE slot=1", [name])
            .ok()
            == Some(1)
    }

    pub fn set_preferences(&self, prefs: Preferences) -> bool {
        self.0
            .execute(
                "UPDATE pet SET paused=?1,reduced=?2,size=?3 WHERE slot=1",
                params![prefs.paused, prefs.reduced, prefs.size],
            )
            .ok()
            == Some(1)
    }

    pub fn reward(&self, mood: u32, habit: u32) -> bool {
        self.0
            .execute(
                "UPDATE pet SET mood=?1,habit=?2 WHERE slot=1",
                params![mood, habit],
            )
            .ok()
            == Some(1)
    }
}
