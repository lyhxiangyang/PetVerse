//! Host-style replay. The cursor moves in desktop coordinates, independently
//! of the pet and of the rate at which the client can present frames.
use super::motion::{AREA, pet, step};
use crate::{
    PvFrame,
    pet::Pet,
    physics::body,
    store::Preferences,
    windows::{PvWindow, foot},
};

fn placed(size: u32, windows: &[PvWindow]) -> Pet {
    let mut p = pet(472);
    p.preferences(Preferences {
        size,
        ..p.profile.prefs
    });
    p.windows(windows);
    let size = f64::from(size);
    p.drag(
        400.,
        windows
            .first()
            .map_or(AREA.floor(size), |w| w.top - foot(size) + 2.),
    );
    p.release(0.);
    assert_eq!(step(&mut p, 350).action, 15);
    assert_eq!(p.support(), windows.first().map_or(0, |w| w.id));
    p
}

fn feed(p: &mut Pet, a: PvFrame, dt: u32, dx: f64, dy: f64) -> PvFrame {
    let f = step(p, dt);
    let x = a.x + 0.5 * a.size + dx * body(a.size);
    let y = a.y + 0.5 * a.size + dy * body(a.size);
    let rx = x - f.x - 0.5 * f.size;
    let ry = y - f.y - 0.5 * f.size;
    if rx.abs().max(ry.abs()) < f.size * 0.5 {
        p.pointer(0., 0., 0);
    } else if rx.hypot(ry) > 4. * body(f.size) {
        p.pointer(0., 0., 2);
    } else {
        p.pointer(x, y, 1);
    }
    step(p, 0)
}

fn wave(p: &mut Pet, dx: f64, below: bool, interval: u32) -> PvFrame {
    let a = p.frame();
    let mut f = a;
    for i in 0..3 {
        assert!(matches!(f.action, 15 | 16));
        f = feed(
            p,
            a,
            if i == 0 { 0 } else { interval },
            dx,
            if below {
                0.45 + f64::from(i) * 0.3
            } else {
                -0.15 - f64::from(i) * 0.3
            },
        );
    }
    f
}

#[test]
fn cold_start_stalk_is_interruptible_and_not_a_reward() {
    for size in [96, 104] {
        for d in [-1., 1.] {
            let mut p = placed(size, &[]);
            let a = p.frame();
            let before = p.profile.clone();
            assert_eq!(p.pointer_delay(), 180);
            feed(&mut p, a, 180, d * 3.2, -0.15);
            assert_eq!(p.pointer_delay(), 60);
            let wait = feed(&mut p, a, 60, d * 3.2, -0.45);
            assert_eq!(
                (wait.action, wait.tile, wait.facing_left),
                (15, 231, u32::from(d < 0.))
            );
            let mut f = wait;
            for tile in [231, 232, 233, 234, 233, 232, 231, 230, 229, 228] {
                assert_eq!((f.x, f.y, f.tile), (a.x, a.y, tile));
                while f.tile == tile {
                    f = step(&mut p, f.next_ms);
                }
            }
            assert_eq!(p.pointer_delay(), 180);
            assert_eq!(p.profile, before);
            feed(&mut p, a, 0, d * 3.2, -0.15);
            feed(&mut p, a, 60, d * 3.2, -0.45);
            p.hover(true);
            assert_eq!((p.frame().action, p.pointer_delay()), (17, 0));
            assert_eq!(step(&mut p, 1_200).action, 21);
            assert!(p.reward_due());
        }
    }
}

