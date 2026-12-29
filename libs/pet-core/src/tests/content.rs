//! Synthetic packs and clocks exercise behavior without touching the desktop.
use super::motion::{AREA, Replay, pet};
use super::{GRID_A, GRID_B};
use crate::{
    action::{Capability, Event, Fx, RewardKind},
    flags::*,
    pack::{BUNDLED, Pack, Touch},
    pet::Pet,
};
use serde_json::{Value, json};
use std::sync::Arc;

fn simulation(v: &Value) -> Pet {
    let pack = Arc::new(Pack::parse(&serde_json::to_vec(v).unwrap()).unwrap());
    Pet::with_pack(pet(17).profile, Some(AREA), false, pack)
}

fn minimal() -> Value {
    let mut v: Value = serde_json::from_slice(GRID_A).unwrap();
    v["actions"] = json!([{"id":"stay","frames":[5],"fps":2,"loop":true}]);
    v["events"] = json!({"pose.base":"stay"});
    for k in ["manual", "defaults", "zones", "reactions"] {
        v.as_object_mut().unwrap().remove(k);
    }
    v
}

#[test]
fn minimal_pack_has_no_unrequested_motion_or_invites() {
    let mut p = simulation(&minimal());
    let start = p.display();
    assert_eq!(
        (start.physical, start.zone_set, start.flags),
        (5, 0, IDLE | CAN_SIT)
    );
    assert!(!p.gesture(Event::Walk));
    assert!(!p.gesture(Event::Run));
    assert!(!p.perform(0));
    assert_eq!(start.base.next_ms, 0);
    assert_eq!(start.event, Event::Front.code());
    assert!(!p.gesture(Event::Stand));
    assert!(!p.gesture(Event::Pat));
    assert!(!p.pat());
    assert_eq!(p.pack.touch(0, false, 0.43, 0.42), None);
    assert_eq!(p.accepting(), None);
    p.hover(true);
    p.advance(u32::MAX);
    assert_eq!(p.display(), start);
    assert!(!p.pat());
    assert_eq!(p.display().flags & (PAT | INVITING | HOVER_GREETING), 0);
    p.advance(700);
    assert_eq!(p.display(), start);
    p.drag(330., 100.);
    assert_ne!(p.display().flags & HELD, 0);
    assert_eq!(
        (p.display().event, p.display().zone_set),
        (Event::Hold.code(), 0)
    );
    p.release_2d(640., -640.);
    p.advance(500);
    let air = p.display();
    assert_ne!(air.flags & AIRBORNE, 0);
    assert!(air.base.x > 330. && air.base.next_ms <= 16 && air.physical == 5);
    p.advance(5000);
    assert_eq!(p.frame().y, 624.);
    assert_eq!(p.display().flags, start.flags);
}

#[test]
fn custom_loop_timing_mirror_and_motion_fallbacks_follow_pack_data() {
    let mut v = minimal();
    v["facing"] = json!("left");
    v["actions"][0] = json!({"id":"stay","frames":[2,0,2],"loop":true,"ms":[1,20,300]});
    v["actions"]
        .as_array_mut()
        .unwrap()
        .push(json!({"id":"go","frames":[4,1,5],"loop":true,"fps":7,"mirror":"never"}));
    v["events"]["travel.walk"] = json!("go");
    let mut p = simulation(&v);
    assert_eq!(p.frame().facing_left, 0);
    assert_eq!(p.frame().next_ms, 1);
    for (dt, tile, next) in [(1, 0, 20), (20, 2, 300), (299, 2, 1), (1, 2, 1)] {
        p.advance(dt);
        let frame = p.frame();
        assert_eq!((frame.tile, frame.next_ms), (tile, next));
    }
    assert_eq!(p.display().flags & (CAN_WALK | CAN_RUN), CAN_WALK);
    assert!(!p.gesture(Event::Run));
    assert_eq!(p.pack.capability(Event::Run), Capability::None);
    assert!(p.gesture(Event::Walk));
    v["defaults"] = json!({"travel.run":"go"});
    let mut p = simulation(&v);
    assert_eq!(p.pack.capability(Event::Run), Capability::Default);
    assert_eq!(p.display().flags & (CAN_WALK | CAN_RUN), CAN_WALK | CAN_RUN);
    assert!(p.gesture(Event::Run));
    let start = p.frame().x;
    for (dt, tile) in [(0, 4), (142, 4), (1, 1), (143, 5), (143, 4)] {
        p.advance(dt);
        assert_eq!((p.frame().tile, p.frame().facing_left), (tile, 0));
    }
    p.advance(571);
    assert!((start - p.frame().x - 200.).abs() < 1e-6);
    assert_ne!(p.display().flags & IDLE, 0);
    v.as_object_mut().unwrap().remove("defaults");
    v["events"].as_object_mut().unwrap().remove("travel.walk");
    v["events"]["travel.run"] = json!("go");
    let mut p = simulation(&v);
    let x = p.frame().x;
    p.advance(600000);
    assert_eq!(p.frame().x, x);
    assert_eq!(p.display().flags & (CAN_WALK | CAN_RUN), CAN_RUN);
    assert!(p.gesture(Event::Run));
}

