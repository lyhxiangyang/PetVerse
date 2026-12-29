//! One compiled scene per event and route. No direct event injection. The
//! expected wire codes, visible cells and contact times come from the public
//! contract and the geometry below, independently of the engine's tables.
use super::Replay;
use crate::{
    action::{
        Capability,
        Event::{self, *},
    },
    api::pv_pack_capability,
    flags::*,
    tests::{GRID_A, TestPack},
    windows::PvWindow,
};
use serde_json::{Value, json};

// The final column is the underlying event with no specific response.
// Landing causes survive even when the only available art is generic land.
const CASES: [(&str, Event, Event); 28] = [
    ("drag.catch", DragCatch, Hold),
    ("drag.unhook", DragUnhook, Hold),
    ("drag.lift", DragLift, Hold),
    ("drag.wait", DragWait, Hold),
    ("place.side", PlaceSide, Fall),
    ("place.top", PlaceTop, Fall),
    ("throw.up", ThrowUp, Rise),
    ("throw.level", ThrowLevel, Fall),
    ("throw.down", ThrowDown, Fall),
    ("air.apex", AirApex, Fall),
    ("air.ceiling", AirCeiling, Fall),
    ("air.wall_up", AirWallUp, Rise),
    ("air.wall_down", AirWallDown, Fall),
    ("edge.hang_drop", HangDrop, Fall),
    ("land.entry", LandEntry, LandEntry),
    ("land.place_ledge", LandPlaceLedge, LandPlaceLedge),
    ("land.catch_ledge", LandCatchLedge, LandCatchLedge),
    ("land.climb", LandClimb, LandClimb),
    ("land.hard", LandHard, LandHard),
    ("land.glide", LandGlide, LandGlide),
    ("land.soft", LandSoft, LandSoft),
    ("land.throw", LandThrow, LandThrow),
    ("ledge.lost", LedgeLost, Fall),
    ("ledge.blocked", LedgeBlocked, Fall),
    ("ledge.adjust", LedgeAdjust, Front),
    ("travel.turn", TravelTurn, Walk),
    ("chat.open", ChatOpen, Front),
    ("invite.timeout", InviteTimeout, Front),
];

const LEDGE: PvWindow = PvWindow {
    id: 7,
    left: 100.,
    top: 360.,
    right: 900.,
    bottom: 600.,
};

fn minimal() -> Value {
    let mut v: Value = serde_json::from_slice(GRID_A).unwrap();
    for key in ["manual", "zones", "reactions", "defaults"] {
        v.as_object_mut().unwrap().remove(key);
    }
    v["actions"] = json!([{"id":"base","frames":[0],"fps":1,"loop":true}]);
    v["events"] = json!({"pose.base":"base"});
    v
}

fn scene(name: &str, event: Event, landing: bool) -> Value {
    let mut v = minimal();
    // Use distinct first AND second cells. Both sequences are present even
    // in the no-binding control, so merely declaring clips cannot enable them.
    let beat = if landing { 175 } else { 30 };
    let actions = v["actions"].as_array_mut().unwrap();
    actions.push(json!({"id":"ground","frames":[5],"ms":[350]}));
    actions.push(json!({"id":"direct","frames":[4,1],"ms":[beat,beat]}));
    actions.push(json!({"id":"substitute","frames":[3,2],"ms":[beat,beat]}));
    v["events"]["land"] = json!("ground");
    let parents: &[&str] = match event {
        DragUnhook | HangDrop => &["edge.hang"],
        AirWallUp | LandGlide => &["air.glide"],
        LandClimb => &["edge.peek", "edge.climb"],
        TravelTurn => &["travel.walk"],
        _ => &[],
    };
    for &parent in parents {
        v["actions"]
            .as_array_mut()
            .unwrap()
            .push(json!({"id":parent,"frames":[5],"fps":4,"loop":true}));
        v["events"][parent] = json!(parent);
    }
    if event == InviteTimeout {
        v["actions"].as_array_mut().unwrap().extend([
            json!({"id":"offer","frames":[1,5,1],"ms":[250,1100,250],"acceptWindowMs":[250,1350]}),
            json!({"id":"hit","frames":[2],"ms":[500]}),
        ]);
        v["events"]["invite.offer"] = json!("offer");
        v["events"]["invite.hit"] = json!("hit");
    }
    assert_eq!(Event::parse(name), Some(event));
    v
}

