"""Owner-only milestone dispatch and read-only Actions admission. Standard library + gh."""

import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time
import uuid

OWNER = "lyhxiangyang"
REPO = OWNER + "/PetVerse"
BRANCH = "petverse-release-reservation"
VERSION = r"v(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}"
SHA = r"[0-9a-f]{40}"
PLATFORMS = {
    "macOS-arm64": ("macos-15", "aarch64-apple-darwin", "python3"),
    "Windows-x64": ("windows-2025", "x86_64-pc-windows-msvc", "python"),
}
NATIVE_STEPS = ("Install native Rust toolchain", "Install dependencies",
                "Build and test with Nx", "Validate native test report")
PACKAGE_STEPS = ("Check reservation", "Package and verify ZIP", "Upload ZIP", "Verify uploaded SHA-256")
TERMINAL = {"success", "failure", "cancelled", "timed_out", "skipped", "startup_failure",
            "action_required", "neutral", "stale"}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def gh(path, *, method="GET", body=None, pages=False, binary=False):
    """Never infer a repository from cwd, prompt for credentials or retry a write."""
    endpoint = "user" if path == "user" else f"repos/{REPO}{path}"
    cmd = ["gh", "api", "--hostname", "github.com", "-H", "X-GitHub-Api-Version: 2026-03-10",
           "--method", method, endpoint]
    if pages:
        cmd += ["--paginate", "--slurp"]
    if body is not None:
        cmd += ["--input", "-"]
    data = subprocess.check_output(cmd, input=json.dumps(body).encode() if body is not None else None,
                                   env={**os.environ, "GH_PROMPT_DISABLED": "1"}, timeout=120)
    return data if binary else json.loads(data)


def rows(path, key=None):
    pages = gh(path + ("&" if "?" in path else "?") + "per_page=100", pages=True)
    require(isinstance(pages, list) and pages, f"No API pages for {path}")
    result = []
    for page in pages:
        items = page[key] if key else page
        require(isinstance(items, list), f"Invalid API page for {path}")
        result.extend(items)
    if key:
        require(all(p["total_count"] == len(result) for p in pages)
                and len({r["id"] for r in result}) == len(result), f"Incomplete API snapshot for {path}")
    return result


def repository(local):
    repo = gh("")
    require(repo["full_name"] == REPO and repo["owner"]["login"] == OWNER and
            repo["visibility"] == "public" and repo["private"] is False and
            repo["default_branch"] == "master" and not repo["archived"], "Unexpected repository")
    if local:
        user = gh("user")
        require(user["login"] == OWNER and user["id"] == repo["owner"]["id"] and
                repo["permissions"]["admin"] is True, "Only the repository owner can issue commands")


def workflow(file):
    result = gh(f"/actions/workflows/{file}")
    require(result["path"] == f".github/workflows/{file}" and result["state"] == "active",
            f"Missing or disabled {file}")
    return result


def check_origin(run, flow, sha, event, *, require_master=True):
    require(run["workflow_id"] == flow["id"] and run["path"] == flow["path"] and
            run["repository"]["full_name"] == run["head_repository"]["full_name"] == REPO and
            run["event"] == event and (not require_master or run["head_branch"] == "master") and
            run["head_sha"] == sha,
            "Wrong workflow, event or source commit")


def jobs(run):
    return rows(f"/actions/runs/{run['id']}/attempts/{run['run_attempt']}/jobs", "jobs")


def passed(job, run, os_label, steps):
    require(job["run_id"] == run["id"] and job["head_sha"] == run["head_sha"] and
            job["status"] == "completed" and job["conclusion"] == "success" and
            job["labels"] == [os_label], f"Invalid job: {job['name']}")
    for name in steps:
        matching = [s for s in job["steps"] if s["name"] == name]
        require(len(matching) == 1 and matching[0]["status"] == "completed" and
                matching[0]["conclusion"] == "success", f"Unverified step: {name}")


