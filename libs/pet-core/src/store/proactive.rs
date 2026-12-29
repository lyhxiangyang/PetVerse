//! Independent of pet_life. One snapshot per pet, no event log. Slots are
//! little-endian i64 UTC milliseconds, B01..B64 and the seven topic IDs.
use rusqlite::{Connection, Error, Result, params, types::ValueRef};

use super::{InstanceId, ensure};

pub(super) const CREATE: &str = "CREATE TABLE pet_proactive (
    instance_id TEXT PRIMARY KEY REFERENCES pet(instance_id),
    version INTEGER NOT NULL CHECK (version = 1),
    revision INTEGER NOT NULL CHECK (revision >= 0),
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

    pub(super) fn insert(db: &Connection, id: InstanceId) -> Result<()> {
        ensure(
            db.execute(
                "INSERT INTO pet_proactive VALUES(?1,1,0,0,0,0,zeroblob(512),zeroblob(56),NULL)",
                [id.as_str()],
            )? == 1,
        )
    }

    pub(super) fn read(db: &Connection, id: InstanceId) -> Result<Self> {
        db.query_one(
            "SELECT instance_id,version,revision,options,last_shown_ms,missed,
                    line_ms,topic_ms,last_night_day FROM pet_proactive WHERE instance_id=?1",
            [id.as_str()],
            |r| {
                ensure(r.get::<_, String>(0)? == id.as_str() && r.get::<_, i64>(1)? == 1)?;
                let record = Self {
                    revision: r.get(2)?,
                    options: r.get(3)?,
                    last_shown_ms: r.get(4)?,
                    missed: r.get(5)?,
                    line_ms: slots(r.get_ref(6)?)?,
                    topic_ms: slots(r.get_ref(7)?)?,
                    last_night_day: r.get(8)?,
                };
                if record.revision < 0 || (record.revision == 0 && record != Self::default()) {
                    return Err(Error::InvalidQuery);
                }
                record.validate()?;
                Ok(record)
            },
        )
    }

    pub(super) fn write(&self, db: &Connection, id: InstanceId, current: &Self) -> Result<i64> {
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
            "UPDATE pet_proactive SET revision=?2,options=?3,
                last_shown_ms=?4,missed=?5,line_ms=?6,topic_ms=?7,last_night_day=?8
             WHERE instance_id=?1 AND revision=?9 AND version=1",
            params![
                id.as_str(),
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
