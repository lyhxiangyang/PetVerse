//! Full simultaneous bindings with two unique frames per reaction. These
//! tests drive inputs, not event codes. Missing art never changes physics.
use super::{Arc, Bounds, Event, Pack, Pet, Preferences, Profile, PvWindow};
use crate::{
    action::{Capability, Event::*, Fx, RewardKind},
    flags::*,
    pack::Touch,
};
use serde_json::{Value, json};

const AREA: Bounds = Bounds {
    left: 0.,
    top: 0.,
    right: 1000.,
    bottom: 720.,
};
const LEDGE: PvWindow = PvWindow {
    id: 7,
    left: 100.,
    right: 900.,
    top: 360.,
    bottom: 600.,
};

// The final column identifies the underlying motion. For a Land variant
// the code remains specific even when its displayed art is generic.
const SCENES: [(&str, Event, Event); 28] = [
    ("drag.catch", DragCatch, Hold),
    ("drag.unhook", DragUnhook, Hold),
    ("drag.lift", DragLift, Hold),
    ("drag.wait", DragWait, Hold),
    ("place.side", PlaceSide, Peek),
    ("place.top", PlaceTop, Hang),
    ("throw.up", ThrowUp, Rise),
    ("throw.level", ThrowLevel, Fall),
    ("throw.down", ThrowDown, Fall),
    ("air.apex", AirApex, Glide),
    ("air.ceiling", AirCeiling, Glide),
    ("air.wall_up", AirWallUp, Climb),
    ("air.wall_down", AirWallDown, Climb),
    ("edge.hang_drop", HangDrop, Fall),
    ("land.entry", LandEntry, Land),
    ("land.place_ledge", LandPlaceLedge, Land),
    ("land.catch_ledge", LandCatchLedge, Land),
    ("land.climb", LandClimb, Land),
    ("land.hard", LandHard, Land),
    ("land.glide", LandGlide, Land),
    ("land.soft", LandSoft, Land),
    ("land.throw", LandThrow, Land),
    ("ledge.lost", LedgeLost, Fall),
    ("ledge.blocked", LedgeBlocked, Fall),
    ("ledge.adjust", LedgeAdjust, Front),
    ("travel.turn", TravelTurn, Walk),
    ("chat.open", ChatOpen, Front),
    ("invite.timeout", InviteTimeout, Front),
];

fn minimal() -> Value {
    json!({
        "schema":6, "packId":"816e7f32-bae4-4841-9941-26e321a2c455",
        "version":"1.0.0", "displayName":"方块", "defaultName":"测试",
        "cell":128, "baseline":112, "rows":8, "columns":12,
        "sha256":{"atlas.png":"00".repeat(32),"portrait.png":"11".repeat(32)},
        "cellMap": (0..96).rev().collect::<Vec<_>>(),
        "actions":[{"id":"still","frames":[0],"fps":1,"loop":true}],
        "events":{"pose.base":"still"}
    })
}

fn add(v: &mut Value, name: &str, clip: Value) {
    v["events"][name] = clip["id"].clone();
    v["actions"].as_array_mut().unwrap().push(clip);
}

fn skill(v: &mut Value, name: &str, tile: u32) {
    add(
        v,
        name,
        json!({"id":name, "frames":[tile],"loop":true,"fps":4}),
    );
}

fn invitation(v: &mut Value) {
    add(
        v,
        "invite.offer",
        json!({"id":"raise","frames":[12,13,14],"ms":[250,1100,250],
         "acceptWindowMs":[250,1350]}),
    );
    add(
        v,
        "invite.hit",
        json!({"id":"hit","frames":[15,16],"ms":[88,112]}),
    );
}

fn full() -> Value {
    let mut v = minimal();
    for (i, name) in [
        "drag.hold",
        "air.rise",
        "air.fall",
        "air.glide",
        "edge.hang",
        "edge.peek",
        "edge.climb",
        "travel.walk",
        "travel.run",
    ]
    .iter()
    .enumerate()
    {
        skill(&mut v, name, 1 + i as u32);
    }
    add(
        &mut v,
        "land",
        json!({"id":"ground","frames":[10,11],"ms":[200,150]}),
    );
    invitation(&mut v);
    for (i, (name, _, phase)) in SCENES.iter().enumerate() {
        let tile = 20 + i * 2;
        let duration = if *phase == Land { 350 } else { 60 };
        add(
            &mut v,
            name,
            json!({"id":format!("response{i}"),"frames":[tile,tile+1],
            "ms":[17,duration-17]}),
        );
    }
    v
}

