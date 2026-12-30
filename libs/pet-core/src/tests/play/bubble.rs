//! Test the semantic API through real epochs and serialized C calls. These
//! clients have no access to the live panel, Pet clock or held input.
mod boundaries;
mod conflicts;
mod packs;
mod playback;

use super::{each, place, reset, setup};
use crate::{
    api::{self, INVALID, REJECTED, STALE},
    flags,
    pack::{BUNDLED, Pack, QINGYA},
    pet::bubble::*,
    tests::{TestPack, epoch, motion::Replay},
};

#[track_caller]
fn send(h: &Replay, token: u64, round: u32, op: u32) -> PvBubbleState {
    let mut out = PvBubbleState::default();
    assert_eq!(
        unsafe { pv_bubble(h.0, epoch(h.0), token, round, op, &mut out) },
        0,
        "round {round}, op {op}"
    );
    assert_eq!(out.token == 0, out.phase == CLOSED);
    assert_eq!(out.flags & CAN_WIND != 0, out.phase == WAIT_WIND);
    assert_eq!(out.flags & CAN_BLOW != 0, matches!(out.phase, IDLE | READY));
    assert_eq!(
        out.size_permille == 0,
        matches!(out.phase, CLOSED | IDLE | READY)
    );
    assert!(out.size_permille <= 1000);
    out
}

fn state(h: &Replay) -> PvBubbleState {
    send(h, 0, 0, STATE)
}

#[track_caller]
fn reject(h: &Replay, token: u64, round: u32, op: u32, expected: i32) {
    let before = state(h);
    let frame = h.step(0);
    let mut out = PvBubbleState {
        token: 3,
        round: 3,
        phase: 3,
        size_permille: 3,
        flags: 3,
    };
    assert_eq!(
        unsafe { pv_bubble(h.0, epoch(h.0), token, round, op, &mut out) },
        expected,
        "{before:?}, round {round}, op {op}"
    );
    assert_eq!(out, PvBubbleState::default());
    assert_eq!(state(h), before);
    assert_eq!(h.step(0), frame);
}

#[track_caller]
fn open(h: &Replay) -> u64 {
    let closed = state(h);
    assert_eq!(closed.flags & (AVAILABLE | CAN_OPEN), AVAILABLE | CAN_OPEN);
    let b = send(h, 0, 0, OPEN);
    assert_ne!(b.token, 0);
    assert_eq!(
        (b.round, b.phase, b.flags),
        (0, IDLE, AVAILABLE | CAN_BLOW | (closed.flags & REDUCED))
    );
    assert_eq!(h.step(0).base.next_ms, 12_000);
    b.token
}

#[test]
fn c_layout_versions_and_errors_do_not_mutate_a_live_panel() {
    use std::mem::{offset_of, size_of};
    assert_eq!(pv_bubble_api_version(), 1);
    assert_eq!(size_of::<PvBubbleState>(), 24);
    assert_eq!(
        [
            offset_of!(PvBubbleState, token),
            offset_of!(PvBubbleState, round),
            offset_of!(PvBubbleState, phase),
            offset_of!(PvBubbleState, size_permille),
            offset_of!(PvBubbleState, flags)
        ],
        [0, 8, 12, 16, 20]
    );
    let empty = Replay(crate::tests::open_local());
    assert_eq!(state(&empty).flags, AVAILABLE);
    assert_eq!(
        unsafe { pv_bubble(empty.0, 0, 0, 0, OPEN, &mut PvBubbleState::default()) },
        REJECTED
    );
    let h = setup(BUNDLED, 96);
    let t = open(&h);
    for op in [0, STATE + 1, u32::MAX] {
        reject(&h, 0, 0, op, INVALID);
    }
    for op in [OPEN, STATE] {
        reject(&h, t, 0, op, INVALID);
        reject(&h, 0, 1, op, INVALID);
    }
    for op in BEGIN..=CLOSE {
        reject(&h, 0, 0, op, INVALID);
        reject(&h, t + 1, 0, op, REJECTED);
    }
    reject(&h, t, 1, CLOSE, INVALID);
    reject(&h, 0, 0, OPEN, REJECTED);
    let mut out = state(&h);
    unsafe {
        assert_eq!(
            pv_bubble(h.0, epoch(h.0), t, 0, CLOSE, std::ptr::null_mut()),
            INVALID
        );
        assert_eq!(pv_bubble(h.0, epoch(h.0) + 1, t, 0, CLOSE, &mut out), STALE);
    }
    assert_eq!(out, PvBubbleState::default());
    assert_eq!(state(&h).token, t);
}

#[test]
fn only_panel_close_can_span_rounds_and_only_in_its_own_session() {
    let h = setup(BUNDLED, 96);
    let other = setup(BUNDLED, 96);
    let t = open(&h);
    let foreign = open(&other);
    assert_ne!(t, foreign);
    reject(&h, foreign, 0, BEGIN, REJECTED);
    for round in 1..=4 {
        let b = send(&h, t, round - 1, BEGIN);
        assert_eq!((b.round, b.phase), (round, BLOWING));
        for op in [BEGIN, FIXED, RELEASE, RESET] {
            reject(&h, t, round - 1, op, REJECTED);
        }
        send(&h, t, round, RELEASE);
        for op in [WIND, RESET, RELEASE] {
            reject(&h, t, round - 1, op, REJECTED);
        }
        reject(&h, t, round, CLOSE, INVALID);
        if round < 4 {
            send(&h, t, round, RESET);
        }
    }
    assert_eq!(send(&h, t, 0, CLOSE).phase, CLOSED);
    let next = open(&h);
    assert_ne!(t, next);
    send(&h, next, 0, FIXED);
    reject(&h, t, 1, WIND, REJECTED);
    reject(&h, t, 0, CLOSE, REJECTED);
    reject(&h, foreign, 0, CLOSE, REJECTED);
    assert_eq!(send(&h, next, 1, WIND).phase, LIFTING);
    assert_eq!(state(&other).token, foreign);
}

#[test]
fn every_command_is_checked_against_phase_even_with_matching_round() {
    for phase in IDLE..=READY {
        for op in OPEN..=CLOSE {
            let h = setup(BUNDLED, 96);
            let t = open(&h);
            let round = u32::from(phase != IDLE);
            match phase {
                BLOWING => {
                    send(&h, t, 0, BEGIN);
                }
                WAIT_WIND..=READY => {
                    send(&h, t, 0, FIXED);
                    if phase == LIFTING {
                        send(&h, t, 1, WIND);
                    } else if phase >= POPPING {
                        h.step(if phase == POPPING { 2400 } else { 3400 });
                    }
                }
                _ => (),
            }
            assert_eq!(state(&h).phase, phase);
            let expected = match (phase, op) {
                (_, CLOSE) => CLOSED,
                (IDLE | READY, BEGIN) => BLOWING,
                (IDLE | READY, FIXED) | (BLOWING, RELEASE) => WAIT_WIND,
                (WAIT_WIND, WIND) => LIFTING,
                (BLOWING | WAIT_WIND, RESET) => IDLE,
                (_, OPEN) => {
                    reject(&h, 0, 0, op, REJECTED);
                    continue;
                }
                _ => {
                    reject(&h, t, round, op, REJECTED);
                    continue;
                }
            };
            let b = send(&h, t, if op == CLOSE { 0 } else { round }, op);
            assert_eq!(b.phase, expected);
            if op != CLOSE {
                assert_eq!(b.round, round + u32::from(matches!(op, BEGIN | FIXED)));
            }
        }
    }
}
