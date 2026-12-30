//! SINGLE replays. Only the seed and decision stream of a newly adopted,
//! closed fixture are fixed. Inspect the saved counters after EXIT.
use super::{FileDb, T, TestPack, identity, ledge::seeded};
use crate::{
    PvFrameEx,
    api::SINGLE,
    flags::*,
    life::pv_life_sync,
    pack::QINGYA,
    proactive::api::{PvProactiveState, pv_proactive_state},
    tests::motion::Replay,
};
use std::{collections::BTreeSet, ffi::CString};

const PLAY: [(u32, u32); 6] = [
    (1202, 30),
    (1202, 27),
    (1204, 33),
    (1207, 67),
    (1208, 8),
    (1208, 32),
];

fn check_quiet(h: &Replay) {
    let life = h.life();
    assert_eq!(
        (
            life.mood,
            life.play_habit,
            life.calm_habit,
            life.reward_left_ms
        ),
        (65, 0, 0, 0)
    );
    let mut s = PvProactiveState::default();
    assert_eq!(unsafe { pv_proactive_state(h.0, &mut s) }, 0);
    assert_eq!((s.token, s.phase, s.line_id, s.missed), (0, 0, 0, 0));
}

fn finish(file: &FileDb, h: Replay, elapsed: u32, plays: u32) {
    check_quiet(&h);
    assert_eq!(
        unsafe { pv_life_sync(h.0, T + i64::from(elapsed), 0, 8) },
        0
    );
    drop(h);
    let db = file.connect();
    let (turn, untouched) = db
        .query_row(
            "SELECT turn_2, revision=0 AND missed=0 AND last_shown_ms=0 AND line_ms=zeroblob(512)
         AND topic_ms=zeroblob(56) FROM pet_life JOIN pet_proactive USING(instance_id)",
            [],
            |r| Ok((r.get::<_, u32>(0)?, r.get::<_, bool>(1)?)),
        )
        .unwrap();
    assert_eq!((turn, untouched), (plays, true));
}

// A join consumes only the start of beat zero. Test the last millisecond
// of every cell as well as the precise first millisecond of the next one.
fn cells(h: &Replay, mut f: PvFrameEx, beats: &[(u32, u32)], join: bool) -> PvFrameEx {
    let start = f;
    for &(tile, ms) in beats {
        for remaining in [ms, 1] {
            assert_eq!((f.event, f.base.action), (start.event, start.base.action));
            assert_eq!((f.base.x, f.base.y), (start.base.x, start.base.y));
            assert_eq!(f.flags & TRANSITION != 0, join);
            assert_eq!(
                (f.base.tile, f.physical, f.base.next_ms),
                (tile, tile, remaining)
            );
            f = h.step(if remaining == 1 { 1 } else { ms - 1 });
        }
    }
    f
}

fn variant(h: &Replay, mut f: PvFrameEx, from_stand: bool) -> u32 {
    let (join, beats, total): (&[_], &[_], _) = match (f.event, f.base.action) {
        (1202, 27) => (
            &[(0, 20), (3, 20), (4, 20), (5, 20)],
            &[
                (76, 100),
                (75, 125),
                (74, 100),
                (73, 110),
                (72, 80),
                (71, 90),
                (70, 850),
                (71, 85),
                (72, 85),
                (73, 110),
                (74, 110),
                (75, 125),
                (76, 150),
                (77, 180),
            ],
            2300,
        ),
        (1208, 32) => (
            &[(0, 42), (3, 42), (4, 41), (5, 42)],
            &[
                (114, 230),
                (115, 220),
                (116, 340),
                (117, 360),
                (118, 250),
                (119, 320),
                (120, 190),
                (121, 205),
                (122, 365),
            ],
            2480,
        ),
        _ => panic!("unexpected variant {f:?}"),
    };
    let mut visible = beats.to_vec();
    assert_eq!(visible.iter().map(|b| b.1).sum::<u32>(), total);
    if from_stand {
        f = cells(h, f, join, true);
        visible[0].1 -= join.iter().map(|b| b.1).sum::<u32>();
    }
    let end = cells(h, f, &visible, false);
    assert_eq!(end.event, 1000);
    assert_eq!((end.base.x, end.base.y), (f.base.x, f.base.y));
    check_quiet(h);
    total
}

#[test]
fn qingya_rotates_all_six_plays_from_real_poses_even_during_manual_placement() {
    for size in [96, 104] {
        for placed in [false, true] {
            let (file, h) = seeded(QINGYA, 20, size);
            let floor = 720. - f64::from(size);
            if placed {
                h.drag(400., floor);
                h.step(48);
                h.release(400., floor, 0., 0.);
                assert_eq!(h.step(350).event, 1000);
                assert_eq!(h.life().quiet_left_ms, 300_000);
            }
            let mut f = h.step(0);
            let mut now = 0;
            let mut count = 0;
            let mut origins = BTreeSet::new();
            let limit = if placed { 299_999 } else { 300_000 };
            while now < limit {
                let before = f.event;
                let dt = f.base.next_ms.min(limit - now);
                assert!(dt > 0);
                f = h.step(dt);
                now += dt;
                if placed {
                    assert_eq!(h.life().quiet_left_ms, 300_000 - now);
                    assert_eq!((f.base.x, f.base.y, h.support()), (400., floor, 0));
                    assert_eq!(f.flags & (AIRBORNE | ROAM_AIR | CROSS_AIR | EDGE), 0);
                    assert!(!matches!(f.event, 1003 | 1004 | 1126));
                }
                if before != f.event && matches!(f.event, 1202 | 1204 | 1207 | 1208) {
                    assert_eq!((f.event, f.base.action), PLAY[(20 + 1 + count) % 6]);
                    count += 1;
                    if matches!(f.base.action, 27 | 32) {
                        assert!(matches!(before, 1000 | 1001));
                        origins.insert((before, f.base.action));
                        println!(
                            "size={size} placed={placed} at={now} {before} -> {}/{}",
                            f.event, f.base.action
                        );
                        now += variant(&h, f, false);
                        f = h.step(0);
                    }
                }
            }
            assert_eq!(now, limit);
            assert!(count >= 6);
            if placed {
                assert!(origins.iter().any(|&(_, action)| action == 27));
                assert!(origins.iter().any(|&(_, action)| action == 32));
                assert_eq!(h.life().quiet_left_ms, 1);
                h.step(1);
                assert_eq!(h.life().quiet_left_ms, 0);
                now += 48 + 350 + 1; // hold, settle, last protected millisecond
            } else {
                assert_eq!(origins.len(), 4); // both from sit and rest
            }
            finish(&file, h, now, count as u32);
        }
    }
}

