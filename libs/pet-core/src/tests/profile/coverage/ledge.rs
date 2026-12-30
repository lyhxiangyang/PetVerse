//! Exercise the opt-in SINGLE path with synthetic window rectangles only.
//! Tokens stay local. The trace records their presence and turnover.
mod cross;
mod stay;

use super::*;
use crate::pet::ledge::{PvLedgeState, pv_ledge, pv_ledge_api_version};
pub(super) use stay::after_lift;

const SAMPLE: u32 = 5;
const VERIFY: u32 = 10;
const WIDE: PvWindow = PvWindow {
    id: 1,
    left: 100.,
    top: 360.,
    right: 900.,
    bottom: 600.,
};

pub(super) fn send(h: &Host, token: u64, op: u32, rows: &[PvWindow]) -> (i32, PvLedgeState) {
    let mut out = PvLedgeState::default();
    let data = if rows.is_empty() {
        std::ptr::null()
    } else {
        rows.as_ptr()
    };
    let rc = unsafe {
        pv_ledge(
            h.ctx,
            epoch(h.ctx),
            token,
            op,
            data,
            rows.len() as u32,
            &mut out,
        )
    };
    assert_eq!(out.reserved, 0);
    assert_eq!(out.token == 0, out.phase == 0);
    if rc != 0 {
        assert_eq!((out.phase, out.directions, out.contact_ms), (0, 0, 0));
    }
    (rc, out)
}

pub(super) fn state(h: &Host) -> PvLedgeState {
    let (rc, out) = send(h, 0, 1, &[]);
    assert_eq!(rc, 0);
    out
}

#[track_caller]
fn call(h: &mut Host, token: u64, op: u32, rows: &[PvWindow]) -> PvLedgeState {
    let before = state(h);
    let (rc, out) = send(h, token, op, rows);
    assert_eq!(
        rc, 0,
        "{} op {op} at {} from phase {}",
        h.scene, h.now, before.phase
    );
    let frame = h.frame();
    assert_eq!(out, state(h));
    h.note(
        "ledge",
        json!({
            "op":op,"rc":rc,"windows":host::window_data(rows),"from":before.phase,
            "ticket":token!=0,"changed":before.token!=out.token,"phase":out.phase,
            "directions":out.directions,"contact_ms":out.contact_ms,"event":frame.event,
            "flags":frame.flags,"support":host::alias(h.support()),"x":frame.base.x,"y":frame.base.y
        }),
    );
    out
}

// Keep live negative controls in the --nocapture log, distinct from
// positive two-cell witnesses and the verifier's in-memory mutations.
fn control(h: &Host, detail: Value) {
    let events: BTreeSet<_> = h.samples.iter().map(|s| s.frame.event).collect();
    println!(
        "control {}",
        json!({"pack":h.book.name,"size":h.size,"clock":if h.display {"60hz"} else {"next"},
        "scene":h.scene,"at":h.now,"events":events,"last":h.frame().event,
        "support":host::alias(h.support()),"detail":detail})
    );
}

pub(super) fn enable(h: &mut Host) {
    assert_eq!(pv_ledge_api_version(), 1);
    assert_eq!(call(h, 0, 2, &[]).phase, 0);
}

fn release_on(h: &mut Host, center: f64, rows: &[PvWindow]) {
    let x = center - h.size / 2.;
    let y = rows.iter().find(|w| w.id == 1).unwrap().top - h.foot();
    h.drag(x, 240.);
    h.windows(rows);
    h.release(x, y + 3., 0., 0.);
    assert_eq!((h.frame().event, h.support()), (1116, 1));
    assert_eq!((h.frame().base.x, h.frame().base.y), (x, y));
    roam::scene(h, 1, &[]);
}

fn place(h: &mut Host, center: f64, rows: &[PvWindow]) {
    release_on(h, center, rows);
    settle(h, rows, 1116);
}

fn settle(h: &mut Host, rows: &[PvWindow], event: u32) {
    let first = h.samples.len();
    call(h, 0, SAMPLE, rows);
    h.advance(200);
    call(h, 0, SAMPLE, rows);
    h.advance(150);
    h.claim(first, event, Value::Null);
    assert_eq!(h.support(), 1);
    assert_eq!(
        h.life().quiet_left_ms,
        if event == 1116 { 300_000 } else { 0 }
    );
}

