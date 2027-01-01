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
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parent))
import preview  # noqa: E402

REPO = Path(__file__).resolve().parents[2]


def _sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def make_assets_dir(root: Path, *, version: str | None = None) -> Path:
    assets = root / "assets"
    if version is None:
        for pack in ("starmoon", "qingya"):
            shutil.copytree(REPO / "assets" / pack, assets / pack)
        return assets
    if version in ("0.9.0", "0.10.0", "0.11.0", "0.12.0", "0.13.0", "0.14.0", "0.15.0", "0.16.0", "0.17.0"):
        # Opaque fixtures for managed builds 11–19. Never inspect an installed copy.
        packs = ("starmoon",) if version == "0.9.0" else ("starmoon", "qingya")
        for name in packs:
            directory = assets / name
            directory.mkdir(parents=True)
            meta = {"schema": 4, "version": "0.9.0" if name == "starmoon" else "1.0.0"}
            if version == "0.11.0":
                meta = {"schema": 5, "version": "0.10.0" if name == "starmoon" else "1.1.0"}
            if version == "0.12.0":
                meta = {"schema": 6, "version": "0.11.0" if name == "starmoon" else "1.2.0"}
            if version == "0.13.0":
                meta = {"schema": 6, "version": "0.12.0" if name == "starmoon" else "1.3.0"}
            if version == "0.14.0":
                meta = {"schema": 7, "version": "0.13.0" if name == "starmoon" else "1.4.0"}
            if version in ("0.15.0", "0.16.0"):
                meta = {"schema": 7, "version": "0.14.0" if name == "starmoon" else "1.5.0"}
            if version == "0.17.0":
                meta = {"schema": 7, "version": "0.14.0" if name == "starmoon" else "1.6.0"}
            (directory / "manifest.json").write_text(json.dumps(meta))
            for filename in ("atlas.png", "portrait.png"):
                (directory / filename).write_bytes(f"synthetic {version} {name} {filename}".encode())
        return assets
    assets_dir = assets / "starmoon"
    assets_dir.mkdir(parents=True, exist_ok=True)
    atlas_bytes = f"ATLAS-{version}".encode()
    portrait_bytes = b"PORTRAIT-PNG"
    # Deliberately opaque old files. Upgrade must never run an installed
    # executable or require it to support the current pack schema.
    manifest = {
        "schema": 3 if version in ("0.6.0", "0.7.0", "0.8.0") else 1,
        "id": "H.starmoon",
        "version": version,
        "cell": 256, "columns": 11, "rows": 19, "baseline": 250,
        "sha256": {"atlas.png": _sha256(atlas_bytes), "portrait.png": _sha256(portrait_bytes)},
    }
    (assets_dir / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    (assets_dir / "atlas.png").write_bytes(atlas_bytes)
    (assets_dir / "portrait.png").write_bytes(portrait_bytes)
    return assets


def make_app_bundle(
    parent: Path,
    assets_dir: Path,
    *,
    name: str = "PetVerse.app",
    bundle_id: str = preview.BUNDLE_ID,
    short_version: str = "0.18.0",
    bundle_version: str = "20",
    binary_bytes: bytes = b"#!/bin/sh\nexit 0\n",
    executable: bool = True,
) -> Path:
    app = parent / name
    macos_dir = app / "Contents" / "MacOS"
    res_dir = app / "Contents" / "Resources"
    macos_dir.mkdir(parents=True, exist_ok=True)
    res_dir.mkdir(parents=True, exist_ok=True)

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
    for pack in assets_dir.iterdir():
        shutil.copytree(pack, res_dir / pack.name)
    return app


def png_fixture(value: int, width: int = 320, height: int = 360, *,
                solid: bytes | None = None, level: int = 6) -> bytes:
    """A synthetic RGBA control with a movable contrasting marker."""
    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    header = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    background = solid or b"\xdb\xef\xf5\xff"
    row = b"\0" + background * width
    left, span = value * width // 64, width // 8
    marker = b"\0" + background * left + (solid or b"\x25\x17\x38\xff") * span + background * (width - left - span)
    pixels = zlib.compress(row * (height // 4) + marker * (height // 2) + row * (height - height // 4 - height // 2), level)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", pixels) + chunk(b"IEND", b"")


PLAY = {
    "api": 1, "events": 98, "sizes": [96, 104], "packs": ["starmoon", "qingya"],
    "ride": True, "brake": True, "catch": True, "place": True, "swing": True, "release": True,
    "echo": True, "keyboard": True, "cancel": True, "reduced": True, "stale": True,
}

ROAM = {
    "api": 1, "events": 102, "sizes": [96, 104], "packs": ["starmoon", "qingya"],
    "flight": True, "hop": True, "stay": True, "depart": True, "fallback": True,
    "stale": True, "blocked": True, "privacy": True, "edges": True, "answers": True,
}


LEDGE = {
    "api": 1, "events": 102, "sizes": [96, 104], "packs": ["starmoon", "qingya"],
    "fish": True, "nap": True, "nest": True, "hide": True, "reveal": True, "balance": True, "point": True,
    "jump": True, "catch": True, "menu": True, "stale": True, "protected": True, "quiet": True, "privacy": True,
}


CHAIN = {
    "api": 1, "events": 102, "sizes": [96, 104], "packs": ["starmoon", "qingya"],
    "pair": True, "repeat": True, "expiry": True, "timing": True, "interrupt": True, "hover": True,
    "rewards": True, "reduced": True, "mirror": True, "hit": True, "reunion": True, "answers": True, "privacy": True,
}


BUBBLE = {
    "api": 1, "events": 102, "sizes": [96, 104], "packs": ["starmoon", "qingya"],
    "menu": True, "hold": True, "fixed": True, "wind": True, "wheel": True, "pop": True, "timing": True,
    "stale": True, "interrupt": True, "focus": True, "reduced": True, "mirror": True, "privacy": True, "exclusive": True,
}


COMPANION = {
    "api": 1, "events": 102, "sizes": [96, 104], "packs": ["starmoon", "qingya"],
    "autonomous": True, "cross": True, "return": True, "pat": True, "catch": True, "lift": True, "pop": True,
    "demo": True, "listen": True, "replay": True, "double": True, "drag": True, "timing": True, "stale": True,
    "interrupt": True, "exclusive": True, "capability": True, "mirror": True, "privacy": True, "reduced": True,
}


MANAGEMENT = {
    "items": ["查看身份卡…", "改名…", "设置", "暂停自主活动", "手势帮助", "找回桌宠", "退出 PetVerse"],
    "packs": ["starmoon", "qingya"], "timeout_ms": 12000, "menu_play_samples": 0, "help_play_samples": 0,
    "resume": True, "tray": True, "preview": True, "hidden": True, "no_play": True, "keyboard": True,
    "focus": True, "cancel": True, "stale": True, "capability": True, "invite": True,
    "manual_zero": True, "jump": True, "bubble": True, "rhythm": True,
}


DESKTOP = {
    "api": 1, "events": 102, "runtime": "macos", "input": "synthetic", "precision": "unavailable",
    "packs": ["starmoon", "qingya"], "sizes": [96, 104], "exact_frames": 0,
    "safety": [[100, 399, True], [100, 400, False], [101, 0, False], [0, 0, True]],
    "reset": True, "risk": True, "hidden": True, "protected": True,
    "daily": [7, 7], "touch": True, "drag": True, "windows": True, "switch": True,
    "dialog": [[7, 1, 2], [8, 2, 0], [8, 2, 0], [0, 0, 0]], "stale": -7,
    "timeout": True, "interrupt": True, "focus": True,
    "trip": [[False, 0, 0, 0], [True, 0, 0, 0], [False, 0, 1, 0], [False, 0, 1, 0]],
    "gift": 2, "collection": True,
    "memory": [[15, 0, 0, 0], [31, 1, 0, 0], [63, 1, 0, 2], [63, 1, 0, 2], [15, 0, 0, 0]],
    "forget": True, "isolated": True,
}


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
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name)
        home = patch.dict(os.environ, HOME=str(self.root), CFFIXED_USER_HOME=str(self.root))
        home.start()
        self.addCleanup(home.stop)
        self.assets_dir = make_assets_dir(self.root)
        self.apps_dir = self.root / "Applications"
        self.target = self.apps_dir / "PetVerse.app"
        self.state_dir = self.root / "state"
        self.save_dir = self.root / "Library/Application Support/PetVerse"
        self.save_dir.mkdir(parents=True, exist_ok=True)
        self.save_file = self.save_dir / "pet.sqlite3"
        self.save_file.write_bytes(b"OWNER-ADOPTION-SAVE")
        self.save_digest = _sha256(self.save_file.read_bytes())
        self.current_file = self.save_dir / "profiles-v3.sqlite3"
        self.current_file.write_bytes(b"SYNTHETIC-COMPANIONS")
        self.single_file = self.save_dir / "profiles-0.10.sqlite3"
        self.single_file.write_bytes(b"SYNTHETIC-SINGLE")
        self.previous_file = self.save_dir / "profiles-0.11.sqlite3"
        self.previous_file.write_bytes(b"SYNTHETIC-PV11")
        self.managed_file = self.save_dir / "profiles-0.12.sqlite3"
        self.managed_file.write_bytes(b"SYNTHETIC-PV12")
        self.prior_file = self.save_dir / "profiles-0.13.sqlite3"
        self.prior_file.write_bytes(b"SYNTHETIC-PV13")
        self.backup_file = self.save_dir / "profiles-0.14.sqlite3"
        self.backup_file.write_bytes(b"SYNTHETIC-PV14")
        self.last_file = self.save_dir / "profiles-0.15.sqlite3"
        self.last_file.write_bytes(b"SYNTHETIC-PV15")
        self.pv16_file = self.save_dir / "profiles-0.16.sqlite3"
        self.pv16_file.write_bytes(b"SYNTHETIC-PV16")
        self.pv17_file = self.save_dir / "profiles-0.17.sqlite3"
        self.pv17_file.write_bytes(b"SYNTHETIC-PV17")
        self.new_file = self.save_dir / "profiles-0.18.sqlite3"
        self.new_file.write_bytes(b"SYNTHETIC-PV18")
        self.save_times = {path: path.stat().st_mtime_ns for path in self.save_dir.iterdir()}

    def tearDown(self) -> None:
        self.assertEqual(_sha256(self.save_file.read_bytes()), self.save_digest)
        self.assertEqual(self.current_file.read_bytes(), b"SYNTHETIC-COMPANIONS")
        self.assertEqual(self.single_file.read_bytes(), b"SYNTHETIC-SINGLE")
        self.assertEqual(self.previous_file.read_bytes(), b"SYNTHETIC-PV11")
        self.assertEqual(self.managed_file.read_bytes(), b"SYNTHETIC-PV12")
        self.assertEqual(self.prior_file.read_bytes(), b"SYNTHETIC-PV13")
        self.assertEqual(self.backup_file.read_bytes(), b"SYNTHETIC-PV14")
        self.assertEqual(self.last_file.read_bytes(), b"SYNTHETIC-PV15")
        self.assertEqual(self.pv16_file.read_bytes(), b"SYNTHETIC-PV16")
        self.assertEqual(self.pv17_file.read_bytes(), b"SYNTHETIC-PV17")
        self.assertEqual(self.new_file.read_bytes(), b"SYNTHETIC-PV18")
        self.assertEqual({path: path.stat().st_mtime_ns for path in self.save_dir.iterdir()}, self.save_times)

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
        self.assertEqual(preview.CURRENT, ("0.18.0", "20"))
        self.assertEqual((info["CFBundleShortVersionString"], info["CFBundleVersion"]), preview.CURRENT)
        self.assertEqual(info["CFBundleIdentifier"], preview.BUNDLE_ID)
        self.assertEqual(len(preview.MANAGED_BUILDS), 20)
        self.assertEqual([pack.version for pack in preview.BUILTINS.values()], ["0.14.0", "1.6.0"])

    def test_cli_accepts_explicit_app_and_checks_both_project_packs(self) -> None:
        src = make_app_bundle(self.root / "manual", self.assets_dir)
        rec = MockVerifiers()
        meta = preview.validate_source(src, rec.build())
        self.assertEqual((meta.bundle_id, meta.short_version, meta.bundle_version), ("app.petverse.starmoon", "0.18.0", "20"))
        self.assertEqual(rec.sig_calls, [src])
        self.assertEqual(rec.self_test_calls, [src])
        with patch.object(preview, "install_preview") as install, patch("builtins.print"):
            self.assertEqual(preview.main(["--app", str(src), "--dry-run"]), 0)
            install.assert_called_once_with(src, dry_run=True)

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

    def test_build_17_with_identical_art_keeps_its_own_profile_and_backup(self) -> None:
        self.check_identical_art("0.15.0", "17")

    def test_build_18_with_identical_art_keeps_its_own_profile_and_backup(self) -> None:
        self.check_identical_art("0.16.0", "18")

    def test_build_19_with_identical_art_keeps_its_own_profile_and_backup(self) -> None:
        self.check_identical_art("0.17.0", "19")

    def check_identical_art(self, version: str, build: str) -> None:
        # Force identical resources to isolate app identity from pack versions.
        old = make_app_bundle(self.root / f"v{build}", self.assets_dir, short_version=version, bundle_version=build)
        current = make_app_bundle(self.root / "candidate", self.assets_dir)
        self.seed_managed(old)
        checks = MockVerifiers()
        options = dict(target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir,
                       verifiers=checks.build(), platform="darwin", env={})
        parked = self.new_file.rename(self.root / "unused")
        try:
            upgraded = preview.install_preview(current, **options)
            self.assertEqual(upgraded.status, "updated")
            self.assertFalse(self.new_file.exists())
            self.assertEqual(preview.bundle_digest(upgraded.backup_path), preview.bundle_digest(old))
            self.assertEqual(checks.sig_calls, [current, self.target])
            self.assertEqual(preview.install_preview(current, **options).status, "up_to_date")
            self.assertFalse(self.new_file.exists())
        finally:
            parked.rename(self.new_file)
        self.assertEqual(checks.self_test_calls, [current, current])
        self.assertEqual(preview.bundle_digest(upgraded.backup_path), preview.bundle_digest(old))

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
        v3 = make_app_bundle(self.root / "v3", self.assets_dir, binary_bytes=b"#!/bin/sh\necho v3\n")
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

    def test_upgrade_legacy_builds_through_build_19_rotates_only_managed_backup(self) -> None:
        current = make_app_bundle(self.root / "candidate", self.assets_dir)
        rec = MockVerifiers()

        def install(dry_run: bool = False) -> preview.InstallResult:
            return preview.install_preview(current, target=self.target, state_dir=self.state_dir,
                                           assets_dir=self.assets_dir, verifiers=rec.build(), dry_run=dry_run,
                                           platform="darwin", env={})

        before_profile = self.save_file.stat().st_mtime_ns
        earlier = None
        for build, version in enumerate(("0.1.0", "0.2.0", "0.3.0", "0.4.0", "0.4.1", "0.5.0", "0.6.0",
                                         "0.7.0", "0.7.0", "0.8.0", "0.9.0", "0.10.0", "0.11.0", "0.12.0",
                                         "0.13.0", "0.14.0", "0.15.0", "0.16.0", "0.17.0"), 1):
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
                self.assertEqual(json.loads(after)["current"]["bundle_version"], "20")
                self.assertEqual(json.loads(after)["current"]["short_version"], "0.18.0")
                self.assertEqual(install().status, "up_to_date")
                self.assertEqual(state.read_bytes(), after)
                self.assertEqual(preview.bundle_digest(self.target), preview.bundle_digest(current))
                self.assertEqual(preview.bundle_digest(backup), preview.bundle_digest(old))
                self.assertEqual(list(self.apps_dir.rglob("*.app")), [self.target])
                self.assertEqual(list(self.state_dir.rglob("*.app")), [])
                self.assertEqual(list(self.state_dir.glob("*.bak")), [backup])
                self.assertIn(self.target, rec.sig_calls)
                self.assertEqual(set(rec.self_test_calls), {current})
                self.assertEqual(_sha256(self.save_file.read_bytes()), self.save_digest)
                self.assertEqual(self.save_file.stat().st_mtime_ns, before_profile)
                shutil.rmtree(self.target)
                shutil.rmtree(self.state_dir)
                earlier = old

    def test_swap_failure_keeps_managed_backup_and_allows_clean_retry(self) -> None:
        for build, version, prior in [(14, "0.12.0", "0.11.0"), (15, "0.13.0", "0.12.0"),
                                      (16, "0.14.0", "0.13.0"), (17, "0.15.0", "0.14.0"),
                                      (18, "0.16.0", "0.15.0"), (19, "0.17.0", "0.16.0")]:
            with self.subTest(build=build):
                self.check_swap_recovery(build, version, prior)
                shutil.rmtree(self.target)
                shutil.rmtree(self.state_dir)

    def check_swap_recovery(self, build: int, version: str, prior: str) -> None:
        base = self.root / f"swap-{build}"
        previous = make_app_bundle(base / "previous", make_assets_dir(base / "previous", version=prior),
                                   short_version=prior, bundle_version=str(build - 1))
        current = make_app_bundle(base / "current", make_assets_dir(base / "current", version=version),
                                  short_version=version, bundle_version=str(build))
        candidate = make_app_bundle(base / "candidate", self.assets_dir)
        self.seed_managed(current, previous)
        backup = self.state_dir / preview.BACKUP_NAME
        state = self.state_dir / "state.json"
        original = state.read_bytes()
        rec = MockVerifiers()

        def attempt(**hooks):
            return preview.install_preview(candidate, target=self.target, state_dir=self.state_dir,
                                           assets_dir=self.assets_dir, verifiers=rec.build(),
                                           platform="darwin", env={}, **hooks)

        def fail_swap(_src, _dst):
            raise OSError("simulated interrupted swap")

        with self.assertRaisesRegex(OSError, "interrupted swap"):
            attempt(_swap_hook=fail_swap)
        self.assertEqual(state.read_bytes(), original)
        self.assertEqual(preview.bundle_digest(self.target), preview.bundle_digest(current))
        self.assertEqual(preview.bundle_digest(backup), preview.bundle_digest(previous))
        self.assertEqual(attempt().status, "updated")
        self.assertEqual(preview.bundle_digest(backup), preview.bundle_digest(current))
        self.assertEqual(preview.bundle_digest(self.target), preview.bundle_digest(candidate))
        self.assertEqual(attempt().status, "up_to_date")
        self.assertEqual(rec.self_test_calls, [candidate] * 3)

    def test_reject_unknown_or_changed_managed_app_and_backup(self) -> None:
        current = make_app_bundle(self.root / "candidate", self.assets_dir)
        rec = MockVerifiers()
        for case in ("unknown", "newer", "wrong-build", "state", "changed", "foreign-backup", "bad-schema", "bad-json"):
            with self.subTest(case=case):
                version, build = {"unknown": ("0.5.0", "5"), "newer": ("0.19.0", "21"),
                                  "wrong-build": ("0.18.0", "6")}.get(case, ("0.5.0", "6"))
                old = make_app_bundle(self.root / case, self.assets_dir,
                                      short_version=version, bundle_version=build)
                self.seed_managed(old)
                state = self.state_dir / "state.json"
                if case == "state":
                    doc = json.loads(state.read_bytes())
                    doc["current"]["bundle_version"] = "5"
                    state.write_text(json.dumps(doc))
                if case == "bad-schema":
                    state.write_text(json.dumps({**json.loads(state.read_bytes()), "schema": True}))
                if case == "bad-json":
                    state.write_bytes(b"{")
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

    def test_refuse_rotating_wrong_identity_or_version_even_if_backup_digest_matches(self) -> None:
        current = make_app_bundle(self.root / "candidate", self.assets_dir)
        for version, build, prior in [("0.9.0", 11, "0.8.0"), ("0.10.0", 12, "0.9.0"),
                                      ("0.11.0", 13, "0.10.0"), ("0.12.0", 14, "0.11.0"),
                                      ("0.13.0", 15, "0.12.0"), ("0.14.0", 16, "0.13.0"),
                                      ("0.15.0", 17, "0.14.0"), ("0.16.0", 18, "0.15.0"),
                                      ("0.17.0", 19, "0.16.0")]:
            parent = self.root / f"v{build}"
            old = make_app_bundle(parent, make_assets_dir(parent, version=version),
                                  short_version=version, bundle_version=str(build))
            self.check_invalid_backup(current, old, prior, build - 1)

    def check_invalid_backup(self, current: Path, old: Path, prior: str, build: int) -> None:
        assets = make_assets_dir(old.parent / "prior", version=prior)
        for case in ("wrong-id", "wrong-build", "wrong-record"):
            with self.subTest(case=case, backup=build):
                previous = make_app_bundle(old.parent / case, assets, short_version=prior,
                                           bundle_version=str(build + 1 if case == "wrong-build" else build),
                                           bundle_id="org.example.other" if case == "wrong-id" else preview.BUNDLE_ID)
                self.seed_managed(old, previous)
                state = self.state_dir / "state.json"
                if case == "wrong-record":
                    doc = json.loads(state.read_bytes())
                    doc["previous"]["short_version"] = "0.7.0"
                    state.write_text(json.dumps(doc))
                before = state.read_bytes()
                with self.assertRaises(preview.PreviewError):
                    preview.install_preview(current, target=self.target, state_dir=self.state_dir, assets_dir=self.assets_dir,
                                            verifiers=MockVerifiers().build(), platform="darwin", env={})
                self.assertEqual(state.read_bytes(), before)
                self.assertEqual(preview.bundle_digest(self.target), preview.bundle_digest(old))
                self.assertEqual(preview.bundle_digest(self.state_dir / preview.BACKUP_NAME), preview.bundle_digest(previous))
                shutil.rmtree(self.target)
                shutil.rmtree(self.state_dir)

    def test_never_replace_foreign_or_unsigned_build_11_to_19_even_with_matching_record(self) -> None:
        current = make_app_bundle(self.root / "candidate", self.assets_dir)
        for version, build in [("0.9.0", "11"), ("0.10.0", "12"), ("0.11.0", "13"), ("0.12.0", "14"),
                               ("0.13.0", "15"), ("0.14.0", "16"), ("0.15.0", "17"), ("0.16.0", "18"),
                               ("0.17.0", "19")]:
            self.check_invalid_current(current, version, build)

    def check_invalid_current(self, current: Path, version: str, build: str) -> None:
        parent = self.root / f"v{build}"
        assets = make_assets_dir(parent, version=version)
        for case in ("foreign-id", "wrong-executable", "non-executable", "bad-signature"):
            with self.subTest(case=case, build=build):
                old = make_app_bundle(parent / case, assets, short_version=version, bundle_version=build,
                                      executable=case != "non-executable",
                                      bundle_id="org.example.other" if case == "foreign-id" else preview.BUNDLE_ID)
                if case == "wrong-executable":
                    info = old / "Contents/Info.plist"
                    info.write_bytes(plistlib.dumps({**plistlib.loads(info.read_bytes()), "CFBundleExecutable": "Other"}))
                self.seed_managed(old)
                state = self.state_dir / "state.json"
                before = state.read_bytes()
                rec = MockVerifiers()

                def verify(path: Path) -> None:
                    if path == self.target and case == "bad-signature":
                        raise preview.PreviewError("bad installed signature")

                with self.assertRaises(preview.PreviewError):
                    preview.install_preview(current, target=self.target, state_dir=self.state_dir,
                                            assets_dir=self.assets_dir, verifiers=rec.build()._replace(verify_signature=verify),
                                            platform="darwin", env={})
                self.assertEqual(state.read_bytes(), before)
                self.assertEqual(preview.bundle_digest(self.target), preview.bundle_digest(old))
                self.assertFalse((self.state_dir / preview.BACKUP_NAME).exists())
                self.assertEqual(rec.self_test_calls, [current])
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

    def test_require_exactly_two_real_triplets_before_signature_or_launch(self) -> None:
        src = make_app_bundle(self.root / "layout", self.assets_dir)
        resources = src / "Contents/Resources"
        rec = MockVerifiers()

        def rejected() -> None:
            with self.assertRaises(preview.PreviewError):
                preview.validate_source(src, rec.build(), self.assets_dir)
            self.assertFalse(rec.sig_calls)
            self.assertFalse(rec.self_test_calls)

        for pack in ("starmoon", "qingya"):
            folder = resources / pack
            for name in ("manifest.json", "atlas.png", "portrait.png"):
                with self.subTest(pack=pack, file=name):
                    file = folder / name
                    saved = self.root / "saved"
                    file.rename(saved)
                    rejected()
                    file.symlink_to(saved)
                    rejected()
                    file.unlink()
                    file.write_bytes(b"changed")
                    rejected()
                    saved.replace(file)
            extra = folder / "unexpected"
            extra.mkdir()
            rejected()
            extra.rmdir()
            saved = self.root / "other"
            folder.rename(saved)
            rejected()
            folder.symlink_to(saved, target_is_directory=True)
            rejected()
            folder.unlink()
            saved.rename(folder)

        (resources / "starmoon").rename(self.root / "swap")
        (resources / "qingya").rename(resources / "starmoon")
        (self.root / "swap").rename(resources / "qingya")
        rejected()

    def test_reject_matching_build_and_reference_edits_for_both_packs(self) -> None:
        src = make_app_bundle(self.root / "changed", self.assets_dir)
        rec = MockVerifiers()
        for pack in ("starmoon", "qingya"):
            for name in ("manifest.json", "atlas.png", "portrait.png"):
                with self.subTest(pack=pack, file=name):
                    built = src / "Contents/Resources" / pack / name
                    ref = self.assets_dir / pack / name
                    # Whitespace alone changes the pinned raw manifest, even
                    # though it preserves the parsed ID, version and image hashes.
                    changed = ref.read_bytes() + b"\n" if name == "manifest.json" else b"different PNG"
                    built.write_bytes(changed)
                    ref.write_bytes(changed)
                    with self.assertRaises(preview.PreviewError):
                        preview.validate_source(src, rec.build(), self.assets_dir)
                    self.assertFalse(rec.sig_calls)
                    self.assertFalse(rec.self_test_calls)
                    shutil.copyfile(REPO / "assets" / pack / name, ref)
                    shutil.copyfile(ref, built)

    def test_reject_old_or_incomplete_atlas_before_launch(self) -> None:
        src = make_app_bundle(self.root / "mismatch", self.assets_dir)
        path = src / "Contents" / "Resources" / "starmoon" / "manifest.json"
        manifest = json.loads(path.read_text(encoding="utf-8"))
        for key, value in (("schema", 2), ("schema", 3), ("schema", 4), ("schema", 4.0), ("schema", 5), ("schema", 5.0), ("schema", 6), ("schema", 6.0), ("schema", 7.0),
                           ("packId", "other"),
                           ("version", "0.6.0"), ("rows", 29), ("id", "other"), ("replies", {}),
                           ("columns", 8), ("baseline", 249), ("events", {}), ("sha256", {})):
            with self.subTest(key=key):
                path.write_text(json.dumps({**manifest, key: value}), encoding="utf-8")
                rec = MockVerifiers()
                with self.assertRaises(preview.PreviewError):
                    preview.validate_source(src, rec.build(), self.assets_dir)
                self.assertFalse(rec.self_test_calls)
        for version, build in [("0.7.0", "9"), ("0.7.0", "8"), ("0.7.0", "7"), ("0.6.0", "7"), ("0.5.0", "6"), ("0.8.0", "9"),
                               ("0.8.0", "10"), ("0.9.0", "10"), ("0.9.0", "11"), ("0.10.0", "11"), ("0.10.0", "12"),
                               ("0.10.0", "13"), ("0.11.0", "12"), ("0.11.0", "13"), ("0.11.0", "14"),
                               ("0.12.0", "13"), ("0.12.0", "14"), ("0.12.0", "15"),
                               ("0.13.0", "14"), ("0.13.0", "15"), ("0.13.0", "16"),
                               ("0.14.0", "15"), ("0.14.0", "16"), ("0.14.0", "17"),
                               ("0.15.0", "16"), ("0.15.0", "17"), ("0.15.0", "18"),
                               ("0.16.0", "17"), ("0.16.0", "18"), ("0.16.0", "19"),
                               ("0.17.0", "18"), ("0.17.0", "19"), ("0.17.0", "20"),
                               ("0.18.0", "19"), ("0.18.0", "21")]:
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
        for pack in ("starmoon", "qingya"):
            built = src / "Contents/Resources" / pack / "manifest.json"
            source = self.assets_dir / pack / "manifest.json"
            original = source.read_bytes()
            manifest = json.loads(original)
            for key, value in (("schema", 3), ("schema", 4), ("schema", 4.0), ("schema", 5), ("schema", 5.0), ("schema", 6), ("schema", 6.0), ("schema", 7.0),
                               ("packId", "other"), ("cell", 256.0),
                               ("version", "0.8.0"), ("version", "0.9.0" if pack == "starmoon" else "1.0.0"),
                               ("version", "0.10.0" if pack == "starmoon" else "1.1.0"), ("defaultName", "other"),
                               ("version", "0.11.0" if pack == "starmoon" else "1.2.0"),
                               ("version", "0.12.0" if pack == "starmoon" else "1.3.0"),
                               ("version", "0.13.0" if pack == "starmoon" else "1.4.0"),
                               ("rows", 21 if pack == "starmoon" else 13),
                               ("rows", 23 if pack == "starmoon" else 15),
                               ("columns", 11 if pack == "starmoon" else 13),
                               ("columns", 8), ("rows", 10), ("baseline", 249), ("id", "other"), ("welcome", ""),
                               ("replies", {}), ("proactive", {}), ("choices", []), ("help", ""), ("offerHint", "")):
                with self.subTest(pack=pack, field=key, value=value):
                    data = json.dumps({**manifest, key: value}).encode()
                    built.write_bytes(data)
                    source.write_bytes(data)
                    rec = MockVerifiers()
                    spec = preview.BUILTINS[pack]._replace(manifest_sha256=_sha256(data))
                    with patch.dict(preview.BUILTINS, {pack: spec}), self.assertRaisesRegex(
                            preview.PreviewError, f"正式{spec.name}素材"):
                        preview.validate_source(src, rec.build(), self.assets_dir)
                    self.assertFalse(rec.self_test_calls)
            source.write_bytes(original)
            built.write_bytes(original)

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

    def test_self_test_timeout_and_exit_failure(self) -> None:
        for build, version, prior in [(15, "0.13.0", "0.12.0"), (16, "0.14.0", "0.13.0"),
                                      (17, "0.15.0", "0.14.0"), (18, "0.16.0", "0.15.0"),
                                      (19, "0.17.0", "0.16.0")]:
            with self.subTest(build=build):
                self.check_failed_self_test(build, version, prior)
                shutil.rmtree(self.target)
                shutil.rmtree(self.state_dir)

    def check_failed_self_test(self, build: int, version: str, prior: str) -> None:
        base = self.root / f"timeout-{build}"
        src = make_app_bundle(base / "candidate", self.assets_dir)
        old, previous = base / "current", base / "prior"
        self.seed_managed(
            make_app_bundle(old, make_assets_dir(old, version=version), short_version=version, bundle_version=str(build)),
            make_app_bundle(previous, make_assets_dir(previous, version=prior),
                            short_version=prior, bundle_version=str(build - 1)),
        )
        backup = self.state_dir / preview.BACKUP_NAME
        state = self.state_dir / "state.json"
        before = (preview.bundle_digest(self.target), preview.bundle_digest(backup), state.read_bytes())
        checks = MockVerifiers().build()._replace(run_self_test=preview.default_run_self_test)
        timeout = preview.subprocess.TimeoutExpired("self-test", 180)
        with patch.object(preview.subprocess, "run", side_effect=timeout) as run:
            with self.assertRaisesRegex(preview.PreviewError, "180s"):
                preview.install_preview(src, target=self.target, state_dir=self.state_dir,
                                        assets_dir=self.assets_dir, verifiers=checks, platform="darwin", env={})
            run.assert_called_once()
            self.assertEqual(run.call_args.args[0][:2], [str(src / "Contents/MacOS" / preview.EXECUTABLE), "--self-test"])
            self.assertEqual(run.call_args.kwargs["timeout"], 180)
            self.assertFalse(Path(run.call_args.kwargs["env"]["HOME"]).exists())
        self.assertEqual((preview.bundle_digest(self.target), preview.bundle_digest(backup), state.read_bytes()), before)
        with patch.object(preview.subprocess, "run", return_value=preview.subprocess.CompletedProcess([], 2)):
            with self.assertRaisesRegex(preview.PreviewError, "退出码 2"):
                preview.default_run_self_test(src)

    def test_replay_reports_require_exact_fields_order_and_types(self) -> None:
        for name, report, validate in (
            ("play", PLAY, preview._validate_play), ("roam", ROAM, preview._validate_roam),
            ("ledge", LEDGE, preview._validate_ledge), ("chain", CHAIN, preview._validate_chain),
            ("bubble", BUBBLE, preview._validate_bubble), ("companion", COMPANION, preview._validate_companion),
            ("management", MANAGEMENT, preview._validate_management),
        ):
            with self.subTest(report=name):
                self.check_replay(name, report, validate)

    def check_replay(self, name, report, validate) -> None:
        validate(report)
        for key, value in report.items():
            if isinstance(value, list):
                wrong = [value[::-1], value[:1], [value[0]] * 2, value + [value[0]], str(value)]
                wrong.append([96.0, 104.0] if key == "sizes" else ["star", "qingya"])
            elif type(value) is int:
                wrong = [True, False, -1, str(value), float(value), 73, 82, 88, 100, 102 if value == 98 else 98,
                         value + 1, value - 1]
                if value:
                    wrong.append(0)
            else:
                wrong = [False, 1, "true", [], {}]
            for invalid in [{k: v for k, v in report.items() if k != key},
                            *({**report, key: item} for item in [None, *wrong])]:
                with self.subTest(key=key, invalid=invalid), self.assertRaisesRegex(preview.PreviewError, name + r"\." + key):
                    validate(invalid)
        with self.assertRaisesRegex(preview.PreviewError, name):
            validate({**report, "extra": True})

    def test_desktop_replay_requires_typed_ordered_observations(self) -> None:
        validate = preview._validate_desktop
        validate(DESKTOP)
        for key, value in DESKTOP.items():
            wrong_text = value + " " if isinstance(value, str) else str(value)
            for bad in ({k: v for k, v in DESKTOP.items() if k != key},
                        *({**DESKTOP, key: item} for item in (None, False, wrong_text, 1.0))):
                with self.subTest(key=key), self.assertRaisesRegex(preview.PreviewError, "desktop"):
                    validate(bad)
        for key in ("safety", "dialog", "trip", "memory"):
            for i, row in enumerate(DESKTOP[key]):
                for j, value in enumerate(row):
                    for bad in (int(value) if type(value) is bool else float(value), int(value) + 1):
                        altered = [list(r) for r in DESKTOP[key]]
                        altered[i][j] = bad
                        with self.subTest(key=key, row=i, col=j), self.assertRaisesRegex(
                                preview.PreviewError, "desktop." + key):
                            validate({**DESKTOP, key: altered})
        for gift in (1, 2, 3):
            paid = [False, 0, 0, 0]
            paid[gift] = 1
            validate({**DESKTOP, "daily": [3, 6], "gift": gift, "trip": [*DESKTOP["trip"][:2], paid, paid]})
        for count, correction in ((20, 1), (0, 2), (21, 1), (1, 0), (3, 3)):
            shared = [63, 0, count, correction]
            off = [15, 0, 0, 0]
            report = {**DESKTOP, "memory": [off, [31, 0, count, 0], shared, shared, off]}
            if (count, correction) == (20, 1):
                validate(report)
            else:
                with self.assertRaisesRegex(preview.PreviewError, "desktop.memory"):
                    validate(report)
        for change in ({"runtime": "wine"}, {"exact_frames": 1}, {"precision": "typing"}, {"daily": [2, 3]},
                       {"daily": [7, 8]}, {"daily": [4.0, 4]}, {"gift": 0}, {"gift": 4}, {"gift": 3}, {"token": 9},
                       {"memory": [[0]] * 5}, {"memory": [*DESKTOP["memory"][:4], [31, 0, 0, 0]]}):
            with self.assertRaisesRegex(preview.PreviewError, "desktop"):
                validate({**DESKTOP, **change})

    def test_unavailable_image_verifier_fails_closed(self) -> None:
        for problem in (FileNotFoundError(), preview.subprocess.TimeoutExpired("node", 30)):
            with patch.object(preview.subprocess, "run", side_effect=problem), self.assertRaisesRegex(
                    preview.PreviewError, "Node.js"):
                preview._validate_images(self.root, {})

    def test_require_all_transitions_in_native_report(self) -> None:
        src = make_app_bundle(self.root / "candidate", self.assets_dir)
        good = {"result": "passed", "actions": list(range(1, 87)),
                "adoption": {"mode": 3, "packs": ["fb6c7cf4-b606-4283-8bf0-b0661dcdba05",
                                                  "75e07656-3743-44e9-9d76-f0a1153be1d3"],
                             "initial_empty": True, "cancel_clean": True, "can_repick": True, "keyboard": True,
                             "default_names": True, "custom_names": True, "reopened": True, "preferences": True,
                             "single_only": True, "wrong_pack_rejected": True, "preview_isolated": True, "silent_start": True},
                "companions": {"schema": 7, "store_version": 5, "distinct_instances": True, "same_pack": True,
                               "reopened_active": True, "state_isolated": True, "stale_input_rejected": True,
                               "preview_isolated": True, "menu_switch": True, "framework_speech": True},
                "native_store": True, "play": PLAY, "roam": ROAM, "ledge": LEDGE, "chain": CHAIN, "bubble": BUBBLE,
                "companion": COMPANION, "management": MANAGEMENT, "desktop": DESKTOP,
                "atlas_frames": 258, "physical_tiles": 256,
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

        evidence = {"welcome.png": png_fixture(10), "starmoon.png": png_fixture(20),
                    "qingya.png": png_fixture(30), "compact.png": png_fixture(40, width=256)}
        panels = {name: png_fixture(i * 10, 240, 144) for i, name in enumerate(
            ("star-input.png", "star-replay.png", "qingya-input.png", "qingya-replay.png"), 1)}
        run_checker = preview.subprocess.run
        # Independent synthetic atlas crops, no native process or installed data.
        cells = self.root / "synthetic-cells"
        scenes = self.root / "synthetic-ledge"
        cells.mkdir()
        scenes.mkdir()
        chains = self.root / "synthetic-chain"
        chains.mkdir()
        beats = self.root / "synthetic-bubble"
        beats.mkdir()
        cues = self.root / "synthetic-companion"
        cues.mkdir()
        guides = self.root / "synthetic-management"
        guides.mkdir()
        dialogs = self.root / "synthetic-desktop"
        dialogs.mkdir()
        run_checker(["node", str(REPO / "tools/tests/roam-fixtures.mjs"), str(cells), str(scenes), str(chains),
                     str(beats), str(cues), str(guides), str(dialogs)],
                    cwd=self.root, check=True, timeout=30)
        sprites = {image.name: image.read_bytes() for image in cells.iterdir()}
        self.assertEqual(len(sprites), 8)
        frames = {image.name: image.read_bytes() for image in scenes.iterdir()}
        self.assertEqual(len(frames), 20)
        marks = {image.name: image.read_bytes() for image in chains.iterdir()}
        self.assertEqual(len(marks), 8)
        outcomes = {image.name: image.read_bytes() for image in beats.iterdir()}
        self.assertEqual(len(outcomes), 8)
        hints = {image.name: image.read_bytes() for image in cues.iterdir()}
        self.assertEqual(len(hints), 16)
        pages = {image.name: image.read_bytes() for image in guides.iterdir()}
        self.assertEqual(len(pages), 4)
        cards = {item.name: item.read_bytes() for item in dialogs.iterdir()}
        self.assertEqual(len(cards), 5)

        def check(report: dict, pictures: dict | None = evidence, play: dict | None = panels,
                  roam: dict | None = sprites, ledge: dict | None = frames, chain: dict | None = marks,
                  bubble: dict | None = outcomes, companion: dict | None = hints,
                  management: dict | None = pages, desktop: dict | None = cards) -> None:
            def run(command, **kwargs):
                out = Path(command[-1])
                if command[0] == "node":
                    # Only the repository checker is real. Never execute a bundle.
                    self.assertEqual(command[1], str(REPO / "tools/check-preview-images.mjs"))
                    self.assertEqual(kwargs["cwd"], out.parent)
                    self.assertEqual(kwargs["env"]["HOME"], str(out.parent))
                    self.assertNotIn("NODE_OPTIONS", kwargs["env"])
                    self.assertEqual(kwargs["timeout"], 30)
                    return run_checker(command, **kwargs)
                self.assertEqual(command[:2], [str(src / "Contents/MacOS/PetVerse"), "--self-test"])
                self.assertEqual(kwargs["env"]["HOME"], str(out.parent))
                self.assertEqual(kwargs["env"]["TMPDIR"], str(out.parent))
                self.assertEqual(kwargs["env"]["CFFIXED_USER_HOME"], str(out.parent))
                self.assertEqual(kwargs["timeout"], 180)
                out.mkdir()
                (out / "results.json").write_text(json.dumps(report))
                for group, images in (("adoption", pictures), ("play", play), ("roam", roam), ("ledge", ledge),
                                      ("chain", chain), ("bubble", bubble), ("companion", companion),
                                      ("management", management), ("desktop", desktop)):
                    if images is None:
                        continue
                    folder = out / group
                    folder.mkdir()
                    for name, data in images.items():
                        (folder / name).write_bytes(data)
                return preview.subprocess.CompletedProcess(command, 0)

            with patch.object(preview.subprocess, "run", side_effect=run):
                preview.default_run_self_test(src)

        check(good)
        for name in ("native_store", "companions", "adoption", "play", "roam", "ledge", "chain", "bubble", "companion",
                     "management", "desktop"):
            with self.assertRaisesRegex(preview.PreviewError, name):
                check({k: v for k, v in good.items() if k != name})
            for bad in (1, False, None, "true"):
                with self.assertRaisesRegex(preview.PreviewError, name):
                    check({**good, name: bad})
        with self.assertRaisesRegex(preview.PreviewError, "desktop"):
            check({**good, "wine": True})
        for change in ({"runtime": "wine"}, {"stale": 0}, {"exact_frames": 1}, {"gift": 1}, {"forget": False}):
            with self.assertRaisesRegex(preview.PreviewError, "desktop"):
                check({**good, "desktop": {**DESKTOP, **change}})
        for invalid in (None, {}, {**cards, "star-reply.png": cards["star-ask.png"]},
                        {**cards, "layout.json": b"{}"}, {k: v for k, v in cards.items() if k != "qingya-ask.png"}):
            with self.assertRaisesRegex(preview.PreviewError, "desktop"):
                check(good, desktop=invalid)
        for invalid in (good["companions"], {"menu": ["击掌"]}, {"management": MANAGEMENT},
                        {**MANAGEMENT, "menu_play_samples": False}, {**MANAGEMENT, "help_play_samples": 1},
                        {**MANAGEMENT, "items": [*MANAGEMENT["items"][:-1], "结束预览"]}):
            with self.assertRaisesRegex(preview.PreviewError, "management"):
                check({**good, "management": invalid})
        with self.assertRaisesRegex(preview.PreviewError, "play.echo"):
            check({**good, "play": {**PLAY, "echo": False}})
        with self.assertRaisesRegex(preview.PreviewError, "roam.privacy"):
            check({**good, "roam": {**ROAM, "privacy": 1}})
        for invalid in (None, {}, {**sprites, "star-rise.png": sprites["qingya-rise.png"]},
                        {**sprites, "qingya-climb.png": sprites["qingya-hang.png"]}):
            with self.assertRaisesRegex(preview.PreviewError, "roam"):
                check(good, roam=invalid)
        with self.assertRaisesRegex(preview.PreviewError, "ledge.protected"):
            check({**good, "ledge": {**LEDGE, "protected": 1}})
        for invalid in (None, {}, {**frames, "star-fish.png": frames["qingya-fish.png"]},
                        {**frames, "qingya-ready.png": frames["qingya-land.png"]}):
            with self.assertRaisesRegex(preview.PreviewError, "ledge"):
                check(good, ledge=invalid)
        with self.assertRaisesRegex(preview.PreviewError, "chain.rewards"):
            check({**good, "chain": {**CHAIN, "rewards": 1}})
        for invalid in (None, {}, {**marks, "star-pair-hint.png": marks["star-repeat-hint.png"]},
                        {**marks, "qingya-repeat-end.png": marks["qingya-repeat-hint.png"]}):
            with self.assertRaisesRegex(preview.PreviewError, "chain"):
                check(good, chain=invalid)
        with self.assertRaisesRegex(preview.PreviewError, "bubble.exclusive"):
            check({**good, "bubble": {**BUBBLE, "exclusive": 1}})
        for invalid in (None, {}, {**outcomes, "star-pop-1.png": outcomes["star-pop-2.png"]},
                        {**outcomes, "qingya-lift-2.png": outcomes["star-lift-2.png"]}):
            with self.assertRaisesRegex(preview.PreviewError, "bubble"):
                check(good, bubble=invalid)
        with self.assertRaisesRegex(preview.PreviewError, "companion.timing"):
            check({**good, "companion": {**COMPANION, "timing": 1}})
        for invalid in (None, {}, {**hints, "star-bubble-left.png": hints["star-bubble-right.png"]},
                        {**hints, "qingya-two-right.png": hints["qingya-listen-right.png"]}):
            with self.assertRaisesRegex(preview.PreviewError, "companion"):
                check(good, companion=invalid)
        for invalid in (None, {}, {**pages, "star-308.png": pages["qingya-308.png"]},
                        {**pages, "qingya-636.png": pages["qingya-308.png"]}, {**pages, "other": b"x"}):
            with self.assertRaisesRegex(preview.PreviewError, "management"):
                check(good, management=invalid)
        for name in panels:
            with self.subTest(image=name), self.assertRaisesRegex(preview.PreviewError, "play"):
                check(good, play={key: data for key, data in panels.items() if key != name})
        damaged = bytearray(panels["star-input.png"])
        damaged[-1] ^= 1
        for image in (b"", b"not a PNG", damaged, damaged[:33], png_fixture(10, 209, 144), png_fixture(10, 1281, 144),
                      png_fixture(10, 240, 103), png_fixture(10, 240, 1025), png_fixture(10, 240, 144, solid=bytes(4)),
                      png_fixture(10, 240, 144, solid=b"\xff" * 4), panels["star-replay.png"],
                      png_fixture(30, 240, 144, level=0), png_fixture(40, 480, 288)):
            with self.assertRaisesRegex(preview.PreviewError, "play"):
                check(good, play={**panels, "star-input.png": image})
        for invalid in (None, {}, {**panels, "extra.png": panels["star-input.png"]}):
            with self.assertRaisesRegex(preview.PreviewError, "play"):
                check(good, play=invalid)
        adoption = good["adoption"]
        packs = adoption["packs"]
        for key in adoption:
            wrong = [False, 1, "true", None]
            if key == "mode":
                wrong.extend([2, 3.0, "3"])
            if key == "packs":
                wrong.extend([[], packs[::-1], packs[:1], [packs[0]] * 2, [packs[1]] * 2, packs + ["extra"]])
            with self.subTest(key=key):
                for invalid in [{k: v for k, v in adoption.items() if k != key},
                                *({**adoption, key: value} for value in wrong)]:
                    with self.assertRaisesRegex(preview.PreviewError, "adoption." + key):
                        check({**good, "adoption": invalid})
        for invalid in ({}, [], {**adoption, "instance_id": "synthetic"}):
            with self.assertRaisesRegex(preview.PreviewError, "adoption"):
                check({**good, "adoption": invalid})
        for name in evidence:
            with self.subTest(image=name):
                for invalid in ({k: v for k, v in evidence.items() if k != name},
                                {**evidence, name: b""}, {**evidence, name: b"not a PNG"}):
                    with self.assertRaisesRegex(preview.PreviewError, "adoption"):
                        check(good, invalid)
        for invalid in (None, {}, {**evidence, "extra.png": png_fixture(40)},
                        {**evidence, "qingya.png": evidence["starmoon.png"]},
                        {**evidence, "starmoon.png": evidence["welcome.png"], "qingya.png": evidence["welcome.png"]},
                        {**evidence, "welcome.png": png_fixture(10, width=3)}):
            with self.assertRaisesRegex(preview.PreviewError, "adoption"):
                check(good, invalid)
        companions = good["companions"]
        with self.assertRaisesRegex(preview.PreviewError, "companions"):
            check({**good, "companions": {**companions, "instance_id": "synthetic"}})
        with self.assertRaisesRegex(preview.PreviewError, "companions.schema"):
            check({**good, "companions": {**companions, "schema": 4}})
        with self.assertRaisesRegex(preview.PreviewError, "companions.store_version"):
            check({**good, "companions": {**companions, "store_version": 4}})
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
                           ("actions", list(range(1, 33))), ("actions", list(range(1, 44))), ("actions", [True, *range(2, 85)]),
                           ("actions", list(range(1, 71))), ("actions", [*range(1, 80), 79]),
                           ("actions", list(range(1, 81))), ("actions", [*range(1, 84), 83]),
                           ("actions", list(range(1, 85))), ("actions", [True, *range(2, 87)]),
                           ("actions", [*range(1, 86), 85]), ("actions", [*range(1, 86), 86.0]),
                           ("atlas_frames", 257), ("physical_tiles", 255),
                           ("atlas_frames", 258.0), ("physical_tiles", 256.0),
                           ("atlas_frames", 255), ("physical_tiles", 253),
                           ("atlas_frames", 228), ("physical_tiles", 226),
                           ("atlas_frames", 257.0), ("physical_tiles", 255.0),
                           ("atlas_frames", 220), ("atlas_frames", 226), ("physical_tiles", 220), ("atlas_frames", 232),
                           ("atlas_frames", 207), ("atlas_frames", 218), ("physical_tiles", 209),
                           ("transition_tiles", 8.0), ("transition_seen", good["transition_seen"][:-1]),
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
