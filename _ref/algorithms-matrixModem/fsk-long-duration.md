# Long-duration unassisted Matrix FSK

Long observations need a receiver that carries soft evidence across public
slots, changes in the path, and temporary outages. Extending the previous
receiver's word duration alone multiplies its timing search and retained
samples. Extending the observation time also changes the physical admission
test and the meaning of a receiver quiet interval.

The existing measurements give two useful anchors at 2 mW and 150 dB net
loss into −140 dBm/Hz. Moderate diffuse fading closed 1/6 records at
1,310.72 s per word under the then-native policy. Quiet diffuse fading closed
6/8 at 655.36 s per word with the longer covariance lag, versus 0/8 with
eight lags at the same native cutoff. A separately calibrated cutoff gave
both lag choices 6/8 with one silent admission each. The observations used
configured calendars and small holdouts. They leave operational sensitivity
at multi-hour durations open. [Prior link measurements](../../_appraisal/algorithms-matrixModem/detector-ui/unassisted-link-check.md) ·
[Prior physical model and finite-word bound](fsk-unassisted-hf.md)

The native streaming follow-up closed a one-day 2 mW word at 180 dB net
loss in the stationary 0.1 Hz/0.5 ms model at −160 dBm/Hz. It used a
supplied calendar, aligned timebase and carrier, and a single nominal
aperture. This is one feasibility trial with a separate silent control.
The sustained mean loss, changing diffuse taps, and noise density belong
to that simulated input. [Native long-link measurement](../../_appraisal/algorithms-matrixModem/detector-ui/long-link-check.md)

## Time and energy at 150–180 dB

Use net terminal-to-terminal loss `L`, including the chosen antenna gains and
losses once, and input-referred disturbance density `N₀` at the same plane.
For 2 mW of DATA only, received power is `3.0103 − L` dBm, so `C/N₀ =
3.0103 − L − N₀` in dB-Hz and its linear value `ρ` has units of hertz. The
data below use ten equiprobable bits, one permitted word decision per
opportunity, at least 90% correct delivery, and at most 1/64 probability
of a DATA admission in the entire silent opportunity. They are necessary
times for idealized alternatives.

| Net loss | `C/N₀` at −140 dBm/Hz | Known waveform phase, flat AWGN | Unknown Gaussian spread 0.1 Hz | Unknown Gaussian spread 0.5 Hz | Unknown Gaussian spread 1 Hz |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 150 dB | −6.99 dB-Hz | 74.3 s | 85.6 s | 7.13 min | 14.25 min |
| 160 dB | −16.99 dB-Hz | 12.38 min | 2.38 h | 11.88 h | 23.76 h |
| 165 dB | −21.99 dB-Hz | 39.15 min | 23.77 h | 4.95 d | 9.90 d |
| 170 dB | −26.99 dB-Hz | 2.06 h | 9.90 d | 49.51 d | 98.99 d |
| 180 dB | −36.99 dB-Hz | 20.64 h | 2.71 yr | 13.55 yr | 27.10 yr |

