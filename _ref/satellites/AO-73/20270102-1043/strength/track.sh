#!/usr/bin/env bash
# TAG AUDIO SITE_ORBIT_TS REFERENCE_TS START_UTC_S THRU_RECEIPT_UTC_S [lag_s]
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${AO73_OUT:-"$here"}
tag=$1 audio=$2 orbit=$3 ref=$4 start=$5 through=$6 lag=${7:-.17}
THROUGH_UTC_S="$through" nice -n 12 "$out/work/drift" "$audio" "${audio%.*}.tsv" "$orbit" \
    "$ref" "$start" "$out/$tag" 0 0 "$lag"
