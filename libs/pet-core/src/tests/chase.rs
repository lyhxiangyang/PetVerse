//! All input below is synthetic. Offsets are logical points at size 96,
//! scaled with the pet. No tests depend on a display or an OS cursor.
use super::motion::{AREA, pet, step};
use crate::{
    PvFrame,
    action::Action,
    pet::Pet,
    physics::body,
    store::Preferences,
    windows::{PvWindow, foot},
};

const APPROACH: &[(u32, f64, f64)] = &[
    (0, 264., -32.),
    (180, 192., -32.),
    (60, 166., -32.),
    (60, 144., -32.),
    (60, 124., -32.),
];
const WAVE: &[(u32, f64, f64)] = &[(0, -120., -12.), (60, -120., -36.), (60, -120., -58.)];
const ABOVE: &[(u32, f64, f64)] = &[(0, 0., -176.), (60, 0., -148.), (60, 0., -124.)];

fn settled(size: u32, x: f64) -> Pet {
    let mut p = pet(34);
    p.preferences(Preferences {
        size,
        ..p.profile.prefs
    });
    p.drag(x, AREA.floor(f64::from(size)));
    p.release_2d(0., 0.);
    p.advance(350);
    p
}

fn point(p: &mut Pet, anchor: PvFrame, dt: u32, dx: f64, dy: f64) -> PvFrame {
    p.advance(dt);
    p.pointer(
        anchor.x + anchor.size * (0.5 + dx / 96.),
        anchor.y + anchor.size * (0.5 + dy / 96.),
        1,
    );
    step(p, 0)
}

fn sequence(p: &mut Pet, points: &[(u32, f64, f64)]) -> PvFrame {
    let anchor = p.frame();
    for (i, &(dt, x, y)) in points.iter().enumerate() {
        let f = point(p, anchor, dt, x, y);
        if i + 1 < points.len() {
            assert_ne!(f.action, 20, "early trigger at {i}: {points:?}");
        }
    }
    p.frame()
}

#[test]
fn mirrored_reaches_use_all_tiles_reserve_click_space_and_return_to_the_same_footing() {
    for size in [96, 104] {
        for sign in [-1., 1.] {
            let mut p = settled(size, 400.);
            let start = p.frame();
            let profile = p.profile.clone();
            let b = body(start.size);
            let pointer_x = start.x + 0.5 * start.size + sign * 1.55 * b;
            for &(dt, x, y) in APPROACH {
                point(&mut p, start, dt, x * sign, y);
            }
            let mut peak = 0_f64;
            let mut last = p.frame();
            for ms in 0..667 {
                let f = step(&mut p, u32::from(ms != 0));
                assert_eq!(
                    (f.action, f.tile, f.facing_left),
                    (20, 135 + ms * 24 / 1_000, u32::from(sign < 0.))
                );
                assert_eq!(p.pointer_delay(), 0);
                assert!(f.next_ms > 0 && f.next_ms <= 42);
                assert!((f.x - last.x).abs() < 0.008 * b && (f.y - last.y).abs() < 0.012 * b);
                let reach = (f.x - start.x) * sign / b;
                assert!((0.0..=0.85).contains(&reach));
                peak = peak.max(reach);
                assert!((pointer_x - f.x - 0.5 * f.size).abs() > 0.5 * f.size);
                if ms <= 125 || ms >= 625 {
                    assert_eq!((f.x, f.y), (start.x, start.y));
                }
                if ms <= 375 {
                    assert!(f.y <= last.y);
                } else {
                    assert!(f.y >= last.y);
                }
                last = f;
            }
            assert!(peak >= 0.55);
            let rest = step(&mut p, 1);
            assert_eq!(
                (rest.x, rest.y, rest.action, rest.facing_left),
                (start.x, start.y, start.action, start.facing_left)
            );
            assert_eq!(p.profile, profile);
            assert!(p.reward_due());
            assert_eq!(p.replies, [0; 3]);
        }
    }
}

#[test]
fn above_the_head_is_a_vertical_jump_and_large_steps_do_not_skip_the_return() {
    for size in [96, 104] {
        let mut p = settled(size, 420.);
        let start = p.frame();
        let jump = sequence(&mut p, ABOVE);
        assert_eq!(jump.action, 20);
        let apex = step(&mut p, 375);
        let b = body(start.size);
        assert_eq!(apex.x, start.x);
        assert!((0.8..=1.).contains(&((start.y - apex.y) / b)));
        assert!(apex.y > start.y + 0.5 * start.size - 1.55 * b);
        let mut batched = settled(size, 420.);
        sequence(&mut batched, ABOVE);
        assert_eq!(step(&mut batched, 667), step(&mut p, 292));
        for _ in 0..600 {
            let f = step(&mut p, 250);
            assert_eq!((f.x, f.y), (start.x, start.y));
            assert_ne!(f.action, 20);
        }
    }
}

