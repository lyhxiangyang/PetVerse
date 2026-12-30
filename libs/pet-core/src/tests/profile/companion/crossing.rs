use super::*;

const RIGHT: [PvWindow; 2] = [
    PvWindow {
        right: 760.,
        ..PAIR[0]
    },
    PvWindow {
        left: 788.,
        ..PAIR[1]
    },
];

fn perched(data: &[u8], size: u32, rows: &[PvWindow]) -> (FileDb, Replay) {
    let (file, h) = enrolled(data, 4, size, 7);
    seek(&h, rows, 60_000, |f| f.event == 1117).unwrap();
    assert_eq!(h.life().quiet_left_ms, 0);
    h.step(350);
    assert_eq!(h.step(0).event, 1000);
    ledge(&h, 0, l::SAMPLE, rows).unwrap();
    (file, h)
}

fn sample(h: &Replay, dt: u32, rows: &[PvWindow]) -> l::PvLedgeState {
    h.step(dt);
    ledge(h, 0, l::SAMPLE, rows).unwrap()
}

fn point(data: &[u8], size: u32, rows: &[PvWindow]) -> (FileDb, Replay) {
    let (file, h) = perched(data, size, rows);
    for dt in [400, 400, 199] {
        assert_eq!(sample(&h, dt, rows).phase, 0);
        assert_ne!(h.step(0).event, 1711);
    }
    let p = sample(&h, 1, rows);
    assert_eq!((p.phase, p.contact_ms), (l::PHASE_POINT, 480));
    assert_eq!(state(&h).phase, PHASE_IDLE);
    (file, h)
}

fn due(h: &Replay, rows: &[PvWindow]) -> l::PvLedgeState {
    let q = ledge_state(h);
    let (event, duration, phase) = match q.phase {
        l::PHASE_POINT => (1711, 480, l::PHASE_POINT_DUE),
        l::PHASE_READY => (1712, 420, l::PHASE_DUE),
        _ => panic!("unexpected stage {q:?}"),
    };
    let f = h.step(0);
    assert_eq!((f.event, f.zone_set), (event, 0));
    assert_eq!(ledge(h, q.token, l::VERIFY, rows), Err(REJECTED));
    assert_eq!(ledge_state(h), q);
    for ms in [200, duration - 201] {
        let s = sample(h, ms, rows);
        assert_eq!((s.token, s.phase), (q.token, q.phase));
    }
    if q.phase == l::PHASE_POINT {
        assert_eq!(ledge_state(h).contact_ms, 1);
    }
    let f = h.step(0);
    assert_eq!(f.flags & LEDGE_DUE, 0);
    assert_eq!(f.base.next_ms, 1);
    let final_frame = h.step(1);
    assert_eq!(final_frame.event, event);
    assert_ne!(final_frame.flags & LEDGE_DUE, 0);
    let due = ledge_state(h);
    assert_eq!(
        (due.phase, due.token, due.directions),
        (phase, q.token, q.directions)
    );
    due
}

fn verify(h: &Replay, rows: &[PvWindow], delay: u32) -> l::PvLedgeState {
    let old = due(h, rows);
    h.step(delay);
    let new = ledge(h, old.token, l::VERIFY, rows).unwrap();
    assert_ne!(new.token, old.token);
    assert_eq!(new.directions, old.directions);
    assert_eq!(
        new.phase,
        if old.phase == l::PHASE_POINT_DUE {
            l::PHASE_READY
        } else {
            l::PHASE_AIR
        }
    );
    assert_eq!(ledge(h, old.token, l::VERIFY, rows), Err(REJECTED));
    assert_eq!(ledge(h, old.token, l::MISS, &[]), Err(REJECTED));
    assert_eq!(ledge_state(h), new);
    new
}

fn launch() -> (FileDb, Replay, u64) {
    let (file, h) = point(BUNDLED, 96, &PAIR);
    verify(&h, &PAIR, 0);
    let air = verify(&h, &PAIR, 0);
    assert_eq!(air.contact_ms, 490);
    (file, h, air.token)
}

