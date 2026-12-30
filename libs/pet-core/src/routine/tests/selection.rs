use super::*;
use crate::{action::Event::*, pack::BUNDLED};

// Unit-test the flattened input independently of manifest parsing. Reuse
// distinct local clip keys and supply only the three fields used at runtime.
fn pool(events: &[Event]) -> Arc<Pack> {
    let mut pack = Pack::parse(BUNDLED).unwrap();
    assert!(events.len() <= pack.activities.len());
    pack.activities.truncate(events.len());
    for (item, &event) in pack.activities.iter_mut().zip(events) {
        item.event = event;
        item.previous = matches!(event, IdleLook | IdleRest);
    }
    Arc::new(pack)
}

fn next(state: u64) -> u64 {
    state.wrapping_mul(6364136223846793005).wrapping_add(1)
}

#[test]
fn totals_include_habits_before_normalization_then_discount_once() {
    let mut r = ready(0, crate::pack::bundled().unwrap());
    r.traits = Temperament {
        activity: 86,
        curiosity: 39,
    };
    r.life.play_habit = 7;
    r.life.energy = 62;
    r.refresh_mind(59);
    assert_eq!(r.life.mind, PLAYFUL);
    assert_eq!(
        r.discount_recent(r.weights(59, 20)),
        [4664, 55520, 1968, 3790, 1589, 2915]
    );
    // Keeping Look/Rest/Stretch gives U=8221 and T=14926.
    r.variants = [1, 1, 1, 0, 1, 0];
    assert_eq!(
        r.discount_recent(r.weights(59, 20)),
        [4664, 30579, 1968, 0, 1589, 0]
    );
    r.life.intents.recent = [2, 5];
    assert_eq!(
        r.discount_recent(r.weights(59, 20)),
        [4664, 15289, 1968, 0, 1191, 0]
    );
    r.life.intents.recent = [5, 2];
    assert_eq!(
        r.discount_recent(r.weights(59, 20)),
        [4664, 22934, 1968, 0, 794, 0]
    );
    r.life.intents.recent = [2, 2];
    assert_eq!(
        r.discount_recent(r.weights(59, 20)),
        [4664, 0, 1968, 0, 1589, 0]
    );
    r.variants = [0, 1, 0, 0, 0, 0];
    assert_eq!(r.discount_recent(r.weights(59, 20)), [0, 55520, 0, 0, 0, 0]);
    r.variants = [1; 6];
    r.traits = Temperament {
        activity: 0,
        curiosity: 0,
    };
    r.life.intents.recent = [0, 0];
    r.life.play_habit = 9;
    r.life.energy = 24;
    r.refresh_mind(7);
    assert_eq!(r.weights(7, 20), [3196, 0, 20995, 3196, 16688, 1998]);
}

#[test]
fn every_wait_value_respects_the_threshold_tie_order_and_saturation() {
    let p = profile(5);
    let pack = crate::pack::bundled().unwrap();
    for wait in 0..=u8::MAX {
        let mut r = ready(p.seed, pack.clone());
        r.life.intents.wait = [0, wait, wait, 0, wait, 0];
        let (intent, _, _) = show(&mut r, &p);
        let s1 = next(p.seed);
        if wait >= 24 {
            assert_eq!(intent, Intent::Play);
            assert_eq!(r.life.rng_state, s1);
        } else {
            assert_eq!(r.life.rng_state, next(s1));
        }
        for (j, before) in [0, wait, wait, 0, wait, 0].into_iter().enumerate() {
            let after = if j == intent as usize {
                0
            } else {
                before.saturating_add(1)
            };
            assert_eq!(r.life.intents.wait[j], after);
        }
    }
    let mut r = ready(p.seed, pack);
    r.life.intents.wait = [24, 255, 25, 25, 0, 24];
    r.life.energy = 24;
    assert_eq!(show(&mut r, &p).0, Intent::Rest);
    assert_eq!(r.life.intents.wait, [25, 0, 0, 26, 1, 25]);
    assert_eq!(show(&mut r, &p).0, Intent::Tidy);
    assert_eq!(show(&mut r, &p).0, Intent::Look);
    assert_eq!(show(&mut r, &p).0, Intent::Surprise);
}

