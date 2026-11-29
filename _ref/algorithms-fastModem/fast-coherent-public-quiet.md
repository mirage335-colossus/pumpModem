# Fast coherent public quiet: candidate and rejected shortcuts

This is an in-progress engineering and theoretical note. It does not qualify
generic Fast receiver sensitivity, physical completion, or real-time service.
The current investigation changes the physical-quiet observer around the
existing coherent DATA receiver; it does not add a second DATA decoder.

The earlier retained [Gaussian observability findings](fast-ssb-gaussian-observability.md)
remain relevant: failure to recover a protected interval is an erasure, not
physical absence. A carried timing or frequency point must not license silence
when another admitted public hypothesis still explains continuing transmission.

## Original source failure

The generic coherent receiver previously accumulated six seconds from failed
marker/pilot coherence. Classic reception also reused a stale `marker_good`
decision while advancing through DATA. These counters did not test the full
admitted timing/clock/carrier family. `Impl::at()` and its cubic alternative
also return zero when history is unavailable. Such a zero is an API boundary
result, not measured silence.

Unifying the public callback constructors removed an API-dependent dispatch
difference. It did not itself give all waveform backends the same completion
protection. The modeled SSB route, dense acoustic arbiter, OFDM backend and
generic coherent backend must retain their distinct qualification scopes.

## Candidate observation and continuum bound

The candidate consumes only fixed public symbols, source-calendar coordinates,
frozen pre-word linear/feedforward weights, and actually retained input.
Decision-feedback-generated samples cannot establish physical presence.

A fragment contains sixteen **actual** public symbols. Capacity pilots are
contiguous. Four classic four-symbol pilots form a nonuniform fragment, for
example at offsets `0..3, 36..39, 72..75, 108..111`. Unknown DATA in the gaps is
not inserted into the known template. A rolling unit contains eight fragments.

Timing center, sample period and absolute residual carrier are common physical
parameters across the unit. The carrier interval comes from public admission,
not the DATA tracker's fitted point. Carrier phase is centered within a fragment;
the sixteen actual samples inside that fragment share its phase hypothesis.
This describes the implemented **affine** clock family. The later bounded
variable-clock correction below is a material unresolved applicability gap;
these parameters alone do not cover every clock path allowed by a rate bound.

For each timing cell, the checked cubic interpolant has a bounded derivative.
Writing a segment as `b + A f + B f^2 + C f^3`, its derivative is the quadratic
`A + 2 B f + 3 C f^2`. Real and imaginary extrema on the complete segment are
bounded using endpoints and any interior stationary point. Arithmetic and
coordinate conversion allowances are included. Every required neighbor sample
must exist; stale input remains unscored and future input remains pending.

If a cell supplies a per-fragment sample-vector perturbation bound `E`, with
center sample vector `y` and known template `s`, define

```
z = |<y,s>| / ||s||
r = ||y||
q_upper = min(1, ((z + E) / (r - E))^2), if r > E;
          1, otherwise.
```

This bounds the coherence throughout that cell. Carrier-cell perturbation is
also charged, using `|exp(i a)-exp(i b)| <= min(2,|a-b|)`. A cell that cannot be
bounded is not silently replaced by its center sample. Ambiguous cells are
subdivided; work exhaustion cannot establish absence.

The engineering candidate retains the `.30` unit-mean and `.80` sixteen-symbol
fragment criteria. Continuum coverage proves something about this actual
interpolant and these criteria; it does **not** prove that the detector has the
same sensitivity as the DATA receiver's windowed-sinc interpolation, nor does
it prove a universal physical-channel error probability.

## Rejected evidence choices

### Eight independent four-symbol classic coherences

This was rejected before operating qualification. At one fixed hypothesis in
ideal isotropic complex white noise, the normalized squared coherence of one
complex template in `N` complex samples has mean `1/N` and variance
`(N-1)/(N^2*(N+1))`. For `N=4`, the mean is `.25` and variance is `3/80`.
The mean of eight independent words therefore has standard deviation about
`.0685`; a `.30` cutoff is only about `.73` standard deviations above that
single-hypothesis noise mean. Maximizing over a broad timing family worsens the
liveness problem. Native filtered noise need not satisfy this ideal reference.

The replacement uses sixteen actual symbols coherently, including classic
public-symbol gaps, without relaxing the thresholds. Phase-slip and noisy-tail
qualification remain necessary.

### One raw/feedforward projection for the entire unit

The initial helper separately averaged the raw and frozen-feedforward branch,
then took the larger unit score. Its test treated complementary moderate
evidence as absence: four raw words with `q=.5` and four other feedforward words
with `q=.5` give only `.25` in either branch's unit mean. This is a real
sensitivity gap, because projection choice is an analysis choice rather than
a physical timing parameter, and frozen filters may differ between words.

That policy was rejected. At the **same** common timing/clock/carrier cell, the
candidate now retains the larger raw/feedforward evidence per fragment, then
aggregates. It does not independently choose timing or carrier per fragment.
The larger noise response from two projections needs its own liveness checks.

### A fitted anchor point or incomplete refresh

The initial anchor is conditional on the complete public acquisition search
scope; simply evaluating a scope does not prove true timing lies inside it.
Subsequent refresh must retain every compatible or ambiguous cell. Unvisited
cells on exhaustion must remain in the returned hull. Certified absence or
exact zero cannot refresh an anchor, and a reused old positive source fragment
is not new evidence. A fresh noise realization can produce a random match;
the rule is not deterministic exclusion of every noise-induced refresh.
Physical positive support and source identity must stay paired.

## Physical coverage corrections

An early implementation supplied an entire 192/256-symbol marker as coverage
for every marker symbol. That allowed an early unit to claim unscored later
marker symbols. Marker coverage must be limited to actual scored symbols.

Similarly, a midpoint timing map is not the physical interval common to all
admitted hypotheses. Quiet credit uses the intersection: maximum possible unit
start, minimum possible unit end, rounded inward. Rolling overlaps are trimmed
against both the causal signal guard and the previously credited end. Missing,
unscored or uncovered gaps interrupt continuity. EOF and cancellation do not
complete a transfer.

The transmitter tail also needs the final complete-fragment cadence. A classic
QPSK example at 214 baud has a 1216-symbol interval. Its following marker ends
at `1280/214 = 5.981...` seconds after the previous interval, while the next
grouped sixteen-pilot-symbol fragment ends at `1424/214 = 6.654...` seconds.
Six seconds plus the pulse guard falls between those observations, so a 6.25 s
tail is insufficient there. The revised allowance includes the worst fixed
fragment completion gap, pulse/support terms and whole-tail clock compression.
The usual short-acoustic geometry remains below its existing 6.25 s floor by
this calculation; its full operating duration still needs native verification.

## Computational discriminator and acceptance boundary

The first helper performed a 48-term complex rotation for every symbol, word,
branch and cell: approximately 805 million recurrence iterations at its
65,536-cell cap. That organization was rejected. Carrier tables are now shared
per cell; prepared samples are cached by timing geometry across carrier splits;
the derivative tree covers only required support.

The first bounded nonzero-noise cost probe uses wire geometry (48 kHz,
`P0=2.72` samples/symbol), the full six-second 300-ppm clock tube plus an explicitly
assumed `.125`-symbol anchor halfwidth, the admitted center-clock carrier range,
eight sixteen-symbol fragments, and fixed synthetic complex white noise seed
431. It is a component control, not matched native filtered noise or a waveform
reception trial. With 1,024 cells/depth 24, it observed maximum sampled mean
about `.0979933` but exhausted the cell budget without certifying absence:
approximately 2.88 million interpolation samples and 2.75 million filter MACs.
The roughly `.15 s` wall time had concurrent work and is not a receiver-capacity
measurement. The source/log checkpoint is held by the parent validation run in
`local-evidence/fast-coherent-quiet-noise-cost.txt`.

This is a liveness failure of the bounded candidate, despite safe fail-closed
behavior. Raising the cap alone is not acceptance. Exact zero-weight removal,
identity-projection reuse, terminal coverage diagnostics, and tighter scalar
cross/energy derivative bounds are the next bounded discriminators. Ordinary
noise completion, full physical continuation controls and complete service
remain open until executed against consistent source and binaries.

The matched first reuse rerun retained the same sampled maximum
`.09799331197244493` and the same 1,024-cell exhausted/unscored outcome.
Literal-zero skipping and exact identity-projection reuse reduced interpolation
samples to 131,072 and filter MACs to zero, with 597,120 reported scratch bytes.
The harness then failed a stale assertion requiring nonzero filter MACs, after
three assertions; that accounting assertion must recognize exact identity reuse.
This is not a physical liveness repair. The run is retained in
`local-evidence/fast-coherent-quiet-noise-reuse-cost.txt` while the bound remains
under investigation; it supplies no complete-receiver capacity result.

An ordinary native GUI wire/default-36 control subsequently exposed an actual
service failure, separately from the synthetic cost case. The read-only GUI
audit reported acquisition at about 1.872 s, then
`Fast capture overrun: missing sample time; transfer incomplete` at about
29.5 s; 439,289 supplied samples represent about 9.152 s at 48 kHz. Relistening
did not recover that completed transfer. The retained log is
`local-evidence/fast-gui-native-admission-repair.txt`. This is an observed
receiver/queue failure, not a measured timing attribution to one helper stage.
The candidate scans live rolling units too, so its known computational gap
can affect acquisition-to-DATA service before terminal quiet. Stage timing and
the corrected complete receiver still require qualification; waiting for quiet
alone does not explain away a capture-overrun error.

