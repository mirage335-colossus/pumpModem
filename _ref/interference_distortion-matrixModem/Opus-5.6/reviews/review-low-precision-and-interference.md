# Review: strong interference and low-precision arithmetic

27 December 2026 · evidence review under the
[research brief](research-brief.md) · no modem code was run or changed

Arithmetic: [script](scripts/review-low-precision-and-interference.py) ·
[output](scripts/review-low-precision-and-interference.out.txt). Its sections
A to I are cited as "output A" and so on. It emulates number formats. It is
not a run of the modem.

## 1. Findings

1. **The recorded live failures were not caused by low-precision
   arithmetic.** The JO-97 replays used the CPU receiver in FP32. Emulated
   FP32 needs a line about 130 dB above the noise in the sampled band before
   its error reaches a tenth of the noise floor `[simulated]`. The JO-97 line
   was near −4 to +4 dB on that scale `[derived]` (section 9).
2. **At the JO-97 line level, low precision would also have been harmless
   for FP16, bfloat16, INT8 and FP8.** Even INT4 samples with INT4
   coefficients would have lost roughly 0.1 to 0.2 dB `[simulated]`.
   A different mechanism is needed to explain that loss: exact arithmetic
   also leaks the line across neighbouring bins and scores it as energy.
3. **Low precision does fail at higher interference levels, and the levels
   are predictable.** With one scale per transform, error equal to 10% and
   100% of the noise power arrives at an interferer-to-noise ratio (whole
   sampled band) of about 62 and 72 dB for FP16 operands, 44 and 54 dB for
   bfloat16, 36.5 and 47 dB for INT8, 19 to 21 and 30 to 31 dB for FP8 E4M3,
   and 8 to 10 and 20 to 22 dB for INT4 `[simulated]`. Those limits barely
   depend on transform length.
4. **FP16 accumulation costs another 10 dB.** Summing in FP16 instead of
   FP32 moves the 10% point from about 62 to 50 to 54 dB `[simulated]`. The
   modem's Tensor Core routes accumulate in FP32 or INT32.
5. **The project's own Blackwell counterexample fits this account.** The raw
   FP16 matrix DFT agreed at 277 times noise RMS (48.8 dB) and lost the word
   at 2,769 times (68.8 dB) `[measured]`. The emulation predicts a loss of
   0.02 dB and 1.7 dB there. The recorded score fell by 1.84 dB.
6. **Rounding a strong line makes false lines, not only a raised floor.**
   Independent published measurements agree: a South African telescope
   channelizer rejected an FP16 FFT because averaging exposed harmonics near
   −75 dB `[measured]`. Noise added before rounding removes them. Quantised
   coefficients make the same kind of lines and input noise does not help
   those.
7. **What sets the scale decides which cure works.** An impulse should be
   clipped before the scale is chosen. A steady line should not: holding the
   scale on the noise and letting the line clip was worse than scaling to
   total power at 2, 3, 4 and 8 bits once the line exceeded the noise
   `[simulated]`.
8. **Published systems excise or equalise at higher precision and requantise
   afterwards.** CHIME and CHORD run the filter bank at up to 32+32 bits and
   send 4+4 bits onward after a per-channel gain. The uGMRT excises impulses
   on 8-bit samples before its FFT. This supports conditioning first and low
   precision second. None of these papers measured the order as a controlled
   comparison.
9. **In the current modem, interference mostly costs throughput on the
   guarded low-precision routes, not the word.** The guards hand rows to FP32
   once a line is moderately strong. By my restatement of the source code the
   matrix DFT routes withdraw at lower levels than their arithmetic requires
   (section 8).

## 2. Terms and method

**INR_in** is interferer power over noise power in the whole complex sampled
band. **INR_bin** is the same ratio in the interferer's own transform bin. For
an untapered N-sample transform and a line on a bin centre,
INR_bin = INR_in × N: +21.1 dB for 128 samples, +24.1 dB for 256, +27.1 dB
for 512 and +39.1 dB for 8,192.

**Error ratio** is mean arithmetic error power in a wanted bin over noise
power in that bin. If the error behaves as independent noise, 10% costs
0.41 dB and 100% costs 3.01 dB. Wanted bins lie more than three bins from the
interferer. Physical leakage cancels in the comparison, so it is not counted.

Assumptions of the emulation, all `[simulated]`:

- One constant line at random frequency and phase in complex white Gaussian
  noise. No fading, drift, impulses or second line unless stated.
- One scale per transform row, taken from the largest real or imaginary
  component. Integers use levels ±127 and ±7. Floating formats use a
  power-of-two scale that puts the peak in [0.5, 1).
- Direct sums unless "FFT" is stated. Zero padding does not change the
  error, because the padded samples are exact zeros.
- Two to 24 random trials per point and 10 to 24 bins (all wanted bins for
  the FFT rows). Expect about ±1 to 2 dB on a crossing, more at 8,192 samples.

## 3. Where low precision is used in the modem today

Read from source on 27 December 2026. "Exposed" means that a strong
interferer could change a result, or withdraw the route.

