# Local FIR public-word frequency cells

This is a theoretical adapter design and a bounded finite-matrix discriminator,
not a receiver qualification. It addresses the actual `SsbLocalFir::score_word`
statistic. The generic coherent quiet helper evaluates a different statistic;
its frequency/timing family enumeration can be shared, but its score bound
cannot simply be applied here. Existing timing-mesh and retained-clock pulse
limitations remain independent of the frequency calculation below.

**Clock scope correction:** every cache and geometry calculation here uses
one constant c and therefore an affine source-time map. Unioning all such
constants in `[-300,+300] ppm` is not a proof for every variable-rate clock
whose instantaneous error stays in that interval. The public rate envelope
does not itself impose an acceleration limit or one affine map across a
word/unit. The current receiver qualification decision conservatively
includes bounded variable-clock paths. The `ChannelAssumptions` declaration
says worst-case conditions but does not specify a slew law; the retained
FSK timing contract explicitly propagates a variable-clock Lipschitz hull.
By contrast, `simulation.cpp` draws one constant relative sample-clock error
and initializes its resamplers with that value. A pass of that simulator
cannot establish clock-wander coverage. The
[oscillator guide](../../docs/oscillator-models.md) distinguishes static
error, phase diffusion and wander and warns that a simple profile can fail.
See the [shared bounded-variable-clock correction](fast-coherent-public-quiet.md#bounded-variable-clock-is-not-an-affine-slope).
An operating use of these bounds must additionally bridge the permitted
nonaffine residual through the actual native pulse/frontend and observation
geometry. The static positive/negative findings below survive this correction;
none supplies that missing bridge.

The SSB and generic gaps should not be conflated. Current SSB
`timing_family_veto` builds a separate anchor/rate hitting-time hull for each
sixteen-symbol word and maximizes the words independently. These midpoint
hulls can include variable-rate histories without forcing one affine
period across a whole unit. The open SSB model allowance is local to the
word and its frontend FIR input aperture, in addition to its existing
timing mesh/CFO/numerical limitations. The generic common-period unit's
much longer secant lever is not automatically the SSB lever.

## Frequency hypotheses and the actual metric

`ReceiverAssumptionBounds::admitted.frequency_hz` is the absolute common-CFO
hull about the profile input mixer. A fitted `marker_frequency_center` merely
changes coordinates. Neither it nor DATA tracking currently supplies a
qualified smaller uncertainty interval. In particular, a typical acquired
offset near −0.18 Hz does not replace a separately admitted ±100/280 Hz search
by a ±0.18 Hz family. Frequency cells must cover the entire admitted hull.

For a fixed actual observation row set, source-column union, public labels,
static singleton path and positive native ridge value λ, let `A(f)` contain
unknown-neighbor columns and `s(f)` the known public word. The augmented
primal ridge residual and the native dual whitening have the same Gram:

\[
 P_f=I-A_f(A_f^*A_f+\lambda I)^{-1}A_f^*
     =\lambda(\lambda I+A_fA_f^*)^{-1}.
\]

The native squared coherence is
`|s* P_f y|² / [(s* P_f s)(y* P_f y)]`; it is not the coherence of a plain
Euclidean residual. Its informative guard requires
`s* P_f s >= .05 ||s||²`. Changing frequency changes both the public pulse and
the nuisance metric. Ignoring the second change is not a valid cell proof.

Hold λ fixed within a cell, as the current public timing-family score does.
Held-out gain fits and other public-word callers can subtract known startup
symbols or use affine gains. Their changing subtractions and gain/tap moments
require additional derivatives; the initial discriminator does not cover them.

## Native pulse derivative and a finite remainder

After removing the cell-center carrier, remove the trial's residual row
rotation relative to the word midpoint. This free phase avoids an artificial
dependence on the acquisition epoch. The centered cached pulse has

\[
 K_f(x)=\sum_k a_k(x)e^{-i\kappa f k},\qquad
 \kappa=2\pi/F_s,\qquad K'_f(x)=-i\kappa M_f(x),
\]

where `M` is the existing native `tap_moment`. The full
`SsbPulseEvaluation.frequency_hz_derivative` also contains the outer row-time
rotation; it must not be counted again after row de-rotation. The data vector
has derivative `y'=-iκ(t−t_mid)y` in these coordinates.

For every `|δ|<=h`, the ideal finite cached builder obeys

\[
 |K_{f+\delta}-K_f-\delta K'_f|
 \le \tfrac12(\kappa h)^2\sum_k k^2|a_k(x)|.
\]

Use absolute tap contributions. A signed second moment can cancel and does
not prove this bound. The first probe uses a deliberately coarse uniform
envelope: maximum absolute value on the actual unscaled 128/symbol TX grid,
times TX amplitude, singleton gain magnitude, `25/16`, and
`sum |frontend_tap[k]| k²`. The four-point Lagrange deposition and Catmull–Rom
readout each have coefficient L1 sum `1+u(1−u)<=5/4`. The source mask follows
geometric finite support at all frequencies; a zero at the center does not
remove a possible remainder. Public-word remainders also sum absolute public
label weights. This envelope can be tightened by an absolute positive
convolution if its looseness becomes consequential.

These statements concern the ideal finite linear builder. Native FFT-cache
construction and factor roundoff need their own finite error budget before
an operating certificate is claimed. A few agreeing point scores do not
establish that numerical bound.

## Ridge-relative coherence bound

Set `R0=λI+A0 A0*`, `Bk=R0^(-1/2) Ak`, and write
`Aδ=A0+δ A1+RA`. Let `r` bound `||R0^(-1/2) RA||`; the raw Frobenius bound
`||RA||F/sqrt(λ)` suffices. Since `||B0||<=1`, a safe relative covariance bound is

\[
\eta=h\|B_1B_0^*+B_0B_1^*\|
 +h^2\|B_1\|^2+2(1+h\|B_1\|)r+r^2.
\]

The derivative matrix is Hermitian and can be indefinite. Bound its largest
absolute eigenvalue, for example by a Hermitian row-sum/Frobenius upper bound;
the largest positive eigenvalue alone is insufficient. If `η<1`, inversion
of the relative Loewner enclosure gives

\[
 P_0/(1+\eta)\preceq P_\delta\preceq P_0/(1-\eta).
\]

Let `a=||s0||P0`, `b=||y0||P0`, and let `α,β` bound the respective vector
changes in the fixed P0 norm. Obtain these from the native first derivatives
plus the finite remainders; `P0<=I` permits raw Euclidean remainder bounds.
For `α<a`, `β<b`, define

\[
 c_0=\frac{|s_0^*P_0y_0|}{ab},\quad
 \theta=\max\{0,\arccos c_0-\arcsin(\alpha/a)-\arcsin(\beta/b)\},\quad
 c_* = \cos\theta.
\]

The complex-line angle triangle inequality followed by the generalized
Wielandt inequality gives the frequency-cell upper bound

\[
 q(f)\le \left(\frac{c_*+\eta}{1+\eta c_*}\right)^2.
\]

Also, if `u` bounds the raw template change, a uniform retained-energy lower
bound is `(a−α)² / [(1+η)(||s0||+u)²]`. The cell must retain at least `.05`.
If `η>=1` or either relative vector error reaches one, this bound is
unresolved: subdivide or report unscored. Such a failed sufficient bound does
not establish physical impossibility.

For the current family semantics, take each word's maximum upper bound over
all frequency cells, tap templates and retained timing candidates. Absence
requires every required cell to be covered and informative, no possibly
strong fragment, and the unchanged unit mean-coherence absence criterion.
In a simple conservative adapter, requiring every fragment upper bound below
`.80` and the unit mean upper bound at most `.30` excludes both native
presence routes. Do not invent synthetic cross products and pass them as
measured projections to the existing classifier.

## Cost and the first discriminator

The initial calculation is
[`fast_local_fir_frequency_cell.cpp`](../../_appraisal/algorithms-fastModem/fast_local_fir_frequency_cell.cpp).
It includes the canonical private native helpers, as the existing ridge
primal/dual appraisal does. The geometry is the actual clean −3 dB
`acoustic_short` coherent profile: 48 kHz, 1,000 baud, QAM4, carrier 1,800 Hz,
rolloff .20, 513-tap frontend, stride eight, 16-symbol word, one static path,
100 ppm retained clock, and the native ridge calibration at holdout NMSE .001.
It hashes the actual A, A1, s, s1 and λ input and prints the conditioning bound.
The two targets are finite algebraic vectors, including a public template at
the frequency-cell midpoint; no waveform or communication trial is run.

Cell radii `.18`, `30`, `100` and `280` Hz distinguish a tiny practical cell
from wider admitted envelopes. Native derivative, primal/dual metric and
`score_word` parity checks precede five fixed center/quarter/edge falsifiers.
The safe derivative norm and a separate numerical spectral estimate help
distinguish poor conditioning from a loose norm bound.

The first coordinator-owned run passed 5,364 assertions, with the important
qualification that unresolved cells skipped their score-bound comparisons.
It used calculator SHA-256
`c3abc44a476ed60d2c2eb440eec2d0e1312b8c13194fbebccd4cb0324651f815`,
native Local FIR source
`8b510207029c359e859926bae38228a4c0e37082b58ffce77155875480c9ea5e`,
pulse source
`e3bcd6120bff570e8496284229fd5593384fdab9c415335470c94b8e5bab6b66`,
archive
`32a3a603c3635f6310a6e3013aed1cd4c69b295723955215104f425bcd9f3388`,
and executable
`208e5b6c9db29754e7abfca184cd4fa6ffeff22561e583b9edaf0d2c35484a01`.
The detailed output is retained in
`local-evidence/fast-local-fir-frequency-cell-first.txt`, with binary hashes in
`local-evidence/fast-four-off-binary-hashes.txt`, pending closure of the current
frequency-coverage investigation.

The actual A/A1/s/s1/λ input hash was
`a560568f2e00672a48bf9166a00627d4e19503748650afabbcc8a84221ad78fa`.
The 96-by-75 nuisance matrix used λ=`9.4814814814814813e-5`, retained public
energy fraction `.9537516404`, and ridge-condition upper bound `549.34764`.
The safe relative covariance-derivative norm was `1.3615654e-4 / Hz`; a
separate numerical spectral estimate was `6.0644088e-5 / Hz`. The centered
native pulse derivative maximum discrepancy was `1.2952e-14`.

| Cell half-width | Relative covariance bound η | Fixed-vector cell result | Pure public template result |
| --- | --- | --- | --- |
| .18 Hz | .00258986 | Resolved: sampled q≤.00163598, upper .00225411; retained lower .951205 | Upper 1, sampled maximum 1 |
| 30 Hz | 1339.29 | Unresolved | Unresolved; fitted-point q=.847759 |
| 100 Hz | 157320 | Unresolved | Fitted-point q=.0992569, correct-frequency q=1 |
| 280 Hz | 9.62696e6 | Unresolved | Fitted-point q=.000658995, correct-frequency q≈1 |

The last two rows are concrete finite-matrix counterexamples to treating a
single fitted carrier point as full frequency coverage. They are pure public
templates without nuisance data or receiver noise. The large η values are
failures of this coarse uniform second-remainder bound; they are not evidence
that the actual nuisance metric moves by those amounts.

The .18 Hz row was centered at −.179982 Hz, so its absolute interval was
`[-.359982,+.000018]` Hz. It covered neither an assumed absolute ±.18 Hz hull
nor the fixture's actual admitted ±280 Hz hull. The current clean fixture has
zero requested CFO but retains that ±280 Hz native baseline. The wider rows
were also diagnostic charts around the fitted point, not complete public
admission receipts.

The next source revision adds A/s/y Taylor-remainder checks at every finite
point, regardless of whether the cell resolves; explicit resolved/nonvacuous
comparison counts; and an optional `--motion` calculation at five points from
the actual admitted absolute hull, under one metric anchored at zero. Its
source SHA-256 is
`854d11859fb14cc6cadf166ecb353571d8f3526deea7130080d79fcf9bfa4b3d`.
It also repeats the motion calculation at the actual native ridge floor,
using holdout NMSE zero. The initial .001-holdout word has normalized ridge
`.006`, whereas a sufficiently accurate lock reaches `.001`. Thus the first
run's ridge value was not a universal worst-case conditioning control. No
operating regularizer is changed by this additional matrix calculation.

The extended coordinator-owned `--motion` run passed 7,630 assertions using
executable SHA-256
`f59752a48be4aa7daa3c49343c9631645954145e0bd2aa697911bdb2bbff657b`.
Its detailed output and source/binary hashes are
`local-evidence/fast-local-fir-frequency-motion-first.txt` and
`local-evidence/fast-local-fir-motion-hashes.txt`. There were **120** explicit
A/s/y remainder comparisons, **two** resolved cells and **20** nonvacuous
coherence/observability comparisons. The largest native/ideal remainder
ratios were `.000496188` for A, `.000264952` for s, and `.999999616` for y.
Thus the input-rotation Taylor remainder can be sharp while the uniform
absolute pulse remainder is thousands of times looser on this geometry.
None of these finite checks certifies a numerical error budget between the
tested frequencies.

The actual admission was zero requested offset and absolute `[-280,+280]`
Hz. Under one common metric anchored at zero, the measured matrix norm
upper bounds were:

| Absolute CFO | η upper, native NMSE .001 | η upper, native ridge floor | Raw-E η upper at ridge floor |
| --- | --- | --- | --- |
| −280 Hz | 1.20119421 | 2.62009968 | 21.7575304 |
| −140 Hz | .04599998 | .09064064 | .34060583 |
| 0 Hz | 0 | 0 | 0 |
| +140 Hz | .04599998 | .09064064 | .34060583 |
| +280 Hz | 1.20119421 | 2.62009968 | 21.7575304 |

The zero-anchor matrix input hashes were
`0be76bac6b0d6898601c9ac78565e32dc2eee2c15d68b2c05f8a370f262c94f0`
at λ=`9.4814814814814813e-5`, and
`2a9cc5d171c21583652bcf6f2ddfdceec5fad4e46b63a34c4b7cf59fda1d9489`
at the actual floor λ=`1.580246913580247e-5`. The corresponding template
changes in the reference metric remained small, reaching about `.01345`
and `.01126`, respectively, at the positive endpoint.

These are **upper bounds at five points**, not lower bounds proving that the
true metric motion exceeds one, and not continuum coverage. They invalidate
using the present coarse bound to certify a single zero-anchored chart across
the entire hull. They support investigating a few coarse metric charts,
with a broad central chart and narrower outer charts, instead of thousands
of small charts each requiring a new factor. An accurate pulse polynomial
must still bound chart-wide metric motion; it cannot remove genuine metric
variation at the passband edge.

The operating design should reuse a factor and derivative preparation for
all subdivision bounds within its certified chart. It should not perform a
fresh nonlinear gain fit or full nuisance factorization at every fine CFO
leaf. For wider hulls, candidate next steps are a small number of coarse
frequency charts with polynomial pulse/metric responses, reused triangular
solves, and cached identical nuisance geometries across public words. A
first-kind Chebyshev interpolant of degree p on the actual ±F hull admits the
finite-builder kernel error bound

\[
 \frac{a\,p_{\max}(25/16)}{2^p(p+1)!}
 \sum_k |h_k|\,(\kappa F|k|)^{p+1},
\]

where a includes TX amplitude and singleton gain once. This follows from the
finite exponential sum and the Chebyshev-node product; complex/vector
divided differences obey the same derivative-norm remainder bound. It applies
to the p+1 first-kind interpolation nodes, not arbitrary or Lobatto nodes.
It can retain canceled low-order pulse moments while bounding only the high
absolute remainder. An accurate pulse approximation alone does not ensure
a small chart-wide metric η: the direct nuisance-motion calculation comes
first. Rotated data can then be evaluated at many frequency proposals with
the same coarse metric, bounding only small local frequency cells. A large
input-vector change across 280 Hz does not itself require refitting the
nuisance metric at every proposal.

For full quiet units, use the same absolute frequency cell for all constituent
words before taking the worst unit mean; each word's independent maximum is
a safe but potentially looser fallback. The strong-fragment veto still ranges
over every word and cell. Timing, fractional clock, row ceilings, source
unions, and multi-path channel directions remain separate dimensions. The
current proposal concerns a static singleton, not arbitrary affine channel
mixtures or the joint-marker's different projection operator. Its
cost benefit and sufficient chart radius are unmeasured. A universal work cap
can keep exhaustion unscored but does not qualify real-time completion across
the full hull. The discriminator must decide whether tighter absolute moments
or higher-order/reused metric preparation are needed before that design grows.

## Five-chart interpolation discriminator

The next bounded `--charts` extension uses the actual admitted half-width F
to partition the whole absolute hull at `[-F,-.75F,-.5F,.5F,.75F,F]`. For F=280
this gives the broad central chart and four narrower outer charts suggested
by the measured matrix motion. These widths are experimental preparation
choices, not narrower public declarations or fundamental compatibility limits.
Each chart has one reference nuisance factor and a degree-24 first-kind
Chebyshev pulse interpolant.

Let the nuisance interpolant have coefficient matrices `Ak`, and let `Ac`
be the chart's reference nuisance matrix. A uniform whitened perturbation
bound is the sum of `||R0^(-1/2)(A0−Ac)||F`,
`sum(k>=1)||R0^(-1/2)Ak||F`, and the raw matrix interpolation remainder divided
by `sqrt(λ)`. Calling this e gives the safe chart bound `η=2e+e²`, since
`||R0^(-1/2)Ac||<=1`. This is potentially conservative; native endpoint and
midpoint whitened-E norms are reported separately and never substituted for
the uniform enclosure. The nuisance polynomial is discarded after preparation.

Public-word polynomial coefficients are whitened once. Within a fine carrier
cell, its derivative at the cell center and the global polynomial curvature
bound `sum ||sk|| k²(k²−1)/(3H²)` cover template variation; H is the coarse
chart half-width. The uniform finite-builder interpolation remainder is added
separately. Data rotations and their local first/second-order bounds are
evaluated about each fine cell, rather than using an input-vector change
across the full 280 Hz range. This avoids making a large β a reason for new
nuisance factorizations. At maximum four-Hz cell width, the five charts have
142 fine cells covering the exact ±280 Hz interval.

The three finite-vector controls are a fixed algebraic vector, a pure public
template at an off-grid outer-chart frequency, and that template with an
additional algebraic unknown-neighbor contribution. Both the ordinary probe
ridge and the actual native ridge floor are exercised. Native A/s polynomial
remainders and actual whitened-E inequalities are checked at three points per
chart even if the chart is unresolved. Separate validation-only native
factors at a few frequencies test the score enclosure; the fine-cell
evaluator itself does not refactor the nuisance matrix. It reports resolved
cell counts, maximum coherence upper bound and minimum retained-energy lower
bound. A single-word bound below .30 is a component result; it is not the
receiver's eight-word quiet completion or a noise-tail probability.

The source checkpoint for this extension is
`ef012f1fa093656e9046f74eea41d1e0a95ca735205ee31a65b982e1d5e8ac9b`;
the coordinator-owned run completed 66,546 assertions, but **failed full-hull
coverage**: only 106 of 142 cells resolved for every target and both ridge
values. The remaining 36 cells were the two outer charts. Detailed output is
`local-evidence/fast-local-fir-frequency-charts-first.txt`; hashes are
`local-evidence/fast-local-fir-charts-hashes.txt`. Archive SHA-256 was
`82f39e065693dd5ad972add0ae836a63204c8d1b7a1a74dc40cf64b3536d5ff2`,
and executable SHA-256 was
`e824dbe5eaa37aa70187522aae14af697c6412819edf5422da2c238cc9adca15`.

| Chart | Ordinary-ridge η upper | Native-floor η upper |
| --- | --- | --- |
| −280..−210 Hz | 1.14100670 | 2.47803651 |
| −210..−140 Hz | .35582377 | .67007281 |
| −140..+140 Hz | .13426029 | .25056137 |
| +140..+210 Hz | .35582377 | .67007281 |
| +210..+280 Hz | 1.14100670 | 2.47803651 |

The outer-chart coefficient motion bounds e were `.463218` and `.864949`,
close to the largest sampled native whitened-E norms `.444241` and `.821565`.
Interpolation tails were already about `1.81e-36` per kernel entry in side
charts and `2.04e-21` centrally, so raising degree cannot fix this failure.
The retained 3:1/mean receiver criteria were not changed.

The positive controls at **273.000137 Hz lie inside an unresolved outer
chart**. Their native off-grid coherences were approximately one (including
the nuisance-added control), but the final full-union bound assertion was
skipped because the union was unresolved. Thus these measurements did not
validate a resolved edge-cell enclosure. Most counted assertions check native
basis preparation; the count cannot be read as a full-family proof.

The next source revision adds direct Hermitian relative covariance motion
`H=E Bc*+Bc E*+E E*` under each existing chart factor, reporting both a safe
row/Frobenius norm and a numerical spectral estimate at endpoints/midpoint.
It also reports per-chart target coherence/observability, while retaining the
failed five-chart split and bounds unchanged. Its source SHA-256 is
`0ac76d127386d5d9bb1089e6f81049057c58daf0de731665b6988617e4ecf3c6`;
its coordinator-owned run completed 67,306 assertions. The unchanged
five-chart bound still resolved only 106/142 cells. Detailed output is
`local-evidence/fast-local-fir-frequency-direct-motion.txt`; binary hashes are
in `local-evidence/fast-timing-anchor-gui-hashes.txt`. The archive and
calculator executable hashes were
`b7e8851bde4854c2bf786f53a79eb51f2a4378f2fb39595878556e5a044ab93e`
and `bee44124a916d6e148e84e9f4cd832347ae9cdbe90b47f401f1eed816cfb5954`.
This distinguishes actual metric motion from the
`2e+e²` norm bound losing phase cancellation before choosing covariance
polynomial bounds or narrower charts. A bound η below one can still be too
loose for the unchanged quiet cutoff; the actual coherence envelope matters.

For the +245 Hz chart at +280 Hz, direct H had safe norm upper bound
`.58137056` and numerical spectral estimate `.34498466` at the ordinary ridge;
the pointwise E-only bound was `1.08583263`. At the native ridge floor, those
values were `1.18160969`, `.82015548`, and `2.31810029`, respectively. Thus
there is real edge-metric motion as well as lost cancellation. The positive
spectral estimate near .82 is not a uniform norm certificate, but it explains
why a much tighter algebraic bound alone may still be insufficient for useful
quiet discrimination across that entire chart. At anchor +175 / endpoint
+210 Hz, the native-floor direct safe bound was `.38192061` with spectral
estimate `.21663949`.

The old native-floor inner-chart fixed-vector coherence upper bounds were
`.544248` and `.584795`, both above .30 despite those charts being
mathematically resolved. The central bound was `.181257`. Consequently, the
next refinement must demonstrate full-union coherence and retained-energy
outcomes, rather than only η below one.

The native rounded nodes and factors are used
in the calculation, while the analytic interpolation remainder concerns the
ideal finite builder. The `2e-11` and `2e-9` finite-point comparison tolerances
are falsifiers, not certified FFT, interpolation, solve or accumulation error
budgets. A separate finite numerical bound, timing/clock row partitions,
operator/model applicability and complete receiver work/memory evidence are
still required before an operating full-family claim.

## Bounded covariance-polynomial refinement

The next experimental `--covariance-charts` path builds one full-hull
degree-24 pulse interpolant from 25 first-kind native nodes, plus one native
layout reference. Metric charts restrict and re-expand that polynomial;
children do not rebuild native FFT pulse caches. Each reference nuisance
matrix may be the polynomial value at its anchor. The original full-hull
interpolation error is charged in every actual-A tail, including at the
anchor. This keeps the chosen reference metric legitimate without pretending
it is exactly the original native point metric.

The reference factor uses the canonical row-dual whitening. Exact-zero
nuisance columns force that native shape when needed; they change neither
`AA*`, λ, the actual source mask, nor public template. The 96-row factor also
avoids forming covariance matrices in the 171-row augmented embedding.

Retain whitened B coefficients through degree r=6 and bound discarded
coefficients plus the full-hull interpolation remainder by δ. The retained
`H_low=B_low B_low*−Bc Bc*` has degree 12. Thirteen first-kind matrix products
and a DCT recover its coefficients algebraically, avoiding a separate product
for every coefficient pair. Let `η_low=sum ||H_k||`. Since
`||Bc||<=1`, the useful cancellation-preserving bound
`||B_low||<=sqrt(1+η_low)` gives

\[
 \eta \le \eta_{\rm low}
       +2\sqrt{1+\eta_{\rm low}}\,\delta+\delta^2.
\]

Do not assume `||B_low||<=1`. Each computed H coefficient is explicitly
symmetrized, and its anti-Hermitian residual is charged in Frobenius norm
before using a Hermitian row-sum bound.
The current prototype still whitens **all 25** nuisance coefficients to obtain
the discarded-coefficient norm sum. Seven are retained for the covariance
polynomial; this is not seven-coefficient preparation. Replacing discarded
whitening by a safe raw-tail bound is a possible later cost refinement if
the measured preparation work requires it.

The probe begins with the existing five intervals and permits at most eight
coarse bisections, giving at most 13 retained charts and 21 reference factors
per ridge variant. The `.25` metric target is an experimental enclosure-
tightness choice, not a new physical compatibility or receiver threshold.
Cap-exhausted intervals and their bounds remain in the full union; nothing
is clipped. Discarded parent buffers are released before preparing children.
The actual unchanged quiet-q criterion is checked afterward.

Unlike the prior feasibility flags, this check exits failure unless the
fixed algebraic quiet vector has a fully resolved ±F union with maximum
coherence upper bound at most .30, and the off-grid pure/nuisance-added
positive controls have independently resolved local cells enclosing their
native scores. It prints native interpolation nodes separately from native
falsifier calls, all reference/validation factors, covariance/diagnostic
matrix products, model preparation and fine-evaluation timings, and process
peak RSS. The RSS includes legacy controls and native falsifiers; it is not
an operating DSP workspace qualification or a complete-receiver capacity
measurement. This remains one fixed static-singleton word geometry.

The source checkpoint is
`4b90f4cace076d13c74650f48c63483da4305c259d03b3c9c8071545af755c85`.
Independent mathematical/source reviews found no blocker for its bounded
run. The first run **failed the required quiet-union assertion**, at assertion
count 116,872. This is not a passing coverage result. Output is retained in
`local-evidence/fast-local-fir-covariance-charts-first.txt`, with hashes in
`local-evidence/fast-fsk-acquisition-covariance-hashes.txt`. Archive SHA-256 was
`6ca8e4824dffa883486530bfe2ced72518d9b2d3e7656ffe73ac0b69f3f6eb0f`
and calculator executable SHA-256 was
`297e1400f430eff3ef6408f9ce44e1f6d4a7e43fb0e7c10d89b8aaab4c09b760`.

| Ridge case | Leaves / splits | Resolved cells | Quiet max upper | Minimum retained lower | Outcome |
| --- | --- | --- | --- | --- | --- |
| Holdout NMSE .001 | 9 / 4 | 144/144 | .16874052 | .78509772 | One-word frequency bound closes |
| Native floor | 13 / 8 | 146/146 | .67141725 | .54223608 | Quiet criterion fails |

The off-grid pure and nuisance-added positive cells were now resolved for
both ridge cases and enclosed the native scores near one. The new failure
was the quiet bound, not an unresolved positive control or a missed endpoint.
Depth-first subdivision spent the split budget disproportionately on the
left. At the native floor, the right 210..245 and 245..280 Hz intervals
retained η upper bounds `.428526` and `.738969`, yielding fixed-vector q
upper bounds `.349341` and `.671417`. Several left intervals had already
been refined to substantially smaller enclosures.

The shared full-hull polynomial kernel error was `6.8308813e-14` per entry.
Its preparation took `.0511` seconds in this run. The ordinary and floor
model preparations took `.6678` and `1.1263` seconds, including 13 and 21
reference factors respectively. Fine evaluation of all three targets took
`.0120` and `.0150` seconds; validation-inclusive whole probes took `1.1729`
and `1.8739` seconds. Process peak RSS was 36,052 KiB including legacy controls
and native falsifiers. These are actual component costs on the coordinator's
execution environment, not portable hardware or complete-receiver capacity
qualification. One second of model work cannot be silently assumed to recur
for every 16-symbol word, timing candidate and tap. Actual reuse cadence or
cheaper preparation must be demonstrated.

The next revision repairs allocation within the **same eight-split cap**:
prepare the initial five charts, then repeatedly bisect the largest remaining
η rather than finishing one edge depth-first. It retains the same metric
target, scalar bounds, λ values, quiet cutoff and all target vectors. It also
adds the inexpensive falsifier that the native-point numerical H norm
estimate must not exceed the uniform chart bound, and explicitly reports that
all 25 nuisance coefficients are whitened. Source SHA-256 is
`5b6becd8d798abc7b43af4462279d354683f6d028eef82725afade7de01e090d`.
The matched balanced run passed 116,974 assertions, including both required
quiet unions and independently resolved off-grid positive cells. Ordinary
ridge retained 9 charts / 4 splits and all 144 cells; the native ridge floor
retained 13 charts / 8 splits and all 146 cells. Quiet maximum bounds were
`.16874052` and `.26010898`, with retained-energy lower bounds `.78509772`
and `.68592922`. Four floor charts still exceeded the experimental `.25`
metric target; the actual quiet bound passed without changing its `.30`
cutoff. The failed depth-first result above remains a distinct finding.

The balanced log is `local-evidence/fast-local-fir-covariance-balanced.txt`;
hashes are in `local-evidence/fast-sweep-covariance-balanced-hashes.txt`.
Executable SHA-256 was
`784389f991a3fec46187271ddd3c7d30319c46729e00edaee183fb53be0828e0`,
and archive SHA-256 was
`d5e5aca75ccf9fdf4856c62387cf7d5f00703721b0f5a3a8139f7ec39fbd74b4`.
Floor model preparation took `.953957645` seconds, fine evaluation of three
targets `.01108685` seconds, validation-inclusive whole work `1.55985`
seconds, and process peak RSS 35,880 KiB. These do not qualify per-word
operating cost or the complete receiver.

The ideal
finite-builder versus native-roundoff limitation remains; the refinement
does not silently convert empirical comparison tolerances into a numerical
certificate or settle timing/clock continuum coverage.

## Same-binary preparation-cost discriminator

The next bounded change retains the same covariance theorem, split budget,
geometry, ridge, vectors and full frequency union. Only coefficients zero
through six are whitened for the model; discarded coefficients use
`||R_c^(-1/2) A_k||_F <= ||A_k||_F / sqrt(lambda)`. Every discarded term still
enters the tail error. Independent native whitening of those discarded
coefficients remains a validation operation after the measured preparation
interval and is counted separately. This is not an omitted-tail speedup.

The coordinator ran the control and raw-tail variants sequentially from the
same binary, without another root numerical job. The host was an AMD Ryzen
5 PRO 5650U, six cores / twelve logical threads, 15,677,412 KiB total memory,
GCC 14.2.0. Both variants passed (117,008 and 117,620 assertions). Source
SHA-256 was
`cbe751869c874036e66618ed9354e49b10a53757e98bb65f0204ea3a07f013d7`;
executable SHA-256 was
`653aee9086268daa166194a711164cdaaa142f69570eb96c69364df4506c6a3b`.
Detailed output is retained in
`local-evidence/fast-local-fir-raw-tail-control.txt` and
`local-evidence/fast-local-fir-raw-tail-comparison.txt`, with provenance in
`local-evidence/fast-batch-raw-tail-hashes.txt`.

| Ridge | Charts / resolved cells, both variants | Control prep | Raw-tail prep | Model coefficient RHS, control → raw | Raw-tail validation RHS |
| --- | --- | --- | --- | --- | --- |
| Holdout NMSE .001 | 9 / 144 of 144 | .703726840 s | .466159512 s | 24,375 → 6,825 | 17,550 |
| Native floor | 13 / 146 of 146 | .959232721 s | .725972880 s | 39,375 → 11,025 | 28,350 |

The ordinary quiet upper bound changed from `.1687405212636495` to
`.1687405216112203`; the floor bound changed from `.26010897826501478`
to `.26010897827793356`. Corresponding retained lower bounds were
`.7850977224731146` / `.7850977221593432` and
`.68592922173338577` / `.68592922172604276`. Off-grid pure and nuisance-added
positive cells remained resolved and enclosed their native scores near one.
Reference factor counts remained 13 / 21 and covariance-product counts
182 / 294. Process peak RSS was 36,096 / 35,852 KiB, including validation and
legacy controls. Fine evaluation of three targets remained approximately
`.011` seconds; this is component timing only.

The floor preparation breakdown explains what remains expensive:

| Measured model stage | Control | Raw-tail |
| --- | --- | --- |
| Reference evaluation | .010609133 s | .009732651 s |
| Reference factor | .010871796 s | .010456679 s |
| Restricted-node evaluation | .155241670 s | .145181269 s |
| Coefficient DCT | .090713480 s | .086829836 s |
| Reference-matrix whitening | .012830815 s | .011856251 s |
| Nuisance-coefficient whitening | .291671377 s | .081368541 s |
| Raw discarded-tail norms | 0 | .002455562 s |
| Public-template whitening | .003911935 s | .004127398 s |
| Covariance products and DCT | .374819245 s | .365919571 s |
| Other measured model work | .008563270 s | .008045123 s |

The raw-tail result is a useful reduction, but approximately .726 seconds
for one fixed geometry cannot be assumed to recur for every 16-symbol word.
Covariance products now account for about half the preparation, and node
restriction plus coefficient DCT about a third; the reference factor is only
about one percent. A Woodbury factor redesign therefore does not address the
observed dominant cost. Smaller possible discriminators are eliminating
redundant Hermitian triangles and combining scalar polynomial restriction
with its DCT. Neither is implemented or measured here.

Actual native reuse has a more consequential boundary: after translating a
static singleton word, the nuisance matrix depends on relative first-row
source fraction, clock, row/source mask, gain and normalized ridge, while
public values affect only the template. The canonical marker/pilot sequence
has a finite template dictionary. However, the full clock hull permits 95,
96 or 97 rows and source/ceil changes. The present one-point frequency charts
do not enclose that compact fraction/clock family. Proving those partitions
and a reusable cache is still required before a production adapter or a
complete-receiver CPU claim.

A source check also distinguishes the available clock derivative from this
missing enclosure. `SsbPulseCache::evaluate` expresses clock motion using
the interpolated symbol derivative and first-tap-moment derivative. The
actual `make_cache` builder deposits each FIR tap with four cubic Lagrange
weights at `fir_half+k*beta*(1+clock)*128`, followed by cached cubic readout.
No existing API differentiates or encloses those deposition branches in
clock. Within fixed deposition/readout index cells the ideal finite builder
is a low-degree polynomial in the coordinates; a piecewise derivative bound
could also cross continuous cardinal knots. Neither observation yet bounds
finite support/grid changes or native FFT rounding. Reusing the existing
translation-model derivative as if it were an exact finite-builder clock
certificate would omit this distinction.

## Compact geometry parity and sampled motion

The subsequent `--geometry` calculation tests that proposed reuse directly,
without generating a waveform. For a static singleton whose observation delay
equals its first delay, let `xi` be the first actual row's source coordinate
minus the public word origin and let `nu=beta*stride*(1+c)`. Then
`0<=xi<nu` and the number of rows is `ceil((16-xi)/nu)`. The audit keeps the
95-, 96- and 97-row layouts separate. It uses clocks `-300`, `0` and `+300`
ppm, and lower-inset/midpoint/upper-inset samples in each of their five
nonempty row strips: **15 geometry nodes**, with an explicit `1e-8`-symbol
inset. It does not test exact strip boundaries or enclose intervening points.
The actual finite `make_cache` builder is called at each clock; no continuous
RRC or translation-model clock derivative substitutes for its deposition.

All cases use the actual normalized ridge floor `.001`. A common 94-column
source union contains sixteen public columns and 78 unknown columns. Columns
omitted by the native finite source aperture are zero-padded only after
checking that the native kernel value and tap moment vanish there. The
actual unpadded bases all contain 91 source columns, with three row/source
mask classes. The fixed public dictionary is twelve sixteen-symbol pieces
of the 192-symbol marker plus the repeated sixteen-symbol body pilot.

Each existing floor-CFO chart retains a reference metric at its anchor for
each row layout: **39 reference factors**. The left endpoint, anchor and
right endpoint give **585 charted motion samples**, using 27 distinct
absolute frequencies and **81 shared native pulse caches**. The output
separates CFO-only motion, additional geometry motion at the same frequency,
and their combined motion under the same chart-anchor metric. At zero CFO,
another **585 comparisons** check the actual native `score_word`, A and s
under source/row translation and every dictionary word, using each target
geometry's own metric. Thus a changing motion reference is not mistaken for
translation parity.

The coordinator-owned run exited zero with **585,223 assertions**. Its result
supports the translation normal form and finite dictionary reuse, but is a
**negative result for the proposed single midpoint metric per row layout**
under the present norm enclosure:

| Sampled quantity | Result |
| --- | --- |
| Maximum A translation discrepancy | `8.14989e-13` |
| Maximum s translation discrepancy | `4.08529e-12` |
| Maximum squared-coherence discrepancy | `7.14012e-13` |
| Maximum combined H norm upper bound | `32.7661151` |
| Maximum additional geometry H norm upper bound | `32.7303146` |
| Samples above the prior `.25` chart tightness target | `352 / 585` |
| Maximum relative public-template change | `.175826095` |

The large bound is concentrated in the broad 96-row fraction strip. Even at
**zero CFO and zero clock error**, moving xi from the reference `1/12`
symbol to nearly zero or `1/6` symbol gives H norm upper bounds `20.1411`
and `28.2903`. At the middle fractions with clocks -300/+300 ppm, the zero-CFO
bounds are only `.200820` / `.202723`. The narrow 95- and 97-row strips have
sampled geometry bounds at most `.225258` / `.245671`. Sub-sample phase and
the low-ridge nuisance conditioning therefore matter independently of CFO.
An upper bound above one is a failure of this sufficient enclosure; it does
not prove that communication or another statistic is impossible. The `.25`
count is diagnostic, never a new acceptance cutoff or a dropped hypothesis.

The run made 1,287 native matrix assemblies, 1,872 canonical basis calls,
639 factor preparations including the 585 native score controls, and 702
diagnostic covariance products. It separately counted 71,994 reference/motion
whitening right-hand sides, 390 parity-control right-hand sides, and 1,170
native-score right-hand sides. The retained pulse caches occupied 24,795,072
bytes. Whole-probe time was **2.50709 seconds**; nested stage timers must not
be summed. Neither that time nor this appraisal's storage is a complete
receiver capacity/workspace qualification.

The source SHA-256 was
`a56dd505e266f39d710d46d426a7f3947c29f02cb2417c6f000302df3c72aad2`,
and the executed binary was
`e41bf314aec9ea4f4f74acd0987499922a546513770554e41ff3798b49de56d5`.
The current CMake-built appraisal object was directly linked with the unchanged
canonical `build/dev/libdatapump_fast.a`, SHA-256
`a56a8c2f9e425e651c9485ed19abe65cc07cfefdb236af3a59209e9914f81d57`,
while unrelated FSK source work was in progress. “Frozen” describes that
unchanged build artifact; it is not an alternate receiver or library.
The detailed output and hashes are retained in
`local-evidence/fast-local-fir-geometry-check.txt` and
`local-evidence/fast-interval-geometry-component-hashes.txt` pending the
current quiet-coverage design decision. Numerical roundoff, continuous
clock/phase coverage, multipath mixtures and receiver qualification remain
unsettled.

A materially simpler alternative now merits one bounded discriminator:
hold a public linear filter w fixed and compute its desired response
`|w* s|` and deterministic unknown-neighbor envelope
`M sum_j |w* A_j|`, where M is the actual declared constellation peak.
This avoids certifying a moving ridge metric. Full-word or central-word
weights, and a fixed ridge-designed filter, are possible choices to declare
before testing. If the nuisance envelope consumes the desired response,
that filter has no established noiseless identification margin and must be
reported as such. A positive margin would still require noise, scalar
continuum, numerical and complete-service checks; it is not permission to
ignore neighboring data or declare physical quiet from a point sample.

The authorized next source revision adds exactly three fixed filters to the
same `--geometry` flag. For each row layout and dictionary word, design them
only at that layout's existing midpoint/reference clock and absolute CFO zero:
the full reference template, the same template restricted to reference rows
whose source coordinate lies in `[4,12)`, and
`w=lambda*(AA*+lambda I)^(-1)s` using one canonical native row factor. The
weights remain fixed across every target phase, clock and frequency. The
central mask spans **eight symbols**, not eight frontend samples.
These are **hypothesis-centered coordinates**: each candidate absolute
frequency f requires the data rotation
`y_f[r]=exp(-i*2*pi*f*(t_r-t_mid)/Fs)*y_raw[r]`, paired with the native
carrier-centered `make_cache(c,f)` kernels. Thus the eventual scalar is
`w* D_f y_raw`, not one fixed raw-input filter that ignores carrier rotation.
The operating search must still cover the full admitted frequency domain.
This comparison does not enclose data-vector rotation or its scalar
frequency/timing motion; that work remains necessary for an operating family.

Each filter is checked on exactly `15*27*13 = 5,265` distinct
geometry/frequency/dictionary cases; repeated chart endpoints are not extra
linear-filter cases. The actual unit-peak QPSK constellation gives `M=1`.
The enclosing complex disk is conservative for every unknown source symbol.
The code reports `U/|w* s|`, minimum normalized margin `1-U/|w* s|`, failures,
per-row-layout maxima and a worst-case witness for each filter. Weight
preparation costs three additional reference factors and 39 solve right-hand
sides. No filter/grid refinement or target-dependent reweighting is performed.
The predeclared sufficient feasibility gate requires at least one of the
three filter types to retain a positive sampled worst-case margin. Failure
does not imply that every possible filter or physical waveform is impossible.

The original geometry/parity and negative H outputs remain in this extended
flag. A separate final result distinguishes its linear feasibility outcome.
Source SHA-256 is
`3fa388634953437b73df10f710b84f23a409b5b5e539609efcc3d5b42adb3edc`.
Syntax, whitespace and independent source review passed before the
coordinator-owned run. It then exited zero with **618,552 assertions**. All
three filters had a positive margin in every one of their 5,265 sampled
cases:

| Fixed filter | Maximum U / desired | Minimum normalized margin | Minimum desired response |
| --- | --- | --- | --- |
| Full public word | `.0468975692` | `.953102431` | `1.41569882` |
| Central eight symbols | `.0129159632` | `.987084037` | `.705821877` |
| Fixed reference ridge | `.0169216320` | `.983078368` | `1.27525975` |

The full-word worst case was node 14, marker word 7 and -280 Hz; the central
worst case was node 6, word 8 and -280 Hz; the ridge worst case was node 8,
word 7 and -280 Hz. These are robust bounds over all complex-disk-bounded
unknown symbols **at the sampled geometry/frequency points**. They are not
trials of payloads selected to be favorable to a filter. The negative H
finding and exact translation parity remained unchanged.

Whole-probe time was `2.620440465` seconds. The fixed-filter preparation took
`.002784527` seconds including its three factors and 39 solve right-hand
sides; evaluating the 15,795 envelopes took `.190328855` seconds. These
timers are nested within the complete algebra probe; they do not qualify
complete-receiver service or an operating model-preparation cadence.
Executed binary SHA-256 was
`08e046df259ca970fa96b78d4e2ce1f61a76d1ce5610284846b37dfe4841ae2d`,
linked against the same recorded canonical archive `a56a8c2f…14f81d57`.
The receipt and exact hashes are `local-evidence/fast-local-fir-linear-check.txt`
and `local-evidence/fast-local-fir-linear-hashes.txt`, retained for the current
scalar-strategy decision.

This is a positive **noiseless sampled identification** result. Neither the
margin nor the native factor used to design w establishes a noise threshold,
a scalar continuum error budget or an operating physical-completion rule.
The central filter's larger nuisance margin must be compared with the signal
and noise energy it discards; a lower nuisance ratio alone does not establish
better sensitivity. A useful next comparison is the actual native
white-reference quadratic variance `w* C_f w`, together with paired desired
and nuisance-adjusted response gains. A noiseless coherence lower bound
also needs a bound on the possible observed signal energy, not merely a
nonzero linear response. These quantities remain to be evaluated before
choosing the canonical scalar statistic; the next calculation supplies that
comparison below.

The next same-grid source revision implements that comparison without new
geometry, frequencies, filters or waveform data. It reuses the canonical
`ssb_frontend_noise_covariance(frontend,f)` and
`ssb_noise_covariance_energy(w,C_f)` helpers. Their covariance has diagonal
one, so `D²/V_f` and `max(D-U,0)²/V_f` are gains **per unit post-frontend noise
variance**, not per raw-input noise variance. Only paired central/full and
ridge/full ratios at the identical geometry, frequency and public word enter
the reported dB extrema; each extreme retains its witness. The 27 covariance
recipes and 3,159 filter quadratic forms are cached across the same 5,265
cases per filter. Nominal and nuisance-adjusted dB comparisons have separate
defined-domain counts, so a zero nuisance-adjusted response cannot suppress
an otherwise defined nominal comparison. This mean-variance comparison does
not assume a proper complex noise law or establish a noise-tail probability.

It also reports the noiseless lower bound
`max(D-U,0)²/(||w||² B²)`, where
`B=||mask*(|s|+M*sum_j |A_j|)||2`. The mask is full for the full/ridge filters
and the same fixed reference `[4,12)` row mask for the central filter.
Cauchy and triangle inequalities justify this signal-energy bound for the
same bounded unknown symbols. The mask cannot be selected from the target
or replaced by the full norm in only one side of the comparison. Crossing
the existing `.30` or `.40` values in this new statistic does not transfer
the previous detector's noise or sensitivity qualification.
This revision is source SHA-256
`03d23921aa7a452bb3c62cd08f769e1182085db50ed21fcc5b692544d3d1b065`;
syntax, whitespace and independent source review passed before execution.
The coordinator-owned run then passed **669,098 assertions** on the same
samples. Every paired comparison had all 5,265 cases defined.

| Fixed filter | Minimum noiseless same-mask coherence lower bound | Minimum nuisance-adjusted gain per unit post-frontend noise variance |
| --- | --- | --- |
| Full public word | `.651962700` | `.359746254` |
| Central eight symbols | `.853880660` | `.197435247` |
| Fixed reference ridge | `.645829281` | `.357556889` |

The **paired** central/full SNR difference was `-3.164635` to `-2.447320` dB
for nominal response, and `-3.029516` to `-2.245311` dB after the deterministic
nuisance envelope. Ridge/full was `-.362684` to `-.106167` dB nominal and
`-.201152` to `+.088100` dB nuisance-adjusted. Thus the extra central-mask
identification margin costs roughly 2.2–3.2 dB on these exact paired cases.
The full-word filter already retains a large noiseless margin and requires
no ridge factor for its weights. It is the preferred candidate for the next
scalar enclosure; the central and ridge alternatives remain documented
comparisons, with their limits intact.

The covariance preparation took `.051916242` seconds; the complete probe
took `3.586427898` seconds, including parity, negative H controls and all
three filter comparisons. These are component timings, not receiver
capacity. The executed binary SHA-256 was
`40f69cf2374f2c36dceca9d03fa7cc4209f680f82e277757c60fcf9a04cc135a`,
with canonical archive
`774faf3c696dcac1d4eb7ff394146a4c160fb9a75adb28edc0a30f3faf8a9db6`.
Output and exact hashes are retained in
`local-evidence/fast-local-fir-linear-snr-check.txt` and
`local-evidence/fast-local-fir-linear-snr-hashes.txt` for the present scalar
design decision. No noise samples, RF waveform trials or receiver were run.
Uniform model/data scalar enclosures and the actual noisy physical-quiet
decision remain open.

## Candidate finite-kernel scalar enclosure

The fixed full-word statistic permits a much smaller analytic problem than
the moving ridge metric. For the ideal finite builder in
[`ssb_pulse.cpp`](../../src/fast/ssb_pulse.cpp), let `Q=128`, let G be the
actual finite TX grid including its amplitude once and zero outside its
grid, and let h be the centered frontend taps. Define

\[
 S_0=\max_{0\le r<Q}\sum_j|G[r-Qj]|,\qquad
 S_\Delta=\max_{0\le r<Q}\sum_j|G[r+1-Qj]-G[r-Qj]|,
 \quad T_m=\sum_k|h_k||k|^m.
\]

The differences include both nonzero TX-grid endpoints and their adjacent
zeros. The finite RRC table does not force its endpoint to zero. The
four-point Lagrange deposition and Catmull readout both have coefficient L1
sum at most `5/4`. Lagrange deposition's derivative has coefficient L1 sum
at most `7/3`, and its representation on adjacent G differences gives the
sharper constant `4/3`. Catmull's derivative on adjacent grid differences has
coefficient L1 sum at most `3/2`. These are bounds on the actual polynomial
stencils, including their reindexed cardinal knots; the clock argument is
not the continuous-RRC derivative discussed earlier.

The source receipt is the `deposit_fir`, `cubic_coefficients`, `interpolate`,
`pulse_grid` and `make_cache` definitions in the same canonical pulse source,
SHA-256 `e3bcd6120bff570e8496284229fd5593384fdab9c415335470c94b8e5bab6b66`.
G here means the finite grid sampled by `make_cache`, with zero extension;
S0 and SDelta are **discrete maxima over all Q residue classes**, which bound
every integer grid index reached by deposition/readout. They are not sampled
approximations to a continuous RRC supremum.

For deposition indices `-1,0,1,2`, differentiating the four source
polynomials and rewriting on adjacent G differences gives the three
cumulative coefficients
`-t²/2+t-1/3`, `t²-t-5/6`, and `-t²/2+1/6`.
Their absolute sum is at most `4/3` on `[0,1]`. Catmull readout on adjacent
grid differences has coefficients
`1/2-2t+3t²/2`, `1/2+3t-3t²`, and `-t+3t²/2`, with absolute sum at most
`3/2`. Both original value stencils have absolute coefficient sum
`1+t*(1-t) <= 5/4`. Reindexing deposition at a cardinal knot preserves its
value even where its derivative changes, so the piecewise bound is a global
ideal Lipschitz bound. No claim of a continuous clock derivative is needed.

With `beta=Rs/Fs` and `kappa=2*pi/Fs`, the resulting all-source polyphase
bounds for the **uncut** ideal deposited/readout convolution are

\[
 B_0=\tfrac{25}{16}T_0S_0,\qquad
 B_x=\tfrac{15}{8}QT_0S_\Delta,\qquad
 B_{c,\mathrm{dep}}=\tfrac53 Q\,\beta T_1S_\Delta,\qquad
 B_f=\tfrac{25}{16}\kappa T_1S_0.
\]

The hard native support check needs a separate correction. Deposition plus
readout can move a grid contribution by less than `4/Q` symbols. Outside
`S(c)=Rtx+Rfir*beta*(1+c)`, only edge FIR taps satisfying
`(Rfir-|k|)*beta*(1-C) < 4/Q` can contribute to the uncut convolution.
A conservative one-edge bound is
`J=(25/16)*max_edge|G|*sum_edge|h_k|`, using both signed edge sets and TX-grid
values within `4/Q` of either endpoint. At the current 1,000-baud/300-ppm
geometry, only gap-zero and gap-one FIR taps qualify; the exact outer FIR
endpoint is zero. Each outer halo is shorter than one symbol, so the
integer-source sum of the cut/uncut discrepancy is at most `2J` and a
two-state comparison adds at most **4J**. This term cannot be omitted by
assuming a globally smooth cutoff. Centered reindexing cancels the ideal
`ceil(fir_half)` grid-origin shift; FFT and arithmetic errors remain separate.
In detail, a read offset and a deposition offset each lie between -2 and 2;
their difference has absolute value less than four grid steps. This proves
the edge-tap condition and the `4/Q` TX-edge band above. The positive
`pulse_grid` margins contain those stencils in the zero-padded linear
convolution; they do not add a physical clock displacement. The source
inspection does not yet measure S0, SDelta, Tm or J, or establish a numerical
FFT/DCT error budget.

For row r, with frontend stride d and `x_r=xi+r*beta*d*(1+c)`, a candidate
all-source variation envelope is

\[
 E_r=B_x|\Delta\xi+r\beta d\Delta c|
       +B_{c,\mathrm{dep}}|\Delta c|+B_f|\Delta f|+4J.
\]

Because the known and unknown source columns partition this same source
union and every source magnitude is bounded by M, the joint identification
margin needs **one** erosion term:

\[
 m(\theta)\ge m(\theta_0)-M\sum_r|w_r|E_r.
\]

The rowwise signal-energy envelope increases by `M*E_r`, which can be
inserted into the same-mask coherence bound above. A finite CFO polynomial
for the scalar desired/nuisance responses can retain frequency cancellation
without constructing or bounding a covariance polynomial. The first proposed
calculation should report the actual constants and weighted erosion on the
existing full layout/clock strips before selecting any narrower xi slabs.
No slab count, production implementation or uniform numerical certificate
is established by this candidate derivation.

Within one actual integer-row window the observed data array is fixed as
xi/clock vary. Its remaining scalar carrier dependence is only the finite
exponential sum `z(f)=w*D_f*y_raw`. A local bound can use its actual first
derivative and second remainder
`|z(f0+delta)| <= |z0|+h*|z1|+(h²/2)*kappa²*sum_r |t_r-t_mid|²|w_r*y_r|`.
That model/data coupling still needs reviewed numerical guards, full common
CFO aggregation, clock-selected observation windows and noisy quiet tests.
The present findings do not supply those operating decisions.

### Bounded full-strip scalar calculation prepared

The new `--scalar-bound` mode of the same native appraisal implements the
single cheap calculation above. It uses the **fixed full-word weights** at
the same three 95/96/97-row reference geometries, all thirteen actual public
words, exact unit bridge gain and a checked rounded-unit source alphabet. It
adds no xi sample, filter choice or adaptive subdivision. For each reference,
25 first-kind Chebyshev nodes form a degree-24 polynomial over the full
absolute `[-280,+280] Hz` domain. The existing uniform per-kernel
interpolation remainder is charged through sixteen desired sources, 78
unknown sources, or all 94 row-envelope sources as appropriate. The scalar
reference bounds are

\[
D_{\rm lo}=\max(0,|d_0|-\sum_{k>0}|d_k|-16M\|w\|_1\epsilon_K),\quad
U_{\rm hi}=M\sum_{j\in\rm unknown,k}|u_{jk}|+78M\|w\|_1\epsilon_K.
\]

The raw row-energy envelope separately sums the coefficient magnitudes of
the known template and `M` times every unknown column, then adds
`94*M*epsilon_K`. Here `M=nextafter(1,+infinity)` in double precision covers
the represented native public QPSK literals, whose exact represented norm
is slightly above one. Every data/public alphabet value is checked against
this fixed disk, and this same M multiplies the one geometry erosion. The
setup therefore does not silently treat literal rounding as exact unit norm.
This triangle bound can be conservative; a nonpositive resulting margin is
reported as a bound that did not close, not a communication impossibility.
The same 27 prior CFO point values at each reference falsify erroneous
model bounds; the `2e-9` comparison tolerance is explicitly **not** a proof
of FFT, DCT, libm or summation error.

The calculation then takes the maximum of each affine row displacement
over the vertices of the five closed clock/layout strips. These are the
negative-clock 97- and 96-row strips, the zero-clock 96-row interval, and the
positive-clock 96- and 95-row strips. Their boundaries follow directly from
`0 <= xi <= nu(c)` and `16-N*nu(c) <= xi <= 16-(N-1)*nu(c)`, with
`nu(c)=beta*d*(1+c)`. The closure includes limiting layouts conservatively;
it does not replace native row-ceiling checks at a boundary. The full-strip
erosion uses `Bx`, `Bc,deposition` and `4J` only: the global CFO polynomial
already covers frequency, so there is no second `Bf*delta_f` charge.
Each word reports the margin, weighted erosion and same-mask q lower bound.

A supplementary algebraic diagnostic solves for a sufficient local xi
halfwidth around **that existing reference**, after paying the whole
strip's clock radius. It uses the triangle bounds on the margin and row
norm with target q `0.40`. A positive value does not certify another center
or authorize a slab count; all proposed new centers remain unqualified.
The `0.40` comparison is a useful calculation target, not transferred
statistical qualification of the current quiet detector.

The fixed budget is 75 CFO-node matrices, 81 native point matrices, 1,053
point/word falsifiers and 65 full-strip/word calculations, with 156 native
pulse-cache constructions and **zero** projection factors or covariance
products. Positive constant sums are rounded outward in `long double`, but
the remaining scalar/DCT arithmetic and native FFT are not outward
certified. Output therefore remains an **ideal finite-builder enclosure
candidate**. No PCM, noise realization or receiver is invoked.

Prepared source SHA-256:
`b0e87f3e9f123a8d8b2c0044c7d0a2789a8346e2cf6e26a9cf33120fa538027f`.
The native source/constant derivation above and this exact implementation
received independent read-only review. The latter checked the residue
sums, endpoint/edge treatment, source counts, single joint erosion, strip
vertices, local-radius scope and fixed work caps.

### Full-strip first-order result: broad layout did not close

Root then ran `build/dev/test_fast_local_fir_frequency_cell --scalar-bound`
once: exit zero, **163,206 calculation assertions passed**, all declared
work caps met, and **the uniform full-range bound did not close**. These
are different outcomes: the calculation and native point falsifiers passed,
but neither every margin nor every q bound was positive/above `0.40`.
Measured ideal-builder constants were:

| Quantity | Value |
|---|---:|
| S0 | 0.24797023540751801 |
| SDelta | 0.0046466521297398892 |
| T0 | 1.6667957206907618 |
| T1 | 43.576399574149235 |
| edge G maximum | 1.8657331993965889e-5 |
| edge tap sum | 3.0151897269930363e-8 |
| J | 8.7899055877038204e-13 |
| B0 | 0.64580582380614352 |
| Bx | 1.8588047724933749 |
| Bc,deposition | 0.89993053283385303 |
| Bf | 0.0022100879458129288 |

Four signed edge taps met the conservative edge test; two were nonzero.
The degree-24 full-CFO per-kernel remainder was
`6.8308813095186336e-14`. All 1,053 reference-point/word cases had a positive
uniform reference-CFO margin before geometry erosion.

| Closed geometry domain | Weighted erosion range | Minimum margin | Minimum q lower |
|---|---:|---:|---:|
| negative-clock 97 rows | 0.0528952 to 0.0552647 | 1.3464744 | 0.4969493 |
| negative-clock 96 rows | 1.7230516 to 1.8020616 | -0.3734620 | 0 |
| zero-clock 96 rows | 1.7200537 to 1.7989262 | -0.3703266 | 0 |
| positive-clock 96 rows | 1.7230516 to 1.8020616 | -0.3734620 | 0 |
| positive-clock 95 rows | 0.0522155 to 0.0546152 | 1.3305046 | 0.5039322 |

The negative minimum margin is the actual bound output, not an observed
negative identification margin. The broad 96-row layout has xi halfwidth
near `1/12` symbol. The first-order all-source row envelope discards
cancellation before projecting by w; its erosion exceeds the roughly
1.39–1.44 reference margins. By contrast, the narrow 95/97-row strips
already retain q above the calculation target. The reference-only q40 xi
radius diagnostic was `0.00416` to `0.00618` symbols with either clock sign
and `0.00659` to `0.00866` at clock zero for 96 rows. Those radii qualify no
new centers, and this result does not authorize or imply a new xi grid.

Whole pure-probe time was `0.347696299 s`, including the falsifiers; it is
not complete-receiver capacity. Counts were exactly 75 CFO-node matrices,
81 point matrices, 1,053 word falsifiers, 65 domain/word bounds and 156
native pulse-cache constructions, with zero factors and covariance
products. No observed-data scalar, noise, PCM or receiver was exercised.
The result motivates a sharper **projected scalar** variation estimate,
not revival of the failed moving-ridge geometry envelope or a claim that
the channel is impossible.

Provenance for this run:

- Appraisal source `b0e87f3e9f123a8d8b2c0044c7d0a2789a8346e2cf6e26a9cf33120fa538027f`;
  included local-FIR source `8b510207029c359e859926bae38228a4c0e37082b58ffce77155875480c9ea5e`;
  canonical pulse source `e3bcd6120bff570e8496284229fd5593384fdab9c415335470c94b8e5bab6b66`.
- Executed binary `106c680473add07757c3499565cd8fb5b4234ce99e7c6d40e71a9f7001841dd2`;
  linked `libdatapump_fast.a` `254d555e19cc35caee5158cac8bcb5999bc83c332ac79ab00bcd133514924755`.
- Output `local-evidence/fast-local-fir-scalar-bound-check.txt`, SHA-256
  `0e4f27a8aae73d44141e8bb21e88eb214776a46086c0a36c425dd64026b80006`;
  build/hash receipts `local-evidence/fast-boundary-scalar-build.txt` and
  `local-evidence/fast-boundary-scalar-hashes.txt`.

These receipts serve the unresolved scalar enclosure and can be retired
when the relevant comparison and release evidence no longer needs them.
The calculation, assumptions and positive/negative findings above remain
research material. FFT/DCT and remaining arithmetic certification remain
open, independently of the ideal-bound failure.

### Bounded second-order scalar calculation prepared

The next calculation, `--scalar-second-bound`, retains the same three
reference geometries, 25 CFO nodes and 27 point falsifiers per reference.
It adds **no xi or frequency point**. It also prints the original
first-order bounds on these same inputs, so an improved estimate cannot
erase the failed full-strip bound. The only extra native model data are
`SsbPulseCache::kernel(...).symbol_derivative` at those existing coefficient
coordinates. The lookup's value is checked against the canonical
`make_basis`/`coefficient_row` value; no copied pulse or transmitter is used.
The cache's `evaluate` clock derivative is not used as a derivative of
cache construction.

For zero-extended G define the exact discrete residue maximum

\[
 S_{\Delta2}=\max_{0\le r<Q}\sum_j
 |G[r+2-Qj]-2G[r+1-Qj]+G[r-Qj]|.
\]

The finite summation includes indices `-half-2` through `half`, with outward
allowances on both signed subtractions. The uncut Catmull interpolant's
second derivative is the sum of its two adjacent second differences with
coefficients `2-3t` and `-1+3t`, whose absolute sum is at most three on
`[0,1]`. Its first derivative is continuous at the knots, so the bounded
piecewise second derivative gives the ideal global Taylor remainder

\[
 B_{xx}=\tfrac{15}{4}Q^2T_0 S_{\Delta2},\qquad
 \|K_{\rm uncut}(x+h)-K_{\rm uncut}(x)-hK'_{\rm uncut}(x)\|_{
       \text{integer-source},1}\le\tfrac12 B_{xx}h^2.
\]

