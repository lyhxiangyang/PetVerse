//! The recorded row is the view BEFORE the operation in its last column.
//! dt > 0 advances time. A zero row performs one synchronous input or
//! terminates the trace. No invisible pre-roll or skipped intervals.
use super::*;
use std::collections::BTreeMap;

#[derive(Clone, Copy, Debug, PartialEq)]
pub(super) struct View {
    pub f: PvFrameEx,
    pub c: State,
    pub l: Bank,
    pub support: u64,
    pub life: PvLifeSnapshot,
}

impl View {
    fn read(h: &Host) -> Self {
        let f = h.frame();
        let c = read(h.ctx);
        let l = ledge::state(h);
        let life = h.life();
        let support = h.support();
        chain::empty(h);
        assert_eq!(f.base.mood, life.mood);
        assert_eq!(
            (f.base.size, f.base.action, f.base.adopted, f.reserved),
            (h.size, f.clip + 1, 1, 0)
        );
        assert_ne!(f.input_stamp, 0);
        assert_eq!(l.phase == 4, f.flags & flags::CROSS_AIR != 0);
        assert_eq!(
            matches!(l.phase, 3 | 5 | 7),
            f.flags & flags::LEDGE_DUE != 0
        );
        if c.phase != 0 {
            assert_eq!((l.phase, support), (0, 0));
            assert_eq!(
                f.flags
                    & (flags::TRANSITION
                        | flags::INVITING
                        | flags::HOVER_PENDING
                        | flags::HOVER_GREETING
                        | flags::AIRBORNE
                        | flags::SCENE_DUE),
                0
            );
            assert_eq!((f.base.y, life.quiet_left_ms), (h.floor(), 0));
        }
        Self {
            f,
            c,
            l,
            support,
            life,
        }
    }
}

// Tuples keep the 60 Hz export compact. Each full frame references a
// (physical,flip) raster, cropped from the actual atlas during export.
type Tick = (
    u32,
    u32,
    [f64; 3],
    [u32; 15],
    u64,
    [u32; 5],
    [u32; 5],
    [u32; 12],
    Value,
);

#[derive(Default)]
struct Trace {
    ids: BTreeMap<u64, u32>,
    drawings: BTreeMap<(u32, u32), String>,
    ticks: Vec<Tick>,
}

impl Trace {
    // Compare opaque values by equality only. Never log a raw ticket,
    // generation, input stamp, instance identifier or profile path.
    fn id(&mut self, value: u64) -> u32 {
        if value == 0 {
            return 0;
        }
        let next = self.ids.len() as u32 + 1;
        *self.ids.entry(value).or_insert(next)
    }

    fn record(&mut self, h: &Host, v: View, dt: u32, op: Value) {
        let View {
            f,
            c,
            l,
            support,
            life: p,
        } = v;
        let b = f.base;
        self.drawings
            .entry((f.physical, b.facing_left))
            .or_insert_with(|| h.book.draw(&f, None).unwrap());
        let stamp = self.id(f.input_stamp);
        let token = self.id(c.token);
        let bank = self.id(l.token);
        self.ticks.push((
            h.now,
            dt,
            [b.x, b.y, b.size],
            [
                b.action,
                b.tile,
                b.facing_left,
                b.next_ms,
                b.mood,
                b.adopted,
                b.paused,
                b.reduced,
                f.physical,
                f.clip,
                f.flags,
                f.zone_set,
                f.event,
                f.reserved,
                stamp,
            ],
            support,
            [token, c.phase, c.enabled, c.left_ms, c.count],
            [bank, l.phase, l.directions, l.contact_ms, l.reserved],
            [
                p.days,
                p.phase,
                p.activity,
                p.curiosity,
                p.mood,
                p.energy,
                p.calm_habit,
                p.play_habit,
                p.mind,
                p.flags,
                p.quiet_left_ms,
                p.reward_left_ms,
            ],
            op,
        ));
    }
}

