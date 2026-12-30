use super::*;
use serde_json::{Value, json};

fn tiny(game: u32, pat: bool) -> Value {
    let mut v = crate::tests::roam::fictional(false, false);
    if game & BUBBLE != 0 {
        v["schema"] = json!(7);
    }
    let mut add = |name: &str, ms: u32| {
        v["events"][name] = json!(name);
        v["actions"]
            .as_array_mut()
            .unwrap()
            .push(json!({"id":name,"frames":[1,2],"ms":[80,ms-80]}));
    };
    if pat {
        add("touch.pat", 160);
    }
    if game & BUBBLE != 0 {
        add("bubble.lift", 300);
        add("bubble.pop", 300);
    }
    if game & RHYTHM != 0 {
        for part in ["echo.first", "echo.second", "echo.third"] {
            add(part, 160);
        }
    }
    v
}

#[test]
fn ground_only_fixtures_need_no_ledge_walk_zone_idle_show_or_panel() {
    for game in [BUBBLE, RHYTHM] {
        let h = Replay::preview(&tiny(game, true));
        assert_eq!(enable(&h, FIXTURE, 7), game);
        scene(&h, 1, &[]);
        let at = seek(&h, &[], 3_600_000, |f| {
            assert_eq!(f.zone_set, 0);
            assert_eq!(f.flags & (SCENE_DUE | CAN_WALK | CAN_PERFORM), 0);
            matches!(state(&h).phase, PHASE_BUBBLE_OFFER | PHASE_RHYTHM_OFFER)
        })
        .unwrap();
        assert!(at >= 45000);
        let ticket = press(&h, 500);
        h.step(500);
        assert_eq!(h.commit(ticket), 0);
        if game == RHYTHM {
            for _ in 0..3 {
                assert_eq!(beat(&h, 100, 100), 0);
            }
            assert_eq!(state(&h).phase, PHASE_RHYTHM_REPLY);
        } else {
            assert_eq!(state(&h).phase, PHASE_BUBBLE_LIFT);
        }
        h.step(state(&h).left_ms);
        assert_eq!(state(&h).phase, 0);
        assert_eq!(h.life().play_habit, 1);
    }
}

#[test]
fn a_body_press_without_pat_still_vetoes_flight_on_both_extension_limits() {
    let rows = [
        PvWindow {
            left: 551.,
            right: 700.,
            ..PAIR[0]
        },
        PvWindow {
            left: 726.,
            right: 870.,
            ..PAIR[1]
        },
    ];
    for duration in [300, 600] {
        let mut v = crate::tests::roam::fictional(true, false);
        for (name, ms) in [
            ("cross.point", duration),
            ("cross.ready", 420),
            ("cross.air", 300),
            ("cross.land", 350),
        ] {
            v["events"][name] = json!(name);
            v["actions"]
                .as_array_mut()
                .unwrap()
                .push(json!({"id":name,"frames":[8,9],"ms":[80,ms-80]}));
        }
        // PREVIEW assigns its own seed. A willing actor must reach the
        // actual point via an autonomous ascent, never manual placement.
        let h = (0..128)
            .find_map(|_| {
                let h = Replay::preview(&v);
                ledge(&h, 0, l::FIXTURE, &[]).unwrap();
                assert_eq!(enable(&h, FIXTURE, 7), CROSS);
                scene(&h, 1, &[]);
                seek(&h, &rows, 70_000, |f| f.event == 1711).expect("sole neighbor");
                (ledge_state(&h).phase == l::PHASE_POINT).then_some(h)
            })
            .expect("at least one actual preflight");
        let point = ledge_state(&h);
        assert_eq!(point.contact_ms, duration);
        h.step(200);
        ledge(&h, 0, l::SAMPLE, &rows).unwrap();
        let f = h.step(duration - 201);
        assert_eq!(ledge_state(&h).contact_ms, 1);
        assert_eq!((f.event, f.zone_set, f.flags & CAN_PAT), (1711, 0, 0));
        assert_eq!(h.probe(&f, 0.5, 0.42), 0);
        assert_eq!(ledge_state(&h).phase, 0);
        assert_eq!(h.step(1).flags & LEDGE_DUE, 0);
        assert_eq!(ledge(&h, point.token, l::VERIFY, &rows), Err(REJECTED));
    }
}

