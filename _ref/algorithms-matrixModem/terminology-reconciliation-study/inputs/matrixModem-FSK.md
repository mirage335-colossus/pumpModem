# Matrix Modem FSK specification

Draft for a standalone modem. The native ten-bit HF reference uses a configured calendar, hopping off and reproducible test schedules. Wire interoperability, field sensitivity and sustained service for the full search remain open. [Implementation status](algorithms-matrixModem/block-reception/README.md#implementation-status) · [Coding gain and throughput](#coding-gain-and-throughput) · [Research and measured limits](../_ref/algorithms-matrixModem/fsk-reconciliation.md)

## Short-word airtime

**Prioritize getting the first ten-bit word through on the weakest intended links.** A word can carry enough information for the operators to arrange a faster link. When a single attempt can take hours, size it for the required first-attempt delivery probability before minimizing airtime.

1. **Choose spacing and tone rate for the link.** Select the FSK spacing for the expected spread and usable band, then select the tone rate for the energy and phase coherence the receiver can use. [Waveform settings](#choose-spacing-and-tone-rate)
2. **Size the copies and interleaver.** Use the ten-bit word of the existing code and the fewest copies that meet the delivery target at the expected received power and loss pattern. Compare qualified tone and hop settings if another geometry can deliver the word sooner. Configure the chosen profile at both ends in advance. [Interleaver and loss targets](#interleaver-span-and-lost-hops)
3. **Use the shortest qualified schedule.** Require the missed-word, wrong-word and quiet false-admission targets, plus complete receiver service within the deadline and workspace limits. Once a schedule under 10 s meets those targets, use it without extending it just to increase interleaver span. A resend uses a new public ordinal. A fully obscured block needs another reception opportunity. [Short-word sizing and qualification](../_ref/algorithms-matrixModem/fsk-reconciliation.md#short-word-airtime)

| One ten-bit word | Scheduled airtime | From block start through two quiet blocks |
| --- | ---: | ---: |
| Shortest HF draft schedule, hopping off, 32 one-cell tones (`L = 1`) | 5.12 s | 15.36 s |
| Shortest draft schedule with 0.4 s hops, 32 one-cell tones (`L = 1`) | 6.40 s | 19.20 s |
| Native HF fixture, hopping off, 64 one-cell tones (`L = 2`) | 10.24 s | 30.72 s |
| Two-copy schedule with 0.4 s hops, 64 one-cell tones (`L = 2`) | 12.80 s | 38.40 s |

A word can be admitted at its block decision. The completion column includes the required trailing quiet. The times start at the scheduled block boundary. Waiting for that boundary and receiver processing add to end-to-end latency. Payloads of one through ten bits use the same ten-bit word format, so at a fixed schedule and power they take the same airtime and transmit energy. The 5.12 s and 6.40 s schedules still need noisy receiver qualification. The one-copy codebook passed the exact position check on four fixed schedules. [Short hop check](algorithms-matrixModem/code-identifiability/README.md#short-hf-hop-check) · [Physical completion](#block-decision-and-completion)

## Reading the transmit format

| Term | Matrix FSK meaning |
| --- | --- |
| **Tone** | One FSK beep at one assigned frequency position, held for `C` cells. A **held tone** uses `C > 1`. |
| **Cell** | Base time unit `T`. For spacing `Δf` in Hz, a cell lasts `1000/Δf` ms. At one cell per tone, that is also `1000 / tone rate` ms. |
| **Row** | One cell of observations in the aligned HF reference waterfall. Its FFT uses 512 samples at 3,200 complex samples/s, spanning 160 ms. A tone in the format drawing spans `C` cell rows. |
| **Position** | One allowed tone centre. Positions are spaced `Δf = 1/T` apart when `T` is in seconds. |
| **Block** | The full waterfall rectangle for one scheduled word, including all rows and any hop guards or unused slots. |
| **Hop** | With frequency-hopping spread spectrum (FHSS), one stay at a temporary shift frequency, including its quiet edges. A hop can hold several tones. |
| **Payload** | The useful message bits. A short command can carry a single bit. |
| **Word** | The fixed-size input to the block code, after encryption. The minimum transmitted word is 10 bits. |
| **Coded symbol** | One internal 8-bit code label derived from the word. Each **copy** uses one tone slot and that slot's placement map. |
| **Keyed phase** | One scheduled phase offset per tone, even when the tone spans several cells. Consecutive tones can receive the same offset. |

![Animated illustration of the HF transmission format and receiver. Tones and their keyed phases scroll together. The guides mark one tone and its FFT row, the gap between two adjacent tone centres, interleaved copies, receiver scores and trailing quiet.](algorithms-matrixModem/block-reception/format-waterfall.gif)

This animation illustrates the **transmission format and receiver algorithm**. The explanations stay visible as the waterfall scrolls. In this one-cell HF example, the vertical time bracket spans one **160 ms** tone and its FFT row, giving **6.25 tones/s**. The horizontal frequency bracket spans the **6.25 Hz** between two tone centres in different rows. The inset magnifies that same gap. Colors show received bin power. The side column shows the scheduled transmit phase offset of each tone. Its brackets appear for the keyed-phase and coherent-score examples. Playback pauses at the end of the last block and again after all **1.28 s** of the simulated trailing-quiet excerpt are visible. The receiver needs two full scored quiet blocks to close the message. [Static annotated format drawing](algorithms-matrixModem/block-reception/format-waterfall.svg) · [Open the GIF](algorithms-matrixModem/block-reception/format-waterfall.gif) · [Reproduce both views](algorithms-matrixModem/block-reception/README.md#reproduce-the-transmit-waterfall)

### Mandatory tone rules

- **One tone at a time.** Use a full-power, constant-amplitude tone during each flat interval. Only the selected frequency position carries data.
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

The 64-tone HF schedule carries ten bits in 10.24 s, about **0.98 payload bit/s** in consecutive active blocks. An isolated full ten-bit word takes 30.72 s through the two scored quiet blocks, about **0.33 payload bit/s** before errors, start wait and receiver latency. Practical link-budget gain and proximity to the spread-limited throughput ceiling remain open. Measure them against a matched baseline at the required spread, power, word-error and quiet-admission targets, including synchronization and full receiver service. [Channel limits and payload rate](../_ref/algorithms-matrixModem/fsk-coding-gain.md#which-limit-is-relevant)

### Interleaver span and lost hops

With hopping off a block lasts `32LCT`. With hopping on, `q = floor(flat cells per hop / C)` whole tones fit per hop and must be at least one. The block occupies `H = ceil(32L/q)` whole hops. Leave residual cells and unused final slots idle. A hop may carry more tones than there are copies of a label. The required span comes from the loss budget below. Both ends use the configured profile and clock-derived calendar, with no length fields or feedback.

**Spread the existing codeword across the full scheduled span.** For profiles designed to survive outages, balance a keyed, aperiodic placement across the span in time. Spread repeated labels across different hops or parts of the span when the geometry permits. Permutation alone adds no airtime. The acceptance test is the information and usable signal that survive, including when both copies of a label are lost.

| Transmission | Mandatory interleaving and recovery target |
| --- | --- |
| Short exchange | Schedule only the tones the link needs. Use the declared channel loss and false-admission targets to decide whether a one-copy word suffices. |
| Many hops or expected burst interference | Configure a positive lost-hop fraction `f` and the longest bursts to survive. With `H` actual hops, qualify at least `ceil(fH)` lost hops under the declared patterns. Include a loss cap per sliding window when recurring interference can cluster. For hopping off, express the same requirement in time or tone slots. |
| Hours or intermittent contacts | Size for the shortest credible usable window `U` in the scheduled span `D`. If only that window can be received, the required discard fraction is `1 − U/D`. Spread information about the whole payload across the span and qualify recovery from every allowed window, including its minimum received power and losses inside it. |

Establish that each required surviving footprint distinguishes all words, by a bound or a count, before testing noisy admission, sensitivity and full receiver service. If a candidate fails, compare different placements, hop patterns, codes or longer schedules against the same loss target. A random shuffle or an average lost fraction alone gives no recovery guarantee. [Sizing for burst and capture windows](../_ref/algorithms-matrixModem/fsk-code-identifiability.md#sizing-for-burst-and-capture-windows)

![All 32 coded symbols and their two copies across 32 hop groups. The middle 16 hops are erased.](algorithms-matrixModem/code-identifiability/hop-interleaving.svg)

The diagram uses one of four tested 10-bit schedules with 16 positions and two tones per hop. The two copies of each symbol are **1–29 hops apart** in this schedule. Erasing the middle 16 hops leaves seven symbols with zero copies, 18 with one and seven with two. All **1,024 words** still have distinct surviving position sequences. [Reproduce this erasure pattern](algorithms-matrixModem/code-identifiability/README.md#interleaving-example)

The exact distance and span bounds for these four codebooks allow **any 26 known hop erasures** or **one contiguous run of up to 29**. The first ambiguous patterns occur at 27 arbitrary losses and 30 contiguous losses. An ideal nearest-codeword decoder on hard hop labels also has the guarantee `2e + s < 27`, with `e` wrong hop labels and `s` erased hops. For example, with 16 known erasures it can correct up to five additional wrong labels. [Exact enumeration and assumptions](../_ref/algorithms-matrixModem/fsk-code-identifiability.md)

### Interleaving across a long message

A daily message with only one reliable skywave hour needs recovery from **any allowed one-hour capture in its 24-hour schedule**. That leaves about **4.2%** of equal transmitted exposure before losses within the hour. Require enough surviving code information and energy from that window. Include offsets across day boundaries if the link can open there.

A single long coded word can span the window within one physical block. For a message of several words, distribute copies of the entire payload or outer-code redundancy across the configured interval. That assembly needs bounded state indexed by the configured calendar so it can retain useful observations across physical reception episodes. Each episode still closes on two scored quiet blocks. A day-long delivery window, EOF or exhausted quota gives no physical completion or recovered message. The daily and multiword cases require separate qualification. [Long-message constraints and candidates](../_ref/algorithms-matrixModem/fsk-code-identifiability.md#sizing-for-burst-and-capture-windows)

### When a loss can be budgeted in dB

Losing 16 of 32 equal-exposure hops removes half the collected signal energy, **3.01 dB**. A link can budget for that loss when the surviving labels still distinguish the word and their scores are reliable at the remaining SNR. Burst duration and the loss pattern matter as much as the mean lost fraction. A complete block outage supplies zero word evidence.

Over-the-horizon radar can leave corrupted evidence as well as flagged erasures. In the modeled 10 kHz, 50-sweep/s case at +60 dB interference-to-noise ratio, the best tested conditioning chain consumed **0.5 dB** with coherent sweeps and **22.7 dB** with random phase per sweep. These are weak-tone power equivalents. Qualify weighting, erasure detection, word recovery and quiet-block admission on the expected interference before budgeting it as a margin. [Loss and margin models](../_ref/algorithms-matrixModem/fsk-design-study.md#9-margin-interference-and-lost-hops) · [Swept-radar results](algorithms-matrixModem/othr-interference/results/othr_tolerance.md)

## Waveform profiles

### Choose spacing and tone rate

**Configure FSK spacing `Δf` and flat-interval tone rate `r`.** In the draft preset family, `j = log₂(6.25 Hz / Δf)` is derived from the chosen spacing. The receiver derives the cell duration `T = 1/Δf` and the whole-cell hold `C = Δf/r`. Choose a rate that gives integer `C ≥ 1`.

| Control | Effect and selection |
| --- | --- |
| **FSK spacing `Δf`** | Pick a position grid for expected Doppler spread, offset uncertainty and usable passband. The draft spacings are 6.25 Hz and successive halvings. A tighter grid fits more choices into a narrow band. A wider grid spacing separates adjacent alternatives under spread. |
| **FSK tone rate `Δf/C`** | At a fixed spacing, choose `Δf`, `Δf/2`, `Δf/3`, … tones/s by holding each tone for `C` whole cells. At 6.25 Hz spacing, 160 ms tones give 6.25 tones/s and 320 ms tones give 3.125 tones/s. These are rates during the flat interval. |
| **Grid origin `f₀` and position count `N`** | Use `N ≥ 2` centres `f₀ + nΔf` for `n = 0 … N−1`. At fixed spacing, `N` changes the total grid span and the number of distinct labels a slot can carry. Budget passband for offset, spread and filter transitions. |
| **Copies per symbol `L`** | More copies add tones and airtime at the same FSK rate. Size them for received power, loss duration, diversity and deadline. |

Choose spacing for the channel, then set the tone rate. A slower rate on the same grid collects more energy per tone at fixed power. Faster phase variation can favor shorter observation windows, even inside a held tone. The reciprocal cell duration aligns positions with rectangular FFT bins. Where the passband permits, the spacing presets allow a 512-sample transform at the corresponding decimated rate. [Lattice and sample rates](../_ref/algorithms-matrixModem/fsk-design-study.md#3-lattice) · [Tone length comparisons](../_ref/algorithms-matrixModem/fsk-reconciliation.md#choosing-tone-length-and-power-constraints)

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

With `L = 2`, the one-cell HF example takes **10.24 s** with hopping off or **12.8 s** with 0.4 s hops. The eight-cell narrowband example takes **655.36 s**. Each duration is for one word. Physical completion uses two further scored quiet blocks.

### Hop edges and spectrum

Retune during quiet. The 0.4 s HF hop uses **20 ms quiet · 20 ms raised-cosine amplitude ramp up · 320 ms flat · 20 ms ramp down · 20 ms quiet**. Longer reference hops use 60 ms quiet at each edge and the same 20 ms ramps. Target 26 dB out-of-band attenuation relative to mean in-band power with a specified filter, measurement bandwidth and averaging interval. [Hop and phase definitions](../_ref/algorithms-matrixModem/fsk-design-study.md#43-hop)

## Keys and addressing

Before coding, XOR the payload with AES-256-CTR and Serpent-256-CTR keystreams, preserving bit count. Use separate AES-256 purposes for symbol order, matrices, masks, placement, hops and phase. Address by epoch, ordinals and the operator-configured nominal shift rounded to the configured multiple of 10 Hz. Every hop and receiver correction uses that same nominal shift for the key address. [Key interface and unresolved wire details](../_ref/algorithms-matrixModem/fsk-reconciliation.md#integration-and-profile-selection)

## Receiver search

An **aperture** is the receiver's sample interval for one projection. The aligned reference plot uses one cell per aperture. A held tone can use both cell-length and longer apertures. For each timing hypothesis, both scoring branches reuse the complex frequency projections where their apertures match.

| What can happen to the transmitted marks | Receiver response |
| --- | --- |
| A row has one narrow mark near its predicted frequency. | Try one-bin per-tone evidence. Shift the prediction under the configured frequency-offset hypotheses. |
| Doppler spread blurs each mark across nearby columns. | Try weighted sums of bin energies at the configured spread widths. Add evidence along the candidate's track even when the phase changes between rows. |
| Several rows are faint and their complex projections share a consistent phase after correction. | Gather at the predicted frequencies. Undo the keyed phases and correct timing, offset and drift. Try adding complex values over windows of different lengths. |
| Multipath changes the phase from frequency to frequency. | Try shorter coherent windows and retain per-tone evidence. A deep fade can leave little energy for either branch. |

In the annotated format drawing, slots 23–26 have keyed offsets **90°, 180°, 90°, 90°**. Rotate their captured projections by the opposite angles. On the flat test path they then point in the same direction. A four-tone window sums them before squaring the magnitude. The per-tone score uses each tone's energy first. The receiver scores both branches on the same block, including when spread is plausible, and applies their separate calibrated cutoffs.

```mermaid
flowchart TD
    block["Next block · active or quiet"] --> bins["Project the configured sample apertures<br/>Keep complex frequency bins"]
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

**Input and search coverage.** Use fixed gain and a linear guarded passband with radio blanking and noise reduction off. Translate and filter 48 kHz real audio to 3,200 complex samples/s. Allow wider qualified capture for offsets, spread and transitions, or filtered 400 samples/s at `j = 3`. Estimate component noise scale `σ` from the lower quartile of complex power under circular Gaussian noise. Round I/Q at `0.45σ` and erase a sample if either component code is nonfinite or outside −7…+7.

Search every word and every applicable configured timing, frequency-offset, drift and spread hypothesis on the selected sideband, including after a miss. The data search runs without pilot lock or a visible trace. Helper may independently narrow it. Fault searches require explicit selection and preserve ordinary sensitivity, false-word performance and capacity when off.

**Projections.** Match rectangular apertures to the tone, including intermediate frequencies for held tones and the configured phase ramp. The timing step is one eighth of the phase interval (one tone here). For coherent timing use `1/(8 × band span)` where finer. For a coherent window of duration `U`, use frequency step `1/(2U)`. Correct signed-frequency phase, samples entering and leaving a shifted window, clock slip and intra-window drift, or qualify the mismatch. [Timing coverage and cost](../_ref/algorithms-matrixModem/fsk-timing-coverage.md)

| What the receiver combines | Rule |
| --- | --- |
| Per-tone energy | For each block try a single bin and Gaussian full-2σ spread widths 10/30/60/120/250/500 Hz. Sum weighted bin energies, using one spread hypothesis across the block. Normalize by time and frequency medians, using surrounding noise bins for small grids. Weight each hop by inverse noise and erase unusable hops. Combine its tones at a common offset before marginalizing that offset. Clip at 4–8 times the noise mean and quantize to 0…15. |
| Complex tone projections | For one candidate and one timing/frequency trajectory, let `zₜ` be its corrected complex projection for tone `t`. Within each window, add the projections first and then take the squared magnitude. At a given window length, add those energies across windows, including the actual exposure of a final partial window. The receiver also evaluates shorter within-tone windows where configured. |
| Window lengths | Without hopping the longest coherent span is the block. With hopping it is the active part of one hop, since a retune can introduce an unknown phase. Add energies across hops. On HF subdivide to the configured shortest window (target 1/64 block, limited by the hop). Below 9 kHz use cells within tones, per-tone energy, then two-tone windows doubling up to the block. |

**Why keep both branches?** Two corrected projections of `+1` and `−1` contribute zero to a long complex sum, yet each carries unit energy. Undoing the keyed phase leaves any phase difference imposed by the path. A shorter window can help if it separates opposing contributions. If the path removes the energy at all used positions, both branches lose it. [Static two-path example](../_ref/algorithms-matrixModem/fsk-lattice-validity.md#when-the-tones-survive-but-their-coherent-sum-vanishes) · [Measured coherent and per-tone decisions](algorithms-matrixModem/block-reception/README.md#coherent-branch-and-protected-per-tone-fallback)

## Block decision and completion

**Trailing quiet is the only end-of-message indicator.** After the last scheduled code block, the transmitter goes quiet. The receiver closes an open message after two consecutive full blocks score as absent. The Matrix FSK layer recovers bits from fixed-geometry code blocks and has no packet layer, packet-length header or in-band end marker. The local profile fixes DSP geometry and resource bounds. Data Pump’s received-content restrictions serve its goal of preventing automatic malware spread. Received data stays inert and cannot select commands, file paths or network endpoints. [Matrix design requirements](matrixModem.md) · [Security boundaries](../docs/security.md)

The reference standardizes the word scores **within each hypothesis** before comparing maxima. Give each branch half the block's false-admission budget and calibrate a separate cutoff for its maximum over the entire configured search. Use deterministic ties and strict exceedance. Recalibrate changes to conditioning, searched hypotheses, truncated apertures or the decision rule. The provisional ten-bit target is `10⁻⁴` false admissions per quiet block. In the tested HF fixture one of 30,000 fresh quiet blocks was admitted. Its one-sided 95% upper bound, `1.58 × 10⁻⁴`, still exceeds the target. [Quiet-block measurements](algorithms-matrixModem/block-reception/README.md#one-false-admission-per-ten-thousand-quiet-blocks)

| First matching condition | Block result | Effect on an open message |
| --- | --- | --- |
| Input unusable or either branch unavailable | **Unscored** | Break the consecutive-absence count. |
| Per-tone maximum exceeds its cutoff | **Per-tone winner** | Accept word and clear the absence count. |
| Coherent maximum exceeds its cutoff | **Coherent winner** | Accept word and clear the absence count. |
| Both branches scored and neither passed | **Scored absence** | Count one. Close on the second consecutive scored absence. |

For example, **word → absence → unscored → absence → word** stays open. Retain the interior gap as erasures. **Word → absence → absence** closes on the second absence. Two fully extinguished transmitted blocks can look exactly like physical quiet and cause premature closure. Continue advancing the public ordinal across closure. The next accepted word opens a new message. Payload, idle slots inside a hop, EOF and resource limits cannot close a message. [Outage and missing-input evidence](../_ref/algorithms-matrixModem/fsk-reconciliation.md#receiver-evidence)

## Processing limits

Share `W = 2H` native software workers across stages, where `H` is effective logical CPU capacity after affinity and quota. Honor explicit limits. Reuse schedules, projections and gathers within admitted workspace. Target four-bit input, evidence and complex-bin components. Size accumulators and squared magnitudes for the maximum block.

**Tone gathers and cell transforms scale separately.** At fixed spacing and airtime, longer tones with fewer copies leave fewer tones to gather per candidate. The number of cell apertures stays the same if the receiver still projects every cell. At fixed copy count, longer tones give the receiver more time per block and add cell apertures. Measure both stages and the full timing, frequency and drift search when qualifying a slower profile. [Sub-9 kHz tone-rate study](../_ref/algorithms-matrixModem/Fable-5.2/sub9khz-fsk-rate-and-spacing.md#5-tone-rate)

### What the CPU and GPU can take

A **transform portion** is a batch of ready sample apertures at one timing alignment, such as several one-cell rows. FFT routes compute a regular grid of bins. A matrix-product DFT can compute just the requested frequencies. The output is a tile of complex bins shared by hypotheses with compatible apertures. A **search portion** is a range of candidate words at a ready alignment or evidence table. Those words reuse the same projections. Candidate tiling bounds the live tables and leaves more workspace for incoming blocks.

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

Choose the fastest qualified **complete** search on active, quiet and unsuccessful blocks. Preserve all configured hypotheses across portions. Count preparation, transfers, live workspace and ordered decisions through closure. Any reduced-work route requires explicit identification, recalibrated decisions, and demonstrated sensitivity and deadline margin. [Receiver qualification requirements](algorithms-matrixModem/block-reception/README.md#receiver-qualification-requirements)
