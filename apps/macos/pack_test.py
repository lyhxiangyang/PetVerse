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


def check_replay(output, upgraded):
    result = json.loads((output / "report.json").read_bytes())
    check(result["passed"] and result["id"] == "test.grid" and result["default_name"] == "校验", "领养")
    check([result[k] for k in ("cell", "columns", "rows", "baseline")] ==
          [128, 3, 3 if upgraded else 2, 112], "布局")
    check(result["alpha_hit"] and result["corner_passthrough"], "实体与透明像素")
    check(result["hold_tile"] == (7 if upgraded else 0), "拖动回退或新格")
    check(result["ledge_error_pt"] <= 1e-6 and result["ledge_error_104_pt"] <= 1e-6, "窗沿脚底")
    check(result["menu"] == (["闪烁", "变色"] if upgraded else ["闪烁"]), "菜单")
    check(result["proactive_available"] is False and result["proactive_wake"] == 0
          and result["proactive_options"] == 0, "无主动字段的旧包必须静默")
    check(result["menu_first_clips"] == (["blink", "flash"] if upgraded else ["blink"]), "菜单分派")
    check(result["samples_ms"] == [0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400], "时钟")
    expected = ([6] * 4 + [1] * 4 + [8] * 2 + [6] * 4 + [0] if upgraded
                else [4, 4] + [1] * 4 + [5] * 6 + [0] * 3)
    clip = "flash" if upgraded else "blink"
    check(not result["can_walk"] and not result["can_run"] and not result["autonomous_moved"], "缺少走跑时产生位移")
    check(result["greet_reply"] == ("校验扩展" if upgraded else "校验基础") and result["greet_clip"] == clip, "回复")
    check((result["welcome_bubble"], result["greet_bubble"]) == (1, 1), "旧网格的默认气泡")
    check(set(result["autonomous_starts"][:2]) == ({"tap", "flash"} if upgraded else {"tap"}), "自主池")
    check(result["reunion_clip"] == "tap" and result["reunion_day"] == 1, "旧网格缺省重逢")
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


def fixture_png(visible):
    # A 2 x 1 atlas. The second cell is intentionally unused and transparent.
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    header = struct.pack(">IIBBBBB", 32, 16, 8, 6, 0, 0, 0)
    row = b"\0" + (b"\x81\xbf\xfe\xff" if visible else bytes(4)) * 16 + bytes(64)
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
        manifest.write_bytes(b'{"schema":3,' + manifest.read_bytes()[1:])
        run()
        shutil.copyfile(source / manifest.name, manifest)
        raw = json.loads(manifest.read_bytes())
        for bad in ("Cloud", "path/to/a/font", 1, None):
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
        data.update(id="test.empty", displayName="测试", defaultName="测试",
                    cell=16, rows=1, columns=2, baseline=12,
                    actions=[{"id": "rest", "frames": [0], "fps": 4}], events={"pose.sit": "rest"})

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
            data["reunion"] = {"calm": clip, "play": clip}
            manifest.write_text(json.dumps(data), encoding="utf-8")
            out = root / str(number)
            subprocess.run([binary, "--self-test-pack", pack, out], check=True, timeout=15)
            report = json.loads((out / "report.json").read_bytes())
            check(report["reunion_clip"] == clip, "仅修改清单没有改变重逢动作")
            check(before == [hashlib.sha256(path.read_bytes()).digest() for path in images], "重逢回放改动了 PNG")


def check_bubbles(binary, packs):
    # The same text and gesture appear in both entries. Only the order of
    # presentation metadata changes between runs of the same executable.
    with tempfile.TemporaryDirectory(prefix="petverse-bubbles-") as temp:
        root = Path(temp)
        pack = root / "copy"
        shutil.copytree(packs / "a", pack)
        manifest = pack / "manifest.json"
        data = json.loads(manifest.read_bytes())
        entry = data["replies"]["greet"][0]
        replies = [{**entry, "bubble": style} for style in ("mist", "night")]
        for welcome, expected in (("note", (4, 6)), ("ears", (2, 3))):
            data["welcomeBubble"] = welcome
            data["replies"]["greet"] = replies
            manifest.write_text(json.dumps(data))
            out = root / welcome
            subprocess.run([binary, "--self-test-pack", pack, out], check=True, timeout=15)
            result = json.loads((out / "report.json").read_bytes())
            check((result["welcome_bubble"], result["greet_bubble"]) == expected, "只改样式并重排回复未生效")
            check(result["greet_reply"] == "校验基础" and result["greet_clip"] == "blink", "气泡改变语义")
            replies.reverse()


if __name__ == "__main__":
    binary, packs, evidence = map(Path, sys.argv[1:])
    check_replay(evidence / "a", False)
    check_replay(evidence / "b", True)
    check_loader(binary, packs)
    check_reunion(binary)
    check_bubbles(binary, packs)
    print("角色包回放与文件、摘要、解码及透明格边界通过。")
