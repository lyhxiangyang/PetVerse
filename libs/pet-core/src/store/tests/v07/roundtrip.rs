//! Standalone crate root for run.sh. Only the temporary test directory
//! contains the old C program and this synthetic database.
mod store;

use rusqlite::Connection;
use std::process::Command;
use store::{ProactiveRecord, Store};

const DB: &str = "月兔.sqlite3";
const START: i64 = 1_704_067_200_000;
const HOUR: i64 = 3_600_000;

fn legacy(visit: u32) {
    let status = Command::new("./legacy")
        .args([DB, &visit.to_string()])
        .status()
        .unwrap();
    assert!(status.success(), "0.7.0 visit {visit} failed");
}

fn current(op: &str) {
    let bytes = std::fs::read(DB).unwrap();
    let status = Command::new("./current").args([DB, op]).status().unwrap();
    assert!(status.success(), "0.8.0 {op} failed");
    if op == "preview" {
        assert!(std::fs::read(DB).unwrap() == bytes);
    }
}

fn identity() -> (String, i64, i64) {
    Connection::open(DB)
        .unwrap()
        .query_one(
            "SELECT pet.pet_id,seed,adopted_at FROM pet
         JOIN pet_life USING(pet_id), pragma_user_version
         WHERE user_version=2 AND pet_life.version=1
           AND (SELECT ncol FROM pragma_table_list('pet'))=10
           AND (SELECT ncol FROM pragma_table_list('pet_life'))=14",
            [],
            |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)),
        )
        .unwrap()
}

#[test]
fn real_v07_adoption_then_three_round_trips() {
    assert!(!std::path::Path::new(DB).exists());
    legacy(0);
    current("preview");
    let id = identity();
    assert_eq!(id.2, START / 1000);
    let mut store = Store::open(DB).unwrap();
    assert!(store.adopt("另一只").is_err());
    let (p, mut life) = store.load_with_life().unwrap().unwrap();
    assert_eq!((p.name.as_str(), p.mood, p.habit), ("月兔", 70, 1));
    assert!(life.away);
    assert_eq!(store.load_proactive().unwrap(), ProactiveRecord::default());
    assert!(store.rename("星兔"));
    let mut record = ProactiveRecord {
        options: 15,
        missed: 2,
        last_shown_ms: START + 25 * HOUR,
        last_night_day: Some(START / 86_400_000),
        ..Default::default()
    };
    for (line, topic, hours) in [(13, 2, 13), (19, 3, 24), (7, 1, 25)] {
        record.line_ms[line - 1] = START + hours * HOUR;
        record.topic_ms[topic] = START + hours * HOUR;
    }
    record.revision = store.save_proactive(&record).unwrap();
    life.days = 2;
    life.last_seen_ms = record.last_shown_ms;
    life.reward_left_ms = 0;
    store.save_life(p.mood, p.habit, &life).unwrap();
    drop(store);

    for (visit, name, size) in [(1, "小月", 104), (2, "月芽", 96)] {
        legacy(visit);
        current("preview");
        assert_eq!(identity(), id);
        let mut store = Store::open(DB).unwrap();
        let (p, saved) = store.load_with_life().unwrap().unwrap();
        assert_eq!(p.name, name);
        assert_eq!((p.prefs.size, p.prefs.reduced), (size, visit == 1));
        assert_eq!((p.mood, p.habit), (70 + 5 * visit, 1 + visit));
        assert_eq!(
            (saved.days, saved.reward_left_ms, saved.away),
            (2, 5000, true)
        );
        assert_eq!(
            saved.last_seen_ms,
            record.last_shown_ms + i64::from(visit) * 10_000
        );
        assert_eq!(store.load_proactive().unwrap(), record);
        store.check_proactive(record.revision).unwrap();
        assert_eq!(record.revision, i64::from(visit));
        if visit == 1 {
            current("revoke");
            record.options = 0;
            record.revision += 1;
            assert_eq!(store.load_proactive().unwrap(), record);
        }
    }

    current("night");
    let night = Store::open(DB).unwrap().load_proactive().unwrap();
    let shown = START + 37 * HOUR + 180_000;
    assert_eq!((night.options, night.revision, night.missed), (7, 4, 2));
    assert_eq!(night.last_shown_ms, shown);
    assert_eq!(night.topic_ms[2], shown);
    assert_eq!(night.last_night_day, Some(START / 86_400_000 + 1));
    assert_eq!(
        night.line_ms[12..18]
            .iter()
            .filter(|&&t| t == shown)
            .count(),
        1
    );
    legacy(3);
    current("preview");
    assert_eq!(identity(), id);
    let restored = Store::open(DB).unwrap();
    assert_eq!(restored.load_proactive().unwrap(), night);
    let pet = restored.load().unwrap().unwrap();
    assert_eq!((pet.mood, pet.habit), (85, 4));
}