With the repaired counter assertions, the pure helper checks passed 55
assertions. The same cost case still exhausted 1,024 cells: 507 terminal
negative leaves covered only `.021728515625` of normalized timing/period/CFO
parameter volume, with terminal center widths about `.04236..08472` sample
and largest terminal negative mean upper bound about `.29944`. An ancestor
upper bound of one was not itself the explanation; the uncovered family was.
The canonical shared fixture now binds the actual component inputs with
SHA-256 `412edc24f2d5a7dda6ea2df0ea9c8708e88e184a013a76efe0f658f52aaac1df`.
The shared fixture baseline is recorded in
`local-evidence/fast-coherent-quiet-shared-fixture-baseline.txt`.

## Next bounded scalar-curve discriminator

The proposed tighter calculation retains the actual cubic statistic. Between
every shifted-input-grid knot, the sixteen frozen-filter outputs are cubic
polynomials in fragment-center time. Their signed matched cross is cubic;
their energy and squared cross are degree-six polynomials. Mapping each
individual segment to `[0,1]` gives Bernstein coefficients. If every
denominator coefficient is positive, the largest numerator/denominator
coefficient ratio bounds the rational coherence throughout that segment.
Otherwise the segment remains unobservable. No near-coincident knot is removed
by a tolerance.

Nominal within-fragment period and tap spacing are prepared once. Remaining
period error includes **both** each actual public-symbol displacement and
each feedforward tap displacement. Common fragment-center motion is kept in
the outer shared timing/period cell. Residual carrier error is charged as a
unitary template perturbation. For a nominal coherence upper bound `Q`, norm
lower bound `sqrt(n_lower)` and remaining vector error ratio `epsilon < 1`,
the sharper angular envelope is

```
cos(max(0, acos(sqrt(Q)) - asin(epsilon)))^2.
```

This preserves signed-correlation cancellation instead of bounding every
sample change before correlation. Range queries over the prepared segment
bounds can then serve successive common physical cells; seven actual public
fragments can be reused by a rolling eight-fragment unit.

The native mathematical program
`_appraisal/algorithms-fastModem/fast_coherent_quiet_scalar_probe.cpp` is the
bounded discriminator. Its required checks are full-family absence on the
unchanged 1,024-cell seed-431 identity case, a dense 21-tap analysis filter,
one additional rolling unit with exactly seven reused curves, comparison
against canonical native cubic samples, and a constructed off-center cubic
interior that must veto absence. Preparation and query cost are separate.
These are synthetic operator controls, not modem waveform or receiver trials.
Source syntax was checked; execution and mathematical source review were
pending when this section was written. No capacity or sensitivity conclusion
follows from the proposed bound alone.

The unchanged shared fixture's carrier interval covers only the center-clock
term, `9300 Hz * 300 ppm`, approximately `+/-2.79 Hz`. Source reconciliation
subsequently confirmed that the canonical tracked-wire admission also retains
a `30.01 Hz` RF reserve and `0.1 Hz` additional reserve, approximately
`+/-32.90 Hz` in total for this geometry. The matched fixture and its hash
must remain unchanged to distinguish the preparation repair, but its result
does **not** cover the entire canonical carrier envelope. Production
integration must retain that larger interval, using common carrier cells or
another qualified bound where one angular remainder is insufficient. This is
a separate outstanding coverage condition, rather than a reason to rename
the narrower fixture as complete receiver qualification.

Independent source review then found and repaired a closed-endpoint defect:
`query(high, high)` had selected an empty range and returned zero instead of
the last segment. Explicit endpoint singleton checks and native sample-period
and carrier-corner falsifiers were added. The corrected source
`3c7f1b311c07d4c4cb057fe35cf6c45d05d6070ee0f812506a4a0ed9f4a81e36`
was cleared for the bounded native-function run. Its arithmetic allowance is
explicitly an inflated engineering forward-error allowance, not a formal
floating-point certificate. Preparation remains recurring work: the current
dense constructor recomputes tap polynomials at every knot, so second-unit
one-new-word preparation cost must be compared with the public-fragment rate,
not hidden inside a cheap range-query measurement.

The original-cap scalar run subsequently passed 11,339 assertions, including
9,624 native point checks and 1,632 sample-period/carrier endpoint checks.
Its canonical input SHA-256 matched the unchanged failed baseline. Full-family
absence needed five outer cells for the identity case, five for its next
rolling unit and nine for a dense 21-tap frozen filter. The off-center cubic
interior control vetoed absence. These results establish this particular
operator-bound discriminator, rather than physical sensitivity or receiver
service. The logs and source/binary hashes are retained in
`local-evidence/fast-coherent-quiet-scalar-first.txt` and
`local-evidence/fast-coherent-quiet-scalar-hashes.txt` while the implementation
decision remains open.

Preparation was still a material failure: eight identity curves took about
`.19053 s`, and adding one rolling identity curve took `.02140 s`. Eight dense
21-tap curves took about `4.44775 s`, with 24,193,024 tap terms and about
20.14 MB of retained curve storage. Queries took approximately 23, 21 and
99 microseconds respectively. Other CLI work was running concurrently, so
these wall times do not qualify isolated capacity. The recomputation count and
the gap from roughly 160 public fragments per second are nevertheless
concrete reasons not to integrate this constructor as the operating repair.

The next bounded prototype therefore preserves all shifted integer knots but
sweeps their coefficient changes in blocks no longer than one input sample.
Each block reconstructs native cubic coefficients afresh. Within it, only
affected filtered-symbol polynomials change at a knot; their signed cross and
energy receive sparse algebraic updates. Exactly coincident knots may be
grouped; near-coincident knots remain separate. The preparation arithmetic is
FP64, with an explicitly scoped engineering forward-error allowance, while
coordinates and bound calculations retain wider arithmetic. A second dense
rolling unit must prepare one new curve and reuse seven. Process CPU time and
wall time are both reported, with preparation separated from range queries.
Fresh direct coefficient reconstruction and canonical native point controls
remain falsifiers. This is an appraisal of a possible native optimization,
not a second operating modem; source review, execution and practical recurring
cost are still pending for this sweep.

Independent source review cleared the block arithmetic allowance for this
bounded engineering probe. If `I` is the component-1 magnitude sum of the four
native input samples, a cubic written in a block coordinate with offset in
`[-1,1]` has coefficient-1 norm at most
`(1 + 2*0.5 + 4*2.5 + 8*1.5) I = 24 I`. Each primitive term crosses at most
one interior input-grid knot per block, so its **total variation over that
block**, rather than a separate allowance repeated for every event, is at
most `48 I`. For
`R = sum_k (sum_j |weight_j| I_kj)^2`, the energy expansion majorant is bounded
by `(576 + 2304 + 2304) R = 5184 R`, below the chosen `8192 R` allowance.
The matched-cross quadratic has the corresponding template-energy factor.
Degree-six translation is bounded by 64 and Bernstein conversion by seven.
The prototype therefore uses `gamma_n * 8192 * 448 * R`, with `gamma_n`
calculated from the cumulative counted FP64 polynomial operations in the
current block and reset at the next rebase. Native cubic arithmetic and
coordinate errors remain separately charged. The mixed-unit coefficient
majorant is only a diagnostic and is not used as an error scale. Selected
fresh-wide coefficient checks are amplitude homogeneous. This reviewed
engineering allowance is not a formal floating-point certificate, and no
runtime result follows from its review alone.

The first isolated sweep run passed 21,834 assertions, including 10,392 native
point checks and 1,760 clock/carrier endpoint checks. The original input hash
was unchanged. Full-family absence needed five cells for identity and its
rolling successor, eleven for dense 21-tap filtering and nine for the dense
rolling successor; the constructed interior-positive control remained
non-absent after 25 cells. The exact source/archive/executable provenance is
in `local-evidence/fast-sweep-covariance-balanced-hashes.txt`, with the output
in `local-evidence/fast-coherent-quiet-sweep-first.txt`.

The cost failure remained decisive. Isolated process CPU preparation was
`.131193 s` for eight identity words and `.017774 s` for one new identity
word. Dense preparation took `1.115233 s` for eight words and `.143165 s`
for one new word, which charged 35,150,094 polynomial real operations. These
are component costs, preceding the rest of the receiver; they do not sustain
roughly 160 new fragments per second. Safe absence and low query cost do not
resolve this service deficit.

The next exact optimization removes instrumentation from each elementary
polynomial operation. The former wrappers performed repeated long-double
magnitude accumulation, finite checks and checked counter additions even
though the error scale came from the separate homogeneous input metric.
Independent source review verified the batched real-operation counts:
40 per initial weighted tap term, 640 for initial cross plus 2,304 for initial
energy, eight per primitive difference, 40 per changed weighted term,
352 per affected-symbol update, and 190 per cross/energy translation.
Checked cumulative block counters, native-primitive and emitted-coefficient
finite checks, and the input metric remain. The polynomial operation order,
precision, complete knot family and error allowance remain unchanged.
This isolates avoidable serial bookkeeping before changing precision,
parallelism or detector geometry. Its recurring cost is still unmeasured.

A separate `--actual-cfo` component mode obtains the carrier reserve from
`receiver_assumption_bounds` for a clean capacity-wire QAM256 profile with
the same sample and symbol rates. It changes only the cloned fixture's
carrier interval, prints the unchanged matched-fixture hash, and retains the
same cap and checks. The original fixture is preserved. No waveform is
generated, and its result is pending.

