#!/usr/bin/env bash
# From the repository root, reproduce the native converter in this scratch copy.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
export TMPDIR="$here"
original=_ref/satellites/RS-44/20270101-wideif/source/build_raw.cpp
base=_ref/satellites/SO-131/20270102-0404/replay/builder.patch
tmp=$(mktemp -d "$here/.build.XXXXXXXX")
trap 'rm -f -- "$tmp"/{base.cpp,build_raw.cpp,build_raw_live}; rmdir -- "$tmp"' EXIT
patch -s --fuzz=0 -o "$tmp/base.cpp" "$original" < "$base"
patch -s --fuzz=0 -o "$tmp/build_raw.cpp" "$tmp/base.cpp" < "$here/builder.patch"
c++ -std=c++20 -O3 -Wall -Wextra -Wpedantic -Itests -Iinclude -Isrc "$tmp/build_raw.cpp" \
    src/search_fft.cpp src/satellite/catalog.cpp -o "$tmp/build_raw_live"
mv -fT "$tmp/build_raw_live" "$here/build_raw_live"
sha256sum "$original" "$base" "$here/builder.patch" "$here/build_raw_live"
