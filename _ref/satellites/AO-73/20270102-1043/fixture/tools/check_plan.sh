#!/usr/bin/env bash
# Compile this tiny reader against the same local libraries as the production GUI.
set -eu
here=$(cd -- "$(dirname -- "$0")" && pwd)
export TMPDIR="$here"
vk=third_party/build-support/cache/vulkan-native/usr-prefix/usr
c++ -DVKFFT_BACKEND=0 -Itests -Iinclude -Isrc -isystem third_party/vkfft/vkFFT \
  -isystem "$vk/include/glslang/Include" -isystem "$vk/include" -O2 -DNDEBUG -std=c++20 \
  -ffp-contract=off -fno-fast-math "$here/check_plan.cpp" -o "$here/check_plan" \
  build/dev/libdatapump{_gui_application,_satellite,_orbital_files,_legacy,_legacy_sqi,_legacy_ftx,_matrix,,_fft,_helper}.a build/dev/libdatapump.a \
  build/dev/libdatapump_background_noise.a -lcrypto build/dev/third_party/xz/liblzma.a \
  build/dev/libdatapump_vulkan.a -ldl "$vk"/lib/x86_64-linux-gnu/lib{SPIRV,glslang,SPIRV-Tools-link,SPIRV-Tools-opt,SPIRV-Tools}.a \
  -lrt "$vk/lib/x86_64-linux-gnu/libglslang-default-resource-limits.a"
exec "$here/check_plan" "$@"
