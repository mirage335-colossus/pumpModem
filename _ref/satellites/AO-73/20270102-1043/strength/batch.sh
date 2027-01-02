#!/usr/bin/env bash
# Invoke from repo root with the AO73_ROOT containing the captures and orbit/stations/.
# Usage: batch.sh tagprefix last_utc_s exact_opening_utc_s [site_regex]
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${AO73_OUT:-"$here"}
root=${AO73_ROOT:-local-evidence/ao73-20270102}
prefix=$1 through=$2 start=$3 pattern=${4:-.*}
while read -r tag site audio lag end; do
    [[ "$tag" =~ $pattern ]] || continue
    stop=$through
    if [[ -n "$end" ]] && ((end<stop)); then stop=$end; fi
    "$here/track.sh" "$prefix$tag" "$root/$audio" "$root/orbit/stations/${site}39444.orbit.tsv" "$out/observed-tones.tsv" "$start" "$stop" "$lag"
done < "$here/sites.txt"