#[test]
fn c_layout_modes_epoch_and_one_shot_ability_intersection() {
    use std::mem::{offset_of, size_of};
    assert_eq!(pv_companion_api_version(), 1);
    assert_eq!(size_of::<PvCompanionState>(), 32);
    assert_eq!(offset_of!(PvCompanionState, token), 0);
    assert_eq!(offset_of!(PvCompanionState, ticket), 8);
    assert_eq!(offset_of!(PvCompanionState, phase), 16);
    assert_eq!(offset_of!(PvCompanionState, enabled), 20);
    assert_eq!(offset_of!(PvCompanionState, left_ms), 24);
    assert_eq!(offset_of!(PvCompanionState, count), 28);
    let local = Replay::local();
    let preview = Replay::preview(&tiny(RHYTHM, true));
    let (_file, single) = seeded(BUNDLED, 4, 96);
    let empty = Replay(
        TestPack::new(BUNDLED)
            .open(c":memory:", api::PREVIEW)
            .unwrap(),
    );
    for (h, op) in [
        (&empty, FIXTURE),
        (&preview, ENABLE),
        (&single, FIXTURE),
        (&local, FIXTURE),
        (&local, ENABLE),
    ] {
        assert_eq!(state(h), Default::default());
        assert_eq!(call(h, 0, op, 7, None, 0., 0.), Err(REJECTED));
    }
    let f = single.step(0);
    for (token, op, arg, frame, u) in [
        (0, 6, 0, None, 0.),
        (0, ENABLE, 8, None, 0.),
        (1, ENABLE, 1, None, 0.),
        (0, STATE, 1, None, 0.),
        (1, STATE, 0, None, 0.),
        (0, STATE, 0, Some(&f), 0.),
        (0, STATE, 0, None, f64::NAN),
        (0, CANCEL, 0, None, 0.),
        (1, CANCEL, 1, None, 0.),
        (1, PRESS, 1, None, 0.),
        (1, PRESS, 1, Some(&f), f64::INFINITY),
        (1, PRESS, 1, Some(&f), 1.),
    ] {
        assert_eq!(call(&single, token, op, arg, frame, u, 0.), Err(INVALID));
    }
    let mut out = PvCompanionState {
        phase: 99,
        ..Default::default()
    };
    unsafe {
        assert_eq!(
            pv_companion(
                single.0,
                epoch(single.0) + 1,
                0,
                ENABLE,
                7,
                ptr::null(),
                0.,
                0.,
                &mut out
            ),
            api::STALE
        );
        assert_eq!(out, Default::default());
        assert_eq!(
            pv_companion(
                single.0,
                epoch(single.0),
                0,
                ENABLE,
                7,
                ptr::null(),
                0.,
                0.,
                ptr::null_mut()
            ),
            INVALID
        );
    }
    assert_eq!(state(&single), Default::default());
    assert_eq!(enable(&single, ENABLE, 7), 6);
    ledge(&single, 0, l::ENABLE, &[]).unwrap();
    assert_eq!(call(&single, 0, ENABLE, 7, None, 0., 0.), Err(REJECTED));
    assert_eq!(state(&single).enabled, 6);
    assert_eq!(single.step(0), f);
    for (game, pat, mask, actual) in [
        (0, true, 7, 0),
        (6, false, 7, 0),
        (6, true, 0, 0),
        (6, true, 1, 0),
        (4, true, 2, 0),
        (2, true, 4, 0),
    ] {
        let h = Replay::preview(&tiny(game, pat));
        assert_eq!(enable(&h, FIXTURE, mask), actual);
        scene(&h, 1, &[]);
        assert_eq!(h.step(300_000).base.next_ms, 0);
        assert_eq!(state(&h), Default::default());
        assert_eq!(call(&h, 0, FIXTURE, 7, None, 0., 0.), Err(REJECTED));
    }
    let mut v = tiny(6, true);
    let echo = v["events"]
        .as_object_mut()
        .unwrap()
        .remove("echo.second")
        .unwrap();
    v["defaults"] = json!({"echo.second":echo});
    let h = Replay::preview(&v);
    assert_eq!(enable(&h, FIXTURE, 7), BUBBLE);
}

