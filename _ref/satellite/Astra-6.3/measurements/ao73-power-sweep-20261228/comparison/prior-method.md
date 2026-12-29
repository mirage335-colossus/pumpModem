# Earlier AO-73 pass · 28 December 2026, 10 UTC

[Three receive observations](prior-measurements.csv) · [All keyed and unkeyed windows](prior-traces.csv) · [Morning field record and original audio](../../ao73-matrix-20261228/README.md)

The morning pass supplies the only earlier Cedar Park AO-73 Matrix transmissions
I found with archived return audio and a matching transmission log. It adds
two distinct openings at the same nominal 35 W setting. The second reached two
receivers. Both openings used USB MOD 44/255 and PCM 120/128 (−8 dB).
The [first](../../ao73-matrix-20261228/station/test.log) and
[second](../../ao73-matrix-20261228/station/verify.log) logs preserve raw meters.
There was no calibrated outgoing RF recording.

| DATA start UTC | Receiver | CW SNR in 100 Hz | TX / RX elevation at CW | Native result on aligned replay |
|---|---|---:|---:|---|
| 10:08:15.360 | W2NDG, NY | 8.13 dB | 11.11° / 26.45° | [Word 1004, cut after four quiet slots](../../ao73-matrix-20261228/analysis/loud.decode) |
| 10:10:09.024 | W2NDG, NY | 6.13 dB | 19.36° / 12.31° | [Complete `ab3pi`](../../ao73-matrix-20261228/analysis/actual-NY.decode) |
| 10:10:09.024 | KD5OH, NM | 10.76 dB | 19.36° / 6.93° | [No DATA acceptance](../../ao73-matrix-20261228/analysis/actual-NM.decode) despite word 1004 ranking first in a separate search |

**Use the two NY rows as a same-setting comparison.** W2NDG reconnected
between openings. Each recording can have different gain, noise or buffering.
KD5OH heard the ID low on its own horizon. Cedar Park was at 19.36° at that
instant. This one observation cannot distinguish diffraction, antenna pattern,
polarization or other causes. The morning SDRs delivered 12 ksample/s USB
audio requested at 90–5,500 Hz. The evening recordings used a wider 48 ksample/s
profile. Keep receiver and session offsets separate. These observations add
no independent power step. The original [Morse checks](../../ao73-matrix-20261228/analysis/cw.txt)
found no strong ID intervals at Fort Worth or Wellsburg on the second opening.
No numerical maximum alone qualifies another echo.

## Reproducing the comparison

1. Verify the [morning checksums](../../ao73-matrix-20261228/SHA256SUMS).
   Apply steps 1–4 of the [morning replay](../../ao73-matrix-20261228/replay.md)
   to [prefix rows](../../ao73-matrix-20261228/analysis/prefixes.tsv) `blind1`,
   `blind2` and `actual-NM` in table order. Use the exact byte and packet cuts
   before estimating the excerpt epoch. For this ID analysis set the projection
   correction to the nearest 500 Hz to the archived aggregate CW peak, respectively
   +2,000, +2,500 and +3,000 Hz. Apply no additional mix. DATA starts 5.360,
   5.024 and 5.024 s into the projected files. Residuals refer to the predicted
   145.958 MHz downlink after Doppler correction at that receiver.
2. Use the [evening Morse estimator](../analysis/analysis-methods.md) on
   8 ksample/s complex audio. Start the `AB3PI` key pattern at DATA + 3.272 s.
   Each dot lasts 1/15 s, each dash three dots. Include one unkeyed dot after
   every mark and two additional unkeyed dots after each letter including the
   last. This gives 112 half-dot windows, 58 keyed. For window i starting at
   index zero, center a periodic 224-sample Hann window at the nearest sample
   to (i + 0.5 + shift)/30 s from ID start. Try integer shifts −24 through +24.
   Zero-pad to a 4,096-point FFT. Search bins −512 through +512 about the
   projection. In each 56-window half, subtract mean unkeyed single-bin power
   in dB from mean keyed power in dB, flooring linear power at 10⁻¹². Choose
   the bin and shift with greatest mean contrast across halves. Fitted shifts
   in sample time are −2/30, −3/30 and −4/30 s. An epoch correction would
   have the opposite sign.
3. Sum linear power from the chosen bin ±25 inclusive (99.61 Hz) and in equal
   bands 120 bins (234.375 Hz) either side. The trace gives
   `10 log10(center / ((low + high)/2))` and `10 log10(high / low)` for each
   window. Its `seconds_after_data_opening` is the nominal center, while
   `relative_cw_start_s` includes the fitted shift relative to scheduled ID
   start. For the median keyed ratio m in dB, report noise-subtracted
   `10 log10(10^(m/10) − 1)`. The unkeyed median and keyed 10th and 90th
   percentiles (interpolate at one-based ranks 5.9 and 53.1 using
   `p × (n + 1)` for n = 58) retain the noise contribution.
4. Use native SGP4 `Orbit::at` for NORAD 39444 with the [morning KVN](../../ao73-matrix-20261228/orbits/2026-12-28-10_01-OMM.kvn)
   and the field record's site coordinates. Evaluate both sites at DATA start
   + 5.024873563 s, the mean nominal center of the keyed windows. For the two
   [W2NDG DATA observations](prior-data-geometry.csv), use the same orbit at
   DATA start + 1.536 s, the midpoint of each 3.072 s FSK transmission.
   Receiver timing offsets only align the recorded audio. Decimal places preserve the
   calculation precision. They overstate the field accuracy.

## Checks and uncertainty

| Prefix | First / second half contrast, dB | Mean contrast, dB | Best contrast 6 s later, dB | SNR at earlier spectral alignment, dB |
|---|---:|---:|---:|---:|
| blind1 | 7.41 / 10.97 | 9.19 | 3.70 | 8.16 |
| blind2 | 7.89 / 9.12 | 8.51 | 4.02 | 5.27 |
| actual-NM | 9.54 / 12.64 | 11.09 | 4.55 | 10.35 |

The later control repeated the entire frequency and timing search in each
recording. The last column instead fixed the carrier at the morning spectral
peaks +1,941.02, +2,458.59 and +2,838.09 Hz with time shifts −80, −80 and
−144 ms, rounded to the nearest analysis bin and half-dot. This changed the
second NY result by 0.86 dB. Repeating the full search at the original prefix
projections +2,400, +2,400 and +2,831 Hz changed all results by less than
0.04 dB. The two NY projections at +2,400 Hz also matched the earlier complex
excerpts byte for byte.

Unkeyed median ratios were +1.68, +0.10 and +0.01 dB. The first NY keyed
ratios spanned −1.11 to +18.34 dB between the 10th and 90th percentiles.
Fading, carrier motion, reference contamination and the short windows can all
affect the estimate. These checks show sensitivity to analysis choices. They
do not provide confidence intervals, independent trials per window, calibrated
received power or a Matrix FSK decoding threshold.