#[test]
fn both_banks_verify_independently_and_return_once_without_placement_or_bounce() {
    for data in [BUNDLED, QINGYA] {
        for size in [96, 104] {
            for (rows, origin, dir) in [(PAIR, 42, l::DIR_LEFT), (RIGHT, 41, l::DIR_RIGHT)] {
                let (_db, h) = point(data, size, &rows);
                assert_eq!((h.support(), ledge_state(&h).directions), (origin, dir));
                let r = verify(&h, &rows, 150);
                assert_eq!(r.phase, l::PHASE_READY);
                let air = verify(&h, &rows, 150);
                assert_eq!(h.support(), 0);
                assert_eq!(air.contact_ms, 490);
                assert_eq!(h.step(79).event, 1713);
                assert_eq!(ledge_state(&h).contact_ms, 411);
                let mut age = 79;
                while age < 490 {
                    let fresh = ledge(&h, air.token, l::AIR, &rows).unwrap();
                    assert_eq!(fresh.contact_ms, 490 - age);
                    let dt = (490 - age).min(80);
                    let f = h.step(dt);
                    age += dt;
                    assert_eq!(f.event, if age == 490 { 1714 } else { 1713 });
                }
                assert_eq!(h.support(), 83 - origin);
                assert_eq!(h.life().quiet_left_ms, 0);
                assert_eq!(h.step(349).event, 1714);
                assert_eq!(h.step(1).event, 1000);
                let elapsed = seek(&h, &rows, 115_000, |f| {
                    assert!(!(1711..=1714).contains(&f.event));
                    h.support() == 0
                })
                .unwrap();
                assert!((34_650..=105_000).contains(&elapsed), "{elapsed}");
                assert_ne!(h.step(0).flags & AIRBORNE, 0);
                seek(&h, &rows, 5000, |f| f.flags & AIRBORNE == 0).unwrap();
                assert_eq!(h.step(0).base.y, 720. - f64::from(size));
                assert_eq!(h.life().quiet_left_ms, 0);
                println!(
                    "pack={} size={size} dir={dir} 999/1000 point=480+150 ready=420+150 air={age} visit={elapsed} floor quiet=0",
                    if data == BUNDLED { "star" } else { "qingya" }
                );
            }
        }
    }
}

#[test]
fn any_veto_is_final_and_an_old_callback_never_changes_the_new_plan() {
    let changed = [
        PvWindow {
            bottom: PAIR[0].bottom - 0.001,
            ..PAIR[0]
        },
        PAIR[1],
    ];
    let blocker = PvWindow {
        id: 51,
        left: 490.,
        right: 491.,
        top: 180.,
        bottom: 240.,
    };
    for ready in [false, true] {
        for veto in 0..9 {
            let (_db, h) = point(BUNDLED, 96, &PAIR);
            if ready {
                verify(&h, &PAIR, 0);
            }
            let token = ledge_state(&h).token;
            match veto {
                0 => {
                    due(&h, &PAIR);
                    h.step(151);
                }
                1 => {
                    ledge(&h, token, l::MISS, &[]).unwrap();
                }
                2 => {
                    sample(&h, 1, &changed);
                    sample(&h, 0, &PAIR);
                }
                3 => {
                    sample(&h, 20, &[blocker, PAIR[0], PAIR[1]]);
                }
                4 => {
                    due(&h, &PAIR);
                    assert_eq!(ledge(&h, token, l::VERIFY, &changed), Err(REJECTED));
                }
                5 => {
                    due(&h, &PAIR);
                    assert_eq!(ledge(&h, token, l::VERIFY, &PAIR[..1]), Err(REJECTED));
                    assert_eq!(h.support(), 0);
                }
                6 => {
                    ledge(&h, 0, l::RESET, &[]).unwrap();
                }
                7 => {
                    ledge(&h, token, l::CANCEL, &[]).unwrap();
                }
                _ => {
                    sample(&h, 401, &PAIR);
                }
            }
            assert_eq!(ledge_state(&h).phase, 0, "ready={ready} veto={veto}");
            assert_eq!(ledge(&h, token, l::VERIFY, &PAIR), Err(REJECTED));
            assert_eq!(h.step(0).flags & CROSS_AIR, 0);
            assert_eq!(h.life().quiet_left_ms, 0);
        }
    }
}

