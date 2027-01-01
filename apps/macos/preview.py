#!/usr/bin/env python3
"""Local-only macOS preview installer for a verified PetVerse.app bundle."""

from __future__ import annotations

import argparse, fcntl, hashlib, json, math, os, plistlib, re, shutil, subprocess, sys, tempfile
from contextlib import contextmanager, nullcontext
from datetime import datetime, timezone
from pathlib import Path
from typing import Callable, Iterator, NamedTuple, Optional

BUNDLE_ID, APP_NAME, EXECUTABLE, BACKUP_NAME = "app.petverse.starmoon", "PetVerse.app", "PetVerse", "PetVerse.previous.bak"


class BuiltinPack(NamedTuple):
    name: str
    pack_id: str
    version: str
    columns: int
    rows: int
    manifest_sha256: str


# Pack versions are independent of the host. Keep the self-test's selection order.
BUILTINS = {
    "starmoon": BuiltinPack("星月", "fb6c7cf4-b606-4283-8bf0-b0661dcdba05", "0.14.0", 16, 16,
                            "a4b8c6afb8da54dee33b2401c50eb6f7847e5bcae03216de0c285bf3e0978677"),
    "qingya": BuiltinPack("晴芽", "75e07656-3743-44e9-9d76-f0a1153be1d3", "1.6.0", 14, 16,
                          "54ec92f5d02b6ed077aa0991de068b9301280a6b2397f1e3b99fd41f4e2276a2"),
}
ASSET_FILES = ("manifest.json", "atlas.png", "portrait.png")
REQUIRED_FILES = (
    "Contents/Info.plist", "Contents/MacOS/PetVerse", "Contents/Resources/PetVerse.icns",
    *(f"Contents/Resources/{pack}/{file}" for pack in BUILTINS for file in ASSET_FILES),
)
CI_VARS = ("CI", "GITHUB_ACTIONS", "GITLAB_CI", "CIRCLECI", "BUILDKITE", "JENKINS_URL", "TF_BUILD")
MACOS_SYS_LINKS = frozenset({"/var", "/tmp", "/etc"})
CURRENT = ("0.18.0", "20")
SELF_TEST_TIMEOUT = 180  # Full isolated replay, including Desktop and the older scenarios.
# Existing managed bundles are identified by their own saved version and digest.
# Do not launch old executables or require their assets to match today's layout.
MANAGED_BUILDS = {("0.1.0", "1"), ("0.2.0", "2"), ("0.3.0", "3"),
                   ("0.4.0", "4"), ("0.4.1", "5"), ("0.5.0", "6"), ("0.6.0", "7"),
                   ("0.7.0", "8"), ("0.7.0", "9"), ("0.8.0", "10"), ("0.9.0", "11"),
                   ("0.10.0", "12"), ("0.11.0", "13"), ("0.12.0", "14"), ("0.13.0", "15"),
                   ("0.14.0", "16"), ("0.15.0", "17"), ("0.16.0", "18"), ("0.17.0", "19"), CURRENT}


class PreviewError(RuntimeError):
    def __init__(self, message: str, exit_code: int = 1) -> None:
        super().__init__(message)
        self.exit_code = exit_code


class BundleMeta(NamedTuple):
    bundle_id: str
    short_version: str
    bundle_version: str
    digest: str

    @property
    def version_key(self) -> tuple[tuple[int, ...], tuple[int, ...]]:
        return (parse_version(self.short_version), parse_version(self.bundle_version))


class Verifiers(NamedTuple):
    verify_signature: Callable[[Path], None]
    run_self_test: Callable[[Path], None]
    is_app_running: Callable[[Path], bool]


class InstallResult(NamedTuple):
    status: str
    message: str
    target: Path
    version: str
    digest: str
    backup_path: Optional[Path] = None


def parse_version(value: str) -> tuple[int, ...]:
    text = value.strip()
    if not text or not re.fullmatch(r"\d+(?:\.\d+)*", text):
        raise PreviewError(f"无效版本号：{value!r}")
    return tuple(int(p) for p in text.split("."))


def ensure_local_macos(platform: str = sys.platform, env: Optional[dict[str, str]] = None) -> None:
    if platform != "darwin":
        raise PreviewError("macos:preview 仅支持在本机 macOS 上运行。")
    environ = os.environ if env is None else env
    for key in CI_VARS:
        if environ.get(key, "").strip().lower() not in ("", "0", "false", "no"):
            raise PreviewError(f"检测到 CI 环境（{key}），禁止在 CI 中执行本机试玩安装。")


def _check_safe_path(path: Path) -> None:
    if path.is_symlink():
        raise PreviewError(f"拒绝使用符号链接路径：{path}")
    for parent in path.parents:
        if parent.is_symlink() and str(parent) not in MACOS_SYS_LINKS:
            raise PreviewError(f"拒绝经过符号链接目录：{parent}")


