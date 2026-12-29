use super::*;
use crate::{api, life::pv_life_sync, tests::motion::NOW, windows::PvWindow};

#[test]
fn probe_at_5999_locks_once_while_6000_and_6001_are_new_first_touches() {
    for mode in [0, 5, 9] {
        for elapsed in [5999, 6000, 6001] {
            let h = setup();
            if mode != 0 {
                h.command(mode);
            }
            let shown = show(&h);
            if mode != 0 {
                assert_eq!(h.step(0).base.next_ms, 6000);
            }
            let f = h.step(elapsed);
            if elapsed < 6000 {
                assert_eq!(state(&h).left_ms, 1);
                assert_eq!(f.base.next_ms, 1);
            } else {
                empty(&h);
            }
            let ticket = h.probe(&f, shown.u, shown.v);
            assert_ne!(ticket, 0);
            empty(&h);
            assert_eq!(call(&h, shown.token, DISMISS, None), Err(REJECTED));
            h.command(14);
            if elapsed < 6000 {
                assert_eq!(h.step(360).event, 1000);
                assert_eq!(h.commit(ticket), 2);
                assert_eq!(h.step(0).event, 1801);
                h.step(600);
                empty(&h);
            } else {
                assert_eq!(h.commit(ticket), 2);
                assert_eq!(h.step(0).event, 1014);
                h.step(400);
                assert_eq!(state(&h).event, 1802);
            }
            let before = state(&h);
            assert_eq!(h.commit(ticket), REJECTED);
            unsafe { api::pv_cancel_touch(h.0, ticket) }
            assert_eq!(state(&h), before);
        }
    }
}

#[test]
fn earlier_host_expiry_dismisses_then_probes_the_same_drawn_frame() {
    let h = setup();
    let shown = show(&h);
    let f = h.step(5980);
    call(&h, shown.token, DISMISS, None).unwrap();
    let mut altered = f;
    altered.flags ^= TAPPABLE;
    assert_eq!(h.probe(&altered, shown.u, shown.v), 0);
    let t = h.probe(&f, shown.u, shown.v);
    assert_ne!(t, 0);
    assert_eq!(h.commit(t), 2);
    assert_eq!(h.step(0).event, 1014);
}

#[test]
fn single_part_reward_on_each_side_of_the_shared_limit_even_with_fx() {
    for elapsed in [4999, 5000] {
        let h = setup();
        let original = h.life();
        let hint = show(&h);
        h.step(elapsed - 400);
        assert_eq!(h.life().reward_left_ms, 5000 - elapsed);
        let t = h.probe(&h.step(0), hint.u, hint.v);
        assert_eq!(h.commit(t), 2);
        assert_eq!(h.step(0).event, 1801);
        let result = h.life();
        let count = if elapsed == 4999 { 1 } else { 2 };
        assert_eq!(result.mood, original.mood + 5 * count);
        assert_eq!(result.calm_habit, original.calm_habit + count);
        assert_eq!(result.play_habit, original.play_habit);
        assert_eq!(
            result.reward_left_ms,
            if elapsed == 4999 { 1 } else { 5000 }
        );
        assert_eq!(h.commit(t), REJECTED);
        assert_eq!(h.life(), result);
    }
}

#[test]
fn ready_window_has_a_hard_deadline_and_an_early_press_cannot_be_upgraded() {
    for dt in [650, 651, 7500, 60000] {
        let h = setup();
        assert_eq!(h.commit(probe(&h, 0.2, 0.25)), 0);
        h.step(dt);
        empty(&h);
        assert_ne!(h.step(0).flags & HOVER_ELIGIBLE, 0);
    }
    let h = setup();
    h.commit(probe(&h, 0.2, 0.25));
    h.step(400);
    let first = state(&h);
    assert_eq!(first.phase, PHASE_READY);
    let t = h.probe(&h.step(249), first.u, first.v);
    empty(&h);
    h.step(500);
    assert_eq!(h.commit(t), 2);
    assert_eq!(h.step(0).event, 1014);
    h.step(400);
    let second = state(&h);
    assert_ne!(first.token, second.token);
    assert_eq!(second.event, 1802);
    assert_eq!(
        call(&h, first.token, PRESENT, Some(&h.step(0))),
        Err(REJECTED)
    );
    assert_eq!(state(&h), second);
    h.step(250);
    empty(&h);
    assert_eq!(call(&h, second.token, DISMISS, None), Err(REJECTED));
}

