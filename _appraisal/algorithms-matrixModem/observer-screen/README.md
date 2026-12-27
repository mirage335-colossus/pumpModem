# Idealized wideband observer screen


This small calculation isolates the energy detector's search penalty as a function of frequency uncertainty and observation duration. It is an observer-model illustration, not a Matrix Modem result, an LPI guarantee, or a propagation simulation.

## Model

The signal is a single constant-amplitude tone in each 160 ms look. Tone locations are orthogonal on a 6.25 Hz grid. `K` counts possible tone locations, increasing the observer's frequency search span from one grid location to 352 locations (about 2.2 kHz). `L` is the number of looks, so total observation duration is `0.16 L` seconds. One known FHSS schedule selects one tone per look. Each candidate schedule predicts one tone at each look. The schedules are constructed to be mutually orthogonal. Under the null hypothesis every complex coefficient is independent circular Gaussian noise with variance `N0`. Under the alternative, the signal adds deterministic complex coefficients, with unknown phase, whose total energy is `E`. The signal energy divided by `N0` is held fixed as `K` and `L` change.

The primary statistic for each searched schedule is its summed energy over `L` looks. A single known schedule has a central chi-square null distribution with `2L` real degrees of freedom and a noncentral chi-square alternative with noncentrality `2E/N0`. A bank of `J` mutually orthogonal schedules reports the maximum score. Its family-wise false-alarm threshold is set to `Pfa=10^-3`, and the required `E/N0` is solved for `Pd=0.9`. The full search uses `J=K`. The sparse observer searches `J=min(K,16)` schedules, with the true schedule included in that bank. The wideband radiometer sums all `K*L` tone-look energies and uses the same total energy, false alarm rate, and detection probability.

The chi-square CDF is evaluated as a Poisson mixture of regularized gamma CDFs. This supplies an exact numerical reference under the independent complex-Gaussian, fixed-signal model, subject to floating-point evaluation and a negligible truncated Poisson tail. The experiment does not model the receiver's coded alphabet, ciphertext, an observer's search algorithm, or possible information in non-energy waveform features.

## Selected result

At `K=352`, `L=1`, the whole-band radiometer requires `E/N0=19.55 dB`. A known schedule requires `10.76 dB`, a 16-schedule search requires `11.92 dB`, and a search across all 352 schedules requires `12.90 dB`. With `L=16` looks (2.56 seconds) at the same *total* signal energy, the corresponding values are `25.27`, `14.05`, `14.92`, and `15.66 dB`.

The single-look `L=1`, `K=1` row gives `10.7586 dB` for fixed amplitude and unknown phase under energy detection. A separate exact Rayleigh-fading control uses one complex coefficient whose power is exponential. For `Pfa=0.001` and `Pd=0.9`, it requires mean `E/N0=18.0998 dB`. The control evaluates `Pfa=exp(-threshold)` and `Pd=exp(-threshold/(1+rho))`, with `threshold=-ln(Pfa)`, and returns the requested probabilities. This large difference illustrates how a deep fade in even one observation changes sensitivity. It does not represent coding or interleaving across fades.

The companion [`detectability-cn0.svg`](results/detectability-cn0.svg) fixes `K=352` and converts each energy threshold to mean received `C/N0` in dB-Hz as `10log10(E/N0) - 10log10(T)`, where `T=0.16 L` seconds. At `T=0.16 s`, the radiometer, known schedule, sparse 16-schedule search and full search require respectively `27.51`, `18.72`, `19.88` and `20.86 dB-Hz`. At `T=2.56 s`, they require `21.19`, `9.96`, `10.84` and `11.58 dB-Hz`. Thus the minimum mean power per noise density decreases with a longer observation even as the required total energy increases. This is the fixed-total-energy comparison. At fixed received power, total energy instead grows in proportion to duration, so the plot should not be read as an energy efficiency gain.

