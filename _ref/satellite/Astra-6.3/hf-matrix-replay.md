# Matrix FSK against terrestrial FT8-band recordings

## What this tests

The 22 December 2026 Cedar Park session supplied real IC-7100 background
audio. The wanted Matrix signal was added **offline**. Its payload and receive
level are known, so both successes and misses can be counted. This tests
interference tolerance on those backgrounds. It does not measure a Matrix
contact, an FT8 decoding threshold, absolute receiver sensitivity, path loss
or an ionospheric spreading function.

The [native calculation](calculations/hf-matrix-replay.cpp) calls
`make_schedule`, `modulate` and `Receiver::push` directly. Each test uses
the normal masked 10-bit word and keyed tone placement with the reproducible
public amateur test key. There is no added pilot, FT8 synchronization,
training word, altered transmit format, radio access or network access.
The receiver receives the configured ordinal and search bounds. Only the
evaluator knows the injected word, onset, level and path realization.

## Paired design

Use two disjoint 16 s records per dial. The main comparison uses only the
first 32 s of each 48 s recording. For each, use the repository FFT to retain
the positive
300–2,800 Hz part of 8 kHz real mono audio, form analytic samples and translate
the Matrix center at 1,550 Hz to zero. Discard 0.5 s at either end. Reserve the
first second of each resulting 15 s window for interference history. Feed the
same following 14 s to each native receiver. This offline conversion bypasses
the live audio resampler. The injected signal enters after the radio IF,
AGC, digitizer and recording stage. Interference and noise have passed
through those stages.

Each trial contains one coded Matrix word, 32 equations with two copies,
62.5 Hz tone spacing and four 16 ms looks per symbol. The resulting 15.625
symbols/s word lasts 4.096 s. The receiver uses one CPU worker, a single
known ordinal, a 0.5 s unknown-onset interval and a ±7.5 Hz carrier allowance.
The onset is off the symbol grid and varies with dial and epoch. Recovery
requires exactly one DATA receipt with the right word and address within
32 ms of its onset, no wrong receipt and a subsequent physical quiet
completion at the next address. This profile uses the default one quiet
slot. Capture-only controls search the full 14 s with no 0.5 s onset bound.
They test for spurious DATA or completion. These are bounded receiver checks,
not continuous-service or compute-capacity tests.

Use each background unchanged at four injected levels and two test paths.
Level in dB is ten times the base-10 logarithm of the ratio of injected
post-path energy to **all** original in-band energy over exactly the same
samples, before conditioning. This includes received stations and
interference. A point at −18 dB here can have a much better signal to
thermal noise ratio than −18 dB. Total injected energy is normalized
separately for the two paths to isolate trajectory and dispersion losses.

* The flat path has a +1.25 Hz frequency error.
* The two-ray stress test adds a delayed ray of relative voltage 0.8,
  delayed 1 ms and rotated 0.7 radian. The first ray sweeps linearly
  from −6 to +6 Hz over the word. The other sweeps in reverse. The full
  eight-sample tail is present. This deterministic challenge has neither
  the Doppler spectrum of a statistical HF model nor a measured channel's
  delay profile.

The three baseline comparisons share the same IQ, codebook, search support and
decision thresholds. **Power** combines short-look powers. **Coherent**
combines complex looks within each symbol. The carrier declaration fits
the production half-cycle bound. **History** adds a research-only
interference filter before the same coherent receiver.

The filter uses a 512-sample square-root Hann window, 256-sample steps,
overlap-add and an exponential power average with weight 1/24. The
latest contributing spectrum ends before the current window. A bin
whose prior power exceeds twice the median across 160 passband bins is
attenuated to that reference, subject to a 20 dB maximum cut. Other
bins have unit gain. No bin is boosted. This operation uses the mixed
stream itself and never labels any interval noise-only. A persistent
wanted tone may also be attenuated. The calculation is an offline
candidate with frame buffering, not a qualification for arbitrary
waveforms, guard widths, repeaters or carrier drift.

