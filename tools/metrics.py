"""Shared, deterministic validation and reduction of raw macOS trial data."""
from collections import defaultdict
from statistics import mean

MIB = 1024 ** 2
SCENES = ("still", "idle", "active")
APPS = ("native", "tauri")
WEBKIT = {"WebContent", "Networking", "GPU"}


class InvalidTrial(ValueError):
    pass


def require(condition, message):
    if not condition:
        raise InvalidTrial(message)


def check_window(state, check=False):
    require(state["points"] == [192, 192] and state["scale"] == 2, "window size or scale changed")
    require(all(state[k] for k in ("visible", "onSpace", "onScreen", "unoccluded", "borderless"))
            and not state["hidden"] and not state["opaque"] and state["alpha"] == 1, "window hidden or occluded")
    require(state["passThrough"] != check, "unexpected mouse event routing")
    if not check:
        require(state["thermal"] < 2, "serious thermal pressure")
        require(not state["key"] and not state["active"], "app took focus during trial")


def check_renderer(app, ready, manifest, check=False):
    r, opts = ready["renderer"], ready["options"]
    require(opts["record"] and opts["check"] == check, "incorrect instrumentation mode")
    require(r["pixels"] == [384, 384] and r["sha256"] == manifest["sha256"], "render target or atlas mismatch")
    pack = opts["pack"]
    expected = dict(manifest, actions=[])
    for action in manifest["actions"]:
        key = action["id"]
        if action["scope"] == "pet":
            if action["petId"] != manifest["petId"]:
                continue
            key = action["petId"] + "/" + key
        expected["actions"].append(dict(action, key=key))
    if check:
        require(pack["actions"][-1]["key"] == "xingyue/test-spark", "fixture absent")
        pack = dict(pack, actions=pack["actions"][:-1])
    require(pack == expected, "manifest divergence or foreign action leaked")
    if app == "tauri":
        require(r["dpr"] == 2 and r["viewport"] == [192, 192] and r["alpha"] and
                "WebGL" in r["engine"] and "PixiJS" in r["engine"], "incorrect WebView renderer")
    else:
        require("SpriteKit" in r["engine"] and "Metal" in r["engine"], "incorrect native renderer")


def check_verification(app, ready, end, manifest):
    check_renderer(app, ready, manifest, True)
    check_window(end["windows"][-1], True)
    actions = end["actions"]
    trace = end["timeline"]
    modes = trace["modes"]
    require(ready["pid"] == end["pid"] and not trace["failed"], "verification run lost its renderer")
    require([item[1] for item in modes] == ["idle", "active", "idle", "still", "active",
                                          "xingyue/test-spark", "idle", "idle"], "unexpected mode transitions")
    require(1900 <= modes[2][0] - modes[1][0] <= 2200, "click did not play a 2-second clip")
    require(any(a[1] == "drag" and abs(a[2]) >= 12 for a in actions), "drag failed to move NSWindow")
    require([a[2:] for a in actions if a[1] == "resolve"] == [
        ["active", "active"], ["xingyue/test-spark", "xingyue/test-spark"],
        ["foreign/test-spark", "idle"], ["no-such-action", "idle"]], "scope isolation or fallback failed")
    special = [(ms, tile) for ms, tile in trace["frames"] if modes[5][0] <= ms < modes[6][0]]
    require([i for _, i in special[:4]] == [11, 36, 0, 46], "nonconsecutive fixture order failed")
    require(500 <= special[3][0] - special[0][0] <= 750, "fixture FPS was ignored")


def process_map(app, pid, snap):
    group = snap["group"]
    rows = snap["processes"]
    roles = [p["role"] for p in rows]
    require(group > 0 and roles.count("main") == 1, "missing main process")
    if app == "tauri":
        require(WEBKIT <= set(roles), "WebKit component missing")
    require("Other" not in roles and "WebKitOther" not in roles, "review unknown coalition member")
    require(len({p["pid"] for p in rows}) == len(rows), "PID double counted")
    result = {}
    for p in rows:
        require(p["group"] == group and p["responsible"] == pid, "ambiguous responsibility or coalition")
        require((p["role"] == "main") == (p["pid"] == pid), "main PID mismatch")
        require("errno" not in p and p.get("footprint_bytes", 0) > 0 and p.get("rss_bytes", 0) > 0
                and p.get("start_ticks", 0) > 0, "missing counters or memory")
        require(snap["wall_ticks"] <= p["at_ticks"] <= snap["end_ticks"], "inconsistent sample time")
        result[(p["pid"], p["start_ticks"], p["role"])] = p
    return result


def time_slice(events, t0, t1, time_of):
    """Piecewise constant states in [t0, t1], including the one in force at t0."""
    before = [event for event in events if time_of(event) <= t0]
    require(before, "missing state at baseline")
    return [before[-1]] + [event for event in events if t0 < time_of(event) <= t1]


