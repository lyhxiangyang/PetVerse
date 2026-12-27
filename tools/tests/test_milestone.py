"""Offline contract tests. No credentials, GitHub traffic, native builds or archives."""

import base64
from concurrent.futures import ThreadPoolExecutor
from contextlib import redirect_stdout
import copy
import hashlib
import io
import json
from pathlib import Path
import re
import threading
import unittest
from unittest.mock import patch, mock_open

from tools import milestone as m

V = "v1.2.3"
SHA = "a" * 40
MAC, WIN = m.PLATFORMS


def run_info(number, workflow, event):
    repo = dict(full_name=m.REPO, id=99)
    return dict(id=number, run_number=number, run_attempt=1, workflow_id=workflow["id"],
                path=workflow["path"], event=event, head_branch="master", head_sha=SHA,
                repository=repo, head_repository=repo, status="completed", conclusion="success",
                actor={"login": m.OWNER}, triggering_actor={"login": m.OWNER})


def job(number, run_id, platform, native):
    label = m.PLATFORMS[platform][0]
    name = "Native " + label if native else "Package " + platform
    names = m.NATIVE_STEPS if native else m.NATIVE_STEPS + m.PACKAGE_STEPS
    return dict(id=number, run_id=run_id, name=name, status="completed", conclusion="success",
                labels=[label], head_sha=SHA, steps=[dict(name=n, status="completed", conclusion="success")
                                                    for n in names])


