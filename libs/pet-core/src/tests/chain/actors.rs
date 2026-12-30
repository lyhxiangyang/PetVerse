use super::*;
use crate::{
    pack::{BUNDLED, QINGYA},
    pet::{echo, ledge},
    pv_roam_scene,
    tests::TestPack,
};

struct Pairing {
    bytes: &'static [u8],
    from: [f64; 2],
    to: [f64; 2],
    mark: u32,
    first: (u32, u32),
    end: (u32, u32, u32),
}

const CASES: [Pairing; 4] = [
    Pairing {
        bytes: BUNDLED,
        from: [65., 156.],
        to: [95., 223.],
        mark: 1,
        first: (25, 1000),
        end: (81, 1120, 253),
    },
    Pairing {
        bytes: BUNDLED,
        from: [162.5, 221.5],
        to: [95., 223.],
        mark: 2,
        first: (2, 400),
        end: (82, 1120, 254),
    },
    Pairing {
        bytes: QINGYA,
        from: [75., 184.],
        to: [128.5, 80.5],
        mark: 3,
        first: (31, 2440),
        end: (93, 1170, 204),
    },
    Pairing {
        bytes: QINGYA,
        from: [127.5, 227.5],
        to: [127.5, 227.5],
        mark: 4,
        first: (13, 915),
        end: (94, 1130, 206),
    },
];

fn start(h: &Replay, case: &Pairing) -> u32 {
    let ticket = probe(h, case.from[0] / 256., case.from[1] / 256.);
    empty(h);
    assert_eq!(h.commit(ticket), 0);
    let f = h.step(0);
    assert_eq!((f.event, f.base.action), (1014, case.first.0));
    h.command(14);
    assert_eq!(h.step(case.first.1 - 1).event, 1014);
    empty(h);
    let mut returned = h.step(1);
    let mut join = 0;
    while returned.flags & TRANSITION != 0 {
        assert_eq!(returned.zone_set, 0);
        empty(h);
        let dt = returned.base.next_ms;
        assert!((1..=42).contains(&dt));
        join += dt;
        assert!(join <= 167);
        returned = h.step(dt);
    }
    assert_eq!(returned.event, 1000);
    assert_eq!(state(h).left_ms, 250);
    join
}

#[test]
fn both_sizes_flips_and_motion_settings_hold_only_the_return_and_real_shown_window() {
    for case in CASES {
        let actor = TestPack::new(case.bytes);
        for size in [96, 104] {
            for flip in [false, true] {
                for setting in [0, 5, 9] {
                    let h = Replay::with_pack(&actor);
                    if size == 104 {
                        h.command(8);
                    }
                    h.command(13);
                    if !flip {
                        h.release(420., 720. - f64::from(size), 320., 0.);
                        h.step(800);
                        assert!(h.life().quiet_left_ms > 0);
                    }
                    if setting != 0 {
                        h.command(setting);
                    }
                    enable(&h);
                    let before = h.life().quiet_left_ms;
                    let join = start(&h, &case);
                    assert_eq!(join > 0, case.mark == 2 && setting == 0);
                    let hint = present(&h);
                    let x = case.to[0] / 256.;
                    assert_eq!(
                        (hint.u, hint.v, hint.mark),
                        (if flip { 1. - x } else { x }, case.to[1] / 256., case.mark)
                    );
                    let event = if case.mark % 2 == 0 { 1802 } else { 1801 };
                    assert_eq!(hint.event, event);
                    let mut time = 0;
                    while time < 5999 {
                        let f = h.step(0);
                        assert!(f.base.next_ms > 0 && f.base.next_ms <= 6000 - time);
                        if setting != 0 {
                            assert_eq!(f.base.next_ms, 6000 - time);
                        }
                        assert_eq!(
                            (f.event, f.base.size, f.base.facing_left),
                            (1000, f64::from(size), flip as u32)
                        );
                        assert_eq!(
                            f.flags & (TRANSITION | HOVER_PENDING | INVITING | HOVER_GREETING),
                            0
                        );
                        assert_ne!(f.zone_set, 0);
                        let dt = f.base.next_ms.min(5999 - time);
                        h.step(dt);
                        time += dt;
                        assert_eq!(state(&h).left_ms, 6000 - time);
                    }
                    let t = if case.bytes == BUNDLED {
                        probe(&h, 162.5 / 256., 221.5 / 256.)
                    } else {
                        h.probe(&h.step(0), hint.u, hint.v)
                    };
                    assert_ne!(t, 0);
                    assert_eq!(h.step(325).event, 1000);
                    assert_eq!(h.commit(t), 0);
                    let first = h.step(0);
                    assert_eq!(
                        (first.event, first.base.action, first.zone_set),
                        (event, case.end.0, 0)
                    );
                    if setting == 9 {
                        assert_eq!(first.physical, case.end.2);
                    }
                    assert_eq!(h.step(case.end.1 - 1).event, event);
                    assert_eq!(h.step(1).event, 1000);
                    empty(&h);
                    assert_eq!(
                        h.life().quiet_left_ms,
                        before.saturating_sub(case.first.1 + join + 5999 + 325 + case.end.1)
                    );
                }
            }
        }
    }
}

