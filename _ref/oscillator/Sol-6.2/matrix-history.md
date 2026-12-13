# From oscillator evidence to Matrix history search

[Review overview](README.md) · [Device and output evidence](hardware-evidence.md) ·
[Geometry calculation](../../../_appraisal/oscillator/Sol-6.2/geometry-check.md)

## Specify the quantity at the time of use

For nominal frequency f₀ and frequency f(t), fractional frequency is
y(t) = (f(t) − f₀)/f₀. In ppm this is 10⁶ y(t). If measured phase is
expressed as time error x(t) with compatible sign, d x/dt = y(t).
When comparing two oscillators, specify the subtraction order. Devices
that stamp an observation as early or late may use the reverse sign.
[IEEE Std 1139-2022](https://standards.ieee.org/ieee/1139/7585/),
[Riley, NIST SP 1065, §§2, 5](https://doi.org/10.6028/NIST.SP.1065)

A phase comparison over a gate of duration g gives the average fractional
frequency (x(t+g) − x(t))/g. For two gated frequency estimates ŷ(t) and
ŷ(t+h), the signed finite-interval slew is (ŷ(t+h) − ŷ(t))/h. Report
the gate, center spacing h, measurement bandwidth, overlap and dead time.
Retain both signs and mark phase unwraps, known steps, missing samples, and
discontinuities. With valid endpoint uncertainty bounds U₁ and U₂ in
frequency units, the secant carries at most (U₁+U₂)/h endpoint error.
Unresolved movement between gates is an additional issue. A frequency
fit over the whole interval can also be useful. Its uncertainty depends
on the measurement and oscillator noise. Quadratic phase fits, frequency
fits and phase differences optimize different noise regimes. Correlated
residuals can make textbook least-squares uncertainty too small. [Barnes,
Frequency Control Symposium, 1983](https://tf.nist.gov/general/pdf/868.pdf#page=275),
[NIST SP 1065, §§5.21–5.26](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf)

Allan deviation σᵧ(τ) describes RMS differences between adjacent
τ-averaged frequencies with a factor 1/√2. Under a pure noiseless linear
drift with rate D and contiguous equal gates, σᵧ(τ) = |D|τ/√2. Real devices
show several noise processes, possible drift removal, discrete corrections
and time-dependent behavior. That special-case relation supplies no
maximum rate or field percentile. A timing curve's slope is fractional
frequency. Its change in slope is frequency slew. Time deviation, maximum
time interval error, jitter and phase noise each carry different
information. [NIST SP 1065](https://doi.org/10.6028/NIST.SP.1065),
[NIST TN 2189](https://doi.org/10.6028/NIST.TN.2189)

A search can use any of these separately defined constraints.

- **Absolute envelope A** around a declared nominal or calibration.
  This determines capture range and passband. For ±A alone the
  difference between any two observed frequencies is at most 2A.
  Dividing 2A by a particular separation supplies an interval-specific
  secant ceiling if both observations really satisfy that envelope.
  It supplies no finite derivative ceiling as the separation tends to zero.
- **Motion envelope E(h)** for a stated operating condition, such that
  observed |f(t+h)−f(t)| is covered for specified separations h and
  the measurement bandwidth. A slope-bound model has E(h) ≤ min(2A, Sh).
  An empirical quantile is a probabilistic input and its exceedances must
  be accounted for. An E(h) at discrete lags needs a justified interpolation
  allowance before it constrains a continuously coherent aperture.
- **Phase and timing residual budgets** for changes inside each aperture.
  Equal start and end frequencies can hide a rise and reversal.
  A single phase step can lose coherence even when frequency estimates
  on either side agree. [Theoretical check](../../../_appraisal/oscillator/Sol-6.2/geometry-check.md)

## Translate the clocks and channel separately

At one audio tone or channel, a first-order model of the received
carrier error after nominal tuning is

```text
Δf_observed(t, tone) = k_RF y_RF(t) + k_audio(tone) y_sample(t)
                      + Δf_path_common(t) + Δf_control(t)
```

The k coefficients are signed frequency sensitivities in Hz per unit
fractional error. They come from the actual conversion and sample
coordinate conventions. An ideal multiplication of a reference preserves
its fractional error, so the absolute contribution changes with the
translation frequency. Heterodyne subtraction, internal IF, BFO and
separate PLLs can change weights, signs or additional residuals. A
sample-clock rate change across the band has a frequency-dependent
contribution and a time-warp contribution. An independent mismatch of
m ppm produces accumulated absolute slip of approximately
fₛ × 10⁻⁶ × ∫ m(t) dt samples, with sign set by which clock defines time.
For example, a constant 200 ppm mismatch at 48 ksample/s accumulates
9.6 samples/s. It contributes about 0.31 Hz at a 1,550 Hz tone, while
200 ppm on a 30 MHz RF translation contributes 6,000 Hz.

Within a station, a common reference can make RF and audio terms move
together. Combine their **signed coefficients** for the actual common
trajectory. If they are independent, or their signs and topology are
unverified, summing magnitudes gives a conservative envelope. Across
two stations, independent temperature trajectories can move apart.
Addition of endpoint magnitudes is a hard bound, and root-sum-square
requires a probabilistic covariance model. A shared station reference
does not remove independent PLL residuals or supply-path errors.
[Project oscillator contracts](../../../docs/oscillator-models.md)

Common propagation Doppler can look like carrier drift. Differential
multipath Doppler spreads energy and changes the projection response.
Path delay changes can look like timing warp. HF recordings of WWV
include diurnal changes and faster terminator-associated events.
On-air differences without an independent reference or propagation
calibration describe composite motion. Fixed references, modem pilots
with known timing, or multiple distinct tone sensitivities can help
disentangle contributors, subject to geometry and signal strength.
[HF Doppler observations, Frontiers, 2026](https://doi.org/10.3389/fspas.2026.1713968),
[Pärlin et al., IEEE TSP, 2023, simultaneous carrier and sampling offset
tracking with known input](https://cris.tuni.fi/ws/portalfiles/portal/87872525/Estimating_and_Tracking_Wireless_Channels_Under_Carrier.pdf)

## What the current Matrix presets mean

At the inspected commit `a9e6b166`, Auto uses Indoor HVAC. The value in
each cell below is an existing **pairwise ppm/s engineering allowance**
computed from the preset's declared offset magnitude, percent and
interval. The 30 MHz column is the Auto contribution from RF translation
alone. Actual combined coverage also adds the audio edge term and any
wide-IF coordinate correction. A pairwise preset already represents
differential error, so it should be used once per reference path. [Matrix
environment documentation](../../../docs/matrix-modem.md#carrier-slew-without-a-prescribed-shape),
[Rate table and conversion source](../../../src/matrix/link_plan.cpp),
[Offset declaration source](../../../src/tuning_presets.cpp)

| Preset | Pairwise offset magnitude, ppm | Steady room, ppm/s | Auto, ppm/s | Rapid thermal, ppm/s | Auto RF at 30 MHz, Hz/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| Crystal | 100 | 0.003333 | 0.01333 | 0.06667 | 0.400 |
| CB SSB / ATS Mini | 40 | 0.002667 | 0.01333 | 0.02667 | 0.400 |
| IC-7100 | 1 | 0.0003333 | 0.001000 | 0.008333 | 0.0300 |
| GPSDO XO, locked | 0.0001 | 0.000006667 | 0.0001000 | 0.0004000 | 0.00300 |
| GPSDO TCXO, locked | 0.0001 | 0.000003333 | 0.00005000 | 0.0002000 | 0.00150 |
| GPSDO OCXO, locked | 0.0001 | 0.000001667 | 0.00001000 | 0.00005000 | 0.000300 |

If the same 4%-in-300-s heuristic is applied to a **pairwise** 200 ppm
offset magnitude, it gives 0.0267 ppm/s, or 0.80 Hz/s at 30 MHz. Applied
to two independent ±200 ppm endpoints, it gives 0.0533 ppm/s and
1.60 Hz/s. That proportional increase follows from the heuristic and
does not follow from quartz physics. It is reasonable to widen the offset
search for the stated equipment while obtaining independent evidence for
slew. The present ordinary crystal preset declares 100 ppm pairwise.

The existing bound can be used for reproducible scenario comparisons.
For a locally measured installation, state the independent offset,
motion and timing envelopes, and compare the measurement's gate and
shortest resolved event with the receiver aperture. A measured override
has this value only when the chosen passband, guard and receiver
geometry admit it. Offset-only uses the whole declared envelope where
the receiver supports it. Where equipment is unknown, warming rapidly,
or in GPSDO holdover, the narrow locked or settled settings can miss the
signal. The configured environment and its assumptions should be explicit
in any performance claim. The 1,000 Hz/s maximum allowed by the override
is a software validation limit.

## Existing apertures and repeated history

Matrix's ordinary plan can use constant-frequency trials and budget
projection loss relative to the nearest trial at the word midpoint. With
an S-Lipschitz carrier, motion alone stays within ST/2 of that midpoint
frequency for a word of duration T. For guarded rate-bounded scoring,
the trajectory bank uses rounded endpoints of the DATA aperture. With
chord c(u) = (1−u)f(0)+u f(T), the bound follows by weighting the distances
to the two endpoints,

```text
|f(uT) − c(u)| ≤ 2 S T u (1−u) ≤ ST/2.
```

A continuous triangular frequency excursion attains ST/2 at u = 1/2
with equal endpoints if the offset extent permits it. Coding and section
scoring use an additional lattice and within-section allowance.
Increasing S can widen endpoint hypotheses and section projection
bandwidth, increasing noise and false-trial opportunity. A profile can
become inadmissible even when its RF offset remains inside the analog
passband. If a validated second-derivative bound K is available, chord
residual is at most KT²/8 for that smoother model, by the interpolation
remainder. This can save work on smooth intervals. A known or suspected
event can invalidate that assumption. The historical 24-hour sinusoid
fixture is a particular stress trajectory. Its lower-dimensional fit is
evidence for the tested shape, geometry and conditions.
[Matrix carrier trajectory source](../../../src/matrix/carrier_trajectory.hpp),
[Existing coverage and limitations](../../algorithms-matrixModem/fsk-long-duration.md#bounded-trajectory-and-projection-loss)

A different operation is the [experimental received-history
correlator](../../algorithms-matrixModem/Sol-6.2/received-history-drift.md).
It compares repeat motifs of duration T separated by lag L. After timing
alignment the cross-product instantaneous frequency is f(t+L)−f(t).
A constant common CFO cancels from that frequency term, leaving a constant
phase factor. Under a constant slope a, the remaining frequency is aL.
Under a continuous rate bound S, its magnitude is within SL and its own
rate can be as large as 2S. A constant-frequency history bank must also
budget within-window variation in that difference. If a validated
second-derivative bound K applies, the latter rate is bounded by KL as
well. Integrating the phase terms and charging sample alignment and path
change are necessary even when the absolute CFO cancels from the ideal
statistic.

For identical aligned copies and rectangular weighting, a constant
relative-frequency error r leaves the power response sinc²(πrT), where
sinc(z) = sin(z)/z. A half-grid error of 0.25/T costs about 0.91 dB in this
ideal model. One illustrative grid spacing is 0.5/T. At T = 0.64 s,
L = 0.64 s and S = 0.4 Hz/s, the relative bound is ±0.256 Hz and the
half-grid allowance is about 0.391 Hz. With the same T and L = 30 s,
the bound is ±12 Hz, giving roughly 31 trials on this grid if it is
centered at zero and extends to the nearest covering bins. The
first example is a pure linear-drift comparison. Neither count includes
timing hypotheses or fast departures within the aperture. The received
template also carries noise, and fading can change the channel between
copies. The repository's earlier test gives a concrete low-SNR penalty
relative to a known-template detector. [Received-history calculations and
fixed-seed comparisons](../../algorithms-matrixModem/Sol-6.2/received-history-drift.md),
[Moose, repeated-symbol frequency estimation, 1994](https://calhoun.nps.edu/bitstream/handle/10945/62145/Moose_Technique_for_Orthogonal_Frequency.pdf?sequence=1)

## Implementation candidates and discriminating tests

| Approach | When to evaluate it | Limitation to test |
| --- | --- | --- |
| Preserve amplitude and rate bounds with existing constant or guarded apertures | A direct baseline with simple assumptions and a continuous trajectory. Fit scope and an envelope to measurements separately. | Wide ST and many trials can consume sensitivity and backlog capacity. In-range points are not enough if the signal moves out of the sampled band between them. |
| Coarse carrier/rate grid, then local linear frequency or piecewise continuous history | Drift on short resolved intervals is smooth or section scores can support a few change points. Reuse native rolling rows and known interval geometry. | Under weak signal or long gaps the best path can be ambiguous. Track more than one plausible path when necessary. Count the alternatives in false-admission and work budgets, including reversals and incorrect timing hypotheses. |
| Start with amplitude and empirical multiscale motion, then widen or reacquire | Use short/long lag envelopes measured under an identified regime. Evidence-driven innovation or loss of tracking can trigger a wider pass. | A narrow first pass can lose the correct history before it yields a detectable signal. The expanded path must be included in acquisition, passband, resource and false-alarm tests. Mark gaps and unscorable intervals. |
| Latent thermal and controller state | Use crystal/package temperature, airflow or telemetry where available. Compare one and two thermal constants, equilibrium g(T), a gradient/lag term and a direction/retrace state. A GPSDO state can also include estimate, integrator, quantization and freeze/relock. | Temperature far from the resonator or unobserved steering may leave parameters unidentifiable. Fit on distinct events and hold out entire devices or installations. The model should earn its complexity through lower residuals or better complete detection. |
| Stochastic phase/frequency tracking with a wider event mode | Specify colored frequency noise, measurement covariance, and discrete steps or resets. A robust smoother or a small bank of models can prioritize likely histories under moderate wander. | Gaussian covariance sets probability, not hard support. Frequency aliases across gaps with wrapped phase can be separated by 1/gap in Hz. Test correlated residuals, ambiguous wraps, mode switches and incorrect references. |
| Measured trace replay followed by synthetic boundary cases | Use measured RF output and audio injection or known time reference with independent truth. Add adversarial smooth ramps and reversals, explicit steps and gaps, matched stationary controls and mixed regimes. This is a validation method and can also seed representative model parameters. | Raw traces from one unit carry measurement artifacts and do not establish tail coverage. Avoid trace overlap between fitting and holdout. Preserve phase through rate changes and change state explicitly for retunes or loss of samples. |

Local linear frequency corresponds to quadratic phase. A tracking
paper on intermittent wrapped phase illustrates the need to keep multiple
phase-wrap hypotheses across gaps. A 2026 TCXO time-fusion method uses
phase, fractional-frequency error and drift state and discusses limits
to extrapolating a linear model beyond short intervals. A 2026 simulated
LEO relative-clock study finds simple polynomial fits degrade as
flicker or random-walk FM grows. Those systems, reference availability
and noise scales differ from a weak-signal Matrix receiver. They supply
alternative estimation mechanisms to test. Better trajectory models and
search methods may emerge from device traces and complete receiver
comparisons. [Intermittent wrapped-phase tracking, 2014](https://wcsl.ece.ucsb.edu/sites/default/files/publications/maryam_asilomar_2014.pdf),
[Yuan et al., Sensors, 2026](https://doi.org/10.3390/s26175397),
[Weiss, Aerospace, 2026](https://doi.org/10.3390/aerospace13100944)

Use the present constant/guarded search as the baseline in any comparison.
First compare matched trajectory coverage at the actual acquisition and
DATA apertures. Next compare correct DATA, incorrect-key and quiet false
admissions, physical quiet completion, reacquisition and backlog with
matched noise and channel settings. Common RF motion, sample timing,
diffuse Doppler, phase noise and an interruption deserve independent
controls. A higher-scoring path or more accurate oscillator fit alone
does not establish improved service. Production defaults and architecture
remain a separate decision after that appraisal. [Experiment plan](../../../_appraisal/oscillator/Sol-6.2/measurement-plan.md),
[Native Matrix replay limits](../../../docs/matrix-modem.md#native-coverage-and-replay-checks)
