//! Every on-disk fixture lives in a new random test directory. Exercise
//! real SQLite write locks through a second independent connection.
mod unlock;

use super::FileDb;
use crate::{
    Handle, PvFrameEx,
    action::Event,
    api::{pv_commit_touch, pv_perform, pv_probe_touch_v2},
    life::{PvLifeSnapshot, pv_life_snapshot, pv_life_sync},
    pv_adopt, pv_bounds, pv_close, pv_drag, pv_release_2d, pv_reply_ex,
    tests::{command, epoch, step, tap},
    with_session,
};

const T: i64 = 1_704_067_200_000;
const FOUR_HOURS: i64 = 14_400_000;
const ASLEEP: u32 = 1;
const FULLSCREEN: u32 = 2;
const HIDDEN: u32 = 4;
const EXIT: u32 = 8;
const LOCKED: u32 = 16;

fn snapshot(ctx: Handle) -> PvLifeSnapshot {
    let mut life = PvLifeSnapshot::default();
    assert_eq!(unsafe { pv_life_snapshot(ctx, &mut life) }, 0);
    life
}

fn issue(ctx: Handle, kind: u32) {
    assert_eq!(command(ctx, kind), 0);
}

// Two deterministic runs have distinct, non-reusable input stamps. Compare
// every other frame field, including the semantic event and the reserved word.
fn visual(mut frame: PvFrameEx) -> PvFrameEx {
    assert_ne!(frame.input_stamp, 0);
    assert_eq!(frame.reserved, 0);
    frame.input_stamp = 0;
    frame
}

fn paired(a: Handle, b: Handle, ms: u32) {
    let (fa, fb) = (step(a, ms), step(b, ms));
    assert_ne!(fa.input_stamp, fb.input_stamp);
    assert_eq!(visual(fa), visual(fb));
}

fn open(file: &FileDb, now: i64) -> Handle {
    let ctx = file.open();
    unsafe {
        assert_eq!(pv_life_sync(ctx, now, 480, 0), 0);
        if step(ctx, 0).base.adopted == 0 {
            assert_eq!(pv_adopt(ctx, c"合成档案".as_ptr()), 0);
        }
        pv_bounds(ctx, 0., 0., 1000., 720.);
    }
    ctx
}

fn placed(ctx: Handle) {
    unsafe {
        pv_drag(ctx, 400., 624.);
        pv_release_2d(ctx, 0., 0.);
    }
    assert_eq!(step(ctx, 350).event, Event::Front.code());
    assert_eq!(snapshot(ctx).quiet_left_ms, 300_000);
}

fn fixed_seed(file: &FileDb) {
    file.seed(20, T, 65);
    // This test exercises first-sync anchoring at the injected +480
    // offset. Simulate an original adoption without a calendar observation.
    file.connect()
        .execute("UPDATE pet_life SET offset_min=NULL,last_seen_ms=0", [])
        .unwrap();
}

