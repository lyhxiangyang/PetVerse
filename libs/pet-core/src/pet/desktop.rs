//! The desktop borrows Still. It never sets a host clock, owns a gesture
//! ticket, or changes support. Expiry wins a tie with a presentation beat.
mod api;
mod daily;
mod dialogue;
mod environment;
mod geometry;
mod memory;
mod quiet;
mod trip;
use super::{Cue, Event, Mode, Pet, PvWindow};
use crate::{
    api::{INVALID, REJECTED, STORAGE},
    store::DesktopRecord,
};
pub(crate) use api::*;
use geometry::Lane;
pub(crate) use geometry::Rect;

#[derive(Clone, Copy)]
struct Beat {
    scene: u32,
    phase: u32,
    stage: u32,
    cue: Cue,
    clip: usize,
    start_x: f64,
    end_x: f64,
}

#[derive(Default)]
pub(super) struct Desktop {
    enabled: bool,
    record: DesktopRecord,
    dirty: bool,
    observe_after: u64,
    save_after: u64,
    until: u64,
    lane: Option<Lane>,
    exact: bool,
    front: u64,
    since: u64,
    after: u64,
    current: Option<Beat>,
    dialogue: Option<dialogue::Dialogue>,
    context: Option<(u32, u64)>,
    quiet: quiet::Visit,
    daily: daily::Daily,
    env: environment::Environment,
    trip: trip::Trip,
    pub(super) hidden: bool,
    pub(super) hover_offer: bool,
}

impl Desktop {
    fn safe(&self, p: &Pet) -> bool {
        self.until > p.now && !self.hidden && self.lane.is_some_and(|l| l.admits(p.x, p.y))
    }
    pub(super) fn busy(&self) -> bool {
        self.hidden || self.current.is_some()
    }
    pub(super) fn quiet_input(&self) -> bool {
        self.exact && self.record.options & QUIET != 0
    }
    pub(super) fn cue(&self) -> Option<Cue> {
        self.current.map(|b| b.cue)
    }
    pub(super) fn clip(&self) -> Option<usize> {
        self.current.map(|b| b.clip)
    }
    pub(super) fn walking(&self) -> bool {
        self.current.is_some_and(|b| b.phase == WALK)
    }
    pub(super) fn deadline(&self) -> u64 {
        let expiry = if self.until == 0 {
            u64::MAX
        } else {
            self.until
        };
        self.current.map_or(expiry, |b| expiry.min(b.cue.end))
    }
}

impl Pet {
    pub(crate) fn restore_desktop(&mut self, record: DesktopRecord) {
        self.desktop.record = record;
    }

    fn present_beat(&mut self, scene: u32, phase: u32, stage: u32, event: Event, duration: u64) {
        debug_assert!(self.has_motion(event) && duration > 0);
        if !matches!(phase, QUESTION | REPLY | AWAY) {
            self.desktop.context = Some((scene, self.now + duration + 15_000));
        }
        self.desktop.current = Some(Beat {
            scene,
            phase,
            stage,
            clip: self.pack.key(event),
            cue: Cue {
                event,
                start: self.now,
                end: self.now + duration,
            },
            start_x: self.x,
            end_x: self.x,
        });
    }

    pub(crate) fn finish_desktop(&mut self) {
        self.desktop.dialogue = None;
        if let Some(b) = self.desktop.current.take() {
            if matches!(b.scene, NEAR | WRITING) {
                self.desktop.quiet.interrupt();
            }
            self.desktop.after = self.now
                + if matches!(b.phase, KEEP | QUESTION | REPLY) {
                    2000
                } else {
                    600
                };
            self.routine.after_scene(self.now);
        }
    }

    // A direct user action may always take ownership of the current
    // position. A host reset, by contrast, cannot release a safety hide.
    pub(super) fn take_desktop_control(&mut self) {
        self.desktop.quiet.moved = false;
        self.reset_desktop();
        self.desktop.hidden = false;
    }

    fn hide_desktop(&mut self) {
        if !self.desktop.hidden && !self.roam.pressed {
            self.renew_stamp();
        }
        self.desktop.hidden = true;
    }

    pub(crate) fn reset_desktop(&mut self) {
        // Ownership survives a beat, pause, reply and the end of Rest.
        // A stale position cannot become safe just by changing animations.
        if self.desktop.quiet.moved {
            self.hide_desktop();
        }
        self.desktop.quiet.moved = false;
        self.desktop.quiet.paused = false;
        self.finish_desktop();
        self.desktop.quiet.interrupt();
        self.desktop.quiet.approached = false;
        self.desktop.context = None;
        self.desktop.until = 0;
        self.desktop.lane = None;
        self.desktop.env.invalidate();
        self.desktop.exact = false;
    }

