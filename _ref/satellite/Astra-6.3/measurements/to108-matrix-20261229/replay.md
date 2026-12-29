# Replay the 29 December 2026 TO-108 pass

The [field report](README.md) describes the experiment, the uncertain
LOW completion and why no apparent return established a relay. This
dataset keeps the complete receiver output, including interference before
and after the pass. Everything below runs offline. The original signals
are demodulated USB audio and display spectra. There was no local RF
recording or wideband complex RF capture.

## Restore and check the recordings

Use Bash from the repository root, Python 3.10 or later and GNU coreutils.
Allow 700 MB for restored data and more space for build and projection
outputs. The restore requires a **new** destination. Keep the same shell
for later examples. If necessary, place the scratch directory on a disk
with more space by setting `TMPDIR` before running `mktemp`.

```bash
set -eu
base="$PWD/_ref/satellite/Astra-6.3"
run="$base/measurements/to108-matrix-20261229"
tools="$base/calculations/to108-20261229"
work=$(mktemp -d)
data="$work/data"
(cd "$run" && sha256sum -c --quiet SHA256SUMS)
python3 "$tools/restore.py" "$data"
(cd "$data" && sha256sum -c --quiet captures.sha256)
python3 "$tools/audit.py" "$data" > "$work/audit.tsv"
cmp "$work/audit.tsv" "$run/capture-audit.tsv"
python3 "$tools/pool.py" > "$work/pooled.txt"
cmp "$work/pooled.txt" "$run/pooled.txt"
```

[SHA256SUMS](SHA256SUMS) checks the stored measurements. The
[inventory](inventory.tsv) records 131 original inputs totaling 661,466,399
bytes in the restored layout, including all 80 [original field hashes](captures.sha256).
Concatenation follows the listed order. The four large PCM streams are
split on sample boundaries and the main FW waterfall on a 2,053-byte
frame boundary. No resampling or lossy conversion is involved. The two
Matrix raw files come from the WAV data chunk. No external object store,
previous working directory or receiver connection is needed.

The [packet audit](../../calculations/to108-20261229/audit.py) verifies
the audio and available display cursors, file sizes and ADPCM headers,
including the four preliminary recordings. Its table reproduces the seven
main streams. The [pool calculation](../../calculations/to108-20261229/pool.py)
reads archived scores, so it can check ranking logic without rerunning DSP.

## Choose a signal and a control

| Question | Inputs and limitations |
|---|---|
| Where should the Matrix word appear? | [reference.tsv](reference.tsv) has 1,760 headerless rows of start relative to 1798517373.440 UTC, duration in seconds and expected inverted spacecraft downlink frequency in Hz. [plan.txt](plan.txt) identifies the address, RF bounds and calendar. [data-live.log](data-live.log) records actual dial acknowledgments, raw meters, drain and return to receive. |
| Which probes actually played? | Use [grid-execution.tsv](station/grid-execution.tsv) and [station-live.log](station-live.log). A dash means no such event. Slots 14–20 have hypothetical test frequencies for matched silence. Slot 28 was skipped after the dial check. Slot 35 is Morse. PCM begin and drain are host times. The [timeline](timeline.tsv) includes HIGH and CENTER, which never ran, and omits the later SHIFT test in [late-live.log](late-live.log). |
| What did the software prepare? | [Matrix WAV](station/matrix-tx-reference.wav) has 2,894,560 mono signed 16-bit little-endian samples at 48 kHz. The first 2,703,360 samples are DATA. A 200 ms gap precedes the ID. [The rest of the bank](station/bank/) includes unused entries. The [reconstructed SHIFT pair](station/SHIFT-reconstructed.s16) uses the same raw format. SHIFT was generated in memory and has no original sample file for comparison. |
| Where was the downlink expected? | [The full element snapshot](orbits/AMSAT-GP.kvn), [site assumptions](orbits/sites.tsv), one-second [tracks](orbits/) and [geometry](geometry.txt) fix the historic prediction. Site elevations above sea level are approximate. Use the receiver's own range rate. [tracking.tsv](station/tracking.tsv) is a calculation. Use command logs for actual dial changes. |
| Does a candidate resemble interference? | Compare the same frequency at ±205 s for DATA, the matched silent frame for the grid, and the late pair at ±90 s. Inspect [the stationary line](analysis/NM-full-line.txt), [competing bursts](NM-events.txt) and [ground controls](ground-controls.tsv). Separate channels at FW share hardware. |
| Can a detector handle weak or intermittent signals? | [Native decisions](native.txt), [synthetic and injected controls](controls.txt) and the independent [AO-73 control](ao73-check.tsv) cover distinct tests. The injected levels and receiver meters have no absolute RF calibration. |