The batch-accounting runs then passed 21,834 assertions on the matched fixture
and 21,836 on the separately hashed actual-carrier fixture. The matched cells
and checks remained unchanged. Actual-carrier absence needed 43, 31, 65 and
67 cells for identity, identity rolling, dense and dense rolling; its
interior-positive control remained non-absent after 25 cells. Matched process
CPU preparation fell to `.004270 s` for one new identity word and `.020198 s`
for one new dense word, with the same 35,150,094 counted dense operations;
eight dense words took `.172979 s`. This is about a seven-fold recurring
dense improvement, but the complete receiver and sustained service remain
unqualified. The logs are
`local-evidence/fast-coherent-quiet-batch-matched.txt` and
`local-evidence/fast-coherent-quiet-batch-actual-cfo.txt`, with exact hashes in
`local-evidence/fast-batch-raw-tail-hashes.txt`.

These CPU component receipts were measured on an AMD Ryzen 5 PRO 5650U with
six cores and twelve logical threads, 15,677,412 KiB reported total RAM, and
GCC 14.2.0 (Debian 14.2.0-19). The numerical worker budget is 24. No other
root-owned numerical test was running during the batch measurements; this
was not a reserved-host complete-service measurement and executed no GPU
work. Neither other receiver targets nor full-stream real-time capacity
follow from these costs.

Canonical integration keeps the checked common-cell decision loop and adds
the scalar curve as a second valid upper bound. Taking their minimum cannot
remove a possibility unless at least one independently valid certificate
excludes it. Raw and frozen-filter evidence still combine per fragment;
every rolling aggregate remains. A checked carried timing/carrier point may
export only strong presence or observed nonabsence: point absence and its
point hull are discarded. A miss immediately evaluates the full family.
Scheduled full-family refresh must fit the reserved clock-history lifetime;
a point veto never narrows that family or earns absence. The later fresh-unit
maintenance change and its pending weak-continuation checks are described
below.

For example, five fragments with coherence `.7` can straddle disjoint
eight-fragment windows as three plus two. Their disjoint means `.2625` and
`.175` permit absence, while the intervening rolling mean `.4375` exceeds
the `.30` absence cutoff. Since it is below the `.64` strong-presence cutoff,
that rolling result is **ambiguous/unscored**, rather than present; it still
interrupts quiet. Skipping the rolling window would remove this protection.

Curve keys are actual source-fragment identities and immutable preword
weights, rather than a rolling unit's relative offsets. Repeated rectangular
anchor/period hulls can nevertheless widen an old fragment's marginal timing
domain. Recentring by source displacement `d` changes it by
`d(P1-P2)`, bounded by `|d| (P_high-P_low)`. Monotone forward refreshes
telescope in their total source advance. Preparation therefore includes
fixed public-lifetime padding, but every reuse still checks actual prepared
absolute timing, period and carrier containment. Padding never changes the
scored family or physical coverage. If it needs future samples, preparation
must wait for its geometry-derived observed endpoint; it cannot silently
invoke an expensive fallback on every rolling unit. The fixed tail and
history budgets include that extra preparation support.

Independent review rejected an intermediate fixed 128 MiB shared-memory
reservation: sixteen possible raw/filter pairs at the 100,000-segment ceiling
can exceed it before temporary storage. The integration instead retains eight
active fragment entries, admits each replacement using a geometry-derived
allocation bound before allocation, and charges construction, retained
buffers, shared numerical workers and their started stacks separately.
The coordinated lease uses actual available resources and the requested full
worker budget, rather than an arbitrary portable cache fraction. Resource
failure is explicit; missing observation and cancellation never become
physical completion. These are source-level requirements, still awaiting
the canonical integration checks and complete-service measurement.

The first integrated pure check then failed after 25 assertions in the
unchanged cubic-interior control (`T=[0,1]`, period 32 input samples).
The error was `Quiet sweep segment has no representable interior`.
The other four named pure checks passed; generic PCM checks remained held.
The retained output and hashes are
`local-evidence/fast-native-curve-floor-pure-checks.txt` and
`local-evidence/fast-native-curve-floor-integration-hashes.txt`.
Source tracing located a real endpoint case: outward rounding the preparation
interval can leave a final segment whose endpoints are adjacent long-double
values. Such a real interval still needs a bound even though no midpoint is
representable. The interpolation piece must be identified explicitly from its
integer source-cell boundary; rejecting or silently merging the interval
does not repair the coverage requirement. The proposed one-sided source-cell
selection is pending mathematical review and the unchanged regression rerun.

Independent mathematical and actual-source review cleared the proposed
piece-selection repair. The sweep already knows the next integer source knot
`n`, so its before piece uses source floor `n-1` and its after piece uses `n`.
The native callback validates that integer and all four observed samples,
then forms the same block polynomial. Adjacent Catmull–Rom pieces agree in
value and first derivative at the closed knot; both neighboring intervals
remain. The positive double-width guard and existing coordinate/coefficient
allowances remain. Production hashes for this bounded rerun are polynomial
`0010be77c3a64cfbd224b331635d72271d35bfca96ef3c1b6a921224124ae896`
and curve
`82a0056f9afac1e96ccd8bbe22e3b9a5f44d1136f28e28747f3efa60c2159148`.
An additional regression, appended after the unchanged original controls,
uses a negative origin, noninteger period 2.72 and adjacent long-double
neighbors of a shifted knot. It requires both one-sided source cells and
compares their endpoint cross/energy values with the canonical cubic.
Syntax and source review passed; the runtime rerun was still pending at this
checkpoint. This clearance does not establish receiver service.

The unchanged failed control subsequently passed in the canonical contract's
337 assertions. The appended negative-origin regression reported two retained
adjacent intervals and zero cross/energy endpoint error against the actual
cubic. Canonical matched and actual-carrier scalar runs passed 21,834 and
21,836 assertions. These receipts bind the component algorithm, not complete
receiver throughput. Outputs are
`local-evidence/fast-coherent-quiet-adjacent-knot-check.txt`,
`local-evidence/fast-canonical-curve-matched.txt` and the corresponding
actual-carrier log; exact integration hashes are retained in
`local-evidence/fast-adjacent-knot-hf-default-hashes.txt`.

## Ambiguous evidence and the original live-listener failure

The first canonical application `--loopback` check passed, but it did not
exercise the original default live suite's `continuous_console` fixture.
That exact fixture still failed with capture overrun at 7.09573 seconds,
following acquisition at 1.80632 seconds. All 439,289 samples were delivered;
automatic relistening did not recover the incomplete text. This was worse
than the earlier 29.5-second overrun. The paced capture supplied one twentieth
of a sample-rate second every 50 milliseconds through the witnessed identity
converter. Increasing the input queue would not establish sustainable DSP
service. The negative output is
`local-evidence/fast-gui-live-continuous-canonical-curve.txt`.

A matched actual-helper discriminator isolated a classification-driven work
cliff. An eight-word constant-coherence `.4` plateau is above the `.30`
absence limit but below strong mean `.64` and fragment `.8`. The old loop
only retained a small ambiguous cell if a strong point had already been
observed in that cell. It therefore exhausted all 65,536 cells and took
`.931750` process CPU seconds despite its upper bound being only
`.40000000001907721`. Retaining every geometrically small ambiguous cell
instead took seven cells and `.001448` CPU seconds. Both runs used the same
ring hash
`8f8ae384bbbd28e8994812336c2993410bea1f78f5b403bb703c2affaa38916f`,
support `[4094,11754)` and complete retained timing hull `[0,7]`.
No threshold, hypothesis or quiet-credit rule changed.

This bounded retention deliberately changes strong-peak discovery. The
existing narrow positive fringe formerly returned present after 15 cells,
with sampled mean `.87012490050675162` and hull `[6.125,7]`. It now returns
unscored after five cells with sampled mean `.11658691110062681` and the
wider hull `[5.25,7]`; the valid mean upper `.94121323767663123` remains.
The peak is retained, rather than disproved. Exact strong-label equivalence
is therefore **not** a result. An alternative that keeps refining every
potentially strong cell can recreate the cliff arbitrarily close to the
strong threshold; a separately declared near-threshold plateau remains a
necessary bounded-work check. Matched evidence is in
`local-evidence/fast-coherent-ambiguous-baseline-final.txt` and
`local-evidence/fast-coherent-ambiguous-fixed.txt`.

The actual original default live suite then passed with this bounded-retention
version, including `continuous_console`, completion between polls, retained
incomplete history, and wire/acoustic/acoustic-short live capture. Root ran
that suite without another root numerical job. The executable SHA-256 is
`17e0c8cb4ceaf63b0e772749f86aa6131b5db2fd8a794c670ca0fa3dd046efd5`
and Fast archive SHA-256 is
`774faf3c696dcac1d4eb7ff394146a4c160fb9a75adb28edc0a30f3faf8a9db6`;
output and hashes are in `local-evidence/fast-gui-live-small-ambiguity.txt`
and `local-evidence/fast-gui-live-small-ambiguity-hashes.txt`. This repairs the
measured fixture's service failure; it does not qualify every weak profile or
erase either original overrun.

