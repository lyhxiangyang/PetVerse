//! 用可公开复现的事件、时钟和窗口矩形验证实际显示格。
use super::motion::{AREA, event, original_art, pet, step};
use crate::{
    PvFrame,
    action::Event,
    pack::Touch,
    pet::Pet,
    physics::body,
    store::Preferences,
    windows::{PvWindow, foot},
};

const LEDGE: PvWindow = PvWindow {
    id: 41,
    left: 100.,
    top: 360.,
    right: 900.,
    bottom: 620.,
};

fn placed(size: u32, left: bool, x: f64, window: bool) -> Pet {
    let mut p = pet(93);
    p.preferences(Preferences {
        size,
        ..p.profile.prefs
    });
    // 在两侧探头可以确定朝向，不依赖领养后的随机关联。
    p.drag(if left { AREA.end(f64::from(size)) } else { 0. }, 200.);
    p.release_2d(0., 0.);
    let y = if window {
        p.windows(&[LEDGE]);
        LEDGE.top - foot(f64::from(size))
    } else {
        AREA.floor(f64::from(size))
    };
    p.drag(x, y);
    p.release(0.);
    let f = step(&mut p, 350);
    assert_eq!((f.tile, f.facing_left, f.x, f.y), (95, left.into(), x, y));
    p
}

fn until_loaf(p: &mut Pet) -> PvFrame {
    let mut f = p.frame();
    let mut elapsed = 0;
    while event(p) != Event::Rest {
        elapsed += f.next_ms;
        assert!(f.next_ms > 0 && elapsed <= 60_000);
        f = step(p, f.next_ms);
    }
    f
}

// Save a verified press on a stable front frame. Later animation changes
// cannot reclassify it as a different part or a high five.
fn front_press(p: &Pet, u: f64, v: f64) -> Touch {
    let f = p.display();
    let flip = f.base.facing_left != 0;
    let press = p
        .pack
        .touch(f.zone_set, flip, if flip { 1. - u } else { u }, v)
        .unwrap();
    assert!(matches!(press, Touch::Direct(Event::Part, _)));
    press
}

fn series(p: &mut Pet, action: u32, tiles: &[u32], times: &[u32]) -> PvFrame {
    let mut f = p.frame();
    let first = f;
    assert_eq!(tiles.len(), times.len());
    for (&tile, &delay) in tiles.iter().zip(times) {
        assert_eq!((f.action, f.tile, f.next_ms), (action, tile, delay));
        assert_eq!(
            (f.x, f.y, f.facing_left),
            (first.x, first.y, first.facing_left)
        );
        assert_eq!(step(p, 0), f);
        let last = step(p, delay - 1);
        assert_eq!((last.tile, last.next_ms), (tile, 1));
        f = step(p, 1);
    }
    f
}

#[test]
fn all_eight_tiles_play_in_both_directions_and_land_turns_in_place() {
    const BEATS: &[u32] = &[42, 42, 41, 42];
    for size in [96, 104] {
        for left in [true, false] {
            let mut p = placed(size, left, 440., true);
            let f = p.frame();
            p.drag(f.x, f.y);
            p.release(0.);
            let mut t = 0;
            for (ms, tile) in [(0, 213), (70, 214), (125, 0), (183, 214)] {
                let frame = step(&mut p, ms - t);
                assert_eq!((frame.tile, frame.action), (tile, 33));
                assert_eq!(p.display().flags & crate::flags::TRANSITION != 0, ms >= 183);
                assert_eq!(
                    (frame.x, frame.y, frame.facing_left),
                    (f.x, f.y, left.into())
                );
                t = ms;
            }
            assert_eq!(series(&mut p, 33, &[214, 213, 212, 211], BEATS).tile, 95);
            assert_eq!(until_loaf(&mut p).tile, 207);
            assert_eq!(series(&mut p, 16, &[207, 208, 209, 210], BEATS).tile, 103);
            p.gesture(Event::Front);
            assert_eq!(series(&mut p, 15, &[210, 209, 208, 207], BEATS).tile, 95);
            p.gesture(Event::Stand);
            assert_eq!(series(&mut p, 1, &[211, 212, 213, 214], BEATS).tile, 0);
            p.gesture(Event::Front);
            assert_eq!(series(&mut p, 15, &[214, 213, 212, 211], BEATS).tile, 95);
            assert_eq!(p.support(), LEDGE.id);
        }
    }
}

