mod companions;
mod intents;
mod layout;
mod proactive;
mod single;

use super::*;
use std::path::PathBuf;
use uuid::Uuid;

const ID: &str = "12345678-1234-4abc-8def-123456789abc";
const OTHER: &str = "43215678-1234-4abc-8def-123456789abc";
const START: i64 = 1_700_000_000_000;

fn stamp() -> PackStamp {
    PackStamp::new(ID, "1.2.3", [1; 32]).unwrap()
}

struct Fixture(PathBuf);

impl Fixture {
    fn new() -> Self {
        let dir = std::env::temp_dir().join(format!("pet-life-{}", Uuid::new_v4()));
        std::fs::create_dir(&dir).unwrap();
        Self(dir.join("合成档案.sqlite3"))
    }

    fn path(&self) -> &str {
        self.0.to_str().unwrap()
    }

    fn connect(&self) -> Connection {
        let db = Connection::open(&self.0).unwrap();
        db.busy_timeout(std::time::Duration::ZERO).unwrap();
        db
    }

    fn open(&self) -> Result<Store, StoreError> {
        self.open_pack(&stamp()).map(|v| v.0)
    }

    fn open_pack(&self, pack: &PackStamp) -> Result<(Store, Option<Snapshot>), StoreError> {
        Store::open_fixture(self.path(), pack)
    }