#[test]
fn expiry_requires_departure_and_a_coordinate_free_exit_can_span_cooldown() {
    for departure in [0, 2, 3] {
        let mut p = settled(96, 400.);
        assert_eq!(sequence(&mut p, WAVE).action, 20);
        p.advance(667);
        p.pointer(0., 0., departure);
        p.advance(5_332);
        assert_eq!(p.pointer_delay(), 0);
        p.advance(1);
        assert_eq!(p.pointer_delay(), 180);
        if departure != 2 {
            assert_ne!(sequence(&mut p, WAVE).action, 20);
            // A real far sample is also sufficient. No need to save its position.
            p.pointer(90., 400., 1);
        }
        assert_eq!(sequence(&mut p, WAVE).action, 20);
        p.advance(6_000);
        assert_ne!(sequence(&mut p, WAVE).action, 20);
        p.pointer(f64::NAN, f64::INFINITY, 2);
        assert_eq!(sequence(&mut p, WAVE).action, 20);
    }
}

#[test]
fn observation_interval_backs_off_when_still_and_is_independent_of_animation_ticks() {
    let mut p = settled(96, 400.);
    let start = p.frame();
    assert_eq!((p.pointer_delay(), start.next_ms), (180, 250));
    point(&mut p, start, 0, 264., -32.);
    assert_eq!(p.pointer_delay(), 180);
    point(&mut p, start, 180, 100., -10.);
    assert_eq!(p.pointer_delay(), 60);
    p.advance(45);
    assert_eq!(p.pointer_delay(), 60); // interval, not the 15ms remaining
    for i in 0..6 {
        point(
            &mut p,
            start,
            if i == 0 { 15 } else { 60 },
            100. + f64::from(i % 2),
            -10.,
        );
    }
    assert_eq!(p.pointer_delay(), 180);
    for _ in 0..5 {
        point(&mut p, start, 180, 100., -10.);
        assert_eq!(p.pointer_delay(), 180);
    }
    point(&mut p, start, 180, 100., -25.);
    assert_eq!(p.pointer_delay(), 60);
    p.advance(241);
    assert_eq!(p.pointer_delay(), 180);
    assert_eq!(p.frame().action, 15);
}

#[test]
fn no_jump_for_stops_sweeps_jitter_retreats_body_hits_stale_samples_or_teleports() {
    let cases: &[&[(u32, f64, f64)]] = &[
        &[(0, 166., 0.), (60, 140., 0.), (60, 140., 0.)],
        &[(0, 180., 0.), (60, 132., 0.), (60, 84., 0.)],
        &[(0, 100., 0.), (60, 99., 0.), (60, 98., 0.)],
        &[(0, 80., 0.), (60, 102., 0.), (60, 130., 0.)],
        &[(0, 110., 0.), (60, 80., 0.), (60, 50., 0.)],
        &[(0, 160., 0.), (60, 130., 0.), (241, 105., 0.)],
        &[(0, 160., 0.), (0, 130., 0.), (0, 105., 0.)],
        &[(0, -170., 0.), (60, -145., 0.), (60, 117., 0.)],
        &[
            (0, 168., 0.),
            (60, 142., 0.),
            (60, 2_000., 0.),
            (60, 120., 0.),
        ],
        &[
            (0, 130., 0.),
            (60, 111., 0.),
            (60, f64::NAN, 0.),
            (60, 96., 0.),
        ],
    ];
    for points in cases {
        let mut p = settled(96, 400.);
        assert_eq!(sequence(&mut p, points).action, 15, "{points:?}");
        assert_ne!(step(&mut p, 500).action, 20);
    }
    let mut p = settled(96, 400.);
    sequence(&mut p, &WAVE[..2]);
    p.pointer(0., 0., 0);
    assert_eq!(p.pointer_delay(), 180);
    assert_eq!(sequence(&mut p, &WAVE[2..]).action, 15);
}

