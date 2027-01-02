#!/usr/bin/env bash
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
study=_ref/satellites/SO-131/20270102-0404
raw=${SO131_RAW:-local-evidence/so131-20270102/trials/AR-raw}
raw=$(realpath "$raw")
label=${1:?label}
rms=${2:?rms}
dest="$here/trials/$label"
mkdir -p "$here/trials" "$here/results"
(cd "$raw" && sed -n '2,4p' "$OLDPWD/$study/results/AR-raw.log" | sha256sum --quiet -c -)
generator=noise
if [[ "$rms" =~ ^[1234] ]]; then generator=loud; fi
"$here/work/$generator" "$raw" "$dest" "$rms" .03125 > "$here/results/$label.noise"
grep -q 'outside_unit_range=0$' "$here/results/$label.noise"
"$here/work/paired" "$raw" "$dest" "$study/analysis/AR-historical.tsv" \
    "$study/web/central/AR-SO131-1.adpcm" "$rms" .03125 > "$here/results/$label.paired"
head -n 3 "$here/results/$label.paired"
