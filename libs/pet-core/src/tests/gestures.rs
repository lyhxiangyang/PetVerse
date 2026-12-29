use super::motion::{AREA, event, original_art, pet, step};
use crate::{
    PvFrame,
    action::Event,
    pet::Pet,
    physics::{Bounds, Flight, body},
    store::Preferences,
};
use std::collections::HashSet;

const WIDE: Bounds = Bounds {
    left: -4_096.,
    right: 4_096.,
    ..AREA
};

fn release(p: &mut Pet, x: f64, y: f64, vx: f64, vy: f64) -> PvFrame {
    p.drag(x, y);
    p.release_2d(vx, vy);
    step(p, 0)
}

#[test]
fn hover_is_a_single_rate_limited_greeting_without_rewards() {
    let mut p = pet(51);
    let profile = p.profile.clone();
    p.hover(true);
    p.advance(200);
    for tile in 111..119 {
        p.hover(true);
        assert_eq!(event(&p), Event::Hover);
        let f = p.frame();
        assert_eq!((f.action, f.tile, f.next_ms), (17, tile, 125));
        p.hover(false);
        p.hover(true);
        p.advance(125);
    }
    assert_eq!(p.frame().action, 15);
    p.advance(4_799);
    p.hover(false);
    p.hover(true);
    assert_ne!(p.frame().action, 17);
    p.advance(1);
    p.hover(true); // no actual exit since the ignored enter
    assert_ne!(p.frame().action, 17);
    p.hover(false);
    p.hover(true);
    assert_eq!(step(&mut p, 200).action, 17);
    p.advance(7_000);
    p.hover(true);
    assert_ne!(p.frame().action, 17);
    assert_eq!(p.profile, profile);
    assert_eq!(p.replies, [0; 3]);
    assert!(p.reward_due());
}

#[test]
fn hover_yields_to_explicit_input_and_never_steals_a_held_or_flying_pet() {
    for action in [
        Event::Pat,
        Event::Walk,
        Event::Run,
        Event::Front,
        Event::Stand,
    ] {
        let mut p = pet(4);
        p.hover(true);
        assert_eq!(step(&mut p, 300).action, 17);
        assert!(p.gesture(action));
        assert_eq!(event(&p), action);
        assert_eq!(p.frame().action, p.pack.clips[p.pack.key(action)].code);
    }
    let mut p = pet(4);
    p.hover(true);
    p.drag(260., 100.);
    p.hover(false);
    p.advance(7_000);
    p.hover(true);
    assert_eq!(p.frame().action, 5);
    p.release_2d(0., 0.);
    p.hover(false);
    p.hover(true);
    assert_eq!(p.frame().action, 6);
    p.advance(4_000);
    p.hover(false);
    p.hover(true);
    assert_eq!(step(&mut p, 200).action, 17);
    assert_eq!(step(&mut p, 1_000).x, 260.);
}

#[test]
fn pause_reduced_motion_and_chat_interrupt_and_suppress_hover() {
    for kind in 0..3 {
        let mut p = pet(4);
        p.hover(true);
        assert_eq!(step(&mut p, 325).action, 17);
        if kind == 2 {
            p.chat(true);
        } else {
            p.preferences(Preferences {
                paused: kind == 0,
                reduced: kind == 1,
                size: 96,
            });
        }
        if kind == 2 {
            assert_eq!(event(&p), Event::ChatOpen);
            p.advance(740);
        }
        let still = p.frame();
        assert_eq!((still.action, still.next_ms), (15, 0));
        p.hover(false);
        p.advance(500_000);
        p.hover(true);
        assert_eq!(p.frame(), still);
    }
}