The next source change separates strong presence from fresh observed
nonabsence. A checked common point above `.30` may interrupt quiet but cannot
export absence or narrow timing. Only a full family's retained hull can
transport an anchor, and only with a paired wholly fresh eight-fragment
receipt: the interval between its first and last **actual** public symbols,
and the checked physical support of the same point call, must both follow
the prior receipt without overlap. Acquisition's actual consumed input tick
initializes the physical exclusion, including its lookahead. Every rolling
aggregate still vetoes or scores quiet. Certified absence, stale support and
recycled source cannot refresh; fresh random noise can sometimes exceed a
threshold, so deterministic immunity to all Gaussian realizations is not
claimed. Inconclusive attempts wait for the next wholly fresh unit, rather
than repeating on every overlap. Full-family/point contradictions must remain
unscored. Source transport and actual hull contraction are separate metrics.
Long moderate continuation, deliberately wrong hints, a reused elevated
fragment, and genuine nonzero-noise tail completion are pending falsifiers.

Independent review found an additional inference defect before those checks:
a late traversal failure could leave an already accumulated **partial** hull
and an earlier measured nonabsence point. Unscored status alone did not
distinguish that from a complete retained family. Transporting that partial
hull would discard unvisited hypotheses. The repair explicitly marks a
complete partition only after every initial cell is certified negative or
represented in retained scope, including all unvisited cells on work/storage
exhaustion. Raw failure and cancellation suppress hull authority. The actual
observer uses a shared receipt validator; complete-family/point disagreement
is unscored and recorded, while partial metadata cannot transport timing.
The deterministic regression tests this inference boundary. It does **not**
claim to reproduce a late numerical fault: straightforward overflow attempts
can fail earlier during full-domain curve preparation. No fragile fault hunt
or another detector is needed to validate the explicit authority boundary.

History viability is also distinct from counting receipts. Candidate transport
uses the same native curve-support calculation for a conservative fixed public
calendar envelope, full 21-tap support, cubic neighbors and preparation padding
through both the next fresh unit and the physical quiet-tail horizon. The
fixed history budget includes canonical marker-delivery and DATA-lookahead
lag. If that support does not fit, the prior complete family remains, quiet
stays unscored, and an explicit support-limit diagnostic is retained. This is
a profile-derived allocation, not growth with transfer duration. The bounded
continuation fixture reports actual maximum requested support versus fixed
history capacity; it must also show useful hull contraction, late-live
progress and eventual noise-tail completion.

Independent review cleared these bounded source/fixture checks before runtime.
The wrong-hint interval is five seconds (live seconds 5 through 10), shorter
than this fixture's approximately 6.59-second old clock-history horizon, and
an exact externally supplied hint is then restored. Passing therefore shows
safe retention through that interruption and late-live maintenance; it does
not by itself demonstrate autonomous recovery with indefinitely wrong hints.
The fixture's acquisition and initial/restored hints are explicitly favorable
component oracles, not canonical acquisition qualification. Both actual
observation time at completion and its possibly backdated physical completion
tick must fit the same declared canonical tail. Extra scheduled calendar input
is available only to expose a late failure, never to turn it into a pass.

The integrated helper subsequently passed 347 assertions. Both the `.4`
plateau and the separately declared `.64-1024*epsilon_double` plateau stopped
after seven cells, including the latter's upper bound straddling `.64`.
The same elevated-fragment control also passed. These results establish the
bounded ambiguity decision and receipt-authority checks, not long-continuation
liveness.

The first twenty-second moderate continuation **failed** after 29,154
assertions: maximum propagated timing width `191.17989563025301` exceeded its
predeclared `190.8304` old-horizon bound. At observed tick 387,353 it had
processed 3,968 public events and accepted 30 disjoint timing receipts, with
16 strict contractions. The last anchor was source 11,423 with width
`186.57189521553073`; the maximum cell count was 1,861. There were zero
contradictions, stale units or support-limit failures. Its maximum checked
support span 19,435 still fit fixed history capacity 22,951, with reported
peak workspace 205,702,808 bytes. Thus source transport alone did not provide
the promised useful width control; this was not an observed input overrun or
false completion. Output is
`local-evidence/fast-coherent-weak-continuation-check.txt`, with exact hashes
in `local-evidence/fast-interval-policy-weak-integration-hashes.txt`.
The width criterion remains unchanged while its failure is investigated.

A source-real candidate cause is the scalar curve's single derivative maximum
over its whole contiguous prepared input hull. That hull includes live public
peaks even when a retained wrong timing cell samples only small background
noise. Dividing the resulting global clock-error bound by that cell's small
public norm can saturate its coherence upper at one. The bounded ambiguity
policy then correctly retains it; repeated rectangular timing/period transport
can continue widening. This is a hypothesis, rather than an established cause.

The next discriminator uses **one actual retained boundary leaf** from the
same failing source-reference 11,423 family. A synchronous borrowed diagnostic
exposes its exact input, descriptors, leaf and actual immutable cached curves.
It reports nominal coherence/norm, global clock error, native allowance and
CFO terms, and compares a direct per-symbol/tap derivative enclosure over that
same leaf's complete clock-expanded support. No new signal, phase mesh, work
cap, threshold or width criterion is introduced. The ordinary failure remains
visible. Only if this valid local enclosure makes that same cell negative is
clock-bound locality established as a productive repair target. These temporary
production diagnostic hooks and interval-breakdown storage serve this causal
question; remove them after the needed bound evidence and provenance are
retained and the operating replacement is reviewed.

The approved single-cell diagnostic preserved the original width failure and
returned `SAME_cell_negative=0`. Its actual retained leaf used
`T=[92.97766355005369,93.72097787362154]` relative to input reference 373,718,
`P=[31.99040287913625,31.99520287956826]`, at source reference 11,423.
The actual common-point mean was only `.0077861645916621`. Direct local
derivative bounds reduced the mean upper to `.265237385397`, but fragments
6 and 7 still had upper one: their nominal norm lower bounds were
`.00237108116607835` and `.00120761426823288`, versus local clock errors
`.0761082811938975` and `.0713055395100666`. Thus the required `.8` fragment
veto still prevented exclusion. Removing it or testing only the mean would
hide the failure. Derivative locality alone is **not** an established complete
repair. The output is
`local-evidence/fast-coherent-clock-boundary-diagnostic.txt`.

The next approved diagnostic changes only the numerical expansion center for
those two fragments. It rebuilds the **existing** native scalar curve at the
actual retained leaf's period midpoint, preserving the full leaf period/CFO
interval, original reference, samples and marginal word-center rectangle.
Words 0 through 5 keep their original bounds; 6 and 7 use the minimum of the
original and newly valid bounds. Both mean and fragment conditions remain.
This distinguishes full-parent expansion-radius slack from derivative
locality; it introduces no new physical timing hypotheses or receiver dispatch.
An operating per-leaf rebuild policy is not proposed. In particular, changing
an integer nominal period can split formerly coincident shifted knots, so a
period-bank implementation can greatly increase recurring preparation and
storage even if this two-fragment calculation helps.

The second matched diagnostic preserved the same width failure. Centering
alone gave combined mean `.14266094` but fragment upper `.88053022`, still
not negative. Centering **and** the local derivative enclosure for fragments
6 and 7 gave combined mean `.0623323540` and maximum fragment `.2535186785`;
all other fragments retained their original bounds. Fragment 6's norm lower
bound became `.11578785`, versus its earlier `.00237108`; fragment 7's became
`.00214454`. This establishes that both expansion conditioning and derivative
locality matter for this affine cell. Output and hashes are
`local-evidence/fast-coherent-centered-period-check.txt` and
`local-evidence/fast-coherent-centered-period-hashes.txt`. It is not an
operating rebuild strategy or whole-hull/service qualification.

### Bounded variable clock is not an affine slope

Before selecting the tighter production representation, review exposed a
larger applicability defect. A public clock-rate bound permits a time map
with derivative anywhere in `[P_low,P_high]`; it does not imply one affine
`T+P*s` map over eight fragments. The existing per-word global clock-error
norm can cover local deviations around a nominal slope, but the preceding
word-center mapping `X=T+word_offset*P` already excludes nonaffine histories.
Subdividing an affine period cell does not shrink those missing histories.
Consequently the affine diagnostic's successful cell removal is **not** a
certificate for all bounded variable clocks. Pure joint-period production
changes are held until this residual is included.

For endpoints `a,b` and actual secant period `P`, the valid residual envelope
for `t'(s)` in `[l,u]` is

`r(s) <= min((u-P)(s-a), (P-l)(b-s))`,

`-r(s) <= min((P-l)(s-a), (u-P)(b-s))`.

Its worst case over the secant is
`(u-l)(s-a)(b-s)/(b-a)`, with maximum `(u-l)(b-a)/4`.
The conservative 512-symbol geometry used in this fixture can therefore
require about 2.46 input ticks of interior warp, substantially more than the
approximately `.072`-tick clock uncertainty inside a contiguous sixteen-symbol
word. Any next comparator must cover both word centers and within-word
residuals, retaining all such histories. Threshold or width relaxation,
per-leaf affine rebuilds and an affine simulator pass do not resolve this gap.

The first warp-aware comparator used the **actual** extended source interval
`A=-175, B=176`, length 351, for the same retained leaf. It treated `T` as the
path's actual time at source zero and constrained the full-interval secant to
the leaf's period interval. For a positive subinterval length `u`, the reachable
increment was bounded by

`[max(l*u, P_low*L-u_rate*(L-u)),`
` min(u_rate*u, P_high*L-l*(L-u))]`,

