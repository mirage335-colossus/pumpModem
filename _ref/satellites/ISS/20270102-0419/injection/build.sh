#!/usr/bin/env bash
set -euo pipefail
here=$(cd -- "$(dirname "$0")" && pwd)
export TMPDIR="$here"
sed -n '/^class MeasuredResponse {/,/^};/p' _ref/satellites/RS-44/20270101-wideif/source/build_raw.cpp > "$here/response.inc"
(
 cd build/dev
 libs=$(ninja -t commands test_satellite_transfer | tail -1 | sed -E 's/^.* -o test_satellite_transfer +//;s/ +&&.*$//')
 c++ -std=c++20 -O2 -pipe -ffp-contract=off -fno-fast-math -I../../include -I../../src -I../../tests "$here/inject.cpp" -o "$here/inject" $libs -l:libasound.so.2 -l:libfftw3f.so.3 -pthread
)
c++ -std=c++20 -O2 "$here/verify.cpp" -o "$here/verify"
