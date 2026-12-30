//! Independent cuts at the two absolute deadlines. A SAMPLE cannot
//! authorize flight. Withdrawal requires an ordinary old-frame handoff.
use super::*;

fn at_plan<'a>(s: &Suite<'a>, left: bool, phase: u32) -> Player<'a> {
    let mut p = cross::approach(s, cross::ACTIVE, 90, left, false);
    if phase == 2 {
        cross::verify(&mut p, 6);
    }
    assert_eq!(p.view().l.phase, phase);
    p
}

fn stability(s: &Suite, left: bool) {
    let mut p = Player::open(
        s,
        "stable",
        cross::ACTIVE,
        90,
        1000,
        cross::pair(left),
        false,
    );
    p.enable(true, 7);
    while p.h.support() == 0 {
        p.tick(45_000);
    }
    assert_eq!(p.h.frame().event, 1117);
    // First post-settle sample: the earlier Land frames cannot qualify.
    p.advance(400);
    assert_eq!(p.bank(5).phase, 0);
    p.advance(999);
    assert_eq!(p.bank(5).phase, 0);
    assert_ne!(p.h.frame().event, 1711);
    p.advance(1);
    assert_eq!(p.bank(5).phase, 6);
    let point = p.view().l;
    assert_eq!(point.contact_ms, 480);
    p.advance(479);
    assert_eq!(p.view().l.contact_ms, 1);
    assert_eq!(ledge::send(&p.h, point.token, 10, &p.rows).0, api::REJECTED);
    p.advance(1);
    assert_eq!(p.view().l.phase, 7);
    assert_eq!(p.bank(5).phase, 7);
    let ready = p.bank(10);
    assert_eq!(ready.phase, 2);
    p.advance(419);
    assert_eq!(p.view().l.phase, 2);
    p.advance(1);
    assert_eq!(p.view().l.phase, 3);
    assert_eq!(ledge::send(&p.h, point.token, 10, &p.rows).0, api::REJECTED);
    assert_eq!(p.view().l.token, ready.token);
    assert_eq!(p.bank(5).phase, 3);
    assert_eq!(p.bank(10).phase, 4);
    log(
        &p,
        "stable-and-recheck",
        json!({"stable":[999,1000],"point":[479,480],"ready":[419,420]}),
    );
}

fn late(s: &Suite, left: bool, phase: u32, delay: u32) {
    let mut p = at_plan(s, left, phase);
    let due = p.h.now + if phase == 6 { 480 } else { 420 };
    let ticket = cross::plan(&mut p, phase);
    // Delayed callback: explicitly settle the awake delta including any
    // display-tick overshoot. Do not call tick(), which would answer DUE.
    p.h.skip(due + delay - p.h.now);
    let (rc, after) = ledge::send(&p.h, ticket, 10, &p.rows);
    if delay == 150 {
        assert_eq!(rc, 0);
        assert_eq!(after.phase, if phase == 6 { 2 } else { 4 });
    } else {
        assert_eq!(rc, api::REJECTED);
        assert_eq!(p.view().l.phase, 0);
        assert_ne!(p.h.support(), 0);
    }
    log(&p, "late", json!({"phase":phase,"delay":delay,"rc":rc}));
}

fn broken_route(s: &Suite, left: bool, phase: u32) {
    let mut p = at_plan(s, left, phase);
    let token = cross::plan(&mut p, phase);
    let support = p.h.support();
    let without_target: Vec<_> = p.rows.iter().copied().filter(|w| w.id == support).collect();
    let rc = ledge::send(&p.h, token, 10, &without_target).0;
    assert_eq!(rc, api::REJECTED);
    assert_eq!(p.view().l.phase, 0);
    assert_eq!(ledge::send(&p.h, token, 10, &p.rows).0, api::REJECTED);
    p.advance(1000);
    assert_eq!((p.h.support(), p.view().l.phase), (support, 0));
    log(&p, "withdraw-target", json!({"phase":phase,"rc":rc}));
}

// A slow host sample is a MISS even when it finishes inside the
// separate 150 ms grace period. The core never sees a capture duration.
fn sample_age(s: &Suite, left: bool, phase: u32, taken: u32) {
    let mut p = at_plan(s, left, phase);
    let token = cross::plan(&mut p, phase);
    p.h.skip(taken);
    if taken <= 100 {
        assert_eq!(p.bank(10).phase, if phase == 6 { 2 } else { 4 });
    } else {
        assert_eq!(ledge::send(&p.h, token, 6, &[]).0, 0);
        assert_eq!(p.view().l.phase, 0);
        assert_eq!(ledge::send(&p.h, token, 10, &p.rows).0, api::REJECTED);
    }
    log(&p, "capture-age", json!({"phase":phase,"taken":taken}));
}

