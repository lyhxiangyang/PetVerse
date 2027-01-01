//! Opt-in, in-memory ledge observations. Support and contacts still belong
//! to motion. A presentation borrows Still without entering the life planner.
mod api;
mod cross;
mod sides;
mod visit;

use super::{Cause, Cue, Event, Mode, Origin, Pet, PvWindow, Support};
use crate::{
    api::{INVALID, REJECTED, next_token},
    windows::Crossing,
};
pub(crate) use api::*;
pub(super) use cross::Air;
use cross::{Banks, Stage};
use sides::Sides;
use visit::Visit;

const SAMPLE_GAP: u64 = 400;
const VERIFY_MS: u64 = 150;
const EPS: f64 = 1e-9;

#[derive(Default)]
pub(super) struct Ledge {
    pub(super) enabled: bool,
    // Local milliseconds at simulation time zero, independent of persisted
    // calendar age and of monotone observation/lease deadlines.
    local: Option<i64>,
    visit: Visit,
    after: u64,
    sampled: Option<u64>,
    sides: Sides,
    banks: Banks,
    stage: Stage,
    drawing: Option<(Cue, bool)>,
}

impl Pet {
    pub(crate) fn ledge_clock(&mut self, ms: i64, offset: i32, rollback: bool) {
        self.ledge.local = Some(ms + i64::from(offset) * 60_000 - self.now as i64);
        if rollback {
            self.reset_ledge();
        }
    }

    pub(super) fn awaiting_ledge(&self) -> bool {
        !matches!(self.ledge.stage, Stage::Idle)
    }

    pub(crate) fn legacy_observation(&mut self, rows: &[PvWindow]) {
        if self.ledge.enabled && self.support.is_some() && self.windows.rows() != rows {
            self.miss();
        }
    }

    pub(super) fn ledge_busy(&self) -> bool {
        self.ledge.drawing.is_some() || self.awaiting_ledge()
    }

    pub(super) fn ledge_due(&self) -> bool {
        matches!(
            self.ledge.stage,
            Stage::PointDue(..) | Stage::Due(..) | Stage::Corner(..)
        )
    }

    pub(super) fn ledge_frame(&self) -> Option<(Cue, bool)> {
        if let Stage::Point(_, plan, at) | Stage::PointDue(_, plan, at) = self.ledge.stage {
            let event = Event::CrossPoint;
            return Some((
                Cue {
                    event,
                    start: at - self.pack.clips[self.pack.key(event)].duration,
                    end: at + VERIFY_MS + 1,
                },
                plan.left(),
            ));
        }
        if let Stage::Ready(_, launch, at) | Stage::Due(_, launch, at) = self.ledge.stage {
            return Some((
                Cue {
                    event: Event::CrossReady,
                    start: at - 420,
                    end: at + VERIFY_MS + 1,
                },
                launch.plan.left(),
            ));
        }
        self.ledge.drawing
    }

    fn can_observe(&self) -> bool {
        self.autonomous()
            && !self.desktop.busy()
            && !self.chain.active()
            && !self.companion.active()
            && self.area.valid()
            && !self.roam.pressed
            && !self.speaking
            && self.panel.is_none()
            && self.reunion_at.is_none()
            && !self.roam.surveying()
    }

    fn quiet_scene(&self) -> bool {
        self.can_observe()
            && self.roam.enabled
            && !self.hovering
            && self.pending.is_none()
            && matches!(self.ledge.stage, Stage::Idle)
    }

    fn still_scene(&self) -> bool {
        matches!(self.mode, Mode::Still(_))
            && self.quiet_scene()
            && self.cue.is_none()
            && self.play_cue().is_none()
            && self.current_transition().is_none()
    }

    fn draw_scene(&mut self, event: Event, left: bool) {
        let start = self.now;
        let end = start + self.pack.clips[self.pack.key(event)].duration;
        self.ledge.drawing = Some((Cue { event, start, end }, left));
    }

    // Menu tracking and a body passing over a pet suppress autonomous
    // drawings. Neither is evidence that either bank has moved.
    pub(super) fn pause_scene(&mut self) {
        if !self.ledge.enabled {
            return;
        }
        self.withdraw_preflight(true);
        self.ledge.sides.clear(self.now);
        self.ledge.drawing = None;
        if matches!(self.ledge.stage, Stage::Corner(..)) {
            self.ledge.stage = Stage::Idle;
        }
        self.ledge.visit.interrupted();
    }

    pub(super) fn interrupt_ledge(&mut self) {
        self.withdraw_preflight(false);
        self.pause_scene();
        self.ledge.stage = Stage::Idle;
    }

    fn forget_evidence(&mut self) {
        self.ledge.sampled = None;
        self.ledge.banks = Banks::default();
        self.ledge.sides.clear(self.now);
        self.ledge.visit.gap();
    }

