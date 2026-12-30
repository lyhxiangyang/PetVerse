use super::*;
use crate::{
    life::pv_life_sync,
    pet::{chain, echo},
    pv_bounds,
    tests::{identity, motion::NOW},
};

#[test]
fn dismissal_order_preserves_one_real_press_on_the_outcome_not_the_base_zones() {
    for focus_first in [false, true] {
        for reduced in [false, true] {
            for wind in [false, true] {
                each(|h, _, _| {
                    if reduced {
                        h.command(9);
                    }
                    let t = open(h);
                    send(h, t, 0, FIXED);
                    if wind {
                        send(h, t, 1, WIND);
                    }
                    let frame = h.step(if wind { 0 } else { 2400 });
                    assert_eq!(
                        (frame.event, frame.zone_set),
                        (if wind { 1901 } else { 1902 }, 0)
                    );
                    if focus_first {
                        send(h, t, 0, CLOSE);
                        let base = h.step(0);
                        assert_eq!(base.event, 1000);
                        assert_ne!(base.zone_set, 0);
                    }
                    let mut altered = frame;
                    altered.physical ^= 1;
                    assert_eq!(h.probe(&altered, 0.5, 0.44), 0);
                    let press = h.probe(&frame, 0.5, 0.44);
                    assert_ne!(press, 0);
                    if !focus_first {
                        send(h, t, 0, CLOSE);
                    }
                    assert_eq!(h.probe(&frame, 0.5, 0.44), 0);
                    assert_eq!(h.step(360).input_stamp, frame.input_stamp);
                    reject(h, 0, 0, OPEN, REJECTED);
                    assert!(h.commit(press) >= 0);
                    assert_eq!(h.step(0).event, 1013);
                    assert_eq!(h.commit(press), REJECTED);
                });
            }
        }
    }
}

#[test]
fn stale_outcome_cannot_be_probed_after_time_reset_or_reopen_and_cancels_never_reward() {
    for boundary in 0..5 {
        let h = setup(BUNDLED, 96);
        let t = open(&h);
        send(&h, t, 0, FIXED);
        let f = h.step(2400);
        if boundary < 3 {
            send(&h, t, 0, CLOSE);
            match boundary {
                0 => {
                    h.step(1);
                }
                1 => reset(&h),
                _ => {
                    open(&h);
                }
            }
            assert_eq!(h.probe(&f, 0.5, 0.5), 0);
        } else {
            let ticket = h.probe(&f, 0.5, 0.5);
            assert_ne!(ticket, 0);
            if boundary == 3 {
                reset(&h);
                unsafe { api::pv_cancel_touch(h.0, ticket) }
                h.command(11);
            } else {
                h.drag(20., 50.);
                assert_ne!(h.step(0).flags & flags::HELD, 0);
            }
            assert_eq!(state(&h).phase, CLOSED);
            assert_eq!(h.commit(ticket), REJECTED);
            assert_eq!(h.life().reward_left_ms, 0);
        }
    }
}

#[test]
fn panels_are_exclusive_during_hover_and_follow_support_without_interrupting_quiet_time() {
    each(|h, _, size| {
        h.command(14);
        assert_ne!(h.step(200).flags & flags::HOVER_GREETING, 0);
        let mut drum = echo::PvEchoState::default();
        let call =
            |op, out: &mut echo::PvEchoState| unsafe { echo::pv_echo(h.0, epoch(h.0), 0, op, out) };
        assert_eq!(call(echo::OPEN, &mut drum), 0);
        reject(h, 0, 0, OPEN, REJECTED);
        assert_eq!(state(h).flags, AVAILABLE);
        reset(h);
        place(h, size);
        let before = h.life();
        let id = identity(h.0);
        let t = open(h);
        assert_eq!(call(echo::STATE, &mut drum), 0);
        assert_eq!(drum.flags, echo::AVAILABLE);
        assert_eq!(call(echo::OPEN, &mut drum), REJECTED);
        assert_eq!(drum, echo::PvEchoState::default());
        send(h, t, 0, BEGIN);
        h.command(14);
        let mut w = super::super::LEDGE;
        let f = super::super::translate(h, &mut w, 200, 70., 0.);
        assert_eq!((f.event, f.base.x, h.support()), (1000, 470., w.id));
        assert_eq!(
            f.flags & (flags::HOVER_GREETING | flags::HOVER_PENDING | flags::HOVER_ELIGIBLE),
            0
        );
        send(h, t, 1, RELEASE);
        send(h, t, 1, WIND);
        h.step(1500);
        send(h, t, 1, FIXED);
        h.step(4500);
        send(h, t, 0, CLOSE);
        let after = h.life();
        assert_eq!(after.quiet_left_ms, before.quiet_left_ms - 6200);
        assert_eq!(
            (after.calm_habit, after.play_habit, after.reward_left_ms),
            (before.calm_habit, before.play_habit, before.reward_left_ms)
        );
        assert_eq!(identity(h.0), id);
        let next = open(h);
        send(h, next, 0, FIXED);
        h.windows(&[]);
        assert_eq!(state(h).phase, CLOSED);
        assert_ne!(h.step(0).flags & flags::AIRBORNE, 0);
        reject(h, next, 1, WIND, REJECTED);
        reject(h, 0, 0, OPEN, REJECTED);
    });
}

