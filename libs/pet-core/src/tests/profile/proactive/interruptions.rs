use super::*;
use crate::{pv_drag, pv_release_2d, pv_support, pv_windows, windows::PvWindow};

#[test]
fn bubbles_block_new_speech_without_dismissing_a_visible_invitation_or_changing_consent() {
    use crate::pet::bubble as b;
    for phase in 0..=3 {
        let db = FileDb::new();
        let mut h = Host::ready(&db, &invitations(), T, 3);
        for op in [POLL, VERIFY, SHOWN].into_iter().take(phase) {
            h.event(op);
        }
        let before = h.state();
        let mut out = b::PvBubbleState::default();
        let ctx = h.ctx;
        let call = |token, round, op, out: &mut b::PvBubbleState| unsafe {
            b::pv_bubble(ctx, epoch(ctx), token, round, op, out)
        };
        assert_eq!(call(0, 0, b::STATE, &mut out), 0);
        assert_eq!(out.flags & b::CAN_OPEN != 0, phase != 3);
        if phase == 3 {
            assert_eq!(call(0, 0, b::OPEN, &mut out), -7);
            assert_eq!(out, b::PvBubbleState::default());
            assert_eq!(h.state(), before);
            h.event(CANCEL);
        }
        assert_eq!(call(0, 0, b::OPEN, &mut out), 0);
        let t = out.token;
        assert_eq!(h.state().token, 0);
        assert_eq!(call(t, 0, b::FIXED, &mut out), 0);
        assert_eq!(call(t, 1, b::WIND, &mut out), 0);
        h.advance(500);
        assert_eq!(h.frame(0).event, 1901);
        assert_eq!((h.state().next_ms, h.state().flags & SAMPLE), (0, 0));
        assert_eq!(h.event(POLL).token, 0);
        assert_eq!(call(t, 0, b::CLOSE, &mut out), 0);
        let after = h.state();
        assert_eq!(
            (after.options, after.missed, after.token),
            (before.options, before.missed, 0)
        );
    }
}

#[test]
fn revoking_idle_discards_each_phase_and_only_keeps_real_displays() {
    for (phase, late_op) in [(1, VERIFY), (2, SHOWN), (3, YES), (4, EXPIRE)] {
        let db = FileDb::new();
        let h = Host::ready(&db, &invitations(), T, 3);
        for step in [POLL, VERIFY, SHOWN, YES].into_iter().take(phase) {
            h.event(step);
        }
        assert_eq!(h.state().phase, phase as u32);
        let stale = h.input(late_op, if late_op == VERIFY { PAUSE } else { 0 });
        assert_eq!(h.set(1), 0);
        let state = h.state();
        assert_eq!((state.token, state.flags & SAMPLE, state.missed), (0, 0, 0));
        assert_eq!((state.options, state.saved_options), (1, 1));
        let before = (h.frame(0), h.life());
        h.send(stale, -7);
        assert_eq!(state, h.state());
        assert_eq!(before, (h.frame(0), h.life()));
        let last: i64 = db
            .connect()
            .query_row("SELECT last_shown_ms FROM pet_proactive", [], |row| {
                row.get(0)
            })
            .unwrap();
        assert_eq!(last, if phase >= 3 { h.at } else { 0 });
    }
}

#[test]
fn reading_union_beats_expiry_and_never_runs_its_own_clock() {
    let db = FileDb::new();
    let mut h = Host::ready(&db, &invitations(), T, 3);
    let v = h.show();
    assert_eq!(h.frame(0).base.next_ms, 0);
    h.advance(10_000);
    for (hold, ms) in [(1, 2500), (1 | 2 | 4 | 8, 2500), (2 | 8, 2500), (8, 2500)] {
        let s = h.hold(hold);
        assert_eq!(s.remaining_ms, 5000);
        assert!(s.next_ms > 60_000);
        h.advance(ms);
    }
    assert_eq!(h.hold(0).next_ms, 5000);
    h.advance(4999);
    assert_eq!(h.event(EXPIRE).remaining_ms, 1);
    h.advance(1);
    let old = h.input(EXPIRE, 0);
    assert_eq!(old.token, v.token);
    assert_eq!(h.event(EXPIRE).missed, 1);
    h.send(old, -7);
    h.advance(HOUR - 25_000);
    h.show();
    h.advance(15_000);
    assert_eq!(h.hold(4).remaining_ms, 1);
    h.advance(5000);
    assert_eq!(h.event(LATER).missed, 0);
}

#[test]
fn interruptions_win_at_the_exact_expiry_and_cannot_touch_new_sessions() {
    let rows = invitations();
    for case in 0..11 {
        let db = FileDb::new();
        let mut h = Host::ready(&db, &rows, T, 3);
        h.show();
        h.advance(15_000);
        let old = h.input(EXPIRE, 0);
        match case {
            0 => h.sync(2),
            1 => h.sync(4),
            2 => h.sync(16),
            3 => h.action(5),
            4 => h.action(11),
            5 => unsafe { pv_drag(h.ctx, 20., 100.) },
            6 => assert_eq!(h.set(0), 0),
            7 => {
                h.event(CANCEL);
            }
            8 => {
                h.send(
                    Input {
                        gate: 1,
                        ..h.input(1, 0)
                    },
                    0,
                );
            }
            9 => {
                h.send(Input { flags: 3, ..old }, 0);
            }
            _ => {
                h.event(LATER);
            }
        }
        assert_eq!((h.state().phase, h.state().missed), (0, 0), "case {case}");
        h.send(old, -7);
        drop(h);
        let mut h = Host::ready(&db, &rows, T + i64::from(HOUR) + 200_000, 3);
        h.action(6);
        if case == 3 {
            assert_eq!(h.state().next_ms, GRACE);
            h.advance(GRACE);
        }
        let new = h.show();
        h.send(old, -7);
        assert_eq!(new, h.state());
    }
}

