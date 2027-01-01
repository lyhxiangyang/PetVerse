mod bubble;
mod chain;
mod companion;
mod coverage;
mod desktop;
mod idle;
mod ledge;
mod lifecycle;
mod proactive;
mod single;

use super::{GRID_A, GRID_B, TestPack, command, epoch, identity, open_local, preview, step, tap};
use crate::{life::pv_life_sync, store::nickname, *};
use rusqlite::Connection;
use std::ffi::CString;
use std::path::PathBuf;
use uuid::Uuid;

const T: i64 = 1_704_099_600_000; // Synthetic UTC 09:00.

struct FileDb(PathBuf);

impl FileDb {
    fn new() -> Self {
        let dir = PathBuf::from(env!("CARGO_MANIFEST_DIR"))
            .join("../../target/测试 档案")
            .join(Uuid::new_v4().to_string());
        std::fs::create_dir_all(&dir).unwrap();
        Self(dir.join("合成.sqlite3"))
    }

    fn connect(&self) -> Connection {
        Connection::open(&self.0).unwrap()
    }

    fn open(&self) -> Handle {
        self.open_pack(pack::BUNDLED)
    }

    fn open_pack(&self, bytes: &[u8]) -> Handle {
        let path = CString::new(self.0.to_str().unwrap()).unwrap();
        TestPack::new(bytes)
            .open(&path, api::LOCAL)
            .unwrap_or(ptr::null_mut())
    }

    fn seed(&self, seed: i64, unix_ms: i64, mood: u32) {
        assert!(!self.0.exists());
        unsafe {
            let ctx = self.open();
            assert_eq!(pv_life_sync(ctx, unix_ms, 0, 0), 0);
            assert_eq!(pv_adopt(ctx, c"合成".as_ptr()), 0);
            pv_close(ctx);
        }
        let mut db = self.connect();
        let tx = db.transaction().unwrap();
        assert_eq!(
            tx.execute("UPDATE pet SET seed=?1, mood=?2", (seed, mood))
                .unwrap(),
            1
        );
        assert_eq!(
            tx.execute("UPDATE pet_life SET rng_state=?1", [seed])
                .unwrap(),
            1
        );
        tx.commit().unwrap();
    }

    fn identity(&self) -> (String, i64, i64, u32, u32) {
        self.connect()
            .query_row(
                "SELECT instance_id,adopted_at,seed,habit,(SELECT count(*) FROM pet)
                 FROM pet WHERE instance_id=(SELECT active_instance_id FROM app_state)",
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
    step(s, 0).base
}

fn settle(ctx: Handle) {
    unsafe { pv_bounds(ctx, 0., 0., 900., 720.) };
    assert_eq!(command(ctx, 13), 0);
}

#[test]
fn one_identity_survives_three_restarts_and_a_rename() {
    let file = FileDb::new();
    unsafe {
        let first = file.open();
        let second = file.open();
        assert!(!first.is_null() && !second.is_null());
        assert_eq!(pv_life_sync(first, T, 0, 0), 0);
        assert_eq!(pv_adopt(first, c" ".as_ptr()), 0);
        assert_ne!(pv_adopt(first, c"重复".as_ptr()), 0);
        assert_ne!(pv_adopt(second, c"并发领养".as_ptr()), 0);
        pv_close(second);
        settle(first);
        assert_eq!(tap(first, 0.5, 0.22), 1);
        for k in [5, 8, 9] {
            assert_eq!(command(first, k), 0);
        }
        pv_close(first);
        let id = file.identity();
        assert_eq!(Uuid::parse_str(&id.0).unwrap().get_version_num(), 4);
        assert_eq!(id.1, T / 1000);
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
                assert_eq!(pv_rename(ctx, epoch(ctx), c"　小龙🐾 ".as_ptr()), 0);
            }
            pv_close(ctx);
            assert!(file.identity() == id);
        }
    }
}