#[test]
fn a_floor_toss_keeps_drifting_through_both_halves_of_the_arc() {
    for size in [96, 104] {
        let body = f64::from(size) * 5. / 6.;
        let floor = AREA.bottom - f64::from(size);
        for sign in [-1., 1.] {
            let mut p = original_art(4);
            p.bounds(WIDE);
            p.preferences(Preferences {
                size,
                ..p.profile.prefs
            });
            let start = release(&mut p, 450., floor, sign * f64::MAX, -f64::MAX);
            assert_eq!((start.action, start.x, start.y), (6, 450., floor));
            assert_eq!(start.facing_left, u32::from(sign < 0.));
            let mut last = start;
            let mut apex = None;
            let mut landing = None;
            let mut prev_speed = 8.;
            for ms in 1..=1_900 {
                let f = step(&mut p, 1);
                let t = f64::from(ms) / 1_000.;
                let speed = sign * (f.x - last.x) * 1_000. / body;
                assert!(speed > 0. && speed <= prev_speed + 1e-9);
                prev_speed = speed;
                if f.action == 8 {
                    landing = Some(ms);
                    assert_eq!(f.y, floor);
                    assert!((sign * (f.x - 450.) / body - 6.029_413_554_683_204).abs() < 1e-9);
                    break;
                }
                assert!(speed >= 0.2 * 8.);
                if f.action == 6 {
                    assert!(apex.is_none() && f.y < last.y);
                    assert!((f.y - (floor + body * (10. * t * t - 10. * t))).abs() < 1e-9);
                } else {
                    assert_eq!(f.action, 7);
                    if apex.is_none() {
                        assert!((floor - f.y - 2.5 * body).abs() < 1e-9);
                        assert_eq!(f.tile, 34);
                        assert!(((f.x - 450.).abs() / body - 3.130_239_976_617).abs() < 1e-9);
                        apex = Some(ms);
                    } else {
                        let down = (f.y - last.y) * 1_000. / body;
                        assert!((0.0..=2.4).contains(&down), "{ms} ms, {down} B/s");
                        if ms > 700 {
                            assert!((down - 2.2).abs() < 1e-9);
                        }
                    }
                }
                last = f;
            }
            assert_eq!(apex, Some(500));
            let descent = landing.unwrap() - apex.unwrap();
            assert!((1_230..=1_240).contains(&descent));
            println!("{size}pt, {sign} 方向，极限上升 500 ms，下降 {descent} ms，落地前 2.2 B/s");
        }
    }
}

#[test]
fn release_thresholds_separate_placement_noise_and_intentional_flicks() {
    let mut p = pet(99);
    for (vx, vy) in [
        (239.99, 0.),
        (160., -160.),
        (f64::NAN, -640.),
        (640., f64::INFINITY),
    ] {
        release(&mut p, 400., 200., vx, vy);
        let f = step(&mut p, 100);
        assert_eq!((f.x, f.y), (400., 208.));
    }
    release(&mut p, 400., 200., 27.99, -240.);
    let up = step(&mut p, 100);
    assert_eq!((up.x, up.y), (400., 184.));
    release(&mut p, 400., 200., 28., 240.);
    let down = step(&mut p, 100);
    assert!(down.x > 400. && down.y == 232.);
    assert_eq!(release(&mut p, 0., 0., 240., 0.).action, 49);
    assert!(step(&mut p, 250).x > 0.);
    assert_eq!(release(&mut p, 10.01, 10.01, 0., 0.).action, 6);
    assert_eq!(release(&mut p, 5., 614., 0., 0.).action, 31);
    assert_eq!(event(&p), Event::LandSoft);
    assert_eq!(release(&mut p, 5., 600., 0., 0.).action, 47);
    assert_eq!(step(&mut p, 2_000).action, 6);
    assert_eq!(step(&mut p, 180).action, 8);
}

#[test]
fn steep_glides_keep_the_raw_axis_threshold_and_yield_to_a_reversed_throw() {
    for size in [96, 104] {
        let mut p = pet(9);
        p.preferences(Preferences {
            size,
            ..p.profile.prefs
        });
        let b = body(f64::from(size));
        for sign in [-1., 1.] {
            for vx in [0., 0.35 * b - 1e-6, 0.35 * b, 0.35 * b + 1e-6] {
                release(&mut p, 400., 250., sign * vx, -8. * b);
                let early = step(&mut p, 20);
                let late = step(&mut p, 1_980);
                let end = step(&mut p, 400);
                assert_eq!(end.action, 7);
                if vx < 0.35 * b {
                    assert_eq!((early.x, late.x, end.x), (400., 400., 400.));
                } else {
                    // 8 B/s 两轴同乘 0.8，横轴再取 80%。小分量既不丢失也不补速。
                    assert!((sign * (early.x - 400.) - 0.64 * vx * 0.02).abs() < 1e-6);
                    assert!((7.0..8.).contains(&(sign * (end.x - late.x))));
                }
                release(&mut p, end.x, end.y, -sign * 8. * b, -8. * b);
                let reversed = step(&mut p, 20);
                assert!((sign * (end.x - reversed.x) / b - 0.102_376_231_982).abs() < 1e-9);
            }
        }
    }
}

