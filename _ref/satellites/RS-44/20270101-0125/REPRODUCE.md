# Checking the RS-44 field record

These offline checks use ordinary Git files. They never need a remote
receiver, an IC-7100, a network connection, a changed clock or a Git LFS
server. Start in the checkout and keep the same Bash shell for the sections
you want to run. The checks below write to disposable scratch directories.
The first section alone verifies all archived files, including all parts.

```bash
set -eu
repo="$(git rev-parse --show-toplevel)"
archive="$repo/_ref/satellites/RS-44/20270101-0125"
pass="$archive/pass"
cd "$archive"
sha256sum --quiet -c SHA256SUMS
mkdir -p "$repo/local-evidence"
work=$(mktemp -d "$repo/local-evidence/rs44-check.XXXXXXXX")
printf 'Working directory %s\n' "$work"
```

[SHA256SUMS](SHA256SUMS) covers every file under this archive except
itself. The [original 248-entry manifest](pass/ORIGINAL.sha256) covers
the initial evidence selection. The archive also retains the surrounding
data, including pilot fits, controls, earlier attempts, monitoring logs,
auxiliary sources and station screenshots. The original report is
[verbatim text](history/RECORDING.md.txt). Its [readable edition](pass/RECORDING.md)
uses repository links and includes the final station evidence. The
[temporary coverage snapshot](history/rs44-coverage.csv) predates the end
of recording. Use [final coverage](pass/results/coverage.csv) for durations.

## Restore the original files

The three large replay streams use 48 MiB pieces with zero-based decimal
suffixes. Concatenation recovers the original bytes. The raw web recordings,
listening WAVs and both station captures need no assembly. This optional
check needs about 1.2 GB of free workspace, C++20 and Python 3. It also
compares the complete signal received by the normal GUI with the signed
16-bit input from the wideband tracking bridge.

```bash
cp -R "$pass" "$work/original"
cd "$work/original"
cp "$archive/history/RECORDING.md.txt" RECORDING.md
mv ORIGINAL.sha256 SHA256SUMS
capture=calibrated/data/datapump/matrix-passes/pass-1798767015372717-0
for file in locked/sent.s16 calibrated/sent.s16 "$capture/capture.f32le"
do
  cat "$file".part[0-9][0-9] > "$file"
done
sha256sum --quiet -c SHA256SUMS
c++ -std=c++20 -O2 analysis/check-record.cpp -o "$work/check-record"
"$work/check-record" calibrated/sent.s16 "$capture/capture.f32le" > "$work/frames.txt"
cmp calibrated/complete-frames.txt "$work/frames.txt"
python3 analysis/session-check.py "$capture" > "$work/sequence.txt"
cmp calibrated/sequence.txt "$work/sequence.txt"
```

The station recordings contain 7,133,569 and 79,104 mono float samples at
48 kHz. The successful Loveland replay contains 39,945,600. Its first
2,400 samples uniquely match frame 1,233,600 of the supplied 16-bit PCM
within the first 120 seconds. Every recorded value equals that stream's
corresponding signed sample divided by 32,768. See the
[time map](pass/calibrated/sequence.txt) for the distinction between
continuous frame offsets and estimated capture timing.

## Regenerate the chart

The original [one-second trace](pass/results/tone-trace.csv) contains the
unsmoothed points and the centered five-second series. The following steps
recreate the SVG and PNG outside the repository and compare the CSVs and
numerical summary. Python 3 uses the standard library for aggregation.
Rendering the PNG uses the system librsvg and GdkPixbuf libraries and
Noto Sans. If the rendering stack differs, compare the SVG and CSV first.

```bash
mkdir -p "$work/results" "$work/snr"
cd "$pass"
python3 analysis/coverage.py "$work/results/coverage.csv"
cmp results/coverage.csv "$work/results/coverage.csv"
cp results/geometry.csv "$work/results/"
cp -R reference "$work/"
cp snr/LV-final-{buckets,series}.csv snr/NY-final-{buckets,series}.csv "$work/snr/"
cd "$work"
figures=$(mktemp -d /tmp/rs44-figures.XXXXXXXX)
python3 "$pass/analysis/trace.py" snr/LV-final-buckets.csv snr/NY-final-buckets.csv "$figures" final > results/summary.txt
python3 "$pass/analysis/render.py" "$figures/rs44-snr.svg"
sha256sum "$figures"/rs44-snr.*
python3 "$pass/analysis/compare.py" final
python3 "$pass/analysis/tone_table.py" final
python3 "$pass/analysis/directions.py"
python3 "$pass/analysis/distance.py"
for name in tone-trace.csv summary.txt sections.csv tones.csv directions.csv range-comparison.csv
do
  cmp "results/$name" "$pass/results/$name"
done
```

