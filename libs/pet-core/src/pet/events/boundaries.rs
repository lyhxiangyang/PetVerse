//! Contacts, hard deadlines and interruption at the public Pet inputs.
use super::*;

#[test]
fn same_tick_ledge_and_wall_use_continuous_order_before_rounding() {
    let wall: f64 = 0.7004;
    let d = 5.12 * wall;
    let x = 904. - 80. * d * (0.2 + 0.8 / (1. + (d / 4.25).powi(2)).sqrt());
    for grip in [false, true] {
        let mut v = minimal();
        skill(&mut v, "air.glide", 1);
        if grip {
            skill(&mut v, "edge.climb", 2);
        }
        add(
            &mut v,
            "air.wall_down",
            json!({"id":"impact","frames":[3],"ms":[90]}),
        );
        let pack = compile(&v);
        for dt in [-0.0002, 0., 0.0002] {
            let top = 218.08 + 176. * (wall + dt - 0.42) + 84.;
            let mut p = pet(pack.clone(), false);
            release(&mut p, x, 300., 640., -640.);
            p.advance(700);
            p.windows(&[PvWindow {
                left: 0.,
                right: 1000.,
                top,
                ..LEDGE
            }]);
            assert_eq!(event(&p), Glide);
            p.advance(1);
            if grip && dt > 0. {
                assert_eq!((event(&p), p.support()), (AirWallDown, 0));
                p.advance(90);
                assert_eq!(event(&p), Climb);
            } else {
                assert_eq!(
                    (event(&p), p.support()),
                    (LandCatchLedge, 7),
                    "grip {grip} dt {dt}"
                );
                assert!((p.frame().y + 84. - top).abs() < 1e-8);
            }
        }
    }
}

#[test]
fn permission_changes_before_a_grip_preserve_the_vertical_clock() {
    let pack = compile(&full());
    for chat in [true, false] {
        let mut p = pet(pack.clone(), false);
        release(&mut p, 804., 400., 640., -640.);
        p.advance(252);
        if chat {
            p.chat(true);
        } else {
            p.preferences(Preferences {
                paused: true,
                ..p.profile.prefs
            });
        }
        p.advance(1);
        assert_eq!(event(&p), AirWallUp);
        assert_eq!(
            (p.display().flags & (AIRBORNE | EDGE), p.frame().x),
            (AIRBORNE, 904.)
        );
        if chat {
            p.chat(false);
        } else {
            p.preferences(Preferences {
                paused: false,
                ..p.profile.prefs
            });
        }
        p.advance(67);
        assert_eq!(event(&p), AirApex);
        assert!((p.frame().y - 318.08).abs() < 1e-8);
        p.advance(150);
        assert_eq!(event(&p), Glide);
    }
}

#[test]
fn no_grip_or_reaction_on_cancel_invalid_velocity_or_reduced_release() {
    let pack = compile(&full());
    for i in 0..5 {
        let mut p = pet(pack.clone(), false);
        p.drag(5., 5.);
        match i {
            0 => p.cancel_drag(),
            1 => p.release_2d(f64::INFINITY, 0.),
            2 => p.release_2d(-640., f64::NAN),
            _ => {
                p.preferences(Preferences {
                    reduced: true,
                    ..p.profile.prefs
                });
                p.release_2d(640., -640.);
            }
        }
        p.release_2d(0., 0.);
        assert_eq!(event(&p), Fall);
        p.advance(167);
        assert_eq!(event(&p), if i < 3 { Glide } else { Fall });
        assert_eq!(p.frame().x, 5.);
        assert!(p.frame().y > 5.);
        if i == 4 {
            let f = p.frame();
            p.bounds(Bounds { left: -20., ..AREA });
            assert_eq!(p.frame().y, f.y);
        }
        while p.display().flags & AIRBORNE != 0 {
            let delay = p.frame().next_ms;
            assert!((1..=16).contains(&delay));
            p.advance(delay);
        }
        assert_eq!((event(&p), p.frame().y), (Land, 624.));
    }
}

