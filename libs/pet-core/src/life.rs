//! The host owns the wall clock. Only a paired absence supplies elapsed
//! offline time. Active frame time continues to use Pet::advance exclusively.
use crate::{
    Handle, Session,
    pet::Pet,
    routine::Temperament,
    store::{LifeRecord, Store},
    with_session,
};

const ASLEEP: u32 = 1;
const FULLSCREEN: u32 = 2;
const HIDDEN: u32 = 4;
const EXIT: u32 = 8;
const LOCKED: u32 = 16;
const UNLOCK_GRACE_MS: i64 = 30_000;
const MAX_GAP_MS: u32 = 8 * 60 * 60 * 1000;
const REUNION_MS: u32 = 30 * 60 * 1000;
const INVALID: i32 = -1;
const REJECTED: i32 = -7;
const INTERNAL: i32 = -8;
const STORAGE: i32 = -9;

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub(crate) struct PvLifeSnapshot {
    pub days: u32,
    pub phase: u32,
    pub activity: u32,
    pub curiosity: u32,
    pub mood: u32,
    pub energy: u32,
    pub calm_habit: u32,
    pub play_habit: u32,
    pub mind: u32,
    pub flags: u32,
    pub quiet_left_ms: u32,
    pub reward_left_ms: u32,
}

// This state never reaches SQLite or the public flags. In particular,
// Waiting is not an absence. The full sleep has already been consumed.
#[derive(Default)]
enum Unlock {
    #[default]
    None,
    ObservedSleep,
    Waiting(i64),
}

#[derive(Default)]
pub(super) struct Host {
    pub clock: Option<(i64, i32)>,
    mask: u32,
    unlock: Unlock,
    last_attempt: u64,
    pub(super) save_pending: bool,
}

impl Host {
    pub(super) fn active(clock: Option<(i64, i32)>) -> Self {
        Self {
            clock,
            ..Self::default()
        }
    }

    pub fn asleep(&self) -> bool {
        self.mask & ASLEEP != 0
    }

    pub fn exited(&self) -> bool {
        self.mask == EXIT
    }

    pub fn silent(&self) -> bool {
        self.mask != 0
    }

    pub fn saved(&mut self, pet: &Pet) {
        self.last_attempt = pet.last_decision;
        self.save_pending = false;
    }

    pub fn checkpoint(&mut self, pet: &mut Pet, store: &mut Store) {
        if pet.last_decision.saturating_sub(self.last_attempt) >= 120_000 {
            self.flush(pet, store);
        }
    }

    fn flush(&mut self, pet: &mut Pet, store: &mut Store) -> bool {
        self.last_attempt = pet.last_decision;
        let life = pet.record();
        if store
            .save_life(pet.profile.mood, pet.profile.habit, &life)
            .is_err()
        {
            self.save_pending = true;
            return false;
        }
        self.saved(pet);
        true
    }
}

fn days_at(ms: i64, adopted_at: i64, offset: i32) -> u32 {
    let offset = i128::from(offset) * 60_000;
    let day = |utc_ms: i128| (utc_ms + offset).div_euclid(86_400_000);
    (day(ms.into()) - day(i128::from(adopted_at) * 1000) + 1).max(1) as u32
}

pub(super) fn valid_clock(ms: i64, offset: i32) -> bool {
    (1000..=253_402_300_799_999).contains(&ms) && (-720..=840).contains(&offset)
}

// One calendar calculation for cold starts, sleep and companion switches.
// A caller requesting a switch deliberately ignores reunion eligibility.
fn advance_clock(life: &mut LifeRecord, (ms, offset): (i64, i32), departing: bool) -> Option<u32> {
    let fixed = *life.offset_min.get_or_insert(offset);
    life.days = life.days.max(days_at(ms, life.adopted_at, fixed));
    let returning = life.away && !departing;
    let last = life.last_seen_ms;
    if !life.away || returning {
        life.last_seen_ms = last.max(ms);
    }
    life.away = departing;
    if !returning {
        return None;
    }
    let gap = (ms - last).clamp(0, i64::from(MAX_GAP_MS)) as u32;
    life.energy = (life.energy + gap / 180_000).min(100);
    if life.energy == 100 {
        life.rest_ms = 0;
    }
    life.quiet_left_ms = life.quiet_left_ms.saturating_sub(gap);
    life.reward_left_ms = life.reward_left_ms.saturating_sub(gap);
    Some(gap)
}

pub(super) fn sync_record(
    life: &mut LifeRecord,
    clock: (i64, i32),
    departing: bool,
    seed: u64,
    mood: u32,
) {
    if advance_clock(life, clock, departing).is_some() {
        life.mind = Temperament::from_seed(seed).mind(life.mind, mood, life.energy);
    }
}