#[test]
fn direct_interactions_take_precedence_and_do_not_consume_hover_or_pat_rewards() {
    for action in [
        Action::Pat,
        Action::Walk,
        Action::Run,
        Action::Front,
        Action::Stand,
    ] {
        let mut p = settled(96, 400.);
        let start = p.frame();
        sequence(&mut p, APPROACH);
        assert_eq!(step(&mut p, 375).action, 20);
        assert!(p.gesture(action));
        let f = p.frame();
        assert_eq!((f.x, f.y, f.action), (start.x, start.y, action as u32));
        assert!(p.reward_due());
    }
    let mut p = settled(96, 400.);
    sequence(&mut p, WAVE);
    p.hover(true);
    assert_eq!((p.frame().action, p.pointer_delay()), (17, 0));
    p.drag(90., 220.);
    assert_eq!(p.frame().action, 5);
    assert_eq!(p.pointer_delay(), 0);
    let mut p = settled(96, 400.);
    sequence(&mut p, WAVE);
    p.advance(360);
    p.drag(90., 220.);
    assert_eq!((p.frame().action, p.frame().x, p.frame().y), (5, 90., 220.));
    p.release_2d(600., -400.);
    assert_eq!(p.pointer_delay(), 0);
}

#[test]
fn no_observation_during_hover_pause_reduction_chat_or_other_busy_states() {
    for kind in 0..3 {
        let mut p = settled(96, 400.);
        let start = p.frame();
        sequence(&mut p, WAVE);
        p.advance(375);
        if kind == 0 {
            p.chat(true);
        } else {
            p.preferences(Preferences {
                paused: kind == 1,
                reduced: kind == 2,
                size: 96,
            });
        }
        let f = p.frame();
        assert_eq!((f.action, f.next_ms, f.x, f.y), (15, 0, start.x, start.y));
        p.advance(10_000);
        assert_eq!(p.pointer_delay(), 0);
        assert_eq!(sequence(&mut p, WAVE), f);
    }
    let mut p = settled(96, 400.);
    sequence(&mut p, &WAVE[..2]);
    p.hover(true);
    assert_eq!(step(&mut p, 1_000).action, 15);
    assert_eq!(p.pointer_delay(), 0);
    p.hover(false);
    assert_eq!(p.pointer_delay(), 180);
    assert_eq!(sequence(&mut p, &WAVE[2..]).action, 15);
    for action in [Action::Stand, Action::Run, Action::Walk, Action::Pat] {
        p.gesture(action);
        assert_eq!(p.pointer_delay(), 0);
    }
}

const LEDGE: PvWindow = PvWindow {
    id: 314,
    left: 120.,
    top: 350.,
    right: 840.,
    bottom: 630.,
};

fn on_ledge(w: PvWindow) -> Pet {
    let mut p = pet(11);
    p.windows(&[w]);
    p.drag(400., w.top - foot(96.) + 4.);
    p.release_2d(0., 0.);
    p.advance(350);
    assert_eq!(p.support(), LEDGE.id);
    p
}

#[test]
fn a_stationary_pointer_cannot_trigger_on_a_moving_window() {
    let mut p = on_ledge(LEDGE);
    let start = p.frame();
    // Absolute cursor position is fixed. The window moves toward it.
    for dx in [0., 26., 48., 68., 88.] {
        p.windows(&[PvWindow {
            left: LEDGE.left + dx,
            right: LEDGE.right + dx,
            ..LEDGE
        }]);
        let f = point(&mut p, start, 60, 200., -32.);
        assert_eq!((f.action, f.x, p.support()), (15, start.x + dx, LEDGE.id));
    }
    let a = p.frame();
    point(&mut p, a, 60, 94., -32.);
    p.windows(&[LEDGE]); // invalidate a partial approach
    assert_eq!(point(&mut p, start, 60, 82., -32.).action, 15);
}

#[test]
fn a_chase_stays_on_the_exposed_segment_and_follows_its_moving_anchor() {
    let mut p = on_ledge(LEDGE);
    let anchor = p.frame();
    let moved = PvWindow {
        left: 175.,
        right: 895.,
        top: 370.,
        ..LEDGE
    };
    assert_eq!(sequence(&mut p, APPROACH).action, 20);
    let airborne = step(&mut p, 375);
    assert!(airborne.y < anchor.y && airborne.x > anchor.x);
    p.windows(&[moved]);
    let f = p.frame();
    assert_eq!(
        (f.x, f.y, f.tile),
        (airborne.x + 55., airborne.y + 20., airborne.tile)
    );
    // A new front window leaves 12 points to the right of the original body.
    let blocker = PvWindow {
        id: 55,
        left: 555.,
        top: 200.,
        ..moved
    };
    p.windows(&[blocker, moved]);
    for _ in 375..667 {
        let f = step(&mut p, 1);
        assert_eq!(p.support(), LEDGE.id);
        assert!((455.0..=467.).contains(&f.x) && f.y <= moved.top - foot(f.size));
    }
    assert_eq!((p.frame().x, p.frame().y), (455., moved.top - foot(96.)));
}

