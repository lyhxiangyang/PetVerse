//! Adverse traces deliberately omit successful outcome rows. They can
//! never supply missing positive observations, even on a late callback.
use super::*;
use crate::pet::echo::{self, PvEchoState, pv_echo, pv_play_reset};

fn idle_close(h: &mut Host, p: &mut Panels, expired: bool) {
    p.idle(h, expired, 12000);
    h.advance(11999);
    p.idle(h, expired, 1);
    h.advance(1);
    p.check(h, CLOSED, 0, 0, 0);
}

pub(super) fn capture(s: &Suite, fixed: bool, left: bool, mode: u32) -> Value {
    let mut h = setup(s, if fixed { "stale" } else { "expired" }, left, mode);
    let mut p = Panels::default();
    p.send(&mut h, OPEN, 0, 0, 0);
    if fixed {
        p.send(&mut h, FIXED, 1, 0, 0);
        h.advance(2399);
        p.send(&mut h, RESET, 1, 1, 0);
        p.send(&mut h, FIXED, 1, 1, 0);
        p.send(&mut h, WIND, 1, 1, -7);
        p.send(&mut h, RESET, 1, 1, -7);
        p.send(&mut h, CLOSE, 1, 2, -1);
        p.send(&mut h, CLOSE, 1, 0, 0);

        p.send(&mut h, OPEN, 0, 0, 0);
        p.send(&mut h, FIXED, 2, 0, 0);
        // Same phase AND same round, but the first panel is gone.
        p.send(&mut h, CLOSE, 1, 0, -7);
        p.send(&mut h, WIND, 1, 1, -7);
        h.skip(5000);
        let ms = h.book.source["actions"]
            .as_array()
            .unwrap()
            .iter()
            .find(|a| a["id"] == "bubble.pop")
            .unwrap()["ms"]
            .as_array()
            .unwrap()
            .iter()
            .map(|v| v.as_u64().unwrap() as u32)
            .sum::<u32>();
        p.check(&mut h, READY, 1, 0, 2400 + ms + 12000 - 5000);
        p.send(&mut h, WIND, 2, 1, -7);
        p.send(&mut h, FIXED, 2, 1, 0);
        let rc = pv_play_reset(h.ctx, epoch(h.ctx));
        assert_eq!(rc, 0);
        h.note("play_reset", json!(rc));
        p.send(&mut h, WIND, 2, 2, -7);
    } else {
        p.send(&mut h, BEGIN, 1, 0, 0);
        hold(&mut h, &mut p, 1, 4999);
        h.advance(1);
        p.idle(&mut h, true, 12000);
        p.send(&mut h, RELEASE, 1, 1, -7);
        idle_close(&mut h, &mut p, true);

        p.send(&mut h, OPEN, 0, 0, 0);
        p.send(&mut h, BEGIN, 2, 0, 0);
        h.advance(120);
        p.send(&mut h, RESET, 2, 1, 0);
        idle_close(&mut h, &mut p, false);

        p.send(&mut h, OPEN, 0, 0, 0);
        p.send(&mut h, BEGIN, 3, 0, 0);
        h.advance(120);
        p.send(&mut h, CLOSE, 3, 0, 0);
        p.send(&mut h, RELEASE, 3, 1, -7);
    }
    p.check(&mut h, CLOSED, 0, 0, 0);
    h.report()
}

fn drum(h: &Host, op: u32, token: u64, rc: i32) -> PvEchoState {
    let mut out = PvEchoState::default();
    assert_eq!(
        unsafe { pv_echo(h.ctx, epoch(h.ctx), token, op, &mut out) },
        rc
    );
    out
}

