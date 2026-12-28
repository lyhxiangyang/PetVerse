//! Delayed unlock is a short, volatile exception. Confirming the wake
//! always consumes SQLite's departure marker before the unlock event.
use super::*;
use crate::flags::{HELD, HOVER_GREETING, HOVER_PENDING};

fn awake(file: &FileDb) -> Handle {
    fixed_seed(file);
    let ctx = open(file, T);
    unsafe {
        assert_eq!(pv_life_sync(ctx, T, 0, ASLEEP | LOCKED), 0);
        assert_eq!(pv_life_sync(ctx, T + FOUR_HOURS, 0, LOCKED), 0);
    }
    assert_eq!(snapshot(ctx).flags, 4);
    assert_eq!(step(ctx, 0).base.next_ms, 0);
    ctx
}

fn unlocked(file: &FileDb) -> Handle {
    let ctx = awake(file);
    assert_eq!(unsafe { pv_life_sync(ctx, T + FOUR_HOURS + 3000, 0, 0) }, 0);
    assert_eq!(snapshot(ctx).flags, 1);
    ctx
}

#[test]
fn a_crossing_shorter_than_dwell_preserves_even_a_reunion_starting_mid_visit() {
    for enter in [100, 550, 620, 749, 750, 850] {
        let first = FileDb::new();
        let second = FileDb::new();
        let a = unlocked(&first);
        let b = unlocked(&second);
        unsafe {
            assert_eq!(step(a, enter), step(b, enter));
            pv_event(a, 14);
            assert_ne!(step(a, 0).flags & HOVER_PENDING, 0);
            step(a, 199);
            step(b, 199);
            pv_event(a, 15);
            for dt in [0, 1, 299, 1000, 2000, 90_000] {
                assert_eq!(step(a, dt), step(b, dt), "entered at {enter}");
                assert_eq!(snapshot(a), snapshot(b));
            }
            pv_close(a);
            pv_close(b);
        }
    }
}

#[test]
fn a_real_dwell_preempts_pending_or_playing_reunion_after_exactly_200_ms() {
    for enter in [100, 550, 620, 749, 750, 850] {
        let file = FileDb::new();
        let ctx = unlocked(&file);
        unsafe {
            step(ctx, enter);
            pv_event(ctx, 14);
            let before = step(ctx, 199);
            assert_ne!(before.flags & HOVER_PENDING, 0);
            assert_eq!(snapshot(ctx).flags, if enter + 199 < 750 { 1 } else { 2 });
            assert_ne!(step(ctx, 1).flags & HOVER_GREETING, 0);
            assert_eq!(snapshot(ctx).flags, 0);
            pv_event(ctx, 15);
            step(ctx, 1200);
            assert_eq!(snapshot(ctx).flags, 0);
            assert_eq!(snapshot(ctx).mood, 65);
            pv_close(ctx);
        }
    }
}

#[test]
fn verified_press_and_drag_interrupt_without_waiting_for_dwell_or_mouse_up() {
    for at in [749, 850] {
        for drag in [false, true] {
            let file = FileDb::new();
            let ctx = unlocked(&file);
            unsafe {
                let shown = step(ctx, at);
                let token = pv_probe_touch(ctx, &shown, 0.5, 0.22);
                assert_ne!(token, 0);
                assert_eq!(snapshot(ctx).flags, 0);
                assert_eq!(snapshot(ctx).mood, 65);
                if drag {
                    pv_drag(ctx, 400., 624.);
                    assert_ne!(step(ctx, 500).flags & HELD, 0);
                    assert_eq!(pv_commit_touch(ctx, token), -7);
                    assert_eq!(snapshot(ctx).mood, 65);
                } else {
                    step(ctx, 500);
                    assert_eq!(snapshot(ctx).flags, 0);
                    assert_eq!(pv_commit_touch(ctx, token), 1);
                    assert_eq!(snapshot(ctx).mood, 70);
                }
                pv_close(ctx);
            }
        }
    }
}