#[test]
fn wrong_target_may_start_a_new_rule_but_intent_never_grants_an_effect_or_score() {
    let h = setup();
    let first = show(&h);
    assert_eq!(h.commit(probe(&h, 0.65, 0.25)), 0);
    assert_eq!(h.step(0).event, 1014);
    h.step(400);
    let second = present(&h);
    assert_eq!((second.u, second.mark), (0.3, 5));
    assert_ne!(first.token, second.token);
    assert_eq!(call(&h, first.token, DISMISS, None), Err(REJECTED));
    assert_eq!(state(&h), second);
    h.step(5000);
    let before = h.life();
    assert_eq!(h.commit(h.intent(&h.step(0), 1)), 0);
    assert_eq!(h.step(0).event, 1013);
    // Ordinary switch out of Still settles five seconds of rest credit.
    assert_eq!(
        h.life(),
        crate::life::PvLifeSnapshot {
            energy: (before.energy + 2).min(100),
            ..before
        }
    );
    h.step(700);
    empty(&h);
}

#[test]
fn uncommitted_press_multi_press_and_boundary_reset_cannot_synthesize_a_chain() {
    let h = setup();
    let t = probe(&h, 0.2, 0.25);
    let life = h.life();
    unsafe { api::pv_cancel_touch(h.0, t) };
    assert_eq!(h.commit(t), REJECTED);
    assert_eq!(h.life(), life);
    empty(&h);
    let f = h.step(0);
    let a = h.probe(&f, 0.2, 0.25);
    let b = h.probe(&f, 0.45, 0.25);
    assert!(a != 0 && b != 0 && a != b);
    assert_eq!(h.commit(a), 0);
    assert_eq!(h.commit(b), 2);
    h.step(400);
    empty(&h);
    for paired in [false, true] {
        if paired {
            show(&h);
        }
        let t = probe(&h, 0.45, 0.25);
        call(&h, 0, RESET, None).unwrap();
        assert_eq!(h.commit(t), 2);
        assert_eq!(h.step(0).event, 1014);
        h.step(400);
        empty(&h);
    }
    let hint = show(&h);
    let t = h.probe(&h.step(0), hint.u, hint.v);
    unsafe { api::pv_cancel_touch(h.0, t) }
    assert_eq!(h.commit(t), REJECTED);
    assert_ne!(h.step(0).flags & HOVER_ELIGIBLE, 0);
    empty(&h);
}

#[test]
fn every_interrupt_stops_first_visible_and_locked_rounds_without_replaying_them() {
    for phase in 0..3 {
        for reason in 0..11 {
            let h = setup();
            let first = probe(&h, 0.2, 0.25);
            h.commit(first);
            let mut ticket = 0;
            if phase != 0 {
                h.step(400);
                let shown = present(&h);
                if phase == 2 {
                    ticket = h.probe(&h.step(0), shown.u, shown.v);
                    assert_ne!(ticket, 0);
                }
            }
            match reason {
                0 => h.command(13),
                1 => h.command(5),
                2 => h.command(9),
                3 => h.command(8),
                4 => h.command(11),
                5 => h.drag(300., 200.),
                6 => unsafe { crate::pv_bounds(h.0, -1000., 0., 0., 720.) },
                _ => {
                    let mask = [1, 2, 4, 16][reason - 7];
                    assert_eq!(unsafe { pv_life_sync(h.0, NOW + 10, 0, mask) }, 0);
                    empty(&h);
                    assert_eq!(h.step(60_000).base.next_ms, 0);
                    assert_eq!(unsafe { pv_life_sync(h.0, NOW + 20, 0, 0) }, 0);
                }
            }
            if ticket != 0 {
                assert_eq!(h.commit(ticket), REJECTED);
            }
            empty(&h);
            h.step(450);
            empty(&h);
            h.command(12);
            h.command(13);
            show(&h);
        }
    }
}

#[test]
fn movement_drops_only_pair_authority_but_lost_support_revokes_the_press() {
    let window = PvWindow {
        id: 7,
        left: 50.,
        top: 360.,
        right: 950.,
        bottom: 700.,
    };
    for held in [true, false] {
        for lost in [true, false] {
            let h = setup();
            h.windows(&[window]);
            h.release(450., 268., 0., 0.);
            h.step(350);
            assert_eq!(h.support(), window.id);
            assert_eq!(h.life().quiet_left_ms, 300_000);
            let hint = show(&h);
            let ticket = held.then(|| h.probe(&h.step(0), hint.u, hint.v));
            h.windows(&[window]);
            if !held {
                assert_eq!(state(&h), hint);
            }
            if lost {
                h.windows(&[]);
            } else {
                h.windows(&[PvWindow {
                    left: 51.,
                    right: 951.,
                    ..window
                }]);
            }
            empty(&h);
            if let Some(t) = ticket {
                assert_eq!(h.commit(t), if lost { REJECTED } else { 2 });
                if !lost {
                    assert_eq!(h.step(0).event, 1014);
                }
            }
            assert_eq!(h.life().quiet_left_ms, 299_600);
        }
    }
}