For a new implementation, log the submitted sample count, drain result,
PCM state, PTT transitions and release separately. LOW's worker returned
−125 after accepting all samples. The later worker accepted a successful
drain or the ALSA SETUP state, and retried a pending drain on EAGAIN.
The earlier state was never logged. Treat its completion as unknown.
The [unkeyed checks](station/unkeyed-grid.log) and [actual dial checks](station-live.log)
show why the survey used a 550 ms guard and skipped late slots.

The later pair stepped from 435.295000 to 435.295375 MHz, starting at
1798517680.000 UTC. Its second hold began 4.93 s later. The two holds,
pause, gap and ID totaled 684,640 frames. The [reconstruction](../../calculations/to108-20261229/marker.cpp)
also generates LOW, which matched the original bank byte for byte in the
historical build. [These digests](station/reconstructed.sha256) identify
that reconstruction. No digital reference establishes the transmitted RF
level, modulation fidelity or the exact time the antenna radiated it.

## Read the receiver files

[The captures](captures/) use a site and channel prefix. Main channels
are `FW-wide-1`, `NM-wide-1` and `NTX-wide-1`. Extensions are `FW-bottom-1`,
`FW-low-1`, `FW-high-1` and `NM-beacon-1`. The top FW extension stopped
before SHIFT. Use [the audit](capture-audit.tsv) to check each interval.
[Pre-pass checks](captures/checks/) include two short sessions each at FW
and NM near 02:58 and 03:10 UTC, startup logs, spectrum and noise tables,
and unsuccessful receiver checks. They concern remote 145 MHz reception.
They cannot describe local 435 MHz occupancy.

- The original OpenWebRX binary message type byte was removed from each
  payload. Audio is 48 kHz mono. FW uses signed 16-bit little-endian PCM.
  NM and NTX use OpenWebRX IMA ADPCM with eight-byte SYNC headers and
  1,001 encoded bytes per full block, low nibble first. Retain the partial
  last block. The [field reader](../../calculations/to108-20261229/offline/source/audio.hpp)
  reloads the predictor and index and carries its preceding step size
  across headers. This detail matters for comparison with the field run.
- Each `.packets.tsv` has host arrival in Unix milliseconds, cumulative
  bytes **after** that payload and latest commanded dial in Hz. Packet
  boundaries need not coincide with codec blocks. The `.smeter.tsv`
  values come from the server. Main `.fft` files are display data with
  separate `.frames.tsv` cursor, center, sample rate, size and codec fields.
  The four audio-only extensions intentionally have zero-byte FFT files
  and header-only frame tables.
- Each `.monitor` records the requested passband, endpoint, server settings,
  commands and events. The client used USB with a 90–23,000 Hz passband
  and squelch setting −150. It rounded host Unix time plus 0.42 s to an
  orbit second, rounded the Doppler-shifted reference to Hz, and updated
  the dial for changes of at least 12 Hz. A server command can precede
  its effect on the audio.
- The [projection](projection.txt) estimates the audio epoch from the first
  percentile of arrival minus sample duration, with assumed transport
  delays of 100 ms at FW and 170 ms elsewhere. It allows 115 ms for
  receiver tuning. Do not insert silence at packet delivery gaps or treat
  the host timestamps as sample-accurate RF clocks. Preserve real audio
  through at least 04:15:11.360 for the five possible quiet slots. The
  ID and later marker overlap that interval.

