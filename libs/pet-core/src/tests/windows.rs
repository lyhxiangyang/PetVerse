use super::motion::{AREA, event, pet, step};
use crate::{
    action::Event,
    pet::Pet,
    physics::Bounds,
    store::Preferences,
    windows::{PvWindow, foot},
};

fn window(id: u64, left: f64, top: f64, right: f64) -> PvWindow {
    PvWindow {
        id,
        left,
        top,
        right,
        bottom: top + 220.,
    }
}

fn drop_at(p: &mut Pet, x: f64, y: f64) {
    p.drag(x, y);
    p.release_2d(0., 0.);
}

fn assert_on(p: &Pet, id: u64, x: f64, top: f64) {
    let f = p.frame();
    assert_eq!(p.support(), id, "{f:?}");
    assert!((f.x - x).abs() < 1e-8, "{f:?}");
    assert!((f.y + foot(f.size) - top).abs() < 1e-8, "{f:?}");
}

#[test]
fn eight_point_tolerance_is_only_for_a_direct_gentle_placement() {
    let w = window(10, 0., 450., 950.);
    for size in [96, 104] {
        let mut p = pet(3);
        p.preferences(Preferences {
            size,
            ..p.profile.prefs
        });
        let y = w.top - foot(f64::from(size));
        p.windows(&[w]);
        for offset in [0., 3.75, 8.] {
            drop_at(&mut p, 300., y + offset);
            assert_on(&p, 10, 300., w.top);
            assert_eq!(event(&p), Event::LandPlaceLedge);
        }
        drop_at(&mut p, 300., y + 8.01);
        assert_eq!(p.support(), 0);
        assert!(step(&mut p, 300).y > y + 8.01);
        p.drag(300., y + 4.);
        p.release_2d(400., 150.);
        assert_eq!(p.support(), 0);
        assert!(step(&mut p, 100).y > y + 4.);
        drop_at(&mut p, 8., y + 5.);
        assert_eq!((p.frame().action, p.support()), (47, 0));
        assert_eq!(step(&mut p, 125).action, 12);
        p.windows(&[]);
        drop_at(&mut p, 300., y + 1.);
        p.windows(&[w]);
        assert_eq!(p.support(), 0);
        assert!(step(&mut p, 50).y > y + 1.);
        drop_at(&mut p, 300., y + 5.);
        p.windows(&[window(11, 0., w.top - 3., 950.)]);
        assert_eq!(p.support(), 0);
        assert!(step(&mut p, 100).y > y);

        // A thin strip cannot support the pet but hides the wider back edge.
        p.windows(&[window(20, 330., w.top - 40., 350.), w]);
        drop_at(&mut p, 300., y + 6.);
        assert_eq!(p.support(), 0);
        assert_eq!(step(&mut p, 4_000).y, AREA.floor(f64::from(size)));
    }
}

// 从底边以 (8, -8) B/s 松手，600 ms 时的横移（身位），尚处于平滑减速段。
const TOSS_DX_AT_600_MS: f64 = 2.606_156_654_010_668;

#[test]
fn only_the_descending_crossing_uses_the_actual_horizontal_position() {
    // 上升穿过第一扇窄窗，展翼后在 600 ms 到达第二扇。更低的窗在最前方。
    let top = 573.76 + foot(96.);
    let windows = [
        window(42, 50., top + 50., 950.),
        window(7, 145., top, 245.),
        window(8, 310., top, 410.),
    ];
    for interval in [1, 13, 42, 166, 599] {
        let mut p = pet(8);
        p.windows(&windows);
        p.drag(100., 624.);
        p.release_2d(640., -640.);
        let mut remaining = 599;
        while remaining > 0 {
            let delta = interval.min(remaining);
            p.advance(delta);
            remaining -= delta;
            assert_eq!(p.support(), 0);
        }
        assert_eq!(step(&mut p, 1).action, 34);
        assert_eq!(event(&p), Event::LandCatchLedge);
        assert_on(&p, 8, 100. + 80. * TOSS_DX_AT_600_MS, top);
    }
    let mut p = pet(8);
    p.windows(&windows[..2]);
    p.drag(100., 624.);
    p.release_2d(640., -640.);
    p.advance(1_000);
    assert_eq!(p.support(), 42);
}

