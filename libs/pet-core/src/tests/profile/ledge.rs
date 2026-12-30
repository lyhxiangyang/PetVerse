//! Public-entry replay. Only initial, closed, synthetic profiles are seeded.
//! No runtime mode, energy, deadline, intent history or ticket is injected.
use super::{FileDb, T, TestPack, epoch, identity};
use crate::{
    PvFrameEx,
    api::{INVALID, REJECTED, SINGLE, STALE},
    flags::*,
    life::pv_life_sync,
    pack::{BUNDLED, Pack, QINGYA},
    pet::{echo::pv_play_reset, ledge::*},
    pv_adopt, pv_bounds, pv_close, pv_roam_scene,
    tests::motion::Replay,
    windows::PvWindow,
};
use serde_json::{Value, json};
use std::{ffi::CString, ptr};

mod banks;
mod limits;
mod packs;
mod scenes;
mod sides;

const A: PvWindow = PvWindow {
    id: 1,
    left: 100.,
    top: 174.,
    right: 300.,
    bottom: 600.,
};
const B: PvWindow = PvWindow {
    id: 2,
    left: 332.,
    right: 532.,
    ..A
};
const WIDE: PvWindow = PvWindow {
    top: 360.,
    right: 900.,
    ..A
};

// Bind the file first so Replay closes SQLite before directory cleanup, even on unwind.
pub(super) fn seeded(data: &[u8], seed: i64, size: u32) -> (FileDb, Replay) {
    let file = FileDb::new();
    let path = CString::new(file.0.to_str().unwrap()).unwrap();
    let pack = TestPack::new(data);
    let ctx = pack.open(&path, SINGLE).unwrap();
    unsafe {
        assert_eq!(pv_life_sync(ctx, T, 0, 0), 0);
        assert_eq!(pv_adopt(ctx, c"合成".as_ptr()), 0);
        assert_eq!(pv_life_sync(ctx, T, 0, 8), 0);
        pv_close(ctx);
    }
    {
        let mut db = file.connect();
        let tx = db.transaction().unwrap();
        for query in ["UPDATE pet SET seed=?1", "UPDATE pet_life SET rng_state=?1"] {
            assert_eq!(tx.execute(query, [seed]).unwrap(), 1);
        }
        tx.commit().unwrap();
    }
    let h = Replay(pack.open(&path, SINGLE).unwrap());
    assert_eq!(unsafe { pv_life_sync(h.0, T, 0, 0) }, 0);
    if size == 104 {
        h.command(8);
    }
    h.bounds();
    (file, h)
}

fn fixture(data: &[u8], size: u32) -> Replay {
    let h = Replay::with_pack(&TestPack::new(data));
    if size == 104 {
        h.command(8);
    }
    h.command(13);
    assert_eq!(call(&h, 0, ENABLE, &[]), Err(REJECTED));
    send(&h, 0, FIXTURE, &[]);
    ready(&h, true);
    h
}

fn ready(h: &Replay, enabled: bool) {
    assert_eq!(
        unsafe { pv_roam_scene(h.0, epoch(h.0), if enabled { 1 } else { 2 }, ptr::null(), 0) },
        0
    );
}

#[track_caller]
fn call(h: &Replay, token: u64, op: u32, rows: &[PvWindow]) -> Result<PvLedgeState, i32> {
    let mut out = PvLedgeState {
        token: 9,
        phase: 9,
        directions: 9,
        reserved: 9,
        contact_ms: 9,
    };
    let ptr = if rows.is_empty() {
        ptr::null()
    } else {
        rows.as_ptr()
    };
    let code = unsafe { pv_ledge(h.0, epoch(h.0), token, op, ptr, rows.len() as u32, &mut out) };
    if code != 0 {
        assert_eq!(out, PvLedgeState::default());
        return Err(code);
    }
    assert_eq!(out.reserved, 0);
    assert_eq!(out.token == 0, out.phase == PHASE_IDLE);
    if out.phase != PHASE_AIR {
        assert_eq!(out.contact_ms, 0);
    }
    Ok(out)
}

#[track_caller]
fn send(h: &Replay, token: u64, op: u32, rows: &[PvWindow]) -> PvLedgeState {
    call(h, token, op, rows).unwrap_or_else(|code| panic!("op={op} code={code}"))
}

fn state(h: &Replay) -> PvLedgeState {
    send(h, 0, STATE, &[])
}

fn sample(h: &Replay, dt: u32, rows: &[PvWindow]) -> PvFrameEx {
    h.step(dt);
    send(h, 0, SAMPLE, rows);
    h.step(0)
}

fn place(h: &Replay, x: f64, top: f64, rows: &[PvWindow]) {
    let foot = h.step(0).base.size * 250. / 256.;
    h.drag(x, top - foot + 2.);
    h.windows(rows);
    h.release(x, top - foot + 2., 0., 0.);
    assert_eq!(h.step(0).event, 1116);
    h.step(350);
    assert_ne!(h.support(), 0);
    assert_eq!(h.life().quiet_left_ms, 300_000);
    sample(h, 0, rows);
}

fn reach(h: &Replay, dt: u32) -> PvFrameEx {
    let mut remaining = dt;
    while remaining > 0 {
        let next = h.step(0).base.next_ms;
        let step = if next == 0 {
            remaining
        } else {
            remaining.min(next)
        };
        h.step(step);
        remaining -= step;
    }
    h.step(0)
}

#[test]
fn c_layout_and_epoch_guard_are_preserved() {
    use std::mem::{offset_of, size_of};
    assert_eq!(pv_ledge_api_version(), 1);
    assert_eq!(size_of::<PvLedgeState>(), 24);
    assert_eq!(offset_of!(PvLedgeState, contact_ms), 16);
    assert_eq!(offset_of!(PvLedgeState, reserved), 20);
    let h = fixture(BUNDLED, 96);
    assert_eq!(call(&h, 0, 0, &[]), Err(INVALID));
    assert_eq!(call(&h, 0, 13, &[]), Err(INVALID));
    assert_eq!(call(&h, 1, STATE, &[]), Err(INVALID));
    assert_eq!(call(&h, 0, STATE, &[A]), Err(INVALID));
    assert_eq!(call(&h, 0, AIR, &[]), Err(INVALID));
    let mut out = PvLedgeState {
        token: 9,
        ..Default::default()
    };
    unsafe {
        assert_eq!(
            pv_ledge(h.0, epoch(h.0) + 1, 0, RESET, ptr::null(), 0, &mut out),
            STALE
        );
        assert_eq!(out, PvLedgeState::default());
        assert_eq!(
            pv_ledge(h.0, epoch(h.0), 0, STATE, ptr::null(), 0, ptr::null_mut()),
            INVALID
        );
        assert_eq!(
            pv_ledge(h.0, epoch(h.0), 0, SAMPLE, ptr::null(), 1, &mut out),
            INVALID
        );
    }
    let grid = TestPack::new(crate::tests::GRID_A);
    let mut pair = [9; 2];
    assert_eq!(
        unsafe { pv_ledge_pair(grid.0, 1711, pair.as_mut_ptr()) },
        REJECTED
    );
    assert_eq!(pair, [0, 0]);
}
