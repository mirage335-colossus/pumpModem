"""Editable text, tables, and references for the Matrix Modem case study."""

TITLE = "Runtime Rebalancing in Matrix Modem"
SUBTITLE = "Measured CPU/GPU allocation across Fourier projection and search"

PAGES = (
    (
        ("abstract", """A heterogeneous receiver must continually reconsider which work each processor should perform. Input geometry, device startup, shared resources, and downstream dependencies can change the value of an assignment while reception continues. This article examines runtime rebalancing in Matrix Modem, a native frequency-shift keying receiver. Its projection policy measures eligible algorithm-device combinations and revisits their ranking. Its coarse-scoring scheduler lets CPU lanes and GPU coordinators claim disjoint unstarted work, adjusts claim sizes from measured costs, and tests whether shared execution improves completed service. The resulting allocation evolves within scoring rounds and across recurring batches. We describe the observations, decisions, numerical checks, and resource bounds that make this adaptation possible. Retained native replays show both substantial acceleration and remaining startup and exploration costs. A separate historical scheduling experiment illustrates allocation changing under GPU contention, with adaptive completion times ranging from 0.943 to 1.116 times the best tested fixed policy across five workloads. The evidence supports runtime measurement as a practical basis for rebalancing while leaving sustained service and general performance superiority open. Fourier FFT and matrix-DFT choices provide one concrete example of the larger scheduling problem."""),
        ("keywords", "Runtime rebalancing · Heterogeneous scheduling · Empirical autotuning · Streaming DSP"),
        ("h1", "1. Introduction"),
        ("p", """The useful role of a processor can change during reception. A GPU may become profitable after its context and transform plans are warm. A large ready batch may favor a different algorithm from a small one. Coherent search may occupy an accelerator long enough for the CPU to prepare later Fourier rows. Additional GPU work can change that balance again. A receiver therefore needs to reconsider the method, processor, and amount of work assigned as it observes their consequences."""),
        ("p", """Matrix Modem addresses this problem through cooperating runtime policies. It measures projection routes on comparable input, shares coarse scoring through queues of unstarted work, and uses subsequent observations to change route preference, tile size, device participation, and the CPU effort devoted to coordination. The receiver preserves required hypotheses, workspace bounds, and ordered physical decisions throughout these changes [7-9]."""),
        ("p", """This study centers on that feedback process. It explains what is rebalanced, when decisions change, how a previously unfavorable route receives another opportunity, and how the receiver checks that apparent device progress benefits completed work. The specification's candidate pipeline supplies the architectural context. Native implementation and retained measurements establish the mechanism and its demonstrated limits. The contribution is a systems case study of empirical rebalancing across numerical methods and heterogeneous resources."""),
    ),
    (
        ("h1", "2. Rebalancing as a feedback process"),
        ("p", """The controlled quantity is completed receiver work per elapsed time within the available workspace. Reducing input backlog is the operating objective. The native implementation approaches it through measured projection assignments and scoring rounds. Figure 1 summarizes the feedback shared by these policies. Each has its own state and decision interval [7-9]."""),
        ("figure", "rebalancing", "Fig. 1. Runtime measurements feed subsequent allocations. Projection preference changes between batches. During a scoring round, free processors claim pending units and device coordinators resize later claims. Round outcomes also determine participation and host sharing in later rounds. This is a schematic of the implemented policies."),
        ("table", "Table 1. Decisions and observations in the runtime feedback.", (125, 150, 205),
         ("Decision", "Observation", "When and how it changes"),
         (
             ("Method and device", "Elapsed route cost for comparable geometry", "Between projection batches, choose the best measured eligible route or a due trial."),
             ("Work amount and job kind", "Remaining units, fixed and marginal costs, other active processors", "Within a scoring round, size the next claim and rank energy or coherent work by relative advantage."),
             ("Device participation", "Completed shared rounds against a host-only baseline", "After measured rounds, retain useful sharing or defer it until another trial is due."),
             ("CPU activity during device work", "Round service with different shares of active host lanes", "Across trial blocks, adjust host scoring activity within the same worker ceiling."),
         )),
        ("p", """A route first needs a compatible backend, numerical treatment, work shape, and workspace. Measured ranking then determines its use. Evidence remains attached to a route and context because the same hardware can have different costs for different jobs or batch sizes. Assignments end at the completion boundary needed by the policy, including relevant transfers, host finishing, and synchronization."""),
        ("p", """Rebalancing also requires renewed information. Continued use refreshes a participating route's measurements. A temporarily excluded route receives bounded opportunities to compete again. Cold setup, a sustained timing change, and a single stalled observation require different treatment because they have different implications for the next assignment."""),
    ),
    (
        ("h1", "3. Work available for rebalancing"),
        ("p", """The specification divides the receiver into transform portions and search portions [11]. A transform portion projects a batch of aligned sample apertures. Search portions reuse those bins to evaluate candidate words under timing, frequency, and spread hypotheses. Figure 2 adapts the specification's two-family reference design. Its upper transform choice and its lower residual-frequency choice operate on different inputs."""),
        ("figure", "architecture", "Fig. 2. Candidate computation graph adapted from the Matrix FSK specification [11]. Arrows show data dependencies. Walsh-Hadamard scoring and the broad dechirp/transform branch are reference candidates requiring qualification. Current automatic projection eligibility and native scoring are described in Sections 3-5."),
        ("p", """The native ten-bit receiver scores 1,024 words per coarse hypothesis and uses CPU and Vulkan implementations of energy and coherent scoring. The upper FFT routes are implemented, while automatic bounded matrix DFT has restricted geometry. The Walsh-Hadamard and lower broad-transform alternatives remain specification candidates. In the lower branch, a matrix DFT would search residual frequency over gathered tone sums. It would consume the output of the aperture projection and gather."""),
        ("p", """Scheduling follows these dependencies. An idle processor can take ready work or prepare later received apertures within the admitted workspace. Moving a portion must repay transfers and any loss of resident-data reuse while preserving ordered decisions [8, 11]."""),
    ),
    (
        ("h1", "4. Redistributing scoring work during execution"),
        ("p", """Each coarse-scoring round holds ready energy and coherent jobs. A unit is a run of up to 32 hypotheses that differ in timing shift. Host lanes claim single units from the backs of the queues. One host coordinator per active Vulkan adapter claims tiles from their fronts. As processors finish, they claim more. The final CPU/GPU division therefore follows their realized progress. An in-flight tile has one owner, and work still in the queues remains available to other processors [7-9]."""),
        ("h2", "4.1 Comparative advantage and equal-finish claims"),
        ("p", """An adapter first takes the job where it has the greatest measured advantage over a host lane. Host lanes prefer the opposite order. A GPU that is much faster at coherent scoring can take that work while CPU lanes handle energy scoring. Each adapter has its own costs. The model of another active device accounts for its rates on the jobs it may still perform, since a strong coherent rate does not imply an equally strong energy rate."""),
        ("p", """For intuition, suppose <i>R</i> units remain, the host's aggregate time per unit is <i>h</i>, and the next device tile costs <i>f</i> + <i>gq</i> for <i>q</i> units. Equating the predicted finish times gives an interior share"""),
        ("eq", "<i>h</i>(<i>R</i> − <i>q</i>) = <i>f</i> + <i>gq</i>, &nbsp;&nbsp; <i>q</i><super>*</super> = (<i>hR</i> − <i>f</i>)/(<i>h</i> + <i>g</i>). &nbsp; (1)"),
        ("p", """The native scheduler replaces <i>hR</i> with an estimate of the remaining service of the other processors. It bounds the claim by whole units, ready work, and tile capacity. A device joins when the host work saved repays coordination. Near a queue's end, an additional rule considers what the device can finish within one host-unit time. This prevents the divisible approximation from leaving an expensive final unit on a host lane. Claims can shrink when observed lateness makes an additional dispatch worthwhile."""),
        ("h2", "4.2 Learn dispatch cost without trapping the device"),
        ("p", """A new device/job model begins with tiles of 4, 4, and 16 units when enough work is available. The first tile carries session setup. Different subsequent sizes distinguish a fixed dispatch cost from a marginal unit cost. Without that variation, repeated small tiles could keep a useful device permanently unprofitable in its own model. The fit discounts older observations by 0.9 per tile and replaces history after three large surprises in the same direction. These are implementation heuristics [7, 9]."""),
        ("h2", "4.3 Include the host work that follows a device"),
        ("p", """An energy tile returns summaries that the host refines in its required addition and tie order. The coordinator submits the next tile before refining the previous one, allowing those activities to overlap. The final piece still leaves host work after device completion. Its measured cost contributes to tile sizing and job ranking. A skipped busy adapter supplies no fictitious timing sample. On a failed session, unfinished ranges return for another eligible owner, and withdrawn device results are counted as host work after replacement [7, 8]."""),
    ),
    (
        ("h1", "5. Adapting participation and numerical strategy"),
        ("h2", "5.1 Reconsider sharing after conditions change"),
        ("p", """Fast device tiles can coincide with slow receiver service if the device contends with CPU memory traffic or occupies a critical host coordinator. A work shape therefore obtains a host-only baseline. Shared rounds are judged through host confirmation and committed lookahead. The policy aggregates elapsed cost so that a long stall can outweigh several small gains. A losing device is revisited with increasing spacing, using a 4-to-64-round interval for tile-model probes and an additional elapsed-cost allowance for expensive trials. Persistent changes can replace stale cost history [7-9]."""),
        ("p", """The host-only baseline is refreshed at intervals of 16 to 128 rounds while devices perform less than half the work. Host pauses and Linux quota events receive explicit treatment because they can lengthen an observation without showing a slower device. The participation comparison and the tile estimator use different observations. This separation lets a long shared round affect the value of collaboration while preventing one exceptional tile from dominating its marginal-cost fit."""),
        ("p", """A further loop measures how many CPU scoring lanes should stand aside while a device coordinator is active. It ordinarily compares four-round blocks and adopts a share after a measured gain greater than 5%. Quota-affected comparisons use longer blocks that include the stopped time. The software budget remains <i>W</i> = 2<i>H</i>, with <i>H</i> given by effective logical-CPU capacity and explicit limits honored. Useful concurrency can vary within that budget. Hardware utilization alone does not determine the allocation."""),
        ("h2", "5.2 Revisit projection methods between batches"),
        ("p", """Projection has a separate receiver-local history of 32 shapes. The shape includes cell count, stride, unreused rows, and search flags. Ordinary Automatic cold FFT trials require at least 128 apertures and accumulated CPU projection time of 0.10 s for CUDA or 0.35 s for Vulkan. A second observation can displace a slower first sample containing setup. Subsequent observations use an exponential average with new-sample weight 0.25. The lowest measured eligible cost supplies the incumbent [7]."""),
        ("p", """When routing pressure permits, losing methods receive repeat trials. For a settled route costing <i>T</i> against incumbent <i>T</i><sub>b</sub>, the interval spreads estimated excess cost <i>T</i> − <i>T</i><sub>b</sub> over a 2% budget per visit, with a minimum of 24 visits. A route measured at 50 times the incumbent is due after 2,450 visits. Related shapes can also defer a first trial. Eligible CPU/device splits are measured through their join, so their usefulness is observed under concurrent execution."""),
        ("h2", "5.3 Numerical and ownership conditions on every change"),
        ("p", """CPU FFT and reuse, Vulkan FFT, and cuFFT compute the reference spectral grid within their supported geometries. Automatic can also compare bounded CUDA matrix DFT on eligible warm one-cell coarse work. Helper assistance, affine trials, fine-phase search, and other unsupported geometry exclude that candidate. It accepts certified negatives and replays uncertain or positive results with reference projection and scoring. Compensated FP16 matrix DFT remains an explicit comparison. Host audits and ordered commit apply across assignment changes, and Automatic recovers failed device work through eligible fallback [7-9]."""),
    ),
    (
        ("h1", "6. Evidence from native receiver replays"),
        ("p", """The evaluation asks whether the policies assign useful work, how preparation and learning affect service, and where Automatic still loses. The native replays use recorded receiver builds and matched samples within each comparison. Table 2 reports push time and preserves those boundaries. The measurements describe bounded captures and their tested allocations [8]."""),
        ("table", "Table 2. Native receiver push time in seconds. Paired values list two captures in order [8].", (176, 71, 81, 71, 81),
         ("Workload and allocation", "CPU only", "Earlier Automatic", "Automatic", "Forced Vulkan"),
         (
             ("Desktop RTX 4090, paired first push, two captures", "6.74 / 6.85", "n/a", "2.72 / 2.71", "0.272 / 0.268"),
             ("Desktop RTX 4090, independent warm suffix", "n/a", "n/a", "0.276", "0.298"),
             ("Dual RTX PRO 6000, original-repair push, two captures", "n/a", "1.143 / 1.122", "1.113 / 1.111", "n/a"),
             ("Dual RTX PRO 6000, warm suffix, two captures", "n/a", "0.272 / 0.271", "0.265 / 0.267", "n/a / 0.115"),
         )),
        ("h2", "6.1 Allocation after calibration"),
        ("p", """The desktop Ada tests used four workers pinned to two logical CPUs of an EPYC 75F3. The build was <i>6cd4f22e</i> plus its paired-group and adapter overlay. Each first push searched 16 ordinals over ±31.25 Hz, scored 150,700,032 coherent word trials, reached sample 48,960, and published no DATA. Automatic shortened those pushes relative to CPU-only and retained a large gap to forced Vulkan. In an independent continuation after a 49,504-sample calibration prefix, both Automatic and forced Vulkan sent all 154,140,672 suffix coherent trials to the GPU. Their 0.276 and 0.298 s suffix times show a similar warm allocation on that geometry. Prefix and suffix contain different amounts of work."""),
        ("p", """The dual-Blackwell audit ran on two full RTX PRO 6000 Blackwell Server Edition devices and an EPYC 9355. Four workers were pinned to two logical CPUs, and CPU projection isolated scoring. Both original and repaired Automatic arms reached sample 76,992, scored 301,400,064 coherent word trials, and used both physical GPUs. The repaired source overlay begins <i>023ab9313d407753</i>. Its gains were small, and the recorded forced-Vulkan continuation remained faster."""),
        ("h2", "6.2 Better information changes useful allocation"),
        ("p", """A subsequent dual-Blackwell correction reused compatible host costs for short terminal rounds that had repeatedly calibrated on the CPU. Across two matched quiet inputs, warm continuation fell from 0.360 s to 0.170-0.175 s. GPU coherent work rose from 143,130,624 to all 152,764,416 trials. Four workers ran on two physical cores of an EPYC 9554, with CPU projection isolating scoring. The source patch begins <i>0cc01f80d37dd2d7</i>. This comparison shows how a calibration policy can restrict an accelerator despite fast steady tiles [8]."""),
        ("p", """Projection trials also have a price. A wide Blackwell hopping replay tried 640 cuFFT rows and 512 bounded DFT rows, preserved the CPU frontier and negative decisions, and took 5.54 s against the CPU control's 4.74 s. On desktop Ada, warmed cuFFT took 0.065 s against bounded DFT's 0.071 s even though all 12 bounded tiles certified without replay. Rebalancing discovered the alternatives and charged their measured consequences [8]."""),
    ),
    (
        ("h1", "7. A historical experiment in changing allocation"),
        ("p", """A separate native lattice prototype offers explicit counts of how assignments change across workload conditions [10]. It timed transform and decode portions on CPU and GPU executors, exploring numerical routes from initially empty cost records after kernel warm-up. Search portions were released after a block's transforms. The prototype used separately prepared search evidence. Its measured scheduling order therefore covers a smaller experiment than the complete receiver pipeline. The current receiver uses the later mechanisms in Sections 3-5."""),
        ("table", "Table 3. Historical synthetic scheduling results. Counts are CPU portions in the adaptive run. A transform portion contains 32,768 apertures and a decode portion 16 hypotheses [10].", (152, 92, 92, 72, 72),
         ("Workload", "CPU transforms / total", "CPU decodes / total", "Adaptive time, s", "Best tested fixed, s"),
         (
             ("Decode-heavy", "1 / 32", "83 / 1,600", "3.068", "2.919"),
             ("Transform-heavy", "5 / 2,000", "11 / 100", "0.549", "0.492"),
             ("Mixed", "1 / 1,016", "49 / 850", "1.807", "1.731"),
             ("Mixed with concurrent GPU search", "143 / 1,016", "63 / 850", "5.176", "5.488"),
             ("Artificial GPU waits", "20 / 120", "51 / 60", "2.154", "1.950"),
         )),
        ("h2", "7.1 Both placement and method respond to contention"),
        ("p", """The two mixed workloads have the same portion counts. Adding a concurrent FP16 matrix-search stream changed their measured economics. The adaptive policy sent 143 transform portions to the CPU instead of one, and 63 decode portions instead of 49. Its dominant GPU transform route also changed. Without the extra load, cuFFT in 4,096-aperture chunks accounted for 961 uses, with a learned cost of 0.179 ms per transform portion. Under contention, the 32,768-aperture FP16 matrix DFT accounted for 754 uses at 2.157 ms per portion. The small-chunk cuFFT estimate rose to 8.839 ms [10]."""),
        ("p", """This comparison illustrates rebalancing along two coupled dimensions. More work moved to the CPU, and the GPU favored a different transform strategy and batch geometry. Costs were learned separately in each scenario, so the record establishes differing allocations across conditions. It supplies aggregate counts rather than a trace of a single receiver reacting to the onset of contention."""),
        ("h2", "7.2 Adaptation has an exploration cost"),
        ("p", """Across all five queues, adaptive time ranged from 0.943 to 1.116 times the best tested fixed rule. It beat that comparator under concurrent GPU load and lost on the other four cases. The artificial-wait case directed 51 of 60 decode portions to the CPU and took 2.154 s, while the best tested fixed hybrid took 1.950 s. A changing allocation can avoid a severe mismatch while still costing more than a favorable fixed rule."""),
        ("p", """The experiment ran on a full RTX PRO 6000 Blackwell Server Edition with an EPYC 9335 host, a 13.6-CPU quota, and 13 CPU workers. The archived third-run identity records the source and executable hashes. These results support the scheduling mechanism and its costs under the tested workloads. They do not measure live input backlog or physical quiet-slot completion [10]."""),
    ),
    (
        ("h1", "8. Fourier strategy as a rebalancing example"),
        ("p", """FFT and selected-bin matrix DFT are alternative ways of generating compatible spectral evidence. A full FFT evaluates the regular grid with order <i>N</i> log <i>N</i> work [1]. Direct inner products for a known bin set <i>K</i> cost order <i>N</i>|<i>K</i>| in the simple formulation and can be batched into matrix operations. Hardware arithmetic, reuse, batch size, and concurrent load determine whether that larger operation count pays off."""),
        ("figure", "crossover", "Fig. 3. Archived GPU transform plus byte-evidence time on a full RTX PRO 6000 Blackwell Server Edition. Each pair is a discrete treatment. Concurrent search changes the co-running workload at the same batch size. Lower is faster [10]."),
        ("table", "Table 4. Milliseconds per batch, including the byte-evidence step [10].", (167, 93, 98, 122),
         ("Batch and co-run", "CPU FP32 FFT", "GPU FP32 FFT", "GPU FP16 matrix DFT"),
         (
             ("4,096 apertures, solo", "4.525", "0.02042", "0.04240"),
             ("32,768 apertures, solo", "17.962", "0.42153", "0.34797"),
             ("32,768 apertures, concurrent search", "17.998", "4.522", "4.414"),
         )),
        ("p", """Each aperture contained 1,024 complex samples and retained 352 bins. Bin energy became a four-bit value stored in one byte. The AMD EPYC 9355 host had a 13.6-CPU quota and the CPU arm used 13 workers. CUDA 12.8 GPU routes used resident input and produced evidence on the device. The CPU produced evidence on the host and uploaded it. Batch times are batch size divided by the archived aperture rate."""),
        ("p", """The GPU FFT was 2.08 times as fast at 4,096 apertures. Matrix DFT was 1.21 times as fast at 32,768, with a much smaller advantage during concurrent direct search. The prototype's FP16 DFT and large resident batches differ from the native bounded INT8 route. These measurements motivate recurring comparisons of eligible strategies. They quantify neither the cost of finding the winner nor the complete receiver's benefit from using it."""),
    ),
    (
        ("h1", "9. Discussion and relation to prior work"),
        ("p", """The main design lesson is that placement is revisable at several scales. Within a round, claim ownership limits how much work a stale estimate can strand. Between rounds, completed service determines participation and host activity. Between projection batches, numerical methods and splits compete on comparable geometry. These decisions connect the same resources through different dependencies and costs. A complete-service objective must therefore remain the final criterion for accepting a policy."""),
        ("p", """Earlier planned sharing illustrates the hazard of treating estimated rates as a permanent partition. On a 139,776-hypothesis quiet search, the earlier Automatic implementation took 3.9-4.0 s on a Ryzen 5 PRO 5650U with Radeon, against 2.2-2.3 s on the CPU. The claim-driven replacement keeps unstarted work available. It still incurs initial trials, host confirmation, and work outside scoring rounds. A December 9 Blackwell revision deferred cold projection setup and changed held-cell handling, reducing one matched quiet replay from 0.507 to 0.178 s against a 0.180 s CPU-projection control. On a separate held-tone replay it reduced 1.160 to 0.088 s and reused 23,040 normalized apertures [8, 9]."""),
        ("p", """Rice frames algorithm selection through problem features and performance [2], and FFTW measures alternative transform plans [3]. Qilin fits heterogeneous execution costs to partition CPU/GPU work [4]. Matrix Modem combines empirical method selection with recurring reconsideration of device participation and pending work. Its job ordering resembles HeteroPrio's use of acceleration factors [5], while StarPU supplies an established context for placement using performance models and data dependencies [6]. Here the scheduling units, admissibility, and completion rules are defined by the receiver."""),
        ("p", """Changing costs also connect the design to nonstationary online learning. Discounted and sliding-window bandit policies retain responsiveness when rewards change at unknown times [12]. Matrix uses cost aging, repeated trials, and separate change heuristics for its stages. Several processors can contribute observations in one shared round, and their interference affects those observations. The bandit policies' theoretical guarantees require their own model assumptions, so the receiver's thresholds and intervals remain empirical design choices."""),
        ("h2", "9.1 Limits of the evidence"),
        ("p", """Parity checks and bounded DFT blocker fixtures establish behavior for exercised paths. They leave rare false admissions and broad channel sensitivity open. Sustained backlog clearance also needs streaming qualification. A hosted dual-Blackwell case processed about 20.1 s of input in 32.200 s in Automatic, 33.050 s in CPU only, and 47.002 s in GPU only. Every arm recovered three words and scored quiet. Each used fresh noise, one draw per setting, so the differences do not isolate a routing effect. Each arm exceeded its input duration [8]."""),
        ("h1", "10. Conclusion"),
        ("p", """Matrix Modem makes CPU/GPU assignment an ongoing measured decision. It can change the numerical route, redistribute pending scoring work, vary tile size, and reconsider how much host activity helps an accelerator. Shared inputs, numerical checks, bounded ownership, and ordered completion define the conditions under which those changes are useful. The retained results show responsive allocations and selected gains, together with cases where exploration and coordination still cost more than they return."""),
    ),
    (
        ("h1", "Reproducibility and evidence"),
        ("p", """The source description is anchored to revision <i>1083d462d9328ae829b2ddc1c645ea807a2a9846</i> [7]. Native timings retain their recorded builds and overlays. The standalone lattice experiment retains separate second-run transform and third-run scheduler identities. This article uses those existing records. Editable prose and vector figure generators accompany the PDF."""),
        ("h1", "References"),
        ("references",),
    ),
)

