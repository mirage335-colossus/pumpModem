#!/usr/bin/env bash
# TAG AUDIO SITE_ORBIT_TS REFERENCE_TS START_UTC_S THRU_RECEIPT_UTC_S
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${AO73_OUT:-"$here"}
old=_ref/satellites/RS-44/20270101-0125/pass
tag=$1 audio=$2 orbit=$3 ref=$4 start=$5 through=$6
prefix="$out/$tag"
# Require complete receiver timestamps through the exclusive cutoff.
THROUGH_UTC_S="$through" nice -n 12 "$out/work/tone_snr" "$audio" "${audio%.*}.tsv" "$orbit" \
    "$ref" "$start" "$prefix" fit .17 -1 2 -4000 7000
if grep -qx 'alignment_consistent=1' "$prefix-fit.txt"; then
    python3 "$old/snr/aggregate.py" "$prefix-series.csv" "$prefix-1s-frozen20.csv" 1 frozen
    python3 "$old/snr/aggregate.py" "$prefix-series.csv" "$prefix-1s-frozen48.csv" 1 frozen48
    python3 "$old/snr/aggregate.py" "$prefix-series.csv" "$prefix-1s-tracked20.csv" 1
fi