fn lost_banks(s: &Suite, left: bool) {
    let mut p = at_plan(s, left, 2);
    let air = cross::verify(&mut p, 2);
    let launch = p.h.now;
    p.roam(2);
    p.advance(79);
    assert_eq!((p.view().l.token, p.view().l.contact_ms), (air.token, 411));
    p.rows.clear();
    // The very next 1 ms step needs the new, reliably empty table.
    p.advance(1);
    assert_eq!(p.view().l.contact_ms, 0);
    while p.h.frame().flags & flags::AIRBORNE != 0 {
        assert_eq!((p.h.support(), p.h.life().quiet_left_ms), (0, 0));
        p.tick(launch + 4000);
    }
    let v = p.view();
    assert_ne!(v.f.event, 1714);
    assert_eq!((v.l.phase, v.support, v.life.quiet_left_ms), (0, 0, 0));
    assert_eq!(v.f.base.y, p.h.floor());
    assert_eq!(ledge::send(&p.h, air.token, 11, &[]).0, api::REJECTED);
    log(
        &p,
        "lost-banks",
        json!({"refresh":[79,80],"flight":p.h.now-launch}),
    );
}

pub(super) fn alone(s: &Suite) {
    let wide = PvWindow {
        id: 1,
        left: 32.,
        right: 968.,
        top: 360.,
        bottom: 685.,
    };
    let mut p = Player::open(s, "one-bank", cross::ACTIVE, 90, 1000, vec![wide], false);
    p.enable(true, 7);
    while p.h.support() == 0 {
        p.tick(55_000);
    }
    let arrived = p.h.now;
    while p.h.support() == 1 {
        let v = p.view();
        assert_eq!((v.l.phase, v.life.quiet_left_ms), (0, 0));
        assert!(!matches!(v.f.event, 1711..=1714));
        p.tick(arrived + 85_000);
    }
    assert!(p.h.now - arrived >= 35_000);
    assert_ne!(p.h.frame().flags & flags::AIRBORNE, 0);
    log(&p, "one-bank", json!({"arrived":arrived}));
}

fn ordinary(s: &Suite, left: bool, phase: u32) {
    let mut p = if phase == 0 {
        cross::approach(s, cross::CALM, 90, left, false)
    } else {
        at_plan(s, left, phase)
    };
    let before = p.view();
    assert_eq!(before.l.phase, phase);
    assert_eq!(before.f.zone_set, 0);
    let [u, v] = anchor(&before.f);
    p.h.book.draw(&before.f, Some([u, v]));
    // Do not call step(0) here. BUSY handed off exactly this displayed
    // pose, not the new base pose under it.
    p.roam(2);
    let ctx = p.h.ctx;
    let probe = || unsafe { api::pv_probe_touch_v2(ctx, &before.f, u, v) };
    let ticket = probe();
    assert_ne!(ticket, 0);
    assert_eq!(probe(), 0);
    assert!(p.commit(ticket) >= 0);
    let after = p.view();
    assert_eq!(
        (after.f.event, after.l.phase, after.support),
        (1013, 0, before.support)
    );
    assert_eq!(after.life.play_habit, 12);
    if phase != 0 {
        assert_eq!(
            ledge::send(&p.h, before.l.token, 10, &p.rows).0,
            api::REJECTED
        );
    }
    log(
        &p,
        "pat",
        json!({"during":before.f.event,"zones":before.f.zone_set,"phase":phase}),
    );
    if phase == 0 {
        return;
    }

    let mut p = at_plan(s, left, phase);
    let old = p.view();
    p.roam(2);
    assert_ne!(p.h.frame().event, old.f.event);
    assert_eq!(unsafe { api::pv_probe_touch_v2(p.h.ctx, &old.f, u, v) }, 0);
    log(&p, "withdrawn-after-redraw", json!(old.f.event));
}

fn catch(s: &Suite, left: bool) {
    let mut p = at_plan(s, left, 2);
    cross::verify(&mut p, 2);
    p.advance(120);
    let air = p.view();
    assert_eq!((air.f.event, air.l.phase, air.support), (1713, 4, 0));
    p.h.drag(air.f.base.x, air.f.base.y);
    assert_eq!((p.h.frame().event, p.view().l.phase), (1101, 0));
    assert_eq!(ledge::send(&p.h, air.l.token, 11, &p.rows).0, api::REJECTED);
    p.h.release(450., p.h.floor(), 0., 0.);
    p.h.advance(350);
    assert_eq!(p.h.life().quiet_left_ms, 300_000);
    log(
        &p,
        "drag-catch",
        json!({"catch":1101,"quiet":p.h.life().quiet_left_ms}),
    );
}

pub(super) fn run(s: &Suite, left: bool) {
    stability(s, left);
    ordinary(s, left, 0);
    for phase in [6, 2] {
        sample_age(s, left, phase, 100);
        sample_age(s, left, phase, 101);
        late(s, left, phase, 150);
        late(s, left, phase, 151);
        broken_route(s, left, phase);
        ordinary(s, left, phase);
    }
    lost_banks(s, left);
    catch(s, left);
}
