//! Event and clock boundaries shared by the native performance menus.
use super::motion::{AREA, pet, step};
use crate::{
    Session,
    action::Action,
    pet::Pet,
    store::Preferences,
    windows::{PvWindow, foot},
};

const SHOWS: [Action; 6] = [
    Action::HighFive,
    Action::Wash,
    Action::Yawn,
    Action::Roll,
    Action::Flutter,
    Action::Sneeze,
];

fn check_safe_fall(p: &mut Pet, x: f64) {
    for _ in 0..3_000 {
        let f = step(p, 1);
        assert_eq!(f.x, x);
        if f.action == 8 {
            assert_eq!(f.y, AREA.floor(f.size));
            assert_eq!(step(p, 349).action, 8);
            assert_eq!(step(p, 1).action, 15);
            return;
        }
        assert!(matches!(f.action, 6 | 7));
    }
    panic!("did not land");
}

#[test]
fn raise_hold_and_withdraw_match_the_clock_on_every_millisecond() {
    let mut regular = pet(51);
    let mut scheduled = pet(51);
    let start = regular.frame();
    let profile = regular.profile.clone();
    for p in [&mut regular, &mut scheduled] {
        assert!(p.gesture(Action::HighFive));
    }
    let mut due = 0;
    let mut last = 0;
    let mut tile = 0;
    for t in 0..3_717 {
        let f = step(&mut regular, u32::from(t > 0));
        let expected = match t {
            0..417 => 151 + t * 12 / 1_000,
            417..3_300 => 156,
            _ => 155 - (t - 3_300) * 12 / 1_000,
        };
        assert_eq!((f.action, f.tile), (21, expected), "{t}ms");
        assert_eq!(
            (f.x, f.y, f.facing_left),
            (start.x, start.y, start.facing_left)
        );
        assert_eq!(regular.pointer_delay(), 0);
        if t == due {
            assert_eq!(step(&mut scheduled, t - last), f);
            assert!((1..=250).contains(&f.next_ms));
            last = t;
            due += f.next_ms;
            tile = f.tile;
        }
        assert_eq!(f.tile, tile, "missed a tile at {t}ms");
    }
    assert_eq!(due, 3_717);
    let end = step(&mut regular, 1);
    assert_eq!(step(&mut scheduled, due - last), end);
    assert_eq!((end.action, end.x, end.y), (15, start.x, start.y));
    assert_eq!(regular.profile, profile);
    assert!(regular.reward_due());
}

#[test]
fn single_click_only_hits_a_raised_paw_and_never_restarts_feedback() {
    for ms in [0, 416, 417, 500, 1_800, 3_299, 3_300, 3_716, 3_717] {
        let mut p = pet(52);
        p.gesture(Action::HighFive);
        p.advance(ms);
        assert!(p.pat());
        if !(417..3_300).contains(&ms) {
            assert_eq!(p.frame().action, 4, "{ms}ms should be a normal pat");
            continue;
        }
        for age in 0..500 {
            let f = step(&mut p, u32::from(age != 0));
            assert_eq!((f.action, f.tile), (21, 157 + age * 12 / 1_000));
            assert!(!p.pat());
        }
        assert_eq!(step(&mut p, 1).action, 15);
    }
}

#[test]
fn only_one_reward_is_saved_and_high_fives_share_the_pat_cooldown() {
    let mut s = Session::open(":memory:").unwrap();
    let saved = s.store.adopt("星月").unwrap();
    s.pet = Some(Pet::new(saved.clone(), Some(AREA), false));
    s.event(21);
    s.pet.as_mut().unwrap().advance(3_717);
    assert_eq!(s.store.load().unwrap().unwrap(), saved);
    for (wait, expected) in [(500, 1), (3_500, 1), (4_000, 2)] {
        s.event(21);
        s.pet.as_mut().unwrap().advance(500);
        s.event(1);
        s.event(1);
        let pet = s.pet.as_mut().unwrap();
        assert_eq!(pet.frame().tile, 157);
        let profile = s.store.load().unwrap().unwrap();
        assert_eq!(profile, pet.profile);
        assert_eq!(profile.mood, saved.mood + 5 * expected);
        assert_eq!(profile.habit, saved.habit + expected);
        pet.advance(wait);
    }
    s.event(1); // ordinary pat is still within the same 5 s cooldown
    assert_eq!(s.pet.as_ref().unwrap().frame().action, 4);
    assert_eq!(s.store.load().unwrap().unwrap().habit, saved.habit + 2);
}

