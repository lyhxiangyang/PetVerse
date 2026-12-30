use super::*;
use crate::{pack, store::life::IntentHistory};

pub(super) fn example() -> IntentHistory {
    IntentHistory {
        recent: [6, 2],
        wait: [0, 1, 23, 24, 25, 255],
        turn: [839, 256, 17, 9, 1, 0],
    }
}

#[test]
fn single_checkpoint_tracks_history_even_when_rng_does_not_change() {
    let file = Fixture::new();
    let pack = pack::bundled().unwrap();
    let open = || Store::open(file.path(), pack.stamp(), Mode::Single).unwrap();
    let (mut writer, _) = open();
    let mut life = first(&mut writer, Some((START, 0))).life;
    assert_eq!(life.intents, IntentHistory::default());
    let (mut stale, _) = open();
    life.intents = example();
    writer.save_life(65, 0, &life).unwrap();
    assert!(stale.save_life(65, 0, &life).is_err());
    drop(writer);
    let (mut current, snapshot) = open();
    assert_eq!(snapshot.unwrap().life, life);
    assert_eq!(current.expected.as_ref().unwrap().life_rev, 1);
    let db = file.connect();
    // A valid external change without a revision bump still conflicts.
    db.execute_batch("UPDATE pet_life SET wait_6=254").unwrap();
    assert!(current.save_life(70, 1, &life).is_err());
    life.intents.wait[5] = 254;
    assert_eq!(open().1.unwrap().life, life);
}

#[test]
fn interrupted_show_and_busy_exit_restore_the_next_play_slot_once() {
    use crate::{PvFrameEx, api, life::pv_life_sync, pv_bounds, pv_close};
    let file = Fixture::new();
    let pack = pack::bundled().unwrap();
    let (mut writer, _) = Store::open(file.path(), pack.stamp(), Mode::Single).unwrap();
    first(&mut writer, Some((START, 0)));
    drop(writer);
    let path = std::ffi::CString::new(file.path()).unwrap();
    let db = file.connect();
    db.execute_batch(
        "UPDATE pet SET seed=-1,habit=14;
         UPDATE pet_life SET rng_state=42,play_habit=3,turn_2=839,wait_2=24,
             recent_1=1,recent_2=2,quiet_left_ms=300350,reward_left_ms=5000",
    )
    .unwrap();
    let open = |clock| unsafe {
        let mut ctx = std::ptr::null_mut();
        assert_eq!(
            api::pv_open_pack_ex(path.as_ptr(), &pack, api::SINGLE, &mut ctx),
            0
        );
        assert_eq!(pv_life_sync(ctx, clock, 0, 0), 0);
        pv_bounds(ctx, 0., 0., 1000., 720.);
        ctx
    };
    let read = || {
        Store::open(file.path(), pack.stamp(), Mode::Single)
            .unwrap()
            .0
            .expected
            .unwrap()
    };
    let ctx = open(START);
    let mut frame = PvFrameEx::default();
    unsafe {
        assert_eq!(api::pv_step_v2(ctx, 3000, &mut frame), 0);
        assert_eq!(frame.event, 1208); // (u64::MAX % 4 + 1 + 839) % 4 = 3
        db.execute_batch("BEGIN IMMEDIATE").unwrap();
        assert_eq!(pv_life_sync(ctx, START + 3000, 0, 8), -9);
        db.execute_batch("ROLLBACK").unwrap();
        let prior = read();
        assert_eq!(prior.life_rev, 0);
        assert_eq!(prior.life.intents.turn[1], 839);
        assert_eq!(prior.life.rng_state, 42);
        for _ in 0..2 {
            assert_eq!(pv_life_sync(ctx, START + 3000, 0, 8), 0);
        }
        pv_close(ctx);
    }
    let saved = read();
    assert_eq!(saved.life_rev, 1);
    assert_eq!(saved.life.intents.turn, [0; 6]);
    assert_eq!(saved.life.intents.wait, [1, 0, 1, 1, 1, 1]);
    assert_eq!(saved.life.intents.recent, [2, 1]);
    assert_ne!(saved.life.rng_state, 42);
    assert_eq!(saved.life.energy, 68);
    assert_eq!(
        (saved.life.quiet_left_ms, saved.life.reward_left_ms),
        (297350, 2000)
    );
    let ctx = open(START + 3000);
    let restored = read();
    assert_eq!(
        restored.life,
        LifeRecord {
            away: false,
            ..saved.life
        }
    );
    assert_eq!(restored.profile, saved.profile);
    unsafe {
        assert_eq!(api::pv_step_v2(ctx, 0, &mut frame), 0);
        assert_eq!(frame.event, 1000);
        let mut elapsed = 0;
        loop {
            let dt = frame.base.next_ms;
            assert!(dt > 0 && elapsed < 600_000);
            assert_eq!(api::pv_step_v2(ctx, dt, &mut frame), 0);
            elapsed += dt;
            if matches!(frame.event, 1202 | 1204 | 1207 | 1208) {
                assert_eq!(frame.event, 1202);
                break;
            }
        }
        assert_eq!(
            pv_life_sync(ctx, START + 3000 + i64::from(elapsed), 0, 8),
            0
        );
        pv_close(ctx);
    }
    assert_eq!(read().life.intents.turn[1], 1);
}