    pub(crate) fn reset_ledge(&mut self) {
        if !self.ledge.enabled {
            return;
        }
        self.interrupt_ledge();
        self.forget_evidence();
        self.ledge.visit.cancel();
        self.stop_cross();
    }

    // New mode owns the drawing. Normal poses, same-bank walks and the
    // six-intent shows do not end or restart a visit.
    pub(super) fn ledge_change(&mut self, mode: Mode) {
        if !self.ledge.enabled {
            return;
        }
        self.withdraw_preflight(false);
        self.ledge.drawing = None;
        self.ledge.stage = Stage::Idle;
        if self.support.is_none() || matches!(mode, Mode::Land(_)) {
            self.forget_evidence();
        }
        if !matches!(mode, Mode::Still(_)) {
            self.ledge.sides.clear(self.now);
        }
        if !matches!(mode, Mode::Still(_) | Mode::Hover { .. }) {
            self.ledge.banks = Banks::default();
        }
        if self.support.is_none() && !self.at_corner()
            || matches!(
                mode,
                Mode::Land(_) | Mode::Held | Mode::Cross(_) | Mode::Air(..) | Mode::Roam(..)
            )
        {
            self.ledge.visit = Visit::default();
        }
    }

    pub(super) fn discard_cross(&mut self) {
        self.companion.finish_flight(self.now);
        if matches!(self.mode, Mode::Cross(_)) {
            self.windows.update(&[]);
        }
        self.ledge.visit = Visit::default();
        self.forget_evidence();
    }

    pub(super) fn track_corner(&mut self) {
        if self.ledge.enabled && self.support.is_none() && !self.at_corner() {
            self.ledge.visit = Visit::default();
        }
    }

    pub(super) fn ledge_deadline(&self) -> u64 {
        if !self.ledge.enabled {
            return u64::MAX;
        }
        let end = self.ledge.drawing.map_or(u64::MAX, |(cue, _)| cue.end);
        end.min(self.ledge.stage.deadline())
            .min(self.visit_deadline())
    }

    pub(super) fn advance_ledge(&mut self) {
        if !self.ledge.enabled {
            return;
        }
        if let Some((cue, _)) = self.ledge.drawing {
            if self.now >= cue.end {
                self.ledge.drawing = None;
                if matches!(
                    cue.event,
                    Event::LedgeFish | Event::LedgeNap | Event::CornerNest
                ) {
                    self.routine.after_scene(self.now);
                }
            }
        }
        if self.now >= self.ledge.stage.deadline() {
            self.ledge.stage = match self.ledge.stage {
                Stage::Point(token, plan, at) => Stage::PointDue(token, plan, at),
                Stage::Ready(token, launch, at) => Stage::Due(token, launch, at),
                _ => {
                    self.withdraw_preflight(false);
                    Stage::Idle
                }
            };
        }
        self.corner_due();
    }

    fn miss(&mut self) {
        if self.support.is_some() {
            self.reset_chain();
        }
        if matches!(self.mode, Mode::Cross(_)) {
            self.clear_prediction();
        } else {
            // Keep a standing pet on its last reliable support. An
            // unsupported passive flight has only a speculative catch.
            if matches!(self.mode, Mode::Air(..)) {
                self.update_windows(&[]);
            }
            self.forget_evidence();
            self.interrupt_ledge();
        }
    }

    /// The physical update is performed once, before evidence is compared.
    /// A passive refresh can invalidate a menu but never opens a new one.
    fn observe(&mut self, rows: &[PvWindow], pressed: bool, op: u32) -> [Option<Crossing>; 2] {
        let prior = self.support;
        let x = self.x;
        if pressed {
            self.windows_during_press(rows);
        } else {
            self.windows(rows);
        }
        let Some(s) = self.support else {
            self.forget_evidence();
            self.interrupt_ledge();
            return [None; 2];
        };
        let fixed = prior.is_some_and(|old| {
            old.window.id == s.window.id
                && (s.window.left - old.window.left).abs() <= EPS
                && (s.y - old.y).abs() <= EPS
                && (self.x - x).abs() <= EPS
        });
        let fresh = self
            .ledge
            .sampled
            .is_some_and(|at| self.now - at <= SAMPLE_GAP);
        if !fresh || !fixed {
            self.forget_evidence();
            if !fixed || op == SAMPLE {
                self.interrupt_ledge();
            }
        }
        self.ledge.sampled = Some(self.now);
        let plans = if !pressed && self.cross_available() {
            self.windows.crossings(s, self.x, self.area, self.size())
        } else {
            [None; 2]
        };
        if op == SAMPLE {
            if !self.ledge.stage.matches(plans) || (self.auto_preflight() && !self.may_cross()) {
                self.withdraw_preflight(false);
                self.ledge.stage = Stage::Idle;
            }
            self.observe_banks(plans);
            self.observe_visit(s, fresh && fixed);
            self.observe_sides(s, fixed);
            self.point(plans);
        }
        plans
    }
}
