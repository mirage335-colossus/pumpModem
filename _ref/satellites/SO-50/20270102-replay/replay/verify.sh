#!/usr/bin/env bash
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
trial=$(cd -- "${TRIALS:-$here/../trials}" && pwd)
(cd "$trial" && sha256sum -c "$here/fixtures.sha256")
TMPDIR="$here" c++ -Itests -std=c++20 -O2 "$here/verify.cpp" -o "$here/verify"
for name in AR-1807A-raw AR-1807B-raw AR-1629A-raw AR-1629B-raw NY-1629B-raw; do
    "$here/verify" _ref/satellites/SO-50/20261229-"${name:3:4}"/recordings/so50-"${name:0:2}"-*.adpcm "$trial/$name"
done
