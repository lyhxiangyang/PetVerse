use super::*;

const A: PvWindow = PvWindow {
    id: 1,
    left: 100.,
    top: 360.,
    right: 900.,
    bottom: 600.,
};

fn handling(h: &mut Host, left: bool) {
    h.face(left);
    let b = h.body();
    let floor = h.floor();
    h.drag(400., 200.);
    h.watch(1199, &[1005]);
    assert_eq!(h.frame().event, 1005);
    h.advance(1);
    h.watch(185, &[1104]);
    unsafe { pv_cancel_drag(h.ctx) };
    h.note("cancel_drag", Value::Null);
    h.watch(3500, &[1009]);

    for ms in [150, 400] {
        h.drag(400., 200.);
        for x in [450., 400., 450.] {
            h.advance(ms);
            h.drag(x, 200.);
        }
        h.watch(650, &[1506]);
        assert_eq!(h.frame().event, 1005);
        h.release(450., floor, 0., 0.);
        h.watch(350, &[1121]);
    }
    h.release(450., floor - 1.2 * b, 0., 0.);
    h.watch(750, &[1006, 1119]);
    h.release(450., floor - 5. * b, 0., 0.);
    h.watch(3000, &[1008, 1120]);
    h.release(450., 224., 0., 0.);
    h.advance(100);
    h.drag(450., 232.);
    h.watch(190, &[1101]);
    h.release(450., floor, 0., 0.);
    h.advance(350);

    let sign = if left { -1. } else { 1. };
    h.release(450., floor - b, 0., -8.);
    h.watch(1500, &[1107, 1007, 1110]);
    h.release(450., 8., 0., -8.);
    h.watch(380, &[1111]);
    h.release(450., 224., 0., 8.);
    h.watch(300, &[1109]);
    h.release(450., floor - 0.4 * b, sign * 8., 0.);
    h.watch(700, &[1108, 1122]);
    let x = if left { 50. } else { h.end() - 50. };
    h.release(x, floor, 0., 0.);
    h.advance(350);
    h.cmd(2);
    h.watch(1250, &[1003, 1126]);
    h.cmd(16);
    h.watch(1000, &[1004]);
}

fn edges(h: &mut Host, right: bool) {
    let b = h.body();
    let edge = |d: f64| if right { h.end() - d } else { d };
    let x = edge(5.);
    let up = edge(1.25 * b);
    let down = edge(0.5 * b);
    let dx = if right { 8. } else { -8. };
    h.release(x, 224., 0., 0.);
    let start = h.samples.len();
    let origin = h.now;
    for t in [1, 84, 125, 179, 180, 181, 1999, 2000, 12000] {
        h.advance(origin + t - h.now);
        let f = h.frame();
        if t <= 2000 {
            assert_ne!(f.flags & flags::EDGE, 0);
            assert_eq!(h.book.faces_left(f.base.facing_left), right);
            if t >= 125 {
                assert_eq!(f.base.x, if right { h.end() } else { 0. });
            }
            if t == 2000 {
                assert_eq!(f.event, 1011);
            }
        }
    }
    for event in [1105, 1010, 1011, 1118] {
        h.claim(start, event, Value::Null);
    }
    assert_eq!(h.frame().base.y, h.floor());
    h.release(x, 5., 0., 0.);
    let start = h.samples.len();
    h.advance(3999);
    assert_eq!((h.frame().event, h.frame().base.y), (1012, 0.));
    h.advance(1);
    assert_eq!(h.frame().event, 1114);
    h.advance(250);
    for event in [1106, 1012, 1114] {
        h.claim(start, event, Value::Null);
    }
    h.release(x, 5., 0., 0.);
    h.advance(200);
    h.drag(450., 120.);
    h.watch(200, &[1102]);
    h.release(up, h.floor() - 3. * b, dx, -8.);
    h.watch(1200, &[1112]);
    h.release(down, h.floor() - 3. * b, dx, 0.);
    h.watch(1200, &[1113]);
}

pub(super) fn perch(h: &mut Host) {
    h.drag(400., 240.);
    h.windows(&[A]);
    let foot = h.foot();
    h.release(400., A.top - foot + 3., 0., 0.);
    assert_eq!(h.support(), 1);
    assert_eq!(h.frame().base.y, A.top - foot);
    h.advance(350);
    assert_eq!(h.life().quiet_left_ms, 300_000);
}