#[test]
fn old_frame_pat_only_once_before_redraw_even_if_busy_or_hover_won_first() {
    for ready in [false, true] {
        for boundary in 0..5 {
            let (_db, h) = point(BUNDLED, 96, &PAIR);
            if ready {
                verify(&h, &PAIR, 0);
            }
            let old = ledge_state(&h);
            let display = h.step(0);
            assert_eq!(display.zone_set, 0);
            if boundary == 1 {
                h.command(14);
            }
            if boundary >= 2 {
                scene(&h, 2, &[]);
            }
            if boundary > 0 {
                assert_eq!(ledge_state(&h).phase, 0);
            }
            if boundary >= 3 {
                h.step(boundary - 3);
                assert_eq!(h.probe(&display, 0.5, 0.42), 0);
                continue;
            }
            let mut bad = display;
            bad.physical += 1;
            assert_eq!(h.probe(&bad, 0.5, 0.42), 0);
            let ticket = h.probe(&display, 0.5, 0.42);
            assert_ne!(ticket, 0);
            assert_eq!(h.probe(&display, 0.5, 0.42), 0);
            assert_eq!(ledge_state(&h).phase, 0);
            assert_eq!(ledge(&h, old.token, l::VERIFY, &PAIR), Err(REJECTED));
            assert!(h.commit(ticket) >= 0);
            assert_eq!(h.step(0).event, 1013);
            assert_eq!((h.life().calm_habit, h.life().play_habit), (1, 0));
        }
    }
}

#[test]
fn all_autonomous_falls_keep_origin_and_only_real_catch_restores_manual_protection() {
    for path in 0..11 {
        let (_file, h, token) = launch();
        let f = h.step(64);
        assert_eq!(f.event, 1713);
        match path {
            0 => {
                ledge(&h, 0, l::RESET, &[]).unwrap();
            }
            1 => unsafe { crate::pv_bounds(h.0, -10., -10., 1000., 720.) },
            2 => h.command(8),
            3 => h.command(5),
            4 => h.command(9),
            5 => h.command(11),
            6 => {
                let barrier = PvWindow {
                    id: 10,
                    left: 490.,
                    right: 491.,
                    top: 160.,
                    bottom: 300.,
                };
                ledge(&h, token, l::AIR, &[barrier, PAIR[0], PAIR[1]]).unwrap();
            }
            7 => {
                ledge(&h, token, l::MISS, &[]).unwrap();
                h.step(151);
            }
            8 => {
                let low = PvWindow {
                    id: 99,
                    left: 200.,
                    right: 540.,
                    top: 375.,
                    bottom: 600.,
                };
                let rows = [PAIR[1], low];
                let q = ledge(&h, token, l::AIR, &rows).unwrap();
                assert!(q.contact_ms > 0);
                seek(&h, &rows, 1500, |f| f.event == 1117).unwrap();
                assert_eq!(h.support(), 99);
                assert_eq!(h.life().quiet_left_ms, 0);
                continue;
            }
            9 => {
                h.command(14);
                scene(&h, 2, &[]);
                assert_eq!(ledge_state(&h).token, token);
                h.drag(f.base.x, f.base.y);
                assert_eq!(h.step(0).event, 1101);
                h.release(300., 624., 0., 0.);
                assert_eq!(h.life().quiet_left_ms, 300_350);
                continue;
            }
            _ => {
                assert_eq!(
                    unsafe { crate::life::pv_life_sync(h.0, super::super::T, 1, 1) },
                    0
                );
                assert_eq!(
                    unsafe { crate::life::pv_life_sync(h.0, super::super::T, 1, 0) },
                    0
                );
            }
        }
        if path != 7 {
            assert_eq!(h.step(0).flags & CROSS_AIR, 0, "path {path}");
        }
        let frame = h.step(2000);
        assert_eq!(frame.flags & AIRBORNE, 0);
        assert_eq!(h.support(), 0);
        assert_eq!(h.life().quiet_left_ms, 0, "path {path}");
    }
}

