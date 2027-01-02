#!/usr/bin/env bash
# Run at repo root with this study's compiled builder (see README).
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")/.." && pwd)
out=${RS44_WORK:-"$PWD/local-evidence/rs44-20270102"}
audio=${RS44_AUDIO:-"$here/web"}
response="$PWD/_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/IF-response.csv"
site=${1:?site}; variant=${2:?raw, 0 or Hz}
case $site in
  LV)    file=west/LV2-RS44-1; end=1798855685; cutoff=1798855700 ;;
  NG5P)  file=central/AR-RS44-20270102-1; end=1798855747; cutoff=1798855760 ;;
  NY)    file=east/RS44-20270102-NY-1; end=1798855382; cutoff=1798855400 ;;
  WV)    file=east/RS44-20270102-WV-1; end=1798855518; cutoff=1798855530 ;;
  *) exit 2 ;;
esac
export RS44_PASS_END_UTC
RS44_PASS_END_UTC=$(awk -F, -v s="$site" '$1==s {print $9; exit}' "$here/geometry/fresh_20270101-1358.csv")
test -n "$RS44_PASS_END_UTC"
src="$out/trials/$site-input"
dest="$out/trials/$site-$variant"
mkdir -p "$out/trials"
if [ ! -d "$src" ]; then
    python3 "$here/replay/excerpt.py" "$audio/$file.adpcm" "$here/geometry/$site.orbit" "$src" "$cutoff"
fi
flags=()
if [ "$variant" != raw ]; then flags=(--tracking-if "$response" "$variant"); fi
"$out/replay/build_raw_live" "${flags[@]}" "$src" "$dest" 1798854800 "$end"
(cd "$dest"; sha256sum session.txt capture.tsv capture.f32le)
