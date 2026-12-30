//! Profile, epoch and gesture lifetimes are independent. Use the same
//! file-backed public sessions that the client opens after a restart.
use super::{FileDb, T, TestPack, epoch, identity, pack, pv_adopt, pv_life_sync};
use crate::{
    api::{self, REJECTED, STALE},
    pet::chain::*,
    proactive::api::{PvProactiveState, pv_proactive_set, pv_proactive_state},
    tests::motion::Replay,
};
use std::{ffi::CString, fs, ptr};

fn op(h: &Replay, token: u64, kind: u32) -> PvChainState {
    let f;
    let frame = if kind == PRESENT {
        f = h.step(0);
        &f
    } else {
        ptr::null()
    };
    let mut out = PvChainState::default();
    assert_eq!(
        unsafe { pv_chain(h.0, epoch(h.0), token, kind, frame, &mut out) },
        0
    );
    out
}

fn speech(h: &Replay) -> PvProactiveState {
    let mut out = PvProactiveState::default();
    assert_eq!(unsafe { pv_proactive_state(h.0, &mut out) }, 0);
    out
}

fn star_hint(h: &Replay) -> PvChainState {
    let t = h.probe(&h.step(0), 1. - 65. / 256., 156. / 256.);
    assert_eq!(h.commit(t), 0);
    h.step(1000);
    op(h, 0, STATE)
}

#[test]
fn reopen_keeps_profile_and_cooldown_but_never_a_hint_opt_in_or_press() {
    for (bytes, x, y, ms) in [
        (pack::BUNDLED, 65., 156., 1000),
        (pack::QINGYA, 75., 184., 2440),
    ] {
        for held in [false, true] {
            let db = FileDb::new();
            let path = CString::new(db.0.to_str().unwrap()).unwrap();
            let pack = TestPack::new(bytes);
            let h = Replay(pack.open(&path, api::SINGLE).unwrap());
            let neutral = PvChainState::default();
            let mut out = neutral;
            assert_eq!(op(&h, 0, STATE), neutral);
            unsafe {
                assert_eq!(pv_chain(h.0, 0, 0, ENABLE, ptr::null(), &mut out), REJECTED);
                assert_eq!(pv_life_sync(h.0, T, 0, 0), 0);
                assert_eq!(pv_adopt(h.0, c"合成".as_ptr()), 0);
            }
            h.bounds();
            h.command(13);
            let id = identity(h.0);
            assert_eq!(pv_proactive_set(h.0, id.epoch, 3), 0);
            assert_ne!(speech(&h).next_ms, 0);
            let before = fs::read(&db.0).unwrap();
            assert_eq!(op(&h, 0, ENABLE), neutral);
            assert!(fs::read(&db.0).unwrap() == before);
            assert_eq!(h.commit(h.probe(&h.step(0), 1. - x / 256., y / 256.)), 0);
            assert_eq!(speech(&h).next_ms, 0);
            h.step(ms);
            let after = fs::read(&db.0).unwrap();
            let ready = op(&h, 0, STATE);
            assert_eq!(ready.phase, PHASE_READY);
            let shown = op(&h, ready.token, PRESENT);
            let t = if held {
                let ticket = h.probe(&h.step(0), shown.u, shown.v);
                assert_ne!(ticket, 0);
                ticket
            } else {
                shown.token
            };
            assert_eq!(speech(&h).next_ms, 0);
            assert!(fs::read(&db.0).unwrap() == after);
            let life = h.life();
            assert_eq!((life.calm_habit, life.reward_left_ms), (1, 5000 - ms));
            let clock = T + i64::from(ms);
            assert_eq!(unsafe { pv_life_sync(h.0, clock, 0, 8) }, 0);
            assert_eq!(op(&h, 0, STATE), neutral);
            drop(h);
            let h = Replay(pack.open(&path, api::SINGLE).unwrap());
            assert_eq!(unsafe { pv_life_sync(h.0, clock, 0, 0) }, 0);
            h.bounds();
            assert_eq!(identity(h.0), id);
            assert_eq!(h.life(), life);
            assert_eq!(op(&h, 0, STATE), neutral);
            assert_eq!(h.commit(t), REJECTED);
            out = shown;
            assert_eq!(
                unsafe { pv_chain(h.0, id.epoch, shown.token, DISMISS, ptr::null(), &mut out) },
                REJECTED
            );
            assert_eq!(out, neutral);
            h.command(13);
            assert_eq!(h.commit(h.probe(&h.step(0), 1. - x / 256., y / 256.)), 0);
            h.step(ms);
            assert_eq!(op(&h, 0, STATE), neutral);
            assert_ne!(speech(&h).next_ms, 0);
        }
    }
}

#[test]
fn changed_epoch_starts_disabled_and_rejects_old_even_when_returning_to_same_id() {
    let h = Replay::local();
    let pack = TestPack::new(pack::BUNDLED);
    h.command(13);
    let id = identity(h.0);
    op(&h, 0, ENABLE);
    let first = star_hint(&h);
    let shown = op(&h, first.token, PRESENT);
    let held = h.probe(&h.step(0), shown.u, shown.v);
    assert_ne!(held, 0);
    unsafe {
        assert_eq!(
            api::pv_adopt_new(h.0, id.epoch, pack.0, c"合成".as_ptr()),
            0
        );
        assert_eq!(
            api::pv_select_instance(h.0, epoch(h.0), pack.0, id.instance_id.as_ptr().cast()),
            0
        );
    }
    assert!(epoch(h.0) > id.epoch);
    h.command(13);
    assert_eq!(star_hint(&h), PvChainState::default());
    op(&h, 0, ENABLE);
    let current = star_hint(&h);
    assert_eq!(current.phase, PHASE_READY);
    assert_ne!(current.token, first.token);
    let mut out = first;
    assert_eq!(
        unsafe { pv_chain(h.0, id.epoch, 0, RESET, ptr::null(), &mut out) },
        STALE
    );
    assert_eq!(out, PvChainState::default());
    assert_eq!(h.commit(held), REJECTED);
    unsafe { api::pv_cancel_touch(h.0, held) }
    assert_eq!(op(&h, 0, STATE), current);
    assert_eq!(op(&h, current.token, DISMISS), PvChainState::default());
}