The hard support mask is kept outside this smooth argument. The raw
Catmull first-derivative coefficient L1 sum is at most `3Q`, giving
`Jx=(15/4)*Q*G_edge_max*edge_tap_sum` for the uncut derivative outside a
native support edge. As before, each halo contains at most one integer
source per side, so the derivative discrepancy at the reference is at most
`2*Jx` in integer-source L1. Comparing the uncut xi path at reference clock,
then the uncut clock path, and finally the two cut endpoints yields

\[
 R_r=\tfrac12 B_{xx}h^2+
 B_x r\,\beta d\,|\Delta c|+B_{c,\mathrm{dep}}|\Delta c|
 +4J+2J_xh.
\]

Here `h` bounds absolute xi displacement over the same full strip. There
are two cut endpoint errors in total (`4J`), not one pair for each path.
The separate `2Jx*h` term permits the **native cut** derivative to be used
in the scalar Taylor coefficient, including reference sources outside the
support. This bound still concerns the ideal finite builder.

At each existing CFO node, the derivative columns are projected by fixed w
**before** taking magnitudes. Their degree-24 CFO coefficients give
`Dx_upper` for the desired scalar derivative and `Ux_upper` for the sum of
unknown scalar derivative envelopes, with M included for unknown sources.
The derivative-specific per-kernel CFO remainder is
`epsilon_Kx=(12/5)*Q*epsilon_K`: the raw readout derivative bound `3Q`
replaces the value stencil's `5/4`, while the same finite FIR frequency
moment and deposition bound apply. Its 16/78/94-source projections are
charged explicitly. The uniform margin estimate is

