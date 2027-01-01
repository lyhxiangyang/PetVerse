use super::*;

#[test]
fn all_slots_are_bounded_little_endian_and_survive_revocation_and_clock_limits() {
    const MAX: i64 = 253_402_300_799_999;
    let file = Fixture::adopted();
    let mut store = file.open().unwrap();
    let mut record = ProactiveRecord {
        line_ms: std::array::from_fn(|n| MAX - 63 + n as i64),
        topic_ms: std::array::from_fn(|n| MAX - 6 + n as i64),
        last_night_day: Some(MAX / 86_400_000),
        last_shown_ms: MAX,
        missed: 2,
        ..Default::default()
    };
    for options in [1, 3, 5, 7, 9, 11, 13, 15, 0] {
        record.options = options;
        record.revision = store.save_proactive(&record).unwrap();
        assert_eq!(file.open().unwrap().load_proactive().unwrap(), record);
    }
    let (lines, topics): (Vec<u8>, Vec<u8>) = file
        .connect()
        .query_one("SELECT line_ms,topic_ms FROM pet_proactive", [], |r| {
            Ok((r.get(0)?, r.get(1)?))
        })
        .unwrap();
    assert_eq!(lines.len(), 512);
    assert_eq!(topics.len(), 56);
    assert_eq!(&lines[..8], &(MAX - 63).to_le_bytes());
    assert_eq!(&lines[504..], &MAX.to_le_bytes());
    assert_eq!(&topics[16..24], &(MAX - 4).to_le_bytes());
    file.connect().execute_batch("VACUUM").unwrap();
    assert_eq!(file.open().unwrap().load_proactive().unwrap(), record);
}

#[test]
fn invalid_candidates_cannot_reset_cooldowns_or_overwrite_any_field() {
    let file = Fixture::adopted();
    let mut store = file.open().unwrap();
    for options in [2, 4, 6, 8, 10, 12, 14, 16, 17, u32::MAX] {
        let invalid = ProactiveRecord {
            options,
            ..Default::default()
        };
        assert!(store.save_proactive(&invalid).is_err());
    }
    assert_eq!(store.load_proactive().unwrap(), ProactiveRecord::default());
    assert_eq!(store.save_proactive(&recorded(0)).unwrap(), 1);
    let last = recorded(1);
    let mut older = last.clone();
    older.line_ms[63] -= 1;
    older.topic_ms[6] -= 1;
    older.last_shown_ms -= 1;
    let mut forgotten_line = last.clone();
    forgotten_line.line_ms[12] = 0;
    let mut forgotten_topic = last.clone();
    forgotten_topic.topic_ms[2] = 0;
    forgotten_topic.last_night_day = None;
    for invalid in [
        older,
        forgotten_line,
        forgotten_topic,
        ProactiveRecord {
            missed: 3,
            ..last.clone()
        },
        ProactiveRecord {
            missed: 1,
            revision: 1,
            ..Default::default()
        },
        ProactiveRecord {
            revision: i64::MAX,
            ..last.clone()
        },
    ] {
        assert!(store.save_proactive(&invalid).is_err());
        assert!(store.db.is_autocommit());
        assert_eq!(store.load_proactive().unwrap(), last);
    }
}

#[track_caller]
fn rejected(store: &mut Store, file: &Fixture, case: &str) {
    let bytes = std::fs::read(&file.0).unwrap();
    assert!(store.load_proactive().is_err(), "loaded {case}");
    for revision in [0, 1] {
        assert!(store.check_proactive(revision).is_err(), "verified {case}");
        assert!(
            store.save_proactive(&recorded(revision)).is_err(),
            "wrote {case}"
        );
    }
    assert!(store.db.is_autocommit());
    assert!(std::fs::read(&file.0).unwrap() == bytes, "altered {case}");
}

#[track_caller]
fn reject_extension(sql: &str) {
    let file = Fixture::adopted();
    let mut store = file.open().unwrap();
    let base = store.load_with_life().unwrap();
    assert_eq!(store.save_proactive(&recorded(0)).unwrap(), 1);
    file.connect()
        .execute_batch(&format!("PRAGMA foreign_keys=OFF;{sql}"))
        .unwrap();
    rejected(&mut store, &file, sql);
    let mut restarted = file.open().unwrap();
    rejected(&mut restarted, &file, sql);
    assert_eq!(restarted.load_with_life().unwrap(), base);
    restarted.try_rename("月兔").unwrap();
    let (_, life) = base.unwrap();
    restarted.save_life(76, 8, &life).unwrap();
    let profile = file.open().unwrap().load_with_life().unwrap().unwrap().0;
    assert_eq!((profile.name.as_str(), profile.habit), ("月兔", 8));
}

