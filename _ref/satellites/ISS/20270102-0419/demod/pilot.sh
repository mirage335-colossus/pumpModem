#!/usr/bin/env bash
# One predetermined variant on the full 90 s receipt prefix. Evaluation only
# checks the expected receipt AFTER normal blind native acquisition.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
study=${ISS_STUDY:-$(dirname "$here")}
mode=${1:?fm, lower, or cross}
case "$mode" in fm|lower|cross) ;; *) exit 2 ;; esac
src="$study/early/trials/Ntx-raw"
dst="$here/$mode"
[[ ! -e $dst && ! -e "$here/$mode.log" ]] || exit 2
exec >"$here/$mode.log" 2>&1
echo "source=early/trials/Ntx-raw pilot=$mode"
(cd "$src" && sha256sum session.txt capture.tsv capture.f32le)
nice -n 17 "$here/project" "$mode" "$src" "$dst"
(cd "$dst" && sha256sum session.txt capture.tsv capture.f32le)
nice -n 17 "$study/replay/check_plan" "$dst"
status=0
nice -n 17 env ISS_ALL=0 bash "$study/harness/check.sh" "$dst" 0 0 0 word 878351737 1004 || status=$?
echo "exit=$status"
exit "$status"
