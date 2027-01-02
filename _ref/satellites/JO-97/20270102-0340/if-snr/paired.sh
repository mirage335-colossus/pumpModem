#!/usr/bin/env bash
# Run from repository root. Inputs are read only.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
tools=${JO97_IF_WORK:-"$PWD/local-evidence/jo97-20270102/if-snr/work"}
src=_ref/satellites/RS-44/20270102-0150/analysis/if-snr/paired.cpp
mkdir -p "$tools"
if [[ ! -x "$tools/paired" || "$src" -nt "$tools/paired" || "$here/paired.patch" -nt "$tools/paired" || "$here/paired.sh" -nt "$tools/paired" ]]; then
    patch --batch -s --fuzz=0 -o "$tools/paired.$$.cpp" "$src" < "$here/paired.patch"
    c++ -std=c++20 -O2 -Wall -Wextra -fno-fast-math -ffp-contract=off "$tools/paired.$$.cpp" -l:libfftw3f.so.3 -o "$tools/paired.$$"
    mv -- "$tools/paired.$$.cpp" "$tools/paired.cpp"
    mv -- "$tools/paired.$$" "$tools/paired"
fi
if (($# != 4 && $# != 7)); then
  echo 'usage: paired.sh BASE RAW ANALYSIS_PREFIX SHIFT_HZ [NOISY RMS GAIN]' >&2; exit 2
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
exec "$tools/paired" "$@"
