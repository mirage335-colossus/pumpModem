#!/usr/bin/env bash
set -euo pipefail
if [[ $# -ne 2 ]]; then echo "usage: smoke.sh DATA_DIR OUTPUT_DIR" >&2; exit 2; fi
data=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
root=$(cd "$(dirname "$0")" && pwd)
"$root/build.sh" "$out/bin"
"$out/bin/beacon-search" --self-test
"$out/bin/waterfall-analyze" --self-test
"$out/bin/waterfall-rank" --self-test
"$out/bin/grid-search" --self-test "$data/timeline.tsv"
"$out/bin/cw-check" "$data" FW inject
"$out/bin/cw-check" "$data" NM inject
"$out/bin/lowcheck" "$data"
"$out/bin/timing-line" "$data" NM 145931452
"$out/bin/spectrum" "$data" FW 1798517258 1798517290 > "$out/fw-spectrum.tsv"
echo "Offline smoke checks completed; outputs are under $out"
