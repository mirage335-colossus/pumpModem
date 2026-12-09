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
