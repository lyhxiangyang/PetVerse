"""Launch exactly the built bundles via LaunchServices and measure their resource coalitions."""
import argparse
import contextlib
import datetime as dt
import hashlib
import json
import os
import platform
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path

from build import ROOT, CACHE, OUT, bundle, executable
from metrics import APPS, SCENES, InvalidTrial, check_verification, process_map, reduce_trial, require

PROBE = CACHE / "probe"
PROTOCOL = dict(rounds=6, warmup=12, seconds=32, interval=1, retries=2)


def text(*args):
    return subprocess.check_output(args, text=True).strip()


def write(path, obj):
    path.parent.mkdir(parents=True, exist_ok=True)
    temp = path.with_suffix(".part")
    temp.write_text(json.dumps(obj, ensure_ascii=False, separators=(",", ":")) + "\n")
    temp.replace(path)


def read(path):
    return json.loads(path.read_text())


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def utc():
    return dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")


def build_probe():
    CACHE.mkdir(exist_ok=True)
    dest = PROBE.with_suffix("." + str(os.getpid()))
    subprocess.check_call(["clang", "-O2", "-Wall", "-Wextra", "-Werror", "tools/probe.c", "-o", dest])
    dest.replace(PROBE)


def pids(app):
    return {int(s) for s in text(PROBE, "find", executable(app)).splitlines()}


def snapshot(pid):
    return json.loads(text(PROBE, "read", str(pid)))


def idle():
    for app in APPS:
        if pids(app):
            raise RuntimeError(f"{app} already open. Close it using npm run stop:{app} before testing.")


def stop(app, only=None):
    targets = pids(app)
    if only is not None:
        targets &= {only}
    groups = set()
    for pid in targets:
        with contextlib.suppress(subprocess.CalledProcessError, KeyError):
            groups.add(snapshot(pid)["group"])
        if pid in pids(app):
            with contextlib.suppress(ProcessLookupError):
                os.kill(pid, signal.SIGTERM)
    wait_closed(app, targets, groups)


def wait_closed(app, targets, groups):
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        if not (targets & pids(app)) and all(text(PROBE, "pending", str(g)) == "0" for g in groups):
            return
        time.sleep(0.15)
    raise RuntimeError(f"{app} or a launchd helper is still running")


def launch(app, args):
    if not executable(app).is_file():
        raise RuntimeError("Missing Release bundle. Run npm run build first.")
    subprocess.check_call(["/usr/bin/open", "-gn", bundle(app), "--args", *args])


def start(app, scene):
    if pids(app):
        print(f"{app} already open")
        return
    args = ["--pet-scene", scene] if scene else []
    if any(pids(other) for other in APPS if other != app):
        args.append("--pet-beside")
    launch(app, args)
    for _ in range(80):
        if pids(app):
            print(f"{app} opened. Right-click the pet or run npm run stop:{app} to quit.")
            return
        time.sleep(0.1)
    raise RuntimeError(f"Unable to launch {app}")


def wait_json(directory, name, timeout):
    deadline = time.monotonic() + timeout
    path = directory / name
    while time.monotonic() < deadline:
        if (directory / "error.json").exists():
            raise RuntimeError(f"app error: {read(directory / 'error.json')}")
        if path.exists():
            return read(path)
        time.sleep(0.05 if name == "ready.json" else 0.15)
    raise InvalidTrial(f"timeout waiting for {name}")


