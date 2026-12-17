# Robust computational checks

> Robust-specific commands, targets and results here refer to the
> [pre-retirement implementation](robust-retirement.md).
> Use the [current build guide](building.md#matrix-modem-accelerators)
> for Matrix accelerator checks.

The operating modem and measured receiver are the same compiled C++ stack.
Python's standard library orchestrates native probes and analyzes receipts; it
contains no second receiver DSP implementation. The default application requires
neither Python nor Torch. Optional compiled ATen and Vulkan backends use the same
native receiver control, persistent state, work accounting and completion rules.

The [native processing contract](development.md#native-processing-and-integration)
also governs new experiments and cloud testing: extend the compiled probe and
production CPU/GPU backends, preserving shared buffers and worker ownership.
Do not implement replacement receiver DSP in Python to make a benchmark easier
to launch; Python remains the orchestration and analysis layer.

The tools answer different questions:

| Entry point | Decision |
| --- | --- |
| `triad_abbreviated.py` | Relative computational regression against a matched native baseline. |
| `triad_abbreviated.py --components` | Bounded same-binary native matrix/FFT and exact-peak comparisons, with device and arithmetic evidence. |
| `test_triad_vulkan --benchmark` | Matched native CPU/Vulkan coarse-search comparison on one fixed public geometry; not complete receiver capacity. |
| `test_triad_vulkan --benchmark-cpu-precision` | Matched explicit-FP64/automatic native CPU coarse comparison, without Vulkan device creation. |
| `triad_manual_cases.py` | Absolute local CPU capacity for the current ordered manual cases. |
| `triad_gpu_workload.py` and `triad_gpu_cpu_forecast.py` | GPU-observed native work combined with local native phase costs and independent CPU holdouts. |
| `triad_receiver_probe admission` or `message` with `--backend gpu` | Production complete-slot or stream timing of the automatic GPU route on one binary; see [Find and qualify a GPU improvement](triad-gpu-optimization.md#find-and-qualify-a-gpu-improvement). |

None inherits a pass from the historical Python runtime. Its timings, process
transport applicability exceptions and old GPU forecasts are inadmissible as
native calibration. Changed CPU work, runtime or concurrency needs fresh affected
local timings and bounded holdouts. See [current validation](validation.md#native-codec-and-measurement-migration).
All receiver claims remain scoped to configured public timing and keyed ordinals.
Unknown waveform epoch, ordinal and timing acquisition is unqualified.

## GPU selection for accelerated development

**Prefer a full NVIDIA RTX PRO 6000 Blackwell for native GPU development,
accelerated regression tests and GPU-assisted CPU forecasting, or a demonstrably
more suitable modern accelerator.** The project prioritizes fast qualified test
turnaround and compatibility with highly parallel, lower-precision and Tensor
Core hardware at high productive utilization. Give that hardware a serious
development target: batch and arrange native bulk work to use its capabilities.
Energy efficiency is not the objective, and the lowest hourly price does not
necessarily produce the fastest or cheapest completed test.

Do not default to A100/A5000-class devices because they are familiar, have Tensor
Cores, or appeared in a historical rental proposal. Before selecting another
device, record a concrete workload, compatibility, availability or budget reason
in the existing experiment proposal or validation entry. An FP64-heavy stage or
one unsuccessful small FP16 kernel does not by itself overturn the preferred
hardware policy; evaluate the complete intended workload and its bulk arithmetic.
Use the bounded method, applicable evidence and a cheap preflight, not a new
benchmark campaign merely to justify a rental.

Before choosing hardware:

- Verify exact generation and edition, full GPU versus MIG partition, usable
  memory, power envelope and the host resources needed to feed it. NVIDIA lists
  Server, Workstation and Max-Q Workstation editions of the
  [RTX PRO 6000 Blackwell family](https://www.nvidia.com/en-us/products/workstations/professional-desktop-gpus/rtx-pro-6000-family/).
  Verify provider shorthand such as `WX` or `WK` against the actual SKU; do not
  silently substitute an older RTX 6000/A6000, Max-Q edition or partial GPU.
- Match the CUDA/LibTorch/compiler stack and native kernels to the device.
  Compare supported **dense** precision/accumulation throughput and actual matrix
  shapes; sparsity-qualified peak figures require a qualifying workload. The
  [RTX Blackwell architecture](https://www.nvidia.com/content/dam/en-zz/Solutions/design-visualization/quadro-product-literature/pdf/NVIDIA-RTX-Blackwell-PRO-GPU-Architecture-v1_1.pdf)
  provides newer Tensor Core hardware and lower-precision formats. Both
  [A100](https://www.nvidia.com/en-us/data-center/a100/) and
  [A5000](https://www.nvidia.com/content/dam/en-zz/Solutions/products/workstations/nvidia-rtx-a5000-datasheet.pdf)
  already have Tensor Cores; their presence alone is not the selection criterion.
  FP64-heavy or memory-bandwidth-bound work can favor a different device.
- Judge total upload, build, execution and retrieval time, including packing,
  transfers, synchronization and host preparation. Verify useful native work and
  actual accelerator execution; GPU utilization, device names and peak FLOPS do
  not establish a receiver speedup or a CPU capacity forecast.
- A stage's device-versus-native result depends on the host's CPU quota and
  `W`. Record both and compare only within one pod
  ([Where the time goes](triad-gpu-optimization.md#where-the-time-goes)).

The RTX PRO 6000 preference remains applicable despite the slower small FP16
Gram experiment in the [current validation record](validation.md#native-throughput-and-precision-investigation).
Keep its faster qualified native path while investigating useful batch shapes
or other bulk work when warranted. Useful Tensor Core acceleration remains a
measured outcome, not a claim conferred by this hardware preference. Follow the
[precision gates](gpu-precision-controls.md); GPU-observed work still needs
source-matched local CPU costs and independent holdouts for CPU forecasting.
Stay within the current spending authorization and cleanup contract; historical
prices and the completed rental's budget are not new spending authority.

## Representative receiver hardware

The following are representative future receiver targets, distinct from the
preferred development accelerator and from devices actually measured. An Ada
compatibility check on an RTX 4090 is a concrete reason to use that device;
it does not qualify its laptop counterpart or change the development default.
Keep target requirements, actual device receipts and validation outcomes separate.

| Target | Distinctions the test must retain |
| --- | --- |
| GeForce RTX 4090 desktop | Ada CUDA target, compute capability 8.9, 24 GB GDDR6X. Record the actual device and usable memory. [NVIDIA specifications](https://www.nvidia.com/en-us/geforce/graphics-cards/40-series/rtx-4090/) |
| GeForce RTX 4090 Laptop GPU | Separate Ada product with 16 GB GDDR6. NVIDIA lists an 80–150 W GPU subsystem range; record the laptop/OEM power configuration rather than applying desktop results. [NVIDIA laptop comparison](https://www.nvidia.com/en-eu/geforce/laptops/compare/) |
| GeForce RTX 4060 Ti 16 GB | Ada CUDA target with an explicitly required 16 GB variant. The 8 GB variant is a different memory target even when the device name is similar. [NVIDIA specifications](https://www.nvidia.com/en-us/geforce/graphics-cards/40-series/rtx-4060-4060ti/) |
| GeForce RTX 5090 | Blackwell CUDA compatibility and performance target. Record exact SKU, driver/runtime, full-device allocation and actual arithmetic; no automatic-GUI result is implied by the target name. Automatic Vulkan/OpenCL selection treats it as the qualified SM 12.0 class when OpenCL reports compute capability 12.0, so it inherits the RTX PRO 6000's routes unmeasured. |
| NVIDIA RTX PRO 6000 Blackwell | Preferred development accelerator and the only qualified SM 12.0 device. The [19–21 November Blackwell entries](validation.md#blackwell-qualification-of-the-fine-stage-device-routes--21-november-2026) qualify its routes, listed in the [route table](triad-gpu-optimization.md#what-automatic-selection-runs); the earlier [GPU-toggle integration](validation.md#nvidia-and-intel-gpu-toggle-integration) measured the automatic GUI path. These qualify scoped gains, not a general GPU speedup or sustained capacity. |
| Intel UHD Graphics 630 (Core i9-9900K) | Portable Vulkan compatibility target. The shader-feature fallback is designed not to require device FP64/INT64 for FP32 frequency-search work; no Intel host is available, so this is not physical UHD 630 qualification. |
| Intel Iris Xe–eligible graphics (Core i9-13900H) | Portable Vulkan compatibility target. Verify the actual driver, integrated device and shared-memory allocation, including FP32 GPU search with host scoring when higher-precision shader features are unavailable. Actual-device qualification remains open. [Intel specifications](https://www.intel.com/content/www/us/en/products/sku/232135/intel-core-i913900h-processor-24m-cache-up-to-5-40-ghz/specifications.html) |
| AMD Ryzen 5 PRO 5650U with Radeon Graphics | Zen 3 CPU, six cores/twelve threads and integrated Radeon graphics with seven graphics cores. Record CPU execution separately from integrated-GPU execution and actual host/shared memory. [AMD specifications](https://www.amd.com/en/support/downloads/drivers.html/processors/ryzen-pro/ryzen-pro-5000-series/amd-ryzen-5-pro-5650u.html), [Zen 3 introduction](https://www.amd.com/en/newsroom/press-releases/2021-3-16-amd-brings-power-of-zen-3-to-world-s-best-mobile.html) |
| AMD Ryzen 7 8840U with Radeon Graphics | Zen 4 CPU, eight cores/sixteen threads and Radeon 780M graphics with twelve graphics cores. Its separate NPU is not a substitute for a qualified graphics or CPU backend. Record actual host/shared memory and CPU features. [AMD specifications](https://www.amd.com/en/products/processors/laptop/ryzen/8000-series/amd-ryzen-7-8840u.html) |

All three GeForce targets use Ada's fourth-generation Tensor Cores and compute
capability 8.9. NVIDIA's Ada table lists FP8, FP16, BF16, TF32, INT8 and INT4
Tensor rates for the RTX 4090 and no FP4; with FP32 accumulation GeForce Ada
runs FP16 and FP8 at half their FP16-accumulate rates (BF16 matches FP16),
so INT4 has its highest peak (16× FP32 SIMT, INT32 accumulation, software
scales) and INT8 its highest 8-bit peak (8×); both are candidates for
proposal-only work. The
[strategy playbook](gpu-strategy-playbook.md#hardware-facts-for-decisions)
tabulates these peaks and ratios for every target. Hardware
support does not prove that a particular library operation used it. Build for
the actual architecture and retain execution evidence alongside the arithmetic
counters. See the [Ada architecture](https://images.nvidia.com/aem-dam/Solutions/geforce/ada/nvidia-ada-gpu-architecture.pdf)
and [CUDA Ada tuning guide](https://docs.nvidia.com/cuda/ada-tuning-guide/index.html).

The optional [native Vulkan path](#local-radeon-vulkan-processing) targets the
5650U's accessible Radeon through Mesa RADV. CPU, ATen/CUDA and Vulkan execution
remain distinct results. A Ryzen CPU measurement does not qualify its graphics,
and a Vulkan device label does not prove that a receiver stage used the GPU.
The 8840U has different RDNA 3 hardware; its matrix instructions and runtime
support must be qualified separately. Recheck the current
[ROCm compatibility matrix](https://rocm.docs.amd.com/en/latest/compatibility/compatibility-matrix.html),
[rocWMMA targets](https://rocm.docs.amd.com/projects/rocWMMA/en/latest/api-reference/api-reference-guide.html)
and [RDNA 3 matrix instructions](https://gpuopen.com/learn/wmma_on_rdna3/)
before choosing an implementation for that APU. Neither unsupported ROCm nor a
missing OpenCL platform rules out an available native Vulkan route.

Runtime capabilities govern the test, not a processor-name preset. Preserve
affinity/quota-aware `W=2*H`, explicit allocations, actual SIMD dispatch and
bounded memory admission. Charge APU shared storage once by ownership while
accounting for concurrent CPU/GPU access and memory-bandwidth contention.
Independent CPU and integrated-GPU phase timings do not establish their combined
service. Record compiler, native libraries, device architecture, precision,
workspace, physical/shared memory and relevant power configuration.

Report each accelerated result as executed, an explicit arithmetic fallback,
unavailable, or unmeasured. A CUDA request cannot succeed through CPU execution;
an FFT fallback cannot count as an FP16/INT8 matrix result. Check actual matrix
call/work counters and fallback reasons. Kernel dispatch evidence and elapsed
cost are separate from instruction-level utilization and sustained capacity.

### Automatic GPU backend used by the GUI

The GUI GPU toggle and native probe `--backend gpu` use the same C++ automatic
factory. It tries the compatible automatic CUDA receiver first when CUDA is
compiled and a usable discrete CUDA device can be initialized. If CUDA is
unavailable or initialization fails, it tries a compatible physical Vulkan GPU.
On the SM 12.0 class of a Vulkan build with the OpenCL module, that route
runs the dense FP4 search, resident fine statistics, segmented timing and the
signed-lag gain rank on the device
([route table](triad-gpu-optimization.md#what-automatic-selection-runs)).
Vulkan automatic selection prefers a discrete GPU, then the candidate with more
device-local memory. It accepts only physical integrated or discrete GPUs that
meet runtime, queue, workgroup, coherent-memory and workspace requirements.
There is no CPU fallback: if neither device path initializes, GPU reception is
unavailable and the session/probe reports that failure. A selected device is
not proof that GPU work completed. Receipts distinguish the requested `gpu`
selector, actual `cuda`/`vulkan` device, selection reason, stage routing,
arithmetic and completed device-work counters.

Automatic CUDA retains the full FFT search algorithm, using guarded native
half-cuFFT through NFFT=2^20 for qualified SM89/SM120 broad searches and FP32
FFT fallback under work-volume, arrival, conditioning and workspace guards; the
exact-device chirp-Z route remains limited to its supported, profitable
single-arrival geometry while evaluating the complete public frequency set.
The FP16/INT8 lag-matrix route is separate. Automatic INT8 is qualified as a
bounded coarse-speed candidate when padded matrix cost is at most 30 paired-FFT
row stages, there is one complete grouping and one tap, K≤8192, F=8–256, at
least 1664 main complex rows, tile width at least 26, and A≥32 with shared
cuBLASLt state. The main-row floor avoids packing-heavy small batches. The full
rectangle must be admitted before dispatch; otherwise the full FFT is retained.
Post-dispatch arithmetic or CUDA faults fail closed before batch publication;
they do not retry through host unquantized data. The bounded receiver results
show GPU- and geometry-dependent mixed-service tradeoffs, not a universal
whole-receiver speedup. See [current qualification and limits](validation.md#current-cuda-precision-and-tensor-dispatch).
Neither matrix type is an INT8 FFT.

For eligible broad changing-channel searches on SM120, Automatic also batches
the segmented inverse transforms with FP32 cuFFT and keeps lag ranking and
frequency tracking on the device. Check the segmented session, inverse-FFT
and resource-fallback counters in the native receipt. The transform sizes and
workspace conditions for this route are documented in the
[precision guide](gpu-precision-controls.md#current-implementation).
The Vulkan form of this search (VkFFT, for the Blackwell Vulkan/OpenCL route)
is qualified on a full RTX PRO 6000: automatic selection admits it only on
the SM 12.0 GPU that the OpenCL NVFP4 route identifies, where it cut the
72 Hz/5× control's segmented stage about eightfold
([qualification](validation.md#blackwell-qualification-of-the-offload-routes--20-november-2026)).
Other NVIDIA generations keep the native scorer.

The current automatic GUI routes fine work to native CPU only for at most 1024
public block rows, at most 40 projected modes, one tap, AVX2, and at least 26
admitted workers. Sampled 750- and 1023-row fine clears were about 4–6× faster
on CPU than GPU. Other shapes keep CUDA fine processing. This scoped stage route
does not change arithmetic precision or prove every CUDA geometry benefits.
Vulkan fallback keeps its own precision and stage receipts. On
devices without shader FP64 or shader INT64, Vulkan can run FP32 FFT/product
work with Q64 phase-step constants and 32-bit shader phase reduction, then use
host FP64 scoring. This compatibility route performs real Vulkan transform or
direct-product work; host scoring is separately recorded and must not be
presented as GPU score arithmetic. The Intel UHD 630 implementation target is
this feature-compatible route. Its phase/scoring path was exercised on another
physical Vulkan GPU, not an Intel device, so UHD 630 runtime, driver, memory and
throughput qualification remain open.

Explicit `--backend cuda` and `--backend vulkan` probes remain pinned to the
requested backend and report unavailable when it cannot execute. `--backend gpu`
measures the same backend choice as the GUI; automatic selection may use either
actual backend and the receipt must name it. Strict accelerator checks require
completed CUDA or Vulkan work, including the valid Vulkan host-scored partition;
device enumeration, readiness, or CPU-only fallback cannot pass. CUDA device
memory admission, Vulkan tile sizing and workspace limits may bound batch width,
but must preserve every public frequency and arrival hypothesis. Automatic GUI
Vulkan discovers a shared device budget after runtime headroom and grants shared
leases per coarse-session owner; explicit pinned Vulkan probes retain their
configured per-owner limit. Receipts distinguish current/peak shared leases and
peak owner lease. If the minimum admissible geometry does not fit, its coarse
stage routes to native and increments the `native-vulkan-workspace` fallback
count; it is never represented as GPU-scored work. The bounded Radeon
qualification now covers a >256 MiB component and one matched full-public-slot
active/noise pair (3.4107 GB peak against a 4.2 GB shared workspace) with
matching CPU bit/null decisions and fine work. This single pair does not qualify
complete-message capacity; see the [current GUI integration results](validation.md#nvidia-and-intel-gpu-toggle-integration).
Insufficient workspace, device allocation failure or execution failure is an
explicit error, not permission to drop hypotheses or claim CPU service as GPU
execution. Comparisons retain the full `W=2*H` software-worker budget for other
receiver stages and preserve the computational-ceiling and proportional
sensitivity/cost contract above.

The 11 November 2026 bounded automatic-GUI timing checkpoint ran on a full RTX
PRO 6000 Blackwell with an earlier fine-routing guard of at most 512 rows and
at least 32 admitted workers. That checkpoint improved the broad 25-slot stream from
8.2028 s to 1.3200 s (6.21×) and the eight-commit ready-input interval from
2.6703 s to 0.36386 s (7.34×). On the long-transform stratum it was 0.56% slower
for the full stream, 1.33% slower in the ready interval and 2.27% slower on the
fresh five-slot holdout. These are bounded paired service comparisons, not a
sustained capacity qualification or a matched timing of the current 1024-row /
26-worker envelope; details, resource costs and the historical/current boundary
are in the [validation record](validation.md#nvidia-and-intel-gpu-toggle-integration).
Later headless `--backend gpu` checks exercised the GUI's shared native factory
on an actual RTX 4090 and full RTX PRO 6000 Blackwell, including bounded large
slots, unsuccessful Helper searches and ready-backlog intervals; see the
[current overlap qualification](validation.md#current-receiver-overlap-qualification).
That evidence does not qualify interactive GUI/audio hardware or sustained
capacity. Current-path RTX 5090 qualification remains open, and Intel UHD 630
still has no available test host. Historical matrix-component results remain
scoped to their source and fixtures.

Default-selection experiments follow the
[automatic-mode computational-ceiling contract](gpu-precision-controls.md#automatic-mode-prioritizes-computational-ceiling).
Prioritize challenging-case complete service and workspace capacity; a neutral
easy-case result or a fixture's FP64 score tolerance does not settle adoption.
Keep existing fixture-specific regression/forecast gates distinct from that
receiver sensitivity/cost decision and preserve their original outcomes.

Use the existing native component and receiver tests hierarchically: cheap
capability/numerical checks first, then a fixed small set of matched component
shapes, then affected complete receiver strata. Vary frequency/arrival extent,
observation length, ready batch size and workspace in predeclared comparisons.
Include Helper acquisition that narrows DATA search and unsuccessful/absent
Helper cases that retain the broad search. Smaller memory budgets may change
tiling, never public geometry or hypothesis coverage. Compare preparation,
packing, transfer, synchronization, peak selection, fine work and finish before
changing a default; keep fresh-owner and resident timings distinct. The
[stage-specific precision contract](gpu-precision-controls.md#precision-opportunities-by-stage)
distinguishes current matrix operations from prospective Tensor Core FFT work.

### Local Radeon Vulkan processing

`DATAPUMP_TRIAD_VULKAN` adds an optional in-process C++ backend using pinned
VkFFT and glslang. It accelerates the complete filtered DATA frequency-search
grid and exact arrival-peak selection. Native C++ retains FIR channel isolation,
Helper acquisition, template generation, lag-group search, the compact
tight-clock FP64 class and fine tracking. Automatic mode on this device also
keeps the changing-channel segmented timing search native. The probe's
`--vulkan-segmented-timing device` runs it on the GPU for qualification.
The explicit `--vulkan-gain-rank`, `--vulkan-drift` and
`--vulkan-varying-fine` `device` routes also run on RADV and match native
within their exactness classes; automatic selection keeps those stages native
there ([fine-stage ports](triad-gpu-optimization.md#fine-stage-device-ports)).
The public route chooser is unchanged;
`native-lag-groups` and `compact-tight-clock-fp64` are explicit native routes.
A GPU device or allocation failure is not permission to substitute CPU work.
`--require-accelerator on` requires actual Vulkan search work, so an otherwise
valid CPU-only route cannot become a GPU result. The shared native automatic
factory, headless probe and GUI's **GPU** checkbox expose the same selection for
live reception and simulation: CUDA is tried first when compiled and usable,
then a compatible physical Vulkan device. The GUI defaults to GPU when the
selected device initializes and saves explicit settings as `--gpu yes|no`.
It initializes the device off the UI thread and retains one backend/cache per
settings generation across transmissions. Device failures appear in diagnostics,
and confirmed readiness is distinct from executed
accelerated search work. See the [shared control contract](gui-contract.md).

Use the [Vulkan build and test recipe](building.md#vulkan-and-opencl-gpu-builds)
and record the physical device, driver, features, source/build identity, full
work and per-stage routing. The local device is Cezanne `1002:1638`, reported by
Mesa as `AMD Radeon Graphics (RADV RENOIR)`; reject `llvmpipe` and other CPU
Vulkan devices for GPU qualification. Runtime enumeration, numerical correctness
and elapsed speedup are separate gates. See [current evidence](validation.md#local-radeon-vulkan-backend).

An APU's host-visible/device-local allocations use shared system RAM. Automatic
GUI admission discovers a bounded shared device budget from available physical
memory after runtime headroom, then grants shared leases per coarse-session
owner. Charge that shared budget to host admission along with FFT scratch/plans
and separate host staging/metadata. Keep each lease until submitted work
completes, including cancellation. Coherent mappings still require correct
GPU-to-host synchronization; they do not establish free transfers or zero-copy
performance. Device plans and work buffers remain private to each coarse session.
A backend-owned cache may retain at most 16 serialized VkFFT programs and
8 MiB of payload, with a separate 64 KiB metadata reservation, and 20 SPIR-V
shaders in 160 KiB with 8 KiB of metadata. Only a backend that can serve a
fine-stage family route on the device (an explicit device route, or a family
qualified for automatic selection on that device class) raises this to 48
programs in 64 MiB and 64 shaders in 512 KiB with 16 KiB of metadata. The
bound is a persistent host-memory charge, in the stream's fixed reservation
and again in each owner's DSP lease, including periods with no live coarse
owner; it is not uncharged GPU storage. Automatic GUI admission reports
`workspace_scope=backend_shared`: one device budget is shared across concurrent
coarse-session owners through explicit leases. Pinned/individual Vulkan backends
report `workspace_scope=per_coarse_session`, where the configured limit applies
to each owner. Use `vulkan_leased_bytes` and `vulkan_peak_leased_bytes` for
aggregate lease accounting, `vulkan_peak_owner_lease_bytes` for the largest
single owner lease, and `vulkan_active_sessions` for live owners. Do not compare
a valid multi-owner aggregate directly to one owner's lease. A dense OpenCL
coarse session allocates nothing from the Vulkan allocator. It reports its
quoted device bytes as an owner lease in both scopes, bounded by the shared
budget or by the pinned per-session limit. Preserve the full native
`W=2*H` worker budget for remaining work and compare against that budget, not a
single-thread CPU reference.

After the device correctness checks, run the compiled comparison directly:

```sh
./build/dev-vulkan/test_triad_vulkan --plan
./build/dev-vulkan/test_triad_vulkan --benchmark > local-evidence/amd-igpu-comparison.jsonl
./build/dev-vulkan/test_triad_vulkan --plan-wide
./build/dev-vulkan/test_triad_vulkan --benchmark-wide > local-evidence/amd-igpu-wide-comparison.jsonl
```

The plan must confirm the unchanged frequency route at the full detected worker
budget. Its fixed public geometry uses 600 Hz samples, inner rate 36, four added
symbols, 0.1-second bits, ±400 ppm clock span, two rays with 0.0145-second delay
and 1.25 Hz Doppler, arrival interval `[-0.1,0.1]` seconds and frequency interval
`[-0.2,0.2]` Hz. It retains 78 workspaces and every planned frequency tile.
The separate, predeclared `--plan-wide` / `--benchmark-wide` case changes the
public frequency interval to `[-2,2]` Hz while retaining the same input. Keep its
derived projection/search geometry and results distinct; it does not replace a
slower original case.

One first-use pair is reported separately, followed by exactly three alternating
CPU/Vulkan pairs under a 120-second comparison deadline per selected geometry.
The CPU control explicitly uses FP64; comparison against automatic CPU arithmetic
is a separate declared question below.
Context creation is separate; session preparation, search, selection and complete
owner lifetime including teardown are timed. Each new session still creates its
private plans and buffers, loading retained serialized programs when applicable.
Measured warm looks require positive program-cache hits and zero misses; first
compilation cannot be silently removed from the first-use result. Report planning,
shader compilation and submitted-work wall time separately; these diagnostics
overlap the complete phase and are not extra additive costs. The comparison
binds source/build/fixture identity and identical input/geometry hashes,
requires exact coordinates and work, and retains the `3e-6` score gate. This is
a small descriptive comparison, not a sustained backlog or whole-receiver pass.
Do not expand sampling or alter public geometry after seeing a timing result.

The [source-bound 5650U result](validation.md#local-radeon-vulkan-backend) is
1.269× warm complete coarse-phase speedup on the nine-tile wide case
(524.061 → 412.809 ms), while the one-tile narrow case remains 39.6% slower
(77.117 → 107.629 ms). This historical comparison uses the earlier FP64 CPU
reference; it does not qualify a speedup over the new automatic CPU policy.
Both include remaining CPU preparation and teardown at
`H=12/W=24`; neither is whole-receiver or sustained-backlog qualification.
Retain the separate first-use compilation costs and measured memory charges.

### Native CPU arithmetic comparison

The operating [automatic CPU policy](search-arithmetic.md) can use qualified
post-filter Q15 spectral products with FP32 FFTs or FP32 products/FFTs, while
retaining double-precision conditioning, coordinates, scores and fine state. The
probe's `--native-coarse-precision automatic|fp32|fp64|q15` records the requested
policy in runtime identity and actual selection/reason/scales in work receipts.
With Helper Off, automatic CPU mode can select the exact-source FP64 chirp-Z
route when the public-geometry cost estimate favors it by at least fourfold.
For multiple rays or arrivals, the lag route must fit the existing complete
frequency-route workspace quote. Explicit FP32, FP64 and Q15 retain their
frequency comparators on eligible geometry.
The normal GUI's GPU Default setting can also choose native chirp-Z for a
qualified Radeon/public-geometry and worker-adjusted crossover; a strict
accelerator probe or explicit GPU precision still requires device work. Do not
interpret a hybrid/native receipt as actual GPU scoring or a GPU speedup.
Explicit Q15 rejects unsupported geometry; explicit FP64 is the CPU reference.
Keep policies matched for ordinary regression baselines; a precision comparison
explicitly declares the difference. See the operating guide for current hardware
and geometry bounds and the distinction between Q15 products and an integer FFT.

Longer bits refine the full oscillator and declared common-offset grid at a
step of at most a quarter cycle over the rendered source. Coarse geometry
quotes can now count grids past the previous 65,536-point limit without
allocating per-frequency arrays. Every point and retained peak still has a
workspace charge. The exact chirp-Z work scales with the padded convolution
length and the number of arrival, ray and workspace combinations. A wide
arrival prior can still favor the frequency FFT route. Capacity evidence
requires actual complete service for the declared geometry and route.

The signed timing proposer now adds direct-ray accumulation over the full
current aperture, sharing the original sampled two-ray work. Its planner
reports `configuration.signed_gain_rank_plan`; runtime receipts distinguish
available, sampled and common-support scored blocks. The complete transform
bound includes both old sampled work and all additional direct blocks. A
fixed stage cap previously prevented longer bits from supplying more timing
evidence in a demonstrated weak Each 65% case. The new work remains subject
to exact workspace, checked operation counts, `W` and cancellation; it is not
constant-cost search at arbitrary clock age. For the same 696.8-second GUI
waveform, plan-only slot indices 1 / 12 / 48 quote approximately
8.500 / 32.894 / 148.838 billion FFT row-stages and retain all
6,984 / 7,032 / 7,187 projected blocks. These are work bounds, not FLOP counts
or receiver throughput measurements. Previous sampled-rank timings do not
calibrate this complete work. See the
[source-bound replays and limits](validation.md#ordinary-duration-and-weak-channel-follow-through).

For each arrival the chirp-Z transform evaluates the windowed template
correlations on the same frequency grid by padded convolution. The omitted
output chirp and arrival phase are common to all rays at each frequency, so
the joint Hermitian score cancels them in exact arithmetic. The two numerical
routes can still differ by rounding. See the original
[chirp-Z derivation](https://web.ece.ucsb.edu/Faculty/Rabiner/ece259/Reprints/015_czt.pdf).

After relevant numerical checks, the optional compiled test target provides two
fixed CPU-only comparisons without creating a Vulkan device:

```sh
./build/dev-vulkan/test_triad_vulkan --benchmark-cpu-precision > local-evidence/cpu-precision.jsonl
./build/dev-vulkan/test_triad_vulkan --benchmark-cpu-precision-wide > local-evidence/cpu-precision-wide.jsonl
```

Each uses the same declared narrow or wide geometry above, full `W=2*H`, one
separate first-use pair and three alternating explicit-FP64/automatic pairs
under a 120-second cap. These fixed two-ray fixtures exercise automatic FP32
against FP64, not the single-ray Q15 route. Input, template-bank conditioning,
public work and exact candidate coordinates must agree; the fixture retains its
original `3e-6` score diagnostic. That fixed numerical comparison does not by
itself qualify or reject a different Q15 geometry under the user's proportional
sensitivity-versus-computation policy. Report actual arithmetic and any FP64
exclusion; an automatic request on an unqualified CPU is not an FP32
measurement. Timings include preparation through owner teardown. Compare against
the unchanged combined FP64 preparation schedule; additional control-only
dispatches would bias the result. These are complete coarse-phase comparisons,
not whole-receiver capacity or backlog tests.

### Radeon arithmetic ceilings

The 5650U has useful vector arithmetic without the matrix hardware of newer
AMD architectures. AMD lists seven graphics compute units at up to 1.8 GHz;
GCN supplies 64 shader lanes per compute unit. Counting one FMA as two operations
gives these conditional peaks:

| Arithmetic | Derived peak at 1.8 GHz | Meaning |
| --- | --- | --- |
| FP32 vector FMA | `7 × 64 × 2 × 1.8 = 1.6128 TFLOPS` | Ideal compute throughput; not sustained modem service. |
| Packed FP16 | `2 × 1.6128 = 3.2256 TFLOPS` | Requires actual packed half arithmetic and numerical qualification. |
| INT8 dot/matrix | No additional peak claimed | LLVM's `gfx90c` lacks the accelerated dot/matrix feature sets; an integer shader type or emulated dot extension is insufficient. |

See [AMD's processor specifications](https://www.amd.com/en/support/downloads/drivers.html/processors/ryzen-pro/ryzen-pro-5000-series/amd-ryzen-5-pro-5650u.html),
[GCN/Vega arithmetic organization](https://ir.amd.com/news-events/press-releases/detail/744/vega-amds-new-graphics-architecture-for-virtually-unlimited-workloads),
[packed FP16 guidance](https://gpuopen.com/learn/first-steps-implementing-fp16/)
and [LLVM's GFX9/gfx90c feature definitions](https://github.com/llvm/llvm-project/blob/release/19.x/llvm/lib/Target/AMDGPU/AMDGPU.td#L1245).
Do not apply CDNA matrix or RDNA 3 WMMA rates to this Vega-class APU. No numeric
FP64 peak is claimed without an applicable exact-device source.

For six Zen 3 physical CPU cores at a common assumed clock `f` GHz, two 256-bit
FMA pipelines give ideal CPU peaks of `192*f` GFLOPS FP32 and `96*f` GFLOPS FP64.
SMT does not double the physical FMA units. Against ideal CPU FP32, the GPU
arithmetic ratios are `8.4/f` for FP32 and `16.8/f` for packed FP16: at an
illustrative, unmeasured 3 GHz, **2.8× and 5.6×**. Comparing to CPU FP64 doubles
those ratios but changes numerical precision. See the
[Zen 3 scheduling model](https://github.com/llvm/llvm-project/blob/main/llvm/lib/Target/X86/X86ScheduleZnver3.td#L164).
These are instruction/clock bounds, not predicted application speedups.

Shared-memory bandwidth and unaffected receiver work impose further limits.
If the machine has two 64-bit DDR4-3200 channels, their ideal 51.2 GB/s would
require about 31.5 FLOP per transferred byte to feed the FP32 peak, before
CPU/display contention. That is a conditional memory example, not a measurement
of this machine's channels or bandwidth. For a measured CPU total `T`, let `U`
be the work outside the accelerated phase. Even a zero-time accelerated phase
cannot exceed `T/U` speedup without changing or overlapping that remaining work.
A more useful optimistic GPU time bound adds to `U` the larger of eligible
operation count divided by arithmetic peak and unavoidable bytes divided by
available bandwidth, plus necessary synchronization/setup. Use the measured
phase boundaries and operation mix; do not infer a receiver speedup from FLOPS.
Recompute these bounds when a candidate changes the algorithm, operation or
byte counts, previously unaffected work, or overlap. A bottleneck in the
measured implementation leaves the best attainable service under those changes
unresolved. [Interpreting future performance and utilization](triad-gpu-optimization.md#interpreting-future-performance-and-utilization).

For the earlier FP64 CPU three-look measurements, making only the recorded `search`
stage free would bound complete coarse-phase speedup at **1.356× narrow** and
**7.990× wide**. This leaves measured preparation, selection and teardown
unchanged and assumes no new overlap. It is a deliberately limited stage bound,
not a feasible GPU forecast or a whole-modem ceiling. The measured wide result
is 1.269×; packed FP16 arithmetic is not executed by this implementation.

VkFFT's half option stores FP16 data but computes in FP32. It therefore does
not qualify the packed-FP16 arithmetic peak. A separate contraction using actual
`v_pk_*_f16` instructions would need numerical and complete-cost checks; mixed
FP16 inputs with FP32 operations also do not imply twice-rate arithmetic. See
the [precision boundary](gpu-precision-controls.md#vulkan-on-vega-integrated-graphics)
and [VkFFT implementation description](https://github.com/DTolm/VkFFT/tree/v1.3.4).

### Bounded native component comparisons

After the [native CUDA build and correctness checks](building.md#ci-sanitizers-and-release-validation),
use the existing abbreviated entry point for a predeclared component comparison:

```sh
python3 tools/triad_abbreviated.py \
  --probe build/triad-cuda/triad_receiver_probe \
  --component-probe build/triad-cuda/test_triad_tensor \
  --device cuda --components all --matrix-case 0 \
  --device-workspace-mib 2048 --benchmark-deadline-ms 300000 \
  --output local-evidence/triad-cuda-components.json
```

Select `fp16`, `int8`, `peaks`, or `all` before measurement. The default component
executable is `test_triad_tensor` beside the supplied receiver probe. Components
use visible CUDA device zero; set `CUDA_VISIBLE_DEVICES` before launch to select
another physical device. CPU execution is rejected for this mode. On a Ryzen
system without the CUDA backend, use the ordinary CPU regression/capacity entry
points or the separate Vulkan recipe. CUDA matrix mode is not a Vulkan test.

The two matrix cases fix `(samples, frequencies, arrivals, workspaces)` at
`(769,129,65,33)` or `(2048,65,64,32)`, each with two taps. They are geometry
choices, not hardware presets. `--matrix-case` defaults to zero and cannot be
used with `--components peaks`. The peak fixture keeps its complete
`(8989,32,10553,78)` geometry and a 32,768-row FFT. Explicit component workspace
is exact, from 1–65,536 MiB; `peaks` and `all` require 2,048 MiB for that fixed
fixture. A shape which cannot fit fails rather than silently reducing its
search. Use a separate, predeclared matrix-only comparison to study another
workspace bound.

`datapump.triad.native-components.v1` is separate from receiver regression and
CPU capacity schemas. It binds receiver and component executable hashes,
compiled production/build identity, exact fixture source, runtime/device and
input fingerprints. A cheap `test_triad_tensor --component-describe` (add
`--cuda` for CUDA) emits identity without numerical DSP work; it is not a
performance result. The receiver's `describe` also reports the actual
`cpu_fft_kernel` dispatch, so a CPU model name alone cannot imply SIMD execution.

Each selected component uses three alternating paired looks with frozen
numerical/work checks. One matrix comparison performs 14 scoring operations,
including its checks and fresh/resident observations; the peak comparison
performs eight. `all` permits at most three benchmark calls plus two identity
calls under one wall deadline, including process/control overhead, with no
retry or timing-driven expansion. The wrapper rejects changed inputs, runtime,
geometry, missing work, unsupported matrix fallback and invalid packed values.
The peak comparison preserves full FFT/score work and exact frontier semantics.

Fresh-owner timings include preparation and first search on an initialized
device, exclude teardown, and remain separate from resident timings. The report
provides descriptive paired ratios and intervals; `component_checks_passed`
does not mean a speedup, relative-commit regression pass, Tensor Core instruction
utilization, complete receiver capacity or CPU forecast. Full receiver tests
still cover Helper acquisition, broad fallback, fine processing and physical
completion. Regression/manual selectors cannot be mixed into component mode.

### Code placement and x87 rounding-mode switches

Probe binaries with equal compile options and equal simulator objects ran the
unchanged single-threaded simulator up to 40% apart on the Blackwell host.
The x87 control word most likely explains it. A baseline x86-64 build loads
that word twice (`fldcw`), to set and restore the rounding mode, around every inline
`std::floor` or `std::ceil` of a `long double` and around every conversion of
a `long double` to an integer. A core follows the control word cheaply for
only a few such instructions at a time. A loop that rotates through more of
them pays a pipeline flush for most, and which ones pay depends on the
addresses the linker gave them.

On the Ryzen 5 PRO 5650U with GNU 14.2 at `-O2`, this is the time per call of
one of `n` separate functions called in rotation, over two runs:

| Each function performs | n = 1–4 (ns) | n = 12–32 (ns) |
| --- | ---: | ---: |
| x87 arithmetic only | 10–12 | 10–12 |
| `floor` | 10–11 | 35–69 |
| `floor` in half, integer truncation in the others | 11–20 | 58–76 |
| `floor`, `ceil` and truncation in thirds | 11–12 | 53–92 |

The step arrives at six or eight functions. The number of different rounding
modes does not matter and the number of switch instructions does. One switch
pair is free in a small loop and costs 25–80 ns in a large one.

The simulator committed at `c02b726e` has about 450 switch instructions in its
four objects. Counted by instrumenting its assembly, it executes 175 for each
received sample of the severe capture: 118 in the channel and 60 for each
source sample in the pattern source. Inside the probe, `BoundedRandomSpread::at` with its eight switches
took 110–280 ns per call against 52 ns alone, each including its timer, and
moved by more than a factor of two when unrelated instructions were added
elsewhere in the object. Compiling that one object with `-msse3`, which converts with
`fisttp` and leaves 80 of its 206 switches, brought the call to 61–91 ns and
the slot down 13% with an identical capture.

The Blackwell receipts fit the same cause. Simulator seconds of three
binaries with equal simulator objects:

| Capture | Reference probe | Earlier candidate builds | Final candidate |
| --- | ---: | ---: | ---: |
| Severe | 6.0–6.3 | 4.0–4.6 | 4.8–4.9 |
| Quiet, pattern source idle | 3.7–3.9 | 3.3–3.5 | 4.0–4.2 |
| Stable | 4.1–4.5 | 2.3–2.8 | 2.5–2.9 |

Against the earlier candidate builds the reference probe lost 1.7–1.8 s on
the two captures that evaluate the pattern source and 0.3 s on the quiet
one. That is about 1.6 µs per source
sample, in code that executed 60 switches per sample: 53 ns per pair, inside
the range measured above. No run on that host has tested the
explanation directly.

Code that runs once per sample now uses the forms in
[`triad_coordinate.hpp`](https://github.com/mirage335-colossus/pumpModem/blob/3493d4fc6c30749ec881cd23db03bbe30159f198/src/triad_coordinate.hpp). They return exactly
the standard values without writing the control word. The changed channel
executes 44 switches in a whole slot, all in its construction. The pattern
source executed 478 for the severe slot's signal, 388 of them in its chip
lookup, which the [receiver change](validation.md#receiver-host-rounding-mode-switches--20-november-2026)
also converts. On the 5650U the `c02b726e` simulator took
4.62–5.06 s for the severe slot over five link layouts and the changed one
2.69–2.72 s over seven. This processor did not reproduce a 40% difference:
its `c02b726e` code was slow in every layout tried.
[Simulator changes and their limits](channel-models.md#stream-evaluation-workers-and-capture-identity) ·
[measurements](validation.md#simulator-throughput-and-capture-identity--20-november-2026).

- Use those forms for `long double` coordinates in any loop over samples or
  search points. `double` rounding and conversion do not switch.
- When two binaries built from the same objects differ in one stage, count
  `fldcw` in that stage's functions with `objdump -d` before looking for
  another cause. The count includes cold fallback paths.
- The receiver uses those forms once per rendered point, chip or
  interpolated row: `PatternSource::render_bank_impl`,
  `PatternSource::Impl::chip` and the coarse `cubic` interpolant. Its
  basis object's tile-address map uses them once per candidate and tap.
  With the inline forms that map took 0.023–0.024 s per slot in one build
  and 0.036–0.044 s in another.
  [Record](triad-gpu-optimization.md#host-time-without-a-device).
  The source side uses them too: the Helper Carrier's mixing once per sample,
  and its power reference and the FHSS data power reference once per node.
  `Impl::chip` also serves the simulator's pattern source.
- Sites that run once per tile, workspace column, plan or slot keep the
  standard forms, such as the edge correction of a mapped coarse column.
  One CPU-backend slot of the severe capture executed 222.5 million switches
  in the pattern-source object and 700.4 million in the coarse object before
  the change, and 13,450 and 354 after it. The objects contain at least as
  many switch instructions as before, because every form keeps the standard
  one as a cold fallback: count executed switches, not instructions. To count
  them, compile the objects to assembly, add a counter increment that keeps
  the flags and the red zone before each `fldcw`, and link those objects
  ahead of the build tree's libraries.
- On the 5650U the normally linked probes ran the slot equally fast before
  and after the change; that link placed the old code well. Linked behind
  padding that moved it by 1,536 and 3,072 bytes, the old coarse stage took
  9% and 15% longer at 24 workers, and the changed one stayed within 2.2%.
  The change removes a placement-dependent cost; it does not speed up a
  well-placed slot here. It remains an untested candidate for the 5–21%
  difference of the Vulkan FFT coarse route between two binaries in the
  [dense coarse record](validation.md#blackwell-dense-fp4-coarse-search--20-november-2026);
  a device run of this source would test it.
  [Measurements](validation.md#receiver-host-rounding-mode-switches--20-november-2026).
- The mechanism is inferred from behaviour on one Zen 3 processor. No vendor
  description of it was found, and the Zen 5 host is covered only by the
  receipts above.
- Building for SSE3 would remove the conversion switches without source
  changes and leave those of `floor` and `ceil`. It raises the minimum
  processor of every binary, which is a [packaging decision](building.md).

### Paired timing and load gating

These rules serve CPU and GPU comparisons alike;
[the GPU method](triad-gpu-optimization.md#find-and-qualify-a-gpu-improvement)
adds the device-specific ones.

- **One binary.** Compare routes through one binary's options. Build any
  reference with the same toolchain on the same host: two binaries with
  equal simulator objects differed by about 40% in the simulator, and a
  5–21% Vulkan coarse difference persisted in a control build that restored
  the reference coarse-session source
  ([above](#code-placement-and-x87-rounding-mode-switches)).
- **Alternated pairs on identical inputs.** Reuse captures with
  `--capture-cache`. Predeclare the cells, pairs and decision rule before
  the runs, for example "established only if all three pairs agree in
  direction and the median moves by more than 3%". The rule follows the
  [automatic-mode contract](gpu-precision-controls.md#automatic-mode-prioritizes-computational-ceiling):
  judge on challenging cases and complete service, and do not let an
  easy-case loss veto. Record any deviation before the runs it affects.
- **Load gate (local).** Start a run only when `/proc/stat` shows less than
  0.75 CPUs of other work over about 1.5 s. Accept it only if the busy CPU
  time minus the child's own `RUSAGE_CHILDREN` time, over the wall time,
  stayed below 0.75 CPUs. About 1.6 is still usable for one-thread runs;
  desktop background alone is 0.3–0.6 on the 5650U. Never time beside
  builds, sanitizer runs or agent reviews: a five-agent read-only review
  held about 1.2 CPUs, and a 15 s test read 71 s beside a ThreadSanitizer
  run. Multi-GB allocations make the gate count kernel page zeroing, 1.3–1.5
  CPUs: pre-fault the tables before the timed section, or treat the run as
  indicative.
- **Decide on slot totals.** The drift and varying phase timers
  (`drift_{render,ridge,ridge_search,slope,exact}_seconds`,
  `varying_{projection,statistics,recursion}_seconds`,
  `varying_wait_seconds`) are lane-summed and inflated when lanes share
  hardware threads. Stage timers are wall spans, and a stage shift can come
  from the previous stage: a coarse-side change (a skipped finiteness scan
  and shared serial filter code, not split further) moved about 0.15 s into
  fine at four workers while the slot moved only 0.2–1.6%
  ([bisect](validation.md#gpu-offload-survey-and-gated-device-routes--20-november-2026)).
  In a bisect include a placebo
  variant: one unused `noinline` function in the suspect object moved the
  fine stage by 0.2–1.5%.
- **Section timers and samplers** where `perf` is unavailable: copy the
  object's source, add `__rdtsc()` accumulators between stages and link the
  object ahead of the build tree's libraries with the compile line from
  `ninja -t commands`. Compilers can move pure work across a timer, so
  adjacent sections blur. `gprof` misses time in shared `libm` and credits
  inlined code to its caller. Thread states come from
  `/proc/<pid>/task/*/stat`, and repeated
  `gdb -p <pid> -batch -ex 'thread apply all bt 3'` samples give top frames.
- **Shapes no local slot reaches.** Copy the hot loop verbatim into a
  microbenchmark at production geometry with the project's flags
  (`-O3 -ffp-contract=off -fno-fast-math`), check bitwise equality against
  the old loop, and time one thread and N lanes with their own tables. Six
  lanes saturated the 5650U's DRAM at about 17.5 GB/s and hid most of a
  loop interchange's gain. Example: the
  [HF ridge benchmark](validation.md#fine-stage-device-routes-and-exact-cpu-stages--21-november-2026).
- **On a pod.** Pod CPUs differ between rentals: EPYC 9355 and EPYC 9335
  with 13.6-CPU quotas, EPYC 9554 and EPYC 9555 with 27.2, and Xeon 6952P
  with 40.8. Native per-thread rates differed about 2–6× for 16,384-point
  signed-lag ranks and 1.3–3.2× for 200-row varying blocks between 13-CPU
  allocations and 27-CPU quotas, so compare only within one run and never
  use pod rates as local costs. Record whether a run used the whole quota or an
  affinity-restricted allocation inside it. The probe's default `W` is
  twice the quota's whole CPUs (the floor of quota over period, at least
  one); size memory limits for it.
- **HF-scale slots.** Do not rerun them routinely. Extrapolate by fixed
  geometry from component timings and one moderate holdout, and record the
  assumptions and provenance.

## Relative regression harness

Run cheap native correctness checks before a declared timing comparison:

```sh
./build.sh test triad
python3 tools/triad_abbreviated.py \
  --probe build/dev/triad_receiver_probe --device cpu \
  --output local-evidence/triad-abbreviated.json
```

For a comparison, add `--baseline previous-native.json`. The
`datapump.triad.native-regression.v2` schema binds native input observations,
geometry, allocation, runtime, source and binary identity. Source may differ for
a declared candidate/reference comparison; the work and environment must remain
applicable. Saved v1 and old Python reports are rejected. The current driver
measures both reference and candidate binaries using their existing native
commands; this schema change does not grant a CI baseline-transition exception.
A report without a comparison may establish a baseline; that is not a
relative-regression pass.

Active and noise strata measure actual native slot, coarse, fine and audio
frontend work, giving eight phase/stratum combinations. A ninth `native_stream`
measurement uses the native `message` command: one fresh five-window `DDDQQ`
replay must decode bits `001` as `e` and complete after two scored quiet slots.
A one-unit preflight must pass before statistical looks. Stream batches sum
the fresh calls' `receiver_service` time, including receiver construction,
ingress/backpressure, spool reads/hash, drain and destruction. Process startup,
profile preparation, simulation, audio projection and the separate incomplete-EOF
control are outside that service phase but count toward the overall run budget.
This short mixed stream does not establish sustained backlog throughput.

Every active/noise batch unit is also a fresh native process executing
`regression --units 1`; the driver sums its native phase times. This measures
the first scored slot in a fresh process, not a fully cold GPU device or
steady-state service. Earlier same-process v2 reports have a different policy
and are rejected. Mixing the first and subsequent slot costs failed the GPU
fixed-geometry model gate; extra observations are not a repair for that mixture.

A Helper-enabled `regression` unit takes the lease that overlaps Helper
acquisition with coarse preparation when local memory allows, as stream
admission does. Its coarse time then contains the Helper interval and its score
reports `helper_overlapped`. `--helper-overlap off` scores the same slot in
sequence for a matched comparison. The harness's own fixtures have no Helper.

Each measurement uses bounded 1/2/4-unit batches and sequential looks at 3, 5
and 9 observations. The four-unit holdout checks the fixed-geometry repeated-unit
model. `--target-units` changes only the conditional projection, not the work
budget. The measured model-error allowance does not disappear with repetition.
The current policy uses a 30% material-slowdown threshold and separate model and
uncertainty gates. An inconclusive interval is not a pass.

`--threads`, `--slot-owners` and `--workspace-mib` preserve explicit native limits;
omitted workers use `2*H`. `--deadline-ms` and `--max-samples` bound each native
call. `--benchmark-deadline-ms` defaults to 300,000 ms and includes all subprocess
and excluded service work; exhaustion retains the partial report as incomplete.
The explicit sample cap must admit the complete five-window message (below
600,000 samples); the driver never raises a user cap to make a GPU run pass.
Unsupported or incomplete native work remains explicit in the report.
These measurements do not establish communication sensitivity, whole-case
real-time capacity or physical-device reception.

## Choosing compute for HF sensitivity trials

The 18 November severe-HF trials illustrate how to investigate an apparently idle
GPU. On an early build, the 1,797.6 s hopping bit spent 678 of 1,022 receiver
seconds in CPU varying-channel coarse search despite other stages running on CUDA.
After eligible segmented search moved to the full RTX PRO 6000 Blackwell Server
Edition, matched complete-slot tests improved 2.38× and 3.74×. The separately
tested FP16 Tensor Core inverse, including its packing and reordering, took
1.87–4.01 times the FP32 cuFFT time on the tested full and tail batches.
It demonstrated a Tensor Core formulation of those inverses. Its measured
disadvantage applies to that implementation, device and geometry. Further
factorizations, fusion and batching remain candidates for qualification.
Use stage timings and executed counters to choose the kernel for the actual
geometry. [Matched receiver measurements](validation.md#blackwell-receiver-trials-at-2-mw)
and [Tensor Core operator measurements](triad-gpu-optimization.md#hardware-and-library-dispatch).

Independent seeds, power points and channel models can also run on CPU-only
hosts. Time a representative capture and slot before distributing the remaining
trials. One 32-vCPU EPYC 9575F allocation reached its 480 s limit generating
a capture. The OS reported about 599 MHz on its serving vCPU in four samples.
On a 32-vCPU EPYC 4565P the identical binary generated that capture in 18.63 s
and scored it in 11.08 s. Treat simultaneous independent trials as batch
throughput. Assess a continuous receiver with one ordered stream on its target
hardware. [CPU-only comparison](validation.md#cpu-only-cloud-trials-at-2-mw).

Preflight host memory as well as device memory. The 17,205.6 s hopping case
quoted 204.57 GB of host workspace at H=27, W=54 against a 188 GB cgroup
limit. Setting CPU affinity to the 13 logical CPUs used by the paired trial
gave W=26 automatically. The 144.37 GB quote fit with all public hypotheses.
This was a scoped sensitivity measurement. Preserve the default full allocation
for capacity measurements. The campaign uploaded roughly 2 MB of source per
bundle and built against the remote runtime, with no persistent volume needed.
[Allocation and results](validation.md#bounded-2-mw-hf-fhss-investigation--18-november-2026).

## Run a native simulation on RunPod

One Pod with one GPU runs one complete receiver: separate receiver processes
sharing one device made each slot take 3.0 s against 0.45–0.81 s alone. A
CPU-only Pod can run the same simulation with the native CPU backend. Use extra Pods for independent
seeds, noise controls, channel laws or configurations when parallel completion
is worth the aggregate cost. The measured receiver has no cross-Pod
distribution of one public search or ordered message stream. Plan the
seeds, cutoff and comparison before renting. Account for overlapping Pods by
elapsed wall time and the sum of their concurrent rates under the applicable
authorization. Record provider identifiers, prices, account details and
cleanup receipts privately outside the checkout.

**Select the allocation.** In RunPod's Pods console choose the exact GPU
with count one, or the CPU type and vCPU count. The API exposes separate
GPU and CPU catalogues. Request GPU availability with
`include=AVAILABILITY&product=POD&count=1`. Recheck stock and the quoted
rate at deployment. The 5090 and 4090 are useful for compatibility tests.
Both require their own hardware receipts. A 32-vCPU/128 GB CPU allocation
can serve independent CPU tests, but the 144.37 GB host quote above already
exceeds even its nominal memory. One GPU's VRAM cannot cover that host
shortfall. [GPU catalogue](https://docs.runpod.io/api-reference-v2/catalog/list-gpu-types),
[CPU catalogue](https://docs.runpod.io/api-reference-v2/catalog/list-cpu-types)
and [Pod creation](https://docs.runpod.io/api-reference-v2/pods/create-a-pod).

**Transfer source.** Use a CUDA **development** image with an NVIDIA driver
compatible with the toolkit and a CUDA-enabled, C++11-ABI LibTorch on GPU
Pods. The November Gaussian trials used a full RTX PRO 6000 Blackwell
Server Edition, SM 12.0, driver 595.112.07, CUDA toolkit 12.8.93, Torch
2.9.1+cu128, GCC 13.3.0, CMake 3.28.3 and OpenSSL 3.0.13. The CPU runs
used Ubuntu 24.04 with C/C++ build tools, CMake and OpenSSL development
headers. Choose an SSH-enabled template, register the public key, then
read the direct TCP host and mapped port from the Pod's **Connect** panel.
Use full SSH for file transfer. The basic SSH proxy lacks SCP and SFTP.
Keep the SSH private key and the provider API key on the local machine.
[SSH over exposed TCP](https://docs.runpod.io/pods/configuration/use-ssh).

From the project root, set `POD_HOST` to the direct `user@host` and
`POD_PORT` to the mapped SSH port. Use a fresh local staging directory
and an unused remote job directory. Run these commands for a newly allocated Pod.

```sh
set -eu
stage=$(mktemp -d)
python3 tools/triad_gpu_bundle.py --output "$stage/source.tar.gz"
(cd "$stage" && sha256sum source.tar.gz > source.sha256)
ssh -p "$POD_PORT" "$POD_HOST" 'mkdir /workspace/robust-job'
scp -P "$POD_PORT" "$stage/source.tar.gz" "$stage/source.sha256" "$POD_HOST:/workspace/robust-job/"
ssh -p "$POD_PORT" "$POD_HOST"
```

The [bundler](https://github.com/mirage335-colossus/pumpModem/blob/3493d4fc6c30749ec881cd23db03bbe30159f198/tools/triad_gpu_bundle.py) includes CMake, native `src/`
and `include/`, selected probe tools and tests, and pinned XZ, VkFFT and QR
sources. This closure builds the receiver and bounded native checks. Use the
full checkout for the general test suite. On the Pod, verify the archive
before unpacking it.

```sh
set -eu
cd /workspace/robust-job
sha256sum -c source.sha256
mkdir source results
tar -xmzf source.tar.gz -C source
cd source
```

**Which build reaches which route.** The CUDA probe build below
(`-DDATAPUMP_TRIAD_VULKAN=OFF`) measures the CUDA route only. The dense FP4
search, the resident fine route, Vulkan segmented timing and the signed-lag
gain rank need the lab's Vulkan and OpenCL deployment; follow the
[bounded device qualification](triad-gpu-optimization.md#run-a-bounded-device-qualification)
for those.

**Build the GPU probe.** Read `nvidia-smi -L` and
`nvidia-smi --query-gpu=name,driver_version,memory.total,compute_cap --format=csv`
to identify the edition, full device and available architecture. Compare the
runtime with `nvcc --version` and the Torch CUDA version. On the measured
PyTorch development image, the installed Python package supplies CMake's
LibTorch path. Python ends before the compiled receiver runs.

```sh
export PATH="/usr/local/cuda/bin:$PATH"
python3 -c 'import torch; assert torch.cuda.is_available() and torch.compiled_with_cxx11_abi(); print(torch.__version__, torch.version.cuda, torch.cuda.get_device_name())'
torch_prefix=$(python3 -c 'from torch.utils import cmake_prefix_path; print(cmake_prefix_path)')
TORCH_CUDA_ARCH_LIST=$(python3 -c 'import torch; print(".".join(map(str,torch.cuda.get_device_capability())))')
export TORCH_CUDA_ARCH_LIST
native_sm=$(printf '%s' "$TORCH_CUDA_ARCH_LIST" | tr -d .)
cmake -S . -B build/probe -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=OFF -DDATAPUMP_BUILD_GUI=OFF -DDATAPUMP_BUILD_CLI=ON \
  -DDATAPUMP_PORTABLE=OFF -DDATAPUMP_TRIAD_VULKAN=OFF \
  -DDATAPUMP_TRIAD_TENSOR=ON -DDATAPUMP_TRIAD_TENSOR_REQUIRE_CUDA=ON \
  -DCMAKE_PREFIX_PATH="$torch_prefix" -DCMAKE_CUDA_ARCHITECTURES="$native_sm"
cmake --build build/probe --parallel "$(python3 tools/build_capacity.py)" \
  --target triad_receiver_probe test_triad_tensor
build/probe/triad_receiver_probe describe --backend cuda --require-accelerator on > ../results/describe.json
build/probe/test_triad_tensor --cuda --segmented-only
if [ "$native_sm" = 120 ]; then build/probe/test_triad_tensor --cuda --segmented-auto-only; fi
```

**Build the CPU probe.** For a CPU-only allocation use these commands in the
extracted source directory. This profile needs no CUDA or Torch installation.

```sh
cmake -S . -B build/probe -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=OFF -DDATAPUMP_BUILD_GUI=OFF -DDATAPUMP_BUILD_CLI=ON \
  -DDATAPUMP_PORTABLE=OFF -DDATAPUMP_TRIAD_TENSOR=OFF -DDATAPUMP_TRIAD_VULKAN=OFF
cmake --build build/probe --parallel "$(python3 tools/build_capacity.py)" --target triad_receiver_probe
build/probe/triad_receiver_probe describe --backend cpu > ../results/describe.json
```

**Run and collect.** Save the executable hash with
`sha256sum build/probe/triad_receiver_probe > ../results/probe.sha256`
and keep its `describe` record. In the linked replay, substitute
`build/probe/triad_receiver_probe` for the local development executable.
Run `plan` with the intended case options,
sample and memory budgets, and the same affinity as the measurement. Read
`configuration.bit_seconds`, `slot_interval_seconds`, `slot_plan`,
`receiver_slot_workspace_bytes` and the allocation. That quote is the CPU
route's; device routes add host quotes, such as the gain-rank certification
and the larger plan caches. Size `--memory-limit-bytes` for `W = 2 ×` the
pod quota's whole CPUs: a 9 GB limit sized on a 12-thread host refused the
72 Hz/5× control at W = 80. Check the host cgroup RAM and device workspace
separately. `--backend gpu` rejects `--device-memory-limit-bytes`,
`--device-index` and backend arithmetic options. Run `admission` for a single-bit decision
or `message` through both physical quiet slots for complete delivery. Use
`--backend gpu --require-accelerator on` for automatic GPU stage routing, or
`--backend cpu` for the CPU comparison. Preserve the arguments, result JSON,
standard error and exit status per trial. Inspect `status`, the Current-policy
decision and the executed backend counters. A completed plan or an expired
deadline leaves reception unmeasured.
[Case settings and replay arguments](validation.md#reproducing-the-stable-alarm-and-severe-bit-tests).

Retrieve `/workspace/robust-job/results` via `scp -P "$POD_PORT" -r
"$POD_HOST:/workspace/robust-job/results" "$stage/"` from the original local
shell. Check that the required receipts parse and match the intended build,
configuration and trial count. On a dropped connection, reconnect to the same
Pod and check the existing job and saved result before retrying. Terminate
only the owned Pod after retrieval or cancellation and verify its state in
the provider inventory. Stopping releases compute but can leave billed
storage. [RunPod lifecycle](https://docs.runpod.io/pods/manage-pods).

The roughly 2 MB source transfers in this campaign fit the user's short
upload target. If a dependency or build cache grows to hundreds of MB and
the same environment will be reused, build it on an authorized network
volume in the deployment data center. Keep compiler caches or compatible
dependencies there, keyed by toolkit, LibTorch ABI/version, compiler, target
SM and build options. Record the source digest of the executable separately.
An ordinary volume disk persists across stops on its Pod. A network volume
can outlive Pod termination and continues to incur storage cost. Give a
retained cache a concrete reuse and cleanup point. Archives deliberately
use epoch timestamps. Use `tar -xmzf` on an overlay, reconfigure and verify
the changed objects and probe actually rebuild. Use a fresh source directory
when a new bundle removes files.
[Storage types](https://docs.runpod.io/pods/storage/types) and
[network volume placement and lifetime](https://docs.runpod.io/storage/network-volumes).

## RunPod GPU-assisted manual capacity forecast

Apply the [GPU selection contract](#gpu-selection-for-accelerated-development)
before selecting a provider device or runner.

GPU observations can accelerate collection of native work demand. Source-matched
local CPU timings supply elapsed cost. Never multiply GPU time by a FLOPS ratio,
use the cloud host's CPU as the local CPU, or credit a hypothetical optimization.
Prefer qualified lower-precision bulk work where complete experiments benefit;
follow the [precision guide](gpu-precision-controls.md).

First run the native correctness group and collect only needed current CPU costs
through the [manual capacity entry point](robust-manual-capacity.md#local-calibration-entry-point).
Predeclare cases, paired arithmetic classes, independent holdout seeds, worker
and owner counts, host/device memory, sample/search bounds and deadlines. Use the
same exact worker/owner/host-memory allocation on the GPU observation and local
CPU calibration/holdout. Automatic `2*H` on a different host is not necessarily
the same allocation. A cap recorded in bytes cannot be silently rounded to a
MiB-only command and relabeled as matched.

Use the [native RunPod deployment procedure](#run-a-native-simulation-on-runpod)
to prepare the probe. Run the forecasting script from the extracted source
directory with the matching path to the probe. Its `--device` accepts only
`cpu` and `cuda`, so a forecast cannot yet observe the Vulkan/OpenCL route's
work.

The following placeholders are explicit declared limits, not portable defaults:

```sh
python3 tools/triad_gpu_workload.py \
  --probe build/probe/triad_receiver_probe --device cuda \
  --case-index N --reference-case N --seed 74021 \
  --workers W --slot-owners O --workspace-mib M --device-memory-mib D \
  --deadline-ms 30000 --row-deadline-ms 180000 \
  --max-samples 4194304 --coarse-tiles 4096 \
  --output local-evidence/robust-gpu-paired.json
```

Repeat `--case-index` and `--reference-case` for the declared coverage. Each
paired reference uses the exact native observation across CPU and CUDA, covering
active, noise, cold-maximum, terminal and erasure work. Active/noise complete
public acquisition; cold-maximum/terminal/erasure use declared non-admitting
fine-only diagnostics and do not prove acquisition. Separate full operational
near-decision, high-C/N0 and scored-quiet noise observations check decisions. `--near-cn0` can predeclare
the target for one paired row; otherwise the planned target is used. Reports
record requested and effective coarse/fine arithmetic. `--tensor-precision fp64`
is an explicit diagnostic override, not a default qualification shortcut.
Pairing requires winner/order and fixed-work agreement, score tolerance
`atol=2e-3, rtol=2e-4`. The 5% adaptive work-demand drift gate applies only
when both arms explicitly select the adaptive diagnostic route. Ordinary
operational scoring is fixed-affine only; its native receipt must say
`adaptive_diagnostics=false`, give null adaptive lane and score fields, and
report zero adaptive work counters. Capacity and forecast consumers also
require the explicit `fine_component_omits_varying_operational_work` marker;
when configured varying work is missing from a component measurement, the
consumer keeps that work unresolved instead of granting a complete-capacity
result. An absent marker is unqualified. Historical adaptive comparisons
remain evidence about their diagnostic mode, not current fixed-only service
cost. Equal final bits alone do not establish matched inputs or adequate
precision.

The current coarse arithmetic selector is `--tensor-coarse-math fft|fp16|int8`,
with `fft` the full-search default. The bounded native FP16/INT8 bulk wins and
removed FP4 candidate's failures are recorded in
[current validation](validation.md#native-matrix-and-preparation-follow-through).
Numerical parity for matrix work is separate from CPU cost-work compatibility:
the FFT CPU forecast rejects executed matrix work until an applicable local
mapping is measured. A component GPU speedup is not that mapping.
Exact CUDA frontier reduction preserves the CPU logical-work projection through
full `workspace_frequency_pairs`, `score_rows` and retained peaks/proposals;
its GPU telemetry does not require a different CPU cost feature. Full-grid and
frontier parity do not waive source/runtime, local calibration or holdout gates.

For wide FFT work, measure full logical scores, device-to-host bytes and host
peak-selection time separately. The new exact CUDA arrival frontier compresses
readback while preserving every computed score and native peak semantics. Its
device fixtures, bounded 32-frequency bulk comparison and full 8,596-frequency
active/noise public-slot checks pass. Sustained backlog qualification remains
separate. Compressed output is not reduced search
coverage, and its byte count must not replace the full score/work count in a
forecast.

`--row-deadline-ms` bounds the whole row. An explicit
`--fixed-active-seconds` must match a separately declared native CPU duration
override; it cannot silently replace the case's modeled duration.

Collect a fresh local CPU holdout using an independent seed and the matching
allocation. Its seed and native observation digest must differ from both the
CUDA trace and every local fit observation. For complete service, select the
smallest horizon whose exact native preflight covers startup carryover within
the declared sample/storage bounds, or declare an explicit `--backlog-slots B`.
The workload command opts into that CPU backlog with a positive count; its
default omits it and cannot qualify complete service:

```sh
python3 tools/triad_gpu_workload.py \
  --probe build/dev/triad_receiver_probe --device cpu \
  --case-index N --seed 97021 --backlog-slots B \
  --workers W --slot-owners O --workspace-mib M \
  --deadline-ms 30000 --row-deadline-ms 180000 \
  --max-samples 4194304 --coarse-tiles 4096 \
  --output local-evidence/robust-cpu-holdout.json
python3 tools/triad_gpu_cpu_forecast.py \
  --probe build/dev/triad_receiver_probe --case-index N \
  --cpu-report local-evidence/robust-cases.json \
  --gpu-report local-evidence/robust-gpu-paired.json \
  --local-holdout-report local-evidence/robust-cpu-holdout.json \
  --holdout-case-index N --reference-case-index N \
  --output local-evidence/robust-native-forecast.json
```

`--gpu-reference-report` supplies a separately retained applicable paired report
when target and paired observations are separate. Every invocation validates the
whole current case list; selected rows remain partial. Historical transport
bridges, cross-case transfers and phase-refresh exceptions are removed. A missing
native cost class requires a bounded current measurement, not an old report.

Forecasts retain signed and absolute stage errors so cancellation cannot conceal
a bad fit. Nominal holdouts allow a sum of absolute stage errors within 15% of
observed service and no individual contribution above 10%; conservative limits
are 20% and 15%. Guarded intervals include the declared model allowance as well
as timing uncertainty. A phase-forecast status of `conditional_phase_estimates`
and exit 0 establishes supported conditional phase estimates, not automatically
complete real-time capacity.

Configured logical-rate complete service additionally requires full native
strata; the current message/two-quiet/EOF gate; three actual ready-backlog CPU
calibration intervals; a fresh matched holdout at the declared preflight horizon;
measured controller work excluding condition-variable wait and separately
quantified spool reads/hash; and local fixed 180-byte multiblock codec
work with a matching holdout. Controller work remains a separately charged
model input even where it may overlap DSP; summed serial phase costs are not a
universal upper bound because contending jobs can worsen elapsed time. The
abbreviated `regression` command measures production whole-slot elapsed time,
while ready-backlog qualification measures whole-stream service over its
declared interval. Do not add whole overlapped stream wall time to phase costs
and count the DSP twice. Both the complete model and measured backlog must
support the real-time criterion. Missing work leaves complete
capacity unresolved; a numeric point at or above 1 s/s fails. GUI presentation,
hardware-rate resampling and unknown-calendar acquisition remain outside that
logical-rate forecast. Preserve these limits in any application-level claim.

Unavailable accelerators, insufficient samples, incomplete public grids or a
deadline stop produce explicit unresolved workload results (exit 2). The
completed remote checkpoint has scoped CUDA and component-forecast evidence;
changed work/precision classes still require applicable device checks. Configured GPU
code, workflow tests or a functional pass do not establish throughput or CPU
forecast qualification. Use direct applicable native CPU measurements while a
required GPU work or precision class remains unqualified.

Use authenticated transfer for remote artifacts. Provider lifecycle and spending
require their own authorization; the opt-in CI workflow assumes a preprovisioned
runner and does not create cloud capacity. Retain small receipts needed for the
current claim or unresolved failure, then retire superseded artifacts under the
[material lifecycle](development.md#material-lifecycle).


### Native throughput and precision investigation — 10 November 2026

The completed bounded investigation started from clean source
`6bc9b0e3dd0ca91b3b8e3f4851301e6cf1b1371d` and compiled baseline manifest
`c9a797431bd9d35a0bd2c17149dbcf6211a2296c02ff8c67499c90e236099226`.
It measured native same-stream throughput, precision choices, useful GPU
acceleration and applicable local CPU forecasting. Changed implementations need
matched observations, full work/decision checks, affected local CPU costs and
independent bounded holdouts before a performance or capacity claim. The earlier
native regression baseline was established without a comparison; it is not a
pass for later changes.

The rental was separately authorized and bounded: one full RTX PRO 6000,
without a persistent volume, deleted after about 100 minutes with no pod or
cloud volume remaining. Past budgets are not new spending authority, and
spending is separate from receiver performance. Pod identifiers, account
balances, billing records and operational logs remain outside the checkout;
do not copy them into documentation.

Preserve the automatic `2*H` receiver-worker budget and exact explicit limits.
Measure productive work in one stream and distinguish ready-input backlog from
startup, fill and drain. A running CUDA backend or a lower-precision dtype does
not prove tensor-core execution, numerical qualification or useful integrated
speedup. The exact baseline has passed bounded CUDA parity and active/noise
functional checks on the full RTX PRO 6000. Paired fused-mapper and direct-FP64
Gram checks show scoped fine/receiver-phase reductions for one row/seed and
bounded continuation. Three partial explicit-FP64 component forecasts are
supported. Tensor-core execution, nominal/conservative GPU-assisted service and
whole-stream capacity remain unqualified. The
[current validation entry](validation.md#native-throughput-and-precision-investigation)
records source, limits, original setup failures and measured device checks.
Initial matched O=2 and default-allocation shared-executor points
were slower, with a large first-slot latency regression and unqualified
carryover intervals. Later pilot timeouts remain part of the evidence. There is
no CPU throughput/utilization gain claim. Full-W scratch and oldest-slot leaf
priority are now implemented: the current point improves first-message latency
while remaining 1.73% slower overall than the baseline. The first fused GPU
mapper pair failed exact adaptive-work parity; the narrow final-FMA repair and
subsequent paired phase improvements retain their installed-runtime scope,
not a portable bitwise guarantee. The FP16 Gram-shape experiment was slower and
is not selected for integration. The accepted direct-FP64 Gram path covers its
bounded CUDA shape, rather than using that slower low-precision experiment.

The matched comparison is complete. Its obsolete copied executables, source
archives and superseded v1 baseline no longer have a retention purpose. Their
hashes and original coverage remain in
[baseline validation](validation.md#native-codec-and-measurement-migration).
Retain current raw observations and original failed receipts only for the final
scoped claims and unresolved gates. Retire them when applicable replacement
evidence resolves those gates and preserves the findings, margins and
source/configuration provenance. This does not require preserving obsolete
implementations or duplicate campaigns.

The fresh-call regression policy has passed 77 focused checks. CPU reference and
candidate both supported all nine models. Their mixed stream passed the 1.30
slowdown gate, but the eight standalone phase intervals remained inconclusive
at the bounded limit, so the overall comparison is inconclusive. The GPU
fresh-call run established a baseline with all nine models supported; it is not
a GPU relative-regression comparison. Forecast accounting now charges continuous
PCM time and checks independent adaptive-work counters. The current row-5
automatic-precision challenge still fails exact acquisition-coordinate agreement,
and the first predeclared near-decision bracket failed. A separately bounded
CPU-only construction subsequently fixed an 8.0 dB-Hz challenge. Explicit FP64
then passed all five strata and three operational challenges, with exact
work/acquisition and zero adaptive drift. The official report supports cold,
terminal and erasure component estimates; active/quiet work differs from local
calibration by 9–11%, outside the unchanged 5% cost-regime gate. Nominal and
conservative GPU-assisted service remain unresolved. CPU-only row-5 points and
replay margins do not establish a full interval capacity pass; the other seven
rows have geometry-only coverage. See the final intervals and retained failures
in [validation](validation.md#native-throughput-and-precision-investigation).

The current CUDA build requires NVCC and the CUDA SDK. For the actual SM 120
Blackwell device, the build uses `-DCMAKE_CUDA_ARCHITECTURES=120` with
`TORCH_CUDA_ARCH_LIST=12.0`. Verify the installed LibTorch/compiler/device
arithmetic with the exact oracle; the final-FMA match is source/runtime-specific.
Default builds without Torch and the optional CPU ATen path keep their separate
dependency contracts.

Each measurement remains predeclared and bounded within the existing
[hierarchical method](robust-manual-capacity.md#efficient-measurement); the larger
authorized cloud envelope does not authorize exhaustive or heavy campaigns.
Receiver completion, configured-calendar scope and unmeasured acquisition work
remain unchanged. Needed receipts were retrieved and cloud deletion was
confirmed. Command timeouts alone do not enforce deletion or a billing cap.

## Absolute manual-case capacity

```sh
./build.sh test triad
python3 tools/triad_manual_cases.py \
  --probe build/dev/triad_receiver_probe \
  --output local-evidence/robust-cases.json
```

The native capacity schema retains raw work/phase receipts, nominal and
conservative service, actual same-stream/backlog results, memory, intervals and
margins. Default inference preserves `2*H` workers; explicit limits remain exact.
The [manual capacity guide](robust-manual-capacity.md) defines required work,
full-list coverage, bounds, residual runs and separate sensitivity trials.
One processing second per received baseband second is the real-time threshold;
do not divide by core count. A relative regression or accurate forecast does not
establish a complete-capacity pass.

## Historical findings that remain applicable

The [validation record](validation.md#complete-headless-robust-and-manual-capacity)
retains constituent reports and failures rather than relabeling them as native
calibration. The old all-eight one-pool estimates used 24 software workers over
12 hardware threads and a 9072 MiB cap. Nominal passes covered rows 2–8;
conservative passes covered rows 3 and 5. Row 4's conservative point was
4.11055 s/s, with unresolved state/model gates elsewhere. The interrupted row-7
report lacked its canonical final-runtime flag; an external audit did not create
that flag. The old input-transport applicability bridge is not valid here.

The historical process scheduler missed its original 15% throughput-gain gate;
the user subsequently accepted its smaller useful gain and increased productive
utilization. Pre-transport backlog utilization was 81.09%; the later 49-window
sealed-input run measured 8.325 busy threads of 12 (69.37%) over 51.898 seconds,
with 21.238 seconds of startup reported separately. Different RAM caps prevent a
causal transport-speed comparison. Its original exact gate failed on dispatch
counts in 17 slots; the separate post-hoc comparison and missing post-run input
hash remain explicit. Those results are not native scheduler capacity.

The [verified GPU history inventory](triad-gpu-optimization.md#verified-git-history-inventory)
records successful NVFP4 correlation, split-BF16/TF32x3 phase contractions,
CUDA graph/fusion, caching and other earlier implementations. Some lag-transform
experiments improved an isolated operation without improving their complete
trace; that result must not be generalized to all Tensor Core work. Earlier
accepted forecast timing gates still had unresolved
conservative capacity, including numeric point failures. Preserve those lessons
and [precision failures](gpu-precision-controls.md#retained-lessons), not obsolete
executable campaigns. No full, sustained, multi-day, exhaustive or heavy run is
a routine fallback when bounded current evidence is inconclusive.

### Earlier CPU implementations worth reconsidering

The 10 November history audit also found the following CPU lineages. Ratios
compare each historical implementation with its own contemporaneous baseline;
they are not comparisons with the current complete `IndependentApskV2` receiver.
Several wins were native kernels inside the Python-controlled receiver and
survived its migration. Deleting a Python caller does not imply deleting its
algorithm. These concise findings and Git references replace any need to restore
obsolete source trees or benchmark campaigns.

| Implementation and historical reference | Measured advantage | Current disposition and limits |
| --- | --- | --- |
| **Singleton-DC sum, direct output and shared pointer tables**, [`345e8d70`](https://github.com/mirage335-colossus/pumpModem/blob/345e8d70/docs/validation.md#L100) | DC sum instead of full FFT: nominal fine **1.32–1.35×**, capped-state **1.31× / 1.47×**; score delta ≤3.98e-13. Separate output/pointer-table change reduced fine time **9.2% / 4.7%** at six/twelve workers. | Native normalized DC sum, caller-owned scratch and shared pinned tiles remain. Historical percentages do not automatically apply to current orchestration. |
| **Fused mapped rendering/projection/statistics and paired chronological blocks**, stored in `3b423f93`; [findings](validation.md#receiver-restructuring) | Rows 7/4 fine throughput **1.750× / 1.664×**; CPU time down **37.0% / 31.4%**. Gaussian jobs 144→72 and worker submissions 1776→288 with logical references preserved. | Paired native mapped kernel and block updates substantially survive. Measured on dirty `247b7202`; three critical source hashes match `3b423f93`, not an assertion that its whole tree was the measured build. |
| **Shared observation spectra, native rank-two scoring and bounded peak selection**, `c54e2469`; [findings](https://github.com/mirage335-colossus/pumpModem/blob/89945e83/docs/validation.md#L744) | Row-4 noise **451.572→295.567 ms, 1.528×**; independent-frequency holdout **1.463×**. All 1,248 peak identities, order and published scores per look matched bitwise. | Old bridge removed; shared spectra, quadratic scores and bounded selection survive in native coarse processing. Critical measured source hashes match `c54e2469`. |
| **Candidate-parallel native Gaussian updates and shared Gram validation**, `c54e2469`; [findings](https://github.com/mirage335-colossus/pumpModem/blob/89945e83/docs/validation.md#L760) | Row-7 twelve-worker fine **403.174→334.730 ms, 1.204×**; model phase **97.034→19.366 ms, 5.010×**. Six-worker fine **1.331×**; row 4 only **1.095×**. | Native kernel retained and called directly by current fine receiver. The model-phase gain is not a fivefold complete-receiver gain. |
| **Cross-block validated mapping geometry reuse**, recorded in `58d7d8ea`; [findings](https://github.com/mirage335-colossus/pumpModem/blob/89945e83/docs/validation.md#L789) | Row-7 continuation **329.192→301.838 ms, 8.31%** lower; row-4 cold branch **4.14%** lower. Exact scores, state order, fills and logical references. | Exact cross-block descriptor-plan reuse is not established in the current per-render/tap preparation. Worth checking in native code; removal of Python overhead can change its benefit. |
| **Overlapping ready receiver windows**, recorded in `c54e2469`; [findings](https://github.com/mirage335-colossus/pumpModem/blob/89945e83/docs/validation.md#L983) | Two-controller discriminator **1.375×**; production five-window ABBA **21.6792→18.9520 s, 1.144×**, busy-core equivalents **2.909→3.566**. | Ready-window overlap survives in-process. Measured scheduler was dirty `0751d4dd`; the recording commit includes later accounting fixes. Do not restore processes or claim this establishes current capacity. Later three-controller gains still missed the original 15% gate. |
| **Earlier native per-slot workers versus shared pool**, `6bc9b0e3` versus `8706d228`; [matched point](validation.md#native-throughput-and-precision-investigation) | Earlier version: total **37.0251 versus 37.6654 s**, first slot **2.6940 versus 7.5399 s**, reported RAM **1.655 versus 3.160 GB**. Current pool completes first message earlier, **21.7266 versus 36.9523 s**. | A real older-native advantage on selected metrics, balanced by current message latency/ownership. One point is not a portable capacity ranking or reason to reduce the global worker default. |
| **Native FP32 FFT acquisition and close-clock template reuse**, [`c56d0e1a`](https://github.com/mirage335-colossus/pumpModem/blob/c56d0e1a/docs/validation.md#L107) | Complete one-bit-plus-absence captures: **1.429× / 2.074× / 1.984×** under three arrival priors. Five-lane template construction **142.3→53.2 ms, 2.676×**. Conditional 6,544-pair numerical/sensitivity screen had no decision/completion disagreement. | Retired single-carrier receiver, not current triple-waveform qualification; full-bank sensitivity remained unresolved. Generic SIMD FFT code remains, but the old receiver/cache contract was removed in `419e6bae`. |
| **Shared finite-pulse moments and affine interval coefficient cache**, `5a37b781` / [`12010d87`](https://github.com/mirage335-colossus/pumpModem/blob/12010d87/docs/pulse-moment-validation.md#L142) | Moment prefix **42.4–45.6×**; complete low-carrier captures about **2.6–2.7×**. Later coefficient-cache complete `001` fixture **1.430×**, inclusive pair **34.60574→24.73944 CPU s, 1.399×** ([cache results](https://github.com/mirage335-colossus/pumpModem/blob/12010d87/docs/pulse-moment-validation.md#L680)). | Largest ratio is only 20 s of a 6,400 s symbol; initial-bank coverage was unfinished. Old pulse mathematics must match the new waveform before reuse. Transfer factorization/cache principles, not the retired receiver. |
| **Scheduled physical moments, shared source curves and candidate-family SIMD**, [`fe3e2c28`](https://github.com/mirage335-colossus/pumpModem/blob/fe3e2c28/docs/scheduled-hops.md#L638), [`7af295c1`](https://github.com/mirage335-colossus/pumpModem/blob/7af295c1/docs/scheduled-hops.md#L889), [`42221b0a`](https://github.com/mirage335-colossus/pumpModem/blob/42221b0a/docs/scheduled-hops.md#L1595) | Identical complete 348 s PCM: **923.545→457.735 CPU s (2.018×)**, **118.884→65.709 wall s (1.809×)**. Subsequent hot/cold source reuse **1.259× CPU / 1.215× wall**. P3 frequency moments/SIMD reduced prefix CPU/wall by **27.6% / 22.6%**. | Retired scheduled/single-carrier architecture; full complex evidence preserved in the complete comparison. P3 prefix had no accepted bit/END and demanding full captures still failed. Duty reduction is not an equal-detector speedup. |

The earlier single-carrier implementations were removed in `419e6bae` for
canonical-stack consolidation; their deletion did not disprove the recorded
gains. Algorithmic factorization, reuse over natural signal intervals and grouping
exactly shared preparation remain useful research directions. Current native
CPU comparisons need matched waveform, public work, resource ownership and
complete service measurements before selecting an older technique.
