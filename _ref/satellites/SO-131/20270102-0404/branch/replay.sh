#!/usr/bin/env bash
# Run from the repository root. Use a fresh private output directory.
set -euo pipefail
study=_ref/satellites/SO-131/20270102-0404
here=$(cd -- "$(dirname -- "$0")" && pwd)
fixture=$(realpath -e -- "${1:?AR-5900 capture directory}")
out=$(realpath -m -- "${2:?new private branch directory}")
mkdir "$out"
export TMPDIR="$out"
sha256sum --quiet -c "$study/harness/inputs.sha256"
(cd "$fixture" && sed -n '2,4p' "$OLDPWD/$study/results/AR-5900-auto.log" | sha256sum --quiet -c -)
cp "$study"/harness/{build.sh,check.sh} "$out/"
base=test_matrix_capture_replay_so131
patch --batch --fuzz=0 -s -o "$out/base.cpp" tests/test_matrix_capture_replay.cpp \
  < "$study/harness/$base.patch"
echo "$(awk -v name="$base.cpp" '$2==name {print $1}' "$study/harness/products.sha256")  $out/base.cpp" | sha256sum --quiet -c -
patch --batch --fuzz=0 -s -o "$out/observed.cpp" "$out/base.cpp" < "$here/receipt.patch"
status=0
diff -u --label a/tests/test_matrix_capture_replay.cpp --label b/tests/test_matrix_capture_replay.cpp \
  tests/test_matrix_capture_replay.cpp "$out/observed.cpp" > "$out/$base.patch" || status=$?
test "$status" = 1
nice -n 19 bash "$out/build.sh" > "$out/build.log" 2>&1
cmp "$out/observed.cpp" "$out/$base.cpp"
(cd "$out" && sha256sum "$base.cpp" "$base" > products.sha256)
sha256sum src/matrix/{receiver.cpp,so131_jumps.hpp,so131_tracks.hpp,satellite_if.hpp} \
  include/datapump/matrix/receiver.hpp "$study/harness/$base.patch" \
  "$study/harness/build.sh" "$study/harness/check.sh" > "$out/sources.sha256"
{
  echo 'trial=AR-5900-branch source=AR-5900 expectation=word full_auto=1 shift=0 utc_shift=0 noise=0'
  (cd "$fixture" && sha256sum session.txt capture.tsv capture.f32le)
  rc=0
  SO131_ALL=1 nice -n 19 bash "$out/check.sh" "$fixture" 0 0 0 word 878351049 1004 || rc=$?
  echo "exit=$rc"
} > "$out/AR-5900-branch.log" 2>&1
cat "$out/AR-5900-branch.log"
test "$rc" = 0
diff -u <(grep '^receipt=' "$study/results/AR-5900-auto.log") \
  <(sed -n '/^receipt=/s/ so131_jumps=[01] so131_tracks=[01]//p' "$out/AR-5900-branch.log")
