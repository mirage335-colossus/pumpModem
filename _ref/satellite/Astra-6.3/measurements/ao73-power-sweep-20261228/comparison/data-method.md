# Measuring the returned 3.072 s Matrix word

The [evening Alamogordo estimates](data-snr.csv) and [earlier Highland
estimates](data-ny-snr.csv) use the FSK DATA alone, before the Morse ID.
The quantity measured is excess power in a moving 100 Hz band, relative
to the estimated local noise and interference in the same bandwidth.
Compare changes within each receiver and pass. The two stations use
different antennas, front ends, filters and propagation paths.

| DATA start UTC on Dec 28 | Site | Nominal W | FSK SNR, dB | Other flanks, dB | Start 4 ms early / late, dB | Native result |
|---|---|---:|---:|---:|---:|---|
| 10:08:15.360 | NY | 35 | 8.18 | 7.40 | 8.08 / 8.12 | DATA, recording ended early |
| 10:10:09.024 | NY | 35 | 7.00 | 6.84 | 6.82 / 5.88 | COMPLETE |
| 22:22:15.552 | NM | 35 | 15.14 | 13.82 | 15.03 / 15.03 | COMPLETE |
| 22:22:55.488 | NM | 17.5 | 12.66 | 11.76 | 12.77 / 11.24 | COMPLETE |
| 22:23:47.712 | NM | 8.75 | 4.87 | 4.88 | 4.91 / 5.42 | COMPLETE |
| 22:25:13.728 | NM | 35 | 1.94 | 1.42 | 1.71 / −0.02 | no DATA |

All four Alamogordo openings had a previously matched word and −8 dB PCM
gain in the [event table](../analysis/margin-live-events.csv). The late
35 W example stays in the set despite failing native delivery. The other three
evening attempts lacked a trusted alignment. Assigning them zero dB or
using their strongest noise peaks as returns would distort the comparison.
The [morning pair](../../ao73-matrix-20261228/README.md) samples two
geometries at one power. It gives no additional power steps.

## Inputs and timing

The [C++ estimator](data-snr.cpp) uses the native
[field reader](../../../../../../tests/matrix_field_capture.hpp) on the
original demodulated USB samples, before the receiver's 8 kHz projection.
Subtract the recorded clock correction from scheduled UTC to locate DATA
in sample time. Leave the timestamps for tuning and orbit interpolation
unchanged. Each dial change is assumed effective after 115 ms. Both
receivers use a separate recorded model of downlink frequency.

* For [Alamogordo at 48 kHz](../captures/NM-wide-1.adpcm) use each
  capture prefix's first-sample UTC printed to 0.1 ms in its native log
  ([35 W](../analysis/margin-live-1798496535.552-NM-1622.native.log),
  [17.5 W](../analysis/margin-live-1798496575.488-NM-1559.native.log),
  [8.75 W](../analysis/margin-live-1798496627.712-NM-1481.native.log),
  [late 35 W](../analysis/margin-live-1798496713.728-NM-1396.native.log)).
  Follow the [evening replay](../replay.md) for [dial commands](../captures/NM-wide.monitor)
  and [range rates](../orbits/NM.orbit.tsv). With the event table's
  residual and clock correction fixed, the target RF in Hz is
  `(145958000 + residual) × (1 − range_rate_km_s / 299792.458) + tone_offset`.
* For [Highland at 12 kHz](../../ao73-matrix-20261228/captures/) use the
  separate `blind1` and `blind2` byte counts and first-sample UTC in the
  [prefix table](../../ao73-matrix-20261228/analysis/prefixes.tsv).
  Use the [morning replay](../../ao73-matrix-20261228/replay.md) dial files,
  a +80 ms clock correction and the [recorded winning word-1004 bins](../../ao73-matrix-20261228/analysis/ranking.tsv)
  from test-NY and verify-NY. The target RF is the second column of the
  [interpolated NY track](../../ao73-matrix-20261228/orbits/NY.tsv)
  plus 1,931.250 or 2,446.875 Hz respectively, plus the tone offset.

## Estimator

1. Regenerate the native public amateur UTC schedule, FEC0, for word 1004
   on AO-73's 435.142 MHz plan. For each 32 ms tone, round the start of its
   central 28 ms to the nearest sample. Mix that portion to zero following
   the dial and predicted RF. Apply a Hann window to reduce leakage from
   transitions. Shortening the window trades spectral resolution for less
   transition energy. The analysis performs no additional peak search.
2. In each band average the squared magnitude of the unnormalized Fourier
   sum at nine equally spaced midpoints spanning a 100 Hz interval. The
   Hann window's equivalent noise bandwidth for one sample of the spectrum
   is about 53.6 Hz. The nine samples are correlated. This measures energy
   through a smoothed 100 Hz band, with some loss near its edges.
   [NM tone rows](data-tones.csv) and [NY tone rows](data-ny-tones.csv)
   preserve all five bands in arbitrary squared PCM sum units. Tone index
   i begins at `opening_unix + 0.032 × i` on the scheduled UTC grid. For
   geometry, use the word midpoint at `opening_unix + 1.536`.
