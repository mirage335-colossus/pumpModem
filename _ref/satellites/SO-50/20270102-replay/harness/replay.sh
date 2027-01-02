#!/usr/bin/env bash
# Re-run the cases in order. The scorer refuses to replace preexisting logs.
set -euo pipefail
here=$(cd "$(dirname -- "$0")" && pwd)
fixtures=${1:?Usage: bash replay.sh FIXTURES NEW_RESULTS_DIRECTORY}
export SO50_RESULTS=${2:?A new results directory is required}
mkdir "$SO50_RESULTS"
while IFS=$'\t' read -r label fixture expected ordinal payload utc; do
    status=0
    bash "$here/score.sh" "$label" "$fixtures/$fixture" "$expected" "$ordinal" "$payload" "$utc" || status=$?
    printf '%s exit=%s\n' "$label" "$status"
    grep '^SUMMARY ' "$SO50_RESULTS/$label.log"
done < <(tail -n +2 "$here/cases.tsv")
python3 "$here/summarize.py" "$SO50_RESULTS" > "$SO50_RESULTS/trials.tsv"
