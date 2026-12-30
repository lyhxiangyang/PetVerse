#!/usr/bin/env bash
# Build the Windows GUI and embedded self-test only. Place the official Rust DLL
# and both bundled packs (starmoon, qingya) beside it before running on Windows.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
out="${1:-$root/dist/win-cross}"
include="${PV_EXCHANGE:-$root/libs/contracts}"
test -f "$include/pet_core.h" || { echo 'Missing pet_core.h' >&2; exit 1; }
mkdir -p "$out"
out="$(cd "$out" && pwd)"
assets="$root/assets/starmoon"
if [[ -n "${PV_EXCHANGE:-}" ]]; then assets="$include/starmoon"; fi
node "$root/apps/windows/tests/exports.mjs" "$include/pet_core.h"
node "$root/apps/windows/icon.mjs" "$assets/portrait.png" "$out/PetVerse.ico"
node --experimental-sqlite "$root/apps/windows/tests/profile.mjs" "$out"
rcflags=(-O coff -D PV_HAS_ICON -I "$out")
(
    cd "$root/apps/windows"
    "${WINDRES:-x86_64-w64-mingw32-windres}" "${rcflags[@]}" PetVerse.rc -o "$out/PetVerse.res.o"
)
"${CXX:-x86_64-w64-mingw32-clang++}" -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror \
    -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -I"$include" \
    "$root"/apps/windows/src/*.cpp "$root"/apps/windows/tests/*.cpp "$out/PetVerse.res.o" \
    -static -Wl,--no-insert-timestamp -municode -mwindows -lgdiplus -lcomctl32 -lshcore -lshell32 -lole32 -luuid \
    -lgdi32 -luser32 -ldwmapi -lbcrypt -lshlwapi -lwtsapi32 -o "$out/PetVerse.exe"
echo "$out/PetVerse.exe"