#[test]
fn only_an_upward_axis_at_or_above_the_threshold_extends_the_glide() {
    for size in [96, 104] {
        let mut p = pet(9);
        p.bounds(WIDE);
        p.preferences(Preferences {
            size,
            ..p.profile.prefs
        });
        let b = body(f64::from(size));
        let threshold = 0.35 * b;
        for vy in [-threshold, -threshold + 1e-6, 0., threshold, 3. * b] {
            release(&mut p, 400., 250., 8. * b, vy);
            let a = step(&mut p, 1_200);
            let late = step(&mut p, 300);
            assert_eq!(late.action, 7);
            if vy == -threshold {
                assert!(late.x > a.x);
            } else {
                assert_eq!(late.x, a.x);
                assert!((late.x - 400. - 3.776 * b).abs() < 1e-9);
            }
        }
    }
}

#[test]
fn a_different_floor_never_changes_a_toss_before_first_contact() {
    for size in [96., 104.] {
        let b = body(size);
        let floor = AREA.floor(size);
        for y in [floor, floor - 0.01, floor - b, 250., 1., 0.] {
            for (vx, vy) in [
                (0.35, -40.),
                (40., -0.35),
                (3., -1.4),
                (4., -5.),
                (7.9999, -8.),
                (8., -8.),
                (8.0001, -8.),
                (32., -32.),
            ] {
                for sign in [-1., 1.] {
                    let toss = |bottom| {
                        Flight::toss(
                            (400., y),
                            size,
                            Bounds { bottom, ..WIDE },
                            sign * vx * b,
                            vy * b,
                        )
                    };
                    let short = toss(720.);
                    let t = short.descent(floor).unwrap();
                    let x = short.at(t).0;
                    assert!((x - short.at(t * 0.75).0).abs() >= 0.12 * (x - 400.).abs());
                    for taller in [toss(1_440.), toss(2_160.)] {
                        for ms in (0..short.duration_ms).step_by(17) {
                            assert_eq!(short.position(ms), taller.position(ms));
                        }
                        assert_eq!(short.at(t), taller.at(t));
                    }
                }
            }
        }
    }
}

#[test]
fn shallow_angles_share_one_scale_and_braking_or_reversal_replaces_the_old_motion() {
    let mut p = pet(2);
    for sign in [-1., 1.] {
        for (vx, vy) in [
            (240., -115.),
            (1_800., -300.),
            (450., -1_500.),
            (3_500., 700.),
            (320., -320.),
            (320.001, -320.),
            (1e308, -5e307),
        ] {
            let start = release(&mut p, 450., 300., sign * vx, vy);
            let f = step(&mut p, 20);
            // 用瞬时初速恢复角度。20 ms 内平滑减速造成的水平偏差不超过千分之一。
            let arc = Flight::toss((start.x, start.y), 96., AREA, sign * vx, vy);
            let x_speed = sign * arc.horizontal() / 0.8;
            let y_speed = (f.y - start.y - 800. * 0.02_f64.powi(2)) / 0.02;
            assert!((y_speed / x_speed - vy / vx).abs() < 1e-9);
            assert!(((f.x - start.x) / (0.02 * arc.horizontal()) - 1.).abs() < 0.001);
            assert!(x_speed > 0. && x_speed <= 800. + 1e-8);
            if vy < 0. {
                assert!(f.y < start.y);
            }
        }
        let mid = step(&mut p, 240);
        release(&mut p, mid.x, mid.y, 0., 0.);
        let braking = step(&mut p, 100);
        assert_eq!(braking.x, mid.x);
        assert!(braking.y > mid.y);
        release(&mut p, braking.x, braking.y, -sign * 800., -400.);
        assert!((step(&mut p, 100).x - braking.x) * sign < 0.);
    }
}

#[test]
fn extreme_finite_axes_and_zero_or_tiny_reach_remain_bounded() {
    for vx in [0., 28., -28., 1e308, -1e308, f64::MAX, -f64::MAX] {
        for vy in [-1e308, 1e308, -28., 0., 28.] {
            let mut p = original_art(41);
            let mut f = release(&mut p, 450., 275., vx, vy);
            for _ in 0..650 {
                if f.action == 8 {
                    break;
                }
                let next = step(&mut p, 10);
                assert!((0.0..=904.).contains(&next.x) && (0.0..=624.).contains(&next.y));
                if vy >= 0. {
                    assert!((next.x - 450.).abs() <= 400.);
                }
                assert!((next.x - f.x) * vx.signum() >= 0.);
                if vx == 0. || (vx.abs() == 28. && vy.abs() > 1e307) {
                    assert_eq!(next.x, 450.);
                }
                f = next;
            }
            assert_eq!((f.action, f.y), (8, 624.), "{vx} {vy}");
        }
    }
}

