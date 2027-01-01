//! Every geometry and input source in this matrix is synthetic.
use super::*;

fn pause() -> Input {
    Input {
        flags: FRESH | READY | PRECISE | PAUSE,
        ..typing()
    }
}

#[test]
fn k01_to_k09_lost_or_untrusted_input_never_grants_a_position_or_a_ticket() {
    for k in 1..=9 {
        for source in ["fresh", "unknown", "expired"] {
            let h = Host::same_seed(pack::BUNDLED, 19);
            let x = h.step(0).base.x;
            let time = match k {
                1 => 1200,
                2 => 2400,
                _ => 3400,
            };
            let input = match source {
                "fresh" => typing(),
                "unknown" => plain(),
                _ => Input {
                    age_ms: 101,
                    ..typing()
                },
            };
            let s = h.run(input, time);
            let observe = |i: Input| h.sample(if source == "fresh" { i } else { input });
            let end = match k {
                3 => observe(Input {
                    flags: typing().flags | BEAT,
                    ..typing()
                }),
                5 => observe(pause()),
                6 => {
                    observe(pause());
                    observe(typing())
                }
                7 => observe(Input {
                    caret: rect(265., 520., 267., 549.),
                    ..typing()
                }),
                8 => observe(Input {
                    flags: typing().flags | IME,
                    candidate: rect(710., 676., 1000., 771.),
                    ..typing()
                }),
                9 => h.op(RESET),
                _ => s,
            };
            if source == "fresh" {
                let expected = match k {
                    1 => (LOOK, 1),
                    2 => (WALK, 2),
                    3 => (LOOK, 5),
                    4 | 6 | 7 => (REST, 3),
                    5 => (LOOK, 4),
                    _ => (AVOID, 0),
                };
                assert_eq!((end.phase, end.stage), expected, "K{k}");
                if k >= 2 {
                    assert!(h.step(0).base.x < x);
                }
            } else {
                assert_eq!(h.step(0).base.x, x);
                assert_eq!(end.flags & EXACT, 0);
                assert_ne!(end.scene, WRITING);
                assert_ne!(end.phase, WALK);
                if source == "expired" {
                    assert_eq!(end.flags, ENABLED);
                }
            }
            assert_eq!(end.token, 0);
            h.step(500);
            let lost = h.op(STATE);
            assert_eq!(lost.flags & (SAFE | EXACT | CONTEXT | CHOICES), 0);
            assert_eq!(h.call(TALK, None, &[]), Err(-7));
            println!(
                "K{k:02} {source} phase={} stage={} expired_flags={}",
                end.phase, end.stage, lost.flags
            );
        }
    }
}

#[test]
fn expired_approach_hides_through_pauses_beat_dialogue_and_end_of_rest() {
    for point in 0..5 {
        let h = Host::same_seed(pack::QINGYA, 20);
        h.run(typing(), 3500);
        let old = match point {
            0 => h.sample(pause()),
            1 => h.sample(Input {
                flags: typing().flags | BEAT,
                ..typing()
            }),
            2 | 3 => {
                h.sample(pause());
                // A real double first cancels its single-click ticket.
                let ticket = unsafe { api::pv_probe_touch_v2(h.0, &h.step(0), 0.5, 0.5) };
                assert_ne!(ticket, 0);
                unsafe { api::pv_cancel_touch(h.0, ticket) };
                let q = h.op(TALK);
                assert!(h.text(q.token, LINE).contains("走"));
                if point == 3 {
                    h.answer(q.token, SECOND).unwrap()
                } else {
                    q
                }
            }
            _ => h.run(typing(), 14_000),
        };
        let frame = h.step(0);
        assert_ne!(frame.flags & flags::TAPPABLE, 0);
        h.step(499);
        assert_ne!(h.op(STATE).flags & SAFE, 0);
        let hidden = h.step(1);
        assert_eq!((hidden.flags, hidden.zone_set), (0, 0));
        let d = h.op(STATE);
        assert_eq!(
            (d.flags, d.phase, d.next_ms, d.token),
            (ENABLED | HIDE, AVOID, 500, 0)
        );
        assert_eq!(unsafe { api::pv_probe_touch_v2(h.0, &frame, 0.5, 0.5) }, 0);
        if old.token != 0 {
            assert!(h.text(old.token, LINE).is_empty());
            assert_eq!(h.answer(old.token, DISMISS), Err(-7));
        }
        assert_eq!(h.op(RESET).flags, ENABLED | HIDE);
        assert_eq!(h.sample(plain()).flags, ENABLED | SAFE);
        assert_ne!(h.step(0).input_stamp, frame.input_stamp);
        assert_eq!(unsafe { api::pv_probe_touch_v2(h.0, &frame, 0.5, 0.5) }, 0);
    }
}

