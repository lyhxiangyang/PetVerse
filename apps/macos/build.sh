#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."

if [[ "$(uname -s)" != Darwin ]]; then
  echo "PetVerse for macOS 需要 macOS 14 及以上和 Swift 工具链。" >&2
  exit 1
fi

flags=(-O -whole-module-optimization)
if [[ "${1:-}" == --offscreen ]]; then
  : "${PV_MAC_OUTPUT:?请指定独立的离屏输出目录}"
  flags=(-D PETVERSE_DEV -Onone -whole-module-optimization)
fi

header=libs/contracts/pet_core.h
library=target/release/libpet_core.a
assets=assets
# Explicit opt-in for local integration while dependencies are in separate worktrees.
if [[ -n "${PV_EXCHANGE:-}" ]]; then
  header="$PV_EXCHANGE/pet_core.h"
  library="$PV_EXCHANGE/libpet_core.a"
  assets="$PV_EXCHANGE"
  if [[ "${1:-}" == --offscreen ]]; then assets="${PV_MAC_ASSETS:-$assets}"; fi
fi
for input in "$header" "$library" "$assets"/{starmoon,qingya}/{manifest.json,atlas.png,portrait.png}; do
  if [[ ! -s "$input" ]]; then
    echo "缺少 ${input}，请先构建 core 并核对内置角色资源。" >&2
    exit 1
  fi
done

output="${PV_MAC_OUTPUT:-$PWD/dist/mac}"
mkdir -p "$output"
scratch="$(mktemp -d "$output/.build.XXXXXXXX")"
trap 'rm -rf "$scratch"' EXIT
# Match the entire C surface before linking. Unreferenced symbols in a
# static archive can otherwise go missing without a linker diagnostic.
sed -nE 's/^[a-z0-9_]+ (pv_[a-z0-9_]+)\(.*/\1/p' "$header" | LC_ALL=C sort > "$scratch/header"
if ! /usr/bin/nm -gUj "$library" > "$scratch/symbols" 2> "$scratch/nm.log"; then
  cat "$scratch/nm.log" >&2
  exit 1
fi
sed -nE 's/^_(pv_[a-z0-9_]+)$/\1/p' "$scratch/symbols" | LC_ALL=C sort > "$scratch/library"
if [[ "$(LC_ALL=C sort -u "$scratch/header" | wc -l)" -ne 58 ]] ||
   ! diff -u "$scratch/header" "$scratch/library"; then
  echo "核心库与头文件的 58 个公开入口不一致。" >&2
  exit 1
fi
bundle="$scratch/PetVerse.app"
resources="$bundle/Contents/Resources"
mkdir -p "$resources"/{starmoon,qingya} "$bundle/Contents/MacOS"
cp apps/macos/Info.plist "$bundle/Contents/Info.plist"
/usr/bin/plutil -lint "$bundle/Contents/Info.plist"
for file in {starmoon,qingya}/{atlas.png,manifest.json,portrait.png}; do
  /usr/bin/ditto --norsrc --noextattr --noacl "$assets/$file" "$resources/$file"
  /usr/bin/cmp "$assets/$file" "$resources/$file"
done

# Omit debug paths to static library objects before signing the executable.
xcrun swiftc -target arm64-apple-macos14.0 -warnings-as-errors "${flags[@]}" -Xlinker -S \
  -module-name PetVerse -import-objc-header "$header" apps/macos/Sources/*.swift \
  "$library" -liconv -lz -framework CryptoKit -framework AppKit -framework CoreGraphics -framework ImageIO \
  -o "$bundle/Contents/MacOS/PetVerse"

if [[ "${1:-}" == --offscreen ]]; then
  mkdir -p "$output/scratch"
  export TMPDIR="$output/scratch"
  "$bundle/Contents/MacOS/PetVerse" --self-test-desk "$output/evidence"
  exit 0
fi

xcrun swift apps/macos/Icon.swift "$resources/starmoon/portrait.png" "$scratch/PetVerse.iconset"
/usr/bin/iconutil -c icns "$scratch/PetVerse.iconset" -o "$resources/PetVerse.icns"
/usr/bin/codesign --force --sign - --timestamp=none "$bundle"
/usr/bin/codesign --verify --strict "$bundle"
rm -rf "$output/PetVerse.app"
mv "$bundle" "$output/PetVerse.app"
echo "已构建 $output/PetVerse.app"
