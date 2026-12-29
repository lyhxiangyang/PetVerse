//! Public C calls with synthetic clocks and isolated SQLite databases.
//! A fixed seed determines the choice order. No scheduler counters are injected.
mod boundaries;
mod content;
mod interruptions;
mod isolation;
mod persistence;
use super::FileDb;
use crate::{
    Event, Handle, PvFrameEx, api,
    life::{self, PvLifeSnapshot},
    pack,
    proactive::api::{PvProactiveInput as Input, PvProactiveState as State, *},
    pv_adopt, pv_bounds, pv_close,
    speech::{self, Line, Topic, When},
    tests::{command, epoch, tap},
    with_session,
};

const T: i64 = 1_704_099_600_000; // 09:00 UTC
const HOUR: u32 = 3_600_000;
const GRACE: u32 = 180_000;
const PAUSE: u32 = 2;
const POLL: u32 = 2;
const VERIFY: u32 = 3;
const SHOWN: u32 = 4;
const READ: u32 = 5;
const YES: u32 = 6;
const LATER: u32 = 7;
const EXPIRE: u32 = 8;
const CANCEL: u32 = 9;
const DIRTY: u32 = 2;
const SAMPLE: u32 = 4;
const FOLLOWUP: u32 = 8;
const HELD: u32 = 16;

const HAS_EXAMPLES: u32 = 32;

fn selection(ids: &[u32]) -> Vec<Line> {
    ids.iter()
        .map(|id| {
            speech::lines()
                .iter()
                .find(|l| l.id == *id)
                .unwrap()
                .clone()
        })
        .collect()
}

fn invitations() -> Vec<Line> {
    selection(&[7, 8])
}

struct Host {
    ctx: Handle,
    at: i64,
}
impl Drop for Host {
    fn drop(&mut self) {
        unsafe { pv_close(self.ctx) }
    }
}
impl Host {
    fn open(db: &FileDb, lines: &[Line], at: i64) -> Self {
        let h = Self { ctx: db.open(), at };
        assert!(!h.ctx.is_null());
        h.sync(0);
        if h.frame(0).base.adopted == 0 {
            assert_eq!(unsafe { pv_adopt(h.ctx, c"合成".as_ptr()) }, 0);
        }
        if !lines.is_empty() {
            with_session(h.ctx, (), |s| s.proactive.test_lines(lines));
        }
        unsafe { pv_bounds(h.ctx, 0., 0., 1000., 720.) }
        h.action(13);
        h.action(9);
        h
    }
    fn ready(db: &FileDb, lines: &[Line], at: i64, options: u32) -> Self {
        let mut h = Self::open(db, lines, at);
        assert_eq!(h.set(options), 0);
        h.advance(GRACE);
        h
    }
    fn sync(&self, mask: u32) {
        assert_eq!(unsafe { life::pv_life_sync(self.ctx, self.at, 0, mask) }, 0);
    }
    fn set(&self, options: u32) -> i32 {
        pv_proactive_set(self.ctx, epoch(self.ctx), options)
    }
    fn action(&self, kind: u32) {
        assert_eq!(command(self.ctx, kind), 0, "command {kind}");
    }
    fn pat(&self) {
        assert_eq!(tap(self.ctx, 0.5, 0.2), 1);
    }
    fn frame(&self, ms: u32) -> PvFrameEx {
        let mut f = PvFrameEx::default();
        assert_eq!(unsafe { api::pv_step_v2(self.ctx, ms, &mut f) }, 0);
        f
    }
    fn life(&self) -> PvLifeSnapshot {
        let mut life = PvLifeSnapshot::default();
        assert_eq!(unsafe { life::pv_life_snapshot(self.ctx, &mut life) }, 0);
        life
    }
    fn advance(&mut self, ms: u32) {
        self.frame(ms);
        self.at += i64::from(ms);
        self.sync(0);
    }
    fn state(&self) -> State {
        let mut out = State::default();
        assert_eq!(unsafe { pv_proactive_state(self.ctx, &mut out) }, 0);
        out
    }
    fn send(&self, i: Input, expected: i32) -> State {
        let mut out = State {
            token: 123,
            ..State::default()
        };
        assert_eq!(
            unsafe { pv_proactive_event(self.ctx, &i, &mut out) },
            expected,
            "{i:?}"
        );
        if expected != 0 {
            assert_eq!(out, State::default())
        } else {
            assert_eq!(out, self.state())
        }
        out
    }
    fn input(&self, op: u32, idle: u32) -> Input {
        Input {
            op,
            idle,
            token: if op <= POLL { 0 } else { self.state().token },
            gate: 3,
            flags: match op {
                1..=3 => 1,
                SHOWN => 3,
                _ => 7,
            },
            ..Input::default()
        }
    }
    fn event(&self, op: u32) -> State {
        let sample = matches!(op, POLL | VERIFY) && self.state().flags & SAMPLE != 0;
        self.send(self.input(op, if sample { PAUSE } else { 0 }), 0)
    }
    fn hold(&self, hold: u32) -> State {
        self.send(
            Input {
                hold,
                ..self.input(READ, 0)
            },
            0,
        )
    }
    fn prepare(&self) -> State {
        let s = self.event(POLL);
        assert_eq!(s.phase, 1, "{s:?} at {}", self.at);
        assert_ne!(s.token, 0);
        let verified = self.event(VERIFY);
        assert_eq!((verified.phase, verified.token), (2, s.token));
        verified
    }
    fn show(&self) -> State {
        let s = self.prepare();
        let visible = self.event(SHOWN);
        assert_eq!((visible.phase, visible.token), (3, s.token));
        visible
    }
}