#[test]
fn framework_replies_survive_restart_without_affecting_the_life_stream() {
    let files = [FileDb::new(), FileDb::new()];
    for file in &files {
        fixed_seed(file);
    }
    let mut first_reply = None;
    for start in [T, T + FOUR_HOURS] {
        let a = files[0].open();
        let b = files[1].open();
        unsafe {
            for ctx in [a, b] {
                assert_eq!(pv_life_sync(ctx, start, 0, 0), 0);
                pv_bounds(ctx, 0., 0., 1400., 800.);
                issue(ctx, 11);
            }
            for round in 0..8 {
                for cat in [0, 2, 1] {
                    let mut plain = [0u8; 512];
                    let mut retried = plain;
                    let mut bubble = 0;
                    let n = pv_reply_ex(
                        a,
                        epoch(a),
                        cat,
                        plain.as_mut_ptr().cast(),
                        512,
                        &mut bubble,
                    );
                    assert!(n > 0);
                    if round == 0 && cat == 0 {
                        assert_eq!(bubble, 1);
                        assert_eq!(*first_reply.get_or_insert(plain), plain);
                    }
                    let buf = retried.as_mut_ptr().cast();
                    let mut style = 99;
                    assert_eq!(pv_reply_ex(b, epoch(b), cat, buf, 1, &mut style), 0);
                    assert_eq!(style, 99);
                    assert_eq!(pv_reply_ex(b, epoch(b), cat, buf, 512, &mut style), n);
                    assert_eq!(style, bubble);
                    assert_eq!(
                        style,
                        [[1, 6, 5, 3], [2, 6, 4, 2], [5, 4, 5, 3]][cat as usize][round % 4]
                    );
                    assert_eq!(plain, retried);
                    for dt in [0, 137, 563] {
                        paired(a, b, dt);
                    }
                    assert_eq!(snapshot(a), snapshot(b));
                }
            }
            for ctx in [a, b] {
                issue(ctx, 12);
            }
            for dt in [3000, 27591, 121111] {
                paired(a, b, dt);
                assert_eq!(snapshot(a), snapshot(b));
            }
            for ctx in [a, b] {
                assert_eq!(pv_life_sync(ctx, start + 180_000, 0, EXIT), 0);
                pv_close(ctx);
            }
        }
        let pack = crate::pack::bundled().unwrap();
        let saved = files.each_ref().map(|file| {
            let (_, loaded) = crate::store::Store::open(
                file.0.to_str().unwrap(),
                pack.stamp(),
                crate::store::Mode::Local,
            )
            .unwrap();
            let snapshot = loaded.unwrap();
            (snapshot.profile, snapshot.life)
        });
        assert_eq!(saved[0], saved[1]);
        assert_eq!((saved[0].0.mood, saved[0].0.habit), (65, 0));
    }
}

#[test]
fn wake_write_lock_never_reapplies_time_to_new_rewards_or_placements() {
    for reward_first in [false, true] {
        let file = FileDb::new();
        let ctx = open(&file, T);
        let db = file.connect();
        let now = T + FOUR_HOURS;
        unsafe {
            issue(ctx, 13);
            assert_eq!(pv_life_sync(ctx, T, 480, ASLEEP), 0);
            db.execute_batch("BEGIN IMMEDIATE").unwrap();
            assert_eq!(pv_life_sync(ctx, now, 480, 0), -9);
            assert_eq!(snapshot(ctx).flags, 8);
            assert_eq!(snapshot(ctx).energy, 100);
            placed(ctx);
            assert_eq!(tap(ctx, 0.50, 0.22), 1);
            let blocked = snapshot(ctx);
            assert_eq!(
                (blocked.mood, blocked.calm_habit, blocked.reward_left_ms),
                (65, 0, 0)
            );
            assert_eq!(blocked.flags, 8);
            db.execute_batch("ROLLBACK").unwrap();
            if !reward_first {
                assert_eq!(pv_life_sync(ctx, now, 480, 0), 0);
                assert_eq!(snapshot(ctx).quiet_left_ms, 300_000);
            }
            assert_eq!(tap(ctx, 0.50, 0.22), 1);
            let fresh = snapshot(ctx);
            assert_eq!((fresh.flags, fresh.mood, fresh.calm_habit), (0, 70, 1));
            assert_eq!((fresh.reward_left_ms, fresh.quiet_left_ms), (5000, 300_000));
            assert_eq!(pv_life_sync(ctx, now, 480, 0), 0);
            assert_eq!(snapshot(ctx), fresh);
            assert_eq!(step(ctx, 750).base.x, 400.);
            assert_eq!(snapshot(ctx).flags, 0);
            assert_eq!(tap(ctx, 0.50, 0.22), 1);
            assert_eq!(snapshot(ctx).calm_habit, 1);
            assert_eq!(pv_life_sync(ctx, now + 750, 480, EXIT), 0);
            pv_close(ctx);
            let reopened = open(&file, now + 750);
            let after = snapshot(reopened);
            assert_eq!((after.reward_left_ms, after.quiet_left_ms), (4250, 299_250));
            assert_eq!((after.mood, after.calm_habit, after.flags), (70, 1, 0));
            pv_close(reopened);
        }
    }
}

