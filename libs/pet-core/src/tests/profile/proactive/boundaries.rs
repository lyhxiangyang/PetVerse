use super::*;

#[test]
fn active_must_be_continuous_and_pause_cannot_finish_the_chain() {
    let fallback = fixture(vec![line(35, "break", "break", true)]);
    let normal = if pack::bundled().unwrap().proactive.is_empty() {
        &fallback[..]
    } else {
        pack::BUNDLED
    };
    for (count, gap, expect) in [(45, 60_000, false), (46, 60_000, true), (46, 75_001, false)] {
        let db = FileDb::new();
        seeded(&db);
        let bytes = if expect { normal } else { &fallback };
        let mut h = Host::ready(&db, bytes, T, 3);
        for n in 0..count {
            assert_ne!(h.state().flags & SAMPLE, 0);
            let a = h.send(h.input(POLL, 1), 0);
            assert_eq!((a.phase, a.next_ms), (0, 60_000));
            let interval = match (count, n) {
                // 44 intervals, each at least a minute, end 1 ms short.
                (45, 0..=42) => 61_364,
                (45, 43) => 2_699_999 - 43 * 61_364,
                (46, 3) => gap,
                _ => 60_000,
            };
            h.advance(interval);
        }
        let s = h.event(POLL);
        if !expect {
            assert_eq!(s.token, 0);
            continue;
        }
        assert_eq!(s.line_id, 35);
        assert_eq!(h.event(VERIFY).phase, 2);
        assert_eq!(h.event(SHOWN).remaining_ms, 15_000);
        h.advance(5000);
        let before = (h.life(), db.identity());
        assert_eq!(h.send(h.input(YES, 1), 0).phase, 4);
        assert_eq!(h.frame(0).base.tile, 165);
        h.advance(6000);
        assert_eq!(h.event(EXPIRE).missed, 0);
        assert_eq!(before, (h.life(), db.identity()));
    }
}

#[test]
fn known_prohibition_or_failure_cannot_be_downgraded_to_a_followup() {
    let bytes = invitations();
    for gate in [0, 1, 2, 3] {
        for idle in 0..=5 {
            let db = FileDb::new();
            let mut h = Host::ready(&db, &bytes, T, 3);
            h.action(1);
            h.advance(30_000);
            let v = h.send(
                Input {
                    gate,
                    ..h.input(POLL, idle)
                },
                0,
            );
            assert_eq!(
                v.phase != 0,
                gate >= 2 && matches!(idle, 2 | 4),
                "{gate} {idle}"
            );
            if v.phase != 0 {
                assert_eq!(v.flags & FOLLOWUP != 0, idle == 4);
                let blocked = Input {
                    gate: 0,
                    ..h.input(VERIFY, idle)
                };
                assert_eq!(h.send(blocked, 0).token, 0);
                assert_eq!(h.state().missed, 0);
            }
        }
    }
    for ms in [29_999, 30_000, 600_000, 600_001] {
        let db = FileDb::new();
        let mut h = Host::ready(&db, &bytes, T, 1);
        assert_eq!(h.state().next_ms, 0);
        h.action(1);
        h.advance(ms);
        assert_eq!(h.state().flags & SAMPLE, 0);
        let v = h.event(POLL);
        assert_eq!(v.flags & FOLLOWUP != 0, (30_000..=600_000).contains(&ms));
    }
}

#[test]
fn unavailable_idle_source_sleeps_until_contact_and_verify_rechecks_source() {
    let db = FileDb::new();
    let mut h = Host::ready(&db, &invitations(), T, 3);
    assert_eq!(h.send(h.input(POLL, 4), 0).next_ms, 0);
    h.advance(600_000);
    assert_eq!(h.state().flags & SAMPLE, 0);
    h.action(1);
    h.advance(30_000);
    assert_ne!(h.send(h.input(POLL, 4), 0).flags & FOLLOWUP, 0);
    assert_eq!(h.send(h.input(VERIFY, 2), 0).token, 0);
    h.advance(60_000);
    assert_eq!(h.event(POLL).phase, 1);
    assert_eq!(h.send(h.input(VERIFY, 5), 0).token, 0);
}

