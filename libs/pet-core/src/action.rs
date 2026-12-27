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

pub(crate) const CLIPS: [Clip; 8] = [
    Clip::new("idle.stand", 0, 4, 4),
    Clip::new("idle.sit", 4, 4, 4),
    Clip::new("walk.edge", 8, 10, 24),
    Clip::new("touch.pat", 18, 7, 24),
    Clip::new("drag.hold", 25, 5, 24),
    Clip::new("fall", 30, 4, 24),
    Clip::new("h.glide", 34, 8, 24),
    Clip::new("land", 42, 5, 24),
];

impl Action {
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
            _ => (beat % u64::from(clip.count)) as u32,
        };
        clip.start + offset
    }
}
