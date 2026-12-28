use rusqlite::{Connection, Error, OptionalExtension, Result, params};

use super::Stored;

// Version this table independently. Older clients continue to own the same
// ten columns in pet and only advance the total habit, never its play share.
pub(super) const CREATE: &str = "
    CREATE TABLE IF NOT EXISTS pet_life (
        pet_id TEXT PRIMARY KEY,
        version INTEGER NOT NULL CHECK (version = 1),
        offset_min INTEGER CHECK (offset_min BETWEEN -720 AND 840),
        days INTEGER NOT NULL CHECK (days BETWEEN 1 AND 4000000),
        last_seen_ms INTEGER NOT NULL CHECK (
            last_seen_ms = 0 OR last_seen_ms BETWEEN 1000 AND 253402300799999),
        away INTEGER NOT NULL CHECK (away IN (0,1) AND (away = 0 OR last_seen_ms > 0)),
        energy INTEGER NOT NULL CHECK (energy BETWEEN 0 AND 100),
        play_habit INTEGER NOT NULL CHECK (play_habit BETWEEN 0 AND 20),
        mind INTEGER NOT NULL CHECK (mind BETWEEN 0 AND 2),
        rng_state INTEGER NOT NULL,
        mood_ms INTEGER NOT NULL CHECK (mood_ms BETWEEN 0 AND 899999),
        rest_ms INTEGER NOT NULL CHECK (rest_ms BETWEEN 0 AND 1999),
        quiet_left_ms INTEGER NOT NULL CHECK (quiet_left_ms BETWEEN 0 AND 300350),
        reward_left_ms INTEGER NOT NULL CHECK (reward_left_ms BETWEEN 0 AND 5000),
        CHECK ((offset_min IS NULL AND last_seen_ms = 0 AND days = 1) OR
               (offset_min IS NOT NULL AND last_seen_ms > 0))
    ) STRICT;";

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) struct LifeRecord {
    pub adopted_at: i64,
    pub offset_min: Option<i32>,
    pub days: u32,
    pub last_seen_ms: i64,
    pub away: bool,
    pub energy: u32,
    pub play_habit: u32,
    pub mind: u32,
    pub rng_state: u64,
    pub mood_ms: u32,
    pub rest_ms: u32,
    pub quiet_left_ms: u32,
    pub reward_left_ms: u32,
}

impl LifeRecord {
    pub fn new(seed: u64, adopted_at: i64) -> Self {
        Self {
            adopted_at,
            offset_min: None,
            days: 1,
            last_seen_ms: 0,
            away: false,
            energy: 75,
            play_habit: 0,
            mind: 0,
            rng_state: seed,
            mood_ms: 0,
            rest_ms: 0,
            quiet_left_ms: 0,
            reward_left_ms: 0,
        }
    }

    // Check the actual values even when a damaged file lacks CHECK constraints.
    fn validate(&self, habit: u32) -> Result<()> {
        if self.offset_min.is_some_and(|m| !(-720..=840).contains(&m))
            || !(1..=4_000_000).contains(&self.days)
            || (self.last_seen_ms != 0
                && !(1000..=253_402_300_799_999).contains(&self.last_seen_ms))
            // Before the first clock injection there is no date or absence
            // to recover. Never treat a partial clock record as a departure.
            || (self.offset_min.is_none() != (self.last_seen_ms == 0))
            || (self.offset_min.is_none() && self.days != 1)
            || (self.away && self.last_seen_ms == 0)
            || self.energy > 100
            || self.play_habit > habit
            || self.mind > 2
            || self.mood_ms >= 900_000
            || self.rest_ms >= 2000
            || self.quiet_left_ms > 300_350
            || self.reward_left_ms > 5000
        {
            return Err(Error::InvalidQuery);
        }
        Ok(())
    }

    pub(super) fn read(db: &Connection, pet: Option<&Stored>) -> Result<Option<Self>> {
        // Read the whole singleton, including any orphan or second identity.
        db.query_one(
            "SELECT pet_id,version,offset_min,days,last_seen_ms,away,energy,play_habit,
                    mind,rng_state,mood_ms,rest_ms,quiet_left_ms,reward_left_ms
             FROM pet_life LIMIT 2",
            [],
            |r| {
                let pet = pet.ok_or(Error::InvalidQuery)?;
                let away: u32 = r.get(5)?;
                if r.get::<_, String>(0)? != pet.id || r.get::<_, i64>(1)? != 1 || away > 1 {
                    return Err(Error::InvalidQuery);
                }
                let life = Self {
                    adopted_at: pet.life.adopted_at,
                    offset_min: r.get(2)?,
                    days: r.get(3)?,
                    last_seen_ms: r.get(4)?,
                    away: away == 1,
                    energy: r.get(6)?,
                    play_habit: r.get(7)?,
                    mind: r.get(8)?,
                    rng_state: r.get::<_, i64>(9)? as u64,
                    mood_ms: r.get(10)?,
                    rest_ms: r.get(11)?,
                    quiet_left_ms: r.get(12)?,
                    reward_left_ms: r.get(13)?,
                };
                life.validate(pet.profile.habit)?;
                Ok(life)
            },
        )
        .optional()
    }

    pub(super) fn write(&self, db: &Connection, id: &str, habit: u32) -> Result<()> {
        self.validate(habit)?;
        let changed = db.execute(
            "INSERT INTO pet_life(pet_id,version,offset_min,days,last_seen_ms,away,energy,
                    play_habit,mind,rng_state,mood_ms,rest_ms,quiet_left_ms,reward_left_ms)
             VALUES (?1,1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13)
             ON CONFLICT(pet_id) DO UPDATE SET
                 offset_min=?2,days=?3,last_seen_ms=?4,away=?5,energy=?6,play_habit=?7,
                 mind=?8,rng_state=?9,mood_ms=?10,rest_ms=?11,quiet_left_ms=?12,reward_left_ms=?13",
            params![
                id,
                self.offset_min,
                self.days,
                self.last_seen_ms,
                self.away,
                self.energy,
                self.play_habit,
                self.mind,
                self.rng_state as i64,
                self.mood_ms,
                self.rest_ms,
                self.quiet_left_ms,
                self.reward_left_ms
            ],
        )?;
        if changed != 1 {
            return Err(Error::InvalidQuery);
        }
        Ok(())
    }
}
