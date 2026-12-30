//! Two consecutive rounds per panel. Both input paths must reach both
//! endings on each side. Normal, reduced and adverse runs own their data.
mod calls;
mod controls;
mod packs;
mod profile;

use super::*;
use crate::pet::bubble::{PvBubbleState as State, *};
use calls::{Panels, read};

fn setup<'a>(s: &Suite<'a>, scene: &str, left: bool, mode: u32) -> Host<'a> {
    let mut h = Host::open(s, scene, 19, T, T);
    h.face(left);
    assert_eq!(h.now, 848);
    if mode == 9 {
        h.cmd(mode);
    }
    let flags = AVAILABLE | CAN_OPEN | if mode == 9 { REDUCED } else { 0 };
    assert_eq!(read(h.ctx).flags, flags);
    h
}

fn growth(age: u32, reduced: bool) -> (u32, u32) {
    match age {
        0..600 if reduced => (250, 600 - age),
        600..1200 if reduced => (600, 1200 - age),
        0..180 => (250, 180 - age),
        180..1600 if !reduced => (250 + (age - 180) * 750 / 1420, (1600 - age).min(33)),
        _ => (1000, 5000 - age),
    }
}

fn hold(h: &mut Host, panels: &mut Panels, round: u32, ms: u32) {
    let start = h.now;
    let initial = h.frame();
    let reduced = initial.base.reduced == 1;
    for age in [179, 180, 599, 600, 1199, 1200, 1599, 1600, ms] {
        if age > ms || h.now >= start + age {
            continue;
        }
        while h.now < start + age {
            let f = h.frame();
            let (size, next) = growth(h.now - start, reduced);
            let live = read(h.ctx);
            assert_eq!(
                (live.phase, live.round, live.size_permille),
                (BLOWING, round, size)
            );
            assert_eq!(
                (f.event, f.physical, f.base.next_ms),
                (1000, initial.physical, next)
            );
            h.sample(h.delay(&f).min(start + age - h.now));
        }
        let (size, next) = growth(age, reduced);
        panels.check(h, BLOWING, round, size, next);
    }
}

fn outcome(h: &mut Host, panels: &mut Panels, left: bool, mode: u32, round: u32, size: u32) {
    let (event, phase) = if round == 1 {
        (1901, LIFTING)
    } else {
        (1902, POPPING)
    };
    let f = h.frame();
    let action = &h.book.source["actions"][f.clip as usize];
    let ms: Vec<_> = action["ms"]
        .as_array()
        .unwrap()
        .iter()
        .map(|v| v.as_u64().unwrap() as u32)
        .collect();
    let duration = ms.iter().sum::<u32>();
    assert!((300..=1800).contains(&duration) && ms[0] >= 80 && ms[1] >= 80);
    panels.check(
        h,
        phase,
        round,
        size,
        if mode == 9 { duration } else { ms[0] },
    );
    for op in [BEGIN, FIXED, WIND, RESET] {
        panels.send(h, op, 1, round, -7);
    }
    let first = h.samples.len();
    let start = h.now;
    let mut second = None;
    while h.now < start + duration {
        let current = h.frame();
        let age = h.now - start;
        let mut end = 0;
        let beat = ms
            .iter()
            .position(|dt| {
                end += dt;
                age < end
            })
            .unwrap();
        let (tile, next) = if mode == 9 {
            (&action["reduced"], duration - age)
        } else {
            if beat == 1 {
                second = Some(current.physical);
            }
            (&action["frames"][beat], end - age)
        };
        assert_eq!(
            (current.event, current.clip, current.zone_set),
            (event, f.clip, 0)
        );
        assert_eq!(current.base.tile, *tile);
        assert_eq!(current.base.next_ms, next);
        let live = read(h.ctx);
        assert_eq!(
            (live.phase, live.round, live.size_permille),
            (phase, round, size)
        );
        h.sample(h.delay(&current).min(duration - age));
    }
    if mode == 0 {
        assert_ne!(f.physical, second.unwrap());
    }
    h.claim_mode(
        first,
        event,
        json!({"left":left,"round":round,"size":size}),
        mode,
    );
    let row = h.rows.last().unwrap();
    assert_eq!(row["start"], start);
    assert_eq!(row["end"], start + duration);
    panels.check(h, READY, round, 0, 12000);
}

fn capture(s: &Suite, fixed: bool, left: bool, mode: u32) -> Value {
    let scene = if fixed { "bubble.fixed" } else { "bubble.hold" };
    let mut h = setup(s, scene, left, mode);
    let profile = profile::Profile::start(&mut h, fixed);
    let mut p = Panels::default();
    p.send(&mut h, OPEN, 0, 0, 0);
    p.check(&mut h, IDLE, 0, 0, 12000);
    for round in [1, 2] {
        let op = if fixed { FIXED } else { BEGIN };
        if round == 2 {
            p.send(&mut h, op, 1, 0, -7); // delayed first down in READY
        }
        p.send(&mut h, op, 1, round - 1, 0);
        p.send(&mut h, op, 1, round, -7); // auto-repeat in the live round
        let size = if fixed {
            600
        } else {
            p.send(&mut h, WIND, 1, round, -7);
            if round == 2 {
                p.send(&mut h, RELEASE, 1, 1, -7);
            }
            hold(&mut h, &mut p, round, if round == 1 { 1600 } else { 120 });
            p.send(&mut h, RELEASE, 1, round, 0);
            if round == 1 { 1000 } else { 250 }
        };
        p.check(&mut h, WAIT_WIND, round, size, 2400);
        p.send(&mut h, RELEASE, 1, round, -7);
        if round == 2 {
            for op in [WIND, RESET] {
                p.send(&mut h, op, 1, 1, -7);
            }
        }
        let wait = h.now;
        let base = h.frame();
        while h.now < wait + 2399 {
            let f = h.frame();
            assert_eq!(
                (f.event, f.physical, f.base.next_ms),
                (1000, base.physical, wait + 2400 - h.now)
            );
            let state = read(h.ctx);
            assert_eq!((state.phase, state.size_permille), (WAIT_WIND, size));
            h.sample(h.delay(&f).min(wait + 2399 - h.now));
        }
        p.check(&mut h, WAIT_WIND, round, size, 1);
        if round == 2 {
            h.advance(1);
        }
        p.send(&mut h, WIND, 1, round, if round == 1 { 0 } else { -7 });
        outcome(&mut h, &mut p, left, mode, round, size);
    }
    p.send(&mut h, CLOSE, 1, 2, -1);
    if fixed {
        p.send(&mut h, CLOSE, 1, 0, 0);
    } else {
        h.advance(11999);
        p.check(&mut h, READY, 2, 0, 1);
        h.advance(1);
    }
    p.check(&mut h, CLOSED, 0, 0, 0);
    profile.finish(&mut h);
    let mut trial = h.report();
    trial["control"] = controls::capture(s, fixed, left, mode);
    trial
}

pub(super) fn run(s: &mut Suite) {
    assert_eq!(pv_bubble_api_version(), 1);
    for left in [true, false] {
        for fixed in [false, true] {
            let mut trial = capture(s, fixed, left, 0);
            trial["reduced"] = capture(s, fixed, left, 9);
            s.trials.push(trial);
        }
    }
    controls::interruptions(s);
}
