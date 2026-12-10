# Assignment and rebalancing across CPU and GPU routes: literature review

9 December 2026 · Delegated literature review for the Matrix Modem receiver's work-assignment scheduler · web research, sources marked by access level

**Scope.** The receiver splits divisible batches (apertures, hypotheses, rows) between a CPU worker pool and one to four GPUs. As the brief describes it, the present scheduler averages whole-assignment wall time per (work shape, route), probes each unmeasured route once, re-probes stale routes every 24 visits when not backlogged, and splits a batch in proportion to inverse solo times. Sections 1–6 answer the brief's areas A–F. Research findings, not a qualified design; nothing here is a Matrix Modem measurement.

**Tags.** Evidence: *proven* (theorem under the stated model), *empirical* (measured by the source), *heuristic*. Reading status: [F] full text; [P] part read; [A] abstract only; [M] record verified, content from general knowledge and not re-read. "Own calc" and "own remark" are mine.

**How far it was checked.** On 9 December 2026 every DOI below resolved at Crossref (the LIPIcs DOI at DataCite) and every arXiv id in the arXiv API, with matching authors and title; none was built from a pattern. The StarPU handbook, INSPIRIT, the XiTAO paper and the two-resource survey were read through an automated page extract.

## 1. Divisible load with affine costs (A)

**Closed form (own calc).** Processor i given x_i > 0 units finishes at T_i = a_i + b_i·x_i; an unused processor costs nothing; all start together; minimise max T_i subject to Σx_i = N.

- **Equal finish.** Every used processor finishes at T*. For a used set S: T(S) = (N + Σ_S a_i/b_i) / Σ_S (1/b_i), and x_i = (T* − a_i)/b_i.
- **Exclusion.** Sort by a_i ascending and add processor k only while a_k < T(S so far). Equivalently S* = {i : a_i < T*}: a processor is left out when its fixed cost is at least the finish time achieved without it.
- **Two processors.** x_1 = (N·b_2 + a_2 − a_1)/(b_1 + b_2), x_2 = N − x_1, T* = (N·b_1·b_2 + a_1·b_2 + a_2·b_1)/(b_1 + b_2). Both are used only if a_2 < a_1 + b_1·N and a_1 < a_2 + b_2·N; otherwise all work goes to the smaller solo time.
- With every a_i = 0 this is x_i ∝ 1/b_i, the present rule.

T* is the unique root of Σ_i max(0, T − a_i)/b_i = N; checked against a grid search on 300 random cases by [assignment-equal-finish-check.py](assignment-equal-finish-check.py), which also prints the two examples below. Example, own calc: CPU a = 0, b = 1 ms/unit; GPU a = 300 ms, b = 0.1 ms/unit. At N = 1,000 the inverse-solo-time split finishes in 371 ms against the optimal 364 ms. At N = 200 it finishes in 308 ms; the CPU alone takes 200 ms, and the exclusion rule drops the GPU.

**Literature.**

