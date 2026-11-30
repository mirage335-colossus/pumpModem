# Native Fast FSK finite-window compatibility calculation

## Scope and status

This is a theoretical engineering calculation for the new native Fast FSK
detector, not a communication experiment, BER result or physical-silence
guarantee. It implements the [diffuse-channel policy](fast-diffuse-fsk-policy.md).
The native sources are `src/fast/fsk_compatibility.hpp/.cpp`; the independent
finite-basis and admission calculator is
`_appraisal/algorithms-fastModem/fast_fsk_compatibility.cpp`.
Initial source syntax checks pass. The first bounded native mathematical
calculation passes; independent source review remains pending. No communication
or physical-completion envelope is qualified by this note.

The configured delay D is maximum differential support. Doppler B is twice the
RMS spectral spread of the proper diffuse envelope about separately searched
common frequency offset. Every normalized spectral distribution with that
second moment is covered; a Gaussian PSD, finite Doppler support, sparse-ray
reference or a convenient power-delay profile is not assumed. Arbitrary
power-delay allocation is allowed inside D provided the retained core contains
only the current held tone. The envelope covariance model is proper diffuse
scattering; arbitrary coherent delay correlations or adversarial spectral
power changes require their own model. Deep fading/outage probability remains
separate from this normalized expected-energy calculation.

