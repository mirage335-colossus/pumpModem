# Fixed OFF-gap timing: bounded theoretical feasibility

This screen asks whether the existing four-symbol OFF gap can narrow a timing
interval enough for independently admitted 10 ms or 20 ms DATA timing bases.
Its retained native calculation is
[`fast_fsk_off_timing_bound.cpp`](../../_appraisal/algorithms-fastModem/fast_fsk_off_timing_bound.cpp).
It generates no PCM, constructs no receiver or projector, and changes no
operating default. The printed mean-energy comparisons are forecasts, not
communication success probabilities or timing-coverage certificates.

The preceding [timing-model screen](fast-fsk-timing-model-bound.md) found that
one sufficient diffuse-envelope approximation bound was too costly or lacked
the required phase-noise assumptions. OFF support provides a different
constraint: a true timing cell must retain an interval containing only receiver
noise after physical transients. This avoids treating mean spectral retention
as a realization-level waveform model. It still needs a justified noise law,
an initial hull containing truth, and enough actual signal energy to eliminate
incorrect cells. The [compatibility record](fast-fsk-compatibility.md) preserves
the earlier weak noisy acquisition failures and four-OFF calendar evidence.

## Frozen cases and their distinct admission checks

The calculation resolves the current SSB Auto20 profile once at RF shift zero:
four tones, 62.5 Hz spacing, 6.25 baud, nominal 48 kHz, automatic local capture
floor. It declares diffuse `B=10 Hz`, maximum differential delay `D=3 ms`,
100 ppm baseband uncertainty, 0.5 degree/sqrt(s) baseband phase diffusion,
1 ppm RF oscillator uncertainty, 0.05 degree/sqrt(s) RF phase diffusion,
independent references, and margin one. Selective AM is zero.

That profile is held for the RF=0 and RF=30 MHz comparisons. A separate Auto20
selection at RF=30 MHz is printed as context and does not replace the held
profile. Each of the two independently chosen DATA bases, 10 ms and 20 ms,
must pass the canonical three-argument `fsk_compatibility` calculation before
its statistical rows are printed. Physical D, Doppler and oscillator inputs
remain fixed. The earlier
[delay-proxy reserve calculation](../../_appraisal/algorithms-fastModem/fast_fsk_timing_reserve.cpp)
motivated this explicit timing-base interface; no proxy delay is used here.
An admission failure is a retained result, not permission to enlarge a search
or run the rejected geometry. No operating receipt is exported.

The finite statistical cases are:

- Existing integer-origin continuous cells of half-width **half a sample**,
  centered at timing errors `±10 ms` or `±20 ms`. The older `T/256` operating
  allowance is not this cell width. No new grid is constructed.
- Fixed edge windows of 10 ms, 40 ms, and the whole guaranteed candidate OFF
  intersection. The relevant edge follows the sign of the timing error.
- IID real Gaussian noise and a stationary real Gaussian AR(1) reference with
  correlation 0.8. AR(1) is a comparison law, not the native converter model.
- SNR=20 dB and −10 dB, each in explicitly stated 2400 Hz and 2500 Hz reference
  bands centered on the held audio carrier. These are expected reference
  powers, not measured signal energies in a particular edge window.

The −10 dB rows are power counterfactuals on the held Auto20 four-wide profile.
They do not rerun Auto at −10 dB or reproduce the earlier sixteen-wide weak
controls, whose original results remain in the compatibility record.

At most 192 statistical rows result from four admitted physical/reserve cases.
There are no stochastic draws, new cosine modes, timing trials or searches.

## A continuous cell must have a genuinely OFF intersection

Let `T=0.16 s`, gap duration `L=4T=0.64 s`, and origin interval `[a,b]` at
the gap's nominal start. Let `c` be the already-converted input-relative
clock bound from compatibility. The clock may vary within that bound;
it is not replaced by a fitted constant clock. Canonical
`fsk_timing_predict` supplies the endpoint interval. The common OFF region is

```
[ b + G, a + L(1-c) - G ],
G = effective physical D + native/input support + one sample.
```

This is the intersection over the **whole cell and all admitted clock paths**.
It is rounded inward to a contiguous integer-sample interval. The guard uses
the selected reserve's actual admitted hardware-route support. It does not
include the DATA timing base or the 2 ms amplitude ramp: that ramp lies inside
ON. Thus changing a DATA reserve does not accidentally remove that much time
from each OFF edge. A changed selected hardware route may change G and is
reported explicitly.

For calibration, the initial origin hull spans at most `2T=0.32 s`. Its common
OFF intersection therefore has approximately

```
L - 2T - cL - 2G = 0.32 s - cL - 2G
```

of samples. The theoretical block is pinned in advance to at most `33*Fs`
samples; all calibration and test intervals lie within it. A candidate's
intersection contains the calibration intersection because its cell is a
subset of the initial hull. No DATA value, acquired winner or observed energy
selects a different physical guard.

There is an important distinction between a safe OFF window and guaranteed
useful signal exposure in a wrong window. For an incorrect positive shift
`delta`, cell half-width `w`, and full clock uncertainty, its latest candidate
OFF endpoint is about `L + delta - w - cL - G`. A deliberately optimistic
abrupt-edge comparison starts signal at L. A fully settled ON comparison waits
until `L + cL + G + ramp*(1+c)`; its available overlap can be no larger than

```
max(0, delta - w - 2cL - 2G - ramp*(1+c)).
```

For a negative shift the corresponding bound lacks the end-of-gap clock term
when the gap start is the reference. The program uses exact interval/sample
endpoints for both directions. This possible `2G+ramp` region of insensitivity
must remain visible: high expected SNR cannot supply evidence from a window
with no settled ON exposure. The ramp is charged here only when predicting
ON energy; it is not an OFF guard. Even settled exposure supplies no positive
realization-level energy floor under arbitrary diffuse fading.

## Simultaneous Gaussian reference thresholds

Write the fixed reference noise covariance as `sigma² C`, with diagonal one.
For an n-sample contiguous interval define `mu=tr(C)`, `v=tr(C²)` and an upper
bound `b >= ||C||`. The reference Gaussian inequalities are

```
P(E < sigma²[mu - 2 sqrt(v h)]) <= exp(-h),
P(E > sigma²[mu + 2 sqrt(v h) + 2 b h]) <= exp(-h).
```

