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
  src/search_fft.cpp \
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

Using ±320 Hz yields a feasible fixed-dial interval of 435630375.967968 to
435631921.021837 Hz. This is a retrospective geometry calculation using the
measured residual magnitude. It supplies no general satellite error bound.
The raw web recording demonstrates a wider analog capture than these assumed
IC-7100 shoulders. Software recovery from it cannot alone qualify a stationary
IC-7100 dial through the whole word with the full ±3000 Hz uncertainty.

`raw-provenance.txt`, `geometry-3000.txt`, `geometry-320.txt` and
`source-sha256.txt` retain the reproduced values and input/output identities.
This source preparation and format validation make no DATA recovery claim.

The physical-dial calculation includes the 12000 Hz IF center. An earlier
version omitted this constant from both dial bounds. The interval width and
feasibility result were unchanged, but its absolute dial values were 12 kHz
too low. The corrected ±320 Hz lower dial places the guarded IF extrema at
5045.053869 and 18800 Hz. Its upper dial places them at 3500 and
17254.946131 Hz. Both fit the assumed interval. At ±3000 Hz, satisfying the
upper limit puts the lower edge at −314.946131 Hz. Satisfying the lower limit
puts the upper edge at 22614.946131 Hz. This verifies the lack of a common dial.

## Comparison using the held IC-7100 dial model

Use a separate output directory for this controlled change to the input.

```sh
local-evidence/wide-source/build_raw --held-if \
  _ref/satellites/RS-44/20270101-0125/pass local-evidence/wide-source/held
build/dev/test_matrix_capture_replay --rs44 local-evidence/wide-source/held 0 0 0 word
```

This mode preserves the placement arithmetic used in the original
2027-01-01 experiment as a historical fixture. Its local snapshot selects
the whole search and 1000 Hz grid within the modeled 3500–18800 Hz shoulders,
using a 500 Hz edge guard and ±3000 Hz uncertainty. The formula is retained
in `build_raw.cpp` so this research capture remains reproducible while the
live GUI planner evolves. It assumes instantaneous successful retuning.
A centered 257-tap Hann-windowed complex FIR selects positive frequencies in
the intersection of the requested web USB window and modeled IF window. A
phase-continuous oscillator translates this analytic signal to the dial's
real 12 kHz IF.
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

## Comparison using Doppler-tracked downlink tuning

The `--tracking-if` mode follows the predicted RS-44 downlink with the same
production `MatrixIfPlan::tune` method used by the GUI. Its plan has a
±3000 Hz center search, 1000 Hz grid half-span and zero additional center
prior. It asks for whole-Hz radio dial values and records the continuous
predicted model separately from the radio's rounded dial.

The recorded 435.622 MHz USB stream is translated to the IC-7100's 12 kHz
IF by the prediction-following LO. Every simulated 50 ms setting update
and 1 Hz orbit knot starts a dated mixer segment. The five public receiver
calendars retain the same UTC, waveform and error-search metadata. No
receiver-specific trim or signal-selected dial correction is supplied.

The input real audio first passes through a centered 257-tap analytic USB
filter covering 90–23000 Hz. This suppresses the negative-frequency image
before mixing. The phase-continuous mixer then translates the predicted
satellite downlink to baseband. An actual residual remains as an offset
from DC. A centered 4097-tap complex FIR applies the measured IF response
to that offset. Finally a four-state oscillator remodulates it to the real
12 kHz IC-7100 IF. The measured filter is designed once in the radio's
translated IF coordinates, so it stays fixed as the dial follows Doppler.
The construction assumes instantaneous acknowledgements and no physical
retune transient. The RF source, analytic input, filter, translation and
timestamps are generated before the ordinary GUI receiver sees the saved
pass.

```sh
original=_ref/satellites/RS-44/20270101-0125/pass
response=_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/IF-response.csv
local-evidence/wide-source/build_raw --check-tracking-if "$response" "$original" \
  > local-evidence/wide-source/tracked-tones.txt
local-evidence/wide-source/build_raw --tracking-if "$response" 0 \
  "$original" local-evidence/wide-source/tracked
local-evidence/wide-source/build_raw --tracking-if "$response" 2500 \
  "$original" local-evidence/wide-source/tracked-plus2500
local-evidence/wide-source/build_raw --tracking-if "$response" -2500 \
  "$original" local-evidence/wide-source/tracked-minus2500
build/dev/test_matrix_gui_replay --recorded \
  local-evidence/wide-source/tracked/capture.tsv
```

The measured filter and 50 ms translation model are a discrete-time
reconstruction. They approximate the actual controller polling and serial
acknowledgement cadence. A physical VFO can respond between these updates.
Synthetic tones at the beginning, middle and end of the capture check
response gain and RF image rejection through the same analytic, mixing,
filtering and remodulation path before the saved audio is written.
This path preserves the old held-dial experiment above as a separately
reproducible historical case.