Both formats matched the original plots on the acquisition host.

```text
4d47582175b400949f5f824435f88436115b8be4405718cf3f64e90218b24fe5  rs44-snr.svg
a82eb4c22505a7976ef8c581b13b22d45dd5f2ec6712c5e4c2a9c012498468fc  rs44-snr.png
```

## Remeasure the two confirmed tone patterns

The recordings are fixed-dial USB audio with the WebSocket channel byte
removed. Each 1,009-byte ADPCM block contains an eight-byte sync header
and up to 2,002 decoded samples. Each packet-map row gives arrival Unix
milliseconds, cumulative bytes and dial Hz. Keep segment clocks separate.
Orbit columns give UTC Unix seconds, the predicted beacon and channel
frequencies in Hz with the normal −2600 Hz correction, site elevation
in degrees and range rate in km/s.

Use C++20, the repository's native [ADPCM decoder](../../../../tests/matrix_field_capture.hpp)
and the single-precision FFTW 3 runtime. The frozen offsets came from
[early observations](pass/snr/frozen-alignments.tsv). This measurement
uses the known tone sequence. Only the GUI trial tests message acquisition.
The original fit files record how many bytes had arrived when analysis
began. Running the same selection on the finished captures reproduced
both 3,932-row DATA series and all four fixed-width tables byte for byte.
Each run examined 4,412 windows including the pre- and post-DATA margins.

```bash
cd "$pass"
mkdir -p "$work/snr"
c++ -std=c++20 -O2 -I"$repo/tests" snr/tone_snr.cpp -l:libfftw3f.so.3 -o "$work/measure"
"$work/measure" --self-test
"$work/measure" LV-RS44-1.adpcm LV-RS44-1.tsv LV.orbit reference/actual.tsv 1798767108.096 "$work/snr/LV-final" -0.125 -320 .17 -.5 .5 -3000 3000
"$work/measure" NYB-RS44-1.adpcm NYB-RS44-1.tsv NY.orbit reference/actual.tsv 1798767108.096 "$work/snr/NY-final" 0.125 1512 .17 -.5 .5 -3000 3000
for site in LV NY; do
  cmp "$work/snr/$site-final-series.csv" "snr/$site-final-series.csv"
  python3 snr/aggregate.py "$work/snr/$site-final-series.csv" "$work/snr/$site-final-buckets.csv" 1 frozen
  cmp "$work/snr/$site-final-buckets.csv" "snr/$site-final-buckets.csv"
  python3 snr/aggregate.py "$work/snr/$site-final-series.csv" "$work/snr/$site-final-48hz-buckets.csv" 1 frozen48
  cmp "$work/snr/$site-final-48hz-buckets.csv" "snr/$site-final-48hz-buckets.csv"
done
```

See [measurement definitions and limitations](pass/snr/README.md),
[comparison plan](pass/results/interpretation-plan.txt), [file map](pass/snr/chart-inputs.tsv)
and [New Mexico follow-up](pass/snr/NM-future-results.csv).
The unqualified West Virginia and New Mexico final tables intentionally
contain headers only. Signal-plus-noise and noise are pooled in linear
units. Nonpositive excess retains its sign in the data and has no dB
value. Overlapping windows are correlated. Earlier drift, pilot, guard-band,
interim and alternate-width trials remain labeled separately.

## Check the listening audio

The six [listening copies](pass/results/listening-files.csv) use 48 kHz,
signed 16-bit mono PCM, gain 0.5 and a 1650 Hz target audio center. The
extra include directory resolves the historical three-level relative
include against this checkout's tests directory. The following check
converts one clip at a time and verifies it before reusing the output path.

