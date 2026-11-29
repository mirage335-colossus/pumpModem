# Matrix FSK soft combining and fixed-power sensitivity

The same-IQ sensitivity audit found little gain from removing the two energy
quantizers at fixed score, moderate improvement from using a known white floor,
and a large gain from supplying the exact diffuse channel to a coherent
detector. The latter supplies information a practical receiver must obtain.
Three useful references are a steady carrier with unknown constant phase, a
statistical two-ray model with known delay and spread, and a detector informed
by received Helper pilots. Compare actual detected words at a common
false-admission opportunity. Exact simulated ray gains remain a diagnostic
reference. [Prior sensitivity and energy audit](fsk-weak-link-sensitivity.md)

## Usable phase and noise estimates

The float DATA projection removes the keyed quarter phases and the selected
arrival aperture's nominal rotation. The soft diagonal score accumulates
normalized power in the candidate bins. It uses a common robust floor for the
DATA band with local correction for strong persistent bins and broadband rows.
Add soft candidate evidence through the whole public word before comparing
words. Keeping just a short window's winning word, or standardizing each
window against the competing words before combining, loses information.

For an equal-power diffuse two-ray model, the normalized complex covariance
between the selected observations at times `t_i` and frequencies `f_i`
is approximately

```text
R_ij = exp(−(π · D · (t_i−t_j))²/2)
       · (1 + exp(−j 2π (f_i−f_j) τ))/2
```