#[test]
fn an_unbound_ledge_landing_still_uses_the_complete_original_strip() {
    for size in [96, 104] {
        for left in [true, false] {
            let mut p = original_art(93);
            p.preferences(Preferences {
                size,
                ..p.profile.prefs
            });
            p.drag(if left { AREA.end(f64::from(size)) } else { 0. }, 200.);
            p.release_2d(0., 0.);
            p.windows(&[LEDGE]);
            let y = LEDGE.top - foot(f64::from(size));
            p.drag(440., y);
            p.release(0.);
            let mut t = 0;
            for (ms, tile) in [(0, 42), (42, 43), (84, 44), (125, 45), (183, 214)] {
                let frame = step(&mut p, ms - t);
                assert_eq!((frame.tile, frame.action), (tile, 8));
                assert_eq!(
                    (frame.x, frame.y, frame.facing_left),
                    (440., y, left.into())
                );
                assert_eq!(event(&p), Event::LandPlaceLedge);
                assert_eq!(p.display().zone_set, 0);
                t = ms;
            }
            assert_eq!(
                series(&mut p, 8, &[214, 213, 212, 211], &[42, 42, 41, 42]).tile,
                95
            );
            assert_eq!(p.support(), LEDGE.id);
        }
    }
}

#[test]
fn loaf_rises_into_hover_dwell_and_the_real_high_five_without_flashing_back() {
    for size in [96, 104] {
        for left in [true, false] {
            let mut p = placed(size, left, 440., false);
            let paw = front_press(&p, 0.32, 0.88);
            until_loaf(&mut p);
            assert_eq!(step(&mut p, 750).tile, 106);
            p.hover(true);
            assert_eq!(step(&mut p, 199).tile, 106);
            p.advance(1);
            let f = series(&mut p, 17, &[210, 209, 208, 207], &[21; 4]);
            assert_eq!((f.tile, f.next_ms), (111, 41));
            let hold = series(
                &mut p,
                17,
                &[111, 112, 113, 114, 115, 116, 117, 118],
                &[41, 125, 125, 125, 125, 125, 125, 125],
            );
            assert_eq!((hold.action, hold.tile, hold.next_ms), (20, 135, 84));
            assert_eq!(event(&p), Event::Offer);
            assert_eq!(step(&mut p, 417).tile, 140);
            assert_eq!(p.commit(paw), None);
            assert_eq!(p.frame().tile, 140);
            assert!(p.pat());
            assert_eq!(event(&p), Event::Hit);
            assert_eq!(p.frame().tile, 141);
            assert_eq!(step(&mut p, 499).tile, 146);
            assert_eq!(step(&mut p, 1).tile, 95);
        }
    }
}

#[test]
fn quiet_menu_shows_keep_the_first_beat_and_touches_take_effect_immediately() {
    for size in [96, 104] {
        for (index, action, first) in [(1, 22, 147), (2, 23, 159)] {
            let mut p = placed(size, false, 440., false);
            until_loaf(&mut p);
            step(&mut p, 750);
            assert!(p.perform(index));
            assert_eq!(event(&p), Event::Manual);
            let f = series(&mut p, action, &[209, 208], &[42, 42]);
            assert_eq!((f.tile, f.next_ms), (first, 41));
            for i in 1..12 {
                assert_eq!(step(&mut p, if i == 1 { 41 } else { 125 }).tile, first + i);
            }
            assert_eq!(step(&mut p, 125).tile, 95);
        }
        for (u, v, tile) in [
            (0.32, 0.88, 4),
            (0.50, 0.42, 195),
            (0.24, 0.56, 183),
            (0.50, 0.66, 171),
        ] {
            let mut p = placed(size, true, 440., false);
            let press = front_press(&p, u, v);
            until_loaf(&mut p);
            step(&mut p, 70);
            assert_eq!(p.display().zone_set, 0);
            assert!(p.commit(press).is_some());
            assert_eq!(event(&p), Event::Part);
            assert_eq!(p.frame().tile, tile);
            assert!(p.perform(0));
            assert_eq!(p.frame().tile, 135);
        }
    }
}

