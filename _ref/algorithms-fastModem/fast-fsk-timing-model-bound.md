# Bounded diffuse FSK timing-model feasibility screen

This theoretical calculation screens one proposed sufficient timing-model
bound. It is not a receiver, a channel simulation, a proof of communication
failure, or a new admission policy. Its native reproducer is
[`fast_fsk_timing_model_bound.cpp`](../../_appraisal/algorithms-fastModem/fast_fsk_timing_model_bound.cpp).
The shared native compatibility calculation supplies any printed operating
geometry; no sample, waveform, projection bank or receiver is constructed.

The immediate question is whether a small, uniform cosine-envelope model can
supply a useful realization-level timing residual allowance from the existing
diffuse Doppler second-moment declaration. The existing mean bucket-energy
receipt does not by itself supply that allowance. The
[compatibility record](fast-fsk-compatibility.md) retains the mean-energy
derivation, physical assumptions, earlier timing failures and corrected search
coverage. This note adds a separate sufficient-bound screen.

## Provisional comparison, not a reliability requirement

For one fixed public timing block of at most 32 nominal seconds, the screen
uses a provisional total comparison level of 0.01, divided into model 0.005,
OFF-scale 0.0025 and score 0.0025. These values permit a bounded comparison;
they are not a user-selected production reliability target, an already
qualified confidence statement, or a union budget over repeated decisions.
The existing quiet-presence and OFF noise-change tail budgets concern different
events and are not silently reused as timing guarantees.

The model comparison uses residual/reference energy ratios `c = 0.01, 0.10`
and `K = 1, 2, 4, 8, 16, 32, 64` retained complex-envelope cosine modes,
including DC. Hypothetically modulating those modes onto a real carrier gives
up to `2K` real columns per tone, before transition nuisance columns. That is
not the existing timing bucket's rank and is not an instantiated new model.

## Envelope approximation from a second moment

Let a stationary diffuse complex envelope have finite Doppler second moment
`E f² = (B/2)²` about its separately searched common carrier offset. For the
phase-free envelope,

```
E ||g'||² = π² B² E ||g||².
```

On an interval of length `L`, projection onto the cosine modes with indices
`0 ... K−1` has the deterministic Sobolev tail inequality

```
||g − P_K g||² ≤ (L/(π K))² ||g'||².
```

