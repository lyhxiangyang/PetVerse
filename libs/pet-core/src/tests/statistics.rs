//! Reproducible behaviour evidence. Run with --nocapture for the measured
//! ranges. Sample at fixed wall times so faster animations get no extra votes.
use super::{
    behavior::underlying,
    motion::{AREA, event, pet, step},
};
use crate::{
    action::Event,
    flags::AIRBORNE,
    pet::Pet,
    physics::{Bounds, body},
    store::Preferences,
};
use std::collections::BTreeSet;

#[test]
fn five_minute_activity_distribution_across_adoptions() {
    const DT: u32 = 50;
    let star = pet(0);
    let pool: Vec<_> = star.pack.activities.iter().map(|it| it.event).collect();
    assert_eq!(
        pool,
        [
            Event::IdleLook,
            Event::IdlePlay,
            Event::IdleRest,
            Event::IdleHop,
            Event::IdleTidy,
            Event::IdleStretch,
            Event::IdleRoll,
            Event::IdleWave,
            Event::IdleSurprise,
        ]
    );
    let clips: Vec<_> = pool.iter().map(|&e| star.pack.key(e) + 1).collect();
    assert_eq!(clips, [9, 10, 11, 19, 22, 23, 24, 25, 26]);
    for size in [96, 104] {
        let mut first_moves = BTreeSet::new();
        let mut worst_run = 0;
        let mut worst_pounce = 0;
        let mut least_front = 100.;
        let mut most_turns = 0;
        let mut walks = 0;
        let mut runs = 0;
        let mut counts = vec![0u32; pool.len()];
        let mut latest_debut = vec![0u32; pool.len()];
        let mut play_intervals = 0;
        let mut total_interval = 0;
        for seed in 0..128 {
            let mut p = pet(seed);
            p.preferences(Preferences {
                size,
                ..p.profile.prefs
            });
            p.profile.habit = (seed % 21) as u32;
            p.profile.mood = (seed % 101) as u32;
            let profile = p.profile.clone();
            let mut prev = p.frame();
            let mut front = 0;
            let mut stationary = 0;
            let mut switches = 0;
            let mut previous = event(&p);
            let mut pose = previous;
            let mut turns = 0;
            let mut first_move = None;
            let mut first_run = None;
            let mut first_pounce = None;
            let mut distance = 0.;
            let mut trips = 0;
            let mut first = vec![None; pool.len()];
            let mut last_play = None;
            let mut num_plays = 0;
            for t in (DT..=300_000).step_by(DT as usize) {
                let f = step(&mut p, DT);
                let action = underlying(event(&p), previous);
                if previous == Event::Run && action != Event::Run {
                    assert!(
                        !matches!(prev.tile, 121 | 125 | 126),
                        "悬空收步 {seed} {t}ms"
                    );
                }
                let dx = (f.x - prev.x).abs() / body(f.size);
                assert!(f.x >= AREA.left && f.x <= AREA.end(f.size));
                assert_eq!(f.y, AREA.floor(f.size));
                assert!(dx <= 2.5 * f64::from(DT) / 1000. + 1e-9);
                turns += u32::from(f.facing_left != prev.facing_left);
                match action {
                    Event::Walk | Event::Run => {
                        if previous != action {
                            distance = 0.;
                            trips += 1;
                            if action == Event::Run {
                                runs += 1;
                            } else {
                                walks += 1;
                            }
                        } else if prev.facing_left == f.facing_left {
                            let speed = if action == Event::Run { 2.5 } else { 1. };
                            assert!((dx - speed * f64::from(DT) / 1000.).abs() < 1e-8);
                        }
                        distance += dx;
                        assert!(distance <= if action == Event::Run { 2.75 } else { 1.8 });
                        first_move.get_or_insert(t);
                        if action == Event::Run {
                            first_run.get_or_insert(t);
                        }
                    }
                    _ if matches!(action, Event::Front | Event::Rest) || pool.contains(&action) => {
                        stationary += 1;
                        assert!(f.next_ms > 0 && f.next_ms <= 250);
                        if action == Event::IdleHop {
                            first_pounce.get_or_insert(t);
                        }
                        if matches!(action, Event::Front | Event::Rest) {
                            front += 1;
                            switches += u32::from(pose != action);
                            pose = action;
                        } else if previous != action {
                            let i = pool.iter().position(|&a| a == action).unwrap();
                            first[i].get_or_insert(t);
                            counts[i] += 1;
                            num_plays += 1;
                            if let Some(last) = last_play.replace(t) {
                                total_interval += t - last;
                                play_intervals += 1;
                            } else {
                                assert_eq!(t, 3_000);
                            }
                        }
                    }
                    other => panic!("unexpected autonomous action {other:?}"),
                }
                previous = action;
                prev = f;
            }
            let pct = 100. * f64::from(front) / f64::from(stationary);
            assert!(
                pct >= 85. && switches >= 10,
                "{seed} {pct:.2}% {switches} switches"
            );
            assert!(
                trips >= 6 && turns <= trips,
                "{seed} {trips} trips {turns} turns"
            );
            assert!((12_000..=30_000).contains(&first_move.unwrap()));
            assert_eq!(p.profile, profile);
            let mean = (last_play.unwrap() - 3_000) / (num_plays - 1);
            assert!((14_000..=22_000).contains(&mean), "seed {seed}, {mean}ms");
            for (i, debut) in first.into_iter().enumerate() {
                if let Some(ms) = debut {
                    latest_debut[i] = latest_debut[i].max(ms);
                }
            }
            first_moves.insert(first_move.unwrap());
            worst_run = worst_run.max(first_run.unwrap_or_default());
            worst_pounce = worst_pounce.max(first_pounce.unwrap_or_default());
            least_front = f64::min(least_front, pct);
            most_turns = most_turns.max(turns);
        }
        assert!(first_moves.len() > 60);
        assert!(counts.iter().all(|&n| n > 0));
        assert!(runs > 0 && walks > 2 * runs);
        println!(
            "{size}pt, {pool:?}: starts {counts:?}, last first appearances (ms) {latest_debut:?}, mean interval {:.2}s",
            f64::from(total_interval) / f64::from(play_intervals) / 1_000.
        );
        println!(
            "{size}pt, 128 x 5min: front >= {least_front:.2}% of stationary time, \
                  first move {}..{}ms ({} times), among observed runs, first <= {worst_run}ms, \
                  first pounce <= {worst_pounce}ms, {walks} walks, {runs} runs, <= {most_turns} turns",
            first_moves.first().unwrap(),
            first_moves.last().unwrap(),
            first_moves.len()
        );
    }
}