fn perch(h: &Replay) {
    h.windows(&[LEDGE]);
    h.release(400., 276., 0., 0.);
    assert_eq!(h.support(), LEDGE.id);
    assert_eq!(h.step(350).event, Front.code());
}

// End on the very first millisecond of the requested fact. For timed
// contacts the preceding millisecond must still have the original meaning.
fn trigger(h: &Replay, event: Event) {
    let boundary = |ms: u32, prior: Event| {
        assert_eq!(h.step(ms - 1).event, prior.code(), "early {event:?}");
        h.step(1);
    };
    if event == LandEntry {
        boundary(245, Fall); // 0.6 body = 48 pt
        return;
    }
    h.command(13); // Recover, skipping adoption's entrance.
    match event {
        DragCatch => {
            h.release(400., 224., 0., 0.);
            assert_eq!(h.step(100).event, Fall.code());
            h.drag(400., 232.);
        }
        DragUnhook => {
            h.release(400., 5., 0., 0.);
            assert_eq!(h.step(125).event, Hang.code());
            h.drag(400., 120.);
        }
        DragLift => {
            perch(h);
            h.drag(400., 260.);
        }
        DragWait => {
            h.drag(400., 100.);
            assert_eq!(h.step(800).event, Hold.code());
            h.drag(410., 120.);
            boundary(400, Hold);
        }
        PlaceSide => h.release(5., 224., 0., 0.),
        PlaceTop => h.release(5., 10., 0., 0.),
        ThrowUp => h.release(400., 624., 0., -640.),
        ThrowLevel => h.release(400., 224., 640., 0.),
        ThrowDown => h.release(400., 224., 0., 640.),
        AirApex => {
            h.release(400., 624., 0., -640.);
            boundary(320, Rise);
            assert!((h.step(0).base.y - 542.08).abs() < 1e-9);
        }
        AirCeiling => {
            h.release(400., 8., 0., -640.);
            boundary(100, Rise);
            assert_eq!(h.step(0).base.y, 0.);
        }
        AirWallUp => {
            h.release(804., 400., 640., -640.);
            boundary(253, Rise);
            assert_eq!(h.step(0).base.x, 904.);
        }
        AirWallDown => {
            h.release(872., 600., 640., 0.);
            boundary(79, Fall);
            assert_eq!(h.step(0).base.x, 904.);
        }
        HangDrop => {
            h.release(400., 10., 0., 0.);
            boundary(4000, Hang);
        }
        LandPlaceLedge => {
            h.windows(&[LEDGE]);
            h.release(400., 284., 0., 0.);
        }
        LandCatchLedge => {
            h.windows(&[LEDGE]);
            h.release(400., 100., 0., 0.);
            boundary(470, Fall);
        }
        LandClimb => {
            h.release(5., 584., 0., 0.);
            assert_eq!(h.step(2_000).event, Climb.code());
            boundary(420, Climb);
        }
        LandHard => {
            h.release(400., 574., 0., 0.);
            boundary(250, Fall); // Exactly 5 bodies/s at contact.
        }
        LandGlide => {
            h.release(400., 224., 0., 0.);
            boundary(2135, Glide);
        }
        LandSoft => h.release(400., 624., 0., 0.),
        LandThrow => {
            h.release(400., 624., 0., -240.);
            boundary(300, Fall);
        }
        LedgeLost | LedgeBlocked | LedgeAdjust => {
            perch(h);
            match event {
                LedgeLost => h.windows(&[]),
                LedgeBlocked => h.windows(&[PvWindow {
                    right: 179.,
                    ..LEDGE
                }]),
                _ => {
                    let cover = PvWindow {
                        id: 8,
                        top: 300.,
                        right: 440.,
                        ..LEDGE
                    };
                    h.windows(&[cover, LEDGE]);
                    assert_eq!(h.step(0).base.x, 432.);
                }
            }
        }
        TravelTurn => {
            h.release(50., 624., 0., 0.);
            h.step(350);
            h.command(2);
            let edge = h.step(625);
            assert_eq!((edge.event, edge.base.x), (Walk.code(), 0.));
            let turned = h.step(1);
            assert!((turned.base.x - 0.08).abs() < 1e-9);
        }
        ChatOpen => h.command(11),
        InviteTimeout => {
            h.perform(0);
            for (dt, can_accept) in [
                (249, false),
                (1, true),
                (1099, true),
                (1, false),
                (249, false),
            ] {
                let f = h.step(dt);
                assert_eq!(f.event, Offer.code());
                assert_eq!(f.flags & CAN_ACCEPT != 0, can_accept);
            }
            h.step(1);
        }
        _ => panic!("missing trigger for {event:?}"),
    }
}