For fixed total energy and a known true schedule, adding frequency alternatives does not cost the matched detector energy in this orthogonal idealization. Searching more alternatives adds a multiple-comparison cost, while summing noise across the full band makes the radiometer's required energy grow more rapidly. These curves describe detector structure under the stated model. They do not imply that a real adversary uses only a radiometer, that FHSS conceals spectral or cyclostationary structure, or that encryption makes signal presence unknown.

## Limits and next discriminator

- The 352-location grid spans approximately 2.2 kHz at 6.25 Hz spacing. The code assumes perfect tone orthogonality and a correct per-look schedule. Offset error, oscillator drift, Doppler spread, multipath, filter shape, spectral leakage, impulsive noise, narrowband interference, correlated fading, and noise-power uncertainty are absent.
- The main curves use fixed amplitude, not Rayleigh fading. The separate single-look Rayleigh control is an analytic boundary case, not a comparison sweep. A realistic follow-up should use independent, correlated, and measured fading together with a fixed total energy and calibrated receiver and observer noise models.
- Holding total energy fixed while increasing `L` lowers average received power. At fixed power, energy instead increases with observation time. Both conventions matter for a covert-communication claim.
- Search schedules are assumed mutually orthogonal. Real schedule banks can overlap strongly, and unknown schedule generation may create further statistics beyond these energy scores. The sparse curve conditions on the correct schedule being in the 16-entry bank.
- The wideband radiometer uses known noise variance. Noise uncertainty, an adversary's antenna and front end, propagation to the adversary, observation bandwidth, operational threshold, and false-alarm budget are unspecified.
- This model reports detection energy at fixed error probabilities. It does not calculate information leakage, decoding success, semantic inference, legal detectability, or low-perception-of-interference performance.

The next useful calculation is a paired observer and intended-receiver study using the same finite waveform records, with fixed-energy and fixed-power panels, uncertain noise, realistic schedule overlap, and channel trajectories from the maintained HF model evidence. Keep the observer's signal prior explicit, and measure false alarms and misses on independent holdouts.

## Reproduce

```sh
c++ -O3 -std=c++20 -Wall -Wextra -Wpedantic detectability.cpp -o /tmp/matrix_observer_screen
/tmp/matrix_observer_screen > results/detectability.csv
python3 -I plot.py
```

`results/detectability.csv` contains all 30 combinations of six `K` values and five `L` values. `results/detectability.svg` plots the required total energy versus `K`; color distinguishes detector and line style distinguishes observation duration. `results/detectability-cn0.svg` plots the converted required received `C/N0` versus duration for `K=352`. Both searched banks condition on the correct schedule being present. The executable prints the independent Rayleigh control to standard error. An independent integer-Poisson recurrence check of all 120 rounded energy thresholds recovered `Pd=0.9` within `7.7×10⁻⁸`. The CSV and line plots are retained as reproducible theoretical evidence for this appraisal. A matched sampled waveform and receiver/observer capture study should complement this illustration and test how its assumptions transfer. Replace this calculation only with a corrected or extended calculation that carries its values, assumptions and provenance forward.

## EME Focused first-tone detection

**Theoretical correction for Matrix Observer/RX.** At the Console's nominal
EME link, an observer that records every possible RF channel can detect
activity in the first tone with hopping off or on. The earlier apparent
increase in visibility with FHSS came from changing the observation model
as the frequency span grew.

### Reconstructing the earlier estimate

At revision `e7cbb8b0`, the [link planner](../../../src/matrix/link_plan.cpp)
used a Gaussian radiometer over the whole hop set and several candidate
subbands. The Console preset has 1.5 kW DATA power, 186 dB equivalent loss,
−178 dBm/Hz noise, 5.8 GHz shift, 3 dB requested reserve, crystal baseband,
verified GPSDO XO RF reference and EME Focused spread. The resulting
`C/N₀ = 10 log10(1.5 × 10⁶) − 186 + 178 = 53.76091 dB-Hz` already accounts
for both antennas. Auto selected 32 flat tones of 32 ms each, 64 positions
at 31.25 Hz spacing and a 2 kHz band in all three cases. The hop modes have
four 400 ms dwells with 10, 10, 10 and 2 flat tones. The first hop
alone lasts much longer than any detection time below.

