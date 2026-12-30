use super::*;

mod selection;

fn profile(seed: u64) -> Profile {
    Profile {
        name: String::new(),
        seed,
        mood: 65,
        habit: 0,
        prefs: crate::store::Preferences {
            paused: false,
            reduced: false,
            size: 96,
        },
    }
}

fn show(r: &mut Routine, p: &Profile) -> (Intent, Event, Key) {
    let Decision::Show(event, key, _) = r.decide(r.play_at, p) else {
        panic!("expected an eligible idle show");
    };
    (Intent::from_event(event).unwrap(), event, key)
}

fn ready(seed: u64, pack: Arc<Pack>) -> Routine {
    let mut r = Routine::new(seed, pack);
    r.play_at = 3000;
    r
}

#[test]
fn tired_and_playful_hysteresis_use_the_prior_mind_at_both_edges() {
    let traits = Temperament {
        activity: 50,
        curiosity: 50,
    };
    let mut mind = CALM;
    for (energy, expected) in [
        (94, CALM),
        (95, PLAYFUL),
        (65, PLAYFUL),
        (64, CALM),
        (25, CALM),
        (24, RESTING),
        (44, RESTING),
        (45, CALM),
    ] {
        mind = traits.mind(mind, 65, energy);
        assert_eq!(mind, expected, "energy {energy}");
    }
}

#[test]
fn mood_and_energy_influence_which_clips_appear_early() {
    let playful = |energy, mood| {
        (0..4_096)
            .filter(|&seed| {
                let mut r = ready(seed, crate::pack::bundled().unwrap());
                r.life.energy = energy;
                show(
                    &mut r,
                    &Profile {
                        mood,
                        ..profile(seed)
                    },
                )
                .0 == Intent::Play
            })
            .count()
    };
    assert!(playful(100, 50) > playful(0, 50));
    assert!(playful(50, 100) > playful(50, 0));
}

#[test]
fn six_intents_bound_absences_and_rotate_all_nine_events() {
    for seed in 0..64 {
        let mut r = ready(seed, crate::pack::bundled().unwrap());
        let mut p = profile(seed);
        let mut seen = std::collections::HashSet::new();
        let mut last = [None; 6];
        let mut recent = [None; 2];
        assert_eq!(r.variants, [1, 4, 1, 1, 1, 1]);
        for turn in 0..500 {
            r.life.energy = 75;
            r.life.mind = CALM;
            p.mood = (turn * 37) % 101;
            let (intent, event, key) = show(&mut r, &p);
            assert_ne!(recent, [Some(intent); 2]);
            recent = [Some(intent), recent[0]];
            last[intent as usize] = Some(turn);
            seen.insert(event);
            assert_eq!(r.pack.key(event), key);
            // At most five older or tied intents can precede one at 24.
            if turn >= 29 {
                assert!(last.iter().all(|t| turn - t.unwrap() <= 29));
            }
            if turn >= 119 {
                assert_eq!(seen.len(), 9);
            }
        }
    }
}

#[test]
fn preference_is_one_bounded_bonus_for_each_eligible_category() {
    let mut r = Routine::new(3, crate::pack::bundled().unwrap());
    for energy in [0, 24, 45, 75, 100] {
        for mood in [0, 65, 100] {
            r.life.energy = energy;
            r.refresh_mind(mood);
            for play in 0..=20 {
                r.life.play_habit = 0;
                let base = r.weights(mood, 0);
                r.life.play_habit = play;
                for (i, &u) in base.iter().enumerate() {
                    let h = if i == Intent::Play as usize {
                        play
                    } else {
                        20 - play
                    };
                    let w = r.weights(mood, 20)[i];
                    assert_eq!(w, u + u * u64::from(h) / 100);
                    assert!(w >= u && 100 * (w - u) <= 20 * u);
                }
            }
        }
    }
}

