use super::*;
use crate::windows::foot;

fn ledge(id: u64, left: f64, top: f64, right: f64) -> PvWindow {
    PvWindow {
        id,
        left,
        top,
        right,
        bottom: 719.,
    }
}

fn second(h: &Host, rows: &[PvWindow]) {
    h.probe();
    h.send(FRESH, rows);
    h.request(350);
    h.send(FRESH, rows);
}

#[test]
fn exposed_body_headroom_and_distance_gate_the_whole_candidate() {
    for size in [96, 104] {
        let s = f64::from(size);
        let b = s * 5. / 6.;
        let low = 720. - s + foot(s) - 0.4 * b;
        let narrow = ledge(21, 600., low, 600. + 1.18 * b - 0.01);
        let just = ledge(21, 600., low, 600. + 1.18 * b + 0.01);
        let top = ledge(22, 580., foot(s) - 0.01, 930.);
        let out_of_reach = ledge(23, 0., 240., 1.18 * b + 0.1);
        let too_low = ledge(24, 580., low + 0.1 * b + 0.01, 890.);
        let distant = ledge(25, 150., low, 450.);
        let cover = ledge(26, 654., low - 5., 655.);
        for rows in [
            &[narrow][..],
            &[top],
            &[out_of_reach],
            &[too_low],
            &[cover, just],
        ] {
            let h = Host::new(&fictional(true, true), size);
            h.probe();
            h.send(FRESH, rows);
            assert_eq!(h.step(0).base.next_ms, 30000, "size={size} {rows:?}");
        }
        let h = Host::new(&fictional(true, true), size);
        second(&h, &[just]);
        assert_eq!(h.step(0).event, 1604);
        for fly in [true, false] {
            let h = Host::new(&fictional(fly, true), size);
            h.probe();
            h.send(FRESH, &[distant]);
            if fly {
                h.request(350);
                h.send(FRESH, &[distant]);
                assert_eq!(h.step(0).event, 1601);
            } else {
                assert_eq!(h.step(0).base.next_ms, 30000);
            }
        }
    }
}

#[test]
fn a_foreground_strip_can_cover_the_actual_hop_apex_and_miss_the_goal() {
    // Initial x=741.28. Landing origin around 600. Body at apex extends
    // past x=730, while the entire landing segment ends at x=700.
    let w = ledge(21, 600., 686., 700.);
    let strip = PvWindow {
        bottom: 580.,
        ..ledge(22, 710., 568., 715.)
    };
    let h = Host::new(&fictional(false, true), 96);
    second(&h, &[w, strip]); // the same strip behind the target is harmless
    assert_eq!(h.step(0).event, 1604);
    h.request(620);
    h.send(FRESH, &[strip, w]);
    assert_eq!(h.step(0).base.next_ms, 30000);
    assert_eq!(h.support(), 0);
}

#[test]
fn moved_or_covered_targets_are_never_reacquired_in_the_same_attempt() {
    let moved = PvWindow {
        bottom: WINDOW.bottom + 0.01,
        ..WINDOW
    };
    let other = PvWindow {
        id: WINDOW.id + 1,
        ..WINDOW
    };
    let blocked = ledge(9, 130., 120., 930.);
    for rows in [&[moved][..], &[other], &[blocked, WINDOW], &[]] {
        for stage in [2, 3] {
            let h = Host::new(&fictional(true, false), 96);
            h.probe();
            for wait in [350, 620].into_iter().take(stage - 1) {
                h.send(FRESH, &[WINDOW]);
                h.request(wait);
            }
            let energy = h.life().energy;
            h.send(FRESH, rows);
            assert_eq!(h.life().energy, energy);
            assert_eq!(h.step(0).base.next_ms, 30000);
            assert_eq!(
                unsafe { pv_roam_scene(h.0, epoch(h.0), FRESH, &WINDOW, 1) },
                -7
            );
        }
    }
    for rows in [&[moved][..], &[other], &[blocked, WINDOW], &[]] {
        let h = Host::new(&fictional(true, false), 96);
        h.launch(WINDOW, 1601);
        let before = h.step(150);
        h.send(FRESH, rows);
        let after = h.step(0);
        assert_eq!(after.flags & (ROAM_AIR | AIRBORNE), AIRBORNE);
        assert_eq!((after.base.x, after.base.y), (before.base.x, before.base.y));
        assert_eq!(h.step(2300).base.y, 624.);
        assert_eq!(h.support(), 0);
    }
}