#[test]
fn tosses_slow_down_smoothly_over_long_drops_and_keep_downward_launch_speed() {
    for vy in [-640., 0., 640.] {
        let mut p = original_art(11);
        let start = release(&mut p, 260., 160., 280., vy);
        let spread = if vy < 0. { 320 } else { 167 };
        let mut prev = start;
        let mut last_speed = 0.8 * vy;
        let mut cruising = 0;
        for t in 1..=5_000 {
            let f = step(&mut p, 1);
            if f.action == 8 {
                assert_eq!(f.y, 624.);
                break;
            }
            assert_eq!(f.action, if t < spread { 6 } else { 7 });
            if t == 100 {
                assert!((f.y - (168. + 0.08 * vy)).abs() < 1e-9);
            }
            let speed = (f.y - prev.y) * 1_000.;
            assert!(
                (speed - last_speed).abs() < 4.,
                "突变 {t} ms {speed} {last_speed}"
            );
            if t > spread + 200 {
                assert!((speed - 176.).abs() < 1e-7);
                cruising += 1;
            }
            last_speed = speed;
            prev = f;
        }
        assert!(cruising > 1_000);
        assert_eq!(p.frame().action, 8);
    }
}

#[test]
fn both_walls_catch_the_rising_arc_but_adjacent_or_low_throws_do_not_stick() {
    for right in [true, false] {
        let edge = if right { 904. } else { 0. };
        let sign = if right { 1. } else { -1. };
        let mut p = pet(23);
        let vx = 640. * sign;
        release(&mut p, edge - sign * 100., 400., vx, -640.);
        let airborne = step(&mut p, 252);
        assert_eq!(
            (airborne.action, airborne.facing_left),
            (44, (!right).into())
        );
        assert!((0.3..0.4).contains(&(airborne.x - edge).abs()));
        let grip = step(&mut p, 1);
        assert_eq!(
            (grip.action, grip.facing_left, grip.x, grip.tile),
            (53, right.into(), edge, 186)
        );
        assert!((grip.y - 321.679_096_456_832).abs() < 1e-9);
        assert_eq!(grip.next_ms, 80);
        let held = step(&mut p, 199);
        assert_eq!((held.y, held.tile, held.next_ms), (grip.y, 79, 1));
        let sliding = step(&mut p, 51);
        assert!(sliding.y > grip.y && sliding.tile == 80);
        let last = step(&mut p, 2_279);
        assert!(last.y < 624. && last.next_ms == 1 && last.action == 13);
        assert_eq!(step(&mut p, 1).action, 57);
        assert_eq!(p.frame().y, 624.);
        for gap in [0., 0.25, 10.] {
            let x = edge - gap * sign;
            let start = release(&mut p, x, 400., vx, -640.);
            assert_eq!(event(&p), Event::ThrowUp);
            assert_eq!(start.action, 29);
            let apex = step(&mut p, 320);
            assert_eq!((apex.x, apex.action), (x, 51));
            assert!((apex.y - 318.08).abs() < 1e-9);
            assert_eq!(step(&mut p, 2_000).action, 58);
        }
        release(&mut p, edge - sign * 32., 600., vx, 0.);
        let low = step(&mut p, 79);
        assert_eq!((low.action, low.x), (54, edge));
        assert!((low.y - 604.9928).abs() < 1e-9);
        assert!((step(&mut p, 21).y - 608.).abs() < 1e-9);
        assert_eq!(step(&mut p, 180).action, 59);
    }
}

#[test]
fn a_narrow_screen_only_clips_the_arc_from_the_first_wall_contact() {
    for size in [96., 104.] {
        for vx in [-640., 640.] {
            let start = (450., 250.);
            let free = Flight::toss(start, size, WIDE, vx, -640.);
            let end = free.descent(AREA.floor(size)).unwrap();
            // 分别在出手、平滑减速、末段滑翔、余高不足半身位时遇墙。
            for t in [0.0404, 0.4004, 1.6004, end - 0.1] {
                let (edge, y) = free.at(t);
                let area = Bounds {
                    left: edge.min(start.0),
                    right: edge.max(start.0) + size,
                    ..AREA
                };
                let clipped = Flight::toss(start, size, area, vx, -640.);
                let before = (t * 1_000.).floor() as u64;
                assert_eq!(clipped.position(before), free.position(before));
                if AREA.floor(size) - y >= 0.5 * body(size) {
                    assert_eq!(clipped.duration_ms, before + 1);
                    assert!((clipped.wall.unwrap() - edge).abs() < 1e-9);
                    assert!((clipped.position(before + 1).1 - y).abs() < 1e-9);
                } else {
                    assert!(clipped.wall.is_none());
                    assert_eq!(clipped.duration_ms, free.duration_ms);
                    for ms in before + 1..=free.duration_ms {
                        let (x, y) = clipped.position(ms);
                        assert!((x - edge).abs() < 1e-9);
                        assert_eq!(y, free.position(ms).1);
                    }
                }
            }
        }
    }
}

