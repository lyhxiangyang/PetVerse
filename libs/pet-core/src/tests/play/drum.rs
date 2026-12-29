use super::*;
use crate::{
    life::pv_life_sync,
    tests::{motion::NOW, open_local},
};

fn call(h: &Replay, token: u64, op: u32) -> PvEchoState {
    let mut out = PvEchoState::default();
    assert_eq!(unsafe { pv_echo(h.0, epoch(h.0), token, op, &mut out) }, 0);
    out
}

pub(super) fn read(h: &Replay) -> PvEchoState {
    call(h, 0, STATE)
}

pub(super) fn reject(h: &Replay, token: u64, op: u32, error: i32) {
    let state = read(h);
    let mut out = PvEchoState {
        token: 99,
        phase: 5,
        flags: 9,
        input_count: 3,
        replay_count: 2,
    };
    assert_eq!(
        unsafe { pv_echo(h.0, epoch(h.0), token, op, &mut out) },
        error
    );
    assert_eq!(out, PvEchoState::default());
    assert_eq!(read(h), state);
}

fn start(h: &Replay) -> u64 {
    let state = read(h);
    assert_eq!(state.flags & (AVAILABLE | CAN_OPEN), AVAILABLE | CAN_OPEN);
    assert_eq!(
        (
            state.phase,
            state.token,
            state.input_count,
            state.replay_count
        ),
        (0, 0, 0, 0)
    );
    let opened = call(h, 0, OPEN);
    assert_ne!(opened.token, 0);
    assert_eq!(opened.phase, LISTENING);
    assert_eq!(opened.flags & (CAN_OPEN | CAN_TAP), CAN_TAP);
    assert_eq!(h.step(0).base.next_ms, 12_000);
    opened.token
}

pub(super) fn round(h: &Replay, pack: &Pack, a: u32, b: u32, reduced: bool) {
    let token = start(h);
    let initial = h.step(0);
    assert_eq!(initial.event, Front.code());
    assert_eq!(read(h).flags & REDUCED != 0, reduced);
    assert_eq!(initial.flags & (HOVER_ELIGIBLE | HOVER_PENDING), 0);
    let one = call(h, token, TAP);
    assert_eq!(one.input_count, 1);
    assert_eq!(h.step(0).base.next_ms, 1501);
    assert_eq!(h.step(179).base.tile, initial.base.tile);
    assert_eq!(call(h, token, TAP), one);
    assert_eq!(h.step(a - 179).base.next_ms, 1501 - a);
    assert_eq!(call(h, token, TAP).input_count, 2);
    assert_eq!(h.step(b).base.tile, initial.base.tile);
    let wait = call(h, token, TAP);
    assert_eq!(
        (wait.phase, wait.input_count, wait.replay_count),
        (PAUSING, 3, 0)
    );
    assert_eq!(wait.flags & CAN_TAP, 0);
    reject(h, token, TAP, -7);
    assert_eq!(h.step(0).base.next_ms, 300);
    assert_eq!(h.step(299).base.next_ms, 1);
    for (i, (event, gap)) in [(EchoFirst, a), (EchoSecond, b), (EchoThird, 180)]
        .into_iter()
        .enumerate()
    {
        let first = h.step(1);
        let state = read(h);
        assert_eq!(
            (state.phase, state.input_count, state.replay_count),
            (REPLAYING, 3, i as u32 + 1)
        );
        reject(h, token, TAP, -7);
        let clip = &pack.clips[pack.key(event)];
        assert_eq!(first.base.next_ms, if reduced { gap } else { 85 });
        assert_eq!(first.event, if reduced { Front } else { event }.code());
        assert_eq!(
            first.base.tile,
            if reduced {
                initial.base.tile
            } else {
                clip.frames[0]
            }
        );
        if !reduced {
            assert_eq!(first.zone_set, 0);
        }
        let last_hit = h.step(84);
        assert_eq!(
            (last_hit.base.tile, last_hit.event),
            (first.base.tile, first.event)
        );
        assert_eq!(last_hit.base.next_ms, if reduced { gap - 84 } else { 1 });
        assert_eq!(read(h), state);
        let rebound = h.step(1);
        assert_eq!(rebound.event, first.event);
        assert_eq!(read(h), state);
        assert_eq!(
            rebound.base.tile,
            if reduced {
                initial.base.tile
            } else {
                clip.frames[1]
            }
        );
        assert_eq!(rebound.base.next_ms, gap - 85);
        // Hold the actual rebound through both the 20 ms minimum gap
        // and a full 1.5 s wait. Never flash the quiet base between beats.
        for (delta, left) in [(74, gap - 159), (1, gap - 160), (gap - 161, 1)] {
            let f = h.step(delta);
            assert_eq!(f.base.next_ms, left);
            if !reduced {
                assert_eq!(f.zone_set, 0);
            }
            assert_eq!(
                (f.event, f.physical, f.base.tile),
                (rebound.event, rebound.physical, rebound.base.tile)
            );
            assert_eq!(read(h), state);
        }
        assert_eq!(h.step(0).base.next_ms, 1);
    }
    let ready = h.step(1);
    let state = read(h);
    assert_eq!(
        (state.phase, state.input_count, state.replay_count),
        (READY, 3, 3)
    );
    assert_ne!(state.flags & CAN_TAP, 0);
    assert_eq!(
        (ready.event, ready.base.tile),
        (Front.code(), initial.base.tile)
    );
    assert_eq!(ready.base.next_ms, 12_000);
    assert_eq!(h.step(11_999).base.next_ms, 1);
    let again = call(h, token, TAP);
    assert_eq!(
        (again.phase, again.input_count, again.replay_count),
        (LISTENING, 1, 0)
    );
    assert_eq!(call(h, token, CLOSE).token, 0);
}