#[test]
fn held_deadline_and_contact_cues_never_extend_the_mode_clock() {
    let mut v = full();
    for (i, (_, _, phase)) in SCENES.iter().enumerate() {
        if *phase != Land {
            let name = format!("response{i}");
            let clip = v["actions"]
                .as_array_mut()
                .unwrap()
                .iter_mut()
                .find(|a| a["id"] == name)
                .unwrap();
            clip["ms"] = json!([30, 1700]);
        }
    }
    v["transitions"] = json!({"path":[82,83],"poses":{"front":0},"turnIndices":[0,1]});
    let mut p = pet(compile(&v), false);
    p.drag(400., 624.);
    p.advance(1199);
    p.drag(450., 624.);
    p.advance(1);
    assert_eq!(event(&p), DragWait);
    p.advance(179);
    assert_eq!(p.frame().next_ms, 1);
    p.advance(1);
    assert_eq!(event(&p), Hold);
    assert_eq!(p.frame().next_ms, 0);
    p.advance(1500);
    assert_eq!(event(&p), Hold);

    release(&mut p, 5., 224., 0., 0.);
    p.advance(124);
    assert_eq!(event(&p), PlaceSide);
    p.advance(1);
    assert_eq!((event(&p), p.frame().x), (Peek, 0.));
    p.advance(1875);
    assert_eq!(event(&p), Climb);

    release(&mut p, 804., 400., 640., -640.);
    p.advance(253);
    assert_eq!(event(&p), AirWallUp);
    p.advance(199);
    assert_eq!(p.frame().next_ms, 1);
    p.advance(1);
    assert_eq!(event(&p), Climb);
    let y = p.frame().y;
    p.advance(1);
    assert!(p.frame().y > y);

    // Return to a left-facing start for a real mid-trip turn. The path
    // owns its 42 ms exit and the cue can replace only the next 80 ms.
    p.recover();
    release(&mut p, 50., 624., 0., 0.);
    p.advance(350);
    assert!(p.gesture(Walk));
    p.advance(626);
    assert_ne!(p.display().flags & TRANSITION, 0);
    p.advance(41);
    assert_eq!(event(&p), Walk);
    p.advance(1);
    assert_eq!(event(&p), TravelTurn);
    assert_eq!(p.display().flags & TRANSITION, 0);
    p.advance(80);
    assert_eq!(event(&p), Walk);
    p.advance(502);
    assert_eq!((event(&p), p.frame().x), (Front, 50.));
}

#[test]
fn windows_translate_or_adjust_once_and_revalidate_every_press() {
    let pack = compile(&full());
    let cover = |right| PvWindow {
        id: 8,
        top: 330.,
        right,
        ..LEDGE
    };
    let mut p = pet(pack.clone(), false);
    perch(&mut p);
    let stamp = p.input_stamp;
    p.windows(&[PvWindow {
        left: 200.,
        right: 1000.,
        ..LEDGE
    }]);
    assert_eq!((event(&p), p.frame().x), (Front, 500.));
    p.windows_during_press(&[cover(440.), LEDGE]);
    assert_eq!((event(&p), p.frame().x), (Front, 432.));
    assert_eq!(p.input_stamp, stamp);
    p.windows(&[cover(440.), LEDGE]);
    assert_eq!(event(&p), Front);
    p.windows(&[cover(472.), LEDGE]);
    assert_eq!(event(&p), LedgeAdjust);
    p.advance(60);
    p.windows(&[cover(504.), LEDGE]);
    assert_eq!((event(&p), p.frame().x), (Front, 496.));
    p.windows_during_press(&[]);
    assert_ne!(p.input_stamp, stamp);
    assert_eq!((event(&p), p.support()), (LedgeLost, 0));
    p.recover();
    perch(&mut p);
    p.bounds(Bounds { top: 300., ..AREA });
    assert_eq!((event(&p), p.support()), (Fall, 0));
    assert_eq!(p.frame().y, 300.);
}

