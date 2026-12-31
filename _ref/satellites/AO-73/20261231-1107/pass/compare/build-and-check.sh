#!/bin/bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
trap 'rm -f -- "$here/compare"' EXIT
cd "$root/build/dev"
read -ra libs <<< "$(awk '/^build test_matrix_satellite_recordings:/{p=1} p&&/^  LINK_LIBRARIES =/{sub(/^  LINK_LIBRARIES = /,"");print;exit}' build.ninja)"
if ((${#libs[@]}==0)); then echo 'Missing native field replay target link libraries' >&2; exit 2; fi
g++ -std=c++20 -DNDEBUG -O2 -pthread -I../../include "$here/compare.cpp" -o "$here/compare" -Wl,--start-group "${libs[@]}" -Wl,--end-group
cd "$root"
"$here/compare" "$root/local-evidence/ao73-20261231-1107/replay/fw-full-pass.log" | tee "$here/result.txt"
