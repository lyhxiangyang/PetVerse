//! The product path exercised through the C ABI with disposable databases.
use super::*;
use crate::api::{PvIdentity, SINGLE, pv_local_identity, pv_pack_is_bundled};
use crate::proactive::api::{PvProactiveState, pv_proactive_set, pv_proactive_state};
use std::fs;

fn path(file: &FileDb) -> CString {
    CString::new(file.0.to_str().unwrap()).unwrap()
}

#[track_caller]
fn probe(path: &CStr, expected: i32) -> PvIdentity {
    let mut out = PvIdentity {
        epoch: u64::MAX,
        pack_id: [255; 37],
        instance_id: [255; 37],
        reserved: [255; 6],
    };
    assert_eq!(
        unsafe { pv_local_identity(path.as_ptr(), &mut out) },
        expected
    );
    if expected != 0 || out.epoch == 0 {
        assert_eq!(out, PvIdentity::default());
    }
    out
}

#[test]
fn invalid_paths_and_corrupt_profiles_cannot_masquerade_as_a_first_launch() {
    let pack = TestPack::new(pack::BUNDLED);
    for bad in [
        c"",
        c" \t",
        c"\xff",
        c":memory:",
        c"file:test",
        c"FiLE::memory:?cache=shared",
    ] {
        probe(bad, INVALID);
        assert_eq!(pack.open(bad, SINGLE), Err(INVALID));
    }
    let file = FileDb::new();
    let path = path(&file);
    let dir = CString::new(file.0.parent().unwrap().to_str().unwrap()).unwrap();
    probe(&dir, STORAGE);
    assert_eq!(pack.open(&dir, SINGLE), Err(STORAGE));
    assert_eq!(pack.open(&path, 4), Err(INVALID));
    assert!(!file.0.exists());
    for bytes in [b"".as_slice(), b"invalid database contents"] {
        fs::write(&file.0, bytes).unwrap();
        probe(&path, -16);
        assert_eq!(pack.open(&path, SINGLE), Err(-16));
        assert_eq!(fs::read(&file.0).unwrap(), bytes);
    }
    #[cfg(unix)]
    {
        let link = file.0.with_file_name("link.sqlite3");
        std::os::unix::fs::symlink(&file.0, &link).unwrap();
        let alias = CString::new(link.to_str().unwrap()).unwrap();
        probe(&alias, STORAGE);
        assert_eq!(pack.open(&alias, SINGLE), Err(STORAGE));
    }
}

#[test]
fn only_exact_manifests_are_bundled_and_preview_never_uses_a_file() {
    use sha2::{Digest, Sha256};
    assert_eq!(unsafe { pv_pack_is_bundled(ptr::null()) }, 0);
    let file = FileDb::new();
    let path = path(&file);
    for (bytes, expected_hash) in [
        (
            pack::BUNDLED,
            "a4b8c6afb8da54dee33b2401c50eb6f7847e5bcae03216de0c285bf3e0978677",
        ),
        (
            pack::QINGYA,
            "54ec92f5d02b6ed077aa0991de068b9301280a6b2397f1e3b99fd41f4e2276a2",
        ),
    ] {
        assert_eq!(format!("{:x}", Sha256::digest(bytes)), expected_hash);
        let mut spaced = bytes.to_vec();
        spaced.push(b' ');
        let mut changed: serde_json::Value = serde_json::from_slice(bytes).unwrap();
        changed["defaultName"] = "同名仿包".into();
        let changed = serde_json::to_vec(&changed).unwrap();
        for input in [bytes, &spaced, &changed, GRID_A] {
            let definition = TestPack::new(input);
            assert_eq!(
                unsafe { pv_pack_is_bundled(definition.0) },
                u32::from(input == bytes)
            );
            if input != bytes {
                assert_eq!(definition.open(&path, SINGLE), Err(-12));
            }
            if input != pack::BUNDLED {
                assert_eq!(definition.open(&path, api::LOCAL), Err(-12));
            }
            assert_eq!(definition.open(&path, api::PREVIEW), Err(INVALID));
            let preview = definition.open(c":memory:", api::PREVIEW).unwrap();
            unsafe {
                assert_eq!(pv_life_sync(preview, T, 0, 0), 0);
                assert_eq!(pv_adopt(preview, c"".as_ptr()), 0);
                assert_eq!(pv_proactive_set(preview, epoch(preview), 1), REJECTED);
                pv_close(preview);
            }
            assert!(!file.0.exists());
        }
    }
}