#[test]
fn delayed_wake_commit_preserves_new_energy_cost_and_does_not_poll_the_lock() {
    let file = FileDb::new();
    fixed_seed(&file);
    let ctx = open(&file, T);
    let db = file.connect();
    unsafe {
        assert_eq!(pv_life_sync(ctx, T, 0, ASLEEP), 0);
        db.execute_batch("BEGIN IMMEDIATE").unwrap();
        assert_eq!(pv_life_sync(ctx, T + FOUR_HOURS, 0, 0), -9);
        let mut spent = snapshot(ctx);
        for _ in 0..500 {
            step(ctx, 100);
            spent = snapshot(ctx);
            if spent.energy < 100 {
                break;
            }
        }
        assert!(spent.energy < 100);
        assert_eq!(spent.flags, 8);
        db.execute_batch("ROLLBACK").unwrap();
        // Draws after releasing the lock must not flush a dirty snapshot
        // immediately or schedule another reunion.
        for _ in 0..250 {
            step(ctx, 1);
            assert_eq!(snapshot(ctx).flags, 8);
        }
        for _ in 0..2 {
            assert_eq!(pv_life_sync(ctx, T + FOUR_HOURS, 0, 0), 0);
            let after = snapshot(ctx);
            assert_eq!((after.energy, after.flags), (spent.energy, 0));
        }
        pv_close(ctx);
    }
}

#[test]
fn cooldown_survives_orderly_exit_rollback_and_simultaneous_inputs() {
    for gap in [-10_000, 0, 1_000, 4_999, 5_000] {
        let file = FileDb::new();
        let ctx = open(&file, T);
        unsafe {
            issue(ctx, 13);
            for _ in 0..20 {
                assert_eq!(tap(ctx, 0.50, 0.22), 1);
            }
            assert_eq!(snapshot(ctx).mood, 70);
            assert_eq!(pv_life_sync(ctx, T, 480, EXIT), 0);
            pv_close(ctx);
            let after = open(&file, T + gap);
            let remaining = 5_000 - gap.max(0) as u32;
            assert_eq!(snapshot(after).reward_left_ms, remaining);
            if remaining > 0 {
                step(after, remaining - 1);
                // Restore the front zone set even when the seeded routine
                // started a different clip at 3000 ms. Recovery cannot pay.
                issue(after, 13);
                assert_eq!(snapshot(after).reward_left_ms, 1);
                assert_eq!(tap(after, 0.50, 0.44), 2);
                assert_eq!(snapshot(after).mood, 70);
                step(after, 1);
            }
            assert_eq!(tap(after, 0.50, 0.22), 1);
            assert_eq!(snapshot(after).mood, 75);
            assert_eq!(snapshot(after).calm_habit, 2);
            pv_close(after);
        }
    }
}

#[test]
fn sleep_hidden_and_cold_start_consume_each_absence_at_most_once() {
    for mask in [HIDDEN, FULLSCREEN, HIDDEN | FULLSCREEN] {
        let file = FileDb::new();
        let ctx = open(&file, T);
        unsafe {
            issue(ctx, 13);
            assert_eq!(pv_life_sync(ctx, T, 480, mask), 0);
            let frozen = step(ctx, 0);
            assert_eq!((frozen.base.next_ms, frozen.flags), (0, 0));
            assert_eq!(step(ctx, u32::MAX), frozen);
            assert_eq!(pv_life_sync(ctx, T + FOUR_HOURS, 0, 0), 0);
            assert_eq!((snapshot(ctx).energy, snapshot(ctx).flags), (75, 0));
            assert_eq!(pv_life_sync(ctx, T + FOUR_HOURS, 0, ASLEEP | mask), 0);
            assert_eq!(pv_life_sync(ctx, T + FOUR_HOURS + 1_800_000, 0, mask), 0);
            assert_eq!(pv_life_sync(ctx, T + 2 * FOUR_HOURS, 0, 0), 0);
            assert_eq!((snapshot(ctx).energy, snapshot(ctx).flags), (85, 0));
            assert_eq!(pv_life_sync(ctx, T + 2 * FOUR_HOURS, 0, ASLEEP), 0);
            assert_eq!(pv_life_sync(ctx, T + 3 * FOUR_HOURS, 0, EXIT), 0);
            pv_close(ctx);
            let wake = open(&file, T + 3 * FOUR_HOURS);
            assert_eq!((snapshot(wake).energy, snapshot(wake).flags), (100, 1));
            let before = step(wake, 749);
            assert_eq!(before.base.next_ms, 1);
            assert_eq!(step(wake, 1).base.x, before.base.x);
            assert_eq!(snapshot(wake).flags, 2);
            assert_eq!(step(wake, 2_000).base.x, before.base.x);
            assert_eq!(snapshot(wake).flags, 0);
            pv_close(wake);
            let again = open(&file, T + 4 * FOUR_HOURS);
            assert_eq!(snapshot(again).flags, 0);
            pv_close(again);
        }
    }
}

