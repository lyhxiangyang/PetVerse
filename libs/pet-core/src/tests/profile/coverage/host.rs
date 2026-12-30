use super::*;
use crate::api::{PvIdentity, SINGLE, pv_local_identity};
use std::ffi::CStr;

pub(super) struct Sample {
    pub at: u32,
    pub dt: u32,
    pub frame: PvFrameEx,
    pub support: u64,
    pub life: Option<PvLifeSnapshot>,
}

pub(super) struct Host<'a> {
    pub book: &'a Book,
    pub ctx: Handle,
    pub scene: String,
    pub size: f64,
    pub now: u32,
    pub utc: i64,
    pub samples: Vec<Sample>,
    pub rows: Vec<Value>,
    pub display: bool,
    inputs: Vec<Value>,
    initial: Value,
    file: FileDb,
}

impl Drop for Host<'_> {
    fn drop(&mut self) {
        unsafe { pv_close(self.ctx) };
    }
}

fn probe(path: &CStr) -> PvIdentity {
    let mut id = PvIdentity::default();
    assert_eq!(unsafe { pv_local_identity(path.as_ptr(), &mut id) }, 0);
    id
}

impl<'a> Host<'a> {
    // seed == 0 observes first entry itself, before any reopen.
    pub fn open(s: &Suite<'a>, scene: &str, seed: i64, adopted: i64, utc: i64) -> Self {
        Self::fixture(s, scene, seed, adopted, utc, None)
    }

    pub fn companion(s: &Suite<'a>, scene: &str, seed: i64, energy: u32, width: u32) -> Self {
        assert!(seed > 0);
        Self::fixture(s, scene, seed, T, T, Some((energy, width)))
    }

    fn fixture(
        s: &Suite<'a>,
        scene: &str,
        seed: i64,
        adopted: i64,
        utc: i64,
        companion: Option<(u32, u32)>,
    ) -> Self {
        let file = FileDb::new();
        let path = CString::new(file.0.to_str().unwrap()).unwrap();
        assert_eq!(probe(&path), PvIdentity::default());
        let ctx = s.book.pack.open(&path, SINGLE).unwrap();
        let mut h = Self {
            book: s.book,
            ctx,
            scene: scene.into(),
            size: s.size.into(),
            display: s.display,
            now: 0,
            utc,
            samples: vec![],
            rows: vec![],
            inputs: vec![],
            initial: json!({"adopt":adopted,"open":utc,"seed":seed}),
            file,
        };
        unsafe {
            assert_eq!(pv_life_sync(ctx, adopted, 0, 0), 0);
            assert_eq!(pv_adopt(ctx, c"合成".as_ptr()), 0);
        }
        let owner = identity(ctx);
        assert_eq!(h.book.text(1, 0), h.book.source["packId"]);
        assert_eq!(h.book.text(2, 0), h.book.source["version"]);
        assert_eq!(probe(&path), owner);
        assert_eq!(
            CStr::from_bytes_until_nul(&owner.pack_id)
                .unwrap()
                .to_str()
                .unwrap(),
            h.book.source["packId"]
        );
        if seed != 0 {
            assert_eq!(unsafe { pv_life_sync(ctx, adopted, 0, 8) }, 0);
            unsafe { pv_close(ctx) };
            h.ctx = std::ptr::null_mut();
            {
                let mut db = h.file.connect();
                let tx = db.transaction().unwrap();
                assert_eq!(tx.execute("UPDATE pet SET seed=?1", [seed]).unwrap(), 1);
                assert_eq!(
                    tx.execute("UPDATE pet_life SET rng_state=?1", [seed])
                        .unwrap(),
                    1
                );
                if let Some((energy, _)) = companion {
                    assert_eq!(
                        tx.execute("UPDATE pet SET mood=85, habit=12", []).unwrap(),
                        1
                    );
                    assert_eq!(
                        tx.execute("UPDATE pet_life SET play_habit=12, energy=?1", [energy])
                            .unwrap(),
                        1
                    );
                }
                tx.commit().unwrap();
            }
            assert_eq!(probe(&path), owner);
            h.ctx = s.book.pack.open(&path, SINGLE).unwrap();
            assert_eq!(identity(h.ctx).instance_id, owner.instance_id);
            h.sync(0);
            let life = h.life();
            if let Some((energy, _)) = companion {
                let drive = life.activity * 2 + 85 + energy;
                assert!(energy <= 24 || !(230..260).contains(&drive));
                assert_eq!(
                    (life.energy, life.mood, life.calm_habit, life.play_habit),
                    (energy, 85, 0, 12)
                );
                assert_eq!(
                    life.mind,
                    if energy <= 24 {
                        2
                    } else {
                        u32::from(drive >= 260)
                    }
                );
                assert_eq!((life.quiet_left_ms, life.reward_left_ms), (0, 0));
            } else {
                // The original adoption can have either mind. Stay outside
                // hysteresis even on a 45-minute pre-roll after reopening.
                assert!(life.activity <= 32 || life.activity >= 60);
                assert_eq!(life.mind, u32::from(life.activity >= 60));
            }
        }
        // First-entry drop is created by the first valid bounds. Resizing
        // an already airborne actor would instead produce ordinary land.
        if s.size == 104 {
            h.cmd(8);
        }
        h.bounds(companion.map_or(1000., |(_, width)| width.into()));
        assert_eq!(h.frame().base.size, h.size);
        h
    }

