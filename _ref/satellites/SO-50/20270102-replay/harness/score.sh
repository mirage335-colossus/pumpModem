#!/usr/bin/env bash
# Invoke from the repository root with a prepared four-calendar fixture.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
if [[ $# -lt 5 || $# -gt 6 ]]; then
    echo 'Usage: bash score.sh LABEL FIXTURE_DIR word|none ORDINAL PAYLOAD [UTC_SHIFT_S]' >&2
    exit 2
fi
label=$1
input=$(realpath -e -- "$2")
expect=$3
ordinal=$4
payload=$5
utc=${6:-0}
[[ "$label" =~ ^[a-zA-Z0-9_-]+$ && "$expect" =~ ^(word|none)$ ]]
results=${SO50_RESULTS:-"$here/../results"}
mkdir -p "$results"
log="$results/$label.log"
set -C
exec >"$log" 2>&1
printf 'trial=%s fixture=%s expectation=%s ordinal=%s payload=%s utc_shift=%s\n' "$label" "${input##*/}" "$expect" "$ordinal" "$payload" "$utc"
(cd "$input" && sha256sum session.txt capture.tsv capture.f32le)
printf 'pcm_bytes=%s\n' "$(stat -c %s "$input/capture.f32le")"
status=0
nice -n 10 "$here/test_matrix_capture_replay_so50" --so50 "$input" "$utc" "$expect" "$ordinal" "$payload" || status=$?
echo "exit=$status"
exit "$status"
