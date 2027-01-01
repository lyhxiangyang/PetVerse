"""Check desktop assets and post-extraction tests without staging or archiving an app."""

from contextlib import nullcontext
import json
from pathlib import Path
import plistlib
import re
import runpy
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch
from xml.etree import ElementTree

from tools import milestone

ROOT = Path(__file__).resolve().parents[2]
PACKS = {"starmoon": ("fb6c7cf4-b606-4283-8bf0-b0661dcdba05", "0.14.0"),
         "qingya": ("75e07656-3743-44e9-9d76-f0a1153be1d3", "1.6.0")}
FILES = ("manifest.json", "atlas.png", "portrait.png")
with patch.dict(sys.modules, milestone=milestone):
    desktop = runpy.run_path(str(ROOT / "tools/package-desktop.py"))
copy_builtin_packs = desktop["copy_builtin_packs"]


class DesktopSelfTest(unittest.TestCase):
    def test_both_hosts_match_the_release_and_build(self):
        version, build = "0.18.0", "20"
        info = plistlib.loads((ROOT / "apps/macos/Info.plist").read_bytes())
        self.assertEqual((info["CFBundleShortVersionString"], info["CFBundleVersion"]), (version, build))
        windows = ROOT / "apps/windows"
        manifest = ElementTree.parse(windows / "PetVerse.manifest")
        identity = manifest.find("{urn:schemas-microsoft-com:asm.v1}assemblyIdentity")
        self.assertEqual(identity.get("version"), f"{version}.{build}")
        resource = (windows / "PetVerse.rc").read_text(encoding="utf-8")
        for name in ("FileVersion", "ProductVersion"):
            numeric = re.findall(rf"(?m)^\s*{name.upper()}\s+([\d, ]+)$", resource)
            self.assertEqual([s.replace(" ", "") for s in numeric], [f"{version}.{build}".replace(".", ",")])
            self.assertEqual(re.findall(rf'VALUE\s+"{name}",\s*"([^"]+)"', resource), [version + r"\0"])

    def test_extracted_host_must_pass(self):
        for platform, target, host in (
            ("darwin", "aarch64-apple-darwin", "PetVerse.app/Contents/MacOS/PetVerse"),
            ("win32", "x86_64-pc-windows-msvc", "PetVerse.exe"),
        ):
            for error in (None, subprocess.CalledProcessError(1, host), subprocess.TimeoutExpired(host, 240)):
                with self.subTest(platform=platform, error=error), tempfile.TemporaryDirectory() as work:
                    self.check_host(platform, target, host, Path(work), error)

    def check_host(self, platform, target, host, work, error):
        main = desktop["main"]
        extracted = work / "extracted"
        self_test = Mock(side_effect=error)
        digest = Mock()
        # Both simulated extractors create only the destination directory.
        archive = Mock(extractall=Path.mkdir)

        def run(args, **kwargs):
            if args[0] == "ditto":
                args[-1].mkdir()
            elif args[0] != "codesign":
                self.assertTrue(extracted.is_dir())
                self_test(args, **kwargs)

        rust = f"release: 1.86.0\nhost: {target}"
        with patch.dict(main.__globals__, sys=Mock(platform=platform), os=Mock(environ={}),
                        guard=Mock(return_value=("v1.2.3", "a" * 40)), stage=Mock(),
                        output=Mock(side_effect=[rust, "arm64"]), subprocess=Mock(run=run),
                        tempfile=Mock(TemporaryDirectory=lambda **kwargs: nullcontext(work)),
                        zipfile=Mock(ZipFile=lambda *args: nullcontext(archive)), sha256=digest, print=Mock()):
            with self.assertRaises(type(error)) if error else nullcontext():
                main()
        self_test.assert_called_once_with([extracted / host, "--self-test", work / "evidence"],
                                          check=True, timeout=240)
        self.assertEqual(digest.call_count, 0 if error else 1)


class DesktopAssets(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="petverse-packs-")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.assets = self.root / "assets"
        self.built = self.root / "built"
        for name in PACKS:
            shutil.copytree(ROOT / "assets" / name, self.assets / name)
            shutil.copytree(self.assets / name, self.built / name)

    def rejected(self):
        with tempfile.TemporaryDirectory(dir=self.root) as output, self.assertRaises(ValueError):
            copy_builtin_packs(self.built, Path(output), self.assets)

    def test_only_six_matching_files_beside_each_host(self):
        package = json.loads((ROOT / "package.json").read_bytes())
        lock = json.loads((ROOT / "package-lock.json").read_bytes())
        self.assertEqual([package["version"], lock["version"], lock["packages"][""]["version"]], ["0.18.0"] * 3)
        (self.built / "not-a-pack").mkdir()
        for relative in ("mac/PetVerse.app/Contents/Resources", "win"):
            with self.subTest(layout=relative):
                output = self.root / relative
                output.mkdir(parents=True)
                copy_builtin_packs(self.built, output, self.assets)
                self.assertEqual({path.name for path in output.iterdir()}, set(PACKS))
                for name, identity in PACKS.items():
                    pack = output / name
                    self.assertEqual({p.name for p in pack.iterdir()}, set(FILES))
                    for file in FILES:
                        self.assertEqual((pack / file).read_bytes(), (ROOT / "assets" / name / file).read_bytes())
                    manifest = json.loads((pack / "manifest.json").read_bytes())
                    self.assertEqual(manifest["schema"], 7)
                    self.assertEqual((manifest["packId"], manifest["version"]), identity)

    def test_missing_extra_or_different_material(self):
        for name in PACKS:
            pack = self.built / name
            saved = self.root / "saved"
            pack.rename(saved)
            self.rejected()
            saved.rename(pack)
            extra = pack / "extra"
            extra.mkdir()
            self.rejected()
            extra.rmdir()
            for file in FILES:
                with self.subTest(pack=name, file=file):
                    built = pack / file
                    built.rename(saved)
                    self.rejected()
                    built.write_bytes(b"wrong")
                    self.rejected()
                    saved.replace(built)

    def test_matching_edits_and_swapped_packs_still_fail(self):
        for name in PACKS:
            for file in FILES:
                with self.subTest(pack=name, file=file):
                    for root in (self.assets, self.built):
                        with (root / name / file).open("ab") as stream:
                            stream.write(b"\n")
                    self.rejected()
                    for root in (self.assets, self.built):
                        shutil.copyfile(ROOT / "assets" / name / file, root / name / file)
        for root in (self.assets, self.built):
            (root / "starmoon").rename(root / "swap")
            (root / "qingya").rename(root / "starmoon")
            (root / "swap").rename(root / "qingya")
        self.rejected()

    @unittest.skipIf(sys.platform == "win32", "Creating symlinks may require host privileges")
    def test_no_linked_files_or_pack_directories(self):
        for root in (self.assets, self.built):
            for relative in ("starmoon/portrait.png", "qingya"):
                with self.subTest(root=root, path=relative):
                    path = root / relative
                    saved = self.root / "saved"
                    path.rename(saved)
                    path.symlink_to(saved, target_is_directory=saved.is_dir())
                    self.rejected()
                    path.unlink()
                    saved.rename(path)
