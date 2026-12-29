//! Minimal serial host for the ABI regressions. Every handle owns a fresh
//! in-memory database and is closed even if an assertion fails.
use crate::{
    Handle, PvFrameEx, api,
    life::{PvLifeSnapshot, pv_life_snapshot, pv_life_sync},
    pv_adopt, pv_bounds, pv_close, pv_drag, pv_release_2d, pv_support, pv_windows,
    tests::{TestPack, command, epoch, open_local, step},
    windows::PvWindow,
};
use serde_json::Value;

pub const NOW: i64 = 1_704_067_200_000;

pub struct Replay(pub Handle);

impl Drop for Replay {
    fn drop(&mut self) {
        unsafe { pv_close(self.0) }
    }
}

impl Replay {
    pub fn local() -> Self {
        Self::adopt(open_local())
    }

    pub fn preview(manifest: &Value) -> Self {
        let pack = TestPack::new(&serde_json::to_vec(manifest).unwrap());
        Self::with_pack(&pack)
    }

    pub fn with_pack(pack: &TestPack) -> Self {
        Self::adopt(pack.open(c":memory:", api::PREVIEW).unwrap())
    }

    fn adopt(ctx: Handle) -> Self {
        assert!(!ctx.is_null());
        let host = Self(ctx);
        unsafe {
            assert_eq!(pv_life_sync(ctx, NOW, 0, 0), 0);
            assert_eq!(pv_adopt(ctx, c"合成".as_ptr()), 0);
        }
        host.bounds();
        host
    }

    pub fn bounds(&self) {
        unsafe { pv_bounds(self.0, 0., 0., 1000., 720.) }
    }

    pub fn step(&self, elapsed: u32) -> PvFrameEx {
        let f = step(self.0, elapsed);
        assert_eq!(
            step(self.0, 0),
            f,
            "a zero step changed the displayed frame"
        );
        assert_eq!(
            (f.reserved, f.base.adopted, f.base.action),
            (0, 1, f.clip + 1)
        );
        assert_ne!(f.input_stamp, 0);
        f
    }

    pub fn life(&self) -> PvLifeSnapshot {
        let mut life = PvLifeSnapshot::default();
        assert_eq!(unsafe { pv_life_snapshot(self.0, &mut life) }, 0);
        life
    }

    pub fn command(&self, id: u32) {
        assert_eq!(command(self.0, id), 0, "command {id}");
    }

    pub fn perform(&self, index: u32) {
        assert_eq!(unsafe { api::pv_perform(self.0, epoch(self.0), index) }, 0);
    }

    pub fn drag(&self, x: f64, y: f64) {
        unsafe { pv_drag(self.0, x, y) }
    }

    pub fn release(&self, x: f64, y: f64, vx: f64, vy: f64) {
        self.drag(x, y);
        unsafe { pv_release_2d(self.0, vx, vy) }
    }

    pub fn windows(&self, windows: &[PvWindow]) {
        unsafe { pv_windows(self.0, windows.as_ptr(), windows.len() as u32) }
    }

    pub fn support(&self) -> u64 {
        unsafe { pv_support(self.0) }
    }

    pub fn probe(&self, f: &PvFrameEx, u: f64, v: f64) -> u64 {
        unsafe { api::pv_probe_touch_v2(self.0, f, u, v) }
    }

    pub fn intent(&self, f: &PvFrameEx, intent: u32) -> u64 {
        unsafe { api::pv_probe_intent(self.0, f, intent) }
    }

    pub fn commit(&self, ticket: u64) -> i32 {
        assert_ne!(ticket, 0);
        unsafe { api::pv_commit_touch(self.0, ticket) }
    }
}
