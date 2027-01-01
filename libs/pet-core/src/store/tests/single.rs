use super::*;
use crate::pack;

const SINGLE_ID: i32 = 0x50563138; // "PV18" in the SQLite header

fn star() -> PackStamp {
    *pack::bundled().unwrap().stamp()
}

fn single(file: &Fixture) -> Store {
    Store::open(file.path(), &star(), Mode::Single).unwrap().0
}

#[track_caller]
fn rejected(file: &Fixture, error: StoreError) {
    let bytes = std::fs::read(&file.0).unwrap();
    assert_eq!(Store::local_identity(file.path()), Err(error));
    assert_eq!(
        Store::open(file.path(), &star(), Mode::Single).err(),
        Some(error)
    );
    assert!(bytes == std::fs::read(&file.0).unwrap());
}

#[test]
fn a_probe_is_read_only_and_does_not_publish_or_reserve_a_pack() {
    let file = Fixture::new();
    assert_eq!(Store::local_identity(file.path()), Ok(None));
    assert_eq!(
        std::fs::read_dir(file.0.parent().unwrap()).unwrap().count(),
        0
    );
    let s = single(&file);
    let bytes = std::fs::read(&file.0).unwrap();
    let db = schema::probe(file.path()).unwrap().unwrap();
    assert!(db.is_readonly("main").unwrap());
    assert_eq!(Store::local_identity(file.path()), Ok(None));
    assert!(s.roster().unwrap().is_empty());
    assert_eq!(
        db.query_one("SELECT count(*) FROM pack", [], |r| r.get::<_, i64>(0))
            .unwrap(),
        0
    );
    assert_eq!(
        db.pragma_query_value(None, "user_version", |r| r.get::<_, i64>(0))
            .unwrap(),
        5
    );
    assert_eq!(
        db.pragma_query_value(None, "application_id", |r| r.get::<_, i32>(0))
            .unwrap(),
        SINGLE_ID
    );
    assert!(bytes == std::fs::read(&file.0).unwrap());
    assert_eq!(
        std::fs::read_dir(file.0.parent().unwrap()).unwrap().count(),
        1
    );
}

#[test]
fn prior_single_marker_is_never_opened_as_either_current_format() {
    use crate::api::{self, PvIdentity};
    for (version, marker) in [
        (4, b"PV10"),
        (3, b"PV11"),
        (4, b"PV11"),
        (3, b"PV12"),
        (4, b"PV12"),
        (5, b"PV12"),
        (3, b"PV13"),
        (4, b"PV13"),
        (5, b"PV13"),
        (3, b"PV14"),
        (4, b"PV14"),
        (5, b"PV14"),
        (3, b"PV15"),
        (4, b"PV15"),
        (5, b"PV15"),
        (3, b"PV16"),
        (4, b"PV16"),
        (5, b"PV16"),
        (3, b"PV17"),
        (4, b"PV17"),
        (5, b"PV17"),
        (4, b"PV18"),
        (6, b"PV18"),
    ] {
        let file = Fixture::new();
        first(&mut single(&file), Some((START, 0)));
        let db = file.connect();
        db.pragma_update(None, "application_id", i32::from_be_bytes(*marker))
            .unwrap();
        db.pragma_update(None, "user_version", version).unwrap();
        drop(db);
        let original = std::fs::read(&file.0).unwrap();
        rejected(&file, StoreError::Version);
        assert_eq!(
            Store::open(file.path(), &star(), Mode::Local).err(),
            Some(StoreError::Version)
        );
        let path = std::ffi::CString::new(file.path()).unwrap();
        let mut id = PvIdentity {
            epoch: 1,
            ..Default::default()
        };
        let pack = pack::bundled().unwrap();
        unsafe {
            assert_eq!(api::pv_local_identity(path.as_ptr(), &mut id), -17);
            assert_eq!(id, PvIdentity::default());
            for mode in [api::SINGLE, api::LOCAL] {
                let mut handle = std::ptr::null_mut();
                assert_eq!(
                    api::pv_open_pack_ex(path.as_ptr(), &pack, mode, &mut handle),
                    -17
                );
                assert!(handle.is_null());
            }
        }
        assert!(original == std::fs::read(&file.0).unwrap());
    }
}

#[test]
fn racing_local_and_single_initializers_publish_exactly_one_format() {
    let file = Fixture::new();
    let ready = std::sync::Barrier::new(2);
    let open = |mode| {
        ready.wait();
        schema::open(file.path(), mode).unwrap()
    };
    let (a, b) = std::thread::scope(|scope| {
        let other = scope.spawn(|| open(Mode::Single));
        (open(Mode::Local), other.join().unwrap())
    });
    let marker = |db: &Connection| {
        db.pragma_query_value(None, "application_id", |r| r.get::<_, i32>(0))
            .unwrap()
    };
    assert_eq!(marker(&a), marker(&b));
    let (winner, loser) = match marker(&a) {
        0 => (Mode::Local, Mode::Single),
        SINGLE_ID => (Mode::Single, Mode::Local),
        _ => panic!("unknown application ID"),
    };
    assert!(schema::inspect(&a, winner).unwrap());
    assert_eq!(schema::inspect(&b, loser), Err(StoreError::Version));
    assert_eq!(
        Store::open(file.path(), &star(), loser).err(),
        Some(StoreError::Version)
    );
    assert_eq!(
        std::fs::read_dir(file.0.parent().unwrap()).unwrap().count(),
        1
    );
}

