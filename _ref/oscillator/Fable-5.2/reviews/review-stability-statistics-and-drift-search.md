# Oscillator stability statistics, wander models and drift-rate search bounds: evidence review

Research review, 12 December 2026. Scope: (a) what standard oscillator-stability
statistics say about the largest frequency change and rate of change in a window,
(b) how frequency wander is modelled and simulated, (c) how other weak-signal and
long-integration systems choose drift-rate search bounds and account for
unmodelled drift. It ends with a comparison of candidate definitions of a
default "slew" for search boundaries. This is a literature review with a few
theoretical checks. It contains no measurement of oscillator hardware.

Conventions used throughout:

- Evidence class: **[P]** peer-reviewed, **[S]** standard, recommendation or
  standards-body handbook, **[M]** manufacturer, **[C]** community or
  institutional documentation, working-group contribution, trade article or
  source code, **[A]** anecdote.
- **[derived]** marks a result worked out for this review. The steps are given
  where it first appears, and numerical values come from
  `_appraisal/oscillator/Fable-5.2/literature-checks/drift_statistics_checks.py`
  (output in `drift_statistics_checks.out.txt`). These are theoretical values
  for idealised models and have not been checked against hardware.
- "Opened" means the full text was read. "Abstract only" means only the abstract
  or record page was read. Identifier status is listed in the last section.
- Symbols: y = fractional frequency, x = time error, ν0 = carrier frequency,
  τ = averaging time or lag, T = record or integration length, σ_y(τ) = Allan
  deviation (ADEV), h_α = power-law coefficients of S_y(f) = Σ h_α f^α.
- **An Allan deviation is an RMS statistic of a two-sample frequency difference.
  It is not a maximum excursion and it is not a slew rate.** Every place below
  that turns an ADEV into a bound states the extra assumptions needed.

Limits of this review: the shared web-search allowance ran out part-way through.
Topics that then relied on known addresses only are named in each Gaps list and
in the last section. Several classical sources could not be opened and are
listed as not accessed.

## Stability statistics: what they define, and what an ADEV curve can and cannot say about the largest frequency change or df/dt

### Takeaway

The standard variances (Allan, modified Allan, Hadamard, Total, Theo, TDEV) are
RMS measures of first or second differences of τ-averaged frequency for
stationary random noise after systematic effects are removed. By definition
ADEV fixes the RMS of the τ-averaged two-sample frequency step exactly, at
√2·σ_y(τ). It fixes nothing about a maximum without a distribution assumption
and a count of windows, and it fixes nothing about an instantaneous df/dt
without a declared bandwidth or aperture. The telecom standards are the place
where peak statistics are formalised. They define MTIE and MAFE as specified
percentiles, and state that a peak measure under drift has no theoretical bound.

### Cited Findings

Definitions and intended use