#[test]
fn touch_zones_share_one_reward_with_pats_and_do_not_answer_a_later_invitation() {
    let mut s = Session::open(":memory:").unwrap();
    let saved = s.store.adopt("星月").unwrap();
    s.pet = Some(Pet::new(saved.clone(), Some(AREA), false));
    s.event(21);
    for dt in [416, 1, 2_882] {
        s.pet.as_mut().unwrap().advance(dt);
        let invitation = s.pet.as_ref().unwrap().frame();
        for code in 28..=31 {
            s.event(code);
            assert_eq!(s.pet.as_ref().unwrap().frame(), invitation);
        }
    }
    assert_eq!(s.store.load().unwrap().unwrap(), saved);
    s.event(1);
    s.event(31);
    assert_eq!(s.pet.as_ref().unwrap().frame().tile, 157);
    s.pet.as_mut().unwrap().advance(500);
    for (code, action, duration) in [
        (28, 26, 1_000),
        (29, 24, 1_500),
        (30, 25, 1_000),
        (31, 2, 400),
    ] {
        s.event(code);
        let pet = s.pet.as_mut().unwrap();
        assert_eq!(pet.frame().action, action);
        assert_eq!(step(pet, duration - 1).action, action);
        assert_eq!(step(pet, 1).action, 15);
        assert_eq!(pet.profile.habit, 1);
    }
    s.pet.as_mut().unwrap().advance(599);
    s.event(1);
    assert_eq!(s.pet.as_ref().unwrap().profile.habit, 1);
    s.pet.as_mut().unwrap().advance(1);
    s.event(28);
    let profile = s.store.load().unwrap().unwrap();
    assert_eq!((profile.mood, profile.habit), (saved.mood + 10, 2));
}

#[test]
fn chat_uses_the_normal_pat_and_drag_or_air_reject_delayed_zone_clicks() {
    let mut s = Session::open(":memory:").unwrap();
    let saved = s.store.adopt("星月").unwrap();
    s.pet = Some(Pet::new(saved.clone(), Some(AREA), false));
    for mode in [5, 6, 14, 12, 13] {
        let p = s.pet.as_mut().unwrap();
        match mode {
            5 => p.drag(400., 150.),
            6 => p.release_2d(0., 0.),
            14 | 12 => {
                p.drag(0., if mode == 14 { 0. } else { 150. });
                p.release_2d(0., 0.);
            }
            _ => p.advance(2_000),
        }
        let before = p.frame();
        assert_eq!(before.action, mode);
        for code in 28..=31 {
            s.event(code);
            assert_eq!(s.pet.as_ref().unwrap().frame(), before);
        }
        assert_eq!(s.store.load().unwrap().unwrap(), saved);
    }
    s.event(13);
    s.event(11);
    for code in 28..=31 {
        s.event(code);
        let p = s.pet.as_mut().unwrap();
        assert_eq!(p.frame().action, 4);
        assert_eq!(step(p, 700).next_ms, 0);
    }
    assert_eq!(s.store.load().unwrap().unwrap().habit, 1);
}

#[test]
fn long_hover_requires_uninterrupted_contact_until_the_invitation() {
    for leave in [0, 500, 999, 1_000, 1_199, 1_200, 1_617] {
        let mut p = pet(53);
        p.hover(true);
        assert_eq!(p.frame().action, 17);
        p.advance(leave);
        p.hover(false);
        p.hover(true); // an immediate re-entry cannot restore a cancelled dwell
        let f = step(&mut p, 1_617 - leave);
        if leave < 1_200 {
            assert_eq!(f.action, 15);
        } else {
            assert_eq!((f.action, f.tile), (21, 156));
            p.hover(false);
            assert!(p.pat());
            assert_eq!(p.frame().tile, 157);
        }
    }
}

