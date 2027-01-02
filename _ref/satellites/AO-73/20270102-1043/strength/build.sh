#!/usr/bin/env bash
# Invoke from pumpModem root. Reuse the JO-97 independent parity + late holdout checks.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
jo=_ref/satellites/JO-97/20270102-0340/analysis
A=${AO73_OUT:-"$here"}
old=_ref/satellites/RS-44/20270101-0125/pass
mkdir -p "$A/work"
patch --batch -o "$A/work/generate_reference.cpp" "$old/reference/generate_reference.cpp" < "$jo/generate_reference.patch"
patch --batch -o "$A/work/tone_snr.cpp" "$old/snr/tone_snr.cpp" < "$jo/tone_snr.patch"
sed -i -e 's/copies = 6/copies = 7/' -e 's/435102225/435140225/g' -e 's/scheduled(43803)/scheduled(39444)/' -e 's/145871000/145958000/' "$A/work/generate_reference.cpp"
sed -i -e 's/145859000/145947000/' -e 's/double t,a,rf,el,rr;while(f>>t>>a>>rf>>el>>rr)o.push_back({t,rf,el});/string h;getline(f,h);double t,a,el,r,rr,sun;while(f>>t>>a>>el>>r>>rr>>sun)o.push_back({t,145958000.*(1.-rr\/299792.458),el});/' "$A/work/tone_snr.cpp"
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
