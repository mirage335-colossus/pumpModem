# Matrix Modem FSK specification

Current draft design contract for a standalone modem. Its requirements govern where later decisions refine the [original brief](matrixModem.md). Named reference profiles and receiver rules apply within their stated scope. Prototype implementation choices and measured results are documented separately. Alternative processing routes require qualification against the same reception, search-coverage and resource requirements.

The native ten-bit HF experiments include configured-calendar comparisons and a bounded receiver that acquires DATA timing and ordinal from noisy IQ with Helper off or on. Hopping is off in these experiments. Wire interoperability, field sensitivity and sustained service for the full search remain open. [Native reference](algorithms-matrixModem/block-reception/README.md#implementation-status) · [Blind acquisition and current limits](algorithms-matrixModem/detector-ui/README.md#blind-fsk-acquisition) · [Research and measured limits](../_ref/algorithms-matrixModem/fsk-reconciliation.md)

The Data Pump GUI also has an [experimental native Matrix Modem profile](../docs/matrix-modem.md). Its supported waveform, receiver paths and open qualification are described in that guide. The wider requirements below remain the design contract.

## Operating priorities and weak links

**Prioritize successful communication at low DATA power and the complete receiver's computational ceiling.** The intended HF envelope includes 2–100 mW through 150 dB or greater net path loss, with delay and Doppler spread. Include 2 mW through 180 dB as a theoretical design case. Hours, a day or multiple days of transmission are acceptable where the channel and available energy require them. Support sustained high mean loss without assuming that a briefly stronger path will make reception possible. Other paths with limited transmit power and significant spread should be addressable through waveform, search and channel configuration.

State input-referred noise density, antenna and path-loss accounting, payload, power, exposure, spread, acquisition uncertainty and required correct-delivery and false-admission probabilities for each claim. Pursue sensitivity close to the applicable theoretical bounds and demonstrated weak-signal systems such as FT8 and WSPR after matching payload, bandwidth, time, received energy and channel assumptions. Increasing duration at fixed power adds energy, but usable coherent gain depends on propagation and tracking. Qualify the scaling with added copies and exposure under the selected channel. [Weak-link comparisons](../_ref/algorithms-matrixModem/fsk-weak-link-sensitivity.md) · [Long-duration limits and native evidence](../_ref/algorithms-matrixModem/fsk-long-duration.md)

Give credible theoretical failure cases the same design attention as observed failures. Modest additional work, lower throughput or reduced efficiency is acceptable when it avoids a serious sensitivity loss or receiver backlog on a supported difficult case. Qualify the full acquisition, unsuccessful search, tracking and completion workload. Retain per-tone energy, coherent and appropriate statistical combining paths so loss of phase coherence can use the surviving energy. Baseline sensitivity with Helper and transmitted cover off has priority. Optional assistance must preserve a usable independent DATA path. [Receiver search](#receiver-search) · [Processing limits](#processing-limits)

For weak links that require hours of observation, share short-aperture evidence across candidate onsets, carrier bins, UTC addresses, and words. Bound retained samples, projection history, and per-onset work. Quote DATA and physical quiet airtime separately. Treat absolute carrier uncertainty, long-term carrier motion, diffuse Doppler, and sample-clock slip as different limits. A stationary diffuse channel qualifies the stationary model, while a claim covering hours of variable HF propagation needs long captures or a validated time-varying model. The current native fallback and its narrower limits are in the operating guide. [Long-duration power accumulation](../docs/matrix-modem.md#long-duration-power-accumulation)

Apply the declared clocks and spread to the simulated samples as well as the receiver search. Preserve shared-reference correlation and continuous time and phase across sample chunks. State the provenance and range of any independent slow drift, diffuse Doppler, phase-noise or outage law. A bounded frequency specification alone does not determine its time trajectory or a delivery probability. Keep physical controls and mismatched-trajectory evidence with the reported results. [Declared oscillator stresses](../docs/matrix-modem.md#declared-day-scale-oscillator-stress)

When declared equipment and channel bounds admit longer coherent projections, share the Doppler-weighted evidence across the full keyed candidate family. Maintain the configured UTC grid and clock allowance, physical quiet closure and the existing history budget. Keep the declared oscillator bound separate from propagation-induced common frequency shift. Native extended holds quote the DATA and each quiet interval independently. [Disciplined carrier operation](../docs/matrix-modem.md#long-holds-with-a-disciplined-carrier)

Use continuously varying diffuse paths to qualify nonzero spread declarations. Preserve the numeric Doppler and delay and identify the chosen spectral law and its limits. A sustained pair of fixed-frequency lines is a useful deterministic control. A sensitivity claim for diffuse fading requires the diffuse path. [Common declarations and bounds](../_ref/algorithms-matrixModem/fsk-long-duration.md#diffuse-bounds-across-spread-declarations)

Automatic planning must use the declared operating model to select the waveform and receiver settings. Charge modeled oscillator motion, spread, timing, and any additional search trials before quoting the reserve. Apply the accepted search in ordinary live reception and the default declared simulation. Mark diagnostic overrides separately, and report a shortfall when the declared case requires more capacity or support than an available configuration provides. [Automatic weak-link setup](../docs/matrix-modem.md#automatic-weak-link-planning)

## Keyed phases and interleaving

These requirements apply to Matrix Modem FSK DATA in Console and Satellite
Matrix. Preserve them through planning, scheduling, live playback, simulation
and accelerated processing.

**Keep independently keyed phases on every tone.** Each logical tone carries
its own keyed quarter-turn through interleaving, even when the frequency
repeats or the join crosses a word boundary. Two draws may agree. A held
tone keeps its phase assignment across interior cells. Adaptive smoothing
must reach the selected phases of the actual transmitted neighbors. Never
substitute a common phase for a word, channel or train. An energy-only
receiver can omit phase calculations without changing the transmitter.
See [tone transitions](../docs/matrix-modem.md#tone-transitions-and-occupied-spectrum).

**Protect a 50-bit page as a unit.** Fixed-frequency HF Console Auto must
spread all five ten-bit words across one group whenever a coded MFSK plan
meets the declared reserve, clock, tuning and receiver limits. A shorter
airtime estimate alone cannot justify splitting the page. Check that a
fade at the beginning, middle or end leaves evidence for every word
wherever the surviving exposure permits. Test acquisition with an unknown
missing beginning as well as interruptions after lock. Keep the five-word
preference in
[satellite pass planning](../docs/matrix-satellite.md#relay-gaps).
Shorter pages send only their actual words. Honor explicit waveform,
hopping and span choices. Show reduced protection when those choices or
real channel, pass or receiver limits force a smaller group.

**Keep longer Console spans.** Preserve blind Auto groups of up to 32
words where feasible and operator-agreed spans of 2–1,024 words on
compatible profiles. Allow longer messages to continue over successive
groups and a remainder without reconfiguration. Interleaving within groups
cannot recover a wholly erased group. Keep DATA ciphertext
only, with no length or span fields, end marker or automatic exchange.
Completion still requires scored physical quiet.
[Console span rules](../docs/matrix-modem.md#cross-word-interleaving-for-coded-mfsk)

**Judge changes by practical consequences.** A negligible gain in an
isolated benchmark cannot justify a substantial loss of interruption
tolerance, sensitivity, low probability of intercept (LPI) or sustained
receiver capacity. Compare matched payloads and channels, account for
airtime, useful energy, search coverage and workspace, and check the
complete receiver for backlog. Verify the affected paths end to end.
The [phase comparison](../docs/validation.md#keyed-transitions-and-blind-console-pages)
and [HF recovery tests](../docs/validation.md#matrix-hf-pages) distinguish
measured effects from modeled limits.

## Short-word airtime

**Prioritize getting the first ten-bit word through on the weakest intended links.** A word can carry enough information for the operators to arrange a faster link. When a single attempt can take hours, size it for the required first-attempt delivery probability before minimizing airtime.

1. **Choose spacing and tone rate for the link.** Evaluate compatible pairs for usable band, Doppler spread, differential delay, and receiver headroom. [Waveform settings](#choose-spacing-and-tone-rate)
2. **Size the copies and interleaver.** Use the ten-bit word of the existing code. Evaluate copy counts against the delivery target, received power, loss pattern, and the complete receiver work including the UTC schedule. Configure the chosen profile at both ends in advance. [Interleaver and loss targets](#interleaver-span-and-lost-hops)
3. **Prioritize complete receiver capacity.** Require the missed-word, wrong-word, and quiet false-admission targets, plus complete receiver service within the deadline and workspace limits. Prefer shorter airtime where estimated receiver work is comparable. A resend uses a new public ordinal. A fully obscured block needs another reception opportunity. [Short-word sizing and qualification](../_ref/algorithms-matrixModem/fsk-reconciliation.md#short-word-airtime)

| One ten-bit word | Scheduled airtime | From block start through two quiet blocks (historical comparison) |
| --- | ---: | ---: |
| Shortest HF draft schedule, hopping off, 32 one-cell tones (`L = 1`) | 5.12 s | 15.36 s |
| Shortest draft schedule with 0.4 s hops, 32 one-cell tones (`L = 1`) | 6.40 s | 19.20 s |
| Native HF fixture, hopping off, 64 one-cell tones (`L = 2`) | 10.24 s | 30.72 s |
| Two-copy schedule with 0.4 s hops, 64 one-cell tones (`L = 2`) | 12.80 s | 38.40 s |

A word can be admitted at its block decision. The completion column preserves the historical two-quiet-slot comparison; the current default adds one trailing quiet slot, half the listed completion duration. The times start at the scheduled block boundary. Waiting for that boundary and receiver processing add to end-to-end latency. Payloads of one through ten bits use the same ten-bit word format, so at a fixed schedule and power they take the same airtime and transmit energy. The 5.12 s and 6.40 s schedules still need noisy receiver qualification. The one-copy codebook passed the exact position check on four fixed schedules. [Short hop check](algorithms-matrixModem/code-identifiability/README.md#short-hf-hop-check) · [Physical completion](#block-decision-and-completion)

## Reading the transmit format

| Term | Matrix FSK meaning |
| --- | --- |
| **Tone** | One FSK beep at one assigned frequency position, held for `C` cells. A **held tone** uses `C > 1`. |
| **Cell** | Base time unit `T`, the reciprocal of the analysis-bin spacing for the 512-sample transform. A one-cell tone lasts `T`. |
| **Row** | One cell of observations in the aligned HF reference waterfall. Its FFT uses 512 samples at 3,200 complex samples/s, spanning 160 ms. A tone in the format drawing spans `C` cell rows. |
| **Position** | One allowed tone centre. Consecutive positions use an integer stride on the analysis grid, so spacing is `Δf = stride/T` when `T` is in seconds. |
| **Block** | The full waterfall rectangle for one scheduled word, including all rows and any hop guards or unused slots. |
| **Hop** | With frequency-hopping spread spectrum (FHSS), one stay at a temporary shift frequency, including its quiet edges. A hop can hold several tones. |
| **Payload** | The useful message bits. A short command can carry a single bit. |
| **Word** | The fixed-size input to the block code, after encryption. The minimum transmitted word is 10 bits. |
| **Coded symbol** | One internal 8-bit code label derived from the word. Each **copy** uses one tone slot and that slot's placement map. |
| **Keyed phase** | One scheduled phase offset per tone, even when the tone spans several cells. Consecutive tones can receive the same offset. |

![Animated illustration of the HF transmission format and receiver. Tones and their keyed phases scroll together. The guides mark one tone and its FFT row, the gap between two adjacent tone centres, interleaved copies, receiver scores and trailing quiet.](algorithms-matrixModem/block-reception/format-waterfall.gif)

This animation illustrates the **transmission format and receiver algorithm**. The explanations stay visible as the waterfall scrolls. In this one-cell HF example, the vertical time bracket spans one **160 ms** tone and its FFT row, giving **6.25 tones/s**. The horizontal frequency bracket spans the **6.25 Hz** between two tone centres in different rows. The inset magnifies that same gap. Colors show received bin power. The side column shows the scheduled transmit phase offset of each tone. Its brackets appear for the keyed-phase and coherent-score examples. Playback pauses at the end of the last block and again after all **1.28 s** of the simulated trailing-quiet excerpt are visible. The receiver needs two full scored quiet blocks to close the message. [Static annotated format drawing](algorithms-matrixModem/block-reception/format-waterfall.svg) · [Open the GIF](algorithms-matrixModem/block-reception/format-waterfall.gif) · [Reproduce both views](algorithms-matrixModem/block-reception/README.md#reproduce-the-transmit-waterfall)

### Mandatory tone rules

- **One DATA tone at a time.** Use the configured FSK component power at constant amplitude during each flat interval. Only the selected frequency position carries DATA. Optional Helper, Auxiliary and noise cover have separate power allocations. [Transmit power](#transmit-power-helper-and-cover)
- **One keyed phase assignment per tone.** Select from {0°, 90°, 180°, 270°} independently of the byte and its position. Apply it at the tone boundary, as a step or the profile's phase ramp. A held tone has no additional keyed phase assignments at its interior cell boundaries.
- **Whole cells.** Set `C ≥ 1` for the profile. With hopping off, transmit consecutive tones without amplitude ramps or guards. Carry forward the phase at the band origin `f₀`. Relative to that origin each position completes a whole number of cycles per cell.

## Block coding and calendar

### Payload and codeword

**Use one coding construction and qualify ten-bit delivery first.** The configured word widths are `k ∈ {10,16,24}`, with ten bits as the minimum. For a short payload of **1–10 bits**, agree on its width or command alphabet in advance and use the ten-bit format. Put the useful bits in the low positions and zero-fill before encryption. The receiver searches all 1,024 ten-bit candidates using the normal code and admission thresholds. It extracts the agreed payload after admission and decryption. Set the short-word payload rate with tone duration and copies. Qualify wider words separately. [Rate and receiver cost](../_ref/algorithms-matrixModem/fsk-coding-gain.md#choosing-an-effective-rate)

The weak-tone sizing model estimates **27.5% more airtime** for a ten-bit word than for a hypothetical one-bit word when both use 400 nuisance hypotheses per word, a quiet false-admission budget of 10⁻⁴ per block and a true-template miss target of 10⁻³. At equal transmit power the modeled transmit-energy increase is also 27.5%. Use this as a sizing reference when qualifying an actual link. [Model assumptions and comparison](algorithms-matrixModem/fsk-lattice/results/admission_tradeoff.md#19-ten-bit-and-one-bit-presence-at-selectable-null-block-budgets)

```mermaid
flowchart TD
    c["One encrypted word c<br/>10 input bits · value 173 in this fixture"]
    c --> g0["G₀<br/>8 masked XOR equations"]
    c --> g15["G₁₅<br/>8 masked XOR equations"]
    c --> all["30 other matrices<br/>8 equations each"]
    g0 --> v0["8-bit label v₀"]
    g15 --> v15["8-bit label v₁₅<br/>Value 172 in this fixture"]
    all --> rest["30 other 8-bit labels"]
    v0 --> order["Repeat each label L times<br/>Shuffle all 32L tone slots"]
    v15 --> order
    rest --> order
    order --> a["Slot 0 · one copy of v₁₅<br/>Mapped tone 812.5 Hz · keyed offset 270°"]
    order --> b["Slot 23 · another copy of v₁₅<br/>Mapped tone 1243.75 Hz · keyed offset 90°"]
    order --> other["62 other slots<br/>One mapped position per tone"]
```

Each label is `vₛ = Gₛc XOR mₛ`, with a keyed binary `8 × k` matrix and byte mask. The 32 internal code labels give **256 masked XOR equations** in the same `k` input bits. For example, the least significant bit of symbol 15 in this fixture is `c₀ XOR c₁ XOR c₃ XOR c₅ XOR 1`, numbering the input bits from the least significant bit. The physical codeword is the sequence of `32L` tone positions.

Draw a fresh byte-to-position map per tone. For `N ≥ 256`, use the first 256 entries of a keyed permutation. For smaller grids use an agreed pool of `P = 2^floor(log₂ N)` positions, with `256/P` labels per position and `L ≥ ceil(8/log₂ P)`. The receiver scores candidate **words** using all surviving tone evidence. Several labels can share a position in one slot, so error correction depends on which complete sequences the surviving positions distinguish. [Codeword and placement checks](../_ref/algorithms-matrixModem/fsk-code-identifiability.md)

### Coding gain and throughput

**The redundant tone pattern lets the receiver recover a word from individually unreliable tone observations.** In eight native ten-bit HF schedules, any two different words select different frequencies in at least **58 of the 64 tone slots**. Matrix uses the same error-control principle as LDPC. Its short block code lets the receiver score all 1,024 candidate words directly using soft evidence. [Code distance and LDPC comparison](../_ref/algorithms-matrixModem/fsk-coding-gain.md)

The calculation quantifies the energy saving from the larger tone alphabet and joint word decoding at fixed payload, airtime and allocated bandwidth. It uses 64 equal-energy tones, a transmitted-word error target of **10⁻³**, and a baseline that sends each bit independently with repeated binary FSK and combines its repeats optimally. At fixed airtime, the reduction in required mean received energy is an equal increase in tolerable path loss. [Calculation and baseline](../_ref/algorithms-matrixModem/fsk-coding-gain.md#equal-resource-comparison-on-the-native-hf-codebook)

| Ideal channel | Link-budget gain over repeated binary FSK, at least | Gap to the model's finite-word energy limit, at most |
| --- | ---: | ---: |
| White Gaussian noise with known phase | **7.92 dB** | **0.76 dB** |
| Independent flat Rayleigh fading per tone | **8.42 dB** | **0.62 dB** |

Both bounds assume known alignment, full-precision soft evidence and signal energy confined to one bin per tone. The Rayleigh limit fixes 64 equal-energy, independently fading tones, and both comparisons concern the decoding of active words. In a separate steady-path sub-9 kHz simulation with known timing, frequency and drift, the ten-bit code reached about 1% word error within **0.13 dB** of an ideal orthogonal whole-word reference. Searching frequency and drift raised the required block energy by about **1.6 dB**. In the native HF simulations with the same 22 dB block `E/N₀` and quiet-admission setting, correct admissions were **115/120 at 0.5 Hz** Doppler spread and **46/120 at 20 Hz**. [Receiver evidence and conditions](../_ref/algorithms-matrixModem/fsk-coding-gain.md#where-the-existing-measurements-get-close)

The 64-tone HF schedule carries ten bits in 10.24 s, about **0.98 payload bit/s** in consecutive active blocks. An isolated full ten-bit word takes 20.48 s through the default one scored quiet block, about **0.49 payload bit/s** before errors, start wait and receiver latency. The historical two-slot case takes 30.72 s, about **0.33 payload bit/s**. Practical link-budget gain and proximity to the spread-limited throughput ceiling remain open. Measure them against a matched baseline at the required spread, power, word-error and quiet-admission targets, including synchronization and full receiver service. [Channel limits and payload rate](../_ref/algorithms-matrixModem/fsk-coding-gain.md#which-limit-is-relevant)

### Interleaver span and lost hops

**Current implementation note.** The whole-hop calculation below describes
the original isolated-word geometry. For queued compact DATA the
[shared FHSS calendar](../docs/matrix-modem.md#matrix-rf-hopping) also
permits successive words and partial words in a physical dwell. Count
the distinct RF dwell intervals actually touched when evaluating losses.
A single lost dwell can affect more than one word.

With hopping off a block lasts `32LCT`. With hopping on, `q = floor(flat cells per hop / C)` whole tones fit per hop and must be at least one. The block occupies `H = ceil(32L/q)` whole hops. Leave residual cells and unused final slots idle. A hop may carry more tones than there are copies of a label. The required span comes from the loss budget below. Both ends use the configured profile. A local clock supplies schedule hypotheses, and the receiver acquires their alignment and applicable ordinal from DATA. No length fields or feedback establish that alignment. [Independent DATA acquisition](#independent-data-acquisition-and-helper-assistance)

**Spread the existing codeword across the full scheduled span.** For profiles designed to survive outages, balance a keyed, aperiodic placement across the span in time. Spread repeated labels across different hops or parts of the span when the geometry permits. Permutation alone adds no airtime. The acceptance test is the information and usable signal that survive, including when both copies of a label are lost.

| Transmission | Mandatory interleaving and recovery target |
| --- | --- |
| Short exchange | Schedule only the tones the link needs. Use the declared channel loss and false-admission targets to decide whether a one-copy word suffices. |
| Many hops or expected burst interference | Configure a positive lost-hop fraction `f` and the longest bursts to survive. With `H` actual hops, qualify at least `ceil(fH)` lost hops under the declared patterns. Include a loss cap per sliding window when recurring interference can cluster. For hopping off, express the same requirement in time or tone slots. |
| Hours or intermittent contacts | Size for the shortest credible usable window `U` in the scheduled span `D`. If only that window can be received, the required discard fraction is `1 − U/D`. Spread information about the whole payload across the span and qualify recovery from every allowed window, including its minimum received power and losses inside it. |

Establish that each required surviving footprint distinguishes all words, by a bound or a count, before testing noisy admission, sensitivity and full receiver service. If a candidate fails, compare different placements, hop patterns, codes or longer schedules against the same loss target. A random shuffle or an average lost fraction alone gives no recovery guarantee. [Sizing for burst and capture windows](../_ref/algorithms-matrixModem/fsk-code-identifiability.md#sizing-for-burst-and-capture-windows)

For the extended production power detector, first compare one, two and four visits at the same airtime and energy. Exact round spacing distributes a single contiguous loss while each visit has its own keyed RF placement. Keep the single-visit schedule available and charge the extra keyed scoring, timing and workspace costs. Use independent timed blackout, stronger-path and impulsive-noise controls with the declared channel intact. Field performance and minimum viable receive windows remain separate from these stress cases. [Native equal-airtime checks](../docs/matrix-modem.md#equal-airtime-interleaving-checks) · [Exposure and timing model](../_ref/algorithms-matrixModem/fsk-long-duration.md#interruptions-and-interleaved-visits)

For the 8 kHz rolling detector with a declared slew bound, subdivide a
single catalogue hold into up to ten equal rounds when the original
timing grid, receive work, workspace and reserve permit. Keep at least
three checkpoints per visit. Repeat the keyed symbol order and derive
fresh label equations and masks at the zero-based round index. Position
and phase remain addressed by physical slot. Keep the separate two-round
four-position code. Both peers need the same schedule.
[Selection and receiver checks](../docs/matrix-modem.md#shorter-rolling-visits)

The ordinary 6.25 Hz profile also supports an explicit four-visit hold of
204,800 cells per visit with a compatible stable-carrier projection. Both
stations configure the hold. It uses the existing 16-checkpoint merge and UTC
opening lattice, with continuation addresses advancing by the actual extended
word duration. The receiver admits the longer prefix against its DSP workspace.
This explicit rolling hold does not extend the rolling hold catalogue for
Auto or the one-replay HF regression suites. It is independent of the
Console's coded MFSK interleave span.
[Explicit deep hold](../docs/matrix-modem.md#dsp-workspace)

![All 32 coded symbols and their two copies across 32 hop groups. The middle 16 hops are erased.](algorithms-matrixModem/code-identifiability/hop-interleaving.svg)

The diagram uses one of four tested 10-bit schedules with 16 positions and two tones per hop. The two copies of each symbol are **1–29 hops apart** in this schedule. Erasing the middle 16 hops leaves seven symbols with zero copies, 18 with one and seven with two. All **1,024 words** still have distinct surviving position sequences. [Reproduce this erasure pattern](algorithms-matrixModem/code-identifiability/README.md#interleaving-example)

The exact distance and span bounds for these four codebooks allow **any 26 known hop erasures** or **one contiguous run of up to 29**. The first ambiguous patterns occur at 27 arbitrary losses and 30 contiguous losses. An ideal nearest-codeword decoder on hard hop labels also has the guarantee `2e + s < 27`, with `e` wrong hop labels and `s` erased hops. For example, with 16 known erasures it can correct up to five additional wrong labels. [Exact enumeration and assumptions](../_ref/algorithms-matrixModem/fsk-code-identifiability.md)

### Interleaving across a long message

A daily message with only one reliable skywave hour needs recovery from **any allowed one-hour capture in its 24-hour schedule**. That leaves about **4.2%** of equal transmitted exposure before losses within the hour. Require enough surviving code information and energy from that window. Include offsets across day boundaries if the link can open there.

A single long coded word can span the window within one physical block. For a message of several words, distribute copies of the entire payload or outer-code redundancy across the configured interval. That assembly needs bounded state indexed by the configured schedule and the DATA-acquired alignment and ordinals so it can retain useful observations across physical reception episodes. Each episode still requires the configured number of scored quiet blocks to close. A day-long delivery window, EOF or exhausted quota gives no physical completion or recovered message. The daily and multiword cases require separate qualification. [Long-message constraints and candidates](../_ref/algorithms-matrixModem/fsk-code-identifiability.md#sizing-for-burst-and-capture-windows)

### When a loss can be budgeted in dB

Losing 16 of 32 equal-exposure hops removes half the collected signal energy, **3.01 dB**. A link can budget for that loss when the surviving labels still distinguish the word and their scores are reliable at the remaining SNR. Burst duration and the loss pattern matter as much as the mean lost fraction. A complete block outage supplies zero word evidence.

Over-the-horizon radar can leave corrupted evidence as well as flagged erasures. In the modeled 10 kHz, 50-sweep/s case at +60 dB interference-to-noise ratio, the best tested conditioning chain consumed **0.5 dB** with coherent sweeps and **22.7 dB** with random phase per sweep. These are weak-tone power equivalents. Qualify weighting, erasure detection, word recovery and quiet-block admission on the expected interference before budgeting it as a margin. [Loss and margin models](../_ref/algorithms-matrixModem/fsk-design-study.md#9-margin-interference-and-lost-hops) · [Swept-radar results](algorithms-matrixModem/othr-interference/results/othr_tolerance.md)

## Waveform profiles

### Choose spacing and tone rate

**Production selection for ordinary links.** Use the complete Fast spread catalog. Prefer the
6.25, 15.625, 31.25 and 62.5 Hz values for rate and spacing. These are independent
choices. Require tone spacing at least twice the declared Doppler width or
deviation, and flat tone duration at least four times the declared differential
delay. Use the 125 Hz spacing at 15.625 symbols/s when the preferred spacings
cannot meet the link requirements, as with Aurora Worst. Wider spacing
separates frequency choices. Temporal coherence still depends on Doppler and
the observation duration. [ITU-R F.1487 spread convention](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I%21%21PDF-E.pdf#page=11) · [Coherence and spread](https://web.stanford.edu/~dntse/papers/main.pdf#page=51)

Among geometries meeting the modeled margin and the receiver search constraints,
choose for sustained receiver headroom. Account for full acquisition, including
timing rows, UTC candidates, carrier and clock hypotheses, projections and
scoring. Use the comparable work and workspace bands for the baseline. A
one-copy 15.625 Hz word without a tone hold can switch to 31.25 Hz rate and
spacing if it keeps the nominal keyed bandwidth, the clock and drift trials,
and the requested reserve within the nominal fast-link work and baseline
workspace bounds. With zero declared spread, a one-copy word at 62.5 Hz
rate and spacing can replace an unheld single-copy baseline when the
nominal-clock and drift search meets the same reserve, work and workspace
bounds. Acoustic Worst retains 160 ms tones to cover its 35 ms delay.
Make the waveform and UTC choice deterministic from shared link settings.
Both stations use that geometry while their CPU and GPU assignments adapt
locally. The estimate ranks candidates. Actual realtime capacity requires
complete-receiver measurements. The 62.5/62.5 Hz geometry with affine search
currently requires explicit selection. [Matrix planner and current limits](../docs/matrix-modem.md#choose-a-waveform-from-the-declared-spread)

For direct wide IF, a 32 kHz IQ lattice can also place tones 125 Hz apart
using stride two and 16 keyed positions within the existing 2 kHz transmit
allocation. Holds of 0.512 s or 1.024 s meet the Aurora Worst delay rule,
while 16 ms power projections limit the loss from phase variation within a
tone. Quote 62.5 Hz and 125 Hz spacing at both hold lengths against the
full carrier, restart and capture bounds before ranking receiver work,
workspace, keyed diversity, and airtime. [Wide-IF suite geometry and limits](../docs/matrix-modem.md#test-suites)

**Configure FSK spacing `Δf` and flat-interval tone rate `r`.** With analysis-bin spacing `1/T`, set the frequency stride to an integer `Δf T` and the whole-cell hold to an integer `C = 1/(rT) ≥ 1`. The mixed 31.25/62.5 Hz profile uses 16 kHz I/Q, stride two, and a 32 ms cell. Its tone frequencies match the existing 62.5/62.5 Hz profile. A two-cell hold on the latter would keep its denser timing lattice.

| Control | Effect and selection |
| --- | --- |
| **FSK spacing `Δf`** | Pick a position grid for expected Doppler spread, offset uncertainty and usable passband. A tighter grid fits more choices into a narrow band. A wider grid spacing separates adjacent alternatives under spread. |
| **FSK tone rate `1/(CT)`** | Choose cell duration and hold for available energy, maximum differential delay, temporal coherence, and receiver work. For example, two 160 ms cells give a 320 ms tone. |
| **Grid origin `f₀` and position count `N`** | Use `N ≥ 2` centres `f₀ + nΔf` for `n = 0 … N−1`. At fixed spacing, `N` changes the total grid span and the number of distinct labels a slot can carry. Budget passband for offset, spread and filter transitions. |
| **Copies per symbol `L`** | More copies add tones and airtime at the same FSK rate. Size them for received power, loss duration, diversity and deadline. |

A slower rate on the same frequency grid collects more energy per tone at fixed power. Faster phase variation can favor shorter observation windows, even inside a held tone. Use the corresponding decimated sample rate for the 512-sample transform and the integer stride to align tone positions with its bins. [Lattice and sample rates](../_ref/algorithms-matrixModem/fsk-design-study.md#3-lattice) · [Tone length comparisons](../_ref/algorithms-matrixModem/fsk-reconciliation.md#choosing-tone-length-and-power-constraints)

Spacing measures adjacent grid positions. Successive tones can skip bins or repeat the same position. A wider-spaced placement pool at the same cell duration is also a candidate for strong spread. It gives up frequency choices in a fixed passband, so check the surviving codewords and receiver sensitivity for that pool. [Adjacent and spaced-bin comparisons](../_ref/algorithms-matrixModem/fsk-lattice-validity.md#adjacent-tones-under-diffuse-doppler)

### Example profiles

| Setting | HF reference | Narrowband example below 9 kHz |
| --- | --- | --- |
| Spacing and cell | 6.25 Hz and 160 ms (`j = 0`). | 0.78125 Hz and 1.28 s (`j = 3`). Alternatives are 1.5625 Hz and 0.390625 Hz. |
| Positions | 352 from 450 to 2643.75 Hz (2.2 kHz grid). Up to 448 in 2.8 kHz. | 16 in a 12.5 Hz nominal grid at `j = 3`. |
| Tone length | One or more cells. | Eight cells (10.24 s), alternatively one or 32. |
| Hopping | Optional. Reference hop 0.4 s, alternate 40 s for one-cell tones. | Off. |
| Keyed phase transition | Step at the tone boundary if the offset changes. | Set the next tone's position at the boundary. When the offset changes, rotate linearly in the first 80 ms, alternatively 160 ms. Use the shortest rotation with keyed direction for a half turn. The receiver follows the ramp. |
| Frequency reference | Configured oscillator uncertainty. | Both ends GPS-locked. Log corrections or retime audio from the pulse-per-second reference. |

With `L = 2`, the one-cell HF example takes **10.24 s** with hopping off or **12.8 s** with 0.4 s hops. The eight-cell narrowband example takes **655.36 s**. Each duration is for one word. The default physical completion count adds one further scored quiet block; two-slot historical measurements add two.

### Sub9 production waveform

Reserve the **25 mHz nominal bandwidth** and **5 mHz tone spacing** for operation below 9 kHz with the **None**, **Sub9 best**, or **Sub9 moderate** spread declaration. Keep the declared oscillator model for **None**. Fix five tone centers at −10, −5, 0, +5 and +10 mHz relative to the absolute carrier. The fixed Sub9 profile uses the original **0.25 mHz FSK rate**, 4,000-second tones and one round of 32 visits per ten-bit DATA word. Auto may select a 400-, 800-, 1,600-, 2,400-, 3,200- or 4,000-second hold. Auto uses one round for None and Sub9 best. For Sub9 moderate it uses two independently keyed rounds, with a full round between paired visits. Select the shortest hold that meets the declared spread, oscillator and modeled reserve. In Moderate Auto, first check reserve with one third of the visits lost. If no hold qualifies, check the visits that can be lost under the uninterrupted energy budget. Account for lost keyed contrast and the noise in erased visits. At 400 seconds the outer tones' first spectral nulls reach the nominal allocation edges. Keep the **2.048-second** UTC grid commensurate with the word duration. Key the waveform by the round count and hold, provision the same geometry at both ends, balance all five positions within each visit and preserve distinct sequences for the 1,024 DATA values. Keep frequency hopping, Helper and cover off.

Provide automatic carrier selection and the twenty editable Sub9 carrier presets from 8.12500 through 8.12595 kHz in 50 mHz increments. An explicit carrier includes the RF shift. Subtract that shift to obtain the local audio center. The receiver acquires timing and address with DATA and estimates energy using non-overlapping 200-second cells at 2.56 complex samples/s. Combine cell powers over the selected hold and assess neighboring-tone leakage for the Sub9 moderate Doppler width. The sensitivity estimate and physical reception limits require separate qualification. [Sub9 operation and receive limits](../docs/matrix-modem.md#sub9-waveform-and-carrier) · [Original narrowband proposal](matrixModem.md)

### Hop edges and spectrum

Retune during quiet. The 0.4 s HF hop uses **20 ms quiet · 20 ms raised-cosine amplitude ramp up · 320 ms flat · 20 ms ramp down · 20 ms quiet**. Longer reference hops use 60 ms quiet at each edge and the same 20 ms ramps. Target 26 dB out-of-band attenuation relative to mean in-band power with a specified filter, measurement bandwidth and averaging interval. [Hop and phase definitions](../_ref/algorithms-matrixModem/fsk-design-study.md#43-hop)

## Transmit power, Helper and cover

Set the mean power of one active FSK tone in W, mW or dBm, including with Helper off. Calibrate the radio's full output against a stated steady-tone or peak-envelope reference, and report component powers and composite peak headroom. DATA, cover, both Helper pilots and Auxiliary share that one output envelope when transmitted together. Choose the strongest practical pilot pair within the composite PEP, linearity, spectrum, stray-power and receiver-headroom limits while retaining DATA sensitivity. Large Helper-to-FSK power ratios are intentional. Full radio output is the composite reference, not an independent mean-power allowance for each component. Report an unsupported request without silently reducing the requested DATA or cover powers. [Power allocation and reference planes](../_ref/algorithms-matrixModem/fsk-radio-power-beacon.md) · [Strong pilots and capped Auxiliary](../_ref/algorithms-matrixModem/fsk-strong-helper-pilots.md)

Automatically narrow or reposition the FSK allocation when configuring Helper. Reserve guard space for both pilots, the Auxiliary, their modulation, frequency uncertainty, spread and filter transitions. Use the actual component powers to check leakage into DATA. Expose the FSK stray-power requirement independently of the Helper power setting. If a requested combination exceeds the available band, headroom or stray-power limit, report that constraint and the actual usable allocation.

Finalize the resulting position grid and keyed placement maps before transmission. Both ends use the agreed grid and schedule; Helper detection does not establish either. Apply the [position-pool and copy rules](#payload-and-codeword) to the usable positions and qualify surviving codewords, sensitivity and false admissions for that geometry. Preserve the configured word alphabet when narrowing the tone alphabet. Reject an incompatible combination rather than retaining full-band maps or cutoffs without qualification. Keep the profile fixed through a message. The current protected grid is an experimental placement requiring qualification for the selected radio and waveform. [Narrowed-grid evidence](../_ref/algorithms-matrixModem/fsk-radio-power-beacon.md#automatic-narrowing-with-helper-active)

Set Auxiliary power relative to the FSK reference, with a ceiling of +6 dB and the option to reduce it substantially. Use the selected power when bounding its modulation sidebands. Pilot tracking and Auxiliary metadata recovery need separate outcomes. Beacon operation may emit metadata with DATA, with idle FSK, or with no FSK. The current native Auxiliary uses the existing amplitude-and-phase metadata waveform. A different auxiliary modulation format requires its own specification and qualification. [Component definitions and metadata limits](../_ref/algorithms-matrixModem/fsk-strong-helper-pilots.md#component-power-and-the-strongest-usable-pilot-pair)

### Peak envelope power with Helper off

Provide independent W, mW and dBm entries for positive FSK power and nonnegative integrated transmitted-noise power. Switching units preserves the selected physical power. Normalize each shaped component to unit mean-square amplitude over the active burst, then scale its RMS amplitude by the square root of the requested power. Sum the components at those amplitudes. The finite composite has its own mean and peak power, including the cross term between FSK and noise.

Estimate the required radio peak envelope power (PEP) from the generated composite at the transmit reference plane, before the simulated channel or receiver noise. Include phase-dependent peaks and state the reconstruction basis for shaped bursts with or without cover. Report the required PEP in W, mW and dBm alongside the composite mean, sample peak and available calibrated radio reference.

Define full normalized drive as a composite whose modeled peak amplitude is one. A linear radio calibrated to deliver the required PEP at that drive produces the requested component powers. At a higher calibrated reference, the required fraction of full-scale peak amplitude is `sqrt(required PEP / calibrated reference)`, with both powers in the same unit. If the reference is too low, report that the requested powers exceed it and retain both component powers in the model. The estimate applies to the generated burst. Actual output settings depend on radio calibration, filters, gain and linear headroom. [PEP and relative drive calculation](../_ref/algorithms-matrixModem/fsk-radio-power-beacon.md#helper-off-power-and-pep) · [Native readout and validation](algorithms-matrixModem/detector-ui/README.md#helper-off-pep-estimate)

### Optional transmitted noise

Provide **Off** and a cryptographically generated cover using a fresh temporary key independent of payload and scheduling keys. Make its spectral density approximately flat across the usable FSK positions, with smooth skirts slightly beyond them where the passband permits. Include all components and skirts in the 2.8 kHz bandwidth and 26 dB out-of-band engineering target, using the declared measurement reference, resolution, filter and interval. [Cover shaping and measurements](../_ref/algorithms-matrixModem/fsk-keyed-noise-cover.md#band-shape-emissions-and-interference)

| Cover control | Meaning |
| --- | --- |
| Absolute power | Integrated cover power in W, mW or dBm. Zero cover is Off or zero in linear units and corresponds to `−∞ dBm`. The `1 nW = 0.000001 mW = −60 dBm` example may be obscured by the actual DAC and analog noise floor. |
| Relative to FSK | Integrated cover power as 25%, 50%, 75% or another selected ratio of active FSK power. Display the reference explicitly. |
| Observer cover goal | A requested cover-to-tone value, for example +10 dB, within a declared observer bandwidth and integration interval. Show the implied integrated cover power and measured or modeled achieved value. |

An integrated cover-to-FSK power ratio and a cover-to-tone ratio in one detector bin require different power allocations. Show both where relevant. Specify whether comparisons hold FSK power or total transmitted power fixed. Treat +10 dB cover as an optional requested operating point. Reduce cover when needed for communication. Its primary uses include diagnostics and reducing objectionable tone or keying behavior in radio or speaker/microphone links. [Cover-power definitions and examples](../_ref/algorithms-matrixModem/fsk-radio-power-beacon.md#component-power-and-aperture)

Receive DATA with the cover present, using keyed tone-energy accumulation and coherence supported by the received channel. Routine HF reception must tolerate diffuse propagation without requiring exact cover regeneration and subtraction. Keep ideal cancellation and estimated cancellation results identified as diagnostic comparisons with their channel-information assumptions. [Diffuse cover and direct reception](../_ref/algorithms-matrixModem/fsk-diffuse-cover.md) · [Channel-estimation limits](../_ref/algorithms-matrixModem/fsk-cover-channel-estimation.md)

### Observer and interference outcomes

**Low-Probability-of-Intercept** concerns an observer detecting activity. **Low-Perception-of-Interference** concerns nearby receivers and listeners, including false lock, clicks, squelch behavior, audible tone annoyance and degradation of another wanted signal. Report intended keyed DATA delivery alongside those outcomes. An observer missing FSK activity is desirable only when the intended receiver still communicates at the required reliability.

Estimate observer detection probability at a stated false-alarm probability, listening duration, received energy, bandwidth, background and knowledge of key, schedule and waveform. Separately estimate detection of the beacon, of FSK activity within that beacon, and recovery of the payload. A noise-to-tone ratio alone cannot establish an observer disadvantage. Evaluate FHSS with optional cover against these same endpoints, including an unkeyed observer that searches across frequency. Many-decibel observer disadvantage and reduced audible interference are objectives requiring their own evidence. [Observer models](../_ref/algorithms-matrixModem/fsk-keyed-noise-cover.md#observer-implications-and-literature) · [FHSS and interference](../_ref/algorithms-matrixModem/fsk-fhss-interference.md)

### Automatic weak-link configuration

At the requested sensitivity, prioritize continuous receiver service and bounded
DSP workspace. Among configurations with comparable service, preserve practical
interception resistance, then minimize transmission time and energy. Rank by
useful complete-search work and bound the selected geometry's retained IQ,
scoring and projection state. Report measured computation separately from
modeled RF margin. Both peers must obtain compatible waveform geometry from
shared declarations irrespective of their local devices or worker budget.

Use the preferred base rates and spacings for ordinary links. Auto compares
both scheduled DATA duration and emitted energy to the qualified reference
at the same reserve. Cap each increase at 6 dB. The earlier alternating
pair experiment charged both noise apertures and minimized over the unknown
cut of each FFT look. A flat half-cell split could lose 9.03 dB in duration
with single-bin apertures. The diffuse HF Worst example fit in twice the
original duration, with a periodic structure a listener could exploit.
The replacement selects a fresh MFSK position every 160 ms and combines
complex amplitudes over the supported channel coherence interval.
[Planner, numerical limits and receiver checks](../docs/matrix-modem.md#preferred-fsk-rates-in-auto)

A weak-link
profile may extend dwell across several short receive cells while keeping the
base tone spacing compatible with Doppler. Such a profile must cover its
declared sample-clock error at acquisition and through physical quiet closure,
including when the receiver combines nominal short-cell powers without
resampling. Preserve the full public UTC and payload search and the ability to
operate with Helper off and without a GPS-disciplined oscillator. Keep
interception claims separate from dwell, bandwidth and airtime proxies. A
narrower pool is useful only when its service or interference benefit offsets
the lost diversity and greater wrong-word overlap under the intended noise,
delay and fading conditions. [Production selection and limits](../docs/matrix-modem.md#automatic-weak-link-planning) ·
[Noncoherent FSK under residual Doppler](https://doi.org/10.1109/JSAC.2024.3365881) ·
[Observer trade-offs in wideband signaling](https://doi.org/10.1109/ACCESS.2023.3255181)

For a wide declared oscillator error, fit the transmitted tones, both
signs of the acquisition range, diffuse spectral allowance and a filter
transition inside the receiver's usable real-audio and complex capture
bands. A wider software search cannot recover a tone removed by the radio.
Use a shared spectral bank and bounded carrier paths to preserve all
clock, address and payload trials. Charge offset quantization, motion,
finite-alphabet discrimination and added acquisition trials. Leave the
simulated oscillator realization private to the source. If the highest
working hold supports less path loss than requested, report the limiting
capture, workspace or sensitivity model. [Wide-offset implementation and tests](../docs/matrix-modem.md#wide-offset-ssb-links) ·
[HF simulator and filter assumptions](https://www.itu.int/rec/R-REC-F.1487/en)

For guarded coded MFSK with RF hopping, retain frequency evidence from
admitted DATA independently of the phase at each retune. Fit a common
term and a dial-dependent slope only when the measured span supports it.
Keep the full opening and continuation search. After a miss, try the
predicted offsets only while the Doppler, dispersion and age allowances
leave a narrower window. The paired fade checks in the
[receiver guide](../docs/matrix-modem.md#preferred-fsk-rates-in-auto)
support a continuation retry without crediting a gain in the link plan.

A separate aligned IQ control changed only the sign of the preceding
word's carrier trajectory. With the correct history the receiver recovered
86 of 112 continuations, versus 79 with reversed history and 79 with the
retry disabled. Five additional recoveries came at 450 MHz, two at
144 MHz and none at 30 or 50 MHz. The five-dial lists spanned 31% to
100% of each frequency with 0.4 s dwell and independent phase jumps.
The fixture used four copies at 15.625 symbols/s, signed offsets of
+0.56, −0.64, +0.72 and −0.80 ppm, 38 dB-Hz opening C/N₀ and 12–30 dB-Hz continuation
C/N₀ in 3 dB steps. This isolates a dependence on prior frequency evidence
with the second word held fixed. It does not qualify blind acquisition.

For coded MFSK with FHSS, bound each 16 ms observation before accumulating
power or complex coefficients. Use the measured energy of the whole
look for a common gain and reject extreme broadband bursts against
recent received levels. Protect a concentrated tone regardless of its
frequency. Keep the noise reference independent of keys, payloads and
retrospective frequency trials. Compute the conditional moments on the
resulting evidence. [Jiang and Wang (2002)](https://hub.hku.hk/bitstream/10722/42925/1/81212.pdf?accept=1)
studied self-normalization for orthogonal noncoherent FFH/MFSK under
multitone interference. Matrix uses overlapping projections, keyed coding
and sometimes coherent accumulation, so its evidence comes from
[paired receiver replays](../docs/matrix-modem.md#paired-fhss-obstruction-replays).

For unpredictable carrier motion specify the absolute offset envelope and
a separate rate allowance. Default to an indoor HVAC allowance based on
observed thermal behavior of each named reference or comparable equipment.
Show the percentage of the declared pairwise offset magnitude and the
interval in the operator's environment control. Retain a measured rate
override and scope each engineering preset to its equipment and lock state.
Resolve baseband and RF rates at their respective audio and translation
frequencies and preserve a shared reference in simulation.

Cover every direction and change of rate within those bounds, including
inside a tone. For ordinary constant-frequency trials charge quantization
and motion from the word midpoint, capped by the absolute offset allowance.
For wider holds, charge the bounded chord deviation and intra-section
excursion. Report inadequate sensitivity or compute
capacity when the required envelope falls outside the supported geometry.
Budget the additional carrier trials and storage separately from
the public launch and keystream cadence. A broader FFT aperture must
account for both its extra noise and power admitted from neighboring legal
tones. Treat a long simulated daily curve as qualification of that stress
model. Field propagation includes other motion and changes in spread.
[Oscillator presets and rate-only search](../docs/matrix-modem.md#carrier-slew-without-a-prescribed-shape)

For the explicit historical daily oscillator experiment, search the
free harmonic coefficients and independent carrier bias. Include the
declared clock stretch and account for the residual at each section.
Use the section's supported spectral aperture and preserve the separate
single-bin statistic. A conservative score bound can certify that a
complete candidate family falls below DATA admission. Preserve exact
scoring for candidates that can pass, physical quiet completion, and
the distinction between an evaluated score and a bounded maximum.
[Daily-motion search and service](../docs/matrix-modem.md#daily-carrier-motion-and-adaptive-apertures)

If both signed carrier extremes cannot fit the normal radio passband,
Auto may require an explicitly indicated wider receive IF. The receive
mixer and external tuning can change independently of the radiated tone
pool, keyed schedule and transmit frequency. Display the actual required
audio span. A negotiated digital format cannot certify the radio's analog
filter. An unavailable part of the RF spectrum provides no evidence of
physical quiet. Preserve all plausible UTC and frequency hypotheses and
charge receiver storage for retained carrier paths and candidate scoring.
[Wide receive IF and verification](../docs/matrix-modem.md#free-running-crystal-wide-receive-if)

## Keys and addressing

Before coding, XOR the payload with AES-256-CTR and Serpent-256-CTR keystreams, preserving bit count. Use separate AES-256 purposes for symbol order, matrices, masks, placement, hops and phase. Keep DATA words contiguous. The 6.25 Hz profile keys its even-second opening by that exact time and each continuation by its full-word UTC bucket. The link planner admits launch periods up to 2.048 seconds. Compact profiles prefer an exact grid when its key interval is wide enough for efficient acquisition. Derive the interval from the greatest common divisor of the launch period and full word duration. Use the 2.000-second bucket calendar where no eligible exact grid preserves address density. Longer grids remain available in explicitly provisioned native compatibility profiles. The receiver dates each possible word onset from capture time and searches the full ±6-second allowance. The launch period controls the arrival schedule and the wait for a launch point. Bind both the payload and waveform streams to the epoch namespace, waveform geometry and [nominal frequency and CDMA channel](../docs/matrix-modem.md#frequency-and-cdma-channels). Round the absolute transmit carrier to the nearest multiple of the smaller of 25 Hz and 40% of the nominal modulation bandwidth, with midpoint ties away from zero. Auto adds the configured RF shift to the transmit audio center. An explicit carrier already includes that shift. Keep this identity through scheduled hops, receive tuning, drift searches and fixed Doppler corrections. Provision the same CDMA label at both ends and search only that channel. Keep the original one-byte encoding for presets 0 (default) through 10 and use length-prefixed names for other strings of 1–5 lowercase ASCII letters or 1–5 digits, without mixing them. Explicit ordinal-addressed experiments use a separate context. [Production UTC calendar](../docs/matrix-modem.md#utc-addressing-and-acquisition) · [Prior key interface and wire research](../_ref/algorithms-matrixModem/fsk-reconciliation.md#integration-and-profile-selection)

## Receiver search

### Independent DATA acquisition and Helper assistance

**The FSK receiver must acquire and track its own timing from DATA, with Helper off or on.** Search unknown arrival, the keyed UTC addresses within at least several seconds in either direction from each capture-time hypothesis, and carrier error, drift and sample-clock uncertainty within the declared local profile. A configured schedule defines candidate geometry. Receiver evidence establishes its alignment. Acquisition after a missed message or restart needs no previously observed address and adds no wire bits. Preserve a usable acquisition route when the pilot pair is absent, weak, unrelated, stale or inconsistent with DATA. Search bounds are local configuration and must be reported when exhausted. [Production UTC calendar](../docs/matrix-modem.md#utc-addressing-and-acquisition)

The several-second UTC requirement applies by default. An explicit end-to-end
timing declaration can narrow the receiver's local set of possible UTC starts
using both stations' clock errors, propagation region and audio timing. Preserve
sample-clock uncertainty independently. This guidance supplies no alignment
evidence and does not imply a disciplined oscillator.
[Matrix timing guidance](../docs/matrix-modem.md#utc-addressing-and-acquisition)

A transmitter can resume RF at another offset within its declared tolerance
while its DATA timing continues. For admitted rolling profiles, the receiver
may combine power on either side of one fitted change of carrier. The same
DATA word, onset and UTC address must account for both fragments. Score against
the enlarged hypothesis family and charge the work against receiver capacity.
The restart search changes receiver processing only. Capture loss clears
uncommitted support, and message completion still uses scored physical quiet.
[Production radio restart search](../docs/matrix-modem.md#radio-restart-during-data)

Use Helper only for frequency and phase assistance. A Helper leading edge, Auxiliary metadata or successful pilot fit cannot establish a DATA slot boundary or DATA ordinal. Helper may begin before FSK so receivers can develop frequency and phase estimates. Configure the lead to the requested precision, pilot strength and propagation conditions, and show when a usable estimate is actually available. An ongoing pair may provide assistance even when its beginning was outside the recording. A separately qualified frequency-scale or sample-clock estimate from differential pilot frequency may correct that scale; DATA still establishes time alignment and ordinal, with the correction's uncertainty included in its search.

Preserve the independent DATA frequency correction and scoring path when evaluating an aided path. An unrelated or biased Helper estimate must not replace a successful independent DATA decision. Channel phase at the DATA frequencies requires a qualified transfer model and fallback. A deep fade near a word edge must not automatically exclude otherwise sufficient whole-word evidence. Qualify any candidate-pruning rule against full DATA recovery under partial support, fading, wrong keys and the complete false-admission budget. [Acquisition, phase transfer and search research](../_ref/algorithms-matrixModem/fsk-blind-helper-acquisition.md) · [Same-IQ failure controls](algorithms-matrixModem/detector-ui/blind-fsk-check.md)

### Projection and evidence

An **aperture** is the receiver's sample interval for one projection. The aligned reference plot uses one cell per aperture. A held tone can use both cell-length and longer apertures. For each timing hypothesis, compatible scoring paths reuse complex frequency projections with equivalent sample support, preprocessing and normalization.

When using shared evidence to skip scoring, bound every active admission branch under the declared search. Include narrow and spread-weighted energy, each coherent window, and any statistical or aided branch, with normalization, clipping and arithmetic error accounted for. Score unresolved candidates with the qualified full path. Preserve the observations required for a physical quiet decision. Evaluate complete work on fresh quiet, near-threshold DATA, blockers, and diffuse or delayed captures before enabling a screen. [Existing bounded projection evidence](../_ref/algorithms-matrixModem/fsk-gpu-routing.md)

| What can happen to the transmitted marks | Receiver response |
| --- | --- |
| A row has one narrow mark near its predicted frequency. | Try one-bin per-tone evidence. Shift the prediction under the configured frequency-offset hypotheses. |
| Doppler spread blurs each mark across nearby columns. | Try weighted sums of bin energies at the configured spread widths. Add evidence along the candidate's track even when the phase changes between rows. |
| Several rows are faint and their complex projections share a consistent phase after correction. | Gather at the predicted frequencies. Undo the keyed phases and correct timing, offset and drift. Try adding complex values over windows of different lengths. |
| Multipath changes the phase from frequency to frequency. | Try shorter coherent windows and retain per-tone evidence. A deep fade can leave little energy for either branch. |

In the annotated format drawing, slots 23–26 have keyed offsets **90°, 180°, 90°, 90°**. Rotate their captured projections by the opposite angles. On the flat test path they then point in the same direction. A four-tone window sums them before squaring the magnitude. The per-tone score uses each tone's energy first. The two-family reference scores both branches on the same block, including when spread is plausible, and applies their separate calibrated cutoffs. The diagram and combining rules below describe that reference. Soft statistical and Helper-aided receivers need their own jointly calibrated rule, with an independent DATA path preserved. [Receiver variants and evidence](../_ref/algorithms-matrixModem/fsk-soft-combining.md)

```mermaid
flowchart TD
    input["Continuous received samples"] --> acquire["Acquire DATA timing and ordinal<br/>Search local waveform hypotheses"]
    input --> helper["Optional Helper frequency and phase estimate"]
    acquire --> block["Acquired block · active or quiet"]
    block --> bins["Project candidate sample apertures<br/>Keep complex frequency bins"]
    helper --> aided["Additional aided projection<br/>Retain independent DATA evidence"]
    bins --> aided
    aided --> phase
    bins --> energy["Per-tone energy<br/>Sum weighted powers near each predicted mark"]
    bins --> phase["Coherent windows<br/>Gather and align complex values at the marks"]
    energy --> esum["Add repeat evidence by coded byte<br/>Sum 32 entries per word"]
    phase --> csum["Sum complex values within a window<br/>Then take squared magnitude"]
    csum --> ladder["Add window energies<br/>Repeat for configured window lengths"]
    esum --> decide["Take each branch's maximum<br/>over words and configured hypotheses"]
    ladder --> decide
    decide --> commit["Apply cutoffs and commit in calendar order"]
    commit -->|advance ordinal| block
```

**Input and search coverage.** Use fixed gain and a linear guarded passband with radio blanking and noise reduction off. Translate and filter 48 kHz real audio to 3,200 complex samples/s. Allow wider qualified capture for offsets, spread and transitions, or filtered 400 samples/s at `j = 3`. Estimate noise from the received passband using a method qualified for its color, interference and fading. The historical four-bit route estimates component scale `σ` from the lower quartile of complex power under circular Gaussian noise, rounds I/Q at `0.45σ` and erases nonfinite or out-of-range codes beyond −7…+7. Qualify that conversion against soft projections before selecting it. Preserve usable high-dynamic-range DATA evidence when strong Helper or interference is present. [Soft receiver and quantization findings](../_ref/algorithms-matrixModem/fsk-soft-combining.md)

Search every word and every applicable configured timing, frequency-offset, drift and spread hypothesis on the selected sideband, including after a miss. The DATA search runs without pilot lock or a visible trace. Helper may independently narrow frequency and phase uncertainty, with the independent DATA route retained. Fault searches require explicit selection and preserve ordinary sensitivity, false-word performance and capacity when off.

**Projections.** Match rectangular apertures to the tone, including intermediate frequencies for held tones and the configured phase ramp. The two-family reference uses a timing step of one eighth of the phase interval (one tone here), refined to `1/(8 × band span)` for coherent timing where finer. For a coherent window of duration `U`, its frequency step is `1/(2U)`. Qualify any alternative grid for fractional-arrival and off-grid losses over the same uncertainty bounds. Correct signed-frequency phase, samples entering and leaving a shifted window, clock slip and intra-window drift, or qualify the mismatch. [Timing coverage and cost](../_ref/algorithms-matrixModem/fsk-timing-coverage.md)

| What the receiver combines | Rule |
| --- | --- |
| Per-tone energy | For each block try a single bin and Gaussian full-2σ spread widths 10/30/60/120/250/500 Hz. Sum weighted bin energies, using one spread hypothesis across the block. Normalize by time and frequency medians, using surrounding noise bins for small grids. Weight each hop by inverse noise and erase unusable hops. Combine its tones at a common offset before marginalizing that offset. The compact reference clips at 4–8 times the noise mean and quantizes to 0…15. Qualify that compression against soft evidence for the selected conditions. |
| Complex tone projections | For one candidate and one timing/frequency trajectory, let `zₜ` be its corrected complex projection for tone `t`. Within each window, add the projections first and then take the squared magnitude. At a given window length, add those energies across windows, including the actual exposure of a final partial window. The receiver also evaluates shorter within-tone windows where configured. |
| Window lengths | Without hopping the longest coherent span is the block. With hopping it is the active part of one hop, since a retune can introduce an unknown phase. Add energies across hops. On HF subdivide to the configured shortest window (target 1/64 block, limited by the hop). Below 9 kHz use cells within tones, per-tone energy, then two-tone windows doubling up to the block. |

**Why keep both branches?** Two corrected projections of `+1` and `−1` contribute zero to a long complex sum, yet each carries unit energy. Undoing the keyed phase leaves any phase difference imposed by the path. A shorter window can help if it separates opposing contributions. If the path removes the energy at all used positions, both branches lose it. [Static two-path example](../_ref/algorithms-matrixModem/fsk-lattice-validity.md#when-the-tones-survive-but-their-coherent-sum-vanishes) · [Measured coherent and per-tone decisions](algorithms-matrixModem/block-reception/README.md#coherent-branch-and-protected-per-tone-fallback)

## Block decision and completion

**Scored physical quiet is the only end-of-message indicator.** Both peers use the same count of consecutive full DATA blocks scored as absent. Console defaults to one and also supports two. [Satellite Matrix](../docs/matrix-satellite.md#relay-gaps) requires five. After the first scored quiet observation, the Console can show a possible compact-text interpretation alongside the exact bits. This is provisional when the receiver is configured for two quiet slots. A separately enabled beacon may continue, so Helper presence or absence cannot determine DATA completion. The Matrix FSK layer recovers bits from fixed-geometry code blocks and has no packet layer, packet-length header or in-band end marker. The local profile fixes DSP geometry and resource bounds. Data Pump’s received-content restrictions serve its goal of preventing automatic malware spread. Received data stays inert and cannot select commands, file paths or network endpoints. [Matrix design requirements](matrixModem.md) · [Security boundaries](../docs/security.md)

The two-family reference standardizes the word scores **within each hypothesis** before comparing maxima. It gives each branch half the block's false-admission budget and calibrates a separate cutoff for its maximum over the entire configured search. Use deterministic ties and strict exceedance. Additional aided or statistical paths require a qualified joint decision rule and budget. Missing optional Helper evidence must leave the independently qualified DATA rule available. Recalibrate changes to conditioning, searched hypotheses, truncated apertures or the decision rule. The provisional ten-bit target is `10⁻⁴` false admissions per quiet block. In the tested HF fixture one of 30,000 fresh quiet blocks was admitted. Its one-sided 95% upper bound, `1.58 × 10⁻⁴`, still exceeds the target. The following table describes that two-family reference. [Quiet-block measurements](algorithms-matrixModem/block-reception/README.md#one-false-admission-per-ten-thousand-quiet-blocks)

| First matching condition | Block result | Effect on an open message |
| --- | --- | --- |
| Input unusable or either branch unavailable | **Unscored** | Break the consecutive-absence count. |
| Per-tone maximum exceeds its cutoff | **Per-tone winner** | Accept word and clear the absence count. |
| Coherent maximum exceeds its cutoff | **Coherent winner** | Accept word and clear the absence count. |
| Both branches scored and neither passed | **Scored absence** | Count one. Close when the configured one- or two-slot count is reached. |

Budget blind DATA openings across elapsed listening time as well as word durations. For the ordinary UTC energy opening check, target at most one expected false opening in the longer of one day or 10,000 word durations under the independent-placement model. Qualify correct-key interrupted and weak signals, structured interference and unrelated-key traffic separately. A claim about operator-visible false admissions on a live capture must include all enabled admission paths. [Opening verification](../docs/matrix-modem.md#checking-blind-data-openings)

For one-cell blind coherent openings, distinguish white noise from a strong unrelated transmitter. Recurrent peaks require [conditional position and phase evidence](../_ref/algorithms-matrixModem/fsk-presence-calibration.md#conditional-check-under-strong-interference) on the retained finalists. Keep the weak wanted and interrupted overlap controls alongside the [wrong-key counterexample](../docs/matrix-modem.md#coherent-openings-under-strong-unrelated-transmissions).

For a two-slot receiver, **word → absence → unscored → absence → word** stays open. Retain the interior gap as erasures. The configured number of consecutive scored absences closes the message. Two fully extinguished transmitted blocks can look exactly like physical quiet and cause premature closure. Continue advancing the public ordinal across closure. The next accepted word opens a new message. Payload, idle slots inside a hop, EOF and resource limits cannot close a message. [Outage and missing-input evidence](../_ref/algorithms-matrixModem/fsk-reconciliation.md#receiver-evidence)

A receiver joining during a message may recover a complete suffix word and subsequently observe physical completion. Report the recovered segment and any missing coverage. That outcome leaves earlier payload recovery unknown. Truncating a capture must preserve every previously supported decision and must leave an unfinished quiet interval unscored. [Partial-record controls](algorithms-matrixModem/detector-ui/blind-fsk-check.md#deterministic-checks)

## Detector display and native prototype

Use a runnable prototype in the application's native C++ GUI toolkit, fed by value-owned snapshots of the actual receiver observations and decisions, as the implementation reference. Keep coordinate mapping, power normalization, controls, phase meanings and receipt timing documented alongside reproducible fixtures. Screenshots and format illustrations supplement the executable. [Native prototype and handoff](algorithms-matrixModem/detector-ui/README.md) · [Display research](../_ref/algorithms-matrixModem/fsk-detector-display.md)

The waterfall displays the actual FFT, DFT or other detector projections and accumulated evidence that produced the receiver result. Label input-bin power and accumulated decision statistics with their normalization, bandwidth or integration interval. Show accumulated evidence as linked overlays or receipts in the same waterfall, keeping its units distinct from transmitted-tone amplitude. Overlay contributing tone positions or frequency apertures and distinguish pending candidates, admitted DATA, scored absence and unavailable evidence. On the side, show the measured tone phases, applied corrections and coherent sums used by the selected strategy. This supplies the phase diagnostic normally provided by a constellation plot. Label poorly determined phase when the projection is weak. A native oscilloscope trace spans the full horizontal space in a row above or below the waterfall.

During reception and modeled transmission, use the strongest qualified complete receiver strategy for the configured conditions, including coherent accumulation when valid and sensitive energy/statistical combining when phase changes. Display its actual calibrated decision rule, including each branch's score and cutoff. Branch scores have their own scales; the two-family reference gives a passing per-tone word priority even when the coherent score is numerically larger. Identify the admitting branch and its selected aperture. A supporting or manually inspected candidate shows its own aperture and cutoff status without replacing the receiver decision. Display selection alone does not rescore samples or change admission.

Make below-floor accumulated evidence, search progress, input support, processing latency, backlog and overload inspectable. Show receiver estimates and conclusions only after their required samples and processing are available. Retain the received spectrum for inspection even when acquisition fails.

| Control | Required behavior |
| --- | --- |
| Operating mode | Receive, Transmit, and accelerated Simulation. An explicit configured-calendar comparison identifies its supplied timing and ordinal assumptions. |
| TX waterfall source | Default full-amplitude composite output with a receiver-noise reference, or a real-time modeled receiver including the configured drift, spread, clock error and receiver noise. |
| Receiver evidence and phase | Inspect the native projection, energy/coherent evidence and phase actually used by the detector. Manual choices identify the evaluated strategy. |
| Channel and search settings | Configure noise, oscillators, clock uncertainty, delay/Doppler spread and search margins. Keep injected truth out of receiver inputs. |
| Power, beacon and cover | Expose the component references and optional controls defined above, including Helper lead, absolute FSK and noise power, and the required PEP and calibrated drive with Helper off. |
| Processing | Provide a live view of the busiest assignments and CPU and GPU utilization, with the completed run retained during simulation replay. |
| Replay speed | `0.20×`, `1×`, `5×`, `3 s`, `30 s`. The duration choices play the whole completed simulation in that wall-clock time. Default to `3 s`. |
| Replay transport and history | Pause, Play, Replay, Follow and a vertical scrollbar, preferably on the left, for reviewing the waterfall. |

Full-amplitude TX retains the displayed noise floor and generally keeps the amplitude scale referenced to that floor. Strong tones may saturate the colors while their numeric levels remain available. Label a calibrated TX-source prediction and its modeled noise reference separately from the actual detector arithmetic and decisions on the corresponding sampled receiver input. Keep both inspectable in the same waterfall view. Actual transmission runs in real time and finishes without an automatic replay. Accelerated simulation computes as fast as possible and then starts the selected replay.

## Realistic simulation and qualification

The ordinary simulation must begin from unknown arrival and require DATA acquisition and tracking from the same noisy samples used for decoding. Give the receiver only its public configuration, key and explicit prior bounds. Keep source timing, actual ordinal, payload, emitted component arrays, channel taps, injected carrier/clock errors and exact noise variance in the transmitter/evaluator. A separately labelled configured-calendar or ideal-information run can measure the cost of acquisition or a model assumption. [Native simulation boundaries](algorithms-matrixModem/detector-ui/blind-fsk-check.md) · [Research assumptions](../_ref/algorithms-matrixModem/fsk-blind-helper-acquisition.md#short-burst-prototype-contract)

Propagate the composite DATA, cover, pilots and Auxiliary through the same continuous channel and sampling-clock transformation. Preserve relative component powers, independent noise before and after the burst, fractional arrival, delayed tails and the actual samples needed for filtering and interpolation. Vary first ordinal and payload across trials. Expose fixed observation horizons and search limits independently of source length. Include colored noise, interference and converter clipping where relevant to a result, and identify analog effects that the model omits.

Include Helper-off and Helper-on DATA, changed Helper lead, an ongoing or unrelated pair, wrong keys, ordinals outside the declared menu, noise, single-pilot, pair-only and beacon-only inputs. Use paired samples to investigate assistance or cover penalties. Check deep fades, partial captures and each configured one- and two-slot completion count. Calibrate the complete searched decision over time, frequency, words, ordinals and detector branches on independent null data. Count false DATA and false completion separately. Small smoke-test groups establish regression coverage and retain their sample-size limits.

Exercise bounded carrier motion with irregular rate changes, stops and
reversals. Apply the chosen environmental allowance to both the clock and
RF trajectories with their respective rates. Use fixed-shape curves as
controlled experiments and keep their assumptions with the results. The
production receiver uses the declared envelope and captured DATA, with the
realized oscillator trajectory private to the simulation source.
[Coverage and measured oscillator transients](../_ref/algorithms-matrixModem/fsk-long-duration.md#rate-only-carrier-coverage)

Report waveform construction and channel simulation costs separately from receiver costs. Charge preparation, filtering, acquisition, rejected candidates, tracking, scoring and completion to complete receiver service and replay availability. Verify workspace bounds and sustained backlog handling before claiming a real-time computational ceiling. The current bounded captures, acquisition ranges, thresholds, test outcomes and GUI checks are recorded with the experiment, while long-duration configured reception retains its own evidence scope. [Blind-capture results](algorithms-matrixModem/detector-ui/blind-fsk-check.md#local-release-results) · [Long-duration measurements](algorithms-matrixModem/detector-ui/long-link-check.md)

## Processing limits

**Default (fastest)** selects qualified algorithms, arithmetic and assignments for the highest practical complete-receiver capacity and DSP workspace capacity on challenging cases. Evaluate sensitivity and false-admission effects proportionately against the complete computational benefit. Investigate suitable lower precision and Tensor Core routes, including after Helper/DATA isolation, while retaining sufficient range and precision for sensitive inputs, state and accumulators. GPU utilization, minimum byte counts and universal agreement with higher-precision scores are not independent acceptance criteria. The original blanket INT4 premise is superseded by this qualification requirement. [Automatic-mode contract](../docs/gpu-precision-controls.md#automatic-mode-prioritizes-computational-ceiling) · [Precision findings](../_ref/algorithms-matrixModem/fsk-reconciliation.md)

Share `W = 2H` native software workers across stages, where `H` is effective logical CPU capacity after affinity and quota. Honor explicit limits and preserve all configured hypotheses and physical completion. Reuse schedules, projections and gathers within admitted workspace. Size accumulators and squared magnitudes for the maximum configured duration. Keep modem DSP and persistent state in the compiled native application. [Native processing contract](../docs/development.md#native-processing-and-integration)

**Tone gathers and cell transforms scale separately.** At fixed spacing and airtime, longer tones with fewer copies leave fewer tones to gather per candidate. The number of cell apertures stays the same if the receiver still projects every cell. At fixed copy count, longer tones give the receiver more time per block and add cell apertures. Measure both stages and the full timing, frequency and drift search when qualifying a slower profile. [Sub-9 kHz tone-rate study](../_ref/algorithms-matrixModem/Fable-5.2/sub9khz-fsk-rate-and-spacing.md#5-tone-rate)

### What the CPU and GPU can take

A **transform portion** is a batch of ready sample apertures at one timing alignment, such as several one-cell rows. FFT routes compute a regular grid of bins. A matrix-product DFT can compute just the requested frequencies. The output is a tile of complex bins shared by hypotheses with compatible apertures. A **search portion** is a range of candidate words at a ready alignment or evidence table. Those words reuse the same projections. Candidate tiling bounds the live tables and leaves more workspace for incoming blocks.

The diagram shows candidate routes for the two-family reference. Each route needs qualification for its complete receiver work before automatic selection.

```mermaid
flowchart TD
    samples["Ready samples<br/>Batch of aligned apertures"]
    samples --> cpu["CPU FFT"]
    samples --> gpu["GPU FFT"]
    samples --> dft["GPU matrix DFT<br/>Tensor Cores"]
    cpu --> bins["Reusable complex bins"]
    gpu --> bins
    dft --> bins
    bins --> energy["Per-tone tables<br/>One per timing and spread hypothesis"]
    bins --> gather["Coherent search<br/>Gather tone sums for a tile of words"]
    energy --> lookup["CPU or GPU table lookup<br/>Walsh–Hadamard route where qualified"]
    gather --> direct["Small offset and drift bank<br/>Direct scoring"]
    gather --> wide["Broad offset and drift bank<br/>Dechirp, then CPU or GPU FFT<br/>or Tensor Core matrix DFT"]
    lookup --> decision["Finish both searched maxima<br/>Apply cutoffs and commit in order"]
    direct --> decision
    wide --> decision
```

Choose one qualified transform route for each batch and one scoring route for each portion of its branch. The lower matrix DFT searches residual frequency using each candidate's tone sums. Its input comes from the upper transform and the gather. Reuse the gather over compatible hypotheses. Recompute or correct the projection when the timing hypothesis moves the sample boundaries. Qualify each route for its geometry, arithmetic and decision rule. [Route and reuse details](../_ref/algorithms-matrixModem/fsk-design-study.md#13-computation-and-simulation)

The native short-burst prototype assigns coarse blind word search to the CPU, a compatible physical Vulkan GPU, or both on disjoint portions. The host computes the FFT rows and retains the decision rule. Qualification targets include NVIDIA RTX 4090 desktop and Laptop, RTX 4060 Ti **16 GB**, RTX 5090 and RTX PRO 6000 Blackwell, Intel Core i9-13900H Iris Xe and newer integrated graphics, and representative AMD Radeon integrated graphics including Ryzen 5 PRO 5650U and Ryzen 7 8840U systems. Record the actual device and driver, including the execution route. [Representative receiver hardware](../docs/triad-performance.md#representative-receiver-hardware) · [Native prototype and device requirements](algorithms-matrixModem/detector-ui/README.md#blind-word-search-on-cpu-and-gpu) · [Score bounds and qualification rationale](../_ref/algorithms-matrixModem/fsk-gpu-routing.md)

The requested AMD target was described as “Radeon 5060u and newer”; that product name remains unverified. The measured Ryzen 5 PRO 5650U is a named representative, not confirmation of that identifier. Distinguish compatible builds, forced feature-path checks and CPU fallback from actual GPU execution. Physical Intel qualification remains open. [Device evidence and naming](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#hardware-evidence)

### Assignment timings and utilization

Enumerate the strategies for the few processing stages that dominate receiver time. Include CPU FFT, GPU FFT and GPU matrix DFT where they solve the same transform work. For each measured route, identify the device, arithmetic, batch geometry, completed work and wall time per comparable work unit. Count preparation, transfers and reduction where the assignment requires them. Record queue wait separately from execution when the scheduler has a queue. GPU execution timing ends when the assigned work completes. Identify unsupported and unmeasured routes explicitly.

Provide a top-like view of active work and the stages ranked by measured wall time. Report recent and cumulative execution time and completed assignments by route. Compute process CPU utilization as `100 × process CPU time / (elapsed wall time × effective logical-CPU capacity)`. The software worker limit is a separate quantity. Show GPU device utilization from the available driver counters and attribute receiver work separately to the device that executed it. State the sampling interval or counter scope. Stage wall times may overlap on a concurrent backend.

For memory-sensitive assignments, expose logical input-row, keyed-map and result bytes. Report host packing/upload, readback and refinement time separately from device command time, and identify buffer memory types and heaps in diagnostic reports. Hardware PCIe, DRAM and cache counters have their own scope and observation interval. Mark unavailable counters explicitly. Logical payload bytes, mapped-copy time and GPU busy percentage do not establish physical memory bandwidth or saturation. [Mapped-memory measurements and limits](algorithms-matrixModem/detector-ui/README.md#bandwidth-and-mapped-memory)

Retain the measured assignment report at the end of a simulation. Replay speed controls source-time playback and leaves the compute-clock measurements intact. Show current device samples separately from the retained run. Archive reference-route measurements with their workload, transfer boundaries and provenance. Route selection requires comparable completed receiver work, consistent coverage and full-stream service evidence. [Processing view and reference timings](algorithms-matrixModem/detector-ui/README.md#processing-assignments-and-utilization)

### Memory locality and assignment boundaries

**Divide work to improve complete receiver service within the admitted memory budget.** Account for shared inputs, repeated reads, memory placement, staging, result traffic and CPU/GPU contention when choosing portions and their order. Disjoint word or timing hypotheses can still read the same aperture rows. Favor batches that reuse projections and maps when the saved traffic outweighs dispatch, packing and merge costs. Compare CPU-only, GPU-only and concurrent assignments on the same complete work; fewer copied bytes alone do not establish the fastest route. Preserve the full configured search, decision rule and ordered completion.

Evaluate an idle processor by its contribution to the whole schedule. A slower solo CPU or GPU may shorten service by taking a shard, preparing a later aperture or running an independent stage while the other processor handles the critical path. Measure uneven allocations and shared-memory contention as well as balanced hosts. Keep device identity and topology with the result. Timing changes while backlogged should prompt a bounded comparison so that a transient slowdown cannot permanently exclude a useful assignment. [Production dispatch and hardware evidence](../docs/matrix-modem.md#native-search-strategies-and-dispatch)

Keep validated immutable projections and keyed maps resident when reuse improves complete receiver service within admitted workspace. Reuse requires equivalent contents, indexing and relevant processing context, with valid lifetimes and storage. Invalidate or repopulate cached data whenever those conditions cease to hold. Bound retained inputs, buffers, scratch and pending results over their actual lifetimes. Reduce redundant transfers and preserve the evidence needed by the qualified decision route. Alignment, padding, staging or contiguous copies may be used when their complete measured cost is preferable. The current Vulkan backend's exact bank-identity checks, compact rows and host refinement remain its implementation contract and validation requirements. [Native residency and row-packing contract](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#rows-maps-and-readback-bandwidth)

Reuse overlapping sample apertures only when their samples, preprocessing and full normalization context are equivalent. The prototype's column medians and capping depend on the whole search group. Production lookahead retains raw FFT bins before normalization and indexes them by the actual input coordinate. On integrated GPUs, include shared-RAM capacity and contention. On discrete GPUs, include the actual interconnect and memory placement. Qualify each arrangement on its device. [Measured benefits, limits and remaining alternatives](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#rows-maps-and-readback-bandwidth)

### How work is rebalanced

Start from measured route costs and the oldest ready work. For example, while the GPU scores a large candidate tile, the CPU can transform a batch of later rows or prepare the next schedule. Dispatch more transform batches to the GPU when it has room and that clears the full queue faster. A downstream search becomes eligible when its required bins are ready. Keep bins resident when that saves a transfer, and reserve workspace for search and ordered results before preparing more rows.

```mermaid
flowchart TD
    ready["Oldest ready portions<br/>Inputs and workspace available"] --> assign["Assign CPU and GPU work<br/>Use measured cost and input location"]
    assign --> done["Finish portion and release dependent work<br/>Measure elapsed cost and backlog"]
    done --> balance{"How is the full stream keeping up?"}
    balance -->|as predicted| ready
    balance -->|persistent timing mismatch| test["Compare qualified assignments as slack permits<br/>Keep the one that clears backlog faster"]
    test --> ready
    balance -->|fastest full search falls behind| overload["Report overload"]
```

On the recorded Blackwell transform benchmark, cuFFT beat the FP16 matrix DFT by **2.08×** for batches of 4,096 apertures. At 32,768 apertures the matrix DFT led by **1.21×**. Its lead at that size shrank to **1.02×** during concurrent direct search. Measure whole-stream service under load to decide which assignment of CPU and GPU work clears the backlog fastest. The benchmark used synthetic stage inputs. [Batch timings](algorithms-matrixModem/fsk-lattice/results/gpu/chunks.out) · [Concurrent timings](algorithms-matrixModem/fsk-lattice/results/gpu/contend.out) · [Assignment evidence and limits](../_ref/algorithms-matrixModem/fsk-reconciliation.md#assigning-work-across-cpu-and-gpu)

On raw IQ, a reduced-precision route must also preserve weak searched bins
when larger signals cancel in the projection. Bound errors before detection
can discard those candidates. Conditioned projection and full-precision
fallback remain part of the assignment cost, including on quiet and
interference-heavy input. [Conditioning and score bounds](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#conditioning-a-tensor-core-projection)

Choose the fastest qualified **complete** search on active, quiet and unsuccessful blocks. Preserve all configured hypotheses across portions. Count preparation, transfers, live workspace and ordered decisions through closure. Eliminate redundant computation through reuse or equivalent algorithms. A mode that omits required hypotheses is a separately labelled reduced-search mode and cannot qualify as complete receiver capacity for the original configuration. Changes to arithmetic, conditioning or the decision rule require applicable calibration and reception/cost evidence. [Receiver qualification requirements](algorithms-matrixModem/block-reception/README.md#receiver-qualification-requirements)