fn ledges(h: &mut Host, left: bool) {
    h.face(left);
    let start = h.samples.len();
    perch(h);
    h.claim(start, 1116, Value::Null);
    h.drag(390., 230.);
    h.watch(210, &[1103]);
    h.release(400., 100., 0., 0.);
    h.watch(1500, &[1117]);
    assert_eq!(h.support(), 1);
    h.windows(&[]);
    assert_eq!(h.support(), 0);
    h.watch(200, &[1123]);
    perch(h);
    h.windows(&[PvWindow { right: 152., ..A }]);
    assert_eq!(h.support(), 0);
    h.watch(200, &[1124]);
    perch(h);
    h.windows(&[
        PvWindow {
            id: 2,
            top: 330.,
            right: 440.,
            ..A
        },
        A,
    ]);
    assert!(h.frame().base.x >= 400. + 0.25 * h.body());
    assert_eq!(h.support(), 1);
    h.watch(200, &[1125]);
}

fn ride(h: &mut Host, code: u32, dx: f64, dy: f64) {
    perch(h);
    h.windows(&[A]);
    h.advance(100);
    let moved = PvWindow {
        left: A.left + dx,
        right: A.right + dx,
        top: A.top + dy,
        bottom: A.bottom + dy,
        ..A
    };
    let x = h.frame().base.x;
    h.windows(&[moved]);
    assert_eq!(h.frame().base.x, x + dx);
    assert_eq!(h.frame().base.y, moved.top - h.foot());
    h.watch(319, &[code]);
    h.windows(&[moved]);
    assert_ne!(h.frame().event, 1505);
    h.advance(1);
    h.windows(&[moved]);
    h.watch(600, &[1505]);
    assert_eq!(h.support(), 1);
    h.skip(3100);
}

fn idle(h: &mut Host, left: bool) {
    h.face(left);
    h.bounds(h.size);
    h.cmd(3);
    h.watch(2700, &[1000]);
    // Fixed no-input horizon. A one-body-wide work area keeps the facing
    // fixed for directional checks while the normal decision stream runs.
    let start = h.samples.len();
    h.advance(10 * 60_000);
    h.claim(start, 1001, Value::Null);
    for code in 1201..=1209 {
        h.claim(start, code, Value::Null);
    }
    h.cmd(4);
    h.watch(1800, &[1002]);
}

fn reunion(h: &mut Host, left: bool, event: u32) {
    h.face(left);
    chain::enable(h);
    h.sleep(30 * 60_000);
    h.advance(749);
    let life = h.life();
    h.advance(1);
    assert_eq!(life.mind, event - 1019);
    assert_eq!((life.flags, h.life().flags), (1, 2));
    h.note("reunion", json!([life.mind, life.flags, h.life().flags]));
    assert_eq!(h.frame().event, event);
    let first = h.samples.len();
    chain::without_hint(h, 2200);
    h.claim(first, event, Value::Null);
    let mut events: Vec<_> = h.samples[first..].iter().map(|s| s.frame.event).collect();
    events.dedup();
    assert_eq!(events, [event, 1000]);
    assert_eq!(h.life().flags, 0);
    chain::empty(h);
}

// Autonomy, hence reunion, is off in reduced motion. Also replay the
// same identity traits one millisecond short of the absence threshold.
fn no_reunion(h: &mut Host, left: bool, reduced: bool) {
    h.face(left);
    chain::enable(h);
    if reduced {
        h.cmd(9);
    }
    h.sleep(1_800_000 - i64::from(!reduced));
    assert_eq!(h.life().flags, 0);
    let start = h.samples.len();
    h.advance(2950);
    let mut events: Vec<_> = h.samples[start..].iter().map(|s| s.frame.event).collect();
    events.dedup();
    assert!(events.iter().all(|e| !matches!(e, 1019 | 1020)));
    assert_eq!(h.life().flags, 0);
    chain::empty(h);
    h.note(
        "no_reunion",
        json!({"events":events,"reduced":h.frame().base.reduced,"flags":h.life().flags}),
    );
}

pub(super) fn run(s: &mut Suite) {
    s.scene("entry", 0, |h| {
        h.advance(244);
        assert_ne!(h.frame().flags & flags::AIRBORNE, 0);
        h.advance(1);
        h.watch(350, &[1115]);
    });
    for left in [true, false] {
        s.scene("throw", 19, |h| handling(h, left));
        s.scene("edge", 19, |h| edges(h, left));
        s.scene("ledge", 19, |h| ledges(h, left));
        s.scene("ride", 19, |h| {
            h.face(left);
            ride(h, 1501, -60., 0.);
            ride(h, 1502, 60., 0.);
            ride(h, 1503, 0., -60.);
            ride(h, 1504, 0., 60.);
        });
        s.scene("idle", 19, |h| idle(h, left));
        for (seed, event) in [(1, 1019), (4, 1020)] {
            let name = format!("return-{seed}");
            let mut h = Host::open(s, &name, seed, T, T);
            reunion(&mut h, left, event);
            let mut trial = h.report();
            for (key, reduced) in [("reduced", true), ("short", false)] {
                let mut other = Host::open(s, &name, seed, T, T);
                no_reunion(&mut other, left, reduced);
                trial[key] = other.report();
            }
            s.trials.push(trial);
        }
    }
}
