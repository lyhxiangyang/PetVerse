//! One hour of synthetic, permission-free window metadata per case.
//! Sample at 200 ms, never drive a beat or a choice directly.
use super::*;
use crate::pet::companion as old;

fn companion(h: &Host, op: u32, arg: u32) -> old::PvCompanionState {
    let mut out = old::PvCompanionState::default();
    assert_eq!(
        unsafe { old::pv_companion(h.0, epoch(h.0), 0, op, arg, ptr::null(), 0., 0., &mut out) },
        0
    );
    out
}

#[derive(Clone, Copy, Debug, PartialEq)]
enum Source {
    Legacy,
    Clear,
    Switching,
    Loss,
}

#[derive(Debug, Default)]
struct Stats {
    near: u32,
    shortest: Option<u32>,
    still_ms: u32,
    rest_ms: u32,
    stories: u32,
    games: u32,
    idle_actions: u32,
    travel: u32,
    returns: u32,
}

fn hour(bytes: &[u8], seed: i64, source: Source) -> Stats {
    let file = FileDb::new();
    let mut h = Host::seeded(&file, bytes, seed);
    if source == Source::Legacy {
        drop(h);
        let path = CString::new(file.0.to_str().unwrap()).unwrap();
        h = Host(TestPack::new(bytes).open(&path, api::SINGLE).unwrap());
        h.setup();
        assert_eq!(h.op(STATE).flags, 0);
    }
    assert_eq!(
        companion(&h, old::ENABLE, old::BUBBLE | old::RHYTHM).enabled,
        6
    );
    let e = epoch(h.0);
    assert_eq!(unsafe { pv_roam_scene(h.0, e, 1, ptr::null(), 0) }, 0);
    let mut stats = Stats::default();
    let mut prior = State::default();
    let mut prior_game = false;
    let mut prior_event = 0;
    let mut last = None;
    let mut x = h.step(0).base.x;
    for t in (0u32..=3_600_000).step_by(200) {
        let f = h.step(if t == 0 { 0 } else { 200 });
        if f.flags & flags::SCENE_DUE != 0 {
            assert_eq!(unsafe { pv_roam_scene(h.0, e, 3, ptr::null(), 0) }, 0);
        }
        if t % 60000 == 0 {
            assert_eq!(unsafe { pv_life_sync(h.0, T + i64::from(t), 0, 0) }, 0);
        }
        let s = match source {
            Source::Legacy => h.op(STATE),
            Source::Clear => h.sample(plain()),
            Source::Switching => h.view(window(u64::from(1 + (t / 200) % 2), 100., 700.)),
            Source::Loss if t % 8000 == 0 => h.op(RESET),
            Source::Loss => h.sample(plain()),
        };
        let frame = h.step(0);
        assert_eq!(s.flags & (EXACT | HIDE), 0);
        assert_eq!(s.token, 0);
        assert_ne!(s.phase, WALK);
        assert_ne!(s.scene, WRITING);
        let game = companion(&h, old::STATE, 0).phase != 0;
        if game {
            assert_eq!(s.phase, 0);
            if !prior_game {
                stats.games += 1;
            }
        }
        if s.scene == NEAR && prior.scene != NEAR {
            stats.near += 1;
            if let Some(at) = last {
                stats.shortest = Some(stats.shortest.unwrap_or(u32::MAX).min(t - at));
            }
            last = Some(t);
        }
        if t > 0 && frame.base.x == x {
            stats.still_ms += 200;
        }
        if prior.scene == NEAR && prior.phase == REST {
            stats.rest_ms += 200;
        }
        if s.phase == ACTIVITY && prior.phase != ACTIVITY {
            stats.stories += 1;
        }
        if s.phase == RETURN && prior.phase != RETURN {
            stats.returns += 1;
        }
        if s.phase == 0 && !game && frame.event != prior_event {
            match frame.event {
                1201..=1209 => stats.idle_actions += 1,
                1003 | 1004 => stats.travel += 1,
                _ => (),
            }
        }
        x = frame.base.x;
        prior_event = frame.event;
        prior_game = game;
        prior = s;
    }
    stats
}

#[test]
fn an_hour_of_old_play_continues_across_safe_samples_switches_and_repeated_loss() {
    for (name, bytes, seed) in [
        ("starmoon", pack::BUNDLED, 19),
        ("qingya", pack::QINGYA, 20),
    ] {
        for source in [
            Source::Legacy,
            Source::Clear,
            Source::Switching,
            Source::Loss,
        ] {
            let s = hour(bytes, seed, source);
            println!("{name} seed={seed} {source:?} {s:?}");
            assert!(s.games > 0 && s.idle_actions > 0 && s.travel > 0);
            if source == Source::Switching || source == Source::Legacy {
                assert_eq!(s.near, 0);
            } else {
                assert!(s.near > 0 && s.stories > 0);
                assert!(s.near <= 24 && s.shortest.unwrap() >= 150_000);
                assert!(s.stories <= 40);
            }
        }
    }
}

#[test]
fn one_continuous_writing_episode_has_only_one_destination() {
    let h = Host::same_seed(pack::BUNDLED, 19);
    h.sample(typing());
    let mut walks = 0;
    let mut walking = false;
    let mut final_x = None;
    for t in (200..=1_200_000).step_by(200) {
        let i = if t % 5000 < 2000 {
            typing()
        } else {
            Input {
                caret: rect(370., 502., 372., 522.),
                ..typing()
            }
        };
        let frame = h.step(200);
        let d = h.sample(i);
        assert_eq!(d.flags & (EXACT | HIDE), EXACT);
        if d.phase == WALK && !walking {
            walks += 1;
        }
        walking = d.phase == WALK;
        if t >= 3000 {
            assert_eq!(frame.base.x, *final_x.get_or_insert(frame.base.x));
        }
        assert_eq!(d.token, 0);
    }
    assert_eq!(walks, 1);
    println!(
        "1200000ms synthetic continuous typing: {walks} approach, no further displacement after 3000ms"
    );
}

#[test]
fn two_temperaments_of_the_same_shape_select_different_stories() {
    let run = |seed| {
        let h = Host::same_seed(pack::BUNDLED, seed);
        let s = h.run(plain(), 7000);
        assert_eq!(s.phase, ACTIVITY);
        s.scene
    };
    assert_ne!(run(19), run(20));
}