#[test]
fn every_new_event_is_driven_with_missing_direct_and_explicit_default_art() {
    for (i, (name, target, underlying)) in CASES.into_iter().enumerate() {
        let wire = 1101 + i as u32;
        assert_eq!(target.code(), wire);
        let landing = target == underlying;
        let beat = if landing { 175 } else { 30 };
        let v = scene(name, target, landing);
        let mut direct = v.clone();
        direct["events"][name] = json!("direct");
        let mut default = v.clone();
        default["defaults"][name] = json!("substitute");
        let mut baseline = None;
        for (manifest, route, clip, cells) in [
            (
                &v,
                if landing {
                    Capability::SafePose
                } else {
                    Capability::None
                },
                0,
                [0, 0],
            ),
            (&direct, Capability::Direct, 2, [4, 1]),
            (&default, Capability::Default, 3, [3, 2]),
        ] {
            let pack = TestPack::new(&serde_json::to_vec(manifest).unwrap());
            let mut cap = u32::MAX;
            assert_eq!(unsafe { pv_pack_capability(pack.0, wire, &mut cap) }, 0);
            assert_eq!(cap, route as u32, "{name}");
            let h = Replay::with_pack(&pack);
            let life = h.life();
            trigger(&h, target);
            let mut samples = Vec::new();
            for (dt, index) in [(0, 0), (beat - 1, 0), (1, 1), (beat - 1, 1), (1, 2)] {
                let f = h.step(dt);
                let support = h.support();
                let on_ledge = matches!(target, LandPlaceLedge | LandCatchLedge | LedgeAdjust);
                assert_eq!(support, if on_ledge { LEDGE.id } else { 0 }, "{name}");
                let moving = match underlying {
                    Hold => HELD,
                    Fall | Rise => AIRBORNE,
                    _ => 0,
                };
                assert_eq!(f.flags & (HELD | AIRBORNE | EDGE), moving, "{name}");
                assert_eq!(
                    f.flags & (INVITING | CAN_ACCEPT | PAT | CAN_PAT | TAPPABLE),
                    0,
                    "{name}"
                );
                assert_eq!(f.zone_set, 0);
                assert_eq!(h.probe(&f, 0.5, 0.5), 0, "{name} {route:?}");
                assert_eq!(h.intent(&f, 1), 0, "{name} {route:?}");
                assert_eq!(h.intent(&f, 2), 0, "{name} {route:?}");
                if index < 2 && clip != 0 {
                    assert_eq!((f.event, f.clip), (wire, clip), "{name} {route:?}");
                    assert_eq!(
                        (f.base.tile, f.physical),
                        (cells[index], cells[index]),
                        "{name} {route:?}"
                    );
                    assert!((1..=beat).contains(&f.base.next_ms), "{name} {route:?}");
                    if dt == beat - 1 {
                        assert_eq!(f.base.next_ms, 1, "{name} {route:?}");
                    }
                } else {
                    let expected = if landing && index == 2 {
                        Front
                    } else {
                        underlying
                    };
                    assert_eq!(f.event, expected.code(), "{name} {route:?}");
                    let tile = if expected == Walk || (landing && index < 2) {
                        5
                    } else {
                        0
                    };
                    assert_eq!((f.base.tile, f.physical), (tile, tile), "{name}");
                }
                if landing {
                    assert_eq!(f.base.y, if on_ledge { 276. } else { 624. });
                }
                let state = h.life();
                assert_eq!(
                    (
                        state.mood,
                        state.calm_habit,
                        state.play_habit,
                        state.reward_left_ms
                    ),
                    (life.mood, 0, 0, 0),
                    "{name} {route:?}"
                );
                samples.push((
                    f.base.x,
                    f.base.y,
                    support,
                    state.energy,
                    state.quiet_left_ms,
                ));
            }
            // The cue must not change the physical or protection clocks.
            assert_eq!(
                baseline.get_or_insert_with(|| samples.clone()),
                &samples,
                "{name}"
            );
        }
    }
}