    pub fn report(&self) -> Value {
        json!({"scene":self.scene,"fixture":self.initial,"inputs":self.inputs,"rows":self.rows})
    }

    // Reopen the same settled identity without touching the saved database.
    pub fn restart(&mut self) {
        self.sync(0);
        let owner = identity(self.ctx);
        let before = self.life();
        self.sync(8);
        unsafe { pv_close(self.ctx) };
        self.ctx = std::ptr::null_mut();
        let path = CString::new(self.file.0.to_str().unwrap()).unwrap();
        self.ctx = self.book.pack.open(&path, SINGLE).unwrap();
        assert_eq!(identity(self.ctx).instance_id, owner.instance_id);
        self.sync(0);
        assert_eq!(self.life(), before);
        self.bounds(1000.);
        assert_eq!(self.frame().base.size, self.size);
        assert_eq!(self.support(), 0);
        self.note(
            "reopen",
            json!({"quiet":before.quiet_left_ms,"energy":before.energy}),
        );
    }

    pub fn body(&self) -> f64 {
        self.size * 5. / 6.
    }
    pub fn foot(&self) -> f64 {
        let m = &self.book.source;
        self.size * m["baseline"].as_f64().unwrap() / m["cell"].as_f64().unwrap()
    }
    pub fn floor(&self) -> f64 {
        720. - self.size
    }
    pub fn end(&self) -> f64 {
        1000. - self.size
    }

    pub fn note(&mut self, op: &str, data: Value) {
        self.inputs.push(json!({"at":self.now,"op":op,"data":data}));
    }

    pub fn frame(&self) -> PvFrameEx {
        step(self.ctx, 0)
    }
    pub fn support(&self) -> u64 {
        unsafe { pv_support(self.ctx) }
    }

    pub fn life(&self) -> PvLifeSnapshot {
        let mut life = PvLifeSnapshot::default();
        assert_eq!(unsafe { pv_life_snapshot(self.ctx, &mut life) }, 0);
        life
    }

    pub fn sync(&mut self, mask: u32) {
        assert_eq!(unsafe { pv_life_sync(self.ctx, self.utc, 0, mask) }, 0);
        self.note("life_sync", json!([self.utc, mask]));
    }

    pub fn sleep(&mut self, duration: i64) {
        self.sync(1);
        assert_eq!(self.frame().base.next_ms, 0);
        self.utc += duration;
        self.sync(0);
    }

    pub fn cmd(&mut self, id: u32) {
        assert_eq!(
            command(self.ctx, id),
            0,
            "{} command {id} at {}",
            self.scene,
            self.now
        );
        self.note("command", json!(id));
    }

    pub fn bounds(&mut self, width: f64) {
        unsafe { pv_bounds(self.ctx, 0., 0., width, 720.) };
        self.note("bounds", json!([0, 0, width, 720]));
    }

