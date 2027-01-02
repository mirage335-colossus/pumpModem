#!/usr/bin/env bash
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${SO131_OUT:-"$PWD/local-evidence/so131-20270102/regenerated"}
geometry=${SO131_GEOMETRY:-"$here/../geometry"}
web=${SO131_WEB:-"$here/../web"}
measure_window() {
 local tag=$1 start=$2 cutoff=$3 site path
 for site in AR WV FL; do
    path="$web/east/SO131-20270102-$site-1"
    if [[ "$site" == AR ]]; then path="$web/central/AR-SO131-1"; fi
    "$out/work/measure" "$path.adpcm" "$path.tsv" "$geometry/$site.orbit" "$out/tones.tsv" "$start" "$cutoff" "$out/$site$tag" "$out/work/alphabet.tsv"
 done
}
measure_window "" 1798862948.352 1798862976
measure_window "-before" 1798862913.352 1798862976
measure_window "-after" 1798862983.352 1798863010
python3 "$here/summarize.py" "$out"
