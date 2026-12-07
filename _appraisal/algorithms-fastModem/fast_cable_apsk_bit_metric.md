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