#[test]
fn analytic_paths_match_both_sizes_including_a_zero_overshoot_flight() {
    for size in [96, 104] {
        let s = f64::from(size);
        let body = s * 5. / 6.;
        for (hop, top) in [(true, 686.), (false, 240.), (false, foot(s))] {
            let h = Host::new(&fictional(!hop, hop), size);
            let w = ledge(30, 0., top, 1000.);
            let x0 = h.step(0).base.x;
            let x1 = 1000. - s - 0.09 * body;
            let y0 = 720. - s;
            let y1 = top - foot(s);
            let peak = if hop {
                y0 - 0.6 * body
            } else {
                (y1 - 0.3 * body).max(0.)
            };
            let up = if hop {
                24_f64.sqrt() / 20.
            } else {
                ((x1 - x0).hypot(y0 - peak) * 1000. / (6. * body))
                    .ceil()
                    .max(640.)
                    / 1000.
            };
            let duration = if hop {
                (24_f64.sqrt() + (24. - 40. * (y0 - y1) / body).sqrt()) / 20.
            } else {
                up + ((y1 - peak) / (10. * body)).sqrt()
            };
            let end = (duration * 1000.).ceil() as u32;
            h.launch(w, if hop { 1604 } else { 1601 });
            for ms in 1..end {
                if ms % 80 == 0 {
                    h.send(FRESH, &[w]);
                }
                let t = f64::from(ms) / 1000.;
                let (x, y) = if hop {
                    (
                        x0 + (x1 - x0) * t / duration,
                        y0 + body * (10. * t * t - 24_f64.sqrt() * t),
                    )
                } else if t < up {
                    let u = t / up;
                    let k = 3. * u * u - 2. * u * u * u;
                    (x0 + (x1 - x0) * k, y0 + (peak - y0) * k)
                } else {
                    (x1, peak + 10. * body * (t - up).powi(2))
                };
                let f = h.step(1);
                assert_eq!(f.event, if hop { 1605 } else { 1602 } + u32::from(t >= up));
                assert!((f.base.x - x).abs() < 1e-8 && (f.base.y - y).abs() < 1e-8);
                assert!(f.base.y >= 0. && f.base.x + s <= 1000.);
                assert_eq!(h.support(), 0);
            }
            let end = h.step(1);
            assert_eq!(end.event, 1117);
            assert!((end.base.x - x1).abs() < 1e-8);
            assert_eq!(end.base.y, y1);
            assert_eq!(h.support(), w.id);
        }
    }
}

#[test]
fn cooldown_prefers_another_window_but_keeps_the_only_reachable_one() {
    for (alternate, foreground, clear) in [
        (false, true, false),
        (true, true, false),
        (true, false, false),
        (true, true, true),
    ] {
        let h = Host::new(&fictional(true, false), 96);
        let a = ledge(31, 620., 240., 970.);
        let b = ledge(32, 230., 310., 540.);
        h.launch(a, 1601);
        h.arrive(a, true);
        h.step(h.step(0).base.next_ms);
        h.passive(&[a]);
        let mut f = h.step(0);
        for _ in 0..200 {
            if f.flags & AIRBORNE == 0 {
                break;
            }
            f = h.step(f.base.next_ms);
        }
        assert_eq!(f.base.y, 624.);
        assert_eq!(h.support(), 0);
        let delay = h.step(350).base.next_ms;
        assert!((90000..=150000).contains(&delay));
        h.request(delay);
        // With a in front the body is still inside a's rectangle at
        // launch. Aiming for b would travel through the nearer window.
        let start = h.step(0).base;
        eprintln!(
            "cooldown origin=({:.3},{:.3}) body=[{:.3},{:.3}] foot={:.3} alternate={alternate} foreground={foreground} shorter={clear}",
            start.x,
            start.y,
            start.x + 8.,
            start.x + 88.,
            start.y + foot(96.)
        );
        assert!(start.x + 88. > a.left && start.x + 8. < a.right);
        assert!(start.y + foot(96.) > a.top && start.y < a.bottom);
        // Retain both orders. With the shorter front window, b is
        // unobstructed even with a still first and closer to the origin.
        let front = if clear {
            PvWindow { bottom: 250., ..a }
        } else {
            a
        };
        let both = if foreground { [front, b] } else { [b, front] };
        let rows = &both[..if alternate { 2 } else { 1 }];
        for wait in [350, 620] {
            h.send(FRESH, rows);
            h.request(wait);
        }
        h.send(FRESH, rows);
        let first = h.step(0);
        assert_eq!(first.event, 1602);
        for _ in 0..50 {
            h.send(FRESH, rows);
            if h.step(80).flags & ROAM_AIR == 0 {
                break;
            }
        }
        assert_eq!(
            h.support(),
            if alternate && (!foreground || clear) {
                b.id
            } else {
                a.id
            }
        );
    }
}

