#!/usr/bin/env bash
# Prepare a fresh working tree of the offline day-specific calculations.
set -euo pipefail
if (( $# != 1 )); then echo 'Usage: build.sh NEW_DIRECTORY' >&2; exit 2; fi
tools=$(cd "$(dirname "$0")" && pwd)
python3 "$tools/adapt.py" "$1"
work=$(cd "$1" && pwd)
bash "$work/offline/build.sh" "$work/bin"
for check in stationary slot beacon/paired grid-search/wide project-clock partial-clock; do
    "${CXX:-c++}" -std=c++20 -O2 "$work/offline/source/$check.cpp" \
        -o "$work/bin/${check##*/}" -l:libfftw3f.so.3
done
