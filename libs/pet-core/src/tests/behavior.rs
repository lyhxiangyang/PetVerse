//! Synthetic paired adoptions. The independent decision stream changes
//! across pairs but is exactly the same within each pair.
use super::motion::{AREA, pet};
use crate::{pack::Category, pet::Pet, physics::Bounds, routine::RESTING, store::LifeRecord};

fn desktop(seed: u64, stream: u64) -> Pet {
    let p = pet(seed);
    let life = LifeRecord {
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
        let mut prev = 0;
        let mut left = 1_200_000;
        let mut rested = false;
        let mut recovered = false;
        while left > 0 {
            let f = p.display();
            let a = f.base.action;
            let dt = f.base.next_ms.min(left);
            assert!(dt > 0);
            let category = p
                .pack
                .activities
                .iter()
                .find(|it| it.clip == f.clip as usize)
                .map(|it| it.category);
            if prev != a {
                self.moves += u32::from(matches!(a, 3 | 18));
                self.shows += u32::from(category.is_some());
                self.play += u32::from(category == Some(Category::Play));
            }
            if a == 16 || category == Some(Category::Rest) {
                self.rest_ms += dt;
            }
            if matches!(a, 16 | 11) {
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
    let sample = |seed| {
        let mut t = Totals::default();
        for stream in 1..=50 {
            t.observe(desktop(seed, stream));
        }
        println!(
            "{seed}: {t:?}, {:.2}% play, {:.2}% rest",
            t.play_ratio() * 100.,
            f64::from(t.rest_ms) / 600_000.
        );
        t
    };
    let active = sample(20);
    let quiet = sample(11);
    let ordinary_seed = (0..)
        .find(|&s| (47..=53).contains(&pet(s).snapshot(false).activity))
        .unwrap();
    let mid = sample(ordinary_seed);
    assert!(active.moves * 2 >= quiet.moves * 3);
    assert!(active.play_ratio() >= quiet.play_ratio() + 0.2);
    assert!(quiet.rest_ms >= active.rest_ms + 12_000_000);
    assert!(quiet.sleep_ms >= active.sleep_ms + 12_000_000);
    assert!(mid.recovered > 0);
}
