# Matrix FSK sensitivity under cover and HF path loss

The diffuse-cover result answers a narrower question than link sensitivity.
With the existing ten-bit, 10.24 s waveform and an assigned calendar, it
shows which native detector recovered more words at particular cover levels
and fading settings. In the 26 dB nominal ambient-only confirmation,
−7.5 dB of cover per tone bin gave 32/32 correct words at both 0.5 Hz/1 ms
and 1 Hz/2 ms. The +10 dB-per-bin sweep gave zero correct words in either
profile. Read those outcomes with the observation bandwidth, false-admission
rule and amount of received signal energy. [Cover experiments](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#direct-fsk-under-diffuse-hf-fading) ·
[Diffuse HF model](fsk-diffuse-cover.md)

The follow-up with the full 352-position band spends the entire RF budget
on DATA. It measures successful configured-calendar closure over longer
words and derives a necessary 2 mW listening time for the named diffuse
models. [Unassisted milliwatt HF results and useful-airtime bound](fsk-unassisted-hf.md)

## Bandwidth, energy and copies

A 160 ms rectangular tone projection has a 6.25 Hz noise-equivalent
bandwidth. The shared cover's power-equivalent width is about 837.5 Hz,
giving a ratio of 134. In the flat portion of the cover, its integrated
power relative to one FSK tone is therefore about 21.27 dB higher than
the bin-level value. The conditional conversions are:

| Cover relative to tone in a 6.25 Hz bin | Total shaped cover relative to one active tone | Ideal word E/N₀ with 26 dB ambient-only word E/N₀ | Ideal word E/N₀ limit as ambient noise vanishes |
| ---: | ---: | ---: | ---: |
| −11.27 dB | +10.00 dB | 24.34 dB | 29.33 dB |
| −7.5 dB | +13.77 dB | 22.77 dB | 25.56 dB |
| +10 dB | +31.27 dB | 7.99 dB | 8.06 dB |

These are aligned, locally white disturbance calculations. An observer
with a narrower or longer coherent aperture can see different contrast.
The two-path channel, cover shaping and tone transitions can change the
actual projection mean and covariance. Cover with unexploited random
samples contributes to receiver noise even when a key chooses the correct
FSK frequencies. It differs from keyed transmit signal energy a matched
receiver can combine. [Cover bandwidth and derivation](fsk-diffuse-cover.md#cover-power-and-available-evidence)

The existing profile maps 32 masked labels into 64 sequential tone
observations, using **two copies per label** and a separate frequency
mapping and transmit phase per slot. The 64 observations constrain one
ten-bit word. Perfect phase alignment gives 18.06 dB of coherent power-SNR
gain over an individual aligned observation. Doubling the duration at fixed
power with another set of equally useful coherent observations purchases
3.01 dB. For independent low-SNR magnitude observations with unknown
Gaussian gain, the mean separation from noise in standard deviations
scales as `gamma sqrt(N)` for a known pattern, where `gamma` is the mean
matched-bin signal-to-noise ratio. Matching the same separation 10 dB
farther below the bin noise takes roughly 100 times the number of such
observations. This weak-signal scaling is conditional on the detector and
independent observations. It does not account for all 1,024 words or a
timing search. Repeating with fixed total energy gives no free coherent
gain, although spreading energy across different fades can improve outage.
[Native format and energy bounds](fsk-coding-gain.md) ·
[Orthogonal FSK soft detection](https://www.upf.edu/documents/221459052/223029041/paper_fsk_final.pdf) ·
[Peak-limited fading and search limits](Sol-6.2/fading-limit-and-mfsk-alternatives.md)

At +10 dB per bin, `gamma` is at most 0.1 in this model. The ideal
coherent 64-tone budget is only `64 x 0.1 = 6.4`, or 8.06 dB per word.
Even the known-phase AWGN converse for ten bits and 1% word error requires
11.68 dB. Holding the aperture and bin-level ratio fixed would require at
least about 148 tone slots, or 23.7 s at 160 ms per slot, just to cross
that ideal necessary energy in the ambient-free case. A practical
uncancelled diffuse receiver can require more time. This comparison is a
reference for unexploited white cover, aligned observations and the
assumed code size and error target. Correlated disturbance, extra processing
gain from altered observations, and different waveforms are separate cases.
[Finite-energy AWGN reference](https://people.lids.mit.edu/yp/homepage/data/journal_eneff.pdf) ·
[Matrix numerical thresholds](fsk-coding-gain.md#where-the-existing-measurements-get-close)

If the whole 32-slot label set is repeated, that necessary threshold rounds
up to five copies instead of the present two. A different reference with
one independently fading, unknown complex Gaussian gain per slot is much
less forgiving. For unit disturbance scale and equiprobable 1,024 words,
compare the correct-word decision with the all-noise output. The optimum
test between those two output laws uses a selected-bin sum that has Gamma
shape `N` and scales `1 + gamma` and `1` respectively. For 1% error on
active words, a necessary condition is that the unit-scale Gamma
`1 - 1/1024` quantile is at most `1.1` times its 1% quantile. At
`gamma=0.1`, the condition first holds at roughly 3,200 slots, or 101
whole copies. Correlated diffuse paths can preserve exploitable partial
coherence. Both examples are mathematical bounds under named models,
with supplied alignment and no quiet-admission constraint.
[Independent Rayleigh converse and native codebook bounds](fsk-coding-gain.md#equal-resource-comparison-on-the-native-hf-codebook)

Reproduce the two necessary tone counts from the repository root:

```sh
python3 _appraisal/algorithms-matrixModem/block-reception/coding_gain.py --cover-copy-bound
```

## Where receiver losses are plausible

The prior steady-path ten-bit reference reached about 13.0 dB block E/N₀
at 1% word error with one known timing and carrier hypothesis. The ideal
1,024-word orthogonal comparison with unknown common phase took 12.87 dB,
and a 696-hypothesis search pushed the measured Matrix point to about
14.6 dB. Those tests had signal present and did not calibrate admission.
They show the coherent construction can get close to a suitable reference
on a steady channel. They do not bound its loss through selective fading.
[Steady-path results and method](fsk-coding-gain.md#where-the-existing-measurements-get-close)

The native energy branch currently quantizes input I and Q and clips
normalized one- and five-bin energies to 0–15 before combining across
tones. It estimates spectral and per-row scales and ranks word scores
against competing words for that aperture. This handles uncertainty and
limits the influence of outliers. The matched likelihood for a known
disturbance and channel can weight the original evidence more precisely.
The coherent branch removes the scheduled phase and searches short and
long windows. A 1 ms two-ray path already permits near-zero complex gain
correlation between tones 500 Hz apart. Adjacent times or a shared frequency
reference alone do not predict the phase at both frequencies. Channels
with substantial spread can also put energy outside the chosen apertures.
[Native scorer](../../_appraisal/algorithms-matrixModem/block-reception/block_reception.cpp) ·
[Diffuse phase correlation](fsk-diffuse-cover.md#diffuse-paths-and-coherent-support) ·
[Calibration and branch disagreement](fsk-presence-calibration.md)

The paired native audit supplied the same sample records to all branches
with one scheduled word, two independently fading equal-power rays and
white receiver noise. Per detector it calibrated the maximum over 119 null
records, then used 120 fresh null records and 96 fresh DATA records per
condition. This was a sensitivity split under controlled disturbance,
without Helper acquisition, colored cover or front-end filtering.

| Nominal word E/N₀ | Native tone energy, moderate / disturbed | Current coherent windows | Soft energy, float IQ | Raw energy, known white floor | Exact-channel coherent |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 8 dB | 0/96 · 0/96 | 0/96 · 0/96 | 0/96 · 0/96 | 0/96 · 0/96 | 23/96 · 12/96 |
| 14 dB | 5/96 · 3/96 | 0/96 · 0/96 | 5/96 · 2/96 | 8/96 · 4/96 | 92/96 · 93/96 |
| 18 dB | 62/96 · 66/96 | 30/96 · 4/96 | 63/96 · 68/96 | 70/96 · 74/96 | 96/96 · 96/96 |
| 22 dB | 93/96 · 96/96 | 83/96 · 70/96 | 95/96 · 96/96 | 96/96 · 96/96 | 96/96 · 96/96 |

The exact-channel reference also received the true transmit phase, amplitude
and timing. Its false admissions were 5/120 in moderate at 14 and 18 dB,
and 0/120 in disturbed at both levels, versus 1/120 for native energy.
On flat 14 dB AWGN, native coherent and the exact-reference detector
recovered 88/96 and 93/96, both with 0/120 null admissions. The large diffuse
gap measures the value of channel information. It leaves open how much of
that information a receiver could estimate. Bypassing input quantization and
the 0–15 evidence coding gave little improvement with the same native score.
The known-white-floor comparison gained eight correct words in each diffuse
profile at 18 dB and used the same arrival hypotheses. It also changed
the apertures and score normalization. Its improved result applies to
the known-white-floor case. [Native sensitivity audit and full counts](../../_appraisal/algorithms-matrixModem/block-reception/sensitivity-audit.md)

Changing from two 160 ms copies to one 320 ms copy in the earlier
equal-airtime, equal-energy one-tap native comparison gave 101/120 versus
90/120 correct joint admissions at 0.5 Hz and 18 dB. At 20 Hz and 22 dB the
corresponding 85/120 versus 81/120 difference was inconclusive. Longer
tones, more repetitions, useful phase grouping and additional independent
labels change different aspects of the link. A vote after separate hard
decisions discards evidence. Repetition for a weak link requires gaining
or retaining calibrated soft evidence across the extended receive interval.
[Equal-airtime repetition experiment](fsk-coding-gain.md#one-copy-versus-two-at-the-same-tone-duration)

One possible source of recoverable phase information is Helper. In an
exact two-tap model with known path delays and two simultaneous pilot
projections of comparable precision, the pilot frequencies define a
two-by-two linear system for the two complex gains. Its conditioning
depends on the product of pilot separation and excess delay. With
2,250 Hz pilot separation it separates both taps for 1 ms and 2 ms excess
delay, with ideal condition numbers about 2.41 and 1. It loses rank when
that product is an integer, including near 0.889 ms. Unknown delays,
additional modes and departures from the two-tap model can require more
frequency or time diversity. Tracking two pilot phases also leaves
unresolved which frequency-selective gain the FSK tone sees when the pilot
measurements do not identify the path. A robust receiver would need a
reliability estimate before replacing its existing fallback. Supplying true
paths in a sensitivity audit cannot measure the cost or accuracy of doing so.
[Helper layout](fsk-strong-helper-pilots.md) ·
[Measured and simulated HF channel-response tracking](https://doi.org/10.1029/2003RS002879)

## Low reported SNR and observer advantage

Weak-signal modes commonly quote SNR in a much wider bandwidth than
their tone filters. For example WSPR gives −31 dB in 2,500 Hz at a
110.6 s duration, equivalent to about +3 dB-Hz and 23.4 dB of received
message energy over noise. FT8's 50% decode measurements in the published
0.5 Hz/1 ms and 1 Hz/2 ms channels were −18.8 and −18.6 dB in 2,500 Hz
with 12.64 s active time, or about 26.2 and 26.4 dB message E/N₀.
Those messages, codes, synchronization and success criteria differ
from the ten-bit Matrix experiment.
[WSJT-X developers' mode summary](https://wsjt.sourceforge.io/wsjtx-main_en.html#_summary) ·
[Franke, Somerville and Taylor, 2020, Table 6](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf)
· [Receiver improvements and equivalent measurements](fsk-soft-combining.md)

An LPI advantage measured in dB requires an observer, a false-alarm and
miss criterion, channel and observation time. A simple illustration
uses one weak tone per slot in `M` independent noise bins. Summing only
the known bins gives mean-shift detectability proportional to
`gamma sqrt(N)`; a radiometer summing every bin sees
`gamma sqrt(N/M)`. The equivalent signal-power advantage is
`5 log10(M)`, or 10.54 dB with 128 bins. This toy comparison gives the
receiver one known pattern and the observer only broadband energy.
The Matrix receiver searches 1,024 competing words. An observer can
search tone structure, use beacon timing or integrate longer.
The new side-information result considers a stationary conditional
Gaussian residual after a public signal is tracked. Its assumptions
do not determine the residual of an actual HF observer.
[Additive-noise covertness, Bouette et al.](https://arxiv.org/abs/2402.16475) ·
[Observer side information, Ahmadi et al., 2026 preprint](https://arxiv.org/abs/2607.14013)

In the particular diffuse-cover experiment,
−7.5 dB per bin reduced activity detection at 26 dB nominal direct-path
word E/N₀. The 62 dB observer found activity with both selected scores
in all exposures for its fixed waveforms. The much stronger Helper was
detectable as a beacon. Reduced clicks, AGC upset or false locks would
require a representative receiver or perception measurement.
[Cover observer evidence](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#direct-fsk-under-diffuse-hf-fading) ·
[Bash, Goeckel and Towsley, AWGN observer model](https://www.ecs.umass.edu/dgoeckel/LPD_JSAC.pdf) ·
[Observer assumptions](Sol-6.2/observer-models-review.md)

## Milliwatt budgets

At 150 dB net loss, with gains and other losses already included, 2 and
100 mW **of FSK power** deliver −147 and −130 dBm of received FSK. Use the
noise density at the same input plane. In ambient noise, word E/N₀ in dB
equals received FSK power in dBm minus noise density in dBm/Hz plus
10.10 dB for a 10.24 s word. The 7.1 MHz scenarios below round the prior
environment-curve examples. They sum quiet-rural or rural man-made and
galactic contributions on the assumed antenna, where those terms apply.
They leave out atmosphere, site-specific interference and the practical
receive chain. Reference curves and measurements can differ materially.
[ITU-R P.372-18](https://www.itu.int/rec/R-REC-P.372-18-202609-I/en) ·
[HF figures and reference planes](Sol-6.2/link-budget-and-operation-review.md#received-power-and-the-noise-reference-plane) ·
[NTIA field measurements](https://doi.org/10.70220/lfcj7dpl)

| Net loss | FSK power | Received FSK | 10.24 s E/N₀ at −140 dBm/Hz | At −130 dBm/Hz |
| ---: | ---: | ---: | ---: | ---: |
| 150 dB | 2 mW | −147 dBm | +3.1 dB | −6.9 dB |
| 150 dB | 100 mW | −130 dBm | +20.1 dB | +10.1 dB |
| 160 dB | 2 mW | −157 dBm | −6.9 dB | −16.9 dB |
| 160 dB | 100 mW | −140 dBm | +10.1 dB | +0.1 dB |
| 170 dB | 2 mW | −167 dBm | −16.9 dB | −26.9 dB |
| 170 dB | 100 mW | −150 dBm | +0.1 dB | −9.9 dB |

The same environment-curve arithmetic at 3.6 MHz gives −132.5 and
−122.0 dBm/Hz for quiet rural and rural. At 14.1 MHz it gives −147.2
and −138.2 dBm/Hz. At 100 mW and 150 dB this spans about +2.1 to
+27.3 dB of nominal 10.24 s word energy across the two bands and
environments. These conditional density examples say nothing about
whether an ionospheric path is open on that band at the desired time.

These figures precede cover, waveform loss, fading and acquisition. For the
flat-noise comparison, if `rho` is ambient `C/N0` in linear Hz, then
`rho_eff = 1 / (1/rho + 0.16 * 10^(c/10))`, where `c` is the cover power
relative to FSK in one nominal bin. At −7.5 dB per bin, the −140 dBm/Hz
and 150 dB case loses about 0.02 dB at 2 mW and 1.1 dB at 100 mW, whereas
+10 dB per bin lowers that 100 mW case to about 7.8 dB block E/N₀ even
before spread. Increasing received signal and cover together eventually
hits the cover ceiling. Lowering FSK and cover to fit a shared radio
budget is a different constraint. At −7.5 dB per bin the cover alone uses
23.8 times the tone power. A 100 mW combined mean budget with zero Helper
leaves at most 4.03 mW for FSK, and 2 mW total leaves at most 0.081 mW,
before any Helper or peak envelope allowance. The experiment used a
100 W sampled peak reference and a much stronger Helper emission, so its
acquisition and power arithmetic are outside a whole-signal milliwatt
budget. [Helper power model](fsk-radio-power-beacon.md) ·
[Independent pilot allocation](fsk-strong-helper-pilots.md)

The ideal 11.68 dB necessary word energy implies a minimum of about 75 s
at 2 mW, 150 dB and −140 dBm/Hz, or 750 s at 160 dB under otherwise
unchanged ambient conditions. At −130 dBm/Hz these times multiply by ten.
These duration floors use perfect knowledge, no cover and a ten-bit,
1%-error AWGN model. They are not repetition forecasts for random diffuse
HF. At 100 mW and 150 dB, the quieter example is near the region of the
earlier native diffuse experiments. The noisier example is below even
the ideal ten-bit reference for this word length. A realistic probability
needs received C/N₀, delay and Doppler profile, coverage percentile and an
acquisition assumption. Existing long-airtime estimates account for the
sharp nonlinear cost of deep spread at low received power. A recent
measured 10 MHz path also found substantially different daytime and
nighttime Doppler statistics.
[HF circuit reliability, ITU-R P.533-14](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.533-14-201908-I%21%21PDF-E.pdf) ·
[Conditional long-airtime calculations](Sol-6.2/fading-limit-and-mfsk-alternatives.md#plausible-transmit-time-at-2100-mw-and-150-db-or-more) ·
[Fernandes et al., 2026](https://doi.org/10.3389/fspas.2026.1713968)