#[test]
fn exact_replay_clock_and_static_rebound_for_both_actors_and_sizes() {
    each(|h, pack, size| {
        place(h, size);
        let before = h.life();
        round(h, pack, 300, 700, false);
        assert_eq!(h.support(), LEDGE.id);
        assert_eq!(h.life().quiet_left_ms, before.quiet_left_ms - 2480 - 11999);
        round(h, pack, 180, 1500, false);
        h.command(9);
        round(h, pack, 180, 1500, true);
        let after = h.life();
        assert_eq!(
            (before.calm_habit, before.play_habit, before.reward_left_ms),
            (after.calm_habit, after.play_habit, after.reward_left_ms)
        );
    });
}

#[test]
fn invalid_calls_clear_only_the_output_and_stale_callbacks_cannot_close_a_new_round() {
    assert_eq!(pv_echo_api_version(), 1);
    assert_eq!(std::mem::size_of::<PvEchoState>(), 24);
    let empty = Replay(open_local());
    assert_eq!(read(&empty).flags, AVAILABLE);
    reject(&empty, 0, OPEN, -7);
    let h = setup(BUNDLED, 96);
    let first = start(&h);
    for (token, op, error) in [
        (0, TAP, -1),
        (0, CLOSE, -1),
        (0, 99, -1),
        (first, STATE, -1),
        (first, OPEN, -1),
        (0, OPEN, -7),
        (first + 1, TAP, -7),
        (first + 1, CLOSE, -7),
    ] {
        reject(&h, token, op, error);
    }
    let mut out = read(&h);
    let stale = epoch(h.0) + 1;
    assert_eq!(unsafe { pv_echo(h.0, stale, first, CLOSE, &mut out) }, -14);
    assert_eq!(out, PvEchoState::default());
    assert_eq!(pv_play_reset(h.0, stale), -14);
    assert_eq!(
        unsafe { pv_echo(h.0, epoch(h.0), first, CLOSE, std::ptr::null_mut()) },
        -1
    );
    assert_eq!(read(&h).token, first);
    reset(&h);
    reject(&h, first, CLOSE, -7);
    let next = start(&h);
    assert_ne!(first, next);
    reject(&h, first, CLOSE, -7);
    reject(&h, first, TAP, -7);
    assert_eq!(read(&h).token, next);
    assert_eq!(call(&h, next, CLOSE).phase, 0);
}

