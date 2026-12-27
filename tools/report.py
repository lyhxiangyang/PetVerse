"""Recompute the Chinese report strictly from local evidence; no running apps needed."""
import argparse
import csv
import datetime as dt
import hashlib
import json
import math
from collections import Counter
from pathlib import Path
from statistics import mean, stdev

from metrics import APPS, SCENES, check_verification, reduce_trial, require

ROOT = Path(__file__).resolve().parents[1]
LABELS = {"still": "静止", "idle": "待机", "active": "活跃"}
APP = {"native": "A", "tauri": "B"}
ROLES = {"main": "主进程", "WebContent": "WebContent", "GPU": "GPU", "Networking": "Networking",
         "AudioSandbox": "AudioSandbox", "MetalCompiler": "MetalCompiler", "total": "合计"}


def read(path):
    return json.loads(path.read_text())


def percentile(values, fraction):
    return sorted(values)[math.ceil(fraction * len(values)) - 1]


def summary(items):
    return {"mean": mean(items), "sd": stdev(items) if len(items) > 1 else None,
            "min": min(items), "max": max(items)}


def val(value, digits):
    if value is None:
        return "—"
    if 0 < value < 0.5 * 10 ** (-digits):
        return "<" + f"{10 ** (-digits):.{digits}f}"
    return f"{value:.{digits}f}"


def spread(series, digits=2, signed=False):
    center, sd = series["mean"], series["sd"]
    prefix = "+" if signed and center > 0 else ""
    return prefix + val(center, digits) + " ± " + val(sd, digits)