\[
 m\ge m_{\rm ref}-h(Dx_{\rm upper}+Ux_{\rm upper})
      -M\sum_r |w_r|R_r.
\]

The same fixed row mask gives the signal-norm envelope
`B_r <= B_ref,r + h*Bx_row_upper,r + M*R_r`, where `Bx_row_upper`
separately bounds the known derivative template and all unknown derivative
columns. This retains rowwise derivative information for the denominator
instead of inserting the loose first-order kernel envelope again.
Output separates projected xi-linear, xi-quadratic, clock and cutoff
erosions, and reports the original versus second-order margin/q bounds.

Independent algebra review checked this uncut/cut path, the polynomial
constants and the derivative CFO remainder. The fixed additional work is
156 derivative matrix captures at the existing 156 matrices and 65
second-order domain/word bounds. There are zero additional pulse caches,
geometry/frequency points, factors or covariance products. Original
native-point checks remain, and the same points also attempt to falsify
the derivative CFO envelopes. They cannot certify arithmetic between nodes.

Prepared implementation SHA-256:
`2b753aa9aa6dcffd1786ecfaf9556b27caf4fde40ea4c031d3ddbc78212d3bd0`.
Independent source review of this exact implementation found no actionable
issue in the constants, native capture, projected derivatives, remainder
charges, row norm or bounded work. Syntax-only compilation and diff checks
passed before root execution below. The first-order failure above is
unchanged. Native FFT/DCT, libm and remaining scalar arithmetic are still
not outward certified, and no observed-data, noise, RF PCM, production
replacement or receiver qualification is supplied.