// Every observation is a fresh host call, including equal rectangles.
// Never infer a stable interval from a single capture and a timer.
fn observe(h: &mut Host, rows: &[PvWindow], count: usize) {
    for _ in 0..count {
        call(h, 0, SAMPLE, rows);
        assert_eq!(h.support(), 1);
        h.advance(200);
    }
}

fn sides(h: &mut Host, left: bool, both: bool) {
    // Start looking away so a stale drawing direction fails both mirrors.
    h.face(!left);
    enable(h);
    let front = PvWindow {
        id: 2,
        left: 0.,
        top: 300.,
        right: 300.,
        bottom: 600.,
    };
    let mut wide = [front, WIDE];
    // Balance needs both margins narrow but only one actual contraction.
    // Start with the opposite margin small to avoid a two-way tie.
    if both {
        if left {
            wide[1].right = 500. + 0.65 * h.body();
        } else {
            wide[0].right = 500. - 0.65 * h.body();
        }
    }
    place(h, 500., &wide);
    let mut narrow = wide;
    // The body has radius 0.5B. Leave 0.15B free on each contracted
    // side. A.left never moves, so the original support cannot translate.
    if left {
        narrow[0].right = 500. - 0.65 * h.body();
    } else {
        narrow[1].right = 500. + 0.65 * h.body();
    }
    let start = h.samples.len();
    observe(h, &wide, 3);
    observe(h, &narrow, 6);
    observe(h, &wide, 5);
    let events = if both { &[1703][..] } else { &[1701, 1702][..] };
    let mut seen: Vec<_> = h.samples[start..]
        .iter()
        .map(|s| {
            assert_eq!(s.frame.base.x + h.size / 2., 500.);
            assert_eq!(s.frame.base.y + h.foot(), WIDE.top);
            assert_eq!(s.support, 1);
            s.frame.event
        })
        .collect();
    seen.dedup();
    seen.retain(|&e| e >= 1701);
    assert_eq!(seen, events);
    for &event in events {
        h.claim(start, event, json!({"left":left}));
    }
}

fn boundary(s: &Suite) {
    let mut h = Host::open(s, "side-boundary", 19, T, T);
    enable(&mut h);
    place(&mut h, 500., &[WIDE]);
    call(&mut h, 0, SAMPLE, &[WIDE]);
    h.advance(300);
    call(&mut h, 0, SAMPLE, &[WIDE]);
    let tight = [PvWindow {
        right: 500. + 0.65 * h.body(),
        ..WIDE
    }];
    h.advance(100);
    call(&mut h, 0, SAMPLE, &tight);
    h.advance(299);
    call(&mut h, 0, SAMPLE, &tight);
    let at_299 = h.frame().event;
    assert_ne!(at_299, 1701);
    h.advance(1);
    let timer = h.frame().event;
    assert_ne!(timer, 1701, "a timer is not a geometry check");
    call(&mut h, 0, SAMPLE, &tight);
    assert_eq!(h.frame().event, 1701);
    control(
        &h,
        json!({"at299":at_299,"timer300":timer,"sample300":h.frame().event}),
    );
    // Reverse a transient contraction before its first confirmation.
    let mut h = Host::open(s, "side-noise", 19, T, T);
    enable(&mut h);
    place(&mut h, 500., &[WIDE]);
    observe(&mut h, &[WIDE], 3);
    let start = h.samples.len();
    call(&mut h, 0, SAMPLE, &tight);
    h.advance(299);
    observe(&mut h, &[WIDE], 5);
    assert!(h.samples[start..].iter().all(|s| s.frame.event < 1701));
    control(
        &h,
        json!({"narrow_ms":299,"observed":h.samples.len()-start}),
    );
}

pub(super) fn run(s: &mut Suite) {
    boundary(s);
    stay::controls(s);
    cross::controls(s);
    for left in [true, false] {
        s.scene("side", 19, |h| sides(h, left, false));
        s.scene("balance", 19, |h| sides(h, left, true));
        s.scene("fish", 4, |h| stay::wide(h, left, false));
        s.scene("nap", 20, |h| stay::wide(h, left, true));
        s.scene("nest", 19, |h| stay::corner(h, left));
        s.scene("cross", 19, |h| cross::jump(h, left));
    }
}
