#!/bin/sh
# Run from a local checkout. No network, application launch, or installed profile.
set -eu
cd "$(git rev-parse --show-toplevel)"
legacy=9038394f695011912b3ea223f8d13510df5078ec
candidate=$(git rev-parse --verify "${1:-HEAD}^{commit}")
manifest=${2:-assets/starmoon/manifest.json}
src="$PWD/libs/pet-core/src"
probe="$src/store/tests/v07"
mkdir -p target
work=$(mktemp -d "$PWD/target/store-v07.XXXXXXXX")
trap 'rm -r "$work"' EXIT
build_probe() {
    tree="$work/$1-src"
    mkdir "$tree"
    git archive "$2" .cargo Cargo.toml Cargo.lock libs/pet-core \
        libs/contracts/pet_core.h assets/starmoon/manifest.json > "$work/source.tar"
    tar -xf "$work/source.tar" -C "$tree"
    if [ "$1" = current ]; then
        cp -R "$src/store.rs" "$src/store" "$tree/libs/pet-core/src/"
        cp "$manifest" "$tree/assets/starmoon/manifest.json"
    fi
    cargo build --manifest-path "$tree/Cargo.toml" --target-dir "$tree/target" \
        --offline --locked -p pet_core
    debug="$tree/target/debug"
    cc -std=c11 -Wall -Wextra -Werror -I"$tree/libs/contracts" "$probe/$1.c" \
        -L"$debug" -lpet_core "-Wl,-rpath,$debug" -o "$work/$1"
}
build_probe legacy "$legacy"
build_probe current "$candidate"

# Compile the candidate storage module as-is, using its locked dependencies.
# Each C program runs in its own process with its own pack.
cp -R "$src/store.rs" "$src/store" "$probe/roundtrip.rs" "$work/"
cd "$work"
set -- "$debug"/deps/librusqlite-*.rlib "$debug"/deps/libuuid-*.rlib
test "$#" = 2
rustc --edition 2024 --test -D warnings roundtrip.rs -L "dependency=$debug/deps" \
    --extern "rusqlite=$1" --extern "uuid=$2" -o roundtrip
TMPDIR="$work" ./roundtrip --nocapture
