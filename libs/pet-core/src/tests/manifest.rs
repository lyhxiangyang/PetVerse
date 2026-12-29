use super::{GRID_A, GRID_B};
use crate::{
    action::{Capability, Event, Fx, OfferTiming},
    pack::{BUNDLED, MenuTarget, Pack, Touch},
};
use serde_json::{Value, json};

#[test]
fn compiled_geometry_and_semantic_codes() {
    let star = Pack::parse(BUNDLED).unwrap();
    assert_eq!(
        (star.info.columns, star.info.rows, star.info.logical_count),
        (11, 20, 226)
    );
    let original = [
        "idle.stand",
        "touch.swat",
        "walk.edge",
        "touch.pat",
        "drag.hold",
        "fall",
        "h.glide",
        "land",
        "idle.look",
        "h.starplay",
        "idle.rest",
        "edge.peek",
        "edge.climb",
        "edge.hang",
        "idle.front",
        "idle.loaf",
        "touch.hover",
        "run.edge",
        "h.pounce",
        "touch.highfive",
        "touch.answer",
        "idle.wash",
        "idle.yawn",
        "play.roll",
        "h.flutter",
        "h.sneeze",
    ];
    assert!(
        star.clips
            .iter()
            .take(26)
            .map(|c| c.id.as_str())
            .eq(original)
    );
    assert_eq!(
        star.offer,
        Some(OfferTiming {
            open: 417,
            close: 3300,
            end: 3717,
            hit_end: 500
        })
    );
    assert_eq!(star.info.menu_count, 6);
    assert!(matches!(star.menu[0].target, MenuTarget::Invite));
    assert_eq!(star.text(7, 0), None);
    assert_eq!(star.text(7, 1), Some("洗脸"));
    assert_eq!(star.text(8, 19), Some("touch.highfive"));
    for field in [0, 5, 6, 9, 10, 11, u32::MAX] {
        assert_eq!(star.text(field, 0), None);
    }
    for data in [BUNDLED, GRID_A, GRID_B] {
        let pack = Pack::parse(data).unwrap();
        assert!(pack.used.iter().all(|&yes| yes));
        assert_eq!(pack.info.schema, 5);
        for (index, clip) in pack.clips.iter().enumerate() {
            assert_eq!(clip.code, index as u32 + 1);
            assert!(clip.sample(0).1 > 0);
            if !clip.looping {
                assert_eq!(
                    clip.sample(u64::from(u32::MAX)).0,
                    *clip.frames.last().unwrap()
                );
            }
        }
    }
    assert_eq!(star.clips[star.key(Event::Front)].id, "idle.front");
}

fn parse(v: &Value) -> Result<Pack, crate::pack::Error> {
    Pack::parse(&serde_json::to_vec(v).unwrap())
}
fn grid_a() -> Value {
    serde_json::from_slice(GRID_A).unwrap()
}

#[test]
fn only_referenced_physical_cells_require_art() {
    let mut v = grid_a();
    v["actions"] = json!([{"id":"sit","frames":[0,1],"fps":4,"loop":true,"reduced":4}]);
    v["cellMap"] = json!([3, 3, 4, 0, 1, 5, 0]);
    v["transitions"] = json!({"path":[2],"poses":{"front":0}});
    v["events"] = json!({"pose.base":"sit"});
    for k in ["manual", "zones", "defaults", "reactions"] {
        v.as_object_mut().unwrap().remove(k);
    }
    assert_eq!(
        parse(&v).unwrap().used,
        [false, true, false, true, true, false]
    );
}

fn rejects(v: &Value) {
    assert!(parse(v).is_err(), "invalid pack passed validation");
}

#[test]
fn activities_use_framework_parameters_in_fixed_order() {
    use crate::pack::Category;
    use Event::*;
    let star = Pack::parse(BUNDLED).unwrap();
    let expected = [
        (
            IdleLook,
            "idle.look",
            Category::Idle,
            32,
            [0, 0, 0],
            0,
            true,
        ),
        (
            IdlePlay,
            "h.starplay",
            Category::Play,
            10,
            [3, 6, 0],
            -12,
            true,
        ),
        (
            IdleRest,
            "idle.rest",
            Category::Rest,
            14,
            [0, 0, 3],
            20,
            true,
        ),
        (
            IdleHop,
            "h.pounce",
            Category::Play,
            14,
            [8, 5, 0],
            -12,
            true,
        ),
        (
            IdleTidy,
            "idle.wash",
            Category::Idle,
            20,
            [0, 0, 6],
            0,
            false,
        ),
        (
            IdleStretch,
            "idle.yawn",
            Category::Rest,
            12,
            [0, 0, 4],
            20,
            false,
        ),
        (
            IdleRoll,
            "play.roll",
            Category::Play,
            12,
            [5, 6, 0],
            -12,
            false,
        ),
        (
            IdleWave,
            "h.flutter",
            Category::Play,
            12,
            [10, 4, 0],
            -12,
            false,
        ),
        (
            IdleSurprise,
            "h.sneeze",
            Category::Idle,
            20,
            [0, 0, 0],
            0,
            false,
        ),
    ];
    assert_eq!(star.activities.len(), expected.len());
    for (activity, row) in star.activities.iter().zip(expected) {
        assert_eq!(
            (
                activity.event,
                star.clips[activity.clip].id.as_str(),
                activity.category,
                activity.base,
                activity.divisors,
                activity.delta,
                activity.previous
            ),
            row
        );
        assert_eq!(star.binding(activity.event).unwrap().clip, activity.clip);
    }
    let mut v = grid_a();
    let original = parse(&v).unwrap();
    assert_eq!(original.activities.len(), 1);
    assert_eq!(original.activities[0].event, IdleLook);
    v["events"]["idle.play"] = json!("tap");
    rejects(&v);
    v["events"]["idle.play"] = json!("blink");
    let changed = parse(&v).unwrap();
    assert_eq!(changed.activities[1].category, Category::Play);
    assert_eq!(changed.activities[1].delta, -12);
    for bad in [json!("Play"), json!(0), json!(""), json!(null)] {
        v["events"]["idle.play"] = json!({"clip":"blink","category":bad});
        rejects(&v);
    }
}

