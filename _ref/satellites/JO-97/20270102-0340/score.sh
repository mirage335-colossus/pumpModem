#!/usr/bin/env bash
# Single public 80-look calendar unless JO97_ALL=1. Run from repository root.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
base=${JO97_WORK:-local-evidence/jo97-20270102}
label=${1:?label}
input=${2:?input}
expect=${3:?word or none}
shift=${4:-0}
clock=${5:-0}
noise=${6:-0}
mkdir -p "$base/results"
log=$base/results/$label.log
[[ ! -e "$log" ]] || exit 2
exec >"$log" 2>&1
printf 'trial=%s source=%s expectation=%s full_auto=%s shift=%s utc_shift=%s noise=%s\n' "$label" "$input" "$expect" "${JO97_ALL:-0}" "$shift" "$clock" "$noise"
(cd "$base/trials/$input"; sha256sum session.txt capture.tsv capture.f32le)
set +e
nice -n 5 "$here/harness/check.sh" "$base/trials/$input" "$shift" "$clock" "$noise" "$expect" 878350546 1004
status=$?
echo "exit=$status"
exit "$status"
