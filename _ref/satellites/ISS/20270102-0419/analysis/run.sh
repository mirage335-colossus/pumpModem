#!/usr/bin/env bash
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${ISS_OUT:-"$PWD/local-evidence/iss-20270102/regenerated"}
geometry=${ISS_GEOMETRY:-"$here/../geometry"}
web=${ISS_WEB:-"$here/../web"}
mode=$1
if [[ "$mode" = reference ]]; then
    "$out/work/reference" "$2" "$out/work/alphabet.tsv" > "$out/tones.tsv" 2> "$out/calendars.txt"
    exit
fi
start=$(sed -n '1s/^.* start=\([0-9.]*\) period=.*$/\1/p' "$out/tones.tsv")
[[ "$start" =~ ^[0-9]+\.[0-9]+$ ]]
anchor=${start%%.*}
fraction=${start##*.}
measure_window() {
 local tag=$1 when=$2 cutoff=$3 site file
 while read -r site file; do
    "$out/work/measure" "$web/$file" "$web/${file%.*}.tsv" "$geometry/$site.orbit" "$out/tones.tsv" "$when" "$cutoff" "$out/$site$tag" "$out/work/alphabet.tsv"
 done < "$here/sites.tsv"
}
case "$mode" in
 data) measure_window "" "$start" "$((anchor+25))" ;;
 controls)
    measure_window "-before" "$((anchor-35)).$fraction" "$((anchor+25))"
    measure_window "-after" "$((anchor+35)).$fraction" "$((anchor+60))"
    ;;
 *) echo 'Expected reference, data or controls.' >&2; exit 2 ;;
esac