pub(super) struct Player<'a> {
    pub h: Host<'a>,
    pub rows: Vec<PvWindow>,
    pub seed: i64,
    width: u32,
    sample_at: u32,
    fresh: u32,
    trace: Option<Trace>,
}

impl<'a> Player<'a> {
    pub fn open(
        s: &Suite<'a>,
        scene: &str,
        seed: i64,
        energy: u32,
        width: u32,
        rows: Vec<PvWindow>,
        capture: bool,
    ) -> Self {
        let h = Host::companion(s, scene, seed, energy, width);
        assert_eq!(read(h.ctx), State::default());
        let trace =
            (capture && std::env::var_os("PV_EVENT_COVERAGE").is_some()).then(Trace::default);
        Self {
            h,
            seed,
            width,
            rows,
            sample_at: 0,
            fresh: 0,
            trace,
        }
    }

    pub fn enable(&mut self, banks: bool, mask: u32) {
        let start = self.view();
        chain::enable(&mut self.h);
        self.note(start, 0, json!(["chain", 1]));
        if banks {
            self.bank(2);
        }
        let before = self.view();
        let ctx = self.h.ctx;
        let (rc, out) = send(ctx, epoch(ctx), 0, 2, mask, None);
        assert_eq!(rc, 0);
        let enabled = if banks { mask } else { mask & 6 };
        assert_eq!(
            out,
            State {
                enabled,
                ..State::default()
            }
        );
        assert_eq!(out, read(ctx));
        self.note(before, 0, json!(["enable", mask]));
        self.roam(1);
    }

    pub fn view(&self) -> View {
        View::read(&self.h)
    }

    fn id(&mut self, value: u64) -> u32 {
        self.trace.as_mut().map_or(0, |t| t.id(value))
    }

    fn note(&mut self, v: View, dt: u32, op: Value) {
        if let Some(trace) = &mut self.trace {
            trace.record(&self.h, v, dt, op);
        }
    }

    pub fn finish(mut self, left: bool, dump: &mut String) {
        let last = self.view();
        assert_eq!((last.c.phase, last.l.phase, last.support), (0, 0, 0));
        self.note(last, 0, Value::Null);
        let h = &self.h;
        println!(
            "natural {} {} {} {} left={left} seed={} end={}",
            h.book.name, h.size, h.display, h.scene, self.seed, h.now
        );
        let Some(t) = self.trace else { return };
        let draws: Vec<_> = t
            .drawings
            .into_iter()
            .map(|((cell, flip), sha)| (cell, flip, sha))
            .collect();
        let mut record=json!({
            "format":1,"core":env!("CARGO_PKG_VERSION"),"api":pv_companion_api_version(),
            "pack":h.book.name,"manifest":h.book.digest,"atlas":h.book.source["sha256"]["atlas.png"],
            "size":h.size as u32,"clock":if h.display {"60hz"} else {"next"},"scene":h.scene,"left":left,
            "fixture":{"adopt":T,"open":T,"seed":self.seed,"rng":self.seed,"energy":90,"mood":85,
                "habit":12,"play":12,"bounds":[0,0,self.width,720],"sizeCommand":if h.size==104. {8} else {0}},
            "windows":host::window_data(&self.rows),"rasters":draws,
        }).to_string();
        assert_eq!(record.pop(), Some('}'));
        dump.push_str(&record);
        dump.push_str(",\"ticks\":");
        dump.push_str(&serde_json::to_string(&t.ticks).unwrap());
        dump.push_str("}\n");
    }

    pub fn roam(&mut self, op: u32) {
        let before = self.view();
        let rows = if op == 3 {
            self.fresh = self.h.now;
            self.rows.as_slice()
        } else {
            &[]
        };
        roam::scene(&mut self.h, op, rows);
        self.note(before, 0, json!(["roam", op]));
    }

