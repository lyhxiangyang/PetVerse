use super::*;
use crate::{flags, with_session};
use std::collections::BTreeSet;

#[test]
fn rejects_malformed_manifest_fields_and_unsafe_bindings_before_opening() {
    let valid = line(7, "affection", "settled", true);
    let parse = |rows| pack::Pack::parse(&fixture(rows));
    for (key, value) in [
        ("id", json!("B1")),
        ("id", json!("B65")),
        ("id", json!("B00")),
        ("id", json!("B35")),
        ("minDay", json!(90)),
        ("topic", json!("night")),
        ("when", json!("night")),
        ("when", json!("break")),
        ("topic", json!("break")),
        ("pose", json!("walk")),
        ("mind", json!("rest")),
        ("text", json!(" {name}")),
        ("text", json!("{name}")),
        ("text", json!("a".repeat(512))),
        ("example", json!(1)),
        ("other", json!(true)),
        ("invite", Value::Null),
        ("invite", json!({})),
    ] {
        let mut row = valid.clone();
        row[key] = value;
        assert!(parse(vec![row]).is_err(), "{key}");
    }
    for (key, value) in [
        ("clip", "idle.front"),
        ("clip", "touch.highfive"),
        ("clip", "touch.answer"),
        ("clip", "walk.edge"),
        ("clip", "missing"),
        ("accept", "稍后"),
        ("reply", ""),
        ("accept", &"好".repeat(22)),
        ("reply", "换\n行"),
        ("event", "idle.yawn"),
    ] {
        let mut row = valid.clone();
        row["invite"][key] = json!(value);
        assert!(parse(vec![row]).is_err(), "{key} {value}");
    }
    assert!(parse(vec![]).is_err());
    assert!(parse(vec![valid.clone(), valid.clone()]).is_err());
    let mut a = valid.clone();
    a["example"] = json!(true);
    let mut b = a.clone();
    b["id"] = json!("B08");
    assert!(parse(vec![a.clone(), b]).is_err());
    a["minDay"] = json!(91);
    assert!(parse(vec![a]).is_err());
    let mut rest = line(35, "break", "break", false);
    rest["example"] = json!(true);
    assert!(parse(vec![rest]).is_err());
    let all = (1..=64)
        .rev()
        .map(|id| match id {
            13..=18 => line(id, "night", "night", false),
            35..=36 => line(id, "break", "break", false),
            _ => line(id, "daily", "settled", false),
        })
        .collect();
    let p = parse(all).unwrap();
    assert_eq!(p.proactive.len(), 64);
    assert_eq!(p.proactive[0].id, 1);
    let mut m: Value = serde_json::from_slice(&fixture(vec![valid])).unwrap();
    m["proactive"]["version"] = json!(2);
    assert!(pack::Pack::parse(&serde_json::to_vec(&m).unwrap()).is_err());
}

