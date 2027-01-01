//! Input eligibility, visit lifetime and source-specific authority.
use super::{
    DWELL_MS, Event, GREET_MS, HOVER_COOLDOWN_MS, INVITE_COOLDOWN_MS, Invitation, Mode, Origin,
    PendingHover, Pet,
};
use crate::action::{Commit, Fx, OfferTiming, RewardKind};
use crate::pack::{MenuTarget, Touch};

impl Pet {
    pub(crate) fn press_frame(&self, displayed: &crate::PvFrameEx) -> Option<crate::PvFrameEx> {
        let current = self.display();
        if self.matches_press(current, displayed) {
            return Some(current);
        }
        // Focus can leave the bubble panel just before the pet receives
        // its press. Never hit-test that last overlay using the base zones.
        self.dismissed_bubble
            .filter(|last| last.input_stamp == self.input_stamp && last.matches_press(displayed))
    }

    pub(crate) fn consume_press_frame(&mut self) {
        self.clear_withdrawn();
        self.dismissed_bubble = None;
    }

    /// Explicit interruptions invalidate pending input. Normal animation
    /// boundaries and body leave preserve a previously displayed press.
    pub fn interrupt(&mut self) {
        self.finish_desktop();
        self.end_companion();
        self.reset_chain();
        self.cancel_survey();
        self.interrupt_ledge();
        self.cancel_play();
        self.renew_stamp();
        self.cue = None;
        self.pending = None;
        self.cancel_reunion();
    }

    pub(super) fn hover_eligible(&self) -> bool {
        self.autonomous()
            && !self.desktop.busy()
            && !self.desktop.quiet_input()
            && !self.chain.active()
            && !self.companion.active()
            && self.panel.is_none()
            && (self.has_motion(Event::Hover) || self.pack.offer.is_some() || self.can_roam())
            && matches!(
                self.mode,
                Mode::Still(_)
                    | Mode::Prepare(_)
                    | Mode::Show(_, _, Origin::Auto { .. } | Origin::Reunion)
                    | Mode::Travel { manual: false, .. }
            )
    }

    pub fn hover(&mut self, inside: bool) {
        if inside == self.hovering || self.panel.is_some() || self.chain.active() {
            return;
        }
        // Crossing a visible body is only a candidate. A confirmed
        // dwell in greet(), or an actual press, can interrupt a reunion.
        if inside {
            self.pause_scene();
            self.cancel_survey();
            self.cancel_ride();
        }
        self.hovering = inside;
        if !inside {
            self.pending = None;
            if let Mode::Hover { invite } = &mut self.mode {
                *invite = false;
            }
        } else if self.hover_eligible() && self.now >= self.hover_after {
            let invite = self.now >= self.invite_after && self.pack.offer.is_some();
            if invite || self.has_motion(Event::Hover) {
                self.pending = Some(PendingHover {
                    entered: self.now,
                    invite,
                });
            }
        }
    }

    pub(super) fn hover_deadline(&self) -> u64 {
        self.pending.map_or(u64::MAX, |p| {
            let wait = if self.has_motion(Event::Hover) {
                DWELL_MS
            } else {
                DWELL_MS + GREET_MS
            };
            p.entered + wait
        })
    }

    pub(super) fn greet(&mut self) {
        let Some(p) = self.pending.take() else { return };
        if self.hover_eligible() && self.hovering {
            self.reunion_at = None;
            if self.has_motion(Event::Hover) {
                self.hover_after = p.entered + HOVER_COOLDOWN_MS;
                self.set_mode(Mode::Hover { invite: p.invite });
            } else if p.invite {
                self.invite(true);
            }
        }
    }

    pub(super) fn offer_timing(&self) -> OfferTiming {
        self.pack
            .offer
            .expect("validated offer and hit")
            .playback(self.profile.prefs.reduced)
    }

    pub fn accepting(&self) -> Option<u64> {
        if self.silent || !matches!(self.mode, Mode::HighFive(Invitation::Offer)) {
            return None;
        }
        let timing = self.offer_timing();
        (timing.open..timing.close)
            .contains(&(self.now - self.since))
            .then_some(self.since)
    }

