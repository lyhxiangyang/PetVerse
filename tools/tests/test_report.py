"""Check that the portable report contains the same observations as the CSV tables."""
import base64
import csv
from hashlib import sha256
from html.parser import HTMLParser
import io
import json
import os
from pathlib import Path
from statistics import mean, stdev
import unittest
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[2]
EVIDENCE = Path(os.environ.get("PET_EVIDENCE", ROOT / "reports/baseline"))


def rows(file):
    with (EVIDENCE / file).open(encoding="utf-8-sig", newline="") as stream:
        return list(csv.DictReader(stream))


class Contents(HTMLParser):
    def __init__(self):
        super().__init__()
        self.images, self.downloads, self.external = [], [], []

    def handle_starttag(self, tag, attrs):
        values = dict(attrs)
        if tag == "a" and "download" in values:
            self.downloads.append(values["href"])
        if tag == "img" and values["src"].startswith("data:image/png;base64,"):
            self.images.append(base64.b64decode(values["src"].split(",")[1], validate=True))
        elif "src" in values or tag in {"script", "iframe", "link", "object", "embed"}:
            self.external.append(tag)


class ReportTests(unittest.TestCase):
    def test_offline_report_contains_exact_evidence(self):
        page = Contents()
        page.feed((EVIDENCE / "report.html").read_text())
        page.close()
        self.assertFalse(page.external)
        actual = [sha256(image).hexdigest() for image in page.images]
        expected = [sha256(p.read_bytes()).hexdigest() for p in
                    (EVIDENCE / "verification/native").glob("tile-*.png")]
        self.assertEqual(len(expected), 5)
        self.assertCountEqual(actual, expected)
        self.assertEqual(len(page.downloads), 1)
        header, payload = page.downloads[0].split(",", 1)
        self.assertEqual(header, "data:application/zip;base64")
        with ZipFile(io.BytesIO(base64.b64decode(payload, validate=True))) as archive:
            self.assertIsNone(archive.testzip())
            files = {p.relative_to(EVIDENCE).as_posix(): p for p in EVIDENCE.rglob("*")
                     if p.suffix in {".png", ".json", ".jsonl", ".md", ".csv"}}
            self.assertCountEqual(archive.namelist(), files.keys())
            for relative, path in files.items():
                data = archive.read(relative)
                self.assertEqual(sha256(data).digest(), sha256(path.read_bytes()).digest(), relative)
                for marker in (b"/Users/", b"orca_session_id:", b"file://"):
                    self.assertFalse(marker in data, relative)

    def test_csv_matches_raw_process_counters(self):
        # Independent of the reporting code. Check each process aggregate before rounding.
        trials = [json.loads(p.read_text()) for p in sorted((EVIDENCE / "raw").glob("*.json"))]
        meta = json.loads((EVIDENCE / "meta.json").read_text())
        self.assertEqual(len(trials), len(meta["plan"]))
        records = rows("rounds.csv")
        totals = {int(s["id"]): s for s in records if s["role"] == "total"}
        self.assertEqual(len(totals), len(trials))
        pairs = rows("paired.csv")
        self.assertEqual(len(pairs) * 2, len(trials))
        for pair in pairs:
            a, b = (totals[int(pair[app + "_id"])] for app in ("native", "tauri"))
            self.assertEqual((a["app"], b["app"]), ("native", "tauri"))
            self.assertEqual({a["round"], b["round"]}, {pair["round"]})
            self.assertEqual({a["scene"], b["scene"]}, {pair["scene"]})
            for measure, delta in [("cpu_pct", "cpu_pp"), ("footprint_MiB", "footprint_MiB"),
                                   ("rss_MiB", "rss_MiB")]:
                self.assertAlmostEqual(float(pair["delta_" + delta]), float(b[measure]) - float(a[measure]))
        intervals = rows("intervals.csv")
        expected = meta["protocol"]["seconds"]
        self.assertEqual(len(intervals), expected * len(records))
        sampled = {(int(s["id"]), int(s["second"])): s for s in intervals if s["role"] == "total"}
        for trial in trials:
            job = trial["id"]
            points = trial["samples"]
            self.assertEqual(len(points), expected + 1)
            ram = []
            for i, snap in enumerate(points[1:], start=1):
                value = sum(p["footprint_bytes"] for p in snap["processes"]) / 2**20
                ram.append(value)
                self.assertAlmostEqual(float(sampled[job, i]["footprint_MiB"]), value, places=9)
            first = {p["pid"]: p for p in points[0]["processes"]}
            percent = 0
            for p in points[-1]["processes"]:
                a = first[p["pid"]]
                delta = sum(p[k] - a[k] for k in ("user_ticks", "system_ticks"))
                percent += 100 * delta / (p["at_ticks"] - a["at_ticks"])
            self.assertAlmostEqual(float(totals[job]["cpu_pct"]), percent, places=9)
            self.assertAlmostEqual(float(totals[job]["footprint_MiB"]), mean(ram), places=9)
        for row in rows("summary.csv"):
            matching = [r for r in records if all(r[k] == row[k] for k in ("app", "scene", "role"))]
            self.assertEqual(len(matching), int(row["rounds"]))
            for field in ("cpu_pct", "footprint_MiB", "rss_MiB", "fps"):
                values = [float(r[field]) for r in matching]
                self.assertAlmostEqual(float(row[field + "_mean"]), mean(values), places=9)
                if len(values) > 1:
                    self.assertAlmostEqual(float(row[field + "_sd"]), stdev(values), places=9)
