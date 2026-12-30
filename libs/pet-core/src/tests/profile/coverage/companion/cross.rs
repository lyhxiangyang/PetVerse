//! Same pair through all three surveys, both checks, crossing and return.
//! Choose the gap before READY so the initial bank is reached naturally.
use super::*;

pub(super) const ACTIVE: i64 = 4;
pub(super) const CALM: i64 = 26;

pub(super) fn pair(left: bool) -> Vec<PvWindow> {
    let split = if left { 486. } else { 760. };
    let bank = |id, left, right| PvWindow {
        id,
        left,
        right,
        top: 360.,
        bottom: 685.,
    };
    vec![bank(1, 32., split), bank(2, split + 28., 968.)]
}

pub(super) fn approach<'a>(
    s: &Suite<'a>,
    seed: i64,
    energy: u32,
    left: bool,
    capture: bool,
) -> Player<'a> {
    let mut p = Player::open(s, "cross", seed, energy, 1000, pair(left), capture);
    p.enable(true, 7);
    let mut events = Vec::new();
    while p.h.frame().event != 1711 {
        let v = p.view();
        assert_eq!((v.c.phase, v.l.phase, v.life.quiet_left_ms), (0, 0, 0));
        assert!(!matches!(v.f.event, 1116 | 1712..=1714));
        if matches!(v.f.event, 1601..=1603 | 1117) && events.last() != Some(&v.f.event) {
            events.push(v.f.event);
        }
        p.tick(55_000);
    }
    assert_eq!(events, [1601, 1602, 1603, 1117]);
    let v = p.view();
    assert_eq!(v.support, if left { 2 } else { 1 });
    assert_eq!(v.f.base.facing_left, u32::from(left));
    assert_eq!(v.f.zone_set, 0);
    p
}

pub(super) fn plan(p: &mut Player, phase: u32) -> u64 {
    let point = phase == 6;
    let ms = if point { 480 } else { 420 };
    let start = p.h.now;
    let before = p.view();
    assert_eq!(before.l.phase, phase);
    assert_eq!(before.l.contact_ms, if point { ms } else { 0 });
    assert!(before.life.energy >= 45 && before.life.mind != 2);
    let mut cells = BTreeSet::new();
    while p.view().l.phase == phase {
        let v = p.view();
        assert_eq!(v.f.event, if point { 1711 } else { 1712 });
        assert_eq!(v.l.token, before.l.token);
        assert_eq!(v.f.zone_set, 0);
        assert_eq!(v.support, before.support);
        assert_eq!(
            v.l.directions,
            if v.f.base.facing_left == 1 { 1 } else { 2 }
        );
        if point {
            assert_eq!(v.l.contact_ms, start + ms - p.h.now);
        }
        cells.insert(v.f.physical);
        p.tick(start + ms + 17);
    }
    assert_eq!(cells.len(), 2);
    let due = p.view();
    let slack = if p.h.display { 16 } else { 0 };
    assert!((ms..=ms + slack).contains(&(p.h.now - start)));
    assert_eq!(
        (due.l.phase, due.l.token, due.l.contact_ms),
        (phase + 1, before.l.token, 0)
    );
    assert_ne!(due.f.flags & flags::LEDGE_DUE, 0);
    due.l.token
}

pub(super) fn verify(p: &mut Player, phase: u32) -> Bank {
    let old = plan(p, phase);
    let after = p.bank(10);
    assert_eq!(after.phase, if phase == 6 { 2 } else { 4 });
    assert_ne!(old, after.token);
    after
}

pub(super) fn journey(s: &Suite, left: bool, dump: &mut String) {
    let mut p = approach(s, ACTIVE, 90, left, true);
    let start = p.view();
    let origin = start.f.base.x;
    let ready = verify(&mut p, 6);
    let air = verify(&mut p, 2);
    assert_ne!(air.token, start.l.token);
    assert_eq!(ready.directions, air.directions);
    let launch = p.h.now;
    let mut cells = BTreeSet::new();
    let mut prev = origin;
    while p.view().l.phase == 4 {
        let v = p.view();
        assert_eq!(
            (v.c.phase, v.support, v.f.event, v.l.token),
            (0, 0, 1713, air.token)
        );
        assert_eq!(v.l.contact_ms, air.contact_ms - (p.h.now - launch));
        assert!(if left {
            v.f.base.x <= prev
        } else {
            v.f.base.x >= prev
        });
        prev = v.f.base.x;
        cells.insert(v.f.physical);
        p.tick(launch + 1500);
    }
    assert!(cells.len() >= 2);
    let landed = p.view();
    let dest = if left { 1 } else { 2 };
    assert_eq!(
        (landed.f.event, landed.support, landed.life.quiet_left_ms),
        (1714, dest, 0)
    );
    assert!((landed.f.base.y + p.h.foot() - 360.).abs() < 1e-7);
    assert_eq!(landed.f.base.x < origin, left);
    let mut settled = false;
    let target = launch + air.contact_ms;
    while p.h.support() == dest {
        let v = p.view();
        assert_eq!((v.c.phase, v.l.phase, v.life.quiet_left_ms), (0, 0, 0));
        assert!(!matches!(v.f.event, 1711..=1713));
        if v.f.event != 1714 {
            if !settled {
                assert!((350..=366).contains(&(p.h.now - target)));
            }
            settled = true;
        } else {
            assert!(!settled);
        }
        p.tick(target + 85_000);
    }
    let leave = p.view();
    assert!(settled && p.h.now >= target + 35_000);
    assert_eq!(
        leave.f.flags & (flags::AIRBORNE | flags::ROAM_AIR | flags::CROSS_AIR),
        flags::AIRBORNE
    );
    let until = p.h.now + 4000;
    while p.h.frame().flags & flags::AIRBORNE != 0 {
        p.tick(until);
    }
    assert_eq!((p.h.frame().base.y, p.h.support()), (p.h.floor(), 0));
    p.advance(500);
    assert_eq!(p.view().life.quiet_left_ms, 0);
    p.finish(left, dump);
}
