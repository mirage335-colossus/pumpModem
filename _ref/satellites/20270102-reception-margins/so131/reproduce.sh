#!/usr/bin/env bash
# Run this in a fresh scratch copy, from repository root.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
study=_ref/satellites/SO-131/20270102-0404
[[ ! -e "$here/work" && ! -e "$here/results" && ! -e "$here/trials" ]]
nice -n 17 bash "$here/build.sh"
nice -n 17 bash "$here/loud.sh"
if [[ -z ${SO131_RAW:-} ]]; then
    export SO131_WORK="$here" SO131_GEOMETRY="$study/geometry"
    mkdir "$here/replay"
    cp "$study/replay"/{build.sh,builder.patch,prepare.sh,session.txt} "$here/replay/"
    sha256sum --quiet -c "$study/replay/inputs-from-repository.sha256"
    nice -n 17 bash "$here/replay/build.sh"
    nice -n 17 bash "$here/replay/prepare.sh" AR "$study/web/central/AR-SO131-1.adpcm" \
         1798862900 1798863085 1798863095 raw > "$here/raw.log"
    export SO131_RAW="$here/trials/AR-raw"
fi
while read -r label rms; do
    nice -n 17 bash "$here/prepare.sh" "$label" "$rms"
    rc=0
    bash "$here/score.sh" "$label" || rc=$?
    echo "$label rc=$rc"
    grep '^SUMMARY ' "$here/results/$label.log"
done <<'LEVELS'
n56 .56
n97 .97
n250 2.5
n155 1.55
LEVELS
python3 "$here/summarize.py" n56 n97 n155 n250 > "$here/reproduced.tsv"
cmp "$here/summary.tsv" "$here/reproduced.tsv"