def run_app(app, scene, directory, cfg, check=False):
    idle()
    directory.mkdir(parents=True)
    duration = 11.5 if check else cfg["warmup"] + cfg["seconds"] + 1.5
    args = ["--pet-log", directory.resolve(), "--pet-scene", scene, "--pet-seconds", str(duration)]
    if check:
        shutil.copyfile("tools/fixtures/actions.json", directory / "fixture.json")
        args.append("--pet-check")
    pid = None
    groups = set()
    samples = []
    try:
        launch(app, args)
        ready = wait_json(directory, "ready.json", 25)
        pid = ready["pid"]
        require(pids(app) == {pid}, "unexpected or duplicate app PID")
        if check:
            time.sleep(1)
            snap = snapshot(pid)
            groups.add(snap["group"])
            process_map(app, pid, snap)
            write(directory / "ownership.json", snap)
        else:
            # The app writes no periodic telemetry. It flushes the timeline after our last sample.
            baseline = time.monotonic() + cfg["warmup"]
            for i in range(cfg["seconds"] + 1):
                time.sleep(max(0, baseline + i * cfg["interval"] - time.monotonic()))
                snap = snapshot(pid)
                groups.add(snap["group"])
                samples.append(snap)
        end = wait_json(directory, "end.json", duration + 14 if check else 18)
        wait_closed(app, {pid}, groups)
        idle()
        return dict(ready=ready, end=end, samples=samples)
    finally:
        # No broad pgrep/kill. Cleanup is limited to this workspace's app executable.
        if pids(app) and (pid is None or pid in pids(app)):
            stop(app, pid)


def verify(directory, manifest):
    for app in APPS:
        print(f"Verify {app}: AppKit input, action pack, transparent GPU readback", flush=True)
        result = run_app(app, "idle", directory / app, PROTOCOL, check=True)
        check_verification(app, result["ready"], result["end"], manifest)
    env = dict(os.environ)
    env.pop("FORCE_COLOR", None)
    subprocess.check_call(["node", "tools/compare.mjs", directory], env=env)
    print("Verified scoped actions, fallback, click, drag, menu changes and clean exit.", flush=True)


def plan():
    # Every scene order once. Each scene has three A→B and three B→A pairs.
    orders = [(0, 1, 2), (1, 2, 0), (2, 0, 1), (2, 1, 0), (1, 0, 2), (0, 2, 1)]
    jobs = []
    for r, order in enumerate(orders, 1):
        for index in order:
            for app in APPS if r % 2 else APPS[::-1]:
                jobs.append(dict(id=len(jobs) + 1, round=r, app=app, scene=SCENES[index]))
    return jobs


def metadata(manifest):
    calibration = json.loads(text(PROBE, "calibrate"))
    require(calibration["responsibility_available"] and calibration["coalition_available"],
            "unavailable macOS attribution APIs")
    display_info = json.loads(text("system_profiler", "SPDisplaysDataType", "-json"))
    display = next(s for gpu in display_info["SPDisplaysDataType"] for s in gpu["spdisplays_ndrvs"]
                   if s.get("spdisplays_main") == "spdisplays_yes")
    machine = {key: text("sysctl", "-n", key) for key in
               ("hw.model", "machdep.cpu.brand_string", "hw.ncpu", "hw.memsize",
                "hw.perflevel0.physicalcpu", "hw.perflevel1.physicalcpu")}
    machine.update(arch=platform.machine(), version=text("sw_vers", "-productVersion"),
                   build=text("sw_vers", "-buildVersion"), display=display["_spdisplays_pixels"],
                   display_mode=display["_spdisplays_resolution"])
    versions = {p: read(ROOT / "node_modules" / p / "package.json")["version"]
                for p in ("nx", "pixi.js", "@napi-rs/canvas", "esbuild")}
    versions.update(node=text("node", "-v"), npm=text("npm", "-v"), python=platform.python_version(),
                    rust=text("rustc", "-V"), cargo=text("cargo", "-V"), xcode=text("xcodebuild", "-version"),
                    sdk=text("xcrun", "--show-sdk-version"), swift=text("swiftc", "--version").splitlines()[0],
                    webkit=text("plutil", "-extract", "CFBundleVersion", "raw",
                                "/System/Library/Frameworks/WebKit.framework/Resources/Info.plist"))
    for package in (ROOT / "apps/tauri/Cargo.lock").read_text().split("[[package]]"):
        fields = package.strip().splitlines()
        if fields and fields[0].startswith("name = "):
            key = fields[0].split('"')[1]
            if key in ("tauri", "tao", "wry"):
                versions[key] = fields[1].split('"')[1]
    files = ["package-lock.json", "apps/tauri/Cargo.lock", "apps/native/main.swift",
             "apps/tauri/src/main.rs", "apps/tauri/ui/pet.js", "apps/tauri/tauri.conf.json",
             "apps/tauri/capabilities/local.json", "apps/tauri/ui/index.html", "apps/tauri/Cargo.toml",
             "shared/PetHost.m", "shared/PetPack.m", "assets/pack.json", "assets/illustration.mjs",
             "assets/draw.mjs", "tools/build.py", "tools/probe.c", "tools/run.py", "tools/metrics.py"]
    return dict(utc=utc(), machine=machine, versions=versions, calibration=calibration,
                executables={a: sha(executable(a)) for a in APPS},
                files={p: sha(Path(p)) for p in files}, manifest=manifest, protocol=PROTOCOL, plan=plan())


