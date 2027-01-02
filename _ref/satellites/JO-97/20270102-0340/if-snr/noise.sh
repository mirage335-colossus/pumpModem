#!/usr/bin/env bash
# Make a paired GUI Replay pass fixture from the repository root.
set -euo pipefail
if (($# != 4)); then echo 'usage: noise.sh INPUT_DIR NEW_OUTPUT_DIR RMS GAIN' >&2; exit 2; fi
here=$(cd -- "$(dirname -- "$0")" && pwd)
tool_dir=${JO97_IF_WORK:-"$PWD/local-evidence/jo97-20270102/if-snr/work"}
source=_ref/satellites/RS-44/20270102-0150/replay/noise.cpp
mkdir -p "$tool_dir"
if [[ ! -x "$tool_dir/noise" || "$source" -nt "$tool_dir/noise" || "$here/noise.sh" -nt "$tool_dir/noise" ]]; then
  c++ -std=c++20 -O3 -ffp-contract=off -fno-fast-math "$source" -o "$tool_dir/noise.$$"
  mv -- "$tool_dir/noise.$$" "$tool_dir/noise"
fi
printf 'input=%s output=%s requested_rms=%s gain=%s seed=44909\n' "${1##*/}" "${2##*/}" "$3" "$4"
output=$("$tool_dir/noise" "$@")
echo "$output"
for f in capture.tsv session.txt; do cmp "$1/$f" "$2/$f"; done
for dir in "$1" "$2"; do
  printf '%s\n' "${dir##*/}"
  (cd -- "$dir"; sha256sum capture.f32le capture.tsv session.txt)
done
if [[ "$output" != *" outside_unit_range=0" ]]; then
  echo 'Invalid test input. Preserve receipt and retry with lower common gain at another destination.' >&2
  exit 1
fi
