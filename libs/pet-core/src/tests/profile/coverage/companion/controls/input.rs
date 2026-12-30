//! Ticket ownership, cancellation, display lag and release boundaries.
use super::*;

fn reject(ctx: Handle, v: driver::View) {
    let e = epoch(ctx);
    let phase = v.c.token;
    let pos = anchor(&v.f);
    let press = |frame: &PvFrameEx| send(ctx, e, phase, 5, 500, Some((frame, pos))).0;
    assert_eq!(
        send(ctx, e + 1, phase, 5, 500, Some((&v.f, pos))).0,
        api::STALE
    );
    assert_eq!(
        send(ctx, e, phase + 1, 5, 500, Some((&v.f, pos))).0,
        api::REJECTED
    );
    for arg in [0, 2001] {
        assert_eq!(
            send(ctx, e, phase, 5, arg, Some((&v.f, pos))).0,
            api::INVALID
        );
    }
    for bad in [[-0.1, 0.72], [0.45, 1.], [f64::NAN, 0.72]] {
        assert_eq!(
            send(ctx, e, phase, 5, 500, Some((&v.f, bad))).0,
            api::INVALID
        );
    }
    for index in 0..8 {
        let mut f = v.f;
        match index {
            0 => f.physical ^= 1,
            1 => f.base.tile ^= 1,
            2 => f.base.facing_left ^= 1,
            3 => f.zone_set ^= 1,
            4 => f.event += 1,
            5 => f.flags ^= flags::TAPPABLE,
            6 => f.clip += 1,
            _ => f.reserved = 1,
        }
        assert_eq!(press(&f), api::REJECTED);
    }
    assert_eq!(unsafe { api::pv_probe_intent(ctx, &v.f, 2) }, 0);
}

fn deadline(s: &Suite, bubble: bool, left: bool) {
    let mut p = ground::offer(s, "deadline", bubble, left, false);
    p.advance(p.view().c.left_ms - 1);
    let v = p.view();
    let ctx = p.h.ctx;
    reject(ctx, v);
    assert_eq!(p.view(), v);
    p.advance(1);
    let expired = p.view();
    assert_eq!(expired.c.phase, if bubble { POP } else { 0 });
    let rc = send(
        ctx,
        epoch(ctx),
        v.c.token,
        5,
        500,
        Some((&v.f, anchor(&v.f))),
    )
    .0;
    assert_eq!(rc, api::REJECTED);
    assert_eq!(p.view(), expired);
    ground::reward(&p, false);
    log(
        &p,
        "expired-offer",
        json!({"deadline":if bubble {4000} else {4500},"rc":rc,"before":v.c.left_ms}),
    );

    let mut p = ground::offer(s, "lost-up", bubble, left, false);
    let ticket = p.press(900, 0);
    let v = p.view();
    assert_eq!(v.c.left_ms, 1650);
    assert_eq!(p.commit(v.c.token), api::REJECTED);
    assert_eq!(p.view(), v);
    p.advance(1649);
    assert_eq!(p.view().c.left_ms, 1);
    p.advance(1);
    assert_eq!(p.view().c.phase, 0);
    assert_eq!(p.commit(ticket), api::REJECTED);
    ground::reward(&p, false);
    log(&p, "lost-up", json!({"arg":900,"timeout":1650}));
}

// The host knows the unsent awake interval. At D-1 with 101 ms of
// debt, withdraw before stepping, and hand off only the original image.
fn stale_down(s: &Suite, bubble: bool, left: bool) {
    let mut p = ground::offer(s, "stale-down", bubble, left, false);
    p.advance(p.view().c.left_ms - 102);
    let shown = p.view();
    assert_eq!(shown.c.left_ms, 102);
    let [u, v] = anchor(&shown.f);
    p.h.book.draw(&shown.f, Some([u, v]));
    let ctx = p.h.ctx;
    let e = epoch(ctx);
    assert_eq!(send(ctx, e, shown.c.token, 4, 0, None).0, 0);
    let plain = unsafe { api::pv_probe_touch_v2(ctx, &shown.f, u, v) };
    assert_ne!(plain, 0);
    p.h.skip(101);
    p.advance(40 + 500);
    assert!(p.commit(plain) >= 0);
    let after = p.view();
    assert_eq!((after.c.phase, after.life.play_habit), (0, 12));
    // The normalized anchor falls inside a Starmoon part, but outside
    // Qingya's rectangles. Neither path should complete the invitation.
    assert_eq!(
        after.f.event,
        if s.book.name == "starmoon" {
            1014
        } else {
            1013
        }
    );
    assert_eq!(send(ctx, e, shown.c.token, 4, 0, None).0, api::REJECTED);
    log(&p, "stale-down", json!({"offer":shown.c.phase,"debt":101}));
}