#[test]
fn crossing_beats_z_order_but_a_nearer_window_can_hide_the_body_or_the_feet() {
    let base = window(1, 20., 400., 800.);
    for (above, x, expected) in [
        (window(2, 0., 200., 250.), 350., 1),
        (window(2, 0., 200., 450.), 350., 2),
        (window(2, 120., 200., 180.), 100., 0), // too thin but still occludes
        (window(2, 120., 300., 180.), 100., 0),
        (window(2, 120., 400., 180.), 100., 0),
        (window(2, 120., 401., 180.), 100., 1),
        (window(2, 0., 80., 250.), 100., 1), // bottom at 300, above the head
        (window(2, 0., 90., 250.), 100., 0), // no headroom for 2, obscures 1
        (window(2, 0., 500., 250.), 100., 1),
        (window(2, 0., 400., 250.), 100., 2),
    ] {
        let mut p = pet(2);
        p.windows(&[above, base]);
        drop_at(&mut p, x, 20.);
        p.advance(4_000);
        assert_eq!(p.support(), expected, "{above:?} at {x}");
    }
}

#[test]
fn a_visible_ledge_must_beat_the_wall_even_inside_one_millisecond() {
    // 700.4 ms 撞墙，前后各 0.2 ms 的窗沿都会量化到 701 ms。
    let wall_t = 0.7004;
    let range = |t: f64| {
        let d = 5.12 * t;
        80. * d * (0.2 + 0.8 / (1. + (d / 4.25).powi(2)).sqrt())
    };
    let height = |t: f64| 218.08 + 176. * (t - 0.42);
    for right in [false, true] {
        let edge = if right { 904. } else { 0. };
        let sign = if right { 1. } else { -1. };
        let x = edge - sign * range(wall_t);
        let ledge = |t| window(20, -20., height(t) + foot(96.), 1_020.);
        let before = ledge(0.7002);
        let after = ledge(0.7006);
        let blocker = window(40, edge + 24., 150., edge + 50.);
        for (windows, caught) in [
            (vec![before], true),
            (vec![after], false),
            (vec![before, blocker], true),
            (vec![blocker, before], false),
            (vec![], false),
        ] {
            let mut p = pet(27);
            p.windows(&[before]);
            p.drag(x, 300.);
            p.release_2d(640. * sign, -640.);
            p.advance(600);
            p.windows(&windows);
            assert_eq!(step(&mut p, 100).action, 7);
            let f = step(&mut p, 1);
            if caught {
                assert_eq!(event(&p), Event::LandCatchLedge);
                assert_eq!(f.action, 34);
                assert_on(&p, 20, x + sign * range(0.7002), before.top);
            } else {
                assert_eq!(event(&p), Event::AirWallDown);
                assert_eq!(
                    (f.action, f.x, f.facing_left, p.support()),
                    (54, edge, right.into(), 0)
                );
                assert!((f.y - height(wall_t)).abs() < 1e-8);
                assert_eq!(step(&mut p, 170).tile, 79);
            }
        }
    }
}

#[test]
fn a_changed_snapshot_replans_only_the_remaining_descent() {
    let mut p = pet(8);
    let upper = window(1, 100., 250., 900.);
    let lower = window(2, 100., 460., 900.);
    p.windows(&[upper]);
    drop_at(&mut p, 400., 100.);
    p.advance(100);
    p.windows(&[]);
    assert!(step(&mut p, 500).y > upper.top - foot(96.));
    p.windows(&[lower, upper]);
    p.advance(2_000);
    assert_on(&p, 2, 400., lower.top);
    p.windows(&[upper]);
    assert_eq!(p.support(), 0);
    assert_eq!(event(&p), Event::LedgeLost);
    assert_eq!(p.frame().action, 32);
    p.advance(2_000);
    assert_eq!((p.frame().x, p.frame().y), (400., 624.));
}

#[test]
fn occlusion_slides_to_the_closest_whole_body_slot_or_releases() {
    let base = window(1, 100., 350., 850.);
    for (left, right, expected) in [
        (435., 450., Some(442.)), // left needs 53 points, right only 42
        (450., 470., Some(362.)),
        (408., 510., Some(320.)), // exactly one body
        (407., 510., None),
        (250., 600., None),
    ] {
        let mut p = pet(3);
        p.windows(&[base]);
        drop_at(&mut p, 400., base.top - foot(96.));
        assert_on(&p, 1, 400., base.top);
        p.windows(&[window(2, left, 300., right), base]);
        if let Some(x) = expected {
            assert_on(&p, 1, x, base.top);
        } else {
            assert_eq!(p.support(), 0);
            assert_eq!(step(&mut p, 3_000).y, 624.);
        }
    }
}

