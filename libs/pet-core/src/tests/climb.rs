//! Synthetic wall catches and side placements. All clocks start at grip.
use super::motion::{AREA, event, pet, step};
use crate::{
    action::Event,
    flags::{AIRBORNE, EDGE, HELD},
    pet::Pet,
    physics::{Bounds, Climb, body},
    store::Preferences,
};

#[test]
fn short_walls_keep_the_half_body_threshold_and_tail_priority() {
    for (height, duration) in [
        (39.99, 0),
        (40., 420),
        (40.01, 820),
        (120., 1080),
        (160., 1380),
    ] {
        let mut p = pet(3);
        let y = 624. - height;
        p.drag(0., y);
        p.release_2d(0., 0.);
        assert_eq!(step(&mut p, 1999).action, 12);
        assert_eq!(event(&p), Event::Peek);
        let start = step(&mut p, 1);
        assert_eq!(start.y, y);
        if duration == 0 {
            assert_eq!(start.action, 6);
            assert_eq!(event(&p), Event::Fall);
            assert_ne!(p.display().flags & AIRBORNE, 0);
            assert!(step(&mut p, 50).y > y);
            continue;
        }
        assert_eq!((start.action, start.tile, start.next_ms), (13, 79, 200));
        let last = step(&mut p, duration - 1);
        assert!(last.action == 13 && last.y < 624. && last.next_ms == 1);
        let land = step(&mut p, 1);
        assert_eq!((land.action, land.y), (57, 624.));
        assert_eq!(event(&p), Event::LandClimb);
        assert_eq!(step(&mut p, 349).action, 57);
        assert_eq!(step(&mut p, 1).action, 15);
    }
}

#[test]
fn steps_fit_the_wall_and_slow_down_toward_each_grip() {
    for n in 1..=64 {
        let start = -347.25;
        let floor = start + 40. * n as f64;
        let c = Climb::new(start, floor, body(96.));
        if n >= 6 {
            assert!(c.duration_ms <= 334 * n);
        }
        if n >= 8 {
            let pair = (c.position(910) - c.position(420)) / 490.;
            let last = (floor - c.position(c.duration_ms - 400)) / 400.;
            assert!(pair >= 1.35 * last && last > 0.);
            let grip = c.position(1170);
            assert_eq!(grip, start + 160.);
            assert_eq!(c.position(1345), grip);
            assert!(c.position(1346) > grip);
        }
        let mut t = 0;
        for i in 0..n {
            let phase = c.phase(t);
            let y = c.position(t);
            assert_eq!(phase.step, i);
            assert!(phase.hold_left > 0);
            assert_eq!(y, start + 40. * i as f64);
            t += phase.hold_left;
            assert_eq!(c.position(t), y);
            let mid = c.position(t + phase.slide_ms / 2);
            let end = c.position(t + phase.slide_ms);
            assert!(end - y <= 40. && mid - y > end - mid);
            assert!(
                c.position(t + 1) - y < 0.01 && end - c.position(t + phase.slide_ms - 1) < 0.01
            );
            t += phase.slide_ms;
        }
        assert_eq!(t, c.duration_ms);
        assert!(c.position(t - 1) < floor);
        assert_eq!(c.position(t), floor);
    }
    assert_eq!(Climb::new(0., 800., 80.).duration_ms, 5980);
    let tall = Climb::new(-2_000_000_000., 2_000_000_000., 80.);
    assert!(tall.duration_ms > u64::from(u32::MAX));
    assert_eq!(tall.phase(tall.duration_ms - 1).step, 99_999_999);
    assert!(tall.position(tall.duration_ms - 1) < 2_000_000_000.);
    assert_eq!(tall.position(u64::MAX), 2_000_000_000.);
}

fn catch(size: u32, right: bool, toss: bool, area: Bounds) -> Pet {
    let mut p = pet(33);
    p.bounds(area);
    p.preferences(Preferences {
        size,
        ..p.profile.prefs
    });
    let edge = if right {
        area.end(f64::from(size))
    } else {
        area.left
    };
    let sign = if right { 1. } else { -1. };
    if toss {
        p.drag(edge - sign * 100., 400.);
        p.release_2d(sign * 640., -640.);
        p.advance(if size == 96 { 253 } else { 242 });
    } else {
        p.drag(edge - sign * 5., 224.);
        p.release_2d(0., 0.);
        p.advance(2000);
    }
    let f = p.frame();
    if toss {
        assert_eq!(event(&p), Event::AirWallUp);
        assert_eq!((f.action, f.x, f.tile, f.next_ms), (53, edge, 186, 80));
    } else {
        assert_eq!(event(&p), Event::Climb);
        assert_eq!((f.action, f.x, f.tile, f.next_ms), (13, edge, 79, 200));
    }
    assert_ne!(p.display().flags & EDGE, 0);
    p
}