#[test]
fn distance_ladder_leaves_the_click_margin_and_displays_all_sixteen_phases() {
    for size in [96, 104] {
        for d in [-1., 1.] {
            for dt in [40, 60, 80, 120, 180, 220] {
                let mut previous = 0.;
                for distance in [2., 2.5, 3., 3.2, 3.5] {
                    let mut p = placed(size, &[]);
                    let a = p.frame();
                    let b = body(a.size);
                    let mut f = wave(&mut p, d * distance, false, dt);
                    let mut seen = [false; 16];
                    let mut top: f64 = 0.;
                    let mut elapsed = 0;
                    let mut last = a;
                    while f.action == 20 {
                        let advance = d * (f.x - last.x);
                        assert!(advance >= -1e-8 && advance <= 0.13 * b);
                        assert!(f.y >= AREA.top && f.y <= a.y);
                        assert!(distance * b - d * (f.x - a.x) >= 0.66 * b - 1e-8);
                        seen[(f.tile - 135) as usize] = true;
                        top = top.max(a.y - f.y);
                        last = f;
                        elapsed += f.next_ms;
                        f = step(&mut p, f.next_ms);
                    }
                    assert_eq!((elapsed, f.y, f.action), (667, a.y, 15));
                    assert_eq!(seen, [true; 16]);
                    let reach = d * (f.x - a.x);
                    assert!(reach > previous && top > b);
                    assert!((reach / b - (distance - 0.78)).abs() < 1e-8);
                    previous = reach;
                }
            }
        }
    }
}

#[derive(Debug, Default)]
struct Result {
    first: u32,
    swats: u32,
    runs: u32,
    leaps: u32,
    turns: u32,
    stalks: u32,
}

fn replay(
    size: u32,
    d: f64,
    tick: u32,
    phase: u32,
    duration: u32,
    path: impl Fn(f64, f64) -> (f64, f64),
) -> Result {
    let mut p = placed(size, &[]);
    let a = p.frame();
    let profile = p.profile.clone();
    let mut last = 0;
    let mut now = 0;
    let mut n = 0;
    let mut left = None;
    let mut r = Result::default();
    let mut stalking = false;
    while now < duration + 1_800 {
        let dt = if tick == 0 {
            [4, 7, 19, 54, 12, 28, 10, 16, 9][n % 9]
        } else {
            tick
        };
        n += 1;
        now += dt;
        let before = step(&mut p, dt);
        let delay = p.pointer_delay();
        if delay == 0 || now - last < delay {
            continue;
        }
        last = now;
        let t = f64::from(now.min(duration)) / 1_000.;
        let angle = std::f64::consts::TAU * (1.22 * t + f64::from(phase) / 11.);
        let (dx, dy) = path(t, angle);
        let f = feed(&mut p, a, 0, d * dx, dy);
        let low = (231..=234).contains(&f.tile);
        r.stalks += u32::from(low && !stalking);
        stalking = low;
        if matches!(f.action, 2 | 18 | 20)
            && (before.action != f.action || before.facing_left != f.facing_left)
        {
            if r.first == 0 {
                r.first = now;
            }
            assert!(now <= duration + 220, "late {now} {r:?}");
            r.swats += u32::from(f.action == 2);
            r.runs += u32::from(f.action == 18);
            r.leaps += u32::from(f.action == 20);
            r.turns += u32::from(left.is_some_and(|x| x != f.facing_left));
            left = Some(f.facing_left);
        }
    }
    assert_eq!(p.profile, profile);
    assert!(p.reward_due());
    r
}

#[test]
fn stationary_tremor_far_and_straight_passes_never_start_play() {
    let mut count = 0;
    for size in [96, 104] {
        for d in [-1., 1.] {
            for tick in [0, 8, 16, 33, 80, 120, 180] {
                for phase in 0..6 {
                    for speed in [0., -1., -2., 5., 6., 7.1, 9., 14.] {
                        let r = replay(size, d, tick, phase, 2_500, |t, a| {
                            if speed == 0. {
                                (2.8, -0.36)
                            } else if speed == -1. {
                                (1.4 + 0.009 * a.cos(), -0.45 + 0.009 * a.sin())
                            } else if speed == -2. {
                                (4.6 + 0.43 * a.sin(), -0.69)
                            } else {
                                (
                                    (5.2 - speed * (t - f64::from(phase) * 0.028)).clamp(-5., 5.),
                                    -0.82,
                                )
                            }
                        });
                        assert_eq!(
                            (r.first, r.stalks),
                            (0, 0),
                            "{size} {d} {tick} {phase} {speed}: {r:?}"
                        );
                        count += 1;
                    }
                }
            }
        }
    }
    println!("{count} negative replays, no play");
}