```bash
cd "$pass"
c++ -std=c++20 -O2 -I"$repo/src/gui/matrix" listen/rs44_audio.cpp -l:libfftw3f.so.3 -o "$work/listen"
while IFS=, read -r name source rest; do
 case "$source" in
 LV-*) station=LV; hz=-320 ;;
 NYB-*) station=NY; hz=1512 ;;
 WV-*) station=WV; hz=0 ;;
 NM2-*) station=NM; hz=2290 ;;
 *) continue ;;
 esac
 "$work/listen" "$source" "${source%.adpcm}.tsv" "$station.orbit" "$work/test.wav" --gain 0.5 --residual-hz "$hz" --begin-utc 1798767104 --end-utc 1798767606 >"$work/wav.log" 2>&1
 cmp "$name" "$work/test.wav"
 printf 'Verified %s\n' "$name"
done < results/listening-files.csv
```

The [40-second Loveland sample](history/rs44-audio-test.wav) and
[West Virginia format check](history/rs44-wv-snippet.wav) are earlier
converter checks. For the longer experimental controls, use the same
Loveland arguments with `--begin-utc 1798767070 --end-utc 1798767850`.
Add `--notch-hz 7390` only for the filtered comparison. Both recreated
WAVs matched the [original hashes](pass/results/filtered-intermediate.txt).
The notch preceded the Doppler shift. Neither the successful GUI trial
nor the measured SNR curve used it.

## Rebuild the geometry and tone schedule

This optional check uses the repository's [native development build](../../../../docs/building.md),
including the satellite, orbital files, Matrix, core, FFT and bundled XZ
archives and the system OpenSSL library. It reproduced the actual slot
table and all 1,327 one-second geometry rows on the acquisition host. A
different floating-point environment can change rounding.

```bash
cd "$pass"
c++ -std=c++20 -O2 -I"$repo/include" analysis/geography.cpp "$repo/build/dev/libdatapump_satellite.a" "$repo/build/dev/libdatapump_orbital_files.a" -o "$work/geometry"
"$work/geometry" 2027-01-01-01_15-OMM.kvn > "$work/geometry.csv"
cmp results/geometry.csv "$work/geometry.csv"
c++ -std=c++20 -O2 -I"$repo/include" reference/generate_reference.cpp -L"$repo/build/dev" -ldatapump_matrix -ldatapump -ldatapump_fft -lcrypto "$repo/build/dev/third_party/xz/liblzma.a" -pthread -o "$work/ref"
"$work/ref" 1798767108.096 ab3pi > "$work/reference.tsv"
cmp reference/actual.tsv "$work/reference.tsv"
```

## Limits of the historical scripts

- [Collection](pass/capture.cjs), monitoring and GUI control files document
  the equipment and inputs used during the event. They include historical
  public server names, display numbers, device paths, fixed deadlines and
  temporary paths. Do not use those scripts to verify the archive. Use the
  offline checks above. Notes written before the pass describe provisional
  steps. The [final report](pass/RECORDING.md) and [station record](pass/station/pre-close/README.md)
  give the observed outcomes.
- The [calibrated trial](pass/calibrated/run.sh) used an isolated display,
  fake clock, private home, no network, a virtual serial adapter that
  rejects PTT, and a virtual ALSA input. The [native bridge](pass/locked/feed.cpp)
  followed [GUI dial commands](pass/calibrated/dial.tsv), shifted the
  received signal to a 12 kHz IF, and delivered 2,400-sample blocks.
  The GUI applied its own tracking and receiver processing. The recorded
  dial, mixing, timing, decision and PCM evidence can be checked without
  the original machine. The original build, fake-clock library, virtual
  sysfs layout, kernel schedule and hardware are not bundled.
- The chronological attempts include [Auto](pass/automatic/),
  [fixed-duration default trim](pass/locked/), [calibrated](pass/calibrated/),
  [manual](pass/manual/), [unfiltered](pass/baseband/), [notched](pass/filtered/)
  and [independent diagnostics](pass/probe/). Earlier startup errors and
  missed detections remain part of the record. A later ALSA reopen can
  reset a plug-in echo file. Use the time-specific comparisons in each run.
- The experiment had already discarded some redundant replay inputs and
  temporary controls before archival. Their [startup hashes](pass/results/startup-replay-hashes.txt),
  [early checks](pass/results/earlier-replay-hashes.txt), [manual checks](pass/results/manual-intermediate.txt)
  and [filtered checks](pass/results/filtered-intermediate.txt) identify
  those files. They are separate from the archive manifest. No original
  web recording was removed. Font caches, bytecode, named pipes, temporary
  binaries and unrelated passes are outside this research dataset.
