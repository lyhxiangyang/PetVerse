use super::*;

#[test]
fn sampled_translation_holds_without_restarting_and_brakes_only_on_fresh_evidence() {
    for cadence in [100, 200, 250] {
        each(|h, p, size| {
            place(h, size);
            let half = size as f64 * 5. / 12.;
            let origin = h.step(0);
            let mut w = LEDGE;
            let first = translate(h, &mut w, cadence, half / 2., 0.);
            assert_eq!(first.event, Front.code());
            let ride = translate(h, &mut w, cadence, half / 2., 0.);
            assert_eq!(ride.event, RideRight.code());
            assert_eq!(ride.base.facing_left, 0);
            assert_eq!(ride.zone_set, 0);
            assert_ne!(ride.flags & IDLE, 0);
            assert!((ride.base.x - origin.base.x - half).abs() < 1e-9);
            assert_eq!(ride.base.y, origin.base.y);
            assert_eq!(ride.input_stamp, origin.input_stamp);
            let clip = &p.clips[p.key(RideRight)];
            assert_eq!(ride.base.tile, clip.frames[0]);
            let renewed = translate(h, &mut w, cadence, 2., 0.);
            assert_eq!(renewed.base.tile, clip.frames[1]);
            assert_eq!(renewed.base.next_ms, 320);
            let mut since = 0;
            while since + cadence < 320 {
                since += cadence;
                let f = translate(h, &mut w, cadence, 0., 0.);
                assert_eq!((f.event, f.base.next_ms), (RideRight.code(), 320 - since));
            }
            let stopped = translate(h, &mut w, cadence, 0., 0.);
            assert_eq!(stopped.event, RideStop.code());
            assert_eq!(stopped.base.facing_left, 0);
            assert_eq!(h.step(239).event, RideStop.code());
            let done = h.step(1);
            assert_eq!(
                (done.event, done.base.facing_left),
                (Front.code(), origin.base.facing_left)
            );
            assert_eq!(h.support(), LEDGE.id);
            assert_eq!(
                h.life().quiet_left_ms,
                300_000 - 3 * cadence - since - cadence - 240
            );
        });
    }
}

#[test]
fn stop_window_is_inclusive_no_stale_brake_and_new_movement_wins() {
    for ms in [319, 320, 600, 601] {
        each(|h, _, size| {
            place(h, size);
            let mut w = LEDGE;
            let f = translate(h, &mut w, 100, -50., 0.);
            assert_eq!((f.event, f.base.facing_left), (RideLeft.code(), 1));
            let before = h.step(ms);
            if ms == 601 {
                assert_eq!(before.event, Front.code());
            } else {
                assert_eq!(before.event, RideLeft.code());
                assert_eq!(before.base.next_ms, if ms == 319 { 1 } else { 601 - ms });
            }
            h.windows(&[w]);
            let after = h.step(0);
            assert_eq!(
                after.event,
                match ms {
                    319 => RideLeft,
                    320 | 600 => RideStop,
                    _ => Front,
                }
                .code()
            );
            if ms == 320 || ms == 600 {
                assert_eq!(after.base.facing_left, 1);
                assert_eq!(h.step(240).event, Front.code());
            }
        });
    }
    each(|h, _, size| {
        place(h, size);
        let mut w = LEDGE;
        translate(h, &mut w, 100, 45., 0.);
        let jitter = translate(h, &mut w, 250, 1.99, 0.);
        assert_eq!(jitter.base.next_ms, 70);
        let still = h.step(70);
        assert_eq!((still.event, still.base.next_ms), (RideRight.code(), 281));
        let up = translate(h, &mut w, 280, 0., -10.);
        assert_eq!(up.event, RideUp.code());
        assert_eq!(up.base.facing_left, 1);
        let down = translate(h, &mut w, 200, 0., 20.);
        assert_eq!((down.event, down.base.facing_left), (RideDown.code(), 1));
        let left = translate(h, &mut w, 200, -9., -9.);
        assert_eq!((left.event, left.base.facing_left), (RideLeft.code(), 1));
        let right = translate(h, &mut w, 200, 12., -11.);
        assert_eq!((right.event, right.base.facing_left), (RideRight.code(), 0));
        let late = h.step(1000);
        assert_eq!((late.event, late.base.facing_left), (Front.code(), 1));
        h.windows(&[w]);
        assert_eq!(h.step(0).event, Front.code());
    });
}