def _sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def bundle_digest(bundle: Path) -> str:
    if bundle.is_symlink() or not bundle.is_dir():
        raise PreviewError(f"无效的应用目录：{bundle}")
    entries: list[str] = []
    for root, dirs, files in os.walk(bundle, followlinks=False):
        dirs.sort()
        files.sort()
        rpath = Path(root)
        for name in dirs:
            if (rpath / name).is_symlink():
                raise PreviewError(f"应用包内包含符号链接：{rpath / name}")
        for name in files:
            fpath = rpath / name
            if fpath.is_symlink() or not fpath.is_file():
                raise PreviewError(f"应用包内包含非法文件：{fpath}")
            st = fpath.stat()
            entries.append(f"{fpath.relative_to(bundle).as_posix()}\t{st.st_size}\t{'x' if st.st_mode & 0o111 else '-'}\t{_sha256(fpath)}")
    if not entries:
        raise PreviewError(f"应用包为空：{bundle}")
    return hashlib.sha256("\n".join(entries).encode("utf-8")).hexdigest()


def _read_plist(bundle: Path) -> dict:
    plist = bundle / "Contents" / "Info.plist"
    _check_safe_path(plist)
    if not plist.is_file():
        raise PreviewError(f"缺少有效的 Info.plist：{plist}")
    try:
        with plist.open("rb") as f:
            data = plistlib.load(f)
    except Exception as exc:
        raise PreviewError(f"无法解析 Info.plist：{exc}") from exc
    if not isinstance(data, dict):
        raise PreviewError("Info.plist 顶层必须是字典。")
    return data


def inspect_bundle(bundle: Path, info: Optional[dict] = None) -> BundleMeta:
    data = _read_plist(bundle) if info is None else info
    sv, bv = data.get("CFBundleShortVersionString"), data.get("CFBundleVersion")
    if not isinstance(sv, str) or not isinstance(bv, str):
        raise PreviewError("Info.plist 中的版本与构建号必须为字符串。")
    parse_version(sv)
    parse_version(bv)
    return BundleMeta(str(data.get("CFBundleIdentifier", "")).strip(), sv, bv, bundle_digest(bundle))


def _check_executable(bundle: Path, info: dict) -> None:
    if info.get("CFBundlePackageType") != "APPL" or info.get("CFBundleExecutable") != EXECUTABLE:
        raise PreviewError("Info.plist 缺少有效的 APPL 或 PetVerse 可执行声明。")
    binary = bundle / "Contents" / "MacOS" / EXECUTABLE
    _check_safe_path(binary)
    if not binary.is_file() or not binary.stat().st_size or not os.access(binary, os.X_OK):
        raise PreviewError("主程序缺失或缺少可执行权限。")


def _validate_pack(pack: Path, reference: Path, expected: BuiltinPack) -> None:
    for directory in (pack, reference):
        _check_safe_path(directory)
        if not directory.is_dir() or {item.name for item in directory.iterdir()} != set(ASSET_FILES):
            raise PreviewError(f"{expected.name} 素材目录结构不符：{directory}")
    digests = {}
    for name in ASSET_FILES:
        ref = reference / name
        digests[name] = _sha256(pack / name)
        if ref.is_symlink() or not ref.is_file() or digests[name] != _sha256(ref):
            raise PreviewError(f"应用包素材 {pack.name}/{name} 与正式素材不一致。")
    try:
        manifest = json.loads((pack / "manifest.json").read_bytes())
    except (UnicodeError, ValueError) as exc:
        raise PreviewError(f"{expected.name} 素材 manifest.json 无效。") from exc
    layout = {"schema": 7, "cell": 256, "columns": expected.columns, "rows": expected.rows, "baseline": 250}
    removed = {"id", "welcome", "welcomeBubble", "choices", "replies", "proactive", "help", "compact",
               "patLabel", "acceptLabel", "offerHint", "inviteLabel"}
    if (not isinstance(manifest, dict) or not removed.isdisjoint(manifest) or
            any(type(manifest.get(k)) is not int or manifest[k] != v for k, v in layout.items()) or
            manifest.get("packId") != expected.pack_id or manifest.get("defaultName") != expected.name or
            manifest.get("version") != expected.version or digests["manifest.json"] != expected.manifest_sha256):
        raise PreviewError(f"需要 {expected.version} 正式{expected.name}素材。")
    if manifest.get("sha256") != {name: digests[name] for name in ("atlas.png", "portrait.png")}:
        raise PreviewError(f"{expected.name} 图集或头像校验失败。")