#[test]
fn press_is_preserved_while_speech_withdraws_and_does_not_break_double_click() {
    for answering in [false, true] {
        let db = FileDb::new();
        let h = Host::ready(&db, &invitations(), T, 3);
        let s = h.show();
        if answering {
            h.event(YES);
        }
        let f = h.frame(0);
        let press = unsafe { api::pv_probe_touch_v2(h.ctx, &f, 0.5, 0.2) };
        assert_ne!(press, 0);
        assert_ne!(press, s.token);
        assert_eq!(h.state().token, 0);
        assert_eq!(h.state().next_ms, 0);
        assert_eq!(unsafe { api::pv_commit_touch(h.ctx, s.token) }, -7);
        assert_eq!(unsafe { api::pv_commit_touch(h.ctx, press) }, 1);
        assert_eq!(unsafe { api::pv_commit_touch(h.ctx, press) }, -7);
        assert_eq!(db.identity().3, 1);
        h.action(11);
        h.action(12);
        assert_eq!(h.state().missed, 0);
    }
}

#[test]
fn support_loss_and_manual_placement_stop_polling_for_five_minutes() {
    let db = FileDb::new();
    let mut h = Host::ready(&db, &invitations(), T, 3);
    let ledge = PvWindow {
        id: 55,
        left: 120.,
        top: 400.,
        right: 860.,
        bottom: 640.,
    };
    unsafe {
        pv_windows(h.ctx, &ledge, 1);
        pv_drag(h.ctx, 400., 200.);
        pv_release_2d(h.ctx, 0., 0.);
    }
    h.advance(1000);
    assert_eq!(unsafe { pv_support(h.ctx) }, 55);
    let quiet = h.life().quiet_left_ms;
    assert!(quiet > 299_000);
    assert_eq!(h.state().next_ms, quiet);
    h.advance(quiet - 1);
    assert_eq!(h.state().flags & SAMPLE, 0);
    h.advance(1);
    h.show();
    unsafe { pv_windows(h.ctx, std::ptr::null(), 0) }
    assert_eq!((h.state().token, h.state().missed), (0, 0));
    assert_eq!(unsafe { pv_support(h.ctx) }, 0);
}

#[test]
fn sleep_does_not_advance_reading_or_replay_on_unlock() {
    let db = FileDb::new();
    let mut h = Host::ready(&db, &invitations(), T, 3);
    h.show();
    h.hold(8);
    h.sync(1);
    assert_eq!(h.frame(u32::MAX).base.next_ms, 0);
    h.at += 4 * i64::from(HOUR);
    h.sync(16);
    assert_eq!(
        (h.state().next_ms, h.state().missed, h.state().token),
        (0, 0, 0)
    );
    h.sync(0);
    h.advance(GRACE - 1);
    assert_eq!(h.event(POLL).token, 0);
    h.advance(1);
    h.show();
}

#[test]
fn the_two_second_lease_is_shared_and_visibility_is_a_separate_ack() {
    let db = FileDb::new();
    let mut h = Host::ready(&db, &invitations(), T, 3);
    let a = h.event(POLL);
    assert_eq!(a.next_ms, 2000);
    h.send(h.input(POLL, 2), -7);
    h.send(h.input(SHOWN, 0), -7);
    h.advance(1999);
    assert_eq!(h.event(VERIFY).next_ms, 1);
    let late = h.input(SHOWN, 0);
    h.advance(1);
    h.send(late, -7);
    assert_eq!(h.state().token, 0);
    h.advance(60_000);
    let b = h.prepare();
    assert_ne!(a.token, b.token);
    h.send(
        Input {
            flags: 1,
            ..h.input(SHOWN, 0)
        },
        0,
    );
    assert_eq!(h.state().token, 0);
    h.advance(60_000);
    let fresh = h.show();
    assert_eq!(a.line_id, fresh.line_id);
    assert_eq!(fresh.remaining_ms, 15000);
}

#[test]
fn echo_suppresses_poll_and_revokes_unpainted_rounds_without_revoking_consent() {
    use crate::pet::echo::{CAN_OPEN, CLOSE, OPEN, PvEchoState, STATE, pv_echo};
    for phase in 0..=3 {
        let db = FileDb::new();
        let mut h = Host::ready(&db, &invitations(), T, 3);
        for op in [POLL, VERIFY, SHOWN].into_iter().take(phase) {
            h.event(op);
        }
        let before = h.state();
        let mut out = PvEchoState::default();
        let epoch = epoch(h.ctx);
        assert_eq!(unsafe { pv_echo(h.ctx, epoch, 0, STATE, &mut out) }, 0);
        if phase == 3 {
            assert_eq!(out.flags & CAN_OPEN, 0);
            assert_eq!(unsafe { pv_echo(h.ctx, epoch, 0, OPEN, &mut out) }, -7);
            assert_eq!(h.state(), before);
            h.event(CANCEL);
        }
        assert_eq!(unsafe { pv_echo(h.ctx, epoch, 0, OPEN, &mut out) }, 0);
        let token = out.token;
        assert_eq!(h.state().token, 0);
        h.advance(1000);
        assert_eq!((h.state().next_ms, h.state().flags & SAMPLE), (0, 0));
        assert_eq!(h.event(POLL).token, 0);
        assert_eq!(unsafe { pv_echo(h.ctx, epoch, token, CLOSE, &mut out) }, 0);
        let after = h.state();
        assert_eq!(
            (after.options, after.missed, after.token),
            (before.options, before.missed, 0)
        );
    }
}