For the flat reference, give a mathematical test the transmitted word index
under both the signal-present and noise-only distributions, drawn uniformly.
The actual correct-word event has noise probability at most `q = 1/(64 ×
1024)`. In complex AWGN with known deterministic phase and equal received
energy per word, the best test of these two laws is the real matched projection
for the given index. Its standardized signal mean shift is `sqrt(2E)` for
noise-normalized energy `E`. To obtain correct probability `p = 0.90`, the
Neyman–Pearson condition is `E ≥ [Φ⁻¹(1−q) + Φ⁻¹(p)]²/2 = 14.85736` and
`T ≥ E/ρ`. This use of the word index is for a converse. An operational
decoder still has to distinguish all the words. At 180 dB a full day supplies
`E = 17.28`, about 0.66 dB above this ideal reference. Using that reference
requires propagation phase information as well as a repeatable oscillator.
[Finite-message energy and hypothesis-testing methods](https://people.lids.mit.edu/yp/homepage/data/journal_eneff.pdf)

In the diffuse reference, the receiver knows the calendar and the fading
law while the realized proper Gaussian paths are latent. Tap powers sum to
one, the waveform is peak limited to the stated power, and the temporal
spectral shape is Gaussian with full width `D = 2σ`. For complex sample rate
`F_s = 3200` Hz, the prior derivation gives the time lower bound

```
T ≥ 2 d_Bernoulli(0.90 || 1/(64×1024)) / [ρ² (1/F_s + 1/(D√π))]
d_Bernoulli(0.90 || 1/(64×1024)) = 9.65623795 nats
```

A lost dB costs about one dB of additional airtime in the flat reference
and two dB in this diffuse converse. The 30 dB jump from 150 to 180 dB
multiplies the diffuse lower bound by one million. These inequalities use
received energy and sample support. Achievable rates, receiver convergence,
transmitter duty constraints, and extra elapsed time for quiet completion
need separate evidence. Wider diffuse spectra and untracked oscillator
variation cannot be represented as extra constant loss alone. The bound
uses the ideal stationary covariance. The simulator's finite filters
approximate that law. [Peak-limited correlated fading](https://hajek.ece.illinois.edu/Papers/SethuramanHajek05.pdf) ·
[Low-SNR peak and average power limits](https://arxiv.org/abs/cs/0604049) ·
[Finite-energy fading and receive diversity](https://arxiv.org/abs/1507.03843) ·
[Prior Matrix comparison of spectral shapes](Sol-6.2/fading-limit-and-mfsk-alternatives.md)

The earlier asymptotic rate study writes the unknown diffuse scaling as
`ρ²/(2 B_eff)` nats per second, with `B_eff = 1/∫S(f)²df` for a unit-integral,
square-integrable Doppler spectrum. The Gaussian value is `B_eff = D√π`.
This is the continuum term in the finite-word bound above. The earlier
100-bit examples used a rate bound and a different information target.
The times here use a 10-bit correct-word event and a whole-opportunity
silent-admission limit. The comparison of a Gaussian spectrum with other
shapes requires keeping their width definitions explicit. A stable spectral
line or a singular spectrum can change the low-SNR expansion.
[Fading-coherence rate and assumptions](Sol-6.2/fading-limit-and-mfsk-alternatives.md#the-bound-and-what-it-assumes) ·
[Spectral-shape and ergodic limits](Sol-6.2/fading-limit-and-mfsk-alternatives.md#is-it-a-worst-case)

At 180 dB a one-day, 0.5 Hz diffuse result is compatible with the converse
when `N₀ ≤ −158.47 dBm/Hz`. At −140 dBm/Hz the corresponding necessary spread
is at most about 0.000101 Hz for this Gaussian model. At the same 180 dB
loss with −160 dBm/Hz noise, the 0.5 and 1 Hz lower bounds are 11.88 and
23.76 hours. A quieter receive environment can therefore matter as much as
the quoted path loss. −160 dBm/Hz here is an input scenario. Measure the
actual antenna noise, feed loss and receiver floor before selecting the link
budget. In the 2024 McMurdo campaign, HF noise differed between measurement
sites, including the Black Island site 32 km from the station.
[ITU-R P.372-18 radio noise](https://www.itu.int/rec/R-REC-P.372-18-202609-I/en) ·
[NTIA TR-25-579 field measurements](https://its.ntia.gov/publications/details?pub=4563)

A stable path known well enough to use coherently changes the divergence.
With known mean waveform and independent zero-mean Gaussian diffuse
components in white noise, the divergence from pure noise is the sum of
mean-waveform energy and the covariance divergence. With coherent power
fraction `f`, the contribution of the mean waveform is `fρT`, and the
diffuse quadratic bound uses `(1−f)ρ` in place of `ρ`. A strong coherent
component can change the low-power scaling, while a weak one still has
limited energy in a day. At 180 dB and −140 dBm/Hz, a path using the known
component alone would need it to supply at least 86% of the nominal receive
power to clear the one-day flat converse. This is a conditional calculation
for a known component. Unknown specular phase, phase wandering,
uncorrelated receive diversity, and waveform peak power need their own models.

## Interruptions and interleaved visits

An extended DATA word still has 32 logical labels. Dividing each label's
dwell by `L` and repeating the keyed logical order in `L` rounds preserves
its total transmitted energy and aperture length. Each visit receives a
separate keyed physical frequency and phase. For `L` equal rounds, an
outage of exactly one round removes the same fraction `1/L` of each
label's nominal exposure wherever that interval lies within DATA. A
shorter single outage can overlap parts of two visits of a label, but can
cover at most one visit's worth of exposure. These are exposure statements
for equal visits. They do not assert survival for arbitrary recurring
outages, independently varying channel weights, or too little total
received energy. The same total energy at the receiver does not guarantee
identical scores, since the phase, path, keyed contrast and noise can
vary across observations. [Loss and information targets](../../_appraisal/matrixModem-FSK.md#interleaver-span-and-lost-hops)

The native rolling detector still normalizes 160 ms squared magnitudes,
caps normalized spectral bins and subtracts a word-wide per-bin mean.
It does not depend on coherent phase across a visit. In the independent
cell model, an RF-only outage of fraction `f` reduces the wanted mean
power sum by `1 − f`, or `−10 log10(1 − f)` dB of required received power
when the original support and noise floor are retained. If capture itself
has a sample discontinuity, the old rolling history is invalidated and
that calculation does not apply.

The total number and boundaries of the carrier-trajectory sections stay
fixed when making two or four visits from a one-visit geometry. The
receiver changes the grouping of the same 128 checkpoint-aligned
sections. The calculated grid mismatch for their carrier offsets is
therefore unchanged. The timing allowance for a repeated visit credits
only wholly supported cells. Equal-sign timing errors at the two ends
lose support at one edge. With opposite signs, the sum of the distances
is bounded by the clock slip over that visit. The word-wide slip plus the
onset lattice allowance covers either case. Charge the declared delay and
one short cell of rounding at each end. The power centering model charges
up to two self-visit contributions and one uniform position-collision
fraction, or the existing one-copy allowance when that is smaller. This
last component estimates expected contrast and is not a bound for a
particular key or interference pattern.

Measured HF lightning emissions include isolated transients and longer
sequences whose spectral shapes vary with the path. A short flat-spectrum
impulse can affect only one or a few cells. A cluster with a colored
spectrum can bias several normalized bins above the wanted excess even
after the per-cell cap. ADC saturation and analog ringing can extend
contamination. A timed in-band noise burst is a synthetic sensitivity
test for the sampled path. Measured captures and separate analog stress
are needed to establish lightning tolerance. [Pu et al., 2025](https://doi.org/10.1029/2025GL116075) ·
[ITU-R P.372-18 radio noise](https://www.itu.int/rec/R-REC-P.372-18-202609-I/en)

## Changing propagation and other bands

For nonstationary proper Gaussian paths in Gaussian noise, whiten at the
input reference plane and write the signal covariance as
`A[i,j] = sqrt(ρ[i]ρ[j]) R[i,j]/F_s`, where `R` contains the unit-normalized
motion and waveform covariance. The finite divergence is at most
`tr(A²)/2 = Σᵢⱼ ρ[i]ρ[j] |R[i,j]|²/(2F_s²)`. Independent regime blocks add
their divergences. When each regime is much longer than its correlation
time and the thermal sampling correction is negligible, its diffuse
contribution is bounded approximately by `Tⱼ ρⱼ²/(2 Dⱼ√π)` for Gaussian
spread `Dⱼ`. Retained cross-boundary correlations require the full sum.
Known-phase energy instead adds in linear `ρ`.

For example, at a fixed noise density and spread, a scheduled path with
180 dB loss 90% of the time and 170 dB loss 10% of the time has about 3.02
times the diffuse divergence coefficient of a constant path having the
same *linear* average received power. This follows from `(0.9+0.1×10²) /
(0.9+0.1×10)²`. It describes the available covariance evidence under known
regime statistics. It assumes the stronger periods occur and their
statistics are available to the receiver. Use the constant-path coefficient
for a continuously weak link. Estimate usable time and use a distribution
of geometry, power, delay, spread, and noise across the observation instead
of substituting a daily mean in dB. Recent 10 MHz WWV observations found
distinct day/night Doppler regimes. Alaska beacon measurements found range
and Doppler spreads varying with path and frequency. Convert their Gaussian
FWHM to the `2σ` convention by dividing by `sqrt(2 ln 2)`.
[ITU-R P.533-14 circuit reliability](https://www.itu.int/rec/R-REC-P.533-14-201908-I/en) ·
[Fernandes et al., 2026](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1713968/full) ·
[Aricoche et al., 2026](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1848834/full)

For other bands, effective antenna height and terrain can change loss
without setting Doppler spread. Low-aperture VHF/UHF sensor field studies
observed shadowing and strong site-height differences. A 2026 terrain
campaign found large loss differences near mountain obstructions, and its
5.8 GHz receiver detection limit censored deep non-line-of-sight data.
Use deployments or controlled trials to obtain the channel parameters.
The RF carrier scale, motion or moving scatterers determine the frequency
distribution. As an example, a directly radial 3 m/s motion at 450 MHz
gives about 4.5 Hz of single-route Doppler shift, with a spread requiring
multiple time-varying routes. Estimate the spread from the distribution of
those route shifts.
[Wright and Ball low-height VHF/UHF field study](https://ietresearch.onlinelibrary.wiley.com/doi/10.1049/mia2.12101) ·
[Liu et al., 2026 terrain measurements](https://www.mdpi.com/2073-4433/17/10/965)

Use a profile with explicit dwell, tone spacing, band, delay support, Doppler
spectrum, clock uncertainty and word horizon. The useful parameters include
`D × dwell` for phase loss within a tone and occupied span times delay
spread for correlation across tones. For the Gaussian example the normalized
expected matched-sinusoid power over a dwell `τ` is
`2∫₀¹ (1−u) exp[−(πDτu)²/2] du`. It tends to one for short dwells. At
10 Hz and a 160 ms dwell it is about 0.42, leaving appreciable power in
offset projections. Shorter dwells, a bank of subapertures, and longer
stable-path coherent integration represent different receiver and transmit
choices. Compare them at equal transmitted power, total airtime and full
decision endpoints. F.1487 provides reproducible HF test cases. Other bands
need their own noise, trajectory, and Doppler parameters.
[ITU-R F.1487](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf) ·
[FT4/FT8 finite-spread comparisons](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf)

## Sensitivity cost of finite covariance memory

The native covariance model applies a Bartlett taper and bounds pair work by
lag. With `M = 352` uniform IID tone choices on the 6.25 Hz grid, dwell
`τ = 0.16 s`, and two equal-power taps with differential delay `δ`, the
average squared frequency factor for a pair of distinct dwell rows is
`g = (1 + |mean_k exp(2πif_k δ)|²)/2`. The Gaussian temporal correlation is
`r_l = exp[−(πDτl)²/2]`. For lag limit `L`, use taper `b_l = 1 − l/(L+1)`
for `1 ≤ l ≤ L` and zero above it. In the long-record, low-SNR limit, the
ratio of the tapered score's expected signal mean shift per null standard
deviation to that of the full matched covariance score is

```
η = (1 + 2g Σ r_l² b_l) / sqrt[(1 + 2g Σ r_l² b_l²)(1 + 2g Σ r_l²)]
```

The numerator is the expected inner product of the tapered and full
covariance matrices per dwell. The factors in the denominator are their
expected squared norms. This calculation assumes aligned, whitened,
independent Gaussian noise and enough rows that start and end corrections
vanish. The IID hop approximation averages the frequency-pair weights
over the grid. Actual schedule patterns can have different correlations.
The calculation holds the projection input and transmit waveform fixed. A
power penalty `−10 log₁₀ η` or time factor `1/η²` restores the same
predicted deflection in this model.

| Gaussian `2σ` | Differential delay | Tapered lag limit | Required-power penalty | Fixed-power time factor |
| ---: | ---: | ---: | ---: | ---: |
| 0.5 Hz | 1.0 ms | 8 | 0.133 dB | 1.063× |
| 0.1 Hz | 0.5 ms | 32 | 0.284 dB | 1.140× |
| 0.01 Hz | 0.5 ms | 32 | 4.251 dB | 7.084× |
| 0.001 Hz | 0.5 ms | 32 | 9.233 dB | 70.230× |

The fixed-lag option is close to the full pair statistic for the two tested
HF spreads under these assumptions. The same memory ceiling can lose most
of the available evidence on a much narrower path. Longer dwells can
concentrate more energy in each observation on such a path. Tone spacing,
occupied bandwidth and the number of positions constrain that choice. A
timing-disciplined coherent branch or bounded coherent segments with soft
combination can retain further evidence while keeping work per sample
bounded. Qualify the configured alternatives with all word hypotheses
and the same silent-admission budget. These numbers compare one quadratic
score with another on identical tone projections. The earlier long-dwell
MFSK calculations varied waveform and receiver jointly against a capacity
bound. End-to-end and over-the-air performance require separate evidence.
[Native covariance model](../../_appraisal/algorithms-matrixModem/block-reception/statistical-combining.hpp) ·
[Prior long-dwell and spread-weighted FSK study](Sol-6.2/fading-limit-and-mfsk-alternatives.md#practical-receivers-against-the-bound)

Reproduce the airtime and lag calculations from the repository root.

```sh
python3 _appraisal/algorithms-matrixModem/block-reception/long-bounds.py
```

## Projected power under the declared oscillator stress

The automatic plan accounts for carrier variation over a whole word, while
the rolling receiver still projects short rectangular cells. With cell
spacing `W`, the ideal flat-channel power response `g(e)` at residual frequency
`e` is `sinc²(πe/W)`. This response can also be written as the integral of
`2(1−u) cos(2πeu/W)` over `0 ≤ u ≤ 1`. The integral gives
`|g″(e)|/2 ≤ π²/(3W²)`. Let `f` be the carrier on a uniformly timed word of
duration `T`, let `S` bound its slope, and let `A` bound its sinusoidal
amplitude. The fixed trial nearest the word's mean carrier leaves motion
with zero mean and `Var(f) ≤ min(A², (ST)²/12)`. The slope bound follows
from `Var(f) = E[(f(t)−f(s))²]/2 ≤ S² E[(t−s)²]/2` for independent uniform
`s` and `t`. In the flat cell model, the mean response around a fixed residual
`e₀` is then at least `g(e₀) − π² Var(f)/(3W²)`. The planner uses this
relative to its existing fixed-carrier allowance for the trial grid and
audio-band clock error.

For the trajectory allowance, a focused theoretical check models a single
10-bit word with 32 tones, 25,600 cells per tone, 160 ms cells, and 6.25 Hz
spacing. It uses the actual installed quantized trajectory bank. The stress
has 0.5 Hz Gaussian full two-sigma Doppler width, a 30 Hz pairwise RF
frequency envelope from the IC-7100 declaration at 30 MHz, a default
1,550 Hz audio center, and a 100 ppm sample-clock allowance. The trial
radius is 30.264375 Hz. With the daily amplitude share of 0.85, the check
covers amplitudes between `0.85 × (30 − 0.155)` and `0.85 × 30.264375` Hz,
biases up to `±0.15 × 30.264375` Hz, and every onset phase. This box covers
the combined daily curve from both declared clocks at the default audio
center. The check separately allows up to 0.109699 Hz of sample-clock
residual at the edge of the audio tone grid.

The Gaussian projected-power kernel multiplies the flat integral's
integrand by `exp[−(πDu/W)²/2]` for full two-sigma width `D`. The kernel has
Lipschitz constant `2π/(3W)`. The calculation subtracts the gain at `e = W`
and clips the lower function outside the first lobe. It also subtracts the
audio-edge allowance and 0.0008 for numerical integration and lookup
rounding. Using 128 midpoint lag intervals at `|e| ≤ W`, the two kernel
integrations and rounding to 0.001 Hz cost less than 0.0008 by the bound on
the second lag derivative and the Lipschitz constant. The gain integral
uses 20 time midpoints per trajectory section with a separate Lipschitz
allowance for their spacing. For each parameter box, the program chooses a
legal path at its midpoint and bounds the projected-power decrease of that
same path throughout the box. It subdivides any box whose lower bound falls
below 0.655. Exhaustive coverage by these boxes checks the continuous
parameter box rather than just the sampled midpoints.

The modeled fixed-carrier gain is about 0.7856. A 0.8 dB additional
trajectory power allowance requires about 0.6535 in the same units. The
lower bound of 0.655 supports that allowance for this idealized declaration
and geometry. A wider sampled comparison covered 408 distinct hold and radius pairs
across all eight extended holds and radii up to 31.25 Hz. It found up to
0.817 dB excess loss for the daily curve at 25,600 cells and 14 Hz radius,
and up to 0.518 dB for linear ramps under the sampled projection estimator.
The 14 Hz result motivates a larger modeling allowance outside the directly
qualified geometry. The continuous-box result applies to the stated
30.264375 Hz daily case. The other cases remain sampled checks.

This calculation addresses projected mean signal power. The receiver's
normalization, colored noise, delay transients, trajectory admission cost,
and capture-wide false-admission probability require separate allowances
or validation. A frequency-error envelope alone supplies no measured drift
statistics. The daily waveform is a bounded engineering stress, and this
result establishes no field delivery probability.
[Automatic weak-link planning](../../docs/matrix-modem.md#automatic-weak-link-planning)

Reproduce the continuous-box calculation from the repository root.

```sh
c++ -O3 -std=c++20 -Iinclude -Isrc _ref/algorithms-matrixModem/fsk-trajectory-power.cpp -o /tmp/matrix-fsk-trajectory-power
/tmp/matrix-fsk-trajectory-power
```

The local replay covered 57,518 boxes to a maximum subdivision depth of 22
in about 14 seconds. Its lowest projected-power bound was 0.65500061 and
the fixed-carrier comparison was 0.78559758, giving a required normalized
power of 0.65343161 after the 0.8 dB allowance. The separate time quadrature
allowance was 0.00802427.

### Extended trajectory sections and deeper link bounds

The native deep-hold geometry keeps 6,400 cells, or 1,024 s, in a
carrier-trajectory section. Longer words add sections of the same
duration. An exact
comparison of this stress bank found identical physical section boundaries,
allowed integer center ranges and carrier offsets with one, two or four
visits per label for every hold in the table. The projected-power proof
therefore applies to those interleaves. Their timing-boundary support,
coded contrast and path availability still require separate treatment.

The same continuous-box calculation, with the original bias, amplitude
and phase box and the same 0.5 Hz Gaussian spectrum, proves a 1.0 dB
additional trajectory allowance for the following deeper geometries. A
1.0 dB allowance requires at least 0.62402234 relative to unit ideal power,
using the same 0.78559758 fixed-carrier reference. The time quadrature
allowance stays at 0.00802427.

| Total cells per logical tone | Word duration | Trajectory sections | Lower projected power | Covered boxes |
| ---: | ---: | ---: | ---: | ---: |
| 51,200 | 262,144 s | 256 | 0.62402335 | 27,674 |
| 102,400 | 524,288 s | 512 | 0.62402422 | 27,586 |
| 204,800 | 1,048,576 s | 1,024 | 0.62402473 | 27,600 |

Run the three extended proofs using the same executable as before.

```sh
for hold in 51200 102400 204800; do
    /tmp/matrix-fsk-trajectory-power --hold "$hold" --allowance-db 1.0
done
```

The power bound is for the simulated daily frequency trajectory and
declared uncertainty box. Long-search admission, multi-day skywave
reception, delay spread and changes in fading require separate evidence.
GPS discipline can shrink the oscillator part of the search while
propagation still has its own coherence time.
[Fernandes et al., 2026](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1713968/full) ·
[Aricoche et al., 2026](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1848834/full) ·
[High-fidelity HF model applicability](../highFidelity-triple_Robust_Modem/Fable-5.2/33-hf-channel-models-and-simulators.md) ·
[Recorded-inference limits](../../_appraisal/highFidelity-triple_Robust_Modem/hf-inference-and-propagation.md#research-reconciliation-and-limits)

As a separate necessary-time calculation, the 1 mW, −174 dBm/Hz link
gives `C/N₀ = 174 − L` dB-Hz at net loss `L`. Substituting this and the
0.5 Hz full two-sigma Gaussian model into the finite-word converse above
gives these lower bounds. Both columns require 90% correct delivery of
ten bits. The second false-admission budget is the specification's
provisional whole-opportunity target.

| Net loss | C/N₀ | Ideal diffuse time at PFA 1/64 | Ideal diffuse time at PFA 10⁻⁴ |
| ---: | ---: | ---: | ---: |
| 190 dB | −16 dB-Hz | 7.53 h | 11.08 h |
| 195 dB | −21 dB-Hz | 75.33 h | 110.79 h |
| 200 dB | −26 dB-Hz | 753.29 h | 1,107.95 h |

These are ideal stationary diffuse bounds with a timing- and model-informed
receiver, peak-limited transmit power, and white Gaussian noise at the
declared density. The waveform catalogue, complete search throughput,
outages and quiet-slot closure can require substantially more time.
[Sethuraman and Hajek](https://hajek.ece.illinois.edu/Papers/SethuramanHajek05.pdf) ·
[Finite-message energy and hypothesis testing](https://people.lids.mit.edu/yp/homepage/data/journal_eneff.pdf)

### Fine projections from adjacent FFT bins

A 0.64 or 1.28 s projection can reuse the native 160 ms FFTs. Rotate each
short-cell bin to the aperture midpoint, transform each bin's sequence of
four or eight cells in slow time, and combine the adjacent coarse bins with
weights normalized by their white-noise covariance. The calculation compares
every fine bin, including wrapped negative frequencies, with a direct long
FFT on 24 paired complex-white-noise records per aperture. Coarse-grid anchors
agree to about `10⁻⁶` in noise-normalized amplitude. Reconstructed marginal
noise power agrees within 0.031%, while the RMS sample difference is about
8%. A separate Gaussian Doppler integration puts the reconstructed signal
power at 99.07% or more of the direct long-FFT power over the sampled grid.
[Reproducer](fsk-slow-time-projection.cpp) · [Native FFT](../../src/search_fft.cpp)

At the declared 0.5 Hz full two-sigma spread, the 1.28 s aperture gains about
2.93 dB at the same observation time after accounting for half a fine bin
and the 0.1097 Hz audio-band clock allowance. An added 0.10 Hz of carrier
trajectory error reduces the gain to 1.82 dB. A literal fine-grid expansion
for the current 30.264 Hz stress estimates about 26,452 carrier trajectories
and 1.42 million trajectory/center combinations, versus 460 and 3,472 on the
coarse grid. Readily reusable short FFTs therefore address only the projection
cost. Joint noise covariance, false admissions, search throughput and
sensitivity require independent blind trials with time-varying paths and
oscillator motion. [Finite covariance memory](#sensitivity-cost-of-finite-covariance-memory) ·
[Measured HF Doppler changes](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1713968/full)

Run the conditional calculation from the repository root.

```sh
c++ -O3 -std=c++20 -ffp-contract=off -Iinclude -Isrc \
    _ref/algorithms-matrixModem/fsk-slow-time-projection.cpp src/search_fft.cpp \
    -o /tmp/matrix-fsk-slow-time-projection
/tmp/matrix-fsk-slow-time-projection
```

### Shared Doppler bins for a disciplined carrier

Precise clocks change the useful projection geometry. At 30 MHz the
`gpsdo-ocxo` and `baseband-clock` declarations give a combined carrier bound
of 0.003000264 Hz, including the audio band edge. The earlier 1.5625 Hz
half-bin allowance charged 0.912 dB for an offset outside that envelope.
The old receiver already tested the central bin. Removing the allowance
corrects the link estimate, and longer projections supply the physical
sensitivity gain.

For a 2.56 s rectangular aperture and a Gaussian Doppler spectrum with
full two-sigma width `D`, the expected relative power at FFT mode `k` is

```
s[k] = 2 integral_0^1 (1-u) exp(-(pi*D*T*u)^2/2) cos(2*pi*(f*T-k)*u) du
```

With `D = 0.5 Hz`, `f = 0` and `T = 2.56 s`, the central and adjacent
weights are approximately 0.4996662434 and 0.2038226955. Compare the dot
product of the weights with `s[k]`, divided by their Euclidean norm, to
the response of sixteen independent 160 ms looks. This gives a 3.65 dB
increase in signal mean shift per noise-only standard deviation. A five-bin
diagonal statistic adds 0.008 dB. Including the covariance between three
Fourier modes adds 0.13 dB in the same ideal model.

The symmetric three-bin time-pair kernel is positive because its center
weight exceeds twice its side weight. If the instantaneous residual is
bounded by 0.01 Hz, pairwise phase over any separation `t` in the aperture
cannot exceed `2*pi*0.01*t`. Using the cosine of that envelope in the pair
integral gives at least 3.65 dB of normalized gain in the modeled band,
before noise-floor estimation and clipping. The old perfect-cell-power
upper envelope gives a slightly stricter comparison of 3.63 dB. The planner
credits 3.45 dB and charges the longer aperture in the oscillator phase
and transition terms. Each FFT spans exactly one existing checkpoint.
Partially overlapping tones waste evidence close to their boundaries, so
the timing-support calculation also allows for a checkpoint at each edge.

One 8,192-point FFT supplies the three neighboring powers at every tone.
Independent complex white-noise bins have exponential power and the
variance of `min(Exp(1), 8)` is `1 - 16*exp(-8) - exp(-16)`. With adjacent
weight `a = 0.2038226955 / 0.4996662434`, scaling by
`4 / sqrt((1 + 2*a*a) * variance)` matches the archive's noise variance of
16 per checkpoint. The implementation estimates its floor from the median,
clips each bin and centers across keyed positions. A deterministic probe
of 4,096 white-noise checkpoints measured variances 16.006 and 16.019 for
the two bin parities. This checks the units of the accumulated statistic.
Whole-opportunity false acceptance still depends on the public trial
family and input impairments. The existing cutoff allowances are retained.
[Native checkpoint](../../src/matrix/long_diffuse.hpp) ·
[Covariance-weighted noncoherent FSK](https://iris.unimore.it/handle/11380/460452) ·
[Low-power covariance detector](https://arxiv.org/abs/0709.0259)

GPS discipline bounds equipment error. The 0.5 Hz Gaussian channel law
used here is centered and adds no common ionospheric frequency shift.
For an unmodeled constant center offset of 0.10 or 0.20 Hz, the same
three-bin calculation gives 3.52 or 3.12 dB before implementation losses.
Recent observations show frequency shifts and time-varying spread even
with disciplined equipment. The 7.12 MHz Java NVIS and 10 MHz diurnal
measurements use different path geometry and cannot bound a 30 MHz link.
A distributed or jointly translated Doppler search could improve tolerance
to those changes. It requires declaring or measuring its coverage and
requalifying the search rather than treating GPS lock as propagation lock.
[ITU-R F.1487 test channels](https://www.itu.int/rec/R-REC-F.1487-0-200005-I/en) ·
[Dear et al.](https://agupubs.onlinelibrary.wiley.com/doi/full/10.1029/2023RS007877) ·
[Fernandes et al.](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1713968/full)

### Diffuse bounds across spread declarations

Matrix applies the Fast declaration convention in simulated captures. Each
nonzero preset uses two independent, equal-mean-power, zero-mean Gaussian
fading taps. Each tap has the declared full two-sigma Doppler width and the
second tap uses the declared differential delay. They are generated by a
finite FIR of counter-addressed Gaussian innovations, with interpolation
between its knots. The tap amplitudes continue to change throughout long
observations. The two fixed-amplitude Doppler lines at the edges of the
declaration remain a separate manual diagnostic. DATA acquisition sees the
declared widths and the sampled IQ. The simulator's tap samples and seed
remain private to the simulator. [ITU-R F.1487 Annex 3](https://www.itu.int/rec/R-REC-F.1487-0-200005-I/en) ·
[Fixed-line simulation caveats](https://doi.org/10.1109/26.917776)

For the 190 dB power and noise example, imposing 3 dB reserve gives
`ρ = 10^(−19/10)` in linear Hz. Under the finite-word converse above,
known timing and channel statistics, 90% correct ten-bit delivery and
`PFA = 10⁻⁴` require a binary divergence of 14.20255 nats for at least one
message under the uniform null. The stationary diffuse necessary time is

```
T ≥ max(d / ρ, 2 d / (ρ² (1/Fs + 1/(D sqrt(pi)))))
```

Here `D` is the Gaussian full two-sigma width. The second term uses the
Gaussian equivalent power-spectrum width and a conservative sampled
covariance bound. The comparison uses the baseband sample rate of each
current compatible rolling grid.

| Full two-sigma width | IQ rate | Ideal necessary DATA time at reserve |
|---:|---:|---:|
| 0.001 Hz | 3,200 Hz | 18.8 min |
| 0.005 Hz | 3,200 Hz | 26.5 min |
| 0.05 Hz | 3,200 Hz | 4.41 h |
| 0.1 Hz | 3,200 Hz | 8.82 h |
| 0.5 Hz | 3,200 Hz | 44.11 h |
| 1 Hz | 3,200 Hz | 3.67 d |
| 6 Hz | 8,000 Hz | 22.03 d |
| 10 Hz | 8,000 Hz | 36.69 d |
| 30 Hz | 8,000 Hz | 109.57 d |
| 55 Hz | 8,000 Hz | 199.78 d |

The 8 kHz rolling catalogue ends at 9.71 days of DATA per ten-bit word.
Faster acquisition and lower receiver storage cannot by themselves reach
that 190 dB reserve with the wider spreads and this airtime. The bounds
assume centered stationary fading with no coherent mean or side information.
They do not rule out channels with a stable path or additional measured
information, and they do not qualify any physical delivery rate.
[Peak-constrained diffuse channels](https://hajek.ece.illinois.edu/Papers/SethuramanHajek05.pdf)

The standard numerical examples describe test laws. Applying them to Sub9,
EME and Aurora Worst is a stress approximation. The DAMSON 55 Hz auroral
statistic is an 80%-power spectral width, conventionally distinct from
Gaussian full two-sigma width. NTIA observations found examples better
represented by Lorentzian spectra. Recent disturbed high-latitude and
diurnal HF observations show changing spread and delay. A mean Doppler
shift is a separate channel parameter even when the stations are disciplined.
[DAMSON measurements](https://doi.org/10.1029/97RS02206) ·
[NTIA fading-model comparison](https://its.ntia.gov/publications/download/92-284.pdf) ·
[Aricoche et al.](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1848834/full) ·
[Fernandes et al.](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1713968/full)

The shared receiver groups 1, 2, 4, 8 or 16 base cells into each disjoint FFT
look within a sixteen-cell checkpoint. It weights each retained
Fourier mode by the expected spectral power under the centered Gaussian law.
The planning integral charges the worst time-pair carrier phase within the
declared equipment envelope and expected oscillator phase diffusion. It
compares signal deflection with perfectly matched independent single-cell
power and charges an additional 0.2 dB for robust normalization and clipping.
The calibrated HF Typical case retains its original explicit allowance.
Wide-spacing profiles normalize across their actual audio span. Their worst
cutoff accounts for the smaller tone pool and the blind UTC family. The
finite-bin receiver and its own loss estimates remain below the ideal limit.
[Native projection](../../src/matrix/long_diffuse.hpp)

### Quadratic wide-offset hold limits

A planning calculation compared candidate holds for HF Typical at 1 mW,
−174 dBm/Hz noise and 3 dB reserve, with the 30 MHz CB SSB / ATS Mini V4
declaration and a free-running baseband crystal. It used the production
carrier menus, finite-look covariance and cutoff. The experimental
comparison allowed unlisted hold lengths and reported work above the
production limit. It widened the range of the planner's response table
to include the largest candidate residuals. Every row uses the same
16-checkpoint merge and four-bin coefficient grid.

| Cells per visit | Modeled path loss | Relative receiver work |
| ---: | ---: | ---: |
| 6,400 | 168.400 dB | 5.548 |
| 7,680 | 168.691 dB | 7.623 |
| 7,936 | 168.731 dB | 8.987 |
| 8,192 | 168.776 dB | 9.365 |
| 8,448 | 168.854 dB | 9.676 |
| 8,960 | 168.749 dB | 11.459 |
| 12,800 | 168.183 dB | 28.044 |

The weak benefit past about 8,000 cells follows from the larger curvature
remainder and the broader spectral stencil. At 12,800 cells the model
loses sensitivity despite collecting almost twice as much DATA as the
6,400-cell tier. These estimates concern the finite quadratic search and
its motion envelope. A longer coherent segment requires evidence that the
unknown carrier is sufficiently stable over that segment. A more flexible
path tracker would need to charge the extra ways it can follow noise.
Frequency-wandering experiments in another sensing domain similarly find
that increasing coherent aperture can harm sensitivity when the motion
model fails. [Curved search implementation and native results](../../docs/matrix-modem.md#curved-carrier-search-for-longer-words) ·
[Carlin and Melatos, 2025](https://doi.org/10.1103/PhysRevD.111.083016)

The [comparison driver](fsk-wide-offset-hold-comparison.cpp) calls the
native planner from a scratch build. After building `matrix_simulation`,
run this from the repository root in the x86-64 Linux Vulkan build. For
another build, use the link libraries from that build's `matrix_simulation`
target.

```sh
(
    set -e
    probe_dir=$(mktemp -d)
    trap 'rm -r -- "$probe_dir"' EXIT
    mkdir -p "$probe_dir/datapump/matrix"
    if [ "${matrix_comparison_mode:-quadratic}" = days10 ]; then
        cp src/matrix/link_plan.cpp "$probe_dir/link_plan_comparison.cpp"
        set -- --days10
    elif [ "${matrix_comparison_mode:-quadratic}" = daily ]; then
        cp src/matrix/link_plan.cpp "$probe_dir/link_plan_comparison.cpp"
        set -- --daily
    else
        sed -e 's/wide_offset_quadratic_max_hold = 8448;/wide_offset_quadratic_max_hold = 12800;/' \
            -e 's/7936u, wide_offset_quadratic_max_hold,/7936u, 8192u, 8448u, 8960u, wide_offset_quadratic_max_hold,/' \
            include/datapump/matrix/modem.hpp > "$probe_dir/datapump/matrix/modem.hpp"
        sed -e 's/max_deep_wide_offset_work = 9\./max_deep_wide_offset_work = 1000./' \
            -e 's/residual_steps = 8 \*/residual_steps = 16 */' src/matrix/link_plan.cpp > "$probe_dir/link_plan_comparison.cpp"
        set --
    fi
    vk_lib="$PWD/third_party/build-support/cache/vulkan-native/usr-prefix/usr/lib/x86_64-linux-gnu"
    c++ -std=c++20 -O2 -I"$probe_dir" -Iinclude -Isrc \
        _ref/algorithms-matrixModem/fsk-wide-offset-hold-comparison.cpp \
        build/dev/libdatapump_matrix.a build/dev/libdatapump_fft.a build/dev/libdatapump_helper.a \
        build/dev/libdatapump.a build/dev/libdatapump_background_noise.a build/dev/third_party/xz/liblzma.a \
        build/dev/libdatapump_triad_vulkan.a -L"$vk_lib" -lcrypto -ldl -lSPIRV -lglslang \
        -lSPIRV-Tools-link -lSPIRV-Tools-opt -lSPIRV-Tools -lrt -lglslang-default-resource-limits \
        -pthread -o "$probe_dir/compare"
    "$probe_dir/compare" "$@"
)
```

### Daily motion search and spectral loss

Set `matrix_comparison_mode=daily` before running the comparison above to
use the production harmonic search and section-dependent stencils. For
HF Typical under the same oscillator and link declarations, the native
planner quotes 172.982 dB at 44.56 hours, 173.965 dB at 58.25 hours, and
175.173 dB at 116.51 hours. These are modeled loss ceilings at the 3 dB
reserve. The longer plans use a daily oscillator law with free bias,
amplitude and phase and the modeled sample-clock stretch. The remaining
carrier uncertainty still requires much more noise bandwidth than the
declared 0.5 Hz diffuse channel alone would need.

The comparison also samples free-phase 24-hour and 30-hour curves at
the section midpoints over the 116.51-hour word. It searches every
relative path and legal carrier center. The 24-hour curve fits inside
the allowed residual. The 30-hour curve needs about 74 times that
residual at some midpoint even though its amplitude and derivative
bounds fit within the earlier oscillator envelope. This is a geometry
coverage result, with no delivery claim for a radio at either period.
The application labels the sensitivity estimate as conditional on the
daily model.

The `days10` comparison quotes 176.286 dB at a 9.71-day
DATA hold. Its estimated work is 19.244×, compared with 19.189× at
4.86 days. It uses approximately 200 MiB of rolling prefix storage
and 897 million modeled row-plane additions per scored second.
The extra 1.11 dB doubles both DATA and quiet airtime. The 409,600-cell
hold reaches the current native long-word limit.

For the 116.51-hour plan the adaptive detector's modeled deflection is
about 0.25 times the centered independent 64 ms power reference. Under the
stationary Gaussian law, an ideal quadratic detector supplied with the
carrier path has a deflection factor
`sqrt(1 / (D sqrt(pi) T_look))` on the same scale. For `D = 0.5 Hz` and
`T_look = 0.064 s` this is 4.20, about 12.2 dB better than the broad
adaptive detector. Holding the current admission target fixed, that
ideal projection would reach about 187.4 dB at 116.51 hours. This
comparison uses a different decision model from the ideal 44.1-hour
necessary bound for 190 dB. It shows how much sensitivity the
present broad carrier search gives up before complete receiver
throughput is considered. A 128 ms FFT with the old uniform aperture
and the same quadratic carrier grid changed modeled deflection by
−0.10 dB at 7,936 cells. Reduce carrier uncertainty or change how the
receiver combines evidence before counting on longer coherent looks.
[Diffuse sensitivity bounds](#diffuse-bounds-across-spread-declarations) ·
[Hierarchical search and phase-model uncertainty](https://arxiv.org/abs/1610.06831) ·
[Native daily-motion results](../../docs/matrix-modem.md#daily-carrier-motion-and-adaptive-apertures)

### Wide acquisition with a free-running crystal

At 30 MHz the declared 100 ppm pairwise carrier error covers 6,000 Hz.
The fixed 250–3,500 Hz audio filter is only 3,250 Hz wide. At the two
carrier extremes, a conventional receiver would observe at most the
opposite 250 Hz edges of a transmitter constrained to that same audio
band. For Aurora Worst, subtract about 113 Hz for the receive spread and
filter allowance plus a transmit skirt. The remaining 87 Hz at an edge
cannot fit two tones separated by 125 Hz. A compact fixed FSK allocation
therefore cannot serve both signs through that front end. Two keyed
single-frequency temporal replicas near opposite edges might provide
half-time coverage. They would need a new waveform, a bound on motion
between observation intervals and a physical quiet test that accounts
for unobserved intervals.

A wide receive-only translation preserves the transmitted allocation.
The existing 8 kHz I/Q FFT supports the enlarged carrier family with
an explicit ±3,500 Hz usable band. The **55 Hz** two-sigma Gaussian
declaration gives σ = 27.5 Hz. The ordinary edge allowance adds
55 + 7.8125 + 50 Hz, or about 4.10σ. The ideal stationary Gaussian
places about 0.0021% of its power beyond each such edge. This is a
model-based guard. Receiver filter ripple, noise coloration, channel
variation and oscillator stability require separate evidence.
[Wide IF implementation](../../docs/matrix-modem.md#free-running-crystal-wide-receive-if) ·
[ITU-R Gaussian scatter model](https://www.itu.int/rec/R-REC-F.1487/en) ·
[Aricoche et al. on time-varying HF paths](https://doi.org/10.3389/fspas.2026.1848834)

### Bounded common Doppler search for HF Typical

The fixed center at 0.5 Hz spread missed a 0.70 Hz common propagation
shift even with a GPS-disciplined reference. A symmetric wider filter can
increase tolerance without storing another spectrum. A minimax calculation
tested 4-, 8-, 16- and 32-cell apertures over constant offsets from −0.703
to +0.703 Hz. Each aperture evaluates the preceding Gaussian signal-power
integral in its central and ten neighboring bins on each side. It chooses
nonnegative symmetric weights to maximize the minimum normalized response.
The best checkpoint-sized 16-cell filter gives 1.72 dB worst-offset gain
over independent ideal short-cell power after the 0.2 dB allowance. The
centered filter gives 3.45 dB on the same scale. The single wider filter
would consume the full 190 dB reserve even with the longest current hold.
A wider interval of arbitrary time-varying carrier within a look has a
weaker time-pair phase bound than this constant-offset calculation.
[Reproducer](fsk-common-doppler-weights.cpp)

The implemented bank instead shares the same 8,192-point FFT and noise-floor
estimate across −0.390625, 0 and +0.390625 Hz hypotheses. Only the 352 legal
positions of each hypothesis are archived. The 1,056-column prefix increases
the largest old 200 MiB prefix to roughly 206 MiB, within the 256 MiB budget.
The central projection agrees bit for bit with the original weighted
checkpoint on the keyed bins. Every branch scores all public UTC addresses
and payloads. The cutoff charges the three-way family in acquisition and
tracking, using the same provisional Gaussian-tail allowance as the older
carrier bank. The closest center retains approximately 2.11 dB modeled gain
at a fixed 0.70 Hz shift and the illustrated oscillator bound before that
family allowance. Auto can add the search when the same waveform preserves
its centered-link reserve and the receiver work budget. An entire word uses
a single hypothesis. Arbitrary carrier motion between the planes is a
different receiver problem. [Native controls](../../_appraisal/algorithms-matrixModem/detector-ui/long-link-check.md#common-doppler-replays)

### Covariance gain with conditional carrier correction

A projected-data comparison pairs the independent-power and Gaussian
covariance scores on 80,000 draws per condition. It integrates a 0.5 Hz full
two-sigma Doppler spectrum through contiguous 160 ms rectangular apertures
at −16 dB-Hz C/N₀. It generates correlated proper complex Gaussian signal
vectors with that covariance and adds independent proper complex Gaussian
noise. Opposite-sign signal pairs share the noise realization to estimate
the mean score shift accurately. The gain is `10 log₁₀` of the ratio of
signal mean shifts per noise-only standard deviation, relative to the
independent-power score at the same residual frequency.
[Reproducer](fsk-conditional-covariance.cpp) · [Finite covariance memory](#sensitivity-cost-of-finite-covariance-memory)

| Residual carrier | Covariance weights | 8 looks, 1.28 s | 16 looks, 2.56 s |
| ---: | --- | ---: | ---: |
| 0 Hz | Centered | +3.53 dB | +3.92 dB |
| 0.10 Hz | Centered | +3.42 dB | +3.78 dB |
| 0.20 Hz | Centered | +3.11 dB | +3.35 dB |
| 0.30 Hz | Centered | +2.59 dB | +2.64 dB |
| 0.40 Hz | Centered | +1.86 dB | +1.66 dB |
| 1.66 Hz | Centered | −12.35 dB | −15.69 dB |
| 1.66 Hz | Matched to the true residual | +3.56 dB | +3.93 dB |

Matching the weights can recover the covariance gain over independent power
at a known offset. Both scores still lose projected signal power at that
offset. This calculation starts with projected samples for a single fixed
residual. A blind receiver still needs a bounded way to infer and follow the
carrier, qualify candidate and wrong-key admissions, and test physical quiet
closure and throughput under changing RF paths.

For the 30 MHz declaration, using 81.92-second trajectory sections leaves
up to 0.090 Hz of midpoint motion at the full carrier envelope. Add about
0.110 Hz from the sample-clock error across the tone band. Dividing the
3.125 Hz carrier bin into eight or sixteen places then adds up to 0.195 Hz
or 0.098 Hz of bin error, respectively. With all three errors acting in the
same direction the residuals reach about 0.40 Hz and 0.30 Hz. The high-gain
0.10 Hz condition requires a tighter clock or trajectory estimate as well
as a fine carrier grid.

```sh
c++ -O3 -std=c++20 -ffp-contract=off \
    _ref/algorithms-matrixModem/fsk-conditional-covariance.cpp -o /tmp/matrix-fsk-conditional-covariance
/tmp/matrix-fsk-conditional-covariance
```

## Receiver implications

- **Keep work and state independent of total airtime.** One day at 3,200
  complex samples/s is 276,480,000 samples or 2.06 GiB for one complex
  float32 stream. A continuous implementation needs a bounded IQ ring,
  bounded FFT and covariance history, and checked long-lived absolute
  ordinals. Score every configured word across the useful samples and
  retain the evidence and its null variance. Release old samples and
  decimate operator history independently of detection. Track timing,
  misses, quiet work, sustained backlog and resident bytes on one stream.
  Old offline playback and concurrent independent records measure
  different work. [Existing Matrix operating aperture and costs](../../_appraisal/algorithms-matrixModem/detector-ui/unassisted-link-check.md#wider-receive-clock-grid)
- **Bound the timing uncertainty over the coherence interval.** An
  uncorrected 30 ppm produces about 8,294 samples of displacement in one
  day. Keeping the worst rate-grid residual within half a sample of each
  word edge over a day would need at least 8,849 equally spaced hypotheses
  around the word midpoint over ±32 ppm, assuming a constant rate. The
  prior 17-rate coefficient layout would need about 142 GiB of coefficients
  at that grid size. An untracked carrier residual of even `1/(2T)`
  (5.79 µHz for a day) costs 3.92 dB at a rectangular coherent projection.
  Short local searches with transition constraints, independently disciplined
  time, and soft trajectory likelihoods address different uncertainty.
  At low SNR a timing winner chosen separately in every short segment can
  select noise. Preserve timing alternatives through the gain-bearing
  accumulation or charge for the search. Carlin and Melatos show the
  effect of frequency wandering on long coherent and hidden-Markov searches
  in a different physical measurement problem. Applying that comparison to
  Matrix requires its own signal and trajectory statistics.
  [NIST oscillator stability](https://doi.org/10.6028/NIST.SP.1065) ·
  [Carlin and Melatos, 2025](https://doi.org/10.1103/PhysRevD.111.083016)
- **Prevent systematic noise bias.** At 180 dB and −140 dBm/Hz the on-bin
  mean signal change at 160 ms is `ρτ = 3.2×10⁻⁵`, or 0.0032% of matched
  noise power. An error that small and persistent can dominate an absolute
  energy statistic. A simple reference subtracts the mean of the other
  351 simultaneous bins from each selected bin. Under iid equal-variance
  complex Gaussian bins this has zero null mean and adds a variance factor
  `352/351`, about 0.006 dB in required mean signal power. For the native
  pure row-normalized variant, the centered statistic is `M X_k/ΣX_j − 1`.
  Under iid exponential powers its Dirichlet null variance is
  `(M−1)/(M+1)`. A weak variance increase in the chosen bin changes its mean
  locally at the same rate, from differentiating
  `M(1+s)U/(1+sU)` at zero with `U = X_k/ΣX_j`. Relative to ideal known
  noise, this costs `5 log₁₀[(M+1)/(M−1)] ≈ 0.0123 dB` in required mean
  signal power for the diagonal score at `M = 352`. The subtraction and
  pure division statistics have different variances and sensitivities.
  Colored noise,
  common lines, front-end gain variation, wrong schedules and noisy
  adaptive weights still require controls. Retain valid simultaneous
  references or noise adaptation trained on disjoint information, and
  include cross-frequency and time dependence in the null variance.
  [Noise uncertainty and SNR walls](https://people.eecs.berkeley.edu/~sahai/Papers/tandra_sahai_revised_submission.jstsp.final.pdf)
- **Calibrate across the full public listening horizon.** Under a daily
  false-admission budget of 1/64, 527 complete 163.84 s admission looks
  would need a per-look budget of at most about `2.96×10⁻⁵` by a simple
  union bound. Count starts, words and timing/channel hypotheses at their
  actual decision layer. For an adaptive sequential policy, a normalized
  likelihood-ratio mixture is a nonnegative null martingale under its exact
  law, and an all-time threshold of `1/α` then controls crossing
  probability `α`. Data-selected weights and model mismatch require valid
  conditional calibration. Scored absence is also a physical observation.
  At very weak power, a short gap may remain statistically indistinguishable
  from a transmitting fade. Two quiet slots of the same opportunity length
  can add twice the word time to delivery. Missing input, cancellation,
  configured quotas or transport end carry no silence evidence.
  [Time-uniform sequential tests](https://doi.org/10.1214/20-AOS1991) ·
  [Project physical completion contract](../../docs/robust-manual-capacity.md#physical-completion-and-security)

Qualification should compare an aligned and whitened reference, timing
and channel mismatch holdouts, and a noise/impaired signal campaign with
the same number of public opportunities. Record active RF time as well as
elapsed time through quiet closure. Short deterministic oracle comparisons
can qualify score equivalence, memory ownership, 64-bit progression and
work per sample before extended statistics. A native sufficient-statistic
generator can accelerate an idealized duration experiment after it agrees
with sampled-IQ projection and scoring on overlapping cases. An IQ-free
run qualifies only the strata and impairments represented in its joint
statistics. FT8 and WSPR comparison requires the same payload, power,
noise, sync knowledge, deadline and false-admission opportunity.
[Prior Matrix normalization and mode comparisons](fsk-weak-link-sensitivity.md)