fn contact(ctx: Handle, hit: bool) {
    unsafe {
        if hit {
            assert_eq!(pv_perform(ctx, epoch(ctx), 0), 0);
        }
        let f = step(ctx, 417);
        if hit {
            assert_ne!(f.flags & crate::flags::CAN_ACCEPT, 0);
        }
        let ticket = pv_probe_touch_v2(ctx, &f, 0.50, if hit { 0.44 } else { 0.22 });
        assert_ne!(ticket, 0);
        assert_eq!(pv_commit_touch(ctx, ticket), i32::from(!hit));
        assert_eq!(pv_commit_touch(ctx, ticket), -7);
        step(ctx, 4_583);
    }
}

// Read the learned shares from the real transaction. Match the short-term
// energy, mind, clock and stream exactly, then observe the displayed clip.
fn first_play_count(ctx: Handle) -> usize {
    let (profile, saved) = with_session(ctx, None, |s| s.store.load_with_life().unwrap()).unwrap();
    assert_eq!((profile.seed, profile.mood, profile.habit), (20, 100, 20));
    let pack = crate::pack::bundled().unwrap();
    (1..=4096)
        .filter(|&stream| {
            let life = crate::store::LifeRecord {
                play_habit: saved.play_habit,
                ..crate::store::LifeRecord::new(stream, saved.adopted_at)
            };
            let mut p = crate::pet::Pet::restore(
                profile.clone(),
                life,
                Some(crate::tests::motion::AREA),
                false,
                pack.clone(),
            );
            p.advance(3000);
            let key = p.display().clip as usize;
            matches!(
                pack.activities
                    .iter()
                    .find(|it| it.clip == key)
                    .unwrap()
                    .event,
                Event::IdlePlay | Event::IdleHop | Event::IdleRoll | Event::IdleWave
            )
        })
        .count()
}

#[test]
fn identical_temperament_learns_and_relearns_from_real_confirmed_contacts() {
    let files = [FileDb::new(), FileDb::new()];
    let mut learned = Vec::new();
    let mut counts = Vec::new();
    for (file, hit) in files.iter().zip([false, true]) {
        fixed_seed(file);
        let ctx = open(file, T);
        for n in 1..=20 {
            contact(ctx, hit);
            let now = snapshot(ctx);
            assert_eq!(now.calm_habit + now.play_habit, n);
            assert_eq!(now.play_habit, if hit { n } else { 0 });
        }
        unsafe { pv_close(ctx) };
        let reopened = open(file, T);
        let before = snapshot(reopened);
        learned.push(before);
        let plays = first_play_count(reopened);
        step(reopened, before.reward_left_ms);
        for _ in 0..20 {
            contact(reopened, !hit);
        }
        let after = snapshot(reopened);
        counts.push((plays, first_play_count(reopened)));
        assert_eq!(
            (before.calm_habit, before.play_habit),
            (after.play_habit, after.calm_habit)
        );
        unsafe { pv_close(reopened) };
    }
    assert_eq!(learned[0].activity, learned[1].activity);
    assert_eq!(learned[0].curiosity, learned[1].curiosity);
    assert_eq!(learned[0].play_habit, 0);
    assert_eq!(learned[1].play_habit, 20);
    println!("trained and reversed, displayed play starts in 4096 paired streams: {counts:?}");
    assert!(counts[0].0 < counts[1].0);
    assert_eq!(counts[0], (counts[1].1, counts[1].0));
}

