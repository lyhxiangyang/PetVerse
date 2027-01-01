use super::*;

#[test]
fn empty_store_is_a_real_v5_snapshot() {
    let file = Fixture::new();
    let (store, loaded) = file.open_pack(&stamp()).unwrap();
    assert!(loaded.is_none());
    assert_eq!(
        store.identity(),
        Identity {
            pack_id: stamp().pack_id,
            instance_id: None,
            epoch: 0
        }
    );
    assert!(store.roster().unwrap().is_empty());
}

#[test]
fn simultaneous_initializers_observe_the_same_complete_database() {
    let file = Fixture::new();
    let ready = std::sync::Barrier::new(2);
    let open = || {
        ready.wait();
        schema::open(file.path(), Mode::Fixture).unwrap()
    };
    let (left, right) = std::thread::scope(|scope| {
        let other = scope.spawn(open);
        (open(), other.join().unwrap())
    });
    for db in [&left, &right] {
        assert!(schema::inspect(db, Mode::Fixture).unwrap());
        assert_eq!(Active::read(db).unwrap(), Active { id: None, epoch: 0 });
    }
    let mut s = file.open().unwrap();
    first(&mut s, Some((START, 0)));
    for db in [&left, &right] {
        assert_eq!(Active::read(db).unwrap(), s.active);
    }
    assert_eq!(
        std::fs::read_dir(file.0.parent().unwrap()).unwrap().count(),
        1
    );
}

const PREFS: Preferences = Preferences {
    paused: true,
    reduced: true,
    size: 104,
};

fn other() -> PackStamp {
    PackStamp::new(OTHER, "1.0.0", [9; 32]).unwrap()
}

#[test]
fn canonical_ids_and_versions_are_checked_before_registration() {
    for variant in ["8", "9", "a", "b"] {
        let text = ID.replace("-8def", &format!("-{variant}def"));
        assert_eq!(PackId::parse(&text).unwrap().as_str(), text);
        assert_eq!(InstanceId::parse(&text).unwrap().to_string(), text);
    }
    let file = Fixture::new();
    let store = file.open().unwrap();
    for bad in [
        "".into(),
        ID.to_uppercase(),
        ID.replace('-', ""),
        format!("{{{ID}}}"),
        format!("urn:uuid:{ID}"),
        "00000000-0000-0000-0000-000000000000".into(),
        ID.replace("4abc", "7abc"),
        ID.replace("8def", "cdef"),
        ID.replace("8def", "0def"),
        format!(" {ID}"),
        format!("{ID} "),
        format!("{ID}\0"),
        ID.replace("abc", "Abc"),
        ID.replace("abc", "星"),
    ] {
        assert!(PackId::parse(&bad).is_none());
        assert!(InstanceId::parse(&bad).is_none());
        assert!(PackStamp::new(&bad, "0.9.0", [0; 32]).is_none());
        assert!(
            store
                .db
                .execute("INSERT INTO identity VALUES(?1,2)", [&bad])
                .is_err()
        );
    }
    for bad in [
        "",
        "0",
        "0.0",
        "1.2.3.4",
        ".1.1",
        "1.2.",
        "1.２.3",
        "1.0.00",
        "00.0.1",
        "1.2.+1",
        "1000000.1.2",
        "1.2.3 ",
    ] {
        assert!(PackStamp::new(ID, bad, [0; 32]).is_none(), "{bad}");
    }
    assert_eq!(
        PackStamp::new(ID, "0.999999.12", [0; 32]).unwrap().version,
        [0, 999999, 12]
    );
}

#[test]
fn id_reservations_cover_both_kinds_and_only_generated_collisions_are_retried() {
    let file = Fixture::adopted();
    let mut store = file.open().unwrap();
    let instance = store.identity().instance_id.unwrap();
    let collision = PackStamp::new(instance.as_str(), "1.0.0", [0; 32]).unwrap();
    assert_eq!(
        switch(&mut store, &collision, Change::New("新"), START).unwrap_err(),
        StoreError::Conflict
    );
    let tx = store.db.transaction().unwrap();
    let pack = InstanceId::parse(ID).unwrap();
    let free = InstanceId::parse(OTHER).unwrap();
    let mut attempts = 0;
    assert_eq!(
        registry::allocate(&tx, || {
            attempts += 1;
            instance
        })
        .unwrap_err(),
        StoreError::Conflict
    );
    assert_eq!(attempts, 4);
    let mut ids = [pack, instance, free].into_iter();
    assert_eq!(
        registry::allocate(&tx, || ids.next().unwrap()).unwrap(),
        free
    );
    assert!(
        tx.execute("INSERT INTO identity VALUES(?1,1)", [instance.as_str()])
            .is_err()
    );
    assert!(
        tx.execute(
            "INSERT INTO pet(instance_id,pack_id,adopted_at,nickname) VALUES(?1,?1,1,'x')",
            [ID]
        )
        .is_err()
    );
    assert!(
        tx.execute(
            "INSERT INTO pet(instance_id,pack_id,adopted_at,nickname) VALUES(?1,?1,1,'x')",
            [OTHER]
        )
        .is_err()
    );
    tx.rollback().unwrap();
    assert_eq!(file.open().unwrap().roster().unwrap().len(), 1);
}

