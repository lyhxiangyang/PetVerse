use super::*;
use crate::{api, life::pv_life_sync, tests::motion::NOW};

#[test]
fn busy_or_held_time_is_never_charged_and_empty_scans_remain_bounded() {
    let h = Host::new(&fictional(true, true), 96);
    let due = 25000 + 100 * (100 - h.life().curiosity);
    h.step(due - 100);
    h.send(BUSY, &[]);
    h.send(BUSY, &[]);
    assert_eq!(h.step(600000).base.next_ms, 0);
    h.send(READY, &[]);
    h.send(READY, &[]);
    assert_eq!(h.step(0).base.next_ms, 100);
    h.request(100);
    h.send(BUSY, &[]);
    assert_eq!(h.step(0).base.next_ms, 0);
    h.send(READY, &[]);
    assert_eq!(h.step(0).base.next_ms, 30000);
    let mut reads = 0;
    for _ in 0..20 {
        h.request(30000);
        h.send(FRESH, &[]);
        reads += 1;
        assert_eq!(h.step(0).base.next_ms, 30000);
    }
    assert_eq!(reads, 20);
    for (fly, width, height) in [
        (true, 104., 720.),
        (true, 1000., 119.),
        (false, 1000., 143.),
    ] {
        let h = Host::new(&fictional(fly, true), 96);
        unsafe { pv_bounds(h.0, 0., 0., width, height) };
        assert_eq!(h.step(600000).base.next_ms, 0);
    }
}

#[test]
fn hidden_intervals_freeze_motion_and_cannot_complete_preparation() {
    for mask in [1, 2, 4, 16] {
        for flying in [false, true] {
            let h = Host::new(&fictional(true, false), 96);
            if flying {
                h.launch(WINDOW, 1601);
                for _ in 0..8 {
                    h.send(FRESH, &[WINDOW]);
                    h.step(80);
                }
            } else {
                h.probe();
                h.send(FRESH, &[WINDOW]);
                h.request(350);
                h.send(FRESH, &[WINDOW]);
                h.step(619);
            }
            let before = h.step(0);
            assert_eq!(unsafe { pv_life_sync(h.0, NOW, 0, mask) }, 0);
            let frozen = h.step(0);
            assert_eq!((frozen.flags, frozen.base.next_ms), (0, 0));
            assert_eq!(
                (frozen.base.x, frozen.base.y),
                (before.base.x, before.base.y)
            );
            assert_eq!(h.step(600000), frozen);
            assert_eq!(unsafe { pv_life_sync(h.0, NOW + 600000, 0, 0) }, 0);
            let resumed = h.step(0);
            assert_eq!(
                resumed.flags & (AIRBORNE | ROAM_AIR | SCENE_DUE),
                if flying { AIRBORNE } else { 0 }
            );
            assert_eq!(h.step(4000).base.y, 624.);
            assert_eq!(h.support(), 0);
        }
    }
}

#[test]
fn a_stale_sample_cannot_land_one_millisecond_late() {
    let w = PvWindow {
        top: 686.,
        left: 0.,
        right: 1000.,
        bottom: 710.,
        ..WINDOW
    };
    let d = (624. - (w.top - crate::windows::foot(96.))) / 80.;
    let end = ((24_f64.sqrt() + (24. - 40. * d).sqrt()) * 50.).ceil() as u32;
    for (age, refresh, lands) in [(150, false, true), (151, false, false), (151, true, true)] {
        let h = Host::new(&fictional(false, true), 96);
        h.launch(w, 1604);
        let mut left = end - age;
        while left > 0 {
            let dt = left.min(80);
            h.send(FRESH, &[w]);
            h.step(dt);
            left -= dt;
        }
        h.send(FRESH, &[w]);
        let before = h.step(80);
        assert_eq!(before.event, 1606);
        h.passive(&[w]); // a passive snapshot cannot extend the lease
        for _ in 0..4 {
            assert_eq!(h.step(0), before);
        }
        if refresh {
            h.send(FRESH, &[w]);
        }
        let f = h.step(age - 80);
        assert_eq!(f.flags & ROAM_AIR, 0);
        assert_eq!(h.support(), if lands { w.id } else { 0 });
        if lands {
            assert_eq!(f.event, 1117);
            assert_eq!(f.base.y, w.top - crate::windows::foot(96.));
        } else {
            assert_ne!(f.flags & AIRBORNE, 0);
            assert_eq!(h.step(3000).base.y, 624.);
        }
    }
}

