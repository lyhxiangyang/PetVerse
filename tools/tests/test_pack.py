"""Validate the live shared parser against malformed and additional local action packs."""
import copy
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class ActionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        (ROOT / "out").mkdir(exist_ok=True)
        cls.temp = tempfile.TemporaryDirectory(dir=ROOT / "out")
        cls.base = Path(cls.temp.name)
        cls.cli = cls.base / "check"
        subprocess.check_call(["clang", "-O2", "-fobjc-arc", "-Wall", "-Wextra", "-Werror",
                               "-Ishared", "tools/tests/pack_check.m", "shared/PetPack.m",
                               "-framework", "Foundation", "-o", cls.cli], cwd=ROOT)
        cls.original = json.loads((ROOT / "assets/pack.json").read_text())
        cls.fixture = json.loads((ROOT / "tools/fixtures/actions.json").read_text())

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def run_parser(self, manifest, extension=None, expected=0):
        path = self.base / "pack.json"
        path.write_text(json.dumps(manifest))
        args = [self.cli, path]
        if extension is not None:
            extra = self.base / "extra.json"
            extra.write_text(json.dumps(extension))
            args.extend([extra, "active", "unknown", "xingyue/test-spark", "foreign/test-spark"])
        done = subprocess.run(args, capture_output=True, text=True)
        self.assertEqual(done.returncode, expected, done.stderr)
        return json.loads(done.stdout) if not expected else None

    def test_scoped_pack_and_fallback(self):
        result = self.run_parser(self.original, self.fixture)
        self.assertEqual(result["requests"], {"active": "active", "unknown": "idle",
                                              "xingyue/test-spark": "xingyue/test-spark", "foreign/test-spark": "idle"})
        actions = result["pack"]["actions"]
        self.assertEqual(len(actions), len(self.original["actions"]) + 1)
        self.assertEqual(actions[-1]["frames"], [11, 36, 0, 46])

    def test_common_mapping_is_local_and_exclusive_key_is_namespaced(self):
        pack = copy.deepcopy(self.original)
        pack["atlas"] = "variants/moon.png"
        pack["actions"][2]["frames"] = [46, 36, 11, 0]
        pack["actions"].append(dict(id="active", scope="pet", petId="xingyue", title="专属", frames=[6, 5], fps=9))
        result = self.run_parser(pack, self.fixture)
        actions = {a["key"]: a["frames"] for a in result["pack"]["actions"]}
        self.assertEqual(actions["active"], [46, 36, 11, 0])
        self.assertEqual(actions["xingyue/active"], [6, 5])
        self.assertEqual(result["pack"]["atlas"], "variants/moon.png")

    def test_owner_change_reverses_private_action_visibility(self):
        # Only change the local fixture's ID and common sequence. No other pet is bundled.
        pack = copy.deepcopy(self.original)
        pack["petId"] = "foreign"
        pack["actions"][2]["frames"] = [6, 3, 9]
        result = self.run_parser(pack, self.fixture)
        resolved = result["requests"]
        self.assertEqual(resolved["xingyue/test-spark"], "idle")
        self.assertEqual(resolved["foreign/test-spark"], "foreign/test-spark")
        self.assertEqual(resolved["active"], "active")
        actions = {a["key"]: a["frames"] for a in result["pack"]["actions"]}
        self.assertNotIn("xingyue/test-spark", actions)
        self.assertEqual(actions["foreign/test-spark"], [42, 17, 63])
        self.assertEqual(actions["active"], [6, 3, 9])

    def test_invalid_manifest(self):
        for field, value in [("atlas", "../outside.png"), ("atlas", "/outside.png"),
                             ("atlas", "https://example.org/tile.png"), ("formatVersion", 2),
                             ("columns", 0), ("petId", "a/b"), ("actions", []), ("actions", {})]:
            with self.subTest(field=field, value=value):
                self.run_parser({**self.original, field: value}, expected=1)

    def test_invalid_actions(self):
        for patch in [dict(frames=[]), dict(frames=[-1]), dict(frames=[64]), dict(frames=[2.3]),
                      dict(scope="pet", petId=None), dict(scope="everyone"), dict(id="idle"),
                      dict(id="bad/key"), dict(fps=0), dict(fps=-1), dict(title="")]:
            with self.subTest(patch=patch):
                pack = copy.deepcopy(self.original)
                pack["actions"][2].update(patch)
                self.run_parser(pack, expected=1)
        self.run_parser(self.original, dict(self.fixture, formatVersion=2), expected=1)
        self.run_parser(self.original, dict(self.fixture, actions=self.fixture["actions"] * 2), expected=1)
