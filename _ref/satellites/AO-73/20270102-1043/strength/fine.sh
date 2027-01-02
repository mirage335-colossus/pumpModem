#!/usr/bin/env bash
# Secondary diagnostic after observing the primary speed limit in the first 90 s.
# One training visit per knot. Match its time to the parity-specific midpoint.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${AO73_OUT:-"$here"}
mkdir -p "$out/fine/work"
sed -e 's/span=7.68/span=2.56/' -e 's/reach=10/reach=6/' \
    -e 's/(j+.5)\*span/(j+.25+.5*parity)*span/' \
    -e 's/rel\/span-.5/rel\/span-.25-.5*parity/' \
    "$out/work/drift.cpp" > "$out/fine/work/drift.cpp"
nice -n 12 c++ -std=c++20 -O2 -Itests "$out/fine/work/drift.cpp" -l:libfftw3f.so.3 -o "$out/fine/work/drift"
cp "$out/observed-tones.tsv" "$out/fine/"