where `l,u_rate` are the full admitted instantaneous period limits and `L=B-A`;
negative offsets use the negated interval for their positive length. This
single bridge accounts for both inter-word and within-word displacement.
The numerical reference used only `T+Pc*word_mid` with fixed `Pc`; it did not
also add an affine word-center period spread. All newly reachable target
neighbors were observed and received separate native/coordinate allowances.
CFO retained the full admitted maximum period. No affine certificate was used
to reduce the warp-aware bound.

That comparator returned mean upper `.6058318877` and maximum fragment one;
fragments 5, 6 and 7 remained uninformative, with residual radii around
1.30–1.42 input ticks. It contained the same actually sampled affine point
mean `.00778616` and preserved the original width failure. Output and hashes
are `local-evidence/fast-coherent-clock-bridge-check.txt` and
`local-evidence/fast-coherent-clock-bridge-hashes.txt`. This rejects the
usefulness of the **whole-residual norm enclosure** here. It neither exhibits
an actual high-coherence nonaffine path nor proves physical unobservability.

The `.30`/`.8` guards, eight sixteen-symbol fragments, and the synthetic
postfilter white-noise/narrow-peak fixture are engineering choices, not a
user-specified theorem about every physical channel or weak SNR. In particular,
the empirical width bound is not the same as the checked memory-support
condition. They remain preserved falsifiers while their applicability is
reviewed. Existing SSB code independently encloses each public word's midpoint
hitting time before aggregating, rather than applying one long affine slope;
its fixed-clock pulse/phase mesh still leaves local word/frontend warp and
continuum coverage to qualification. That suggests a bounded next comparator
separating reachable word centers from local sixteen-symbol/FIR deformation,
without transplanting a long unit lever into the SSB model or claiming that
independent maxima have already passed noisy-tail liveness.

The per-word comparator reused all eight existing curves without fallback.
It gave mean upper `.268665150613` but maximum fragment one, preserving the
same width failure. Fragments 0 through 5 were bounded by approximately
`.01293, .01759, .01888, .02300, .03049, .04644`; fragments 6 and 7 still
had upper one because their local warp-error norms `.0773` and `.0808`
were large relative to their nominal low energy. This isolates the remaining
relaxation to two **local** fragment bounds rather than the long unit lever.
The result is in `local-evidence/fast-coherent-word-midpoint-check.txt` and
its matching hash record. An upper of one remains a conservative unknown;
it is not evidence of an achievable high-coherence clock path.

### Projected threshold calculation, before a production representation

The next bounded calculation keeps the actual real clock-increment structure
instead of treating its whole sample-vector error as arbitrary complex noise.
On either side of the word midpoint, the sample-time residual is a signed
prefix sum of physical time increments in
`[(P_low-P0)*delta_source, (P_high-P0)*delta_source]`. This finite increment
box covers every absolutely continuous bounded-rate path at the scored source
locations; it does not assume a common within-word slope.

Let `S=||s||²`, `tau=.8`, `A=s*sᴴ-tau*S*I`, and linearize the finite cubic as
`y=y0+B*d+r2`. Projection and prefix summation occur **before** interval
maxima. The threshold functional satisfies

`yᴴ*A*y <= F0 + max_d 2 Re[(A*y0)ᴴ*B*d]`
` + (1-tau) max_d |sᴴ*B*d|²`
` + 2 ||A|| (r0_upper+E1) E2 + ||A|| E2²`.

The projected quadratic follows from
`eᴴ*A*e <= (1-tau)|sᴴ*e|²`; it avoids the much larger arbitrary-direction
norm quadratic. Here `||A||=S*max(tau,1-tau)`, `E1` encloses the linear clock
term, and `E2` includes the local C1-cubic second-order remainder over all
checked knot crossings, reference/target arithmetic and full CFO allowance.
For `q0<tau`, the existing nominal certificates give the correctly signed
`F0 <= S_lower*n_lower*(q0-tau)`. Polynomial interval operations and Bernstein
bounds propagate the separate derivative/projection coefficient uncertainty;
the existing `Y` radius is not silently copied to new quantities.

Strict negativity must hold on **every** existing segment covering both full
reachable midpoint hulls. It implies each fragment coherence is strictly
below `.8`; a closed numerical cap of `.8` and a separate strict flag suffice
with the unchanged bounds on fragments 0 through 5 to establish the `.30`
mean condition. No invented `nextafter(.8,0)` margin is needed. An optional
quantitative cap uses the actual negative functional margin divided by
`S_upper*Nmax`, with checked target-norm upper `Nmax`.

This remains an appraisal calculation, not an operating kernel or a new
search grid. Its elementary interval helper checks actual rounding, gradual
underflow and precision. The native-cubic affine point and one predeclared
sign-changing local rate path, including a source-knot crossing, are
falsifiers. That local path is not asserted to extend through the full unit
bridge. Runtime evidence and any productive production representation remain
separate gates; a failed bound would still not prove physical unobservability.

The elementary interval controls passed **120 assertions**, including the
reduced-x87-precision rejection control. The two-fragment calculation then
preserved the original width failure. Both fragments were supported over
their complete reachable hulls, with zero unresolved segments, but neither
obtained a strict negative functional bound. Fragment 6's worst upper was
`+.34839910`, comprising base `-.02805603`, linear support `+.35633966`,
projected quadratic `+.00028278` and remainder `+.01983269`. Fragment 7's
was `+.71894006`, comprising `-.87450747`, `+1.53256583`, `+.00076257`
and `+.06011912`, respectively. The declared affine and fixed sign-changing
native paths still had low coherence, approximately `.005`–`.007`; no actual
strong variable-clock witness was found. The unchanged aggregate remained
`.268665150613` with a fragment upper of one. Outputs are
`local-evidence/fast-coherent-clock-interval-check.txt` and
`local-evidence/fast-coherent-threshold-check.txt`, with their accompanying
hash records. Thus the projected quadratic was small, while the separate
base and linear extrema were still too loose. This does not establish that
the retained leaf is physically compatible or that a new operating search
is necessary.

The next bounded discriminator combines the base and linear polynomials
before taking their timing maximum. On the same existing normalized segment,
express `F0(X)` and every real gradient `g_m(X)` in the **same degree-six**
Bernstein basis. Degree-five gradients are elevated by padding their power
coefficients with zero before conversion. For each control index `i`, form

`H_i = F0_i + sum_m upper(g_mi * [d_m_low,d_m_high])`.

All uncertain-coefficient/rate endpoint products are enclosed. For any fixed
increment vector, nonnegative Bernstein weights sum to one, so
`F0(X)+sum_m g_m(X)*d_m <= max_i H_i` throughout the original segment.
This preserves their common timing coordinate while leaving the projected
quadratic and the existing clock/native/CFO remainder unchanged. The old
separate bound is reported alongside the joint one; their minimum is valid
because both enclose the same family. No additional knots, grid, optimizer,
physical threshold or production dispatch is introduced. This discriminator
still requires its numerical result and cannot itself resolve whole-hull
transport or complete-receiver service.

The reviewed joint calculation subsequently cleared **both** complete
reachable fragment hulls for this same captured leaf. Maximum joint
functional uppers were `-1.208932420394613146` and
`-.01163059483493115196`, versus the preserved separate-bound uppers
`+.34839910` and `+.71894006`. Quantitative coherence caps were approximately
`.754224` and `.792068`; the closed `.8` caps plus unchanged words 0–5 gave
mean upper `.218665`, with all fragments strictly below `.8`. Thus
`SAME_variable_clock_leaf_negative=1`. The original complete component still
failed its unchanged width criterion, `191.17989563 > 190.8304`; the result
removes this leaf's bound obstruction, not every retained leaf or the
continuation failure. Output is
`local-evidence/fast-coherent-joint-threshold-check.txt`. An independent build
overlapped execution, so this run makes no performance claim.

An operating extension also requires a representation beyond this deliberately
restricted `P0=32`, contiguous-sixteen, identity-filter calculation. Existing
curves retain aggregate cross/energy polynomials, while individual symbol
polynomials and primitive derivatives are transient; those aggregates alone
cannot reconstruct all projected rate-increment gradients for a frozen
twenty-one-tap filter. Classic nonuniform public positions, arbitrary nominal
periods and their shifted knots, full CFO, checked support and resource leases
remain explicit design obligations. In particular, the existing **affine**
negative bounds cannot be kept as a fallback that authorizes absence when a
variable-clock certificate is missing. Their sampled points can still veto
absence. The phase-diffusion engineering restriction below remains a separate
qualification limit rather than a deterministic phase-path certificate.

### Generalized component candidate, before operating dispatch

The next source packet uses a synchronous borrowed-state callback on the
**same canonical sparse polynomial sweep**. It adds no polynomial arithmetic
to existing callers: the callback exposes current symbol polynomials,
source/tap terms, primitive before/after pieces and their explicit source
floors. Views expire before the callback returns. An appraisal compiler
reconstructs outward interval primitives once per queried native block,
updates interval symbol polynomials only at the existing events, and forms
signed prefix/suffix rate-gradient sums over sorted unique source/tap
positions plus the midpoint. This uses real classic pilot gaps, not invented
DATA. At most 336 nonzero terms and 337 positions are needed. Projected
gradients are not retained per segment or per frequency.

A private component-only entry into the existing family traversal replaces
**every** affine negative bound with the supplied variable-clock bound.
Actual common affine points remain positive/nonabsence witnesses. Word
midpoints use the full-unit secant bridge; within-word rates always use the
full instantaneous limits. Existing global/angular curves over those new
midpoint ranges remain a cheap valid bound. Only nonpositive terminal cells
may replay their intersecting native blocks for the joint certificate.
Frequency centers on the existing constant-CFO cell, with residual phase
`|a|*(P_high*half_frequency + |frequency_center|*deltaP_full)`. The appraisal
may try certificate targets `.3` and `.8`, matching the unchanged detector
guards; these are numerical upper-bound targets, not new waveform hypotheses
or relaxed decisions. The canonical operating entry and Observer do not use
this component provider yet.

