#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
if [[ "${1:-}" != --built ]]; then
  bash apps/macos/build.sh
fi

app="${PV_MAC_OUTPUT:-$PWD/dist/mac}/PetVerse.app"
bin="$app/Contents/MacOS/PetVerse"
out="${PV_TEST_OUTPUT:-$PWD/dist/mac-selftest}"
/usr/bin/codesign --verify --strict "$app"
node tools/test-star-extension.mjs "$bin"
if [[ -n "${PV_EXCHANGE:-}" ]]; then
  packs="$PV_EXCHANGE/test-grid"
else
  packs="$(mktemp -d "${TMPDIR:-/tmp}/petverse-grid.XXXXXXXX")"
  trap 'rm -rf "$packs"' EXIT
  node assets/tests/grid.mjs "$packs"
fi
evidence="${PV_PACK_TEST_OUTPUT:-$PWD/dist/pack-test}"
before="$(/usr/bin/shasum -a 256 "$bin")"
"$bin" --self-test "$out"
"$bin" --self-test-pack "$packs/a" "$evidence/a"
"$bin" --self-test-pack "$packs/b" "$evidence/b"
python3 -B apps/macos/pack_test.py "$bin" "$packs" "$evidence"
[[ "$before" == "$(/usr/bin/shasum -a 256 "$bin")" ]]
/usr/bin/codesign --verify --strict "$app"
echo "两次角色包回放使用相同的签名程序，SHA-256 ${before%% *}"