#[test]
fn explicit_stand_exercises_both_joins_without_skipping_the_first_cell() {
    for size in [96, 104] {
        for (seed, action) in [(6, 27), (4, 32)] {
            let (file, h) = seeded(QINGYA, seed, size);
            h.command(4); // Public API only. The product has no stand command.
            assert_eq!(h.step(2999).event, 1002);
            let f = h.step(1);
            assert_eq!(f.base.action, action);
            assert_eq!(h.life().energy, 68);
            let duration = variant(&h, f, true);
            finish(&file, h, 3000 + duration, 1);
        }
    }
}

#[test]
fn first_cell_is_sampled_on_every_rotation_of_the_60hz_clock_after_stand() {
    for size in [96, 104] {
        for (seed, action, tile, beat, total) in [(6, 27, 76, 100, 2300), (4, 32, 114, 230, 2480)] {
            for clock in [[16, 17, 17], [17, 16, 17], [17, 17, 16]] {
                let (_file, h) = seeded(QINGYA, seed, size);
                h.command(4);
                let mut elapsed = 0;
                let mut first = None;
                for dt in clock.into_iter().cycle() {
                    let f = h.step(dt);
                    elapsed += dt;
                    if elapsed >= 3000 + total {
                        assert_eq!(f.event, 1000);
                        break;
                    }
                    if elapsed >= 3000 {
                        assert_eq!(f.base.action, action);
                        if f.flags & TRANSITION == 0 && first.is_none() {
                            first = Some(f.physical);
                            assert!(elapsed < 3000 + beat);
                        }
                    }
                }
                assert_eq!(first, Some(tile), "size={size} clock={clock:?}");
            }
        }
    }
}

#[test]
fn interrupting_a_play_neither_restarts_it_nor_charges_another_turn() {
    for (seed, at, target, turns, from_stand) in [
        (20, 51_202, (1208, 32), 3, false),
        (20, 96_210, (1202, 27), 5, false),
        // Last millisecond of the fourth join cell, before the original first frame.
        (6, 3079, (1202, 27), 1, true),
        (4, 3166, (1208, 32), 1, true),
    ] {
        for size in [96, 104] {
            for cmd in [5, 9, 11] {
                let (file, h) = seeded(QINGYA, seed, size);
                if from_stand {
                    h.command(4);
                    assert_eq!(h.step(0).event, 1002);
                }
                let f = h.step(at);
                let energy = h.life().energy;
                assert_eq!((f.event, f.base.action), target);
                assert_eq!(f.flags & TRANSITION != 0, from_stand);
                if from_stand {
                    assert_eq!((f.base.tile, f.physical, f.base.next_ms), (5, 5, 1));
                    assert_eq!(energy, 68); // 75 + 1 at rest - 8 for one Play
                }
                let id = identity(h.0);
                h.command(cmd); // pause, reduce motion, open chat
                let cancelled = h.step(0);
                assert_ne!(cancelled.input_stamp, f.input_stamp);
                assert_eq!(cancelled.flags & TRANSITION, 0);
                assert_eq!(cancelled.event, if cmd == 11 { 1127 } else { 1000 });
                assert_eq!(h.probe(&f, 0.5, 0.5), 0);
                assert_eq!(h.life().energy, energy);
                let mut wait = 60_000;
                if from_stand {
                    // The original first frame was due one millisecond later.
                    assert_eq!(h.step(1).event, cancelled.event);
                    wait -= 1;
                }
                assert_eq!(h.step(wait).event, 1000);
                assert_eq!(h.life().energy, energy);
                let ms = at + 60_000;
                finish(&file, h, ms, turns);
                let path = CString::new(file.0.to_str().unwrap()).unwrap();
                let h = Replay(TestPack::new(QINGYA).open(&path, SINGLE).unwrap());
                assert_eq!(identity(h.0), id);
                assert_eq!(unsafe { pv_life_sync(h.0, T + i64::from(ms), 0, 0) }, 0);
                h.bounds();
                let first = h.step(0);
                assert_eq!(
                    (first.event, first.base.paused != 0, first.base.reduced != 0),
                    (1000, cmd == 5, cmd == 9)
                );
                assert_eq!(first.base.size, f64::from(size));
                assert_eq!(first.flags & TRANSITION, 0);
                assert_eq!(h.life().energy, energy);
                assert_eq!(h.probe(&f, 0.5, 0.5), 0);
                finish(&file, h, ms, turns);
                println!(
                    "size={size} seed={seed} at={at} target={target:?} tile={} next={} cmd={cmd} restart={} turns={turns} energy={energy}",
                    f.physical, f.base.next_ms, first.event
                );
            }
        }
    }
}
