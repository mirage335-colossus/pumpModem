#!/usr/bin/env bash
# Reuse the January 2 paired measurement code verbatim except for the trial names.
set -euo pipefail
out=$(realpath "${1:?prepared directory}")
ref=$(realpath "${2:?built analysis reference executable}")
a=_ref/satellites/ISS/20270102-0419/analysis
export TMPDIR="$out"
(cd "$out/trials" && sha256sum --quiet -c "$out/trials.sha256")
"$ref" 1798864099.328 > "$out/control-tones.tsv"
sed 's/{"center","weaker","minus","plus","miss"}/{"weaker","late16","flat1765","late1765"}/' \
    "$a/controls/compare.cpp" > "$out/compare.cpp"
grep -Fq '{"weaker","late16","flat1765","late1765"}' "$out/compare.cpp"
c++ -std=c++20 -O2 -Wall -Wextra -Itests -I"$a/controls" "$out/compare.cpp" -l:libfftw3f.so.3 -o "$out/compare"
"$out/compare" "$out/trials" "$out/control-tones.tsv" "$a/Ntx-historical.tsv" > "$out/results.tsv" 2> "$out/check.txt"
cmp <(grep -E '^(weaker|Ntx_historical)[[:space:]]' "$a/controls/results.tsv") \
    <(grep -E '^(weaker|Ntx_historical)[[:space:]]' "$out/results.tsv")
