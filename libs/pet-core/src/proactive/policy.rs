use super::*;
use crate::action::Event;

const DAY: i64 = 86_400_000;
const HOUR: u32 = 3_600_000;
const RECENT: u64 = 10 * MINUTE;
const ACTIVE_SEGMENT: u64 = 45 * MINUTE;

#[derive(Clone, Copy)]
pub(super) struct Calendar {
    pub unix: i64,
    local: i64,
    pub at: u64,
}

impl Calendar {
    pub fn new(unix: i64, offset: i32, at: u64) -> Self {
        Self {
            unix,
            local: unix + i64::from(offset) * 60_000,
            at,
        }
    }
    pub fn day(self) -> i64 {
        self.local.div_euclid(DAY)
    }
    fn hour(self) -> u32 {
        (self.local.rem_euclid(DAY) / i64::from(HOUR)) as u32
    }
    pub fn allowed(self, record: &ProactiveRecord) -> bool {
        match self.hour() {
            8..21 => true,
            21..23 => {
                record.options & NIGHT != 0 && record.last_night_day.is_none_or(|d| self.day() > d)
            }
            _ => false,
        }
    }
    fn next_morning(self) -> u64 {
        (8 * i64::from(HOUR) - self.local).rem_euclid(DAY) as u64
    }
    pub fn matches(self, when: When) -> bool {
        match when {
            When::Night => (21..23).contains(&self.hour()),
            When::Morning => (8..12).contains(&self.hour()),
            When::Evening => (17..21).contains(&self.hour()),
            When::Settled | When::Break => (8..21).contains(&self.hour()),
        }
    }

    // Absolute awake deadline projected from the latest wall observation.
    // Even an indefinite reading hold must wake once when this slot ends.
    pub fn ends_at(self, when: When) -> u64 {
        let end = match when {
            When::Morning => 12,
            When::Evening | When::Settled | When::Break => 21,
            When::Night => 23,
        };
        self.at + (end * i64::from(HOUR) - self.local.rem_euclid(DAY)).max(0) as u64
    }
}

impl Proactive {
    pub(super) fn interval(&self) -> u32 {
        if self.record.missed >= 2 {
            3 * HOUR
        } else {
            HOUR
        }
    }

    fn due_at(&self, c: Calendar) -> u64 {
        let gap = u64::from(self.interval());
        let last = self.record.last_shown_ms;
        let wall = if last == 0 {
            0
        } else {
            (last + gap as i64 - c.unix).max(0) as u64
        };
        self.live_shown.map_or(0, |t| t + gap).max(c.at + wall)
    }

    // Returned delays are projections from absolute deadlines. Re-reading
    // state must never postpone a wake. No wake for an unarmed fallback.
    pub(super) fn delay(&self, p: &Pet, pending: bool) -> Option<u64> {
        if !self.enabled() || pending || self.blocked || p.speech_blocked() {
            return None;
        }
        let c = self.clock?;
        if let Some(retry) = self.deferred {
            return Some(retry.at.saturating_sub(p.now));
        }
        let quiet_until = p.now + u64::from(p.record().quiet_left_ms);
        let mut target = self.grace_until.max(self.poll_at).max(quiet_until);
        if !c.allowed(&self.record) {
            target = target.max(c.at + c.next_morning())
        }
        if c.unix < self.high_water {
            target = target.max(c.at + (self.high_water - c.unix) as u64)
        }
        if let Some(recent) = self.recent {
            target = target.max(recent + 30_000);
        }
        let due = self.due_at(c);
        if self.record.options & IDLE == 0 || self.no_source {
            let end = self.recent? + RECENT;
            target = target.max(due);
            if p.now.max(target) > end {
                return None;
            }
        } else {
            // During cooldown, only the break lines need any advance
            // observations: 45 minutes of activity and a pause one tick later.
            let lead = if self.has_break {
                ACTIVE_SEGMENT + MINUTE
            } else {
                0
            };
            target = target.max(due.saturating_sub(lead));
            if self.active.is_none() && due.saturating_sub(p.now.max(target)) < MINUTE {
                target = target.max(due);
            }
        }
        Some(target.saturating_sub(p.now))
    }