#[test]
fn unrelated_masks_resleep_and_rollback_end_the_same_lock_exception() {
    for next in [
        HIDDEN,
        FULLSCREEN,
        LOCKED | FULLSCREEN,
        LOCKED | HIDDEN,
        ASLEEP | LOCKED,
        LOCKED,
    ] {
        let file = FileDb::new();
        let ctx = awake(&file);
        let wake = T + FOUR_HOURS;
        unsafe {
            assert_eq!(pv_life_sync(ctx, wake + 2000, 0, next), 0);
            let unlock = if next == LOCKED {
                wake + 1000
            } else {
                wake + 3000
            };
            assert_eq!(pv_life_sync(ctx, unlock, 0, 0), 0);
            assert_eq!(snapshot(ctx).flags, 0);
            step(ctx, 750);
            assert_eq!(snapshot(ctx).flags, 0);
            pv_close(ctx);
        }
    }
}

#[test]
fn failed_wake_or_unlock_write_drops_exception_even_when_retry_succeeds() {
    for fail_wake in [false, true] {
        let file = FileDb::new();
        let ctx = open(&file, T);
        let db = file.connect();
        // The fixed offset of +480 makes this local midnight. Crossing
        // it requires a day save, even after the main wake commit.
        let midnight = T + 16 * 3_600_000;
        let wake = midnight - 1000;
        unsafe {
            pv_event(ctx, 13);
            assert_eq!(pv_life_sync(ctx, wake - FOUR_HOURS, 0, ASLEEP | LOCKED), 0);
            if !fail_wake {
                assert_eq!(pv_life_sync(ctx, wake, 0, LOCKED), 0);
            }
            let (time, mask) = if fail_wake {
                (wake, LOCKED)
            } else {
                (midnight, 0)
            };
            db.execute_batch("BEGIN IMMEDIATE").unwrap();
            assert_eq!(pv_life_sync(ctx, time, 0, mask), -9);
            assert_ne!(snapshot(ctx).flags & 8, 0);
            db.execute_batch("ROLLBACK").unwrap();
            assert_eq!(pv_life_sync(ctx, time, 0, mask), 0);
            assert_eq!(pv_life_sync(ctx, midnight + 1, 0, 0), 0);
            assert_eq!((snapshot(ctx).flags, snapshot(ctx).energy), (0, 100));
            pv_close(ctx);
        }
    }
}

#[test]
fn unlock_eligibility_never_survives_exit_or_a_cold_start_into_a_lock() {
    for first_mask in [LOCKED, LOCKED | ASLEEP] {
        let file = FileDb::new();
        let ctx = awake(&file);
        let wake = T + FOUR_HOURS;
        unsafe {
            pv_close(ctx);
            let reopened = open(&file, wake + 1000);
            assert_eq!(snapshot(reopened).flags, 0);
            assert_eq!(pv_life_sync(reopened, wake + 2000, 0, EXIT), 0);
            pv_close(reopened);
            let cold = file.open();
            let start = wake + FOUR_HOURS;
            assert_eq!(pv_life_sync(cold, start, 0, first_mask), 0);
            pv_bounds(cold, 0., 0., 1000., 720.);
            assert_eq!(pv_life_sync(cold, start + 1000, 0, LOCKED), 0);
            assert_eq!(pv_life_sync(cold, start + 2000, 0, 0), 0);
            assert_eq!(snapshot(cold).flags, 0);
            pv_close(cold);
        }
    }
}

#[test]
fn unlocking_while_autonomy_is_disabled_does_not_queue_a_late_reunion() {
    for event in [5, 9, 11] {
        let file = FileDb::new();
        let ctx = open(&file, T);
        unsafe {
            pv_event(ctx, 13);
            pv_event(ctx, event);
            assert_eq!(pv_life_sync(ctx, T, 0, ASLEEP | LOCKED), 0);
            assert_eq!(pv_life_sync(ctx, T + FOUR_HOURS, 0, LOCKED), 0);
            assert_eq!(pv_life_sync(ctx, T + FOUR_HOURS + 3000, 0, 0), 0);
            assert_eq!(snapshot(ctx).flags, 0);
            assert_eq!(step(ctx, 0).base.next_ms, 0);
            pv_event(ctx, event + 1);
            step(ctx, 750);
            assert_eq!(snapshot(ctx).flags, 0);
            pv_close(ctx);
        }
    }
}
