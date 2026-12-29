use crate::{
    PvFrame,
    action::Event,
    pet::Pet,
    physics::Bounds,
    store::{Preferences, Profile},
};

mod reactions;
mod replay;
pub(super) use replay::{NOW, Replay};

pub(super) const AREA: Bounds = Bounds {
    left: 0.,
    top: 0.,
    right: 1000.,
    bottom: 720.,
};

pub(super) fn pet(seed: u64) -> Pet {
    Pet::new(
        Profile {
            name: "星月".into(),
            seed,
            mood: 65,
            habit: 0,
            prefs: Preferences {
                paused: false,
                reduced: false,
                size: 96,
            },
        },
        Some(AREA),
        false,
    )
}

// Retain the exact original Starmoon art checks on the same atlas, with
// only the optional landing and reaction overrides removed. The shipped bindings are checked
// against this control, millisecond by millisecond, in reactions.
pub(super) fn original_art(seed: u64) -> Pet {
    use crate::pack::{BUNDLED, Pack};
    use std::sync::{Arc, OnceLock};
    static CONTROL: OnceLock<Arc<Pack>> = OnceLock::new();
    let pack = CONTROL.get_or_init(|| {
        let mut v: serde_json::Value = serde_json::from_slice(BUNDLED).unwrap();
        let events = v["events"].as_object_mut().unwrap();
        let count = events.len();
        events
            .retain(|key, _| !Event::parse(key).is_some_and(|e| (1101..=1128).contains(&e.code())));
        assert_eq!(count - events.len(), 28);
        assert!(events.remove("air.rise").is_some());
        v["defaults"]["air.rise"] = "fall".into();
        Arc::new(Pack::parse(&serde_json::to_vec(&v).unwrap()).unwrap())
    });
    Pet::with_pack(pet(seed).profile, Some(AREA), false, pack.clone())
}

pub(super) fn event(p: &Pet) -> Event {
    Event::from_code(p.display().event).expect("unknown frame event")
}

#[test]
fn starmoon_original_sheet_and_clip_order_stay_intact() {
    let p = pet(0);
    assert_eq!(
        (p.pack.info.logical_count, p.pack.info.physical_count),
        (232, 231)
    );
    let starts = [
        0, 4, 8, 18, 25, 30, 34, 42, 47, 55, 63, 71, 79, 87, 95, 103, 111, 119, 127, 135, 141, 147,
        159, 171, 183, 195,
    ];
    for (i, start) in starts.into_iter().enumerate() {
        let clip = &p.pack.clips[i];
        assert_eq!((clip.code, clip.frames[0]), (i as u32 + 1, start));
        for &tile in clip.frames.iter().chain([&clip.reduced]) {
            assert_eq!(tile <= 46, i < 8);
            assert!(tile < 215 && p.pack.cells[tile as usize] < 209);
        }
    }
}

pub(super) fn step(p: &mut Pet, ms: u32) -> PvFrame {
    p.advance(ms);
    let ex = p.display();
    let f = ex.base;
    assert!(f.x.is_finite() && f.y.is_finite());
    assert_ne!(ex.input_stamp, 0);
    assert_eq!(ex.reserved, 0);
    assert!(ex.clip < p.pack.info.clip_count);
    assert!(f.tile < p.pack.info.logical_count && ex.physical < p.pack.info.physical_count);
    let semantic = Event::from_code(ex.event).expect("unknown frame event");
    if (1201..=1209).contains(&ex.event) {
        assert!(
            p.pack
                .activities
                .iter()
                .any(|a| a.event == semantic && a.clip == ex.clip as usize)
        );
    } else if !matches!(semantic, Event::Manual | Event::Part) {
        assert_eq!(p.pack.key(semantic), ex.clip as usize, "{semantic:?}");
    }
    let clip = &p.pack.clips[ex.clip as usize];
    assert_eq!(f.action, ex.clip + 1);
    assert_eq!(clip.code, f.action);
    assert_eq!(f.action == 20, semantic == Event::Offer);
    assert_eq!(f.action == 21, semantic == Event::Hit);
    assert_eq!(ex.physical, p.pack.cells[f.tile as usize]);
    assert!(p.pack.used[ex.physical as usize]);
    if ex.flags & crate::flags::TRANSITION != 0 {
        assert!(p.pack.path.tiles.contains(&f.tile));
        assert_eq!((f.reduced, ex.zone_set), (0, 0));
        assert!((1..=42).contains(&f.next_ms));
    } else {
        assert!(clip.frames.contains(&f.tile) || clip.reduced == f.tile);
    }
    f
}

