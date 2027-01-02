#!/usr/bin/env bash
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${ISS_OUT:-"$PWD/local-evidence/iss-20270102/regenerated"}
testbase="$out/work/check"
c++ -std=c++20 -O2 -Wall -Wextra "$here/calibrate.cpp" -o "$out/work/calibrate"
"$out/work/calibrate" "$out/tones.tsv" "$testbase"
"$out/work/measure" "$testbase.s16" "$testbase.tsv" "$testbase.orbit" "$out/tones.tsv" 1008 1038 "$testbase" "$out/work/alphabet.tsv"
cp "$testbase-fit.txt" "$out/calibration.txt"
