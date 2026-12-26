# Fielded practice: what deployed systems do about interruption, what it cost and how well it worked

26 December 2026 · topic note of the interleaving research pass · synthesis of evidence reviews, with no new web research · research only: no modem code, interface or planner value is changed

Built from the [fielded-systems review][fs] (FS) in full with its [script output][fs-out]; sections 6.5, 7.1 and 7.2 of the [interleaver-constructions review][ic] (IC); and the [calculations][calc] (CALC). Section 14 takes one statement from section 8 of the repository review (RC). The question and the modem facts are in the [research brief][brief], as corrected by the [synthesis brief][synth].

The user's target is that "the operator should be able to choose a margin in decibels" and that, with 3 dB, "losing any half of the message should still be enough for reception". This note asks which fielded and standardised systems are precedents for that target, which are not, and why.

**No system read in this pass does what the target describes.** None sends a one-way message without framing, found blind by the receiver, that survives any loss up to a margin the operator chose `[review inference]` ([FS §1.4][fs-14]). Every system reviewed has framing, a known epoch or a synchronisation pattern. Those that survive a long loss do it in one of three ways: an interleaver several times longer than the loss, one low-rate code word that covers the whole transmission, or complete short messages repeated at separate times.

**In a coded system, margin does not buy tolerated loss beyond one minus the code rate.** FT8 with 8.8 dB in hand decoded, in its authors' simulation, only while no more than the first 36 to 40 % of the transmission was missing; 8.8 dB of energy alone would cover 87 %. JT65 documents the largest loss inside one code word. Its designer reports decoding from 10 to 15 s of a 46.8 s transmission, a loss of 68 to 79 % against a limit of 81 %, and states that its interleaver adds nothing to that.

**DVB-SH, which the review calls the one broadcast system designed around blockage of several seconds, worked only while its span was several times the loss, and its figures are simulations on a model channel, not field trials.** It needed a span of about 10 s and 64 times the receiver memory to raise fulfilment of its quality criterion from 0.0 % to 80.4 % in a tree-shadowed model at 50 km/h. At walking speed, where a blockage of the model outlasts the span, every configuration stayed below the 90 % target. In the same simulations a long physical-layer interleaver with soft decisions beat a packet erasure code of the same span: 100 % against 13 % in one pair of configurations at equal total code rate, and 95.5 to 100 % against 6.8 to 64.7 % over the three tree-shadowed cases at 50 km/h `[standard, simulated]` ([FS §1.4][fs-14], [§2.4][fs-24]). Sirius and XM are a different case. XM's patent describes a design that tolerates a continuous blockage of about 4 s, with symbols dispersed over 4.32 s and the coded bits divided between two satellites. Sirius sends the same content from a second satellite 4 s later, which covers a loss of both of at most 4 s. In both, the loss covered is about as long as the offset or the dispersal, not a fraction of it. These are design values, not simulations or measurements `[documentation]`, second-hand for Sirius ([FS §2.6][fs-26]; section 15, row 1).

The longest fielded stream interleaver found is about 30 s. Most of the one-way systems reviewed do not protect a transmission against a long interruption at all: they repeat complete short bursts and cannot know whether one arrived. The only fielded signal in the review for which "any half for 3 dB" is asserted is the six-minute symbol of WWVB, the United States time signal on 60 kHz. That is the review's inference, for a signal of seven bits whose epoch the receiver knows, and the calculations make it depend on how the receiver integrates. No source read shows whether any of this transfers to a signal whose single tones are below the noise.

## 1. How to read the figures

- **Labels** are the reviews' own and cover the figures before them in a sentence, bullet or table cell. `[standard]` is a published specification. `[standard, simulated]` is a simulation reported inside a standard, and `[standard, modelled]` a parameter of the channel model it used. `[documentation]` is a designer's or operator's own description. `[simulated]` is an author's simulation. `[operator report]` is one operator's account. `[derived]` is a review's or a calculation's arithmetic from stated inputs. `[bound]` is a limit that cannot be exceeded. `[review inference]` is a reading by the reviewer that can be wrong. *Derived here* marks arithmetic done in this note, with the sum shown. *Inference of this note* marks a reading added here.
- **How a source was read** is kept beside the label where it weakens the figure. *Second-hand*: read through another document, often an encyclopedia article. *Search-result summary only*: the document itself was not opened. *Machine extract*: a summarising tool returned the passages. *Recalled, not verified*: the reviewer's memory, with no source opened. The state of every source is in [FS §12][fs-12].
- **Citations** give the abbreviation and section, for example ([FS §2.4][fs-24]). "FS script C" is a section of the review's [script output][fs-out]. External sources are linked once, with the address the review gives.
- **Simulated on a model channel, against a field trial.** A field trial measures the real system on real paths. A simulation on a model channel runs a computer model of the system over a mathematical model of the path. It shows how the design behaves on that model. It says nothing about how often real paths resemble the model. Every DVB-SH performance figure in this note is of the second kind. No field-trial result under long interruption was obtained for any system ([FS §13][fs-13]).
- **"Not documented" and "not obtained"** mean that the sources read did not give the figure. They do not mean that it does not exist.

| Term | Meaning in this note |
|---|---|
| Code word | One unit of an error-correcting code. Its symbols are decoded together |
| Interleaver | A fixed reordering of coded symbols before transmission, so that a loss which is contiguous in time is scattered over the code word once the receiver undoes it. A block interleaver reorders inside one block. A convolutional interleaver is a set of delay lines of different lengths that runs continuously |
| Span | The time between the earliest and the latest transmitted symbol of one code word. A contiguous loss longer than the span removes whole code words whatever the code |
| Code rate `R` | Information symbols divided by transmitted symbols: `k/n` for a code written `(n,k)` |
| Cap | One minus the code rate. No code can rebuild more than a share `1 − R` of its symbols `[bound]`. A code that reaches the cap is called maximum-distance-separable. A Reed-Solomon code is one: it reaches the cap when the receiver knows which symbols are missing and the rest are free of errors. Other codes do not reach it, and noise on the surviving symbols lowers it for every code ([FS §1.1][fs-11]; FS script B) |
| Erasure, erasure code | A symbol or packet the receiver knows it did not get; a code used to rebuild missing ones from those that arrived |
| Margin | Signal level above the level at which the system just works, in decibels |
| Threshold | In the amateur-mode tables, the signal-to-noise ratio (SNR) in 2,500 Hz at which half the transmissions decode on a steady channel |
| C/N | Carrier-to-noise ratio, the measure of signal level in the DVB-SH documents |
| Fulfilment | The DVB-SH quality criterion: the share of 20 s windows that contain at most one errored second. The target is 90 % ([FS §2.4][fs-24]) |
| Energy rule | The result of the calculations for a detector that adds the tone energies of one word: only the total energy that arrived matters, so a margin of `M` dB covers any loss that leaves `10^(−M/10)` of the energy. It holds on six conditions, one of which is that the surviving tones still tell the words apart ([CALC §1.1][calc-11], [§1.2][calc-12]) |
| Return channel | Any path by which the receiver can ask for a repeat |

**Decibels and lost share.** Losing a share `f` of a transmission removes `10·log10(1/(1 − f))` dB of its energy `[derived]` (FS script A; [CALC §1.1][calc-11]). A third is 1.76 dB, a half 3.01 dB, three quarters 6.02 dB, nine tenths 10 dB and 95 % 13.01 dB. This is an account of energy. The review's script adds that noncoherent combining of many weak pieces loses more than the energy account says (FS script A). The calculations size that loss for a detector that adds tone energies: the same information spread over 1,280 tones needs 5.3 dB more energy than over 64. They add that interleaving does not change the number of tones and so does not incur it `[derived]` ([CALC §1.3][calc-13]). Whether a receiver survives the loss with that margin is the subject of section 13.

**Moderate, severe and worst** grade a loss by what it removes from one code word or one transmission. They follow the grading by lost share of [note 60][n60] in this directory and are not probabilities.

| Grade | Meaning |
|---|---|
| Moderate | Less than half is lost: under 3 dB of energy |
| Severe | Between half and 95 % is lost: 3 to 13 dB of energy |
| Worst | More than 95 % is lost, or the loss is longer than the span, so that whole code words or whole transmissions are removed |

**Modulation names** are given as the sources give them and are not needed to follow the argument. FSK is frequency-shift keying, one tone at a time, and GFSK its smoothed form. PSK is phase-shift keying: BPSK with two phases, QPSK with four, 8-PSK with eight. QAM and APSK combine amplitude and phase. OFDM (orthogonal frequency-division multiplexing) sends many carriers at once; TDM (time-division multiplexing) here means a single carrier.

## 2. Satellite broadcast to mobiles

**The broadcast systems built for blockage cover losses of about one second with a span of about ten, at a large cost in receiver memory, and hand anything longer to terrestrial repeaters.** By the grades of section 1, DVB-SH is built for losses that are moderate against its span. Sirius and XM cover a loss nearly as long as their offset of 4 s, and do it by sending the content from two satellites.

### 2.1 DVB-SH: purpose, span, code and what the receiver must know

DVB-SH (Digital Video Broadcasting, satellite services to handheld devices) is a hybrid satellite and terrestrial broadcast standard for S-band near 2.2 GHz, first published by the European standards body ETSI in March 2008 `[standard]` ([FS §2.1][fs-21]; [EN 302 583][src-en302583]). Its implementation guidelines are [TS 102 584][src-ts102584], read in the edition of 2008.

- **Loss it was built for.** The waveform standard names short-term fading and medium-term shadowing and blockage `[standard]`. Two engineers of companies that took part wrote in 2007 that the typical problem is long interruption of the line of sight by buildings and bridges, and that the larger receiver class handles long interruptions of around ten seconds at the physical layer by means of a large memory `[documentation]` ([FS §2.2][fs-22]; [Kelley and Rigal 2007][src-kelley]). Ten seconds is the span of the interleaver. Section 2.4 shows what loss that span covered.
- **Code.** The turbo code of the 3GPP2 mobile standards, with an input block of 12,282 bits and rates 1/5, 2/9, 1/4, 2/7, 1/3, 2/5, 1/2 and 2/3 `[standard]` ([FS §2.1][fs-21]).
- **Interleaver.** A bit-wise block interleaver inside each code word, then a convolutional time interleaver with exactly 48 branches, each a queue of 126-bit units. A code word is thus cut into up to 48 pieces sent at different delays `[standard]` ([FS §2.1][fs-21]; [IC §7.1][ic-71]).

| Profile | Receiver class | Span | Receiver memory |
|---|---|---|---|
| Short uniform | Class 1 | 100 ms to 240 ms | 6,528 units of 126 bits, about 4 Mbit (million bits) |
| Long uniform | Class 2 | 6.4 s to 15.6 s | 417,792 units, 256 Mbit |
| Long uniform-late | Class 2 | 12.8 s to 31.2 s | The same |

Spans depend on modulation and guard interval. The two ends of each range are 5 MHz channels with 16QAM and a guard of 1/32, and with QPSK and a guard of 1/4 `[standard]` ([FS §2.2][fs-22]). The annex simulates 211 ms, 11 s uniform, and 10 s with a late part of 215 ms.

- **Memory.** Class 2 holds 52.6 Mbit of code bits in 256 Mbit, which is 4.86 stored bits per code bit, and is 64 times Class 1 `[derived]` ([FS §2.2][fs-22]). That ratio implies soft values of four to five bits; the passages read do not state the width `[derived]` ([IC §7.1][ic-71]). Class 1 is half of one frame and Class 2 the capacity of 32 frames `[standard]`. Both already assume the convolutional form, which the guidelines say typically halves the memory of a block interleaver of the same span. Class 1 was sized to reuse the memory of the link-layer decoder of DVB-H, the older broadcast standard for handhelds `[standard]` ([FS §2.2][fs-22]).
- **What the receiver must know.** The signal is a continuous stream with framing, pilots and a signalling channel that carries the interleaver profile ([FS §2.5][fs-25]). The branch delays are signalled. A receiver must discard branches beyond its memory and check that the code rate of what remains is still below 1 `[standard]` ([IC §7.1][ic-71]). How a receiver synchronises its de-interleaver was left to a later release of the guidelines ([IC §7.2][ic-72]).
- **Late entry.** In the uniform-late profile, part of each code word is sent with almost no delay. A receiver that has just tuned in, or has just come out of a blockage, can then decode from that late part alone in good conditions without waiting a full span `[standard]` ([FS §2.2][fs-22]; [IC §7.2][ic-72]). In one simulated example half of the interleaver paths lie within 200 ms of a 10 s span. The 2007 overview describes the trade as slightly lower protection for a tune-in time of about 1 s `[documentation]`. Section 2.2 gives figures for that price.

### 2.2 DVB-SH: what losing part of a code word costs

**The standard's own planning table charges a rate-1/3 code 5.3 dB for losing half of each code word, where the energy lost is 3.0 dB.** The table gives the ideal performance of the rate-1/3 turbo code (QPSK, word error rate 10⁻³) when part of each code word is erased before the de-interleaver `[standard]`. It is a planning value, not a measurement ([IC §6.5][ic-65]).

| Share of each code word erased | Extra C/N needed | Energy removed | Excess over the energy removed |
|---:|---:|---:|---:|
| 25 % | 2.3 dB | 1.25 dB | 1.05 dB |
| 33.3 % | 2.7 dB | 1.76 dB | 0.94 dB |
| 50 % | 5.3 dB | 3.01 dB | 2.29 dB |

The last two columns are `[derived]` (IC script J). The excess is the price of running the code at a higher effective rate.

Three further statements of the guidelines bear on the same point `[standard]` ([IC §6.5][ic-65], [§7.2][ic-72]):

- Decoding from the late part alone, when half of the 48 branches are in it, costs 5.3 dB: the effective rate is 2/3 instead of 1/3.
- A receiver may attempt decoding as soon as the share of a code word it holds brings the effective rate below 1. The example is 40 % received at rate 1/3, an effective rate of 5/6. That is 60 % lost against a cap of 66.7 %.
- The guidelines describe interleaving as averaging the received C/N over time. They warn that with a margin below about 4 dB a long interleaver, 10 s in their example, may make reception worse, because it spreads short errors over a long span. With a margin above about 7 dB it can improve reception strongly.

### 2.3 DVB-SH: the code above the physical layer

For Class 1 receivers the long protection sits above the physical layer, in MPE-IFEC (multi-protocol encapsulation, inter-burst forward error correction) ([FS §2.3][fs-23]). It is an erasure code over packets, and this note calls it the packet code.

- **Loss it was built for.** Outages of several seconds from blockage, which the guidelines say may be quite frequent without terrestrial repeaters, and which exceed the several hundred milliseconds covered by the older code inside one burst `[standard]`.
- **Code and span.** A Reed-Solomon (255,191) code applied by a sliding scheme. Each burst is split over `B` parallel encoding matrices and its parity is spread over `S` later bursts, so the span is `B + S` bursts. The examples use one burst per second. The recommended Class 1 setting is `B + S = 25`, about 25 s, with a link-layer rate of 1/2 (OFDM) or 2/3 (TDM) `[standard]`. The guidelines say that table will be amended.
- **How far a longer span helps.** In the tree-shadowed model at 50 km/h the useful duration levels off at about 25 to 30 s `[standard, simulated]`.
- **Memory.** For a 250 kbit/s stream, 5 Mbit (suburban model, `B + S = 10`, rate 0.66) to 13 Mbit (tree-shadowed model, 16QAM, `B + S = 25`, rate 0.40) `[standard]`.
- **Raw loss it faces.** Before this code, 20 to 30 % of bursts are in error in the worst tree-shadowed cases and 8 % in the suburban model `[standard, simulated]`.
- **What the receiver must know.** Burst framing and a check on every burst, so that a failed burst can be declared an erasure. A burst that fails is discarded whole, good symbols included `[review inference]` ([FS §6.1][fs-61], [§10][fs-10]).

The review does not say how link-layer rates of 0.40 to 0.67 are obtained from a (255,191) code, whose own rate is 0.75 (section 15, row 17).

### 2.4 DVB-SH: the model channel and the simulated results

**Every DVB-SH performance figure is a simulation on one model channel: a three-state model with parameters for S-band at 40° elevation.** The guidelines call its values a starting point for comparing waveforms, not universal `[standard]` ([FS §2.4][fs-24]).

