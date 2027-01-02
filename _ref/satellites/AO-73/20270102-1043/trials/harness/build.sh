#!/usr/bin/env bash
set -euo pipefail
here="$(cd -- "$(dirname -- "$0")" && pwd)"
export TMPDIR="$here"
patch --batch --fuzz=0 -o "$here/jo97.cpp" tests/test_matrix_capture_replay.cpp < _ref/satellites/JO-97/20270102-0340/harness/test_matrix_capture_replay_jo97.patch
patch --batch --fuzz=0 -o "$here/test_matrix_capture_replay_ao73.cpp" "$here/jo97.cpp" < "$here/test_matrix_capture_replay_ao73.patch"
c++ -DVKFFT_BACKEND=0 -Iinclude -Isrc \
  -isystem third_party/vkfft/vkFFT \
  -isystem third_party/build-support/cache/vulkan-native/usr-prefix/usr/include/glslang/Include \
  -isystem third_party/build-support/cache/vulkan-native/usr-prefix/usr/include \
  -O3 -DNDEBUG -std=c++20 -ffp-contract=off -fno-fast-math \
  "$here"/test_matrix_capture_replay_ao73.cpp \
  -o "$here"/test_matrix_capture_replay_ao73 \
  build/dev/libdatapump_gui_application.a build/dev/libdatapump_satellite.a build/dev/libdatapump_orbital_files.a build/dev/libdatapump_legacy.a build/dev/libdatapump_legacy_sqi.a build/dev/libdatapump_legacy_ftx.a build/dev/libdatapump_matrix.a build/dev/libdatapump.a \
  build/dev/libdatapump_fft.a build/dev/libdatapump_helper.a \
  build/dev/libdatapump.a build/dev/libdatapump_background_noise.a -lcrypto \
  build/dev/third_party/xz/liblzma.a build/dev/libdatapump_vulkan.a -ldl \
  third_party/build-support/cache/vulkan-native/usr-prefix/usr/lib/x86_64-linux-gnu/libSPIRV.a \
  third_party/build-support/cache/vulkan-native/usr-prefix/usr/lib/x86_64-linux-gnu/libglslang.a \
  third_party/build-support/cache/vulkan-native/usr-prefix/usr/lib/x86_64-linux-gnu/libSPIRV-Tools-link.a \
  third_party/build-support/cache/vulkan-native/usr-prefix/usr/lib/x86_64-linux-gnu/libSPIRV-Tools-opt.a \
  third_party/build-support/cache/vulkan-native/usr-prefix/usr/lib/x86_64-linux-gnu/libSPIRV-Tools.a \
  -lrt \
  third_party/build-support/cache/vulkan-native/usr-prefix/usr/lib/x86_64-linux-gnu/libglslang-default-resource-limits.a