#[test]
fn each_pool_size_commits_only_the_needed_draws_and_one_energy_change() {
    let p = profile(17);
    let s1 = next(p.seed);
    let s2 = next(s1);
    let jitter = ((s1 >> 32) * 1501) >> 32;
    let events = [
        IdleLook,
        IdlePlay,
        IdleRest,
        IdleTidy,
        IdleStretch,
        IdleSurprise,
    ];
    let mut empty = Routine::new(p.seed, pool(&[]));
    empty.settle(0, 0);
    assert_eq!(empty.play_at, u64::MAX);
    for n in 1..=6 {
        for quiet in [false, true] {
            let mut r = ready(p.seed, pool(&events[..n]));
            r.quiet_until = if quiet { 3001 } else { 3000 };
            let pace = u64::from(100 - r.traits.activity);
            let delay = if quiet {
                18_000 + 5 * pace
            } else {
                14_000 + 45 * pace
            };
            let (chosen, _, _) = show(&mut r, &p);
            assert_eq!(r.play_at, 3000 + delay + jitter);
            assert_eq!(r.life.rng_state, if n == 1 { s1 } else { s2 });
            let i = chosen as usize;
            assert_eq!(r.life.energy, [75, 67, 95, 75, 95, 75][i]);
            assert_eq!(
                r.life.intents.turn,
                std::array::from_fn(|j| u16::from(j == i))
            );
            assert_eq!(r.life.intents.recent, [i as u8 + 1, 0]);
        }
    }
    // Two present, one banned. Only the missing intents lose eligibility.
    let mut r = ready(p.seed, pool(&events[..2]));
    r.life.intents.recent = [1, 1];
    r.life.intents.wait = [255; 6];
    r.life.intents.wait[0] = 0;
    r.life.intents.wait[1] = 0;
    assert_eq!(show(&mut r, &p).0, Intent::Play);
    assert_eq!(r.life.rng_state, s1);
    assert_eq!(r.life.intents.recent, [2, 1]);
    assert_eq!(r.life.intents.wait, [1, 0, 0, 0, 0, 0]);
    show(&mut r, &p);
    assert_eq!(r.life.rng_state, next(s2));
}

#[test]
fn a_failed_presentation_discards_the_provisional_draw() {
    let p = profile(2);
    let mut r = ready(p.seed, pool(&[IdleLook, IdlePlay]));
    // Simulate failure after selection. A valid compiled pack is immutable.
    Arc::get_mut(&mut r.pack).unwrap().activities.clear();
    r.refresh_mind(p.mood);
    let before = r.life;
    assert!(matches!(r.decide(3000, &p), Decision::Wait));
    assert!(r.play_at > 3000);
    assert_eq!(
        r.life,
        LifeRecord {
            rng_state: next(p.seed),
            ..before
        }
    );
}

#[test]
fn adding_seven_presentations_preserves_the_entire_intent_stream() {
    let one = pool(&[IdleLook, IdlePlay]);
    let eight = pool(&[
        IdleLook, IdlePlay, IdlePlay, IdleHop, IdleHop, IdleRoll, IdleRoll, IdleWave, IdleWave,
    ]);
    for seed in [0, 1, 11, 20, u64::MAX] {
        let p = profile(seed);
        let mut a = ready(seed, one.clone());
        let mut b = ready(seed, eight.clone());
        for _ in 0..2048 {
            a.life.energy = 75;
            b.life.energy = 75;
            let turn = b.life.intents.turn[1];
            let (intent, _, _) = show(&mut a, &p);
            let (other, event, key) = show(&mut b, &p);
            assert_eq!(intent, other);
            assert_eq!(a.play_at, b.play_at);
            assert_eq!(a.life, b.life);
            if other == Intent::Play {
                let slot = (seed % 8 + 1 + u64::from(turn)) % 8;
                let expected = &eight.activities[1 + slot as usize];
                assert_eq!((event, key), (expected.event, expected.clip));
            }
        }
    }
}

