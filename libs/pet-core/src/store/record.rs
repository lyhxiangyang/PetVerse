//! One bound instance. Profile edits and life checkpoints have separate
//! revisions, even though their original Profile fields share a row.
use rusqlite::{Connection, Error, Result, params};

use super::{
    DesktopRecord, InstanceId, LifeRecord, PackId, PackStamp, Preferences, ProactiveRecord,
    Profile, StoreError, ensure, nickname,
    registry::{self, Registered},
};

#[derive(Clone, Debug)]
pub(crate) struct Snapshot {
    pub profile: Profile,
    pub desktop: DesktopRecord,
    pub life: LifeRecord,
    pub proactive: Option<ProactiveRecord>,
}

#[derive(Clone, Debug)]
pub(super) struct Stored {
    pub id: InstanceId,
    pub pack: Registered,
    pub profile: Profile,
    pub desktop: DesktopRecord,
    pub life: LifeRecord,
    pub profile_rev: i64,
    pub life_rev: i64,
}

impl Stored {
    pub fn read(db: &Connection, id: InstanceId) -> Result<Self> {
        let (pack_id, profile, adopted_at, profile_rev, life_rev) = db.query_one(
            "SELECT pack_id,nickname,seed,mood,habit,paused,reduced,size,adopted_at,
                    trait_version,profile_rev,life_rev
             FROM pet JOIN identity ON id=instance_id AND identity.kind=pet.kind
             WHERE instance_id=?1 AND pet.kind=2",
            [id.as_str()],
            |r| {
                let pack_id = PackId::parse(&r.get::<_, String>(0)?).ok_or(Error::InvalidQuery)?;
                let name: String = r.get(1)?;
                let mood: u32 = r.get(3)?;
                let habit: u32 = r.get(4)?;
                let paused: u32 = r.get(5)?;
                let reduced: u32 = r.get(6)?;
                let size: u32 = r.get(7)?;
                let adopted_at: i64 = r.get(8)?;
                let profile_rev: i64 = r.get(10)?;
                let life_rev: i64 = r.get(11)?;
                // Version 1 pins the two temperament axes to the original
                // stateless seed mapping, independent of the current pack.
                ensure(
                    nickname(&name, None) == Some(name.as_str())
                        && mood <= 100
                        && habit <= 20
                        && paused <= 1
                        && reduced <= 1
                        && matches!(size, 96 | 104)
                        && (1..=253_402_300_799).contains(&adopted_at)
                        && r.get::<_, i64>(9)? == 1
                        && profile_rev >= 0
                        && life_rev >= 0,
                )?;
                let profile = Profile {
                    name,
                    seed: r.get::<_, i64>(2)? as u64,
                    mood,
                    habit,
                    prefs: Preferences {
                        paused: paused == 1,
                        reduced: reduced == 1,
                        size,
                    },
                };
                Ok((pack_id, profile, adopted_at, profile_rev, life_rev))
            },
        )?;
        Ok(Self {
            id,
            desktop: DesktopRecord::read(db, id)?,
            pack: Registered::find(db, pack_id)?.ok_or(Error::InvalidQuery)?,
            life: LifeRecord::read(db, id, adopted_at, profile.habit)?,
            profile,
            profile_rev,
            life_rev,
        })
    }

    pub fn adopt(
        db: &Connection,
        stamp: &PackStamp,
        name: &str,
        clock: Option<(i64, i32)>,
    ) -> Result<Self, StoreError> {
        if nickname(name, None) != Some(name) {
            return Err(StoreError::Invalid);
        }
        registry::register(db, stamp)?;
        let id = registry::allocate(db, InstanceId::generate)?;
        let (seed, adopted_at) = db.query_one(
            "INSERT INTO pet(instance_id,pack_id,nickname,adopted_at)
             VALUES(?1,?2,?3,coalesce(?4,unixepoch())) RETURNING seed,adopted_at",
            params![
                id.as_str(),
                stamp.pack_id.as_str(),
                name,
                clock.map(|(ms, _)| ms / 1000)
            ],
            |r| Ok((r.get::<_, i64>(0)? as u64, r.get(1)?)),
        )?;
        let mut life = LifeRecord::new(seed, adopted_at);
        if let Some((ms, offset)) = clock {
            life.last_seen_ms = ms;
            life.offset_min = Some(offset);
        }
        life.write(db, id, 0, true)?;
        ProactiveRecord::insert(db, id)?;
        db.execute(
            "INSERT INTO pet_desktop(instance_id) VALUES(?1)",
            [id.as_str()],
        )?;
        Ok(Self::read(db, id)?)
    }

    pub fn snapshot(&self, db: &Connection, speech: bool) -> Result<Snapshot> {
        // Missing or damaged consent is not permission to reset history.
        // Preserve manual access but never mask a real SQLite I/O failure.
        let proactive = if speech {
            match ProactiveRecord::read(db, self.id) {
                Ok(row) => Some(row),
                Err(e @ Error::SqliteFailure(..)) => return Err(e),
                Err(_) => None,
            }
        } else {
            None
        };
        Ok(Snapshot {
            profile: self.profile.clone(),
            desktop: self.desktop,
            life: self.life,
            proactive,
        })
    }

    pub fn same_instance(&self, other: &Self) -> bool {
        self.id == other.id
            && self.pack == other.pack
            && self.profile.seed == other.profile.seed
            && self.life.adopted_at == other.life.adopted_at
    }

    pub fn same_life(&self, other: &Self) -> bool {
        self.life_rev == other.life_rev
            && self.profile.mood == other.profile.mood
            && self.profile.habit == other.profile.habit
            && self.life == other.life
    }

    // Update the local candidate only. The caller promotes it to the
    // session's baseline after committing every participating table.
    pub fn update_life(
        &mut self,
        db: &Connection,
        mood: u32,
        habit: u32,
        life: LifeRecord,
    ) -> Result<()> {
        ensure(
            mood <= 100
                && habit <= 20
                && life.adopted_at == self.life.adopted_at
                && life.days >= self.life.days
                && life.last_seen_ms >= self.life.last_seen_ms
                && (self.life.offset_min.is_none() || self.life.offset_min == life.offset_min),
        )?;
        life.validate(habit)?;
        if (mood, habit, life) == (self.profile.mood, self.profile.habit, self.life) {
            return Ok(());
        }
        let next = self.life_rev.checked_add(1).ok_or(Error::InvalidQuery)?;
        ensure(
            db.execute(
                "UPDATE pet SET mood=?2,habit=?3,life_rev=?4
                          WHERE instance_id=?1 AND life_rev=?5",
                params![self.id.as_str(), mood, habit, next, self.life_rev],
            )? == 1,
        )?;
        if life != self.life {
            life.write(db, self.id, habit, false)?;
        }
        self.life_rev = next;
        self.life = life;
        self.profile.mood = mood;
        self.profile.habit = habit;
        Ok(())
    }
}
