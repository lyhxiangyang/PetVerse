use super::*;
use crate::{action::Event, life::pv_life_sync, tests::motion::NOW};

#[test]
fn hold_growth_sleeps_on_plateaus_and_caps_without_a_synthetic_release() {
    each(|h, _, _| {
        for reduced in [false, true] {
            if reduced {
                h.command(9);
            }
            let t = open(h);
            let start = send(h, t, 0, BEGIN);
            let base = h.step(0);
            assert_eq!(start.size_permille, 250);
            assert_eq!(base.base.next_ms, if reduced { 600 } else { 180 });
            let mut last = 0;
            for (at, normal, quiet) in [
                (0, 250, 250),
                (179, 250, 250),
                (180, 250, 250),
                (181, 250, 250),
                (182, 251, 250),
                (599, 471, 250),
                (600, 471, 600),
                (890, 625, 600),
                (1199, 788, 600),
                (1200, 788, 1000),
                (1599, 999, 1000),
                (1600, 1000, 1000),
                (4999, 1000, 1000),
            ] {
                let f = h.step(at - last);
                let wake = f.base.next_ms;
                let b = state(h);
                assert_eq!(b.phase, BLOWING);
                assert_eq!(
                    b.size_permille,
                    if reduced { quiet } else { normal },
                    "{at}"
                );
                assert_eq!((f.event, f.physical), (1000, base.physical));
                assert_eq!(f.flags & (flags::TRANSITION | flags::HOVER_ELIGIBLE), 0);
                if reduced {
                    let due = [600, 1200, 5000].into_iter().find(|&d| d > at).unwrap();
                    assert_eq!(wake, due - at);
                } else if at >= 1600 {
                    assert_eq!(wake, 5000 - at);
                } else if at >= 180 {
                    assert_eq!(wake, (1600 - at).min(33));
                }
                last = at;
            }
            assert_eq!(h.step(1).base.next_ms, 12_000);
            let expired = state(h);
            assert_eq!((expired.phase, expired.size_permille), (IDLE, 0));
            assert_eq!(
                expired.flags,
                AVAILABLE | CAN_BLOW | HOLD_EXPIRED | (start.flags & REDUCED)
            );
            reject(h, t, 1, RELEASE, REJECTED);
            reject(h, t, 1, WIND, REJECTED);
            assert_eq!(h.step(11_999).base.next_ms, 1);
            assert_eq!(state(h), expired);
            let fixed = send(h, t, 1, FIXED);
            assert_eq!(
                (fixed.round, fixed.size_permille, fixed.flags & HOLD_EXPIRED),
                (2, 600, 0)
            );
            send(h, t, 0, CLOSE);
        }
    });
}

#[test]
fn release_freezes_size_and_only_the_first_wind_before_deadline_wins() {
    for (hold, expected) in [
        (0, 250),
        (1, 250),
        (180, 250),
        (890, 625),
        (1599, 999),
        (1600, 1000),
        (4999, 1000),
    ] {
        let h = setup(BUNDLED, 96);
        let t = open(&h);
        send(&h, t, 0, BEGIN);
        h.step(hold);
        let released = send(&h, t, 1, RELEASE);
        assert_eq!(
            (released.phase, released.size_permille, released.flags),
            (WAIT_WIND, expected, AVAILABLE | CAN_WIND)
        );
        assert_eq!(h.step(0).base.next_ms, 2400);
        assert_eq!(h.step(2399).base.next_ms, 1);
        assert_eq!(state(&h), released);
        let lifted = send(&h, t, 1, WIND);
        assert_eq!((lifted.phase, lifted.size_permille), (LIFTING, expected));
        assert_eq!(h.step(0).event, 1901);
        reject(&h, t, 1, WIND, REJECTED);
        assert_eq!(h.step(1250).base.next_ms, 12_000);
        send(&h, t, 1, FIXED);
        assert_eq!(h.step(2400).event, 1902);
        reject(&h, t, 2, WIND, REJECTED);
        assert_eq!(state(&h).phase, POPPING);
    }
}

#[test]
fn freezing_polling_resets_and_late_steps_respect_the_original_expiry() {
    each(|h, pack, _| {
        let pop = pack.clips[pack.key(Event::BubblePop)].duration as u32;
        for (op, age, extra) in [
            (OPEN, 0, 0),
            (BEGIN, 5000, 0),
            (FIXED, 2400 + pop, 0),
            (FIXED, 2400 + pop, 5000 - 2400 - pop),
        ] {
            let t = open(h);
            if op != OPEN {
                send(h, t, 0, op);
            }
            let f = h.step(age + extra);
            assert_eq!((f.event, f.base.next_ms), (1000, 12_000 - extra));
            let expected = state(h);
            assert_eq!(expected.phase, if op == FIXED { READY } else { IDLE });
            for _ in 0..100 {
                assert_eq!(state(h), expected);
                assert_eq!(h.step(0), f);
            }
            assert_eq!(h.step(11_999 - extra).base.next_ms, 1);
            reject(h, t, expected.round, WIND, REJECTED);
            h.step(1);
            assert_eq!(state(h).phase, CLOSED);
            reject(h, t, 0, CLOSE, REJECTED);
        }
        for op in [BEGIN, FIXED] {
            let t = open(h);
            send(h, t, 0, op);
            let age = if op == BEGIN { 4999 } else { 2399 };
            h.step(age);
            let idle = send(h, t, 1, RESET);
            assert_eq!(
                (idle.phase, idle.size_permille, idle.flags),
                (IDLE, 0, AVAILABLE | CAN_BLOW)
            );
            assert_eq!(h.step(0).base.next_ms, 12_000);
            assert_eq!(h.step(11_999).event, 1000);
            assert_eq!(state(h), idle);
            h.step(1);
            assert_eq!(state(h).phase, CLOSED);
        }
        for (input, elapsed) in [(BEGIN, 17_000), (FIXED, 14_400 + pop)] {
            let t = open(h);
            send(h, t, 0, input);
            assert_eq!(h.step(elapsed).event, 1000);
            assert_eq!(state(h).phase, CLOSED);
        }
    });
}

#[test]
fn a_late_step_skips_only_spent_beats_and_sync_never_spends_awake_time() {
    let h = Replay::local();
    h.command(13);
    let t = open(&h);
    send(&h, t, 0, FIXED);
    h.step(240);
    for delta in [240, 480, 2000, 5000] {
        assert_eq!(unsafe { pv_life_sync(h.0, NOW + delta, 0, 0) }, 0);
        assert_eq!(h.step(0).base.next_ms, 2160);
    }
    let second = h.step(2160 + 190 + 60);
    assert_eq!(
        (second.event, second.physical, second.base.next_ms),
        (1902, 197, 100)
    );
    assert_eq!(h.step(749).base.next_ms, 1);
    assert_eq!(h.step(1).base.next_ms, 12_000);
    assert_eq!(state(&h).phase, READY);
    send(&h, t, 1, FIXED);
    send(&h, t, 2, WIND);
    assert_eq!(h.step(1250 + 11_999).base.next_ms, 1);
    assert_eq!(state(&h).phase, READY);
    h.step(1);
    assert_eq!(state(&h).phase, CLOSED);
}
