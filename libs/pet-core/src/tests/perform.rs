//! Public action indices and clock boundaries, independent of host menus.
use super::{
    command,
    motion::{AREA, NOW, Replay, event, pet, step},
};
use crate::{
    action::Event,
    api,
    flags::{CAN_ACCEPT, TRANSITION},
    life::pv_life_sync,
    pet::Pet,
    store::Preferences,
    tests::{TestPack, identity},
    windows::{PvWindow, foot},
    with_session,
};

// Starmoon's six public menu indices and corresponding clip + 1 diagnostics.
const SHOWS: [(usize, u32); 6] = [(0, 20), (1, 22), (2, 23), (3, 24), (4, 25), (5, 26)];

#[test]
fn both_high_fives_require_a_displayed_open_window_and_a_live_ticket() {
    use crate::pack::{BUNDLED, QINGYA};
    for (data, open, close, end, hit) in [
        (BUNDLED, 417, 3300, 3717, 500),
        (QINGYA, 360, 3360, 3360, 690),
    ] {
        let h = Replay::with_pack(&TestPack::new(data));
        h.command(13);
        h.command(14);
        assert_eq!(h.step(1200).event, Event::Offer.code());
        let early = h.step(open - 1);
        assert_eq!(h.intent(&early, 2), 0);
        let raised = h.step(1);
        assert_ne!(raised.flags & CAN_ACCEPT, 0);
        assert_eq!(h.intent(&early, 2), 0);
        let last = h.step(close - open - 1);
        assert_ne!(last.flags & CAN_ACCEPT, 0);
        let expired = h.intent(&last, 2);
        let closed = h.step(1);
        assert_eq!(closed.flags & CAN_ACCEPT, 0);
        assert_eq!(h.commit(expired), api::REJECTED);
        assert_eq!(h.intent(&closed, 2), 0);
        assert_eq!(h.step(end - close).event, Event::InviteTimeout.code());
        h.perform(0);
        let second = h.step(open);
        let stale = h.probe(&second, 0.5, 0.5);
        h.command(13);
        h.perform(0);
        let third = h.step(open);
        assert_ne!(second.input_stamp, third.input_stamp);
        assert_eq!(h.commit(stale), api::REJECTED);
        assert_eq!(h.intent(&second, 2), 0);
        assert_eq!(h.life().play_habit, 0);
        assert_eq!(h.commit(h.intent(&third, 2)), 0);
        assert_eq!(h.step(hit - 1).event, Event::Hit.code());
        assert_eq!(h.step(1).event, Event::Front.code());
        assert_eq!(h.life().play_habit, 1);
    }
}

