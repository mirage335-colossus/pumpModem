#!/usr/bin/env bash
# Rebuild private analysis utilities from archived source in a fresh scratch copy.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
study=_ref/satellites/SO-131/20270102-0404
out="$here/work"
mkdir "$out"
export TMPDIR="$out"
sha256sum --quiet -c "$here/inputs.sha256"
sha256sum --quiet -c "$study/harness/inputs.sha256"
sha256sum --quiet -c "$study/branch/sources.sha256"
cp "$study/analysis"/{paired,measure}.cpp "$out/"
cp _ref/satellites/RS-44/20270102-0150/replay/noise.cpp "$out/"
c++ -std=c++20 -O2 -ffp-contract=off "$out/noise.cpp" -o "$out/noise"
c++ -std=c++20 -O2 -ffp-contract=off -Wall -Wextra -Itests "$out/paired.cpp" \
    -l:libfftw3f.so.3 -o "$out/paired"
# Reconstruct the exact archived branch reporter, without rerunning its unrelated +5900 Hz case.
cp "$study"/harness/{build.sh,check.sh} "$out/"
base=test_matrix_capture_replay_so131
patch --batch --fuzz=0 -s -o "$out/base.cpp" tests/test_matrix_capture_replay.cpp \
   < "$study/harness/$base.patch"
patch --batch --fuzz=0 -s -o "$out/observed.cpp" "$out/base.cpp" < "$study/branch/receipt.patch"
rc=0
diff -u --label a/tests/test_matrix_capture_replay.cpp --label b/tests/test_matrix_capture_replay.cpp \
  tests/test_matrix_capture_replay.cpp "$out/observed.cpp" > "$out/$base.patch" || rc=$?
test "$rc" = 1
bash "$out/build.sh"
cmp "$out/observed.cpp" "$out/$base.cpp"
branch_hashes=$(realpath "$study/branch/products.sha256")
(cd "$out" && sha256sum -c "$branch_hashes")