### Second-order result: all margins positive, q bound still insufficient

Root ran `build/dev/test_fast_local_fir_frequency_cell --scalar-second-bound`
once: exit zero and **265,570 calculation assertions passed**. It met the
same 75-node/81-point matrix and 156-cache budget, plus 156 derivative
captures and 65 second-order bounds. Value parity between native derivative
lookups and original coefficients was exactly zero. No geometry or pulse
cache was added. The second-order margin was positive in every domain/word,
while the q40 condition still **did not close**.

The measured second-difference constant was
`SDelta2=0.00013938719104610919`, giving `Bxx=14.274353575204483` and
`Jx=2.7002589965426136e-10`. The derivative-specific per-kernel CFO
interpolation remainder was `2.0984467382841242e-11`.

| Closed geometry domain | Total erosion range | Minimum margin | Minimum q lower |
|---|---:|---:|---:|
| negative-clock 97 rows | 0.0530811 to 0.0562133 | 1.3451661 | 0.4905078 |
| negative-clock 96 rows | 0.6361661 to 0.7318902 | 0.6667660 | 0.0567401 |
| zero-clock 96 rows | 0.5850485 to 0.6801734 | 0.7169261 | 0.0683198 |
| positive-clock 96 rows | 0.6361661 to 0.7318902 | 0.6667660 | 0.0567401 |
| positive-clock 95 rows | 0.0519390 to 0.0549825 | 1.3297637 | 0.4984585 |

