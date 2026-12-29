use super::*;
use crate::action::{Capability, Event};

const EVENTS: [(&str, u32, u32); 10] = [
    ("ledge.hide", 300, 600),
    ("ledge.reveal", 300, 600),
    ("ledge.balance", 300, 600),
    ("ledge.fish", 800, 1400),
    ("ledge.nap", 800, 1400),
    ("corner.nest", 800, 1400),
    ("cross.point", 300, 600),
    ("cross.ready", 420, 420),
    ("cross.air", 300, 450),
    ("cross.land", 350, 350),
];

pub(super) fn tiny(names: &[&str]) -> Value {
    let mut value = crate::tests::roam::fictional(false, false);
    for &(name, min, _) in &EVENTS {
        if names.contains(&name) {
            value["events"][name] = json!(name);
            value["actions"].as_array_mut().unwrap().push(json!({
                "id":name, "frames":[1,2], "ms":[40,min-40]
            }));
        }
    }
    value
}

fn parse(v: &Value) -> Result<Pack, i32> {
    Pack::parse(&serde_json::to_vec(v).unwrap()).map_err(|err| err.0)
}

#[test]
fn all_capability_subsets_require_explicit_separate_roles() {
    for bits in 0..1024u32 {
        let names: Vec<_> = EVENTS
            .iter()
            .enumerate()
            .filter(|(i, _)| bits & (1 << i) != 0)
            .map(|(_, e)| e.0)
            .collect();
        let v = tiny(&names);
        let result = parse(&v);
        let valid = matches!(bits & 3, 0 | 3) && matches!(bits >> 6, 0 | 14 | 15);
        assert_eq!(result.is_ok(), valid, "{names:?}");
        if let Ok(pack) = result {
            assert!(pack.activities.is_empty() && pack.menu.is_empty());
            for &(name, _, _) in &EVENTS {
                let expected = if names.contains(&name) {
                    Capability::Direct
                } else {
                    Capability::None
                };
                assert_eq!(pack.capability(Event::parse(name).unwrap()), expected);
            }
        }
    }
    for (fly, hop) in [(false, true), (true, false), (true, true)] {
        let p = parse(&crate::tests::roam::fictional(fly, hop)).unwrap();
        assert_eq!(p.capability(Event::CrossReady), Capability::None);
    }
}

#[test]
fn first_two_real_cells_and_exact_boundaries_are_mandatory() {
    let names: Vec<_> = EVENTS.iter().map(|e| e.0).collect();
    for (i, &(name, min, max)) in EVENTS.iter().enumerate() {
        let mut v = tiny(&names);
        for (first, total, valid) in [
            (40, min, true),
            (100, max, true),
            (39, min, false),
            (101, max, false),
            (80, min - 1, false),
            (80, max + 1, false),
        ] {
            v["actions"][i + 1]["ms"] = json!([first, total - first]);
            assert_eq!(
                parse(&v).is_ok(),
                valid,
                "{name}, first={first}, total={total}"
            );
        }
        let mut v = tiny(&names);
        v["actions"][i + 1]["frames"] = json!([1, 2, 3]);
        v["actions"][i + 1]["ms"] = json!([70, 39, min - 109]);
        assert_eq!(parse(&v).unwrap_err(), -6);
        v["actions"][i + 1]["ms"] = json!([70, 40, min - 110]);
        parse(&v).unwrap();
        v["cellMap"] = json!([0, 1, 1, 2]);
        assert_eq!(parse(&v).unwrap_err(), -6);
        for (prop, bad) in [
            ("loop", json!(true)),
            ("mirror", json!("never")),
            ("frames", json!([1, 1])),
            ("stepFrames", json!(2)),
            ("acceptWindowMs", json!([0, 800])),
            ("gait", json!({})),
            ("pose", json!("front")),
            ("autoJoin", json!({"limit":1,"fps":120})),
            ("manualJoin", json!({"limit":1,"fps":120})),
            ("zones", json!("head")),
        ] {
            let mut invalid = tiny(&names);
            invalid["transitions"] = json!({"path":[0],"poses":{"front":0}});
            invalid["zones"] = json!({"head":[{"part":"face","rect":[0,0,1,1]}]});
            parse(&invalid).unwrap();
            invalid["actions"][i + 1][prop] = bad;
            assert!(parse(&invalid).is_err(), "{name} {prop}");
        }
        for (k, bad) in [
            ("defaults", json!({name:name})),
            ("reactions", json!({"r":{"clip":name}})),
            ("manual", json!([{"name":"重复","clip":name}])),
        ] {
            let mut invalid = tiny(&names);
            invalid[k] = bad;
            assert!(parse(&invalid).is_err(), "{name} {k}");
        }
        let mut invalid = tiny(&names);
        invalid["events"][name] = json!([name]);
        assert!(parse(&invalid).is_err());
        invalid["reactions"] = json!({"r":{"clip":name,"fx":"heart"}});
        invalid["events"][name] = json!({"reaction":"r"});
        assert!(parse(&invalid).is_err());
    }
    let mut reused = tiny(&["ledge.hide", "ledge.reveal"]);
    reused["events"]["ledge.hide"] = json!("ledge.reveal");
    assert!(parse(&reused).is_err());
}

