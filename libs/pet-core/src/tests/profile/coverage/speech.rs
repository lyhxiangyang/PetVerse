use super::*;
use crate::proactive::api::{
    PvProactiveInput as Input, PvProactiveState as State, pv_proactive_event, pv_proactive_set,
    pv_proactive_state, pv_proactive_text,
};

const DAY: i64 = 86_400_000;
// B number, expected wire event, seed and day displacement from synthetic
// 09:00 UTC. Enumerated once across the complete first-round topic ordering,
// with adoption 365 local days earlier. No retries or reduced line pool.
const INVITES: [(u32, u32, i64, i64); 16] = [
    (7, 1401, 19, 11),
    (8, 1402, 19, 18),
    (9, 1403, 4, 5),
    (11, 1401, 19, 64),
    (19, 1404, 4, 1),
    (20, 1405, 4, 14),
    (21, 1406, 4, 26),
    (22, 1407, 4, 6),
    (23, 1408, 19, 0),
    (25, 1409, 4, 21),
    (26, 1404, 4, 57),
    (27, 1403, 4, 2),
    (28, 1410, 4, 132),
    (29, 1411, 19, 1),
    (30, 1402, 4, 27),
    (35, 1412, 11, 8),
];

fn state(h: &Host) -> State {
    let mut out = State::default();
    assert_eq!(unsafe { pv_proactive_state(h.ctx, &mut out) }, 0);
    out
}

fn send(h: &mut Host, op: u32, idle: u32) -> State {
    h.sync(0);
    let before = state(h);
    assert_eq!(before.flags & 4 != 0, idle != 0, "{op} {before:?}");
    let i = Input {
        token: if op <= 2 { 0 } else { before.token },
        op,
        gate: 2,
        flags: match op {
            1..=3 => 1,
            4 => 3,
            _ => 7,
        },
        idle,
        ..Input::default()
    };
    let mut after = State::default();
    assert_eq!(unsafe { pv_proactive_event(h.ctx, &i, &mut after) }, 0);
    assert_eq!(after, state(h));
    h.note(
        "proactive",
        json!({"op":op,"idle":idle,"gate":i.gate,"flags":i.flags,
        "phase":after.phase,"line":after.line_id,"remaining":after.remaining_ms,
        "ticket_changed":before.token!=after.token,"next_ms":after.next_ms}),
    );
    after
}

fn copy(h: &Host, id: u32, field: u32) -> String {
    let mut buf = [0; 512];
    let n = unsafe { pv_proactive_text(h.ctx, id, field, buf.as_mut_ptr().cast(), 512) } as usize;
    assert!(n > 0 && n < buf.len());
    assert_eq!(buf[n], 0);
    String::from_utf8(buf[..n].to_vec()).unwrap()
}

