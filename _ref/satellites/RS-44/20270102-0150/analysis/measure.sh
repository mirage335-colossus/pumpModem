#!/usr/bin/env bash
# Run at repo root. No device or network access. Writes only into a fresh local work area.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")/.." && pwd)
old=_ref/satellites/RS-44/20270101-0125/pass
out=${RS44_ANALYSIS:-"$PWD/local-evidence/rs44-20270102/regenerate"}
mkdir -p "$out"
c++ -std=c++20 -O2 -Wall -Wextra -Itests "$old/snr/tone_snr.cpp" -l:libfftw3f.so.3 -o "$out/tone_snr"
"$out/tone_snr" --self-test > "$out/snr-self-test.txt"
measure_site() {
    local name=$1 site=$2 stem=$3
    shift 3
    local src="$out/$name"
    python3 "$here/replay/excerpt.py" "$here/web/$stem.adpcm" "$here/geometry/$site.orbit" "$src" 1798855455
    "$out/tone_snr" "$src/LV-RS44-1.adpcm" "$src/LV-RS44-1.tsv" "$src/LV.orbit" \
        "$here/analysis/observed-tones.tsv" 1798854924.288 "$out/$name" fit .17 "$@"
    python3 "$old/snr/aggregate.py" "$out/$name-series.csv" "$out/$name-1s-frozen20.csv" 1 frozen
    python3 "$old/snr/aggregate.py" "$out/$name-series.csv" "$out/$name-1s-frozen48.csv" 1 frozen48
}
measure_site LV2 LV west/LV2-RS44-1 -3 18 -3000 3000
measure_site AR NG5P central/AR-RS44-20270102-1 -1 2 -1500 -500
measure_site NY NY east/RS44-20270102-NY-1 -1 2 -3000 3000
measure_site WV WV east/RS44-20270102-WV-1 -1 2 -3000 3000
