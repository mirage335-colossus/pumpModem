# Matrix FSK coarse word-search routing

The native blind short-burst receiver starts with unknown DATA arrival and
ordinal. At each public timing, ordinal and residual frequency hypothesis it
evaluates 1,024 keyed words using 64 capped, normalized tone powers per word.
The CPU constructs 1,024-bin power rows from zero-padded 512-sample apertures.
The route responsible for a hypothesis receives its row indices and keyed tone
map. The alternative GPU route uses the same power rows and maps, returns a
maximum and candidate mask per hypothesis, and leaves raw powers on the host.
Every admitted hypothesis reaches the same host decision rule in public timing,
ordinal, frequency and word order. [Native receiver and processing view](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#blind-word-search-on-cpu-and-gpu) · [Blind waveform and decision boundaries](fsk-blind-helper-acquisition.md)

## Numerical bound for candidate selection

Let `S(w)` be the exact sum of the 64 binary32 input powers for word `w`.
Each term is finite in `[0,8]`, so `0 ≤ S(w) ≤ 512`. The CPU and device both
add in tone order. The shader uses GLSL `precise` for the sums and emits
SPIR-V `NoContraction`. Vulkan's FP32 add and subtract are correctly rounded
with the applicable rounding mode, and unrequested denormal handling can
flush tiny terms or intermediates. For a bound that permits directed rounding,
use `u = 2^-23`, one binary32 significand spacing relative to 1. For each
ordered sum, `E = 512 × 64u/(1−64u) ≈ 0.00390628` bounds accumulated rounding
error. A conservative additive term for flushing both inputs and outputs is
`128 × 2^-126/(1−64u)`, which is negligible at this scale. This calculation
uses nonnegative inputs and preserves the detector's original order.
[Higham, *The Accuracy of Floating Point Summation*](https://epubs.siam.org/doi/10.1137/0914050) · [Khronos SPIR-V arithmetic requirements](https://docs.vulkan.org/spec/latest/appendices/spirvenv.html#spirvenv-precision-operation)

For any CPU maximizer `c` and the GPU maximizer `g`, the CPU's reported
value at `c` is at least its value at `g`. The exact gap `S(g)−S(c)` can
therefore be at most `2E`, and the GPU can increase the reported gap by a
further `2E`. This gives `4E ≈ 0.01562512`, with room in the shader's
`0.016` margin for the threshold subtraction's rounding. The returned
1,024-bit mask therefore includes every CPU maximizer under these assumptions.
The host recomputes FP32 sums for that mask, uses the normal full CPU scorer
for a dense mask, and resolves equal capped scores using the original raw FP64
sum and stable public order. The margin constrains device-to-host evidence
selection. Detector thresholds and received powers continue to use their
original units and values. [Shader and mask](../../_appraisal/algorithms-matrixModem/detector-ui/word-search.comp) · [Host scorer and exact refinement](../../_appraisal/algorithms-matrixModem/detector-ui/word-search.cpp)

## Coherent scores near flat word powers

The native Vulkan coherent shader accumulates exposure-normalized group
powers in FP32. The host accumulates the group powers in double. Consider a
64-tone hypothesis with zero phase and carrier correction and 1,024 words.
Every word's selected bin has amplitude 2 in each row, except one word's
last bin at amplitude 2 plus two binary32 spacings. In the two-tone rung,
ordinary word powers are 256. The target's final group adds approximately
`1.91e-6` more. FP32 addition rounds that difference away at 256. The CPU
retains it and the population contrast tends to `sqrt(1023)` for a single
outlier. The rung's physical support exceeds a cutoff of 20. A rule that
confirms only high device scores can therefore miss the CPU decision.

For a bound `D` on word-power errors, the maximum can increase by `D` and
the mean can decrease by `D`. Centering is an orthogonal projection, so the
population deviation can decrease by at most `D`. The Vulkan route guards
both `M - mean + 2D >= cutoff * (deviation - D)` and
`2.25 * (M + D - groups) / sqrt(groups) >= cutoff`. It asks the CPU to
score the full hypothesis when both checks hold on any rung. The shader
uses `(groups + 64) * eps32 * max(M, 1)` for power accumulation and moments.
An additional allowance accounts for cancellation while clipping and adding
complex samples. For an amplitude error radius `E` over the vector of
exposure-normalized group sums, the triangle inequality gives a power
allowance of `2 * sqrt(M) * E + E^2`. The guard uses
`E = 64 * eps32 * sqrt(8 * tones)`, covering the scale of the operands even
when their sum is small. These allowances are an engineering guard. A
general certificate would require bounds for each executed operation across
the supported devices and ranges. The shader sends the flag in its 20-byte
result record. The CPU also confirms the narrow band around the cutoff.
[Native coherent shader](../../src/matrix/score_coherent_shader.hpp) · [Host rounding analysis](https://epubs.siam.org/doi/10.1137/0914050) · [Vulkan arithmetic precision](https://docs.vulkan.org/spec/latest/appendices/spirvenv.html#spirvenv-precision-operation)

## Conditioning a Tensor Core projection

The ranking bound above starts with the same normalized binary32 powers.
It cannot be carried back through a low-precision projection. In the matched
Blackwell counterexample, an out-of-search-band 1,400 Hz tone 2,769 times the
noise RMS led to scores of 20.082 for the CPU FFT and 13.156 for the original
raw FP16 matrix DFT. The results were on opposite sides of a cutoff of 20.
Power-of-two scaling protected operand range while rounding both samples and
coefficients before their contributions could cancel. A check triggered only
by a high computed score cannot recover a suppressed candidate. A 1,406.25 Hz
blocker exercises an odd bin with a 512-sample period, and 1,403.125 Hz also
tests physical leakage into neighboring bins. Low precision after digital
isolation and dynamic range already lost at the analog front end are different
questions. [Native evidence](../../docs/matrix-modem.md#matched-workload-replay-with-concurrent-stages-and-packed-maps) ·
[HF interference and its nonstationarity](../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md) ·
[Receiver front-end and ADC reference planes](../highFidelity-triple_Robust_Modem/Fable-5.2/55-equipment-and-front-end-effects.md)

The factored route puts the first six radix-two stages of the zero-padded
1,024-point decimation-in-frequency transform in FP32. The 64 resulting
16-point Fourier transforms share one real matrix representation of the
complex basis. Each real coefficient and sample component is represented by a
rounded FP16 high part and an FP16 residual scaled by `2^11`. Three short
matrix products evaluate the high-high and the two cross terms. The epilogue
adds the cross terms at scale `2^-11`; the omitted residual-residual product
is second order in the operand rounding errors. The shorter contraction
also limits error accumulation inside a single Tensor Core dot product.
[Sorna et al., mixed-precision Tensor Core FFT](https://doi.org/10.1109/HiPCW.2018.8634417) ·
[Ootomo and Yokota, scaled residuals and accumulation](https://arxiv.org/abs/2203.03341) ·
[Fasi et al., multiword arithmetic and blocked accumulation](https://doi.org/10.1137/21M1465032)

The conditioning check compares the aperture's scaled input L1 norm against
the approximate median reference magnitude, with a tighter budget for larger
coherent exposures. If the reference cannot support the roundoff envelope,
the complete cuFFT row replaces the matrix output before normalization and
scoring. The envelope budgets the intended arithmetic. Matched interference
cases exercise the fallback and its ability to preserve weak-word decisions.
The envelope does not certify every standardized score. Tensor accumulation details and ordering vary with the
hardware and library. Correcting operand rounding can even worsen accuracy
on some inputs when the correction changes the accumulation. The recent
Ozaki study is precedent for accuracy-driven precision escalation with a
fallback when a finite split budget cannot meet it; its GEMM and LU bounds do
not apply to this detector. [Valpey et al., cross-generation formal models and counterexamples](https://arxiv.org/abs/2502.15999) ·
[Carson and Ma, adaptive splitting and fallback](https://arxiv.org/abs/2611.03158)

A decision certificate would start with a componentwise complex error radius
`E` valid for both projection routes. The medians of the powers formed from
`max(|z|−E,0)` and `|z|+E` enclose the reference median, and hence the noise
normalization. After that normalization, let `δ_i` bound the complex error on
the clipped input to a coherent sum. The radial amplitude cap at `sqrt(8)`
is nonexpansive. A window of exposure `m` changes its contribution by at most
`2 sqrt(8) Σ δ_i + (Σ δ_i)^2/m`. Sum these errors over groups for a bound `D`
on each word power. For the approximate powers' maximum `M`, mean `μ`, and
population deviation `σ`, the exact standardized maximum is bounded above by
`(M−μ+2D)/(σ−D)` when `σ>D`, and the support term by
`2.25 (M+D−G)/sqrt(G)` for `G` groups. The support bound remains useful when
`σ≤D`. A candidate can be skipped only when the applicable upper score stays
below admission, or after the original projection is used. Analogous bounds
must cover capped per-tone energy, spread weights, and any enabled statistical
or fine detector. This is an analytical direction for automatic certification,
with separate work needed to establish the projection error radius and measure
the complete cost of the resulting reruns.

### Bounded integer leaves in production

The second implementation uses six FP64 butterfly stages followed by the
same 64 real representations of 16-point complex transforms. Each operand
uses three signed radix-128 digits after scaling and rounding to Q20. An
INT8 matrix multiplication returns the nine INT32 digit products. A
32-term product fits INT32, and the weighted integer reconstructions fit
the exact range of FP64. The aperture error envelope adds FP64 butterfly
and root error, both operands' Q20 rounding, the final FP32 conversion,
and error relative to the native reference FFT. An early try retained an
extra binary range bit and the compensated route's `64 sqrt(K)` median
multiplier. It rejected essentially every tested receiver aperture. The
current scale uses an outward FP64 prefix bound, and the reference guard
uses the error allowance required by the downstream score.
[Ootomo, Ozaki and Yokota, INT8 Tensor Cores](https://doi.org/10.1177/10943420241239588) ·
[Abdelfattah et al., integer-slice error analysis](https://doi.org/10.1137/25M1768539)

Let `m` be the approximate median reference amplitude and `E` the complex
projection radius. The exact median lies within `E` of `m`. The eligible
geometry has one cell per tone and `K ≥ 32` tones. With clipping radius
`R = sqrt(8)`, the error in one normalized and clipped amplitude is bounded
by `(sqrt(ln(2)) + R) E / (m − E)` before arithmetic allowance. Require
`m > 16 sqrt(K) E` and keep both medians above the special near-empty
normalization branch. The resulting stacked amplitude error is bounded by
`0.24` with rounding allowance. Each energy word is the squared norm of
its clipped tone vector. The three-bin energy branch uses weighted tones
whose weights sum to one. Each coherent rung projects onto disjoint,
exposure-normalized groups, a nonexpansive operation. In both cases the
triangle inequality gives the power bound `(sqrt(M) + rho)^2` from the
observed maximum power `M` and amplitude radius `rho`. The implementation
adds arithmetic allowance, checks the support upper bound over every rung,
and requires nonconstant coherent word powers before treating the block
as a valid negative observation.

This certificate covers only the energy and independent coherent branches
in the stated geometry. It accepts a quiet observation only when both
admission cutoffs are out of reach. It runs the reference projection and
all configured scores for ambiguous or positive observations. The
relative-contrast bound above remains a candidate for reducing exact
replays when the support term alone is inconclusive. Helper, affine,
covariance and fine-phase geometries use exact routes. Keep clean,
near-cutoff, strong off-band blocker, impulse and fresh-noise checks. A
single fresh quiet capture may require exact replay and still give the
correct decision. The hardware regression gives separate scope to quiet
certificate execution and near-cutoff parity.

Blackwell profiling of the mixed CUDA regression found about 414 μs in
the bounded prefix/packing and reconstruction kernels and 76 μs in the
integer matrix kernels. These are aggregate device times for the tested
regression. They exclude host work and do not measure utilization. Uchino
et al. similarly identify splitting and FP64 reconstruction as material
costs in integer-slice GEMM on consumer GPUs. The production evidence
supports measuring those costs before pursuing faster matrix instructions
alone. [Uchino et al., integer-slice performance](https://doi.org/10.1177/10943420241313064)

Li, Cheng and Lin's tcFFT transforms mixed arithmetic through a radix FFT
and reports gains for some GPU-resident V100 and A100 batches. Wu et al.'s
TurboFFT study attributes gains on A100 and T4 to kernel fusion and memory
traffic. Matrix's bounded INT8 DFT has a different workload. Its complete
route includes compensated prefix reconstruction, selected-bin normalization
and exact fallback for ambiguous decisions. The literature supports reducing
round trips around a contraction and comparing those costs with cuFFT on
the actual receiver. It does not establish a production threshold for
replacing cuFFT. [Li et al., tcFFT](https://arxiv.org/abs/2104.11471) ·
[Wu et al., TurboFFT](https://arxiv.org/abs/2405.02520)

## When overlap helps

Recent CUDA transfer experiments reach both positive and negative results
from deeper pipelines. Li et al. report gains with predictable transfers
on some workloads and losses when added pipeline stages or shared-memory
pressure dominate. Their workloads and memory mechanisms differ from the
Matrix scoring queue. The applicable lesson is to charge host preparation,
device completion and exact host confirmation in measured service, including
active captures where candidate refinement can be more expensive.
[Li et al., 2025 manuscript](https://sysml.ece.utexas.edu/publications/prints/taco2025_li.pdf)

For one ready group, let `T_CPU` and `T_GPU` be the elapsed costs for their
assigned slices. Mixed-route service is bounded by the slower slice plus
dispatch and host merge costs. Measure the host-to-device preparation, queue
and fence wait, compact readback, and exact host refinement together. The
measured mixed-route cost can be worse than both single-device routes when
they contend for shared memory bandwidth or either slice is too small to hide
fixed costs. A dense candidate mask, such as a saturated plateau, also moves
more exact work to the CPU. These are reasons to time actual assignments per
search shape and revisit the choice as costs change.

Bleuse et al. compare earliest-finish placement with locality-aware
grouping on a CPU plus multiple GPUs. Wang et al. also use the state of
ready queues to adapt task priority. Their results encourage measuring
whole-work completion and preparing the oldest ready dependency while a
device is occupied. Their task graphs and transfer patterns differ from
Matrix. A CPU or GPU can reduce makespan through a parallel portion even
when it would be slower executing the whole task alone. Shared memory
traffic and the cost of duplicating a resident map limit that benefit.
[Bleuse et al., affinity-based dataflow scheduling](https://arxiv.org/abs/1402.6601) ·
[Wang et al., INSPIRIT](https://arxiv.org/abs/2404.03226)

With two tones per hop, removing the keyed carrier phase still leaves a
different channel phasor on each hop. Summing all tones as one complex
sequence could cancel a valid word when the channel phases alternate. The
coarse scorers accumulate `|z1 + z2|² / 2` within each hop and add powers
across hops. A final unpaired tone contributes its own squared magnitude.
This is the same unknown-phase distinction discussed for frequency-hopped
BPSK by Block. That paper's modulation model and capacity bounds do not
give Matrix's thresholds or sensitivity. [Block, *Capacity bounds in
frequency-hopped binary phase shift keying*](https://www.ll.mit.edu/r-d/publications/capacity-bounds-frequency-hopped-bpsk)

On the first full RTX PRO 6000 Blackwell Server Edition prototype, repeated
device and pipeline construction took 0.226–0.233 s and destruction took
0.075–0.076 s. The first creation and destruction in a fresh process took
0.400 s combined. This companion probe linked the native detector objects
and timed the real Vulkan session factory and destructor. That cost outweighed
the faster keyed search in short complete captures. The current route starts
initialization in the background for automatic receives and reuses one
exclusive prepared session across jobs. Cold service and warm assignment
service require separate measurements. The first cached build's Blackwell
receiver decisions agreed through the last receipt, then the driver crashed
in Vulkan buffer destruction during process exit. The cache now releases its
resources after receiver jobs join and before platform driver finalizers run.
Both required-device checks include clean executable exit in qualification.

In their 2025 author manuscript, Li et al. compared pinned memory, unified virtual
memory and asynchronous internal GPU copies on four CUDA platforms. Overlap
helped many workloads, while their irregular k-nearest-neighbor case included
a 20% slowdown with asynchronous copies. The mechanisms and workload differ
from Vulkan FSK. Their result motivates a local round-trip comparison and
explicit accounting for memory movement under overlap. [Li et al., *Performance Implications of Pipelining the Data Transfer in CPU-GPU Heterogeneous Systems*](https://doi.org/10.1145/3746231) · [Author manuscript](https://lca.ece.utexas.edu/pubs/Li_TACO_2025_UVM.pdf)

The earlier Matrix Blackwell probes used resident synthetic transform inputs
and prepared evidence as their output. They found that cuFFT was faster
for a 4,096-row batch, while a matrix DFT led at 32,768 rows with nearly all
its lead lost during concurrent direct scoring. Those comparisons used
different apertures and candidate geometry. The current blind receiver also
needs column medians, capped energies and host decisions. A transform route
therefore needs a matched test through normalization and keyed scoring before
it can qualify as an automatic option. [Synthetic transform and contention results](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#reference-strategy-timings) · [Earlier assignment evidence](fsk-reconciliation.md#assigning-work-across-cpu-and-gpu)

## Claimed rounds instead of planned splits

The earlier coarse scheduler timed whole assignments per work shape and
route. It compared whole-tile routes such as CPU energy with Vulkan coherent,
Vulkan energy with CPU coherent and sequential Vulkan scoring. Adapters
were ranked in solo and pooled epochs. Disjoint splits were planned before
the work from averaged times. On 9 December 2026 that scheduler lost to its own CPU
route on the Ryzen 5 PRO 5650U with its integrated Radeon: Automatic took
3.9–4.0 s against 2.2–2.3 s for the CPU on a 139,776-hypothesis quiet search.
On a full RTX PRO 6000 Blackwell with a 23.8-CPU allocation it matched the
CPU (1.31 s against 1.32 s), so the GPU returned nothing. With two logical
CPUs it took 4.4 s where forced Vulkan took 3.2 s. Three causes stood out.
A route comparison costs a whole tile on a route that may be poor. A share
planned from averages holds work that an idle processor could have taken.
The CPU kernels also repeated their per-tone gathers for every timing shift.

The [literature review](Fable-5.2/reviews/assignment-rebalancing-literature.md)
gathers the scheduling results behind the replacement, with each source's
reading status. Its closed form for divisible work with a fixed and a
per-unit cost gives the equal-finish share and the exclusion rule. A
[small calculation](Fable-5.2/reviews/assignment-equal-finish-check.py)
checks that form against a grid search and reproduces two examples. In one
of them a split in proportion to solo speeds finishes 54% late, because it
ignores a fixed cost that should have left the device out. Qilin fits the
same two-line model for a CPU and a GPU. [Luk, Hong, Kim 2009](https://doi.org/10.1145/1669112.1669121)

The receiver now shares each scoring round by claims, as the
[guide](../../docs/matrix-modem.md#coarse-scoring-rounds) describes. The
points below record where it follows the sources and where it departs.

- **Nothing is committed.** Divisible-load theory plans every share from
  known costs. Here the equal-finish form only sizes a device's next tile.
  Host lanes take units from the other end of the same queue, so an error in
  a cost model moves the meeting point and loses no work. This is the
  divisible form of letting a freed processor take unstarted work, for which
  Bender and Rabin bound the makespan under changing speeds.
  [Bender, Rabin 2002](https://doi.org/10.1007/s00224-002-1055-5) A tile in
  flight is never taken back or duplicated.
- **Comparative advantage orders the jobs.** A device takes first the job
  where its ratio to a host lane is largest, and host lanes take the jobs in
  the opposite order. HeteroPrio orders tasks between GPUs and CPUs by
  acceleration factor in the same way, and its guarantees are surveyed for
  two resource types. [Beaumont, Eyraud-Dubois, Kumar 2017](https://doi.org/10.1109/IPDPS.2017.71) ·
  [Beaumont et al. 2020 survey](https://doi.org/10.1145/3387110) Those
  results concern indivisible tasks; the receiver's units are small enough
  to treat the jobs as divisible.
- **Exploration never ends and history fades.** A stationary bandit analysis
  would let exploration decay. Costs here drift with temperature, other
  processes and the work shape, and one possible change already rules that
  out. [Garivier, Moulines 2011](https://doi.org/10.1007/978-3-642-24412-4_16) ·
  [Besbes, Gur, Zeevi 2014](https://arxiv.org/abs/1405.3316) The receiver
  discounts tile history by 0.9 per tile, replaces it after three surprising
  tiles, and caps the measurement interval at 64 rounds and the host-only
  baseline interval at 128. These constants are heuristics. The review's
  confidence index scaled by observed deviation is not implemented. It
  merits reconsideration if the fixed intervals prove too slow after a change
  or too costly on a steady host.
- **Setup stays out of the tile model.** A device's first session, which
  creates buffers and pipelines, is set aside. Every session's first tile is
  kept out of the tile fit, and what it took beyond a later tile of its size
  is the session's overhead. Machine-activation scheduling treats cold
  creation the same way. [Khuller, Li, Saha 2010](https://doi.org/10.1137/1.9781611973075.110)
- **Interference is measured, not modelled.** Solo timings overstate
  concurrent service on shared memory, and of 42 programs on integrated
  CPU/GPU chips only 8 gained from co-running. [Zhang et al. 2017](https://doi.org/10.1109/TPDS.2016.2586074)
  The round compares its own duration with a host-only round of the same
  shape, which also covers power limits and the coordinating lane's own CPU
  time. It does not predict interference before trying a device.

Three defects found during this work shaped the measuring rules. Each was a
plausible estimator that trapped a good device, and each has a regression
test.

1. **A session's first tile fitted as its own model.** Measuring sessions used
   4-unit tiles, each carrying about 4.7 ms of session overhead on the
   Blackwell. With no size variation the fit was proportional, so it reported
   374 to 904 µs per unit and no fixed cost. The true marginal cost was near
   10 µs. The energy job on that device was excluded, later measurements
   repeated the same 4-unit tile, and the interval doubled to 64 rounds. One
   two-CPU hopping run took 14.2 s where its neighbours took 10.4 s, with 9%
   GPU utilization. The overhead is now a separate term, and a measuring
   session times tiles of 4 and 16 units after its first.
2. **A proportional fallback for flat timings.** When time does not grow with
   tile size, least squares with both costs non-negative puts all of it in
   the dispatch cost. The earlier fallback charged it to every unit, which
   keeps a device with a costly dispatch and cheap units at small, unprofitable
   tiles.
3. **A mean for the session overhead.** A stalled or throttled host lengthens
   one sample, and nothing shortens one. On a container with a CPU quota such
   stalls recur. The estimate is therefore the smallest of the last three
   sessions, and a single long sample must be confirmed once before the
   measurement budget applies.

Eleven more were found on two RTX PRO 6000 Blackwell devices in the first
nine sessions of 9 and 10 December 2026, in the runs the guide reports under
[coarse scoring rounds on Blackwell](../../docs/matrix-modem.md#coarse-scoring-rounds-on-blackwell).
Each has a regression test. Defects 8 to 10 concern a host with a processor
time quota, and the pods were the only such host tested. Defects 12 and 13
concern the host's part of a device session.

4. **A fixed split of every share.** A device took 0.8 of its equal-finish
   share and decided the rest afterwards, whatever its record. That costs a
   second dispatch in every session. The split wins only when
   0.8·λ·t·(ρ_h/ρ_d) exceeds one dispatch f, for lateness fraction λ, tile
   time t and host and device rates ρ_h and ρ_d. The receiver now measures λ
   for each device and kind, on first tiles as well, and splits only then.
   On the Blackwell a session's tiles were bounded by tile capacity at two
   to five, and the rule changed wall time by under 3% either way. Its
   benefit is for a device with a costly dispatch, which now pays one.
5. **A mean of speed ratios.** Shared rounds were judged by an exponential
   mean of host-only time over round time. After nine rounds at a ratio of 5,
   one round that took a hundred times as long left the mean at 3.5. Five
   such rounds in a row were needed before the device was left out. The mean
   is now harmonic, which averages the round times themselves.
   [Smith 1988](https://doi.org/10.1145/63039.63043) The interval between
   trials also escalates as the guide describes.
6. **Trials judged against round noise.** The standing-aside comparison
   ended a trial at the first round 3% below the held median. Single rounds
   differ by a tenth, so trials ended early and no share was adopted for two
   adapters with two processors: 9.41 s where every unit forced to the
   devices took 5.89 s. The tolerance is now 20%, and the share starts where
   the running lanes fit the processors.
7. **Another device's relief taken from the job it was in.** A device in
   session was counted as the host lanes its rate replaces on its present
   job. With two adapters both begin on the coherent job, where each replaced
   about 125 lanes. The first to finish then weighed the energy jobs against
   125 lanes, although the other device scores energy units only about 7.5
   times faster than a lane. It expected the round to end within 0.9 ms,
   less than a session's uploads of 1.1 to 2.3 ms, and stopped coordinating.
   The other device scored both energy jobs alone. In each round one device
   worked for about 19 ms and the other for 4 ms. Rounds had a median of
   20.7 ms where the forced device route had 13.9 ms. Relief is now the work
   that remains, in host lane time, over the time the other device needs for
   the rest of its job and the jobs it has not opened. That is the
   work-weighted harmonic mean of its advantages. The median round became
   14.4 ms and the two-processor hopping capture went from 8.93 s to 7.67 s.
   Work that no device in session will reach is bounded by the host lanes
   alone. Of jobs with equal gain a device opens one no other device is in.
8. **A pause blamed on a device.** The container had a quota of 27.2
   processors per 100 ms on 128 logical processors. Fifty-four lanes spend
   that in about half a period. Each processor's run queue is then stopped
   as its slice runs out, until the period ends.
   [Turner, Rao, Rao 2010](https://www.kernel.org/doc/ols/2010/ols2010-pages-245-254.pdf)
   Rounds of 45 to 60 ms stood among rounds of 12 to 17 ms, every third or
   fourth one when the host scored everything. One such round in a shared
   stretch put the time-averaged gain below one, and the device's coherent
   work stopped for eight rounds and then longer. In one hopping capture the
   host scored the coherent job alone in 121 of 158 rounds after the device
   had joined: 6.22 s against 3.9 to 4.2 s for the other seeds. A first
   remedy counted host units that took over four times their usual time. It
   missed pauses that fell on audits and waits, and on a small round it
   could take lanes that share a processor for a pause. The second remedy
   took silence among all host lanes for a pause, with every lane marking
   each unit, audit and half-millisecond wait. A longer average (0.9
   instead of 0.7 of the earlier rounds) was also tried and withdrawn. It
   kept sharing with a stand-in device whose stalls outweighed its gain,
   which the regression test for defect 5 rejects.
9. **Waiting lanes spoke through a pause.** A quota stops a run queue that
   spends processor time. A lane in a half-millisecond wait spends almost
   none, finds a processor that still has a slice and keeps marking. With
   the second remedy of defect 8, a pause therefore went unseen whenever
   some lane waited: in a round's tail, among lanes standing aside, and
   while host lanes waited for a device tile. On the 27.2-processor quota
   the pause was measured in 321 of 381 long host-only rounds and in 117 of
   194 long shared rounds. Long means over 2.5 times the median of its
   kind. One of nine hopping captures on that quota took 6.62 s where the
   others took 3.69 to 4.06 s. Its first judged shared round took 51 ms
   with no pause measured, and the host then scored the coherent job alone
   in 141 of the 157 rounds that followed. A lane that waits now says
   nothing while another lane scores. Where the kernel counts quota stops,
   a round during which the count moved judges no device, as the guide
   describes. That also covers a stop that fell where only a coordinating
   lane was at work, which no host lane can show. In 48 runs with these
   rules a pause was measured in 379 of 415 long shared rounds, and the
   kernel count had moved in 391 of them. The slowest hopping run of twelve
   took 3.42 s with one adapter, against 4.84 s for the rules before.
10. **Good trials lengthened the wait.** While the average was below one,
    every trial doubled the interval to the next, including a trial that
    itself ran far faster than the host. After the 51 ms round of defect 9
    the trials at rounds 41 and 58 took 6.8 and 6.7 ms against 17 ms for the
    host alone. They raised the average from 0.31 to 0.55 and 0.90, and the
    interval from 8 to 16 and 32 rounds. A stall of 34 ms was repaid by
    three good rounds and cost over fifty. Only a trial that itself loses
    now doubles the interval. A device that stalls again and again still
    meets longer intervals: a stall soon after it resumed doubles them.
11. **Setup starved while the host scored alone.** Automatic scores on the
    host while Vulkan setup runs on its own thread. With twice as many
    lanes as processors that thread got about half a processor. On eight
    processors the first 9 to 11 rounds of a hopping capture were host-only
    at 90 ms each, about 1.0 s, where a shared round took 11 to 13 ms. On
    two processors the first rounds took 0.36 to 0.42 s each. The scoring
    lanes now leave setup one processor for a bounded time. In paired runs
    of one session that was 2% to 34% faster in all 24 pairs with 2 or 8
    processors, and most with two adapters, whose setup takes twice as
    long. The count of processors honours a quota as well as the affinity.
    Lanes beyond a quota would spend it and stop the setup thread with
    them. On the 27.2-processor quota that was faster in 13 of 16 pairs,
    by medians of 1% to 16% over four seeds each. The bound is two seconds
    per requested adapter, so a setup that never settles costs the host one
    processor for that long, once. Rounds scored with fewer lanes measure a
    shorter lane time for a unit, because lanes that outnumber the
    processors take turns. The host-only baseline is therefore kept as
    processor time. A stand-in device worth 1.6 times the host was
    otherwise judged at 0.7 to 0.9 and left out.
12. **Exact rescoring ran while the device waited.** A Vulkan energy tile
    returns a summary for each hypothesis, and the coordinating lane then
    resolves the winning word in the host's addition order. It did that
    before it claimed the next tile. The sixth session timed the parts of a
    session with counters that only that build had. A device session filled
    64% to 98% of a round, so the devices were not waiting for work. Within
    energy sessions the device ran for 49% to 66% of the time and the host
    rescored for 25% to 40% while the device stood idle. Submission and
    wait latency took 2% to 5%, uploads at most 5%, and claims almost
    nothing. Coherent sessions have no rescoring, and the device ran for
    68% to 96% of them. The lane now reads a tile back, checks its
    summaries, submits the next tile and rescores the first while the
    device runs. The Vulkan runner's `run` is split into `submit` and
    `finish` for this and remains their sequence for every other caller. A
    round counts a range as scored one claim later, or when its session
    ends well, and a failed session returns its last two ranges. With all
    work forced onto the devices, an energy session then took 0.52 to
    0.58 µs for a hypothesis against 0.68 to 0.70 µs, where the device
    alone needs 0.38 to 0.41 µs, and the rounds of a hopping capture took
    0.81 to 0.87 of their earlier time. The host's rescoring itself took
    about 30% longer once it overlapped the device (1.32 to 1.39 s against
    1.01 to 1.06 s in those runs). That was not explained.
13. **A session's ending was sized as free.** The tile model is fitted from
    the time between claims. With rescoring moved behind the next claim,
    that time no longer holds the host's work on a tile, and the work on a
    session's last tile overlaps nothing. A device was therefore sized as
    if a unit cost only its device time. It took too much, and the host
    lanes waited for its coordinating lane. On eight processors Automatic
    sessions held 1.3 to 2.7 energy tiles, so little overlapped at all:
    the hopping row with two adapters ran 8% slower than before the change
    (3.69 against 3.42 s, medians of 8 runs), two rows were within 2% and
    one was 4% faster. On two processors, where sessions held three tiles
    or more, three rows of four were 3% to 8% faster. Two changes answer it. The
    round measures the ending: the time from a session's last claim to its
    end, over the units of its last range, as the middle of the last three
    sessions. It adds that to the cost of a unit wherever it sizes a tile,
    ranks a job or decides whether a session repays. The scorer also runs
    each claimed range in equal pieces, so that a single-tile share
    overlaps too. The count of pieces follows from measured costs, as the
    [review](Fable-5.2/reviews/assignment-rebalancing-literature.md#12-addendum-host-work-that-follows-a-devices-work)
    derives. With up to 16 pieces a range ran in about six. The device's
    own time then rose from 0.37 to 0.39 µs for a hypothesis to 0.41 to
    0.43 µs, and forced energy sessions took as long as with whole ranges
    (2.12 to 2.13 s against 2.09 to 2.33 s). The limit is therefore four. With equal
    pieces under that limit, four traced hopping runs had forced energy
    sessions of 1.89 to 2.12 s, and flat rows ran 0% to 5% faster than
    with 16 (medians of 3 against 8 runs). The review also derives piece
    sizes that grow in the ratio of the host's cost to the device's. The
    eighth session ran them against equal pieces over the same seeds.
    Seven of eight Automatic rows were within 1.6%, and equal pieces won 7
    of 8 pairs in the eighth, so the receiver keeps equal pieces.
14. **One stall counted for more than a steady record.** In the eighth
    session one energy tile of 60 units on the second device took 0.246 s
    where its fit expected 0.86 ms (round 47 of a flat capture on eight
    processors with two adapters). The round took 0.252 s where those
    before it took 8.7 ms. Two rules then left the device out. The gain
    weighted the newest round at 0.3, so one round at 0.22 of the host's
    speed took an average of 6.5 to 0.70. The tile fit took the stalled
    tile whole and put a unit at 1,210 µs where it had been 12.3 µs. The
    host scored the next four rounds alone at 56 to 59 ms each, and five
    more rounds ran at 11 to 18 ms while the fit recovered. The stall cost
    about 0.47 s, of which 0.25 s was the stall itself. It was the only
    stalled device tile in 53,268 traced rounds on hosts without a quota
    (297 runs of the fourth to ninth sessions, injected stalls left out),
    so the reaction cost more than any device fault it guarded against.
    The gain is now the host-only round time over the mean time of the
    shared rounds on record, up to 16 of them, and a settled tile fit
    counts a tile past twice its estimate as twice. Two losing rounds in
    a row, or three surprising tiles, still mark a changed device at
    once. The
    [review](Fable-5.2/reviews/assignment-rebalancing-literature.md#13-addendum-one-stall-against-a-steady-record)
    derives both from the cost of a stall against what the record saved.
    The ninth session held the 1,500th energy tile of a run for 250 ms in
    builds with the earlier and the new rules, three seeds for each of
    five rows. On eight processors the earlier rules scored 4 to 7 of the
    next twelve rounds on the host alone in 11 of 12 runs, and those
    twelve rounds took 0.31 to 0.49 s where the twelve before had taken
    0.10 to 0.16 s. With the new rules no round was host-only in 12 of 12
    runs, and the twelve rounds took 0.10 to 0.15 s. Whole runs with the
    stall were 7% to 16% shorter by medians (3.25 against 3.56 s flat and
    4.65 against 5.02 s hopping with one adapter, 2.49 against 2.85 s and
    3.86 against 4.61 s with two). On two processors with two adapters
    neither build left the device out, because the host alone is over ten
    times slower there and one stall leaves the earlier average above
    one. Without a stall the two builds were level: 12 paired rows of 5 to
    8 seeds differed by −3.7% to +4.4% in their medians with no consistent
    sign, and the new rules won 37 of 79 pairs. The record's length of 16
    is a judgement and was not tuned. Defects 5 and 10 describe the rules
    this one replaces and keeps: the harmonic mean is now a mean of round
    times over the record, and a trial that itself loses still doubles
    the interval.

Eight more were found in the ninth to twelfth sessions on 9 and 10 December
2026. Defects 15 and 16 concern the quota host again. Defects 18 to 20 are
dispatch costs that grow with the number of lanes. They appeared on a host
with 384 logical processors under a quota of 81.6, where the default is 162
lanes, and they are why fewer lanes ran faster there. Defects 21 and 22
were found in traces and by the tests written for them. Each has a
regression test.

15. **A share judged only by the rounds a quota let through.** The
    standing-aside comparison used each round's gain, and the gain leaves
    out a round that a quota stopped (defect 8). Fewer running lanes spend
    a quota more slowly, so what a larger share saves is fewer stops, and
    the comparison could not see it. A stop inside a trial also ended the
    trial. On the 27.2-processor quota with one adapter and hopping, the
    tenth session's traced runs that ended with lanes aside summed their
    rounds to 1.84 to 1.99 s, and those without to 2.31 to 2.43 s. Where a
    stop has fallen in a shared round lately, shares are now compared by
    whole rounds, stops included, in a bracket of 16 rounds at the held
    share, 32 at the other and 16 at the held share again. The
    [review](Fable-5.2/reviews/assignment-rebalancing-literature.md#14-addendum-a-share-judged-by-the-rounds-a-quota-stops)
    gives the reasons for the bracket and its length. A first variant of
    the ninth session compared against a record that included device
    start-up; it took 2.96 s on that row against 3.14 and 3.30 s for the
    two builds before it. The tenth session measured the bracketed
    comparison against the build before it ("overlapped") and the fifth
    session's final build ("earlier"), seeds alternating in one session.
    Medians in seconds for the 120 s capture, with ranges and runs:

    | Quota host | Earlier | Overlapped | Bracketed |
    | --- | ---: | ---: | ---: |
    | One adapter, flat | 2.51 (2.30 to 2.77), 10 | 2.54 (2.49 to 2.65), 10 | 2.51 (2.40 to 2.74), 10 |
    | One adapter, hopping | 3.12 (2.71 to 3.50), 10 | 3.11 (2.68 to 3.32), 10 | 2.97 (2.74 to 3.30), 10 |
    | Two adapters, flat | 2.17 (2.03 to 2.35), 10 | 2.09 (1.98 to 2.54), 22 | 2.12 (1.98 to 2.46), 22 |
    | Two adapters, hopping | 2.54 (2.44 to 2.75), 10 | 2.61 (2.42 to 2.94), 22 | 2.67 (2.53 to 2.89), 22 |

    The one-adapter hopping row was 5% shorter and won 7 of 10 pairs
    against either build. The two-adapter rows were 1.5% and 2.4% longer
    than the overlapped build and won 9 and 7 of 22 pairs, which this
    sample does not separate from no difference. On hosts without a quota
    the traced runs showed no whole-round comparison and no stops, and
    nine rows of two or three seeds matched the overlapped build once the
    projection stage's trial was taken out (for example 6.14 against
    6.12 s on two processors hopping, 3.83 against 3.80 s on eight). With
    an energy tile held for 250 ms, 4 of 4 runs had no host-only round
    afterwards.
16. **One slow round ended a long comparison.** The bracketed comparison
    at first kept the four-round rule that ends a trial at its first
    judged round 20% below the held median. Of 232 whole-round comparisons
    in the tenth session's traced quota runs, 129 ended that way, 94 of
    them within their first 8 rounds. 46 adopted the other share, 42 ran
    their length without adopting it, 8 were given up at half and 7 were
    cut by the end of the run. One trial of 25 rounds at 7.7 ms, against
    10.0 ms before it, was ended by a single round of 10.4 ms that held
    nine audits, and that run finished with no lane aside. A round that
    slow is ordinary. At a steady share, a judged round fell below 0.8 of
    the median of the four before it in 4.3% of rounds with one adapter
    flat (83 of 1,930), 2.7% hopping (60 of 2,197), 1.1% with two adapters
    flat (113 of 10,494) and 4.5% hopping (270 of 6,045). A comparison of
    32 rounds therefore meets one with a probability of 30% to 77%. Two
    such rounds in a row occurred in 0.10%, 0.09%, 0.04% and 0.45% of
    rounds, which is 1% to 13% over 32 rounds. A whole-round comparison is
    now ended by two poor judged rounds in a row, by a share that is 20%
    behind the rounds before it at a quarter of its length, and by one
    that is 5% behind at half. A single poor round still ends the
    four-round comparison, where four rounds are all there is. Removing
    the single-round rule without the two-in-a-row rule was tried first
    and failed a stand-in test: a share 38% slower in every round (60.7
    against 43.9 ms) passed the quarter check at 0.815 and ran on, and the
    device was then blamed for pauses that fewer running lanes no longer
    showed. The review's
    [addendum on stopping rules](Fable-5.2/reviews/assignment-rebalancing-literature.md#15-addendum-stopping-a-comparison-early)
    places both rules. These rules were not measured on a quota host after
    the change, because the later sessions ran on a host whose devices
    hardly score beside its processors. They have the stand-in tests only.
17. **A record of one tile size.** In 3 of 70 traced two-adapter flat runs
    of the tenth session the second device ended on energy work alone. Its
    late rounds took 7.0 to 7.5 ms where the other runs took 5.3 ms, and
    the runs 2.45 to 2.51 s against about 2.07 s. The device's first
    coherent measuring session had been cut by the round's end after one
    timed tile of 4 units. A record of one size cannot separate the
    dispatch cost from the cost of a unit, so the fit put all of it on the
    unit: 166 to 171 µs where the device needs about 560 µs for a dispatch
    and 11 µs for a unit. Sized by that record, every later timed tile
    stayed at the 4-unit floor and confirmed it, up to a weight of 8.8.
    The job's rank fell below energy work (5.9 against 13.5 host units per
    device unit time), the device opened energy first, and by round 150 it
    took no coherent tile at all while the host scored 170 to 190 coherent
    units a round. A probe would have repeated the same tile. A record
    that has never held two sizes, and whose typical tile is below 16
    units, now decides nothing. The device is measured again, and its
    first timed tile is at least 16 units and at least four times the
    typical one, so the worst case is four times a tile already seen. A
    record that has separated the two costs keeps its dispatch cost when
    later tiles are of one size again, and those move the unit cost. A
    device whose share is rightly a few units would otherwise fall back
    to the proportional fit and be measured again without end. This is
    the closed-loop identifiability problem that the review's
    [addendum on records that confirm themselves](Fable-5.2/reviews/assignment-rebalancing-literature.md#16-addendum-a-record-that-confirms-itself)
    describes. The state did not recur in the later sessions, which is
    weak evidence: their host gave the second device little work.
18. **Every parallel section woke its lanes through one mutex.** The
    worker pool behind projection and every round started a section with
    `notify_all` on one condition. Each woken lane returns through the
    same mutex, one after another, and took it again to leave, so the
    start of every section grew with the number of lanes. On the
    384-processor host CPU-only hopping took 11.35 s with 8 lanes, 6.21 s
    with 16, 5.48 s with 28, 5.59 s with 54, 6.73 s with 108, 8.39 s with
    the default 162 and 20.66 s with 324. Projection alone grew from 0.86
    to 10.28 s between 16 and 324 lanes. Each lane now waits at a place of
    its own, and a section's wake-up spreads as a tree with a fan-out of
    four that stops where every job is already claimed. With that change
    alone, on two seeds: CPU only hopping 3.51 and 4.21 s against 8.03 and
    6.77 s, CPU only flat 3.93 and 4.08 s against 7.64 and 8.61 s,
    Automatic with CPU projection and two adapters hopping 3.98 and 3.98 s
    against 7.61 and 7.83 s, Automatic with two adapters flat 3.74 and
    4.43 s against 8.94 and 7.84 s. Projection fell from 4.0 to 4.6 s to
    0.64 to 0.85 s. With 324 lanes CPU only took 8.50 s, and with 54
    lanes 4.00 s. The default of twice the hardware threads was not
    lowered. That fewer lanes ran faster was this defect and the two that
    follow.
19. **A fixed interval between trials of a losing route.** The projection
    chooser tried every route that was not the best again after 24
    visits, whatever it had cost. On the 384-processor host a run of 190
    projection assignments held 8 Vulkan trials at 0.82 s each, 8 CUDA FFT
    trials (1.24 s together) and 8 bounded-matrix trials (0.91 s), where
    the processor route took 23 ms for an assignment at the time. Automatic
    took 16 to 17 s against 7.3 s for CPU only. A repeat now waits until
    what it costs beyond the best route is 2% of the best route's time
    over the visits in between: `ceil((route / best − 1) / 0.02)` visits,
    and never fewer than 24. A route's second measurement replaces a
    longer first one, which may have held its setup. On three seeds
    Automatic with two adapters hopping took 6.88, 8.20 and 7.72 s against
    9.64, 6.77 and 9.01 s, and with one adapter 7.40, 6.72 and 5.66 s
    against 8.32, 9.01 and 8.36 s. Vulkan trials fell from 5 or 6 a run
    (1.68 to 3.76 s) to 3 (0.99 to 2.11 s), and CUDA FFT trials from 7 to
    2 or 3. Two kinds of trial were left. A route's second trial still came
    24 visits after its first, and every new shape of ready work tried
    every route at once. A trace of the chooser in the twelfth session
    showed what they cost on that host, where the processor route took
    4.2 ms for an assignment: a first CUDA FFT trial of 0.65 to 1.00 s
    with repeats of 13 to 27 ms, a first Vulkan trial of 0.87 to 0.95 s,
    a second of 0.69 to 0.74 s, and a first Vulkan trial of 0.49 to 0.51 s
    in the shape of the capture's last group, which is visited twice. A
    route's second trial now waits until the best route has taken as long
    as the first trial did. In a new shape, a route's time in another
    shape of the same kind of work says what its first trial would cost
    at least, in proportion where the new shape has fewer rows. Where that
    is above the best route measured in the new shape, the trial waits: as
    a repeat trial where the other time is settled, and as a second trial
    where it is a single measurement. Over 8 seeds a build, alternating,
    hopping runs on the whole host took 4.39 s (4.01 to 4.80) against
    5.34 s (4.38 to 5.70) with two adapters and 4.49 s (3.89 to 5.06)
    against 5.17 s (4.64 to 5.67) with one, shorter in 16 of 16 pairs,
    with 1.2 to 1.5 Vulkan trials a run where there had been 3. On 27 of
    its processors the builds were level, 3.39 against 3.32 s and 3 of 8
    pairs, because the Vulkan trial seldom came due within a run there.
    The flat capture makes no device trial in either build and read 3.04
    against 2.89 s, 2 of 8 pairs, which is that host's spread between
    runs. The review's
    [addendum on what a trial may cost](Fable-5.2/reviews/assignment-rebalancing-literature.md#17-addendum-what-a-trial-may-cost)
    derives the three rules.
20. **Idle lanes waited out every round together.** A host lane with
    nothing to take waited on one condition of the round, woke every
    500 µs to look, and was woken with all the others at every claim, at
    every session's end and at the round's end. On the 384-processor host
    with all scoring forced onto the two devices, the coordinating lanes
    spent 4.16 s of a run inside their claims, 1.45 ms for each, and a
    round took 42 ms. Three changes followed. A lane with nothing left to
    take now leaves its round, and stays only while a coordinating lane
    could still bring it an audit or a returned range. One lane stays
    while a device works, as the heartbeat of defect 9. That change alone,
    on two seeds: CPU only hopping 3.23 and 3.19 s against 4.44 and
    3.55 s, CPU only flat 3.03 and 2.98 s against 3.84 and 4.14 s,
    Automatic with two adapters flat 3.22 and 3.42 s against 4.27 and
    4.53 s, hopping 5.93 and 4.87 s against 6.45 and 7.24 s, and the
    forced device route with CPU projection 4.94 and 5.47 s against 8.48
    and 9.59 s. The claims then took 0.09 to 0.10 s of a run. Second, the lanes
    that do wait have a place each, as in the pool, and are woken by the
    same tree. Third, only the heartbeat lane and a coordinating lane that
    has turned to host work still wake every 500 µs. The others sleep
    until woken, with 20 ms as the bound on a missing wake-up, and an
    audit wakes one lane where it woke all. Defect 21 reports the
    twelfth session, which measured the last two together with it.
21. **The tail of a job sized as divisible work.** A device's
    equal-finish share divides the host's remaining work among its lanes.
    In round 150 of a traced two-adapter flat run of the tenth session
    (147 host lanes at work), both devices returned from tiles of 195
    coherent units at 3.2 to 3.3 ms and declined the last 27 units,
    because the host was expected to need 27 unit times over 147 lanes,
    0.18 ms. A unit cannot end sooner than one unit time, 0.96 ms there.
    Host lanes went on beginning coherent units as they finished energy
    work, 88 in all, and the round ended at 6.2 ms. A device needed about
    0.86 ms for a tile of 27 units, so about 4.4 ms was possible. A device
    now also takes every unit that it would finish within one host-unit
    time. A host lane does not begin a unit of a job that a device in
    session on it is expected to finish, with everything else left in the
    job, sooner than the lane would finish that unit. The
    [review](Fable-5.2/reviews/assignment-rebalancing-literature.md#18-addendum-the-last-units-of-a-job)
    has the rule and its regret bound: waiting on a late device costs at
    most the device's time for what is left, and the lane waits only where
    the expected saving is at least that. The twelfth session measured
    this change together with the waiting places of defect 20 and with
    defect 22, against the eleventh session's final build, seeds
    alternating. It ran on the 384-processor host, whose devices score
    little beside 162 lanes, and on 27 of its processors with the default
    54 lanes, where the devices take the coherent job. Medians in seconds
    for the 120 s capture, with ranges, 6 seeds a build on 27 processors
    and 4 on the whole host:

    | Host, capture | Before | With the three changes |
    | --- | ---: | ---: |
    | 27 processors, flat, two adapters | 3.47 (3.32 to 3.50) | 2.86 (2.84 to 2.93) |
    | 27 processors, hopping, two adapters | 4.46 (3.72 to 5.08) | 3.39 (3.28 to 4.71) |
    | 27 processors, flat, one adapter | 3.37 (3.24 to 3.54) | 3.24 (3.18 to 3.28) |
    | 27 processors, hopping, one adapter | 5.00 (4.45 to 5.19) | 4.81 (4.37 to 4.94) |
    | Whole host, flat, two adapters | 3.01 (2.65 to 3.12) | 3.09 (2.97 to 3.12) |
    | Whole host, hopping, two adapters | 5.79 (4.87 to 6.21) | 5.24 (4.85 to 5.61) |
    | Whole host, flat, one adapter | 3.02 (2.76 to 3.29) | 3.04 (2.95 to 3.12) |
    | Whole host, hopping, one adapter | 4.83 (4.40 to 5.94) | 5.61 (5.37 to 5.71) |

    The hopping rows hold the projection stage's trials of defect 19,
    which vary by a second between runs. With projection taken out, the
    hopping medians were 2.89 against 2.46 s and 2.99 against 2.83 s on
    27 processors, and 2.22 against 2.15 s and 2.14 against 2.17 s on the
    whole host. On 27 processors with two adapters the traced rounds had a
    median of 12.3 ms before and 8.6 ms after flat, and 10.7 and 11.6 ms
    before against 8.7 and 8.4 ms after hopping. In the flat pair a
    coherent session took 1.98 tiles before and 1.60 after, the devices'
    measured lateness late in the run was 0.29 to 0.46 before and 0.05 to
    0.12 after, and the standing-aside share stayed at 26 of 54 lanes
    where it had moved to 20 and then 7. The three changes were not
    separated. On the whole host the two builds are
    level, as they are in single runs of the other rows: CPU only 2.87
    against 2.86 s hopping and 3.06 against 2.85 s flat (2 seeds), the
    forced device route 4.65 against 4.76 s, eight processors with two
    adapters 3.66 against 3.51 s flat, and two processors 4.27 against
    4.25 s. The forced route's traced rounds had a median of 19.0 ms
    before and 14.8 ms after, in one run each. With the fortieth energy
    tile held for 250 ms the runs took 4.80 and 4.43 s and passed.
22. **Surprises in both directions replaced a record.** Three surprising
    tiles in succession replace a device's tile record (defect 14). A
    stand-in test of the host-side rule of defect 21 failed two or three
    runs in six, and its trace showed why. A stalled tile took 7.5 ms
    against an estimate of 0.74 ms. The next tile spanned a quota stop
    while every host lane was waiting for it: 47 units in 29.9 ms. The
    estimate, now inflated, then made an ordinary tile of 7 units look
    quick, 0.43 against 0.87 ms. Those were three surprises. The record
    was replaced by that one small tile, which is the unresolved record of
    defect 17, so the next session measured and the round was no shared
    one. A running comparison of shares then ended, and its trial share
    was given up although its rounds took 16 to 17 ms against 39 to 43 ms.
    Three surprises now have to be in the same direction to mark a changed
    device. A device that has turned slower or faster surprises one way.
    The stop is handled at its source as well. A quota stop that falls
    while only a coordinating lane is at work is not shown by any host
    lane, since waiting lanes are not stopped (defect 9), and the
    host-side rule of defect 21 makes that state more common. Where the
    kernel's count of stops has moved while a tile ran past twice its
    estimate, the tile is not timed. Linux adds to `nr_throttled` in the
    period timer (`do_sched_cfs_period_timer` in `kernel/sched/fair.c`,
    `cfs_b->nr_throttled += overrun` in v6.12), which is when the stop
    ends, so the count has moved when such a tile returns. The stand-in
    with a stop inside every fifth tile then kept a 64-unit tile at 1.0 to
    1.1 ms with a lateness of at most 0.06, against 4.8 ms and 0.22
    without the rule. Other systems keep the direction rule only. Neither
    rule was observed at work on a quota host: the twelfth session's
    whole-host runs had 3 to 16 stopped rounds each and devices that
    scored almost nothing.

One test changed with these rules for a reason of its own. The stand-in
for an erratic device stalled every second tile. Since a session is now a
large tile and the last few units, the stall fell on the same tile of
every session, which is a steady cost and no erratic device. The stand-in
now stalls every third tile.

Findings on the standing-aside share:

- With lanes at twice the hardware threads and two processors, host lanes
  scoring energy units starved the coordinating lanes. A coordinating lane
  needs 10 to 15 µs of processor time per unit and a scoring lane 140 to
  190 µs. Device tiles ran 2.4 times slower per unit (33.7 against 15.3 µs)
  and GPU utilization was 17%. Standing aside removes that.
- Starting from the visible affinity and not from the quota was measured
  both ways on the 27.2-processor quota. From the quota, half of the lanes
  stood aside at first: the flat capture took 3.20 to 3.27 s against 2.81 to
  2.90 s, and the hopping capture 3.86 to 3.89 s against 4.12 s. Lanes under
  a quota are not delayed by each other, and a round that bursts inside an
  unused quota ends sooner, so the affinity is the start and measurement
  moves it. This choice merits reconsideration on a host whose quota is
  spent in every period by the receiver alone.
- Worker counts were not changed. Eight lanes ran faster than sixteen on
  eight processors, and 62 to 96 faster than 124 on the 62.25-processor
  quota. Those are single-host observations of a stage that has a device to
  wait for. They do not lower the default of twice the hardware threads.
  On the 384-processor host 54 lanes ran faster than the default 162 by a
  third, and that was defects 18 to 20. After them the default took 2.87
  and 2.86 s for CPU-only hopping in the two last builds, 54 lanes 3.08
  and 2.79 s, 16 lanes 5.75 and 5.86 s, and 324 lanes 4.28 and 4.37 s
  (one run each for the sweep). The quota there is 81.6 processors, so
  324 lanes are four times what can run. What still grows with the lanes
  was not separated.

The remaining known limits are structural. A session runs within one round,
so a device whose session overhead approaches the round's duration cannot
contribute. Larger rounds, or sessions that keep their uploads across rounds,
would be the remedy. A measuring tile is bounded by the round, so a device
whose single dispatch takes over half of a round cannot show its unit cost.
Its probe then repeats at the capped interval without learning more. Both
would appear as a device reported with sessions but few units. The first
was observed in the eleventh and twelfth sessions. On the 384-processor
host the 162 lanes finish a round in 6 to 8 ms, a coherent session's
uploads took 6.4 ms where they took 0.6 to 0.8 ms on the quota host of the
tenth session, and the devices scored 0 to 6 of 508 coherent units a
round. Automatic there ran as CPU only does, within the spread between
runs, and forcing all scoring onto the devices took 4.65 to 4.76 s against
2.86 s. On 27 of the same processors the devices took the whole coherent
job. The second case was not observed.

Further limits and candidates from the Blackwell runs:

- **A hung device holds its lane.** The Vulkan runner waits on a submission
  in 100 ms slices until it succeeds or the device is lost, because the
  pending submission still refers to its buffers. A late tile therefore
  cannot be taken back within a round, and the round ends when that tile
  does. The loss is bounded by the tile and by the gate that follows. Taking
  a tile back needs sessions that outlive rounds, and one owner per unit
  decided before either result is stored, since the device scores in FP32
  and the host exactly. The rent-or-buy bound for waiting is in the
  [review](Fable-5.2/reviews/assignment-rebalancing-literature.md#10-addendum-averaging-round-times-and-tiles-that-run-late).
- **A single-tile session freezes its tile model.** A device that takes its
  share in one tile adds nothing to the fit, which uses tiles after the
  first. The session overhead absorbs the difference, so the estimates stay
  consistent, and lateness is measured on first tiles against the model plus
  overhead. A change in unit cost is then seen as lateness and as overhead
  before it is seen as a unit cost.
- **Host-only rounds are dear on one or two processors.** Setup has a
  processor of its own since defect 11, and the rounds until it settles
  remain host-only. So does the first round of each work shape after
  setup, which measures the baseline. With devices twenty to forty times
  faster than the host, these rounds took 0.65, 0.16 and 0.30 s on two
  processors with two adapters, and 0.97, 0.32 and 0.63 s on one processor,
  where a device round took 13 and 22 ms. A capture of 189 rounds then took
  14% to 23% longer than with all work forced onto the devices on two
  processors with two adapters. On one processor it took 5% longer flat and
  29% to 39% longer hopping. On eight
  processors the same rounds took 0.09 s each and Automatic was ahead. The
  cost is paid once per receiver and work shape. Three candidates were not
  built. A device could join a round in progress when its setup settles,
  which takes sessions that start inside a round. The baseline could come
  from a bounded stretch of host-only scoring at the start of a shared
  round, since it is kept as processor time for a unit. On one processor
  the scoring lanes could wait out the bounded setup time, as they leave a
  processor free elsewhere. The forced device route waits in that way, and
  it scores nothing if setup fails. These merit reconsideration if hosts
  with one or two processors and a fast device become operating targets,
  or if short captures matter there.
- **Quota stops are counted on Linux only.** Other systems leave the
  measured pauses, which miss a stop that falls where no host lane scores.
  The cost of a miss is bounded by defect 10's rule. A tile's own timing is
  corrected by measured pauses only there. On Linux a tile that ran past
  twice its estimate while the count moved is no longer timed (defect 22).
  A stop that lengthens a tile by less than that is still timed, and can
  raise the device's measured lateness and cost one more dispatch per
  session.
- **A quota is spent in bursts.** Twice as many lanes as the quota's
  processors run at once where the affinity allows, and the process is
  then stopped for the rest of the period. Limiting the lanes that run to
  the quota would remove the stops. It was not adopted for scoring: on the
  flat capture the bursts used quota that slower phases had left, and the
  run was about a tenth faster with them. It merits reconsideration on a
  host whose quota the receiver alone spends in every period.
- **Audits cost host time on a small host.** Without the one audited unit
  per session, two-processor captures ran 0 to 9% faster. In steady
  hopping rounds the audits took 1.0 ms of 14.6 ms on two processors with
  two adapters, and 1.0 ms of 23.7 ms on one processor. One coherent unit
  costs the host 1.5 ms there. The audit is the only check that a device's
  results are right, so it stays. A candidate is to spread the audits of
  an established device over rounds where one costs more than a set share
  of a round's processor time, bounded to a few rounds. A fault would then
  be found that many rounds later, and the results of the rounds before
  stand. It was not built, because a slower check trades a small gain on a
  marginal host for later detection everywhere it applies.
- **The projection stage's own trial.** The projection chooser tries its
  Vulkan route once when the Vulkan device is ready as the first groups are
  projected. On this hardware that took 0.34 to 0.61 s for about 3,000
  projection units, where the CUDA FFT route projected 2,048 units in
  about 43 ms. With a processor for setup the device is ready sooner, and
  the trial ran in every run on eight processors instead of three in
  seven. It is the chooser's exploration and is paid once. Defect 19
  spaces the trials that follow a first one. The first trial itself still
  takes a whole assignment: 0.65 to 1.00 s for CUDA FFT and 0.87 to 0.95 s
  for Vulkan on the 384-processor host, against 4.2 ms on the processor
  route. A first trial on a slice of the rows would bound it and was not
  built.
- **The start of a round.** Host lanes take units before any session has
  said when its tile is due. On a host with more lanes than a job has
  units, the lanes hold every unit of a job at the first instant, and the
  host-side rule of defect 21 has nothing left to leave to a device.
  Holding lanes back at the start by the devices' record, or taking a
  begun unit back, are the candidates. The second needs one owner per
  unit decided before either result is stored. Neither was built.
- **The assignment test under load.** The stand-in tests are timed. Five
  runs of the assignment test were made on the twelfth session's host.
  Two ran beside a compiler, and one of those failed in the block for a
  paused host with idle lanes. Beside sixteen busy processes on a
  12-thread host that block failed in 4 of 11 runs of this source and in
  2 of 6 of the source before defects 21 and 22, each time with the
  device left out for eight rounds after losing rounds. Run alone the
  block passed 6 of 6 there and 8 of 8 on the session's host. Its margin
  is one round in 32. A device that loses rounds while other processes
  take the processors is left out for its measurement interval and then
  tried again, so the cost is bounded, and the rule was not changed.
- **The devices are still far from full.** GPU utilization stayed between
  16% and 68% in the fourth session. In the fifth, sampled every 100 ms,
  each device was busy 14% to 33% of a run on average with peaks of 35% to
  60%, in Automatic and in the forced device route alike. The sixth
  session separated the causes, as defect 12 reports. Scoring rounds are
  1.9 to 4.7 s of hopping runs that take 3.4 to 8.5 s, and the other
  stages are bound to the host. Within the rounds the devices were busy except while
  the host rescored. After the overlap an energy session takes 0.47 to
  0.55 µs for a hypothesis where the device alone needs 0.38 to 0.43 µs.
  What remains, none of it built:
  - Rescoring on other host lanes. With all work forced onto the devices
    the other lanes have nothing to score, and the coordinating lane's
    rescoring is as long as the device's run. It needs rescoring as units
    of the round, with the audit and failure rules that scored units have.
  - A Tensor Core form of coarse coherent scoring. The coherent job is
    0.87 to 1.33 s of FP32 device time in a run, and its sessions are
    already 68% to 96% device time.
  - The stages outside the rounds, projection first.
  - Energy work for a second device on the quota host. There the devices
    scored 98% of the coherent units and 1% of the energy units, because
    an energy session's overhead of about 1.0 ms outweighs what remains
    for it (gain 0.59).
  - A count of pieces fitted to the device's own dispatch cost, in place
    of the fixed limit of four.

Three ways of handling pauses were considered and set aside. Scaling the
baseline by the share of time the host was seen paused failed on a single
pause, because the share lags the round it should explain. Subtracting an
expected hidden pause from every shared round would credit devices on
hosts that never pause. The kernel's `throttled_usec` adds up the stopped
time of every run queue, so it cannot give the length of one pause, and
only the count of stops is used.


## Rows, maps and readback bandwidth

The 32-ordinal acquisition bank contains `32 × 64 × 1,024` 16-bit bin
indices, or 4 MiB. Its immutable owner validates the bin indices and collects
the native bin set once. A leased Vulkan session keeps a weak reference to the
owner of the bank in its mapped descriptor. The same full, still-owned bank
can skip packing and upload across consecutive groups. A different or untrusted
span, replacement of the owner, or device-buffer reallocation requires an
upload. Sharing a reference-counted ownership allocation is insufficient:
distinct aliased bank objects must not reuse one another's contents. Reuse checks
the bank object identity and its full span. The session keeps only its admitted
buffers, with a 64 MiB device
workspace cap. The public task order, mixed assignment policy, and CPU scoring
and tie resolution are independent of that reuse. [Host validation](../../_appraisal/algorithms-matrixModem/detector-ui/blind-data-search.cpp) · [Mapped buffer and residency logic](../../_appraisal/algorithms-matrixModem/detector-ui/word-search-vulkan.cpp)

Each start needs 64 power rows spaced four row indices apart. A contiguous
GPU assignment spanning `m` distinct starts therefore needs `m + 63 × min(4,m)`
rows. For `m ≥ 4` the used indices form one interval. For `m < 4` the host
copies just the `m` rows per tone and the shader indexes the compact buffer.
A tracked group with one start now packs 64 of the 253 previously copied
rows, or 256 KiB in place of 1,012 KiB. The CPU keeps the full rows needed
by its grouped normalization and reference comparisons. An exact transform
cache could reuse a matching aperture's FFT powers across overlapping groups
before persistent-column scaling. The column median and the subsequent row
capping depend on the group, so the same overlapping aperture may need a
different normalized row in the next group.

With full Vulkan assignment on the fixed 32-group, 32-ordinal miss fixture,
each group visits the same bank and fits the admitted workspace. The byte
counts implied by the fixture are 4 MiB of map writes in place of 128 MiB,
33.453 MiB of packed capped rows in both cases, and 26.184 MiB of result
readback in both cases. The readback is 208,000 hypotheses × 132 bytes,
including one 4-byte approximate maximum and a 128-byte candidate mask per
hypothesis. The avoided 124 MiB is application-written map payload. The
shader still reads bin indices on every assigned task, where the physical
traffic depends on descriptor placement and cache reuse. Device memory is
reported by type and heap. An integrated GPU can share DRAM with the CPU,
and a discrete GPU can read host-local mapped memory over its interconnect.
Application byte counts and mapped-copy elapsed time therefore measure a
different boundary from PCIe traffic, memory-controller bandwidth or L2
cache misses. Record actual link or memory counter measurements separately
where available. [Receiver fixture and I/O instrumentation](../../_appraisal/algorithms-matrixModem/detector-ui/blind-fsk-check.cpp)

Khronos distinguishes host visibility, host cache coherence and device locality.
Host-visible device-local memory on a discrete GPU can use a PCIe BAR mapping;
it still incurs interconnect traffic when the host writes it. The current
Blackwell probe used that combination. For larger uploads, compare direct mapped
writes with staging and device copies rather than inferring an optimum from the
flags. On a unified-memory GPU, avoiding a staging copy still leaves shared
memory pressure and contention. These API properties motivate measurement; they
do not measure traffic or explain the Radeon timing variation by themselves.
[Khronos memory properties](https://docs.vulkan.org/refpages/latest/refpages/source/VkMemoryPropertyFlagBits.html) · [Khronos allocation and transfer guide](https://docs.vulkan.org/guide/latest/memory_allocation.html)

The current start-order division favors contiguous task ranges and cheap
ordered merge. An illustrative 16-start group split four CPU starts and
12 successive GPU starts shares 252 of the 268 distinct aperture rows between
routes. Contiguous compaction leaves 264 GPU rows. Grouping the 12 GPU starts
into three aperture phases modulo four would send 201 rows because the phases
use disjoint rows. That is a bound for a proposed dispatch, with scattered
start ranges in the task array and GPU share quantized by four-start phase groups.
Ordinal sharding would instead reduce a cold map upload, with little savings
in that payload once the entire map bank is resident. Compare any such change
through CPU work, staging, gather, mask refinement and ordered merge on real
assignments. [Native bandwidth measurement entry points](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#bandwidth-and-mapped-memory)

Antepara, Oliker and Williams (2025) measured CPU/GPU overlap on MI300A and
GH200 and found memory interference can vary nonlinearly with workload and
memory placement. Power sharing also contributed on the tested integrated
package. The results motivate separating map upload from gather service and
measuring full CPU/GPU overlap on each architecture. Their measured rates
apply to those platforms and benchmark access patterns. [Antepara et al., *Roofline Analysis of Tightly-Coupled CPU-GPU Superchips*](https://doi.org/10.1145/3731599.3767497) · [Author manuscript](https://escholarship.org/content/qt3zr637h8/qt3zr637h8_noSplash_2b268587a438342678435ac440ceaea2.pdf)

## Hardware evidence

The same optional native Vulkan path targets physical NVIDIA, Intel and AMD
devices. It shares the application runtime's Vulkan 1.2 admission and uses
general FP32 compute and a portable memory layout. A successful compile alone
establishes build support. A named device and a successful required-device
test establish execution and agreement for the tested fixture. For receiver
qualification, compare active DATA, two scored quiet intervals and unsuccessful
acquisition on the same IQ, with matched worker allocation and timing boundary.
Sustained live backlog needs its own observation. [Test entry points and scope](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#blind-word-search-on-cpu-and-gpu)

Intel lists the Core i9-13900H as Iris Xe eligible. AMD identifies the existing
Ryzen 5 PRO 5650U test system as Radeon Graphics. Use the actual product and
driver identifiers when reporting qualification. The requested wording
“Radeon 5060u” has no verified vendor product identifier in this record.
[Intel Core i9-13900H specifications](https://www.intel.com/content/www/us/en/products/sku/232135/intel-core-i913900h-processor-24m-cache-up-to-5-40-ghz/specifications.html) · [AMD Ryzen 5 PRO 5650U specifications](https://www.amd.com/en/support/downloads/drivers.html/processors/ryzen-pro/ryzen-pro-5000-series/amd-ryzen-5-pro-5650u.html)
