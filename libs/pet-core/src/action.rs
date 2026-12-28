#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u32)]
pub(crate) enum Action {
    Stand = 1,
    Sit,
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

pub(crate) const CLIPS: [Clip; 20] = [
    Clip::new("idle.stand", 0, 4, 4),
    Clip::new("idle.sit", 4, 4, 4),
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
            (Self::Pat, true) => 3,
            (Self::Land, true) => 4,
            (Self::Glide, true) => 3,
            (_, true) => 0,
            (Self::Pat, false) => {
                [0, 0, 1, 1, 2, 2, 3, 3, 3, 3, 4, 4, 5, 5, 6, 6, 6][beat.min(16) as usize]
            }
            (Self::Land, false) => [0, 1, 1, 2, 2, 3, 3, 4, 4][beat.min(8) as usize],
            (
                Self::Look | Self::StarPlay | Self::Rest | Self::Hover | Self::Pounce | Self::Chase,
                false,
            ) => beat.min(u64::from(clip.count - 1)) as u32,
            _ => (beat % u64::from(clip.count)) as u32,
        };
        clip.start + offset
    }
}
