use super::*;

#[test]
fn both_schema_versions_allow_no_chain_without_granting_ends() {
    for bytes in [super::super::GRID_A, super::super::GRID_B] {
        for schema in [6, 7] {
            let mut v: Value = serde_json::from_slice(bytes).unwrap();
            v["schema"] = json!(schema);
            let p = Pack::parse(&serde_json::to_vec(&v).unwrap()).unwrap();
            assert_eq!(p.info.schema, schema);
            assert!(p.chains.is_empty());
            let h = Replay::preview(&v);
            h.command(13);
            enable(&h);
            h.step(1000);
            empty(&h);
        }
    }
}

fn parse(v: &Value) -> Result<Pack, i32> {
    Pack::parse(&serde_json::to_vec(v).unwrap()).map_err(|e| e.0)
}

#[track_caller]
fn rejects(v: &Value) {
    assert!(parse(v).is_err(), "admitted a broken chain {v}");
}

fn subset(pair: bool, repeat: bool) -> Value {
    let mut v = actor();
    v["chains"]
        .as_array_mut()
        .unwrap()
        .retain(|r| if r["from"] == r["to"] { repeat } else { pair });
    if !repeat && !pair {
        v.as_object_mut().unwrap().remove("chains");
    }
    for (name, wanted) in [("chain.pair", pair), ("chain.repeat", repeat)] {
        if !wanted {
            v["events"].as_object_mut().unwrap().remove(name);
        }
    }
    v
}

#[test]
fn chain_groups_are_independent_and_schema_six_has_neither_extension() {
    use crate::action::{Capability, Event};
    for pair in [true, false] {
        for repeat in [true, false] {
            let mut v = subset(pair, repeat);
            let pack = parse(&v).unwrap();
            assert_eq!(pack.info.schema, 7);
            for (event, name, clip, wanted) in [
                (Event::ChainPair, "chain.pair", "end", pair),
                (Event::ChainRepeat, "chain.repeat", "again", repeat),
            ] {
                assert_eq!(
                    pack.capability(event),
                    if wanted {
                        Capability::Direct
                    } else {
                        Capability::None
                    }
                );
                let mut wrong = v.clone();
                if wanted {
                    wrong["events"].as_object_mut().unwrap().remove(name);
                } else {
                    wrong["events"][name] = json!(clip);
                }
                rejects(&wrong);
                wrong["schema"] = json!(6);
                rejects(&wrong);
            }
            v["schema"] = json!(6);
            assert_eq!(parse(&v).is_ok(), !pair && !repeat);
        }
    }
    let mut no_parts = super::super::roam::fictional(false, false);
    no_parts["schema"] = json!(7);
    let h = Replay::preview(&no_parts);
    h.command(13);
    enable(&h);
    assert_eq!(h.step(u32::MAX).base.next_ms, 0);
    assert_eq!(probe(&h, 0.1, 0.2), 0);
    empty(&h);
}

#[test]
fn both_endpoints_require_selected_direct_reachable_finite_clips() {
    for key in ["touch.part.a", "touch.part.b"] {
        let mut v = actor();
        let original = v["events"].as_object_mut().unwrap().remove(key).unwrap();
        rejects(&v);
        v["defaults"][key] = json!("shared");
        rejects(&v);
        v["events"][key] = original;
        parse(&v).unwrap();
        v["events"][key] = json!("sit");
        rejects(&v);
        v["events"][key] = json!({"fx":"spark"});
        rejects(&v);
        v["events"][key] = json!({"reaction":"missing"});
        rejects(&v);
    }
    let mut v = actor();
    v["reactions"]["glow"] = json!({"fx":"spark"});
    rejects(&v);
    let mut v = actor();
    v["actions"][1]["loop"] = json!(true);
    rejects(&v);
    let mut v = actor();
    v["actions"][0].as_object_mut().unwrap().remove("zones");
    v["actions"][1]["zones"] = json!("body");
    rejects(&v);
    let mut v = actor();
    v["zones"]["body"]
        .as_array_mut()
        .unwrap()
        .insert(0, json!({"part":"veil","rect":[0.1,0.1,0.31,0.41]}));
    // c targets a, remove that rule to isolate an entirely hidden source.
    v["chains"].as_array_mut().unwrap().pop();
    rejects(&v);
    v["zones"]["body"][0]["rect"][2] = json!(0.3);
    // The exposed closed edge is still a real hit.
    parse(&v).unwrap();
}

