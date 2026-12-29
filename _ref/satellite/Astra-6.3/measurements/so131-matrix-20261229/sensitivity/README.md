# SO-131 sensitivity and bounded compensation

**The recorded 20.48 s `ab3pi` sequence cost about 2 dB of sensitivity.**
Removing the modeled frequency error from the Arkansas recording increased
the tolerable added noise by 2.1 dB. A separate equal-power waveform
comparison with the same fitted channel put the cost at 1.9 dB. Both are
offline estimates conditional on a fitted model, from one
[pass](../README.md). They describe the extra received signal needed for a
complete Matrix decode after centering. The original recording has no
undistorted twin or calibrated signal level.

![Correction limits during the recording and sensitivity loss for different message lengths](sensitivity.png)

## What changed toward the end

The inverse ran out of room. The 128 requested frequencies averaged −111.3 Hz
relative to the grid reference. The last 32 averaged −236.3 Hz. The
[inverse](../../../../../../include/datapump/satellite/so131.hpp) adds a running
background to the next drive frequency. A run of low targets pulls this
background down until different tones all request the same −1000 Hz limit.
The relayed frequency then relaxes toward its center during the hold.
Movement alone understates the problem. At interval 121 the received peak
moved only 16 Hz over 96 ms but its midpoint was near −70 Hz for a −1000 Hz target.

| Elapsed seconds | Usable tones | Reached a limit on air¹ | Reached a limit with the simulated shift | Median movement clear of limits on air¹ |
|---|---:|---:|---:|---:|
| 0–5.12 | 24 | 1 | 10 | 7.8 Hz |
| 5.12–10.24 | 27 | 3 | 3 | 7.8 Hz |
| 10.24–15.36 | 29 | 9 | 3 | 7.8 Hz |
| 15.36–20.48 | 28 | 18 | 2 | 7.8 Hz |

¹ Limit status comes from the [reconstructed command](../analysis/command.tsv).
Movement comes from the [recording](../analysis/drift.tsv). The same 108
tones passed the archived signal and retune gates for both comparisons.
Across **all** 128 positions the limit counts were 35 and 22. The shift
trades some early headroom for considerably more at the end. Fading at the
start could change its value on another pass.

A one-pole model fitted on usable tones 5–79 predicted the 32 to 128 ms
frequency change with median absolute error 4.7 Hz there and **4.6 Hz on
held-out tones 80–127**. Absolute frequency was less stable. The held-out
residual had a +22.4 Hz median and 27.9 Hz RMS, up from 15.9 Hz RMS in
the fit. A separate late fit gave gain 1.206 and time constant 0.545 s,
compared with 1.250 and 0.555 s early. The observations support a small
change in center and more clipping. They cannot establish progressive
degradation of the spacecraft electronics, or separate them from ground
tuning, fading and passband effects.

## Sensitivity and the compensation choice

Use a **common shift of the desired downlink tones before inverting the
relay**, selected from the upcoming keyed sequence. Preserve the occupied
uplink command limits of −1000 to +937.5 Hz. The receiver searches an
ordinary common carrier offset. For this specific sequence, the best
screened shift was **+125 Hz**. The simulation applies that change inside
the exciter. The radio dial and operating defaults were untouched.

| 20.48 s comparison | Added-noise margin gained on the recording | Modeled loss vs ideal |
|---|---:|---:|
| Deployed gain 1.38, 0.51 s | Reference | 1.88 dB |
| Fitted gain 1.25, 0.555 s alone | −0.13 dB | 1.75 dB |
| Deployed coefficients with +125 Hz | 1.25 dB | 0.31 dB |
| Fitted coefficients with +125 Hz | **1.63 dB** | **0.41 dB** |
| Ideal frequency trajectory | 2.13 dB | Reference |
| Compensation disabled | Not measured | 1.94 dB |

The main improvement came from the common shift. The difference between
the two shifted versions is too small to select coefficients confidently.
On the late-only channel fit, the combined change still gained 1.63 dB in
eight paired simulations. Moving the recording alignment by ±10 ms gave
a 2.0 dB ideal-trajectory gain and a 1.25 dB combined gain at both offsets
in the four-seed check. These small samples support an approximate
**1–1.6 dB recovery** on this message.

### Can the original tones be reproduced exactly?

**Theoretical bound for this word.** Even if the fitted one-pole relay
were exact and noiseless, reproducing the full smoothed frequency trajectory
of this `ab3pi` word would require **at least 2,763 Hz of command span**.
The current Matrix limits provide 1,937.5 Hz. This result allows any
constant downlink frequency shift and any initial filter state. It does
not bound the sensitivity of a decoder that tolerates distorted tones.

