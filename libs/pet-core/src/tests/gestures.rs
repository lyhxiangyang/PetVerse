use super::motion::{AREA, pet, step};
use crate::{PvFrame, action::Action, pet::Pet, physics::Bounds, store::Preferences};

fn release(p: &mut Pet, x: f64, y: f64, vx: f64, vy: f64) -> PvFrame {
    p.drag(x, y);
    p.release_2d(vx, vy);
    step(p, 0)
}

#[test]
fn hover_is_a_single_rate_limited_greeting_without_rewards() {
    let mut p = pet(51);
    let profile = p.profile.clone();
    for tile in 111..119 {
        p.hover(true);
        let f = p.frame();
        assert_eq!((f.action, f.tile, f.next_ms), (17, tile, 125));
        p.hover(false);
        p.hover(true);
        p.advance(125);
    }
    assert_eq!(p.frame().action, 15);
    p.advance(4_999);
    p.hover(false);
    p.hover(true);
    assert_ne!(p.frame().action, 17);
    p.advance(1);
    p.hover(true); // no actual exit since the ignored enter
    assert_ne!(p.frame().action, 17);
    p.hover(false);
    p.hover(true);
    assert_eq!(p.frame().action, 17);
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
        Action::Pat,
        Action::Walk,
        Action::Run,
        Action::Front,
        Action::Stand,
    ] {
        let mut p = pet(4);
        p.hover(true);
        assert_eq!(step(&mut p, 300).action, 17);
        assert!(p.gesture(action));
        assert_eq!(p.frame().action, action as u32);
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
    assert_eq!(p.frame().action, 17);
    assert_eq!(step(&mut p, 1_000).x, 260.);
}