fn compile(v: &Value) -> Arc<Pack> {
    Arc::new(Pack::parse(&serde_json::to_vec(v).unwrap()).unwrap())
}

fn pet(pack: Arc<Pack>, entering: bool) -> Pet {
    let profile = Profile {
        name: "测试".into(),
        seed: 19,
        mood: 65,
        habit: 0,
        prefs: Preferences {
            paused: false,
            reduced: false,
            size: 96,
        },
    };
    Pet::with_pack(profile, Some(AREA), entering, pack)
}

fn release(p: &mut Pet, x: f64, y: f64, vx: f64, vy: f64) {
    p.drag(x, y);
    p.release_2d(vx, vy);
}

fn event(p: &Pet) -> Event {
    Event::from_code(p.display().event).unwrap()
}

fn perch(p: &mut Pet) {
    p.windows(&[LEDGE]);
    release(p, 400., 276., 0., 0.);
    p.advance(350);
    assert_eq!((p.support(), event(p)), (7, Front));
}

#[derive(Clone, Copy)]
enum Clock {
    Single,
    Wake,
    Batch,
}

fn advance(p: &mut Pet, mut duration: u32, clock: Clock) {
    while duration > 0 {
        let step = duration.min(match clock {
            Clock::Single => 1,
            Clock::Batch => duration,
            Clock::Wake => {
                let next = p.frame().next_ms;
                if next == 0 {
                    assert_eq!(p.display().flags & (AIRBORNE | EDGE), 0);
                    duration
                } else {
                    next
                }
            }
        });
        p.advance(step);
        duration -= step;
    }
}

fn trigger(p: &mut Pet, target: Event, clock: Clock) {
    let until = |p: &mut Pet, ms: u32| {
        advance(p, ms - 1, clock);
        assert_ne!(event(p), target, "early {target:?}");
        p.advance(1);
    };
    match target {
        DragCatch => {
            release(p, 400., 400., 0., -640.);
            p.advance(10);
            p.drag(450., 300.);
        }
        DragUnhook => {
            release(p, 5., 224., 0., 0.);
            p.advance(2000);
            p.drag(140., 220.);
        }
        DragLift => {
            perch(p);
            p.drag(400., 200.);
        }
        DragWait => {
            p.drag(440., 400.);
            p.advance(100);
            p.drag(430., 410.);
            until(p, 1100);
        }
        PlaceSide => release(p, 10., 224., 0., 0.),
        PlaceTop => release(p, 5., 10., 0., 0.),
        ThrowUp => release(p, 400., 624., 0., -240.),
        ThrowLevel => release(p, 400., 224., 640., 27.99),
        ThrowDown => release(p, 400., 224., 0., 640.),
        AirApex => {
            release(p, 400., 624., 0., -640.);
            until(p, 320);
        }
        AirCeiling => {
            release(p, 400., 8., 0., -640.);
            until(p, 100);
        }
        AirWallUp => {
            release(p, 804., 400., 640., -640.);
            until(p, 253);
        }
        AirWallDown => {
            release(p, 872., 224., 640., 0.);
            until(p, 79);
        }
        HangDrop => {
            release(p, 400., 0., 0., 0.);
            until(p, 4000);
        }
        LandEntry => until(p, 245),
        LandPlaceLedge => {
            p.windows(&[LEDGE]);
            release(p, 400., 284., 0., 0.);
        }
        LandCatchLedge => {
            p.windows(&[LEDGE]);
            release(p, 400., 260., 0., 0.);
            until(p, 142);
        }
        LandClimb => {
            release(p, 5., 224., 0., 0.);
            until(p, 5020);
        }
        LandHard => {
            release(p, 400., 574., 0., 0.);
            until(p, 250);
        }
        LandGlide => {
            release(p, 400., 224., 0., 0.);
            until(p, 2135);
        }
        LandSoft => release(p, 500., 624., 0., 0.),
        LandThrow => {
            release(p, 400., 600., 640., 0.);
            until(p, 174);
        }
        LedgeLost => {
            perch(p);
            p.windows(&[]);
        }
        LedgeBlocked => {
            perch(p);
            p.windows(&[PvWindow {
                right: 179.,
                ..LEDGE
            }]);
        }
        LedgeAdjust => {
            perch(p);
            let cover = PvWindow {
                id: 8,
                top: 330.,
                right: 440.,
                ..LEDGE
            };
            p.windows(&[cover, LEDGE]);
            assert_eq!(p.frame().x, 432.);
        }
        TravelTurn => {
            release(p, 50., 624., 0., 0.);
            p.advance(350);
            assert!(p.gesture(Walk));
            until(p, 626);
        }
        ChatOpen => p.chat(true),
        InviteTimeout => {
            assert!(p.perform(0));
            until(p, 1600);
        }
        _ => unreachable!("no scenario for {target:?}"),
    }
}