#[test]
fn cold_draw_figure_eight_and_same_side_wave_stay_responsive() {
    let mut max_draw = 0;
    let mut misses = [0; 3];
    let mut average = [0; 3];
    let mut laps = 0;
    for size in [96, 104] {
        for d in [-1., 1.] {
            for tick in [0, 8, 16, 33] {
                for phase in [0, 1, 3, 5, 7, 8] {
                    let draw = replay(size, d, tick, phase, 2_000, |t, _| {
                        let u = (t - 0.35 - f64::from(phase) * 0.023) / 0.64;
                        (1.25 + 2.6 * u.clamp(0., 1.), -0.53)
                    });
                    let eight = replay(size, d, tick, phase, 8_000, |_, a| {
                        (1.55 + 0.58 * a.cos(), -0.97 + 0.64 * (2. * a).sin())
                    });
                    let wave = replay(size, d, tick, phase, 8_000, |_, a| {
                        (1.55, -0.61 + 0.28 * a.sin())
                    });
                    max_draw = max_draw.max(draw.first.saturating_sub(350 + phase * 23));
                    for (i, r) in [draw, eight, wave].iter().enumerate() {
                        misses[i] += u32::from(r.leaps == 0);
                        average[i] += r.leaps;
                    }
                    laps += 1;
                }
            }
        }
    }
    println!(
        "{laps} runs per gesture, no leaps {misses:?}, leaps {average:?}, slowest cold draw {max_draw} ms"
    );
    assert_eq!(misses, [0; 3]);
    assert!(average[2] >= laps * 3);
    assert!(max_draw <= 440);
}

#[test]
fn continuous_low_and_high_horizontal_play_can_run_pounce_and_reverse() {
    for size in [96, 104] {
        for d in [-1., 1.] {
            for tick in [0, 8, 16, 33, 66, 100] {
                let r = replay(size, d, tick, 0, 18_000, |t, _| {
                    let a = std::f64::consts::TAU * t / 4.8;
                    (
                        2.8 * a.sin(),
                        if t < 9. {
                            0.02
                        } else {
                            -0.8 + 0.32 * (a * 4.).sin()
                        },
                    )
                });
                println!("{size} {d} {tick} {r:?}");
                assert!(r.runs >= 2 && r.leaps >= 2 && r.turns >= 3, "{r:?}");
            }
        }
    }
}

const LOWER: PvWindow = PvWindow {
    id: 82,
    left: 36.,
    top: 540.,
    right: 964.,
    bottom: 680.,
};

fn edge(size: u32, d: f64, inset: f64) -> PvWindow {
    let s = f64::from(size);
    let x = 400. + s * 0.5 + inset * d * body(s);
    PvWindow {
        id: 81,
        left: if d < 0. { x } else { 120. },
        right: if d > 0. { x } else { 840. },
        top: 300.,
        bottom: 480.,
    }
}

#[test]
fn a_miss_reaches_out_instead_of_fold_then_reopen_and_never_sits_in_air() {
    let mut cases = 0;
    for size in [96, 104] {
        for d in [-1., 1.] {
            for below in [false, true] {
                for distance in [1.45, 1.9, 2.75, 3.2] {
                    for inset in [0.5, 0.6] {
                        for lower in [false, true] {
                            let w = edge(size, d, inset);
                            let mut p = placed(size, &[w]);
                            let a = p.frame();
                            let mut f = wave(&mut p, d * distance, below, 60);
                            assert_eq!((f.action, f.tile, p.support()), (20, 135, 81));
                            if lower {
                                p.windows(&[LOWER, w]);
                            }
                            let mut last = a;
                            let mut t = 0;
                            let mut frames = vec![];
                            let mut calls = 0;
                            while f.action != 8 {
                                assert!(matches!(f.action, 20 | 6 | 7));
                                assert_eq!(p.support(), if t < 125 { 81 } else { 0 });
                                assert!(f.y + f.size <= AREA.bottom);
                                assert!(d * (f.x - last.x) >= -1e-8);
                                assert!(
                                    distance * body(a.size) - d * (f.x - a.x)
                                        >= 0.66 * body(a.size) - 1e-8
                                );
                                if t >= 125 {
                                    assert!((1..=16).contains(&f.next_ms));
                                }
                                if (334..=709).contains(&t) && last.tile != f.tile {
                                    frames.push((t, f.tile));
                                }
                                if t < 709 {
                                    calls += 1;
                                }
                                if t >= 391 {
                                    assert!(f.y >= last.y);
                                }
                                if (150..=540).contains(&t) {
                                    assert!(f.y < a.y);
                                }
                                t += f.next_ms;
                                last = f;
                                f = step(&mut p, f.next_ms);
                                assert!(t < 4_000);
                            }
                            assert_eq!(
                                frames,
                                [
                                    (334, 143),
                                    (404, 144),
                                    (473, 145),
                                    (542, 235),
                                    (584, 236),
                                    (626, 237),
                                    (667, 238),
                                    (709, 34)
                                ]
                            );
                            assert!(calls <= 50);
                            assert_eq!(p.support(), if lower { 82 } else { 0 });
                            assert_eq!(
                                f.y,
                                if lower {
                                    540. - foot(a.size)
                                } else {
                                    AREA.floor(a.size)
                                }
                            );
                            assert_eq!(step(&mut p, 350).action, 15);
                            cases += 1;
                        }
                    }
                }
            }
        }
    }
    println!("{cases} edge cases reached the floor or lower window");
}

