//! Independent of pet_life. One snapshot per pet, no event log. Slots are
//! little-endian i64 UTC milliseconds, B01..B64 and the seven topic IDs.
use rusqlite::{Connection, Error, OptionalExtension, Result, params, types::ValueRef};

use super::{Store, Stored};

const CREATE: &str = "CREATE TABLE pet_proactive (
    pet_id TEXT PRIMARY KEY,
    version INTEGER NOT NULL CHECK (version = 1),
    revision INTEGER NOT NULL CHECK (revision > 0),
    options INTEGER NOT NULL CHECK (options IN (0,1,3,5,7,9,11,13,15)),
    last_shown_ms INTEGER NOT NULL CHECK (
        last_shown_ms = 0 OR last_shown_ms BETWEEN 1000 AND 253402300799999),
    missed INTEGER NOT NULL CHECK (missed BETWEEN 0 AND 2),
    line_ms BLOB NOT NULL CHECK (length(line_ms) = 512),
    topic_ms BLOB NOT NULL CHECK (length(topic_ms) = 56),
    last_night_day INTEGER
) STRICT";

#[derive(Clone, Debug, PartialEq, Eq)]
pub(crate) struct ProactiveRecord {
    pub revision: i64,
    pub options: u32,
    pub last_shown_ms: i64,
    pub missed: u32,
    pub line_ms: [i64; 64],
    pub topic_ms: [i64; 7],
    pub last_night_day: Option<i64>,
}

impl Default for ProactiveRecord {
    fn default() -> Self {
        Self {
            revision: 0,
            options: 0,
            last_shown_ms: 0,
            missed: 0,
            line_ms: [0; 64],
            topic_ms: [0; 7],
            last_night_day: None,
        }
    }
}

fn slots<const N: usize>(value: ValueRef<'_>) -> Result<[i64; N]> {
    let ValueRef::Blob(bytes) = value else {
        return Err(Error::InvalidQuery);
    };
    if bytes.len() != N * 8 {
        return Err(Error::InvalidQuery);
    }
    let mut out = [0; N];
    for (slot, chunk) in out.iter_mut().zip(bytes.chunks_exact(8)) {
        *slot = i64::from_le_bytes(chunk.try_into().map_err(|_| Error::InvalidQuery)?);
    }
    Ok(out)
}

impl ProactiveRecord {
    fn validate(&self) -> Result<()> {
        let last = self.last_shown_ms;
        if self.options > 15
            || (self.options != 0 && self.options & 1 == 0)
            || self.missed > 2
            || (last == 0 && self.missed != 0)
            || (last != 0 && !(1000..=253_402_300_799_999).contains(&last))
            || !self.line_ms.contains(&last)
            || !self.topic_ms.contains(&last)
            || self
                .line_ms
                .iter()
                .chain(&self.topic_ms)
                .any(|&ms| ms != 0 && !(1000..=last).contains(&ms))
        {
            return Err(Error::InvalidQuery);
        }
        // The local date belongs to the last night display. Its offset was
        // transient, so check the full allowed range, including day -1.
        let night = self.topic_ms[2];
        let day = |offset: i64| (night + offset * 60_000).div_euclid(86_400_000);
        match self.last_night_day {
            None if night == 0 => Ok(()),
            Some(d) if night != 0 && (day(-720)..=day(840)).contains(&d) => Ok(()),
            _ => Err(Error::InvalidQuery),
        }
    }

    pub(super) fn read(db: &Connection, expected: &Stored, create: bool) -> Result<Self> {
        // Rewards and legacy edits may advance independently. Never refresh
        // the life baseline here, even if the identity still matches.
        let pet = Store::read(db, false)?.ok_or(Error::InvalidQuery)?;
        if pet.id != expected.id
            || pet.profile.seed != expected.profile.seed
            || pet.life.adopted_at != expected.life.adopted_at
        {
            return Err(Error::InvalidQuery);
        }

        // This extension has exactly one v1 definition. Even an empty future
        // table, a view or a table with write triggers must not be adopted.
        let schema: Option<bool> = db
            .query_one(
                "SELECT type='table' AND sql=?1 FROM main.sqlite_schema
             WHERE name='pet_proactive' COLLATE NOCASE
                OR (type='trigger' AND tbl_name='pet_proactive' COLLATE NOCASE) LIMIT 2",
                [CREATE],
                |r| r.get(0),
            )
            .optional()?;
        match schema {
            None => {
                if create {
                    db.execute_batch(CREATE)?;
                }
                return Ok(Self::default());
            }
            Some(false) => return Err(Error::InvalidQuery),
            Some(true) => (),
        }
        // Deliberately no WHERE pet_id filter. A second row or an orphan
        // must fail closed rather than yielding a fresh consent baseline.
        let saved = db
            .query_one(
                "SELECT pet_id,version,revision,options,last_shown_ms,missed,
                    line_ms,topic_ms,last_night_day FROM main.pet_proactive LIMIT 2",
                [],
                |r| {
                    if r.get::<_, String>(0)? != pet.id || r.get::<_, i64>(1)? != 1 {
                        return Err(Error::InvalidQuery);
                    }
                    let record = Self {
                        revision: r.get(2)?,
                        options: r.get(3)?,
                        last_shown_ms: r.get(4)?,
                        missed: r.get(5)?,
                        line_ms: slots(r.get_ref(6)?)?,
                        topic_ms: slots(r.get_ref(7)?)?,
                        last_night_day: r.get(8)?,
                    };
                    if record.revision <= 0 {
                        return Err(Error::InvalidQuery);
                    }
                    record.validate()?;
                    Ok(record)
                },
            )
            .optional()?;
        Ok(saved.unwrap_or_default())
    }

    pub(super) fn write(&self, db: &Connection, id: &str, current: &Self) -> Result<i64> {
        self.validate()?;
        if self.revision != current.revision
            || self.last_shown_ms < current.last_shown_ms
            || self.last_night_day < current.last_night_day
            || self
                .line_ms
                .iter()
                .zip(&current.line_ms)
                .any(|(a, b)| a < b)
            || self
                .topic_ms
                .iter()
                .zip(&current.topic_ms)
                .any(|(a, b)| a < b)
        {
            return Err(Error::InvalidQuery);
        }
        let revision = self.revision.checked_add(1).ok_or(Error::InvalidQuery)?;
        let changed = db.execute(
            "INSERT INTO main.pet_proactive(pet_id,version,revision,options,
                    last_shown_ms,missed,line_ms,topic_ms,last_night_day)
             VALUES (?1,1,?2,?3,?4,?5,?6,?7,?8)
             ON CONFLICT(pet_id) DO UPDATE SET revision=?2,options=?3,
                last_shown_ms=?4,missed=?5,line_ms=?6,topic_ms=?7,last_night_day=?8
             WHERE revision=?9",
            params![
                id,
                revision,
                self.options,
                self.last_shown_ms,
                self.missed,
                self.line_ms.map(i64::to_le_bytes).as_flattened(),
                self.topic_ms.map(i64::to_le_bytes).as_flattened(),
                self.last_night_day,
                self.revision
            ],
        )?;
        if changed != 1 {
            return Err(Error::InvalidQuery);
        }
        Ok(revision)
    }
}