def validate_source(source: Path, verifiers: Verifiers, assets_dir: Optional[Path] = None) -> BundleMeta:
    if source.name != APP_NAME:
        raise PreviewError(f"仅接受 {APP_NAME}，收到：{source.name}")
    _check_safe_path(source)
    if not source.is_dir():
        raise PreviewError(f"找不到已验收的应用包：{source}")
    info = _read_plist(source)
    if info.get("CFBundleIdentifier") != BUNDLE_ID:
        raise PreviewError(f"应用标识不匹配：期望 {BUNDLE_ID}，实际 {info.get('CFBundleIdentifier')!r}")
    _check_executable(source, info)
    if (info.get("CFBundleShortVersionString"), info.get("CFBundleVersion")) != CURRENT:
        raise PreviewError(f"候选应用必须是 PetVerse {CURRENT[0]}（构建 {CURRENT[1]}），禁止自动降级。")
    for rel in REQUIRED_FILES:
        item = source / rel
        _check_safe_path(item)
        if not item.is_file() or item.stat().st_size == 0:
            raise PreviewError(f"缺少或损坏必要运行文件：{rel}")
    meta = inspect_bundle(source, info)
    resources = source / "Contents" / "Resources"
    if {entry.name for entry in resources.iterdir()} != {"PetVerse.icns", *BUILTINS}:
        raise PreviewError("应用包包含不属于正式版本的资源。")
    if assets_dir is None:
        assets_dir = Path(__file__).resolve().parents[2] / "assets"
    for name, expected in BUILTINS.items():
        _validate_pack(resources / name, assets_dir / name, expected)
    verifiers.verify_signature(source)
    verifiers.run_self_test(source)
    return meta


def default_verify_signature(app_path: Path) -> None:
    res = subprocess.run(["/usr/bin/codesign", "--verify", "--strict", str(app_path)], capture_output=True, text=True)
    if res.returncode != 0:
        raise PreviewError(f"签名复核失败：{(res.stderr or res.stdout).strip() or res.returncode}")


