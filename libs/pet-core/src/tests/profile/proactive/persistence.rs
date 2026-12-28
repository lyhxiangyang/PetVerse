use super::*;

#[test]
fn revoking_is_immediate_under_a_write_lock_and_new_grants_never_leak() {
    for (attempt, applied) in [(0, 0), (1, 1), (5, 1), (11, 11)] {
        let db = FileDb::new();
        let mut h = Host::ready(&db, &invitations(), T, 3);
        h.show();
        let lock = db.connect();
        lock.execute_batch("BEGIN IMMEDIATE").unwrap();
        assert_eq!(pv_proactive_set(h.ctx, attempt), -9);
        let s = h.state();
        assert_eq!(
            (s.options, s.saved_options, s.flags & (DIRTY | SAMPLE)),
            (applied, 3, DIRTY)
        );
        assert_eq!((s.token, s.next_ms, s.missed), (0, 0, 0));
        h.frame(HOUR);
        assert_eq!(s, h.state());
        lock.execute_batch("ROLLBACK").unwrap();
        assert_eq!(s, h.state());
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
    assert_eq!(pv_proactive_set(h.ctx, 7), -9);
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
    let bytes = invitations();
    let a = Host::ready(&db, &bytes, T, 3);
    let b = Host::ready(&db, &bytes, a.at, 3);
    a.prepare();
    b.show();
    a.send(a.input(SHOWN, 0), -9);
    assert_eq!((a.state().flags, a.state().options), (0, 0));
    a.action(1);
    assert_eq!(db.identity().3, 1);
    drop(a);
    drop(b);
    db.connect()
        .execute_batch("ALTER TABLE pet_proactive ADD COLUMN future INTEGER")
        .unwrap();
    let h = Host::open(&db, &bytes, T + i64::from(HOUR));
    assert_eq!((h.state().flags, h.state().next_ms), (0, 0));
    assert_eq!(pv_proactive_set(h.ctx, 1), -7);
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
        assert_eq!(h.frame(0).base.action, 15);
        lock.execute_batch("ROLLBACK").unwrap();
        assert_eq!(record(), before);
        h.sync(0);
        h.sync(0);
        assert_eq!(record(), (before.0 + 1, target));
        h.advance(HOUR);
    }
}

#[test]
fn legacy_packs_stay_silent_and_can_only_revoke_prior_permission() {
    for bytes in [crate::tests::GRID_A, crate::tests::GRID_B] {
        let db = FileDb::new();
        let pack = invitations();
        let h = Host::ready(&db, &pack, T, 7);
        h.show();
        drop(h);
        let h = Host::open(&db, bytes, T + 1_000_000);
        assert_eq!(
            (h.state().options, h.state().flags, h.state().next_ms),
            (0, 0, 0)
        );
        assert_eq!(pv_proactive_set(h.ctx, 1), -7);
        assert_eq!(pv_proactive_set(h.ctx, 0), 0);
        drop(h);
        let h = Host::open(&db, &pack, T + 2_000_000);
        assert_eq!(h.state().options, 0);
        assert_eq!(
            db.connect()
                .query_row("SELECT last_shown_ms FROM pet_proactive", [], |r| r
                    .get::<_, i64>(0))
                .unwrap(),
            T + i64::from(GRACE)
        );
    }
}
