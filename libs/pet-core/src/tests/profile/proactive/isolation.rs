use super::*;
use crate::{
    Session, Store, Windows,
    tests::{GRID_A, GRID_B, preview},
};
use serde_json::{Value, json};
use std::{ffi::CString, sync::Arc};

fn read(ctx: Handle, id: u32, field: u32) -> String {
    let mut bytes = [0xffu8; 512];
    let n = unsafe { pv_proactive_text(ctx, id, field, bytes.as_mut_ptr().cast(), 512) } as usize;
    assert_eq!(bytes[n], 0);
    String::from_utf8(bytes[..n].to_vec()).unwrap()
}

fn example(ctx: Handle, style: u32, id: u32, status: i32) -> PvProactiveExample {
    let mut out = PvProactiveExample {
        kind: 99,
        line_id: 99,
        bubble: 99,
    };
    assert_eq!(
        unsafe { pv_proactive_preview(ctx, style, id, &mut out) },
        status
    );
    if status < 0 {
        assert_eq!(out, PvProactiveExample::default());
    }
    out
}

fn minimal() -> Value {
    let mut grid: Value = serde_json::from_slice(GRID_A).unwrap();
    for key in ["zones", "manual"] {
        grid.as_object_mut().unwrap().remove(key);
    }
    grid["actions"] = json!([{"id":"base","frames":[0],"fps":1,"loop":true}]);
    grid["events"] = json!({"pose.base":"base"});
    grid
}

fn without_spark() -> Value {
    let mut data: Value = serde_json::from_slice(pack::BUNDLED).unwrap();
    assert!(
        data["events"]
            .as_object_mut()
            .unwrap()
            .remove("answer.spark")
            .is_some()
    );
    assert_eq!(data["events"]["idle.play"], "h.starplay");
    data
}

#[test]
fn six_unconditional_previews_and_actual_representative_ids_are_independent() {
    assert_eq!(pv_proactive_api_version(), 2);
    let mut explicit = without_spark();
    explicit["defaults"]["answer.spark"] = json!("h.starplay");
    let mut renamed = explicit.clone();
    renamed["displayName"] = json!("测试替身");
    renamed["actions"].as_array_mut().unwrap().reverse();
    for (bytes, expected) in [
        (pack::BUNDLED, 36),
        (pack::QINGYA, 20),
        (GRID_A, 20),
        (GRID_B, 20),
        (&serde_json::to_vec(&minimal()).unwrap(), 20),
        (&serde_json::to_vec(&without_spark()).unwrap(), 34),
        (&serde_json::to_vec(&explicit).unwrap(), 36),
        (&serde_json::to_vec(&renamed).unwrap(), 36),
    ] {
        let mut h = Host {
            ctx: preview(bytes),
            at: T,
        };
        h.sync(0);
        assert_eq!(h.state(), State::default());
        example(h.ctx, 1, 0, -7);
        assert!(read(h.ctx, 3, 1).is_empty());
        assert_eq!(unsafe { pv_adopt(h.ctx, c"合成".as_ptr()) }, 0);
        h.advance(GRACE);
        let state = h.state();
        assert_eq!(
            (
                state.options,
                state.saved_options,
                state.flags,
                state.next_ms
            ),
            (0, 0, HAS_EXAMPLES, 0)
        );
        let before = (h.life(), h.frame(0));
        for (i, id) in [3, 10, 1, 24, 6, 33].into_iter().enumerate() {
            let bubble = (i + 1) as u32;
            let by_style = example(h.ctx, bubble, 0, 0);
            assert_eq!(
                by_style,
                PvProactiveExample {
                    line_id: id,
                    kind: 1,
                    bubble
                }
            );
            assert_eq!(by_style, example(h.ctx, 0, id, 0));
            assert!(!read(h.ctx, id, 1).is_empty());
            assert!(read(h.ctx, id, 2).is_empty());
        }
        let mut total = 0;
        for l in speech::lines() {
            let missing = match expected {
                20 => l.invite.is_some(),
                34 => matches!(l.id, 19 | 26),
                _ => false,
            };
            let e = example(h.ctx, 0, l.id, if missing { -7 } else { 0 });
            if !missing {
                total += 1;
                assert_eq!((e.line_id, e.bubble), (l.id, l.bubble as u32));
                assert_eq!(read(h.ctx, l.id, 1), l.text);
            }
            for field in 1..=4 {
                let text = read(h.ctx, l.id, field);
                if missing {
                    assert!(text.is_empty());
                } else if field > 1 {
                    let expected = l.invite.as_ref().map_or("", |i| {
                        [&i.accept, &i.later, &i.reply][field as usize - 2].as_str()
                    });
                    assert_eq!(text, expected);
                }
            }
        }
        assert_eq!(total, expected);
        if total == 36 {
            for (id, bubble, kind) in [
                (3, 1, 1),
                (7, 2, 2),
                (13, 3, 1),
                (19, 4, 2),
                (26, 5, 2),
                (33, 6, 1),
            ] {
                let e = example(h.ctx, 0, id, 0);
                assert_eq!((e.bubble, e.kind), (bubble, kind));
            }
        }
        for (bubble, id) in [(0, 0), (1, 1), (7, 0), (0, 65)] {
            example(h.ctx, bubble, id, -1);
        }
        example(h.ctx, 0, 64, -7);
        assert_eq!(h.set(3), -7);
        h.send(h.input(POLL, PAUSE), -7);
        assert_eq!(h.state(), state);
        assert_eq!(before, (h.life(), h.frame(0)));
    }
}