#[test]
fn one_and_two_action_pools_run_indefinitely_without_moving_or_rewarding() {
    for (bytes, n) in [(GRID_A, 1), (GRID_B, 2)] {
        let mut p = simulation(&serde_json::from_slice(bytes).unwrap());
        let start = p.frame();
        let mut previous = [None; 2];
        let mut seen = std::collections::HashSet::new();
        let mut count = 0;
        let mut elapsed = 0;
        while elapsed < 600000 {
            let f = p.display();
            assert!(f.base.next_ms > 0 && f.base.next_ms <= 250);
            assert_eq!(
                (f.base.x, f.base.y, f.base.mood),
                (start.x, start.y, start.mood)
            );
            if f.flags & IDLE == 0 {
                assert!(f.clip == 2 || (n == 2 && f.clip == 3));
                let expected = if f.clip == 2 {
                    Event::IdleLook
                } else {
                    Event::IdlePlay
                };
                assert_eq!(f.event, expected.code());
                if n == 2 {
                    assert_ne!(previous, [Some(f.clip); 2]);
                }
                previous = [previous[1], Some(f.clip)];
                seen.insert(f.clip);
                count += 1;
                let duration = p.pack.clips[f.clip as usize].duration as u32;
                p.advance(duration);
                elapsed += duration;
                assert_ne!(p.display().flags & IDLE, 0);
            } else {
                elapsed += f.base.next_ms;
                p.advance(f.base.next_ms);
            }
        }
        assert_eq!(seen.len(), n);
        assert!(count > 24 && p.reward_due());
    }
}

#[test]
fn a_custom_source_cannot_gain_invitation_privileges_from_its_art() {
    let mut v: Value = serde_json::from_slice(BUNDLED).unwrap();
    v["manual"] = json!([{"name":"Encore","clip":"touch.highfive"}]);
    assert!(Pack::parse(&serde_json::to_vec(&v).unwrap()).is_err());
    let mut copy = v["actions"][19].clone();
    copy["id"] = json!("encore");
    copy.as_object_mut().unwrap().remove("acceptWindowMs");
    v["actions"].as_array_mut().unwrap().push(copy);
    v["manual"][0]["clip"] = json!("encore");
    let mut p = simulation(&v);
    assert!(p.perform(1));
    assert_eq!(p.display().event, Event::Manual.code());
    p.advance(417);
    let frame = p.display();
    assert_eq!(frame.base.tile, 140);
    assert_eq!(frame.flags & (INVITING | CAN_ACCEPT), 0);
    assert_eq!(p.accepting(), None);
    assert!(p.reward_due());
    assert!(p.pat());
    assert_ne!(p.display().flags & PAT, 0);
}

#[test]
fn losing_hover_before_the_gate_preserves_the_prior_clock_and_seed() {
    let compare = |a: &Pet, b: &Pet| {
        let mut left = a.display();
        let right = b.display();
        assert_ne!(left.input_stamp, right.input_stamp);
        // The two sessions deliberately have distinct input identities.
        left.input_stamp = right.input_stamp;
        assert_eq!(left, right);
    };
    for t in [0, 1, 41, 83, 125, 199] {
        let (mut a, mut b) = (pet(811), pet(811));
        for p in [&mut a, &mut b] {
            p.advance(2950);
        }
        a.hover(true);
        assert_ne!(a.display().flags & HOVER_PENDING, 0);
        a.advance(t);
        b.advance(t);
        a.hover(false);
        compare(&a, &b);
        for dt in [1, 37, 250, 1500, 12345, 80000] {
            a.advance(dt);
            b.advance(dt);
            compare(&a, &b);
        }
    }
}

