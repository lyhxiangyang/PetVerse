//! Public ticket and awake-clock regressions. Synthetic C clients never
//! borrow a Pet, change a runtime clock, or bypass the displayed-frame probe.
use super::{epoch, motion::Replay};
use crate::{
    PvFrameEx,
    api::{INVALID, REJECTED, STALE},
    flags::*,
    pack::Pack,
    pet::chain::*,
};
use serde_json::{Value, json};
use std::ptr;

mod actors;
mod boundaries;
mod manifests;
mod programs;

fn actor() -> Value {
    let mut v = super::roam::fictional(false, false);
    v["schema"] = json!(7);
    v["facing"] = json!("left");
    v["actions"] = json!([
        {"id":"sit","frames":[0,1],"loop":true,"fps":4,"zones":"body","reduced":2},
        {"id":"shared","frames":[3,4],"ms":[100,300]},
        {"id":"end","frames":[1,5,4],"ms":[100,400,100],"reduced":5},
        {"id":"again","frames":[2,6,3],"ms":[120,480,100],"reduced":6}
    ]);
    v["zones"] = json!({"body":[
        {"part":"a","rect":[0.1,0.1,0.3,0.4],"closed":[true,true,true,false]},
        {"part":"b","rect":[0.4,0.1,0.5,0.4]},
        {"part":"b","rect":[0.8,0.1,0.9,0.4]},
        {"part":"c","rect":[0.6,0.1,0.7,0.4]},
        {"part":"d","rect":[0.1,0.6,0.2,0.8]}
    ]});
    v["reactions"] = json!({"glow":{"clip":"shared","fx":"spark"}});
    v["events"] = json!({
        "pose.base":"sit","touch.pat":"shared","hover.greet":"shared",
        "touch.part.a":"shared","touch.part.b":{"reaction":"glow"},
        "touch.part.c":"shared","touch.part.d":"shared",
        "chain.pair":"end","chain.repeat":"again"
    });
    v["chains"] = json!([
        {"from":"a","to":"b","mark":"feather","at":[0.85,0.25]},
        {"from":"b","to":"b","mark":"star","at":[0.4,0.25]},
        {"from":"c","to":"a","mark":"ring","at":[0.3,0.25]}
    ]);
    v
}

fn call(h: &Replay, token: u64, op: u32, frame: Option<&PvFrameEx>) -> Result<PvChainState, i32> {
    let mut out = PvChainState {
        token: 99,
        u: 1.,
        v: 1.,
        phase: 9,
        mark: 9,
        event: 9,
        left_ms: 9,
    };
    let displayed = frame.map_or(ptr::null(), ptr::from_ref);
    let code = unsafe { pv_chain(h.0, epoch(h.0), token, op, displayed, &mut out) };
    if code != 0 {
        assert_eq!(out, PvChainState::default());
        return Err(code);
    }
    if out.phase == PHASE_IDLE {
        assert_eq!(out, PvChainState::default());
    } else {
        assert!(out.token != 0 && out.left_ms != 0);
    }
    Ok(out)
}

fn state(h: &Replay) -> PvChainState {
    call(h, 0, STATE, None).unwrap()
}

fn empty(h: &Replay) {
    assert_eq!(state(h), PvChainState::default());
}

fn enable(h: &Replay) {
    assert_eq!(call(h, 0, ENABLE, None), Ok(PvChainState::default()));
}

fn setup() -> Replay {
    let h = Replay::preview(&actor());
    h.command(13);
    enable(&h);
    h
}

fn probe(h: &Replay, x: f64, y: f64) -> u64 {
    let frame = h.step(0);
    let u = if frame.base.facing_left != 0 {
        1. - x
    } else {
        x
    };
    h.probe(&frame, u, y)
}

fn present(h: &Replay) -> PvChainState {
    let ready = state(h);
    assert_eq!(ready.phase, PHASE_READY);
    let f = h.step(0);
    assert_eq!(f.flags & (TRANSITION | TAPPABLE), TAPPABLE);
    assert_ne!(f.zone_set, 0);
    let hint = call(h, ready.token, PRESENT, Some(&f)).unwrap();
    assert_eq!(
        hint,
        PvChainState {
            phase: PHASE_SHOWN,
            left_ms: 6000,
            ..ready
        }
    );
    assert_eq!(state(h), hint);
    hint
}

fn show(h: &Replay) -> PvChainState {
    assert_eq!(h.commit(probe(h, 0.2, 0.25)), 0);
    assert_eq!(h.step(399).event, 1014);
    empty(h);
    assert_eq!(h.step(1).event, 1000);
    present(h)
}

