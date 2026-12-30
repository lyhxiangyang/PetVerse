use super::*;

fn setup() -> Replay {
    let h = fixture(BUNDLED, 96);
    place(&h, 200., A.top, &[A, B]);
    h
}

fn open(h: &Replay) -> u64 {
    sample(h, 300, &[A, B]);
    ready(h, false);
    let menu = send(h, 0, OPEN, &[A, B]);
    assert_eq!((menu.phase, menu.directions), (PHASE_MENU, DIR_RIGHT));
    menu.token
}

fn prepare(h: &Replay) -> u64 {
    let token = open(h);
    let ready_state = send(h, token, RIGHT, &[A, B]);
    assert_eq!(ready_state.phase, PHASE_READY);
    assert_ne!(token, ready_state.token);
    ready(h, true);
    assert_eq!(h.step(0).event, 1712);
    assert_eq!(reach(h, 419).flags & LEDGE_DUE, 0);
    assert_ne!(h.step(1).flags & LEDGE_DUE, 0);
    assert_eq!(state(h).phase, PHASE_DUE);
    ready_state.token
}

fn launch(h: &Replay) -> u64 {
    let prep = prepare(h);
    let air = send(h, prep, VERIFY, &[A, B]);
    assert_eq!((air.phase, air.contact_ms), (PHASE_AIR, 490));
    assert_ne!(air.token, prep);
    assert_eq!(h.support(), 0);
    air.token
}

#[test]
fn bubble_panel_and_jump_ticket_do_not_steal_each_others_inputs() {
    use crate::pet::bubble as b;
    let h = setup();
    let menu = open(&h);
    let mut out = b::PvBubbleState::default();
    let bubble = |token, round, op, out: &mut b::PvBubbleState| unsafe {
        b::pv_bubble(h.0, epoch(h.0), token, round, op, out)
    };
    // Choosing the other menu item first relinquishes this menu visit.
    send(&h, menu, CANCEL, &[]);
    ready(&h, true);
    assert_eq!(bubble(0, 0, b::OPEN, &mut out), 0);
    let t = out.token;
    assert_eq!(bubble(t, 0, b::FIXED, &mut out), 0);
    assert_eq!(call(&h, menu, RIGHT, &[A, B]), Err(REJECTED));
    ready(&h, false);
    assert_eq!(call(&h, 0, OPEN, &[A, B]), Err(REJECTED));
    assert_eq!(bubble(t, 1, b::WIND, &mut out), 0);
    assert_eq!(h.step(0).event, 1901);
    assert_eq!(bubble(t, 0, b::CLOSE, &mut out), 0);
    let h = setup();
    let flight = launch(&h);
    assert_eq!(
        unsafe { b::pv_bubble(h.0, epoch(h.0), 0, 0, b::OPEN, &mut out) },
        REJECTED
    );
    assert_eq!(state(&h).token, flight);
    assert_ne!(h.step(0).flags & CROSS_AIR, 0);
}

#[test]
fn three_fresh_checks_do_not_accept_changed_banks_or_revive_spent_tickets() {
    let thin = PvWindow {
        id: 3,
        left: 240.,
        right: 241.,
        top: 46.,
        bottom: 52.,
    };
    let moved = PvWindow {
        bottom: B.bottom - 0.001,
        ..B
    };
    for rows in [&[A][..], &[A, moved], &[thin, A, B], &[B], &[]] {
        for stage in 0..4 {
            let h = setup();
            let result = match stage {
                0 => {
                    sample(&h, 300, &[A, B]);
                    ready(&h, false);
                    call(&h, 0, OPEN, rows)
                }
                1 => {
                    let menu = open(&h);
                    call(&h, menu, RIGHT, rows)
                }
                2 => {
                    let due = prepare(&h);
                    call(&h, due, VERIFY, rows)
                }
                _ => {
                    let menu = open(&h);
                    sample(&h, 0, rows);
                    sample(&h, 0, &[A, B]);
                    call(&h, menu, RIGHT, &[A, B])
                }
            };
            assert_eq!(result, Err(REJECTED), "{stage}: {rows:?}");
            assert_eq!(state(&h).phase, PHASE_IDLE);
            assert_eq!(h.step(0).flags & CROSS_AIR, 0);
            if rows.contains(&A) {
                assert_eq!(h.support(), 1);
                assert_eq!(
                    h.life().quiet_left_ms,
                    300_000 - if stage == 2 { 720 } else { 300 }
                );
            } else {
                assert_eq!(h.support(), 0);
                assert_eq!(h.step(0).event, 1123);
            }
        }
    }
}

