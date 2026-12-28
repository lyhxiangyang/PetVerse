mod proactive;

use super::*;
use std::path::PathBuf;

const ID: &str = "12345678-1234-4abc-8def-123456789abc";
const OTHER: &str = "43215678-1234-4abc-8def-123456789abc";

struct Fixture(PathBuf);

impl Fixture {
    fn new() -> Self {
        let dir = std::env::temp_dir().join(format!("pet-life-{}", Uuid::new_v4()));
        std::fs::create_dir(&dir).unwrap();
        Self(dir.join("合成档案.sqlite3"))
    }

    fn connect(&self) -> Connection {
        Connection::open(&self.0).unwrap()
    }

    fn open(&self) -> Result<Store> {
        Store::open(self.0.to_str().unwrap())
    }

    // Old files did not all have STRICT tables, CHECKs or column defaults.
    fn legacy(version: i64) -> Self {
        let file = Self::new();
        let db = file.connect();
        db.execute_batch(
            "CREATE TABLE pet(slot INTEGER PRIMARY KEY,pet_id TEXT,adopted_at INTEGER,
             seed INTEGER,nickname TEXT,mood INTEGER);",
        )
        .unwrap();
        db.execute("INSERT INTO pet VALUES(1,?1,1234,-42,'玉兔',71)", [ID])
            .unwrap();
        if version == 2 {
            db.execute_batch(
                "ALTER TABLE pet ADD COLUMN habit INTEGER DEFAULT 7;
                 ALTER TABLE pet ADD COLUMN paused INTEGER DEFAULT 1;
                 ALTER TABLE pet ADD COLUMN reduced INTEGER DEFAULT 1;
                 ALTER TABLE pet ADD COLUMN size INTEGER DEFAULT 104;",
            )
            .unwrap();
        }
        db.pragma_update(None, "user_version", version).unwrap();
        file
    }

    #[track_caller]
    fn reject_unchanged(&self, case: &str) {
        let original = std::fs::read(&self.0).unwrap();
        assert!(self.open().is_err(), "accepted {case}");
        assert!(
            std::fs::read(&self.0).unwrap() == original,
            "modified {case}"
        );
    }
}

impl Drop for Fixture {
    fn drop(&mut self) {
        std::fs::remove_dir_all(self.0.parent().unwrap()).unwrap();
    }
}

#[test]
fn adoption_and_reward_round_trip_with_the_full_clock_and_rng_bits() {
    let file = Fixture::new();
    let mut store = file.open().unwrap();
    let (mut profile, mut life) = store
        .adopt_with_life("玉兔", Some((1_700_000_999_123, 480)))
        .unwrap();
    assert_eq!(
        life,
        LifeRecord {
            offset_min: Some(480),
            last_seen_ms: 1_700_000_999_123,
            ..LifeRecord::new(profile.seed, 1_700_000_999)
        }
    );
    profile.habit = 1;
    profile.mood = 70;
    life.play_habit = 1;
    life.reward_left_ms = 5000;
    life.quiet_left_ms = 300_350;
    life.mood_ms = 899_999;
    life.rest_ms = 1999;
    life.rng_state = u64::MAX;
    life.days = 366;
    life.energy = 0;
    life.mind = 2;
    life.last_seen_ms += 365 * 86_400_000;
    life.away = true;
    store.save_life(profile.mood, profile.habit, &life).unwrap();
    drop(store);
    let saved = file.open().unwrap().load_with_life().unwrap();
    assert_eq!(saved, Some((profile, life)));
}

#[test]
fn a_busy_writer_neither_waits_nor_partially_rewards() {
    let file = Fixture::new();
    let mut store = file.open().unwrap();
    let (profile, life) = store.adopt_with_life("玉兔", None).unwrap();
    let reward = LifeRecord {
        reward_left_ms: 5000,
        play_habit: 1,
        ..life
    };
    let timeout: u32 = store
        .db
        .pragma_query_value(None, "busy_timeout", |r| r.get(0))
        .unwrap();
    assert_eq!(timeout, 0);
    let db = file.connect();
    db.execute_batch("BEGIN IMMEDIATE").unwrap();
    for _ in 0..20 {
        assert!(store.save_life(70, 1, &reward).is_err());
    }
    assert_eq!(store.load_with_life().unwrap(), Some((profile, life)));
    db.execute_batch("ROLLBACK").unwrap();
    store.save_life(70, 1, &reward).unwrap();
    let (updated, saved) = store.load_with_life().unwrap().unwrap();
    assert_eq!((updated.mood, updated.habit, saved), (70, 1, reward));
}