#[test]
fn anchors_obey_exact_first_hit_and_strict_marks_keys_and_counts() {
    for field in ["from", "to", "at", "mark"] {
        let mut v = actor();
        v["chains"][0].as_object_mut().unwrap().remove(field);
        rejects(&v);
    }
    for (field, value) in [
        ("from", json!("bad")),
        ("to", json!("missing")),
        ("extra", json!(1)),
        ("mark", json!("Feather")),
        ("mark", json!("unknown")),
        ("mark", json!(1)),
        ("at", json!([1, 0.2])),
        ("at", json!([-0.1, 0.25])),
        ("at", json!([0.4, 0])),
        ("at", json!([0.4, 1.1])),
        ("at", json!([0.5, 0.25])),
        ("at", json!([0.65, 0.25])),
        ("at", json!([0.4])),
        ("at", json!([0.4, 0.25, 0.1])),
        ("at", json!(["0.4", 0.25])),
    ] {
        let mut v = actor();
        v["chains"][0][field] = value;
        rejects(&v);
    }
    let mut v = actor();
    v["chains"][2]["from"] = json!("a");
    rejects(&v);
    let mut v = actor();
    v["zones"]["body"][0]["closed"][2] = json!(false);
    rejects(&v);
    let mut v = actor();
    let group = v["zones"]["body"].as_array_mut().unwrap();
    let cover = json!({"part":"veil","rect":[0.8,0.1,0.9,0.4]});
    group.push(cover.clone());
    parse(&v).unwrap();
    v["zones"]["body"].as_array_mut().unwrap().insert(0, cover);
    rejects(&v);
    for invalid in [json!([]), json!({}), json!("a"), json!([42])] {
        let mut v = subset(false, false);
        v["chains"] = invalid;
        rejects(&v);
    }
    let mut v = subset(false, false);
    v["events"]["chain.pair"] = json!("end");
    v["chains"] = json!([]);
    for i in 0..17 {
        let name = format!("part{i}");
        let y = 0.45 + f64::from(i) * 0.01;
        v["zones"]["body"]
            .as_array_mut()
            .unwrap()
            .push(json!({"part":name, "rect":[0.6,y,0.8,y+0.01]}));
        v["events"][format!("touch.part.{name}")] = json!("shared");
        v["chains"]
            .as_array_mut()
            .unwrap()
            .push(json!({"from":name,"to":"a","mark":"ring","at":[0.2,0.25]}));
        if i == 15 {
            assert_eq!(parse(&v).unwrap().chains.len(), 16);
        }
    }
    assert_eq!(parse(&v).unwrap_err(), -4);
}

#[test]
fn endings_have_exclusive_roles_two_real_beats_and_exact_durations() {
    for (i, name) in [(2, "chain.pair"), (3, "chain.repeat")] {
        for (first, second, total, ok) in [
            (60, 80, 550, true),
            (180, 80, 1800, true),
            (59, 80, 550, false),
            (181, 80, 550, false),
            (100, 79, 550, false),
            (100, 80, 549, false),
            (100, 80, 1801, false),
        ] {
            let mut v = actor();
            v["actions"][i]["ms"] = json!([first, second, total - first - second]);
            assert_eq!(parse(&v).is_ok(), ok);
        }
        for (key, value) in [
            ("loop", json!(true)),
            ("mirror", json!("never")),
            ("zones", json!("body")),
            ("pose", json!("front")),
            ("manualJoin", json!({"limit":1,"fps":60})),
            ("autoJoin", json!({"limit":1,"fps":60})),
            ("frames", json!([1, 1, 5])),
        ] {
            let mut v = actor();
            v["transitions"] = json!({"path":[0],"poses":{"front":0}});
            v["actions"][i][key] = value;
            rejects(&v);
        }
        let mut v = actor();
        v["cellMap"] = json!([0, 1, 2, 3, 4, 1, 2]);
        rejects(&v);
        for bad in [
            json!("shared"),
            json!(["end"]),
            json!({"reaction":"glow"}),
            json!("missing"),
        ] {
            let mut v = actor();
            v["events"][name] = bad;
            rejects(&v);
        }
        let mut v = actor();
        let key = v["events"][name].clone();
        v["defaults"][name] = key.clone();
        rejects(&v);
        v["events"].as_object_mut().unwrap().remove(name);
        rejects(&v);
        let mut v = actor();
        v["reactions"]["borrow"] = json!({"clip":key});
        rejects(&v);
        let mut v = actor();
        v["manual"] = json!([{"name":"同名","clip":key}]);
        rejects(&v);
        let mut v = actor();
        v["events"]["chain.pair"] = key.clone();
        v["events"]["chain.repeat"] = key;
        rejects(&v);
    }
}
