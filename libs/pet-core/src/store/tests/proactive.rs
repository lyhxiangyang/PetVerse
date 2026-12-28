use super::*;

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