#[test]
fn v1_and_v2_get_one_initial_record_without_implying_an_absence() {
    for version in [1, 2] {
        let file = Fixture::legacy(version);
        let db = file.connect();
        let pet_ddl = || {
            db.query_row("SELECT sql FROM sqlite_schema WHERE name='pet'", [], |r| {
                r.get::<_, String>(0)
            })
            .unwrap()
        };
        let original = pet_ddl();
        for _ in 0..2 {
            let (p, life) = file.open().unwrap().load_with_life().unwrap().unwrap();
            assert_eq!(
                (p.name.as_str(), p.seed, p.mood),
                ("玉兔", (-42i64) as u64, 71)
            );
            assert_eq!(life, LifeRecord::new(p.seed, 1234));
            let expected = if version == 1 {
                (0, false, false, 96)
            } else {
                (7, true, true, 104)
            };
            assert_eq!(
                (p.habit, p.prefs.paused, p.prefs.reduced, p.prefs.size),
                expected
            );
            let row: (String, String, i64, i64, i64) = db
                .query_one(
                    "SELECT pet.pet_id,pet_life.pet_id,version,user_version,seed
                 FROM pet,pet_life,pragma_user_version",
                    [],
                    |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?, r.get(4)?)),
                )
                .unwrap();
            assert_eq!(row, (ID.into(), ID.into(), 1, 2, -42));
        }
        if version == 2 {
            assert_eq!(pet_ddl(), original);
        }
    }
}

#[test]
fn an_unknown_extension_rolls_back_even_the_v1_alter_table() {
    let file = Fixture::legacy(1);
    let db = file.connect();
    db.execute_batch(life::CREATE).unwrap();
    LifeRecord::new(0, 1234).write(&db, ID, 0).unwrap();
    db.execute_batch("PRAGMA ignore_check_constraints=ON; UPDATE pet_life SET version=2;")
        .unwrap();
    file.reject_unchanged("future extension on v1");
    assert!(db.prepare("SELECT habit FROM pet").is_err());
    assert_eq!(
        db.pragma_query_value(None, "user_version", |r| r.get::<_, i64>(0))
            .unwrap(),
        1
    );
}

#[test]
fn an_invalid_legacy_row_never_gets_an_extension() {
    for sql in [
        "UPDATE pet SET slot=2",
        "INSERT INTO pet SELECT 2,pet_id,adopted_at,seed,nickname,mood,habit,paused,reduced,size FROM pet",
        "UPDATE pet SET pet_id='invalid'",
        "UPDATE pet SET adopted_at=0",
        "UPDATE pet SET nickname=' 玉兔'",
        "UPDATE pet SET seed='text'",
        "UPDATE pet SET mood=-1",
        "UPDATE pet SET habit=21",
        "UPDATE pet SET paused=2",
        "UPDATE pet SET reduced=3",
        "UPDATE pet SET size=100",
    ] {
        let file = Fixture::legacy(2);
        file.connect().execute_batch(sql).unwrap();
        file.reject_unchanged(sql);
        assert!(file.connect().prepare("SELECT * FROM pet_life").is_err());
    }
}

#[test]
fn damaged_values_are_rejected_even_if_check_constraints_were_bypassed() {
    for update in [
        "version=0",
        "version=2",
        "offset_min=-721",
        "offset_min=841",
        "offset_min=480",
        "last_seen_ms=1000,away=1",
        "days=2",
        "days=0",
        "days=4000001,last_seen_ms=1000,offset_min=480",
        "last_seen_ms=999,offset_min=0",
        "last_seen_ms=253402300800000,offset_min=0",
        "away=2",
        "away=1",
        "energy=101",
        "energy=-1",
        "play_habit=8",
        "mind=3",
        "mood_ms=900000",
        "rest_ms=2000",
        "quiet_left_ms=300351",
        "reward_left_ms=5001",
    ] {
        let file = Fixture::legacy(2);
        drop(file.open().unwrap());
        file.connect()
            .execute_batch(&format!(
                "PRAGMA ignore_check_constraints=ON; UPDATE pet_life SET {update}"
            ))
            .unwrap();
        file.reject_unchanged(update);
    }
}