#[test]
fn follows_unclipped_origins_while_paused_walking_and_resizing() {
    let base = window(1, -180., 350., 680.);
    let mut p = pet(4);
    p.windows(&[base]);
    drop_at(&mut p, 380., 40.);
    p.advance(2_000);
    p.chat(true);
    let moved = window(1, -120., 383., 740.);
    p.windows(&[moved]);
    assert_on(&p, 1, 440., moved.top);
    assert_eq!(event(&p), Event::ChatOpen);
    assert_eq!(step(&mut p, 740).next_ms, 0);
    p.chat(false);
    p.preferences(Preferences {
        size: 104,
        ..p.profile.prefs
    });
    assert_on(&p, 1, 436., moved.top);
    p.preferences(Preferences {
        size: 96,
        ..p.profile.prefs
    });
    p.gesture(Event::Walk);
    p.advance(250);
    p.windows(&[base]);
    p.advance(250);
    assert_on(&p, 1, 340., base.top);
    p.bounds(Bounds { left: 350., ..AREA });
    assert_on(&p, 1, 350., base.top);
    p.bounds(Bounds { left: 600., ..AREA });
    assert_eq!(p.support(), 0);
    assert_eq!(step(&mut p, 4_000).y, 624.);
}

#[test]
fn drag_recovery_narrowing_and_loss_of_headroom_release_support() {
    let base = window(1, 80., 340., 920.);
    let mut p = pet(5);
    for invalid in [
        window(1, 80., 340., 159.),
        window(1, 80., 75., 920.),
        window(1, 80., 800., 920.),
        window(1, 80., f64::NAN, 920.),
    ] {
        p.windows(&[base]);
        drop_at(&mut p, 300., 100.);
        p.advance(4_000);
        assert_on(&p, 1, 300., base.top);
        p.windows(&[invalid]);
        assert_eq!(p.support(), 0);
        assert_eq!(step(&mut p, 4_000).y, 624.);
    }
    p.windows(&[base]);
    drop_at(&mut p, 300., base.top - foot(96.));
    p.drag(250., 120.);
    assert_eq!(p.support(), 0);
    p.release(0.);
    p.advance(4_000);
    assert_on(&p, 1, 250., base.top);
    p.recover();
    assert_eq!(p.support(), 0);
    assert_eq!(p.frame().y, 624.);
}

#[test]
fn moving_the_window_preserves_run_phase_distance_and_turnaround() {
    let base = window(73, 200., 350., 610.);
    for size in [96, 104] {
        let mut still = pet(8);
        let mut moving = pet(8);
        for p in [&mut still, &mut moving] {
            p.preferences(Preferences {
                size,
                ..p.profile.prefs
            });
            p.windows(&[base]);
            drop_at(p, 300., base.top - foot(f64::from(size)));
            p.advance(350);
            assert!(p.gesture(Event::Run));
        }
        for frame in 1..=100 {
            let reference = step(&mut still, 10);
            let dx = f64::from(frame) * 0.5;
            let top = base.top - dx * 1.5;
            moving.windows(&[window(73, base.left + dx, top, base.right + dx)]);
            let f = step(&mut moving, 10);
            assert_on(&moving, 73, reference.x + dx, top);
            assert_eq!(
                (f.action, f.facing_left, f.tile),
                (reference.action, reference.facing_left, reference.tile)
            );
        }
        assert_eq!(still.frame().facing_left, 0);
    }
}

