use super::*;

fn advance_visit(
    h: &Replay,
    rows: &[PvWindow],
    frame_rate: bool,
    duration: u32,
) -> Vec<(u32, PvFrameEx)> {
    let mut t = 0;
    let mut result = Vec::new();
    let mut last = 0;
    let mut frame = h.step(0);
    while t < duration {
        let mut dt = if frame_rate {
            16 + u32::from(t % 50 != 0)
        } else {
            frame.base.next_ms.max(1)
        };
        dt = dt.min(duration - t);
        if !rows.is_empty() {
            dt = dt.min(last + 200 - t);
        }
        if frame.base.next_ms > 0 {
            dt = dt.min(frame.base.next_ms);
        }
        frame = h.step(dt);
        t += dt;
        if t >= last + 200 && !rows.is_empty() {
            frame = sample(h, 0, rows);
            last = t;
        }
        if frame.flags & LEDGE_DUE != 0 {
            let q = state(h);
            assert_eq!(q.phase, PHASE_CORNER);
            send(h, q.token, VERIFY, &[]);
            frame = h.step(0);
        }
        assert_eq!(frame.flags & SCENE_DUE, 0);
        result.push((t, frame));
    }
    result
}

#[test]
fn both_sizes_individual_day_and_energy_decide_one_real_show_without_moving() {
    for data in [BUNDLED, QINGYA] {
        for size in [96, 104] {
            for seed in [4, 20] {
                for left in [false, true] {
                    let (_file, h) = seeded(data, seed, size);
                    if seed == 20 {
                        h.step(116_000);
                        assert_eq!(h.life().mind, 2);
                    } else {
                        unsafe {
                            assert_eq!(pv_life_sync(h.0, T, 0, 1), 0);
                            assert_eq!(pv_life_sync(h.0, T + 1_500_000, 0, 0), 0);
                        }
                        assert_eq!(h.life().energy, 83);
                    }
                    send(&h, 0, ENABLE, &[]);
                    ready(&h, true);
                    let x = (if left { 600. } else { 400. }) - f64::from(size) / 2.;
                    place(&h, x, WIDE.top, &[WIDE]);
                    let show = if seed == 20 { 1705 } else { 1704 };
                    let frames = advance_visit(&h, &[WIDE], left, 23_000);
                    assert!(
                        frames
                            .iter()
                            .any(|(at, f)| *at == 3_000 && (1201..=1209).contains(&f.event))
                    );
                    let mut run = frames.iter().skip_while(|(_, f)| f.event != show);
                    let &(at, first) = run.next().expect("no qualified presentation");
                    assert!((7_000..16_000).contains(&at));
                    assert_eq!(first.base.facing_left, u32::from(left));
                    let (_, second) = run.find(|(_, f)| f.physical != first.physical).unwrap();
                    assert_eq!(second.event, show);
                    let (end, _) = run.find(|(_, f)| f.event != show).unwrap();
                    assert!((800..=1420).contains(&(end - at)));
                    assert!(run.all(|(_, f)| f.event < 1700));
                    for (_, f) in frames {
                        assert_eq!(f.base.x, x);
                        assert_eq!(f.flags & AIRBORNE, 0);
                        if f.event == show {
                            assert_eq!((f.zone_set, f.flags & TRANSITION), (0, 0));
                        }
                    }
                    assert_eq!(h.life().quiet_left_ms, 277_000);
                }
            }
        }
    }
}

#[test]
fn corner_needs_real_ground_and_fresh_environment_without_sampling_windows() {
    let data = serde_json::to_vec(&packs::tiny(&["corner.nest"])).unwrap();
    for delay in [0, 150, 151] {
        for (x, left) in [(0., 0), (20., 0), (884., 1), (904., 1)] {
            let h = fixture(&data, 96);
            h.release(x, 624., 0., 0.);
            assert_eq!(h.step(0).event, 1121);
            let wait = h.step(350).base.next_ms;
            assert!((7_000..=10_000).contains(&wait));
            assert_eq!(h.step(wait - 1).flags & LEDGE_DUE, 0);
            assert_ne!(h.step(1).flags & LEDGE_DUE, 0);
            let q = state(&h);
            assert_eq!(q.phase, PHASE_CORNER);
            assert_eq!(call(&h, q.token, VERIFY, &[A]), Err(INVALID));
            h.step(delay);
            if delay > 150 {
                assert_eq!(call(&h, q.token, VERIFY, &[]), Err(REJECTED));
            } else {
                send(&h, q.token, VERIFY, &[]);
                let f = h.step(0);
                assert_eq!((f.event, f.base.facing_left), (1706, left));
                assert_eq!(h.step(800).event, 1000);
            }
            assert_eq!(h.step(60_000).base.next_ms, 0);
        }
    }
    let h = fixture(&data, 96);
    h.release(20.0001, 624., 0., 0.);
    assert_eq!(h.step(350).base.next_ms, 0);
    h.command(13);
    unsafe {
        pv_bounds(h.0, 0., 0., 105., 720.);
    }
    assert_eq!(h.step(30_000).base.next_ms, 0);
}