def check_master(version, sha):
    require(re.fullmatch(VERSION, version) and re.fullmatch(SHA, sha), "Expected vX.Y.Z and full SHA")
    head = gh("/git/ref/heads/master")
    require(head["ref"] == "refs/heads/master" and head["object"]["sha"] == sha, "master has moved")
    package = gh(f"/contents/package.json?ref={sha}")
    require(package["encoding"] == "base64" and
            json.loads(base64.b64decode(package["content"]))["version"] == version[1:],
            "Version does not match package.json")
    for tag in rows("/tags"):
        require(tag["name"] != version and tag["commit"]["sha"] != sha, "Version or SHA already tagged")
    for release in rows("/releases"):
        require(release["tag_name"] != version and release["target_commitish"] != sha,
                "Version or SHA already released or drafted")
    flow = workflow("checks.yml")
    runs = rows(f"/actions/workflows/{flow['id']}/runs?branch=master&event=push&head_sha={sha}",
                "workflow_runs")
    require(runs, "No master push checks")
    run = max(runs, key=lambda r: r["run_number"])
    check_origin(run, flow, sha, "push")
    require(run["status"] == "completed" and run["conclusion"] == "success", "Checks not successful")
    results = jobs(run)
    for label, _, _ in PLATFORMS.values():
        native = [job for job in results if job["name"] == "Native " + label]
        require(len(native) == 1, f"Expected one native job for {label}")
        passed(native[0], run, label, NATIVE_STEPS)


def state():
    refs = gh(f"/git/matching-refs/heads/{BRANCH}")
    require(isinstance(refs, list), "Unknown reservation state")
    if not refs:
        return None, {"format": 1, "pending": None, "active": False, "history": []}
    require(len(refs) == 1 and refs[0]["ref"] == "refs/heads/" + BRANCH, "Unexpected reservation ref")
    oid = refs[0]["object"]["sha"]
    commit = gh(f"/git/commits/{oid}")
    record = json.loads(commit["message"])
    require(record["format"] == 1 and isinstance(record["history"], list) and
            type(record["active"]) is bool and (record["pending"] is None or
            (isinstance(record["pending"], dict) and record["pending"] and not record["active"])),
            "Unrecognized reservation record")
    return oid, record


def advance(old, record, master):
    # A new commit with exactly one parent makes sibling updates non-fast-forward.
    # Never delete or force a ref: even two concurrent closes cannot clear a later owner.
    parent = old or master
    tree = gh(f"/git/commits/{parent}")["tree"]["sha"]
    identity = {"name": OWNER, "email": f"23033852+{OWNER}@users.noreply.github.com"}
    commit = gh("/git/commits", method="POST",
                body={"tree": tree, "parents": [parent], "author": identity, "committer": identity,
                      "message": json.dumps(record, sort_keys=True, separators=(",", ":"))})
    new = commit["sha"]
    require(re.fullmatch(SHA, new), "Missing reservation commit")
    if old:
        result = gh(f"/git/refs/heads/{BRANCH}", method="PATCH", body={"sha": new, "force": False})
    else:
        result = gh("/git/refs", method="POST", body={"ref": "refs/heads/" + BRANCH, "sha": new})
    require(result["object"]["sha"] == new and state() == (new, record), "Reservation changed")
    return new


def filename(version, sha, platform):
    return f"PetVerse-{version}-{platform}-{sha}.zip"


def verify_artifact(artifact, run, platform, version, sha):
    origin = artifact["workflow_run"]
    require(artifact["name"] == filename(version, sha, platform) and artifact["expired"] is False and
            origin["id"] == run["id"] and origin["head_branch"] == "master" and
            origin["head_sha"] == sha and origin["repository_id"] == origin["head_repository_id"] ==
            run["repository"]["id"], "Expired or unrelated package")
    data = gh(f"/actions/artifacts/{artifact['id']}/zip", binary=True)
    digest = "sha256:" + hashlib.sha256(data).hexdigest()
    require(0 < len(data) == artifact["size_in_bytes"] and artifact["digest"] == digest,
            "Artifact size or SHA-256 mismatch")
    print(f"Verified {platform} {digest} https://github.com/{REPO}/actions/runs/{run['id']}/artifacts/{artifact['id']}")


def milestone_runs(current=None):
    flow = workflow("milestone.yml")
    runs = rows(f"/actions/workflows/{flow['id']}/runs", "workflow_runs")
    for run in runs:
        if run["id"] != current:
            require(run["status"] == "completed" and run["conclusion"] in TERMINAL,
                    f"Milestone run {run['id']} is in flight or unresolved")
    return flow, {run["id"]: run for run in runs}