#[test]
fn original_frame_and_shared_ticket_pool_cannot_be_used_to_upgrade_or_repeat_a_press() {
    let (_file, h) = start(BUNDLED, 96, BUBBLE);
    let offer = state(&h);
    let f = h.step(0);
    let join = |token, arg, frame: &PvFrameEx| call(&h, token, PRESS, arg, Some(frame), 0.5, 0.42);
    for arg in [0, 2001, u32::MAX] {
        assert_eq!(join(offer.token, arg, &f), Err(INVALID));
    }
    for field in 0..14 {
        let mut bad = f;
        match field {
            0 => bad.input_stamp += 1,
            1 => bad.zone_set += 1,
            2 => bad.event += 1,
            3 => bad.clip += 1,
            4 => bad.physical += 1,
            5 => bad.base.tile += 1,
            6 => bad.base.facing_left ^= 1,
            7 => bad.base.action += 1,
            8 => bad.base.x += 0.01,
            9 => bad.base.y = f64::NAN,
            10 => bad.base.size += 1.,
            11 => bad.flags ^= TAPPABLE,
            12 => bad.reserved = 1,
            _ => bad.base.next_ms += 1,
        }
        assert_eq!(join(offer.token, 500, &bad), Err(REJECTED));
        assert_eq!(state(&h), offer);
    }
    assert_eq!(join(offer.token + 1, 500, &f), Err(REJECTED));
    assert_eq!(h.intent(&f, 2), 0);
    let held = join(offer.token, 500, &f).unwrap();
    assert_ne!(held.ticket, held.token);
    assert_ne!(held.token, offer.token);
    assert_eq!(h.commit(held.token), REJECTED);
    assert_eq!(join(offer.token, 500, &f), Err(REJECTED));
    assert_eq!(
        call(&h, offer.token, CANCEL, 0, None, 0., 0.),
        Err(REJECTED)
    );
    assert_eq!(crate::pet::echo::pv_play_reset(h.0, epoch(h.0)), 0);
    let held_frame = h.step(0);
    assert_eq!(h.probe(&held_frame, 0.5, 0.4), 0);
    assert_eq!(h.intent(&held_frame, 1), 0);
    assert_eq!(state(&h).token, held.token);
    cancel(&h);
    assert_eq!(h.commit(held.ticket), REJECTED);
    assert_eq!(h.life().play_habit, 0);
    let f = h.step(0);
    let a = h.intent(&f, 1);
    let b = h.intent(&f, 1);
    assert_ne!(a, b);
    assert_eq!(h.intent(&f, 1), 0);
    assert_eq!(h.commit(a), 0);
    assert_eq!(h.commit(b), 0);
    assert_eq!(h.life().mood, 65);
}

#[test]
fn interrupted_performances_use_the_one_original_ordinary_response() {
    for at in [0, 500, 1119] {
        for explicit in [false, true] {
            let (_file, h) = start(BUNDLED, 96, RHYTHM);
            let f = h.step(at);
            assert_eq!(f.zone_set, 0);
            if explicit {
                cancel(&h);
            }
            let t = h.probe(&f, 0.5, 0.42);
            assert_eq!(state(&h).phase, 0);
            assert_eq!(h.probe(&f, 0.5, 0.42), 0);
            assert!(h.commit(t) >= 0);
            assert_eq!(h.step(0).event, 1013);
            assert_eq!((h.life().calm_habit, h.life().play_habit), (1, 0));
        }
    }
    for game in [BUBBLE, RHYTHM] {
        let (_file, h) = offer(BUNDLED, 96, game);
        let f = h.step(0);
        let old = state(&h);
        cancel(&h);
        assert_eq!(
            call(&h, old.token, PRESS, 500, Some(&f), 0.5, 0.42),
            Err(REJECTED)
        );
        let t = h.probe(&f, 0.5, 0.42);
        assert_eq!(h.probe(&f, 0.5, 0.42), 0);
        assert_eq!(h.commit(t), 2);
        assert_eq!(h.life().play_habit, 0);
        let (_db, g) = offer(BUNDLED, 96, game);
        let f = g.step(0);
        let t = g.intent(&f, 1);
        assert_eq!(g.commit(t), 0);
        assert_eq!((g.step(0).event, g.life().mood), (1013, 65));
    }
    let (_file, h) = listen();
    let f = h.step(0);
    let t = h.probe(&f, 0.5, 0.42);
    assert_eq!(state(&h).phase, 0);
    assert_eq!(h.commit(t), 2);
    assert_eq!(h.life().play_habit, 0);
}

