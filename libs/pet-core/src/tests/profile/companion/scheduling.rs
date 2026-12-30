use super::super::T;
use super::*;
use crate::{life::pv_life_sync, proactive::api::*};

#[test]
fn existing_chain_high_five_or_panel_wins_even_one_millisecond_before_play() {
    use crate::pet::{bubble, chain, echo};
    for (old, remaining) in [(0, 1119), (1, 500), (2, 0), (3, 0)] {
        let (_file, h) = enrolled(BUNDLED, 4, 96, 7);
        assert_eq!(seek(&h, &[], 50_366, |_| state(&h).phase != 0), None);
        let e = epoch(h.0);
        let f = h.step(0);
        assert_eq!((f.event, f.base.facing_left), (1000, 1));
        match old {
            0 => {
                let mut out = chain::PvChainState::default();
                let apply = |token, op, p, q| unsafe { chain::pv_chain(h.0, e, token, op, p, q) };
                assert_eq!(apply(0, chain::ENABLE, ptr::null(), &mut out), 0);
                let t = h.probe(&f, 1. - 65. / 256., 156. / 256.);
                assert_eq!(h.commit(t), 0);
                assert_eq!(h.step(1).event, 1014);
                assert_eq!(state(&h).phase, 0);
                let ready = h.step(999);
                assert_eq!(apply(0, chain::STATE, ptr::null(), &mut out), 0);
                assert_eq!(out.phase, chain::PHASE_READY);
                assert_eq!(apply(out.token, chain::PRESENT, &ready, &mut out), 0);
                assert_eq!(out.phase, chain::PHASE_SHOWN);
                assert_eq!(state(&h).phase, 0);
                let t = h.probe(&ready, out.u, out.v);
                assert_eq!(h.commit(t), 0);
                assert_eq!(h.step(1).base.action, 81);
            }
            1 => {
                h.perform(0);
                assert_eq!(h.step(1).event, 1016);
                assert_eq!(state(&h).phase, 0);
                let f = h.step(416);
                let t = h.probe(&f, 0.5, 0.22);
                assert_eq!(h.commit(t), 0);
                assert_eq!(h.step(0).base.action, 21);
            }
            2 => {
                let mut out = echo::PvEchoState::default();
                let apply = |t, op, q| unsafe { echo::pv_echo(h.0, e, t, op, q) };
                assert_eq!(apply(0, echo::OPEN, &mut out), 0);
                h.step(2000);
                assert_eq!(state(&h).phase, 0);
                assert_eq!(apply(out.token, echo::CLOSE, &mut out), 0);
            }
            _ => {
                let mut out = bubble::PvBubbleState::default();
                let apply = |t, op, q| unsafe { bubble::pv_bubble(h.0, e, t, 0, op, q) };
                assert_eq!(apply(0, bubble::OPEN, &mut out), 0);
                h.step(2000);
                assert_eq!(state(&h).phase, 0);
                assert_eq!(apply(out.token, bubble::CLOSE, &mut out), 0);
            }
        }
        let next = seek(&h, &[], 5000, |_| state(&h).phase != 0);
        println!("old activity {old} first subsequent play after {next:?}");
        // The existing rest() deferral runs from the end of the old
        // reaction. A new opportunity is legal as soon as it expires.
        assert_eq!(next, Some(remaining + 2000));
    }
}

#[test]
fn real_low_energy_and_resting_intervals_allow_no_new_activity() {
    for rows in [&[][..], &PAIR] {
        let (_db, h) = enrolled(BUNDLED, 20, 96, 7);
        let mut low = false;
        let mut resting = false;
        let mut prior = 0;
        seek(&h, rows, 600_000, |_| {
            let life = h.life();
            resting |= life.mind == 2;
            low |= life.energy < 40;
            let current = state(&h).phase;
            if prior == 0 && current != 0 {
                assert!(life.energy >= 40 && life.mind != 2);
            }
            prior = current;
            if ledge_state(&h).phase == l::PHASE_POINT {
                assert!(life.energy >= 45 && life.mind != 2);
            }
            false
        });
        assert!(low && resting);
    }
}

#[test]
fn a_prepared_message_keeps_its_stage_until_release() {
    let (_file, h) = enrolled(BUNDLED, 4, 96, 7);
    assert_eq!(pv_proactive_set(h.0, epoch(h.0), 3), 0);
    h.command(9);
    h.step(180_000);
    h.command(10);
    let at = seek(&h, &PAIR, 70_000, |f| f.event == 1117).unwrap();
    h.step(350);
    for dt in [0, 400, 400, 199] {
        h.step(dt);
        ledge(&h, 0, l::SAMPLE, &PAIR).unwrap();
    }
    assert_eq!(
        unsafe { pv_life_sync(h.0, T + 180_000 + i64::from(at) + 1349, 0, 0) },
        0
    );
    let mut s = PvProactiveState::default();
    let input = PvProactiveInput {
        op: 2,
        gate: 3,
        flags: 1,
        idle: 2,
        ..Default::default()
    };
    assert_eq!(unsafe { pv_proactive_event(h.0, &input, &mut s) }, 0);
    assert_eq!(s.phase, 1);
    let token = s.token;
    h.step(1);
    ledge(&h, 0, l::SAMPLE, &PAIR).unwrap();
    assert_eq!(unsafe { pv_proactive_state(h.0, &mut s) }, 0);
    assert_eq!(s.token, token);
    assert_eq!(ledge_state(&h).phase, 0);
    assert_ne!(h.step(0).event, 1711);
    let dismiss = PvProactiveInput {
        op: 9,
        token,
        ..Default::default()
    };
    assert_eq!(unsafe { pv_proactive_event(h.0, &dismiss, &mut s) }, 0);
    assert_eq!(
        ledge(&h, 0, l::SAMPLE, &PAIR).unwrap().phase,
        l::PHASE_POINT
    );
}