#[test]
fn a_glide_beyond_five_bodies_still_grips_then_climbs_down_either_wall() {
    let area = Bounds {
        bottom: 1_440.,
        ..AREA
    };
    for (size, contact, landing) in [(96, 4_071, 8_241), (104, 3_664, 7_574)] {
        let mut p = pet(9);
        p.bounds(area);
        p.preferences(Preferences {
            size,
            ..p.profile.prefs
        });
        for sign in [-1., 1.] {
            let edge = if sign < 0. {
                area.left
            } else {
                area.end(f64::from(size))
            };
            release(&mut p, edge - sign * 600., 250., sign * 640., -640.);
            let approaching = step(&mut p, contact - 1);
            assert_eq!(approaching.action, 7);
            assert!((0.0..0.1).contains(&(sign * (edge - approaching.x))));
            let grip = step(&mut p, 1);
            assert_eq!(
                (grip.action, grip.x, grip.facing_left),
                (54, edge, u32::from(sign > 0.))
            );
            assert_eq!(step(&mut p, 199).y, grip.y);
            assert!(step(&mut p, 51).y > grip.y);
            let last = step(&mut p, landing - contact - 251);
            assert_eq!((last.action, last.next_ms), (13, 1));
            let landed = step(&mut p, 1);
            assert_eq!(
                (landed.action, landed.x, landed.y),
                (57, edge, area.floor(f64::from(size)))
            );
        }
    }
}

#[test]
fn a_toss_near_the_top_has_a_single_apex_and_paused_throws_never_grip() {
    let mut p = pet(9);
    release(&mut p, 400., 8., 640., -640.);
    assert!(step(&mut p, 99).y > 0.);
    assert_eq!(step(&mut p, 1).y, 0.);
    let glide = step(&mut p, 1);
    assert!(glide.action == 52 && glide.y > 0.);
    assert_eq!(step(&mut p, 164).action, 7);
    p.preferences(Preferences {
        paused: true,
        ..p.profile.prefs
    });
    release(&mut p, 804., 400., 640., -640.);
    for _ in 0..300 {
        let f = step(&mut p, 16);
        assert!(!matches!(f.action, 12..=14));
    }
    assert_eq!(
        (p.frame().x, p.frame().y, p.frame().next_ms),
        (904., 624., 0)
    );
}

#[test]
fn fast_releases_never_bounce_teleport_or_peek_and_only_climb_on_contact() {
    for size in [96, 104] {
        let mut p = original_art(19);
        p.preferences(Preferences {
            size,
            ..p.profile.prefs
        });
        let body = f64::from(size) * 5. / 6.;
        let right = AREA.end(f64::from(size));
        let floor = AREA.floor(f64::from(size));
        for x in [0., 4., 450., right - 4., right] {
            for y in [0., 2., 70., 400., floor - 2., floor] {
                for vx in [-1e8, -300., 300., 1e8] {
                    for vy in [-1e8, -400., 0., 400., 1e8] {
                        let mut prev = release(&mut p, x, y, vx, vy);
                        let mut descending = vy >= 0.;
                        for _ in 0..450 {
                            if prev.action == 8 {
                                break;
                            }
                            let f = step(&mut p, 16);
                            assert!(matches!(f.action, 6..=8 | 13));
                            if f.action == 13 {
                                assert_eq!(f.x, if vx < 0. { 0. } else { right });
                                assert_eq!(f.facing_left, u32::from(vx > 0.));
                                assert!((f.x - x).abs() > 10.);
                            }
                            assert!((0.0..=right).contains(&f.x) && (0.0..=floor).contains(&f.y));
                            assert!(y - f.y <= 2.5 * body + 1e-9);
                            if vy >= 0. {
                                assert!((f.x - x).abs() <= 5. * body + 1e-9);
                            }
                            assert!((f.x - prev.x) * vx >= 0.);
                            assert!((f.x - prev.x).abs() <= 8. * body * 0.016 + 1e-9);
                            assert!((f.y - prev.y).abs() <= 13.34 * body * 0.016 + 1e-9);
                            assert!(!descending || f.y >= prev.y);
                            descending |= f.y > prev.y;
                            prev = f;
                        }
                        assert_eq!((prev.action, prev.y), (8, floor));
                    }
                }
            }
        }
    }
}

