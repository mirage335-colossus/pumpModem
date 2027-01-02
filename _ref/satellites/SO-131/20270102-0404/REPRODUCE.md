# Reproducing the SO-131 study offline

Start at the repository root in Bash. Keep the same shell between sections. The steps use archived packets, times, predictions and station observations. They require no live radio, satellite access or current network data. The original RF event cannot be repeated from files. The [study](README.md) separates direct observations, receiver trials and retrospective measurements.

## Verify the originals

```bash
set -euo pipefail
study="$PWD/_ref/satellites/SO-131/20270102-0404"
(cd "$study/predictions" && sha256sum -c origins.sha256)
(cd "$study/web" && sha256sum -c recordings.sha256)
bash "$study/web/inventory.sh" | cmp - "$study/web/packets.tsv"
(cd "$study/station" && python3 check.py | cmp - playback-check.txt && python3 dials.py | cmp - dials.tsv)
(cd "$study/replay" && sha256sum -c tools.sha256)
sha256sum -c "$study/replay/inputs-from-repository.sha256"
```

The [station audit](station/README.md) reconstructs ALSA trigger time, counters and screenshot dial comparisons. The [orbit check](predictions/preflight.md) identifies the four source epochs. The [web inventory](web/README.md) documents the packet format and reconstructs the capture clients without connecting to any receiver. The archived site and time selections in [slices.txt](slices.txt) are authoritative. Preserve the [rejected Florida interval](attempted-slices.txt) separately.

## Prepare an isolated working directory

Use matching native dependencies from the [build guide](../../../../docs/building.md), including the development Ninja tree, C++20, Vulkan headers and static libraries, FFTW single precision, ALSA, OpenSSL and the bundled XZ library. The original study used existing `build/dev` outputs. A new `./build.sh` build may differ. Check [source and library digests](harness/inputs.sha256) and [GUI identity](station/binary.txt) before claiming exact historical reproduction. A changed build is a new comparison. The original binaries are outside the research archive.

```bash
sha256sum -c "$study/harness/inputs.sha256"
mkdir -p local-evidence
work=$(mktemp -d "$PWD/local-evidence/so131-replay-XXXXXXXX")
export SO131_WORK="$work" SO131_WEB="$study/web" SO131_GEOMETRY="$study/geometry"
export SO131_OUT="$work/analysis" SO131_TRIALS="$work/trials"
cp -R "$study"/{replay,harness} "$work/"
cp "$study"/{fixture.sh,score.sh,slices.txt} "$work/"
chmod +x "$work/replay/prepare.sh" "$work/harness/check.sh"
mkdir "$work/orbit"
c++ -std=c++20 -O1 -Iinclude "$study/geometry/orbit.cpp" \
  build/dev/libdatapump_satellite.a build/dev/libdatapump_orbital_files.a -o "$work/orbit-check"
"$work/orbit-check" "$study/predictions/101101-OMM.kvn" "$study/predictions/cached-OMM.kvn" \
  "$work/orbit" > "$work/orbit/fresh.csv" 2> "$work/orbit/events.log"
for f in "$work/orbit"/*; do cmp "$f" "$SO131_GEOMETRY/${f##*/}"; done
bash "$work/replay/build.sh"
bash "$work/replay/check_plan.sh" | cmp - "$work/replay/session.txt"
bash "$work/harness/build.sh"
(cd "$work/harness" && sha256sum -c products.sha256)
```

The [geometry generator](geometry/README.md) produces 1 Hz site predictions. The [converter](replay/README.md) applies its source patch in scratch storage. The plan check obtains the public Auto profiles from the GUI libraries. The [native harness](harness/harness.md) links the same production receiver and GUI message-history logic. Running the harness executable with no arguments invokes the original transport checks. Rebuilt executable hashes can depend on the toolchain and build paths.

## Regenerate the captures

```bash
for site in AR WV FL; do bash "$work/fixture.sh" "$site" raw; done
for hz in -1650 -1100 0 3600 4250 5900 7600; do bash "$work/fixture.sh" AR "$hz"; done
ar="$SO131_WEB/central/AR-SO131-1.adpcm"
mkdir -p "$work/early/receipts"
SO131_WORK="$work/early" bash "$work/replay/prepare.sh" AR "$ar" \
  1798862900 1798862990 1798863000 raw > "$work/early/receipts/AR-raw.log"
"$work/replay/check_plan" "$work/early/trials/AR-raw"
noise_source=_ref/satellites/RS-44/20270102-0150/replay/noise.cpp
echo "fe4f69af5fac2dc0b5dcea3e1aa4130dac6531a977a539bdcbcaa266d9cc1137  $noise_source" | sha256sum -c -
c++ -std=c++20 -O2 -ffp-contract=off "$noise_source" -o "$work/noise"
for label in AR-raw AR--1100; do
  "$work/noise" "$SO131_TRIALS/$label" "$SO131_TRIALS/$label-n32" .32 .25 \
    > "$work/receipts/$label-n32.log"
done
```

