#!/usr/bin/env bash
# Invoke in the repository root. Build only these two offline helpers.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
A=${JO97_OUT:-"$PWD/local-evidence/jo97-20270102/regenerated-analysis"}
old=_ref/satellites/RS-44/20270101-0125/pass
mkdir -p "$A/work"
patch --batch -o "$A/work/generate_reference.cpp" "$old/reference/generate_reference.cpp" < "$here/generate_reference.patch"
patch --batch -o "$A/work/tone_snr.cpp" "$old/snr/tone_snr.cpp" < "$here/tone_snr.patch"
c++ -DVKFFT_BACKEND=0 -Iinclude -Isrc \
  -isystem third_party/vkfft/vkFFT \
  -isystem third_party/build-support/cache/vulkan-native/usr-prefix/usr/include/glslang/Include \
  -isystem third_party/build-support/cache/vulkan-native/usr-prefix/usr/include \
  -O3 -DNDEBUG -std=c++20 -ffp-contract=off -fno-fast-math \
  "$A"/work/generate_reference.cpp \
  -o "$A"/work/generate_reference \
  build/dev/libdatapump_matrix.a build/dev/libdatapump.a \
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
c++ -std=c++20 -O2 -Wall -Wextra -Itests "$A"/work/tone_snr.cpp -l:libfftw3f.so.3 -o "$A"/work/tone_snr
"$A/work/tone_snr" --self-test > "$A/self-test.txt"