| Setting | Noise bandwidth of winning sum | Looks | Required active integration | Credited time per word | Earlier Observer/RX |
| --- | ---: | ---: | ---: | ---: | ---: |
| Off | 2 kHz | 1 | 500 µs | 1.024 s | 0.00048828× |
| Fake EU | 40 kHz | 4 | 100 µs | 1.184 s | 0.00008446× |
| Fake FCC | 150 kHz | 14 | 93.33 µs | 1.184 s | 0.00007883× |

The minimum observation was one complex sample at the chosen noise
bandwidth. The wider sum also modeled the **signal** as fresh Gaussian
draws across that entire bandwidth. In reality just one tone is active,
and its fading stays correlated across these short times. Extra recorded
channels add noise, without creating extra independent versions of the
tone. The old calculation also credited both ramp edges at full power,
ignored leading quiet and treated each tested band separately at 1% false
alarm. Its active integration divided by credited exposure was never the
delay from a scheduled start. Multiplying that ratio by the padded word
length cannot reconstruct physical onset time.

### Detector and controls

Take a same-site recording with white Gaussian noise of known density.
The observer knows the arrival time, corrected tone grid and envelope,
but has neither the key nor the opening tone or RF selection. Let `M`
be the number of possible RF channels. At **one preselected endpoint**,
form one complex projection per possible tone and channel, using the
first tone's voltage envelope as the time weight. Normalize each squared
magnitude to unit mean under noise. Its noise tail is `exp(−z)`, so
`z = ln(64 M / 0.01)` keeps the probability of any false detection at
most 1% by the [Bonferroni inequality](https://itl.nist.gov/div898/handbook/prc/section4/prc473.htm).
This remains valid for correlated projections and overlapping channels.
Counting only the correct projection gives a sufficient time for 90%
detection. The threshold can be conservative, particularly for closely
spaced tones that a short window barely resolves. This calculation does
not add independent trials for successive candidate endpoints. An observer
that repeatedly tests different start or stop times needs a new budget.

Use seconds from the leading edge of the received **emission**, excluding
the initial silent guard and common propagation time. The flat voltage
envelope is unity. The gated voltage is `g(t) = sin²(π t / (2r))` on
the rise of length `r = 20 ms`, then unity. Both vanish before zero.
Set `w(t) = g(t)`. The [Matrix channel declaration](../../../docs/channel-models.md)
has two independent equal-power circular Gaussian paths at delays 0 and
0.5 ms. Idealize its 6 Hz full two-sigma Doppler width by the covariance
`R(v) = exp(−(π · 6 · v)²/2)`. For each delay `d`, define
`b_d(t) = w(t) g(t−d)`. For integration on `[0,T]` the signal contribution
to normalized projection variance is

```text
s = (C/N₀) · Σ_d ∫∫ b_d(t) b_d(u) R(t−u) dt du / (2 ∫ w(t)² dt)
P(correct projection exceeds z) = exp(−z / (1+s))
```

Here C/N₀ is linear. Path phases cancel within each covariance and the
independent path variances add. The projection is still complex Gaussian.
The program solves for the duration that gives 0.9 on the correct
projection. The flat rows with several RF alternatives and the gated row
with a known RF channel isolate the search and envelope effects at the
same received flat power. They are controls, not extra transmitter modes.

| Onset | RF alternatives | True-tone probability at 1 ms of emission | Sufficient time from emission | From scheduled start | Time / word |
| --- | ---: | ---: | ---: | ---: | ---: |
| Flat | 1 | 0.94309 | 0.65479 ms | 0.65479 ms | 0.00063944× |
| Flat | 20 | 0.92439 | 0.81120 ms | 0.81120 ms | 0.00079219× |
| Flat | 75 | 0.91626 | 0.87525 ms | 0.87525 ms | 0.00085474× |
| Gated | 1 | 0.000158 | 9.19374 ms | 29.19374 ms | 0.0182461× |
| Gated | 20 | 0.00000790 | 9.80693 ms | 29.80693 ms | 0.0186293× |
| Gated | 75 | 0.00000211 | 10.04131 ms | 30.04131 ms | 0.0187758× |

At a **common 32 ms endpoint from the scheduled start**, the probabilities
of exceeding threshold on the true tone are 99.88% Off, 95.75% EU and
95.29% FCC. These are lower bounds on the bank's detection probability at
that endpoint. With the same flat voltage from the start, the three figures
are 99.88%, 99.84% and 99.82%. The known-channel gated control gives
96.82%. Each comparison uses its own single endpoint, never a sequence
of tests on one recording.

The guarded word lasts 1.6 s, including padding, versus 1.024 s flat.
The two 20 ms voltage ramps per dwell together add 15 ms of equivalent
flat-power energy. Thus the scheduled comparison holds flat power and
flat DATA duration fixed, with 1.084 versus 1.024 full-power seconds of
total energy per word. The flat controls hold energy and duration fixed.
The calculation omits residual oscillator error, phase noise, selective
amplitude modulation, interference, transmitted cover and Helper.
There is no evidence here for a general privacy advantage, a change in
decoding reliability, or physical interception probabilities at another
station. Real lunar delay and Doppler depend on geometry and illumination.
[EME path measurements](https://wsjt.sourceforge.io/EME2010_K1JT.pdf#page=5) ·
[Scattering and delay–Doppler coupling](../../../_ref/highFidelity-triple_Robust_Modem/Fable-5.2/40-eme-lunar-scattering-and-geometry.md#delaydoppler-coupling)

### Reproduce the EME comparison

Run in this directory with a C++20 compiler.

```sh
c++ -O2 -std=c++20 -Wall -Wextra -Wpedantic eme-onset.cpp -o /tmp/eme-onset
/tmp/eme-onset
```

[The reference](eme-onset.cpp) uses composite midpoints, separately
starting each path at its causal onset. It checks the flat zero-Doppler,
zero-delay variance against `(C/N₀) T` and checks 256 versus 512 nodes per
path to relative time error below 0.0001. The [native test](../../../tests/test_matrix_wire_vectors.cpp)
checks the production planner against these numbers. Production uses
eight-point Gauss–Legendre integration split at each envelope edge. Both
use the continuous voltage envelope and ideal Gaussian covariance, avoiding
time resolution set by a receiver's sample rate. They approximate the
sampled ramps and finite-filter fading generator. Agreement checks
numerical integration only. See the [operating guide](../../../docs/matrix-modem.md#observerrx-time)
for the bounded first-tone window and longer searches.

## Observer estimates across Matrix presets

The initial correction above applied only to EME Focused. It left the
other presets, weaker-signal fallback and Auto dwell selection on the
earlier independent Gaussian signal model. They now use a single
[native observer calculation](../../../src/matrix/data_observer.cpp).
For each candidate the planner supplies the waveform, nominal C/N₀,
physical IQ rate and [declared propagation](../../../src/matrix/link_plan.cpp).
Replays use their effective C/N₀ after attenuation and any energy cap.

### Scope and the opening tone

Assume continuous capture of all possible RF channels, known white noise,
corrected frequencies and a known DATA arrival time. One detector and
one endpoint are chosen from the declared parameters before looking at
samples. A union bound covers all frequency hypotheses in that detector.
The observer needs no key. Detection refers to activity, independent of
successful synchronization, identification or payload recovery.

The single-projection calculation above applies to every declared diffuse
link, with its own delay and full two-sigma Doppler width. Matrix uses
independent Gaussian rays for all nonzero planning spreads. A flat channel
instead has a deterministic complex displacement of unknown phase. With
noise power normalized to one, twice the observed power has a
[noncentral chi-square law](https://www.boost.org/doc/libs/latest/libs/math/doc/html/math_toolkit/dist_ref/dists/nc_chi_squared_dist.html)
with two degrees of freedom and noncentrality twice the integrated E/N₀.
The planner evaluates its Poisson mixture of gamma tails. The independent
reference integrates the displaced Gaussian over the noise acceptance
disk. At 1% total false alarm it finds 11.29155 dB required E/N₀ for
32 possible tones, 13.06569 dB for 32 × 200 and 12.63693 dB for 352 × 4.

A continuous model for the 99.29 dB-Hz Acoustic preset gives a formal
1.59 ns flat onset. The Console reports a sufficient aperture of one
per-channel IQ interval (31.25 µs) and marks this resolution limit.
Selecting more RF channels cannot shorten this minimum. It is an
observer assumption, not a physical lower limit.

**27 December 2026 update.** The one-interval result above describes
the earlier model. The [current Console estimate](../../../docs/matrix-modem.md#observerrx-time)
integrates the squared gains of the sampled rise on a flat channel.
The fixed-frequency Acoustic preset starts with a zero sample and
needs three samples at 8 kHz (0.375 ms) at 99.29 dB-Hz. For longer
observations, the [rendered IQ checks](../../../docs/validation.md#matrix-observer-on-rendered-data)
also test a detector that sums power over the public tone grid without
tracking phase across keyed changes.

### Integration after the first projection

Use only flat pieces after both paths arrive. Trim the delay again after
a tone change for a tone projection. A radiometer can keep the energy of
the preceding tone's echo within the same band. The elapsed time includes
quiet, ramps, discarded fragments and padding. Across repeated words the
energy statistic persists while the unknown choices restart. A partial
last rolling dwell contributes its real flat extent to the full-band
detector. The rolling tone-power search uses complete dwells, or the
single word if shorter than one dwell.

For a tone-power search, split stable pieces into rectangular looks of
duration at most half an inverse Doppler width. Sum powers so changes of
phase between looks need no private information. If there are K possible
tones and M RF choices, a bank over J tone selections and H dwell
selections has at most K^J M^H paths. An observer could maximize the sum
over allowed choices without knowing the true path. The estimate requires
success on that path alone. Repeated looks within a stable piece share its
frequency choice. For ordinary words with h dwells in m tones, a prefix
of j tones including word restarts has H ≤ 1 + (j−1)h/m. For rolling holds
of duration t and complete dwells of duration d, a prefix of h such dwells
has at most hd/t tone boundaries inside its flat intervals. Allow a fresh
tone choice at each word start. The planner uses upper bounds for the
number of looks and trials and truncates to the guaranteed clean exposure.

Other candidates sum power over one RF channel in the opening dwell
(searching M possible channels) or the full union of the RF bands over
arbitrarily many DATA words. Overlapping frequencies count once in the
union. These radiometers assume the credited signal power is captured
within the bands. Unknown filtering or energy lost outside the selected
bands changes the result.

For linear C/N₀ = C, Doppler width D, exposure L and look length l, define

```text
F(z) = [sqrt(π) z erf(z) − (1 − exp(−z²))] / z²,    F(0) = 1
E = C L F(π D l / sqrt(2))        for equal rectangular tone projections
E = C L                          for full energy capture
V = min(E², (C L)² F(π D L))     for diffuse paths
V = 0                            for a deterministic flat channel
```

F is the mean of exp(−z²(x−y)²) over the unit square. Projection energy
uses the voltage correlation R. The second trace of the signal covariance
uses |R|². Compressing gaps can only increase this correlation. Unknown
path phases can reduce it and orthogonal projection cannot increase that
second trace. When look lengths differ, using their maximum gives a lower
bound on E. The input-energy term in V must still use the full C L.
The bound also follows by taking the larger of the rank-one log determinant
bound and the second-trace bound below, both increasing in E.

Let n bound the trace of the unit-normalized noise covariance, whose
operator norm is at most one. For disjoint normalized projections use
the number of looks. For a radiometer use bandwidth times flat exposure.
Set x = ln(number of paths / 0.01). Add the following excess to the
actual noise mean. It follows from the [Gaussian quadratic-form bound,
Proposition 1](https://arxiv.org/pdf/1110.2842#page=1) applied to the two
real components of circular complex noise.

```text
b = sqrt(2 n x) + x
a = V / E
log P(miss on true path) ≤ min over u ≥ 0 of
    u b + n (u − log(1+u)) − (E/a) log(1 + a u/(1+u))
```

At a = 0 the last term is −E u/(1+u). To obtain the diffuse bound, factor
the noise determinant out of the Gaussian Laplace transform. The noise
eigenvalues lie in [0,1], so the remaining signal coefficient is at least
v = u/(1+u). For signal eigenvalues s, apply Jensen's inequality to the
decreasing convex function log(1+v s)/s with weights proportional to s.
This gives a lower bound on the sum of the signal log determinants using
the ratio of the second trace to the first. The planner solves for the
nonnegative minimizing u and tests against ln(0.1). No signal diversity
is inferred from vacant RF channels. [Background on energy detection in
fading](https://doi.org/10.1049/el.2014.0010)

These bounds can be loose. If the single projection falls short, the
planner compares the sufficient times from the other available detectors.
Changing detector, crossing a dwell boundary or exhausting all usable
pieces of a word can produce a step. A value above 1× does not prove
that activity in one word is undetectable. Auto retains the existing
heuristic of comparing against each candidate's actual **padded** word.
A blind time search, repeated alarms, direct leakage, varying RF paths,
key-assisted reception and cover require separate models.

### Reproduction and checks across presets

The [reference above](eme-onset.cpp) also evaluates Sub9 and the VHF/UHF
presets by split-grid midpoint integration. For HF Worst it integrates
the triangular lag density numerically and minimizes the exponential
bound by a bracketed search. At 200 Hz linear C/N₀, 30 Hz width, 7 ms
delay and 6.144 s tones, the first sufficient endpoints are look 22 at
372.892 ms Off and look 30 at 586.203 ms over 200 channels with 40 s
dwells. The native formula and independent 2,048/4,096-interval
calculation agree to the displayed precision. Both numbers are bounds
for the same detector model.

That HF control uses the former Console link inputs. The updated Console
uses 2 mW, 140 dB path loss, −146 dBm/Hz noise and an IC-7100 shift
oscillator. Its 9.0103 dB-Hz C/N₀ gives an Auto word of 3276.8 s.
Before the shorter rolling visits, the native tone-power estimate was 57.5697 s with hopping off and
3816.72 s for either named mode at the resolved 20 s dwell and 200
channels. The latter assumes continued DATA across words. The
[native regression](../../../tests/test_matrix_wire_vectors.cpp)
checks these updated inputs and the original control remains unchanged.

The [HF tone-duration comparison](hf-tone-duration.md) holds word energy
fixed with hopping off and checks the effect of shorter visits and partial
final tones on the modeled detection time. With ten visits the estimate
selects the wideband detector at 850.547 s with hopping off and about
170,786 s for either 200-channel list at a 20 s dwell. The latter bound
assumes continued DATA across many words. The increase comes from the
detector model switching to the radiometer. It cannot quantify the change
in a real observer's detection time.

[Console preset checks](../../../tests/test_gui_matrix.cpp) and
[native checks](../../../tests/test_matrix_wire_vectors.cpp) cover
the [operator table](../../../docs/matrix-modem.md#observerrx-time).
A fixed-geometry sweep at 0.125 dB increments from −20 through 80 dB-Hz
returned positive, finite times nonincreasing with receive level for
the 16 accepted combinations of six presets with Off, Fake EU and Fake
FCC. Sub9 rejects both hop modes. The sweep checks numerical behavior,
not the physical accuracy of a particular propagation or noise model.