## Calibration and controls

Power and coherent refer to the original receiver. **Native** is the
revised coherent receiver. **Cold** and **Warm** use the original coherent
receiver plus the research filter, with zero and one second of extra
audio history respectively. Cold sees the identical 14 s as native and
remains at unity gain for its first 0.5 s. The cold comparison was added
after calibration to check how much benefit the extra prefix supplied.
Columns count complete correct recoveries.
The white control uses two fixed-seed independent real Gaussian records
through the same 2,500 Hz conversion. An initial white pilot at −18,
−21 and −24 dB observed no recoveries at the last two levels. The four
levels below were frozen before opening the radio captures. The 3.573 and
7.074 MHz captures were reserved for calibration. Other dials were held
back from candidate selection.

| Input | Cases | Power | Coherent | Native | Cold | Warm |
|---|---:|---:|---:|---:|---:|---:|
| Band-limited white control | 16 | 8 | 11 | 11 | 11 | 11 |
| 3.573 MHz | 16 | 0 | 2 | 10 | 14 | 14 |
| 7.074 MHz | 16 | 0 | 0 | 11 | 10 | 11 |
| Both calibration dials, −12 dB | 8 | 0 | 2 | 8 | 8 | 8 |
| Both, −15 dB | 8 | 0 | 0 | 8 | 8 | 8 |
| Both, −18 dB | 8 | 0 | 0 | 5 | 6 | 7 |
| Both, −21 dB | 8 | 0 | 0 | 0 | 2 | 2 |

The warm filter recovered 13/16 flat and 12/16 two-ray calibration
cases. The cold result of 24/32 suggests the extra prefix alone cannot
explain most of its 25/32 warm recoveries. The first production trial
weighted the physical tone positions after eight prior observations,
with no ceiling on each new weighted power, and recovered 18/32.
The second trial shortened that warm-up, gated on peak contrast and
added a ceiling. It recovered 21/32. This comparison does not isolate
the effect of any one change. Relative to the original coherent receiver, this gained 19
recoveries and lost none on these four recorded windows. No wrong
receipts occurred. Neither the four recorded controls nor the two white
controls produced a spurious DATA or completion in any compared mode.
Rows reuse backgrounds, payloads and paths. These counts are paired
descriptions. They are not independent trials or estimates of an on-air
success or false-alarm probability.

The [native receiver](../../../src/matrix/coded_mfsk.hpp) reuses the
existing symbol projections, avoiding the research filter's additional
overlapping FFT and inverse FFT. For this geometry it averages raw power
by physical tone position over prior disjoint symbol windows. It holds
one result pending, so the current or overlapping data cannot estimate
their own background. A running mean becomes an exponential average
with weight 1/12. After three preceding observations, a peak between
four and 100,000 times a positive median enables the weighting. The
upper bound keeps essentially isolated, numerically clean tones out of
the interference model. A position above twice the median is weighted
down toward twice that median, with a 20 dB attenuation limit. While
enabled, each resulting power is capped at 16 times the median. Row
moments use those same conditioned powers. The moving estimate never
consults a payload hypothesis or a decoded FT8 signal.

The calibration captures began at 08:46:43.071 UTC on 3.573 MHz and
08:45:53.760 UTC on 7.074 MHz. Their respective SHA-256 values are
`a31ac1364d01c7b53c50ee263f0196722b0880c872c5a5ed6179d24fbf640b88`
and `20784cb79dfa32275f6aac09f64368bcbb20ec1b6f9287664c02e2cb5164960e`.
The original CPU baseline used the existing development archive
`libdatapump_matrix.a` with SHA-256
`8a9562abc6bf9a86619ba0ae6159945e2176a52c6a22d5cefcec16779f6abe57`
at checkout `54b487991362ed847062c78fe270eaba0982f3b0` on a Ryzen 5 PRO 5650U
with GCC 14.2. The binary is statically linked to that Matrix archive.

