#!/usr/bin/env bash
set -euo pipefail
here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
project_root="$(cd -- "$here/../../.." && pwd)"
cd -- "$project_root/build/dev"
read -r -a libraries <<< "$(awk '/^build test_matrix_satellite_recordings:/{selected=1} selected&&/^  LINK_LIBRARIES =/{sub(/^  LINK_LIBRARIES = /,"");print;exit}' build.ninja)"
test "${#libraries[@]}" -gt 0
exec c++ -std=c++20 -DNDEBUG -O2 -fno-fast-math -ffp-contract=off -pthread \
  -I../../include -I../../src -I../../tests "$here/controls.cpp" -o "$here/controls" \
  CMakeFiles/datapump_audio_native.dir/src/*.o \
  -Wl,--start-group "${libraries[@]}" -Wl,--end-group -l:libasound.so.2 -l:libfftw3f.so.3
