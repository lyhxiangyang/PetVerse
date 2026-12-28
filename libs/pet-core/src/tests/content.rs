//! Synthetic packs and clocks exercise behavior without touching the desktop.
use super::motion::{AREA, pet};
use super::{GRID_A, GRID_B};
use crate::{
    action::Event,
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
    v["actions"] = json!([{"id":"stay","frames":[5],"fps":2}]);
    v["events"] = json!({"pose.sit":"stay"});
    for k in ["manual", "autonomy", "zones", "replies"] {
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
        (5, 0, IDLE | TAPPABLE)
    );
    assert!(!p.gesture(Event::Walk));
    assert!(!p.gesture(Event::Run));
    assert!(!p.perform(0));
    assert!(!p.legacy(21));
    p.hover(true);
    p.advance(u32::MAX);
    assert_eq!(p.display(), start);
    assert!(p.touch(Event::Wing));
    assert_ne!(p.display().flags & PAT, 0);
    p.advance(700);
    assert_eq!(p.display(), start);
    p.drag(330., 100.);
    assert_ne!(p.display().flags & HELD, 0);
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
    for (dt, tile, next) in [(1, 0, 20), (20, 2, 250), (299, 2, 1), (1, 2, 1)] {
        p.advance(dt);
        let frame = p.frame();
        assert_eq!((frame.tile, frame.next_ms), (tile, next));
    }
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
        let mut previous = None;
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
                if n == 2 {
                    assert_ne!(previous, Some(f.clip));
                }
                previous = Some(f.clip);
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
        assert!(count > 24 && p.reward_due());
    }
}

#[test]
fn a_custom_source_cannot_gain_invitation_privileges_from_its_art() {
    let mut v: Value = serde_json::from_slice(BUNDLED).unwrap();
    let offer = v["events"]["invite.offer"].clone();
    v["events"]["custom.encore"] = offer;
    v["manual"] = json!([{"label":"Encore","event":"custom.encore"}]);
    let mut p = simulation(&v);
    assert!(p.perform(0));
    p.advance(417);
    let frame = p.display();
    assert_eq!(frame.base.tile, 140);
    assert_eq!(frame.flags & (INVITING | CAN_ACCEPT), 0);
    assert!(p.pat());
    assert_ne!(p.display().flags & PAT, 0);
}

#[test]
fn losing_hover_before_the_gate_preserves_the_prior_clock_and_seed() {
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
        assert_eq!(a.display(), b.display());
        for dt in [1, 37, 250, 1500, 12345, 80000] {
            a.advance(dt);
            b.advance(dt);
            assert_eq!(a.display(), b.display());
        }
    }
}

#[test]
fn press_and_explicit_input_cancel_candidates_without_advancing_the_clock() {
    let mut s = crate::Session::open(":memory:").unwrap();
    s.pet = Some(pet(911));
    s.event(14);
    let f = s.step(199);
    let ticket = unsafe {
        crate::api::pv_probe_touch((&mut s as *mut crate::Session).cast(), &f, 0.43, 0.42)
    };
    assert_ne!(ticket, 0);
    assert_eq!(s.step(1).flags & (HOVER_PENDING | HOVER_GREETING), 0);
    s.event(15);
    s.event(14);
    assert_ne!(s.step(0).flags & HOVER_PENDING, 0);
    s.event(3);
    assert_eq!(s.step(1).flags & HOVER_PENDING, 0);
    unsafe {
        assert!(crate::api::pv_commit_touch((&mut s as *mut crate::Session).cast(), ticket) < 0);
    }
    s.event(15);
    s.event(14);
    assert_ne!(s.step(200).flags & HOVER_GREETING, 0);
    assert_ne!(s.step(1000).flags & INVITING, 0);
}

#[test]
fn overlaps_boundaries_and_final_mirror_use_the_displayed_zone_set() {
    let mut v: Value = serde_json::from_slice(GRID_B).unwrap();
    v["zones"]["front"] = json!([
        {"event":"custom.flash","rect":[0.25,0.25,0.5,0.5],"closed":[false,true,true,false]},
        {"event":"touch.pat","rect":[0,0,1,1]}
    ]);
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
        assert_eq!(matches!(t, Touch::Region(Some(_))), select);
    }
    let target = pack.touch(zone, true, 0.625, 0.25);
    assert_eq!(p.commit(target), Some(false));
    assert_eq!(p.display().physical, 6);
    assert_eq!(p.display().zone_set, 0);
}

#[test]
fn fallback_rise_and_glide_obey_flight_phase_without_recalculating_physics() {
    let mut v: Value = serde_json::from_slice(GRID_A).unwrap();
    v["events"]["air.rise"] = json!("tap");
    let mut p = simulation(&v);
    let mut q = pet(17);
    for pet in [&mut p, &mut q] {
        pet.drag(400., 624.);
        pet.release_2d(640., -640.);
    }
    for dt in [0, 319, 1, 59, 1, 120, 320, 200] {
        p.advance(dt);
        q.advance(dt);
        let (a, b) = (p.frame(), q.frame());
        assert_eq!((a.x, a.y, a.facing_left), (b.x, b.y, b.facing_left));
        if b.action == 6 {
            assert_eq!(p.display().clip, 2);
        }
        if b.action == 7 {
            assert_eq!(p.display().clip, 1);
        }
        if dt == 319 {
            assert_eq!(a.next_ms, 1);
        }
    }
}

#[test]
fn only_the_explicit_climb_uses_grouped_frames_of_a_shared_clip() {
    let frames = [5, 1, 2, 0, 3, 4];
    for n in [2, 3, 6] {
        let mut v = minimal();
        v["actions"][0] = json!({"id":"stay","frames":frames,"fps":7,"loop":true,"stepFrames":n});
        v["events"]["edge.climb"] = json!("stay");
        v["events"]["drag.hold"] = json!("stay");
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
fn ordinary_clips_and_missing_climb_keep_their_own_beat_even_while_gripping() {
    for (bound, clip) in [
        (
            false,
            json!({"id":"stay","frames":[5,1,2,0],"fps":10,"loop":true,"stepFrames":2}),
        ),
        (
            true,
            json!({"id":"stay","frames":[5,1,2,0],"fps":10,"loop":true}),
        ),
        (
            true,
            json!({"id":"stay","frames":[5,1,2,0],"ms":[100,100,100,150],"loop":true}),
        ),
    ] {
        let mut v = minimal();
        v["actions"][0] = clip;
        if bound {
            v["events"]["edge.climb"] = json!("stay");
        }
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