#[test]
fn press_and_explicit_input_cancel_candidates_without_advancing_the_clock() {
    let mut s = crate::Session::open(":memory:").unwrap();
    s.pet = Some(pet(911));
    assert_eq!(s.command(14), 0);
    let f = s.step(199);
    let ticket = unsafe {
        crate::api::pv_probe_touch_v2((&mut s as *mut crate::Session).cast(), &f, 0.43, 0.42)
    };
    assert_ne!(ticket, 0);
    assert_eq!(s.step(1).flags & (HOVER_PENDING | HOVER_GREETING), 0);
    assert_eq!(s.command(15), 0);
    assert_eq!(s.command(14), 0);
    assert_ne!(s.step(0).flags & HOVER_PENDING, 0);
    assert_eq!(s.command(3), 0);
    assert_eq!(s.step(1).flags & HOVER_PENDING, 0);
    unsafe {
        assert!(crate::api::pv_commit_touch((&mut s as *mut crate::Session).cast(), ticket) < 0);
    }
    assert_eq!(s.command(15), 0);
    assert_eq!(s.command(14), 0);
    assert_ne!(s.step(200).flags & HOVER_GREETING, 0);
    assert_ne!(s.step(1000).flags & INVITING, 0);
}

#[test]
fn overlaps_boundaries_and_final_mirror_use_the_displayed_zone_set() {
    let mut v: Value = serde_json::from_slice(GRID_B).unwrap();
    v["zones"]["front"] = json!([
        {"part":"face","rect":[0.25,0.25,0.5,0.5],"closed":[false,true,true,false]},
        {"part":"extra","rect":[0,0,1,1]}
    ]);
    v["defaults"]["touch.part.extra"] = json!("tap");
    let mut p = simulation(&v);
    let pack = p.pack.clone();
    let zone = p.display().zone_set;
    for (x, y, select) in [
        (0.25, 0.4, false),
        (0.5, 0.4, true),
        (0.375, 0.5, false),
        (0.375, 0.25, true),
    ] {
        let t = pack.touch(zone, false, x, y);
        assert_eq!(t, pack.touch(zone, true, 1. - x, y));
        let Some(Touch::Part(_, b)) = t else { panic!() };
        assert_eq!(
            (b.kind, b.clip),
            if select {
                (Capability::Direct, 3)
            } else {
                (Capability::Default, 2)
            }
        );
    }
    let target = pack.touch(zone, true, 0.625, 0.25);
    let commit = p.commit(target.unwrap()).unwrap();
    assert_eq!(commit.effect, Fx::None);
    assert_eq!(commit.reward, Some(RewardKind::Affection));
    assert_eq!(p.display().physical, 6);
    assert_eq!(p.display().zone_set, 0);
}

