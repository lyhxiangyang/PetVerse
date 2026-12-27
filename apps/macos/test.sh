#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
if [[ "${1:-}" != --built ]]; then
  bash apps/macos/build.sh
fi

app=dist/mac/PetVerse.app
out="${PV_TEST_OUTPUT:-$PWD/dist/mac-selftest}"
/usr/bin/codesign --verify --strict "$app"
"$app/Contents/MacOS/PetVerse" --self-test "$out"