#[test]
fn local_hours_and_first_authorization_are_inclusive_only_at_the_correct_end() {
    let bytes = fixture(vec![
        line(3, "daily", "settled", false),
        line(13, "night", "night", false),
    ]);
    for (hour, delta, options, id) in [
        (8, -1, 7, 0),
        (8, 0, 3, 3),
        (21, -1, 7, 3),
        (21, 0, 3, 0),
        (21, 0, 7, 13),
        (23, -1, 7, 13),
        (23, 0, 7, 0),
    ] {
        let db = FileDb::new();
        let start = T + i64::from(hour - 9) * i64::from(HOUR) + delta - i64::from(GRACE);
        let mut h = Host::open(&db, &bytes, start);
        assert_eq!(pv_proactive_set(h.ctx, options), 0);
        h.advance(GRACE - 1);
        assert_eq!(h.event(POLL).token, 0);
        h.advance(1);
        assert_eq!(h.event(POLL).line_id, id);
    }
}

#[test]
fn clock_rollback_and_failed_clock_updates_drop_all_prepared_state() {
    let db = FileDb::new();
    let mut h = Host::ready(&db, &invitations(), T, 3);
    let v = h.show();
    h.at -= 2 * i64::from(HOUR);
    h.sync(0);
    assert_eq!((h.state().missed, h.state().token), (0, 0));
    h.send(
        Input {
            token: v.token,
            ..h.input(EXPIRE, 0)
        },
        -7,
    );
    h.advance(HOUR);
    assert_eq!(h.event(POLL).phase, 0);
    h.advance(2 * HOUR);
    let prepared = h.prepare();
    assert_eq!(unsafe { life::pv_life_sync(h.ctx, 999, 0, 0) }, -1);
    assert_eq!((h.state().next_ms, h.state().token), (0, 0));
    h.send(
        Input {
            token: prepared.token,
            ..h.input(SHOWN, 0)
        },
        -7,
    );
    h.sync(0);
    h.advance(GRACE);
    h.prepare();
    h.at += 86_400_000;
    h.sync(0);
    assert_eq!(h.state().phase, 0);
}

#[test]
fn twenty_four_hour_id_limit_topic_order_and_strict_stage_boundaries() {
    let db = FileDb::new();
    let bytes = fixture(vec![line(64, "daily", "settled", false)]);
    let mut h = Host::ready(&db, &bytes, T, 3);
    assert_eq!(h.show().line_id, 64);
    h.event(CANCEL);
    h.advance(24 * HOUR - 1);
    assert_eq!(h.event(POLL).token, 0);
    h.advance(60_000);
    assert_eq!(h.show().line_id, 64);
    for min_day in [91, 366] {
        let db = FileDb::new();
        seeded(&db);
        let mut row = line(25, "surprise", "settled", true);
        row["minDay"] = json!(min_day);
        let bytes = fixture(vec![row]);
        let mut h = Host::ready(&db, &bytes, T + i64::from(min_day - 2) * 86_400_000, 3);
        assert_eq!(h.life().days, min_day - 1);
        assert_eq!(h.event(POLL).token, 0);
        h.advance(24 * HOUR);
        assert_eq!(h.life().days, min_day);
        assert_eq!(h.show().line_id, 25);
    }
    let db = FileDb::new();
    let bytes = fixture(vec![
        line(1, "daily", "settled", false),
        line(2, "daily", "settled", false),
        line(7, "affection", "settled", true),
        line(8, "affection", "settled", true),
    ]);
    let mut h = Host::ready(&db, &bytes, T, 3);
    let first = h.show();
    h.event(CANCEL);
    h.advance(HOUR);
    let second = h.show();
    assert_ne!(first.kind, second.kind);
    h.event(CANCEL);
    h.advance(HOUR);
    let third = h.show();
    assert_eq!(first.kind, third.kind);
    assert_ne!(first.line_id, third.line_id);
}

