//! Synthetic scenes, real input and sampling entry points. Nothing here
//! sets a mode, a contact, a decision deadline or an internal clock.
use super::{command, epoch, preview, step};
use crate::{
    Handle, PvFrameEx,
    flags::*,
    life::{PvLifeSnapshot, pv_life_snapshot},
    pv_adopt, pv_bounds, pv_close, pv_drag, pv_release_2d, pv_roam_scene, pv_support, pv_windows,
    windows::PvWindow,
};
use serde_json::{Value, json};
use std::ptr;

mod clock;
mod geometry;

const READY: u32 = 1;
const BUSY: u32 = 2;
const FRESH: u32 = 3;
const FAILED: u32 = 4;
const WINDOW: PvWindow = PvWindow {
    id: 10,
    left: 130.,
    top: 240.,
    right: 930.,
    bottom: 650.,
};

pub(super) fn fictional(fly: bool, hop: bool) -> Value {
    let mut data = json!({
        "schema":6, "packId":"816e7f32-bae4-4841-9941-26e321a2c457",
        "version":"7.1.4", "displayName":"纸舟", "defaultName":"小船",
        "cell":256, "baseline":250, "rows":2, "columns":8,
        "sha256":{"atlas.png":"00".repeat(32),"portrait.png":"11".repeat(32)},
        "actions":[{"id":"book","frames":[0],"fps":1,"loop":true}],
        "events":{"pose.base":"book"}
    });
    for (enabled, group, n) in [(hop, "hop", 7), (fly, "fly", 1)] {
        if !enabled {
            continue;
        }
        for (i, (state, ms)) in [("ready", 310), ("up", 90), ("down", 40)]
            .into_iter()
            .enumerate()
        {
            let tile = n + 2 * i;
            let id = format!("sail{tile}");
            data["events"][format!("roam.{group}.{state}")] = json!(id);
            data["actions"].as_array_mut().unwrap().push(json!({
                "id":id,"frames":[tile,tile+1],"ms":[ms,ms],"loop":state=="up"
            }));
        }
    }
    data
}

struct Host(Handle);
impl Drop for Host {
    fn drop(&mut self) {
        unsafe { pv_close(self.0) }
    }
}

impl Host {
    fn new(v: &Value, size: u32) -> Self {
        let ctx = preview(&serde_json::to_vec(v).unwrap());
        unsafe {
            assert_eq!(pv_adopt(ctx, c"模拟".as_ptr()), 0);
            pv_bounds(ctx, 0., 0., 1000., 720.);
        }
        if size == 104 {
            assert_eq!(command(ctx, 8), 0);
        }
        assert_eq!(command(ctx, 13), 0);
        let h = Self(ctx);
        h.send(READY, &[]);
        h
    }

    fn step(&self, ms: u32) -> PvFrameEx {
        step(self.0, ms)
    }
    fn life(&self) -> PvLifeSnapshot {
        let mut life = PvLifeSnapshot::default();
        assert_eq!(unsafe { pv_life_snapshot(self.0, &mut life) }, 0);
        life
    }
    fn send(&self, op: u32, rows: &[PvWindow]) {
        let ptr = if rows.is_empty() {
            ptr::null()
        } else {
            rows.as_ptr()
        };
        assert_eq!(
            unsafe { pv_roam_scene(self.0, epoch(self.0), op, ptr, rows.len() as u32) },
            0
        );
    }
    fn passive(&self, rows: &[PvWindow]) {
        unsafe { pv_windows(self.0, rows.as_ptr(), rows.len() as u32) }
    }
    fn support(&self) -> u64 {
        unsafe { pv_support(self.0) }
    }
    fn request(&self, wait: u32) {
        let f = self.step(wait - 1);
        assert_eq!(f.flags & SCENE_DUE, 0);
        let due = self.step(1);
        assert_ne!(due.flags & SCENE_DUE, 0);
        assert_eq!(self.step(0), due);
        assert_eq!(due.base.next_ms, 150);
    }
    fn probe(&self) {
        self.request(25000 + 100 * (100 - self.life().curiosity));
    }
    fn launch(&self, w: PvWindow, ready: u32) {
        self.probe();
        self.send(FRESH, &[w]);
        self.request(350);
        self.send(FRESH, &[w]);
        let prepared = self.step(0);
        assert_eq!(prepared.event, ready);
        assert_eq!(prepared.flags & AIRBORNE, 0);
        let energy = self.life().energy;
        self.request(620);
        assert_eq!(self.life().energy, energy);
        self.send(FRESH, &[w]);
        let start = self.step(0);
        assert_eq!(start.flags & (AIRBORNE | ROAM_AIR), AIRBORNE | ROAM_AIR);
        assert_eq!(start.event, ready + 1);
        assert_eq!(
            self.life().energy,
            energy - if ready == 1601 { 10 } else { 6 }
        );
    }