#[test]
fn absent_protocol_and_zero_mask_preserve_the_entire_old_decision_stream() {
    for data in [BUNDLED, QINGYA] {
        let (_a, a) = seeded(data, 4, 96);
        let (_b, b) = enrolled(data, 4, 96, 0);
        ledge(&a, 0, l::ENABLE, &[]).unwrap();
        scene(&a, 1, &[]);
        let mut now = 0;
        while now < 300_000 {
            let mut x = a.step(0);
            let mut y = b.step(0);
            x.input_stamp = 0;
            y.input_stamp = 0;
            assert_eq!(x, y);
            assert_eq!(a.life(), b.life());
            assert_eq!(state(&b), PvCompanionState::default());
            if x.flags & SCENE_DUE != 0 {
                scene(&a, 3, &[]);
                scene(&b, 3, &[]);
                continue;
            }
            if x.flags & LEDGE_DUE != 0 {
                for h in [&a, &b] {
                    let corner = ledge_state(h);
                    assert_eq!(corner.phase, l::PHASE_CORNER);
                    ledge(h, corner.token, l::VERIFY, &[]).unwrap();
                }
                continue;
            }
            let dt = x.base.next_ms.clamp(1, 200);
            a.step(dt);
            b.step(dt);
            now += dt;
        }
    }
}

#[test]
fn active_policy_and_placement_gates_never_queue_a_missed_opportunity() {
    for boundary in 0..8 {
        let (_file, h) = enrolled(BUNDLED, 4, 96, 7);
        match boundary {
            0 => scene(&h, 2, &[]),
            1 => h.command(5),
            2 => h.command(9),
            3 => h.command(11),
            4 => h.drag(310., 610.),
            5 => assert_eq!(unsafe { pv_life_sync(h.0, T, 0, 16) }, 0),
            6 => {
                let t = h.probe(&h.step(0), 0.5, 0.22);
                assert_ne!(t, 0);
            }
            _ => h.release(330., 624., 0., 0.),
        }
        assert_eq!(
            seek(&h, &PAIR, 300_000, |f| {
                assert_eq!(f.flags & (SCENE_DUE | CROSS_AIR), 0);
                state(&h).phase != 0 || ledge_state(&h).phase == l::PHASE_POINT
            }),
            None
        );
        if boundary == 7 {
            assert_eq!(h.life().quiet_left_ms, 350);
            h.step(349);
            assert_eq!(h.life().quiet_left_ms, 1);
            h.step(1);
            assert_eq!(h.life().quiet_left_ms, 0);
            assert_eq!(state(&h).phase, 0);
        }
        assert_eq!(h.life().play_habit, 0);
    }
}

#[test]
fn swapping_seeds_swaps_the_first_game_on_both_packs() {
    for data in [BUNDLED, QINGYA] {
        for (seed, axes, first, phase) in [
            (4, (84, 91), 50_367, PHASE_BUBBLE_OFFER),
            (5, (71, 19), 51_144, PHASE_RHYTHM_DEMO),
        ] {
            let (_db, h) = enrolled(data, seed, 96, 7);
            assert_eq!((h.life().activity, h.life().curiosity), axes);
            assert_eq!(seek(&h, &[], 60_000, |_| state(&h).phase != 0), Some(first));
            assert_eq!(state(&h).phase, phase);
        }
    }
}

#[test]
fn both_games_share_a_cooldown_and_alternate_after_cancel_and_after_ignoring() {
    for data in [BUNDLED, QINGYA] {
        for dismiss in [false, true] {
            let (_db, h) = enrolled(data, 4, 96, 7);
            let mut prior = 0;
            let mut now = 0;
            let mut starts = Vec::new();
            for turn in 0..3 {
                now += seek(&h, &[], 1_800_000, |_| state(&h).phase != 0).unwrap();
                let s = state(&h);
                assert_eq!(
                    s.phase,
                    if turn == 1 {
                        PHASE_RHYTHM_DEMO
                    } else {
                        PHASE_BUBBLE_OFFER
                    }
                );
                assert!(now >= 45_000 && (turn == 0 || now - prior >= 180_000));
                if turn == 1 {
                    assert!(now - prior >= 299_087);
                }
                prior = now;
                starts.push(now);
                if dismiss {
                    cancel(&h);
                } else {
                    now += seek(&h, &[], 7000, |_| state(&h).phase == 0).unwrap();
                }
                assert_eq!(h.life().play_habit, 0);
            }
            println!(
                "{} dismiss={dismiss} starts={starts:?}",
                if data == BUNDLED { "star" } else { "qingya" }
            );
        }
    }
}
