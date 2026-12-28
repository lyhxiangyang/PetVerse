mod lifecycle;
mod proactive;

use crate::{physics::Bounds, store::nickname, *};
use rusqlite::Connection;
use std::ffi::CString;
use std::path::PathBuf;
use uuid::Uuid;

struct FileDb(PathBuf);

impl FileDb {
    fn new() -> Self {
        let dir = PathBuf::from(env!("CARGO_MANIFEST_DIR"))
            .join("../../target/测试 档案")
            .join(Uuid::new_v4().to_string());
        std::fs::create_dir_all(&dir).unwrap();
        Self(dir.join("星月.sqlite3"))
    }

    fn connect(&self) -> Connection {
        Connection::open(&self.0).unwrap()
    }

    fn open(&self) -> Handle {
        let path = CString::new(self.0.to_str().unwrap()).unwrap();
        unsafe { pv_open(path.as_ptr()) }
    }

    fn open_pack(&self, bytes: &[u8]) -> Handle {
        let path = CString::new(self.0.to_str().unwrap()).unwrap();
        let mut pack = ptr::null_mut();
        let mut info = pack::PvPackInfo::default();
        unsafe {
            assert_eq!(
                api::pv_pack_create(
                    bytes.as_ptr(),
                    bytes.len() as u32,
                    &mut pack,
                    &mut info,
                    ptr::null_mut(),
                    0
                ),
                0
            );
            let s = api::pv_open_pack(path.as_ptr(), pack);
            api::pv_pack_close(pack);
            s
        }
    }

    fn identity(&self) -> (String, i64, i64, u32, u32) {
        self.connect()
            .query_row(
                "SELECT pet_id,adopted_at,seed,habit,count(*) FROM pet",
                [],
                |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?, r.get(4)?)),
            )
            .unwrap()
    }
}

impl Drop for FileDb {
    fn drop(&mut self) {
        std::fs::remove_dir_all(self.0.parent().unwrap()).unwrap();
    }
}

fn name(s: Handle) -> String {
    let mut bytes = [0u8; 512];
    let n = unsafe { pv_name(s, bytes.as_mut_ptr().cast(), 512) };
    assert_eq!(bytes[n as usize], 0);
    std::str::from_utf8(&bytes[..n as usize])
        .unwrap()
        .to_owned()
}

fn frame(s: Handle) -> PvFrame {
    let mut f = PvFrame::default();
    assert_eq!(unsafe { pv_step(s, 0, &mut f) }, 0);
    f
}

#[test]
fn one_identity_survives_three_restarts_and_a_rename() {
    let file = FileDb::new();
    unsafe {
        let first = file.open();
        let second = file.open();
        assert!(!first.is_null() && !second.is_null());
        assert_eq!(pv_adopt(first, c" ".as_ptr()), 0);
        assert_ne!(pv_adopt(first, c"重复".as_ptr()), 0);
        assert_ne!(pv_adopt(second, c"并发领养".as_ptr()), 0);
        pv_close(second);
        pv_event(first, 1);
        pv_event(first, 5);
        pv_event(first, 8);
        pv_event(first, 9);
        pv_close(first);
        let id = file.identity();
        assert_eq!(Uuid::parse_str(&id.0).unwrap().get_version_num(), 4);
        assert!(id.1 > 0);
        assert_eq!((id.3, id.4), (1, 1));
        for i in 0..3 {
            let ctx = file.open();
            assert_eq!(name(ctx), if i == 0 { "星月" } else { "小龙🐾" });
            let f = frame(ctx);
            assert_eq!(
                (f.adopted, f.paused, f.reduced, f.size, f.mood),
                (1, 1, 1, 104., 70)
            );
            if i == 0 {
                assert_eq!(pv_rename(ctx, c"　小龙🐾 ".as_ptr()), 0);
            }
            pv_close(ctx);
            assert_eq!(file.identity(), id);
        }
    }
}

#[test]
fn failed_writes_leave_the_session_consistent_and_retryable() {
    let file = FileDb::new();
    unsafe {
        let ctx = file.open();
        let mut blocker = file.connect();
        let lock = blocker
            .transaction_with_behavior(rusqlite::TransactionBehavior::Immediate)
            .unwrap();
        assert_ne!(pv_adopt(ctx, c"小星".as_ptr()), 0);
        assert_eq!(frame(ctx).adopted, 0);
        lock.rollback().unwrap();
        assert_eq!(pv_adopt(ctx, c"小星".as_ptr()), 0);
        let lock = blocker
            .transaction_with_behavior(rusqlite::TransactionBehavior::Immediate)
            .unwrap();
        assert_ne!(pv_rename(ctx, c"小月".as_ptr()), 0);
        assert_eq!(name(ctx), "小星");
        pv_event(ctx, 8);
        assert_eq!(frame(ctx).size, 96.);
        let mood = frame(ctx).mood;
        pv_event(ctx, 1);
        assert_eq!(frame(ctx).mood, mood);
        lock.rollback().unwrap();
        pv_event(ctx, 1);
        assert_eq!(frame(ctx).mood, mood + 5);
        assert_eq!(file.identity().3, 1);
        assert_eq!(pv_rename(ctx, c"小月".as_ptr()), 0);
        pv_close(ctx);
        let reopened = file.open();
        assert_eq!(name(reopened), "小月");
        pv_close(reopened);
    }
}

