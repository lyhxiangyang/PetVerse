use super::{Event, Mode, Origin, Pet};
use crate::routine::RESTING;

impl Pet {
    // These conditions change via a host event. Don't set an extra timer
    // or ask for an observation while waiting on a press, drag or hover.
    pub fn speech_blocked(&self) -> bool {
        !self.area.valid()
            || self.desktop.busy()
            || self.desktop.quiet_input()
            || self.silent
            || self.profile.prefs.paused
            || self.chain.active()
            || self.companion.active()
            || self.chat
            || self.panel.is_some()
            || self.hovering
            || self.roam.surveying()
            || self.ledge_busy()
            || matches!(self.mode, Mode::Held)
    }

    // Reduced motion still allows a stationary conversation. A supported
    // window and the desktop floor are both valid, a fall is never valid.
    pub fn speech_pose(&self) -> Option<Event> {
        match self.mode {
            Mode::Still(pose)
                if self.speech_ready()
                    && self.pending.is_none()
                    && self.cue.is_none()
                    && self.ride.cue().is_none()
                    && self.current_transition().is_none()
                    && self.routine.life.mind != RESTING =>
            {
                Some(pose)
            }
            _ => None,
        }
    }

    pub fn speech_ready(&self) -> bool {
        !self.speech_blocked() && self.reunion_at.is_none() && self.now >= self.routine.quiet_until
    }

    pub fn reading_answer(&self) -> bool {
        self.speech_ready()
            && matches!(
                self.mode,
                Mode::Show(_, _, Origin::Proactive) | Mode::Still(_)
            )
    }

    // A pending paint owns priority over a new Companion performance.
    // Unlike a visible message it never freezes ordinary motion or life.
    pub fn prepare_speech(&mut self) {
        self.speech_prepared = true;
    }

    pub fn begin_speech(&mut self) {
        self.speech_prepared = false;
        self.cancel_ride();
        self.speaking = true;
    }

    pub fn answer(&mut self, event: Event) {
        use Event::*;
        if self.speaking
            && self.speech_pose().is_some()
            && matches!(
                event,
                AnswerCozy
                    | AnswerTidy
                    | AnswerBreeze
                    | AnswerSpark
                    | AnswerLook
                    | AnswerTap
                    | AnswerGaze
                    | AnswerRest
                    | AnswerSurprise
                    | AnswerHop
                    | AnswerRoll
                    | AnswerStretch
            )
        {
            self.show(event, Origin::Proactive);
        }
    }

    // Do not interrupt a new press or disturb other modes and their clocks.
    pub fn end_speech(&mut self) {
        self.speech_prepared = false;
        if !std::mem::take(&mut self.speaking) {
            return;
        }
        match self.mode {
            Mode::Show(_, _, Origin::Proactive) => self.rest(),
            Mode::Still(_) => self.routine.rest(self.now),
            _ => (),
        }
    }
}
