//! Public ABI replays. Only the seed of a freshly adopted, closed
//! synthetic SINGLE database is fixed. No runtime state is injected.
use super::{FileDb, TestPack, epoch, ledge::seeded};
use crate::{
    PvFrameEx,
    api::{self, INVALID, REJECTED},
    flags::*,
    pack::{BUNDLED, QINGYA},
    pet::{companion::*, ledge as l},
    pv_roam_scene,
    tests::motion::Replay,
    windows::PvWindow,
};
use std::ptr;

mod authority;
mod crossing;
mod ground;
mod scheduling;

const PAIR: [PvWindow; 2] = [
    PvWindow {
        id: 41,
        left: 40.,
        top: 300.,
        right: 487.,
        bottom: 610.,
    },
    PvWindow {
        id: 42,
        left: 513.,
        top: 300.,
        right: 960.,
        bottom: 610.,
    },
];

fn scene(h: &Replay, op: u32, rows: &[PvWindow]) {
    let p = if rows.is_empty() {
        ptr::null()
    } else {
        rows.as_ptr()
    };
    assert_eq!(
        unsafe { pv_roam_scene(h.0, epoch(h.0), op, p, rows.len() as u32) },
        0
    );
}

fn ledge(h: &Replay, token: u64, op: u32, rows: &[PvWindow]) -> Result<l::PvLedgeState, i32> {
    let p = if rows.is_empty() {
        ptr::null()
    } else {
        rows.as_ptr()
    };
    let mut out = l::PvLedgeState {
        token: 1,
        ..Default::default()
    };
    let status = unsafe { l::pv_ledge(h.0, epoch(h.0), token, op, p, rows.len() as u32, &mut out) };
    if status != 0 {
        assert_eq!(out, l::PvLedgeState::default());
        return Err(status);
    }
    assert_eq!(out.token == 0, out.phase == l::PHASE_IDLE);
    if out.phase == l::PHASE_POINT {
        assert!((1..=600).contains(&out.contact_ms));
    } else if out.phase != l::PHASE_AIR {
        assert_eq!(out.contact_ms, 0);
    }
    Ok(out)
}

fn ledge_state(h: &Replay) -> l::PvLedgeState {
    ledge(h, 0, l::STATE, &[]).unwrap()
}

fn call(
    h: &Replay,
    token: u64,
    op: u32,
    arg: u32,
    frame: Option<&PvFrameEx>,
    u: f64,
    v: f64,
) -> Result<PvCompanionState, i32> {
    let mut out = PvCompanionState {
        token: 1,
        ticket: 2,
        phase: 3,
        enabled: 4,
        left_ms: 5,
        count: 6,
    };
    let f = frame.map_or(ptr::null(), ptr::from_ref);
    let status = unsafe { pv_companion(h.0, epoch(h.0), token, op, arg, f, u, v, &mut out) };
    if status != 0 {
        assert_eq!(out, PvCompanionState::default());
        return Err(status);
    }
    assert_eq!(out.phase == PHASE_IDLE, out.token == 0);
    assert_eq!(out.phase == PHASE_IDLE, out.left_ms == 0);
    assert_eq!(out.ticket != 0, op == PRESS);
    Ok(out)
}

fn state(h: &Replay) -> PvCompanionState {
    call(h, 0, STATE, 0, None, 0., 0.).unwrap()
}

fn enable(h: &Replay, op: u32, mask: u32) -> u32 {
    call(h, 0, op, mask, None, 0., 0.).unwrap().enabled
}

fn enrolled(data: &[u8], seed: i64, size: u32, mask: u32) -> (FileDb, Replay) {
    let (file, h) = seeded(data, seed, size);
    ledge(&h, 0, l::ENABLE, &[]).unwrap();
    assert_eq!(enable(&h, ENABLE, mask), mask);
    scene(&h, 1, &[]);
    (file, h)
}

fn press(h: &Replay, arg: u32) -> u64 {
    let f = h.step(0);
    let u = if f.base.facing_left == 0 { 0.55 } else { 0.45 };
    let s = state(h);
    let p = call(h, s.token, PRESS, arg, Some(&f), u, 0.72).unwrap();
    assert_eq!(
        p,
        PvCompanionState {
            ticket: p.ticket,
            ..state(h)
        }
    );
    p.ticket
}