fn version_one(file: &FileDb, id: &str) {
    let db = file.connect();
    db.execute_batch(
        "PRAGMA user_version=1;
        CREATE TABLE pet (slot INTEGER PRIMARY KEY CHECK(slot=1),pet_id TEXT UNIQUE,
            adopted_at INTEGER,seed INTEGER,nickname TEXT,mood INTEGER) STRICT;",
    )
    .unwrap();
    db.execute("INSERT INTO pet VALUES(1,?1,1234,-42,'小星',71)", [id])
        .unwrap();
}

#[test]
fn migration_preserves_existing_identity_and_uses_safe_defaults() {
    let file = FileDb::new();
    let id = Uuid::new_v4().to_string();
    version_one(&file, &id);
    let ctx = file.open();
    assert_eq!(name(ctx), "小星");
    let f = frame(ctx);
    assert_eq!((f.mood, f.size, f.reduced, f.paused), (71, 96., 0, 0));
    unsafe { pv_close(ctx) };
    assert_eq!(file.identity(), (id, 1234, -42, 0, 1));
    assert_eq!(
        file.connect()
            .query_row("PRAGMA user_version", [], |r| r.get::<_, i32>(0))
            .unwrap(),
        2
    );
}

#[test]
fn bad_migration_rolls_back_and_unknown_databases_are_untouched() {
    let file = FileDb::new();
    version_one(&file, "invalid");
    assert!(file.open().is_null());
    let db = file.connect();
    assert_eq!(
        db.query_row("PRAGMA user_version", [], |r| r.get::<_, i32>(0))
            .unwrap(),
        1
    );
    assert!(db.prepare("SELECT habit FROM pet").is_err());
    for version in [0, 99] {
        db.pragma_update(None, "user_version", version).unwrap();
        assert!(file.open().is_null());
        assert_eq!(
            db.query_row("PRAGMA user_version", [], |r| r.get::<_, i32>(0))
                .unwrap(),
            version
        );
    }
    drop(db);
    std::fs::write(&file.0, b"not a database").unwrap();
    assert!(file.open().is_null());
    assert_eq!(std::fs::read(&file.0).unwrap(), b"not a database");
}

#[test]
fn out_of_range_values_in_an_old_profile_do_not_cross_the_abi() {
    let file = FileDb::new();
    version_one(&file, &Uuid::new_v4().to_string());
    let db = file.connect();
    db.execute("UPDATE pet SET mood=101", []).unwrap();
    assert!(file.open().is_null());
    assert_eq!(
        db.query_row("PRAGMA user_version", [], |r| r.get::<_, i32>(0))
            .unwrap(),
        1
    );
    db.execute("UPDATE pet SET mood=0", []).unwrap();
    let ctx = file.open();
    assert_eq!(frame(ctx).mood, 0);
    unsafe { pv_close(ctx) };
}

#[test]
fn text_limits_use_scalars_and_reward_is_throttled() {
    assert_eq!(nickname(" \t ", Some("星月")), Some("星月"));
    assert!(nickname(" \t ", None).is_none());
    assert!(nickname("头\n尾", Some("星月")).is_none());
    assert!(nickname(&"星".repeat(24), Some("星月")).is_some());
    assert!(nickname(&"🐾".repeat(25), Some("星月")).is_none());
    let mut s = Session::open(":memory:").unwrap();
    let profile = s.store.adopt("星月").unwrap();
    s.pet = Some(Pet::restore(
        profile,
        s.store.load_with_life().unwrap().unwrap().1,
        Some(Bounds {
            left: 0.,
            top: 0.,
            right: 800.,
            bottom: 600.,
        }),
        false,
        s.pack.clone(),
    ));
    s.event(1);
    for _ in 0..100 {
        s.event(1);
    }
    s.pet.as_mut().unwrap().advance(4999);
    s.event(1);
    assert_eq!(s.pet.as_ref().unwrap().profile.mood, 70);
    s.pet.as_mut().unwrap().advance(1);
    s.event(1);
    assert_eq!(s.pet.as_ref().unwrap().profile.mood, 75);
    for _ in 0..25 {
        s.pet.as_mut().unwrap().advance(5_000);
        s.event(1);
    }
    let saved = s.store.load().unwrap().unwrap();
    assert_eq!((saved.mood, saved.habit), (100, 20));
}

