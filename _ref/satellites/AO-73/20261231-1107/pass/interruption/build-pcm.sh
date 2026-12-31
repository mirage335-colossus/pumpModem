#!/usr/bin/env bash
set -euo pipefail
here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
project_root="$(cd -- "$here/../../.." && pwd)"
cd -- "$project_root/build/dev"
read -r -a libraries <<< "$(awk '/^build test_matrix_audio:/{selected=1} selected&&/^  LINK_LIBRARIES =/{sub(/^  LINK_LIBRARIES = /,"");print;exit}' build.ninja)"
test "${#libraries[@]}" -gt 0
exec c++ -std=c++20 -DNDEBUG -O0 -ffunction-sections -Wl,--gc-sections -fno-fast-math -ffp-contract=off -pthread \
  -I../../include -I../../src -I../../tests "$here/pcm.cpp" -o "$here/pcm" \
  CMakeFiles/test_matrix_audio.dir/src/gui/matrix/satellite_link.cpp.o \
  -Wl,--start-group "${libraries[@]}" -Wl,--end-group -l:libasound.so.2 -l:libfftw3f.so.3