#[test]
fn reversing_or_repeating_an_intent_keeps_the_current_tile_and_deadline() {
    for age in [10, 54, 102, 145] {
        for next in [Event::Front, Event::Stand] {
            let mut p = pet(93);
            p.gesture(Event::Stand);
            let f = step(&mut p, age);
            p.gesture(next);
            let resumed = step(&mut p, 0);
            assert_eq!((resumed.tile, resumed.next_ms), (f.tile, f.next_ms));
            let after = step(&mut p, resumed.next_ms);
            let expected = match (next, f.tile) {
                (Event::Front, 211) => 95,
                (Event::Front, _) => f.tile - 1,
                (_, 214) => 0,
                _ => f.tile + 1,
            };
            assert_eq!(after.tile, expected);
        }
    }
}

#[test]
fn pause_chat_reduced_motion_and_loss_of_support_discard_the_transition() {
    for size in [96, 104] {
        for (paused, reduced, chat) in [
            (true, false, false),
            (false, true, false),
            (true, true, false),
            (false, false, true),
        ] {
            let mut p = placed(size, true, 420., true);
            until_loaf(&mut p);
            assert_eq!(step(&mut p, 77).tile, 208);
            p.chat(chat);
            p.preferences(Preferences {
                size,
                paused,
                reduced,
            });
            if chat {
                assert_eq!(event(&p), Event::ChatOpen);
                p.advance(740);
            }
            let still = step(&mut p, 0);
            assert_eq!(
                (still.tile, still.next_ms),
                (if chat { 95 } else { 103 }, 0)
            );
            assert_eq!(step(&mut p, 7), still);
            p.preferences(Preferences {
                size,
                paused: false,
                reduced: false,
            });
            p.chat(false);
            assert_eq!(step(&mut p, 0).tile, 95);
            p.gesture(Event::Stand);
            assert_eq!(step(&mut p, 100).tile, 213);
            p.windows(&[]);
            let f = step(&mut p, 0);
            assert_eq!(event(&p), Event::LedgeLost);
            assert_eq!((f.action, f.tile, p.support()), (32, 190, 0));
            assert!(step(&mut p, 30).y > f.y);
            p.drag(330., 200.);
            assert_eq!(event(&p), Event::DragCatch);
            assert_eq!(p.frame().tile, 32);
            assert_eq!(step(&mut p, 160).tile, 28);
            assert_eq!(event(&p), Event::Hold);
        }
    }
}

#[test]
fn walk_and_run_keep_speed_and_plant_before_and_after_both_turns() {
    for size in [96, 104] {
        for left in [true, false] {
            for (action, rate, total) in [(Event::Walk, 1., 1250), (Event::Run, 2.5, 1000)] {
                let speed = rate * body(f64::from(size));
                let x = if left {
                    0.6 * speed
                } else {
                    AREA.end(f64::from(size)) - 0.6 * speed
                };
                let mut p = placed(size, left, x, false);
                p.gesture(action);
                let mut prev = p.frame();
                let mut due = 0;
                let mut scheduled = prev;
                let mut turn = Vec::new();
                let mut cue = Vec::new();
                for t in 0..total {
                    let f = step(&mut p, u32::from(t > 0));
                    if event(&p) == Event::TravelTurn {
                        assert_eq!(f.action, 62);
                        cue.push(f.tile);
                    } else {
                        assert_eq!(f.action, p.pack.clips[p.pack.key(action)].code);
                    }
                    assert!((1..=16).contains(&f.next_ms));
                    if t == due {
                        scheduled = f;
                        due += f.next_ms;
                    }
                    assert_eq!(
                        (f.tile, f.facing_left),
                        (scheduled.tile, scheduled.facing_left)
                    );
                    let distance = speed * (600. - (f64::from(t) - 600.).abs()) / 1_000.;
                    let expected = x + if left { -distance } else { distance };
                    assert!((f.x - expected).abs() < 1e-8);
                    if prev.facing_left != f.facing_left {
                        assert_eq!((prev.tile, f.tile), (212, 212));
                    }
                    if (207..=214).contains(&prev.tile) != (207..=214).contains(&f.tile) {
                        assert!(!matches!(prev.tile, 121 | 125 | 126));
                        assert!(!matches!(f.tile, 121 | 125 | 126));
                    }
                    if t > 100
                        && (207..=214).contains(&f.tile)
                        && turn.last() != Some(&(f.tile, f.facing_left))
                    {
                        turn.push((f.tile, f.facing_left));
                    }
                    prev = f;
                }
                assert_eq!(cue, [[0; 40], [217; 40]].concat());
                assert_eq!(due, total);
                let (a, b) = (left as u32, (!left) as u32);
                assert_eq!(
                    turn,
                    [(214, a), (213, a), (212, a), (212, b), (213, b), (214, b)]
                );
                assert!(!matches!(prev.tile, 121 | 125 | 126));
                let brake = step(&mut p, 1);
                assert_eq!((brake.action, brake.tile), (15, 214));
                let end = step(&mut p, 167);
                assert_eq!((end.tile, end.x), (95, brake.x));
            }
        }
    }
}