#[test]
fn fourth_greeting_and_first_joke_face_the_owner_until_the_next_input() {
    unsafe {
        let s = pv_open(c":memory:".as_ptr());
        pv_bounds(s, 0., 0., 900., 720.);
        assert_eq!(pv_adopt(s, c"星月".as_ptr()), 0);
        let mut f = PvFrame::default();
        assert_eq!(pv_step(s, 1_000, &mut f), 0);
        pv_event(s, 11);
        for (category, count, text) in [
            (0, 4, "你好呀。今天的第一颗星，咱们一起找吧。"),
            (2, 1, "我以为月亮是块饼，咬了一口……月牙就有啦！"),
        ] {
            let mut reply = [0u8; 512];
            for _ in 0..count {
                assert!(pv_reply(s, category, reply.as_mut_ptr().cast(), 512) > 0);
            }
            assert_eq!(
                CStr::from_bytes_until_nul(&reply).unwrap().to_bytes(),
                text.as_bytes()
            );
            let still = frame(s);
            assert_eq!((still.action, still.tile, still.next_ms), (15, 95, 0));
            assert_eq!(pv_step(s, 60_000, &mut f), 0);
            assert_eq!(f, still);
            pv_event(s, 4);
            assert_eq!(frame(s).action, 1);
        }
        pv_close(s);
    }
}

#[test]
fn hover_preserves_the_next_pat_reward_and_window_geometry_dies_with_the_session() {
    let file = FileDb::new();
    unsafe {
        let s = file.open();
        assert_eq!(pv_adopt(s, c"星月".as_ptr()), 0);
        pv_bounds(s, 0., 0., 900., 720.);
        let w = PvWindow {
            id: 73,
            left: 100.,
            top: 350.,
            right: 820.,
            bottom: 580.,
        };
        pv_windows(s, &w, 1);
        pv_drag(s, 310., 260.);
        pv_release_2d(s, 0., 0.);
        let mut f = PvFrame::default();
        assert_eq!(pv_step(s, 350, &mut f), 0);
        assert_eq!(pv_support(s), 73);
        let mood = f.mood;
        pv_event(s, 14);
        assert_eq!(frame(s).action, 15);
        assert_eq!(pv_step(s, 200, &mut f), 0);
        assert_eq!(f.action, 17);
        assert_eq!(file.identity().3, 0);
        pv_event(s, 1);
        assert_eq!(frame(s).mood, mood + 5);
        assert_eq!(file.identity().3, 1);
        pv_close(s);

        let reopened = file.open();
        pv_bounds(reopened, 0., 0., 900., 720.);
        pv_drag(reopened, 310., 260.);
        pv_release_2d(reopened, 0., 0.);
        assert_eq!(pv_step(reopened, 4_000, &mut f), 0);
        assert_eq!((pv_support(reopened), f.y, f.mood), (0, 624., mood + 5));
        pv_close(reopened);
    }
}

#[test]
fn legacy_and_pack_sessions_share_a_single_migrated_identity() {
    let file = FileDb::new();
    let id = Uuid::new_v4().to_string();
    version_one(&file, &id);
    let s = file.open_pack(super::GRID_A);
    assert_eq!(name(s), "小星");
    assert_eq!(frame(s).mood, 71);
    unsafe {
        assert_ne!(pv_adopt(s, c"".as_ptr()), 0);
        assert_eq!(pv_rename(s, c"新昵称".as_ptr()), 0);
        pv_event(s, 5);
        pv_event(s, 8);
        pv_event(s, 9);
        pv_event(s, 28);
        pv_close(s);
    }
    for bytes in [None, Some(super::GRID_B), Some(super::GRID_A)] {
        let s = bytes.map_or_else(|| file.open(), |data| file.open_pack(data));
        assert_eq!(name(s), "新昵称");
        let f = frame(s);
        assert_eq!((f.mood, f.size, f.reduced, f.paused), (76, 104., 1, 1));
        unsafe {
            pv_close(s);
        }
        assert_eq!(file.identity(), (id.clone(), 1234, -42, 1, 1));
    }
    let damaged = FileDb::new();
    version_one(&damaged, "bad");
    assert!(damaged.open_pack(super::GRID_A).is_null());
    assert!(damaged.connect().prepare("SELECT habit FROM pet").is_err());
}
