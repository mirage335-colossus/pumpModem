#!/usr/bin/env bash
# From repository root after the normal dev libraries are built.
set -euo pipefail
export LC_ALL=C
here=$(cd -- "$(dirname -- "$0")" && pwd)
archive=${AO73_ARCHIVE:-_ref/satellites/AO-73/20270102-1043}
export AO73_OUT=${AO73_OUT:-"$PWD/local-evidence/ao73-20270102/regenerated-strength"}
export AO73_ROOT="$AO73_OUT/input"
mkdir -p "$AO73_OUT" "$AO73_ROOT"
out=$AO73_OUT
while read -r name site audio lag end; do
  file=$archive/web/$audio
  mkdir -p "$AO73_ROOT/$(dirname "$audio")"
  cp "${file%.*}.tsv" "$AO73_ROOT/${audio%.*}.tsv"
  if test -f "$file"; then cp "$file" "$AO73_ROOT/$audio"
  else cat "$file".[0-9][0-9] > "$AO73_ROOT/$audio"; fi
done < "$here/sites.txt"
mkdir -p "$AO73_ROOT/orbit"
cp -r "$archive/orbit/stations" "$AO73_ROOT/orbit/"
"$here/build.sh"
"$here/build-drift.sh"
"$out/work/generate_reference" 1798887088.128373 > "$out/observed-tones.tsv"
"$here/fine.sh"
"$here/checks.sh"
for dir in "$out" "$out/fine"; do
    AO73_OUT="$dir" "$here/batch.sh" '' 1798887385 1798887088.128
    python3 "$here/pooled.py" "$dir"/[A-Z]*-drift-series.csv "$dir"/{late31-fw,old-fw,pre-fw,pre-observed-fw}-drift-series.csv > "$dir/pooled.tsv"
    python3 -B "$here/visits.py" "$dir" "$AO73_ROOT/orbit/stations"
    python3 -B "$(dirname "$0")/intervals.py" "$dir" > "$dir/intervals.tsv"
done
python3 "$here/plot.py" "$out/fine"
"$here/lags.sh"
python3 "$here/prefixes.py" "$out" "$AO73_ROOT" "$AO73_ROOT/orbit/stations" > "$out/inputs.tsv"