#[test]
fn an_actual_same_height_or_higher_ledge_catches_before_the_floor() {
    for size in [96, 104] {
        for d in [-1., 1.] {
            for top in [230., 300.] {
                let w = edge(size, d, 0.5);
                let mut p = placed(size, &[w]);
                let a = p.frame();
                wave(&mut p, d * 3.2, false, 60);
                let apex = step(&mut p, 375);
                let neighbor = PvWindow {
                    id: 83,
                    top,
                    ..LOWER
                };
                p.windows(&[neighbor, w, LOWER]);
                assert_eq!((p.frame().x, p.frame().y), (apex.x, apex.y));
                let mut f = apex;
                let mut t = 375;
                while f.action == 20 {
                    t += f.next_ms;
                    f = step(&mut p, f.next_ms);
                    assert!(f.tile < 235);
                }
                assert_eq!((f.action, p.support(), f.y), (8, 83, top - foot(a.size)));
                if top == 300. {
                    assert_eq!(t, 625);
                } else {
                    assert!((375..625).contains(&t));
                }
            }
        }
    }
}

#[test]
fn an_outward_draw_detaches_and_uses_only_future_downward_crossings() {
    for size in [96, 104] {
        for d in [-1., 1.] {
            let w = edge(size, d, 0.6);
            let mut expected = None;
            for tick in [1, 8, 16, 33, 60, 144, 1_000, 4_000] {
                let mut p = placed(size, &[w]);
                let a = p.frame();
                for dx in [1.45, 2.10, 2.75] {
                    feed(&mut p, a, 60, d * dx, 0.02);
                }
                assert_eq!(p.frame().action, 20);
                let mut t = 0;
                let mut frames = vec![];
                for end in [125, 240, 375, 541, 542, 625, 709, 950, 1280, 2300, 2950] {
                    while t < end {
                        let dt = tick.min(end - t);
                        step(&mut p, dt);
                        t += dt;
                    }
                    let f = p.frame();
                    frames.push((f, p.support()));
                    match t {
                        125 => p.windows(&[]),
                        240 => p.windows(&[PvWindow {
                            left: w.left + 15.,
                            right: w.right - 15.,
                            top: 370.,
                            ..w
                        }]),
                        375 => p.windows(&[w, LOWER]),
                        709 => p.windows(&[PvWindow { top: 304., ..LOWER }]),
                        950 => p.windows(&[PvWindow { top: 340., ..w }, LOWER]),
                        _ => (),
                    }
                    assert_eq!(step(&mut p, 0), f);
                    if t <= 1_280 {
                        assert_eq!(p.support(), 0);
                    }
                }
                assert_eq!(p.support(), 82);
                assert_eq!(p.frame().y, 540. - foot(a.size));
                assert_eq!(expected.get_or_insert_with(|| frames.clone()), &frames);
            }
        }
    }
}