#[test]
fn fallback_rise_and_glide_obey_flight_phase_without_recalculating_physics() {
    let mut v: Value = serde_json::from_slice(GRID_A).unwrap();
    let mut rise = v["actions"][2].clone();
    rise["id"] = json!("rise");
    let key = v["actions"].as_array().unwrap().len();
    v["actions"].as_array_mut().unwrap().push(rise);
    v["events"]["air.rise"] = json!("rise");
    let mut p = simulation(&v);
    let mut q = pet(17);
    for pet in [&mut p, &mut q] {
        pet.drag(400., 624.);
        pet.release_2d(640., -640.);
    }
    let mut phases = Vec::new();
    for dt in [0, 319, 1, 59, 1, 120, 320, 200] {
        p.advance(dt);
        q.advance(dt);
        let (a, b) = (p.frame(), q.frame());
        assert_eq!((a.x, a.y, a.facing_left), (b.x, b.y, b.facing_left));
        let event = Event::from_code(p.display().event).unwrap();
        if phases.last() != Some(&event) {
            phases.push(event);
        }
        match event {
            Event::Rise => assert_eq!(p.display().clip as usize, key),
            Event::Glide => assert_eq!(p.display().clip, p.pack.key(Event::Glide) as u32),
            Event::LandGlide => assert_eq!(p.display().clip, p.pack.base() as u32),
            unexpected => panic!("unexpected flight phase {unexpected:?}"),
        }
        if dt == 319 {
            assert_eq!(a.next_ms, 1);
        }
    }
    // An upward throw spreads at the apex. Only the no-glide control
    // exposes an actual falling phase, borrowing the base key without zones.
    assert_eq!(phases, [Event::Rise, Event::Glide, Event::LandGlide]);
    v["events"].as_object_mut().unwrap().remove("air.glide");
    let mut plain = simulation(&v);
    plain.drag(400., 624.);
    plain.release_2d(640., -640.);
    plain.advance(319);
    assert_eq!(
        (plain.display().event, plain.frame().next_ms),
        (Event::Rise.code(), 1)
    );
    plain.advance(1);
    assert_eq!(plain.display().event, Event::Fall.code());
    assert_eq!(plain.display().clip as usize, plain.pack.base());
    assert_eq!(plain.display().zone_set, 0);
    plain.advance(320);
    assert_eq!(plain.frame().y, 624.);
    assert_ne!(plain.display().event, Event::LandGlide.code());
}

#[test]
fn only_the_explicit_climb_uses_grouped_frames_even_when_art_is_shared() {
    let frames = [5, 1, 2, 0, 3, 4];
    for n in [2, 3, 6] {
        let mut v = minimal();
        v["actions"].as_array_mut().unwrap().extend([
            json!({"id":"climb","frames":frames,"fps":7,"loop":true,"stepFrames":n}),
            json!({"id":"hold","frames":frames,"fps":7,"loop":true}),
        ]);
        v["events"]["edge.climb"] = json!("climb");
        v["events"]["edge.peek"] = json!("hold");
        v["events"]["drag.hold"] = json!("hold");
        let mut p = simulation(&v);
        p.drag(0., 224.);
        p.advance(143);
        assert_eq!((p.frame().tile, p.frame().next_ms), (1, 143));
        p.release_2d(0., 0.);
        p.advance(2000);
        for (step, (hold, slide)) in [(200, 220), (55, 205), (40, 190), (55, 205)]
            .into_iter()
            .enumerate()
        {
            let base = step * n % frames.len();
            let grip = p.frame();
            assert_eq!((grip.tile, grip.next_ms), (frames[base], hold));
            p.advance(hold);
            for t in 0..slide {
                let f = p.frame();
                assert_eq!(
                    f.tile,
                    frames[base + 1 + (t as usize * (n - 1) / slide as usize)]
                );
                assert!((1..=16).contains(&f.next_ms));
                p.advance(1);
            }
        }
        assert_eq!((p.frame().y, p.frame().next_ms), (384., 175));
    }
}

#[test]
fn ordinary_clips_keep_their_own_beat_even_while_gripping() {
    for clip in [
        json!({"id":"move","frames":[5,1,2,0],"fps":10,"loop":true}),
        json!({"id":"move","frames":[5,1,2,0],"ms":[100,100,100,150],"loop":true}),
    ] {
        let mut v = minimal();
        v["actions"].as_array_mut().unwrap().push(clip);
        v["events"]["edge.climb"] = json!("move");
        v["events"]["edge.peek"] = json!("move");
        let mut p = simulation(&v);
        p.drag(0., 224.);
        p.release_2d(0., 0.);
        p.advance(2000);
        for (dt, tile, next) in [
            (0, 5, 100),
            (100, 1, 100),
            (99, 1, 1),
            (1, 2, 16),
            (99, 2, 1),
            (1, 0, 16),
        ] {
            p.advance(dt);
            let f = p.display();
            assert_ne!(f.flags & EDGE, 0);
            assert_eq!((f.base.tile, f.base.next_ms), (tile, next));
        }
        p.advance(119);
        assert_eq!(p.frame().next_ms, 1);
        p.advance(1);
        assert_eq!(p.frame().y, 264.);
        p.advance(2600);
        assert_eq!(p.frame().y, 624.);
        assert_eq!(p.display().flags & EDGE, 0);
    }
}

