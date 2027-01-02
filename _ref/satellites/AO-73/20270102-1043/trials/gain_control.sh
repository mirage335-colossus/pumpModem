#!/usr/bin/env bash
# Replay the same common-gain operation with exactly zero additive noise.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
work=${AO73_SCORE_WORK:-"$here"}
export AO73_IF_WORK="$work/work" TMPDIR="$work/work"
src=_ref/satellites/RS-44/20270102-0150/replay/noise.cpp
raw=${1:?raw fixture}
prefix=${2:?cross-fit analysis prefix}
label="${raw##*/}-gain"
out="$work/noise/$label"
mkdir -p "$work"/{work,snr,receipts,noise}
test ! -e "$out"
# Adapt only the input validator in a scratch copy of the original generator.
test "$(grep -c -F 'rms<=0||rms>1' "$src")" -eq 1
sed -e 's/rms<=0||rms>1/rms<0||rms>1/' "$src" > "$TMPDIR/gain.cpp"
c++ -std=c++20 -O3 -ffp-contract=off -fno-fast-math "$TMPDIR/gain.cpp" -o "$TMPDIR/gain"
{
  "$TMPDIR/gain" "$raw" "$out" 0 0.125
  for f in capture.tsv session.txt; do cmp "$raw/$f" "$out/$f"; done
  (cd "$out"; sha256sum session.txt capture.tsv capture.f32le)
} > "$work/receipts/$label.log"
bash "$here/paired-drift.sh" "$raw" "$raw" "$prefix" 0 "$out" 0 0.125 > "$work/snr/$label.log"
grep -F 'reconstructed_added_noise_rms_before_gain=0 ' "$work/snr/$label.log"
grep -F 'all_samples_match=1' "$work/snr/$label.log"