impl Session {
    pub(super) fn sync(&mut self, ms: i64, offset: i32, mask: u32) -> i32 {
        if !valid_clock(ms, offset)
            || (mask != EXIT && mask & !(ASLEEP | FULLSCREEN | HIDDEN | LOCKED) != 0)
        {
            return INVALID;
        }
        if self.host.mask == EXIT {
            if mask != EXIT {
                return REJECTED;
            }
            if self.host.save_pending {
                if let Some(pet) = &mut self.pet {
                    if !self.host.flush(pet, &mut self.store) {
                        return STORAGE;
                    }
                }
            }
            return 0;
        }
        // Take before attempting any writes. Failure, rollback, or a
        // change to an unrelated mask automatically drops the exception.
        let rollback = self.host.clock.is_some_and(|(last, _)| ms < last);
        let unlock = std::mem::take(&mut self.host.unlock);
        self.host.mask = mask;
        self.host.clock = Some((ms, offset));
        let Some(pet) = &mut self.pet else { return 0 };
        if self.host.silent() {
            self.tickets = [None; 2];
        }
        pet.accrue();
        pet.ledge_clock(ms, offset, rollback);
        pet.set_silent(self.host.silent());
        let mut life = pet.record();
        let prior = life;
        let departing = mask & (ASLEEP | EXIT) != 0;
        let mut reunite = false;
        if let Some(gap) = advance_clock(&mut life, (ms, offset), departing) {
            // Materialize the interval once. A later save retries the current
            // snapshot, never the gap against a new reward or placement.
            life.mind = pet.updated_mind(life.mind, pet.profile.mood, life.energy);
            reunite = gap >= REUNION_MS;
        }
        // Host::flush reads pet.record(). Apply the calendar first even if
        // SQLite is busy, so a retry cannot consume the same absence twice.
        pet.apply_record(life);
        let persist = self.host.save_pending
            || prior.offset_min.is_none()
            || life.days != prior.days
            || life.away != prior.away
            || mask == EXIT;
        if persist && !self.host.flush(pet, &mut self.store) {
            return STORAGE;
        }
        if !rollback {
            match (unlock, mask) {
                // An already persisted departure on a cold start does not
                // demonstrate a sleep interval in this process.
                (state, m) if m & ASLEEP != 0 => {
                    if matches!(state, Unlock::ObservedSleep)
                        || (!prior.away && prior.offset_min.is_some())
                    {
                        self.host.unlock = Unlock::ObservedSleep;
                    }
                }
                (Unlock::ObservedSleep, LOCKED) if reunite => {
                    self.host.unlock = Unlock::Waiting(ms);
                }
                (Unlock::Waiting(at), 0 | LOCKED) if (0..=UNLOCK_GRACE_MS).contains(&(ms - at)) => {
                    if mask == LOCKED {
                        self.host.unlock = Unlock::Waiting(at);
                    } else {
                        reunite = true;
                    }
                }
                _ => (),
            }
        }
        if mask == 0 && reunite && self.tickets.iter().all(Option::is_none) {
            pet.queue_reunion();
        }
        0
    }
}

#[unsafe(no_mangle)]
extern "C" fn pv_life_api_version() -> u32 {
    1
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_life_sync(ctx: Handle, ms: i64, offset: i32, mask: u32) -> i32 {
    if ctx.is_null() {
        return INVALID;
    }
    with_session(ctx, INTERNAL, |s| {
        let silent = s.host.silent();
        let rollback = s.host.clock.is_some_and(|(last, _)| ms < last);
        let status = s.sync(ms, offset, mask);
        if rollback || status != 0 {
            if let Some(pet) = &mut s.pet {
                pet.reset_chain();
                pet.reset_desktop();
            }
        }
        if matches!(status, 0 | STORAGE) {
            if let Some(p) = &mut s.pet {
                p.desktop_clock(ms);
            }
            s.settle_trip();
            s.speech_sync(silent, rollback);
            if s.flush_desktop().is_err() {
                return STORAGE;
            }
        } else if status == INVALID {
            s.invalidate_speech_clock();
        }
        status
    })
}

#[unsafe(no_mangle)]
pub(super) unsafe extern "C" fn pv_life_snapshot(ctx: Handle, out: *mut PvLifeSnapshot) -> i32 {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(PvLifeSnapshot::default()) };
    if ctx.is_null() {
        return INVALID;
    }
    with_session(ctx, INTERNAL, |s| {
        let Some(pet) = &s.pet else { return REJECTED };
        unsafe { out.write(pet.snapshot(s.host.save_pending)) };
        0
    })
}