#[test]
fn new_targets_shorten_only_future_motion_without_retriggering_on_a_fixed_cursor() {
    for size in [96, 104] {
        for d in [-1., 1.] {
            for from_window in [false, true] {
                let windows = [edge(size, d, 0.5)];
                let mut p = placed(size, if from_window { &windows } else { &[] });
                let a = p.frame();
                let b = body(a.size);
                wave(&mut p, d * 3.2, false, 60);
                let mid = step(&mut p, 260);
                assert_eq!((mid.action, p.pointer_delay()), (20, 60));
                let after = feed(&mut p, a, 0, d * 1.92, -0.2);
                assert_eq!((mid.x, mid.y), (after.x, after.y));
                let mut last = after;
                for _ in 0..48 {
                    let f = feed(&mut p, a, 60, d * 1.92, -0.2);
                    assert!(d * (f.x - last.x) >= -1e-8);
                    assert!(1.92 * b - d * (f.x - a.x) >= 0.66 * b - 1e-8);
                    assert!(!matches!(f.action, 2 | 18));
                    if last.action != 20 {
                        assert_ne!(f.action, 20);
                    }
                    last = f;
                }
                assert!((d * (last.x - a.x) - 1.26 * b).abs() < 1e-8);
                assert_eq!(last.y, AREA.floor(a.size));
            }
        }
    }
}

#[test]
fn clearing_or_reversing_during_a_run_and_leading_through_the_crouch() {
    for d in [-1., 1.] {
        for reverse in [false, true] {
            let mut p = placed(96, &[]);
            let a = p.frame();
            for x in [1.9, 2.1, 1.9] {
                feed(&mut p, a, 60, d * x, 0.1);
            }
            assert_eq!(p.frame().action, 18);
            if reverse {
                for x in [1.5, 1.7, 1.5] {
                    feed(&mut p, a, 60, -d * x, 0.1);
                }
                assert_eq!(p.frame().facing_left, u32::from(d > 0.));
                assert_eq!(p.frame().action, 18);
                let turn = p.frame().x;
                assert!((step(&mut p, 300).x - turn) * d < -48.);
            } else {
                let mid = step(&mut p, 140);
                p.pointer(0., 0., 0);
                assert_eq!((p.frame().action, p.pointer_delay()), (15, 180));
                assert_eq!(step(&mut p, 500).x, mid.x);
            }
        }
        let mut p = placed(96, &[]);
        let a = p.frame();
        for x in [1.45, 1.68, 1.91, 2.14, 2.37] {
            feed(&mut p, a, 60, d * x, -0.53);
        }
        assert_eq!((p.frame().action, p.frame().tile), (20, 137));
        assert!((step(&mut p, 547).x - a.x) * d > 126.);
    }
}

#[test]
fn air_interruptions_never_attach_in_space_or_recover_the_old_destination() {
    for size in [96, 104] {
        for d in [-1., 1.] {
            for at in [125, 220, 375, 542, 626, 709, 1_100] {
                for mode in 0..6 {
                    let w = edge(size, d, 0.5);
                    let mut p = placed(size, &[w]);
                    wave(&mut p, d * 3.2, false, 60);
                    let before = step(&mut p, at);
                    assert_eq!(p.support(), 0);
                    match mode {
                        0 => p.chat(true),
                        1 => p.preferences(Preferences {
                            paused: true,
                            ..p.profile.prefs
                        }),
                        2 => p.preferences(Preferences {
                            reduced: true,
                            ..p.profile.prefs
                        }),
                        3 => p.preferences(Preferences {
                            size: 200 - size,
                            ..p.profile.prefs
                        }),
                        4 => p.bounds(crate::physics::Bounds {
                            left: -80.,
                            bottom: 680.,
                            ..AREA
                        }),
                        _ => p.drag(220., 180.),
                    }
                    let f = step(&mut p, 0);
                    assert_eq!(p.pointer_delay(), 0);
                    if mode == 5 {
                        assert_eq!((f.action, f.x, f.y), (5, 220., 180.));
                        continue;
                    }
                    assert!((f.x + f.size / 2. - before.x - before.size / 2.).abs() < 1e-8);
                    if mode != 3 {
                        assert_eq!(f.y, before.y);
                    }
                    if mode == 2 {
                        assert!(f.tile < 223);
                    }
                    assert!(matches!(f.action, 6..=8));
                    let landed = step(&mut p, 4_000);
                    assert_eq!(landed.x, f.x);
                    if p.support() == 81 {
                        assert_eq!(landed.y, 300. - foot(f.size));
                    } else {
                        assert_eq!(
                            landed.y,
                            if mode == 4 {
                                680. - f.size
                            } else {
                                AREA.floor(f.size)
                            }
                        );
                    }
                }
            }
        }
    }
}

