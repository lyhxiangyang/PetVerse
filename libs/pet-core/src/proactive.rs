//! An opt-in local conversation. Only SHOWN commits a display, only EXPIRE
//! can count a missed invitation. There is no offline or queued delivery.
pub(crate) mod api;
mod events;
mod policy;

use crate::{
    Session,
    pet::Pet,
    speech::{self, Line, Topic, When},
    store::{ProactiveRecord, Store},
};
use api::{PvProactiveInput as Input, PvProactiveState as State};
use policy::Calendar;
use std::borrow::Cow;

const INVALID: i32 = -1;
const REJECTED: i32 = -7;
const INTERNAL: i32 = -8;
const STORAGE: i32 = -9;
const ON: u32 = 1;
const IDLE: u32 = 2;
const NIGHT: u32 = 4;
const MUTED: u32 = 8;
const ENV: u32 = 1;
const POLL: u32 = 2;
const VERIFY: u32 = 3;
const SHOWN: u32 = 4;
const READ: u32 = 5;
const YES: u32 = 6;
const LATER: u32 = 7;
const EXPIRE: u32 = 8;
const CANCEL: u32 = 9;
const CLEAR: u32 = 2;
const UNAVAILABLE: u32 = 3;
const READY: u32 = 1;
const VISIBLE: u32 = 2;
const CONTINUOUS: u32 = 4;
const NO_SAMPLE: u32 = 0;
const ACTIVE: u32 = 1;
const PAUSE: u32 = 2;
const AWAY: u32 = 3;
const NO_SOURCE: u32 = 4;
const BAD_SAMPLE: u32 = 5;
const AVAILABLE: u32 = 1;
const DIRTY: u32 = 2;
const SAMPLE: u32 = 4;
const FOLLOWUP: u32 = 8;
const HELD: u32 = 16;
const HAS_EXAMPLES: u32 = 32;
const PREPARED: u32 = 1;
const VERIFIED: u32 = 2;
const SHOWING: u32 = 3;
const ANSWERED: u32 = 4;
const SAY: u32 = 1;
const ASK: u32 = 2;
const REPLY: u32 = 3;
const MINUTE: u64 = 60_000;
const GRACE: u64 = 3 * MINUTE;
const TICKET_MS: u64 = 2000;
const SAY_MS: u64 = 6000;
const ASK_MS: u64 = 15000;

impl Line {
    fn kind(&self) -> u32 {
        if self.invite.is_some() { ASK } else { SAY }
    }
}

#[derive(Clone, Copy)]
struct Round {
    token: u64,
    phase: u32,
    index: usize,
    support: u64,
    epoch: u64,
    input_stamp: u64,
    pose_since: u64,
    followup: bool,
    rest: bool,
    anchor: u64,
    remaining: u64,
    hold: u32,
}
impl Round {
    fn left(self, now: u64) -> u64 {
        if self.hold != 0 {
            self.remaining
        } else {
            self.remaining.saturating_sub(now - self.anchor)
        }
    }

    fn valid(self, p: &Pet, epoch: u64) -> bool {
        self.epoch == epoch
            && self.support == p.support()
            && self.input_stamp != 0
            && self.input_stamp == p.input_stamp
            && if self.phase == ANSWERED {
                p.reading_answer()
            } else {
                self.pose_since == p.since
                    && p.speech_pose().is_some()
                    && (self.phase == SHOWING || self.left(p.now) > 0)
            }
    }
}

#[derive(Clone, Copy)]
struct Retry {
    at: u64,
    delay: u64,
}

#[derive(Default)]
pub(super) struct Proactive {
    record: ProactiveRecord,
    saved_options: u32,
    available: bool,
    lines: Cow<'static, [Line]>,
    deferred: Option<Retry>,
    pending_revocation: bool,
    blocked: bool,
    no_source: bool,
    has_break: bool,
    grace_until: u64,
    poll_at: u64,
    recent: Option<u64>,
    live_shown: Option<u64>,
    active: Option<(u64, u64)>,
    round: Option<Round>,
    clock: Option<Calendar>,
    high_water: i64,
}

impl Proactive {
    pub(crate) fn muted(&self) -> bool {
        self.record.options & MUTED != 0
    }
    pub fn from_snapshot(
        record: Option<ProactiveRecord>,
        pet: Option<&Pet>,
        preview: bool,
    ) -> Self {
        let (Some(p), Some(record), false) = (pet, record, preview) else {
            return Self::default();
        };
        Self {
            available: true,
            lines: Cow::Borrowed(speech::lines()),
            has_break: speech::lines()
                .iter()
                .any(|l| l.when == When::Break && l.supported(&p.pack)),
            saved_options: record.options,
            high_water: record.last_shown_ms.max(p.record().last_seen_ms),
            grace_until: p.now + GRACE,
            record,
            ..Self::default()
        }
    }

