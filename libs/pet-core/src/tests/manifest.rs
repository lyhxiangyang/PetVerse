use super::{GRID_A, GRID_B};
use crate::{
    action::Event,
    pack::{BUNDLED, Pack},
};
use serde_json::{Value, json};

#[test]
fn compiled_geometry_and_semantic_codes() {
    let star = Pack::parse(BUNDLED).unwrap();
    assert_eq!(
        (star.info.columns, star.info.rows, star.info.logical_count),
        (11, 19, 215)
    );
    let mut codes = star.clips.iter().map(|c| c.code).collect::<Vec<_>>();
    codes.sort();
    assert_eq!(
        codes,
        (1..=19).chain([21]).chain(21..=26).collect::<Vec<_>>()
    );
    for data in [BUNDLED, GRID_A, GRID_B] {
        let pack = Pack::parse(data).unwrap();
        assert!(pack.used.iter().all(|&yes| yes));
        for clip in &pack.clips {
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
    v["actions"] = json!([{"id":"sit","frames":[0,1],"fps":4,"reduced":4}]);
    v["cellMap"] = json!([3, 3, 4, 0, 1, 5, 0]);
    v["transitions"] = json!({"path":[2],"poses":{"front":0}});
    v["events"] = json!({"pose.sit":"sit"});
    for k in ["manual", "autonomy", "zones", "replies"] {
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
fn category_and_reunion_are_optional_bounded_and_resolved_when_compiled() {
    use crate::pack::Category::*;
    let mut v = grid_a();
    let original = parse(&v).unwrap();
    assert_eq!(original.activities[0].category, Play);
    assert_eq!(original.reunion, Some([2, 2]));
    v["events"]["hover.greet"] = json!("sit");
    assert_eq!(parse(&v).unwrap().reunion, None);
    for (delta, category) in [(-1, Play), (0, Idle), (1, Rest)] {
        v["autonomy"][0]["energyDelta"] = json!(delta);
        assert_eq!(parse(&v).unwrap().activities[0].category, category);
    }
    v["autonomy"][0]["category"] = json!("play");
    v["reunion"] = json!({"calm":"blink","play":"tap"});
    let changed = parse(&v).unwrap();
    assert_eq!(changed.reunion, Some([1, 2]));
    assert_eq!(changed.activities[0].category, Play);
    assert_eq!(changed.activities[0].delta, 1);
    for bad in [json!("Play"), json!(0), json!(""), json!(null)] {
        v["autonomy"][0]["category"] = bad;
        rejects(&v);
    }
    v["autonomy"][0]["category"] = json!("idle");
    for bad in [
        json!("tap"),
        json!({"calm":"blink"}),
        json!({"calm":"blink","play":"missing"}),
        json!({"calm":"blink","play":"sit"}),
        json!({"calm":"blink","play":"tap","event":"touch.pat"}),
    ] {
        v["reunion"] = bad;
        rejects(&v);
    }
    v["reunion"] = json!({"calm":"blink","play":"blink"});
    v["actions"][1]["ms"] = json!([500, 500, 500, 500]);
    assert!(parse(&v).is_ok());
    v["actions"][1]["ms"][3] = json!(501);
    rejects(&v);
    v["actions"][1]["ms"][3] = json!(499);
    v["events"]["invite.offer"] = json!("blink");
    v["events"]["invite.hit"] = json!("tap");
    rejects(&v);
    v["reunion"] = json!({"calm":"tap","play":"tap"});
    rejects(&v);
}

#[test]
fn strict_utf8_duplicates_even_after_unescaping_and_exact_document_end() {
    let bytes = serde_json::to_string(&grid_a()).unwrap();
    for (old, new) in [
        (r#""schema":3"#, r#""schema":3,"schem\u0061":3"#),
        (
            r#""pose.sit":"sit""#,
            r#""pose.sit":"sit","pose.sit":"sit""#,
        ),
        (r#""frames":[0,2]"#, r#""frames":[0,2],"frames":[0,2]"#),
        (r#""front":["#, r#""front":[],"front":["#),
        (
            r#""touch.face":"blink""#,
            r#""touch.face":"blink","touch.face":"tap""#,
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
        ("script", json!("x")),
        ("atlas", json!("../image.png")),
        ("id", json!("../a")),
        ("id", json!("a..b")),
        ("id", json!("a/b")),
        ("id", json!("a".repeat(65))),
        ("version", json!("1.2")),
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
        ("pose.sit", "bad"),
    ] {
        let mut v = grid_a();
        v["events"][name] = json!(event);
        rejects(&v);
    }
    for entry in [
        json!({"label":"A","invite":true}),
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
        v["autonomy"].as_array_mut().unwrap().push(entry);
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
        v["replies"]["greet"][0] = entry;
        rejects(&v);
    }
    let mut v = grid_a();
    v["replies"]["greet"][0] = json!({"text":format!("{}{{name}}","a".repeat(415))});
    assert!(parse(&v).is_ok());
}

#[test]
fn rectangles_transitions_and_gait_have_bounded_indices() {
    for item in [
        json!({"event":"air.glide","rect":[0,0,1,1]}),
        json!({"event":"custom.missing","rect":[0,0,1,1]}),
        json!({"event":"touch.pat","rect":[0,0,0,1]}),
        json!({"event":"touch.pat","rect":[0,0.5,1,0.4]}),
        json!({"event":"touch.pat","rect":[0,0,1,1.01]}),
        json!({"event":"touch.pat","rect":[0,0,1,1],"closed":[true,true,false,1]}),
    ] {
        let mut v = grid_a();
        v["zones"]["front"][0] = item;
        rejects(&v);
    }
    for (field, value) in [
        ("path", json!([])),
        ("path", json!([215])),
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
            .map(|i| json!({"clip":"tap","label":i.to_string()}))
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
    v["events"]["edge.climb"] = json!("sit");
    let base = json!({"id":"sit","frames":[5,1,2,0,3,4],"fps":7,"loop":true,"stepFrames":3});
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
        v["actions"][0] = base.clone();
        v["actions"][0]["stepFrames"] = invalid;
        rejects(&v);
    }
    v["actions"][0] = base;
    v["actions"][0]["loop"] = json!(false);
    rejects(&v);
    v["actions"][0]["loop"] = json!(true);
    v["actions"][0].as_object_mut().unwrap().remove("fps");
    v["actions"][0]["ms"] = json!([10, 20, 30, 30, 20, 10]);
    rejects(&v);
    v["actions"][0]
        .as_object_mut()
        .unwrap()
        .remove("stepFrames");
    parse(&v).unwrap();
}