The states of the model. The dwell times were worked out by the review, on the assumption that the state is redrawn every frame length with the tabulated probability of staying:

| Environment | State | Share of time | Mean level | Mean dwell | At 50 km/h | At 3 km/h |
|---|---|---:|---:|---:|---:|---:|
| Intermediate tree shadow | Line of sight | 0.39 | −0.4 dB | 22.4 m | 1.6 s | 27 s |
| | Shadowing | 0.36 | −8.2 dB | 23.1 m | 1.7 s | 28 s |
| | Deep shadow | 0.25 | −17.0 dB | 16.4 m | 1.2 s | 20 s |
| Suburban | Line of sight | 0.45 | −1.0 dB | 28.5 m | 2.1 s | 34 s |
| | Shadowing | 0.45 | −3.7 dB | 18.5 m | 1.3 s | 22 s |
| | Deep shadow | 0.09 | −15.0 dB | 10.6 m | 0.8 s | 13 s |

Shares and levels are `[standard, modelled]`. Dwell times are `[derived]` (FS script D). They are means of a geometric distribution: the model gives no measured distribution of durations. Its statistics do not change during a transmission, as a real path's may (inference of this note).

A 10 s span is 8.5 times the mean deep-shadow dwell in tree shadow and 13 times in the suburb at 50 km/h. At 3 km/h it is 0.5 and 0.8 times `[derived]`. In 10 s a pedestrian covers 8.3 m, about one state of the model, and a vehicle 139 m. By the grades of section 1 the vehicle's losses are moderate against the span, about a tenth of it, and the pedestrian's are worst, longer than it.

**At the same C/N of 10 dB** `[standard, simulated]` (TDM waveform, ideal channel estimation; the source table does not state the code rate of each scheme):

| Case | Short interleaver | Non-uniform long | Uniform long | Short + packet code |
|---|---:|---:|---:|---:|
| Suburban, 3 km/h | 45.6 % | 88.5 % | 89.3 % | 87.6 % |
| Tree shadow, 50 km/h | 0.0 % | 25.2 % | 80.4 % | 19.5 % |

**Reference cases, about 10 s of total span in every row** `[standard, simulated]`. Rates are the physical-layer rate times the link-layer rate for the split scheme, against the physical-layer rate of the long interleavers:

| Scenario | Waveform and rates | Short + packet code | Uniform long | Uniform-late |
|---|---|---:|---:|---:|
| Suburban, 50 km/h | OFDM QPSK, 1/2 × 2/3 against 1/3 | 89.7 % | 100 % | 100 % |
| Tree shadow, 50 km/h | OFDM QPSK, 1/2 × 2/3 against 1/3 | 13.3 % | 100 % | 99 % |
| Tree shadow, 50 km/h | OFDM 16QAM, 1/4 × 2/3 against 1/5 | 6.8 % | 95.5 % | 86.0 % |
| Tree shadow, 50 km/h | TDM QPSK, 1/2 × 2/3 against 1/3 | 64.7 % | 100 % | 100 % |
| Suburban, 3 km/h, handheld | OFDM QPSK 1/3 | not given | 84 % | 75 % |
| Suburban, 3 km/h, handheld | TDM QPSK, 1/2 × 2/3 against 1/3 | 62.1 % | 88.0 % | 86.9 % |

The guidelines' own conclusions `[standard, simulated]` ([FS §2.4][fs-24]):

- A packet code spanning 10 s gives insufficient protection in the tree-shadowed model. Class 1 probably needs more than 10 s.
- At equal constraints, long physical-layer interleaving does better than short interleaving plus a packet code.
- With the long uniform profile, 90 % fulfilment needs a C/N below 5 dB (OFDM) and below 4 dB (TDM) in the suburban model at 50 km/h, and 9 dB and 8 dB in the tree-shadowed model at 50 km/h.
- In the suburban model at 3 km/h the required C/N rises from reference values of 5.1 dB (OFDM) and 6.2 dB (TDM). The sentence names 8 dB and 9 dB and can be read as a rise to those values or by them. On the first reading a pedestrian needs about 4 dB more than a vehicle in the same environment, on the second 9 to 11 dB more `[derived]`. The review finds that the 89.3 % at 10 dB in the first table fits the second reading better.
- For handheld reception at 3 km/h every configuration is below the 90 % target. The guidelines name longer interleavers or more margin as the remedies. The long profiles reach 75 to 89.3 % in the two tables above.
- The uniform-late profile costs up to 4 dB against the uniform profile at the 90 % point in the suburban model at 50 km/h. Other clauses give smaller figures (section 15, rows 2 and 15).
- Adding the packet code on top of a long physical interleaver is discouraged, without being forbidden.

Two cautions for a reader of these tables (inference of this note). First, every pedestrian result is for the suburban model, where deep shadow takes 9 % of the time. The review reports no pedestrian result for tree shadow, where it takes 25 %. The long profiles miss the target at 3 km/h by 0.7 to 15 points; that is not a collapse. Second, the 80.4 % at 10 dB for the long uniform profile in tree shadow at 50 km/h sits beside a stated requirement of 8 dB for 90 % and a reference case of 100 % for the same waveform. The review gives the C/N for the first table and the code rate for the second, not both, so the three cannot be reconciled from it (section 15, row 14).

### 2.5 DVB-SH: limits of the precedent

- **Frequency and geometry.** S-band at 2.2 GHz, 40° elevation, a geostationary-class satellite, a model fitted to vehicle measurements. Nothing here is a statement about 145 MHz, 435 MHz or a low-orbit pass ([FS §2.5][fs-25]).
- **It did not rely on interleaving for long blockage.** Urban and indoor coverage was to come from terrestrial repeaters `[documentation]`.
- **It is a framed stream** with pilots and a signalling channel.
- **No field-trial performance was found in this pass.** The standard had few deployments: one satellite in 2008, a second S-band payload that suffered an anomaly in 2009, and a statement by the DVB project in 2016 that it was a commercial failure `[documentation, second-hand]` ([Wikipedia, DVB-SH][src-wp-dvbsh]).

### 2.6 Sirius and XM satellite radio

**Both tolerate about 4 s of continuous blockage by design and cover anything longer with terrestrial repeaters.** They are S-band (2.3 GHz) audio broadcasts to vehicles, in service from 2001 ([FS §2.6][fs-26]).

| | Sirius | XM |
|---|---|---|
| Loss it was built for | Overpasses at road speed, about 4 s | A continuous blockage of about 4 s when both satellite channels are otherwise available |
| Span or offset | The second satellite carries the same content 4 s later | Symbols dispersed over 10 frames of 432 ms: 4.32 s `[derived]` |
| Code and rate | Reed-Solomon with an inner code; details not obtained | Convolutional, rate 1/3 with constraint length 7 (the memory of the code, in bits), punctured to 3/8 overall; the surviving bits are split between two satellites, 3/4 on each alone; a Reed-Solomon (255,223) outer code is given as an example |
| What the receiver must know | Not obtained | Frames of 432 ms |
| Receiver memory | Four seconds of one carrier, in 16 MB | Not given |
| Beyond the design loss | Terrestrial repeaters on the same frequency | About 800 repeater sites in the United States, 1,000 when the service began, 20 or more in a typical city |
| Label and source | `[documentation, second-hand]`: [Wikipedia][src-wp-sirius], in a section flagged there as needing citations | Waveform `[documentation]`: [Marko, US 6,229,824][src-marko], machine extract of the first part. Repeaters `[documentation, second-hand]`: [Wikipedia][src-wp-xm] |

The 4 s is a design value, not a measured distribution of outages. No published measured availability was obtained. These are vehicle systems with satellites at high elevation; Sirius used inclined elliptical orbits to get it. The Sirius article also states that a fade of 8 s is needed before audio is lost. That figure is unsourced and exceeds the 4 s offset (section 15, row 1).

## 3. HF data standards and automatic link establishment

**The longest interleaver in any HF (high-frequency, 3 to 30 MHz) data standard read or summarised here is under 11 s. MIL-STD-188-110B, the one data-modem standard whose performance requirements were read, sets no coded performance requirement for a fade as long as its interleaver; the requirements of STANAG 4285, 4415, 4539 and 5069 were not read.** These modems work under a return channel: a file-transfer link asks for repeats in a layer above the modem, which was not reviewed ([FS §3.4][fs-34]).

### 3.1 Spans, codes and what the receiver must know

MIL-STD-188-110B is a United States military standard for data modems, read in a draft of 9 March 2000 ([MIL-STD-188-110B][src-110b]). A STANAG is a NATO standardisation agreement. ALE is automatic link establishment, in [MIL-STD-188-141B][src-141b]. All rows are `[standard]` unless marked ([FS §3.1][fs-31], [§3.4][fs-34], [§3.5][fs-35]).

| Waveform | Span | Code and rate | What the receiver must know or find | Loss tolerated |
|---|---|---|---|---|
| 110B serial tone, 2,400 symbols/s of 8-PSK in 3 kHz | Block interleaver: none, 0.6 s or 4.8 s | Convolutional, constraint length 7, rate 1/2; 1/4 and 1/8 by repeating coded pairs at 300 and 150 bit/s | A synchronisation preamble of 0.6 s or 4.8 s, matched to the interleaver. Entry only at a block boundary | Not documented. Cap under 2.4 s of a 4.8 s block `[bound]`, not reached by a convolutional code |
| 110B at 75 bit/s; also the optional robust mode | 0.6 s or 4.8 s | Rate 1/2; each pair of coded bits selects one of four orthogonal sequences of 32 symbols. No known probe symbols, no repeat coding | One set of 32 symbols in every 45 (short) or 360 (long) uses a different mapping, at the block boundary. The receiver must use it to synchronise without a preamble and to find rate and mode | Not documented |
| 110B Appendix C, 3,200 to 9,600 bit/s | Six block lengths of 1 to 72 frames, stated as 0.12 s to 8.64 s; no zero setting | The same code punctured to 3/4, made a block code of the interleaver's length by tail-biting | Rate and interleaver are sent in the first preamble and again in a reinserted preamble. The receiver must also be able to deduce them from the data alone | Not documented. Cap 25 % of a block `[bound]` |
| STANAG 4285, 2,400 symbols/s `[documentation]` | Short and long; lengths not in any source opened | 1/2 down to 1/16 by repetition (machine extract) | An 80-symbol preamble reinserted every 256 symbols | Not obtained |
| Wideband HF (STANAG 5069, 110C and 110D) | 0.128 s, 0.51 s, 2.04 s and 8.16 s `[documentation, search-result summary only]` | Not opened | Not opened | Not obtained |
| ALE, 8-tone FSK at 125 tones/s | 0.13 s per word; 0.39 s for the three copies | Golay (24,12) on each half of a 24-bit word, the two bit-interleaved to 49 bits, the word sent three times; overall rate 0.16 | A two-way handshake. The receiver votes two of three, bit by bit, and keeps the count of unanimous votes as a quality measure | One copy of three, 131 ms, a third; or a burst of 6 bits, 16 ms, inside a word `[derived]` |

The reviewer understands Appendix C to be the waveform of STANAG 4539; the appendix text read does not say so. The review's script computes 8.61 s for the longest Appendix C setting from the frame length, against the stated 8.64 s (FS script E). The reviewer recalls a convolutional interleaver of 0.853 s and 10.24 s for STANAG 4285: **recalled, not verified**. STANAG 4415 is the 75 bit/s waveform with stricter requirements of its own for severely degraded channels; those requirements were not opened ([Signal Identification Wiki, STANAG 4285][src-sigid-4285] and [STANAG 4415][src-sigid-4415], machine extracts).

### 3.2 What the long interleaver is required to achieve

Minimum performance with the longest interleaver, on a simulator with two fading paths of equal mean power, signal and noise measured in 3 kHz `[standard]` ([FS §3.2][fs-32]):

| User rate | Delay between paths | Fading bandwidth | SNR for the stated error rate |
|---|---|---|---|
| 2,400 bit/s | One fixed path | None | 10 dB for 10⁻⁵ |
| 2,400 bit/s | 2 ms | 1 Hz | 18 dB for 10⁻⁵ |
| 2,400 bit/s | 2 ms | 5 Hz | 30 dB for 10⁻³ |
| 2,400 bit/s | 5 ms | 1 Hz | 30 dB for 10⁻⁵ |
| 1,200 bit/s | 2 ms | 1 Hz | 11 dB for 10⁻⁵ |
| 600 bit/s | 2 ms | 1 Hz | 7 dB for 10⁻⁵ |
| 300 bit/s | 5 ms | 5 Hz | 7 dB for 10⁻⁵ |
| 150 bit/s | 5 ms | 5 Hz | 5 dB for 10⁻⁵ |
| 75 bit/s | 5 ms | 5 Hz | 2 dB for 10⁻⁵ |

- For Appendix C with its longest interleaver the requirement on the two-path channel (2 ms, 1 Hz) is 15 dB at 3,200 bit/s against 9 dB on a steady channel, and 33 dB at 9,600 bit/s against 21 dB `[standard]`.
- The fading channel therefore costs 8 dB at 2,400 bit/s with the 4.8 s interleaver, and 6 to 12 dB in Appendix C with 8.64 s `[derived]`. The difference includes the second path as well as the fading, so it is not a measure of the interleaver alone (inference of this note).
- The span multiplied by the fading bandwidth is 4.8 at 1 Hz and 24 at 5 Hz. It is 0.48 on the 0.1 Hz channel used for link-establishment tests `[derived]` (FS script E).
- The slowest fading in either table is 0.5 Hz, and that row is the uncoded 4,800 bit/s mode. MIL-STD-188-110B therefore sets no coded performance requirement for fades as long as its interleaver ([FS §3.2][fs-32]). The requirements of STANAG 4285, 4415, 4539 and 5069 were not read ([FS §3.4][fs-34]). The linking requirement of the ALE standard is in section 3.4.

### 3.3 The designers' reasoning

Jorgenson and Moreland of the Communications Research Centre, Ottawa, describe the choices behind these waveforms `[documentation]` ([FS §3.3][fs-33]; [paper][src-jorgenson]):

- Typical mid-latitude sky-wave channels have delay spreads of 1 to 4 ms and Doppler spreads of 1 Hz or less. High-latitude measurements showed more than 10 ms and more than 50 Hz.
- A fade can cover the whole synchronisation preamble. One answer reinserts a preamble often, so that a receiver can acquire whenever the signal returns, and gives up data capacity for it (STANAG 4285). The other uses one long preamble, on the judgement that a channel able to carry 75 bit/s is very unlikely to fade for that long deeply enough to prevent detection (the 110 series).
- Convolutional codes do badly on bursts, so enough interleaving to break up fades is critical. A block interleaver needs no flush when packets fit a block, but a receiver can synchronise only at block boundaries. A convolutional interleaver allows synchronisation once per cycle and performs better for the same end-to-end delay, but must be flushed at the end of the transmission.
- Concatenated codes need two interleavers, which limits what the inner code can have within a delay budget.

### 3.4 Automatic link establishment: how well it is required to work

Required probability of linking against SNR in 3 kHz `[standard]` ([FS §3.5][fs-35]). The review rebuilt the row alignment from extracted text in which labels and values were misaligned:

| Probability of linking | Steady channel | Good channel (0.52 ms, 0.1 Hz) | Poor channel (2.2 ms, 1 Hz) |
|---|---:|---:|---:|
| At least 25 % | −2.5 dB | +0.5 dB | +1.0 dB |
| At least 50 % | −1.5 dB | +2.5 dB | +3.0 dB |
| At least 85 % | −0.5 dB | +5.5 dB | +6.0 dB |
| At least 95 % | 0.0 dB | +8.5 dB | +11.0 dB |

On the slowly fading good channel the requirement for 95 % is 8.5 dB above the steady one. The three copies of a word span 0.39 s, so on a 0.1 Hz channel they fade together `[review inference]`. A failed call is repeated.

## 4. Amateur weak-signal and keyboard modes

**In every slow weak-signal mode one code word covers the whole transmission, and none has a code across transmissions.** None has a return channel in the protocol. The operators' exchange, which repeats until acknowledged, supplies one ([FS §4.1][fs-41]).

### 4.1 Parameters