#[test]
fn two_same_name_adoptions_and_a_second_pack_keep_three_complete_snapshots() {
    let file = Fixture::new();
    let mut s = file.open().unwrap();
    let initial = first(&mut s, Some((START, 480)));
    let a = s.identity().instance_id.unwrap();
    let (p, q) = (stamp(), other());
    let life = LifeRecord {
        energy: 31,
        intents: intents::example(),
        play_habit: 1,
        quiet_left_ms: 300_000,
        reward_left_ms: 5000,
        rng_state: u64::MAX,
        ..initial.life
    };
    s.save_life(76, 3, &life).unwrap();
    s.try_set_preferences(PREFS).unwrap();
    let seen = ProactiveRecord {
        options: 7,
        last_shown_ms: START,
        missed: 2,
        line_ms: [START; 64],
        topic_ms: [START; 7],
        last_night_day: Some(START / 86_400_000),
        ..Default::default()
    };
    assert_eq!(s.save_proactive(&seen).unwrap(), 1);
    let fresh = switch(&mut s, &p, Change::New("玉兔"), START)
        .unwrap()
        .unwrap();
    let b = s.identity().instance_id.unwrap();
    assert_ne!(a, b);
    assert_eq!(fresh.life.intents, life::IntentHistory::default());
    assert_eq!(fresh.profile.name, initial.profile.name);
    assert_eq!(fresh.profile.prefs, initial.profile.prefs);
    assert_eq!(
        (
            fresh.life.energy,
            fresh.life.play_habit,
            fresh.life.reward_left_ms,
            fresh.profile.mood,
            fresh.profile.habit
        ),
        (75, 0, 0, 65, 0)
    );
    assert_eq!(fresh.proactive, Some(ProactiveRecord::default()));
    assert_eq!(
        s.save_proactive(&ProactiveRecord {
            options: 9,
            ..Default::default()
        })
        .unwrap(),
        1
    );
    let third = switch(&mut s, &q, Change::New("玉兔"), START)
        .unwrap()
        .unwrap();
    let c = s.identity().instance_id.unwrap();
    assert_ne!(c, a);
    assert_ne!(c, b);
    assert_eq!(third.proactive, Some(ProactiveRecord::default()));
    let rows = s.roster().unwrap();
    assert_eq!(rows.len(), 3);
    assert_eq!(rows.iter().filter(|r| r.pack_id == p.pack_id).count(), 2);
    assert!(
        rows.iter()
            .all(|r| r.name == "玉兔" && r.active == (r.instance_id == c))
    );
    assert!(
        rows.windows(2)
            .all(|w| w[0].instance_id.as_str() < w[1].instance_id.as_str())
    );
    s.try_rename("另外一只").unwrap();
    assert_eq!(
        s.db.query_one("SELECT count(*) FROM identity", [], |r| r.get::<_, i64>(0))
            .unwrap(),
        5
    );
    let active = s.identity();
    drop(s);
    for _ in 0..3 {
        let (mut second, cold) = file.open_pack(&q).unwrap();
        assert_eq!(second.identity(), active);
        assert_eq!(cold.unwrap().profile.name, "另外一只");
        assert_eq!(
            switch(&mut second, &q, Change::Select(a), START).unwrap_err(),
            StoreError::PackMismatch
        );
        assert_eq!(
            switch(
                &mut second,
                &q,
                Change::Select(InstanceId::generate()),
                START
            )
            .unwrap_err(),
            StoreError::NotFound
        );
        assert_eq!(second.identity(), active);
    }
    let (mut s, _) = file.open_pack(&q).unwrap();
    let restored = switch(&mut s, &p, Change::Select(a), START + 1000)
        .unwrap()
        .unwrap();
    assert_eq!(
        restored.profile,
        Profile {
            mood: 76,
            habit: 3,
            prefs: PREFS,
            ..initial.profile
        }
    );
    assert_eq!(
        restored.proactive,
        Some(ProactiveRecord {
            revision: 1,
            ..seen
        })
    );
    assert_eq!(
        restored.life,
        LifeRecord {
            last_seen_ms: START + 1000,
            quiet_left_ms: 299_000,
            reward_left_ms: 4000,
            mind: crate::routine::Temperament::from_seed(restored.profile.seed)
                .mind(life.mind, 76, 31),
            ..life
        }
    );
    s.try_rename("另一名字").unwrap();
    let later = switch(&mut s, &p, Change::Select(b), START + 1000)
        .unwrap()
        .unwrap();
    assert_eq!(later.profile, fresh.profile);
    assert_eq!(later.proactive.unwrap().options, 9);
    assert_eq!(s.roster().unwrap().iter().filter(|r| r.active).count(), 1);
    let same = s.identity();
    assert!(
        switch(&mut s, &p, Change::Select(b), START + 1000)
            .unwrap()
            .is_none()
    );
    assert_eq!(s.identity(), same);
}