- ITU-R TF.538-4 (07/2017) recommends S_y(f), S_φ(f), S_x(f) in the frequency
  domain and σ_y(τ), Mod σ_y(τ), σ_x(τ) (TDEV), the time-varying σ_y(t,τ) and
  TheoBR in the time domain. Its Eq. (7) defines the Allan variance as
  σ_y²(τ) = ½⟨(ȳ_{k+1} − ȳ_k)²⟩ for adjacent τ-averages with zero dead time,
  computed on residuals after known systematic effects are removed. [S] —
  [ITU-R TF.538-4](https://www.itu.int/dms_pubrec/itu-r/rec/tf/R-REC-TF.538-4-201707-I!!PDF-E.pdf)
- TF.538-4 Eq. (23) gives the power-law conversion
  σ_y²(τ) = h₋₂(2π)²τ/6 + h₋₁·2 ln 2 + h₀/(2τ) + h₁[1.038 + 3 ln(2πf_hτ)]/(4π²τ²)
  + h₂·3f_h/(4π²τ²), with f_h the measurement-system cut-off. Table 1 gives the
  log-log slopes of σ_y²: random-walk FM +1, flicker FM 0, white FM −1, flicker
  and white PM −2. Assumptions: stationary noise, band limit f_h, 2πf_hτ ≫ 1. [S] —
  [ITU-R TF.538-4](https://www.itu.int/dms_pubrec/itu-r/rec/tf/R-REC-TF.538-4-201707-I!!PDF-E.pdf)
- TF.538-4 "recommends 2" requires that non-random phenomena be recognised when
  a stability figure is stated: any time dependence of the statistic, the method
  used for systematic behaviour such as linear drift (with its averaging time and
  bandwidth), and the environmental sensitivities. "recommends 3" requires the
  bandwidth f_h, total measurement time and confidence. Its closing text says
  deterministic variations, periodic or monotonic, are not covered by these
  measures. Periodic ones go to harmonic analysis and monotonic ones to linear
  or higher-order drift terms. [S] —
  [ITU-R TF.538-4](https://www.itu.int/dms_pubrec/itu-r/rec/tf/R-REC-TF.538-4-201707-I!!PDF-E.pdf)
- TF.538-4 lists IEEE Std 1139-2008 as the basis already adopted by major
  laboratories. It introduces Theo1, TheoBR and TheoH to extend the usable τ
  beyond the usual 20 % of record length for AVAR. [S] —
  [ITU-R TF.538-4](https://www.itu.int/dms_pubrec/itu-r/rec/tf/R-REC-TF.538-4-201707-I!!PDF-E.pdf)
- NIST SP 1065 (Riley, 2008) states that a stability analysis is normally made
  on one device, not a population, and assumes the stochastic part is stationary
  and ergodic. If the analysis shows otherwise the record may need partitioning.
  It advises characterising and removing deterministic factors such as drift and
  temperature sensitivity before analysing noise (§2 introduction). [S, NIST
  handbook] —
  [NIST SP 1065](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf)
- SP 1065 describes the Hadamard variance as rejecting linear frequency drift
  and handling more divergent noise, at lower confidence for a given τ. It lists
  Greenhall's "Does Allan variance determine the spectrum?" (1997) and "Spectral
  ambiguity of Allan variance" (1998) among the Allan-variance references. Those
  two papers were not opened. [S] —
  [NIST SP 1065](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf)
- Rubiola and Vernotte (IEEE Trans. MTT 2023) normalise AVAR, MVAR, PVAR and
  HVAR so each responds to a linear drift D_y as σ_y²(τ) = ½D_y²τ². They state
  that HVAR is a second-difference variance, converges for 1/f³ and 1/f⁴ FM and
  is blind to linear drift. They call it a specialised tool for strong slow
  phenomena, for example without temperature stabilisation. For white FM h₀ the
  variances read 0.50, 0.25, 0.33 and 0.60 times h₀/τ (Allan, modified,
  Hadamard, parabolic). [P] —
  [Rubiola and Vernotte 2023](https://arxiv.org/abs/2201.07109)
- The same paper notes that the Allan transfer function resembles an octave
  band-pass near f ≈ 0.45/τ with significant side lobes, that AVAR does not
  converge for white and flicker PM without a low-pass at f_H, and that the
  non-overlapping estimator responds erratically to cyclic disturbances of
  period about 2τ, such as the diurnal temperature. [P] —
  [Rubiola and Vernotte 2023](https://arxiv.org/abs/2201.07109)
- Vernotte et al. introduce the parabolic variance PVAR, based on a
  least-squares fit of phase. The abstract reports it nearly as good as AVAR for
  detecting random walk and drift and better than MVAR in their simulations.
  Abstract only. [P] — [Vernotte et al. 2016](https://arxiv.org/abs/1506.00687)

Drift estimators

- SP 1065 §5.19–5.22 defines drift as the systematic change in frequency from
  all effects and aging as the internal part. It says drift is usually measured
  under conditions held as constant as possible so as to approximate aging.
  Table 13 pairs each estimator with the noise for which it is best: quadratic
  fit to phase (white PM), average of second differences of phase (random-walk
  FM), three-point fit (white and random-walk FM), linear fit to frequency
  (white FM), bisection of frequency (white and random-walk FM), log fit
  (stabilisation), diffusion √t fit. Suitability is judged by whiteness of the
  residuals. [S] —
  [NIST SP 1065](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf)
- ITU-T G.810 (08/96) §4.5.4 defines frequency drift as the rate of change of
  fractional frequency deviation caused by ageing and external effects, requires
  the external factors to be stated, and notes it includes higher-order drift as
  well as the linear rate. §4.5.5 separates systematic drift effects from
  stochastic fluctuations characterised by the Allan-family variances. [S] —
  [ITU-T G.810](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.810-199608-I!!PDF-E&type=items)

Peak statistics: MTIE, percentile MTIE, MATIE and MAFE

- G.810 Appendix II.5 defines MTIE(τ) as a specified percentile β of the random
  variable "largest peak-to-peak time error in any window of length τ within the
  measurement period T". A single record gives only a point estimate. For M
  independent measurement periods it gives the order-statistic confidence
  P{X_r ≤ x_β ≤ X_s} = Σ_{k=r}^{s−1} C(M,k) β^k (1−β)^{M−k}. [S] —
  [ITU-T G.810](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.810-199608-I!!PDF-E&type=items)
- G.810 II.5 also states that MTIE grows as τ where a frequency offset
  dominates, and that where a linear frequency drift dominates MTIE is not
  theoretically bounded, so the estimate keeps rising as the record lengthens.
  It rates MTIE as suited to buffer sizing and ADEV, MDEV and TDEV as more
  informative about noise but unsuited to buffer sizing. [S] —
  [ITU-T G.810](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.810-199608-I!!PDF-E&type=items)
- Bregni and Tavella (IEEE ICC 1997) explain the percentile redefinition. For
  Gaussian phase the peak-to-peak range is unbounded in principle, a
  single-record MTIE depends on the realisation and on T, so ITU-T redefined
  MTIE as a level not exceeded in more than, say, 99 % of cases. For Gaussian
  white PM with independent samples they derive the range distribution and the
  β-percentile numerically. With σ = τ₀σ_y(τ₀)/√3 they find MTIE at 99 % ≈ 9.5σ
  for τ = 10⁵τ₀. They report that the estimate comes out too low wherever slower
  noises are present. [P] —
  [Bregni and Tavella 1997](https://bregni.faculty.polimi.it/papers/icc97_44_6.pdf)
- SP 1065 §5.2.17 calls MTIE a peak statistic that is very sensitive to a
  single extreme value, transient or outlier. It says the relation between MTIE
  and Allan statistics is not completely defined and that a peak statistic has
  to be stated with a probability level. For white FM it gives
  MTIE(τ, β) = k_β·√(h₀τ) = k_β·√2·σ_y(τ)·τ with k = 1.77 (95 %), 1.59 (90 %),
  1.39 (80 %), citing Tavella and Meo (PTTI 1998), which was not opened. [S] —
  [NIST SP 1065](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf)
- ITU-T G.8260 (03/2020) Appendix I defines MATIE(nτ₀) as a specified
  percentile of max_k |(1/n) Σ_{i=k}^{k+n−1} (x_{i+n} − x_i)|, the largest
  difference between the mean time errors of two adjacent sliding windows, and
  MAFE(nτ₀) = MATIE(nτ₀)/(nτ₀), a dimensionless maximum average frequency
  error. It says that at small τ MAFE expresses the peak frequency error of a
  clock and at larger τ shows how further averaging reduces it. Confidence
  follows G.810 II.5. [S] —
  [ITU-T G.8260 (03/2020)](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8260-202003-S!!PDF-E&type=items)
- ITU-T G.813 (03/2003) specifies wander generation as MTIE masks at constant
  temperature (Option 1: 40 ns for 0.1–1 s, 40τ^0.1 ns for 1–100 s, 25.25τ^0.2 ns
  for 100–1000 s) plus a separate allowance when temperature effects are
  included (0.5τ ns up to 100 s, 50 ns beyond). The Option 1 holdover mask is
  ΔT(S) = (a₁ + a₂)S + 0.5bS² + c with a₁ = 50 ns/s (initial offset 5×10⁻⁸),
  a₂ = 2000 ns/s (temperature, 2×10⁻⁶), b = 1.16×10⁻⁴ ns/s² (ageing 1×10⁻⁸/day),
  c = 120 ns, subject to ±4.6 ppm. Option 2 holdover requires any frequency
  drift below 5.8×10⁻⁶ ppm/s at constant temperature. [S] —
  [ITU-T G.813](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items)

Extreme-value mathematics that could turn a spectrum into a "worst of N windows"

- Rice's formula gives the mean rate of level crossings of a stationary,
  mean-square-differentiable process as E[D_u] = ∫|x′| p(u, x′) dx′. For a
  Gaussian process at level 0 it reduces to (1/π)√(−ρ″(0)). For high levels the
  crossing probability approximates the probability of reaching the level. [C,
  encyclopaedia summary of Rice 1944 and Kac 1943, which were not opened] —
  [Rice's formula](https://en.wikipedia.org/wiki/Rice%27s_formula)
- For a standard Wiener process the running maximum over [0, t] is half-normal
  with mean √(2t/π). Lévy's global modulus of continuity is
  limsup sup_{|t−s|≤ε} |W(s) − W(t)|/√(2ε ln(1/ε)) = 1 almost surely, and paths
  are nowhere differentiable. [C, encyclopaedia summary] —
  [Wiener process](https://en.wikipedia.org/wiki/Wiener_process)
- Bibbona, Panfilo and Tavella (Metrologia 2008) present the Ornstein–Uhlenbeck
  process as band-limited white noise for clock modelling, with its spectrum,
  Allan variance, results on first crossing times between two barriers, and an
  improved simulation scheme for those crossing times. They note that continuous
  white noise is an idealisation that real devices always filter. [P] —
  [Bibbona et al. 2008](https://iris.polito.it/retrieve/handle/11583/2646674/132319)

### Inferences

- **Exact link between ADEV and the two-sample frequency step [derived].** From
  TF.538-4 Eq. (7), RMS(ȳ_{k+1} − ȳ_k) = √2·σ_y(τ) for any noise type. The RMS
  "secant slew" at aperture τ, defined as (ȳ_{k+1} − ȳ_k)/τ, is therefore
  √2·σ_y(τ)/τ. A pure linear drift D gives σ_y = Dτ/√2 (matching Rubiola and
  Vernotte's normalisation), so the secant slew equals D at every aperture. For
  noise it depends on aperture: white FM ∝ τ^−3/2, flicker FM ∝ τ^−1,
  random-walk FM ∝ τ^−1/2. Similarly the Hadamard deviation fixes the RMS second
  difference of τ-averages, √6·Hσ_y(τ), the RMS change of slew between adjacent
  windows.
- **Instantaneous differences are not fixed by ADEV [derived].** For random-walk
  FM, y is a Wiener process with variance rate q = 2π²h₋₂, σ_y²(τ) = qτ/3, so
  the standard deviation of y(t+τ) − y(t) is √3·σ_y(τ) (checked by simulation:
  AVAR/(qτ) = 0.327 against 1/3). For flicker FM with cut-off f_h,
  Var[y(t+τ) − y(t)] = 4∫₀^{f_h} (h₋₁/f) sin²(πfτ) df
  = 2h₋₁[γ + ln(2πf_hτ) − Ci(2πf_hτ)], which is [γ + ln(2πf_hτ)]/ln 2 times
  σ_y². The ratio of standard deviations is about 2.6 at f_hτ = 10 and 3.7 at
  f_hτ = 1000, and it grows without limit with bandwidth. For white FM the
  instantaneous variance is h₀f_h, set entirely by bandwidth.
- **No power-law model yields a Lipschitz constant [derived].** Applying Rice's
  formula to X = df/dt needs the second and fourth spectral moments of f. With
  S_y = h_α f^α cut at f_h the second moment scales as f_h³ (white FM), f_h²
  (flicker FM) and f_h (random-walk FM). Each diverges with bandwidth, and a
  Wiener path has no derivative. A hard bound on df/dt can only describe a
  band-limited or deterministic component, or a secant slope at a declared
  aperture with a stated exceedance probability.
- **Quantile bound from ADEV under a Gaussian assumption [derived].** If the
  two-sample step is zero-mean Gaussian, the union bound gives
  P(max over n windows > k·√2·σ_y(τ)) ≤ n·erfc(k/√2) whatever the dependence
  between windows. Solving for exceedance p = 0.01: k = 2.58 (n = 1), 3.29 (10),
  3.89 (100), 4.42 (10³), 4.89 (10⁴), 5.73 (10⁶). So the τ-averaged step is
  bounded by about 5.5σ_y(τ) for 100 windows and 6.3σ_y(τ) for 1000 windows at
  99 %. Gaussianity, stationarity and the absence of jumps and thermal
  transients are assumptions and are the weak point.
- **Simulated maxima for pure random-walk FM [derived, Monte Carlo].** The
  largest |f(t+τ) − f(t)| in a record of length T, in units of √(qτ) = √3·σ_y(τ)·ν0:
  median 2.46, 3.32, 3.96 and 99 % quantile 3.74, 4.46, 4.91 for T/τ = 10, 100,
  1000. In ADEV units the worst τ-lag change is about 4.3–6.9 σ_y(τ) at the
  median and 6.5–8.5 σ_y(τ) at 99 %. Growth with record length is slow, roughly
  as √(2 ln(T/τ)).
- **Frequency range within one window, by transfer of the MTIE result
  [derived].** White-FM phase and random-walk-FM frequency are both Wiener
  processes, so SP 1065's constants carry over. The peak-to-peak frequency range
  in one window of length τ is k_β·√2·√3·σ_y(τ): about 4.3σ_y(τ) at 95 %, 3.9 at
  90 %, 3.4 at 80 %.
- **Rare events are diluted in a variance and dominate a maximum [derived,
  heuristic].** One frequency step J in a record of M adjacent pairs adds of
  order J²/(2M) to AVAR and adds J in full to the maximum. This matches SP 1065's
  description of MTIE as sensitive to a single extreme value, and its statement
  elsewhere that frequency jumps signal non-stationarity.
- **Sample size for an empirical quantile [derived from the G.810 formula].**
  For the largest of M independent windows to exceed the β-percentile with 95 %
  confidence, β^M ≤ 0.05 is needed: M ≥ 299 for β = 0.99 and M ≥ 2995 for
  β = 0.999. Windows from one unit, day or thermal episode are not independent.
- **A frequency analogue of the MTIE mask exists only in part.** MAFE is a
  percentile maximum of averaged frequency error against a reference at each
  window length. Nothing opened here defines a percentile maximum of the
  two-sample frequency step, max_k |ȳ_{k+1} − ȳ_k|. That statistic would be the
  peak counterpart of ADEV and is the quantity a guarded rolling search actually
  constrains. Treat it as a proposal from this review, not an established
  measure.

### Gaps

- IEEE Std 1139-2008 and 1139-2022 were not opened (paywalled). Their content is
  represented only through TF.538-4, SP 1065 and Rubiola and Vernotte. Whether
  the 2022 revision changed any definition relevant here is unknown.
- ITU-T G.811, G.812, G.8262 and the ITU Handbook on precise frequency and time
  systems were not opened. G.8260 is cited from the superseded 03/2020 text. A
  search listing showed an 11/2022 edition, a 2024 amendment and an 08/2026
  edition, none of which was opened.
- Bregni's book, Bregni 1996 and 1997 (IEEE TIM) and Tavella and Meo 1998 were
  not opened. The white-FM MTIE constants are quoted from SP 1065.
- The Csörgő–Révész (1979) theorem on the size of Wiener increments exists
  (record seen, DOI verified) but its statement could not be opened. The
  √(2 ln(T/τ)) growth above is a comparison column in the simulation, not a
  quoted theorem.
- No publication was found that tabulates quantiles of the maximum frequency
  change or maximum df/dt over N windows for flicker FM or random-walk FM
  oscillators. The flicker case was not simulated here either.
- The Poisson approximation for high-level upcrossings of a Gaussian process
  (Cramér and Leadbetter; Leadbetter, Lindgren and Rootzén) was not opened. The
  Rice-based argument above uses only the general formula.

## Deterministic versus stochastic wander, and the time-scale dependence of "drift rate"

### Takeaway

The metrology sources agree that environmentally driven wander is to be treated
separately from noise. Either it is removed or controlled before a variance is
computed, or it is stated alongside the variance. A variance computed on data
containing temperature-driven wander is not a property of the oscillator's
noise. A drift rate taken as a secant over minutes is an average and
understates the peak rate over seconds, by a factor that depends on the
process.

### Cited Findings

- SP 1065 §5.25 says environmental sensitivity should be treated separately
  from noise, that the two can be very hard to tell apart, that environmental
  factors should be measured individually over the largest reasonable
  excursions, and that the handbook does not treat environmental sensitivity in
  detail because it depends on device and application. It also notes that a
  temperature ramp on a cable produces a rate of change of phase that mimics a
  frequency change of the source. [S] —
  [NIST SP 1065](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf)
- SP 1065 says frequency jumps indicate that the statistics are not stationary
  and that the data may have to be split and analysed in parts. It recommends
  outlier detection by median absolute deviation (a 5-sigma limit is common) as
  an adjunct to visual inspection, and says every outlier should be explained.
  §5.2.20 describes dynamic Allan and Hadamard analysis over sliding windows to
  show changes in behaviour over time. [S] —
  [NIST SP 1065](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf)
- TF.538-4 requires environmental sensitivities to be stated and excludes
  deterministic variations from its random-instability measures. It adds
  σ_y(t,τ) for time-varying instability. [S] —
  [ITU-R TF.538-4](https://www.itu.int/dms_pubrec/itu-r/rec/tf/R-REC-TF.538-4-201707-I!!PDF-E.pdf)
- Rubiola and Vernotte point to the diurnal temperature cycle as a source of
  erratic response of the non-overlapping AVAR near τ ≈ half the period. In a
  passage on two-port components they describe environmental parameters such
  as humidity and thermal drift as localised in time or periodic. [P] —
  [Rubiola and Vernotte 2023](https://arxiv.org/abs/2201.07109)
- G.813 writes its requirements in two layers, a constant-temperature mask
  (within ±1 K) and a separate temperature allowance, and notes for holdover
  that the ageing term is not meant to be measured per day because the
  temperature effect will dominate. [S] —
  [ITU-T G.813](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items)
- In the IEC/IEEE 60802 time-synchronisation work, Woods (Analog Devices, 2020)
  objected to modelling local-clock frequency as a sinusoid in time (then
  ±50 ppm at 3 ppm/s, a full swing in under 2 minutes). His review of datasheets
  found no specification of drift against time other than aging of 1–5 ppm/year,
  and he argued frequency error should be driven by temperature through a
  frequency–temperature curve and a representative thermal profile. He states
  the review is not claimed to be complete. [C, working-group contribution] —
  [Woods 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-woods-ClockModel-1220-v03.pdf)
- Hantel (2021) argued in the same group that simulating 1 °C/s (60 °C/min) is
  extreme for equipment in cabinets in controlled spaces, cited the IEC 61131-2
  change-of-temperature test of 3 °C/min plus 0.6 °C/min, and proposed ramps not
  exceeding 3.6 °C/min over a limited range. [C] —
  [Hantel 2021](https://grouper.ieee.org/groups/802/1/files/public/docs2021/60802-Hantel-Sync-Temperature-Rates-0721-v01.pdf)

### Inferences

- **Aperture scaling of an RMS secant rate [derived].** With RMS slew
  √2·σ_y(τ)/τ, the ratio of the rate seen at 1 s to the rate seen at 60 s is 465
  for white FM, 60 for flicker FM, 7.7 for random-walk FM and 1 for a true
  linear drift. From 1 s to 600 s the ratios are 14 700, 600, 24.5 and 1. A rate
  quoted without its aperture and bandwidth cannot be compared with another, and
  a published secant over minutes carries no information about the rate over
  seconds unless the process between is known to be a straight line.
- For a thermally driven component the same caution holds for a different
  reason. A first-order thermal step response has its largest slope at onset and
  a slope that decays afterwards, so a secant over a time comparable to the
  thermal time constant understates the onset rate. This is a generic property
  of a saturating response and was not taken from a source opened here.
- The two-layer structure used by G.813 (noise mask at constant temperature
  plus a declared temperature allowance) and by TF.538-4 (noise statistic plus
  stated sensitivities) is the published pattern for combining the two parts. It
  avoids folding environment into one inflated ADEV.
- A sinusoid-in-time model, such as the project's historical daily sinusoid,
  met the same objection in 60802 that it was replaced for: it has no datasheet
  basis and it ties rate and excursion together through one period.

### Gaps

- No opened source quantifies how much a minute-scale secant understates
  second-scale peak rates for a specific oscillator class. The ratios above are
  for idealised noise types only.
- Galleani and Tavella's dynamic Allan variance papers and their jump-detection
  work were not opened. They are represented only through SP 1065 §5.2.20.
- Vig's tutorial and other treatments of thermal-transient (dynamic) frequency
  response in quartz were outside this review's reach. A companion review in
  `_ref/oscillator/` covers device physics.

## Models and simulation of oscillator wander

### Takeaway

Three families are in use. Stochastic-differential-equation clock models carry
white FM, random-walk FM and a random-walk drift state with optional
deterministic drift, and have been extended with jumps. Power-law generators
add flicker, which the Wiener-driven state models do not contain.
Temperature-profile models drive a frequency–temperature polynomial with a
declared thermal cycle. Only the last family represents thermal transients, and
only the jump-extended state model represents jumps. None of the models opened
combines all three.

### Cited Findings

- Zucca and Tavella (IEEE UFFC 2005) model clock error by stochastic
  differential equations and derive the relation between the diffusion
  coefficients and the Allan variance, for use in Kalman filtering, noise
  estimation and prediction. Abstract seen in a search-result record; full text
  not opened. [P] —
  [Zucca and Tavella 2005](https://pubmed.ncbi.nlm.nih.gov/15801316/)
- Zucca and Tavella (Metrologia 2015) restate the three-state model: time
  deviation X₁, frequency deviation X₂ (the random-walk component) and drift
  X₃, each driven by an independent Wiener process with amplitudes σ₁, σ₂, σ₃.
  They extend it with jumps of chosen amplitude in phase, frequency or drift at
  deterministic epochs, a temporary frequency jump, and a variance increase on
  an interval. Jumps at Poisson-distributed epochs are left for future study.
  Short-term ADEV from white FM is σ_y(τ) = σ₁/√τ. [P] —
  [Zucca and Tavella 2015](https://arxiv.org/abs/1506.01080)
- Bibbona, Panfilo and Tavella state that the available clock models already
  cover white FM and random-walk FM, that white PM is not covered, and propose
  the Ornstein–Uhlenbeck process for filtered white noise. They also read it as
  a model of a steered clock that would otherwise wander as a Wiener process but
  is held near a set value. Their list of clock noise classes includes flicker
  PM and flicker FM without a state-model representation for them. [P] —
  [Bibbona et al. 2008](https://iris.polito.it/retrieve/handle/11583/2646674/132319)
- Ishizaki et al. (Metrologia 2024) treat clock models of arbitrary order built
  from Wiener and integrated Wiener processes. Their abstract reports that a
  higher-order Allan variance is time-independent if and only if the difference
  order is at least the order of the clock model. Abstract only. [P] —
  [Ishizaki et al. 2024](https://arxiv.org/abs/2302.05556)
- SP 1065 §8 covers noise simulation: white noise by Box–Muller, even-exponent
  power laws by integrating or differencing white noise, flicker by RC-ladder
  filtering or FFT methods (flicker cannot be described exactly by a rational
  transfer function), and flicker-walk and random-run FM by treating
  lower-order phase data as frequency data. It names Kasdin and Walter (1992)
  as a good power-law method, and adds selectable frequency offset, drift and a
  sinusoidal component to simulated data. [S] —
  [NIST SP 1065](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf)
- Kasdin (Proc. IEEE 1995) is a tutorial in two parts, simulation of stochastic
  differential equations and a digital model for generating 1/f^α noise for any
  α. Abstract seen in a search-result record; full text not opened. [P] —
  [Kasdin 1995](https://ieeexplore.ieee.org/document/381848)
- GNSS receiver analyses use the h-coefficient model. Song, Pany and Won
  (Sensors 2023) take the Allan-deviation phase-noise model of Irsigler and
  Eissfeller (2002) with TCXO h₀ = 1.00×10⁻²¹ s, h₋₁ = 1.00×10⁻²⁰,
  h₋₂ = 2.00×10⁻²⁰ s⁻¹ and OCXO h₀ = 2.51×10⁻²⁶ s, h₋₁ = 2.51×10⁻²³,
  h₋₂ = 2.51×10⁻²² s⁻¹. Vibration-induced phase noise is left out for
  simplicity. [P] —
  [Song, Pany and Won 2023](https://pmc.ncbi.nlm.nih.gov/articles/PMC10346821/)
- IEC/IEEE 60802 simulation configuration (McCall, Intel, June 2023): clock
  drift is a repeating temperature cycle passed through a cubic
  frequency–temperature relation said to be designed to match measured data.
  Parameters: −20 to +85 °C, quarter-sinusoid ramps of 125 s, 30 s holds, 310 s
  cycle, offset (ppm) = aT³ + bT² + cT + d with a = 0.00012, b = −0.01005,
  c = −0.0305, d = 5.73845. Each node gets a uniformly random position on the
  cycle, independently per node and per Monte Carlo run. [C] —
  [McCall 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Time-Sync-Simulation-Configuration-NRR-RR-Algorithms-0623-v03.pdf)
- McCall and Stanton (March 2022) state that a 1 °C/s ramp is equivalent to
  ±1.5 ppm/s clock drift in their Monte Carlo analysis, raised from ±0.6 ppm/s
  earlier, with drift limits of ±1.5 ppm/s for grandmaster and other clocks.
  Their compensation algorithms assume drift is linear over about 1 s. [C] —
  [McCall and Stanton 2022](https://grouper.ieee.org/groups/802/1/files/public/docs2022/60802-McCall-Stanton-Time-Sync-Error-Model-and-Analysis-0322-v01.pdf)
- Woods proposed the alternative form f = f₀[1 − TC(T − T₀)²] with
  TC = 0.030–0.050 ppm/°C², f₀ drawn from the frequency tolerance, and a thermal
  cycle such as −40 to +85 °C at 25 °C/min with a 5-minute soak. [C] —
  [Woods 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-woods-ClockModel-1220-v03.pdf)
- Continuous-gravitational-wave searches model a wandering frequency as an
  unbiased random walk (Suvorova et al. 2016), and later as a phase-wrapped
  Ornstein–Uhlenbeck process within each step (Melatos et al. 2021, abstract
  only). A glitch (jump) term is added to the transition matrix as a
  probability per step with a maximum fractional size. [P] —
  [Suvorova et al. 2016](https://arxiv.org/abs/1606.02412);
  [Melatos et al. 2021](https://arxiv.org/abs/2107.12822)

### Inferences

- From the McCall 2023 parameters, the largest temperature rate is
  105 °C × π/(2 × 125 s) = 1.32 °C/s at the start of each ramp, and the cubic's
  slope is +0.86 ppm/°C at +85 °C, +0.52 ppm/°C at −20 °C and −0.31 ppm/°C near
  +28 °C. The cooling ramp therefore starts near −1.1 ppm/s. [derived from the
  quoted parameters; the contribution's own plotted extremes were not read]
- The 60802 model is a physical thermal model with declared tempco and ramp. It
  sets rate and excursion separately, the rate from a thermal profile and the
  excursion from a temperature range, and it samples the operating point at
  random. This is the opposite of a sinusoid-in-time model, and it is a
  statistical model, not a worst-case one.
- Woods' parabolic formula is the tuning-fork form. Its use for a 25 MHz
  oscillator looks questionable against the cubic form used later in the same
  group. This is a reader's observation, not a finding from either source.
- For the modem's oscillator classes, a simulation that wanted to cover what
  the literature covers would need a state model (white FM, random-walk FM,
  drift), a flicker generator, a temperature process through a
  frequency–temperature curve, and a jump process. No opened source supplies
  parameters for the jump process in quartz oscillators.

### Gaps

- Galleani's 2008 tutorial on the two-state model, Zucca and Tavella 2005 (full
  text), Kasdin 1995 (full text), Timmer and König 1995, Barnes and Greenhall's
  flicker simulation and Greenhall's FFT methods were not opened. Their roles
  are known here only through abstracts, SP 1065 and later papers.
- 3GPP oscillator-drift assumptions (for example in the cellular-IoT studies)
  could not be searched for. The NB-IoT primer by Wang et al.
  ([arXiv:1606.04171](https://arxiv.org/abs/1606.04171)) was opened at abstract
  level only and its abstract says nothing about oscillator drift.
- ITU-T G.8260-series simulation models beyond the metric definitions, and IEEE
  1588 simulation models outside the 60802 contributions, were not opened.
- Wiener and Ornstein–Uhlenbeck phase-noise models from the communications
  literature (for example for carrier-recovery analysis) were not searched.
- No opened model includes micro-jumps, activity dips or thermal-transient
  overshoot of crystal oscillators.

## Coherent-integration limits from oscillators, and the loss from unmodelled drift

### Takeaway

The VLBI coherence function gives the classical link from Allan variance to
coherent-integration loss. A common rule of thumb, recalled by this reviewer
and not stated in this form by any source opened, is 2πν₀Tσ_y(T) ≈ 1 rad. It
assumes no frequency re-fit. A receiver that
searches a bank of constant-frequency trials removes the mean frequency, which
makes white FM somewhat less harmful and random-walk FM far less harmful than
the rule suggests. A linear drift of B = ḟT² bins costs about 0.24 dB at B = 1
and about 1 dB at B = 2 in a coherent sum. The same drift walking across the
bins of a fixed-bin noncoherent sum costs about 1.1 dB at one bin and 3.5 dB at
two.

### Cited Findings

- Rogers and Moran's Eq. (12), as reproduced by Doeleman et al. (PASP 2011):
  ⟨C²(T)⟩ = (2/T)∫₀ᵀ (1 − τ/T) exp{−(ω²τ²/4)[σ_y²(τ) + σ_y²(2τ) + …]} dτ,
  with ω the observing frequency in rad/s and the RMS coherence its square
  root. The extracted text of that paper shows the structure but not every
  symbol cleanly. [P] —
  [Doeleman et al. 2011](https://arxiv.org/abs/1106.0021)
- Chen et al. (PASP 2026, first 690 GHz VLBI fringes) summarise the same
  evaluation "following Section 9 of TMS": the correlator output averaged over T
  is Z₀·C(T), the mean-square coherence is (2/T)∫₀ᵀ(1 − τ/T) exp{−π²ν₀²τ²[σ_y²(τ)
  + σ_y²(2τ) + σ_y²(4τ) + …]} dτ, and total coherence is treated as a product of
  atmospheric, phasing and clock terms. They define coherence time by
  ⟨C²⟩ ≈ 0.5, obtain 92 s and 150 s for two baselines at 685 GHz, and report
  clock-limited RMS coherence of 0.96 at 10 s and 0.85 at 20 s. They state that
  the frequency-standard term is an upper bound on coherence and that the
  atmosphere and phasing dominate in practice. [P] —
  [Chen et al. 2026](https://arxiv.org/abs/2609.09886)
- The two renderings agree with each other: ω²τ²/4 = π²ν₀²τ², and both sum
  σ_y² over octave-spaced τ. [P] —
  [Doeleman et al. 2011](https://arxiv.org/abs/1106.0021);
  [Chen et al. 2026](https://arxiv.org/abs/2609.09886)
- Pany et al. (InsideGNSS 2009, a prototype with coherent integration of
  seconds) state that receiver clock error must be linear over the coherent
  interval, that a conservative bound requires the oscillator's Allan figure at
  T_coh = 10 s to be much smaller than 3.2×10⁻¹¹, that their OCXO is specified
  at about 10⁻¹¹ at 10 s, and that measured 10 s correlation losses were well
  below 1 dB. They agree with an earlier conjecture that the bound is quite
  conservative. They show parabolic residual phase per segment from satellite
  acceleration. [C, trade-journal technical article] —
  [Pany et al. 2009](https://www.insidegnss.com/auto/novdec09-wp.pdf)
- Song, Pany and Won (2023) show the tracking-loop view: oscillator Allan
  jitter falls as loop bandwidth rises, so oscillator quality sets a lower
  limit on loop bandwidth. With no dynamics a third-order loop's lower limit on
  bandwidth × integration time at 20 ms is 0.064 for their TCXO and 0.014 for
  their OCXO. Under strong dynamics the two oscillators behave alike. [P] —
  [Song, Pany and Won 2023](https://pmc.ncbi.nlm.nih.gov/articles/PMC10346821/)
- Pulsar searching treats the same loss. Ransom, Eikenberry and Middleditch
  (AJ 2002) give techniques to recover Fourier amplitude lost when a
  periodicity changes frequency during the observation and to estimate first
  and second frequency derivatives and significance. Abstract only. [P] —
  [Ransom et al. 2002](https://arxiv.org/abs/astro-ph/0204349)
- Suvorova et al. state that a semi-coherent sum of N = T_obs/T_drift blocks has
  strain sensitivity scaling approximately as (T_obs/T_drift)^{1/4}. [P] —
  [Suvorova et al. 2016](https://arxiv.org/abs/1606.02412)
- Margot et al. (AJ 2021) define a dechirping efficiency for incoherent
  drift-rate searches. No loss occurs up to ḟ_max = Δf/ΔT, and beyond it power
  smears over several channels and efficiency falls roughly as the inverse of
  the excess. See the next section for numbers. [P] —
  [Margot et al. 2021](https://arxiv.org/abs/2011.05265)

### Inferences

- **White FM without re-fit [derived].** For white FM the phase structure
  function is D(τ) = (2πν₀)²τ²σ_y²(τ) and the octave series sums to twice the
  first term, which reproduces exp(−D/2) exactly. Then
  ⟨C²(T)⟩ = 2(e^{−x} + x − 1)/x² with x = u²/2 and u = 2πν₀Tσ_y(T). Power loss:
  0.18 dB at u = 0.5, 0.69 dB at u = 1, 2.46 dB at u = 2, 4.6 dB at u = 3,
  6.6 dB at u = 4.
- **Check against Pany et al. [derived].** 3.2×10⁻¹¹ equals 1/(2ν₀T) at
  1575.42 MHz and 10 s, that is u = π. An OCXO at 10⁻¹¹ gives u ≈ 1, for which
  the white-FM loss above is 0.7 dB without re-fit. This is consistent with
  their "well below 1 dB" once the clock drift is predicted.
- **Effect of a constant-frequency search [derived, Monte Carlo, 400 trials per
  point, 1/8-bin grid].** With the best constant-frequency trial, white FM
  loses 0.09, 0.30, 1.1 and 3.6 dB in the mean at u = 0.5, 1, 2, 4 (10 %
  quantile 0.15, 0.51, 2.1, 5.4 dB). Pure random-walk FM loses 0.05, 0.14, 0.44
  and 1.6 dB in the mean at u = 1, 2, 4, 8 (10 % quantile 0.10, 0.31, 1.0,
  4.4 dB). About 0.02 dB of each figure is grid scalloping. For red FM noise the
  1-radian rule is therefore conservative for a receiver that searches
  frequency. It is the unfitted curvature, not the total phase wander, that
  costs.
- **Uncompensated linear drift in a coherent sum [derived, numerical Fresnel
  integral].** For a rectangular window and B = ḟT² (frequency change over T in
  units of 1/T) the loss at the best constant-frequency trial is 0.015 dB
  (B = 0.25), 0.06 (0.5), 0.24 (1), 0.54 (1.5), 0.97 (2), 2.2 (3), 4.0 (4), 5.8
  (6), 7.6 (8), 10.5 dB (16). For small B the power loss is π²B²/180. B is the
  quantity pulsar searches call the number of Fourier bins drifted.
- **Linear drift across a fixed-bin noncoherent sum [derived].** If the tone
  walks W bins (bin = 1/T_c) across many short coherent segments summed in one
  bin, the mean retained signal power is (1/W)∫ sinc² over ±W/2: 0.07 dB loss
  at W = 0.25, 0.29 (0.5), 1.1 (1), 3.5 (2), 6.2 (4), 9.1 (8), 12.1 dB (16). The
  effect on detection SNR depends on the combining law.
- **Chord model under random-walk FM [derived].** If frequency at both ends of a
  segment of length L is exact and the trajectory between is taken as a
  straight line, the frequency error is a Brownian bridge and the phase error
  accumulated over the segment has RMS π·ν₀·L·σ_y(L) rad (simulation: variance
  factor 0.0836 against 1/12). Holding this below about 1 rad gives
  L·σ_y(L) ≲ 1/(πν₀), a segment-length criterion of the same form as the
  coherence rule. It applies to pure random-walk FM only.

### Gaps

- Thompson, Moran and Swenson's chapter (open access, but the publisher's
  redirect could not be followed) and Rogers and Moran 1981 itself were not
  opened. Their closed forms for white PM, flicker FM and random-walk FM, and
  the treatment of the non-converging series for red noise, are not reported
  here.
- Gaggero and Borio 2008, Gaggero's thesis (file too large to fetch),
  Gowdayyanadoddi et al. 2014 and the related thesis (access refused), and the
  Watson, Petovello and Lachapelle work were not opened. No quantitative
  TCXO-versus-OCXO coherent-integration limits from GNSS are reported beyond
  Pany et al. and Song et al.
- Radar coherent-processing-interval literature was not searched. The
  quadratic-phase loss above is this review's own calculation.
- The flicker-FM case, and the combination of drift with noise, were not
  simulated. Loss under a best linear-drift trial (a drift search) was not
  simulated either.

## Drift-rate search practice in other weak-signal and long-integration systems

### Takeaway

Three ways of choosing the bound appear. Physical maxima are used where
dynamics are predictable (deep-space entry, SETI's 200 nHz guideline).
Empirical or modelled quantiles are used where the physical maximum is too
costly (SETI's 99 % bounds). Convention or compute budget decides in the rest
(±4 Hz/s in Breakthrough Listen, a hard-coded ±4 Hz in WSPR). Where the penalty
of the search is accounted for, it appears as a higher threshold from more
trials (1–3 dB in the deep-space case) and as smearing loss at high drift.
Several fields found that a nominal drift range overstated real sensitivity
once smearing was measured.

### Cited Findings

Amateur weak-signal modes (WSJT-X family)

- The WSPR decoder `wsprd.c` models drift as linear, ±drift/2 across the 162
  symbols with zero deviation at mid-signal. The coarse search tries integer
  drift from −4 to +4 (hard-coded `maxdrift = 4`, 9 values) in the first two
  passes and then refines by ±0.5. The third pass sets `maxdrift = 0`, with a
  source comment giving smaller frequency-estimator variance as the reason. No
  command-line option changes the drift range. Frequency is searched ±2 bins of
  0.73 Hz, then ±0.5 Hz in 0.25 Hz steps, then ±0.1 Hz in 0.05 Hz steps. [C,
  source code read from an unofficial GitHub mirror of WSJT-X] —
  [wsprd.c](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/wsprd/wsprd.c)
- The FST4/FST4W Quick-Start Guide (Franke, Somerville, Taylor) gives tone
  spacings from 16.67 Hz (15 s) to 1.46 Hz (120 s), 0.56 Hz (300 s), 0.180 Hz
  (900 s) and 0.089 Hz (1800 s). It states that reaching the listed
  sensitivities requires oscillator drift and path Doppler shift to stay below
  the tone spacing over the full sequence, that decoding needs Doppler spread
  below the tone spacing, and that sensitivity is best when spread is no more
  than 1/8 of it. It notes these modes do not need the strict independent time
  synchronisation and phase locking of modes like EbNaut. Thresholds: FST4W-120
  −32.8 dB, −300 −36.8 dB, −900 −41.7 dB, −1800 −44.8 dB in 2500 Hz. [C] —
  [FST4 Quick-Start Guide](https://wsjt.sourceforge.io/FST4_Quick_Start.pdf)
- The FST4 decoder source contains no drift model. Each candidate is a
  constant-frequency tone set, with fine frequency search of ±1.2 baud in
  0.1-baud steps then ±0.14 baud in 0.02-baud steps. A Doppler-spread
  measurement exists only as a diagnostic and does not affect decoding. [C] —
  [fst4_decode.f90](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/fst4_decode.f90)
- WSJT-X release notes: version 2.5.0 (2021) enhanced the Q65 decoder to
  measure and compensate linear frequency drift; 2.5.1 allowed 'q3' decodes to
  include drift corrections; 2.5.2 runs the 'q5' decode path only when the Max
  Drift control is set to 50; 1.9.0-rc4 (2018) improved AFC for the wider JT65
  submodes to help with drifting signals. [C] —
  [WSJT-X Release Notes](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/Release_Notes.txt)
- In the Q65 source the sync search loops integer drift trials from −max_drift
  to +max_drift in steps of one frequency bin, applying a linear offset that is
  zero at the middle symbol and about `idrift` bins across the 85-symbol frame.
  The best value is reported in Hz, and a drift-corrected copy of the spectra
  feeds later decode stages. A line that would have forced zero drift in some
  decode cases (by its variable names, averaged decodes and those away from
  the QSO frequency) carries a comment saying it was disabled in March 2023.
  [C] —
  [q65.f90](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/qra/q65/q65.f90)
- The Q65 Quick-Start Guide states decoding is effective for Doppler spread up
  to ten times the tone spacing and beyond. Q65 is thus tolerant to spread by
  design (wide submodes) and to linear drift by search. [C] —
  [Q65 Quick-Start Guide](https://wsjt.sourceforge.io/Q65_Quick_Start.pdf)
- WSJT-X has a general frequency-tweak routine whose model is
  f(x) = a₁ + a₂·x + a₃·P₂(x) with x running from −1 to +1 across the record:
  an offset in Hz, a linear term in Hz per half-record, and a quadratic
  Legendre term. Higher-order terms are present but commented out. The JT9 AFC
  routine fits its parameters by coordinate descent with initial steps of
  1.736 Hz. [C] —
  [twkfreq.f90](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/twkfreq.f90);
  [afc9.f90](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/afc9.f90)
- The WSJT-X protocol documentation defines the S/N threshold as the 2500 Hz
  SNR giving 50 % decode probability and lists MSK144's permissible offset as
  ±200 Hz. It gives no drift limits for WSPR, FST4, FST4W, Q65, JT9, JT65, FT8
  or FT4. [C] —
  [WSJT-X protocols.adoc](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/doc/user_guide/en/protocols.adoc)

SETI narrowband drift-rate searches

- Sheikh et al. (ApJ 2019) propose 200 nHz (200 Hz/s at 1 GHz) as a generous,
  physically motivated maximum, from the sum of rotational and orbital
  accelerations of Earth and of the transmitter's host body. The largest known
  contributor is the exoplanet Kepler-78b at 191 nHz. Larger theoretical limits
  exist (309 nHz, 424 nHz, 915 nHz for limiting cases) and the authors say some
  subjectivity remains. Earlier searches chose maxima somewhat arbitrarily. The
  1 nHz value from Oliver and Billingham became a de facto standard, and
  SETI@home searched whatever the data dimensions allowed. Smearing begins at
  ḟ = Δf_bin/Δt_bin. Cost scales linearly with maximum drift rate and better
  than linearly past that point. Drift is treated as linear for observations of
  minutes, and sinusoidal behaviour would matter for longer ones. [P] —
  [Sheikh et al. 2019](https://arxiv.org/abs/1910.01148)
- Li et al. (AJ 2023) replace the maximum by a distribution. Sampling the
  host-star acceleration over orbital phase for 5286 confirmed exoplanets, 99 %
  of drift rates fall within ±53 nHz. For a bias-reduced simulated population
  around a Kepler-like star without known planets, 99 % fall within ±0.44 nHz
  (±0.27 nHz at low eccentricity). They argue a 99 % limit is sufficient given
  logistics, that 200 nHz captures under 1 % more at about four times the cost,
  and that the saving could approach three orders of magnitude. They state the
  guideline is not a physical upper limit, and one simulated system reached
  about 10⁴ nHz. Limitations stated: catalogue bias, a period model cut at 300
  days, and neglect of planet rotation, Earth motion and transmitter motion. [P] —
  [Li et al. 2023](https://arxiv.org/abs/2311.01427)
- Margot et al. (AJ 2021) searched ±8.86 Hz/s in 1023 steps of 0.0173 Hz/s at
  2.98 Hz resolution, a range that follows from their time-frequency
  resolution. Their dechirping efficiency averaged 72.4 % (minimum about 60 %).
  They estimate that a pipeline with Δf = 2.79 Hz and ΔT = 18.25 s loses no
  power only up to 0.15 Hz/s, recovers about 4 % per channel at 4 Hz/s, and
  averages about 16.5 % over its range. The paper applies an S/N 10 threshold
  and, in the text read, describes no trials-factor correction for the 1023
  rates. [P] —
  [Margot et al. 2021](https://arxiv.org/abs/2011.05265)
- Choza et al. (AJ 2024) search ±4 Hz/s and give consistency with past searches
  as the reason. They note this covers the Li et al. recommendation at three
  bands and 70 % of it at a fourth, and that past studies chose ranges narrower
  than 200 nHz to target Earth-like planets or limit cost. Injection tests
  showed the software's nominal S/N 10 corresponds to about 33, and that
  efficiency peaks at or below the unit drift rate of about 0.153 Hz/s and
  falls roughly as 1/N beyond. False positives are handled by on/off cadence
  logic, zero-drift rejection and visual inspection. [P] —
  [Choza et al. 2024](https://arxiv.org/abs/2312.03943)
- A November 2026 survey paper (Sheikh et al., AJ 172, 288) reports a pilot
  technosignature search at 1–2.4 GHz. Its abstract does not state the drift
  range. Abstract only. [P] —
  [Sheikh et al. 2026](https://arxiv.org/abs/2611.17376)

Continuous gravitational waves

- Suvorova et al. (PRD 2016) choose the coherent step T_drift so that the
  frequency wanders by at most one estimator bin in a step,
  ∫|ḟ|dt < Δf_drift = 1/(2T_drift). The transition matrix is then tridiagonal
  with probability 1/3 each for down, stay, up. T_drift comes from astrophysics:
  weeks or more for isolated pulsars from radio timing, about 10 days for
  accretion noise in Sco X-1 from theory. A footnote adds a glitch model, a
  per-step probability T_drift/T_glitch with a maximum fractional size, which
  widens the allowed transitions. The detection probability is derived with the
  number of frequency bins as an explicit factor. Extending T_obs, or T_drift if
  wandering is slow enough, improves tracking. [P] —
  [Suvorova et al. 2016](https://arxiv.org/abs/1606.02412)
- Sun et al. (PRD 2018) track secular spin-down and stochastic timing noise
  together without searching second or higher derivatives. A variant that also
  tracks the first derivative is a few times more sensitive at much greater
  cost. Abstract only. [P] — [Sun et al. 2018](https://arxiv.org/abs/1710.00460)
- Bayley, Woan and Messenger (PRD 2019) describe SOAP, a model-agnostic Viterbi
  search costing orders of magnitude less than template methods with modest
  sensitivity loss, able to find signals of unknown frequency evolution, and
  characterised at 95 % efficiency and 1 % false-alarm rate. Abstract only. [P] —
  [Bayley et al. 2019](https://arxiv.org/abs/1903.12614)
- Melatos et al. (PRD 2021) track phase and frequency jointly with an
  Ornstein–Uhlenbeck model and report 1.5 times the sensitivity of the
  frequency-only pipeline. Abstract only. [P] —
  [Melatos et al. 2021](https://arxiv.org/abs/2107.12822)
- The LIGO–Virgo–KAGRA O3 all-sky search covers 10–2048 Hz and first frequency
  derivative from −10⁻⁸ to +10⁻⁹ Hz/s, using four analysis methods. The
  abstract gives no justification for the range. Abstract only. [P] —
  [Abbott et al. 2022](https://arxiv.org/abs/2201.00697)

Pulsar acceleration and jerk searches

- Andersen and Ransom (ApJL 2018) review the Fourier-domain acceleration
  search, which assumes constant acceleration over a short enough part of the
  orbit, and extend it to constant jerk. The jerk search improves sensitivity
  when the observation spans about 5–15 % of the orbital period, at
  significantly longer run time, and found a new compact binary pulsar in
  archival data. Abstract only. [P] —
  [Andersen and Ransom 2018](https://arxiv.org/abs/1807.07900)

Deep-space open-loop reception

- Satorius et al. (JPL IPN Progress Report 42-153, 2003) describe carrier
  detection for Mars Exploration Rover entry, descent and landing at 8.4 GHz.
  Predicted dynamics give Doppler rate maxima of 700–1200 Hz/s by entry angle
  and second derivative of about −25 to +40 Hz/s² during hypersonic entry. The
  uncertainty in rate is about as large as the maximum rate. Acquisition is an
  open-loop search over frequency and frequency rate: each hypothesised rate is
  mixed out, sub-segment FFTs are averaged noncoherently, and the peak over the
  frequency–rate plane is taken. Search ranges are set per mission phase from
  dynamics, with acquisition rate ranges of ±100, ±800, ±300 and ±100 Hz/s
  (cruise, entry, parachute, bridle) and ±0.02 Hz/s when landed, and tracking
  ranges of ±7.5 to ±20 Hz/s. Frequency acceleration is searched only in
  tracking. [C, agency technical report] —
  [Satorius et al. 2003](https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf)
- The same report states that shrinking the frequency and rate search from
  acquisition to tracking lowers the threshold by about 2–3 dB (elsewhere 1–2
  dB) because the smaller search space reduces the probability of false carrier
  detection. Its analysis treats the N_FFT × N_r cells as independent and
  assumes a linear trajectory within each detection interval. Tests used a
  1400 Hz/s rate space in 2.5 Hz/s steps (561 rates), and for landed
  conditions three rates (0 and ±0.05 Hz/s) with observed rates near
  −0.02 Hz/s. [C] —
  [Satorius et al. 2003](https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf)

### Inferences

- Converting the amateur-mode figures [derived]: WSPR's ±4 Hz over 162 symbols
  at 1.4648 baud (110.6 s) is ±0.036 Hz/s, or ±2.7 tone spacings per
  transmission, about ±0.4 ppm per transmission at 10 MHz. FST4W-1800 has no
  drift search and needs the total of drift and Doppler shift under 0.089 Hz in
  30 minutes, an average below 5×10⁻⁵ Hz/s. That is 1.9×10⁻⁷ fractional at
  474 kHz and 4.9×10⁻⁸ at 1.8 MHz. The requirement is a design condition stated
  in words. No drift statistic or oscillator class is attached to it.
- The WSJT-X family shows three distinct responses to drift within one code
  base: a fixed small linear search (WSPR), no search with a stated stability
  requirement (FST4/FST4W), and a user-selectable linear search added after
  field experience (Q65). WSPR's third pass with drift set to zero is a direct
  instance of trading search range for estimator variance.
- SETI is the clearest documented move from a physical-maximum bound to a
  quantile bound, made explicitly for cost, with the quantile's authors stating
  that it is not a hard limit and naming an outlier two orders above it.
- SETI is also the clearest warning about a nominal range. With coarse time
  resolution a search can list ±4 Hz/s while recovering a few percent of signal
  power per channel at the edge, and an S/N setting can differ from the true
  threshold by a factor of about 3.3.
- The HMM tracker's "at most one bin per step" rule is the nearest published
  analogue of a guarded rolling search over piecewise trajectories. Its bound
  is set from a physical estimate of the wander timescale. It is not a
  worst-case rate, and a separate jump probability handles glitches. Its cost
  is a sensitivity that grows only as the fourth root of the number of steps.
- Deep-space practice sets the rate bound from predicted dynamics per phase and
  narrows it once the signal is tracked. It gives the only opened number for
  the threshold cost of search size, 1–3 dB between a wide acquisition search
  and a narrow tracking search.
- Converting to fractional rates for scale [derived]: 200 nHz is 2×10⁻⁷ s⁻¹,
  the 99 % bounds are 5.3×10⁻⁸ and 4.4×10⁻¹⁰ s⁻¹, MER's ±800 Hz/s at 8.4 GHz is
  9.5×10⁻⁸ s⁻¹, WSPR's ±0.036 Hz/s at 10 MHz is 3.6×10⁻⁹ s⁻¹, and the 60802
  figure of 1.5 ppm/s is 1.5×10⁻⁶ s⁻¹. These describe different physics and
  are listed for scale only.

### Gaps

- EbNaut documentation (Paul Nicholson) could not be reached in three attempts
  (name-resolution failure). The only opened statement about EbNaut is the
  FST4 guide's remark that it needs strict independent time synchronisation and
  phase locking. Its handling of frequency or phase search is not reported.
- QRSS, DFCW, WOLF, Opera and other LF/VLF practice were not searched.
- The WSPR 2.0 user guide could not be reached. The reported "Drift" column is
  commonly described in Hz/minute, while the decoder's model is total change
  across 110.6 s. This possible unit mismatch was not resolved.
- The WSJT-X user guide HTML was too large to read past its first part, and the
  section files opened did not document the Max Drift control. The FT8 and JT65
  drift tolerances were not re-examined, since project notes on FT8 and Q65
  already exist.
- wsprdaemon's overview page was opened and says nothing on drift, oscillator
  requirements or FST4W spreading.
- GNSS acquisition with Doppler-rate search, track-before-detect and
  dynamic-programming frequency-line trackers (Streit and Barrett 1990 was not
  opened), and LPWAN demodulators tolerant of crystal drift (LoRa, Sigfox,
  NB-IoT, Bluetooth drift limits) could not be searched after the search
  allowance ran out. Nothing is claimed about them.
- For pulsar searches only abstracts were read, so the way trial counts enter
  significance is not reported.
- The physical justification of the continuous-wave all-sky spin-down range was
  not read.

## Hard worst-case bounds versus statistical bounds, and the treatment of rare jumps

### Takeaway

In the practice reviewed, hard bounds appear as conformance requirements on
equipment under stated conditions, usually constant temperature, and as
physical limits where the dynamics are known. Wherever the quantity is a
random process or a population, the bound is a percentile, an outage
probability or a Monte Carlo result. Rare jumps are handled outside the bound
in every case: by partitioning data, by a separate jump term, or by
reacquisition.

### Cited Findings

- Statistical by definition: G.810 defines MTIE as a percentile with a binomial
  confidence statement, and G.8260 defines MATIE and MAFE the same way. Bregni
  and Tavella give the reason, that a true maximum of a Gaussian process is
  unbounded. [S, P] —
  [ITU-T G.810](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.810-199608-I!!PDF-E&type=items);
  [ITU-T G.8260 (03/2020)](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8260-202003-S!!PDF-E&type=items);
  [Bregni and Tavella 1997](https://bregni.faculty.polimi.it/papers/icc97_44_6.pdf)
- Hard under stated conditions: G.813 gives deterministic masks and a
  drift-rate limit (5.8×10⁻⁶ ppm/s) that apply at constant temperature, with
  temperature covered by a separate fixed allowance (2 ppm in holdover) and
  entry transients by a separate phase-jump allowance (120 ns). [S] —
  [ITU-T G.813](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items)
- Statistical by simulation: the 60802 group evaluates time error by Monte
  Carlo and time-series simulation with declared probability distributions for
  each input, including a uniformly random position on the thermal cycle per
  node. Participants disputed whether the thermal ramp was itself a
  minority-case extreme. [C] —
  [McCall 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Time-Sync-Simulation-Configuration-NRR-RR-Algorithms-0623-v03.pdf);
  [Hantel 2021](https://grouper.ieee.org/groups/802/1/files/public/docs2021/60802-Hantel-Sync-Temperature-Rates-0721-v01.pdf)
- Physical maximum, then quantile: SETI moved from Sheikh et al.'s physically
  motivated 200 nHz to Li et al.'s 99 % bounds, with the later authors explicit
  that their bound is not a physical limit. [P] —
  [Sheikh et al. 2019](https://arxiv.org/abs/1910.01148);
  [Li et al. 2023](https://arxiv.org/abs/2311.01427)
- Physical estimate plus jump term: the HMM tracker bounds wander to one bin
  per step and models glitches separately as a per-step probability with a
  maximum size. [P] — [Suvorova et al. 2016](https://arxiv.org/abs/1606.02412)
- Physical maximum per phase: MER sets rate ranges from predicted dynamics. For
  a signal outage the stated plan is to reacquire during the later low-dynamics
  period and run the tracker backwards in time over recorded data. [C] —
  [Satorius et al. 2003](https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf)
- Jumps in metrology: SP 1065 treats jumps as evidence of non-stationarity and
  removes or partitions them. Zucca and Tavella model jumps explicitly but at
  deterministic epochs, leaving random epochs to future work. [S, P] —
  [NIST SP 1065](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf);
  [Zucca and Tavella 2015](https://arxiv.org/abs/1506.01080)

### Inferences

- No reviewed field uses a single hard rate limit, valid in all environments,
  for a quantity driven by noise and temperature. Where a hard number exists it
  is tied to a declared condition (constant temperature, a mission phase, a
  test profile).
- A Lipschitz limit that allows reversal at any time is a legitimate
  conservative envelope for the thermal part if its tempco and temperature rate
  are declared. It then inherits the uncertainty of those two numbers, and the
  60802 discussion shows how far apart reasonable choices of temperature rate
  can lie: 1 °C/s against 0.06 °C/s, a factor of about 17.
- Statistical bounds need a stated coverage, a stated population (which units,
  which environments) and a plan for the excluded tail. The SETI authors accept
  the excluded 1 %. A communications receiver would more naturally plan to
  widen the search or reacquire.
- Jumps cannot be covered by a rate bound of any kind. A step has unbounded
  slew. Every reviewed treatment uses a separate mechanism.

### Gaps

- No opened source compares the detection performance of a hard-bound search
  with a quantile-bound search on the same data.
- No source was found that gives jump rates or size distributions for crystal
  oscillators of the classes in question.
- Conformance limits in radio standards that bound drift during a transmission
  could not be searched (see the previous section's gaps).

## Recent work (2018–2026) that refines or contradicts older practice

### Takeaway

Recent work mostly sharpens three points. A drift bound should be stated as a
distribution quantile when the physical maximum is too expensive. A nominal
search range is not a sensitivity claim until smearing and thresholds are
measured. And a time-domain sinusoid is a poor stand-in for thermally driven
drift. No recent source was found that overturns the classical variance
definitions.

### Cited Findings

- SETI, 2019 to 2024: Sheikh et al. (2019) replaced arbitrary historical maxima
  with a physical guideline. Li et al. (2023) then argued that guideline is two
  orders of magnitude more than needed for typical targets and proposed 99 %
  quantiles. Margot et al. (2021) and Choza et al. (2024) showed that searches
  listing high drift rates had low dechirping efficiency there and that a
  commonly used S/N setting understated the true threshold by about 3.3. The
  earlier literature compared searches by nominal drift range. [P] —
  [Sheikh et al. 2019](https://arxiv.org/abs/1910.01148);
  [Li et al. 2023](https://arxiv.org/abs/2311.01427);
  [Margot et al. 2021](https://arxiv.org/abs/2011.05265);
  [Choza et al. 2024](https://arxiv.org/abs/2312.03943)
- Network timing, 2020 to 2023: the 60802 group abandoned a sinusoidal
  frequency model for a temperature-cycle model with a cubic
  frequency–temperature curve, raised its equivalent drift from ±0.6 to
  ±1.5 ppm/s, and heard a counter-proposal that realistic ramps are about 17
  times slower. [C] —
  [Woods 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-woods-ClockModel-1220-v03.pdf);
  [McCall and Stanton 2022](https://grouper.ieee.org/groups/802/1/files/public/docs2022/60802-McCall-Stanton-Time-Sync-Error-Model-and-Analysis-0322-v01.pdf);
  [Hantel 2021](https://grouper.ieee.org/groups/802/1/files/public/docs2021/60802-Hantel-Sync-Temperature-Rates-0721-v01.pdf)
- Continuous waves, 2016 to 2021: frequency-only random-walk tracking (2016)
  was extended to secular-plus-stochastic tracking (2018), to model-agnostic
  tracking (2019) and to joint phase–frequency tracking under an
  Ornstein–Uhlenbeck model with a reported 1.5-fold sensitivity gain (2021). [P] —
  [Suvorova et al. 2016](https://arxiv.org/abs/1606.02412);
  [Sun et al. 2018](https://arxiv.org/abs/1710.00460);
  [Bayley et al. 2019](https://arxiv.org/abs/1903.12614);
  [Melatos et al. 2021](https://arxiv.org/abs/2107.12822)
- Pulsars, 2018: the jerk search extends the constant-acceleration assumption
  and gains sensitivity when the observation is 5–15 % of the orbit. [P] —
  [Andersen and Ransom 2018](https://arxiv.org/abs/1807.07900)
- Metrology, 2016 to 2024: PVAR (2016), the Rubiola–Vernotte chart companion
  (2023) with its account of which variance suits which situation, and a
  higher-order Allan variance for clock models of arbitrary order (2024). [P] —
  [Vernotte et al. 2016](https://arxiv.org/abs/1506.00687);
  [Rubiola and Vernotte 2023](https://arxiv.org/abs/2201.07109);
  [Ishizaki et al. 2024](https://arxiv.org/abs/2302.05556)
- VLBI, 2026: the Rogers–Moran coherence evaluation is still the working tool
  at 690 GHz, used as an upper bound, with atmosphere dominating measured
  coherence. [P] — [Chen et al. 2026](https://arxiv.org/abs/2609.09886)
- Amateur weak-signal modes, 2020 to 2023: FST4/FST4W (2020) shipped with a
  stability requirement and no drift search. Q65 gained linear drift
  compensation in 2021, and a 2023 source change stopped forcing it off in some
  decode cases. [C] —
  [FST4 Quick-Start Guide](https://wsjt.sourceforge.io/FST4_Quick_Start.pdf);
  [WSJT-X Release Notes](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/Release_Notes.txt);
  [q65.f90](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/qra/q65/q65.f90)
- GNSS, 2023: oscillator quality matters most at low dynamics and long
  integration, and under strong dynamics TCXO and OCXO limits converge. [P] —
  [Song, Pany and Won 2023](https://pmc.ncbi.nlm.nih.gov/articles/PMC10346821/)

### Inferences

- The SETI sequence is a close precedent for the project's question. A bound
  first set generously from physics was cut once its cost was weighed against
  the fraction of cases it added, and both sets of authors published the
  coverage they were accepting.
- The habit of quoting a coherence time from 2πν₀Tσ_y(T) ≈ 1 (a rule recalled
  by this reviewer, not found in an opened source) is contradicted in a
  specific sense by Pany et al.'s field result and by this review's simulation. With frequency re-fit and red FM noise the usable time
  is longer. For white FM the rule stays roughly right.
- Higher-order difference statistics are the recent mathematical answer to a
  drift that itself wanders. They support using a second-difference
  (Hadamard-type) statistic when judging how well a piecewise-linear trajectory
  can follow an oscillator.

### Gaps

- IEEE Std 1139-2022 was not opened, so any change it made is unreported.
- The 2026 edition of G.8260 and the final IEC/IEEE 60802 text were not opened.
  The 60802 material here is working-group contributions, not the standard.
- Recent GNSS long-coherent-integration work with chip-scale atomic clocks or
  low-cost TCXOs, and recent LPWAN receiver work, could not be searched.
- Whether WSJT-X releases after those in the mirrored release notes changed
  drift handling was not checked.

## Comparison of candidate definitions of a default slew for search boundaries

### Takeaway

Each candidate guarantees something different and fails in a different way.
The literature supports no single one for all oscillator classes. The pattern
that recurs across fields is a layered statement: a declared-condition physical
term, a noise term at a declared aperture with stated coverage, and a separate
mechanism for jumps and out-of-model motion. Better approaches than those
listed may exist, and the open questions at the end are not settled by
anything reviewed.

### Cited Findings

The table draws on the sources cited in earlier sections. Each "used by" entry
names the opened source. Rows describe definitions, not recommendations.

| Candidate | Data it needs | What it guarantees | Known failure modes | Who uses something like it |
| --- | --- | --- | --- | --- |
| Hard Lipschitz bound S on df/dt, reversal allowed at any time | A defensible maximum rate. For a thermal cause, a tempco and a maximum temperature rate. | Coverage of every trajectory whose slope stays under S, with no shape or stationarity assumption. | Not derivable from any power-law noise model. Meaningless without an aperture for noisy data. Any step violates it. Tends to be set by the most extreme environment, which inflates search cost for typical cases. | G.813 Option 2 drift limit at constant temperature ([G.813](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items)); MER per-phase rate ranges ([Satorius et al.](https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf)); SETI 200 nHz ([Sheikh et al. 2019](https://arxiv.org/abs/1910.01148)) |
| Quantile of measured drift rate at the search's aperture | Many independent windows per class and environment, measured at the aperture and bandwidth the search uses. About 300 independent windows to place a 99 % point with 95 % confidence, about 3000 for 99.9 %. | A stated coverage for the sampled population and conditions, at that aperture only. | Says nothing outside the sampled units and environments. Windows from one unit or episode are dependent. The tail is where thermal events and jumps live. A quantile at one aperture does not transfer to another. | Percentile MTIE and MAFE ([G.810](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.810-199608-I!!PDF-E&type=items), [G.8260](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8260-202003-S!!PDF-E&type=items)); SETI 99 % bounds ([Li et al. 2023](https://arxiv.org/abs/2311.01427)) |
| Time-scale-dependent excursion mask E(τ): largest allowed frequency change over each lag τ | The quantile data above at several lags, or a model giving E(τ). | Bounds the change over every lag the search uses. Contains the Lipschitz bound as the special case E = Sτ and a total-excursion cap as its long-lag limit. | More parameters to justify. Under drift a peak mask has no theoretical bound as the record grows. No standard defines a peak two-sample frequency step, so the statistic would be the project's own. | MTIE masks with a temperature allowance ([G.813](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items)); MAFE against window length ([G.8260](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8260-202003-S!!PDF-E&type=items)) |
| Physical thermal model: frequency–temperature curve driven by a declared temperature process | Tempco or f–T curve per class, thermal time constants, and a temperature profile or its distribution per environment. | Rates and excursions consistent with a named cause. Separates rate from excursion. Supports Monte Carlo over operating point. | Results are only as good as the declared ramp, and reasonable choices differ by more than an order of magnitude. Ignores noise, hysteresis, transient overshoot and non-thermal causes unless added. Datasheets rarely give dynamic behaviour. | IEC/IEEE 60802 simulations ([McCall 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Time-Sync-Simulation-Configuration-NRR-RR-Algorithms-0623-v03.pdf), [Woods 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-woods-ClockModel-1220-v03.pdf)); G.813 holdover temperature term |
| Stochastic power-law model with a detection-loss criterion | h_α or an ADEV curve per class under stated conditions, and a loss target. | An expected loss, or a loss quantile, for the modelled noise, for example a segment length from π·ν₀·L·σ_y(L) ≲ 1 rad (this review's derivation) or a coherence figure from the Rogers–Moran integral. | Stationary Gaussian noise only. Environment and jumps are excluded by the definitions. Flicker needs a bandwidth. An ADEV measured in a quiet laboratory understates field wander. | VLBI coherence ([Chen et al. 2026](https://arxiv.org/abs/2609.09886), [Doeleman et al. 2011](https://arxiv.org/abs/1106.0021)); GNSS loop design ([Song et al. 2023](https://pmc.ncbi.nlm.nih.gov/articles/PMC10346821/)); HMM step length ([Suvorova et al. 2016](https://arxiv.org/abs/1606.02412)) |
| Measured self-calibration: estimate the link's own drift from received signal and adapt the bound | A signal strong enough to track, or history from earlier words, and a rule for how fast the estimate may be trusted to change. | A bound matched to the actual pair of oscillators and the present environment. | Unavailable at first acquisition and at the weakest signals, where it matters most. Past behaviour does not bound a new thermal event. Adapts to path Doppler as well as oscillators. Risk of locking onto a false track. | Acquisition-to-tracking narrowing in MER ([Satorius et al.](https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf)); 60802 drift tracking ([McCall 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Time-Sync-Simulation-Configuration-NRR-RR-Algorithms-0623-v03.pdf)); Q65 measured drift ([q65.f90](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/qra/q65/q65.f90)) |

### Inferences

- The present scheme, one Lipschitz S per class and environment expressed as a
  percentage of the class tolerance per interval, is a hard-bound definition
  whose justification can only be thermal. It links rate to static tolerance,
  which the 60802 temperature model shows are set by different things: rate by
  tempco times temperature rate, excursion by the temperature range. A class
  with a wide tolerance and a small local tempco would be over-bounded, and the
  reverse case under-bounded.
- An excursion mask over lag fits a guarded rolling search more directly than a
  single rate, because the search constrains the change across each segment.
  One shape consistent with the sources is the smaller of a rate-limited term
  and a saturating thermal term, added to a noise term at the same lag with
  stated coverage. This is a construction by this review and has no published
  validation.
- For the noise term the ADEV-based multipliers above can stand in until
  measured quantiles exist: about 5.5 to 6.3 times σ_y(τ) for the τ-averaged
  step over 100 to 1000 windows at 99 %, under Gaussian stationary noise. They
  must be labelled as theoretical values for an assumed noise model.
- Any quantile definition should state the coverage, the aperture, the
  bandwidth, the population and what the receiver does in the excluded tail.
  SETI's experience says the stated search range should be accompanied by the
  retained signal fraction at its edge.
- The threshold cost of a wider search is logarithmic in the number of trials,
  and was 1–3 dB in the one opened case that quantified it. Smearing loss at
  the edge of a too-coarse rate grid can be far larger. This suggests the cost
  of a generous bound lies mainly in computation and in grid density, less in
  threshold. It was not established for the modem's detector.
- Jumps and unlock events need their own mechanism under every definition.

Open questions

- Which statistic should carry the bound: instantaneous slope at a bandwidth,
  two-sample step at an aperture, or peak-to-peak range within a segment? They
  differ by factors of 1.2 to several for the same noise.
- What coverage is appropriate for a default: 99 % of windows, of words, or of
  installations? The sources use 99 % (SETI, telecom examples) without deriving
  it.
- How should the relative wander of two independent oscillators be combined:
  in quadrature for noise, linearly for a worst-case thermal term? VLBI
  combines station terms in quadrature (Chen et al.). No source addressed
  thermal terms.
- Do the named oscillator classes show flicker-dominated or random-walk-
  dominated wander at the search's apertures in the field? The noise multipliers
  depend on it and no opened source answers it for these classes.
- Is a daily sinusoid ever a useful component? It may serve as one declared
  thermal profile among several, but 60802 abandoned the sinusoid-in-time form.

### Gaps

- None of the six definitions has, in the sources opened, been validated
  against field data for cheap SSB radio crystals, ±0.5 ppm TCXO transceivers
  or hobbyist GPSDOs.
- No source was found that compares these definitions against one another on
  common data.
- The loss tables in this review cover linear drift, white FM and random-walk
  FM separately. Combined cases, flicker FM, and the modem's actual detector
  and trajectory search were not modelled.

## Source register, identifier verification and not-accessed list

### Takeaway

Thirty-one DOIs were checked against the Crossref works API and all resolved
to the expected records. Nineteen arXiv identifiers were confirmed by opening
their pages. A substantial list of classical sources was not accessed, and
those are named with what was expected of them so that no claim above is read
as resting on them.

### Cited Findings

Opened in full (text read)

- NIST SP 1065 — DOI 10.6028/NIST.SP.1065 verified. [S] —
  [link](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf)
- ITU-R TF.538-4; ITU-T G.810 (08/96); G.8260 (03/2020, superseded); G.813
  (03/2003). No DOIs. [S] —
  [TF.538-4](https://www.itu.int/dms_pubrec/itu-r/rec/tf/R-REC-TF.538-4-201707-I!!PDF-E.pdf)
- Bregni and Tavella, IEEE ICC 1997. DOI not looked up. [P] —
  [link](https://bregni.faculty.polimi.it/papers/icc97_44_6.pdf)
- Rubiola and Vernotte, IEEE Trans. MTT 71, 2996 (2023) — arXiv:2201.07109
  exists; DOI 10.1109/TMTT.2023.3238267 verified. [P] —
  [link](https://arxiv.org/abs/2201.07109)
- Bibbona, Panfilo, Tavella, Metrologia 45, S117 (2008) — DOI
  10.1088/0026-1394/45/6/S17 verified (Crossref title wording differs slightly
  from the repository copy). [P] —
  [link](https://iris.polito.it/retrieve/handle/11583/2646674/132319)
- Zucca and Tavella, Metrologia 52, 514 (2015) — arXiv:1506.01080 exists; DOI
  10.1088/0026-1394/52/4/514 verified. Read through an HTML rendering. [P] —
  [link](https://arxiv.org/abs/1506.01080)
- Song, Pany, Won, Sensors 23, 5887 (2023) — DOI 10.3390/s23135887 verified.
  Equations were garbled in the HTML; only the table values are quoted. [P] —
  [link](https://pmc.ncbi.nlm.nih.gov/articles/PMC10346821/)
- Doeleman et al., PASP 123, 582 (2011) — arXiv:1106.0021 exists; DOI
  10.1086/660156 verified. [P] — [link](https://arxiv.org/abs/1106.0021)
- Chen et al., PASP 138, 084104 (2026) — arXiv:2609.09886 exists; DOI
  10.1088/1538-3873/ae92b6 verified. [P] — [link](https://arxiv.org/abs/2609.09886)
- Suvorova et al., PRD 93, 123009 (2016) — arXiv:1606.02412 exists; DOI
  10.1103/PhysRevD.93.123009 verified. [P] — [link](https://arxiv.org/abs/1606.02412)
- Sheikh et al., ApJ 884, 14 (2019) — arXiv:1910.01148 exists; DOI
  10.3847/1538-4357/ab3fa8 verified. Read through an HTML rendering. [P] —
  [link](https://arxiv.org/abs/1910.01148)
- Li et al., AJ 166, 182 (2023) — arXiv:2311.01427 exists; DOI
  10.3847/1538-3881/acf83d verified. [P] — [link](https://arxiv.org/abs/2311.01427)
- Margot et al., AJ 161, 55 (2021) — arXiv:2011.05265 exists; DOI
  10.3847/1538-3881/abcc77 verified. [P] — [link](https://arxiv.org/abs/2011.05265)
- Choza et al., AJ 167, 10 (2024) — arXiv:2312.03943 exists; DOI
  10.3847/1538-3881/acf576 verified. [P] — [link](https://arxiv.org/abs/2312.03943)
- Satorius et al., IPN Progress Report 42-153 (2003). No DOI. [C] —
  [link](https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf)
- Pany et al., InsideGNSS Nov/Dec 2009. No DOI. Its equation (14) was not
  legible in the extracted text; the bound's form is inferred from the quoted
  number. [C] — [link](https://www.insidegnss.com/auto/novdec09-wp.pdf)
- IEC/IEEE 60802 contributions: Woods (Dec 2020), Hantel (July 2021), McCall
  and Stanton (March 2022), McCall (June 2023). No DOIs. [C] —
  [McCall 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Time-Sync-Simulation-Configuration-NRR-RR-Algorithms-0623-v03.pdf)
- WSJT-X: FST4 and Q65 Quick-Start Guides (official site) and source and
  documentation files `wsprd.c`, `q65.f90`, `fst4_decode.f90`, `afc9.f90`,
  `twkfreq.f90`, `Release_Notes.txt`, `protocols.adoc` read from an unofficial
  GitHub mirror whose revision was not pinned. Source files were read through a
  summarising fetch tool, so line-level detail should be rechecked against the
  official repository before it is relied on. [C] —
  [FST4 guide](https://wsjt.sourceforge.io/FST4_Quick_Start.pdf)
- Encyclopaedia pages for Rice's formula and the Wiener process. [C] —
  [Rice's formula](https://en.wikipedia.org/wiki/Rice%27s_formula)

Abstract or record only

- Vernotte et al. PVAR — arXiv:1506.00687 exists; DOI
  10.1109/TUFFC.2015.2499325 verified. [P] — [link](https://arxiv.org/abs/1506.00687)
- Ishizaki et al., Metrologia 61, 015003 (2024) — arXiv:2302.05556 exists; DOI
  10.1088/1681-7575/ad02fe verified. [P] — [link](https://arxiv.org/abs/2302.05556)
- Sun et al. 2018 — arXiv:1710.00460; DOI 10.1103/PhysRevD.97.043013 verified.
  Bayley et al. 2019 — arXiv:1903.12614; DOI 10.1103/PhysRevD.100.023006
  verified. Melatos et al. 2021 — arXiv:2107.12822; DOI
  10.1103/PhysRevD.104.042003 verified. Abbott et al. 2022 — arXiv:2201.00697;
  DOI 10.1103/PhysRevD.106.102008 verified. [P] —
  [Sun et al.](https://arxiv.org/abs/1710.00460)
- Ransom et al. 2002 — arXiv:astro-ph/0204349; DOI 10.1086/342285 verified.
  Andersen and Ransom 2018 — arXiv:1807.07900; DOI 10.3847/2041-8213/aad59f
  verified. [P] — [Andersen and Ransom](https://arxiv.org/abs/1807.07900)
- Sheikh et al. 2026 — arXiv:2611.17376; DOI 10.3847/1538-3881/aeaa59
  verified. [P] — [link](https://arxiv.org/abs/2611.17376)
- Wang et al. NB-IoT primer — arXiv:1606.04171 exists; nothing relevant in the
  abstract. [P] — [link](https://arxiv.org/abs/1606.04171)
- Zucca and Tavella 2005 — DOI 10.1109/TUFFC.2005.1406554 verified; abstract
  seen only in a search-result record. Kasdin 1995 — DOI 10.1109/5.381848
  verified; abstract seen only in a search-result record. [P] —
  [Kasdin record](https://ieeexplore.ieee.org/document/381848)

Not accessed (do not treat any statement above as resting on these)

- IEEE Std 1139-2008 (DOI 10.1109/IEEESTD.2008.4797525 verified) and 1139-2022:
  paywalled. Expected: normative definitions of the variances and of drift.
- Thompson, Moran and Swenson, *Interferometry and Synthesis in Radio
  Astronomy*, 3rd ed., chapter 9: publisher redirect not followable. Expected:
  coherence function, closed forms per noise type, tables of K parameters.
- Rogers and Moran 1981 (DOI 10.1109/TIM.1981.6312409 verified): paywalled. Its
  Eq. (12) is quoted second-hand from two later papers.
- Csörgő and Révész 1979 (DOI 10.1214/aop/1176994994 verified): page body did
  not load. Expected: almost-sure size of the largest Wiener increment over a
  lag within a record.
- Galleani 2008 two-state tutorial (DOI 10.1088/0026-1394/45/6/S23 verified);
  Galleani and Tavella 2009 dynamic Allan variance (DOI 10.1109/TUFFC.2009.1064
  verified): not attempted beyond identifier checks. Expected: state-model
  tutorial with simulation recipe; sliding-window variance for non-stationary
  clocks.
- Timmer and König 1995 (A&A 300, 707): record page returned no content.
  Expected: Fourier-domain generation of power-law noise with random phases and
  amplitudes.
- Barnes and Greenhall on large-sample flicker simulation; Greenhall's FFT
  generators; Greenhall 1997 and 1998 on spectral ambiguity of Allan variance;
  Howe's Theo papers; Tavella and Meo 1998 (access refused); Bregni 1996 (DOI
  10.1109/19.536708 verified) and 1997 (DOI 10.1109/19.668274 verified);
  Bregni's book; the ITU Handbook on precise frequency and time systems.
- Rice 1944/45; Cramér and Leadbetter; Leadbetter, Lindgren and Rootzén.
  Expected: Poisson limit for high-level upcrossings and extreme-value
  distribution of stationary Gaussian processes.
- ITU-T G.811, G.812 (address not found), G.8262, and G.8260 editions after
  03/2020 (11/2022 address not found).
- Gaggero and Borio, ION GNSS 2008 (listing only); Gaggero's 2008 thesis (file
  over the fetch size limit); Gowdayyanadoddi, Curran, Broumandan and
  Lachapelle 2014 and the related thesis (access refused); Watson, Petovello,
  Lachapelle and co-authors; Curran et al. on oscillator jitter.
- Streit and Barrett 1990 (DOI 10.1109/29.52700 verified) and later
  frequency-line trackers: paywalled, not searched further.
- EbNaut documentation (three name-resolution failures); WSPR 2.0 user guide
  (name-resolution failure); most of the WSJT-X user guide HTML; QEX and QST
  papers by Taylor, Franke and Somerville; wsprdaemon notes beyond the overview
  page.
- LoRa, Sigfox, Bluetooth and 3GPP documents on drift during a transmission;
  GNSS Doppler-rate acquisition papers; radar coherent-processing texts. These
  could not be searched once the search allowance was exhausted. Recollections
  of their content were deliberately left out of this review.
- Already on file in the project and not re-verified here: the hierarchical
  continuous-wave search paper (arXiv:1610.06831), FT8/Q65 design notes, and
  the earlier long-coherence-search review. Nothing above relies on them.

### Inferences

- The strongest evidence in this review is definitional (ITU, NIST) and
  methodological (SETI, continuous waves, 60802). Evidence about the actual
  wander of the modem's oscillator classes is absent from this review by scope.
- Claims marked [derived] are this review's own and carry no external
  validation. The Monte Carlo sizes are modest (400 to 4000 trials) and the
  99 % quantiles from them are correspondingly uncertain in the second decimal.
- Two formulas are reconstructed from imperfect text extraction: the coherence
  integral and the InsideGNSS bound. The first was cross-checked between two
  papers and against the exact white-FM result. The second is flagged as
  inferred from its number.

### Gaps

- Sixteen web searches completed before the shared allowance was exhausted and
  three more were refused. Later evidence came from addresses already known, which biases coverage
  towards metrology, telecom timing, SETI, continuous waves and WSJT-X and away
  from GNSS acquisition, radar, track-before-detect, LPWAN and cellular.
- Several PDFs were read through automatic text extraction, which drops
  symbols in equations. Numbers were taken from running text and tables, and
  equation forms were cross-checked where two sources existed.
- No DOI was looked up for sources where one was not already known or printed.
  No identifier in this file was constructed from a pattern.
