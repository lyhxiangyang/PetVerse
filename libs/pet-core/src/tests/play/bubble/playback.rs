use super::*;
use crate::{pet::Pet, tests::motion};
use std::sync::Arc;

struct Outcome {
    actor: &'static [u8],
    event: u32,
    action: u32,
    reduced: u32,
    // Exact logical tile, physical cell and beat duration. Independent of
    // the compiled clip, including both sides of every authored boundary.
    beats: &'static [(u32, u32, u32)],
}

const ART: [Outcome; 4] = [
    Outcome {
        actor: BUNDLED,
        event: 1901,
        action: 85,
        reduced: 255,
        beats: &[
            (261, 255, 460),
            (60, 59, 160),
            (59, 58, 235),
            (224, 218, 285),
            (95, 94, 110),
        ],
    },
    Outcome {
        actor: BUNDLED,
        event: 1902,
        action: 86,
        reduced: 189,
        beats: &[
            (204, 198, 190),
            (203, 197, 160),
            (195, 189, 510),
            (95, 94, 140),
        ],
    },
    Outcome {
        actor: QINGYA,
        event: 1901,
        action: 96,
        reduced: 216,
        beats: &[
            (214, 214, 200),
            (215, 215, 285),
            (216, 216, 520),
            (6, 6, 125),
        ],
    },
    Outcome {
        actor: QINGYA,
        event: 1902,
        action: 97,
        reduced: 218,
        beats: &[
            (217, 217, 210),
            (218, 218, 380),
            (219, 219, 385),
            (6, 6, 125),
        ],
    },
];

#[test]
fn every_authored_beat_and_still_uses_the_right_direction_and_theoretical_end() {
    for art in ART {
        for size in [96, 104] {
            for left in [false, true] {
                for reduced in [false, true] {
                    let h = setup(art.actor, size);
                    if !left {
                        h.release(420., 720. - f64::from(size), 320., 0.);
                        h.step(800);
                    }
                    if reduced {
                        h.command(9);
                    }
                    let t = open(&h);
                    let base = h.step(0);
                    send(&h, t, 0, FIXED);
                    if art.event == 1901 {
                        send(&h, t, 1, WIND);
                    } else {
                        h.step(2400);
                    }
                    let mut remaining = art.beats.iter().map(|beat| beat.2).sum::<u32>();
                    for &(tile, cell, duration) in art.beats {
                        for offset in [0, duration - 1] {
                            let f = h.step(offset);
                            assert_eq!((f.event, f.base.action), (art.event, art.action));
                            assert_eq!(
                                (f.base.size, f.base.facing_left),
                                (f64::from(size), u32::from(left))
                            );
                            assert_eq!((f.base.x, f.base.y), (base.base.x, base.base.y));
                            assert_eq!(f.flags & (flags::TRANSITION | flags::HOVER_ELIGIBLE), 0);
                            assert_eq!(f.zone_set, 0);
                            if reduced {
                                assert_eq!(
                                    (f.physical, f.base.next_ms),
                                    (art.reduced, remaining - offset)
                                );
                            } else {
                                assert_eq!((f.base.tile, f.physical), (tile, cell));
                                assert_eq!(f.base.next_ms, duration - offset);
                            }
                        }
                        remaining -= duration;
                        h.step(1);
                    }
                    assert_eq!(remaining, 0);
                    let ready = h.step(0);
                    assert_eq!((ready.event, ready.base.next_ms), (1000, 12_000));
                    assert_eq!(state(&h).phase, READY);
                }
            }
        }
    }
}

// Compare a pack with its two optional grants removed. No manual input is
// sent in either run. Every scheduled frame and lifecycle counter must agree.
#[test]
fn eight_unattended_replays_match_the_same_actor_without_bubble_skills() {
    for bytes in [BUNDLED, QINGYA] {
        let actor = Arc::new(Pack::parse(bytes).unwrap());
        let mut legacy: serde_json::Value = serde_json::from_slice(bytes).unwrap();
        for event in ["bubble.lift", "bubble.pop"] {
            super::super::omit(&mut legacy, event);
        }
        let actions = legacy["actions"].as_array_mut().unwrap();
        actions.truncate(actions.len() - 2);
        if bytes == BUNDLED {
            assert_eq!(
                legacy["cellMap"].as_array_mut().unwrap().pop(),
                Some(255.into())
            );
        }
        let control = Arc::new(super::super::parse(&legacy).unwrap());
        for size in [96, 104] {
            for cadence in [0, 16] {
                let create = |pack| {
                    let mut profile = motion::pet(37).profile;
                    profile.prefs.size = size;
                    Pet::with_pack(profile, Some(motion::AREA), false, pack)
                };
                let mut a = create(actor.clone());
                let mut b = create(control.clone());
                let mut remaining = 300_000;
                let mut travel = false;
                let mut idle = false;
                while remaining > 0 {
                    let actual = a.display();
                    let mut expected = b.display();
                    // Opaque input stamps are deliberately process-unique.
                    assert_ne!(expected.input_stamp, actual.input_stamp);
                    expected.input_stamp = actual.input_stamp;
                    assert_eq!(actual, expected);
                    assert!(!matches!(actual.event, 1901 | 1902));
                    travel |= matches!(actual.event, 1003 | 1004);
                    idle |= matches!(actual.event, 1201..=1209);
                    let dt = remaining.min(if cadence == 0 {
                        actual.base.next_ms
                    } else {
                        cadence
                    });
                    assert!(dt > 0);
                    a.advance(dt);
                    b.advance(dt);
                    remaining -= dt;
                }
                assert!(travel && idle);
                assert_eq!(a.record(), b.record());
                assert_eq!(a.frame(), b.frame());
            }
        }
    }
}