fn seeded(db: &FileDb) {
    db.seed(19, T, 71);
}

#[test]
fn a_held_read_has_one_calendar_deadline_and_no_miss_at_the_boundary() {
    for (end, when, topic) in [
        (12, When::Morning, Topic::Daily),
        (21, When::Settled, Topic::Affection),
        (23, When::Night, Topic::Night),
    ] {
        let db = FileDb::new();
        let start = T + i64::from((end - 9) * HOUR - GRACE - 800);
        // Challenge the same invitation timer in all three calendar slots.
        let mut rows = selection(&[7]);
        rows[0].topic = topic;
        rows[0].when = when;
        let mut h = Host::ready(&db, &rows, start, 7);
        let v = h.show();
        assert_eq!((v.next_ms, v.remaining_ms), (800, 15000));
        let r = h.hold(1);
        assert_eq!((r.next_ms, r.remaining_ms), (800, 15000));
        h.advance(799);
        let r = h.event(1);
        assert_eq!((r.phase, r.next_ms, r.remaining_ms), (3, 1, 15000));
        h.advance(101);
        assert_eq!(h.state().token, 0);
        let r = h.event(1);
        assert_eq!((r.phase, r.missed), (0, 0));
        h.send(
            Input {
                token: v.token,
                ..h.input(EXPIRE, 0)
            },
            -7,
        );
    }
}

#[test]
fn verify_checks_without_committing_and_busy_shown_retries_original_paint() {
    for at in [T, T + 12 * i64::from(HOUR)] {
        let db = FileDb::new();
        let rows = selection(&[7, 13]);
        let mut h = Host::ready(&db, &rows, at, 7);
        let lock = db.connect();
        let saved = || {
            lock.query_row(
                "SELECT last_shown_ms,missed,last_night_day FROM pet_proactive",
                [],
                |r| {
                    Ok((
                        r.get::<_, i64>(0)?,
                        r.get::<_, u32>(1)?,
                        r.get::<_, Option<i64>>(2)?,
                    ))
                },
            )
            .unwrap()
        };
        assert_eq!(h.event(POLL).phase, 1);
        lock.execute_batch("BEGIN IMMEDIATE").unwrap();
        h.send(h.input(VERIFY, PAUSE), -9);
        assert_eq!((h.state().token, h.state().flags & DIRTY), (0, 0));
        assert_eq!(saved(), (0, 0, None));
        lock.execute_batch("ROLLBACK").unwrap();
        h.advance(60_000);
        h.prepare();
        assert_eq!(saved(), (0, 0, None));
        lock.execute_batch("BEGIN IMMEDIATE").unwrap();
        h.send(h.input(SHOWN, 0), -9);
        let failure = h.state();
        assert_eq!(
            (
                failure.flags & DIRTY,
                failure.next_ms,
                failure.missed,
                failure.token
            ),
            (DIRTY, 60_000, 0, 0)
        );
        assert_eq!(saved(), (0, 0, None));
        lock.execute_batch("ROLLBACK").unwrap();
        let paint = h.at;
        h.advance(GRACE);
        assert_eq!(h.state().flags & DIRTY, 0);
        assert_eq!(saved(), (paint, 0, (at != T).then_some(paint / 86_400_000)));
        assert_eq!(h.event(POLL).phase, 0);
        drop(h);
        let h = Host::ready(&db, &rows, paint + i64::from(GRACE), 7);
        assert_eq!(h.event(POLL).phase, 0);
    }
}