#[test]
fn every_new_reaction_has_a_real_source_and_distinct_frame_pair() {
    let v = full();
    let all = compile(&v);
    let mut seen = std::collections::HashSet::new();
    for (i, (name, target, phase)) in SCENES.into_iter().enumerate() {
        assert!(seen.insert(target));
        assert_eq!(Event::parse(name), Some(target));
        assert_eq!(target.code(), 1101 + i as u32);
        let mut missing = v.clone();
        let clip_id = missing["events"]
            .as_object_mut()
            .unwrap()
            .remove(name)
            .unwrap();
        let mut fallback = missing.clone();
        fallback["defaults"][name] = clip_id;
        let mut reference = None;
        let control = if phase == Land {
            Capability::SafePose
        } else {
            Capability::None
        };
        for (pack, route) in [
            (all.clone(), Capability::Direct),
            (compile(&missing), control),
            (compile(&fallback), Capability::Default),
        ] {
            assert_eq!(pack.capability(target), route, "{target:?}");
            for clock in [Clock::Single, Clock::Wake, Clock::Batch] {
                let mut p = pet(pack.clone(), target == LandEntry);
                trigger(&mut p, target, clock);
                let mut samples = Vec::new();
                let duration = if phase == Land { 350 } else { 60 };
                for (dt, beat) in [(0, 0), (16, 0), (1, 1), (duration - 18, 1), (1, 2)] {
                    if dt != 0 {
                        advance(&mut p, dt, clock);
                    }
                    let f = p.display();
                    p.advance(0);
                    assert_eq!(f, p.display());
                    assert_eq!(f.base.action, f.clip + 1);
                    assert_ne!(f.input_stamp, 0);
                    assert_eq!(f.physical, 95 - f.base.tile);
                    assert!(pack.used[f.physical as usize]);
                    if beat < 2 && route != control {
                        assert_eq!(f.event, target.code(), "{target:?}");
                        assert_eq!(f.base.tile, 20 + 2 * i as u32 + beat, "{target:?}");
                        assert_eq!(f.clip as usize, pack.binding(target).unwrap().clip);
                        assert!((1..=duration).contains(&f.base.next_ms));
                        if dt == 16 || dt == duration - 18 {
                            assert_eq!(f.base.next_ms, 1);
                        }
                    } else if phase == Land && beat < 2 {
                        assert_eq!(event(&p), target);
                        assert_eq!(f.base.tile, if dt == duration - 18 { 11 } else { 10 });
                    } else {
                        let expected = if phase == Land { Front } else { phase };
                        assert_eq!(event(&p), expected, "{target:?}");
                        assert_eq!(f.clip as usize, pack.key(expected));
                    }
                    assert_eq!(p.record().reward_left_ms, 0);
                    assert_eq!((p.profile.mood, p.profile.habit), (65, 0));
                    samples.push((
                        p.now,
                        f.base.x,
                        f.base.y,
                        p.support(),
                        p.record().quiet_left_ms,
                        f.flags & (HELD | AIRBORNE | EDGE),
                    ));
                }
                assert_eq!(
                    &samples,
                    reference.get_or_insert_with(|| samples.clone()),
                    "{target:?}"
                );
            }
        }
    }
    assert_eq!(seen.len(), 28);
    assert_eq!(Event::COUNT, 100);
    for e in Event::ALL {
        assert_eq!(Event::from_code(e.code()), Some(e));
    }
}