def measure(directory, manifest):
    meta = metadata(manifest)
    directory.mkdir(parents=True)
    write(directory / "meta.json", meta)
    print("Results:", directory.relative_to(ROOT), flush=True)
    verify(directory / "verification", manifest)
    invalid = []
    for job in meta["plan"]:
        app, scene = job["app"], job["scene"]
        stem = f'{job["id"]:02d}-{app}-{scene}'
        for attempt in range(1, PROTOCOL["retries"] + 2):
            print(f'{utc()} {job["id"]}/{len(meta["plan"])} {app} {scene} attempt {attempt}', flush=True)
            dest = CACHE / directory.name / f"{stem}-{attempt}"
            trial = None
            try:
                trial = dict(job, attempt=attempt, **run_app(app, scene, dest, PROTOCOL))
                result = reduce_trial(trial, meta)
            except InvalidTrial as exc:
                invalid.append(dict(job, attempt=attempt, reason=str(exc)))
                write(directory / "rejected.json", invalid)
                if trial:
                    write(directory / "rejected" / f"{stem}-{attempt}.json", trial)
                print("Rejected:", exc, flush=True)
                if attempt > PROTOCOL["retries"]:
                    raise
                continue
            write(directory / "raw" / f"{stem}.json", trial)
            total = result["roles"]["total"]
            print(f'  {result["fps"]:.3f} fps · {total["cpu"]:.4f}% CPU · '
                  f'{total["footprint"]:.2f} MiB · {total["count"]} processes', flush=True)
            break
    idle()
    require(meta["executables"] == {a: sha(executable(a)) for a in APPS}, "binaries changed during run")
    meta["completed_utc"] = utc()
    write(directory / "meta.json", meta)
    from report import render
    render(directory)


def main():
    os.chdir(ROOT)
    parser = argparse.ArgumentParser()
    parser.add_argument("command", choices=["start", "stop", "verify", "measure"])
    parser.add_argument("app", nargs="?", choices=APPS)
    parser.add_argument("--scene", help="common action ID or petId/actionId")
    args = parser.parse_args()
    if args.command in ("start", "stop") and not args.app:
        parser.error("specify native or tauri")
    build_probe()
    if args.command == "start":
        start(args.app, args.scene)
    elif args.command == "stop":
        stop(args.app)
        print(args.app, "stopped")
    else:
        idle()
        for app in APPS:
            subprocess.check_call(["codesign", "--verify", "--strict", bundle(app)])
        manifest = read(OUT / "frames/manifest.json")
        require(sha(OUT / "frames" / manifest["atlas"]) == manifest["sha256"], "atlas checksum mismatch")
        if args.command == "verify":
            verify(OUT / ("verify-" + utc()), manifest)
        else:
            measure(OUT / "results" / utc(), manifest)


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    main()