| Route | Arithmetic | How the input is scaled | Exposure |
|---|---|---|---|
| CPU FFT, sliding recurrence, coded-MFSK looks | FP32, some FP64 sums | Coarse search: by the row's median reference power ([receiver.cpp](../../../../src/matrix/receiver.cpp), `normalize`). Coded MFSK: each look to unit total energy **before** the transform ([coded_mfsk.hpp](../../../../src/matrix/coded_mfsk.hpp), `transform`), then each tone row to its own mean | None from arithmetic |
| Vulkan FFT, cuFFT | FP32 | Same as CPU after readback | None from arithmetic |
| Vulkan energy, coherent and MFSK scoring ([scoring_vulkan.cpp](../../../../src/matrix/scoring_vulkan.cpp) and its shaders) | FP32 | Receives power or complex rows that are already normalised. Checks that powers are finite and nonnegative. Does no scaling of its own | None from arithmetic |
| Vulkan rolling long-hold power, FFT | FP32, FP64 means | Median-derived floor, power clipped at 8 × floor. Refuses the batch if any bin exceeds 4,096 × floor | Guarded |
| Vulkan rolling long-hold power, Tensor Core ([long_power_tensor_shader.hpp](../../../../src/matrix/long_power_tensor_shader.hpp)) | Six FP32 stages, then FP16 16 × 16 products with FP32 accumulation. Each operand is an FP16 value plus an FP16 residual scaled by 2,048 | One power of two for each subgroup's tile of 256 values (16 leaves), from the tile's largest component, which lands in [1,024, 2,048) | Guarded as above, plus sampled CPU checkpoints |
| CUDA compensated matrix DFT ([projection_cuda.cu](../../../../src/matrix/projection_cuda.cu)) | Same factorisation: FP32 stages, FP16 pairs, FP32 accumulation | One power of two per 512-sample row, from the raw peak, before the FP32 stages | Explicit choice only. Row falls back to cuFFT |
| CUDA bounded INT8 matrix DFT (same file) | FP64 stages, 20-bit fixed point in three base-128 INT8 digits, exact INT32 products | One power of two per row, from the row's L1 norm, so nothing can clip | May be tried automatically on eligible warm groups. Falls back, and non-negative results are replayed exactly |
| CUDA fine-phase coherent product ([coherent_tensor.cpp](../../../../src/matrix/coherent_tensor.cpp)) | Plain FP16 operands, FP32 accumulation | No scaling in this stage. It rounds rows that are already median-normalised and radially clipped to amplitude √8 | Very low |

Three points follow.

- **"INT8" here does not mean eight-bit samples.** The bounded route carries
  20 fractional bits. Section 6's INT8 limits do not apply to it. They would
  apply to a future single-digit INT8 or INT4 projection.
- **The fine-phase FP16 product is protected by the clip.** No operand
  exceeds 9 dB above the noise floor, so rounding error sits about 65 dB
  below the noise `[derived]`. The protection depends on the FP32 projection
  and clip that come first.
