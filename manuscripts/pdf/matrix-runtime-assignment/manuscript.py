"""Editable text, tables, and references for the Matrix Modem case study."""

TITLE = "Runtime CPU/GPU Assignment in Matrix Modem"
SUBTITLE = "Empirical selection of Fourier projection and receiver scoring"

PAGES = (
    (
        ("abstract", """A streaming modem has to choose a numerical method and an execution device while its input continues to arrive. In Matrix Modem, these decisions are coupled by aperture geometry, reuse, device preparation, transfers, and contention with subsequent scoring. We examine two runtime policies in its native frequency-shift keying receiver. The projection policy compares admissible implementations on recurring work and spaces expensive trials. The coarse-scoring policy allocates unstarted hypothesis work from shared queues and judges device participation against host-only service. In an archived Blackwell microbenchmark, the GPU FFT was 2.08× as fast as selected-bin matrix DFT at 4,096 apertures, while matrix DFT was 1.21× as fast at 32,768. Concurrent word search made the two larger-batch routes much closer. Native replays established automatic trials of both cuFFT and bounded matrix DFT, with measured cases where the trials increased receiver time. On matched desktop Ada inputs, Automatic shortened initial pushes relative to CPU-only but initially trailed forced Vulkan. The two GPU-using modes had similar times on a calibrated continuation. The case demonstrates why measured assignment should include startup, host work, and numerical recovery, and why evidence from such trials must distinguish stage timings from sustained receiver service."""),
        ("keywords", "Heterogeneous computing · Empirical autotuning · Streaming DSP · Frequency-shift keying"),
        ("h1", "1. Introduction"),
        ("p", """An HF modem searches many possible received signals before it can accept a word. A receiver may need the same Fourier bins for different timing, carrier, and keyed-word hypotheses, yet it may receive enough samples for only a small batch. A GPU can accelerate the arithmetic and still delay the decision if it must create a transform plan or transfer a short batch. A direct evaluation of known bins can also outperform a full-spectrum FFT in some regimes even though it has a higher operation count. A fixed mapping from method to processor therefore describes only part of the performance problem."""),
        ("p", """Matrix Modem is a useful case because it exposes these trade-offs in one receiver. It makes assignment decisions during acquisition and tracking, using ready work from the same receive path used by the GUI and headless simulator. Its eligible routes include native CPU transforms, Vulkan and CUDA FFTs, and a conditioned CUDA matrix DFT. A second policy uses the same processors to score coarse hypotheses. A decision about either stage can affect the CPU time and workspace available to the other [7-9]."""),
        ("p", """This article makes three contributions. It describes how the receiver admits, measures, and revisits algorithm-device pairs. It explains how shared claims and host confirmation preserve useful work and ordered decisions. It then compares archived transform and native receiver results, including unsuccessful acceleration attempts. The evaluation is a retrospective systems case study using retained measurements."""),
    ),
    (
        ("h1", "2. Receiver workload and measurement boundary"),
        ("p", """Matrix Modem is a native experimental ten-bit HF frequency-shift keying (FSK) receiver [8]. It projects received complex in-phase and quadrature (I/Q) samples on a frequency grid, then scores combinations of arrival, carrier, and keyed address. A coarse scoring hypothesis evaluates the 1,024 possible words. Energy and coherent scores exploit different features of the same signal evidence. The host retains calendar state and emits accepted DATA and scored quiet observations in chronological order. These observations determine physical message completion. A scheduling decision can change execution order and location while preserving the required hypothesis coverage and decision rules."""),
        ("h2", "2.1 Full transforms and selected-bin products"),
        ("p", """Let <i>x</i><sub>r</sub>[<i>n</i>] be the samples of aperture <i>r</i>, zero-padded to transform length <i>N</i> where required. Let <i>K</i> be the known set of required bins. The desired coefficient is"""),
        ("eq", "<i>Y</i><sub>r,k</sub> = Σ<sub>n=0</sub><super>N−1</super> <i>x</i><sub>r</sub>[<i>n</i>] exp(−2π<i>i</i> <i>kn</i>/<i>N</i>), &nbsp;&nbsp; <i>k</i> in <i>K</i>. &nbsp; (1)"),
        ("p", """A full-grid FFT computes the DFT in order <i>N</i> log <i>N</i> work per aperture [1] and the receiver gathers the desired bins. Direct evaluation forms only the requested inner products and costs order <i>N</i>|<i>K</i>| in the simple formulation. Across a batch, the inner products can be expressed as a matrix product with a reusable Fourier basis. The implementation can use reduced-precision matrix hardware for eligible work and retain a more accurate reference. Batch size, matrix occupancy, coefficient reuse, transfer volume, and the cost of checking results all influence the observed ordering."""),
        ("figure", "architecture", "Fig. 1. The two feedback loops in the native receiver. Projection compares alternative ways to compute spectral evidence. Coarse scoring uses that evidence and measures how to share pending hypotheses. Both loops operate on ready input and the host commits in public order."),
        ("h2", "2.2 Service objective"),
        ("p", """The operating objective is to finish the required work before incoming samples accumulate. Projection comparisons charge preparation, transfers, device completion, host finishing, and the join for split work. Scoring separately measures tiles and complete rounds so it can distinguish device progress from a reduction in receiver wall time. For a matched finite replay, elapsed receiver time divided by input duration is a useful service ratio. Sustained service additionally requires a stable backlog under streaming arrivals. Device command time, whole-device activity, and assignment counts answer different questions [8, 9]."""),
    ),
    (
        ("h1", "3. Runtime projection assignment"),
        ("p", """A route consists of an algorithm and a processor or a measured combination of processors. Table 1 shows the principal routes for this case. The CPU supplies a baseline when it is allowed to compete. A candidate first has to pass build and runtime availability, geometry, and workspace checks. Routes selected for timing must produce compatible receiver evidence. These restrictions prevent measurements on unsupported work and leave the relative performance ranking to observations [7, 8]."""),
        ("table", "Table 1. Projection candidates and automatic eligibility.", (132, 95, 253),
         ("Implementation", "Execution", "Role in assignment"),
         (
             ("Full FFT and qualified reuse", "CPU", "Baseline. Held-cell reuse and sliding recurrence use their own eligible geometries."),
             ("Batched FFT", "Vulkan GPU", "Compare on supported input and stage geometry. Solo and eligible split assignments are timed."),
             ("Full-grid cuFFT", "CUDA GPU", "Compare after cold admission or when warm. Eligible CPU-GPU splits run disjoint rows."),
             ("Bounded selected-bin DFT", "CUDA GPU", "INT8 products with INT32 accumulation on eligible warm one-cell work. Certified negatives may stand."),
             ("Compensated selected-bin DFT", "CUDA GPU", "FP16 products with FP32 accumulation. Explicit comparison route."),
         )),
        ("h2", "3.1 Explore on comparable work"),
        ("p", """A receiver-local 32-entry history is keyed by work geometry, using cell count, stride, unreused row count, and search flags. On ordinary Automatic FFT routes, cold CUDA and Vulkan trials require at least 128 ready apertures and 0.10 s or 0.35 s of prior CPU projection respectively. A warm route can be considered without the cold threshold. Automatic matrix trials additionally require an eligible one-cell coarse search, warm CUDA, and at least 128 apertures with no reused rows. Helper assistance, fine-phase search, clock or drift trials, diffuse covariance, and multi-bin spread exclude this automatic candidate."""),
        ("p", """For a measured route the second observation can displace a slower first sample that included setup. Later values use an exponential average with new-sample weight 0.25. The chooser uses the lowest measured eligible cost when no trial is due. It can defer the first trial on a new row count using a recent measurement from related geometry. This protects against paying the same expensive comparison each time the ready batch size changes."""),
        ("h2", "3.2 Revisit losing routes and measure the join"),
        ("p", """Outside routing pressure, repeat trials have a minimum interval of 24 recorded visits. If a settled route takes time <i>T</i> and the incumbent takes <i>T</i><sub>b</sub>, the interval accounts for the estimated excess <i>T</i> − <i>T</i><sub>b</sub> against a budget of 0.02<i>T</i><sub>b</sub> per visit. For example, a route measured at 50 times the incumbent is due after 2,450 visits. This is an amortization rule for a recurring shape. First visits and abrupt slowdowns can cost much more."""),
        ("p", """After solo FFT timings exist, a split trial can allocate an initial device fraction of <i>T</i><sub>CPU</sub> / (<i>T</i><sub>CPU</sub> + <i>T</i><sub>GPU</sub>), rounded and bounded by the staging geometry. The host and accelerator run disjoint rows. The chooser retains the split only when its measured wall time through the join warrants it. The fraction proposes a trial. The split measurement captures concurrent dispatch, transfer, and interference that solo rates cannot predict [7, 8]."""),
    ),
    (
        ("h1", "4. Rebalancing coarse scoring"),
        ("p", """The scorer revisits placement within each round. It holds queues of ready energy and coherent jobs. A unit is a run of up to 32 hypotheses that vary only in time shift. CPU lanes claim units from queue backs, while one host coordinator per active Vulkan adapter claims tiles of units from the fronts. Devices prefer job kinds with the greatest measured advantage over a host lane, and host lanes use the opposite ordering. Once claimed, a tile runs to completion or returns unfinished work on failure. Decisions consume scored results in public order [7-9]."""),
        ("h2", "4.1 Size a claim from measured costs"),
        ("p", """Consider a simplified round with <i>R</i> ready units, effective host time <i>h</i> per unit across its lanes, device fixed cost <i>f</i>, and device marginal cost <i>g</i>. An interior equal-finish share equates <i>h</i>(<i>R</i> − <i>q</i>) with <i>f</i> + <i>gq</i> for the next device claim <i>q</i>."""),
        ("eq", "<i>q</i><super>*</super> = (<i>hR</i> − <i>f</i>) / (<i>h</i> + <i>g</i>). &nbsp; (2)"),
        ("p", """The implementation uses the projected time of the other processors, including active adapters, in place of <i>hR</i>. It bounds claims by integer units, ready work, and device capacity. The one-host-unit tail rule permits a device to take more when the last remaining host unit would otherwise set the finish time. Early measurements use different tile sizes to distinguish dispatch cost from a per-unit cost, with the first tile carrying separate session setup. Forecast error changes where processors meet in the queue. It does not reserve a permanent share at the start of the round."""),
        ("h2", "4.2 Judge sharing on whole rounds"),
        ("p", """Solo timing misses contention for shared memory and the host effort needed to coordinate an adapter. The receiver periodically measures a host-only baseline for comparable work and judges sharing using elapsed rounds through host confirmation and committed lookahead. A device that has lost the benefit of its shared rounds can be left out and tried again later. A separate measured adjustment can leave some scoring lanes idle while a device session needs CPU service. The ordinary software-worker budget remains twice effective logical-CPU capacity. The sharing policy adjusts concurrent activity within that budget [7-9]."""),
        ("h2", "4.3 Preserve decisions across numerical and runtime failures"),
        ("p", """The bounded matrix projection can use its error envelope to certify a negative only if all relevant score bounds exclude admission. It uses an FP64 prefix and INT8 matrix leaves. Ill-conditioned rows may use cuFFT. A positive or uncertified result replays with reference projection and scoring. The bounded route is charged for the discarded attempt and repeated projection when replay is necessary. For coarse scoring, host refinement preserves energy addition and tie order, and host audits compare device results before use. Automatic can complete affected work on the CPU after a failed device assignment. A required device route reports failure if no eligible route can complete the work [7-9]."""),
    ),
    (
        ("h1", "5. Evaluation"),
        ("p", """We use three levels of evidence. The archived transform experiment compares throughput of specified implementations with fixed batch and output geometry. Native matched replay compares routing policies on the same samples and reports work coverage. Additional qualification records establish that particular physical devices and numerical guards executed. These tests were conducted during development. We report their original comparison boundaries and treat the results as descriptive [8-10]."""),
        ("h2", "5.1 Batch size and contention in an archived transform probe"),
        ("figure", "crossover", "Fig. 2. GPU transform plus byte-evidence time on a full RTX PRO 6000 Blackwell Server Edition. The markers are three discrete treatments. The 32,768-aperture treatment with concurrent search changes the co-running workload at the same batch size. Lower is faster [10]."),
        ("table", "Table 2. Milliseconds per batch, including the byte-evidence step [10].", (167, 93, 98, 122),
         ("Batch and co-run", "CPU FP32 FFT", "GPU FP32 FFT", "GPU FP16 matrix DFT"),
         (
             ("4,096 apertures, solo", "4.525", "0.02042", "0.04240"),
             ("32,768 apertures, solo", "17.962", "0.42153", "0.34797"),
             ("32,768 apertures, concurrent search", "17.998", "4.522", "4.414"),
         )),
        ("p", """Each aperture contained 1,024 complex samples and retained 352 bins. The evidence step converted each retained bin energy to a four-bit value stored in one byte. The AMD EPYC 9355 host had a 13.6-CPU quota and the FFT arm used 13 CPU workers. The GPU ran CUDA 12.8 with resident input and produced byte evidence on the device. The CPU generated evidence on the host and uploaded it. Batch times are the batch size divided by the archived aperture rate. The solo results reverse the ranking of the two GPU implementations across the tested sizes. At 32,768 apertures, competing direct CUDA word search increased the measured time of both GPU routes to roughly 4.4-4.5 ms, reducing the matrix route’s relative advantage. The three treatments do not locate a crossover batch size or quantify run-to-run variation."""),
        ("p", """These measurements support timing competing methods on the actual workload. The probe's FP16 matrix implementation, resident inputs, and large batches differ from the bounded INT8 candidate and receiver staging in Sections 3 and 4. The CPU column includes a different data-placement boundary, so its ratio to a GPU column describes those measured paths only."""),
    ),
    (
        ("h2", "5.2 Native replay on physical devices"),
        ("p", """Table 3 summarizes two distinct receiver comparisons [8]. Desktop Ada rows evaluate 16 ordinals over ±31.25 Hz. The paired first pushes each scored 150,700,032 coherent word trials, reached sample 48,960, and published no DATA. The independent warm suffix followed a 49,504-sample calibration prefix in the same receiver. It scored 154,140,672 coherent word trials on Vulkan in each arm and also published no DATA. The first-push and suffix times refer to different input lengths and trial counts."""),
        ("table", "Table 3. Native receiver push time in seconds. Paired values list the two captures in order [8].", (176, 71, 81, 71, 81),
         ("Workload and allocation", "CPU only", "Earlier Automatic", "Automatic", "Forced Vulkan"),
         (
             ("Desktop RTX 4090, paired first push, two captures", "6.74 / 6.85", "n/a", "2.72 / 2.71", "0.272 / 0.268"),
             ("Desktop RTX 4090, independent warm suffix", "n/a", "n/a", "0.276", "0.298"),
             ("Dual RTX PRO 6000, original-repair push, two captures", "n/a", "1.143 / 1.122", "1.113 / 1.111", "n/a"),
             ("Dual RTX PRO 6000, warm suffix, two captures", "n/a", "0.272 / 0.271", "0.265 / 0.267", "n/a / 0.115"),
         )),
        ("p", """The Ada build was based on <i>6cd4f22e</i> plus its paired-group and adapter overlay. It ran four workers on two logical CPUs of an EPYC 75F3. The dual-Blackwell audit used two full RTX PRO 6000 Blackwell Server Edition devices on an EPYC 9355, again with four workers and two logical CPUs. Its original and repaired arms were both Automatic, with CPU projection to isolate scoring. They reached sample 76,992 and scored 301,400,064 coherent word trials per capture. Both devices executed real work in every Automatic arm. The matched repaired-source overlay begins <i>023ab9313d407753</i>."""),
        ("h2", "5.3 The costs that reverse or erase a win"),
        ("p", """A December 9 Blackwell quiet replay reduced automatic receiver time from 0.507 to 0.178 s after changes that deferred cold projection setup and changed held-cell handling. The corresponding CPU-projection control took 0.180 s. The same revision reduced a separate four-cell-per-tone replay from 1.160 to 0.088 s and reused 23,040 normalized apertures. These are matched revisions with several changes. They show the scale of startup and reuse effects without estimating a separate treatment effect for each change [8]."""),
        ("p", """The bounded DFT was tried in the native Automatic path. A wide Blackwell hopping replay projected 640 cuFFT rows and 512 bounded DFT rows, certified one bounded tile, and matched the CPU frontier and negative decisions. Its 5.54 s push exceeded the CPU control’s 4.74 s. On desktop Ada, a warmed hopping case took 0.065 s using cuFFT and 0.071 s using bounded DFT, even though all 12 bounded tiles certified without replay. An independent draw retained that ranking, at 0.075 and 0.079 s. These observations establish discovery and show that avoiding exact replay alone need not produce a service gain [8]."""),
        ("p", """The numerical checks exercised a near-cutoff word under clean conditions and with strong on-grid blockers. Bounded DFT and the reference recovered the word and scored physical quiet. Each strong-blocker fixture sent 64 of 128 apertures through cuFFT. A separate off-grid blocker and impulse fixture stayed negative. This evidence verifies behavior on both sides of the admission decision for those captures. It supplies no estimate of the probability of a false admission [8, 9]."""),
    ),
    (
        ("h1", "6. Discussion"),
        ("p", """The retained data reveal three distinct effects. The arithmetic method can change rank as batch size changes. Cold initialization or loss of host-side reuse can outweigh the entire transform advantage. Sharing a scoring round can reduce service time under a restricted host allocation, while the amount of useful accelerator work and speed of convergence depend on the shape and available processors. These effects appear at different timing boundaries. An assignment log that reports only accelerator use cannot distinguish them."""),
        ("p", """Earlier planned sharing illustrates the cost of committing work too soon. On a 139,776-hypothesis quiet search, the earlier Automatic implementation took 3.9-4.0 s on a Ryzen 5 PRO 5650U with integrated Radeon, against 2.2-2.3 s on its CPU route [9]. The claim-driven replacement removes advance reservation of an entire share. Its probe and startup costs still matter. In Table 3, Automatic falls well short of forced Vulkan on the initial Ada pushes, then scores the independent warm suffix at a similar time. On dual Blackwell, the repair gives smaller gains while leaving a warm gap to forced Vulkan on the measured continuation."""),
        ("p", """The timing and correctness evidence is limited to the recorded devices, builds, and captures. Parity tests and numerical audits establish specific exercised paths and leave rare false admissions and weak-signal sensitivity under varying channels open. As a direct warning against inferring capacity from activity, a hosted dual-Blackwell simulation processed about 20.1 s of input in 32.200 s in Automatic, 33.050 s in CPU only, and 47.002 s in GPU only. All arms recovered three words and scored quiet. The three settings used fresh noise, one draw per setting, so their timing differences do not isolate a routing effect. Each exceeded the input duration on its own draw [8]."""),
        ("h2", "6.1 Related work"),
        ("p", """Rice formulates algorithm selection in terms of problem features and measured performance [2]. FFTW demonstrates empirical choice among FFT plans [3]. Matrix Modem extends the decision over candidate arithmetic methods, placement, and selected concurrent routes as receiver work recurs. It compares paths that include the work needed by the next receiver stage. This is application-level timing with a receiver-specific notion of an admissible result."""),
        ("p", """Qilin measures heterogeneous execution costs and uses them to partition CPU/GPU work [4]. Matrix Modem likewise uses timing to propose a projection split. Its scoring policy uses equal-finish estimates to size only the next claim. The comparative-advantage ordering of scoring jobs resembles HeteroPrio [5], and performance models for placement are established in systems such as StarPU [6]. Here the units, queue claims, physical observations, and reference checks arise from the modem. Guarantees for independent tasks and general runtimes do not transfer directly to these measured heuristics."""),
        ("h1", "7. Conclusion"),
        ("p", """Matrix Modem uses runtime evidence to decide which eligible Fourier method to run and how to share coarse scoring. Its strongest design lesson is to measure the completion of useful work, including startup, host finishing, and numerical recovery. The recorded runs show a transform ranking reversal, automatic trials of both Fourier methods, and faster scoring in selected replays. They also quantify cases where exploration or required GPU routing fell behind. A sustained receiver claim requires matched streaming tests that measure backlog and coverage across the intended operating range."""),
    ),
    (
        ("h1", "Reproducibility and evidence"),
        ("p", """The implementation description is anchored to source revision <i>f976cd6c5e36031c9dfd6f4a1683eaa00e95f7ea</i> [7]. The timing tables reuse the repository’s retained measurements and keep their original source overlays and timing boundaries. The archived lattice probe records hardware and executable identity separately from its aggregate output. The native guide contains the fixture descriptions, comparator modes, and actual-device qualification limits. The manuscript source and vector figure generator accompany the PDF. No new receiver benchmarks were run for this article."""),
        ("h1", "References"),
        ("references",),
    ),
)

