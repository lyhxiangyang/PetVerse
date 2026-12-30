//! One opt-in SINGLE identity per run. Tickets, stamps and epochs stay
//! local. The log names the two presses by order, never by their raw IDs.
mod controls;
mod grids;
mod press;
mod scope;

use super::*;
use crate::pet::chain::{PvChainState as Hint, pv_chain, pv_chain_api_version};
use press::{Press, drawn};
use std::ptr;

struct Rule {
    from: &'static str,
    point: [f64; 2],
    rect: usize,
    first_ms: u32,
    to: &'static str,
    anchor: [f64; 2],
    mark: u32,
    event: u32,
}

fn rules(star: bool) -> [Rule; 2] {
    let (a, b, target, mark) = if star {
        (
            ("wing", [65., 156.], 1, 1000),
            ("paw", [95., 223.], 3, 400),
            ("paw", [95., 223.]),
            1u32,
        )
    } else {
        (
            ("umbrella", [75., 184.], 2, 2440),
            ("boots", [127.5, 227.5], 3, 915),
            ("sprout", [128.5, 80.5]),
            3u32,
        )
    };
    let rule = |(from, point, rect, first_ms), (to, anchor), offset: u32| Rule {
        from,
        point,
        rect,
        first_ms,
        to,
        anchor,
        mark: mark + offset,
        event: 1801 + offset,
    };
    [rule(a, target, 0), rule(b, (b.0, b.1), 1)]
}

fn call(ctx: Handle, op: u32, token: u64, frame: Option<&PvFrameEx>, rc: i32) -> Hint {
    let mut out = Hint {
        token: 1,
        phase: 1,
        ..Hint::default()
    };
    let displayed = frame.map_or(ptr::null(), ptr::from_ref);
    assert_eq!(
        unsafe { pv_chain(ctx, epoch(ctx), token, op, displayed, &mut out) },
        rc
    );
    if rc != 0 || out.phase == 0 {
        assert_eq!(out, Hint::default());
    } else {
        assert_ne!(out.token, 0);
    }
    out
}

fn state(h: &Host) -> Hint {
    call(h.ctx, 0, 0, None, 0)
}

pub(super) fn empty(h: &Host) {
    assert_eq!(state(h), Hint::default());
}

// Check each scheduled draw. Sampling only the settled frame could
// overlook an accidental READY that had expired before the final read.
pub(super) fn without_hint(h: &mut Host, ms: u32) {
    let end = h.now + ms;
    while h.now < end {
        empty(h);
        h.sample(h.delay(&h.frame()).min(end - h.now));
    }
    empty(h);
}

pub(super) fn enable(h: &mut Host) {
    assert_eq!(pv_chain_api_version(), 1);
    assert_eq!(call(h.ctx, 1, 0, None, 0), Hint::default());
    h.note("chain_enable", json!(1));
}

const BLOCKED: u32 = flags::HOVER_PENDING
    | flags::HOVER_GREETING
    | flags::HOVER_ELIGIBLE
    | flags::INVITING
    | flags::CAN_ACCEPT;

// Consume the real animation and every return transition, including the
// tuck-to-front join. A missing READY fails at the first eligible frame.
fn start(h: &mut Host, rule: &Rule, left: bool, mode: u32, export: bool) -> Hint {
    h.face(left);
    if mode != 0 {
        h.cmd(mode);
    }
    enable(h);
    let mut point = rule.point.map(|p| p / 256.);
    if h.frame().base.facing_left != 0 {
        point[0] = 1. - point[0];
    }
    let first = Press::down(h, &h.frame(), 1, point, rule.from);
    let start = h.now;
    let from = h.samples.len();
    first.commit(h, 1014);
    let zone = if h.book.name == "starmoon" {
        "front"
    } else {
        "seated"
    };
    loop {
        let f = h.frame();
        assert_eq!(f.flags & BLOCKED, 0);
        assert_eq!(h.book.faces_left(f.base.facing_left), left);
        if f.event == 1000 && f.flags & flags::TRANSITION == 0 {
            break;
        }
        empty(h);
        let dt = h.delay(&f);
        if f.event == 1014 {
            assert!(h.now - start < rule.first_ms);
            assert_eq!(f.flags & flags::TRANSITION, 0);
        } else {
            assert_eq!(
                (f.event, f.zone_set, f.flags & flags::TRANSITION),
                (1000, 0, flags::TRANSITION)
            );
            assert_eq!((rule.mark, mode), (2, 0));
            h.note("return_join", json!({"frame":drawn(h, &f, None),"ms":dt}));
        }
        assert!((1..=rule.first_ms + 185).contains(&dt));
        assert!(h.now + dt <= start + rule.first_ms + 185);
        h.sample(dt);
    }
    let ready = state(h);
    let f = h.frame();
    let [x, v] = rule.anchor.map(|p| p / 256.);
    let u = if f.base.facing_left != 0 { 1. - x } else { x };
    assert_eq!(
        (ready.phase, ready.mark, ready.event, ready.u, ready.v),
        (1, rule.mark, rule.event, u, v)
    );
    assert!((234..=250).contains(&ready.left_ms));
    assert!((1..=ready.left_ms).contains(&f.base.next_ms));
    let join = h.now - start - rule.first_ms - (250 - ready.left_ms);
    assert_eq!(join, if rule.mark == 2 && mode == 0 { 125 } else { 0 });
    h.note(
        "chain_ready",
        json!({"phase":ready.phase,"mark":ready.mark,"event":ready.event,
        "at":[ready.u,ready.v],"remaining":ready.left_ms,"join_ms":join,
        "frame":drawn(h,&f,Some([u,v]))}),
    );
    if export {
        h.claim_mode(
            from,
            1014,
            json!({"zone":zone,"rect":rule.rect,"part":rule.from}),
            mode,
        );
    }
    ready
}

