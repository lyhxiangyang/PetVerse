use rusqlite::{Connection, Error, Result, params};

use super::{InstanceId, ensure};

pub(super) const CREATE: &str = "CREATE TABLE pet_life (
        instance_id TEXT PRIMARY KEY REFERENCES pet(instance_id),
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
        recent_1 INTEGER NOT NULL DEFAULT 0 CHECK (recent_1 BETWEEN 0 AND 6),
        recent_2 INTEGER NOT NULL DEFAULT 0 CHECK (recent_2 BETWEEN 0 AND 6),
        wait_1 INTEGER NOT NULL DEFAULT 0 CHECK (wait_1 BETWEEN 0 AND 255),
        wait_2 INTEGER NOT NULL DEFAULT 0 CHECK (wait_2 BETWEEN 0 AND 255),
        wait_3 INTEGER NOT NULL DEFAULT 0 CHECK (wait_3 BETWEEN 0 AND 255),
        wait_4 INTEGER NOT NULL DEFAULT 0 CHECK (wait_4 BETWEEN 0 AND 255),
        wait_5 INTEGER NOT NULL DEFAULT 0 CHECK (wait_5 BETWEEN 0 AND 255),
        wait_6 INTEGER NOT NULL DEFAULT 0 CHECK (wait_6 BETWEEN 0 AND 255),
        turn_1 INTEGER NOT NULL DEFAULT 0 CHECK (turn_1 BETWEEN 0 AND 839),
        turn_2 INTEGER NOT NULL DEFAULT 0 CHECK (turn_2 BETWEEN 0 AND 839),
        turn_3 INTEGER NOT NULL DEFAULT 0 CHECK (turn_3 BETWEEN 0 AND 839),
        turn_4 INTEGER NOT NULL DEFAULT 0 CHECK (turn_4 BETWEEN 0 AND 839),
        turn_5 INTEGER NOT NULL DEFAULT 0 CHECK (turn_5 BETWEEN 0 AND 839),
        turn_6 INTEGER NOT NULL DEFAULT 0 CHECK (turn_6 BETWEEN 0 AND 839),
        CHECK ((offset_min IS NULL AND last_seen_ms = 0 AND days = 1) OR
               (offset_min IS NOT NULL AND last_seen_ms > 0))
    ) STRICT";

/// Table order is fixed across packs. Zero denotes no recent intent.
/// Waits saturate at u8::MAX, turns wrap at the LCM of lengths 1..=8.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub(crate) struct IntentHistory {
    pub recent: [u8; 2],
    pub wait: [u8; 6],
    pub turn: [u16; 6],
}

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
    pub intents: IntentHistory,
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
            intents: IntentHistory::default(),
        }
    }

    // Check the actual values even when a damaged file lacks CHECK constraints.
    pub(super) fn validate(&self, habit: u32) -> Result<()> {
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
            || self.intents.recent.iter().any(|&id| id > 6)
            || self.intents.turn.iter().any(|&turn| turn >= 840)
        {
            return Err(Error::InvalidQuery);
        }
        Ok(())
    }

    pub(super) fn read(
        db: &Connection,
        id: InstanceId,
        adopted_at: i64,
        habit: u32,
    ) -> Result<Self> {
        db.query_one(
            "SELECT instance_id,version,offset_min,days,last_seen_ms,away,energy,play_habit,
                    mind,rng_state,mood_ms,rest_ms,quiet_left_ms,reward_left_ms,
                    recent_1,recent_2,wait_1,wait_2,wait_3,wait_4,wait_5,wait_6,
                    turn_1,turn_2,turn_3,turn_4,turn_5,turn_6
             FROM pet_life WHERE instance_id=?1",
            [id.as_str()],
            |r| {
                let away: u32 = r.get(5)?;
                if r.get::<_, String>(0)? != id.as_str() || r.get::<_, i64>(1)? != 1 || away > 1 {
                    return Err(Error::InvalidQuery);
                }
                let life = Self {
                    adopted_at,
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
                    intents: IntentHistory {
                        recent: [r.get(14)?, r.get(15)?],
                        // FromSql for u8 rejects values outside 0..=255.
                        wait: [
                            r.get(16)?,
                            r.get(17)?,
                            r.get(18)?,
                            r.get(19)?,
                            r.get(20)?,
                            r.get(21)?,
                        ],
                        turn: [
                            r.get(22)?,
                            r.get(23)?,
                            r.get(24)?,
                            r.get(25)?,
                            r.get(26)?,
                            r.get(27)?,
                        ],
                    },
                };
                life.validate(habit)?;
                Ok(life)
            },
        )
    }

    pub(super) fn write(
        &self,
        db: &Connection,
        id: InstanceId,
        habit: u32,
        insert: bool,
    ) -> Result<()> {
        self.validate(habit)?;
        let sql = if insert {
            "INSERT INTO pet_life(instance_id,version,offset_min,days,last_seen_ms,away,energy,
                    play_habit,mind,rng_state,mood_ms,rest_ms,quiet_left_ms,reward_left_ms,
                    recent_1,recent_2,wait_1,wait_2,wait_3,wait_4,wait_5,wait_6,
                    turn_1,turn_2,turn_3,turn_4,turn_5,turn_6)
             VALUES (?1,1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,
                     ?14,?15,?16,?17,?18,?19,?20,?21,?22,?23,?24,?25,?26,?27)"
        } else {
            "UPDATE pet_life SET offset_min=?2,days=?3,last_seen_ms=?4,away=?5,energy=?6,
                 play_habit=?7,mind=?8,rng_state=?9,mood_ms=?10,rest_ms=?11,
                 quiet_left_ms=?12,reward_left_ms=?13,recent_1=?14,recent_2=?15,
                 wait_1=?16,wait_2=?17,wait_3=?18,wait_4=?19,wait_5=?20,wait_6=?21,
                 turn_1=?22,turn_2=?23,turn_3=?24,turn_4=?25,turn_5=?26,turn_6=?27
             WHERE instance_id=?1 AND version=1"
        };
        let IntentHistory { recent, wait, turn } = &self.intents;
        let changed = db.execute(
            sql,
            params![
                id.as_str(),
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
                self.reward_left_ms,
                recent[0],
                recent[1],
                wait[0],
                wait[1],
                wait[2],
                wait[3],
                wait[4],
                wait[5],
                turn[0],
                turn[1],
                turn[2],
                turn[3],
                turn[4],
                turn[5]
            ],
        )?;
        ensure(changed == 1)
    }
}
