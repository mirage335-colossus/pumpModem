#!/usr/bin/env bash
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${AO73_OUT:-"$here"}
sed '/^ ofstream report/,$d' "$out/work/tone_snr.cpp" > "$out/work/drift.cpp"
cat "$here/drift.inc" >> "$out/work/drift.cpp"
c++ -std=c++20 -O2 -Itests "$out/work/drift.cpp" -l:libfftw3f.so.3 -o "$out/work/drift"
