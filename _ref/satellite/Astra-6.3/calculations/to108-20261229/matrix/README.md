# Historical native Matrix replay

These offline tools use the project's Matrix generator, planner and
receiver at `71af71f464ed7aa34eb7a726f23cdca6fa0516c2`. They operate
only on files. The pass-specific adapters link the original libraries
without duplicating modem source. The [marker reconstruction](../marker.cpp)
uses the same orbit library.

## Build from the historical source

Start in the repository root with the variables from the [restore and
offline search examples](../../../measurements/to108-matrix-20261229/replay.md).
Use a repository containing the historical revision, Bash, Git, CMake,
Ninja, GNU C++20, FFTW3f, ALSA runtime libraries and the normal project
build prerequisites. Allow several GB for the temporary checkout and
build. No remote fetch is needed when the revision is present locally.

```bash
src="$work/pumpModem-71af71f4"
build="$src/build/to108"
out="$work/matrix-tools"
export CCACHE_DIR="$work/ccache"
git clone --no-checkout --shared "$PWD" "$src"
git -C "$src" checkout --detach 71af71f464ed7aa34eb7a726f23cdca6fa0516c2
(cd "$src" && ./build.sh --cli --build-dir "$build" --build-jobs 4 configure -- -DDATAPUMP_TRIAD_VULKAN=OFF)
cmake --build "$build" --target test_satellite_interruptions --parallel 4
bash "$tools/matrix/build-tools.sh" "$src" "$build" "$out"
```

The shared clone borrows local objects for this temporary build. A full
checkout of the main repository remains the source of record.
The initial build encountered missing Vulkan headers and an unwritable
default compiler cache. This CPU replay disables Vulkan and sets a private
cache directory. The adapter build reads the historical target's Ninja
link dependencies and places static archives after the source and objects.
Building that target supplies dependencies. It does not run its test suite.

## Check the generator, predictions and received samples

The renderer writes files in its working directory. Use a new output
directory to keep the restored data intact. The `FW-0.cf32` below is
the 650 s projection from the [offline search example](../../../measurements/to108-matrix-20261229/replay.md#run-a-new-search).

```bash
check="$work/generation"
mkdir "$check"
cp "$data/AMSAT-GP.kvn" "$check/"
(cd "$check" && "$out/to108-render" 1798517373.44 > render.log)
(cd "$check" && "$out/to108-forecast" > forecast.log)
(cd "$check" && "$out/to108-marker" && sha256sum -c "$run/station/reconstructed.sha256")
for name in reference.tsv tracking.tsv ab3pi-data.s16; do
    cmp "$check/$name" "$data/$name"
done
cmp "$check/forecast.log" "$data/forecast.txt"
cmp "$check/LOW-reconstructed.s16" "$data/bank/LOW.s16"
cmp "$check/SHIFT-reconstructed.s16" "$run/station/SHIFT-reconstructed.s16"
"$out/to108-replay" "$work/FW-0.cf32" 1798517365.44
"$out/to108-replay" synthetic 1798517365.44
```

The renderer reproduced all three files byte for byte on the original
host. The forecast matched the recorded table. The LOW comparison tests
the marker calculation on a saved input. SHIFT has only a reconstruction.
The original receiver gave zero decisions and zero input gaps for FW.
The separate synthetic test recovered word 1004 and physical completion.

## Change a replay hypothesis

`to108-replay file.cf32 epoch [time_adjust_s] [mix_hz]` accepts 8 kHz
interleaved little-endian float32 I/Q. Epoch is the UTC Unix time of the
first sample. The receiver adds the optional time adjustment to that
epoch. A positive mixer frequency shifts the input down in frequency.
After loading the file the receiver processes 16,000-sample blocks.
It does not pad the input with quiet slots.

`synthetic` uses a 2 s opening every 7 s in seeded white noise, carrier
+281.25 Hz and delay +96 ms. `cycles21` opens for 7 s every 21 s.
`once5`, `once10` and `once20` open once, starting 18 s into the word.
The gate applies to DATA and the ID. A synthetic run returns 1 if the
expected message does not complete. The single 5 s and 10 s cases failed
in the original trials.

To reproduce the injected-background control, substitute a 400 s projection
for white noise in memory. Use 0, 3 and 10 dB increments individually at
FW, NM and NTX. The following example uses the highest increment at FW.

```bash
"$bin/project" "$data" FW 1798517365.44 400 "$work/background" 0
TO108_CONTROL_PROJECTION="$work/background-0.cf32" TO108_TEST_DB=10 \
  "$out/to108-replay" synthetic 1798517365.44
```

The [control logs](../../../measurements/to108-matrix-20261229/controls.txt)
describe the resulting detections and failures. Injecting after web radio
reception cannot measure the actual satellite link or RF sensitivity.