fn present(h: &mut Host, ready: Hint) -> Hint {
    let f = h.frame();
    assert_eq!(
        (
            f.event,
            f.flags & (flags::TAPPABLE | flags::TRANSITION | BLOCKED)
        ),
        (1000, flags::TAPPABLE)
    );
    assert_ne!(f.zone_set, 0);
    let frame = drawn(h, &f, Some([ready.u, ready.v]));
    assert_eq!(state(h), ready);
    let shown = call(h.ctx, 2, ready.token, Some(&f), 0);
    assert_eq!(
        shown,
        Hint {
            phase: 2,
            left_ms: 6000,
            ..ready
        }
    );
    assert_eq!(state(h), shown);
    h.note(
        "chain_present",
        json!({"phase":shown.phase,"remaining":shown.left_ms,
        "same_token":shown.token==ready.token,"frame":frame}),
    );
    shown
}

fn play(h: &mut Host, rule: &Rule, left: bool, mode: u32) {
    let ready = start(h, rule, left, mode, true);
    let shown = present(h, ready);
    // Keep a real pointer over the target past the normal 200ms dwell.
    h.cmd(14);
    let origin = h.now;
    let quiet = h.life().quiet_left_ms;
    assert!(quiet > 10_000);
    for deadline in [250, 5999] {
        while h.now < origin + deadline {
            let f = h.frame();
            let ms = 6000 - (h.now - origin);
            assert_eq!(
                state(h),
                Hint {
                    left_ms: ms,
                    ..shown
                }
            );
            assert_eq!(
                (f.event, f.flags & (BLOCKED | flags::TRANSITION)),
                (1000, 0)
            );
            assert_ne!(f.zone_set, 0);
            assert!((1..=ms).contains(&f.base.next_ms));
            if mode != 0 {
                assert_eq!(f.base.next_ms, ms);
            }
            h.book.draw(&f, Some([shown.u, shown.v]));
            h.sample(h.delay(&f).min(origin + deadline - h.now));
        }
        let current = state(h);
        assert_eq!(
            current,
            Hint {
                left_ms: 6000 - deadline,
                ..shown
            }
        );
        h.note(
            "chain_hover",
            json!({"phase":current.phase,"remaining":current.left_ms,
            "frame":drawn(h,&h.frame(),Some([shown.u,shown.v]))}),
        );
    }
    let f = h.frame();
    assert_eq!(f.base.next_ms, 1);
    // In the paused run catch on the other, equally valid paw.
    let point = if rule.to == "paw" && mode == 5 {
        [
            if f.base.facing_left != 0 { 93.5 } else { 162.5 } / 256.,
            221.5 / 256.,
        ]
    } else {
        [shown.u, shown.v]
    };
    let second = Press::down(h, &f, 2, point, rule.to);
    let pending = h.samples.len();
    h.advance(320);
    assert!(
        h.samples[pending..]
            .iter()
            .all(|s| s.frame.event == 1000 && s.frame.flags & BLOCKED == 0)
    );
    empty(h);
    second.commit(h, rule.event);
    let from = h.samples.len();
    without_hint(h, 2000);
    h.claim_mode(
        from,
        rule.event,
        json!({"from":rule.from,"to":rule.to,"left":left}),
        mode,
    );
    assert_eq!(h.frame().event, 1000);
    empty(h);
    assert_eq!(h.life().quiet_left_ms, quiet - (h.now - origin));
    h.note(
        "chain_end",
        json!({"event":h.frame().event,"quiet":[quiet,h.life().quiet_left_ms]}),
    );
}

pub(super) fn run(s: &mut Suite) {
    scope::compare(s);
    for rule in rules(s.book.name == "starmoon") {
        for left in [true, false] {
            let capture = |mode| {
                let mut h = Host::open(s, s.book.names[&rule.event], 19, T, T);
                play(&mut h, &rule, left, mode);
                h.report()
            };
            let mut trial = capture(0);
            trial["reduced"] = capture(9);
            trial["paused"] = capture(5);
            trial["controls"] = controls::run(s, &rule, left);
            s.trials.push(trial);
        }
    }
}
