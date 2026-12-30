//! Transient drawings sampled on the simulation clock. Window geometry,
//! the held origin and release velocity remain owned by motion.
use super::{Cue, Event, Mode, Pet, Support, Transition, bubble::Bubble, echo::Echo};

const CHECK: u64 = 320;
const EXPIRE: u64 = 601;
const COOL: u64 = 3_000;
const EPS: f64 = 1e-9;

// One manual activity can own Still at a time. Both use the same gate and
// all mode changes, host interruptions and autonomous policies see it.
pub(super) enum Panel {
    Echo(Echo),
    Bubble(Bubble),
}

#[derive(Default)]
pub(super) struct Ride {
    phase: Phase,
    sampled: Option<u64>,
    after: u64,
    pub(super) skip: bool,
}

#[derive(Default, Copy, Clone)]
enum Phase {
    #[default]
    Idle,
    Candidate {
        dir: Event,
        first: u64,
        last: u64,
        distance: f64,
    },
    Moving {
        dir: Event,
        start: u64,
        last: u64,
    },
    Braking {
        dir: Event,
        cue: Cue,
    },
}

impl Ride {
    fn cancel(&mut self, now: u64) {
        if self.cue().is_some() {
            self.after = now + COOL;
        }
        self.phase = Phase::Idle;
    }

    pub(super) fn cue(&self) -> Option<Cue> {
        match self.phase {
            Phase::Moving { dir, start, last } => Some(Cue {
                event: dir,
                start,
                end: last + EXPIRE,
            }),
            Phase::Braking { cue, .. } => Some(cue),
            _ => None,
        }
    }

    pub(super) fn facing(&self, original: bool) -> bool {
        match self.phase {
            Phase::Moving { dir, .. } | Phase::Braking { dir, .. } => match dir {
                Event::RideLeft => true,
                Event::RideRight => false,
                _ => original,
            },
            _ => original,
        }
    }

    fn deadline(&self, now: u64) -> u64 {
        match self.phase {
            Phase::Moving { last, .. } if now < last + CHECK => last + CHECK,
            Phase::Moving { last, .. } => last + EXPIRE,
            Phase::Braking { cue, .. } => cue.end,
            _ => u64::MAX,
        }
    }

    fn moved(&mut self, at: u64, now: u64, dir: Event, distance: f64, threshold: f64) {
        let mut start = now;
        match self.phase {
            Phase::Braking { .. } => return self.cancel(now),
            Phase::Moving {
                dir: prior,
                start: since,
                ..
            } => {
                if prior == dir {
                    start = since;
                }
            }
            _ if distance + EPS < threshold => {
                let (first, distance) = match self.phase {
                    Phase::Candidate {
                        dir: prior,
                        first,
                        last,
                        distance: sum,
                    } if prior == dir && now - last <= CHECK => (first, sum + distance),
                    _ => {
                        self.phase = Phase::Candidate {
                            dir,
                            first: at,
                            last: now,
                            distance,
                        };
                        return;
                    }
                };
                if now - first < 120 || distance + EPS < threshold {
                    self.phase = Phase::Candidate {
                        dir,
                        first,
                        last: now,
                        distance,
                    };
                    return;
                }
            }
            _ => (),
        }
        self.phase = Phase::Moving {
            dir,
            start,
            last: now,
        };
    }
}

#[derive(Default)]
pub(super) struct Swing {
    stroke: Option<Stroke>,
    pub(super) used: bool,
}

struct Stroke {
    start: u64,
    extreme: f64,
    low: f64,
    high: f64,
    right: bool,
    legs: u8,
}

impl Stroke {
    fn new(x: f64, y: f64, start: u64) -> Self {
        Self {
            start,
            extreme: x,
            low: y,
            high: y,
            right: false,
            legs: 0,
        }
    }

    fn sample(&mut self, x: f64, y: f64, now: u64, half: f64) -> bool {
        let age = now - self.start;
        self.low = self.low.min(y);
        self.high = self.high.max(y);
        if age > 1800 || self.high - self.low + EPS >= half {
            *self = Self::new(x, y, now);
            return false;
        }
        let dx = x - self.extreme;
        if self.legs > 0 && self.right == (dx > 0.) {
            self.extreme = x;
        } else if dx.abs() + EPS >= half {
            self.extreme = x;
            self.right = dx > 0.;
            self.legs += 1;
            if self.legs == 3 {
                // Completing early cannot turn into a swing by waiting.
                *self = Self::new(x, y, now);
                return age >= 450;
            }
        }
        false
    }
}

impl Pet {
    pub(super) fn can_open_panel(&self) -> bool {
        self.panel.is_none()
            && self.area.valid()
            && self.area.right - self.area.left >= self.size()
            && self.area.bottom - self.area.top >= self.size()
            && !self.silent
            && !self.profile.prefs.paused
            && !self.chat
            && !self.speaking
            && matches!(self.mode, Mode::Still(_) | Mode::Hover { .. })
    }