#[test]
fn shipped_short_sequences_preserve_physics_and_resume_the_original_phase() {
    use super::{event, original_art, pet, step};
    for (target, action, beats) in [
        (DragCatch, 27, &[(50, 32), (60, 30), (50, 28)][..]),
        (DragWait, 28, &[(55, 186), (65, 187), (60, 188)]),
        (ThrowUp, 29, &[(32, 34), (32, 36)]),
        (LandHard, 30, &[(89, 43), (40, 44), (54, 45)]),
        (LandSoft, 31, &[(75, 44), (108, 45)]),
        (LedgeLost, 32, &[(40, 190), (40, 192)]),
    ] {
        let mut actual = pet(52);
        let mut control = original_art(52);
        for p in [&mut actual, &mut control] {
            match target {
                DragCatch => {
                    p.drag(400., 224.);
                    p.release_2d(0., 0.);
                    p.advance(100);
                    p.drag(400., 232.);
                }
                DragWait => {
                    p.drag(400., 100.);
                    p.advance(1_200);
                }
                ThrowUp => {
                    p.drag(400., 624.);
                    p.release_2d(0., -640.);
                }
                LandHard => {
                    p.drag(400., 574.);
                    p.release_2d(0., 0.);
                    p.advance(250);
                }
                LandSoft => {
                    p.drag(400., 624.);
                    p.release_2d(0., 0.);
                }
                LedgeLost => {
                    p.windows(&[LEDGE]);
                    p.drag(400., 360. - crate::windows::foot(96.));
                    p.release_2d(0., 0.);
                    p.advance(350);
                    assert_eq!(p.support(), LEDGE.id);
                    p.windows(&[]);
                }
                _ => unreachable!(),
            }
        }

        for &(ms, tile) in beats {
            for left in (1..=ms).rev() {
                let a = step(&mut actual, 0);
                let b = step(&mut control, 0);
                assert_eq!(event(&actual), target);
                assert_eq!((a.action, a.tile), (action, tile));
                assert!((1..=left).contains(&a.next_ms));
                assert_eq!((a.x, a.y, actual.support()), (b.x, b.y, control.support()));
                assert_eq!(actual.record(), control.record());
                assert_eq!(actual.display().zone_set, 0);
                actual.advance(1);
                control.advance(1);
            }
        }
        if matches!(target, LandSoft | LandHard) {
            for _ in 183..350 {
                let a = step(&mut actual, 0);
                let b = step(&mut control, 0);
                assert_eq!(event(&actual), target);
                assert_ne!(actual.display().flags & TRANSITION, 0);
                assert_eq!((a.x, a.y, a.tile, a.next_ms), (b.x, b.y, b.tile, b.next_ms));
                control.advance(1);
                actual.advance(1);
            }
        }
        assert_eq!(event(&actual), event(&control));
        if target == ThrowUp {
            for (age, tile) in [(64, 221), (119, 221), (120, 226)] {
                let dt = match age {
                    64 => 0,
                    119 => 55,
                    _ => 1,
                };
                let a = step(&mut actual, dt);
                let b = step(&mut control, dt);
                assert_eq!((a.action, a.tile, b.action), (44, tile, 6));
                assert_eq!((a.x, a.y, actual.support()), (b.x, b.y, control.support()));
                assert_eq!(event(&actual), Rise);
                assert_eq!(event(&control), Rise);
            }
        } else {
            assert_eq!(actual.frame(), control.frame());
        }
        assert_eq!(actual.record(), control.record());
        assert_eq!(actual.snapshot(false), control.snapshot(false));
        assert_eq!(actual.profile.habit, 0);
    }
}

