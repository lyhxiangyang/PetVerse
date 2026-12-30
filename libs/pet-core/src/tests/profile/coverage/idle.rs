//! Separate from the 102-event matrix. Observe entire sessions, including
//! the previous pose, any join, all repetitions and the first settled frame.
use super::*;
use crate::proactive::api::{PvProactiveState, pv_proactive_state};
use std::collections::BTreeMap;

const PLAY: [(u32, u32); 6] = [
    (1202, 30),
    (1202, 27),
    (1204, 33),
    (1207, 67),
    (1208, 8),
    (1208, 32),
];

// Elapsed phase within the 16/17/17 clock, anchored at the observed origin.
fn delay(phase: Option<u32>, at: u32, next: u32) -> u32 {
    assert_ne!(next, 0);
    let Some(offset) = phase else { return next };
    let t = (at + offset) % 50;
    [16, 33, 50].into_iter().find(|&end| end > t).unwrap() - t
}

// Absolute time since the observation origin, position, PvFrameEx without
// the opaque stamp (checked for continuity), support, PvLifeSnapshot.
type Tick = (u32, [f64; 3], [u32; 14], u64, [u32; 12]);

fn tick(h: &Host, f: PvFrameEx, at: u32) -> Tick {
    let b = f.base;
    let p = h.life();
    let mut state = PvProactiveState::default();
    assert_eq!(unsafe { pv_proactive_state(h.ctx, &mut state) }, 0);
    assert_eq!(
        (state.token, state.phase, state.line_id, state.missed),
        (0, 0, 0, 0)
    );
    assert_eq!(
        (p.mood, p.play_habit, p.calm_habit, p.reward_left_ms),
        (65, 0, 0, 0)
    );
    (
        at,
        [b.x, b.y, b.size],
        [
            b.action,
            b.tile,
            b.facing_left,
            b.next_ms,
            b.mood,
            b.adopted,
            b.paused,
            b.reduced,
            f.physical,
            f.clip,
            f.flags,
            f.zone_set,
            f.event,
            f.reserved,
        ],
        h.support(),
        [
            p.days,
            p.phase,
            p.activity,
            p.curiosity,
            p.mood,
            p.energy,
            p.calm_habit,
            p.play_habit,
            p.mind,
            p.flags,
            p.quiet_left_ms,
            p.reward_left_ms,
        ],
    )
}