fn listen<'a>(s: &Suite<'a>, left: bool) -> Player<'a> {
    let mut p = ground::offer(s, "listen", false, left, false);
    let old = p.view();
    let ticket = ground::join(&mut p, false, 200, 100);
    assert_eq!(p.commit(ticket), api::REJECTED);
    let v = p.view();
    let ctx = p.h.ctx;
    let attempt = |arg, point| send(ctx, epoch(ctx), v.c.token, 5, arg, Some((&v.f, point))).0;
    let [u, y] = anchor(&v.f);
    assert_eq!(
        send(ctx, epoch(ctx), v.c.token, 5, 0, Some((&old.f, [u, y]))).0,
        api::REJECTED
    );
    assert_eq!(attempt(200, [u, y]), api::INVALID);
    assert_eq!(attempt(0, [u, y + 10.1 / p.h.size]), api::REJECTED);
    assert_eq!(p.view(), v);
    let ticket = p.press(0, 0);
    p.advance(40);
    // Released outside: no renewal, tap, ordinary Pat or bonus.
    unsafe { api::pv_cancel_touch(ctx, ticket) };
    assert_eq!(p.commit(ticket), api::REJECTED);
    assert_eq!(
        p.view().c,
        State {
            left_ms: 2960,
            ..v.c
        }
    );
    ground::reward(&p, false);
    p
}

fn rhythm(s: &Suite, left: bool) {
    let mut p = listen(s, left);
    assert_eq!(ground::tap(&mut p, 2960, 1), api::REJECTED);
    assert_eq!(p.view().c.phase, 0);
    ground::reward(&p, false);
    log(&p, "first-timeout", json!([2999, 3000]));

    for gap in [1500, 1501, 1900] {
        let mut p = listen(s, left);
        assert_eq!(ground::tap(&mut p, 2959, 20), 0);
        assert_eq!(p.view().c.count, 1);
        let rc = ground::tap(&mut p, gap, gap - 1400);
        if gap == 1500 {
            assert_eq!(rc, 0);
            let second = p.view().c;
            assert_eq!((second.count, second.left_ms), (2, 1501));
            assert_eq!(ground::tap(&mut p, 179, 35), 0);
            assert_eq!(
                p.view().c,
                State {
                    left_ms: 1322,
                    ..second
                }
            );
            ground::reward(&p, false);
            assert_eq!(ground::tap(&mut p, 1, 1), 0);
            ground::reward(&p, true);
            assert_eq!(p.view().c.phase, REPLY);
            for (dt, event) in [
                (299, 1000),
                (1, 1511),
                (1499, 1511),
                (1, 1512),
                (179, 1512),
                (1, 1513),
            ] {
                p.advance(dt);
                assert_eq!(p.h.frame().event, event);
            }
            p.advance(180);
            assert_eq!(p.view().c.phase, 0);
        } else {
            assert_eq!(rc, api::REJECTED);
            assert_eq!(p.view().c.phase, 0);
            ground::reward(&p, false);
        }
        log(
            &p,
            "release",
            json!({"first":2999,"secondDown":1400,"secondUp":gap,"rc":rc}),
        );
    }
}

fn interrupt(s: &Suite, left: bool) {
    let mut p = ground::first(s, "hover", false, left, false);
    p.roam(2);
    p.h.cmd(14);
    p.advance(450);
    assert_eq!(p.view().c.count, 2);
    p.h.cmd(15);
    p.roam(1);
    p.advance(p.view().c.left_ms - 1);
    p.roam(2);
    p.h.cmd(14);
    assert_eq!((p.view().c.phase, p.view().c.count), (DEMO, 3));
    p.advance(501);
    assert_eq!(p.view().c.phase, INVITE);
    let ticket = p.press(500, 0);
    p.advance(601);
    let c = p.view().c;
    let ctx = p.h.ctx;
    assert_eq!(send(ctx, epoch(ctx), c.token, 4, 0, None).0, 0);
    assert_eq!(read(ctx).phase, 0);
    assert_eq!(p.commit(ticket), api::REJECTED);
    ground::reward(&p, false);
    log(&p, "busy-then-cancel", json!({"hold":601,"soft":true}));

    let mut p = ground::offer(s, "silent", true, left, false);
    let ticket = p.press(500, 0);
    p.h.sync(2);
    assert_eq!(read(p.h.ctx).phase, 0);
    p.h.sync(0);
    assert_eq!(p.commit(ticket), api::REJECTED);
    ground::reward(&p, false);
    log(&p, "fullscreen", json!(2));
}

fn bonus(s: &Suite, left: bool) {
    for elapsed in [4999, 5000] {
        let mut p = ground::offer(s, "bonus", true, left, false);
        let ticket = ground::join(&mut p, true, 900, 100);
        assert_eq!(p.commit(ticket), api::REJECTED);
        ground::reward(&p, true);
        p.advance(elapsed);
        let v = p.view();
        assert_eq!(v.life.reward_left_ms, 5000 - elapsed);
        let [u, y] = anchor(&v.f);
        p.h.book.draw(&v.f, Some([u, y]));
        let ordinary = unsafe { api::pv_probe_touch_v2(p.h.ctx, &v.f, u, y) };
        assert_ne!(ordinary, 0);
        assert!(p.commit(ordinary) >= 0);
        let after = p.h.life();
        assert_eq!(after.play_habit, 13);
        assert_eq!(after.calm_habit, u32::from(elapsed == 5000));
        assert_eq!(after.reward_left_ms, if elapsed == 5000 { 5000 } else { 1 });
        log(&p, "reward-gate", json!(elapsed));
    }
}

pub(super) fn run(s: &Suite, left: bool) {
    for bubble in [false, true] {
        deadline(s, bubble, left);
        stale_down(s, bubble, left);
    }
    rhythm(s, left);
    interrupt(s, left);
    bonus(s, left);
}