#[test]
fn catches_and_peeks_are_mirrored_and_independent_of_wake_frequency() {
    for size in [96, 104] {
        for toss in [false, true] {
            let area = Bounds {
                bottom: 2160.,
                ..AREA
            };
            let mut left = catch(size, false, toss, area);
            let mut right = catch(size, true, toss, area);
            let floor = area.floor(f64::from(size));
            let mut trace = Vec::new();
            let mut previous = left.frame().y;
            loop {
                let a = left.display();
                let b = right.display();
                assert_eq!(a.event, b.event);
                assert_ne!(a.input_stamp, b.input_stamp);
                assert_eq!((a.base.x, b.base.x), (0., area.end(f64::from(size))));
                assert_eq!((a.base.facing_left, b.base.facing_left), (0, 1));
                assert_eq!(
                    (a.base.y, a.base.tile, a.base.next_ms, a.flags),
                    (b.base.y, b.base.tile, b.base.next_ms, b.flags)
                );
                assert!(a.base.y >= previous && a.base.y <= floor);
                trace.push(a);
                if a.event == Event::LandClimb.code() {
                    assert_eq!(a.base.action, 57);
                    assert_eq!(a.base.y, floor);
                    break;
                }
                if toss && trace.len() <= 170 {
                    assert_eq!((a.base.action, a.event), (53, Event::AirWallUp.code()));
                    assert_eq!(a.base.tile, if trace.len() <= 80 { 186 } else { 187 });
                    assert_eq!(a.base.y, previous);
                } else {
                    assert_eq!(a.base.action, 13);
                    assert_eq!(a.event, Event::Climb.code());
                }
                assert!(a.base.y < floor && trace.len() < 20_000);
                previous = a.base.y;
                left.advance(1);
                right.advance(1);
            }
            assert!(trace.len() > 5000);
            for pattern in [
                &[7][..],
                &[16],
                &[33],
                &[997],
                &[5000],
                &[1, 7, 16, 33, 997, 5000],
                &[0],
            ] {
                let mut p = catch(size, false, toss, area);
                // Stamps are unique per interaction. A new replay must have
                // its own stamp and keep it throughout normal advancement.
                let input_stamp = p.display().input_stamp;
                assert_ne!(input_stamp, 0);
                assert_ne!(input_stamp, trace[0].input_stamp);
                let mut t = 0;
                for dt in pattern.iter().copied().cycle() {
                    let mut expected = trace[t];
                    assert_eq!(expected.input_stamp, trace[0].input_stamp);
                    expected.input_stamp = input_stamp;
                    assert_eq!(p.display(), expected, "size {size} toss {toss} age {t}");
                    if t + 1 == trace.len() {
                        break;
                    }
                    // The zero pattern drives only the advertised wakeups.
                    let dt = if dt == 0 { trace[t].base.next_ms } else { dt };
                    assert!(dt > 0);
                    let dt = (dt as usize).min(trace.len() - 1 - t);
                    p.advance(dt as u32);
                    t += dt;
                }
            }
        }
    }
}

#[test]
fn grab_or_interrupt_any_grip_or_slide_without_restarting_it() {
    for size in [96, 104] {
        for toss in [false, true] {
            for t in [100, 530, 1200] {
                for event in 0..6 {
                    let mut p = catch(size, false, toss, AREA);
                    let before = step(&mut p, t);
                    assert_eq!(before.action, if toss && t < 170 { 53 } else { 13 });
                    assert!(!p.pat() && !p.perform(0));
                    assert_eq!(p.frame(), before);
                    let mut floor = AREA.floor(f64::from(size));
                    match event {
                        0 => {
                            p.drag(before.x, before.y);
                            assert_ne!(p.display().flags & HELD, 0);
                            let held = step(&mut p, 3000);
                            assert_eq!((held.action, held.x, held.y), (5, before.x, before.y));
                            continue;
                        }
                        1 => p.preferences(Preferences {
                            paused: true,
                            ..p.profile.prefs
                        }),
                        2 => p.preferences(Preferences {
                            reduced: true,
                            ..p.profile.prefs
                        }),
                        3 => p.chat(true),
                        4 => {
                            let new_size = if size == 96 { 104 } else { 96 };
                            p.preferences(Preferences {
                                size: new_size,
                                ..p.profile.prefs
                            });
                            floor = AREA.floor(f64::from(new_size));
                        }
                        _ => {
                            p.bounds(Bounds {
                                bottom: AREA.bottom + 80.,
                                ..AREA
                            });
                            floor += 80.;
                        }
                    }
                    let mut f = p.frame();
                    assert_eq!((f.x, f.y), (before.x, before.y));
                    assert_ne!(p.display().flags & AIRBORNE, 0);
                    for _ in 0..400 {
                        assert!(matches!(f.action, 6 | 7), "{size}/{toss}/{t}/{event} {f:?}");
                        let next = step(&mut p, 10);
                        assert_eq!(next.x, before.x);
                        assert!((f.y..=floor).contains(&next.y));
                        f = next;
                        if f.action == 8 {
                            break;
                        }
                    }
                    assert_eq!((f.action, f.y), (8, floor));
                }
            }
        }
    }
}
