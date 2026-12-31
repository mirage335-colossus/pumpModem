# Checking the 31 December AO-73 archive

## Integrity and provenance

From this directory run the following commands. They read the archive
without contacting a web radio, opening a device or changing any clock.

```sh
sha256sum -c SHA256SUMS --quiet
(cd remote && sha256sum -c recordings.sha256 && sha256sum -c wav.sha256)
(cd pass && sha256sum -c receipt.sha256)
(cd pass/station-gui && sha256sum -c station.sha256)
```

The first list covers every file here except itself, including the original
four lists. Other hashes in the archived experiment refer to specific builds,
prefixes or regenerated files. The historical paths in those records are
verbatim. The source streams, explicit listening copies and original
measurements are regular Git blobs. No Git LFS server, live prediction cache
or web radio is needed to read them.

* The station and first manual replay used the same
  [executable](pass/station-gui/identity.txt) (SHA-256 starting `f8e44323`).
  The original native replay used source
  `f2b5be0037a3d2f866e3fed3aad013b8593203f0` with
  [these library hashes](pass/replay/library-hashes.txt).
* The interruption changes are preserved in
  `0cfdd56924b977240f3cf241036b5542ebadcd2f`. The
  [intact](pass/original-gui/gui.sha256) and
  [fade](pass/af-fade/gui.sha256) GUI replays used
  `9982b8fa97c749e1624298f590810b5489d0fb2c21fda10393e5f859a0fc8333`.
  The [audio hard cut](pass/af-cut/gui.sha256) and the two moving-IF
  [intact](pass/full-gui/gui.sha256) and [cut](pass/cut-gui/gui.sha256)
  trials used an earlier rebuild starting `9f2f7fac`. The Auto and
  overflow trials used `dc37830d`. Do not attribute all these observations
  to one executable. The [initial build](pass/build.log) records the
  local Release configuration. No reproducible binary build is claimed.
* The [earlier four CTest checks](pass/interruption/gui-tests.log)
  preceded the last changes. The [final focused checks](pass/interruption/device-tests.log)
  cover interrupted DATA, GUI history, satellite link and live tuning.
  They correspond to `test_matrix_audio --interrupted-satellite-data`,
  `test_gui_matrix --message-history`, `test_satellite_link` and
  `test_matrix_audio --live-satellite-tuning` under `build/dev`.
  This is scoped field evidence, without full-suite or release qualification.
* The [original cutoff control](pass/interruption/original-cut.log)
  records a miss with ordinary drain alone. The [first experimental
  threshold](pass/interruption/controls.log) was 9.836415. Use
  [bounded.log](pass/interruption/bounded.log) and
  [auto-controls.log](pass/interruption/auto-controls.log) for the retained
  9.831454 threshold and the two different calendar selections.

## Recording and timing

The originals are raw OpenWebRX audio payloads with the one-byte WebSocket
channel indicator removed. The [capture source](remote/capture.cjs) and
the fixed dial tables in `remote/*.tsv.pred` describe collection. They are
historical records. Do not reconnect to reproduce a past observation.
The stdout files show a proposed later window. The audio timestamps, byte
cursors and per-attempt logs establish actual coverage. Initial DNS failures
preceded successful connections. Five [New Mexico attempts](remote/AO73NM-05.log)
failed before any audio arrived.