#[test]
fn base_alone_never_grants_gestures_or_changes_ballistics() {
    use crate::{
        api, pv_reply_ex,
        tests::{command, epoch},
    };
    let h = Replay::preview(&minimal());
    h.command(13);
    let still = h.step(0);
    assert_eq!(
        (still.event, still.base.next_ms, still.physical),
        (Front.code(), 0, 0)
    );
    assert_eq!(still.flags, IDLE | CAN_SIT);
    for id in [2, 4, 16] {
        assert_eq!(command(h.0, id), api::REJECTED);
    }
    assert_eq!(unsafe { api::pv_perform(h.0, epoch(h.0), 0) }, api::INVALID);
    h.command(14);
    assert_eq!(h.step(600_000), still);
    h.command(15);
    assert_eq!(h.probe(&still, 0.5, 0.5), 0);
    assert_eq!(h.intent(&still, 1), 0);
    // A miss still allows opening chat and getting a real framework reply.
    h.command(11);
    let mut buf = [0; 512];
    let mut bubble = 0;
    let n = unsafe { pv_reply_ex(h.0, epoch(h.0), 0, buf.as_mut_ptr(), 512, &mut bubble) };
    assert!(n > 0 && bubble == 1);
    assert_eq!(h.step(0).event, Front.code());
    h.command(12);

    h.drag(400., 624.);
    let held = h.step(1_201);
    assert_eq!(
        (held.event, held.base.next_ms, held.physical),
        (Hold.code(), 0, 0)
    );
    assert_ne!(held.flags & HELD, 0);
    h.release(400., 624., 0., -640.);
    let up = h.step(319);
    assert_eq!(up.event, Rise.code());
    let top = h.step(1);
    assert_eq!(top.event, Fall.code());
    assert!((top.base.y - 542.08).abs() < 1e-9);
    assert_eq!(h.step(319).event, Fall.code());
    let ground = h.step(1);
    assert_eq!((ground.event, ground.base.y), (LandHard.code(), 624.));
    for f in [up, top, ground] {
        assert_eq!((f.clip, f.physical, f.zone_set), (0, 0, 0));
        assert_eq!(f.flags & (EDGE | TAPPABLE | CAN_PAT), 0);
        assert!(f.base.next_ms > 0);
    }
    assert_eq!(h.step(350).base.next_ms, 0);
    for (x, y, ms) in [(5., 224., 708), (5., 10., 877)] {
        h.release(x, y, 0., 0.);
        let falling = h.step(ms - 1);
        assert_eq!((falling.event, falling.base.x), (Fall.code(), x));
        assert_eq!(h.step(1).event, LandHard.code());
    }
    perch(&h);
    h.windows(&[]);
    assert_eq!(h.support(), 0);
    assert_eq!(h.step(0).event, Fall.code());
    assert_eq!(h.step(660).event, LandHard.code());
    let life = h.life();
    assert_eq!(
        (life.calm_habit, life.play_habit, life.reward_left_ms),
        (0, 0, 0)
    );
}