#[test]
fn only_regular_support_builds_evidence_and_tracking_cannot_age_it_into_a_pass() {
    for gap in [0, 299, 300, 400, 401] {
        let h = setup();
        sample(&h, gap, &[A, B]);
        ready(&h, false);
        assert_eq!(
            call(&h, 0, OPEN, &[A, B]).is_ok(),
            (300..=400).contains(&gap)
        );
    }
    let h = setup();
    h.step(300);
    ready(&h, false);
    assert_eq!(call(&h, 0, OPEN, &[A, B]), Err(REJECTED));
    sample(&h, 0, &[A, B]);
    let old = send(&h, 0, OPEN, &[A, B]).token;
    send(&h, old, CANCEL, &[]);
    let current = send(&h, 0, OPEN, &[A, B]).token;
    assert_ne!(old, current);
    for op in [CANCEL, RIGHT, MISS] {
        assert_eq!(call(&h, old, op, &[]), Err(REJECTED));
        assert_eq!(state(&h).token, current);
    }
    assert_eq!(call(&h, current, LEFT, &[A, B]), Err(REJECTED));
    assert_eq!(call(&h, current, RIGHT, &[A, B]), Err(REJECTED));
    for duration in [401, 5_001, 11_999, 12_000] {
        let h = setup();
        let token = open(&h);
        h.step(duration);
        assert_eq!(call(&h, token, RIGHT, &[A, B]).is_ok(), duration < 12_000);
    }
}

#[test]
fn pending_menu_hover_and_contact_interrupt_only_their_own_phases() {
    let h = setup();
    sample(&h, 300, &[A, B]);
    ready(&h, false);
    h.command(14);
    assert_eq!(h.step(200).event, 1015);
    h.command(15);
    assert_eq!(pv_play_reset(h.0, epoch(h.0)), 0);
    let menu = send(&h, 0, OPEN, &[A, B]);
    let ready_state = send(&h, menu.token, RIGHT, &[A, B]);
    let f = h.step(96);
    assert_eq!(f.event, 1712);
    let tap = h.intent(&f, 1);
    assert_ne!(tap, 0);
    assert_eq!(state(&h).phase, PHASE_IDLE);
    assert_eq!(h.commit(tap), 0);
    assert_eq!(h.step(0).event, 1013);
    assert_eq!(call(&h, ready_state.token, VERIFY, &[A, B]), Err(REJECTED));
    let h = setup();
    let token = launch(&h);
    h.command(14);
    ready(&h, false);
    assert_eq!(state(&h).token, token);
    h.drag(230., 140.);
    assert_eq!(h.step(0).event, 1101);
    assert_eq!(call(&h, token, AIR, &[A, B]), Err(REJECTED));
}