    fn arrive(&self, w: PvWindow, down: bool) {
        let mut f = self.step(0);
        let mut elapsed = 0;
        let mut sample = 0;
        let mut saw_down = false;
        while f.flags & ROAM_AIR != 0 {
            assert!(elapsed < 4500 && (1..=16).contains(&f.base.next_ms));
            let dt = f.base.next_ms;
            if elapsed + dt - sample >= 80 {
                self.send(FRESH, &[w]);
                sample = elapsed;
            }
            let last = f;
            f = self.step(dt);
            elapsed += dt;
            if matches!(f.event, 1603 | 1606) {
                saw_down = true;
            }
            assert!(f.base.y >= 0. && (f.base.x - last.base.x).abs() <= 0.85 * f.base.size);
            assert!((f.base.y - last.base.y).abs() < 0.3 * f.base.size);
        }
        assert_eq!(saw_down, down);
        assert_eq!(f.event, 1117);
        assert_eq!(self.support(), w.id);
        assert_eq!(f.base.y + f.base.size * 250. / 256., w.top);
        assert_eq!(self.life().quiet_left_ms, 0);
        assert_eq!(self.step(349).event, 1117);
        assert_eq!(self.step(1).event, 1000);
    }
}

#[test]
fn three_checks_arrive_return_and_ignore_the_original_window_even_when_it_moves() {
    for size in [96, 104] {
        for (top, fly, hop, ready) in [
            (240., true, false, 1601),
            (684., false, true, 1604),
            (684., true, true, 1604),
            (size as f64 * 250. / 256., true, true, 1601),
        ] {
            let h = Host::new(&fictional(fly, hop), size);
            let w = PvWindow {
                top,
                bottom: 710.,
                ..WINDOW
            };
            h.launch(w, ready);
            h.arrive(w, top > 110.);
            let dwell = h.step(0).base.next_ms;
            assert!((35000..=75000).contains(&dwell));
            h.step(dwell - 1);
            h.passive(&[w]);
            h.step(2000);
            assert_eq!(h.support(), w.id, "missing refresh must not launch");
            h.passive(&[w]);
            assert_eq!(h.support(), 0);
            let f = h.step(0);
            assert_eq!(f.flags & (AIRBORNE | ROAM_AIR), AIRBORNE);
            h.passive(&[]);
            let moved = PvWindow {
                top: top + 25.,
                bottom: 780.,
                ..w
            };
            h.passive(&[moved]);
            let end = h.step(5000);
            assert_eq!(h.support(), 0);
            assert_eq!(end.base.y, 720. - f.base.size);
            assert_eq!(h.life().quiet_left_ms, 0);
        }
    }
}

#[test]
fn samples_are_single_use_and_bounded_by_epoch_and_deadline() {
    for which in 0..3 {
        let h = Host::new(&fictional(true, false), 96);
        h.probe();
        let ctx = h.0;
        let id = epoch(ctx);
        for wait in [350, 620].into_iter().take(which) {
            h.send(FRESH, &[WINDOW]);
            assert_eq!(unsafe { pv_roam_scene(ctx, id, FRESH, &WINDOW, 1) }, -7);
            h.request(wait);
        }
        let f = h.step(0);
        assert_eq!(
            unsafe { pv_roam_scene(ctx, id + 1, FAILED, ptr::null(), 0) },
            -14
        );
        assert_eq!(h.step(0), f);
        h.passive(&[WINDOW]);
        assert_eq!(h.step(149).base.next_ms, 1);
        let expired = h.step(1);
        assert_eq!(expired.flags & (SCENE_DUE | AIRBORNE), 0);
        assert_eq!(expired.base.next_ms, 30000);
        assert_eq!(unsafe { pv_roam_scene(ctx, id, FRESH, &WINDOW, 1) }, -7);
        h.request(30000);
        h.send(FAILED, &[]);
        assert_eq!(h.step(0).base.next_ms, 30000);
    }
}