where `D` is full Gaussian Doppler width 2σ and `τ` is excess path delay.
This approximation uses near-aligned, short rectangular projections and
locally white noise after normalization. The Gaussian model's log likelihood
for normalized disturbance covariance `I` and signal scale `ρ` has quadratic
term `zᴴ[I − (I+ρR)⁻¹]z` and log determinant
`−log det(I+ρR)`. At `ρ→0`, its first derivative is
`zᴴRz − tr(R)`, with white-null variance `tr(R²)`. This retains the useful
cross-terms while accumulating bounded work per observed tone and candidate.
The implementation uses a positive-semidefinite Bartlett taper over eight
lags with a precomputed bin-difference table. Its quadratic statistic is a
weak-signal approximation. It does not invert a different full matrix for
every candidate or prune candidates. Local null standardization can improve
ranking for differing covariance but does not reproduce the finite-SNR
likelihood in general.
[Weak-signal estimator–correlator](https://doi.org/10.1109/TIT.1960.1057563) ·
[Low-SNR fading detection and impulsive-noise counterexample](https://arxiv.org/abs/cs/0702108) ·
[Finite-energy fading bounds with and without channel knowledge](https://arxiv.org/abs/1507.03843)

For 64 independent uniformly selected positions in 128 bins, average each
lag's off-diagonal contribution using
`E|R_ij|² = exp(−(π D Δt)²) · (1+|mean_p exp(−j2πpΔfτ)|²)/2`.
The ratio of the mean tapered/full cross trace to the geometric mean of their
mean squared traces gives a known-pattern deflection comparison. Evaluating the
lag sums gives about 0.13 dB of required extra power for eight lags at
0.5 Hz/1 ms and 0.03 dB at 1 Hz/2 ms, versus about 1.89 dB at 0.1 Hz/0.5 ms.
These values use normalized mean shifts in white noise. Word error with timing
search and calibrated admission differs. Near a static direct path, the
phase-stable route sums complex tones across the word.

With Helper, use measured complex pilot projections in short Hann windows
and an assumed two-ray delay to solve two simultaneous gain equations.
An unknown common complex amplitude is allowed in the DATA matched projection
`|Σ h_i* z_i|²/Σ |h_i|²` with both gain and DATA scaled to the noise.
Reject low-quality or ill-conditioned Helper estimates. A 2,250 Hz pilot
separation produces singular two-ray steering at integer multiples of
`1/2250 s`. Two pilots can exactly fit another incorrect delay model, so
an algebraic fit alone cannot validate the assumed path. Model mismatch,
unknown delay/epoch, path quantiles, phase-noise transfer, and a shared
milliwatt total emission require distinct qualification. Without usable pilot
estimates, the receiver still has covariance and diagonal power evidence.
[HF adaptive channel tracking](https://doi.org/10.1029/2003RS002879) ·
[Recent pilot-assisted HF estimation study](https://arxiv.org/abs/2402.16618) ·
[Existing channel-estimation concern](fsk-weak-link-sensitivity.md#where-receiver-losses-are-plausible)

Propagated cover traverses the same selective channel as the FSK tone.
Its variance in a locally flat FFT bin can be approximated by
`V(t,f) = V_ambient + β |H(t,f)|²`. A common floor can greatly overweight
high-gain cells and understate the null variance of the Helper-based
coherent sum. This failure produced admissions in every original
beacon-only trial at +10 dB/bin. The corrective estimator uses the
measured DATA-band bin powers and pilot-estimated gain powers.
Robust conditional medians estimate the ambient intercept and
nonnegative gain coefficient without seeing the transmitted cover.
Both the complex observations and the projected gains use that
scale before any combined decision. If usable gain estimates are
missing, a resolved spectral shape can use received local frequency
medians. White-like observations use the common estimate. The same
whitened observations feed energy and covariance, which can also
otherwise misstate their null variance. This is a local variance model.
It leaves long covariance, impulses and other unmodeled interferers
for further matched calibration and tests.
[High-cover false admissions and receiver checks](../../_appraisal/algorithms-matrixModem/detector-ui/soft-cover-check.md)

The soft scorer also caps a bin's contribution at 16 times the local
estimated noise power, retaining its phase. Otherwise an offset aperture
straddling the end of a full-scale word can carry one very strong residual
tone into an almost quiet word and admit a new candidate. In the
eight-copy direct TX control, that happened before the cap; after the cap,
both quiet logical words scored absent and the receiver closed. The
waterfall retains the uncapped float FFT readings at the selected aperture.

## Transmit time and comparable limits

At fixed 160 ms dwell and tone power, two, four and eight label copies
occupy 10.24, 20.48 and 40.96 seconds. Four times the airtime collects 6.02 dB
more FSK energy. A common phase or good phase tracking can use this as about
6 dB lower required input power. For weak independent unknown fades,
power-only mean-shift detectability scales as received power times
`sqrt(time)`, giving about 3 dB lower input power over four times the
airtime in that asymptote. Actual fixed-length word error, channel
correlation, cadence, pilot SNR and searches can change the slope.
Compare false admissions over the same listening interval, since a longer
word also creates fewer opportunities to report false words.
[Airtime experiment and calibration](../../_appraisal/algorithms-matrixModem/block-reception/airtime-sensitivity.md)

The fourfold duration increase moved the observed 90% power crossing
by about 6 dB for the flat coherent and moderate covariance controls, and
4 dB for disturbed covariance. The 2 dB sampling grid limits the precision
of these shifts. The flat estimates for two and eight copies both imply
roughly 12–14 dB of total active word energy against an 11.72 dB optimistic
known-phase 90% bound with the same nominal quiet allowance. The moderate
eight-copy covariance result is roughly 0–2 dB-Hz of nominal FSK C/N₀,
compared with about −7 dB-Hz in the earlier illustrative 2 mW, 150 dB,
−140 dBm/Hz case. The longer prototype words improve that link budget
without establishing an open path at 2 mW. A comparison that extrapolates
the measured slopes to much longer messages would need range, fading,
clock and admission evidence at those durations.
[Airtime results](../../_appraisal/algorithms-matrixModem/block-reception/airtime-sensitivity.md#measured-sensitivity) ·
[MILLIWATT examples](fsk-weak-link-sensitivity.md#milliwatt-budgets)

Published modes report decibels relative to a 2,500 Hz noise bandwidth.
To convert to payload energy per bit, add
`10 log10(2500 · active_seconds / information_bits)` to the reported
SNR. This includes the energy of the mode's own sync symbols.

| Mode and model | Bits | Active time | 50% decode SNR in 2.5 kHz | Payload E_b/N₀ |
| --- | ---: | ---: | ---: | ---: |
| FT8, AWGN | 77 | 12.64 s | −20.8 dB | +5.33 dB |
| FT8, 0.5 Hz/1 ms | 77 | 12.64 s | −18.8 dB | +7.33 dB |
| FT8, 1 Hz/2 ms | 77 | 12.64 s | −18.6 dB | +7.53 dB |
| WSPR, guide threshold | 50 | 110.6 s | −31 dB | +6.43 dB |

The FT8 table's corresponding message energies are 24.20, 26.20 and
26.40 dB. This corrects a 1 dB conversion error in the earlier Matrix
note. FT8's short coherent symbol groups improve its sensitivity on
moderate paths, with less benefit under much larger spread. FST4W lowers
its guide threshold from −32.8 to −44.8 dB while extending transmission
from 109.3 to 1,792 seconds for 50 bits, consistent with the airtime
energy gain on a suitable narrow-spread path. These variants lengthen
symbols and narrow the tone spacing, and can lose sensitivity under
Doppler. Published WSPR guide sensitivity is not a guarantee in the
two diffuse paths. Published modes also provide their own synchronization.
A configured-calendar Matrix result with FSK-only power excludes any
strong Helper and noise cover. With a 100:1 Helper-to-DATA power ratio,
for example, a simultaneous Helper adds about 20 dB to the aggregate
per-bit energy. Keep the metrics and assumptions together.
[FT8/FT4 Tables 5–6](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) ·
[WSJT-X guide](https://wsjt.sourceforge.io/wsjtx-main_en.html#_summary) ·
[Griffiths et al., FST4W simulation and field comparisons](https://files.tapr.org/tech_docs/DCCpapers/2022%2002.pdf)
