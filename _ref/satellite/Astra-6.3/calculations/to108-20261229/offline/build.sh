#!/usr/bin/env bash
set -euo pipefail
if [[ $# -ne 1 ]]; then echo "usage: build.sh OUTPUT_DIR" >&2; exit 2; fi
src=$(cd "$(dirname "$0")/source" && pwd)
out=$(mkdir -p "$1" && cd "$1" && pwd)
cxx=${CXX:-c++}
flags=(-std=c++20 -O3 -DNDEBUG -Wall -Wextra -Wno-unused-parameter)
libs=(-l:libfftw3f.so.3)
compile() { local name=$1 file=$2; echo "[build] $name"; "$cxx" "${flags[@]}" "$src/$file" -o "$out/$name" "${libs[@]}"; }
compile project project.cpp
compile partial partial.cpp
compile fragments fragments/detect.cpp
compile fragments-synth fragments/synth.cpp
compile grid-search grid-search/search.cpp
compile markers markers.cpp
compile shifted shifted.cpp
compile drift drift/drift.cpp
compile drift-synth drift/synth.cpp
compile beacon-search beacon/search.cpp
compile beacon-rank-sweep beacon/rank_sweep.cpp
compile cw-check cw/check.cpp
compile lowcheck lowcheck/line.cpp
compile timing-line timing/line.cpp
compile waterfall-analyze waterfall/analyze.cpp
compile waterfall-rank waterfall/rank.cpp
compile spectrum view/spectrum.cpp
echo "Built offline diagnostics in $out"
