# Matrix FSK receiver design review

The original brief asks for a one-way modem that can keep up when reception is difficult. Keep the one-tone lattice as an experimental reference. A fast transform, a high score at the true frequency, and successful decoding on a Gaussian channel answer different questions. For a configuration to be usable, the receiver must also score absent blocks, search its full public uncertainty, and finish processing before input accumulates. The concise FSK specification defines the current format and receiver requirements. This review traces their choices to measurements and calculations. The [dated design study](fsk-design-study.md) preserves detailed calculations under the original section numbering cited by older research and experiment records. [Original brief](../../_appraisal/matrixModem.md) · [FSK specification](../../_appraisal/matrixModem-FSK.md) · [earlier evidence map](Sol-6.2/research-pass-index.md)

| Decision | Evidence and scope |
| --- | --- |
| Make reliable first-attempt delivery of a ten-bit word the first qualification priority. Choose spacing and tone duration for the link, then use the shortest schedule whose copies and interleaving meet the delivery target. | [Profile selection](../../_appraisal/matrixModem-FSK.md#short-word-airtime) · [First-attempt qualification](../../_appraisal/algorithms-matrixModem/block-reception/README.md#receiver-qualification-requirements) |
| Keep one coding construction. Copy count and tone duration set the short-word rate. Increasing word width increases the candidate count and needs its own qualification. | [Coding gain, rate and receiver cost](fsk-coding-gain.md#choosing-an-effective-rate) · [Ten-bit format](../../_appraisal/matrixModem-FSK.md#payload-and-codeword) |
| Use a sample-domain reference for shifted windows. Keep the fast cell simulator for the subset whose means and joint noise covariance it reproduces. Preserve per-tone evidence for channels where strong projections can cancel in a coherent sum. | [Finite windows and multipath](fsk-lattice-validity.md) · [Static two-ray cancellation](fsk-lattice-validity.md#when-the-tones-survive-but-their-coherent-sum-vanishes) |
| Specify the search in physical frequency and drift units. Check a transmitter trajectory derived independently of receiver templates and include off-grid boundaries. | [Search geometry and benchmark corrections](fsk-search-validity.md) |
| Count distinct received codewords after placement and erasures. A minimum number of tone slots is a length constraint. For long deliveries, qualify the shortest usable receive window and losses within it. | [Finite code and burst losses](fsk-code-identifiability.md) · [Daily-window design](../../_appraisal/matrixModem-FSK.md#interleaving-across-a-long-message) |
| In the two-family reference, give the per-tone and coherent families half the block’s false-word budget each. Calibrate the maximum within each family separately. An admitted per-tone word takes priority. Evaluate the combined rule on quiet, active words and sequences through physical completion. | [Presence and quiet decisions](fsk-presence-calibration.md) · [native block experiment](../../_appraisal/algorithms-matrixModem/block-reception/README.md) |
| For operator-read short words, size initially to 10⁻⁴ raw false admissions per quiet block. Express the achieved rate per listening day and measure wrong active words separately. | [Listening exposure and interpretation of decrypted words](fsk-presence-calibration.md#how-often-an-operator-sees-a-false-word) · [one-bit and ten-bit sizing](../../_appraisal/algorithms-matrixModem/fsk-lattice/results/admission_tradeoff.md) · [frozen-threshold experiment](../../_appraisal/algorithms-matrixModem/block-reception/README.md#one-false-admission-per-ten-thousand-quiet-blocks) |
| For an intact signal weakened by antenna mispointing, size the profile for off-axis received power. Compare waterfall visibility and ordinary word recovery on the same samples. Keep distortion searches opt-in so weak or quiet blocks retain the full ordinary receiver budget. | [Receiver search](../../_appraisal/matrixModem-FSK.md#receiver-search) · [Pointing-loss research and historical §8.1 method](fsk-visible-signal-recovery.md) · [Paired pointing-loss test](../../_appraisal/algorithms-matrixModem/block-reception/pointing-loss.md) · [Optional fault experiments](../../_appraisal/algorithms-matrixModem/block-reception/fault-tests.md) |
| Score two consecutive full quiet blocks to close an open message. Configure geometry and resource limits locally. | [Physical completion and received-content boundary](../../_appraisal/matrixModem-FSK.md#block-decision-and-completion) · [Observed outage and missing-input controls](#receiver-evidence) |
| Assign ready transforms and scoring work to qualified CPU and GPU routes. Choose by completed work and backlog on difficult inputs, including quiet and unsuccessful searches. | [Receiver processing flow and rebalancing](../../_appraisal/matrixModem-FSK.md#processing-limits) · [Assignment evidence](#assigning-work-across-cpu-and-gpu) |
| Include shared-input traffic and memory placement when dividing assignments. Retain valid immutable maps, compact required rows and distinguish logical copy counts from hardware bandwidth measurements. | [Memory-locality requirements](../../_appraisal/matrixModem-FSK.md#memory-locality-and-assignment-boundaries) · [Residency, overlap and measurement boundaries](fsk-gpu-routing.md#rows-maps-and-readback-bandwidth) |

The [waterfall and coding diagrams](../../_appraisal/matrixModem-FSK.md#reading-the-transmit-format) explain what happens to one transmitted word. The [native waterfall record](../../_appraisal/algorithms-matrixModem/block-reception/README.md#reproduce-the-transmit-waterfall) gives the signal, aperture, display assumptions and reproduction commands.
The [detector-display analysis](fsk-detector-display.md) reconciles waterfall visibility, phase after a selected fit, branch decisions and receiver service. The [native display replay](../../_appraisal/algorithms-matrixModem/detector-ui/README.md) exercises these distinctions with the experimental receiver's actual observations and scores.

## Integration and profile selection

The FSK interface carries encrypted words and configured schedule addresses. The
application supplies either the shared v4 keyfile material or the published zero key.
The length-preserving confidentiality construction combines AES-256-CTR and
Serpent-256-CTR keystreams before coding. Matrix address serialization, rounding ties
and interoperability vectors remain open. The raw 24-bit word stream also leaves
final-byte framing and file integrity unspecified. [Key and stream design](Opus-5.5/09-keys-schedules-spectrum-and-stream-contract.md)

Hours-long transmissions make retries costly. Qualify a single ten-bit word at
the weakest required received power and loss conditions before optimizing a
longer payload. A delivered short command can let operators arrange a faster
link. Choose spacing and tone duration for the expected spread and coherence,
then size copies and interleaving for one scheduled attempt. A shorter format
earns its reduced airtime when the complete receiver still meets the delivery
and quiet-admission targets. [Short-word specification](../../_appraisal/matrixModem-FSK.md#short-word-airtime) · [Effective-rate trade-offs](fsk-coding-gain.md#choosing-an-effective-rate)

Choose the tone length and repeats for ordinary recovery of intact signals visible
on the receiving station's waterfall after antenna pointing loss. Use the expected
off-axis power, channel spread and delivery deadline. Apply the configured 3, 6, 10,
13, 16 or 20 dB margin to remaining uncertainty after accounting for pointing loss
once. The ordinary receiver scores the data independently of waterfall visibility.
[Profile comparisons](#choosing-tone-length-and-power-constraints) · [Pointing-loss qualification](fsk-visible-signal-recovery.md)

The native reference's current coverage and the requirements for timing, calibration
and complete-service measurements are maintained with its experiment records.
[Implementation status](../../_appraisal/algorithms-matrixModem/block-reception/README.md#implementation-status)
· [Receiver qualification requirements](../../_appraisal/algorithms-matrixModem/block-reception/README.md#receiver-qualification-requirements)

## Keeping findings outside the specification

The specification records the proposed format and receiver requirements. Its
supporting lessons must remain understandable in the relevant research and
experiment documents without requiring a reader to reconstruct them from the
specification.

- **Scientific reasoning and interpretation:** extend the relevant topic note in
  `_ref/algorithms-matrixModem/`. Keep the mechanism, assumptions, literature
  citations, theoretical counterexamples, competing explanations and applicability
  limits together. Cross-check new findings against the existing evidence and
  relevant primary literature, including recent results that change an assumption.
  Record why an alternative was rejected or remains conditional,
  and what evidence would justify reconsidering it. The [topic notes and literature
  reviews](Fable-5.2/README.md#notes) and [broader research evidence map](Sol-6.2/research-pass-index.md#evidence-map)
  provide homes for waveform, coding, interference, propagation and computation
  findings beyond the receiver topics above.
- **Experimental evidence:** keep new native experiment code, protocols and test
  documentation under `_appraisal/algorithms-matrixModem/`. The relevant record
  carries the configuration, frozen decisions, controls, positive and negative
  outcomes, uncertainty, source identity and reproduction commands. Link the
  interpretation to that record; a favorable count alone is not the finding.
- **Current design consequences.** Reconcile the result with the native implementation,
  this review and its topic guide. Update the specification when the waveform, receiver
  requirement, selected algorithm or configuration changes, linking the changed requirement
  to its supporting explanation. State the scope of reference algorithms and keep backend
  choices, such as cache object identity, transfer padding or host refinement, with their
  implementation contract. A different implementation can qualify against the same
  reception and complete-service requirements; its existence does not waive the current
  implementation's checks. Record implementation status and qualification procedures
  in the experiment documentation. Keep unresolved alternatives
  and their evidence in the research note. Update the existing indexes when a new topic needs a
  discovery path. New research documents belong under
  `_ref/algorithms-matrixModem/`; `docs/` continues to distinguish experimental
  Matrix findings from the application's qualified operating contracts.

Preserve dated research and its citations when later evidence changes the
interpretation. Add a correction and cross-reference with its source and scope;
do not silently replace the earlier result. In particular, keep a measured gain
beside its losses, computational cost, failed checks and untested regimes. The
[fractional-timing interpretation](fsk-timing-coverage.md) and its
[experiment record](../../_appraisal/algorithms-matrixModem/block-reception/timing-coverage.md)
illustrate this division: the former explains phase coverage and aperture limits;
the latter retains paired outcomes, calibration, controls and provenance.

Use exact or bounded checks for theoretical failure cases, then measure the
smallest receiver experiment that distinguishes the candidate responses. Compare
complete service on difficult inputs before accepting a shortcut that improves
an easy case. [Preparation and compute guidance](../../_appraisal/algorithms-matrixModem/block-reception/README.md#experiment-compute)

## Receiver evidence

The two-family configured-calendar reference and the later blind soft receiver
have distinct decision rules and qualification boundaries. The former's branch
budget, per-tone priority and quiet-admission results cannot calibrate the latter's
unknown-arrival search. End-to-end qualification still requires DATA-owned timing,
independent DATA evidence with Helper enabled, explicit false-admission budgets
and physical completion. Display each algorithm's actual decision and label supporting
evidence separately. [Soft-combining research](fsk-soft-combining.md) ·
[Blind acquisition and its limits](fsk-blind-helper-acquisition.md) ·
[Decision-display interpretation](fsk-detector-display.md)

**Timing coverage is separate from an offset relative to the central FFT.** The
original coherent and pointing trials use ±32-sample arrivals, both present in
their five-candidate coherent timing bank. The [fractional-timing study](fsk-timing-coverage.md)
tests arrivals between those candidates with a separately calibrated 513-point
bank, retaining the per-tone fallback and every word and coherent rung. It also
keeps phase correction separate from moving an observation's boundary samples.
On paired uniform fractional arrivals at 15 dB, correct joint admission rose
from 15/120 to 106/120; on the old grid-matched arrivals it fell from 105/120
to 92/120 after recalibration. Both protected the same 100/120 phase-reset
recoveries through the per-tone route. These conditional gains and losses,
the 3/400 quiet admissions for each bank, and the measured work belong together;
the wider bank has no attended-target qualification.

At 18 dB of block energy over noise density, the original six-hypothesis per-tone-only receiver for ten-bit words admitted the correct word on 125/160 one-path blocks and 12/160 two-path blocks. The second fixture splits the same nominal power between a direct ray and an echo delayed 2.5 ms and shifted by 12.5 Hz. It retained the same samples across timing and spectral hypotheses. On a fresh paired holdout, adding two-bin apertures raised the count from 15 to 40 of 160 on that echo. The expanded search lost ten single-path admissions, and the counts were 20 and 19 on a 9.375 Hz echo. Both thresholds were trained for a nominal 1% false-presence budget. Five of 400 independent noise-only blocks crossed the original threshold. These are decisions on a specified configured calendar with public test schedules and nominal transmitted energy, including both frontend and decoder losses. [Test protocol and counts](../../_appraisal/algorithms-matrixModem/block-reception/README.md)

A second comparison gave a more transferable gain on these fixtures. The receiver tried a six-rung coherent sum over all 1,024 candidate words and reserved half the nominal 1% false-admission budget for its per-tone fallback. At 18 dB, correct two-ray admissions rose from 15/120 with the per-tone baseline to 115/120 with the joint decision. At 15 dB they reached 39/120 on the two-ray path. On a path that reset phase every tone, allocating the smaller per-tone budget reduced correct admissions at 18 dB from 105/120 to 91/120. The joint rule had 3/400 false admissions on its noise holdout. These paired results show why the division of the false-word budget must be tested on the weakest required path even when both families use the same input. [Coherent and per-tone comparison](../../_appraisal/algorithms-matrixModem/block-reception/README.md#coherent-branch-and-protected-per-tone-fallback)

The original per-tone-only receiver closed prematurely on two completely extinguished transmitted blocks. Their samples had the same law as physical quiet. One extinguished block followed by a recovered word remained an interior erasure in both the per-tone-only and joint receiver tests. In a separate joint test, unavailable samples interrupted the run of scored quiet. These results distinguish loss of the transmitted signal from loss of the receiver’s observations. [Matrix outage sequences](../../_appraisal/algorithms-matrixModem/block-reception/README.md#original-six-hypothesis-bank) · [Joint receiver and missing-input checks](../../_appraisal/algorithms-matrixModem/block-reception/README.md#coherent-branch-and-protected-per-tone-fallback) · [Historical identical-input control](../../_appraisal/highFidelity-triple_Robust_Modem/hf-fragment-integrity.md#exact-native-input-ambiguity-under-an-outage)

The corrected sub-9 kHz search also ran on a full RTX PRO 6000 Blackwell Server Edition. All four tested routes recovered the planted parameters within the tested candidate batch. At 13 dB block energy the 10-bit word error counts were 91/8,192 at the known oscillator hypothesis and 1,257/8,192 searching 696 possibilities. At 15 dB the counts were 0 and 49. The trials used one timing offset, signal present and on-grid offsets. They establish a payload-selection cost of searching this grid. They do not calibrate a quiet-block threshold or quote service for a full 24-bit stream. [Actual device and bounded run](../../_appraisal/algorithms-matrixModem/search-validity/device-validation.md)

## Short-word airtime

**One bit with known arrival and no quiet decision.** For two equiprobable, always-present waveforms in white Gaussian noise, antipodal signalling with known phase attains the minimum error `Q(sqrt(2E/N₀))` at received energy `E`. At error `10⁻³` it requires `E/N₀ ≈ 4.775` in linear units. At continuous received `C/N₀ = +10 dB-Hz`, the corresponding airtime is **0.477 s**. This benchmark assumes suitable signal dimensions and no fading or search. A lower received power raises the time in inverse proportion. [Polyanskiy, Poor and Verdú, 2011, Theorem 2 and Eq. 30](https://people.lids.mit.edu/yp/homepage/data/journal_eneff.pdf)

**Add a quiet state.** Even with known timing, phase and channel, require each of `M` words to be accepted correctly with probability at least `1−ε`. On quiet, the disjoint word decisions have total probability at most `α`, so some word has quiet probability at most `α/M`. For that word the Gaussian likelihood-ratio bound against quiet gives `E/N₀ ≥ [Q⁻¹(α/M) + Q⁻¹(ε)]²/2` at a common energy ceiling. For `α = 10⁻⁴`, `ε = 10⁻³` and `C/N₀ = +10 dB-Hz`, the lower bounds are **2.44 s** for two words and **3.44 s** for 1,024. These are optimistic bounds. They leave joint achievability, finite-bandwidth geometry, timing uncertainty and fading to the actual design. The calculation follows Eq. 22 with a quiet-budget constraint in place of the always-present decision partition. [Gaussian testing bound](https://people.lids.mit.edu/yp/homepage/data/journal_eneff.pdf)

**Matrix sizing and calibration.** At 400 nuisance hypotheses per word, ten bits at 10⁻⁴ cost 5.9% more modeled weak-tone airtime than one bit at 10⁻⁶, or 27.5% more than one bit at 10⁻⁴. Both calculations hold the true-template miss probability at 10⁻³. A wrong-word winner can still occur when the true template passes. In the one-cell fading comparison, the maximum of 19,999 quiet training scores set each family’s cutoff for the nominal 10⁻⁴ joint target. The joint rule admitted one of 30,000 fresh quiet blocks. The exact one-sided 95% upper bound of 1.58 × 10⁻⁴ missed the design target. At fixed airtime, relaxing further to 1% recovered 43 additional correct words in 120 slow-fading trials at 18 dB. In 120 fast-fading trials at the same energy it gained two correct words and admitted two wrong ones. The trials counted receiver decisions before operator interpretation. [Modeled airtime](../../_appraisal/algorithms-matrixModem/fsk-lattice/results/admission_tradeoff.md) · [Measured outcomes and reproduction](../../_appraisal/algorithms-matrixModem/block-reception/README.md#one-false-admission-per-ten-thousand-quiet-blocks)

## Operating assumptions

The bandwidth of the tone-position grid, the main lobe of one rectangular tone, the occupied bandwidth of the radiated waveform and the allowable bandwidth under a particular rule are separate quantities. Where the US definition in §2.202(a) applies, occupied bandwidth integrates power and leaves 0.5% in each tail. A pointwise 26 dB spectral mask needs its own reference power and measurement conditions. For specified RTTY/data operation, §97.307(f)(3) gives the 2.8 kHz limit with exceptions. [47 CFR §2.202](https://www.ecfr.gov/current/title-47/section-2.202) · [47 CFR §97.307](https://www.ecfr.gov/current/title-47/section-97.307)

A published all-zero schedule lets others run the same receiver. US amateur operation has separate rules for one-way traffic, obscuring meaning, station identification and allowable emission types on each band. A private encrypted payload intended to obscure meaning cannot be assumed usable for ordinary amateur traffic. The 8.27 kHz example is outside the US amateur allocations. The absence of a listed limit below 9 kHz in the general Part 15 field-strength table provides no determination for a particular site or transmitter. Its modeled 10 kW is antenna-system input. The cited radiated power of 5.5 mW to about 0.3 W depends on antenna geometry and voltage. [Earlier operating review](Opus-5.5/09-keys-schedules-spectrum-and-stream-contract.md) · [§97.111](https://www.ecfr.gov/current/title-47/section-97.111) · [§97.113](https://www.ecfr.gov/current/title-47/section-97.113) · [§97.119](https://www.ecfr.gov/current/title-47/section-97.119) · [§97.301](https://www.ecfr.gov/current/title-47/section-97.301) · [§97.305](https://www.ecfr.gov/current/title-47/section-97.305) · [§15.209](https://www.ecfr.gov/current/title-47/section-15.209) · [antenna study](../highFidelity-triple_Robust_Modem/Astra-6/10-sub9khz-antenna.md)

## Assigning work across CPU and GPU

**November 29, 2026 native blind-receiver update.** The current receiver reuses
validated immutable keyed maps in its Vulkan session and uploads only the capped
rows used by each assignment. On the fixed Blackwell 32-group miss, map writes
fell from 128 MiB to 4 MiB with unchanged rows, results and decisions. The paired
complete receives became faster. On Radeon, the prepared-input comparison reduced
host upload time without demonstrating a lower total assignment time. The
[experiment record](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#bandwidth-and-mapped-memory)
retains exact timings, PCIe counter boundaries, binaries and controls. GPU and
shared system DRAM traffic remain unmeasured. The earlier synthetic queue results
below retain their separate scope.

Disjoint scoring portions still share input rows. The
[routing study](fsk-gpu-routing.md#rows-maps-and-readback-bandwidth) records the
current contiguous split, a proposed aperture-phase split and their different
traffic bounds. It also identifies possible reuse of aperture powers before
group-dependent normalization. Neither proposal is an implemented optimization
or a demonstrated service gain. CPU FFT and normalization were the largest
measured stage after map reuse on the Blackwell miss, which identifies a cost
to investigate without establishing that it is bandwidth-bound. These findings
update the assignment requirements while preserving the need for same-input,
complete-service comparisons on each device.

**A route that wins one stage can slow the block.** The native queue prototype on a full RTX PRO 6000 Blackwell Server Edition used a 13-thread host executor. It timed transform batches and candidate searches on two executors, and released a block's searches only after its transform batches finished. On the transform-heavy queue, the best tested fixed assignment took 0.492 s and the adaptive assignment took 0.549 s. With a second GPU load on the mixed queue the best tested fixed assignment took 5.488 s and the adaptive one took 5.176 s. Across all five queues the adaptive time was 0.943–1.116 times the best tested fixed time. One case used an artificial GPU wait. The route costs started cold after kernel warm-up. These figures describe the recorded workloads and hardware. [Native scheduler and workload definitions](../../_appraisal/algorithms-matrixModem/fsk-lattice/lattice_gpu.cu) · [Five measured queue comparisons](../../_appraisal/algorithms-matrixModem/fsk-lattice/results/gpu/schedule.out)

The distinction that matters for live reception is what the search **consumes**. The prototype enforced transform-before-search ordering and timed an upload on its CPU transform route. Its search read separately prepared evidence tables. A live test must pass each block's actual projections to its search and count those transfers, buffer lifetimes, branch scores and ordered quiet decisions. The separate queue-time calculation combines measured stage rates and omits dependencies and transfers. Only the running prototype exercised their scheduling order. [Arithmetic model and assumptions](../../_appraisal/algorithms-matrixModem/fsk-lattice/results/scheduling_model.md) · [Proposed routing policy](fsk-design-study.md#134-routes-and-scheduling-rule)

This qualification matters most near the workspace ceiling. Gonthier, Marchal and Thibault (2025) measured Cholesky and LU factorizations with limited memory. Choosing tasks that reused resident data and controlling evictions improved completion when data exceeded available memory. Their scheduler performed comparably to alternatives when memory was ample. For Matrix this suggests comparing two ways of ordering the *same* complete search: keep a projection tile resident for the candidate batches that need it, or reassign those batches to an idle device and pay any transfer cost. The useful outcome is backlog cleared before the oldest deadline at the measured peak workspace. The paper's linear-algebra timings supply no Matrix speed estimate. [Gonthier et al., *Journal of Parallel and Distributed Computing*](https://doi.org/10.1016/j.jpdc.2025.105170)

Bound exploratory work by elapsed time and scratch space. A probe every twentieth portion can consume more than half the time if it takes twenty times as long as an ordinary portion. Use existing qualified costs when the oldest block has too little slack. A persistent error in predicted backlog clearance warrants a complete-service comparison of the leading assignments. Its result determines when a change helps on that device. [Historical scheduler and live-receiver limits](fsk-design-study.md#134-routes-and-scheduling-rule)

## What reducing the work can buy

The earlier 0.4 s calculation has a specific premise. In weak independent energy observations, the per-tone mean excess is proportional to received power and the noise standard deviation of a sum grows as the square root of the count. Keeping a fraction `f` of equal-quality tones therefore costs approximately `−5 log10(f)` dB of received power at fixed duration. In a coherent matched filter the output SNR is proportional to retained signal energy. Equal-quality samples then cost `−10 log10(f)` dB, even with the correct timing, channel and frequency. [Original geometry and results](../../_appraisal/algorithms-matrixModem/fsk-lattice/results/lattice_receiver_section8.md) · [reproduce the bounds](../../_appraisal/algorithms-matrixModem/calc/retained_work.py)

| Retained tones | Weak independent energy | Coherent reception | Speedup if half the serial cost scales with tone count |
| ---: | ---: | ---: | ---: |
| 63% | 1.00 dB | 2.01 dB | 1.23× |
| 50% | 1.51 dB | 3.01 dB | 1.33× |
| 40% | 1.99 dB | 3.98 dB | 1.43× |

For serial cost with tone-dependent share `s`, the ideal speedup from that reduction is `1 / (1−s+s f)`. A parallel pipeline needs a measured change in its limiting stage, including preparation and memory traffic. The default per-tone decoder can still require 32 table lookups per message per hypothesis after thinning. A fixed thinning mask also has no worst-case sensitivity guarantee. A burst channel can deliver all the usable tones on the discarded part. The included 32-tone constructed example gives zero retained signal energy after keeping half the tones. A randomized mask independently chosen from the channel law can support a probabilistic claim with a stated outage risk. Qualification needs the joint mask, schedule, channel and decision rule. [Original fixed-work argument](https://www.cs.cmu.edu/~18742/papers/Amdahl1967.pdf) · [earlier scheduling measurements](Fable-5.2/computation-and-simulation-speed.md)

Reusing work can itself reduce the maximum size of a search if it requires retaining an oversized table. For a 24-bit block with 32 symbols, storing a byte for every symbol of every candidate takes 512 MiB before indexing positions, timing hypotheses or windows. The affine symbol map permits split tables indexed by the upper and lower 12 bits of a message. Two byte tables per symbol then require 256 KiB and one XOR per lookup, as in the measured candidate kernels. With 420,000 tones, a single tone-by-position array of packed complex four-bit values over 352 positions takes 147,840,000 bytes per alignment. Admit bounded tiles and compare recomputation with retaining each array over its actual lifetime. Both routes must evaluate the same candidates. [Existing split-table benchmark](../../_appraisal/algorithms-matrixModem/sub9-fsk-rate/decode_gpu.cu)

Operand precision and accumulation range need separate declarations. With `N=32L` tones, additive evidence in 0…15 gives a per-symbol sum as large as `15L`. At the draft's approximately 420,000-tone scale this is 196,875, requiring 18 unsigned bits. After exact quarter-turn rotations of bin components in −7…7, the largest whole-block squared magnitude is `98N²`, requiring 44 unsigned bits for 420,000 tones. Fractional phase rotations and other scales need their own bound. A kernel timed with 16-bit tables or an FP16 output on short blocks does not establish an exact accumulator or even sufficient range on long blocks. Implementations can partition, widen or explicitly rescale, with score ordering and threshold calibration checked on the resulting representation. [Integer calculation](../../_appraisal/algorithms-matrixModem/calc/retained_work.py) · [existing precision review](Opus-5.5/07-matrix-hardware-and-precision.md)

## Choosing tone length and power constraints

The historical duration calculation uses the attended target with the former 32-hop
minimum. In the HF per-tone approximation at 400 nuisance hypotheses per word,
reserving half of 10⁻⁴ for the per-tone family gives a deflection requirement of 88.75.
The isolated historical 10⁻⁶ calculation gives 99.98. This is an 11.2% difference before
rounding. At +10 dB-Hz the 4 s hop still takes at least 128 s, even where the older
one-cell table quoted 13–14 s. At −10 dB-Hz and 0.1 Hz full Doppler width, the same hop
takes 58,428 s with one-cell tones and 3,712 s with held tones in this model. The 32-hop
floor, actual active samples and exactly 32L transmitted tones enter both comparisons.
These are estimated transmit periods for threshold crossing under that rule. The current
draft permits a one-copy word in two 4 s hops when its configured loss target is met.
That 8 s calendar needs its own reception qualification. An isolated word requires
another two scored quiet periods for physical closure. [Block calendar and physical completion](../../_appraisal/matrixModem-FSK.md#block-coding-and-calendar) · [Historical sizing calculations](fsk-design-study.md#10-sizing-and-expected-duration) · [Repetition, periods and per-tone metric](../../_appraisal/algorithms-matrixModem/fsk-lattice/results/attended_hf_durations.md)

On the sixteen-position, 10.24 s tone profile below 9 kHz, ideal whole-block coherence at
−37 dB-Hz gives 3.17 days for transmission. Combining for at most 128 tones at a time
gives 29.0 days on the same transmitted format. Finite coherence therefore matters even
when the search finds the correct offset. Each partial final window includes only the
energy actually sent and contributes its own noise to the test. The theoretical model uses
the central and noncentral chi-square laws of normalized squared magnitudes in independent
complex Gaussian noise. Gil, Segura and Temme treat inversion of the corresponding
noncentral tails. The empirical admission experiment has estimated noise, quantization
and competing word decisions and needs separate calibration. [Window and hop calculations](../../_appraisal/algorithms-matrixModem/fsk-lattice/results/attended_coherent_duration.md) · [Gil, Segura and Temme](https://arxiv.org/abs/1404.0302) · [Receiver calibration](fsk-presence-calibration.md)

A fixed-duration comparison used the same 10.24 s of diffuse channel and noise for both waveforms, 10 payload bits, 352 positions and equal block energy. The 160 ms format sent 64 tones with two looks per code symbol. The 320 ms format sent 32 tones with one look per symbol. At 18 dB block energy and 0.5 Hz Doppler spread, longer tones raised correct per-tone admissions from 81 to 98 of 120 (24 paired gains, seven losses), and correct joint admissions from 90 to 101. At 20 Hz and the same energy, the joint rules admitted only 0 and 3 correct words. At 22 dB they reached 81 and 85. These results compare two whole profiles in a single frequency-flat Gaussian fading model with 32 Doppler components. Both lack adequate sensitivity on the wider spread at 18 dB. [Shared-input comparison and calibration](../../_appraisal/algorithms-matrixModem/block-reception/README.md#one-cell-versus-two-cell-hf-tones)

The 32-component approximation matters more on the fast path. With block power normalized to mean one, its reciprocal variance measures how much independent fading is averaged over a block. At 0.5 Hz this measure was 9.30 for the fixture and 9.40 for a continuous Gaussian Doppler spectrum. At 20 Hz it was 31.96 versus 363.32. The finite model therefore has substantially more block-to-block power variation at 20 Hz. Its recovery counts apply to this channel realization model. [Channel calculation and experiment geometry](../../_appraisal/algorithms-matrixModem/block-reception/README.md#one-cell-versus-two-cell-hf-tones)

Numerical resolution changed a spacing comparison. On the 0.098 Hz-spaced, 10.24 s tone fixture, a 16-point within-cell rule folded Doppler energy from one edge of the 16-position grid to the other. Analytically integrating the 48 modeled rays reduced the 44 dB error count from 10 to 5 on the same 200 blocks. Independent sample integration reproduced the complex projections to within 2.56 × 10⁻⁹. The residual errors and finite energy grid support a warning about tight spacing on this channel. The high-energy asymptote remains unknown. [Projection and decoder convergence](../../_appraisal/algorithms-matrixModem/sub9-fsk-rate/quadrature-check.md)

Keep the 160 ms cell as a common comparison and choose a transmit configuration for the credible channel and link budget before transmission. In the existing 4 s hop model at −10 dB-Hz and 0.1 Hz spread, one-cell tones require 14.2 dB more time than the model bound and held tones require 2.2 dB more. The 12 dB difference is about sixteen times the airtime. A receiver cannot obtain that energy retrospectively when the per-tone contributions cease to combine coherently. On faster-changing or stronger links long tones can instead impose an unnecessarily long minimum block or lose frequency diversity. Publish both the slow and fast limits of each profile, the deadline, and the fallback duration. [Retained tone-length study](Fable-5.2/fsk-lattice-design.md#tone-length-one-cell-per-tone-is-the-default)

A fixed peak power, fixed transmit time, and a single continuously active tone maximize emitted energy within the flat part of a hop. They do not establish capacity optimality or fix sensitivity under arbitrary fading. Gursoy, Verdú and Poor derive different low-SNR behavior for on/off FSK under bounded peak-to-average ratio and under an absolute peak limit with vanishing average duty. Their energy-efficiency objective allows average power and duty to change. For this modem a comparison must also hold the deadline, peak and actual radiated energy constraints explicit. It would be a different experiment to raise the instantaneous power on the surviving tones. [On-Off Frequency-Shift-Keying for Wideband Fading Channels](https://arxiv.org/abs/cs/0510075) · [prior peak-limited Matrix calculation](Sol-6.2/fading-limit-and-mfsk-alternatives.md)