#[test]
fn repeated_synthetic_throws_have_no_overshoot_or_bounce() {
    for size in [96, 104] {
        let body = f64::from(size) * 5. / 6.;
        for speed in [0., 3.99, 4., 6.25, 500., -4., -6.25, -500., f64::NAN] {
            for seed in 0..20 {
                let mut p = pet(seed);
                p.preferences(Preferences {
                    size,
                    ..p.profile.prefs
                });
                p.drag(460., 120.);
                p.release(speed * body);
                let mut prev = p.frame();
                let mut glide = false;
                let mut landed = false;
                for _ in 0..400 {
                    let f = step(&mut p, 16);
                    assert!(f.y >= prev.y && f.y + f.size <= AREA.bottom);
                    assert!((f.x - 460.).abs() <= body + 1e-9);
                    if speed.abs() >= 4. {
                        assert!((f.x - prev.x) * speed >= 0.);
                    } else {
                        assert_eq!(f.x, 460.);
                    }
                    glide |= f.action == 7;
                    if f.action == 58 {
                        assert_eq!(event(&p), Event::LandGlide);
                        landed = true;
                        assert_eq!(f.y + f.size, AREA.bottom);
                        if speed.abs() >= 4. {
                            assert!((f.x - 460.) * speed > 0.)
                        }
                        let rest = step(&mut p, 350);
                        assert_eq!((rest.action, rest.x, rest.y), (15, f.x, f.y));
                        break;
                    }
                    prev = f;
                }
                assert!(glide && landed);
            }
        }
    }
}

#[test]
fn regrab_cancels_air_momentum_and_pats_do_not_cancel_gravity() {
    let mut p = pet(42);
    p.drag(200., 0.);
    p.release(-500.);
    assert_eq!(step(&mut p, 166).action, 6);
    assert_eq!(step(&mut p, 1).action, 7);
    assert!(!p.gesture(Event::Pat));
    assert_eq!(p.frame().action, 7);
    p.drag(300., 616.);
    assert_eq!(step(&mut p, 500).action, 5);
    p.release(0.);
    p.release(500.);
    assert_eq!(step(&mut p, 99).action, 6);
    let f = step(&mut p, 1);
    assert_eq!(event(&p), Event::LandSoft);
    assert_eq!((f.action, f.x, f.y), (31, 300., 624.));
    assert!(p.gesture(Event::Pat));
    assert_eq!(step(&mut p, 699).action, 4);
    assert_eq!(step(&mut p, 1).action, 15);
}

#[test]
fn one_hundred_replays_preserve_frames_and_decisions() {
    fn replay(seed: u64) -> Vec<(Event, PvFrame)> {
        let mut p = pet(seed);
        let mut frames = Vec::new();
        p.drag(350., 56.);
        p.release(500.);
        for _ in 0..240 {
            let f = step(&mut p, 16);
            frames.push((event(&p), f));
        }
        for _ in 0..900 {
            let f = step(&mut p, 1000);
            frames.push((event(&p), f));
        }
        frames
    }
    let expected = replay(42);
    assert!(expected.iter().any(|(e, _)| *e == Event::Rest));
    assert!(expected.iter().any(|(e, _)| *e == Event::Walk));
    for _ in 0..100 {
        assert_eq!(replay(42), expected);
    }
    assert_ne!(replay(43), expected);
}

#[test]
fn flight_position_does_not_depend_on_the_render_rate() {
    for height in [3., 80., 120., 121., 530.] {
        let mut reference = pet(1);
        let mut batched = pet(1);
        for p in [&mut reference, &mut batched] {
            p.drag(400., 624. - height);
            p.release(520.);
        }
        for ms in [13, 45, 64, 139, 176, 210, 522, 740, 608, 500] {
            for _ in 0..ms {
                reference.advance(1);
            }
            let a = reference.frame();
            let b = step(&mut batched, ms);
            assert_eq!(event(&reference), event(&batched));
            assert_eq!(a.action, b.action);
            assert!((a.x - b.x).abs() < 0.01 && (a.y - b.y).abs() < 0.01);
        }
    }
}