From the protocol chapter of the user guide of WSJT-X, the program that implements these modes `[documentation]` ([FS §4.1][fs-41]; [WSJT-X User Guide][src-wsjtx]). The cap is `[derived]` (FS script B). The sync share is the share of transmitted energy spent on the synchronisation pattern, which is spread through the transmission.

| Mode | Code `(n,k)`; rate | Cap | Modulation | Symbols (sync share) | Duration | Threshold | Interleaver, as documented |
|---|---|---:|---|---|---:|---:|---|
| JT65A | Reed-Solomon (63,12), 6-bit symbols; 0.19 | 81.0 % | 65-FSK, 2.69 baud | 126 (0.50) | 46.8 s | −25 dB | 7 × 9 symbol matrix |
| JT9A | Convolutional, constraint length 32, rate 1/2, (206,72); 0.35 | 65.0 % | 9-FSK, 1.736 baud | 85 (0.19) | 49.0 s | −26 dB | Not described in the chapter |
| JT4A | The same code | 65.0 % | 4-FSK, 4.375 baud | 206 (0.50) | 47.1 s | −23 dB | Order of coded bits scrambled |
| WSPR | The same kind, (162,50); 0.31 | 69.1 % | 4-FSK, 1.465 baud | 162 (0.50) | 110.6 s | −31 dB | 162 symbols interleaved against short error bursts |
| FT8 | Low-density parity-check (LDPC) (174,91); 0.52 | 47.7 % | 8-GFSK, 6.25 baud | 79 (0.27) | 12.6 s | −21 dB | None described |
| FT4 | LDPC (174,91); 0.52 | 47.7 % | 4-GFSK, 20.83 baud | 103 plus ramp symbols (0.15) | 5.04 s | −17.5 dB | None described |
| Q65-60A | Q-ary repeat-accumulate (63,13); 0.21 | 79.4 % | 65-FSK, 1.667 baud | 85 (0.26) | 51.0 s | −27.6 dB | None described |
| Q65-300A | The same | 79.4 % | 65-FSK, 0.289 baud | 85 (0.26) | 293.8 s | −33.8 dB | None described |
| FST4-60 | LDPC (240,101); 0.42 | 57.9 % | 4-GFSK, 3.09 baud | 160 (0.25) | 51.8 s | −28.1 dB | None described |
| FST4W-120 | LDPC (240,74); 0.31 | 69.2 % | 4-GFSK, 1.46 baud | 160 (0.25) | 109.3 s | −32.8 dB | None described |
| FST4W-1800 | LDPC (240,74); 0.31 | 69.2 % | 4-GFSK, 0.089 baud | 160 (0.25) | 1,792 s | −44.8 dB | None described |
| MSK144 | LDPC (128,90); 0.70 | 29.7 % | Offset QPSK, 2,000 baud | 144 bits (0.11) | 72 ms, repeated | Not in the table | None; the frame is repeated for the whole period |

What the receiver must find in each is the synchronisation pattern: a tone on 63 pseudo-randomly placed intervals of the 126 in JT65 (FS script C), three 7-symbol Costas arrays at the start, middle and end in FT8, one synchronisation bit on every symbol in WSPR ([FS §4.3][fs-43], [§4.4][fs-44]).

### 4.2 JT65

**JT65 documents the largest loss inside one code word of any system here: 68 to 79 % of a transmission, against a cap of 81 %.** From its designer's protocol paper `[documentation]` unless marked ([FS §4.2][fs-42]; [Taylor 2005][src-jt65]).

- **Loss documented.** A signal discernible for as little as 10 to 15 s of the 46.8 s can still give perfect copy. That is 21 to 32 % received and 68 to 79 % lost, equal to 4.9 to 6.7 dB of energy `[derived]`. By the grades of section 1 it is a severe loss. The paper states no signal level for it. The review reads it as holding when the signal is strong while present `[review inference]`.
- **Code.** 72 message bits become 63 six-bit Reed-Solomon symbols. In principle any 12 of them suffice when the receiver knows which are missing and those 12 are free of errors; twelve data symbols occupy about 8.9 s on average `[derived]` (FS script C).
- **The interleaver adds nothing.** Symbols are written by rows into a 7 × 9 matrix and read by columns. The designer writes that he had believed this would give more immunity to dropouts and that in fact it does not. It was kept for compatibility. For a code that corrects any pattern of erased symbols up to its limit, the order of the symbols in time does not matter `[review inference]`.
- **Averaging.** The synchronisation pattern lets the receiver add successive transmissions of the same message. On a steady channel, averaging should succeed after about 3 transmissions at −26 dB, 8 at −28 dB and as many as 20 at −29 dB `[simulated]`.
- **Synchronisation fails first.** It was found in 93 % of trials at −28 dB and in 19 % at −31 dB `[simulated]`.
- **Fading.** With Rayleigh fading the simulated curves move several decibels to the right `[simulated]`. No fade rate is stated.

### 4.3 FT8 and FT4

**FT8 gives the only published interruption test found for these modes, and it shows margin stopping at the cap.** From the protocol paper `[documentation]`, with results `[simulated]` ([FS §4.3][fs-43]; [Franke, Somerville and Taylor 2020][src-ft8]).

- **Structure.** 77 message bits and a 14-bit check, an LDPC (174,91) code, three bits per tone in order onto 58 data symbols. The paper describes no interleaver, and its description of the mapping leaves no room for one `[review inference]`.
- **Late start.** On a moderately disturbed mid-latitude channel (0.5 Hz spread, 1 ms delay) at an SNR of −10 dB, a transmission that begins more than 5 s after the start of the 15 s interval is not decoded when the decoder assumes nothing. When it assumes the receiving station's own call sign, starts up to 8 s late are likely to decode `[simulated]`.
- **In fractions** `[derived]` (FS script C). The nominal start is 0.5 s into the interval, so the first 4.5 to 5 s of 12.64 s is missing: 36 to 40 %, against a cap of 48 %. With the call sign assumed it is 59 to 63 %, against a cap of 64 to 66 %.
- **Margin.** −10 dB is 8.8 dB above the threshold of that channel. An energy margin of 8.8 dB would cover a loss of 87 %. The code rate stopped it at 36 to 40 %, a moderate loss by the grades of section 1.
- **Limits of the test.** The loss is at the start and removes the first Costas array. The paper notes that missing the middle array has little effect. A loss in the middle, or of scattered parts, was not reported.
- **Fading thresholds** `[simulated]`: −20.8 dB steady; −20.0 dB quiet mid-latitude (0.1 Hz, 0.5 ms); −18.8 dB moderate (0.5 Hz, 1 ms); −18.6 dB disturbed (1 Hz, 2 ms); −8.6 dB moderate high-latitude (10 Hz, 3 ms), where the spread exceeds the 6.25 Hz tone spacing. FT4, with wider spacing, loses less there: −12.2 dB against −17.5 dB.

### 4.4 WSPR, JT9 and JT4

WSPR (Weak Signal Propagation Reporter) sends 50 bits as 162 one-bit symbols over 110.6 s. The guide states that interleaving scrambles the order to minimise the effect of short bursts of errors from fading or interference `[documentation]`. No figure for a tolerable burst was found. The cap is 69 % `[derived]`; a sequential decoder of a code of this kind is not expected to approach it `[review inference]` ([FS §4.4][fs-44]). Published thresholds disagree (section 15, row 6). JT9 and JT4 use a code of the same kind with a cap of 65 % `[derived]`; the review gives no interruption figure for them.

### 4.5 Q65

**Q65 is the fielded signal closest to this modem's, and its answer to a lost period is to send the same message again** ([FS §4.5][fs-45]; [Q65 guide][src-q65]).

- **Path it was built for.** Doppler spread of more than a few hertz: troposcatter, rain scatter, ionospheric scatter, moonbounce. Periods of 15 to 300 s. Sub-modes multiply the tone spacing by 1 to 16 to match the spread. Decoding is reported effective for spreads up to ten times the tone spacing `[documentation]`.
- **Structure.** Noncoherent 65-tone keying, a non-binary code of rate 0.21 over the whole period, a pseudo-random synchronisation pattern. No interleaver across periods and no code across messages.
- **Averaging over periods** is built in, for transmissions too weak alone or with signal enhancements too sparse. In the guide's example three recorded 30 s ionospheric-scatter transmissions, none decodable alone, decode when averaged; with one call sign known, two suffice `[documentation, operator recordings]`.
- **Short enhancements.** Unlike JT65, synchronisation is stated to remain effective when the signal arrives in short enhancements such as meteor pings `[documentation]`.
- **Field account.** On a 1,150 km ionospheric-scatter path at 50 MHz with 300 W, nearly every 30 s transmission was copied `[operator report]`, in the authors' own tests.
- **Loss tolerated.** Not documented. The cap is 79 % `[bound]`.

### 4.6 FST4 and FST4W

Periods run from 15 s to 1,800 s, symbols from 60 ms to 11.2 s and thresholds from −20.7 dB to −44.8 dB `[documentation]` ([FS §4.6][fs-46]; [FST4 guide][src-fst4]). The authors' condition for those sensitivities is that oscillator drift and Doppler shift from the path stay below the tone spacing, 0.089 Hz at 1,800 s, over the full sequence. The documents read say nothing about amplitude fading during a 30-minute transmission. The cap of the (240,74) code is 69 % `[derived]`. No interruption test was found.

### 4.7 MSK144 and FSK441 (meteor scatter)

**MSK144 tolerates an empty period by repeating a 72 ms frame, and wastes energy that arrives in pieces shorter than a frame unless the pieces are coherent and adjacent** ([FS §4.7][fs-47]; [Franke and Taylor 2017][src-msk144]).

- **Channel.** The opposite of a fade: the signal is absent except for pings. Pings shorter than about 70 ms are common at 144 MHz and cannot carry a standard frame `[documentation]`.
- **Structure.** A 72 ms frame of 144 bits, repeated without gaps for the whole period, typically 15 s. A 20 ms short frame carries reports.
- **Combining.** For pings longer than about 100 ms the decoder averages up to 7 frames coherently, gaining 3 dB for two and 8.5 dB for seven `[documentation]`.
- **Loss tolerated.** A 15 s period holds 208 frames and one is enough, so 99.5 % of the period may be empty, provided that one frame is above the single-frame threshold `[derived]` (FS script G). There is no coding across frames: energy in fragments shorter than a frame is wasted unless the fragments are coherent and adjacent.
- **FSK441** (2001) uses four tones, noncoherent detection and 147 characters per second. The paper read describes no error-correcting code for it `[documentation]`.

### 4.8 Keyboard modes

These are continuous text streams. A fade longer than a second or so loses text, and the operator asks for a repeat ([FS §4.8][fs-48]). What the receiver must find to enter each stream is not stated in the review, except that the interleaver of MFSK16 synchronises itself.

| Mode | Span | Code | Loss tolerated per block or character | Label |
|---|---|---|---|---|
| Olivia, 32 tones in 1,000 Hz at 31.25 baud | Block of 64 symbols, 2.048 s, carrying five characters; no interleaving across blocks | Each 7-bit character is a 64-bit Walsh function, one bit taken from each symbol | Up to 31 of 64 symbols erased (0.99 s, 48 %) or 15 in error (0.48 s, 23 %), in the noise-free limit. A decode SNR of −14 dB is quoted second-hand | `[documentation]`: [ARRL][src-arrl-olivia]; limits `[derived]` (FS script G); SNR from [Wikipedia][src-wp-olivia] |
| MT63, 64 tones with differential phase keying at 10 baud in 1 kHz | 32 symbols, 3.2 s; 64 symbols, 6.4 s, with the long interleave | 64 Walsh-coded bits per character, spread over all tones | Up to 16 of the 64 bits corrupted: about 0.8 s of 3.2 s if whole symbol periods are lost. Poor under ionospheric Doppler | `[documentation]`: [ARRL][src-arrl-mt63]; `[derived]` |
| MFSK16, 16 tones at 15.625 baud | Diagonal interleaver of 10 symbols, 0.64 s | Convolutional, constraint length 7, rate 1/2 | Not documented; well under 0.64 s | `[documentation]`: [Greenman][src-mfsk16]; `[derived]` |
| THOR | The same interleaver, depth 10; depth 50 in the faster sub-modes, annotated as 2 s, 1 s and 0.5 s | Constraint length 15 in the faster sub-modes | Not documented | `[documentation]`: [fldigi source][src-thor], machine extract |

JS8 was not opened. The reviewer recalls that it reuses the FT8 frame code frame by frame for keyboard text, with no code across frames: **recalled, not verified**.

### 4.9 These modes through linear-transponder satellites

One report was opened. Six authors describe using FT4 through RS-44, CAS-4A/B and the XW-2 satellites in 2020, with steerable antennas and computer Doppler correction `[operator report]` ([FS §4.9][fs-49]; [Beumer and others 2020][src-beumer]).

- Earlier attempts at digital modes through linear transponders had given mixed results, attributed to the changing Doppler shift and to weak and varying signal strength.
- Updating the Doppler correction every 100 ms gave very good decoding, including at closest approach. Residual frequency excursions of 200 to 350 Hz over a pass were tolerated. Five stations logged about 36 contacts in one RS-44 pass.
- The article gives no fade depth, no fade duration and no failure rate. A transmission lasts 5 s; fading slower than that is seen as a missed period and answered by the next one.

The search did not find a published account of spin fading defeating these modes on satellites.

## 5. One-way message systems that rely on repetition

**Most one-way systems do not protect against a long interruption inside one transmission at all.** They send short self-contained bursts and repeat them. A burst that is cut is lost; the message survives because another copy is sent later. The device cannot know whether any copy arrived `[documentation]` ([FS §1.4][fs-14]). Inside one burst they cover a few bits. Across bursts they cover any loss that leaves one whole copy.

| System | One transmission | Repeat schedule | Protection inside one transmission | What the receiver must know or find | Loss tolerated | Label |
|---|---|---|---|---|---|---|
| Cospas-Sarsat distress beacon, 406 MHz, first generation | Burst of about 0.5 s at 400 bit/s, 5 W | Every 50 s, randomised between 47.5 and 52.5 s; 1,728 bursts a day, duty cycle 1.04 % | A BCH (Bose-Chaudhuri-Hocquenghem) code against bit errors only | Each burst carries the complete message | None inside a burst; all but one burst | `[standard, second-hand]`; counts `[derived]` |
| The same, second generation | Burst of 1 s at 300 bit/s, spread spectrum | Every 5 s ± 0.1 s for 30 s, every 30 s ± 5 s until 30 minutes, then every 120 s ± 5 s; 770 a day | BCH (250,202) | The same | None inside a burst; 5 of 6 bursts in the first 30 s, 83 % | `[standard, second-hand]`; code from a search summary; counts `[derived]` |
| Argos, 401.65 MHz | A 28-bit identifier and 3 to 31 bytes; duration not in the source | A fixed interval; range not in the source | Not obtained | The transmitter does not know whether a satellite is in view. Four to six receptions in one pass give a Doppler position | None inside a message | `[documentation, second-hand]` |
| Globalstar simplex | One or more 9-byte packets | Three times, at a randomised interval of nominally five minutes | Not obtained | Duplicates are discarded at the gateway | Two of three copies, 67 % `[derived]`. Delivery better than 99 % is claimed with an open view of the sky | `[documentation, search-result summary only]`; product page `[documentation]` |
| Inmarsat-C forward channel | Frame of 10,368 symbols, 8.64 s, at 1,200 symbols/s | Repeat request | Convolutional, constraint length 7, rate 1/2, interleaved over the frame against slow fades | An unscrambled unique word begins each frame | Not documented. Cap half a frame, 4.3 s `[bound]`, not reached by this code | `[documentation]` |
| NAVTEX, 518 kHz, 100 baud | Each 7-bit character sent twice, 350 ms apart | A 10-minute slot every 4 hours for each station | Error detection only: four marks in every seven bits | A serial number lets a receiver skip a message it already holds | A contiguous loss shorter than 280 ms cannot remove both copies of a character | `[documentation, second-hand]`; timing `[derived]` |
| POCSAG paging, 512 to 2,400 bit/s | Batches of a synchronisation word and 16 code words | At the operator's choice | BCH (31,21) plus parity, correcting two errors; no interleaving | The synchronisation word | Two bits: 3.9 ms at 512 bit/s, 0.8 ms at 2,400 bit/s `[derived]` | `[documentation, second-hand]` |
| FLEX paging, 1,600 to 6,400 bit/s | Frame of 1.875 s: a synchronisation part and 11 blocks; 128 frames in a 4-minute cycle | At the operator's choice | Eight 32-bit code words per block, interleaved bit by bit | The synchronisation part | A burst of 16 bits: 10 ms at 1,600 bit/s, 6 % of a 160 ms block `[derived]` | `[documentation]` |
| Iridium ring alert | A 20.32 ms simplex period in each 90 ms frame | Not obtained | Not obtained | Not obtained | Not obtained | `[documentation, second-hand]` |
| WWVB time code, 60 kHz, 1 bit/s | A 60 s frame; or a six-minute symbol | Every minute; the long symbol every half hour | Hamming (31,26) on a 26-bit time word; or one of 124 fixed sequences of 360 bits | A 13-bit synchronisation word. For the long symbol, the epoch is known from the calendar | Long symbol: any half for 3 dB `[review inference]`; see below | `[standard]` |
| LR-FHSS, uplink only | Packet of about 3.7 s: two or three header copies of 0.233 s, then payload fragments of about 50 ms, each on its own hop frequency | Repeated uplinks | Convolutional, rate 1/3 or 2/3 | At least one header, which carries the hopping sequence and the length | One of two headers and a third of the payload at rate 2/3, said to be recovered with high probability; no test | `[documentation]` |