The predeclared packet retains the original captured two-fragment proof,
then uses the existing seed-431 noise at `P0=2.72` with the existing dense
twenty-one-tap filter and actual wire CFO envelope, first and fixed-reference
rolling units. A classic-wire `P0=3.2` case uses the sixteen actual offsets
`0..3,36..39,72..75,108..111`, plus one off-center constant-CFO positive
subset. A fixed direct raw/FF word query prevents a nominal pass that never
enters the generalized compiler. Outer limits stay 1,024 cells/depth 24.
Per-stratum component limits are 4,096 queried/replayed blocks, 100,000
emitted segments and 8 Mi polynomial-convolution coefficient pairs; exhaustion
is an unqualified failure, not a target for increasing the caps. These are
bounded experiment limits, not portable receiver admission limits. Source
counts distinguish initial interval assemblies, convolution pairs and
completed native sweeps from non-exhaustive read/operation counters; process
CPU and wall times include all work. Peak fixed block scratch is reported
separately from retained curves, history and worker stacks.

These are synthetic **filtered-observation** tests with no PCM. The physical
binding of a variable full-analytic baseband time warp to nominal audio-carrier
phase is separately under review; constant RF offset must not be confused
with that clock-coupled carrier term. Wiener-path coverage is also not supplied
by the CFO cell. Neither the component compiler nor its proposed cost check
establishes physical sensitivity, continuation/noisy-tail liveness or complete
receiver service.

### Packet result and bounded shipping disposition

The coordinator ran this packet once against isolated canonical coherent
objects and the frozen instrumented archives. Case A retained both strict
generalized fragment proofs (`F_upper=-1.20893241912` and
`-.01163061461`) and the original complete-component width failure, after
29,166 assertions. Its direct proof CPU times were approximately `.02411`
and `.01872` seconds. These remain postfiltered detector calculations, with
physical carrier binding and Wiener coverage unqualified.

Case B passed **25 assertions**. Its first and fixed-reference rolling noise
families used 65 and 67 cells, with wall times `.20477044` and `.033072128`
seconds (process CPU `.198034` and `.031951`). All their provider queries
closed through the existing angular curves: **zero** generalized fallback
certificates were required. The separate direct raw and twenty-one-tap
coefficient checks were strict, with process CPU `.027989` and `.262404`
seconds, respectively; the latter visited two native blocks and twenty
segments. Thus the B family pass must not be presented as evidence that
frequent generalized fallback is cheap. These were serial component owners,
not complete receiver capacity or GPU measurements.

Case C reached an external **65-second timeout**. Its log contains only the
initial preserved seed-431 fixture line, and no completed C result or final
assertion count. That does not locate the stall in its constructor: the
initial fixture printer flushes with `std::endl`, while subsequent case
input lines use buffered `\n` and the first family-result line occurs only
after native curve preparation and the whole family call return. Source
inspection found no new waveform/data-generation loop in classic setup;
the common noise generator had completed before the flushed initial line.
The exact runtime stage remains unknown. The positive-subset full-family
control would revisit that same unqualified classic geometry and was **not
executed**. No timeout, work cap or physical criterion was enlarged and no
repeat or further physical-clock extension is planned for this packet.

Logs are `local-evidence/fast-coherent-generalized-{A,B,C}-check.txt`; source,
object, executable and archive bindings are in
`local-evidence/fast-coherent-generalized-hashes.txt`. In particular, this
used frozen Fast archive `ae4265769a8e677426820f8bb16295b0f87ad03e03f72d58c3abbfc92566f7c5`
with the isolated coherent object listed there, rather than implying that
every concurrently changing source was in that archive.

The user's subsequent scope correction prioritizes a cheap synchronous Fast
modem, rather than further weak-signal or historical-search development.
The generalized provider remains outside operating dispatch. The artificial
weak-clock fixture belongs to manual retained research, not the standard Fast
correctness suite. The operating policy uses an explicit 1,024-cell and
depth-24 family budget. The first implementation made every exhausted
cell/depth/subdivision unit a terminal unsupported/incomplete error.
**Ordinary regressions rejected that integration:** `fast_session` stopped
at 37 intervals and only `.6` seconds of delivered audio, and `fast_telemetry`
also failed. The latter's focused diagnostic showed `optional_refresh=0`,
actual point mean `.030833`, family sampled mean `.031147`, no strong or
nonabsence point, and source reference 2,367. Thus an optional strong-point
refresh exception would not fix it. These failures are retained in
`local-evidence/fast-final-functional-check.txt` and
`local-evidence/fast-final-coherent-context-check.txt`.

The telemetry fixture transmits three classic sixteen-QAM intervals: 128
training symbols plus three intervals of 64 marker, 512 DATA and 64 pilot
symbols end at source 2,048. Source reference 2,367 is the midpoint of the
first entirely post-payload public unit, source 2,048 through 2,687. Its frozen
FIR support still extends back across the signal boundary. A bounded
inconclusive unit there is an erasure, not a failed acquisition or evidence of
a continuing strong public signal.

The corrected integration therefore interrupts quiet, preserves actual
positive-word causal guards, marks the observed unit as an unscored gap,
advances only the attempted-refresh calendar, pops that **current** unit and
returns. It neither refreshes the timing anchor nor credits absence, and a
later overlapping window cannot back-credit through that gap. Returning
prevents draining a queue of expensive exhausted units in one observation
call. A later current unit may independently certify absence. Preparation
quota exhaustion remains terminal. The work cap and quiet thresholds were
not increased; no historical unit is replayed. Independent source review
cleared this correction; its ordinary runtime regressions remain the next
qualification gate. Naturally terminal ambiguous geometry and ordinary
positive-only vetoes keep their prior behavior. This
engineering work restriction is distinct from waveform physics and shared
six-second physical quiet. A cell cap alone does not bound curve construction,
so the operating cache also reserves a conservative counted-sweep budget of
500,000,000 operations across all newly prepared raw and filtered curves in
one full-family call. Reused curves consume none of that construction budget.

For the canonical sweep's existing count convention, let `Q` be the number
of unique nonzero half-symbol source positions, `T` the number of nonzero
symbol/tap terms, and `B` the shared geometry's block-capacity bound. Each
primitive reads at most twice and crosses once per block, each term updates
once, affected-symbol updates are at most `T`, and at most `Q+1` segments
are translated. The conservative checked reservation is

`B * (712*Q + 432*T + 3134)`.

It uses the same geometry and 256-operation primitive charge as the actual
serial/parallel sweep. Zero frozen filters have zero counted preparation
work. Admission occurs before each constructor and therefore before its
heavy preparation; exhaustion interrupts quiet and propagates a typed
unsupported/incomplete error, with no overlapping retry. Independent source
review cleared this calculation and terminal policy. The counter deliberately
excludes derivative scanning, normalization, sorting and allocation; it is an
engineering restriction on counted sweep work, **not** a complete CPU-time
certificate. Ordinary operating regressions remain the release gate; no new
weak-clock or classic-cost campaign is required or implied.

The existing `fast_modem` regression later reached this preparation limit at
receive call 13: classic acoustic QPSK, 48-kHz sampling, 500 symbols/second,
191-sample input chunks and the ordinary supplied quiet tail. Its nominal
period is exactly 96 input samples. The failure-only context is retained in
`local-evidence/fast-final-modem-context-check.txt`; no new waveform case was
introduced. For this geometry the general reservation charges impossible
interior primitive crossings. If `P0/2` is exactly an integer, every native
half-symbol shift is integral, so each canonical block of at most one sample
has only boundary knots: one read per primitive, no sparse delta updates and
one emitted segment. The checked reservation for that exact structural case
is therefore

`B * (258*Q + 40*T + 3134)`.

The predicate uses exact equality with `floor(P0/2)`, with no tolerance; every
other period retains the general formula above. The 500-million full-family
limit, native sweep arithmetic, timing family and quiet acceptance remain
unchanged. This corrects an overestimate rather than expanding the work
allowance. Independent mathematical review cleared the formula; the source
checkpoint is `coherent_quiet_curve.cpp` SHA-256
`25127b4132e8e762097f41b4603a40b500212f576c53274c1df215a560b3f3ff`.
Strict C++20 syntax and whitespace checks passed. Independent finish-policy
and implementation reviews cleared that exact source. The same existing
`fast_modem` rerun cleared the counted preparation limit, then failed after
9.18 seconds at the same call's physical-completion assertion. Its receive
helper supplies seven seconds of zero PCM; the assertion's wording still
says six. This exceeds the current canonical classic-500-baud allowance
(about 6.407 seconds), so replacing that literal with the helper alone does
not explain or repair the failure. The result is retained in
`local-evidence/fast-final-synchronous-check.txt`. Count correction and quiet
liveness remain distinct outcomes; no complete CPU-time qualification is
claimed.

