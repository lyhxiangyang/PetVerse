//! A chain borrows a real touch ticket. The pending first press is inert.
//! A committed first show owns only its natural return and a short hint
//! lease. Once pressed, only the original input ticket can finish it.
mod api;
pub(crate) use api::*;

use super::{Event, Mode, Pet};
use crate::{
    PvFrameEx,
    api::next_token,
    flags::{TAPPABLE, TRANSITION},
    pack::{ChainRule, Touch},
};

const READY_MS: u64 = 250;
const SHOWN_MS: u64 = 6_000;

#[derive(Default)]
pub(super) struct Chain {
    enabled: bool,
    stage: Stage,
}

#[derive(Default, Clone, Copy)]
enum Stage {
    #[default]
    Idle,
    // Until the next positive step, allow a normal press on the frame
    // that the host just dismissed at its earlier local deadline.
    Dismissed,
    Press {
        ticket: u64,
        rule: ChainRule,
        paired: bool,
    },
    First(ChainRule),
    Hint {
        rule: ChainRule,
        token: u64,
        ready: u64,
        until: u64,
        shown: bool,
    },
}

impl Chain {
    pub(super) fn active(&self) -> bool {
        matches!(
            self.stage,
            Stage::First(_) | Stage::Hint { .. } | Stage::Press { paired: true, .. }
        )
    }

    pub(super) fn deadline(&self) -> u64 {
        match self.stage {
            Stage::Hint { until, .. } => until,
            _ => u64::MAX,
        }
    }

    pub(super) fn expire(&mut self, now: u64) {
        if self.deadline() <= now || matches!(self.stage, Stage::Dismissed) {
            self.stage = Stage::Idle;
        }
    }

    pub(super) fn take(&mut self, token: u64) -> Option<(ChainRule, bool)> {
        if let Stage::Press {
            ticket,
            rule,
            paired,
        } = self.stage
        {
            if ticket == token {
                self.stage = Stage::Idle;
                return Some((rule, paired));
            }
        }
        None
    }

    pub(super) fn start(&mut self, rule: ChainRule) {
        self.stage = Stage::First(rule);
    }

    pub(super) fn mode_change(&mut self) {
        // Passive animation still preserves ordinary uncommitted presses.
        if !matches!(self.stage, Stage::Press { paired: false, .. }) {
            self.stage = Stage::Idle;
        }
    }
}

impl Pet {
    pub(crate) fn chain_enabled(&self) -> bool {
        self.chain.enabled
    }

    pub(crate) fn reset_chain(&mut self) {
        self.chain.stage = Stage::Idle;
    }

    pub(crate) fn matches_press(&self, mut current: PvFrameEx, displayed: &PvFrameEx) -> bool {
        if matches!(self.chain.stage, Stage::Dismissed)
            && displayed.flags & crate::flags::HOVER_ELIGIBLE == 0
        {
            // Only this permission can return on synchronous DISMISS.
            current.flags &= !crate::flags::HOVER_ELIGIBLE;
        }
        current.matches_press(displayed)
    }

    pub(crate) fn cancel_chain_press(&mut self, token: u64) {
        self.chain.take(token);
    }

    fn anchor(&self, rule: ChainRule, frame: &PvFrameEx) -> Option<[f64; 2]> {
        if !matches!(self.mode, Mode::Still(Event::Front))
            || self.chat
            || self.speaking
            || self.panel.is_some()
            || self.ledge_busy()
            || self.roam.surveying()
            || self.roam.pressed
            || frame.flags & (TRANSITION | TAPPABLE) != TAPPABLE
            || frame.zone_set == 0
            || frame.event != Event::Front.code()
        {
            return None;
        }
        let [x, v] = rule.at;
        let flip = frame.base.facing_left != 0;
        let u = if flip { 1. - x } else { x };
        match self.pack.touch(frame.zone_set, flip, u, v) {
            Some(Touch::Part(part, _)) if part == rule.to => Some([u, v]),
            _ => None,
        }
    }

    // Called only for a successful probe, before the ordinary press takes
    // down hover, drums and ledge artwork. A second pointer cannot inherit
    // or arm another chain on either ticket.
    pub(crate) fn chain_press(&mut self, token: u64, touch: Touch, frame: &PvFrameEx, other: bool) {
        if !self.chain.enabled {
            return;
        }
        let previous = std::mem::take(&mut self.chain.stage);
        let Touch::Part(part, _) = touch else { return };
        if other {
            return;
        }
        if let Stage::Hint {
            rule,
            until,
            shown: true,
            ..
        } = previous
        {
            if self.now < until && part == rule.to && self.anchor(rule, frame).is_some() {
                self.chain.stage = Stage::Press {
                    ticket: token,
                    rule,
                    paired: true,
                };
                return;
            }
        }
        if let Some(&rule) = self.pack.chains.iter().find(|r| r.from == part) {
            self.chain.stage = Stage::Press {
                ticket: token,
                rule,
                paired: false,
            };
        }
    }

    // Only the natural Part deadline calls this. rest() computes the real
    // return join (zero when paused/reduced), and owns normal life timing.
    pub(super) fn finish_part(&mut self) {
        let stage = self.chain.stage;
        self.rest();
        if let Stage::First(rule) = stage {
            if self.roam.pressed || self.speaking || self.panel.is_some() || self.chat {
                return;
            }
            let ready = self.now.max(self.transition.end());
            if let Some(token) = next_token() {
                self.chain.stage = Stage::Hint {
                    rule,
                    token,
                    ready,
                    until: ready + READY_MS,
                    shown: false,
                };
            }
        }
    }

    fn hint(&self) -> Option<PvChainState> {
        let Stage::Hint {
            rule,
            token,
            ready,
            until,
            shown,
        } = self.chain.stage
        else {
            return None;
        };
        if !(ready..until).contains(&self.now) {
            return None;
        }
        let [u, v] = self.anchor(rule, &self.display())?;
        Some(PvChainState {
            token,
            u,
            v,
            mark: rule.mark,
            event: rule.event.code(),
            phase: if shown { PHASE_SHOWN } else { PHASE_READY },
            left_ms: (until - self.now) as u32,
        })
    }

    fn present(&mut self, displayed: &PvFrameEx) -> bool {
        let current = self.display();
        if !current.matches_press(displayed)
            || (current.base.x, current.base.y, current.base.action)
                != (displayed.base.x, displayed.base.y, displayed.base.action)
        {
            return false;
        }
        if let Stage::Hint { until, shown, .. } = &mut self.chain.stage {
            if !*shown {
                *shown = true;
                *until = self.now + SHOWN_MS;
                return true;
            }
        }
        false
    }
}
