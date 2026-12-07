# Dense Audio Cable APSK bit metrics

An equal-label, single-carrier APSK geometry can improve finite-code margin
for very dense Audio Cable even when the achievable rate under independent
Gaussian noise improves only modestly. An extra bit-metric margin can make a
300 kbit/s waveform more plausible. It does not increase the scheduled rate of
a given constellation and code, and these results do not qualify an automatic
APSK preset.

## Theoretical calculation

The standalone [C++20 calculation](fast_cable_apsk_bit_metric.cpp) compares
uniform Gray square QAM and concentric APSK at 20 and 22 bits per symbol. APSK
has a fixed one-to-one mapping from every binary label to a valid point. Each
annulus uses reflected Gray code in polar coordinates. Successive annuli from
the outside have half the remaining point count, so their power-of-two label
prefixes partition the complete code space. Angular density follows the local
ring aspect ratio rounded to a power of two, and radial quantiles follow a
unit-disc truncated complex Gaussian. A zero truncation parameter gives a
uniform disc. The finite set is normalized to exact unit mean power. This is
one structured family of feasible shapes. A gain found here gives no bound
on the best arbitrary label geometry.

The clipped max-log metric minimizes squared Euclidean distance. Within a
ring group, a constrained angular choice projects the received sample to a
single ray, then a nearest legal radius determines its distance. The radial
or angular Gray bit's nearest alternatives are found from its run boundaries.
An annulus is skipped when its radial distance alone exceeds the best point's
cost by more than the 24-LLR clipping range. The program first checks 16,000
sample/shape pairs at 256 points against full point enumeration. Soft metrics
have the same unit scale in both signal families. [Achievable bit-metric
rates](https://arxiv.org/abs/1709.10393) · [Geometry and bit mappings](https://arxiv.org/abs/1912.05638) ·
[Polar geometric shaping](https://arxiv.org/abs/1802.10022).

The [retained values](fast_cable_apsk_bit_metric.tsv) use 120,000 matched draws
per condition with seed 33701. The additive phase fixture uses the marginals
of a Wiener bridge with .5°/√s and 22.445845 ms between ideal pilot endpoints.
Independent .00015 RMS fractional gain error is an explicit sensitivity
assumption. The symbol fixtures do not preserve the temporal correlation of
physical residuals. An additional equal-symbol-peak comparison normalizes both
shapes to the same maximal point radius. This is separate from PCM crest with
pulse shaping and does not establish playback headroom.

| 65 dB additive background, 22-bit order | QAM | APSK, truncation 1.6 | APSK, truncation 2.3 |
| --- | ---: | ---: | ---: |
| AWGN only, equal mean power, bits/symbol | 21.05 | 21.21 | 21.21 |
| AWGN and modeled phase/gain, equal mean, bits/symbol | 20.095 | 20.408 | 20.430 |
| AWGN and modeled phase/gain, equal mean, hard bit errors | 2.40% | 1.81% | 1.78% |

The corresponding case at 20 bits with phase/gain gives 19.669 bits/symbol
for square QAM and 19.811 for the 1.6 APSK geometry. At 17,107.84 baud, the
observed 22-bit shape benefit of about .31 bits per complex symbol corresponds
to roughly 5.3 kbit/s of ideal bit-metric margin. A sampled native RRC crest test
with 60,000 independent symbols, carrier 9075 Hz, 2% rolloff, and equal mean
symbol energy found that the 1.6 shape's 99.99th-percentile real PCM crest
relative to RMS improved by 0.13 dB at 44.1 kHz and worsened by 0.15 dB at
48 kHz. These short traces do not qualify deterministic peak power.
[PCM crest comparison](../../local-evidence/fast-cable-apsk/pcm-peaks.tsv).

## Complete native waveform limits

The 1.6 shape was compared at source revision `5864902e8b2cea9802c85c37e6d25ac80d6085ae`
with canonical single-carrier timing, line coding, masks and terminal checks.
The experimental native probe gave APSK a separate locally configured profile
identity. As a result, its independently keyed labels differ from QAM even
with matched source, noise and clock setup. This is an experimental identity
with no supported production option. Both receiver arms were compiled from
the same source and executed as a pair.

With 8192 bytes, 44.1 kHz, 70 dB additive noise, a measured shared-path
response and +99 ppm modeled clock error, the 22-bit rate-8/9 test lost 25/32
LDPC frames in square QAM and 1/32 in APSK. Both verified the terminal. Complete
receiver processing took 0.473 and 0.333 seconds per observed second on the
local machine. The opposite-clock flat controls recovered authenticated
exact bytes, with no lost LDPC frames in either arm.

Fresh 256 KiB holdouts with the fixed 17.45 kHz band at 70 dB and rate 6/7
lost 16/64 frames for the +99 ppm measured response. The −98 ppm conservative
response recovered every byte and authenticated with no lost frames. At
70.6 dB and rate 8/9 both fixed-band holdouts lost 16/64 frames. Inspection of
the positive-offset failure shows that all 16 failures occurred in coding
row zero. That row had 1,037,036 nonzero bit observations and consumed 800
LDPC iterations. Each subsequent row decoded successfully. The first row
contained unusable bit evidence. The precise mechanism remains unresolved.

A wider 250–18,350 Hz candidate at 71 dB and rate 6/7 would estimate 301.49
kbit/s for 50 MB. Through the measured response it failed all 64 LDPC frames,
and through the conservative response it missed acquisition. The earlier
fixed-band result and the failed wider run keep this geometry experimental.
[Native waveform comparisons](../../local-evidence/fast-cable-apsk/native-paired.jsonl) ·
[Holdouts](../../local-evidence/fast-cable-apsk/native-holdout.jsonl) ·
[First row trace](../../local-evidence/fast-cable-apsk/native-row-diagnostic.log).

A later paired check kept the trusted-pilot equalizer safeguard and tested a
first-DATA noise estimate from the equalized held marker suffix. It replayed
the same 70.6 dB rate-8/9 fixtures with both settings in one scratch binary.
The estimate changed from 1.397e−5 to 2.313e−7 at +99 ppm and from 7.916e−6
to 3.647e−7 at −98 ppm. The positive-offset case lost the same 16 first-row
frames. The negative-offset case improved from 16 to 9 first-row failures.
Every variant acquired and verified the terminal. The later rows decoded in
both variants, and neither setting recovered the exact authenticated file.
This isolates a variance contribution in the conservative response while
leaving its first-row reception failure unresolved.
[Matched receiver-variance comparison](../../local-evidence/fast-cable-apsk/joint-cold.jsonl).

## Follow-up at 24 bits per symbol

A later trial used the 2.3 shape at 24 bits over the same 17.45 kHz cable
band. It fitted radial and tangential likelihoods to pilot evidence and
matched pulse-shaped crest against 22-bit QAM with 0.52 dB of additional
APSK backoff. Resampled held DATA residuals from the 44.1 kHz shared
audio route gave about 21.24 bit-metric bits/symbol for APSK and 20.95 for
24-bit square QAM. The fixture preserves radius-dependent residuals but
does not preserve their temporal correlations. Rate 6/7 exceeded the
decoding margin under both response and clock-offset holdouts. Rate 5/6
recovered those holdouts and exact authenticated 26 MB in the subsequent
physical loopback. The shipped waveform is the explicit cable-only 24-bit
option. It is a different constellation and wire identity from the older
22-bit experiments above.
[Measurement provenance and sensitivity](../../local-evidence/fast-cable-expected-apsk/README.md) ·
[Physical validation](../../docs/validation.md#fixed-24-bit-cable-apsk).

## Matched PCM crest across densities

The [multidensity calculation](fast_cable_multidensity_bound.cpp) compares
equiprobable Gray square and rectangular QAM with aligned-ring APSK from
12 to 26 bits per symbol. It measures the 99.99th-percentile crest of the
real pulse-shaped waveform on 36,000 independent symbols per shape at each
of 44.1 and 48 kHz. The pulse is the native 2% rolloff RRC at 17,107.84
symbols/s. Each comparison adopts the larger crest difference of the two
rates, relative to the corresponding automatic QAM design. The temporary
crest estimate depends on the sampled tail and is not a clipping bound.
Dense APSK gain can disappear if only equal mean power is compared because
stronger Gaussian shaping can have a higher real PCM crest. This follows
the joint crest and phase-noise design question in the recent single-carrier
study, whose radio results use a different channel and much lower order.
[Marasinghe et al., phase noise and geometric shaping](https://arxiv.org/abs/2311.12433).

The 40, 50 and Baseline rows use model reference SNRs of 35.93, 45.36 and
53.73 dB, the decision algorithm's effective noise budgets at the time of
the comparison. They include a modeled 0.5°/√s pilot-interpolation phase
bridge and 0.015% RMS fractional gain variation. The smaller added terms
make the screen slightly more conservative because the starting budgets
already contain a residual-error allowance. The Tested row resamples
radial and tangential residuals from held groups in the saved 44.1 kHz
physical trace. The nominal 70.6 dB label identifies the physical link.
The resampled symbol errors include hardware and tracking residuals and
give effective SER near 65 dB. Separated draws destroy correlations over
time. Expanded noise, filter, acquisition and LDPC trials therefore need
the native receiver. The calculated bit-metric decoding (BMD) rates can
reject a candidate whose requested code rate already needs more evidence
than this approximate channel supplies. A positive modeled margin is
unqualified until whole codewords survive the weaker route and clock cases.
[Bit-metric information-rate methods](https://arxiv.org/abs/1709.10393) ·
[Physical DATA trace provenance](../../local-evidence/fast-cable-expected-apsk/README.md).

| Expected row | QAM reference width and code | APSK candidate | Matched amplitude | Calculated BMD | Code input bits per symbol |
| --- | --- | --- | ---: | ---: | ---: |
| 40 dB | 12 bits, 8/9 | 13 bits, truncation 1.0, 6/7 | 0.12777 | 11.488 | 11.143 |
| 50 dB | 16 bits, 5/6 | 17 bits, truncation 1.6, 5/6 | 0.11999 | 14.532 | 14.167 |
| Baseline | 18 bits, 8/9 | 19 bits, truncation 1.6, 8/9 | 0.12499 | 17.428 | 16.889 |
| Tested | 22 bits, 8/9 | 23 bits, truncation 1.0, 8/9 | 0.26713 | 21.195 | 20.444 |

Even-width comparisons explain why the odd orders are interesting.
At 40 dB, 14-bit APSK at its best reaches 11.346 bits per symbol, compared
with 11.361 for 14-bit QAM. At 50 dB, 18-bit APSK reaches 14.441, compared
with 14.143 for 18-bit QAM. The corresponding 20-bit Baseline values are
17.416 and 17.099. At Tested, 24-bit APSK at truncation 1.6 reaches 21.252,
near 21.234 for the qualified 2.3 crest setting. The 26-bit candidate
reaches at most 20.921 and rate 5/6 would require 21.667 before framing.
The 24-bit 6/7 results from the native impairment tests above show that
even margins above half a bit per symbol can disappear under correlated
receiver errors. The odd orders adjust offered rate without relying on
that higher punctured code rate at every noise level.

At the same odd widths, the rectangular QAM controls achieved 10.788,
13.666, 16.632 and 20.389 bits per symbol in the four rows above. Their
matched-crest backoffs were 0.90, 1.16, 0.74 and 1.04 dB relative to the
installed square-QAM references. Thus the APSK results reflect both the
new code-rate choices and the simulated shape advantage over a rectangular
alphabet at equal cardinality and PCM crest.

Staggering adjacent rings by half an angular step is inexpensive to score
as a pair of interleaved radial grids. The ideal local packing can improve
minimum distance, while the chosen Gray mapping and bit-metric costs set
the rate of the actual receiver. At its own matched PCM crest the best
staggered 24-bit shape fell to 20.945 bits per symbol and the best 18-bit
shape at 50 dB fell to 14.201. The 20-bit Baseline staggered result fell to
17.145. The parity-split metric matched full 256-point enumeration in a
check of 6,600 observations with both aligned and staggered shapes. These
measurements support leaving this staggered geometry out of the shortlist.
[Regular APSK and independent bit channels](https://arxiv.org/abs/1812.02540).

The 18 kHz real baseband already accounts for two real dimensions per
complex symbol through \(B\log_2(1+\mathrm{SNR})\). A 44.1 kHz sample rate
gives only \(10\log_{10}(44.1/(2\cdot18))=0.88\) dB of in-band process gain
for white quantization noise. Independent ideal 16-bit converters and 12 dB
of modem waveform headroom give the roughly 502 kbit/s reference documented
in the validation record. Equiprobable shaping can reduce the gap to the
average-power Gaussian input. Finite-order labels, peak headroom, analog
distortion and the measured cable error remain separate constraints. A
recent learned probability-and-geometry study uses an iterative receiver
and a biased shaping encoder. The waveform here maps each independently
masked ciphertext label to a valid point with a fixed bijection.
[Quantization and process gain](https://www.analog.com/media/en/training-seminars/tutorials/MT-001.pdf) ·
[Equiprobable APSK asymptote](https://arxiv.org/abs/1503.04752) ·
[Learned probabilistic and geometric shaping](https://arxiv.org/abs/2510.22608).

## Theoretical 60 dB design screen

The 60 dB cable declaration uses the full 17.45 kHz reference band. The
current dense-cable solver adds the 4 dB ambient reserve and 54 dB equivalent
residual in linear power, giving
\(-10\log_{10}(10^{-56/10}+10^{-54/10})=51.875574\) dB. The flat Gaussian
limits over that band are 347.81 kbit/s at the declaration and 300.71 kbit/s
after those allowances. Both limits assume independent Gaussian noise. The
analogue shoulder and bounded receiver affect the usable rate.

The [60 dB calculation](fast_cable_multidensity_60_bound.tsv) reuses the
preceding model, 80,000 draws per geometry, and the larger matched PCM crest
cost at 44.1 or 48 kHz. Its common amplitude reference is the square 18-bit
QAM waveform. Keeping the same reference preserves a comparison at similar
playback headroom across density and shape.

| Coded bits per symbol | QAM bit-metric rate | Best APSK bit-metric rate | APSK truncation |
| ---: | ---: | ---: | ---: |
| 17 | 16.063 | 16.510 | 1.0 |
| 18 | 16.644 | 16.850 | 1.6 |
| 19 | 15.963 | 16.833 | 1.6 |
| 20 | 16.412 | 16.741 | 1.6 |
| 22 | 16.156 | 16.462 | 2.3 |

The shaped 18-bit candidate gains about 0.206 information bits
per symbol over equal-crest square QAM under this model. The 18-bit APSK
rate-8/9 option requests 16.000 information bits per symbol before framing.
The 19-bit rate-6/7 option requests 16.286. The 20-bit rate-5/6 option
requests 16.667 and has only 0.074 bits per symbol of model headroom.
At 22 bits, even rate 7/9 requests 17.111, above the modeled APSK bit-metric
rate. A higher offered rate needs substantial changes to the effective
channel or the constellation and code. The finite LDPC decoder, the
analogue response and clock tracking require separate native validation.
[Equiprobable APSK theory](https://arxiv.org/abs/1503.04752) ·
[Bit-metric rates and codes](https://arxiv.org/abs/1709.10393).

### Reproduction

The paired symbol trace was generated from authenticated test data. It has
24,064 rows of sent I, sent Q, received I and received Q in little-endian
float32. Keep it for this calculation until a new matched DATA capture
replaces the physical-residual reference. Its SHA-256 is
`d4b1a17bd873f56c45f2cad4990c057f1bd8b153596e53e9e01a088c1a583088`.
The [numerical outputs](fast_cable_multidensity_bound.tsv) and
[matched crest inputs](fast_cable_multidensity_crest.tsv) retain the
crest and receiver assumptions separately from finite-code outcomes.

```bash
c++ -O3 -std=c++20 -Iinclude -Isrc \
  _appraisal/algorithms-fastModem/fast_cable_multidensity_bound.cpp \
  build/dev/libdatapump_fast.a build/dev/libdatapump.a build/dev/libdatapump_fft.a \
  build/dev/libdatapump_fast_signatures.a build/dev/libdatapump.a \
  build/dev/third_party/xz/liblzma.a build/dev/libdatapump_background_noise.a \
  -lcrypto -ldl -pthread -o /tmp/fast-cable-multidensity-bound
/tmp/fast-cable-multidensity-bound verify
trace=local-evidence/fast-cable-expected-apsk/known-iq.f32
/tmp/fast-cable-multidensity-bound "$trace" 36000 170504 crest > /tmp/cable-crest.tsv
/tmp/fast-cable-multidensity-bound "$trace" 36000 170504 odd-crest > /tmp/cable-odd-crest.tsv
/tmp/fast-cable-multidensity-bound "$trace" 36000 170504 staggered-crest > /tmp/cable-staggered-crest.tsv
/tmp/fast-cable-multidensity-bound "$trace" 80000 170505 rate < /tmp/cable-crest.tsv
{ cat /tmp/cable-crest.tsv; tail -n +2 /tmp/cable-odd-crest.tsv; } |
  /tmp/fast-cable-multidensity-bound "$trace" 80000 170505 odd
/tmp/fast-cable-multidensity-bound "$trace" 80000 170505 staggered < /tmp/cable-staggered-crest.tsv
```

Run the 60 dB modes with the same crest inputs and simulator. The odd
calculation also needs the common 18-bit QAM reference from the even table.

```bash
/tmp/fast-cable-multidensity-bound "$trace" 80000 170505 rate-60 < /tmp/cable-crest.tsv
{ cat /tmp/cable-crest.tsv; tail -n +2 /tmp/cable-odd-crest.tsv; } |
  /tmp/fast-cable-multidensity-bound "$trace" 80000 170505 odd-60
```