#[test]
fn explicit_switch_credits_an_absence_once_and_only_at_activation() {
    let file = Fixture::new();
    let mut s = file.open().unwrap();
    let t = 1_704_067_200_000 - 60_000;
    let initial = first(&mut s, Some((t, 0)));
    let a = s.identity().instance_id.unwrap();
    let life = LifeRecord {
        quiet_left_ms: 300_350,
        reward_left_ms: 5000,
        ..initial.life
    };
    s.save_life(65, 0, &life).unwrap();
    switch(&mut s, &stamp(), Change::New("玉兔"), t).unwrap();
    let waiting = Stored::read(&s.db, a).unwrap();
    assert_eq!(waiting.life, LifeRecord { away: true, ..life });
    assert_eq!(
        s.change(2, &stamp(), Change::Select(a), None, leave(&s))
            .unwrap_err(),
        StoreError::Invalid
    );
    // This reader allows BEGIN IMMEDIATE and both life updates to succeed,
    // then prevents COMMIT. Nothing may leak into the session or the retry.
    let now = t + 35 * 60_000;
    let before = s.identity();
    let bytes = std::fs::read(&file.0).unwrap();
    let reader = file.connect();
    reader
        .execute_batch("BEGIN; SELECT * FROM pet_life")
        .unwrap();
    assert_eq!(
        switch(&mut s, &stamp(), Change::Select(a), now).unwrap_err(),
        StoreError::Busy
    );
    assert_eq!(s.identity(), before);
    assert!(s.db.is_autocommit());
    reader.execute_batch("ROLLBACK").unwrap();
    assert_eq!(Stored::read(&s.db, a).unwrap().life, waiting.life);
    assert!(std::fs::read(&file.0).unwrap() == bytes);
    let restored = switch(&mut s, &stamp(), Change::Select(a), now)
        .unwrap()
        .unwrap();
    let r = restored.life;
    assert_eq!(
        (
            r.days,
            r.energy,
            r.away,
            r.reward_left_ms,
            r.quiet_left_ms,
            r.offset_min
        ),
        (2, 86, false, 0, 0, Some(0))
    );
    drop(s);
    assert_eq!(file.open_pack(&stamp()).unwrap().1.unwrap().life, r);
}