Use the [native limiter model](../../../../../../src/matrix/fm_relay.hpp)
with fixed gain `g`, relaxation time `τ` and `a = exp(−1/(8000 τ))`.
Let `f[i]` be the instantaneous frequency of the ideal keyed waveform,
including transitions, and let `c` be any constant offset. An exact inverse
must satisfy

```text
u[i]   = b[i] + (f[i] + c)/(g a)
b[i+1] = b[i] + (1−a)(u[i]−b[i])
```

Changing the initial state adds a constant to the unrestricted command
`u`. Changing `c` adds a constant and a linear ramp. Both disappear when
subtracting the line between two commands from a third command between
them in time. The absolute difference cannot exceed the total command
span, since any point on the line lies between the two endpoint values.

The [calculation](reconstruct.hpp) uses every 8 ksample/s step between
the midpoints of zero-based tones 10 and 123, with no reset. At tone 33
the difference is `abs(u33 − (90 u10 + 23 u123)/113)`. These three points
were selected by inspecting the recorded order. The [results](span.tsv)
use the study's rounded gain 1.25 and 0.555 s, then the late fit and the
deployed coefficients as separate constant-channel hypotheses. All three
exceed the configured span. This is a sufficient test for infeasibility
under those assumptions. It does not establish a spacecraft bandwidth,
a need to widen the uplink, or a result for other tone orders.

### Narrower tones for SO-131 only

The [offline comparison](narrow.tsv) keeps the **uplink command limits**
at −1000 and +937.5 Hz. It reduces the range of **desired downlink tones**
so that the compensator can use the remaining range. The command can still
sweep well outside the desired tones. The spans below are distances between
outer tone centers. They do not measure occupied RF bandwidth.

| Target grid | Tone span | Best shift for one `ab3pi` word | Remaining command margin on each side | Schedules fitting the limits, 1 / 3 / 9 words |
|---|---:|---:|---:|---:|
| Field order, 32 × 62.5 Hz | 1937.50 Hz | +63.6 Hz | −1112 Hz | 0/4 · 0/4 · 0/4 |
| Same instantaneous frequency trajectory scaled by ½ | 968.75 Hz | +31.0 Hz | −80 Hz | 3/4 · 4/4 · 0/4 |
| 16 × 62.5 Hz | 937.50 Hz | +36.6 Hz | +173 Hz | 2/4 · 0/4 · 0/4 |
| 16 × 31.25 Hz | 468.75 Hz | +267.5 Hz | **+420 Hz** | **4/4 · 3/4 · 0/4** |

For each uninterrupted train, start the fitted inverse at zero. Before
clamping, each command depends linearly on the common shift with a positive
slope. Bisect the shift until the two extreme commands are equally far
from their limits. A negative margin means the required commands exceed
the limits. This optimizes worst-case headroom. The earlier +125 Hz
screen instead optimized the average tone response with clipping allowed.

The last two rows reuse existing 16-position alphabets in the research
driver. Each has a different keyed order. The 31.25 Hz grid starts at
−500 Hz and ends at −31.25 Hz, so most of its shift recenters the grid.
Both ends use the same profile, 10-bit word, UTC address, four copies,
160 ms tones and 20.48 s DATA duration. The denser grid uses five
32 ms looks in place of ten 16 ms looks. The half-scaled 32-position
trajectory tests only the inverse. It has no matching decoder in this test.

**Receiver check.** The [paired trials](narrow-decode.tsv) use the
direct limiter model and equal mean DATA power. They exercise the full
post-IF receiver with the field carrier radius, blind depth seven and
five quiet intervals. The `-local` rows retain the broad search and add
five overlapping local frequency windows. The field grid uses its earlier
+125 Hz candidate. The two 16-position grids use their respective
headroom shifts. The decoder receives no measured offset. Each narrow grid
has its own clean control. The `shifted_alt` rows use the late relay
hypothesis with the original early-fit inverse.

At 22 dB-Hz, both narrow grids completed all four noise trials with
local windows, on the clean control, the fitted channel and the late
channel. With the broad search alone the 16 × 62.5 Hz grid completed
only one of four even on the clean control. The field grid already
completed four of four with the broad search. These few trials demonstrate
decodability, with no evidence of a sensitivity advantage at this level.
The four nine-word schedules still needed clipping on every grid.

This experiment uses synthetic IQ. The alternative tone orders were
never transmitted. The live SO-131 exciter excludes the compact profiles.
Any operational use would require a matching direct-FSK transmit and
receive selection for NORAD 101101 alone. Keep the ordinary Matrix
waveforms, other satellites and FM-D audio paths unchanged.

### Longer continuous transmissions

Each row compares the whole message against its own undistorted version.
Only the first row reconstructs the actual sent sequence. The longer
trains use different interleaving and tone orders, so differences down a
column also reflect message content and receiver tracking.