## Different-dial holdout

We fixed the native weights and ceiling using the two calibration dials.
On all other directly recorded terrestrial Legacy FT8 presets, the
revised coherent receiver gained 17 complete words and lost none.
**Sixteen gains came from just one dial**, 432.174 MHz. The remaining
gain was a two-ray case at −18 dB on 10.131 MHz. The
[measured spectra](hf-background.md) give a reason to expect a larger
benefit on certain backgrounds. Narrow energy was particularly prominent
on 432.174 MHz. Its source remains unidentified.

| Holdout subset | Cases | Power | Coherent | Native | Cold | Warm |
|---|---:|---:|---:|---:|---:|---:|
| All 21 dials | 336 | 157 | 224 | 241 | 240 | 244 |
| 16 dials below 30 MHz | 256 | 125 | 184 | 185 | 188 | 188 |
| 432.174 MHz | 16 | 0 | 0 | 16 | 12 | 16 |
| Flat | 168 | 79 | 116 | 124 | 125 | 126 |
| Two-ray | 168 | 78 | 108 | 117 | 115 | 118 |
| −12 dB | 84 | 70 | 79 | 83 | 83 | 83 |
| −15 dB | 84 | 78 | 80 | 84 | 84 | 84 |
| −18 dB | 84 | 9 | 64 | 69 | 71 | 72 |
| −21 dB | 84 | 0 | 1 | 5 | 2 | 5 |

No mode reported DATA or completion on any of the 42 disjoint
capture-only windows. A correct payload can still fail the timing
screen. On the first 24.915 MHz window at −12 dB, flat, both coherent
receivers recovered the word and completed, but placed its start
276 samples (34.5 ms) early. This counts as a miss in both columns.
Nine short-look power cases missed the timing limit with correct
payloads, also counted as failures. No coherent payload substitution
was observed. The two white backgrounds and brief radio controls are
insufficient to establish a rare false-alarm rate or unchanged weak
sensitivity on all clean channels.

The alternative filter still merits testing on 10.131 and 10.136 MHz,
where it produced 24/32 complete words against the revised native
receiver's 21/32. Its cold result lost four recoveries relative to
native on 432.174 MHz. A separate FFT stage also needs buffering,
processing and validation of its interaction with wanted tones. These
results do not establish a universally preferable filter.

The frozen candidate archive had SHA-256
`7021d311dc10150e8d151bfe47aac0c9884473693b03ee0a8e12c3d3dbb28052`.
A subsequent implementation guard restricted the estimator to fully
populated position arrays. In particular, the 16-position `wide_125`
profile uses a 32-element backing array and remains outside this feature.
The final checked archive had SHA-256
`e0a1f3cccd6fea2a15f6b1308c54e2063964f8306515d24a28555852242feb09`.
All original CSV columns matched the frozen run for the 23 initial
captures, both later retunes and the white control, including reported
scores at CSV precision.
This replay tests only the 32-position profile. It does not qualify
64 positions, the excluded 16-position variant, frequency hopping,
longer symbols, live throughput or a GPU route.

For provenance, running `export LC_ALL=C` followed by
`sha256sum *[0-9].f32 | sha256sum` in the original capture directory
over the 23 numeric filenames gave
`6f913952f797ba0e3c4c4e2a96c8654d33231ceb37fb132cbbc65fa522461190`.
The 222.174 and 1,296.174 MHz presets had no direct receiver here.
Neither was counted as a failed decode.

## Later HF observations

To separate the two original calibration captures from later reception,
we ran two further comparisons after fixing the receiver. The unused
final 16 s of each original 48 s capture were a within-recording check.
The calculation used a new ordinal, word and onset for each. It recovered
1/16 originally and 9/16 with native conditioning, with no losses. The
3.573 MHz window went from 0/8 to 4/8 and 7.074 MHz from 1/8 to 5/8.
Power alone recovered none. The full FFT filter recovered 12/16 cold
and 13/16 warm. There were no false receipts in either control window.
These adjacent windows may share interferers and propagation with the
calibration data.

