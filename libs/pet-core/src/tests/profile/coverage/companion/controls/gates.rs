use super::*;

// Compare every frame, including non-play decisions. Absolute stamps are
// per-process handles and are checked for equality only within a session.
fn legacy(s: &Suite) {
    let make = || Player::open(s, "zero-mask", 4, 90, 1000, vec![], false);
    let mut prior = make();
    chain::enable(&mut prior.h);
    prior.bank(2);
    prior.roam(1);
    let mut active = make();
    active.enable(true, 0);
    let mut frames = 0;
    while active.h.now < 90_000 {
        let a = active.view();
        let b = prior.view();
        assert_eq!(
            (a.c, a.life, a.support),
            (State::default(), b.life, b.support)
        );
        assert_eq!(a.f.base, b.f.base);
        let fields = |v: PvFrameEx| (v.event, v.flags, v.zone_set, v.physical, v.clip);
        assert_eq!(fields(a.f), fields(b.f));
        assert_eq!(active.h.now, prior.h.now);
        for p in [&mut active, &mut prior] {
            p.tick(90_000);
        }
        frames += 1;
    }
    log(&active, "zero-mask", json!({"identical":frames}));
}

fn blocked(s: &Suite) {
    for mode in ["reduced", "paused", "busy", "low"] {
        let energy = if mode == "low" { 45 } else { 90 };
        let mut p = Player::open(s, mode, 4, energy, 1000, vec![], false);
        p.enable(true, 7);
        match mode {
            "reduced" => p.h.cmd(9),
            "paused" => p.h.cmd(5),
            "busy" => p.roam(2),
            _ => (),
        }
        // The healthy control starts its first bubble at 50367.
        let until = 50_383;
        while p.h.now < until {
            assert_eq!(p.view().c.phase, 0);
            p.tick(until);
        }
        let v = p.view();
        assert_eq!(v.c.phase, 0);
        if mode == "low" {
            assert!(v.life.energy < 40);
        }
        log(&p, mode, json!({"until":until,"initialEnergy":energy}));
    }
}

fn schedule(s: &Suite) {
    let mut p = Player::open(s, "schedule", 4, 90, 1000, vec![], false);
    p.enable(false, 7);
    assert_eq!(read(p.h.ctx).enabled, 6);
    // Enabling Ledge later cannot silently add CROSS.
    p.bank(2);
    assert_eq!(
        send(p.h.ctx, epoch(p.h.ctx), 0, 2, 7, None).0,
        api::REJECTED
    );
    let mut starts = vec![];
    let mut last = 0;
    let mut previous = 0;
    while p.h.now < 900_000 {
        let v = p.view();
        assert_eq!(v.c.enabled, 6);
        if matches!(v.c.phase, BUBBLE | DEMO) && last == 0 {
            if let Some(&(at, _)) = starts.last() {
                assert!(p.h.now - at >= 180_000);
                assert_ne!(previous, v.c.phase);
            }
            previous = v.c.phase;
            starts.push((p.h.now, previous));
            if starts.len() == 1 {
                // Ignore the first offer by explicitly cancelling it. This
                // must not refund its opportunity or restart the sequence.
                assert_eq!(v.c.phase, BUBBLE);
                assert_eq!(send(p.h.ctx, epoch(p.h.ctx), v.c.token, 4, 0, None).0, 0);
                assert_eq!(read(p.h.ctx).phase, 0);
            }
        }
        last = v.c.phase;
        p.tick(900_000);
    }
    assert!(starts.len() >= 2, "{starts:?}");
    ground::reward(&p, false);
    log(&p, "cooldown-and-alternation", json!(starts));
}

pub(super) fn run(s: &Suite) {
    legacy(s);
    blocked(s);
    if !s.display {
        schedule(s);
    }
}

#[test]
fn a_prepared_message_keeps_the_stage_at_the_next_sample() {
    use crate::proactive::api::{
        PvProactiveInput, PvProactiveState, pv_proactive_event, pv_proactive_set,
    };
    for (name, bytes) in [("starmoon", pack::BUNDLED), ("qingya", pack::QINGYA)] {
        let book = Book::new(name, bytes);
        let s = Suite {
            book: &book,
            size: 96,
            display: false,
            trials: vec![],
        };
        let mut p = Player::open(&s, "prepared", 26, 90, 1000, cross::pair(true), false);
        p.enable(true, 7);
        p.roam(2);
        let ctx = p.h.ctx;
        let send = |op, token, idle| {
            let input = PvProactiveInput {
                token,
                op,
                gate: 2,
                flags: 1,
                idle,
                ..Default::default()
            };
            let mut out = PvProactiveState::default();
            assert_eq!(unsafe { pv_proactive_event(ctx, &input, &mut out) }, 0);
            out
        };
        assert_eq!(pv_proactive_set(ctx, epoch(ctx), 3), 0);
        assert_eq!(send(1, 0, 0).next_ms, 180_000);
        p.advance(146_000);
        p.roam(1);
        while p.h.support() == 0 {
            p.tick(225_000);
        }
        p.advance(400);
        p.bank(5);
        p.advance(999);
        p.bank(5);
        assert_eq!(p.view().l.phase, 0);
        p.h.sync(0);
        let prepared = send(2, 0, 2);
        assert_eq!(prepared.phase, 1);
        p.advance(1);
        assert_eq!(p.bank(5).phase, 0);
        assert_ne!(p.h.frame().event, 1711);
        p.h.sync(0);
        assert_eq!(send(3, prepared.token, 2).phase, 2);
        assert_eq!(send(9, prepared.token, 0).phase, 0);
        p.advance(200);
        p.bank(5);
        assert_eq!(p.h.frame().event, 1711);
        log(&p, "prepared", json!({"gap":1,"line":prepared.line_id}));
    }
}
