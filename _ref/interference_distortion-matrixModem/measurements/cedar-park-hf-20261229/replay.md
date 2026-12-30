# Replay the 29 December 2026 HF recordings

Use the [field record](README.md) to choose a case. This procedure needs
only the checkout and the [native offline target](../../../../docs/building.md#matrix-hf-recording-checks).
No radio, network client, prior chat, external ZIP or transmitted
reference is needed. From the repository root with the development build
configured and libsndfile and double-precision FFTW available, run

```sh
field=_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229
(cd "$field" && sha256sum -c SHA256SUMS)
cmake --build build/dev --target test_matrix_hf_recordings
build/dev/test_matrix_hf_recordings --sections
build/dev/test_matrix_hf_recordings --sections-all
build/dev/test_matrix_hf_recordings --early
```

The [C++ replay](../../../../tests/test_matrix_hf_recordings.cpp) uses two
CPU workers, 8 ksample/s IQ and 800-sample pushes. A correct reception
requires one DATA word 1004 at ordinal zero, a later completion from
recorded quiet and no input gap. Wrong, duplicate or unclosed DATA fail
even on a file without a required delivery. The test permits a new valid
recovery on a previous miss. Compare individual rows as well as totals.

| Mode | Input | Checks | Completed | Failed |
|---|---|---:|---:|---:|
| `--sections` | B, B2, A2 in Virginia | 18 | 10 | 0 |
| `--sections-all` | All 15 recordings of A, B, B2, A2, including the above | 90 | 10 | 0 |
| `--early` | 20 recordings of the first seven transmissions | 40 | 6 | 0 |

These counts describe the archive integration run. The six early
completions are three recordings, each with filtering off and on.
The ten section completions are three recordings tested several ways.
The separate [28 December](../cedar-park-hf-20261228/replay.md) modes
retain their original data and scope, including `--all`.

## Window and search definitions

- **Sections.** Read 339 s starting 24 s into each recording, rounding
  start and length separately at the actual sample rate. Use the four-second
  opening region for all files. Keep ordinary interference suppression on.
  For each recording, compare the ±10.2 Hz search and two IC-7100/HF Best
  planned searches with explicit bounds 0 and 0.05 Hz/s. Each pair changes
  only the section spread declaration from 10 Hz (disables sections) to
  0.1 Hz (20 looks, 640 ms). The latter must deliver on each Virginia
  capture. The [planner](../../../../src/matrix/link_plan.cpp) uses a
  10,131,200 Hz shift, crystal baseband, 40 dBm and 170 dB as test inputs,
  giving ±10.2831 Hz and ±100 ppm. These values supply a search envelope,
  not measured transmit power, path loss or actual slew.
- **Keep the channel address.** Use the original audio-keyed profile to
  decode. Set RF shift and absolute carrier on a separate copy for planning.
  Changing the address of the receive schedule lost all six planned
  Virginia deliveries in an early replay. The same dial, spacing and
  duration alone are insufficient to reproduce the placements.
- **Early.** Use the [arrival hint](timing/arrivals.tsv) minus 1.7 s and
  read 39, 88, 172, 338, 338, 666 and 666 seconds in playback order. Test
  the zero-correction part of the historical coherent-symbol search with
  0.49 Hz radius, no spread, four-second opening region and suppression
  off and on. Disable newer sections in this comparison. Require guarded
  completion for third-or2, fourth-kk and live-or2. The field-day
  [initial trials](analysis/initial/phase.txt) and [lower-drive trials](analysis/deep/decisions.txt)
  also tried external corrections from −3 to +3 Hz by 0.5 Hz. The
  [short-look results](analysis/initial/replay.txt) used a different
  detector. A timing or frequency selected after inspecting the signal
  is a diagnostic and needs a separate label.
- **Profile.** Use `mid_15_31`, coded MFSK, compact 16-position SSB,
  1,550 Hz audio reference, blind limit one and the copies and looks in
  [runs.tsv](timing/runs.tsv). Each look lasts 32 ms. Each copy
  contains 32 DATA tones. The receiver does not know the winning word or
  an exact capture start. Keep the full recordings through the Morse
  suffix and post-message background. Do not pad a short capture.

For another checkout of the same data, pass `--archive PATH` before the
mode. The original extracted `B/va.be`, `B2/va.be`, `A2/va.be` layout
also works with `--archive PATH --sections`. It produced identical receiver
output to the Git FLACs. A shortened FLAC and a mismatched Virginia
frame count were both rejected.

## Samples and timing

[recordings.tsv](recordings.tsv) lists the actual sample rate, frame
count, original PCM byte order and original SHA-256. The FLACs are
lossless signed 16-bit mono with the nearest integer rate in the
header. Use **sample_Hz** in processing. No gain adjustment, trimming,
resampling or gap filling was applied for storage. For example, to check
one original PCM identity with the FLAC command-line tool, run

```sh
flac -dsc --force-raw-format --endian=big --sign=signed "$field/air/B-va.flac" | sha256sum
```

- `air/RUN-SITE.flac` corresponds to `RUN/SITE.be` in the field tables.
  Remote USB audio used big endian. [Timing records](timing/) supply
  host Unix milliseconds, reported rate, packet sequence, cumulative
  frames, receiver levels, dial and final gap and overload counters.
  The `ak` label denotes Amherst, **New Hampshire**. `or2` denotes
  W7PUA, `kk` denotes KK6PR and `rose` denotes a different Oregon site.
- Estimate arrival from the playback epoch minus the first packet's
  receipt epoch plus its cumulative frames divided by the measured rate.
  This retains network and receiver buffering uncertainty. The late-series
  [radio summary](analysis/paired/radio.csv) truncates times to milliseconds.
  The [station traces](meters/) retain higher resolution. Times and
  offsets are search hints, independent of the decoded payload.
- Local USB audio, IF and playback references used little endian at
  48 ksample/s. `local/RUN.flac` is the six-second pre-key listen.
  The `af` files are separate local surveys. The [IF guide](if/README.md)
  describes the four raw sweeps with embedded timing headers.
  Playback paths in [runs.tsv](timing/runs.tsv) are relative to this
  archive. The first three reuse byte-identical December 28 sources.
  The live, A and A2 playbacks match, as do B and B2. Check playback
  identity using the little-endian PCM hash, excluding any WAV header.

## Provenance and preservation

Source session **Test IC-7100 USB IF and FSK**, 29 December 2026,
reference `01a2c050-8fd7-79a3-bca4-a3cfbebb7314`. The independent
source packages were checked against their internal manifests before
import. Their SHA-256 identifiers are below.

| Source | Files checked | SHA-256 |
|---|---:|---|
| [Initial series](analysis/initial/recordings.csv) · `AB3PI-30m-20261229.zip` | 97 | `0ae532a6927dddc693868dce690e51b06f3005df3a8d0a45ee1524189f175f7c` |
| [Lower-drive series](analysis/deep/manifest.csv) · `AB3PI-deep-30m.zip` | 146 | `f8530900d13ec897167070ec042611cbdf1d44d38a4bd03601b82641a3b5e692` |
| [Final comparison](analysis/paired/trials.csv) · `AB3PI-30m-evidence.zip` | 181 | `dd65d7cbd0654eb284907a5a347cf37d9cf54047657712a3bc1a8a0cd530d6df` |

The [initial build fingerprints](analysis/initial/native-libraries.sha256)
and [lower-drive fingerprints](analysis/deep/native.sha256) agree on
the Matrix library. The [rehearsal](analysis/deep/recheck-air.txt)
revisited earlier samples before the final comparison. Local pre-key
audio for the first seven runs, the two local AF surveys and the last
four playback references came from the station working files. The
last four playback hashes match the final package's radio table.
The lower-drive package also included a copy of fourth's recordings.
Their hashes matched the initial series and they are stored once.

Preserve the full recordings as measurement data. A score table cannot
test a different timing grid, channel model, interferer filter or quiet
decision on the same fades. The archive keeps measured inputs, historical
results and methods. Selected text logs are grouped by original filename
and text uses LF. The [analysis notes](analysis/README.md) distinguish
retired experiments from runnable native tests. Executables, private
station control, duplicated ZIPs and temporary modem implementations
are excluded. Keep new replay results separate from original observations.