mod boundaries;

#[test]
fn every_combination_of_glide_grip_peek_and_hang_is_independent() {
    const GLIDE: u8 = 1;
    const GRIP: u8 = 2;
    const PEEK: u8 = 4;
    const HANG: u8 = 8;
    for mask in 0..16u8 {
        let has = |bit| mask & bit != 0;
        let mut v = minimal();
        for (bit, name) in [
            (GLIDE, "air.glide"),
            (GRIP, "edge.climb"),
            (PEEK, "edge.peek"),
            (HANG, "edge.hang"),
        ] {
            if has(bit) {
                skill(&mut v, name, bit.into());
            }
        }
        let pack = compile(&v);
        for size in [96, 104] {
            for sign in [-1., 1.] {
                let mut p = pet(pack.clone(), false);
                p.preferences(Preferences {
                    size,
                    ..p.profile.prefs
                });
                let (b, floor, end) = (p.body(), p.floor(), p.end());
                let edge = if sign > 0. { end } else { 0. };
                let x = edge - sign * 5.;
                let y = floor - 4. * b;
                release(&mut p, x, y, 0., 0.);
                assert_eq!(event(&p), if has(PEEK) { Peek } else { Fall });
                p.advance(125);
                if has(PEEK) {
                    assert_eq!((p.frame().x, p.frame().y), (edge, y));
                    p.advance(1875);
                    assert_eq!(event(&p), if has(GRIP) { Climb } else { Fall });
                } else {
                    assert_eq!(p.frame().x, x);
                    assert!(p.frame().y > y);
                }

                // The top band excludes both a side peek and a grip.
                release(&mut p, x, 5., 0., 0.);
                assert_eq!(event(&p), if has(HANG) { Hang } else { Fall });
                p.advance(125);
                if has(HANG) {
                    assert_eq!(p.frame().y, 0.);
                    p.advance(3875);
                    assert_eq!(event(&p), Fall);
                } else {
                    assert!(p.frame().y > 5.);
                }
                assert_eq!(p.frame().x, x);

                release(&mut p, 400., floor - 5. * b, 0., 0.);
                p.advance(166);
                assert_eq!(event(&p), Fall);
                p.advance(1);
                assert_eq!(event(&p), if has(GLIDE) { Glide } else { Fall });
                let drop_ms = if has(GLIDE) { 2135 } else { 708 };
                p.advance(drop_ms - 168);
                assert!(p.frame().y < floor);
                p.advance(1);
                assert_eq!(p.frame().y, floor);
                assert_eq!(event(&p), if has(GLIDE) { LandGlide } else { LandHard });

                release(&mut p, 400., floor, 0., -8. * b);
                p.advance(320);
                assert!((p.frame().y - (floor - 1.024 * b)).abs() < 1e-8);
                assert_eq!(event(&p), if has(GLIDE) { Glide } else { Fall });
                p.advance(if has(GLIDE) { 566 } else { 320 });
                assert_eq!(p.frame().y, floor);
                assert_eq!(event(&p), if has(GLIDE) { LandGlide } else { LandHard });

                // With no grip, compare the exact apex after hitting the side,
                // then catch a ledge which first became visible after impact.
                release(&mut p, edge - sign * 0.75 * b, y, sign * 8. * b, -8. * b);
                p.advance(320);
                assert_eq!(p.frame().x, edge);
                if has(GRIP) {
                    assert_eq!(event(&p), Climb);
                    assert!(p.frame().y > y - 1.024 * b);
                } else {
                    assert_eq!(event(&p), if has(GLIDE) { Glide } else { Fall });
                    assert!((p.frame().y - (y - 1.024 * b)).abs() < 1e-8);
                    let top = y + p.windows.foot(p.size());
                    p.windows(&[PvWindow {
                        left: 0.,
                        right: 1000.,
                        top,
                        ..LEDGE
                    }]);
                    p.advance(if has(GLIDE) { 566 } else { 320 });
                    assert_eq!((p.support(), event(&p)), (7, LandCatchLedge));
                    assert!((p.frame().y - y).abs() < 1e-8);
                }
            }
        }
    }
}

