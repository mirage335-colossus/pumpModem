#!/usr/bin/env bash
set -euo pipefail
d=$(cd "$(dirname -- "$0")" && pwd)
trials=$(realpath "${1:?path to all prepared trials}")
out=${2:?private output}
mkdir -p "$out/work"
field=_ref/satellites/SO-50
for pass in 1629 1807; do
    (cd "$field/20261229-$pass/recordings" && sha256sum -c --quiet SHA256SUMS)
done
for trial in AR24-n0 AR24-n1 AR24-n3; do
    for f in capture.tsv session.txt; do cmp "$trials/AR-1807A-0/$f" "$trials/$trial/$f"; done
done
c++ -std=c++20 -Wall -Wextra -O2 -Itests -I_ref/satellites/ISS/20270102-0419/analysis "$d/tones.cpp" -l:libfftw3f.so.3 -o "$out/work/tones"
"$out/work/tones" "$trials" "$field" "$out"
gzip -9n -c "$out/series.tsv" > "$out/series.tsv.gz"