#[test]
fn automatic_invites_need_both_a_new_enter_and_a_long_cooldown() {
    for gap in [44_999, 45_000] {
        let mut p = pet(54);
        p.hover(true);
        assert_eq!(step(&mut p, 1_200).tile, 151);
        for i in 1..=(gap / 100) {
            p.hover(true);
            assert_eq!(step(&mut p, 100).action == 21, i * 100 < 3_717);
        }
        p.advance(gap % 100);
        p.recover();
        p.hover(false);
        p.hover(true);
        assert_eq!(p.frame().action, 17);
        assert_eq!(
            step(&mut p, 1_200).action,
            if gap == 45_000 { 21 } else { 15 }
        );
    }
    let mut p = pet(55);
    p.hover(true);
    p.advance(5_000);
    for _ in 0..1_200 {
        p.hover(true);
        assert!(!matches!(step(&mut p, 100).action, 17 | 21));
    }
}

#[test]
fn menu_switches_win_over_hover_chase_and_the_pending_invitation() {
    for age in [0, 1_000, 1_199, 1_200, 1_800, 4_599] {
        let mut p = pet(56);
        let start = p.frame();
        p.hover(true);
        p.advance(age);
        p.hover(false);
        for action in SHOWS.into_iter().cycle().take(12) {
            assert!(p.gesture(action));
            p.hover(true);
            p.hover(false);
            for dy in [-12., -36., -58.] {
                p.advance(60);
                p.pointer(start.x + 48. - 120., start.y + 48. + dy, 1);
                let f = p.frame();
                assert_eq!((f.action, f.x, f.y), (action as u32, start.x, start.y));
                assert_eq!(p.pointer_delay(), 0);
            }
        }
        assert_eq!(step(&mut p, 1_020).action, 15);
    }
}

#[test]
fn hover_can_interrupt_each_automatic_activity_but_not_the_equivalent_menu_command() {
    let mut p = pet(57);
    let mut seen = 0u32;
    for _ in 0..9 {
        p.recover();
        let f = step(&mut p, 3_000);
        seen |= 1 << f.action;
        p.hover(true);
        assert_eq!(p.frame().action, 17, "could not interrupt {}", f.action);
        p.hover(false);
        p.advance(3_000);
    }
    assert_eq!(seen.count_ones(), 9);
    for action in SHOWS {
        let mut p = pet(57);
        p.gesture(action);
        p.hover(true);
        assert_eq!(p.frame().action, action as u32);
    }
}

#[test]
fn paused_or_reduced_menu_plays_once_then_returns_to_sleep() {
    for (paused, reduced) in [(true, false), (false, true), (true, true)] {
        for (index, action) in SHOWS.into_iter().enumerate() {
            let mut p = pet(58);
            p.preferences(Preferences {
                paused,
                reduced,
                size: 104,
            });
            let before = p.profile.clone();
            assert!(p.gesture(action));
            let mut f = p.frame();
            let mut elapsed = 0;
            while f.action == action as u32 {
                assert!((1..=250).contains(&f.next_ms));
                assert_eq!((f.paused, f.reduced), (paused.into(), reduced.into()));
                if reduced {
                    assert_eq!(f.tile, [156, 169, 181, 193, 205, 217][index]);
                }
                p.hover(true);
                elapsed += f.next_ms;
                assert!(elapsed <= 3_717);
                f = step(&mut p, f.next_ms);
            }
            assert_eq!(
                elapsed,
                match action {
                    Action::HighFive if reduced => 2_800,
                    Action::HighFive => 3_717,
                    Action::Wash | Action::Yawn | Action::Roll => 1_500,
                    _ => 1_000,
                }
            );
            assert_eq!((f.action, f.next_ms), (15, 0));
            p.hover(false);
            p.hover(true);
            assert_eq!(step(&mut p, u32::MAX), f);
            assert_eq!(p.profile, before);
            if reduced && action == Action::HighFive {
                p.gesture(action);
                assert!(p.pat());
                assert_eq!(step(&mut p, 499).tile, 156);
                assert_eq!(step(&mut p, 1), f);
            }
        }
    }
}