#[test]
fn reunion_is_optional_independent_of_hover_and_bounded() {
    use Event::*;
    let mut v = grid_a();
    let original = parse(&v).unwrap();
    assert!(original.binding(Hover).is_some());
    assert!(original.binding(ReunionCalm).is_none() && original.binding(ReunionPlay).is_none());
    v["events"]["reunion.calm"] = json!("blink");
    let calm = parse(&v).unwrap();
    assert_eq!(calm.binding(ReunionCalm).unwrap().clip, 1);
    assert_eq!(calm.binding(ReunionPlay), None);
    v["events"]["reunion.play"] = json!("tap");
    assert_eq!(parse(&v).unwrap().binding(ReunionPlay).unwrap().clip, 2);
    for bad in [
        json!("missing"),
        json!("sit"),
        json!({"event":"touch.pat"}),
        json!(null),
    ] {
        v["events"]["reunion.play"] = bad;
        rejects(&v);
    }
    v["events"]["reunion.play"] = json!("blink");
    v["events"].as_object_mut().unwrap().remove("chat.greet");
    v["actions"][1]["ms"] = json!([500, 500, 500, 500]);
    parse(&v).unwrap();
    v["actions"][1]["ms"][3] = json!(501);
    rejects(&v);
    v["actions"][1]["ms"][3] = json!(499);
    parse(&v).unwrap();
}