#[test]
fn unknown_layouts_or_orphans_only_disable_the_extension() {
    for sql in [
        "ALTER TABLE pet_proactive ADD COLUMN future TEXT; DELETE FROM pet_proactive",
        "ALTER TABLE pet_proactive DROP COLUMN last_night_day",
        "ALTER TABLE pet_proactive RENAME COLUMN options TO future",
        "ALTER TABLE pet_proactive RENAME TO old;
         CREATE VIEW PET_PROACTIVE AS SELECT * FROM old",
        "ALTER TABLE pet_proactive RENAME TO old;
         CREATE TABLE pet_proactive AS SELECT * FROM old",
        "DROP TABLE pet_proactive; CREATE TABLE pet_proactive(instance_id TEXT PRIMARY KEY) STRICT",
        "CREATE TRIGGER unexpected AFTER UPDATE ON pet_proactive BEGIN UPDATE pet SET habit=0; END",
        "UPDATE pet_proactive SET instance_id='43215678-1234-4abc-8def-123456789abc'",
        "INSERT INTO pet_proactive SELECT '43215678-1234-4abc-8def-123456789abc',
             version,revision,options,last_shown_ms,missed,line_ms,topic_ms,last_night_day
             FROM pet_proactive",
    ] {
        reject_extension(sql);
    }
}

#[test]
fn even_bypassed_checks_and_bad_fixed_slots_fail_closed() {
    for update in [
        "version=0",
        "version=2",
        "revision=-1",
        "revision=0",
        "options=2",
        "options=8",
        "options=17",
        "options=4294967296",
        "missed=-1",
        "missed=3",
        "last_shown_ms=999",
        "last_shown_ms=253402300800000",
        "last_shown_ms=1699999999999",
        "last_shown_ms=1700000000001",
        "line_ms=zeroblob(511)",
        "line_ms=zeroblob(520)",
        "topic_ms=zeroblob(55)",
        "topic_ms=zeroblob(64)",
        "line_ms=zeroblob(512)",
        "topic_ms=zeroblob(56)",
        "line_ms=cast(x'FFFFFFFFFFFFFFFF' || substr(line_ms,9) AS BLOB)",
        "topic_ms=cast(x'0100000000000000' || substr(topic_ms,9) AS BLOB)",
        "last_night_day=NULL",
        "last_night_day=-2",
        "last_night_day=1",
        "last_shown_ms=0, line_ms=zeroblob(512), topic_ms=zeroblob(56), last_night_day=NULL",
    ] {
        reject_extension(&format!(
            "PRAGMA ignore_check_constraints=ON; UPDATE pet_proactive SET {update}"
        ));
    }
}

#[test]
fn changed_identity_or_file_version_invalidates_an_existing_handle() {
    for sql in [
        "PRAGMA user_version=3",
        "PRAGMA user_version=4",
        "PRAGMA user_version=6",
        "DELETE FROM pet",
        "DELETE FROM pet_life",
        "UPDATE pet SET seed=99",
        "UPDATE pet SET adopted_at=5678",
        "UPDATE pet SET instance_id='43215678-1234-4abc-8def-123456789abc';
         UPDATE pet_life SET instance_id=(SELECT instance_id FROM pet);
         UPDATE pet_proactive SET instance_id=(SELECT instance_id FROM pet)",
    ] {
        let file = Fixture::adopted();
        let mut store = file.open().unwrap();
        store.save_proactive(&recorded(0)).unwrap();
        file.connect()
            .execute_batch(&format!("PRAGMA foreign_keys=OFF;{sql}"))
            .unwrap();
        rejected(&mut store, &file, sql);
    }
}

#[test]
fn revision_exhaustion_cannot_wrap_back_to_a_new_pet() {
    let file = Fixture::adopted();
    let mut store = file.open().unwrap();
    store.save_proactive(&recorded(0)).unwrap();
    file.connect()
        .execute("UPDATE pet_proactive SET revision=?1", [i64::MAX - 1])
        .unwrap();
    assert_eq!(
        store.save_proactive(&recorded(i64::MAX - 1)).unwrap(),
        i64::MAX
    );
    assert!(store.check_proactive(i64::MAX).is_err());
    assert!(store.save_proactive(&recorded(i64::MAX)).is_err());
    assert_eq!(
        file.open().unwrap().load_proactive().unwrap(),
        recorded(i64::MAX)
    );
}