#[test]
fn failed_writes_leave_the_session_consistent_and_retryable() {
    use rusqlite::TransactionBehavior::Immediate;
    let file = FileDb::new();
    let bundle = TestPack::new(pack::BUNDLED);
    unsafe {
        let ctx = file.open();
        assert_eq!(pv_life_sync(ctx, T, 0, 0), 0);
        let mut blocker = file.connect();
        let lock = blocker.transaction_with_behavior(Immediate).unwrap();
        assert_eq!(pv_adopt(ctx, c"小星".as_ptr()), -15);
        assert_eq!(frame(ctx).adopted, 0);
        lock.rollback().unwrap();
        assert_eq!(pv_adopt(ctx, c"小星".as_ptr()), 0);
        settle(ctx);
        let before = step(ctx, 0);
        let id = identity(ctx);
        let lock = blocker.transaction_with_behavior(Immediate).unwrap();
        assert_eq!(pv_rename(ctx, id.epoch, c"小月".as_ptr()), -15);
        assert_eq!(name(ctx), "小星");
        assert_eq!(command(ctx, 8), -15);
        assert_eq!(frame(ctx).size, 96.);
        assert_eq!(
            api::pv_adopt_new(ctx, id.epoch, bundle.0, c"同包".as_ptr()),
            -15
        );
        assert_eq!(step(ctx, 0), before);
        assert_eq!(epoch(ctx), id.epoch);
        assert_eq!(tap(ctx, 0.5, 0.22), 1);
        assert_eq!(frame(ctx).mood, before.base.mood);
        lock.rollback().unwrap();
        assert_eq!(tap(ctx, 0.5, 0.22), 1);
        assert_eq!(frame(ctx).mood, before.base.mood + 5);
        let row = file.identity();
        assert_eq!((row.3, row.4), (1, 1));
        assert_eq!(pv_rename(ctx, id.epoch, c"小月".as_ptr()), 0);
        pv_close(ctx);
        let reopened = file.open();
        assert_eq!(name(reopened), "小月");
        pv_close(reopened);
    }
}

#[test]
fn old_foreign_and_malformed_databases_are_untouched() {
    let file = FileDb::new();
    let db = file.connect();
    db.execute_batch(
        "CREATE TABLE pet(slot INTEGER PRIMARY KEY,pet_id TEXT) STRICT;
                      INSERT INTO pet VALUES(1,'inert');",
    )
    .unwrap();
    for version in [0, 1, 2, 3, 4, 5, 99] {
        db.pragma_update(None, "user_version", version).unwrap();
        assert!(file.open().is_null());
        assert_eq!(
            db.query_row("PRAGMA user_version", [], |r| r.get::<_, i32>(0))
                .unwrap(),
            version
        );
        assert_eq!(
            db.query_row("SELECT pet_id FROM pet", [], |r| r.get::<_, String>(0))
                .unwrap(),
            "inert"
        );
        assert!(db.prepare("SELECT habit FROM pet").is_err());
    }
    drop(db);
    std::fs::write(&file.0, b"not a database").unwrap();
    assert!(file.open().is_null());
    assert_eq!(std::fs::read(&file.0).unwrap(), b"not a database");
}