#[test]
fn peek_and_climb_are_separately_authorized() {
    for (peek, climb) in [(false, false), (true, false), (false, true)] {
        let mut v = minimal();
        v["actions"]
            .as_array_mut()
            .unwrap()
            .push(json!({"id":"edge","frames":[0,3],"fps":4,"loop":true}));
        if peek {
            v["events"]["edge.peek"] = json!("edge");
        }
        if climb {
            v["events"]["edge.climb"] = json!("edge");
        }
        let mut p = simulation(&v);
        p.drag(0., 224.);
        p.release_2d(0., 0.);
        if peek {
            assert_eq!(p.display().event, Event::Peek.code());
            p.advance(1999);
            assert_ne!(p.display().flags & EDGE, 0);
            p.advance(1);
        }
        assert_eq!(p.display().flags & EDGE, 0);
        assert_ne!(p.display().flags & AIRBORNE, 0);
        p.advance(3000);
        assert_eq!(p.frame().y, 624.);
        assert_eq!(p.display().flags & EDGE, 0);
    }
}

#[test]
fn an_unbound_part_occludes_overlaps_and_does_not_issue_a_ticket() {
    let mut v: Value = serde_json::from_slice(GRID_A).unwrap();
    v["zones"]["front"]
        .as_array_mut()
        .unwrap()
        .insert(0, json!({"part":"hole","rect":[0.3,0.3,0.5,0.5]}));
    let p = simulation(&v);
    let set = p.display().zone_set;
    assert_ne!(set, 0);
    let pack = p.pack.clone();
    assert_eq!(pack.touch(set, false, 0.43, 0.42), None);
    assert_eq!(pack.touch(set, true, 0.57, 0.42), None);
    assert!(matches!(
        pack.touch(set, false, 0.26, 0.42),
        Some(Touch::Part(..))
    ));
    assert!(matches!(
        pack.touch(set, false, 0.1, 0.1),
        Some(Touch::Pat(_))
    ));
    for x in [f64::NAN, f64::INFINITY, -0.1, 1.] {
        assert_eq!(pack.touch(set, false, x, 0.4), None);
        assert_eq!(pack.touch(set, true, 0.4, x), None);
    }
    assert_eq!(pack.touch(u32::MAX, false, 0.43, 0.42), None);
    let mut s = crate::Session::with_pack(":memory:", pack, crate::store::Mode::Preview).unwrap();
    s.pet = Some(p);
    let f = s.step(0);
    assert_ne!(f.flags & TAPPABLE, 0);
    // Aim at the painted hole. The API accepts display coordinates.
    let u = if f.base.facing_left == 0 { 0.43 } else { 0.57 };
    let ctx = (&mut s as *mut crate::Session).cast();
    unsafe {
        assert_eq!(crate::api::pv_probe_touch_v2(ctx, &f, u, 0.42), 0);
    }
    assert_eq!(s.step(0), f);
    assert!(s.pet.as_ref().unwrap().reward_due());
}

#[test]
fn equivalent_geometry_packs_select_their_own_part_and_explicit_default() {
    for (data, face, lower) in [(GRID_A, 1, 2), (GRID_B, 3, 3)] {
        let p = Pack::parse(data).unwrap();
        let set = p.clips[p.base()].zones;
        let Some(Touch::Part(_, b)) = p.touch(set, false, 0.43, 0.42) else {
            panic!()
        };
        assert_eq!((b.kind, b.clip), (Capability::Direct, face));
        let (event, b) = match p.touch(set, false, 0.32, 0.72).unwrap() {
            Touch::Part(_, b) => (Event::Part, b),
            Touch::Pat(b) => (Event::Pat, b),
            Touch::Accept(_) => panic!("unexpected invitation"),
        };
        let expected = if lower == 2 {
            (Event::Pat, Capability::Direct)
        } else {
            (Event::Part, Capability::Default)
        };
        assert_eq!((event, b.kind), expected);
        assert_eq!((b.clip, b.fx), (lower, Fx::None));
    }
}