Notes to the table, each from the section of the review named.

- **Distress beacons** ([FS §5.1][fs-51]; [Hoffman 2017][src-hoffman]; [Wikipedia][src-wp-epirb]). The randomised interval prevents two beacons, or a periodic obstruction, from colliding with every burst `[review inference]`. Several satellites may be in view. The first generation has no return channel.
- **Argos** ([FS §5.2][fs-52]; [Wikipedia][src-wp-argos]). A two-way option exists only on later satellites.
- **Globalstar simplex** ([FS §5.3][fs-53]; [product page][src-stx3]). The 99 % is a manufacturer's figure for open sky, not a measured distribution. It says nothing about a station that is blocked for all three bursts.
- **Inmarsat-C** ([FS §5.4][fs-54]; [decoder manual][src-wavecom]). An L-band link to ships with a clear view of the sky. The span was chosen for slow multipath fading at sea, not for blockage. The repetition rules of its broadcast service were not found.
- **NAVTEX** (navigational telex) ([FS §5.5][fs-55]; [Wikipedia][src-wp-navtex]). It uses the broadcast mode, SITOR-B, of the maritime radio-teletype system SITOR. A loss longer than 280 ms loses characters, which are printed as errors. The article does not say for how many cycles a message is repeated. The two-way mode, SITOR-A, waits for an acknowledgement in a 450 ms cycle and depends entirely on the return path ([Wikipedia, SITOR][src-wp-sitor]).
- **Paging** ([FS §5.6][fs-56]; [POCSAG][src-wp-pocsag]; [FLEX][src-wp-flex]; [de-interleaver source][src-gr-flex]). Neither protocol protects against a loss longer than a few milliseconds to 10 ms. Networks obtain reliability from transmitter power, simultaneous transmission from several sites and, at the operator's choice, repeated pages. No figure for a building-penetration margin was found.
- **Iridium** ([FS §5.7][fs-57]; [Wikipedia][src-wp-iridium]). The widely repeated statement that the paging and ring-alert channel has a much larger link margin than voice could **not be verified**: two searches returned no source with the figures. Search summaries gave module manuals listing margins of 3 dB and 12 dB (the table was garbled) and 13.1 dB for one configuration on a free-space model, with no comparison of paging and voice `[documentation, search-result summary only]`.
- **WWVB** is the 60 kHz time station of the United States National Institute of Standards and Technology ([FS §5.8][fs-58]; [Lowe 2013][src-lowe]). The six-minute symbol is two 127-bit pseudo-random sequences around a fixed 106-bit timing word and conveys only the time of day: 124 symbols, 6.95 bits `[derived]`. The institute states that it contains six times the energy of a one-minute frame, which is 7.8 dB `[derived]`, and that because it carries so little it gains over an order of magnitude in link budget `[standard]`. The review infers that for a detector which correlates against a known finite set, the loss of any half of the symbol costs 3 dB and no more, wherever the half lies, and that this is the only fielded scheme in the review with that property `[review inference]`. The calculations qualify this. A receiver that correlates coherently over the whole symbol without knowing of the loss pays 6.02 dB for half. One that adds the energies of short pieces pays 3.01 dB. One that knows which part was lost pays less ([CALC §1.2][calc-12], [§1.3][calc-13], Tables 4 and 5) `[derived]`. The description as reviewed does not state the receiver's method.
- **LR-FHSS** (Long Range Frequency Hopping Spread Spectrum, a waveform of the LoRaWAN networks) ([FS §5.9][fs-59]; [Boquet and others 2020][src-boquet]). Physical rates are 162 and 325 bit/s. A third lost at rate 2/3 equals the cap exactly `[derived]`, which no convolutional code attains for arbitrary patterns, so the statement is a design aim for scattered collisions, not a measured limit `[review inference]`. No larger figure is given for rate 1/3. The loss it is built for is interference on some hop frequencies. A blockage is the same at every frequency: it removes consecutive fragments, and one longer than the header group, 0.47 to 0.70 s, at the start removes the whole packet.

## 6. Erasure coding above the physical layer

**The one fielded packet code read here that was built for blockage was not enough at a span of about 10 s in the tree-shadowed model, and at equal span and total rate it was inferior to interleaving at the physical layer, in its own standard's simulations** `[standard, simulated]`. The guidelines recommend a span of about 25 s for it `[standard]` and find that the useful span levels off at about 25 to 30 s `[standard, simulated]`. The review reports no result at those spans. Section 2.3 and section 10.1 give the figures ([FS §2.3][fs-23], [§6.1][fs-61]).

- **Raptor** ([RFC 5053][src-rfc5053], 2007; the same code as in 3GPP multimedia broadcast) is a fountain code, which can produce as many repair symbols as wanted, for 4 to 8,192 source symbols per block. Its example parameter derivation recommends a minimum target of 1,024 symbols per source block, obtained by making symbols small `[standard]`, machine extract. It says that decoding needs only slightly more symbols than the source count, without a number ([FS §6.2][fs-62]).
- **RaptorQ** ([RFC 6330][src-rfc6330], 2011) covers 1 to 56,403 source symbols; blocks are padded up to a tabulated size of at least 10 `[standard]`. Its vendor's overview states recovery with probability above 99 % from any `K` received symbols, 99.99 % from `K + 1` and 99.9999 % from `K + 2`, across the range of block sizes `[documentation]` ([Qualcomm 2010][src-raptorq]).
- **Very small blocks.** The texts opened give no measured failure rates for blocks of tens of symbols. They show that the designers of the older code steered users to about a thousand symbols or more and that the newer code was built to remove that restriction. For a block of a few symbols a Reed-Solomon code is exactly optimal and small `[review inference]`; the DVB-SH link layer and JT65 both use one.
- **Space links.** The experimental specification of the Consultative Committee for Space Data Systems (CCSDS) on erasure-correcting codes could not be fetched. Nothing is reported from it ([FS §6.3][fs-63]).

## 7. Hopped and noncoherent links with long interleaving

**One patent states the working rule, a span of 3 to 10 times the fade, and no source read claims that interleaving helps when the fade exceeds the span.**

- **The rule.** A General Electric patent of 1988 on adaptive interleaving for a link at SHF (super-high frequency) through a scintillating ionosphere states that fixed spans are usually 3 to 10 times the expected mean time between fades, that 5 to 20 s is typical, that more than 10 times the decorrelation time of the channel gives no appreciable further reduction in errors, and that about 3 times is the least that gives an appreciable one. It measures the decorrelation time and sets the span to between 3 and 10 times it, with a convolutional code and differential phase keying `[documentation]`, machine extract ([FS §7.1][fs-71]; [Ross, US 4,901,319][src-ross]). This is one patent's account of practice. The review sets beside it the DVB-SH ratio of 8.5 to 13 at 50 km/h and the HF product of 4.8 at 1 Hz, as cases where the span is several times the fade ([FS §7.4][fs-74]). They are of the same order and are not the patent's quantity: the DVB-SH figure is the span divided by the mean deep-shadow dwell, the HF figure is the span multiplied by the fading bandwidth, and 13 is above the patent's range (inference of this note; section 15, row 23).
- **The cost of slow fading.** A report for the United States Defense Nuclear Agency is described as evaluating codes over a range of ratios of span to scintillation decorrelation time and converting the results to memory and delay `[documentation, search-result summary only]` ([Strater, DNA-TR-91-33][src-strater]). It could not be opened, nor could the papers of Bogusch, Guigliano and Knepp, or of Dana. That a report on interleaving efficient in memory and delay was written for slow fading is itself evidence that the slow-fading limit was treated as a cost problem with no free remedy `[review inference]`.
- **Link-16.** Time slots of 7.8125 ms; pulses of 6.4 µs hopped over 51 frequencies between 969 and 1,206 MHz; each pulse carries five bits `[documentation, second-hand]` ([Wikipedia][src-wp-jtids]). A Reed-Solomon (31,15) code over the 5-bit symbols, and formats in which a symbol is sent once or twice on different frequencies `[documentation, search-result summary only]`. The rule and span of its symbol interleaver were not in any source opened. Since a message lies within one or a few slots, the interleaving works against pulsed and partial-band jamming inside a slot, not against fades of seconds `[review inference]`. The cap is 16 of 31 symbols, 52 % `[derived]` ([FS §7.2][fs-72]).
- **MILSTAR low data rate.** Only public generalities were found: 75 to 2,400 bit/s, designed to resist detection and jamming `[documentation, second-hand]` ([Wikipedia][src-wp-milstar]). One search for its modulation, code and interleaver span returned nothing specific ([FS §7.3][fs-73]).
- **The slow-fading limit.** When the span is several times the fade, interleaving with a low-rate code works: DVB-SH at 50 km/h, HF at 1 Hz with 4.8 s, the patent's 3 to 10. When the fade is as long as the span, the sources report failure or a large penalty and prescribe a longer span or more margin: DVB-SH at 3 km/h, HF at 0.1 Hz ([FS §7.4][fs-74]).

## 8. Very long interleavers on optical links

**On optical links a span of up to one second is fielded, and memory was the engineering difficulty** ([FS §8][fs-8]). If the fades last milliseconds, as the reviewer recalls without a source, that span is a hundred or more fade durations.

- **CCSDS 142.0-B-1** (2019), for signalling that is efficient in photons: code words of 15,120 bits pass through a convolutional interleaver of `N` rows whose `i`-th row holds `iB` symbols. `N` and `B` are parameters agreed for each mission; the standard fixes no span `[standard]` ([CCSDS 142.0-B-1][src-ccsds142]). Memory at each end is `BN(N − 1)/2` symbols and the delay is twice that `[derived]` (FS script H).
- **Lunar Laser Communication Demonstration** (2013). A 622 Mbit/s downlink from the Moon used a code with a data interleaver of up to one second, which averages the fading from turbulence `[documentation]`, machine extract ([MIT Lincoln Laboratory][src-llcs]). One second at that rate is 622 Mbit of user bits in flight, before the code rate and soft values `[derived]`.
- **Memory.** Engineers of NASA Glenn Research Center state that the interleaver size follows from the coherence time of the channel and the data rate, and that the missions using this standard need interleavers larger than the internal memory of their programmable logic device, so external memory and a parallel access scheme were required `[documentation]` ([Downey, Shalkhauser and Bizon][src-downey]).

The fade durations these interleavers are sized against were not in the sources opened. The millisecond figure is **recalled, not verified**.

## 9. The review's comparison table

This is the table of [FS §9][fs-9], unchanged. "Loss survivable" is the longest contiguous loss inside one transmission that the source documents, or else a bound from the code rate, marked as such. "Fraction" is of one transmission or one code-word span. Labels apply to the figures of the row. Section numbers in the last column are sections of the review. The "Year" column is the approximate year of first service or publication; where the source opened did not give it, it is the reviewer's recollection and is not evidence. K is the constraint length of a convolutional code.