#[test]
fn first_valid_desktop_anchors_reunion_and_direct_input_cancels_it() {
    enum Input {
        Touch,
        Command(u32),
        Perform,
    }
    for input in [
        Input::Touch,
        Input::Command(5),
        Input::Command(8),
        Input::Command(9),
        Input::Command(11),
        Input::Command(13),
        Input::Perform,
    ] {
        for delay in [749, 750] {
            let file = FileDb::new();
            let ctx = open(&file, T);
            unsafe {
                assert_eq!(pv_life_sync(ctx, T, 480, EXIT), 0);
                pv_close(ctx);
                let ctx = file.open();
                assert_eq!(pv_life_sync(ctx, T + FOUR_HOURS, 480, 0), 0);
                step(ctx, 2000);
                assert_eq!(snapshot(ctx).flags, 1);
                pv_bounds(ctx, 0., 0., 1400., 800.);
                step(ctx, delay);
                assert_eq!(snapshot(ctx).flags, if delay == 749 { 1 } else { 2 });
                match input {
                    Input::Touch => assert_eq!(tap(ctx, 0.50, 0.22), 1),
                    Input::Perform => assert_eq!(pv_perform(ctx, epoch(ctx), 0), 0),
                    Input::Command(cmd) => issue(ctx, cmd),
                }
                assert_eq!(snapshot(ctx).flags, 0);
                step(ctx, 3000);
                assert_eq!(snapshot(ctx).flags, 0);
                pv_close(ctx);
            }
        }
    }
}

#[test]
fn sleep_during_pause_chat_or_reduced_motion_never_defers_a_reunion() {
    for event in [5, 9, 11] {
        let file = FileDb::new();
        let ctx = open(&file, T);
        unsafe {
            issue(ctx, 13);
            issue(ctx, event);
            let before = snapshot(ctx);
            assert_eq!(step(ctx, 7_200_000).base.next_ms, 0);
            assert_eq!(snapshot(ctx), before);
            assert_eq!(pv_life_sync(ctx, T, 0, ASLEEP), 0);
            assert_eq!(pv_life_sync(ctx, T + FOUR_HOURS, 0, 0), 0);
            assert_eq!(snapshot(ctx).flags, 0);
            assert_eq!(step(ctx, 750).base.next_ms, 0);
            issue(ctx, event + 1);
            step(ctx, 750);
            assert_eq!(snapshot(ctx).flags, 0);
            pv_close(ctx);
        }
    }
}

#[test]
fn fixed_offset_midnight_age_and_clock_reversal_use_the_calendar_high_water_mark() {
    const DAY: i64 = 86_400_000;
    for offset in [-720, -210, 0, 345, 480, 840] {
        let file = FileDb::new();
        let midnight = T - 60_000 * i64::from(offset);
        let ctx = file.open();
        unsafe {
            assert_eq!(pv_life_sync(ctx, midnight - 1, offset, 0), 0);
            assert_eq!(pv_adopt(ctx, c"测试".as_ptr()), 0);
            assert_eq!(snapshot(ctx).days, 1);
            let travel = if offset == -720 { 840 } else { -720 };
            for (days, phase) in [(2, 1), (90, 1), (91, 2), (365, 2), (366, 3)] {
                let now = midnight + i64::from(days - 2) * DAY;
                assert_eq!(pv_life_sync(ctx, now, travel, 0), 0);
                let life = snapshot(ctx);
                assert_eq!(
                    (life.days, life.phase, life.energy, life.flags),
                    (days, phase, 75, 0)
                );
            }
            assert_eq!(pv_life_sync(ctx, midnight, 0, EXIT), 0);
            pv_close(ctx);
            let wake = open(&file, midnight + DAY);
            let after = snapshot(wake);
            assert_eq!((after.days, after.energy, after.flags), (366, 75, 0));
            assert_eq!(pv_life_sync(wake, 253_402_300_799_999, travel, 0), 0);
            assert!(snapshot(wake).days > 2_000_000);
            pv_close(wake);
        }
    }
}