#[test]
fn out_of_range_values_do_not_cross_the_abi() {
    let file = FileDb::new();
    file.seed(19, T, 71);
    let db = file.connect();
    db.execute_batch("PRAGMA ignore_check_constraints=ON; UPDATE pet SET mood=101;")
        .unwrap();
    assert!(file.open().is_null());
    assert_eq!(
        db.query_row("PRAGMA user_version", [], |r| r.get::<_, i32>(0))
            .unwrap(),
        5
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
    let mut session = Session::open(":memory:").unwrap();
    // A borrowed handle is valid only for the duration of this test.
    let ctx = ptr::from_mut(&mut session).cast();
    unsafe {
        assert_eq!(pv_life_sync(ctx, T, 0, 0), 0);
        assert_eq!(pv_adopt(ctx, c"星月".as_ptr()), 0);
    }
    settle(ctx);
    assert_eq!(command(ctx, 5), 0);
    for _ in 0..101 {
        assert_eq!(tap(ctx, 0.5, 0.22), 1);
    }
    step(ctx, 4999);
    assert_eq!(tap(ctx, 0.5, 0.22), 1);
    assert_eq!(frame(ctx).mood, 70);
    step(ctx, 1);
    assert_eq!(tap(ctx, 0.5, 0.22), 1);
    assert_eq!(frame(ctx).mood, 75);
    for _ in 0..25 {
        step(ctx, 5_000);
        assert_eq!(tap(ctx, 0.5, 0.22), 1);
    }
    let saved = session.store.load_with_life().unwrap().unwrap().0;
    assert_eq!((saved.mood, saved.habit), (100, 20));
}

#[test]
fn framework_replies_face_the_owner_until_the_next_input() {
    unsafe {
        let s = open_local();
        pv_bounds(s, 0., 0., 900., 720.);
        assert_eq!(pv_life_sync(s, T, 0, 0), 0);
        assert_eq!(pv_adopt(s, c"星月".as_ptr()), 0);
        step(s, 1_000);
        assert_eq!(command(s, 11), 0);
        for (category, count, event) in [(0, 4, Event::ChatGreet), (2, 1, Event::ChatJoke)] {
            let mut reply = [0u8; 512];
            let mut bubble = u32::MAX;
            for cursor in 0..count {
                let line = speech::reply(category, cursor).unwrap();
                assert_eq!(
                    pv_reply_ex(
                        s,
                        epoch(s),
                        category,
                        reply.as_mut_ptr().cast(),
                        512,
                        &mut bubble
                    ),
                    line.text.len() as u32
                );
                assert_eq!(
                    CStr::from_bytes_until_nul(&reply).unwrap().to_bytes(),
                    line.text.as_bytes()
                );
                assert_eq!(bubble, line.bubble as u32);
            }
            assert_eq!(step(s, 0).event, event.code());
            let still = step(s, 2_000);
            assert_eq!(
                (still.event, still.base.tile, still.base.next_ms),
                (Event::Front.code(), 95, 0)
            );
            assert_eq!(step(s, 60_000), still);
            assert_eq!(command(s, 4), 0);
            assert_eq!(step(s, 0).event, Event::Stand.code());
        }
        pv_close(s);
    }
}

#[test]
fn hover_preserves_the_next_pat_reward_and_window_geometry_dies_with_the_session() {
    let file = FileDb::new();
    unsafe {
        let s = file.open();
        assert_eq!(pv_life_sync(s, T, 0, 0), 0);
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
        let f = step(s, 350);
        assert_eq!(pv_support(s), 73);
        let mood = f.base.mood;
        assert_eq!(command(s, 14), 0);
        assert_eq!(step(s, 0).event, Event::Front.code());
        assert_eq!(step(s, 200).event, Event::Hover.code());
        assert_eq!(file.identity().3, 0);
        assert_eq!(tap(s, 0.5, 0.22), 1);
        assert_eq!(frame(s).mood, mood + 5);
        assert_eq!(file.identity().3, 1);
        pv_close(s);

        let reopened = file.open();
        pv_bounds(reopened, 0., 0., 900., 720.);
        pv_drag(reopened, 310., 260.);
        pv_release_2d(reopened, 0., 0.);
        let f = step(reopened, 4_000).base;
        assert_eq!((pv_support(reopened), f.y, f.mood), (0, 624., mood + 5));
        pv_close(reopened);
    }
}

#[test]
fn same_pack_round_trip_invalidates_old_callbacks_and_consumes_absence_once() {
    let file = FileDb::new();
    file.seed(19, T, 71);
    let bundle = TestPack::new(pack::BUNDLED);
    let wrong = TestPack::new(GRID_A);
    unsafe {
        let ctx = file.open();
        let stale = file.open();
        assert_eq!(pv_life_sync(ctx, T, 0, 0), 0);
        settle(ctx);
        assert_eq!(command(ctx, 8), 0);
        let a = identity(ctx);
        let before = step(ctx, 0);
        let ticket = api::pv_probe_touch_v2(ctx, &before, 0.5, 0.22);
        assert_ne!(ticket, 0);
        let id = a.instance_id.as_ptr().cast();
        assert_eq!(api::pv_select_instance(ctx, a.epoch, bundle.0, id), 0);
        assert_eq!(api::pv_select_instance(ctx, a.epoch, wrong.0, id), -12);
        assert_eq!(
            api::pv_select_instance(ctx, a.epoch, bundle.0, c"invalid".as_ptr()),
            INVALID
        );
        assert_eq!(step(ctx, 0), before);
        assert_eq!(
            api::pv_adopt_new(ctx, a.epoch, bundle.0, c"合成".as_ptr()),
            0
        );
        let b = identity(ctx);
        assert!(a.instance_id != b.instance_id && a.pack_id == b.pack_id && b.epoch > a.epoch);
        assert_eq!((frame(ctx).size, frame(ctx).mood), (96., 65));
        assert_eq!(name(ctx), "合成");
        assert_eq!(pv_rename(ctx, b.epoch, c"第二只".as_ptr()), 0);
        assert_eq!(pv_life_sync(ctx, T + 35 * 60_000, 0, 0), 0);
        assert_eq!(api::pv_select_instance(ctx, b.epoch, bundle.0, id), 0);
        let back = identity(ctx);
        assert!(back.epoch > b.epoch && back.instance_id == a.instance_id);
        assert_eq!(name(ctx), "合成");
        assert_eq!((frame(ctx).size, frame(ctx).mood), (104., 71));
        assert_eq!(pv_life_sync(ctx, T + 35 * 60_000, 0, 0), 0);
        let mut life = life::PvLifeSnapshot::default();
        assert_eq!(life::pv_life_snapshot(ctx, &mut life), 0);
        assert_eq!(life.flags & 3, 0);
        assert_eq!(api::pv_commit_touch(ctx, ticket), REJECTED);
        assert_eq!(api::pv_probe_touch_v2(ctx, &before, 0.5, 0.22), 0);
        assert_eq!(api::pv_probe_intent(ctx, &before, 1), 0);
        assert_eq!(pv_command(ctx, a.epoch, 7), STALE);
        assert_eq!(pv_rename(ctx, a.epoch, c"过期".as_ptr()), STALE);
        assert_eq!(api::pv_perform(ctx, a.epoch, 0), STALE);
        assert_eq!(
            api::pv_adopt_new(ctx, a.epoch, bundle.0, c"过期".as_ptr()),
            STALE
        );
        assert_eq!(api::pv_select_instance(ctx, a.epoch, bundle.0, id), STALE);
        assert_eq!(
            crate::proactive::api::pv_proactive_set(ctx, a.epoch, 1),
            STALE
        );
        let mut buf = [1; 256];
        let mut style = 88;
        assert_eq!(
            pv_reply_ex(ctx, a.epoch, 0, buf.as_mut_ptr(), 256, &mut style),
            0
        );
        assert_eq!((style, buf[0]), (88, 0));
        assert_eq!(pv_rename(stale, a.epoch, c"过期".as_ptr()), STALE);
        pv_close(stale);
        pv_close(ctx);
        let reopened = file.open();
        assert!(identity(reopened).instance_id == a.instance_id);
        assert_eq!(name(reopened), "合成");
        let row = file.identity();
        assert_eq!((row.1, row.2, row.3, row.4), (T / 1000, 19, 0, 2));
        pv_close(reopened);
    }
}

#[test]
fn foreign_packs_cannot_create_or_open_a_local_database() {
    let file = FileDb::new();
    let path = CString::new(file.0.to_str().unwrap()).unwrap();
    let mut modified = pack::BUNDLED.to_vec();
    modified.push(b' ');
    for bytes in [GRID_A, GRID_B, &modified] {
        let foreign = TestPack::new(bytes);
        assert_eq!(foreign.open(&path, api::LOCAL), Err(-12));
        assert_eq!(foreign.open(&path, api::PREVIEW), Err(INVALID));
        assert!(!file.0.exists());
        let ctx = preview(bytes);
        unsafe {
            assert_eq!(pv_life_sync(ctx, T, 0, 0), 0);
            assert_eq!(pv_adopt(ctx, c"".as_ptr()), 0);
            assert_eq!(
                api::pv_adopt_new(ctx, epoch(ctx), foreign.0, c"".as_ptr()),
                REJECTED
            );
            assert_eq!(
                crate::proactive::api::pv_proactive_set(ctx, epoch(ctx), 1),
                REJECTED
            );
            pv_close(ctx);
        }
    }
    file.seed(19, T, 71);
    let original = std::fs::read(&file.0).unwrap();
    for bytes in [GRID_A, GRID_B, &modified] {
        assert!(file.open_pack(bytes).is_null());
        assert!(std::fs::read(&file.0).unwrap() == original);
    }
}

#[test]
fn preference_and_rename_failures_preserve_the_specific_write_error() {
    let file = FileDb::new();
    file.seed(19, T, 71);
    unsafe {
        let writer = file.open();
        let old = file.open();
        let generation = epoch(old);
        let mut db = file.connect();
        let lock = db
            .transaction_with_behavior(rusqlite::TransactionBehavior::Immediate)
            .unwrap();
        let before = step(old, 0);
        assert_eq!(pv_rename(old, generation, c"写锁".as_ptr()), -15);
        for kind in [5, 8, 9] {
            assert_eq!(pv_command(old, generation, kind), -15);
        }
        assert_eq!(step(old, 0), before);
        assert_eq!(name(old), "合成");
        lock.rollback().unwrap();
        assert_eq!(pv_rename(writer, generation, c"新名称".as_ptr()), 0);
        // A concurrent profile revision is stale even without a switch.
        assert_eq!(epoch(writer), generation);
        assert_eq!(pv_rename(old, generation, c"过期".as_ptr()), STALE);
        for kind in [5, 8, 9] {
            assert_eq!(pv_command(old, generation, kind), STALE);
        }
        assert_eq!(step(old, 0), before);
        assert_eq!(name(old), "合成");
        assert_eq!(name(writer), "新名称");
        pv_close(old);
        pv_close(writer);
    }
}

#[test]
fn switch_atomically_retries_a_pending_life_save_without_an_extra_sync() {
    use rusqlite::TransactionBehavior::Immediate;
    const TOMORROW: i64 = T + 86_400_000;
    const SAVE_PENDING: u32 = 8;
    let bundle = TestPack::new(pack::BUNDLED);
    let snapshot = |ctx| {
        let mut life = life::PvLifeSnapshot::default();
        assert_eq!(unsafe { life::pv_life_snapshot(ctx, &mut life) }, 0);
        life
    };
    for select in [false, true] {
        let file = FileDb::new();
        file.seed(19, T, 71);
        unsafe {
            let ctx = file.open();
            assert_eq!(pv_life_sync(ctx, T, 0, 0), 0);
            let a = identity(ctx);
            let other = if select {
                assert_eq!(
                    api::pv_adopt_new(ctx, a.epoch, bundle.0, c"目标".as_ptr()),
                    0
                );
                let b = identity(ctx);
                assert_eq!(
                    api::pv_select_instance(ctx, b.epoch, bundle.0, a.instance_id.as_ptr().cast()),
                    0
                );
                Some(b)
            } else {
                None
            };
            settle(ctx);
            let generation = epoch(ctx);
            let change = || match other {
                Some(b) => api::pv_select_instance(
                    ctx,
                    generation,
                    bundle.0,
                    b.instance_id.as_ptr().cast(),
                ),
                None => api::pv_adopt_new(ctx, generation, bundle.0, c"目标".as_ptr()),
            };
            assert_eq!(tap(ctx, 0.5, 0.22), 1);
            step(ctx, 1_200);
            let mut db = file.connect();
            let persisted = |db: &Connection| {
                db.query_row(
                    "SELECT days,away,last_seen_ms,reward_left_ms FROM pet_life WHERE instance_id=?1",
                    [CStr::from_bytes_until_nul(&a.instance_id).unwrap().to_str().unwrap()],
                    |r| Ok((r.get::<_,u32>(0)?, r.get::<_,bool>(1)?, r.get::<_,i64>(2)?, r.get::<_,u32>(3)?)),
                ).unwrap()
            };
            let lock = db.transaction_with_behavior(Immediate).unwrap();
            assert_eq!(pv_life_sync(ctx, TOMORROW, 0, 0), STORAGE);
            let blocked = snapshot(ctx);
            assert_eq!(
                (blocked.days, blocked.flags, blocked.reward_left_ms),
                (2, SAVE_PENDING, 3800)
            );
            assert_eq!(change(), -15);
            assert_eq!(epoch(ctx), generation);
            assert!(identity(ctx).instance_id == a.instance_id);
            assert_eq!(snapshot(ctx), blocked);
            assert_eq!(persisted(&lock), (1, false, T, 5_000));
            lock.rollback().unwrap();
            // No life_sync or step in between. One transaction must persist
            // the old companion's latest record and change the binding.
            assert_eq!(change(), 0);
            assert!(epoch(ctx) > generation && identity(ctx).instance_id != a.instance_id);
            assert_eq!(snapshot(ctx).flags & SAVE_PENDING, 0);
            assert_eq!(name(ctx), "目标");
            assert_eq!(persisted(&db), (2, true, TOMORROW, 3800));
            assert_eq!(
                api::pv_select_instance(ctx, epoch(ctx), bundle.0, a.instance_id.as_ptr().cast()),
                0
            );
            assert_eq!(snapshot(ctx).reward_left_ms, 3800);
            assert_eq!(persisted(&db), (2, false, TOMORROW, 3800));
            pv_close(ctx);
        }
    }
}