def not_admitted(run):
    """Require positive evidence that this attempt never entered a package job."""
    require(run["status"] == "completed" and run["conclusion"] in TERMINAL, "Not terminal")
    results = jobs(run)
    require(results or run["conclusion"] in {"startup_failure", "skipped", "cancelled"},
            "Missing admission evidence")
    for job in results:
        require(job["run_id"] == run["id"] and job["head_sha"] == run["head_sha"] and
                job["status"] == "completed", "Wrong admission evidence")
        if job["name"] == "admit" and run["head_branch"] == "master":
            require(job["conclusion"] in {"failure", "cancelled", "timed_out", "skipped", "startup_failure"}
                    and not any(s["name"] in PACKAGE_STEPS for s in job["steps"]), "Admission succeeded")
        else:
            require(job["conclusion"] == "skipped" and
                    all(s["conclusion"] == "skipped" for s in job["steps"]), "A package job ran")


def first_attempt(run):
    # Rerunning even one failed job changes the top-level attempt and conclusion.
    # Disregard only demonstrably denied attempts. Never credit their results.
    for number in range(run["run_attempt"] - 1, 0, -1):
        not_admitted(run)
        earlier = gh(f"/actions/runs/{run['id']}/attempts/{number}")
        require(earlier["run_attempt"] == number and earlier["status"] == "completed" and
                earlier["conclusion"] in TERMINAL and all(earlier[k] == run[k] for k in
                ("id", "head_sha", "workflow_id", "path", "event", "head_branch", "display_title")),
                "Mismatched run attempt")
        run = earlier
    return run


def rejection(run):
    not_admitted(run)
    require(not rows(f"/actions/runs/{run['id']}/artifacts", "artifacts"), "Run has artifacts")
    return dict(run=run["id"], sha=run["head_sha"], branch=run["head_branch"], actor=run["actor"]["login"],
                title=run["display_title"])


def recover(number, expected):
    """Record an owner-reviewed, unadmitted dispatch. This cannot authorize a build."""
    repository(local=True)
    oid, record = state()
    pending = record["pending"]
    require(not record["active"] and expected == (oid if pending else None),
            "Wrong pending reservation or a batch is still active")
    flow, runs = milestone_runs()
    run = first_attempt(runs[number])
    require(re.fullmatch(SHA, run["head_sha"]) and run["run_attempt"] == 1, "Invalid dispatch identity")
    # A mistaken GUI dispatch can target a different ref. It may only be
    # recorded as denied, never matched to a pending claim or a build.
    check_origin(run, flow, run["head_sha"], "workflow_dispatch", require_master=pending is not None)
    denied = record.setdefault("denied", [])
    require(not any(r["run"] == number for r in record["history"] + denied), "Already recorded")
    if pending:
        matches = [r["id"] for r in runs.values() if oid in r["display_title"].split()]
        require(matches == [number] and run["head_sha"] == pending["sha"] and
                run["actor"]["login"] == run["triggering_actor"]["login"] == OWNER and
                run["display_title"] == f"PetVerse {pending['version']} {pending['sha']} {oid}",
                "Unbound run does not uniquely match the pending claim")
    denied.append(rejection(run))
    require(not any(a["workflow_run"]["id"] == number for a in rows("/actions/artifacts", "artifacts")),
            "Repository still lists an artifact for this run")
    record["pending"] = None
    advance(oid, record, oid or gh("/git/ref/heads/master")["object"]["sha"])
    print(f"Reviewed unadmitted run {number}; no packages authorized")