// The old control uses base land (8). The full pack has a dedicated
// land.glide (58). Contact and velocity must agree with the same curve.
fn glide_landed(p: &Pet) -> bool {
    let frame = p.display();
    if frame.flags & AIRBORNE != 0 {
        return false;
    }
    assert_eq!(event(p), Event::LandGlide);
    let direct = p.pack.binding(Event::LandGlide).is_some();
    assert_eq!(frame.base.action, if direct { 58 } else { 8 });
    true
}

#[test]
fn diagonal_range_tracks_both_velocity_and_airtime() {
    for size in [96, 104] {
        let mut p = pet(1);
        p.preferences(Preferences {
            size,
            ..p.profile.prefs
        });
        let b = body(f64::from(size));
        for sign in [-1., 1.] {
            let mut distances = Vec::new();
            // 原始速度（B/s）、解析着地时刻（ms，向上取整）和实际横移（B）。
            for (vx, vy, ms, expected) in [
                (3., -3., 353, 0.832456108548081),
                (4., -3., 353, 1.097131477910402),
                (4., -5., 611, 1.766972487899546),
                (7., -8., 886, 3.113302363733613),
                (8., -8., 886, 3.387181584687491),
            ] {
                p.drag(450., AREA.floor(f64::from(size)));
                p.release_2d(vx * sign * b, vy * b);
                let mut elapsed = 0;
                let f = loop {
                    let sample = step(&mut p, 1);
                    elapsed += 1;
                    assert!(elapsed <= 1_500);
                    if glide_landed(&p) {
                        break sample;
                    }
                };
                let distance = sign * (f.x - 450.) / b;
                assert_eq!(elapsed, ms);
                assert!((distance - expected).abs() < 1e-9);
                distances.push(distance);
            }
            assert!(distances.windows(2).all(|w| w[0] < w[1]));
            println!("{size}pt, sign={sign}: diagonal ranges {distances:.2?} bodies");
        }
    }
}