These follow by diagonalizing the Gaussian quadratic form and applying the
weighted chi-square bounds in
[Laurent and Massart (2000), Lemma 1](https://doi.org/10.1214/aos/1015957395).
The upper inequality is also Proposition 1.1 of
[Hsu, Kakade and Zhang (2012)](https://www.cs.columbia.edu/~djhsu/papers/quadratic-ecp.pdf).
Their assumptions matter: covariance knowledge alone does not establish these
tails for arbitrary non-Gaussian interference.

Use `H=(N+1)^2` with the pinned `N=33*Fs`. This covers all contiguous interval
choices, including adaptive queries inside that same block. Allocate separate
diagnostic levels `alpha_scale=alpha_test=0.0025`, giving
`h_scale=log(H/alpha_scale)` and `h=log(H/alpha_test)`. There is **no additional
201 multiplier** and no reuse across other blocks. These comparison levels
are not a user requirement for uniform 1% timing confidence or a production
reliability policy.

For the calibration energy and a test energy,

```
sigmaU² = Ecal / [mu_cal - 2 sqrt(v_cal h_scale)],
reject the candidate cell if
Etest > sigmaU² [mu_test + 2 sqrt(v_test h) + 2 b_test h].
```

The denominator must be positive. The two simultaneous events bound rejection
of a true zero-signal cell under the stated law. Correlation between calibration
and test observations does not invalidate the union argument. Cells surviving
the test must contribute their complete bounds to the surviving hull; retaining
one winner would discard uncertainty. OFF evidence here only eliminates timing
cells: it does not grant physical message-completion credit.

For IID noise, `mu=v=n`, `b=1`; the program reuses the canonical checked
simultaneous scale and energy helpers. For AR(1),

```
mu = n,
v = n + 2 sum_(k=1)^(n-1) (n-k) rho^(2k),
||C|| <= b = min(n, (1+abs(rho))/(1-abs(rho))).
```

The trace sum is evaluated in closed form, with elementary one/two-sample
checks. No covariance matrix is allocated. Generic AR(1) arithmetic and the
forecast formulas are ordinary long-double calculations, not outward-rounded
acceptance certificates. The native hardware/converter covariance, possible
nonstationarity and non-Gaussian input remain unqualified.

## Expected energy and conditional detection power are different outputs

For IID noise, the fraction of total real sample noise power in the two signed
reference bands is `2*bandwidth/Fs`. For normalized AR(1), the program integrates

```
(1-rho²)/(1+rho²-2rho*cos(omega))
```

over both signed bands centered at the named carrier. It does not reuse the
white-band conversion for colored noise. Consequently
`gamma=10^(SNR_dB/10)*band_fraction` is the nominal ON-signal power divided by
the marginal sample noise variance. The two exposure references give
`lambda_mean_proxy=gamma*exposed_sample_count`, under ideal constant nominal
ON power. Native signal attenuation and a particular diffuse fade are not
silently included in that proxy.

The program prints mean separation using calibration energy equal to its mean.
That comparison alone gives no tail probability. It additionally prints a
conditional bound for a **fixed realized signal** `s`, independent Gaussian
noise, and `lambda=||s||²/sigma²`:

```
P(Etest <= mu+lambda-d) <= exp[-d²/(4(v+2b lambda))], d>0.
```

To derive it, diagonalize C. The centered negative log-MGF is at most
`t²[tr(C²)+2 s'C s/sigma²] <= t²(v+2b lambda)` for `t>=0`; Chernoff optimization
gives the displayed inequality. A simultaneous *upper* calibration-energy
event bounds the random threshold by

```
Theta = [(mu_cal+2sqrt(v_cal h_scale)+2b_cal h_scale)
         /(mu_cal-2sqrt(v_cal h_scale))]
        *[mu_test+2sqrt(v_test h)+2b_test h].
```

Thus a fixed-cell miss bound is `alpha_scale + exp[-(mu+lambda-Theta)² /
(4(v+2b lambda))]` when the difference is positive, capped at one. No
independence between the two energy windows is assumed. A separate printed
required fixed lambda targets a conditional 0.01 test-miss comparison, plus
the upper-calibration event's 0.0025. It is not the probability that all wrong
cells are eliminated.

When the program substitutes a mean-energy proxy for lambda, it labels the
result **IF fixed lambda equals the proxy**. It is not an unconditional fading
bound. Deep fades, arbitrary admissible Doppler spectra and unknown local ON
energy prevent that substitution from proving diffuse timing coverage. The
recent [Ahmed et al. review (2026)](https://arxiv.org/abs/2605.09577) surveys
Gaussian quadratic forms, ratios and their numerical evaluation; only its
abstract was inspected. It does not close the modem-specific covariance or
fading-energy gaps above.

## Recorded numerical result and bounded interpretation

The coordinator ran the reviewed native calculator successfully: **457
assertions**, four admitted physical/reserve cases, and all 192 predeclared
statistical rows. The complete output is retained in
[`fast_fsk_off_timing_bound.txt`](../../_appraisal/algorithms-fastModem/fast_fsk_off_timing_bound.txt).
This was a pure mathematical run: no PCM, receiver construction or stochastic
trial occurred. The separate RF30 Auto selection also selected four-wide;
the comparisons nevertheless retained the RF0 profile as declared.

Both timing bases admitted at RF0 and RF30 MHz with a 44.1 kHz public TX floor
and selected capture floor. The 10 ms base retained 5,594 DATA-core samples;
20 ms retained 4,634. The corresponding native correct-energy lower bounds
were 0.7691–0.7701 and 0.7617–0.7621 respectively. These are the canonical
mean-energy/geometry checks, not measured decoder performance or proof that a
timing estimator achieves either base.

All four cases had physical guard **6.500258 ms**, with the independently
charged clock growth across the gap about **0.064003 ms**. The initial
320 ms hull retained 14,731 common calibration samples, or **306.895833 ms**.
Each narrow candidate cell retained a whole guarded gap of 626.895833 ms.
The simultaneous interval family had `H=2,509,059,168,001` and
`h_scale=h_test=34.542393512446863`.

The decisive comparison below uses the **settled ON** exposure reference.
“Sufficient” means its substituted fixed-energy value exceeds the derived
requirement for the conditional 0.01 miss comparison plus the 0.0025 upper
calibration event. It is neither an observed trial pass nor a diffuse fading
probability. Every row includes both timing signs, both RF cases, both
reference bands and both covariance laws.

| Candidate center error magnitude | Reference SNR | Test window | Settled exposure | Conditional sufficient comparisons |
|---|---:|---|---|---:|
| 10 ms | 20 dB or −10 dB | 10 ms, 40 ms, whole gap | 0 samples | 0/96 |
| 20 ms | 20 dB | 10 ms or 40 ms edges | 232–238 samples | 32/32 |
| 20 ms | 20 dB | Whole guarded gap | 232–238 samples | 0/16 |
| 20 ms | −10 dB | 10 ms, 40 ms, whole gap | 232–238 samples | 0/48 |

At ±10 ms, the optimistic abrupt-edge model can indicate useful strong-signal
separation, but the settled reference contains no ON samples. The physical
transition allowance therefore prevents this calculation from supporting a
10 ms timing claim. This does not show that every possible timing method is
incapable of 10 ms accuracy; it identifies the limitation of this guarded
OFF-edge argument.

At ±20 ms, only about **4.83–4.96 ms** of fully settled ON exposure remains.
Under the strong 20 dB reference, both short edge windows meet the conditional
fixed-energy comparison for IID and AR(1)(0.8), at both RF settings and both
reference bandwidths. The full-gap energy test retains the same signal
exposure while adding much more noise and scale uncertainty; it fails both
mean separation and the conditional sufficient comparison in all 16 strong
whole-gap rows. In these finite cases, larger observation energy alone does
not improve the timing discriminator.

For a concrete RF0/2400 Hz/−20 ms example, the settled IID mean-energy proxy
is `lambda=2380`. Required fixed lambda is approximately **689** for the
10 ms edge, **1431** for the 40 ms edge, and **10,144** for the whole gap.
The AR(1) band-normalized proxy is approximately **12,716**, with corresponding
requirements **3161**, **5182**, and **28,575**. The different proxy energies
follow from each covariance law's explicit reference-band fraction; they are
not measurements of different channels. The favorable rows print conditional
miss upper bounds rounding to 0.0025, dominated by the calibration-event term.
Those values are not measured error rates or outward-rounded floating-point
probability certificates.

The −10 dB counterfactual fails even the mean-separation comparison for all
settled-exposure cases. It remains a power-level comparison on the held
four-wide Auto20 profile, not a rerun of the earlier sixteen-wide weak
acquisition controls. Neither this failure nor the favorable strong rows
establishes performance for another waveform, noise law or fading realization.

The useful finding is therefore narrow: **a 20 ms base passes physical
admission and warrants further work on short OFF-edge windows at the strong
default reference**, while the whole-gap test and the settled 10 ms argument
do not supply the same evidence. No default was changed by this run. Initial
hull coverage, preservation of every surviving continuous cell, elimination
across the full candidate family, actual realized edge energy, native
converter covariance and repeated-block accounting remain unresolved. The
native output itself preserves `diffuse_timing_coverage=unqualified` and
`native_converter_covariance=unqualified`.

## Reproduction and acceptance state

Build this retained calculation through the explicit Fast appraisal entry
point, which links the canonical `datapump_fast` and `datapump` libraries and
adds the private `src` include directory. The expected commands are

```
./_appraisal/algorithms-fastModem/build.sh build test_fast_fsk_off_timing_bound
build/fast-appraisal/test_fast_fsk_off_timing_bound
```

At author handoff the C++20 syntax check passed. Independent source/math review
found no substantive blocker after explicit ramp/clock mapping, operator-bound
notation and weak-power counterfactual labels were corrected. The subsequent
coordinator execution used `local-evidence/test_fast_fsk_off_timing_bound`
against the native archive. The author subsequently parsed the retained
output to check its row counts and comparison categories, without rerunning
the calculator. The recorded checkpoint is:

| Artifact | SHA-256 |
|---|---|
| Calculator source | `6ee5c71ebf8791658122c312bcd3fe7982cbb3e6130b8da21abbe391e458441a` |
| Linked `build/dev/libdatapump_fast.a` | `774faf3c696dcac1d4eb7ff394146a4c160fb9a75adb28edc0a30f3faf8a9db6` |
| Executed calculator | `bcf79d55bf46cd194d79abe29b25e9758efee126e7309ba42cc70cd21a290532` |
| Complete retained output | `3dde6420dded060f4c93baf8e6fa76f14d4e6669c0023f007429b8e9d320b5b1` |

The native archive/executable bindings came from
`local-evidence/fast-fsk-off-timing-hashes.txt`; the retained output hash was
checked directly during this note update. These hashes bind this calculation,
not a later production binary or a complete receiver qualification. The full
theory table and its cited derivations remain research material.

The output must retain rejected physical/reserve cases, empty/unsupported
interval failures and the distinction between optimistic mean separation,
conditional fixed-energy power and unqualified diffuse/native coverage. A
useful conditional result may justify a bounded implementation or observation
check; a weak sufficient bound does not prove FSK modulation impossible. This
note and its small reproducer are retained theoretical research material.

## Existing-calendar projected OFF pooling discriminator

The later unknown-input, four-wide, None, −10 dB/2500 Hz seed-503 control
acquired the correct neighborhood but did not recover DATA or complete. Its
70 published intervals all contained zero-effect truth and retained a width
of 3,840 ticks, exceeding the usable diameter from the 961-tick timing radius.
The explicit ideal-ON reference previously passed the matched weak control;
that result does not qualify unknown-input timing. The original failure is
`local-evidence/fast-fsk-unknown-4wide-minus10-503.txt` and remains unresolved.

The new pure source
[`fast_fsk_off_pool_bound.cpp`](../../_appraisal/algorithms-fastModem/fast_fsk_off_pool_bound.cpp)
predeclares one bounded discriminator, with no PCM or receiver construction:
four tones at 62.5 Hz spacing and 6.25 baud, None, raw 48 kHz,
−10 dB/2500 Hz, a fixed 40 ms edge window, and truth-offset probes ±20/40 ms.
It uses the actual public schedule and canonical physical compatibility.
The first 32 seconds provide eight known-tone right edges and seven left
edges. Every aggregation prefix is evaluated. The extra lookahead allowance
is the existing maximum two-symbol timing hull; no DATA history is enlarged.
Each row reports publication time and the age of the earliest DATA so that a
late useful threshold cannot silently recover discarded history.

The reference sums orthogonal projection energies on disjoint edge slices,
without coherent phase accumulation between gaps. Right edges use rank two
per edge. Left edges use the joint four-tone rank-eight span; selecting a
favorable DATA tone independently at every edge would require a different,
explicitly counted family. The finite-window projectors are mathematical
orthogonal projectors in this screen, not constructed or numerically bound
native projector instances. A successful result would still require that
separate component binding.

For each side and prefix, the program counts the integer anchor cells whose
entire collection of windows fits in the predetermined `33*Fs` block. It sums
those counts over all 15 fixed shapes. This is a concrete finite-family union
bound; duplicate operators may be counted more than once. The older `(N+1)^2`
comparison is used only after verifying that it dominates this explicitly
counted **noncontiguous** family. A contiguous-window receipt alone would not
authorize pooled gaps. The four truth offsets are evaluation probes, not
additional searched configurations. The calculation searches one declared
CFO and one edge length. Its probability allocation is `.0025` for this
entire pooled family, not once per prefix or candidate. It assumes perfectly
known noise scale, so it spends no scale-estimation event and cannot inherit
an unknown-scale operating claim.

For fixed mean and IID real Gaussian noise, the pooled statistic is
`chi_square_r(lambda)`, where `r` is the sum of real ranks and
`lambda=||P*s||²/sigma²`. The source uses the conservative central threshold

```
h >= log(H/.0025),
q >= r + 2*sqrt(r*h) + 2*h.
```

It computes a lower rejection-power bound from the noncentral lower-tail
inequality already derived above, and an upper rejection-power bound from

```
P(X>q) <= exp(-t*q) * (1-2*t)^(-r/2)
           * exp(lambda*t/(1-2*t)),  0<t<1/2.
```

The optimizer is only a numerical proposal; the full logarithmic expression
is enclosed by checked interval arithmetic. Logarithms use a positive
atanh series with an explicit geometric remainder. Negative exponentials use
the rigorous upper bound `exp(-a) <= (1+a/2^20)^(-2^20)` with outward-rounded
squaring. No unqualified libm error bound or exact-CDF claim is introduced.
Bounds straddling the diagnostic 95% comparison are reported as inconclusive;
failure of this sufficient bound is not a physical impossibility result.
Even individual offsets meeting that comparison would not prove contraction
of every wrong cell or a joint two-sided timing-success probability.

The two exposure references are abrupt nominal ON and fully settled nominal
ON after the declared support and ramp. Both substitute **full nominal
constant-power energy captured by the projector**: `lambda = samples/96` at
this C/N0. This is an optimistic conditional reference, not an observed edge
energy, a finite-carrier phase bound, a diffuse realization floor, or a
promise of actual projection retention. Each row also removes the largest
edge contribution. A zero-edge-energy control retains only the allocated
central rejection probability. All right boundaries begin on tone zero;
that tone's fade can eliminate their information even while other tones
remain usable. Left-tone energy is not inferred from that fact.

Historical windows use the same anchored variable-clock Lipschitz corridor;
they do not assume independent clock errors or fit a constant drift. None has
zero declared clock, while separate variable-sign 100 ppm geometry controls
check the propagation rule without adding a 100 ppm waveform case. A future
colored-noise component must use the actual projected covariance, including
cross-covariances of overlapping support. Direct projections confined to an
OFF window add no convolution halo; a narrow streaming filter would add both
support and covariance. No surviving OFF test proves path support containment,
permits subtracting the physical guard, or credits physical quiet.

Recent noncoherent work reinforces the distinction between processing gain
and model validity. [Gómez-Vilardebó et al. (2024)](https://ieeexplore.ieee.org/abstract/document/10436069)
study Doppler uncertainty with non-fading soft-decoder metrics.
[Jia et al. (2025)](https://arxiv.org/html/2502.17897v1) derive magnitude-based
energy/amplitude detectors for constant-envelope signals in Gaussian noise.
Neither supplies universal diffuse-boundary coverage. The sliding-hypothesis
MFSK experiments of [Lidström (2025 issue; online 2023)](https://ieeexplore.ieee.org/document/10049248/)
support investigating accumulated public training information, while their
channel benchmarks do not certify this timing interval. If the existing
calendar remains insufficient under a justified tighter calculation, a public
training extension would be a separate protocol, compatibility and cost
decision; the current calculation changes neither the waveform nor history.

This pooled discriminator remains **unexecuted**. Its strict syntax check
passed, but independent source review had not been received when the user
stopped further weak-signal campaigns and historical-search work. No numerical
table, communication result or operating qualification follows from it. The
source, derivations and references remain retained research; the earlier
forecast and all its recorded scientific values remain intact. No further
refinement or execution is planned under this stopped assignment.

## Dominant-path acoustic timing and weaker reflections

The retained diffuse limits concern unknown distributed path energy. A
stationary dominant path and one weaker reflection provide a different
discriminator for a receiver fault. With normalized direct amplitude and
reflection amplitude `a < 1`, a settled tone at frequency `f` has complex
gain `1 + a exp(-i 2π f τ)`. Its squared magnitude is at least `(1-a)^2`
for every phase. At `a = 0.45` the bound is −5.19 dB. A 5 ms reflection
overlaps the previous symbol for about 16% of a 32 ms symbol, before other
timing uncertainty and converter support are charged. This bound does not
apply to multiple reflections by limiting each one individually. Their
combined amplitude can cancel the direct path on particular tones.

In an ideal full-symbol complex projection at exact timing and tone spacing
`1/T`, an orthogonal wrong bucket gets at most `2aτ/T` in amplitude from the
two delayed symbol segments. The current segment's cross-tone integral is
the negative of the omitted edge integral, and the previous segment spans
only the edge. The correct bucket is at least `1-a`, since the delayed
signal has amplitude `a` throughout the window. For `T=32 ms` and `a=0.45`
these loose bounds give wanted-to-competing power ratios of at least 15.3
at 5 ms or 3.8 at 10 ms under the idealized assumptions. The physical finite
window includes ramps, filters, clock and spectral uncertainty, so these
ratios do not replace its admission certificate.

With the current four-tone format and a strong direct path, a 10 ms, 0.45
amplitude delayed copy reproduced the first-cycle Reed–Solomon failure at
44.1 kHz native input and −75 ppm with zero added noise. With declared
delay None, the estimator treated energy from the echo at the left of the
OFF gap as impossible in every timing cell. The first cycle then contained
2048 neutral log-likelihood values. A matched direct path completed. In a
separate 3 dB broadband-noise control, a blanket 3 ms guard resulted in
1504–1632 neutral values even without an echo. A longer guard alone can
resolve the contradiction and simultaneously remove the timing information
needed to keep the clock qualified. These are deterministic diagnoses of
the estimator, with no inferred frequency of either outcome in a room.

The design distinction is between positive public timing evidence and
absence. The former can use the known ON word and the maximizing path,
subject to the timing and DATA geometry bounds. The latter must still
charge causal delayed support and score physical quiet from independently
qualified input. [Schmidt et al. (2024)](https://ace.czasopisma.pan.pl/Content/133211/PDF/11-4763-J.Schmidt-sk-new.pdf)
observed that guard intervals make energy detection robust to a displaced
analysis window in shallow-water MFSK. In a different in-motion towing-tank
geometry, known pilots gave lower BER than alternative timing and Doppler
probes. Neither experiment qualifies indoor delay, a particular score
threshold, or the Fast receiver's physical quiet policy. [Czapiewska et al. (2024)](https://doi.org/10.1109/ACCESS.2024.3385441)

The raw 44.1/48 kHz four-tone model at 100 ppm retained timing radius about
2.02 ms with the normal DATA pair margin at 10 ms of causal support. A
strong-signal OFF fit could still retain radius 2.437 ms. Shortening the
prospective timing reserve did not change that observed radius. In the
covering construction, let `E` be the DATA radius in samples, let `δ` be
the maximum clock motion from the group midpoint to either end, and take
midpoints of equal pieces of the measured interval of width at most
`2(E−δ−1)`. Rounding those midpoints to input ticks still places one aperture
within its certified radius of the physical trajectory. Every other
aperture can only veto or lower a signed bit decision. The wider projection
retains wanted energy for physical OFF and presence scoring even when it
has insufficient pairwise separation for DATA. It uses the actual
fixed-window quiet statistic and the full causal guard. The independent
DATA bank can add presence vetoes. [Integrated validation](../../docs/validation.md#fast-acoustic-fsk-echo-recovery).

At 22 ms of full causal support, a near-best-case calculation reserved one
native sample of epoch error and charged no elapsed clock holdover to the
DATA aperture. Native 44.1 and 48 kHz 2-FSK retained fully settled cores of
only 4.65 and 4.58 ms. The wanted bound was 0.991 and the competing bound
was 0.759 and 0.766, respectively, failing the required wanted-to-competing
ratio of 3. At the same inputs four-tone competing bounds exceeded 0.94.
In an ideal rectangular core of duration `T_c`, normalized adjacent-tone
coupling is `sinc²(Δf T_c)` with `sinc(x) = sin(πx)/(πx)`. Increasing
spacing improves discrimination for an available core. At 4.58 ms even
the ideal 3:1 comparison would need about 120 Hz spacing and remains
conditional on having those samples after timing and delay guards. A
native static aperture calculation kept 31.25 baud and screened wider
two-tone spacings at 22 ms with 100 ppm clock difference, 0.5°/√s phase
diffusion and both raw input rates. At 125 Hz the DATA projection passed
with one sample of epoch error (roughly 0.02 ms) and failed at 0.52 ms.
At 250 Hz it passed at 1.02 ms (`R≈.975, C≤.205`) and failed at 1.52 ms
(`C≥.565`). The independent wanted-energy check for the quiet aperture
passed at these test points for all three spacings. The wider spacings
improve isolation within the existing symbol. Actual tracking precision,
physical completion, supported frequency ranges and reception would require
separate qualification with the wider tones.

The 250 Hz same-baud native comparison used the matched 22 ms reflection at
45% of direct voltage, 48 kHz raw input, −75 ppm clock and 0.004 RMS noise.
The standard symmetric echo retry widened the interval beyond its
two-symbol OFF search. Limiting the acquisition expansion to earlier
arrivals, as the declared-delay acquisition already does, let the current
OFF evidence retain 242 cells across 5.042 ms. The timing radius at the end
of the first group was 2.621 ms. The widest certified single quiet aperture
had 2.221 ms radius, with only 10 raw samples left. Even a zero-length core
would allow at most about 2.29 ms before charging further clock drift.

A guarded-sync variant kept the DATA calculation running independently of
that quiet failure. At most three DATA apertures covered each group. The
matched burst scored all 2,048 coded bit signs exactly. Timing radius during
DATA stayed at 2.600–2.621 ms and later reached 4.617 ms without a new
timing observation. A 44.1 kHz/+75 ppm holdout scored the same 2,048 signs
exactly and retained a 2.573–2.595 ms active radius. The larger measured
single-core consume time across both cases was 0.078 s, and the maximum
after lock was 0.006 s. There was no modeled backlog. Charged workspace was
under 39 MB. Neither run released a file. A future multiple-center quiet
calculation would have to cover the full clock interval, pass the absence
test at every applicable alignment, and credit only their common observed
sample range. Overlapping successive scoring windows can preserve
contiguous coverage. The shared OFF reference would need an independent
physical support check and simultaneous noise calibration.
The private DATA fixture binary had SHA-256
`8dff9e350846cc11b5ddc8c19879a640a8db14a77b77de068c5e9f1aae53629b`.

A subsequent private receiver tested the overlapping construction. Each
two-group observation froze the timing family and referenced eight earlier,
disjoint cores in the common physical OFF interval. The raw-power alarm
used eight-millisecond cores, so it kept the existing bound on reference
departures per hour. The matched tone and rank statistics used the same
approximately 2.6 ms projection shape in the reference and the observation.
Every covered alignment had to score absence. Each accepted pair appended
only new contiguous samples within the definitely observed intersection and
after the full echo guard.

The matched 22 ms, 45%-voltage echo controls passed at 48 kHz/−75 ppm and
44.1 kHz/+75 ppm with 0.004 RMS white noise. In two matched variants the
source transmitted through a 10.752 s fade from −20 to −27 dB and then
returned to the original level. All four runs recovered the 2,048 coded
signs exactly and delivered the exact authenticated file. Physical
completion occurred 7.143 s after the last echo with the noise still
present. Each used at most four quiet apertures and five overlapping
suffix appends. Across one-core runs, the maximum consume call was 0.082 s
and the maximum after lock was 0.009 s. There was no modeled backlog and
charged workspace stayed below 39 MB. These are tests of the private
250 Hz two-tone geometry and the stationary reflection and fade model.
A separate 48 kHz/−75 ppm replay with the same fade recovered 384 exact
authenticated bytes in 13 intervals and 1,664 positive DATA groups. It
processed 1,539.22 s of input with no erasures, wrong signs or stale timing,
and scored completion 7.143 s after the final echo. The private overlapping
fixture binary had SHA-256
`28eb93a6177d36d38fd8fa3e4813399028dd983e1058c0c2f3cdc0be1c0d71f9`.

Two further native cases used independent, zero-mean Gaussian rays with
equal mean power, 0 and 22 ms path delays, and 0.5 Hz Doppler width at
48 kHz/−75 ppm and 0.004 RMS white noise. The ordinary explicit delay and
Doppler declaration failed preflight because its acquisition guards left
no observation core. A private nominal zero-delay acquisition admitted
the Doppler width and carried it through the 22 ms DATA and quiet projection
certificates. Seed 72317 recovered the exact authenticated file, with one
neutral LLR and no wrong signs, and completed 7.143 s after the tail. Seed
71101 never acquired and released no file. All projections admitting at the
declared Doppler width is insufficient while startup can miss a diffuse
arrival. These two exploratory cases support continued research into
acquisition and do not qualify a new operating profile. The diffuse
fixture binary had SHA-256
`905817dd6df320ae0edc0634247704843cf749ad1b8a21b36eb5f7f4f9ae7a80`.

[Lidström (2024)](https://doi.org/10.1121/10.0025130) measured joint
time/Doppler synchronization and noncoherent decoding in replayed and real
shallow-water channels. Its hypothesis tree and signals differ from this
bounded, already-acquired Fast calendar. For the separate presence problem,
the adaptive-subspace constructions of [Orlando, Ricci and Scharf (2021)](https://arxiv.org/abs/2107.02235)
explicitly model signal-free secondary data and a shared covariance shape.
Reusing a common OFF reference across timing apertures therefore needs a
model for covariance and simultaneous decisions. It cannot be justified as
independent new evidence at every aperture.

More alignments cannot improve an aperture's frequency separation. A
deterministic long-delay nuisance experiment with an independently supplied
5.5% aggregate delayed-voltage limit worked on a 10 ms discriminator, but
the received public word alone supplies no such channel bound. That oracle
experiment therefore established a possible alternative for an independently
measured model and no additional operating envelope.

Doubling the symbol duration to 64 ms is a separate candidate for long
delay support. A finite-window calculation used the same 31.25/62.5 Hz
tone spacings, raw 44.1/48 kHz hardware, 100 ppm nominal clock difference,
0.5°/√s declared phase diffusion, 22 ms causal support, and the existing
0.4 ms ramp and converter envelopes. At an aperture radius of about
12.02 ms, the 64 ms symbol leaves a 12.58–12.65 ms settled core. Four-tone
`R≈.987, C≤.610` and two-tone `R≈.987, C≤.072` both pass DATA geometry.
At an aperture radius of about 14.02 ms, the settled core shrinks to
8.58–8.64 ms. Four-tone `C≈.79` and two-tone `C=.346–.351` miss their
ordinary pairwise gates. This motivates separate timing and DATA apertures
if a slower profile is qualified. A different wire symbol clock needs an
explicit peer identity, generalized sample and synchronization calendars,
and fresh physical completion and work measurements.

A private native counterfactual used 15.625 symbols/s at the existing
62.5 Hz two-tone spacing, a 40 s settling tone, 0.4 ms ramps and separate
22 ms DATA and quiet apertures. It recovered exact authenticated bytes over
a 229.376 s coded interval with a 45%-voltage 22 ms echo and RMS broadband
noise of 0.0002. The native 44.1 kHz/−75 ppm and 48 kHz/+75 ppm captures
each confirmed about 7.146 s of physical quiet after the last echo. In the
latter, 12 groups continued under attenuated gain for 21.502 s and resumed
at the original level. All 12 retained public sync and DATA presence with
zero payload erasures. The matched RAW 48 kHz/−75 ppm run at RMS noise
0.004 also recovered exact authenticated bytes with zero erasures and
scored 7.146 s after the echo. One physical core spent at most 0.086 s in
one call and 0.009 s after acquisition, with no modeled input backlog and
less than 39.31 MB of charged receiver workspace. These cases establish
feasibility under their private 64 ms wire identity. The user selected
the 31.25-baud operating modes for this revision.

Other acoustic geometries can have significantly longer tails or a delayed
arrival stronger than the earliest one. Shi et al.'s 18 kHz-class corridor
measurements contain both effects, including significant path spans near
50–94 ms. The different carrier and space limit transfer of their measured
numbers to the modem. [Shi et al. (2023)](https://personalpages.surrey.ac.uk/w.wang/papers/Shi%20et%20al_PhysicalCommunication_2023.pdf).

## Valid-symbol absence under changing noise power

### Active acoustic non-symbol signaling

An active non-symbol waveform can supply a positive observation of a guard
or terminal interval. Linear superposition still leaves the old DATA echo in
the observation. Its support must be charged or its contribution estimated.
The known guard sequence in [Huemer, Hofbauer and Huber](https://arxiv.org/abs/1001.1298)
illustrates estimation from such an interval in an OFDM system. The
[phone channel-sounding study by Lan et al.](https://arxiv.org/html/2512.10778v1#S4.SS1)
used much longer chirps and a two-way exchange. It does not certify an acoustic
FSK speaker or microphone response. [Harris's finite-window analysis](https://www.mit.edu/~gari/PAPERS/FOURIER/HarrisWindows.pdf)
and the [matched-subspace detector analysis](https://doi.org/10.1109/78.301849)
give separate tools for bounding leakage and identifying a known waveform.

A bounded native experiment used two distinct 32 ms public noise words with
77 reproducible random phases on carriers from 5.000 to 7.375 kHz and 1.25 ms
cosine edges. The recurring word occupied the first of four existing OFF
symbols and left a 96 ms interval for independent reference samples. The
terminal word repeated for 10.752 s. The DATA constellation, period and code
calendar were unchanged. The experiment used a private peer identity.
Ideal finite-window measurements at 44.1 and 48 kHz gave a maximum recurring
autocorrelation of 0.103 over 2–22 ms and leakage equivalent to 0.0153 of a
unit-amplitude FSK tone over 9.33 ms. The 16 canonical converter comparisons
at ±75 ppm retained at least 0.99968 template coherence. These measurements
used the digital waveforms and converters without speaker and microphone
response bounds.

The native matcher detected both arrivals in all 24 paired cases with 5,
16 or 30 ms delay and 10% or equal voltage, and all three arrivals in two
additional colored-noise cases. It rejected white noise, FSK alone, unrelated
noise in the guard band and comparable overlapping distinct guard words.
The maximum pinned call was 1.32 ms with about 1.03 MB of matcher workspace.
A detectable guard still needs an independently established transfer bound
before it can constrain timing near the FSK tones. An absent guard can be
caused by a device passband and supplies no timing observation.

For terminal observations, a separate 385-tap Blackman low-pass filter
protected the FSK check from the guard band. A discrete response screen at
44.1 and 48 kHz found at least 75 dB attenuation from 4.995 to 7.380 kHz and
less than 0.002 dB departure from unity at 3.950–4.050 kHz. The discrete
frequency screen does not cover nonlinear products or all transition
skirts. The receiver required two terminal matches per public group and
independent FSK projections against a previously measured noise scale.
Adjacent accepted groups were used as overlapping physical observations.
Only the newly covered portion of their common observed range contributed
to the six-second completion requirement.

The integrated private recurrent-and-terminal design recovered the exact
authenticated source in both late 16 ms echo replays. Scoring completed
about 6.25 s after the last DATA echo while the terminal noise was still
playing. The matched simultaneous-terminal-and-FSK controls faded the
continuing DATA from −20 to −27 dB over 10.752 s. All 12 affected public
groups vetoed terminal completion, both transfers eventually authenticated,
and both final completion ticks matched their own control. The prototype
erased 416 first-cycle LLRs in each mixed case. A 45% echo at 16 ms plus a
negative 13% copy at 7 ms completed when introduced during DATA. It failed
before DATA when both echoes were present initially. A 385-tap crossover
with 20 dB guard-band loss still completed the weaker late-echo case while
the noise was playing, with 512 erased LLRs. About 72 dB guard-band loss
erased all DATA even on the direct path. An 8 ms additional guard-band
delay on the late-echo input reproduced 53 stale groups and 54 conflicts.
These tests establish a value for active terminal observations and a
failure mode for making DATA timing depend on the sideband.

A second private native comparison placed 41 random-phase tones from
3.4375 to 4.6875 kHz inside the first 32 ms of the recurring 128 ms gap.
The receiver excluded that slot from the OFF projection and retained the
following three reference slots. It did not infer a DATA time from a
sideband arrival. At 48 kHz/−75 ppm with a late 16 ms, 10%-voltage echo,
the full-level word and the unmodified schedule both recovered all 2,048
soft bits and completed 6.252 s after the final DATA echo. With the same
receiver mask and the marker absent, all DATA bits were neutral. The
remaining pure OFF observations had lost the early boundary constraint
needed for a usable DATA aperture. At 44.1 kHz/+75 ppm, the ordinary direct
0 dB case recovered exactly while the full-level, on-time in-band trial
erased all 2,048 bits. At 20 dB, attenuating the marker to 2% voltage or
delaying it 24 ms also erased the full DATA block. Thus neither this
placement nor the earlier separate-band prototype qualified a recurring
replacement. The principle of known non-symbol occupancy remains useful
when protected reference support and device response are established.

The production transmitter uses the terminal word alone. On the same late
16 ms echo input, a 385-tap crossover delayed the terminal band another
8 ms while keeping its sampled passband response within about 0.003 dB.
The receiver recovered every payload decision and scored absence 6.241 s
after the last DATA echo. A second crossover removed 69–81 dB from the
terminal band. It suppressed all terminal matches while the ordinary
observer recovered the exact source and completed after 7.148 s. These
linear filters isolate passband and group-delay sensitivity from other
loudspeaker effects. In particular, they do not bound clipping or harmonic
products.

The cold 16 ms/+0.45 plus 7 ms/−0.13 acquisition failure measured a
3,082-sample bilateral search at 48 kHz against a 3,072-sample cap. The
initial acquisition reference could be at a delayed arrival, so the wider
physical test needs the added search support on the earlier side. The
bounded causal search produced an independently verified OFF fit with a
2.621 ms half-radius inside 4.021 ms available. At −75 ppm/48 kHz with
0.004 RMS white noise, all 64 DATA groups qualified without erasures. The
isolated 44.1 kHz/+75 ppm run with noise limited to 600–7000 Hz also
qualified and contained the actual origin. A moving channel can invalidate
an already contracted timing fit in either direction, so later recovery
keeps the bilateral search.

The historical OFF reference alone gave a false early physical completion
when the entire input fell 60 dB during overlapping DATA and terminal noise.
It accumulated credited time with only 12 of 13 intervals received. The
file remained withheld. The final detector uses a fresh, physically
guarded OFF sample independent of the ON checks for both the original and
filtered apertures. It additionally vetoes concentrated tone energy
relative to the simultaneous filtered full-window energy. The matched
control with this decision recovered all 13 intervals, with 294 neutral
soft bits and no wrong signs, and completed 6.251 s after final DATA
propagation. The scale-invariant veto is an engineering discriminator on
these tested paths. It is not a distribution certificate for arbitrary
colored noise or gain changing within a symbol. [Native validation](../../docs/validation.md#recognizable-terminal-noise-for-acoustic-fsk).

Two 2026 measurements qualify the design trade-off for still longer
reflections. Alldritt and Braun observed lower error rates for cyclic-prefix
OFDM than for BFSK across their air, water and steel tests, using different
ultrasonic transducers and waveforms from Fast's 4 kHz audio path. Their
reported comparisons do not supply a measured room impulse-response bound.
Wang et al. used an LFM preamble and a finer interference model to improve
underwater OFDM-MFSK in a field trial. That receiver estimates a channel
response and fits interfering carriers jointly. For Fast, these support
investigating explicitly estimated interference if delayed DATA occupies
too much of the 32 ms symbol. They provide no basis for treating a
terminal-band arrival as a reliable estimate of DATA-band propagation.
[Alldritt and Braun (2026)](https://doi.org/10.3390/electronics15081717),
[Wang et al. (2026)](https://doi.org/10.1121/10.0046651).

### Clock holdover and a separate quiet aperture

Using six seconds as a combined DATA and quiet clock allowance can admit
exact DATA while losing quiet before six seconds of observation have been
credited. The last useful OFF fit can precede the end of DATA. The receiver
then pays the forward support guard and processes complete noisy two-group
decisions. For the wider-clock route, the separate presence bank adds
six seconds of clock drift and four maximum public-group periods to the
certified DATA aperture. One group covers the time from the last OFF fit to
the end of DATA, one covers the support guard and alignment, and two cover
rounding to a complete noise decision. Each group is at most 0.896 s. The
receiver still checks the predicted interval and observable PCM at runtime.

This calculation does not let the direct-path quiet aperture carry through
an arbitrary echo change. At the tested 400 ppm Short 4-FSK and 500 ppm
Short 2-FSK bounds, the qualified direct quiet half-apertures were 10.280
and 11.836 ms. With 10 ms delayed support and about 2.22 ms converter
support, a nonempty settled core in a 32 ms symbol limits the half-aperture
to about 8.3 ms before further margin. The 4-FSK DATA bank also failed its
separation check in the tested 10 ms geometry. A single fixed projection
cannot retain the same quiet support through that change. Tighter measured
timing or separate tiled quiet statistics would require new evidence.
[Clock holdover validation](../../docs/validation.md#separate-fsk-apertures-for-larger-clock-error).

Native 4-FSK finished with a steady broadband postamble still present at
nominal receive carrier power. An abrupt step needed an OFF-reference
rebuild and increased measured completion time in the matched echo replay.
In a different replay, continuing above-floor FSK through a 10.75 s gain
fade retained positive structured activity and finished only after the true
end. Power envelopes alone are ambiguous. Independent broadband noise gated
to the public ON times produced high absolute DATA projection scores and
blocked completion, even without an encoded word. [Native completion checks](../../docs/validation.md#acoustic-fsk-completion-in-noise-and-during-a-fade).

For a known orthogonal projection `P` of rank `r` over `N` real samples,
`||P y||² / ||y||²` has distribution `Beta(r/2, (N−r)/2)` under fixed
spherical Gaussian noise. The ratio is invariant to a common local scale.
For a deterministic present tone, the numerator and complementary projected
energies divided by noise variance are independent noncentral chi-squares.
A physical wanted-energy bound supplies the lower bound on the numerator
noncentrality and the corresponding upper bound on the leaked signal in the
complement. A receiver can consider both a positive test and a lower-tail
exclusion test at a supported local signal level, with an indeterminate
region between them. This avoids equating a failed positive test with
absence. All configured timing cells, expected sync positions and possible
DATA tones need to be counted. Correlated noise or gain changes within a
window need measured covariance bounds or a separate applicable model.
A fade that removes observability at the local signal level limits any
finite-sample completion test. [Scharf and Friedlander (1994)](https://mountainscholar.org/items/06a68de8-560b-47ac-93a8-c9839b17aab3).

### Continuous same-band recurring 4-FSK training

The four active FSK frequencies at nominal 4 kHz advance by 126.5,
127.5, 128.5 and 129.5 cycles over each 32 ms symbol. Thus a known
continuous-phase word has one common starting phase on the nominal time
grid. When FFT or symbol-interior fits instead allow an independent unknown
phase per tone, a common timing shift can be absorbed into those gains.
The transitions, which include previous-symbol echoes, must supply the
timing evidence. A suppressed earliest path still leaves an ambiguity
between the transmit epoch and path delay.

Existing CPM research supports joint estimation from known waveforms.
Hosseini and Perrins study it in AWGN. Wang and Liu include channel and
oscillator estimation and optimize the sampled training waveform. Liu,
Guan and Chui found that flat-channel training design could perform poorly
in frequency-selective channels. Their complementary construction uses a
different modulation and two sequences. A separate 2026 phone study found
substantial channel and device dependence across more than 11,000 acoustic
transmissions. None of these results sets a Fast threshold or a room delay
bound. [Hosseini and Perrins (2013)](https://arxiv.org/abs/1310.0757),
[Wang and Liu (2021)](https://doi.org/10.1109/TCOMM.2021.3111608),
[Liu, Guan and Chui (2019)](https://doi.org/10.1109/TVT.2018.2867680),
[Putz et al. (2026)](https://doi.org/10.1145/3779439).

A private native test based on `597fe566` filled the four recurring OFF
slots with tone indices `3, 1, 0, 2`. The existing eight sync slots and DATA
duration were retained, with continuous phase through the twelve known
symbols and into DATA. A bounded one- or two-path fit used public samples
after the first guard symbol. Three separate sync symbols checked the
result. The test kept the same DATA amplitude for its primary comparison.
Filling all four slots increases the recurring group's energy by about
0.67 dB before edge ramps. The equal-energy control scaled all active
samples by `sqrt(24/28)`.

The active prototype and the same fitter on the quiet waveform each
authenticated the native coding cycle at −6 dB reference-band SNR in the
direct and late 16 ms/10%-voltage cases. The active equal-energy control
also passed. The current complete native quiet path erased the coding
cycle in these particular −6 dB fixtures. The additional training's own
sensitivity benefit is therefore unresolved. At higher SNR the candidate
also recovered the cold 16 ms/+45% and 7 ms/−13% two-reflection sample,
and a colored-noise clock-drift case, with zero wrong signs. These are
sampled codeword outcomes. Release after physical completion was outside
the prototype scorer. The existing acquisition passed into the fitted
path when the first recurring group kept its OFF slots. It could not
qualify that group's active replacement in the direct 0 dB control.

At 48 kHz/−75 ppm, a late 16 ms path at twice the direct voltage exposed a
hard first-path dominance rule in the prototype. That rule rejected 54 of
64 public groups and erased 1,728 soft bits while the operating receiver
recovered the file. Allowing a stronger delayed term, with the same bounded
search and withheld sync samples, accepted all 64 groups. It authenticated
with seven correctable wrong-sign bits and zero erasures. The epoch error
was at most 0.5 ms in this fixture. It remains necessary to keep timing
ambiguity when competing causal fits are equally plausible.

Eight observed windows in each holdout illustrate the difference between
pilot detection and physical absence. The sampled terminal and blocked
terminal produced no pilot positives and maximum DATA-tone concentration
between 0.067 and 0.162, after searching eleven starts and the public DATA
slots. A second real coding interval stayed pilot-positive through a 60 dB
common gain drop and a strong 16 ms reflection, with DATA concentration
between 0.781 and 0.986. A narrow interferer gave no pilot positives and still
produced DATA concentration between 0.589 and 0.775. It must be treated as
ambiguous by an absence test. These are finite sampled discriminators.
Larger timing and interference classes and their false-completion rates
remain unqualified.

### Recurring broadband guard with a separate DATA-band input

A second native trial filled all four recurring OFF slots with the
5.000–7.375 kHz terminal waveform and sent the 48 kHz/−75 ppm sampled
input through the same centered 385-tap 4.5 kHz FIR as its filtered quiet
control. An unfiltered quiet run provided the current operating baseline.
The receiver took no timing information from the guard band. With a late
16 ms/10%-voltage reflection and 0.004 RMS noise, all three decoded exactly.
The unfiltered receiver scored completion 6.253 s after DATA. Both filtered
receivers scored it after 7.152 s through ordinary absence. In the direct
0 dB case all three recovered exactly with the same effect on completion.

Under a matched symmetric limiter at 0.14 of full scale, the full-level
guard raised wrong-sign decisions from 7 to 68 relative to filtered quiet.
Both decoded exactly after FEC. At quarter voltage, the guard matched the
quiet control's seven errors and approximately 9.84 s completion. At 0.08
of full scale, the quarter-voltage arm again matched the filtered quiet
control, including its missing physical completion. The full-level arm
gave 124 wrong signs and 1,298 erasures. A separate ultra-quiet draw using
approximately 0.000003 RMS noise favored the full-level guard. It recovered
after 576 erasures and completed 20.591 s after DATA while the quiet arms
remained pending. These are conditional observations from the one fixture
seed `122075` with the same nominal DATA amplitude.

The FIR changes the noise distribution even before nonlinear clipping.
For iid input, summing the squared autocovariance from its actual taps
gives a variance gain of 0.184819 and a lag-one correlation of 0.944682.
The energy of a 384-sample window has moment-equivalent degrees of freedom
`(tr C)^2/tr(C^2) = 72.325`. Its variance is 5.309 times the equal-variance
independent-sample prediction. The current timing and OFF-reference alarm
thresholds therefore need new calibration or bounds for this route. A lower
guard level helped the limited tests and also reduces guard observability.

### Why a tight OFF timing bound can still erase DATA

The native 48 kHz Short 4-FSK live diagnostic reported 25 timing-erased
groups and 27 conflicts despite a 0.164 ms displayed uncertainty and a
4.021 ms budget. The displayed uncertainty is the current timing hull. The
budget belongs to the wider presence projection. An empty OFF survivor set
invalidates the timing reference even if the inherited hull remains tight.
The old DATA path erases the complete group before evaluating its DATA
projections. The narrowed displayed hull therefore cannot establish that
earlier groups had usable timing or that their symbols were indistinguishable.

Native matched 48 kHz replays against `597fe566` began with qualified D16
timing and then added a delayed path for 31 seconds. The 28 ms/8%-voltage
and 38 ms/4%-voltage cases each had 34 stale timing groups and one
quarantine. Every stale group had positive public sync and no surviving
OFF epoch. Each ended with 1,120 neutral soft bits, zero wrong accepted
signs and the reported Reed–Solomon failure. The true-calendar evaluator
identified all 544 tones in the affected groups. A separate source-blind
diagnostic used the observed pre-disturbance timing interval, aged it at
the declared clock bound, checked every integer placement and both native
slot lengths, and included a continuous ±1 Hz projection allowance. With
a twofold wanted-to-competing amplitude margin across all those cells it
restored 272 and 270 of the affected symbols. Native FEC and authentication
then recovered the exact payloads with the original physical completion.
These experiments isolate an OFF veto of distinguishable DATA. They do not
qualify fresh timing from that old anchor over an indefinite interval.

A physical 48 kHz capture on the built-in speaker and internal microphone
provided further evidence. At 0.25 transmit gain the old receiver acquired,
failed one LDPC frame and did not finish. At 0.5 transmit gain and 95% speaker
mixer volume it acquired and scored physical completion, but still failed
one LDPC frame. It logged 65 timing conflicts, 63 stale groups and zero
clipped samples. The higher matched recording had 0.07625 input RMS. These
checks used a protected three-byte `fox` transfer. They are additional room
observations and do not identify the earlier user-only capture.

### Positive servo with whole-symbol causal DATA evidence

An active tone sequence can estimate received DATA responses without
identifying an earliest or strongest path. On the exact nominal 32 ms
clock, all four tones have the same boundary phase advance. For any fixed
causal linear channel, the whole normalized receive slot is an additive
sum over its current and preceding tone labels. Training the additive
response directly therefore includes arbitrary densely spaced reflections
within the admitted support. At a fractional native sample boundary the
oscillator must use the exact nominal phase, rather than accumulating the
phase of a rounded slot length. A causal converter and its effective halo
must also be included. The servo compares known positive transitions over
bounded timing cells, retains ambiguous timings, and updates from observed
support through the continuous DATA stream.

The experimental 24-tone word is `320020112103313022320301`. The first
slots affected by unknown previous DATA are excluded from fitting. Three
late known slots are independent holdouts. A fixed rational incidence
matrix gives exact worst squared prediction amplification `83/194`,
`145/219`, and `351/293` for one, two and three previous slots. If the fit
disturbance has joint norm at most `E`, the corresponding template error
is bounded by `sqrt(amplification)*E`, plus numerical and channel variation
allowance. The DATA trellis checks whole slots, and distinguishes a bit only
when the competing sequence is farther than four times the complete
disturbance radius across every retained timing/channel model. This bound
includes training error, local noise, channel variation, clock/converter
and finite-precision errors. Failure of a quiet model plays no part in the
DATA certificate.

The combined native template fit and decoder recovered all 32 group bits
in dense synthetic tests at 27.5, 59.5 and 91.5 ms delay support. Their
minimum opposite-bit margins were 13.444, 10.485 and 10.073 times supplied
per-symbol disturbance. They also rejected corrupt independent holdouts.
The supplied budgets were independently available in these simulations.
This is a conditional mathematical and sampled result, with physical
calibration and receiver time-set coverage still required.

A sufficiently early fixed observation grid avoids reducing timing to a
single estimated path. If the complete arrival interval and the causal
channel support fit the chosen integer number of preceding symbols, every
arrival in that interval belongs to the same additive template family.
Positive observations separated by one group bracket the channel on that
same grid. The fit to the following public word excludes the initial
slots touched by unknown DATA. The detector can use those slots as known
future tone labels to account for delayed DATA. An extra copy of the
public word closes the transmitted DATA calendar, so its last group has
the same positive observations as preceding groups. Decoded lengths and
source flags do not choose those positions.

The local gain-invariant likelihood has a deterministic form. If a branch
has predicted response `t` and the input is `y`, its minimum residual
over a complex scalar gain is the distance from `y` to the complex line
spanned by `t`. If `y = g(t + delta) + n`, `||delta|| <= eps ||t||`
and `||n|| <= E`, then `|g| ||t|| <= (||y|| + E)/(1 - eps)`. The line
residual allowance is at most `(E + eps ||y||)/(1 - eps)`. A null or
proportional competing branch can remain ambiguous even with a good fit.
A local causal window starts with every possible history except the
known public tones still in memory. A related disturbance outside that
window cannot erase a bit solely by invalidating a distant part of the
same group. An accepted bit needs an admissible fit and a strictly
fourfold opposing-path margin in the same window. Contradictory windows
erase it.

With a fixed early grid and three-symbol memory, the 48 kHz recorded
speaker/microphone experiment produced 1,231 and 1,558 signs across its
two fixed coding cycles. None was wrong when compared with the transmitted
reference. Both cycles authenticated. The actual last group of that
recording lacked the new closing pilot, so that group used a one-sided
bank for this diagnostic. The allowance was the maximum of the two sets
of measured pilot holdout residuals. This does not prove the allowance
covers unobserved DATA in another room or authorize source release.
One such room recording is evidence for why local and gain-invariant
observations matter, not a qualification of the prospective format.

A separate native end-to-end test used the actual streaming waveform,
continuous acquisition handoff, an 8 ms support bound with a 7.77 ms echo,
and independently supplied deterministic receiver allowances. Both
fixed coding cycles decrypted and the exact compressed text was released
only after observed terminal completion. The measured terminal reserve
was 65.94 times its independently supplied disturbance allowance. The
clock was static, and the capture's initial offset was unknown to the
receiver. Separate native tests of the same servo fit passed both 9 and
28 ms dense causal supports with a late component stronger than the
direct component. These tests cover the declared fixture assumptions.

Bracketing alone does not bound departure from the interpolation.
When a response has a uniform second derivative norm `K` in the
observed coordinates, the extra error at local time `t` in a bracket
of duration `L` is bounded by `K*t*(L-t)/2`. With only a first
derivative bound, the possible inter-pilot error is much larger.
Common phase or gain can instead be retained as a nuisance in each
observation. Analogous strategies using pilot interpolation, explicit
Doppler bases and decision feedback work within the channel laws chosen
by their authors. The cited measurements do not establish any particular
Fast room error bound. [Pilot interpolation](https://arxiv.org/abs/2305.14640) ·
[Superimposed pilots and Doppler bases](https://arxiv.org/abs/2503.17565) ·
[Airborne acoustic equalization](https://arxiv.org/abs/2103.11261) ·
[Delay-scale channel estimation](https://arxiv.org/abs/2508.21373).

An integer left-null basis of the same public pilot design cancels the
modeled waveform in five L3 contrasts per word. It works for arbitrary
within-slot covariance under the additional assumption of independent
Gaussian slot vectors with a common covariance. Taking the first 64
words as calibration in the recorded room yielded a projected Gaussian
radius of 0.23917 at covariance multiplier 1.5. It enclosed 1,004 of 1,008
later DATA slots, but no slots passed the fourfold separation check even
with the true tone history. Stationarity alone does not justify treating
these contrast rows as independent. A Gaussian 40-slot process repeated
across groups can give five independent contrast draws represented as
640 apparent draws. At separate nominal scale and tail budgets of
`1e-6`, an explicit scalar case gives actual miss probability
`0.000310105`. A coherent normalized tone can also vanish in all pilot
null rows while remaining at the input. At 44.1 kHz even white native
noise gives five distinct covariance phases under the simple native
averaging converter. A narrower qualifying law, separate directional
observations, or a stronger waveform is required before the covariance
result can determine an operating disturbance radius. [Gaussian quadratic-form bound](https://arxiv.org/abs/1110.2842) ·
[Prediction under temporal dependence](https://arxiv.org/abs/2203.15885).

For terminal observation, the legacy broadband marker repeats once per
nominal slot. Subtracting adjacent slots with the contractive default
normalization and keeping the four nominal FSK coordinates suppresses
periodic marker leakage through stationary linear echoes. The physical
48 kHz recording gave 0.00008084 to 0.00034966 RMS for 30 measured
marker-only regions, compared with at least 0.03966 in active public
word regions and 0.03400 in active DATA regions. Simple band energy
overlapped the two classes in that recording. Direct native 44.1 and
48 kHz tests supplied independent bounds, retained worst terminal
margins of 33.399 and 34.570, and rejected genuine ongoing DATA overlaid
with the actual marker. The projection measures ambiguity in the same
native observation. The marker's 5 to 7.375 kHz response by itself still
does not prove the current 4 kHz channel gain.

### Longer pure terminal observations and the 28-tone public word

The intermediate 24-tone design had only one full settled slot in each
repeated tone. Native filtering and timing guards shortened that interval
further. After broadening the effective observation memory to four slots,
the same fit also amplified its worst training perturbation by 3.867.
The 28-tone word `3200020111210333130222320301` gives each tone three
consecutive slots. With a causal path no longer than one slot, the
second and third slots provide a pure tone through the two-slot interval,
subject to native filter and timing support. The terminal observer
evaluates this interval for each admissible time cell. Fitting the
28-tone word with its final three positions held out has exact worst
squared amplifications `7123/18890`, `1793/3216`, `709/840`, and
`116473913/47531449`. The four-slot norm factor is 1.565.

The earlier 24-tone native DATA path also showed why a short scoring
window is insufficient on an early grid. For the actual 48 kHz
speaker/microphone capture, the complete causal window authenticated
both coding cycles and supplied all 4,096 decisions. Unanimous sign
agreement with the short windows discarded about half those decisions
before FEC. A short window can precede a delayed label's effect
entirely. The DATA soft decision uses the observed causal suffix.
For a fixed metric, the difference of the distances to the two label
sets gives a raw perturbation radius after dividing by two and scaling
by the smallest frozen pilot scale. The hard fourfold certificate with
independently bounded disturbances remains a separate calculation.

The longer terminal probe keeps both polarity signs during successive
guards. This allows comparisons that cancel a stationary interference
component while retaining the signed same-band channel probe. A
continuous line offset by 7.8125 Hz from an FSK tone can flip sign
between the initial 64 ms-apart doublet observations, so initial
correlation alone cannot establish same-band gain or completion. At
44.1 kHz the nominal 44-slot duration is 62,092.8 samples. Fractional
marker phase and sampling leakage must remain in the disturbance
terms of that native comparison. The initial two-word signature can
help locate a probe. Later observed signed groups can reestablish it
after an ambiguous start.

### Joint terminal and continuation distance

Two disjoint positive broadband observations identify the terminal pattern.
The same-band comparison then keeps every admissible epoch and frequency
cell. A noisy disagreement among equal-sign rows supplies a measured
residual and cannot discard a cell. For each tone there are eight complex
observations, four in each of two adjacent public groups. In the coordinates
rotated by a candidate frequency, the terminal model is `B + s H`, where
`B` is a stationary coherent nuisance, `s` is the alternating sign and `H`
is the received probe. A legal continuation adds `U` in the known held
row of the first group, of the second group or of both groups. All three
occupancies are compared. Under a shared stationary causal transfer,
`|U| = (A/a) |H|`, where `A` and `a` are the emitted DATA and probe
amplitudes. The comparison also admits larger `|U|`. Each carrier advances
by an odd multiple of π in one symbol. A pure repeat of that carrier
therefore has the same transported phase in the two groups, whose spacing
is an even number of symbols. Separately specified transfer change is
charged to the bounds.

For a fixed occupancy, use the common span of the constant, sign and
occupied-row columns. Components perpendicular to that span cannot favor
either hypothesis in the fixed coordinates. Centering and projecting removes
the constant nuisance. Per-frequency rotation is unitary, the subsequent
projection is contractive and distance to either model is 1-Lipschitz in
the frozen eight-row observation norm. The infimum over the complete
frequency range preserves that bound. Thus the separation between a lower
continuation distance and an upper terminal distance gives a perturbation
radius of half their difference in those coordinates. Row-rounding, finite
frequency cells, conversion, leakage and declared transfer variation must be
charged in the relevant projection. A common full-vector bound is valid;
bounding its actual projected directions avoids charging perpendicular energy
that cannot move the comparison. A positive signed observation and an
independent veto on unexplained DATA are still required. This application of
[matched subspace detection](https://www.mssc.mu.edu/~daniel/mscs6960/spring2010/ScharfFriedlanderTSP94.pdf)
has a constrained competing model and uses measured distances instead of a
distributional false-alarm assertion. It does not identify a source that an
unrelated emitter exactly imitates, or guarantee decoding with unbounded
time-varying transfer or noise.

The four terminal tones now use amplitude 0.30 relative to a DATA tone.
Let `a = (sqrt(5) − 1)/2`. The normalized complex coefficients are
`(−sqrt(a) − ia, sqrt(a) − ia, sqrt(a) − ia, −sqrt(a) − ia)`.
After removing the center carrier, put `u = cos²(π Δf t)`. The squared
crest deficit relative to `(4a)²` is exactly
`64 (1 − u)(u − a/2)²`, using `a(a + 1) = 1`. The four-tone analytic
crest is at most `4a`. Even when the normalized broadband word peaks at
the same sample, the combined envelope is at most `0.30 × 4a + 0.25`,
or 0.991641 of the normal DATA amplitude. The real carrier sum is zero
at each integer symbol boundary, so switching the sign keeps the real
output continuous. Disjoint 32-word broadband stacks recover the lower
broadband amplitude from physically observed input.

In an independent native comparison, a 32-tone guard reduced predictor
amplification but failed one direct 0 dB control that the 28-tone guard
passed. In a separate comparison, using only the two signed contrast
coordinates as the signed validation falsely completed on a single
coherent tone ±0.355 Hz from a DATA tone when the broadband word was
present. The phase of that line follows the group-to-group sign flip
while varying within each group. The current check includes the full
independent across-guard signed residual and rejects both aliases.

The sustained identity check now uses four disjoint subwindows inside
each complete sign plateau. Each is nominally seven symbols long. The
intersection of admissible timing, the causal path and the complete
centered filter support establishes its usable extent. The first three
subwindows fit the current signed coefficient and the fourth checks that
fit. The validation retains all eight complex rows. A fixed centered
Blackman FIR isolates the signed tones around 4 kHz, with 190 Hz prototype
half-bandwidth and a 4 ms native half-length, at least 192 samples. The
half-length caps work and supplies explicit halo on both sides. Native
double FFT overlap-save is compared with direct long-double convolution.
The coefficient-radius calculation charges the observed off-model
projection, declared transfer variation, filter L1 gain for sample
uncertainty and a transform roundoff allowance. Source-path leakage gets
an additional allowance where independently bounded. The broadband
template and the continuing-guard and DATA operands retain distinct
support requirements. [Harris, windowed spectral analysis](https://www.cs.cmu.edu/afs/cs/user/bhiksha/WWW/courses/dsp/spring2013/WWW/schedule/readings/windows_comparison2_harris.pdf),
[Tasche and Zeuner, FFT stability](https://na.math.uni-goettingen.de/pdf/numstab.pdf#page=12).

On two native 0 dB round trips with a 30 ms reflected path, this longer
same-band observation makes the sign check sufficiently precise without
removing within-group phase evidence. Longer windows using the wider
DATA low-pass had a larger uncertainty from the observed out-of-band
residual and withheld completion. Fast and slow coherent aliases and an
actual continuing guard inside the terminal remain separate controls.

### Common carrier renewal and independently moving paths

Adjacent public pilots have the same transmitted phase after their
unknown prefix has washed out. At the nominal 44-symbol lag every legal
carrier contributes an integer number of cycles. Under a shared fixed
path, a cross-product between corresponding settled samples therefore
cancels the complex multipath response and measures residual carrier
phase. Four disjoint observed sections must agree and the receiver checks
nearby clock-compatible lags. Adjacent pilot phases give aliases spaced
by approximately 0.710 Hz. The local update is limited to a quarter
cycle around the already observed frequency. This is an oscillator
nomination for the current terminal, with an independent signed-model
check on terminal samples. The timing hull and DATA model keep their own
independent evidence. A common carrier ramp can change the terminal
basis without changing the sample-rate estimate used for broadband
folding. The repeated-waveform cancellation follows the underlying
mechanism of [Moose's carrier offset estimator](https://calhoun.nps.edu/bitstream/handle/10945/62145/Moose_Technique_for_Orthogonal_Frequency.pdf?sequence=1#page=2).

For a diffuse Gaussian Doppler width `B = 2σ`, the normalized complex
tap correlation is `exp(−π² B² Δt²/2)`. At `B = 0.5 Hz` it is about
0.999 at one symbol, 0.371 over the 28-symbol word and 0.0867 across an
adjacent pair of 44-symbol groups. Phase renewal can follow a common
oscillator drift. Individually moving taps require channel evidence on
a shorter timescale. Under severe HF spread, static acoustic transfer
across a guard pair is a poor model. [ITU-R F.1487, Annex 1](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf).

Recent CPM work supports explicit phase and timing tracking within an
established model and frequency-selective turbo equalization with
structured iteration. Its assumptions matter here. The adaptive
synchronizer approximates the channel over several symbols, and the
UAMP receiver uses a cyclic prefix. Neither feature supplies evidence
for the fixed 4-FSK waveform under independently moving acoustic taps.
[Liu et al., 2024, synchronization](https://ietresearch.onlinelibrary.wiley.com/doi/full/10.1049/cmu2.12809),
[Liu et al., 2024, iterative CPM equalization](https://arxiv.org/abs/2408.07385).

For two-tone extension, mapping the 28 public tone indices through
`tone >> 1` gives `1100010000100111010111110100`. Its stationary
finite-memory design has one constant plus one contrast per delayed
label. With three final holdouts and the first `L` slots washed out,
the four exact worst squared prediction factors for `L = 1..4` are
`10/71`, `68/355`, `86/319` and `443/1252`. The last gives a norm
amplification of about 0.595. Binary acoustic tones are 3,968.75 and
4,031.25 Hz. At this two-symbol-rate separation, each carrier advances
by the same whole number of cycles modulo `2π`. In general
that advance is `2π (f_c T − (M−1) Δf T/2)` modulo `2π` for integral
`Δf T`. Radio also needs a positive terminal distributed within its
declared audio passband and separate estimates for RF carrier motion
and PCM sample rate.

The binary terminal uses two signed legal-frequency tones at 0.37 gain
each and the acoustic broadband word at 0.25 gain. The analytic peak
is bounded by 0.99 of the nominal envelope. The known pilot provides
four disjoint steady runs in half-open slot ranges `[2,5)`, `[6,10)`,
`[13,16)` and `[19,24)`. There are two rows per tone in each of the two
sign groups. For one occupied group the normalized signed and occupancy
directions have absolute correlation `1/√3` after centering. For both
groups that correlation is zero. The minimum eigenvalue of this
normalized two-direction Gram matrix is at least `1−1/√3 ≈ 0.423`.
This separation is for the complete continuation classes under the
locally stationary model. The fourfold test still requires a disturbance
allowance and separate observed marker evidence.

The binary positive-word comparison can project each 32 ms slot onto
eight orthonormal, adjacent 4 ms sums. The normalized sums preserve
more than 0.974 of a nominal binary tone's amplitude at ±31.25 Hz while
rejecting energy orthogonal to the comparison. Linear causal prediction
and the repeated-slot alternative are projected into the same coordinates.
The DATA metric retains the complete samples. A trial with four 8 ms
sums accepted one shifted opening. Eight sums improved the 0 dB true
opening margin but still admitted a wrong coarse epoch on the clean
28 ms dense test when used alone. The stronger binary opening is
independent evidence. The projected fit cannot establish opening
chronology by itself.

The 18-tone binary opening is `110010101100110100`. Every overlapping
nonzero integer shift through the preceding steady lower tone and the
following public word differs in at least eight positions. That alone
does not distinguish startup from legal ongoing DATA. Sixteen chosen
DATA positions can match all but the first two opening positions just
before the recurring word. The receiver independently checks a common
24-slot interval of positive lower tone before accepting the opening.
The public calendar has a maximum cyclic separation of 22 positions
between the second-or-later upper tones in guaranteed adjacent runs.
At the allowed one-symbol delay and ±1,000 ppm search, a full upper-tone
aperture must be observable in that interval if data was already running
and the spectral disturbance is sufficiently bounded. No transmitted
interval is added.

### Airtime alignment for four-tone terminal evidence

The original four-tone steady-sign windows missed the first possible
DATA slot after each terminal reversal. At 0 dB with a 30 ms, 22%
reflection, a full legal-amplitude single-tone overlay in those slots
wrongly permitted release, with or without a 0.355114 Hz alias. Putting
the reversal at the first slot of the hypothetical continuing pilot
exposed the same defect at the last possible DATA slot instead.

The reversal now occurs inside the public pilot, four symbol periods
before DATA and after its four mandatory training triples. The receiver
checks that the complete possible DATA interval and delayed response
lie within a settled marker sign under the full timing family. Sliding
one-symbol observations at half-symbol spacing cover that entire union.
The independently measured continuing guard model and fourfold
comparison still run in both groups. Neither moving the reversal nor
the additional observation changes transmitted airtime. Both affected
DATA edges vetoed completion in matched 0 dB tests. The +900 ppm,
18 dB, 30 ms case also completed.

The intermediate four-tone raw veto used a steady model. At 123.4 ms
and 12% reflection it withheld a correctly
authenticated payload because the first raw windows still contained the
sign transient. Its independent mandatory guard separation was above
17×. A direct-room positive therefore does not validate such a late
path. The shape of the remaining repeatable transient can be isolated
from both observed clock uncertainty and DATA decoding.

The real product weights `(1, −1, −1, 1)` sum to zero. Their real
CPFSK value and derivative vanish at every symbol boundary, and their
analytic crest is `16 / (3 sqrt(3))`. This follows by factoring the
four-tone polynomial as `(1−z)(1−z²)` and maximizing
`8 |sin(θ/2)|² |cos(θ/2)|` on the unit circle. With .32 per tone and
.25 broadband, the supported .8 profile amplitude gives peak below
.989. The initial .30 real probe left only four contiguous qualifying
groups on a 0 dB / +360 ppm control. Increased probe energy restored
five qualifying groups at 4.23× using the same separation criterion.
The alternative real pattern `(1, 1, −1, −1)` had the same analytic
crest and gave only 2.816 seconds of contiguous terminal evidence in
an earlier test. Per-tone energy alone leaves these finite-window
decision differences unresolved.

At eight symbols of response memory, the original 28-tone calibration
word with its last three symbols held out has exact rank 17 of 28.
The real product targets for all evaluated transitions fall outside
the row span. Adding the independently excited word
`2222112201123221211211130330` supplies 45 fit rows at exact rank 28.
The last three slots stay held out. Sixteen additional known tones
fill the remainder of the public group so the marker returns to the
expected DATA/pilot phase of every possible continuation. The
calibration preface consumes 1.408 seconds of uninterrupted tones.

The native receiver predicts the signed waveform from earlier
legal-tone observations. Held projected comparisons check the
predicted model, and the measured residual must lie within its
bounded enclosure. The continuing guard comparison retains its own
fourfold separation criterion. A native predictor check at both input
rates with ±360 ppm included modeled reflections at 123.4 and
224.26 ms. The predicted transitions reduced the observed residual
by 58–69× compared with the steady-sign model. The whole receiver also
completed the earlier 123.4 ms failure and an independently generated
156.7 ms reflection. These measurements use the modeled stationary
path and the same native projections as the receiver.

### Signed transition response in the live binary test

The live binary speaker/microphone recording authenticated every DATA
bit and retained strong broadband and signed guard evidence. It failed
physical completion because the first short DATA comparison after each
sign change still contained a repeatable response to that change. In a
representative pair, the upper-tone coefficient deviated by 0.01210
and 0.01161 from its steady expectation, against respective thresholds
0.00345 and 0.00455. Both halves of the short window had the same effect.
Sliding fits with two native filter widths observed the transient until
approximately 125 ms after the broadband reference. The foreground
receiver had charged 32 ms of causal support and a 4 ms filter halo.

Summing matched opposite-sign windows recovered the recorded marker,
but it also removed a continuing upper-tone overlay at
`1/(2·44·.032) ≈ 0.355114 Hz` above the binary tone. Both windows then
had opposite phase and the test falsely released. An overlay inside the
first nominal DATA symbol also exposed a gap in the steady-window-only
comparison. The late response therefore requires an independently
estimated model instead of using either window as the other's reference.

A binary waveform can directly expose the relevant channel measurement.
Write the legal PCM in each ideal slot as
`A/2 (cos ω₀u + cos ω₁u) + A/2 b_j (cos ω₀u − cos ω₁u)`
with `b_j ∈ {−1,+1}`. On the same linear native observation grid, a causal
fit to the closing word has identifiable contrast columns `d_l(u)` for
each lag. With real opposite terminal weights and per-tone gain `g`,
the signed transient relative to a steady sign is
`2g Σ_l d_l(u) [s_(j−l) − s_j]`. Neither the terminal observation nor
the raw DATA veto window supplies the fitted coefficients. At ideal
32 ms boundaries both binary cosine carriers have unit value and zero
slope. Their difference and its slope vanish, so changing the sign
preserves both in real PCM. The analytic peak bound remains 0.99.

The earlier in-phase pair of sine probes can also be formed from the
differential waveform, at a higher measurement-noise cost. For a single
integer-cycle slot, let `p = cos ω₀u − cos ω₁u` inside the slot and zero
elsewhere. The two sines inside the same slot equal
`(p′ + ω₀ω₁ ∫p)/(ω₁ − ω₀)`. The vanishing endpoint values and integral
give no impulse or tail outside the slot. The operator commutes with a
stationary linear channel. Its gain grows away from the legal frequencies
and needs a band-limited implementation. The direct real differential
probe eliminates that extra noise gain.

For the late guard comparison, the original 32 ms steady-tone fit is
insufficient once a signed transition exposes longer response. The
binary receiver verifies guard windows that fit entirely inside a
sustained terminal sign under the carried clock, interpolation, filter
and eight-symbol response support. It centers each tone's matched
observations over those windows. The projection removes an arbitrary
steady terminal tone. The continuing public word's centered response
comes from the independently calibrated causal model. Its lower norm,
with the lowest independently supported gain and any relative phase,
must exclude continuation with fourfold separation from the observed
centered residual and its allowance. Both groups independently satisfy
this condition. The same projection applies whether the competing
waveform replaces or overlays the marker. Its bound keeps each carried
frequency cell. The separate predicted-response DATA check covers the
sign transitions.

The first causal guard implementation charged repeated modeled marker
errors on top of the centered comparisons. This withheld a complete
123.4 ms reflection trial even at 26 dB, with about 2.2× separation.
Removing the steady marker direction geometrically produced over 10×
in the same trial without removing any DATA intervals or weakening the
criterion. An independently seeded 44.1 kHz, 156.7 ms case also passed.
Both modeled echoes were weaker than the direct component. The component
fit was checked separately for longer finite stationary histories with
independent legal pilot holdouts. These results concern actual sampled
response and support, including device shaping. They do not establish
unconditional detection of an arbitrarily faint independent emitter.
Device- and position-dependent effects are also reported in
[Putz et al., ACM Transactions on Internet of Things, 2026](https://doi.org/10.1145/3779439).

The residual against the independently calibrated signed model must
remain within its full prediction enclosure `E`. An earlier test used
`4E` and admitted a legal-amplitude 32 ms upper-tone overlay at the
first DATA position after each sign reversal. Opposite offsets at
±0.355114 Hz were tested at 0 dB with the 30 ms echo in independent
44.1 and 48 kHz cases. The strict model enclosure interrupted credit
in both controls. The fourfold criterion still applies independently
to the distance from the continuing classes. This distinction preserves
the noise tolerance verified by the matched clean controls and keeps
the disturbance bound from serving as a second acceptance margin.

### Contemporaneous channel measurement under a moving path

A comparison of delay–scale waveforms by Halder and Murthy found that
OFDM had the poorest uncoded performance with their low-complexity
equalizer, while iterative soft detection largely removed waveform
differences in coded BER. Its underwater delay-scale model allows each
path to have a distinct fractional scale and delay, and virtual pilots
help channel estimation. This supports testing each Fast equalizer and
wall-time budget with the actual waveform before choosing it. Coded BER
in that study gives no evidence for Fast's physical completion check.
[Halder and Murthy, 2025](https://arxiv.org/abs/2508.21373).
Towliat et al. use decision feedback and recursive least squares to
track time-varying acoustic channels without inserting quiet symbols.
Their full-duplex receiver also has a known local transmitted reference.
Fast can use the same principle of renewing the channel from current
observations, with known pilot symbols and explicit erasures where DATA
is ambiguous. Its received terminal has to be independently recognized.
[Towliat et al., OCEANS 2020](https://arxiv.org/abs/2103.07002).

A slot-local complex-gain pilot fit seeded from the physical CPFSK
response improved one moving 0.5 Hz / 1 ms case from 47 to 62 positive
pilots and from 1,248 to 672 erased DATA signs. It authenticated that
source cycle. A fresh seed in the same geometry retained 1,024
erasures, and a 0.35 Hz / 3 ms case at 25 dB retained 704 erasures and
12 wrong signs. Both holdouts failed authentication. The differently
conditioned model remains research.

A terminal-only marker can instead estimate a time-varying channel
on the very samples used to check continuing DATA. In a fixed pure
guard aperture let `Q` project onto all legal tone columns including
their permitted temporal basis functions, and let `P = I − Q`.
For marker matrix `M`, `(PM)† Py` estimates the terminal channel
without admitting any FSK tone in the fit. On the same observation,
`Q [y − M (PM)† Py]` scores continuing DATA. The transfer uncertainty
and the norm of the residual operator bound the two projections for
a supplied L2 disturbance. With the marker absent and only a legal
tone present, the projected observation `Py` contains at most that
disturbance. A continuously detectable common path supplies the
minimum continuing-signal strength. An unrelated source with arbitrary
path attenuation can be too weak to distinguish from absence.

The theoretical discriminator uses 224 nominal analytic samples over
56 ms at 4 kHz, an exact affine channel, five taps through 1 ms and ten
complex coefficients. The existing separated 5–7.375 kHz marker
amplifies held-out noise by approximately 83.8× in this fit. A
full-power symmetric marker at offsets 125–1,125 Hz gives approximately
1.03× amplification, a 7.74× positivity margin and 13.50–17.58×
continuation margins. Overlays of each pure FSK tone block release.
At 30 ms an unstructured affine FIR has 242 coefficients before the
held tone dimensions. The same 224-sample design is rank-deficient.
The native real-input front end, arbitrary clock and timing cells,
fractional delay, a bounded temporal residual and the near-symbol
stationary case constrain the design of a shared terminal.
[Reproducible calculation](../../_appraisal/algorithms-fastModem/fast_fsk_local_terminal_bound.cpp),
[numeric receipt](../../_appraisal/algorithms-fastModem/fast_fsk_local_terminal_bound.txt),
[Zemen and Mecklenbräuker, finite Doppler basis](https://thomaszemen.org/papers/Zemen05-IEEETrSignalProcessing.pdf).

Short positive observations can separate the lawful DATA tones without
fitting one complex response across a whole public word. From a retained
start interval, intersect the portions guaranteed to follow the latest
permitted echo arrival and precede every next symbol. Within this common
aperture, an arbitrary constant local phase and gain belong to the same
tone subspace. At 2 kHz, the largest adjacent-tone inner product for 52
samples is `|sin(52π/64)/(52 sin(π/64))| ≈ 0.218`. The received tone has
at least 0.976 of its norm outside the nearest competing tone direction.
For 56 samples that separation is at least 0.990. Any slot in which timing,
gain variation, noise or interference could reverse the decision remains
an erasure. Low-rank orthogonal noise projections and distance-to-class
comparisons are based on the actual observed samples. Work on noncoherent
LoRa illustrates the value of eliminating per-packet instantaneous channel
estimation. Its chirp geometry and channel statistics differ from this
FSK aperture. [Nguyen, Bedeer and Barton, 2026](https://arxiv.org/abs/2604.13778).

The large 83.8× subtraction factor above comes from reconstructing a
continuing tone's contribution through an ill-conditioned tap estimate.
It is avoidable in a joint class comparison. Write `M` for the native
marker matrix and `D` for the steady lawful tone's affine channel map.
Give the continuing hypothesis the same unknown channel coefficient
vector via `M + D`. Profile out `K = M ker(D)` from both classes. If
`D B = Q_D` for an orthonormal basis `Q_D` of `range(D)`, the two remaining
classes live in the span of `(I−P_K)M B` and `(I−P_K)Q_D`. This comparison
uses at most eight real dimensions for a real-PCM affine channel and has
unit noise gain. Common physical paths with different tone phase remain
separate candidates. A finite phase grid alone cannot exclude a
continuum. A subspace perturbation bound on each phase interval can charge
the difference before making any exclusion. An independent held marker
test and a continuing-DATA veto are still required.
[Scharf and Friedlander, matched subspace detectors](https://www.mssc.mu.edu/~daniel/mscs6960/spring2010/ScharfFriedlanderTSP94.pdf).

For ideal Gaussian temporal covariance, the first- and second-derivative
mean-square factors are `(πB)²` and `3(πB)⁴`. The sampled emulator uses
variance-normalized cubic interpolation of a finite covariance matrix.
For the actual stored coefficients at `B = 0.5 Hz`, interval evaluation
over all fractional knot phases bounds the factors by 1.018971 and
1.272826 times their respective ideal values. The second derivative is
interpreted in the integral Taylor remainder across spline knots.
An RMS width by itself does not bound fourth moments of an arbitrary
Doppler law. [Finite covariance calculation](../../_appraisal/algorithms-fastModem/fast_fsk_gaussian_moment_enclosure.cpp) ·
[Numeric receipt](../../_appraisal/algorithms-fastModem/fast_fsk_gaussian_moment_enclosure.txt).

In native short-aperture experiments, complete timing-cell retention
preserved the true epoch at startup and all 76 pilot renewals in seven
one-interval acoustic trials. The true and indistinguishably delayed
epochs both survived the 0.75 ms ambiguity control. A false opening
failed the held pilot check. The fourfold DATA gate erased 254–702
signs across five moving positive cases and all authenticated without
an incorrect retained sign. This uses an independently measured
white-noise bound and a supplied received signal-power bound. It also
uses a fixed interval's probability budget. Carrying that budget over an
unbounded public ordinal needs a sequential allocation.

The exact terminal calendar places 16 hypothetical DATA slots directly
after the closing pilot. An early prototype scored the wrong slots.
Using the actual calendar and a three-aperture raw DATA veto, the same
wire later scored 15.488 seconds in five 0.5 Hz native captures at
22 dB. These include 44.1 and 48 kHz, a +69.84 ppm realized clock and a
0.617 ms off-grid path. Their observed margins were 4.38×–5.78×. Both
48 kHz zero-clock sources retained zero credit when the broadband marker
was blocked or when complete continuing groups, pure legal tones or a
single DATA slot were overlaid. A five-node delay basis failed the
midpoint case. Nine nodes reduced the bounded contribution of the native
cubic interpolation to the 48 kHz projected covariance trace to
`2.73e−6` for the guard and `3.40e−7` for the raw DATA veto. This applies
to the finite emulator and its modeled receive-power envelope.

The wider moving receiver remains experimental. The 44.1 kHz offline
terminal spent 31.65 seconds processing the 15.488-second interval.
An independently verified received-power envelope, within-slot phase
diffusion, colored noise and native real-time service need separate
qualification. A candidate received-power bound uses the long positive
settling tone to form a joint confidence set in path power and Doppler
width. Calibrating power only from the known transmit amplitude leaves
the delivered receiver model unknown. [Hsu, Kakade and Zhang, covariance-aware quadratic bounds](https://arxiv.org/abs/1110.2842).

A cached native scorer later reproduced the same decisions across every
timing cell. On a Ryzen 5 PRO 5650U, the slowest observed 24-worker
calls were 13.52 ms at 44.1 kHz with 156 cells and 34.55 ms at 48 kHz with
453 cells. A portable FP64 kernel reproduced the latter decisions at
57.09 ms. Cold preparation took 7.71–9.25 seconds at 44.1 kHz and 1.62
seconds at 48 kHz. Peak reserved workspace including 23 helper stacks was
233.15 MB and 201.83 MB, respectively. These are measured terminal-stage
costs with a supplied received-power envelope.

The subsequent end-to-end native prototype obtained additive-noise and
path-power bounds from the received positive settling samples. At
0.5 Hz/1 ms, 22 dB, and 0.5°/√s declared oscillator diffusion, seed
122076 with +69.84 ppm realized clock error authenticated exact `FSK`
with zero wrong retained signs. It credited 7.031 seconds of contiguous
terminal evidence at 4.455× using the longer independent holdout.
Removing the terminal or overlapping a complete continuing legal
transmission withheld the authenticated source with no terminal credit.
Independent seed 122075 completed the terminal observation but erased
too many DATA signs to authenticate. Independent seed 122078 authenticated
all DATA and could not establish six contiguous seconds at the required
margin. The prototype also needs continuous coverage of the moment
estimator's finite Doppler grid and an explicit sequential error budget.
These experiments preserve the 31.25-baud and 31.25-Hz tone plan.

Projecting the path slope into the actual eight-real-coordinate tone
comparison improves the DATA allowance. If `Q` is the orthonormal joint
tone projection and `Z = Q [t cos(ωt), t sin(ωt)]`, the covariance of
white sample noise and the first path derivative in that space is
`σ² I + P(πB)² Z Zᵀ`. The two nonzero slope eigenvalues are the
eigenvalues of the 2×2 Gram matrix. A separate remainder bound covers
curvature, the native sample clock and local oscillator phase. This
reduced the original seed's erasure count from 1,050 to 732 without
changing the fourfold criterion or retaining an incorrect sign.

On the terminal side, a projection matrix formed from the exact delayed
transmitted marker templates reduced the noise rank of the independent
positive marker test. The full legal-tone nuisance space and timing
family remain in the continuation test. On seed 122078 this changed
3.82× and 3.89× held-marker observations to 4.93× and 4.95×. The exact
source then completed with 7.03 observed seconds. For a longer matched
transfer, the squared independent marker estimates can be added over the
same continuous observation interval as the legal continuation checks.
If group `j` has projected norm `z_j` and joint allowance `e_j`, the
pooled ratio is `sqrt(sum_j z_j² / sum_j e_j²)`. This follows on the
event that every observed group remains in its allowance. It requires no
independence of the fades between groups. Every group still needs its own
fourfold exclusion of legal continuation and its own raw DATA veto.
Two-coding-cycle seed 122075 then released both authenticated cycles
after 7.031 seconds at a minimum 4.155× margin. The earlier receiver
withheld it after only 5.622 seconds of contiguous evidence.

In the calibrated four-tone waveform, the latest raw veto tests all 16
possible DATA slots for every offset compatible with the independent
pilot guards. Guard compatibility uses only received guard apertures.
No raw DATA sample can favor an offset, and no compatible offset can
escape the raw test. The worst winner residual in the four reseeded
two-cycle cases used 82.4% of its allowance. Every case authenticated both
cycles with zero wrong DATA signs. A continuing source overlaid on the
marker earned zero credit. Separate overlaid first and last DATA slots
also blocked release even though the nearby guards were clean.

The guard centers span at most 17 symbols. Relative to their common
midpoint, the 100 ppm clock family therefore contributes at most 1.306
native ticks at 48 kHz. The two nearest-tick rounding errors contribute
at most one further tick, so the integer displacement from the group's
anchor is at most two ticks at each guard. The larger union remains in
force for the raw DATA windows. Treating all guards independently as
displaced up to seven ticks rejected an otherwise exact 22 dB two-cycle
capture. The tighter geometry restores the separation without assuming
the clock estimate is correct. Fractional clock shape and within-aperture
phase remain part of the receiver qualification.

For a fixed residual projection, condition on the oscillator endpoints
and latent affine signal, before using the observed samples to select an
amplitude bound. Its first-order within-aperture Wiener phase term is a
conditionally centered Gaussian `Z` with covariance `K`. On a fixed
latent-amplitude bound, suppose `tr K ≤ D_φ` and `λmax K ≤ L_φ`. For
`t < 1/(2D_φ)`, the conditional moment of `exp(t ||X+Z||²)` is at most
`(1−2tD_φ)^−1/2 exp(t ||X||²/(1−2tL_φ))`. This follows from the exact
noncentral Gaussian quadratic moment, the trace determinant bound and the
largest eigenvalue bound for the inverse. Integrating over the centered
diffuse and thermal term `X` gives a joint tail calculation. The observed
amplitude bound has its own confidence event, with separately allocated
risk for its finite choices. The mixed phase–curvature and second-order
oscillator terms also need separate bounds. Full stream accounting uses
public ordinals or a fixed public-hour rate and cannot restart a finite
risk allowance when a different closing pilot is proposed.

At 48 kHz, eight native clock cells preserved the whole clock family at
their center projections. A term proportional to latent amplitude for
the remaining within-cell shift reduced a weak observed group below the
fourfold criterion. An observed fractional-time correction instead acts
on each raw aperture through the transpose of a bounded time-derivative
stencil. For a fixed lawful phase, the projected residual is affine in
the remaining clock offset `δ`. Its squared norm can be minimized exactly
on the closed interval, including its stationary point. Raw DATA coverage
also uses the closed interval, with the maximum residual attained at an
endpoint. In the 48 kHz sampled guard calculation, this reduced the
normalized native edge error from roughly 0.005 to 0.00005. The enclosing
continuous fractional-delay and clock proof, the raw apertures, native
warm-up and complete service remain separate checks.

For the centered 17-sample derivative stencil, its ideal complex tone
response has dispersion error at most
`|ω|^17 / (17 binom(16,8))` in units of native ticks. This follows by
integrating the exact binomial form of the Fourier-symbol derivative.
It supports a small derivative error in the projected clock comparison.
The finite converter and waveform taper still enter the residual bound.
In particular, interpolation weights with either sign can increase a
continuous delay's variance bound beyond the integer grid maximum. For
the native emulator's cubic boundary cell, the maximum sum of absolute
weights is 1.63114, compared with 1.25 in interior cells. Observed raw
captures and the actual converter response are used to check those
model terms. [Fornberg, 1988](https://people.sc.fsu.edu/~jburkardt/m_src/differ_arbitrary/fornberg.pdf),
[Banks and Henshaw, 2025](https://doi.org/10.1137/25M1731782),
[Laakso et al., 1996](https://doi.org/10.1109/79.482137).

### Active marker within a radio voice passband

A nominal 1,500 Hz carrier advances exactly 48 cycles per symbol.
The acoustic terminal's 5–7.375 kHz component cannot pass the radio
channel. A compiled test used the same signed DATA-frequency probe with
24 known marker lines split between 656.25–1,000 and 2,000–2,343.75 Hz.
The 31.25 Hz grid preserves a 32 ms marker period. Uncompensated
constant RF offset can cancel the 32-period coherent sum at a nonzero
multiple of `1/(32·.032) = 0.9765625 Hz`. Separate measurements of
additive offset and PCM scale after two known 4.096-second calibration
tones at 859.375 and 2,140.625 Hz corrected that failure. This separation
is essential in SSB. Ideal FM discrimination instead turns an RF center
error into a DC component. The Fast analytic simulation's additive
audio translation exercises a different modeled effect.
[Pärlin et al., joint estimation of carrier and sample-rate offsets](https://doi.org/10.1109/TSP.2023.3259140).

Keeping the same terminal hypotheses and fourfold criterion, a 3.5 ms
marker edge taper and centered DATA/signed receive half-bands of 160/145
Hz reduced leakage into the legal tones. Six 44.1/48 kHz real-PCM cases
at 22 dB used causal 6 ms Blackman-windowed voice filters spanning
300–2,700 or 400–2,500 Hz, ±30 Hz RF offset, independently ±100 ppm PCM
clock, an onset interval extending ±12 ms and a 0.22 reflection at 1,
10 or 28 ms. Each scored 7.04 seconds with margins from 13.88× to
17.27×. Continuing groups, blocked broadband and blocked signed probes
earned zero credit. The earlier 1.25 ms taper had margins near 4× and
failed a noisy −30 Hz / 1 ms holdout. These are stationary terminal
checks using a supplied onset range and a separate carrier estimator.

A subsequent native streaming check consumed unmodified real PCM, used
the receiver's separate clock and additive carrier estimates, and charged
fractional-delay marker leakage in the raw comparison. The six corresponding
terminal cases gave 12.48–14.86×. Removing a section of marker reset the
contiguous ledger. Premature EOF withheld the result, and an observation
with a 0.046 Hz residual in a ±0.05 Hz carried frequency interval failed.

In four complete stationary bench transfers, blind acquisition and the
native codec and terminal recovered all 2,048 signs and authenticated
exact `radio-fox`. Real 44.1/48 kHz PCM had 22 dB SNR in the 2.4 kHz band,
±30 Hz carrier offset, independently ±100 ppm PCM clock and the same
1/10/28 ms causal echo strata. The receiver kept the actual earliest
arrival within its worst 63.9 ms onset hull and finished at 7.04 credited
seconds. A fresh test with the full 24-second settling and calibration
calendar preserved the 42.368-second first DATA time. Quiet and actual
continuing DATA overlaid with the marker withheld output. These bench
receivers are experimental. They do not replace the measured changing-path
radio route or qualify actual IC-7100 hardware.

The matched dynamic 20 dB trials for 1 Hz / 2 ms four-tone and 10 Hz /
3 ms two-tone show why a single common aperture is insufficient for radio.
A whole-hull intersection erased nearly every DATA sign while its actual
epoch lay inside the carried interval. Scoring each retained time cell
on its own legal aperture and retaining a bit only when all cells agree
authenticated exact DATA in four one-interval trials. Unverified
near-peak pruning was the former source of narrow timing classes.

A controlled radio candidate inserts two positive, widely separated
in-band tones at the start of each 44-symbol public pilot plus DATA
group. It preserves symbol rate, continuous phase and the later legal
training triples. For 4-FSK, the two references are 859.375 / 2,140.625 Hz.
For 2-FSK they are 875 / 2,125 Hz. An observed change between the distinct
references localizes the epoch using 5 ms comparison windows. Using only
those positive observations to narrow the prior class, the matched and
fresh HF Common cases recovered exact DATA with 15 erasures each.
The matched and fresh Aurora Best cases had 101 and 55 erasures.
All four contained the actual epoch at every recorded pilot and retained
zero wrong signs. The minimum accepted edge margins were near fourfold
under the projected noise bound. Motion, real radio skirts and physical
completion need their own allowances before this marker can displace the
qualified radio OFF format.

The received long-tone power can give a very loose population upper bound
as expected diffuse width approaches zero. A stationary proper Gaussian
path contributes only two stochastic real degrees of freedom, no matter
how many samples of that realization are collected. Applying the maximum
width's leakage allowance to that zero-width population bound rejected
complete exact DATA under a declared 0–1 Hz family.

A local purity comparison can instead bound the ratio between the
off-tone projection `R x` and the observed on-tone projection `Q x`.
Under a common Gaussian path-power scaling, the event
`||R x|| > ρ ||Q x||` is the positive tail of the signed form
`xᵀ(RᵀR − ρ² QᵀQ)x`; the unknown common power cancels. The bound uses
the native covariance with separate local thermal and converter charges.
In the modeled 0–1 Hz family, a fixed 480-sample aperture gave an
off-to-on ratio near 0.0031 at 1 Hz on the initial model grid. Continuous
width and fractional-knot support were then enclosed using a local
polynomial and the native spline's derivative allowance. Evaluating only
the fixed 480-sample length withheld one exact DATA trial. All five
registered aperture lengths allowed that trial to complete by verifying
the whole physical timing support and the terminal path. This remains
conditional on the finite proper Gaussian path model and its calibrated
noise, with separate risk accounting for acquisition and prospective
closing attempts. [Imhof, 1961](https://access.archive-ouverte.unige.ch/access/metadata/4a7195a7-be6d-4605-8f1e-94ff4b638b8d/download).

Alternating reference order lets a surviving pilot give both positive
transition directions when the other reference has a persistent notch.
For startup, a separate lower reference sends 128 symbols at 859.375 Hz,
48 symbols at the lowest legal tone 1,453.125 Hz, and 80 more at 859.375
Hz. The receiver requires evidence for both directions at both edges
and carries independent declared PCM and RF clock ranges. An aggregate
held check accepts the intended waveform when several isolated windows
fade. It recovered a fresh native −91.107 ppm / +6.605 Hz case, with exact
keyed DATA and 6.12× observed terminal separation. Direct and 1 Hz / 2 ms
trials gave 7.63× and 4.48×. Matched actual DATA and terminal-marker false
opener controls failed the startup check, and continuing DATA vetoed
all 64 evaluated terminal blocks. The native transmitter observed the
first DATA sample at 42.368 seconds and kept 31.25 baud throughout.
Whole-hour startup and repeated-closing error accounting, finite live
storage, physical radio evidence and the Aurora 0–10 Hz envelope remain
separate acceptance conditions.

A matched native 2.4 kHz SSB test applied a smooth positive/negative/
positive phase witness to legal carriers in the end marker. The channel
used 1 Hz diffuse Doppler, 2 ms maximum delay and 26 dB reference SNR.
Extending each witness from 32 to 64 ms enlarged each settled wing from
64 to 576 native samples. The largest observed paired margin after the
chirp timing check rose from 1.937× to 3.313×. Neither waveform narrowed
the timing interval at the required 4×. In one 64 ms window, the weaker
carrier's phase evidence fell below even the allocated thermal threshold
with the physical shape penalty removed. Giving that carrier more time
did not supply a useful independent timing observation in this fade.

The unchanged broad DATA check still detected the first and last actual
continuation controls and returned no DATA decisions at the corresponding
clean sites. The two original cycles authenticated in all three plays.
The longer witness therefore supplies evidence about the timing method,
while physical completion remains unqualified. Source, exact radio model
and matched controls are in `local-evidence/fast-radio-q4-terminal/same-tone-timing/`.

A seven-region signed word over 128 ms restored positive principal
separation from an affine or one-phase-jump rival after the native
chirp timing estimate. For the retained 4.314 ms timing family the
filtered geometric lower bound was 0.226–0.239 in principal sine.
In the matched moving replay, even the best healthy paired ratio was
0.766× once the 128 ms channel-motion and clock variation were charged.
The thermal-only projection reached 34.23×. The first- and last-slot
DATA overlay continued to veto through the unchanged broader DATA
family. The balanced waveform addresses the original three-region
subspace overlap and leaves the stronger motion allowance unresolved.

Halving this word gives only 438–439 native samples per region.
Intersecting the nominal turn, voice and converter halos, 2 ms causal
path support and fractional interpolation requires 441 samples even
for a point timing hypothesis. The two negative regions therefore
have no settled support for the same pure-aperture proof. A shorter
positive word would need a fit through the actual transition response.

### Joint tracking and independently moving paths

Pacelli et al. demonstrated a closed-loop coherent AFSK receiver that uses a
known startup word, then feeds delayed Viterbi decisions to a Kalman carrier
tracker. They derived timing from the same line-of-sight phase and reported
about 5 dB of BER gain over their noncoherent comparator. Their experiment
used orbital trajectories over AWGN and initialized phase using known range.
They also found that poor initial range can bias timing and that unreliable
data decisions can invalidate the discriminator statistics. This supports
using known active symbols to initialize a tracking loop. The comparison
does not model an independently changing phase for each delayed path, infer
the acoustic emission epoch from carrier phase, or establish when
application data have physically ended.
[Pacelli et al., Digital Signal Processing 162, 105147](https://doi.org/10.1016/j.dsp.2025.105147).

Keykhosravi and Bedeer use a time-varying basis for each delayed tap in
faster-than-Nyquist signaling. Their periodic superimposed pilot gives
ongoing observations, and their higher-performing option re-estimates taps
within each turbo-equalizer iteration. Their comparison also used
independently fading two-path HF models. The local time basis and recurring
positive training are relevant to Fast. Directly importing superimposed
pilots during FSK DATA would change the single-tone constant-envelope
waveform. Turbo iterations based on hard DATA predictions are unsuitable
as independent physical-completion evidence. The Fast experiments therefore
fit time variation from nearby known words and test closure with disjoint
received evidence.
[Keykhosravi and Bedeer, IEEE Transactions on Vehicular Technology 75, 880–895](https://doi.org/10.1109/TVT.2025.3593868).

### Fresh native moving-acoustic falsification

The 48 kHz native V4 experimental receiver acquired the reproduced
seed 6133258127582441442 and authenticated two keyed intervals under
independent 0.5 Hz Gaussian motion, 1 ms delay, 22 dB in 17.5 kHz, a
100 ppm declared sample-clock range, and 0.5 degrees per square root
second of common oscillator phase diffusion. Thermal variance came
from 8,192 samples of the actual lower-tone settling transmission.
The receiver used a fixed 10 ms grid and a per-candidate one-sided
probability of `0.001/360001` for selecting the aperture within an
hour. The true simulator variance `0.0006922503` was evaluation-only.
The estimated upper bound was `0.0007794366`. Physical release followed
five consecutive verified groups, with 7.029 seconds credited and a
6.2674× minimum separation. The receiver withheld one earlier group
whose observed support retained an ambiguous DATA position.

A fresh RunPod falsification fixed eight independent seeds
`294607873 + 677539 j`, with `0 ≤ j < 8`, and the same impairments.
Each stream authenticated both of its 90.112-second coding cycles
with zero wrong retained signs. Between 676 and 1,056 of 4,096 DATA
bits were erased. Only four of eight earned physical completion.
Of the failed seeds, 294607873 had strong positive marker margins in
groups 6 and 7 but insufficient independent veto of lawful DATA
across the full clock and epoch family. The raw residual-to-radius
ratios reached 1.442 and 1.195. Seed 295962951 had a guard margin
below four over all 438 examined offsets in group 0. Seed 297318029
also had a weak guard that survived most timing offsets. Timing-only
refinement cannot clear such a guard on its own. The fourth failing
seed, 298673107, had scattered weak guard and raw DATA results.
The four successful runs credited about 7.03 seconds at minimum
margins of 4.237× through 7.169×. The matched early EOF and
marker-plus-continuing-DATA controls both withheld physical release.
These outcomes keep moving acoustic FSK outside supported admission.

The staged probe SHA-256 is
`d13640c362d0003e4814fad1d45799f0454ba602318d4023ebca6afd46a5581a`.
The AMD EPYC 9655P pod ran eight independent four-CPU lanes. It
received a 1.88 MB bundle on ephemeral disk. Deletion was verified
after 112.8 seconds, with an estimated compute charge of $0.0301.
The exact run and source remain in
`local-evidence/fast-moving-falsification/` while the failed
terminal hypotheses are being reproduced.

A matched timing-only variant carried marker-compatible integer
pivots from the previous positively observed group. For a group
spacing of `d` nominal ticks and fractional clock range `c`, it
intersected the new pivots with the union of
`[d/(1+c) − 3, d/(1−c) + 3]` translated from each previous pivot.
The three-tick allowance covers both cell roundings and the arithmetic.
The lawful-only guard hypothesis kept its full search because it
does not assume that the broadband marker was sent. The marker-plus-DATA
alternative still had to pass the raw veto for every retained cell.
The same four of eight completed. At seed 294607873 group 6 the variant
removed 24 of 1,270 clock/epoch cells but left the worst raw ratio
unchanged. Group 7 kept all 1,176. Some other groups narrowed, including
1,646 to 1,350 in one successful trial. Both negative controls again
withheld output. This rejects adjacent broadband timing carry alone
as a repair for these failures. RunPod deletion was confirmed after
148.9 seconds, with an estimated compute charge of $0.0397.

### Periodic non-symbol terminal and legal-tone parity

On matched seed 294607873, all 32 actual DATA apertures in closing groups
6 and 7 passed the previous raw veto at the physical clock and epoch.
The largest normalized residuals were 0.53446 and 0.50413. In the receiver's
retained family, 27 positions nevertheless vetoed closure. Every worst veto
was 57.69 to 80.74 native samples late, beyond the 49-sample path support.
At the physical clock and epoch the affine waveform and native converter
mismatch was at most 0.0001875 times the decision radius. At the wrong cells
the affine waveform geometry explained median 84.64% and 75.12% of the
signed projected energy in the two groups. Simulator clock and channel
fields were used in offline diagnosis only. Thus refining the motion model
at the physical clock alone leaves the measured disagreement intact.

An alternative active terminal uses fixed pseudorandom phases on bins
`4,000 + k × 31.25` Hz with `4 ≤ |k| ≤ 36`. The comb has period
`T = 32 ms`. A derivative grid bounds its normalized analytic peak below
1.225, or 0.98 at the largest amplitude setting of 0.8. Each legal 4-FSK
tone advances by π over one symbol, independent of its label. With
fixed path delays and affine time evolution of each path, observations
from the same phase in three consecutive terminal periods therefore
cancel in `x(t−T) − 2x(t) + x(t+T)`, including at epochs away from the
physical origin. A legal tone in the central aperture passes through
with gain two, and the same legal tone continued across three apertures
has gain four. Mixed legal labels can be resolved by an eight-real
dual for the four tone frequencies over each native aperture. For the
ideal proper Gaussian field, the centered difference has relative
variance `6 − 8ρ(T) + 2ρ(2T)`, about `1.91e−5` at 0.5 Hz. Actual
converter phase, finite path interpolation and common oscillator phase
need separate bounds. For 2-FSK the legal parity is positive, so the
opposite terminal parity would change the signs of this operator.

Once the periodic signal fills the causal support of a stable
time-invariant path, its convolution is periodic for any amplitudes
and delays in that support. The centered difference removes those
echoes together. Before the support fills, nonperiodic DATA from
before the boundary can still arrive. That term is bounded by the
measured remaining delayed response to the preceding active waveform,
and input whose support is still ambiguous earns no credit. The
1 ms moving-path trials use a separate pure-symbol support bound
for legal DATA and do not generalize that bound to room echoes.

A common physical guard crop wholly contained in a known tone run
for every clock and epoch can exclude lawful-only continuation from
its projected broadband energy. The sign-reversal method used in
the signed V4 terminal remains useful there. Replacing its waveform
with the comb while retaining its joint guard test rejected all ten
groups in the matched two-cycle trace. The common broad crop instead
gave ratios of 20.85× to 80.71× for the lawful-only alternative.
A separate parity projection covered all 872,560 candidate clock,
offset and aperture combinations of that trace without missing input.
The largest projected legal amplitude was 0.022941 across ten actual
terminal groups. Legal first-slot and last-slot overlays supplied
projected amplitudes at least 0.1860 and 0.2104, respectively, in the
matched single-cycle controls. The continuing waveform with normal
pilots stayed in DATA processing. Physical release was deliberately
disabled for the whole-stream parity diagnostic. The observed separation
does not itself enclose interference and nuisance terms between the
registered clock samples or qualify live channels.

The matched RunPod rerun covered all eight two-cycle traces above. They
again authenticated both cycles with zero wrong retained signs. Across
80 terminal groups it took 6,610,880 raw clock/offset/aperture
measurements with complete support. The highest group legal-tone
projection was 0.0238222. The common lawful-only broadband exclusion
ratios ranged from 10.3837× to 80.7083×. Both repeated single-slot controls
retained all groups and measured minima of 0.186042 (first) and 0.210369
(last) after parity projection. A continuing waveform with its ordinary
pilots and an early EOF supplied no terminal groups. This isolated
diagnostic uses the same native simulated source and measured preamble
as the first batch, and suppresses the file release path. The probe
SHA-256 is `0419c1e9b8316c8bb8e4586bbaeb3533e6d3972ebac8f740b8f24c3cfbab0ffd`.
The 32-vCPU AMD EPYC 7713 pod ran eight disjoint four-CPU lanes, and
deletion was verified at 85.9 seconds for $0.0229 of estimated compute.

For two stationary rays at differential delays up to 1 ms, a separate
rank-two Gram calculation gives a normalized lower bound 0.328 on
received comb power relative to any simultaneously received legal tone,
for every pair of complex tap weights. A tap pair can still null a chosen
legal tone while passing the comb. Positive comb evidence consequently
requires an independent raw legal-DATA test. The geometry for longer
stationary multipath and 44.1 kHz groups remains separate from these
exact 48 kHz projections.

### Local audibility with a periodic same-band reference

The four-tone `[+1,−1,−1,+1]` reference can repeat at the same phase
in every 32 ms slot. The complex value and its first derivative vanish
at the slot boundary. The waveform remains periodic and supports the
raw parity comparison while sending energy at the exact legal
frequencies in its interior. Gain 0.20 leaves a peak budget of
`1.2249 − 0.20 × 16/(3√3)` for the periodic broadband component.
Fourier harmonics of this exact waveform include its phase reset;
the full sampled waveform and converter determine its received shape.

In three native two-cycle 0.5 Hz / 1 ms moving traces, including
295962951 and 297318029, the revised waveform's lowest common
lawful-only exclusion ratios were 10.325×, 5.106× and 7.567×.
Every projected legal value stayed below 0.024 in the clean terminal.
On the matched first-slot, last-slot and continuous DATA overlays,
the maximum legal projection in each attempted group was at least
0.1861, 0.2103 and 1.2739, respectively. These are projected-amplitude
measurements with the source deliberately withheld. The same-band
reference improves observability. It does not remove physical fades.
Two-period complete-guard measurements of normalized nearby references
in the same traces fell as low as 0.039 in an individual crop.

The complementary projection `C = [1,2,1]/4` measures the periodic
reference and cancels repeated lawful tones with a constant path.
The raw projection `D = [1,−2,1]` nulls an affine periodic reference.
For arbitrary three legal labels and a common constant response at
each tone, legal contamination of `C` is at most a quarter of its
contribution to `D` at that tone. With affine evolution an additional
sufficient allowance is `T |H′|/3`. White input gives a joint covariance
`σ² [[3/8,−1/2],[−1/2,6]]` before sampling interpolation. The two
observations have correlation −1/3. They support a joint lawful
alternative with contemporaneous gain, rather than two independent
confidence assumptions.

With two rays and differential delay `d ∈ [0,1 ms]`, use
`H(f) = u + v R_d(f)`, where `R_d(f) = (exp(−2πifd)−1)/d` uses its
continuous limit at zero. The unknown common delay is a phase
factor and leaves magnitudes unchanged. The RMS of `H` on the
outer bins `8 ≤ |k| ≤ 36` is at least `|v| sqrt(Var R_d)`.
The [delay enclosure](../../_appraisal/algorithms-fastModem/fast_fsk_terminal_neighbor_bound.cpp)
gives `Var R_d ≥ 997000 s⁻²`. Therefore an observed reference 15.625 Hz
from a legal tone gives a same-time magnitude bound after charging
at most 0.098323 times the RMS outer response, in addition to native
estimation and channel-motion errors. Close-ray cancellation cannot
make this allowance infinite. Its use depends on the two-ray model
and the observed outer reference. An independently fitted arbitrary
set of near-legal lines remains ill-conditioned, and a higher-rank
path law can null all legal frequencies while passing an outer comb.

Repeated terminal tests have two different probability costs. A
positive-marker statistic selected from the observed candidate family
must pay for the full predetermined search. A raw absence claim that
passes every retained cell can be wrong only if a true cell loses
coverage or its protected statistic misses. The latter event can be
charged across true positions, rather than across all false cells
that happened to be searched. These are separate events and any
calibration or timing guard used to retain the true cell needs its own
coverage. Continuation or reacquisition must preserve the absolute
public calendar used to count opportunities. A new logical file
cannot restart a per-hour probability budget.

For example, a scan that consumes complete 44-symbol groups at
31.25 baud with 100 ppm clock allowance and at most 24 seconds of
retained support needs fewer than 2,578 group positions per audio
hour, provided duplicated or shifted closing hypotheses use the
same bounded position budget. With 20 raw apertures and four legal
tones, a 0.001/hour raw-miss allocation is then about `4.85e−9` per
true aperture and tone. A separate positive test over four guards,
eight clock cells, at most 1,217 offsets and two registered waveform
phases would require about `4.98e−12` per candidate for the same
allocation. The actual receiver must enforce the declared attempt
cadence and include the anchor, calibration and covariance events;
counts from a single decoded file cannot supply this bound.

Repetition carries different information for physical occupancy and
absolute sample timing. Minn, Bhargava and Letaief used explicit
training-symbol structure and a subsequent channel estimate to sharpen
a periodic timing metric in multipath. The Fast parity projection
deliberately gives the same marker-null result at different phases of
the periodic waveform. Its absolute group timing still comes from the
active preamble and pilots. Keeping this distinction avoids treating
periodic correlation as evidence for a discarded epoch.
[Minn, Bhargava and Letaief, IEEE TWC 2(4), 822–839](https://doi.org/10.1109/TWC.2003.814346).

The scoped static joint fit kept 72 whitened coordinates from the
native `C,D` observation and computed their correlated covariance
from the actual 17-tap stencil. Healthy clean input had a best
lawful-alternative distance of 3.204 against the 0.290 diagnostic
radius. Ordinary and isolated continuing overlays instead had
terminal-only distances of 12.753 and 10.259. At a physical 1 ms
two-ray notch, an isolated lawful tone added just `1.12e−8` raw RMS
while the terminal remained visible at 0.10567 raw RMS. Both
hypotheses fit that observation even with the clock and waveform
known. The shape search
used sampled clock, epoch, delay and phase cells, and its radius
is a fixed diagnostic quantity.

The periodic waveform at 44.1 kHz needs all five fractional
boundary phases. A native fixture produced the combined reference
with the canonical rational FSK sample calendar, then used the
native fixed-rate converter to 48 kHz. For 16,896 settled samples
with a fixed 0.978125 ms reflection, the maximum raw difference
was `6.26e−7`. Replacing the fractional offset with a whole-sample
restart for the broadband template raised it to 0.11726.
The matching 48, 96 and 192 kHz fixtures gave exact zero in
this fixed-clock test. Time-varying phase and end-to-end
acquisition at those rates are separate measurements.

### Central occupancy with fourth differences

For known clock and an exactly periodic terminal, applying the
five-slot contrast `[1,−4,6,−4,1]/6` at the same intra-slot sample
phase cancels a cubic transfer envelope. Stable causal multipath
preserves periodicity once the waveform fills the actual path
support. The filter weights alternate with the legal Q4 sign, so
any matching neighboring occurrence adds a nonnegative contribution
to the central legal tone for a constant transfer. This holds for
any DATA label sequence. Slow variation needs its own bound. For
center response `H₀` and neighboring responses `Hⱼ`, the legal
projection along `H₀` has margin at least
`|H₀| − Σ |wⱼ| |Hⱼ − H₀|` with exact orthogonal tone projections.
Receiver noise, oscillator phase, converter support and every clock
cell remain separate from that inequality.

For ideal Gaussian Doppler width `B=2σ`, the complex terminal residual
with normalized transfer variance one is computed from
`Σᵢⱼ wᵢ wⱼ exp(−(πBT(i−j))²/2)` for 32 ms slots. At 0.5 Hz,
the fourth-difference RMS is `1.08612e−5` versus `0.00218581` for a
central-normalized second difference. White-noise RMS increases from
`1.22474` to `1.39443`, and the linearized Brownian phase RMS from
`0.707107` to `0.745356` times the one-slot increment RMS. At 10 Hz,
the ideal Doppler RMS changes from `0.59968` to `0.51853`. The
fourth difference only offers strong Doppler rejection in the slow
regime. The [reproducible calculation](../../_appraisal/algorithms-fastModem/fast_fsk_terminal_difference_moments.cpp)
also gives an independent Gaussian even-moment upper bound. An
initial measured implementation lacked the second future slot in
each final DATA aperture. Those apertures cannot score absence
until the required native samples arrive.

The padded native diagnostic scored 872,560 retained clock/offset/aperture
combinations without missing samples on seed 294607873. In the clean
terminal the maximum central-normalized second-difference coefficient
was 0.011618, and the fourth-difference maximum was 0.012415. The
smaller theoretical moving-path term did not lower this particular
measured maximum, consistent with the separate white-noise cost. The
projection alone does not establish contemporaneous gain or trigger
source release.

Receiver alternatives need to preserve these distinctions. A recent
noncoherent likelihood receiver for chirp spread spectrum integrates
Rician channel statistics and improves symbol decisions under its
multipath model. Its waveform and symbol statistics differ from the
Fast FSK pair of public DATA and terminal hypotheses. Iterative
CPM equalization over frequency-selective channels can trade a cyclic
prefix and FFT-based message passing for better symbol decisions, with
different transmitted framing and scheduling costs. The central
contrast above is only a terminal occupancy comparison and does not
replace a positive preamble and DATA servo. [Nguyen, Bedeer and Barton,
2026](https://arxiv.org/abs/2604.13778), [Liu et al., 2024](https://arxiv.org/abs/2408.07385).

### Tracking and contemporaneous terminal gain

An independent radio oscillator requires another observable besides one
received tone. Two known analog frequencies give a frequency-difference
measurement for sample-clock scale and a mean-frequency measurement for
additive RF shift. Under diffuse motion, the entire declared RF family
can remain in the DATA soft-decision comparison while positive tone
transitions renew the timing family. The private two-cycle radio tests
authenticated both cycles at 1 Hz / 2 ms in Q4 and 10 Hz / 3 ms in Q2,
including opposite RF and sample-clock extremes. This establishes DATA
recovery in those trials. At the Aurora extreme, the remaining end-marker
separation fell to 2.35× on one last-slot overlay. Those prototypes did
not use the DATA result to grant physical completion. The staged
stationary receiver and its analog audio controls are recorded under
[SSB-profile physical audio timing](../../docs/validation.md#fast-ssb-profile-physical-audio-timing).

Variable-step frequency-offset-compensated LMS provides a recent
comparison for continuously tracking channel, carrier and sample-clock
state. The authors derive a tradeoff between adaptation lag and noise
when the receiver knows the transmitted waveform. That result supports
separate tracking state on the public training. Establishing which
continuing DATA waveforms a stationary or moving terminal can exclude
requires separate physical observations and disturbance bounds.
[Pärlin, Byman, Meriläinen and Riihonen, IEEE TSP 74, 4258–4272](https://arxiv.org/abs/2512.10832).

Two recent underwater studies give independent evidence for short-memory
equalization under changing multipath. Dual-projection sliding-window RLS
uses a local basis to follow motion. A forward/backward prediction equalizer
reports linear per-update complexity and 4PSK and 16QAM sea trials over
700 m. Both support testing local, continuously renewed channel estimates
instead of fitting one response across a coding cycle. Their measured gains
are for those receivers and waveforms. FSK still needs separate proof that
the current DATA and terminal alternatives are observable through its
short apertures. [Sliding-window tracking](https://doi.org/10.1016/j.dsp.2025.105612),
[prediction-based phase tracking](https://doi.org/10.1016/j.sigpro.2026.110790).

For a marker whose frequencies lie on the 125 Hz grid, all 32 ms
public symbol boundaries are multiples of the same 8 ms period.
The exact local sample phase at native tick `n` is
`(125 n mod Fₛ) / Fₛ`. A repeating table needs `Fₛ / gcd(Fₛ,125)`
frames. At 44.1 kHz it takes 1,764 frames to repeat those fractional
boundaries. An exact sparse Golay reference converted by the native
converter to 48 kHz had a maximum 8 or 32 ms parity defect of
`7.75e−7` in a stationary 0.978125 ms reflection control. The 48,
96 and 192 kHz controls and the common 40 ms period gave exact zero.
This was a stationary source-raster and converter comparison.

Harmonic powers of a stationary two-ray response are invariant to a
common shift of epoch even when no individual clock hypothesis identifies
an exact waveform phase. At equally spaced reference frequencies `j F`,
the even and odd parts of the power response are `A+B cos(jδ)` and
`C sin(jδ)`, where `δ=2πFd`. They allow interpolation to a legal tone
from neighboring marker powers. For `r=f/F`, the even part at `r` is
`E₁+(E₁−E₂)(cos(rδ)−cosδ)/(cosδ−cos(2δ))`, and the odd part is
`O₁ sin(rδ)/sinδ`. The sinc form has a finite limit at zero delay.
Differences of even samples and the odd samples each obey a
three-term cosine recurrence that can narrow the delay interval
using measured power uncertainty. Estimating the difference of
complex harmonic levels between apertures after common phase
transport permits the same test on |`H(t₁)−H(t₀)`|². The test must
enclose its thermal and moving-response terms and withhold at a true
legal-tone null. It requires the declared two-ray structure and does
not assume distant marker power precludes a notch.

The [power-model calculation](../../_appraisal/algorithms-fastModem/fast_fsk_terminal_power_model.cpp)
also covers the native simulation's cubic fractional-delay stencil.
Normalize that stencil at the center frequency and divide its residual
by differential delay only after canceling the zero-delay factor. For
the four `±125,±250 Hz` reference lines, calculate the nearest-power
error from signed responses of individual taps and pairs of taps before
summing their interval radii. At 48 kHz this covers 49,204 target/delay
cells through 1.001 ms and center offset ±0.402 Hz. The resulting power
error is at most 0.002249 times the upper observed mean reference power.
The raw FFT or projection covariance, source converter ordering and
within-aperture clock motion still carry separate allowances.

Physical source support and waveform variation need separate checks.
At a fixed 0.999 ms reflection, a 1,376-sample aperture plus its native
interpolation halo still included 22 changed samples after 44.1→48 kHz
conversion when an adjacent legal tone was changed. A 1,280-sample
centered aperture with the same halo contained zero changed samples
in the matched 44.1, 48, 96 and 192 kHz software-converter controls.
For an affine clock declared with relative bound `c`, an absolute
public boundary is propagated using `t/(1+c)` and `t/(1−c)` outward.
The linear `t(1±c)` shortcut missed one tick at 33 boundaries in the
65.28-second case.

### Binary frequency diversity for very rapid motion

Within the tested Aurora 10 Hz / 3 ms two-tone envelope, the native
weak last-slot overlay supplied an ideal distance of 24.86 thermal
standard deviations using its complete received difference. Projecting
out an affine moving marker left 22.17, below the fourfold diagnostic
distance of 23.99. A different healthy slot retained 83.42 under the
same measured procedure. These holdouts limit gains from changing the
marker while retaining a single narrow tone per occupied slot.

A common periodic phase term `β sin(2πmt/T)` preserves envelope,
continuous symbol-boundary phase, and the binary instantaneous
separation `2/T = 62.5 Hz`. Its frequency lines for the two labels
are on the disjoint residue classes `mn−1` and `mn+1` when `m=4`.
Every stationary causal filter preserves this separation over an
entire repeated slot. A two-ray channel cannot null all lines of
either label at a differential delay `0<d<T/m` when that label
has two consecutive nonzero lines. Those lines experience distinct
relative ray phases. Crop, clock, converter and moving responses
still matter, and close-path cancellation can make all received
amplitudes small.

At the same peak, 31.25 baud and audio passband, the private m=4,
β=4 native waveform increased the matched weak-slot distance from
25.00 to 35.76 through the same 161-tap SSB filter. The pure crop
retained 31.39. A one-cycle phase sweep with the same instantaneous
width had almost coincident branch subspaces once independent affine
path responses were admitted. The frequency placement matters in
addition to the sweep width. These are waveform and conditional
oracle comparisons. They neither verify streaming DATA recovery
nor establish physical completion with an unknown moving channel.

### More than two independent acoustic paths

The moving four-reference receiver observes offsets −250, −125, 125,
and 250 Hz relative to the acoustic center. A stationary five-tap
construction with delays 0, 0.25, 0.5, 0.75 and 1 ms can preserve the
same complex gain of one at every reference while exactly canceling
any one legal 4-FSK tone. Set `z(f)=exp(−2πif·0.25 ms)` and choose the
tap coefficients from the degree-four polynomial
`H(z)=1−∏(z−zₘ)/∏(zlegal−zₘ)`. The existing two-ray expression gives
a legal-tone amplitude lower bound above 0.93 for those observations.
The construction uses high realized tap energy. A stochastic bound
can charge the probability of such coefficients after independently
calibrating total path power, while a deterministic bound based on the
four levels alone fails.

Using complex observations with bounded phase alignment permits
interpolation instead. The fourth divided difference for each ideal
path is bounded by `(πD)^4 ∏|flegal−fₘ|/4!` when its delay is centered
in the maximum support `D`. It is at most 0.003902 for the four legal
tones and `D=1.001 ms`. The native cubic interpolation uses a sum of
integer-delay paths with bounded coefficient L1 norm. Including the
native lag extent and the tested sample-clock range gives 0.007467
before the transmit converter and within-observation phase motion.
These are per-path waveform bounds. Projected observation noise and
path variation require additional allowances. The [standalone
calculation](../../_appraisal/algorithms-fastModem/fast_fsk_terminal_delay_profile_bound.cpp)
and [reference results](../../_appraisal/algorithms-fastModem/fast_fsk_terminal_delay_profile_bound.txt)
reproduce the ideal counterexample and these analytic bounds.

Delay-profile independence is available for some receiver observations.
Under independent proper Gaussian paths with a common normalized time
covariance, each delay contributes a constant complex multiplier on a
long known tone. The projected covariance normalized by actual received
tone power is independent of the tap powers and tap count. For a general
fixed waveform it is a positive, tone-normalized mixture of per-delay
covariances. An upper bound can evaluate every possible single-delay
atom. With the native cubic delay, each matrix numerator and reference
power denominator is degree six in fractional delay. Bounding the
matrix with directed Bernstein coefficients encloses the continuum.

The [native calculation](../../_appraisal/algorithms-fastModem/fast_fsk_continuous_delay_covariance.cpp)
covers delays through 48.003 input ticks at 48 kHz. Startup covariance
matches the equal-two-ray case for the examined projection. The largest
variance of a projected pure DATA interior changes by 0.048%. A single
late path increases the 32 ms transition variance to at least 1.99987
times the equal-two-ray upper bound. The uniform native converter and
separate real and imaginary Gaussian interpolator-origin allowances
raise the full transition bound to 0.00018430 in the tested normalized
units. The calculation treats local clock and phase allowances
separately. An RMS Doppler width alone cannot identify the normalized
covariance. [Reference results](../../_appraisal/algorithms-fastModem/fast_fsk_continuous_delay_covariance.txt)

Acquisition needs a calibration valid for the waveform hypothesis it
is testing. A long lowest-tone filter measurement can bound motion
under a genuine settling tone. An ordinary-calendar rival can send
other tones during that same history. The same measurement can then
underestimate its path power and reject it using an invalid motion
allowance. One candidate repair reuses preprojected, fully contained
lowest-tone observations from the forced pilots of each rival. The
lower covariance bound must cover every retained clock, position and
delay profile before using it to exclude a rival.

Across six 33-second native controls, a shared fixed raster evaluated
4,125 tone apertures and 2,819 ordinary phases in 39–44 ms with about
132 kB for the projection bank. For common 0.5 Hz Gaussian Doppler,
16 contained historical observations gave a prepared covariance floor
of at least 0.82625 in the normalized units. At actual analytic power
0.16, the true-phase power uppers were 1.26–2.46. When an alternative
could have started late, only four future observations were forced.
The corresponding true-phase uppers widened to 92–156. The method
bounds the calibration cost but needs other source evidence to keep
the late-start alternatives observable. Temporary native receipts are
in `local-evidence/fast-moving-startup-rival-calibration/` during that
comparison.

The final shared implementation took 5–9 ms for nine native controls
with cached constants and a bounded positive-series Gamma inversion.
At the true phase of a late-start rival, applying historical pilot
assumptions to preceding ambient noise falsely returned power upper
bounds below `1e−4`. Using only the four guaranteed future pilots
gave valid but loose upper bounds of 61–104. A minimum over the paid
white-noise upper bounds is valid because each residual also encloses
noncentral signal energy. A minimum across the waveform-dependent
path-power bounds has no corresponding guarantee.

A native startup alternative moves the same 18 legal opening symbols
after 4.288 seconds of active settling. The reader then observes a
22.528-second lowest-tone run, the four distinct scheduled tones and
the remaining practice groups. First DATA stays at 42.368 seconds.
All 2,819 ordinary phases that could explain the early word have
sixteen contained lowest-tone pilot crops in their future. Two matched
moving captures with common 0.5 Hz Gaussian Doppler excluded every
phase at 12.25× and 15.04× and acquired at about 34.96 seconds. Restricting
the same observations to four future calibration crops reduced the
minimum margins to 1.17× and 1.94× and failed both. Two matched
late ordinary starts after ambient-only history were withheld. An
independent tail test also rejected two single-carrier and two mixed-
carrier imitations of the early opening. This qualifies the bounded
startup comparison for those fixtures, separate from DATA, terminal,
permanent low-tone suppression and arbitrary RMS-spectrum validation.
The study is in
`local-evidence/fast-moving-startup-rival-calibration/early-calendar/`.

A width specified by RMS alone admits rank-one temporal components
and arbitrarily large fourth moments. With spectral mass `ε/2` at each
of ±`F` and the remainder at zero, the second moment is `εF²` and the
fourth is `εF⁴`. Holding the second fixed while increasing `F` makes the
fourth unbounded. A Gaussian distribution of tap amplitudes leaves this
problem intact. A fourth-moment receiver bound needs a specified
spectral law or independent high-frequency constraints. A first-
derivative bound can use the second moment directly, with different
tracking and measurement requirements.

On the corrected eight-reference receiver's actual two-component
projections, a native cubic-delay and continuous clock enclosure gave
second-moment kernel norms of 0.047015 and 0.028828 seconds for the
predicted gain and legal residual. Brownian and converter interaction
increased the bounds. Replacing the ancillary reference curvature
allowances with second-moment bounds as well gave 1.622× separation
at a measured legal gain of 0.231762 and 3.235× at gain 0.30.
Gains 0.40 and 0.50 exceeded fourfold in that one tested geometry.
An explicit spectral mass at ±37 Hz preserved second moment 0.015
while raising the fourth moment to 20.535. Those observations are
local sufficiency bounds without a complete physical confirmation
claim. Reproduction is in `local-evidence/fast-moving-rms-native-kernel/`
while refining the current-channel observation.

For a finite delay support `D`, the reference power `|H(f)|²` has
frequency variation from delay differences no larger than `D`.
For equally spaced reference lines the complex exponential
interpolation remainder is bounded by
`(2πD)^N ∏|f−fᵢ|/N!` at a legal tone. With 16 symmetric lines at
multiples of 62.5 Hz through ±500 Hz, this factor is below
`2.26e−11` at 1 ms. For independent proper Gaussian path gains,
the signed error is a zero-trace quadratic form. Its Frobenius
and operator norms are each bounded by this factor times the total
path variance. The bound does not require a two-ray geometry.

The small interpolation remainder did not make the full raw
measurement usable. A native 1,280-sample fit allowing each reference
its own affine complex response and a legal tone produced severely
amplified observation variance near the outer legal tones. All
four clean flat-channel controls lacked a positive lower bound.
An eight-line control helped the inner tones only. Stationary-only
fits were better conditioned, while a real 100 ppm mismatch made
legal-only energy leak into their marker estimates. A dense marker
must account for the shared physical structure of its oscillator and
moving response, including residual model error. The direct
same-frequency Walsh alternatives also lacked thermal margin once
their causal converter and delay support left only short pure chips.

Wider 125 Hz spacing gives a different trade-off than the dense grid.
Keeping ±125 and ±250 Hz and adding ±375 and ±500 Hz leaves the
joint nominal affine fit with a Gram condition number under 425 in
the 1,280-sample aperture. The native cubic interpolation remainder
falls below `1.04e−5`, compared with `0.00446` for the four-line
comparison. Holding the same analytic peak increases the calculated
weighted I/Q thermal allowance from about 0.016 to about 0.032 in
the tested units. This calculation assumes the reference epoch. A
streaming receiver must transport the observed phases through every
compatible clock and arrival state. The first eight-line streaming
checks passed the index of a reference line as the interpolation
target. The interpolation then selected that existing line instead of
predicting the legal DATA tone. Whole-file results from that comparator
cannot establish physical observability. The independent aperture
calculation uses the actual legal frequency. The
[nominal aperture calculation](../../_appraisal/algorithms-fastModem/fast_fsk_terminal_harmonic_geometry.cpp)
and [results](../../_appraisal/algorithms-fastModem/fast_fsk_terminal_harmonic_geometry.txt)
serve as references for a phase-aware comparison.

Finite-delay structure can reduce independent frequency fit dimensions.
Recent prolate basis work treats explicitly bounded or doubly sparse
delay-Doppler families. The reusable idea here is to enclose the discarded
part of every delay atom of the actual raw projector. A sparsity assumption
or an RMS-only Doppler width does not supply that enclosure. [Benzine et al.,
2025](https://arxiv.org/abs/2504.13762), [Mohebbi, 2024](https://spectrum.library.concordia.ca/id/eprint/994969/).

Payload rejection, fit conditioning and omitted channel response require
separate checks. A well-conditioned calibration fit can still absorb an
ordinary DATA overlay. This can bias the estimate even at high SNR when
the projected DATA term survives. Verify the actual projected lawful
columns independently of rank selection and charge the discarded
delay response. [Romano et al., September 2026](https://arxiv.org/html/2609.00937v1).

The corrected raw projection selects the lawful tone after the eight
reference fields. It recovered the legal notch in four native
deterministic controls while the other reference lines remained
visible. Whole-stream results were less favorable. Both previously
successful two-ray DATA fixtures authenticated two cycles with zero
wrong signs. The corrected receiver scored zero terminal credit over
the full 579.8-second received trace in each case. First- and last-slot
continuation controls also withheld release. Those negative controls
alone do not qualify the terminal because the paired healthy waveform
failed too. The exact detector and receipts remain under
`local-evidence/fast-moving-common-receiver/plateau-join/recovery/complex-terminal-study/v5-eight/frozen-centered/`
while the arrival-phase geometry is being checked.

The shared finite-delay follow-up fit coupled complex levels and slopes
with Chebyshev degrees four through seven on the same 1,280 real samples.
It retained an independent signed legal component and enclosed each
discarded delay response over the native cubic cells and clock range.
Degree six reduced the projected white-noise factor from 0.16382 to
0.15415 in a healthy aperture. Lower degrees incurred larger omitted
response terms. The known-time edge cases still fell below fourfold
with every tested degree. Exact fractional-delay legal notches stayed
inconclusive and a measured first-slot overlay vetoed all 663 candidate
crops at degrees five through seven. The reduced model passes these
local counterchecks while the healthy cases remain insufficient.
Temporary receipts are in the `finite-delay-coupled/` study beside
the corrected eight-reference experiment.

### Absence at the DATA receiver's sensitivity

An exact channel null can suppress a transmitted legal tone while the
terminal stays observable. Physical completion is absence of supported
activity, with explicit assumptions about fades and false ends. Preserve
the independent positive terminal and the six seconds of completely
scored input. Preserve a veto from a measured legal continuation whenever
the calibrated raw projections support it, including first and last slots.
[Physical completion contract](../../docs/robust-manual-capacity.md#physical-completion-and-security).

The projected moving DATA observer accepts a label only if its distance
gap exceeds four times its disturbance radius. Its gap is bounded by
the norm of the joint DATA projection. On the exact aperture that would
serve DATA at each candidate epoch, subtract a positively fitted marker
whose estimation cannot absorb legal DATA. The projected residual norm
plus a bound on marker estimation error encloses the observation the DATA
receiver could have validated. Comparing it with the unchanged validity
threshold gives a candidate absence test without a hypothetical minimum
received tone level. The comparison needs a margin on the complete
operation. Production paths that emit soft FEC evidence without a certified
label require a separate bound covering that evidence as well.

The native comparison cleared the four matched healthy groups at their
full same-law aperture, while a separate raw legal veto intercepted each
of the original continuation and first/last-slot overlays. The original
independent terminal guard rejected ambient noise. That guard still
left 625–709 possible arrival cells. Their genuinely contained DATA
apertures had only 674–758 samples. A quadratic bound on the difference
between two tone projection energies improved those cases without
clearing every healthy group. Every sampled width at or above 992
samples cleared all four groups, an observation specific to those
inputs and not an admission rule. Fit noise and phase and clock
uncertainty dominated the residual. A separate timing witness during
the terminal is being evaluated. Temporary receipts are in
`observable-continuation/` beside the coupled-delay experiment.

A 5–11 kHz opposite-chirp witness supplied no timing certificate
under its native converter, clock and path allowances. A sharper
3/6 kHz carrier transition with an independent tone identity closed
one two-ray replay at a 208-sample arrival width and fourfold reserve.
The five- and nine-path comparisons missed that reserve. The fixed
pair has an exact structural failure. With four equal positive taps
at 0, 0.25, 0.50 and 0.75 ms, write `z=exp(−i2πf·0.25 ms)`. The response
`1+z+z²+z³` vanishes at 3 and 6 kHz and adds constructively near the
legal 4 kHz tones. In the tested clock range, all four DATA amplitudes
retained at least 0.9965 of constructive gain. More repetitions of
those carriers cannot repair this case. These native results remain
in `local-evidence/fast-moving-terminal-timing-witness/` during
same-frequency timing work.

The same-tone comparison puts a `+/−/+` phase pattern in one slot
on each legal DATA carrier in turn. The settled projections on either
side of a sign reversal share the carrier's propagation response. The
test excludes the complete delayed and filtered transition region and
charges the observed clock family and the short-time motion. A separate
signed check removes both quadratures of a common affine response, so
an isolated phase jump alone cannot verify the pattern. Signs in the
training waveform can improve timing resolution, while multipath
still distorts the edges. [Minn, Bhargava and Letaief](https://personal.utdallas.edu/~hxm025000/TWJul03RobustSync.pdf).

At 48 kHz, the two-, five-, nine- and four-path off-band-null fixtures
gave true-containing timing widths of 193, 220, 198 and 201 ticks at
fourfold reserve. The per-carrier timing intervals had an empty
intersection on the staggered counterexample. A coherently translated
copy did locate its own shifted time. A complete receiver must tie that
observation to the independent physical calendar and preserve the legal
DATA veto over the original arrival range. Qualification of the full end
interval remains open. Evidence remains in the `same-tone-phase-step/`
study beside the off-band timing witness. A recent adaptive CPM timing
study uses one slowly changing gain and white noise. Its reported
performance is scoped to that model. [Liu et al., 2024](https://doi.org/10.1049/cmu2.12809).

An evaluator-only replay supplied the true group epoch with a ±117-tick
interval to the end calculation while leaving the original broad guard
and coherent DATA veto intact. All sixteen DATA positions and every
reachable contained aperture endpoint passed in five consecutive
healthy groups. They supplied 337,665 native ticks (7.0347 seconds) of
physical evidence. The largest upper-to-threshold ratio was 0.7965.
This establishes timing sufficiency for that one frozen input.
Incoming timing accuracy and receiver service at capture speed remain
open. The timing-only native replay is retained under
`observable-continuation/oracle-timing/`.

The native waveform bridge replaced only four guard slots. Non-witness
transmit frames and the protected END and DATA projections through the
native converter matched the original waveform. Three exact rendered
groups in each of the two-, five- and nine-path profiles retained the
true timing in widths of 154–209 ticks. Continued ordinary DATA and the
earlier terminal without the phase pair withheld timing in all three
groups. These short captures used a fixed nominal prior after a settled
prefix. Step-to-step timing transfer during a full stream remains a
separate check. Receipts are under
`local-evidence/fast-arbitrary-pdp-fixtures/phase-witness-bridge/`.

The all-aperture oracle replay covered roughly 1.78 million aperture and
tone comparisons per group. Warm scored groups took 2.74–3.12 seconds
on a pinned logical CPU, against a 1.408-second cadence. Independent
dense parity checks accounted for much of the cold cost. In the warm
path the aperture rectangle took 1.85–2.13 CPU seconds and the direct
broad veto took 0.83–0.92. Each remains in the tested workload until
an equivalent faster implementation is measured. The matched
first-slot overlay withheld every one of 240 captured groups.

An equivalent native service comparison evaluated the same five oracle
groups on three separate physical cores in 0.781–0.822 seconds per
group. An FFT broad-veto projection with dense fallback at uncertain
crossings preserved the original receipts and reduced the healthy veto
stage to 0.050–0.057 seconds. The measurement excludes the new timing
observer and eager geometry preparation. A separate full input with
the measured timing adapter authenticated both cycles and withheld
completion. The broad veto correctly identified the new legal
timing carrier in 234 of 240 groups. All decisive apertures were for
the first DATA slot and began 140–985 ticks before the simulated DATA
boundary. The source had placed a timing tone in the preceding slot.
Only five groups reached timing evaluation, and each lacked a
certified timing receipt. Separating the timing tone from the full
inherited DATA support repairs the first conflict. The adequacy of
the measured timing evidence remains a separate question.

Moving that witness from the slot immediately before DATA to public
slot 16 left every inherited DATA aperture at least 782 ticks clear
of the timing waveform through the full 240-group bound. This check
includes clock, converter and causal delay. Some of the older broad
END apertures can still intersect the witness late in the capture.
The full received-timing replay in a 0.5 Hz / 1 ms Gaussian two-path
channel authenticated both cycles and recovered the exact source with
zero wrong signs. Five directly verified timing groups provided
337,262 credit ticks (7.0263 seconds) at a minimum 4.46379× separation.
A first-slot continuation control received the full input and earned
zero credit. One actual receive call took 63.16 seconds. The cold
geometry cost exceeds the input budget and keeps this implementation
out of the operating receiver. The exact native receipts are in
`local-evidence/fast-arbitrary-pdp-fixtures/phase-witness-bridge/`.

The complete fractional-delay transfer follow-up bounds the real
native converter and cubic delay over 0 to 1 ms at 48 kHz and
±100.011 ppm. Its lower settled 4 kHz gain is 0.998351, the legal
tone gain upper is 1.003131 and the cubic coefficient L1 upper is
1.631131. The DATA motion allowance uses physical time through the
reciprocal clock conversion. With these bounds, a matched two-path
transfer and a five-path input with noninteger delays returned the
exact source at 4.608× and 4.761×. The weak first-slot overlay earned
zero terminal credit through the full capture. Both results use the
same declared Gaussian time covariance. The native bound and replay
are in `local-evidence/fast-moving-general-transfer/`.

An independent covariance check corrected the final step from an
odd-length sample grid to its exact midpoint. The earlier formula
assigned a half-tick interval where the odd grid needs one tick.
Sixty native comparisons of the corrected paired and diagonal
covariances agreed with the direct finite sums to relative variance
error at most `7.4e−14`. The corrected healthy two-ray run retained
exact DATA and gave a minimum separation of 4.4637177×. Its first- and
last-slot pulse and continuous overlays each withheld throughout their
complete capture. A separate holdover comparison suppressed four
direct timing updates after the first accepted observation. The
physically propagated interval grew from 208 to 262.07 ticks and
continued to contain the evaluated truth. Its width grew from the
certified clock bound and actual elapsed samples. Holdover has its
own retained geometry receipt under `observable-continuation/received-timing/holdover/`
beside the corrected eight-reference experiment.

The optimized receiver prepares immutable geometry during DATA and
binds the current calibrated uncertainty when scoring. The first
cold execution no longer blocks capture for tens of seconds in the
matched replay. Through the native production PCM queue at capture
rate, two complete private transfers on three Ryzen 5 PRO 5650U
physical cores recovered the exact two-path and late-dominant
five-path sources. The longest calls were 0.926 and 0.708 seconds,
with queue peaks of 40,790 and 32,632 out of 318,336 samples. Both
used synthetic PCM at its actual sample cadence. These were receiver
service tests, separate from physical-room or general spectrum
qualification. The optimized same-source control preserved zero
credit on the first-slot continuation. Native parity and pacing
receipts are in `local-evidence/fast-moving-terminal-service/received-integration/`.

The forward opening, full fractional-delay bound and optimized scorer
are now combined in one native candidate. The verified post-opening samples
supply the only observed calibration for both DATA and terminal timing.
The candidate finished the equal two-path and late-dominant five-path
replays while preserving the 42.368-second first DATA boundary. Three
timing-aligned legal overlays withheld completion even after both original
coding cycles authenticated. Late ordinary, single-carrier and mixed-carrier
controls withheld startup. This comparison uses the common Gaussian Doppler
model. [Native comparisons](../../docs/validation.md#moving-acoustic-4-fsk-qualification-trial)

An early RMS-only diagnostic reported an upper-to-threshold ratio of
1.222, compared with 0.695 under the declared Gaussian spectrum.
Its joint DATA projection used the full 1,382-sample aperture, while
an older helper bounded several ancillary terms on 1,280 samples.
Use the separately reproduced within-aperture covariance results.
The reported combined margin needs a full-width recomputation. The
DATA threshold itself still uses the declared spectral law. The
temporary native record and correction are under
`local-evidence/fast-moving-rms-native-kernel/observable-continuation/`.

Jointly projecting the measured complex sum of the terminal marker
lines reduced the full-width upper-to-threshold ratio from 1.0834 to
0.8636 on one healthy held DATA aperture. The paired weak lawful
overlay kept a ratio above one and independently triggered the raw
veto. The projection includes coefficient uncertainty and a common
clock effect on the measured levels. Its path-motion comparison still
uses an affine source clock. The measured operator and signed
injection controls are in the `coherent-level/` study beside that
record. Complete terminal service under the broader model remains open.

On 192 separately captured native DATA apertures, an exact projected
second-moment operator kept 119 fourfold decisions at the unchanged
threshold. All 119 agreed with the independently logged transmitted
tones. The Gaussian comparison gave 127. The new bound covers the
full fractional-delay family and pays reciprocal clock factors.
It uses an independently supplied absolute spectral moment, which
was conditional on the Gaussian fixture in this comparison. A
declared RMS width alone leaves the absolute spectral energy and
its calibration unresolved. Continuous spectral components that
alias to the same discrete response also leave the raw samples
indistinguishable while changing the continuous moment. The temporary
native probe is in `local-evidence/fast-moving-broad-rms-data/`.

A real single-carrier calibration also has a conjugate-image ambiguity.
At calibration frequency `f₀`, a proper Gaussian path level `B` at
Doppler `−2f₀` produces `Re(B exp(−i2πf₀t))`, identical to the
stationary observation with level `conj(B)`. Matching the linear
converter and delay scalar preserves this identity. On a different DATA
carrier `fₖ` it produces frequency `fₖ−2f₀` instead of `−fₖ`.
The ambiguity survives an exactly centered declaration with a specified
second moment. One law assigns normalized weights `1−2b, b, b` to
`0, −3f₀, +3f₀`. Another assigns `1−4b, 2b, b, b` to
`0, −2f₀, +f₀, +3f₀`. Both means are zero and both second moments
are `18b f₀²`. Both produce the same real pilot law at absolute
frequencies `f₀, 2f₀, 4f₀`. A different known carrier separates the
images even with these matching declarations.

In two full legal apertures, the image residual after removing the
DATA carrier's constant complex level had norms 18.76 and 18.43 per
unit image amplitude. The corresponding calibration residual was below
`2.1e−13`. An observation of one fully resolved proper Gaussian path
also leaves a population-power upper-confidence factor
`1 / [−log(1−α)]`, or 499.5 at `α=.002`. This argument concerns
population power. Learning the realized amplitude of a known spectral
atom gives a different predictor and uncertainty.

For a constant-level DATA model, a joint observed-gain ratio can eliminate
the unknown common path-power scale. In whitened Gaussian coordinates,
let `C` be the rank-two constant I/Q Gram matrix with nonzero eigenvalues
at least `λP`. Let `B` be the perturbation Gram matrix with operator norm
at most `bP` and trace at most `sP`, for total path power `P`. The signed
matrix `B−ρ²C` has two eigenvalues at most `−(ρ²λ−b)P`, and its positive
eigenvalues sum to at most `sP`. For `ρ²λ>b`, an independent chi-square
with two degrees of freedom in the two negative directions gives failure
probability at most `1−exp(−s / [2(ρ²λ−b)])`. This uses joint Gaussian
coordinates and does not require independent fitted level and residual.

The exact admitted two-line spectrum at `±0.25 Hz` yields a stronger
counterexample for the constant-level strategy. Independent Gaussian
coefficients control the cosine level and sine excursion. On 64 native
DATA apertures, the observed fourfold comparison had room for at most
0.119781 relative motion after thermal, clock and phase allowances.
The analytic two-line law exceeds that room with probability at least
0.005095 within the assumed population. Even the noiseless fourfold
limit of 0.20 has failure probability at least 0.001675. These are
failures of a claimed disturbance radius, rather than measured wrong
signs or decoder failure rates. The required ratio at the existing
allocated per-aperture risk could not certify the tested apertures.

Fitting a freely varying complex slope from the same aperture also
shrinks the worst measured principal-angle separation between adjacent
legal tone spaces. The minimum residual fraction was 7.42–8.71% across
the tested widths, versus 84.21–86.83% with constant coefficients. This
does not rule out estimating the realized slopes from independent
observed pilot intervals. Using only their center samples has exact
blind Doppler frequencies at the reciprocal of the center spacing.
The full pilot waveform can retain the missing information.
The probe remains in `local-evidence/fast-moving-broad-rms-data/calibration/`.

A fixed native prediction matrix can be analyzed directly on the
remaining DATA or terminal observation operator. If `A(d,ν)` maps a
single delay–Doppler atom to observed pilot rows and `B(d,ν)` maps it
to a scored payload or terminal row, the residual is `B(d,ν)−L A(d,ν)`.
Bounding that residual over the declared delay support and second moment
uses the measured pilot realization and avoids substituting a fitted
spectral shape for the model class. Finite-SNR underspread capacity
results also permit spectral tails, with a known channel law. They do
not give a detection guarantee with unknown law and finite observations.
[Moklyachuk](https://doi.org/10.19139/soic.v3i4.173),
[Durisi, Morgenshtern and Bölcskei](https://arxiv.org/html/0905.0619v1)

In a standalone operator calculation, each of the eight DATA rows
applies to the explicit difference from the target tone's complex
midpoint level. The same Doppler divisor applies to the pilot and DATA
operators. The predictor uses all four labeled plateau frequencies in
three adjacent pilot words and limits its joint noise gain. A sparse
fit reduced the selected `±0.25 Hz` two-line residual by over 90× on
one 891-sample aperture, while increasing the largest held off-grid
residual from 0.709 to 3.604. In the 891- and 934-sample cases, a dense
0.05 Hz grid from −20 to +20 Hz selected zero coefficients over the
registered finite ridge family. These are ideal finite-grid prediction
results using known tone coordinates and fractional-delay phases. They
do not bound all fixed-row predictors or demonstrate decoded failure.

Prior pilots can also leave an exactly independent innovation under a
centered RMS declaration. Filter a proper complex white process with
`h(t)=sqrt(2/T)sin(πt/T)` supported on `[0,T]`. The resulting
unit-power Gaussian component has RMS Doppler `1/(2T)` and zero
covariance for lags of at least `T`. Its independence at those lags
follows from joint Gaussianity. Mix 1% of this component at `T=0.2 s`
with 99% independent stationary level. The resulting tap has exactly
0.25 Hz RMS Doppler. The measured group geometry leaves more than
0.230 seconds from every checked pilot to the selected center DATA
apertures. Even exact physical pilot samples cannot reduce that
component's uncertainty inside the aperture. With unit total analytic
path power, its midpoint-subtracted real covariance trace in the
eight DATA rows is 0.02960–0.03513 across the checked apertures and
tones. The result motivates shorter local observations or evidence
from the DATA aperture. It gives no lower bound on errors of a
receiver that also observes the full DATA waveform.

Redistributing the same 28 known and 16 DATA symbols throughout the
44-slot period leaves at least one known symbol beside every DATA
slot, with no airtime change. In the checked calendar the worst distance
to a nearest pilot of the same carrier falls from 384 to 288 ms.
When the full neighboring pilot slots are supplied, the two checked
DATA apertures have only 6.28–6.73 ms of nominal gap before the native
causal allowance. A matching independent-innovation construction with
4 ms covariance support has power fraction `4e−6` and projected trace
0.002125–0.002272. These are exact reductions for the selected
compact-correlation construction under the changed geometry. The
before-and-after values are lower examples for the RMS family.

The dense fixed-row predictor reduces mean squared residual across
13,152 off-grid atoms by about one third. The largest sampled residual
falls only from 0.70892 to 0.70641 and 0.76111 to 0.75643 for the
891- and 934-sample apertures. The finite fit includes delay, subspaces
and a noise-gain cap. The modest worst-case improvement leaves the
broad uncertainty unresolved. Distributed training can reduce error
in a Gauss–Markov model at high SNR, with a different placement result
at low SNR. That study's pilot clusters and channel law differ from
continuous legal-tone FSK. [Dong, Adireddy and Tong](https://globals.ieice.org/en_transactions/fundamentals/10.1587/e86-a_3_550/_p)

Cycling the four known carrier labels in the same distributed slots
reduces the worst nearest same-carrier distance to 96 ms. This is
optimal for these DATA positions. Every neighborhood extending three
slots in both directions has at least four known observations. At
least one neighborhood extending two slots in both directions has
fewer. The largest checked
residuals remain 0.70675 and 0.75839 in the two native apertures,
against 0.70892 and 0.76111 with no prediction. This rules out pilot
spacing alone as a large improvement for this fixed-row fit and
held spectral family.
[Theoretical predictor calculation](../../_appraisal/algorithms-fastModem/fast_fsk_rms_pilot_prediction.cpp),
[Recorded output](../../_appraisal/algorithms-fastModem/fast_fsk_rms_pilot_prediction.txt).

Recent WSSUS RLS analysis derives temporal modeling errors from the
second and fourth moments, with different values even for uniform and
Jakes spectra of equal maximum width. Its delay and polynomial basis
results can guide a local modem tracker. The fourth-moment formulas
require that moment separately. Its randomly selected sinusoidal test
frequency yields Gaussian marginals, while joint finite-time samples
mix different conditional covariance matrices. The modem's joint
Gaussian tail bounds need their own population and model checks.
[Zakharov and Shen, August 2026](https://arxiv.org/html/2608.06036v1#S2.SS2)

Detection with finite coherence is sensitive to model uncertainty. Deep
fade and noise models must stay explicit in a comparison of competing
physical waveforms. Underwater field data demonstrate why the band,
noise, phase and varying response need distinct measurements. Their
quantitative underwater conditions do not qualify indoor acoustic FSK.
[Tandra and Sahai](https://people.eecs.berkeley.edu/~sahai/Papers/tandra_sahai_revised_submission.jstsp.final.pdf),
[Li et al., September 2026](https://arxiv.org/html/2609.03207v1).

### Short apertures and positive acquisition

For `L` consecutively sampled complex values, two normalized tone
vectors separated by `Δf` have absolute inner product
`ρ = |sin(π L Δf/Fₛ)| / (L |sin(π Δf/Fₛ)|)`. Rectangular matched
filters consequently give a wanted to nearest-rival power ratio of
`1/ρ²` for a pure tone even with zero noise. With `Fₛ = 2 kHz` and
`Δf = 31.25 Hz`, the ratio is 1.865 for 27 samples, 1.962 for 28, and
3.797 for 38. An acceptance threshold of 2 fails noiseless signals at
13.5 and 14 ms. This is a consequence of the aperture, independent of
oscillator, channel gain, or ambient noise. A projector orthogonal to
the rival retains `sqrt(1−ρ²) = 0.6811` of the wanted amplitude at 27
samples. It must still account for phase variation and conditioned PCM
noise through that projector. [Scharf and Friedlander](https://doi.org/10.1109/78.301849)

A failed 48 kHz native replay in the independent 0.5 Hz, 1 ms moving
two-ray trial exhibited exactly this aperture error. All 28 plausible
cell intervals were kept. Across the following 28 public slots the
common aperture gave ratios of 1.640–1.964 and zero credited witnesses.
The held passing replay gave 3.65–3.97 with 38 analysis samples. The
nomination, raw feasibility, and independent identity test require
different evidence. A geometrical feasibility test can retain several
arrivals. Directly intersecting their interiors sacrifices support
that an individual hypothesis can observe.

Legal tones also give a separate ambiguity. Starting at slot 26 of an
ordinary 44-slot group, legal DATA can produce 17 of 18 quaternary
opening tones, or 16 binary ones, followed by all 28 public tones in
the predicted place. Lowering the tone-power ratio cannot resolve
that identity. The ordinary alias made the native stationary receiver
report acquisition in a clean direct-path replay. A separate local
affine projection also distinguished the intended narrow public tones
at each of the 28 cells in the moving trial, while accepting the
lookalike's identical local word. Positive startup markers outside the ordinary DATA
alphabet can supply independent waveform evidence. With two
stationary rays separated by exactly 1 ms, reference frequencies
500 Hz apart obey `|H(f)|² + |H(f + 500 Hz)|² = 2(|a|²+|b|²)`.
For unknown separation `d`, the smaller eigenvalue is
`2−2|cos(π⋅500⋅d)|`. It approaches zero as the paths coalesce.
Sequential frequency observations require a motion allowance in
addition to this stationary calculation.

The compact native startup experiment used 14 slots already allocated
to settling at 23.552–24.000 seconds. Two frequency lanes each carried
three and four equal-amplitude slots of different tones. In Q4 the
lanes were 2,015.625/2,265.625 Hz and 5,515.625/5,765.625 Hz. The
3,500 Hz separation is another odd half-cycle at 1 ms delay. These
frequencies remain on the same half-integer phase lattice as the legal
tones. The Q2 frequencies stay on its integer phase lattice. In the
held moving opening, both unnotched lanes were measurable, either
single-band notch left the other lane measurable, and the dual-notch
and ordinary-lookalike controls withheld. The compact slot allocation
preserves the first DATA time. This private receiver tested 48 kHz and
the specifically declared two-ray, 1 ms, 0.5 Hz Gaussian channel.

That four-line pattern has a deterministic failure beyond the test
channel. Its lines are all on one 250 Hz grid. Two equal rays 4 ms
apart can cancel every marker line while leaving parts of the 31.25
Hz DATA grid observable. Giving every triple of line differences
greatest common divisor one on the 31.25 Hz grid removes an exact
three-line null for delay strictly between zero and 32 ms. Even then
the best tested four-line grid near the original bands had a
worst-case second-largest received power of only 0.0003605 relative
to the sum of ray powers, at 12.034188 ms. This follows by minimizing
over delay the shortest circular arc containing a triple of ray
phase differences. For a fractional circle span `s`, the minimized
second-largest normalized power is `1−cos(πs)`. Arc endpoints and
phase-coincidence events suffice for a finite delay interval. The
stationary marker must also separate narrow legal tones from thermal
noise in the observation subspace. Treating full-band residual
energy as the tone-discrimination uncertainty failed the 0 dB
acoustic control even with an observable timing family.
[Reference calculation](../../_appraisal/algorithms-fastModem/fast_fsk_startup_reference_spacing.cpp)

Two opposing continuous sweeps cover the DATA band without depending on
four individual transfer-function samples. With equal sweep rate in
magnitude, a fixed delay shifts the dechirped frequencies in opposite
directions. A common carrier offset instead shifts both directions
together. This distinction helps identify timing without treating the
largest delayed peak as the emitted coordinate. The 2025 CPFSK work
uses a related conjugate up/down preamble in quasi-static LPWAN. Its
double-peak result does not supply an exclusion bound for an acoustic
candidate with multiple path arrivals or independent path motion.
[Wen et al.](https://arxiv.org/abs/2507.23029)

The swept prototype identified the failed moving startup using the
actual native transmitter and converter. It also passed the 4 ms and
12.034188 ms stationary two-ray controls. A causal 16 ms bandpass
then defeated both 5.1 kHz sweeps at 0 and 22 dB. Its gain at every
legal carrier was within 0.02 dB of unity. A 600 Hz sweep passed the
22 dB control and failed at 0 dB. The receiver's need for three
independent sweep apertures creates this dependence on front-end
bandwidth even where a continuous two-ray sweep-power bound holds.

Sustained legal tones use the same frequencies as DATA. The receiver
compares measured apertures against every sub-symbol phase of the
ordinary 44-symbol calendar. A candidate phase can be rejected only
where its fixed public pilot forces a different tone throughout the
aperture after causal and clock support. The sixteen DATA positions
are unconstrained. Independent projections from disjoint windows can
be combined using a joint rank bound and the root-sum-square of their
model errors. This preserves the fourfold exclusion criterion in
near-symbol 0 dB tests where a short-window test failed. The method
derives timing evidence from actual transmitted energy and keeps
startup identity independent of the source decoder.

### Same-spectrum phase changes for a positive terminal

For chip period `P=4 ms`, use a common phase ripple
`A(t)=exp(iβ[1−cos(2πt/P)])` with `β=9π/4`. Applying this ripple to
the legal FSK frequencies preserves their instantaneous spacing.
At every chip boundary amplitude, phase and phase derivative agree
with the underlying FSK carrier. Let `B(t)=conj(A(t))`, and let `S`
shift one periodic complex baseband chip by half its period. Then
`B=qSA`, with `q=exp(−2iβ)=−i`. `S²=I` and both waveforms have exactly
the same magnitude at every harmonic. Under a common stationary
linear channel and within observations free of adjacent-chip edges,
the carrier-removed phase change is `Δ=(qS−I)HA`. Its completed-chip
energy is `2‖HA‖²` and `HA=−(Δ+qSΔ)/2`. Both identities are independent
of how many stationary paths form `H`. They measure the same channel
on the same frequencies occupied by a legal waveform.

One pure B chip can also be decoded as a delayed A chip with an
unknown common phase. A marker must contain multiple changes of chip
shape. Every lawful fixed-frequency DATA symbol still obeys the real
recurrence `y[n+P]+y[n−P]−2cos(2πfP)y[n]=0` in its pure interior under
a stationary channel. A nonperiodic schedule of A/B changes yields
positive incompatibility with that recurrence. A lawful overlay
can cancel out of the recurrence, so absence also tests the observed
voltage after subtracting the independently reconstructed `HA`.
Clock warping, neighboring legal slots, causal filter support and
within-chip motion each require separate bounds. An invisible broad
waveform still yields no measured margin.

Doubling the chip period to 8 ms while preserving equal spectra and
the 31.25-baud DATA clock strengthened the positive marker in the
matched native geometry. It reduced single-slot overlay margin in all
four stationary or affine delay profiles. The 49-sample converter
halo left four of 192 paired phases without the needed discrimination
rank. In 48 paired tests with the native 0.5 Hz Gaussian path process,
the weakest held five-path comparison reached 36.93 thermal standard
deviations with the exact received overlay waveform available, versus
36.63 for the 4 ms counterpart. Both are below the 47.98 value of the
fourfold single-comparison criterion. A separate fixed-RMS spectral
case reached only about 14.34 in a broad flat fade. More chip airtime
alone cannot supply the missing evidence. The native reproduction in
`local-evidence/fast-acoustic-broadband-fsk-period8/` retains the
stationary and moving comparisons separately.

### Constant-envelope pilot sidebands in FSK DATA

Multiplying a legal 32 ms FSK symbol by
`exp(iβ[2−cos(2πat/T)−cos(2πbt/T)])` preserves its envelope and
joins its original phase and frequency at both boundaries. Choosing
integer offsets `a=(fₕ−fₖ)T` and `b=(fₖ−fₗ)T` gives common pilot
frequencies for all four labels. The first pilot terms have coefficient
`−i exp(2iβ) J₀(β)J₁(β)`. Selected frequency grids suppress other
low-order terms at those frequencies, including the real PCM image.
At `β=0.5`, the calculation gives 5.17% analytic power per pilot and
77.57% at the legal carrier. It checks compact 1.5 kHz radio and 4 kHz
acoustic FSK bands. [Jacobi–Anger expansion](https://dlmf.nist.gov/10.12),
[Phase-domain injected training](https://doi.org/10.1109/TWC.2022.3221903),
[FM-OFDM phase training](https://doi.org/10.1109/SPAWC53906.2023.10304456).

Two mandatory pilot lines are insufficient even when every echo is
weaker than the direct signal. A causal FIR formed by the product of
two positive delay factors can null both pilots. Splitting each
reflected factor between nearby positive arrivals preserves the nulls
with maximum delay 0.797 ms for radio and 0.354 ms for acoustic.
The strongest individual echo is at most 0.526 of the direct arrival
and the received DATA centers still have amplitudes above 0.35 in
these normalized examples. Independent fractional-delay time synthesis
reproduced the nulls at 48 kHz. In one radio near-notch fixture the
sidebands improved the ideal minimum DATA contrast from 0.111 to 0.279.
In an acoustic two-pilot null, the ideal phase-flipped marker contrast
fell from 0.814 to 0.094. The sidebands can help as extra observations
where they are visible. They cannot give independent startup or closure
by assuming a fixed pair always survives.
[Theoretical C++ calculation](../../_appraisal/algorithms-fastModem/fast_fsk_embedded_pilot_geometry.cpp),
[Recorded output](../../_appraisal/algorithms-fastModem/fast_fsk_embedded_pilot_geometry.txt).

Zheng et al. demonstrate superimposed pilots and subsequent soft
decision feedback in a 2026 underwater OTFS field experiment. Their
initial channel estimate depends on the pilot energy relative to DATA.
The result supports supplementing active Fast pilot observations with
reliable soft decisions where the channel preserves both. Fast still
needs an independent acquisition and completion observation because
its two fixed sidebands can vanish together while DATA survives.
[Zheng et al., JASA (2026)](https://doi.org/10.1121/10.0047456).

### Reserving legal tones by DATA position

A public terminal can transmit one legal 4-FSK tone per nominal DATA
position while the DATA line code allows the other three tones there.
Rotating the reserved tone removes dependence on a single frequency.
At a correctly supported slot, an overlapping lawful DATA tone lies in
a different observed tone space from the reserved terminal. The receiver
can test those contemporaneous components with a joint noise and motion bound.
The operation still needs to cover the full causal DATA footprint,
carry alternate timing cells and confirm the terminal's public identity.
Prefix-synchronized and error-tolerant comma-free codes give ways to
exclude public words in DATA. Their combinatorial distance leaves the
analog observation and noise margins to the receiver.
[Morita, van Wijngaarden and Han Vinck](https://www.uni-due.de/imperia/md/content/dc/morita-vinck.pdf),
[Shao, 2025](https://doi.org/10.1587/transfun.2024EAP1139).

Three choices per position give `log₂(3)` raw bits per symbol before
coding. An eight-entry Gray cycle around a 3-by-3 pair alphabet omits
the middle pair and carries three bits per two positions. This provides
a bounded soft-demapping calculation and 25% fewer raw bits than
four unrestricted labels. A two-label variant reserves the opposite
outer carrier and guarantees at least two tone spacings from either
DATA label, carrying one bit per position. This latter rule applies to
4-FSK. Two-FSK cannot reserve a per-position label and carry data in
that position. Its line code needs a multi-position construction or a
separate observed component.

A higher-rate pair-only example accepts 12 of 16 4-FSK pairs and
reserves `(0,3)`. It excludes the Cartesian set `{0,1} × {2,3}` so
each allowed pair has one tone separated by at least 62.5 Hz from the
corresponding terminal tone. A single partially observed DATA overlap
can still use the terminal's label in its one visible slot. This makes
the pair-only rule insufficient for the established first- and last-slot
physical checks. Use a per-position reservation for those checks.

The minimum principal sine of the actual-length real affine I/Q spaces
at 891 and 934 native samples increased from 0.0757 and 0.0871 at one
tone spacing to 0.5109 and 0.5631 at two spacings. At the shortest
tested 576-sample aperture even two spacings gave only 0.1601. This
geometry assumes fixed candidate frequencies with locally affine
coefficients. Wider clock and receive-motion confidence, the complete
frame and pulse boundaries still require native observation tests.

Using the same reserved-tone complement in DATA and terminal checks
introduces a separate conditioning requirement. A true DATA tone
must remain separated from the combined reserved and rival tone
spaces. With constant complex coefficients and 891–934 native samples,
the minimum remaining norm fraction is 0.590–0.644 for three allowed
labels and 0.843–0.860 for the two-label separation rule. With a free
affine gain on all three fitted carriers it falls to 0.0068–0.0083 and
0.0208–0.0263, respectively. Even at 1,377 samples the corresponding
affine fractions are 0.0453 and 0.1841. A free slope for each waveform
could erase most of the DATA separation that the reservation gains
for the terminal. Constrain time variation through received evidence
or its physical allowance before treating this geometry as a shared
real-time body receiver.
[Theoretical geometry calculation](../../_appraisal/algorithms-fastModem/fast_fsk_reserved_label_geometry.cpp),
[Recorded output](../../_appraisal/algorithms-fastModem/fast_fsk_reserved_label_geometry.txt).

Eight native acoustic replays used the same tracked 0.5 Hz / 1 ms,
22 dB channel and a constant-envelope reserved carrier in every
nominal DATA footprint. All 20 measured phase intervals retained the
independent earliest arrival, and the 1,024-sample comparison apertures
were contained in the permitted sample and delay family. Original
DATA still authenticated both cycles. Across 240 clean rival fits, the
largest ratio to the calibrated uncertainty was below 0.269. Individual
positive reserved tones could have margins as low as 1.72×, so marker
identity requires evidence across the group.

The same source sampler then added legal 0.045-amplitude first- or
last-slot overlays before channel delay, motion and native conversion.
The largest apparent ordinary-rival ratios in matched equal-two-ray
groups were 0.852 and 0.756. The late-five last-slot control also stayed
below one at 0.953. Separating the allowed DATA tones by at least
62.5 Hz improved two matched late-five first-slot scores from
0.661/0.314 to 3.823/2.599. Both remain below 4×. The clean separated
marker gave 13.45–25.01× in the timed equal-two-ray groups.
The unchanged broad legality veto identifies the same reserved signal
as legal DATA in all cases, including healthy ones. A migration cannot
combine that veto with the new marker without revising its law.
These tests establish the relative gain and the residual margin
shortfall. No new shared DATA decoder emitted valid soft signs in
these tests, so there is no demonstrated contradiction between a new
DATA decision and the new terminal. Full waveform and physical
qualification remain open.
Reproduction is in `local-evidence/fast-moving-reserved-tone-discriminator/`.

With the planted epoch in the matched stationary SSB single-null
channel at 22 dB, 1,274 samples survived causal filtering and clock
coverage. The rotating marker gave 19.70–21.08× in the clean case,
with all lawful rivals at or below 0.216×. Native overlapping legal
transmission at 75% of the marker amplitude gave 14.09–15.27× across
the occupied group, including both boundary slots. The independent
received epoch family spanned 3,926–3,944 samples and every settled
32 ms common slot was empty. The inherited scorer withheld the file
in all four replays. This is coexistence evidence at a known epoch.
[Native stationary SSB comparison](../../local-evidence/fast-radio-q4-terminal/reserved-tone/README.md)

For the rotating reservation, a shift by one whole symbol makes every
reserved label lawful DATA. The alternating outer-carrier word has the
same issue. A balanced 16-slot word `1123010323223100` instead has at
least three equal reserved labels under each nonzero cyclic rotation.
Each equality presents a location where the shifted word conflicts with
the DATA restriction, provided the receiver observes the tone. A binary
outer-carrier word `3033030303300003` has at least six equal labels.
For a balanced word the sum of nonzero-shift equalities is
`sum_j count_j(count_j−1)`, which gives 48 and 112 for these alphabets.
The binary counts are even. This makes both reported minima optimal
for balanced 16-slot cyclic words. Fractional epochs, guarded group
edges, fades and positive in-band timing still need native checks.

In the stationary SSB single-null replay, the balanced word reduced
an 81.5 ms observed timing family to 13 adjacent one-millisecond
cells. Every exclusion used positive comparisons on received audio.
The independently logged earliest arrival remained in the retained
set. A matched ordinary-DATA word conflicted in all 82 original cells.
The next group used only the measured 13 ms range and declared clock
variation. All 208 cell/slot comparisons detected the 75%-amplitude
legal overlay above 11.73×. Marker-removed DATA also passed above
11.68×. One allowed timing cell in the genuine clean final slot gave
a 4.177× legal reading, so the whole-family absence gate withheld.
Intersecting the cells left only 618–622 settled samples. That common
aperture missed the 4× positive and occupied margins. Complete native
timing therefore improves over the earlier exact-epoch-only checks,
while the full 32 ms terminal decision remains unresolved.

The latest compatible timing cell evaluated 228 samples past the
actual start of the next marker waveform. Reconstructing just the
affected native samples reproduced the first two unwanted legal
ratios at 4.177× and 4.037×. Removing white noise left 4.152× and
4.066×. Replacing the following waveform by a continuation of the
last reserved carrier reduced them to 0.026× and 0.030× with the same
noise. This isolates causal support from the adjacent transmitted
waveform. Boundary checks need to carry that adjacent support for
every retained physical timing cell.

In the next matched native test, an existing 32 ms guard slot on
each side continued the nearest reserved tone. That duration covers
the observed timing family and charged 5.4 ms causal and filter reach
without adding airtime. The independent received timing still retained
13 cells. The first and last clean rival ratios fell from 3.306 and
4.177 to 0.264 and 0.199 respectively. The largest remaining clean
rival ratio was 3.565 at an interior slot, and the legal overlapping
transmission retained at least 10.53× across the family. This passed
the measured occurrence comparison at its 4× decision threshold.
The clean worst-cell amplitude upper bound was still 4.565×. Full
calibrated activity exclusion, six observed seconds and moving
channels remain open.

A separate native transition fit used the known balanced word and its
captured stationary 22 dB PCM. It folded the whole positive arrival
cell into a common causal source-grid response, then fit ten transition
regions and scored five held regions. The observed design had 296
directions and singular values from about 83.5 down to `3.38e−7`.
Rejecting small directions would need a separately justified physical
bias allowance. The test retained them and whitened the held prediction
by its actual covariance, including the training fit's noise. At the
registered 4× radius the nominal fit retained a 26 ms arrival family,
wider than the independent 13 ms plateau result. Lowering that radius
to 1× retained about 9 ms in a sensitivity comparison. The nominal
oscillator evaluations supply no exclusion for continuous RF and clock
cells. This particular full-transition fit therefore provides no new
certified timing for the affected END comparison.
For this input, moving the emission origin 68 samples earlier and
adding 68 samples to each original causal tap leaves the received
waveform identical. Both representations fit inside the declared
96-sample differential-delay envelope as used by the fit. This is
an exact 1.417 ms origin-versus-delay ambiguity for the modeled
response, smaller than the observed retained timing family.
Joint estimators in other modem designs also couple carrier, sample
clock, timing and channel response. A 2026 sounding study measures a
fixed propagation reference separately to disambiguate absolute delay.
These studies motivate measuring the combined fit and its ambiguity.
[Jose and Hari](https://arxiv.org/abs/1210.5314),
[Yamamoto and Haneda, 2026](https://arxiv.org/html/2602.21573v1).
[Native transition experiment](../../local-evidence/fast-radio-q4-terminal/causal-word-held/)

For an exact fixed candidate with independently calibrated white
variance upper `σ²`, the whitened residual energy has a central
chi-square reference with dimension `d`. Its upper fluctuation
can be bounded by `σ²(2√(d x)+2x)` above the reference mean
`d σ²`. Applying the fourfold reserve to this fluctuation preserves
the chosen exponent `x=8.8²/2`. The nominal nine-point oscillator
comparison retains 11 ms with this statistic. Its selected cells
contain the independent arrival. In matched native replays, all 176
slot-and-cell comparisons using those cells had enough support.
The guarded clean marker's minimum positive ratio was 17.35× and
its largest lawful activity upper was 2.654×. The actual legal
overlap's minimum lower ratio was 10.30×. These results isolate the
nominal timing improvement. The sample grid still needs a bound on
fractional conversion, clock and RF between points before it can
authorize the 11 ms family. All replays withheld physical release.
[Laurent and Massart](https://doi.org/10.1214/aos/1015957395),
[Hsu, Kakade and Zhang](https://www.cs.columbia.edu/~djhsu/papers/quadratic-ecp.pdf),
[Nominal occurrence measurements](../../local-evidence/fast-radio-q4-terminal/reserved-energy-grid/verified.log).

The stationary fixture also used its six received broadband startup
words as an earlier channel observation. Three trained a 386-coordinate
causal response and three remained held. The held raw RMS was 0.995
times the calibrated noise and the covariance-whitened ratio was
0.779. Carrying the response forward with independent terminal phase
left an 18 ms nominal range at 4×. A fixed emitter-derived set of 16
timing directions left three disjoint ranges. Its intersection with
the independently observed plateau family was 5 ms at the nine sampled
oscillator values. This diagnoses the useful contribution of the
earlier broadband observation in the stationary model. It supplies
neither a continuous parameter enclosure nor a model for changing paths.

Moving the residual oscillator to measured receiver coordinates needs
an observable bound on the missing I/Q and time-warp response. The native
stationary fixture applies the analogue FIR, complex causal path,
cubic ADC transport and RF rotation before taking real PCM. Over its
complete 194-coordinate, 2 ms terminal design, the required quadrature
map has a witness gain of 337.2. With common phase and epoch recentered,
a 0.005 Hz RF step already gives a relative input-response change above
one for some directions. A 0.05 Hz step gives at least 10.10 after
absolute phase optimization, and a 61 ppm clock step gives at least
35.55. Direct extended-precision replays confirm those directions.
Consequently the raw terminal observation cannot use a stable
`1/(1−ω)` perturbation bound with that full response family. A bound
using the earlier waveform jointly would need separate clock alignment,
phase, gain and covariance calibration. The point-space successes
above still carry zero physical END credit.

The unstable terminal directions are readily visible in the measured
broadband design. At the same nominal parameters the joint
whole-input normalization reduces the relative 0.05 Hz RF bound to
0.1821. The 61 ppm clock bound remains 1.603, with an absolute charge
of 16.12 in native L2 units at the observed startup norm. Even the
sampled 1 ppm comparison gives an absolute charge of 5.14 under this
bound. Projecting the raw unstable directions into the whitened
terminal residual and removing its fitted phase still leaves major
response changes. These results give a concrete limitation of the
whole-input proof. A conditioned deviation ellipsoid around the
observed broadband fit could change the bound, given a common
continuous clock and phase model. That joint certificate is open.
For the two edge cells removed by the nominal 11 ms selection, the
smallest sampled excess above the threshold permits an additive
whitened L2 allowance of only 0.1644 on the early cell and 0.5262 on
the late cell. Those values are measured targets before the extra
physical transport and representation errors. They give a scale for
any proposed enclosure of the continuous cells.

The same physical clock and RF hypothesis was then applied to both
the startup and terminal operators. This comparison keeps exactly
2,325 observed startup samples, 1,080 terminal coordinates and all 386
computed directions. The nominal conditional map has operator norm
8.901. Recomputing both maps at `±1 ppm` leaves differences of
8.46–8.62. At `±0.05 Hz` the differences are 8.89, and at `±61 ppm`
they are 8.92–8.93. The corresponding actual measured startup-derived
means move by 0.589–0.623, 3.17–3.23 and 1.31–1.37 noise standard
deviations RMS per terminal sample after independent common-phase
alignment. This rules out a cancellation of the large finite-map
sensitivity merely from sharing the parameter. The result is a
sampled comparison that grants no arrival exclusion or end credit.

Repeating the coupled comparison on the exact 16 fixed timing rows
and their whitening preserves the full 386-coordinate channel fit.
The seven sampled parameter settings together retain the same 5 ms
intersection with the independently measured plateau family. The
projected covariance-weighted operator differences remain 1.84–4.31
in spectral norm, and the actual phase-aligned means move by
0.756–5.795 noise standard deviations RMS. The sampled scores at the
adjacent excluded edges stay above 5.169× and 4.606×. The latter
leaves only 0.227 of whitened L2 reserve beyond the 4× decision.
These figures show that the selected timing score is more stable
than its underlying prediction. A parameter interval proof still
needs to charge the basis, mean, phase and covariance jointly. Four
additional sampled midpoints (`±30 ppm` at zero RF and `±0.025 Hz`
at zero ADC offset) leave both adjacent cells above the threshold.
The early ratios are 5.714–6.944 and the late ratios are 5.197–6.177.
On three independently held startup words, the clock midpoint
ratios are 0.969–0.976 and the RF midpoint ratios are 1.706–1.725.
These are point checks of the same model. [Native matched projection](../../local-evidence/fast-radio-q4-terminal/paired-projected-transport/README.md)

A second check used all 2,325 observed startup samples to cancel the
channel columns and their first derivatives in the same 16 terminal
rows. Clock and RF derivatives used the actual cubic support and
carrier rotation. It found the minimum-noise startup predictor for
each terminal quadrature, then kept the original phase-uniform noise
covariance and fourfold gate. At the two nominal edges the original
ratios were 5.170 and 4.606. Canceling just the clock derivative left
4.543 and 4.032. Canceling just the RF derivative left 4.498 and 4.020.
Both single-derivative fits had all 772 singular values above the
numerical backward-error floor. The remaining late-edge reserve is
small even before charging Taylor and renderer errors.

The direct concatenation of both derivative blocks initially reduced
the edge ratios below 0.235. At the nominal integer samples, the cubic
slope is half the difference of the adjacent taps. The two derivatives
also share the same raw time multiplier. The union of their column
spaces is therefore the RF derivative with its tap range extended
one sample at each end. The concatenation fit numerical directions
outside that exact space. Using the analytic space keeps all 386
nominal columns and 390 derivative columns, without trimming singular
values. The reconstructed raw derivative relative error is below
`1.12e−13`. All 776 singular values exceed the backward-error floor.
The held gain is 6.337 and the two edge ratios are 4.493 and 4.019.
The nominal late-edge reserve is now 0.00724 in whitened L2. This
calculation removes first-order motion at the nominal point. With
that same fixed predictor and whitening, full channel fits to the
measured startup at `−30` and `+30 ppm` give remainder norms of
0.0390–0.0512 and 0.0490–0.0681 in whitened L2 across common phase.
Both exceed the late-edge reserve for every common phase, by at least
5.38× and 6.76×. Both clock offsets also pass the separate held startup
check. The remainder norm prevents directly transferring the nominal
gate with an absolute allowance; it does not imply the gate fails
when the physical model is recomputed at the candidate clock. The
full ADC range traverses several cubic knots on the retained startup
observations. [Native derivative projection](../../local-evidence/fast-radio-q4-terminal/dual-nuisance-projection/README.md)

The explicit shared acoustic observer uses the balanced 16-slot
word, projects the reserved tone out of every locally scored DATA
and terminal aperture, and issues both observations from the same
local residual. Native equal-two-ray trials at 0.5 Hz / 1 ms / 22 dB
covered all three allowed labels at each of 16 DATA positions, over
three observed groups. Constant I/Q with a bounded slope disturbance
gave 22 correct DATA labels, 26 indeterminate labels and zero wrong
labels. All 48 clean terminal apertures marked absence, with positive
reserved-tone identity above 4× in 20. All six actual signed 0.045
first- and last-slot overlays fell below the absence limit. They
generated no soft DATA, so this is a sensitivity shortfall without a
logical disagreement between the two decisions. A protected coding
cycle and six-second physical completion remain separate checks.

On the same 1,024-sample apertures, free affine I/Q on all four tones
amplified white-noise radii by 316–539× and failed calibration.
The constant fit amplified them by 1.40–1.70×. The difference supports
carrying slope as a bounded nuisance when the native sample support is
short. It leaves the constant receiver's DATA and overlap margins to
improve. [Shared observer measurements](../../local-evidence/fast-moving-shared-observer/verified.log)

The balanced outer-carrier rule used only its two allowed tones in
that same observer. It gave 40 correct native DATA labels, eight
indeterminate and zero wrong. All 48 clean terminal apertures reached
4× positive identity, at 7.24–28.37× minimum per-slot observed ratios.
Five of six weak first/last overlays still met the absence screen, and
the sixth became indeterminate at 1.005×. The case with the clearest
reserved marker at an occupied slot measured 17.90× marker evidence,
while its actual lawful amplitude was 0.04478 against a radius of
0.06349. A thermal-only check leaves at most two of the six controls
capable of reaching 4×. Adding the calibrated omitted-slope allowance
leaves none, before clock and converter charges. Those are necessary
checks within this particular estimator. Neither stricter code has a
qualified physical END. [Two-label measurements](../../local-evidence/fast-moving-shared-observer/edge/verified.log)

The separated rule subsequently carried one protected cycle through
128 native groups at one DATA bit per symbol. The existing two-cycle
waveform supplied the acquisition and calibration prefix. In the
0.5 Hz Gaussian / 1 ms / 22 dB equal-two-ray test, the unchanged
native decoder authenticated the 30-byte payload. Its 1,944 protected
feedback bits matched the encoder, with no wrong signs. The 4× DATA
threshold produced 726 erasures out of 2,048 physical bits, including
208 for timing or aperture geometry, and used five LDPC iterations.
The paired 2× DATA-only comparison recovered the same protected bits
with 362 erasures and two iterations. The 116 measured timing intervals
retained the independently evaluated arrival. The protected body took
180.224 seconds on air. These scoped trials withheld physical release
and used the older Gaussian-only acquisition calibration. They establish
native coding feasibility on the checked waveform. A general Doppler
receiver still needs acquisition and physical completion for the same
format. [Protected cycle measurements](../../local-evidence/fast-moving-edge-protected-cycle/verified.log)
