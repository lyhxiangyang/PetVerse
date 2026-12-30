"""Package only the native platform admitted by the milestone workflow."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

from milestone import filename, guard

# These manifests bind the pack IDs, versions and both image digests.
BUILTIN_MANIFESTS = {
    "starmoon": "a4b8c6afb8da54dee33b2401c50eb6f7847e5bcae03216de0c285bf3e0978677",
    "qingya": "72058adac3b9fb9ec58898401e3c838bed4b7b367de9d46cf685d89770137b50",
}


def output(*args):
    return subprocess.check_output(args, encoding="utf-8").strip()


def crate_notice(package):
    name, version = package["name"], package["version"]
    folder = Path(package["manifest_path"]).parent
    license_id = "Zlib" if name == "foldhash" else "MIT"
    license_file = folder / "LICENSE-MIT"
    if name == "memchr":
        # Select only the reviewed MIT grant, with no fallback to a generic file.
        if (version, package["license"]) != ("2.8.4", "Unlicense OR MIT"):
            raise ValueError(f"Review the license for {name} {version}")
    elif package["license"] not in (license_id, "MIT OR Apache-2.0", "Apache-2.0 OR MIT", "MIT/Apache-2.0"):
        raise ValueError(f"Review the license for {name} {version}")
    elif not license_file.is_file():
        license_file = folder / "LICENSE"
    text = license_file.read_text(encoding="utf-8").strip()
    if not text:
        raise ValueError(f"Empty license for {name} {version}")
    return f"{name} {version} ({license_id})\nhttps://crates.io/crates/{name}/{version}\n\n{text}"


def write_notices(root, target):
    for name in ("LICENSE", "THIRD_PARTY_NOTICES.md"):
        shutil.copyfile(name, root / name)
    notices = root / "ThirdPartyNotices"
    notices.mkdir()
    docs = Path(output("rustc", "--print", "sysroot")) / "share/doc/rust"
    shutil.copyfile(docs / "COPYRIGHT-library.html", notices / "Rust-1.86.0-COPYRIGHT-library.html")
    shutil.copyfile(docs / "licenses/Apache-2.0.txt", notices / "Rust-Apache-2.0.txt")
    mit = (docs / "licenses/MIT.txt").read_text(encoding="utf-8")
    (notices / "Rust-MIT.txt").write_text(mit.replace(
        "Copyright (c) <year> <copyright holders>",
        "Copyright (c) The Rust Project Developers (https://thanks.rust-lang.org)"
    ), encoding="utf-8")

    # Follow normal (runtime) edges only, using the exact sources Cargo built.
    meta = json.loads(output("cargo", "metadata", "--locked", "--offline",
                             "--format-version=1", "--filter-platform", target))
    packages = {p["id"]: p for p in meta["packages"]}
    nodes = {n["id"]: n for n in meta["resolve"]["nodes"]}
    core = next(p["id"] for p in packages.values() if p["name"] == "pet_core")
    pending = [core]
    seen = set()
    texts = []
    while pending:
        key = pending.pop()
        if key in seen:
            continue
        seen.add(key)
        for dep in nodes[key]["deps"]:
            if any(k["kind"] is None for k in dep["dep_kinds"]):
                pending.append(dep["pkg"])
        if key == core:
            continue
        package = packages[key]
        texts.append(crate_notice(package))
        if package["name"] == "libsqlite3-sys":
            folder = Path(package["manifest_path"]).parent
            with (folder / "sqlite3/sqlite3.c").open(encoding="utf-8") as source:
                if "version 3.50.2" not in source.read(13000):
                    raise ValueError("Review the bundled SQLite version")
            (notices / "SQLite.txt").write_text(
                "SQLite 3.50.2\nThe embedded SQLite amalgamation is in the public domain.\n"
                "https://sqlite.org/copyright.html\nThe Rust bindings are listed in Rust-crates.txt.\n",
                encoding="utf-8")
    (notices / "Rust-crates.txt").write_text("\n\n---------\n\n".join(sorted(texts)) + "\n", encoding="utf-8")


def copy_builtin_packs(source, destination, assets=Path("assets")):
    def plain_directory(path):
        return path.is_dir() and not path.is_symlink() and not (hasattr(path, "is_junction") and path.is_junction())

    for root in (source, assets):
        if not plain_directory(root) or not set(BUILTIN_MANIFESTS).issubset(entry.name for entry in root.iterdir()):
            raise ValueError(f"Missing built-in pack under {root}")
    files = {"manifest.json", "atlas.png", "portrait.png"}
    for pack, digest in BUILTIN_MANIFESTS.items():
        built, reference = source / pack, assets / pack
        for folder in (built, reference):
            if not plain_directory(folder) or {entry.name for entry in folder.iterdir()} != files:
                raise ValueError(f"Unexpected pack layout: {folder}")
            for name in files:
                path = folder / name
                if path.is_symlink() or not path.is_file():
                    raise ValueError(f"Invalid pack file: {path}")
        manifest = (reference / "manifest.json").read_bytes()
        if hashlib.sha256(manifest).hexdigest() != digest:
            raise ValueError(f"Unexpected manifest: {pack}")
        expected = {"manifest.json": digest, **json.loads(manifest)["sha256"]}
        output_dir = destination / pack
        output_dir.mkdir()
        for name in sorted(files):
            data = (built / name).read_bytes()
            if data != (reference / name).read_bytes() or hashlib.sha256(data).hexdigest() != expected[name]:
                raise ValueError(f"Unexpected asset: {pack}/{name}")
            (output_dir / name).write_bytes(data)


def stage(root, mac, target):
    write_notices(root, target)
    if mac:
        src = Path("dist/mac/PetVerse.app")
        app = root / "PetVerse.app"
        resources = app / "Contents/Resources"
        for name in ("Contents/Info.plist", "Contents/MacOS/PetVerse", "Contents/Resources/PetVerse.icns"):
            (app / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(src / name, app / name)
        copy_builtin_packs(src / "Contents/Resources", resources)
    else:
        for name in ("PetVerse.exe", "pet_core.dll"):
            shutil.copy(Path("dist/win") / name, root / name)
        copy_builtin_packs(Path("dist/win"), root)
    if mac:
        legal = resources / "Legal"
        legal.mkdir()
        for name in ("LICENSE", "THIRD_PARTY_NOTICES.md"):
            shutil.copyfile(root / name, legal / name)
        shutil.copytree(root / "ThirdPartyNotices", legal / "ThirdPartyNotices")
        subprocess.run(["codesign", "--force", "--sign", "-", "--timestamp=none", app], check=True)


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def inventory(root):
    files = {}
    for path in root.rglob("*"):
        if path.is_file():
            if not path.stat().st_size:
                raise ValueError(f"Empty file: {path}")
            files[path.relative_to(root)] = sha256(path)
    return files


def main():
    platform, target = {
        "darwin": ("macOS-arm64", "aarch64-apple-darwin"),
        "win32": ("Windows-x64", "x86_64-pc-windows-msvc"),
    }[sys.platform]
    version, commit = guard(platform)
    os.environ.pop("GH_TOKEN", None)
    mac = sys.platform == "darwin"
    rust = output("rustc", "-vV").splitlines()
    if "release: 1.86.0" not in rust or f"host: {target}" not in rust:
        raise ValueError(f"Expected Rust 1.86.0 for {target}")
    archive = Path("dist") / filename(version, commit, platform)
    with tempfile.TemporaryDirectory(dir="dist") as work:
        root = Path(work) / "package"
        root.mkdir()
        stage(root, mac, target)
        expected = inventory(root)
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
            for name in sorted(expected):
                z.write(root / name, name)
        extracted = Path(work) / "extracted"
        if mac:
            subprocess.run(["ditto", "-x", "-k", archive, extracted], check=True)
            app = extracted / "PetVerse.app"
            binary = app / "Contents/MacOS/PetVerse"
            if not os.access(binary, os.X_OK) or output("lipo", "-archs", binary) != "arm64":
                raise ValueError("Expected an executable arm64 binary")
            subprocess.run(["codesign", "--verify", "--strict", app], check=True)
        else:
            with zipfile.ZipFile(archive) as z:
                z.extractall(extracted)
            binary = extracted / "PetVerse.exe"
        if inventory(extracted) != expected:
            raise ValueError("Extracted files differ from the staged build")
        subprocess.run([binary, "--self-test", Path(work) / "evidence"], check=True, timeout=240)
    digest = sha256(archive)
    print(f"{digest}  {archive.name}")
    if "GITHUB_OUTPUT" in os.environ:
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as f:
            print(f"path={archive.as_posix()}\nsha256={digest}", file=f)
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as f:
            print(f"**{archive.name}**\n\nSHA-256 `{digest}`", file=f)


if __name__ == "__main__":
    main()
