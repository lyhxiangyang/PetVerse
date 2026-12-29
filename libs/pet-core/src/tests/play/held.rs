use super::*;

pub(super) fn swing(h: &Replay, half: f64, elapsed: u32) {
    h.drag(400., 200.);
    for (ms, x) in [
        (elapsed / 3, 400. + half),
        (elapsed / 3, 400.),
        (elapsed - 2 * (elapsed / 3), 400. + half),
    ] {
        h.step(ms);
        h.drag(x, 200.);
    }
}

#[test]
fn swing_boundaries_hold_clock_and_priority_over_wait() {
    for ms in [449, 450, 1200, 1800, 1801] {
        each(|h, pack, size| {
            let half = f64::from(size) * 5. / 12.;
            swing(h, half, ms);
            let f = h.step(0);
            assert_eq!(f.base.x, 400. + half);
            assert_ne!(f.flags & HELD, 0);
            assert_eq!(f.zone_set, 0);
            if !(450..=1800).contains(&ms) {
                assert_eq!(f.event, Hold.code());
                h.drag(f.base.x, 200.);
                assert_eq!(h.step(1).event, Hold.code());
                return;
            }
            assert_eq!(f.event, DragSwing.code());
            let clip = &pack.clips[pack.key(DragSwing)];
            for (i, delta) in [145, 75, 155, 85].into_iter().enumerate() {
                let f = h.step(0);
                assert_eq!((f.base.tile, f.base.next_ms), (clip.frames[i], delta));
                assert_eq!(h.step(delta - 1).event, DragSwing.code());
                h.step(1);
            }
            assert_eq!(h.step(0).event, Hold.code());
            if ms == 450 {
                assert_eq!(h.step(290).event, Hold.code());
            }
            swing(h, half, 450);
            assert_eq!(h.step(0).event, Hold.code());
        });
    }
}

#[test]
fn extrema_vertical_exclusion_and_long_holds_use_only_real_motion() {
    each(|h, _, size| {
        let half = f64::from(size) * 5. / 12.;
        h.drag(400., 200.);
        assert_eq!(h.step(1199).event, Hold.code());
        assert_eq!(h.step(1).event, DragWait.code());
        assert_eq!(h.step(180).event, Hold.code());
        assert_eq!(h.step(60_000).event, Hold.code());
        h.drag(400., 200.);
        for (x, y) in [
            (400. + half, 200. + half),
            (400., 200.),
            (400. + half, 200.),
        ] {
            h.step(150);
            h.drag(x, y);
            assert_eq!(h.step(0).event, Hold.code());
        }
        h.step(2000);
        h.drag(400., 200.);
        for x in [400. - half, 390. - half, 390., 390. - half] {
            h.step(150);
            h.drag(x, 200. + (if x == 390. { half - 0.01 } else { 0. }));
        }
        assert_eq!(h.step(0).event, DragSwing.code());
        reset(h);
        assert_eq!(h.step(0).event, Hold.code());
        swing(h, half, 450);
        assert_eq!(h.step(0).event, Hold.code());
        unsafe { crate::pv_cancel_drag(h.0) };
        assert_ne!(h.step(0).flags & AIRBORNE, 0);
        swing(h, half, 450);
        assert_eq!(h.step(0).event, DragSwing.code());
        h.command(9);
        assert_eq!(h.step(0).event, Hold.code());
        h.command(10);
        swing(h, half, 450);
        assert_eq!(h.step(0).event, Hold.code());
    });
}