#[test]
fn ledge_correction_is_once_per_support_and_never_over_a_pending_press() {
    let mut v = scene("ledge.adjust", LedgeAdjust, false);
    v["events"]["ledge.adjust"] = json!("direct");
    v["events"]["touch.pat"] = json!("substitute");
    let cover = |right| PvWindow {
        id: 8,
        top: 300.,
        right,
        ..LEDGE
    };
    let h = Replay::preview(&v);
    h.command(13);
    perch(&h);
    let just_short = cover(427.99);
    h.windows(&[just_short, LEDGE]);
    assert_eq!(h.step(0).event, Front.code());
    assert!((h.step(0).base.x - 419.99).abs() < 1e-9);
    h.windows(&[cover(448.), LEDGE]);
    assert_eq!(h.step(0).event, LedgeAdjust.code());
    for age in 1..=60 {
        h.windows(&[cover(448.), LEDGE]);
        assert_eq!(h.step(1).event == LedgeAdjust.code(), age < 60);
    }
    h.windows(&[cover(480.), LEDGE]);
    assert_eq!(h.step(0).event, Front.code());
    assert_eq!(h.step(0).base.x, 472.);

    // A real press belongs to the previously painted frame. Same-ID
    // movement keeps it valid, but cannot start a new balancing animation.
    perch(&h);
    let press = h.probe(&h.step(0), 0.5, 0.5);
    assert_ne!(press, 0);
    h.windows(&[cover(440.), LEDGE]);
    let adjusted = h.step(0);
    assert_eq!(adjusted.base.x, 432.);
    assert_eq!(adjusted.event, Front.code());
    assert_eq!(h.commit(press), 0);
    assert_eq!(h.step(0).event, Pat.code());
}

#[test]
fn loss_of_support_voids_both_tickets_even_on_the_same_ledge_and_pixels() {
    for blocked in [false, true] {
        let h = Replay::local();
        h.command(13);
        let y = LEDGE.top - crate::windows::foot(96.);
        h.windows(&[LEDGE]);
        h.release(400., y, 0., 0.);
        let old = h.step(350);
        let body = h.probe(&old, 0.5, 0.42);
        let intent = h.intent(&old, 1);
        assert_ne!(body, intent);
        if blocked {
            h.windows(&[PvWindow {
                right: 179.,
                ..LEDGE
            }]);
        } else {
            h.windows(&[]);
        }
        let falling = h.step(0);
        assert_eq!(h.support(), 0);
        assert_ne!(falling.flags & AIRBORNE, 0);
        assert_ne!(old.input_stamp, falling.input_stamp);
        assert_eq!(
            falling.event,
            if blocked { LedgeBlocked } else { LedgeLost }.code()
        );
        h.windows(&[LEDGE]);
        h.release(400., y, 0., 0.);
        let now = h.step(350);
        assert_eq!(h.support(), LEDGE.id);
        assert_eq!((now.base, now.physical), (old.base, old.physical));
        assert_eq!(h.probe(&old, 0.5, 0.42), 0);
        assert_eq!(h.intent(&old, 1), 0);
        assert!(h.commit(body) < 0 && h.commit(intent) < 0);
        assert_eq!(h.step(0), now);
        assert_eq!(h.life().reward_left_ms, 0);
        assert_eq!(h.commit(h.probe(&now, 0.5, 0.42)), 2);
        assert_eq!(h.life().reward_left_ms, 5000);
    }
}

