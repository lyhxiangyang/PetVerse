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

sys.path.insert(0, str(Path(__file__).resolve().parent))
import preview  # noqa: E402


def _sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def make_assets_dir(root: Path, *, legacy: bool = False) -> Path:
    assets_dir = root / "assets" / "starmoon"
    assets_dir.mkdir(parents=True, exist_ok=True)
    atlas_bytes = b"ATLAS-0.3" if legacy else b"ATLAS-0.4"
    portrait_bytes = b"PORTRAIT-PNG"
    cells = list(range(216))
    cells.insert(46, 0)
    for tile in range(150, 211, 12):
        cells.insert(tile, 94)
    manifest = {
        "schema": 2,
        "id": "H.starmoon",
        "version": "0.4.0",
        "columns": 8,
        "rows": 27,
        "cellMap": cells,
        "actions": [{"id": "idle.stand", "code": 1, "start": 0, "count": 4, "fps": 4, "loop": True}],
        "sha256": {
            "atlas.png": _sha256(atlas_bytes),
            "portrait.png": _sha256(portrait_bytes),
        },
    }
    if legacy:
        manifest.update(schema=1, version="0.3.0", rows=28)
        del manifest["cellMap"]
    else:
        manifest["actions"].append({"id": "touch.swat", "code": 2, "start": 4, "count": 4, "fps": 10, "loop": False})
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
    short_version: str = "0.4.0",
    bundle_version: str = "4",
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

    def tearDown(self) -> None:
        self.assertEqual(_sha256(self.save_file.read_bytes()), self.save_digest)
        self._tmp.cleanup()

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
        old_art = make_assets_dir(self.root / "old", legacy=True)
        v1 = make_app_bundle(self.root / "v1", old_art, short_version="0.3.0", bundle_version="3", binary_bytes=b"#!/bin/sh\necho v1\n")
        v2 = make_app_bundle(self.root / "v2", self.assets_dir, binary_bytes=b"#!/bin/sh\necho v2\n")
        v3 = make_app_bundle(self.root / "v3", self.assets_dir, bundle_version="5", binary_bytes=b"#!/bin/sh\necho v3\n")
        v1_digest, v2_digest = preview.bundle_digest(v1), preview.bundle_digest(v2)
        rec = MockVerifiers()

        preview.install_preview(v1, target=self.target, state_dir=self.state_dir, assets_dir=old_art, verifiers=rec.build(), platform="darwin", env={})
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
        old_art = make_assets_dir(self.root / "old", legacy=True)
        v1 = make_app_bundle(self.root / "v1", old_art, short_version="0.3.0", bundle_version="3", binary_bytes=b"#!/bin/sh\necho v1\n")
        v2 = make_app_bundle(self.root / "v2", self.assets_dir, binary_bytes=b"#!/bin/sh\necho v2\n")
        v1_digest = preview.bundle_digest(v1)
        rec = MockVerifiers(running=False)

        preview.install_preview(v1, target=self.target, state_dir=self.state_dir, assets_dir=old_art, verifiers=rec.build(), platform="darwin", env={})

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
        cells = manifest["cellMap"]
        for key, value in (("schema", 1), ("version", "0.3.0"), ("rows", 28),
                           ("cellMap", cells[:-1]), ("cellMap", [True] + cells[1:]),
                           ("cellMap", [216] + cells[1:])):
            with self.subTest(key=key):
                path.write_text(json.dumps({**manifest, key: value}), encoding="utf-8")
                rec = MockVerifiers()
                with self.assertRaisesRegex(preview.PreviewError, "216"):
                    preview.validate_source(src, rec.build())
                self.assertFalse(rec.self_test_calls)


if __name__ == "__main__":
    unittest.main()
