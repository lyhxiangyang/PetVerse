"""Create self-contained, locally ad-hoc-signed .app bundles; no dev server/CLI."""
import filecmp
import json
import os
import platform
import plistlib
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "out"
CACHE = ROOT / ".cache"
NAMES = {"native": "StarMoonNative", "tauri": "StarMoonTauri"}
DEPLOYMENT = "13.0"


def bundle(app):
    return ROOT / "dist" / (NAMES[app] + ".app")


def executable(app):
    return bundle(app) / "Contents" / "MacOS" / NAMES[app]


def copy_if_changed(src, dest):
    if not dest.exists() or not filecmp.cmp(src, dest, shallow=False):
        shutil.copyfile(src, dest)


def build(app):
    assert platform.system() == "Darwin"
    os.chdir(ROOT)
    CACHE.mkdir(exist_ok=True)
    os.environ.update(MACOSX_DEPLOYMENT_TARGET=DEPLOYMENT, CARGO_HOME=str(CACHE / "cargo"),
                      CARGO_TARGET_DIR=str(CACHE / "target"))
    name = NAMES[app]
    contents = bundle(app) / "Contents"
    resources, macos = contents / "Resources", contents / "MacOS"
    resources.mkdir(exist_ok=True, parents=True)
    macos.mkdir(exist_ok=True, parents=True)
    info = dict(CFBundleName=name, CFBundleExecutable=name, CFBundleDisplayName="星月龙猫 · " + app,
                CFBundlePackageType="APPL", CFBundleVersion="1", CFBundleShortVersionString="1.0.0",
                CFBundleIdentifier="local.petverse.benchmark." + app, CFBundleIconFile="Pet.icns",
                NSHighResolutionCapable=True, LSMinimumSystemVersion=DEPLOYMENT, LSUIElement=True)
    (contents / "Info.plist").write_bytes(plistlib.dumps(info))
    shutil.copyfile(OUT / "Pet.icns", resources / "Pet.icns")
    frame_dir = resources / "frames"
    frame_dir.mkdir(exist_ok=True)
    manifest = OUT / "frames/manifest.json"
    shutil.copyfile(manifest, frame_dir / "manifest.json")
    atlas = json.loads(manifest.read_text())["atlas"]
    if app == "native":
        objects = []
        for stem in ["PetHost", "PetPack"]:
            obj = CACHE / (stem + ".o")
            subprocess.check_call(["clang", "-O2", "-fobjc-arc", "-Wall", "-Wextra", "-Werror", "-c",
                                   "shared/" + stem + ".m", "-o", obj])
            objects.append(obj)
        binary = CACHE / name
        subprocess.check_call(["swiftc", "-O", "-whole-module-optimization",
                               "-target", platform.machine() + "-apple-macosx" + DEPLOYMENT,
                               "-import-objc-header", "shared/PetHost.h", "apps/native/main.swift", *objects,
                               "-o", binary, "-framework", "AppKit", "-framework", "SpriteKit",
                               "-framework", "Metal", "-framework", "QuartzCore"])
        (frame_dir / atlas).parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(OUT / "frames" / atlas, frame_dir / atlas)
    else:
        web = OUT / "web"
        web.mkdir(exist_ok=True)
        # Keep local Cargo source paths out of panic strings in the portable .app.
        os.environ["CARGO_ENCODED_RUSTFLAGS"] = "--remap-path-prefix=" + str(ROOT) + "=."
        subprocess.check_call(["node_modules/.bin/esbuild", "apps/tauri/ui/pet.js", "--bundle", "--minify",
                               "--target=safari16", "--outfile=out/pet.js"])
        for src in [Path("apps/tauri/ui/index.html"), OUT / "pet.js"]:
            copy_if_changed(src, web / src.name)
        (web / atlas).parent.mkdir(exist_ok=True, parents=True)
        copy_if_changed(OUT / "frames" / atlas, web / atlas)
        subprocess.check_call(["cargo", "build", "--locked", "--release", "--manifest-path", "apps/tauri/Cargo.toml"])
        binary = CACHE / "target/release/petverse-tauri"
    # Atomically replace the executable so even a manually opened instance keeps its mapping.
    tmp = macos / (name + ".new")
    shutil.copy(binary, tmp)
    tmp.replace(executable(app))
    subprocess.check_call(["codesign", "--force", "--sign", "-", "--timestamp=none", bundle(app)])
    subprocess.check_call(["codesign", "--verify", "--strict", bundle(app)])
    print("Release", bundle(app).relative_to(ROOT), flush=True)


if __name__ == "__main__":
    build(sys.argv[1])