pub(super) fn interruptions(s: &Suite) {
    let mut h = setup(s, "exclusive", false, 0);
    let mut p = Panels::default();
    let echo = drum(&h, echo::OPEN, 0, 0);
    assert_eq!(read(h.ctx).flags, AVAILABLE);
    p.send(&mut h, OPEN, 0, 0, -7);
    assert_eq!(drum(&h, echo::STATE, 0, 0), echo);
    drum(&h, echo::CLOSE, echo.token, 0);
    p.send(&mut h, OPEN, 0, 0, 0);
    p.send(&mut h, BEGIN, 1, 0, 0);
    let live = read(h.ctx);
    assert_eq!(drum(&h, echo::STATE, 0, 0).flags, echo::AVAILABLE);
    drum(&h, echo::OPEN, 0, -7);
    let mut out = live;
    assert_eq!(
        unsafe { pv_bubble(h.ctx, epoch(h.ctx) + 1, live.token, 0, CLOSE, &mut out) },
        -14
    );
    assert_eq!(out, State::default());
    assert_eq!(read(h.ctx), live);
    h.cmd(14);
    h.advance(250);
    assert_eq!(h.frame().event, 1000);
    assert_eq!(read(h.ctx).phase, BLOWING);
    h.cmd(15);
    for (i, mask) in [1, 2, 4, 16].into_iter().enumerate() {
        h.sync(mask);
        assert_eq!(read(h.ctx).flags, AVAILABLE);
        assert_eq!(h.frame().base.next_ms, 0);
        p.send(&mut h, RELEASE, i + 1, 1, -7);
        h.sync(0);
        p.send(&mut h, OPEN, 0, 0, 0);
        p.send(&mut h, BEGIN, i + 2, 0, 0);
    }
    h.cmd(5);
    p.send(&mut h, OPEN, 0, 0, -7);
    assert_eq!(read(h.ctx).phase, CLOSED);
    lost_support(s);
    for close_first in [false, true] {
        for cancel in [false, true] {
            for lift in [false, true] {
                displayed_press(s, close_first, cancel, lift);
            }
        }
    }
}

fn lost_support(s: &Suite) {
    let mut h = setup(s, "lost-support", false, 0);
    motion::perch(&mut h);
    let mut p = Panels::default();
    p.send(&mut h, OPEN, 0, 0, 0);
    p.send(&mut h, FIXED, 1, 0, 0);
    let mut out = read(h.ctx);
    h.windows(&[]);
    assert_eq!(
        (h.support(), h.frame().event, read(h.ctx).phase),
        (0, 1123, CLOSED)
    );
    assert_eq!(
        unsafe { pv_bubble(h.ctx, epoch(h.ctx), out.token, 1, WIND, &mut out) },
        -7
    );
    assert_eq!(out, State::default());
}

fn displayed_press(s: &Suite, close_first: bool, cancel: bool, lift: bool) {
    let mut h = setup(s, "press", close_first, 0);
    let mut p = Panels::default();
    p.send(&mut h, OPEN, 0, 0, 0);
    p.send(&mut h, FIXED, 1, 0, 0);
    if lift {
        p.send(&mut h, WIND, 1, 1, 0);
    } else {
        h.advance(2400);
    }
    let f = h.frame();
    assert_eq!((f.event, f.zone_set), (if lift { 1901 } else { 1902 }, 0));
    h.book.draw(&f, Some([0.5, 0.5]));
    if close_first {
        p.send(&mut h, CLOSE, 1, 0, 0);
    }
    let ticket = unsafe { api::pv_probe_touch_v2(h.ctx, &f, 0.5, 0.5) };
    assert_ne!(ticket, 0);
    if !close_first {
        p.send(&mut h, CLOSE, 1, 0, 0);
    }
    assert_eq!(h.frame().input_stamp, f.input_stamp);
    let before = h.life();
    if cancel {
        unsafe { api::pv_cancel_touch(h.ctx, ticket) };
        assert_eq!(h.life(), before);
        h.cmd(11);
        assert_eq!(h.frame().event, 1127);
    } else {
        h.advance(320);
        let effect = i32::from(h.book.name == "starmoon");
        assert_eq!(unsafe { api::pv_commit_touch(h.ctx, ticket) }, effect);
        assert_eq!(h.frame().event, 1013);
    }
    assert_eq!(unsafe { api::pv_commit_touch(h.ctx, ticket) }, -7);
}
