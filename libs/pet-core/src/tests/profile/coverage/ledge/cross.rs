//! OPEN, PICK, VERIFY and in-flight checks use the same fixed pair of
//! synthetic banks. No retargeting, frame interpolation or menu polling.
use super::*;
use crate::pet::echo::pv_play_reset;

const OPEN: u32 = 7;
const AIR: u32 = 11;

fn banks(h: &mut Host, left: bool) -> [PvWindow; 2] {
    let bank = |id, x| PvWindow {
        id,
        left: x,
        top: 174.,
        right: x + 200.,
        bottom: 600.,
    };
    let rows = if left {
        [bank(1, 700.), bank(2, 468.)]
    } else {
        [bank(1, 100.), bank(2, 332.)]
    };
    enable(h);
    place(h, if left { 752. } else { 248. }, &rows);
    rows
}

fn menu(h: &mut Host, rows: &[PvWindow], left: bool) -> u64 {
    roam::scene(h, 2, &[]);
    assert_eq!(pv_play_reset(h.ctx, epoch(h.ctx)), 0);
    h.note("play_reset", json!(0));
    let menu = call(h, 0, OPEN, rows);
    assert_eq!((menu.phase, menu.directions), (1, if left { 1 } else { 2 }));
    menu.token
}

fn launch(h: &mut Host, rows: &[PvWindow], left: bool) -> u64 {
    let ticket = menu(h, rows, left);
    // Menu time is frozen. Only the selected direction can consume this ticket.
    let ready = call(h, ticket, if left { 8 } else { 9 }, rows);
    assert_eq!(ready.phase, 2);
    assert_ne!(ready.token, ticket);
    roam::scene(h, 1, &[]);
    let pick = h.now;
    let mut next = pick + 200;
    while h.frame().flags & flags::LEDGE_DUE == 0 {
        assert!(h.now - pick < 437);
        if h.now == next {
            assert_eq!(call(h, 0, SAMPLE, rows).token, ready.token);
            next += 200;
        }
        let f = h.frame();
        assert_eq!((h.support(), f.event), (1, 1712));
        h.sample(h.delay(&f).min(next - h.now));
    }
    assert!((420..=436).contains(&(h.now - pick)));
    let due = state(h);
    assert_eq!((due.phase, due.token), (3, ready.token));
    assert_eq!(h.support(), 1);
    let air = call(h, ready.token, VERIFY, rows);
    assert_eq!(air.phase, 4);
    assert_ne!(air.token, ticket);
    assert_ne!(air.token, ready.token);
    assert_eq!(air.contact_ms, 490);
    air.token
}

fn fly(h: &mut Host, token: u64, rows: &[PvWindow]) {
    let mut fresh = h.now;
    let start = h.now;
    while h.frame().flags & flags::CROSS_AIR != 0 {
        let f = h.frame();
        assert_eq!((f.event, h.support()), (1713, 0));
        assert!((1..=16).contains(&f.base.next_ms));
        assert!(h.now - start < 1000);
        let dt = h.delay(&f);
        let contact = state(h).contact_ms;
        if h.now + dt - fresh >= 80 || (contact > 0 && dt >= contact) {
            assert_eq!(call(h, token, AIR, rows).token, token);
            fresh = h.now;
        }
        h.sample(dt);
    }
    assert_eq!(state(h).phase, 0);
    assert_eq!(h.frame().flags & flags::AIRBORNE, 0);
}

pub(super) fn jump(h: &mut Host, left: bool) {
    let rows = banks(h, left);
    let first = h.samples.len();
    observe(h, &rows, 9);
    assert_eq!(h.support(), 1);
    let token = launch(h, &rows, left);
    let start = h.now;
    fly(h, token, &rows);
    let f = h.frame();
    assert_eq!((h.support(), f.event), (2, 1714));
    let x = if left {
        rows[1].right - 0.59 * h.body()
    } else {
        rows[1].left + 0.59 * h.body()
    };
    assert!((f.base.x + h.size / 2. - x).abs() < 1e-7);
    assert_eq!(f.base.y + h.foot(), rows[1].top);
    let elapsed = h.now - start;
    assert!((490..=506).contains(&elapsed));
    assert_eq!(h.life().quiet_left_ms, 300_350 - (elapsed - 490));
    call(h, 0, SAMPLE, &rows);
    h.advance(200);
    call(h, 0, SAMPLE, &rows);
    h.advance(150 - (elapsed - 490));
    assert_eq!(h.life().quiet_left_ms, 300_000);
    h.note(
        "landed",
        json!({"support":host::alias(h.support()),"quiet":h.life().quiet_left_ms}),
    );
    for code in 1711..=1714 {
        h.claim(first, code, json!({"left":left}));
    }
}

pub(super) fn controls(s: &Suite) {
    let mut h = Host::open(s, "stale", 19, T, T);
    let rows = banks(&mut h, false);
    observe(&mut h, &rows, 3);
    let old = menu(&mut h, &rows, false);
    assert_eq!(call(&mut h, old, 12, &[]).phase, 0);
    let new = menu(&mut h, &rows, false);
    assert_ne!(old, new);
    let frame = h.frame();
    let rejected = send(&h, old, 9, &rows).0;
    assert_eq!(rejected, api::REJECTED);
    assert_eq!(state(&h).token, new);
    assert_eq!(h.frame(), frame);
    control(
        &h,
        json!({"old_pick":rejected,"preserved":state(&h).token==new}),
    );
    assert_eq!(call(&mut h, new, 12, &[]).phase, 0);

    // Withdraw the target on the first in-flight sample. A lower ordinary
    // catch must be later and farther away, with no dedicated landing clip.
    let mut h = Host::open(s, "lower", 19, T, T);
    let rows = banks(&mut h, false);
    observe(&mut h, &rows, 9);
    let token = launch(&mut h, &rows, false);
    let start = h.now;
    let low = PvWindow {
        id: 3,
        left: 323.,
        top: 239.,
        right: 571.,
        bottom: 600.,
    };
    fly(&mut h, token, &[rows[0], low]);
    let f = h.frame();
    assert_eq!((h.support(), f.event), (3, 1117));
    assert!(h.now - start > 490);
    assert!(f.base.x + h.size / 2. > rows[1].left + 0.59 * h.body());
    assert_eq!(f.base.y + h.foot(), low.top);
    control(
        &h,
        json!({"flight_ms":h.now-start,"x":f.base.x,"y":f.base.y,"top":low.top}),
    );
}
