#!/usr/bin/env bash
# Separate forward prediction from the initial accepted New Mexico fit.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${JO97_OUT:-"$PWD/local-evidence/jo97-20270102/regenerated-analysis"}
geometry=${JO97_GEOMETRY:-"$here/../geometry"}
web=${JO97_WEB:-"$here/../web"}
stem="$web/west/NM4-JO97-2"
report="$out/NM2-fit.txt"
grep -qx 'alignment_consistent=1' "$report"
dt=$(sed -n 's/^display_delta=//p' "$report")
hz=$(sed -n 's/^display_offset=//p' "$report")
prefix="$out/NM2-restart-fixed"
THROUGH_UTC_S=1798862189 "$out/work/tone_snr" "$stem.adpcm" "$stem.tsv" \
    "$geometry/NM2.orbit" "$out/observed-tones.tsv" 1798861918.208 "$prefix" "$dt" "$hz" .17 -1 2 -4000 4000
printf 'alignment_source=forced from NM2 early mean, no new fit or independent acceptance\n' >> "$prefix-fit.txt"
python3 "$here/summarize.py" "$prefix-series.csv" > "$prefix.tsv"
python3 _ref/satellites/RS-44/20270101-0125/pass/snr/aggregate.py \
    "$prefix-series.csv" "$prefix-1s-frozen20.csv" 1 frozen
python3 "$here/plot.py" "$out" "$geometry/fresh.csv" 1798861918.208 FW NM2 VA