This follows by differentiating the cosine expansion and using sine
orthogonality: all omitted modes have squared frequency at least `(π K/L)²`. The basic sharp
one-dimensional cosine-series Poincaré inequality is discussed in
[Douglas Arnold's lecture notes, Theorem 4.1 in §6, pp. 57–58](https://www-users.cse.umn.edu/~arnold/8445.f11/notes.pdf).
Applying the tail inequality in expectation gives

```
epsilon0 = (B L/K)²
tr(C_residual) / tr(C_retained) ≤ epsilon0/(1−epsilon0) = epsilon,
```

when `epsilon0 < 1`. This is a covariance-trace result; it is not a pointwise
bound on an individual fading realization. A residual common-frequency error,
clock warp, filtering, transition strips and finite sampled real-carrier
images require their own justified treatment. The full-symbol table deliberately
omits those costs and is labeled an optimistic phase-free envelope comparison.
Shorter native-core lengths are printed separately as interior-only comparisons;
they do not establish a complete common observation window or timing model.

## Gaussian residual/reference ratio

The following short derivation allows the original residual and retained
components to be correlated. Suppose they are jointly zero-mean proper complex
Gaussian, with quadratic forms `R` and `S`, `E S > 0`, whose expectations have
ratio at most `epsilon`, and let `c > epsilon`. The zero-reference case with
finite ratio also has zero residual and is trivial. Whiten the underlying Gaussian vector
and diagonalize the Hermitian form `R − c S`. Its positive and negative
spectral parts `X` and `Y` are independent weighted sums of unit-mean
exponentials. If their eigenvalue sums are `a` and `b`, then

```
a ≤ E R,
b = a + c E S − E R,
a/b ≤ E R/(c E S) ≤ epsilon/c.
```

For any `x > 0`, the Laplace transform of `Y` gives

```
P(Y < x) ≤ exp(1) x/b,
```

using `s = 1/x` and `product(1+s μ_i) ≥ 1+s sum(μ_i)`.
Conditioning on the independent `X` therefore gives

```
P(R > c S) ≤ min(1, e epsilon/c).
```

The same proof for a jointly real Gaussian vector uses weighted chi-squares,
`s = 1/(2x)`, and Jensen's inequality, giving the conservative fallback

```
P(R > c S) ≤ min(1, sqrt(e epsilon/c)).
```

No independence of the original forms is assumed. Actual real-input carrier
images and sampled/weighted projection geometry must establish which covariance
trace bound and Gaussian representation apply; the favorable proper-complex
formula is not automatically a real-audio certificate. The recent
[Ahmed et al. 2026 review](https://arxiv.org/abs/2605.09577) discusses real and
complex Gaussian quadratic forms and ratios in its abstract; only that abstract
was inspected for this note. The displayed bound is derived here and is not
attributed to that review.

## Cheap stop before constructing larger matrices

For a model-tail comparison level `alpha`, the proper-complex sufficient count
for this particular bound is

```
K ≥ B L sqrt(1 + e/(alpha c)).
```

The real fallback replaces `alpha` with `alpha²`. At `L = 0.16 s` and
`alpha = 0.005`, the proper-complex sufficient counts are:

| B | c = 0.10 | c = 0.01 |
|---:|---:|---:|
| 1 Hz | 12 | 38 |
| 10 Hz | 118 | 374 |

These are the counts required for this sufficient trace bound to reach the
comparison level. They are not necessary model dimensions and do not show that
smaller models or the requested FSK modes cannot work. The 10 Hz full-symbol
formulation exceeds the predeclared `K ≤ 64` screen even before physical model
costs. The reproducer therefore prints `uniform bound not useful`, constructs
no larger model and reports no physical modulation rejection. Shorter useful
interiors can change the count and are printed explicitly rather than inferred
from this full-symbol table.

The native geometry cases are a retained 20 dB SSB Auto comparison at 1 Hz/2 ms
and a manually selected 4-tone, 62.5 Hz-spaced comparison at 10 Hz/3 ms. The
first is no longer the GUI's v2 SSB default. Each case is preflighted
by the same compiled compatibility function; a rejected case is reported and
skipped. Receipts expose nominal sample rate, guards, actual core length,
clock/CFO/filter bounds, phase variance and current bucket rank. No failed
preflight can become a waveform trial.

## Phase noise prevents an unqualified transfer to the actual default

The configured default includes phase diffusion. The simulator implements
sampled Gaussian phase increments whose variance is proportional to elapsed
time. A Wiener phase path cannot simply be assigned a finite mean-square
derivative and inserted into `B` in the Sobolev calculation. Unconditioning a
random phase modulation also requires care before calling the resulting vector
jointly Gaussian. The artifact therefore reports the actual default's phase
variance and marks this approximation theorem inapplicable without a separately
justified phase/pathwise perturbation allowance and its failure budget.

[Demir, Mehrotra and Roychowdhury, 2000](https://jaijeet.github.io/research/PDFs/2000-TCAS1-Demir-Mehrotra-Roychowdhury.pdf)
discuss Wiener phase noise and the connection to Lorentzian spectra; its
Theorem 7.1 describes asymptotically Gaussian phase deviation with variance
linear in time. This supports treating the stochastic phase model explicitly;
it does not qualify this modem. The abstract of
[Piemontese, Colavolpe and Eriksson, revised 2024](https://arxiv.org/abs/2104.07264)
([published DOI](https://doi.org/10.1109/OJCOMS.2024.3383593)) distinguishes
phase-noise models and measurements, and discusses bandwidth-dependent power
loss, ISI and tracking residuals. Only its abstract was inspected here.

Because the actual default's model applicability is unresolved, this screen
does not instantiate a new cosine projector, report its conditioning, or
claim noiseless timing separation or confidence coverage. That is a deliberate
stop at the first missing mathematical prerequisite, rather than a successful
unrealistic model experiment. A failing sufficient uniform bound is not a
reason to abandon the canonical receiver: the same common-window scorer can
maintain an interval, reject observed model inconsistencies and emit erasures
when its qualified timing region is too wide. Strong positive presence alone
cannot reset timing precision or grant physical quiet credit.

## Reproduction and current validation

Build this retained calculation through the explicit Fast appraisal entry
point, which links the canonical `datapump_fast` and `datapump` libraries and
adds the private `src` include directory. Running `--analytic-only` prints only
the inexpensive ideal table. Running without arguments additionally asks the
current canonical preflight for the two native geometries. Its source, formulas
and numerical output remain research material.

```sh
./_appraisal/algorithms-fastModem/build.sh build test_fast_fsk_timing_model_bound
build/fast-appraisal/test_fast_fsk_timing_model_bound --analytic-only
```

At source handoff, only the author's C++20 syntax check had executed. The
coordinator subsequently built the registered target with GCC 14.2.0 in Release
mode on a Ryzen 5 PRO 5650U and ran:

```sh
build/dev/test_fast_fsk_timing_model_bound --analytic-only
```

The run passed **30 assertions** and produced no PCM, waveform trial or receiver
construction. Its complete retained theoretical output is
[`fast_fsk_timing_model_bound.txt`](../../_appraisal/algorithms-fastModem/fast_fsk_timing_model_bound.txt).
The exact SHA-256 provenance is:

| Artifact | SHA-256 |
|---|---|
| Source | `21c376157f9c69bcc6ed7db3e3926c82eab9fe066be624b24af87fc25d4b2ac9` |
| Executable | `c7242eb83ded362d6fd2ae6198e633ddf095b19006641b0c5d8f55a4150ffdb9` |
| Retained output | `a524087c385cc8ed3f886503d71b179f54abca40166b1cf40b7cfce7214f1aae` |

The reported proper-complex sufficient counts match the table above. At 10 Hz,
`K = 64` and `c = 0.10`, the proper bound is approximately 0.017 and the real
fallback approximately 0.1304, both above the provisional 0.005 model budget.
The program therefore stops this full-symbol uniform-bound formulation and
constructs no larger cosine model. This remains a sufficient-bound limitation,
with actual real-image binding unproved; it is not a physical rejection of the
requested FSK modulation or a statement that all timing evidence is unusable.

This command did **not** execute the optional native geometry cases. A separate
coordinator admission check reported that 10 Hz/3 ms at SSB Auto 20 dB selected
the 4-tone wider mode with `J = 2`, real bucket rank 10, retained-energy lower
bound approximately 0.783 and competing-energy upper bound approximately 0.100.
That physical energy admission is separate from the timing residual and
confidence-coverage questions examined here. It does not turn the analytic-only
output into a completed native timing-model test.

The coordinator then ran the same frozen executable, source and platform
without the analytic-only option:

```sh
build/dev/test_fast_fsk_timing_model_bound
```

This native-receipt calculation passed **62 assertions**, again with no PCM,
waveform trial or receiver construction. Its retained output is
[`fast_fsk_timing_model_native.txt`](../../_appraisal/algorithms-fastModem/fast_fsk_timing_model_native.txt),
SHA-256 `887fe7eddc0d41130ed093eac54b2618210e97f83c702de7949ce12082c35a4f`.
The source and executable hashes are the same as the preceding table. Both
native geometry cases were admitted by the compiled energy calculation. The
10 Hz/3 ms wider case had effective `B = 10.00050002500125 Hz` and core length
`0.13529166666666667 s`. At `K = 64`, `c = 0.10`, its optimistic core-length
proper bound was `0.012153859` and real fallback `0.11024454`, still above the
provisional `0.005` model budget. The sufficient proper counts were 100 at
`c = 0.10` and 316 at `c = 0.01`.

Both receipt rows explicitly reported the actual default's Sobolev model as
inapplicable because the Wiener-phase derivative-energy allowance is absent;
real images, transition strips, filtering and continuous timing/CFO/clock
geometry also remain separate requirements. No cosine model was enlarged or
constructed. This successful finite calculation, and the separately reported
native compatibility-suite pass, establish neither timing confidence coverage
nor full-message receiver performance.

The output explicitly disclaims a formal numerical-roundoff certificate,
receiver timing coverage, physical sensitivity and a production reliability
policy. No additional numerical run was performed by this note's author.

## V2 default and historical appraisal reconciliation

The preceding numerical outputs remain bound to their recorded source and
executable hashes. They are retained unchanged. In particular, the old native
output label `B1_D2_default` names the 1 Hz/2 ms comparison used by that source;
it does not identify the later GUI default. The current source calls that case
`B1_D2_reference` and calls its applicability field
`declared_phase_sobolev_model_applicable`, avoiding an implication that both
comparison rows are current defaults. These are label clarifications; the
theoretical formulas, `K ≤ 64` cap and provisional probability split are unchanged.

The separate
[`fast_fsk_timing_reserve.txt`](../../_appraisal/algorithms-fastModem/fast_fsk_timing_reserve.txt)
is the historical 24-row reserve calculation, SHA-256
`0681492ebbbb8047a6698bf1df7455a30ff2a913df80979d5d5319a8deca36c8`.
Its old case 7 held a 1 Hz/2 ms SSB20 sixteen-tone wider profile and 16 kHz
local floor under the earlier global-filter support. All its original values,
including cores 5504, 5084 and 4604 at baseline/5 ms/10 ms, remain historical
results with that source geometry. The
[compatibility record's reserve section](fast-fsk-compatibility.md#pure-timing-reserve-geometry-screen)
preserves their bounds, assumptions and interpretation; the later
[v2 peer/floor section](fast-fsk-compatibility.md#independent-peer-hardware-routes-and-floor-conditioned-cores)
records the correction to the physical endpoint contract.

At the v2 reconciliation checkpoint, reserve case 7 selected SSB20 HF
high-latitude moderate conditions, 10 Hz/3 ms, with the same 100 ppm and phase
declarations. It resolved the then-current Auto choice once and held the
selected four-tone wider profile and automatic local hint zero. Every reserve
was checked through the canonical admission gates. Its effective hardware floor must
meet the public 44.1 kHz baseline. A locally higher capture floor never narrows
the remote transmitter's public route set. The appraisal independently
enumerates these allowed transmitter and capture routes, derives their support,
and checks the receipt's native halo and guard/core formula; it no longer
assumes a baseline floor's support also applies to every reserve.

The already recorded v2 baseline admission has the following contrast with
the historical reserve case; these are different physical conditions and
converter contracts, rather than a matched performance comparison:

| Case | Doppler/delay | Mode | Capture floor | Guard samples | Core samples |
|---|---|---|---:|---:|---:|
| Historical reserve case 7 | 1 Hz / 2 ms | 16 tones, 62.5 Hz spacing | 16000 Hz | 1088 | 5504 |
| V2 HF-high baseline receipt | 10 Hz / 3 ms | 4 tones, 62.5 Hz spacing | 44100 Hz | 593 | 6494 |

The v2 baseline has real bucket rank 10 and approximately `R = 0.783104`,
`C = 0.100201`; its full physical-admission provenance is in the linked v2
compatibility section. The updated reserve source initially received a syntax
check and independent source/math review; the coordinator then ran its current
default case at all three reserve settings. Reproduction with that frozen
executable is:

```sh
local-evidence/test_fast_fsk_timing_reserve_v2 --case=default --reserve=all
```

The run passed **37 assertions** in approximately 2.21339 seconds, including
the independently selected TX/RX route support, delay-proxy guard/core formula
and canonical energy gates. It generated no PCM or receiver construction.
The complete theoretical output is retained as
[`fast_fsk_timing_reserve_v2.txt`](../../_appraisal/algorithms-fastModem/fast_fsk_timing_reserve_v2.txt).
All three rows retained `J = 2`, real bucket rank 10, public playback and
selected capture floors of 44,100 Hz, and 115 native half-halo samples.

| Non-clock component | Core samples | Core seconds | R lower | C upper |
|---|---:|---:|---:|---:|
| Baseline 0.625 ms | 6494 | .135291667 | .783104301 | .100200678 |
| 5 ms | 6074 | .126541667 | .783839654 | .110159776 |
| 10 ms | 5594 | .116541667 | .770083160 | .153669083 |

These are replacements for the 0.625 ms component, with the clock/sample term
still added. They are not additional 5/10 ms increments. Their source, static
native archive, executable and output SHA-256 provenance is:

| Artifact | SHA-256 |
|---|---|
| Reserve source | `33f63262cf702b4abb1e811c2bf56f025eb6b5e9f18d2b11cdd01eb7ccded60d` |
| Native Fast archive | `a56a8c2f9e425e651c9485ed19abe65cc07cfefdb236af3a59209e9914f81d57` |
| Frozen executable | `97487eccc7072c96759319322f3417212a85bcbf7318f3bf4d8cd4c003702d17` |
| Retained v2 output | `d2aa00479c9ef53b07c1eddd5fb8d8e9cd1af7c156405e443da515623fc2cd1a` |

The run used a mutually matching compiled header/archive and predates the
separate explicit timing-base field/three-argument compatibility overload. It
used the original two-argument calculation with the appraisal-only delay
proxy; physical 3 ms spread and the proxy delay are printed separately. It
does not qualify the separate forthcoming explicit 10/20 ms timing-base or
OFF-edge calculation. The historical output remains unchanged, and no new
operating reserve, larger cosine model or noisy timing qualification follows
from this maintenance calculation.

### Pinning the delay-proxy reference after operating-policy changes

The settled replacement for the canonical two-argument compatibility policy
chooses the first physically admitted timing base in the ordered list 20 ms,
10 ms, 5 ms and T/256. That operating-policy change must not silently alter the
historical delay-proxy study or cause Auto to select another profile within it.
The maintained reserve appraisal therefore now calls the explicit
three-argument compatibility function with `T/256` for both its baseline and
each proxy row. It verifies the returned timing-base field. Case 7 holds the
recorded four-tone wider profile and local hint zero directly, rather than
resolving the new Auto policy. Its name explicitly identifies it as a recorded
v2 T/256 reference.

`--case=reference` selects that held case; `--case=default` remains a historical
alias, explicitly labeled as distinct from current operating Auto. Other
catalog cases are also pinned to the same reference timing base. The proxy
still replaces the non-clock component with 5 ms or 10 ms by changing only the
appraisal delay input, while the explicit timing base itself remains T/256.
This preserves the original calculation's meaning and does not adopt its
receipts for receiver operation.

The pinning change has received source and syntax checks only at this
checkpoint. The recorded 37-assertion result above belongs to its exact earlier
source/archive/executable; no new result is inferred for a freshly built
appraisal, for operating Auto, or for the separate explicit 10/20 ms OFF-edge
study. All historical output files, numerical values and citations remain
unchanged.

### Clock-scaled transmitter endpoint support

A later physical endpoint audit corrected a separate support undercharge in
the compatibility helper. With input-relative clock bound `c`, working sample
rate `Fs_work` and identity-bound wire rate `Fs_wire`, the transmitter's ramp
and one-wire-sample boundary allowance become

```
ramp_support = 0.002/(1−c),
boundary_samples = ceil(Fs_work/(Fs_wire*(1−c))),
guard_samples = ceil(Fs_work*(D + timing + ramp_support + input_support))
                + boundary_samples.
```

The maintained delay-proxy appraisal independently derives and prints these
terms, and explicitly requires its historical converted geometry with matching
wire and working rates. In particular, a positive `c` can require two working
samples for a one-wire-sample allowance even when the nominal rates match.
This boundary allowance, the timing sample guard and the source-converter
`3/Fs_wire` support are distinct terms; none substitutes for another.

The earlier retained reserve outputs used the older unstretched ramp and
one-working-sample endpoint formula. They remain historical calculations with
their exact hashes and have not been overwritten or reinterpreted as results
for the corrected guard. This source maintenance has received syntax/source
checks only; it supplies no new reserve admission or timing-coverage result.
