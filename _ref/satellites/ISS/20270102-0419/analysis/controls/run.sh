#!/usr/bin/env bash
# Run at repository root with the synthetic controls already materialized.
set -euo pipefail
d=$(cd -- "$(dirname -- "$0")" && pwd)
trials=$(realpath "${1:?injection trials directory}")
ref=$(realpath "${2:?path to compiled analysis reference}")
out=${3:?private output directory}
mkdir -p "$out"
for x in OR-0 center weaker minus plus miss; do
    name=$x
    if [[ $x == OR-0 ]]; then name=background; fi
    (cd "$trials/$x" && sha256sum --quiet -c "$d/../../injection/$name.sha256")
done
"$ref" 1798864099.328 > "$out/control-tones.tsv"
c++ -std=c++20 -O2 -Wall -Wextra -Itests "$d/compare.cpp" -l:libfftw3f.so.3 -o "$out/compare"
"$out/compare" "$trials" "$out/control-tones.tsv" "$d/../Ntx-historical.tsv" > "$out/results.tsv" 2> "$out/check.txt"
