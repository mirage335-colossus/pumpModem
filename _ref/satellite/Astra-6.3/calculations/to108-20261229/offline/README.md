# TO-108 offline diagnostics

This directory contains standalone C++/FFTW analysis tools from the
2026-12-29 TO-108 pass investigation. They run on saved files without a radio
or network connection.

## Restore and build

Use the parent `restore.py` to create a fresh capture directory from the
preserved evidence bundle. Pass that directory explicitly. The log-based partial search below also needs
the restored directory as its working directory. From the repository root, run

```sh
python3 _ref/satellite/Astra-6.3/calculations/to108-20261229/restore.py /tmp/to108-capture
_ref/satellite/Astra-6.3/calculations/to108-20261229/offline/build.sh /tmp/to108-bin
_ref/satellite/Astra-6.3/calculations/to108-20261229/offline/smoke.sh /tmp/to108-capture /tmp/to108-smoke
```

Use a C++20 compiler, Python 3 for the plotting helper, and the FFTW3f
runtime (`libfftw3f.so.3`). Set `CXX` to select the compiler. Build products and
smoke outputs are written only below the requested output directory. The
smoke's self-test uses a short temporary log under the OS temporary directory.
The check leaves the original inputs unchanged.

## Diagnostic entry points

Absolute times are Unix seconds. Frequencies and offsets are in Hz.
For the log-based partial search, change into the restored directory
so the program can read the orbit tracks and tuning logs. The 90 ms
advance from the acknowledgment is an assumption. This example uses
the actual DATA opening and log model.

```sh
(cd /path/to/to108-capture && TO108_TX_LEAD=.09 /path/to/bin/partial \
  FW-wide-1 1798517373.44 reference.tsv /path/to/output/partial)
```

The search's default lag window is ±1 s. An optional ±8 s binary can be built
separately.

```sh
c++ -std=c++20 -O3 -DNDEBUG -DLAG_SECONDS=8 \
  /path/to/offline/source/partial.cpp -l:libfftw3f.so.3 \
  -o /path/to/bin/partial-8s
```

For the archived NM timing study, use the bare prefix `NM-wide-1` and
leave `TO108_TX_LEAD` unset.

- `project CAPTURE_DIR SITE START_UTC DURATION_S PREFIX OFFSET_HZ...` (at least one integer offset) projects
  selected recorded intervals into corrected narrowband complex files for the
  separate Matrix Modem implementation. This is an analysis input generator,
  not a modem decoder or radio path.
- `partial CAPTURE_PREFIX DATA_UTC REFERENCE.tsv OUTPUT_PREFIX [CENTER_OFFSET_HZ]`
  scores partial public Matrix tone fragments with the supplied reference and
  existing receiver dial model. The center offset supports 0 and ±20.5 kHz.
- `fragments CAPTURE_PREFIX NOMINAL_USB_DIAL_HZ DATA_UTC REFERENCE.tsv` and
  `fragments-synth PREFIX [REFERENCE.tsv [off]]` detect fragments and produce a
  deterministic synthetic positive/negative diagnostic capture.
- `grid-search CAPTURE_DIR SITE timeline.tsv [station-live.log|-]` searches
  active versus blank GRID controls over inverting/non-inverting translation
  models. Its `--self-test timeline.tsv` path uses a synthetic signal and checks
  station-log skip handling.
- `markers CAPTURE_DIR SITE [TIME_SHIFT_S [INJECT_HZ]]` and
  `shifted CAPTURE_DIR SITE [TIME_SHIFT_S [INJECT_HZ]]` perform the saved short
  marker and shifted-probe searches. `SITE` is `FW`, `NM`, or `NTX`; pass timing
  and expected candidate channels are embedded in these diagnostics.
- `drift CAPTURE_DIR SITE REFERENCE.tsv DATA_UTC` tests translation, timing,
  and linear drift hypotheses. `drift-synth DIR positive|negative DATA_UTC
  SHIFT_HZ SLOPE_HZ_S REFERENCE.tsv` creates controlled test inputs.
- `beacon-search CAPTURE_DIR OUTPUT_DIR [--sweep] [--secondary]` examines
  continuous beacon-like evidence. `beacon-rank-sweep PEAKS.tsv [TOLERANCE_HZ
  [MINIMUM_FRAMES]]` ranks candidate lines in a prior peak table.
- `cw-check CAPTURE_DIR SITE [inject]` checks the expected keyed pattern and
  lag/shift hypotheses; `inject` enables its synthetic in-memory signal check.
- `lowcheck CAPTURE_DIR` and `timing-line CAPTURE_DIR NM|FW|NTX LINE_RF_HZ`
  inspect narrowband lines and scheduled timing.
- `waterfall-analyze SITE DATA.fft DATA.frames.tsv OUTPUT.tsv` creates the
  broad waterfall summary. `waterfall-rank FW.tsv FW.orbit.tsv NM.tsv
  NM.orbit.tsv OUTPUT.tsv` compares ranked summaries.
- `spectrum CAPTURE_DIR SITE BEGIN_UTC END_UTC > OUTPUT.tsv` emits a broad
  frequency-time CSV-like table. `view/plot.py` renders that table using Python.

## Evidence and interpretation

Inputs are the restored `*.s16`, `*.adpcm`, packet metadata, monitor logs,
`timeline.tsv`, `station-live.log`, `reference.tsv`, orbit records, and the
other named pass research inputs. The capture loader is a small extraction of
the field ADPCM reader: it preserves the observed SYNC predictor/index reset and
step-size behavior and is not a general OpenWebRX decoder. Its provenance is
recorded in `source/audio.hpp`.

The fixed pass schedule, RF/reference constants, dial model, candidate ranges,
and the scoring methods are purpose-built diagnostics from this investigation.
Scores are search contrasts or correlations, not calibrated probabilities of
successful communication. Strong stationary lines can dominate searches;
active-vs-blank comparisons and alternative translation senses are included to
help distinguish that case. Grid, fragments, marker, shifted, drift, beacon,
waterfall and keyed-pattern outputs answer different questions and must not be
collapsed into a single detection claim. See the [native modem replay](../matrix/README.md) and
[pooled analysis](../../../measurements/to108-matrix-20261229/replay.md).

The C++ sources preserve calculations and alternatives that were used to
interpret this pass. They are not part of the live modem implementation. No
executable or generated output is checked into this directory.