#[test]
fn candidate_restarts_on_reversal_long_gaps_and_time_ties() {
    for (first, second, dx, expected) in [
        (60, 59, 20., Front),
        (60, 60, 20., RideRight),
        (100, 320, 20., RideRight),
        (100, 321, 20., Front),
        (100, 250, -25., Front),
        (200, 0, 25., Front),
    ] {
        let h = setup(BUNDLED, 96);
        place(&h, 96);
        let mut w = LEDGE;
        assert_eq!(translate(&h, &mut w, first, 20., 0.).event, Front.code());
        assert_eq!(translate(&h, &mut w, second, dx, 0.).event, expected.code());
    }
    let h = setup(BUNDLED, 96);
    place(&h, 96);
    let mut w = LEDGE;
    for _ in 0..25 {
        assert_eq!(translate(&h, &mut w, 100, 1.9, 0.).event, Front.code());
    }
    assert_eq!(translate(&h, &mut w, 200, 39.9, 0.).event, Front.code());
    assert_eq!(translate(&h, &mut w, 200, -40., 0.).event, RideLeft.code());
}

#[test]
fn reset_follows_once_clears_candidates_preserves_cooldown_and_never_revives_a_brake() {
    each(|h, _, size| {
        let mut w = LEDGE;
        place(h, size);
        translate(h, &mut w, 100, 30., 0.);
        reset(h);
        let skipped = translate(h, &mut w, 250, 50., 0.);
        assert_eq!((skipped.base.x, skipped.event), (480., Front.code()));
        assert_eq!(translate(h, &mut w, 200, 20., 0.).event, Front.code());
        assert_eq!(translate(h, &mut w, 200, 25., 0.).event, RideRight.code());
        let before = h.step(0);
        reset(h);
        let f = h.step(0);
        assert_eq!(
            (f.base.x, f.base.y, f.input_stamp),
            (before.base.x, before.base.y, before.input_stamp)
        );
        assert_eq!(f.event, Front.code());
        assert_eq!(translate(h, &mut w, 320, 0., 0.).event, Front.code());
        // Keep the pose still across the independent 3 s idle lottery.
        // A manual sit must preserve the existing ride cooldown.
        h.step(1680);
        h.command(3);
        assert_eq!(translate(h, &mut w, 999, -60., 0.).event, Front.code());
        assert_eq!(translate(h, &mut w, 1, -60., 0.).event, RideLeft.code());
    });
}

#[test]
fn support_loss_correction_size_and_interaction_take_precedence() {
    each(|h, _, size| {
        let mut w = LEDGE;
        place(h, size);
        translate(h, &mut w, 200, 50., 0.);
        h.windows(&[]);
        assert_eq!(h.support(), 0);
        assert_ne!(h.step(0).flags & AIRBORNE, 0);
        assert_ne!(h.step(320).event, RideStop.code());
    });
    for kind in 0..8 {
        let h = setup(BUNDLED, 96);
        let mut w = LEDGE;
        place(&h, 96);
        let ride = translate(&h, &mut w, 100, 50., 0.);
        assert_eq!(ride.event, RideRight.code());
        h.step(50);
        match kind {
            0 => {
                w.right += 60.;
                h.windows(&[w]);
            }
            1 => {
                w.bottom -= 5.;
                h.windows(&[w]);
            }
            2 => {
                let block = PvWindow {
                    id: 8,
                    left: 420.,
                    top: 200.,
                    right: 500.,
                    bottom: 450.,
                };
                h.windows(&[block, w]);
                assert_ne!(h.step(0).base.x, ride.base.x);
                assert_eq!(h.support(), w.id);
            }
            3 => {
                w.id = 88;
                h.windows(&[w]);
                assert_eq!(h.support(), 0);
            }
            4 => h.command(5),
            5 => h.command(9),
            6 => h.command(14),
            _ => {
                let ticket = h.intent(&h.step(0), 1);
                assert_ne!(ticket, 0);
                h.windows(&[w]);
            }
        }
        assert_ne!(h.step(0).event, RideRight.code());
        assert_ne!(translate(&h, &mut w, 320, 0., 0.).event, RideStop.code());
    }
}

