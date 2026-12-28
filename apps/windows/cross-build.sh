#!/usr/bin/env bash
# Build the Windows GUI and embedded self-test only. The official Rust DLL and
# starmoon pack must be placed alongside it before running on Windows.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
out="${1:-$root/dist/win-cross}"
include="${PV_EXCHANGE:-$root/libs/contracts}"
test -f "$include/pet_core.h" || { echo 'Missing pet_core.h' >&2; exit 1; }
mkdir -p "$out"
out="$(cd "$out" && pwd)"
portrait="$root/assets/starmoon/portrait.png"
if [[ -n "${PV_EXCHANGE:-}" ]]; then portrait="$include/starmoon/portrait.png"; fi
rcflags=(-O coff)
if [[ -f "$portrait" ]]; then
    node "$root/apps/windows/icon.mjs" "$portrait" "$out/PetVerse.ico"
    rcflags+=(-D PV_HAS_ICON -I "$out")
fi
(
    cd "$root/apps/windows"
    "${WINDRES:-x86_64-w64-mingw32-windres}" "${rcflags[@]}" PetVerse.rc -o "$out/PetVerse.res.o"
)
"${CXX:-x86_64-w64-mingw32-clang++}" -std=c++17 -O2 -Wall -Wextra -Wpedantic \
    -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -I"$include" \
    "$root"/apps/windows/src/*.cpp "$root"/apps/windows/tests/*.cpp "$out/PetVerse.res.o" \
    -static -municode -mwindows -lgdiplus -lcomctl32 -lshcore -lshell32 -lole32 -luuid \
    -lgdi32 -luser32 -ldwmapi -o "$out/PetVerse.exe"
echo "$out/PetVerse.exe"