- Qilin uses this two-device model: it fits T_C = a_c + b_c·N and T_G = a_g + b_g·N, takes the CPU fraction where the lines cross, and uses one device when the crossing falls outside (0, 1) (empirical system; exact for the fitted model). [Luk, Hong, Kim 2009](https://doi.org/10.1145/1669112.1669121) [P, 2008 preprint]
- Linear costs, one-port star: every worker participates and all finish together (proven). [Beaumont, Casanova, Legrand, Robert, Yang 2005](https://doi.org/10.1109/TPDS.2005.35) [A; lemma read in [Legrand's 2006 lecture notes](https://polaris.imag.fr/arnaud.legrand/teaching/2006/M2R_HP_Divisible.pdf) P]
- With latencies not all workers participate, and choosing the subset and send order is NP-complete even for one round (proven). [Yang, Casanova, Drozdowski, Lawenda, Legrand 2007, INRIA RR-6096](https://inria.hal.science/inria-00123711) [A; theorem in the lecture notes P]
- Constant additive overheads on a bus: closed-form processing time, with a condition for an optimal distribution to exist (proven). [Veeravalli, Li, Ko 2000](https://doi.org/10.1109/71.895794) [A]; start-up costs originate with [Błażewicz, Drozdowski 1997](https://doi.org/10.1016/S0166-218X%2896%2900115-1) [M]
- Multi-round: purely linear costs make ever smaller rounds look optimal, an artefact (Legrand's notes). With latencies there is a closed-form optimal schedule for homogeneous platforms and a given round count (proven); UMR extends it heuristically to heterogeneous ones. [Yang, van der Raadt, Casanova 2005](https://doi.org/10.1109/TPDS.2005.139) [A]
- Unknown speeds: send a small probe instalment, estimate, then distribute the rest (heuristic, shown on an MPI cluster). [Ghose, Kim, Kim 2005](https://doi.org/10.1109/TPDS.2005.117) [A]
- Several splittable jobs on unrelated machines with a setup per (job, machine): 3-approximation from the natural LP, 1 + φ ≈ 2.618 by lift-and-project, nothing better than e/(e − 1) ≈ 1.582 unless P = NP (proven). [Correa et al. 2015](https://doi.org/10.1007/s10107-014-0831-8) [P]. Without setups it is a linear program (proven). [Lawler, Labetoulle 1978](https://doi.org/10.1145/322092.322101) [A]

**Applies.** The closed form fits one batch of one shape, because routes start in parallel; the hardness results come from a sequentially sending master or from many jobs (own remark). **Does not directly apply:** it assumes independent processors, which two routes on one GPU, or a CPU beside an integrated GPU, are not (section 5). Cold device creation is a one-off activation, not a per-batch a_i; machine-activation scheduling budgets it separately ([Khuller, Li, Saha 2010](https://doi.org/10.1137/1.9781611973075.110) [A]).

## 2. Runtimes that choose by measured models (B)

- **StarPU.** `dm` places a task where predicted termination is earliest (HEFT-like); `dmda` adds predicted transfer time, minimising alpha·T_execution + beta·T_transfer; `dmdas` adds priorities and prefers data already on the device; a task without a usable model falls back to the eager policy (documentation). [StarPU handbook, scheduling chapter](https://files.inria.fr/starpu/doc/html/Scheduling.html) [P]. Models are hashed history tables built during the run. [Augonnet, Thibault, Namyst 2010](https://doi.org/10.1007/978-3-642-14122-5_9) [A]. Calibration is forced until 10 measurements per architecture; continuing it, or dropping stale history, is a manual switch (`STARPU_CALIBRATE=1`, `=2`). Nothing ages old measurements. [StarPU documentation source, third-party mirror](https://git.microlab.ntua.gr/exa2pro/starpu-max/raw/1e80cd65154d1ff78419b97fd331634ca49616aa/doc/doxygen/chapters/05check_list_performance.doxy) [P]
- **Data awareness.** On multi-GPU LU, prefetching gave about 20% over the model-only policy; penalising remote data cut total transfers almost by half and execution time by a further 15% (empirical). [Augonnet, Clet-Ortega, Thibault, Namyst 2010](https://doi.org/10.1109/ICPADS.2010.129) [P]
- **Qilin.** One training run, then projection: 25% less time and 20% less energy than static mappings (published abstract, via listings). The preprint reports 69% and 33% faster than CPU-only and GPU-only, and 94% of the best exhaustive manual mapping. It multiplies CPU time by p/(p − 1) for the core that drives the GPU and retrains only on a hardware change (empirical). [P]
- **XiTAO trace table.** Entries update as (4·old + new)/5 and start at zero so each configuration is tried once; up to 3.25× over plain work stealing on a Jetson TX2 (empirical). Stale entries of unchosen configurations are not discussed. [Chen, Soomro, Abduljabbar, Pericàs 2019](https://arxiv.org/abs/1905.00673) [P]
- **Others.** OmpSs learns per-version behaviour to choose among task versions ([Planas et al. 2013](https://doi.org/10.1109/IPDPS.2013.53) [A]). XKaapi's locality-aware work stealing matched or beat static strategies on eight GPUs ([Gautier et al. 2013](https://doi.org/10.1109/IPDPS.2013.66) [A]). PEPPHER composes variants over StarPU; Legion and Kokkos leave mapping to the programmer ([Benkner et al. 2011](https://doi.org/10.1109/MM.2011.67), [Bauer et al. 2012](https://doi.org/10.1109/SC.2012.71), [Trott et al. 2022](https://doi.org/10.1109/TPDS.2021.3097283) [M]).
- **List scheduling.** HEFT and PEFT rank tasks and give each to the earliest-finishing processor ([Topcuoglu, Hariri, Wu 2002](https://doi.org/10.1109/71.993206), [Arabnejad, Barbosa 2014](https://doi.org/10.1109/TPDS.2013.57) [M]). On two resource types HEFT has no constant ratio and online earliest-completion is at least ⌊m/k⌋-competitive (proven). HeteroPrio, in which an idle faster resource restarts a task still running on a slower one ("spoliation"), lies between 2 + 2/√3 ≈ 3.15 and 2 + √2 ≈ 3.41 for independent tasks (proven). [Beaumont et al. 2020 survey](https://doi.org/10.1145/3387110) [P]; [Beaumont, Eyraud-Dubois, Kumar 2017](https://doi.org/10.1109/IPDPS.2017.71) [A]
- **2022–2026.** AutoHeteroprio sets HeteroPrio priorities automatically ([Flint, Paillat, Bramas 2022](https://doi.org/10.7717/peerj-cs.969) [A]). INSPIRIT reports 1.03–3.22× over `dmda` from adaptive priorities; profiles are collected offline and staleness is not addressed ([Wang et al. 2024](https://arxiv.org/abs/2404.03226) [P]). DyPe found the optimal GPU+FPGA schedule in 77 of 86 cases against 13 for static ([Bai et al. 2025](https://arxiv.org/abs/2502.06304) [A]). Learned alternatives are a reinforcement-learning DAG policy tested in simulation and a contextual bandit that recommends hardware ([Grinsztajn et al. 2021](https://doi.org/10.1109/Cluster48925.2021.00031), [Coleman et al. 2025](https://arxiv.org/abs/2506.13730) [A]).

**Applies:** earliest predicted completion including transfers is the quantity the receiver needs, and keeping bins on the device between stages is the `dmda` lesson. **Does not directly apply:** these runtimes place indivisible tasks (only Qilin splits one), and none ages its models automatically.

## 3. Online learning under drifting costs (C)

**Stationary costs.**

- Any consistent policy plays a suboptimal arm at least ln n / KL(p_j‖p*) times (proven; Lai and Robbins, restated by Auer et al.). UCB1 plays each arm once, then the arm maximising x̄_j + sqrt(2·ln n / n_j); regret ≤ 8·Σ ln n/Δ_i + (1 + π²/3)·ΣΔ_j for rewards in [0, 1] (proven). ε-greedy with ε_n = c·K/(d²·n) is also logarithmic when d bounds the smallest gap from below (proven). [Auer, Cesa-Bianchi, Fischer 2002](https://doi.org/10.1023/A:1013689704352) [P]
- Unknown scale: after three samples per arm, the index x̄_i + s_i·sqrt(n^(2/(n_i − 2)) − 1) is asymptotically optimal for normal rewards of unknown mean and variance (proven). [Cowan, Honda, Katehakis 2015](https://arxiv.org/abs/1504.05823) [P]. For a fixed probing budget, Successive Rejects is parameter-free and independent of reward scaling (proven). [Audibert, Bubeck 2010, COLT](https://hal.science/hal-00654404) [A]

**Drifting costs.**

- No policy keeps both its stationary regret and its regret after one abrupt change below order √T (proven). Logarithmic regret is therefore unavailable when costs can change, and exploration must continue at a constant rate. [Garivier, Moulines 2011](https://doi.org/10.1007/978-3-642-24412-4_16), [arXiv:0805.3415](https://arxiv.org/abs/0805.3415) [P]
- Discounted UCB: index x̄_γ(i) + 2B·sqrt(ξ·ln n_γ / N_γ(i)) from discounted mean and counts, ξ > 1/2, rewards bounded by B. With Υ_T changes in T plays, γ = 1 − (4B)⁻¹·sqrt(Υ_T/T) gives regret O(sqrt(T·Υ_T)·ln T). Sliding-window UCB: padding B·sqrt(ξ·ln(min(t, τ))/N_τ(i)), τ = 2B·sqrt(T·ln T/Υ_T), regret O(sqrt(Υ_T·T·ln T)). For a change rate r per play: γ = 1 − sqrt(r)/(4B), τ = 2B·sqrt(−ln r / r) (proven; same source [P]). Own calc, B = 1: r = 10⁻³ gives memory 1/(1 − γ) ≈ 126 plays and τ ≈ 166; r = 10⁻⁴ gives 400 and 607.
- Slow drift with total variation V_T: minimax regret is of order (K·V_T)^(1/3)·T^(2/3), reached by restarting every (K·ln K)^(1/3)·(T/V_T)^(2/3) plays (proven). [Besbes, Gur, Zeevi 2014](https://arxiv.org/abs/1405.3316) [P]
- Change detectors on top of UCB reach O(sqrt(M·K·T·ln T)) for M stationary segments; GLR-klUCB needs no prior number of changes (proven on stated instance classes). [Cao et al. 2018](https://arxiv.org/abs/1802.03692), [Besson et al. 2019](https://arxiv.org/abs/1902.01575) [A]
- Arms that change while unobserved are restless bandits, whose optimal control is PSPACE-hard; hence index heuristics. [Whittle 1988](https://doi.org/10.2307/3214163), [Papadimitriou, Tsitsiklis 1999](https://doi.org/10.1287/moor.24.2.293) [M]

**Switching and probe budgets.**

- Adversarial bandits with a unit switching cost have minimax regret of order T^(2/3) (proven). [Dekel, Ding, Koren, Peres 2014](https://doi.org/10.1145/2591796.2591868) [A]. In the stochastic case a switching cost leaves the asymptotic regret unchanged if samples are grouped into growing blocks, giving O(ln n) switches (proven). [Agrawal, Hegde, Teneketzis 1988](https://doi.org/10.1109/9.7243) [A]
- Conservative bandits: require cumulative reward ≥ (1 − α) × the default arm's at every step; play the UCB arm only when a lower confidence bound on that budget stays non-negative. The cost is an additive O(K·L/(α·μ_0)), not multiplicative as when a budget is built first (proven, stationary). [Wu, Shariff, Lattimore, Szepesvári 2016](https://arxiv.org/abs/1602.04282) [P]
- SiblingRivalry runs the incumbent on half the cores and a candidate on the other half and keeps whichever finishes first (empirical). [Ansel et al. 2012](https://doi.org/10.1145/2380403.2380425) [A]
- KTT dynamic tuning: with at most 20 configurations per input change and a stop at 75% of peak, batched GEMM reached 82–97% of the device maximum, and 61–94% once tuning overhead was counted; compiling kernels and running slower candidates dominate that overhead (empirical). [Petrovič et al. 2020](https://doi.org/10.1016/j.future.2020.02.069) [P]
- Nitro's learned variant selection reaches over 93% of exhaustive search ([Muralidharan et al. 2014](https://doi.org/10.1109/IPDPS.2014.59) [A]); OpenTuner gives more trials to search techniques that have been doing well ([Ansel et al. 2014](https://doi.org/10.1145/2628071.2628092) [A]). The classic autotuners tune outside the service loop ([Whaley et al. 2001](https://doi.org/10.1016/S0167-8191%2800%2900087-9), [Frigo, Johnson 2005](https://doi.org/10.1109/JPROC.2004.840301), [Ansel et al. 2009](https://doi.org/10.1145/1542476.1542481), [Tapus et al. 2002](https://doi.org/10.1109/SC.2002.10062), [Nugteren, Codreanu 2015](https://doi.org/10.1109/MCSoC.2015.10), [Tillet, Cox 2017](https://doi.org/10.1145/3126908.3126939), [Wu et al. 2021](https://doi.org/10.1002/cpe.6683) [M]).

**Rules that follow** (heuristic adaptations: the proofs assume bounded rewards and one arm per play).

1. Cost index to minimise: m_i − s_i·sqrt(ξ·ln n_γ / N_i), from discounted mean m_i, deviation s_i and counts, ξ between 0.5 and 2. Using s_i for B follows the unknown-variance index.
2. Memory from the expected interval between cost changes: about 4/sqrt(r) plays for a discount, 2·sqrt(−ln r / r) for a window.
3. Probe only while Z = α·(time the incumbent would have taken) − (excess time spent probing) stays positive; make α small under backlog.

**Applies:** the 24-visit re-probe is a constant exploration rate, which theory requires; it should become confidence-driven and budgeted. **Does not directly apply:** bandits observe one arm per play, whereas a divisible batch shared by several routes refreshes every participant's estimate at no exploration cost; only excluded routes need probes (own remark).

## 4. Makespan, work stealing and stream pipelines (D)

- Identical machines: list scheduling is within 2 − 1/m and LPT within 4/3 − 1/(3m) (proven). [Graham 1966](https://doi.org/10.1002/j.1538-7305.1966.tb01709.x), [1969](https://doi.org/10.1137/0117039) [M]. Unrelated machines: 2-approximation, nothing below 3/2 unless P = NP (proven). [Lenstra, Shmoys, Tardos 1990](https://doi.org/10.1007/BF01585745) [M; restated in Correa et al.]
- Greedy assignment to the machine that would finish soonest has competitive ratio exactly n on n unrelated machines (proven). [Aspnes et al. 1997](https://doi.org/10.1145/258128.258201) [A]
- Work stealing: expected time T_1/P + O(T_∞) on identical processors (proven). [Blumofe, Leiserson 1999](https://doi.org/10.1145/324133.324234) [A]. With speeds π_i, a schedule that keeps the fastest processors busy has makespan ≤ W_1/(p·π_ave) + ((p − 1)/p)·W_∞/π_ave, and the bound holds when speeds change during the run (proven). [Bender, Rabin 2002](https://doi.org/10.1007/s00224-002-1055-5) [P]
- A fast core taking work from a busy slow one ("work-mugging"), and criticality-aware placement: CATS beat dynamic HEFT by up to 1.15× and breadth-first by up to 1.3× on eight cores (empirical). [Torng, Wang, Batten 2016](https://doi.org/10.1109/ISCA.2016.14), [Chronaki et al. 2015](https://doi.org/10.1145/2751205.2751235) [A]
- Real-time baseband: Agora meets 5G massive-MIMO deadlines on CPU cores alone ([Ding et al. 2020](https://doi.org/10.1145/3386367.3431296) [A]). Concordia predicts worst-case task times with quantile decision trees, meets 99.999% and reclaims over 70% of idle CPU (empirical). [Foukas, Radunovic 2021](https://doi.org/10.1145/3452296.3472894) [A]. The Aerial paper describes a GPU PHY without scheduling results ([Kelkar, Dick 2021](https://doi.org/10.1109/5GWF52925.2021.00019) [A]). StreamIt and FastFlow are compile-time or CPU pipeline frameworks ([Thies et al. 2002](https://doi.org/10.1007/3-540-45937-5_14), [Aldinucci et al. 2017](https://doi.org/10.1002/9781119332015.ch13) [M]).

**Applies:** dispatching in instalments and letting whichever route frees first take unstarted ones gives the Bender–Rabin guarantee without a model and is the divisible form of spoliation; each instalment pays a_i again, which bounds their number (own remark). **Does not directly apply:** the approximation ratios concern indivisible jobs; divisible work avoids those worst cases.

## 5. Contention and co-run modelling (E)

- **Shared memory.** Of 42 programs on AMD and Intel integrated CPU/GPU chips, 8 gained from co-running, 24 were best on the GPU alone and 7 on the CPU alone; limited shared memory bandwidth was a main cause. A profiled partition ratio reached 87.7% of the best split (empirical). [Zhang et al. 2017](https://doi.org/10.1109/TPDS.2016.2586074) [A]. GPU kernels slowed up to 4× (Tegra K1) beside memory-intensive CPU work (empirical). [Ali, Yun 2018](https://doi.org/10.4230/LIPIcs.ECRTS.2018.19), [arXiv:1712.08738](https://arxiv.org/abs/1712.08738) [A]. Device choice changes the slowdown of co-located work, which a light predictor can balance ([Lee, Wu 2017, HeteroPDP](https://doi.org/10.1109/IISWC.2017.8167755) [A]); co-run-aware schedules gained 9–46% throughput ([Zhu et al. 2017](https://doi.org/10.1109/IPDPS.2017.124) [A]).
- **One GPU, several streams.** On the Jetson TX2, kernels from all streams of one process pass through one FIFO queue; only the kernel at its head may have blocks assigned, so a later kernel waits until the head is fully dispatched. Kernels of different processes are time-sliced and never run together (empirical, reverse-engineered). [Amert et al. 2017](https://doi.org/10.1109/RTSS.2017.00017) [P]. Later hardware still lacks fine-grained preemption and contention-aware placement ([Gilman, Walls 2021](https://doi.org/10.1016/j.peva.2021.102234) [A]).
- **Prediction.** Bubble-Up predicts memory-contention slowdown within 1–2% from a pressure-sensitivity curve ([Mars et al. 2011](https://doi.org/10.1145/2155620.2155650) [A]). On accelerators the contended resources are queuing for compute and PCIe bandwidth; Prophet predicts co-run degradation with 5.47% mean error ([Chen et al. 2016](https://doi.org/10.1145/2872362.2872368), [2017](https://doi.org/10.1145/3037697.3037700) [A]). Orion schedules per GPU operator by compute and memory profile ([Strati, Ma, Klimovic 2024](https://doi.org/10.1145/3627703.3629578) [A]).

**Applies:** solo timings overstate concurrent service, so the equal-finish split must run over physical devices, with two routes on one GPU summed, and co-run costs must be measured for the route sets in use. The receiver owns both sides of every pairing and can time the pair directly. **Limit:** the stream rules were measured on an embedded Pascal-generation GPU, not on current desktop devices.

## 6. Overload (F)

- Serving the configuration with the largest queue-weighted rate is throughput-optimal (proven). [Tassiulas, Ephremides 1992](https://doi.org/10.1109/9.182479) [A].
- Longest-queue-first and oldest-cell-first both reach 100% throughput in an input-queued switch; the first can starve short queues permanently, the second cannot (proven). [McKeown et al. 1999](https://doi.org/10.1109/26.780463) [A]. Delay-based back-pressure keeps the throughput region and removes the last-packet problem (proven). [Ji, Joo, Shroff 2013](https://doi.org/10.1109/TNET.2012.2227790) [A]. Queue-length back-pressure can have poor delay even at light load ([Bui, Srikant, Stolyar 2009](https://doi.org/10.1109/INFCOM.2009.5062262) [A]).
- Earliest-deadline-first is optimal when underloaded and performs badly when overloaded; without admission control, value-density ordering did best in simulation (proven; empirical). [Koren, Shasha 1995](https://doi.org/10.1137/S0097539792236882), [Buttazzo, Spuri, Sensini 1995](https://doi.org/10.1109/REAL.1995.495199) [A]
- Stream systems shed load or apply backpressure ([Tatbul et al. 2003](https://doi.org/10.1016/B978-012722442-8/50035-5), [Kulkarni et al. 2015](https://doi.org/10.1145/2723372.2742788) [M]). Scaling from observed throughput or backpressure misjudges capacity; instrumenting true processing rates reached the right configuration in one step instead of six (empirical). [Kalavri et al. 2018, OSDI](https://www.usenix.org/conference/osdi18/presentation/kalavri) [A]

**Applies:** the receiver may not shed public work, so backpressure means a bounded input queue. For a fixed backlog with order-independent costs every work-conserving order clears in the same time (own remark), so oldest-first costs no throughput and is the starvation-free choice. The throughput levers are the split and the batch size, since per-unit cost a/x + b falls with x. A whole-assignment wall time mixes waiting with service, the error Kalavri et al. identify.

## 7. Contradictions and recent nuances

1. **Static against dynamic.** Static strategies stayed very efficient for Cholesky even with poor estimates ([Agullo et al. 2016](https://doi.org/10.1109/IPDPS.2016.90) [A]); XKaapi and DyPe report dynamic wins. The cases differ in how much costs vary at run time.
2. **Logarithmic regret against drift.** UCB1's ln n regret needs stationarity; once one change is possible √T is the floor. Decaying exploration is wrong for this scheduler.
3. **Switching cost.** T^(2/3) holds against an adversary; in the stochastic case blocks remove the penalty.
4. **Everyone participates.** True for linear costs; false with fixed costs and under memory contention (8 of 42 programs).
5. **Minimum completion time is not the last word.** INSPIRIT's 2024 gains over `dmda` came from task priority, with the same models.
6. **Unknown change count.** Detectors from 2018–2019 remove the need to know Υ_T, which the 2011 tuning assumes.

## 8. Recommendations, strongest support first

1. **Split by the affine equal-finish rule with exclusion** (section 1), fitting a_i and b_i per (shape, route) from timings at two or more sizes; one whole-assignment average cannot separate them. Proven for the model; Qilin measured it.
2. **Model devices, not routes.** Sum routes that share a GPU and learn co-run costs for the route sets in use (Amert; Zhang; Ali and Yun; Prophet).
3. **Never let exploration decay to zero; forget with a discount or window sized to the change interval** (Garivier and Moulines; Besbes).
4. **Probe with a slice of a divisible batch, inside a conservative budget, and in blocks** (Ghose; Wu et al.; Agrawal et al.; SiblingRivalry; KTT's overhead figures).
5. **Replace the fixed 24-visit rule by a confidence index** scaled by observed deviation (Auer; Cowan). Heuristic beyond the bounded case.
6. **Dispatch in instalments and let a freed route take unstarted ones** (Yang; Bender and Rabin; HeteroPrio spoliation).
7. **Keep cold setup out of the per-batch model** and pay it while idle (Khuller; KTT).
8. **Count transfers and keep data on the device across stages** (StarPU: transfers halved, 15% time).
9. **Serve the oldest ready work first, raise batch size under backlog, and time service separately from waiting** (McKeown; Ji; Kalavri).
10. **Reset a route's statistics on a detected abrupt change** (Cao; Besson). Moderate support.
11. **Decide on a high quantile when backlogged** (Concordia). One system's evidence.

## 9. Not accessed, or not verified

- **Corrections to the brief.** "Tillet & Rupp" input-aware tuning is Tillet and Cox (SC 2017). "AutoHet" as a scheduler was not found; AutoHeteroprio (2022) is the likely reference. No source named "HWS" was identified.
- **Abstract or record only:** every source tagged [A] or [M]. HAL refused automated access to Beaumont et al. 2005 and Yang et al. RR-6096; their statements were read from Legrand's notes.
- **Wanted, not read, and not cited above:** Bharadwaj, Ghose and Robertazzi 2003; Robertazzi 2003; Drozdowski's 2009 book; Lima et al. 2015; Neely 2010 on drift-plus-penalty; Schrage 1968 on SRPT; Bender, Chakrabarti and Muthukrishnan (SODA 1998) on FIFO and maximum flow time, seen only in a secondary citation; Kocsis and Szepesvári 2006, known through Garivier and Moulines; Thompson-sampling and sequential-halving analyses.
- **Numbers not checked against the primary text:** Qilin's 25% and 20% (published abstract seen through listings; the preprint's figures differ). A search listing gives the ECRTS version of Ali and Yun as 3× on the Jetson TX2, against 4× on the Tegra K1 in the arXiv abstract.
- **Not found:** a primary source on srsRAN GPU scheduling; a peer-reviewed GNU Radio heterogeneous scheduler (design notes and a 2016 GRCon paper on custom buffers were listed); the published venue of INSPIRIT; StarPU's regression-model rules; any SYCL scheduler paper.
- **Caveat.** The StarPU calibration details come from a third-party mirror of the documentation source, not the current official handbook page.

## 10. Addendum: averaging round times, and tiles that run late

Added on 9 December 2026 while the claim-based rounds were tested, by the author of the receiver change and not by the delegated review. The four DOIs resolved at Crossref that day with matching authors, titles, volumes and pages. All four are tagged [M]: their content is stated from general knowledge and was not re-read.

- **Average times, not speed ratios.** A single figure of merit should be proportional to total time: the arithmetic mean for times and the harmonic mean for rates. [Smith 1988](https://doi.org/10.1145/63039.63043) [M] An arithmetic mean of normalised results can favour either of two machines depending on the reference. [Fleming, Wallace 1986](https://doi.org/10.1145/5666.5673) [M] The two papers disagree on the geometric mean, which Fleming and Wallace recommend for normalised numbers and Smith rejects because it does not follow total time. They agree that an arithmetic mean of ratios misleads. **Applies (own remark):** the receiver compared each shared round with a host-only round as a speed ratio and kept an exponentially weighted arithmetic mean of those ratios. With weight 0.3 on the newest round and a device five times faster, no single round could move that mean below one, however long it took (0.7 × 5 = 3.5); five stalled rounds in a row were needed. Nine rounds at 5× and one that takes twenty host-only rounds average 4.5× by ratio and 0.46× by time. The receiver now weights the reciprocals, which is the same weighting applied to round times.
- **Hedged and backup work.** Sending a second copy of a request once the first has outlasted the 95th percentile of its expected latency, and using whichever answers first, removes most of a latency tail for a few percent more load. [Dean, Barroso 2013](https://doi.org/10.1145/2408776.2408794) [M] **Does not directly apply (own remark):** a device tile and a host rescoring of the same units are not interchangeable copies. The device computes in FP32 and the host exactly, so the round would need one owner per unit, decided before either result is stored. A device session also runs on a host lane that must return before the round ends, and the Vulkan runner waits for completion or device loss because a pending submission still references its buffers. Taking a late tile back therefore cannot shorten the round today. It would once device sessions outlive a round.
- **How long to wait before taking work back.** Paying a recurring cost until it equals the one-off alternative costs at most twice the best choice in hindsight; the rent-or-buy argument comes from snoopy caching and spinning before blocking. [Karlin, Manasse, Rudolph, Sleator 1988](https://doi.org/10.1007/BF01762111) [M] **Would apply (own calc):** if a tile could be taken back, waiting for a late tile for as long as the host lanes would need to rescore it, and only then rescoring, bounds the round at the tile's estimate plus twice the host's time for those units. Not implemented, for the reason above.
- **Own calc: when to split a share.** A device with share n, tile estimate t, expected lateness fraction λ, host rate ρ_h and own rate ρ_d on those units loses about λ·t in a late round when it takes n at once. Taking 0.8·n and deciding the rest afterwards loses 0.8·λ·t·ρ_d/(ρ_d + ρ_h) plus 0.2·λ·t for the second tile, plus one dispatch f delayed by ρ_d/(ρ_d + ρ_h). Splitting wins when 0.8·λ·t·(ρ_h/ρ_d) > f. With no host capacity it never wins, and with a costly dispatch it rarely does. The receiver measures λ per device and kind and applies this rule; the earlier fixed 0.8 doubled the dispatches of a device that carried a round.

## 11. Addendum: several devices on mixed work, and pauses of the whole host

Added on 9 December 2026 by the author of the receiver change, after the
two-adapter and quota runs. The two DOIs resolved at Crossref that day with
matching authors, titles, venues and pages, and are tagged [M]: their
content is stated from general knowledge and was not re-read. The Linux
Symposium paper has no DOI. Its pages 245 to 248 were read from the
kernel.org copy that day and it is tagged [R] for those pages.

- **Own calc: one device's worth to another over mixed work.** Let the work
  that remains be W = Σ r_j·h_j in host lane time, for r_j units of job j at
  h_j per unit on a lane. A device that needs u_j per unit of job j finishes
  all of it alone in D = Σ r_j·u_j. It is then worth W/D lanes, the mean of
  its advantages h_j/u_j weighted by its own time on each job. This is the
  harmonic rule for rates over a workload again. [Smith 1988](https://doi.org/10.1145/63039.63043) [M]
  With L host lanes the others finish in about W/(L + W/D). If the device
  can reach only work W_o of W, the host lanes alone must finish the rest,
  so the time is at least (W − W_o)/L. The receiver uses the larger of the
  two. Its earlier figure was the advantage on the device's present job
  alone, which is right only when every job has the same advantage. With
  advantages of 125 and 7.5 it was wrong by a factor of 17.
- **Each processor has its own time for each job.** That is the unrelated
  machines model, for which rounding a linear program gives a schedule
  within twice the optimum. [Lenstra, Shmoys, Tardos 1990](https://doi.org/10.1007/BF01585745) [M]
  **Applies in its divisible form (own remark):** the receiver's units are
  small, so the fractional optimum is what the claims approach, and no
  rounding is needed. The claims do not solve the program. Each device takes
  its best job first and sizes tiles for an equal finish, which is the
  comparative-advantage rule for two kinds of processor. Whether it reaches
  the fractional optimum for three or more unlike devices was neither
  derived nor measured here, and the tested adapters were alike.
- **Silence as evidence.** A process that has not been heard from within a
  timeout is suspected of having failed, and such detectors can be wrong in
  both directions. [Chandra, Toueg 1996](https://doi.org/10.1145/226643.226647) [M]
  An accrual detector replaces the fixed timeout by a suspicion level
  computed from the history of arrival intervals. [Hayashibara, Défago, Yared, Katayama 2004](https://doi.org/10.1109/RELDIS.2004.1353004) [M]
  **Applies with the roles turned (own remark):** in the receiver the lanes
  that score are the heartbeat, and the observer is the next of them to
  finish. Silence from all of them means that the observer was stopped with
  them, which is a pause of the host and not a failure of a lane. Lanes that
  share too few processors still finish work in turn, so they do not look
  silent. A lane that only waits is a poor witness under a quota: it spends
  no processor time and is not stopped, so its heartbeat goes on through the
  pause. The first version of the rule counted such heartbeats and missed
  two pauses in five during shared rounds. Waiting lanes now count only
  while no lane scores. The threshold is fixed at a millisecond plus four
  times the longest unit. An accrual threshold from the measured intervals
  would detect shorter pauses and merits reconsideration if pauses between
  that length and the threshold prove to matter. The rule is switched off
  where every processor may be busy with a coordinating lane, because the
  silence is then ambiguous.
- **What a processor quota does.** A group's quota for a period is held in
  a global pool. Each processor's run queue takes slices from it. When the
  pool is empty a running queue is throttled until the next refresh, which
  comes once per period, unthrottles every queue and refills the pool.
  [Turner, Rao, Rao 2010, Proceedings of the Linux Symposium, pp. 245–254](https://www.kernel.org/doc/ols/2010/ols2010-pages-245-254.pdf) [R pp. 245–248]
  **Applies:** the test container allowed 27.2 processors per 100 ms on 128
  logical processors. Fifty-four lanes spend that in about half a period.
  Each run queue is then stopped as its slice runs out, and a thread that
  only waits is not. Rounds of 45 to 60 ms among rounds of 12 to 17 ms were
  observed. The kernel counts the periods in which it throttled a group
  (`nr_throttled` in the group's `cpu.stat`). The paper's pages read here
  do not describe that counter; its use is from the kernel's cgroup
  interface and was checked on the test container, where the file exists
  and the count moved during throttled rounds. **Own remark:** the count
  rises when a period ends with run queues stopped, which is when the
  pause ends. A round that a pause delayed therefore always contains the
  rise, and a round that ended during a pause was not delayed by it. When
  the count rises is stated from the kernel's scheduler source as recalled
  [M], and was not re-read. The total processor work is unchanged by how many lanes run, so
  the pauses do not depend on the standing-aside share to first order. They
  do shrink when a device takes work off the host. Leaving pauses out of the
  comparison therefore understates a device's benefit under a quota, which
  is the safe direction.

## 12. Addendum: host work that follows a device's work

Added on 10 December 2026 by the author of the receiver change, after the
session breakdown on Blackwell. The three DOIs resolved at Crossref that day
with matching authors, titles, venues and pages. The abstract of Trietsch
and Baker was read at OpenAlex and is tagged [A]. It confirms the scope: two
machines first, sublots of continuous and discrete size, with and without
idling. The other two are tagged [M]: their content is stated from general
knowledge and was not re-read. The geometric rule below is attributed to the
two lot-streaming papers from memory, and the derivation given is the
author's own.

- **Two stages in series.** A Vulkan energy tile is run by the device and
  then resolved by the host in its own addition order. For jobs that pass
  through two machines in the same order, the least makespan is reached by
  putting first the jobs with the shortest first stage and last those with
  the shortest second stage.
  [Johnson 1954](https://doi.org/10.1002/nav.3800010110) [M]
  **Applies only as the model (own remark):** the tiles of a round are
  alike, so their order is free. The model gives the makespan of a sequence
  of tiles. It is the largest, over tiles k, of the device's time through
  tile k plus the host's time from tile k on.
- **Lot streaming.** A job split into sublots, each passed to the second
  machine as soon as the first has finished it, lets the two machines work
  at once. For two machines and sublots of freely chosen size, the best
  sizes are geometric, in the ratio of the second machine's time per unit
  to the first's.
  [Potts, Baker 1989](https://doi.org/10.1016/0167-6377(89)90013-8) [M],
  [Trietsch, Baker 1993](https://doi.org/10.1287/opre.41.6.1065) [A]
  **Own derivation:** let the device need d and the host r per hypothesis,
  and let a range of n hypotheses run in pieces L_1 to L_p. The makespan is
  the largest over k of d·(L_1 + … + L_k) + r·(L_k + … + L_p). With
  L_(k+1) = (r/d)·L_k the device returns each piece just as the host
  finishes the one before, every term is equal, and the makespan is
  d·n + r·L_p. Moving hypotheses between two neighbouring pieces lowers one
  term and raises another, so these sizes are the least. For r below d the
  last piece is the smallest, and with four pieces at r/d = 0.75 it is 15%
  of the range where equal pieces leave 25%.
- **Own calc: how many pieces.** With equal pieces and r below d the
  makespan is d·n + r·n/p, and each further piece costs one submission s.
  The sum r·n/p + p·s is least at p = √(n·r/s). With r above d the host is
  the bottleneck, the makespan is d·n/p + r·n, and the same form holds with
  d in place of r. The receiver uses p = √(n·min(r, d)/s), rounded, from
  costs it measures on each adapter.
- **Does not decide (own remark):** the count under a dispatch cost that
  the device itself bears. On Blackwell about six pieces per range raised
  the device's own time from 0.37 to 0.39 µs per hypothesis to 0.41 to
  0.43 µs, which the measured submission time of 28 to 42 µs did not
  contain. The receiver therefore keeps a range to four pieces.
  Lot-streaming models with a setup or transfer time per sublot cover this
  case. They were not consulted, and a count fitted to the device's
  dispatch cost merits reconsideration on a device where that cost differs
  much from the one measured here.
- **Measured: geometric sizes brought nothing here.** The eighth Blackwell
  session ran equal pieces and geometric pieces as two builds of one
  source, alternating over the same seeds, with the ratio kept between 0.6
  and its reciprocal. In 14 traced runs of the geometric build the host's
  time on energy hypotheses was 0.64 to 1.04 of the device's. In eight
  Automatic rows of 7 or 8 seeds each the geometric build's median was
  within 1.6% of the equal build's in seven, and 3.3% slower in the
  eighth, where equal pieces won 7 of 8 pairs (2 processors, flat, one
  adapter). With all work on the devices, seven rows of 3 seeds were
  within 1.1%, and the eighth differed by 11% on ranges that overlap.
  The derivation above predicts little: with four pieces at a ratio of
  0.75 the last piece falls from 25% to 15% of a range, and the host's
  work on it is about a tenth of a session's time. The receiver uses equal
  pieces. At ratios this close to one the two differ little by
  construction, so the measurement does not test the rule far from one.
  Geometric sizes merit reconsideration where the host's cost for a
  hypothesis is under half of the device's or over twice it.

**Where it is used.** `overlap_pieces` in `src/matrix/scoring.hpp`, and the
energy session in `src/matrix/scoring_vulkan.cpp`, which runs a claimed
range in that many equal pieces. The measurements are in the guide under
[coarse scoring rounds on Blackwell](../../../../docs/matrix-modem.md#coarse-scoring-rounds-on-blackwell).

## 13. Addendum: one stall against a steady record

Added on 10 December 2026 by the author of the receiver change, after one
stalled device tile was traced on Blackwell. The two DOIs new to this
section resolved at Crossref that day with matching authors, titles,
journals, volumes and pages. Both are tagged [M]: their content is stated
from general knowledge and was not re-read. Karlin and others are cited in
section 10 with the same status.

- **An outlier and a change are different events.** An estimator that
  takes every sample whole lets one wild sample move it without bound.
  Bounding what a single sample can contribute, by counting a residual
  beyond a threshold as the threshold, gives up little when the samples
  are well behaved and limits the damage when one is not.
  [Huber 1964](https://doi.org/10.1214/aoms/1177703732) [M]
  **Applies (own remark):** the tile cost fit took a tile that ran about
  290 times its estimate (0.246 s against 0.86 ms) at full weight among
  about ten tiles on record. The
  cost of a unit rose a hundredfold, the device no longer repaid a
  session by that estimate, and it waited for its next measurement. A fit
  of at least five tiles now counts a tile that ran past twice its
  estimate as twice. Three such tiles in a row still replace the fit.
- **A sustained change shows in accumulated evidence.** Inspection
  schemes that add up successive deviations detect a lasting shift of a
  process sooner than a rule on single samples, at the same rate of false
  alarms. [Page 1954](https://doi.org/10.1093/biomet/41.1-2.100) [M]
  **Applies in spirit only (own remark):** the receiver uses the simplest
  run rules, three surprising tiles in a row for the tile fit and two
  losing rounds in a row for the round average. A cumulative sum with a
  fitted threshold would detect a moderate lasting slowdown sooner than
  the average over 16 rounds does. It was not built, and it merits
  reconsideration if a device is seen to degrade slowly to worse than the
  host.
- **Own calc: leave when the record is spent.** Let a shared round take S,
  a host-only round H, and let the record hold the last N shared rounds.
  The device keeps sharing while the mean time on record stays below H.
  One round of length L after N − 1 steady rounds is then tolerated up to
  L = N·H − (N − 1)·S. The device has by then saved (N − 1)·(H − S) on
  record and the stall costs L − H beyond a host-only round, so sharing
  through the record cost no more than the host alone would have. This is
  the rent-or-buy argument of
  [Karlin, Manasse, Rudolph, Sleator 1988](https://doi.org/10.1007/BF01762111)
  [M] with the record as the rent already paid. With the traced values
  S = 8.7 ms and H = 56 ms, a record of 16 tolerates 0.77 s. The earlier
  weight of 0.3 on the newest round tolerated (H − 0.7·S)/0.3 = 0.17 s
  whatever the record, and a stall of 0.25 s cost four host-only rounds
  on top of itself.
- **Own calc: stalls that recur.** With one stall of length L in every m
  rounds the mean is ((m − 1)·S + L)/m, and sharing is right while that
  is below H. Leaving at every stall for a trial interval of I rounds
  gives ((m − 1)·S + L + I·H)/(m + I), which is worse whenever sharing is
  right. With S and H as above, L = 0.25 s and m = 20, sharing averages
  21 ms a round, leaving for four rounds at each stall 27 ms, and leaving
  for the capped interval of 64 rounds 47 ms. An average over the record
  converges to the true mean and so separates the two cases. A weight of
  0.3 on the newest round cannot, because it forgets the rounds between
  the stalls.
- **Does not decide (own remark):** the length of the record. A long
  record tolerates a longer stall and takes longer to leave a device
  whose stalls outweigh it. Sixteen rounds was chosen as the least
  interval at which the receiver already repeats a host-only baseline. It
  is a heuristic. Where two losing rounds follow each other the record
  does not delay anything.

**Where it is used.** `DeviceCost::shared_round` and `WorkCost::observe`
in `src/matrix/assignment.hpp`. The stand-in tests are in
`tests/test_matrix_assignment.cpp`, and the Blackwell runs with a held
tile are in the guide under
[coarse scoring rounds on Blackwell](../../../../docs/matrix-modem.md#coarse-scoring-rounds-on-blackwell).

## 14. Addendum: a share judged by the rounds a quota stops

Added on 10 December 2026 by the author of the receiver change, after
traced runs on a host with a processor time quota fell into two groups. The
three DOIs new to this section resolved at Crossref that day with matching
authors, titles, venues, volumes and pages. All three are tagged [M]: their
content is stated from general knowledge and was not re-read. Turner and
others are cited in section 11 with the pages read there.

- **A quota stops a group once the group has spent it.** Bandwidth control
  grants a control group a quota of processor time per period and stops its
  run queues for the rest of the period once that is spent.
  [Turner, Rao, Rao 2010, pp. 245–254](https://www.kernel.org/doc/ols/2010/ols2010-pages-245-254.pdf)
  [R pp. 245–248] **Applies (own remark):** the receiver runs twice as
  many lanes as the quota has processors, and the host has more hardware
  threads than that, so the lanes can spend a period's quota in half of it.
  Lanes that stand aside during a device session spend less. Their benefit
  shows only as fewer stopped rounds. The gain that judged a standing-aside
  share left stopped rounds out, as section 11 describes for devices, so
  the share that avoids the stops looked no better than the one that
  causes them. A stopped round inside the four test rounds also ended the
  comparison as a loss.
- **Measured on Blackwell: two groups of runs.** On the quota of 27.2
  processors, hopping capture, one adapter, twelve traced runs of the
  fifth session fell into two groups. In three the comparison adopted 27
  to 33 of 54 lanes aside near round 30: their rounds summed to 1.92 to
  2.05 s with 5 or 6 stopped rounds. In nine it did not: 2.20 to 2.47 s
  with 21 to 25 stopped rounds. In one of the nine the four test rounds
  took 7.2 to 7.7 ms against 7.0 to 7.6 ms held, so nothing in a judged
  round told the shares apart. The ninth session repeated it with the
  final build of the fifth (lanes aside late in 1 of 8 traced runs) and
  the overlapped build (3 of 8).
- **Changing conditions call for a counterbalanced order.** Trials that
  give each subject the treatments in sequence remove the subject's own
  trend by reversing the order, as in the double change-over design for
  feeding trials.
  [Cochran, Autrey, Cannon 1941](https://doi.org/10.3168/jds.S0022-0302(41)95480-2)
  [M] Experiments that switch one unit between treatments over time face
  the same trend and, in addition, carry-over from one period into the
  next, and their design and analysis have to allow for both.
  [Bojinov, Simchi-Levi, Zhao 2023](https://doi.org/10.1287/mnsc.2022.4583)
  [M] Performance comparisons in a public cloud interleave the
  alternatives for the same reason.
  [Abedi, Brecht 2017](https://doi.org/10.1145/3030207.3030229) [M]
  **Applies (own remark):** a first version compared 32 rounds of the
  other share with a fading record of the rounds before. In two traced
  runs of the ninth session that record held the devices' first shared
  rounds, about 17 ms each where the rounds after took 5 to 8 ms, and the
  other share was adopted on that difference. It happened to be a good
  share in both. The receiver now runs the held share for 16 rounds, the
  other for 32 and the held share for 16 again, and compares the 32 with
  the 32 around them.
- **Own calc: rounds on both sides cancel a steady trend.** Number the
  rounds so that the held share runs in rounds −32 to −17 and 16 to 31,
  and the other in −16 to 15. Let a round cost c + b·i under the held
  share and r times that under the other. The mean index is −0.5 in the
  other share's rounds and in the held share's, so the ratio of the two
  sums is r whatever b is. Against the 16 rounds before alone the ratio
  is r·(c − 0.5·b)/(c − 24.5·b). With a cost that falls by 1% of c a
  round, an equal share (r = 1) would then read 19% better. The bracket
  removes a linear trend only. A step change inside the comparison still
  passes, and a later comparison has to undo it.
- **Own calc: carry-over sets the length.** The quota is granted per
  period of 100 ms. Quota that rounds with lanes aside leave unspent is
  spent by the next rounds of the same period, whichever share those run.
  A stop therefore belongs to a share only where the share lasts for
  several periods. At the 5 to 8 ms rounds measured here, 32 rounds span
  1.6 to 2.6 periods and hold three or four stops at one in nine rounds.
  The carry-over at each change of share lasts at most one period and
  moves the two shares towards each other, so it can hide a difference
  and cannot make one. Alternating the shares round by round would hide
  it entirely.
- **Own calc: what a comparison costs.** A share that is 20% slower in a
  judged round ends at that round. A share that is 5% behind the rounds
  before it at half its length ends there, after 16 rounds. A share with
  a stop of 3.5 rounds' length in every ninth round, tried from one with
  none, therefore costs about six rounds' worth. A comparison that
  changes nothing waits at least 64 rounds and, after repeated ones, 128.
  With its 16 rounds before and 16 of the other share, such a comparison
  recurs every 96 to 160 rounds and costs 4% to 6% of them. Three of the
  six steps lead to fewer lanes aside, so about half of the comparisons
  are of that kind. These are bounds from the rules and were not measured
  separately.
- **Does not decide (own remark):** how many lanes run in rounds without
  a device session, where every lane spends the quota. The default of
  twice the hardware threads stands there. A share that costs over 20% in
  judged rounds and saves more than that in stops is still given up at
  its first judged round. Stops are few in a block, so two equal shares
  can differ by one stop, which is about 8% of a block's time here.
  The 5% margin does not cover that, and a share may then be adopted that
  is no better. It is also no worse by more than the rules above allow.
  On systems without a stop count only measured pauses bring the longer
  comparison in.

**Where it is used.** `Round::learn_yield` in `src/matrix/assignment.cpp`,
with `yield_stop_block` and `yield_stop_memory` in
`src/matrix/assignment.hpp`. The stand-in tests with a quota and with
stops that no share causes are in `tests/test_matrix_assignment.cpp`. The
tenth session's measurement of the bracket is in the
[routing notes](../../fsk-gpu-routing.md#claimed-rounds-instead-of-planned-splits)
under defect 15, and section 15 has the rules that end a comparison early. The
Blackwell runs are in the guide under
[coarse scoring rounds on Blackwell](../../../../docs/matrix-modem.md#coarse-scoring-rounds-on-blackwell).

## 15. Addendum: stopping a comparison early

Added on 10 December 2026 by the author of the receiver change, after the
tenth Blackwell session. The three sources below were checked at Crossref
on 10 December 2026 for authors, titles, journals, volumes and pages. All
are tagged [M]: their content is stated from general knowledge of the
results and was not re-read. Page 1954 is cited in section 13.

- **A single point beyond a limit is a weak signal.** Control charts add
  runs rules, such as two of three successive points beyond a warning
  limit, because a rule on one point either misses small shifts or gives
  frequent false alarms. Each added rule shortens the run length in
  control as well as out of control, and the exact run lengths follow from
  a Markov chain over the rules' states.
  [Champ, Woodall 1987](https://doi.org/10.1080/00401706.1987.10488266) [M]
- **Looking often needs a stricter look.** A trial that tests at the same
  nominal level at each of several interim looks rejects far more often
  than that level, so a group-sequential design lowers the level per look.
  [Pocock 1977](https://doi.org/10.1093/biomet/64.2.191) [M]
- **Stopping for futility.** Stochastic curtailment ends a trial early when
  the data so far make the final result all but certain either way, at a
  small and computable loss of power.
  [Lan, Simon, Halperin 1982](https://doi.org/10.1080/07474948208836014) [M]
- **Own calc: the single-round rule as a test at every look.** Ending a
  share at its first judged round 20% below the held median is a test at
  each of 32 looks. At the measured rates of such rounds under an unchanged
  share, 1.1% to 4.5% a round, a comparison of 32 rounds meets one with
  probability 1 − (1 − p)^32, which is 30% to 77%. Two in a row occurred in
  0.04% to 0.45% of rounds, 1% to 13% over 32 rounds. In the tenth session
  129 of 232 comparisons ended at one slow round.
- **Own calc: why both a runs rule and cumulative looks.** Two poor rounds
  in a row end a share that is clearly worse in every round within two
  rounds. Cumulative looks at a quarter and at half of the length end a
  share that is moderately worse, by 20% and by 5% of the rounds before it,
  after 8 and 16 rounds. A stand-in share that was 38% slower in every
  round passed the quarter look at 0.815, which is why the runs rule stays
  beside the looks. The thresholds were chosen from these traces and were
  not tuned further.
- **Does not decide (own remark):** the rates come from one host and one
  quota. A host whose rounds vary more would end comparisons more often
  and adopt fewer shares. It would not adopt worse ones.

**Where it is used.** `Round::learn_yield` in `src/matrix/assignment.cpp`.
The stand-in tests are in `tests/test_matrix_assignment.cpp`. The
[routing notes](../../fsk-gpu-routing.md#claimed-rounds-instead-of-planned-splits)
report the comparison counts under defect 16.

## 16. Addendum: a record that confirms itself

Added on 10 December 2026 by the author of the receiver change. The five
sources below were checked at Crossref on 10 December 2026 for authors,
titles, journals, volumes and pages, and are tagged [M]: their content is
stated from general knowledge of the results and was not re-read.

- **Acting on an estimate can stop the data that would correct it.** When
  the action chosen from the current fit does not vary, the observations
  cannot identify the model's parameters, and a certainty-equivalent rule
  can settle on a wrong value that every later observation agrees with.
  [Lai, Robbins 1982](https://doi.org/10.1016/S0196-8858(82)80005-5) [M];
  [Borkar, Varaiya 1979](https://doi.org/10.1109/TAC.1979.1102191) [M]
- **The remedy is deliberate variation in the action.** In pricing with an
  unknown linear demand, the greedy price sequence may converge to an
  uninformative price. Keeping a minimum spread of the chosen prices, which
  shrinks as information grows, restores consistency at a regret close to
  the best possible.
  [den Boer, Zwart 2014](https://doi.org/10.1287/mnsc.2013.1788) [M];
  [Keskin, Zeevi 2014](https://doi.org/10.1287/opre.2014.1294) [M]
- **Nuance: natural variation can be enough.** Where the contexts
  themselves vary enough, a greedy rule explores without being told to,
  and forced exploration only costs.
  [Bastani, Bayati, Khosravi 2021](https://doi.org/10.1287/mnsc.2020.3605) [M]
- **Own calc: the tile record.** A tile's time is modelled as a dispatch
  cost plus a cost for each unit. Tiles of one size n identify only the sum
  a + b·n. With both costs kept non-negative and nothing to separate them,
  the fit gave all of the time to the units. For a device with a dispatch
  cost of 560 µs and 11 µs for a unit, a record of 4-unit tiles says 151 µs
  for a unit, and the traces showed 166 to 171 µs. The share sized by that
  record is again the 4-unit floor, so the action never varies. Sizes vary
  by themselves wherever the equal-finish share changes from round to
  round, which is Bastani's case and the common one here. The rule
  therefore forces a different size only for a record that has never held
  two sizes and whose tiles are small: one timed tile of at least 16 units
  and at least four times the typical one. Its cost is bounded by four
  times a tile already seen.
- **Own calc: keeping what was separated.** After the costs have been
  separated once, later tiles of one size update b with a held at its last
  separated value. Without that, a device whose right share is a few units
  would drift back to the proportional fit and be measured again without
  end. A dispatch cost that later changes is seen as a changed unit cost
  until sizes differ again, which misprices tiles of other sizes for as
  long.

**Where it is used.** `WorkCost::observe`, `WorkCost::unresolved` and
`WorkCost::separating_units` in `src/matrix/assignment.hpp`. The routing
notes report the traced state under defect 17.

## 17. Addendum: what a trial may cost

Added on 10 December 2026 by the author of the receiver change, after the
eleventh Blackwell session, and extended after the twelfth. Lai and Robbins
1985 was checked at Crossref on 10 December 2026 and is tagged [M]. Section
3 holds the sources on exploration that the delegated review read, and
recommendation 5 of section 8 asked for the fixed 24-visit rule to go.

- **Worse alternatives need fewer trials.** An allocation rule with the
  best possible regret samples each inferior alternative a number of times
  that grows with the logarithm of the horizon and falls with the
  alternative's distance from the best. An alternative that is far worse
  is identified by few samples.
  [Lai, Robbins 1985](https://doi.org/10.1016/0196-8858(85)90002-8) [M]
- **Own calc: a budget for repeat trials.** The projection chooser's costs
  drift, so a route that lost must be tried again, which is the constant
  exploration rate of section 3. A trial of a route that takes r where the
  best takes b costs r − b more than not trying. Spread over the n visits
  between two trials that is (r − b) / (n·b) of the best route's time.
  Holding it at a budget β gives n = (r/b − 1) / β. With β = 0.02 a route
  at twice the best is tried every 50 visits and one at fifty times every
  2,450. The fixed 24 visits spent (r/b − 1) / 24 of the best route's
  time: 4% for a route at twice the best, and 144% on the host of defect
  19, where one route was 36 times slower. The interval is never infinite,
  and 24 visits remain the least.
- **Own calc: the second trial.** A route's first measurement c may hold
  its setup, so it bounds the warm time only from above and says nothing
  about how the route compares. A second trial costs up to c again.
  Waiting n visits forgoes at most n·b if the route would have won. The
  rent-or-buy argument of section 10 puts the second trial where n·b = c:
  neither the wait nor the trial can then cost more than the first trial
  did. So n = c / b, and never fewer than 24. Trying after 24 visits
  whatever c was, as the chooser did, costs c against 24·b of the best
  route's time. On the 384-processor host the second Vulkan trial took
  0.69 to 0.74 s where 24 visits of the processor route took 0.10 s. The
  shorter of the two measurements is kept.
- **Own calc: one model across shapes.** Shapes of ready work that differ
  in their rows, and in how those rows group into starts, are served by
  one route with a cost for the call and a cost for each row, both
  non-negative, as in section 1. A route's time T at m rows then says what
  a trial at k rows costs at least: T where k ≥ m and T·k/m where k < m.
  Where that is above the best route measured in the new shape, the first
  trial there waits. With T a settled time the trial is a repeat trial of
  a route at that bound and is spaced by the same budget. With T a single
  measurement it is spaced as a second trial: until the best route has
  taken that long in the new shape. The estimate is one-sided. It defers
  trials and never selects a route. It fails where the model does, for
  example where a route's time falls with more rows.
- **Measured.** On the 384-processor host with the earlier rules, a
  hopping run of 189 assignments held a first CUDA FFT trial of 0.65 to
  1.00 s and repeats of 13 to 27 ms, a first Vulkan trial of 0.87 to
  0.95 s, a second of 0.69 to 0.74 s, and a first Vulkan trial of 0.49 to
  0.51 s in the shape of the capture's last group, visited twice. The
  processor route took 4.2 ms for an assignment. With the second-trial
  rule and the wider estimate the run held one CUDA FFT and one Vulkan
  trial. Over 8 seeds a build, alternating, the whole run took 4.39 s
  (4.01 to 4.80) against 5.34 s (4.38 to 5.70) with two adapters and
  4.49 s (3.89 to 5.06) against 5.17 s (4.64 to 5.67) with one, shorter in
  16 of 16 pairs. On 27 of that host's processors, where the Vulkan trial
  seldom came due within a run, the builds were level: 3.39 against
  3.32 s, 3 of 8 pairs. The flat capture has no device trial in either
  build and read 3.04 against 2.89 s, 2 of 8 pairs, which is that host's
  run-to-run spread. The measured build scaled the estimate for the last
  group's shape by a quarter where the source now scales it by a half. Both
  put that trial beyond the shape's two visits.
- **Does not decide (own remark):** the size of a route's first trial. A
  first device trial still takes a whole assignment, 0.65 to 1.00 s on
  that host against 4.2 ms. A trial on a slice of the rows would bound its
  cost and was not built. A route whose setup alone makes its first
  measurement long is confirmed later than before, by at most the time
  that measurement took.

**Where it is used.** `StrategyCosts::repeat_interval` and
`StrategyCosts::deferred` in `src/matrix/strategy_costs.hpp`, with their
test in `tests/test_matrix_simulation.cpp`.

## 18. Addendum: the last units of a job

Added on 10 December 2026 by the author of the receiver change. The two
sources below were checked at Crossref on 10 December 2026 for authors,
titles, journals, volumes and pages, and are tagged [M]: their content is
stated from general knowledge of the results and was not re-read. Aspnes
and others 1997 is cited in section 4.

- **Indivisible tasks on processors of different speeds.** Assigning each
  task to the processor that would complete it soonest, given what it
  already holds, is the standard heuristic for independent tasks on
  non-identical processors, with worst-case bounds that depend on the
  number of processors.
  [Ibarra, Kim 1977](https://doi.org/10.1145/322003.322011) [M]
- **Starting a task on whichever processor is free is not that rule.**
  List scheduling on uniform processors gives a task to a free processor
  without asking whether a faster one would finish it sooner, and its
  worst case grows with the number of processors.
  [Cho, Sahni 1980](https://doi.org/10.1137/0209007) [M]
- **Own calc: where the divisible share is wrong.** Section 1 sizes a
  device's share as if the host's remaining work could be split among its
  lanes without limit: n units on L lanes at h for a unit end after about
  n·h / L. With n below L the true end is h, since no unit ends sooner
  than one unit time. In a traced round with 147 lanes, both devices
  declined the last 27 coherent units because the host was expected to
  need 27·h / 147, about 0.18 of a unit time. The devices had returned at
  3.2 to 3.3 ms. Host lanes began coherent units of 0.96 ms each from then
  on, and the round ended at 6.2 ms. A device needed about 0.86 ms for a
  tile of 27 units, so about 4.4 ms was possible. A device therefore
  takes every unit it would finish within h: up to (h − a) / b units for a
  dispatch cost a and a unit cost b.
- **Own calc: the host's side, and its regret.** A lane that begins a unit
  finishes it at h from now. A device in session, due back at t, would
  finish the n units left at max(t, now) + R, with R its time for them
  including the dispatches they need. The round cannot end before the tile
  in flight returns. If the lane waits and the device is as expected, the
  job ends h − (max(t, now) − now) − R sooner. If the device is late, the
  wait costs at most R, since a lane that had started at once would still
  have waited for the tile. The lane waits where the expected saving is at
  least that worst case: max(t, now) + 2R < now + h. Giving up after some
  lateness was considered. A lane that gives up starts a unit that ends h
  later, and the device may return just afterwards, so giving up can cost
  up to h − R, which is more than waiting can. No give-up rule is used.
  Where the device returns and declines the units, the wait cost one unit
  time once.
- **Does not decide (own remark):** the start of a round. Lanes take units
  before any session has said when its tile is due, so on a host with more
  lanes than a job has units the lanes can hold every unit of a job at the
  first instant. Taking a unit back from a lane that has begun it is
  spoliation (section 2) and needs one owner per unit decided before
  either result is stored.

**Where it is used.** `within_one_unit` in `src/matrix/assignment.hpp`, and
`Round::device_finishes_first` with its use in `Round::host` in
`src/matrix/assignment.cpp`. The routing notes report the trace and the
measured effect under defect 21.

## 19. Addendum: waking many waiters

Added on 10 December 2026 by the author of the receiver change. The two
sources below were checked at Crossref on 10 December 2026 for authors,
titles, journals, volumes and pages, and are tagged [M]: their content is
stated from general knowledge of the results and was not re-read.

- **A barrier through one lock costs time in proportion to its waiters.**
  Tree and tournament barriers let processors signal each other along a
  tree, so that the time to release p waiters grows with the logarithm of
  p. [Hensgen, Finkel, Manber 1988](https://doi.org/10.1007/BF01379320) [M]
- **Each waiter on its own location.** Synchronization scales where each
  processor waits on a location that only its releaser writes, so that a
  release touches one waiter's state and no shared one. The same work
  gives a tree barrier whose wake-up passes down a tree.
  [Mellor-Crummey, Scott 1991](https://doi.org/10.1145/103727.103729) [M]
- **Own calc: the condition variable's herd.** `notify_all` on one
  condition makes every waiter runnable, and each must take the shared
  mutex before it returns from its wait. The last of p waiters therefore
  starts after p lock hand-offs, and it takes the lock again to leave.
  With a place for each lane and a tree of fan-out 4, the last lane starts
  after about log4(p) wake-ups in sequence, four levels for 162 lanes, and
  no two lanes share a lock. A lane that is not waiting is passed over by
  the lane that reached it, which then wakes that lane's part of the tree
  itself, so a busy lane does not cut the others off. Wake-ups are counted
  at each place, so one that arrives before the wait is not lost.
- **Does not decide (own remark):** the fan-out. Four was not tuned. A
  larger one shortens the tree and lengthens what each waker does before
  it starts its own work.

**Where it is used.** `Parking` in `src/matrix/parking.hpp` for the lanes
of a round, and the parked lanes of `EnergySearch::Impl::parallel` in
`src/matrix/energy_search.cpp`. The routing notes report the measured
effect under defects 18 and 20.