#[test]
fn hand_catch_wait_release_and_ledge_crossing_keep_physics_and_support() {
    each(|h, pack, size| {
        h.windows(&[LEDGE]);
        h.release(400., 100., 0., 0.);
        let falling = h.step(80);
        assert_ne!(falling.flags & AIRBORNE, 0);
        assert_eq!(h.probe(&falling, 0.5, 0.5), 0);
        assert_ne!(h.step(0).event, DragCatch.code());
        h.drag(400., 100.);
        let caught = h.step(0);
        assert_eq!(caught.event, DragCatch.code());
        assert_ne!(caught.flags & HELD, 0);
        assert_eq!(h.step(180).event, Hold.code());
        assert_eq!(h.step(1020).event, DragWait.code());
        h.release(400., 100., 0., 0.);
        for _ in 0..2000 {
            if h.support() != 0 {
                break;
            }
            h.step(1);
        }
        assert_eq!(h.support(), LEDGE.id);
        for event in [LandCatchLedge, LandPlaceLedge] {
            if event == LandPlaceLedge {
                h.release(400., LEDGE.top - f64::from(size) * 250. / 256. + 8., 0., 0.);
            }
            let clip = &pack.clips[pack.key(event)];
            for t in 0..350 {
                let f = h.step(0);
                assert_eq!((f.event, f.base.action), (event.code(), clip.code));
                assert_eq!(f.base.y, LEDGE.top - f64::from(size) * 250. / 256.);
                if t < 183 {
                    assert_eq!(f.base.tile, clip.sample(t).0);
                    assert_eq!(f.flags & TRANSITION, 0);
                }
                h.step(1);
            }
            assert_eq!(h.step(0).event, Front.code());
            assert_eq!(h.life().quiet_left_ms, 300_000);
        }
        h.release(400., 720. - f64::from(size), 0., 0.);
        assert_eq!(h.support(), 0);
        assert_eq!(h.step(0).event, LandSoft.code());
    });
}

#[test]
fn a_last_drag_sample_can_complete_a_swing_without_stealing_launch_velocity() {
    for data in [BUNDLED, QINGYA] {
        let mut v: Value = serde_json::from_slice(data).unwrap();
        omit(&mut v, "drag.swing");
        for size in [96, 104] {
            let real = setup(data, size);
            let control = setup(&serde_json::to_vec(&v).unwrap(), size);
            for h in [&real, &control] {
                h.drag(400., 240.);
                for x in [460., 400.] {
                    h.step(200);
                    h.drag(x, 240.);
                }
                h.step(50);
                h.drag(460., 240.);
            }
            assert_eq!(real.step(0).event, DragSwing.code());
            assert_eq!(control.step(0).event, Hold.code());
            for h in [&real, &control] {
                h.release(460., 240., 520., -530.);
                assert_ne!(h.step(0).flags & AIRBORNE, 0);
            }
            for _ in 0..2000 {
                let a = real.step(1);
                let b = control.step(1);
                assert_eq!(
                    (a.base, a.physical, a.event, a.flags),
                    (b.base, b.physical, b.event, b.flags)
                );
            }
            assert_eq!(real.life().quiet_left_ms, control.life().quiet_left_ms);
        }
    }
}

#[test]
fn no_travel_no_capture_no_trigger_and_a_cancelled_candidate_cannot_resume() {
    for interrupt in [0, 5, 9] {
        let h = setup(BUNDLED, 96);
        swing(&h, 39.99, 450);
        assert_eq!(h.step(0).event, Hold.code());
        h.step(2000);
        h.drag(400., 200.);
        h.step(200);
        h.drag(450., 200.);
        h.step(200);
        h.drag(400., 200.);
        if interrupt == 0 {
            reset(&h);
        } else {
            h.command(interrupt);
        }
        h.step(200);
        h.drag(450., 200.);
        assert_eq!(h.step(0).event, Hold.code());
        unsafe { crate::pv_cancel_drag(h.0) };
        assert_ne!(h.step(0).event, DragSwing.code());
    }
}

#[test]
fn long_swing_spans_wait_but_neither_restarts_hold_nor_repeats_after_reset() {
    let mut v = manifest();
    let clip = v["actions"]
        .as_array_mut()
        .unwrap()
        .iter_mut()
        .find(|a| a["id"] == "drag.swing")
        .unwrap();
    clip["ms"] = json!([300, 300, 300, 300]);
    let h = preview(&v);
    swing(&h, 40., 450);
    assert_eq!(h.step(749).event, DragSwing.code());
    assert_eq!(h.step(1).event, DragSwing.code());
    assert_eq!(h.step(449).event, DragSwing.code());
    let held = h.step(1);
    assert_eq!(held.event, Hold.code());
    let p = parse(&v).unwrap();
    assert_eq!(held.base.tile, p.clips[p.key(Hold)].sample(1650).0);
    reset(&h);
    swing(&h, 40., 450);
    assert_eq!(h.step(0).event, Hold.code());
}
