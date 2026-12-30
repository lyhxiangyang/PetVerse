use super::*;

#[test]
fn both_actors_play_once_and_finish_without_contact_or_hover() {
    for (data, lift, pop) in [(BUNDLED, 1250, 1000), (QINGYA, 1130, 1100)] {
        for size in [96, 104] {
            let (_file, h) = start(data, size, RHYTHM);
            scene(&h, 2, &[]);
            h.command(14);
            let demo = state(&h);
            assert_eq!(demo.left_ms, 1120);
            let mut t = 0;
            for (at, n) in [(0, 1), (419, 1), (420, 2), (959, 2), (960, 3), (1119, 3)] {
                let f = h.step(at - t);
                t = at;
                assert_eq!((f.event, f.zone_set), (1510 + n, 0));
                assert_eq!(
                    f.flags & (HOVER_PENDING | HOVER_GREETING | INVITING | HOVER_ELIGIBLE),
                    0
                );
                assert_eq!(state(&h).count, n);
                assert_eq!(
                    call(&h, demo.token, PRESS, 500, Some(&f), 0.5, 0.5),
                    Err(REJECTED)
                );
                if at == 420 {
                    h.command(15);
                    scene(&h, 1, &[]);
                    h.command(14);
                    scene(&h, 2, &[]);
                }
            }
            let f = h.step(1);
            assert_eq!(f.event, 1000);
            assert!((1..=50).contains(&f.base.next_ms));
            let offer = state(&h);
            assert_ne!(offer.token, demo.token);
            assert_eq!(
                (offer.phase, offer.left_ms, offer.count),
                (PHASE_RHYTHM_OFFER, 4500, 0)
            );
            let last = h.step(4499);
            assert_eq!((last.event, last.base.next_ms), (1000, 1));
            assert_eq!(h.step(1).event, 1000);
            assert_eq!(state(&h).phase, 0);
            assert_eq!(h.life().play_habit, 0);
            assert_eq!(
                call(&h, offer.token, PRESS, 500, Some(&last), 0.5, 0.5),
                Err(REJECTED)
            );
            assert_eq!(h.probe(&last, 0.5, 0.5), 0);
            for (help, phase, event, duration) in [
                (true, PHASE_BUBBLE_LIFT, 1901, lift),
                (false, PHASE_BUBBLE_POP, 1902, pop),
            ] {
                let (_file, h) = start(data, size, BUBBLE);
                let old = state(&h);
                scene(&h, 2, &[]);
                h.command(14);
                let f = h.step(3999);
                assert_eq!((f.event, f.base.next_ms), (1000, 1));
                if help {
                    // An ordinary touch on the displayed face may help, too.
                    let p = call(&h, old.token, PRESS, 200, Some(&f), 0.5, 0.42).unwrap();
                    h.step(201);
                    assert_eq!(h.commit(p.ticket), 0);
                } else {
                    h.step(1);
                }
                assert_eq!(
                    call(&h, old.token, PRESS, 200, Some(&f), 0.5, 0.42),
                    Err(REJECTED)
                );
                assert_eq!((state(&h).phase, state(&h).left_ms), (phase, duration));
                let result = h.step(duration - 1);
                assert_eq!((result.event, result.zone_set), (event, 0));
                assert_eq!(h.step(1).event, 1000);
                assert_eq!(state(&h).phase, 0);
                assert_eq!(h.life().play_habit, u32::from(help));
                assert_eq!(h.life().mood, 65 + 5 * u32::from(help));
            }
        }
    }
}

