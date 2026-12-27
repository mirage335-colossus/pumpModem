# Matrix Modem FSK: interruptions, interleaving and message-wide recovery

Research dossier · 26 December 2026 · source revision `5df7a7769134c72ddafe8c078f989a33f804abba` · research and design analysis, not a modem change or qualification

The requested goal is **protection throughout the entire transmission**, including a long blockage anywhere, repeated fading, and loss of the beginning or end. This dossier treats any weakness confined to an unprotected part of the message as a design problem. It does not equate that goal with an impossible promise to recover a completely absent transmission: every guarantee must state the surviving observations, noise, synchronization, resources and error probability it requires.

The field concern is credible. A quiet allocated frequency does not keep a path open. Terrain, buildings, foliage, antenna orientation, polarization, satellite motion and the ionosphere can alter or interrupt the desired signal; the sizes and times depend on geometry and frequency. The existing grouping protects local words across only a limited span, and the satellite evidence includes transmissions sent without that grouping. There are also acquisition and processing failures that spreading alone cannot cure. See the [propagation review](01-propagation.md) and [source and experiment audit](03-current-implementation.md).

## Guide to the dossier

| Research note | Main question |
|---|---|
| [Natural propagation and channel models](01-propagation.md) | What can interrupt a signal, from everyday losses to severe and changing situations, and what measurements actually support |
| [Fundamentals and margin](02-fundamentals.md) | What loss in dB means, what arbitrary erasure guarantees require, and why energy is not the same as decodable information |
| [Current Matrix FSK and satellite evidence](03-current-implementation.md) | How words, tones, scheduling and reception work at the pinned source revision, and what the available experiments show |
| [Candidate architectures and validation](04-architecture-and-validation.md) | Ways to distribute and code information over a complete message, their tradeoffs, and how to falsify weak designs |
| [FSK reception during partial interruptions](05-fsk-partial-symbol-reception.md) | Fades inside long tones, combining and acquisition, and the cost of preserving useful weak observations |
| [Measured time scales and message geometry](06-measured-timescales.md) | Scoped fade-depth and duration evidence, comparisons with the actual satellite tone and word durations, and a worked statistical model |

This is a new synthesis, not a replacement for the extensive [earlier Fable-5.2 research](../Fable-5.2/README.md), its [theoretical calculations](../Fable-5.2/calc/README.md), and its [RS-44 fade record](../Fable-5.2/measurements/rs44-20261226-fade-record/README.md). Those are retained research with their own source and geometry limits. This dossier cites and qualifies particular earlier findings where useful; it does not silently upgrade model results into field qualification.

## The target and what it entails

For a transmission with equal nominal power over time, losing exactly half its transmitted time removes half its nominal signal energy, a loss of `10 log10(2) = 3.0103 dB`. At exactly 3.0000 dB the corresponding idealized fraction lost is approximately 49.88%, not exactly one half. More generally, if `M` is a power or energy margin in dB, the energy accounting benchmark is retained fraction `10^(−M/10)` and lost fraction `1 − 10^(−M/10)`.

That conversion is a **benchmark**, not a universal theorem that this much interruption is decodable. It depends on what margin was measured against, how energy and noise are distributed, the information conveyed by the surviving observations, and whether the receiver can find and correctly interpret them. The margin may be spent by waveform overhead, a noisier survivor, decoder inefficiency, extra search hypotheses, clock/Doppler uncertainty or false acceptance controls. In a strict adversarial interpretation, two different messages may produce indistinguishable surviving observations even with ample total signal energy. Interleaving redistributes observations; coding, redundancy, and a suitable decoder make recovery possible. Conditions where an energy-summing model has useful near-dB-for-dB behavior are discussed in the detailed notes, together with cases that break it.

The strongest practical target should distinguish:

1. **Location:** a loss at every possible position, including prefixes, suffixes, and splits between blocks.
2. **Shape:** one outage, multiple outages, periodic or drifting fades, partial attenuation, and interruption within a tone.
3. **Budget:** equal-time erasures, observed energy, or another clearly defined impairment; these are different constraints.
4. **Knowledge:** whether missing positions, timing, frequency, message layout and channel state are known, estimated, or blind.
5. **Outcome:** exact recovery in a deterministic noiseless abstraction versus a measured probability of correct complete delivery in noise, including acquisition and false acceptance.
6. **Cost:** airtime, peak memory, latency, complete receiver throughput and compute limits. A loss of all informative observations cannot carry an arbitrary message, and no finite fixed transmission can guarantee success against unbounded noise or arbitrarily long blockage.

A practical user-facing margin can target an outage fraction, but it must describe its calibration, confidence and actual scope rather than imply that a requested dB setting guarantees reception under every channel. When the design needs more redundancy or a longer transmission to protect the chosen interruption envelope, that cost must be visible. Conversely, uncertainty is not a reason to retain a narrowly striped layout without examining stronger whole-message designs.

## Findings that shape the work

- **Spreading across all of the message is a serious candidate, not a complete answer.** It can stop one long fade from removing all observations of a locally protected word, but an adverse repeated pattern can still preferentially remove its distinguishing observations. Word-spanning coding, soft decoding and appropriate tone granularity can address different parts of the problem. Compare all options on the whole receiver and do not assume any one is optimal.
- **The detector matters.** A sum of the true tone energies in an idealized model can have a distribution determined by total received signal energy. A message decision also compares competing codewords, which can share some tone positions, and is affected by synchronization, clipping, normalization and correlated channel conditions. Equal total energy alone does not prove equal complete-message error probability for arbitrary loss patterns. The earlier research contains useful scoped calculations; neither those calculations nor the present analysis qualify the production receiver.
- **There are different possible meanings of a 50% guarantee.** A code may recover any allowed set of known erased symbols under a noiseless mathematical model, while a physical receiver must still discover its timing, estimate which observations are useful and decode noisy surviving data. Symbol, bit, tone, and elapsed-time erasures are not interchangeable. Worst-case bounds depend on the symbol alphabet and code, not just on the nominal fraction retained.
- **A complete design must protect discovery and completion too.** A message-spanning code does not help if a sole indispensable header, calendar, pilot, or end marker disappears and the receiver has no bounded alternative means to infer it. Late entry, an interruption before discovery, and resumption after a long fade require explicit tests.
- **Recorded observations are not channel universals.** The earlier satellite captures and derived fade records are valuable case studies, but have unknown clear-path reference levels, finite coverage, receiver-specific effects and/or offline recovery. They neither prove a general failure probability nor show that every observed failure was caused by the same mechanism.
- **Computation is an end-to-end concern.** The best design should preserve the receiver's ability to search and process a challenging continuous stream under its actual CPU/GPU and memory limits. Compare throughput and backlog on full acquisition, scoring, decoding, tracking, retained state and completion; the cheapest isolated permutation or strongest abstract code is not automatically the fastest complete receiver.

## Evidence and next decisions

The notes distinguish external literature and measured settings from deductions, source inspection, proposed designs and untested ideas. Literature references are given beside the claims they support, including important applicability limits; a citation to an abstract is not a claim that the full study was replicated. No new modem simulation, field test or runtime benchmark is claimed here. The dossier records candidate requirements and a validation plan, not an adopted wire protocol.

Before choosing an implementation, establish the actual operating frequencies and hardware, expected message lengths and available latency, what reference threshold defines the requested margin, and whether added airtime or transmission redundancy is acceptable. Those choices change the attainable guarantee and the appropriate code. Research and bounded experiments can proceed across plausible alternatives without treating any current candidate as the final or best possible design.
