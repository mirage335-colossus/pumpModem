# Private native capture replay harness

This harness is a local copy of `tests/test_matrix_capture_replay.cpp`, compiled
against the existing `build/dev` production libraries. It adds two trailing
arguments to the recorded RS-44 test path so the DATA word's UTC ordinal and
payload can be set from this pass's independently confirmed GUI schedule.
`word` asserts exactly one DATA decision with the supplied payload, ordinal,
and detector score at or above cutoff. It reports physical completion and
pass-end flags separately. It does not declare the transfer complete merely
because the file ended.

The [source patch](test_matrix_capture_replay_live.patch) affects scoring and command arguments only.

## Build

Run from the repository root. This deliberately links existing libraries and
does not invoke CMake or Ninja, so it does not write shared build outputs.

```sh
study=_ref/satellites/RS-44/20270102-0150
out=local-evidence/rs44-20270102/harness
mkdir -p "$out"
patch -o "$out/test_matrix_capture_replay_live.cpp" tests/test_matrix_capture_replay.cpp \
  < "$study/replay/test_matrix_capture_replay_live.patch"
c++ -DVKFFT_BACKEND=0 -Iinclude -Isrc \
  -isystem third_party/vkfft/vkFFT \
  -isystem third_party/build-support/cache/vulkan-native/usr-prefix/usr/include/glslang/Include \
  -isystem third_party/build-support/cache/vulkan-native/usr-prefix/usr/include \
  -O3 -DNDEBUG -std=c++20 -ffp-contract=off -fno-fast-math \
  local-evidence/rs44-20270102/harness/test_matrix_capture_replay_live.cpp \
  -o local-evidence/rs44-20270102/harness/test_matrix_capture_replay_live \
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
```

## Recorded RX invocation

After the site recording, timestamp sidecar, and normalized `.orbit` input are
complete, `replay/build_raw_live` creates the real-input replay directory with
the production converter and physical receive boundary metadata. For a single
160-look public calendar, the captured word can be checked as follows.

```sh
local-evidence/rs44-20270102/harness/test_matrix_capture_replay_live \
  --rs44 local-evidence/rs44-20270102/trials/LV-raw \
  0 0 0 word 878347131 1004
```

Replace the site and output directory with a separately built site's inputs.
The last two values are the expected DATA ordinal and payload. They must come
from the schedule/operator record, never from a receiver hint. To test frequency
search, use the same recorded source and vary only the mixer shift argument.
Use the centered tracked projection for the 6000 Hz first-mixer control.

```sh
local-evidence/rs44-20270102/harness/test_matrix_capture_replay_live \
  --rs44 local-evidence/rs44-20270102/trials/LV-0 \
  6000 0 0 none 878347131 1004
```

The replay emits each public receipt, score, cutoff, chosen calendar, carrier
estimate, completion cause, input gaps, backlog, and wall time. A positive `word`
case requires one exact DATA receipt and a passing score. Completion is
observational and is printed separately. `none` requires no DATA receipt.
