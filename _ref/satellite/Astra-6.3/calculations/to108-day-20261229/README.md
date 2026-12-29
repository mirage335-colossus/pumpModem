# TO-108 daylight-pass archive tools

These small Python 3 scripts copy the original pass inputs into an archive
and reconstruct them for offline analysis. They do not open a radio or
connect to a receiver. Keep all original pass files until the archive has
been checked from Git.

## Pack after the capture stops

`pack.py SOURCE NEW_ARCHIVE` requires a destination that does not exist.
It checks the seven primary receiver logs for both a scheduled
`capture-end` and a `closed` event. These are recorder events. The
WebSocket close code may still indicate abrupt termination. The packer
preserves the station log, including failed attempts. Confirm successful RX return
and mixer restoration from that log before describing an uplink test as
complete.

The packer preserves the audio, packet cursors, S meters, waterfall frames
and display data for FW-wide, FW-low, FW-high, FW-bottom, NM-wide,
NM-beacon and NTX-wide. It includes each available stream and monitor for
NTX-a through NTX-d and FW-e. It also saves the NM-high monitor even when
the server backoff prevented a recording. An unavailable optional stream
does not block preservation of other channels.

The archive also includes the six site tracks and elements, schedule and
reference, exact Matrix and marker PCM, all four prepared waveforms, the
station and preflight logs, and the AMSAT report snapshot when present.
It includes the GRID survey waveforms, plan, executed timeline, synthetic
test result, hash receipt and live test log when those files are present.
Optional receiver logs are retained if a later attempt ends early.
The original-path inventory and SHA-256 list cover the restored input
files. Audio bytes are copied directly. Large files are divided into
ordered 47 MiB pieces. Boundaries align with PCM samples, 1,009-byte
ADPCM blocks and 2,053-byte display frames. A zero-byte FFT is retained
when no frames were recorded on that channel.

From the repository root, after the last receiver finishes, run

```sh
day=local-evidence/to108-20261229-day
archive=_ref/satellite/Astra-6.3/measurements/to108-day-20261229
python3 _ref/satellite/Astra-6.3/calculations/to108-day-20261229/pack.py "$day" "$archive"
```

Do not run this command while a receiver file is growing.

## Restore and audit

Use a new output directory for restoration.

```sh
archive=_ref/satellite/Astra-6.3/measurements/to108-day-20261229
tools=_ref/satellite/Astra-6.3/calculations/to108-day-20261229
work=$(mktemp -d)
python3 "$tools/restore.py" "$archive" "$work/inputs"
python3 "$tools/audit.py" "$work/inputs" > "$work/streams.tsv"
```

Restoration verifies every reconstructed byte count, manifest hash and
listed source hash. The audit checks monotonic audio arrivals and byte
cursors, final file sizes, ADPCM SYNC headers, final waterfall cursors,
and the GRID survey PCM hashes when available. Auxiliary FFT files have only a header in the matching frame table. It reports each stream's sample
count and arrival timing, plus monitor-only failures and the survey count. The four
marker or Matrix PCM waveforms are signed 16-bit, little-endian, 48 kHz.
The WebSDR files are 48 kHz mono audio plus their sidecars. A monitor and
displayed spectrum do not preserve coherent RF phase.

The restore concatenation test can be run without a capture archive:

```sh
python3 _ref/satellite/Astra-6.3/calculations/to108-day-20261229/restore.py --self-test
```

The full day archive is experimental research material. Build outputs,
temporary restored copies and analysis intermediates can be removed after
the related offline checks have been reproduced from the committed tree.

## Replay the saved research measurements

Read the [field report](../../measurements/to108-day-20261229/README.md)
for the hardware, hypotheses and results. The following commands start at
the repository root. Use Bash, Python 3.10+, GNU coreutils, patch, C++20
and the FFTW3f runtime. Allow a few GB for the working files. Use the
same shell throughout. The saved `preflight.sha256` and `grid.sha256`
include the original station executables and source names for provenance.
The offline archive omits live transmit programs. The two manifests below
cover the stored evidence and all reconstructed field inputs respectively.

```bash
set -eu
base="$PWD/_ref/satellite/Astra-6.3"
run="$base/measurements/to108-day-20261229"
tools="$base/calculations/to108-day-20261229"
work=$(mktemp -d)
data="$work/inputs"
study="$work/day"
bin="$study/bin"
(cd "$run" && sha256sum --quiet -c SHA256SUMS)
python3 "$tools/restore.py" "$run" "$data"
(cd "$data" && sha256sum --quiet -c captures.sha256)
python3 "$tools/audit.py" "$data" > "$work/audit.tsv"
cmp "$work/audit.tsv" "$run/capture-audit.tsv"
python3 "$tools/pool-word.py" "$run/analysis/word/closed" > "$work/pool.txt"
cmp "$work/pool.txt" "$run/analysis/word/closed/pool-results.txt"
python3 "$tools/pool-grid.py" "$run/analysis/grid/closed" --main > "$work/grid.tsv"
gzip -dc "$run/analysis/grid/closed/pool-main.tsv.gz" | cmp - "$work/grid.tsv"
bash "$tools/build.sh" "$study"
"$bin/grid-search" --self-test "$data/grid-timeline.tsv"
"$bin/waterfall-analyze" --self-test
"$bin/waterfall-rank" --self-test
"$bin/beacon-search" --self-test
```