#[test]
fn chat_drag_recovery_and_preference_changes_cancel_pending_or_active_performances() {
    for (action, age) in SHOWS.into_iter().map(|a| (a, 500)).chain([
        (Action::Hover, 1_050),
        (Action::HighFive, 3_400),
        (Action::HighFive, 100),
    ]) {
        for command in [5, 9, 11, 13, 0] {
            let mut p = pet(59);
            if action == Action::Hover {
                p.hover(true);
            } else {
                p.gesture(action);
            }
            p.advance(age);
            if action == Action::HighFive && age == 500 {
                assert!(p.pat());
                assert_eq!(p.frame().tile, 157);
            }
            match command {
                0 => {
                    p.drag(400., 300.);
                    for show in SHOWS {
                        assert!(!p.gesture(show));
                    }
                    assert_eq!(step(&mut p, 5_000).action, 5);
                    p.release_2d(0., 0.);
                    assert_eq!(step(&mut p, 10).action, 6);
                    for show in SHOWS {
                        assert!(!p.gesture(show));
                    }
                    check_safe_fall(&mut p, 400.);
                    continue;
                }
                13 => p.recover(),
                11 => {
                    p.chat(true);
                    for show in SHOWS {
                        assert!(!p.gesture(show));
                    }
                }
                _ => p.preferences(Preferences {
                    paused: command == 5,
                    reduced: command == 9,
                    size: 96,
                }),
            }
            assert_eq!(p.frame().action, 15);
            assert_eq!(step(&mut p, 2_000).action, 15);
            if command != 13 {
                assert_eq!(p.frame().next_ms, 0);
                p.chat(false);
                p.preferences(Preferences {
                    paused: false,
                    reduced: false,
                    size: 96,
                });
                assert_eq!(step(&mut p, 2_999).action, 15);
            }
        }
    }
}

#[test]
fn shows_follow_the_perch_and_fall_safely_when_it_vanishes() {
    for size in [96, 104] {
        for action in SHOWS {
            let mut p = pet(60);
            let mut perch = PvWindow {
                id: 91,
                left: 100.,
                top: 400.,
                right: 800.,
                bottom: 600.,
            };
            p.preferences(Preferences {
                size,
                ..p.profile.prefs
            });
            p.windows(&[perch]);
            p.drag(330., perch.top - foot(f64::from(size)));
            p.release_2d(0., 0.);
            p.advance(350);
            assert!(p.gesture(action));
            let initial = step(&mut p, 600);
            perch.left += 60.;
            perch.right += 60.;
            perch.top -= 20.;
            p.windows(&[perch]);
            let moved = p.frame();
            assert_eq!((moved.x, moved.y), (initial.x + 60., initial.y - 20.));
            assert_eq!(
                (p.support(), moved.action, moved.tile),
                (91, action as u32, initial.tile)
            );
            p.windows(&[]);
            assert_eq!(p.support(), 0);
            let falling = step(&mut p, 50);
            assert_eq!(falling.action, 6);
            assert!(falling.y > moved.y);
            check_safe_fall(&mut p, moved.x);
        }
    }
}

#[test]
fn quiet_period_on_a_window_allows_invites_and_shows_without_moving_the_deadline() {
    let mut p = pet(61);
    let perch = PvWindow {
        id: 91,
        left: 100.,
        top: 400.,
        right: 800.,
        bottom: 600.,
    };
    p.windows(&[perch]);
    p.drag(330., perch.top - foot(96.));
    p.release_2d(0., 0.);
    let start = step(&mut p, 350);
    p.hover(true);
    assert_eq!(step(&mut p, 1_617).tile, 156);
    p.hover(false);
    let mut elapsed = 1_617;
    for show in SHOWS {
        assert!(p.gesture(show));
        p.advance(650);
        elapsed += 650;
    }
    while elapsed < 299_500 {
        let dt = 100.min(299_500 - elapsed);
        let f = step(&mut p, dt);
        assert_eq!((f.x, f.y, p.support()), (start.x, start.y, 91));
        assert!(!matches!(f.action, 3 | 18));
        elapsed += dt;
    }
    assert!(p.gesture(Action::Roll));
    let end = step(&mut p, 500);
    assert_eq!((end.action, end.x, end.y), (24, start.x, start.y));
    assert!((0..300).any(|_| matches!(step(&mut p, 100).action, 3 | 18)));
}