def _validate_adoption(adoption: object, out_dir: Path) -> None:
    if not isinstance(adoption, dict):
        raise PreviewError("隔离自测缺少 adoption 报告。")
    if type(adoption.get("mode")) is not int or adoption["mode"] != 3:
        raise PreviewError("隔离自测的 adoption.mode 必须是单伙伴模式 3。")
    if adoption.get("packs") != [pack.pack_id for pack in BUILTINS.values()]:
        raise PreviewError("隔离自测的 adoption.packs 未按星月、晴芽顺序确认两包身份。")
    checks = ("initial_empty", "cancel_clean", "can_repick", "keyboard", "default_names", "custom_names",
              "reopened", "preferences", "single_only", "wrong_pack_rejected", "preview_isolated", "silent_start")
    for key in checks:
        if adoption.get(key) is not True:
            raise PreviewError(f"隔离自测的 adoption.{key} 不符合预期。")
    if set(adoption) != {"mode", "packs", *checks}:
        raise PreviewError("隔离自测的 adoption 含有额外字段。")

    # Cheap preflight before the shared native PNG decoder checks all pixels.
    folder = out_dir / "adoption"
    names = ("welcome.png", "starmoon.png", "qingya.png", "compact.png")
    if (folder.is_symlink() or not folder.is_dir() or
            {p.name for p in folder.iterdir() if p.suffix.lower() == ".png"} != set(names)):
        raise PreviewError("隔离自测的 adoption 需要四张初遇图。")
    sizes, digests = set(), set()
    for name in names:
        image = folder / name
        if image.is_symlink() or not image.is_file():
            raise PreviewError(f"隔离自测的 adoption/{name} 不是普通文件。")
        try:
            data = image.read_bytes()
        except OSError as exc:
            raise PreviewError(f"隔离自测的 adoption/{name} 无法读取。") from exc
        if (len(data) < 33 or not data.startswith(b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR") or
                not int.from_bytes(data[16:20], "big") or not int.from_bytes(data[20:24], "big")):
            raise PreviewError(f"隔离自测的 adoption/{name} 缺少有效的 PNG 图头。")
        if name != "compact.png":
            sizes.add(data[16:24])
            digests.add(hashlib.sha256(data).digest())
    if len(sizes) != 1 or len(digests) != 3:
        raise PreviewError("隔离自测的 adoption 三张常规初遇图须尺寸相同、内容各异。")


def _validate_replay(name: str, replay: object, events: int, checks: tuple[str, ...]) -> None:
    if not isinstance(replay, dict):
        raise PreviewError(f"隔离自测缺少 {name} 报告。")
    for key, expected in (("api", 1), ("events", events)):
        if type(replay.get(key)) is not int or replay[key] != expected:
            raise PreviewError(f"隔离自测的 {name}.{key} 不符合预期。")
    if replay.get("sizes") != [96, 104] or any(type(value) is not int for value in replay["sizes"]):
        raise PreviewError(f"隔离自测的 {name}.sizes 不符合预期。")
    if replay.get("packs") != list(BUILTINS):
        raise PreviewError(f"隔离自测的 {name}.packs 不符合预期。")
    for key in checks:
        if replay.get(key) is not True:
            raise PreviewError(f"隔离自测的 {name}.{key} 不符合预期。")
    if set(replay) != {"api", "events", "sizes", "packs", *checks}:
        raise PreviewError(f"隔离自测的 {name} 含有额外字段。")


def _validate_play(play: object) -> None:
    _validate_replay("play", play, 98, ("ride", "brake", "catch", "place", "swing", "release",
                                        "echo", "keyboard", "cancel", "reduced", "stale"))


def _validate_roam(roam: object) -> None:
    _validate_replay("roam", roam, 102, ("flight", "hop", "stay", "depart", "fallback",
                                         "stale", "blocked", "privacy", "edges", "answers"))


def _validate_ledge(ledge: object) -> None:
    _validate_replay("ledge", ledge, 102, ("fish", "nap", "nest", "hide", "reveal", "balance", "point",
                                          "jump", "catch", "menu", "stale", "protected", "quiet", "privacy"))


def _validate_chain(chain: object) -> None:
    _validate_replay("chain", chain, 102, ("pair", "repeat", "expiry", "timing", "interrupt", "hover", "rewards",
                                           "reduced", "mirror", "hit", "reunion", "answers", "privacy"))


def _validate_bubble(bubble: object) -> None:
    _validate_replay("bubble", bubble, 102, ("menu", "hold", "fixed", "wind", "wheel", "pop", "timing",
                                             "stale", "interrupt", "focus", "reduced", "mirror", "privacy", "exclusive"))


def _validate_companion(companion: object) -> None:
    _validate_replay("companion", companion, 102, (
        "autonomous", "cross", "return", "pat", "catch", "lift", "pop", "demo", "listen", "replay",
        "double", "drag", "timing", "stale", "interrupt", "exclusive", "capability", "mirror", "privacy", "reduced",
    ))


def _validate_management(management: object) -> None:
    if not isinstance(management, dict):
        raise PreviewError("隔离自测缺少 management 报告。")
    items = ["查看身份卡…", "改名…", "设置", "暂停自主活动", "手势帮助", "找回桌宠", "退出 PetVerse"]
    counts = {"timeout_ms": 12000, "menu_play_samples": 0, "help_play_samples": 0}
    checks = ("resume", "tray", "preview", "hidden", "no_play", "keyboard", "focus", "cancel", "stale",
              "capability", "invite", "manual_zero", "jump", "bubble", "rhythm")
    for key, expected in (("items", items), ("packs", list(BUILTINS)), *counts.items()):
        if type(management.get(key)) is not type(expected) or management[key] != expected:
            raise PreviewError(f"隔离自测的 management.{key} 不符合预期。")
    for key in checks:
        if management.get(key) is not True:
            raise PreviewError(f"隔离自测的 management.{key} 不符合预期。")
    if set(management) != {"items", "packs", *counts, *checks}:
        raise PreviewError("隔离自测的 management 含有额外字段。")


def _validate_desktop(desktop: object) -> None:
    if not isinstance(desktop, dict):
        raise PreviewError("隔离自测缺少 desktop 报告。")

    # Python compares True, 1 and 1.0 as equal, even within nested rows.
    def matches(value, expected) -> bool:
        if type(value) is not type(expected):
            return False
        if isinstance(expected, list):
            return len(value) == len(expected) and all(matches(a, b) for a, b in zip(value, expected))
        return value == expected

    daily = desktop.get("daily")
    if (not isinstance(daily, list) or len(daily) != 2 or
            any(type(scene) is not int or not 3 <= scene <= 7 for scene in daily)):
        raise PreviewError("隔离自测的 desktop.daily 未确认双包日常场景。")
    gift = desktop.get("gift")
    if type(gift) is not int or not 1 <= gift <= 3:
        raise PreviewError("隔离自测的 desktop.gift 不符合预期。")
    settled = [False, 0, 0, 0]
    settled[gift] = 1
    memory = desktop.get("memory")
    if (not isinstance(memory, list) or len(memory) != 5 or
            any(not isinstance(row, list) or len(row) != 4 or any(type(n) is not int for n in row) for row in memory)):
        raise PreviewError("隔离自测的 desktop.memory 缺少完整记录。")
    calm, play, correction = memory[1][1], memory[1][2], memory[2][3]
    if not (0 <= calm <= 20 and 0 <= play <= 20 and calm + play > 0 and correction in (1, 2)):
        raise PreviewError("隔离自测的 desktop.memory 未确认授权后的观察与更正。")
    off, corrected = [15, 0, 0, 0], [63, calm, play, correction]
    fields = {
        "api": 1, "events": 102, "runtime": "macos", "input": "synthetic", "precision": "unavailable",
        "packs": list(BUILTINS), "sizes": [96, 104], "exact_frames": 0,
        "safety": [[100, 399, True], [100, 400, False], [101, 0, False], [0, 0, True]],
        "dialog": [[7, 1, 2], [8, 2, 0], [8, 2, 0], [0, 0, 0]], "stale": -7,
        "trip": [[False, 0, 0, 0], [True, 0, 0, 0], settled, settled],
        "memory": [off, [31, calm, play, 0], corrected, corrected, off],
    }
    for key in ("reset", "risk", "hidden", "protected", "touch", "drag", "windows", "switch",
                "timeout", "interrupt", "focus", "collection", "forget", "isolated"):
        fields[key] = True
    for key, expected in fields.items():
        if not matches(desktop.get(key), expected):
            raise PreviewError(f"隔离自测的 desktop.{key} 不符合预期。")
    if set(desktop) != {"daily", "gift", *fields}:
        raise PreviewError("隔离自测的 desktop 含有额外字段。")


def _validate_images(out_dir: Path, sandbox: dict[str, str]) -> None:
    # Reuse the project's bounded RGBA decoder, including CRC, alpha, contrast
    # and pairwise visual comparisons. Never run a script from the candidate.
    checker = Path(__file__).resolve().parents[2] / "tools" / "check-preview-images.mjs"
    env = {key: sandbox[key] for key in ("PATH", "HOME", "CFFIXED_USER_HOME", "TMPDIR") if key in sandbox}
    try:
        result = subprocess.run(["node", str(checker), str(out_dir)], cwd=out_dir.parent, env=env,
                                capture_output=True, timeout=30)
    except (OSError, subprocess.TimeoutExpired) as exc:
        raise PreviewError("无法运行 adoption、play、roam、ledge、chain、bubble、companion、management 和 desktop 验图工具，请检查项目所需的 Node.js。") from exc
    if result.returncode != 0:
        raise PreviewError("隔离自测的 adoption、play、roam、ledge、chain、bubble、companion、management 或 desktop 实绘证据未通过校验。")


def default_run_self_test(app_path: Path) -> None:
    binary = app_path / "Contents" / "MacOS" / EXECUTABLE
    with tempfile.TemporaryDirectory(prefix="petverse-preview-selftest-") as work:
        out_dir = Path(work) / "out"
        try:
            sandbox = {**os.environ, "TMPDIR": work, "HOME": work, "CFFIXED_USER_HOME": work}
            res = subprocess.run([str(binary), "--self-test", str(out_dir)],
                                 capture_output=True, text=True, timeout=SELF_TEST_TIMEOUT, env=sandbox)
        except subprocess.TimeoutExpired as exc:
            raise PreviewError(f"隔离自测超时（{SELF_TEST_TIMEOUT}s）。") from exc
        if res.returncode != 0:
            raise PreviewError(f"隔离自测失败，退出码 {res.returncode}。")
        results = out_dir / "results.json"
        if out_dir.is_symlink() or results.is_symlink():
            raise PreviewError("隔离自测报告不能是符号链接。")
        try:
            report = json.loads(results.read_text(encoding="utf-8")) if results.is_file() else None
        except (OSError, ValueError) as exc:
            raise PreviewError("隔离自测报告无法读取。") from exc
        if not isinstance(report, dict) or report.get("result") != "passed":
            raise PreviewError("隔离自测未产出通过标记 results.json。")
        if (report.get("actions") != list(range(1, 87)) or any(type(v) is not int for v in report["actions"]) or
                any(type(report.get(k)) is not int for k in ("atlas_frames", "physical_tiles", "transition_tiles")) or
                report.get("atlas_frames") != 258 or report.get("physical_tiles") != 256 or
                report.get("transition_tiles") != 8 or report.get("transition_seen") != list(range(207, 215)) or
                any(type(v) is not int for v in report["transition_seen"])):
            raise PreviewError("隔离自测未确认 86 段动作、258 个动作格、8 个实际播放的过渡格和 256 个物理格。")
        for key, expected in (("pointer_delay_ms", 0), ("hover_gate_ms", 200), ("hover_invite_ms", 1200),
                              ("profile_reopens", 3), ("visible_windows_at_exit", 0)):
            if type(report.get(key)) is not int or report[key] != expected:
                raise PreviewError(f"隔离自测的 {key} 不符合预期。")
        companions = report.get("companions")
        if not isinstance(companions, dict):
            raise PreviewError("隔离自测缺少 companions 报告。")
        for key, expected in (("schema", 7), ("store_version", 5)):
            if type(companions.get(key)) is not int or companions[key] != expected:
                raise PreviewError(f"隔离自测的 companions.{key} 不符合预期。")
        checks = ("distinct_instances", "same_pack", "reopened_active", "state_isolated",
                  "stale_input_rejected", "preview_isolated", "menu_switch", "framework_speech")
        for key in checks:
            if companions.get(key) is not True:
                raise PreviewError(f"隔离自测的 companions.{key} 不符合预期。")
        if set(companions) != {"schema", "store_version", *checks}:
            raise PreviewError("隔离自测的 companions 含有额外字段。")
        pro = report.get("proactive")
        if not isinstance(pro, dict):
            raise PreviewError("隔离自测缺少 proactive 报告。")
        for key, expected in (("variants", 6), ("lines", 36), ("invitations", 16), ("disabled_idle_reads", 0)):
            if type(pro.get(key)) is not int or pro[key] != expected:
                raise PreviewError(f"隔离自测的 proactive.{key} 不符合预期。")
        if type(pro.get("idle_reads")) is not int or pro["idle_reads"] <= 0:
            raise PreviewError("隔离自测的 proactive.idle_reads 缺少正向校准。")
        for key in ("default_off", "preview_clean", "focus_kept", "manual_untouched", "paused_reading",
                    "interrupted", "cooldown_reopened", "reply_once", "signals_revoked", "hidden_clean"):
            if pro.get(key) is not True:
                raise PreviewError(f"隔离自测的 proactive.{key} 不符合预期。")
        for key, expected in (("durations_ms", [6000, 15000]), ("unanswered", [1, 1, 2, 0]),
                              ("intervals_ms", [3600000, 10800000, 3600000])):
            if pro.get(key) != expected or any(type(v) is not int for v in pro[key]):
                raise PreviewError(f"隔离自测的 proactive.{key} 不符合预期。")
        life = report.get("life")
        if not isinstance(life, dict):
            raise PreviewError("隔离自测缺少 life 报告。")
        for key, expected in (("api", 1), ("bytes", 48), ("reunion_count", 1),
                              ("silent_next_ms", 0), ("hidden_reunion_count", 0)):
            if type(life.get(key)) is not int or life[key] != expected:
                raise PreviewError(f"隔离自测的 life.{key} 不符合预期。")
        for key in ("other_screen_visible", "maximized_visible", "current_fullscreen_hidden",
                    "resumed", "long_name_fits"):
            if life.get(key) is not True:
                raise PreviewError(f"隔离自测的 life.{key} 不符合预期。")
        for key, expected in (("days", [1, 90, 91, 365, 366, 366]), ("phases", [1, 1, 2, 2, 3, 3])):
            if life.get(key) != expected or any(type(v) is not int for v in life[key]):
                raise PreviewError(f"隔离自测的 life.{key} 不符合预期。")
        dx = life.get("reunion_dx")
        if type(dx) not in (int, float) or not math.isfinite(dx) or abs(dx) > 1e-6:
            raise PreviewError("隔离自测的 life.reunion_dx 不符合原地重逢预期。")
        bubbles = report.get("bubbles")
        if (not isinstance(bubbles, dict) or type(bubbles.get("welcome")) is not int or
                bubbles["welcome"] != 1 or bubbles.get("buttons_stable") is not True or
                bubbles.get("long_text_fits") is not True or
                bubbles.get("replies") != [[1, 6, 5, 3], [2, 6, 4, 2], [5, 4, 5, 3]] or
                any(type(code) is not int for row in bubbles["replies"] for code in row)):
            raise PreviewError("隔离自测的 bubbles 未确认六种气泡、逐句样式、按键稳定性与长文本排版。")
        for key, bounds in (("glide_tail_pt", [(35.7, 35.8)] * 2 + [(38.6, 38.7)] * 2),
                            ("glide_last_quarter", [(0.12, 0.26)] * 4)):
            values = report.get(key)
            if (not isinstance(values, list) or len(values) != 4 or
                    any(type(v) not in (int, float) or not math.isfinite(v) or not lo <= v <= hi
                        for v, (lo, hi) in zip(values, bounds))):
                raise PreviewError(f"隔离自测的 {key} 不符合两档双向滑翔预期。")
        if report.get("native_store") is not True:
            raise PreviewError("隔离自测的 native_store 未确认系统 SQLite 存档隔离。")
        _validate_adoption(report.get("adoption"), out_dir)
        _validate_play(report.get("play"))
        _validate_roam(report.get("roam"))
        _validate_ledge(report.get("ledge"))
        _validate_chain(report.get("chain"))
        _validate_bubble(report.get("bubble"))
        _validate_companion(report.get("companion"))
        _validate_management(report.get("management"))
        if report.get("wine", False) is not False:
            raise PreviewError("隔离自测的 desktop 必须来自 macOS 宿主。")
        _validate_desktop(report.get("desktop"))
        _validate_images(out_dir, sandbox)


def default_is_app_running(target_app: Path) -> bool:
    if not target_app.exists():
        return False
    try:
        res = subprocess.run(["/usr/bin/pgrep", "-x", EXECUTABLE], capture_output=True, text=True)
    except OSError as exc:
        raise PreviewError("无法检测应用运行状态，已保守中止。") from exc
    if res.returncode in (0, 1):
        return res.returncode == 0
    raise PreviewError("无法检测应用运行状态，已保守中止。")


@contextmanager
def _exclusive_lock(lock_file: Path) -> Iterator[None]:
    _check_safe_path(lock_file)
    lock_file.parent.mkdir(parents=True, exist_ok=True)
    try:
        fd = os.open(lock_file, os.O_CREAT | os.O_RDWR | getattr(os, "O_NOFOLLOW", 0), 0o600)
    except OSError as exc:
        raise PreviewError(f"无法打开锁文件（拒绝符号链接或非法路径）：{lock_file}") from exc
    try:
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as exc:
            raise PreviewError("另一个预览安装任务正在进行，请稍后再试。") from exc
        yield
    finally:
        try:
            fcntl.flock(fd, fcntl.LOCK_UN)
        finally:
            os.close(fd)


def _load_state(state_file: Path) -> Optional[dict]:
    _check_safe_path(state_file)
    if not state_file.exists():
        return None
    if not state_file.is_file():
        raise PreviewError(f"受管状态文件无效：{state_file}")
    try:
        data = json.loads(state_file.read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        raise PreviewError("受管状态文件无法读取。") from exc
    if (not isinstance(data, dict) or data.get("managed_by") != "petverse-macos-preview" or
            type(data.get("schema")) is not int or data["schema"] != 1 or data.get("bundle_id") != BUNDLE_ID):
        raise PreviewError("受管状态文件标识无效。")
    return data


def _existing_app(bundle: Path) -> BundleMeta:
    try:
        info = _read_plist(bundle)
    except PreviewError as exc:
        raise PreviewError(f"目标路径存在陌生同名目录，拒绝覆盖：{bundle}") from exc
    if info.get("CFBundleIdentifier") != BUNDLE_ID:
        raise PreviewError(f"目标路径为其他应用（{info.get('CFBundleIdentifier')!r}），拒绝覆盖：{bundle}")
    _check_executable(bundle, info)
    return inspect_bundle(bundle, info)


def _matches_record(meta: BundleMeta, record: object) -> bool:
    return (isinstance(record, dict) and record.get("digest") == meta.digest and
            record.get("short_version") == meta.short_version and record.get("bundle_version") == meta.bundle_version)


def _save_state(state_file: Path, state: dict) -> None:
    _check_safe_path(state_file)
    state_file.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp_name = tempfile.mkstemp(dir=state_file.parent, prefix=".state-", suffix=".tmp")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            json.dump(state, f, ensure_ascii=False, indent=2)
            f.write("\n")
        os.replace(tmp_name, state_file)
    except Exception:
        if os.path.exists(tmp_name):
            os.unlink(tmp_name)
        raise


def _move_dir(src: Path, dst: Path) -> None:
    try:
        os.rename(src, dst)
    except OSError:
        shutil.copytree(src, dst, symlinks=False)
        shutil.rmtree(src)


def _copy_verified(src: Path, dst: Path, digest: str) -> None:
    shutil.copytree(src, dst, symlinks=False)
    if bundle_digest(dst) != digest:
        raise PreviewError("复制后的应用包校验不一致，已中止。")


def install_preview(
    source: Path, *, target: Optional[Path] = None, state_dir: Optional[Path] = None,
    assets_dir: Optional[Path] = None, verifiers: Optional[Verifiers] = None, dry_run: bool = False,
    platform: str = sys.platform, env: Optional[dict[str, str]] = None,
    _swap_hook: Optional[Callable[[Path, Path], None]] = None,
    _restore_hook: Optional[Callable[[Path, Path], None]] = None,
) -> InstallResult:
    ensure_local_macos(platform=platform, env=env)
    norm = lambda p: Path(os.path.abspath(os.path.expanduser(str(p))))
    src = norm(source)
    dst = norm(target) if target is not None else norm(Path.home() / "Applications" / APP_NAME)
    sdir = norm(state_dir) if state_dir is not None else norm(Path.home() / "Library" / "Application Support" / "PetVerse-Preview")
    if dst.name != APP_NAME:
        raise PreviewError(f"目标路径必须以 {APP_NAME} 结尾：{dst}")
    _check_safe_path(dst)
    _check_safe_path(sdir)
    if (dst.parent.exists() and not dst.parent.is_dir()) or (sdir.exists() and not sdir.is_dir()):
        raise PreviewError("目标父路径或状态路径不是有效目录。")
    if src.exists() and dst.exists() and src.resolve() == dst.resolve():
        raise PreviewError("源应用包与目标路径相同，拒绝原地覆盖。")

    active = verifiers or Verifiers(default_verify_signature, default_run_self_test, default_is_app_running)
    src_meta = validate_source(src, active, assets_dir=assets_dir)
    now, state_file = datetime.now(timezone.utc).isoformat(timespec="seconds"), sdir / "state.json"
    rec = lambda m, **kw: {"short_version": m.short_version, "bundle_version": m.bundle_version, "digest": m.digest, **kw}
    doc = lambda cur, prev: {"schema": 1, "managed_by": "petverse-macos-preview", "bundle_id": BUNDLE_ID, "target_path": str(dst), "current": cur, "previous": prev}

    with nullcontext() if dry_run else _exclusive_lock(sdir / "preview.lock"):
        state = _load_state(state_file)
        if state is not None and state.get("target_path") != str(dst):
            raise PreviewError("受管状态记录的目标路径不一致。")
        if not dst.exists():
            if state is not None:
                raise PreviewError("存在历史受管记录但目标应用缺失，请检查后再操作。")
            if dry_run:
                return InstallResult("dry_run_install", f"[dry-run] 将全新安装 {src_meta.short_version} 到 {dst}", dst, src_meta.short_version, src_meta.digest)
            dst.parent.mkdir(parents=True, exist_ok=True)
            stage = Path(tempfile.mkdtemp(dir=dst.parent, prefix=".petverse-new-"))
            try:
                _copy_verified(src, stage / APP_NAME, src_meta.digest)
                os.rename(stage / APP_NAME, dst)
            finally:
                shutil.rmtree(stage, ignore_errors=True)
            _save_state(state_file, doc(rec(src_meta, installed_at=now, adopted=False), None))
            return InstallResult("installed", f"已安装 PetVerse {src_meta.short_version} ({src_meta.bundle_version}) 到 {dst}", dst, src_meta.short_version, src_meta.digest)

        if not dst.is_dir():
            raise PreviewError(f"目标路径存在非应用文件，拒绝覆盖：{dst}")
        cur_meta = _existing_app(dst)
        if state is None:
            if cur_meta.digest != src_meta.digest:
                raise PreviewError("目标位置已存在未受管的 PetVerse.app 且内容不一致，拒绝覆盖。")
            if dry_run:
                return InstallResult("dry_run_adopt", f"[dry-run] 现有手动安装应用与已验包一致，将登记纳入管理：{dst}", dst, cur_meta.short_version, cur_meta.digest)
            _save_state(state_file, doc(rec(cur_meta, installed_at=now, adopted=True), None))
            return InstallResult("adopted", f"现有应用与已验包完全一致，已登记纳入管理（未改动文件）：{dst}", dst, cur_meta.short_version, cur_meta.digest)

        if not _matches_record(cur_meta, state.get("current")):
            raise PreviewError("受管应用内容与记录不一致，拒绝覆盖。")
        if cur_meta.digest == src_meta.digest:
            return InstallResult("up_to_date", f"已安装相同版本与内容（{cur_meta.short_version} / {cur_meta.bundle_version}），未作改动。", dst, cur_meta.short_version, cur_meta.digest)
        if src_meta.version_key < cur_meta.version_key:
            raise PreviewError(f"禁止自动降级：已安装 {cur_meta.short_version} ({cur_meta.bundle_version})，源包为 {src_meta.short_version} ({src_meta.bundle_version})。")
        if (cur_meta.short_version, cur_meta.bundle_version) not in MANAGED_BUILDS:
            raise PreviewError("无法确认受管应用的构建版本，拒绝覆盖。")
        if active.is_app_running(dst):
            raise PreviewError("PetVerse 正在运行，未退出应用也未改动文件。请退出后再重新运行。", exit_code=2)
        # Check the existing signature without ever launching a legacy host.
        active.verify_signature(dst)

        backup_path = sdir / BACKUP_NAME
        _check_safe_path(backup_path)
        if backup_path.exists():
            previous = state.get("previous")
            if not isinstance(previous, dict) or previous.get("backup_path") != str(backup_path):
                raise PreviewError("已有备份与受管记录不符，拒绝覆盖。")
            backup_meta = _existing_app(backup_path)
            if ((backup_meta.short_version, backup_meta.bundle_version) not in MANAGED_BUILDS or
                    not _matches_record(backup_meta, previous)):
                raise PreviewError("已有备份与受管记录不符，拒绝覆盖。")
        if dry_run:
            return InstallResult("dry_run_update", f"[dry-run] 将更新 {dst} 到 {src_meta.short_version}，并保留备份至 {backup_path}", dst, src_meta.short_version, src_meta.digest, backup_path)

        new_stage = Path(tempfile.mkdtemp(dir=dst.parent, prefix=".petverse-new-"))
        prev_stage = Path(tempfile.mkdtemp(dir=sdir, prefix=".petverse-prev-"))
        tmp_new, tmp_prev = new_stage / APP_NAME, prev_stage / BACKUP_NAME
        swap, restore = _swap_hook or os.rename, _restore_hook or _move_dir
        try:
            _copy_verified(src, tmp_new, src_meta.digest)
            _move_dir(dst, tmp_prev)
            try:
                swap(tmp_new, dst)
            except Exception as swap_err:
                try:
                    restore(tmp_prev, dst)
                except Exception as restore_err:
                    raise PreviewError(f"更新失败且恢复原应用失败，旧应用已保留于：{tmp_prev}") from restore_err
                raise swap_err
            old_bak_stage: Optional[Path] = None
            if backup_path.exists():
                old_bak_stage = Path(tempfile.mkdtemp(dir=sdir, prefix=".petverse-oldbak-"))
                os.rename(backup_path, old_bak_stage / BACKUP_NAME)
            os.rename(tmp_prev, backup_path)
            if old_bak_stage is not None:
                shutil.rmtree(old_bak_stage, ignore_errors=True)
        finally:
            shutil.rmtree(new_stage, ignore_errors=True)
            if prev_stage.exists() and not any(prev_stage.iterdir()):
                prev_stage.rmdir()

        _save_state(state_file, doc(rec(src_meta, installed_at=now, adopted=False), rec(cur_meta, backed_up_at=now, backup_path=str(backup_path))))
        return InstallResult("updated", f"已更新 PetVerse 到 {src_meta.short_version} ({src_meta.bundle_version})，上一版本备份于 {backup_path}。", dst, src_meta.short_version, src_meta.digest, backup_path)


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(prog="preview.py", description="将已验收的 PetVerse.app 安全安装到 ~/Applications/PetVerse.app。")
    parser.add_argument("--app", type=Path, default=None, help="已验收的 PetVerse.app 路径（默认：dist/mac/PetVerse.app）。")
    parser.add_argument("--dry-run", action="store_true", help="仅执行全部校验并预览动作，不改动文件。")
    args = parser.parse_args(argv)
    repo_root = Path(__file__).resolve().parents[2]
    source = args.app if args.app is not None else (repo_root / "dist" / "mac" / APP_NAME)
    try:
        res = install_preview(source, dry_run=args.dry_run)
    except PreviewError as exc:
        print(f"已中止：{exc}", file=sys.stderr)
        return exc.exit_code
    print(res.message)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