    // Synthetic replays can isolate one line without injecting any pack
    // metadata or weakening the policy, timer, or persistence checks.
    #[cfg(test)]
    pub fn test_lines(&mut self, lines: &[Line]) {
        assert!(self.round.is_none());
        assert!((1..=64).contains(&lines.len()));
        self.has_break = lines.iter().any(|l| l.when == When::Break);
        self.lines = Cow::Owned(lines.to_vec());
    }

    pub fn dirty(&self) -> bool {
        self.deferred.is_some() || self.pending_revocation
    }

    fn enabled(&self) -> bool {
        self.available && self.record.options & (ON | MUTED) == ON
    }

    fn cancel(&mut self, p: &mut Pet) {
        if self.round.take().is_some() {
            p.end_speech();
            self.poll_at = p.now + MINUTE;
        }
    }

    pub fn reset(&mut self, p: &mut Pet) {
        self.cancel(p);
        self.no_source = false;
        self.active = None;
        self.recent = None;
        self.grace_until = p.now + GRACE;
    }

    fn failure(&mut self, e: rusqlite::Error) -> i32 {
        use rusqlite::ErrorCode::{DatabaseBusy, DatabaseLocked};
        if !matches!(e.sqlite_error_code(), Some(DatabaseBusy | DatabaseLocked)) {
            // A conflicting identity/revision or damaged extension must
            // never be retried against a newer snapshot.
            self.available = false;
            self.record.options = 0;
            self.deferred = None;
        }
        STORAGE
    }

    fn save(&mut self, store: &mut Store, now: u64) -> Result<(), i32> {
        match store.save_proactive(&self.record) {
            Ok(revision) => {
                self.record.revision = revision;
                self.saved_options = self.record.options;
                self.deferred = None;
                self.pending_revocation = false;
                Ok(())
            }
            Err(e) => {
                let code = self.failure(e);
                if self.available {
                    let delay = self
                        .deferred
                        .map_or(MINUTE, |r| (2 * r.delay).min(5 * MINUTE));
                    self.deferred = Some(Retry {
                        at: now + delay,
                        delay,
                    });
                }
                Err(code)
            }
        }
    }

    fn retry(&mut self, store: &mut Store, now: u64, explicit: bool) {
        let ready = self.deferred.is_some_and(|r| {
            // A revocation gets one chance on the very next host event
            // even when the new settings suppress timer wakes entirely.
            explicit
                || now >= r.at
                || (self.record.options != self.saved_options && r.delay == MINUTE)
        });
        if ready && self.save(store, now).is_ok() {
            // No idle request or new delivery on a persistence wake, even
            // if the host calls POLL immediately after the successful sync.
            self.poll_at = self.poll_at.max(now + MINUTE);
        }
    }

    fn missed(&mut self, store: &mut Store, now: u64, n: u32) -> Result<(), i32> {
        if self.record.missed == n {
            return Ok(());
        }
        self.record.missed = n;
        self.save(store, now)
    }

    fn interact(&mut self, p: &Pet) {
        self.recent = Some(p.now);
        self.poll_at = p.now + 30_000;
    }
}

impl Session {
    /// A switch may not leave an unsaved revocation or visible paint behind.
    pub(super) fn flush_speech(&mut self) -> Result<(), i32> {
        if self.proactive.dirty() {
            // A stale revision stops retries. It cannot turn a failed
            // revocation into permission to switch on a second attempt.
            if !self.proactive.available {
                return Err(STORAGE);
            }
            let p = self.pet.as_ref().ok_or(REJECTED)?;
            self.proactive.save(&mut self.store, p.now)?;
        }
        Ok(())
    }

    pub(super) fn invalidate_speech_clock(&mut self) {
        self.proactive.clock = None;
        if let Some(p) = &mut self.pet {
            self.proactive.reset(p);
        }
    }

    pub(super) fn check_speech(&mut self) {
        let pressed = self.proactive.round.is_some() && self.pending_touch();
        if let (Some(round), Some(p)) = (self.proactive.round, self.pet.as_mut()) {
            if !round.valid(p, self.epoch) || pressed || self.host.save_pending {
                self.proactive.cancel(p);
            }
        }
    }

    pub(super) fn contact(&mut self, responded: bool) {
        let Some(p) = &mut self.pet else { return };
        let talk = &mut self.proactive;
        talk.cancel(p);
        if talk.enabled() && responded && talk.record.missed != 0 {
            let _ = talk.missed(&mut self.store, p.now, 0);
        } else {
            talk.retry(&mut self.store, p.now, true);
        }
        if talk.enabled() {
            talk.interact(p);
        }
    }