    pub(super) fn advance_desktop(&mut self) {
        if self.desktop.until != 0 && self.desktop.until <= self.now {
            self.reset_desktop();
            return;
        }
        let Some(b) = self.desktop.current else {
            return;
        };
        if b.phase == WALK {
            let t = (self.now - b.cue.start) as f64 / (b.cue.end - b.cue.start) as f64;
            self.x = b.start_x + (b.end_x - b.start_x) * t.clamp(0., 1.);
        }
        if self.now >= b.cue.end {
            if matches!(b.phase, QUESTION | REPLY) {
                self.finish_desktop();
                return;
            }
            match b.scene {
                NEAR | WRITING => self.advance_quiet(b),
                TRIP => self.trip_beat(b),
                TIDY..=MISHAP => self.daily_beat(b.scene, b.stage + 1),
                _ => self.finish_desktop(),
            }
        }
    }

    fn available_for_desktop(&self) -> bool {
        self.autonomous()
            && self.now >= self.routine.quiet_until
            && !self.roam.pressed
            && !self.speaking
            && !self.speech_prepared
            && !self.hovering
            && self.pending.is_none()
            && !self.roam.surveying()
            && !self.companion.active()
            && !self.chain.active()
            && !self.ledge_busy()
            && self.panel.is_none()
            && self.reunion_at.is_none()
            && self.cue.is_none()
            && self.play_cue().is_none()
            && self.current_transition().is_none()
            && self.support.is_none()
            && matches!(self.mode, Mode::Still(_))
    }

    // K06. Never withdraw a menu request, a held ticket or a joined game.
    fn withdraw_invitations(&mut self) {
        self.pending = None;
        if self.desktop.dialogue.is_some() {
            self.finish_desktop();
        }
        if self.companion.offering() {
            self.end_companion();
        }
        if matches!(self.mode, Mode::Hover { .. })
            || (self.desktop.hover_offer
                && matches!(self.mode, Mode::HighFive(super::Invitation::Offer)))
        {
            self.rest();
        }
    }

    fn observe_desktop(&mut self, i: Input, rows: &[PvWindow], muted: bool) {
        let precise = i.flags & PRECISE != 0;
        let risk = i.flags & (RISK | SECURE | IME) != 0;
        let gate = i.gate == 2 || (i.gate == 3 && !precise);
        if self.silent || i.age_ms > 100 || !gate || i.flags & (FRESH | READY) != (FRESH | READY) {
            self.reset_desktop();
            return;
        }
        let lane = i.lane(self, rows);
        let Some(lane) = lane.filter(|_| !risk) else {
            let took_stage = self.desktop.current.is_some();
            self.reset_desktop();
            if (took_stage || (risk && self.available_for_desktop()))
                && !self.roam.pressed
                && !muted
                && self.desktop.record.options & 15 != 0
            {
                self.hide_desktop();
            }
            return;
        };
        // A verified clear origin restores the old surface even if the
        // feature has just been disabled or an activity has been paused.
        self.desktop.hidden = false;
        if precise
            && i.flags & TYPING != 0
            && self.desktop.record.options & QUIET != 0
            && !self.roam.pressed
        {
            self.withdraw_invitations();
        }
        if muted
            || !self.autonomous()
            || self.now < self.routine.quiet_until
            || self.support.is_some()
            || !matches!(self.mode, Mode::Still(_))
            || self.desktop.record.options & 15 == 0
        {
            self.take_desktop_control();
            return;
        }
        let reaction = self.observe_environment(rows, i);
        let front = rows.first().map_or(0, |w| w.id);
        let switch = self.desktop.until != 0 && self.desktop.front != front;
        let change = self.desktop.exact != precise;
        if switch
            || change
            || self
                .desktop
                .current
                .is_some_and(|b| !lane.admits(b.end_x, self.y))
        {
            self.take_desktop_control();
        }
        if switch {
            self.desktop.env.invalidate();
            self.observe_environment(rows, i);
        }
        if self.desktop.until == 0 {
            self.desktop.since = self.now;
        }
        self.desktop.front = front;
        self.desktop.lane = Some(lane);
        self.desktop.until = self.now + 500 - u64::from(i.age_ms);
        self.desktop.exact = precise;
        let was_paused = std::mem::replace(&mut self.desktop.quiet.paused, i.flags & PAUSE != 0);
        if self.now < self.desktop.env.quiet_until && !precise {
            self.finish_desktop();
            return;
        }
        if !self.available_for_desktop()
            || self.desktop.dialogue.is_some()
            || self.desktop.record.gift != 0
        {
            return;
        }
        self.react_environment(reaction);
        if self.now < self.desktop.after {
            return;
        }
        self.observe_quiet(i, lane, was_paused);
        self.start_daily();
    }
}
