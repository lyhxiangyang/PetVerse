//! Synthetic packs are never admitted as official evidence. Exercise the
//! actual create/open paths for old grids and a standalone bubble group.
use super::*;
use crate::tests::{GRID_A, GRID_B};
use std::ptr;

fn play(source: &Value, supported: bool) {
    let pack = TestPack::new(&serde_json::to_vec(source).unwrap());
    let ctx = pack.open(c":memory:", api::PREVIEW).unwrap();
    unsafe {
        assert_eq!(pv_life_sync(ctx, T, 0, 0), 0);
        assert_eq!(pv_adopt(ctx, c"合成".as_ptr()), 0);
        pv_bounds(ctx, 0., 0., 1000., 720.);
    }
    assert_eq!(command(ctx, 13), 0);
    let mut out = read(ctx);
    assert_eq!(out.flags, if supported { AVAILABLE | CAN_OPEN } else { 0 });
    let rc = unsafe { pv_bubble(ctx, epoch(ctx), 0, 0, OPEN, &mut out) };
    if supported {
        assert_eq!((rc, out.phase), (0, IDLE));
        let token = out.token;
        for (round, op) in [(0, FIXED), (1, WIND), (1, FIXED)] {
            assert_eq!(
                unsafe { pv_bubble(ctx, epoch(ctx), token, round, op, &mut out) },
                0
            );
            if op == WIND {
                assert_eq!(step(ctx, 0).event, 1901);
                assert_eq!(step(ctx, 80).physical, 1);
                assert_eq!(step(ctx, 220).event, 1000);
            }
        }
        assert_eq!(step(ctx, 2400).event, 1902);
        assert_eq!(step(ctx, 80).physical, 3);
    } else {
        assert_eq!((rc, out), (-7, State::default()));
        assert_eq!(step(ctx, 0).event, 1000);
    }
    unsafe { pv_close(ctx) };
}

fn reject(source: &Value, name: &str, alter: impl FnOnce(&mut Value)) {
    let mut bad = source.clone();
    alter(&mut bad);
    assert_ne!(&bad, source);
    let bytes = serde_json::to_vec(&bad).unwrap();
    let mut out = ptr::null_mut();
    let mut info = pack::PvPackInfo::default();
    let rc = unsafe {
        api::pv_pack_create(
            bytes.as_ptr(),
            bytes.len() as u32,
            &mut out,
            &mut info,
            ptr::null_mut(),
            0,
        )
    };
    assert_eq!(rc, -6, "{name}");
    assert!(out.is_null());
    assert_eq!(info, pack::PvPackInfo::default());
}

#[test]
fn optional_group_requires_two_dedicated_clips() {
    for bytes in [GRID_A, GRID_B] {
        let mut m: Value = serde_json::from_slice(bytes).unwrap();
        play(&m, false);
        m["schema"] = json!(7);
        play(&m, false);
        let i = m["actions"].as_array().unwrap().len();
        for (key, id, frames) in [
            ("bubble.lift", "up", [0, 1]),
            ("bubble.pop", "down", [2, 3]),
        ] {
            m["actions"]
                .as_array_mut()
                .unwrap()
                .push(json!({"id":id,"frames":frames,"ms":[80,220]}));
            m["events"][key] = json!(id);
        }
        play(&m, true);
        reject(&m, "schema 6", |v| v["schema"] = json!(6));
        for key in ["bubble.lift", "bubble.pop"] {
            reject(&m, key, |v| {
                v["events"].as_object_mut().unwrap().remove(key);
            });
            reject(&m, "default", |v| {
                let id = v["events"].as_object_mut().unwrap().remove(key).unwrap();
                v["defaults"][key] = id;
            });
        }
        reject(&m, "shared", |v| v["events"]["bubble.pop"] = json!("up"));
        reject(&m, "menu", |v| v["manual"][0]["clip"] = json!("up"));
        reject(&m, "reaction", |v| {
            v["reactions"] = json!({"reuse":{"clip":"up"}})
        });
        reject(&m, "other event", |v| {
            v["events"]["chat.greet"] = json!("up")
        });
        reject(&m, "logical alias", |v| {
            let mut map: Vec<_> = (0..3 * v["rows"].as_u64().unwrap()).collect();
            map[1] = 0;
            v["cellMap"] = json!(map);
        });
        for (key, value) in [
            ("loop", json!(true)),
            ("mirror", json!("never")),
            ("zones", json!("front")),
            ("ms", json!([79, 221])),
            ("ms", json!([221, 79])),
            ("ms", json!([80, 219])),
            ("ms", json!([80, 1721])),
        ] {
            reject(&m, key, |v| v["actions"][i][key] = value);
        }
    }
    for bytes in [pack::BUNDLED, pack::QINGYA] {
        let m: Value = serde_json::from_slice(bytes).unwrap();
        let n = m["actions"].as_array().unwrap().len();
        for i in n - 2..n {
            reject(&m, "dedicated pose", |v| {
                v["actions"][i]["pose"] = json!("front")
            });
        }
    }
}
