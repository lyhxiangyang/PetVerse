#!/usr/bin/env python3
"""External checks for the signed app's isolated --self-test-pack route."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def check_autonomy(starts, coverage, upgraded):
    check(isinstance(starts, list) and len(starts) == 2, "25 秒自主起始次数")
    check(isinstance(coverage, list) and len(coverage) == 3 and coverage[:2] == starts, "自主连续第三次")
    check(all(isinstance(clip, str) for clip in coverage)
          and set(coverage) == ({"tap", "flash"} if upgraded else {"tap"}), "自主池")


def check_autonomy_rejections():
    for starts, coverage, upgraded in (
        (["tap", "tap"], ["tap", "tap", "tap"], True),
        (["flash", "tap"], ["tap", "flash", "tap"], True),
        (["tap", "tap"], ["tap", "tap", "unknown"], False),
        (["tap", "flash"], ["tap", "flash", "unknown"], True),
    ):
        try:
            check_autonomy(starts, coverage, upgraded)
        except AssertionError:
            continue
        raise AssertionError("非法自主覆盖通过")


def check_replay(output, manifest, upgraded):
    result = json.loads((output / "report.json").read_bytes())
    check(result["schema"] == 6, "旧网格版本必须保持 schema 6")
    check(result["passed"] is True and result["id"] == manifest["packId"] and result["default_name"] == "校验", "领养")
    check([result[k] for k in ("cell", "columns", "rows", "baseline")] ==
          [128, 3, 3 if upgraded else 2, 112], "布局")
    check(result["alpha_hit"] and result["corner_passthrough"], "实体与透明像素")
    check(result["hold_tile"] == (7 if upgraded else 0), "拖动回退或新格")
    check(result["ledge_error_pt"] <= 1e-6 and result["ledge_error_104_pt"] <= 1e-6, "窗沿脚底")
    check(result["menu"] == (["闪烁", "变色"] if upgraded else ["闪烁"]), "菜单")
    check(result["proactive_available"] is False and result["proactive_wake"] == 0
          and result["proactive_options"] == 0 and type(result["examples_drawn"]) is int
          and result["examples_drawn"] > 0, "预览仅提供手动示例")
    check(result["menu_first_clips"] == (["blink", "flash"] if upgraded else ["blink"]), "菜单分派")
    check(result["samples_ms"] == [0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400], "时钟")
    expected = ([6] * 4 + [1] * 4 + [8] * 2 + [6] * 4 + [0] if upgraded
                else [4, 4] + [1] * 4 + [5] * 6 + [0] * 3)
    clip = "flash" if upgraded else "blink"
    check(not result["can_walk"] and not result["can_run"] and not result["autonomous_moved"], "缺少走跑时产生位移")
    check(result["welcome_text"] == speech["welcome"] and result["greet_reply"] == speech["replies"]["greet"][0]["text"]
          and result["greet_clip"] == clip, "框架欢迎和首句回复")
    check((result["welcome_bubble"], result["greet_bubble"]) == (1, 1), "框架首句气泡")
    check_autonomy(result["autonomous_starts"], result["autonomous_coverage"], upgraded)
    check(result["reunion_clip"] == "" and result["reunion_day"] == 1, "未绑定重逢仍然表演")
    check(result["zone_flipped"] and not result["turned_zone_flipped"], "反向释放")
    check(result["menu_next_ms"][-2] == 1 and result["menu_next_ms"][1 if not upgraded else 3] == 1,
          "菜单非等速时钟")
    for key in ("menu", "face", "zone", "reduced", "turned_zone", "opposite"):
        ordinary = key == "opposite" or (key in ("zone", "turned_zone") and not upgraded)
        tiles = expected
        if ordinary:
            tiles = [3] * 5 + [2] * 4 + [3] * 4 + [0, 0]
        if key == "reduced":
            tiles = [8 if upgraded else 5] * 14 + [0]
        check(result[key + "_tiles"] == tiles, key + " 逐格回放")
        check(result[key + "_clips"] == (["tap"] * 15 if ordinary else [clip] * 14 + ["sit"]), key + " 片段边界")
    for key in ("face", "menu"):
        png = (output / (key + ".png")).read_bytes()
        check(png.startswith(b"\x89PNG\r\n\x1a\n") and struct.unpack(">II", png[16:24]) == (96, 96), "离屏绘制")


def fixture_png(visible, beats=None):
    # By default the second cell is intentionally unused and transparent.
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    header = struct.pack(">IIBBBBB", 32, 16, 8, 6, 0, 0, 0)
    blue, amber = b"\x81\xbf\xfe\xff", b"\xfe\xb0\x31\xff"
    first, second = (blue if visible else bytes(4)) * 16, bytes(64)
    if beats:
        first = blue * 6 + amber * 10
        second = {"valid": blue * 11 + amber * 5, "mirror": amber * 10 + blue * 6,
                  "same": first, "blank": bytes(64)}[beats]
    row = b"\0" + first + second
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
            chunk(b"IDAT", zlib.compress(row * 16)) + chunk(b"IEND", b""))


def check_loader(binary, packs):
    source = packs / "a"
    with tempfile.TemporaryDirectory(prefix="petverse-pack-") as temp:
        root = Path(temp)
        pack = root / "测试 & 空格"
        out = root / "out"
        manifest = pack / "manifest.json"
        atlas = pack / "atlas.png"
        portrait = pack / "portrait.png"

        def run(directory=pack, ok=False):
            process = subprocess.run([binary, "--self-test-pack", directory, out],
                                     capture_output=True, timeout=15)
            if ok:
                check(process.returncode == 0, process.stderr.decode(errors="replace"))
                return json.loads((out / "report.json").read_bytes())
            check(process.returncode == 1 and b"PetVerse" in process.stderr, "坏包未明确拒绝")
            check(not out.exists() and os.fsencode(root) not in process.stderr, "失败产生输出或泄漏路径")

        pack.mkdir()
        run()
        for file in ("manifest.json", "atlas.png", "portrait.png"):
            shutil.copyfile(source / file, pack / file)
        alias = root / "alias"
        alias.symlink_to(pack, target_is_directory=True)
        run(alias)
        for file in (manifest, atlas, portrait):
            file.unlink()
            file.symlink_to(source / file.name)
            run()
            file.unlink()
            os.mkfifo(file)
            run()
            file.unlink()
            file.touch()
            run()
            with file.open("wb") as stream:
                stream.truncate(32 * 1024 * 1024 + 1)
            run()
            shutil.copyfile(source / file.name, file)
        manifest.write_bytes(b'{"schema":6,' + manifest.read_bytes()[1:])
        run()
        shutil.copyfile(source / manifest.name, manifest)
        raw = json.loads(manifest.read_bytes())
        for schema in (4, 5):
            manifest.write_text(json.dumps({**raw, "schema": schema}))
            run()
        for bad in ("cloud", "Cloud", "path/to/a/font", 1, None):
            manifest.write_text(json.dumps({**raw, "welcomeBubble": bad}))
            run()
        manifest.write_text(json.dumps(raw))
        for file in (atlas, portrait):
            file.write_bytes(b"not-a-png")
            run()
            raw["sha256"][file.name] = hashlib.sha256(file.read_bytes()).hexdigest()
            manifest.write_text(json.dumps(raw))
            run()
            shutil.copyfile(source / file.name, file)
            raw = json.loads((source / manifest.name).read_bytes())
            manifest.write_text(json.dumps(raw))
        # An arbitrary minimal pack must load without any manual events.
        data = {key: raw[key] for key in ("schema", "version", "sha256")}
        data.update(packId="abcdefba-0000-4000-a000-222222222222", displayName="测试", defaultName="测试",
                    cell=16, rows=1, columns=2, baseline=12,
                    actions=[{"id": "rest", "frames": [0], "fps": 4, "loop": True}],
                    events={"pose.base": "rest"})

        def set_atlas(content):
            atlas.write_bytes(content)
            data["sha256"]["atlas.png"] = hashlib.sha256(content).hexdigest()
            manifest.write_text(json.dumps(data))
        set_atlas(fixture_png(False))
        run()
        set_atlas(fixture_png(True)[:-1])
        run()
        data["actions"][0]["reduced"] = 1
        set_atlas(fixture_png(True))
        run()
        del data["actions"][0]["reduced"]
        set_atlas(fixture_png(True))
        # A single optional binding needs neither flight nor the cross group.
        # Keep the second cell physically distinct even for identical pixels.
        data["actions"].append({"id": "home", "frames": [0, 1], "ms": [90, 810], "reduced": 1})
        data["events"]["corner.nest"] = "home"
        for beats in ("mirror", "same", "blank"):
            set_atlas(fixture_png(True, beats))
            run()
        data["cellMap"] = [0, 0]
        set_atlas(fixture_png(True, "valid"))
        run()
        del data["cellMap"]
        for partial in ("ledge.hide", "cross.ready", "cross.point"):
            data["events"][partial] = "home"
            set_atlas(fixture_png(True, "valid"))
            run()
            del data["events"][partial]
        set_atlas(fixture_png(True, "valid"))
        home = run(ok=True)
        check(home["passed"] and home["face_clip"] == "rest" and home["menu"] == [],
              "仅绑定搭窝的新包没有独立加载")
        # Independent files, same accepted geometry. The runtime must
        # reject equal, reflected and blank chain beats before opening.
        shutil.rmtree(out)
        original = data
        data = json.loads(json.dumps(original))
        del data["events"]["corner.nest"]
        data["schema"] = 7
        data["facing"] = "left"
        data["zones"] = {"front": [{"part": "pin", "rect": [0.0, 0.0, 1.0, 1.0]}]}
        data["actions"][0]["zones"] = "front"
        data["actions"].append({"id": "tap", "frames": [0], "ms": [400]})
        data["events"].update({"chain.repeat": "home", "touch.part.pin": "tap"})
        data["chains"] = [{"from": "pin", "to": "pin", "mark": "ring", "at": [0.31, 0.5]}]
        for beats in ("same", "mirror", "blank"):
            set_atlas(fixture_png(True, beats))
            run()
        data["chains"][0]["at"] = [0.01, 0.5]
        set_atlas(fixture_png(True, "valid"))
        run()
        data["chains"][0]["at"] = [0.31, 0.5]
        set_atlas(fixture_png(True, "valid"))
        chain = run(ok=True)
        check(chain["passed"] and chain["schema"] == 7 and chain["face_clip"] == "tap" and
              chain["face_next_ms"][-1] == 6000, "合法独立接龙未在完整首段后展示")
        data = original
        data["actions"].pop()
        del data["events"]["corner.nest"]
        set_atlas(fixture_png(True))
        parent = root / "nested"
        parent.mkdir()
        pack = pack.rename(parent / pack.name)
        link = root / "ancestor"
        link.symlink_to(parent, target_is_directory=True)
        # Resolve only the parent through a symlink. The pack leaf is regular.
        report = run(link / pack.name, ok=True)
        check(report["menu"] == [] and report["menu_tiles"] == [] and report["face_clip"] == "rest",
              "无表演、空白尾格的最小角色无法回放")
        check(report["reunion_clip"] == "", "没有问候动作的最小包凭空重逢")


def check_reunion(binary):
    source = binary.parents[1] / "Resources" / "starmoon"
    with tempfile.TemporaryDirectory(prefix="petverse-reunion-") as temp:
        root = Path(temp)
        pack = root / "pack"
        shutil.copytree(source, pack)
        manifest = pack / "manifest.json"
        data = json.loads(manifest.read_bytes())
        images = [pack / file for file in ("atlas.png", "portrait.png")]
        before = [hashlib.sha256(path.read_bytes()).digest() for path in images]
        for number, clip in enumerate(("idle.wash", "h.sneeze")):
            data["events"].update({"reunion.calm": clip, "reunion.play": clip})
            manifest.write_text(json.dumps(data), encoding="utf-8")
            out = root / str(number)
            subprocess.run([binary, "--self-test-pack", pack, out], check=True, timeout=15)
            report = json.loads((out / "report.json").read_bytes())
            check(report["reunion_clip"] == clip, "仅修改清单没有改变重逢动作")
            check(before == [hashlib.sha256(path.read_bytes()).digest() for path in images], "重逢回放改动了 PNG")


def check_bubbles(binary, packs):
    with tempfile.TemporaryDirectory(prefix="petverse-bubbles-") as temp:
        root = Path(temp)
        pack = root / "copy"
        shutil.copytree(packs / "a", pack)
        manifest = pack / "manifest.json"
        data = json.loads(manifest.read_bytes())
        for key, value in (("replies", speech["replies"]), ("welcome", "注入"), ("welcomeBubble", "mist"),
                           ("help", "注入"), ("proactive", {}), ("id", "test.grid"), ("patLabel", "注入")):
            manifest.write_text(json.dumps({**data, key: value}))
            out = root / key
            process = subprocess.run([binary, "--self-test-pack", pack, out], timeout=15, capture_output=True)
            check(process.returncode == 1 and b"PetVerse" in process.stderr and not out.exists(),
                  "未拒绝已经废弃的语料或身份字段")
        del data["events"]["chat.greet"]
        manifest.write_text(json.dumps(data))
        out = root / "no-chat-motion"
        subprocess.run([binary, "--self-test-pack", pack, out], timeout=15, check=True)
        result = json.loads((out / "report.json").read_bytes())
        check((result["welcome_bubble"], result["greet_bubble"]) == (1, 1)
              and result["welcome_text"] == speech["welcome"]
              and result["greet_reply"] == speech["replies"]["greet"][0]["text"]
              and result["greet_clip"] == "sit", "缺少聊天动作影响了语料或播放了无关动作")


if __name__ == "__main__":
    binary, packs, evidence = map(Path, sys.argv[1:])
    speech_path = (Path(os.environ["PV_EXCHANGE"]) / "zh-CN.json" if os.environ.get("PV_EXCHANGE") else
                   Path(__file__).resolve().parents[2] / "libs/pet-core/src/speech/zh-CN.json")
    speech = json.loads(speech_path.read_bytes())
    fixtures = [json.loads((packs / key / "manifest.json").read_bytes()) for key in ("a", "b")]
    check(fixtures[0]["packId"] != fixtures[1]["packId"], "两套校验包使用相同包编号")
    check_autonomy_rejections()
    check_replay(evidence / "a", fixtures[0], False)
    check_replay(evidence / "b", fixtures[1], True)
    check_loader(binary, packs)
    check_reunion(binary)
    check_bubbles(binary, packs)
    print("角色包回放与文件、摘要、解码及透明格边界通过。")
