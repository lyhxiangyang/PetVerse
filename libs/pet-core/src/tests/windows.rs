use super::motion::{AREA, pet, step};
use crate::{
    action::Action,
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
        }
        drop_at(&mut p, 300., y + 8.01);
        assert_eq!(p.support(), 0);
        assert!(step(&mut p, 300).y > y + 8.01);
        p.drag(300., y + 4.);
        p.release_2d(400., 150.);
        assert_eq!(p.support(), 0);
        assert!(step(&mut p, 100).y > y + 4.);
        drop_at(&mut p, 8., y + 5.);
        assert_eq!((p.frame().action, p.support()), (12, 0));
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

#[test]
fn only_the_descending_crossing_uses_the_actual_horizontal_position() {
    // From the floor, y=528 at t=.2 and .6. x=200 on ascent, 400 on
    // descent. The lower window comes first in z order.
    let top = 528. + foot(96.);
    let windows = [
        window(42, 50., top + 50., 950.),
        window(7, 200., top, 300.),
        window(8, 400., top, 500.),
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
        assert_eq!(step(&mut p, 1).action, 8);
        assert_on(&p, 8, 400., top);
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
    assert_eq!(p.frame().action, 6);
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
    assert_eq!(p.frame().next_ms, 0);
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
    p.gesture(Action::Walk);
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