    pub(super) fn open_panel(&mut self, panel: Panel) {
        self.interrupt();
        self.hovering = false;
        self.routine.face_front();
        self.begin(Mode::Still(Event::Front), Transition::default());
        self.panel = Some(panel);
    }

    // A pending press on the visible frame must survive dismissal, even
    // through the single/double-click decision. Never interrupt here.
    pub(super) fn close_panel(&mut self) {
        if self.panel.take().is_some() {
            self.routine.rest(self.now);
        }
    }

    pub fn cancel_ride(&mut self) {
        self.ride.cancel(self.now);
        self.ride.sampled = None;
    }

    pub(super) fn cancel_play(&mut self) {
        self.dismissed_bubble = None;
        self.close_panel();
        self.cancel_ride();
        self.swing.stroke = None;
        if self.cue.is_some_and(|cue| cue.event == Event::DragSwing) {
            self.cue = None;
        }
    }

    pub(super) fn play_deadline(&self) -> u64 {
        match &self.panel {
            Some(Panel::Echo(echo)) => echo.deadline(self.now),
            Some(Panel::Bubble(bubble)) => bubble.deadline(&self.pack),
            None => self.ride.deadline(self.now),
        }
    }

    pub(super) fn advance_play(&mut self) {
        if self.ride.deadline(self.now) <= self.now {
            self.ride.cancel(self.now);
        }
        match self.panel {
            Some(Panel::Echo(_)) => self.advance_echo(),
            Some(Panel::Bubble(_)) => self.advance_bubble(),
            None => (),
        }
    }

    pub(super) fn play_cue(&self) -> Option<Cue> {
        self.ride.cue().or_else(|| self.echo_cue())
    }

    // Called even for byte-identical snapshots. Only a new observation
    // can confirm that an otherwise valid, supported ride has stopped.
    pub(super) fn sample_ride(&mut self, prior: Option<Support>, x: f64) {
        let skip = std::mem::take(&mut self.ride.skip);
        let previous = self.ride.sampled.replace(self.now);
        let (Some(old), Some(new)) = (prior, self.support) else {
            return self.ride.cancel(self.now);
        };
        let (old, new) = (old.window, new.window);
        let (dx, dy) = (new.left - old.left, new.top - old.top);
        let correction = (self.x - x - dx).abs();
        if skip
            || !matches!(self.mode, Mode::Still(_))
            || !self.autonomous()
            || self.chain.active()
            || self.hovering
            || self.pending.is_some()
            || self.reunion_at.is_some()
            || self.speaking
            || self.panel.is_some()
            || self.current_transition().is_some()
        {
            return self.ride.cancel(self.now);
        }
        if !self.adjusted && correction >= 0.25 * self.body() {
            self.adjusted = true;
            self.cue(Event::LedgeAdjust);
        }
        if self.now < self.ride.after
            || self.cue.is_some()
            || old.id != new.id
            || correction > EPS
            || (new.right - old.right - dx).abs() > EPS
            || (new.bottom - old.bottom - dy).abs() > EPS
        {
            return self.ride.cancel(self.now);
        }
        if previous == Some(self.now) {
            return;
        }
        let distance = dx.abs().max(dy.abs());
        if distance < 2. {
            if let Phase::Moving { dir, last, .. } = self.ride.phase {
                if self.now >= last + CHECK {
                    let event = Event::RideStop;
                    if let Some(b) = self.pack.binding(event) {
                        let end = self.now + self.pack.clips[b.clip].duration;
                        self.ride.phase = Phase::Braking {
                            dir,
                            cue: Cue {
                                event,
                                start: self.now,
                                end,
                            },
                        };
                    } else {
                        self.ride.cancel(self.now);
                    }
                }
            }
            return;
        }
        let dir = if dx.abs() >= dy.abs() {
            if dx > 0. {
                Event::RideRight
            } else {
                Event::RideLeft
            }
        } else if dy > 0. {
            Event::RideDown
        } else {
            Event::RideUp
        };
        if self.has_motion(dir) {
            self.ride.moved(
                previous.unwrap_or(self.since),
                self.now,
                dir,
                distance,
                self.body() / 2.,
            );
        } else {
            self.ride.cancel(self.now);
        }
    }

    pub(super) fn sample_swing(&mut self) {
        if self.swing.used || !self.autonomous() {
            return;
        }
        let event = Event::DragSwing;
        let Some(b) = self.pack.binding(event) else {
            return;
        };
        let half = self.body() / 2.;
        let stroke = self
            .swing
            .stroke
            .get_or_insert_with(|| Stroke::new(self.x, self.y, self.now));
        if stroke.sample(self.x, self.y, self.now, half) {
            self.swing.used = true;
            self.cue = Some(Cue {
                event,
                start: self.now,
                end: self.now + self.pack.clips[b.clip].duration,
            });
        }
    }
}