| System | Year | Band | Modulation | Code and rate | Interleaver: type and span | Outer or erasure code | Repetition | Loss survivable: absolute; fraction | Return channel | Section; label |
|---|---|---|---|---|---|---|---|---|---|---|
| DVB-SH Class 2, uniform long | 2008 | 2.2 GHz | OFDM or TDM, QPSK to 16-APSK | turbo 1/5 to 2/3 | convolutional, 48 branches; 6.4 to 15.6 s | none (MPE-IFEC on top not recommended) | none | deep-shadow episodes of mean 0.8 to 1.2 s (50 km/h) met; mean 13 s (suburban, 3 km/h) not met; bound `1 − R` | no | 2; `[standard, simulated]` |
| DVB-SH Class 2, uniform-late | 2008 | 2.2 GHz | same | same | same; 12.8 to 31.2 s, part sent undelayed | none | none | as above, up to 4 dB worse | no | 2; `[standard, simulated]` |
| DVB-SH Class 1 with MPE-IFEC | 2008 | 2.2 GHz | same | turbo 1/2 typical | convolutional; 0.1 to 0.24 s | Reed-Solomon (255,191) over 10 to 25 bursts of 1 s | none | fails tree-shadow model at 10 s span (6 to 65 %) | no | 2.3, 2.4; `[standard, simulated]` |
| Sirius | 2001 | 2.3 GHz | two satellites (modulation not obtained) | Reed-Solomon plus inner code | not obtained | not obtained | second satellite delayed 4 s | 4 s of both satellites; repeaters beyond | no | 2.6; `[documentation, second-hand]` |
| XM | 2001 | 2.3 GHz | two satellites | convolutional K = 7, 3/8 (3/4 per satellite) | dispersal over 10 frames, 4.3 s | Reed-Solomon (255,223) as example | complementary halves on two satellites | about 4 s continuous | no | 2.6; `[documentation]` |
| MIL-STD-188-110B serial tone | 1991, 2000 | HF | 8-PSK, 2,400 baud | convolutional K = 7, 1/2 to 1/8 | block; 0, 0.6 or 4.8 s | none | none | not documented; bound < 2.4 s, half a block | above the modem | 3.1, 3.2; `[standard]`, `[bound]` |
| 110B 75 bit/s (STANAG 4415 class) | 1991 | HF | 4-ary orthogonal 32-symbol sequences | K = 7, 1/2 | block; 0.6 or 4.8 s | none | none | not documented; 2 dB SNR at 5 Hz, 5 ms | above the modem | 3.1, 3.4; `[standard]` |
| 110B Appendix C | 2000 | HF | up to 64-QAM | K = 7 punctured to 3/4, tail-biting | block; 0.12 to 8.64 s | none | none | not documented; bound 25 % of a block | above the modem | 3.1; `[standard]`, `[bound]` |
| ALE (MIL-STD-188-141B) | 1988, 1999 | HF | 8-FSK, 125 baud | Golay (24,12) | bit interleave of two Golay words; 0.13 s | none | each word three times, majority vote; 0.39 s | 131 ms, one copy of three (33 %); 16 ms burst | yes, handshake | 3.5; `[standard]`, `[derived]` |
| JT65A | 2003 | VHF, HF, moonbounce | 65-FSK noncoherent | Reed-Solomon (63,12), 0.19 | 7 × 9 symbol matrix over 46.8 s; no benefit | none | operator repeats; receiver averaging | 32 to 37 s; 68 to 79 % (bound 81 %) | operator | 4.2; `[documentation]`, `[derived]` |
| FT8 | 2017 | HF, VHF | 8-GFSK | LDPC (174,91), 0.52 | none | none | operator repeats | first 4.5 to 5 s of 12.64 s; 36 to 40 % at 8.8 dB margin (bound 48 %) | operator | 4.3; `[simulated]`, `[derived]` |
| FT4 | 2019 | HF, satellites | 4-GFSK | LDPC (174,91) | none | none | operator repeats | not documented; bound 48 % | operator | 4.3, 4.9; `[bound]` |
| WSPR | 2008 | LF to VHF | 4-FSK | convolutional K = 32, 1/2 (162,50) | 162 symbols over 110.6 s | none | beacon repeats | not documented; bound 69 % | no | 4.4; `[documentation]`, `[bound]` |
| Q65 | 2021 | VHF and up | 65-FSK noncoherent | Q-ary repeat-accumulate (63,13), 0.21 | none | none | averaging over periods | not documented; bound 79 % | operator | 4.5; `[documentation]`, `[bound]` |
| FST4W-1800 | 2020 | LF, MF | 4-GFSK | LDPC (240,74), 0.31 | none | none | beacon repeats | not documented; bound 69 % of 1,792 s | no | 4.6; `[bound]` |
| MSK144 | 2016 | VHF meteor scatter | offset QPSK | LDPC (128,90) | none | none | 72 ms frame repeated, 208 per 15 s | all but one frame; 99.5 % if one frame is clean | operator | 4.7; `[documentation]`, `[derived]` |
| Olivia 32/1000 | 2003 | HF | 32-FSK noncoherent | Walsh (64,7) | bits across the 64 symbols of a 2.05 s block | none | none | 0.99 s erased or 0.48 s in error per block; 48 % or 23 % | operator | 4.8; `[documentation]`, `[derived]` |
| MT63 1 kHz | 1990s | HF | 64 tones, differential phase | Walsh (64,7) | over 64 tones and 3.2 or 6.4 s | none | none | about 0.8 s of 3.2 s; 25 % | operator | 4.8; `[documentation]`, `[derived]` |
| MFSK16, THOR16 | 1999, 2000s | HF | 16-FSK; THOR incremental FSK | convolutional K = 7, 1/2 | diagonal; 10 symbols, 0.64 s | none | none | not documented; well under 0.64 s | operator | 4.8; `[documentation]`, `[derived]` |
| Cospas-Sarsat, first generation | 1980s | 406 MHz | phase modulation, 400 bit/s | BCH per burst | none | none | 0.52 s burst every 50 s ± 2.5 s | none inside a burst; all but one burst | no | 5.1; `[standard, second-hand]` |
| Cospas-Sarsat, second generation | 2010s | 406 MHz | spread-spectrum offset QPSK, 300 bit/s | BCH (250,202) | none | none | 1 s burst every 5 s, then 30 s, then 120 s | none inside a burst; 5 of 6 in the first 30 s | optional | 5.1; `[standard, second-hand]` |
| Argos | 1978 | 401.65 MHz | phase modulation | not obtained | none | none | fixed interval, about a minute | none inside a message | no (basic) | 5.2; `[documentation, second-hand]` |
| Globalstar simplex | 2000s | 1.6 GHz | not obtained | not obtained | none | none | 3 bursts, about 5 min apart, randomised | 2 of 3 bursts; 67 % | no | 5.3; `[documentation, search-result summary only]` |
| Inmarsat-C | 1991 | 1.5 GHz | BPSK, 1,200 symbols/s | convolutional K = 7, 1/2 | over the 8.64 s frame | none | repeat request | not documented; bound 4.3 s | yes | 5.4; `[documentation]`, `[bound]` |
| NAVTEX (SITOR-B) | 1980s | 518 kHz | FSK, 100 baud | 4-of-7 detection | repeat 350 ms later | none | each character twice; slot every 4 h | 280 ms | no | 5.5; `[documentation, second-hand]`, `[derived]` |
| POCSAG | 1981 | VHF, UHF | FSK | BCH (31,21) + parity | none | none | operator option | 2 bits; 0.8 to 3.9 ms | no | 5.6; `[documentation, second-hand]` |
| FLEX | 1993 | VHF, UHF, 900 MHz | 2- or 4-FSK | BCH (32,21) as named in the decoder source | 8 code words bit-interleaved; 160 ms at 1,600 bit/s | none | operator option | 16 bits; 10 ms; 6 % of a block | no | 5.6; `[documentation]`, `[derived]` |
| Iridium ring alert | 1998 | 1.6 GHz | 25,000 symbols/s, 20.32 ms simplex period per 90 ms frame | not obtained | not obtained | not obtained | not obtained | not obtained; margin claim not verified | no | 5.7; `[documentation, second-hand]` |
| WWVB phase modulation | 2012 | 60 kHz | BPSK, 1 bit/s | Hamming (31,26); or 1 of 124 sequences of 360 bits | none | none | every minute; 6-minute symbol every 30 min | long symbol: any half for 3 dB | no | 5.8; `[standard]`, `[review inference]` |
| LR-FHSS | 2020 | 863 to 870, 902 to 928 MHz | narrowband, hopped | convolutional 1/3 or 2/3 | 50 ms fragments on different frequencies, 3.7 s packet | none | header 2 or 3 times | 1/3 of fragments at rate 2/3, scattered; all but one header | no (uplink) | 5.9; `[documentation]` |
| Link-16 | 1980s | 969 to 1,206 MHz | 32-chip code shift keying, hopped | Reed-Solomon (31,15) | symbol interleaver within a message of milliseconds | none | double pulse | bound 52 % of symbols | network | 7.2; `[documentation, search-result summary only]` |
| SHF scintillation link (patent) | 1988 | SHF | differential PSK | convolutional | 3 to 10 decorrelation times; 5 to 20 s | none | none | fades shorter than a third of the span | none stated | 7.1; `[documentation]` |
| Lunar laser demonstration | 2013 | optical | not in the source opened | not in the source opened | up to 1 s | none | none | not obtained | yes | 8; `[documentation]` |
| CCSDS high photon efficiency | 2019 | optical | pulse position | serially concatenated 1/3 to 2/3 | convolutional, `N` rows of `iB` symbols; managed | none | symbol repetition option | not specified | mission-dependent | 8; `[standard]` |

Some cells of this table have no support in the sections of the review, and this note uses them nowhere else. Among others: the Argos interval of about a minute, the 16-APSK modulation of DVB-SH, the optional return channel of the second-generation beacon, 64-QAM for Appendix C, incremental FSK for THOR, 2- or 4-FSK for FLEX, the rates 1/3 to 2/3 and the symbol repetition option of the CCSDS optical row, and several entries of the Band column (section 15, row 24).

## 10. The two direct comparisons

### 10.1 Long physical-layer interleaving against a packet erasure code of the same span and rate

**In the one direct comparison found, keeping soft information across the span was worth far more than a code over packets: 100 % fulfilment against 13 % in one pair of configurations at equal total code rate** `[standard, simulated]` ([FS §1.4][fs-14], [§2.4][fs-24], [§11][fs-11r]).

- **Conditions.** The DVB-SH simulations of section 2.4: one three-state model at S-band and 40° elevation; about 10 s of total span for both schemes; ideal channel estimation in the first table; a framed stream. In three of the four rows at 50 km/h the total code rate is equal: 1/2 × 2/3 = 1/3 against 1/3. In the 16QAM row the split scheme, the short interleaver with the packet code, has the lower total rate, 1/4 × 2/3 = 1/6 against 1/5, so it carries more redundancy and still gives 6.8 % against 95.5 % (*derived here*).
- **Result.** In tree shadow at 50 km/h the split scheme gave 6.8 to 64.7 % and the long uniform interleaver 95.5 to 100 %.
- **Why** `[review inference]`. A burst that fails its check is discarded whole, including any good symbols in it. The long interleaver feeds every received symbol to the decoder with its soft value.
- **The packet code is still better than nothing.** At the same C/N of 10 dB it raised the short interleaver from 0.0 % to 19.5 % in tree shadow at 50 km/h, and from 45.6 % to 87.6 % in the suburb at 3 km/h, where it came within two points of the long interleavers.
- **Check against the calculations.** They agree in direction, for a different model: an energy-summing word detector with a hard threshold on a two-state path. An outer code of rate `R` over whole words spends `10·log10(1/R)` of the margin before any loss occurs. For 48 words with half the time lost entirely and 6 dB of margin, a rate-1/2 code delivers 0.50 to 0.55 where even spreading delivers 0.61 to 1.00. It does recover messages that unspread words lose: 0.827 against 0.564 in one case, at 6 dB of margin with a fifth of the time lost and 0.3 cycles of obstruction per message. Against a partial attenuation deeper than the reduced margin of its words it is worse than no code: with 13 dB of margin and a 10 dB obstruction every uncoded layout always delivers, while the rate-1/2 code over unspread words delivers 0.51 to 1.00 `[derived]` ([CALC §3][calc-3]). The even spreading of that model is perfectly even in continuous time. It therefore leaves out what striping costs words of few long tones under repeated fades, which the layout calculation counts in whole tones ([CALC §2][calc-2], Table E). Against a loss scattered at the scale of single tones, a few parity words help a message of 64 words of 96 tones by 0.84 dB at 3 dB lost and 2.43 dB at 6 dB lost. They do not remove the shortfall, and the figures rest on an approximation of independent word failures that is not a bound `[derived]` ([CALC §4.3][calc-43]). No disagreement was found.

What does not transfer to a signal whose single tones are below the noise:

1. **The symbols were well above the noise when present, in the review's reading.** The review describes the comparison as one for a framed stream at high SNR per symbol when present `[review inference]`. It gives a C/N, 10 dB, for the first table only; the C/N of the reference cases is not given (section 15, row 14). The review states that whether the result transfers to a signal whose individual tones are below the noise is not shown by these sources ([FS §11][fs-11r]).
2. **Declaring a loss.** DVB-SH declares a burst lost by a check carried in the burst. No fielded source read addresses what would play that part for a short word that carries no check (inference of this note).
3. **The span.** Both schemes had the same span of about 10 s, and their receivers hold different amounts. The long interleaver needs the Class 2 memory of 256 Mbit. The split scheme needs about 4 Mbit for its short interleaver (Class 1) and, for a 250 kbit/s stream, 5 to 13 Mbit for the packet code: 5 Mbit in the suburban setting with `B + S = 10`, 13 Mbit in the tree-shadowed 16QAM setting with `B + S = 25` `[standard]` ([FS §2.2][fs-22], [§2.3][fs-23]). The review does not give the packet-code memory of each reference case. No source read quantifies what a receiver stores to do the same at tone rates, where the stored quantity is energy per tone over a search space ([FS §11][fs-11r]).
4. **Long interleaving can hurt in a stream.** The guidelines warn that below about 4 dB of margin a long interleaver may make reception worse (section 2.2). Their case is a stream of many code words, each wanted on its own, where spreading a short fade turns one lost code word into many marginal ones. IC notes that for a message that is useless unless every word arrives the comparison differs, with one consequence left: a loss beyond the margin then leaves nothing decodable ([IC §16][ic-16]).

### 10.2 A whole-transmission low-rate code against margin: JT65 and FT8

**A code word that covers the whole transmission is limited by its cap, and margin beyond the cap buys nothing. JT65 alone is documented near its cap, by its designer's statement. FT8 is simulated at 36 to 40 % against a cap of 48 %, and for Q65, WSPR and FST4W the review has a bound only** ([FS §9][fs-9], [§10][fs-10]).

| | JT65 | FT8 |
|---|---|---|
| Rate; cap | 0.19; 81 % | 0.52; 48 %, or 64 to 66 % with the call sign assumed |
| Loss documented | 68 to 79 % of 46.8 s | First 36 to 40 % of 12.64 s; 59 to 63 % with the call sign assumed |
| Kind of evidence | Designer's statement `[documentation]`; fractions `[derived]` | Authors' simulation on one channel `[simulated]`; fractions `[derived]` |
| Signal level | Not stated; read by the review as strong while present `[review inference]` | 8.8 dB above the threshold of that channel |
| Where the loss lay | Not stated | At the start only |
| What 10·log10(1/R) allows (*derived here*) | 10·log10(63/12) = 7.2 dB | 10·log10(174/91) = 2.8 dB |

The last row is the largest loss of energy the cap permits. Margin above it cannot be turned into tolerated loss by that code: FT8 had 8.8 dB and could use under 2.8 dB of it.

What does not transfer to a signal whose single tones are below the noise:

1. **These are codes over symbols that are each decided, or at least weighed, on their own.** A lost symbol removes information that only the redundancy of the code can replace, so the cap applies. The energy rule is about a different detector: one that adds the energies of all the tones of a word for each candidate word ([CALC §1.1][calc-11]). For that detector the limit is the energy that arrived, not a cap, for as long as the surviving tones still tell the words apart (point 2). Of the fielded signals, the WWVB long symbol is of this kind (section 5).
2. **Where a cap would bind in this modem** (inference of this note). Inside one word, ten bits are carried by 32 labels. A label is a group of keyed equations of the ten bits. Each label is sent `L` times, and every copy carries the same value ([research brief][brief]; [CALC §5.1][calc-51]). On compact coded MFSK, the modem's coded waveform with many tone positions, a label has five bits with 32 positions and six with 64. It has eight bits, as the brief says, only on the standard waveform ([synthesis brief, correction 6][synth]). At each of those three widths two labels are the least that can hold ten bits, so by a count of bits at most 30 of 32 labels, 93.8 %, can be lost (*derived here*). The count does not hold for the form below 9 kHz, where a label of ten bits is reduced to five tone positions: one of five positions carries `log2 5` = 2.32 bits, so at least five labels are needed there (*derived here*: 10 / 2.32 = 4.3). A section added to the calculations late in the pass shows that this count is too generous for a word of few tones `[derived]` ([CALC §5.2][calc-52], [§5.3][calc-53]). The figures that follow are for five-bit labels at 32 positions. With 32 tones and 95 % lost, two tones are left, and in 69 % of trials some rival word agrees with the true one on both, whatever the power. With 96 tones and 95 % lost that happens in 4.3 × 10⁻⁴ of trials, and the share of the surviving energy that separates the true word from its nearest rival is 2.2 dB below all of it at the median, against 0.74 dB with nothing lost. With 1,280 tones the effect stays within 0.3 dB of that baseline. At half lost it is at most 0.5 dB over the baseline at every size. For six-bit labels at 64 positions the figures are milder: a word of 32 tones with 95 % lost is ambiguous in 21 % of trials, and the baseline is 0.58 dB. These figures are geometry for the compact coded MFSK form, with the label equations drawn afresh in each trial and a uniformly random subset of tones surviving. They are not error probabilities ([CALC §5.4][calc-54]). Across words there is no code, so the rate is 1 and the cap is zero: a word lost whole is not rebuilt.
3. **JT65's figure needs symbols that can be told apart from noise while the signal is present.** The review reads the statement as holding for a signal that is strong while present `[review inference]`. A signal discernible for 10 to 15 s is not a signal below the noise in every tone (inference of this note).
4. **Synchronisation failed before the code** in JT65, and FT8's test removed one of its three synchronisation arrays. Both receivers know the pattern and, for FT8, the 15 s interval. The energy rule assumes timing and frequency known ([CALC §1.2][calc-12]). No fielded source read covers finding an unframed signal from a fragment.
5. **One code word is one transmission of 72 or 77 message bits.** Neither mode has a code across transmissions. A message of 130 ten-bit words is 1,300 bits (*derived here*), so the fielded whole-transmission codes do not show how a message of many words is protected as a whole.

## 11. Recurring design patterns and their documented weaknesses

The nine patterns of [FS §10][fs-10], with the review's wording.

**Pattern 1. A span several times longer than the fade, with a low-rate code.** DVB-SH (10 s against about 1 s), HF serial tone (4.8 s against a 1 Hz fade), the scintillation patent (3 to 10 decorrelation times), optical links (1 s against much shorter fades).
*Weaknesses.* It fails when the fade is as long as the span: DVB-SH at 3 km/h, HF at 0.1 Hz. Memory and delay grow with the span: 64 times the memory for the long DVB-SH class; external memory for the optical missions. A receiver that joins late, or returns from a blockage, waits up to a full span unless part of the code word is sent undelayed, and that costs up to 4 dB in DVB-SH. A block interleaver can only be entered at block boundaries.

**Pattern 2. One low-rate code word across the whole transmission.** JT65, Q65, FST4, WSPR; the DVB-SH turbo code at rate 1/5.
*Weaknesses.* The tolerable loss is capped at `1 − R` whatever the margin (FT8: 36 to 40 % with 8.8 dB in hand). Only a maximum-distance-separable code documents a loss near its bound (JT65). Synchronisation fails before the code does (JT65 below −29 dB; FT8 losing its first sync array). A loss that covers the whole transmission loses everything; these modes then rely on the next period.