The adapter applies pass-specific changes to scratch copies of the
[earlier native diagnostics](../to108-20261229/offline/README.md).
It replaces the marker, survey, Morse and word timings with the day
schedule and enables the extra recorded channels. The survey patch
changes the slot count, cadence, blanks, ID and per-slot inspection.
The new `stationary` and `slot` checks use the same native capture loader.
The Python programs package, verify and summarize tables. All signal
processing and modem work remains in C++.

### Follow a particular candidate

```bash
cd "$data"
"$bin/grid-search" . FW grid-timeline.tsv grid-live.log full > "$work/FW.tsv"
"$bin/grid-search" --inspect . FW grid-timeline.tsv grid-live.log 581160850 20
"$bin/slot" . FW 581160850 > "$work/slot.tsv"
cmp "$work/slot.tsv" "$run/analysis/FW.slot.tsv"
"$bin/stationary" . FW 0
"$bin/stationary" . FW -90
"$bin/markers" . FW 0 > "$work/markers.txt"
"$bin/cw-check" . FW > "$work/ids.tsv"
TO108_TX_LEAD=.09 "$bin/partial" FW-wide-1 1798565757.44 \
    reference.tsv "$work/corrected" 0 > "$work/ranks.txt"
"$bin/fragments" FW-wide-1 145913500 1798565757.44 reference.tsv > "$work/gate.tsv"
"$bin/drift" . FW reference.tsv 1798565757.44 > "$work/drift.tsv"
"$bin/beacon-search" . "$work/beacons" --sweep --secondary
"$bin/paired" . "$work/beacons/paired-145890"
"$bin/beacon-rank-sweep" "$work/beacons/FW-bottom-145890-peaks.tsv" 100 12
```

Use FW, NM or NTX as the main site name for `grid-search` and
`project`. The fragment and partial tools take the file stem including
`-wide-1`. Use the [channel offset table](../../measurements/to108-day-20261229/analysis/word/README.md)
for alternate file stems. The dial model reads station and receiver logs
from the restored working directory. It assumes a 90 ms advance from
TX acknowledgment and 115 ms receiver tuning delay. Omit
`TO108_TX_LEAD` for the nominal audio model. For the two controls use
1798565552.44 and 1798565962.44. For marker controls use −90 and +260 s.
The Morse comparison uses −180 s (−235 s for GRID) and +260 s. Files under
`analysis/word/closed` and `analysis/grid/closed` use complete packet
histories. Earlier results record the changing time estimate during capture.
The examples are for a matching host and compiler. Small numerical changes
can alter ranks.

`slot` tests 581160850, 581288575 or 581289000 Hz, using the repeated
uplink that maps into each main receiver. Its first line reports the
capture time estimate. Subsequent rows cover 4 s before to 4 s after
each 0.5 s probe, including the equivalent blank. A 125 ms Hann transform
has 8 Hz spacing. The near peak is within three bins of the nearest
predicted bin. The strongest local peak is within 75 bins. The comparison
median excludes the central 13 bins. The marker-line check uses 100 ms,
±20 Hz around the recorded ground lines and a ±180 Hz background.
A single gap frame has no slope estimate.

For display-power tests, run the following in the restored directory.

```bash
for site in FW NM NTX; do
    "$bin/waterfall-analyze" "$site" "$site-wide-1.fft" \
        "$site-wide-1.frames.tsv" "$work/$site.power.tsv"
done
for site in NM NTX; do
    "$bin/waterfall-rank" "$work/FW.power.tsv" FW.orbit.tsv \
        "$work/$site.power.tsv" "$site.orbit.tsv" "$work/FW-$site.rank"
done
```

Each 5 kHz, 1 s cell is compared with neighboring bands and off-time
windows. Marker controls use −140 and +260 s and DATA uses ±205 s.
Only offsets with enough usable measurements at both sites are scored.
Previously a read during recording failed the cursor check because the
file was still growing. The saved rankings used closed files.

### Run the native Matrix receiver

