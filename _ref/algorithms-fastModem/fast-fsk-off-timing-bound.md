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
