#!/usr/bin/env python3
"""Isolated unit tests for apps/macos/preview.py using temporary dirs and mock verifiers."""

from __future__ import annotations

import fcntl
import hashlib
import json
import os
from pathlib import Path
import plistlib
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import preview  # noqa: E402


def _sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def make_assets_dir(root: Path, *, version: str = "0.9.0") -> Path:
    assets_dir = root / "assets" / "starmoon"
    assets_dir.mkdir(parents=True, exist_ok=True)
    atlas_bytes = f"ATLAS-{version}".encode()
    portrait_bytes = b"PORTRAIT-PNG"
    # Deliberately opaque old files. Upgrade must never run an installed
    # executable or require it to support the current pack schema.
    manifest = {
        "schema": 4 if version == "0.9.0" else (3 if version in ("0.6.0", "0.7.0", "0.8.0") else 1),
        **({"packId": "fb6c7cf4-b606-4283-8bf0-b0661dcdba05"} if version == "0.9.0" else {"id": "H.starmoon"}),
        "version": version,
        "cell": 256, "columns": 11, "rows": 19, "baseline": 250,
        "sha256": {"atlas.png": _sha256(atlas_bytes), "portrait.png": _sha256(portrait_bytes)},
    }
    (assets_dir / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    (assets_dir / "atlas.png").write_bytes(atlas_bytes)
    (assets_dir / "portrait.png").write_bytes(portrait_bytes)
    return assets_dir


def make_app_bundle(
    parent: Path,
    assets_dir: Path,
    *,
    name: str = "PetVerse.app",
    bundle_id: str = preview.BUNDLE_ID,
    short_version: str = "0.9.0",
    bundle_version: str = "11",
    binary_bytes: bytes = b"#!/bin/sh\nexit 0\n",
    executable: bool = True,
) -> Path:
    app = parent / name
    macos_dir = app / "Contents" / "MacOS"
    res_dir = app / "Contents" / "Resources"
    starmoon_dir = res_dir / "starmoon"
    macos_dir.mkdir(parents=True, exist_ok=True)
    starmoon_dir.mkdir(parents=True, exist_ok=True)

    with (app / "Contents" / "Info.plist").open("wb") as f:
        plistlib.dump(
            {
                "CFBundleIdentifier": bundle_id,
                "CFBundlePackageType": "APPL",
                "CFBundleExecutable": "PetVerse",
                "CFBundleShortVersionString": short_version,
                "CFBundleVersion": bundle_version,
                "CFBundleIconFile": "PetVerse.icns",
            },
            f,
        )

    binary = macos_dir / "PetVerse"
    binary.write_bytes(binary_bytes)
    os.chmod(binary, 0o755 if executable else 0o644)
    (res_dir / "PetVerse.icns").write_bytes(b"ICNS-DATA")
    for fname in preview.ASSET_FILES:
        shutil.copyfile(assets_dir / fname, starmoon_dir / fname)
    return app


class MockVerifiers:
    def __init__(self, *, sig_error: str | None = None, self_test_error: str | None = None, running: bool = False) -> None:
        self.sig_error = sig_error
        self.self_test_error = self_test_error
        self.running = running
        self.sig_calls: list[Path] = []
        self.self_test_calls: list[Path] = []

    def build(self) -> preview.Verifiers:
        def verify_sig(path: Path) -> None:
            self.sig_calls.append(path)
            if self.sig_error:
                raise preview.PreviewError(self.sig_error)

        def run_self_test(path: Path) -> None:
            self.self_test_calls.append(path)
            if self.self_test_error:
                raise preview.PreviewError(self.self_test_error)

        return preview.Verifiers(verify_sig, run_self_test, lambda _p: self.running)


class PreviewInstallerTests(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory(prefix="petverse-preview-test-")
        self.root = Path(self._tmp.name)
        self.assets_dir = make_assets_dir(self.root)
        self.apps_dir = self.root / "Applications"
        self.target = self.apps_dir / "PetVerse.app"
        self.state_dir = self.root / "state"
        self.save_dir = self.root / "Application Support" / "PetVerse"
        self.save_dir.mkdir(parents=True, exist_ok=True)
        self.save_file = self.save_dir / "pet.sqlite3"
        self.save_file.write_bytes(b"OWNER-ADOPTION-SAVE")
        self.save_digest = _sha256(self.save_file.read_bytes())
        self.current_file = self.save_dir / "profiles-v3.sqlite3"
        self.current_file.write_bytes(b"SYNTHETIC-COMPANIONS")

    def tearDown(self) -> None:
        self.assertEqual(_sha256(self.save_file.read_bytes()), self.save_digest)
        self.assertEqual(self.current_file.read_bytes(), b"SYNTHETIC-COMPANIONS")
        self._tmp.cleanup()

    def seed_managed(self, current: Path, previous: Path | None = None) -> None:
        self.state_dir.mkdir(parents=True, exist_ok=True)
        shutil.copytree(current, self.target)

        def record(app: Path) -> dict:
            meta = preview.inspect_bundle(app)
            return {"short_version": meta.short_version, "bundle_version": meta.bundle_version, "digest": meta.digest}

        doc = {"schema": 1, "managed_by": "petverse-macos-preview", "bundle_id": preview.BUNDLE_ID,
               "target_path": str(self.target), "current": record(current), "previous": None}
        if previous:
            path = self.state_dir / preview.BACKUP_NAME
            shutil.copytree(previous, path)
            doc["previous"] = {**record(previous), "backup_path": str(path)}
        (self.state_dir / "state.json").write_text(json.dumps(doc), encoding="utf-8")

    def test_ci_non_darwin_and_dry_run_have_no_side_effects(self) -> None:
        src = make_app_bundle(self.root / "dist1", self.assets_dir)
        rec = MockVerifiers()

        with self.assertRaises(preview.PreviewError) as ctx:
            preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={"CI": "true"})
        self.assertIn("CI", str(ctx.exception))
        self.assertFalse(self.target.exists())
        self.assertFalse(self.state_dir.exists())

        with self.assertRaises(preview.PreviewError):
            preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="linux", env={})

        dry = preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), dry_run=True, platform="darwin", env={})
        self.assertEqual(dry.status, "dry_run_install")
        self.assertFalse(self.target.exists())
        self.assertFalse(self.state_dir.exists())
        self.assertEqual(len(rec.sig_calls), 1)
        self.assertEqual(len(rec.self_test_calls), 1)

        bad_sig = MockVerifiers(sig_error="bad signature")
        with self.assertRaises(preview.PreviewError):
            preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=bad_sig.build(), platform="darwin", env={})
        self.assertFalse(self.target.exists())
        self.assertFalse(self.state_dir.exists())

        bad_test = MockVerifiers(self_test_error="selftest failed")
        with self.assertRaises(preview.PreviewError):
            preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=bad_test.build(), platform="darwin", env={})
        self.assertFalse(self.target.exists())
        self.assertFalse(self.state_dir.exists())

    def test_release_matches_bundle_plist(self) -> None:
        info = plistlib.loads(Path(__file__).with_name("Info.plist").read_bytes())
        self.assertEqual((info["CFBundleShortVersionString"], info["CFBundleVersion"]), ("0.9.0", "11"))
        self.assertEqual(preview.CURRENT, ("0.9.0", "11"))
        self.assertEqual(info["CFBundleIdentifier"], preview.BUNDLE_ID)

    def test_install_and_idempotent_reinstall(self) -> None:
        src = make_app_bundle(self.root / "dist1", self.assets_dir)
        rec = MockVerifiers()

        first = preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
        self.assertEqual(first.status, "installed")
        bin_path = self.target / "Contents" / "MacOS" / "PetVerse"
        state_file = self.state_dir / "state.json"
        mtime = bin_path.stat().st_mtime_ns
        state_before = state_file.read_text(encoding="utf-8")

        second = preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
        self.assertEqual(second.status, "up_to_date")
        self.assertEqual(bin_path.stat().st_mtime_ns, mtime)
        self.assertEqual(state_file.read_text(encoding="utf-8"), state_before)

    def test_reject_symlink_foreign_and_unmanaged_different_app(self) -> None:
        src = make_app_bundle(self.root / "dist1", self.assets_dir)
        rec = MockVerifiers()
        self.apps_dir.mkdir(parents=True, exist_ok=True)

        decoy = make_app_bundle(self.root / "decoy", self.assets_dir)
        os.symlink(decoy, self.target)
        with self.assertRaises(preview.PreviewError):
            preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
        self.assertTrue(self.target.is_symlink())
        self.target.unlink()

        make_app_bundle(self.apps_dir, self.assets_dir, bundle_id="com.example.foreign")
        foreign_digest = preview.bundle_digest(self.target)
        with self.assertRaises(preview.PreviewError) as ctx:
            preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
        self.assertIn("其他应用", str(ctx.exception))
        self.assertEqual(preview.bundle_digest(self.target), foreign_digest)
        shutil.rmtree(self.target)

        make_app_bundle(self.apps_dir, self.assets_dir, binary_bytes=b"#!/bin/sh\necho unmanaged\n")
        unmanaged_digest = preview.bundle_digest(self.target)
        with self.assertRaises(preview.PreviewError) as ctx:
            preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
        self.assertIn("未受管", str(ctx.exception))
        self.assertEqual(preview.bundle_digest(self.target), unmanaged_digest)

    def test_adopt_identical_manual_install(self) -> None:
        src = make_app_bundle(self.root / "dist1", self.assets_dir)
        self.apps_dir.mkdir(parents=True, exist_ok=True)
        shutil.copytree(src, self.target)
        rec = MockVerifiers(running=True)

        bin_path = self.target / "Contents" / "MacOS" / "PetVerse"
        mtime = bin_path.stat().st_mtime_ns
        adopted = preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
        self.assertEqual(adopted.status, "adopted")
        self.assertEqual(bin_path.stat().st_mtime_ns, mtime)

        again = preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
        self.assertEqual(again.status, "up_to_date")

    def test_upgrade_keeps_non_app_backup_refuses_downgrade_and_recovers_on_swap_error(self) -> None:
        old_art = make_assets_dir(self.root / "old", version="0.3.0")
        v1 = make_app_bundle(self.root / "v1", old_art, short_version="0.3.0", bundle_version="3", binary_bytes=b"#!/bin/sh\necho v1\n")
        v2 = make_app_bundle(self.root / "v2", self.assets_dir, binary_bytes=b"#!/bin/sh\necho v2\n")
        v3 = make_app_bundle(self.root / "v3", self.assets_dir, bundle_version="11", binary_bytes=b"#!/bin/sh\necho v3\n")
        v1_digest, v2_digest = preview.bundle_digest(v1), preview.bundle_digest(v2)
        rec = MockVerifiers()

        self.seed_managed(v1)
        up = preview.install_preview(v2, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
        self.assertEqual(up.status, "updated")
        self.assertEqual(preview.bundle_digest(self.target), v2_digest)
        self.assertIsNotNone(up.backup_path)
        self.assertFalse(up.backup_path.name.endswith(".app"))
        self.assertEqual(up.backup_path.name, preview.BACKUP_NAME)
        self.assertEqual(preview.bundle_digest(up.backup_path), v1_digest)

        # Refuse automatic downgrade
        with self.assertRaises(preview.PreviewError) as ctx:
            preview.install_preview(v1, target=self.target, state_dir=self.state_dir, assets_dir=old_art, verifiers=rec.build(), platform="darwin", env={})
        self.assertIn("禁止自动降级", str(ctx.exception))
        self.assertEqual(preview.bundle_digest(self.target), v2_digest)

        # Simulate swap failure during upgrade to v3 -> restores v2 cleanly
        def fail_swap(_src: Path, _dst: Path) -> None:
            raise OSError("simulated rename failure")

        with self.assertRaises(OSError):
            preview.install_preview(v3, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={}, _swap_hook=fail_swap)
        self.assertEqual(preview.bundle_digest(self.target), v2_digest)
        self.assertEqual(preview.bundle_digest(up.backup_path), v1_digest)

        # Simulate double failure (swap + restore both fail) -> sole backup preserved, NOT deleted
        def fail_restore(_src: Path, _dst: Path) -> None:
            raise OSError("simulated restore failure")

        with self.assertRaises(preview.PreviewError) as ctx:
            preview.install_preview(v3, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={}, _swap_hook=fail_swap, _restore_hook=fail_restore)
        self.assertIn("旧应用已保留于：", str(ctx.exception))
        preserved = Path(str(ctx.exception).split("旧应用已保留于：", 1)[1].strip())
        self.assertTrue(preserved.is_dir())
        self.assertEqual(preview.bundle_digest(preserved), v2_digest)
        self.assertEqual(preview.bundle_digest(up.backup_path), v1_digest)

    def test_upgrade_legacy_builds_through_build_10_rotates_only_managed_backup(self) -> None:
        current = make_app_bundle(self.root / "v11", self.assets_dir)
        rec = MockVerifiers()

        def install(dry_run: bool = False) -> preview.InstallResult:
            return preview.install_preview(current, target=self.target, state_dir=self.state_dir,
                                           assets_dir=self.assets_dir, verifiers=rec.build(), dry_run=dry_run,
                                           platform="darwin", env={})

        before_profile = self.save_file.stat().st_mtime_ns
        earlier = None
        for build, version in enumerate(("0.1.0", "0.2.0", "0.3.0", "0.4.0", "0.4.1", "0.5.0", "0.6.0",
                                         "0.7.0", "0.7.0", "0.8.0"), 1):
            with self.subTest(version=version, build=build):
                old = make_app_bundle(self.root / f"v{build}", make_assets_dir(self.root / version, version=version),
                                      short_version=version, bundle_version=str(build))
                self.seed_managed(old, earlier)
                backup = self.state_dir / preview.BACKUP_NAME
                state = self.state_dir / "state.json"
                before = state.read_bytes()
                rec.running = True
                with self.assertRaisesRegex(preview.PreviewError, "正在运行"):
                    install()
                rec.running = False
                self.assertEqual(install(dry_run=True).status, "dry_run_update")
                self.assertEqual(state.read_bytes(), before)
                self.assertEqual(preview.bundle_digest(self.target), preview.bundle_digest(old))
                if earlier:
                    self.assertEqual(preview.bundle_digest(backup), preview.bundle_digest(earlier))
                self.assertEqual(install().status, "updated")
                after = state.read_bytes()
                self.assertEqual(json.loads(after)["previous"]["short_version"], version)
                self.assertEqual(json.loads(after)["previous"]["bundle_version"], str(build))
                self.assertEqual(json.loads(after)["current"]["bundle_version"], "11")
                self.assertEqual(install().status, "up_to_date")
                self.assertEqual(state.read_bytes(), after)
                self.assertEqual(preview.bundle_digest(self.target), preview.bundle_digest(current))
                self.assertEqual(preview.bundle_digest(backup), preview.bundle_digest(old))
                self.assertEqual(set(rec.self_test_calls), {current})
                self.assertEqual(_sha256(self.save_file.read_bytes()), self.save_digest)
                self.assertEqual(self.save_file.stat().st_mtime_ns, before_profile)
                shutil.rmtree(self.target)
                shutil.rmtree(self.state_dir)
                earlier = old

    def test_reject_unknown_or_changed_managed_app_and_backup(self) -> None:
        current = make_app_bundle(self.root / "v11", self.assets_dir)
        rec = MockVerifiers()
        for case in ("unknown", "newer", "state", "changed", "foreign-backup"):
            with self.subTest(case=case):
                old = make_app_bundle(self.root / case, self.assets_dir,
                                      short_version="0.10.0" if case == "newer" else "0.5.0",
                                      bundle_version="5" if case == "unknown" else "6")
                self.seed_managed(old)
                state = self.state_dir / "state.json"
                if case == "state":
                    doc = json.loads(state.read_bytes())
                    doc["current"]["bundle_version"] = "5"
                    state.write_text(json.dumps(doc))
                if case == "changed":
                    (self.target / "Contents" / "MacOS" / "PetVerse").write_bytes(b"different")
                backup = self.state_dir / preview.BACKUP_NAME
                if case == "foreign-backup":
                    shutil.copytree(old, backup)
                before, digest = state.read_bytes(), preview.bundle_digest(self.target)
                with self.assertRaises(preview.PreviewError):
                    preview.install_preview(current, target=self.target, state_dir=self.state_dir,
                                            assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
                self.assertEqual(before, state.read_bytes())
                self.assertEqual(digest, preview.bundle_digest(self.target))
                if case == "foreign-backup":
                    self.assertEqual(preview.bundle_digest(old), preview.bundle_digest(backup))
                shutil.rmtree(self.target)
                shutil.rmtree(self.state_dir)

    def test_reject_symlink_state_dir_and_lock_file(self) -> None:
        src = make_app_bundle(self.root / "dist1", self.assets_dir)
        rec = MockVerifiers()

        real_dir = self.root / "real_state"
        real_dir.mkdir()
        link_state = self.root / "link_state"
        os.symlink(real_dir, link_state)
        with self.assertRaises(preview.PreviewError) as ctx:
            preview.install_preview(src, target=self.target, state_dir=link_state, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
        self.assertIn("符号链接", str(ctx.exception))
        self.assertFalse(self.target.exists())

        self.state_dir.mkdir(parents=True, exist_ok=True)
        dummy_target = self.root / "dummy_lock"
        dummy_target.write_text("x", encoding="utf-8")
        os.symlink(dummy_target, self.state_dir / "preview.lock")
        with self.assertRaises(preview.PreviewError) as ctx:
            preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
        self.assertIn("符号链接", str(ctx.exception))
        self.assertFalse(self.target.exists())

    def test_running_protection_and_concurrency_lock(self) -> None:
        old_art = make_assets_dir(self.root / "old", version="0.3.0")
        v1 = make_app_bundle(self.root / "v1", old_art, short_version="0.3.0", bundle_version="3", binary_bytes=b"#!/bin/sh\necho v1\n")
        v2 = make_app_bundle(self.root / "v2", self.assets_dir, binary_bytes=b"#!/bin/sh\necho v2\n")
        v1_digest = preview.bundle_digest(v1)
        rec = MockVerifiers(running=False)

        self.seed_managed(v1)

        # Running app blocks update without touching files
        rec.running = True
        with self.assertRaises(preview.PreviewError) as ctx:
            preview.install_preview(v2, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
        self.assertEqual(ctx.exception.exit_code, 2)
        self.assertEqual(preview.bundle_digest(self.target), v1_digest)

        # Concurrency lock blocks overlapping install
        rec.running = False
        lock_file = self.state_dir / "preview.lock"
        fd = os.open(lock_file, os.O_CREAT | os.O_RDWR, 0o600)
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
            with self.assertRaises(preview.PreviewError) as ctx:
                preview.install_preview(v2, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
            self.assertIn("另一个预览安装任务", str(ctx.exception))
            self.assertEqual(preview.bundle_digest(self.target), v1_digest)
        finally:
            fcntl.flock(fd, fcntl.LOCK_UN)
            os.close(fd)

    def test_reject_tampered_assets_and_non_executable_binary(self) -> None:
        src = make_app_bundle(self.root / "bad_assets", self.assets_dir)
        (src / "Contents" / "Resources" / "starmoon" / "atlas.png").write_bytes(b"TAMPERED")
        rec = MockVerifiers()
        with self.assertRaises(preview.PreviewError):
            preview.install_preview(src, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
        self.assertFalse(self.target.exists())

        src2 = make_app_bundle(self.root / "no_exec", self.assets_dir, executable=False)
        with self.assertRaises(preview.PreviewError):
            preview.install_preview(src2, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir, verifiers=rec.build(), platform="darwin", env={})
        self.assertFalse(self.target.exists())

    def test_reject_old_or_incomplete_atlas_before_launch(self) -> None:
        src = make_app_bundle(self.root / "mismatch", self.assets_dir)
        path = src / "Contents" / "Resources" / "starmoon" / "manifest.json"
        manifest = json.loads(path.read_text(encoding="utf-8"))
        for key, value in (("schema", 2), ("schema", 3), ("schema", 4.0), ("packId", "other"),
                           ("version", "0.6.0"), ("rows", 29), ("id", "other"), ("replies", {}),
                           ("columns", 8), ("baseline", 249), ("events", {}), ("sha256", {})):
            with self.subTest(key=key):
                path.write_text(json.dumps({**manifest, key: value}), encoding="utf-8")
                rec = MockVerifiers()
                with self.assertRaises(preview.PreviewError):
                    preview.validate_source(src, rec.build(), self.assets_dir)
                self.assertFalse(rec.self_test_calls)
        for version, build in [("0.7.0", "9"), ("0.7.0", "8"), ("0.7.0", "7"), ("0.6.0", "7"), ("0.5.0", "6"), ("0.8.0", "9"),
                               ("0.8.0", "10"), ("0.9.0", "10")]:
            wrong = make_app_bundle(self.root / f"{version}-{build}", self.assets_dir, short_version=version, bundle_version=build)
            with self.assertRaises(preview.PreviewError):
                preview.validate_source(wrong, rec.build(), self.assets_dir)
        extra = make_app_bundle(self.root / "extra", self.assets_dir)
        (extra / "Contents" / "Resources" / "sample").mkdir()
        with self.assertRaises(preview.PreviewError):
            preview.validate_source(extra, rec.build(), self.assets_dir)
        self.assertFalse(rec.self_test_calls)

    def test_reject_invalid_product_metadata_even_when_both_assets_match(self) -> None:
        # A mismatched digest by itself would not exercise the schema check.
        src = make_app_bundle(self.root / "matched", self.assets_dir)
        built = src / "Contents" / "Resources" / "starmoon" / "manifest.json"
        source = self.assets_dir / "manifest.json"
        manifest = json.loads(source.read_bytes())
        for key, value in (("schema", 3), ("schema", 4.0), ("packId", "other"), ("cell", 256.0),
                           ("version", "0.8.0"), ("id", "other"), ("welcome", ""), ("replies", {}),
                           ("proactive", {}), ("choices", []), ("help", ""), ("offerHint", "")):
            with self.subTest(field=key, value=value):
                data = json.dumps({**manifest, key: value}).encode()
                built.write_bytes(data)
                source.write_bytes(data)
                rec = MockVerifiers()
                with self.assertRaisesRegex(preview.PreviewError, "正式星月素材"):
                    preview.validate_source(src, rec.build(), self.assets_dir)
                self.assertFalse(rec.self_test_calls)

    def test_reject_corrupt_or_missing_native_report(self) -> None:
        src = make_app_bundle(self.root / "malformed", self.assets_dir)
        for invalid in (None, b"{", b"[]", bytes([0xFF])):
            def run(command, **kwargs):
                self.assertEqual(command[1], "--self-test")
                out = Path(command[-1])
                out.mkdir()
                if invalid is not None:
                    (out / "results.json").write_bytes(invalid)
                return preview.subprocess.CompletedProcess(command, 0)

            with self.subTest(invalid=invalid), patch.object(preview.subprocess, "run", side_effect=run):
                with self.assertRaisesRegex(preview.PreviewError, "隔离自测"):
                    preview.default_run_self_test(src)

    def test_require_all_transitions_in_native_report(self) -> None:
        src = make_app_bundle(self.root / "v11", self.assets_dir)
        good = {"result": "passed", "actions": list(range(1, 33)),
                "companions": {"schema": 4, "store_version": 3, "distinct_instances": True, "same_pack": True,
                               "reopened_active": True, "state_isolated": True, "stale_input_rejected": True,
                               "preview_isolated": True, "menu_switch": True, "framework_speech": True},
                "native_store": True,
                "atlas_frames": 207, "physical_tiles": 209,
                "bubbles": {"welcome": 1, "replies": [[1, 6, 5, 3], [2, 6, 4, 2], [5, 4, 5, 3]],
                            "buttons_stable": True, "long_text_fits": True},
                "proactive": {"variants": 6, "lines": 36, "invitations": 16, "default_off": True,
                              "preview_clean": True, "focus_kept": True, "manual_untouched": True,
                              "paused_reading": True, "interrupted": True, "cooldown_reopened": True,
                              "reply_once": True, "signals_revoked": True, "hidden_clean": True,
                              "disabled_idle_reads": 0, "idle_reads": 2, "durations_ms": [6000, 15000],
                              "unanswered": [1, 1, 2, 0], "intervals_ms": [3600000, 10800000, 3600000]},
                "life": {"api": 1, "bytes": 48, "days": [1, 90, 91, 365, 366, 366],
                         "phases": [1, 1, 2, 2, 3, 3], "reunion_count": 1, "reunion_dx": 0,
                         "silent_next_ms": 0, "hidden_reunion_count": 0, "other_screen_visible": True,
                         "maximized_visible": True, "current_fullscreen_hidden": True,
                         "resumed": True, "long_name_fits": True},
                "transition_tiles": 8, "transition_seen": list(range(207, 215)),
                "profile_reopens": 3, "visible_windows_at_exit": 0,
                "pointer_delay_ms": 0, "hover_gate_ms": 200, "hover_invite_ms": 1200,
                "glide_tail_pt": [35.72, 35.72, 38.63, 38.63], "glide_last_quarter": [0.134, 0.134, 0.132, 0.132]}

        def check(report: dict) -> None:
            def run(command, **kwargs):
                out = Path(command[-1])
                self.assertEqual(kwargs["env"]["HOME"], str(out.parent))
                self.assertEqual(kwargs["env"]["TMPDIR"], str(out.parent))
                self.assertEqual(kwargs["env"]["CFFIXED_USER_HOME"], str(out.parent))
                self.assertEqual(kwargs["timeout"], 90)
                out.mkdir()
                (out / "results.json").write_text(json.dumps(report))
                return preview.subprocess.CompletedProcess(command, 0)

            with patch.object(preview.subprocess, "run", side_effect=run):
                preview.default_run_self_test(src)

        check(good)
        for name in ("native_store", "companions"):
            with self.assertRaisesRegex(preview.PreviewError, name):
                check({k: v for k, v in good.items() if k != name})
            for bad in (1, False, None, "true"):
                with self.assertRaisesRegex(preview.PreviewError, name):
                    check({**good, name: bad})
        companions = good["companions"]
        for key, expected in companions.items():
            with self.subTest(key=key):
                for invalid in [{k: v for k, v in companions.items() if k != key},
                                *({**companions, key: value} for value in (False, 1, str(expected), float(expected)))]:
                    with self.assertRaisesRegex(preview.PreviewError, "companions." + key):
                        check({**good, "companions": invalid})
        with self.assertRaisesRegex(preview.PreviewError, "proactive"):
            check({k: v for k, v in good.items() if k != "proactive"})
        pro = good["proactive"]
        for key, value in pro.items():
            wrong = [str(value), 0 if key == "idle_reads" else False, 1 if value is True else -1]
            if isinstance(value, list):
                wrong.extend((value + [0], [float(item) for item in value]))
            with self.subTest(key=key):
                for invalid in [{k: v for k, v in pro.items() if k != key}, *({**pro, key: x} for x in wrong)]:
                    with self.assertRaisesRegex(preview.PreviewError, "proactive." + key):
                        check({**good, "proactive": invalid})
        with self.assertRaisesRegex(preview.PreviewError, "bubbles"):
            check({k: v for k, v in good.items() if k != "bubbles"})
        for key, bad in (("welcome", True), ("welcome", 3), ("buttons_stable", 1), ("long_text_fits", False),
                         ("replies", [[True, 6, 5, 3], [2, 6, 4, 2], [5, 4, 5, 3]]), ("replies", [[1, 6, 3, 5]])):
            with self.subTest(key=key):
                bubbles = good["bubbles"]
                for invalid in ({**bubbles, key: bad}, {k: v for k, v in bubbles.items() if k != key}):
                    with self.assertRaisesRegex(preview.PreviewError, "bubbles"):
                        check({**good, "bubbles": invalid})
        with self.assertRaisesRegex(preview.PreviewError, "life"):
            check({k: v for k, v in good.items() if k != "life"})
        for key, value in (("api", True), ("bytes", 47), ("days", [1, 90, 91, 365, 366, 2]),
                           ("phases", [True, 1, 2, 2, 3, 3]), ("reunion_count", 2), ("reunion_dx", float("nan")),
                           ("reunion_dx", -1), ("silent_next_ms", 1), ("hidden_reunion_count", 1),
                           ("other_screen_visible", False), ("maximized_visible", False),
                           ("current_fullscreen_hidden", False), ("resumed", 1), ("long_name_fits", False)):
            with self.subTest(key=key):
                life = good["life"]
                for invalid in ({**life, key: value}, {k: v for k, v in life.items() if k != key}):
                    with self.assertRaisesRegex(preview.PreviewError, "life." + key):
                        check({**good, "life": invalid})
        for key, value in (("atlas_frames", 223), ("physical_tiles", 232), ("transition_tiles", 16),
                           ("actions", list(range(1, 27))), ("actions", [*range(1, 20), *range(21, 27)]),
                           ("actions", [True, *range(2, 33)]), ("transition_tiles", 8.0), ("transition_seen", good["transition_seen"][:-1]),
                           ("transition_seen", [207] * 8), ("transition_seen", good["transition_seen"][::-1])):
            with self.subTest(key=key), self.assertRaisesRegex(preview.PreviewError, "实际播放"):
                check({**good, key: value})
        for key, value in (("pointer_delay_ms", 1), ("pointer_delay_ms", False), ("hover_gate_ms", 199),
                           ("hover_invite_ms", 1400), ("profile_reopens", 2), ("visible_windows_at_exit", 1),
                           ("glide_tail_pt", [35.72] * 4), ("glide_tail_pt", [float("nan")] * 4),
                           ("glide_last_quarter", [0.1] * 4), ("glide_last_quarter", [0.13] * 3)):
            with self.subTest(key=key):
                for invalid in ({**good, key: value}, {k: v for k, v in good.items() if k != key}):
                    with self.assertRaisesRegex(preview.PreviewError, key):
                        check(invalid)


if __name__ == "__main__":
    unittest.main()
