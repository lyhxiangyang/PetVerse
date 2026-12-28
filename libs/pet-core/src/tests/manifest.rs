use crate::action::{Action, CLIPS};
use serde_json::{Value, json};
use std::path::Path;

const ACTIONS: [Action; 26] = [
    Action::Stand,
    Action::Swat,
    Action::Walk,
    Action::Pat,
    Action::Hold,
    Action::Fall,
    Action::Glide,
    Action::Land,
    Action::Look,
    Action::StarPlay,
    Action::Rest,
    Action::Peek,
    Action::Climb,
    Action::Hang,
    Action::Front,
    Action::Loaf,
    Action::Hover,
    Action::Run,
    Action::Pounce,
    Action::Chase,
    Action::HighFive,
    Action::Wash,
    Action::Yawn,
    Action::Roll,
    Action::Flutter,
    Action::Sneeze,
];

fn validate(manifest: &Value) {
    assert_eq!(manifest["schema"], 2);
    assert_eq!(manifest["id"], "H.starmoon");
    assert_eq!(manifest["version"], env!("CARGO_PKG_VERSION"));
    assert_eq!(manifest["cell"], 256);
    assert_eq!(manifest["columns"], 8);
    assert_eq!(manifest["rows"], 29);
    assert_eq!(
        manifest["transitions"],
        json!([
            {"id": "settle", "start": 223, "count": 4, "fps": 24},
            {"id": "turn", "start": 227, "count": 4, "fps": 24},
            {"id": "stalk", "start": 231, "count": 4, "fps": 24},
            {"id": "miss", "start": 235, "count": 4, "fps": 24}
        ])
    );
    let cells = manifest["cellMap"].as_array().unwrap();
    assert_eq!(cells.len(), 239);
    let mut physical = 0;
    for (tile, cell) in cells.iter().enumerate() {
        let expected = match tile {
            46 => 0,
            150 | 162 | 174 | 186 | 198 | 210 => 94,
            _ => {
                physical += 1;
                physical - 1
            }
        };
        assert_eq!(cell.as_u64(), Some(expected), "cellMap[{tile}]");
    }
    assert_eq!(physical, 232);
    assert_eq!(manifest["baseline"], 250);
    assert_eq!(manifest["facing"], "right");
    assert_eq!(manifest["hit"], "alpha");
    let actions = manifest["actions"].as_array().unwrap();
    assert_eq!(actions.len(), ACTIONS.len());
    let mut start = 0;
    for ((action, clip), entry) in ACTIONS.into_iter().zip(CLIPS).zip(actions) {
        assert_eq!(entry["id"], clip.id);
        assert_eq!(entry["code"], action as u32);
        assert_eq!(entry["start"], start);
        assert_eq!(clip.start, start);
        assert_eq!(entry["count"], clip.count);
        assert_eq!(entry["fps"], clip.fps);
        assert_eq!(
            entry["loop"],
            !matches!(
                action,
                Action::Swat
                    | Action::Pat
                    | Action::Land
                    | Action::Look
                    | Action::StarPlay
                    | Action::Rest
                    | Action::Hover
                    | Action::Pounce
                    | Action::Chase
                    | Action::HighFive
                    | Action::Wash
                    | Action::Yawn
                    | Action::Roll
                    | Action::Flutter
                    | Action::Sneeze
            )
        );
        start += clip.count;
        if action == Action::Land {
            assert_eq!(start, 47);
        }
    }
    assert_eq!(start, 223);
}

#[test]
fn contract_matches_reference() {
    let spec = [
        ("idle.stand", 0, 4, 4, true),
        ("touch.swat", 4, 4, 10, false),
        ("walk.edge", 8, 10, 24, true),
        ("touch.pat", 18, 7, 24, false),
        ("drag.hold", 25, 5, 24, true),
        ("fall", 30, 4, 24, true),
        ("h.glide", 34, 8, 24, true),
        ("land", 42, 5, 24, false),
        ("idle.look", 47, 8, 8, false),
        ("h.starplay", 55, 8, 8, false),
        ("idle.rest", 63, 8, 4, false),
        ("edge.peek", 71, 8, 4, true),
        ("edge.climb", 79, 8, 12, true),
        ("edge.hang", 87, 8, 6, true),
        ("idle.front", 95, 8, 4, true),
        ("idle.loaf", 103, 8, 4, true),
        ("touch.hover", 111, 8, 8, false),
        ("run.edge", 119, 8, 24, true),
        ("h.pounce", 127, 8, 8, false),
        ("touch.chase", 135, 16, 24, false),
        ("touch.highfive", 151, 12, 12, false),
        ("idle.wash", 163, 12, 8, false),
        ("idle.yawn", 175, 12, 8, false),
        ("play.roll", 187, 12, 8, false),
        ("h.flutter", 199, 12, 12, false),
        ("h.sneeze", 211, 12, 12, false),
    ];
    let actions: Vec<_> = spec.iter().enumerate().map(|(i, (id, start, count, fps, looping))|
        json!({"code": i+1, "id": id, "start": start, "count": count, "fps": fps, "loop": looping})
    ).collect();
    let mut cells = (0..232).collect::<Vec<_>>();
    cells.insert(46, 0);
    for tile in (150..=210).step_by(12) {
        cells.insert(tile, 94);
    }
    validate(
        &json!({"schema":2,"id":"H.starmoon","version":"0.5.0","cell":256,
        "columns":8,"rows":29,"cellMap":cells,"baseline":250,"facing":"right",
        "hit":"alpha","actions":actions,"transitions":[
            {"id":"settle","start":223,"count":4,"fps":24},
            {"id":"turn","start":227,"count":4,"fps":24},
            {"id":"stalk","start":231,"count":4,"fps":24},
            {"id":"miss","start":235,"count":4,"fps":24}
        ]}),
    );
}

#[test]
fn contract_matches_installed_atlas() {
    let pack = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../assets/starmoon");
    if pack.exists() {
        let bytes = std::fs::read(pack.join("manifest.json")).unwrap();
        validate(&serde_json::from_slice(&bytes).unwrap());
    }
}

#[test]
fn every_active_tile_is_reachable_and_reduced_frames_are_still() {
    for (action, clip) in ACTIONS.into_iter().zip(CLIPS) {
        let mut seen = vec![false; clip.count as usize];
        let duration = match action {
            Action::Pat => 700,
            Action::Land => 350,
            _ => action.cycle_ms().max(1_000),
        };
        for t in 0..duration {
            let tile = action.tile(t, false);
            assert!((clip.start..clip.start + clip.count).contains(&tile));
            seen[(tile - clip.start) as usize] = true;
            assert_eq!(action.tile(t, true), action.tile(0, true));
        }
        assert!(seen.iter().all(|v| *v), "{action:?}");
    }
}