#[test]
fn soft_busy_preserves_each_phase_and_explicit_cancel_ends_only_the_current_round() {
    for phase in PHASE_BUBBLE_OFFER..=PHASE_RHYTHM_REPLY {
        let game = if phase <= PHASE_BUBBLE_POP {
            BUBBLE
        } else {
            RHYTHM
        };
        let (_file, h) = start(BUNDLED, 96, game);
        if game == RHYTHM && phase != PHASE_RHYTHM_DEMO {
            h.step(1120);
        }
        let mut pending = None;
        match phase {
            PHASE_BUBBLE_HELD | PHASE_RHYTHM_HELD => pending = Some(press(&h, 500)),
            PHASE_BUBBLE_POP => {
                h.step(4000);
            }
            PHASE_BUBBLE_LIFT | PHASE_RHYTHM_LISTEN | PHASE_RHYTHM_REPLY => {
                let ticket = press(&h, 500);
                h.step(500);
                assert_eq!(h.commit(ticket), 0);
                if phase == PHASE_RHYTHM_REPLY {
                    for _ in 0..3 {
                        assert_eq!(beat(&h, 150, 100), 0);
                    }
                    h.step(300);
                }
            }
            _ => (),
        }
        let before = state(&h);
        assert_eq!(before.phase, phase);
        for _ in 0..2 {
            scene(&h, 2, &[]);
            h.command(14);
            let f = h.step(25);
            assert_eq!(f.flags & (INVITING | HOVER_PENDING | HOVER_GREETING), 0);
            h.command(15);
            scene(&h, 1, &[]);
        }
        assert_eq!(
            state(&h),
            PvCompanionState {
                left_ms: before.left_ms - 50,
                ..before
            }
        );
        let original = h.step(0);
        cancel(&h);
        if let Some(ticket) = pending {
            assert_eq!(h.commit(ticket), REJECTED);
            assert_eq!(h.probe(&original, 0.5, 0.42), 0);
        } else if matches!(
            phase,
            PHASE_BUBBLE_LIFT | PHASE_BUBBLE_POP | PHASE_RHYTHM_REPLY
        ) {
            assert_eq!(original.zone_set, 0);
            let pat = h.probe(&original, 0.5, 0.42);
            assert_eq!(h.probe(&original, 0.5, 0.42), 0);
            assert!(h.commit(pat) >= 0);
            assert_eq!(h.step(0).event, 1013);
        }
        assert_eq!(
            h.life().play_habit,
            u32::from(matches!(phase, PHASE_BUBBLE_LIFT | PHASE_RHYTHM_REPLY))
        );
        assert_eq!(state(&h).phase, PHASE_IDLE);
    }
}

#[test]
fn held_deadline_spans_valid_debt_and_never_awards_a_missing_or_late_up() {
    for arg in [1, 200, 500, 900, 2000] {
        for game in [BUBBLE, RHYTHM] {
            let (_file, h) = offer(QINGYA, 104, game);
            h.step(state(&h).left_ms - 101);
            let ticket = press(&h, arg);
            let held = state(&h);
            assert_eq!(held.left_ms, 750 + arg);
            assert_eq!(
                held.phase,
                if game == BUBBLE {
                    PHASE_BUBBLE_HELD
                } else {
                    PHASE_RHYTHM_HELD
                }
            );
            scene(&h, 2, &[]);
            h.command(14);
            h.step(100);
            h.step(600);
            h.step(arg);
            assert_eq!(state(&h).left_ms, 50);
            h.step(49);
            assert_eq!(state(&h).left_ms, 1);
            assert_eq!(h.step(1).event, 1000);
            assert_eq!(state(&h).phase, PHASE_IDLE);
            assert_eq!(h.commit(ticket), REJECTED);
            assert_eq!(h.life().play_habit, 0);
        }
    }
    for elapsed in [0, 200, 601, 899] {
        let (_file, h) = offer(BUNDLED, 96, BUBBLE);
        let ticket = press(&h, 500);
        h.step(elapsed);
        unsafe { api::pv_cancel_touch(h.0, ticket) };
        assert_eq!(state(&h).phase, PHASE_IDLE);
        assert_eq!(h.commit(ticket), REJECTED);
        assert_eq!(h.life().play_habit, 0);
        if elapsed == 601 {
            h.drag(300., 300.);
            assert_ne!(h.step(0).flags & HELD, 0);
        }
    }
}

#[test]
fn real_release_time_includes_held_milliseconds_and_short_taps_never_extend_a_lease() {
    for (at, hold, expected) in [(2999, 0, 0), (2999, 1, REJECTED), (1400, 1600, REJECTED)] {
        let (_file, h) = listen();
        assert_eq!(beat(&h, at, hold), expected);
        assert_eq!(state(&h).count, u32::from(expected == 0));
        if expected == REJECTED {
            assert_eq!(state(&h).phase, 0);
        }
    }
    for (at, hold, count) in [
        (0, 179, 1),
        (179, 1, 2),
        (1400, 100, 2),
        (1400, 101, 0),
        (1400, 500, 0),
    ] {
        let (_file, h) = listen();
        assert_eq!(beat(&h, 0, 0), 0);
        let first = state(&h);
        assert_eq!(first.left_ms, 1501);
        assert_eq!(beat(&h, at, hold), if count == 0 { REJECTED } else { 0 });
        let next = state(&h);
        assert_eq!(next.count, count);
        if count == 1 {
            assert_eq!((next.token, next.left_ms), (first.token, 1322));
            assert_eq!(beat(&h, 0, 1), 0);
            assert_eq!(state(&h).count, 2);
        } else if count == 2 {
            assert_ne!(first.token, next.token);
            assert_eq!(next.left_ms, 1501);
        } else {
            assert_eq!(next.phase, 0);
        }
        assert_eq!(h.life().play_habit, 0);
        h.step(1501);
        assert_eq!(state(&h).phase, 0);
    }
}