#[test]
fn concurrent_empty_sessions_cannot_adopt_twice_or_change_the_winner() {
    for (chosen, other) in [(pack::BUNDLED, pack::QINGYA), (pack::QINGYA, pack::BUNDLED)] {
        let file = FileDb::new();
        let path = path(&file);
        let chosen = TestPack::new(chosen);
        let other = TestPack::new(other);
        assert_eq!(probe(&path, 0), PvIdentity::default());
        assert!(!file.0.exists());
        let winner = chosen.open(&path, SINGLE).unwrap();
        let same = chosen.open(&path, SINGLE).unwrap();
        let different = other.open(&path, SINGLE).unwrap();
        assert_ne!(identity(winner).pack_id, identity(different).pack_id);
        assert_eq!(probe(&path, 0), PvIdentity::default());
        let db = file.connect();
        unsafe {
            assert_eq!(pv_adopt(winner, c"".as_ptr()), REJECTED);
            for mask in [2, 16] {
                assert_eq!(pv_life_sync(winner, T, 0, mask), 0);
                assert_eq!(pv_adopt(winner, c"".as_ptr()), REJECTED);
            }
            for ctx in [winner, same, different] {
                assert_eq!(pv_life_sync(ctx, T, 0, 0), 0);
            }
            assert_eq!(pv_adopt(winner, c"非法\n名称".as_ptr()), INVALID);
            db.execute_batch("BEGIN EXCLUSIVE").unwrap();
            probe(&path, -15);
            assert_eq!(chosen.open(&path, SINGLE), Err(-15));
            assert_eq!(pv_adopt(winner, c"合成".as_ptr()), -15);
            db.execute_batch("ROLLBACK").unwrap();
            assert_eq!(probe(&path, 0), PvIdentity::default());
            assert_eq!(pv_adopt(winner, c"  合成🌱  ".as_ptr()), 0);
            let id = identity(winner);
            assert_eq!(probe(&path, 0), id);
            let bytes = fs::read(&file.0).unwrap();
            for stale in [same, different] {
                assert_eq!(pv_adopt(stale, c"迟到".as_ptr()), STALE);
                assert_eq!(frame(stale).adopted, 0);
                pv_close(stale);
            }
            assert_eq!(other.open(&path, SINGLE), Err(-12));
            assert_eq!(
                TestPack::new(pack::BUNDLED).open(&path, api::LOCAL),
                Err(-17)
            );
            let now = chosen.open(&path, SINGLE).unwrap();
            assert_eq!(identity(now), id);
            assert_eq!(pv_adopt(now, c"禁止覆盖".as_ptr()), STALE);
            assert_eq!(name(now), "合成🌱");
            pv_close(now);
            pv_close(winner);
            assert!(bytes == fs::read(&file.0).unwrap());
            assert_eq!(file.identity().4, 1);
        }
    }
}

#[test]
fn both_companions_keep_their_identity_preferences_and_consent_across_restarts() {
    for (bytes, default_name) in [(pack::BUNDLED, "星月"), (pack::QINGYA, "晴芽")] {
        let file = FileDb::new();
        let path = path(&file);
        let pack = TestPack::new(bytes);
        unsafe {
            let ctx = pack.open(&path, SINGLE).unwrap();
            assert_eq!(pv_life_sync(ctx, T, 0, 0), 0);
            assert_eq!(pv_adopt(ctx, c"　 ".as_ptr()), 0);
            assert_eq!(name(ctx), default_name);
            let id = identity(ctx);
            assert_ne!(id.pack_id, id.instance_id);
            assert_eq!(id.epoch, 1);
            settle(ctx);
            let mut state = PvProactiveState::default();
            assert_eq!(pv_proactive_state(ctx, &mut state), 0);
            assert_eq!((state.options, state.saved_options), (0, 0));
            assert_eq!(pv_proactive_set(ctx, id.epoch, 3), 0);
            assert_eq!(pv_rename(ctx, id.epoch, c"云边".as_ptr()), 0);
            assert_eq!(frame(ctx).size, 96.);
            for command_id in [8, 9, 5] {
                assert_eq!(command(ctx, command_id), 0);
            }
            let before = step(ctx, 0);
            assert_eq!(
                api::pv_adopt_new(ctx, id.epoch, pack.0, c"".as_ptr()),
                REJECTED
            );
            assert_eq!(
                api::pv_select_instance(ctx, id.epoch, pack.0, id.instance_id.as_ptr().cast()),
                REJECTED
            );
            assert_eq!(step(ctx, 0), before);
            assert_eq!(pv_life_sync(ctx, T + 1000, 0, 8), 0);
            pv_close(ctx);
            let row = file.identity();
            // Even a byte-identical pack opened from an external path gets
            // a fresh in-memory identity. Rename must leave the file intact.
            let original = fs::read(&file.0).unwrap();
            assert_eq!(pack.open(&path, api::PREVIEW), Err(INVALID));
            for _ in 0..2 {
                let preview = pack.open(c":memory:", api::PREVIEW).unwrap();
                assert_eq!(pv_life_sync(preview, T, 0, 0), 0);
                assert_eq!(pv_adopt(preview, c"".as_ptr()), 0);
                let temporary = identity(preview);
                assert_ne!(temporary.instance_id, id.instance_id);
                assert_eq!(name(preview), default_name);
                assert_eq!(pv_rename(preview, temporary.epoch, c"临时".as_ptr()), 0);
                assert_eq!(name(preview), "临时");
                pv_close(preview);
                assert!(fs::read(&file.0).unwrap() == original);
                assert_eq!(probe(&path, 0), id);
            }
            for i in 1..=2 {
                assert_eq!(probe(&path, 0), id);
                let ctx = pack.open(&path, SINGLE).unwrap();
                assert_eq!(identity(ctx), id);
                assert_eq!(pv_life_sync(ctx, T + i * 2000, 0, 0), 0);
                assert_eq!(name(ctx), "云边");
                let f = frame(ctx);
                assert_eq!((f.adopted, f.size, f.reduced, f.paused), (1, 104., 1, 1));
                assert_eq!(pv_proactive_state(ctx, &mut state), 0);
                assert_eq!((state.options, state.saved_options), (3, 3));
                pv_close(ctx);
                assert_eq!(file.identity(), row);
            }
        }
    }
}
