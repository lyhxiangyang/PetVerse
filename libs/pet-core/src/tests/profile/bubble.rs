//! A panel is ephemeral even for the same pet reopened at the same epoch.
use super::{FileDb, T, TestPack, epoch, identity, pack, pv_adopt, pv_life_sync};
use crate::{
    api::{REJECTED, SINGLE},
    pet::bubble::*,
    proactive::api::{PvProactiveState, pv_proactive_set, pv_proactive_state},
    tests::motion::Replay,
};
use std::{ffi::CString, fs};

fn call(h: &Replay, token: u64, round: u32, op: u32) -> PvBubbleState {
    let mut out = PvBubbleState::default();
    assert_eq!(
        unsafe { pv_bubble(h.0, epoch(h.0), token, round, op, &mut out) },
        0
    );
    out
}

#[test]
fn single_restart_with_speech_off_restores_the_pet_but_never_a_bubble() {
    for bytes in [pack::BUNDLED, pack::QINGYA] {
        for phase in [BLOWING, WAIT_WIND, LIFTING, POPPING, READY] {
            let file = FileDb::new();
            let path = CString::new(file.0.to_str().unwrap()).unwrap();
            let actor = TestPack::new(bytes);
            let h = Replay(actor.open(&path, SINGLE).unwrap());
            assert_eq!(unsafe { pv_life_sync(h.0, T, 0, 0) }, 0);
            assert_eq!(unsafe { pv_adopt(h.0, c"合成".as_ptr()) }, 0);
            h.bounds();
            h.command(13);
            let id = identity(h.0);
            assert_eq!(pv_proactive_set(h.0, id.epoch, 0), 0);
            let mut speech = PvProactiveState::default();
            assert_eq!(unsafe { pv_proactive_state(h.0, &mut speech) }, 0);
            assert_eq!((speech.options, speech.saved_options), (0, 0));
            let before = fs::read(&file.0).unwrap();
            let life = h.life();
            let t = call(&h, 0, 0, OPEN).token;
            call(&h, t, 0, BEGIN);
            h.step(900);
            if phase != BLOWING {
                call(&h, t, 1, RELEASE);
            }
            if phase == LIFTING {
                call(&h, t, 1, WIND);
            }
            let extra = match phase {
                POPPING => 2400,
                READY => 3600,
                _ => 0,
            };
            h.step(extra);
            assert_eq!(call(&h, 0, 0, STATE).phase, phase);
            assert!(before == fs::read(&file.0).unwrap());
            assert_eq!(identity(h.0), id);
            assert_eq!(h.life().reward_left_ms, life.reward_left_ms);
            let at = T + i64::from(extra) + 900;
            assert_eq!(unsafe { pv_life_sync(h.0, at, 0, 8) }, 0);
            assert_eq!(call(&h, 0, 0, STATE).phase, CLOSED);
            let saved = h.life();
            drop(h);
            let h = Replay(actor.open(&path, SINGLE).unwrap());
            assert_eq!(unsafe { pv_life_sync(h.0, at, 0, 0) }, 0);
            h.bounds();
            assert_eq!(identity(h.0), id);
            assert_eq!(
                (h.life().calm_habit, h.life().play_habit),
                (saved.calm_habit, saved.play_habit)
            );
            assert_eq!(call(&h, 0, 0, STATE).phase, CLOSED);
            let next = call(&h, 0, 0, OPEN);
            assert_ne!(next.token, t);
            assert_eq!((next.round, next.size_permille), (0, 0));
            let mut out = next;
            assert_eq!(
                unsafe { pv_bubble(h.0, id.epoch, t, 0, CLOSE, &mut out) },
                REJECTED
            );
            assert_eq!(out, PvBubbleState::default());
            assert_eq!(call(&h, 0, 0, STATE), next);
        }
    }
}
