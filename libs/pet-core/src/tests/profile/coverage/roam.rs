//! Answer the three synchronous requests and refresh only in flight.
//! No target, lift or contact is staged inside the simulation.
use super::*;
use crate::{
    flags::{ROAM_AIR, SCENE_DUE},
    pv_roam_scene,
};

fn scene(h: &mut Host, op: u32, windows: &[PvWindow]) {
    let data = if windows.is_empty() {
        std::ptr::null()
    } else {
        windows.as_ptr()
    };
    let result = unsafe { pv_roam_scene(h.ctx, epoch(h.ctx), op, data, windows.len() as u32) };
    assert_eq!(result, 0, "{} at {}", h.scene, h.now);
    h.note(
        "roam_scene",
        json!({"op":op,"windows":host::window_data(windows),"rc":result}),
    );
}

fn journey(h: &mut Host, hop: bool, left: bool) {
    let ready = if hop { 1604 } else { 1601 };
    let mut samples = Vec::new();
    // Frozen before READY. No retargeting to follow the animal in flight.
    let x = if left { 540. } else { 704. };
    let target = PvWindow {
        id: 1,
        left: x,
        right: x + 140.,
        top: if hop { 686. } else { 360. },
        bottom: 720.,
    };
    let mut fresh = 0;
    let mut takeoff = None;
    scene(h, 1, &[]);
    while h.support() == 0 {
        assert!(
            h.now < 60_000,
            "{} missed first window: {samples:?} {:?}",
            h.scene,
            h.frame()
        );
        let mut f = h.frame();
        if f.flags & SCENE_DUE != 0 {
            assert!(samples.len() < 3);
            samples.push(h.now);
            let before = h.life();
            scene(h, 3, &[target]);
            fresh = h.now;
            f = h.frame();
            assert_eq!(f.flags & SCENE_DUE, 0);
            match samples.len() {
                2 => assert_eq!(f.event, ready),
                3 => {
                    assert_eq!(f.event, ready + 1);
                    let cost = if hop { 6 } else { 10 };
                    assert_eq!(h.life().energy + cost, before.energy);
                    takeoff = Some(f.base.x);
                    h.note(
                        "takeoff",
                        json!([f.base.x, f.base.y, before.energy, h.life().energy]),
                    );
                }
                _ => (),
            }
        }
        let dt = h.delay(&f).min(60_000 - h.now);
        if f.flags & ROAM_AIR != 0 {
            assert_ne!(f.flags & flags::AIRBORNE, 0);
            assert!((ready + 1..=ready + 2).contains(&f.event));
            assert!(dt <= 17);
            if h.now + dt - fresh >= 80 {
                scene(h, 3, &[target]);
                fresh = h.now;
            }
        }
        h.sample(dt);
    }
    let slack = if h.display { 17 } else { 0 };
    assert_eq!(samples.len(), 3);
    assert!((350..=350 + slack).contains(&(samples[1] - samples[0])));
    assert!((620..=620 + slack).contains(&(samples[2] - samples[1])));
    let f = h.frame();
    assert_eq!((f.event, h.support()), (1117, 1));
    assert_eq!(f.flags & (ROAM_AIR | flags::AIRBORNE), 0);
    assert_eq!(f.base.x < takeoff.unwrap(), left);
    assert!((f.base.y + h.size * 250. / 256. - target.top).abs() < 1e-7);
    for event in ready..=ready + 2 {
        h.claim(0, event, json!({"due":samples,"target":"A","left":left}));
        assert!(
            h.samples
                .iter()
                .filter(|s| s.frame.event == event)
                .all(|s| s.frame.base.facing_left == u32::from(left))
        );
    }
    h.watch(350, &[1117]);
    assert_eq!((h.support(), h.life().quiet_left_ms), (1, 0));
}

// A DUE flag alone must never count as an autonomous performance.
// Same unmodified SINGLE packs, including while movement is reduced.
fn controls(s: &Suite) {
    let mut h = Host::open(s, "negative", 19, T, T);
    h.cmd(9);
    scene(&mut h, 1, &[]);
    h.advance(60_000);
    assert_eq!(h.frame().base.reduced, 1);
    assert!(
        h.samples
            .iter()
            .all(|s| s.frame.flags & (ROAM_AIR | SCENE_DUE) == 0 && s.frame.event < 1601)
    );
    h.cmd(10);
    while h.frame().flags & SCENE_DUE == 0 {
        assert!(h.now < 120_000);
        h.sample(h.delay(&h.frame()).min(120_000 - h.now));
    }
    h.advance(149);
    assert_eq!(h.frame().base.next_ms, 1);
    h.advance(1);
    let expired = h.frame();
    assert_eq!(expired.flags & (SCENE_DUE | ROAM_AIR), 0);
    assert_eq!(
        unsafe { pv_roam_scene(h.ctx, epoch(h.ctx), 3, std::ptr::null(), 0) },
        api::REJECTED
    );
    assert_eq!(h.frame(), expired);
    h.sleep(30 * 60_000 - 1);
    assert_eq!(h.life().flags & 3, 0);
}

pub(super) fn run(s: &mut Suite) {
    controls(s);
    for left in [true, false] {
        s.scene("fly", 19, |h| journey(h, false, left));
        s.scene("hop", 19, |h| journey(h, true, left));
    }
}
