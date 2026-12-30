use super::super::{omit, parse, preview};
use super::*;
use crate::{
    action::{Capability, Event},
    tests::{GRID_A, GRID_B, roam::fictional},
};
use serde_json::{Value, json};

fn actor() -> Value {
    let mut v = fictional(false, false);
    v["schema"] = json!(7);
    v["transitions"] = json!({"path":[0],"poses":{"front":0}});
    v["actions"].as_array_mut().unwrap().extend([
        json!({"id":"catch","frames":[1,2,0],"ms":[80,80,140],"reduced":5}),
        json!({"id":"gone","frames":[3,4,0],"ms":[330,360,1110],"reduced":6}),
    ]);
    v["events"]["bubble.lift"] = json!("catch");
    v["events"]["bubble.pop"] = json!("gone");
    v
}

#[test]
fn a_bubble_only_pack_needs_no_body_parts_drum_speech_or_window_skills() {
    let mut v = actor();
    v["cellMap"] = json!([0, 4, 2, 3, 1, 7, 6]);
    let p = parse(&v).unwrap();
    assert!(p.chains.is_empty() && p.menu.is_empty() && p.activities.is_empty());
    assert_eq!(p.used.iter().filter(|&&x| x).count(), 7);
    for event in Event::ALL {
        let capability = p.capability(event);
        assert_eq!(
            capability == Capability::Direct,
            matches!(event, Event::Front | Event::BubbleLift | Event::BubblePop)
        );
    }
    for reduced in [false, true] {
        let h = preview(&v);
        if reduced {
            h.command(9);
        }
        assert_eq!(h.step(0).base.next_ms, 0);
        let t = open(&h);
        send(&h, t, 0, FIXED);
        send(&h, t, 1, WIND);
        let f = h.step(0);
        assert_eq!(f.event, 1901);
        assert_eq!(f.physical, if reduced { 7 } else { 4 });
        assert_eq!(f.base.next_ms, if reduced { 300 } else { 80 });
        assert_eq!(h.step(80).physical, if reduced { 7 } else { 2 });
        assert_eq!(h.step(220).base.next_ms, 12_000);
        send(&h, t, 1, FIXED);
        let f = h.step(2400);
        assert_eq!(f.event, 1902);
        assert_eq!(f.physical, if reduced { 6 } else { 3 });
        assert_eq!(f.base.next_ms, if reduced { 1800 } else { 330 });
        assert_eq!(h.step(1800).base.next_ms, 12_000);
        assert_eq!(h.step(12_000).base.next_ms, 0);
        assert_eq!(state(&h).phase, CLOSED);
    }
}

#[test]
fn optional_group_is_absent_on_schema_six_and_seven_without_either_binding() {
    for data in [GRID_A, GRID_B, BUNDLED, QINGYA] {
        let mut v: Value = serde_json::from_slice(data).unwrap();
        if v["schema"] == 7 {
            // Keep both lookalike action ids but remove the actual grants.
            omit(&mut v, "bubble.lift");
            omit(&mut v, "bubble.pop");
        }
        let p = parse(&v).unwrap();
        for e in [Event::BubbleLift, Event::BubblePop] {
            assert_eq!(p.capability(e), Capability::None);
            assert_eq!(p.binding(e), None);
        }
        let h = preview(&v);
        assert_eq!(state(&h), PvBubbleState::default());
        reject(&h, 0, 0, OPEN, REJECTED);
        h.command(9);
        assert_eq!(state(&h).flags, REDUCED);
        reject(&h, 0, 0, OPEN, REJECTED);
    }
    let mut empty = fictional(false, false);
    empty["schema"] = json!(7);
    let h = preview(&empty);
    assert_eq!(state(&h), PvBubbleState::default());
    reject(&h, 0, 0, OPEN, REJECTED);
    assert_eq!(h.step(60_000).base.next_ms, 0);
}

#[test]
fn incomplete_default_reaction_and_shared_bindings_fail_even_when_shadowed() {
    let mut old = actor();
    old["schema"] = json!(6);
    assert_eq!(parse(&old).unwrap_err(), -6);
    for (key, clip) in [("bubble.lift", "catch"), ("bubble.pop", "gone")] {
        let mut v = actor();
        let removed = omit(&mut v, key);
        assert_eq!(parse(&v).unwrap_err(), -6);
        v["defaults"][key] = removed;
        assert_eq!(parse(&v).unwrap_err(), -6);
        v["events"][key] = json!(clip);
        assert_eq!(parse(&v).unwrap_err(), -6);
        for slot in ["events", "defaults"] {
            for name in [
                "touch.pat",
                "idle.look",
                "answer.cozy",
                "chat.greet",
                "echo.first",
            ] {
                let mut v = actor();
                v[slot][name] = json!(clip);
                assert_eq!(parse(&v).unwrap_err(), -6, "{slot}, {name}");
            }
        }
        let mut v = actor();
        v["events"][key] = json!([clip]);
        assert_eq!(parse(&v).unwrap_err(), -6);
        let mut v = actor();
        v["manual"] = json!([{"name":"玩","clip":clip}]);
        assert_eq!(parse(&v).unwrap_err(), -6);
        let mut v = actor();
        v["reactions"]["unused"] = json!({"clip":clip});
        assert_eq!(parse(&v).unwrap_err(), -6);
        v["events"][key] = json!({"reaction":"unused"});
        assert_eq!(parse(&v).unwrap_err(), -6);
        let mut v = actor();
        v["events"]["bubble.lift"] = json!(clip);
        v["events"]["bubble.pop"] = json!(clip);
        assert_eq!(parse(&v).unwrap_err(), -6);
    }
}

#[test]
fn exact_duration_and_real_cell_rules_cover_rate_and_explicit_timing() {
    for (first, second, tail, valid) in [
        (80, 80, 140, true),
        (79, 80, 500, false),
        (80, 79, 500, false),
        (80, 80, 139, false),
        (1200, 500, 100, true),
        (1200, 500, 101, false),
    ] {
        let mut v = actor();
        v["actions"][1]["ms"] = json!([first, second, tail]);
        assert_eq!(parse(&v).is_ok(), valid);
    }
    let mut v = actor();
    v["actions"][1] = json!({"id":"catch","frames":[1,2,0,1],"fps":12});
    parse(&v).unwrap();
    v["actions"][1]["fps"] = json!(13);
    assert_eq!(parse(&v).unwrap_err(), -6);
    let mut v = actor();
    v["actions"][1] = json!({"id":"catch","frames":[1],"ms":[500]});
    assert_eq!(parse(&v).unwrap_err(), -6);
    for index in [1, 2] {
        for (key, value) in [
            ("loop", json!(true)),
            ("mirror", json!("never")),
            ("pose", json!("front")),
            ("zones", json!("body")),
            ("autoJoin", json!({"limit":1,"fps":20})),
            ("manualJoin", json!({"limit":1,"fps":20})),
            ("frames", json!([1, 1, 2])),
            ("reduced", json!(16)),
            ("stepFrames", json!(3)),
            ("gait", json!({"startOrder":[0]})),
        ] {
            let mut v = actor();
            v["zones"]["body"] = json!([{"part":"a","rect":[0.1,0.2,0.3,0.4]}]);
            v["actions"][index][key] = value;
            assert!(parse(&v).is_err(), "{index}, {key}");
        }
        let mut alias = actor();
        alias["cellMap"] = json!([0, 1, 2, 3, 4, 5, 6]);
        alias["cellMap"][2 * index] = alias["cellMap"][2 * index - 1].clone();
        assert_eq!(parse(&alias).unwrap_err(), -6);
    }
}