#[test]
fn all_27_ledge_cells_remain_exclusive_to_their_original_clips() {
    for (data, start, physical, cap, count) in
        [(BUNDLED, 70, 226, 256, 84), (QINGYA, 82, 175, 224, 95)]
    {
        let pack = Pack::parse(data).unwrap();
        let handle = TestPack::new(data);
        assert_eq!(pack.used.len(), cap);
        assert_eq!(pack.clips.len(), count);
        let mut seen = [false; 27];
        for (i, clip) in pack.clips.iter().enumerate() {
            for &f in clip.frames.iter().chain([&clip.reduced]) {
                let cell = pack.cells[f as usize] as usize;
                let ledge = (start..start + 10).contains(&i);
                assert_eq!((physical..physical + 27).contains(&cell), ledge);
                if ledge {
                    seen[cell - physical] = true;
                }
            }
        }
        assert!(seen.iter().all(|&seen| seen));
        for (i, &(name, _, _)) in EVENTS.iter().enumerate() {
            let event = Event::parse(name).unwrap();
            let mut cells = [0, 0];
            assert_eq!(pack.key(event), start + i);
            assert_eq!(
                unsafe { pv_ledge_pair(handle.0, event.code(), cells.as_mut_ptr()) },
                0
            );
            let frames = &pack.clips[pack.key(event)].frames;
            assert_eq!(
                cells,
                [
                    pack.cells[frames[0] as usize],
                    pack.cells[frames[1] as usize]
                ]
            );
            assert_ne!(cells[0], cells[1]);
        }
    }
}

#[test]
fn minimal_and_single_skill_actors_do_not_poll_or_borrow_permissions() {
    for names in [
        &[][..],
        &["ledge.nap"],
        &["ledge.fish"],
        &["corner.nest"],
        &["ledge.balance"],
        &["cross.ready", "cross.air", "cross.land"],
    ] {
        let h = fixture(&serde_json::to_vec(&tiny(names)).unwrap(), 96);
        assert_eq!(h.step(0).base.next_ms, 0);
        place(&h, 400., WIDE.top, &[WIDE]);
        let mut seen = None;
        for _ in 0..80 {
            let f = sample(&h, 200, &[WIDE]);
            if f.event >= 1700 {
                seen = Some(f.event);
            } else {
                assert_eq!(f.base.next_ms, 0);
            }
            assert_eq!(f.flags & SCENE_DUE, 0);
            assert_eq!(f.base.x, 400.);
        }
        assert_eq!(
            seen,
            if names.contains(&"ledge.nap") {
                Some(1705)
            } else if names.contains(&"ledge.fish") {
                Some(1704)
            } else {
                None
            }
        );
        assert_eq!(h.life().quiet_left_ms, 284_000);
        ready(&h, false);
        assert_eq!(call(&h, 0, OPEN, &[WIDE]), Err(REJECTED));
    }
}
