"""Check only the resource copy in temporary directories. Never stage or archive an app."""

import json
from pathlib import Path
import runpy
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch

from tools import milestone

ROOT = Path(__file__).resolve().parents[2]
PACKS = {"starmoon": ("fb6c7cf4-b606-4283-8bf0-b0661dcdba05", "0.11.0"),
         "qingya": ("75e07656-3743-44e9-9d76-f0a1153be1d3", "1.2.0")}
FILES = ("manifest.json", "atlas.png", "portrait.png")
with patch.dict(sys.modules, milestone=milestone):
    copy_builtin_packs = runpy.run_path(str(ROOT / "tools/package-desktop.py"))["copy_builtin_packs"]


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
        self.assertEqual([package["version"], lock["version"], lock["packages"][""]["version"]], ["0.12.0"] * 3)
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
                    self.assertEqual(manifest["schema"], 6)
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