#[test]
fn identical_releases_replay_the_same_three_beats_and_reward_exactly_once() {
    for holds in [[30, 40, 60], [90, 100, 120], [240, 300, 320]] {
        let (_file, h) = listen();
        scene(&h, 2, &[]);
        h.command(14);
        for (i, gap) in [240, 300, 320].into_iter().enumerate() {
            let old = state(&h);
            assert_eq!(beat(&h, gap - holds[i], holds[i]), 0);
            let next = state(&h);
            assert_ne!(next.token, old.token);
            assert_eq!(call(&h, old.token, CANCEL, 0, None, 0., 0.), Err(REJECTED));
            assert_eq!(h.life().play_habit, u32::from(i == 2));
            if i < 2 {
                assert_eq!(next.count, i as u32 + 1);
            }
        }
        assert_eq!(h.life().reward_left_ms, 5000);
        let reply = state(&h);
        assert_eq!((reply.phase, reply.left_ms), (PHASE_RHYTHM_REPLY, 1100));
        let mut t = 0;
        for (at, event, n) in [
            (299, 1000, 0),
            (300, 1511, 1),
            (599, 1511, 1),
            (600, 1512, 2),
            (919, 1512, 2),
            (920, 1513, 3),
            (1099, 1513, 3),
        ] {
            let f = h.step(at - t);
            t = at;
            assert_eq!((f.event, state(&h).count), (event, n));
            assert_eq!(state(&h).token, reply.token);
            assert_eq!(f.flags & (HOVER_PENDING | HOVER_GREETING | INVITING), 0);
            if at % 10 == 9 {
                assert_eq!(f.base.next_ms, 1);
            }
        }
        h.step(1);
        assert_eq!(state(&h).phase, 0);
        assert_eq!((h.life().play_habit, h.life().reward_left_ms), (1, 3900));
        println!(
            "down lengths {holds:?}, release times [240, 540, 860], replies [1160, 1460, 1780]"
        );
    }
}

#[test]
fn ring_checks_final_flip_radius_and_cancelling_a_beat_does_not_extend_it() {
    for data in [BUNDLED, QINGYA] {
        for size in [96, 104] {
            for (seed, face) in [(4, 1), (8, 0)] {
                let (_file, h) = enrolled(data, seed, size, RHYTHM);
                seek(&h, &[], 300_000, |_| state(&h).phase == PHASE_RHYTHM_OFFER).unwrap();
                let ticket = press(&h, 900);
                h.step(900);
                assert_eq!(h.commit(ticket), 0);
                let f = h.step(0);
                assert_eq!(f.base.facing_left, face);
                let center = if face == 0 { 0.55 } else { 0.45 };
                let inside = center + 10. / f.base.size;
                let old = state(&h);
                for (arg, x, error) in [(1, inside, INVALID), (0, inside + 1e-6, REJECTED)] {
                    assert_eq!(
                        call(&h, old.token, PRESS, arg, Some(&f), x, 0.72),
                        Err(error)
                    );
                    assert_eq!(state(&h), old);
                }
                let p = call(&h, old.token, PRESS, 0, Some(&f), inside, 0.72).unwrap();
                assert_eq!(p.token, old.token);
                h.step(999);
                unsafe { api::pv_cancel_touch(h.0, p.ticket) };
                assert_eq!(h.commit(p.ticket), REJECTED);
                assert_eq!(state(&h).left_ms, 2001);
                assert_eq!(state(&h).count, 0);
                assert_eq!(beat(&h, 0, 2000), 0);
                assert_eq!(state(&h).count, 1);
            }
        }
    }
}