#[test]
fn any_exposed_pose_can_start_but_only_a_complete_natural_return_may_offer() {
    for (index, command, dt, from) in [(0, 14, 200, [61.5, 152.5]), (2, 4, 200, [81.5, 182.5])] {
        let case = &CASES[index];
        let h = Replay::with_pack(&TestPack::new(case.bytes));
        h.command(13);
        enable(&h);
        h.command(command);
        let f = h.step(dt);
        assert_ne!(f.event, 1000);
        assert_ne!(f.zone_set, 0);
        assert_eq!(h.commit(probe(&h, from[0] / 256., from[1] / 256.)), 0);
        assert_eq!(h.step(0).base.action, case.first.0);
        h.step(case.first.1);
        assert_eq!(present(&h).mark, case.mark);
        h.perform(0);
        assert_eq!(h.step(0).event, 1016);
        empty(&h);
    }
    let h = Replay::local();
    h.command(13);
    enable(&h);
    for dt in [1, 399, 400, 410] {
        assert_eq!(h.commit(probe(&h, 95. / 256., 223. / 256.)), 0);
        let f = h.step(dt);
        if dt >= 400 {
            assert_ne!(f.flags & TRANSITION, 0);
        }
        call(&h, 0, RESET, None).unwrap();
        h.step(600 - dt);
        empty(&h);
    }
}

#[test]
fn ledge_and_echo_boundaries_preserve_ordinary_input_and_prevent_stale_pairs() {
    let h = Replay::local();
    h.command(13);
    enable(&h);
    let e = epoch(h.0);
    let mut drum = echo::PvEchoState::default();
    let mut ledge = ledge::PvLedgeState::default();
    let run = |op| unsafe { pv_roam_scene(h.0, e, op, ptr::null(), 0) };
    assert_eq!(run(1), 0);
    assert_eq!(
        unsafe { ledge::pv_ledge(h.0, e, 0, ledge::FIXTURE, ptr::null(), 0, &mut ledge) },
        0
    );
    start(&h, &CASES[0]);
    let hint = present(&h);
    assert_eq!(
        unsafe { echo::pv_echo(h.0, e, 0, echo::OPEN, &mut drum) },
        0
    );
    empty(&h);
    let t = probe(&h, 95. / 256., 223. / 256.);
    assert_ne!(t, 0);
    assert_eq!(
        unsafe { echo::pv_echo(h.0, e, drum.token, echo::CLOSE, &mut drum) },
        0
    );
    assert_eq!(h.commit(t), 0);
    assert_eq!(h.step(0).event, 1014);
    h.step(567);
    let new = present(&h);
    assert_ne!(new.token, hint.token);
    assert_eq!(run(2), 0);
    assert_eq!(
        unsafe { ledge::pv_ledge(h.0, e, 0, ledge::OPEN, ptr::null(), 0, &mut ledge) },
        REJECTED
    );
    empty(&h);
}
