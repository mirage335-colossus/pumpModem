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