class FakeGitHub:
    def __init__(self):
        self.user = {"login": m.OWNER, "id": 1}
        self.repo = dict(full_name=m.REPO, owner=self.user.copy(), visibility="public", private=False,
                         permissions={"admin": True}, default_branch="master", archived=False)
        self.flows = {name: dict(id=index, path=".github/workflows/" + name, state="active")
                      for index, name in enumerate(("checks.yml", "milestone.yml"), 1)}
        self.master = SHA
        self.check = run_info(10, self.flows["checks.yml"], "push")
        self.jobs = {10: [job(11, 10, MAC, True), job(12, 10, WIN, True)]}
        self.attempts = {}
        self.tags, self.releases, self.runs, self.artifacts = [], [], [], []
        self.files = {}
        self.ref = None
        self.commits = {SHA: {"tree": {"sha": "d" * 40}}}
        self.writes = []
        self.inputs = {}
        self.barrier = None
        self.mutex = threading.Lock()

    def __call__(self, path, *, method="GET", body=None, pages=False, binary=False):
        key = path.split("?")[0]
        if key == "/git/refs" and self.barrier:
            self.barrier.wait(timeout=5)
        with self.mutex:
            if method != "GET":
                self.writes.append((method, path))
                return self.write(key, method, body)
            if binary:
                return self.files[int(key.split("/")[3])]
            if pages:
                if key == "/tags":
                    return [[], self.tags]
                if key == "/releases":
                    return [self.releases]
                if key == "/actions/artifacts":
                    field, items = "artifacts", self.artifacts
                elif key.endswith("/artifacts"):
                    field = "artifacts"
                    items = [a for a in self.artifacts if a["workflow_run"]["id"] == int(key.split("/")[3])]
                elif key.endswith("/jobs"):
                    number, attempt = int(key.split("/")[3]), int(key.split("/")[5])
                    field, items = "jobs", self.jobs.get((number, attempt), self.jobs[number])
                elif key.endswith("/runs"):
                    field = "workflow_runs"
                    items = [self.check] if "/1/" in key else self.runs
                else:
                    raise AssertionError(path)
                return [dict(total_count=len(items), **{field: copy.deepcopy(items)})]
            if key.startswith("/git/commits/"):
                return self.commits[key.split("/")[-1]]
            if key.startswith("/actions/runs/") and "/attempts/" in key:
                return self.attempts[int(key.split("/")[3]), int(key.split("/")[5])]
            if key.startswith("/actions/workflows/"):
                return self.flows[key.split("/")[-1]]
            return {
                "": self.repo,
                "user": self.user,
                "/git/ref/heads/master": {"ref": "refs/heads/master", "object": {"sha": self.master}},
                "/contents/package.json": {"encoding": "base64", "content": base64.b64encode(
                    json.dumps({"version": V[1:]}).encode()).decode()},
                "/git/matching-refs/heads/" + m.BRANCH: [self.ref] if self.ref else [],
            }[key]

    def write(self, path, method, body):
        if path == "/git/commits" and method == "POST":
            oid = f"{len(self.commits):040x}"
            self.commits[oid] = dict(body, tree={"sha": body["tree"]})
            return {"sha": oid}
        if path == "/git/refs" and method == "POST":
            if self.ref:
                raise ValueError("Already reserved")
        elif path == "/git/refs/heads/" + m.BRANCH and method == "PATCH":
            if body["force"] is not False or self.commits[body["sha"]]["parents"] != [self.head]:
                raise ValueError("Not a fast-forward")
        elif path == "/actions/workflows/milestone.yml/dispatches" and method == "POST":
            assert body["ref"] == "master"
            self.inputs = body["inputs"]
            number = 100 + len(self.runs)
            run = run_info(number, self.flows["milestone.yml"], "workflow_dispatch")
            run.update(status="queued", conclusion=None,
                       display_title="PetVerse {version} {sha} {claim}".format(**self.inputs))
            self.runs.append(run)
            return {"workflow_run_id": number}
        else:
            raise AssertionError((method, path))
        self.ref = {"ref": "refs/heads/" + m.BRANCH, "object": {"sha": body["sha"]}}
        return self.ref

    @property
    def head(self):
        return self.ref["object"]["sha"]

    def finish(self, failed=None):
        run = self.runs[-1]
        run.update(status="completed", conclusion="failure" if failed else "success")
        number = run["id"]
        self.jobs[number] = []
        request = json.loads(self.commits[self.head]["message"])["history"][-1]
        for platform in request["platforms"]:
            result = job(1000 + len(self.jobs[number]), number, platform, False)
            self.jobs[number].append(result)
            if failed == platform:
                result["conclusion"] = "failure"
                result["steps"][-3]["conclusion"] = "failure"
                for step in result["steps"][-2:]:
                    step["conclusion"] = "skipped"
                continue
            uid = 500 + len(self.artifacts)
            data = self.files[uid] = b"offline digest fixture: " + platform.encode()
            digest = "sha256:" + hashlib.sha256(data).hexdigest()
            self.artifacts.append(dict(id=uid, name=m.filename(V, SHA, platform), expired=False,
                                       size_in_bytes=len(data), digest=digest,
                                       workflow_run=dict(id=number, head_branch="master", head_sha=SHA,
                                                         repository_id=99, head_repository_id=99)))