    // Only coarse observations are accepted. Paused time cannot finish
    // an incomplete active run. VERIFY rechecks the same short pause.
    pub(super) fn source(
        &mut self,
        now: u64,
        idle: u32,
        verify: Option<Round>,
    ) -> Option<(bool, bool)> {
        if self.record.options & IDLE == 0 {
            if idle != NO_SAMPLE && idle != NO_SOURCE {
                return None;
            }
        } else {
            self.no_source = idle == NO_SOURCE;
            match idle {
                ACTIVE if verify.is_none() => {
                    let start = self
                        .active
                        .filter(|&(_, last)| now - last <= 75_000)
                        .map_or(now, |(start, _)| start);
                    self.active = Some((start, now));
                    return None;
                }
                PAUSE => {
                    let rest = verify.map_or_else(
                        || {
                            self.active.take().is_some_and(|(start, end)| {
                                now - end <= 75_000 && end - start >= ACTIVE_SEGMENT
                            })
                        },
                        |r| r.rest,
                    );
                    return Some((false, rest));
                }
                NO_SOURCE => self.active = None,
                _ => {
                    self.active = None;
                    if idle == AWAY {
                        self.recent = None
                    }
                    return None;
                }
            }
        }
        self.recent
            .filter(|&t| (30_000..=RECENT).contains(&(now - t)))
            .map(|_| (true, false))
    }

    pub(super) fn eligible(
        &self,
        p: &Pet,
        c: Calendar,
        line: &Line,
        pose: Event,
        rest: bool,
    ) -> bool {
        let life = p.record();
        let last = self.record.line_ms[line.id as usize - 1];
        line.supported(&p.pack)
            && c.matches(line.when)
            && (line.when != When::Break || rest)
            && line.min_day <= life.days
            && line.mind.is_none_or(|m| life.mind == m)
            && line.pose.is_none_or(|a| pose == a)
            && (last == 0 || c.unix - last >= DAY)
    }

    pub(super) fn due(&self, p: &Pet, c: Calendar) -> bool {
        c.unix >= self.high_water
            && c.allowed(&self.record)
            && p.now >= self.due_at(c).max(self.grace_until)
            && self.recent.is_none_or(|t| p.now - t >= 30_000)
    }

    // Choose a topic before a line. Use the pet's seed and the last real
    // display, not the mutable movement RNG or the order of JSON members.
    pub(super) fn choose(&self, p: &Pet, c: Calendar, pose: Event, rest: bool) -> Option<usize> {
        let mut groups = [0u64; 7];
        for (i, line) in self.lines.iter().enumerate() {
            if self.eligible(p, c, line, pose, rest) {
                groups[line.topic as usize] |= 1u64 << i;
            }
        }
        let seed = p.profile.seed ^ self.record.last_shown_ms as u64 ^ c.day() as u64;
        let topic = (0..7).filter(|&i| groups[i] != 0).min_by_key(|&i| {
            let last = self.record.topic_ms[i];
            let recent = last != 0 && c.unix - last < DAY;
            (
                recent,
                if recent { last } else { 0 },
                i != Topic::Break as usize,
                p.desktop_topic().is_some_and(|topic| topic as usize != i),
                rank(seed, i),
            )
        })?;
        let options = groups[topic];
        (0..self.lines.len())
            .filter(|&i| options & (1u64 << i) != 0)
            .min_by_key(|&i| {
                // A matching mood-specific line wins over generic copy in
                // the same topic. A preview flag never changes eligibility.
                let line = &self.lines[i];
                (
                    line.mind.is_none(),
                    rank(seed.rotate_left(23), line.id as usize),
                )
            })
    }
}

fn rank(seed: u64, slot: usize) -> u64 {
    let mut v = seed.wrapping_add((slot as u64 + 1).wrapping_mul(0x9e3779b97f4a7c15));
    v = (v ^ (v >> 30)).wrapping_mul(0xbf58476d1ce4e5b9);
    v = (v ^ (v >> 27)).wrapping_mul(0x94d049bb133111eb);
    v ^ (v >> 31)
}
