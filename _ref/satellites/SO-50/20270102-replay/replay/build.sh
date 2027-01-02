#!/usr/bin/env bash
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
export TMPDIR="$here"
{ awk '/^namespace datapump::audio \{/{exit}{print}' tests/test_so50_replay.cpp; cat "$here/emit.cpp"; } |
 c++ -std=c++20 -O2 -Itests -Iinclude -Isrc -x c++ - src/satellite/catalog.cpp -l:libfftw3f.so.3 -o "$here/emit"
