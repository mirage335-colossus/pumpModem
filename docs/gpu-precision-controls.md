# Native receiver precision and CPU forecasting

> Robust-specific commands, targets and results here refer to the
> [pre-retirement implementation](robust-retirement.md).
> Use the [current build guide](building.md#matrix-modem-accelerators)
> for Matrix accelerator checks.

## Automatic mode prioritizes computational ceiling

**Automatic algorithm and arithmetic selection must prioritize the highest
practical complete-receiver computational ceiling and DSP workspace capacity on
challenging cases, so reception does not fail through accumulating input
backlog.** This is the governing CPU/GPU default-selection objective. Optimizing
an easy case already well below that ceiling, conserving energy, or preserving
unneeded numerical precision must not take priority over challenging reception.
This is a design requirement, not a claim that current defaults sustain every
configuration; current measured limits remain in [validation](validation.md).
The objective also leaves the performance attainable by future implementations
open. Claims about a hardware ceiling or further Tensor Core gains need
applicable bounds or measurements, with the proposed changes covered by their
assumptions. See [future performance and utilization](triad-gpu-optimization.md#interpreting-future-performance-and-utilization).

The [Default (fastest) GUI/launch option](search-arithmetic.md) requests the
fastest supported complete receiver for the available processor and workload.
Apply this instruction stage by stage. In simulations without competing signals,
profile quantization after Helper/DATA channel isolation and prioritize native
Tensor Core execution for contractions with a substantial complete-service gain.
On Blackwell, evaluate block-scaled NVFP4 alongside INT8, FP8, FP16 and efficient
FFT algorithms. Include packing, transfers, accumulation and remaining work.
For the RTX 5090 with FP32 accumulation, NVIDIA lists 1,676 dense TFLOP/s for
FP4 Tensor operations and 209.5 for FP16, an eightfold peak difference. The
effective sparse rates require supported structured sparsity. These figures
motivate measuring the dominant receiver stages with large enough tiles to
make use of the hardware.
[NVIDIA Blackwell architecture white paper](https://images.nvidia.com/aem-dam/Solutions/geforce/blackwell/nvidia-rtx-blackwell-gpu-architecture.pdf#page=47).
The [strategy playbook](gpu-strategy-playbook.md#hardware-facts-for-decisions)
tabulates the vendor peaks of every format on each target GPU, the format
ratios and ridge points, and the achieved rates measured here.
Select using the runtime GPU, driver, geometry and qualified receiver results.
FP32-minimum and FP64-force overrides serve exceptional precision needs; their
availability makes conservative precision an inappropriate automatic-mode goal.
The intended quiet-spectrum use should rarely need those overrides, but that
expectation is not a proof about FFT intermediate range, accumulation or
conditioning. Do not impose FP64 on bulk work because one sensitive stage needs it.

The socket-free Blackwell capability probe identified cooperative FP16, BF16,
FP8 and INT8 matrix shapes. On the native CPU fine route (19 November), the
matched severe-channel replay put about 70% of the measured fine worker
intervals in template projection and about 0.3% in post-projection
correlation and Gram products, which made batched projection and efficient
mapping the priority for that shape. On the Blackwell Vulkan/OpenCL route the
fine stage is now bounded by owner work and the window wait
([remaining fine costs](triad-gpu-optimization.md#remaining-fine-costs)). Evaluate matrix contractions independently
where they are a substantial part of complete service. See the [runtime and
stage measurements](validation.md#receive-previews-and-clean-low-rate-admission--19-november-2026).
The native AVX2 fine path uses FP32 Bluestein projection for the measured
6 kHz varying-channel, Helper-off spread geometry with 1,500 rows and 47
retained modes. The mapped inputs, likelihood and state retain their native
precision. The admitted workspace includes separate FP32 scratch and the
FP64 plan for exceptional amplitudes. FP64 force selects the FP64 projection.
A fine backend also needs to consume the actual
orthonormal Helper taper wherever that projection applies. Its ordinary DFT
bin indices alone cannot describe the tapered modes. Preserve the native
projection and its noise normalization in the stage routing until the backend
can reproduce them.

The SM120 CUDA fine backend can project mapped DATA templates with an NVFP4
Tensor Core product and FP32 accumulation. It stores the unitary DFT basis in
block-scaled E2M1, reuses the packed basis across blocks, and leaves the
observation projection, Gram products and likelihood at their existing
precisions. For the measured 1,500-row, 47-mode, two-tap DATA geometry at
6 kHz with Helper Off and a full candidate batch, automatic CUDA prefers the
faster native cuFFT plan with a fused normalized retained-bin gather. NVFP4
is available in that geometry when direct cuFFT cannot use its plan and
workspace. Each path admits additional scratch without shrinking the ordinary
FFT batch. Explicit CUDA probes can compare `--tensor-fine-projection nvfp4`
and `--tensor-fine-projection cufft`. GUI counters credit modes after the
statistics have been read back. See the
[Blackwell qualification](validation.md#blackwell-nvfp4-fine-projection--19-november-2026).

On the filtered RunPod worker, Vulkan and OpenCL use the same NVIDIA device and
workspace ceiling. Automatic mode scores each eligible frequency-tile search
with the [dense FP4 coarse search](triad-gpu-optimization.md#dense-fp4-coarse-search-and-device-template-bank):
E2M1 Tensor Core products choose the arrival frontier of every public
workspace, frequency and arrival, and every retained arrival is rescored in
FP32 with FP64 accumulation from the unquantized device template bank. An
explicit FP32 partial-sum rescoring is built beside it
(`--opencl-coarse-rescore fp32`, `VulkanReceiverOptions::opencl_coarse_fp32_rescore`):
FP32 products in FP32 partial sums of 64 rows, each added in FP64, as the
FIR sums its taps, with the FP64 correlations, inverse Gram and score
unchanged. Its precision labels and reasons name `fp32_partial`, and
receipts count rescored peaks of each accumulation. It rescores the same
FP4 frontier by construction, since rescoring only replaces retained
scores; in emulation its rescored scores were within 1.8e-7 of each row's
best score of the FP64 accumulation on 14 synthesis geometries, and within
the native search's tolerance in the coarse-session fixture. On a full RTX
PRO 6000 it cut rescoring from 2.64 to 0.89 ms per matched slot, with
equal decisions and bits in 34 paired captures, and it is now the automatic
and explicit default; `--opencl-coarse-rescore fp64` keeps the FP64 control
([qualification](validation.md#blackwell-qualification-of-the-offload-routes--20-november-2026)).
Sessions outside its envelope keep the Vulkan FFT search, each for one of
the [named fallback reasons](triad-gpu-optimization.md#dense-fp4-coarse-search-and-device-template-bank)
that receipts count in `opencl_coarse_fallback_counts` beside the total
`opencl_coarse_frequency_fallbacks`. One is a two-ray template bank whose
smaller Gram eigenvalue is below one sixteenth of the larger. That
conditioning guard is the canonical reduced-precision bound. In emulation the
FP4 frontier kept a planted arrival down to a ratio near 3.5e-3 and lost it
near 1e-4, so a measured FP4 bound could be lower. One-ray sessions, which
the GUI's default spread (None) gives, have a dense route: their Gram is a
scalar, so the inverse never amplifies FP4 error, and four workspaces fill a
bank tile. A full RTX PRO 6000 qualified it against the FFT session: on a
36 Hz Spread None fixture the coarse stage fell from 0.19–0.42 s to
0.012–0.013 s with equal decisions and bits in every pair, and the
3,377-arrival GPSDO/IC-7100 plan from 94 s to 19–27 s
([qualification](validation.md#blackwell-qualification-of-the-offload-routes--20-november-2026)). Automatic mode
therefore scores them (`VulkanReceiverOptions::opencl_coarse_one_ray`, which
the GUI's `GpuReceiverOptions` and the probe follow;
`--opencl-coarse-one-ray off` with `--backend gpu` keeps the FFT session and
counts `one-ray-unqualified`). Automatic selection also declines, as
`dense-cost`, one-ray plans whose dense products per workspace and frequency
exceed those of the device-measured matched search. An explicit
`--vulkan-precision nvfp4` request always scores one-ray sessions. The
matched fixture with Spread None stays on the native compact tight-clock
route. Automatic mode also
uses resident OpenCL NVFP4 for the qualified isolated 1,500-row, 47-mode,
two-tap blocks at every worker allocation. It keeps the full receiver worker
budget. The receiver uses native projection for nonmatching geometry or
unavailable device workspace. The earlier four-lane limit came from
24-worker single slots on another host, where native fine processing was
faster. On the 20 November host resident fine processing was faster on every
four-worker slot and took about a third of the native-fine time for the
five-slot message. Its 24-worker single-slot ordering reversed between hosts
running the same source and was level on one build of that campaign. Other
hosts and other worker allocations are unmeasured, and native fine
processing merits reconsideration on CPU-rich hosts.
Resident batches now render their dense source tiles on the device and hold
a window of 16 blocks. A device lease too small for the window keeps
two-block batches, asks again before the next window, and is counted in
`opencl_resident_reduced_windows`. With no lease the blocks take the native
route and the receipt names `opencl-resident-workspace-limit`. A source of
more than 32,768 cells, or one the basis must render exactly, keeps native
tiles. On one RTX PRO 6000 Blackwell the automatic slot fell from
0.89–1.04 s to 0.14–0.18 s at 4 and 24 workers with equal decisions, and
every resident route gave identical evidence.
[Device comparison](validation.md#resident-fine-tiles-and-windows--20-november-2026).
`--vulkan-precision nvfp4` requires the dense search and reports geometry or
conditioning it cannot admit. It scores host-prepared columns where a session
offers no device synthesis, and `--opencl-coarse-templates device|native`
states the template source that must then be the one executed. `--vulkan-fine-projection nvfp4` explicitly
requests the earlier staged projection and checks for executed work.
[Measured service and paired decisions](validation.md#blackwell-dense-fp4-coarse-search--20-november-2026).
For further GPU work, start with
[current GPU limits and next steps](triad-gpu-optimization.md#current-gpu-limits-and-next-steps)
and the [method](triad-gpu-optimization.md#find-and-qualify-a-gpu-improvement).

The developer probe can also select `--vulkan-fine-projection resident-nvfp4`
or `resident-fft` for the same isolated geometry. Both retain mapped DATA
tiles and the intermediate projection on the device. They combine a window
of already-prepared observation blocks while the native receiver still
advances each state in public order. The fixed-affine maps of a window do
not depend on its statistics. The adaptive diagnostic lane, whose maps do,
keeps one dispatch per batch. The session renders each dense source tile
on the device from the keyed coefficients, the pulse table and public
geometry. With the FP64 kernels, now the `--opencl-fine-map fp64` control,
it renders in FP64 in the native renderer's operation order. That is a
change of where the tile is computed, with no reduction of precision: on
the device and in emulation rendered tiles match native ones within
2.5e-12 of the tile peak, and the FP64 mapper and the C64 lanes are
unchanged. NVCC may fuse the envelope's multiply-adds, which moves a tile
by about 1e-15 of its peak.

The same module holds FP32 forms of both kernels
(`VulkanReceiverOptions::opencl_fine_fp32`), the automatic and explicit
default since a full RTX PRO 6000 qualified them: the mapping fell from
24.3 to 5.1 ms and tile rendering from 6.0 to 2.5 ms per matched slot, FP32
statistics agreed with the FP64 kernels within 2.1e-7 and evidence within
5.5e-9, and 34 paired captures kept every decision and bit
([qualification](validation.md#blackwell-qualification-of-the-offload-routes--20-november-2026)).
`--opencl-fine-map fp64` keeps the FP64 control. The probe's unstated
`--opencl-fine-map` and `--opencl-coarse-rescore` follow the
`VulkanReceiverOptions` defaults where the route runs those kernels, and it
holds every receipt to the kernels it reports. Mapped templates
are divided by their lane peak and rounded to E2M1 next, whose steps are
orders of magnitude above FP32 rounding, so FP64 per row buys nothing there
at 1/64 of the FP32 rate. The FP32 renderer keeps the native renderer's
FP64 time base, envelope, chip support and support-edge pulse offsets, and
sums chips, interpolates the pulse and rotates the outer carriers in FP32
from keyed chips and a pulse table rounded to FP32 on the host; tiles stay
FP64 in the cache. The FP32 mapper reduces each row's stencil coordinate in
64.64 fixed point and its phase as a 64-bit fraction of a turn, exactly but
for bits below 2^-64, from descriptors decoded once per block, and weights,
interpolates and rotates in FP32 with the
[fp32-rn4-v1 rotation](#portable-fp32-mapping-arithmetic). It has no FP64
arithmetic per row, but still narrows the 16 FP64 tile samples of a paired
row and converts three 64-bit integers to FP32, which consumer-class SMs
may run at the FP64 rate; FP32 tile storage would remove the narrowing but
would also lose the C128 presence witness of samples below the FP32 range.
Its witness of a nonzero template records a nonzero tile sample under a
nonzero FP32 weight whose FP32 value is zero. The stencil fraction t and
its complement 1 - t must each be carried to FP32 relative precision: a
first form that converted only t and formed 1 - t in FP32 was wrong by the
whole lane peak on a lane whose content lay under a vanishing end weight
(fraction 1 - 2^-53, where t rounds to 1). In emulation, on 2,000
randomized lanes with stencil-edge, fraction 0 and 1, phase-step-guard,
tiny and empty cases, the FP32 mapper was within 2.5e-7 of each lane's peak
at the 99th percentile and 9.1e-7 at worst of a long-double reference, and
the FP64 mapper within 6.6e-7, set by its own phase rounding at the 2^30
guard. The tile checks hold the FP32 renderer to a declared 4e-6 of the
tile peak and the FFT route's statistics to 1e-5; in emulation the tiles
were within 4.9e-7 to 7.5e-7 of native ones, FFT statistics within 3.5e-7
of the FP64 kernels, and the complete fine-session fixture's evidence
within 6e-9. Receipts count mapped columns and rendered tiles of each
arithmetic.

`--opencl-fine-tiles native` uploads native tiles and
`--opencl-fine-window 2` keeps one dispatch per batch. Together they are the
control route. Windows are even numbers of blocks, and a stated tile source
or window must be the one executed. With device tiles a batch submits the
mappings of every four blocks while the owner stages the next ones;
`--opencl-fine-stream 0` stages a whole batch first, as a control in the
same binary. An explicit `nvfp4` coarse search
records its device command intervals unless `--opencl-profile off`. Only
`--opencl-profile on` also times the resident fine session's host spans and
commands; it reads the clock around every staged column. The identity
records the choice as `requested_opencl_profile`. Resident NVFP4 uses per-template component
peaks to scale the block-scaled E2M1 contraction. The FFT control computes a
1,500-point FP32 transform and gathers the same 47 unitary modes. Both use
FP64 correlation and Gram accumulation and return compact sufficient
statistics to the receiver. Nonmatching blocks stay native. The probes
require an execution receipt for the requested route.
[Resident comparison](triad-gpu-optimization.md#resident-mapping-and-paired-fine-statistics) ·
[device tiles and windows](triad-gpu-optimization.md#device-rendered-fine-tiles-and-resident-windows).

Choose scales after Helper/DATA isolation. For time-series signal samples,
consider a scale estimated from recent representative intervals, with a
measured response to gain changes and a recorded out-of-range fallback.
For mapped DATA templates, the scale follows the mapped waveform itself.
The resident route reduces the C64 component peak on the device. The
staged control measures that peak in the host cast pass and writes directly
into a reusable mapped allocation where the driver provides one. The
pageable fallback and retained allocation are included in the workspace
quote. Profile overlap under the full worker budget and include any extra
buffers in admission.

Apply these rules to automatic selection and new optimization work:

- Prefer algorithms and structures with the strongest supported challenging-case
  capacity, including broad searches, long transforms, unsuccessful candidates
  and noise-only/failed-Helper work. Consider scaling, workspace admission,
  parallel batches, preparation overlap and shared-buffer ownership together.
  Keep every public hypothesis; doing less required reception work is not a
  throughput improvement.
- Prefer suitable throughput-oriented arithmetic, including FP32, packed FP16,
  Q15 or INT8, for that algorithm and hardware. Higher precision needs a
  worthwhile demonstrated reception, range, conditioning or complete-service
  benefit, or a documented absence of plausible computational benefit from
  reducing it. An FP64 algorithm doing much less work can correctly beat a
  lower-precision algorithm: current scoped chirp-Z selection is such a case.
  Fewer bits alone do not determine the winner.
- A neutral or slower easy-case timing must not exclude a lower-precision default
  whose supported scaling or workspace benefit protects more demanding cases.
  Do not restrict eligibility to the exact small fixtures measured without a
  technical reason. Use public geometry, hardware capability and applicable
  bounds to generalize, stating extrapolation and uncertainty. A plausible
  unmeasured benefit calls for bounded investigation, not a fabricated speedup
  or an indefinite higher-precision default justified only by missing tests.
  Once the evidence supports a better challenging-case tradeoff, select that
  route automatically throughout its supported range; do not require users to
  discover an obscure manual kernel or arithmetic choice to obtain it.
- If documented hardware throughput or credible measurements suggest an advantage
  that the implementation does not realize, investigate native libraries/driver
  features, actual dispatch and generated/executed instructions, packing,
  conversions, layout, batching, occupancy, transfers and synchronization.
  Correct observed implementation bottlenecks and report remaining limits of
  that implementation. Scope any arithmetic or hardware ceiling claim to an
  applicable bound and its assumptions. Half-width storage with FP32 computation
  is a memory optimization, not evidence of packed FP16 arithmetic; an INT8 contraction is
  not an INT8 FFT.
- Compare complete affected-stage and receiver costs, including recurring
  preparation and downstream work; report workspace savings separately.
  Proportional sensitivity and false-detection tradeoffs, with uncertainty,
  govern suitability. A universal FP64 score tolerance or arbitrary sensitivity
  loss cutoff must not substitute for that assessment. Higher precision retained
  because a stage is unqualified is a reported investigation gap, not evidence
  that it is numerically necessary.

Preserve configured-calendar behavior, scored physical quiet-slot completion,
the full `W=2*H` software-worker budget and exact explicit resource limits.
Use bounded hierarchical experiments and the
[CPU ceiling workflow](robust-manual-capacity.md#agent-workflow-for-cpu-ceiling-estimates);
do not expand testing into exhaustive campaigns. Distinguish justified defaults,
conditional forecasts and measured sustained capacity. Report requested and actual
arithmetic and every fallback; theoretical peaks and isolated kernels do not
establish whole-receiver throughput or CPU capacity.

**Hardware selection follows the [GPU selection contract](triad-performance.md#gpu-selection-for-accelerated-development):
prefer a full RTX PRO 6000 Blackwell or a demonstrably more suitable modern
accelerator.** Do not let a familiar A100/A5000 or one slow small-matrix experiment
silently determine the development target. Qualify the actual precision and
complete-work speedup on the selected hardware.
Prefer INT8 when an available native implementation meets the applicable
receiver contract and offers the best supported complete cost/capacity tradeoff
for challenging geometry. A type selector or theoretical instruction rate is insufficient.
Judge sensitivity loss proportionally against the complete computational
benefit, including whether it enables reception several dB further into the
noise floor. The user's examples are that under 1 dB may be worthwhile, around
1.5 dB may be worthwhile for a multiple-times speedup, 2 dB deserves consideration
for a drastic improvement, and around 3 dB is less acceptable. These are not
automatic cutoffs or approval of an unqualified point estimate. A strict
score-difference threshold by itself is a numerical diagnostic, not a demonstrated
sensitivity-loss threshold. Compare with high-precision reception on predeclared
signal, noise and conditioning strata, report uncertainty and false-alarm effects,
and preserve full public work and physical completion. The sensitivity method
and applicable bounds remain under investigation.

Historical Tensor Core work includes successful NVFP4 DSP correlation and
split-BF16/TF32x3 phase contractions. See the [verified Git inventory](triad-gpu-optimization.md#verified-git-history-inventory)
for measured wins, instruction evidence and integration limits. A failed small
FP16 Gram or lag-search replacement is not evidence that Tensor Cores never
helped this project; qualification of the current backend is a separate question.

Use efficient search, batched correlations, reusable device-resident templates
and buffers, and suitable matrix shapes where measurements support them.
Reduced input precision with higher-precision accumulation or small sensitive
reductions is a candidate tradeoff. Keep computation on the GPU where useful;
include packing, transfers, synchronization and remaining CPU preparation when
judging the speedup. A faster isolated GEMM does not establish a faster test.
Preserve the case's selected effects, public search coverage and receiver
decisions rather than reducing required work to obtain a favorable timing.

## Precision opportunities by stage

Use the [representative hardware contract](triad-performance.md#representative-receiver-hardware)
for Ada desktop/laptop GPUs and Ryzen CPU/integrated-graphics targets. A device's
low-precision capability is useful only through an implemented, measured native
path. Qualify the numerical stage and the processing hardware separately. The
[playbook's stage table](gpu-strategy-playbook.md#the-procedure-applied-to-each-stage)
gives, per receiver stage, the route that runs it, its exactness class, which
formats have been tried with what result, and the next candidate.

| Stage | Precision and performance-test boundary |
| --- | --- |
| Composite audio/I/Q and channel isolation | Preserve the current FIR/projection arithmetic and explicit strong-Helper checks. Quiet spectrum after filtering does not bound the dynamic range of this composite input. Include filtering and transfer costs. |
| Helper-specific filtered baseband | Lower-precision tone/correlation processing is a candidate because strong isolated Helper signals can have modest in-band dynamic range. It is not implemented as a low-precision GPU backend. Qualify frequency error and uncertainty before using them to narrow DATA work; phase/timing transfer needs its own evidence. |
| DATA-specific filtered baseband | Qualified native CPU FP32 FFTs, Vulkan FP32 FFTs and optional CUDA FP16/INT8 lag matrices operate here. Test scaling, clipping/nonfinite counts, accumulator bounds, full scores and candidate/decision stability, including noise-only and near-decision observations. |
| Broad frequency/arrival search | Measure full public coverage and complete search/selection cost. Current FFT and optional dense lag matrices are different algorithms; an arithmetic selector does not change an FFT into an INT8 transform. |
| Fine statistics, coordinates and persistent evidence | Retain precision where long accumulation, small frequency/phase/timing changes or conditioning affects state and decisions. A bulk-matrix pass does not qualify reduced-precision state updates. |
| Receiver scheduling and completion | Exercise native worker ownership, preparation overlap, bounded workspace and scored quiet-slot finish independently of arithmetic. Component utilization or a small transform win is not complete receiver capacity. |

Tensor Core FFT/filter-bank factorizations, batched small transforms and other
structured contractions are useful candidates for broad low-SNR searches after
channel isolation. They require their own native implementation, work mapping,
accuracy and complete-cost comparison. A dense DFT's quadratic work cannot be
made equivalent to an FFT's `N log N` scaling merely by tiling or selecting INT8.
The current `int8` option selects a bounded matrix contraction; unsupported or
CUDA frequency-tiled work explicitly stays on FFT. Automatic CUDA now also has
a guarded native half-precision cuFFT route. Its recorded half arithmetic
establishes precision, while Tensor Core use inside the library remains
unmeasured. Tensor Core FFT formulations have separate working examples and
performance evidence in the [GPU guide](triad-gpu-optimization.md#hardware-and-library-dispatch).
See [current CUDA qualification](validation.md#current-cuda-precision-and-tensor-dispatch)
and [cuFFT's transform and precision documentation](https://docs.nvidia.com/cuda/cufft/).

Prefer the algorithm with the qualified ceiling on the most challenging
applicable geometry. A replacement default must cover unsuccessful Helper
acquisition and broad search, include recurring preparation and downstream work,
and preserve all hypotheses under the target memory bound. An easy-case speedup
well below real-time capacity is not a reason to choose a lower worst-case
ceiling. Automatic CUDA selects the guarded half-cuFFT route on the currently
qualified SM89/SM120 geometry; unsupported or unqualified work keeps the full
FP32 FFT fallback. The qualified Radeon direct route has a separate explicitly
bounded envelope and must retain full FFT fallback.

## Current implementation

On SM120, automatic CUDA can run the broad non-diffuse segmented timing search
on the device. Its FP32 path batches inverse cuFFTs and keeps lag scores and
tracking state on the GPU. It covers 16,384- and 32,768-row transforms with at
least 4,096 arrivals, 32 blocks, 257 frequencies and 32,768 transforms per
bank, up to two phases and up to four tracking offsets. It shares the existing
receiver workspace lease and uses the native scorer when a required reservation
is unavailable. The probe reports segmented sessions, FFTs, score rows and
resource fallbacks. In explicit CUDA tests, `--cuda-segmented-timing on`
requests the path. GUI Automatic selects eligible work without this flag.
The explicit segmented option also sizes the following ordinary frequency
tiles to its specified device limit. This preserves every frequency and lag.
For example, at a 64 GiB device limit a length-8,388,608 two-ray search used
15 frequencies per tile and covered the same 427 frequencies in 29 tiles.
The full RTX PRO 6000 Blackwell Server Edition has measured results. Other
SM120 devices and multi-slot service need separate throughput qualification.
See the [paired full-slot trials](validation.md#blackwell-receiver-trials-at-2-mw)
and [Tensor Core operator comparison](triad-gpu-optimization.md#hardware-and-library-dispatch).

The Vulkan coarse session runs the same segmented search with VkFFT FP32
transforms and GLSL kernels that reproduce the CUDA kernel arithmetic: FP32
products with separately rounded terms, FP64 lag ranks and FP32 tracking
states. Its VkFFT plans use twiddle tables computed in FP64 and rounded once,
as the native FP32 FFT does. It does not need device FIR, so the receiver
offers segmented shapes to every compiled session. The Blackwell Vulkan and
OpenCL route hands them to its FFT session whichever session scores the
frequencies.

Shape terms (`make_segmented` in the [coarse receiver](https://github.com/mirage335-colossus/pumpModem/blob/3493d4fc6c30749ec881cd23db03bbe30159f198/src/triad_receiver_coarse.cpp)):
a family splits the projected template rows into `blocks` of `r` rows; the
transform length is `n = bit_ceil(r + A − 1)` for `A` arrivals, and
`phases = max(1, ceil(2r/n))`, which is at most two. Phase `p` evaluates the
block's observation spectrum at (bin + p/P)/n of the sample rate. A block
scores `2·radius + 1` frequencies; frequency index `f` maps to
`(f − radius)·bin_stride`, whose residue modulo `P` picks the phase and
whose quotient is the bin shift. Ranks are the squared correlation magnitude
over the template energy, so the correlation's phase does not matter. Each
nonempty block runs one forward transform (`*_segmented_forward_ffts`) and
one inverse per frequency. HF's two families are 623 blocks × 15,733
frequencies with P = 2 and about 1,760 × 3,935 with P = 1
([derived shapes](gpu-strategy-playbook.md#worked-examples)).

This route changes values at the proposal level. Its FP32 transforms round
differently from the native scorer's, so lag ranks differ by up to about 2e-7
of the strongest rank. Selection can then reorder or replace near-tied
proposals, such as the same arrival under neighboring clock hypotheses
0.0003 ppm apart. On the Radeon it reproduced every native proposal of the
72 Hz/5× control but changed two of eight on a 72 Hz/1× slot. Decisions,
persistent state and likelihood arithmetic keep their qualified precision; a
changed proposal changes which coordinates the fine stage evaluates. The CUDA
route can change proposals the same way, although on the 72 Hz/5× control its
downstream evidence matched the native route bit for bit. Without twiddle
tables, VkFFT's rank error was several times larger; see the Radeon
measurements.

A session admits its segmented work once, on the owner thread, before any
other device stage. The lease covers the resident observation spectra, a tile
of up to 128 inverse transforms, tracker states, ranks and the VkFFT twiddle
tables with their upload staging. Both backends run, per block, one forward
transform and, per tile of frequencies, a product kernel, the inverse
transforms and a ranks kernel; the CUDA plan halves its tile until it fits
and records no tile width
([kernel sequence and costs](gpu-strategy-playbook.md#worked-examples)). It ends before the frequency search admits
its own workspace, and also if the bank stage fails. Segmented timing exists
only with a varying passband, which withholds the device-rendered template
bank, so the dense session's blocking synthesis lease never waits while a
segmented lease is held; keep that ordering if either condition changes. An automatic backend's
lease is optional: at most a quarter of the shared device workspace, taken
without waiting or passing a queued owner; otherwise the calls stay native.
On an integrated device the receiver also charges it to host admission.
VkFFT places the twiddle tables on the first device-local memory type,
which need not be the leased heap; a table or staging allocation failure is
the reported `workspace` fallback. The session's plans are rebuilt for each
coarse session, and building a twiddle-table plan holds the shared queue
lock for VkFFT's whole initialization, including pipeline creation (and
compilation on a cold serialized cache), because VkFFT uploads the tables
on that queue. Other owners' submissions wait meanwhile. Its cost under
several owners is unmeasured; record the segmented sessions'
`vulkan_fft_plan_seconds` in the multi-owner device check, and give the
upload its own queue or keep the plans warm per shape if it matters.
Fine-stage sessions build their plans the same way
([single queue](triad-gpu-optimization.md#what-bounds-the-challenging-slots)).

Automatic selection admits the CUDA envelope above only on the GPU that the
OpenCL NVFP4 route matched by UUID, which requires NVIDIA SM 12.0: the GPU
class whose CUDA segmented search was qualified. A full RTX PRO 6000
Blackwell qualified this Vulkan form
([qualification](validation.md#blackwell-qualification-of-the-offload-routes--20-november-2026)).
On the 72 Hz/5× control the stage took 5.7–6.0 s against 45.7–46.3 s on
the native scorer, with identical proposals, evidence and decisions, and
the automatic slot took 18.4–20.5 s against 59.0 s; on the 72 Hz/1× slot
it took 0.59 s against 4.58 s with the same decision. That slot's shapes lie
outside the envelope, so automatic selection keeps them native
(`unqualified-shape`). Other devices, including other NVIDIA generations
and the Radeon, report `unqualified-device` and keep the native scorer
until this route is measured on them.

`--vulkan-segmented-timing device|native` with explicit `--backend vulkan`
requests or disables the route. With `--require-accelerator on`, a device
request must score every workspace of a geometry that has segmented shapes;
the probe records `vulkan_segmented_requirement` as `required` or
`not_applicable`. Receipts report:

- `vulkan_segmented_planned_shapes`, the shapes offered to sessions;
- `vulkan_segmented_sessions`, workspace calls that submitted device work,
  with their forward and inverse FFTs and score rows;
- `vulkan_segmented_declined_calls`, calls the policy left native, with
  `vulkan_segmented_decline_reason`: `native-requested`,
  `host-scoring-forced`, `shader-fp64-unavailable`, `unsupported-shape`,
  `unqualified-device` or `unqualified-shape`;
- `vulkan_segmented_native_fallbacks`, calls the device was selected for but
  could not score, with `vulkan_segmented_fallback_reason`: `workspace`,
  `unsupported-transform` or `nonfinite-energy`;
- `vulkan_segmented_qualified_device`, whether automatic selection may admit
  shapes on this GPU: true only on the OpenCL-identified SM 12.0 GPU.

Each reason carries the `vulkan-segmented-` prefix. Only automatic selection
may keep the native scorer for a transform VkFFT reports as unsupported.
Cancellation, device loss and unusable memory throw. A call that starts device
work publishes every rank or throws. A workspace whose template blocks are all
silent publishes zero ranks without device work.
[Radeon measurements](#vulkan-on-vega-integrated-graphics).

The default compiled receiver uses automatic native CPU arithmetic and has no
Torch runtime dependency. On qualified native exact single-ray AVX2 frequency
searches not routed to chirp-Z, post-filter spectra use Q15 products and FP32
FFTs, subject to checked native transform and workspace bounds;
other qualified AVX2 frequency routes use FP32 products and FFTs after every
double-precision template Gram passes the `1/16` minimum eigenvalue-ratio guard.
Lag groups, compact tight-clock geometry, ill-conditioned banks and unqualified
CPU kernels retain explicit FP64 routes.
Coordinates, phase, Gram/quadratic scoring and fine state retain double precision.
Rare extreme post-filter exponents use exact power-of-two block scaling and
double-precision correlation restoration. See the [operating arithmetic policy](search-arithmetic.md)
for shared GUI/launch controls and the CPU reference override. This policy keeps
the full worker allocation and conservative memory admission.

For a native single-ray AVX2 exact-projection frequency search, fused preparation
can convert checked templates directly to FP32 spectra and quote a smaller
phase-aware memory bound. The bound still charges FP64 projection/FP32-plan
overlap and conversion work; other routes keep their existing bounds. Whether
that reduces the complete slot lease depends on the separate fine bound, and
on Helper scratch where acquisition overlaps coarse preparation. See the [bounded comparison](validation.md#lower-precision-and-workspace-investigation).

The optional `DATAPUMP_TRIAD_TENSOR` build links a C++ ATen
bulk backend into that same receiver. Public coarse search, fine state, work
accounting, decisions and completion remain in the production C++ control path;
Python does not duplicate those algorithms.

`TensorReceiverOptions` selects CPU or an exact CUDA device, a bounded shared
workspace, `automatic` or `fp64` precision, and a separate coarse arithmetic
policy. The native workload CLI exposes `--tensor-precision automatic|fp64` and
`--tensor-coarse-math fft|fp16|int8|fp16-fft`. `fft` requests the FP32 FFT,
`fp16` and `int8` request bounded lag-matrix contractions, and `fp16-fft`
requests native half-cuFFT where its restrictions are met. Automatic CUDA uses
the qualified half-cuFFT route for guarded broad-search geometry and retains
FP32 fallback; CPU and unsupported CUDA cases retain their applicable native
route. FP64 coordinates and reductions are preserved. The tight-clock guard
uses the projected DATA sample rate, at most 10 Hz, and a positive clock span
at most 0.001 ppm. It applies to the projected search geometry, independently
of the transmit Rate field. The projection includes estimated occupied signal
bandwidth, frequency uncertainty, and the declared channel allowances. A
slow waveform can still need a large public frequency or arrival grid. Keep
both its route and capacity qualified on those workloads. CUDA can execute the
guarded FP64 search on-device. If Vulkan requires CPU coarse search, the exact
native chirp-Z route stays eligible according to its work and workspace quote.
Receipts
report the actual coarse and fine arithmetic, device/runtime and memory use.
Fine Gaussian state retains the native higher-precision policy. No arithmetic
is silently selected from the observed score or transmitted truth.

### Fine-stage device routes

`VulkanReceiverOptions` has a `VulkanStageRoute` (`automatic`, `device`,
`native`) for each fine-stage family:

| Field | Family |
|---|---|
| `gain_rank` | signed-lag gain direct rank |
| `drift_proposals` | drift proposals |
| `varying_fine` | varying statistics |

`varying_arithmetic` (`automatic`, `fp64`, `fp32_template`) selects the
varying statistics' projection arithmetic. All four default to automatic,
so **Default (fastest)** inherits a family once its qualification sets that
default.

Current routes:

- **Automatic** runs a family only where its automatic constant is set,
  after a full RTX PRO 6000 Blackwell qualification, and only on that
  OpenCL-identified SM 12.0 class. The signed-lag gain rank is qualified
  there (21 November 2026). On the 40.8-CPU Xeon host at W = 80, where the
  native rank ran 2.4–4.6× slower than on the 5650U, the automatic slot ran
  2.4–2.8× faster pairwise in two 72 Hz/5× control pairs and one
  36 Hz/10× holdout pair, with identical lags, evidence and decisions; a
  third unflipped 72 Hz/5× run took 38.4 s against 17.8–19.8 s flipped.
  Device margins are host-specific: on the 20 November EPYC 9335 host, with
  earlier source and the rank native, that automatic slot already took
  18.4–20.5 s
  ([where the time goes](triad-gpu-optimization.md#where-the-time-goes)).
  Drift proposals and varying statistics stay native in automatic mode.
  The [staging repair](validation.md#vulkan-fine-stage-attribution-and-staging--21-november-2026)
  brought explicit Vulkan varying service close to native on the 72 Hz/5×
  control at W = 30. Automatic qualification still needs suitable wider
  service and workspace evidence. Every other device keeps all three stages
  native. Qualifying the gain rank also
  gives that class the larger plan and shader caches, 59,088,896 B more
  per owner. The class is identified only when the backend opens the
  OpenCL device of a build with the OpenCL NVFP4 projection. The automatic
  GPU factory opens it: the GUI, or `--backend gpu` when it selects Vulkan,
  with automatic coarse precision. So does an explicit OpenCL request:
  `--vulkan-precision nvfp4`, or `--vulkan-fine-projection` `nvfp4`,
  `resident-nvfp4` or `resident-fft`. Under `--backend vulkan` without one,
  a qualified family still declines as `unqualified-device`. Check
  automatic family selection through one of those routes.
- **Device and native** are explicit qualification controls. A device
  route runs each family on the Vulkan device: signed-lag ranks publish
  only certified nominations (decision-identical); drift proposals use FP32
  transforms with FP64 power, ridge and ranks and host FP64 evidence
  (proposal-qualified); varying statistics use FP64 transforms (FP64
  roundoff). The varying `fp32-template` arithmetic has no kernels and
  stays native with its reason.
- **Explicit workspaces.** Under an explicit `--device-memory-limit-bytes`
  (the Vulkan workspace), a gain-rank or drift session is bounded by that ceiling by itself, as a
  coarse session is; varying sessions share it.

[Port status](triad-gpu-optimization.md#fine-stage-device-ports).

The probe flags `--vulkan-gain-rank`, `--vulkan-drift` and
`--vulkan-varying-fine` take `automatic|device|native`.
`--vulkan-varying-arithmetic` takes `automatic|fp64|fp32-template`. A
non-automatic value needs explicit `--backend vulkan`. A stated arithmetic
also needs `--vulkan-varying-fine device`, because automatic and native
routes never apply it. The identity records each request as
`requested_vulkan_<flag>`. These flags never change a capture, so
`--capture-cache` keys omit them.

Every stated route, with or without `--require-accelerator`, records
`vulkan_<family>_route_decline` in the identity. It is the backend's
shape-independent policy decline, or empty when the backend can serve the
route. Today a device route on a device with FP64/INT64 shaders reports
none, except `vulkan-varying-unimplemented` for the `fp32-template`
arithmetic; a native route reports `vulkan-<family>-native-requested`.

With `--require-accelerator on`, a device route must run every planned stage
of its family on the device: nonzero sessions and score rows, and no
declines or fallbacks. The probe records `vulkan_<family>_requirement`:

- `unservable`: the route decline is not empty. The route cannot be served
  on any geometry, so the probe reports incomplete before generating or
  scoring anything. Today a device request ends here only for the varying
  `fp32-template` arithmetic, forced host scoring, or a device without
  FP64/INT64 shaders.
- `required`: the family recorded a planned call, a decline or a fallback.
- `not_applicable`: the geometry has no stage of the family.

`tools/triad_native.py` holds receipts to these rules.

Receipts report for each family, as `vulkan_<family>_<field>`:

- `planned_calls`: stages offered to the backend. These are factory calls
  and stages the receiver kept native before calling one, as a decline or
  as a fallback, such as a lease outside the unified-memory envelope.
- `declined_calls`, with `decline_reason`: stages the policy or the receiver
  kept native.
- `native_fallbacks`, with `fallback_reason`: calls selected for the device
  that ran natively. A fallback of an admitted session's call adds no
  planned call, because its factory counted one.
- `sessions`, `forward_ffts`, `inverse_ffts`, `fft_row_stages`,
  `score_rows` and `upload_bytes`: device work, credited after validated
  readback.
- `qualified_device`: whether automatic selection may run the family on
  this GPU. It is true only for the gain rank on the OpenCL-identified
  SM 12.0 class, and false for drift and varying on every device.

Every planned call is a decline, a session or a fallback before any
session. Declines plus sessions therefore never exceed planned calls, and
planned calls never exceed declines, sessions and fallbacks together.
Fine-stage device work never enters the coarse search's `fft_calls`,
`fft_rows`, `vulkan_dispatches`, `synchronizations`, `executed`,
`wall_seconds` or device command time. Receipts use those as proof of
coarse work and as coarse throughput.

Reasons carry the `vulkan-<family>-` prefix, with the family names
`gain-rank`, `drift` and `varying`. The first reason of each kind is kept.

| Kind | Reasons |
|---|---|
| Policy | `native-requested`, `fp64-requested`, `host-scoring-forced`, `shader-fp64-unavailable`, `unsupported-shape`, `unqualified-device`, `unimplemented` |
| Fallback | `workspace`, `unified-memory-envelope`, `unsupported-transform`, `nonfinite-input`, `nonfinite-device` |
| Signed-lag gain only | `verify-mode`, `no-direct-rank`, `no-unsampled-blocks`, `audit-unavailable`, `shift-runs`, `shift-range`, `band-violated`, `frontier-overflow`, `near-tie` |
| Varying only | `diagnostic`, `line`, `coherent-gain`, `projected-tracker` |

The receiver checks its varying reasons after the shape-independent policy
and before the shape check. A coherent-gain stage has no device items, so
it records `vulkan-varying-coherent-gain` on a device route and
`vulkan-varying-unsupported-shape` under automatic selection.

`tools/triad_native.py` validates these names against
[the header lists](https://github.com/mirage335-colossus/pumpModem/blob/3493d4fc6c30749ec881cd23db03bbe30159f198/src/triad_receiver_bulk.hpp). Forced host scoring and
devices without FP64/INT64 shaders decline every family. So does a receiver
configuration that requests FP64 coarse search with a Vulkan bulk backend.
The probe cannot state that request, because `--native-coarse-precision`
needs `--backend cpu`.

### GUI automatic GPU selection

The GUI GPU control and headless `--backend gpu` share the compiled C++ factory.
It tries automatic CUDA on a compatible initialized discrete device, then
automatic physical Vulkan if CUDA is not compiled, unavailable or fails to
initialize. The factory does not fall back to CPU. If no compatible physical
accelerator is ready, the session reports GPU unavailability. Receipts preserve
the user-requested `gpu` selection separately from the actual CUDA/Vulkan
backend and selection reason; accelerator qualification additionally requires
completed backend-specific work. Explicit CUDA and Vulkan probe modes remain
pinned to their named backend. Because CUDA is tried first, a build with both
backends reaches the Vulkan/OpenCL Blackwell routes only when automatic CUDA
is unavailable or fails to initialize; on a working SM 12.0 CUDA device it
selects CUDA. On the SM 12.0 class, FP32
minimum sets FP32 Vulkan coarse precision, so the backend does not open
OpenCL and runs none of those routes. See
[What automatic selection runs](triad-gpu-optimization.md#what-automatic-selection-runs).

Automatic Vulkan admits the full frequency plan against its device lease.
The corresponding host quote includes compiler memory, native scratch and
score staging. Integrated devices and automatic leases that can use a
system-memory heap also charge the mapped device allocations to host RAM.
On a discrete device whose buffers are confined to device-local heaps,
those mapped allocations consume the device budget. Explicit workspace
controls retain their existing bounds. The receiver retains the combined
geometry envelope for previously admitted drift families and lane widths.
Its host reservation charges the actual peak of the sequential stages,
including native drift scratch. Optional device drift staging is limited to
the resulting host lease.

An explicit `--backend vulkan --vulkan-precision fp32` or `nvfp4` can
exercise a supported tight-clock frequency search at or below 10 Hz projected
rate. This provides a comparison against the native FP64 and chirp-Z
searches used by automatic selection in this regime. A lag-group session
keeps its native route. Compare actual work and observation hashes because
the available backend can change which complete search algorithm is chosen.

Automatic CUDA uses the guarded native half-cuFFT route for broad frequency
search on exact SM89 or SM120 devices when NFFT is 4096–2^20, there are at least
two arrivals, the measured double-precision Gram minimum-eigenvalue ratio is at
least 1/16, and `NFFT × admitted_frequency_tile × min(workspaces, 8) × taps ≥ 2^19`,
where `workspaces` is the template-bank workspace count, not the worker budget `W`.
This work-volume gate replaces the earlier fixture-only NFFT=131072/F≥32 caps.
It power-of-two scales and packs isolated post-channelization spectra/templates,
charges workspace, and preserves FP64 scoring/state. Before batch commitment, a failed guard, plan, or full
workspace/allocation admission selects the full FP32 FFT route. After the
reduced-precision batch is committed, arithmetic-flag or CUDA execution errors
fail closed before publishing results; they do not silently retry as FP32 or
retain an unquantized host bank. A post-dispatch OOM remains an explicit error.
The evidence verifies half arithmetic in cuFFT. Tensor Core use inside those
library kernels remains unmeasured. Instruction evidence and current
whole-stream limits are recorded in
[validation](validation.md#current-cuda-precision-and-tensor-dispatch).
The exact cuFFT restrictions and intermediate range still limit this route.
The CUDA FP16/INT8 lag-matrix path remains distinct. Automatic INT8 is qualified
as a structural coarse-speed candidate for its bounded shape: padded matrix
cost at most 30 paired-FFT row stages; one complete grouping and one tap;
K≤8192; F=8–256; at least 1664 main complex rows; tile width at least 26; and
A≥32, using the shared cuBLASLt context. The 1664-row floor prevents packing
overhead on undersized matrices from selecting INT8. It must acquire the full
rectangle lease before commitment; insufficient admission selects FFT. After
dispatch, an error fails closed rather than retrying through an unquantized
host path. This qualifies a bounded coarse candidate, not universal end-to-end
speedup: mixed message/backlog costs and sensitivity results remain in
[validation](validation.md#current-cuda-precision-and-tensor-dispatch). The
matrix path reserves more workspace than FFT, so report the capacity tradeoff
and preserve full-hypothesis memory admission. Neither matrix selection nor
peak rates imply an INT8 FFT. The GPU selector must retain the full
frequency/arrival hypothesis set under tile and device-memory limits. Bounded
coarse FIR staging now overlaps preparation with device work, and eligible fine
processing observes one CPU batch ahead of owner-only GPU statistics. The
[overlap qualification](validation.md#current-receiver-overlap-qualification)
records the larger-case gains, mixed small-backlog results and added host
workspace; it is not a universal throughput or capacity claim.

For portable Vulkan devices lacking shader FP64 or shader INT64, the receiver
can keep bulk FFT/product arithmetic in FP32, represent frequency phase steps
as Q64 constants, reduce each row phase in 32-bit shader arithmetic, and perform
fixed-phase score evaluation on the host in FP64. Receipts mark every host-scored
row and append `_fixed_phase_host_fp64_scoring` to the executed precision. This
is an actual Vulkan transform/product plus CPU score path, not GPU FP64 or a
device-score claim. Tile memory bounds may reduce batch width but never public
search coverage. The implementation is intended to permit Intel UHD 630 Vulkan
use without optional GPU FP64/INT64 features. That hardware is unavailable here;
the forced host-scoring path was exercised on a different physical Vulkan GPU,
which establishes route behavior only, not Intel driver compatibility or speed.

The current CUDA fine-stage CPU route admits at most 1024 public block rows,
40 projected modes, one tap, AVX2, and at least 26 admitted workers. Sampled
750- and 1023-row fine clears were about 4–6× faster on CPU than GPU. This is a
conditional stage-routing result, not a complete-stream speedup claim; current
complete-stream and earlier 512-row/32-worker checkpoint results are reported
separately in [validation](validation.md#current-cuda-precision-and-tensor-dispatch)
and [the historical GUI integration record](validation.md#nvidia-and-intel-gpu-toggle-integration).

The current headless `--backend gpu` checks exercise this same factory on an
actual RTX 4090 and full RTX PRO 6000 Blackwell; see the
[matched native results](validation.md#current-receiver-overlap-qualification).
They do not qualify interactive GUI/audio hardware, all configurations or
absolute receiver capacity. Current-path RTX 5090 qualification and actual
Intel UHD 630 measurements remain open; historical component results retain
their own scope. Preserve these gaps and the earlier long-case regression
alongside the broad-case gains and mixed backlog measurements.

### Vulkan on Vega integrated graphics

The optional `DATAPUMP_TRIAD_VULKAN` backend uses in-process Vulkan/VkFFT for
filtered DATA frequency-search FFTs, scoring and exact arrival frontiers.
The FFT route uses FP32 arithmetic; coordinates and quadratic scoring
retain higher precision. On the locally qualified device and geometry below,
automatic mode uses packed FP16 direct products with FP32 accumulation and FP64
scoring. Other shapes can use qualified FP16 FFT storage with FP32 FFT arithmetic
or FP32 storage. Native FIR keeps strong Helper energy out of this
reduced-precision search. Helper acquisition, template generation, lag groups,
the compact tight-clock FP64 class and fine processing stay on the canonical CPU
path with explicit stage routing. Automatic mode also keeps the changing-channel
segmented timing search on the CPU here. Explicit `--vulkan-gain-rank`,
`--vulkan-drift` and `--vulkan-varying-fine` `device` routes run on RADV and
match native within their exactness classes; automatic selection keeps them
native here ([fine-stage ports](triad-gpu-optimization.md#fine-stage-device-ports)).
A numerical or resource failure must not silently fall back.

The explicit Vega segmented route was checked on 16k and 32k production
shapes against an FP64 reference of the same FP32 inputs. Without twiddle
tables, VkFFT evaluated FP32 sin/cos in the shader. Its rank error was then
3.6–4.4× the native FP32 scorer's in RMS (1.3e-7 and 6.2e-8 of the strongest
rank, against 2.9e-8 and 1.7e-8) and up to 11× at the maximum. With the
tables it fell to 3.9e-8 and 3.4e-8 RMS, and to at most 2.6e-7. Ranks then
agreed with the native scorer within 1.9e-7 of the strongest rank and
selected the same arrivals. A time-domain oracle agreed within 3e-5.

The tables also preserved the 72 Hz/5× +4 dB-Hz control (input
`af364b67…`, 54 × 985 blocks × frequencies, 10,553 arrivals). Its device and
native-scored slots matched in every proposal, evidence value and decision,
as the CUDA route's downstream evidence did. Without the tables, a drift
evidence value moved by 2.5e-7 relative. A 72 Hz/1× HF Worst slot (input `7e8ef8fa…`, 8,443 arrivals,
17 × 275 and 48 × 99) kept its decision, but two of eight proposals changed:
the same arrival under clock hypotheses 0.0003 ppm apart. Evidence then
differed by at most 2.2e-8 relative. Each route repeated bit for bit.

On an otherwise idle 5650U, two alternated pairs of the 72 Hz/1× slot took
25.9–26.3 s on the device route against 23.7–23.8 s native. That is 22.2–22.5 s
against 20.2–20.3 s in the varying coarse stage, with 29 against 258 s of
process CPU. Earlier, on the shared host at load averages of 10–20, the 72 Hz/5×
control's device route took 374 s against 330 s native and used 260 against
2,860 CPU-s. On its own on the idle host, the stage took 0.22, 0.79 and
0.76 s per workspace on the Vega against 0.20, 0.62 and 0.36 s on all twelve
CPU threads, at the 16k/4,096-arrival, 16k/10,553-arrival and 32k shapes.
The CPU is faster by the most at 32k transforms. The integrated GPU shares the package power and
DDR4 bandwidth with the CPU.
Reconsider automatic use on this class if the CPU is busy with other slots,
or with a deterministic CPU/GPU split of each session's workspaces. Such a
split could add the two rates. A timing-dependent split would make proposals
depend on load. See the [native Vulkan scope](triad-performance.md#local-radeon-vulkan-processing)
and [current qualification](validation.md#local-radeon-vulkan-backend).

The automatic GUI's shared Vulkan admission was also checked on the physical
Radeon: a >256 MiB component and one matched full-public-slot active/noise pair
completed with matching CPU bit/null decisions and fine work, peaking at
3.4107 GB under a 4.2 GB shared workspace. This is a bounded workspace and
correctness qualification, not complete-message capacity or a throughput claim;
see the [current GUI integration results](validation.md#nvidia-and-intel-gpu-toggle-integration).

The GUI's FP64-force preference is incompatible with this FP32 Vulkan backend
and is rejected explicitly. CPU automatic versus forced-FP64 diagnostics remain
separate from GPU device/work evidence.

On the 5650U, exposed shader FP16/INT8 types and the integer-dot extension do not
by themselves prove packed throughput or accelerated dot products. The observed
RADV device reports FP16 support but no accelerated 8-bit integer-dot variants.
Vega can execute packed FP16 vector arithmetic; it has no qualified matrix/Tensor
Core path here. The current FFT implementation does not use that packed
arithmetic. VkFFT's FP16-storage mode still computes in FP32, so neither its
storage size nor a half-typed buffer establishes a 2× arithmetic gain.
Keep the [hardware peak model](triad-performance.md#radeon-arithmetic-ceilings)
separate from measured affected-phase and complete-receiver speedups.

Half storage and packed arithmetic are different operations: VkFFT half storage
retains FP32 compute, while the direct correlation executes packed FP16 products
and FP32 reductions. Initial diagnostic score differences exceeding `3e-6` do
not measure sensitivity loss. Bounded physical-reception checks and complete
message measurements support automatic packed direct work only for Mesa RADV
25.0.7 on PCI `1002:1638`, with compatible little-endian IEEE host, 16-bit buffer,
shader FP16 and compute-subgroup support. The public geometry must have one ray,
one arrival and at most 131,072 unpadded projected template rows; frequency and
workspace totals are independently processed in bounded tiles subject to native
plan and device limits. Exact power-of-two energy normalization is required.
Longer eligible direct correlations or unsupported scaling use FP32 direct
arithmetic; other unsupported geometry uses qualified half-storage FFT, FP32 GPU
work or an explicit native fallback as applicable. The packed-length boundary is
a conservative numerical envelope, not a universal reception-sensitivity proof;
direct near-threshold checks currently extend to 65,670 template rows. The tested cases do not establish
population sensitivity, every admitted combination, other drivers or whole-receiver
capacity. Packed direct and packed FFT are different algorithms, with different
cost scaling. See [the investigation](validation.md#packed-direct-correlation-follow-through).

The local RADV path uses [Mesa's normal ACO compiler](https://docs.mesa3d.org/drivers/radv.html);
switching its compiler backend is not an established optimization for this workload. AMD's current
experimental [TheRock device status](https://github.com/ROCm/TheRock/blob/main/SUPPORTED_GPUS.md)
lists `gfx90c` as build-passing, not sanity-tested; its nightlies include initial
rocFFT/hipFFT support. The matching packages would total approximately 829 MiB
compressed. Here a non-destructive host check found `/dev/kfd` inaccessible to
the current user, although the Vulkan render node was usable; AMD documents
`/dev/kfd` as a [ROCm compute requirement](https://rocm.docs.amd.com/projects/install-on-linux/en/docs-7.2.3/how-to/docker.html).
No driver, permissions or packages were changed. This is an unexecuted ROCm
alternative, not proof that the GPU lacks a possible ROCm implementation.

Current Helper FFT work occurs before channel isolation and retains double
precision; lowering it based only on the later quiet passband is not justified.
Fine Gaussian cancellation/conditioning likewise remains a separate precision
requirement. A small quadratic-scoring fraction alone does not justify changing
its precision while FFT/product work dominates the accelerated phase.

### Portable FP32 mapping arithmetic

FP32 mapped-basis rotation now declares `fp32-rn4-v1`: compute all four real
products with separate round-to-nearest rounding, then round the real subtraction
and imaginary addition separately. The fused CUDA mapper and native ATen
reference implement the same contract; their exact comparison and independent
arithmetic goldens remain required. The component identity reports
`mapping_fp32_arithmetic_contract`. FP64 mapping is unchanged. The OpenCL
resident FP32 mapper rotates under the same contract, with its coordinate
and phase reduced in fixed point rather than FP64.

This is an explicit arithmetic revision, not a device-specific tolerance or an
assumption that installed C10 complex multiplication chooses the same FMA
association on every CUDA architecture. The first Ada check reproduced an
association difference after exact interpolation/phase/trigonometric agreement.
The new contract passes the bounded actual RTX 4090 CUDA suite. An initial composite
unit-rotation golden incorrectly assumed identical rounded sine/cosine values;
its correction uses exact zero-angle and negative-integer phase wrap while
preserving the independent multiplication goldens and exact mapper comparison.
The corrected suite also retains the native receiver, near-decision, quiet and
strong-Helper checks. This is scoped Ada evidence, not a cross-device guarantee.
See [current outcomes](validation.md#representative-receiver-hardware-checks)
and keep both original failures. Earlier automatic-FP32 fine results bind their old source
and arithmetic; they cannot qualify this revision. Preserve the complete
receiver's native comparison, near-decision, quiet and strong-Helper gates.

### Stage boundaries and optional matrix processing

The optional FP16/INT8 matrix path is implemented in the canonical C++/CUDA
backend using cuBLAS. Bounded actual-GPU fixtures and two large post-channelization
shapes show numerical passes and lower bulk cost on the RTX PRO 6000. These are
scoped component results, not complete-receiver or backlog qualification. See
the [current results and failures](validation.md#native-matrix-and-preparation-follow-through)
before selecting an arithmetic mode.

Quantization belongs after channel isolation. The current coarse matrix entry
receives filtered DATA observations and templates. Raw composite I/Q, which may
contain much stronger Helper tones, keeps the existing FP32 FIR path or its
FP64 precision class; do not replace that input with INT8 or FP4. Fine DATA
observations are separately projected in native FP64 before the bulk interface.
Helper filtering remains native and supplies frequency intervals to DATA search.
Helper phase/timing transfer and a low-precision Helper backend are separate,
unqualified extensions. Quiet spectrum makes lower-precision bulk arithmetic
worth testing; it does not establish accumulation accuracy or conditioning.

| Coarse matrix request | Implemented arithmetic |
| --- | --- |
| `fp16` | Per-chunk row/column normalization, FP16 products with FP32 accumulation, and FP64 complex reconstruction and outer accumulation. |
| `int8` | Symmetric `[-127,127]` operands, independently initialized INT32 partials, and FP64 rescaling/reconstruction. At most 512 complex samples become 1,024 real products per partial: `1024*127² = 16,516,096 < 2²⁴`, so the integer sum cannot overflow. This bound does not remove input quantization error. |

The earlier coarse FP4 candidate was removed after failing its frozen numerical gates.
Single-product E2M1/block-16 arithmetic produced `0.050318` normalized score
error against a 1% limit. Four-product high/residual reconstruction and a later
16× residual-scale repair still changed the unique noise peak. Favorable active
bulk timings did not resolve that failure or demonstrate an advantage over
qualified INT8. The CUDA matrix route has no coarse FP4 selector. The
Vulkan/OpenCL [dense FP4 search](triad-gpu-optimization.md#dense-fp4-coarse-search-and-device-template-bank)
is a different design: its FP4 scores only choose which arrivals are retained,
and the scores the receiver uses are recomputed from unquantized templates.
This scoped result does not invalidate the successful historical NVFP4
implementation or rule out a future native design. Preserve that experiment's failed gates and lack of demonstrated
complete-cost benefit; a new candidate must be evaluated under the
[proportional sensitivity/capacity policy](#automatic-mode-prioritizes-computational-ceiling),
not rejected solely by that historical score or peak-agreement cutoff.

The implementation reuses per-stage native library handles and prepared
lag-group coefficient matrices. It combines up to 32 independent workspaces,
64 arrivals and two taps into a matrix with up to 4,096 complex rows, reducing
the risk that tiny products hide useful Tensor Core parallelism. Admission
reduces those batch dimensions when needed; it does not reduce the receiver's
global worker budget or search coverage. Coefficients, packing/library scratch,
results and host staging remain charged through their full lifetimes. Results
are published as complete ordered workspace grids in slices of at most eight.

Current matrix eligibility is 16–8,192 input samples, at least 16 arrivals,
and 8–256 frequencies per lag group, with total coefficient storage bounded by
`min(32 MiB, shared device workspace/8)`. Frequency-tiled searches, precise FP64
stages, unsupported devices/shapes and insufficient workspace retain the full
FFT calculation. Receipts distinguish `cpu-device`, `fp64-stage`,
`frequency-tile-route`, `unfavorable-shape`, `workspace-limit` and
`device-capability` fallbacks. A requested CUDA backend still must execute on
CUDA; this arithmetic fallback does not turn CPU work into GPU evidence.

The scalable CUDA frequency-tile and chirp/zoom FFT searches remain the default.
For a uniform grid, direct matrix correlation grows with samples times searched
frequencies; tiling bounds its storage but does not remove that arithmetic growth.
FFT search scales differently and must remain available for broad geometry.
Select a matrix default only from qualified, complete-cost measurements covering
the hardest applicable shapes. A narrow GEMM win or an unfavorable tiny Gram
measurement cannot decide the broad-search default. Tensor Core FFT factorization
would be a distinct algorithm to implement and qualify, not an INT8 cuFFT switch.
Lag-group sessions are the exception: inside its gate automatic CUDA selects
the INT8 matrix on SM89 and SM120
([automatic gate](#gui-automatic-gpu-selection)); the RTX 4090 25-slot
backlog was 3.47% slower with it, a regression the
[playbook](gpu-strategy-playbook.md#worked-examples) analyses.

The CUDA frequency-tile route now implements exact arrival-peak selection on
the device, returning a fixed 40-byte frontier per workspace/frequency instead
of the complete FP64 arrival row. It still computes and validates every score;
logical score/work counts remain unchanged. Its contract matches native
plateau midpoints, ties, endpoints, separation and the two-peak ordering.
Contiguous score copies, packed device output and host publication buffers
remain charged until readback completes. Native and actual-CUDA fixtures pass,
and a bounded 32-frequency comparison improves fresh-owner bulk cost while
preserving every score and the exact frontier. The full 8,596-frequency
active/noise public-slot checks also pass with lower measured elapsed time
than the same-host CPU checks. Sustained backlog and CPU-forecast qualification
remain separate; see the current validation record.

Fine sessions also retain exact-value projection-bin and mapping-offset
descriptors, alongside the existing ownership-aware source-tile cache. Changed
bins, rows or offsets invalidate the relevant descriptor; fresh observations,
mapping coefficients and keyed source identities remain independent. Optional
caching can fall back to charged transient uploads under memory pressure.
Common Gaussian transition coefficients are now prepared once per chronological
block pair in native dispatch, including missing blocks. These are transfers of
the historical preparation/reuse lessons, not measured speedup claims.

The singleton DC fine Gram uses a direct C128 product even in precise stages;
the existing small direct Grams remain. Other CUDA fine Grams use an owned C128
ZGEMM with a charged 4 MiB caller workspace, avoiding ATen's process-lifetime
cuBLAS workspace cache. CPU BMM is
unchanged. The repaired actual-CUDA suite passes the unchanged 128 MiB fixture
and repeated fresh fine-owner allocation stress. These checks qualify the
tested ownership paths, not every device/configuration or all library memory.

Matrix receipts record requested arithmetic, loaded cuBLAS/SM identity,
successful product/chunk counts, actual peak dimensions, padded arithmetic,
packing counts, nonfinite/saturation diagnostics and scale maxima. Descriptor
hit/upload counters expose reuse. These counters do not establish hardware
occupancy or instruction execution; retain actual-device profiling and complete
elapsed costs as separate evidence.

The maintained [native component mode](triad-performance.md#bounded-native-component-comparisons)
checks the requested FP16/INT8 contractions and exact GPU peak reduction as
separate production operations. It rejects matrix fallbacks as matrix
qualification, binds fixture/input/device identities, and includes packing,
preparation and search in its fresh-owner costs. Its three-pair ratios remain
component evidence. The CUDA full FFT default and complete receiver qualification
gates are unchanged.
Its first actual RTX 4090 run passes both matrix modes and exact peak reduction
within 6.439 s aggregate. The [source-bound results](validation.md#representative-receiver-hardware-checks)
record the preceding failures and arithmetic revision; they do not qualify the
laptop/4060 Ti/APU targets or instruction-level Tensor Core utilization.

### Existing qualification and remaining limits

A requested CUDA backend must execute on CUDA or report unavailable; CPU fallback
is not GPU evidence. The CMake `DATAPUMP_TRIAD_TENSOR_REQUIRE_CUDA` option requires
a CUDA-capable LibTorch build and registers the actual CUDA receiver check.
The CUDA backend now requires NVCC and the CUDA SDK. The measured SM 120
Blackwell build uses `CMAKE_CUDA_ARCHITECTURES=120` and
`TORCH_CUDA_ARCH_LIST=12.0`; choose an explicit applicable architecture for
another device rather than treating these as portable defaults. Optional CPU
ATen and default builds without Torch retain their existing dependencies.

The exact native baseline now has bounded CUDA parity and active/noise
functional evidence on a full RTX PRO 6000 Blackwell Server GPU. That evidence
does not qualify later transfer/arithmetic changes, all precision classes,
tensor-core execution, throughput or local CPU forecasts. CPU ATen checks,
source/build closure checks, CUDA-branch host syntax and workflow tests retain
their narrower scope. See
[current validation](validation.md#native-throughput-and-precision-investigation).

The workload pairs exact native CPU and CUDA observations for active, noise,
cold-maximum, terminal and erasure work. The last three are non-admitting
fine-only diagnostics; active/noise complete public acquisition. Separate full
operational near-decision, high-C/N0 and scored-quiet noise challenges check
decisions. The gate checks winner/order, fixed work, score tolerance
`atol=2e-3, rtol=2e-4` and at most 5% adaptive work-demand drift. A paired report
must cover the actual precision classes used by its target rows. Matching bits
alone does not establish matched observations or useful arithmetic fidelity.
Predeclare a `--near-cn0` override before the one-row challenge when needed;
do not choose it after seeing a favorable outcome.

The historical active fused-mapper comparison required its declared exact work
gate. The first real row-5 pair changed adaptive prefix candidate work despite matching
retained-state/transition counts; an installed C10 versus fused final-multiply
FMA difference was isolated. The explicit final-FMA repair passed exact
pointwise, full-slot and failed-row checkpoint work/state checks on the actual
RTX PRO 6000. That resolves the measured parity failure for the installed
runtime; it was not a bitwise guarantee for other LibTorch/compiler/device
combinations. The original failure and repaired run remain source-bound evidence;
the [new explicit FP32 contract](#portable-fp32-mapping-arithmetic) replaces that
installed-library association and needs its own qualification. Six exact paired looks show
fine and receiver-phase improvements for one row/seed and bounded continuation;
they do not establish whole-stream throughput or complete CPU forecasts. See
[the current evidence](validation.md#native-throughput-and-precision-investigation).

The current FP16 Gram-shape experiment met its arithmetic check but took
184 µs versus 119 µs for FP64 batched multiplication and 33 µs for a direct
FP64 experiment. That low-precision candidate is stopped. Its WMMA name does
not establish instruction-level tensor-core execution. The accepted CUDA
direct-FP64 Gram path applies to at most 128 modes in its non-DC,
automatic-precision class; other shapes retain batched multiplication.
Six paired DATA/QUIET observations preserved exact work/state, with maximum
score difference `1.86e-9`, and reduced fine and measured receiver-phase time
relative to the repaired fused mapper. This bounded row/seed result does not
qualify other geometry or whole-stream capacity.

The completed explicit-FP64 row-5 route passed five paired strata and three
operational challenges with exact work/acquisition and zero adaptive drift.
It supports partial cold, terminal and erasure CPU component forecasts. Active
and quiet work falls outside the unchanged local 5% cost-regime gate, so nominal,
conservative and complete-receiver forecasts remain unresolved. The automatic
class's high-SNR acquisition-coordinate failure remains separate; passing
explicit FP64 does not qualify automatic precision. Seven other manual rows
have geometry-only coverage. See [final limits and intervals](validation.md#native-throughput-and-precision-investigation).

A low-precision dtype, ATen operation or CUDA label does not prove tensor-core
execution or a speedup. Use actual execution and elapsed measurements, including
preparation, packing, transfers and synchronization. The present backend provides
no claim of tensor-core acceleration merely because ATen is enabled.

## Qualifying a faster path

Declare the arithmetic/error budget and representative work classes before
testing. Pair each used coarse/fine precision class with the CPU reference and
check candidate order, acquisition coordinates, scores, fixed-affine decisions,
state/work counts and native-cache behavior. Include noise-only, near-decision
and relevant high-SNR or ill-conditioned states; quiet spectrum alone does not
guarantee numerical conditioning. Separate numerical regression diagnostics from
reception, false-detection and service-cost outcomes. Existing exact arithmetic,
protocol and work-accounting checks keep their specific contracts; a new
precision candidate need not reproduce every FP64 score or candidate ranking
to demonstrate a worthwhile receiver tradeoff. Keep higher precision where the
evidence justifies it under the automatic-mode contract, and label conservative
implementation choices separately from demonstrated precision requirements.
Record requested and effective arithmetic,
actual backend execution and any fallback; do not silently label CPU or FP64
fallback work as low-precision GPU acceleration. The
[GPU performance method](triad-gpu-optimization.md#find-and-qualify-a-gpu-improvement)
covers attribution, route comparison and a bounded device qualification, and
[paired timing](triad-performance.md#paired-timing-and-load-gating) the
timing discipline.

A GPU-only optimization needs new applicable GPU precision/work evidence while
unchanged CPU calibration remains reusable. A CPU algorithm or arithmetic
change needs fresh affected local CPU costs. GPU speed determines how quickly
work demand can be observed; source-matched CPU phase costs and independent
local holdouts determine the forecast. Do not multiply GPU elapsed time by a
generic FLOPS ratio. Follow the
[GPU-assisted procedure](triad-performance.md#runpod-gpu-assisted-manual-capacity-forecast).

The workload gate reports numerical parity separately from CPU cost-work
compatibility. Executed FP16 or INT8 matrix work cannot qualify the existing
FFT-based CPU forecast model until an applicable CPU work mapping is measured.
Exact CUDA frontier reduction preserves the CPU logical-work projection through
`workspace_frequency_pairs`, `score_rows` and retained peaks/proposals. Its
`cuda_arrival_peak_rows` telemetry is not a replacement CPU work feature or a
GPU-time-to-CPU conversion. Full-grid/frontier parity and all existing source,
runtime, local calibration and holdout gates still apply.
Requested arithmetic is also part of relative-regression runtime identity.
Changed common transition preparation needs fresh affected CPU timings; neither
the old CPU costs nor a GPU product count alone supplies that calibration.

The [validation record](validation.md#gpu-assisted-receiver-measurement)
distinguishes the earlier accepted eight-row timing forecasts from unresolved
conservative CPU capacity and the restructuring's new source identity. Earlier
precision and timing failures remain source-bound evidence, not blanket
prohibitions on reduced precision.

## Retained lessons

These are source-bound findings from retired Python-orchestrated receivers, not
qualification of the current native ATen implementation:

- A high-SNR FP32 Gaussian innovation failure motivated FP64 state updates. This
  is a sensitive-stage finding, not a blanket requirement for FP64 bulk work or
  extreme in-band dynamic range.
- Compact tight-clock acquisition needed FP64 before pruning because small score
  changes altered candidate rankings and downstream work. Bulk and sensitive
  arithmetic classes must be paired separately.
- TF32x3, rounded TF32 and scaled FP16 direct-DFT lag-search experiments passed
  bounded row-3 checks on RTX PRO 6000 but did not improve the integrated receiver.
  Scaled FP16 sped up isolated packing-inclusive transforms by 1.33–1.88× while
  acquisition stages took longer and common stages were effectively unchanged.
  Those implementations were removed. The current native candidate adds shared
  workspace/arrival batching and bounded resident coefficients; measure those
  changed surrounding costs before treating it as a successful replacement.
- A prior GPU filter-staging/memory-lifetime edit lacked fresh CUDA execution
  after replacement capacity became unavailable. Earlier device qualification
  did not cover the changed source.

The [tensor experiment conclusion](validation.md#tensor-core-lag-search-conclusion),
[historical GPU measurement limits](validation.md#gpu-assisted-receiver-measurement)
and [optimization summary](triad-gpu-optimization.md) retain provenance and
failures. Old precision switches, standalone receivers and calibration reports
are not current APIs. Fresh native costs and independent holdouts are required;
do not infer them from the old host/GPU split. Device-resident batched or fused
formulations remain candidates until implemented and measured with complete work.
Preserve these concise lessons under the
[material lifecycle](development.md#material-lifecycle), not obsolete executable
campaigns or copied source trees.
