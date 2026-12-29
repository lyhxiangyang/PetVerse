//! Transitions preserve the path index, not the artwork. Distinct positions
//! along a path can display the very same logical or physical tile.
use crate::action::{Clip, Event, Join};
use crate::pack::{Pack, Path};
use crate::physics::Trip;

#[derive(Clone, Copy, Default)]
pub(crate) struct Transition {
    indices: [usize; 4],
    len: u64,
    fps: u64,
    start: u64,
}
impl Path {
    fn at(&self, from: usize, to: usize) -> usize {
        self.boundary
            .iter()
            .find(|&&(a, b, _)| a == from && b == to)
            .map_or(self.poses[from], |t| t.2)
    }

    pub fn join(
        &self,
        from: usize,
        to: usize,
        current: Option<(usize, u32)>,
        now: u64,
        Join { limit, fps }: Join,
    ) -> Transition {
        if self.tiles.is_empty() {
            return Transition::default();
        }
        let mut start = now;
        let mut first = self.at(from, to);
        let end = self.at(to, from);
        if let Some((index, remaining)) = current {
            first = index + usize::from(index >= end);
            start = now.saturating_sub(1000u64.div_ceil(fps).saturating_sub(u64::from(remaining)));
        }
        let count = first.abs_diff(end);
        let len = count.min(limit);
        let cut = self.cuts.iter().find(|c| {
            current.is_none()
                && c.indices.len() == len
                && ((c.from, c.to) == (from, to) || (c.from, c.to) == (to, from))
        });
        let mut indices = [0; 4];
        for (i, pos) in indices.iter_mut().enumerate().take(len) {
            if let Some(c) = cut {
                *pos = c.indices[if from == c.from { i } else { len - i - 1 }];
            } else {
                let offset = if current.is_some() && i == 0 {
                    0
                } else {
                    ((i + 1) * (count + 1) + len / 2) / (len + 1) - 1
                };
                *pos = if first < end {
                    first + offset
                } else {
                    first - offset - 1
                };
            }
        }
        Transition {
            indices,
            len: len as u64,
            start,
            fps,
        }
    }
}

impl Transition {
    pub fn end(self) -> u64 {
        self.start + (self.len * 1000).div_ceil(self.fps.max(1))
    }
    pub fn sample(self, now: u64) -> Option<(usize, u32)> {
        let age = now.checked_sub(self.start)?;
        if now >= self.end() {
            return None;
        }
        let beat = age * self.fps / 1000;
        Some((
            self.indices[beat as usize],
            (((beat + 1) * 1000).div_ceil(self.fps) - age) as u32,
        ))
    }
}

#[derive(Clone, Copy, Debug)]
pub(crate) struct Gait {
    start: u64,
    phase: usize,
    lead_ms: u64,
}

#[derive(Clone, Copy)]
pub(crate) struct Steps<'a> {
    tick: u64,
    path: &'a Path,
    clip: &'a Clip,
}

impl Pack {
    pub fn steps(&self, event: Event) -> Steps<'_> {
        Steps {
            tick: if event == Event::Run { 16 } else { 21 },
            path: &self.path,
            clip: &self.clips[self.binding(event).expect("authorized trip").clip],
        }
    }
}

impl Gait {
    pub fn cancel_entry(&mut self, now: u64) {
        self.start = self.start.min(now);
    }
}
impl Steps<'_> {
    pub fn turn_ms(self) -> u64 {
        self.tick * self.path.turn.len() as u64
    }

    pub fn begin(self, start: u64, trip: Trip) -> Gait {
        let end = trip
            .turn_at()
            .map_or(trip.until, |pivot| pivot.saturating_sub(self.turn_ms()));
        self.leg(start, end)
    }

    pub fn after_turn(self, now: u64, trip: Trip) -> Gait {
        self.begin(now + self.turn_ms(), trip)
    }

    fn leg(self, start: u64, end: u64) -> Gait {
        let mut leg = Gait {
            start,
            phase: 0,
            lead_ms: 0,
        };
        if let Some(g) = self.clip.gait.as_ref().filter(|_| end > start) {
            let duration = end - start;
            let last = (duration - 1) * g.fps / 1000;
            leg.phase = g.phases[last as usize % g.phases.len()];
            // Borrow at most 8 ms so even a 20 Hz client can see contact.
            let planted = (last.saturating_sub(1) * 1000).div_ceil(g.fps);
            leg.lead_ms = (planted + 50).saturating_sub(duration).min(8);
        }
        leg
    }

    pub fn current(self, leg: Gait, now: u64, trip: Trip) -> Gait {
        if let Some(pivot) = trip.turn_at().filter(|&p| now >= p) {
            self.leg(pivot + self.turn_ms(), trip.until)
        } else {
            leg
        }
    }

    pub fn frame(self, leg: Gait, now: u64, trip: Trip) -> (u32, u32, Option<usize>) {
        let leg = self.current(leg, now, trip);
        let mut end = trip.until;
        if let Some(pivot) = trip.turn_at().filter(|&p| now < p) {
            if pivot - now <= self.turn_ms() {
                return self.turn(pivot - now, true);
            }
            end = pivot - self.turn_ms();
        }
        if now < leg.start && !self.path.turn.is_empty() {
            let (tile, delay, index) = self.turn(leg.start - now, false);
            return (tile, delay.min((end - now) as u32), index);
        }
        let age = now.saturating_sub(leg.start) + leg.lead_ms;
        let (beat, next) = self.clip.beat(age);
        let mut offset = (beat + leg.phase) % self.clip.frames.len();
        if let Some(g) = &self.clip.gait {
            if end - now <= u64::from(next) {
                offset = g.planted[offset];
            }
        }
        (
            self.clip.frames[offset],
            next.min(16).min((end - now) as u32),
            None,
        )
    }

    fn turn(self, remaining: u64, entering: bool) -> (u32, u32, Option<usize>) {
        let n = self.path.turn.len();
        let i = (((remaining - 1) / self.tick) as usize).min(n - 1);
        let index = self.path.turn[if entering { n - i - 1 } else { i }];
        (
            self.path.tiles[index],
            (1 + (remaining - 1) % self.tick).min(16) as u32,
            Some(index),
        )
    }
}
