#!/usr/bin/env bash
# From the repository root. Start and cutoffs derive from the station observation.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
export JO97_OUT=${JO97_OUT:-"$PWD/local-evidence/jo97-20270102/regenerated-analysis"}
export JO97_GEOMETRY=${JO97_GEOMETRY:-"$here/../geometry"}
web=${JO97_WEB:-"$here/../web"}
mode=$1 start=$2 through=$3
case "$mode" in
  early|all|control) ;;
  *) echo 'expected early, all or control' >&2; exit 2;;
esac
input=(
  "FW central/FW-JO97-1.s16"
  "Ntx central/Ntx-JO97-1.adpcm"
  "FL east/JO97-20270102-FL-1.adpcm"
  "NM2 west/NM4-JO97-1.adpcm"
  "VA east/JO97-20270102-VA-1.adpcm"
  "WV east/JO97-20270102-WV-1.adpcm"
)
out="$JO97_OUT"
aligned=()
table=()
failure=0
for entry in "${input[@]}"; do
    read -r site path <<< "$entry"
    tag="$site"
    if [[ "$mode" = control ]]; then
        [[ "$site" = FW || "$site" = Ntx ]] || continue
        tag="$site-control"
    fi
    cutoff="$through"
    if [[ "$mode" = all && "$site" = NM2 ]]; then
        cutoff=1798862081.800   # end of first KD5OH segment, excludes last packet
    fi
    echo "Measuring $tag"
    if ! bash "$here/measure.sh" "$tag" "$site" "$web/$path" "$start" "$cutoff"; then
        echo "Unavailable $tag" >&2
        failure=1
        continue
    fi
    grep -E '^((even|odd)_fit_(offset|delta)|alignment_consistent|untouched_late_frozen_mean_log_ratio)=' "$out/$tag-fit.txt"
    if [[ "$mode" = early ]]; then
        mkdir -p "$out/early"
        cp "$out/$tag-fit.txt" "$out/early/"
    fi
    if grep -qx 'alignment_consistent=1' "$out/$tag-fit.txt"; then
        aligned+=("$site")
        table+=("$out/$tag-series.csv")
    fi
done
if [[ "$mode" = all ]]; then
    python3 "$here/summarize.py" "${table[@]}" > "$out/summary.tsv"
    python3 "$here/summarize.py" --tracked "${table[@]}" > "$out/tracked.tsv"
    if [[ "${#aligned[@]}" -gt 0 ]]; then
        python3 "$here/plot.py" "$out" "$JO97_GEOMETRY/fresh.csv" "$start" "${aligned[@]}"
        python3 "$here/plot.py" --tracked "$out" "$JO97_GEOMETRY/fresh.csv" "$start" "${aligned[@]}"
    fi
fi
exit "$failure"