#[test]
fn a_front_window_is_not_a_free_end_and_shrinking_away_cannot_pull_an_airborne_pet_back() {
    for d in [-1., 1.] {
        let w = PvWindow {
            left: 50.,
            right: 950.,
            ..edge(96, d, 0.5)
        };
        let mut p = placed(96, &[w]);
        let blocker = PvWindow {
            id: 94,
            left: if d < 0. { 40. } else { 498. },
            right: if d < 0. { 398. } else { 960. },
            top: 200.,
            bottom: 500.,
        };
        p.windows(&[blocker, w]);
        let a = p.frame();
        wave(&mut p, d * 3.2, false, 60);
        for _ in 0..80 {
            let f = step(&mut p, 10);
            assert_eq!(p.support(), 81);
            assert!(d * (f.x - a.x) <= 10. + 1e-9);
            assert!(f.tile < 235);
        }
        let mut p = placed(96, &[w]);
        wave(&mut p, d * 3.2, false, 60);
        let f = step(&mut p, 375);
        let shrink = PvWindow {
            left: if d < 0. { f.x + 18. } else { 50. },
            right: if d < 0. { 950. } else { f.x + 78. },
            ..w
        };
        p.windows(&[shrink]);
        assert_eq!(
            (p.frame().x, p.frame().y, p.frame().action, p.support()),
            (f.x, f.y, 6, 0)
        );
        assert_eq!(step(&mut p, 4_000).y, 624.);
    }
}

#[test]
fn play_and_free_fall_neither_restart_nor_shorten_the_placement_timer() {
    for size in [96, 104] {
        for wait in [150_000, 299_000] {
            for scenario in 0..7 {
                let w = [edge(size, 1., 0.5)];
                let mut p = placed(size, if scenario >= 2 { &w } else { &[] });
                p.advance(wait);
                p.gesture(crate::action::Action::Front);
                let profile = p.profile.clone();
                let a = p.frame();
                if scenario == 0 {
                    for (dt, x) in [(0, 1.9), (60, 2.1), (60, 1.9)] {
                        feed(&mut p, a, dt, x, 0.1);
                    }
                    assert_eq!(p.frame().action, 18);
                } else {
                    assert_eq!(wave(&mut p, 3.2, false, 60).action, 20);
                }
                p.advance(250);
                match scenario {
                    3 => {
                        p.chat(true);
                        p.chat(false);
                    }
                    4 | 5 => {
                        let before = p.profile.prefs;
                        p.preferences(Preferences {
                            paused: scenario == 4,
                            reduced: scenario == 5,
                            ..before
                        });
                        p.preferences(before);
                    }
                    6 => {
                        p.windows(&[]);
                        p.bounds(crate::physics::Bounds { left: -15., ..AREA });
                    }
                    _ => (),
                }
                p.advance(3_750);
                assert_eq!(p.profile, profile);
                let mut t = wait + 120 + 4_000;
                while t <= 328_000 && !matches!(p.frame().action, 3 | 18) {
                    p.advance(100);
                    t += 100;
                }
                assert!(
                    (312_000..=328_000).contains(&t),
                    "{size} {scenario} {wait} {t}"
                );
            }
        }
    }
}