#[test]
fn diagonal_speed_ladder_strictly_increases_rise_range_and_airtime() {
    for size in [96, 104] {
        for sign in [-1., 1.] {
            for (bottom, y) in [
                (720., AREA.floor(f64::from(size))),
                (720., 250.),
                (1_440., 250.),
                (2_160., 250.),
            ] {
                let mut p = pet(5);
                // 放宽两边，只量无阻的滞空时间和滑程。
                p.bounds(Bounds {
                    left: -4_096.,
                    right: 4_096.,
                    bottom,
                    ..AREA
                });
                p.preferences(Preferences {
                    size,
                    ..p.profile.prefs
                });
                let mut previous = (0., 0., 0);
                for speed in [320., 480., 640., 800., 1_100., 1_600., 2_400., 3_500.] {
                    p.drag(450., y);
                    p.release_2d(sign * speed, -speed);
                    let mut min_y = y;
                    let mut glide = None;
                    let mut path = vec![0.];
                    let mut last_speed = 800.;
                    let mut t = 0;
                    loop {
                        let f = step(&mut p, 1);
                        t += 1;
                        assert!(t <= 13_000);
                        let range = sign * (f.x - 450.);
                        let current = (range - path.last().unwrap()) * 1_000.;
                        assert!(current > 0. && current <= last_speed + 1e-8);
                        let landed = glide_landed(&p);
                        if t > 1 && !landed {
                            assert!(last_speed - current < 1., "{speed} pt/s at {t} ms");
                            assert!(current >= 0.2 * path[1] * 1_000.);
                        }
                        last_speed = current;
                        path.push(range);
                        if landed {
                            break;
                        }
                        min_y = min_y.min(f.y);
                        if f.action == 7 {
                            glide.get_or_insert(t);
                        }
                    }
                    let rise = y - min_y;
                    let dx = path[t];
                    let last_quarter = (dx - path[t * 3 / 4]) / dx;
                    let last_400 = dx - path[t.saturating_sub(400)];
                    assert!(last_quarter >= 0.12);
                    if y == 250. && speed == 640. {
                        assert!(last_400 > 20.);
                    }
                    assert!(rise > previous.0 && dx > previous.1 && t > previous.2);
                    if bottom >= 1_440. {
                        assert!(dx > 5. * body(f64::from(size)));
                    }
                    previous = (rise, dx, t);
                    if size == 96 && sign > 0. {
                        println!(
                            "底边 {bottom} y={y} 甩速 {speed} 展翼 {} ms 上升 {rise:.2} 横移 {dx:.2} 落地 {t} ms，\
                             末 25% 横移占比 {:.2}%，末 400 ms 横移 {last_400:.2}",
                            glide.unwrap(),
                            last_quarter * 100.
                        );
                    }
                }
            }
        }
    }
}

#[test]
fn stationary_wakeup_budget_and_long_steps_match_frame_at_a_time() {
    let mut most = 0;
    for seed in 0..64 {
        let mut batched = pet(seed);
        let mut regular = pet(seed);
        for p in [&mut batched, &mut regular] {
            p.drag(300., 624.);
            p.release_2d(0., 0.);
            p.advance(350);
        }
        let mut remaining = 300_000;
        let mut wakes = 0;
        while remaining > 0 {
            let dt = regular.frame().next_ms.min(remaining);
            assert!(dt > 0);
            wakes += 1;
            regular.advance(dt);
            remaining -= dt;
        }
        most = most.max(wakes);
        assert_eq!(step(&mut batched, 300_000), regular.frame());
        assert_eq!(event(&batched), event(&regular));
        assert_eq!(batched.record(), regular.record());
        // Exercise several trips, turns and pounces in a single call too.
        for _ in 0..6_000 {
            regular.advance(100);
        }
        assert_eq!(step(&mut batched, 600_000), regular.frame());
        assert_eq!(event(&batched), event(&regular));
        assert_eq!(batched.record(), regular.record());
        assert_eq!(batched.snapshot(false), regular.snapshot(false));
        regular.chat(true);
        assert_eq!(step(&mut regular, 4_000).next_ms, 0);
    }
    assert!(most < 5 * 300, "{most}");
    println!("at most {most} scheduled wakeups over five stationary minutes");
}