- **The original raw FP16 matrix DFT, which lost a word, is no longer the
  shipped form.** The [recorded holdout](../../../../docs/matrix-modem.md#conditioned-tensor-core-dft-and-transform-assignment)
  now applies to history and to any new design that rounds raw input.

The [precision guide](../../../../docs/gpu-precision-controls.md) already
says that quantisation belongs after channel isolation. Its numbers describe
the retired Robust receiver and are not used here.

## 4. Coarse quantisation of a weak signal, with and without a line

### 4.1 Noise only

Price's review tabulates correlation efficiency at Nyquist sampling: 0.881 at
2 bits, 0.963 at 3, 0.988 at 4, 0.9965 at 5 and 0.9999 at 8, with the best
step falling from 0.995 to 0.031 standard deviations `[derived]`
([S1], opened). Thompson, Emerson and Schwab (2007) give the general formulas
and present step size as a compromise between sensitivity and voltage range
`[derived]` ([S2], abstract only). One-bit sampling loses 1.96 dB
([S3], opened). The repository already
[extends these to INT4 and FP4](../../../algorithms-matrixModem/Opus-5.5/07-matrix-hardware-and-precision.md#quantization-losses).

These figures assume Gaussian samples dominated by noise. A line breaks that
assumption.

### 4.2 With a continuous line

**Snapshot satellite-navigation receivers** (Calatrava and others, 2025,
opened, [S3]). In simulation with 120 ms snapshots, the jammer-to-noise ratio
visible after conversion saturates when the true ratio reaches 0, 12, 17 and
35 dB for 1, 2, 4 and 8 bits. The visible values are then about 0, 5, 12 and
33 dB `[simulated]`. Frequency-domain robust limiting gained 10, 20 and 35 dB
of tolerated jamming for 2, 4 and 8 bits with a continuous-wave jammer.
At 2 bits the jammer's power spread into harmonics. The authors warn that a
2-bit receiver can keep showing satellites while the carrier-to-noise ratio is
very poor, which they treat as false resilience.

**Adaptive 2-bit conversion** (Amoroso 1983; Amoroso and Bricker 1986).
Placing the magnitude threshold near the crest of a constant-envelope
interferer lets the wanted chips decide the output on a small, reliable
fraction of samples. The 1983 abstract claims better error rates than an ideal
linear correlator under a continuous wave and a loss within 0.6 dB in Gaussian
noise `[derived]` ([S4], abstract only). The 1984 conference version says the
gain is bounded mainly by the ratio of Gaussian to continuous-wave power
([S5], abstract only). The 1986 journal paper was not opened.

**This advantage should not be carried over to a DFT receiver.** A
direct-sequence correlator spreads the interferer over its output, so
suppressing the interferer is worth a great deal. A DFT already isolates a
steady line in a few bins. The converter then adds harmonics and mixing
products in the bins that were clean `[review inference]`.

**Emulation.** Weak tone in noise plus one line, I and Q sampled separately,
256 samples, low-leakage taper on both sides. The table gives loss in dB
against the same data unquantised, as mean bin / median bin `[simulated]`
(output D, about ±0.2 dB).

| Bits | Scale set on | No line | 0 dB | 10 dB | 20 dB | 30 dB |
|---:|---|---:|---:|---:|---:|---:|
| 1 | any | 2.0 / 2.0 | 3.5 / 3.6 | 10.3 / 9.0 | 19.8 / 14.5 | 29.7 / 21.2 |
| 2 | total power | 0.6 / 0.6 | 1.1 / 1.0 | 2.8 / 2.8 | 10.1 / 8.5 | 20.1 / 14.3 |
| 2 | noise only, line clips | 0.6 / 0.6 | 1.3 / 1.3 | 7.1 / 5.8 | 19.0 / 11.8 | 29.5 / 18.4 |
| 4 | total power | 0.1 / 0.0 | 0.1 / 0.1 | 0.5 / 0.6 | 2.9 / 2.8 | 9.4 / 8.2 |
| 4 | noise only, line clips | 0.0 / 0.1 | 0.2 / 0.2 | 4.5 / 3.3 | 17.4 / 9.0 | 29.1 / 15.4 |
| 8 | total power | 0.0 / 0.0 | 0.0 / 0.0 | 0.0 / 0.0 | 0.1 / 0.1 | 0.3 / 0.3 |
| 8 | noise only, line clips | 0.0 / 0.0 | 0.0 / 0.0 | 1.1 / 0.9 | 17.2 / 7.1 | 28.9 / 13.9 |

This is the capture effect of a limiter: the small-signal gain falls as the
line grows while the limiter's own products stay fixed relative to the line.
Extra bits do not help if the scale lets the line clip. Jones's 1963 analysis
of two signals in a hard limiter ([S6]) is the usual reference. It was not
opened, so no figure is taken from it.

### 4.3 Radio-astronomy converters and headroom

- Price states that interference, not the astronomical signal, now drives
  sampler word length, and that the step may be set wider than optimal to
  leave headroom `[documentation]` ([S1], opened).
- Ravi (2026) gives the linear limit of a b-bit sampler as
  (2^(b−1)/(kσ))² − 1. For 8 bits, a noise RMS of 10 counts and a margin of
  four standard deviations this is 9.2, so interference about ten times the
  noise power is the front-end limit he adopts `[derived]` ([S7], opened).
- The SKA-Low tile firmware asks for an ADC RMS of 15 to 30 counts and
  recommends about 19, balancing quantisation noise against clipping. Its FFT
  is sized for Gaussian noise, can overflow in the last stages on a
  monochromatic signal, and flags those channels `[documentation]`
  ([S8], opened).
- EVLA Memo 82 (Perley 2004) reportedly allows an 8-bit sampler a single
  interferer 33 dB above the noise, falling to 26 dB for five. ngVLA
  Electronics Memo 9 reportedly budgets 26 dB of interference headroom at
  8 bits. **Both are second-hand from search extracts.** The NRAO library
  returned "not found" to direct requests ([S9], [S10], not opened).

These systems accept interference 10 to 35 dB above the noise at 8 bits. That
is compatible with the INT8 limits in section 6, which describe arithmetic
error alone and have no clipping margin.

## 5. Error in finite-word transforms

### 5.1 Statistical laws

Weinstein's 1969 report ([S11], opened) derives and tests, for an N-point
radix-2 FFT with ν = log₂N and t-bit words:

| Source of error | Output error over output signal | Check in the source |
|---|---|---|
| Rounded coefficients, fixed point | (ν/6) · 2^(−2t) | Experiments within a factor of two `[measured]` |
| Rounded arithmetic, floating point | 0.42 ν · 2^(−2t) | Matches with randomised rounding. Sinusoids within 15% `[measured]` |
| Rounded arithmetic, fixed point with scaling at each stage | proportional to N | Half a bit per doubling `[measured]` |

For 1,024 points and −60 dB, fixed point needs 12-bit coefficients and 18-bit
data, sign included. Block floating point falls between fixed and floating.
For white input at N = 2,048 its error was about one eighth of the fixed-point
error in RMS terms.

**The error is relative to total output power.** That is the central fact for
interference. A strong line sets the signal term, so error rises decibel for
decibel with the line in every bin, including quiet ones.

The floating-point law predicts −60.0 dB for FP16 (t = 11) at 1,024 points.
Bergach (2026) measured 60.3 dB over 200 random trials ([S12], opened).
The emulation here reached 100% error at 62.6 dB for 256 points and 58.9 dB
for 8,192, against −61.0 and −58.8 dB predicted. Three independent routes
agree within about 2 dB.

Gentleman and Sande's worst-case bound grows with ν rather than √ν in RMS
terms, as reported by Weinstein (second-hand, [S13]). Higham's error analysis
gives a similar logarithmic worst case `[from memory, unverified]`. These
bounds are safe but loose. The bounded INT8 route uses this style of argument,
which explains its early withdrawal in section 8.

### 5.2 False lines

**Rounding error is not white when the input is nearly a pure line.**

- Weinstein already observed that a single-frequency input produces spurious
  peaks at multiples of its frequency when coefficients are rounded
  `[measured]` ([S11], opened).
- Pálfi and Kollár (2009) reproduced Welch's fixed-point study and then used
  noncoherently sampled sine waves. False peaks exceeded the white-noise
  model's 99.9% limit by up to 7 dB in block floating point and up to 15 dB in
  floating point. They can lie far from the input. Uniform noise of ±8 least
  significant bits added to the input removed them `[simulated]`
  ([S14], opened).
- Merry (2023) averaged many FP16 cuFFT outputs for a tone quantised to
  10 bits with proper dither. FP16 showed harmonics near −75 dB that FP32 did
  not. The dither fixed the input rounding but not the rounding inside the
  FFT. The MeerKAT channelizer therefore kept FP32 in the FFT
  `[measured]`, level read from the text ([S15], opened).
- Joo and Oppenheim (1988) wrote directly on coefficient quantisation and
  sinusoid detection ([S16]). Only the bibliographic record was reached.

Emulated strongest false line / mean error, in dB relative to the interferer
line, for a pure line on a bin centre `[simulated]` (output C):

| Format | Rounded | N = 128 | N = 256 | N = 1,024 | N = 8,192 |
|---|---|---:|---:|---:|---:|
| FP16 | input | −84 / −97 | −86 / −100 | −91 / −106 | −100 / −115 |
| FP16 | coefficients | −83 / −97 | −85 / −100 | −91 / −106 | not run |
| bfloat16 | input | −67 / −79 | −69 / −82 | −74 / −88 | −80 / −97 |
| INT8 | input | −59 / −71 | −62 / −74 | −67 / −80 | −68 / −89 |
| INT8 | coefficients | −58 / −71 | −58 / −74 | −66 / −80 | not run |
| FP8 E4M3 | input | −43 / −55 | −44 / −58 | −46 / −64 | −46 / −73 |
| INT4 | input | −34 / −46 | −35 / −49 | −36 / −55 | −35 / −64 |

The mean falls 3 dB per doubling, as white error should. The strongest line
stops falling for the coarse formats. A longer transform therefore does not
bury an INT4 or FP8 false line, while the noise per bin relative to the
interferer keeps falling.

Independent noise of half a step RMS before rounding lowered the strongest
averaged false line from −67 to −89 dB for INT8 and from −36 to −55 dB for
INT4 `[simulated]`. Receiver noise supplies this dither when it is at
least about half a step. That holds at low INR and stops holding when the line
sets the scale. For INT8 with the line at full scale, it fails above an INR_in
of about 45 dB. For INT4 it fails above about 20 dB `[derived]`.

**Why this matters after summing.** A false line at a fixed frequency adds a
constant bias to an energy sum over L looks, whose scatter falls as √L. The
bias equals one standard deviation at −12.5 dB relative to the bin noise for
320 looks and −18 dB for 4,000 looks `[derived]` (output F). A total error of
10% is therefore too generous for long words if it is concentrated in lines.
Hopping spreads the wanted tones over positions and dilutes this. Subtracting
each bin's mean over a word, as the long-hold route does, removes a constant
bias.

## 6. Dynamic-range budget

INR_in in dB at which error reaches **10% / 100%** of the noise floor
`[simulated]` (output A). Each row isolates one effect, with the rest in FP64.

| Format | Effect | N = 128 | N = 256 | N = 8,192 |
|---|---|---:|---:|---:|
| FP32 | whole FFT | 131 / 141 | 131 / 140 | 127 / 137 |
| FP16 | input samples | 64.6 / 73.6 | 64.8 / 73.7 | 64.5 / 73.2 |
| FP16 | coefficients | 67.6 / 78.2 | 66.3 / 76.0 | 66.8 / 73.9 |
| FP16 | input + coefficients | 62.7 / 72.2 | 62.3 / 72.1 | 61.7 / 71.9 |
| FP16 | accumulation, running total | 54.4 / 64.0 | 50.0 / 62.8 | 53.0 / 64.7 |
| FP16 | whole FFT | 53.0 / 63.5 | 51.4 / 62.6 | 49.2 / 58.9 |
| bfloat16 | input samples | 45.8 / 57.1 | 45.7 / 56.4 | 45.9 / 58.4 |
| bfloat16 | coefficients | 48.1 / 57.6 | 48.7 / 58.3 | 48.3 / 57.5 |
| bfloat16 | input + coefficients | 43.8 / 54.1 | 43.6 / 54.1 | 44.3 / 54.5 |
| bfloat16 | accumulation, running total | 36.1 / 46.0 | 32.8 / 43.0 | 32.9 / 40.5 |
| bfloat16 | whole FFT | 34.9 / 44.5 | 34.3 / 43.9 | 32.9 / 41.5 |
| INT8 | input samples | 39.7 / 49.9 | 39.3 / 49.6 | 39.4 / 49.3 |
| INT8 | coefficients | 39.6 / 50.1 | 41.5 / 50.0 | 43.1 / 49.4 |
| INT8 | input + coefficients | 36.9 / 46.6 | 36.5 / 47.3 | 36.4 / 47.5 |
| INT4 | input samples | 11.9 / 23.5 | 10.8 / 23.6 | 8.2 / 23.7 |
| INT4 | coefficients | 16.0 / 25.7 | 13.5 / 25.7 | 22.6 / 25.4 |
| INT4 | input + coefficients | 9.6 / 20.4 | 8.0 / 21.8 | 9.8 / 21.8 |
| FP8 E4M3 | input + coefficients | 19.6 / 31.0 | 19.4 / 29.8 | 21.3 / 30.7 |
| FP8 E5M2 | input + coefficients | 12.7 / 23.4 | 13.2 / 23.4 | 13.8 / 24.4 |

Integer products accumulate exactly in INT32 at these lengths, so INT8 and
INT4 have no accumulation row. FP8 accumulation was not emulated.

**Closed forms** `[derived]` (output B):

- Integer with top level L, scaled to the line: error ratio = INR_in/(6L²).
  This gives 39.9 / 49.9 dB for INT8 and 14.7 / 24.7 dB for INT4. The
  simulated INT4 10% point is lower because noise also raises the peak.
- Floating point with p significant bits: about 0.18 × 4^(−p) × INR_in per
  rounded operand. This gives 63.7 / 73.7 dB for FP16.

**At the transform output.** Add the bin gain from section 2. For a line on a
bin centre of a 512-sample untapered transform, and quoting the line above the
**median** bin as a spectrum display does, add 28.7 dB:

| Format, 512 samples | 10% error: line above median bin | 100% error |
|---|---:|---:|
| FP16 operands, FP32 accumulation | about 91 dB | about 101 dB |
| FP16 throughout | about 80 dB | about 91 dB |
| bfloat16 operands, FP32 accumulation | about 72 dB | about 83 dB |
| INT8 operands | about 65 dB | about 76 dB |
| FP8 E4M3 operands | about 48 dB | about 59 dB |
| FP8 E5M2 operands | about 42 dB | about 52 dB |
| INT4 operands | about 37 dB | about 51 dB |

These use the 256-sample limits, because the limits hardly change with length
`[derived]`. The [earlier repository table](../../../algorithms-matrixModem/Sol-6.2/mfsk-alternatives-practice-and-computation.md#quantization)
agrees where it overlaps: 0.40 dB for INT8 and 15.0 dB for INT4 at 40 dB,
with a scale for every 16 samples.

**Checks against published transforms.**

- Bergach finds FP8 FFTs reach only 14 to 20 dB signal-to-error ratio, and
  that FP16's exponent range fails before its precision when intermediate
  values are left unscaled `[measured]` ([S12], opened). One preprint on one
  device family.
- Hunhold and Gustafson (2025) call the 8-bit floating formats unsuitable for
  FFTs and find bfloat16 worse than FP16 `[measured]` ([S17], opened).
- Gunaratne and Bruce (2024) simulated the SKA-Mid correlator. FP16 with FP32
  inside the long inverse FFT kept more than 60 dB of dynamic range. Their
  earlier study found that bfloat16 did not meet the required response
  `[simulated]` ([S18], opened; the bfloat16 study is second-hand).
- White and others (2022) ran a pulsar search with bfloat16 convolutions. All
  peaks stayed within 3% of the FP32 signal-to-noise ratio, at about 1.6 times
  the speed. They kept the sensitive transform in FP32 `[measured]`
  ([S19], opened). Low precision is acceptable where the input is already
  whitened.

## 7. Where the scale is chosen

### 7.1 What one outlier does

Neural-network quantisation meets the same problem and has published more
direct comparisons than signal processing has.

- SmoothQuant reports activation outliers about 100 times larger than most
  values. With one scale per tensor, ordinary channels keep only 2 to 3
  effective levels out of 256 `[measured]` ([S20], opened).
- LLM.int8() finds that about 0.1% of feature dimensions carry the outliers,
  computes those in 16 bits and the rest in 8 bits, and adds the results. It
  also notes that smaller blocks confine an outlier's damage `[measured]`
  ([S21], opened).
- Wu and others (2020) compare calibration rules on 19 networks. Scaling to
  the maximum took Inception v4 from 79.71% to 0.12% accuracy. Clipping at the
  99.99th percentile restored 79.63%. Clipping at 99.9% was too aggressive for
  most networks, taking BERT from 91.01% to 26.18%. No single rule won
  everywhere `[measured]` ([S22], opened).

The structural lesson transfers, not the thresholds: rare large values must be
separated, not averaged into the scale, and the clip point needs checking for
each input type `[review inference]`.

### 7.2 An impulse and a line need opposite treatment

Loss in dB for one impulse in a 256-sample block, against noise alone in exact
arithmetic `[simulated]` (output D2, about ±0.2 dB):

| Format and scale | 20 dB | 30 dB | 40 dB |
|---|---:|---:|---:|
| Exact arithmetic, impulse left in | 1.43 | 6.91 | 16.0 |
| INT8, scaled to the largest component | 1.26 | 6.87 | 16.1 |
| INT8, clipped at 3 × component RMS | 0.21 | 0.15 | 0.08 |
| INT4, scaled to the largest component | 2.34 | 26 | 72 |
| INT4, clipped at 3 × component RMS | 0.15 | 0.24 | 0.22 |

(Level is impulse sample power over mean noise power.)

- **INT8 adds nothing to the damage an impulse does in exact arithmetic.**
  The impulse has to go in any case.
- **INT4 scaled to the peak falls into a dead zone.** Noise and signal both
  round to zero. The large numbers mean that the signal is gone.
- **Clipping repairs both** because it touches one sample in 256.

For a steady line, clipping touches most samples and creates harmonics
(section 4.2). A line has to be removed or attenuated in frequency, or given
its own headroom.

### 7.3 Granularity

| Scale unit | A line | An impulse | A burst |
|---|---|---|---|
| Whole tensor or long batch | Fixed loss in all rows | One event damages every row | Damages quiet rows |
| One transform row | As in section 6 | Confined to one look | Confined to the looks it covers |
| 16-sample block | Little gain: a constant line is in every block | Confined to 16 samples | Good confinement |
| One frequency bin over time, after a transform | Confined to its own bins | Spread by the transform first | Partly confined |

`[review inference]`. The last row is what the radio-astronomy correlators in
section 8.1 use. In the modem, the long-hold Tensor route scales 256-value
tiles after six FP32 stages, so an interferer raises the scale only in the
leaves it reaches. The CUDA route scales the whole row first, and relies on
the FP16 residual for precision.

### 7.4 Split operands

Ootomo and Yokota, Sorna and others, and Fasi and others support representing
a value as a rounded part plus a scaled residual. The repository
[already reviews them](../../../algorithms-matrixModem/fsk-gpu-routing.md#conditioning-a-tensor-core-projection).
They were not reopened here.

Emulated for a plain 256-sample sum with FP16 pairs and FP32 accumulation, the
error was −81, −62, −36 and −23 dB relative to the noise floor at INR_in of
60, 80, 100 and 120 dB `[simulated]` (output G). **Pairs move the 10% point
from about 62 dB to beyond 120 dB, at three products instead of one.** The
modem's factored version sums only 32 real products at a time, so it should do
at least as well `[review inference]`.

## 8. Conditioning first, low precision second

### 8.1 Published receivers

| System | Before excision or equalisation | After | What it shows |
|---|---|---|---|
| CHORD, following CHIME ([S23], opened) | 32+32-bit FFT output | Per-channel gain, then 4+4 bits clipped at ±7 | The authors argue that wide words are needed inside the FFT because interference occupies few bins, and that contaminated bins need no precision because they are discarded `[documentation]` |
| uGMRT ([S24], opened) | 8-bit time samples, robust threshold at 3σ, flagged samples replaced by digital noise | FFT and correlator | Applied before the FFT, since an impulse spreads over all channels afterwards. Pulsar signal-to-noise ratio rose from 60 to 240 in one test `[measured]`. Replaced samples were 5%, 3%, 1% and 0.5% in bands 2 to 5. It does not address narrow lines |
| Deep Synoptic Array ([S7], opened) | 4-bit complex channel samples, unpacked to float | Flags from spectral kurtosis and median tests | **A counterexample.** Detection runs after 4-bit transport, because the filter bank has already isolated the channels |
| Snapshot navigation receivers ([S3], opened) | 2, 4 or 8 bits into the robust limiter | Correlation | The gain from excision grows with input word length |
| LLM.int8() ([S21], opened) | Outliers kept in 16 bits | The rest in 8 bits | An alternative to removal: route the outliers to a wider path |

The searches did not find a navigation receiver paper that excises at 12 to
14 bits and then requantises to 2 or 3, though the pattern is commonly
described that way `[from memory, unverified]`.

Mena-Parra and others (2018) add a caution. Quantising to 4+4 bits biases
correlations when the level is far from optimal or the inputs are strongly
correlated ([S25], opened). They leave interference outside their scope.

### 8.2 What the present guards do under interference

Restated from source `[derived]` (output E), for 512 samples:

- **Long-hold routes.** The batch goes to the CPU when any bin exceeds
  4,096 × the median-derived floor. That is 36.1 dB above the mean noise bin,
  or 9 dB INR_in for a line on a bin centre. The FFT and Tensor routes share
  this guard.
- **Matrix DFT routes.** A row goes to cuFFT when its median reference
  amplitude is too small against an error budget that grows with the row's L1
  norm and with the square root of exposure (tones × cells). In my model a row
  stays on the matrix route only for an exposure below:

  | INR_in | Compensated FP16 | Bounded INT8 |
  |---:|---:|---:|
  | no line | about 1,100 | about 810 |
  | 0 dB | about 520 | about 550 |
  | 10 dB | about 80 | about 55 |
  | 20 dB | about 9 | about 9 |
  | 30 dB | never | never |

The emulated error of FP16 pairs is negligible at 30 dB. **The guards protect
the result and give up the speed early.** This matches the recorded trial in
which 64 of 128 rows went through cuFFT under a 100 dB blocker and both routes
recovered the word. Removing a line before projection would keep more rows on
the fast route. That is a capacity argument, separate from sensitivity
`[review inference]`.

## 9. What this says about the live losses

**Level of the JO-97 line.** The [interference record](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/interference.md)
puts the strongest bin about 30 dB over the median in half-second windows
`[measured]`. The brief gives roughly 25 dB for 64 ms windows. For 512 samples
and an on-centre line, 25 dB converts to an INR_in of −3.7 dB. A Hann window
raises that to about −2 dB. If noise fills only the SSB passband, the ratio
against actual noise power is up to about 4 dB higher. The plausible range is
−4 to +4 dB `[derived]`.

At that level:

| Mechanism | Size | Can it explain a lost message? |
|---|---|---|
| FP32 rounding (the arithmetic actually used) | more than 120 dB below the noise | No |
| FP16 operands, had they been used | about 67 to 71 dB below | No |
| INT8 operands | about 38 to 41 dB below | No |
| INT4 operands | about 13 to 16 dB below, 0.1 to 0.2 dB loss | No |
| **Leakage in exact arithmetic** | at or above the noise within ±5 bins of 15.6 Hz, above 10% within ±15 bins (about ±230 Hz), for a line at half-bin offset | Possibly, in part |
| **The line scored as signal energy** | its raw power, clipped where the route clips | Likely, in part |

(Row 1 `[derived]`, rows 2 to 4 `[simulated]` in output A2, row 5 `[derived]` in output H, last
column `[review inference]`.)

The field windows also showed the line neighbourhood 5.5 dB **stronger** than
the tone neighbourhood before whitening, and 8.4 dB weaker after it
`[measured]`. That is a contrast problem between two resolved signals, and
arithmetic plays no part in it.

**The effect of unit-energy looks.** Coded MFSK scales each look to unit total
energy before its transform. For a steady line this divides wanted tone and
noise alike, so it does not change their ratio. It matters if the interferer
varies from look to look, since looks then carry unequal weight
`[review inference]`. The brief describes it as lowering the gain on the
wanted tone. That is true, but it is not a sensitivity loss by itself.

**ADPCM audio is a real low-precision stage ahead of the modem.** Public web
receivers may send 4-bit ADPCM. Its step follows total power. Emulated with
IMA rules and an approximate step table at 12 kHz, codec error in 400 to
2,600 Hz relative to the noise was `[simulated]` (output I):

| Noise shape | No line | 0 dB | 10 dB | 20 dB | 30 dB |
|---|---:|---:|---:|---:|---:|
| White to 6 kHz | −14.8 | −13.5 | −11.1 | −5.1 | +4.0 |
| 300 to 2,700 Hz only | −24.4 | −23.0 | −18.3 | −10.1 | −0.4 |

At the JO-97 level this costs about 0.2 dB or less. **For a line 20 to 30 dB above
all the noise it would raise the floor by 0.4 to 5.5 dB, and no later filter
can undo that.** Here INR is measured against real audio noise power. The
receiver software's exact codec was not checked.

## 10. What the evidence favours or rules out

All `[review inference]`, with the conditions stated.

**Favoured**

- Remove or attenuate a persistent line in FP32 once per stream, then choose
  the low-precision scale. Published practice supports the order, and section
  6 gives the residual that each format tolerates.
- Budget by residual level. Bringing a line below about 0 dB INR_in keeps INT4
  error within about 2 dB of its noise-only value of −17 dB. Bringing it below about 25 dB
  keeps INT8 error under 1%. FP16 operands with FP32 accumulation need no help
  below about 50 dB.
- Treat impulses before scaling, in time, by clipping, blanking or
  replacement. Treat lines in frequency.
- Accumulate in FP32 or INT32.
- Record how often each guard withdraws a route. Under interference that
  count is a capacity measurement.

**Ruled out, or not supported**

- Dropping low precision because of the live losses. Those runs were FP32.
- Assuming that a wider format would have rescued JO-97.
- Hard clipping as a general cure. It suits impulses and harms weak tones
  beside a strong line.
- Quantising raw input to INT4 or FP8 ahead of any conditioning in an unknown
  radio environment.
- Treating error as white when a strong line is present and hundreds of looks
  are summed.

**A caution.** A filter that whitens every bin also lifts bins that held only
rounding error. If low precision ran first, whitening would raise that error
together with the noise. The order therefore matters in both directions.

Better arrangements may exist. Routing outlier bins to a wider path, as
LLM.int8() does for features, was not found in the receivers read here.

## 11. What this review does not establish

- The cause of any particular lost message. It only shows that arithmetic is
  an implausible cause at the recorded line level.
- Sensitivity of any modem route. Nothing here ran the modem, a GPU or real
  Tensor Core accumulation, whose internal alignment is not public.
- Behaviour with several lines, drifting lines, modulated or broadband
  interference, or fading. Several lines raise the peak further than one line
  of equal total power.
- The guard levels as exact values. The model used white noise in the whole
  band and 12 trials per level.
- Any FP4 (E2M1) figure beyond the repository's earlier table.
- The behaviour of analogue stages. AGC, SSB filters, receiver overload and
  USB audio clipping lie outside this scope and cannot be repaired by digital
  precision.
- Whether the machine-learning calibration thresholds suit radio signals.

## 12. Searches not run

Fifteen searches were used. Not searched, for lack of budget:

- Van Dierendonck, Betz and Borio on converter loss under interference, beyond
  what [S3] cites. ALMA correlator memos on 2-, 3- and 4-bit requantisation.
- Companding or logarithmic converters against interference.
- Error-feedback or noise-shaped requantisation, which could move error away
  from the wanted band.
- Deliberate dither on Tensor Core operands, and randomised coefficient
  rounding.
- Published measurements of INT8 or FP8 matrix DFTs on real signals with
  blockers. The searches that were run did not find one.

## 13. Sources named but not opened

- Amoroso and Bricker 1986 ([S5]), Jones 1963 ([S6]), Welch 1969, Oppenheim
  and Weinstein 1972, Gentleman and Sande 1966 ([S13]), Joo and Oppenheim 1988
  ([S16]).
- Hegarty 2011, "Analytical Model for GNSS Receiver Implementation Losses",
  *Navigation* 58(1):29–44, [doi:10.1002/j.2161-4296.2011.tb01790.x](https://doi.org/10.1002/j.2161-4296.2011.tb01790.x).
  It models a uniform quantiser with interference of arbitrary spectrum, by
  its search extract. The public MITRE copy refused access.
- A French laboratory study extending Hegarty's model to many interferers
  ([hal-01512447](https://hal-enac.archives-ouvertes.fr/hal-01512447v1)). The
  site refused automated access.
- EVLA Memo 82 ([S9]), ngVLA Electronics Memos 8 and 9 ([S10]).
- Higham, *Accuracy and Stability of Numerical Algorithms*.

## 14. Contradictions and doubts

- **FP16 FFT accuracy is quoted as both 35 dB and 60 dB.** tcFFT reports a mean
  relative error of 1.76% ([S26], opened), which others convert to 35 dB. Its
  metric averages the relative error of each bin, so small bins dominate.
  Bergach's 60 dB is a power ratio. The power ratio is the one that predicts
  damage from a line. Bergach also quotes about 30 dB for bfloat16, against
  about 42 to 44 dB in this emulation. That gap is unresolved. Different
  metrics or truncation could account for it.
- **Adaptive 2-bit converters claim a gain under continuous waves, and this
  emulation shows only losses.** The reference differs: a spreading correlator
  in one case, a DFT that already isolates the line in the other.
- **Clipping is recommended in machine learning and harmful here for lines.**
  It works on rare outliers. A steady line is not rare.
- **Low bit depth can look helpful.** Calatrava and others
  show more satellites detected at 2 bits without excision, then warn that the
  signal quality does not support it.
- **On the brief.**
  - It asks for filtering before low precision, and calls overwhelmed low
    precision a possible cause. The evidence supports the first request. It
    contradicts the second for the recorded passes.
  - The brief describes the energy rows as centred and scaled by their own
    variance and some looks as scaled to unit power. Both exist in coded MFSK.
    The ordinary coarse search instead normalises by the row **median**, which
    a single line barely moves.
  - The line level of 25 dB is relative to one 64 ms bin. It is close to 0 dB
    when referred to the whole band. Reading it as "the interferer is 25 dB
    above the noise" would overstate the arithmetic stress by about 29 dB.
- **Weak points of this review.** The emulated thresholds use few trials. The
  guard model is mine and was not checked against the running code. The ADPCM
  table is approximate.

## 15. Sources

DOIs were seen on the source itself or in the Crossref registry on
27 December 2026.

- [S1] D. C. Price, "Spectrometers and Polyphase Filterbanks in Radio
  Astronomy", 2016, revised 2018. [arXiv:1607.03579](https://arxiv.org/abs/1607.03579). Opened.
- [S2] A. R. Thompson, D. T. Emerson, F. R. Schwab, "Convenient formulas for
  quantization efficiency", *Radio Science* 42(3), 2007.
  [doi:10.1029/2006RS003585](https://doi.org/10.1029/2006RS003585). Abstract only.
- [S3] H. Calatrava, A. Gusi-Amigó, F. Melman, P. Closas, "Robust Interference
  Mitigation in GNSS Snapshot Receivers", *NAVIGATION* 72(2), 2025.
  [doi:10.33012/navi.699](https://doi.org/10.33012/navi.699). Opened.
- [S4] F. Amoroso, "Adaptive A/D Converter to Suppress CW Interference in DSPN
  Spread-Spectrum Communications", *IEEE Trans. Communications*
  31(10):1117–1123, 1983. [doi:10.1109/TCOM.1983.1095753](https://doi.org/10.1109/TCOM.1983.1095753).
  Abstract only, from an [index record](https://manuscript.isc.ac/Inventory/49/769844.htm).
- [S5] F. Amoroso, "Performance of the Adaptive A/D Converter in Combined CW
  and Gaussian Interference", MILCOM 1984, 539–544,
  [doi:10.1109/MILCOM.1984.4794909](https://doi.org/10.1109/MILCOM.1984.4794909), abstract only from an
  [index record](https://search.isc.ac/inventory/49/2900927.htm). Journal version: F. Amoroso, J. L.
  Bricker, *IEEE Trans. Communications* 34(3):209–213, 1986,
  [doi:10.1109/TCOM.1986.1096517](https://doi.org/10.1109/TCOM.1986.1096517), not opened.
- [S6] J. J. Jones, "Hard-limiting of two signals in random noise", *IEEE
  Trans. Information Theory* 9(1):34–42, 1963.
  [doi:10.1109/TIT.1963.1057797](https://doi.org/10.1109/TIT.1963.1057797). Not opened.
- [S7] V. Ravi, "Detection and excision of radio-frequency interference in
  radio arrays", 2026. [arXiv:2611.01308](https://arxiv.org/abs/2611.01308). Preprint, opened.
- [S8] G. Comoretto and others, "The Signal Processing Firmware for the Low
  Frequency Aperture Array", 2020. [arXiv:2002.10307](https://arxiv.org/abs/2002.10307). Opened.
- [S9] R. Perley, EVLA Memo 82, 2004.
  [NRAO address](https://library.nrao.edu/public/memos/evla/EVLAM_82.pdf). Second-hand from a search extract.
- [S10] ngVLA Electronics Memos [8](https://library.nrao.edu/public/memos/ngvla/NGVLAE_08.pdf)
  (R. Selina, O. Yeste Ojeda, 2021) and
  [9](https://library.nrao.edu/public/memos/ngvla/NGVLAE_09.pdf). Second-hand from search extracts.
  *(Link check, 27 December 2026: the three NRAO addresses in S9 and S10 returned
  "not found". The memos were never opened in this pass.)*
- [S11] C. J. Weinstein, "Quantization Effects in Digital Filters", MIT Lincoln
  Laboratory Technical Report 468, 1969.
  [PDF](https://www.ll.mit.edu/sites/default/files/publication/doc/quantization-effects-digital-filters-weinstein-tr-468.pdf).
  FFT chapter opened. Related and not opened: P. D. Welch, "A fixed-point fast
  Fourier transform error analysis", 1969,
  [doi:10.1109/TAU.1969.1162035](https://doi.org/10.1109/TAU.1969.1162035); A. V. Oppenheim, C. J.
  Weinstein, "Effects of finite register length in digital filtering and the
  fast Fourier transform", *Proc. IEEE* 60(8):957–976, 1972,
  [doi:10.1109/PROC.1972.8820](https://doi.org/10.1109/PROC.1972.8820).
- [S12] M. A. Bergach, "Range, Not Precision: Block-Floating-Point
  Half-Precision FFT and SAR Imaging on Apple Silicon", 2026.
  [arXiv:2605.28451](https://arxiv.org/abs/2605.28451). Preprint, opened.
- [S13] W. M. Gentleman, G. Sande, "Fast Fourier Transforms", Fall Joint
  Computer Conference, 1966, 563.
  [doi:10.1145/1464291.1464352](https://doi.org/10.1145/1464291.1464352). Second-hand from [S11].
- [S14] V. Pálfi, I. Kollár, "Limitations of the noise model of roundoff for
  the FFT", *Periodica Polytechnica Electrical Engineering* 53(3–4):179–185,
  2009. [doi:10.3311/pp.ee.2009-3-4.09](https://doi.org/10.3311/pp.ee.2009-3-4.09). Opened.
- [S15] B. Merry, "Efficient channelization on a Graphics Processing Unit",
  2023. [arXiv:2303.09886](https://arxiv.org/abs/2303.09886). Opened.
- [S16] T. H. Joo, A. V. Oppenheim, "Effects of FFT coefficient quantization on
  sinusoidal signal detection", ICASSP 1988, 1818–1821.
  [doi:10.1109/ICASSP.1988.196975](https://doi.org/10.1109/ICASSP.1988.196975). Not opened.
- [S17] L. Hunhold, J. Gustafson, "Spectral Methods via FFTs in Emerging
  Machine Number Formats", 2025. [arXiv:2504.21197](https://arxiv.org/abs/2504.21197). Opened.
- [S18] T. K. Gunaratne, N. Bruce, "Evaluating Low-Precision Floating-Point
  Formats for Next-Generation Radio Telescope Correlators and Beamformers",
  RFI 2024, [PoS(RFI2024)024](https://pos.sissa.it/471/024). Opened.
- [S19] J. White and others, "Bits missing: Finding exotic pulsars using
  bfloat16 on NVIDIA GPUs", 2022. [arXiv:2206.12205](https://arxiv.org/abs/2206.12205). Opened in part.
- [S20] G. Xiao and others, "SmoothQuant", 2022, revised 2024.
  [arXiv:2211.10438](https://arxiv.org/abs/2211.10438). Opened in part.
- [S21] T. Dettmers and others, "LLM.int8()", 2022.
  [arXiv:2208.07339](https://arxiv.org/abs/2208.07339). Opened in part.
- [S22] H. Wu and others, "Integer Quantization for Deep Learning Inference:
  Principles and Empirical Evaluation", 2020.
  [arXiv:2004.09602](https://arxiv.org/abs/2004.09602). Opened, Table 5.
- [S23] I. Hendricksen and others, "Architecture and validation of the CRS
  F-Engine for the CHORD radio telescope", 2026.
  [arXiv:2607.01625](https://arxiv.org/abs/2607.01625). Preprint, opened.
- [S24] R. Kale and others, "Real-time Broadband RFI Excision for the Upgraded
  GMRT", NCRA Technical Report R1401, 2020.
  [arXiv:2506.17131](https://arxiv.org/abs/2506.17131). Opened. Earlier:
  K. D. Buch and others, 2017, [arXiv:1710.08576](https://arxiv.org/abs/1710.08576).
- [S25] J. Mena-Parra and others, "Quantization bias for digital correlators",
  2018. [arXiv:1803.04296](https://arxiv.org/abs/1803.04296). Opened in part.
- [S26] B. Li, S. Cheng, J. Lin, "tcFFT: Accelerating Half-Precision FFT
  through Tensor Cores", 2021. [arXiv:2104.11471](https://arxiv.org/abs/2104.11471). Opened in part.