#[test]
fn stale_or_invalid_geometry_cannot_catch_even_after_crossing_the_old_edge() {
    for dt in [0, 80, 150, 151, 200] {
        let h = Host::new(&fictional(true, false), 96);
        h.launch(WINDOW, 1601);
        let first = h.step(dt);
        assert_eq!(first.flags & ROAM_AIR != 0, dt <= 150);
        if dt <= 150 {
            h.send(FRESH, &[WINDOW]);
            assert_ne!(h.step(150).flags & ROAM_AIR, 0);
            assert_eq!(h.step(1).flags & ROAM_AIR, 0);
        }
        assert_eq!(h.step(3000).base.y, 624.);
        assert_eq!(h.support(), 0);
    }
    for fail in 0..5 {
        let h = Host::new(&fictional(true, false), 96);
        h.launch(WINDOW, 1601);
        while h.step(0).event == 1602 {
            h.send(FRESH, &[WINDOW]);
            h.step(80);
        }
        let before = h.step(0);
        let invalid = PvWindow { id: 0, ..WINDOW };
        let id = epoch(h.0);
        match fail {
            0 => h.send(FAILED, &[]),
            1 => assert_eq!(unsafe { pv_roam_scene(h.0, id, FRESH, ptr::null(), 1) }, -1),
            2 => assert_eq!(unsafe { pv_roam_scene(h.0, id, FRESH, &invalid, 1) }, -1),
            3 => assert_eq!(
                unsafe { pv_roam_scene(h.0, id, FRESH, [WINDOW, WINDOW].as_ptr(), 2) },
                -1
            ),
            _ => assert_eq!(
                unsafe { pv_roam_scene(h.0, id, FRESH, ptr::null(), 256) },
                -1
            ),
        }
        let dropped = h.step(0);
        assert_eq!(dropped.flags & ROAM_AIR, 0);
        assert_eq!(
            (before.base.x, before.base.y),
            (dropped.base.x, dropped.base.y)
        );
        h.step(3000);
        assert_eq!(h.support(), 0);
    }
}

#[test]
fn no_lift_no_timer_and_unreachable_ledge_does_not_enable_a_hop() {
    for glide in [false, true] {
        let mut data = fictional(false, false);
        if glide {
            data["events"]["air.glide"] = json!("sail");
            data["actions"]
                .as_array_mut()
                .unwrap()
                .push(json!({"id":"sail","frames":[1,2],"fps":10,"loop":true}));
        }
        let h = Host::new(&data, 96);
        assert_eq!(h.step(600000).base.next_ms, 0);
    }
    let h = Host::new(&fictional(false, true), 96);
    h.probe();
    h.send(FRESH, &[WINDOW]);
    assert_eq!(h.step(0).base.next_ms, 30000);
    h.request(30000);
    h.send(FRESH, &[]);
    h.send(BUSY, &[]);
    assert_eq!(h.step(40000).base.next_ms, 0);
    h.send(READY, &[]);
    assert_eq!(h.step(0).base.next_ms, 30000);
}

#[test]
fn preparation_is_interruptible_and_hover_in_flight_does_not_drop_the_actor() {
    let h = Host::new(&fictional(true, true), 96);
    h.probe();
    h.send(FRESH, &[WINDOW]);
    h.request(350);
    h.send(FRESH, &[WINDOW]);
    assert_eq!(h.step(250).event, 1601);
    let before = h.life().energy;
    assert_eq!(command(h.0, 14), 0);
    assert_eq!(h.step(0).event, 1000);
    assert_eq!(h.life().energy, before);
    assert_eq!(command(h.0, 15), 0);
    assert_eq!(h.step(0).base.next_ms, 30000);
    let h = Host::new(&fictional(true, true), 96);
    h.launch(WINDOW, 1601);
    assert_eq!(command(h.0, 14), 0);
    h.send(BUSY, &[]);
    assert_ne!(h.step(80).flags & ROAM_AIR, 0);
    unsafe { pv_drag(h.0, 500., 300.) };
    assert_ne!(h.step(0).flags & HELD, 0);
    unsafe { pv_release_2d(h.0, 0., 0.) };
    h.step(1000);
    assert!(h.life().quiet_left_ms > 299000);
}