| DATA length and scenario | Paired trials | Deployed loss, mean (observed range) | Adjusted loss, mean |
|---|---:|---:|---:|
| 20.48 s, recorded tone order | 16 | 1.88 dB (1.5–3) | 0.41 dB |
| 61.44 s, three varied words | 8 | 0.75 dB (0–2) | 0.38 dB |
| 184.32 s, nine varied words | 8 | 1.00 dB (0–2) | 0.63 dB |
| 184.32 s, progressively faster relaxation | 4 | 0.75 dB (0–1) | Not tested |
| 184.32 s, sustained low targets | 4 | **4.50 dB (4–5)** | **1.00 dB** |

* **Varied words.** Across four schedules the deployed command hit a
  limit on 15% of tones in the first 20.48 s block and 15% in the ninth,
  with a peak of 26% in the fifth. The state remained continuous. The
  final quarter of the field recording does not extrapolate linearly.
  The selected shifts were 0 or +31.25 Hz here. Forcing +125 Hz instead
  cost 1.5 dB relative to ideal for both longer lengths in four pairs each.
* **Faster relaxation.** After 20.48 s, shorten the modeled time constant
  linearly to 0.35 s by 184.32 s, keeping gain fixed. This is a stress
  assumption. Midpoint errors of at least one spacing rose from 32% to
  57% of tones. At the whole-message threshold this test resolved no
  additional loss. Already acquired lanes can use a lower threshold.
  The result cannot establish that a fresh receiver could acquire the tail.
* **Sustained low targets.** Choose legal 10-bit values whose untransposed
  mean frequencies approach the observed whole-word mean in the first group
  and final-quarter mean in the second. Keep each schedule’s initial word and the native
  interleaver. This deliberately unfavorable case reached a limit on
  41–50% of tones in the last five blocks. The fitted inverse with a
  fixed +125 Hz shift reduced the loss by 3.5 dB. This is a stress
  example, neither a probability forecast nor a worst-case bound.

## Measurement and reproduction

The [offline C++ driver](study.cpp) reuses the
[field test](../../../../../../tests/test_matrix_satellite_recordings.cpp),
[native waveform and word placement](../../../../../../src/matrix/tone_observation.hpp),
[relay](../../../../../../src/matrix/fm_relay.hpp) and
[receiver](../../../../../../src/matrix/receiver.cpp). This analysis used checkout
`563d5e0c`, which contains the field archive, with concurrent development
changes in the shared tree. The linked Matrix library SHA-256 was
`41b876ce0c764928f84a9b5b7bba780a99cb2209e019442143d725bcba630856`.
The field profile fixes four copies, ten looks, blind width seven, public
UTC addressing, FEC 0 and 6.25 baud. The receiver has 150 ms time
uncertainty, jump recovery enabled, one CPU worker and 16,000-sample
blocks. Success requires every payload and address in order, no dropped
input, and completion with five observed quiet slots. A miss of the
opening group after a short guard counts as a failure. No later partial
reception counts. A pilot with just five trailing word lengths returned
all nine words but lacked enough lookahead to close. Subsequent runs
allowed up to 13 trailing word lengths for the blind search.

**Fit.** Regenerate the deployed command at 8 ksample/s. The 384
instantaneous-frequency checks differ from the archived 48 ksample/s
values by at most 0.16 Hz. Starting at tone 5, update background
`b ← b + (1−a)(u−b)` with actual bounded command `u` and
`a = exp(−1/(8000 τ))`. Fit `g(u−b) + C` to three peaks per usable tone
at 32, 80 and 128 ms. Scan τ from 0.08 to 2 s in 5 ms steps, solving
least squares for gain, intercept and the exponentially decaying initial
state at each step. The early fit used 198 points, C = −8.53 Hz and
b at 0.8 s = 70.35 Hz. The later 126 points were held out.
[Track predictions](tracks.tsv) include the separate shifted simulation
with the common offset removed from its displayed midpoint. The peak
grid is 7.8125 Hz, with correlated looks and interpolation, so sub-bin
residuals are descriptive.

**Shift selection.** Before noise testing, screen offsets from −156.25
to +156.25 Hz in 31.25 Hz steps using 1 ms rectangular-tone updates,
bounded drive and the fitted response. Maximize the mean squared
normalized sinc of the predicted frequency error divided by 62.5 Hz
over the middle 96 ms. Subtract the trial common offset when scoring.
The screen is a proxy. The decode tests use the full smoothed 8 ksample/s
waveform. A slow leak of 0.05 or 0.2 per second in the background estimate
reduced this proxy on the recorded order relative to the same +31.25 Hz
shift without leakage. No conclusion about other regularization follows.