**Pattern 3. An erasure code over packets above a short physical interleaver.** MPE-IFEC; Raptor in broadcast file delivery.
*Weaknesses.* In DVB-SH's own simulations it was clearly worse than physical-layer interleaving of the same span and rate, because a damaged burst is discarded whole. It needs framing and a check on every burst to declare erasures. Fountain codes were specified for blocks of a thousand symbols and more; for a handful of packets a Reed-Solomon code is the fielded choice.

**Pattern 4. Complete short messages, repeated at independent times.** Distress beacons, Argos, Globalstar simplex, NAVTEX schedules, paging, MSK144.
*Weaknesses.* Each copy must be decodable alone, so energy in partial copies is wasted unless the receiver combines them. The transmitter cannot know whether any copy arrived. Reliability figures are manufacturers' open-sky claims. Time on air is multiplied by the number of copies. Randomised intervals are used to avoid a periodic obstruction or a colliding user; fixed intervals do not have that protection.

**Pattern 5. Receiver-side combining of repeats.** JT65 and Q65 averaging, MSK144 coherent averaging, ALE majority voting, the two satellites of Sirius and XM.
*Weaknesses.* It needs the same content sent again and timing known well enough to align copies. Hard majority voting (ALE) discards soft information. Combining gain is limited by synchronisation of each copy (JT65) or by phase coherence (MSK144, about half a second).

**Pattern 6. A second path with a time offset.** Sirius's 4 s delay, the XM split, SITOR-B's 280 ms, Link-16's double pulse.
*Weaknesses.* It covers only interruptions shorter than the offset and doubles the transmitted energy or halves the throughput. Sirius and XM still needed hundreds of terrestrial repeaters.

**Pattern 7. A deliberately robust, very-low-rate signal for the essential message.** WWVB's 6-minute symbol, the 75 bit/s HF waveform, ALE's tripled words, paging channels.
*Weaknesses.* It carries very little (7 bits in 6 minutes for WWVB). The gain is energy, and energy does not help when the loss is total for longer than the signal. The margin claimed for satellite paging could not be verified here.

**Pattern 8. Self-contained pieces and reinserted synchronisation, so that a receiver can start anywhere.** STANAG 4285's reinserted preamble, the block-boundary marker of the 75 bit/s HF waveform and the reinserted preamble of 110B Appendix C, DVB-SH's late part, LR-FHSS's header replicas, MSK144's frames.
*Weaknesses.* Overhead: STANAG 4285 gives up data capacity for it. With a block interleaver the receiver can still enter only at a block boundary, up to 4.8 s or 8.64 s away. A piece that must be received (the LR-FHSS header) is a single point of failure unless replicated.

**Pattern 9. Frequency hopping or many tones to turn a narrowband loss into scattered erasures.** LR-FHSS, Link-16, MT63, Olivia.
*Weakness.* It does nothing against blockage, which is the same at all frequencies in a narrow channel.

Two weaknesses that this list does not carry come from the DVB-SH guidelines as read by IC `[standard]` ([IC §6.5][ic-65]). They qualify patterns 1 and 2.

- **Below the cap a code still pays more than the energy lost.** The rate-1/3 code pays 5.3 dB for half of each code word, 2.29 dB more than the 3.01 dB of energy removed (section 2.2).
- **A long interleaver can make reception worse at low margin.** Below about 4 dB of margin in the guidelines' account, for a stream of code words each wanted alone.

## 12. What no fielded system read here does

**No fielded system read here sends a blind, unframed, one-way message that tolerates any loss up to a margin the operator chose** `[review inference]` ([FS §1.4][fs-14], [§11][fs-11r], [§16][fs-16]). Three things are missing together:

- **Blind and unframed.** Every fielded system here has framing, a known epoch or a synchronisation pattern, and the receiver finds its interleaver from that. No precedent was found for the cost of searching for an interleaved signal without it.
- **Any loss up to a margin.** Coded systems are capped at `1 − R`. A decibel margin maps to a lost share only where detection is by energy or correlation over the whole signal, or the rate is very low.
- **A message as a whole.** Each system either codes across one transmission or repeats complete messages. None codes or interleaves across the separately coded units of a longer message, except the packet erasure codes above the physical layer: the DVB-SH packet code of section 2.3 and the fountain codes of section 6.

The nearest precedents, and how far each is from the target:

| Precedent | What it shares with the target | How far it is from it |
|---|---|---|
| WWVB six-minute symbol (section 5) | One way. Detected by correlation over the whole signal. Any half for 3 dB, as the review's inference | Seven bits. The epoch is known exactly from the calendar. The margin is fixed by design, not chosen. Whether half costs 3 dB or 6 dB depends on how the receiver integrates. No interruption test was found in the source read |
| JT65 (section 4.2) | Noncoherent tones. One low-rate code word over the whole transmission. Decoding documented from 21 to 32 % of it | The cap is fixed at 81 %, 7.2 dB, whatever the margin. Half the intervals carry a synchronisation tone, and synchronisation fails first. 72 bits. The signal must be discernible while present |
| Q65 (section 4.5) | The closest signal: noncoherent 65-tone keying, rate 0.21 over the whole period, accumulation over repeats | No tolerated loss is documented. A lost period is answered by sending the same message again. A known synchronisation pattern takes 26 % of the energy |
| Averaging of repeats in the receiver: JT65, Q65, MSK144 (sections 4.2, 4.5, 4.7) | Energy from more than one transmission is added | The same content must be sent again and the copies aligned. Limited by synchronisation of each copy, or by phase coherence of about half a second |
| FT8 late start (section 4.3) | Decoding with the beginning missing | A known 15 s interval and synchronisation arrays. 8.8 dB of margin bought 36 to 40 % |
| DVB-SH long interleaver (section 2) | Built for blockage. Soft information kept across the span. A rule to try decoding as soon as the effective rate is below 1 | A framed stream that signals its interleaver. Symbols at high SNR when present, as the review reads it `[review inference]`; a C/N, 10 dB, is given for one table only. A span of 10 s. Simulated only, and below target at walking speed |
| HF waveform at 75 bit/s (section 3.1) | No preamble needed and no known probe symbols: the block boundary, rate and mode are found from the data | A marker is still placed in the data once per interleaver block. The requirement is at +2 dB SNR in 3 kHz. The span is 4.8 s |
| Repeated complete bursts: beacons, Globalstar simplex, NAVTEX (section 5) | One way. The sender cannot know. All but one copy may be lost | Each copy must be decodable alone, so energy in partial copies is wasted. Every burst is framed |
| MSK144 (section 4.7) | 99.5 % of a period may be empty | One frame must be above the single-frame threshold |

## 13. Lost fraction tolerated against margin or rate

The table sets three things side by side: what the energy rule gives for a margin, the cap of a coded system, and each documented fielded figure. The fourth column also gives the cap as energy, `10·log10(1/R)`, which is *derived here* for each row. "Not documented" means no figure in the sources read.

| System or rule | Margin, or code rate `R` | Lost share the energy rule gives for that margin | Cap `1 − R`; as energy | Lost share documented | Conditions and label |
|---|---|---|---|---|---|
| **Energy rule**, loss unknown to the receiver | 3 dB; 6 dB; 13 dB | 49.9 %; 74.9 %; 95.0 %. Exactly half costs 3.01 dB | None in the rule. The word code sets one near 94 % of labels, for labels of five, six or eight bits, and lower in practice for a word of few tones (section 10.2) | The same, by calculation | A detector that adds the tone energies of one word, under six conditions `[derived]` ([CALC §1.1][calc-11], [§1.2][calc-12]) |
| The same detector, told which tones were lost | | Half costs 2.02 dB at 64 tones and 1.67 dB at 1,280; nine tenths 7.19 dB and 5.77 dB | None | | `[derived]` ([CALC §1.3][calc-13], Table 4). Whether a receiver can learn which tones were lost when each tone is below the noise is a separate question, which the calculation leaves open |
| One coherently integrated interval, loss unknown | | Half costs 6.02 dB | None | | `[derived]` ([CALC §1.2][calc-12], Table 5) |
| DVB-SH turbo code, part of each code word erased | `R` = 1/3 | | 66.7 %; 4.77 dB | 25 % for 2.3 dB; 33.3 % for 2.7 dB; 50 % for 5.3 dB | Ideal performance in a planning table `[standard]`, not measured ([IC §6.5][ic-65]) |
| DVB-SH rule for early decoding | `R` = 1/3 | | 66.7 % | 60 % is the example at which decoding may be attempted | No margin stated `[standard]` ([IC §7.2][ic-72]) |
| DVB-SH long uniform interleaver | C/N 10 dB; rate not stated | | Not derivable | Deep shadow 25 % of the time in spells of mean 1.2 s: fulfilment 80.4 %. Deep shadow 9 % of the time in spells of mean 13 s: 89.3 % | On a model channel `[standard, simulated]`; spells `[derived]` ([FS §2.4][fs-24]) |
| DVB-SH packet code | Link rate 2/3 in every simulated case; 1/2 (OFDM) or 2/3 (TDM) is the recommended setting | | 33.3 % of bursts at rate 2/3; 50 % at rate 1/2 | 20 to 30 % of bursts in error before it; fulfilment 6.8 to 64.7 % at a span of 10 s, all at link rate 2/3 | Tree-shadowed model at 50 km/h `[standard, simulated]` ([FS §2.3][fs-23], [§2.4][fs-24]) |
| XM | `R` = 3/8 overall | | 62.5 %; 4.26 dB | About 4 s continuous, of a 4.32 s dispersal, when both satellites are otherwise available | Design value `[documentation]` ([FS §2.6][fs-26]) |
| JT65 | `R` = 0.19; margin not stated | | 81.0 %; 7.2 dB | 68 to 79 %, equal to 4.9 to 6.7 dB of energy | Designer's statement `[documentation]`; fractions `[derived]` ([FS §4.2][fs-42]) |
| FT8, nothing assumed | `R` = 0.52; 8.8 dB above threshold | 86.8 % | 47.7 %; 2.8 dB | 36 to 40 %, at the start only | One channel `[simulated]`; fractions `[derived]` ([FS §4.3][fs-43]) |
| FT8, own call sign assumed | The same | 86.8 % | 64 to 66 % | 59 to 63 %, at the start only | The same |
| Q65 | `R` = 0.21 | | 79.4 %; 6.9 dB | Not documented | `[bound]` ([FS §4.5][fs-45]) |
| WSPR; FST4W | `R` = 0.31 | | 69.1 %; 69.2 %; 5.1 dB | Not documented | `[bound]` ([FS §4.4][fs-44], [§4.6][fs-46]) |
| MSK144 | `R` = 0.70 in one frame | | 29.7 % of a frame | All but one of 208 frames, 99.5 % of a 15 s period, if that frame is above the single-frame threshold | `[documentation]`, `[derived]` ([FS §4.7][fs-47]) |
| Olivia | `R` = 0.11 | | 89.1 %; 9.6 dB | 48 % of a 2.05 s block erased, or 23 % in error | Noise-free limit `[derived]` ([FS §4.8][fs-48]) |
| MT63 | `R` = 0.11 | | 89.1 % | 25 % of the bits of a character | `[documentation]` ([FS §4.8][fs-48]) |
| ALE | `R` = 0.16 overall | | 50 % for the Golay code alone | One copy of three, 33 %; or a 16 ms burst | `[standard]`, `[derived]` ([FS §3.5][fs-35]) |
| HF serial tone; Inmarsat-C | `R` = 1/2 | | 50 %; 3.01 dB | Not documented. For HF, the fading channel costs 8 dB at 1 Hz with a 4.8 s span | `[bound]`, `[standard]`, `[derived]` ([FS §3.2][fs-32], [§5.4][fs-54]) |
| HF Appendix C | `R` = 3/4 | | 25 %; 1.25 dB | Not documented. The fading channel costs 6 to 12 dB with 8.64 s | `[bound]`, `[standard]`, `[derived]` ([FS §3.2][fs-32]) |
| LR-FHSS | `R` = 2/3 | | 33.3 %; 1.76 dB | One third of the payload, scattered, with high probability | A design aim; the paper gives no test `[documentation]` ([FS §5.9][fs-59]) |
| Link-16 | `R` = 0.48 | | 51.6 %; 3.15 dB | Not documented | `[derived]` ([FS §7.2][fs-72]) |
| Distress beacon, second generation | `R` = 0.81 in one burst | | 19.2 % of a burst | None inside a burst. By repetition, 5 of 6 bursts in the first 30 s, 83 % | `[standard, second-hand]`, `[derived]` ([FS §5.1][fs-51]) |
| Globalstar simplex | Three copies | | | 2 of 3 bursts, 67 % | Manufacturer's claim for open sky `[documentation, search-result summary only]` ([FS §5.3][fs-53]) |
| NAVTEX | Each character twice | | | 280 ms | `[documentation, second-hand]`, `[derived]` ([FS §5.5][fs-55]) |
| FLEX; POCSAG | `R` = 0.68 | | 32.3 % | 6 % of a 160 ms block; two bits | `[documentation]`, `[derived]` ([FS §5.6][fs-56]) |
| WWVB six-minute symbol | 124 sequences; 7.8 dB more energy than the one-minute frame | Any half for 3 dB | None | Any half for 3 dB as inference; 6.02 dB if integrated coherently without knowledge of the loss | `[review inference]` ([FS §5.8][fs-58]); `[derived]` ([CALC §1.2][calc-12]) |

Caps are from FS script B, except those for XM (1 − 3/8) and for the packet code at its link rates (1 − 1/2, 1 − 2/3), which are *derived here*. The energy equivalents are `10·log10(n/k)` for each code, for example `10·log10(63/13)` = 6.85 dB for Q65 and `10·log10(162/50)` = 5.11 dB for WSPR.

Reading the table:

- **No documented fielded figure exceeds its cap.** JT65 comes within 2 to 13 points of its cap and FT8 within 8 to 12, or within 1 to 7 with the call sign assumed (*derived here*, by subtraction). The review's pattern 2 names only JT65 as near its bound. The LR-FHSS statement equals its cap and is a design aim, not a test.
- **The largest cap of any code that covers a whole transmission is 81 %, which is 7.2 dB.** A margin of 13 dB asks for 95 %. No fielded code read here could give that, whatever its decoder.
- **For "any half with 3 dB" the fielded figures split three ways.** FT8's cap is below half, so no margin gives it. The DVB-SH code can lose half but pays 5.3 dB for it, not 3. JT65 can lose more than half, at a signal level its source does not state. Only the WWVB symbol is claimed at 3 dB, as an inference.
- **The energy rule and the fielded coded systems do not contradict each other.** They describe different detectors (section 10.2).
- **At 13 dB the energy rule is itself near the limit of the word code.** With five-bit labels at 32 tone positions and 95 % lost, a word of 32 tones is ambiguous in 69 % of trials and a word of 96 tones gives up a further 1.5 dB at the median; a word of 1,280 tones is within 0.3 dB `[derived]` ([CALC §5.3][calc-53]). With six-bit labels at 64 positions the word of 32 tones is ambiguous in 21 % of trials ([CALC §5.2][calc-52]). The 95.0 % of the first row holds only where enough labels survive.

## 14. What this means for interruption tolerance

This section is inference. It sets the durations found against the scales of the waveform and proposes no design. Options are discussed in a separate note.

The scales, from the [synthesis brief][synth-scales]: a tone lasts 16 ms to 1.28 s, and thousands of seconds below 9 kHz. A stripe, one tone of every word of a group, lasts 0.1 s to 9 s at width seven. A word lasts 5 s, 20 s, 123 s, 1,024 s or hours. A group of words striped together spans at most 143 s, 287 s, 573 s or 1,024 s by profile. A message is one word to about 130 words. Only fixed-frequency coded MFSK, the modem's coded waveform with many tone positions, is striped across words, over at most four to seven words, and there is no code across words ([synthesis brief, corrections][synth]).