class MilestoneTests(unittest.TestCase):
    def setUp(self):
        self.api = FakeGitHub()
        for context in (patch.object(m, "gh", self.api), redirect_stdout(io.StringIO()),
                        patch.object(m.subprocess, "check_output", side_effect=AssertionError("no commands"))):
            context.__enter__()
            self.addCleanup(context.__exit__, None, None, None)

    def launch(self, version=V, sha=SHA, repair=None, reviewed=None):
        return m.start(version, sha, repair, reviewed)

    def guard(self, platform=None, **overrides):
        run = self.api.runs[-1]
        run["status"] = "in_progress"
        env = dict(GITHUB_ACTIONS="true", GITHUB_EVENT_NAME="workflow_dispatch", GITHUB_REPOSITORY=m.REPO,
                   GITHUB_SERVER_URL="https://github.com", RUNNER_ENVIRONMENT="github-hosted",
                   GITHUB_WORKFLOW_REF=m.REPO + "/.github/workflows/milestone.yml@refs/heads/master",
                   GITHUB_WORKFLOW_SHA=SHA,
                   GITHUB_REF="refs/heads/master", GITHUB_ACTOR=m.OWNER, GITHUB_TRIGGERING_ACTOR=m.OWNER,
                   GITHUB_RUN_ATTEMPT="1", GITHUB_RUN_ID=str(run["id"]), GITHUB_SHA=SHA,
                   GITHUB_EVENT_PATH="event", GITHUB_OUTPUT="output")
        event = json.dumps({"inputs": self.api.inputs})
        with patch.dict(m.os.environ, {**env, **overrides}, clear=True), \
                patch.object(Path, "read_text", return_value=event), \
                patch.object(m.subprocess, "check_output", return_value=SHA), \
                patch("builtins.open", mock_open()) as output:
            m.guard(platform)
            if not platform:
                line = output().write.call_args_list[0].args[0]
                return [p["platform"] for p in json.loads(line.removeprefix("matrix="))["include"]]

    def test_workflows_separate_daily_checks_from_dispatch(self):
        base = Path(".github/workflows")
        self.assertFalse((base / "desktop.yml").exists())
        daily = (base / "checks.yml").read_text()
        release = (base / "milestone.yml").read_text()
        self.assertIn("branches-ignore: [" + m.BRANCH + "]", daily)
        self.assertIn("  pull_request:", daily)
        self.assertIn("  push:", daily)
        self.assertNotRegex(daily, r"workflow_dispatch|package-desktop|upload-artifact|gh release|\.zip")
        self.assertEqual(re.findall(r"^  (\w+):$", release.split("permissions:")[0], re.M),
                         ["workflow_dispatch"])
        for text in (daily, release):
            self.assertNotRegex(text, r": write|secrets\.|pull_request_target|continue-on-error")
            self.assertEqual(text.count("uses: actions/checkout@"), text.count("persist-credentials: false"))
            for action in re.findall(r"uses: (\S+)", text):
                self.assertRegex(action, r"^actions/[\w-]+@[0-9a-f]{40}$")
            for step in m.NATIVE_STEPS:
                self.assertIn("name: " + step, text)
        for step in m.PACKAGE_STEPS:
            self.assertIn("name: " + step, release)
        self.assertIn("max-parallel: 1", release)
        self.assertIn("cancel-in-progress: false", release)
        self.assertIn("group: petverse-milestone", release)
        self.assertEqual(release.count("github.run_attempt == 1"), 2)
        self.assertEqual(release.count("tools/package-desktop.py"), 1)

    def test_owner_only_public_official_repo(self):
        for item, change in [(self.api.user, {"login": "other"}), (self.api.repo, {"private": True}),
                             (self.api.repo, {"full_name": "fork/PetVerse"}),
                             (self.api.repo["permissions"], {"admin": False})]:
            with self.subTest(change=change), patch.dict(item, change), self.assertRaises(ValueError):
                self.launch()
        self.assertFalse(self.api.writes)

    def test_strict_version_and_full_master_sha(self):
        for v, sha in [("1.2.3", SHA), ("v01.2.3", SHA), ("v1.2.3-rc", SHA), ("v1.2.4", SHA),
                       (V, SHA[:8]), (V, SHA.upper()), (V, "b" * 40)]:
            with self.subTest(v=v, sha=sha), self.assertRaises(ValueError):
                self.launch(v, sha)
        self.assertFalse(self.api.writes)

    def test_tags_and_releases_conflict_by_version_or_commit(self):
        for collection, item in [(self.api.tags, {"name": V, "commit": {"sha": "other"}}),
                                 (self.api.tags, {"name": "another", "commit": {"sha": SHA}}),
                                 (self.api.releases, {"tag_name": V, "target_commitish": "master"}),
                                 (self.api.releases, {"tag_name": "other", "target_commitish": SHA})]:
            collection.append(item)
            with self.assertRaises(ValueError):
                self.launch()
            collection.clear()
        self.assertFalse(self.api.writes)

    def test_missing_skipped_cancelled_or_unrelated_checks_fail(self):
        native = self.api.jobs[10][1]
        for item, change in [(self.api.check, {"event": "pull_request"}),
                             (self.api.check, {"path": ".github/workflows/unrelated.yml"}),
                             (self.api.check, {"conclusion": "cancelled"}),
                             (native, {"labels": ["ubuntu-24.04"]}), (native, {"head_sha": "b"*40}),
                             (native, {"conclusion": "skipped"}), (native, {"steps": []}),
                             (native["steps"][-1], {"conclusion": "skipped"})]:
            with self.subTest(change=change), patch.dict(item, change), self.assertRaises(ValueError):
                self.launch()
        self.api.jobs[10].pop()
        with self.assertRaises(ValueError):
            self.launch()
        self.assertFalse(self.api.writes)

    def test_two_simultaneous_claims_dispatch_exactly_once(self):
        self.api.barrier = threading.Barrier(2)
        with ThreadPoolExecutor(2) as pool:
            futures = [pool.submit(self.launch) for _ in range(2)]
            self.assertEqual(sum(f.exception() is None for f in futures), 1)
        self.assertEqual(len(self.api.runs), 1)

    def test_queued_or_inflight_requests_cannot_dispatch_or_unlock(self):
        self.launch()
        before = len(self.api.writes)
        for status in ["queued", "pending", "waiting", "in_progress", "requested", "unknown"]:
            self.api.runs[0]["status"] = status
            with self.assertRaises(ValueError):
                self.launch()
            with self.assertRaises(ValueError):
                m.close(self.api.head)
        self.assertEqual(len(self.api.writes), before)

    def test_exact_receipt_first_attempt_and_approved_platforms(self):
        self.launch()
        writes = len(self.api.writes)
        self.assertEqual(self.guard(), [MAC, WIN])
        self.guard(MAC)
        for key, value in [("GITHUB_RUN_ID", "1234"), ("GITHUB_ACTOR", "someone"),
                           ("GITHUB_WORKFLOW_REF", "other"), ("RUNNER_ENVIRONMENT", "self-hosted"),
                           ("GITHUB_TRIGGERING_ACTOR", "other"), ("GITHUB_EVENT_NAME", "push"),
                           ("GITHUB_REF", "refs/heads/dev"), ("GITHUB_RUN_ATTEMPT", "2")]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.guard(WIN, **{key: value})
        self.api.master = "b" * 40
        with self.assertRaises(ValueError):
            self.guard(MAC)
        self.assertEqual(len(self.api.writes), writes)

    def test_success_is_verified_and_reused_without_writes(self):
        with self.assertRaises(ValueError):
            m.verify(V, SHA)
        self.assertFalse(self.api.writes)
        self.launch()
        self.api.finish()
        m.close(self.api.head)
        before = len(self.api.writes)
        m.verify(V, SHA)
        self.launch()
        self.assertEqual(len(self.api.writes), before)
        self.assertEqual(len(self.api.runs), 1)

    def test_only_missing_platform_after_manual_review(self):
        self.launch()
        self.api.finish(failed=WIN)
        old = self.api.head
        m.close(old)
        for target, run in [(None, None), (MAC, 100), ("both", 100), (WIN, 99)]:
            with self.assertRaises(ValueError):
                self.launch(repair=target, reviewed=run)
        self.launch(repair=WIN, reviewed=100)
        self.assertEqual(self.guard(), [WIN])
        with self.assertRaises(ValueError):
            self.guard(MAC)
        self.api.finish()
        with self.assertRaises(ValueError):
            m.close(old)
        self.launch()
        self.assertEqual(len(self.api.runs), 2)

    def test_corrupt_expired_unproven_or_deleted_packages_stop(self):
        self.launch()
        self.api.finish()
        item = self.api.artifacts[0]
        for obj, changes in [(item, {"expired": True}), (item, {"digest": "sha256:" + "0"*64}),
                             (item, {"size_in_bytes": 0}), (item["workflow_run"], {"id": 9999}),
                             (self.api.jobs[100][0]["steps"][-1], {"conclusion": "failure"})]:
            with patch.dict(obj, changes), self.assertRaises(ValueError):
                self.launch()
        self.api.artifacts.clear()
        with self.assertRaises(ValueError):
            self.launch()
        self.assertEqual(len(self.api.runs), 1)

    def test_ambiguous_dispatch_error_keeps_lock(self):
        original = self.api.write

        def fail(path, method, body):
            if path.endswith("/dispatches"):
                raise TimeoutError("unknown delivery")
            return original(path, method, body)

        with patch.object(self.api, "write", fail), self.assertRaises(TimeoutError):
            self.launch()
        with self.assertRaises(ValueError):
            self.launch()
        self.assertTrue(m.state()[1]["pending"])
        self.assertFalse(self.api.runs)

    def test_previous_upload_with_missing_evidence_is_not_rebuilt(self):
        self.launch()
        self.api.finish(failed=MAC)
        self.api.jobs[100][0]["steps"][-2]["conclusion"] = "success"
        m.close(self.api.head)
        with self.assertRaises(ValueError):
            self.launch(repair=MAC, reviewed=100)
        self.assertEqual(len(self.api.runs), 1)

    def test_replayed_gui_or_deleted_run_is_not_a_new_candidate(self):
        self.launch()
        self.api.finish()
        m.close(self.api.head)
        for change in [{"id": 9999}, {"run_attempt": 2}, {"display_title": "copied"}]:
            with patch.dict(self.api.runs[0], change), self.assertRaises(ValueError):
                self.launch()
        self.api.runs.clear()
        self.api.artifacts.clear()
        with self.assertRaises(ValueError):
            self.launch()

    def test_advance_requires_the_original_parent(self):
        self.launch()
        old, old_record = m.state()
        self.api.finish()
        m.close(old)
        head = self.api.head
        with self.assertRaisesRegex(ValueError, "fast-forward"):
            m.advance(old, old_record, SHA)
        self.assertEqual(self.api.head, head)

    def test_post_claim_recheck_blocks_racing_tag(self):
        original = self.api.write

        def tag_after_claim(path, method, body):
            result = original(path, method, body)
            if path == "/git/refs":
                self.api.tags.append({"name": V, "commit": {"sha": SHA}})
            return result

        with patch.object(self.api, "write", tag_after_claim), self.assertRaises(ValueError):
            self.launch()
        self.assertTrue(m.state()[1]["pending"])
        self.assertFalse(self.api.runs)

    def lose_receipt(self):
        original = self.api.write

        def lost(path, method, body):
            result = original(path, method, body)
            if path.endswith("/dispatches"):
                raise TimeoutError("GitHub received dispatch, response lost")
            return result

        with patch.object(self.api, "write", lost), self.assertRaises(TimeoutError):
            self.launch()
        run = self.api.runs[-1]
        run.update(status="completed", conclusion="failure")
        self.api.jobs[run["id"]] = [dict(id=111, run_id=run["id"], head_sha=SHA, name="admit",
                                        status="completed", conclusion="failure", steps=[])]
        return self.api.head

    def test_lost_receipt_needs_review_of_unique_failed_admission(self):
        claim = self.lose_receipt()
        with self.assertRaises(ValueError):
            m.close(claim)
        with self.assertRaises(ValueError):
            m.recover(100, None)
        m.recover(100, claim)
        audit = m.state()[1]["denied"][0]
        self.assertEqual((audit["run"], audit["actor"], audit["sha"]), (100, m.OWNER, SHA))
        self.assertIn(claim, audit["title"])
        self.assertEqual(len(self.api.runs), 1)
        self.launch()
        self.assertEqual(self.guard(), [MAC, WIN])

    def test_recovery_rejects_ambiguous_or_untrusted_evidence(self):
        claim = self.lose_receipt()
        run = self.api.runs[0]
        for item, change in [(run, {"head_sha": "b" * 40}), (run, {"status": "queued"}),
                             (run, {"display_title": "different"}), (run, {"actor": {"login": "other"}}),
                             (self.api.jobs[100][0], {"conclusion": "success"})]:
            with self.subTest(change=change), patch.dict(item, change), self.assertRaises(ValueError):
                m.recover(100, claim)
        self.api.runs.append(dict(run, id=101))
        with self.assertRaises(ValueError):
            m.recover(100, claim)
        self.api.runs.pop()
        self.api.artifacts.append(dict(id=222, workflow_run={"id": 100}))
        with self.assertRaises(ValueError):
            m.recover(100, claim)
        self.assertEqual(claim, self.api.head)

    def test_unrelated_completed_startup_failure_and_skipped_do_not_block(self):
        for number, conclusion in [(70, "skipped"), (71, "startup_failure")]:
            self.api.runs.append(dict(id=number, status="completed", conclusion=conclusion,
                                      display_title="Earlier candidate", head_sha="c"*40))
        self.launch()
        self.assertEqual(len(self.api.runs), 3)

    def test_gui_dispatch_without_admission_can_be_reviewed_but_not_packaged(self):
        run = run_info(90, self.api.flows["milestone.yml"], "workflow_dispatch")
        run.update(display_title="PetVerse invalid gui input", conclusion="skipped")
        self.api.runs.append(run)
        self.api.jobs[90] = []
        with self.assertRaises(ValueError):
            self.launch()
        m.recover(90, None)
        self.assertEqual(len(self.api.runs), 1)
        self.launch()
        self.assertEqual(len(self.api.runs), 2)

    def test_wrong_ref_gui_is_reviewable_but_cannot_claim_pending_request(self):
        run = run_info(90, self.api.flows["milestone.yml"], "workflow_dispatch")
        run.update(display_title=f"PetVerse {V} wrong-ref", head_sha="b"*40,
                   head_branch="topic", conclusion="skipped")
        self.api.runs.append(run)
        self.api.jobs[90] = []
        with self.assertRaises(ValueError):
            self.launch()
        m.recover(90, None)
        self.assertEqual(m.state()[1]["denied"][0]["branch"], "topic")
        claim = self.lose_receipt()
        self.api.runs[-1]["head_branch"] = "topic"
        with self.assertRaises(ValueError):
            m.recover(self.api.runs[-1]["id"], claim)

    def test_denied_rerun_preserves_original_success_but_not_new_job_evidence(self):
        self.launch()
        self.api.finish()
        run = self.api.runs[0]
        self.api.attempts[100, 1] = copy.deepcopy(run)
        run.update(run_attempt=2, conclusion="skipped")
        self.api.jobs[100, 2] = [dict(id=402, run_id=100, head_sha=SHA, status="completed",
                                     conclusion="skipped", name="Package " + WIN, steps=[])]
        m.verify(V, SHA)
        self.api.jobs[100, 2][0]["conclusion"] = "success"
        with self.assertRaises(ValueError):
            m.verify(V, SHA)
        self.assertEqual(len(self.api.runs), 1)

    def test_api_failure_or_truncated_page_is_not_absence(self):
        for error in [PermissionError("forbidden"), TimeoutError("unavailable")]:
            with patch.object(m, "gh", side_effect=error), self.assertRaises(type(error)):
                self.launch()
        with patch.object(m, "gh", return_value=[{"total_count": 2, "jobs": []}]), self.assertRaises(ValueError):
            m.rows("/jobs", "jobs")
        self.assertFalse(self.api.writes)