#[test]
fn formal_lines_each_reach_a_real_paint_and_each_accept_uses_its_bound_clip() {
    let original: Value = serde_json::from_slice(pack::BUNDLED).unwrap();
    if original["version"] == "0.7.0" {
        assert!(pack::bundled().unwrap().proactive.is_empty());
        return;
    }
    let authored = pack::bundled().unwrap();
    let lines = original["proactive"]["lines"].as_array().unwrap();
    assert_eq!(lines.len(), 36);
    let mut examples = vec![];
    let mut topics = [0; 7];
    let mut styles = [0; 6];
    let mut clips = BTreeSet::new();
    let mut count = 0;
    for (index, l) in authored.proactive.iter().enumerate() {
        let id = l.id;
        assert_eq!(id, index as u32 + 1);
        let source = &lines
            .iter()
            .find(|v| v["id"] == format!("B{id:02}"))
            .unwrap();
        let topic = if id > 34 { 6 } else { index / 6 };
        assert_eq!(l.topic as usize, topic);
        topics[topic] += 1;
        styles[l.bubble as usize - 1] += 1;
        if l.example {
            examples.push(id);
        }
        let day = match id {
            25 | 29 => 91,
            27 | 30 => 366,
            _ => 1,
        };
        assert_eq!(l.min_day, day);
        // Isolate this single authored line. All actions, clip data and
        // eligibility gates stay intact. Use real pose changes for loaf.
        let bytes = fixture(vec![(**source).clone()]);
        let db = FileDb::new();
        seeded(&db);
        if source["mind"] == "play" {
            db.connect().execute("UPDATE pet SET seed=4", []).unwrap();
        }
        let hour = match source["when"].as_str().unwrap() {
            "night" => 21,
            "evening" => 17,
            _ => 9,
        };
        let start = T + i64::from(day - 1) * 86_400_000 + i64::from(hour - 9) * i64::from(HOUR);
        let mut h = Host::ready(&db, &bytes, start, 7);
        if source["pose"] == "loaf" {
            assert_eq!(h.event(POLL).token, 0);
            h.advance(60_000);
            h.action(10);
            for _ in 0..1200 {
                let f = h.frame(0);
                if f.base.action == 16 && f.flags & flags::TRANSITION == 0 {
                    break;
                }
                h.advance(250);
            }
            assert_eq!(h.frame(0).base.action, 16);
        }
        if topic == 6 {
            assert_eq!(h.event(POLL).token, 0);
            for _ in 0..46 {
                h.advance(60_000);
                assert_eq!(h.send(h.input(POLL, 1), 0).phase, 0);
            }
            h.advance(60_000);
        }
        let v = h.show();
        assert_eq!((v.line_id, v.bubble), (id, l.bubble as u32));
        if let Some(invite) = &l.invite {
            count += 1;
            let clip = &authored.clips[invite.clip];
            assert_eq!(source["invite"]["clip"], clip.id);
            assert!(clip.duration <= 2000 && !clip.looping);
            clips.insert(clip.id.clone());
            let before = h.life();
            let answer = h.event(YES);
            assert_eq!(answer.remaining_ms, 6000);
            let f = h.frame(0);
            assert_eq!((f.clip as usize, f.base.tile), (invite.clip, clip.reduced));
            assert_eq!(h.life(), before);
        }
        h.advance(6000);
        assert_eq!((h.event(EXPIRE).phase, h.state().missed), (0, 0));
    }
    assert_eq!(topics, [6, 6, 6, 6, 6, 4, 2]);
    assert_eq!(styles, [6; 6]);
    assert_eq!((count, clips.len()), (16, 12));
    assert_eq!(examples, [3, 7, 13, 19, 26, 33]);
}

#[test]
fn example_reads_leave_sqlite_rng_touch_and_reply_cursors_untouched() {
    let mut row = line(19, "secret", "settled", true);
    row["example"] = json!(true);
    let bytes = fixture(vec![row]);
    let db = FileDb::new();
    let control = FileDb::new();
    seeded(&db);
    seeded(&control);
    let mut h = Host::open(&db, &bytes, T);
    let mut other = Host::open(&control, &bytes, T);
    let observer = db.connect();
    let snapshot = || {
        let version = observer
            .query_row("PRAGMA data_version", [], |r| r.get::<_, u64>(0))
            .unwrap();
        let life = with_session(h.ctx, None, |s| {
            s.pet.as_ref().map(|p| (p.record(), p.replies))
        });
        (
            version,
            life,
            h.state(),
            h.frame(0),
            h.life(),
            db.identity(),
        )
    };
    let before = snapshot();
    let f = h.frame(0);
    let token = unsafe { api::pv_probe_touch(h.ctx, &f, 0.5, 0.2) };
    assert_ne!(token, 0);
    for _ in 0..30 {
        let mut ex = PvProactiveExample::default();
        assert_eq!(unsafe { pv_proactive_preview(h.ctx, 2, 0, &mut ex) }, 0);
        assert_eq!((ex.line_id, ex.kind), (19, 2));
        for field in 1..=4 {
            let mut buf = [0u8; 512];
            assert_ne!(
                unsafe { pv_proactive_text(h.ctx, 19, field, buf.as_mut_ptr().cast(), 512) },
                0
            );
        }
        assert_eq!(snapshot(), before);
    }
    assert_eq!(unsafe { api::pv_commit_touch(h.ctx, token) }, 1);
    other.action(1);
    for _ in 0..19 {
        h.action(1);
        other.action(1);
    }
    assert_eq!(db.identity().3, 1);
    h.action(10);
    other.action(10);
    for _ in 0..120 {
        h.advance(2200);
        other.advance(2200);
        assert_eq!((h.frame(0), h.life()), (other.frame(0), other.life()));
        assert_eq!((h.state().next_ms, h.state().flags & SAMPLE), (0, 0));
    }
}
