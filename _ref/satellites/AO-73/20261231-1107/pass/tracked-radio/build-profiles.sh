#!/bin/bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
cd "$root/build/dev"
read -ra libs <<< "$(awk '/^build test_matrix_satellite_recordings:/{p=1} p&&/^  LINK_LIBRARIES =/{sub(/^  LINK_LIBRARIES = /,"");print;exit}' build.ninja)"
g++ -std=c++20 -DNDEBUG -O2 -fno-fast-math -ffp-contract=off -pthread -I../../include -I../../src -I../../tests "$here/profiles.cpp" -o "$here/profiles" CMakeFiles/datapump_audio_native.dir/src/*.o -Wl,--start-group "${libs[@]}" -Wl,--end-group -l:libasound.so.2 -l:libfftw3f.so.3