// The test-only store path admits synthetic LOCAL packs in an isolated
// in-memory connection. Production preview sessions above remain read-only.
fn synthetic(data: &Value, ids: &[u32], options: u32) -> Host {
    let pack = Arc::new(pack::Pack::parse(&serde_json::to_vec(data).unwrap()).unwrap());
    let (store, initial) = Store::open_fixture(":memory:", pack.stamp()).unwrap();
    assert!(initial.is_none());
    let s = Session {
        epoch: 0,
        store,
        pet: None,
        area: None,
        tickets: [None; 2],
        pending_windows: Windows::new(pack.info),
        pack,
        host: Default::default(),
        proactive: Default::default(),
    };
    let mut h = Host {
        ctx: Box::into_raw(Box::new(s)).cast(),
        at: T,
    };
    h.sync(0);
    assert_eq!(unsafe { pv_adopt(h.ctx, c"合成".as_ptr()) }, 0);
    unsafe { pv_bounds(h.ctx, 0., 0., 1000., 720.) }
    h.action(13);
    h.action(9);
    if !ids.is_empty() {
        with_session(h.ctx, (), |s| s.proactive.test_lines(&selection(ids)));
    }
    assert_eq!(h.state().flags, 1 | HAS_EXAMPLES);
    assert_eq!(h.state().next_ms, 0);
    h.advance(GRACE);
    assert_eq!(h.event(POLL).token, 0);
    assert_eq!(h.set(options), 0);
    h.advance(GRACE);
    h
}

#[test]
fn missing_capability_filters_before_ranking_but_general_speech_still_works() {
    let h = synthetic(&minimal(), &[], 3);
    assert_eq!(h.show().kind, 1);
    let no_action = without_spark();
    let h = synthetic(&no_action, &[19, 26], 3);
    assert_eq!(h.event(POLL).token, 0);
    let h = synthetic(&no_action, &[19, 26, 3], 3);
    assert_eq!(h.show().line_id, 3);
    let mut explicit = no_action;
    explicit["defaults"]["answer.spark"] = json!("h.starplay");
    let h = synthetic(&explicit, &[26], 3);
    assert_eq!(h.show().line_id, 26);
    assert_eq!(h.event(YES).kind, 3);
    assert_eq!(h.frame(0).event, Event::AnswerSpark.code());
}

#[test]
fn base_only_can_follow_up_after_chat_without_idle_consent_or_a_touch_binding() {
    let mut h = synthetic(&minimal(), &[], 1);
    assert_eq!((h.state().flags & SAMPLE, h.state().next_ms), (0, 0));
    assert_eq!(h.send(h.input(POLL, PAUSE), 0).token, 0);
    h.action(11);
    h.action(12);
    h.advance(29_999);
    assert_eq!(h.event(POLL).token, 0);
    h.advance(1);
    let shown = h.show();
    assert_eq!(shown.flags & (FOLLOWUP | SAMPLE), FOLLOWUP);
    assert_eq!((shown.kind, shown.remaining_ms), (1, 6000));
    assert!(!read(h.ctx, shown.line_id, 1).is_empty());
    h.advance(6000);
    assert_eq!(h.event(EXPIRE).next_ms, 0);
}

