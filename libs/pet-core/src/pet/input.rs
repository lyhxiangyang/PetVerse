//! Input eligibility, visit lifetime and source-specific authority.
use super::{
    DWELL_MS, Event, HOVER_COOLDOWN_MS, INVITE_COOLDOWN_MS, Invitation, Mode, Origin, PendingHover,
    Pet,
};
use crate::pack::{MenuTarget, ReplyMotion, Touch};

impl Pet {
    /// Explicit interruptions invalidate pending input. Normal animation
    /// boundaries and body leave preserve a previously displayed press.
    pub fn interrupt(&mut self) {
        self.revision = self.revision.wrapping_add(1);
        self.pending = None;
        self.cancel_reunion();
    }

    pub(super) fn hover_eligible(&self) -> bool {
        self.autonomous()
            && (self.pack.binding(Event::Hover).is_some()
                || self.pack.binding(Event::Offer).is_some())
            && matches!(
                self.mode,
                Mode::Still(_)
                    | Mode::Show(_, Origin::Auto { .. } | Origin::Reunion)
                    | Mode::Travel { manual: false, .. }
            )
    }

    pub fn hover(&mut self, inside: bool) {
        if inside == self.hovering {
            return;
        }
        // Crossing a visible body is only a candidate. A confirmed
        // dwell in greet(), or an actual press, can interrupt a reunion.
        self.hovering = inside;
        if !inside {
            self.pending = None;
            if let Mode::Hover { invite } = &mut self.mode {
                *invite = false;
            }
        } else if self.hover_eligible() && self.now >= self.hover_after {
            let invite = self.now >= self.invite_after && self.pack.binding(Event::Offer).is_some();
            if invite || self.pack.binding(Event::Hover).is_some() {
                self.pending = Some(PendingHover {
                    entered: self.now,
                    invite,
                });
            }
        }
    }

    pub(super) fn hover_deadline(&self) -> u64 {
        self.pending.map_or(u64::MAX, |p| p.entered + DWELL_MS)
    }

    pub(super) fn greet(&mut self) {
        let Some(p) = self.pending.take() else { return };
        if self.hover_eligible() && self.hovering {
            self.reunion_at = None;
            self.hover_after = p.entered + HOVER_COOLDOWN_MS;
            self.set_mode(Mode::Hover { invite: p.invite });
        }
    }

    pub fn accepting(&self) -> Option<u64> {
        (matches!(self.mode, Mode::HighFive(Invitation::Offer))
            && Invitation::waiting(self.now - self.since, self.profile.prefs.reduced))
        .then_some(self.since)
    }

    pub(super) fn invite(&mut self) {
        self.invite_after = self.now + INVITE_COOLDOWN_MS;
        self.set_mode(Mode::HighFive(Invitation::Offer));
    }

    pub(super) fn grounded(&self) -> bool {
        !self.silent
            && !matches!(
                self.mode,
                Mode::Held | Mode::Air(..) | Mode::Peek(_) | Mode::Climb(_) | Mode::Hang(_)
            )
    }

    pub(super) fn tappable(&self) -> bool {
        self.grounded() && !matches!(self.mode, Mode::HighFive(Invitation::Hit))
    }

    pub fn perform(&mut self, index: usize) -> bool {
        let Some(item) = self.pack.menu.get(index) else {
            return false;
        };
        if self.chat || !self.grounded() {
            return false;
        }
        let target = item.target;
        self.interrupt();
        match target {
            MenuTarget::Invite => self.invite(),
            MenuTarget::Clip(key) => self.set_mode(Mode::Show(key, Origin::Manual)),
        }
        true
    }

    pub fn legacy(&mut self, event: u32) -> bool {
        self.pack
            .menu
            .iter()
            .position(|m| m.legacy == Some(event))
            .is_some_and(|i| self.perform(i))
    }

    pub fn reply(&mut self, motion: ReplyMotion) {
        if !self.grounded() {
            return;
        }
        match motion {
            ReplyMotion::Clip(k) => {
                self.interrupt();
                self.set_mode(Mode::Show(k, Origin::Reply));
            }
            ReplyMotion::Pat => {
                self.gesture(Event::Pat);
            }
            ReplyMotion::Sit => {
                self.gesture(Event::Front);
            }
        }
    }

    /// Returns whether to display an ordinary pat effect. Only the caller
    /// which accepts a direct press may issue a reward.
    pub fn commit(&mut self, touch: Touch) -> Option<bool> {
        if !self.tappable() {
            return None;
        }
        self.reunion_at = None;
        match touch {
            Touch::Accept(id) => {
                if self.accepting() != Some(id) {
                    return None;
                }
                self.interrupt();
                self.set_mode(Mode::HighFive(Invitation::Hit));
                Some(false)
            }
            Touch::Region(_) if matches!(self.mode, Mode::HighFive(_)) => None,
            Touch::Region(Some(key)) if !self.chat => {
                self.pending = None;
                self.set_mode(Mode::Show(key, Origin::Touch));
                Some(false)
            }
            _ => {
                self.pending = None;
                self.set_mode(Mode::Pat);
                Some(true)
            }
        }
    }

    pub fn pat(&mut self) -> bool {
        self.commit(self.accepting().map_or(Touch::Pat, Touch::Accept))
            .is_some()
    }

    pub fn touch(&mut self, region: Event) -> bool {
        self.commit(Touch::Region(self.pack.binding(region)))
            .is_some()
    }

    pub(super) fn has_motion(&self, event: Event) -> bool {
        self.pack.binding(event).is_some()
            || (event == Event::Run && self.pack.binding(Event::Walk).is_some())
    }

    pub fn gesture(&mut self, action: Event) -> bool {
        if !self.grounded() {
            return false;
        }
        match action {
            Event::Pat => {
                self.interrupt();
                self.set_mode(Mode::Pat);
            }
            Event::Front | Event::Stand => {
                self.interrupt();
                let pose = if self.pack.binding(action).is_some() {
                    action
                } else {
                    Event::Front
                };
                self.routine.rest(self.now);
                self.routine.set_pose(pose, self.now, self.profile.habit);
                self.set_mode(Mode::Still(pose));
            }
            Event::Walk | Event::Run if self.has_motion(action) => {
                self.interrupt();
                self.start_trip(action, true);
            }
            _ => return false,
        }
        true
    }

    pub fn reward_due(&self) -> bool {
        self.now >= self.reward_after
    }
}
