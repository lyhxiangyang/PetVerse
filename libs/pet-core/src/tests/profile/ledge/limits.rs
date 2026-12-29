use super::*;
use std::time::Instant;

#[test]
fn single_direction_needs_its_own_continuous_second_after_a_split_choice() {
    let a = PvWindow {
        left: 420.,
        right: 580.,
        ..A
    };
    let b = PvWindow {
        left: 600.,
        right: 800.,
        ..B
    };
    let c = PvWindow {
        id: 3,
        left: 200.,
        right: 400.,
        ..B
    };
    for left in [true, false] {
        let h = fixture(BUNDLED, 96);
        let both = [a, b, c];
        place(&h, 452., a.top, &both);
        for _ in 0..4 {
            assert_ne!(sample(&h, 250, &both).event, 1711);
        }
        ready(&h, false);
        let menu = send(&h, 0, OPEN, &both);
        assert_eq!(menu.directions, DIR_LEFT | DIR_RIGHT);
        send(&h, menu.token, CANCEL, &[]);
        ready(&h, true);
        let one = [a, if left { c } else { b }];
        for dt in [0, 300, 300, 399] {
            assert_ne!(sample(&h, dt, &one).event, 1711, "dt={dt}");
        }
        let f = sample(&h, 1, &one);
        assert_eq!((f.event, f.base.facing_left), (1711, u32::from(left)));
        assert_ne!(sample(&h, 60, &both).event, 1711);
        for _ in 0..6 {
            assert_ne!(sample(&h, 250, &one).event, 1711);
        }
    }
}

#[test]
fn a_menu_or_preparation_cannot_outlive_clock_rollback() {
    let stamp = crate::tests::motion::NOW;
    for picking in [false, true] {
        let h = fixture(QINGYA, 96);
        place(&h, 200., A.top, &[A, B]);
        sample(&h, 300, &[A, B]);
        ready(&h, false);
        let mut locked = send(&h, 0, OPEN, &[A, B]);
        if picking {
            locked = send(&h, locked.token, RIGHT, &[A, B]);
        }
        assert_eq!(unsafe { pv_life_sync(h.0, stamp - 1, 0, 0) }, 0);
        assert_eq!(state(&h), PvLedgeState::default());
        assert_eq!(
            call(
                &h,
                locked.token,
                if picking { VERIFY } else { RIGHT },
                &[A, B]
            ),
            Err(REJECTED)
        );
        assert_eq!(h.support(), 1);
    }
}

#[test]
fn a_failed_passive_flight_sample_clears_predictions_without_losing_live_support() {
    for lost in [false, true] {
        let h = fixture(BUNDLED, 96);
        h.windows(&[WIDE]);
        h.release(400., 100., 0., 0.);
        assert_ne!(h.step(80).flags & AIRBORNE, 0);
        if lost {
            send(&h, 0, MISS, &[]);
        }
        h.step(1800);
        assert_eq!(h.support(), if lost { 0 } else { 1 });
        send(&h, 0, MISS, &[]);
        assert_eq!(h.support(), if lost { 0 } else { 1 });
    }
}

#[test]
fn the_255th_row_can_veto_a_unique_direction_and_duplicates_stay_invalid() {
    let h = fixture(BUNDLED, 96);
    let mut rows = vec![A, B];
    // Many geometrically plausible candidates, but each after B is fully covered.
    rows.extend((3..=255).map(|id| PvWindow { id, ..B }));
    place(&h, 200., A.top, &rows);
    let mut elapsed = Vec::with_capacity(128);
    for _ in 0..128 {
        let now = Instant::now();
        send(&h, 0, SAMPLE, &rows);
        elapsed.push(now.elapsed());
    }
    elapsed.sort_unstable();
    eprintln!(
        "255 rows, 128 SAMPLE calls, median {:?}, p95 {:?}, max {:?}",
        elapsed[64], elapsed[121], elapsed[127]
    );
    sample(&h, 300, &rows);
    ready(&h, false);
    let menu = send(&h, 0, OPEN, &rows);
    assert_eq!(menu.directions, DIR_RIGHT);
    rows[254] = A;
    assert_eq!(call(&h, menu.token, RIGHT, &rows), Err(INVALID));
    assert_eq!(state(&h).phase, PHASE_IDLE);
    // Even trailing raw rows participate when the locked target is furthest back.
    let mut crowded = vec![A];
    crowded.extend((3..=255).map(|id| PvWindow {
        id,
        left: 820.,
        right: 950.,
        ..B
    }));
    crowded.push(B);
    sample(&h, 0, &crowded);
    sample(&h, 300, &crowded);
    let menu = send(&h, 0, OPEN, &crowded);
    crowded[254].right += 1.;
    assert_eq!(call(&h, menu.token, RIGHT, &crowded), Err(REJECTED));
    assert_eq!(h.support(), 1);
}

#[test]
fn no_point_clip_required_but_both_feet_and_the_apex_must_fit_exactly() {
    let only =
        serde_json::to_vec(&packs::tiny(&["cross.ready", "cross.air", "cross.land"])).unwrap();
    let exact = PvWindow {
        right: B.left + 80. + 2. * 7.2,
        ..B
    };
    for (source_x, target, ceiling, allowed) in [
        (204.8, exact, 32.25, true),
        (204.8001, exact, 32.25, false),
        (
            204.8,
            PvWindow {
                right: exact.right - 0.0001,
                ..exact
            },
            32.25,
            false,
        ),
        (204.8, exact, 32.2501, false),
    ] {
        let h = fixture(&only, 96);
        unsafe { pv_bounds(h.0, 0., ceiling, 1000., 720.) };
        let rows = [A, target];
        place(&h, source_x, A.top, &rows);
        for _ in 0..5 {
            let f = sample(&h, 200, &rows);
            assert_eq!((f.event, f.base.next_ms), (1000, 0));
        }
        ready(&h, false);
        let result = call(&h, 0, OPEN, &rows);
        if allowed {
            let m = result.unwrap();
            assert_eq!(m.directions, DIR_RIGHT);
            let prep = send(&h, m.token, RIGHT, &rows);
            ready(&h, true);
            h.step(420);
            let air = send(&h, prep.token, VERIFY, &rows);
            assert_eq!(air.contact_ms, 490);
            for _ in 0..7 {
                send(&h, air.token, AIR, &rows);
                h.step(70);
            }
            assert_eq!((h.support(), h.step(0).event), (2, 1714));
        } else {
            assert_eq!(result, Err(REJECTED));
            assert_eq!(h.support(), 1);
        }
    }
}