The native modem inputs came from revision
`71af71f464ed7aa34eb7a726f23cdca6fa0516c2`. Use the
[historical build instructions](../to108-20261229/matrix/README.md#build-from-the-historical-source)
from the repository root with the same `work`, substituting
`$study/matrix/build-tools.sh` for the final build script. Use the
daylight epoch below. The historical standalone marker executable targets
the earlier pass. The daylight raw PCM bank already contains the exact
markers and IDs.

```bash
mkdir "$work/generation"
cp "$data/AMSAT-GP.kvn" "$work/generation/"
(cd "$work/generation" && "$out/to108-render" 1798565757.44 > plan.txt)
(cd "$work/generation" && "$out/to108-forecast" > forecast.txt)
for f in plan.txt forecast.txt reference.tsv tracking.tsv ab3pi-data.s16; do
    cmp "$work/generation/$f" "$data/$f"
done
for site in FW NM NTX; do
    "$bin/project" "$data" "$site" 1798565749.44 400 "$work/$site" 0
    "$out/to108-replay" "$work/$site-0.cf32" 1798565749.44
done
"$out/to108-replay" synthetic 1798565749.44
TO108_CONTROL_PROJECTION="$work/NM-0.cf32" TO108_TEST_DB=10 \
    "$out/to108-replay" synthetic 1798565749.44
```

The five generated files matched the saved originals byte for byte
in the field environment. Projection converts the recorded real audio to
normalized 8 kHz complex samples. It cannot undo the original web-radio
filters. For candidate checks use the `.projection` log's duration and
signed offset, then supply the `.native` log's signed time adjustment
after the epoch. The earliest 115 s checks test acquisition only. The
400 s projections cover the full scheduled quiet interval. A zero gap
count in the native log says nothing about missing upstream RF samples.

### Check the New Mexico timing hypothesis

Use the restored inputs, generated study and native receiver from above.
The [timing measurements](../../measurements/to108-day-20261229/analysis/timing/)
include the first percentile of arrival time minus decoded duration in
each of 15 one-minute bins. The last column is the median slope over all
105 pairs of minutes. A persistent rise can come from sample timing,
queueing or a mix of the two. The fixed-line estimates depend on knowing
the true stationary RF and tuning delay. Each line has its own bias.

```bash
cd "$data"
python3 "$tools/packet-time.py" . > "$work/packets.tsv"
cmp "$work/packets.tsv" "$run/analysis/timing/packets.tsv"
"$bin/timing-line" . NM 145929167
"$bin/wide" . NM grid-timeline.tsv grid-live.log full > "$work/NM-wide-grid.tsv"
"$bin/wide" . NM-beacon grid-timeline.tsv grid-live.log full > "$work/beacon-wide-grid.tsv"
c++ -O3 -std=c++20 -DNDEBUG -DLAG_SECONDS=3 \
    "$study/offline/source/partial.cpp" -l:libfftw3f.so.3 -o "$work/three"
TO108_TX_LEAD=.09 "$work/three" NM-wide-1 1798565757.44 reference.tsv "$work/three-data" 0
TO108_TX_LEAD=.09 "$bin/partial-clock" NM-wide-1 1798565757.44 reference.tsv "$work/clock-data" 0
"$bin/project-clock" . NM 1798565749.44 400 "$work/rate" 0
"$bin/project-clock" . NM 1798565749.44 115 "$work/rate" 1359 -6109 -3047 7266 -4594 -8297
"$out/to108-replay" "$work/rate-0.cf32" 1798565749.44
"$out/to108-replay" "$work/rate-1359.cf32" 1798565749.44 .072
TO108_CONTROL_PROJECTION="$work/NM-0.cf32" TO108_TEST_DB=10 \
    "$out/to108-clock" synthetic 1798565749.44
```

The wider survey uses 21 timing choices from −1 to +1 s at 100 ms
intervals. At the extremes a window can include a neighboring slot.
The broad timing result is a stress check, with no calibrated significance.
For the three-site comparison, pool this NM table with the original
complete FW and NTX tables, using names NM.tsv, FW.tsv and NTX.tsv
in a separate directory. The wide NM-beacon run stays separate.

The historical coded MFSK receiver [rejected an 800 ppm trial](../../measurements/to108-day-20261229/analysis/timing/NM--3047.clock)
because this scoring path supports at most 100 ppm. The alternative
`project-clock` and `partial-clock` preserve the packet-derived origin,
stretch the decoded NM audio by 1.000770 and retain the original tuning
log times. The [64-tap interpolator](clock.hpp) uses 1,024 fractional
phases and a Hann-windowed sinc. The 770 ppm model corresponds to about
47,963 samples/s and 43 ms of accumulated change over the word.
The native receiver operates with the same search settings on the
resulting projection. The synthetic control compresses the injected
complex recording, then applies the inverse correction before replay.
It checks the method on a known input. It cannot establish the cause
or size of any clock error in the actual web radio.