#[test]
fn each_new_column_rejects_both_out_of_range_values_even_with_checks_bypassed() {
    let pack = pack::bundled().unwrap();
    let file = Fixture::new();
    let open = || Store::open(file.path(), pack.stamp(), Mode::Single);
    let (mut store, _) = open().unwrap();
    let original = first(&mut store, Some((START, 0))).life;
    let db = file.connect();
    for (prefix, n, max) in [("recent", 2, 6), ("wait", 6, 255), ("turn", 6, 839)] {
        for i in 1..=n {
            for bad in [-1, max + 1] {
                let sql = format!("UPDATE pet_life SET {prefix}_{i}={bad}");
                assert_eq!(
                    db.execute(&sql, []).unwrap_err().sqlite_error_code(),
                    Some(ErrorCode::ConstraintViolation)
                );
                db.execute_batch(&format!(
                    "PRAGMA ignore_check_constraints=ON; {sql}; PRAGMA ignore_check_constraints=OFF"
                ))
                .unwrap();
                let bytes = std::fs::read(&file.0).unwrap();
                assert_eq!(open().err(), Some(StoreError::Corrupt), "{sql}");
                assert_eq!(Store::local_identity(file.path()), Err(StoreError::Corrupt));
                assert!(store.save_life(70, 1, &original).is_err());
                assert!(bytes == std::fs::read(&file.0).unwrap());
                db.execute_batch(&format!("UPDATE pet_life SET {prefix}_{i}=0"))
                    .unwrap();
            }
        }
    }
    let mut invalid = original;
    invalid.intents.recent[0] = 7;
    assert!(store.save_life(65, 0, &invalid).is_err());
    invalid.intents.recent[0] = 6;
    invalid.intents.turn[5] = 840;
    assert!(store.save_life(65, 0, &invalid).is_err());
    assert_eq!(open().unwrap().1.unwrap().life, original);
}

#[test]
fn local_pack_upgrades_reinterpret_turns_without_storing_variant_indices() {
    use crate::{
        action::Event,
        pack::Pack,
        routine::{Decision, Routine},
    };
    use std::sync::Arc;

    // Authorize synthetic older manifests only in the isolated fixture mode.
    // Reopening the resulting file with the real built-in uses LOCAL.
    let file = Fixture::new();
    let mut data: serde_json::Value = serde_json::from_slice(pack::BUNDLED).unwrap();
    let mut prior = None;
    for (version, count) in [("0.0.1", 4), ("0.0.2", 2), ("0.0.3", 0)] {
        data["version"] = version.into();
        let events = data["events"].as_object_mut().unwrap();
        if count == 2 {
            events.remove("idle.roll");
            events.remove("idle.wave");
        }
        if count == 0 {
            events.remove("idle.hop");
            events.remove("idle.play");
        }
        let pack = Arc::new(Pack::parse(&serde_json::to_vec(&data).unwrap()).unwrap());
        let (mut store, loaded) = file.open_pack(pack.stamp()).unwrap();
        let Snapshot {
            profile, mut life, ..
        } = loaded.unwrap_or_else(|| first(&mut store, Some((START, 0))));
        if let Some(saved) = prior {
            assert_eq!(life, saved);
        } else {
            life.intents.turn[1] = 838;
        }
        life.intents.wait[1] = 255;
        let turn = life.intents.turn[1];
        let mut routine = Routine::restore(profile.seed, life, pack.clone());
        routine.settle(0, 0);
        let Decision::Show(event, key, _) = routine.decide(3000, &profile) else {
            panic!()
        };
        let play = [
            Event::IdlePlay,
            Event::IdleHop,
            Event::IdleRoll,
            Event::IdleWave,
        ];
        if count > 0 {
            let index = (profile.seed % count + 1 + u64::from(turn)) % count;
            assert_eq!(event, play[index as usize]);
            assert_eq!(key, pack.key(event));
            assert_eq!(routine.life.intents.turn[1], (turn + 1) % 840);
        } else {
            assert!(!play.contains(&event));
            assert_eq!(routine.life.intents.turn[1], turn);
        }
        assert_eq!(routine.life.intents.wait[1], 0);
        store.save_life(65, 0, &routine.life).unwrap();
        prior = Some(routine.life);
    }
    let builtin = pack::bundled().unwrap();
    let (store, restored) = Store::open(file.path(), builtin.stamp(), Mode::Local).unwrap();
    assert_eq!(store.identity().epoch, 4);
    assert_eq!(Some(restored.unwrap().life), prior);
}
