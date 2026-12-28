"""Exercise license selection in isolation, without staging a desktop build."""

from pathlib import Path
import runpy
import sys
import tempfile
import unittest
from unittest.mock import patch

from tools import milestone

with patch.dict(sys.modules, milestone=milestone):
    crate_notice = runpy.run_path(str(Path(__file__).parents[1] / "package-desktop.py"))["crate_notice"]


class CrateNotices(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root = Path(folder.name)
        self.package = dict(name="memchr", version="2.8.4", license="Unlicense OR MIT",
                            manifest_path=str(root / "Cargo.toml"))
        self.mit = root / "LICENSE-MIT"
        self.mit.write_text("MIT source text\n", encoding="utf-8")
        (root / "LICENSE").write_text("Other terms", encoding="utf-8")
        (root / "UNLICENSE").write_text("Other terms", encoding="utf-8")

    def test_select_mit(self):
        for package in (self.package, dict(self.package, name="zmij", version="1.0.23", license="MIT")):
            name, version = package["name"], package["version"]
            self.assertEqual(crate_notice(package),
                             f"{name} {version} (MIT)\nhttps://crates.io/crates/{name}/{version}\n\nMIT source text")

    def test_no_license_fallback_for_memchr(self):
        self.mit.write_text("  \n", encoding="utf-8")
        with self.assertRaises(ValueError):
            crate_notice(self.package)
        self.mit.unlink()
        with self.assertRaises(FileNotFoundError):
            crate_notice(self.package)

    def test_only_reviewed_exception(self):
        for change in (dict(name="other"), dict(version="2.8.5"), dict(license="Unlicense"),
                       dict(name="zmij", license="Zlib")):
            with self.subTest(change=change), self.assertRaises(ValueError):
                crate_notice(dict(self.package, **change))