// Stop on the public frame that owns the opportunity, sampling only
// synthetic rows and observing every requested semantic deadline.
fn seek(
    h: &Replay,
    rows: &[PvWindow],
    limit: u32,
    mut found: impl FnMut(&PvFrameEx) -> bool,
) -> Option<u32> {
    let mut now = 0;
    let mut next_sample = 0;
    let mut air_sample = 0;
    while now <= limit {
        let mut f = h.step(0);
        if f.flags & SCENE_DUE != 0 {
            scene(h, 3, rows);
            air_sample = now;
            f = h.step(0);
        }
        if f.flags & LEDGE_DUE != 0 {
            let due = ledge_state(h);
            let sample = if due.phase == l::PHASE_CORNER {
                &[][..]
            } else {
                rows
            };
            ledge(h, due.token, l::VERIFY, sample).unwrap();
            next_sample = now + 200;
            air_sample = now;
            f = h.step(0);
        } else if h.support() != 0 && now >= next_sample {
            ledge(h, 0, l::SAMPLE, rows).unwrap();
            f = h.step(0);
            next_sample = now + 200;
        }
        if found(&f) {
            return Some(now);
        }
        if now == limit {
            break;
        }
        let mut dt = if f.base.next_ms == 0 {
            200
        } else {
            f.base.next_ms.min(200)
        }
        .min(limit - now);
        if h.support() != 0 {
            dt = dt.min(next_sample - now);
        }
        if f.flags & ROAM_AIR != 0 && now + dt - air_sample >= 80 {
            scene(h, 3, rows);
            air_sample = now;
        } else if f.flags & CROSS_AIR != 0 {
            let air = ledge_state(h);
            if now + dt - air_sample >= 80 || (air.contact_ms > 0 && dt >= air.contact_ms) {
                ledge(h, air.token, l::AIR, rows).unwrap();
                air_sample = now;
            }
        }
        assert_ne!(dt, 0);
        h.step(dt);
        now += dt;
    }
    None
}

#[test]
fn final_millisecond() {
    for data in [BUNDLED, QINGYA] {
        for game in [BUBBLE, RHYTHM] {
            let (_file, h) = enrolled(data, 4, 96, game);
            let t = seek(&h, &[], 500000, |_| {
                matches!(state(&h).phase, PHASE_BUBBLE_OFFER | PHASE_RHYTHM_OFFER)
            })
            .unwrap();
            let offer = state(&h);
            assert!(t >= 45_000);
            assert_eq!(offer.left_ms, if game == BUBBLE { 4000 } else { 4500 });
            h.step(offer.left_ms - 81);
            let ticket = press(&h, 500);
            h.step(80);
            assert_eq!(state(&h).left_ms, 1170);
            h.step(600 + 500);
            assert_eq!(state(&h).left_ms, 70);
            assert_eq!(h.commit(ticket), 0);
            assert_eq!(
                state(&h).phase,
                if game == BUBBLE {
                    PHASE_BUBBLE_LIFT
                } else {
                    PHASE_RHYTHM_LISTEN
                }
            );
            assert_eq!(h.commit(ticket), REJECTED);
            println!(
                "game={game} start={t} down={} debt=80 held_left_before_commit=70 phase={}",
                offer.left_ms - 1,
                state(&h).phase
            );
        }
    }
}

fn start(data: &[u8], size: u32, game: u32) -> (FileDb, Replay) {
    let (file, h) = enrolled(data, 4, size, game);
    assert_eq!(
        seek(&h, &[], 60_000, |_| state(&h).phase != 0),
        Some(50_367)
    );
    assert_eq!(
        state(&h).phase,
        if game == BUBBLE {
            PHASE_BUBBLE_OFFER
        } else {
            PHASE_RHYTHM_DEMO
        }
    );
    (file, h)
}

fn offer(data: &[u8], size: u32, game: u32) -> (FileDb, Replay) {
    let (file, h) = start(data, size, game);
    if game == RHYTHM {
        h.step(1120);
        assert_eq!(state(&h).phase, PHASE_RHYTHM_OFFER);
    }
    (file, h)
}

fn listen() -> (FileDb, Replay) {
    let (file, h) = offer(BUNDLED, 96, RHYTHM);
    let ticket = press(&h, 500);
    h.step(500);
    assert_eq!(h.commit(ticket), 0);
    assert_eq!(
        (state(&h).phase, state(&h).left_ms),
        (PHASE_RHYTHM_LISTEN, 3000)
    );
    (file, h)
}

fn beat(h: &Replay, wait: u32, hold: u32) -> i32 {
    h.step(wait);
    let ticket = press(h, 0);
    h.step(hold);
    h.commit(ticket)
}

fn cancel(h: &Replay) {
    let old = state(h);
    assert_ne!(old.token, 0);
    assert_eq!(
        call(h, old.token, CANCEL, 0, None, 0., 0.).unwrap().phase,
        0
    );
    assert_eq!(call(h, old.token, CANCEL, 0, None, 0., 0.), Err(REJECTED));
}
