#!/usr/bin/env bash
# TAG SITE AUDIO START_UTC_S THROUGH_UTC_S. Set JO97_OUT and JO97_GEOMETRY to override.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${JO97_OUT:-"$PWD/local-evidence/jo97-20270102/regenerated-analysis"}
geometry=${JO97_GEOMETRY:-"$here/../geometry"}
old=_ref/satellites/RS-44/20270101-0125/pass
tag=$1 site=$2 audio=$3 start=$4 through=$5
prefix="$out/$tag"
# The same public pattern is used for timed pre-transmission negative controls.
THROUGH_UTC_S="$through" "$out/work/tone_snr" "$audio" "${audio%.*}.tsv" "$geometry/$site.orbit" \
    "$out/observed-tones.tsv" "$start" "$prefix" fit .17 -1 2 -4000 4000
if grep -qx 'alignment_consistent=1' "$prefix-fit.txt"; then
    python3 "$old/snr/aggregate.py" "$prefix-series.csv" "$prefix-1s-frozen20.csv" 1 frozen
    python3 "$old/snr/aggregate.py" "$prefix-series.csv" "$prefix-1s-frozen48.csv" 1 frozen48
    python3 "$old/snr/aggregate.py" "$prefix-series.csv" "$prefix-1s-tracked20.csv" 1
fi
