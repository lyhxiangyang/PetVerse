//! Score each available intent once. The selected intent's presentation is
//! deterministic and independent of the decision stream.
use super::{CALM, Decision, Event, PLAYFUL, Profile, RESTING, Routine, prefer};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Intent {
    Look,
    Play,
    Rest,
    Tidy,
    Stretch,
    Surprise,
}

impl Intent {
    // Table order also defines the tie-break and the persisted ids (index + 1).
    pub(super) const ALL: [Self; 6] = [
        Self::Look,
        Self::Play,
        Self::Rest,
        Self::Tidy,
        Self::Stretch,
        Self::Surprise,
    ];

    pub(crate) fn from_event(event: Event) -> Option<Self> {
        Some(match event {
            Event::IdleLook => Self::Look,
            Event::IdlePlay | Event::IdleHop | Event::IdleRoll | Event::IdleWave => Self::Play,
            Event::IdleRest => Self::Rest,
            Event::IdleTidy => Self::Tidy,
            Event::IdleStretch => Self::Stretch,
            Event::IdleSurprise => Self::Surprise,
            _ => return None,
        })
    }

    fn energy(self) -> i32 {
        match self {
            Self::Play => -8,
            Self::Rest | Self::Stretch => 20,
            Self::Look | Self::Tidy | Self::Surprise => 0,
        }
    }
}

impl Routine {
    pub(super) fn weights(&self, mood: u32, habit: u32) -> [u64; 6] {
        let energy = self.life.energy;
        let tired = 100 - energy;
        let activity = self.traits.activity;
        let daily = 90 + self.traits.curiosity + 30 * u32::from(self.life.mind == CALM);
        let play = 25 + activity * activity / 32 + 120 * u32::from(self.life.mind == PLAYFUL);
        let rest = 25 + 3 * (100 - activity) + 160 * u32::from(self.life.mind == RESTING);
        let calm = habit.saturating_sub(self.life.play_habit);
        let mut weights = [
            prefer(32 * u64::from(daily), calm),
            prefer(
                u64::from((38 + mood + 2 * energy / 3) * play),
                self.life.play_habit,
            ),
            prefer(u64::from((14 + tired / 3) * rest), calm),
            prefer(u64::from((20 + tired / 6) * daily), calm),
            prefer(u64::from((12 + tired / 4) * rest), calm),
            prefer(20 * u64::from(daily), calm),
        ];

        // Normalize play against the available share of the five *other*
        // intents, with habits applied and before recent-history penalties.
        let play = Intent::Play as usize;
        let total = weights.iter().sum::<u64>() - weights[play];
        for (weight, count) in weights.iter_mut().zip(self.variants) {
            if count == 0 {
                *weight = 0;
            }
        }
        let available = weights.iter().sum::<u64>() - weights[play];
        if self.life.mind == RESTING {
            weights[play] = 0;
        } else if weights[play] > 0 && available > 0 {
            weights[play] = (weights[play] * available / total).max(1);
        }

        weights
    }

    // A third-in-a-row ban affects only this draw. The intent remains
    // eligible and waits one turn, unlike a missing or exhausting activity.
    pub(super) fn discount_recent(&self, mut weights: [u64; 6]) -> [u64; 6] {
        if weights.iter().filter(|&&w| w > 0).count() > 1 {
            let [last, prior] = self.life.intents.recent;
            for (i, weight) in weights.iter_mut().enumerate() {
                if *weight == 0 {
                    continue;
                }
                let id = (i + 1) as u8;
                if id == last {
                    *weight = if last == prior {
                        0
                    } else {
                        (*weight / 2).max(1)
                    };
                } else if id == prior {
                    *weight = (*weight * 3 / 4).max(1);
                }
            }
        }
        weights
    }

    fn choose(&self, weights: [u64; 6], rng: &mut u64) -> Option<Intent> {
        let mut eligible = Intent::ALL
            .into_iter()
            .filter(|&intent| weights[intent as usize] > 0);
        let first = eligible.next()?;
        let mut oldest = first;
        let mut count = 1;
        for intent in eligible {
            count += 1;
            let wait = self.life.intents.wait[intent as usize];
            if wait > self.life.intents.wait[oldest as usize] {
                oldest = intent;
            }
        }
        if count == 1 || self.life.intents.wait[oldest as usize] >= 24 {
            return Some(oldest);
        }
        let mut roll = Self::draw_from(rng, weights.iter().sum());
        for intent in Intent::ALL {
            let weight = weights[intent as usize];
            if roll < weight {
                return Some(intent);
            }
            roll -= weight;
        }
        unreachable!("weighted roll is less than total")
    }

    pub(super) fn show(&mut self, profile: &Profile) -> Option<Decision> {
        let eligible = self.weights(profile.mood, profile.habit);
        let mut rng = self.life.rng_state;
        let intent = self.choose(self.discount_recent(eligible), &mut rng)?;
        let i = intent as usize;
        let k = self.variants[i];
        // A positive score implies k > 0. Filtering preserves event-code
        // order and author order within each code, including after upgrades.
        let slot =
            ((profile.seed % k as u64) as usize + i + usize::from(self.life.intents.turn[i])) % k;
        let item = self
            .pack
            .activities
            .iter()
            .filter(|item| Intent::from_event(item.event) == Some(intent))
            .nth(slot)?;
        let decision = Decision::Show(item.event, item.clip, item.previous);

        // The caller enters Show immediately. No state above this point
        // survives a failed proposal except the already scheduled deadline.
        self.life.rng_state = rng;
        let history = &mut self.life.intents;
        history.recent = [(i + 1) as u8, history.recent[0]];
        for (j, wait) in history.wait.iter_mut().enumerate() {
            *wait = if j == i || eligible[j] == 0 {
                0
            } else {
                wait.saturating_add(1)
            };
        }
        history.turn[i] = (history.turn[i] + 1) % 840;
        self.spend(intent.energy(), profile.mood);
        Some(decision)
    }
}