#[test]
fn actual_part_not_shared_clip_selects_target_mark_and_effect_in_both_directions() {
    for flip in [false, true] {
        for (from, to, mark, anchor, event) in [
            (0.2, 0.45, 1, 0.85, 1801),
            (0.2, 0.85, 1, 0.85, 1801),
            (0.45, 0.85, 2, 0.4, 1802),
            (0.85, 0.4, 2, 0.4, 1802),
            (0.65, 0.3, 5, 0.3, 1801),
        ] {
            let h = setup();
            if flip {
                h.release(420., 624., 320., 0.);
                h.step(1000);
            }
            assert_eq!(h.step(0).base.facing_left, flip as u32);
            let fx = if mark == 2 { 2 } else { 0 };
            assert_eq!(h.commit(probe(&h, from, 0.25)), fx);
            assert_eq!(h.step(0).clip, 1);
            h.step(400);
            let hint = present(&h);
            assert_eq!((hint.mark, hint.event, hint.v), (mark, event, 0.25));
            assert_eq!(hint.u, if flip { 1. - anchor } else { anchor });
            assert_eq!(h.commit(probe(&h, to, 0.25)), if mark == 5 { 0 } else { 2 });
            let end = h.step(0);
            assert_eq!((end.event, end.zone_set), (event, 0));
            let next = h.step(end.base.next_ms);
            assert_eq!(next.event, event);
            assert_ne!(next.physical, end.physical);
            assert_eq!(h.step(900).event, 1000);
            empty(&h);
        }
    }
}

#[test]
fn only_real_receipt_starts_six_seconds_and_no_op_can_extend_it() {
    let h = setup();
    assert_eq!(pv_chain_api_version(), 1);
    let t = probe(&h, 0.2, 0.25);
    assert_eq!(h.commit(t), 0);
    h.command(14);
    assert_eq!(h.step(400).base.next_ms, 250);
    let hint = state(&h);
    assert_eq!(hint.left_ms, 250);
    let frame = h.step(249);
    assert_eq!(frame.base.next_ms, 1);
    for op in [STATE, ENABLE] {
        assert_eq!(call(&h, 0, op, None).unwrap().left_ms, 1);
        assert_eq!(frame, h.step(0));
    }
    let mut out = hint;
    assert_eq!(
        unsafe { pv_chain(h.0, epoch(h.0) + 1, hint.token, PRESENT, &frame, &mut out) },
        STALE
    );
    assert_eq!(out, PvChainState::default());
    for (token, op, f) in [
        (1, STATE, None),
        (0, STATE, Some(&frame)),
        (1, RESET, None),
        (0, DISMISS, None),
        (0, ENABLE, Some(&frame)),
        (0, 9, None),
        (hint.token, PRESENT, None),
        (0, PRESENT, Some(&frame)),
        (hint.token, DISMISS, Some(&frame)),
    ] {
        assert_eq!(call(&h, token, op, f), Err(INVALID));
    }
    for i in 0..11 {
        let mut stale = frame;
        match i {
            0 => stale.input_stamp += 1,
            1 => stale.base.tile += 1,
            2 => stale.physical += 1,
            3 => stale.base.facing_left ^= 1,
            4 => stale.reserved = 1,
            5 => stale.zone_set = 0,
            6 => stale.base.x += 1.,
            7 => stale.flags ^= TAPPABLE,
            8 => stale.event = 1014,
            9 => stale.clip += 1,
            _ => stale.base.reduced = 1,
        }
        assert_eq!(call(&h, hint.token, PRESENT, Some(&stale)), Err(REJECTED));
    }
    assert_eq!(call(&h, t, PRESENT, Some(&frame)), Err(REJECTED));
    let shown = present(&h);
    h.command(14);
    let later = h.step(250);
    assert_eq!(
        later.flags & (HOVER_ELIGIBLE | HOVER_PENDING | HOVER_GREETING | INVITING),
        0
    );
    assert_eq!(call(&h, shown.token, PRESENT, Some(&later)), Err(REJECTED));
    assert_eq!(call(&h, t, DISMISS, None), Err(REJECTED));
    assert_eq!(state(&h).left_ms, 5750);
    assert_eq!(call(&h, 0, ENABLE, None), Ok(state(&h)));
    assert_eq!(
        call(&h, shown.token, DISMISS, None),
        Ok(PvChainState::default())
    );
    assert_eq!(call(&h, shown.token, DISMISS, None), Err(REJECTED));
    h.command(14);
    assert_eq!(h.step(200).event, 1015);
}