#[test]
fn personality_changes_the_same_opportunity_and_a_declined_point_can_still_be_patted() {
    for data in [BUNDLED, QINGYA] {
        for (seed, axes, expected) in [(4, (84, 91), l::PHASE_POINT), (26, (3, 7), l::PHASE_IDLE)] {
            let (_db, h) = enrolled(data, seed, 96, 7);
            assert_eq!((h.life().activity, h.life().curiosity), axes);
            let at = seek(&h, &PAIR, 70_000, |f| f.event == 1711).unwrap();
            assert_eq!(ledge_state(&h).phase, expected);
            let frame = h.step(0);
            scene(&h, 2, &[]);
            let t = h.probe(&frame, 0.5, 0.42);
            assert_ne!(t, 0, "seed={seed}");
            assert_eq!(h.probe(&frame, 0.5, 0.42), 0);
            assert!(h.commit(t) >= 0);
            assert_eq!(h.step(0).event, 1013);
            println!("seed={seed} axes={axes:?} point={at} phase={expected}");
        }
    }
}

#[test]
fn a_changed_bank_restarts_the_full_stability_interval() {
    for loss in [false, true] {
        let (_db, h) = perched(BUNDLED, 96, &PAIR);
        sample(&h, 400, &PAIR);
        sample(&h, 400, &PAIR);
        let changed = [
            PvWindow {
                bottom: PAIR[0].bottom - 0.001,
                ..PAIR[0]
            },
            PAIR[1],
        ];
        if loss {
            ledge(&h, 0, l::MISS, &[]).unwrap();
        }
        sample(&h, 199, &changed);
        for dt in [1, 399, 400, 199] {
            assert_eq!(sample(&h, dt, &changed).phase, 0);
            assert_ne!(h.step(0).event, 1711);
        }
        assert_eq!(sample(&h, 1, &changed).phase, l::PHASE_POINT);
    }
}

#[test]
fn preflight_waits_fifteen_seconds_from_the_actual_end_of_ground_play() {
    for delay in [14_999, 15_000] {
        let (_file, h) = enrolled(BUNDLED, 4, 96, 7);
        assert_eq!(
            seek(&h, &[], 60_000, |_| state(&h).phase == PHASE_BUBBLE_OFFER),
            Some(50_367)
        );
        h.step(5000);
        assert_eq!(state(&h).phase, 0);
        let arrival = seek(&h, &PAIR, 80_000, |f| f.event == 1117).unwrap();
        assert_eq!((arrival, h.support()), (7598, 41));
        // Report BUSY while already supported, then show the same
        // two banks for exactly one second before the trial.
        scene(&h, 2, &[]);
        h.step(delay - arrival - 1000);
        scene(&h, 1, &[]);
        for dt in [0, 400, 400, 199, 1] {
            sample(&h, dt, &PAIR);
        }
        println!(
            "ground ended {delay} ms ago, energy={} phase={}",
            h.life().energy,
            ledge_state(&h).phase
        );
        assert_eq!(h.life().energy, 51);
        assert_eq!(h.step(0).event, 1711);
        assert_eq!(
            ledge_state(&h).phase,
            if delay < 15_000 {
                l::PHASE_IDLE
            } else {
                l::PHASE_POINT
            }
        );
    }
}

