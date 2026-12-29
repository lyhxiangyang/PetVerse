use super::*;
use crate::{api, pack, pv_close};

fn assert_local_open(file: &Fixture, expected: i32) {
    let path = std::ffi::CString::new(file.path()).unwrap();
    let pack = pack::bundled().unwrap();
    let mut ctx = std::ptr::null_mut();
    unsafe {
        let status = api::pv_open_pack_ex(path.as_ptr(), &pack, api::LOCAL, &mut ctx);
        assert_eq!(status, expected);
        assert_eq!(ctx.is_null(), status != 0);
        if status == 0 {
            pv_close(ctx);
        }
    }
}

// Recreate real v4 tables with a controlled DDL change. Let SQLite parse the
// result normally, including implicit indexes, instead of editing its catalog.
fn rebuilt(mut transform: impl FnMut(&str, &str) -> String) -> Fixture {
    let (source, _) = Store::open_fixture(":memory:", &stamp()).unwrap();
    let file = Fixture::new();
    let db = file.connect();
    let mut tables = source
        .db
        .prepare("SELECT name,sql FROM sqlite_schema WHERE type='table'")
        .unwrap();
    let mut rows = tables.query([]).unwrap();
    let mut count = 0;
    while let Some(row) = rows.next().unwrap() {
        let name: String = row.get(0).unwrap();
        let sql: String = row.get(1).unwrap();
        db.execute_batch(&transform(&name, &sql)).unwrap();
        count += 1;
    }
    assert_eq!(count, 6);
    db.execute_batch("INSERT INTO app_state VALUES(1,NULL,0); PRAGMA user_version=4")
        .unwrap();
    file
}

#[test]
fn whitespace_between_tokens_is_accepted_for_every_table_and_write_path() {
    let file = rebuilt(|_, sql| {
        let formatted = sql
            .replace(" (", "\n(\t")
            .replace(", ", ",")
            .replace(',', ",\r\n  ")
            .replace(" NOT NULL", "\tNOT  NULL")
            .replace(" STRICT", "\n STRICT");
        assert_ne!(sql, formatted);
        formatted
    });
    assert_local_open(&file, 0);
    let bundle = pack::bundled().unwrap();
    let current = bundle.stamp();
    let (mut store, _) = Store::open(file.path(), current, Mode::Local).unwrap();
    let pet = first(&mut store, Some((START, 0)));
    let a = store.identity().instance_id.unwrap();
    store.try_rename("空白").unwrap();
    store.save_life(70, 1, &pet.life).unwrap();
    store.check_proactive(0).unwrap();
    store
        .save_proactive(&ProactiveRecord {
            options: 1,
            ..Default::default()
        })
        .unwrap();
    switch(&mut store, current, Change::New("同包"), START).unwrap();
    drop(store);
    assert_local_open(&file, 0);
    let (mut reopened, _) = Store::open(file.path(), current, Mode::Local).unwrap();
    let selected = switch(&mut reopened, current, Change::Select(a), START)
        .unwrap()
        .unwrap();
    assert_eq!(selected.profile.name, "空白");
    assert_eq!(selected.profile.mood, 70);
    assert_eq!(selected.proactive.unwrap().options, 1);
}

#[test]
fn equivalent_column_counts_do_not_hide_changed_keys_types_or_checks() {
    for (table, from, to) in [
        // Removing all whitespace would hide this change to the UUID alphabet.
        ("identity", "'*[^0-9a-f]*'", "'*[^0-9a-f ]*'"),
        ("identity", "UNIQUE(id,kind)", "UNIQUE(kind,id)"),
        (
            "pack",
            "length(manifest_sha256)=32",
            "length(manifest_sha256)>=0",
        ),
        (
            "pack",
            "REFERENCES identity(id,kind)",
            "REFERENCES identity(kind,id)",
        ),
        ("pet", "seed INTEGER NOT NULL", "seed INTEGER"),
        ("pet", "habit BETWEEN 0 AND 20", "habit BETWEEN 0 AND 99"),
        ("pet", "DEFAULT 65", "DEFAULT 66"),
        ("pet", "nickname TEXT", "nickname ANY"),
        ("pet", " STRICT", ""),
        ("pet_life", "TEXT PRIMARY KEY", "TEXT NOT NULL UNIQUE"),
        (
            "pet_life",
            "recent_1 BETWEEN 0 AND 6",
            "recent_1 BETWEEN 0 AND 7",
        ),
        (
            "pet_life",
            "wait_6 BETWEEN 0 AND 255",
            "wait_6 BETWEEN 0 AND 256",
        ),
        (
            "pet_life",
            "turn_3 BETWEEN 0 AND 839",
            "turn_3 BETWEEN 0 AND 840",
        ),
        (
            "pet_life",
            "turn_1 INTEGER NOT NULL DEFAULT 0",
            "turn_1 INTEGER NOT NULL DEFAULT 1",
        ),
        (
            "pet_life",
            "energy BETWEEN 0 AND 100",
            "energy BETWEEN 0 AND 101",
        ),
        ("app_state", " REFERENCES pet(instance_id)", ""),
        ("app_state", "CHECK(singleton=1)", "CHECK(singleton>=1)"),
    ] {
        let file = rebuilt(|name, sql| {
            if name != table {
                return sql.to_owned();
            }
            assert!(sql.contains(from));
            sql.replace(from, to)
        });
        file.reject_unchanged(from);
        assert_eq!(file.open().err(), Some(StoreError::Corrupt));
        assert_local_open(&file, -16);
    }
}

#[test]
fn weakened_speech_checks_do_not_authorize_an_adoption() {
    let file = rebuilt(|_, sql| sql.replace("length(line_ms) = 512", "length(line_ms) > 0"));
    let before = std::fs::read(&file.0).unwrap();
    let mut store = file.open().unwrap();
    assert_eq!(
        store
            .change(0, &stamp(), Change::First("合成"), Some((START, 0)), None)
            .unwrap_err(),
        StoreError::Corrupt
    );
    assert!(store.roster().unwrap().is_empty());
    assert!(std::fs::read(&file.0).unwrap() == before);
}