fn check_safe_fall(p: &mut Pet, x: f64) {
    for _ in 0..3_000 {
        let f = step(p, 1);
        assert_eq!(f.x, x);
        if f.action == 58 {
            assert_eq!(f.y, AREA.floor(f.size));
            assert_eq!(step(p, 349).action, 58);
            assert_eq!(step(p, 1).action, 15);
            return;
        }
        assert!(matches!(f.action, 6 | 7 | 32 | 60));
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
        assert!(p.perform(0));
    }
    let mut due = 0;
    let mut last = 0;
    let mut tile = 0;
    for t in 0..3_717 {
        let f = step(&mut regular, u32::from(t > 0));
        let expected = match t {
            0..417 => 135 + t * 12 / 1_000,
            417..3_300 => 140,
            _ => 139 - (t - 3_300) * 12 / 1_000,
        };
        assert_eq!((f.action, f.tile), (20, expected), "{t}ms");
        assert_eq!(event(&regular), Event::Offer);
        assert_eq!(
            regular.display().flags & CAN_ACCEPT != 0,
            (417..3300).contains(&t)
        );
        assert_eq!(
            (f.x, f.y, f.facing_left),
            (start.x, start.y, start.facing_left)
        );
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
    assert_eq!((end.action, end.x, end.y), (64, start.x, start.y));
    for (t, tile) in [(144, 100), (1, 95), (304, 95), (1, 95)] {
        let f = step(&mut regular, t);
        assert_eq!(step(&mut scheduled, t), f);
        assert_eq!((f.tile, f.x, f.y), (tile, start.x, start.y));
    }
    assert_eq!(regular.frame().action, 15);
    assert_eq!(regular.profile, profile);
    assert!(regular.reward_due());
}

#[test]
fn single_click_only_hits_a_raised_paw_and_never_restarts_feedback() {
    for ms in [0, 416, 417, 500, 1_800, 3_299, 3_300, 3_716, 3_717] {
        let h = Replay::local();
        h.command(13);
        h.perform(0);
        let initial = h.life().mood;
        let shown = h.step(ms);
        let ticket = h.probe(&shown, 0.5, 0.22);
        if !(417..3_300).contains(&ms) {
            assert_eq!(h.intent(&shown, 2), 0);
            assert_eq!(h.commit(ticket), 1);
            let pat = h.step(0);
            assert_eq!(
                (pat.event, pat.base.action),
                (Event::Pat.code(), 4),
                "{ms}ms"
            );
            rewards(&h, initial, 1, 0);
            continue;
        }
        assert_eq!(h.commit(ticket), 0);
        for age in 0..500 {
            let f = h.step(u32::from(age != 0));
            assert_eq!((f.base.action, f.base.tile), (21, 141 + age * 12 / 1_000));
            assert_eq!(f.event, Event::Hit.code());
            assert_eq!(h.probe(&f, 0.5, 0.22), 0);
            assert_eq!(h.intent(&f, 2), 0);
        }
        assert_eq!(h.step(1).base.action, 15);
        rewards(&h, initial, 0, 1);
    }
}

#[test]
fn delayed_pat_does_not_become_a_high_five_at_the_opening_boundary() {
    let h = Replay::local();
    h.command(13);
    h.perform(0);
    let early = h.step(416);
    let pat = h.probe(&early, 0.5, 0.5);
    let raised = h.step(1);
    assert_ne!(raised.flags & CAN_ACCEPT, 0);
    assert_eq!(early.input_stamp, raised.input_stamp);
    assert_eq!(h.probe(&early, 0.5, 0.5), 0);
    assert_eq!(h.intent(&early, 1), 0);
    assert_eq!(h.commit(pat), 1);
    assert_eq!(h.step(0).event, Event::Pat.code());
    rewards(&h, early.base.mood, 1, 0);
}

// Check the committed row as well as the current in-memory counters.
fn rewards(h: &Replay, initial_mood: u32, calm: u32, play: u32) {
    let life = h.life();
    let mood = initial_mood + 5 * (calm + play);
    assert_eq!(
        (life.mood, life.calm_habit, life.play_habit),
        (mood, calm, play)
    );
    let saved = with_session(h.0, None, |s| s.store.load_with_life().unwrap()).unwrap();
    assert_eq!(
        (saved.0.mood, saved.0.habit, saved.1.play_habit),
        (mood, calm + play, play)
    );
}

#[test]
fn only_one_reward_is_saved_and_high_fives_share_the_pat_cooldown() {
    let h = Replay::local();
    h.command(13);
    let mood = h.life().mood;
    h.perform(0);
    h.step(3_717);
    rewards(&h, mood, 0, 0);
    for (wait, expected) in [(500, 1), (3_500, 1), (4_000 - 250, 2)] {
        h.perform(0);
        let offered = h.step(500);
        assert_ne!(offered.flags & CAN_ACCEPT, 0);
        let ticket = h.probe(&offered, 0.5, 0.5);
        assert_eq!(h.commit(ticket), 0);
        assert!(h.commit(ticket) < 0);
        let hit = h.step(0);
        assert_eq!((hit.event, hit.base.tile), (Event::Hit.code(), 141));
        assert_eq!(h.probe(&hit, 0.5, 0.5), 0);
        rewards(&h, mood, 0, expected);
        h.step(wait);
    }
    // The same point hits the face when resting. Spend the last 250 ms
    // of the four-second wait settling into the front pose before probing.
    h.command(3);
    let front = h.step(250);
    assert_eq!(front.event, Event::Front.code());
    assert_eq!(front.flags & TRANSITION, 0);
    assert_ne!(front.zone_set, 0);
    assert_eq!(h.life().reward_left_ms, 1_000);
    let pat = h.probe(&front, 0.32, 0.72);
    assert_eq!(h.commit(pat), 1);
    assert_eq!(h.step(0).event, Event::Pat.code());
    rewards(&h, mood, 0, 2);
}

#[test]
fn touch_zones_share_one_reward_with_pats_and_do_not_answer_a_later_invitation() {
    let h = Replay::local();
    h.command(13);
    let mood = h.life().mood;
    let pending = h.probe(&h.step(0), 0.50, 0.42);
    h.perform(0);
    for dt in [416, 1, 2_882] {
        let invitation = h.step(dt);
        assert_eq!(invitation.event, Event::Offer.code());
        for code in [1, 21, 22, 23, 24, 25, 26, 28, 29, 30, 31] {
            assert_eq!(command(h.0, code), -1);
            assert_eq!(h.step(0), invitation);
        }
    }
    assert!(h.commit(pending) < 0);
    rewards(&h, mood, 0, 0);
    assert_eq!(h.commit(h.probe(&h.step(0), 0.5, 0.5)), 0);
    assert_eq!(h.step(0).base.tile, 141);
    h.step(500);
    for (u, v, action, duration, effect) in [
        (0.50, 0.42, 26, 1_000, 2),
        (0.50, 0.66, 24, 1_500, 0),
        (0.24, 0.56, 25, 1_000, 0),
        (0.32, 0.88, 2, 400, 0),
    ] {
        assert_eq!(h.commit(h.probe(&h.step(0), u, v)), effect);
        let part = h.step(0);
        assert_eq!((part.event, part.base.action), (Event::Part.code(), action));
        assert_eq!(h.step(duration - 1).base.action, action);
        assert_eq!(h.step(1).event, Event::Front.code());
        rewards(&h, mood, 0, 1);
    }
    let front = h.step(599);
    assert_eq!(h.life().reward_left_ms, 1);
    let pat = h.probe(&front, 0.32, 0.72);
    let face = h.probe(&front, 0.50, 0.42);
    assert_eq!(h.probe(&front, 0.32, 0.88), 0);
    assert_eq!(h.commit(pat), 1);
    rewards(&h, mood, 0, 1);
    h.step(1);
    assert_eq!(h.commit(face), 2);
    assert_eq!(h.step(0).event, Event::Part.code());
    rewards(&h, mood, 1, 1);
}

#[test]
fn chat_uses_the_normal_pat_and_drag_or_air_reject_delayed_zone_clicks() {
    let h = Replay::local();
    let mood = h.life().mood;
    for mode in [
        Event::Hold,
        Event::Fall,
        Event::Hang,
        Event::Peek,
        Event::Climb,
    ] {
        h.command(13);
        let stale = h.probe(&h.step(0), 0.5, 0.42);
        match mode {
            Event::Hold => h.drag(400., 150.),
            Event::Fall => h.release(400., 150., 0., 0.),
            Event::Hang => h.release(0., 0., 0., 0.),
            _ => {
                h.release(0., 150., 0., 0.);
                if mode == Event::Climb {
                    h.step(2_000);
                }
            }
        }
        if matches!(mode, Event::Peek | Event::Hang) {
            assert_eq!(
                h.step(0).event,
                if mode == Event::Hang {
                    Event::PlaceTop
                } else {
                    Event::PlaceSide
                }
                .code()
            );
            h.step(125);
        }
        let before = h.step(0);
        assert_eq!(before.event, mode.code());
        assert!(h.commit(stale) < 0);
        for (u, v) in [(0.50, 0.42), (0.50, 0.66), (0.24, 0.56), (0.32, 0.88)] {
            assert_eq!(h.probe(&before, u, v), 0);
            assert_eq!(h.step(0), before);
        }
        rewards(&h, mood, 0, 0);
    }
    h.command(13);
    h.command(11);
    assert_eq!(h.step(0).event, Event::ChatOpen.code());
    h.step(740);
    for (u, v) in [(0.50, 0.42), (0.50, 0.66), (0.24, 0.56), (0.32, 0.88)] {
        let front = h.step(0);
        assert_eq!(h.probe(&front, u, v), 0);
        assert_eq!(h.step(0), front);
        assert_eq!(h.commit(h.probe(&front, 0.32, 0.72)), 1);
        assert_eq!(h.step(0).event, Event::Pat.code());
        assert_eq!(h.step(700).base.next_ms, 0);
    }
    rewards(&h, mood, 1, 0);
}

#[test]
fn long_hover_requires_uninterrupted_contact_until_the_invitation() {
    for leave in [200, 500, 999, 1_000, 1_199, 1_200, 1_617] {
        let mut p = pet(53);
        p.hover(true);
        assert_eq!(p.frame().action, 15);
        p.advance(leave);
        p.hover(false);
        p.hover(true); // an immediate re-entry cannot restore a cancelled dwell
        let f = step(&mut p, 1_617 - leave);
        if leave < 1_200 {
            assert_eq!(f.action, 15);
        } else {
            assert_eq!((f.action, f.tile), (20, 140));
            p.hover(false);
            assert!(p.pat());
            assert_eq!(p.frame().tile, 141);
        }
    }
}

#[test]
fn automatic_invites_need_both_a_new_enter_and_a_long_cooldown() {
    for gap in [44_999, 45_000] {
        let mut p = pet(54);
        p.hover(true);
        assert_eq!(step(&mut p, 1_200).tile, 135);
        for i in 1..=(gap / 100) {
            p.hover(true);
            assert_eq!(step(&mut p, 100).action == 20, i * 100 < 3_717);
        }
        p.advance(gap % 100);
        p.recover();
        p.hover(false);
        p.hover(true);
        assert_eq!(p.frame().action, 15);
        assert_eq!(
            step(&mut p, 1_200).action,
            if gap == 45_000 { 20 } else { 15 }
        );
    }
    let mut p = pet(55);
    p.hover(true);
    p.advance(5_000);
    for _ in 0..1_200 {
        p.hover(true);
        assert!(!matches!(step(&mut p, 100).action, 17 | 20));
    }
}

#[test]
fn menu_switches_win_over_hover_and_the_pending_invitation() {
    for age in [0, 1_000, 1_199, 1_200, 1_800, 4_599] {
        let mut p = pet(56);
        let start = p.frame();
        p.hover(true);
        p.advance(age);
        p.hover(false);
        for (index, action) in SHOWS.into_iter().cycle().take(12) {
            assert!(p.perform(index));
            p.hover(true);
            p.hover(false);
            for _ in 0..3 {
                p.advance(60);
                let f = p.frame();
                assert_eq!((f.action, f.x, f.y), (action, start.x, start.y));
            }
        }
        assert_eq!(step(&mut p, 1_020).action, 15);
    }
}

#[test]
fn hover_can_interrupt_each_automatic_activity_but_not_the_equivalent_menu_command() {
    let mut p = pet(57);
    let mut seen = std::collections::HashSet::new();
    for _ in 0..4 * 30 {
        p.recover();
        let f = step(&mut p, 3_000);
        let current = event(&p);
        assert!(p.pack.activities.iter().any(|it| it.event == current));
        seen.insert(current);
        p.hover(true);
        assert_eq!(
            step(&mut p, 200).action,
            17,
            "could not interrupt {}",
            f.action
        );
        p.hover(false);
        p.advance(3_000);
    }
    assert_eq!(seen.len(), p.pack.activities.len());
    for (index, action) in SHOWS {
        let mut p = pet(57);
        p.perform(index);
        p.hover(true);
        assert_eq!(p.frame().action, action);
    }
}

#[test]
fn paused_or_reduced_menu_plays_once_then_returns_to_sleep() {
    for (paused, reduced) in [(true, false), (false, true), (true, true)] {
        for (index, action) in SHOWS {
            let mut p = pet(58);
            p.preferences(Preferences {
                paused,
                reduced,
                size: 104,
            });
            let before = p.profile.clone();
            assert!(p.perform(index));
            let mut f = p.frame();
            let mut elapsed = 0;
            while f.action == action {
                assert!((1..=250).contains(&f.next_ms));
                assert_eq!((f.paused, f.reduced), (paused.into(), reduced.into()));
                if reduced {
                    assert_eq!(f.tile, [140, 153, 165, 177, 189, 201][index]);
                }
                p.hover(true);
                elapsed += f.next_ms;
                assert!(elapsed <= 3_717);
                f = step(&mut p, f.next_ms);
            }
            assert_eq!(
                elapsed,
                match action {
                    20 if reduced => 2_800,
                    20 => 3_717,
                    22..=24 => 1_500,
                    _ => 1_000,
                }
            );
            if action == 20 {
                assert_eq!(f.action, 64);
                f = step(&mut p, 450);
            }
            assert_eq!((f.action, f.next_ms), (15, 0));
            p.hover(false);
            p.hover(true);
            assert_eq!(step(&mut p, u32::MAX), f);
            assert_eq!(p.profile, before);
            if reduced && action == 20 {
                p.perform(index);
                assert!(p.pat());
                assert_eq!(step(&mut p, 499).tile, 140);
                assert_eq!(step(&mut p, 1), f);
            }
        }
    }
}

#[test]
fn chat_drag_recovery_and_preference_changes_cancel_pending_or_active_performances() {
    for (index, action, age) in SHOWS.into_iter().map(|(i, a)| (i, a, 500)).chain([
        (0, 17, 1_050),
        (0, 20, 3_400),
        (0, 20, 100),
    ]) {
        for command in [5, 9, 11, 13, 0] {
            let mut p = pet(59);
            if action == 17 {
                p.hover(true);
            } else {
                p.perform(index);
            }
            p.advance(age);
            if action == 20 && age == 500 {
                assert!(p.pat());
                assert_eq!(p.frame().tile, 141);
            }
            match command {
                0 => {
                    p.drag(400., 300.);
                    for (show, _) in SHOWS {
                        assert!(!p.perform(show));
                    }
                    assert_eq!(step(&mut p, 5_000).action, 5);
                    p.release_2d(0., 0.);
                    assert_eq!(step(&mut p, 10).action, 6);
                    for (show, _) in SHOWS {
                        assert!(!p.perform(show));
                    }
                    check_safe_fall(&mut p, 400.);
                    continue;
                }
                13 => p.recover(),
                11 => {
                    p.chat(true);
                    assert_eq!(event(&p), Event::ChatOpen);
                    p.advance(740);
                    for (show, _) in SHOWS {
                        assert!(!p.perform(show));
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
        for (index, action) in SHOWS {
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
            assert!(p.perform(index));
            let initial = step(&mut p, 600);
            perch.left += 60.;
            perch.right += 60.;
            perch.top -= 20.;
            p.windows(&[perch]);
            let moved = p.frame();
            assert_eq!((moved.x, moved.y), (initial.x + 60., initial.y - 20.));
            assert_eq!(
                (p.support(), moved.action, moved.tile),
                (91, action, initial.tile)
            );
            p.windows(&[]);
            assert_eq!(p.support(), 0);
            let falling = step(&mut p, 50);
            assert_eq!(event(&p), Event::LedgeLost);
            assert_eq!(falling.action, 32);
            assert!(falling.y > moved.y);
            assert_eq!(step(&mut p, 117).action, 7);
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
    assert_eq!(step(&mut p, 1_617).tile, 140);
    p.hover(false);
    let mut elapsed = 1_617;
    for (show, _) in SHOWS {
        assert!(p.perform(show));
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
    assert!(p.perform(3));
    let end = step(&mut p, 500);
    assert_eq!((end.action, end.x, end.y), (24, start.x, start.y));
    assert!((0..300).any(|_| matches!(step(&mut p, 100).action, 3 | 18)));
}

#[test]
fn a_recreated_invitation_rejects_both_kinds_of_stale_press_after_switching_back() {
    let h = Replay::local();
    let pack = TestPack::new(crate::pack::BUNDLED);
    let a = identity(h.0);
    let mood = h.life().mood;
    let offer = || {
        h.bounds();
        h.command(13);
        h.perform(0);
        let f = h.step(417);
        assert_eq!((f.event, f.base.tile), (Event::Offer.code(), 140));
        assert_ne!(f.flags & CAN_ACCEPT, 0);
        f
    };
    let first = offer();
    let old_press = h.probe(&first, 0.5, 0.5);
    let old_intent = h.intent(&first, 2);
    assert_ne!(old_press, old_intent);
    unsafe {
        assert_eq!(api::pv_adopt_new(h.0, a.epoch, pack.0, c"合成".as_ptr()), 0);
    }
    let b = identity(h.0);
    assert!(b.pack_id == a.pack_id && b.instance_id != a.instance_id && a.epoch != b.epoch);
    let second = offer();
    assert_eq!(second.base, first.base);
    assert_ne!(second.input_stamp, first.input_stamp);
    assert_eq!(h.probe(&first, 0.5, 0.5), 0);
    assert_eq!(h.intent(&first, 2), 0);
    let other_press = h.probe(&second, 0.5, 0.5);
    assert_ne!(other_press, 0);
    unsafe {
        assert_eq!(pv_life_sync(h.0, NOW + 35 * 60_000, 0, 0), 0);
        assert_eq!(
            api::pv_select_instance(h.0, b.epoch, pack.0, a.instance_id.as_ptr().cast()),
            0
        );
    }
    let current = identity(h.0);
    assert!(current.instance_id == a.instance_id && current.pack_id == a.pack_id);
    assert!(current.epoch > b.epoch);
    assert_eq!(h.life().flags & 3, 0);
    let third = offer();
    for (old, epoch) in [(first, a.epoch), (second, b.epoch)] {
        assert_eq!(third.base, old.base);
        assert_ne!(third.input_stamp, old.input_stamp);
        assert_eq!(h.probe(&old, 0.5, 0.5), 0);
        assert_eq!(h.intent(&old, 2), 0);
        unsafe {
            assert_eq!(crate::pv_command(h.0, epoch, 11), api::STALE);
            assert_eq!(api::pv_perform(h.0, epoch, 1), api::STALE);
        }
    }
    for ticket in [old_press, old_intent, other_press] {
        assert_eq!(h.commit(ticket), api::REJECTED);
        assert_eq!(h.step(0), third);
    }
    rewards(&h, mood, 0, 0);
    assert_eq!(h.commit(h.intent(&third, 2)), 0);
    assert_eq!(h.step(0).event, Event::Hit.code());
    rewards(&h, mood, 0, 1);
}

#[test]
fn menu_motion_and_reused_clips_do_not_authorize_a_direct_reward() {
    let h = Replay::local();
    h.command(13);
    let start = h.step(0);
    let mood = h.life().mood;
    for event in Event::ALL {
        assert_eq!(command(h.0, event.code()), api::INVALID);
        assert_eq!(h.step(0), start);
    }
    assert_eq!(h.intent(&start, 2), 0);
    assert_eq!(h.commit(h.intent(&start, 1)), 0);
    assert_eq!(h.step(0).event, Event::Pat.code());
    h.step(700);
    for index in 1..6 {
        h.perform(index);
        let f = h.step(0);
        assert_eq!(f.event, Event::Manual.code());
        assert_eq!(f.flags & CAN_ACCEPT, 0);
        assert_eq!(h.intent(&f, 2), 0);
        h.step(1_500);
    }
    rewards(&h, mood, 0, 0);
    assert_eq!(h.life().reward_left_ms, 0);
    // Same sneeze as the final menu item, now with a real face press.
    h.command(13);
    let face = h.probe(&h.step(0), 0.5, 0.42);
    assert_eq!(h.commit(face), 2);
    let part = h.step(0);
    assert_eq!((part.event, part.base.action), (Event::Part.code(), 26));
    rewards(&h, mood, 1, 0);
}