#[test]
fn new_lower_contacts_are_real_after_target_loss_or_a_return() {
    for returning in [false, true] {
        let h = Host::new(&fictional(true, false), 96);
        h.launch(WINDOW, 1601);
        let lower = ledge(40, 0., 400., 1000.);
        if returning {
            h.arrive(WINDOW, true);
            let wait = h.step(0).base.next_ms;
            h.step(wait);
            h.passive(&[WINDOW, lower]);
            assert_eq!(h.support(), 0);
            h.passive(&[]);
            let moved = PvWindow {
                top: WINDOW.top + 25.,
                ..WINDOW
            };
            h.passive(&[lower, moved]);
        } else {
            for _ in 0..10 {
                h.send(FRESH, &[WINDOW]);
                h.step(80);
            }
            assert!(h.step(0).base.y < lower.top - foot(96.));
            h.send(FRESH, &[lower]);
        }
        let start = h.step(0);
        assert_eq!(start.flags & (ROAM_AIR | AIRBORNE), AIRBORNE);
        let mut f = start;
        for _ in 0..400 {
            let prev = f;
            f = h.step(10);
            assert!(f.base.y >= prev.base.y && f.base.y <= lower.top - foot(96.));
            if h.support() != 0 {
                break;
            }
        }
        assert_eq!(h.support(), lower.id);
        assert_eq!(f.event, 1117);
        assert_eq!(f.base.y, lower.top - foot(96.));
        if returning {
            assert!(f.base.x > start.base.x && f.base.x <= 904.);
        } else {
            assert_eq!(f.base.x, start.base.x);
        }
        assert_eq!(h.life().quiet_left_ms, 0);
    }
}

#[test]
fn changed_screen_or_drag_takeover_discard_previously_predicted_contacts() {
    for drag in [false, true] {
        let h = Host::new(&fictional(true, false), 96);
        h.launch(WINDOW, 1601);
        while h.step(0).event == 1602 {
            h.send(FRESH, &[WINDOW]);
            h.step(80);
        }
        let before = h.step(0);
        assert!(before.base.y < WINDOW.top - foot(96.));
        if drag {
            unsafe {
                pv_drag(h.0, before.base.x, before.base.y);
                pv_release_2d(h.0, 0., 0.);
            }
        } else {
            unsafe { pv_bounds(h.0, 0., 0., 1001., 720.) };
        }
        assert_eq!(h.step(0).flags & (ROAM_AIR | AIRBORNE), AIRBORNE);
        assert_eq!(h.step(3000).base.y, 624.);
        assert_eq!(h.support(), 0);
    }
}

#[test]
fn a_one_point_strip_hits_only_the_middle_of_the_ascent() {
    // Default start x=741.28. Destination origin is near x=450. At
    // launch and at the entire destination column the strip is clear.
    let goal = ledge(41, 210., 240., 540.);
    let wall = PvWindow {
        bottom: 421.,
        ..ledge(42, 620., 420., 621.)
    };
    for front in [false, true] {
        let h = Host::new(&fictional(true, false), 96);
        h.probe();
        h.send(FRESH, &[goal]);
        h.request(350);
        h.send(FRESH, &[goal]);
        h.request(620);
        let rows = if front { [wall, goal] } else { [goal, wall] };
        h.send(FRESH, &rows);
        let f = h.step(0);
        if front {
            assert_eq!(f.flags & AIRBORNE, 0);
            assert_eq!(f.base.next_ms, 30_000);
        } else {
            assert_eq!(f.event, 1602);
        }
    }
}