3. Sum the 96 center values to obtain C. Sum the mean of the two simultaneous
   reference bands at ±250 Hz to obtain B. The primary SNR is
   `10 log10(C/B − 1)` when C > B, otherwise left blank. The raw contrast
   `center_over_flanks_db` is `10 log10(C/B)`. Ratios of sums weight strong
   intervals heavily. The separate Morse estimator has a different window,
   aggregation and time. Its values need not agree point by point.

## Checks and limits

The far-side check uses ±500 Hz reference centers. The timing checks move
the pattern by ±4 ms while retaining the primary flanks. These sensitivity
checks show a shift of up to 1.96 dB on the last NM burst. They do not give
confidence intervals. Reference bands can contain unrelated signals,
receiver shaping or leakage from this uplink.

The four blank columns give **raw contrast** at −2, −1, +3 and +4 word
intervals from the scheduled start. They replay the identical tone sequence
where no station transmission was scheduled. The 16 NM contrasts span
−0.53 to +0.79 dB and the eight NY contrasts span −0.97 to +0.44 dB around
a noise-only expectation of 0 dB. During DATA, raw contrasts were 15.27,
12.89, 6.10 and 4.09 dB at NM and 8.79 and 7.79 dB at NY. These controls
do not repeat the original search. Selecting alignment on the same recording
can bias weak detections upward. The estimates cannot establish a blind
detection probability, calibrated RF power or an FSK decoding threshold.

An arithmetic check recovered both SNR columns from all 576 tone rows.
All 192 NY offsets matched the archived positions of word 1004
([first](../../ao73-matrix-20261228/analysis/test-positions.tsv),
[second](../../ao73-matrix-20261228/analysis/verify-positions.tsv)).
A synthetic check placed tones at each of the five analysis centers and
verified the maximum in the corresponding band at both rates. With 2,048
Hann windows per case, unit-variance circular white noise and a centered
tone scaled for its in-band window response, injected −3, 0 and +12 dB
returned −3.02, +0.01 and +11.91 dB at 48 kHz, and −3.04, +0.12 and
+11.96 dB at 12 kHz. Noise alone gave 0.00 and −0.01 dB raw contrast.
This checks only the band estimator.

## Reproduce offline

Use a configured Linux Ninja build with the native satellite test libraries
already built. From the repository root, this links against the test target's
libraries and compares all four tables without opening a radio or network.

```bash
set -euo pipefail
d="$PWD/_ref/satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/comparison"
tmp=$(mktemp -d)
cd build/dev
libs=$(ninja -t commands test_satellite_live | tail -1 | sed -E 's/^.* -o test_satellite_live +//;s/ +&&.*$//')
c++ -std=c++20 -O3 -I../../include -I../../src -I../../tests "$d/data-snr.cpp" \
  -o "$tmp/data-snr" $libs -l:libasound.so.2 -l:libfftw3f.so.3
cd "$d"
"$tmp/data-snr" NM "$tmp/data-tones.csv" > "$tmp/data-snr.csv"
"$tmp/data-snr" NY "$tmp/data-ny-tones.csv" > "$tmp/data-ny-snr.csv"
for f in data-{ny-,}{snr,tones}.csv; do diff -u "$f" "$tmp/$f"; done
```

Other math libraries may differ in the last digits. Preserve the archived
grid and timings if the live pass calendar changes.

## Listening copy

The [Alamogordo WAV](Alamogordo.wav) presents five excerpts with the same
gain. Segment starts at 0, 10, 20, 30 and 40 seconds correspond to nominal
35, 17.5, 8.75, 4.9 and 35 W. Each includes one second of background before
the scheduled DATA, the following Morse interval and one second of inserted
silence at the end. The fourth segment uses the [fixed interpolation](data-miss.md)
without assuming a return. The excerpts omit the long gaps between trials.

This derivative uses the original NM recording and the same timing and
frequency tracks as the estimator. For listening only, mix to complex
baseband, apply a 385-tap Blackman-windowed sinc with 1,200 Hz cutoff and
decimate to 8 ksample/s. Shift the result up to 1,500 Hz, take the real
component, fade 10 ms at segment boundaries and normalize the entire
sequence to a peak of 0.63 before writing 16-bit mono. No regenerated
test tones are mixed in. Compute SNR from the original capture.

With the offline binary above, reproduce the copy in the temporary directory.

```bash
"$tmp/data-snr" NM-audio > "$tmp/Alamogordo.wav"
cmp Alamogordo.wav "$tmp/Alamogordo.wav"
```
