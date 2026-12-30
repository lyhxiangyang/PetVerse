use super::{Capability, Event, Value, assert_orphan_rejected, ear_group, json, minimal, parse};
use crate::tests::roam::fictional;

fn code(v: &Value) -> i32 {
    parse(v).expect_err("accepted invalid manifest").0
}

#[test]
fn lift_requires_each_direct_phase_and_the_exact_clock() {
    for group in ["fly", "hop"] {
        let base = fictional(group == "fly", group == "hop");
        let pack = parse(&base).unwrap();
        let first = if group == "fly" { 1601 } else { 1604 };
        for (i, phase) in ["ready", "up", "down"].iter().enumerate() {
            let key = format!("roam.{group}.{phase}");
            let e = Event::from_code(first + i as u32).unwrap();
            assert_eq!(pack.capability(e), Capability::Direct);
            assert_eq!(pack.key(e), i + 1);
            let mut v = base.clone();
            v["events"].as_object_mut().unwrap().remove(&key);
            assert_eq!(code(&v), -6);
            let mut v = base.clone();
            v["defaults"][&key] = v["events"][&key].clone();
            assert_eq!(code(&v), -6);
            let mut v = base.clone();
            v["reactions"]["r"] = json!({"clip":v["events"][&key],"fx":"none"});
            v["events"][&key] = json!({"reaction":"r"});
            assert_eq!(code(&v), -6);
            v["events"][&key] = json!(["sail1"]);
            assert_eq!(code(&v), -6);
            v["events"][&key] = json!("missing");
            assert_eq!(code(&v), -5);
            for (attr, value) in [
                ("loop", json!(i != 1)),
                ("acceptWindowMs", json!([10, 50])),
                ("stepFrames", json!(2)),
                ("gait", json!({"startOrder":[0,1]})),
                ("autoJoin", json!({"limit":1,"fps":60})),
            ] {
                let mut v = base.clone();
                v["transitions"] = json!({"path":[15],"poses":{"front":0}});
                v["actions"][i + 1][attr] = value;
                assert_eq!(code(&v), -6, "{key} {attr}");
            }
        }
        let mut v = base.clone();
        for ms in [619, 621, 940] {
            v["actions"][1]["ms"] = json!([310, ms - 310]);
            assert_eq!(code(&v), -6);
        }
        let mut v = base;
        v["actions"][3]["ms"] = json!([1000, 1000]);
        assert!(parse(&v).is_ok());
        v["actions"][3]["ms"] = json!([1000, 1001]);
        assert_eq!(code(&v), -6);
    }
}

#[test]
fn idle_arrays_are_bounded_per_intent_deduplicated_and_ordered() {
    let mut v = minimal();
    for n in 0..9 {
        v["actions"].as_array_mut().unwrap().push(json!({
            "id": format!("v{n}"), "frames":[1,2], "ms":[80,100]
        }));
    }
    v["events"]["idle.play"] = json!(["v2", "v1"]);
    v["events"]["idle.hop"] = json!(["v0", "v3", "v4"]);
    v["events"]["idle.wave"] = json!(["v5", "v6", "v7"]);
    v["events"]["idle.rest"] = json!("tap");
    v["defaults"]["idle.play"] = json!("tap"); // hidden and compatible
    v["manual"] = json!([{"name":"招呼","clip":"v2"}]);
    let p = parse(&v).unwrap();
    assert_eq!(p.capability(Event::IdlePlay), Capability::Direct);
    assert_eq!(p.clips[p.key(Event::IdlePlay)].id, "v2");
    let ids: Vec<_> = p
        .activities
        .iter()
        .map(|item| {
            assert_eq!(item.previous, item.event == Event::IdleRest);
            p.clips[item.clip].id.as_str()
        })
        .collect();
    assert_eq!(ids, ["v2", "v1", "tap", "v0", "v3", "v4", "v5", "v6", "v7"]);
    for (table, key, value, error) in [
        ("events", "idle.roll", json!("v8"), -4),
        ("events", "idle.look", json!(["v1"]), -6),
        ("events", "idle.play", json!(["v2", "v2"]), -6),
        ("events", "idle.play", json!([]), -4),
        ("events", "idle.play", json!(["v2", "absent"]), -5),
        ("events", "idle.play", json!(["v2",{"reaction":"r"}]), -6),
        ("events", "idle.play", json!(["v2", "sit"]), -6),
        (
            "events",
            "idle.play",
            json!(["v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7", "v8"]),
            -4,
        ),
        ("events", "touch.pat", json!(["v2"]), -6),
        ("defaults", "idle.play", json!(["v2"]), -6),
        ("defaults", "idle.play", json!("missing"), -5),
        ("defaults", "idle.play", json!("sit"), -6),
    ] {
        let mut bad = v.clone();
        bad["reactions"]["r"] = json!({"clip":"v1","fx":"none"});
        bad[table][key] = value;
        assert_eq!(code(&bad), error, "{table} {key}");
    }
    v["events"]["idle.play"] = json!(["v2", "v1", "v0", "v3", "v4", "v5", "v6", "v7"]);
    for event in ["idle.hop", "idle.wave"] {
        v["events"].as_object_mut().unwrap().remove(event);
    }
    assert_eq!(parse(&v).unwrap().activities.len(), 9);
}

