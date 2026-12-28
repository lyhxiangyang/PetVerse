use super::*;
use std::path::PathBuf;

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