#[test]
fn a_restored_clock_charges_only_after_recovery_even_without_idle_clips() {
    use crate::{
        pack::Pack,
        pet::Pet,
        store::LifeRecord,
        tests::motion::{AREA, pet},
    };
    use std::sync::Arc;
    let pack =
        Arc::new(Pack::parse(&serde_json::to_vec(&fictional(true, false)).unwrap()).unwrap());
    for (energy, mind, credit, recovery) in [
        (24, 0, 0, 21000),
        (34, 0, 0, 2000),
        (44, 2, 500, 750),
        (35, 0, 0, 0),
    ] {
        let profile = pet(71).profile;
        let mut life = LifeRecord::new(profile.seed, 1);
        life.energy = energy;
        life.mind = mind;
        life.rest_ms = credit;
        let mut p = Pet::restore(profile, life, Some(AREA), false, pack.clone());
        p.roam_enabled(true);
        let due = 25000 + 100 * (100 - p.snapshot(false).curiosity);
        if recovery > 0 {
            assert_eq!(p.frame().next_ms, recovery);
            p.advance(recovery - 1);
            assert_eq!(p.frame().next_ms, 1);
            p.advance(1);
        }
        assert_eq!(p.frame().next_ms, due);
        p.advance(due - 1);
        assert_eq!(p.display().flags & SCENE_DUE, 0);
        p.advance(1);
        assert_ne!(p.display().flags & SCENE_DUE, 0);
    }
}

#[test]
fn a_valid_press_consumes_the_due_request_and_respects_the_original_ticket() {
    let mut v = fictional(true, false);
    v["actions"]
        .as_array_mut()
        .unwrap()
        .push(json!({"id":"pat","frames":[13,14],"fps":4}));
    v["events"]["touch.pat"] = json!("pat");
    let h = Host::new(&v, 96);
    let initial = h.step(0);
    h.probe();
    let due = h.step(0);
    assert_eq!(due.flags ^ initial.flags, SCENE_DUE);
    let mut wrong = due;
    wrong.flags ^= CAN_RUN;
    assert_eq!(unsafe { api::pv_probe_touch_v2(h.0, &wrong, 0.5, 0.5) }, 0);
    assert_eq!(h.step(0), due);
    h.send(BUSY, &[]);
    let ticket = unsafe { api::pv_probe_touch_v2(h.0, &due, 0.5, 0.5) };
    assert_ne!(ticket, 0);
    h.send(READY, &[]);
    assert_eq!(h.step(32000).base.next_ms, 0);
    assert_eq!(
        unsafe { pv_roam_scene(h.0, epoch(h.0), FRESH, &WINDOW, 1) },
        -7
    );
    assert_eq!(unsafe { api::pv_commit_touch(h.0, ticket) }, 0);
    assert_eq!(h.step(0).event, 1013);
    assert!(unsafe { api::pv_commit_touch(h.0, ticket) } < 0);
    h.step(700);
    h.request(30000);
    let ticket = unsafe { api::pv_probe_touch_v2(h.0, &h.step(0), 0.5, 0.5) };
    assert_ne!(ticket, 0);
    assert_eq!(h.step(0).flags & SCENE_DUE, 0);
    unsafe { api::pv_cancel_touch(h.0, ticket) };
    assert_eq!(h.step(0).base.next_ms, 30000);
}

#[test]
fn a_manual_perch_stays_protected_and_follows_for_five_minutes() {
    for perched in [false, true] {
        let h = Host::new(&fictional(true, true), 96);
        let start = h.step(0).base.next_ms;
        h.passive(&[WINDOW]);
        let y = if perched {
            WINDOW.top - crate::windows::foot(96.)
        } else {
            624.
        };
        unsafe {
            pv_drag(h.0, 400., y);
            pv_release_2d(h.0, 0., 0.);
        }
        assert_eq!(h.life().quiet_left_ms, 300350);
        let f = h.step(350);
        assert_eq!(f.base.next_ms, 300000);
        h.step(299999);
        let moved = PvWindow {
            left: WINDOW.left + 20.,
            right: WINDOW.right + 20.,
            ..WINDOW
        };
        h.passive(&[moved]);
        assert_eq!(h.support(), if perched { WINDOW.id } else { 0 });
        let last = h.step(0);
        assert_eq!(
            (last.base.x, last.base.next_ms),
            (if perched { 420. } else { 400. }, 1)
        );
        let awake = h.step(1);
        assert_eq!(awake.flags & (SCENE_DUE | ROAM_AIR | AIRBORNE), 0);
        assert_eq!(h.life().quiet_left_ms, 0);
        if perched {
            assert!((35000..=75000).contains(&awake.base.next_ms));
            h.step(awake.base.next_ms);
            assert_eq!(h.support(), WINDOW.id);
            h.passive(&[moved]);
            assert_eq!(h.support(), 0);
        } else {
            assert_eq!(awake.base.next_ms, start);
        }
    }
}