def plan(record, version, sha, repair=None, reviewed=None, current=None, platform=None):
    """Accept only artifacts linked to an owner's exact dispatch receipt and successful job."""
    check_master(version, sha)
    flow, runs = milestone_runs(current)
    history = [r for r in record["history"] if r["version"] == version or r["sha"] == sha]
    issued = {r["run"]: r for r in history}
    require(len(issued) == len(history) and issued.keys() <= runs.keys(), "Missing or duplicate run history")
    denied = {r["run"]: r for r in record.get("denied", [])}
    for run in runs.values():
        if run["head_sha"] == sha or version in run["display_title"].split():
            if run["id"] in denied:
                require(rejection(first_attempt(run)) == denied[run["id"]], "Changed review evidence")
                continue
            require(run["id"] in issued, "Unrecognized milestone run for version or SHA")
    artifacts = rows("/actions/artifacts", "artifacts")
    relevant = []
    for item in artifacts:
        origin = item["workflow_run"]
        if (origin["head_sha"] == sha or item["name"].startswith(f"PetVerse-{version}-")
                or item["name"].endswith(f"-{sha[:8]}.zip") or origin["id"] in issued):
            require(origin["id"] in issued, "Package without a matching dispatch receipt")
            relevant.append(item)
    verified = set()
    for request in history:
        run = runs[request["run"]]
        if run["id"] != current:
            run = runs[request["run"]] = first_attempt(run)
        require(request["sha"] == sha and request["version"] == version, "Version or SHA already reserved")
        check_origin(run, flow, sha, "workflow_dispatch")
        require(run["run_attempt"] == 1 and run["actor"]["login"] == run["triggering_actor"]["login"] ==
                OWNER and run["display_title"] == f"PetVerse {version} {sha} {request['claim']}",
                "Unauthorized, replayed or mismatched run")
        files = [item for item in relevant if item["workflow_run"]["id"] == run["id"]]
        if run["id"] == current:
            require(run["status"] == "in_progress" and request == history[-1], "Wrong active run")
            names = {filename(version, sha, p) for p in request["platforms"] if p != platform}
            require(len(files) == len({a["name"] for a in files}) and
                    all(a["name"] in names for a in files), "Duplicate platform upload")
            continue
        results = jobs(run)
        for target in request["platforms"]:
            matching = [j for j in results if j["name"] == "Package " + target]
            require(len(matching) <= 1, "Duplicate platform jobs")
            if not matching or matching[0]["conclusion"] != "success":
                require(run["conclusion"] != "success" and (not matching or
                        matching[0]["conclusion"] in {"failure", "cancelled", "timed_out", "skipped"}),
                        "Ambiguous platform result")
                if matching:
                    require(not any(s["name"] == "Upload ZIP" and s["conclusion"] == "success"
                                    for s in matching[0]["steps"]), "Previous upload needs investigation")
                continue
            passed(matching[0], run, PLATFORMS[target][0], NATIVE_STEPS + PACKAGE_STEPS)
            found = [a for a in files if a["name"] == filename(version, sha, target)]
            require(len(found) == 1 and target not in verified, "Missing or duplicate package")
            verify_artifact(found[0], run, target, version, sha)
            files.remove(found[0])
            verified.add(target)
        require(not files, "Unverified upload exists; inspect before continuing")
    previous = [r for r in history if r["run"] != current]
    missing = [p for p in PLATFORMS if p not in verified]
    if not missing:
        require(not current and not repair, "Both packages already exist")
        return []
    if previous:
        last = previous[-1]["run"]
        expected = "both" if len(missing) == 2 else missing[0]
        require(runs[last]["conclusion"] != "success" and reviewed == last and repair == expected,
                f"Investigate run {last} first; repair must name only {expected}")
    else:
        require(repair is None and reviewed is None, "No failed run to repair")
    return missing


def verify(version, sha):
    repository(local=True)
    _, record = state()
    require(record["pending"] is None and not plan(record, version, sha), "Incomplete milestone")


def start(version, sha, repair, reviewed):
    repository(local=True)
    old, record = state()
    require(record["pending"] is None, f"Unresolved reservation {old}")
    platforms = plan(record, version, sha, repair, reviewed)
    if not platforms:
        return  # Reuse both verified links, no write and no dispatch.
    require(not record["active"], f"Close existing reservation {old} after review")
    request = dict(version=version, sha=sha, platforms=platforms, repair=repair, reviewed=reviewed)
    record["pending"] = dict(request, nonce=uuid.uuid4().hex)
    claim = advance(old, record, sha)
    print(f"Pending reservation {claim}", flush=True)
    require(plan(record, version, sha, repair, reviewed) == platforms and state() == (claim, record),
            "State changed after reservation")
    # API 2026-03-10 returns an exact run ID. Never guess from the newest run.
    receipt = gh("/actions/workflows/milestone.yml/dispatches", method="POST",
                 body={"ref": "master", "inputs": {"version": version, "sha": sha, "claim": claim}})
    run = receipt["workflow_run_id"]
    require(type(run) is int and run > 0, "Missing dispatch receipt; inspect the reservation")
    record["history"].append(dict(request, claim=claim, run=run))
    record.update(pending=None, active=True)
    lock = advance(claim, record, sha)
    print(f"https://github.com/{REPO}/actions/runs/{run}\nActive reservation {lock}")