The scalar moment-dual principle is a special case of the distributional
optimization perspective developed by Bertsimas and Popescu, *SIAM Journal on
Optimization* 15(3), 780–804 (2005),
[DOI](https://doi.org/10.1137/S1052623401399903),
[author PDF](https://web.mit.edu/~dbertsim/www/papers/ioana/Optimal-inequalities-in-probability-theory-A-convex-optimization-approach-SIAM15.pdf).
The elementary inequalities below are derived directly and do not require
solving their general semidefinite optimization problem or claiming optimality.

## Actual observation geometry

All modes have T = 0.16 s. The nominal full sample count is the nearest integer
to `4 Fs / 25`; absolute transmitter boundaries may differ by one sample, which
the guard charges. The receiver has no resampling or receive-filter support in
this detector.

After applying the configured margin once, the core's timing allowance is

`selected_base + 32 s × relative_clock_bound + 1/Fs`.

The initial reference used T/256. The current source tries bases 20 ms, 10 ms,
5 ms and T/256, selecting the first complete physical certificate that admits
the unchanged waveform. This is an allocated reserve, not an estimator-error
theorem. The minimum base covers the public timing grid; thirty-two seconds is the maximum
age of a verified public synchronization anchor for absence eligibility. Each
edge then excludes this timing uncertainty, D, the 2 ms ON/OFF amplitude ramp,
and one extra sample. A nonpositive core is rejected. Delayed-path timing may
anchor a late arrival, so D is charged on both sides; no earliest-arrival
claim is used.

The detector retains nominal tone spacing. Common RF/carrier offset is
searched separately, within a maximum declared 500 Hz. Its quarter-Hz fine
grid leaves 0.125 Hz uncertainty. Full declared differential clock error,
including the widest sidebin, is added to that residual. This avoids assuming
unproved clock refinement. The declared relative clock bound is at most
1000 ppm. The effective Doppler second-moment radius used below is

`sigma_eff = B/2 + residual_frequency_bound`.

This follows from the L2 triangle inequality for a bounded unknown offset; it
does not assume a zero first moment. Independent Wiener phase variance is
handled separately. Phase standard deviations receive the margin once, before
squaring and adding independent baseband/RF variances. The resulting phase
variance rate is divided by `1 − baseband_ppm × .5e−6`: the simulator's phase
increments use the physical receiver sample rate, whereas the projection's
time coordinate is nominal PCM time. This covers the slowest allowed receiver
clock without applying the configured margin a second time. For the same
reason effective nominal-PCM B is `declared_B × margin / clock_scale`, and
effective D is `declared_D × margin × (1 + baseband_ppm × .5e−6)`; the latter
covers the receiver clock giving the longest sample-coordinate delay support.

## Finite real projectors and image terms

On the N retained sample indices, use centered times
`t_n = (n − (N−1)/2) / Fs`. A tight bucket has cosine and sine at its nominal
tone. A wide-spaced choice tries nested buckets with one, three, five, seven
or nine frequencies separated by 6.25 Hz, up to −25 to +25 Hz around the nominal
tone. It selects the smallest bucket that passes the complete certificate,
including known input conversion. The actual real rank is twice the number of
retained frequencies. This is local receive geometry and does not alter the
transmitted FSK profile. Keeping nine bins under None would pay an unnecessary
noise penalty; fixed-wide results below belong to the earlier reference stage.

For the normalized centered finite sum

`d_N(f) = sin(pi N f/Fs) / [N sin(pi f/Fs)]`,

the complex K-column Gram H has entries `d_N(f_i−f_j)`. The image matrix E has
entries `d_N(f_i+f_j)`. Centering makes the cosine/sine cross block exactly
zero, and the two real Gram blocks, normalized by N/2, are `H+E` and `H−E`.
The operating scorer solves these complete blocks. Nine separate two-column
corrections would omit the correlations introduced by trimming.

Let `e >= ||H^(-1/2) E H^(-1/2)||`. The implementation bounds this by the
certified inverse norm times an image row-sum bound across the entire declared
common-frequency search hull. If `e < 1`, inverse Loewner bounds give

`H^-1/(1+e) <= (H ± E)^-1 <= H^-1/(1−e)`.

For an incoming line, let v contain its positive-frequency finite sums and w
the negative-frequency image sums. Averaging both unknown real quadratures
cancels the cross terms. If `g = v' H^-1 v`, the real correct-bucket response is
at least `g/(1+e)` and the response in another bucket is at most
`(g + w' H^-1 w)/(1−e)`. Image sums are bounded using the finite denominator
over their whole allowed frequency interval, not by dropping the negative
image or evaluating one carrier frequency.

For the proper line covariance
`C_nu[n,k] = .5 cos(2 pi (f_m+nu)(t_n−t_k))`, total mean core energy is N/2.
Thus these normalized projector responses are exactly the relevant trace
ratios. Competing complex responses are summed over every wrong tone; the
worst legal alphabet position is used, including edge tones. The implementation
uses translation symmetry to avoid a separate M-by-M response calculation.

## Certified grid, tails and moment dual

Let r(nu) be the lower real correct response and c(nu) the upper sum of wrong
responses. For any lambda >= 0,

`E[r] >= inf_nu [r(nu)+lambda nu²] − lambda sigma_eff²`,

`E[c] <= sup_nu [c(nu)−lambda nu²] + lambda sigma_eff²`.

Each lambda in a fixed quarter-octave list gives a sufficient bound. Selecting
the best bound only changes tightness. No distribution is estimated or fitted.

The inner grid has spacing at most 0.05 Hz and extends to the smaller of
128 Hz and three quarters of the lowest candidate frequency. Between grid
points, interpolation error is explicitly charged. For normalized exponential
vector x(nu), `||x'|| <= 2 pi t_max` and
`||x''|| <= (2 pi t_max)²`. A single orthogonal projection therefore has
`|g''| <= 16 pi² t_max²`. A sum of projections gains its complete-frame
operator bound Gamma, rather than an independence assumption. Linear
interpolation over spacing h incurs at most `M h²/8`; the added quadratic
lambda term contributes `2 lambda` to curvature.

The full positive-frequency frame is exactly orthogonal when the nominal
160 ms count is integral. Otherwise its finite Gram row sums bound it.
Restricting that full frame to the core cannot increase its absolute frame
operator norm. Real image rows and inverse-Gram conditioning are then charged
to obtain the complete real-bank bound Gamma. Consequently the unsearched
frequency tails use `r >= 0` and `c <= Gamma` together with the lambda quadratic.
There is no hard Doppler cutoff or uncharged grid gap.

Finite sums use a degree-21 sine polynomial after reduction in units of pi;
the remainder on the reduced half-pi interval is below 2e-18. Near zero, the
Dirichlet ratio uses its fourth-order series. An explicit kernel allowance
`max(2e-10, 1e9 × long-double epsilon)` charges range reduction, floating
division and rounding for the supported Fs/count/frequency ranges. Inverse
residuals and the kernel-entry allowance bound inverse error before any
response is admitted. A further 1e-8 is charged to each scalar dual bound.
These finite-arithmetic allowances are deliberately conservative; independent
source review and finite-basis checks must verify their applicable ranges.

More explicitly, after reducing `x=f/Fs` to the centered unit interval,
the supported count is at most 30,720 and the largest sine argument before
integer reduction is at most half that count. Rounding in that reduction
therefore contributes at most an order-`epsilon × N` argument error. Outside
the small-ratio series branch, `N abs(sin(pi x))` is at least approximately
0.003; the chosen `1e9 epsilon` budget exceeds the resulting reduction,
polynomial-operation and division errors on binary64-or-better long double.
The fixed 2e-10 floor covers the extended-precision implementation separately.
The inverse residual rho includes both the computed residual and
`K × kernel_error × ||inverse||_infinity`. When rho < 1, the true inverse norm
is at most `||inverse||/(1−rho)`, and inverse error is at most
`||inverse|| rho/(1−rho)`. For K correlation values with componentwise error
delta and absolute value at most one, the quadratic response charges
`K × inverse_error + inverse_norm × K(2 delta+delta²)` plus arithmetic error.
These are norm/error bounds, not agreement with a sampled reference alone.

## Independent phase diffusion and admission

Absorb phase at the core midpoint into the unknown quadrature. For independent
Wiener phase variance rate q, its normalized mean perturbation energy obeys

`epsilon_phi <= q × mean(abs(t_n)) <= q L/4`.

The L2 triangle inequality and each projector's norm give

`R_phi >= max(0,sqrt(R0)−sqrt(epsilon_phi))²`,

`C_phi <= [sqrt(C0)+sqrt((M−1)epsilon_phi)]²`.

The M−1 factor is a safe bound for the competing projector sum, without
independent noise-bin or signal-bin assumptions. Admission requires both
`R_phi >= .75` and `R_phi >= 3 C_phi`. The threshold is an explicit engineering
expected-energy margin, not a fundamental modulation limit, BER guarantee or
silence threshold. R0 and epsilon_phi are exposed separately so an SNR screen
cannot silently treat the phase-perturbed Gaussian mixture as Gaussian.

Channel passband checks separately include the full tone buckets, oscillator
search hull and a documented 3B capture allowance. That allowance is an
engineering band-edge budget, not bounded Doppler support. A larger declared
spread must still pass the moment test; a convenient simulated channel cannot
override it. Positive communication trials, public synchronization, soft
information, noise observations, sustained weak continuation and complete
quiet scoring remain separate acceptance work.

### Related coherent-QAM phase gap: a proposed bounded-input extension

The FSK proper-Gaussian reference must not be transferred to deterministic
QAM symbols. A separate read-only phase-admission question found that a
declared Wiener phase standard deviation up to 100 rad/sqrt(s) can destroy
coherence across public fragments even when a per-symbol tracker decodes.
The following is a proposed fixed-geometry extension, not an implemented
admission threshold or an independently qualified receiver result.

Let deterministic unphased input x have a proven peak A, let the actual
downstream kernel have K=sum|h| and M1=sum|h|*|lag| in clock-stretched source
seconds, and let v=F[x]. Use fixed nonnegative observation weights summing
to one and remove a common phase at reference time t0. The main phase term
and commutator obey Gaussian quadratic majorants

`D0² = sum_i w_i |v_i|² phi_i²`,

`D1² = sum_i w_i A² K sum_lag |h_lag| (phi_(i−lag)−phi_i)²`.

This follows pointwise from `|exp(ia)−exp(ib)|<=|a−b|`, kernel Cauchy and
then the observation-norm triangle inequality. For a real Wiener phase of
variance rate q, their traces are bounded by

`t0_bound=q sum_i w_i |v_i|² |t_i−t0|`,

`t1_bound=q A² K M1`.

Writing a Gaussian vector through its covariance square root makes each
majorant a positive semidefinite Gaussian quadratic form. Proposition 1.1
of [Hsu, Kakade and Zhang (2012)](https://www.cs.columbia.edu/~djhsu/papers/quadratic-ecp.pdf)
gives its trace/spectral tail. Bounding both spectral quantities by the
trace and taking a union bound yields, for x=log(2/p), probability at least
1−p of

`||phase_error||_w <= sqrt(1+2sqrt(x)+2x)*(sqrt(t0_bound)+sqrt(t1_bound))`.

The paper's positive-semidefinite Gaussian assumptions apply to these
majorants; they do not turn arbitrary colored/noise or adaptively selected
observations into the same law. A relative public-score allowance needs
an actual retained-template norm lower bound, unknown-neighbor/pulse peak
bounds, nuisance-operator norm and a predeclared selection/probability budget.
Actual observation rows, all fragment gaps and filter support replace a
symbol-center-only time moment. Distinct phase insertion points need their
own downstream kernels and conditional/union accounting.

The scalar comparison is only a diagnostic: at 1000 baud, classic public
point positions have mean absolute time 36/Rs, giving about 2.77e-6 for
ordinary combined phase variance q≈7.69e-5, versus 360 at q=10000. Contiguous
sixteen-symbol positions instead have 4/Rs. Neither quantity includes the
mandatory filter/observability terms or establishes an admission cutoff.
In particular the private FSK input envelope assumes the v2 public 44.1-kHz
TX floor and matching nominal Fs; QAM has no such peer contract. Exporting
that FSK route cache as a coherent phase certificate would be unsound.

## First native calculation, 29 November 2026

Root built the canonical Release library with GCC 14.2 on the Ryzen 5 PRO
5650U, then ran the fixed-schedule arithmetic and pure compatibility tests.
Both passed in 3.99 wall seconds; the compatibility calculator itself took
3.98015 seconds. It evaluated all seven choices at five declared D/B points
and checked that the legacy fixed/Gaussian selector cannot change admission.
Independent direct finite-basis identities checked the tight and full wide
real projectors, including a 44.1 kHz case. No modem waveform or channel trial
ran in these tests.

All rows below have zero declared clock and phase diffusion. Values are
conservative mean-energy bounds, not measured reception probabilities.

| Geometry | B/D | R lower | C upper | Certificate |
|---|---:|---:|---:|---|
| 256 tight, SSB | 1 Hz / 2 ms | 0.968983 | 0.0912604 | Admit |
| 4 tight, SSB | 1 Hz / 2 ms | 0.969886 | 0.0500583 | Admit |
| 4 tight, SSB | 10 Hz / 3 ms | 0.0804207 | 0.949426 | Reject |
| 64 wide, wire | 10 Hz / 3 ms | 0.968565 | 0.0716474 | Admit |
| 16 wide, SSB | 10 Hz / 3 ms | 0.949659 | 0.0711533 | Admit |
| 4 wide, SSB | 10 Hz / 3 ms | 0.955884 | 0.0624200 | Admit |
| 64 wide, wire | 30 Hz / 7 ms | 0.767481 | 0.252385 | Admit |
| 16 wide, SSB | 30 Hz / 7 ms | 0.752220 | 0.254182 | Reject, 3:1 margin |
| 4 wide, SSB | 30 Hz / 7 ms | 0.753257 | 0.241729 | Admit |

Every catalog choice passes clean, 0.5 Hz / 1 ms and 1 Hz / 2 ms with these
zero-oscillator assumptions. Every tight choice rejects 10 Hz / 3 ms and
30 Hz / 7 ms. Larger alphabets do not necessarily share a boundary: their
competing-bank sum and their absolute-frequency image bounds differ. The
64-wide choice is evaluated on wire because its complete bank cannot fit SSB.
These results do not substitute for checking actual oscillator declarations.

Exact source SHA-256:
`32edee794b70d8669ba1de07f871b393fde33816a90f16ca47176d87b78d0cb4`;
header
`c6b0a107c7a5c65ac3ec66973baad40b25a0b0d256065dfdce4b656ff6292bfa`;
calculator
`1fbc337779296b5974c980b0131b33716016559ce28da1f7b3fd5ac4ce0050aa`.
Canonical native archive:
`c01d243f4c21b865f642d1507f0048a0f85dd376d7e856b89964ed838bf7eca8`;
calculator executable:
`6e387cd0785c3634a59dd6de83efc160171a19da634c2b81fda0e464363e7242`.
The short temporary trace is `local-evidence/fast-fsk-compatibility.txt`; it
supports the pending independent review and may retire after its final outcome
is preserved here. The calculation source and this theoretical record remain
research material.

Independent review then identified nominal-time conversion of phase/Doppler
rates and delay support, and accidental reuse of a receipt with another mode.
The source now charges the clock conversions explicitly, binds receipts to
their profile/sample geometry, and adds final 1e-12 outward energy rounding.
The calculator also adds an actual SSB oscillator/phase declaration, a
mismatched-receipt rejection, a nonintegral-period 48,001 Hz geometry, and a
direct real covariance trace for a three-line PSD at zero and ±3.025 Hz.
That off-grid, edge-tone control sets its tail weights to satisfy the exact
second-moment constraint and checks all competing buckets against the exposed
pre-phase bounds. These review follow-through checks are syntax-checked;
their runtime rerun is pending. The hashes above identify the first checkpoint,
not these later revisions. Known channel/audio interpolation support and
frequency-response perturbation remain separate unresolved input-path work
before a clock-impaired PCM trial can be admitted.

### Expanded pre-input checkpoint

The follow-through mathematical controls then passed in 13.91 seconds while
sharing the CPU with codec checks. All twelve selected pure mathematical,
codec and negative-admission checks passed in 37.88 seconds. This run included
the independent off-grid discrete PSD trace, actual default oscillator/phase
values, common-CFO endpoint banks, mismatched-receipt rejection and the
nonintegral 48,001 Hz geometry. It still preceded input-filter integration and
the later 32-second anchor guard; it does not license PCM trials.

Source SHA-256:
`4401355375218667bda96b4a75a2ec25321d041a75013395d36aa73f799bbe2d`;
calculator:
`5695495fcc6aa12f131933d5a6efccbe90af070568c2ee1921889d73c7b48a05`;
executable:
`d18895f4472ceb99b3d6b55abd38aa50062fd544e38a568a3198589276022a68`.
The detailed temporary trace is
`local-evidence/fast-fsk-math-codec-details.txt`; the concise test summary is
`local-evidence/fast-fsk-math-codec.txt`. Their purpose is the pending integrated
review; the mathematical findings and these hashes remain in this research
record when redundant run receipts retire.

## Input-conversion concern raised during review

The raw projection itself has no resampler, but an actual input path may.
Finite support alone is insufficient: a fractional-phase-dependent FIR response
can introduce small amplitude/phase modulation inside a held tone. Quiet cores
must exclude its real support, and the signal-energy certificate must separately
charge its response perturbation or establish an applicable covariance bound.
A spare timing guard is not evidence that this perturbation is harmless.

The canonical `audio::Resampler::source_support_seconds` reports its finite
half-support using `(radius+1)/input_rate`, including composed stages. The
existing `native_roundtrip_filter_halo_samples` covers the supported playback
and capture conversion paths. At 48 kHz its source-derived global bound is
658 logical samples, approximately 13.71 ms; this is a conservative reference,
not a hardware measurement or a claim that every device uses that conversion.
The fractional cubic delay approximation also has up to three extra lag ticks
beyond its nominal delay parameter. These known supports need explicit input
allowances rather than being silently counted as atmospheric delay.

Source ordering limits the simulation question: `SimulationChannel::load_wave`
resamples analytic transmit input before `propagate` multiplies by the diffuse
path gains and independent oscillator phase. On a guarded held tone, a uniform
pure-tone interpolation-error bound can therefore couple the actual simulator
to its ideal clock-warped source; it need not first assume that the already
diffuse spectrum passes through a flat resampler. The fixed fractional-delay
filter is likewise before path fading; its static per-tone gain may change
path powers, which the arbitrary power-delay allocation already permits.
Support and possible source normalization still need explicit treatment.

A capture converter after physical fading has a broader question. One possible
sufficient calculation uses bounded envelope increments from the Doppler
second moment, phase increments from q, and the actual canonical FIR's absolute
tap weights and carrier-response error. A successful convenient waveform replay
would not replace that theoretical input-path bound. This issue remains a
separate dependency for positive clock-impaired and hardware-path trials.

## Input-filter coupling now implemented, awaiting integrated calculation

The canonical `Resampler::response_bound` now calculates bounds from the
actual stored interpolation coefficients, uniformly over every fractional
phase. It supplies pure-tone error e0 on a carrier-frequency interval, global
frequency-response derivative L, L1 gain K and finite support h. Its frequency
grid charges a second-derivative interpolation remainder, its phase-table
interpolation and arithmetic errors are explicit, and a common adaptive grid
keeps the complete composed calculation within one billion coefficient terms.
It is a native theoretical coefficient calculation, not a processed waveform.

The first three kernel controls passed 27 assertions in 1.24 seconds. The
initial 48-to-48 kHz adjustable bound over 0–20,160 Hz was
e0 = 0.0012648, K = 2.45556, L = 0.00107165 / Hz and h = 0.00102083 s.
The initial 48-to-8 kHz two-stage bound was e0 = 0.010290761,
K = 5.422991, L = 0.018825058 / Hz and h = 0.007552083 s; the reverse bound
was e0 = 0.006622966, K = 2.455556, L = 0.006429875 / Hz and h = 0.006125 s.
These are conservative first-checkpoint bounds. Later curvature/grid changes
can tighten e0 without changing the stored operating kernels. The temporary
trace `local-evidence/fast-resampler-certificate.txt` preserves that checkpoint;
it is not receiver qualification.

One ordering distinction matters: synthetic live loopback applies diffuse
fading and phase before native playback conversion. Both native playback and
capture filters therefore require the post-propagation bound in that case.
For the two post filters, use

`Kpost = Krx Ktx`,

`e0post = Krx e0tx + e0rx`,

`Lpost = Krx Ltx + Ktx Lrx`.

The preceding synthetic affine-clock source converter acts on a guarded pure
tone. If its uniform error is e_src, the unphased normalized RMS perturbation
is at most

`beta = Kpost e_src + e0post + Lpost (B_eff/2) + float_rounding_RMS`.

Normal-range float-output and intermediate-stage rounding is charged
separately from coefficient-blend arithmetic. The current conservative RMS
budget is four float epsilons per output-stage allowance, multiplied by the
complete gain bound; independent maximum TX and RX stage counts are summed,
because the two hardware clocks may differ. This is conditioned on nonzero
signal RMS in the normal float range, with finite, non-overloaded conversion.
A locally configured source below 64 times the smallest normal float is
rejected before the otherwise scale-free cache. Hardware ADC/DAC quantization,
clipping and physical noise remain part of hardware/channel qualification.

The first input implementation charged phase by a deliberately broad
post-filter gain bound. Capture/playback filtering observes phase outside the
retained core. With the post-filter half-support stretched by the known
converter clock limits, that sufficient bound was

`epsilon_phase = Kpost² q (Lcore/4 + hpost)`.

Then set `delta = beta + sqrt(epsilon_phase)` and

`R >= max(0,sqrt(R0)−delta)²`,

`C <= [sqrt(C0)+sqrt(min(M−1,Gamma)) delta]²`.

The complete-bank operator bound Gamma safely improves the independent
projector-count bound where applicable. The full perturbation energy
`delta²` is exposed separately: a lower-tail SNR calculation must not treat
this phase/quantization coupling as a new Gaussian covariance.

### Actual default failure and the tighter phase/reference calculation

The first input-aware run passed the kernel calculator's 36 assertions in
3.97 seconds and the white-reference CDF's 233 assertions in 1.08 seconds.
All seven clean choices passed the energy certificate with J=0. The complete
compatibility appraisal then failed its earlier assumption that four-tone
tight spacing must remain accepted under the SSB oscillator declarations.
The failure was retained; no spread PCM trial was run to override it.

For 100 ppm baseband error, 0.5 degree/sqrt(s) baseband phase diffusion,
1 Hz / 2 ms, and zero configured RF shift, the first input checkpoint gave:

| SSB choice | Raw R0 | Raw C0 | Final R | Final C | Result |
|---|---:|---:|---:|---:|---|
| 256 tight | 0.975692 | 0.418086 | — | — | Reject raw 3:1 margin |
| 64 tight | 0.980317 | 0.408361 | — | — | Reject raw 3:1 margin |
| 16 tight | 0.981282 | 0.390046 | — | — | Reject raw 3:1 margin |
| 4 tight, final 384 kHz floor | 0.981516 | 0.304377 | 0.929187 | 0.340337 | Reject after coupling |
| 16 wide, J=0, 8 kHz floor | 0.978422 | 0.00285415 | 0.756099 | 0.0383777 | Admit mean margin |
| 4 wide, J=0, 8 kHz floor | — | — | 0.758353 | 0.0338608 | Admit mean margin |

The explicit 30 MHz RF-oscillator case had the same acceptance outcomes.
The 64-wide SSB choice remained invalid by bandwidth. The four-tight failure
had filter RMS beta = 0.00680101, phase energy bound 0.000398819 and total
perturbation energy 0.000716711, with Kpost = 13.0077 and
Lpost = 0.0132373 / Hz. The 16-wide accepted case had beta = 0.0680085,
phase energy bound 0.00266296, Kpost = 28.7269 and Lpost = 0.13459 / Hz.
The broad phase-gain bound could therefore defeat a useful lower-tail SNR
screen despite a mean-energy admission. The trace is
`local-evidence/fast-fsk-input-math-details.txt`; helper source SHA-256 was
`42623244ac2e3476da74f78e7ccde788bea29e4d87cedbce45bfeb2680b9e00c`.

The corrected appraisal requires an actually supported wide fallback, rather
than requiring this particular tight choice to pass. Separately, a tighter
phase bound uses the actual absolute kernel-lag moment
`M1 = sum(abs(g_tau) abs(tau))`, now explicitly exposed by the canonical
resampler certificate. Its cascade bound is `K2 M1_1 + K1 M1_2`.

Commuting the output phase through the post filter separates a common phase
over the observation core from phase differences over individual taps.
For independent Wiener phase and unit-power stationary diffuse input,
Minkowski and weighted Cauchy give

`phase_RMS <= A_actual sqrt(q Tcore_source/4)
              + (1+e_src) sqrt(q Kpost M1post_source)`,

where `A_actual <= 1 + e0post + Lpost sigma + Kpost e_src`.
The source-filter error is included because the Gaussian reference now folds
that deterministic filtering into its covariance. Both the core-time extent
and the absolute lag moment use conservative clock-stretched source
coordinates. This replaces the unnecessary full Kpost amplification of phase
variation across the entire core; it does not relax the energy thresholds.

Deterministic linear interpolation preserves a proper Gaussian reference.
Consequently the filtered pre-phase reference uses

`R_G >= max(0,sqrt(R_ideal)−beta_linear)²`,

`C_G <= [sqrt(C_ideal)+sqrt(min(M−1,Gamma)) beta_linear]²`,

with `beta_linear = Kpost e_src + e0post + Lpost sigma`.
Signal-dependent float-output rounding is excluded from that reference.
Only `rounding_RMS + phase_RMS` remains in the Markov perturbation budget.
The receipt exposes the ideal bounds separately; its
`correct_energy_lower_before_phase` now means this filtered Gaussian
reference, and `total_perturbation_energy_upper` is the remaining nonlinear
coupling energy relative to that reference. Mean-energy admission applies the
same full conservative perturbation and the same 0.75/3:1 thresholds.

A local `Profile.fsk_minimum_hardware_rate` hint permits Auto to try higher
qualified device floors when its Expected-SNR screen needs a smaller
perturbation. It is excluded from the peer waveform identity. The shared
certificate caches and binds this local setting, and the audio path enforces
the selected floor and the same canonical rate-candidate set. Manual zero
retains the automatic physical-compatibility floor. The refined phase/reference
calculation passed its integrated native mathematical run in 35.87 seconds.
The canonical lag-moment/kernel calculator passed forty assertions in
4.15 seconds; the exact white-reference CDF passed 233 assertions in
1.19 seconds. These are mathematical checks, not new communication trials.

The production `resolve_snr_preset` check at the actual SSB default selected
`16-62.5spacing_6.25rate-FSK`, with local and selected native hardware floor
16,000 Hz, J=0/rank two, filtered Gaussian-reference bound R_G = 0.953745 and
remaining nonlinear perturbation-energy bound 1.298e-5. That check exercised
the production selector rather than a duplicated test implementation. The
same declarations at −20 dB were rejected by its current conservative
sufficient reference screen. This is not a fundamental low-SNR impossibility
claim: the screen's per-symbol outage and noise margins do not qualify the
fixed LDPC code, public acquisition or complete receiver at weak SNR. Their
bounded native investigation remains required before treating the screen as
a practical sensitivity floor.

The source checkpoint was
`afb1d085a65cceda809ef901539e3bbdf8424cb9bf41fdbd2439e87ecc450b53`,
with the retained summary `local-evidence/fast-fsk-refined-math.txt`.
The later ramp-aware timing primitive is a separate change. Its independent
rank-two finite projection checks and three matched clean timing diagnoses
pass within the separate 31-tick timing component, as recorded in the receiver
section below. Multi-bin asymmetric projection checks also pass at the later
primitive checkpoint recorded below. No noisy or diffuse timing license
follows from the mean-energy calculation alone.

Every native candidate hardware rate must carry the complete tone buckets,
common-offset hull, differential-clock residual and engineering 3B capture
allowance inside its 0.42-times-rate reference band. The certificate starts at
that passband-derived rate floor and raises it until the full energy margin
passes. Actual audio must use the same candidate set and selected floor.
Response calculations are cached by their canonical converter geometry;
raising the floor changes the candidate envelope, not the operating modem.

The retained raw window separately charges the full global native roundtrip
halo plus the synthetic source converter and three fractional-delay ticks;
these supports are summed because synthetic live loopback composes them.
Keeping this support bound fixed lets receiver-width/hardware-floor choices
reuse the same physical core. The 32-second anchor allowance is a later choice
to avoid expiration during a weak terminal fragment followed by true quiet;
actual absence eligibility must enforce that same limit.

Source review of the input coupling cleared its stated scope. The refined
mathematical/default selection checks pass; broader communication, weak-SNR,
timing and noisy physical-completion qualification remain separate work.

## Independent peer hardware routes and floor-conditioned cores

The preceding global-halo tables and 16-kHz Auto result are retained historical
calculations. A later physical-contract review found two missing peer
dimensions. A local capture hint cannot restrict a remote transmitter's DAC
routes. Also, a remote nominal processing rate differing from the receiver's
could produce a different multistage converter and support even when their
tone waveform IDs matched. Narrowing both directions by a local hint, or
silently assuming a common nominal rate, would therefore be unsound.

The settled FSK v2 public contract now binds the nominal logical sample rate
and a 44,100-Hz native hardware baseline into the configured peer identity.
Both canonical transmit and receive enforce that baseline; local hints may
raise the receiver's capture floor. Peers must configure the same nominal
FSK processing rate, while their actual hardware rates and clocks remain
independent. Received content does not select those rates or allocations.
This deliberately excludes direct hardware paths available only below
44.1 kHz; it trades that device coverage for a public, enforceable converter
bound. A device unable to supply a qualified format must report unavailable.

For each local floor, playback response/support is maximized over
`rate_candidates(nominal_Fs, public_44100)`, and capture independently over
`rate_candidates(nominal_Fs, local_floor)`. A locally raised floor never
narrows the playback set. The support helper accepts these two floors
separately. Its independent pure check passed 47 assertions; output is
`local-evidence/fast-resampler-independent-floors.txt`, with hashes in
`local-evidence/fast-negative-api-independent-halo-hashes.txt`. At nominal
48 kHz, public-TX 44.1 kHz / local-RX 48 kHz still needs 115 samples of native
half-halo; using 48 kHz in both directions would give only 110. The old
global-TX / RX44.1-kHz envelope gives 424, and TX44.1-kHz / global-RX gives
349. These are theoretical finite-support bounds, not measured hardware
qualification.

The compatibility helper now determines passband/local candidate floors
first. At each candidate it computes the independent native half-halo,
adds the same synthetic affine-converter and three fractional-delay ticks,
and derives the exact guarded core before the unchanged moment-dual proof.
It then applies the response/phase/rounding coupling for those same two
route sets. Every candidate must retain R≥.75 and R≥3C; a floor that leaves
no core or fails ideal separation can proceed to a higher floor without
weakening either condition. Small scalar ideal-proof results are cached by
the exact retained geometry and frequency/moment envelope. Filter coupling
remains outside that cache.

Receipts expose the public transmit floor, selected geometry/capture floor
and exact native halo. The projection constructors bind these fields along
with mode, nominal rate and requested local hint. The timing allocation
remains T/256 plus the existing clock/anchor terms; reclaiming converter
support does not itself establish a new noisy timing accuracy.

The integrated v2 peer/floor run and independent source/body review passed
for this mathematical scope. The earlier communication checkpoints are not
retroactively qualification of this v2 peer contract. The new production
Auto20 calculation at B=10 Hz / D=3 ms passed with normal 100-ppm / .5-degree
baseband phase declarations, one-ppm independent RF oscillator and
.05-degree RF phase when shifted. It selected four-tone, 62.5-Hz-spaced FSK
with J=2 / real rank ten, automatic local hint zero and selected capture
floor 44,100 Hz. Public playback floor remained 44,100 Hz independently.

| RF shift | Mean R lower | Competing C upper | Filtered Gaussian R_G | Remaining nonlinear energy upper |
| --- | --- | --- | --- | --- |
| 0 | .783104 | .100201 | .788987 | 1.10078e-5 |
| 30 MHz | .783054 | .100232 | .788965 | 1.11138e-5 |

Both receipts retained `.135292` seconds and 115 native half-halo samples.
Output is `local-evidence/fast-fsk-v2-auto-hf-high.txt`; the integrated
source/binary hashes are in
`local-evidence/fast-native-curve-floor-integration-hashes.txt`.
Compatibility source SHA-256 was
`866c824d9be8186a49f6fdcfae6892e78f0d337037c77df7b2635b7eceae266b`,
appraisal source
`573abb2bfb7c2bd38bd6a635f8a487e2835f1e430f6255af10a22f35fc44d126`,
Fast archive
`bdf90b37d66cafebf1db094c1e98d573096e82243d18efd6f397ac997eb4ea66`,
and calculator executable
`eca16313a6dba30a5fac94b143b72da717d6653c7d3fb86cfad278f687935c77`.
This supports a physically described configuration default, with the same
stated conservative Auto screen; it does not qualify noisy/diffuse timing,
coded communication or physical quiet completion.

## Ramp-aware full-symbol timing primitive

The trimmed DATA/null operator remains unchanged. Timing now has a separate
public-window projection primitive whose wanted and competing tone hypotheses
all use the same canonical amplitude envelope. The transmitter and timing
primitive call `fsk::amplitude_envelope`; there is no second ramp formula.
Each window uses the actual public integer sample count from consecutive
`symbol_tick` boundaries, including floor/ceil alternation at nonintegral
local rates such as 48,001 Hz.

With actual amplitude weights w, define the normalized weighted complex moment

`F(f) = d_N(f) + (1/N) sum_edges (w[n]²−1) exp(i 2 pi f t_n)`.

The implementation evaluates only the at-most-two 2 ms edge ranges. Nine
possible difference-frequency moments are shared by a shape across tones and
carrier hypotheses; each tone needs only `2b−1` sum-frequency moments. The
tail oscillator is explicitly initialized at its first edge index, so a gap
from the leading edge cannot continue the wrong phase. Setup is
`O(M b edge_samples + M b³)`, rather than an N-by-rank-squared construction.
Weights are immutable before worker publication and shared through a bounded
weak cache; expired shapes retain no sample-buffer ownership.

The normalized real Gram entries are

`G_cc = Re(F(f_i−f_j)+F(f_i+f_j))`,

`G_ss = Re(F(f_i−f_j)−F(f_i+f_j))`,

`G_cs = Im(F(f_i+f_j)−F(f_i−f_j))`, with `G_sc = G_cs'`.

An up-only or down-only ramp is asymmetric, so its cross block cannot be set
to zero. The full `2b` real Gram is factored once per immutable timing bank.
Correlations use w times the actual input; the score has the same `2/N`
normalization as the rectangular projector. All-tone scoring remains
`O(M N b)` and preserves the same wanted/competitor weighting.

Initial independent finite-vector checks cover rectangular, up-only and
down-only windows at both integral and alternating public sample counts.
They compare projection energy with a directly constructed weighted basis,
check the wanted winner using the same all-tone operator, verify shared shape
ownership, and compare measured storage with the predeclared bound. Multi-bin
checks add admitted J=1/J=2 geometries, nonzero common offset and mixtures of
several frequencies within the wanted bucket. These are projection algebra,
not channel communication trials. Their current execution status follows the
retained validation checkpoint; noisy or diffuse timing accuracy still needs
its own conditional-oracle evidence.

Timing-plan reservation now uses explicit owned-bank, shared-weight and
constructor-temporary bounds. It counts every retained CFO/shape bank,
deduplicates actual shared weight buffers for telemetry, and separately
charges constructor scratch and bounded cache metadata. A former fixed
64 MiB common allowance is not assumed sufficient for a possible fifty-offset,
six-shape, rank-eighteen plan.

### Multi-bin primitive runtime checkpoint

The later native build completed the bounded `--timing-projection` appraisal
successfully. Its multi-bin finite-vector cases used
`4-62.5spacing_6.25rate-FSK` with J=1/real rank six and
`16-62.5spacing_6.25rate-FSK` with J=2/real rank ten. Both used a +0.75 Hz
common-offset hypothesis and independent mixtures of frequencies inside the
wanted bucket. Rectangular, up-only and down-only weighted projections passed
the direct energy/winner identities. The retained rank-two cases also passed
at 48,000 Hz and 48,001 Hz, including both actual public symbol counts where
they differ, shared-weight identity and storage-bound assertions.

These are finite projection-operator checks. The declarations used to select
the multi-bin geometry do not turn the basis-vector calculation into a fading
experiment. There is no J=4/rank-eighteen runtime claim here, no noisy or
diffuse timing inference, and no complete-receiver communication or CPU-capacity
qualification from this result.

The command was
`build/dev/test_fast_fsk_compatibility --timing-projection` and exited zero.
The short trace is `local-evidence/fast-fsk-multibin-timing-projection.txt`;
`local-evidence/fast-quiet-diagnostic-binary-hashes.txt` records the matched
native archive SHA-256
`29aa5bbc02cf8cf075e9e927c114da201cfaaa1fad9fb61a56de496cb61eceb4`
and appraisal executable SHA-256
`7f67d22a652fb3131a3c10fad3dbdee664ccd2d92ff54edc2c2c8eb3db37ee83`.
The compatibility source was
`5c5d5ac8f08be072ded7f11667a133f962af6934349dd5b21922b22784290b3f`,
its header
`c2941e75ad2170f3b98265fde21182262cf4261c700da4e5d6c041b51ecc3c2b`,
and the retained appraisal source
`183fc3a16366e38b6c2329c2beff675f4807d0d93c922f9f184bd88251079b57`.
Temporary run receipts support the continuing integrated qualification and may
retire after its final scoped outcomes are retained. The theoretical source,
methods, conclusions and provenance remain research material.

### One-tone retained timing projector, source checkpoint

The interval design later in this note requires a common observed vector
that stops before any candidate's unknown DATA influence. The new
`FskTimingProjector` is a one-known-tone primitive, with explicit actual
full-symbol sample count, canonical up/down flags, retained first/past
indices and common CFO. Its score accepts only the retained samples. It
never fills an unobserved suffix or constructs all M buckets for a clip.
The original full-symbol midpoint and ramp offsets remain authoritative.

For N retained samples let A contain the canonical weighted cosine/sine
columns normalized by sqrt(2/N). A shifted Dirichlet sum supplies the clipped
rectangle, and clipped edge corrections use the actual shared amplitude
weights. All real Gram blocks, including asymmetric cosine/sine terms, are
retained. Rank is fixed at twice the selected number of frequency bins;
singular or insufficiently conditioned clips throw rather than silently
changing rank per timing hypothesis.

The helper reports condition, workspace and a numerical score-error
coefficient multiplying the observed input squared norm. Its constructor
compares the actual oscillator recurrence against the bounded trigonometric
reference in O(N times bins) work. If each coefficient discrepancy is at
most e, the normalized basis error has Frobenius norm at most
`sqrt(2*rank)*e`. For the symmetrized stored inverse V and exact Gram inverse
H^-1, the operator discrepancy is bounded by

`||A||² ||V−H^-1|| + ||V|| (2||A|| ||E||+||E||²)`.

The existing inverse helper's infinity-error allowance is converted to a
spectral allowance before symmetrization. Double product, long-double sum,
correlation conversion, quadratic evaluation and final scaling errors are
then charged by absolute-dot-product/Cauchy bounds, with round-to-nearest
required. Shared immutable ramp storage, retained owned matrices and
constructor scratch have separate admission bounds. This is a deterministic
projection/error primitive; it does not supply a probability law for timing
selection or turn expected diffuse retention into a realization error bound.

The integrated direct clipped-Gram algebra checks passed at the same v2
checkpoint above, with output
`local-evidence/fast-fsk-v2-partial-projector.txt`. They cover nominal
48,000/48,001 Hz and both actual floor/ceil symbol counts, asymmetric retained
up/down edges, nonzero .75-Hz CFO, rank two and rank ten, rank-deficient clips,
workspace and cancellation. Reported condition bounds were about
1.00079–1.00105 for rank two and 2.07262–2.39698 for rank ten; numerical error
coefficients were about 2.14e-8 and 6.51e-7–8.26e-7. Independent focused
source review found no algebra blocker and caught the initial falling-edge
coverage omission before the passing run. These checks do not establish a
timing confidence interval or permit diffuse PCM trials.

The next productive-prefix dependency replaces the partial primitive's
per-constructor oscillator witness scan with the already bounded `sin_pi`
coefficient recipe, used by both raw scoring and prefix construction. The
shared rotation accepts only relative coordinates up to 33 nominal seconds
and frequencies within .45 Fs. Its largest phase is 5,702,400 in pi units;
forward phase/reduction error, the reduced sine polynomial and double
conversion are charged by a uniform four-times-`kernel_error` component
allowance. This removes O(N times bins) constructor preparation; clipped
edge moments and the small full real inverse remain.

The primitive additionally exposes raw cosine/sine correlation scoring,
frequencies and a physical inverse-operator norm including the factor 2/N.
A prefix scorer must charge its own accumulation, subtraction and phase-
rotation errors through that norm. The raw primitive's input-energy error
bound does not silently certify another correlation implementation. This
new numerical-recipe/API change passes syntax checks and independent focused
source review at compatibility SHA-256
`4313d4f1e501bf87ee918d53cd92b776a83734b42d583ce47771814e092b54fe`
and header
`d10e0c8599ec8dc88eb053e6781ea9887097a7fdd3cc285711d0ca08526c6152`.
The expanded relative-phase/direct-Gram controls subsequently completed with exit zero:
all twelve clipped rank-two/rank-ten rows at 48,000/48,001 Hz passed, together
with the full relative-phase helper controls. Output is
`local-evidence/fast-fsk-bounded-rotation-projector.txt`; provenance is
`local-evidence/fast-adjacent-knot-hf-default-hashes.txt`. Archive SHA-256 was
`a56a8c2f9e425e651c9485ed19abe65cc07cfefdb236af3a59209e9914f81d57`
and calculator executable
`a858c71251be78f6aa3095ba40e1522e2ddbd02a480cc0803bacbcdf3dbb18cb`.
This is completed native pure-projection coverage, not a timing-word or
receiver result. Prefix score evaluation may conservatively charge
`32*rank²*epsilon_double*physical_inverse_norm*||correlations||²`, provided
the correlation norm is bounded outward and other prefix errors remain
separate. No per-origin full sample scan or all-tone fallback is introduced
by the interface. This review does not establish a timing confidence law.

### Productive-prefix ON-word component

`FskTimingWord` keeps the per-symbol real rank from the compatibility receipt;
K known symbols have total point-projector rank `K*2*bins`, rather than an
assumed rank-two whole-word coherent fit. It forms one local-coordinate
correlation prefix per distinct frequency, borrows the receiver's existing
worker pool, and corrects only the short canonical ramp edges. Every origin
uses the same observed common vector. A last symbol can be clipped before
unknown DATA, with no fabricated suffix and no candidate-specific rank drop.

For a continuous half-sample origin cell, retain rows that have unit
amplitude for every origin in that cell. Translation rotates each cosine/
sine pair without changing its span on those interior rows. On the remaining
possible edge rows, permit arbitrary coordinates. Every true translated
symbol subspace is therefore contained in the direct sum of its fixed
interior subspace and free edge coordinates. Its orthogonal projector P
obeys the deterministic energy upper bound

`y' P y <= sum_symbols ||P_interior y||² + ||y_edge_union||²`.

Adjacent-symbol edge ranges are merged and charged once. The common interior
must retain the full real rank for every cell; otherwise the complete
measurement returns unscored. The free-edge superspace can have higher rank
than a point projector. It supplies only a conservative continuous upper;
it does not change the equal point-rank used by a separate Gaussian score
comparison law. The reported lower is at the fixed representative point,
not at every fractional origin in its cell.

Prefix construction, endpoint subtraction, phase translation and cached
edge coefficients carry separate uniform component error bounds. The
canonical direct-correlation allowance uses the maximum ACTUAL symbol
sample count, including the longer count at nonintegral Fs. For an outward
correlation-norm bound Q and error-vector norm D, the physical inverse norm
R supplies the quadratic perturbation allowance `R*(2QD+D²)`, in addition
to score-evaluation rounding and the primitive's input-energy error.
Cancellation zeros are not assumed exact unless the whole observed vector
is exactly zero. The workspace bound charges shared ramp storage per possible
owned projector; it does not assume that a global weak shape cache cannot
evict a still-live entry. Retained data, cached geometry, common arrays,
per-lane prefixes and caller-owned worker stacks remain distinct charges.

This component's arithmetic and subspace argument concern origin at one
fixed supplied CFO. The outer caller still owes complete admitted-CFO
coverage, a physical model-gap allowance, shared-vector validity and the
predeclared finite hypothesis/decision budget. A `None` spread label does
not prove flat native filtering or phase coherence. Source repairs have
been independently reviewed; the bounded pure timing-word appraisal and
receiver integration remain pending at this record. No ON/OFF fusion,
weak-signal timing, diffuse success or physical-completion license follows
from this source-only component status.

## Actual-projector white reference binding

The acquired receiver can lazily request the actual selected bank's two Gram
blocks for its eight public sync tone positions. Repeated positions are folded
with square-root multiplicity. The matrices factor the symmetric part of the
stored inverse actually used by the quadratic scores, rather than assuming
an ideal orthogonal denominator. Finite-kernel errors, inverse-factor
residuals and their congruence norms provide explicit operator bounds.

The operating oscillator's deterministic coefficients are checked by finite
enumeration of every coefficient in those public projection windows against
the bounded Taylor reference. No received signal or channel realization is
used. This charges platform trigonometric/recurrence differences without
assuming that a convenient libm result is exact. Small numerical cosine/sine
cross blocks are charged to both denominator-block lower bounds and to the
ON numerator norm bound. The threshold then uses its actual correlated
denominator spectrum; repeated tones cannot create independent noise samples.

This binding covers the deterministic score coefficients and matrices.
Signal-dependent floating accumulation, PCM quantization and nonwhite physical
noise must not be called an exact Gaussian quadratic-form identity on arbitrary
received PCM. The one-percent figure remains a declared mathematical white
reference, with operating completion qualification separate. The Gram method
is lazy after acquisition, requires at most 72 columns per block, and uses no
N-by-column stored coefficient array. The returned blocks require at most
82,944 bytes of value storage; the native owner separately charges their
capacities and a conservative 64 KiB assembly scratch allowance.

### OFF-reference change alarms and their calendar budget

The reference-change alarm uses a different statistic from the two-group
physical-quiet decision. Let `G` be the sum of the eight actual sync-position
quadratic scores, retaining repeated positions. For one current guarded OFF
core and eight prior OFF cores, define `X` as the current score and `Y` as the
arithmetic mean of the eight prior scores. With independent stationary white
samples and a fixed projection geometry, the common noise variance cancels and

```
X = sum_i lambda_i chi_square_i(1)
Y = (1/8) sum_i lambda_i chi_square_i(8).
```

The prior sample set is prospective: it does not contain the current OFF
core. The actual-G eigenvalue intervals `l_i <= lambda_i <= u_i` include the
finite-kernel/Gram assembly errors and the residual/polar Weyl certificate of
the bounded eigensolver. Unlike the quiet numerator's independent-symbol
reference, this alarm uses the same actual quadratic form for both X and Y;
the separate quiet numerator norm multiplier is not applied asymmetrically.

For an upper ratio threshold `q > 1`, any `0 < s < 1/(2 max_i u_i)` gives the
following squared Chernoff bound:

```
P(X/Y >= q)^2 <= product_i
    (1 - 2 s u_i)^(-1) (1 + 2 s q l_i/8)^(-8).
```

For a lower ratio threshold `0 < q < 1`, any
`0 < s < 8/(2 q max_i u_i)` gives

```
P(X/Y <= q)^2 <= product_i
    (1 - 2 s q u_i/8)^(-8) (1 + 2 s l_i)^(-1).
```

The implementation uses an approximate derivative search only to propose `s`.
An independently evaluated outward interval product must certify the proposed
bound; failure to find a certified candidate cannot authorize an alarm limit.
Integer powers avoid log, exponential and square-root accuracy assumptions in
that acceptance calculation. Ratio bisection retains the certified side.
The selected geometry's immutable result is cached, rather than recomputed on
each OFF core or each coarse frequency proposal.

The declared union budget is **1e-3 per nominal public-calendar hour**. One
nominal hour contains 22,500 symbols. If `g_min` is the shortest public
OFF-to-OFF group gap in symbols, use `N = 1 + ceil(22500/g_min)` comparisons:
901 for complete 25-symbol groups, and the conservative 1501 for the 64-tone
schedule's terminal 15-symbol group. Each of the two spectral tails and two
raw-level tails receives `alpha = 1e-3/(4 N)`, rounded downward. Correlation
between successive comparisons does not invalidate this union bound, although
the stated marginal white/fixed-geometry law remains a prerequisite. This is
not a bound per physical wall-clock hour under clock warp or adaptive resets.

The raw-level ratios remain 0.5 and 2. For a white raw core, the identity
quadratic form has one unit eigenvalue per core sample. Its lower and upper
squared bounds use `s = 4/9` and `s = 2/9`, respectively. Binary integer
exponentiation aggregates identical coordinates without a core-sized
eigenvalue allocation. An insufficient raw core fails the combined reference
certificate; the implementation does not silently widen these raw limits.
Neither these alarms nor their budget change the original two-group quiet
S/R cutoff.

The retained pure-math appraisal independently checks equal-spectrum cases
against the F distribution and its finite incomplete-beta/binomial identity
([NIST F distribution](https://www.itl.nist.gov/div898/handbook/eda/section3/eda3665.htm),
[DLMF 8.17.5](https://dlmf.nist.gov/8.17.E5)). With `m` equal nonzero eigenvalues,
`X/Y` has law `F(m,8m)`, and the optimized squared Chernoff bound on either
side of one has the separate closed form `[q (9/(q+8))^9]^m`. Calendar,
uncertainty, common scaling, basis rotation and failed-budget controls accompany
those identities. The combined appraisal passed 323 assertions in 1.193567193
seconds, retaining the original 233 quiet-reference controls and adding 90
alarm controls. It processed no PCM. The log is
`local-evidence/fast-fsk-reference-alarm-math.txt`; executable SHA-256 is
`3bd361a2a2249c440c54a326800717360134cf3361c5f692ca7478881f22306f`.
The reviewed helper source, header and retained appraisal hashes are,
respectively,
`94266202f699c9b320aa91cd00d0e84fa12c51f6030188af1d35fbfd216cc248`,
`3177b5dd4a9f0979a084630731f4cb4fbee21d58651a6163c39ad6cd0c862381`,
and `b0bd99c5f2a7c0030cdd90db809dcaa789be3993a848196d8c2bc93267bc838d`.
The matched stationary-noise operating result is recorded below; it does not
qualify colored noise, noise-rise/resumption, weak continuation or arbitrarily
deep fades.

## Canonical receiver candidate and the first clean operating control

The native FSK receiver uses the same fixed public schedule and 2048-bit
physical intervals through both ordinary and validated Fast receiver APIs.
Tone Gray labels determine the soft bits; the final 64-tone symbol admits only
the four labels whose four fixed suffix bits are zero. All tones remain in the
physical-presence veto. Source length, successful decoding and transport EOF
do not select DSP geometry or authorize physical completion.

Two receiver defects were corrected by source review before a waveform trial.
First, retaining an acquisition timestamp without refining the actual timing
origin would have restarted the clock-error allowance without correcting
clock drift. The candidate now searches the public sync pattern and updates
the timing origin. Second, the first recurring sync initially depended on
leading OFF observations that streaming retention had already discarded.
Acquisition now measures that independent reference before releasing those
samples. The operating path rejects nonfinite input, emits zero soft bits when
the last verified anchor is older than 32 seconds, and refuses absence credit
under the same age condition.

Timing remains conditional. Trimmed-tone scores have a deterministic alignment
plateau, so the timing estimator uses full-symbol public-pattern projection
and continuous known-energy/raw-energy ranking. That rank is not a minimum
raw SNR gate. Coarse proposals are compared over a full-symbol neighborhood
before local refinement; the first above-threshold crossing is not accepted
merely because its intended tones dominate. Both carrier-offset and timing
searches include their hull endpoints. Grid coverage does not prove estimation
accuracy under noise, unequal delayed gains or diffuse variation. A measured
public-boundary timing oracle is still needed. The fixed local search hull
also does not establish reacquisition after an arbitrarily long clock-drifting
dropout: after 32 seconds DATA and quiet stay unscored until a new qualified
anchor is found.

An earlier, unexecuted quiet rule was rejected by an explicit theoretical
counterexample. Failure to detect an above-threshold tone plus raw power below
three times an OFF estimate can label continuing weak traffic absent. For a
roughly 7000-sample rank-two core, per-sample signal/noise of 0.001 gives a
wanted energy near nine noise-variance units versus a background near two.
That can miss both a sync ratio threshold of eight and a roughly 53-unit DATA
threshold while total raw power is only 1.001 times the noise level. This was
a source-level decision-rule failure found before any PCM run, not an
observed channel-test failure. Its absence license was removed.

The replacement candidate snapshots the unmodified arithmetic mean of eight
prior, fully guarded calendar OFF cores. It scores sixteen known sync symbols
over two complete contiguous groups against the matched frozen reference,
including repeated public tone indices. The current OFF observation is added
only after scoring and cannot increase its own denominator. The exact
white-noise threshold uses the actual selected real projector Gram matrices;
it is prepared after acquisition, never for every carrier proposal or from
candidate quiet data. Its one-percent tail is a fixed white-noise marker
reference, not a colored-noise CFAR statement or a physical false-completion
probability. Whole-group raw power and aggregate DATA-winner excess provide
additional vetoes. Noise/color departure interrupts the episode without
retroactively crediting the changed reference. Literal zero input has a
separate observed, age-gated absence path. No noisy closure or weak-traffic
qualification follows from these mathematical bindings alone.

The first authorized operating control used the acoustic-short four-tone
6.25-Hz-spacing mode, no configured effects, one deterministic 2048-bit
interval, and literal-zero trailing observations. Both canonical receiver APIs
returned identical finite soft bits with every payload sign correct. An
independent acquired prefix remained incomplete at transport EOF. Transmission
occupied 12,426,240 samples; 384,742 trailing samples were supplied, and the
physical completion tick was 12,810,306, after more than six seconds of actual
post-transmission observations. Each complete receiver reported a workspace
bound of 139,527,912 bytes. The 2.23814-second streamed-fixture wall measurement
includes transmitter, two complete receivers and the independent EOF prefix;
it is not an isolated receiver capacity measurement.

That result binds to receiver source
`0b1dd01ad3a0ecec42adfeb60a9923e05d42b2349e0ef293baa9dca6e5e6d76a`,
native archive
`d0d3f175c349aa267c4d3671138c3617719bc41ee3ed4ac40b131197a7aaf9f7`,
and appraisal executable
`25e529e0a26c9b8b308008ec08ab8d57e3bde956e46827361cb0a78a95feae7e`.
The original source was
`_appraisal/algorithms-fastModem/fast_fsk_modem_contract.cpp`, invoked as
`build/dev/test_fast_fsk_modem_contract --case 3 --tail=zero`.
The maintained [roundtrip regression](../../tests/test_fast_fsk_modem_contract.cpp)
now lives under `tests/`.
This raw physical-interval control does not qualify source-codec integrity,
diffuse reception, nonzero-clock/phase reception, noisy completion, sensitivity,
dropout recovery or complete-receiver CPU ceilings.

The same executable subsequently passed all seven clean catalog controls,
using `--case 0` through `--case 6`, each with `--tail=zero`. The wide 64-tone
case used the wire profile because its complete tone bank exceeds the SSB
passband. Every case preserved the 2048-bit soft-sign check, ordinary/validated
API equality, incomplete acquired-prefix EOF, and completion from actual quiet.

| Catalog index | Transmitted samples | Physical completion tick | Streamed-fixture wall, s |
|---|---:|---:|---:|
| 0: 256 tones, 6.25 Hz | 3,210,240 | 3,594,240 | 6.73 |
| 1: 64 tones, 6.25 Hz | 4,285,440 | 4,669,440 | 3.16 |
| 2: 16 tones, 6.25 Hz | 6,282,240 | 6,666,273 | 1.96 |
| 3: 4 tones, 6.25 Hz | 12,426,240 | 12,810,306 | 2.238 |
| 4: 64 tones, 62.5 Hz | 4,285,440 | 4,669,440 | 3.16 |
| 5: 16 tones, 62.5 Hz | 6,282,240 | 6,666,240 | 2.08 |
| 6: 4 tones, 62.5 Hz | 12,426,240 | 12,810,273 | 2.276 |

All use 48 kHz input in this control. Reported workspace bounds were about
198.35 MB per receiver for 256/64 tones and 139.53 MB for 16/4 tones, including
started helper stacks. These bounded clean checks neither measure an isolated
receiver CPU ceiling nor expand the effect, hardware or noisy-quiet envelope.

### Timing oracle exposed a separate budget failure

The first clean public-boundary oracle did not establish the reserved timing
accuracy. With the four-tone tight acoustic profile and no effects, a zero
prefix acquired origin zero but later moved to tick 33. With 137 leading zero
samples it first reported origin 180 and later 213, a maximum error of 76 ticks.
The third original case expected origin 7679 and reported 7740, an error of
61 ticks.
The independently reserved timing component was 31 ticks at 48 kHz. The
original appraisal accepted all three because it compared against a combined
127-tick delay/ramp/timing guard. That was an inadequate assertion: the 96-tick
physical ramp exclusion was already charged for waveform support and could not
also license estimator bias. The appraisal now checks the timing component
separately in its clean zero-delay case. The earlier seven bit/EOF/zero-quiet
roundtrips remain valid within their stated scope; they did not prove timing
accuracy.

Source inspection found a mismatched timing model: it projects the first known
ON symbol onto a rectangular sinusoidal basis even though that symbol has the
canonical 2 ms cosine amplitude ramp. Discarding part of the ramp by moving the
candidate window late can improve the old known/raw-energy rank. A proposed
repair models the actual ramp in that public timing symbol rather than
expanding its budget or changing the certified DATA/null core. This explanation
and repair are pending independent review and matched oracle reruns; those
observed origins alone do not prove the complete cause under all effects.

The implemented repair keeps the first causal comparison limited to this
model mismatch. It uses the canonical transmitter amplitude-envelope helper
and actual `Schedule::Position` flags: the first preamble and sync ON symbols
rise, the final preamble ON symbol falls before the next OFF, and the final
sync symbol continues into DATA without a falling amplitude ramp. Desired and
all competing tones receive the same envelope. No raw OFF-boundary normalizer
was added to this comparison.

For each public timing symbol the columns are
`w[n] cos(omega_j t[n])` and `w[n] sin(omega_j t[n])`. The score is the real
projection with their full Gram matrix. A one-sided ramp destroys centered
even/odd orthogonality, so omitting cosine/sine cross blocks would introduce
another mismatched model. At the correct clean alignment and exact carrier
hypothesis the transmitted ramped sinusoid belongs to this subspace, removing
the earlier incentive to discard its ramp. This is a clean-model statement,
not a noisy timing-success probability. Efficient setup reuses the rectangular
finite sum and adds exact canonical edge-weight corrections; it does not
replace the physical ramp with another approximation.

The receiver precomputes immutable rectangular, rising and falling timing
variants for the actual public symbol counts. At a nonintegral sample lattice
those are `symbol_tick(k+1)-symbol_tick(k)`, potentially either floor or ceiling
of `4 Fs/25`; the falling envelope's remaining-sample count must use that
actual count. The certified trimmed DATA and quiet banks are unchanged.

A separate source consistency repair intersects a refined acquisition cell
with the interval where both leading OFF windows have actually been observed,
and includes the intersection endpoints in its candidate lattice. Previously a
pattern could skip unavailable OFF samples and later demand them after winning.
The observed zero-prefix tracking move from zero to 33 had an available zero
candidate, so this boundary correction alone does not explain that failure.

Timing-bank admission now reserves every simultaneously live fine-carrier
plan and public shape before worker-stack admission. It uses the primitive's
owned-buffer, shared-weight and constructor upper bounds, including container
growth and allocator allowances. Shared weights are conservatively charged to
each owning bank; correctness and admission do not require the global weak
cache to retain a particular entry. Actual started helpers, the caller-inclusive
worker budget and a workspace bound are reported by the operating appraisals.
The requested budget remains twice the effective logical hardware count when
the complete reservation fits. The clean timing and operating checks, new
Gram source review, and later noisy/effect controls still determine acceptance.

The matched strict timing rerun passed all three original clean inputs with
the same 31-tick timing component. Zero-prefix origin stayed at zero. Prefix
137 first produced 120 and then 153, with maximum absolute error 17; prefix
7679 produced 7680, with maximum error one. The former 33-, 76- and 61-tick
errors are therefore resolved for these controls. Together with the
zero-prefix candidate-set check, this supports the ramp-model explanation;
it does not establish accuracy under diffuse fading, residual carrier error,
nonintegral sample rates or noise.

All three reported the full 24-worker caller-inclusive budget on this host,
with 3, 16 and 16 started helpers respectively. The smaller ready candidate
sets did not reduce the global budget. Reported workspace bounds were
27,555,649, 137,055,463 and 137,055,463 bytes. Streamed-prefix wall times were
0.090626931, 0.101361547 and 0.129503155 seconds; profile/input-response
preflight and receiver construction occurred before these timers. As with the
seven clean roundtrips, these are functional measurements, not complete-service
CPU capacity estimates.

The strict rerun used `build/dev/test_fast_fsk_timing_contract --case=0`,
`--case=1` and `--case=2`, defaulting to mode 3. Its executable SHA-256 was
`1a35fef86967c6f65370926b9bed4bf8f99d2416d57def915d1ea5758352c661`
and archive SHA-256 was
`f4ed084e3d1dae5590b0c4302dec4c3e9c03096a0b5898b42f7c57e2db1954ad`.
The subsequent exact preallocation-API follow-through changes reservation
accounting only and was not compiled into that matched diagnostic binary.
Its affected resource checks require the next consistent build.

A subsequent source check reconciled forward quiet eligibility with the
input-filter proof. The old forward guard used only D, timing error and the
2 ms ramp, while retained scoring cores also excluded the complete native
input-converter/source/fractional-delay halo. Forward eligibility now uses the
same `compatibility.guard_samples` as those cores, so a credited raw quiet range
cannot begin merely because a smaller guard omitted a declared converter tail.
This is a support-accounting correction before effect/hardware qualification;
it is not a claim that a particular noisy run exposed a false completion.
Receiver source
`0b54a53e9396484e5055e44c035e57a73372fab3444fcfd87c9c01421d8d471e`
contains both this guard and the exact preallocation-bound API follow-through,
pending the next integrated build and affected checks.

### First stationary-noise completion control failed

The first four-tone tight operating control with stationary white Gaussian
noise, standard deviation 0.0005 throughout transmission, OFF observations and
the trailing input, failed its physical-completion assertion. It used the
same fixed source and noise seed in
`build/dev/test_fast_fsk_modem_contract --case=3 --tail=noise`.
The preceding source-size, soft-sign/API-equality, acquired-prefix EOF and
continuing-transmission assertions did not fail. This is a quiet-liveness
failure, not evidence of successful noisy completion or a tested false end.

That first run used executable
`9807068c9d53005fd098353c2ee67fad38ddebd9b67768a198dc47fbe2a9db35`
and archive
`f4ed084e3d1dae5590b0c4302dec4c3e9c03096a0b5898b42f7c57e2db1954ad`.
Its temporary failure log is
`local-evidence/fast-fsk-stationary-noise-first.txt`. The earlier forward guard
was still present in this immutable diagnostic binary, so its scope remains raw
PCM rather than input-filter-tail qualification.

The next causal check retains the same waveform, noise, cutoff and decision
arithmetic and adds bounded read-only diagnostics: OFF-reference readiness and
raw/color departures, episode starts and discontinuities, raw/body/ratio vetoes,
frozen numerator/reference/cutoff, timing age, credited coverage and remaining
input support. Tail-start and each completed tail-group snapshot are printed
only if completion fails. No threshold change is justified by this lone failure.
The next source also includes the separately recorded input-tail guard and
preallocation corrections. Identical supplied PCM therefore does not imply an
identical clipped raw quiet range; that distinction must be retained when
attributing a changed result. The guarded OFF cores and frozen marker cutoff
are unchanged by those accounting corrections.

The diagnostic rerun isolated the actual failure before any quiet-ratio test.
There were three spectral-reference clears and no raw-power clears. The last
clear was at zero-based group 60: the current/prior spectral-energy ratio was
0.147029 while raw-power ratio was 1.00833. The eight-reference collection
therefore restarted near the end of transmission. After the final active group
there were only four OFF references; three complete quiet groups raised the
count to five, six and seven. No episode started, so the frozen marker cutoff
2.02803 was never evaluated. All 64 active groups had public sync and DATA
presence, with no stale-timing event. The supplied tail ended at input tick
13,117,618; the next complete public group needed tick 13,194,334.

This identifies an overaggressive reference-reset rule, not a defect in the
two-group numerator/denominator normalization. In the ideal orthogonal M4
white-noise reference, the old spectral ratio is F(8,64); its probability below
0.25 is about 0.0208933 and above four about 0.000676718. Actual trimmed
projectors and overlapping history differ from that ideal law, so these are
theoretical warning values, not measured application rates. They show why a
single low spectral observation is not automatically evidence of a changed
noise color. Clearing 32 seconds of calibration on such an event can prevent
closure within the existing tail.

The diagnostic log is
`local-evidence/fast-fsk-stationary-noise-diagnosis.txt`, using executable
`958a30274e5b4fd53071363325943f301f33df19c026c596bb1094d80b262791`
and archive
`29aa5bbc02cf8cf075e9e927c114da201cfaaa1fad9fb61a56de496cb61eceb4`.
The next candidate replaces that ad hoc spectral clear with a bounded alarm
derived from the actual selected-bank quadratic form and a declared calendar
comparison budget. The raw-level veto and the frozen physical-quiet S/R
cutoff remain separate. No alarm threshold is tuned to this seed's 0.147029.

### Clean source-codec control and declared next noise episodes

The first complete source-codec control passed both public and keyed delivery
of the three bytes `FSK`. The four-tone tight 48 kHz fixture used the canonical
modem with `SimulationChannel` set to None and noise Off, one fixed physical
interval, the appropriate checksum/authentication checks, and physical quiet
before releasing plaintext. Its independent EOF path used `finish(false)` and
released no result. Each run supplied 13,117,618 total samples, including
691,378 trailing samples. Streamed wall times were 0.448424 seconds public and
0.463902 seconds keyed, excluding preflight; these are not noisy reception or
capacity measurements. The raw physical-interval controls above remain
separate from this source-integrity coverage.

This result is retained in
`local-evidence/fast-fsk-codec-clean-first.txt`, from
`build/dev/test_fast_fsk_codec_contract`, executable
`568442c68110a1106a86ef6720f270e2b8c85e9b08419d6db8d2e61878db5adc`
and archive
`29aa5bbc02cf8cf075e9e927c114da201cfaaa1fad9fb61a56de496cb61eceb4`.
No weak, diffuse, clock/phase or noisy-completion inference follows.

The next operating source is declared, not executed:
`_appraisal/algorithms-fastModem/fast_fsk_noise_episode_contract.cpp`.
It fixes one canonical four-tone tight interval, independent seeds 461/467,
and strong first two groups, weak next two groups (eight actual seconds), then
strong resumption. Only additive-noise variance changes; it injects no
amplitude fade, delay/Doppler spread, phase drift or clock impairment. Continuing
traffic must never complete physically. Strong source positions must retain
their signs; weak positions may contain errors or erasures.

The weak level is fixed before trials at phase-averaged retained-core
`Es/N0=3.5`. With real-sample noise variance `sigma²=N0/2`, nominal core signal
energy `A² Ncore/2` gives `sigma=A sqrt(Ncore/(4*3.5))`. Strong per-sample SNR
is 100 linear. Separate white and continuous-state AR1(0.7) controls use the
same marginal variance; that normalization does not make colored wanted-bucket
SNR equal to the white value. A separate noise-rise-at-tail control preserves
the ordinary public tail and requires completion, exposing any fresh-reference
latency instead of silently adding a long tail. It is not substituted for the
stationary-white case. Source-only syntax checks passed; operating execution
and all corresponding acceptance claims remain pending.
Before execution, the fixture fixes the constant transmitter amplitude to
0.001 before admission and before calculating both noise sigmas. This preserves
the specified SNRs while providing normalized-PCM headroom; it is a constant
source scale, not an injected amplitude fade. The native control performs no
clipping and does not claim ADC/DAC or quantization qualification.

### Matched stationary-noise alarm repair passed

After 323 pure mathematical assertions and independent Astra source review of
the new alarm, the original stationary-noise case passed with the same fixed
payload, standard deviation 0.0005 throughout, noise seed and ordinary/validated
receiver APIs. The physical S/R cutoff and raw-level comparisons were unchanged.
The altered decision was the spectral-reference alarm that had cleared valid
stationary OFF history; its new bounds derive from the actual selected-bank
Gram and the declared nominal-calendar comparison budget rather than the
observed failing ratio.

The matched run transmitted 12,426,240 samples and supplied 384,742 quiet
samples; physical completion was tick 12,810,240. Both APIs returned identical
finite correct-sign evidence for the fixed 2048-bit interval and reported
33,687,407-byte workspace bounds, budget 24 and three started helpers. The
1.03612-second streamed-fixture time excludes preflight and is not a complete
receiver capacity result. The original failures above remain part of the
record; this one repaired white-noise observation is not a population error
rate or a colored/noise-change qualification.

The command was `build/dev/test_fast_fsk_modem_contract --case=3 --tail=noise`.
The log is `local-evidence/fast-fsk-stationary-noise-alarm-repair.txt`.
Executable SHA-256:
`fc7c5be59613e4df591f54907eb1875b2752419cadea32fcf9020fdad21b2f42`;
archive SHA-256:
`9a5f086df53d9939da606e7cbe68c16d103879ebb37749e2cdc3685716319c5f`.
The immutable build's hashes are retained in
`local-evidence/fast-reference-alarm-binary-hashes.txt`.

### Deep diffuse outages remain distinct from quiet

The energy-separation certificate bounds expected retained fractions. It does
not supply a nonzero lower bound on instantaneous received signal power. A
fully diffuse channel can have an arbitrarily deep finite-duration fade,
including a fade longer than the quiet-confirmation interval followed by strong
resumption. A Doppler second moment and finite differential-delay support do
not exclude that event. Noncoherent FSK avoids a phase-tracking dependency but
does not make the weak signal observable during such an outage.

Under stationary additive noise, the distribution of `noise + epsilon*signal`
approaches the noise-only distribution as epsilon approaches zero over any
fixed finite observation interval. Consequently a finite-time physical-null
rule cannot simultaneously guarantee completion on noise and exclude every
arbitrarily deep continuing fade without another channel restriction or an
additional protocol assumption. FEC failure is not permission to end, and
being below a nominal demodulation target does not make this failure harmless.
This theoretical limitation remains material to the physical-completion claim.

The predeclared noise-step controls do not qualify that different case. They
raise the independently observed OFF noise along with the ON noise, allowing
the reference-change veto to intervene. A fade with stationary noise leaves OFF
statistics unchanged. Passing a noise-rise/resumption control therefore cannot
be relabeled as robustness against arbitrary diffuse outages. Quantified
outage/sensitivity controls, applicability limits and any required protocol
decision remain separate unfinished work.

### Historical one-OFF noise episodes and the four-OFF epoch repair

Before changing framing, the declared seed-461 stationary-white,
interior-white and interior-AR1(0.7) controls passed on the one-OFF schedule.
The stationary control had all 2048 signs correct. Interior controls had all
1984 strong positions correct and respectively nine and nineteen weak-bit
errors or erasures. They did not complete during continuing or resumed traffic;
each completed from the real tail at tick 12,810,240. They reported a
142,796,199-byte workspace bound, budget 24 and sixteen started helpers.
These are raw physical-interval results, not a source-codec/FEC success claim.
Logs are `local-evidence/fast-fsk-noise-episode-stationary-white-461.txt`,
`fast-fsk-noise-episode-interior-white-461.txt` and
`fast-fsk-noise-episode-interior-colored-461.txt` in that directory.
The episode executable was
`f512c35d6e162e750962db7a59693e61dcc0979a7811bed7fd6718f65c68238a`,
archive
`9a5f086df53d9939da606e7cbe68c16d103879ebb37749e2cdc3685716319c5f`.

Source review then found a separate genuine-noise-change recovery gap. One OFF
per four-second group cannot collect eight fresh references and then score two
groups within the 32-second timing horizon when the last verified sync precedes
EOF by 2.56 seconds. Merely extending the tail does not fix expired timing.
An enlarged 48-second horizon would charge another `16*clock_fraction` at
each edge and could narrow physical compatibility. Two OFFs per 26-symbol
group reduce recovery to 29.12 seconds, but leave only 0.32 seconds of the
32-second horizon after the last sync's 2.56-second lead. The chosen repair
spends framing overhead to obtain a larger margin: four OFFs per group.

The approved new group has four OFF, eight sync and up to sixteen DATA symbols,
maximum 28 symbols or 4.48 seconds. One-interval body counts are 448, 606, 896
and 1792 symbols for 256, 64, 16 and four tones. The four-tone active source is
289.6 seconds including its 18-symbol preamble. Public maximum group size now
determines a five-group, 22.4-second silence component plus support/lookahead
and bounded clock allowance. The appraisal input limit is 360 seconds; the
180-second local CPU deadline is unchanged. Ordinary fast acoustic None
defaults do not switch to this slow FSK schedule.

At the pre-update timing origin, all four guarded OFF cores are compared with
the same eight prior cores before any sync or noise-scale update. A confirmed
change quarantines the entire group, erases its fixed DATA positions, clears
quiet history and resets `noise_power`, `noise_energy`, `noise_observations`
and the signal-relative floor. None of that burst seeds its own replacement
reference. Subsequent bursts can calibrate positive detection; their quiet
cores are appended only after the current group decision. A new quiet episode
still requires eight completed prior cores and the unchanged two-group S/R law.

For an EOF noise step following a recently verified signal, the sequence is
one quarantined group, two groups collecting eight fresh cores, then two scored
quiet groups. Completion is therefore possible after 22.4 seconds; the last
verified sync is 24.96 seconds old, within the unchanged 32-second horizon.
This timeline does not cover every compound terminal fade/noise-change event:
an already old anchor can still expire. Deep stationary-noise fading remains
subject to the preceding identifiability limitation.

Four comparisons per group change the separate reference-alarm budget to
`N=4*(1+ceil(22500/min_group_symbols))`, giving 3220 for 28-symbol groups and
5004 for the 64-tone terminal 18-symbol group. The four-tail stationary-white
nominal-hour reference budget is unchanged. Earlier 901/1501 calculations
remain historical one-OFF results. Wire identity must distinguish the schedules;
old and new PCM, event times and erasure expectations must not be described as
a matched unchanged-waveform comparison.

The updated noise fixture records actual quarantine receipts, requires zero
evidence at those mandated positions, and checks exact strong signs elsewhere.
It reports the quarantined strong-bit count separately from weak errors and
does not infer source-codec recovery from missing raw bits. Source-only syntax
checks pass; independent four-OFF review, pure checks, clean controls and noise
episodes are pending. All further one-OFF operating trials were stopped.

### Four-OFF clean controls passed

The integrated four-OFF build passed its profile, schedule and quiet-threshold
pure checks (three named checks, 1.76 seconds total), then all seven clean
canonical operating cases. Each delivered the same fixed 2048 bits through
ordinary and validated APIs, left acquired-prefix transport EOF incomplete,
and completed from actual zero-tail observations. Completion was exactly
430,080 ticks (8.96 seconds) after TX; each supplied 433,858 trailing samples.

| Catalog index | TX samples | Physical completion tick | Workspace bound per receiver, bytes |
|---|---:|---:|---:|
| 0: 256 tones, 6.25 Hz | 3,578,880 | 4,008,960 | 198,974,239 |
| 1: 64 tones, 6.25 Hz | 4,792,320 | 5,222,400 | 198,885,151 |
| 2: 16 tones, 6.25 Hz | 7,019,520 | 7,449,600 | 131,719,007 |
| 3: 4 tones, 6.25 Hz | 13,900,800 | 14,330,880 | 30,997,631 |
| 4: 64 tones, 62.5 Hz | 4,792,320 | 5,222,400 | 198,885,151 |
| 5: 16 tones, 62.5 Hz | 7,019,520 | 7,449,600 | 131,719,007 |
| 6: 4 tones, 62.5 Hz | 13,900,800 | 14,330,880 | 72,962,551 |

Every case reported caller-inclusive budget 24; started helpers were
23/23/15/3/23/15/8 respectively. The wider 64-tone case remained on wire;
the others used their preceding SSB/acoustic-short assignments. The strict
clean prefix oracle also passed all three original origins with maximum
errors 0/17/1 against 31 ticks. Thus the framing update did not revive the
earlier clean ramp-model timing failure.

Public and keyed source-codec controls again delivered the three bytes `FSK`
with checksum/authentication and physical quiet, including their incomplete
EOF negative path. Each supplied 14,995,781 total samples, including 1,094,981
tail samples. Their original default output amplitude was retained; the 0.001
noise-fixture amplitude is a different predeclared input. Streamed walls were
0.678434 and 0.691601 seconds, excluding preflight. These codec controls do not
contain noise steps, quarantined groups or diffuse effects.

The archive SHA-256 was
`32a3a603c3635f6310a6e3013aed1cd4c69b295723955215104f425bcd9f3388`.
Operating executable:
`db501e5d2ae13bc63b043e0b4d137d1f4d4b79eeb1d87aa3a15cfb360935e7e0`;
strict timing executable:
`390501d0f1f1edd62bb438fc1c93761c7587d2045d9aecb9d7762e4ba0c5b8b9`;
source-codec executable:
`902d383b631762db40312f3c1df181dcd28e3a24861169a1090388849d7df1d7`.
The receiver source was
`ab16e1c413fa4caab1e56af8b6e0a9358906cb7e952ea5f9d9163d0f730857c3`.
Commands are the existing named appraisals with cases 0–6, `--tail=zero`,
timing cases 0–2 and the default source-codec control. Logs are
`local-evidence/fast-four-off-clean-first.txt`, the six
`fast-four-off-clean-<index>.txt` files, `fast-four-off-timing-<case>.txt`,
`fast-four-off-codec-clean.txt` and `fast-four-off-binary-hashes.txt`.

Profile identity retains its actual `/fsk/v1` domain while serializing the
four-OFF count, full schedule/pattern/ramp constants and source-bootstrap
domains. Independent review confirmed that changing the count changes the
identity bytes; the literal prefix is not being relabeled as a new version.
These new-calendar results do not retroactively alter one-OFF observations or
qualify noisy epoch recovery, diffuse outages, hardware or receiver capacity.

### Noisy coded delivery exposed a tracking-uncertainty failure

Public source-codec trials at −10 dB in a 2500 Hz reference bandwidth passed
for four- and sixteen-tone wide-spacing modes at seeds 503/509. Their reported
`C/N0=23.9794 dB-Hz` and `Es/N0=16.0206 dB` are different quantities from that
−10 dB reference SNR. Those trials had no delay, Doppler, phase or clock effects.
Exact public source delivery did not establish the timing-error receipt.

A completion residue first revealed the distinction. The quiet ledger stores
the exact public group's end, not the consumed chunk's endpoint. At 48 kHz
every nominal symbol tick is `7680*k`, so a completion tick displaced by 33
modulo 7680 implies a correspondingly displaced receiver epoch. Matched native
origin diagnostics confirmed the inference:

| Public trial | First origin | Final origin | Minimum/maximum origin | First 31-tick exit | Maximum absolute error |
|---|---:|---:|---:|---:|---:|
| 16 wide, seed 503 | 0 | 33 | −33 / 33 | completed group 1 | 33 |
| 4 wide, seed 509 | 0 | −33 | −99 / 99 | completed group 1 | 99, at group 25 |

All original source/checksum, LDPC, incomplete-EOF and physical-completion
assertions executed successfully before the new independent timing assertion
failed. The first acquired epoch was correct in these cases. Repeated noisy
tracking updates, rather than acquisition, spent the absolute timing allowance
as a per-group motion budget. With zero declared clock, the local candidate
set was ordinarily −33, zero and +33 ticks relative to the last selected
origin. Repeating that choice permits accumulated displacement; clipping each
step to 31 would not resolve the underlying error. The earlier ramp repair
and clean 0/17/1 results remain valid within their scope.

The matched commands were the existing codec appraisal with
`--mode=5 --snr-2500-db=-10 --seed=503 --encrypted=public` and
`--mode=6 --snr-2500-db=-10 --seed=509 --encrypted=public`.
Logs are `local-evidence/fast-fsk-noisy-timing-16wide-503.txt` and
`local-evidence/fast-fsk-noisy-timing-4wide-509.txt`.
Diagnostic executable:
`8f824ab2bb13f36990d2436741d1cc9964dc5f184ae853bbc6c2f24bbc56216a`;
archive:
`6f031f84db6da67ef10ffff8e7a693b0597b3032eaed0a2ada33a4c9c692f05a`;
appraisal source:
`e9c6e4e1c68ca6296c210f1cd5f3f6252dd24b7f22bc240046272da62bbf7a22`.
Weaker and diffuse operating trials were held pending timing-state repair.

The 31-tick quantity arose from half-grid spacing and sample rounding, not
from a user accuracy requirement or a noisy-estimator theorem. A committed
epoch/clock anchor must carry its actual uncertainty. Presence cannot by
itself narrow that uncertainty or restart a timing clock. Zero declared clock
provides no physical reason for an acquired epoch to walk. Nonzero-clock
handling requires a feasible trajectory/uncertainty representation and public
timing evidence before contraction. A different guard could be legitimate only
with an independently stated measurement model, physical re-admission and
qualification; fitting it to the observed 33/99 or borrowing the separately
charged ramp/filter/delay exclusion is not such a derivation.

### Literature cross-check for the timing receipt

[Weinstein and Weiss (1984)](https://cris.tau.ac.il/en/publications/fundamental-limitations-in-passive-time-delay-estimationpart-ii-w/)
describe delay-estimation regimes dominated by local error, ambiguity and
prior uncertainty. Their lower-bound analysis does not turn search resolution
into an upper error guarantee. This is a primary university publication record;
only its exposed abstract was used here.

[Nanzer, Sharp and Brown (2016), author-hosted full text](https://spinlab.wpi.edu/pubs/Nanzer_ASIL_2016.pdf)
shows a relevant counterexample to simple bandwidth optimism: spectral designs
with larger mean-squared bandwidth can improve moderate/high-SNR timing while
worsening lower-SNR ambiguity. Their modified Ziv-Zakai analysis and signal
assumptions differ from this diffuse FSK receiver. The Cramer-Rao and Ziv-Zakai
quantities are lower bounds; neither is an upper confidence receipt for our
implemented tracker.

The newer [Gómez-Vilardebó et al. (2024) FSK uncertainty paper](https://doi.org/10.1109/JSAC.2024.3365881)
studies noncoherent FSK frequency uncertainty and LDPC soft metrics. Its
publisher abstract explicitly places the proposed decoding metrics in
non-fading channels; it does not qualify our diffuse timing or physical-null
path. The publisher abstract/search metadata were available, but direct full
IEEE page fetch returned HTTP 418; no unavailable derivation is being claimed.
These primary-source checks support separating synchronization uncertainty
from successful bit decoding, rather than importing a numerical reserve.

### First anchor-state repair, pending matched execution

The first repair separates a committed epoch/timing anchor from the latest
positive public-sync observation. A presence word can update signal/presence
state but cannot make its score winner a new precision guarantee. The acquired
epoch is held until a qualified trajectory receipt exists. In particular a
declared zero clock bound permits no physical timing random walk, so no local
winner updates are committed merely to follow noise.

The represented uncertainty is the initial grid/rounding component plus the
actual declared clock fraction times elapsed input time. Its clock-exposure
reference is the acquired leading-OFF epoch, including the acquisition
aperture rather than restarting at each detected word. DATA and quiet eligibility
use this uncertainty against the unchanged compatibility timing budget. The
initial acquisition accuracy is still a separate conditional assumption; this
state representation does not prove that a noisy initial winner was accurate.

There is no new numeric timing reserve in this repair. Zero-clock uncertainty
stays constant. For nonzero clock it grows because no validated public
trajectory measurement contracts it yet; once it exceeds the admitted budget,
DATA becomes erasures and physical-null decisions remain unsupported. This is
an explicit incomplete operating gate for nonzero-clock/default qualification,
not a reception regression being declared passed or a replacement weaker
decoder. The next nonzero-clock design must supply an actual trajectory/
uncertainty contract before broader effect trials or final qualification.

Source-only syntax checks passed for receiver
`d248bc2536f8ad2285dd3154632c1ac96c133fad3f85d38bdeae6252be97ee13`
and internal header
`c8c2ab31c81281ea38110ef69e70ef80419009e423588c746b648ebd267139eb`.
Independent source review and matched noisy origin reruns are pending. The
previous timing failures, codec results and unqualified hardware/fade cases
remain unchanged in the evidence record.

The matched step-one reruns passed both exact public source-codec checks and
the unchanged independent 31-tick check. Sixteen wide/seed503 and four
wide/seed509 each reported first, final, minimum and maximum origin zero, with
no budget exit. Completion ticks became 7,449,600 and 14,330,880 respectively.
Their preceding failures remain above; holding the physically fixed epoch
resolved the measured tracking walk without adding a numerical reserve.

Logs are `local-evidence/fast-fsk-noisy-timing-anchor-16wide-503.txt` and
`local-evidence/fast-fsk-noisy-timing-anchor-4wide-509.txt`.
The matched source-codec executable SHA-256 was
`d56ca44555e107cda2f9dde619036929065287708e45f1481b71030ec9abda47`;
archive SHA-256 was
`b7e8851bde4854c2bf786f53a79eb51f2a4378f2fb39595878556e5a044ab93e`.
The complete checkpoint is in
`local-evidence/fast-timing-anchor-gui-hashes.txt`. This is a zero-clock,
zero-spread noisy tracking correction, not a general initial-acquisition
accuracy result or a nonzero-clock/default operating qualification.

### Pure timing-reserve geometry screen

This is the historical 1 Hz/2 ms, sixteen-wide/global-support calculation;
the [v2 reconciliation](fast-fsk-timing-model-bound.md#v2-default-and-historical-appraisal-reconciliation)
preserves it separately from the later 10 Hz/3 ms four-wide/public-44.1-kHz default.

A separate theoretical screen evaluated all seven held catalog modes plus
the SSB20 default at baseline, 5 ms and 10 ms non-clock timing components.
It ran 179 assertions in 22.538996558 seconds and generated no PCM. Assertions
include expected rejections; they do not mean every wider reserve was admitted.
The screen reused the canonical compatibility calculation through an explicitly
labeled delay proxy to change the guard while holding physical channel inputs
separate. It exported no operating receipt and did not change production
timing constants.

For the held SSB20 sixteen-wide profile, all three geometries remained admitted:

| Non-clock component | Core samples | Correct fraction lower bound | Competing fraction upper bound |
|---|---:|---:|---:|
| Baseline 0.625 ms | 5504 | 0.946721 | 0.005281 |
| 5 ms | 5084 | 0.949868 | 0.008824 |
| 10 ms | 4604 | 0.952499 | 0.002100 |

These components replace the baseline 0.625 ms; they are not additional 5/10
ms increments. The unchanged clock/sample contribution gives total SSB timing
budgets about 3.846, 8.221 and 13.221 ms respectively in this proxy calculation.
Changing core length changes finite-window interference non-monotonically;
a larger retained fraction is not evidence of better sensitivity after losing
samples. At clean48k, tight 256/64/16 modes failed the 3:1 competitor requirement
with either larger component. Tight four-tone admitted 5 ms and rejected 10 ms;
the three wider-spaced modes admitted both. This is a real usability tradeoff,
not permission to apply one reserve blindly to the catalog.

The retained checkpoint is
`local-evidence/fast-fsk-timing-reserve-screen.txt`; its header explicitly says
`PCM_calls=0`, `noisy_timing_qualification=0` and `operating_receipt_export=0`.
Neither candidate reserve is a proved estimation-error maximum. A nonzero-clock
trajectory/evidence contract, its independently charged uncertainty and the
affected whole-receiver controls remain outstanding.

The complete 24-row mathematical output and calculation provenance are also
retained as research in
`_appraisal/algorithms-fastModem/fast_fsk_timing_reserve.txt`, SHA-256
`0681492ebbbb8047a6698bf1df7455a30ff2a913df80979d5d5319a8deca36c8`.
Seventeen rows admitted: 8/8 at baseline, 5/8 at 5 ms and 4/8 at 10 ms.
For the seven rejected geometries, ideal competitor separation failed before
input-filter evaluation; their printed default filter fields are not evaluated
response measurements. The optional 48001 Hz screen was not run.

The later prospective OFF-timing screen has an explicit three-argument
`fsk_compatibility(profile, assumptions, timing_base_seconds)` overload.
The receipt records that base; finite values from zero inclusive to T/2
exclusive are allowed for this mathematical calculation. The existing
two-argument operating policy still delegates T/256. The exact base is part
of the receipt-cache key and feeds `base+32*clock_fraction+1/Fs` before the
same floor-specific guard, moment proof and filter/phase coupling. No delay
proxy or duplicated certificate is needed. Independent source review and
syntax checks passed. The root-run explicit 10 ms/20 ms physical calculation
then passed all four held-mode cases at RF0/30 MHz:

| RF shift | Base reserve | Mean R lower | Competing C upper | J / rank | Core seconds |
| --- | --- | --- | --- | --- | --- |
| 0 | 10 ms | .770083 | .153669 | 2 / 10 | .116542 |
| 30 MHz | 10 ms | .769133 | .153778 | 2 / 10 | .116542 |
| 0 | 20 ms | .762143 | .0984999 | 1 / 6 | .0965417 |
| 30 MHz | 20 ms | .761712 | .0985439 | 1 / 6 | .0965417 |

Every case used the held four-tone/62.5-Hz-spaced profile, physical B=10 Hz /
D=3 ms and normal oscillator declarations, selected capture floor 44,100 Hz
and independently public playback floor 44,100 Hz. A different core can
select a different minimum certified bucket; these are complete receipts,
not evidence that increasing timing reserve monotonically improves a fixed
detector. Output is `local-evidence/fast-fsk-timing-base-overrides.txt`, with
provenance in `local-evidence/fast-fsk-timing-base-integration-hashes.txt`.
Compatibility source SHA-256 was
`5e215789bf9b0abd91010be4187b396066e1e5eff06d6ee6e2ae4c1668689c8b`,
appraisal
`7fe52e314d2b15265359da33fba68e1e2b21da7097a75485abe6312a4ababeb6`,
archive
`774faf3c696dcac1d4eb7ff394146a4c160fb9a75adb28edc0a30f3faf8a9db6`
and calculator executable
`ad721d98c60268a4314d08f2e7f25a12958dae91bc4df8cc2109faac42bf4746`.

The two-argument policy is unchanged at this checkpoint. A separate timing
argument, the actual production Auto20 screen with any newly selected
core/rank/floor, and affected receiver checks remain required before policy
adoption or PCM. A held-mode mean-energy pass alone supplies none of those
additional qualifications.

The following source revision implements the shared ordered policy after
those explicit physical calculations. The two-argument helper tries
`{20 ms,10 ms,5 ms,T/256}` and returns the first physically admitted receipt
intact. If every candidate fails, it returns the explicit T/256 rejection.
It never changes the manual waveform or weakens R≥.75, R≥3C or the Auto SNR
screen. The three-argument calculation remains available for pinned
theoretical references. Auto selection, shared waveform/receiver preflight,
the native FSK receiver and qualified audio-rate discovery already consume
this same two-argument helper, so no separate receiver-side receipt mutation
is needed. Auto's existing noise/reference calculation recomputes from the
selected core, bucket rank, energy and hardware floor.

Independent source review cleared compatibility SHA-256
`6f2f888a81781198bf2772a0228301b98d8e1bfc6257705afbcfb3dc67f3d257`,
header `9ef6658b2162ddc24df0f04df9d6b8cbbd04bde72bf4f357ca8c4174b5808b49`
and appraisal `ae9b670387080110a4a985f8e7534a511c2063f55acf36dba5fdc25b5275d8ad`.
The policy checks include ordered selection, cache separation, a dense tight
waveform needing a smaller reserve, and rejection when every base fails.
Higher-rank primitive controls and the historical delay-proxy calculation
are explicitly pinned to T/256. Review also found a stale T/256 allowance in
the public transmit-tail bound; the receiver owner is updating it to the
largest public policy base. Integrated policy tests, actual Auto20 under this
new selection and the affected ON/OFF receiver gates remain pending here.
Prior −10 dB None delivery is a required useful-behavior check; a permanent
unscored state is not an acceptable substitute for that functionality.

### Fresh off-grid noisy acquisition invalidated the initial receipt

The fixed-epoch repair did not establish initial acquisition accuracy. A fresh
sixteen-wide prefix control at −10 dB/2500 Hz, prefix 137 and seed 521 acquired
origin 480 and held it. Its error was 343 samples (about 7.146 ms), while native
propagated uncertainty and the independent component both reported 31 samples
(about 0.646 ms). This is an acquisition failure distinct from the repaired
tracking walk. The paired fresh four-wide control, prefix 7679/seed523, acquired
7680 and passed with one-sample error. Both were zero-clock, zero-spread
prefix-only controls; neither supplies a full source-codec result.

Logs are `local-evidence/fast-fsk-noisy-prefix-16wide-521.txt` and
`local-evidence/fast-fsk-noisy-prefix-4wide-523.txt`. Receiver source
`d248bc2536f8ad2285dd3154632c1ac96c133fad3f85d38bdeae6252be97ee13`
and the archive checkpoint above are known, but the original prefix executable
hash was not captured before relinking. That binary-provenance gap must not be
filled from a later executable or inferred from matching results.

Before changing the estimator or a reserve, the next authorized discriminator
retains the accepted proposal's already-computed fine-cell scores for its
selected carrier hypothesis. At most nineteen rows report origins, train/check
wanted/raw scores and availability/presence, together with coarse proposal,
cell endpoints and selected origin. It adds no rescoring or ranking change.
This determines whether the nearby 120/180 candidates were actually evaluated
and whether the late result reflects cell coverage or noisy score ambiguity.
It does not manufacture a 10 ms confidence guarantee from the observed 343.
Further weaker and diffuse operating trials remain held.

#### The matched fine-cell trace exposed incomplete coverage

The existing-value diagnostic reproduced the same 343-sample failure with
coarse origin 960, fine cell `[480,1440]`, selected origin 480 and common CFO
zero. All seventeen train/check candidates were available and passed the
unchanged positive-presence checks. Their scores fell toward the right of this
cell; the nearest grid point to the true prefix, 120, was never evaluated.
Acquisition had ranked an already observed symbol-wide neighborhood by its
FFT proposal score, then committed the first passing local fine cell. A
passing cell did not establish that its local winner beat neighboring cells.
This is a demonstrated coverage defect; this run does not establish the error
of a globally searched noisy timing estimator.

The matched log is
`local-evidence/fast-fsk-acquisition-candidate-521.txt`, with provenance in
`local-evidence/fast-fsk-acquisition-covariance-hashes.txt`. Its executable was
`7959822c0f8049cd943a7d3797991062e309cf81e38a17464d22f330a18edff3`,
archive `6ca8e4824dffa883486530bfe2ced72518d9b2d3e7656ffe73ac0b69f3f6eb0f`,
receiver source
`450bc75d12bd07eed37a258cb8fba8fd64db841367d78220896524881bb1f74a`,
header `6229da0fa121dd3c07b4325c12e593403bc5fd6cf78e8e960af90f3c49c7d363`,
and timing appraisal
`1733a8375184528e8c69b0a95de1003b1a1db36b68d0833ec860d0c403003851`.
These hashes describe the diagnostic repeat, not the original unhashed
prefix executable.

The bounded repair evaluates the exact discrete union of fine timing/CFO
pairs from that same observed coarse neighborhood, deduplicates overlaps and
commits only its globally best verified fine point. It preserves per-cell
CFO endpoints, the quarter-hertz interior grid, timing endpoints, train/check
gates and the existing score. It streams one immutable CFO plan alongside the
current winning plan; construction, result scratch and started worker stacks
remain charged. Sorted CFO/origin traversal makes ties deterministic. The
retained diagnostic has union/coarse bounds and counts plus at most nineteen
local rows around the selected winner. Independent review and the matched
operating check are required before accepting this repair. No confidence
interval, timing reserve or nonzero-clock qualification follows from coverage
alone.

Independent source review cleared the exact pair union and ownership before
the matched rerun. The same sixteen-wide/prefix137/seed521/−10 dB input then
selected origin 120: first/final error −17 samples, maximum absolute error 17,
within the unchanged 31-sample assertion. Observed acquisition/input lengths
were unchanged at 236426/368777 samples. Two different boundary controls using
the same executable also passed: clean sixteen-wide/prefix0 stayed at zero,
and noisy four-wide/prefix7679/seed523 selected 7680, error one sample. This
confirms the demonstrated missing-cell cause without claiming universal
31-sample acquisition accuracy.

The three short streaming measurements were approximately 0.394, 0.195 and
0.223 seconds. Each used budget24 with23 started helpers; reported peak
workspace was 196212846, 196210254 and 195717846 bytes respectively. These are
bounded prefix checks, not complete-receiver capacity qualification. Logs are
`local-evidence/fast-fsk-union-timing-521.txt`,
`local-evidence/fast-fsk-union-timing-clean0.txt` and
`local-evidence/fast-fsk-union-timing-523.txt`. The pre-execution hash checkpoint
`local-evidence/fast-fsk-union-timing-hashes.txt` records receiver source
`f25cc493430a9866da0394d4adb4f0cb28bcd9d623c30a89e6ed5e47a7cdd744`,
header `64755c2581de0729eab4655e0934ddb1fbc6d938ac3414b7765d6f4720426659`,
appraisal `0c8948cfba1af19c453c6015ed0b56d1e86a9e75963993a063d0649877aea936`,
archive `d5e5aca75ccf9fdf4856c62387cf7d5f00703721b0f5a3a8139f7ec39fbd74b4`
and executable
`e7c65af027d2495a6107af72608579e0aed76256183cf7b499bd84d5be0d221a`.
The initial timing receipt, its model/grid errors and nonzero-clock interval
updates remain separate outstanding work.

### Timing interval design: reference law and unresolved model allowance

The next design uses a common real observation vector for every timing/CFO
hypothesis, with unnormalized wanted-tone projection energy. A candidate's
known-word columns are zero outside their public support. The common right
boundary precedes the earliest possible DATA influence, including declared
native/channel support. Only the last sync symbol needs clipping; its exact
finite real Gram must be recomputed, retaining the same rank and canonical
ramp weights. A single known-tone partial projector is sufficient; there is
no need to construct all M tone projectors for each clipped length. This
preserves the current four-OFF calendar.

For the exact white reference, let equal-rank real orthogonal projectors be
P and Q, let y=s+n with Ps=s and n distributed as N(0,sigma² I), and put
D=Q−P. Principal-angle blocks of D have eigenvalues ±u, where 0≤u≤1. In the
P-aligned block, a signal coefficient a normalized by sigma contributes

`−t*a²*u²*(1−2t)/(1−4*t²*u²)`

to the dimensionless noncentral log moment-generating function. It is
nonpositive for 0<t<1/2. Consequently a rank-r bound is

`log E exp(t*y' D y/sigma²) <= −(r/2)*log(1−4*t²)`.

A conservative score-gap allowance is
`sigma_upper² * (2*sqrt(2*r*h)+2*h)`, with h including the finite alternative
family and the predeclared decision/error budget. This argument retains the
unknown signal mean; a central-noise calculation alone would not establish
it. Public projector overlaps can tighten the quadratic term through
`v=trace(D²)`, but the signal-independent noncentral argument still restricts
t to at most1/2. Substituting a smaller operator norm into the linear term and
then optimizing beyond that range is not justified.

[Hsu, Kakade and Zhang (2012)](https://www.cs.columbia.edu/~djhsu/papers/quadratic-ecp.pdf)
provide primary Gaussian/subgaussian quadratic-form bounds with explicit
mean and moment-generating-function assumptions. Their main theorem concerns
positive semidefinite forms; it is not a direct theorem for this indefinite
projector difference. The principal-angle argument above is a separate
derivation requiring independent review. Neither second moments alone nor a
colored-noise label establish the required vector moment-generating-function
bound.

Continuous timing/CFO cells and physical model errors must be charged
separately. A checked observation-only bound on the variation of `y' P y`
over a grid cell can cover an unsampled continuous parameter without
postulating an unknown signal amplitude. Alternatively, if an independent
model receipt supplies `||e||<=E`, the observed score-gap perturbation is at
most `2*E*(sqrt(y'Qy)+sqrt(y'Py))+E²`. The mean bucket-retention certificate
does not by itself supply such a realization-level E. A diffuse signal with
within-symbol variation, native filtering, phase noise or an unmodeled grid
offset therefore cannot inherit the exact white-reference interval without
an additional allowance. Its usefulness at the actual SSB20 default is a
required mathematical discriminator, not an established result.

For clock propagation, an interval at the latest qualified public reference
can grow by the declared relative clock bound times elapsed public time and
then intersect a fresh qualified timing interval. This O(1) state permits
bounded variable clock error; fitting one constant clock rate would add an
assumption. A positive word alone cannot narrow the interval. A timing update
interrupts quiet, and DATA/absence are unsupported whenever the propagated
hull exceeds the independently charged core. This is the proposed contract,
not an implemented or qualified timing interval. Initial coverage,
continuous-grid bounds, noise-scale uncertainty and diffuse model allowance
remain explicit dependencies.

#### Common-word geometry corrections before implementation acceptance

The first proposal to shorten a sync word to an equally observable prefix was
insufficient. An omitted later known ON symbol can remain inside another
hypothesis's projection support. Equal rank then does not establish that the
true mean lies in its modeled subspace. Moving the common boundary before the
earliest omitted ON does not cure an origin hull wider than one symbol: the
last retained symbol can still disappear for the latest hypothesis. The
initial sixteen-symbol preamble is already bracketed by OFF periods and can
be scored separately. The first recurring implementation consequently keeps
all eight supplied sync symbols and returns an unqualified result if any
candidate lacks the required retained, conditioned rank. A broad interval is
not discarded as modulation impossibility.

Cell bounds also have asymmetric roles. A lower bound on a representative
point's score and an upper bound on every continuous score in that cell are
sufficient: for the true parameter's cell, the latter exceeds its true
projection energy, while the largest representative lower bound cannot
exceed the largest searched representative energy. The finite comparison law
therefore applies without asserting a uniform lower score throughout a
cell. All possible representatives, including adaptively selected searches,
must still be included in the declared family budget.

An OFF window chosen after seeing acquisition data is not automatically an
independent variance estimate. A simultaneous Gaussian event over every
contiguous integer interval in a predetermined raw block avoids this
selection assumption. With at most N samples and H≤(N+1)² intervals, use
`h=log(H/alpha_scale)` and
`sigma_upper²=energy_upper/(n−2*sqrt(n*h))` when the denominator is positive.
It covers repeated adaptive queries within that same block without another
decision multiplier. Separate blocks need their own error accounting. The
proposed block of at most33Fs covers a fixed32-second calendar block plus a
bounded contiguous OFF lookback; this remains an IID Gaussian reference,
not a colored-noise theorem.

### Physical OFF constraints avoid the diffuse ON-model dependency

The bounded constant-gain timing model is not the only source of timing
information. Each existing four-symbol OFF burst is bracketed by known ON
traffic and lasts0.64 seconds. After maximum differential-delay and native
filter support, it predicts noise regardless of the ON signal's phase,
Doppler spectrum or diffuse gain realization. A candidate offset is rejected
only when one of its guaranteed OFF subwindows has excess raw energy. Every
surviving cell contributes to the same timing interval; a faded boundary
leaves a wider interval rather than manufacturing precise timing.

The OFF trim must use physical support plus cell/local-clock allowance. It
must not include the DATA timing reserve U: doing that creates a circular
ambiguity floor of at least U plus physical support. The canonical amplitude
ramps lie inside adjacent ON symbols and add no support beyond an OFF
boundary. DATA retains its separately admitted ramp/timing guard. A10ms or
20ms DATA reserve consequently needs its own finite-window compatibility
calculation before any waveform trial; the previous31-tick component is not
a required consequence of6.25-baud FSK.

For the IID Gaussian reference, an OFF energy upper threshold is
`sigma_upper²*(n+2*sqrt(n*h)+2*h)`. Simultaneous calibration/test events use
their separate probability budgets over fixed contiguous-window families.
Raw-energy prefix bounds make all candidate/edge-window queries linear in
the input plus the number of cells. Correlated Gaussian capture needs
covariance trace, squared-trace and operator bounds; substituting n as if
samples were independent does not establish that case.

These constraints never credit physical quiet. The existing whole-episode
known-ON/body vetoes, frozen eight-OFF reference, observed coverage and quiet
ledger remain required. An unchanged predicted interval merely re-expressed
at a later reference must not restart that ledger. Current-gap samples
realigned after timing selection cannot silently become independently
calibrated quiet references.

OFF energy alone also has a weak-SNR limitation. The earlier−10dB/2500Hz
controls had approximately1% signal/noise power per raw sample, despite
useful noncoherent processing gain and successful source decoding. A finite
noise-scale upper bound can be much less precise than that raw power
contrast. The canonical interval should therefore fuse physical OFF
constraints with ON constraints only when the latter's model is qualified;
it should not replace a known useful weak-None path with an energy-only wall.
[Tandra and Sahai's noise-calibration analysis](https://people.eecs.berkeley.edu/~sahai/Papers/DelayCoherenceDySpAN08.pdf)
explains why fading, noise color and calibration assumptions affect sensing
robustness. Their
[macroscale-feature construction](https://people.eecs.berkeley.edu/~sahai/Papers/Allerton08Rahul.pdf)
uses additional statistical structure; it does not directly certify our
fixed OFF calendar under arbitrary noise histories. These are supporting
design lessons, not performance results for this receiver.

#### Bounded OFF forecast and canonical interval checkpoint

The retained pure calculation
[`fast_fsk_off_timing_bound.txt`](../../_appraisal/algorithms-fastModem/fast_fsk_off_timing_bound.txt)
passed 457 assertions; its output SHA-256 is
`3dde6420dded060f4c93baf8e6fa76f14d4e6669c0023f007429b8e9d320b5b1`.
The calculation source is
`6ee5c71ebf8791658122c312bcd3fe7982cbb3e6130b8da21abbe391e458441a`.
This is an observability forecast, not received-waveform evidence. In the
held B10 Hz/D3 ms geometry, a 10 ms center displacement exposes no fully
settled ON samples in the tested wrong-OFF windows. A 20 ms displacement
exposes 232/238 samples at the two signed edges. At the declared
20 dB/2400 Hz reference, the IID mean noncentralities 2320/2380 exceed the
forecast requirements 689 for a 10 ms edge window and 1431 for a 40 ms
window. The explicit AR(1), rho=.8 reference also passes that fixed-signal
forecast. The whole-gap comparison and the weak −10 dB counterfactual do
not. These results neither certify a diffuse realization's boundary energy
nor the covariance of a real capture converter.

Separate native compatibility calculations admit the held M4-wide profile
at both RF0 and 30 MHz with independently charged 10/20 ms DATA reserves.
At 20 ms, the selected J1/rank6 core lasts .0965417 s and has
R=.762143/.761712 and C=.09850/.09854 at the two RF choices. At 10 ms it
selects J2/rank10 and a .1165417 s core. These are physical mean-energy
admissions only. They do not select a production reserve, requalify the
Auto20 noise screen, or establish timing accuracy.

The canonical receiver now has one interval `{lo,hi,reference_tick}` rather
than a point winner with a renewed fixed allowance. Its bounds propagate
with the declared variable-clock Lipschitz envelope, intersect all surviving
OFF/qualified-ON cells, and remain broad when evidence is ambiguous.
Conflicting observations preserve a conservative hull and make DATA/null
decisions unsupported. Merely changing the interval's reference time does
not restart an unchanged quiet run. The OFF implementation uses checked raw
energy prefixes and 10/40 ms edge windows plus a whole-gap veto, with fixed
global 32 s blocks extended by 1 s for contiguous-window reference events.
Its physical OFF guard excludes the DATA reserve and the inside-ON ramps.

Fixed DATA positions wait in one bounded ordered queue, up to 32 public
seconds/twelve groups. When later timing supports a historical group, the
same DATA scorer replays its retained samples using that group's own four
guarded OFF cores at the recovered pose. Both group endpoints must fit the
propagated timing envelope; a later reference cannot understate backward
clock uncertainty. Expired unsupported positions become explicit erasures.
Neither replay, the OFF constraints nor transport EOF credits quiet.

This source checkpoint is not a functional receiver qualification. The
general OFF reference currently requires raw IID Gaussian noise; actual
converted/colored capture needs covariance trace/operator receipts. The
ON comparison remains a separately conditional exact logical-AWGN model;
zero spread declarations do not establish a whole-word analog/converter
residual. The provisional fused timing allocations total .0125 per covered
32 s block and differ from the physical quiet alarm's conditional
1e−3/nominal-hour allocation. Neither number alone is a whole-receiver
false-completion bound. The prior clean/−10 dB successes remain source-bound
evidence and must be checked against this new interval/replay checkpoint.

Source review then corrected two integration details. Recurring ON geometry
is frozen from the interval predicted before the current OFF samples: the
origin family and clipped last-symbol endpoint must not change adaptively
without charging that larger operator family. Its result intersects the OFF
constraint afterward. Streaming retention also keeps the full earliest
predicted current-group support. Unavailable local history advances fixed
DATA erasures and never credits quiet; a hard `42*Fs+full_count` sample
ceiling prevents indefinite vector growth. Per-invocation word scratch is
reserved even when immutable geometry is reused, with the same charge after
the helper barrier/catch to cover lazy-started stacks and failed results.
These corrections are source-only at receiver SHA-256
`fa5eb3bb64453ae51d45d74d851041d1e505b26676499f771d95921cff7036bb`.

The canonical compatibility owner subsequently implemented an ordered
20/10/5 ms then T/256 reserve policy, taking the first physically admitted
receipt and leaving explicit three-argument calculations unchanged. This
keeps policy and selected core/J/rank/input floor in the same native receipt.
It does not establish noisy timing or sensitivity. The actual Auto20 screen,
new helper regressions and former useful −10 dB controls remain necessary
before received-waveform claims attach to that policy.

The final review checkpoint also skips redundant recurring ON timing in
acquisition group0, whose OFF burst was already observed during acquisition;
the separately bracketed full preamble constraint remains. Later groups pin
their pre-OFF operator geometry across retries. Positive-noise reseeding now
requires the interval to become actually usable at that group's endpoint,
and the public tail allowance uses the largest shared reserve candidate.
These source-only corrections bind receiver
`a158afff966e8dfb3e2893895a5f198d53e3ddda7d4392f482b63e337f50e865`.

The consistent native pure checks subsequently passed 474 known-word
assertions and 1,325 energy-prefix assertions. The latter binds header
`276ecfd32f8434df7c90a7c333e9afa3e3b29d84d99e80a93433694b1af30d41`
and checks all subintervals against exact dyadic-square oracles, float
extremes/subnormals, cancelled reuse, rounding-mode rejection and prefix
cancellation. The word check covers numerical point/cell enclosures and
finite Gram consistency; it supplies no ON channel-model receipt. Root
retained the energy build provenance in
`local-evidence/fast-energy-audio-hashes.txt` and its execution output in
`local-evidence/fast-energy-windows-audio-check.txt`.

The ordered policy's held SSB Auto20/B10/D3 setting still fails the unchanged
conservative noise screen, which requests 20.5 dB. Physical admission does
not override that screen, and no waveform trial of this rejected default is
licensed by the pure passes. A clean manually configured 4-wide logical-input
control is a separate admitted mechanics test, not a substitute for resolving
the default or qualifying diffuse communication.

That integrated clean control subsequently passed at receiver `a158afff…`:
`build/dev/test_fast_fsk_modem_contract --case=6`, 4-wide/6.25 baud,
acoustic-short, identity logical input and zero declared effects. Both sink
APIs recovered all 2,048 bits; TX used 13,900,800 samples, observed quiet 433,858,
and completion tick 14,330,880. Reported peak workspace was 138,023,191 bytes
per receiver and measured streaming wall 3.69609 s. The command's log is
`local-evidence/fast-fsk-interval-clean6.txt`. It reported worker budget 1 and
zero helpers, so this result does not qualify the intended full-worker
capacity. The current guaranteed word bound charges a full shared-weight
allocation for every clipped cached projector; explicit owner-scoped sharing
is a concrete way to avoid relying on a weak global cache when investigating
that admission cost. No resource-default change is inferred from the pass.

Explicit owner-scoped immutable weight sharing subsequently restored the
clean 4-wide control's full budget: 24 workers/23 helpers through both APIs,
354,723,055 reported bytes, unchanged TX/quiet/completion ticks and all 2,048
bits recovered. The log is `local-evidence/fast-fsk-word-owner-clean6.txt`;
hashes are `local-evidence/fast-gaussian-word-ownership-hashes.txt`. Its single
3.41049 s streaming measurement is not a paired speedup or capacity claim.

The earlier interval source also passed two public source-codec controls at
−10 dB/2500 Hz with zero spread, phase and clock effects: 4-wide seed 503 and
16-wide seed 509. Each recovered the exact three-byte source with one LDPC
frame, zero failed frames/erasures and actual quiet completion. Their held
epochs 646/607 ticks fit the independently admitted current 961-tick reserve;
they do not reestablish the old 31-tick component. Logs are
`local-evidence/fast-fsk-interval-coded-4wide-minus10-503.txt` and
`local-evidence/fast-fsk-interval-coded-16wide-minus10-509.txt`, with source and
binary bindings in `local-evidence/fast-boundary-scalar-hashes.txt`. Checking
that every published timing interval contains known zero-effect truth is a
separate read-only fixture extension, since a point within the reserve alone
does not establish the interval's claimed coverage.

### Native input rate and known converter noise

The fixed nominal capture recipe does not make a nonidentity application
resampler's output IID. A bounded converter-only extension could derive
covariance lag envelopes from the actual phase-table taps: each blended tap
is piecewise affine, so an overlapping-row covariance is piecewise quadratic
in phase. Uniform bounds `c0_min`, `c0_max` and `c_l>=|C(i,i+l)|` would give
`mu_low=n*c0_min`, `mu_high=n*c0_max`,
`v_high=n*(c0_max²+2*sum(c_l²))`, and
`b_high=c0_max+2*sum(c_l)` for a fully supported interval. These replace the
IID n in Gaussian lower/upper energy bounds, with the same fixed-window
family bookkeeping. Actual-format bounds are preferable to mixing variance
minima and operator maxima from unrelated possible device formats.

That OFF-only repair is insufficient for the whole receiver. Colored noise
also changes the ON projector comparison and the exact quiet/reference-alarm
laws. Source review therefore favored removing the avoidable application
capture converter for FSK. A named native operating capture mode supplies
provider-rate selected mono PCM to the same canonical receiver; the existing
read-only CaptureMonitor is not an operating sink. Format-dependent receiver,
queue and telemetry preparation must finish before provider input starts,
with cancellation/error wakeups and explicit gap handling.

The peer `/fsk/v2` profile includes its nominal TX sample rate. The new local
`NativeReceiverInput` descriptor consequently leaves that profile and codec
identity immutable, while a separate receive geometry chooses the actual
delivered input rate. Remote TX/source filtering and rounding retain wire Fs
and the public44.1 kHz floor; the local raw receive route contributes no
application-resampler response or support. Quiet, retention, observations and
DATA sample ticks use the working rate, with checked conversions only at
explicit nominal TX/accounting endpoints. A delivered format rate is not an
independent measurement of the ADC crystal, and bypassing this converter
does not prove whiteness of OS/browser/driver or ambient noise.

The receiver/API source checkpoint
`f241954eeebe4a03670f9c4105e817a571d806a75c2244f5347f252174bf301d`
uses a shared preallocation format/physical preflight, the same detector and
interval/replay/quiet state, and an actual-input-rate accessor. It withholds
exact ON-template timing authority for native input: restoring the raw noise
reference is not a whole-word remote playback/analog response receipt. The
prospective metadata-only test covers wire48/input48,44.1,96 kHz, unchanged
peer identity, empty EOF, invalid/stale provenance and pre-cancelled setup.
At this checkpoint it has syntax coverage only; raw transport, source
communication, hardware sensitivity and capacity remain separate gates.

#### Explicit ON reference-model assumption

The later canonical API separates transport from the ON signal-model premise
with `ReceiverInputModel`. Its default is `unknown`, including ordinary public
PCM, WAV files and explicit native capture at a matching rate. Unknown input
uses the same receiver and physical OFF timing constraints, but cannot invoke
the zero-model-gap ON word comparison. Avoiding the application converter is
not evidence about remote playback, analog response or driver processing.

Controlled synthetic assemblies may explicitly select
`ideal_unfiltered_fsk_awgn_reference`. The facade rejects that selection with
native capture, a non-FSK waveform, an invalid enum, or nonzero declared
spread, clock, phase or oscillator effects. Session's canonical simulation
assembly additionally checks actual effects and extra processing before opting
in. Diagnostics record the selection as a **reference-model assumption**.
It is not an opaque source-authenticity receipt and does not prove that the
stored float waveform plus rounded Gaussian samples exactly satisfies the
ideal subspace/noise law. A verified numerical model allowance would still
need to cover those discrepancies and their signal/noise cross terms.

The receiver checkpoint is public header
`4f281b12e0cd7a349c8d2dd9c816d48ff9379a5a5e001ba53507653788c6c8eb`,
facade
`f4d34ee7f2d660a294e4c45b3696b02c7021c056fab1a11199fb6ee8cb338433`,
and FSK receiver
`ffe4293f6bbd13799c1deb9f2fddd8ce201194e9ff3c1e138f619874281706de`
with header
`76ce218767b4c5916759d1c58770fb2976566984800b14433bbaf31c2cf7b22c`.
Syntax checks and independent source review passed. The metadata appraisal
`e23334062d8fd040e565a637782e8a71c3e5332eb0aab05cf9dfa8965d2c2715`
adds explicit assumption/default/rejection controls; operating appraisal
`2831748e2d682571abac795340c58571759fd64c684dba38c08757b105a23080`
labels its controlled clean generation accordingly. These new checkpoints
initially awaited root-owned execution. The subsequent consistent model build
passed the metadata contract's 43 assertions with no PCM; the existing Session
regression also passed after the independently diagnosed cancellation/EOF race
repair. Outputs are in `local-evidence/fast-model-integration-check.txt` and
`fast-model-integration-details.txt`, with binary/source bindings in
`fast-model-integration-hashes.txt`. These metadata and application-lifecycle
checks do not establish FSK communication. Earlier clean/weak reference
successes are retained with their original sources; they do not establish
unknown-recording behavior.

The unknown-input route also removes the optional ON word construction from
its admitted scratch requirement because that branch is immutable and never
invoked. This does not remove acquisition, DATA, quiet, input history or started
helper-stack charges, and it does not reduce the global `W=2*H` budget.

#### Catalog support alarm resolved by the current raw-geometry calculation

A source-level concern initially carried forward the historical converted
geometry's small timing reserves: would the unknown-input OFF-only route
retain a support-sized plateau wider than its admitted DATA timing budget?
The plateau argument is valid for its stated subcase, but the anticipated
catalog obstruction was **not** valid for the current raw/reference receipts.
The separate 21-row calculation uses the actual shared policy rather than
reusing the old converted results.

For an interior, exactly unfiltered zero-effect OFF gap, let `g` be the current
integer physical OFF trim. Every candidate integer origin within`±(g−1)` has
its entire half-sample-cell probe inside true OFF. Its short-edge and whole-gap
energies cannot reject that cell. With a broad enough prior, the retained hull
therefore has radius at least`g−.5` ticks; repeated identical zero-clock gaps
cannot remove this common plateau. This is information discarded by the
support-trimmed algorithm, not a bound on physical timing information or on
every realized filter. Actual converter tails can make the plateau smaller.

Root ran `build/dev/test_fast_fsk_off_support`: 169 assertions passed, 21 rows
and 21 receipt calls, no receiver instances or waveform samples. All seven
catalog tuples were physically admitted at wire 48 kHz and raw 44.1/48/96 kHz. The
same channel mapping as the existing clean catalog controls was retained;
wide 64 uses wire because its band exceeds SSB.

| Catalog tuples | Selected base reserve at all three rates | Full timing budget | Zero-tail plateau radius |
| --- | ---: | ---: | ---: |
| Tight 256/64/16 | 10 ms | 10.0104–10.0227 ms | 2.2552–2.2604 ms |
| Tight 4 and wide 64/16/4 | 20 ms | 20.0104–20.0227 ms | 2.2552–2.2604 ms |

There were **zero subcase reserve obstructions**. No operating redesign or
guard relaxation follows from this audit. It also does not prove that noisy
OFF evidence always contracts to that plateau, or qualify physical capture,
diffuse timing, arbitrary noise color or communication sensitivity. The source
is [fast_fsk_off_support.cpp](../../_appraisal/algorithms-fastModem/fast_fsk_off_support.cpp)
at`dc45745c900c52600a861e35c86345292b66de991f78a4386bcc1e0454b857ed`;
the complete table and provenance are retained in
[fast_fsk_off_support.txt](../../_appraisal/algorithms-fastModem/fast_fsk_off_support.txt)
at`13a4c4c2b0a2aa9fa0f4b7e904eb84ddca39147006d30f1f6a087a992197bebe`.
The root log is `local-evidence/fast-fsk-off-support-check.txt`; the executable
binding is in `fast-model-integration-hashes.txt`.

Joint received-boundary accounting could avoid separately spending nominal
epoch and channel support. Write `a=theta−L`, `b=theta+R`, with preceding OFF
length`G` and symbol length`T`. Containment of the probe
`[c−G+g,c−g]` in settled OFF`[b−G,a]` is equivalent to
`c in [b−g,a+g]`; these same inequalities place DATA
`[c+g,c+T−g]` inside settled`[b,a+T]`. However, energy non-rejection does not
establish that containment: faded or cancelled paths may be hidden at this
edge and reappear at another tone/time. No current receipt separates a
removable common delay from differential support, so merely renaming the
epoch or subtracting its uncertainty would be unsafe. Channel-length-assisted
ISI-free regions in [Chin2011](https://link.springer.com/article/10.1186/1687-1499-2011-68)
and guard-based timing in [Minn, Zeng and Bhargava2000](https://personal.utdallas.edu/~hxm025000/CLJul00.pdf)
provide related OFDM context, not FSK diffuse-channel qualification.

#### Unknown-input weak control remains a real operating shortfall

The wider raw/reference reserves do not make OFF energy timing equally useful
at every SNR. A matched canonical codec control selected ordinary `unknown`
input for four-tone wide FSK, None impairments, public three-byte source,
seed503 and −10dB in2500Hz. Its waveform/codec/calendar and existing source,
interval-containment and physical-completion assertions were retained; only
the former automatic ideal ON-model assumption became explicit opt-in.

The unknown control **failed**: acquisition succeeded at point60 ticks, within
the961-tick budget, but all70 qualified interval publications retained width
3840 ticks and contained the zero-effect truth. Even centering that hull would
require about1920 ticks, exceeding the admitted radius. No DATA interval was
delivered and physical completion remained false after14,997,648 observed
samples; actual quiet began at13,900,800. The stated per-symbol reference was
`Es/N0=16.0206dB`. This distinguishes a correct surviving timing interval from
a useful one. The raw full-band OFF constraints did not narrow it enough.

The failure is retained in
`local-evidence/fast-fsk-unknown-4wide-minus10-503.txt`; fixture
`33cc4c4e5e668c2d7c325d5ae72a6faab1cc4b0fbde1dacb2da522020d2e33ff`
and executable
`2716ff4c9aeeb907540f7165e3071671c47bd66d49ddea5a3dfd4d46766475f2`
are bound in `fast-fsk-unknown-controls-hashes.txt`. Prior same-seed ideal ON
reference success is preserved with its original source and model scope;
it is not production unknown-input sensitivity. Clean unknown-input controls
for tight256 and tight4 did pass their fixed bits/API/EOF/quiet assertions,
in `fast-fsk-unknown-clean0.txt` and `fast-fsk-unknown-clean3.txt`. Those strong
controls cannot replace the failed weak case.

Removing the public model assumption would remove no already-qualified native
recording capability, but the failure prevents treating such simplification
as completion of useful weak-input reception. A generalized constraint must
operate in the same receiver without granting analog/filter/noise authority
from a synthetic producer name. A prospective narrowband OFF statistic may
recover processing gain, but requires its own filter support, covariance and
finite-family treatment; energy non-rejection must not become a hidden-path
containment or physical-quiet receipt. No further weak-waveform trials or
operating model removal were authorized from this result alone.

#### Default diffuse communication passed but exposed an acquisition CPU burst

The current Auto20 SSB selection, sixteen wide tones at6.25 baud, was physically
admitted for fully diffuse `B=10Hz,D=3ms` and the declared crystal/IC-7100
oscillators. Root's seed417 public three-byte XZ controls at RF0 and30MHz both
decoded two exact coding intervals and completed from actual quiet. These use
ordinary unknown-input timing. They do not depend on the privileged ideal ON
reference. The RF30MHz run had exact source/received SHA256
`776cb326ab0cd5f0a974c1b9606044d8485201f2db19cf8e3749bdee5f36e200`,
56 encoded XZ bytes with SHA256
`0e95bdc057d5dff17592eb7b7612686a9aafb9eaba511ff4e597f9de3a93a8c2`,
and wire identity SHA256
`4cdf80953b216cfe0cbada35b3facf70ea9c311220dc22ec50efc16d5ba8e862`.
No oscillator/spread hypothesis or threshold was removed to obtain this result.

Communication success exposed a separate complete-service failure. RF0's
maximum consume call was about`.974s`; RF30MHz's was`76.944164249s`, during
acquisition by input sample233472. RF30MHz total receiver work was`78.3026s`
for`298.624s` of audio. The favorable average`.2622s/s` therefore hides a
burst far beyond the existing one-second capture FIFO. This was unpaced native
simulation, not an actual device-overrun measurement. The logs are
`local-evidence/fast-default-diffuse-rf0-check.txt` and
`fast-default-diffuse-rf30m-check.txt`; their original probe binding is
`fast-native-session-model-hashes.txt`.

A reporting-only follow-up kept the exact profile/channel/source/seed and
limited observation to8 seconds with `--max-audio-seconds8`. It exited2 with
the expected incomplete`audio_limit` status, acquisition true, no DATA or
physical completion. An external185-second wall cap covered the known tool
gap: ordinary offline FSK did not yet enable the probe's internal watchdog.
The first fine neighborhood reported:

| Work | Observed inventory |
| --- | ---: |
| Coarse proposals / distinct coarse origins | 374 / 6 |
| Frequency cells / distinct CFO hypotheses | 132 / 264 |
| Timing plans / shape banks | 264 / 792 |
| Evaluated CFO/origin pairs | 10,824 |
| Origins at selected CFO; origin-union endpoints | 41; 0..2400 ticks |
| Pattern calls / projected windows | 20,792 / 294,512 |
| All-tone projections | 4,712,192 |
| Complex sinusoid sample-pair iterations | 108,568,903,680 |
| Plan preparation wall time | .095974142 s |
| Candidate scoring wall time | 76.609640875 s |
| Post-selection wall time | .077874608 s |

Those counters concern the **last completed fine neighborhood**, excluding
spectral proposal work and earlier rejected neighborhoods. Sample-pair
iterations are not real multiplication or FLOP counts. Preparation includes
real Gram construction/inversion; scoring includes correlations and Gram
quadratics. The selected CFO/origin remained`−.5Hz/120ticks`. The caller-owned
pool reported budget24/helpers23 and peak workspace203,798,183 bytes at the
acquisition report; final receiver telemetry reported204,040,559 bytes. The
whole follow-up had max consume`76.817221636s`, total receiver`76.91256435s`
and wall`77.19727771s`.

The diagnostic log is
`local-evidence/fast-fsk-acquisition-rf30m-prefix-check.txt`. It binds RX
`420c67af7973166d5026516368c09e8b9eddabe9a525b475fb24905c4ae85277`,
header`d9baa8c0bf3b1e90f99a2824a12490dd32068cdf3dd2a70aed1a0fa4f563798f`,
probe`a8bce51f76260bf920f3282a87b8c4fac84358be3f2eb7a845fb5f6a2f450fc0`
and executable
`324afcedce216ec0a8dd8f2acd13d9917957382c4739b53b94bf49d1cbbcfca3`
in `fast-fsk-acquisition-instrumented-hashes.txt`.

Source inspection and this discriminator identify repeated overlapping raw
integration, rather than plan preparation, as the useful next target. For fixed
frequency, a shared correlation sweep can retain only requested window
endpoints, then apply the same centered phase, canonical ramp corrections and
full real Gram. Identical absolute frequencies across CFO/sideband hypotheses
may share that sweep too. This is a proposed acceleration of the same all-tone
statistic, not permission to remove competitors, cells, thresholds, ordered
winner policy or quiet work. Finite numerical error, resource admission,
unchanged candidate inventory and measured worst consume/backlog remain
acceptance conditions. No optimized timing or speedup has yet been observed.

#### Later scope correction: synchronous DATA, no retrospective recovery

The user's subsequent instruction makes inexpensive synchronous Fast operation
the goal and excludes historical decoding and extreme weak-signal campaigns.
The preceding failed weak controls and possible timing alternatives remain
research findings; they are not a mandate to extend the operating receiver.
Configuration admission must instead exclude unsupported search difficulty.

The operating DATA replay mechanism described above was consequently removed:
there is no pending-group deque, twelve-group/32-second backfill, historical
noise rescan, or later decoding of an earlier DATA window. Each current public
group commits immediately in fixed codec order. Supported current timing uses
the same current DATA evidence; invalid timing, a quarantined noise epoch or
lost current support emits fixed erasures, never a deferred decoding request.
Current-group presence and body/quiet vetoes remain, and invalid timing cannot
credit physical absence. Transport EOF still cannot complete a message.

The raw input ceiling becomes ten seconds plus one symbol, covering the recent
acquisition window and the current two-group quiet episode with lookahead,
rather than a replay history. The eight prior OFF **energy references** remain
noise-calibration state; they do not retain or decode historical DATA samples.
Obsolete buffered/replayed DATA counters were removed from operating code.
The timing appraisal now reports synchronous current-group delivery while
preserving its existing interval, point, source and EOF assertions.

This is a source change awaiting independent review and the parent's selected
bounded checks. It does not turn the earlier unknown-input −10dB failure into
a pass, establish cheap RF30MHz acquisition, or qualify unmeasured modes. No
further weak-signal or historical-recovery campaign follows from this section.

#### Common-path policy closure and the remaining service miss

The subsequent operating closure removed the ideal ON timing method, cache,
workspace reservation and Session opt-in. The compatibility enum/getter remain,
but every non-unknown value rejects before backend allocation. The isolated
`FskTimingWord` calculation and its historical research results remain. Native,
supplied PCM and simulation now use one synchronous operating path, with no
retrospective DATA decoding.

Physical compatibility and supported service are separate checks. The shared
service policy bounds the complete initial neighborhood without pruning CFOs
or timing cells. Its first ceiling was `2^19` tone-bin/fine-pair units at a
48 kHz reference rate: checked `raw_work*actual_Fs <= 2^19*48000`. Prospective
timing bounds were 147 for rates divisible by 800 and 323 otherwise; the exact
observed FineSet receives the same weighted runtime guard before any plans or
batches. Known noise settings separately require the shared C/N0 floor
equivalent to 20 dB in 2.4 kHz. Unknown capture noise is not fabricated as a measured
SNR. Explicitly subfloor manual research cases reject before TX/source access.

Independent source review cleared this common-path closure. Root's pure prefix
component check passed 8,410 assertions; that is numerical/component evidence,
not a physical communication or throughput result. The single approved service
check then exercised resulting Auto **four-tone wide** FSK, SSB, fully diffuse
`B=10 Hz, D=3 ms`, expected 20 dB, RF 30 MHz, seed 417, eight seconds of input at 48 kHz.
This differs from the earlier Auto 16 waveform, so the timing change cannot be
reported as a matched-PCM kernel speedup.

Acquisition succeeded by 237568 samples, with no error, DATA interval or physical
completion before the expected `audio_limit`. The queue-service criterion still
**failed**: maximum consume and modeled backlog were `1.874422377 s`, above the
one-second FIFO; total receiver work was `1.958091923 s` over 8 seconds and wall
time `2.232265844 s`. A favorable average is not a service pass. The last completed
neighborhood retained 264 CFO hypotheses and 13,632 pairs, raw/reference work
163,584, with the same full budget 24/helpers 23. It reported:

| Measured work/state | Value |
| --- | ---: |
| Shared prefix frequency jobs | 1,317 |
| Unique projected windows | 354,432 |
| Prefix / edge sample products | 307,861,920 / 46,948,608 |
| Raw-energy sample products | 11,381,760 |
| Plan preparation / scoring / post-selection wall | .179959283 / .555583803 / .038531370 s |
| Numerically unqualified central-positive pairs | 0 |
| Winner interval / competing upper | [1.604855224, 1.604882975] / 1.603961858 |
| Acquisition peak reserved DSP workspace | 1,150,111,022 bytes |

The selected CFO/origin was `0 Hz/60 ticks`; the qualified winner interval was
separated from the reported qualified competitors. The remaining consume time
outside these phase timers was not independently attributed, and no further
kernel optimization campaign was authorized. There was no FIFO enlargement.

The log is `local-evidence/fast-supported-auto4-rf30m-service-check.txt`, bound
by `fast-supported-final-hashes.txt`: probe executable
`3a5d16a18acafdaadc9166c5e2a62f758cf29d93a807bde50d744c2d5fcaf65c`,
RX `318fb85b3971dae5a7ef53b4bdd1aa74de0fbb81dee8bb74f49fda82c0c947fa`,
compatibility helper
`2ca449377ab6a13dfb6d79389671a8325d8c33af8d94e9517b6c7dc7db684a0a`,
and preset
`c965e4ba7c7e80cc84537340460752e6c3b7b2b72e55d1f1e6b81d107b8b4532`.
Final receiver telemetry was 1,150,353,398 bytes; the earlier table is the
acquisition report's peak, preserving the two observation scopes.

The finishing review selected a `2^17` weighted ceiling, making this RF 30 MHz
declaration explicitly unsupported. The source closure also makes all rejected
neighborhoods within one `process()` acquisition burst share that one allowance:
each complete FineSet debits its checked normalized work before plans or batches;
exhaustion raises an explicit unsupported-work error, without pruning or quiet
credit. Memory-block retries cannot restart it. This is an engineering service
limit, not a physical impossibility claim or a universal CPU guarantee.

The one ordinary full-source smoke at 7.074 MHz subsequently passed: Auto
four-wide, 20 dB / 2400 Hz, B=10 Hz/D=3 ms, seed 417, three-byte `fox` source,
two physical intervals and zero LDPC failures, exact text and actual physical
quiet. It processed 585.344 modeled audio seconds in 20.347234162 wall seconds;
receiver total was 2.309236678 seconds and maximum push .531888063 seconds.
Its counted work was 43,776 under 131,072, with 24 workers and 352,238,126 bytes
peak workspace. It used the same three-byte `fox` source (SHA-256 prefix
`776cb326`) as the RF30 service check, but a different RF setting and
observation duration: RF30 was truncated at 8 seconds, while this run
completed. These were not matched-PCM trials and do not establish a speedup
comparison. This is one software point, not physical hardware or universal
real-time qualification.

The result is retained in
`local-evidence/fast-supported-auto4-7074k-full-check.txt` and bound by
`fast-supported-restricted-hashes.txt`, including probe executable
`c9ff97bccb185fa008ed7d570d85e2cabc8b7c1b922555902ad2369aabd00133`
and synchronous RX
`33e42c447f0a2787bd9c89f8900d55a260420b3737bd0e5641257dc56e52220b`.
The useful checked kernel remains inside this inexpensive configured range;
the RF30 miss and broader unsupported search remain explicit.

### Retained Gaussian reference comparison and variable-clock correction

The ordered-reserve Auto20 failure above is preserved. A separate sufficient
Gaussian lower-tail calculation improves the reference bound without changing
the signal-tail probability `.1`, perturbation budget `.025`, noise-family
budget `.001`, mean retention `.75`, or wanted/competing ratio3. Let the ideal
projected real Gaussian reference have trace at least `R` and covariance
eigenvalues at most `m_G`. With `m=max(m_G,R/2)` and `b=R-m>0`, determinant
packing and Chernoff give

```text
P(Q <= t) <= e*t/(2*sqrt(m*b)).
signal_fraction_new = p*sqrt(m*b)/(2e).
signal_fraction = max(R*p²/(4e), signal_fraction_new).
```

Packing truncates eigenvalues to total traceR and uses concavity of
`log(1+2s lambda)`; setting `s=1/t` bounds the two retained determinant
factors. The factor4 in the final fraction retains the existing signal versus
perturbation coupling allowance. If the cap is unproved, at leastR, or gives a
weaker fraction, the old rank-one result survives unchanged. This calculation
concerns the same ideal Gaussian reference as the old Auto screen. It does not
establish a law for stored finite-arithmetic scores, coded delivery, acquisition,
or physical absence.

The input cap uses the exact finite real-line image covariance: a normalized
proper spectral line has eigenvalues `(1 +/- |mean exp(i4pi*f*t_n)|)/2`.
Second-moment tail splitting covers arbitrary admitted diffuse spectra. A
telescoping unit-complex sequence also gives a bound with nonconstant sample
increments:

```text
image <= min(1, [2/N + 2sin(min(Delta,pi)/2)]
                  / [2 min_hull |sin(gamma0/2)|]).
```

The code charges a conservative phase-increment deviation, finite kernel error,
and the moment tail. The deterministic linear filter allowance raises its
covariance cap by `(sqrt(m_input)+beta_filter)^2`; independent Wiener phase
and signal-dependent float rounding remain outside this Gaussian covariance.

The held pre-clock-correction calculation passed both pure selectors
`--reserve-snr-comparison` and `--gaussian-reference-bound`. Eight reserve rows,
twelve independent finite-line covariance matrices, balanced-chi-square2,
rank-one/no-regression and invalid-input controls ran. At20ms on held4-wide,
B10/D3,100ppm/.5degree base phase,1ppm/.05degree RF phase:

| RF offset | Old sufficient SNR | Eigenvalue-reference SNR | Filtered cap | New fraction |
| --- | ---: | ---: | ---: | ---: |
| 0 | 20.4996068dB | 11.3708978dB | .604352785 | .005775414 |
| 30MHz | 20.5019115dB | 11.3765221dB | .604373024 | .005767939 |

These are theoretical engineering screens, not sensitivity measurements. The
calculation did not invoke actual Auto or permit communication. It binds
appraisal`363c7f767d86fa610abeb4126172b46048c2ad4e9cb262fff18cc90eda66582a`,
archive`841f7cf08c70287f8b9042f95330d6246867d86507cbc57f70b8f0d9594252b0`,
and executable`e35611e5e3f9bb287ed8f92cb54986421e2505e3d5d4af644eec8a51b8480416`.
Root retained full output in
`local-evidence/fast-fsk-reserve-snr-comparison.txt` and
`local-evidence/fast-fsk-gaussian-reference-bound-check.txt`, with the exact
source/binary inventory in`fast-gaussian-word-ownership-hashes.txt`.

The applicability audit then found that an advertised ppm bound does not make
a physical clock affine. The existing Dirichlet retention/competition reference
had not charged a general bounded within-core warp. The improved image cap
alone therefore could not authorize the live default. The separate
[variable-clock derivation](fast-fsk-variable-clock-bound.md) retains the stage
audit and its assumptions: proper WSS uncorrelated-delay Gaussian propagation,
deterministic or independent baseband maps, constant RF frequency offset and
separately charged Wiener phase. The source converter's held-tone response is
relative to its actual mapped center; native playback precedes the physical
DAC map, while a receive FIR after that map needs an explicit lag commutator.

The corrected calculation uses the exact finite centered time RMS and the
reviewed conservative frequency-rate product `D_clock`:

```text
beta_core = 2pi D_clock sqrt(mean(t_n²));
Rw = max(0, 1 - (sqrt(1-Rideal)+beta_core)²);
Cw = (sqrt(Cideal)+sqrt(Kcomp)*beta_core)²;
beta_filter = beta_filter_stationary + 2pi D_clock M1_RX_bound;
RG = max(0, sqrt(Rw)-beta_filter)²;
CG = (sqrt(Cw)+sqrt(Kcomp)*beta_filter)².
```

Outward numerical allowances remain on these bounds. Warped ideal input trace
is one, which justifies the complement-retention bound and phase amplitude
`1+beta_filter`. The direct variable-image cap already covers the core warp;
it receives only the filter allowance afterward, not a second core allowance.
Stationary, core, lag, warped and final quantities remain separate diagnostics.
The first failure at one nested bucket or hardware floor cannot reject all
the other existing candidates without checking them.

For actual unconverted receive input, workingFs drives finite indices, real
images and detector time. Immutable wireFs still drives remote TX candidates,
source converter support and the finite delay-interpolation support. The local
application RX response/gain/lag is identity/one/zero; the remote public44100Hz
playback routes remain unchanged by local floors or raw sample rate. The
descriptor/cache binds both rates and the raw flag. Rates below an explicitly
requested local minimum reject rather than silently relaxing it.

The endpoint audit also corrected an explicit tiny support deficit: both the
2ms TX amplitude ramp and a one-wire-sample boundary interval stretch through
the physical clock. With aggregate fractionc, the DATA guard now separately
charges `.002/(1-c)` seconds and `ceil(Fs_work/(Fs_wire*(1-c)))` samples.
The source cubic support and working-grid uncertainty are separate terms.
OFF exclusion charges the TX boundary interval as well, while the amplitude
ramp remains insideON and is excluded from its physical OFF support term.

The source-only corrected checkpoint is compatibility
`46f8108c4287d6a46954d045fba55487553f967ea8f76eced865b8410dd78525`
and header`7c0d34cf7251c2ebfdd4321142a48be508ff3420a74de2e855c42c1a7092cb3a`.
Independent math and source reviews cleared the combined ordering, endpoint
repair, route/cache binding and corrected probe inventory; syntax checks passed.
The bounded pure discriminator
`fast_fsk_clock_raw.cpp` compares converted48k and exact raw44.1/48/96k,
RF0/30MHz, all existing nested widths and hardware-floor candidates,20ms
first and smaller reserves only where20ms has no physical route. Its direct
inventory is at most400 width calls/1240 internal floor attempts; eight public
ordered-policy cross-checks add at most160 widths/400 floor attempts. Independent
review caught the initially omitted latter work before execution; the corrected
source reports both categories and their total560-width/1640-floor upper bound.
Root authorized that explicit inventory with a240s wall bound; timeout retains
partial results and triggers a smaller hierarchical discriminator, not an
automatic budget expansion.
Direct two-point PSD/nonaffine finite-correlation
controls falsify the core bounds on admitted raw48k geometry. Its existence
condition is distinct from the selected helper receipt and actual Auto.
At this source checkpoint that corrected numerical run and preset activation
remain pending; no live default qualification follows from the earlier table.
The reviewed discriminator source is
`a7bc5bec8779d989ab5294dbe9914b489e1ac2a705dfe51843f7380e93c582b9`.

The subsequent corrected pure run passed1,690 assertions,240 direct width
calls,eight actual selected-policy cross-checks and two independent nonaffine
two-point PSD trace controls. It completed within the authorized240s bound.
The reported total-width upper bound was400 after the actual direct inventory;
the predeclared conservative floor-attempt upper bound remained1640. Its
results distinguish receive-format geometry from wire settings:

| Input route/rate | RF | Selected reserve/J | Old sufficient SNR | Eigenvalue-reference SNR |
| --- | ---: | --- | ---: | ---: |
| Converted48k | 0 | 5ms/J2 | 20.2084968dB | 11.1350344dB |
| Converted48k | 30MHz | 5ms/J2 | 20.2140715dB | 11.1494841dB |
| Raw44.1k | 0 | 20ms/J1 | 19.8667275dB | 9.93703084dB |
| Raw44.1k | 30MHz | 20ms/J1 | 19.8707225dB | 9.94193091dB |
| Raw48k | 0 | 20ms/J1 | 19.8689084dB | 9.93923129dB |
| Raw48k | 30MHz | 20ms/J1 | 19.8729097dB | 9.94413924dB |
| Raw96k | 0 | 20ms/J1 | 19.8655793dB | 9.93576912dB |
| Raw96k | 30MHz | 20ms/J1 | 19.8695822dB | 9.94067813dB |

Neither20ms nor10ms had a converted48k physical mean-energy route among the
tested existing widths/floor candidates at eitherRF setting. The first
admitted converted policy receipt was5ms/J2. Thus activating the stronger SNR
reference on that converted receipt alone would not resolve the physical
timing-overlap problem. All six raw rate/RF cases admitted20ms/J1. Raw48k at
30MHz gave core`.099s`, corrected `RG=.864601532`, phase-adjusted
`R=.861637118`, competing upper`.064218537`, covariance cap`.509958928`, and
remaining perturbation energy`2.54535e-6`. Its independent core-only nonaffine
trace was`R=.996775290,C=.010912362`, enclosed by the separate warped-input
lower/upper`.875662755/.057783057`. This sampled falsifier does not replace
the analytic bound for every permitted PSD or clock path.

The run binds the reviewed helper/header above, archive
`112e5c174ae9cd1ad87fb291b2abce1514a09e35a29d4cf0e1fb43bd6162da4f`
and pure executable
`c5ba399bed52e5edfc91f4fd6b788d248dcd8f9f8fe0485099331079cb46fc76`.
Full output is`local-evidence/fast-fsk-clock-raw-check.txt`; the exact source,
appraisal and binary inventory is`fast-native-clock-integration-hashes.txt`.
Actual Auto was not invoked, and no waveform/communication trial ran. The
remaining integration must choose the wire constellation from shared configured
settings, with actual device format affecting only local certification or
rejection. Different capture rates cannot silently choose different wire modes.

The next reviewed source seam makes that separation explicit.
`fsk_waveform_reference(wire,a)` first validates the original profile, copies it,
clears only the local hardware-rate hint, and evaluates the shared reserve policy
with unconverted reference input at immutable wireFs. Auto and generic waveform
preflight use this named prospective reference. It is never an actual-device
receipt; actual receiver preparation preserves the caller's original hint and
certifies the explicit delivered-input geometry before DSP/sample callbacks.
Native capture negotiation consequently uses the public44100Hz minimum plus
the explicit local hint, followed by actual-format admission. It cannot use the
reference receipt's working rate as an invented device minimum.

The FSK Auto source now uses the reviewed covariance fraction with the unchanged
probability allocations and original-band SNR formula. It removes the former
converted-floor search, leaves candidate local hints zero, and retains the same
throughput/spacing choice among physically admitted modes. No actual device rate
or receiver-only state enters the wire selection. The source checkpoints are
helper`864360977d5cec90368e17817bf651c3522c009199ecf44d38b7a71fdd27435a`,
header`6a3ce96dd0669f8cad4bc8bb7fb8416252085517d8c28c89c9e3c017f061acce`,
and preset`71104293f25ce57335c95321111e21752b9c2fe0df3ea2e8de1a0150e51aecac`.
Independent source and mathematical review found no blocker in this seam;
syntax checks passed. The production Auto20/actual-format pure fixture is
appraisal`0d196deabf7aadfcb489293b84c7d23561dc9252ccbc8644b10b10c7c323a7e8`.
Its runtime remains pending at this checkpoint.

Transport provenance and the ON signal-model reference are separate contracts.
An unconverted hardware input does not acquire the exact logical/AWGN ON timing
model merely by matching wireFs. Conversely, delivering canonical profile-rate
simulation/reference PCM without an application capture converter must not erase
the separately exercised conditional None/AWGN ON reference and its useful
weak-signal behavior. The RX/Session integration keeps those routes distinct;
the shared waveform reference alone licenses neither a converted capture history
nor an arbitrary analog waveform model.

The production Auto pure check subsequently passed for both RF 0 and 30 MHz,
selecting 16 tones at 62.5 Hz spacing and 6.25 baud under the shared 20 ms
reference. The same selected wire profile separately admitted raw
44.1/48/96 kHz at 20 ms;
local hints preserved the reference/identity while actual below-hint input
rejected. Output is`local-evidence/fast-fsk-auto-shared-reference-check.txt`,
with source/binary binding in `fast-auto-cancel-session-hashes.txt`. This is a
new configured-reference pass. The earlier converted 48 kHz/rank-one 20.5 dB
rejection remains historical different-geometry evidence, not an unresolved
current public default gate. Reintroducing application capture conversion
would require its own physical/noise/timing qualification.

The maintained `--gaussian-reference-bound` selector now explicitly tests a
held FOUR-tone configured wire-rate reference, not production Auto's16-tone
choice. It retains twelve finite-line covariance cases and all balanced,
fallback and invalid-input controls. Its configured-reference run passed with
required sufficient SNR 9.93923 dB at RF 0 and 9.94414 dB at 30 MHz; no Auto or PCM
trial was invoked. That run binds appraisal
`e12c75a9ebb7b36d2298a69dc5bb21844318cf07c170f71b208701c80a04a85b`
and executable `86c71318bd13538a26cbf13ba2407d0dcb707f3130c8d089ad126e6bcee7d447`.
The output is `local-evidence/fast-fsk-configured-gaussian-reference-check.txt`,
with executable/source inventory in `fast-fsk-acquisition-instrumented-hashes.txt`.

### Finite numerical contract for acquisition prefix reuse

The later RF 30 MHz acquisition audit identified raw repeated scoring as a real
CPU failure: root counted 108.569 billion inner iterations, about .096 s preparation
and 76.61 s scoring. Favorable retention or decoding does not qualify that service
cost. The proposed accelerator shares absolute-frequency jobs within bounded
CFO blocks, retains sparse prefix endpoints, and keeps the same full real
weighted Gram and literal physical gates. This is a computational repair, not
permission to discard public frequency/timing hypotheses or add an ambiguous
dense rescoring fallback.

For this reuse, the general 33Fs phase allowance must not be multiplied by the
number of input samples. A separate ONE-TICK proof applies to
`fsk_bounded_rotation(Fs,f,1)`, with `|f|<=.45Fs`. Its phase in units of pi is
at most .9, cosine argument at most 1.4, and reduced Taylor argument at most pi/2.
The absolute term sum is below `sinh(pi/2)<2.31`; the degree-21 sine's next-term
remainder is below `2e-18`. Recurrence/addition, reduction, phase and pi rounding
fit the conservative component allowance

```text
e_step = 320*epsilon_long_double + 4*epsilon_double + 2e-18.
```

The output is rounded outward. Epsilon here is the machine spacing at one,
deliberately larger than unit roundoff. Starting at exact complex one, ordinary
FP64 complex multiplication by that fixed step has the source-derived bound

```text
gamma8 = 8*epsilon_double/(1-8*epsilon_double);
kappa = 2*e_step + gamma8 + 2*e_step*gamma8;
error_n <= [n*kappa + 16*n*minimum_normal_double]/(1-n*kappa),
0 <= n <= 33*Fs.
```

The `2e_step` term bounds complex step error. The ordinary real-products/adds
of a complex multiply fit the conservative gamma8 factor. The geometric bound
uses `(1+kappa)^n <= 1/(1-n*kappa)`; the absolute normal-minimum term covers
tiny-product underflow. Positive arithmetic and the returned bound are outward.
The result bounds complex norm and each component, not an L1 sum without a
further norm conversion. No uncharged renormalization, reset, phase seed, dot
product or prefix subtraction is included. A center phase uses the separate
general rotation allowance once. Prefix/correlation and final score arithmetic
must receive their own enclosures.

The full-symbol TimingBank now exposes immutable frequency and amplitude-weight
spans and the same stored full real quadratic with physical factor2/N. It
separately reports a physical inverse-norm upper and Gram-only operator error.
Bounded `sin_pi` replaces unbounded library rotations only in finite ramp-edge
MOMENT SETUP; there is no per-input Taylor loop or constructor N-by-bins witness
scan. Gram error covers its finite moment/inverse construction and explicit
symmetrization. It excludes caller oscillator/dot/prefix/score rounding and
does not certify the legacy raw scorer's library-rotation arithmetic. Added
per-bucket scalar storage is included in existing actual/static workspace
accounting through the bucket size.

Independent source and mathematical reviews cleared this compatibility
checkpoint: cpp `ecd9795975840a55e8e07f559e5ecd7c4ac54c2a431d391cf3f01d0f32f8a412`,
header `b10008d4663a12b467d3fe542809f20abad3cb5332c9e9183e508ad072d901b9`.
Syntax checks passed. Component numerical checks, the accelerator's complete
source/error recipe and actual acquisition CPU outcome remain separate gates
at this checkpoint; no speedup or communication qualification follows yet.

The numerical design was cross-checked against primary literature.
[Jeannerod, Kornerup, Louvet and Muller 2017](https://perso.ens-lyon.fr/jean-michel.muller/mcom3123.pdf),
DOI 10.1090/mcom/3123, gives sharper normwise bounds for ordinary and FMA complex
multiplication; compensation does not automatically improve the latter norm
bound. The deliberately looser gamma8 enclosure here permits ordinary or fused
operations under its stated arithmetic contract. The 2023 survey by
[Boldo, Jeannerod, Melquiond and Muller](https://doi.org/10.1017/S0962492922000101)
emphasizes execution-environment and rounding semantics; it does not justify
using a library transcendental without an accuracy contract. For prefix sums,
[Ogita, Rump and Oishi 2005](https://ogilab.w.waseda.jp/ogita/math/doc/2005_OgRuOi.pdf),
DOI 10.1137/030601818, supplies compensated sum/dot methods using working-precision
arithmetic. Such methods are alternatives if measured conditioning/enclosure
width needs them, rather than a reason to impose long-double input loops.

Exact source review of the prefix consumer then found a prerequisite gap:
round-to-nearest and nominal type traits do not establish actual long-double
precision under reduced x87 control. The small closure repair reuses the
existing timing/energy volatile increment and subnormal probes. Direct bounded
rotation, STEP-error and recurrence entry points now reject unsupported actual
precision/underflow behavior; the tight STEP-error function can throw instead
of carrying an unconditional `noexcept` promise. The consumer separately checks
positive FP32-subnormal conversion and its own outward-bound environment.
No scalar bound or search family changed. The direct-helper repair binds cpp
`a95911cf08151ec322dc0a3b0a25d3e376724066c61aef6862088f57bca1597f`
and header `b88718f20df1721d42cb946cdf30629ba9ffc9a91816f4598d7c7596bb7e9f55`;
syntax and independent source review passed. The existing bounded component
check, rather than another numerical campaign, is the remaining validation
for this prerequisite at this checkpoint.

The exact new prefix consumer received independent numerical/source review at
cpp `abb247cdf955b27db3303ca8d69b0f26a572ab43646dd6e0807021e0408f669f`
and header `60dcd423161f0d7bde44e2104c23255872d793c343b60b27643420cffbd3681b`.
The initial `211eecce…` consumer lacked the actual long-double prerequisite
check; that was the one concrete blocker found, then repaired locally.
The reviewed chain retains all original query/tone mappings, eight FP64
accumulators and sparse endpoints, explicit complex-L1 error conversions,
separate edge/score/Gram/raw-energy errors, disjoint worker outputs and bounded
scratch. Review is source evidence only. The already planned bounded component
check and one service check decide whether the repair is cheap enough; neither
decoding nor a numerical enclosure alone resolves the recorded acquisition CPU
failure. No wider campaign or new sensitivity claim is authorized by this
checkpoint.

The existing bounded prefix component subsequently passed 8,410 assertions.
It retained complete query/tone mappings at 48,000 and 44,101 samples/s,
independent finite trigonometric checks, cancellation/environment/workspace
controls, and borrowed-pool execution. The largest old-scorer difference was
`1.77280412572145e-12`, inside the new reported enclosure. Old-score agreement
is a cross-check, not the mathematical oracle or a requirement to preserve an
old argmax under rounding. The output is
`local-evidence/fast-fsk-prefix-component-check.txt`; executable
`6fd9a17b167beb374f78d376057743488419a2b06dce70adf4d862c3193738a6`
and complete source/binary binding are retained in
`fast-fsk-prefix-final-hashes.txt`. This component pass does not resolve the
recorded complete acquisition cost by itself.

### Bounded synchronous support policy (initial `2^19` ceiling)

This section first records the initial `2^19` work-ceiling calculation. The
final operating ceiling was subsequently reduced to `2^17` after the RF30
service miss documented below. The final operating policy separates physical
compatibility from supported synchronous work. It preserves the physical R/C, diffuse-spread, oscillator,
and reference-noise calculations, all seven requested constellations, and every
search hypothesis. Before plans or prefix batches are built, configurations
must fit a conservative engineering work ceiling; runtime checks the actual
retained count with the same rule instead of truncating its union.

For one initial fine-acquisition neighborhood, let M be tone count, b the
selected bins per tone, F the full admitted common-CFO half-width, and
`df=Fs/bit_ceil(2*full_count)`. The prospective bound is

```text
Fmax = 1,                                           if F=0;
Fmax = 2*floor(4F)+1 + 2*(ceil(2F/df)+1),            otherwise;
Tmax = 147, if Fs%800=0; 323 otherwise;
raw_work = M*b*Fmax*Tmax;
reference_work = ceil(checked(raw_work*working_Fs)/48000);
reference_work <= 2^19.
```

There are at most 17 coarse 10 ms starts in a 160 ms neighborhood. Each adds
17 ordinary fine points and at most two clipped observability endpoints.
When the fine step Fs/800 is integral, the union lies on a common 145-point
lattice plus two shared clipped endpoints. Otherwise 17 times 19 is retained
as the conservative bound. An initial proposed Fs%100 shortcut was disproved
before adoption: at Fs=44,100, `llround(+220.5)=221`, while the adjacent
coarse cell contributes `441+llround(-220.5)=220`. Ties away from zero split
what that shortcut had assumed was one shared lattice point. The final rule
uses Fs%800 and does not optimize these mixed-rate edge cases.

Quarter-Hz points contribute the first term of Fmax; both endpoints of every
coarse-CFO cell contribute the second. Deduplication can only reduce counts.
Checked integer multiplication and quotient/remainder ceiling avoid overflow.
The actual working-rate factor prevents 96/192 kHz scans from consuming twice
or four times the work under a nominally identical count. Raw counts remain
reported separately from the 48 kHz reference units.

At the usual 48 kHz RF30MHz declaration, Fmax=285 and Tmax=147. Under this
initial `2^19` ceiling, four-wide with three bins has raw/reference upper
502,740, inside 524,288; sixteen-wide has 2,010,960 and is unsupported by this
initial policy. These are engineering support
decisions, not physical impossibility, a universal CPU theorem, or a guarantee
for arbitrary input/noise. Broad-CFO raw 44.1/96 kHz formats can consequently
reject despite a positive physical receipt. None at those rates is not
rejected merely for having a different input format.

A separate FSK-only supported-service signal boundary is the already exercised
strong reference C/N0: `20+10log10(2400)=53.8021124 dB Hz`. Numeric Expected SNR
uses its original channel reference bandwidth; known simulated link budgets
are checked before source generation. Acoustic QAM/OFDM at −6 dB is untouched.
Unknown manual/live SNR is neither inferred from amplitude nor fabricated in
the wire profile. This boundary is not a claimed sensitivity threshold. An
explicit 16-epsilon FP64 reconstruction allowance, about 1.9e-13 dB near the
boundary, preserves the intended 20 dB point after dB additions/subtractions;
it is not another signal-margin concession.

The shared helper/preset policy source is independently reviewed at cpp
`2ca449377ab6a13dfb6d79389671a8325d8c33af8d94e9517b6c7dc7db684a0a`,
header `76f68bb81499a9877816af208adfea0a3498e9180ddd0fbc01e1d5d5fda1c15a`,
and preset `c965e4ba7c7e80cc84537340460752e6c3b7b2b72e55d1f1e6b81d107b8b4532`.
Syntax checks passed. Actual caller closure and the single already planned
bounded RF30MHz service check remain separate from this source review; no
additional sensitivity or historical-search campaign follows from the policy.

The subsequent bounded Auto4-wide RF30MHz service check failed the synchronous
service criterion: root reported a maximum input push of 1.874 s despite the
8,410-assertion prefix component pass. Thus the preceding 2^19 engineering
limit did not establish cheap service. No further kernel campaign followed.
The final shared limit is **2^17 in the same 48 kHz reference units**. A mere
halving to 2^18 was not accepted because nominally scaling this measurement
would leave approximately one second without useful margin; that scaling is
not itself a capacity qualification.

RF30MHz now rejects before PCM as unsupported work, including the held
four-wide profile's physically admitted 20 ms geometry. The physical results
remain retained evidence. At the already required 7.074MHz reference, the
four-wide prospective count is 121,716 and lies within 131,072; the one bounded
functional check of that admitted subset remains separate from this policy
decision. Runtime's cumulative process budget uses the same shared rule.

Only the single shared constant/comment changed in production, binding header
`f7eb96e9f66c81fc1c6721c13ae8dfea55bf4a39e9c4dd370d80620bb7f34a8a`.
The existing pure admission flag was maintained, without new cases, at
appraisal `5de8fdb999b6aa0626e76ebc37e8cf8d441ab042d41ef6b339d49e33de3e0f57`:
RF0 Auto remains allowed, RF30 Auto must reject for the work policy, and the
same three RF30 raw rates retain explicitly labeled held-profile physical
receipts with operational rejection. Hint, peer-identity and low-SNR controls
remain. Syntax and independent source review passed; no numerical run was
performed by the policy/appraisal owner for this maintenance.