#[test]
fn quiet_time_survives_manual_trips_and_continuous_window_updates() {
    let mut p = pet(4);
    let w = window(8, 100., 260., 880.);
    p.windows(&[w]);
    drop_at(&mut p, 610., w.top - foot(96.) + 8.);
    p.advance(350);
    let mut x = 610.;
    for i in 0..3_000 {
        if i == 500 || i == 1_000 {
            let action = if i == 500 { Event::Walk } else { Event::Run };
            assert!(p.gesture(action));
            assert_eq!(event(&p), action);
            assert_eq!(
                p.frame().action,
                p.pack.binding(action).unwrap().clip as u32 + 1
            );
        }
        let dx = f64::from(i % 20) * 0.5;
        let top = w.top + dx;
        p.windows(&[window(8, w.left + dx, top, w.right + dx)]);
        let f = step(&mut p, 100);
        if (500..513).contains(&i) || (1_000..1_010).contains(&i) {
            x = f.x - dx;
        } else {
            assert!(!matches!(event(&p), Event::Walk | Event::Run));
        }
        assert_on(&p, 8, x + dx, top);
    }
    assert_eq!(x, 310.);
    let mut saw = [false; 2];
    for _ in 0..1_800 {
        let f = step(&mut p, 100);
        assert_eq!(p.support(), 8);
        assert!(f.x >= w.left + 9.5 - 8. && f.x <= w.right + 9.5 - 88.);
        saw[0] |= event(&p) == Event::Walk;
        saw[1] |= event(&p) == Event::Run;
    }
    assert_eq!(saw, [true, true]);
}

#[test]
fn occlusion_during_an_autonomous_trip_does_not_run_in_place() {
    let mut p = pet(2);
    let base = window(1, 100., 450., 960.);
    p.windows(&[base]);
    drop_at(&mut p, 500., base.top - foot(96.));
    p.advance(300_350);
    let f = (0..300)
        .map(|_| step(&mut p, 100))
        .find(|f| f.action == 3)
        .unwrap();
    assert_eq!(f.facing_left, 1);
    let edge = f.x + 10.;
    p.windows(&[window(2, 0., 400., edge + 8.), base]);
    assert_on(&p, 1, edge, base.top);
    let mut last = p.frame();
    for _ in 0..120 {
        let f = step(&mut p, 16);
        assert_eq!(p.support(), 1);
        assert!(f.x >= edge);
        if matches!(f.action, 3 | 18) {
            assert!(f.x > last.x && f.facing_left == 0);
        }
        last = f;
    }
}

#[test]
fn the_frame_needs_room_on_screen_even_when_the_raw_window_is_large() {
    let mut p = pet(9);
    p.windows(&[window(1, -400., 350., 800.)]);
    drop_at(&mut p, 120., 20.);
    p.advance(3_000);
    assert_eq!(p.support(), 1);
    p.bounds(Bounds {
        left: 120.,
        right: 187.,
        ..AREA
    });
    assert_eq!(p.support(), 0);
    assert_eq!(step(&mut p, 4_000).y, 624.);
}

#[test]
fn a_fast_window_translation_cannot_recapture_the_old_point() {
    let mut p = pet(9);
    p.windows(&[window(1, 100., 350., 950.)]);
    drop_at(&mut p, 775., 20.);
    p.advance(3_000);
    assert_eq!(p.support(), 1);
    p.windows(&[window(1, 500., 350., 1350.)]);
    assert_eq!(p.support(), 0);
    assert_eq!(step(&mut p, 4_000).y, 624.);
}

#[test]
fn fractional_desktops_keep_the_first_crossing_at_the_same_instant() {
    // Host rectangles are physical pixels converted to logical points,
    // possibly on another monitor with a negative, fractional origin.
    for scale in [1., 1.25, 1.5, 1.75, 2., 3.] {
        let area = Bounds {
            left: -2387. / scale,
            top: -1541. / scale,
            right: -37. / scale,
            bottom: -61. / scale,
        };
        for size in [96, 104] {
            let mut p = pet(71);
            p.bounds(area);
            p.preferences(Preferences {
                size,
                ..p.profile.prefs
            });
            let size = f64::from(size);
            let b = crate::physics::body(size);
            let x = area.left + 111. / scale;
            let y = area.floor(size);
            let landing_x = x + TOSS_DX_AT_600_MS * b;
            let top = y - 0.628 * b + foot(size);
            let back = window(6, landing_x - 5., top, landing_x + size + 5.);
            let partly_covering = window(9, area.left, top - 45., landing_x - 8.);
            p.windows(&[partly_covering, back]);
            p.drag(x, y);
            p.release_2d(8. * b, -8. * b);
            p.advance(599);
            assert_eq!(p.support(), 0);
            p.advance(1);
            assert_on(&p, 6, landing_x, top);
        }
    }
}