#[test]
fn failed_exit_retries_only_the_original_departure() {
    let file = FileDb::new();
    let ctx = open(&file, T);
    let db = file.connect();
    unsafe {
        issue(ctx, 13);
        db.execute_batch("BEGIN IMMEDIATE").unwrap();
        assert_eq!(pv_life_sync(ctx, T, 0, EXIT), -9);
        assert_eq!(snapshot(ctx).flags, 12);
        assert_eq!(step(ctx, 9999).base.next_ms, 0);
        assert_eq!(pv_life_sync(ctx, T, 0, 0), -7);
        db.execute_batch("ROLLBACK").unwrap();
        assert_eq!(pv_life_sync(ctx, T + FOUR_HOURS, 0, EXIT), 0);
        assert_eq!(snapshot(ctx).flags, 4);
        pv_close(ctx);
        let wake = open(&file, T + FOUR_HOURS);
        assert_eq!(snapshot(wake).flags, 1);
        pv_close(wake);
    }
}

#[test]
fn seeded_script_is_identical_across_sleep_restart_and_render_rates() {
    fn script(scheduled: bool) -> Vec<(PvFrameEx, PvLifeSnapshot, crate::store::LifeRecord)> {
        let file = FileDb::new();
        fixed_seed(&file);
        let mut trace = Vec::new();
        let mut advance = |ctx: Handle, mut dt: u32| {
            if scheduled {
                while dt > 0 {
                    let f = step(ctx, 0);
                    let life = snapshot(ctx);
                    assert_eq!(step(ctx, 0), f);
                    assert_eq!(snapshot(ctx), life);
                    let next = if f.base.next_ms == 0 {
                        dt
                    } else {
                        dt.min(f.base.next_ms)
                    };
                    step(ctx, next);
                    dt -= next;
                }
            }
            let f = step(ctx, dt);
            let r = with_session(ctx, None, |s| s.pet.as_ref().map(|p| p.record())).unwrap();
            trace.push((visual(f), snapshot(ctx), r));
        };
        let ctx = open(&file, T);
        unsafe {
            advance(ctx, 154_079);
            for _ in 0..20 {
                assert_eq!(tap(ctx, 0.50, 0.22), 1);
            }
            advance(ctx, 4_999);
            assert_eq!(tap(ctx, 0.50, 0.22), 1);
            advance(ctx, 1);
            contact(ctx, true);
            placed(ctx);
            advance(ctx, 99_999);
            issue(ctx, 5);
            advance(ctx, 700_000);
            issue(ctx, 6);
            assert_eq!(pv_life_sync(ctx, T + 1_000_000, 0, ASLEEP), 0);
            advance(ctx, 9_999_999);
            let now = T + 1_000_000 + FOUR_HOURS;
            assert_eq!(pv_life_sync(ctx, now, 0, 0), 0);
            for dt in [749, 1, 1700, 613_417] {
                advance(ctx, dt);
            }
            assert_eq!(pv_life_sync(ctx, now + 620_000, 0, EXIT), 0);
            pv_close(ctx);
            let next = open(&file, now + 620_000 + FOUR_HOURS);
            for dt in [0, 749, 1, 333_333, 600_001] {
                advance(next, dt);
            }
            pv_close(next);
        }
        trace
    }
    assert_eq!(script(true), script(false));
}