Source inspection identified a fixed-calendar accounting gap introduced by
the current-unit erasure policy: an inconclusive classic transition unit
guards through its observed right support, so the six-second ledger can
start only after a whole transition window. For this fixture that window is
1,280 source symbols, or 2.56 seconds at 500 baud. The prior tail used
`max(6 + fragment_step, public_window)`, allowing overlap that the erased-unit
barrier forbids. The independently reviewed correction applies only to
classic (`!capacity_mode`) profiles: use
`public_window + 6 + fragment_step`, followed by the unchanged pulse, clock,
preparation, support and clock-scaling guards. Capacity profiles retain the
prior formula, including the current short-acoustic default allowance.

The existing receive helper now supplies `end_silence_samples(p)` rather
than a hard-coded seven-second zero tail. Its decoded-content, EOF,
physical-completion and workspace assertions are unchanged. The receiver's
six-second threshold and erased-gap barrier are unchanged. This is a finite
service allowance derived from the public calendar, not a guarantee against
future noise vetoes. The one existing `fast_modem` rerun is the discriminator;
another failure does not authorize further tail growth. Source checkpoints
are Observer SHA-256
`106bc030761b951521ab5353b63f576687bc8a77b7567a15abbd7f42aebc39aa`
and test SHA-256
`5f9522e40f7f39a34214e38e483ef81779f1ffabb79b5ca7e6a3fe5667fd2ce1`.
Strict syntax and whitespace checks passed; independent finish-policy and
implementation reviews cleared both exact sources. The existing test then
passed the original classic-acoustic call and advanced to a later assertion,
failing after 27.56 seconds at `noise/tones kept resetting physical absence
through EVM`. The result is retained in
`local-evidence/fast-final-classic-tail-check.txt`. No further classic tail
growth follows from this result. The frozen `modem.cpp` is unchanged by this
tail correction.

That later assertion uses classic wire sixteen-QAM at 15,000 baud, followed
by seven seconds of fixed-seed Gaussian noise (standard deviation 0.2) plus
a 0.3-amplitude tone at 0.179 radians/input sample. Seven seconds already
exceeds that profile's canonical 6.25-second tail floor. The current
production rule requires every retained common timing/CFO hypothesis to
certify absence; moderate coherence, ambiguity and capped units can all
interrupt the quiet ledger without supplying a strong lock. Neither the
calendar allowance nor the engineering phase/clock admission promises
forced completion under arbitrary nonzero interference. The observed log
does not identify which of those conservative conditions blocked this
specific tail, so that cause remains unmeasured. A fixture-applicability
audit is separate from production quiet acceptance; no threshold, search
budget or additional tail change is justified by this assertion alone.

The corrected erasure integration then passed ordinary `fast_session`
(`60.77` seconds) and `fast_telemetry` (`1.56` seconds). The same default
short-acoustic checks exposed a separate backend-geometry error: `standard-fast`
inherited the competing sparse receiver's roughly `+/-280 Hz`, 22-ms
acquisition envelope even after that competitor was discarded. Its own
existing clean coherent envelope is about `+/-0.54 Hz`, zero delay and
300.045 ppm at the 1,800-Hz carrier. The wider unrelated CFO search consumed
the cell budget, prevented useful timing maintenance and ultimately exhausted
counted preparation on the longer attachment.

The minimal correction factors the existing coherent admission rule once
and gives each backend its own bounds. A declaration outside coherent
coverage retains the admitted sparse receiver alone; it is not clipped.
Dense, OFDM, fixed SSB and FSK paths keep their prior dispatch. The coherent
fallback also uses that same coherent rule. This changes neither the work
limits nor physical absence thresholds.

On the original `-6 dB` reference-band fixtures with spread Off and 100-ppm
sample warp, the corrected standard receiver recovered the 45-byte text
exactly in two intervals, with checksum and physical completion, and the
2,560-byte keyed attachment in 43 intervals, authenticated and physically
complete. Both had zero failed FEC frames. Their test wall times were 6.43
and 52.57 seconds; nominal supplied audio was 12.3001 and 89.2966 seconds.
The corresponding CTests still failed **only** obsolete workspace ceilings:
reported high-water storage was 235,834,040 and 235,302,296 bytes, including
lazy receiver workers and their stacks. Workspace-test repair is separate
from those observed functional passes. Results are in
`local-evidence/fast-final-observer-functional-check.txt` and
`local-evidence/fast-final-backend-bounds-check.txt`. These ordinary fixed
fixtures are not a new weak-signal campaign or a complete capacity estimate.
The contemporaneous encrypted SSB simulation failure uses the separate
`resilient-ssb` route and does not execute this coherent observer or bounds
selection; it remains a distinct investigation.

The final finishing policy also retires the unqualified **weak-only timing
refresh** from operating use. Anchor transport now requires an actual strong
point (`presence==present`) in addition to the same complete compatible
full-family hull and paired source/physical freshness checks. A moderate point
above `.30` still interrupts/vetoes quiet, but cannot refresh the anchor. No
new recovery procedure or physical threshold is introduced. The earlier
weak-maintenance source experiments and original width failure above remain
research findings; they are not qualifications of this shipping subset.

An earlier, conditional **affine** preparation alternative is retained below
as derived research. It does not cover the bounded variable-clock paths just
described, and the later local norm diagnostics did not establish it as a
complete repair. It stays on the existing knot family. With word-centered
source/tap lever `a_kj`, fixed preword weights and nominal period `P0`, write

`Y_k(X,P)=sum_j w_j x(X+a_kj*P)` and
`Z_k(X)=sum_j w_j a_kj x'(X+a_kj*P0)`.

On each existing union-of-shifted-integer-knot segment, `Y` is cubic, `Z` is
quadratic, and `sum_k |Z_k|²` has degree four. For the ideal finite Catmull–Rom
interpolant, neighboring pieces have the same derivative at their common
knot. Its piecewise bounded second derivative therefore supplies the valid
clock remainder, including knot crossings:

`||Y(X,P)-Y(X,P0)|| <= deltaP*sqrt(sup_X sum_k|Z_k|²)`
` + 0.5*deltaP²*M2*sqrt(sum_k(sum_j |w_j| a_kj²)²)`.

Here `M2` must cover the **entire** checked period-expanded input support, and
`deltaP` covers the original admitted period interval. Both public-symbol and
feedforward-tap levers remain. The current carrier/period phase cross-term and
native coordinate/interpolation allowances remain additional. A degree-four
Bernstein upper would need its own homogeneous coefficient-error radius with
the derivative/lever scaling; copying the existing `Y` energy radius would
not establish it. Sparse updates can reuse the same native sample polynomials
and existing knots, without another decoder or a new delay grid. This is a
conditional derived alternative, not implemented or qualified at this
checkpoint. The variable-clock applicability gap prevents promoting this
affine model on the strength of the successful centered affine comparison.

## Phase diffusion is a separate applicability limit

The public CFO family covers a constant carrier offset. It does not cover
arbitrary Wiener phase diffusion. Source review found that QAM declarations
could request up to 100 radians per square-root second while the quiet
observer had no corresponding phase-path model. The usual crystal preset is
`.5 degrees/√s`, approximately `.00873 radians/√s`; these units must not be
confused. The IC-7100 RF preset uses `.05 degrees/√s`.

The immediate shared admission repair is explicitly an **engineering
qualification restriction** to the exercised oscillator envelope. It checks
the effective active phase variance

`q_eff = margin² (sigma_base² + sigma_RF_active²) / (1-baseband_ppm*0.5e-6)`

against the actual double-valued `.5°/√s` baseband plus `.05°/√s` RF reference
at 100 ppm and margin one. RF diffusion is inactive when the RF shift is zero
or the reference is shared. The check follows diffuse/selective-AM rejection
and precedes receiver construction or source pulls, including simulation and
direct APIs. FSK retains its separate native compatibility calculation.
Larger unqualified QAM diffusion produces an explicit error. This ceiling
preserves those exercised normal presets; it is not a derived success
probability or a proof for every QAM rate, shape, hardware route or SNR.

The old continuous-channel fixture's `.01 radians/√s` at margin three was
channel continuity evidence, not a protected-source receiver qualification.
It now uses still-nonzero `.1 degrees/√s` at the same margin and retains its
clock, shared-reference, noise and callback-boundary assertions. Its inactive
RF phase remains ignored. No high-phase QAM waveform trial is needed or
authorized to test the early rejection surface.

