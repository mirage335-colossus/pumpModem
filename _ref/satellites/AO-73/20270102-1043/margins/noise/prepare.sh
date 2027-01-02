#!/bin/bash
# Repository root, writable new scratch directory supplied as the only argument.
set -euo pipefail
r=_ref/satellites/AO-73/20270102-1043
w=$(realpath -m -- "${1:?scratch directory}")
test ! -e "$w/tools"
mkdir -p "$w"/{native/harness,web/texas,bin,results,measurements,noise}
cp -R "$r/fixture/tools" "$r/fixture/slices.tsv" "$w/"
cp "$r/trials/harness/"{*.sh,*.patch} "$w/native/harness/"
cp "$r/trials/score.sh" "$w/native/"
cat "$r"/web/texas/AO73FW-1.s16.0[01] > "$w/web/texas/AO73FW-1.s16"
cp "$r/web/texas/AO73FW-1.tsv" "$w/web/texas/"
(cd "$w/web/texas" && grep 'AO73FW-1' "$OLDPWD/$r/web/texas/recordings.sha256" | sha256sum -c -)
bash "$w/tools/build.sh"
bash "$w/tools/check_plan.sh" | cmp - "$w/tools/session.txt"
bash "$w/tools/geometry.sh" "$r/orbit" FW
bash "$w/tools/run.sh" FW raw
(cd "$w/live/trials" && grep 'FW-raw/' "$OLDPWD/$r/fixture/captures.sha256" | sha256sum -c -)
bash "$w/native/harness/build.sh"