fn invite(h: &mut Host, line: &Value, id: u32, code: u32, left: bool, mode: u32) {
    assert_eq!(state(h).options, 0);
    // Let a genuine placement lock run out. For B35 the long active
    // period includes free travel, so the initial toss is always left.
    h.face(id == 35 || left);
    h.skip(121_000);
    h.sync(0);
    assert_eq!(pv_proactive_set(h.ctx, epoch(h.ctx), 3), 0);
    h.note("proactive_set", json!(3));
    let env = send(h, 1, 0);
    assert_eq!(env.next_ms, 180_000);
    if id == 35 {
        h.skip(180_000);
        for n in 0..46 {
            if n > 0 {
                h.skip(60_000);
            }
            assert_eq!(send(h, 2, 1).phase, 0);
        }
        h.skip(59_000);
    } else {
        h.skip(179_000);
    }
    chain::enable(h);
    if mode == 9 {
        h.cmd(9);
    }
    h.cmd(3);
    h.skip(999);
    assert_eq!(state(h).flags & 4, 0);
    h.advance(1);
    let life = h.life();
    let f = h.frame();
    assert_eq!(
        (
            life.days,
            life.quiet_left_ms,
            f.event,
            h.book.faces_left(f.base.facing_left)
        ),
        (366, 0, 1000, left)
    );
    let prepared = send(h, 2, 2);
    assert_eq!(
        (prepared.phase, prepared.line_id, prepared.kind),
        (1, id, 2),
        "{} {life:?} {f:?} {prepared:?}",
        h.scene
    );
    assert_ne!(prepared.token, 0);
    for (field, text) in [
        (1, &line["text"]),
        (2, &line["invite"]["accept"]),
        (3, &line["invite"]["later"]),
    ] {
        assert_eq!(copy(h, id, field), *text);
    }
    let verified = send(h, 3, 2);
    assert_eq!((verified.phase, verified.token), (2, prepared.token));
    let shown = send(h, 4, 0);
    assert_eq!(
        (shown.phase, shown.token, shown.remaining_ms),
        (3, prepared.token, 15_000)
    );
    h.advance(500);
    let yes = send(h, 6, 0);
    assert_eq!(
        (yes.phase, yes.kind, yes.line_id, yes.remaining_ms),
        (4, 3, id, 6000)
    );
    assert_ne!(yes.token, shown.token);
    assert_eq!(copy(h, id, 4), line["invite"]["reply"]);
    let mut rejected = State::default();
    let stale = Input {
        op: 6,
        token: shown.token,
        gate: 2,
        flags: 7,
        ..Input::default()
    };
    assert_eq!(
        unsafe { pv_proactive_event(h.ctx, &stale, &mut rejected) },
        api::REJECTED
    );
    assert_eq!(state(h), yes);
    h.note("stale_yes", json!(-7));
    let start = h.samples.len();
    chain::without_hint(h, 2000);
    h.claim_mode(
        start,
        code,
        json!({"line":id,"days":life.days,"mind":life.mind,"energy":life.energy}),
        mode,
    );
    let after = h.life();
    assert_eq!(
        (after.mood, after.play_habit, after.calm_habit),
        (life.mood, life.play_habit, life.calm_habit)
    );
    assert_eq!(h.frame().event, 1000);
    assert!(
        h.samples[start..]
            .iter()
            .all(|s| (s.frame.base.x, s.frame.base.y) == (f.base.x, f.base.y))
    );
    h.advance(4000);
    chain::empty(h);
    assert_eq!(send(h, 8, 0).token, 0);
}

pub(super) fn run(s: &mut Suite) {
    let book: Value = serde_json::from_str(include_str!("../../../speech/zh-CN.json")).unwrap();
    let lines = book["proactive"]["lines"].as_array().unwrap();
    assert_eq!(lines.len(), 36);
    assert_eq!(
        lines.iter().filter(|l| l["invite"].is_object()).count(),
        INVITES.len()
    );
    assert_eq!(
        INVITES.iter().map(|i| i.0).collect::<BTreeSet<_>>().len(),
        INVITES.len()
    );
    for (id, code, seed, day) in INVITES {
        let line = &lines[id as usize - 1];
        assert_eq!(line["id"], format!("B{id:02}"));
        assert_eq!(line["invite"]["event"], s.book.names[&code]);
        for left in [true, false] {
            // Enumerated in advance over seeds 1..=24 with unrestricted
            // travel and the same 1000 x 720 work area. Keep seed XOR
            // local-day constant for the three B35 fixtures.
            let (seed, day) = match (id, left, s.size) {
                (35, false, 96) => (1, 14),
                (35, false, 104) => (18, -1),
                _ => (seed, day),
            };
            let utc = T + day * DAY;
            let capture = |mode| {
                let mut h = Host::open(s, &format!("B{id:02}"), seed, utc - 365 * DAY, utc);
                invite(&mut h, line, id, code, left, mode);
                h.report()
            };
            let mut trial = capture(0);
            trial["reduced"] = capture(9);
            s.trials.push(trial);
        }
    }
}