#[test]
fn a_damaged_inactive_instance_is_not_a_missing_or_new_companion() {
    for sql in [
        "DELETE FROM pet_life WHERE instance_id=?1",
        "DELETE FROM pet_desktop WHERE instance_id=?1",
        "UPDATE pet_life SET away=0 WHERE instance_id=?1",
        // Keep the foreign keys consistent but violate canonical UUID syntax.
        "UPDATE identity SET id=substr(id,1,14)||'7'||substr(id,16) WHERE id=?1;
         UPDATE pet SET instance_id=substr(instance_id,1,14)||'7'||substr(instance_id,16)
           WHERE instance_id=?1;
         UPDATE pet_life SET instance_id=substr(instance_id,1,14)||'7'||substr(instance_id,16)
           WHERE instance_id=?1;
         UPDATE pet_desktop SET instance_id=substr(instance_id,1,14)||'7'||substr(instance_id,16)
           WHERE instance_id=?1;
         UPDATE pet_proactive SET instance_id=substr(instance_id,1,14)||'7'||substr(instance_id,16)
           WHERE instance_id=?1",
    ] {
        let file = Fixture::adopted();
        let mut s = file.open().unwrap();
        let a = s.identity().instance_id.unwrap();
        switch(&mut s, &stamp(), Change::New("玉兔"), START).unwrap();
        let active = s.identity();
        let db = file.connect();
        db.execute_batch("PRAGMA foreign_keys=OFF; PRAGMA ignore_check_constraints=ON")
            .unwrap();
        for statement in sql.split(';') {
            db.execute(statement, [a.as_str()]).unwrap();
        }
        assert!(
            !db.prepare("PRAGMA foreign_key_check")
                .unwrap()
                .exists([])
                .unwrap()
        );
        let before = std::fs::read(&file.0).unwrap();
        assert_eq!(s.roster().unwrap_err(), StoreError::Corrupt);
        assert_eq!(
            switch(&mut s, &stamp(), Change::Select(a), START).unwrap_err(),
            StoreError::Corrupt
        );
        assert_eq!(
            switch(&mut s, &stamp(), Change::New("再领养"), START).unwrap_err(),
            StoreError::Corrupt
        );
        assert_eq!(s.identity(), active);
        file.reject_unchanged(sql);
        assert!(std::fs::read(&file.0).unwrap() == before);
    }
}

#[test]
fn profile_edits_distinguish_a_busy_writer_or_commit_from_a_stale_binding() {
    let file = Fixture::adopted();
    let mut s = file.open().unwrap();
    let mut other = file.open().unwrap();
    let initial = s.load_with_life().unwrap();
    let db = file.connect();
    assert_eq!(s.try_rename(" "), Err(StoreError::Invalid));
    assert_eq!(
        s.try_set_preferences(Preferences { size: 97, ..PREFS }),
        Err(StoreError::Invalid)
    );
    for lock in ["BEGIN IMMEDIATE", "BEGIN; SELECT * FROM pet"] {
        db.execute_batch(lock).unwrap();
        assert_eq!(s.try_rename("写忙"), Err(StoreError::Busy));
        assert_eq!(s.try_set_preferences(PREFS), Err(StoreError::Busy));
        assert!(s.db.is_autocommit());
        db.execute_batch("ROLLBACK").unwrap();
        assert_eq!(s.load_with_life().unwrap(), initial);
    }
    s.try_rename("可重试").unwrap();
    s.try_set_preferences(PREFS).unwrap();
    assert_eq!(other.try_rename("旧资料"), Err(StoreError::Stale));
    assert_eq!(other.try_set_preferences(PREFS), Err(StoreError::Stale));
    let mut stale = file.open().unwrap();
    switch(&mut s, &stamp(), Change::New("新伙伴"), START).unwrap();
    assert_eq!(stale.try_rename("旧回调"), Err(StoreError::Stale));
    assert_eq!(stale.try_set_preferences(PREFS), Err(StoreError::Stale));
    let (p, _) = s.load_with_life().unwrap().unwrap();
    assert_eq!(p.name, "新伙伴");
    assert_ne!(p.prefs, PREFS);
}

#[test]
fn stale_writers_fail_after_a_b_a_even_at_identical_speech_revisions() {
    let file = Fixture::new();
    let mut s = file.open().unwrap();
    let mut empty = file.open().unwrap();
    let initial = first(&mut s, Some((START, 480)));
    assert_eq!(
        empty
            .change(0, &stamp(), Change::First("并发"), None, None)
            .unwrap_err(),
        StoreError::Stale
    );
    assert_eq!(empty.identity().epoch, 0);
    let mut stale = file.open().unwrap();
    stale.check_proactive(0).unwrap();
    let a = stale.identity().instance_id.unwrap();
    switch(&mut s, &stamp(), Change::New("玉兔"), START).unwrap();
    assert_eq!(stale.roster().unwrap_err(), StoreError::Stale);
    switch(&mut s, &stamp(), Change::Select(a), START).unwrap();
    assert_eq!(s.identity().epoch, 3);
    let before = std::fs::read(&file.0).unwrap();
    assert!(stale.check_proactive(0).is_err());
    assert!(
        stale
            .save_proactive(&ProactiveRecord {
                options: 7,
                ..Default::default()
            })
            .is_err()
    );
    assert_eq!(stale.try_rename("旧名"), Err(StoreError::Stale));
    assert_eq!(stale.try_set_preferences(PREFS), Err(StoreError::Stale));
    assert!(stale.save_life(70, 1, &initial.life).is_err());
    assert_eq!(
        switch(&mut stale, &stamp(), Change::New("迟到"), START).unwrap_err(),
        StoreError::Stale
    );
    assert_eq!(
        s.change(
            1,
            &stamp(),
            Change::New("迟到"),
            Some((START, 480)),
            leave(&s)
        )
        .unwrap_err(),
        StoreError::Stale
    );
    assert!(std::fs::read(&file.0).unwrap() == before);
}

