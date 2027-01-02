#!/usr/bin/env bash
# Usage: bash geometry.sh ORBIT_DIR SITE [SITE ...]
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${AO73_GEOMETRY:-"$here/../geometry"}
export TMPDIR="$here"
vk=third_party/build-support/cache/vulkan-native/usr-prefix/usr
c++ -DVKFFT_BACKEND=0 -Iinclude -Isrc -isystem third_party/vkfft/vkFFT \
  -isystem "$vk/include/glslang/Include" -isystem "$vk/include" -O2 -DNDEBUG -std=c++20 \
  -ffp-contract=off -fno-fast-math "$here/geometry.cpp" -o "$here/geometry" \
  build/dev/libdatapump{_gui_application,_satellite,_orbital_files,_legacy,_legacy_sqi,_legacy_ftx,_matrix,,_fft,_helper}.a build/dev/libdatapump.a \
  build/dev/libdatapump_background_noise.a -lcrypto build/dev/third_party/xz/liblzma.a \
  build/dev/libdatapump_vulkan.a -ldl "$vk"/lib/x86_64-linux-gnu/lib{SPIRV,glslang,SPIRV-Tools-link,SPIRV-Tools-opt,SPIRV-Tools}.a \
  -lrt "$vk/lib/x86_64-linux-gnu/libglslang-default-resource-limits.a"
orbit=$1
shift
"$here/geometry" "$orbit" "$out" "$@"