#[test]
fn changing_window_width_does_not_restart_a_stride_or_replay_its_entry() {
    for size in [96, 104] {
        for left in [true, false] {
            for action in [Event::Walk, Event::Run] {
                let mut normal = placed(size, left, 430., true);
                let mut changing = placed(size, left, 430., true);
                normal.gesture(action);
                changing.gesture(action);
                for t in 1..=1_000 {
                    let expected = step(&mut normal, 1);
                    changing.advance(1);
                    changing.windows(&[PvWindow {
                        right: LEDGE.right + f64::from(t % 2),
                        ..LEDGE
                    }]);
                    let f = changing.frame();
                    assert!((f.x - expected.x).abs() < 1e-8);
                    assert_eq!(
                        (f.action, f.tile, f.next_ms),
                        (expected.action, expected.tile, expected.next_ms),
                        "t={t}"
                    );
                }
            }
        }
    }
}

// 用真实的自主决策切换，从正坐、趴卧各进入四种姿势，核验每个接缝。
#[test]
fn activities_meet_their_drawn_pose_without_standing_up_before_a_crouch() {
    for size in [96, 104] {
        let mut seen = [false; 8];
        for seed in 0..16 {
            let mut p = pet(seed);
            p.preferences(Preferences {
                size,
                ..p.profile.prefs
            });
            let mut f = p.frame();
            let mut time = 0;
            while time < 300_000 {
                let prev = f;
                time += f.next_ms;
                f = step(&mut p, f.next_ms);
                if matches!(prev.tile, 95..=110) && matches!(f.action, 9..=11 | 19) {
                    let loaf = prev.action == 16;
                    let (slot, first, path): (_, _, &[u32]) = match (f.action, loaf) {
                        (9, false) => (0, 47, &[211, 212, 213]),
                        (9, true) => (1, 47, &[209, 208, 212, 213]),
                        (10, false) => (2, 55, &[207, 208]),
                        (10, true) => (3, 55, &[210, 209, 208]),
                        (11, false) => (4, 63, &[207, 208, 209, 210]),
                        (11, true) => (5, 63, &[]),
                        (19, false) => (6, 127, &[207, 208, 209, 210]),
                        (19, true) => (7, 127, &[]),
                        _ => unreachable!(),
                    };
                    seen[slot] = true;
                    for &tile in path {
                        assert_eq!((f.tile, f.next_ms), (tile, 21));
                        time += f.next_ms;
                        f = step(&mut p, f.next_ms);
                    }
                    assert_eq!(f.tile, first);
                }
                if prev.action != f.action {
                    match prev.tile {
                        54 => assert_eq!(f.tile, 213),
                        62 => assert_eq!(f.tile, 208),
                        70 | 134 => assert!(matches!(f.tile, 210 | 103)),
                        158 | 170 | 182 | 194 | 206 => assert_eq!(f.tile, 95),
                        _ => (),
                    }
                }
            }
        }
        assert_eq!(seen, [true; 8]);
        for action in [Event::Walk, Event::Run] {
            let mut p = placed(size, false, 410., false);
            until_loaf(&mut p);
            assert_eq!(step(&mut p, 250).tile, 104);
            p.gesture(action);
            assert_eq!(p.frame().tile, 209);
            assert_eq!(step(&mut p, 21).tile, 213);
        }
    }
}