The stronger check used two later retunes. The first attempted retune
failed during USB capture and produced no usable audio. The following
successful recordings began at 09:06:15.659 UTC on 7.074 MHz and
09:07:05.604 UTC on 3.573 MHz. These recordings reuse the original
ordinals, words and relative onsets from the same dial. The background
audio differs and the injected amplitude follows the same prescribed
ratio to its energy. Results cover the first 32 s of each retune.

| Retune subset | Cases | Power | Coherent | Native | Cold | Warm |
|---|---:|---:|---:|---:|---:|---:|
| Both dials | 32 | 0 | 4 | 27 | 29 | 29 |
| 3.573 MHz | 16 | 0 | 4 | 13 | 13 | 13 |
| 7.074 MHz | 16 | 0 | 0 | 14 | 16 | 16 |
| Flat | 16 | 0 | 2 | 14 | 15 | 15 |
| Two-ray | 16 | 0 | 2 | 13 | 14 | 14 |
| −12 dB | 8 | 0 | 4 | 8 | 8 | 8 |
| −15 dB | 8 | 0 | 0 | 8 | 8 | 8 |
| −18 dB | 8 | 0 | 0 | 7 | 7 | 7 |
| −21 dB | 8 | 0 | 0 | 4 | 6 | 6 |

The revised native receiver gained 23 recoveries and lost none on
these four new backgrounds. No wrong receipts or capture-only alarms
occurred. The contrast with the small change across the other HF dials
supports conditioning persistent interference where present. A uniform
improvement across HF or a fixed extra link margin would go beyond
the evidence.

## Reproduction

Use an already built, matching Ninja development tree on a little-endian
host. The link line below reuses the local Matrix audio test's dependency
list. It does not run that test. The white control is self-contained.
The [retained recordings](measurements/hf-ft8-20261222/) cover the two
calibration frequencies, their later repeats, 10.131 MHz and 432.174 MHz.
Replaying the other dials requires the original local capture set. A
different little-endian `<dial_hz>.f32` recording of at least 32 s supplies a
new experiment.

```sh
cd build/dev
libs=$(ninja -t commands test_matrix_audio | tail -1 | sed -E 's/^.* -o test_matrix_audio +//;s/ +&&.*$//')
c++ -std=c++20 -O2 -I../../include -I../../src \
  ../../_ref/satellite/Astra-6.3/calculations/hf-matrix-replay.cpp \
  -o /tmp/hf-matrix-replay $libs
cd ../..
/tmp/hf-matrix-replay white
captures=_ref/satellite/Astra-6.3/measurements/hf-ft8-20261222
/tmp/hf-matrix-replay --cold "$captures"/*.f32
/tmp/hf-matrix-replay "$captures"/*.f32
/tmp/hf-matrix-replay --third "$captures"/3573000.f32 "$captures"/7074000.f32
/tmp/hf-matrix-replay --third --cold "$captures"/3573000.f32 "$captures"/7074000.f32
```

For the table, read `power` and `coherent` on the original archive and
`coherent` on the revised archive. Read `history` only on the original
archive, with and without `--cold`. On the revised archive the latter
mode would stack both methods. The numeric portion of a capture filename
determines the same two ordinals, payloads and onset offsets on replays.
The CSV `wrong` field counts failed receipt checks, including an early or
late correct payload and a completion without an accepted opening.
`matching` counts right words at the expected address without the timing
test. `offset_samples` reports the last DATA start error if present.

A rebuilt archive may contain different receiver processing. Record its
revision and compare rows by dial, epoch, path, level and mode. A zero
score in the CSV means no DATA receipt supplied a score. It is not the
receiver's maximum rejected candidate score.