REPOSITORY = "https://github.com/mirage335-colossus/pumpModem/blob/f976cd6c5e36031c9dfd6f4a1683eaa00e95f7ea/"

REFERENCES = (
    ("J. W. Cooley and J. W. Tukey. An algorithm for the machine calculation of complex Fourier series. "
     "<i>Mathematics of Computation</i> 19(90), 297-301 (1965).", "10.1090/S0025-5718-1965-0178586-1"),
    ("J. R. Rice. The algorithm selection problem. <i>Advances in Computers</i> 15, 65-118 (1976).",
     "10.1016/S0065-2458(08)60520-3"),
    ("M. Frigo and S. G. Johnson. The design and implementation of FFTW3. <i>Proceedings of the IEEE</i> "
     "93(2), 216-231 (2005).", "10.1109/JPROC.2004.840301"),
    ("C.-K. Luk, S. Hong, and H. Kim. Qilin: Exploiting parallelism on heterogeneous multiprocessors with "
     "adaptive mapping. <i>Proceedings of the 42nd Annual IEEE/ACM International Symposium on Microarchitecture</i>, "
     "45-55 (2009).", "10.1145/1669112.1669121"),
    ("O. Beaumont, L. Eyraud-Dubois, and S. Kumar. Approximation proofs of a fast and efficient list scheduling "
     "algorithm for task-based runtime systems on multicores and GPUs. <i>IEEE International Parallel and Distributed "
     "Processing Symposium</i>, 768-777 (2017).", "10.1109/IPDPS.2017.71"),
    ("C. Augonnet, S. Thibault, R. Namyst, and P.-A. Wacrenier. StarPU: A unified platform for task scheduling on "
     "heterogeneous multicore architectures. <i>Concurrency and Computation: Practice and Experience</i> 23(2), "
     "187-198 (2011).", "10.1002/cpe.1631"),
    ("Data Pump project. Matrix Modem native source at the revision above (2026).", (
        ("Projection timing policy", "src/matrix/strategy_costs.hpp"),
        ("Scoring scheduler", "src/matrix/assignment.cpp"),
        ("Receiver integration", "src/matrix/receiver.cpp"),
    )),
    ("Data Pump project. <i>Matrix Modem</i>. Native strategies, dispatch, and receiver qualification (2026).", (
        ("Design", "docs/matrix-modem.md#native-search-strategies-and-dispatch"),
        ("Replays and qualification", "docs/matrix-modem.md#evidence-and-limits"),
    )),
    ("Data Pump project. Matrix FSK GPU routing and assignment research notes (2026).", (
        ("Claimed rounds", "_ref/algorithms-matrixModem/fsk-gpu-routing.md#claimed-rounds-instead-of-planned-splits"),
        ("Bounded DFT numerical analysis", "_ref/algorithms-matrixModem/fsk-gpu-routing.md#bounded-integer-leaves-in-production"),
    )),
    ("Data Pump project. Matrix FSK lattice transform benchmark, November 2026. Archived device identity, "
     "independent and concurrent modes, and reported transforms per second.", (
        ("Method", "_appraisal/algorithms-matrixModem/fsk-lattice/README.md#gpu-run"),
        ("Solo data", "_appraisal/algorithms-matrixModem/fsk-lattice/results/gpu/chunks.out"),
        ("Co-run data", "_appraisal/algorithms-matrixModem/fsk-lattice/results/gpu/contend.out"),
        ("Timing summary", "_appraisal/algorithms-matrixModem/detector-ui/README.md#reference-strategy-timings"),
    )),
)