#[test]
fn reliable_samples_allow_short_busy_gaps_but_never_replay_after_a_reset() {
    let data = serde_json::to_vec(&packs::tiny(&["ledge.fish", "corner.nest"])).unwrap();
    for reset in [false, true] {
        let h = fixture(&data, 96);
        place(&h, 400., WIDE.top, &[WIDE]);
        for _ in 0..30 {
            sample(&h, 200, &[WIDE]);
        }
        ready(&h, false);
        if reset {
            send(&h, 0, RESET, &[]);
        }
        for _ in 0..30 {
            assert_eq!(sample(&h, 200, &[WIDE]).event, 1000);
        }
        ready(&h, true);
        let frames = advance_visit(&h, &[WIDE], false, 5_000);
        assert_eq!(frames.iter().any(|(_, f)| f.event == 1704), !reset);
        if !reset {
            h.release(0., 624., 0., 0.);
            h.step(350);
            // The 20 s shared cooldown outlasts this second opportunity.
            let frames = advance_visit(&h, &[], true, 19_000);
            assert!(!frames.iter().any(|(_, f)| f.event == 1706));
        }
    }
}

#[test]
fn a_visible_show_yields_to_real_touches_before_the_underlying_zones_return() {
    let (_file, h) = seeded(BUNDLED, 19, 96);
    send(&h, 0, ENABLE, &[]);
    ready(&h, true);
    place(&h, 400., WIDE.top, &[WIDE]);
    for _ in 0..80 {
        let frame = sample(&h, 200, &[WIDE]);
        if matches!(frame.event, 1704 | 1705) {
            assert_eq!(frame.zone_set, 0);
            let token = h.probe(&frame, 0.5, 0.44);
            assert_ne!(token, 0);
            assert_ne!(h.step(0).event, frame.event);
            assert_eq!(h.commit(token), 1);
            assert_eq!(h.step(0).event, 1013);
            let frames = advance_visit(&h, &[WIDE], false, 21_000);
            assert!(!frames.iter().any(|(_, f)| f.event >= 1700));
            return;
        }
    }
    panic!("missing opportunity");
}

fn ascent(h: &Replay, w: PvWindow, display: bool) -> u32 {
    let mut t = 0;
    let mut f = h.step(0);
    let mut last = 0;
    let mut lift = 0;
    while h.support() == 0 {
        assert!(t < 85_000, "no autonomous ascent, event={}", f.event);
        let mut dt = f.base.next_ms;
        assert_ne!(dt, 0);
        if display {
            dt = dt.min(16 + u32::from(t % 50 != 0));
        }
        if f.flags & SCENE_DUE != 0 || (f.flags & ROAM_AIR != 0 && t + dt - last >= 80) {
            assert_eq!(unsafe { pv_roam_scene(h.0, epoch(h.0), 3, &w, 1) }, 0);
            last = t;
            f = h.step(0);
            if matches!(f.event, 1601 | 1604) {
                lift = f.event;
            }
            if f.flags & ROAM_AIR == 0 {
                continue;
            }
            dt = dt.min(f.base.next_ms);
        }
        f = h.step(dt);
        t += dt;
    }
    assert_eq!((f.event, h.support()), (1117, w.id));
    h.step(350);
    lift
}

#[test]
fn every_undisturbed_autonomous_visit_plays_once_before_the_earliest_return() {
    let mut total = 0;
    let mut latest = 0;
    for data in [BUNDLED, QINGYA] {
        for size in [96, 104] {
            for seed in [1, 2, 4, 8, 11, 19, 20, 31] {
                for (hop, display) in [(true, true), (true, false), (false, true), (false, false)] {
                    let (_file, h) = seeded(data, seed, size);
                    send(&h, 0, ENABLE, &[]);
                    ready(&h, true);
                    let w = PvWindow {
                        left: 0.,
                        right: 1000.,
                        top: if hop { 686. } else { 360. },
                        bottom: 720.,
                        ..WIDE
                    };
                    assert_eq!(ascent(&h, w, display), if hop { 1604 } else { 1601 });
                    let frames = advance_visit(&h, &[w], display, 34_900);
                    let shows: Vec<_> = frames
                        .iter()
                        .filter(|(_, f)| matches!(f.event, 1704 | 1705))
                        .collect();
                    let &(first, f) = *shows
                        .first()
                        .unwrap_or_else(|| panic!("no show, size={size}, seed={seed}, hop={hop}"));
                    assert!((7_000..=16_000).contains(&first));
                    let &(last, g) = *shows.last().unwrap();
                    assert_eq!(f.event, g.event);
                    assert!(last - first <= 1400);
                    assert!(shows.iter().any(|(_, b)| b.physical != f.physical));
                    assert_eq!(h.support(), w.id);
                    latest = latest.max(last);
                    total += 1;
                }
            }
        }
    }
    eprintln!("autonomous land→show {total}/128, last displayed scene frame by {latest} ms");
    assert_eq!(total, 128);
}