For the broad 96-row strips, the projected xi-linear erosion was only
`0.0336229` to `0.1182084`, but the global second-derivative remainder still
cost `0.5503683` to `0.5756053`. Clock motion cost `0.0501601` to
`0.0530327` with either clock sign and zero at clock zero. Cutoff erosion
was only about `5.4e-10` to `5.6e-10`. The remaining gap is therefore
dominated by the global xi-curvature envelope, rather than a missing edge
correction or the CFO interpolation tail. The same native point values
had already shown much larger actual q; this is an insufficient sufficient
bound, not a newly observed physical failure.

Positive identification margin alone does not justify a physical-quiet
decision. The `0.40` calculation target corresponds to the present
classifier's mean-coherence presence threshold, but is not a user-imposed
mathematical acceptance criterion. Even merely blocking the classifier's
coherence-based absence rule requires the appropriate unit's mean q to
exceed `0.30`, with its other gates preserved. The broad-layout bounds here
are below both values, so changing the wording of the target would not
resolve this result. Nor may a failed bound alone justify lowering receiver
thresholds or relaxing false-completion checks. A different scalar detector
would require its own noise/sensitivity and true-tail qualification.

Whole pure-probe time was `0.502834609 s`, including the falsifiers; no
receiver-capacity claim follows. This result narrows the next question to
a useful scalar geometry enclosure or an explicitly costed small partition,
not a moving-metric covariance chart. No additional xi partition or native
search has been authorized by this result, and a radius around the existing
reference cannot certify untested centers.