#[test]
fn missing_hover_does_not_start_a_blank_greeting_or_consume_its_cooldown() {
    let mut v = minimal();
    invitation(&mut v);
    add(
        &mut v,
        "invite.timeout",
        json!({"id":"withdraw","frames":[4,5],"ms":[100,800]}),
    );
    let mut p = pet(compile(&v), false);
    p.hover(true);
    assert_eq!(p.frame().next_ms, 1200);
    p.advance(1199);
    p.hover(false);
    assert_eq!((event(&p), p.frame().next_ms, p.hover_after), (Front, 0, 0));
    p.hover(true);
    p.advance(1199);
    assert_eq!(event(&p), Front);
    p.advance(1);
    assert_eq!((event(&p), p.hover_after), (Offer, 0));
    p.hover(false);
    p.advance(249);
    assert_eq!(p.accepting(), None);
    assert_eq!(p.frame().next_ms, 1);
    p.advance(1);
    let first = p.accepting().unwrap();
    p.advance(1099);
    assert_eq!(
        p.display().flags & (CAN_ACCEPT | TAPPABLE),
        CAN_ACCEPT | TAPPABLE
    );
    p.advance(1);
    assert_eq!(p.commit(Touch::Accept(first)), None);
    p.advance(250);
    assert_eq!(event(&p), InviteTimeout);
    p.advance(599);
    assert_eq!(p.frame().next_ms, 1);
    p.advance(1);
    assert_eq!(event(&p), Front);
    p.hover(true);
    assert_eq!(p.frame().next_ms, 0);
    p.hover(false);

    assert!(p.perform(0));
    p.advance(250);
    assert_eq!(p.commit(Touch::Accept(first)), None);
    let hit = Touch::Accept(p.accepting().unwrap());
    let commit = p.commit(hit).unwrap();
    assert_eq!(
        (commit.effect, commit.reward),
        (Fx::None, Some(RewardKind::Play))
    );
    assert_eq!(p.commit(hit), None);
    p.advance(199);
    assert_eq!((event(&p), p.frame().tile), (Hit, 16));
    p.advance(1);
    assert_eq!(event(&p), Front);

    // Interrupt just before timeout. No postponed withdrawal or new offer.
    assert!(p.perform(0));
    p.advance(1599);
    p.drag(100., 200.);
    p.advance(1600);
    assert_eq!(event(&p), Hold);
    p.recover();
    p.preferences(Preferences {
        reduced: true,
        ..p.profile.prefs
    });
    assert!(p.perform(0));
    p.advance(2799);
    let hit = Touch::Accept(p.accepting().unwrap());
    assert!(p.commit(hit).is_some());
    p.advance(499);
    assert_eq!(event(&p), Hit);
    p.advance(1);
    assert_eq!(event(&p), Front);
}

#[test]
fn stale_reactions_cannot_resume_after_interruption_or_sleep() {
    let pack = compile(&full());
    for (_, target, _) in SCENES {
        let mut p = pet(pack.clone(), target == LandEntry);
        trigger(&mut p, target, Clock::Wake);
        let before = p.display();
        assert_eq!(before.event, target.code());
        p.set_silent(true);
        let silent = p.display();
        assert_ne!(silent.input_stamp, before.input_stamp);
        assert_eq!(
            (silent.flags, silent.zone_set, silent.base.next_ms),
            (0, 0, 0)
        );
        p.advance(120_000);
        p.drag(10., 5.);
        assert_eq!(silent, p.display());
        p.set_silent(false);
        if !matches!(p.mode, super::super::Mode::Land(_)) {
            assert_ne!(event(&p), target, "{target:?}");
        }
        p.recover();
        p.advance(2000);
        assert_eq!(event(&p), Front);
    }
}

#[test]
fn single_reunion_without_substitution_needs_no_random_draw() {
    for name in ["reunion.calm", "reunion.play"] {
        let mut v = minimal();
        add(
            &mut v,
            name,
            json!({"id":"returning","frames":[1,2],"ms":[100,100]}),
        );
        let mut p = pet(compile(&v), false);
        let rng = p.record().rng_state;
        p.queue_reunion();
        assert_eq!(p.frame().next_ms, 750);
        p.advance(749);
        assert_eq!(event(&p), Front);
        p.advance(1);
        assert_eq!(event(&p), Event::parse(name).unwrap());
        assert_eq!(p.record().rng_state, rng);
        p.advance(200);
        assert_eq!(event(&p), Front);

        add(
            &mut v,
            "hover.greet",
            json!({"id":"hello","frames":[3,4],"ms":[500,500]}),
        );
        let mut p = pet(compile(&v), false);
        p.queue_reunion();
        p.advance(550);
        p.hover(true);
        p.advance(200);
        assert_eq!(event(&p), Hover);
        assert_eq!(p.reunion_at, None);
        assert_eq!(p.record().rng_state, rng);
    }
}

#[test]
fn moving_displays_or_resizing_invalidates_the_visit_and_its_offer() {
    let mut v = full();
    add(
        &mut v,
        "hover.greet",
        json!({"id":"hello","frames":[3,4],"ms":[500,500]}),
    );
    let pack = compile(&v);
    for ms in [199, 1199, 1450, 2799] {
        for resize in [true, false] {
            let mut p = pet(pack.clone(), false);
            p.hover(true);
            p.advance(ms);
            let prior = p.input_stamp;
            if resize {
                p.preferences(Preferences {
                    size: 104,
                    ..p.profile.prefs
                });
            } else {
                p.bounds(Bounds {
                    left: -200.,
                    ..AREA
                });
            }
            assert_ne!(p.input_stamp, prior);
            assert_eq!(event(&p), Front);
            assert_eq!(
                p.display().flags & (HOVER_PENDING | HOVER_GREETING | INVITING | CAN_ACCEPT),
                0
            );
            p.advance(2800 - ms);
            assert_eq!(event(&p), Front);
            assert_eq!(p.accepting(), None);
        }
    }
}