#[test]
fn both_bundled_packs_reach_a_normal_window_without_input() {
    use crate::pack::{BUNDLED, Pack, QINGYA};
    use crate::pet::Pet;
    use crate::tests::motion::{AREA, pet};
    use std::sync::Arc;
    for data in [BUNDLED, QINGYA] {
        let pack = Arc::new(Pack::parse(data).unwrap());
        for size in [96, 104] {
            for seed in [11, 19] {
                let mut profile = pet(seed).profile;
                profile.prefs.size = size;
                let mut p = Pet::with_pack(profile, Some(AREA), true, pack.clone());
                p.roam_enabled(true);
                let mut ms = 0;
                let mut reads = 0;
                let mut sample = 0;
                let mut last = 0;
                let mut phases = Vec::new();
                let mut idle = false;
                while ms <= 60000 && p.support() == 0 {
                    let f = p.display();
                    if f.event != last {
                        eprintln!(
                            "{} size={size} seed={seed} {ms}ms event={} tile={} physical={}",
                            pack.default_name(),
                            f.event,
                            f.base.tile,
                            f.physical
                        );
                        last = f.event;
                        if f.event >= 1601 {
                            phases.push(last);
                        }
                        idle |= (1201..=1209).contains(&last) && ms < 5000;
                    }
                    if f.flags & SCENE_DUE != 0 {
                        reads += 1;
                        p.scene(Some(&[WINDOW]));
                        sample = ms;
                        continue;
                    }
                    let dt = f.base.next_ms;
                    assert!(dt > 0);
                    if f.flags & ROAM_AIR != 0 && ms + dt - sample >= 80 {
                        p.scene(Some(&[WINDOW]));
                        sample = ms;
                    }
                    ms += dt;
                    p.advance(dt);
                }
                assert!(idle);
                assert_eq!(reads, 3);
                assert_eq!(phases, [1601, 1602, 1603]);
                assert_eq!(p.support(), WINDOW.id);
                assert_eq!(p.display().event, 1117);
                assert!((25_000..=60_000).contains(&ms));
                eprintln!(
                    "{} size={size} seed={seed} {ms}ms landed",
                    pack.default_name()
                );
            }
        }
    }
}

#[test]
fn resets_land_neutrally_but_real_loss_keeps_the_impact() {
    for operation in [5, 8, 9, 11, 0, 1] {
        let h = Host::new(&fictional(true, false), 96);
        h.launch(WINDOW, 1601);
        for _ in 0..9 {
            h.send(FRESH, &[WINDOW]);
            h.step(80);
        }
        let before = h.step(0);
        assert!(before.base.y < 300.);
        match operation {
            0 => h.send(FAILED, &[]),
            1 => h.send(FRESH, &[]),
            _ => assert_eq!(command(h.0, operation), 0),
        }
        let mut f = h.step(0);
        assert_eq!(f.flags & (AIRBORNE | ROAM_AIR), AIRBORNE);
        let delta = before.base.size - f.base.size;
        assert_eq!(
            (f.base.x, f.base.y),
            (before.base.x + delta / 2., before.base.y + delta)
        );
        for _ in 0..300 {
            let previous = f;
            f = h.step(10);
            assert_eq!(f.base.x, previous.base.x);
            assert!(f.base.y >= previous.base.y && f.base.y + f.base.size <= 720.);
            if f.flags & AIRBORNE == 0 {
                break;
            }
        }
        assert_eq!(h.support(), 0);
        assert_eq!(f.base.y + f.base.size, 720.);
        assert_eq!(f.event, if operation <= 1 { 1119 } else { 1009 });
        assert_eq!(f.base.reduced, u32::from(operation == 9));
    }
}