#[test]
fn orphaned_replaced_or_multiple_identities_and_unknown_schemas_are_not_repaired() {
    for sql in [
        "DELETE FROM pet",
        "UPDATE pet_life SET pet_id='43215678-1234-4abc-8def-123456789abc'",
        "ALTER TABLE pet_life DROP COLUMN energy",
        "ALTER TABLE pet_life ADD COLUMN future INTEGER",
        "ALTER TABLE pet_life DROP COLUMN rest_ms;
         ALTER TABLE pet_life ADD COLUMN rest_ms TEXT NOT NULL DEFAULT '0'",
        "ALTER TABLE pet RENAME TO data; CREATE VIEW pet AS SELECT * FROM data",
        "CREATE TABLE copy AS SELECT * FROM pet_life; DROP TABLE pet_life;
         ALTER TABLE copy RENAME TO pet_life",
    ] {
        let file = Fixture::legacy(2);
        drop(file.open().unwrap());
        file.connect().execute_batch(sql).unwrap();
        file.reject_unchanged(sql);
    }
    let file = Fixture::legacy(2);
    drop(file.open().unwrap());
    LifeRecord::new(0, 1234)
        .write(&file.connect(), OTHER, 0)
        .unwrap();
    file.reject_unchanged("two extension rows");
}

#[test]
fn legacy_edits_survive_interleaved_checkpoints_and_repeat_reopens() {
    let file = Fixture::new();
    let mut store = file.open().unwrap();
    let (_, mut life) = store.adopt_with_life("玉兔", Some((1000, -720))).unwrap();
    life.play_habit = 1;
    life.reward_left_ms = 5000;
    store.save_life(70, 1, &life).unwrap();

    // These are the only columns touched by the respective 0.6 commands.
    let old = file.connect();
    old.execute_batch(
        "UPDATE pet SET nickname='小兔' WHERE slot=1;
         UPDATE pet SET paused=1,reduced=1,size=104 WHERE slot=1;",
    )
    .unwrap();
    life.energy = 93;
    store.save_life(70, 1, &life).unwrap();
    for i in 1..=3 {
        old.execute(
            "UPDATE pet SET mood=?1,habit=?2 WHERE slot=1",
            [70 + 5 * i, 1 + i],
        )
        .unwrap();
    }
    let stale = LifeRecord { energy: 94, ..life };
    assert!(store.save_life(70, 1, &stale).is_err());
    drop(store);
    for _ in 0..3 {
        let mut store = file.open().unwrap();
        let (p, saved) = store.load_with_life().unwrap().unwrap();
        assert_eq!(saved, life);
        assert_eq!((p.name.as_str(), p.mood, p.habit), ("小兔", 85, 4));
        assert!(p.prefs.paused && p.prefs.reduced && p.prefs.size == 104);
        assert_eq!(p.habit - saved.play_habit, 3);
        life.rest_ms += 1;
        store.save_life(p.mood, p.habit, &life).unwrap();
    }
}

#[test]
fn two_handles_cannot_consume_one_absence_twice() {
    let file = Fixture::new();
    let mut writer = file.open().unwrap();
    let (_, mut life) = writer.adopt_with_life("玉兔", Some((1000, 840))).unwrap();
    life.away = true;
    writer.save_life(65, 0, &life).unwrap();
    let mut stale = file.open().unwrap();
    let (_, mut awake) = stale.load_with_life().unwrap().unwrap();
    awake.away = false;
    awake.last_seen_ms += 1_800_000;
    awake.energy += 10;
    writer.save_life(65, 0, &awake).unwrap();
    assert!(stale.save_life(65, 0, &awake).is_err());
    assert!(stale.save_life(65, 0, &life).is_err());
    assert_eq!(stale.load_with_life().unwrap().unwrap().1, awake);
    awake.rng_state = 0;
    stale.save_life(65, 0, &awake).unwrap();
    assert_eq!(writer.load_with_life().unwrap().unwrap().1, awake);
}