#[test]
fn only_real_sleep_is_credited_and_only_the_same_short_lock_can_keep_a_reunion() {
    for (gap, unlock_delay, expect) in [
        (1_799_999, 3_000, false),
        (1_800_000, 0, true),
        (1_979_999, 3_000, true),
        (1_979_999, 30_000, true),
        (1_979_999, 30_001, false),
        (1_979_999, -1, false),
    ] {
        let file = FileDb::new();
        let ctx = open(&file, T);
        let wake = T + gap;
        unsafe {
            issue(ctx, 13);
            assert_eq!(pv_life_sync(ctx, T, 0, ASLEEP | LOCKED), 0);
            assert_eq!(pv_life_sync(ctx, wake, 0, LOCKED), 0);
            let locked = snapshot(ctx);
            assert_eq!(locked.energy, 75 + (gap / 180_000) as u32);
            assert_eq!(locked.flags, 4);
            assert_eq!(step(ctx, u32::MAX).base.next_ms, 0);
            if unlock_delay > 0 {
                assert_eq!(pv_life_sync(ctx, wake + unlock_delay - 1, 0, LOCKED), 0);
            }
            for _ in 0..2 {
                assert_eq!(pv_life_sync(ctx, wake + unlock_delay, 0, 0), 0);
                assert_eq!(snapshot(ctx).flags, u32::from(expect));
                assert_eq!(snapshot(ctx).energy, locked.energy);
            }
            step(ctx, 749);
            assert_eq!(snapshot(ctx).flags, u32::from(expect));
            step(ctx, 1);
            assert_eq!(snapshot(ctx).flags, 2 * u32::from(expect));
            step(ctx, 2000);
            assert_eq!(pv_life_sync(ctx, wake + 40_000, 0, 0), 0);
            assert_eq!(snapshot(ctx).flags, 0);
            pv_close(ctx);
        }
    }
}

#[test]
fn real_switch_across_midnight_persists_a_single_credit_without_reunion() {
    use crate::{
        api::{pv_adopt_new, pv_select_instance},
        tests::{TestPack, identity},
    };
    let file = FileDb::new();
    let pack = TestPack::new(crate::pack::BUNDLED);
    let start = T - 480 * 60_000 - 60_000;
    let after = start + 35 * 60_000;
    let ctx = open(&file, start);
    let a = identity(ctx);
    let db = file.connect();
    let active_life = || {
        db.query_one(
            "SELECT days,energy,away,last_seen_ms FROM pet_life
         WHERE instance_id=(SELECT active_instance_id FROM app_state)",
            [],
            |r| {
                Ok((
                    r.get::<_, u32>(0)?,
                    r.get::<_, u32>(1)?,
                    r.get::<_, bool>(2)?,
                    r.get::<_, i64>(3)?,
                ))
            },
        )
        .unwrap()
    };
    unsafe {
        assert_eq!(active_life(), (1, 75, false, start));
        db.execute_batch("BEGIN IMMEDIATE").unwrap();
        assert_eq!(
            pv_adopt_new(ctx, a.epoch, pack.0, c"合成档案".as_ptr()),
            -15
        );
        assert_eq!(identity(ctx).epoch, a.epoch);
        db.execute_batch("ROLLBACK").unwrap();
        assert_eq!(pv_adopt_new(ctx, a.epoch, pack.0, c"合成档案".as_ptr()), 0);
        let b = identity(ctx);
        assert!(b.instance_id != a.instance_id);
        assert_eq!(
            db.query_one("SELECT count(*) FROM pet_life WHERE away=1", [], |r| r
                .get::<_, i64>(0))
                .unwrap(),
            1
        );
        assert_eq!(pv_life_sync(ctx, after, 480, 0), 0);
        assert_eq!((snapshot(ctx).days, snapshot(ctx).energy), (2, 75));
        assert_eq!(active_life(), (2, 75, false, after));
        let id = a.instance_id.as_ptr().cast();
        assert_eq!(pv_select_instance(ctx, b.epoch, pack.0, id), 0);
        assert_eq!(active_life(), (2, 86, false, after));
        assert_eq!(pv_life_sync(ctx, after, 480, 0), 0);
        let returned = snapshot(ctx);
        assert_eq!((returned.days, returned.energy, returned.flags), (2, 86, 0));
        pv_close(ctx);
        let reopened = open(&file, after + FOUR_HOURS);
        assert!(identity(reopened).instance_id == a.instance_id);
        assert_eq!(snapshot(reopened), returned);
        assert_eq!(active_life(), (2, 86, false, after));
        pv_close(reopened);
    }
}