#[test]
fn official_idle_clips_require_space_for_the_first_beat_and_no_implicit_manual_grant() {
    use crate::pack::QINGYA;
    let mut v: Value = serde_json::from_slice(QINGYA).unwrap();
    assert_eq!(v["events"]["idle.play"], json!(["raindrop", "canopy"]));
    assert_eq!(v["events"]["idle.wave"], json!(["wave", "post"]));
    assert_eq!(v["actions"][26]["id"], "canopy");
    assert_eq!(v["actions"][26]["autoJoin"], json!({"limit":4,"fps":50}));
    let mut bad = v.clone();
    // A 16 ms remainder can fit between two 60 Hz samples. This timing
    // is legal for external packs but no longer an official manifest.
    bad["actions"][26]["autoJoin"]["fps"] = json!(48);
    assert!(!crate::pack::is_bundled(parse(&bad).unwrap().stamp()));
    bad["actions"][26]["autoJoin"]["fps"] = json!(24);
    let err = parse(&bad).unwrap_err();
    assert_eq!((err.0, err.1), (-6, "join obscures first frame"));
    // An external definition may reorder clips, but cannot inherit SINGLE
    // authorization or acquire extra idle variants from the manual array.
    v["events"]["idle.play"] = json!(["canopy", "raindrop"]);
    let reordered = parse(&v).unwrap();
    assert!(!crate::pack::is_bundled(reordered.stamp()));
    assert_eq!(reordered.key(Event::IdlePlay), 26);
    v["events"]["idle.play"] = json!("raindrop");
    v["events"]["idle.wave"] = json!("wave");
    let stripped = parse(&v).unwrap();
    assert_eq!(stripped.activities.len(), 9);
    assert_eq!(stripped.text(7, 1), Some("撑伞"));
    assert_eq!(stripped.text(7, 3), Some("寄晴信"));
    assert!(
        stripped
            .activities
            .iter()
            .all(|a| !matches!(a.clip, 26 | 31))
    );
}

#[test]
fn only_reachable_variants_contribute_part_zones() {
    let mut v = minimal();
    v["zones"]["ear"] = ear_group();
    v["events"]["touch.part.ear"] = json!("tap");
    v["actions"][1]["zones"] = json!("ear");
    v["events"]["idle.look"] = json!(["tap", "blink"]);
    let p = parse(&v).unwrap();
    assert_eq!(p.capability(Event::Part), Capability::Direct);
    assert_eq!(p.key(Event::IdleLook), 2);
    assert_eq!(p.activities[1].clip, 1);
    v["events"]["idle.look"] = json!(["tap"]);
    v["defaults"]["idle.look"] = json!("blink");
    assert_orphan_rejected(&v);
}