def rows_to_csv(path, rows):
    with path.open("w", encoding="utf-8-sig", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def table(headers, rows):
    def line(cells):
        return "| " + " | ".join(str(c) for c in cells) + " |"
    return "\n".join([line(headers), line(["---"] + ["---:"] * (len(headers) - 1)),
                      *(line(row) for row in rows)])


def aggregate(results):
    stats = {}
    for scene in SCENES:
        pairs = {}
        for app in APPS:
            runs = [r for r in results if (r["app"], r["scene"]) == (app, scene)]
            pairs[app] = {r["round"]: r["roles"]["total"] for r in runs}
            for role in ROLES:
                present = [r for r in runs if role in r["roles"]]
                if not present:
                    continue
                samples = [s["roles"][role] for r in present for s in r["intervals"]]
                row = dict(rounds=len(present), intervals=len(samples))
                for m in ("cpu", "footprint", "rss"):
                    row[m] = summary([r["roles"][role][m] for r in present])
                    row[m]["p95"] = percentile([s[m] for s in samples], 0.95)
                    row[m]["sample_sd"] = stdev(s[m] for s in samples)
                row["fps"] = summary([r["fps"] for r in present])
                stats[scene, app, role] = row
        require(pairs["tauri"].keys() == pairs["native"].keys(), "incomplete pairs")
        deltas = {}
        for metric in ("cpu", "footprint", "rss"):
            values = [pairs["tauri"][n][metric] - pairs["native"][n][metric] for n in pairs["native"]]
            deltas[metric] = dict(summary(values), higher=sum(v > 0 for v in values))
        stats[scene, "delta", "total"] = deltas
    return stats


def paired_rows(results):
    """Keep run IDs so the reader can trace each difference back to both JSON files."""
    groups = {}
    for result in results:
        groups.setdefault((result["round"], result["scene"]), {})[result["app"]] = result
    for (number, scene), pair in groups.items():
        a, b = pair["native"], pair["tauri"]
        row = dict(round=number, scene=scene, first="native" if a["id"] < b["id"] else "tauri",
                   native_id=a["id"], tauri_id=b["id"])
        for field, unit in (("cpu", "cpu_pct"), ("footprint", "footprint_MiB"), ("rss", "rss_MiB")):
            x, y = a["roles"]["total"][field], b["roles"]["total"][field]
            row["native_" + unit], row["tauri_" + unit] = x, y
            row["delta_" + ("cpu_pp" if field == "cpu" else unit)] = y - x
        yield row


def export_csv(directory, results, stats):
    by_round, by_second, aggregates = [], [], []
    for r in results:
        job = {k: r[k] for k in ("id", "round", "app", "scene")}
        for name in ROLES:
            if name not in r["roles"]:
                continue
            def measures(row):
                return dict(role=name, processes=row["count"], cpu_pct=row["cpu"],
                            footprint_MiB=row["footprint"], rss_MiB=row["rss"])
            by_round.append(dict(job, seconds=r["elapsed"], updates=r["updates"], fps=r["fps"],
                                 max_gap_ms=r["max_gap_ms"], **measures(r["roles"][name])))
            for interval in r["intervals"]:
                by_second.append(dict(job, second=interval["second"], seconds=interval["duration"],
                                      updates=interval["updates"], **measures(interval["roles"][name])))
    for (scene, app, role), row in stats.items():
        if app == "delta":
            continue
        record = dict(scene=scene, app=app, role=role, rounds=row["rounds"], intervals=row["intervals"])
        for key, unit in (("cpu", "cpu_pct"), ("footprint", "footprint_MiB"), ("rss", "rss_MiB"), ("fps", "fps")):
            record.update({unit + "_" + k: v for k, v in row[key].items()})
        aggregates.append(record)
    rows_to_csv(directory / "rounds.csv", by_round)
    rows_to_csv(directory / "paired.csv", list(paired_rows(results)))
    rows_to_csv(directory / "intervals.csv", by_second)
    rows_to_csv(directory / "summary.csv", aggregates)


def load_evidence(directory):
    meta = read(directory / "meta.json")
    cfg, plan = meta["protocol"], meta["plan"]
    require("completed_utc" in meta, "benchmark did not finish")
    require(cfg["rounds"] >= 3 and cfg["seconds"] >= 30 and cfg["interval"] == 1, "invalid test duration")
    expected = {(r, app, scene) for r in range(1, cfg["rounds"] + 1) for app in APPS for scene in SCENES}
    require(len(expected) == len(plan) and {(j["round"], j["app"], j["scene"]) for j in plan} == expected,
            "schedule has a missing or duplicate case")
    raw = [read(p) for p in sorted((directory / "raw").glob("*.json"))]
    require(len(raw) == len(plan), "missing raw records")
    results = []
    last_end = 0
    for trial, job in zip(raw, plan):
        require(all(trial[k] == v for k, v in job.items()), "trial does not match the planned order")
        require(trial["ready"]["window"]["ms"] > last_end, "overlapping app sessions")
        last_end = trial["end"]["windows"][-1]["ms"]
        results.append(reduce_trial(trial, meta))
    proof = directory / "verification"
    for app in APPS:
        check_verification(app, read(proof / app / "ready.json"), read(proof / app / "end.json"), meta["manifest"])
    pixels = read(proof / "pixels.json")
    require([r["tile"] for r in pixels] == [0, 11, 16, 36, 46], "incomplete render proof")
    for pair in pixels:
        require(pair["betweenRenderers"]["mae"] < 1.2, "renderers differ")
        for app in APPS:
            file = proof / app / f'tile-{pair["tile"]:02d}.png'
            require(pair[app]["png"] == hashlib.sha256(file.read_bytes()).hexdigest(), "proof image changed")
    rejects = read(directory / "rejected.json") if (directory / "rejected.json").exists() else []
    return meta, raw, results, pixels, rejects


def localtime(raw):
    value = dt.datetime.strptime(raw, "%Y%m%dT%H%M%SZ").replace(tzinfo=dt.timezone.utc)
    return value.astimezone(dt.timezone(dt.timedelta(hours=8))).strftime("%Y-%m-%d %H:%M:%S")


def visibility_note(raw):
    """Explain initial occlusion notifications separately from the timed measurement."""
    margins, pre_visible, focus = [], Counter(), 0
    for trial in raw:
        start = trial["samples"][0]["epoch_ns"] / 1e6
        windows = trial["end"]["windows"]
        focus += sum(bool(w["key"] or w["active"]) for w in windows)
        prior = [w for w in windows if w["ms"] <= start]
        last_occluded = max((i for i, w in enumerate(prior) if not w["unoccluded"]), default=-1)
        if last_occluded >= 0:
            pre_visible[APP[trial["app"]]] += 1
        margins.append((start - prior[last_occluded + 1]["ms"]) / 1000)
    lead = ""
    if pre_visible:
        count = "、".join(f"{app} 有 {n} 次" for app, n in pre_visible.items())
        lead = f"预热期间，{count}启动曾短暂等待 AppKit 报告窗口可见。"
    minimum = math.floor(min(margins) * 100) / 100
    period = "计量时段" if focus else "预热和计量时段"
    return (f"{lead}首次采样前，每个窗口的可见状态已保持至少 {minimum:.2f} 秒。"
            f"采样时没有窗口被标为隐藏。{period}内没有应用激活或窗口取得键盘焦点的记录。")


def observations(directory, raw, results):
    notes = []
    ranges = []
    for app in APPS:
        values = [r["roles"]["total"]["footprint"] for r in results
                  if r["scene"] == "still" and r["app"] == app]
        ranges.append(f"{APP[app]} 为 {min(values):.1f}–{max(values):.1f} MiB")
    notes.append(("p", "静止时两端均未提交新动画帧，内存仍有波动。按每轮平均占用计算，"
                  + "，".join(ranges) + "。"))
    # Document isolated service activity instead of trimming high observations.
    peaks = []
    for run in results:
        if run["app"] != "tauri" or run["scene"] != "still":
            continue
        trace = [row["roles"]["GPU"] for row in run["intervals"]]
        for i in range(1, len(trace) - 1):
            lo, mid, hi = (p["footprint"] for p in trace[i - 1:i + 2])
            peaks.append((mid - max(lo, hi), run["id"], i + 1, lo, mid, hi))
    if peaks and max(peaks)[0] > 10:
        _, job, second, lo, mid, hi = max(peaks)
        notes.append(("p", f"例如第 {job} 次启动时，B 的静止场景没有新动画帧。"
                      f"在第 {second} 个采样区间结束时，GPU 服务占用从上一秒的 {lo:.1f} MiB "
                      f"升至 {mid:.1f} MiB，下一秒回到 {hi:.1f} MiB。这三个观测点均计入统计。"))
    context = directory / "context.jsonl"
    if context.is_file():
        points = [json.loads(s) for s in context.read_text().splitlines() if s]
        levels = Counter(v["pressure_flag"] for v in points)
        names = {1: "正常", 2: "警告", 4: "严重", None: "不可用"}
        labels = "、".join(f"{names.get(k, str(k))} {v} 次" for k, v in levels.items())
        covered = [t["id"] for t in raw if any(t["samples"][0]["epoch_ns"] <= p["epoch_ns"]
                   <= t["samples"][-1]["epoch_ns"] for p in points)]
        if covered:
            notes.append(("p", f"从第 {min(covered)} 次启动起，额外每约 10 秒抽查一次全机内存压力，"
                         f"记录到{labels}。这些抽查包含运行间隙，未覆盖更早的样本，不能直接解释某次峰值。"
                         "这组结果反映当时的实际负载，机器空闲时数值可能变化。"
                         "抽查原值见 `context.jsonl`，字段见 [XNU 读取接口](https://github.com/apple-oss-distributions/xnu/blob/main/bsd/kern/kern_memorystatus_notify.c#L1754-L1768)与[压力标志](https://github.com/apple-oss-distributions/libdispatch/blob/main/dispatch/source.h#L234-L236)。"))
    return notes


def reproduction_note(directory, meta, pixels):
    path = directory / "reproduction.json"
    if not path.is_file():
        return []
    record = read(path)
    require(all(record["sources"][k] == v for k, v in meta["files"].items()), "rebuild source mismatch")
    require(record["assets"]["out/frames/stars.png"] == meta["manifest"]["sha256"], "rebuild atlas mismatch")
    require(record["verification_rgba_sha256"] == {str(p["tile"]): p["native"]["rgba"] for p in pixels},
            "rebuild frame mismatch")
    binaries = record["executables"]
    for app in APPS:
        require(binaries[app]["baseline_sha256"] == meta["executables"][app], "wrong reference binary")
    differences = []
    for app, item in binaries.items():
        if item["baseline_sha256"] == item["rebuild_sha256"]:
            differences.append(f"{APP[app]} 的可执行文件完全一致")
        else:
            regions = item["regions"]
            differences.append(f'{APP[app]} 的 Mach-O 构建标识相差 {regions["LC_UUID"]["differing_bytes"]} 字节，'
                               f'签名区相差 {regions["LC_CODE_SIGNATURE"]["differing_bytes"]} 字节，'
                               f'其他位置相差 {item["other_differing_bytes"]} 字节')
    return [("p", f'实测后用干净源码副本和已下载的锁定依赖离线重建。核对了 {len(record["sources"])} 份输入，'
                  '图集、前端及两端读回的 5 组画面完全一致，动作核验再次通过。'
                  + "。".join(differences) + "。比对结果见 `reproduction.json`，性能统计均取自原测量产物。")]


def paragraphs(meta, raw, results, pixels, rejects, stats, notes=(), reproduction=()):
    cfg, machine, v = meta["protocol"], meta["machine"], meta["versions"]
    summary_rows, perf_rows, detail_rows = [], [], []
    for scene in SCENES:
        a, b, diff = [stats[scene, app, "total"] for app in (*APPS, "delta")]
        summary_rows.append([LABELS[scene], *(spread(row["cpu"], 3, row is diff) for row in (a, b, diff)),
                             *(spread(row["footprint"], 1, row is diff) for row in (a, b, diff))])
        perf_rows.append([LABELS[scene], *(spread(row["fps"], 3) for row in (a, b)),
                          *(val(row["cpu"]["p95"], 3) for row in (a, b)),
                          *(spread(row["rss"], 1) for row in (a, b))])
    for app in APPS:
        for role, label in ROLES.items():
            cells = [APP[app] + " " + label]
            for scene in SCENES:
                row = stats.get((scene, app, role))
                if not row:
                    cells.extend(["—", "—"])
                    continue
                count = "" if row["rounds"] == cfg["rounds"] else f' ({row["rounds"]} 轮)'
                cells.extend([val(row["cpu"]["mean"], 4) + count, val(row["footprint"]["mean"], 2)])
            if any(c != "—" for c in cells[1:]):
                detail_rows.append(cells)

    a, b = (stats["active", app, "total"] for app in APPS)
    preferences = [metric for metric in ("cpu", "footprint")
                   if all(stats[scene, "delta", "total"][metric]["mean"] > 0 for scene in SCENES)]
    lead = ("本机三种场景中，原生版的平均 CPU 和内存占用均较低。若首版聚焦 macOS 常驻桌宠，建议先用原生版。"
            if len(preferences) == 2 else "三种场景的差异见下表。选型时应优先看用户最常停留的场景。")
    intro = (f'{lead}活跃时，A 的 CPU 均值为 {a["cpu"]["mean"]:.2f}%，B 为 {b["cpu"]["mean"]:.2f}%。'
             f'两端的平均物理内存占用分别为 {a["footprint"]["mean"]:.1f} 和 {b["footprint"]["mean"]:.1f} MiB。')
    all_snaps = [s for t in raw for s in t["samples"]]
    excluded = [s["unrelated_webkit"] for s in all_snaps]
    web = [p for s in all_snaps for p in s["processes"] if p["role"] in ("WebContent", "Networking", "GPU")]
    ppids = sorted({p["ppid"] for p in web})
    pid_note = "、".join(map(str, ppids))
    cal = meta["calibration"]
    periods = [s["duration"] for r in results for s in r["intervals"]]
    gap = max(r["max_gap_ms"] or 0 for r in results if r["scene"] == "active")
    thermal = sorted({s["thermal"] for r in raw for s in r["end"]["windows"]})
    power = sorted({s["lowPower"] for r in raw for s in r["end"]["windows"]})
    windows = [s for r in raw for s in r["end"]["windows"]]
    changed = max(p["betweenRenderers"]["changed"] for p in pixels)
    source_changed = max(p[app]["vsAsset"]["changed"] for p in pixels for app in APPS)
    ranges = [(scene, min(r["fps"] for r in results if r["scene"] == scene),
                       max(r["fps"] for r in results if r["scene"] == scene)) for scene in SCENES]
    fps_text = "，".join(f"{LABELS[s]} {lo:.3f}" if round(lo, 3) == round(hi, 3)
                        else f"{LABELS[s]} {lo:.3f}–{hi:.3f}" for s, lo, hi in ranges)
    coverage = (f'正式纳入 {len(results)} 次独立启动、{len(all_snaps)} 个时间点和 {len(periods)} 个有效区间，'
                f'实测间隔 {min(periods):.3f}–{max(periods):.3f} 秒。')
    coverage += (f'另有 {len(rejects)} 次未纳入，按预设条件重测。原因见 `rejected.json`。' if rejects else '没有被剔除的正式轮次。')
    outside = str(excluded[0]) if len(set(excluded)) == 1 else f"{min(excluded)}–{max(excluded)}"
    groups = len({s["group"] for s in all_snaps})
    app_counts = []
    for app in APPS:
        snaps = [s for run in raw if run["app"] == app for s in run["samples"]]
        members = sorted({len(s["processes"]) for s in snaps})
        counts = str(members[0]) if len(members) == 1 else f"{members[0]}–{members[-1]}"
        app_counts.append(f'{APP[app]} 每次计入 {counts} 个进程（{len(snaps)} 个时间点）')
    process_note = (f'共识别 {groups} 个独立资源组。' + "，".join(app_counts) + "。"
                    f'在 {len(web)} 条 WebKit 辅助进程观测中，父进程号为 {pid_note}。'
                    f'每个时间点另排除了 {outside} 个不属于本次启动的 WebKit 进程。')
    main = stats["active", "tauri", "main"]
    web_gpu = sum(stats["active", "tauri", r]["footprint"]["mean"] for r in ("WebContent", "GPU"))
    attribution = (f'以活跃场景为例，B 主进程平均占 {main["footprint"]["mean"]:.1f} MiB，'
                   f'WebContent 和 GPU 合计占 {web_gpu:.1f} MiB。'
                   f'若只看主进程，B 会少计 {b["footprint"]["mean"] - main["footprint"]["mean"]:.1f} MiB，'
                   f'CPU 也会少计 {b["cpu"]["mean"] - main["cpu"]["mean"]:.2f} 个百分点。')
    wins = ["、".join(str(stats[s, "delta", "total"][key]["higher"]) for s in SCENES)
            for key in ("cpu", "footprint")]
    matched = (f'每个场景有 {cfg["rounds"]} 对同轮观测。按静止、待机、活跃的顺序，'
               f'A 的 CPU 较低的次数分别为 {wins[0]}，物理内存较低的次数分别为 {wins[1]}。')
    if all(stats[s, "delta", "total"][m]["min"] > 0 for s in SCENES for m in ("cpu", "footprint")):
        matched = (f'全部 {len(results) // 2} 对同轮观测中，A 的 CPU 和物理内存都更低。'
                   f'即使在内存差距最小的一对中，B 仍比 A 多占 '
                   f'{min(stats[s, "delta", "total"]["footprint"]["min"] for s in SCENES):.1f} MiB。')
    margin_ms = max((s["end_ticks"] - s["wall_ticks"]) * cal["numer"] / cal["denom"] / 1e6 for s in all_snaps)
    same_location = len({tuple(state["inset"]) for state in windows}) == 1
    location = "两个应用位于同一屏幕位置。" if same_location else "部分窗口边距有变化，已逐条核验可见性。"
    pixel_note = ("两端的 5 组 RGBA 像素与对应源帧完全一致。" if not changed and not source_changed
                  else f"每组两端最多相差 {changed} 个像素，与源图对应帧最多相差 {source_changed} 个像素。")
    q = meta["manifest"]
    timestamps = localtime(meta["utc"]) + " 至 " + localtime(meta["completed_utc"]) + "（UTC+8）"
    h1 = ["场景", "A CPU %", "B CPU %", "差值（百分点）", "A MiB", "B MiB", "差值 MiB"]
    h2 = ["场景", "A 更新 FPS", "B 更新 FPS", "A CPU P95 %", "B CPU P95 %", "A RSS MiB", "B RSS MiB"]
    h3 = ["应用 / 进程", "静止 CPU %", "静止 MiB", "待机 CPU %", "待机 MiB", "活跃 CPU %", "活跃 MiB"]
    build_desc = (f'{machine["machdep.cpu.brand_string"]}（{machine["hw.model"]}，{machine["arch"]}），'
                  f'{machine["hw.ncpu"]} 个逻辑核，{int(machine["hw.memsize"]) / 2**30:.0f} GiB。'
                  f'macOS {machine["version"]}（{machine["build"]}），WebKit {v["webkit"]}。'
                  f'主屏 {machine["display"]}，逻辑显示模式 {machine["display_mode"]}。')
    versions = (f'{v["xcode"].replace(chr(10), " ")}，macOS SDK {v["sdk"]}，{v["swift"].split(" (")[0]}，'
                f'{v["rust"].split(" (")[0]}，Cargo {v["cargo"].split()[1]}，Tauri {v["tauri"]}，'
                f'Wry {v["wry"]}，Tao {v["tao"]}，PixiJS {v["pixi.js"]}，Nx {v["nx"]}，'
                f'Node {v["node"]}，npm {v["npm"]}，esbuild {v["esbuild"]}，'
                f'@napi-rs/canvas {v["@napi-rs/canvas"]}，Python {v["python"]}。')
    rounds = []
    for r in results:
        t = r["roles"]["total"]
        rounds.append([r["id"], r["round"], APP[r["app"]], LABELS[r["scene"]],
                       f'{r["elapsed"]:.3f}', r["updates"], f'{r["fps"]:.3f}', t["count"],
                       val(t["cpu"], 4), val(t["footprint"], 2), val(t["rss"], 2)])
    return [
        ("title", "星月龙猫的桌面开销"),
        ("date", timestamps),
        ("lead", intro),
        ("p", "A 为 Swift、AppKit、SpriteKit，B 为 Tauri 2、Rust、PixiJS。两端使用同一张手绘透明图集、同一动作清单与同一套 AppKit 交互。"),
        ("h", "按场景比较"),
        ("p", f'合计包括主进程和本次启动的辅助进程。数值为 {cfg["rounds"]} 轮均值 ± 轮间样本标准差。差值用同轮 B 减 A 后再汇总，正数表示 B 占用更高。各列只在显示时取舍小数。'),
        ("table", (h1, summary_rows)),
        ("p", matched),
        ("p", "上表的内存采用 phys_footprint。单个逻辑核满载为 100%。极低 CPU 的绝对差值更有参考意义，表中不对接近零的值计算倍数。"),
        ("h", "帧率与短时波动"),
        ("table", (h2, perf_rows)),
        ("p", f'各轮更新率为{fps_text} FPS。活跃时相邻两次更新最长间隔 {gap} ms。P95 取同场景一秒区间总 CPU 的第 95 百分位。RSS 为辅助指标，跨进程相加可能重复计算共享页。'),
        *notes,
        ("h", "进程拆分"),
        ("p", attribution),
        ("table", (h3, detail_rows)),
        ("p", "数值为各进程类别的轮均 CPU 和 phys_footprint。括号标出该类别出现的轮数。若未出现则记为 —，不会填零。按类别仅对出现的轮次求均值，合计先在每轮内对实际进程求和。零值表示观测到的累计计数没有增长。"),
        ("p", "GPU 一行是 WebKit GPU 服务进程消耗的 CPU 和内存。AudioSandbox 对应 com.apple.audio.SandboxHelper，MetalCompiler 对应 MTLCompilerService。同类进程有多个时按实际 PID 逐一计入。"),
        ("p", process_note),
        ("h", "窗口和画面核验"),
        ("proof", None),
        ("p", f'两个窗口均为 192 × 192 pt，倍率 2×，输出 384 × 384 px。静止只绘制首帧，待机以 4 FPS 播放 16 帧、循环 4 秒，活跃以 24 FPS 播放 48 帧、循环 2 秒。'),
        ("p", visibility_note(raw)),
        ("p", f'单独验证时从 Metal drawable 和 WebGL canvas 各读回 0、11、16、36、46 号帧。{pixel_note}5 种姿态的 RGBA 摘要均不同。此步骤在计量前完成，全程未读取屏幕。'),
        ("p", f'图集是依据给定 H 造型重新分层绘制的对照素材，仅供本次技术验证。图集 SHA-256 为 `{q["sha256"]}`。'),
        ("p", "校验模式还触发了应用内点击、两秒后恢复、窗口拖动、菜单切换和退出。临时专属动作 xingyue/test-spark 按 5 FPS 播放 11、36、0、46 号帧，其他宠物的同名动作及未知动作均回退 idle。正式计量未加载此夹具。"),
        ("h", "测量方法"),
        ("p", f'每次直接启动一份本地签名的 Release .app。A 使用 swiftc -O 和全模块优化，B 使用 cargo build --release --locked、thin LTO 和压缩后的本地前端。两端分别经 SKRenderer / Metal 和 WKWebView / WebGL 提交纹理，无开发服务。'),
        ("p", f'每轮覆盖三个场景，六轮遍历六种排列，同一场景连续测 A、B，奇数轮 A 在前，偶数轮 B 在前。上个应用及其资源组退出后才启动下一个。载入首帧后预热 {cfg["warmup"]} 秒，以起点和随后 {cfg["seconds"]} 个约一秒间隔做差。{coverage}'),
        ("p", f'CPU 由 proc_pid_rusage 的 ri_user_time 和 ri_system_time 累计增量相加，除以同 PID 两次读取间的 mach_absolute_time 增量，再乘 100。每轮用首末差，每秒用相邻差。时基 {cal["numer"]}/{cal["denom"]} ns，校准时换算值和 POSIX 进程 CPU 时间的比值为 {cal["ratio"]:.6f}。'),
        ("p", f'内存用每个区间终点的 ri_phys_footprint 和 ri_resident_size 除以 1,048,576 后逐进程求和，再对 {cfg["seconds"]} 个终点取均值。单次扫描最长 {margin_ms:.2f} ms。物理内存按系统为各进程计入的占用相加，应用退出后系统释放的容量可能有差异。'),
        ("p", "通过 LaunchServices 独立启动并核对可执行文件路径。用 proc_pidinfo 的资源组 ID 和责任 PID 双重归属，按 PID 与启动时刻区分实例。WebContent、GPU、Networking 任一缺失、成员更换或计数不可用均拒收。字段定义见 [Apple XNU 进程信息](https://github.com/apple-oss-distributions/xnu/blob/main/bsd/sys/proc_info_private.h#L58-L63)和[资源组类型](https://github.com/apple-oss-distributions/xnu/blob/main/osfmk/mach/coalition.h#L72-L76)。"),
        ("p", f'应用缓存每次提交的时间和帧号，采样后一次写出。正式测量开启鼠标穿透，监测 AppKit 可见性、当前空间、窗口尺寸、前台状态和 WebView 可见性。{location}含预热共记录 {len(windows)} 条窗口状态，热状态码为 {", ".join(map(str, thermal))}，低电量模式{"关闭" if power == [False] else str(power)}。'),
        ("p", "计量区间内窗口必须在屏幕内且可见。若发生切换动作、丢失渲染上下文、非静止更新率偏离目标达到 2%、帧间空档达到 500 ms 或进程成员变化，则整次拒收。不会按 CPU 或内存的高低筛选。"),
        ("h", "适用范围"),
        ("p", "本结果只适用于本机、此版本、单宠物、这一份 3072 × 3072 的图集与这两个实现。首帧解码、画面导出和交互在采样区间外。Nx、构建工具和采样器均不在归属组内。没有估算 WindowServer 等共享服务、GPU 硬件忙碌率或续航。"),
        ("p", "更新 FPS 指实际提交的新序列帧，不能证明显示器逐帧扫描输出。窗口可见状态无法排除局部遮挡，日常使用中的其他负载、内存回收和调度会引入波动。每秒扫描一次可能漏掉在两个时间点之间启动又退出的短命进程。进程探针依赖本机可用的非公开接口，系统升级后应先校准并重新核验。"),
        ("p", "两端采用本地动作清单，未实现下载、商城、第二只宠物或额外正式美术。Tauri 透明窗口启用了 macOS 私有 API。本次只验证本机运行，未做发布或上架验证。"),
        ("h", "机器和版本"),
        ("p", build_desc),
        ("p", versions),
        ("h", "复测与原始记录"),
        *reproduction,
        ("p", "在仓库根目录执行 `npm ci` 和 `npm run build`。用 `npm run native` 或 `npm run tauri` 启动，右键退出，或执行 `npm run stop:native` 与 `npm run stop:tauri`。"),
        ("p", "`npm run verify` 单独检查画面和动作。`npm run bench` 会重建、核验、测量并生成一份新的离线报告。保持 2× 主屏亮起且可见，新的结果位于 `out/results/<UTC时间>/`。"),
        ("p", "`meta.json` 包含计划、版本、校准值及构建摘要。`raw/` 保存每次启动的进程计数和帧时间线。`verification/` 保存读回画面和动作测试。`intervals.csv`、`rounds.csv` 与 `summary.csv` 分别列出逐秒、逐轮及分组统计。`paired.csv` 给出每对 A、B 的启动编号、先后顺序与 B 减 A 的差值，`delta_cpu_pp` 的单位为百分点。"),
        ("rounds", (["顺序", "轮", "端", "场景", "秒", "更新次数", "FPS", "进程数", "CPU %", "MiB", "RSS MiB"], rounds)),
    ]


def render(directory):
    from presentation import html_report, markdown
    meta, raw, results, pixels, rejects = load_evidence(directory)
    stats = aggregate(results)
    export_csv(directory, results, stats)
    sections = paragraphs(meta, raw, results, pixels, rejects, stats, observations(directory, raw, results),
                          reproduction_note(directory, meta, pixels))
    (directory / "report.md").write_text(markdown(sections, table))
    (directory / "report.html").write_text(html_report(directory, sections, results))
    print(table(*next(body for kind, body in sections if kind == "table")))
    location = directory.relative_to(ROOT) if ROOT in directory.parents else directory
    print("Report:", location / "report.html")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path, nargs="?", default=ROOT / "reports/baseline")
    render(parser.parse_args().directory.resolve())