#[test]
fn every_write_rechecks_the_open_mode_inside_its_transaction() {
    for (mode, changed) in [(Mode::Single, 0), (Mode::Local, SINGLE_ID)] {
        let file = Fixture::new();
        let (mut s, _) = Store::open(file.path(), &star(), mode).unwrap();
        let db = file.connect();
        let marker: i32 = db
            .pragma_query_value(None, "application_id", |r| r.get(0))
            .unwrap();
        assert_ne!(marker, changed);
        db.pragma_update(None, "application_id", changed).unwrap();
        assert_eq!(
            switch(&mut s, &star(), Change::First("合成"), START).unwrap_err(),
            StoreError::Version
        );
        db.pragma_update(None, "application_id", marker).unwrap();
        let before = first(&mut s, Some((START, 480)));
        db.pragma_update(None, "application_id", changed).unwrap();
        let bytes = std::fs::read(&file.0).unwrap();
        assert_eq!(s.try_rename("拒绝"), Err(StoreError::Version));
        assert!(s.save_life(70, 0, &before.life).is_err());
        assert_eq!(s.save_desktop(before.desktop), Err(StoreError::Version));
        assert_eq!(s.check_desktop(before.desktop), Err(StoreError::Version));
        assert!(
            s.save_proactive(&ProactiveRecord {
                options: 1,
                ..Default::default()
            })
            .is_err()
        );
        assert_eq!(s.roster(), Err(StoreError::Version));
        assert!(bytes == std::fs::read(&file.0).unwrap());
    }
}

#[test]
fn single_disallows_switch_even_in_store_and_never_upgrades_registration() {
    let file = Fixture::new();
    let mut store = single(&file);
    first(&mut store, Some((START, 480)));
    let id = store.identity();
    let bytes = std::fs::read(&file.0).unwrap();
    for change in [
        Change::New("第二只"),
        Change::Select(id.instance_id.unwrap()),
    ] {
        assert_eq!(
            switch(&mut store, &star(), change, START).unwrap_err(),
            StoreError::Invalid
        );
        assert_eq!(store.identity(), id);
    }
    assert!(bytes == std::fs::read(&file.0).unwrap());
    drop(store);
    let db = file.connect();
    let minor = star().version[1];
    for statement in [
        format!("UPDATE pack SET minor={}", minor - 1),
        format!("UPDATE pack SET minor={}", minor + 1),
        format!("UPDATE pack SET minor={minor},manifest_sha256=zeroblob(32)"),
    ] {
        db.execute_batch(&statement).unwrap();
        rejected(&file, StoreError::Conflict);
    }
}

#[test]
fn reject_unknown_or_multiple_instances_even_with_a_valid_marker() {
    let foreign = Fixture::adopted();
    foreign
        .connect()
        .pragma_update(None, "application_id", SINGLE_ID)
        .unwrap();
    rejected(&foreign, StoreError::PackMismatch);

    let file = Fixture::new();
    let (mut local, _) = Store::open(file.path(), &star(), Mode::Local).unwrap();
    first(&mut local, Some((START, 480)));
    switch(&mut local, &star(), Change::New("另一位"), START).unwrap();
    drop(local);
    rejected(&file, StoreError::Version);
    file.connect()
        .pragma_update(None, "application_id", SINGLE_ID)
        .unwrap();
    rejected(&file, StoreError::Conflict);
}

#[test]
fn only_an_existing_companion_can_survive_a_damaged_speech_extension() {
    let empty = Fixture::new();
    drop(single(&empty));
    empty
        .connect()
        .execute_batch("DROP TABLE pet_proactive")
        .unwrap();
    rejected(&empty, StoreError::Corrupt);

    let file = Fixture::new();
    let mut s = single(&file);
    first(&mut s, Some((START, 480)));
    let id = s.identity();
    drop(s);
    let db = file.connect();
    db.execute_batch("DROP TABLE pet_proactive").unwrap();
    assert_eq!(Store::local_identity(file.path()), Ok(Some(id)));
    let (mut reopened, snapshot) = Store::open(file.path(), &star(), Mode::Single).unwrap();
    assert!(snapshot.unwrap().proactive.is_none());
    assert!(reopened.check_proactive(0).is_err());
    reopened.try_rename("手动").unwrap();
    db.execute_batch("DELETE FROM pet_life").unwrap();
    rejected(&file, StoreError::Corrupt);
}

#[test]
fn desktop_schema_consent_and_collection_damage_never_become_fresh_adoptions() {
    for sql in [
        "DROP TABLE pet_desktop",
        "DELETE FROM pet_desktop",
        "UPDATE pet_desktop SET calm=1,revision=1",
        "UPDATE pet_desktop SET options=32,revision=1",
        "UPDATE pet_desktop SET options=16,play=21,revision=1",
        "UPDATE pet_desktop SET options=16,correction=3,revision=1",
        "UPDATE pet_desktop SET stars=1",
        "UPDATE pet_desktop SET gift=1,revision=1",
        "UPDATE pet_desktop SET due_ms=1700000000000,revision=1",
        "UPDATE pet_desktop SET gift=1,due_ms=1700000000000,stars=4294967295,revision=1",
        "UPDATE pet_desktop SET letters=4294967296,revision=1",
        "UPDATE pet_desktop SET anniversary=7,revision=1",
    ] {
        let file = Fixture::new();
        first(&mut single(&file), Some((START, 0)));
        let db = file.connect();
        db.execute_batch("PRAGMA ignore_check_constraints=ON")
            .unwrap();
        db.execute_batch(sql).unwrap();
        drop(db);
        rejected(&file, StoreError::Corrupt);
    }
}