Extending this restriction requires accounting for actual receiver filtering,
phase-induced ISI, unknown DATA-neighbor peak bounds, retained public energy
and the selection/error budget. Piemontese, Colavolpe and Eriksson's
[2024 revision of Discrete-time models and performance of phase noise channels](https://arxiv.org/html/2104.07264v2)
explicitly distinguishes continuous-time phase noise from a simple
post-matched-filter phase rotation, including power loss and ISI. Its model
does not itself qualify this receiver. A proposed Gaussian quadratic-form
and filter-commutator extension, with these missing route and error-budget
conditions, is retained in
[the related QAM phase discussion](fast-fsk-compatibility.md#related-coherent-qam-phase-gap-a-proposed-bounded-input-extension).
The FSK input-filter receipt cannot be reused wholesale because its peer
sample-rate identity and admitted converter set differ from QAM.

## Recent interpolation literature and applicability

H. L. Kennedy's October 2026 preprint,
[A Subsample Time-Delay Estimator with a Farrow Structure](https://arxiv.org/abs/2610.37980),
expresses a fractional-delay filter-bank MSE as a polynomial in delay.
This supports the architectural distinction between preparing fixed
polynomial statistics and evaluating delay, rather than validating this
receiver's bound or low-SNR behavior. The inspected material was its abstract;
its different two-sensor estimator and Monte Carlo comparison are not a
Fast receiver qualification.

N. V. Bakholdin, V. A. Chernienko and S. A. Bakhurin's March 2025 preprint,
[Digital resampling using Farrow structures](https://arxiv.org/abs/2503.09782),
contrasts cubic Lagrange interpolation with higher-order Hermite structures
and discusses bandwidth and smoothness limitations. Its abstract was
inspected; the full paper is in Russian. The cubic Lagrange kernel is not
the canonical Catmull–Rom kernel used here. Its findings therefore reinforce
keeping interpolation sensitivity separate from complete interval coverage;
they do not justify silently changing the native interpolation kernel during
this computational repair. Both citations are preprints, and neither
establishes the present receiver's physical sensitivity or service capacity.

## Existing modeled SSB quiet-tail regression and bounded padding

The final ordinary `fast_simulation` check failed after 54.96 seconds at its
existing `encrypted_session` control: QPSK, rate 1/2, 16200-bit LDPC, default SSB
profile, seed 702, zero declared/injected spread, clock and translation error.
The Session ended with `Incomplete: physical absence has not been observed`.
This profile uses the existing `resilient-ssb` path, independently of the newer
standard coherent backend's acquisition-envelope correction.

One bounded diagnostic reused the canonical XZ encoder, protected source codec,
analytic transmitter, SimulationChannel and typed receiver with the same text,
key and settings. Its ordinary encryption nonce was fresh, so it was not a
byte-matched replay. The reviewed diagnostic source was
`fast_ssb_session_quiet_diagnostic.cpp`, SHA-256
`0210c0e25b8dce1ecd450a378dbb4b3fa5cfe83cc90b78588b418b54a8b1cc0a`;
the root-run result is retained in
`local-evidence/fast-final-ssb-quiet-diagnostic-check.txt`.

The diagnostic acquired and received 16 physical intervals with zero failed
coding cycles. The source/quiet boundary was input tick 858859; the public
silence budget was 300000 samples (6.25 seconds at 48 kHz), ending at tick
1158859. The longest uninterrupted scored-quiet run was only 239452 ticks
(4.988583 seconds). The 53 timing-family checks contained one `no_detection`
veto, zero unavailable/unscored results, and six actual joint-marker nulls.
Thus an absent anchor or unavailable family was not the observed obstruction.
The veto interrupted the run; the final run was [1105284, 1155972), only 50688
ticks. Its next complete unit needed support through tick 1161604. Supplying
only that final 2745-sample shortfall cannot produce six contiguous seconds.
EOF correctly remained incomplete, without authentication or a synthetic end.

The bounded padding attempt changed only the SSB capacity transmit-silence allowance:
two fixed six-second observation opportunities, plus the existing public-unit,
clock, pulse, maximum-delay and frontend guards. The receiver still requires
six contiguous scored seconds and preserves every timing-family veto and
physical-quiet check. The fixed budget uses no packet/source length, and the
FSK and acoustic branches are unchanged. This is an engineering liveness
allowance for a conservative interruption, not a guarantee against arbitrary
future noise vetoes. The chosen validation is one rerun of the existing
`fast_simulation` regression, without further tail-growth trials.

The source changed from modem SHA-256
`f89cfb24e79520a8c72b3d1b4b8a07b218d39b3db3938cc518de33d678af8bfe`
to `c95632e45a20d7a5c417e1b295bd0e2134a809ab379c81060fc7f9cb76bcbfdd`.
The single patched `fast_simulation` rerun then failed after 60.64 seconds at
the existing Session's 60-second deadline, while the Session remained active
with `Receiving fast stream; content pending`; it had not reached channel EOF.
This is a different stopping condition from the original completed-input
failure and does not establish what a longer run would eventually return.
It nevertheless fails the unchanged useful bounded check. The result is in
`local-evidence/fast-final-ssb-tail-check.txt`. No second tail increase or
receiver optimization campaign follows from that failure. The next scoped
decision is whether the existing coherent SSB route supplies cheap supported
operation, or the expensive modeled route needs explicit operational rejection.

The reviewed finishing decision reuses the existing standard coherent receiver
for the fixed SSB tuples formerly selected unconditionally by
`supports_modeled_ssb_receiver`. It applies only when
`coherent_receiver_bounds` covers the full configured request; otherwise the
public Receiver rejects explicitly, with no clipped hull or broad sparse/FIR
fallback. It leaves the waveform, source/FEC and all other family dispatch
unchanged. The Session retains the same comparison against six actual seconds
after the modeled quiet boundary, now for the standard SSB backend as well.
Existing backend-name assertions change to `standard-ssb`; exact content,
authentication, quiet, incomplete EOF and cancellation criteria remain.
A 500 ppm request supplies a cheap negative dispatch check at the Receiver,
shared declaration validator and SimulationChannel, with zero source calls.
Shared fixed-SSB preflight now applies the same coherent envelope before the
generic sparse-admission branch, so GUI/simulation/source preparation cannot
inherit the wider historical search declaration. It does not recurse through
Receiver construction.

The sparse-specific doubled padding was then removed: standard-only SSB uses
the prepadding public tail, combined with the existing coherent-observer tail
bound through `end_silence_samples`. The failed attempt is preserved above;
there is no further tail-growth trial. The changed `modem.cpp` checkpoint is
`47433d5f0dca9626eda19300d83eca979934a685f63e76a9b97fb175a84255ff`,
and shared admission is
`9b5039ce863da0b82137fb91f61376b1f422a114d8b55d61eaa902b7ec7d78c9`.
Syntax checks pass; the one existing regression discriminator is pending.
Neither whole-fixture 54.96/60.64-second wall observation is a separated
receiver CPU-capacity measurement.

The first standard-dispatch `fast_simulation` rerun stopped earlier, after
.33 seconds: its old positive channel-continuity fixture requested the now
unsupported SSB common-CFO envelope (300.015 ppm, +/-150.458 Hz). It did not
reach the encrypted Session discriminator. The oversized SSB rejection remains;
the pure continuity/noise/link-budget check now uses the existing tracked wire
QAM4 envelope with a 15 Hz declared RF bound. The existing tone-frequency check
uses that same supported family with a 20 Hz RF bound, unchanged .01 Hz
agreement tolerance, nonzero actual translation and more than .1 Hz realized
displacement. These are channel-effect checks, not SSB sensitivity trials or
production-envelope widening. The corrected fixture checkpoint is
`d0b1a3d2a07b36c391468d1ed52f7496ef3b4d7b72e1dcbfa8e4de9197f4cfde`.
The same existing full regression remains the discriminator; no new campaign
is added by repairing its unsupported setup.

The diagnostic prototype and binary serve only this causal investigation and
can be removed after the result and required provenance are retained here and
in validation.

## Final synchronous integration and hostile-tail contract — 29 November 2026

Later ordinary integration supersedes the pending count/tail and standard-SSB
regression statements above; the scoped mathematical and physical-qualification
limits remain. The classic 500-baud count check now uses the exact integral
half-period reserve `B*(258*Q + 40*T + 3134)`; the general case retains
`B*(712*Q + 432*T + 3134)`. The 500-million preparation quota is unchanged.
For classic profiles only, the derived tail is now
the `public_window` duration followed by six scored seconds, plus
`fragment_step` and the existing pulse/clock/preparation/support guards;
capacity-profile tails are unchanged, including the 10.422-second
short-acoustic duration. This is the calendar allowance established by the
ordinary classic regression, not a promise of liveness under future noise
vetoes.

The final `fast_modem` hostile-tail contract check passes in 59.76 seconds for
wire and acoustic cases using the same five-interval bit payload but distinct
channel waveforms. The wire case uses classic 48 kHz / 15 kbaud, 16-APSK at
amplitude 0.5, followed by seven seconds of seed-317 Gaussian noise (sigma
0.2) plus `0.3*cos(0.179*i)`. The acoustic case uses classic 48 kHz /
500-baud QPSK at amplitude 0.35 and a 1,800 Hz carrier, followed by seven
seconds of the deterministic Gaussian stream continued after the wire noise,
plus a 0.3-amplitude 1,800 Hz tone. Each remains incomplete
(`physicalComplete=0`, no completion
tick), with no EOF promotion or phantom DATA. The prior unconditional must-complete
assertions were retired. The exact quiet-veto cause is unmeasured; this check
validates safe incomplete handling, not restored hostile-tail liveness,
ambiguity resolution, EVM, or weak-signal sensitivity. Its source/result
binding is in `local-evidence/fast-final-hostile-tail-contract-check.txt` and
`fast-final-hostile-tail-contract-details.txt` (test source `c5824f1e`, observer
`106bc030`, curve `25127b41`).

The corrected existing `fast_simulation` regression also passes in 14.84
seconds with the existing standard coherent SSB route, within its complete
admitted envelope. It verifies encrypted Session content/authentication,
physical quiet, routing, cancellation, and source-free rejection outside the
envelope. Unsupported requests reject before source access; no sparse fallback,
clipping, or additional tail growth was introduced. The earlier failed
standard-dispatch runs remain historical setup/implementation failures and are
superseded by this corrected regression, not erased. The check is recorded in
`local-evidence/fast-final-synchronous-simulation-check.txt`.

These ordinary integrations do not establish physical-device service,
hostile-noise completion probability, a timing-continuum or carrier-drift
certificate, or general weak-signal sensitivity. The original variable-clock
width failure and weak-continuation limit remain; the broad generalized C
diagnostic timed out before case output. No expanded clock, noise, or
sensitivity campaign follows from these results.