#[test]
fn no_missing_direction_can_produce_a_ghost_stop_and_mirroring_obeys_pack_and_clip() {
    let mut v = manifest();
    omit(&mut v, "ride.left");
    let h = preview(&v);
    let mut w = LEDGE;
    place(&h, 96);
    assert_eq!(translate(&h, &mut w, 200, 50., 0.).event, RideRight.code());
    assert_eq!(translate(&h, &mut w, 200, -50., 0.).event, Front.code());
    assert_eq!(translate(&h, &mut w, 350, 0., 0.).event, Front.code());
    let mut v = manifest();
    omit(&mut v, "ride.stop");
    let h = preview(&v);
    let mut w = LEDGE;
    place(&h, 96);
    translate(&h, &mut w, 250, 50., 0.);
    assert_eq!(translate(&h, &mut w, 320, 0., 0.).event, Front.code());
    for facing in ["left", "right"] {
        for mirror in [false, true] {
            let mut v = manifest();
            v["facing"] = json!(facing);
            if !mirror {
                for clip in v["actions"].as_array_mut().unwrap() {
                    if clip["id"].as_str().unwrap().starts_with("ride.") {
                        clip["mirror"] = json!("never");
                    }
                }
            }
            let h = preview(&v);
            let mut w = LEDGE;
            place(&h, 96);
            let idle = h.step(0);
            let left = translate(&h, &mut w, 100, -50., 0.);
            let right = translate(&h, &mut w, 100, 50., 0.);
            let stop = translate(&h, &mut w, 320, 0., 0.);
            assert_eq!(
                left.base.facing_left,
                u32::from(mirror && facing == "right")
            );
            assert_eq!(
                right.base.facing_left,
                u32::from(mirror && facing == "left")
            );
            assert_eq!(stop.base.facing_left, right.base.facing_left);
            assert_eq!(h.step(240).base.facing_left, idle.base.facing_left);
        }
    }
}

#[test]
fn reset_snapshot_only_rebases_safely_even_when_obstacles_move_the_pet() {
    let mut v = manifest();
    v["events"]["ledge.adjust"] = json!("ride.stop");
    let h = preview(&v);
    place(&h, 96);
    let block = PvWindow {
        id: 8,
        left: 420.,
        top: 200.,
        right: 500.,
        bottom: 450.,
    };
    reset(&h);
    h.windows(&[block, LEDGE]);
    let f = h.step(0);
    assert_ne!(f.base.x, 400.);
    assert_eq!(h.support(), LEDGE.id);
    assert_eq!(f.event, Front.code());
    h.step(100);
    // The skipped correction must not consume the original once-per-perch cue.
    h.windows(&[
        PvWindow {
            left: f.base.x + 55.,
            right: f.base.x + 100.,
            ..block
        },
        LEDGE,
    ]);
    assert_eq!(h.step(0).event, LedgeAdjust.code());
    reset(&h);
    h.windows(&[]);
    assert_eq!(h.support(), 0);
    assert_ne!(h.step(0).flags & AIRBORNE, 0);
}

#[test]
fn full_length_ride_and_stop_use_their_own_clocks_even_without_a_draw_at_320() {
    let mut v = manifest();
    for action in v["actions"].as_array_mut().unwrap() {
        match action["id"].as_str().unwrap() {
            "ride.right" => action["ms"] = json!([400, 200]),
            "ride.stop" => action["ms"] = json!([200, 200, 200]),
            _ => (),
        }
    }
    let h = preview(&v);
    place(&h, 96);
    let mut w = LEDGE;
    let start = translate(&h, &mut w, 200, 45., 0.);
    assert_eq!((start.event, start.base.next_ms), (RideRight.code(), 320));
    let still = h.step(399);
    assert_eq!((still.base.tile, still.base.next_ms), (215, 1));
    assert_eq!(h.step(1).base.tile, 216);
    let brake = translate(&h, &mut w, 200, 0., 0.);
    assert_eq!((brake.event, brake.base.next_ms), (RideStop.code(), 200));
    assert_eq!(h.step(599).event, RideStop.code());
    assert_eq!(h.step(1).event, Front.code());
    h.command(3);
    h.step(1500);
    h.command(3);
    assert_eq!(translate(&h, &mut w, 1499, -45., 0.).event, Front.code());
    assert_eq!(translate(&h, &mut w, 1, -45., 0.).event, RideLeft.code());
}

#[test]
fn the_autonomous_clock_and_five_minute_protection_match_a_stationary_control() {
    use crate::tests::motion::pet;
    let mut riding = pet(61);
    let mut control = pet(61);
    for p in [&mut riding, &mut control] {
        p.windows(&[LEDGE]);
        p.drag(400., LEDGE.top - 96. * 250. / 256.);
        p.release_2d(0., 0.);
        p.advance(350);
    }
    let mut w = LEDGE;
    let mut saw_ride = false;
    for i in 0..1500 {
        riding.advance(200);
        control.advance(200);
        let dx = if i % 2 == 0 { 45. } else { -45. };
        w.left += dx;
        w.right += dx;
        riding.windows(&[w]);
        control.windows(&[LEDGE]);
        saw_ride |= riding.display().event == RideRight.code();
        assert_eq!(riding.last_decision, control.last_decision);
        assert_eq!(riding.record(), control.record());
        assert_eq!(riding.support(), LEDGE.id);
        assert_eq!(control.display().base.x, 400.);
        assert_eq!(riding.display().base.x, 400. + w.left - LEDGE.left);
    }
    assert!(saw_ride);
    assert_eq!(riding.record().quiet_left_ms, 0);
}
