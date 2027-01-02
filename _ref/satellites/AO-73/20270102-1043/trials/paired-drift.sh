#!/usr/bin/env bash
# Run from repository root. Inputs are read only.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
tools=${AO73_IF_WORK:-"$PWD/local-evidence/ao73-20270102/trials/work"}
src=_ref/satellites/RS-44/20270102-0150/analysis/if-snr/paired.cpp
original=_ref/satellites/JO-97/20270102-0340/if-snr/paired.patch
mkdir -p "$tools"
if [[ ! -x "$tools/paired-drift" || "$original" -nt "$tools/paired-drift" || "$src" -nt "$tools/paired-drift" || "$here/paired-drift.patch" -nt "$tools/paired-drift" || "$here/paired-drift.sh" -nt "$tools/paired-drift" ]]; then
    patch --batch -s --fuzz=0 -o "$tools/jo97.$$.cpp" "$src" < "$original"
    patch --batch -s --fuzz=0 -o "$tools/paired-drift.$$.cpp" "$tools/jo97.$$.cpp" < "$here/paired-drift.patch"
    c++ -std=c++20 -O2 -Wall -Wextra -fno-fast-math -ffp-contract=off "$tools/paired-drift.$$.cpp" -l:libfftw3f.so.3 -o "$tools/paired-drift.$$"
    mv -- "$tools/paired-drift.$$.cpp" "$tools/paired-drift.cpp"
    mv -- "$tools/paired-drift.$$" "$tools/paired-drift"
fi
if (($# != 4 && $# != 7)); then
  echo 'usage: paired-drift.sh BASE RAW ANALYSIS_PREFIX SHIFT_HZ [NOISY RMS GAIN]' >&2; exit 2
fi
if (($# == 7)); then
  for f in capture.tsv session.txt; do cmp "$1/$f" "$5/$f"; done
fi
for dir in "$1" "$2" "${5:-}"; do
  [[ -n "$dir" ]] || continue
  [[ "$dir" != "${previous:-}" ]] || continue
  printf '%s\n' "${dir##*/}"
  (cd -- "$dir"; sha256sum capture.f32le capture.tsv session.txt)
  previous=$dir
done
exec "$tools/paired-drift" "$@"
