#!/usr/bin/env bash
# Run the two negative template controls, Dec 31 positive and a +31 s time shift.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${AO73_OUT:-"$here"}
root=${AO73_ROOT:-local-evidence/ao73-20270102}
old=_ref/satellites/AO-73/20261231-1107
fw=$root/texas/AO73FW-1.s16
orb=$root/orbit/stations/FW39444.orbit.tsv
"$out/work/generate_reference" 1798715527.155 > "$out/old-tones.tsv"
"$out/work/generate_reference" 1798887086 > "$out/preview-tones.tsv"
"$here/measure.sh" old-fw "$old/remote/AO73FW-01.s16" "$old/pass/FW39444.orbit.tsv" "$out/old-tones.tsv" 1798715527.168 1798715830
"$here/measure.sh" FW "$fw" "$orb" "$out/observed-tones.tsv" 1798887088.128 1798887385
for dir in "$out" "$out/fine"; do
  export AO73_OUT="$dir"
  "$here/track.sh" old-fw "$old/remote/AO73FW-01.s16" "$old/pass/FW39444.orbit.tsv" "$out/old-tones.tsv" 1798715527.168 1798715830 .10
  "$here/track.sh" pre-fw "$fw" "$orb" "$out/preview-tones.tsv" 1798886700 1798886997 .10
  "$here/track.sh" pre-observed-fw "$fw" "$orb" "$out/observed-tones.tsv" 1798886700 1798886997 .10
  "$here/track.sh" late31-fw "$fw" "$orb" "$out/observed-tones.tsv" 1798887119.128 1798887410 .10
done
