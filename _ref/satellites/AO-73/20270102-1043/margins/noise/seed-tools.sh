#!/bin/bash
# Make only the previous fixed noise seed variable, on generation and verification.
set -euo pipefail
w=$(realpath -e -- "${1:?prepared scratch}")
r=_ref/satellites/AO-73/20270102-1043
s=_ref/satellites/RS-44/20270102-0150
j=_ref/satellites/JO-97/20270102-0340
b=$w/bin
export TMPDIR="$b"
patch -s --batch --fuzz=0 -o "$b/jo.cpp" "$s/analysis/if-snr/paired.cpp" < "$j/if-snr/paired.patch"
patch -s --batch --fuzz=0 -o "$b/paired.cpp" "$b/jo.cpp" < "$r/trials/paired-drift.patch"
for tool in noise paired; do
    input=$b/$tool.cpp
    if [[ $tool = noise ]]; then input=$s/replay/noise.cpp; fi
    test "$(grep -Fc 'engine(44909);' "$input")" = 1
    sed -e '1i#include <cstdlib>' \
        -e 's/engine(44909);/engine(std::stoul(std::getenv("AO73_NOISE_SEED") ? std::getenv("AO73_NOISE_SEED") : ""));/' \
        -e 's/seed=44909 requested_rms/seed="<<std::getenv("AO73_NOISE_SEED")<<" requested_rms/' \
        "$input" > "$b/$tool-seeded.cpp"
    ! grep -q '44909' "$b/$tool-seeded.cpp" || exit 1
    flags=()
    if [[ $tool = paired ]]; then flags=(-l:libfftw3f.so.3); fi
    c++ -std=c++20 -O2 -Wall -Wextra -fno-fast-math -ffp-contract=off "$b/$tool-seeded.cpp" "${flags[@]}" -o "$b/$tool"
done
raw="$w/live/trials/FW-raw"
"$b/paired" "$raw" "$raw" "$r/strength/FW-drift" 0 > "$w/measurements/baseline.log"
# Require identical numeric baseline calibration to the original.
cmp <(grep '^baseline whole' "$r/trials/snr/FW-raw.log") <(grep '^baseline whole' "$w/measurements/baseline.log")