REPOSITORY = "https://github.com/mirage335-colossus/pumpModem/blob/1083d462d9328ae829b2ddc1c645ea807a2a9846/"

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
    ("Data Pump project. Matrix FSK lattice transform and scheduling benchmarks, November 2026. Archived device identities, "
     "independent and concurrent modes, and reported transforms per second.", (
        ("Method", "_appraisal/algorithms-matrixModem/fsk-lattice/README.md#gpu-run"),
        ("Solo data", "_appraisal/algorithms-matrixModem/fsk-lattice/results/gpu/chunks.out"),
        ("Co-run data", "_appraisal/algorithms-matrixModem/fsk-lattice/results/gpu/contend.out"),
        ("Scheduling data", "_appraisal/algorithms-matrixModem/fsk-lattice/results/gpu/schedule.out"),
        ("Scheduler identity", "_appraisal/algorithms-matrixModem/fsk-lattice/results/gpu/identity_run3.out"),
        ("Timing summary", "_appraisal/algorithms-matrixModem/detector-ui/README.md#reference-strategy-timings"),
    )),
    ("Data Pump project. Matrix Modem FSK specification. Candidate processing routes, memory locality, "
     "and runtime rebalancing requirements (2026).", (
        ("Candidate computation graph", "_appraisal/matrixModem-FSK.md#what-the-cpu-and-gpu-can-take"),
        ("Rebalancing", "_appraisal/matrixModem-FSK.md#how-work-is-rebalanced"),
    )),
    ("A. Garivier and E. Moulines. On upper-confidence bound policies for switching bandit problems. "
     "<i>Algorithmic Learning Theory</i>, LNCS 6925, 174-188 (2011).",
     "10.1007/978-3-642-24412-4_16"),
)