    pub fn windows(&mut self, windows: &[PvWindow]) {
        unsafe { pv_windows(self.ctx, windows.as_ptr(), windows.len() as u32) };
        self.note("windows", window_data(windows));
    }

    pub fn drag(&mut self, x: f64, y: f64) {
        unsafe { pv_drag(self.ctx, x, y) };
        self.note("drag", json!([x, y]));
        assert_ne!(self.frame().flags & flags::HELD, 0);
    }

    // Synthetic pointer endpoints, 48 awake ms apart, in logical points.
    // Derive release velocity from the actual displacement at the ABI.
    pub fn release(&mut self, x: f64, y: f64, dx: f64, dy: f64) {
        let x0 = x - dx * self.body() * 0.048;
        let y0 = y - dy * self.body() * 0.048;
        assert!((0.0..=self.end()).contains(&x0) && (0.0..=self.floor()).contains(&y0));
        self.drag(x0, y0);
        self.advance(48);
        self.drag(x, y);
        let (vx, vy) = ((x - x0) / 0.048, (y - y0) / 0.048);
        unsafe { pv_release_2d(self.ctx, vx, vy) };
        self.note("release_2d", json!([vx, vy]));
    }

    pub fn face(&mut self, left: bool) {
        self.release(
            450.,
            self.floor() - 0.4 * self.body(),
            if left { -8. } else { 8. },
            0.,
        );
        self.advance(800);
        assert_eq!(self.book.faces_left(self.frame().base.facing_left), left);
        assert_ne!(self.frame().flags & flags::IDLE, 0);
    }

    // Only for unobserved pre-rolls. Semantic deadlines are consumed by
    // the core. Never attribute the skipped interval to a displayed cell.
    pub fn skip(&mut self, dt: u32) {
        self.note("advance", json!(dt));
        self.now += dt;
        self.utc += i64::from(dt);
        step(self.ctx, dt);
    }

    pub fn delay(&self, f: &PvFrameEx) -> u32 {
        if self.display {
            // 16/17/17, with the phase anchored at trial start.
            (self.now / 50 * 50
                + match self.now % 50 {
                    0..=15 => 16,
                    16..=32 => 33,
                    _ => 50,
                })
                - self.now
        } else if f.base.next_ms > 0 {
            f.base.next_ms
        } else {
            u32::MAX
        }
    }

    pub fn sample(&mut self, dt: u32) {
        self.interval(self.frame(), dt);
    }

    fn interval(&mut self, frame: PvFrameEx, dt: u32) -> PvFrameEx {
        // Snapshot business state at event/transition boundaries only.
        let life = self
            .samples
            .last()
            .is_none_or(|s| {
                s.frame.event != frame.event
                    || s.frame.clip != frame.clip
                    || s.frame.flags & flags::TRANSITION != frame.flags & flags::TRANSITION
                    || s.frame.input_stamp != frame.input_stamp
                    || s.at + s.dt != self.now
            })
            .then(|| self.life());
        assert!(dt > 0);
        self.samples.push(Sample {
            at: self.now,
            dt,
            frame,
            support: self.support(),
            life,
        });
        self.now += dt;
        self.utc += i64::from(dt);
        step(self.ctx, dt)
    }

    pub fn advance(&mut self, ms: u32) {
        let end = self.now + ms;
        let mut frame = self.frame();
        while self.now < end {
            frame = self.interval(frame, self.delay(&frame).min(end - self.now));
        }
    }

    pub fn watch(&mut self, ms: u32, codes: &[u32]) {
        let first = self.samples.len();
        self.advance(ms);
        for &code in codes {
            self.claim(first, code, Value::Null);
        }
    }
}

pub(super) fn window_data(windows: &[PvWindow]) -> Value {
    Value::Array(
        windows
            .iter()
            .map(|w| json!([alias(w.id), w.left, w.top, w.right, w.bottom]))
            .collect(),
    )
}

pub(super) fn alias(id: u64) -> &'static str {
    match id {
        0 => "none",
        1 => "A",
        2 => "B",
        3 => "C",
        _ => panic!("unexpected support"),
    }
}
