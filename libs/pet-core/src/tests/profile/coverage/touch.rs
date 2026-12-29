use super::*;
use crate::{
    pet::echo::{PvEchoState, pv_echo},
    pv_reply_ex,
};

type Dot = (u32, u32);
// Pixel centres selected in opaque interiors shared by every frame of
// each reachable pose. The offline verifier independently decodes PNGs.
const STAR: &[(&str, u32, &[Dot])] = &[
    (
        "front",
        1000,
        &[
            (129, 110),
            (42, 151),
            (215, 151),
            (90, 227),
            (162, 227),
            (129, 188),
        ],
    ),
    (
        "loaf",
        1001,
        &[(124, 238), (32, 204), (216, 183), (125, 188)],
    ),
];
const QINGYA: &[(&str, u32, &[Dot])] = &[
    (
        "seated",
        1000,
        &[(131, 62), (134, 126), (74, 201), (136, 230)],
    ),
    (
        "resting",
        1001,
        &[(127, 68), (135, 134), (84, 203), (138, 227)],
    ),
    (
        "standing",
        1002,
        &[(130, 31), (133, 89), (77, 196), (144, 225)],
    ),
];

fn pose(h: &mut Host, code: u32, left: bool) {
    h.cmd(if code == 1002 { 4 } else { 3 });
    let until = h.now + 60_000;
    loop {
        let f = h.frame();
        if f.event == code && f.flags & flags::TRANSITION == 0 {
            assert_eq!(h.book.faces_left(f.base.facing_left), left);
            assert_ne!(f.zone_set, 0);
            return;
        }
        assert!(h.now < until, "pose {code} did not appear");
        h.sample(h.delay(&f).min(until - h.now));
    }
}

fn tap(h: &mut Host, (x, y): Dot) -> i32 {
    let frame = h.frame();
    let px = if frame.base.facing_left != 0 {
        255 - x
    } else {
        x
    };
    let u = (f64::from(px) + 0.5) / 256.;
    let v = (f64::from(y) + 0.5) / 256.;
    let ticket = unsafe { api::pv_probe_touch_v2(h.ctx, &frame, u, v) };
    assert_ne!(ticket, 0);
    let result = unsafe { api::pv_commit_touch(h.ctx, ticket) };
    assert!(result >= 0);
    assert_eq!(
        unsafe { api::pv_commit_touch(h.ctx, ticket) },
        api::REJECTED
    );
    h.note(
        "probe_commit",
        json!({"point":[px,y],"tile":frame.base.tile,"physical":frame.physical,
        "left":frame.base.facing_left,"zones":frame.zone_set,"flags":frame.flags,
        "index":frame.clip,"effect":result,"reused":-7}),
    );
    result
}

fn regions(h: &mut Host, left: bool) {
    h.face(left);
    let star = h.book.name == "starmoon";
    let table = if star { STAR } else { QINGYA };
    let m = &h.book.source;
    let zones = m["zones"].as_object().unwrap();
    assert_eq!(zones.len(), table.len());
    pose(h, 1000, left);
    let mood = h.life().mood;
    let effect = tap(h, if star { (100, 70) } else { (160, 175) });
    assert_eq!(effect, i32::from(star));
    assert_eq!(h.life().mood, mood + 5);
    h.watch(720, &[1013]);
    for &(name, code, points) in table {
        let group = zones[name].as_array().unwrap();
        assert_eq!(group.len(), points.len());
        for (index, &dot) in points.iter().enumerate() {
            pose(h, code, left);
            let frame = h.frame();
            assert_eq!(m["actions"][frame.clip as usize]["zones"], name);
            assert_eq!(zones.keys().nth(frame.zone_set as usize - 1).unwrap(), name);
            let part = group[index]["part"].as_str().unwrap();
            let before = h.life();
            let effect = tap(h, dot);
            let target = &m["events"][format!("touch.part.{part}")];
            let fx = target["reaction"]
                .as_str()
                .and_then(|r| m["reactions"][r]["fx"].as_str());
            assert_eq!(
                effect,
                match fx {
                    Some("spark") => 2,
                    Some("heart") => 1,
                    _ => 0,
                }
            );
            let after = h.life();
            if before.reward_left_ms > 0 {
                assert_eq!(
                    (after.mood, after.reward_left_ms),
                    (before.mood, before.reward_left_ms)
                );
            }
            let first = h.samples.len();
            h.advance(2100);
            h.claim(first, 1014, json!({"zone":name,"rect":index,"part":part}));
        }
    }
}

fn perform(h: &mut Host, id: u32) {
    assert_eq!(unsafe { api::pv_perform(h.ctx, epoch(h.ctx), id) }, 0);
    h.note("perform", json!(id));
}