## Run a new search

Build the [offline tools](../../calculations/to108-20261229/offline/README.md)
with C++20 and FFTW3f. The smoke test builds its own binaries and runs
synthetic tests and selected real-capture checks. Run the following after
the restore commands.

```bash
bash "$tools/offline/smoke.sh" "$data" "$work/check"
bin="$work/check/bin"
"$bin/project" "$data" FW 1798517365.44 650 "$work/FW" 0
"$bin/grid-search" "$data" FW "$data/timeline.tsv" "$data/station-live.log" > "$work/grid.tsv"
(cd "$data" && TO108_TX_LEAD=.09 "$bin/partial" FW-wide-1 1798517373.44 reference.tsv "$work/fw") > "$work/fw.top"
```

The projection produces `FW-0.cf32`, 650 s of 8 kHz complex float samples.
Use the [native Matrix replay and waveform guide](../../calculations/to108-20261229/matrix/README.md)
for the historical modem build, field replay, marker reconstruction and
synthetic trials. The rebuilt native decoder reproduced the original 650 s FW log exactly,
with zero decisions and zero input gaps. The separate synthetic 2 s in 7 s
test produced DATA word 1004 and physical completion.
A short 115 s acquisition trial cannot demonstrate physical completion.

[The archived search scores](analysis/scores.tsv.gz) contain 283,608
rows across both frequency senses, full words and 128-, 64- and 32-tone
fragments. Each row preserves the best score, start and lag for one offset
and length. They do not contain every lag trial. Offsets are in Hz from
145.925 MHz. Time columns are in seconds. `control_s` shifts the DATA epoch.
`epoch_s` records the estimated audio origin **at analysis time**. Early
analyses used the stream accumulated so far, so the percentile can shift
slightly on final files. FFT and compiler choices can change the final
decimal of a score.

- `search` uses the nominal model on the three main and two adjacent FW
  channels. Leave `TO108_TX_LEAD` unset. Use −20500 and +20500 as the
  optional center offsets for FW-low and FW-high.
- `corrected` adds the logged dials at three sites and assumes a 90 ms
  advance from the station acknowledgment to the RF tuning change.
  This delay is a hypothesis. The example above ranks +234.375 Hz first
  for the FW inverting full word. Keep the shifted 32-symbol reference
  distribution aligned to the tested bin in both senses. Mirroring this
  asymmetric alphabet moves the offset grid origin by −62.5 Hz.
- `timing-wide` uses the nominal model on NM with ±8 s lag. Build the
  optional wider executable described in the diagnostic guide and leave
  `TO108_TX_LEAD` unset.

For the selected +10,086.5 Hz neighborhood, the corrected mean is 3.2907
and 400 of 1,307 overlapping neighborhoods score at least as highly.
Compare [individual survey fits](analysis/grid/), [beacon windows](analysis/two-site-coincidence.tsv)
and [145.917–145.919 MHz windows](analysis/145917-919-coincidence.tsv)
before attributing any peak to a satellite. Selection after searching
frequencies, lags and time spans prevents reading these counts as a
false-alarm probability.

## Check the same detector on a known relay

The earlier [AO-73 measurement](../ao73-power-sweep-20261228/README.md)
has the original NM audio and packet table. This independent 96-tone case
uses its own dial and epoch. Its first match was +1,625 Hz, lag −0.109 s.

```bash
ao="$base/measurements/ao73-power-sweep-20261228/captures"
cp "$ao/NM-wide-1.adpcm" "$work/NM-wide-1.adpcm"
gzip -dc "$ao/NM-wide-1.packets.tsv.gz" > "$work/NM-wide-1.packets.tsv"
"$bin/fragments" "$work/NM-wide-1" 145948000 1798496535.552 "$run/analysis/ao73-positive.tsv" > "$work/ao73.tsv"
head -n 2 "$work/ao73.tsv"
```

The control tests the analysis path on a known recording. It cannot
determine whether TO-108 heard the station or was forwarding at the time.