#[test]
fn public_replay_counts_only_expired_invitations_and_restores_on_chat() {
    let db = FileDb::new();
    seeded(&db);
    let mut h = Host::ready(&db, &[], T, 3);
    assert_eq!(h.state().interval_ms, HOUR);
    for (step, (duration, missed)) in [(15000, 1), (6000, 1), (15000, 2)].into_iter().enumerate() {
        let s = h.show();
        assert_eq!(s.line_id, [23, 32, 26][step]);
        assert_eq!(s.remaining_ms, duration);
        h.advance(duration - 1);
        assert_eq!(h.event(EXPIRE).remaining_ms, 1);
        h.advance(1);
        let closed = h.event(EXPIRE);
        assert_eq!((closed.token, closed.missed), (0, missed));
        if step < 2 {
            h.advance(HOUR - duration);
        }
    }
    assert_eq!(h.state().interval_ms, 3 * HOUR);
    let now = h.at;
    drop(h);
    let h = Host::open(&db, &[], now);
    assert_eq!((h.state().missed, h.state().interval_ms), (2, 3 * HOUR));
    h.action(11);
    assert_eq!((h.state().missed, h.state().interval_ms), (0, HOUR));
    h.action(12);
    drop(h);
    assert_eq!(Host::open(&db, &[], now).state().missed, 0);
}

#[test]
fn manual_program_can_trigger_a_followup_without_resetting_missed() {
    let db = FileDb::new();
    let mut h = Host::ready(&db, &invitations(), T, 1);
    assert_eq!(h.state().next_ms, 0);
    h.pat();
    h.advance(29_999);
    assert_eq!(h.event(POLL).token, 0);
    h.advance(1);
    for miss in 1..=2 {
        let v = h.show();
        assert_eq!(v.flags & (SAMPLE | FOLLOWUP), FOLLOWUP);
        h.advance(15000);
        let r = h.event(EXPIRE);
        assert_eq!(r.missed, miss);
        h.advance(HOUR - 15000);
        assert_eq!(unsafe { api::pv_perform(h.ctx, epoch(h.ctx), 0) }, 0);
        assert_eq!(h.state().missed, miss);
        h.advance(30000);
    }
    assert_eq!(h.state().interval_ms, 3 * HOUR);
    h.pat();
    assert_eq!((h.state().missed, h.state().interval_ms), (0, HOUR));
}

#[test]
fn one_answer_token_holds_controls_and_leaves_all_rewards_untouched() {
    let db = FileDb::new();
    let mut h = Host::ready(&db, &selection(&[7]), T, 3);
    let s = h.show();
    h.advance(5000);
    assert_eq!(h.hold(1 | 8).remaining_ms, 10000);
    h.advance(10000);
    assert_eq!(h.hold(8).flags & HELD, HELD);
    h.advance(10000);
    assert_eq!(h.hold(4).remaining_ms, 10000);
    let before = (h.life(), db.identity());
    let a = h.send(h.input(YES, 1), 0);
    assert_ne!(a.token, s.token);
    assert_eq!((a.phase, a.kind, a.remaining_ms), (4, 3, 6000));
    assert_eq!(h.frame(0).event, Event::AnswerCozy.code());
    assert_eq!(h.frame(0).base.tile, 21);
    for op in [YES, LATER, EXPIRE, CANCEL] {
        h.send(
            Input {
                token: s.token,
                ..h.input(op, 0)
            },
            -7,
        );
        assert_eq!(h.state(), a);
    }
    h.send(h.input(YES, 0), -7);
    h.advance(1500);
    assert_eq!(h.frame(0).event, Event::Front.code());
    assert_eq!((h.life(), db.identity()), before);
    h.advance(4500);
    assert_eq!((h.event(EXPIRE).token, h.state().missed), (0, 0));
    assert_eq!((h.life(), db.identity()), before);
}
