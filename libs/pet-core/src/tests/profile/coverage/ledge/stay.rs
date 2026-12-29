//! Natural life/placement histories. No RNG, energy or mode setters.
use super::*;

const WATCH: u32 = 18_000;

fn visit(h: &mut Host, event: u32, left: bool, manual: bool, rows: &[PvWindow]) {
    let first = h.samples.len();
    let settled = h.now;
    let origin = h.frame().base;
    let life = h.life();
    let gate = 7000 + 15 * (100 - life.curiosity) + 5 * (100 - life.activity);
    let support = h.support();
    h.note(
        "settled",
        json!({"event":h.frame().event,"x":origin.x,"y":origin.y,
        "support":host::alias(support),"quiet":life.quiet_left_ms,"energy":life.energy}),
    );
    if event == 1706 {
        // On the desktop, wake only for step deadlines or display ticks.
        // No SAMPLE, pv_windows or speculative environment verification.
        let end = settled + WATCH;
        while h.now < end {
            let mut frame = h.frame();
            if frame.flags & flags::LEDGE_DUE != 0 {
                let due = state(h);
                assert_eq!(due.phase, 5);
                assert!(h.now >= settled + gate);
                assert_eq!(call(h, due.token, VERIFY, &[]).phase, 0);
                frame = h.frame();
                assert_eq!(frame.event, 1706);
            }
            h.sample(h.delay(&frame).min(end - h.now));
        }
    } else {
        observe(h, rows, (WATCH / 200) as usize);
    }
    let samples = &h.samples[first..];
    let mut acts: Vec<_> = samples.iter().map(|s| (s.at, s.frame.event)).collect();
    acts.dedup_by_key(|s| s.1);
    let scenes: Vec<_> = acts.iter().copied().filter(|(_, e)| *e >= 1701).collect();
    assert_eq!(
        scenes.len(),
        1,
        "{} {} {} {acts:?}",
        h.book.name,
        h.size,
        h.scene
    );
    let (at, code) = scenes[0];
    assert_eq!(code, event, "{acts:?}");
    let slack = if h.display { 17 } else { 0 };
    assert!(
        (gate - slack..=16_000 + slack).contains(&(at - settled)),
        "{acts:?}"
    );
    assert!(acts.iter().any(|&(t, e)| (1201..=1209).contains(&e)
        && (3000 - slack..=3000 + slack).contains(&(t - settled))));
    let start = samples.iter().find(|s| s.at == at).unwrap();
    let snapshot = start.life.unwrap();
    match event {
        1704 => assert!(snapshot.energy >= 75 && snapshot.mind != 2),
        1705 => assert!(snapshot.energy <= 55 && snapshot.mind == 2),
        _ => (),
    }
    // The seed-19 pose deadline falls inside the show. The other two
    // fixtures have later deadlines, which the two-second floor must keep.
    let show = acts.iter().position(|&(_, e)| e == event).unwrap();
    let (end, pose) = acts[show + 1];
    assert_eq!(pose, acts[show - 1].1);
    assert!((1000..=1002).contains(&pose));
    let delay = acts[show + 2].0 - end;
    if !manual || event == 1706 {
        assert_eq!(delay, 2000);
    } else {
        assert!(delay > 2000);
    }
    assert!(samples.iter().all(|s| s.support == support));
    if manual {
        assert!(
            samples
                .iter()
                .all(|s| (s.frame.base.x, s.frame.base.y) == (origin.x, origin.y))
        );
        assert_eq!(h.life().quiet_left_ms, 300_000 - WATCH);
    }
    h.note(
        "visit_end",
        json!({"events":acts,"quiet":h.life().quiet_left_ms,"energy":h.life().energy}),
    );
    h.claim(
        first,
        event,
        json!({"left":left,"settled":settled,"gate":gate}),
    );
}

pub(super) fn wide(h: &mut Host, left: bool, nap: bool) {
    if nap {
        // Seed 20, unconstrained ordinary decisions with no host input.
        h.advance(116_000);
        let mut acts: Vec<_> = h.samples.iter().map(|s| (s.at, s.frame.event)).collect();
        acts.dedup_by_key(|s| s.1);
        assert!(acts.iter().any(|a| a.1 == 1004));
        assert_eq!(h.life().mind, 2);
        assert!(h.life().energy <= 24);
        h.note(
            "activity",
            json!({"events":acts,"energy":h.life().energy,"mind":h.life().mind}),
        );
    } else {
        h.sleep(25 * 60_000);
        assert_eq!((h.life().energy, h.life().mind, h.life().flags), (83, 1, 0));
    }
    enable(h);
    place(h, if left { 600. } else { 400. }, &[WIDE]);
    visit(h, if nap { 1705 } else { 1704 }, left, true, &[WIDE]);
    h.restart();
    assert_eq!(state(h).phase, 0);
    enable(h);
}