#[test]
fn a_corner_grips_the_ceiling_before_releasing_into_a_straight_drop() {
    let mut p = pet(1);
    let f = release(&mut p, 5., 10., 0., 0.);
    assert_eq!((f.action, f.y), (48, 10.));
    assert!((0.0..10.).contains(&step(&mut p, 60).y));
    assert_eq!(step(&mut p, 65).y, 0.);
    let end = step(&mut p, 3_874);
    assert_eq!((end.action, end.tile, end.x, end.y), (14, 94, 5., 0.));
    assert_eq!(step(&mut p, 1).action, 55);
    assert_eq!(step(&mut p, 167).action, 7);
    let f = step(&mut p, 3_200);
    assert_eq!((f.action, f.x, f.y), (58, 5., 624.));
}

#[test]
fn peek_and_alternating_paws_are_mirrored_and_pause_on_each_grip() {
    for (x, target, left) in [(10., 0., 0), (894., 904., 1)] {
        let mut p = pet(2);
        let start = release(&mut p, x, 224., 0., 0.);
        assert_eq!((start.action, start.x, start.facing_left), (47, x, left));
        assert_eq!(step(&mut p, 125).x, target);
        assert_eq!(step(&mut p, 1_874).tile, 78);
        let mut f = step(&mut p, 1);
        // Ten equal strides. Check every advertised boundary independently
        // of the core's phase lookup, including both alternating paw groups.
        let steps: [(u32, u32); 10] = [
            (200, 220),
            (55, 205),
            (40, 190),
            (55, 205),
            (175, 225),
            (55, 205),
            (40, 190),
            (55, 205),
            (70, 230),
            (110, 290),
        ];
        for (i, (hold, slide)) in steps.into_iter().enumerate() {
            let grip = 79 + (i as u32 % 2) * 4;
            for t in 0..hold + slide {
                assert_eq!((f.action, f.facing_left, f.x), (13, left, target));
                assert!(f.y < 624.);
                if t <= hold {
                    assert_eq!(f.y, 224. + 40. * i as f64);
                }
                if t < hold {
                    assert_eq!((f.tile, f.next_ms), (grip, hold - t));
                } else {
                    let u = t - hold;
                    let beat = u * 3 / slide;
                    let end = ((beat + 1) * slide).div_ceil(3);
                    assert_eq!((f.tile, f.next_ms), (grip + beat + 1, (end - u).min(16)));
                }
                let prev = f;
                f = step(&mut p, 1);
                assert!((prev.y..=prev.y + 0.4).contains(&f.y));
            }
        }
        assert_eq!((f.action, f.x, f.y), (57, target, 624.));
    }
}

#[test]
fn same_events_replay_identically_at_different_render_rates() {
    fn replay(pattern: &[u32]) -> Vec<PvFrame> {
        let mut p = pet(412);
        let mut trace = Vec::new();
        let mut intervals = pattern.iter().copied().cycle();
        let mut sample = |p: &mut Pet, mut remaining: u32| {
            while remaining > 0 {
                let chunk = remaining.min(intervals.next().unwrap());
                p.advance(chunk);
                remaining -= chunk;
            }
            p.frame()
        };
        for (x, y, vx, vy) in [
            (450., 620., -600., -640.),
            (898., 100., 10., 10.),
            (8., 2., 0., 0.),
            (2., 223., 0., 0.),
            (3., 34., 455., 347.),
        ] {
            trace.push(release(&mut p, x, y, vx, vy));
            for dt in [
                83, 42, 42, 166, 333, 167, 167, 300, 699, 1, 125, 2_123, 2_250, 3_999,
            ] {
                trace.push(sample(&mut p, dt));
            }
        }
        for _ in 0..1_800 {
            trace.push(sample(&mut p, 500));
        }
        trace
    }
    let expected = replay(&[1]);
    for action in [
        3, 6, 7, 9, 10, 11, 12, 13, 14, 15, 16, 18, 19, 22, 23, 24, 25, 26, 44, 47, 48, 57, 58,
    ] {
        assert!(
            expected.iter().any(|f| f.action == action),
            "action {action}"
        );
    }
    for pattern in [
        &[8, 8, 9][..],
        &[16, 17, 17],
        &[33, 33, 34],
        &[1, 120, 7, 1_400, 4_999],
        &[6_000],
    ] {
        let actual = replay(pattern);
        for (i, (a, b)) in actual.iter().zip(&expected).enumerate() {
            assert_eq!(a, b, "sample {i} at intervals {pattern:?}");
        }
    }
}

