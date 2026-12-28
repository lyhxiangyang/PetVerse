use super::*;

mod validation;

const T: i64 = 1_700_000_000_000;

fn recorded(revision: i64) -> ProactiveRecord {
    let mut record = ProactiveRecord {
        revision,
        options: 7,
        last_shown_ms: T,
        missed: 2,
        last_night_day: Some(-1),
        ..Default::default()
    };
    record.line_ms[12] = 1000;
    record.topic_ms[2] = 1000;
    record.line_ms[63] = T;
    record.topic_ms[6] = T;
    record
}

#[test]
fn verify_is_read_only_and_only_a_committed_snapshot_survives_reopen() {
    let file = Fixture::legacy(2);
    let mut store = file.open().unwrap();
    let before = store.load_with_life().unwrap();
    let original = std::fs::read(&file.0).unwrap();
    assert_eq!(store.load_proactive().unwrap(), ProactiveRecord::default());
    store.check_proactive(0).unwrap();
    assert!(store.db.is_autocommit());
    assert!(std::fs::read(&file.0).unwrap() == original);
    assert!(store.db.prepare("SELECT * FROM pet_proactive").is_err());

    assert_eq!(store.save_proactive(&recorded(0)).unwrap(), 1);
    let shown = std::fs::read(&file.0).unwrap();
    store.check_proactive(1).unwrap();
    assert!(store.check_proactive(0).is_err());
    assert!(store.save_proactive(&recorded(0)).is_err());
    assert!(std::fs::read(&file.0).unwrap() == shown);
    drop(store);

    let store = file.open().unwrap();
    assert_eq!(store.load_proactive().unwrap(), recorded(1));
    assert_eq!(store.load_with_life().unwrap(), before);
}

#[test]
fn adoption_and_legacy_migration_start_off_and_need_an_identity() {
    let file = Fixture::new();
    let mut store = file.open().unwrap();
    let mut empty_handle = file.open().unwrap();
    let off = ProactiveRecord::default();
    assert!(store.load_proactive().is_err());
    assert!(store.check_proactive(0).is_err());
    assert!(store.save_proactive(&recorded(0)).is_err());
    store.adopt_with_life("月兔", Some((T, 480))).unwrap();
    assert!(empty_handle.load_proactive().is_err());
    assert!(empty_handle.check_proactive(0).is_err());
    assert!(empty_handle.save_proactive(&recorded(0)).is_err());
    assert_eq!(store.load_proactive().unwrap(), off);
    assert!(store.db.prepare("SELECT * FROM pet_proactive").is_err());
    let mut on = ProactiveRecord { options: 1, ..off };
    on.revision = store.save_proactive(&on).unwrap();
    assert_eq!(store.load_proactive().unwrap(), on);
    for version in [1, 2] {
        let old = Fixture::legacy(version);
        let mut current = old.open().unwrap();
        assert_eq!(current.load_proactive().unwrap(), off);
        assert_eq!(current.save_proactive(&recorded(0)).unwrap(), 1);
        let db = old.connect();
        let shape: (u32, u32, u32, u32, u32) = db
            .query_one(
                "SELECT user_version,
                 (SELECT ncol FROM pragma_table_list('pet')),
                 (SELECT ncol FROM pragma_table_list('pet_life')),
                 (SELECT ncol FROM pragma_table_list('pet_proactive') WHERE strict=1),
                 (SELECT count(*) FROM pet_proactive WHERE pet_id=?1)
             FROM pragma_user_version",
                [ID],
                |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?, r.get(4)?)),
            )
            .unwrap();
        assert_eq!(shape, (2, 10, 14, 9, 1));
        db.execute("DELETE FROM pet_proactive", []).unwrap();
        assert_eq!(current.load_proactive().unwrap(), off);
        assert!(current.save_proactive(&recorded(1)).is_err());
        assert_eq!(current.save_proactive(&off).unwrap(), 1);
    }
}

fn busy<T: std::fmt::Debug>(result: Result<T>) {
    assert_eq!(
        result.unwrap_err().sqlite_error_code(),
        Some(rusqlite::ErrorCode::DatabaseBusy)
    );
}

#[test]
fn writer_at_verify_or_after_verify_never_reserves_or_counts_a_display() {
    for mode in ["DELETE", "WAL"] {
        let file = Fixture::legacy(2);
        let db = file.connect();
        db.pragma_update(None, "journal_mode", mode).unwrap();
        let mut store = file.open().unwrap();
        let timeout: u32 = store
            .db
            .pragma_query_value(None, "busy_timeout", |r| r.get(0))
            .unwrap();
        assert_eq!(timeout, 0);
        let mut before = ProactiveRecord {
            options: 7,
            ..Default::default()
        };
        before.revision = store.save_proactive(&before).unwrap();
        let changes = store.db.total_changes();
        db.execute_batch("BEGIN IMMEDIATE").unwrap();
        busy(store.check_proactive(1));
        assert_eq!(store.load_proactive().unwrap(), before);
        db.execute_batch("ROLLBACK").unwrap();

        store.check_proactive(1).unwrap();
        db.execute_batch("BEGIN IMMEDIATE").unwrap();
        busy(store.save_proactive(&recorded(1)));
        assert!(store.db.is_autocommit());
        assert_eq!(store.db.total_changes(), changes);
        db.execute_batch("ROLLBACK").unwrap();
        drop(store);
        let mut restarted = file.open().unwrap();
        assert_eq!(restarted.load_proactive().unwrap(), before);
        assert_eq!(restarted.save_proactive(&recorded(1)).unwrap(), 2);
        assert_eq!(restarted.load_proactive().unwrap(), recorded(2));
    }
}