#[test]
fn an_open_session_cannot_overwrite_a_different_file_version() {
    let file = Fixture::legacy(2);
    let mut store = file.open().unwrap();
    let (_, life) = store.load_with_life().unwrap().unwrap();
    file.connect()
        .pragma_update(None, "user_version", 3)
        .unwrap();
    let original = std::fs::read(&file.0).unwrap();
    assert!(store.save_life(76, 8, &life).is_err());
    assert!(store.load_with_life().is_err());
    assert!(!store.rename("新名字"));
    assert!(!store.set_preferences(Preferences {
        paused: false,
        reduced: false,
        size: 96
    }));
    assert!(std::fs::read(&file.0).unwrap() == original);
}

#[test]
fn a_blocked_commit_rolls_back_both_tables_and_keeps_the_retry_baseline() {
    let file = Fixture::new();
    let mut store = file.open().unwrap();
    let (_, life) = store.adopt_with_life("玉兔", None).unwrap();
    let reward = LifeRecord {
        play_habit: 1,
        reward_left_ms: 5000,
        ..life
    };
    let reader = file.connect();
    // In rollback-journal mode a reader permits BEGIN IMMEDIATE and both
    // updates but prevents the final exclusive lock needed by COMMIT.
    reader.execute_batch("BEGIN; SELECT * FROM pet;").unwrap();
    let error = store.save_life(70, 1, &reward).unwrap_err();
    assert_eq!(
        error.sqlite_error_code(),
        Some(rusqlite::ErrorCode::DatabaseBusy)
    );
    assert!(store.db.is_autocommit());
    reader.execute_batch("ROLLBACK").unwrap();
    let original = Store::read(&reader, false).unwrap().unwrap();
    assert_eq!(
        (original.profile.mood, original.profile.habit, original.life),
        (65, 0, life)
    );
    store.save_life(70, 1, &reward).unwrap();
    let (p, saved) = file.open().unwrap().load_with_life().unwrap().unwrap();
    assert_eq!((p.mood, p.habit, saved), (70, 1, reward));
}

#[test]
fn failed_secondary_writes_roll_back_adoption_and_reward() {
    let mut store = Store::open(":memory:").unwrap();
    store
        .db
        .execute_batch(
            "CREATE TRIGGER fail BEFORE INSERT ON pet_life BEGIN SELECT RAISE(IGNORE); END;",
        )
        .unwrap();
    assert!(store.adopt_with_life("玉兔", None).is_err());
    assert_eq!(store.load_with_life().unwrap(), None);
    store.db.execute_batch("DROP TRIGGER fail").unwrap();
    let (profile, life) = store.adopt_with_life("玉兔", None).unwrap();
    store
        .db
        .execute_batch(
            "CREATE TRIGGER fail BEFORE UPDATE ON pet_life BEGIN SELECT RAISE(ABORT,'test'); END;",
        )
        .unwrap();
    let reward = LifeRecord {
        play_habit: 1,
        reward_left_ms: 5000,
        ..life
    };
    assert!(store.save_life(70, 1, &reward).is_err());
    assert_eq!(store.load_with_life().unwrap(), Some((profile, life)));
    store.db.execute_batch("DROP TRIGGER fail").unwrap();
    store.save_life(70, 1, &reward).unwrap();
}

#[test]
fn invalid_writes_cannot_move_the_clock_back_or_commit_partial_rewards() {
    let mut store = Store::open(":memory:").unwrap();
    for clock in [
        (999, 0),
        (253_402_300_800_000, 0),
        (1000, -721),
        (1000, 841),
    ] {
        assert!(store.adopt_with_life("玉兔", Some(clock)).is_err());
        assert_eq!(store.load_with_life().unwrap(), None);
    }
    let (profile, mut life) = store.adopt_with_life("玉兔", Some((1000, 0))).unwrap();
    life.days = 4_000_000;
    life.last_seen_ms = 253_402_300_799_999;
    store.save_life(65, 0, &life).unwrap();
    for record in [
        LifeRecord {
            adopted_at: 2,
            ..life
        },
        LifeRecord {
            offset_min: Some(60),
            ..life
        },
        LifeRecord { days: 1, ..life },
        LifeRecord {
            last_seen_ms: 1000,
            ..life
        },
        LifeRecord {
            play_habit: 2,
            ..life
        },
        LifeRecord {
            reward_left_ms: 5001,
            ..life
        },
    ] {
        assert!(store.save_life(70, 1, &record).is_err());
    }
    assert!(store.save_life(101, 1, &life).is_err());
    assert!(store.save_life(70, 21, &life).is_err());
    assert_eq!(store.load_with_life().unwrap(), Some((profile, life)));
}