The signed RF-reference shifts displace the captured signal, noise and
interference relative to the same predicted whole-Hz dial plan. The plan is
unchanged, and no shift or residual hint is added to receiver metadata. The
builder represents this constant displacement in its phase-continuous mixer
before the measured IF response. The source and its original predicted RF
metadata remain unchanged. The GUI must recover the remaining frequency
error itself. Zero, ±2500 and ±3000 Hz have byte-identical capture maps and
session manifests. The [40 synthetic tone measurements](tracked-tones.txt)
at the beginning, middle and end matched the measured gain within 0.0041 dB.
Across the 18 in-band image checks the mirror was at least 62.8 dB below
the wanted tone in finite-window correlations. These checks validate the
modeled conversion. The radio's actual UHF filter and retune transients
remain unmeasured. The 167 MB projections are temporary. Their
[hashes and reproduction details](tracked-provenance.txt) are retained.

## Comparison using the measured relative IF response

The later [29 December IF measurements](../../../../interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/README.md)
provide a measured magnitude profile from five randomized sweeps at each of
5 and 10 MHz. `--measured-if` uses the 2041 `combined_dB` values on the
−10200 to +10200 Hz offset grid. It linearly interpolates dB and converts the
result to voltage gain with `10^(dB/20)`. The response is relative to the
measured center, with a peak about 1.6 dB above it. It is not renormalized.

```sh
response=_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/IF-response.csv
original=_ref/satellites/RS-44/20270101-0125/pass
local-evidence/wide-source/build_raw --measured-if "$response" 0 \
  "$original" local-evidence/wide-source/measured
local-evidence/wide-source/build_raw --measured-if "$response" -2500 \
  "$original" local-evidence/wide-source/measured-minus2500
local-evidence/wide-source/build_raw --measured-if "$response" 2500 \
  "$original" local-evidence/wide-source/measured-plus2500
```

Omitting the optional RF shift selects zero. All three captures have exactly
the same timing metadata, trajectory, three physical dial placements, IF
search band, public calendars and sample count as the held comparison. The
RF shift changes the incoming signal and all recorded noise and interference
before evaluating the gain at their shifted physical IF frequencies. The
receiver is given its original predicted tuning metadata.

For an original positive USB frequency `f`, the modeled physical IF frequency
is `f + 435622000 + 12000 − held_dial + RF_shift`. The ideal analytic transfer
is twice the measured voltage magnitude at that IF offset. Frequencies
outside the original requested 90–23000 Hz web band, or outside the measured
IF response support, have zero ideal gain. The output is the real part after
phase-continuous frequency translation.

The model implements this transfer with a centered, 4097-tap Hann-windowed
complex FIR. A 32768-point native inverse FFT designs its taps. Native FP32
16384-point FFT convolution produces 12288 valid samples at a time, using
the original recording's real samples as context on both sides. It introduces
no group-delay change to the capture timestamps. Finite FIR transitions
approximate the ideal band edges. Each fixture's `realized-response.csv`
records its actual tap response at 18 representative IF offsets for every
placement, marking offsets absent from the original web band.

The unshifted predicted center covers 8000.274642–14199.881910 Hz. A −2500 Hz
shift puts it at 5500.274642–11699.881910 Hz. A +2500 Hz shift puts it at
10500.274642–16699.881910 Hz. These are predicted centers with the deliberate
added error. The original recording's own residual is retained. Applying the
1000 Hz grid half-span gives shifted nominal tone envelopes of
4500.274642–12699.881910 and 9500.274642–17699.881910 Hz respectively.

### Realized-response check

```sh
local-evidence/wide-source/build_raw --check-measured-if \
  "$response" "$original" local-evidence/wide-source/response-sanity.csv
```

This check sends public synthetic tones through the same FFT convolution,
FIR, frequency translation and real output method as the recording branch.
It checks the three placements and all three shifts at every representative
offset available in the web band. The 126 tone checks passed. The largest
absolute difference between the CSV target and the realized FIR magnitude
was 0.005511 dB. The largest difference between the actual FP32 convolution
output and the tap response was 0.000133 dB. The latter check rejects a
disagreement over 0.01 dB. The synthetic input has no payload or address.

All three manifests and capture maps match the held comparison byte for byte.
The capture reader accepted each five-calendar, 41759999-sample output with
one end marker. `measured-provenance.txt`, the two shifted provenance files,
`response-sanity.csv` and `measured-response-{minus2500,zero,plus2500}.csv`
preserve the numerical checks and realized responses. Source hashes include
the measured CSV and all generated capture members.

### Applicability

The magnitude data describe this radio's HF FM FIL1 USB IF path. Their use at
435 MHz is a conditional front-end model. No measured UHF response, phase,
group delay, AGC behavior, retune transient or local receiver noise is supplied.
The model assumes instantaneous successful placement changes and zero filter
phase. It colors the remote recording's existing noise and interference along
with the signal. It adds no IC-7100 noise floor and cannot establish an absolute
receiver sensitivity or convert passband attenuation directly into an equal
SNR penalty. It cannot restore RF content absent from the original web audio.
Receiver DATA outcomes are recorded separately from this front-end check.
