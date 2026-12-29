//! Synthetic paired adoptions. The independent decision stream changes
//! across pairs but is exactly the same within each pair.
use super::motion::{AREA, event, pet};
use crate::{
    action::Event,
    pet::Pet,
    physics::Bounds,
    routine::{Intent, RESTING},
    store::LifeRecord,
};

fn desktop(seed: u64, stream: u64) -> Pet {
    with_energy(seed, stream, 75)
}

fn with_energy(seed: u64, stream: u64, energy: u32) -> Pet {
    let p = pet(seed);
    let life = LifeRecord {
        energy,
        rng_state: stream,
        ..LifeRecord::new(seed, 1)
    };
    let bounds = Bounds {
        right: 1400.,
        bottom: 800.,
        ..AREA
    };
    Pet::restore(p.profile, life, Some(bounds), false, p.pack)
}

// A turn may temporarily replace the visible clip. It is still part of the
// same trip and must not count as a second launch when the gait returns.
pub(super) fn underlying(observed: Event, previous: Event) -> Event {
    if observed == Event::TravelTurn {
        assert!(matches!(previous, Event::Walk | Event::Run));
        previous
    } else {
        observed
    }
}

#[derive(Debug, Default)]
struct Totals {
    moves: u32,
    shows: u32,
    play: u32,
    rest_ms: u32,
    sleep_ms: u32,
    rested: u32,
    recovered: u32,
}

impl Totals {
    fn observe(&mut self, mut p: Pet) {
        let mut prev = Event::Front;
        let mut left = 1_200_000;
        let mut rested = false;
        let mut recovered = false;
        while left > 0 {
            let f = p.display();
            let a = underlying(Event::from_code(f.event).unwrap(), prev);
            let dt = f.base.next_ms.min(left);
            assert!(dt > 0);
            let intent = Intent::from_event(a);
            if prev != a {
                self.moves += u32::from(matches!(a, Event::Walk | Event::Run));
                self.shows += u32::from(intent.is_some());
                self.play += u32::from(intent == Some(Intent::Play));
            }
            if a == Event::Rest || matches!(intent, Some(Intent::Rest | Intent::Stretch)) {
                self.rest_ms += dt;
            }
            if matches!(a, Event::Rest | Event::IdleRest) {
                self.sleep_ms += dt;
            }
            if p.record().mind == RESTING {
                rested = true;
            } else if rested {
                recovered = true;
            }
            prev = a;
            p.advance(dt);
            left -= dt;
        }
        self.rested += u32::from(rested);
        self.recovered += u32::from(recovered);
    }

    fn play_ratio(&self) -> f64 {
        f64::from(self.play) / f64::from(self.shows)
    }
}

#[test]
fn paired_twenty_minute_desktops_separate_natural_temperaments() {
    let sample = |seed, energy| {
        let mut t = Totals::default();
        for stream in 1..=50 {
            t.observe(with_energy(seed, stream, energy));
        }
        println!(
            "{seed} energy {energy}: {t:?}, {:.2}% play, {:.2}% rest",
            t.play_ratio() * 100.,
            f64::from(t.rest_ms) / 600_000.
        );
        t
    };
    let active = sample(20, 75);
    let quiet = sample(11, 75);
    let ordinary_seed = (0..)
        .find(|&s| (47..=53).contains(&pet(s).snapshot(false).activity))
        .unwrap();
    let mid = sample(ordinary_seed, 75);
    assert!(active.moves * 2 >= quiet.moves * 3);
    assert!(active.play_ratio() >= quiet.play_ratio() + 0.2);
    assert!(quiet.rest_ms >= active.rest_ms + 12_000_000);
    assert!(quiet.sleep_ms >= active.sleep_ms + 12_000_000);
    assert!(quiet.moves < mid.moves && mid.moves < active.moves);
    assert!(active.recovered > 0);
    // With play costing eight, middle temperaments can stay above 24 for
    // the whole run. Exercise recovery on every paired stream at the gate.
    let tired = sample(ordinary_seed, 24);
    assert_eq!((tired.rested, tired.recovered), (50, 50));
}

#[test]
fn fifty_actual_shows_per_adoption_repeat_on_identical_inputs() {
    fn replay(seed: u64) -> (Vec<(u32, u32, u32)>, u32, u32) {
        let mut p = desktop(seed, seed);
        let mut started = Vec::new();
        let mut play = 0;
        let mut moves = 0;
        let mut now = 0;
        let mut previous = Event::Front;
        while started.len() < 50 {
            let f = p.display();
            let dt = f.base.next_ms;
            assert!(dt > 0 && now < 1_500_000);
            let current = underlying(event(&p), previous);
            if previous != current {
                if let Some(it) = p
                    .pack
                    .activities
                    .iter()
                    .find(|it| it.event.code() == f.event)
                {
                    started.push((now, f.event, p.record().energy));
                    play += u32::from(Intent::from_event(it.event) == Some(Intent::Play));
                }
                moves += u32::from(matches!(current, Event::Walk | Event::Run));
            }
            previous = current;
            now += dt;
            p.advance(dt);
        }
        (started, play, moves)
    }
    let active = replay(20);
    let quiet = replay(11);
    assert_eq!(active, replay(20));
    assert_eq!(quiet, replay(11));
    println!(
        "50 shows each: {} vs {} play, {} vs {} moves",
        active.1, quiet.1, active.2, quiet.2
    );
    assert!(active.1 > quiet.1 && active.2 > quiet.2);
}

#[test]
fn low_energy_alone_can_defer_a_trip_then_recovers_without_input() {
    fn first_trip(stream: u64, energy: u32) -> u32 {
        let p = pet(20);
        let life = LifeRecord {
            energy,
            rng_state: stream,
            ..LifeRecord::new(20, 1)
        };
        let mut p = Pet::restore(p.profile, life, Some(AREA), false, p.pack);
        let mut now = 0;
        loop {
            let before = p.record();
            let dt = p.frame().next_ms;
            assert!(dt > 0 && now < 120_000);
            now += dt;
            p.advance(dt);
            let motion = event(&p);
            if matches!(motion, Event::Walk | Event::Run) {
                // Reconstruct the energy at launch from its one cost.
                let cost = if motion == Event::Walk { 8 } else { 12 };
                if before.mind == RESTING {
                    assert!(p.record().energy + cost >= 45);
                }
                return now;
            }
        }
    }
    let delayed = (1..=50)
        .filter(|&stream| first_trip(stream, 0) > first_trip(stream, 75))
        .count();
    assert!(delayed >= 40, "{delayed} delayed first trips");
}

#[test]
fn active_time_relaxes_only_excess_mood_and_pause_never_advances_it() {
    for mood in [40, 65, 66, 100] {
        let mut p = desktop(3, 7);
        p.profile.mood = mood;
        p.chat(true);
        p.advance(3_600_000);
        assert_eq!(p.profile.mood, mood);
        p.chat(false);
        p.advance(899_999);
        p.accrue();
        assert_eq!(p.profile.mood, mood);
        p.advance(1);
        p.accrue();
        assert_eq!(p.profile.mood, mood - u32::from(mood > 65));
        p.advance(9 * 3_600_000);
        p.accrue();
        assert_eq!(p.profile.mood, mood.min(65));
    }
}