#[test]
fn rejected_rows_and_expired_due_do_not_release_or_resurrect_the_wrong_bank() {
    for rows in [
        vec![A, A],
        vec![PvWindow { id: 0, ..A }],
        vec![PvWindow { top: f64::NAN, ..A }],
        vec![PvWindow { left: A.right, ..A }],
        (1..=256).map(|id| PvWindow { id, ..A }).collect(),
    ] {
        let h = setup();
        let menu = open(&h);
        assert_eq!(call(&h, menu, RIGHT, &rows), Err(INVALID));
        assert_eq!(h.support(), 1);
        assert_eq!(state(&h).phase, PHASE_IDLE);
        assert_eq!(call(&h, menu, RIGHT, &[A, B]), Err(REJECTED));
    }
    for delay in [150, 151] {
        let h = setup();
        let prep = prepare(&h);
        h.step(delay);
        assert_eq!(call(&h, prep, VERIFY, &[A, B]).is_ok(), delay == 150);
    }
    for op in [MISS, RESET, CANCEL] {
        let h = setup();
        let prep = prepare(&h);
        send(&h, if op == RESET { 0 } else { prep }, op, &[]);
        assert_eq!(h.support(), 1);
        assert_eq!(call(&h, prep, VERIFY, &[A, B]), Err(REJECTED));
        assert_eq!(h.life().quiet_left_ms, 299_280);
    }
}

#[test]
fn contact_uses_real_roots_and_both_signed_heights_at_both_gap_limits() {
    for (size, foot) in [(96., 250.), (104., 250.), (96., 183.), (104., 128.)] {
        for gap in [0., 0.75, 0.75001] {
            for rise in [-0.10001, -0.10, 0., 0.10, 0.10001] {
                let mut manifest: Value = serde_json::from_slice(BUNDLED).unwrap();
                manifest["baseline"] = json!(foot as u32);
                let h = fixture(&serde_json::to_vec(&manifest).unwrap(), size as u32);
                unsafe { pv_bounds(h.0, -1000., -80., 0., 640.) };
                let b = size * 5. / 6.;
                let x = -752. - size / 2.;
                let a = PvWindow {
                    left: -900.,
                    right: -700.,
                    ..A
                };
                let w = PvWindow {
                    left: -700. + gap * b,
                    right: -390.,
                    top: a.top - rise * b,
                    ..B
                };
                let rows = [a, w];
                h.windows(&rows);
                h.release(x, a.top - size * foot / 256. + 1., 0., 0.);
                assert_eq!(h.support(), 1);
                sample(&h, 350, &rows);
                sample(&h, 300, &rows);
                ready(&h, false);
                let result = call(&h, 0, OPEN, &rows);
                if rise.abs() > 0.1 || gap > 0.75 {
                    assert_eq!(result, Err(REJECTED));
                    continue;
                }
                let prep = send(&h, result.unwrap().token, RIGHT, &rows);
                h.step(420);
                let air = send(&h, prep.token, VERIFY, &rows);
                let t = (24_f64.sqrt() + (24. - 40. * rise).sqrt()) / 20.;
                let ms = (1000. * t).ceil() as u32;
                assert_eq!(air.contact_ms, ms);
                let mut elapsed = 0;
                while elapsed < ms {
                    let q = send(&h, air.token, AIR, &rows);
                    assert_eq!(q.contact_ms, ms - elapsed);
                    let dt = (ms - elapsed).min(80);
                    let f = h.step(dt);
                    elapsed += dt;
                    if elapsed == ms {
                        assert_eq!(f.event, 1714);
                        assert_eq!(h.support(), 2);
                        assert!((f.base.y + size * foot / 256. - w.top).abs() < 1e-8);
                    } else {
                        assert_eq!(f.event, 1713);
                    }
                }
            }
        }
    }
}