#[test]
fn one_lane_never_crosses_an_obstacle_or_uses_a_caret_from_another_screen() {
    let h = Host::same_seed(pack::BUNDLED, 19);
    let x = h.step(0).base.x;
    assert_eq!(
        h.run(
            Input {
                editor: rect(-1510., 10., -75., 579.),
                caret: rect(-385., 455., -383., 468.),
                ..typing()
            },
            1400
        )
        .flags,
        ENABLED
    );
    let wall = PvWindow {
        id: 4,
        left: x - 300.,
        top: 200.,
        right: x - 10.,
        bottom: 800.,
    };
    for _ in 0..20 {
        let s = h
            .call(
                SAMPLE,
                Some(Input {
                    front: 4,
                    ..typing()
                }),
                &[wall],
            )
            .unwrap();
        assert_ne!(s.phase, WALK);
        assert_eq!(h.step(200).base.x, x);
    }
    assert_ne!(
        h.call(
            SAMPLE,
            Some(Input {
                front: 4,
                ..pause()
            }),
            &[wall]
        )
        .unwrap()
        .flags
            & CONTEXT,
        0
    );
    let q = h.op(TALK);
    assert!(!h.text(q.token, LINE).contains("走"));
    h.op(RESET);
    unsafe {
        pv_bounds(h.0, -1300., -60., -100., 740.);
    }
    assert_eq!(command(h.0, 13), 0);
    let f = h.step(0);
    assert!(f.base.x < 0.);
    // The original cooldown still applies after a change of screen.
    let negative = Input {
        editor: rect(-1230., 0., -200., 580.),
        caret: rect(-850., 512., -848., 529.),
        ..typing()
    };
    assert_eq!(h.run(negative, 2500).flags, ENABLED | SAFE | EXACT);
    assert_eq!(f.base.x, h.step(0).base.x);
}

#[test]
fn k06_resume_withdraws_a_hover_offer_but_preserves_an_explicit_invitation() {
    for explicit in [false, true] {
        let h = Host::same_seed(pack::BUNDLED, 19);
        if explicit {
            assert_eq!(unsafe { api::pv_perform(h.0, epoch(h.0), 0) }, 0);
        } else {
            assert_eq!(command(h.0, 14), 0);
            h.step(1200);
        }
        assert_ne!(h.step(0).flags & flags::INVITING, 0);
        h.sample(typing());
        assert_eq!(h.step(0).flags & flags::INVITING != 0, explicit);
    }
}

#[test]
fn focus_unavailable_fullscreen_muted_and_competing_ui_do_not_gain_authority() {
    use crate::proactive::api::pv_proactive_set;
    let file = FileDb::new();
    let h = Host::seeded(&file, pack::BUNDLED, 19);
    assert_eq!(h.sample(Input { gate: 3, ..plain() }).flags, ENABLED | SAFE);
    for i in [
        Input { gate: 0, ..plain() },
        Input { gate: 1, ..plain() },
        Input {
            flags: FRESH,
            ..plain()
        },
    ] {
        assert_eq!(h.sample(i).flags, ENABLED);
        assert_eq!(h.call(EXPLORE, None, &[]), Err(-7));
    }
    let q = h.question();
    assert_eq!(pv_proactive_set(h.0, epoch(h.0), 9), 0);
    assert_eq!(h.answer(q.token, FIRST), Err(-7));
    assert_eq!(h.run(plain(), 4000).flags, ENABLED);
    assert_eq!(pv_proactive_set(h.0, epoch(h.0), 0), 0);
    assert_eq!(unsafe { pv_life_sync(h.0, T + 6000, 0, 2) }, 0);
    assert_eq!(h.run(plain(), 5000).next_ms, 0);
    assert_eq!(h.step(0).flags, 0);
    assert_eq!(unsafe { pv_life_sync(h.0, T + 11000, 0, 0) }, 0);
    assert_eq!(h.op(STATE).flags, ENABLED);
    assert_ne!(h.sample(plain()).flags & SAFE, 0);
}

#[test]
fn revoked_memory_is_not_disclosed_by_a_second_handle_or_an_old_ticket() {
    let file = FileDb::new();
    let primary = Host::seeded(&file, pack::BUNDLED, 19);
    primary.arg(SET, 31);
    primary.arg(SET, 63);
    primary.arg(CORRECT, CALM);
    let stale = Host::single(&file, pack::BUNDLED);
    stale.run(plain(), 2200);
    let q = stale.op(TALK);
    assert!(stale.text(q.token, LINE).contains("记得"));
    primary.arg(SET, 15);
    assert!(stale.text(q.token, LINE).is_empty());
    assert_eq!(stale.answer(q.token, FIRST), Err(-9));
    assert_eq!(stale.op(STATE).token, 0);
    assert_eq!(stale.answer(q.token, FIRST), Err(-7));
    assert_eq!(
        memory(Host::single(&file, pack::BUNDLED).op(STATE)),
        [15, 0, 0, 0, 0]
    );
}