#[test]
fn stale_options_and_receipts_fail_even_after_returning_to_the_same_individual() {
    let db = FileDb::new();
    let h = Host::ready(&db, &invitations(), T, 3);
    let pack = pack::bundled().unwrap();
    let a = CString::new(db.identity().0).unwrap();
    let first = epoch(h.ctx);
    let shown = h.show();
    let old = h.input(YES, 0);
    assert_eq!(old.token, shown.token);
    assert_eq!(
        unsafe { api::pv_adopt_new(h.ctx, first, &pack, c"合成".as_ptr()) },
        0
    );
    let second = epoch(h.ctx);
    assert!(second > first);
    assert_eq!(db.identity().4, 2);
    assert_eq!(
        (h.state().token, h.state().options, h.state().next_ms),
        (0, 0, 0)
    );
    assert_eq!(pv_proactive_set(h.ctx, first, 7), -14);
    h.send(old, -7);
    assert_eq!(h.set(5), 0);
    assert_eq!(
        unsafe { api::pv_select_instance(h.ctx, second, &pack, a.as_ptr()) },
        0
    );
    assert!(epoch(h.ctx) > second);
    let restored = h.state();
    assert_eq!(
        (restored.options, restored.saved_options, restored.token),
        (3, 3, 0)
    );
    for stale in [first, second] {
        assert_eq!(pv_proactive_set(h.ctx, stale, 0), -14);
    }
    h.send(old, -7);
    assert_eq!(h.state(), restored);
    let now = h.at;
    drop(h);
    let mut h = Host::open(&db, &[], now);
    assert_eq!(h.state().options, 3);
    h.advance(GRACE);
    assert_eq!(h.event(POLL).token, 0);
    let db = db.connect();
    let choices: Vec<(u32, i64)> = db
        .prepare("SELECT options,last_shown_ms FROM pet_proactive ORDER BY options")
        .unwrap()
        .query_map([], |r| Ok((r.get(0)?, r.get(1)?)))
        .unwrap()
        .map(Result::unwrap)
        .collect();
    assert_eq!(choices, [(3, now), (5, 0)]);
}

#[test]
fn dirty_revocation_must_be_saved_before_switching() {
    let db = FileDb::new();
    let h = Host::ready(&db, &[], T, 7);
    let pack = pack::bundled().unwrap();
    let original = epoch(h.ctx);
    let change = || unsafe { api::pv_adopt_new(h.ctx, original, &pack, c"合成".as_ptr()) };
    let lock = db.connect();
    lock.execute_batch("BEGIN IMMEDIATE").unwrap();
    assert_eq!(h.set(0), -9);
    assert_eq!(change(), -9);
    assert_eq!(epoch(h.ctx), original);
    assert_eq!(
        (
            h.state().options,
            h.state().flags & DIRTY,
            h.state().next_ms
        ),
        (0, DIRTY, 0)
    );
    lock.execute_batch("ROLLBACK").unwrap();
    assert_eq!(change(), 0);
    assert_eq!(db.identity().4, 2);
    assert_eq!(
        lock.query_row("SELECT sum(options) FROM pet_proactive", [], |r| r
            .get::<_, i64>(0))
            .unwrap(),
        0
    );
}

#[test]
fn stale_write_after_a_lock_cannot_clear_a_revocation_or_overwrite_the_new_revision() {
    let db = FileDb::new();
    let h = Host::ready(&db, &[], T, 3);
    let newer = Host::open(&db, &[], h.at);
    let pack = pack::bundled().unwrap();
    let original = epoch(h.ctx);
    let lock = db.connect();
    lock.execute_batch("BEGIN IMMEDIATE").unwrap();
    assert_eq!(h.set(0), -9);
    lock.execute_batch("ROLLBACK").unwrap();
    assert_eq!(newer.set(7), 0);
    for _ in 0..2 {
        assert_eq!(
            unsafe { api::pv_adopt_new(h.ctx, original, &pack, c"合成".as_ptr()) },
            -9
        );
        let state = h.state();
        assert_eq!(state.flags, HAS_EXAMPLES | DIRTY);
        assert_eq!((state.options, state.next_ms, state.token), (0, 0, 0));
        assert_eq!(epoch(h.ctx), original);
        assert_eq!(db.identity().4, 1);
        h.sync(0);
    }
    assert_eq!(
        lock.query_row("SELECT options FROM pet_proactive", [], |r| r
            .get::<_, i64>(0))
            .unwrap(),
        7
    );
}