#[test]
fn pause_reduced_motion_and_chat_interrupt_and_suppress_hover() {
    for kind in 0..3 {
        let mut p = pet(4);
        p.hover(true);
        assert_eq!(step(&mut p, 125).action, 17);
        if kind == 2 {
            p.chat(true);
        } else {
            p.preferences(Preferences {
                paused: kind == 0,
                reduced: kind == 1,
                size: 96,
            });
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
            let mut p = pet(4);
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
                assert!((0.0..=prev_speed + 1e-9).contains(&speed));
                prev_speed = speed;
                if f.action == 8 {
                    landing = Some(ms);
                    assert_eq!(f.y, floor);
                    assert!((f.x - 450. - sign * 5. * body).abs() < 1e-9);
                    break;
                }
                if f.action == 6 {
                    assert!(apex.is_none() && f.y < last.y);
                    assert!((f.y - (floor + body * (10. * t * t - 10. * t))).abs() < 1e-9);
                } else {
                    assert_eq!(f.action, 7);
                    if apex.is_none() {
                        assert!((floor - f.y - 2.5 * body).abs() < 1e-9);
                        assert_eq!(f.tile, 34);
                        assert!((3.7..=3.8).contains(&((f.x - 450.).abs() / body)));
                        apex = Some(ms);
                    } else {
                        let down = (f.y - last.y) * 1_000. / body;
                        assert!((0.0..=2.4).contains(&down), "{ms} ms, {down} B/s");
                        if ms > 700 {
                            assert!((down - 2.2).abs() < 1e-9);
                        }
                    }
                }
                if ms <= 930 {
                    assert!(speed > 0.);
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
    assert_eq!(release(&mut p, 0., 0., 240., 0.).action, 6);
    assert!(step(&mut p, 250).x > 0.);
    assert_eq!(release(&mut p, 10.01, 10.01, 0., 0.).action, 6);
    assert_eq!(release(&mut p, 5., 614., 0., 0.).action, 8);
    assert_eq!(release(&mut p, 5., 600., 0., 0.).action, 12);
    assert_eq!(step(&mut p, 2_000).action, 6);
    assert_eq!(step(&mut p, 180).action, 8);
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
            // 前 20 ms 内尚未减速。去掉水平阻尼和重力，恢复出手角度。
            let x_speed = sign * (f.x - start.x) / (0.8 * 0.02);
            let y_speed = (f.y - start.y - 800. * 0.02_f64.powi(2)) / 0.02;
            assert!((y_speed / x_speed - vy / vx).abs() < 1e-9);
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
            let mut p = pet(41);
            let mut f = release(&mut p, 450., 275., vx, vy);
            for _ in 0..650 {
                if f.action == 8 {
                    break;
                }
                let next = step(&mut p, 10);
                assert!((50.0..=850.).contains(&next.x) && (0.0..=624.).contains(&next.y));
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
        let mut p = pet(11);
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
        let airborne = step(&mut p, 244);
        assert_eq!(
            (airborne.action, airborne.facing_left),
            (6, (!right).into())
        );
        assert!((airborne.x - edge).abs() < 0.2);
        let grip = step(&mut p, 1);
        assert_eq!(
            (grip.action, grip.facing_left, grip.x, grip.tile),
            (13, right.into(), edge, 79)
        );
        assert!((grip.y - (400. - 125. + 800. * (100_f64 / 409.6).powi(2))).abs() < 1e-9);
        assert_eq!(step(&mut p, 83).y, grip.y);
        assert!(step(&mut p, 200).y > grip.y);
        assert_eq!(step(&mut p, 2_384).action, 8);
        assert_eq!(p.frame().y, 624.);
        for gap in [0., 0.25, 10.] {
            let x = edge - gap * sign;
            let start = release(&mut p, x, 400., vx, -640.);
            assert_eq!(start.action, 6);
            let apex = step(&mut p, 320);
            assert_eq!((apex.x, apex.action), (x, 7));
            assert!((apex.y - 318.08).abs() < 1e-9);
            assert_eq!(step(&mut p, 2_000).action, 8);
        }
        release(&mut p, edge - sign * 32., 600., vx, 0.);
        let low = step(&mut p, 79);
        assert_eq!((low.action, low.x), (6, edge));
        assert!((low.y - 604.9928).abs() < 1e-9);
        assert!((step(&mut p, 21).y - 608.).abs() < 1e-9);
        assert_eq!(step(&mut p, 180).action, 8);
    }
}

#[test]
fn a_toss_near_the_top_has_a_single_apex_and_paused_throws_never_grip() {
    let mut p = pet(9);
    release(&mut p, 400., 8., 640., -640.);
    assert!(step(&mut p, 99).y > 0.);
    assert_eq!(step(&mut p, 1).y, 0.);
    let glide = step(&mut p, 1);
    assert!(glide.action == 7 && glide.y > 0.);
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
        let mut p = pet(19);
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
                            assert!(
                                (f.x - x).abs() <= 5. * body + 1e-9 && y - f.y <= 2.5 * body + 1e-9
                            );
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
    assert_eq!((f.action, f.y), (14, 10.));
    assert!((0.0..10.).contains(&step(&mut p, 60).y));
    assert_eq!(step(&mut p, 65).y, 0.);
    let end = step(&mut p, 3_874);
    assert_eq!((end.action, end.tile, end.x, end.y), (14, 94, 5., 0.));
    assert_eq!(step(&mut p, 1).action, 6);
    assert_eq!(step(&mut p, 167).action, 7);
    let f = step(&mut p, 3_200);
    assert_eq!((f.action, f.x, f.y), (8, 5., 624.));
}

#[test]
fn peek_and_alternating_paws_are_mirrored_and_pause_on_each_grip() {
    for (x, target, left) in [(10., 0., 0), (894., 904., 1)] {
        let mut p = pet(2);
        let start = release(&mut p, x, 224., 0., 0.);
        assert_eq!((start.action, start.x, start.facing_left), (12, x, left));
        assert_eq!(step(&mut p, 125).x, target);
        assert_eq!(step(&mut p, 1_874).tile, 78);
        let mut f = step(&mut p, 1);
        for t in 0..3_334 {
            assert_eq!((f.action, f.facing_left, f.x), (13, left, target));
            let phase = (t * 3) % 1_000;
            if phase < 250 {
                assert_eq!(f.y, 224. + 40. * f64::from(t * 3 / 1_000));
            }
            let prev = f;
            f = step(&mut p, 1);
            assert!((prev.y..=prev.y + 0.25).contains(&f.y));
        }
        assert_eq!((f.action, f.x, f.y), (8, target, 624.));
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
        3, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 18, 19, 22, 23, 24, 25, 26,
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
    for seed in 0..64 {
        let mut p = pet(seed);
        let profile = p.profile.clone();
        release(&mut p, 400., 624., 0., 0.);
        assert_eq!(step(&mut p, 3_349).action, 15);
        let mut f = step(&mut p, 1);
        assert!(matches!(f.action, 9..=11 | 19 | 22..=26));
        let mut recent = [0; 2];
        let mut previous = 0;
        let mut seen = 0u32;
        let mut gap = 0;
        for _ in 0..2_375 {
            assert_eq!((f.x, f.y, f.mood), (400., 624., profile.mood));
            assert!(matches!(f.action, 15 | 16 | 9..=11 | 19 | 22..=26));
            if !matches!(f.action, 15 | 16) && f.action != previous {
                assert!(!recent.contains(&f.action));
                recent = [recent[1], f.action];
                seen |= 1 << f.action;
                gap = 0;
            }
            gap += 125;
            assert!(gap <= 20_125, "no idle gesture for {gap}ms");
            previous = f.action;
            f = step(&mut p, 125);
        }
        assert_eq!(seen.count_ones(), 9);
        assert_eq!(p.profile, profile);
        assert_eq!(p.replies, [0; 3]);
        assert!(p.reward_due());
    }
}

#[test]
fn advertised_wakeups_play_every_idle_tile_and_sleep_between_grips() {
    let mut p = pet(8);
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
    assert!(matches!(f.action, 9..=11 | 19 | 22..=26));
    let mut clips = 0;
    for _ in 0..2_000 {
        if matches!(f.action, 9..=11 | 19 | 22..=26) {
            let clip = crate::action::CLIPS[f.action as usize - 1];
            let mut elapsed = 0;
            while f.tile >= 223 {
                elapsed += f.next_ms;
                assert!(elapsed <= 167);
                f = step(&mut p, f.next_ms);
            }
            for tile in clip.start..clip.start + clip.count {
                assert_eq!(f.tile, tile);
                elapsed += f.next_ms;
                f = step(&mut p, f.next_ms);
            }
            assert_eq!(elapsed, (clip.count * 1_000).div_ceil(clip.fps));
            assert!(matches!(f.action, 15 | 16));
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
                step(&mut p, 3_000).action == 10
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
            assert_eq!(release(&mut p, 0., 0., 0., 0.).action, 6);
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
        (450., 624., 640., -640., 300, 6),
        (450., 624., 640., -640., 600, 7),
        (804., 400., 640., -640., 300, 13),
    ] {
        let scene = || {
            let mut p = pet(5);
            release(&mut p, x, y, vx, vy);
            let f = step(&mut p, age);
            assert_eq!(f.action, action);
            assert!(!p.gesture(Action::Pat));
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