fn session(s: &Suite, scene: &str, seed: i64, phase: Option<u32>, dump: &mut String) {
    let mut h = Host::open(s, scene, seed, T, T);
    let placed = scene == "placed";
    let stand = scene == "stand";
    if placed {
        h.release(400., h.floor(), 0., 0.);
        h.advance(350);
        assert_eq!(h.life().quiet_left_ms, 300_000);
    } else if stand {
        // Public command only, absent from normal product controls.
        h.cmd(4);
    }
    let end = if stand {
        if seed == 12 { 5300 } else { 5480 }
    } else {
        300_000
    };
    let first = h.frame();
    assert_eq!(first.event, if stand { 1002 } else { 1000 });
    assert_ne!(first.input_stamp, 0);
    let mut at = 0;
    let mut f = first;
    let mut before = first.event;
    let mut origins = BTreeSet::new();
    let mut plays = 0;
    let mut ticks = Vec::new();
    let mut rasters = BTreeMap::new();
    loop {
        let b = f.base;
        assert_eq!(f.input_stamp, first.input_stamp);
        assert_eq!((f.physical, f.clip + 1, f.reserved), (b.tile, b.action, 0));
        assert_eq!((b.size, b.paused, b.reduced, b.adopted), (h.size, 0, 0, 1));
        assert_eq!(h.support(), 0);
        if placed {
            assert_eq!((b.x, b.y), (400., h.floor()));
            assert_eq!(h.life().quiet_left_ms, end - at);
            assert!(!matches!(f.event, 1003 | 1004 | 1126));
        }
        if f.event != before && PLAY.iter().any(|p| p.0 == f.event) {
            assert_eq!((f.event, b.action), PLAY[(seed as usize + 1 + plays) % 6]);
            plays += 1;
            if stand {
                assert_eq!((at, before, b.tile), (3000, 1002, 0));
                assert_ne!(f.flags & flags::TRANSITION, 0);
            } else {
                assert!(matches!(before, 1000 | 1001));
                assert_eq!(f.flags & flags::TRANSITION, 0);
                assert_eq!(
                    h.book.source["actions"][f.clip as usize]["frames"][0],
                    b.tile
                );
            }
            if matches!(b.action, 27 | 32) {
                origins.insert((before, b.action));
            }
        }
        if f.event != before && PLAY.iter().any(|p| p.0 == before) {
            assert_eq!((f.event, b.action), (1000, 1));
        }
        if stand && at >= 3000 && at < end {
            let (join, cell, beat) = if seed == 12 {
                (80, 76, 100)
            } else {
                (167, 114, 230)
            };
            let age = at - 3000;
            assert_eq!(f.flags & flags::TRANSITION != 0, age < join);
            if (join..beat).contains(&age) {
                assert_eq!((b.tile, b.next_ms), (cell, beat - age));
            }
        }
        let row = tick(&h, f, at);
        if let Some(hash) = h.book.draw(&f, None) {
            rasters.entry((f.physical, b.facing_left)).or_insert(hash);
            ticks.push(row);
        }
        if at == end {
            break;
        }
        before = f.event;
        let dt = delay(phase, at, b.next_ms).min(end - at);
        at += dt;
        f = step(h.ctx, dt);
    }
    assert_eq!(f.event, 1000);
    assert_eq!(
        plays,
        if stand {
            1
        } else if placed {
            8
        } else {
            13
        }
    );
    assert_eq!(
        origins.len(),
        if stand {
            1
        } else if placed {
            2
        } else {
            4
        }
    );
    if ticks.is_empty() {
        return;
    }
    let drawings: Vec<_> = rasters
        .into_iter()
        .map(|((c, flip), hash)| (c, flip, hash))
        .collect();
    let mut record = json!({
        "format":1, "core":env!("CARGO_PKG_VERSION"), "pack":s.book.name,
        "manifest":s.book.digest, "atlas":s.book.source["sha256"]["atlas.png"],
        "size":s.size, "phase":phase, "origin":h.now,
        "trial":h.report(), "rasters":drawings,
    })
    .to_string();
    assert_eq!(record.pop(), Some('}'));
    dump.push_str(&record);
    dump.push_str(",\"ticks\":");
    dump.push_str(&serde_json::to_string(&ticks).unwrap());
    dump.push_str("}\n");
}

#[test]
fn qingya_natural_placed_and_api_stand() {
    let book = Book::new("qingya", pack::QINGYA);
    for size in [96, 104] {
        for phase in [None, Some(0), Some(16), Some(33)] {
            let s = Suite {
                book: &book,
                size,
                display: phase.is_some(),
                trials: vec![],
            };
            let mut dump = String::new();
            // Seed 12 reaches canopy at 3000 ms like 6, without depending
            // on the random adoption's prior mind in the hysteresis band.
            for (scene, seed) in [("empty", 20), ("placed", 20), ("stand", 12), ("stand", 4)] {
                session(&s, scene, seed, phase, &mut dump);
            }
            if let Some(dir) = std::env::var_os("PV_EVENT_COVERAGE") {
                let path = PathBuf::from(dir).join("idle");
                assert!(path.is_absolute());
                fs::create_dir_all(&path).unwrap();
                let clock = phase.map_or_else(|| "next".into(), |p| format!("p{p}"));
                fs::write(path.join(format!("qingya-{size}-{clock}.jsonl")), dump).unwrap();
            }
        }
    }
}