| Fielded span, or loss designed for | Examples | Against the scales of this waveform |
|---|---|---|
| Milliseconds to 0.4 s | Paging, 0.8 to 10 ms. Link-16 slots, 7.8 ms. ALE, a 16 ms burst or a 131 ms copy. NAVTEX, 280 ms. Meteor pings, 70 to 100 ms | Shorter than a tone on the slower profiles; up to 25 tones on the fastest (*derived here*: 0.4 s / 0.016 s). Short against any word |
| 0.5 s to 10 s | HF, 0.6, 4.8 and 8.64 s. Olivia, 2 s. MT63, 3.2 and 6.4 s. Sirius and XM, 4 s. LR-FHSS, 3.7 s. Inmarsat-C, 8.64 s. The lunar optical link, 1 s. Deep-shadow spells of the DVB-SH model at 50 km/h, 0.8 to 1.2 s on average | From a stripe to a short word: the longest, 8.64 s, exceeds the shortest word of 5 s. Short against words of 20 s and more |
| 10 s to 31 s | DVB-SH, 6.4 to 31.2 s. Its packet code, recommended at about 25 s, with no gain found beyond 25 to 30 s and no result reported at those spans. The scintillation patent, 5 to 20 s. Deep-shadow spells of the model at 3 km/h, 13 to 20 s on average | Comparable with one word of 5 to 20 s. A fraction of a 123 s word. Short against a group of seven 20 s words |
| 47 s to 1,792 s | JT65, 46.8 s. WSPR, 110.6 s. Q65, up to 300 s. WWVB, 360 s. FST4W, up to 1,792 s | Comparable with one word of 123 s or 1,024 s, and with a group span. Each of these is a single code word |
| Between repeats: 5 s to 4 hours | Distress beacons, 5 to 120 s. Globalstar simplex, 5 minutes. WWVB, 30 minutes. NAVTEX, 4 hours | Comparable with a whole message and beyond: 130 words of 20.48 s last 2,662 s, 44 minutes (*derived here*: 130 × 20.48 s) |
| Outlasting any transmission | Tunnels, buildings and bridges for satellite radio | Outlasts any message. In the systems read it is answered by repeaters or a return channel, not by coding |

1. **Fielded stream interleaving speaks only to losses that are short against a word here.** The longest fielded stream span is about 30 s ([FS §11][fs-11r]). A loss of that length falls inside one word of 123 s or longer, or inside one group of 20 s words. Inside a word this waveform resembles, in structure only, the fielded systems that survive severe loss: one low-rate code word over its whole duration (*inference of this note*; no source says it). Three things limit the likeness. The tones of a coded MFSK word are in one keyed shuffle with no guaranteed separation of copies ([synthesis brief, correction 1][synth]). The energy rule holds on six conditions, and a word of few tones can become ambiguous when few survive ([CALC §1.2][calc-12], [§5.3][calc-53]). And RC records that the present layout has never been transmitted, and that the only evidence for it is synthetic, mostly with a known opening ([RC §8][rc-8]).
2. **For a loss comparable with a word or a group, the precedents are the whole-transmission codes, and what limits them is not what limits a word here.** JT65 and FT8 are limited by their caps and by synchronisation. A word here has a cap of about 94 % by count of labels, for labels of five, six or eight bits (section 10.2). For a word of few tones the calculations put the practical limit lower. With five-bit labels at 32 tone positions and 95 % lost, a word of 32 tones is ambiguous more often than not, in 69 % of trials, and a word of 96 tones gives up a further 1.5 dB at the median. With six-bit labels at 64 positions the word of 32 tones is ambiguous in 21 % of trials `[derived]` (section 10.2; [CALC §5.2][calc-52], [§5.3][calc-53]). These are geometry for random draws of the label equations with a uniformly random surviving subset, not failure rates. Short of that, the binding limits are the energy that arrived and whether the receiver can find the word. The first is the subject of the calculations. The second has no fielded precedent in what was read, because every fielded receiver reviewed is given a pattern or an epoch.
3. **For a loss comparable with a whole message of many words, fielded practice has almost nothing.** No weak-signal mode reviewed codes across transmissions. The one fielded code across separately decodable units that has published results under blockage, the DVB-SH packet code, did worse than spreading with soft decisions at the same span and rate, and better than no protection. Both findings are simulations of a framed stream whose symbols the review reads as being at high SNR when present `[review inference]` ([FS §11][fs-11r]); a C/N, 10 dB, is given for one table only.
4. **A span shorter than the loss protected nothing, in every source that reports the case** ([FS §11][fs-11r]). The calculations give the same for this waveform: beyond one group of seven words the largest single loss a 3 dB margin covers falls to 24.1 % of an 8-word message and 1.5 % of a 128-word one, and a word left with no tones is beyond any margin ([CALC §2][calc-2]). By the grades of section 1, half of a message that is longer than one group is a worst-grade loss for the group it falls on, although it is only at the edge of severe for the message.
5. **Margin and lost share are tied only where the energy arrives at one decision.** The fielded evidence for that is one inferred property of a seven-bit time symbol. Everywhere else margin was spent on something other than interruption: FT8's 8.8 dB bought 36 to 40 %, and the DVB-SH code pays 5.3 dB for a half. Whether a word of this waveform follows the energy rule in the real receiver is not something fielded practice can settle.
6. **Late entry is a recognised design case and always costs something.** DVB-SH pays up to 4 dB in simulation for its late part, and 5.3 dB to decode from that part alone. STANAG 4285 pays capacity. A block interleaver makes a receiver wait up to a block. On 26 December 2026 two receivers joined 48.7 s into a 122.88 s word, 39.6 % of it (*derived here*: 48.7/122.88), which left that word 57 of 96 tones, a loss of 2.26 dB ([CALC §2][calc-2]; [synthesis brief][synth]). FT8's simulated limit for a missing start, 36 to 40 % with 8.8 dB in hand, is of the same size. IC draws the general trade from the DVB-SH late part: spreading everything evenly serves long interruptions, and a contiguous part serves a receiver that joins late. With every word spread over a whole message, a late receiver gets a share of every word instead of all of the later words, and whether that share is enough is the margin question again `[review inference]` ([IC §7.2][ic-72]).
7. **Repetition is the only fielded answer to a loss that outlasts the span on a one-way link, and it has a price that matters for a weak signal.** Each copy must be decodable alone unless the receiver combines copies, and combining needs each copy to be found and aligned. Time on air is multiplied by the number of copies. Fixed intervals can fall into step with a periodic obstruction; the beacons randomise theirs.
8. **Interleaving matters only where the decision is sensitive to where the loss falls.** JT65's designer found his interleaver useless, because a code that rebuilds any pattern of loss up to its limit does not care about the order of its symbols. Interleaving matters for convolutional codes, majority votes and decisions taken word by word `[review inference]` ([FS §11][fs-11r]). A message decided one word at a time is of the last kind. A word decided by its total energy is, on the six conditions of the calculations, of the kind that does not depend on where the loss falls ([CALC §1.1][calc-11], [§1.2][calc-12]).
9. **The fielded costs of a long span are memory and delay, and none of the sources read prices the blind search.** DVB-SH's long class needs 64 times the memory of its short class. The optical missions needed external memory. Those are costs at megabit rates. What a receiver stores and searches at tone rates, without framing, is not quantified by any source read ([FS §11][fs-11r]).

## 15. Contradictions and doubts

Rows 1 to 13 are the review's own list, none dropped ([FS §16][fs-16]). Rows 14 to 25 were found in writing this note, and rows 26 and 27 in correcting it against an independent audit: between the two reviews, between a review and the calculations or the research brief, inside the calculations, and inside the review.