pub(super) fn corner(h: &mut Host, left: bool) {
    enable(h);
    let x = if left { h.end() - 5. } else { 5. };
    h.release(x, h.floor(), 0., 0.);
    assert_eq!((h.frame().event, h.support()), (1121, 0));
    roam::scene(h, 1, &[]);
    h.watch(350, &[1121]);
    assert_eq!(h.life().quiet_left_ms, 300_000);
    visit(h, 1706, left, true, &[]);
}

pub(in super::super) fn after_lift(h: &mut Host, target: PvWindow, left: bool) {
    settle(h, &[target], 1117);
    let settled = h.now;
    visit(h, 1704, left, false, &[target]);
    // Continue the same session and same window until normal departure.
    while h.support() == 1 {
        assert!(h.now - settled < 85_000);
        call(h, 0, SAMPLE, &[target]);
        if h.support() == 1 {
            h.advance(200);
        }
    }
    let f = h.frame();
    assert!(h.now - settled >= 35_000);
    assert_ne!(f.flags & flags::AIRBORNE, 0);
    assert_eq!(f.flags & (flags::CROSS_AIR | flags::ROAM_AIR), 0);
    assert_eq!(h.life().quiet_left_ms, 0);
    h.note(
        "departure",
        json!({"event":f.event,"flags":f.flags,"support":host::alias(h.support())}),
    );
}

// The seed is fixed only in the closed initial fixture. Compare observable
// life and later decisions to a second SINGLE with the feature left off.
// A private state read, resetting a draw or aligning clips would hide drift.
fn paired_restart(s: &Suite) {
    let mut active = Host::open(s, "paired-restart", 4, T, T);
    let mut prior = Host::open(s, "legacy", 4, T, T);
    active.sleep(25 * 60_000);
    prior.sleep(25 * 60_000);
    enable(&mut active);
    place(&mut active, 400., &[WIDE]);
    release_on(&mut prior, 400., &[WIDE]);
    for ms in [200, 150] {
        prior.windows(&[WIDE]);
        prior.advance(ms);
    }
    observe(&mut active, &[WIDE], 90);
    for _ in 0..90 {
        prior.windows(&[WIDE]);
        prior.advance(200);
    }
    assert!(active.samples.iter().any(|s| s.frame.event == 1704));
    assert!(prior.samples.iter().all(|s| s.frame.event < 1701));
    active.restart();
    prior.restart();
    assert_eq!(active.life(), prior.life());
    let a = active.samples.len();
    let b = prior.samples.len();
    active.advance(150_000);
    prior.advance(150_000);
    let current = &active.samples[a..];
    let reference = &prior.samples[b..];
    assert_eq!(current.len(), reference.len());
    let mut events = Vec::new();
    for (x, y) in current.iter().zip(reference) {
        let view = |s: &host::Sample| {
            (
                s.at,
                s.dt,
                s.frame.base,
                s.frame.event,
                s.frame.clip,
                s.frame.physical,
                s.frame.flags,
            )
        };
        assert_eq!(view(x), view(y));
        events.push(x.frame.event);
    }
    events.dedup();
    events.retain(|e| (1201..=1209).contains(e));
    assert!(events.len() >= 6);
    assert_eq!(active.life(), prior.life());
    control(
        &active,
        json!({"ordinary":events,"matched_frames":current.len()}),
    );
}

pub(super) fn controls(s: &Suite) {
    paired_restart(s);
    let mut h = Host::open(s, "empty", 19, T, T);
    enable(&mut h);
    roam::scene(&mut h, 1, &[]);
    let mut empty = 0;
    while h.now < 75_000 {
        let mut f = h.frame();
        if f.flags & flags::SCENE_DUE != 0 {
            roam::scene(&mut h, 3, &[]);
            empty += 1;
            f = h.frame();
        }
        assert_eq!(
            f.flags & (flags::CROSS_AIR | flags::ROAM_AIR | flags::LEDGE_DUE),
            0
        );
        assert!(f.event < 1601);
        h.sample(h.delay(&f).min(75_000 - h.now));
    }
    assert!(empty > 0);
    control(&h, json!({"empty_surveys":empty}));
    let mut h = Host::open(s, "reduced", 19, T, T);
    enable(&mut h);
    place(&mut h, 400., &[WIDE]);
    h.cmd(9);
    let first = h.samples.len();
    observe(&mut h, &[WIDE], 90);
    assert!(
        h.samples[first..]
            .iter()
            .all(|s| s.frame.event < 1701 && s.frame.base.reduced == 1)
    );
    control(
        &h,
        json!({"reduced":h.frame().base.reduced,"observed":h.samples.len()-first}),
    );
}