#[test]
fn manual_landing_suppresses_only_autonomous_walk_for_five_minutes() {
    for seed in 0..100 {
        let mut p = pet(seed);
        p.drag(320., 624.);
        p.release(1000.);
        assert_eq!(step(&mut p, 349).action, 8);
        assert_eq!(step(&mut p, 1).action, 15);
        p.gesture(Event::Pat);
        for _ in 0..1199 {
            let f = step(&mut p, 250);
            assert!(!matches!(event(&p), Event::Walk | Event::Run));
            assert_eq!(f.x, 320.);
        }
        assert_eq!(step(&mut p, 199).x, 320.);
        p.gesture(Event::Walk);
        assert_eq!(step(&mut p, 1).action, 3);
    }
}

#[test]
fn quiet_deadline_runs_during_chat_and_motion_resumes_with_a_random_delay() {
    for seed in 0..100 {
        let mut p = pet(seed);
        p.drag(400., 624.);
        p.release(0.);
        p.chat(true);
        p.advance(299_350);
        p.chat(false);
        assert_eq!(step(&mut p, 999).x, 400.);
        let first = (0..120).find(|_| step(&mut p, 250).x != 400.);
        assert!(first.is_some(), "seed {seed}");
    }
}

#[test]
fn changing_only_habit_changes_sitting_preference() {
    let sit_count = |habit: u32| {
        let mut count = 0;
        for seed in 0..100 {
            let mut p = pet(seed);
            p.profile.habit = habit;
            for _ in 0..1200 {
                step(&mut p, 250);
                count += u32::from(event(&p) == Event::Front);
            }
        }
        count
    };
    assert!(sit_count(20) > sit_count(0));
}

#[test]
fn pause_and_chat_block_autonomy_but_keep_manual_motion_and_fall() {
    let mut p = pet(42);
    for _ in 0..2000 {
        step(&mut p, 250);
        if event(&p) == Event::Walk {
            break;
        }
    }
    assert_eq!(event(&p), Event::Walk);
    p.chat(true);
    assert_eq!(event(&p), Event::ChatOpen);
    let anchor = step(&mut p, 740);
    assert!(matches!(event(&p), Event::Front | Event::Rest));
    assert_eq!((anchor.paused, anchor.next_ms), (0, 0));
    for _ in 0..180 {
        assert_eq!(step(&mut p, 1000).x, anchor.x);
    }
    p.preferences(Preferences {
        paused: true,
        ..p.profile.prefs
    });
    p.chat(false);
    assert_eq!(p.frame().next_ms, 0);
    p.gesture(Event::Walk);
    let walk = step(&mut p, 500);
    assert_eq!(event(&p), Event::Walk);
    assert!((1..=16).contains(&walk.next_ms));
    assert_ne!(walk.x, anchor.x);
    p.drag(10., 0.);
    p.release(500.);
    assert_eq!(step(&mut p, 300).action, 7);
    assert_eq!(step(&mut p, 4000).next_ms, 0);
    p.preferences(Preferences {
        paused: false,
        ..p.profile.prefs
    });
    assert_eq!(p.frame().next_ms, 250);
}

#[test]
fn resize_clamp_recover_and_large_intervals_remain_safe() {
    let mut p = pet(0);
    p.bounds(Bounds {
        left: -1300.,
        top: -800.,
        right: -100.,
        bottom: -20.,
    });
    assert_eq!((p.frame().x, p.frame().y), (-196., -116.));
    p.preferences(Preferences {
        size: 104,
        reduced: true,
        ..p.profile.prefs
    });
    let before = p.frame();
    assert_eq!((before.x, before.y, before.next_ms), (-204., -124., 0));
    p.drag(f64::NAN, 0.);
    assert_eq!(p.frame(), before);
    p.drag(-2_000., -900.);
    let held = step(&mut p, u32::MAX);
    assert_eq!((held.x, held.y, held.action), (-1300., -800., 5));
    p.release(f64::INFINITY);
    let landed = step(&mut p, u32::MAX);
    assert_eq!((landed.x, landed.y, landed.action), (-1300., -124., 15));
    p.bounds(AREA);
    p.recover();
    let safe = step(&mut p, 0);
    assert!(safe.x > 600. && safe.x < 896.);
    assert_eq!((safe.y, safe.action), (616., 15));
    p.bounds(Bounds {
        left: -50.,
        top: -4.,
        right: 0.,
        bottom: 6.,
    });
    assert_eq!((p.frame().x, p.frame().y), (-50., -4.));
}
