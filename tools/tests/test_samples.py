"""Verify the reducer independently, including rejection of deliberately damaged copies."""
import copy
import json
import os
from pathlib import Path
import statistics
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from metrics import InvalidTrial, reduce_trial
from run import plan

ROOT = Path(__file__).resolve().parents[2]
EVIDENCE = Path(os.environ.get("PET_EVIDENCE", ROOT / "reports/baseline"))


class MeasurementTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.meta = json.loads((EVIDENCE / "meta.json").read_text())
        fixture = next((EVIDENCE / "raw").glob("*-tauri-active.json"))
        cls.original = json.loads(fixture.read_text())

    def test_balanced_schedule(self):
        jobs = plan()
        self.assertEqual(self.meta["plan"], jobs)
        orders = set()
        for round_id in range(1, 7):
            part = [j for j in jobs if j["round"] == round_id]
            self.assertEqual([j["scene"] for j in part[::2]], [j["scene"] for j in part[1::2]])
            orders.add(tuple(j["scene"] for j in part[::2]))
        self.assertEqual(len(orders), 6)
        for scene in ("still", "idle", "active"):
            first = [j["app"] for j in jobs[::2] if j["scene"] == scene]
            self.assertEqual(first.count("native"), 3)
            self.assertEqual(first.count("tauri"), 3)

    def test_reproduce_whole_run(self):
        trial = self.original
        result = reduce_trial(trial, self.meta)
        series = trial["samples"]
        before = {p["pid"]: p for p in series[0]["processes"]}
        percent = 0
        for after in series[-1]["processes"]:
            start = before[after["pid"]]
            ticks = sum(after[k] - start[k] for k in ("user_ticks", "system_ticks"))
            percent += ticks / (after["at_ticks"] - start["at_ticks"]) * 100
        expected_bytes = statistics.mean(sum(p["footprint_bytes"] for p in s["processes"]) for s in series[1:])
        self.assertAlmostEqual(percent, result["roles"]["total"]["cpu"], places=9)
        self.assertAlmostEqual(expected_bytes / (1 << 20), result["roles"]["total"]["footprint"], places=9)
        self.assertEqual(result["updates"], sum(i["updates"] for i in result["intervals"]))
        self.assertEqual(len(result["intervals"]), self.meta["protocol"]["seconds"])

    def test_bad_ownership_and_counter_samples(self):
        for patch in [dict(responsible=-1), dict(group=-1), dict(start_ticks=1), dict(footprint_bytes=0),
                      dict(user_ticks=-1), dict(role="Other"), dict(errno=1), dict(pid=99999999)]:
            with self.subTest(patch=patch):
                trial = copy.deepcopy(self.original)
                trial["samples"][12]["processes"][0].update(patch)
                with self.assertRaises(InvalidTrial):
                    reduce_trial(trial, self.meta)
        for role in ("GPU", "Networking", "WebContent", "main"):
            with self.subTest(missing=role):
                trial = copy.deepcopy(self.original)
                for snap in trial["samples"]:
                    snap["processes"] = [p for p in snap["processes"] if p["role"] != role]
                with self.assertRaises(InvalidTrial):
                    reduce_trial(trial, self.meta)

    def test_bad_visibility_or_cadence(self):
        for patch in [dict(visible=False), dict(hidden=True), dict(onSpace=False), dict(unoccluded=False),
                      dict(scale=1), dict(key=True), dict(thermal=2)]:
            with self.subTest(patch=patch):
                trial = copy.deepcopy(self.original)
                for state in trial["end"]["windows"]:
                    state.update(patch)
                with self.assertRaises(InvalidTrial):
                    reduce_trial(trial, self.meta)
        for changes in [dict(visibility=[[0, "hidden"]]), dict(frames=[]), dict(failed=1)]:
            with self.subTest(changes=changes):
                trial = copy.deepcopy(self.original)
                trial["end"]["timeline"].update(changes)
                with self.assertRaises(InvalidTrial):
                    reduce_trial(trial, self.meta)

    def test_bad_clock(self):
        meta = copy.deepcopy(self.meta)
        meta["calibration"]["ratio"] = 0.024
        with self.assertRaises(InvalidTrial):
            reduce_trial(self.original, meta)
        trial = copy.deepcopy(self.original)
        trial["samples"][-1]["epoch_ns"] += 1000000000
        with self.assertRaises(InvalidTrial):
            reduce_trial(trial, self.meta)