#[test]
fn environment_interruptions_clear_a_hold_without_releasing_or_replaying_it() {
    for which in 0..=11 {
        let h = setup(BUNDLED, 96);
        let t = open(&h);
        send(&h, t, 0, BEGIN);
        h.step(4999);
        match which {
            0 => reset(&h),
            1 => h.command(5),
            2 => h.command(11),
            3 => h.perform(0),
            4 => h.command(8),
            5 => h.command(2),
            6 => unsafe { pv_bounds(h.0, 0., 0., 90., 90.) },
            _ => {
                let mask = 1 << (which - 7);
                assert_eq!(unsafe { pv_life_sync(h.0, NOW + 4999, 0, mask) }, 0);
                assert_eq!(h.step(3000).base.next_ms, 0);
            }
        }
        assert_eq!(state(&h).phase, CLOSED);
        reject(&h, t, 1, RELEASE, REJECTED);
        reject(&h, t, 0, CLOSE, REJECTED);
        if !matches!(which, 0 | 4) {
            reject(&h, 0, 0, OPEN, REJECTED);
        }
        assert!(!matches!(h.step(2400).event, 1901 | 1902));
    }
}

#[test]
fn replacement_rejects_both_old_epoch_and_old_panel_even_in_the_same_phase() {
    let h = Replay::local();
    h.command(13);
    let old = epoch(h.0);
    let t = open(&h);
    send(&h, t, 0, FIXED);
    let star = TestPack::new(BUNDLED);
    assert_eq!(
        unsafe { api::pv_adopt_new(h.0, old, star.0, c"合成二".as_ptr()) },
        0
    );
    assert_ne!(old, epoch(h.0));
    h.command(13);
    let new = open(&h);
    let wait = send(&h, new, 0, FIXED);
    let mut output = wait;
    assert_eq!(
        unsafe { pv_bubble(h.0, old, t, 1, WIND, &mut output) },
        STALE
    );
    assert_eq!(output, PvBubbleState::default());
    assert_eq!(echo::pv_play_reset(h.0, old), STALE);
    reject(&h, t, 0, CLOSE, REJECTED);
    reject(&h, t, 1, RESET, REJECTED);
    assert_eq!(state(&h), wait);
}

#[test]
fn a_real_base_press_may_start_a_chain_and_only_opening_the_panel_revokes_a_hint() {
    for shown in [false, true] {
        let h = setup(BUNDLED, 96);
        let call = |token, op, frame: Option<&crate::PvFrameEx>| {
            let mut out = chain::PvChainState::default();
            let code = unsafe {
                chain::pv_chain(
                    h.0,
                    epoch(h.0),
                    token,
                    op,
                    frame.map_or(std::ptr::null(), std::ptr::from_ref),
                    &mut out,
                )
            };
            if code == 0 { Ok(out) } else { Err(code) }
        };
        call(0, chain::ENABLE, None).unwrap();
        let t = open(&h);
        send(&h, t, 0, FIXED);
        let f = h.step(0);
        let ticket = h.probe(&f, 1. - 65. / 256., 156. / 256.);
        assert_ne!(ticket, 0);
        reject(&h, t, 1, WIND, REJECTED);
        send(&h, t, 0, CLOSE);
        reject(&h, 0, 0, OPEN, REJECTED);
        assert_eq!(h.commit(ticket), 0);
        assert_eq!(h.step(999).event, 1014);
        reject(&h, 0, 0, OPEN, REJECTED);
        let returned = h.step(1);
        let ready = call(0, chain::STATE, None).unwrap();
        assert_eq!(ready.phase, chain::PHASE_READY);
        if shown {
            call(ready.token, chain::PRESENT, Some(&returned)).unwrap();
        }
        assert_ne!(state(&h).flags & CAN_OPEN, 0);
        assert_ne!(
            call(0, chain::STATE, None).unwrap().phase,
            chain::PHASE_IDLE
        );
        open(&h);
        assert_eq!(
            call(0, chain::STATE, None).unwrap().phase,
            chain::PHASE_IDLE
        );
        assert_eq!(call(ready.token, chain::DISMISS, None), Err(REJECTED));
        assert_eq!(h.step(2400).event, 1000);
    }
}