| No. | Subject | The statements | Standing |
|---:|---|---|---|
| 1 | Sirius: 4 s or 8 s | The same article gives a 4 s delay between satellite carriers and states that an 8 s overpass fade is needed to lose audio | A 4 s offset protects against a simultaneous loss of both satellites of at most 4 s. The 8 s figure is unsourced and may assume something else. The XM patent's figure is about 4 s |
| 2 | DVB-SH, penalty of the uniform-late profile | One clause gives it as below 2 dB in the tree-shadowed model and about 1.5 dB in the suburban model at 3 km/h; a later clause says the difference falls below 1 dB for both | Unresolved. See also row 15 |
| 3 | DVB-SH span | The technology table says about 10 to 15 s for the long profiles and about 300 ms for the short; the profile clause gives 6.4 to 15.6 s, 12.8 to 31.2 s and 100 to 240 ms; the receiver clause allows up to 30 s | Consistent only as ranges over modulation and guard interval |
| 4 | DVB-SH overview against DVB-SH simulation | The 2007 overview says a Class 2 receiver handles long interruptions of around 10 seconds at the physical layer. The 2008 simulations, with a span of about 10 s, show success against deep-shadow spells averaging about 1 s (50 km/h) and failure of the 90 % target against spells averaging 13 s (3 km/h, suburban) | Ten seconds is the span, not the interruption survived. The overview states no speed |
| 5 | DVB-SH pedestrian C/N | The sentence on the required C/N at 3 km/h can mean a rise to 8 or 9 dB, or by 8 or 9 dB. The first table gives 89.3 % at 10 dB for a long uniform interleaver in the same model and speed | 89.3 % is below target and does not fit the first reading unless the configurations differ; the table does not state its code rate |
| 6 | WSPR threshold | The user guide gives −31 dB; one encyclopedia article gives −28 dB in its introduction and about −34 dB in its protocol section ([Wikipedia, WSPR][src-wp-wspr]) | An earlier repository review already corrected −28 dB to −31 dB |
| 7 | MSK144 code | (128,80) in the 2017 paper, (128,90) in the current guide | The protocol was revised |
| 8 | MT63 tolerance | One description says up to 16 of the 64 bits of a character may be corrupted. A code of minimum distance 32 guarantees correction of 15 errors; with 16 a tie is possible. The encyclopedia article calls the modulation two-phase, the other description differential | Both give 3.2 s and 6.4 s at 1 kHz |
| 9 | LR-FHSS tolerance | One third of fragments lost at rate 2/3 equals the theoretical bound | It cannot be a guaranteed property of a convolutional code. The paper says with high probability and gives no test |
| 10 | MIL-STD-188-110B copy | The copy read is marked as a draft and dated 9 March 2000 | The issued standard may differ in detail |
| 11 | ALE table | The probability rows were rebuilt from extracted text in which labels and values were misaligned | Treat the row alignment as uncertain |
| 12 | With the research brief: structure | The brief says fixed-frequency profiles stripe tones across at most seven adjacent words and that there is no code across words. No fielded system in the review is built that way: each either codes across its whole transmission or repeats complete messages | An observation about precedent, not a finding about the modem. The brief's statement is itself corrected: see row 22 |
| 13 | With the research brief: aim | No fielded coded system reviewed achieves loss up to the margin in the brief's sense | Whether that is a property of the systems reviewed or a limit of what is achievable is a question for the theory reviews of this pass |
| 14 | DVB-SH, tree shadow at 50 km/h, long uniform profile (inside FS) | 80.4 % at a C/N of 10 dB in the first table; 8 dB stated as enough for 90 % with TDM; 100 % in the reference case for TDM | Cannot be reconciled from the review, which gives the C/N for the first table only and the code rate for the reference cases only |
| 15 | Price of the DVB-SH late part (FS and IC) | Slightly lower protection (the 2007 overview); up to 4 dB at the 90 % point in the suburban model at 50 km/h (FS §2.4); 5.3 dB to decode from the late half alone (IC §7.2); the smaller figures of row 2 | Different quantities: a designer's summary, a simulated whole-channel penalty and a static cost of using half the code word. The reviews do not conflict, and neither sets the figures side by side |
| 16 | DVB-SH spans and memory (FS and IC) | FS quotes the profile clause: 100 to 240 ms, 6.4 to 15.6 s, 12.8 to 31.2 s. IC quotes the receiver clause: up to 240 ms or 120 ms, and up to 30 s or 15 s, by modulation | They agree as ranges, and on 6,528 and 417,792 units, 4 and 256 Mbit and 4.86 bits per code bit. Neither reconciles the cases one by one |
| 17 | Rate of the DVB-SH packet code (inside FS) | A Reed-Solomon (255,191) code, rate 0.75 and cap 25.1 %; recommended link-layer rates of 1/2 and 2/3, and 0.40 and 0.66 in the memory table | The review does not say how the lower rates are obtained from that code |
| 18 | Longest Appendix C interleaver (inside FS) | Stated as 8.64 s; the review's script computes 8.61 s from 72 frames of 119.6 ms | A difference of 0.03 s, from rounding the frame to 0.12 s |
| 19 | WWVB long symbol (FS and CALC) | FS: any half costs 3 dB and no more. CALC Table 5: half of one coherently integrated interval costs 6.02 dB when the loss is unknown, 3.01 dB when energies of short pieces are added | FS's statement is an account of energy, as its script says. As a cost to the receiver it holds only for some ways of integrating. The source as reviewed does not state the receiver's method |
| 20 | Cost of losing half (CALC and IC) | CALC: 3.01 dB for the energy-summing word detector, 1.67 to 2.02 dB if the lost tones are known. IC: 5.3 dB for the DVB-SH rate-1/3 code in its planning table | Different detectors, so no contradiction. IC records it as a caution that the energy statement is not met by a code of moderate rate |
| 21 | Whether long interleaving is always better (IC and the user's position) | The DVB-SH guidelines say a long interleaver may worsen reception when the margin is under about 4 dB. The user's position is that incomplete interruption tolerance is never preferable | The guideline's case is a stream of code words each wanted alone. IC notes one consequence that remains for a message: a loss beyond the margin leaves nothing decodable ([IC §16][ic-16]) |
| 22 | Research brief as corrected (FS and the synthesis brief) | FS repeats the brief: fixed-frequency profiles stripe across at most seven adjacent words. The corrections: only coded MFSK stripes; the width is the smallest of a lane cap of four to seven, a cap on rounds and a history budget of 143.36 to 1,024 s; the planner's default margin is 3 dB, with 13 dB the satellite panel's; the 26 December receivers joined during the first word | The corrections do not change any fielded figure. This note uses the corrected facts in section 14 |
| 23 | The sizing rule (inside FS) | The patent extract gives the span as 3 to 10 times the mean time between fades in one sentence and 3 to 10 times the decorrelation time in others. The review's summary attributes the rule to designers in general | Two different quantities, from one patent read as a machine extract. Treat the rule as one source's account. FS §7.4 also sets beside the patent's range the DVB-SH ratio of span to mean deep-shadow dwell, 8.5 to 13, and the HF product of span and fading bandwidth, 4.8. Those are a third and a fourth quantity, and 13 is above the range. They are of the same order as the rule and do not fall inside it (section 7) |
| 24 | Cells of the comparison table without support in the review's sections (inside FS) | The Argos interval of about a minute, where the section says the range was not in the source; 16-APSK for DVB-SH; an optional return channel for the second-generation beacon; "up to 64-QAM" for Appendix C; incremental FSK for THOR; 2- or 4-FSK for FLEX; the rates 1/3 to 2/3 and the symbol repetition option of the CCSDS optical row; Band entries for Globalstar, Inmarsat-C, Iridium, paging, LR-FHSS and FST4W; 6 to 65 % for the packet code, where the section gives 6.8 to 64.7 %. The list was made by comparing the table with the sections and may not be complete | Probably the reviewer's general knowledge, like the Year column, which the review itself marks as not evidence. Not used elsewhere in this note |
| 25 | Width of a label (research brief, CALC and the synthesis brief) | The brief: ten bits give 32 eight-bit labels, 256 equations. CALC §5.1, from the code at commit `9896a34f`: a label is five equations with 32 tone positions and six with 64, in the compact coded MFSK form; other forms build their labels differently | Resolved by correction 6 of the synthesis brief, added after this note was first written: a label has eight bits only on the standard waveform, five at 32 positions and six at 64 on compact coded MFSK, and below 9 kHz ten bits reduced to five positions. The brief's statement holds for the standard waveform only. The count of section 10.2, two labels at the least, holds for the five-, six- and eight-bit forms. It does not hold below 9 kHz, where five positions carry 2.32 bits and five labels are the least (*derived here*) |
| 26 | Margin beyond the cap, and the word here (this note and CALC) | Section 10.2 gives the cap of a word here as 30 of 32 labels by count of bits. CALC §5: with five-bit labels and 95 % lost, a word of 32 tones is ambiguous in 69 % of trials and a word of 96 tones in 4.3 × 10⁻⁴; with six-bit labels the first figure is 21 % | The count is a necessary condition, not a tolerance. The geometry is for random label equations and a uniformly random surviving subset, and gives no failure rate. Both are reported in sections 10.2, 13 and 14 |
| 27 | Even spreading as the limit (CALC §3 and CALC §2) | CALC §3: spreading every word evenly over the whole message delivers exactly the limit, the probability that the message as a whole kept enough energy, in every case computed. CALC §2, Table E: for 96 tones of 1.28 s under each of four repeated gates, the worst word needs more margin when striped than when sent on its own, 0.2 to 1.8 dB more in the present groups and 0.2 to 1.1 dB more in a whole-message layout | No conflict, and CALC says so. The first is true by construction: that model spreads a word perfectly evenly in continuous time. The second counts whole tones in a layout, at the worst phase. Section 10.1 quotes the first with that limit stated. The layouts themselves are the subject of note 85 |

## 16. What this note does not establish

From the review's closing section, in full ([FS §13][fs-13]):

- **Measured field performance under long interruption, for any system.** The DVB-SH figures are simulations on a model channel. The amateur-mode figures are the authors' simulations and statements. The satellite-radio, beacon and Globalstar figures are design values or claims.
- **Any distribution of fade or blockage durations.** The durations in section 2.4 are means derived from a model at S-band and 40° elevation.
- **That any figure transfers** to 145 MHz, 435 MHz, HF or lower, to a low-orbit pass, to a handheld station, or to a signal below the noise in each tone.
- **The interleaver spans of STANAG 4285, the performance requirement of STANAG 4415, the wideband HF standards, the Link-16 interleaver, the MILSTAR waveform, or the Iridium paging margin.**
- **What ratio of span to decorrelation time the Defense Nuclear Agency literature requires for noncoherent M-ary FSK, or how it treats the slow-fading limit.** Those reports were not opened.
- **Failure rates of fountain codes for very small source blocks.**
- **Any comparison of decoders or of computing cost, or any design for the modem.**

Added by this note:

- **The soft-value width of DVB-SH receivers** beyond the derived 4.86 bits per code bit, and how a DVB-SH receiver synchronises its de-interleaver. The second was left to a later release of the guidelines ([IC §7.1][ic-71], [§7.2][ic-72]).
- **The current DVB-SH guidelines.** Edition 1.1.1 of 2008 was read. The current edition 1.3.1 exceeded the fetch limit and may have amended the tables.
- **That the real receiver follows the energy rule.** The rule is exact for plain addition of energies with timing and frequency known. The comparisons of section 13 set documents against a model, not against the modem ([CALC, last section][calc-not]).
- **That the absence of a fielded precedent means the target cannot be met,** or that it can. Precedent shows what was built, for other purposes.
- **That either direct comparison of section 10 transfers** to a signal whose single tones are below the noise.
- **How the keyed word code behaves in the receiver.** The cap of section 10.2 counts bits. The calculation quoted beside it gives geometry for the compact coded MFSK form, with five-bit labels at 32 positions or six-bit labels at 64 and with its equations drawn at random, not failure probabilities. The long-hold, hopped and sub-9 kHz forms build their labels differently and are not modelled ([CALC §5.4][calc-54]).
- **What two earlier repository reviews say.** The review names an earlier review of codes and interleaving and one of the FT8 and Q65 designs as related and did not re-examine them ([FS §12][fs-12]).

## 17. Open questions

Questions the evidence leaves open:

1. Is the absence of a coded system that tolerates loss up to its margin a property of the systems reviewed, or a limit of what is achievable ([FS §16][fs-16])?
2. Does the advantage of soft information kept across the span over a packet erasure code hold when single tones are below the noise ([FS §11][fs-11r])?
3. What does it cost a receiver to search for an interleaved signal that has no framing? No precedent was found.
4. What does a long span cost in memory at tone rates, where the stored quantity is energy per tone over a search space?
5. What do field trials of DVB-SH or other S-band systems show for measured outages? None was found, and no search was made for them.
6. Does the pedestrian C/N in DVB-SH rise to 8 or 9 dB, or by that much (section 15, row 5), and which configuration gives 80.4 % in tree shadow (row 14)?
7. How does a real receiver of the WWVB long symbol integrate, and what does half a symbol cost it (row 19)?
8. Has spin fading or polarisation fading been reported to defeat weak-signal modes on amateur satellites? The one search found no account.

Searches the review did not run ([FS §14][fs-14s]). Fourteen were run. Not run:

- DVB-SH or S-band field trials with measured outage statistics.
- 3GPP multimedia broadcast (TS 26.346) and DVB-H file delivery: Raptor performance against source block size.
- CCSDS erasure-correcting codes and long erasure codes for space links.
- The texts of STANAG 4285, 4415 and 5069; MIL-STD-188-110C and 110D.
- Argos and Kinéis transmission parameters; the repetition rules of the Inmarsat broadcast service.
- JS8 documentation; DominoEX; Contestia; FSQ.
- Building-penetration margins of paging; ReFLEX.
- Dana, and Bogusch, Guigliano and Knepp, by author.
- Analyses of deep-space optical interleavers by Moision and colleagues.
- Reports of spin fading or polarisation fading defeating weak-signal modes on amateur satellites.

Documents named but not obtained ([FS §15][fs-15]):

- ETSI TS 102 584 V1.3.1, the current guidelines: the file exceeded the fetch size limit. V1.1.1 of 2008 was read instead; it warns that its own Table 6.11 will be amended.
- ETSI TS 102 772, the MPE-IFEC specification.
- Cospas-Sarsat specifications T.001 and T.018: known only through a slide set, a Recommendation of the International Telecommunication Union that refers to them, an encyclopedia article and a search summary.
- The Globalstar STX3 user manual: three addresses refused; search summary only.
- Strater, DNA-TR-91-33 (document ADA243154 of DTIC, the United States Defense Technical Information Center): access refused; search summary only.
- Bogusch, Guigliano and Knepp; Dana: not found by the one search made.
- Koromilas; Lekkakos; Kao: Naval Postgraduate School theses on the Link-16 waveform (DTIC ADA508987 and ADA488647); search summary only.
- The texts of STANAG 4285, 4415, 4539 and 5069; MIL-STD-188-110C and 110D.
- Iridium system papers giving link margins; a memorandum of the Defence Research Establishment Ottawa on Iridium paging (DTIC ADA371293); Iridium module manuals; a manual of the International Civil Aviation Organization on Iridium aeronautical service. Search summaries only, or address not found.
- CCSDS 131.5-O-1, erasure-correcting codes: address not found.
- 3GPP TS 26.346.
- A paper of the optics society SPIE on forward error correction and interleaving for laser communication terminals: a publisher address containing 10.1117/12.2607413 appeared in search results, and the page returned no text.
- JS8Call documentation.
- A manufacturer's slide set on wideband HF interleavers: the address returned "not found"; search summary only ([FS §12][fs-12]).

Figures recalled by the reviewer and not verified in this pass ([FS §15][fs-15]):

- STANAG 4285 interleavers of 0.853 s and 10.24 s.
- The proceedings and year of the Jorgenson and Moreland paper, believed to be a NATO research meeting of 1999.
- Optical fades of the order of milliseconds.
- The frame structure of JS8.
- A paging margin for Iridium far above its voice margin.

[fs]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md
[fs-out]: reviews/scripts/review-fielded-systems-interleaving-and-interruption-practice.out.txt
[fs-11]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#11-terms
[fs-14]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#14-summary-of-findings
[fs-21]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#21-dvb-sh-what-the-waveform-standard-specifies
[fs-22]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#22-dvb-sh-profiles-spans-and-receiver-memory
[fs-23]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#23-dvb-sh-the-link-layer-code-mpe-ifec
[fs-24]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#24-dvb-sh-the-channel-model-and-the-published-performance
[fs-25]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#25-dvb-sh-limits-of-this-precedent
[fs-26]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#26-sirius-and-xm-satellite-radio
[fs-31]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#31-mil-std-188-110b-serial-tone-interleaver-lengths
[fs-32]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#32-what-the-long-interleaver-is-required-to-achieve
[fs-33]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#33-the-designers-reasoning
[fs-34]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#34-stanag-4285-4415-4539-and-5069-what-was-obtained
[fs-35]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#35-automatic-link-establishment-mil-std-188-141b
[fs-41]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#41-parameters-of-the-wsjt-x-modes
[fs-42]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#42-jt65
[fs-43]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#43-ft8-and-ft4
[fs-44]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#44-wspr-jt9-and-jt4
[fs-45]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#45-q65
[fs-46]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#46-fst4-and-fst4w
[fs-47]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#47-msk144-and-fsk441-meteor-scatter
[fs-48]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#48-keyboard-modes-olivia-mt63-thor-mfsk16-js8
[fs-49]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#49-reports-of-these-modes-through-linear-transponder-satellites
[fs-51]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#51-cospas-sarsat-406-mhz-distress-beacons
[fs-52]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#52-argos
[fs-53]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#53-globalstar-simplex-spot
[fs-54]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#54-inmarsat-c-and-enhanced-group-call
[fs-55]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#55-navtex-and-sitor-b
[fs-56]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#56-pocsag-and-flex-paging
[fs-57]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#57-iridium-ring-alert-and-paging
[fs-58]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#58-wwvb-phase-modulated-time-code
[fs-59]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#59-lorawan-lr-fhss
[fs-61]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#61-mpe-fec-and-mpe-ifec
[fs-62]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#62-raptor-and-raptorq
[fs-63]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#63-ccsds-erasure-correcting-codes
[fs-71]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#71-interleaver-span-against-decorrelation-time
[fs-72]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#72-link-16
[fs-73]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#73-milstar-low-data-rate
[fs-74]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#74-the-slow-fading-limit
[fs-8]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#8-very-long-interleavers-for-atmospheric-fades-in-optical-links
[fs-9]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#9-comparison-table
[fs-10]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#10-design-patterns-that-recur-and-their-documented-weaknesses
[fs-11r]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#11-what-this-evidence-favours-or-rules-out-here-review-inference
[fs-12]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#12-sources-and-reading-status
[fs-13]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#13-what-this-review-does-not-establish
[fs-14s]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#14-searches-not-run
[fs-15]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#15-sources-named-but-not-opened
[fs-16]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md#16-contradictions-and-doubts
[ic]: reviews/review-interleaver-constructions-and-receiver-computation.md
[ic-65]: reviews/review-interleaver-constructions-and-receiver-computation.md#65-interleaving-as-averaging-and-what-an-erasure-costs-a-real-code
[ic-71]: reviews/review-interleaver-constructions-and-receiver-computation.md#71-dvb-sh-receiver-classes
[ic-72]: reviews/review-interleaver-constructions-and-receiver-computation.md#72-late-entry-the-uniform-late-profile
[ic-16]: reviews/review-interleaver-constructions-and-receiver-computation.md#16-contradictions-and-doubts
[rc-8]: reviews/review-repository-interleaving-and-field-evidence.md#8-what-this-review-does-not-establish
[calc]: calc/README.md
[calc-11]: calc/README.md#11-statement
[calc-12]: calc/README.md#12-conditions
[calc-13]: calc/README.md#13-results
[calc-2]: calc/README.md#2-retained-energy-of-the-worst-word-by-layout
[calc-3]: calc/README.md#3-delivery-through-random-obstruction
[calc-43]: calc/README.md#43-a-few-parity-words-across-the-message
[calc-51]: calc/README.md#51-model
[calc-52]: calc/README.md#52-results
[calc-53]: calc/README.md#53-what-follows
[calc-54]: calc/README.md#54-limits
[calc-not]: calc/README.md#what-these-calculations-do-not-establish
[brief]: reviews/research-brief.md
[synth]: reviews/synthesis-brief.md#corrections-to-the-research-brief
[synth-scales]: reviews/synthesis-brief.md#scales-of-the-layout-for-the-closing-section-of-each-note
[n60]: 60-situations-moderate-to-worst.md
[src-en302583]: https://www.etsi.org/deliver/etsi_en/302500_302599/302583/01.02.01_60/en_302583v010201p.pdf
[src-ts102584]: https://www.etsi.org/deliver/etsi_ts/102500_102599/102584/01.01.01_60/ts_102584v010101p.pdf
[src-kelley]: https://tech.ebu.ch/docs/techreview/trev_311-dvb_sh.pdf
[src-wp-dvbsh]: https://en.wikipedia.org/wiki/DVB-SH
[src-marko]: https://patents.google.com/patent/US6229824
[src-wp-sirius]: https://en.wikipedia.org/wiki/Sirius_Satellite_Radio
[src-wp-xm]: https://en.wikipedia.org/wiki/XM_Satellite_Radio
[src-110b]: http://hflink.com/standards/MIL_STD_188_110B.pdf
[src-jorgenson]: http://hflink.com/standards/HF_modems_explained_stanag.pdf
[src-141b]: http://hflink.com/standards/ALE_standard_188_141B.pdf
[src-sigid-4285]: https://sigidwiki.com/wiki/STANAG_4285
[src-sigid-4415]: https://www.sigidwiki.com/wiki/STANAG_4415
[src-wsjtx]: https://sourceforge.net/p/wsjt/wsjtx/ci/master/tree/doc/user_guide/en/protocols.adoc
[src-jt65]: https://wsjt.sourceforge.io/JT65.pdf
[src-ft8]: https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf
[src-q65]: https://wsjt.sourceforge.io/Q65_Quick_Start.pdf
[src-fst4]: https://wsjt.sourceforge.io/FST4_Quick_Start.pdf
[src-msk144]: https://wsjt.sourceforge.io/MSK144_Protocol_QEX.pdf
[src-arrl-mt63]: https://www.arrl.org/mt-63
[src-arrl-olivia]: https://www.arrl.org/olivia
[src-wp-olivia]: https://en.wikipedia.org/wiki/Olivia_MFSK
[src-mfsk16]: https://www.qsl.net/zl1bpu/MFSK/M16.htm
[src-thor]: https://raw.githubusercontent.com/w1hkj/fldigi/master/src/thor/thor.cxx
[src-wp-wspr]: https://en.wikipedia.org/wiki/WSPR_(amateur_radio_software)
[src-beumer]: https://www.flexradio.com/wp-content/uploads/assets/The-AMSAT-Journal-May-June-2020-FT4.pdf
[src-hoffman]: https://www.sarsat.noaa.gov/wp-content/uploads/2021/08/BMW-2017-SGB-T018-Changes_Hoffman.pdf
[src-wp-epirb]: https://en.wikipedia.org/wiki/Emergency_position-indicating_radiobeacon
[src-wp-argos]: https://en.wikipedia.org/wiki/Argos_(satellite_system)
[src-stx3]: https://www.globalstar.com/en-ca/products/iot/stx3
[src-wavecom]: https://cartoonman.github.io/WAVECOM/wavecomhtm/satctdmsatctdmasatcegc.htm
[src-wp-navtex]: https://en.wikipedia.org/wiki/NAVTEX
[src-wp-sitor]: https://en.wikipedia.org/wiki/SITOR
[src-wp-pocsag]: https://en.wikipedia.org/wiki/Radio-paging_code_No._1
[src-wp-flex]: https://en.wikipedia.org/wiki/FLEX_(protocol)
[src-gr-flex]: https://gnuradio.org/cgit/gnuradio.git/plain/gr-pager/lib/pager_flex_deinterleave.cc?id=77ea309
[src-wp-iridium]: https://en.wikipedia.org/wiki/Iridium_satellite_constellation
[src-lowe]: https://www.nist.gov/system/files/documents/2017/05/09/NIST-Enhanced-WWVB-Broadcast-Format-1_01-2013-11-06.pdf
[src-boquet]: https://arxiv.org/abs/2010.00491
[src-rfc5053]: https://www.rfc-editor.org/rfc/rfc5053.txt
[src-rfc6330]: https://www.rfc-editor.org/rfc/rfc6330.txt
[src-raptorq]: https://www.qualcomm.com/media/documents/files/raptorq-technical-overview.pdf
[src-ross]: https://patents.google.com/patent/US4901319
[src-strater]: https://apps.dtic.mil/sti/pdfs/ADA243154.pdf
[src-wp-jtids]: https://en.wikipedia.org/wiki/Joint_Tactical_Information_Distribution_System
[src-wp-milstar]: https://en.wikipedia.org/wiki/Milstar
[src-ccsds142]: https://ccsds.org/Pubs/142x0b1.pdf
[src-llcs]: https://archive.ll.mit.edu/publications/technotes/LLCS.html
[src-downey]: https://ntrs.nasa.gov/citations/20210026504