#[test]
fn strict_utf8_duplicates_even_after_unescaping_and_exact_document_end() {
    let bytes = serde_json::to_string(&grid_a()).unwrap();
    for (old, new) in [
        (r#""schema":5"#, r#""schema":5,"schem\u0061":3"#),
        (
            r#""pose.base":"sit""#,
            r#""pose.base":"sit","pose.base":"sit""#,
        ),
        (r#""frames":[0,2]"#, r#""frames":[0,2],"frames":[0,2]"#),
        (r#""front":["#, r#""front":[],"front":["#),
        (
            r#""touch.part.face":"blink""#,
            r#""touch.part.face":"blink","touch.part.face":"tap""#,
        ),
        (r#""cell":128"#, r#""cell":128.0"#),
    ] {
        let modified = bytes.replace(old, new);
        assert!(modified != bytes, "missing fixture field {old}");
        assert!(Pack::parse(modified.as_bytes()).is_err());
    }
    for bytes in [&[0xff][..], b"", b"null", b"[]", b"{}", b"{", b"0.1e999"] {
        assert!(Pack::parse(bytes).is_err());
    }
    for suffix in [&b"\0"[..], b"{}", b"[]", b"// trailing", b","] {
        assert!(Pack::parse(&[GRID_A, suffix].concat()).is_err());
    }
    assert!(Pack::parse(&[&[0xef, 0xbb, 0xbf][..], GRID_A].concat()).is_err());
    let padded = |n| {
        let mut p = GRID_A.to_vec();
        p.resize(n, b' ');
        p
    };
    assert!(Pack::parse(&padded(1_048_576)).is_ok());
    assert_eq!(Pack::parse(&padded(1_048_577)).unwrap_err().0, -4);
}

#[test]
fn geometry_names_paths_and_numeric_budgets() {
    for (field, value) in [
        ("schema", json!(2)),
        ("schema", json!(3)),
        ("schema", json!(4)),
        ("schema", json!(5.0)),
        ("schema", json!(6)),
        ("script", json!("x")),
        ("atlas", json!("../image.png")),
        ("id", json!("../a")),
        ("id", json!("a..b")),
        ("id", json!("a/b")),
        ("id", json!("a".repeat(65))),
        ("version", json!("1.2")),
        ("version", json!("1.2.00")),
        ("version", json!("01.2.3")),
        ("version", json!("1000000.0.1")),
        ("version", json!("1.2.3.4")),
        ("defaultName", json!("{name}")),
        ("displayName", json!("A\u{202e}B")),
        ("version", json!("1.2.0000000")),
        ("version", json!("+1.2.3")),
        ("defaultName", json!(" ")),
        ("displayName", json!("a\nb")),
        ("defaultName", json!("猫".repeat(25))),
        ("help", json!("a".repeat(2048))),
        ("welcome", json!("🐾".repeat(128))),
        ("facing", json!("back")),
        ("hit", json!("rect")),
        ("cell", json!(0)),
        ("cell", json!(513)),
        ("columns", json!(-1)),
        ("rows", json!(u64::MAX)),
        ("columns", json!(65)),
        ("rows", json!(0)),
        ("baseline", json!(63)),
        ("baseline", json!(129)),
        ("cellMap", json!([])),
        ("cellMap", json!([0, 1, 6])),
        ("cellMap", json!([0, 1])),
        ("cellMap", json!(vec![1; 65537])),
        ("actions", json!([])),
        ("events", json!({})),
        ("replies", json!(null)),
    ] {
        let mut v = grid_a();
        v[field] = value;
        rejects(&v);
    }
    let mut v = grid_a();
    v["columns"] = json!(64);
    v["rows"] = json!(64);
    rejects(&v);
    v["cell"] = json!(64);
    v["baseline"] = json!(32);
    assert_eq!(parse(&v).unwrap().info.physical_count, 4096);
    v["rows"] = json!(65);
    rejects(&v);
    for value in [
        json!("F".repeat(64)),
        json!("a".repeat(63)),
        json!("g".repeat(64)),
        json!(123),
    ] {
        let mut v = grid_a();
        v["sha256"]["atlas.png"] = value;
        rejects(&v);
    }
    let mut v = grid_a();
    v["sha256"]["../other.png"] = json!("a".repeat(64));
    rejects(&v);
}

#[test]
fn action_times_references_and_sources_are_checked_at_load() {
    for (field, value) in [
        ("id", json!("tap")),
        ("id", json!("x/y")),
        ("id", json!("x..y")),
        ("id", json!("x".repeat(65))),
        ("frames", json!([])),
        ("frames", json!([0, 1, 2, 6])),
        ("frames", json!([0, -1, 2, 3])),
        ("frames", json!([0, 1.0, 2, 3])),
        ("frames", json!(vec![0; 4097])),
        ("fps", json!(4)),
        ("loop", json!(true)),
        ("ms", json!([])),
        ("ms", json!([1, 2])),
        ("ms", json!([1, 2, 3, 0])),
        ("ms", json!([1, 2, 3, 60000])),
        ("ms", json!([1, 2, 3, 4.1])),
        ("ms", json!([1, 2, 3, "40"])),
        ("reduced", json!(6)),
        ("legacyAction", json!(20)),
        ("mirror", json!("x")),
        ("zones", json!("unknown")),
        ("pose", json!("front")),
        ("path", json!("foo")),
        ("manualJoin", json!({"limit":1,"fps":60})),
    ] {
        let mut v = grid_a();
        v["actions"][1][field] = value;
        rejects(&v);
    }
    let mut v = grid_a();
    v["actions"][1].as_object_mut().unwrap().remove("ms");
    rejects(&v);
    for fps in [0, 121] {
        let mut v = grid_a();
        v["actions"][0]["fps"] = json!(fps);
        rejects(&v);
    }
    let mut v = grid_a();
    v["actions"][0]["frames"] = json!(vec![1; 61]);
    v["actions"][0]["fps"] = json!(1);
    rejects(&v);
    for event in [
        "other",
        "manual",
        "touch.part",
        "touch.part.extra",
        "touch.part.face.unknown",
        "pose.sit",
        "edge.peek_leave",
        "air.bad",
        "custom.",
        "custom.bad.name",
        "custom.1x",
        "custom.Foo",
        "custom.a/b",
        "invite.offer",
        "invite.hit",
    ] {
        let mut v = grid_a();
        v["events"][event] = json!("tap");
        rejects(&v);
    }
    for (name, event) in [
        ("touch.face", "sit"),
        ("custom.one", "sit"),
        ("drag.hold", "none"),
        ("land", ""),
        ("pose.base", "bad"),
    ] {
        let mut v = grid_a();
        v["events"][name] = json!(event);
        rejects(&v);
    }
    for entry in [
        json!({"label":"A","invite":true}),
        json!({"name":"A","invite":true}),
        json!({"name":"A","event":"land"}),
        json!({"name":"A","clip":"tap","reaction":"x"}),
        json!({"name":"A","clip":"sit"}),
        json!({"name":"A","clip":"tap","legacyEvent":21}),
        json!({"name":"A","clip":"tap","legacyEvent":27}),
        json!({"name":"闪烁","clip":"tap"}),
        json!({"name":"A","clip":"no"}),
        json!({"name":"A","reaction":"missing"}),
        json!({"name":"A"}),
        json!({"name":"A","clip":"tap","text":"hi"}),
        json!({"label":"A","event":"land"}),
        json!({"label":"A","clip":"blink","event":"custom.extra"}),
        json!({"label":"A","event":"custom.none"}),
        json!({"label":"A","clip":"sit"}),
        json!({"label":"A","clip":"tap","legacyEvent":21}),
        json!({"label":"A","clip":"tap","legacyEvent":27}),
        json!({"label":"A","clip":"tap","invite":false}),
        json!({"label":"闪烁","clip":"tap"}),
        json!({"label":"A","clip":"no"}),
    ] {
        let mut v = grid_a();
        v["manual"].as_array_mut().unwrap().push(entry);
        rejects(&v);
    }
    for entry in [
        json!({"clip":"tap","base":1}),
        json!({"clip":"sit","base":1}),
        json!({"clip":"blink","base":0}),
        json!({"clip":"blink","base":10001}),
        json!({"clip":"blink","base":1,"moodDiv":0}),
        json!({"clip":"blink","base":1,"energyDelta":-101}),
        json!({"clip":"blink","base":1,"returnPose":"stand"}),
    ] {
        let mut v = grid_a();
        v["autonomy"] = json!([entry]);
        rejects(&v);
    }
    for entry in [
        json!({"text":""}),
        json!({"text":"{name}{name}"}),
        json!({"text":format!("{}{{name}}","a".repeat(416))}),
        json!({"text":"A","gesture":"invite.offer"}),
        json!({"text":"A","event":"touch.pat"}),
        json!({"text":"A","clip":"tap","gesture":"pose.sit"}),
        json!({"text":"A","clip":"sit"}),
    ] {
        let mut v = grid_a();
        v["replies"] = json!({"greet":[entry]});
        rejects(&v);
    }
    let mut v = grid_a();
    v["replies"] = json!({"greet":[{"text":format!("{}{{name}}","a".repeat(415))}]});
    rejects(&v);
}

#[test]
fn rectangles_transitions_and_gait_have_bounded_indices() {
    for item in [
        json!({"event":"air.glide","rect":[0,0,1,1]}),
        json!({"event":"custom.missing","rect":[0,0,1,1]}),
        json!({"part":"face","rect":[0,0,0,1]}),
        json!({"part":"face","rect":[0,0.5,1,0.4]}),
        json!({"part":"face","rect":[0,0,1,1.01]}),
        json!({"part":"face","rect":[0,0,1,1],"closed":[true,true,false,1]}),
    ] {
        let mut v = grid_a();
        v["zones"]["front"][0] = item;
        rejects(&v);
    }
    for (field, value) in [
        ("path", json!([])),
        ("path", json!([226])),
        ("poses", json!({"front":9})),
        ("turnIndices", json!([8])),
        ("turnIndices", json!([])),
        ("boundary", json!([{"pose":"tuck","toward":"flat","at":9}])),
        ("boundary", json!([{"pose":"tuck","toward":"tuck","at":1}])),
        (
            "cuts",
            json!([{"from":"flat","to":"front","limit":2,"indices":[2,1]}]),
        ),
        (
            "cuts",
            json!([{"from":"flat","to":"front","limit":2,"indices":[0,4]}]),
        ),
    ] {
        let mut v: Value = serde_json::from_slice(BUNDLED).unwrap();
        v["transitions"][field] = value;
        rejects(&v);
    }
    let mut v: Value = serde_json::from_slice(BUNDLED).unwrap();
    for order in [
        json!([]),
        json!([8]),
        json!([1, 3, 5]),
        json!([1, 1]),
        json!([0, 2]),
    ] {
        v["actions"][17]["gait"]["startOrder"] = order;
        rejects(&v);
    }
    let mut v: Value = serde_json::from_slice(BUNDLED).unwrap();
    v["actions"][0]["legacyAction"] = json!(2);
    rejects(&v);
    let mut v: Value = serde_json::from_slice(BUNDLED).unwrap();
    v["actions"][1]["manualJoin"] = json!({"limit":2,"fps":20});
    rejects(&v);
}

#[test]
fn aggregate_limits_are_enforced_before_any_session_is_opened() {
    let mut v = grid_a();
    for i in 0..16 {
        v["actions"]
            .as_array_mut()
            .unwrap()
            .push(json!({"id":format!("pose{i}"),"frames":vec![1;4096],"fps":120}));
    }
    rejects(&v);
    let mut v = grid_a();
    v["manual"] = json!(
        (0..129)
            .map(|i| json!({"clip":"tap","name":i.to_string()}))
            .collect::<Vec<_>>()
    );
    rejects(&v);
    let mut v = grid_a();
    let r = v["zones"]["front"][0].clone();
    for i in 0..32 {
        v["zones"][format!("group{i}")] = json!(vec![r.clone(); 64]);
    }
    rejects(&v);
}

#[test]
fn wall_groups_require_complete_looping_fps_frames() {
    let mut v = grid_a();
    v["events"]["edge.climb"] = json!("climb");
    let base = json!({"id":"climb","frames":[5,1,2,0,3,4],"fps":7,"loop":true,"stepFrames":3});
    let actions = v["actions"].as_array_mut().unwrap();
    let index = actions.len();
    actions.push(base.clone());
    parse(&v).unwrap();
    for invalid in [
        json!(0),
        json!(1),
        json!(-2),
        json!(2.0),
        json!(2.5),
        json!(4),
        json!(7),
        json!("2"),
        json!(null),
        json!(true),
    ] {
        v["actions"][index]["stepFrames"] = invalid;
        rejects(&v);
    }
    v["actions"][index] = base;
    v["actions"][index]["loop"] = json!(false);
    rejects(&v);
    v["actions"][index]["loop"] = json!(true);
    v["events"].as_object_mut().unwrap().remove("edge.climb");
    rejects(&v);
    v["events"]["edge.climb"] = json!("climb");
    v["events"]["drag.hold"] = json!("climb");
    rejects(&v);
    v["events"].as_object_mut().unwrap().remove("drag.hold");
    v["actions"][index].as_object_mut().unwrap().remove("fps");
    v["actions"][index]["ms"] = json!([10, 20, 30, 30, 20, 10]);
    rejects(&v);
    v["actions"][index]
        .as_object_mut()
        .unwrap()
        .remove("stepFrames");
    parse(&v).unwrap();
}

fn minimal() -> Value {
    let mut v = grid_a();
    v["events"] = json!({"pose.base":"sit"});
    v.as_object_mut().unwrap().remove("manual");
    v
}

#[test]
fn uuid_version_and_raw_manifest_identity_are_distinct_from_display_names() {
    use sha2::{Digest, Sha256};
    let a = Pack::parse(GRID_A).unwrap();
    let b = Pack::parse(GRID_B).unwrap();
    assert_ne!(a.stamp().pack_id, b.stamp().pack_id);
    assert_eq!(a.default_name(), b.default_name());
    assert_eq!(a.text(1, 0), Some(a.stamp().pack_id.as_str()));
    assert_eq!(a.text(2, 0), Some("1.0.0"));
    assert_eq!(a.text(3, 0), b.text(3, 0));
    assert_eq!(a.text(4, 0), Some(a.default_name()));
    assert_eq!(a.stamp().version, [1, 0, 0]);
    assert_eq!(
        a.stamp().manifest_sha256,
        <[u8; 32]>::from(Sha256::digest(GRID_A))
    );
    let spaced = Pack::parse(&[GRID_A, b" "].concat()).unwrap();
    assert_eq!(a.stamp().pack_id, spaced.stamp().pack_id);
    assert_ne!(a.stamp().manifest_sha256, spaced.stamp().manifest_sha256);
    let mut v = grid_a();
    v["version"] = json!("999999.1.0");
    assert_eq!(parse(&v).unwrap().stamp().version, [999999, 1, 0]);
    for bad in [
        "not-a-uuid",
        "00000000-0000-0000-0000-000000000000",
        "6030AED3-CEEA-404D-92DA-93AC68652895",
        "6030aed3ceea404d92da93ac68652895",
        "6030aed3-ceea-304d-92da-93ac68652895",
        "6030aed3-ceea-404d-02da-93ac68652895",
        "6030aed3-ceea-404d-92da-93ac68652895 ",
    ] {
        v["packId"] = json!(bad);
        assert_eq!(parse(&v).unwrap_err().0, -6);
    }
}

#[test]
fn rejects_speech_policy_personal_data_and_old_schema_at_all_entry_points() {
    for key in [
        "welcome",
        "welcomeBubble",
        "help",
        "patLabel",
        "acceptLabel",
        "offerHint",
        "replies",
        "speech",
        "bubble",
        "message",
        "template",
        "personality",
        "traits",
        "seed",
        "nickname",
        "instance_id",
        "instanceId",
        "permissions",
        "autonomy",
        "reunion",
        "proactive",
        "behavior",
        "cooldown",
        "weight",
        "reward",
        "gravity",
        "canWalk",
        "id",
        "legacyEvent",
    ] {
        let mut v = grid_a();
        v[key] = json!("forbidden");
        let error = parse(&v).unwrap_err();
        assert_eq!(error.0, -6, "{key}");
        assert!(!error.1.contains("forbidden"));
    }
    for key in [
        "speech",
        "fx",
        "text",
        "weight",
        "reward",
        "cooldown",
        "trigger",
        "gravity",
        "legacyAction",
    ] {
        let mut v = grid_a();
        v["actions"][1][key] = json!(1);
        rejects(&v);
    }
    for schema in [json!(1), json!(2), json!(3), json!(4), json!(6), json!("5")] {
        let mut v = grid_a();
        v["schema"] = schema;
        v["welcome"] = json!("legacy");
        assert_eq!(parse(&v).unwrap_err().0, -3);
    }
    for key in [
        "schema",
        "packId",
        "version",
        "defaultName",
        "displayName",
        "cell",
        "columns",
        "rows",
        "baseline",
        "sha256",
        "actions",
        "events",
    ] {
        let mut v = grid_a();
        v.as_object_mut().unwrap().remove(key);
        rejects(&v);
    }
}

#[test]
fn capabilities_distinguish_author_grants_from_safe_picture_fallbacks() {
    use Event::*;
    let mut v = minimal();
    let pack = parse(&v).unwrap();
    assert_eq!(Event::COUNT, 82);
    for event in Event::ALL {
        let expected = match event {
            Front => Capability::Direct,
            Hold | Fall | Rise | Land | LandEntry | LandPlaceLedge | LandCatchLedge | LandClimb
            | LandHard | LandGlide | LandSoft | LandThrow => Capability::SafePose,
            _ => Capability::None,
        };
        assert_eq!(pack.capability(event), expected, "{event:?}");
        assert_eq!(pack.binding(event).is_some(), event == Front);
        assert_eq!(pack.key(event), pack.base());
    }
    assert!(pack.activities.is_empty() && pack.menu.is_empty() && pack.offer.is_none());
    v["events"]["air.fall"] = json!("glide");
    v["events"]["land"] = json!("tap");
    let pack = parse(&v).unwrap();
    assert_eq!(pack.key(Rise), pack.key(Fall));
    assert_ne!(pack.key(Rise), pack.base());
    assert_eq!(pack.key(LandHard), pack.key(Land));
    assert_ne!(pack.key(LandHard), pack.base());
    assert_eq!(pack.key(Glide), pack.base());
    for event in [Rise, LandHard] {
        assert_eq!(pack.capability(event), Capability::SafePose);
        assert_eq!(pack.binding(event), None);
    }
    v["defaults"] = json!({"air.rise":"glide","land.hard":"tap","travel.walk":"glide"});
    let pack = parse(&v).unwrap();
    for event in [Rise, LandHard, Walk] {
        assert_eq!(pack.capability(event), Capability::Default);
    }
    assert_eq!(pack.capability(Run), Capability::None);
    assert_eq!(pack.key(Run), pack.base());
    assert_eq!(pack.binding(Manual), None);
}

#[test]
fn reactions_are_flat_specific_and_defaults_never_inherit_effects() {
    let mut v = grid_a();
    v["reactions"] = json!({"love":{"clip":"blink","fx":"heart"},"glow":{"clip":"tap","fx":"spark"},"plain":{"clip":"blink"}});
    v["events"]["touch.part.face"] = json!({"reaction":"love"});
    v["events"]["touch.pat"] = json!({"reaction":"glow"});
    v["manual"] = json!([{"name":"演示ABC123","reaction":"plain"}]);
    v["defaults"] = json!({"touch.part.face":"tap","touch.pat":"blink","chat.affection":"tap"});
    let p = parse(&v).unwrap();
    let set = p.clips[p.base()].zones;
    let Some(Touch::Direct(Event::Part, face)) = p.touch(set, false, 0.43, 0.42) else {
        panic!()
    };
    assert_eq!(
        (face.clip, face.fx, face.kind),
        (1, Fx::Heart, Capability::Direct)
    );
    assert_eq!(p.binding(Event::Pat).unwrap().fx, Fx::Spark);
    assert_eq!(p.binding(Event::ChatAffection).unwrap().fx, Fx::None);
    assert_eq!(p.capability(Event::Part), Capability::Direct);
    assert_eq!(p.capability(Event::Manual), Capability::Direct);
    assert_eq!(p.binding(Event::Part), None);
    assert_eq!(p.text(7, 0), Some("演示ABC123"));
    assert!(matches!(p.menu[0].target, MenuTarget::Clip(1)));
    for key in ["touch.pat", "touch.part.face"] {
        v["events"].as_object_mut().unwrap().remove(key);
    }
    let p = parse(&v).unwrap();
    assert_eq!(p.capability(Event::Part), Capability::Default);
    let Some(Touch::Direct(Event::Part, face)) = p.touch(set, false, 0.43, 0.42) else {
        panic!()
    };
    assert_eq!(
        (face.clip, face.fx, face.kind),
        (2, Fx::None, Capability::Default)
    );
    assert_eq!(p.binding(Event::Pat).unwrap().fx, Fx::None);
    assert_eq!(p.capability(Event::Pat), Capability::Default);
    for key in [
        "hover.greet",
        "answer.look",
        "chat.joke",
        "idle.play",
        "reunion.play",
        "drag.wait",
    ] {
        let mut bad = v.clone();
        bad["events"][key] = json!({"reaction":"love"});
        rejects(&bad);
    }
    v["manual"][0]["reaction"] = json!("glow");
    rejects(&v);
}

#[test]
fn missing_references_cycles_and_hidden_invalid_bindings_reject_the_entire_pack() {
    for invalid in [
        json!({"clip":"blink","reaction":"other"}),
        json!({"clip":"blink","fx":"fire"}),
        json!({"clip":"bad"}),
        json!({"clip":"blink","text":"line"}),
        json!({"fx":"spark"}),
        json!({"reaction":"r"}),
        json!({"clip":"blink","next":"r"}),
        json!({"clip":"sit","fx":"heart"}),
    ] {
        let mut v = grid_a();
        v["reactions"] = json!({"r":invalid});
        rejects(&v);
    }
    for bad in [
        json!("touch.pat"),
        json!({"reaction":"love"}),
        json!({"event":"idle.look"}),
        json!({"alias":"blink"}),
        json!(["tap"]),
        json!("sit"),
        json!("glide"),
        json!("missing"),
    ] {
        let mut v = grid_a();
        v["reactions"] = json!({"love":{"clip":"tap"}});
        v["defaults"] = json!({"touch.part.face":bad});
        rejects(&v);
    }
    for key in [
        "*",
        "pose.base",
        "invite.offer",
        "invite.hit",
        "manual",
        "touch.part",
        "touch.part.unknown",
        "touch.part.*",
        "unknown",
    ] {
        let mut v = grid_a();
        v["defaults"][key] = json!(if key == "pose.base" { "sit" } else { "blink" });
        rejects(&v);
    }
    for bad in [
        json!({"clip":"blink"}),
        json!({"reaction":"unknown"}),
        json!({"reaction":"r","fx":"heart"}),
        json!({"reaction":"r","text":"x"}),
        json!({"alias":"tap"}),
        json!({"reaction":"r","next":"r"}),
    ] {
        let mut v = grid_a();
        v["reactions"] = json!({"r":{"clip":"tap"}});
        v["events"]["touch.pat"] = bad;
        rejects(&v);
    }
    let mut v = grid_a();
    v["events"]["touch.pat"] = json!("unknown-private-name");
    let err = parse(&v).unwrap_err();
    assert_eq!(err.0, -5);
    assert!(!err.1.contains("unknown-private-name"));
    v["events"]["touch.pat"] = json!("touch.pat");
    rejects(&v);
    v["actions"]
        .as_array_mut()
        .unwrap()
        .push(json!({"id":"touch.pat","frames":[4],"fps":1}));
    assert_eq!(parse(&v).unwrap().binding(Event::Pat).unwrap().clip, 4);
}

fn invited() -> Value {
    let mut v = minimal();
    v["actions"].as_array_mut().unwrap().extend([
        json!({"id":"give","frames":[1,2],"ms":[200,800],"acceptWindowMs":[200,1000]}),
        json!({"id":"take","frames":[2],"ms":[2000]}),
    ]);
    v["events"]["invite.offer"] = json!("give");
    v["events"]["invite.hit"] = json!("take");
    v
}

#[test]
fn invitation_pair_window_and_exclusive_clips_are_checked_before_use() {
    let v = invited();
    let pack = parse(&v).unwrap();
    assert_eq!(
        pack.offer,
        Some(OfferTiming {
            open: 200,
            close: 1000,
            end: 1000,
            hit_end: 2000
        })
    );
    assert_eq!(pack.menu.len(), 1);
    assert_eq!(pack.capability(Event::Manual), Capability::Direct);
    let i = pack.key(Event::Offer);
    let j = pack.key(Event::Hit);
    for window in [
        json!([]),
        json!([200]),
        json!([200, 1000, 1000]),
        json!([0, 799]),
        json!([201, 1000]),
        json!([10, 1001]),
        json!([200, 200]),
        json!([900, 100]),
        json!([-1, 800]),
        json!([0.0, 800]),
        json!([0, 800.1]),
        json!([false, 800]),
        json!([0, 6001]),
    ] {
        let mut invalid = v.clone();
        invalid["actions"][i]["acceptWindowMs"] = window;
        rejects(&invalid);
    }
    for name in ["invite.offer", "invite.hit"] {
        let mut invalid = v.clone();
        invalid["events"].as_object_mut().unwrap().remove(name);
        rejects(&invalid);
    }
    for (index, field, value) in [
        (i, "loop", json!(true)),
        (j, "loop", json!(true)),
        (i, "ms", json!([200, 5801])),
        (j, "ms", json!([2001])),
        (j, "acceptWindowMs", json!([0, 800])),
    ] {
        let mut invalid = v.clone();
        invalid["actions"][index][field] = value;
        rejects(&invalid);
    }
    let mut missing = v.clone();
    missing["actions"][i]
        .as_object_mut()
        .unwrap()
        .remove("acceptWindowMs");
    rejects(&missing);
    let mut other = v.clone();
    other["events"] = json!({"pose.base":"sit"});
    rejects(&other);
    let mut repeated = v.clone();
    repeated["events"]["invite.hit"] = json!("give");
    rejects(&repeated);
    for id in ["give", "take"] {
        for key in [
            "reunion.calm",
            "answer.tap",
            "chat.open",
            "touch.pat",
            "air.fall",
            "land",
            "idle.play",
            "invite.timeout",
        ] {
            let mut invalid = v.clone();
            invalid["events"][key] = json!(id);
            rejects(&invalid);
        }
        let mut invalid = v.clone();
        invalid["manual"] = json!([{"name":"A","clip":id}]);
        rejects(&invalid);
    }
    let mut max = v;
    max["actions"][i]["ms"] = json!([200, 5800]);
    max["actions"][i]["acceptWindowMs"] = json!([0, 6000]);
    assert_eq!(parse(&max).unwrap().offer.unwrap().end, 6000);
}

#[test]
fn physical_clips_cannot_authorize_stationary_programs_even_via_aliases() {
    for key in [
        "pose.rest",
        "pose.stand",
        "drag.hold",
        "air.rise",
        "air.fall",
        "air.glide",
        "land",
        "land.soft",
        "edge.peek",
        "edge.hang",
        "edge.climb",
    ] {
        let mut v = minimal();
        v["events"][key] = json!("tap");
        parse(&v).unwrap();
        v["reactions"] = json!({"alias":{"clip":"tap"}});
        for other in [
            "answer.gaze",
            "chat.affection",
            "reunion.play",
            "idle.play",
            "touch.pat",
            "hover.greet",
        ] {
            let mut invalid = v.clone();
            invalid["events"][other] = json!({"reaction":"alias"});
            rejects(&invalid);
            invalid["events"][other] = json!("blink");
            invalid["defaults"][other] = json!("tap");
            rejects(&invalid);
        }
        v["manual"] = json!([{"name":"B","reaction":"alias"}]);
        rejects(&v);
    }
    for key in [
        "travel.walk",
        "travel.run",
        "pose.stand",
        "edge.hang",
        "drag.hold",
        "air.fall",
    ] {
        let mut v = minimal();
        v["events"][key] = json!("sit");
        rejects(&v);
    }
    for key in ["travel.walk", "travel.run", "pose.base"] {
        let mut v = minimal();
        v["events"][key] = json!("tap");
        rejects(&v);
    }
}

#[test]
fn bounded_shows_reusable_motion_cues_and_parent_dependencies() {
    let mut v = minimal();
    v["actions"][1]["ms"] = json!([500, 500, 500, 500]);
    for key in [
        "reunion.play",
        "chat.open",
        "chat.greet",
        "chat.affection",
        "chat.joke",
        "answer.cozy",
        "answer.tidy",
        "answer.breeze",
        "answer.spark",
        "answer.look",
        "answer.tap",
        "answer.gaze",
        "answer.rest",
        "answer.surprise",
        "answer.hop",
        "answer.roll",
        "answer.stretch",
    ] {
        let mut other = v.clone();
        other["events"][key] = json!("blink");
        parse(&other).unwrap();
        other["actions"][1]["ms"][3] = json!(501);
        rejects(&other);
    }
    v["events"]["touch.part.face"] = json!("blink");
    v["actions"][1]["ms"][3] = json!(1500);
    parse(&v).unwrap();
    v["actions"][1]["ms"][3] = json!(1501);
    rejects(&v);
    let mut v = grid_a();
    for key in [
        "drag.catch",
        "drag.unhook",
        "drag.lift",
        "drag.wait",
        "place.side",
        "place.top",
        "throw.up",
        "throw.level",
        "throw.down",
        "air.apex",
        "air.ceiling",
        "air.wall_up",
        "air.wall_down",
        "ledge.lost",
        "ledge.blocked",
        "ledge.adjust",
    ] {
        v["events"][key] = json!("tap");
        let p = parse(&v).unwrap();
        assert_eq!(p.clips[p.key(Event::parse(key).unwrap())].duration, 500);
        let mut looping = v.clone();
        looping["events"][key] = json!("glide");
        rejects(&looping);
    }
    for (child, parent) in [
        ("edge.hang_drop", "edge.hang"),
        ("land.climb", "edge.climb"),
        ("land.glide", "air.glide"),
        ("travel.turn", "travel.run"),
        ("travel.turn", "travel.walk"),
        ("invite.timeout", "invite.offer"),
    ] {
        let mut v = minimal();
        v["defaults"][child] = json!("tap");
        assert_eq!(parse(&v).unwrap_err().0, -5);
        if parent == "invite.offer" {
            v = invited();
            v["defaults"][child] = json!("tap");
        } else {
            v["defaults"][parent] = json!("glide");
        }
        let p = parse(&v).unwrap();
        assert_eq!(
            p.capability(Event::parse(child).unwrap()),
            Capability::Default
        );
    }
}

#[test]
fn zone_names_and_unique_part_count_are_bounded() {
    for part in [
        "",
        "Face",
        "0bad",
        "face.wing",
        "face/wing",
        "x y",
        "耳朵",
        &"a".repeat(49),
    ] {
        let mut v = minimal();
        v["zones"]["front"][0]["part"] = json!(part);
        rejects(&v);
    }
    let mut v = minimal();
    for group in ["front", "back"] {
        v["zones"][group] = json!(
            (0..64)
                .map(|i| json!({"part":format!("{group}_{i}"),"rect":[0,0,1,1]}))
                .collect::<Vec<_>>()
        );
    }
    v["events"]["touch.part.front_0"] = json!("blink");
    parse(&v).unwrap();
    v["zones"]["more"] = json!([{"part":"front_0","rect":[0,0,1,1]}]);
    parse(&v).unwrap();
    v["zones"]["more"][0]["part"] = json!("extra");
    assert_eq!(parse(&v).unwrap_err().0, -4);
}

fn ear_group() -> Value {
    json!([{"part":"ear","rect":[0.1,0.1,0.5,0.5]}])
}

fn assert_orphan_rejected(v: &Value) {
    use crate::{api, pack::PvPackInfo};
    use std::ptr;
    let bytes = serde_json::to_vec(v).unwrap();
    let mut handle = ptr::null_mut();
    let mut info = PvPackInfo {
        schema: 99,
        ..PvPackInfo::default()
    };
    let status = unsafe {
        api::pv_pack_create(
            bytes.as_ptr(),
            bytes.len() as u32,
            &mut handle,
            &mut info,
            ptr::null_mut(),
            0,
        )
    };
    if !handle.is_null() {
        unsafe { api::pv_pack_close(handle) };
    }
    assert_eq!(status, -5);
    assert!(handle.is_null());
    assert_eq!(info, PvPackInfo::default());
}

#[test]
fn orphan_part_requires_a_selected_presentation_not_just_an_action_or_reaction() {
    let mut v = minimal();
    v["zones"]["orphan"] = ear_group();
    assert_eq!(parse(&v).unwrap().capability(Event::Part), Capability::None);
    v["events"]["touch.part.ear"] = json!("tap");
    assert_orphan_rejected(&v);
    // A valid second part must not mask an unreachable binding.
    v["events"]["touch.part.face"] = json!("tap");
    assert_orphan_rejected(&v);
    v["actions"][1]["zones"] = json!("orphan");
    v["reactions"]["unused"] = json!({"clip":"blink","fx":"heart"});
    assert_orphan_rejected(&v);
    v["defaults"]["hover.greet"] = json!("blink");
    v["events"]["hover.greet"] = json!("tap");
    assert_orphan_rejected(&v);
    v["events"].as_object_mut().unwrap().remove("hover.greet");
    let p = parse(&v).unwrap();
    assert_eq!(p.capability(Event::Hover), Capability::Default);
    assert_eq!(p.capability(Event::Part), Capability::Direct);
}

#[test]
fn orphan_part_on_unused_clip_or_noninteractive_frame_is_rejected_even_as_a_default() {
    let mut v = minimal();
    v["zones"]["orphan"] = ear_group();
    v["actions"][1]["zones"] = json!("orphan");
    v["defaults"]["touch.part.ear"] = json!("tap");
    assert_orphan_rejected(&v);
    for event in [
        "drag.hold",
        "air.rise",
        "air.fall",
        "air.glide",
        "edge.peek",
        "edge.climb",
        "edge.hang",
        "drag.catch",
        "drag.wait",
        "place.side",
        "air.apex",
        "ledge.adjust",
        "chat.open",
        "ride.left",
        "ride.right",
        "ride.up",
        "ride.down",
        "ride.stop",
        "drag.swing",
    ] {
        let mut only = v.clone();
        only["events"][event] = json!("blink");
        assert_orphan_rejected(&only);
    }
    let mut invite = invited();
    let p = parse(&invite).unwrap();
    invite["zones"]["orphan"] = ear_group();
    invite["events"]["touch.part.ear"] = json!("tap");
    for event in [Event::Offer, Event::Hit] {
        let mut only = invite.clone();
        only["actions"][p.key(event)]["zones"] = json!("orphan");
        assert_orphan_rejected(&only);
    }
}

#[test]
fn orphan_part_cycles_need_an_independent_entry_point() {
    let mut v = minimal();
    v["zones"]["first"] = ear_group();
    v["actions"][1]["zones"] = json!("first");
    v["events"]["touch.part.ear"] = json!("blink");
    assert_orphan_rejected(&v);
    v["zones"]["second"] = json!([{"part":"tail","rect":[0,0,1,1]}]);
    v["actions"][2]["zones"] = json!("second");
    v["events"]["touch.part.ear"] = json!("tap");
    v["defaults"]["touch.part.tail"] = json!("blink");
    assert_orphan_rejected(&v);
    // The same part may appear in several groups. A real path to just one
    // occurrence is sufficient, even when another group is never exposed.
    v["zones"]["front"] = ear_group();
    v["zones"]["spare"] = ear_group();
    assert_eq!(
        parse(&v).unwrap().capability(Event::Part),
        Capability::Direct
    );
}

#[test]
fn explicit_answer_defaults_keep_the_same_duration_and_role_checks() {
    let mut v = minimal();
    v["defaults"]["answer.spark"] = json!("blink");
    v["actions"][1]["ms"] = json!([500, 500, 500, 500]);
    let b = parse(&v).unwrap().binding(Event::AnswerSpark).unwrap();
    assert_eq!((b.kind, b.clip, b.fx), (Capability::Default, 1, Fx::None));
    v["actions"][1]["ms"][3] = json!(501);
    rejects(&v);
    v["actions"][1]["ms"][3] = json!(500);
    v["actions"][1]["loop"] = json!(true);
    rejects(&v);
    v["actions"][1]["loop"] = json!(false);
    v["events"]["drag.hold"] = json!("blink");
    rejects(&v);
}

#[test]
fn menu_budget_includes_automatic_invite_and_names_are_short() {
    let mut v = invited();
    v["manual"] = json!([{"name":"𠮷星A1","clip":"tap"}]);
    assert_eq!(parse(&v).unwrap().text(7, 1), Some("𠮷星A1"));
    for name in [
        "",
        " ",
        "a b",
        "*",
        "说句话！",
        "{name}",
        "🙂",
        "A1滚动测试123",
        "a\n",
    ] {
        v["manual"] = json!([{"name":name,"clip":"tap"}]);
        rejects(&v);
    }
    v["manual"] = json!(
        (0..127)
            .map(|i| json!({"clip":"tap","name":format!("项{i}")}))
            .collect::<Vec<_>>()
    );
    let p = parse(&v).unwrap();
    assert_eq!(p.menu.len(), 128);
    assert_eq!(p.text(7, 127), Some("项126"));
    assert_eq!(p.text(7, 128), None);
    v["manual"]
        .as_array_mut()
        .unwrap()
        .push(json!({"clip":"tap","name":"项127"}));
    assert_eq!(parse(&v).unwrap_err().0, -4);
    let mut no_invite = minimal();
    no_invite["manual"] = v["manual"].clone();
    let p = parse(&no_invite).unwrap();
    assert_eq!(p.menu.len(), 128);
    assert_eq!(p.text(7, 0), Some("项0"));
}

#[test]
fn published_examples_load_and_document_all_public_events_in_wire_order() {
    let doc = include_str!("../../../contracts/PACK.md").replace("\r\n", "\n");
    let mut blocks = doc
        .split("```json\n")
        .skip(1)
        .map(|block| serde_json::from_str::<Value>(block.split_once("```").unwrap().0).unwrap());
    let mut basic = blocks.next().unwrap();
    let grid = grid_a();
    for field in ["cell", "columns", "rows", "baseline", "sha256", "packId"] {
        assert_eq!(basic[field], grid[field], "{field}");
    }
    let minimal = parse(&basic).unwrap();
    assert_eq!(minimal.info.clip_count, 1);
    assert_eq!(minimal.info.menu_count, 0);
    let extension = blocks.next().unwrap();
    basic
        .as_object_mut()
        .unwrap()
        .extend(extension.as_object().unwrap().clone());
    let more = parse(&basic).unwrap();
    assert_eq!(more.info.clip_count, 3);
    assert_eq!(more.info.menu_count, 1);
    assert_eq!(more.capability(Event::DragWait), Capability::Direct);
    assert_eq!(more.binding(Event::Pat).unwrap().fx, Fx::Heart);
    let star: Value = serde_json::from_slice(BUNDLED).unwrap();
    assert_eq!(blocks.next().unwrap(), star["actions"][12]);
    assert_eq!(blocks.next().unwrap(), star["transitions"]);

    let mut documented = Vec::new();
    let (_, section) = doc.split_once("### 公开事件").unwrap();
    let (table, _) = section.split_once("### 能力查询和输入").unwrap();
    for row in table.lines().filter(|line| line.starts_with("| 1")) {
        let mut fields = row.split('|').skip(1);
        let mut codes = fields
            .next()
            .unwrap()
            .trim()
            .split('…')
            .map(|s| s.parse::<u32>().unwrap());
        let start = codes.next().unwrap();
        let end = codes.next().unwrap_or(start);
        let names = fields
            .next()
            .unwrap()
            .trim()
            .split('、')
            .collect::<Vec<_>>();
        assert_eq!(names.len() as u32, end - start + 1);
        for (code, name) in (start..=end).zip(names) {
            let event = Event::parse(name.trim_matches('`')).unwrap();
            assert_eq!(code, event.code());
            documented.push(event);
        }
    }
    assert_eq!(documented, Event::ALL);
}

#[test]
fn shadowed_gait_is_validated_for_its_declared_use() {
    let mut v = minimal();
    v["actions"].as_array_mut().unwrap().push(json!({
        "id":"stride","frames":[0,1,2],"fps":8,"loop":true,
        "gait":{"startOrder":[0,1,2]}
    }));
    rejects(&v);
    v["events"]["travel.walk"] = json!("glide");
    v["defaults"] = json!({"travel.walk":"stride"});
    let explicit = parse(&v).unwrap();
    assert_eq!(explicit.capability(Event::Walk), Capability::Direct);
    assert!(explicit.clips[explicit.key(Event::Walk)].gait.is_none());
    v["defaults"]["drag.hold"] = json!("stride");
    rejects(&v);
    v["defaults"].as_object_mut().unwrap().remove("drag.hold");
    v["events"].as_object_mut().unwrap().remove("travel.walk");
    let fallback = parse(&v).unwrap();
    assert_eq!(fallback.capability(Event::Walk), Capability::Default);
    assert!(fallback.clips[fallback.key(Event::Walk)].gait.is_some());
}