#[test]
fn pack_registration_detects_same_version_conflicts_and_only_promotes_trusted_upgrades() {
    let file = Fixture::new();
    let mut old = file.open().unwrap();
    first(&mut old, Some((START, 0)));
    let a = old.identity().instance_id.unwrap();
    let sibling = switch(&mut old, &stamp(), Change::New("另一只"), START)
        .unwrap()
        .unwrap();
    let b = old.identity().instance_id.unwrap();
    switch(&mut old, &stamp(), Change::Select(a), START).unwrap();
    old.try_rename("昵称").unwrap();
    old.try_set_preferences(PREFS).unwrap();
    let mut life = leave(&old).unwrap().2;
    life.energy = 52;
    life.rng_state = 0;
    old.save_life(89, 7, &life).unwrap();
    old.save_proactive(&ProactiveRecord {
        options: 3,
        ..Default::default()
    })
    .unwrap();
    let original = old.load_with_life().unwrap();
    let previous = old.identity();
    for bad in [
        other(),
        PackStamp::new(ID, "1.2.3", [2; 32]).unwrap(),
        PackStamp::new(ID, "1.2.2", [1; 32]).unwrap(),
    ] {
        let bytes = std::fs::read(&file.0).unwrap();
        assert_eq!(
            file.open_pack(&bad).err().unwrap(),
            if bad.pack_id != stamp().pack_id {
                StoreError::PackMismatch
            } else {
                StoreError::Conflict
            }
        );
        assert!(std::fs::read(&file.0).unwrap() == bytes);
    }
    let next = PackStamp::new(ID, "1.10.0", [8; 32]).unwrap();
    assert!(Store::open(file.path(), &next, Mode::Local).is_err());
    let before = std::fs::read(&file.0).unwrap();
    let reader = file.connect();
    reader.execute_batch("BEGIN; SELECT * FROM pack").unwrap();
    assert_eq!(file.open_pack(&next).err(), Some(StoreError::Busy));
    reader.execute_batch("ROLLBACK").unwrap();
    assert!(std::fs::read(&file.0).unwrap() == before);
    assert_eq!(file.open().unwrap().identity(), previous);
    let (mut upgraded, loaded) = file.open_pack(&next).unwrap();
    assert_eq!(
        upgraded.identity(),
        Identity {
            epoch: previous.epoch + 1,
            ..previous
        }
    );
    assert_eq!(upgraded.load_with_life().unwrap(), original);
    assert_eq!(loaded.unwrap().proactive.unwrap().options, 3);
    assert_eq!(old.try_rename("旧版覆盖"), Err(StoreError::Stale));
    assert!(old.check_proactive(1).is_err());
    assert_eq!(
        file.open_pack(&next).unwrap().0.identity(),
        upgraded.identity()
    );
    assert_eq!(file.open().err(), Some(StoreError::Conflict));
    let second = switch(&mut upgraded, &next, Change::Select(b), START)
        .unwrap()
        .unwrap();
    assert_eq!(second.profile, sibling.profile);
    assert_eq!(second.proactive, sibling.proactive);
    assert_eq!(second.life.rng_state, sibling.life.rng_state);
    assert_eq!(upgraded.roster().unwrap().len(), 2);
    assert_eq!(upgraded.identity().instance_id, Some(b));
}