Provenance for this run:

- Appraisal source `2b753aa9aa6dcffd1786ecfaf9556b27caf4fde40ea4c031d3ddbc78212d3bd0`;
  included local-FIR source `8b510207029c359e859926bae38228a4c0e37082b58ffce77155875480c9ea5e`;
  pulse source `e3bcd6120bff570e8496284229fd5593384fdab9c415335470c94b8e5bab6b66`.
- Executed binary `40b73fcb8db8509f610f0688b6638704ff3503a7c64bbf378ac44a23708b70cc`;
  linked `libdatapump_fast.a` `841f7cf08c70287f8b9042f95330d6246867d86507cbc57f70b8f0d9594252b0`.
- Output `local-evidence/fast-local-fir-scalar-second-check.txt`, SHA-256
  `ee84ac10809c9bec0acb14a2b9a60d2dac3b04cd008175c1d9c172f15f584b7a`;
  hash receipt `local-evidence/fast-word-owner-scalar-second-hashes.txt`.

These temporary receipts serve the same unresolved model/operating
comparison as the first-order receipts. Preserve the calculation and both
outcomes as research; remove temporary build/log artifacts when their
specific validation purpose ends. Observed-data scalar coverage, floating
arithmetic, full operating integration and noise/receiver qualification all
remain separate open questions.