    pub(super) fn invite(&mut self, from_hover: bool) {
        self.desktop.hover_offer = from_hover;
        self.invite_after = self.now + INVITE_COOLDOWN_MS;
        self.set_mode(Mode::HighFive(Invitation::Offer));
    }

    pub(super) fn grounded(&self) -> bool {
        !self.silent
            && !self.desktop.hidden
            && !matches!(
                self.mode,
                Mode::Held
                    | Mode::Air(..)
                    | Mode::Roam(..)
                    | Mode::Cross(_)
                    | Mode::Peek(_)
                    | Mode::Climb(_)
                    | Mode::Hang(_)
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
            MenuTarget::Invite => self.invite(false),
            MenuTarget::Clip(key) => self.set_mode(Mode::Show(Event::Manual, key, Origin::Manual)),
        }
        true
    }

    pub(super) fn show(&mut self, event: Event, origin: Origin) -> bool {
        let Some(binding) = self.pack.binding(event) else {
            return false;
        };
        self.set_mode(Mode::Show(event, binding.clip, origin));
        true
    }

    pub fn reply(&mut self, event: Event) {
        if !self.grounded()
            || !matches!(
                event,
                Event::ChatGreet | Event::ChatAffection | Event::ChatJoke
            )
        {
            return;
        }
        if self.has_motion(event) {
            self.interrupt();
            self.show(event, Origin::Reply);
        } else if matches!(self.mode, Mode::Show(Event::ChatOpen, ..)) {
            self.rest();
        }
    }

    /// A ticket records the original semantic response, never a request to
    /// re-hit-test the current pixels or upgrade a pending tap to an offer.
    #[cfg(test)]
    pub fn commit(&mut self, touch: Touch) -> Option<Commit> {
        self.commit_ticket(touch, 0)
    }

    pub fn commit_ticket(&mut self, touch: Touch, token: u64) -> Option<Commit> {
        let claim = self.chain.take(token);
        if !self.tappable() {
            return None;
        }
        let (mode, effect, reward) = match touch {
            Touch::Accept(id) if self.accepting() == Some(id) => {
                self.interrupt();
                (Mode::HighFive(Invitation::Hit), Fx::None, RewardKind::Play)
            }
            Touch::Pat(b) if self.pack.binding(Event::Pat) == Some(b) => {
                (Mode::Pat, b.fx, RewardKind::Affection)
            }
            Touch::Part(part, b) if !self.chat && !matches!(self.mode, Mode::HighFive(_)) => {
                let (event, clip) = match claim {
                    Some((rule, true)) if rule.to == part => {
                        (rule.event, self.pack.binding(rule.event)?.clip)
                    }
                    _ => (Event::Part, b.clip),
                };
                (
                    Mode::Show(event, clip, Origin::Touch),
                    b.fx,
                    RewardKind::Affection,
                )
            }
            _ => return None,
        };
        self.cancel_survey();
        self.reunion_at = None;
        self.pending = None;
        self.set_mode(mode);
        if let (Some((rule, false)), Touch::Part(part, _)) = (claim, touch) {
            if rule.from == part {
                self.hovering = false;
                self.chain.start(rule);
            }
        }
        Some(Commit {
            effect,
            reward: Some(reward),
        })
    }

    #[cfg(test)]
    pub fn pat(&mut self) -> bool {
        let touch = self
            .accepting()
            .map(Touch::Accept)
            .or_else(|| self.pack.touch(0, false, 0., 0.));
        touch.and_then(|t| self.commit(t)).is_some()
    }

    pub(super) fn has_motion(&self, event: Event) -> bool {
        self.pack.binding(event).is_some()
    }

    pub fn gesture(&mut self, action: Event) -> bool {
        if !self.grounded() {
            return false;
        }
        match action {
            Event::Pat if self.has_motion(action) => {
                self.interrupt();
                self.set_mode(Mode::Pat);
            }
            Event::Front | Event::Stand if self.has_motion(action) => {
                self.interrupt();
                self.routine.rest(self.now);
                self.routine.set_pose(action, self.now, self.profile.habit);
                self.set_mode(Mode::Still(action));
            }
            Event::Walk | Event::Run if self.has_motion(action) && self.has_room() => {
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