#[test]
fn persisted_stream_and_intent_history_match_a_control_across_a_real_presentation() {
    for data in [BUNDLED, QINGYA] {
        let exercise = |enabled| {
            let (file, h) = seeded(data, 4, 96);
            let before = identity(h.0);
            if enabled {
                send(&h, 0, ENABLE, &[]);
            }
            ready(&h, true);
            let x = 352.;
            h.windows(&[WIDE]);
            h.release(x, 360. - 93.75, 0., 0.);
            h.step(350);
            let mut seen = false;
            for _ in 0..46 {
                h.step(200);
                if enabled {
                    send(&h, 0, SAMPLE, &[WIDE]);
                } else {
                    h.windows(&[WIDE]);
                }
                seen |= matches!(h.step(0).event, 1704 | 1705);
            }
            assert_eq!(seen, enabled);
            let at = T + 9_550;
            assert_eq!(unsafe { pv_life_sync(h.0, at, 0, 8) }, 0);
            drop(h);
            let values=file.connect().query_row(
                "SELECT rng_state,energy,mind,recent_1,recent_2,wait_1,wait_2,wait_3,wait_4,wait_5,
                 wait_6,turn_1,turn_2,turn_3,turn_4,turn_5,turn_6,quiet_left_ms,rest_ms FROM pet_life",
                [],|r| (0..19).map(|i|r.get::<_,i64>(i)).collect::<rusqlite::Result<Vec<_>>>()
            ).unwrap();
            let path = CString::new(file.0.to_str().unwrap()).unwrap();
            let h = Replay(TestPack::new(data).open(&path, SINGLE).unwrap());
            assert_eq!(identity(h.0), before);
            assert_eq!(unsafe { pv_life_sync(h.0, at, 0, 0) }, 0);
            assert_eq!(h.life().quiet_left_ms, 290_800);
            assert_eq!(state(&h), PvLedgeState::default());
            assert_eq!(call(&h, 0, SAMPLE, &[WIDE]), Err(REJECTED));
            values
        };
        let observed = exercise(true);
        assert_eq!(observed, exercise(false));
        assert_ne!(observed[3], 0);
    }
}

#[test]
fn each_cold_static_actor_stays_asleep_until_an_actual_corner_is_reached() {
    let h = fixture(
        &serde_json::to_vec(&packs::tiny(&["corner.nest"])).unwrap(),
        96,
    );
    for cmd in [5, 9] {
        h.command(cmd);
        h.release(0., 624., 0., 0.);
        h.step(350);
        assert_eq!(h.step(10_000).base.next_ms, 0);
        h.command(if cmd == 5 { 6 } else { 10 });
        assert_eq!(h.step(15_000).flags & LEDGE_DUE, 0);
        h.command(13);
    }
}

#[test]
fn automatic_ascent_then_show_still_leaves_on_a_verified_sample() {
    for data in [BUNDLED, QINGYA] {
        for size in [96, 104] {
            let (_file, h) = seeded(data, 19, size);
            send(&h, 0, ENABLE, &[]);
            ready(&h, true);
            let w = PvWindow {
                left: 0.,
                right: 1000.,
                ..WIDE
            };
            assert_eq!(ascent(&h, w, false), 1601);
            let mut shown = false;
            let mut returned = false;
            for t in (200..=85_000).step_by(200) {
                let f = h.step(200);
                assert_eq!(h.support(), w.id);
                assert_eq!(f.flags & AIRBORNE, 0);
                send(&h, 0, SAMPLE, &[w]);
                let f = h.step(0);
                shown |= matches!(f.event, 1704 | 1705);
                if h.support() == 0 {
                    assert!(shown && t >= 35_000);
                    assert_eq!(f.flags & (AIRBORNE | CROSS_AIR | ROAM_AIR), AIRBORNE);
                    assert_eq!(h.life().quiet_left_ms, 0);
                    h.windows(&[w]);
                    assert_eq!(h.step(2000).base.y, 720. - f64::from(size));
                    assert_eq!(h.support(), 0);
                    returned = true;
                    break;
                }
            }
            assert!(returned);
        }
    }
}