#[test]
fn commit_busy_rolls_back_first_ddl_and_every_field_then_allows_one_retry() {
    let file = Fixture::legacy(2);
    let mut store = file.open().unwrap();
    let db = file.connect();
    let next = recorded(0);
    db.execute_batch("BEGIN; SELECT * FROM pet").unwrap();
    busy(store.save_proactive(&next));
    assert!(store.db.is_autocommit());
    db.execute_batch("ROLLBACK").unwrap();
    assert!(db.prepare("SELECT * FROM pet_proactive").is_err());
    assert_eq!(store.load_proactive().unwrap(), ProactiveRecord::default());

    let before = ProactiveRecord {
        options: 7,
        ..Default::default()
    };
    assert_eq!(store.save_proactive(&before).unwrap(), 1);
    for next in [
        recorded(1),
        ProactiveRecord {
            missed: 0,
            options: 0,
            ..recorded(2)
        },
    ] {
        let committed = store.load_proactive().unwrap();
        store.check_proactive(next.revision).unwrap();
        // The reader arrives between VERIFY and SHOWN. Even a no-op
        // IMMEDIATE commit can require an exclusive lock in DELETE mode.
        db.execute_batch("BEGIN; SELECT * FROM pet_proactive")
            .unwrap();
        busy(store.save_proactive(&next));
        assert!(store.db.is_autocommit());
        db.execute_batch("ROLLBACK").unwrap();
        assert_eq!(file.open().unwrap().load_proactive().unwrap(), committed);
        let revision = store.save_proactive(&next).unwrap();
        assert_eq!(revision, next.revision + 1);
        assert!(store.save_proactive(&next).is_err());
        assert_eq!(
            file.open().unwrap().load_proactive().unwrap(),
            ProactiveRecord { revision, ..next }
        );
    }
}

#[test]
fn simultaneous_handles_cannot_steal_each_others_revision_or_reward_baseline() {
    let file = Fixture::legacy(2);
    let mut first = file.open().unwrap();
    let mut other = file.open().unwrap();
    let (_, life) = first.load_with_life().unwrap().unwrap();
    first.check_proactive(0).unwrap();
    other.check_proactive(0).unwrap();
    assert_eq!(first.save_proactive(&recorded(0)).unwrap(), 1);
    assert!(other.save_proactive(&recorded(0)).is_err());
    first.check_proactive(1).unwrap();
    let mut update = other.load_proactive().unwrap();
    update.missed = 0;
    update.options = 0;
    update.revision = other.save_proactive(&update).unwrap();
    let reward = LifeRecord {
        reward_left_ms: 5000,
        play_habit: 1,
        ..life
    };
    first.save_life(76, 8, &reward).unwrap();
    assert!(first.check_proactive(1).is_err());
    assert!(first.save_proactive(&recorded(1)).is_err());
    assert!(first.rename("星兔"));
    assert!(first.set_preferences(Preferences {
        paused: false,
        reduced: false,
        size: 96
    }));

    // An independent save must neither lose the reward nor let this stale
    // handle falsely claim it in a later life checkpoint.
    assert_eq!(other.load_proactive().unwrap(), update);
    update.options = 9;
    update.revision = other.save_proactive(&update).unwrap();
    assert!(other.save_life(76, 8, &reward).is_err());
    let restarted = file.open().unwrap();
    let (p, saved) = restarted.load_with_life().unwrap().unwrap();
    assert_eq!(saved, reward);
    assert_eq!((p.name.as_str(), p.mood, p.habit), ("星兔", 76, 8));
    assert!(!p.prefs.paused && !p.prefs.reduced && p.prefs.size == 96);
    assert_eq!(restarted.load_proactive().unwrap(), update);
}

#[test]
fn two_profiles_with_identical_names_and_revisions_keep_independent_limits() {
    let one = Fixture::legacy(2);
    let two = Fixture::legacy(2);
    two.connect()
        .execute("UPDATE pet SET pet_id=?1", [OTHER])
        .unwrap();
    let mut a = one.open().unwrap();
    let mut b = two.open().unwrap();
    let muted = ProactiveRecord {
        options: 9,
        ..Default::default()
    };
    assert_eq!(a.save_proactive(&recorded(0)).unwrap(), 1);
    assert_eq!(b.save_proactive(&muted).unwrap(), 1);
    a.check_proactive(1).unwrap();
    b.check_proactive(1).unwrap();
    assert_eq!(
        a.save_proactive(&ProactiveRecord {
            missed: 0,
            ..recorded(1)
        })
        .unwrap(),
        2
    );
    assert_eq!(
        two.open().unwrap().load_proactive().unwrap(),
        ProactiveRecord {
            revision: 1,
            ..muted
        }
    );
    let mut other = b.load_proactive().unwrap();
    other.options = 1;
    assert_eq!(b.save_proactive(&other).unwrap(), 2);
    assert_eq!(
        one.open().unwrap().load_proactive().unwrap(),
        ProactiveRecord {
            missed: 0,
            ..recorded(2)
        }
    );
}