#[test]
fn early_idle_is_varied_but_never_moves_or_claims_a_reward() {
    let pool: HashSet<_> = pet(0).pack.activities.iter().map(|a| a.event).collect();
    let mut all_seen = HashSet::new();
    for seed in 0..64 {
        let mut p = pet(seed);
        let profile = p.profile.clone();
        release(&mut p, 400., 624., 0., 0.);
        assert_eq!(step(&mut p, 3_349).action, 15);
        let mut f = step(&mut p, 1);
        assert!(pool.contains(&event(&p)));
        use crate::routine::Intent;
        let plays = [
            Event::IdlePlay,
            Event::IdleHop,
            Event::IdleRoll,
            Event::IdleWave,
        ];
        let mut play = (seed as usize + 1) % plays.len();
        let mut recent = [None; 2];
        let mut previous = None;
        let mut seen = HashSet::new();
        let mut gap = 0;
        for _ in 0..2_375 {
            assert_eq!((f.x, f.y, f.mood), (400., 624., profile.mood));
            let action = event(&p);
            assert!(matches!(action, Event::Front | Event::Rest) || pool.contains(&action));
            if pool.contains(&action) && Some(action) != previous {
                let intent = Intent::from_event(action).unwrap();
                assert_ne!(recent, [Some(intent); 2]);
                recent = [recent[1], Some(intent)];
                if intent == Intent::Play {
                    assert_eq!(action, plays[play]);
                    play = (play + 1) % plays.len();
                }
                seen.insert(action);
                gap = 0;
            }
            gap += 125;
            assert!(gap <= 20_125, "no idle gesture for {gap}ms");
            previous = Some(action);
            f = step(&mut p, 125);
        }
        assert!(seen.len() >= 6);
        all_seen.extend(seen);
        assert_eq!(p.profile, profile);
        assert_eq!(p.replies, [0; 3]);
        assert!(p.reward_due());
    }
    assert_eq!(all_seen, pool);
}

#[test]
fn advertised_wakeups_play_every_idle_tile_and_sleep_between_grips() {
    let mut p = original_art(8);
    let mut f = release(&mut p, 904., 200., 0., 0.);
    assert_eq!(f.next_ms, 250);
    f = release(&mut p, 450., 0., 0., 0.);
    for tile in (87..95).cycle().take(24) {
        assert_eq!((f.action, f.tile), (14, tile));
        assert!((166..=167).contains(&f.next_ms));
        f = step(&mut p, f.next_ms);
    }
    assert_eq!(f.action, 6);
    p.recover();
    p.preferences(Preferences {
        size: 104,
        ..p.profile.prefs
    });
    f = step(&mut p, 3_000);
    let pool: HashSet<_> = p.pack.activities.iter().map(|a| a.event).collect();
    assert!(pool.contains(&event(&p)));
    let mut clips = 0;
    for _ in 0..2_000 {
        if pool.contains(&event(&p)) {
            let pack = p.pack.clone();
            let clip = &pack.clips[p.display().clip as usize];
            let mut elapsed = 0;
            while p.display().flags & crate::flags::TRANSITION != 0 {
                elapsed += f.next_ms;
                assert!(elapsed <= 167);
                f = step(&mut p, f.next_ms);
            }
            for &tile in &clip.frames {
                assert_eq!(f.tile, tile);
                elapsed += f.next_ms;
                f = step(&mut p, f.next_ms);
            }
            assert_eq!(elapsed, clip.duration as u32);
            assert!(matches!(event(&p), Event::Front | Event::Rest));
            clips += 1;
        }
        assert!(f.next_ms > 0);
        f = step(&mut p, f.next_ms);
    }
    assert!(clips >= 10);
}

#[test]
fn a_happier_pet_is_more_likely_to_play_with_its_star() {
    let playful = |mood| {
        (0..512)
            .filter(|&seed| {
                let mut p = pet(seed);
                p.profile.mood = mood;
                step(&mut p, 3_000);
                event(&p) == Event::IdlePlay
            })
            .count()
    };
    assert!(playful(100) > playful(0));
}

