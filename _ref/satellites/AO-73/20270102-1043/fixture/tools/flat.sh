#!/usr/bin/env bash
# Matched FW projection control. Invoke after FW-0, in the same scratch tree.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
base=$(dirname -- "$here")
root=$(realpath -e -- "${AO73_WORK:-$base/live}")
web=$(realpath -e -- "${AO73_WEB:-$base/web}")
export AO73_GEOMETRY=$(realpath -e -- "${AO73_GEOMETRY:-$base/geometry}")
measured="$root/trials/FW-0"
dest="$root/trials/FW-flat"
test -s "$measured/capture.f32le"
test ! -e "$dest"
test ! -e "$root/receipts/FW-flat.log"
scratch=$(mktemp -d "$root/.flat.XXXXXXXX")
response=_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/IF-response.csv
mkdir -p "$scratch/$(dirname "$response")"
awk -F, 'NR==1 {print; next} NF!=6 {exit 1} {print $1 ",0,0,0,0,0"}' "$response" > "$scratch/$response"
read -r site source start end cut < <(awk '$1=="FW"{print}' "$base/slices.tsv")
export AO73_WORK="$scratch"
{
    echo "control FW-flat 0 dB at every measured frequency knot"
    (cd "$scratch" && sha256sum "$response")
    (cd "$scratch" && bash "$here/prepare.sh" "$site" "$web/$source" "$start" "$end" "$cut" 0)
    "$here/check_plan" "$scratch/trials/FW-0"
} 2>&1 | tee "$scratch/control.log"
pattern='^[0-9a-f]{64} source\.(s16|tsv|orbit|acquisition)$'
grep -E "$pattern" "$root/receipts/FW-0.log" > "$scratch/reference-prefix"
grep -E "$pattern" "$scratch/control.log" > "$scratch/control-prefix"
test "$(wc -l < "$scratch/reference-prefix")" -eq 4
cmp "$scratch/reference-prefix" "$scratch/control-prefix"
for file in session.txt capture.tsv; do cmp "$scratch/trials/FW-0/$file" "$measured/$file"; done
cmp -s "$scratch/trials/FW-0/capture.f32le" "$measured/capture.f32le" && exit 1
echo "FW-0 packet prefix, orbit, acquisition table, public session and tuning journal match. PCM differs." | tee -a "$scratch/control.log"
mv -T "$scratch/trials/FW-0" "$dest"
mv "$scratch/control.log" "$root/receipts/FW-flat.log"