#[test]
fn timeouts_use_only_valid_taps_and_stalls_land_on_the_current_beat_or_closed_state() {
    each(|h, _, _| {
        let t = start(h);
        assert_eq!(h.step(11_999).base.next_ms, 1);
        assert_eq!(call(h, t, TAP).input_count, 1);
        h.step(179);
        assert_eq!(call(h, t, TAP).input_count, 1);
        assert_eq!(h.step(1321).base.next_ms, 1);
        assert_eq!(read(h).input_count, 1);
        assert_eq!(h.step(1).base.next_ms, 10_499);
        assert_eq!(read(h).input_count, 0);
        h.step(10_499);
        assert_eq!(read(h).token, 0);
        let t = start(h);
        call(h, t, TAP);
        h.step(300);
        call(h, t, TAP);
        h.step(1501);
        assert_eq!(read(h).input_count, 0);
        for (ms, n) in [(0, 1), (300, 2), (700, 3)] {
            h.step(ms);
            assert_eq!(call(h, t, TAP).input_count, n);
        }
        let late = h.step(1200);
        assert_eq!((late.event, late.base.next_ms), (EchoSecond.code(), 100));
        assert_eq!(read(h).replay_count, 2);
        assert_eq!(h.step(279).base.next_ms, 1);
        assert_eq!(read(h).replay_count, 3);
        assert_eq!(h.step(12_000).base.next_ms, 1);
        h.step(1);
        assert_eq!(read(h).token, 0);
        assert_ne!(h.step(0).base.next_ms, 0);
        let t = start(h);
        for ms in [0, 300, 700] {
            h.step(ms);
            call(h, t, TAP);
        }
        let late = h.step(13_480);
        assert_eq!(read(h).phase, 0);
        assert_eq!(late.event, Front.code());
    });
}

#[test]
fn probe_then_close_or_reset_keeps_the_displayed_ticket_and_blocks_reopen() {
    for close in [true, false] {
        each(|h, _, size| {
            place(h, size);
            let t = start(h);
            for ms in [0, 180, 180] {
                h.step(ms);
                call(h, t, TAP);
            }
            let hit = h.step(300);
            assert_eq!(hit.zone_set, 0);
            let ticket = h.probe(&hit, 0.5, 0.5);
            assert_ne!(ticket, 0);
            if close {
                call(h, t, CLOSE);
            } else {
                reset(h);
            }
            let mut w = LEDGE;
            let still = translate(h, &mut w, 250, 60., 0.);
            assert_eq!(still.base.x, hit.base.x + 60.);
            assert_eq!(still.input_stamp, hit.input_stamp);
            assert_eq!(still.event, Front.code());
            assert_eq!(read(h).flags & CAN_OPEN, 0);
            reject(h, 0, OPEN, -7);
            assert!(h.commit(ticket) >= 0);
            assert_ne!(h.step(0).flags & PAT, 0);
            assert!(h.commit(ticket) < 0);
        });
    }
}

