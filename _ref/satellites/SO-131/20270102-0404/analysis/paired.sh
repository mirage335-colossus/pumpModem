#!/usr/bin/env bash
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${SO131_OUT:-"$PWD/local-evidence/so131-20270102/regenerated"}
web=${SO131_WEB:-"$here/../web"}
trials=${SO131_TRIALS:-"$PWD/local-evidence/so131-20270102/trials"}
c++ -std=c++20 -O2 -Wall -Wextra -ffp-contract=off -Itests "$here/paired.cpp" -l:libfftw3f.so.3 -o "$out/work/paired"
"$out/work/paired" "$trials/AR-raw" "$trials/AR-raw-n32" "$out/AR-historical.tsv" "$web/central/AR-SO131-1.adpcm" .32 .25 > "$out/AR-paired.txt"
for d in AR-raw AR-raw-n32; do
  echo "$d" >> "$out/AR-paired.txt"
  (cd "$trials/$d"; sha256sum session.txt capture.tsv capture.f32le) >> "$out/AR-paired.txt"
done
"$out/work/paired" "$trials/AR--1100" "$trials/AR--1100-n32" "$out/AR-historical.tsv" "$web/central/AR-SO131-1.adpcm" .32 .25 "$trials/AR-raw" -1100 > "$out/AR-tracked-paired.txt"
for d in AR--1100 AR--1100-n32; do
  echo "$d" >> "$out/AR-tracked-paired.txt"
  (cd -- "$trials/$d"; sha256sum session.txt capture.tsv capture.f32le) >> "$out/AR-tracked-paired.txt"
done