#[test]
fn capture_loss_and_reduced_motion_cancel_extra_reactions_without_fake_contacts() {
    let mut v = scene("place.side", PlaceSide, false);
    v["actions"]
        .as_array_mut()
        .unwrap()
        .push(json!({"id":"grip","frames":[2,3],"fps":4,"loop":true}));
    for name in ["edge.peek", "edge.climb", "edge.hang", "air.glide"] {
        v["events"][name] = json!("grip");
    }
    for name in [
        "drag.catch",
        "drag.wait",
        "place.top",
        "place.side",
        "throw.up",
        "edge.hang_drop",
    ] {
        v["events"][name] = json!("direct");
    }
    v["events"]["land.soft"] = json!("substitute");
    let h = Replay::preview(&v);
    for (x, y) in [(5., 224.), (5., 5.), (400., 624.)] {
        h.command(13);
        h.drag(x, y);
        assert_eq!(h.step(1200).event, DragWait.code());
        unsafe { crate::pv_cancel_drag(h.0) };
        let f = h.step(0);
        assert_eq!(f.event, if y == 624. { Land } else { Fall }.code());
        assert_eq!(f.flags & (EDGE | HELD), 0);
        assert_eq!(f.base.x, x);
        assert_eq!(h.step(5_000).event, Front.code());
    }
    h.release(5., 5., 0., 0.);
    assert_eq!(h.step(0).event, PlaceTop.code());
    h.step(130);
    assert_eq!(h.step(0).event, Hang.code());
    h.command(9);
    let fall = h.step(0);
    assert_eq!(fall.event, Fall.code());
    assert_eq!(h.step(884).event, Land.code());
    h.drag(400., 224.);
    assert_eq!(h.step(1200).event, Hold.code());
    h.release(400., 224., 640., -640.);
    let falling = h.step(707);
    assert_eq!((falling.base.x, falling.event), (400., Fall.code()));
    assert_eq!(h.step(1).event, Land.code());
    assert_eq!(h.step(350).base.next_ms, 0);
    assert_eq!(h.life().reward_left_ms, 0);
}

#[test]
fn a_later_ledge_in_the_same_tick_wins_if_wall_grip_is_unavailable() {
    // With glide and no climb, the 700.4 ms wall cannot swallow the
    // 700.6 ms ledge crossing. Without that ledge the wall cue is visible.
    let mut v = scene("air.wall_down", AirWallDown, false);
    v["actions"]
        .as_array_mut()
        .unwrap()
        .push(json!({"id":"wings","frames":[5],"fps":4,"loop":true}));
    v["defaults"] = json!({"air.glide":"wings","air.wall_down":"direct"});
    v["events"]["land.catch_ledge"] = json!("substitute");
    let range = |t: f64| {
        let d = 5.12 * t;
        80. * d * (0.2 + 0.8 / (1. + (d / 4.25).powi(2)).sqrt())
    };
    let y = |t: f64| 218.08 + 176. * (t - 0.42);
    for (edge, direction) in [(0., -1.), (904., 1.)] {
        for catch in [false, true] {
            let h = Replay::preview(&v);
            h.command(13);
            let x = edge - direction * range(0.7004);
            h.release(x, 300., 640. * direction, -640.);
            if catch {
                h.windows(&[PvWindow {
                    left: -20.,
                    right: 1020.,
                    top: y(0.7006) + 84.,
                    ..LEDGE
                }]);
            }
            assert_eq!(h.step(700).event, Glide.code());
            let contact = h.step(1);
            assert_eq!(contact.flags & EDGE, 0);
            assert_eq!(contact.base.x, edge);
            if catch {
                assert_eq!(
                    (contact.event, contact.physical),
                    (LandCatchLedge.code(), 3)
                );
                assert!((contact.base.y - y(0.7006)).abs() < 1e-9);
                assert_eq!(h.support(), LEDGE.id);
                assert_eq!(h.step(349).event, LandCatchLedge.code());
                assert_eq!(h.step(1).event, Front.code());
            } else {
                assert_eq!((contact.event, contact.physical), (AirWallDown.code(), 4));
                assert!((contact.base.y - y(0.701)).abs() < 1e-9);
                assert_eq!(h.support(), 0);
                let later = h.step(60);
                assert_eq!(later.event, Glide.code());
                assert!((later.base.y - y(0.761)).abs() < 1e-9);
            }
        }
    }
}

