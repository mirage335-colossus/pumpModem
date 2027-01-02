#!/usr/bin/env bash
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${ISS_OUT:-"$PWD/local-evidence/iss-20270102/regenerated"}
web=${ISS_WEB:-"$here/../web"}
early=${ISS_EARLY:-"$PWD/local-evidence/iss-20270102/early/trials/Ntx-raw"}
c++ -std=c++20 -O2 -Wall -Wextra -ffp-contract=off -Itests "$here/verify_raw.cpp" -l:libfftw3f.so.3 -o "$out/work/verify_raw"
"$out/work/verify_raw" "$early" "$web/central/Ntx2-ISS-1.adpcm" "$out/Ntx-historical.tsv" > "$out/early-raw.txt"
(cd -- "$early"; sha256sum session.txt capture.tsv capture.f32le) >> "$out/early-raw.txt"
