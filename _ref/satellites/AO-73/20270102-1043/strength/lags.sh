#!/usr/bin/env bash
# Secondary transport-lag sensitivity, fixed +/- 100 ms around the adopted lag.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${AO73_OUT:-"$here"}
root=${AO73_ROOT:-local-evidence/ao73-20270102}
export AO73_OUT="$out/fine"
while read -r tag site audio lag end; do
    case "$tag" in
      FW) lo=0 hi=.200;;
      LV|MB) lo=.070 hi=.270;;
      *) continue;;
    esac
    for t in "$lo" "$hi"; do
       "$here/track.sh" "delay-$tag-$t" "$root/$audio" "$root/orbit/stations/${site}39444.orbit.tsv" "$out/observed-tones.tsv" 1798887088.128 1798887385 "$t"
    done
done < "$here/sites.txt"
python3 "$here/pooled.py" "$AO73_OUT"/delay-*-drift-series.csv > "$AO73_OUT/lag-sensitivity.tsv"
