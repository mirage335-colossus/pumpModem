#!/usr/bin/env bash
# From repository root. The original source remains unchanged.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
export TMPDIR="$here"
original=_ref/satellites/RS-44/20270101-wideif/source/build_raw.cpp
tmp=$(mktemp -d "$here/.build.XXXXXXXX")
trap 'rm -f -- "$tmp"/build_raw{.cpp,_live}; rmdir -- "$tmp"' EXIT
patch -s --fuzz=0 -o "$tmp/build_raw.cpp" "$original" < "$here/builder.patch"
c++ -std=c++20 -O3 -Wall -Wextra -Wpedantic -Itests -Iinclude -Isrc "$tmp/build_raw.cpp" \
    src/search_fft.cpp src/satellite/catalog.cpp -o "$tmp/build_raw_live"
mv -fT "$tmp/build_raw_live" "$here/build_raw_live"
sha256sum "$original" "$here/builder.patch" "$here/build_raw_live"
