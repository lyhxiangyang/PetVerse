//! Framework events and a compiled frame sequence. A clip index is local to
//! one immutable pack. Neither event ordinals nor clip indices are ABI codes.

pub(crate) type Key = usize;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Event {
    Front,
    Loaf,
    Stand,
    Walk,
    Run,
    Hold,
    Fall,
    Rise,
    Glide,
    Land,
    Peek,
    Climb,
    Hang,
    Pat,
    Face,
    Belly,
    Wing,
    Paw,
    Hover,
    Offer,
    Hit,
}

impl Event {
    pub const COUNT: usize = Self::Hit as usize + 1;
    pub fn parse(s: &str) -> Option<Self> {
        Some(match s {
            "pose.sit" => Self::Front,
            "pose.loaf" => Self::Loaf,
            "pose.stand" => Self::Stand,
            "travel.walk" => Self::Walk,
            "travel.run" => Self::Run,
            "drag.hold" => Self::Hold,
            "air.fall" => Self::Fall,
            "air.rise" => Self::Rise,
            "air.glide" => Self::Glide,
            "land" => Self::Land,
            "edge.peek" => Self::Peek,
            "edge.climb" => Self::Climb,
            "edge.hang" => Self::Hang,
            "touch.pat" => Self::Pat,
            "touch.face" => Self::Face,
            "touch.belly" => Self::Belly,
            "touch.wing" => Self::Wing,
            "touch.paw" => Self::Paw,
            "hover.greet" => Self::Hover,
            "invite.offer" => Self::Offer,
            "invite.hit" => Self::Hit,
            _ => return None,
        })
    }
}

#[derive(Debug, Clone, Copy)]
pub(crate) struct Join {
    pub limit: usize,
    pub fps: u64,
}

#[derive(Debug)]
pub(crate) enum Timing {
    Rate(u64),
    Ends(Vec<u64>),
}

#[derive(Debug)]
pub(crate) struct Clip {
    pub id: String,
    pub code: u32,
    pub frames: Vec<u32>,
    pub timing: Timing,
    pub duration: u64,
    pub looping: bool,
    pub reduced: u32,
    pub mirror: bool,
    pub zones: u32,
    pub pose: usize,
    pub auto_join: Option<Join>,
    pub manual_join: Option<Join>,
    pub gait: Option<Stride>,
    pub step_frames: Option<usize>,
}

/// The phase to start on for each possible final beat, and the first
/// supported beat at or after a given beat if a ledge suddenly shortens.
#[derive(Debug)]
pub(crate) struct Stride {
    pub fps: u64,
    pub phases: Vec<usize>,
    pub planted: Vec<usize>,
}

impl Clip {
    /// FPS loops do not round the length of a cycle. That would drift by
    /// one beat every few seconds at 24 fps. Explicit times use half-open
    /// intervals. The owner of the mode decides when to leave a held frame.
    pub fn beat(&self, age: u64) -> (usize, u32) {
        if !self.looping && age >= self.duration {
            return (self.frames.len() - 1, u32::MAX);
        }
        match &self.timing {
            Timing::Rate(fps) => {
                let ticks = age % 1000 * fps;
                let beat = age / 1000 * fps + ticks / 1000;
                let delay = (1000 - ticks % 1000).div_ceil(*fps);
                ((beat % self.frames.len() as u64) as usize, delay as u32)
            }
            Timing::Ends(ends) => {
                let t = age % self.duration;
                let i = ends.partition_point(|&end| end <= t);
                (i, (ends[i] - t) as u32)
            }
        }
    }

    pub fn sample(&self, age: u64) -> (u32, u32) {
        let (i, next) = self.beat(age);
        (self.frames[i], next)
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Invitation {
    Offer,
    Hit,
}

impl Invitation {
    pub fn duration(self, reduced: bool) -> u64 {
        match self {
            Self::Hit => 500,
            Self::Offer if reduced => 2800,
            Self::Offer => 3717,
        }
    }

    pub fn waiting(age: u64, reduced: bool) -> bool {
        if reduced {
            age < 2800
        } else {
            (417..3300).contains(&age)
        }
    }
}