#[test]
fn a_real_second_timeout_requires_three_hours_even_after_restart() {
    let bytes = fixture(vec![
        line(7, "affection", "settled", true),
        line(8, "affection", "settled", true),
        line(9, "affection", "settled", true),
    ]);
    let db = FileDb::new();
    let mut h = Host::ready(&db, &bytes, T, 3);
    h.show();
    h.advance(15000);
    assert_eq!(h.event(EXPIRE).missed, 1);
    h.advance(HOUR - 15000);
    h.show();
    h.advance(15000);
    assert_eq!(h.event(EXPIRE).missed, 2);
    let at = h.at;
    drop(h);
    let mut h = Host::open(&db, &bytes, at);
    h.advance(3 * HOUR - 15001);
    assert_eq!((h.state().next_ms, h.state().flags & SAMPLE), (1, 0));
    assert_eq!(h.event(POLL).token, 0);
    h.advance(1);
    h.show();
    assert_eq!(h.event(LATER).interval_ms, HOUR);
}

#[test]
fn a_forward_wall_jump_and_brief_hide_do_not_shorten_the_awake_limit() {
    let db = FileDb::new();
    let mut h = Host::ready(&db, &invitations(), T, 3);
    h.show();
    h.sync(4);
    h.at += 3 * i64::from(HOUR);
    h.sync(0);
    h.advance(HOUR - 1);
    assert_eq!(h.event(POLL).token, 0);
    h.advance(1);
    h.show();
    h.advance(15001);
    h.send(h.input(YES, 0), -7);
    assert_eq!((h.state().token, h.state().missed), (0, 0));
}

#[test]
fn late_evening_quota_survives_close_and_offset_changes() {
    let db = FileDb::new();
    seeded(&db);
    let bytes = fixture(vec![
        line(13, "night", "night", false),
        line(14, "night", "night", false),
    ]);
    let at = T + 12 * i64::from(HOUR);
    let h = Host::ready(&db, &bytes, at, 7);
    let shown = h.show();
    drop(h);
    let mut h = Host::ready(&db, &bytes, at + i64::from(HOUR), 7);
    assert_eq!(h.event(POLL).phase, 0);
    assert_eq!(unsafe { life::pv_life_sync(h.ctx, h.at, -60, 0) }, 0);
    assert_eq!(h.event(POLL).phase, 0);
    // The next local night is open but the original ID is still 1 ms
    // short of its independent 24-hour cooldown.
    h.advance(23 * HOUR - 1);
    assert_ne!(h.show().line_id, shown.line_id);
}

#[test]
fn muting_and_revoking_discard_an_active_run_and_never_regrant_idle() {
    let db = FileDb::new();
    let bytes = fixture(vec![line(35, "break", "break", true)]);
    let mut h = Host::ready(&db, &bytes, T, 3);
    for _ in 0..46 {
        h.send(h.input(POLL, 1), 0);
        h.advance(60_000);
    }
    assert_eq!(pv_proactive_set(h.ctx, 11), 0);
    assert_eq!((h.state().next_ms, h.state().flags & SAMPLE), (0, 0));
    assert_eq!(pv_proactive_set(h.ctx, 3), 0);
    h.advance(GRACE - 1);
    assert_eq!(h.state().flags & SAMPLE, 0);
    h.advance(1);
    assert_eq!(h.event(POLL).token, 0);
    assert_eq!(pv_proactive_set(h.ctx, 0), 0);
    assert_eq!(pv_proactive_set(h.ctx, 1), 0);
    h.advance(GRACE);
    assert_eq!(
        (
            h.state().options,
            h.state().next_ms,
            h.state().flags & SAMPLE
        ),
        (1, 0, 0)
    );
}
