#!/bin/bash
set -euo pipefail
# Run in rs44-20270101 only, after 01:40:10 UTC.
c++ -std=c++20 -O2 listen/rs44_audio.cpp -l:libfftw3f.so.3 -o /tmp/rs44-listen-tracked
clip(){
  local stem=$1 orbit=$2 name=$3 residual=$4
  /tmp/rs44-listen-tracked "$stem.adpcm" "$stem.tsv" "$orbit.orbit" "listen/$name.wav" --gain 0.5 --residual-hz "$residual" --begin-utc 1798767104 --end-utc 1798767606
}
clip LV-RS44-1 LV Colorado -320
clip NYB-RS44-1 NY New-York 1512
clip WV-RS44-4 WV West-Virginia-nominal 0
for x in NM2-RS44C-{2,3,4,5}.adpcm NM2-RS44D-1.adpcm; do
  test -s "$x" || continue
  stem=${x%.adpcm}
  if [ "$(wc -l < "$stem.tsv")" -lt 100 ]; then echo "No calibrated audio origin for $stem"; continue; fi
  clip "$stem" NM "New-Mexico-${stem#NM2-RS44}-candidate" 2290
done