def reduce_trial(trial, meta):
    app, scene = trial["app"], trial["scene"]
    ready, end = trial["ready"], trial["end"]
    pid = ready["pid"]
    series = trial["samples"]
    cfg, cal = meta["protocol"], meta["calibration"]
    seconds = cal["numer"] / cal["denom"] / 1e9
    require(abs(cal["ratio"] - 1) < 0.01, "CPU clock calibration failed")
    check_renderer(app, ready, meta["manifest"])
    require(len(series) == cfg["seconds"] + 1, "wrong sample count")
    require(end["pid"] == pid and ready["options"]["scene"] == scene, "inconsistent app identity")
    require(not end["actions"] and not end["timeline"]["failed"], "input or rendering failure")
    require([m[1] for m in end["timeline"]["modes"]] == [scene], "scene changed during sample")
    require(len({s["group"] for s in series}) == 1, "coalition changed")
    maps = [process_map(app, pid, s) for s in series]
    require(all(m.keys() == maps[0].keys() for m in maps), "helper joined, exited or restarted")
    t0, t1 = (series[i]["epoch_ns"] / 1e6 for i in (0, -1))
    elapsed = (series[-1]["wall_ticks"] - series[0]["wall_ticks"]) * seconds
    require(t0 - ready["window"]["ms"] >= cfg["warmup"] * 1000 - 50, "warm-up was cut short")
    require(end["windows"][-1]["ms"] >= t1, "app telemetry ended too early")
    require(abs(elapsed - (t1 - t0) / 1000) < 0.08, "wall clock jumped or system slept")
    require(abs(elapsed - cfg["seconds"]) < 0.25, "duration deviates from plan")
    states = time_slice(end["windows"], t0, t1, lambda s: s["ms"])
    for state in states:
        check_window(state)
    trace = end["timeline"]
    if app == "tauri":
        doc = time_slice(trace["visibility"], t0, t1, lambda e: e[0])
        require(all(e[1] == "visible" for e in doc), "WebView became hidden")
    clip = next(a for a in ready["options"]["pack"]["actions"] if a["key"] == scene)
    target, sequence = clip["fps"], clip["frames"]
    submitted = [(ms, tile) for ms, tile in trace["frames"] if t0 < ms <= t1]
    fps = len(submitted) / elapsed
    if not target:
        require(not submitted and len(trace["frames"]) == 1 and trace["frames"][0][1] == sequence[0],
                "static scene redrew or never drew")
    else:
        require(abs(fps / target - 1) < 0.02, "frame rate deviates by 2% or more")
        require(set(i for _, i in submitted) == set(sequence), "animation skipped entire tiles")
    gaps = [b[0] - a[0] for a, b in zip(submitted, submitted[1:])]
    if gaps:
        require(min(gaps) >= 0 and max(gaps) < 500, "long frame stall or reversed timestamp")

    def cpu(a, b):
        user, system = b["user_ticks"] - a["user_ticks"], b["system_ticks"] - a["system_ticks"]
        wall = b["at_ticks"] - a["at_ticks"]
        require(user >= 0 and system >= 0 and wall > 0, "nonmonotonic CPU counters")
        return 100 * (user + system) / wall

    def stats(prev, cur):
        sums = defaultdict(lambda: dict(cpu=0.0, footprint=0.0, rss=0.0, count=0))
        for key, p in cur.items():
            value = cpu(prev[key], p)
            for name in (p["role"], "total"):
                row = sums[name]
                row["count"] += 1
                row["cpu"] += value
                row["footprint"] += p["footprint_bytes"] / MIB
                row["rss"] += p["rss_bytes"] / MIB
        return dict(sums)

    per_second = []
    for i in range(1, len(maps)):
        a, b = series[i - 1], series[i]
        dt = (b["wall_ticks"] - a["wall_ticks"]) * seconds
        require(0.80 < dt < 1.20, "irregular one-second sampling")
        require((b["end_ticks"] - b["wall_ticks"]) * seconds < 0.05, "slow process scan")
        # Renderer timestamps are epoch milliseconds; CPU always uses monotonic Mach ticks.
        updates = sum(a["epoch_ns"] < ms * 1000000 <= b["epoch_ns"] for ms, _ in submitted)
        per_second.append(dict(second=i, duration=dt, updates=updates, roles=stats(maps[i - 1], maps[i])))
    roles = stats(maps[0], maps[-1])
    for role, row in roles.items():
        for metric in ("footprint", "rss"):
            row[metric] = mean(s["roles"][role][metric] for s in per_second)
    return dict(id=trial["id"], round=trial["round"], app=app, scene=scene, elapsed=elapsed,
                fps=fps, updates=len(submitted), max_gap_ms=max(gaps, default=None),
                roles=roles, intervals=per_second)