#[test]
fn low_headroom_never_allows_a_leap_through_the_ceiling_or_a_higher_window() {
    for (top, overhead) in [(140., false), (350., true)] {
        let w = PvWindow { top, ..LEDGE };
        let mut p = on_ledge(w);
        let min_y = if overhead {
            w.top - foot(96.) - 16.
        } else {
            0.
        };
        if overhead {
            // Outside the initial body, inside the swept reach.
            let front = PvWindow {
                id: 15,
                left: 500.,
                right: 920.,
                top: 50.,
                bottom: min_y,
            };
            p.windows(&[front, w]);
        }
        assert_eq!(sequence(&mut p, APPROACH).action, 20);
        let f = step(&mut p, 375);
        assert!((f.y - min_y).abs() < 1e-9);
        assert_eq!(p.support(), LEDGE.id);
    }
    let p = on_ledge(PvWindow {
        top: foot(96.) + 7.,
        ..LEDGE
    });
    assert_eq!(p.pointer_delay(), 0);
    let mut p = on_ledge(LEDGE);
    let roof = PvWindow {
        id: 33,
        top: 5.,
        bottom: p.frame().y - 4.,
        ..LEDGE
    };
    p.windows(&[roof, LEDGE]);
    assert_eq!((p.support(), p.pointer_delay()), (LEDGE.id, 0));
    assert_eq!(sequence(&mut p, WAVE).action, 15);
    p.windows(&[LEDGE]);
    assert_eq!(p.pointer_delay(), 180);
}

#[test]
fn support_loss_drops_from_the_visible_position_and_resize_discards_the_arc() {
    let mut p = on_ledge(LEDGE);
    sequence(&mut p, WAVE);
    let f = step(&mut p, 375);
    assert_eq!(f.action, 20);
    p.windows(&[]);
    let drop = p.frame();
    assert_eq!((drop.action, drop.x, drop.y, p.support()), (6, f.x, f.y, 0));
    assert!(step(&mut p, 100).y > drop.y);
    let landed = step(&mut p, 4_000);
    assert_eq!((landed.x, landed.y), (f.x, 624.));

    let mut p = on_ledge(LEDGE);
    sequence(&mut p, WAVE);
    p.advance(340);
    p.preferences(Preferences {
        size: 104,
        ..p.profile.prefs
    });
    let resized = p.frame();
    assert_eq!(
        (resized.action, resized.x, resized.y, p.support()),
        (15, 396., LEDGE.top - foot(104.), LEDGE.id)
    );
}

#[test]
fn repeated_play_preserves_the_manual_quiet_period_and_pat_clock() {
    let mut p = on_ledge(LEDGE);
    let initial = p.frame();
    assert!(p.reward_due());
    assert_eq!(sequence(&mut p, WAVE).action, 20);
    p.advance(4_879);
    assert!(!p.reward_due());
    p.advance(1);
    assert!(p.reward_due());
    let mut elapsed = 5_000;
    let mut chases = 1;
    let mut loaf = false;
    while elapsed < 300_000 {
        let f = p.frame();
        assert_eq!(
            (p.support(), f.x, f.y, f.mood),
            (LEDGE.id, initial.x, initial.y, initial.mood)
        );
        assert!(!matches!(f.action, 3 | 18));
        if elapsed < 290_000 && p.pointer_delay() != 0 && matches!(f.action, 15 | 16) {
            p.pointer(0., 0., 2);
            let jump = sequence(&mut p, WAVE);
            if jump.action == 20 {
                chases += 1;
                loaf |= f.action == 16;
            }
            p.advance(667);
            elapsed += 787;
        } else {
            p.advance(200);
            elapsed += 200;
        }
    }
    assert!(chases >= 30 && loaf);
    assert!((0..300).any(|_| matches!(step(&mut p, 100).action, 3 | 18)));
}