#[test]
fn lost_target_keeps_the_same_arc_and_only_future_complete_feet_are_caught() {
    let low = PvWindow {
        id: 9,
        left: 323.,
        right: 571.,
        top: 239.,
        bottom: 620.,
    };
    for outcome in 0..5 {
        let h = setup();
        let token = launch(&h);
        h.step(80);
        let q = send(&h, token, AIR, &[A]);
        assert_eq!(q.contact_ms, 0);
        let mut elapsed = 80;
        let mut flight = None;
        while elapsed < 1400 {
            let rows = match outcome {
                0 => &[A][..],
                1 => &[A, low][..],
                2 => &[A, B][..],
                3 if elapsed > 490 => &[A, low, B][..],
                4 => &[
                    A,
                    PvWindow {
                        left: B.left + 250.,
                        right: B.right + 250.,
                        ..B
                    },
                ][..],
                _ => &[A][..],
            };
            send(&h, token, AIR, rows);
            let frame = h.step(10);
            elapsed += 10;
            if frame.flags & AIRBORNE == 0 {
                flight = Some(frame);
                break;
            }
            let t = f64::from(elapsed) / 1000.;
            assert_eq!(frame.event, 1713);
            assert!((frame.base.x - (200. + 131.2 * t / (24_f64.sqrt() / 10.))).abs() < 1e-7);
            assert!(
                (frame.base.y - (80.25 + 80. * (10. * t * t - 24_f64.sqrt() * t))).abs() < 1e-7
            );
        }
        let f = flight.unwrap();
        match outcome {
            1 | 3 => {
                assert_eq!((h.support(), f.event), (9, 1117));
                assert!(elapsed > 490);
            }
            2 => {
                assert_eq!((h.support(), f.event), (2, 1117));
                assert_eq!(elapsed, 490);
            }
            _ => {
                assert_eq!((h.support(), f.event), (0, 1119));
                assert_eq!(f.base.y, 624.);
            }
        }
        h.step(350);
        assert!((299_990..=300_000).contains(&h.life().quiet_left_ms));
    }
}

#[test]
fn dropped_or_late_samples_revoke_success_even_when_the_same_id_returns() {
    for delay in [79, 80, 150, 151] {
        let h = setup();
        let token = launch(&h);
        h.step(delay);
        let q = state(&h);
        assert_eq!(q.contact_ms, if delay <= 150 { 490 - delay } else { 0 });
        let mut t = delay;
        while t < 490 {
            send(&h, token, AIR, &[A, B]);
            let dt = (490 - t).min(75);
            h.step(dt);
            t += dt;
        }
        assert_eq!(h.step(0).event, if delay <= 150 { 1714 } else { 1117 });
    }
    let h = setup();
    let token = launch(&h);
    for _ in 0..6 {
        send(&h, token, AIR, &[A, B]);
        h.step(80);
    }
    assert_eq!(state(&h).contact_ms, 10);
    assert_eq!(h.step(10).event, 1713);
    assert_eq!(send(&h, token, AIR, &[A, B]).contact_ms, 0);
    assert_eq!(h.step(1200).event, 1000);
    assert_eq!(h.support(), 0);
}

#[test]
fn interruption_uses_a_neutral_no_glide_drop_while_an_ordinary_miss_does_not() {
    for kind in 0..6 {
        let h = setup();
        let token = launch(&h);
        let f = h.step(64);
        match kind {
            0 => {
                send(
                    &h,
                    token,
                    AIR,
                    &[
                        PvWindow {
                            id: 3,
                            left: 240.,
                            right: 241.,
                            top: 46.,
                            bottom: 52.,
                        },
                        A,
                        B,
                    ],
                );
            }
            1 => {
                send(&h, 0, RESET, &[]);
            }
            2 => h.command(5),
            3 => h.command(9),
            4 => unsafe {
                pv_bounds(h.0, 0., 0., 900., 720.);
            },
            _ => {
                assert_eq!(unsafe { pv_life_sync(h.0, T, 0, 1) }, 0);
                assert_eq!(h.step(0).base.next_ms, 0);
                assert_eq!(unsafe { pv_life_sync(h.0, T + 500, 0, 0) }, 0);
            }
        }
        assert_eq!(state(&h).phase, PHASE_IDLE);
        assert_eq!(h.step(0).base.x, f.base.x);
        assert_eq!(h.step(0).flags & CROSS_AIR, 0);
        assert_eq!(h.step(240).event, 1006, "kind={kind}");
        assert_eq!(h.support(), 0);
    }
}
