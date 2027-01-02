# Reproducing the saved-pass checks

Run these optional offline checks from the repository root in one Bash
shell with the [Linux development build](../../../docs/building.md).
Use a fresh directory under `local-evidence`. The archived converters
need the existing native development libraries, Ninja, FFTW3f and
libsamplerate. Only the SO-50 synthetic test runs in routine CTest. The
longer archive checks reuse the original media and create no new RF.

```bash
set -euo pipefail
cmake --build build/dev --target test_matrix_gui_replay test_matrix_pass_recording \
    test_matrix_capture_replay test_matrix_satellite_recordings test_matrix_audio
mkdir -p local-evidence
w=$(mktemp -d "$PWD/local-evidence/saved-pass.XXXXXXXX")
r="$PWD/_ref/satellites"
gui="$PWD/build/dev/test_matrix_gui_replay"
```

## JO-97

The original [native harness](../JO-97/20270102-0340/harness/harness.md)
links against this build. Keep the interval, archived session, packet
limits and audio gain fixed. The flat control privately replaces the
frequency response table and checks its output hashes.

```bash
j="$r/JO-97/20270102-0340"
va="$j/web/east/JO97-20270102-VA-1.adpcm"
mkdir -p "$w"/{replay,harness,coherence}
cp "$j"/replay/{prepare.sh,build.sh,builder.patch,session.txt} "$w/replay"
cp "$j"/harness/{build.sh,check.sh,test_matrix_capture_replay_jo97.patch} "$w/harness"
cp "$j/coherence/flat.sh" "$w/coherence"
export JO97_GEOMETRY="$j/geometry" JO97_WORK="$w"
bash "$w/replay/build.sh"
bash "$w/harness/build.sh"
for v in raw 0 -650 -1620 4350 5350; do
    bash "$w/replay/prepare.sh" VA "$va" 1798861840 1798862408 1798862418 "$v"
done
JO97_FLAT_EXPORT="$w/trials/VA-flat" bash "$w/coherence/flat.sh" "$w" "$va" full
for n in 20 28 46; do
    JO97_IF_WORK="$w/tools" bash "$j/if-snr/noise.sh" \
        "$w/trials/VA-raw" "$w/trials/VA-raw-n$n" ".$n" .25
done
for v in raw flat 0 -650 5350 raw-n20 raw-n28; do
    JO97_ALL=0 bash "$w/harness/check.sh" "$w/trials/VA-$v" 0 0 0 word 878350546 1004
done
for v in -1620 4350 raw-n46; do
    JO97_ALL=0 bash "$w/harness/check.sh" "$w/trials/VA-$v" 0 0 0 none 878350546 1004
done
JO97_ALL=0 bash "$w/harness/check.sh" "$w/trials/VA-0" 0 60 0 none 878350546 1004
"$gui" --jo97 "$w/trials/VA-0/capture.tsv"
"$gui" --jo97 "$w/trials/VA-raw/capture.tsv"
"$gui" --jo97 "$w/trials/VA-5350/capture.tsv"
"$gui" --jo97-miss "$w/trials/VA-raw-n46/capture.tsv"
build/dev/test_matrix_satellite_recordings --jo97
build/dev/test_matrix_satellite_recordings --jo97-if
```

Inspect the positive summary for `DATA=1 complete=1`,
`gui_pass_end_complete=1`, `pass_end=1 no_room=1`. A `word` assertion
alone does not establish completion. The `none` cases document observed
misses and the mistimed negative. Future correct recovery of a real
signal warrants updating the comparison, not rejecting the improvement.
Use the [input hashes](jo97-inputs.sha256) from inside `$w/trials`.

## AO-73

```bash
bash "$r/AO-73/20261231-1107/pass/current-gui/build-fixture.sh" "$w/ao73"
"$gui" --ao73 "$w/ao73/full/capture.tsv"
"$gui" --ao73-cut "$w/ao73/truncated/capture.tsv"
build/dev/test_matrix_satellite_recordings --ao73-20261231
```

The [generator](../AO-73/20261231-1107/pass/current-gui/README.md)
stops the second file **after DATA**. The last command exercises a separate
cut **inside DATA**, an incorrect clock and insufficient audio.

## SO-50

```bash
"$gui" --so50
ctest --test-dir build/dev -R '^matrix_so50_(brief|standard|long)_if$' --output-on-failure
```

Recreate the [historical session](../SO-50/20270102-replay/replay/session.txt)
without generating a new Auto plan for an old waveform. The historical
source hash list predates changes to `tests/test_so50_replay.cpp` and
`src/gui/matrix/satellite_link.cpp`. The archived converter still
builds from the native archive reader. Require the recorded hashes for
all nine output files before replaying them.

```bash
s="$w/so50"
mkdir -p "$s/trials"
cp -R "$r/SO-50/20270102-replay/replay" "$s/replay"
(cd "$s/replay" && sha256sum -c tools.sha256)
bash "$s/replay/build.sh"
for line in '1807A 878207044 152' '1807B 878207117 63' '1629B 878204197 152'; do
    read -r tag ordinal duration <<< "$line"
    src="$r/SO-50/20261229-${tag%?}/recordings"
    (cd "$src" && sha256sum --quiet -c SHA256SUMS)
    stream=("$src"/so50-AR-*.adpcm)
    test "${#stream[@]}" = 1
    out="$s/trials/AR-$tag-raw"
    mkdir "$out"
    "$s/replay/emit" "${stream[0]%.adpcm}" "$src/AR.orbit.tsv" "$ordinal" "$duration" raw "$out"
    cp "$s/replay/session.txt" "$out"
done
(cd "$s/trials" && grep -E 'AR-(1807A|1807B|1629B)-raw/' "$s/replay/fixtures.sha256" | sha256sum -c -)
"$gui" --so50-recorded "$s/trials/AR-1807A-raw/capture.tsv"
"$gui" --so50-recorded-miss "$s/trials/AR-1807B-raw/capture.tsv"
"$gui" --so50-recorded-miss "$s/trials/AR-1629B-raw/capture.tsv"
```

Remove the newly generated working directory after verifying the
[results](README.md). The sources and historical measurements stay in
the repository.