#[test]
fn a_new_landing_without_a_manual_placement_has_a_short_rest_then_walks() {
    for size in [96, 104] {
        for run in [false, true] {
            let mut p = pet(471);
            p.preferences(Preferences {
                size,
                ..p.profile.prefs
            });
            p.recover();
            p.advance(9_000);
            p.gesture(crate::action::Action::Front);
            let a = p.frame();
            if run {
                for x in [1.9, 2.1, 1.9] {
                    feed(&mut p, a, 60, -x, 0.1);
                }
                assert_eq!(p.frame().action, 18);
                p.advance(334);
            } else {
                assert_eq!(wave(&mut p, -3.2, false, 60).action, 20);
                p.advance(667);
            }
            let f = p.frame();
            assert!(a.x - f.x >= 48.);
            let mut t = 0;
            while t <= 28_000 && !matches!(p.frame().action, 3 | 18) {
                assert_eq!(p.frame().x, f.x);
                p.advance(50);
                t += 50;
            }
            assert!((12_000..=28_000).contains(&t), "{size} {run} {t}");
        }
    }
}

#[test]
fn near_sides_blend_into_the_long_leap_on_both_first_and_repeat_attempts() {
    for size in [96, 104] {
        for d in [-1., 1.] {
            let b = body(f64::from(size));
            let mut prior = [(0., 0.); 2];
            for i in 0..=100 {
                let distance = 1.45 + 0.005 * f64::from(i);
                let mut p = placed(size, &[]);
                for last in &mut prior {
                    let a = p.frame();
                    assert_eq!(wave(&mut p, d * distance, false, 60).action, 20);
                    let height = (a.y - step(&mut p, 375).y) / b;
                    let end = step(&mut p, 292);
                    let reach = d * (end.x - a.x) / b;
                    let gap = 0.96 - 0.18 * ((distance - 1.) / 0.5).clamp(0., 1.);
                    assert!((reach - (distance - gap)).abs() < 1e-8);
                    if i > 0 {
                        assert!(reach > last.0 && reach - last.0 <= 0.007);
                        assert!((height - last.1).abs() < 0.012);
                    }
                    *last = (reach, height);
                    p.advance(180);
                }
            }
        }
    }
}

#[test]
fn close_low_waves_keep_the_two_swats_and_small_third_hop() {
    for size in [96, 104] {
        for d in [-1., 1.] {
            let mut p = placed(size, &[]);
            for (action, wait) in [(2, 300), (2, 180), (20, 480), (2, 180), (2, 180)] {
                let a = p.frame();
                let mut t = 0;
                while p.frame().action == 15 && t < 1_000 {
                    let dt = p.pointer_delay();
                    t += dt;
                    let low = if t == dt {
                        14.
                    } else if t / 60 % 2 == 0 {
                        22.
                    } else {
                        10.
                    };
                    feed(&mut p, a, dt, d * 110. / 80., low / 80.);
                }
                assert_eq!((p.frame().action, t), (action, wait));
                let f = step(&mut p, if action == 2 { 400 } else { 667 });
                let expected = if action == 2 { 0. } else { 0.18 * body(a.size) };
                assert!((d * (f.x - a.x) - expected).abs() < 1e-8);
            }
        }
    }
}

#[test]
fn a_fast_pass_from_inside_the_window_is_not_an_outward_lure() {
    let mut count = 0;
    for size in [96, 104] {
        for d in [-1., 1.] {
            let w = edge(size, d, 0.5);
            for speed in [5., 6., 7.1, 9., 11., 14.] {
                for tick in [8, 16, 33, 66, 100] {
                    for shift in [0, 1, 3, 5, 7, 8] {
                        for dy in [-0.82, 0., 0.75] {
                            let mut p = placed(size, &[w]);
                            let a = p.frame();
                            let mut last = 0;
                            for t in (tick..2_200u32).step_by(tick as usize) {
                                p.advance(tick);
                                if t - last < p.pointer_delay() {
                                    continue;
                                }
                                last = t;
                                let seconds = f64::from(t) / 1_000. - f64::from(shift) * 0.028;
                                let dx = d * (seconds * speed - 5.2).clamp(-5., 5.);
                                let f = feed(&mut p, a, 0, dx, dy);
                                assert_eq!(
                                    (f.action, f.x, p.support()),
                                    (15, a.x, 81),
                                    "{size} {d} {speed} {tick} {shift} {dy}"
                                );
                                assert!(f.tile < 231);
                            }
                            count += 1;
                        }
                    }
                }
            }
        }
    }
    println!("{count} fast passes over a window corner, no play");
}
