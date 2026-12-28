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
const LOW: &[(u32, f64, f64)] = &[(0, 120., 8.), (60, 108., 8.), (60, 96., 8.)];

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
            assert!(
                !matches!(f.action, 2 | 20),
                "early trigger at {i}: {points:?}"
            );
        }
    }
    p.frame()
}

#[test]
fn mirrored_reaches_use_all_tiles_and_plant_without_reversing_or_covering_the_pointer() {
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
                assert_eq!(p.pointer_delay(), 60);
                assert!(f.next_ms > 0 && f.next_ms <= 42);
                assert!((f.x - last.x).abs() < 0.008 * b && (f.y - last.y).abs() < 0.012 * b);
                let reach = (f.x - start.x) * sign / b;
                assert!((0.0..=0.85).contains(&reach));
                assert!(reach >= peak, "水平倒退 {ms} ms");
                peak = peak.max(reach);
                assert!((pointer_x - f.x - 0.5 * f.size).abs() >= 0.96 * b - 1e-9);
                if ms <= 125 {
                    assert_eq!((f.x, f.y), (start.x, start.y));
                }
                if ms >= 583 {
                    assert!((reach - 0.59).abs() < 1e-9);
                }
                if ms >= 625 {
                    assert_eq!(f.y, start.y);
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
                (last.x, start.y, start.action, last.facing_left)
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
fn slightly_off_center_overhead_targets_jump_vertical_and_loaf_lands_front() {
    for size in [96, 104] {
        for dx in [-4., 4.] {
            let mut p = settled(size, 400.);
            let loaf = (0..200)
                .map(|_| step(&mut p, 100))
                .find(|f| f.action == 16)
                .unwrap();
            let height = -120. * 96. / loaf.size;
            let x = dx * 96. / loaf.size;
            for y in [height - 40., height - 20., height] {
                point(&mut p, loaf, 60, x, y);
            }
            let peak = step(&mut p, 375);
            assert_eq!(
                (peak.action, peak.x, peak.facing_left),
                (20, loaf.x, u32::from(dx < 0.))
            );
            assert!(loaf.y - peak.y > 55.);
            assert_eq!(step(&mut p, 291).tile, 150);
            let front = step(&mut p, 1);
            assert_eq!(
                (front.action, front.tile, front.x, front.y),
                (15, 95, loaf.x, loaf.y)
            );
        }
    }
}

#[test]
fn nearby_reversals_resume_after_a_short_rest_and_stale_samples_never_replay() {
    let mut p = settled(96, 400.);
    let anchor = p.frame();
    assert_eq!(sequence(&mut p, LOW).action, 2);
    for tile in 4..8 {
        let f = p.frame();
        assert_eq!(
            (f.action, f.tile, f.next_ms, p.pointer_delay()),
            (2, tile, 100, 60)
        );
        assert_eq!((f.x, f.y, f.facing_left), (anchor.x, anchor.y, 0));
        p.advance(100);
    }
    assert_eq!(p.pointer_delay(), 60);
    for (dt, y) in [(0, -32.), (60, -48.), (60, -32.)] {
        assert_eq!(point(&mut p, anchor, dt, -96., y).action, 15);
    }
    let jump = point(&mut p, anchor, 60, -96., -48.);
    assert_eq!((jump.action, jump.tile, jump.facing_left), (20, 135, 1));
    p.advance(667);
    assert_eq!(p.pointer_delay(), 60);
    p.advance(360);
    assert_eq!(p.pointer_delay(), 180);
    assert_eq!(sequence(&mut p, WAVE).action, 20);
    for departure in [0, 2, 3] {
        let mut p = settled(96, 400.);
        sequence(&mut p, &WAVE[..2]);
        p.pointer(0., 0., departure);
        assert_eq!(p.pointer_delay(), 180);
        assert_eq!(sequence(&mut p, &WAVE[2..]).action, 15);
        p.advance(241);
        assert_eq!(sequence(&mut p, WAVE).action, 20);
        p.advance(667);
        p.pointer(f64::NAN, f64::INFINITY, 2);
        p.advance(180);
        assert_eq!(sequence(&mut p, WAVE).action, 20);
    }
}

#[test]
fn observation_interval_backs_off_when_still_and_is_independent_of_animation_ticks() {
    let mut p = settled(96, 400.);
    let start = p.frame();
    assert_eq!((p.pointer_delay(), start.next_ms), (180, 250));
    point(&mut p, start, 0, 324., -32.);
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
fn eight_seconds_of_nearby_play_follow_the_live_sample_and_render_independently() {
    // 按宿主的两个独立截止时间唤醒。每次只提供此刻的指针，整轮不离远。
    fn replay(size: u32, sign: f64, high: bool, frame_ms: u32) -> Vec<(u32, u32)> {
        let mut p = settled(size, 400.);
        let anchor = p.frame();
        let profile = p.profile.clone();
        let mut now = 0;
        let mut next = p.pointer_delay();
        let mut end = 0;
        let mut x = anchor.x;
        let mut actions = Vec::new();
        while now < 8_000 {
            let dt = frame_ms.min(next - now).min(8_000 - now);
            let f = step(&mut p, dt);
            now += dt;
            assert!(sign * (f.x - x) >= -1e-9);
            x = f.x;
            if now < end {
                assert!(matches!(f.action, 2 | 20));
                assert_eq!(p.pointer_delay(), 60);
            } else {
                assert_eq!((f.action, f.y), (15, anchor.y));
                if now == end {
                    assert_eq!(p.pointer_delay(), 60);
                    next = now + p.pointer_delay();
                }
            }
            if now == next {
                let r = (f64::from(now % 480) - 240.).abs() / 10.;
                let dx = sign * (96. + r);
                let dy = if high { -64. } else { 8. };
                let play = point(&mut p, anchor, 0, dx, dy);
                if matches!(play.action, 2 | 20) {
                    assert_eq!(play.facing_left, u32::from(sign < 0.));
                    assert_eq!(play.tile, if play.action == 2 { 4 } else { 135 });
                    assert!((180..=900).contains(&(now - end)), "{actions:?}, {now}");
                    actions.push((now, play.action));
                    end = now + if play.action == 2 { 400 } else { 667 };
                    next = end;
                } else {
                    assert!(p.pointer_delay() > 0);
                    next = now + p.pointer_delay();
                }
            }
        }
        assert_eq!(p.profile, profile);
        assert!(p.reward_due());
        assert!(
            actions.len() >= 7 && (x - anchor.x).abs() > 8.,
            "{actions:?}"
        );
        if high {
            assert_eq!(actions[0].1, 20);
        } else {
            assert_eq!(actions[0].1, 2);
            assert!(actions.iter().any(|&(_, action)| action == 20));
        }
        actions
    }
    for high in [false, true] {
        let expected = replay(96, 1., high, 1);
        println!("8 秒单侧往返，高位 {high}，触发时刻与动作 {expected:?}");
        for size in [96, 104] {
            for sign in [1., -1.] {
                for frame_ms in [8, 16, 33, 100, 250] {
                    assert_eq!(replay(size, sign, high, frame_ms), expected);
                }
            }
        }
    }
}

#[test]
fn radial_reversals_and_alternating_sides_do_not_need_a_far_sample() {
    let mut p = settled(96, 400.);
    for (i, dx) in [1., -1., 1., -1., 1.].into_iter().enumerate() {
        let anchor = p.frame();
        if i == 2 {
            p.advance(300);
        }
        let points = if i % 2 == 0 {
            [92., 104., 92.]
        } else {
            [108., 92., 108.]
        };
        for x in points {
            point(&mut p, anchor, 60, x * dx, 4.);
        }
        let f = p.frame();
        assert_eq!(f.facing_left, u32::from(dx < 0.));
        assert_eq!(f.action, if i == 2 { 20 } else { 2 });
        p.advance(if f.action == 20 { 667 } else { 400 });
        assert_eq!(p.frame().y, anchor.y);
        assert_eq!(p.frame().x > anchor.x, i == 2);
    }
    let anchor = step(&mut p, 300);
    for x in [108., 92., 108.] {
        point(&mut p, anchor, 60, x, -58.);
    }
    assert_eq!(p.frame().action, 20);
}

#[test]
fn eight_second_waves_on_the_same_patch_change_tempo_and_keep_the_next_safe_jump() {
    for size in [96, 104] {
        for sign in [-1., 1.] {
            for motion in 0..6 {
                let mut p = settled(size, 400.);
                let base = step(&mut p, 230);
                let mut last = 0;
                let mut hits = [0, 0];
                let mut end = 0;
                let mut rests = Vec::new();
                for t in (0..=8_000).step_by(10) {
                    p.advance(10);
                    let delay = p.pointer_delay();
                    if delay == 0 || t - last < delay {
                        continue;
                    }
                    let phase = std::f64::consts::TAU * 1.04 * f64::from(t) / 1_000.;
                    let (x, y) = match motion {
                        0 => (1.22, -0.54 + 0.35 * phase.cos()),
                        1 => (1.22 + 0.36 * phase.sin(), -0.08),
                        2 => (1.22 + 0.25 * phase.cos(), -0.7 + 0.34 * phase.sin()),
                        3 => (1.38 * (0.45 * phase).cos(), -1.13),
                        4 => (1.22, -0.54),
                        _ => (1.22, -0.54 + 0.003 * phase.cos()),
                    };
                    let f = point(&mut p, base, 0, sign * x * 80., y * 80.);
                    last = t;
                    if matches!(f.action, 2 | 20) && t >= end {
                        if end > 0 {
                            rests.push(t - end);
                        }
                        hits[usize::from(f.action == 20)] += 1;
                        end = t + if f.action == 20 { 667 } else { 400 };
                    }
                }
                if motion >= 4 {
                    assert_eq!(hits, [0, 0]);
                } else {
                    let count = hits[0] + hits[1];
                    assert!((6..=11).contains(&count), "模式 {motion}，{hits:?}");
                    assert!(
                        hits[1] >= 2 && rests.iter().all(|&rest| rest >= 180),
                        "{motion} {hits:?} {rests:?}"
                    );
                    if motion < 2 {
                        assert!(hits[0] >= 2);
                        assert!(rests.iter().any(|&rest| (400..=700).contains(&rest)));
                    }
                }
            }
        }
    }
}

#[test]
fn a_close_target_does_not_produce_a_token_jump_or_consume_the_next_one() {
    let mut p = settled(96, 400.);
    for wait in [180, 180, 480] {
        p.advance(wait);
        let close = [(0, 110., -32.), (60, 94., -32.), (60, 73., -32.)];
        let play = sequence(&mut p, if wait == 480 { &close } else { LOW });
        assert_eq!(play.action, 2);
        assert_eq!(step(&mut p, 400).x, 400.);
    }
    p.advance(240);
    assert_eq!(sequence(&mut p, LOW).action, 20);
    let landing = step(&mut p, 667);
    assert!((landing.x - 414.4).abs() < 1e-9);
}

#[test]
fn rapid_passes_stationary_samples_and_tiny_tremors_do_not_even_swat() {
    for interval in [8, 16, 33, 60, 120, 180] {
        for mode in 0..3 {
            let mut p = settled(96, 400.);
            let anchor = p.frame();
            for now in (0..8_000).step_by(interval) {
                let dx = match mode {
                    0 => 96.,
                    1 => 96. + if now / interval % 2 == 0 { 2. } else { -2. },
                    _ => (now % 600) as f64 - 300.,
                };
                let f = point(&mut p, anchor, interval as u32, dx, -72.);
                assert!(!matches!(f.action, 2 | 20), "{interval}, {mode}, {now}");
            }
        }
    }
}

#[test]
fn low_swats_follow_a_ledge_and_yield_to_explicit_input() {
    for kind in 0..6 {
        let mut p = on_ledge(LEDGE);
        let before = p.frame();
        assert_eq!(sequence(&mut p, LOW).action, 2);
        p.advance(160);
        p.windows(&[PvWindow {
            left: LEDGE.left + 18.,
            top: LEDGE.top - 10.,
            ..LEDGE
        }]);
        let shifted = p.frame();
        assert_eq!(
            (shifted.tile, shifted.x, shifted.y, p.support()),
            (5, before.x + 18., before.y - 10., LEDGE.id)
        );
        match kind {
            0 => p.drag(450., 370.),
            1 => p.chat(true),
            2 => p.preferences(Preferences {
                paused: true,
                ..p.profile.prefs
            }),
            3 => p.preferences(Preferences {
                reduced: true,
                ..p.profile.prefs
            }),
            4 => assert!(p.gesture(Action::Roll)),
            _ => p.windows(&[]),
        }
        let f = p.frame();
        assert_eq!(f.action, [5, 15, 15, 15, 24, 6][kind]);
        assert_eq!(p.pointer_delay(), 0);
        if (1..=3).contains(&kind) {
            assert_eq!(f.next_ms, 0);
        }
    }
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
        let mid = step(&mut p, 375);
        assert_eq!(mid.action, 20);
        assert!(mid.x > start.x);
        assert!(p.gesture(action));
        let f = p.frame();
        assert_eq!((f.x, f.y, f.action), (mid.x, start.y, action as u32));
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
        let mid = step(&mut p, 375);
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
        assert_eq!((f.action, f.next_ms, f.x, f.y), (15, 0, mid.x, start.y));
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
    assert_eq!((p.frame().x, p.frame().y), (467., moved.top - foot(96.)));
}

#[test]
fn live_window_updates_during_takeoff_and_after_planting_apply_each_delta_once() {
    let mut still = on_ledge(LEDGE);
    let mut moving = on_ledge(LEDGE);
    for p in [&mut still, &mut moving] {
        sequence(p, APPROACH);
    }
    for time in 1..=667 {
        let expected = step(&mut still, 1);
        moving.advance(1);
        let dx = f64::from(time) * 0.125;
        let w = PvWindow {
            left: LEDGE.left + dx,
            right: LEDGE.right + dx,
            top: LEDGE.top + 0.5 * dx,
            ..LEDGE
        };
        moving.windows(&[w]);
        let f = moving.frame();
        assert_eq!(
            (moving.support(), f.action, f.tile),
            (LEDGE.id, expected.action, expected.tile)
        );
        assert!((f.x - expected.x - dx).abs() < 1e-9, "{time} ms {f:?}");
        assert!((f.y - expected.y - 0.5 * dx).abs() < 1e-9);
        moving.windows(&[w]);
        assert_eq!(step(&mut moving, 0), f);
    }
    moving.windows(&[LEDGE]);
    let landing = moving.frame();
    assert!((landing.x - 447.2).abs() < 1e-9);
    assert_eq!(step(&mut moving, 1_500).x, landing.x);
}

#[test]
fn clicks_hover_and_lost_support_keep_the_visible_horizontal_position_once() {
    for elapsed in [0, 125, 240, 375, 582, 583, 624, 625, 666] {
        for kind in 0..3 {
            let mut p = on_ledge(LEDGE);
            sequence(&mut p, APPROACH);
            let visible = step(&mut p, elapsed);
            match kind {
                0 => assert!(p.pat()),
                1 => p.hover(true),
                _ => p.windows(&[]),
            }
            let f = p.frame();
            assert_eq!(f.action, [4, 17, 6][kind]);
            assert_eq!(f.x, visible.x);
            if kind == 2 {
                assert_eq!(f.y, visible.y);
            }
            assert_eq!(step(&mut p, 0), f);
            assert_eq!(step(&mut p, 2_000).x, visible.x);
        }
    }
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
    let mut p = on_ledge(PvWindow {
        top: foot(96.) + 7.,
        ..LEDGE
    });
    assert_eq!(p.pointer_delay(), 180);
    assert_eq!(sequence(&mut p, APPROACH).action, 2);
    let mut p = on_ledge(LEDGE);
    let roof = PvWindow {
        id: 33,
        top: 5.,
        bottom: p.frame().y - 4.,
        ..LEDGE
    };
    p.windows(&[roof, LEDGE]);
    assert_eq!((p.support(), p.pointer_delay()), (LEDGE.id, 180));
    assert_eq!(sequence(&mut p, WAVE).action, 2);
    p.windows(&[LEDGE]);
    p.advance(760);
    assert_eq!(p.pointer_delay(), 180);
    let mut p = on_ledge(PvWindow {
        left: 408.,
        right: 488.,
        ..LEDGE
    });
    // Exactly one body fits, but the outside edge is clear for takeoff.
    assert_eq!(sequence(&mut p, WAVE).action, 20);
    assert!(step(&mut p, 400).x < 400.);
    assert_eq!(p.support(), 0);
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
    let mid = step(&mut p, 340);
    p.preferences(Preferences {
        size: 104,
        ..p.profile.prefs
    });
    let resized = p.frame();
    assert_eq!(
        (resized.action, resized.x, resized.y, p.support()),
        (15, mid.x - 4., LEDGE.top - foot(104.), LEDGE.id)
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
    let mut last_landing = 120 + 667;
    let mut loaf = false;
    let mut expected_x = initial.x - 43.2;
    while elapsed < 300_000 {
        let f = p.frame();
        assert_eq!(
            (p.support(), f.y, f.mood),
            (LEDGE.id, initial.y, initial.mood)
        );
        assert!((f.x - expected_x).abs() < 1e-8, "自主走动 {elapsed} ms");
        assert!(!matches!(f.action, 3 | 18));
        // 留出换姿势的时间，来回逗引，只有追扑能改变落脚点。
        if elapsed < 290_000
            && elapsed % 20_000 < 10_000
            && p.pointer_delay() != 0
            && matches!(f.action, 15 | 16)
        {
            let sign = if chases % 2 == 0 { -1. } else { 1. };
            for &(dt, x, y) in WAVE {
                point(&mut p, f, dt, x.abs() * sign, y);
            }
            assert_eq!(p.frame().action, 20);
            chases += 1;
            loaf |= f.action == 16;
            expected_x += sign * 43.2;
            last_landing = elapsed + 120 + 667;
            p.advance(667 + 480);
            elapsed += 1_267;
        } else {
            p.advance(200);
            elapsed += 200;
        }
    }
    assert!(chases >= 30 && loaf);
    // 追到新位置后也不会马上自己走开。五分钟到点后仍须恢复自主走跑。
    while elapsed < last_landing + 300_000 {
        let f = step(&mut p, 100);
        assert!(!matches!(f.action, 3 | 18));
        assert!((f.x - expected_x).abs() < 1e-8);
        elapsed += 100;
    }
    assert!((0..300).any(|_| matches!(step(&mut p, 100).action, 3 | 18)));
}
