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
                        assert_eq!(r.first, 0, "{size} {d} {tick} {phase} {speed}: {r:?}");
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