#[test]
fn reducing_motion_suppresses_throws_and_clears_existing_momentum() {
    let mut p = pet(10);
    release(&mut p, 400., 400., -600., -600.);
    let f = step(&mut p, 300);
    p.preferences(Preferences {
        reduced: true,
        ..p.profile.prefs
    });
    let rest = step(&mut p, 4_500);
    assert_eq!((rest.x, rest.y, rest.next_ms), (f.x, 624., 0));
    let floor = release(&mut p, 300., 624., 640., -640.);
    assert_eq!((floor.action, floor.y), (8, 624.));
    release(&mut p, 300., 300., 640., -640.);
    let drop = step(&mut p, 100);
    assert_eq!((drop.x, drop.y), (300., 308.));
}

#[test]
fn paused_reduced_and_chat_sessions_cancel_edge_and_idle_timers() {
    for (x, y, age) in [
        (0., 240., 500),
        (904., 240., 2_500),
        (320., 5., 1_500),
        (320., 624., 3_350),
    ] {
        for kind in 0..3 {
            let mut p = pet(2);
            release(&mut p, x, y, 0., 0.);
            let before = step(&mut p, age);
            assert!(matches!(before.action, 9..=14 | 19 | 22..=26));
            if kind == 2 {
                p.chat(true);
            } else {
                p.preferences(Preferences {
                    paused: kind == 0,
                    reduced: kind == 1,
                    size: 96,
                });
            }
            let still = step(&mut p, 4_500);
            assert_eq!((still.action, still.y, still.next_ms), (15, 624., 0));
            assert_eq!(still.x, before.x);
            assert_eq!(step(&mut p, 3_721), still);
            assert_eq!(step(&mut p, u32::MAX), still);
            assert_eq!(
                release(&mut p, 0., 0., 0., 0.).action,
                if kind == 1 { 6 } else { 48 }
            );
            assert_eq!(step(&mut p, 4_500).next_ms, 0);
            if kind == 2 {
                p.chat(false);
            } else {
                p.preferences(Preferences {
                    paused: false,
                    reduced: false,
                    size: 96,
                });
            }
            let awake = step(&mut p, 2_999);
            assert_eq!((awake.action, awake.x, awake.next_ms), (15, 0., 1));
        }
    }
}

#[test]
fn drag_recover_resize_display_and_sleep_discard_stale_paths() {
    let display = Bounds {
        left: -1_320.,
        top: -780.,
        right: -20.,
        bottom: -60.,
    };
    for (x, y, vx, vy, age, action) in [
        (0., 100., 0., 0., 200, 12),
        (904., 100., 0., 0., 2_222, 13),
        (450., 5., 0., 0., 1_200, 14),
        (450., 624., 640., -640., 300, 44),
        (450., 624., 640., -640., 600, 7),
        (804., 400., 640., -640., 300, 53),
    ] {
        let scene = || {
            let mut p = pet(5);
            release(&mut p, x, y, vx, vy);
            let f = step(&mut p, age);
            assert_eq!(f.action, action);
            assert!(!p.gesture(Event::Pat));
            p.bounds(AREA);
            assert_eq!(p.frame(), f);
            p
        };
        let mut p = scene();
        p.drag(333., 600.);
        assert_eq!(step(&mut p, 4_999).action, 5);
        p.release_2d(0., 0.);
        let rest = step(&mut p, 600);
        assert_eq!((rest.x, rest.y, rest.action), (333., 624., 15));
        let mut p = scene();
        p.recover();
        let safe = p.frame();
        let later = step(&mut p, 4_999);
        assert_eq!((later.x, later.y), (safe.x, 624.));
        let mut p = scene();
        p.preferences(Preferences {
            size: 104,
            ..p.profile.prefs
        });
        let resized = step(&mut p, 4_500);
        assert!(resized.x >= 0. && resized.x <= 896.);
        assert_eq!((resized.y, resized.size), (616., 104.));
        let mut p = scene();
        p.bounds(display);
        let switched = step(&mut p, 4_500);
        assert_eq!((switched.x, switched.y), (-116., -156.));
        let mut p = scene();
        let mut uninterrupted = scene();
        let wake = step(&mut p, 8_001);
        for _ in 0..8_001 {
            uninterrupted.advance(1);
        }
        assert_eq!(wake, uninterrupted.frame());
        assert_eq!(wake.y, 624.);
        assert_eq!(step(&mut p, 4_000).x, wake.x);
    }
}
