use super::*;

#[test]
fn revoking_is_immediate_under_a_write_lock_and_new_grants_never_leak() {
    for (attempt, applied) in [(0, 0), (1, 1), (5, 1), (11, 11)] {
        let db = FileDb::new();
        let mut h = Host::ready(&db, &invitations(), T, 3);
        h.show();
        let lock = db.connect();
        lock.execute_batch("BEGIN IMMEDIATE").unwrap();
        assert_eq!(h.set(attempt), -9);
        let s = h.state();
        assert_eq!(
            (s.options, s.saved_options, s.flags & (DIRTY | SAMPLE)),
            (applied, 3, DIRTY)
        );
        let wake = if applied == 1 { 60_000 } else { 0 };
        assert_eq!((s.token, s.next_ms, s.missed), (0, wake, 0));
        h.frame(HOUR);
        assert_eq!(h.state().flags & (DIRTY | SAMPLE), DIRTY);
        assert_eq!(h.state().next_ms, wake.min(1));
        lock.execute_batch("ROLLBACK").unwrap();
        assert_ne!(h.state().flags & DIRTY, 0);
        h.at += i64::from(HOUR);
        h.sync(0);
        assert_eq!(
            (h.state().saved_options, h.state().flags & DIRTY),
            (applied, 0)
        );
        drop(h);
        let h = Host::open(&db, &invitations(), T + 2 * i64::from(HOUR));
        assert_eq!(h.state().options, applied);
    }
    let db = FileDb::new();
    let h = Host::open(&db, &invitations(), T);
    let lock = db.connect();
    lock.execute_batch("BEGIN IMMEDIATE").unwrap();
    assert_eq!(h.set(7), -9);
    assert_eq!(
        (h.state().options, h.state().flags & (DIRTY | SAMPLE)),
        (0, 0)
    );
    lock.execute_batch("ROLLBACK").unwrap();
    h.sync(0);
    assert_eq!(h.state().saved_options, 0);
}

#[test]
fn stale_revision_and_damaged_extensions_close_only_the_new_feature() {
    let db = FileDb::new();
    let rows = invitations();
    let a = Host::ready(&db, &rows, T, 3);
    let b = Host::ready(&db, &rows, a.at, 3);
    a.prepare();
    b.show();
    a.send(a.input(SHOWN, 0), -9);
    assert_eq!((a.state().flags, a.state().options), (HAS_EXAMPLES, 0));
    a.pat();
    assert_eq!(db.identity().3, 1);
    drop(a);
    drop(b);
    db.connect()
        .execute_batch("ALTER TABLE pet_proactive ADD COLUMN future INTEGER")
        .unwrap();
    let h = Host::open(&db, &rows, T + i64::from(HOUR));
    assert_eq!((h.state().flags, h.state().next_ms), (HAS_EXAMPLES, 0));
    assert_eq!(h.set(1), -7);
    assert_eq!(h.frame(0).base.adopted, 1);
}

#[test]
fn expiry_and_answer_under_lock_each_save_their_target_once() {
    let db = FileDb::new();
    let mut h = Host::ready(&db, &invitations(), T, 3);
    let lock = db.connect();
    let record = || {
        lock.query_row("SELECT revision,missed FROM pet_proactive", [], |r| {
            Ok((r.get::<_, i64>(0)?, r.get::<_, u32>(1)?))
        })
        .unwrap()
    };
    for (op, target) in [(EXPIRE, 1), (YES, 0)] {
        h.show();
        h.advance(if op == EXPIRE { 15000 } else { 5000 });
        let before = record();
        let i = h.input(op, 0);
        lock.execute_batch("BEGIN IMMEDIATE").unwrap();
        h.send(i, -9);
        assert_eq!(
            (h.state().token, h.state().flags & DIRTY, h.state().missed),
            (0, DIRTY, target)
        );
        h.send(i, -7);
        assert_eq!(h.frame(0).event, Event::Front.code());
        lock.execute_batch("ROLLBACK").unwrap();
        assert_eq!(record(), before);
        h.advance(60_000);
        h.sync(0);
        assert_eq!(record(), (before.0 + 1, target));
        h.advance(HOUR);
    }
}

#[test]
fn character_previews_never_inherit_or_revoke_an_individuals_permissions() {
    let db = FileDb::new();
    let h = Host::ready(&db, &invitations(), T, 7);
    h.show();
    drop(h);
    for bytes in [
        crate::tests::GRID_A,
        crate::tests::GRID_B,
        pack::BUNDLED,
        pack::QINGYA,
    ] {
        let mut h = Host {
            ctx: crate::tests::preview(bytes),
            at: T,
        };
        assert!(!h.ctx.is_null());
        h.sync(0);
        assert_eq!(unsafe { pv_adopt(h.ctx, c"合成".as_ptr()) }, 0);
        h.advance(GRACE);
        assert_eq!(
            (h.state().options, h.state().flags, h.state().next_ms),
            (0, HAS_EXAMPLES, 0)
        );
        assert_eq!(h.set(7), -7);
        assert_eq!(h.set(0), -7);
        h.send(h.input(POLL, PAUSE), -7);
    }
    let h = Host::open(&db, &[], T + 1_000_000);
    assert_eq!(h.state().options, 7);
    assert_eq!(
        db.connect()
            .query_row("SELECT last_shown_ms FROM pet_proactive", [], |r| r
                .get::<_, i64>(0))
            .unwrap(),
        T + i64::from(GRACE)
    );
}