#[test]
fn landing_is_side_on_until_the_turn_and_interruptions_use_its_live_pose() {
    for age in [0, 41, 125, 167, 182, 183, 238, 314] {
        for action in [Event::Pat, Event::Walk, Event::Run] {
            let mut p = placed(96, true, 440., false);
            p.drag(440., 624.);
            p.release(0.);
            let landing = step(&mut p, age);
            if age == 125 {
                assert_eq!((landing.tile, landing.next_ms), (45, 58));
            }
            p.gesture(action);
            let f = step(&mut p, 0);
            assert_eq!(f.action, p.pack.clips[p.pack.key(action)].code);
            if age < 183 {
                assert!(matches!(f.tile, 18 | 8 | 119 | 120 | 122..=124));
            } else {
                assert_eq!(f.tile, landing.tile);
            }
        }
    }
}

#[test]
fn manual_pats_finish_inside_seven_hundred_ms_before_sleeping() {
    for chat in [false, true] {
        for reduced in [false, true] {
            let mut p = pet(12);
            p.preferences(Preferences {
                paused: !chat,
                reduced,
                ..p.profile.prefs
            });
            p.chat(chat);
            assert!(p.pat());
            let f = step(&mut p, 615);
            assert_eq!(f.tile, if reduced { 21 } else { 24 });
            let stopped = if reduced {
                assert_eq!(step(&mut p, 84).tile, 21);
                step(&mut p, 1)
            } else {
                assert_eq!(f.next_ms, 1);
                step(&mut p, 1);
                series(&mut p, 4, &[214, 213, 212, 211], &[21; 4])
            };
            assert_eq!((stopped.action, stopped.tile, stopped.next_ms), (15, 95, 0));
            assert_eq!(stopped, step(&mut p, 100_000));
        }
    }
}

#[test]
fn a_show_ending_front_changes_the_next_pose_without_rescheduling_it() {
    use crate::routine::Routine;
    let mut profile = pet(123).profile;
    profile.habit = 20;
    for seed in 0..32 {
        let mut reference = Routine::new(seed, crate::pack::bundled().unwrap());
        let mut performed = Routine::new(seed, crate::pack::bundled().unwrap());
        for r in [&mut reference, &mut performed] {
            r.set_pose(Event::Rest, 0, profile.habit);
            r.rest(1_500);
        }
        performed.face_front();
        assert_eq!(performed.next(), reference.next());
        for _ in 0..32 {
            let now = performed.next();
            let previous = performed.pose;
            performed.decide(now, &profile);
            assert_ne!(performed.pose, previous);
        }
    }
}

#[test]
fn a_suddenly_blocked_ledge_uses_only_the_exit_half_of_the_turn() {
    for size in [96, 104] {
        for action in [Event::Walk, Event::Run] {
            let mut p = placed(size, true, 450., true);
            p.gesture(action);
            let before = step(&mut p, 300);
            assert_eq!(before.facing_left, 1);
            let block = PvWindow {
                id: 51,
                left: 0.,
                top: 340.,
                right: before.x + f64::from(size) / 12.,
                bottom: 450.,
            };
            let tick = if action == Event::Run { 16 } else { 21 };
            for t in 0..3 * tick {
                p.windows(&[
                    block,
                    PvWindow {
                        right: LEDGE.right + f64::from(t % 2),
                        ..LEDGE
                    },
                ]);
                let f = step(&mut p, 0);
                assert_eq!(
                    (f.action, f.tile, f.facing_left),
                    (p.pack.clips[p.pack.key(action)].code, 212 + t / tick, 0)
                );
                assert!((1..=16).contains(&f.next_ms));
                p.advance(1);
            }
            let f = p.frame();
            assert!(f.x > before.x && f.tile < 207 && !matches!(f.tile, 121 | 125 | 126));
        }
    }
}