#[test]
fn a_menu_can_expose_a_default_part_then_a_second_reaction_on_another_press() {
    use super::TestPack;
    let mut v = minimal();
    v["actions"].as_array_mut().unwrap().extend([
        json!({"id":"show","frames":[0],"fps":4,"zones":"first"}),
        json!({"id":"turn","frames":[1],"fps":4,"zones":"second"}),
        json!({"id":"blink","frames":[2],"fps":4}),
    ]);
    v["zones"] = json!({
        "first":[{"part":"ear","rect":[0,0,1,1]}],
        "second":[{"part":"tail","rect":[0,0,1,1]}]
    });
    v["manual"] = json!([{"name":"展示","reaction":"present"}]);
    v["reactions"] = json!({"present":{"clip":"show"},"sparkle":{"clip":"blink","fx":"spark"}});
    for kind in [Capability::None, Capability::Default, Capability::Direct] {
        match kind {
            Capability::Default => v["defaults"]["touch.part.ear"] = json!("turn"),
            Capability::Direct => v["events"]["touch.part.tail"] = json!({"reaction":"sparkle"}),
            _ => (),
        }
        let pack = TestPack::new(&serde_json::to_vec(&v).unwrap());
        let mut capability = u32::MAX;
        assert_eq!(
            unsafe { crate::api::pv_pack_capability(pack.0, Event::Part.code(), &mut capability) },
            0
        );
        assert_eq!(capability, kind as u32);
        let h = Replay::with_pack(&pack);
        h.command(13);
        let mut help = [0u8; 2048];
        let mut bubble = 0;
        let n = unsafe {
            crate::speech::pv_speech_text(h.0, 2, 0, help.as_mut_ptr().cast(), 2048, &mut bubble)
        };
        assert!(n > 0);
        assert_eq!(
            std::str::from_utf8(&help[..n as usize])
                .unwrap()
                .contains("位置"),
            kind != Capability::None
        );
        h.perform(0);
        let show = h.step(0);
        assert_eq!(show.event, Event::Manual.code());
        let ear = h.probe(&show, 0.5, 0.5);
        if kind == Capability::None {
            assert_eq!(ear, 0);
            continue;
        }
        assert_eq!(h.commit(ear), 0);
        let turn = h.step(0);
        assert_eq!((turn.event, turn.physical), (Event::Part.code(), 1));
        let tail = h.probe(&turn, 0.5, 0.5);
        if kind == Capability::Default {
            assert_eq!(tail, 0);
        } else {
            assert_eq!(h.commit(tail), Fx::Spark as i32);
            assert_eq!(h.step(0).physical, 2);
        }
    }
}

#[test]
fn actual_grounded_travel_and_landing_frames_accept_part_presses() {
    for event in [Event::Walk, Event::LandSoft] {
        let mut v = minimal();
        v["actions"].as_array_mut().unwrap().extend([
            json!({"id":"move","frames":[3],"fps":4,"loop":event == Event::Walk,"zones":"moving"}),
            json!({"id":"blink","frames":[4],"fps":4}),
        ]);
        v["zones"]["moving"] = json!([{"part":"ear","rect":[0,0,1,1]}]);
        v["events"]["touch.part.ear"] = json!("blink");
        let name = if event == Event::Walk {
            "travel.walk"
        } else {
            "land.soft"
        };
        v["defaults"][name] = json!("move");
        let h = Replay::preview(&v);
        h.command(13);
        if event == Event::Walk {
            h.command(2);
        } else {
            h.release(0., 624., 0., 0.);
        }
        let f = h.step(0);
        assert_eq!(f.event, event.code());
        assert_ne!(f.zone_set, 0);
        assert_eq!(h.commit(h.probe(&f, 0.5, 0.5)), 0);
        assert_eq!(h.step(0).event, Event::Part.code());
    }
}