#[test]
fn training_changes_activity_and_reunion_draws_at_fixed_temperament_and_energy() {
    use crate::pack::BUNDLED;
    use serde_json::{Value, json};
    let mut v: Value = serde_json::from_slice(BUNDLED).unwrap();
    v["events"]["reunion.calm"] = json!("idle.yawn");
    v["events"]["reunion.play"] = json!("h.flutter");
    let pack = Arc::new(Pack::parse(&serde_json::to_vec(&v).unwrap()).unwrap());
    let (quiet, lively) = (Event::ReunionCalm, Event::ReunionPlay);
    assert_ne!(pack.key(quiet), pack.key(lively));
    let draws = |seed, play| {
        let mut active = 0;
        let mut greeting = 0;
        let mut r = ready(seed, pack.clone());
        let p = Profile {
            habit: 20,
            ..profile(seed)
        };
        for stream in 1..=4096 {
            r.life = LifeRecord::new(stream, 1);
            r.life.play_habit = play;
            r.refresh_mind(65);
            active += u32::from(show(&mut r, &p).0 == Intent::Play);
            r.life.rng_state = stream;
            greeting += u32::from(r.reunion(20) == Some(lively));
        }
        (active, greeting)
    };
    let pats = draws(3, 0);
    let hits = draws(3, 20);
    println!("paired first draws, pats {pats:?}, hits {hits:?} across 4096 streams");
    assert!(hits.0 > pats.0 && hits.1 > pats.1);
    assert!(draws(20, 0).1 > draws(11, 20).1);
    v["events"]["reunion.calm"] = json!("h.flutter");
    v["events"]["reunion.play"] = json!("idle.yawn");
    let swapped = Arc::new(Pack::parse(&serde_json::to_vec(&v).unwrap()).unwrap());
    let mut a = Routine::new(3, pack);
    let mut b = Routine::new(3, swapped);
    for _ in 0..100 {
        let event = a.reunion(0).unwrap();
        assert_eq!(Some(event), b.reunion(0));
        assert_ne!(a.pack.key(event), b.pack.key(event));
    }
}

#[test]
fn a_resting_pet_skips_ineligible_draws_until_recovery_even_if_overdue() {
    use crate::pack::BUNDLED;
    let mut v: serde_json::Value = serde_json::from_slice(BUNDLED).unwrap();
    // Keep only energy-consuming framework activities. A pack cannot
    // override their costs or force an activity during recovery.
    v["events"].as_object_mut().unwrap().retain(|key, _| {
        !key.starts_with("idle.") || matches!(key.as_str(), "idle.play" | "idle.hop")
    });
    let pack = Arc::new(Pack::parse(&serde_json::to_vec(&v).unwrap()).unwrap());
    let mut r = ready(3, pack);
    assert_eq!(r.variants, [0, 2, 0, 0, 0, 0]);
    r.life.intents.wait.fill(40);
    r.life.energy = 20;
    r.refresh_mind(65);
    assert_eq!(r.life.mind, RESTING);
    let before = r.life;
    let mut rng = before.rng_state;
    let jitter = Routine::draw_from(&mut rng, 1501);
    let p = Profile {
        habit: 20,
        ..profile(3)
    };
    assert!(matches!(r.decide(3000, &p), Decision::Wait));
    assert_eq!(
        r.life,
        LifeRecord {
            rng_state: rng,
            ..before
        }
    );
    assert_eq!(
        r.play_at,
        3000 + 14_000 + 45 * u64::from(100 - r.traits.activity) + jitter
    );
    r.spend(24, 65);
    assert_eq!(r.life.mind, RESTING);
    r.spend(1, 65);
    assert_ne!(r.life.mind, RESTING);
    assert_eq!(show(&mut r, &p).0, Intent::Play);
    assert_eq!(r.life.energy, 37);
}

#[test]
fn inconsistent_resting_values_cannot_underflow_recovery_credit() {
    let mut profile = profile(1);
    for (energy, credit) in [(45, 1), (100, 1999), (u32::MAX, u32::MAX), (44, u32::MAX)] {
        let mut r = Routine::new(1, crate::pack::bundled().unwrap());
        r.life.energy = energy;
        r.life.rest_ms = credit;
        r.life.mind = RESTING;
        r.accrue(1, true, &mut profile);
        assert!((45..=100).contains(&r.life.energy));
        assert!(r.life.rest_ms < 2000);
        assert_ne!(r.life.mind, RESTING);
    }
}

#[test]
fn scenery_api_defers_only_imminent_decisions_without_recording_an_intent() {
    let mut r = ready(19, crate::pack::bundled().unwrap());
    r.pose = Event::Stand;
    r.pose_at = 11_100;
    r.play_at = 9_450;
    r.move_at = 76_000;
    r.quiet_until = 64_000;
    let before = r.life;
    r.after_scene(10_000);
    assert_eq!((r.pose_at, r.play_at, r.move_at), (12_000, 12_000, 76_000));
    assert_eq!(r.next(), 12_000);
    assert_eq!(r.quiet_until, 64_000);
    assert_eq!(r.pose, Event::Stand);
    assert_eq!(r.life, before);
}