Each headerless `remote/AO73*.tsv` row is arrival in Unix milliseconds,
cumulative bytes and dial Hz. Every dial is 145947000. Cursors increase
strictly and end at 57,737,800 and 14,983,758 bytes. Fort Worth stores one
16-bit little-endian sample per two bytes. For North Texas the native
[ADPCM reader](../../../../tests/matrix_field_capture.hpp) handles 1,009-byte
blocks with eight-byte headers and two samples per payload byte. For a
cursor `b`, use `2 × (1001 × floor(b / 1009) + max(0, b % 1009 − 8))`.
For each site sort arrival seconds minus cumulative frames divided by
48,000. Select zero-based row `floor(count / 100)` and subtract the assumed
lag in the [pass table](README.md#which-receivers-heard-it). The original
FW PCM and native NTX decode each match the entire corresponding 48 kHz
WAV after the 44-byte header. ADPCM compression occurred at the source.

[Geometry](pass/geometry.cpp) used the frozen station OMM as
`AMSAT-GP.kvn`, seconds 1798715220 through 1798716120 inclusive. Each of
the six `*39444.orbit.tsv` tables has 901 one-second predictions. The
[summary](pass/geometry.log) clips sites already visible at 11:07.
The early spectral check has 1,688 [FW](pass/FW.peaks.csv) and 1,693
[NTX](pass/NTX.peaks.csv) quarter-second windows. It ran on growing files.
Its [command](pass/check-reception.sh) used an early 25th sorted origin,
not the final retrospective packet clock. The [spectrum measurement](pass/spectrum/spectrum.cpp)
and its field audio header are preserved together. The historical command
referred to the executable in the previous observation's scratch directory.
The `.offset` rows give Unix seconds, peak above median in dB, audio peak Hz,
residual Hz after nominal Doppler, and clipped sample count. The clip totals
in those windows are three and zero. Peaks include interference and do not
identify DATA. The listening excerpt used its own [early packet map](pass/listen/FW-AO-1.packets.tsv)
and [dial](pass/listen/FW-AO.monitor).

## Recreate the inputs in a disposable directory

The archived sources document how the measurements were taken. They are
outside the application build. The replay calls the production Matrix,
GUI and satellite libraries. It has no device or network input.
Use a Linux development checkout with the project’s native Release
build (`./build.sh build`, Ninja, testing enabled), C++20, FFTW3f,
ALSA and libsamplerate. Start in the repository root. The following
creates the historical relative paths **in a fresh scratch directory**.
All generated samples and compiled tools belong there.

```sh
set -eu
repo=$PWD
archive=$repo/_ref/satellites/AO-73/20261231-1107
work=$(mktemp -d)
mkdir "$work/local-evidence"
ln -s "$repo/build" "$work/build"
ln -s "$archive/remote" "$work/local-evidence/ao73-live-20261231-1108"
cd "$work"
a=local-evidence/ao73-20261231-1107
cp -R "$archive/pass" "$a"
cp "$a/station-gui/2026-12-31-11_07-OMM.kvn" "$a/AMSAT-GP.kvn"
bash "$a/replay/build-replay.sh"
"$a/replay/replay" project 1798715515 290 FW
mv "$a/replay/FW.iq" "$a/interruption/FW.iq"
"$a/replay/replay" project 1798715515 520 FW
(cd "$a/interruption" && sha256sum -c projection.sha256)
(cd "$a/replay" && sha256sum -c projection.sha256)
bash "$a/compare/build-and-check.sh"
```

The first projection independently cuts the source **before** conversion.
The second reads to the end of the available audio. Both 8 kHz complex
float32 results matched the frozen projection hashes on the local build.
The final comparison runs the production encoder against a copy of the
saved decision. Its expected text never enters acquisition. To make
fresh receiver decisions, use `"$a/replay/replay" decode 1798715515 520 FW`
and repeat with `NTX`. This overwrites the respective scratch projection.
The code's reference time passed to the geometric boundary helper identifies
the visible pass only. The search receives a dated input stream with
uncertainty, no expected message, word onset or ordinal. Do not select
`decode-fixed` for the blind comparison.

The [controlled runs](pass/interruption/README.md) use
`(cd "$a/interruption" && bash build-controls.sh && ./controls)`.
The additional five-duration check used
`./controls --auto --case original315 --case cut290`.
The sample counts, limits, UTC offsets and decision details are in the
preserved logs. Replays need the actual unmodified signal and full timing
maps. A screenshot or a text transcription cannot replace those inputs.

## Recreate the three tracked desktop inputs

Continue in the same scratch directory. Each second represents 96,000
bytes of mono PCM16. The first 290 seconds use the independently
truncated projection for both interruption cases.

```sh
cd "$a"
g++ -std=c++20 -O2 af-cut/demod.cpp -l:libsamplerate.so.0 -o demod
(cd original-gui && ../demod ../replay/FW.iq)
(cd af-cut && ../demod ../interruption/FW.iq)
cp af-cut/receiver.s16 af-fade/receiver.s16
dd if=original-gui/receiver.s16 bs=96000 skip=305 status=none >>af-cut/receiver.s16
{
  dd if=original-gui/receiver.s16 bs=96000 skip=400 count=15 status=none
  dd if=original-gui/receiver.s16 bs=96000 skip=305 count=25 status=none
  dd if=original-gui/receiver.s16 bs=96000 skip=345 status=none
} >>af-fade/receiver.s16
for mode in af-cut af-fade original-gui
do
  grep sent.s16 "$mode/stream-files.sha256" | sed 's|sent.s16|receiver.s16|' | sha256sum -c -
done
g++ -std=c++20 -O2 listen/render.cpp -o render
./render replay/FW.iq tracked.wav
cmp tracked.wav ../ao73-live-20261231-1108/Fort-Worth-111155-UTC-tracked.wav
```

All three reconstructed inputs matched their **full** sent-stream hashes,
and the tracked WAV matched byte for byte. Separate `stream-check.log` files
compare the source and the flushed audio that actually reached each GUI.
The prefixes were 42,048,000 bytes intact, 36,067,200 bytes cut and 36,081,600
bytes faded. They need not equal the lengths of the complete input files.
Neither the tests nor the archive add zero-valued samples at a gap.

## Interpreting the desktop apparatus

Read the [manual procedure](pass/desktop-replay/README.md),
[interruption timing](pass/interruption/REPRODUCE.md) and
[moving-IF procedure](pass/tracked-radio/README.md) before investigating
the results. The historic launchers record isolated test conditions.
They contain the original machine's paths, display numbers and coordinates.
They are **not** commands to launch in a station session. Use an unused
private display and disposable home, no physical devices or network, and a
process-local Central Time replay clock. Adjust the paths in configuration
files to the scratch copy. Use the original `desktop-replay/pace.py` in
`original-gui` too. Only full 2,400-frame writes every 50 ms of recording
time qualify. The test PCM plugin used the ALSA development headers and
an overrun after 13,920,000 frames by default or 15,840,000 for the fade.
The [library hashes](pass/desktop-replay/inputs.sha256) identify the clock
dependency. System packages, private caches, device nodes, executable
builds and duplicate audio echoes are excluded.

For the radio fixture use the [Fort Worth site](pass/tracked-radio/2026-12-31-11_06.satpred)
alongside the two station prediction files in the trial's private
`data/datapump/satellites-predictions` directory. The original test device
presented a pseudo-terminal named ttyUSB99 with the synthetic serial
`IC-7100 12345678 A`, USB 10c4:ea60 device 12, and a sibling REPLAY card7,
USB 08bb:2901 device 13, PCM capture/playback 116:9 and 116:10. The
[adapter](pass/tracked-radio/rig.cpp) rejects PTT. The intact runs
share the [same feeder](pass/tracked-radio/feed.cpp). The interrupted
run uses its [cut feeder](pass/cut-gui/feed.cpp). The CI-V traces describe
test serial traffic only. The `dial.tsv` columns are host UTC and Hz.
The `mix.tsv` columns are source frame, selected Hz, host dial time and
replay UTC. Timing of acknowledgements can vary. Treat only the saved
comparisons within a given run as exact.

The apparatus preserves conditions for investigating the audio and moving-IF
misses. A new desktop session or a different system may produce different
decisions. The archive verification regenerated inputs and checked the
stored observations. It did not repeat the RF transmission or a live pass.
