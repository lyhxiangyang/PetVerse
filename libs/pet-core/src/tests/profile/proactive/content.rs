use super::*;
use crate::flags;
use std::collections::BTreeSet;

#[test]
fn formal_lines_each_reach_a_real_paint_and_each_accept_uses_its_bound_clip() {
    let authored = pack::bundled().unwrap();
    let lines = speech::lines();
    assert_eq!(lines.len(), 36);
    let mut examples = vec![];
    let mut topics = [0; 7];
    let mut styles = [0; 6];
    let mut clips = BTreeSet::new();
    let mut events = BTreeSet::new();
    let mut count = 0;
    for (index, l) in lines.iter().enumerate() {
        let id = l.id;
        assert_eq!(id, index as u32 + 1);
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
        // Restrict only the candidate pool. All timing, authorization,
        // activity, support, mind and pose gates use real core events.
        let db = FileDb::new();
        db.seed(
            if l.mind == Some(crate::routine::PLAYFUL) {
                4
            } else {
                19
            },
            T,
            71,
        );
        let hour = match l.when {
            When::Night => 21,
            When::Evening => 17,
            _ => 9,
        };
        let start = T + i64::from(day - 1) * 86_400_000 + i64::from(hour - 9) * i64::from(HOUR);
        let mut h = Host::ready(&db, std::slice::from_ref(l), start, 7);
        if l.pose == Some(Event::Rest) {
            assert_eq!(h.event(POLL).token, 0);
            h.advance(60_000);
            h.action(10);
            for _ in 0..1200 {
                let f = h.frame(0);
                if f.event == Event::Rest.code() && f.flags & flags::TRANSITION == 0 {
                    break;
                }
                h.advance(250);
            }
            assert_eq!(h.frame(0).event, Event::Rest.code());
        }
        if l.when == When::Break {
            assert_eq!(h.event(POLL).token, 0);
            for _ in 0..46 {
                h.advance(60_000);
                assert_eq!(h.send(h.input(POLL, 1), 0).phase, 0);
            }
            h.advance(60_000);
        }
        let mut by_id = PvProactiveExample::default();
        assert_eq!(unsafe { pv_proactive_preview(h.ctx, 0, id, &mut by_id) }, 0);
        let v = h.show();
        assert_eq!((v.line_id, v.bubble), (id, l.bubble as u32));
        assert_eq!(
            (by_id.line_id, by_id.kind, by_id.bubble),
            (id, v.kind, v.bubble)
        );
        if let Some(invite) = &l.invite {
            count += 1;
            let binding = authored.binding(invite.event).unwrap();
            let clip = &authored.clips[binding.clip];
            let expected = match id {
                7 | 11 => (Event::AnswerCozy, "touch.pat"),
                8 | 30 => (Event::AnswerTidy, "idle.wash"),
                9 | 27 => (Event::AnswerBreeze, "h.flutter"),
                19 | 26 => (Event::AnswerSpark, "h.starplay"),
                20 => (Event::AnswerLook, "idle.look"),
                21 => (Event::AnswerTap, "touch.swat"),
                22 => (Event::AnswerGaze, "touch.hover"),
                23 => (Event::AnswerRest, "idle.rest"),
                25 => (Event::AnswerSurprise, "h.sneeze"),
                28 => (Event::AnswerHop, "h.pounce"),
                29 => (Event::AnswerRoll, "play.roll"),
                35 => (Event::AnswerStretch, "idle.yawn"),
                _ => panic!("unexpected invitation B{id:02}"),
            };
            assert_eq!((invite.event, clip.id.as_str()), expected);
            assert!(clip.duration <= 2000 && !clip.looping);
            clips.insert(binding.clip);
            events.insert(invite.event.code());
            let before = h.life();
            let answer = h.event(YES);
            assert_eq!(answer.remaining_ms, 6000);
            assert_ne!(answer.token, v.token);
            let f = h.frame(0);
            assert_eq!(f.event, invite.event.code());
            assert_eq!((f.clip as usize, f.base.tile), (binding.clip, clip.reduced));
            assert_eq!(h.life(), before);
        }
        h.advance(6000);
        assert_eq!((h.event(EXPIRE).phase, h.state().missed), (0, 0));
    }
    assert_eq!(topics, [6, 6, 6, 6, 6, 4, 2]);
    assert_eq!(styles, [4, 6, 7, 6, 7, 6]);
    assert_eq!((count, clips.len(), events.len()), (16, 12, 12));
    assert_eq!(examples, [1, 3, 6, 10, 24, 33]);
}

#[test]
fn example_reads_leave_sqlite_rng_touch_and_reply_cursors_untouched() {
    let db = FileDb::new();
    let control = FileDb::new();
    seeded(&db);
    seeded(&control);
    let mut h = Host::open(&db, &[], T);
    let mut other = Host::open(&control, &[], T);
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
    let token = unsafe { api::pv_probe_touch_v2(h.ctx, &f, 0.5, 0.2) };
    assert_ne!(token, 0);
    for _ in 0..30 {
        let mut ex = PvProactiveExample::default();
        assert_eq!(unsafe { pv_proactive_preview(h.ctx, 2, 0, &mut ex) }, 0);
        assert_eq!((ex.line_id, ex.kind), (10, 1));
        assert_eq!(unsafe { pv_proactive_preview(h.ctx, 0, 19, &mut ex) }, 0);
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
    other.pat();
    for _ in 0..19 {
        h.pat();
        other.pat();
    }
    assert_eq!(db.identity().3, 1);
    h.action(10);
    other.action(10);
    for _ in 0..120 {
        h.advance(2200);
        other.advance(2200);
        let (mut a, mut b) = (h.frame(0), other.frame(0));
        assert_ne!(a.input_stamp, b.input_stamp);
        // Only the non-reusable input stamp must differ across sessions.
        a.input_stamp = 0;
        b.input_stamp = 0;
        assert_eq!((a, h.life()), (b, other.life()));
        assert_eq!((h.state().next_ms, h.state().flags & SAMPLE), (0, 0));
    }
}
