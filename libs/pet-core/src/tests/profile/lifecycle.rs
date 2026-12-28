//! Every on-disk fixture lives in a new random test directory. Exercise
//! real SQLite write locks through a second independent connection.
mod unlock;

use super::{FileDb, version_one};
use crate::{
    Handle, PvFrameEx,
    api::{pv_commit_touch, pv_probe_touch},
    life::{PvLifeSnapshot, pv_life_snapshot, pv_life_sync},
    pv_adopt, pv_bounds, pv_close, pv_drag, pv_event, pv_release_2d, with_session,
};
use uuid::Uuid;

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

fn step(ctx: Handle, ms: u32) -> PvFrameEx {
    with_session(ctx, None, |s| Some(s.step(ms))).unwrap()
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
    assert_eq!(step(ctx, 350).base.action, 15);
    assert_eq!(snapshot(ctx).quiet_left_ms, 300_000);
}

fn fixed_seed(file: &FileDb) {
    version_one(file, &Uuid::new_v4().to_string());
    file.connect()
        .execute("UPDATE pet SET seed=20, mood=65, adopted_at=?1", [T / 1000])
        .unwrap();
}

#[test]
fn styled_and_legacy_replies_replay_identically_through_restart() {
    use crate::{pack::BUNDLED, pv_reply, pv_reply_ex};
    use serde_json::{Value, json};

    let mut plain: Value = serde_json::from_slice(BUNDLED).unwrap();
    plain.as_object_mut().unwrap().remove("welcomeBubble");
    for group in plain["replies"].as_object_mut().unwrap().values_mut() {
        for line in group.as_array_mut().unwrap() {
            line.as_object_mut().unwrap().remove("bubble");
        }
    }
    let mut styled = plain.clone();
    styled["welcomeBubble"] = json!("burst");
    for group in styled["replies"].as_object_mut().unwrap().values_mut() {
        for (n, line) in group.as_array_mut().unwrap().iter_mut().enumerate() {
            line["bubble"] = json!(["mist", "ears", "note", "night"][n % 4]);
        }
    }
    let files = [FileDb::new(), FileDb::new()];
    for file in &files {
        fixed_seed(file);
    }
    // Both sides start from the same synthetic v1 seed and migrate via
    // the public pack loader. Neither a cursor nor a style is saved.
    for start in [T, T + FOUR_HOURS] {
        let a = files[0].open_pack(&serde_json::to_vec(&plain).unwrap());
        let b = files[1].open_pack(&serde_json::to_vec(&styled).unwrap());
        unsafe {
            for ctx in [a, b] {
                assert_eq!(pv_life_sync(ctx, start, 0, 0), 0);
                pv_bounds(ctx, 0., 0., 1400., 800.);
                pv_event(ctx, 11);
            }
            for round in 0..8 {
                for cat in [0, 2, 1] {
                    let mut old = [0u8; 512];
                    let mut new = old;
                    let n = pv_reply(a, cat, old.as_mut_ptr().cast(), 512);
                    assert!(n > 0);
                    let buf = new.as_mut_ptr().cast();
                    let mut style = 99;
                    assert_eq!(pv_reply_ex(b, cat, buf, 1, &mut style), 0);
                    assert_eq!(style, 99);
                    if round == 4 || round == 6 {
                        assert_eq!(pv_reply(b, cat, buf, 512), n);
                    } else {
                        assert_eq!(pv_reply_ex(b, cat, buf, 512, &mut style), n);
                        assert_eq!(style, [6, 2, 4, 3][round % 4]);
                    }
                    assert_eq!(old, new);
                    for dt in [0, 137, 563] {
                        assert_eq!(step(a, dt), step(b, dt));
                    }
                    assert_eq!(snapshot(a), snapshot(b));
                }
            }
            for ctx in [a, b] {
                pv_event(ctx, 12);
            }
            // Also compare subsequent autonomous draws and the checkpoint.
            for dt in [3000, 27_591, 121_111] {
                assert_eq!(step(a, dt), step(b, dt));
                assert_eq!(snapshot(a), snapshot(b));
            }
            for ctx in [a, b] {
                assert_eq!(pv_life_sync(ctx, start + 180_000, 0, EXIT), 0);
                pv_close(ctx);
            }
        }
        let saved = files.each_ref().map(|f| {
            let store = crate::store::Store::open(f.0.to_str().unwrap()).unwrap();
            store.load_with_life().unwrap().unwrap()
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
            pv_event(ctx, 13);
            assert_eq!(pv_life_sync(ctx, T, 480, ASLEEP), 0);
            db.execute_batch("BEGIN IMMEDIATE").unwrap();
            assert_eq!(pv_life_sync(ctx, now, 480, 0), -9);
            assert_eq!(snapshot(ctx).flags, 8);
            assert_eq!(snapshot(ctx).energy, 100);
            placed(ctx);
            pv_event(ctx, 1);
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
            pv_event(ctx, 1);
            let fresh = snapshot(ctx);
            assert_eq!((fresh.flags, fresh.mood, fresh.calm_habit), (0, 70, 1));
            assert_eq!((fresh.reward_left_ms, fresh.quiet_left_ms), (5000, 300_000));
            assert_eq!(pv_life_sync(ctx, now, 480, 0), 0);
            assert_eq!(snapshot(ctx), fresh);
            assert_eq!(step(ctx, 750).base.x, 400.);
            assert_eq!(snapshot(ctx).flags, 0);
            pv_event(ctx, 1);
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
            pv_event(ctx, 13);
            for _ in 0..20 {
                pv_event(ctx, 1);
            }
            assert_eq!(snapshot(ctx).mood, 70);
            assert_eq!(pv_life_sync(ctx, T, 480, EXIT), 0);
            pv_close(ctx);
            let after = open(&file, T + gap);
            let remaining = 5_000 - gap.max(0) as u32;
            assert_eq!(snapshot(after).reward_left_ms, remaining);
            if remaining > 0 {
                step(after, remaining - 1);
                pv_event(after, 28);
                assert_eq!(snapshot(after).mood, 70);
                step(after, 1);
            }
            pv_event(after, 1);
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
            pv_event(ctx, 13);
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
            pv_event(ctx, 21);
        }
        let f = step(ctx, 417);
        if hit {
            assert_ne!(f.flags & crate::flags::CAN_ACCEPT, 0);
        }
        let ticket = pv_probe_touch(ctx, &f, 0.50, if hit { 0.44 } else { 0.22 });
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
            pack.activities
                .iter()
                .find(|it| it.clip == key)
                .unwrap()
                .category
                == crate::pack::Category::Play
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
    for event in [1, 5, 8, 9, 11, 13, 21] {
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
                pv_event(ctx, event);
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
            pv_event(ctx, 13);
            pv_event(ctx, event);
            let before = snapshot(ctx);
            assert_eq!(step(ctx, 7_200_000).base.next_ms, 0);
            assert_eq!(snapshot(ctx), before);
            assert_eq!(pv_life_sync(ctx, T, 0, ASLEEP), 0);
            assert_eq!(pv_life_sync(ctx, T + FOUR_HOURS, 0, 0), 0);
            assert_eq!(snapshot(ctx).flags, 0);
            assert_eq!(step(ctx, 750).base.next_ms, 0);
            pv_event(ctx, event + 1);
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
        pv_event(ctx, 13);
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
            trace.push((f, snapshot(ctx), r));
        };
        let ctx = open(&file, T);
        unsafe {
            advance(ctx, 154_079);
            for _ in 0..20 {
                pv_event(ctx, 1);
            }
            advance(ctx, 4_999);
            pv_event(ctx, 1);
            advance(ctx, 1);
            contact(ctx, true);
            placed(ctx);
            advance(ctx, 99_999);
            pv_event(ctx, 5);
            advance(ctx, 700_000);
            pv_event(ctx, 6);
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
            pv_event(ctx, 13);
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