#[test]
fn greeting_can_open_but_invitation_chat_flight_and_blocked_modes_cannot() {
    let h = setup(BUNDLED, 96);
    h.command(14);
    assert_ne!(h.step(200).flags & HOVER_GREETING, 0);
    let t = start(&h);
    h.command(14);
    assert_eq!(h.step(5000).event, Front.code());
    assert_eq!(read(&h).token, t);
    h.command(11);
    assert_eq!(read(&h).phase, 0);
    reject(&h, 0, OPEN, -7);
    h.command(12);
    h.command(13);
    h.perform(0);
    assert_ne!(h.step(0).flags & INVITING, 0);
    reject(&h, 0, OPEN, -7);
    h.command(13);
    let t = start(&h);
    h.drag(400., 150.);
    reject(&h, t, TAP, -7);
    reject(&h, 0, OPEN, -7);
    h.release(400., 150., 0., 0.);
    reject(&h, 0, OPEN, -7);
    h.command(13);
    start(&h);
    h.command(5);
    reject(&h, 0, OPEN, -7);
    h.command(6);
    start(&h);
    assert_eq!(unsafe { pv_life_sync(h.0, NOW + 1000, 0, 4) }, 0);
    assert_eq!(h.step(20_000).base.next_ms, 0);
    assert_eq!(read(&h).phase, 0);
    reject(&h, 0, OPEN, -7);
    assert_eq!(unsafe { pv_life_sync(h.0, NOW + 22_000, 0, 0) }, 0);
    place(&h, 96);
    start(&h);
    let mut w = LEDGE;
    let f = translate(&h, &mut w, 200, 70., 0.);
    assert_eq!((f.event, f.base.x), (Front.code(), 470.));
    h.windows(&[]);
    assert_ne!(h.step(0).flags & AIRBORNE, 0);
    assert_eq!(read(&h).token, 0);
}

#[test]
fn switching_instances_discards_the_panel_and_old_callbacks_cannot_target_the_new_one() {
    let h = Replay::local();
    h.command(13);
    let pack = TestPack::new(BUNDLED);
    let old = epoch(h.0);
    let first = start(&h);
    call(&h, first, TAP);
    assert_eq!(
        unsafe { crate::api::pv_adopt_new(h.0, old, pack.0, c"合成二".as_ptr()) },
        0
    );
    assert_ne!(epoch(h.0), old);
    assert_eq!(read(&h).token, 0);
    h.command(13);
    let new = start(&h);
    let mut out = read(&h);
    assert_eq!(unsafe { pv_echo(h.0, old, first, CLOSE, &mut out) }, -14);
    assert_eq!(out, PvEchoState::default());
    assert_eq!(pv_play_reset(h.0, old), -14);
    reject(&h, first, TAP, -7);
    assert_eq!(read(&h).token, new);
}

#[test]
fn a_wall_clock_sync_never_double_counts_awake_time_or_writes_an_echo_reward() {
    let h = Replay::local();
    h.command(13);
    let t = start(&h);
    let life = h.life();
    call(&h, t, TAP);
    h.step(100);
    for ms in [100, 100, 600, 1200] {
        assert_eq!(unsafe { pv_life_sync(h.0, NOW + ms, 0, 0) }, 0);
        assert_eq!(h.step(0).base.next_ms, 1401);
        assert_eq!(read(&h).input_count, 1);
    }
    assert_eq!(call(&h, t, TAP).input_count, 1);
    h.step(80);
    assert_eq!(call(&h, t, TAP).input_count, 2);
    call(&h, t, CLOSE);
    let after = h.life();
    assert_eq!(
        (
            after.mood,
            after.reward_left_ms,
            after.play_habit,
            after.calm_habit
        ),
        (
            life.mood,
            life.reward_left_ms,
            life.play_habit,
            life.calm_habit
        )
    );
}

#[test]
fn an_invalid_stance_or_display_change_prevents_echo_and_cancels_any_replay() {
    let h = setup(QINGYA, 104);
    unsafe { crate::pv_bounds(h.0, 0., 0., 103., 720.) }
    reject(&h, 0, OPEN, -7);
    h.bounds();
    let t = start(&h);
    for ms in [0, 180, 180] {
        h.step(ms);
        call(&h, t, TAP);
    }
    assert_eq!(h.step(300).event, EchoFirst.code());
    unsafe { crate::pv_bounds(h.0, -1000., 0., 0., 720.) }
    assert_eq!(read(&h).token, 0);
    reject(&h, t, CLOSE, -7);
    assert_ne!(h.step(180).event, EchoSecond.code());
}
