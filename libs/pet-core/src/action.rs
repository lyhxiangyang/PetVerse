#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u32)]
pub(crate) enum Action {
    Stand = 1,
    Swat,
    Walk,
    Pat,
    Hold,
    Fall,
    Glide,
    Land,
    Look,
    StarPlay,
    Rest,
    Peek,
    Climb,
    Hang,
    Front,
    Loaf,
    Hover,
    Run,
    Pounce,
    Chase,
    HighFive,
    Wash,
    Yawn,
    Roll,
    Flutter,
    Sneeze,
}

#[derive(Clone, Copy)]
pub(crate) struct Clip {
    #[cfg(test)]
    pub id: &'static str,
    pub start: u32,
    pub count: u32,
    pub fps: u32,
}

impl Clip {
    const fn new(_id: &'static str, start: u32, count: u32, fps: u32) -> Self {
        Self {
            #[cfg(test)]
            id: _id,
            start,
            count,
            fps,
        }
    }
}

pub(crate) const CLIPS: [Clip; 26] = [
    Clip::new("idle.stand", 0, 4, 4),
    Clip::new("touch.swat", 4, 4, 10),
    Clip::new("walk.edge", 8, 10, 24),
    Clip::new("touch.pat", 18, 7, 24),
    Clip::new("drag.hold", 25, 5, 24),
    Clip::new("fall", 30, 4, 24),
    Clip::new("h.glide", 34, 8, 24),
    Clip::new("land", 42, 5, 24),
    Clip::new("idle.look", 47, 8, 8),
    Clip::new("h.starplay", 55, 8, 8),
    Clip::new("idle.rest", 63, 8, 4),
    Clip::new("edge.peek", 71, 8, 4),
    Clip::new("edge.climb", 79, 8, 12),
    Clip::new("edge.hang", 87, 8, 6),
    Clip::new("idle.front", 95, 8, 4),
    Clip::new("idle.loaf", 103, 8, 4),
    Clip::new("touch.hover", 111, 8, 8),
    Clip::new("run.edge", 119, 8, 24),
    Clip::new("h.pounce", 127, 8, 8),
    Clip::new("touch.chase", 135, 16, 24),
    Clip::new("touch.highfive", 151, 12, 12),
    Clip::new("idle.wash", 163, 12, 8),
    Clip::new("idle.yawn", 175, 12, 8),
    Clip::new("play.roll", 187, 12, 8),
    Clip::new("h.flutter", 199, 12, 12),
    Clip::new("h.sneeze", 211, 12, 12),
];

impl Action {
    pub fn cycle_ms(self) -> u64 {
        let clip = CLIPS[self as usize - 1];
        (1_000 * u64::from(clip.count)).div_ceil(u64::from(clip.fps))
    }

    pub fn next_tile_ms(self, age_ms: u64) -> u32 {
        let fps = u64::from(CLIPS[self as usize - 1].fps);
        let next = (age_ms * fps / 1_000 + 1) * 1_000;
        (next.div_ceil(fps) - age_ms) as u32
    }

    pub fn tile(self, age_ms: u64, reduced: bool) -> u32 {
        let clip = CLIPS[self as usize - 1];
        let beat = age_ms * u64::from(clip.fps) / 1_000;
        let offset = match (self, reduced) {
            (Self::Swat, true) => 2,
            (Self::Pat, true) => 3,
            (Self::Land, true) => 4,
            (Self::Glide, true) => 3,
            (Self::HighFive, true) => 5,
            (Self::Wash | Self::Yawn | Self::Roll | Self::Flutter | Self::Sneeze, true) => 6,
            (_, true) => 0,
            (Self::Pat, false) => {
                [0, 0, 1, 1, 2, 2, 3, 3, 3, 3, 4, 4, 5, 5, 6, 6, 6][beat.min(16) as usize]
            }
            (Self::Land, false) => [0, 1, 1, 2, 2, 3, 3, 4, 4][beat.min(8) as usize],
            (
                Self::Swat
                | Self::Look
                | Self::StarPlay
                | Self::Rest
                | Self::Hover
                | Self::Pounce
                | Self::Chase
                | Self::HighFive
                | Self::Wash
                | Self::Yawn
                | Self::Roll
                | Self::Flutter
                | Self::Sneeze,
                false,
            ) => beat.min(u64::from(clip.count - 1)) as u32,
            _ => (beat % u64::from(clip.count)) as u32,
        };
        clip.start + offset
    }
}

#[derive(Clone, Copy, Debug)]
pub(crate) enum HighFive {
    Offer,
    Hit,
}

impl HighFive {
    const HOLD_MS: u64 = 2_800;
    const HALF_MS: u64 = 500; // Six beats at 12 fps.
    const RAISED_MS: u64 = 417; // Start of beat six.
    const RETRACT_MS: u64 = Self::HALF_MS + Self::HOLD_MS;

    pub fn duration(self, reduced: bool) -> u64 {
        match self {
            Self::Hit => Self::HALF_MS,
            Self::Offer if reduced => Self::HOLD_MS,
            Self::Offer => Self::RETRACT_MS + Self::RAISED_MS,
        }
    }

    pub fn waiting(age: u64, reduced: bool) -> bool {
        if reduced {
            age < Self::HOLD_MS
        } else {
            (Self::RAISED_MS..Self::RETRACT_MS).contains(&age)
        }
    }

    pub fn frame(self, age: u64, reduced: bool) -> (u32, u32) {
        let action = Action::HighFive;
        if reduced {
            return (
                action.tile(0, true),
                (self.duration(true) - age).min(250) as u32,
            );
        }
        match self {
            Self::Hit => (
                action.tile(Self::HALF_MS + age, false),
                action.next_tile_ms(age),
            ),
            Self::Offer if age < Self::RAISED_MS => {
                (action.tile(age, false), action.next_tile_ms(age))
            }
            Self::Offer if age < Self::RETRACT_MS => (
                action.tile(0, true),
                (Self::RETRACT_MS - age).min(250) as u32,
            ),
            Self::Offer => {
                // Reverse only the approach, without replaying the held paw.
                let elapsed = age - Self::RETRACT_MS;
                let start = CLIPS[action as usize - 1].start;
                (
                    start + 4 - (elapsed * 12 / 1_000) as u32,
                    action.next_tile_ms(elapsed),
                )
            }
        }
    }
}