#[test]
fn dirty_deadline_backs_off_while_locked_flushes_once_and_never_samples_or_replays() {
    for op in [SHOWN, EXPIRE] {
        let db = FileDb::new();
        let mut h = Host::ready(&db, &invitations(), T, 3);
        let lock = db.connect();
        let saved = || {
            lock.query_row(
                "SELECT revision,last_shown_ms,missed FROM pet_proactive",
                [],
                |r| {
                    Ok((
                        r.get::<_, i64>(0)?,
                        r.get::<_, i64>(1)?,
                        r.get::<_, u32>(2)?,
                    ))
                },
            )
            .unwrap()
        };
        let paint = h.at;
        if op == SHOWN {
            h.prepare();
        } else {
            h.show();
            h.advance(15000);
        }
        let before = saved();
        lock.execute_batch("BEGIN IMMEDIATE").unwrap();
        h.send(h.input(op, 0), -9);
        for wait in [60_000, 120_000, 240_000, 300_000, 300_000] {
            let queued = h.state();
            assert_eq!(
                (
                    queued.next_ms,
                    queued.token,
                    queued.flags & (DIRTY | SAMPLE)
                ),
                (wait, 0, DIRTY)
            );
            assert_eq!(h.frame(0).base.next_ms, 0);
            for _ in 0..3 {
                h.sync(0);
                assert_eq!(h.event(1), queued);
                assert_eq!(h.event(POLL), queued);
            }
            h.advance(wait - 1);
            assert_eq!((h.state().next_ms, h.state().flags & SAMPLE), (1, 0));
            h.frame(1);
            h.at += 1;
            assert_eq!(h.state().flags & (DIRTY | SAMPLE), DIRTY);
            assert_eq!(saved(), before);
            if wait == 300_000 && h.at - paint > 900_000 {
                lock.execute_batch("ROLLBACK").unwrap();
            }
            h.sync(0);
            assert_eq!(h.event(POLL).phase, 0);
            assert_eq!(h.state().flags & SAMPLE, 0);
        }
        assert_eq!(h.state().flags & DIRTY, 0);
        assert_eq!(saved(), (before.0 + 1, paint, u32::from(op == EXPIRE)));
        for _ in 0..3 {
            h.sync(0);
        }
        assert_eq!(saved().0, before.0 + 1);
        let left = (paint + i64::from(HOUR) - h.at) as u32;
        h.advance(left - 1);
        assert_eq!((h.state().next_ms, h.state().flags & SAMPLE), (1, 0));
        assert_eq!(h.event(POLL).token, 0);
        h.advance(1);
        let fresh = h.show();
        assert_eq!(fresh.missed, u32::from(op == EXPIRE));
        assert_eq!(saved().1, paint + i64::from(HOUR));
    }
}

#[test]
fn blocked_sleep_muted_and_disabled_never_wake_or_restore_revoked_consent() {
    for mode in 0..7 {
        let db = FileDb::new();
        let mut h = Host::ready(&db, &invitations(), T, 3);
        let lock = db.connect();
        h.prepare();
        lock.execute_batch("BEGIN IMMEDIATE").unwrap();
        h.send(h.input(SHOWN, 0), -9);
        assert_eq!(h.state().next_ms, 60_000);
        match mode {
            0 => h.sync(4),
            1 => h.sync(2),
            2 => h.sync(16),
            3 => {
                h.send(
                    Input {
                        gate: 0,
                        ..h.input(1, 0)
                    },
                    0,
                );
            }
            4 => assert_eq!(h.set(11), -9),
            5 => assert_eq!(h.set(0), -9),
            _ => assert_eq!(unsafe { life::pv_life_sync(h.ctx, h.at, 0, 1) }, -9),
        }
        assert_eq!(
            (h.state().next_ms, h.state().flags & (DIRTY | SAMPLE)),
            (0, DIRTY)
        );
        h.frame(600_000);
        assert_eq!(
            (h.state().next_ms, h.state().flags & (DIRTY | SAMPLE)),
            (0, DIRTY)
        );
        lock.execute_batch("ROLLBACK").unwrap();
        h.at += 600_000;
        h.sync(0);
        h.event(1);
        let saved = if mode == 5 {
            0
        } else if mode == 4 {
            11
        } else {
            3
        };
        assert_eq!((h.state().options, h.state().saved_options), (saved, saved));
        assert_eq!(
            (h.state().token, h.state().flags & (DIRTY | SAMPLE)),
            (0, 0)
        );
        if matches!(mode, 4 | 5) {
            assert_eq!(h.state().next_ms, 0);
            if mode == 5 {
                assert_eq!(h.set(1), 0);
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
        }
    }
}
