#!/usr/bin/env bash
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
label=${1:?label}
dir="$here/trials/$label"
log="$here/results/$label.log"
[[ ! -e $log && -s "$here/results/$label.paired" ]]
grep -q 'source=exact noise=exact' "$here/results/$label.paired"
exec >"$log" 2>&1
echo "trial=$label auto=1 shift=0 utc_shift=0 second_noise=0 expected_word=1004 ordinal=878351049"
(cd "$dir" && sha256sum session.txt capture.tsv capture.f32le)
rc=0
nice -n 17 env SO131_ALL=1 bash "$here/work/check.sh" "$dir" 0 0 0 word 878351049 1004 || rc=$?
echo "exit=$rc"
exit "$rc"