#[test]
fn only_a_natural_timeout_can_withdraw_and_only_a_fresh_offer_can_be_accepted() {
    let mut v = scene("invite.timeout", InviteTimeout, false);
    v["defaults"] = json!({"invite.timeout":"substitute","chat.open":"direct"});
    let h = Replay::preview(&v);
    h.command(13);
    let initial = h.life();
    h.command(14);
    let waiting = h.step(200);
    assert_eq!(waiting.event, Front.code());
    assert_eq!(waiting.flags & HOVER_GREETING, 0);
    assert_eq!(waiting.base.next_ms, 1_000);
    let early = h.step(1_249);
    assert_eq!(early.event, Offer.code());
    assert_eq!(h.intent(&early, 2), 0);
    assert_eq!(h.probe(&early, 0.5, 0.5), 0);
    let last = h.step(1_100);
    let ticket = h.intent(&last, 2);
    let closed = h.step(1);
    assert_eq!(closed.flags & CAN_ACCEPT, 0);
    assert_eq!(h.probe(&closed, 0.5, 0.5), 0);
    assert!(h.commit(ticket) < 0);
    assert_eq!(h.step(250).event, InviteTimeout.code());
    assert_eq!(h.step(60).event, Front.code());
    h.perform(0);
    let old = h.step(250);
    let stale = h.probe(&old, 0.5, 0.5);
    h.command(11);
    assert_eq!(h.step(0).event, ChatOpen.code());
    h.step(29);
    h.command(11);
    assert_eq!(h.step(1).physical, 1);
    h.command(12);
    assert_eq!(h.step(1_600).event, Front.code());
    h.perform(0);
    let fresh = h.step(250);
    assert_eq!((old.base.tile, old.event), (fresh.base.tile, fresh.event));
    assert_ne!(old.input_stamp, fresh.input_stamp);
    assert!(h.commit(stale) < 0);
    assert_eq!(h.intent(&old, 2), 0);
    assert_eq!(h.life().mood, initial.mood);
    assert_eq!(h.life().reward_left_ms, 0);
    assert_eq!(h.commit(h.probe(&fresh, 0.5, 0.5)), 0);
    assert_eq!(h.step(499).event, Hit.code());
    assert_eq!(h.step(1).event, Front.code());
    assert_eq!(h.step(850).event, Front.code());
    assert_eq!(h.life().play_habit, 1);
}

#[test]
fn both_packs_reveal_rise_for_the_remainder_of_its_first_beat() {
    for (data, tiles) in [
        (crate::pack::BUNDLED, [34, 36, 221, 226]),
        (crate::pack::QINGYA, [10, 12, 16, 17]),
    ] {
        let h = Replay::with_pack(&TestPack::new(data));
        h.command(13);
        h.release(450., 624., 0., -640.);
        let mut ms = 0;
        let mut duration = [0; 4];
        let mut f = h.step(0);
        while ms < 320 {
            let i = match ms {
                0..32 => 0,
                32..64 => 1,
                64..120 => 2,
                _ => 3,
            };
            assert_eq!(f.event, if i < 2 { ThrowUp } else { Rise }.code());
            assert_eq!(f.base.tile, tiles[i]);
            assert_eq!(f.flags & (TRANSITION | AIRBORNE), AIRBORNE);
            let t = f64::from(ms) / 1000.;
            assert!((f.base.y - (624. - 512. * t + 800. * t * t)).abs() < 1e-8);
            let dt = f.base.next_ms;
            assert!((1..=16).contains(&dt));
            duration[i] += dt;
            ms += dt;
            f = h.step(dt);
        }
        assert_eq!(duration, [32, 32, 56, 200]);
        assert_eq!((ms, f.event), (320, AirApex.code()));
        assert!((f.base.y - 542.08).abs() < 1e-8);
    }
}