The next operating question is now more basic than another static xi
partition: a bounded variable clock must be bridged to the modeled native
cache, including its FIR input support and phase/timing coordinates.
Independent per-word midpoint coverage does not by itself establish the
within-word pulse approximation. Refining an affine cell cannot reduce
that missing nonaffine allowance. Further static-cache preparation is
therefore held pending the shared model contract and its local SSB adapter;
no new xi grid follows from the second-order result.

For cost planning only, a log-only algebraic analysis of the existing
second-order model gives reference-centered sufficient halfwidths no larger
than about `0.0309145` symbols at target q30 or `0.0151748` at q40 for every
word in either nonzero-clock 96-row strip. The clock-zero values are about
`0.0371632` and `0.0226343`. Word seven is limiting. These are conditional
constant-clock forecasts, with numerical rounding unqualified, rather than
receipts for any new center or a proposed operating threshold. The analysis
uses convexity of the nonnegative row envelope in the displacement radius,
the printed full-radius q/margin, and the original first-order radius to
bound the reference denominator. It neither builds a new native matrix nor
qualifies a partition, and cannot resolve the variable-clock gap. Independent
algebra review accepted this conditional radius argument, while keeping the
printed-value and static-reference limitations above.

## Literature and limits

The derivation above is an engineering application of ridge resolvent
ordering and inner-product angle bounds. The classical variable-projection
derivatives in [Golub and Pereyra (1973)](https://doi.org/10.1137/0710036)
assume locally constant rank. [Wedin (1972)](https://doi.org/10.1007/BF01932678)
studies perturbation of singular subspaces. Historical QR/SVD rank choices on
the different joint-marker geometry are therefore not a conditioning bound
for this ridge word statistic; see
[the existing observability findings](fast-ssb-gaussian-observability.md).

[Lin and Sinnamon (2012)](https://www.math.uwo.ca/faculty/sinnamon/pdf/wielandt.pdf)
give the generalized Wielandt inequality in real and complex inner-product
spaces used for the metric-angle step. More recent
[Español and Jeronimo, regularized variable projection](https://doi.org/10.1137/24M1639087)
analyzes approximate Jacobian/residual solves and their stopping conditions.
That work supports accounting for inexact inner solves; it does not supply a
uniform frequency-cell or physical-absence guarantee for this receiver.