    pub fn bank(&mut self, op: u32) -> Bank {
        let before = self.view();
        let token = if matches!(op, 10 | 11) {
            before.l.token
        } else {
            0
        };
        let rows = if op == 2 || before.l.phase == 5 {
            &[]
        } else {
            self.rows.as_slice()
        };
        let (rc, out) = ledge::send(&self.h, token, op, rows);
        assert_eq!(
            rc, 0,
            "{} ledge {op} at {} from {:?}",
            self.h.scene, self.h.now, before.l
        );
        assert_eq!(out, ledge::state(&self.h));
        if matches!(op, 5 | 10) {
            self.sample_at = self.h.now + 200;
        }
        if matches!(op, 10 | 11) {
            self.fresh = self.h.now;
        }
        let id = self.id(token);
        self.note(before, 0, json!(["ledge", op, id]));
        out
    }

    fn elapsed(&mut self, v: View, dt: u32) {
        assert!(dt > 0);
        self.note(v, dt, Value::Null);
        step(self.h.ctx, dt);
        self.h.now += dt;
        self.h.utc += i64::from(dt);
    }

    // Process at most one synchronous request before giving the test a
    // chance to inspect its result. VERIFY replaces this tick's SAMPLE.
    pub fn tick(&mut self, end: u32) {
        let now = self.h.now;
        let v = self.view();
        assert!(
            now < end,
            "{} seed={} at {now}: {v:?}",
            self.h.scene,
            self.seed
        );
        if v.f.flags & flags::SCENE_DUE != 0 {
            self.roam(3);
            assert_eq!(self.h.frame().flags & flags::SCENE_DUE, 0);
            return;
        }
        if v.f.flags & flags::LEDGE_DUE != 0 {
            assert!(matches!(v.l.phase, 3 | 5 | 7));
            self.bank(10);
            return;
        }
        if v.support != 0 && now >= self.sample_at {
            self.bank(5);
            return;
        }
        let mut dt = self.h.delay(&v.f).min(end - now);
        if v.support != 0 {
            dt = dt.min(self.sample_at - now);
        }
        if matches!(v.c.phase, BUBBLE | INVITE | LISTEN) {
            dt = dt.min(50);
        }
        let age = now + dt - self.fresh;
        if v.f.flags & flags::ROAM_AIR != 0 && age >= 80 {
            self.roam(3);
        } else if v.l.phase == 4 && (age >= 80 || (v.l.contact_ms != 0 && dt >= v.l.contact_ms)) {
            self.bank(11);
        } else if v.f.flags & flags::AIRBORNE != 0
            && v.f.flags & flags::ROAM_AIR == 0
            && v.l.phase != 4
            && age >= 100
        {
            self.h.windows(&self.rows);
            self.note(v, 0, json!(["windows"]));
            self.fresh = now;
        }
        self.elapsed(self.view(), dt);
    }

    pub fn advance(&mut self, ms: u32) {
        let end = self.h.now + ms;
        while self.h.now < end {
            self.tick(end);
        }
    }

    pub fn press(&mut self, arg: u32, debt: u32) -> u64 {
        let v = self.view();
        assert!(debt <= 100 && debt < v.c.left_ms);
        let ctx = self.h.ctx;
        let point = anchor(&v.f);
        assert_eq!(v.f.event, 1000);
        self.h.book.draw(&v.f, Some(point));
        let (rc, after) = send(ctx, epoch(ctx), v.c.token, 5, arg, Some((&v.f, point)));
        assert_eq!(rc, 0);
        let ticket = after.ticket;
        assert_ne!(ticket, v.c.token);
        assert_eq!(State { ticket: 0, ..after }, read(ctx));
        let phase = self.id(v.c.token);
        let id = self.id(ticket);
        self.note(v, 0, json!(["press", phase, arg, point, debt, id]));
        if debt > 0 {
            self.elapsed(self.view(), debt);
        }
        ticket
    }

    pub fn up(&mut self, ticket: u64) {
        let id = self.id(ticket);
        self.note(self.view(), 0, json!(["up", id]));
    }

    pub fn commit(&mut self, ticket: u64) -> i32 {
        let v = self.view();
        let rc = unsafe { api::pv_commit_touch(self.h.ctx, ticket) };
        let id = self.id(ticket);
        self.note(v, 0, json!(["commit", id, rc]));
        rc
    }
}