fn menu(h: &mut Host, left: bool) {
    h.face(left);
    let items = h.book.source["manual"].as_array().unwrap();
    assert_eq!(items.len(), if h.book.name == "starmoon" { 5 } else { 6 });
    for (i, item) in items.iter().enumerate() {
        let id = i as u32 + 1;
        let label = h.book.text(7, id);
        assert_eq!(item["name"], label);
        perform(h, id);
        let first = h.samples.len();
        h.advance(3000);
        h.claim(first, 1018, json!({"menu":id,"label":label}));
    }
    assert_eq!(
        unsafe { api::pv_perform(h.ctx, epoch(h.ctx), items.len() as u32 + 1) },
        api::INVALID
    );
    h.cmd(3);
    let f = h.frame();
    let intent = unsafe { api::pv_probe_intent(h.ctx, &f, 1) };
    assert_ne!(intent, 0);
    let before = h.life();
    assert_eq!(unsafe { api::pv_commit_touch(h.ctx, intent) }, 0);
    assert_eq!(h.life().mood, before.mood);
    h.note("pat_intent", json!(1));
    h.watch(700, &[1013]);
}

fn high_five(h: &mut Host, left: bool) {
    h.face(left);
    h.cmd(14);
    h.advance(199);
    assert_ne!(h.frame().flags & flags::HOVER_PENDING, 0);
    h.advance(1);
    h.watch(1000, &[1015]);
    assert_eq!(h.frame().event, 1016);
    let m = &h.book.source;
    let accept = &m["actions"][h.frame().clip as usize]["acceptWindowMs"];
    let open = accept[0].as_u64().unwrap() as u32;
    let close = accept[1].as_u64().unwrap() as u32;
    let start = h.samples.len();
    h.advance(open - 1);
    assert_eq!(h.frame().flags & flags::CAN_ACCEPT, 0);
    h.advance(1);
    assert_ne!(h.frame().flags & flags::CAN_ACCEPT, 0);
    h.advance(close - open - 1);
    assert_ne!(h.frame().flags & flags::CAN_ACCEPT, 0);
    h.advance(1);
    assert_eq!(h.frame().flags & flags::CAN_ACCEPT, 0);
    h.claim(start, 1016, json!({"via":"hover","window":[open,close]}));
    h.watch(1400, &[1128]);
    h.cmd(15);
    perform(h, 0);
    let start = h.samples.len();
    h.advance(open);
    h.claim(start, 1016, json!({"via":"menu","menu":0}));
    assert_ne!(h.frame().flags & flags::CAN_ACCEPT, 0);
    assert_eq!(tap(h, (127, 127)), 0);
    assert_eq!(h.life().play_habit, 1);
    h.watch(1800, &[1017]);
}

fn echo(h: &mut Host, token: u64, op: u32) -> PvEchoState {
    let mut state = PvEchoState::default();
    assert_eq!(
        unsafe { pv_echo(h.ctx, epoch(h.ctx), token, op, &mut state) },
        0
    );
    h.note(
        "echo",
        json!([op, state.phase, state.input_count, state.replay_count]),
    );
    state
}

fn chat_and_echo(h: &mut Host, left: bool) {
    h.face(left);
    let token = echo(h, 0, 1).token;
    for (i, ms) in [0, 300, 700].into_iter().enumerate() {
        h.advance(ms);
        assert_eq!(echo(h, token, 2).input_count, i as u32 + 1);
    }
    h.advance(299);
    assert_eq!(echo(h, 0, 4).replay_count, 0);
    h.advance(1);
    for (n, gap) in [300, 700, 180].into_iter().enumerate() {
        assert_eq!(echo(h, 0, 4).replay_count, n as u32 + 1);
        h.watch(gap, &[1511 + n as u32]);
    }
    assert_eq!(echo(h, 0, 4).phase, 4);
    echo(h, token, 3);

    h.cmd(11);
    h.watch(1050, &[1127]);
    for category in 0..3 {
        let mut replies = BTreeSet::new();
        for _ in 0..4 {
            let mut buf = [0; 512];
            let mut style = 0;
            let n = unsafe {
                pv_reply_ex(
                    h.ctx,
                    epoch(h.ctx),
                    category,
                    buf.as_mut_ptr().cast(),
                    512,
                    &mut style,
                )
            };
            assert!(n > 0 && n < 512 && (1..=6).contains(&style));
            assert!(replies.insert(buf[..n as usize].to_vec()));
            h.note("reply", json!([category, style]));
            h.watch(2100, &[1301 + category]);
        }
    }
    h.cmd(12);
}

pub(super) fn run(s: &mut Suite) {
    for left in [true, false] {
        s.scene("touch", 19, |h| regions(h, left));
        s.scene("manual", 19, |h| menu(h, left));
        s.scene("high-five", 19, |h| high_five(h, left));
        s.scene("echo-chat", 19, |h| chat_and_echo(h, left));
    }
}