def close(expected):
    repository(local=True)
    oid, record = state()
    require(oid == expected and (record["active"] or record["pending"]), "Not the current reservation")
    _, runs = milestone_runs()
    if record["active"]:
        require(record["history"][-1]["run"] in runs, "Bound run not found")
    else:
        require(not any(oid in r["display_title"].split() for r in runs.values()),
                "A dispatch exists for this claim; inspect it and use recover")
    record.update(active=False, pending=None)
    advance(oid, record, None)
    print("Reservation closed; dispatch history preserved")


def guard(platform=None):
    """A default read-only Actions token can check a receipt but never issue one."""
    env = os.environ
    require(env["GITHUB_ACTIONS"] == "true" and env["GITHUB_EVENT_NAME"] == "workflow_dispatch"
            and env["GITHUB_SERVER_URL"] == "https://github.com" and env["RUNNER_ENVIRONMENT"] == "github-hosted"
            and env["GITHUB_WORKFLOW_REF"] == f"{REPO}/.github/workflows/milestone.yml@refs/heads/master"
            and env["GITHUB_WORKFLOW_SHA"] == env["GITHUB_SHA"]
            and env["GITHUB_REPOSITORY"] == REPO and env["GITHUB_REF"] == "refs/heads/master"
            and env["GITHUB_ACTOR"] == env["GITHUB_TRIGGERING_ACTOR"] == OWNER
            and env["GITHUB_RUN_ATTEMPT"] == "1", "Unauthorized workflow context or re-run")
    inputs = json.loads(Path(env["GITHUB_EVENT_PATH"]).read_text(encoding="utf-8"))["inputs"]
    version, sha, claim = inputs["version"], inputs["sha"], inputs["claim"]
    run = int(env["GITHUB_RUN_ID"])
    require(sha == env["GITHUB_SHA"] == subprocess.check_output(
        ["git", "rev-parse", "HEAD"], text=True).strip(), "Wrong workflow checkout")
    repository(local=False)
    # A fast hosted runner may start before the CLI records GitHub's dispatch response.
    for _ in range(15):
        oid, record = state()
        if oid != claim or not record["pending"]:
            break
        time.sleep(2)
    require(record["active"] and not record["pending"], "No active dispatch receipt")
    request = record["history"][-1]
    require((request["claim"], request["run"], request["version"], request["sha"]) ==
            (claim, run, version, sha), "Reservation belongs to another request or run")
    targets = plan(record, version, sha, request["repair"], request["reviewed"], run, platform)
    require(targets == request["platforms"] and state() == (oid, record), "Stale or changed reservation")
    if platform is not None:
        require(platform in targets, "Platform not approved")
    else:
        include = []
        for target in targets:
            label, rust, python = PLATFORMS[target]
            include.append(dict(platform=target, os=label, target=rust, python=python))
        with open(env["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
            print("matrix=" + json.dumps({"include": include}), file=output)
    return version, sha


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    launch = commands.add_parser("start")
    launch.add_argument("version")
    launch.add_argument("sha")
    launch.add_argument("--repair", choices=[*PLATFORMS, "both"])
    launch.add_argument("--reviewed-run", type=int)
    inspect = commands.add_parser("verify")
    inspect.add_argument("version")
    inspect.add_argument("sha")
    commands.add_parser("status")
    commands.add_parser("close").add_argument("reservation")
    review = commands.add_parser("recover")
    review.add_argument("run", type=int)
    review.add_argument("--reservation")
    commands.add_parser("guard").add_argument("platform", choices=PLATFORMS, nargs="?")
    args = parser.parse_args()
    if args.command == "guard":
        guard(args.platform)
        return
    require("GITHUB_ACTIONS" not in os.environ, "Owner commands must run outside Actions")
    if args.command == "start":
        start(args.version, args.sha, args.repair, args.reviewed_run)
    elif args.command == "verify":
        verify(args.version, args.sha)
    elif args.command == "close":
        close(args.reservation)
    elif args.command == "recover":
        recover(args.run, args.reservation)
    else:
        repository(local=True)
        head, record = state()
        print("Reservation head:", head, json.dumps(record, indent=2))


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, TypeError, IndexError, OSError, subprocess.SubprocessError) as error:
        sys.exit(f"Stopped: {error}")