#[test]
fn static_pack_can_sleep_and_optional_actions_cannot_leak_from_other_sources() {
    let mut v = minimal();
    v["actions"][0]["frames"] = json!([0, 0, 0]);
    let mut p = pet(compile(&v), false);
    let initial = p.display();
    assert_eq!(initial.flags, IDLE | CAN_SIT);
    assert_eq!(initial.base.next_ms, 0);
    let rng = p.record().rng_state;
    for action in [Run, Walk, Stand, Pat] {
        assert!(!p.gesture(action));
    }
    p.reply(ChatJoke);
    p.answer(AnswerCozy);
    p.queue_reunion();
    p.hover(true);
    p.advance(120_000);
    p.hover(false);
    assert_eq!(p.display(), initial);
    assert_eq!(p.record().rng_state, rng);
    assert!(p.pack.touch(0, false, 0.5, 0.5).is_none());
    p.drag(10., 80.);
    assert_eq!(event(&p), Hold);
    assert_eq!(p.frame().next_ms, 0);
    p.cancel_drag();
    assert_eq!(event(&p), Fall);
    p.advance(2000);
    p.chat(true);
    assert!(p.chat);
    assert_eq!(p.frame().next_ms, 0);
    p.chat(false);
    assert_eq!(p.frame().next_ms, 0);

    skill(&mut v, "travel.walk", 1);
    let mut p = pet(compile(&v), false);
    assert!(p.gesture(Walk));
    let f = p.display();
    assert_eq!(f.flags & (CAN_RUN | CAN_WALK), CAN_WALK);
    assert!(!p.gesture(Run));
    assert_eq!(f, p.display());
    v["defaults"]["travel.run"] = json!("travel.walk");
    let mut p = pet(compile(&v), false);
    assert!(p.gesture(Run));
    assert_eq!(event(&p), Run);
    assert_eq!(p.frame().tile, 1);
    let x = p.frame().x;
    p.advance(100);
    assert!((x - p.frame().x - 20.).abs() < 1e-8);
}

#[test]
fn part_hit_and_regular_pat_are_separate_from_menu_and_speech() {
    let mut v = minimal();
    v["actions"][0]["zones"] = json!("body");
    v["zones"]["body"] = json!([
        {"part":"unpainted","rect":[0.,0.,0.25,0.4]},
        {"part":"sleeve","rect":[0.,0.,0.5,0.5]}
    ]);
    add(
        &mut v,
        "chat.joke",
        json!({"id":"tiny","frames":[3,4],"ms":[100,200]}),
    );
    v["reactions"] = json!({"p":{"clip":"tiny","fx":"heart"},"s":{"clip":"tiny","fx":"spark"}});
    v["events"]["touch.pat"] = json!({"reaction":"p"});
    v["events"]["touch.part.sleeve"] = json!({"reaction":"s"});
    v["manual"] = json!([{"name":"摆动","clip":"tiny"}]);
    let mut p = pet(compile(&v), false);
    let zone = p.display().zone_set;
    assert_eq!(p.pack.touch(zone, false, 0.1, 0.1), None);
    assert_eq!(p.pack.touch(zone, true, 0.9, 0.1), None);
    let part = p.pack.touch(zone, true, 0.6, 0.2).unwrap();
    let regular = p.pack.touch(zone, false, 0.7, 0.8).unwrap();
    let response = p.commit(part).unwrap();
    assert_eq!(
        (response.effect, response.reward),
        (Fx::Spark, Some(RewardKind::Affection))
    );
    assert_eq!(event(&p), Part);
    let first = p.frame().action;
    assert!(p.perform(0));
    assert_eq!((p.frame().action, event(&p)), (first, Manual));
    p.reply(ChatJoke);
    assert_eq!((p.frame().action, event(&p)), (first, ChatJoke));
    assert_eq!(p.record().reward_left_ms, 0);
    p.chat(true);
    assert_eq!(p.commit(part), None);
    let response = p.commit(regular).unwrap();
    assert_eq!(
        (response.effect, response.reward),
        (Fx::Heart, Some(RewardKind::Affection))
    );
    assert_eq!((p.frame().action, event(&p)), (first, Pat));
    p.chat(false);
    let before = p.display();
    assert_eq!(p.commit(Touch::Accept(p.since)), None);
    assert_eq!(before, p.display());
}
