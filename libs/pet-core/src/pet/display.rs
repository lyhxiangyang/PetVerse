//! Read-only visual sample and next wake-up for both C interfaces.
use super::{ATTACH_MS, Event, Invitation, LAND_TURN_MS, Mode, Pet};
use crate::{PvFrame, PvFrameEx, action::Clip, flags::*, physics::ClimbPhase};

/// A grip can sleep until release. Ordinary clips retain their own beat
/// boundaries even on the wall. Grouping applies only to an explicit binding.
fn climb_frame(clip: &Clip, age: u64, phase: ClimbPhase, explicit: bool) -> (u32, u32) {
    let moving = phase.hold_left == 0;
    let wake = if moving {
        (phase.slide_ms - phase.sliding).min(16)
    } else {
        phase.hold_left
    };
    let Some(n) = clip.step_frames.filter(|_| explicit) else {
        let (tile, delay) = clip.sample(age);
        return (tile, delay.min(wake as u32));
    };
    let base = (phase.step % (clip.frames.len() / n) as u64) as usize * n;
    if !moving {
        return (clip.frames[base], wake as u32);
    }
    let count = (n - 1) as u64;
    let beat = phase.sliding * count / phase.slide_ms;
    let end = ((beat + 1) * phase.slide_ms).div_ceil(count);
    (
        clip.frames[base + 1 + beat as usize],
        wake.min(end - phase.sliding) as u32,
    )
}

impl Pet {
    fn flags(&self) -> u32 {
        let mut flags = match self.mode {
            Mode::Still(Event::Stand) => IDLE | STANDING,
            Mode::Still(_) => IDLE,
            Mode::Held => HELD,
            Mode::Air(..) => AIRBORNE,
            Mode::Peek(_) | Mode::Climb(_) | Mode::Hang(_) => EDGE,
            Mode::Pat | Mode::PatReturn => PAT,
            Mode::Hover { .. } => HOVER_GREETING,
            Mode::HighFive(Invitation::Offer) => INVITING,
            _ => 0,
        };
        if self.hover_eligible() {
            flags |= HOVER_ELIGIBLE;
        }
        if self.pending.is_some() {
            flags |= HOVER_PENDING;
        }
        if self.accepting().is_some() {
            flags |= CAN_ACCEPT;
        }
        if self.tappable() {
            flags |= TAPPABLE;
        }
        if self.grounded() {
            if !self.chat && !self.pack.menu.is_empty() {
                flags |= CAN_PERFORM;
            }
            if self.has_motion(Event::Walk) {
                flags |= CAN_WALK;
            }
            if self.has_motion(Event::Run) {
                flags |= CAN_RUN;
            }
        }
        flags
    }

    pub fn display(&self) -> PvFrameEx {
        let prefs = self.profile.prefs;
        let age = self.now - self.since;
        let key = self.key(self.mode, age);
        let clip = &self.pack.clips[key];
        let mut flags = self.flags();
        let mut next = self
            .deadline()
            .min(self.hover_deadline())
            .saturating_sub(self.now);
        let mut clock = age;
        let mut still = prefs.reduced;
        match self.mode {
            Mode::Still(_) => {
                if self.autonomous() {
                    next = next.min(250);
                } else {
                    still = true;
                }
            }
            Mode::PatReturn => {
                still = true;
                next = next.min(42);
            }
            Mode::Air(f, _) => {
                next = next.min(16);
                let at = f.glide_at();
                if age >= at {
                    clock -= at;
                } else {
                    next = next.min(at - age);
                }
            }
            Mode::Land if prefs.reduced => next = next.min(42),
            Mode::Travel { .. } => next = next.min(16),
            Mode::Hang(_) if self.y > self.area.top && age < ATTACH_MS => {
                next = next.min(16).min(ATTACH_MS - age)
            }
            Mode::Peek(_) if self.x > self.area.left && self.x < self.end() && age < ATTACH_MS => {
                next = next.min(16).min(ATTACH_MS - age)
            }
            Mode::HighFive(phase) => {
                next = next.min(250);
                if phase == Invitation::Offer && !prefs.reduced {
                    if age < 417 {
                        next = next.min(417 - age);
                    } else if age < 3300 {
                        next = next.min(3300 - age);
                    }
                }
            }
            Mode::Show(..) if prefs.reduced => next = next.min(250),
            _ => (),
        }
        let mut join = false;
        let mut tile = clip.reduced;
        if !still {
            let (frame, delay) = if let Mode::Travel {
                action, gait, trip, ..
            } = self.mode
            {
                if self.now >= self.transition.end() {
                    let (t, d, index) = self.pack.steps(action).frame(gait, self.now, trip);
                    join = index.is_some();
                    (t, d)
                } else {
                    (tile, u32::MAX)
                }
            } else if let Mode::Climb(c) = self.mode {
                climb_frame(
                    clip,
                    age,
                    c.phase(age),
                    self.pack.binding(Event::Climb).is_some(),
                )
            } else {
                clip.sample(clock)
            };
            tile = frame;
            if delay != u32::MAX {
                next = next.min(u64::from(delay));
            }
        }
        if !prefs.reduced {
            if let Some((index, delay)) = self.transition.sample(self.now) {
                tile = self.pack.path.tiles[index];
                join = true;
                next = next.min(u64::from(delay));
            } else if matches!(self.mode, Mode::Land)
                && age < LAND_TURN_MS
                && self.transition.end() > 0
            {
                next = next.min(LAND_TURN_MS - age);
            }
        }
        if join {
            flags |= TRANSITION;
        }
        let left = (join || clip.mirror) && self.left != self.pack.left;
        let next_ms = if next == u64::MAX - self.now {
            0
        } else {
            next.clamp(1, u32::MAX as u64) as u32
        };
        let zone_set = if join || matches!(self.mode, Mode::HighFive(_)) {
            0
        } else {
            clip.zones
        };
        let mut frame = PvFrameEx {
            base: PvFrame {
                x: self.x,
                y: self.y,
                size: self.size(),
                action: clip.code,
                tile,
                facing_left: left.into(),
                next_ms,
                mood: self.profile.mood,
                adopted: 1,
                paused: prefs.paused.into(),
                reduced: prefs.reduced.into(),
            },
            physical: self.pack.cells[tile as usize],
            clip: key as u32,
            flags,
            zone_set,
        };
        if self.silent {
            frame.base.next_ms = 0;
            frame.flags = 0;
            frame.zone_set = 0;
        }
        frame
    }

    #[cfg(test)]
    pub fn frame(&self) -> PvFrame {
        self.display().base
    }
}