#[test]
fn failed_flight_still_needs_120_seconds_awake_and_45_energy_for_the_next_takeoff() {
    use crate::{life::pv_life_sync, pet::echo};
    for (deadline, minutes, energy, phase) in [
        (119_999, 18, 45, l::PHASE_IDLE),
        (120_000, 15, 44, l::PHASE_IDLE),
        (120_000, 18, 45, l::PHASE_POINT),
    ] {
        let (_db, h) = enrolled(BUNDLED, 4, 96, 7);
        let start = seek(&h, &PAIR, 60_000, |f| f.event == 1713).unwrap();
        ledge(&h, ledge_state(&h).token, l::MISS, &[]).unwrap();
        h.step(2000);
        assert_eq!((h.support(), h.life().quiet_left_ms), (0, 0));
        assert_eq!(h.step(0).base.y, 624.);
        let at = 2000 + seek(&h, &PAIR, 110_000, |f| f.event == 1117).unwrap();
        assert_eq!(h.support(), 41);

        // Sleep at touchdown, before the new visit begins. Real offline
        // recovery affects energy, never the awake launch cooldown.
        scene(&h, 2, &[]);
        let clock = super::super::T + i64::from(start + at);
        assert_eq!(unsafe { pv_life_sync(h.0, clock, 0, 1) }, 0);
        assert_eq!(
            unsafe { pv_life_sync(h.0, clock + minutes * 60_000, 0, 0) },
            0
        );
        h.step(350);
        // Ordinary panels keep the actor still until the last second.
        let mut wait = deadline - at - 350 - 1000;
        let mut out = echo::PvEchoState::default();
        while wait != 0 {
            assert_eq!(
                unsafe { echo::pv_echo(h.0, epoch(h.0), 0, echo::OPEN, &mut out) },
                0
            );
            let dt = wait.min(8000);
            h.step(dt);
            wait -= dt;
            assert_eq!(
                unsafe { echo::pv_echo(h.0, epoch(h.0), out.token, echo::CLOSE, &mut out) },
                0
            );
        }
        let edge = h.step(0).base.x + 111.;
        let narrow = PvWindow {
            right: edge,
            ..PAIR[0]
        };
        let other = PvWindow {
            left: edge + 26.,
            ..PAIR[1]
        };
        scene(&h, 1, &[]);
        for dt in [0, 400, 400, 199, 1] {
            sample(&h, dt, &[narrow, other]);
        }
        assert_eq!(h.step(0).event, 1711);
        assert_eq!(h.life().energy, energy);
        assert_ne!(h.life().mind, 2);
        assert_eq!(ledge_state(&h).phase, phase);
        println!("elapsed={deadline} awake, {minutes} min asleep, energy={energy} phase={phase}");
    }
}

#[test]
fn reset_after_transfer_and_an_intervening_catch_cannot_unlock_another_jump() {
    for kind in 0..3 {
        let (_db, h, token) = launch();
        let lower = PvWindow {
            id: 99,
            left: 200.,
            right: 487.,
            top: 375.,
            bottom: 600.,
        };
        let other = PvWindow {
            top: 375.,
            ..PAIR[1]
        };
        let rows = if kind == 2 { [lower, other] } else { PAIR };
        ledge(&h, token, l::AIR, &rows).unwrap();
        seek(&h, &rows, 2000, |f| f.flags & AIRBORNE == 0).unwrap();
        assert_eq!(h.support(), if kind == 2 { 99 } else { 41 });
        if kind != 0 {
            ledge(&h, 0, l::RESET, &[]).unwrap();
        }
        // Before landing settles, RESET cannot rely on the next Visit's
        // pointed bit. A fresh visit is constructed at the 350 ms boundary.
        h.step(350);
        let reverse = seek(&h, &rows, 20_000, |f| (1711..=1714).contains(&f.event));
        assert_eq!(reverse, None);
        assert_eq!(h.life().quiet_left_ms, 0);
    }
}