#[test]
fn repeated_resize_reordering_and_clipping_do_not_drift_or_reuse_old_contacts() {
    let mut p = pet(2);
    let base = window(8, -100., 333.125, 920.);
    p.windows(&[base]);
    drop_at(&mut p, 401.75, base.top - foot(96.));
    for i in 0..500 {
        let size = if i % 2 == 0 { 104 } else { 96 };
        let x = if size == 104 { 397.75 } else { 401.75 };
        p.preferences(Preferences {
            size,
            ..p.profile.prefs
        });
        let delta = f64::from(i % 16) * 0.125;
        let shifted = window(8, base.left + delta, base.top + delta, base.right + delta);
        let other = window(5, -999., 120., 50.);
        if i % 3 == 0 {
            p.windows(&[other, shifted]);
        } else {
            p.windows(&[shifted, other]);
        }
        p.advance(17);
        assert_on(&p, 8, x + delta, shifted.top);
    }
    // Neither stale z order nor a retained ID from an old snapshot is used.
    p.windows(&[]);
    p.advance(10);
    p.windows(&[base]);
    p.advance(4_000);
    assert_eq!(p.support(), 0);
    assert_eq!(p.frame().y, 624.);
}

#[test]
fn a_body_sized_exposed_segment_is_usable_but_not_walkable() {
    let mut p = pet(4);
    let base = window(1, 80., 390., 850.);
    let left = window(2, 20., 300., 300.);
    let right = window(3, 380., 310., 970.);
    p.windows(&[left, right, base]);
    drop_at(&mut p, 292., 40.);
    p.advance(4_000);
    assert_on(&p, 1, 292., base.top);
    for action in [Event::Walk, Event::Run] {
        let life = p.record();
        assert!(!p.gesture(action));
        assert_eq!(p.record(), life);
        assert!(matches!(event(&p), Event::Front | Event::Rest));
        assert_on(&p, 1, 292., base.top);
    }
    p.windows(&[
        left,
        PvWindow {
            left: 379.99,
            ..right
        },
        base,
    ]);
    assert_eq!(p.support(), 0);
    assert_eq!(step(&mut p, 4_000).y, 624.);
}

#[test]
fn repeating_fraction_at_either_edge_is_standable_but_real_slivers_are_not() {
    for size in [96, 104] {
        let mut p = pet(9);
        p.bounds(Bounds {
            right: 680.,
            bottom: 446.,
            ..AREA
        });
        p.preferences(Preferences {
            size,
            ..p.profile.prefs
        });
        let s = f64::from(size);
        let b = s * 5. / 6.;
        let y = 256. - foot(s);
        for right in [true, false] {
            let cx = if right { 211. } else { 469. };
            let x = cx - s / 2.;
            let (l, r) = (cx - b / 2., cx + b / 2.);
            let wide = PvWindow {
                id: 81,
                left: if right { 28. } else { l },
                top: 256.,
                right: if right { r } else { 652. },
                bottom: 361.,
            };
            let exact = PvWindow {
                left: l,
                right: r,
                ..wide
            };
            for w in [wide, exact] {
                p.windows(&[w]);
                drop_at(&mut p, x, y + 1.);
                assert_eq!(step(&mut p, 650).action, 15);
                assert_on(&p, 81, x, 256.);
                // In particular, translating an exact-width lane must be safe.
                p.windows(&[PvWindow {
                    left: w.left - 0.25,
                    right: w.right - 0.25,
                    ..w
                }]);
                assert_on(&p, 81, x - 0.25, 256.);
                p.windows(&[w]);
                drop_at(&mut p, x, y - 50.);
                step(&mut p, 1_000);
                assert_on(&p, 81, x, 256.);
            }
            let tiny = 1e-6;
            for narrow in [
                PvWindow {
                    left: l + tiny,
                    ..exact
                },
                PvWindow {
                    right: r - tiny,
                    ..exact
                },
            ] {
                p.windows(&[narrow]);
                drop_at(&mut p, x, y + 1.);
                assert_eq!(p.support(), 0);
            }
            for cover in [
                window(82, l - 60., 200., l + tiny),
                window(82, r - tiny, 200., r + 60.),
            ] {
                p.windows(&[cover, exact]);
                drop_at(&mut p, x, y + 1.);
                assert_eq!(p.support(), 0);
                assert_eq!(step(&mut p, 2_000).y, 446. - s);
            }
        }
    }
}