**Recording.** Use the [Arkansas cut](../README.md#replaying-the-observations)
at the post-pass −1290 Hz center. Starting at interval 5 multiply each
DATA sample by the unit phasor of the modeled alternative times the
conjugate of the deployed prediction. This preserves the envelope and
retains residual errors, while rotating any noise and interference
present. It uses the known transmission offline and cannot serve as
a blind decoder or restore missing spectrum. Add paired circular white
noise over the recording. The unit for the sweep is the mean IQ power
before 4 s and from 40 s onward (0.9740), including any background traffic.
Only differences in tolerable **added** noise are interpreted. The
underlying field noise, absolute power, automatic IF acquisition and
analog hardware response are outside this estimate.

**Simulation.** Normalize total mean DATA power to one. Add independent
Gaussian noise of variance `4000 × 10^(−C/N₀/10)` per quadrature at
8 ksample/s after the limiter. The uplink is effectively noiseless
(155 dB-Hz) and centered. No extra fades, telemetry interruptions,
Doppler residual or clipping outside this relay model are injected.
All nine words use one uninterrupted state and a 4+5 lane grouping.
Seeds share noise across alternatives. The eight longer runs use four
distinct keyed schedules twice. Smaller controls use the first four
or eight relevant pairs.

[Threshold brackets](brackets.tsv) give the neighboring tested levels.
For synthetic C/N₀ in dB-Hz the lower failed and the upper passed.
For field added noise in dB the lower passed and the upper failed.
The `selected` rows with three or nine words and +125 Hz are the
forced-offset controls. The other long `selected` runs use the screened
offset, including zero where appropriate.
Use the midpoint of each bracket, subtract within pairs and average.
Synthetic single-word steps are 0.5 dB and other steps are 1 dB.
The differences can thus carry up to one step of rounding uncertainty
even before sampling and model uncertainty. These are local crossings. Monotonicity and a
particular population success rate remain unverified.
[Long-run blocks](long-runs.tsv) contain the chronological frequency checks
for each schedule. Each block has 128 physical tones. The command bound
uses the central 96 ms and the midpoint error removes the common shift.

To reproduce an individual endpoint from the repository root with the
development libraries built, use the columns `words sequence case seed`,
the desired endpoint, then `shift_Hz field_start`. Zero start selects
synthesis. A field level of −999 disables added noise. Output columns are
case, seed, level, success, correct words, mismatches, jump recoveries,
quiet slots and initial DATA score. Compare the failure and success
endpoints individually.

```sh
study="$PWD/_ref/satellite/Astra-6.3/measurements/so131-matrix-20261229/sensitivity"
out="$PWD/local-evidence/so131-check"
mkdir -p "$out"
(
  cd build/dev || exit 1
  libs=$(ninja -t commands test_matrix_satellite_recordings | tail -1 |
    sed -E 's/^.* -o test_matrix_satellite_recordings +//;s/ +&&.*$//')
  c++ -std=c++20 -O3 -march=native -pipe -I../../include -I../../src -I../../tests \
    "$study/study.cpp" -o "$out/study" $libs -l:libasound.so.2 -l:libfftw3f.so.3
)
"$out/study" 1 0 recorded 0 -999 0 43928
"$out/study" 1 0 selected 1 18 125 43928
"$out/study" 9 0 stress 1 22 0 0
"$out/study" 9 0 stress 1 23 0 0
```

### Checking the archive

After the build above, run these checks from the repository root. The four
endpoint examples above should report success flags `1, 1, 0, 1` in order.
The fourth output column carries that result. A normal program exit alone
does not establish a decode.

```sh
"$out/study" --references
"$out/study" --span > "$out/span.tsv"
"$out/study" --narrow > "$out/narrow.tsv"
"$out/study" --narrow-decode > "$out/narrow-decode.tsv"
"$out/study" --fit > "$out/fit.tsv"
"$out/study" --screen > "$out/screen.tsv"
"$out/study" --tracks > "$out/tracks.tsv"
"$out/study" --blocks > "$out/long-runs.tsv"
for table in span narrow narrow-decode fit screen tracks long-runs; do
  cmp "$out/$table.tsv" "$study/$table.tsv" || exit 1
done
python3 "$study/summary.py"
```

The [native reconstruction](reconstruct.hpp) uses the deployed waveform,
the measured peaks and the saved command table. The [fits](fit.tsv) show
the early fit, that fit evaluated on later tones without a reset, and a
separate late fit. The [offset screen](screen.tsv) records the best shift,
zero-shift score and leakage controls for each varied schedule. The
reconstructed track and long-run tables matched the original tables byte
for byte on the archiving host. The reference check verifies the listening
WAV, the separately normalized IQ and the reconstructed DATA described in
the [field report](../README.md#reference-files-for-implementation).
Exact byte comparisons can be sensitive to compiler and math library changes.

The [paired summary](summary.py) checks 240 unique brackets, their step
sizes, matched trial counts and the reported mean differences. It uses
the Python standard library and reads only the saved table. It does not
rerun the decoder. Use the native endpoint examples to test decoding.
