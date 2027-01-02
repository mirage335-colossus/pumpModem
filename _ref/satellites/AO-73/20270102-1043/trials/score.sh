#!/usr/bin/env bash
# Run from the repository root with an existing replay fixture and expected receipts.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
base=${AO73_SCORE_WORK:-"$here"}
label=${1:?label}
input=${2:?fixture directory}
expect=${3:?word or none}
ordinal=${4:?ordinal}
payload=${5:?10-bit value}
clock=${6:-0}
mkdir -p "$base/results"
log="$base/results/$label.log"
[[ ! -e "$log" ]] || exit 2
exec >"$log" 2>&1
printf 'trial=%s source=%s expectation=%s full_auto=%s shift=0 utc_shift=%s noise=0 expected_ordinal=%s expected_payload=%s\n' "$label" "${input##*/}" "$expect" "${AO73_ALL:-0}" "$clock" "$ordinal" "$payload"
(cd "$input"; sha256sum session.txt capture.tsv capture.f32le)
set +e
nice -n 5 bash "$here/harness/check.sh" "$input" 0 "$clock" 0 "$expect" "$ordinal" "$payload"
status=$?
echo "exit=$status"
exit "$status"