    pub(super) fn speech_sync(&mut self, was_silent: bool, rollback: bool) {
        let (Some((unix, offset)), Some(p)) = (self.host.clock, &mut self.pet) else {
            return;
        };
        let talk = &mut self.proactive;
        let boundary = p.silent != was_silent || self.host.exited();
        talk.retry(&mut self.store, p.now, boundary);
        if !talk.available {
            return;
        }
        // Update the wall anchor without advancing a single animation tick.
        let previous = talk.clock;
        let calendar = Calendar::new(unix, offset, p.now);
        talk.clock = Some(calendar);
        if previous.is_none()
            || p.silent
            || was_silent
            || rollback
            || self.host.save_pending
            || unix < talk.high_water
        {
            talk.reset(p);
            if self.host.asleep() {
                talk.live_shown = None;
            }
        }
        talk.high_water = talk.high_water.max(unix);
        // The nightly quota controls *new* deliveries. It cannot revoke
        // the very message that just consumed it.
        if talk.round.is_some_and(|r| {
            !calendar.matches(talk.lines[r.index].when)
                || previous.is_some_and(|c| c.day() != calendar.day())
        }) {
            talk.cancel(p);
        }
        if !calendar.allowed(&talk.record) {
            talk.active = None;
            talk.recent = None;
        }
        self.check_speech();
    }

    fn proactive_set(&mut self, options: u32) -> Result<(), i32> {
        let p = self.pet.as_mut().ok_or(REJECTED)?;
        let talk = &mut self.proactive;
        if !talk.available || self.store.is_preview() || self.host.exited() {
            return Err(REJECTED);
        }
        if options & MUTED != 0 {
            p.reset_desktop();
        }
        let old = talk.record.options;
        let pending = talk.deferred.is_some();
        if options == old && !pending {
            return Ok(());
        }
        if !talk.enabled() || options & (ON | MUTED) != ON {
            talk.reset(p);
        } else {
            talk.cancel(p);
            if (old ^ options) & IDLE != 0 {
                talk.active = None;
                talk.no_source = false;
            }
        }
        // Before a write succeeds, keep only pre-existing grants and
        // apply every revocation. A conflict must not erase this intent.
        let restricted = if old == 0 || options == 0 {
            0
        } else {
            (options & old) | ((old | options) & MUTED)
        };
        talk.pending_revocation |= restricted != old;
        talk.record.options = options;
        if let Err(code) = talk.save(&mut self.store, p.now) {
            if talk.available {
                talk.record.options = restricted;
                if !pending && talk.record.options == talk.saved_options {
                    // A failed grant is never queued for retry.
                    talk.deferred = None;
                }
            }
            return Err(code);
        }
        Ok(())
    }

    fn proactive_state(&self) -> State {
        let Some(p) = &self.pet else {
            return State::default();
        };
        let talk = &self.proactive;
        let mut out = State {
            flags: HAS_EXAMPLES,
            options: if talk.available {
                talk.record.options
            } else {
                0
            },
            saved_options: talk.saved_options,
            missed: talk.record.missed,
            interval_ms: talk.interval(),
            ..State::default()
        };
        if talk.available {
            out.flags |= AVAILABLE
        }
        if talk.dirty() {
            out.flags |= DIRTY
        }
        let Some(round) = talk.round else {
            let pending =
                self.pending_touch() || (self.host.save_pending && talk.deferred.is_none());
            if let Some(delay) = talk.delay(p, pending) {
                out.next_ms = delay.clamp(1, u64::from(u32::MAX)) as u32;
                if delay == 0 && talk.deferred.is_none() && talk.record.options & IDLE != 0 {
                    out.flags |= SAMPLE;
                }
            }
            return out;
        };
        let line = &talk.lines[round.index];
        out.token = round.token;
        out.phase = round.phase;
        out.line_id = line.id;
        out.bubble = line.bubble as u32;
        out.kind = if round.phase == ANSWERED {
            REPLY
        } else {
            line.kind()
        };
        if round.followup {
            out.flags |= FOLLOWUP
        }
        if round.phase == PREPARED && talk.record.options & IDLE != 0 {
            out.flags |= SAMPLE
        }
        let left = round.left(p.now) as u32;
        if round.phase >= SHOWING {
            out.remaining_ms = left;
        }
        let boundary = talk
            .clock
            .map_or(1, |c| c.ends_at(line.when).saturating_sub(p.now).max(1))
            as u32;
        if round.hold != 0 {
            out.flags |= HELD;
            out.next_ms = boundary;
        } else {
            out.next_ms = left.max(1).min(boundary);
        }
        out
    }
}