/// One 500 ms stationary clip is used intact by touch and the menu.
/// Motion can borrow its first 180 ms without taking its effect or zones.
#[test]
fn a_long_finite_reaction_is_clipped_by_the_motion_window_only() {
    let mut v: Value = serde_json::from_slice(GRID_A).unwrap();
    v["actions"][2]["zones"] = json!("front");
    v["events"]["drag.wait"] = json!("tap");
    v["manual"][0] = json!({"name":"轻拍","clip":"tap"});
    v["reactions"] = json!({"love":{"clip":"tap","fx":"heart"}});
    v["events"]["touch.pat"] = json!({"reaction":"love"});
    let mut p = simulation(&v);
    let clip = p.pack.key(Event::Pat);
    assert_eq!(p.pack.clips[clip].duration, 500);
    assert_eq!(p.pack.binding(Event::Pat).unwrap().fx, Fx::Heart);
    assert_eq!(p.pack.binding(Event::DragWait).unwrap().fx, Fx::None);
    assert!(p.perform(0));
    p.advance(499);
    assert_eq!(p.display().event, Event::Manual.code());
    p.advance(1);
    assert_eq!(p.display().event, Event::Front.code());
    p.drag(340., 240.);
    p.advance(1199);
    assert_eq!(p.display().event, Event::Hold.code());
    p.advance(1);
    assert_eq!(p.display().event, Event::DragWait.code());
    assert_eq!(p.display().clip as usize, clip);
    assert_eq!(p.display().zone_set, 0);
    assert_eq!(p.frame().tile, 3);
    p.advance(179);
    assert_eq!((p.frame().tile, p.frame().next_ms), (2, 1));
    assert_eq!(p.display().event, Event::DragWait.code());
    p.advance(1);
    assert_eq!(p.display().event, Event::Hold.code());
    assert_eq!(p.display().zone_set, 0);
    assert_eq!(p.display().flags & TAPPABLE, 0);
    assert!(p.reward_due());
}

#[test]
fn grids_keep_a_single_stationary_three_start_trace() {
    for (bytes, extended) in [(GRID_A, false), (GRID_B, true)] {
        let pack = Arc::new(Pack::parse(bytes).unwrap());
        for seed in 0..64 {
            let mut p = Pet::with_pack(pet(seed).profile, Some(AREA), false, pack.clone());
            let start = p.frame();
            let mut starts = Vec::new();
            let mut coverage = Vec::new();
            let mut idle = true;
            for tick in 1..=600 {
                p.advance(100);
                let f = p.display();
                assert_eq!(
                    (f.base.x, f.base.y, f.base.mood),
                    (start.x, start.y, start.mood)
                );
                if f.flags & IDLE == 0 {
                    let id = pack.clips[f.clip as usize].id.as_str();
                    assert!(id == "tap" || (extended && id == "flash"));
                    assert_eq!(f.event, if id == "tap" { 1201 } else { 1202 });
                    if idle {
                        coverage.push(id);
                    }
                }
                idle = f.flags & IDLE != 0;
                if tick == 250 {
                    assert_eq!(coverage.len(), 2);
                    starts = coverage.clone();
                }
                if coverage.len() == 3 {
                    break;
                }
            }
            assert_eq!(coverage.len(), 3);
            assert_eq!(starts.as_slice(), &coverage[..2]);
            assert!(coverage.contains(&"tap"));
            assert_eq!(coverage.contains(&"flash"), extended);
        }
    }
}

#[test]
fn array_playback_rotates_by_seed_while_reporting_the_actual_clip_and_zone() {
    let mut data: Value = serde_json::from_slice(GRID_A).unwrap();
    data["actions"][1]["zones"] = json!("front");
    data["events"]["idle.look"] = json!(["blink", "tap"]);
    let mut p = simulation(&data);
    assert_eq!(p.pack.key(Event::IdleLook), 1);
    let start = p.frame();
    for k in 0..8 {
        let mut waited = 0;
        while p.display().flags & IDLE != 0 {
            let dt = p.frame().next_ms;
            assert!(dt > 0);
            waited += dt;
            assert!(waited <= 20000);
            p.advance(dt);
        }
        let f = p.display();
        let (clip, tile, zone, duration) = if k % 2 == 0 {
            (2, 3, 0, 500)
        } else {
            (1, 4, 1, 400)
        };
        assert_eq!(
            (f.event, f.clip, f.base.tile, f.zone_set),
            (1201, clip, tile, zone)
        );
        assert_eq!(
            (f.base.x, f.base.y, f.base.mood),
            (start.x, start.y, start.mood)
        );
        p.advance(duration - 1);
        assert_eq!((p.display().clip, p.frame().next_ms), (clip, 1));
        p.advance(1);
        assert_ne!(p.display().flags & IDLE, 0);
    }
}