#[test]
fn hard_interruptions_revoke_held_and_in_progress_beats_without_replaying() {
    for rhythm in [false, true] {
        for event in [0, 5, 8, 9, 11, 13, 20, 21, 22, 24, 28, 36, 40] {
            let (_file, h) = if rhythm {
                listen()
            } else {
                start(BUNDLED, 96, BUBBLE)
            };
            let t = press(&h, if rhythm { 0 } else { 500 });
            let f = h.step(30);
            let old = state(&h);
            match event {
                0 => cancel(&h),
                20 => h.drag(350., 350.),
                21 | 22 | 24 | 28 | 36 => assert_eq!(
                    unsafe { crate::life::pv_life_sync(h.0, super::super::T, 0, event - 20) },
                    0
                ),
                40 => unsafe { crate::pv_bounds(h.0, 0., 0., 1001., 720.) },
                _ => h.command(event),
            }
            assert_eq!(h.commit(t), REJECTED);
            assert_eq!(h.probe(&f, 0.5, 0.42), 0);
            assert_eq!(call(&h, old.token, CANCEL, 0, None, 0., 0.), Err(REJECTED));
            assert_eq!(state(&h).phase, 0);
            assert_eq!(h.life().play_habit, 0);
        }
    }
}

#[test]
fn reward_cooldown_is_shared_with_a_real_pat_and_failed_storage_keeps_the_old_record() {
    use rusqlite::TransactionBehavior;
    for elapsed in [4999, 5000] {
        let (_file, h) = start(BUNDLED, 96, BUBBLE);
        let t = press(&h, 200);
        h.step(200);
        assert_eq!(h.commit(t), 0);
        cancel(&h);
        scene(&h, 2, &[]);
        h.step(elapsed);
        let f = h.step(0);
        let pat = h.probe(&f, 0.5, 0.22);
        assert!(h.commit(pat) >= 0);
        assert_eq!(h.life().play_habit, 1);
        assert_eq!(h.life().calm_habit, u32::from(elapsed == 5000));
    }
    let (file, h) = start(QINGYA, 104, BUBBLE);
    let t = press(&h, 200);
    h.step(200);
    let mut db = file.connect();
    let lock = db
        .transaction_with_behavior(TransactionBehavior::Immediate)
        .unwrap();
    assert_eq!(h.commit(t), 0);
    assert_eq!(state(&h).phase, PHASE_BUBBLE_LIFT);
    assert_eq!(
        (h.life().mood, h.life().play_habit, h.life().reward_left_ms),
        (65, 0, 0)
    );
    lock.rollback().unwrap();
    assert_eq!(h.commit(t), REJECTED);
    assert_eq!(h.life().mood, 65);
}

#[test]
fn restart_restores_only_the_individual_and_earned_habit() {
    use std::ffi::CString;
    let (file, h) = listen();
    for _ in 0..3 {
        assert_eq!(beat(&h, 200, 10), 0);
    }
    let id = super::super::identity(h.0);
    let old = state(&h);
    assert_eq!(old.phase, PHASE_RHYTHM_REPLY);
    let now = super::super::T + 60000;
    assert_eq!(unsafe { crate::life::pv_life_sync(h.0, now, 0, 8) }, 0);
    drop(h);
    let path = CString::new(file.0.to_str().unwrap()).unwrap();
    let g = Replay(TestPack::new(BUNDLED).open(&path, api::SINGLE).unwrap());
    assert_eq!(unsafe { crate::life::pv_life_sync(g.0, now, 0, 0) }, 0);
    assert_eq!(super::super::identity(g.0), id);
    assert_eq!(state(&g), Default::default());
    assert_eq!(call(&g, old.token, CANCEL, 0, None, 0., 0.), Err(REJECTED));
    assert_eq!((g.life().mood, g.life().play_habit), (70, 1));
    g.bounds();
    assert_eq!(enable(&g, ENABLE, 7), 6);
}