    fn adopted() -> Self {
        let file = Self::new();
        first(&mut file.open().unwrap(), None);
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

fn first(store: &mut Store, clock: Option<(i64, i32)>) -> Snapshot {
    let pack = store.stamp;
    store
        .change(0, &pack, Change::First("玉兔"), clock, None)
        .unwrap()
        .unwrap()
}

fn leave(store: &Store) -> Option<(u32, u32, LifeRecord)> {
    store
        .expected
        .as_ref()
        .map(|old| (old.profile.mood, old.profile.habit, old.life))
}

fn switch(
    store: &mut Store,
    pack: &PackStamp,
    target: Change<'_>,
    ms: i64,
) -> Result<Option<Snapshot>, StoreError> {
    store.change(
        store.identity().epoch,
        pack,
        target,
        Some((ms, 480)),
        leave(store),
    )
}

#[test]
fn adoption_and_reward_round_trip_with_the_full_clock_and_rng_bits() {
    let file = Fixture::new();
    let mut store = file.open().unwrap();
    let Snapshot {
        mut profile,
        mut life,
        proactive,
        desktop,
    } = first(&mut store, Some((1_700_000_999_123, 480)));
    assert_eq!(proactive, Some(ProactiveRecord::default()));
    assert_eq!(desktop, DesktopRecord::default());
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
    life.intents = intents::example();
    life.days = 366;
    life.energy = 0;
    life.mind = 2;
    life.last_seen_ms += 365 * 86_400_000;
    life.away = true;
    store.save_life(profile.mood, profile.habit, &life).unwrap();
    drop(store);
    assert_eq!(
        file.open().unwrap().load_with_life().unwrap(),
        Some((profile, life))
    );
}

#[test]
fn a_busy_writer_neither_waits_nor_partially_rewards() {
    let file = Fixture::adopted();
    let mut store = file.open().unwrap();
    let (profile, life) = store.load_with_life().unwrap().unwrap();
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
        assert_eq!(
            store
                .save_life(70, 1, &reward)
                .unwrap_err()
                .sqlite_error_code(),
            Some(ErrorCode::DatabaseBusy)
        );
    }
    assert_eq!(store.load_with_life().unwrap(), Some((profile, life)));
    db.execute_batch("ROLLBACK").unwrap();
    store.save_life(70, 1, &reward).unwrap();
    let (updated, saved) = store.load_with_life().unwrap().unwrap();
    assert_eq!((updated.mood, updated.habit, saved), (70, 1, reward));
}

#[test]
fn never_initializes_or_repairs_an_existing_old_unknown_or_truncated_file() {
    for version in [0, 1, 2, 3, 4, 6, 20, -1] {
        let file = Fixture::new();
        let db = file.connect();
        db.execute_batch(
            "CREATE TABLE pet(slot INTEGER PRIMARY KEY,pet_id TEXT);
                          INSERT INTO pet VALUES(1,'old')",
        )
        .unwrap();
        db.pragma_update(None, "user_version", version).unwrap();
        drop(db);
        file.reject_unchanged("wrong user_version");
        assert!(file.connect().prepare("SELECT * FROM pet_life").is_err());
    }
    for bytes in [b"".as_slice(), b"truncated", b"SQLite format 3\0..."] {
        let file = Fixture::new();
        std::fs::write(&file.0, bytes).unwrap();
        file.reject_unchanged("empty or corrupt header");
    }
    let file = Fixture::new();
    drop(file.open().unwrap());
    assert!(file.open().unwrap().roster().unwrap().is_empty());
    file.connect()
        .execute_batch("DROP TABLE app_state")
        .unwrap();
    file.reject_unchanged("missing control table");
}

#[test]
fn invalid_rows_and_bypassed_checks_never_get_repaired_on_startup() {
    for (table, updates) in [
        (
            "pet",
            &[
                "kind=1",
                "trait_version=2",
                "adopted_at=0",
                "adopted_at=253402300800",
                "nickname=' 玉兔'",
                "nickname=char(1)",
                "mood=-1",
                "mood=101",
                "habit=21",
                "paused=2",
                "reduced=3",
                "size=100",
                "profile_rev=-1",
                "life_rev=-1",
            ][..],
        ),
        (
            "pet_life",
            &[
                "version=0",
                "version=2",
                "offset_min=-721",
                "offset_min=841",
                "offset_min=480",
                "last_seen_ms=1000,away=1",
                "days=2",
                "days=0",
                "days=4000001",
                "last_seen_ms=999,offset_min=0",
                "last_seen_ms=253402300800000,offset_min=0",
                "away=2",
                "away=1",
                "energy=101",
                "energy=-1",
                "play_habit=1",
                "mind=3",
                "mood_ms=900000",
                "rest_ms=2000",
                "quiet_left_ms=300351",
                "reward_left_ms=5001",
            ][..],
        ),
        (
            "app_state",
            &[
                "singleton=2",
                "epoch=-1",
                "epoch=0",
                "active_instance_id=NULL,epoch=0",
            ][..],
        ),
        (
            "pack",
            &[
                "major=-1",
                "patch=1000000",
                "pack_rev=0",
                "manifest_sha256=zeroblob(31)",
            ][..],
        ),
    ] {
        for update in updates {
            let file = Fixture::adopted();
            file.connect().execute_batch(&format!(
                "PRAGMA foreign_keys=OFF; PRAGMA ignore_check_constraints=ON; UPDATE {table} SET {update}"
            )).unwrap();
            file.reject_unchanged(update);
        }
    }
}

#[test]
fn structural_changes_or_orphans_do_not_turn_into_new_identities() {
    for sql in [
        "DELETE FROM pet",
        "DELETE FROM identity",
        "DELETE FROM pack",
        "DELETE FROM pet_life",
        "DELETE FROM app_state",
        "DELETE FROM pet_life; DELETE FROM pet_proactive; DELETE FROM pet;
         DELETE FROM identity WHERE kind=2; UPDATE app_state SET active_instance_id=NULL,epoch=0",
        "UPDATE app_state SET active_instance_id='43215678-1234-4abc-8def-123456789abc'",
        "UPDATE pet_life SET instance_id='43215678-1234-4abc-8def-123456789abc'",
        "INSERT INTO identity VALUES('43215678-1234-4abc-8def-123456789abc',2)",
        "ALTER TABLE pet_life DROP COLUMN energy",
        "ALTER TABLE pet_life ADD COLUMN future INTEGER",
        "ALTER TABLE pet_life DROP COLUMN rest_ms;
         ALTER TABLE pet_life ADD COLUMN rest_ms TEXT NOT NULL DEFAULT '0'",
        "ALTER TABLE pet RENAME TO data; CREATE VIEW pet AS SELECT * FROM data",
        "CREATE TABLE copy AS SELECT * FROM pet_life; DROP TABLE pet_life;
         ALTER TABLE copy RENAME TO pet_life",
        "CREATE UNIQUE INDEX one_pet ON pet(pack_id)",
        "CREATE TRIGGER overwrite AFTER UPDATE ON pet BEGIN DELETE FROM pet_life; END",
    ] {
        let file = Fixture::adopted();
        file.connect()
            .execute_batch(&format!("PRAGMA foreign_keys=OFF;{sql}"))
            .unwrap();
        file.reject_unchanged(sql);
    }
}

#[test]
fn independent_profile_writes_survive_checkpoints_but_cannot_overwrite_a_newer_edit() {
    let file = Fixture::adopted();
    let mut session = file.open().unwrap();
    let mut settings = file.open().unwrap();
    let mut life = leave(&session).unwrap().2;
    life.play_habit = 1;
    life.reward_left_ms = 5000;
    session.save_life(70, 1, &life).unwrap();
    settings.try_rename("小兔").unwrap();
    let prefs = Preferences {
        paused: true,
        reduced: true,
        size: 104,
    };
    settings.try_set_preferences(prefs).unwrap();
    life.energy = 93;
    session.save_life(70, 1, &life).unwrap();
    assert_eq!(session.try_rename("迟到"), Err(StoreError::Stale));
    assert_eq!(session.try_set_preferences(prefs), Err(StoreError::Stale));
    assert!(settings.save_life(85, 4, &life).is_err());
    for _ in 0..3 {
        let mut store = file.open().unwrap();
        let (p, saved) = store.load_with_life().unwrap().unwrap();
        assert_eq!(saved, life);
        assert_eq!(
            (p.name.as_str(), p.mood, p.habit, p.prefs),
            ("小兔", 70, 1, prefs)
        );
        life.rest_ms += 1;
        store.save_life(p.mood, p.habit, &life).unwrap();
    }
}

#[test]
fn two_handles_cannot_consume_one_absence_twice() {
    let file = Fixture::new();
    let mut writer = file.open().unwrap();
    let mut life = first(&mut writer, Some((1000, 840))).life;
    life.away = true;
    writer.save_life(65, 0, &life).unwrap();
    let mut stale = file.open().unwrap();
    let mut awake = life;
    awake.away = false;
    awake.last_seen_ms += 1_800_000;
    awake.energy += 10;
    writer.save_life(65, 0, &awake).unwrap();
    assert!(stale.save_life(65, 0, &awake).is_err());
    assert!(stale.save_life(65, 0, &life).is_err());
    assert_eq!(stale.load_with_life().unwrap().unwrap().1, awake);
    // A read alone cannot claim the winning writer's revision.
    assert!(stale.save_life(65, 0, &awake).is_err());
    let mut fresh = file.open().unwrap();
    awake.rng_state = 0;
    fresh.save_life(65, 0, &awake).unwrap();
    assert_eq!(writer.load_with_life().unwrap().unwrap().1, awake);
}

#[test]
fn an_open_session_cannot_overwrite_a_different_file_version() {
    let file = Fixture::adopted();
    let mut store = file.open().unwrap();
    let (_, life) = store.load_with_life().unwrap().unwrap();
    file.connect()
        .pragma_update(None, "user_version", 6)
        .unwrap();
    let original = std::fs::read(&file.0).unwrap();
    assert!(store.save_life(76, 8, &life).is_err());
    assert!(store.load_with_life().is_err());
    assert_eq!(store.try_rename("新名字"), Err(StoreError::Version));
    assert_eq!(
        store.try_set_preferences(Preferences {
            paused: false,
            reduced: false,
            size: 96
        }),
        Err(StoreError::Version)
    );
    assert!(std::fs::read(&file.0).unwrap() == original);
}

#[test]
fn a_blocked_commit_rolls_back_both_tables_and_keeps_the_retry_baseline() {
    let file = Fixture::adopted();
    let mut store = file.open().unwrap();
    let (profile, life) = store.load_with_life().unwrap().unwrap();
    let reward = LifeRecord {
        rng_state: !life.rng_state,
        intents: intents::example(),
        play_habit: 1,
        reward_left_ms: 5000,
        ..life
    };
    let reader = file.connect();
    reader.execute_batch("BEGIN; SELECT * FROM pet;").unwrap();
    let error = store.save_life(70, 1, &reward).unwrap_err();
    assert_eq!(error.sqlite_error_code(), Some(ErrorCode::DatabaseBusy));
    assert!(store.db.is_autocommit());
    reader.execute_batch("ROLLBACK").unwrap();
    assert_eq!(store.load_with_life().unwrap(), Some((profile, life)));
    assert_eq!(file.open().unwrap().expected.unwrap().life_rev, 0);
    store.save_life(70, 1, &reward).unwrap();
    store.save_life(70, 1, &reward).unwrap();
    assert_eq!(file.open().unwrap().expected.unwrap().life_rev, 1);
    let (p, saved) = file.open().unwrap().load_with_life().unwrap().unwrap();
    assert_eq!((p.mood, p.habit, saved), (70, 1, reward));
}

#[test]
fn failed_secondary_writes_roll_back_adoption_and_reward() {
    let file = Fixture::new();
    let mut store = file.open().unwrap();
    // TEMP triggers on this test connection inject faults after the primary
    // row write, without relaxing the production schema validation.
    store
        .db
        .execute_batch(
            "CREATE TEMP TRIGGER fail BEFORE INSERT ON pet_life BEGIN SELECT RAISE(IGNORE); END;",
        )
        .unwrap();
    assert!(
        store
            .change(0, &stamp(), Change::First("玉兔"), None, None)
            .is_err()
    );
    assert_eq!(store.load_with_life().unwrap(), None);
    store.db.execute_batch("DROP TRIGGER fail").unwrap();
    let initial = first(&mut store, None);
    store.db.execute_batch("CREATE TEMP TRIGGER fail BEFORE UPDATE ON pet_life BEGIN SELECT RAISE(ABORT,'test'); END;").unwrap();
    let reward = LifeRecord {
        play_habit: 1,
        reward_left_ms: 5000,
        ..initial.life
    };
    assert!(store.save_life(70, 1, &reward).is_err());
    assert_eq!(
        store.load_with_life().unwrap(),
        Some((initial.profile, initial.life))
    );
    store.db.execute_batch("DROP TRIGGER fail").unwrap();
    store.save_life(70, 1, &reward).unwrap();
}

#[test]
fn invalid_writes_cannot_move_the_clock_back_or_commit_partial_rewards() {
    let file = Fixture::new();
    let mut store = file.open().unwrap();
    for clock in [
        (999, 0),
        (253_402_300_800_000, 0),
        (1000, -721),
        (1000, 841),
    ] {
        assert!(
            store
                .change(0, &stamp(), Change::First("玉兔"), Some(clock), None)
                .is_err()
        );
        assert_eq!(store.load_with_life().unwrap(), None);
    }
    let Snapshot {
        profile, mut life, ..
    } = first(&mut store, Some((1000, 0)));
    life.days = 4_000_000;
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
            last_seen_ms: 0,
            ..life
        },
        LifeRecord {
            reward_left_ms: 5001,
            ..life
        },
        LifeRecord {
            play_habit: 1,
            ..life
        },
    ] {
        assert!(store.save_life(70, 0, &record).is_err());
    }
    assert!(store.save_life(101, 1, &life).is_err());
    assert!(store.save_life(70, 21, &life).is_err());
    assert_eq!(store.load_with_life().unwrap(), Some((profile, life)));
}
