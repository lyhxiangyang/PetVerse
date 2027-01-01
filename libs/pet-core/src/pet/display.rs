//! Read-only frame sampling. Eligibility follows the mode even during a cue.
use super::{ATTACH_MS, Event, Invitation, LAND_TURN_MS, Mode, Pet};
use crate::{
    PvFrame, PvFrameEx,
    action::{Capability, Clip},
    flags::*,
    physics::ClimbPhase,
};

/// A grip can sleep until release. Ordinary clips retain their own beat
/// boundaries even on the wall. Entering Climb already requires a binding.
fn climb_frame(clip: &Clip, age: u64, phase: ClimbPhase) -> (u32, u32) {
    let moving = phase.hold_left == 0;
    let wake = if moving {
        (phase.slide_ms - phase.sliding).min(16)
    } else {
        phase.hold_left
    };
    let Some(n) = clip.step_frames else {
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
    fn flags(&self, zones: u32) -> u32 {
        let mut flags = match self.mode {
            Mode::Still(Event::Stand) => IDLE | STANDING,
            Mode::Still(_) => IDLE,
            Mode::Held => HELD,
            Mode::Air(..) => AIRBORNE,
            Mode::Cross(_) => AIRBORNE | CROSS_AIR,
            Mode::Roam(..) => AIRBORNE | ROAM_AIR,
            Mode::Peek(_) | Mode::Climb(_) | Mode::Hang(_) => EDGE,
            Mode::Pat | Mode::PatReturn => PAT,
            Mode::Hover { .. } => HOVER_GREETING,
            Mode::HighFive(Invitation::Offer) => INVITING,
            _ => 0,
        };
        if self.ledge_due() {
            flags |= LEDGE_DUE;
        }
        if self.roam.requested() {
            flags |= SCENE_DUE;
        }
        if self.hover_eligible() {
            flags |= HOVER_ELIGIBLE;
        }
        if self.pending.is_some() {
            flags |= HOVER_PENDING;
        }
        if self.tappable() && self.input_stamp != 0 {
            if self.accepting().is_some() {
                flags |= CAN_ACCEPT | TAPPABLE;
            } else if self.has_motion(Event::Pat) {
                flags |= CAN_PAT | TAPPABLE;
            } else if zones != 0
                && !self.chat
                && matches!(
                    self.pack.capability(Event::Part),
                    Capability::Direct | Capability::Default
                )
            {
                flags |= TAPPABLE;
            }
        }
        if self.grounded() {
            if !self.chat && !self.pack.menu.is_empty() {
                flags |= CAN_PERFORM;
            }
            flags |= CAN_SIT;
            if self.has_motion(Event::Stand) {
                flags |= CAN_STAND;
            }
            if self.has_room() && self.has_motion(Event::Walk) {
                flags |= CAN_WALK;
            }
            if self.has_room() && self.has_motion(Event::Run) {
                flags |= CAN_RUN;
            }
        }
        flags
    }

    pub fn display(&self) -> PvFrameEx {
        let prefs = self.profile.prefs;
        let age = self.now - self.since;
        let scene = self.ledge_frame();
        let outcome = self.bubble_cue();
        let cue = outcome
            .or_else(|| self.companion.cue(self.now))
            .or_else(|| self.desktop.cue())
            .or(self.cue)
            .or_else(|| self.play_cue())
            .or_else(|| scene.map(|(cue, _)| cue));
        let (event, key) = match cue {
            Some(cue) => (
                cue.event,
                self.desktop
                    .clip()
                    .unwrap_or_else(|| self.pack.key(cue.event)),
            ),
            None => (Self::event(self.mode, age), self.key(self.mode, age)),
        };
        let clip = &self.pack.clips[key];
        let borrowed = matches!(self.mode, Mode::Held | Mode::Air(..) | Mode::Land(_))
            && !self.has_motion(event);
        let mut next = self
            .deadline()
            .min(self.roam_deadline())
            .min(self.hover_deadline())
            .min(self.reaction_at())
            .min(self.play_deadline())
            .min(self.growth_deadline())
            .min(self.ledge_deadline())
            .min(self.chain.deadline())
            .min(self.companion.wake(self.now))
            .saturating_sub(self.now);
        if self.desktop.walking() {
            next = next.min(16);
        }
        let mut clock = age;
        let mut still = prefs.reduced || (borrowed && key == self.pack.base());
        match self.mode {
            Mode::Still(_) if !self.autonomous() || self.panel.is_some() => still = true,
            Mode::PatReturn => {
                still = true;
                next = next.min(42);
            }
            Mode::Roam(route, _) => {
                next = next.min(16);
                let apex = route.apex_ms();
                if age < apex {
                    next = next.min(apex - age);
                } else {
                    clock -= apex;
                }
            }
            Mode::Air(f, ..) => {
                next = next.min(16);
                let at = f.glide_at();
                if age >= at {
                    clock -= at;
                } else {
                    if age >= f.apex_ms() {
                        clock -= f.apex_ms();
                    }
                    next = next.min(at - age);
                }
            }
            Mode::Land(_) if prefs.reduced => next = next.min(42),
            Mode::Cross(_) | Mode::Travel { .. } => next = next.min(16),
            Mode::Hang(_) if self.y > self.area.top && age < ATTACH_MS => {
                next = next.min(16).min(ATTACH_MS - age)
            }
            Mode::Peek(_) if self.x > self.area.left && self.x < self.end() && age < ATTACH_MS => {
                next = next.min(16).min(ATTACH_MS - age)
            }
            Mode::HighFive(phase) => {
                next = next.min(250);
                if phase == Invitation::Offer {
                    let timing = self.offer_timing();
                    if age < timing.open {
                        next = next.min(timing.open - age);
                    } else if age < timing.close {
                        next = next.min(timing.close - age);
                    }
                }
            }
            Mode::Show(..) if prefs.reduced => next = next.min(250),
            _ => (),
        }
        let mut join = false;
        let mut tile = clip.reduced;
        // Reduced bubble outcomes keep their event and full duration, but
        // display only the representative tile with no beat wake-ups.
        if let Some(cue) = cue.filter(|_| outcome.is_none() || !prefs.reduced) {
            let (index, delay) = clip.beat(self.now - cue.start);
            tile = clip.frames[index];
            next = next.min(cue.end - self.now);
            if index + 1 < clip.frames.len() || clip.looping {
                next = next.min(u64::from(delay));
            }
        } else if !still {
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
                climb_frame(clip, age, c.phase(age))
            } else if clip.frames.iter().all(|t| *t == clip.frames[0]) {
                (clip.frames[0], u32::MAX)
            } else {
                clip.sample(clock)
            };
            tile = frame;
            if delay != u32::MAX {
                next = next.min(u64::from(delay));
            }
        }
        if !prefs.reduced && cue.is_none() {
            if let Some((index, delay)) = self.transition.sample(self.now) {
                tile = self.pack.path.tiles[index];
                join = true;
                next = next.min(u64::from(delay));
            } else if matches!(self.mode, Mode::Land(_))
                && age < LAND_TURN_MS
                && self.transition.end() > 0
            {
                next = next.min(LAND_TURN_MS - age);
            }
        }
        let facing = scene.map_or(self.left, |(_, left)| left);
        let left = (join || clip.mirror) && self.ride.facing(facing) != self.pack.left;
        let next_ms = if next == u64::MAX - self.now {
            0
        } else {
            next.clamp(1, u32::MAX as u64) as u32
        };
        let zone_set =
            if join || borrowed || cue.is_some() || matches!(self.mode, Mode::HighFive(_)) {
                0
            } else {
                clip.zones
            };
        let mut flags = self.flags(zone_set);
        if join {
            flags |= TRANSITION;
        }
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
            event: event.code(),
            reserved: 0,
            input_stamp: self.input_stamp,
        };
        if self.desktop.hidden {
            frame.flags = 0;
            frame.zone_set = 0;
        }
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