Choose a fresh directory for each run. The converter refuses an existing destination. Its packet cutoff is exclusive. The [early prefix](early/receipts/AR-raw.log) has its own timing origin. Truncating the [long input](receipts/AR-raw.log) would change the early test. To reproduce the [Florida rejection](receipts/FL-original-cut.log), pass `FL`, the [Florida archive](web/east/SO131-20270102-FL-1.adpcm), `1798862900 1798863085 1798863095 raw` to `prepare.sh` with a fresh `SO131_WORK`. Expect an unreached cutoff before any receiver assertion. The successful shorter conversion uses the times in `slices.txt`.

The [paired noise tool](../../RS-44/20270102-0150/replay/noise.cpp) uses seed 44909 and multiplies signal plus added noise by 0.25. Its `-n32` fixtures already contain the perturbation. Do not add a second realization in the harness. The numeric variants apply displacement before the tracked IF filter. The diagnostic mixer shift stays zero in every archived row.

## Check all 15 native trials

[score.sh](score.sh) checks the receiver output against independently established address 878351049 and value 1004. The following loop uses the original expectations from [trials.tsv](trials.tsv), including three failed assertions. It verifies each input digest before scoring. Each run writes a separate log under the working directory.

```bash
while IFS=$'\t' read -r record fixture bank mixer utc noise expected old_exit rest; do
  root=$work
  if [[ $record == early/* ]]; then root="$work/early"; fi
  label=${record##*/}
  label=${label%.log}
  input="$root/trials/$fixture"
  (cd "$input" && sed -n '2,4p' "$study/$record" | sha256sum -c -)
  rc=0
  SO131_WORK="$root" SO131_ALL="$((bank-1))" bash "$work/score.sh" \
    "$label" "$fixture" "$expected" "$mixer" "$utc" "$noise" || rc=$?
  test "$rc" = "$old_exit"
  grep '^SUMMARY ' "$work/$record"
  diff -u <(grep '^receipt=' "$study/$record" || true) <(grep '^receipt=' "$work/$record" || true)
done < <(tail -n +2 "$study/trials.tsv")
```

Compare the SUMMARY maximum, cutoff, gaps, DATA and GUI completion with the table, and inspect the assertion messages. The +5900 Hz single-calendar negative control admitted the correct word. West Virginia and Florida yielded zero DATA when a word was expected. These three cases exited 1 after scoring. A setup error that returns 1 is a different failure. The early row expects only a word and remains pending. Worker timing, workspace and backlog can vary across runs.

## Confirm detector attribution separately

The [matched +5900 Hz replay](branch/README.md) adds two output fields to the original harness and checks all six receipts against the original Auto trial. Run once on the two-calendar input. It verifies the base C++ source and all three fixture hashes before scoring.

```bash
sha256sum -c "$study/branch/sources.sha256"
bash "$study/branch/replay.sh" "$SO131_TRIALS/AR-5900" "$work/branch"
diff -u <(grep '^receipt=' "$study/branch/AR-5900-branch.log") \
        <(grep '^receipt=' "$work/branch/AR-5900-branch.log")
```

## Recompute the measurement tables and figure

These calculations use the known transmission and are independent of the admission checks. [The analysis guide](analysis/README.md) explains the failed primary timing fit, subsequent fixed-lag test, holdout, time controls and paired comparisons. The scripts use the original RF captures, public calendar and native code. They also check the exact materialized samples, noise and timing maps for the two pairs.

```bash
a="$study/analysis"
bash "$a/build-reference.sh"
bash "$a/run.sh"
python3 "$a/plot.py" "$SO131_OUT"
bash "$a/paired.sh"
for f in "$a"/*.tsv "$a"/*.txt "$a"/snr.svg; do
  cmp "$f" "$SO131_OUT/${f##*/}"
done
```

## Repeat the ordinary desktop replay

The [desktop launcher](desktop/replay.sh) uses Xvfb, Bubblewrap, X11, XTest, ImageMagick `import` and the [archived operator](../../RS-44/20270101-wideif/desktop/operate.py). The recorded GUI binary must have SHA-256 `876bbe7efe645111843e75d0dc4246f70935af4f5eeba306ebc9b82ffa68af52`. Its identity check remains active. The launcher expects that binary under `local-evidence/so131-20270102/bin/datapump-gui`. Place the launcher copy exactly two levels below the repository root plus `desktop/`, as in the scratch setup above. The input can be in any accessible absolute directory. Use an unused private display and run one case at a time.

```bash
mkdir -p "$work/desktop"
cp "$study/desktop/replay.sh" "$work/desktop/"
label=AR-raw
SO131_REPLAY_DISPLAY=:4373 bash "$work/desktop/replay.sh" "$SO131_TRIALS/$label/capture.tsv" "$label"
```

The launcher opens the capture in **Replay pass** and waits for the private GUI. On that display, wait for scored message completion, inspect the text and Info views, then close only that private instance. Repeat with `AR--1100-n32` and `AR-5900`. Compare the [input hashes](desktop/case-inputs.tsv), [status rows](desktop/status.tsv) and [screenshots](desktop/README.md). An exit of 143 after deliberate termination of a completed private GUI is a cleanup event. It carries no receiver verdict. If the historical executable is unavailable, a current GUI replay on regenerated files can test the current application, with a separate binary identity and provenance.