#[test]
fn two_extra_qingya_clips_leave_the_six_intent_draw_and_cooldown_unchanged() {
    use crate::pack::QINGYA;
    use serde_json::{Value, json};
    // Remove only the two extra bindings. Both clips remain available via manual.
    let mut control: Value = serde_json::from_slice(QINGYA).unwrap();
    control["events"]["idle.play"] = json!("raindrop");
    control["events"]["idle.wave"] = json!("wave");
    let four = Arc::new(Pack::parse(&serde_json::to_vec(&control).unwrap()).unwrap());
    let six = Arc::new(Pack::parse(QINGYA).unwrap());
    let order = [
        (1202, 30),
        (1202, 27),
        (1204, 33),
        (1207, 67),
        (1208, 8),
        (1208, 32),
    ];
    for seed in [4, 6, 11, 20, u64::MAX] {
        let p = profile(seed);
        let mut a = ready(seed, four.clone());
        let mut b = ready(seed, six.clone());
        assert_eq!(a.variants, [1, 4, 1, 1, 1, 1]);
        assert_eq!(b.variants, [1, 6, 1, 1, 1, 1]);
        for _ in 0..2048 {
            let turn = b.life.intents.turn[1];
            assert_eq!(a.weights(p.mood, p.habit), b.weights(p.mood, p.habit));
            let (intent, _, _) = show(&mut a, &p);
            let (other, event, key) = show(&mut b, &p);
            assert_eq!((intent, a.play_at, a.life), (other, b.play_at, b.life));
            if intent == Intent::Play {
                let slot = (seed % 6 + 1 + u64::from(turn)) % 6;
                assert_eq!((event.code(), key + 1), order[slot as usize]);
                assert_eq!(b.life.intents.turn[1], (turn + 1) % 840);
            }
        }
    }
}

#[test]
fn all_variant_counts_are_continuous_across_the_840_boundary() {
    let p = profile(u64::MAX);
    for k in 1..=8 {
        let mut r = ready(p.seed, pool(&[IdlePlay; 8][..k]));
        r.life.intents.turn[1] = 831;
        let mut state = p.seed;
        for step in 831..=850 {
            r.life.energy = 75;
            let (intent, event, key) = show(&mut r, &p);
            let slot = (p.seed % k as u64 + 1 + step) % k as u64;
            assert_eq!(intent, Intent::Play);
            assert_eq!(event, IdlePlay);
            assert_eq!(key, r.pack.activities[slot as usize].clip);
            assert_eq!(r.life.intents.turn[1], ((step + 1) % 840) as u16);
            state = next(state);
            assert_eq!(r.life.rng_state, state);
        }
    }
}

#[test]
fn fixed_opportunities_reproduce_the_r3_reference_distribution() {
    // Freeze feedback: only the deadline and intent choice consume draws.
    // The four-intent control omits Tidy and Surprise, independent of art.
    let six = crate::pack::bundled().unwrap();
    let four = pool(&[IdleLook, IdlePlay, IdleRest, IdleStretch]);
    let p = profile(0);
    for (pack, basis_points) in [(six, [1511, 3620, 5561]), (four, [1651, 3817, 5773])] {
        for (activity, expected) in [10, 50, 85].into_iter().zip(basis_points) {
            let mut starts = [0_u32; 6];
            let mut r = ready(p.seed, pack.clone());
            r.traits = Temperament {
                activity,
                curiosity: 50,
            };
            for stream in 1..=4096 {
                r.life = LifeRecord::new(stream, 1);
                for _ in 0..120 {
                    r.life.energy = 75;
                    r.life.mind = CALM;
                    let (intent, _, _) = show(&mut r, &p);
                    starts[intent as usize] += 1;
                }
            }
            let total = 4096 * 120;
            assert_eq!(starts.iter().sum::<u32>(), total);
            let play = (starts[1] * 10_000 + total / 2) / total;
            println!("A={activity}, R3 opportunities {starts:?}, play {play} bp");
            assert_eq!(play, expected);
        }
    }
}

#[test]
fn three_intents_do_not_collapse_into_a_deterministic_cycle() {
    let pack = pool(&[IdleLook, IdlePlay, IdleRest]);
    let p = profile(0);
    let mut prefixes = std::collections::HashSet::new();
    for stream in 1..=4096 {
        let mut r = ready(p.seed, pack.clone());
        r.traits = Temperament {
            activity: 50,
            curiosity: 50,
        };
        r.life.rng_state = stream;
        let mut prefix = [0; 6];
        for id in &mut prefix {
            r.life.energy = 75;
            r.life.mind = CALM;
            *id = show(&mut r, &p).0 as u8;
        }
        prefixes.insert(prefix);
    }
    assert_eq!(prefixes.len(), 475);
}
