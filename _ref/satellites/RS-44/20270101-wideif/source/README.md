# Original fixed-dial Loveland source

`build_raw.cpp` makes an ordinary GUI **Replay pass** input from the original
Loveland `LV-RS44-1.adpcm`, its packet cursor map and `LV.orbit`. The OpenWebRX
receiver stayed at 435.622 MHz USB and supplied 48 ksample/s mono audio. The
requested web filter was 90–23000 Hz.

The native decoder is the existing `tests/matrix_field_capture.hpp` ADPCM
reader. Each signed 16-bit sample is represented exactly as `sample / 32768`
in little-endian float. Sample rate, sample sequence and relative amplitudes
are preserved. The fixture contains no mixer, resampler, notch, expected text,
payload, address hint, fitted timing correction or fitted frequency correction.

Run from the repository root after restoring the original archive files.

```sh
mkdir -p local-evidence/wide-source
c++ -std=c++20 -O3 -Wall -Wextra -Wpedantic -Itests -Iinclude -Isrc \
  _ref/satellites/RS-44/20270101-wideif/source/build_raw.cpp \
  -o local-evidence/wide-source/build_raw
local-evidence/wide-source/build_raw \
  _ref/satellites/RS-44/20270101-0125/pass \
  local-evidence/wide-source/raw
```

An existing output directory is rejected. The output is a reproducible temporary
fixture for this reception investigation. Keep the original archive and this
builder. Remove the generated 167 MB float capture after the reception checks
that need it are resolved. Open its `capture.tsv` through the ordinary GUI's
Replay pass action. The manifest supplies the five historical public calendars
with 160, 80, 40, 20 and 10 looks. The application reconstructs its own admission
thresholds, address search and resource policy in `saved_public_pass`.

## Clock and frequency model

The packet map records receipt time, cumulative ADPCM bytes and fixed dial.
For every map entry the builder subtracts the duration represented by the
cumulative decoded samples from the receipt time. The first percentile of
these origins is 1798766474.8585835 UTC. Its 99th-minus-first-percentile spread
is 0.0939998627 s across 27403 packets. The generated capture uses this inferred
origin with `ingress_estimate` metadata. The uncertainty column carries that
observed spread. Absolute network, server and audio latency remain unmeasured,
so this spread alone is insufficient to certify absolute UTC accuracy.

The builder applies zero assumed packet latency and zero fitted timing shift.
The archived GUI feeder had assumed 170 ms latency. The later known-pattern
analysis additionally fitted a 125 ms shift. Neither value configures this
fixture.

`LV.orbit` column three is the predicted RS-44 DATA RF reference after the
station's normal −2600 Hz correction. That correction is already in the table.
For each block, the capture metadata declares
`offset_hz = column_three − 435622000 − 12000`. Its slew is the derivative of
the table's piecewise-linear interpolation. The raw audio remains unchanged.
There is no receiver-specific −320 Hz residual correction. The coarse IF band
is ±3000 Hz with zero prior and 1000 Hz grid half-span.

The default excerpt runs from 1798766980 to just before 1798767850 UTC. Its
41759999 samples include the whole recorded DATA interval and the historical
GUI pass boundary 1798767847.3055358 UTC. The latter is copied from the archived
capture metadata. It does not assert scored quiet-slot completion. The native
`saved_public_pass` and `CaptureReplay::read` format check accepted all five
calendars, 17401 blocks, 41759999 finite samples and one end marker.

## Fixed hardware dial geometry

The same tool independently audits any supplied UTC interval.

```sh
local-evidence/wide-source/build_raw --geometry \
  _ref/satellites/RS-44/20270101-0125/pass \
  1798767108.096 1798767599.616 3000
```

The historical 491.52 s DATA interval has predicted RF extrema
435625241.021837 and 435635355.967968 Hz. Thus a fixed physical dial must admit
a 10114.946131 Hz center excursion. On the original web receiver this places
the modeled center between 3241.021837 and 13355.967968 Hz USB audio.

For a conditional IC-7100 calculation the audit uses a 3500–18800 Hz useful
IF interval, 1000 Hz waveform half-span and 500 Hz guard on each side. These
engineering shoulders come from the archived HF sweep and do not qualify
the UHF radio response. Under those assumptions the whole interval can admit
at most ±1092.526935 Hz center uncertainty. The full ±3000 Hz search requires
19114.946131 Hz of captured spectrum, exceeding the assumed 15300 Hz interval.
Its fixed-dial bounds have no overlap.

Using ±320 Hz yields a feasible fixed-dial interval of 435618375.967968 to
435619921.021837 Hz. This is a retrospective geometry calculation using the
measured residual magnitude. It supplies no general satellite error bound.
The raw web recording demonstrates a wider analog capture than these assumed
IC-7100 shoulders. Software recovery from it cannot alone qualify a stationary
IC-7100 dial through the whole word with the full ±3000 Hz uncertainty.

`raw-provenance.txt`, `geometry-3000.txt`, `geometry-320.txt` and
`source-sha256.txt` retain the reproduced values and input/output identities.
This source preparation and format validation make no DATA recovery claim.

## Comparison using the held IC-7100 dial model

Use a separate output directory for this controlled change to the input.

```sh
local-evidence/wide-source/build_raw --held-if \
  _ref/satellites/RS-44/20270101-0125/pass local-evidence/wide-source/held
build/dev/test_matrix_capture_replay --rs44 local-evidence/wide-source/held 0 0 0 word
```

This mode uses the same clock, source and RF center. It calls the
[GUI placement code](../../../../../src/gui/matrix/satellite_if_plan.hpp)
every 50 ms or at the next orbit knot, with a constant ±3000 Hz uncertainty.
It assumes instantaneous successful retuning. A centered 257-tap Hann-windowed
complex FIR selects positive frequencies in the intersection of the requested
web USB window and modeled 3500–18800 Hz IF window. A phase-continuous
oscillator translates this analytic signal to the new dial's real 12 kHz IF.
This is a front-end model. It cannot restore signal missing from the original
recording or reproduce actual AGC, switching transients, frequency reference
errors or filter shape. The usable edge assumption comes from the
[Cedar Park HF measurements](../../../../interference_distortion-matrixModem/measurements/cedar-park-hf-20261228/README.md).

For this excerpt starting 128.096 s before DATA, the first dial was
435637061 Hz and the next two were 435630861 and 435624661 Hz. Both changes
were during DATA. Starting exactly at DATA would instead require only two
placements. The timing of each step depends on when listening began and on
the uncertainty. The [dated output](held-provenance.txt) records the actual
placement calls. The ordinary converter removes the modeled Doppler and
dial changes. It still has to find the unknown residual carrier.