#[test]
fn preview_cannot_observe_or_alter_a_local_profile_or_grant_permissions() {
    let file = Fixture::new();
    let pack = *crate::pack::bundled().unwrap().stamp();
    assert!(Store::open(file.path(), &pack, Mode::Preview).is_err());
    assert!(Store::open("file::memory:?cache=shared", &pack, Mode::Preview).is_err());
    assert!(Store::open("file::memory:?cache=shared", &pack, Mode::Local).is_err());
    assert!(Store::open(file.path(), &other(), Mode::Local).is_err());
    assert!(!file.0.exists());
    let (mut local, _) = Store::open(file.path(), &pack, Mode::Local).unwrap();
    first(&mut local, Some((START, 480)));
    local
        .save_proactive(&ProactiveRecord {
            options: 7,
            ..Default::default()
        })
        .unwrap();
    let bytes = std::fs::read(&file.0).unwrap();
    let mut forged = pack;
    forged.version = [999999, 0, 0];
    forged.manifest_sha256 = [9; 32];
    assert!(Store::open(file.path(), &forged, Mode::Local).is_err());
    let (mut one, _) = Store::open(":memory:", &pack, Mode::Preview).unwrap();
    let (mut two, _) = Store::open(":memory:", &pack, Mode::Preview).unwrap();
    first(&mut one, None);
    first(&mut two, None);
    assert_ne!(one.identity(), two.identity());
    assert_ne!(one.identity(), local.identity());
    one.try_rename("预览").unwrap();
    assert_eq!(two.roster().unwrap()[0].name, "玉兔");
    assert!(one.check_proactive(0).is_err());
    assert!(
        one.save_proactive(&ProactiveRecord {
            options: 1,
            ..Default::default()
        })
        .is_err()
    );
    assert_eq!(two.load_proactive().unwrap(), ProactiveRecord::default());
    assert!(std::fs::read(&file.0).unwrap() == bytes);
    assert_eq!(
        std::fs::read_dir(file.0.parent().unwrap()).unwrap().count(),
        1
    );
}

#[test]
fn every_failed_switch_leaves_the_source_session_and_all_rows_intact() {
    let file = Fixture::new();
    let mut s = file.open().unwrap();
    let initial = first(&mut s, Some((START, 480)));
    let before = s.identity();
    let bytes = std::fs::read(&file.0).unwrap();
    let db = file.connect();
    for lock in ["BEGIN IMMEDIATE", "BEGIN; SELECT * FROM pet"] {
        db.execute_batch(lock).unwrap();
        assert_eq!(
            switch(&mut s, &other(), Change::New("另一只"), START + 2000).unwrap_err(),
            StoreError::Busy
        );
        assert_eq!(s.identity(), before);
        assert!(s.db.is_autocommit());
        db.execute_batch("ROLLBACK").unwrap();
        assert!(std::fs::read(&file.0).unwrap() == bytes);
    }
    for stage in [
        "INSERT ON pet",
        "INSERT ON pet_life",
        "INSERT ON pet_proactive",
        "UPDATE ON app_state",
    ] {
        s.db.execute_batch(&format!(
            "CREATE TEMP TRIGGER stop BEFORE {stage} BEGIN SELECT RAISE(ABORT,'test'); END"
        ))
        .unwrap();
        assert!(switch(&mut s, &other(), Change::New("另一只"), START + 2000).is_err());
        s.db.execute_batch("DROP TRIGGER stop").unwrap();
        assert!(s.db.is_autocommit());
        assert_eq!(s.identity(), before);
        assert_eq!(s.roster().unwrap().len(), 1);
        assert_eq!(s.load_with_life().unwrap().unwrap().1, initial.life);
        assert!(std::fs::read(&file.0).unwrap() == bytes);
    }
    s.try_rename("原实例仍可用").unwrap();
    switch(&mut s, &other(), Change::New("另一只"), START + 2000).unwrap();
    assert_eq!(s.identity().epoch, before.epoch + 1);
}

#[test]
fn saturated_epoch_or_revisions_do_not_wrap() {
    let file = Fixture::adopted();
    file.connect()
        .execute_batch(
            "UPDATE app_state SET epoch=9223372036854775807;
        UPDATE pet SET profile_rev=9223372036854775807,life_rev=9223372036854775807;",
        )
        .unwrap();
    let mut s = file.open().unwrap();
    assert_eq!(s.try_rename("新昵称"), Err(StoreError::Conflict));
    assert!(s.save_life(70, 1, &leave(&s).unwrap().2).is_err());
    let file = Fixture::adopted();
    file.connect()
        .execute_batch("UPDATE app_state SET epoch=9223372036854775807;")
        .unwrap();
    let mut s = file.open().unwrap();
    assert_eq!(
        switch(&mut s, &stamp(), Change::New("新伙伴"), START).unwrap_err(),
        StoreError::Conflict
    );
    assert_eq!(s.roster().unwrap().len(), 1);
}
