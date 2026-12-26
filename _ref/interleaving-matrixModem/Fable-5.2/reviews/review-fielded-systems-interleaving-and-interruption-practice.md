# Fielded systems: how deployed one-way and weak-signal links are built to survive interruption

26 December 2026 · evidence review for the interleaving research pass ·
research only: no modem code, interface or planner value is changed

This review follows the [research brief](research-brief.md). It reports what
deployed systems do about interruptions that last a large part of a
transmission, with their numbers, and where they do not protect against long
interruptions at all. Its purpose is precedent and the limits of that
precedent. It does not design the modem. Arithmetic is in
[`scripts/review-fielded-systems-interleaving-and-interruption-practice.py`](scripts/review-fielded-systems-interleaving-and-interruption-practice.py)
with output in
[`scripts/review-fielded-systems-interleaving-and-interruption-practice.out.txt`](scripts/review-fielded-systems-interleaving-and-interruption-practice.out.txt);
"script A" to "script H" below name its sections.

## 1 Scope, method and summary

### 1.1 Terms

- **Interleaver**: a fixed reordering of coded symbols before transmission,
  so that a loss which is contiguous in time is scattered over the code word
  after the receiver undoes the reordering. A **block interleaver** reorders
  inside one block; a **convolutional interleaver** is a set of delay lines of
  different lengths that runs continuously.
- **Span**: the time between the earliest and the latest transmitted symbol
  that belong to one code word. A contiguous loss longer than the span removes
  whole code words whatever the code.
- **Erasure**: a symbol the receiver knows it did not get. **Erasure code**: a
  code used to rebuild missing packets or symbols from the ones that arrived.
- **Code rate** `R = k/n`: information symbols over transmitted symbols. No
  code can rebuild more than a fraction `1 − R` of its symbols `[bound]`; a
  maximum-distance-separable code such as Reed-Solomon reaches that bound
  when the missing positions are known and the rest are error-free.
- **Return channel**: any path by which the receiver can ask for a repeat.
- **Time diversity**: sending the same information at two or more separated
  times.

### 1.2 How the sources were read

Three reading states are used, because they are not equally reliable.

- **opened (text read)**: the document was fetched, converted to text, and
  the cited clauses or passages were read by the reviewer.
- **opened (machine extract)**: the page was fetched and a summarising tool
  returned the passages asked for. Numbers were taken only where the tool
  quoted them; a figure that the tool said was absent is reported as absent.
- **search-result summary only**, **second-hand**, **not opened**: as named.

Section 12 gives the state of every source. Figures recalled by the reviewer
without a source opened in this pass are marked "recalled, not verified" and
appear again in section 15.

### 1.3 Labels

Every figure carries one of the brief's labels. `[standard]` is a published
specification; where a standard reports its own simulations the label is
`[standard, simulated]`. `[documentation]` is a designer's or operator's own
description. `[derived]` is this review's arithmetic from stated inputs.

### 1.4 Summary of findings

1. **The one broadcast system designed around multi-second blockage, DVB-SH,
   needed a span of about 10 s and 64 times the receiver memory, and still
   failed its own quality target for a pedestrian.** A short (about 0.2 s)
   interleaver gave 0.0 % fulfilment of the quality criterion in the
   tree-shadowed model at 50 km/h, the 10 s uniform interleaver 80.4 %
   `[standard, simulated]` (section 2.4). At 3 km/h the same 10 s span is
   shorter than one deep-shadow episode of the model (ratio 0.5 to 0.8
   `[derived]`), and every configuration stayed below the 90 % target
   `[standard, simulated]`.
2. **In the same standard, a long interleaver with soft decisions at the
   physical layer beat an erasure code over packets of the same span**:
   100 % against 13 % fulfilment for one pair of configurations at equal
   total code rate `[standard, simulated]` (section 2.4).
3. **The fielded weak-signal modes that tolerate the largest lost fraction
   are those whose single code word covers the whole transmission at a low
   rate.** JT65 (Reed-Solomon (63,12), rate 0.19) is documented to decode
   from 10 to 15 s of a 46.8 s transmission `[documentation]`, which is a
   loss of 68 to 79 % and sits just inside the code bound of 81 %
   `[derived]`. Its designer states that its symbol interleaver adds nothing
   to that (section 4.2).
4. **Margin does not buy interruption tolerance beyond `1 − R`.** FT8
   (rate 0.52, no interleaver) at about 9 dB above its threshold decodes
   only when no more than the first 4.5 to 5 s of 12.64 s is missing
   (36 to 40 %) `[simulated]`; 9 dB of pure energy margin would cover 87 %
   `[derived]` (section 4.3).
5. **Most one-way systems do not protect against a long interruption inside
   one transmission at all.** They send short self-contained bursts and
   repeat them: 406 MHz distress beacons, Argos, Globalstar simplex, NAVTEX,
   paging, MSK144. A burst that is cut is lost; the message survives because
   another copy is sent later. The device has no way to know whether any
   copy arrived `[documentation]` (section 5).
6. **Designers size an interleaver at 3 to 10 times the fade decorrelation
   time**, and say that less than 3 gives little and more than 10 gives
   little more `[documentation]` (section 7.1). No source read here claims a
   remedy by interleaving for a fade longer than the span; the remedies used
   are repeats, a second path, or a return channel.
7. **No system in this review has what the brief describes**: an unframed,
   blind-acquired, one-way message for which any loss up to an operator
   margin is tolerated. The nearest precedents are finding 3, the long
   correlated symbols of the WWVB time code (section 5.8), and receiver-side
   averaging of repeated transmissions (sections 4.2, 4.5).

## 2 Satellite broadcast to mobiles, designed for blockage

### 2.1 DVB-SH: what the waveform standard specifies

DVB-SH ("satellite services to handheld devices below 3 GHz") is a hybrid
satellite and terrestrial broadcast standard for S-band near 2.2 GHz, first
published by ETSI in March 2008 `[standard]` (EN 302 583, history clause).
The physical-layer code is the 3GPP2 turbo code with an input block of
12,282 bits and rates 1/5, 2/9, 1/4, 2/7, 1/3, 2/5, 1/2 and 2/3 `[standard]`
(EN 302 583 clause 5.3, Table 5.2). The channel interleaver has two stages
`[standard]` (clause 5.4):

- a bit-wise block interleaver inside each turbo code word, followed by
  puncturing into interleaving units of 126 bits;
- a **convolutional time interleaver with exactly 48 branches**, each a
  first-in-first-out register of 126-bit units, whose branch delays are
  signalled to the receiver. The branches may be divided into a "late part"
  with small delays and one or more "non-late" slices with large delays.

The standard states that the interleavers are there against short-term
fading and medium-term shadowing and blockage in terrestrial and satellite
channels (clause 5.4.1). The span in seconds is not in the waveform
standard; it depends on the modulation and is given in the guidelines.

### 2.2 DVB-SH: profiles, spans and receiver memory

From the implementation guidelines (TS 102 584 V1.1.1, clause 7.2.3 and
clause 10.2) `[standard]`:

| Profile | Receiver class | Span | Memory |
|---|---|---|---|
| Short uniform | Class 1 | 100 ms (5 MHz, guard 1/32, 16QAM) to 240 ms (5 MHz, guard 1/4, QPSK) | 6,528 units of 126 bits, "approx. 4 Mbit" |
| Long uniform | Class 2 | 6.4 s to 15.6 s (same two cases) | 417,792 units, 256 Mbit |
| Long uniform-late | Class 2 | 12.8 s to 31.2 s | same |

- The reference configurations simulated in the annex use 211 ms (Class 1),
  11 s uniform, and 10 s plus a 215 ms late part (Class 2) `[standard]`
  (Tables A.1, A.2).
- The **uniform-late** profile sends part of each code word with almost no
  delay (in one simulated example, half of the interleaver paths lie
  within 200 ms of a 10 s span) so that a receiver that has just tuned in,
  or has just come out of a blockage, can decode from the late part alone
  in good conditions without waiting a full span; it also lets Class 1 and
  Class 2 receivers share a network `[standard]` (clauses 7.2.3, A.12.1,
  A.12.3).
- Memory: 417,792 × 126 = 52.6 Mbit of code bits for 256 Mbit of memory,
  4.86 stored bits per code bit; Class 2 is 64 times Class 1 `[derived]`
  (script D). The guidelines note that the convolutional form "typically
  halves" the memory compared with a block interleaver of the same span
  `[standard]` (paraphrased, clause 10.2).
- Class 1 was sized so that a receiver could reuse the memory of the older
  DVB-H link-layer decoder `[standard]` (clause 10.2).

The designers' statement of intent, from a 2007 overview written by two
engineers of companies that took part in the standard `[documentation]`
(Kelley and Rigal 2007, section on receiver classes and the features
table):

- the typical problem is long interruption of the line of sight by
  buildings and bridges;
- a Class 1 receiver copes with rather short interruptions at the physical
  layer and handles long ones with link-layer redundancy;
- a Class 2 receiver handles long interruptions "(around 10 seconds)"
  directly at the physical layer, by means of a large memory;
- interleaver lengths of several seconds are supported so that blockages of
  some seconds are handled at the physical layer;
- the non-uniform profile trades a slightly lower protection for a tune-in
  time of about 1 s.

"Around 10 seconds" is the span of the interleaver. The simulations in
section 2.4 show what interruption that span actually covered.

### 2.3 DVB-SH: the link-layer code MPE-IFEC

For Class 1 receivers the long protection is moved above the physical
layer. MPE-IFEC ("inter-burst forward error correction") is a Reed-Solomon
(255,191) code applied by a sliding scheme over several time-slice bursts:
each burst is split over `B` parallel encoding matrices and the parity is
spread over `S` later bursts, so the span is `B + S` bursts; the guidelines'
examples use one burst per second `[standard]` (TS 102 584 clause 6.2).

- The guidelines' reason: without terrestrial repeaters, outages of several
  seconds "may be quite frequent", in particular from blockage, and they
  exceed the several milliseconds of DVB-T interleaving or the several
  hundred milliseconds of the older per-burst MPE-FEC `[standard]`
  (paraphrased apart from four words, clause 6.1).
- Recommended Class 1 configuration: `B + S = 25` (about 25 s) with
  link-layer rate 1/2 (OFDM) or 2/3 (TDM) `[standard]` (Table 6.11, which
  the document says will be amended). For the tree-shadowed model at
  50 km/h the useful interleaving duration has an asymptote of about 25 to
  30 s, beyond which a longer duration brings no help `[standard,
  simulated]` (clause 6.2.5.1.1).
- Memory for a 250 kbit/s stream: 5 Mbit (suburban model, `B + S = 10`,
  rate 0.66) to 13 Mbit (tree-shadowed model, 16QAM, `B + S = 25`, rate
  0.40) `[standard]` (Table 6.12).
- Before the link-layer code, 20 to 30 % of bursts are in error in the worst
  tree-shadowed cases and 8 % in the suburban model `[standard, simulated]`
  (clause 6.2.5.2).

### 2.4 DVB-SH: the channel model and the published performance

All performance figures in the guidelines are **simulations**, not field
measurements. The satellite channel is the three-state Markov model of
Pérez-Fontán and others with parameters for **S-band at 40° elevation**; the
guidelines say the values are a starting point for comparing waveforms, not
universal `[standard]` (clause A.7.2). The states and this review's reading
of their durations `[derived]` (script D; assumption: the state is redrawn
every "frame" length with the tabulated self-transition probability):

| Environment | State | Share of time | Mean level | Mean dwell | At 50 km/h | At 3 km/h |
|---|---|---|---|---|---|---|
| Intermediate tree shadow | line of sight | 0.39 | −0.4 dB | 22.4 m | 1.6 s | 27 s |
| | shadowing | 0.36 | −8.2 dB | 23.1 m | 1.7 s | 28 s |
| | deep shadow | 0.25 | −17.0 dB | 16.4 m | 1.2 s | 20 s |
| Suburban | line of sight | 0.45 | −1.0 dB | 28.5 m | 2.1 s | 34 s |
| | shadowing | 0.45 | −3.7 dB | 18.5 m | 1.3 s | 22 s |
| | deep shadow | 0.09 | −15.0 dB | 10.6 m | 0.8 s | 13 s |

Shares and levels are `[standard, modelled]` (Tables A.11, A.12); dwell
times are `[derived]`. These are means of a geometric distribution; the
model does not give a measured distribution of durations.

The quality criterion is "ESR5(20) fulfilment": the share of 20 s windows
that contain at most one errored second `[standard]` (clause A.8). The
target is 90 %.

**Same C/N of 10 dB, four schemes** `[standard, simulated]` (Table A.23 in
clause A.11.1.2, TDM waveform, ideal channel estimation; the table does not
state the code rate of each row):

| Case | Short interleaver | Non-uniform long | Uniform long | Short + link-layer code |
|---|---|---|---|---|
| Suburban, 3 km/h | 45.6 % | 88.5 % | 89.3 % | 87.6 % |
| Tree shadow, 50 km/h | 0.0 % | 25.2 % | 80.4 % | 19.5 % |

**Reference cases, about 10 s of total span in every row** `[standard,
simulated]` (Tables A.26 to A.28). "S" is the short physical interleaver
with MPE-IFEC, "U" uniform long, "UL" uniform-late:

| Scenario | Waveform, physical / link rate | S + IFEC | U | UL |
|---|---|---|---|---|
| Suburban 50 km/h | OFDM QPSK, 1/2 × 2/3 against 1/3 | 89.7 % | 100 % | 100 % |
| Tree shadow 50 km/h | OFDM QPSK, 1/2 × 2/3 against 1/3 | 13.3 % | 100 % | 99 % |
| Tree shadow 50 km/h | OFDM 16QAM, 1/4 × 2/3 against 1/5 | 6.8 % | 95.5 % | 86.0 % |
| Tree shadow 50 km/h | TDM QPSK, 1/2 × 2/3 against 1/3 | 64.7 % | 100 % | 100 % |
| Suburban 3 km/h, handheld | OFDM QPSK 1/3 | not given | 84 % | 75 % |
| Suburban 3 km/h, handheld | TDM QPSK, 1/2 × 2/3 against 1/3 | 62.1 % | 88.0 % | 86.9 % |

The guidelines' own conclusions `[standard, simulated]` (clause A.12.2):

- A 10 s link-layer code gives insufficient protection in the tree-shadowed
  model; Class 1 with MPE-IFEC "most likely" needs more than 10 s.
- At equal constraints, long physical-layer interleaving performs better
  than the split of short physical interleaving plus link-layer code.
- Required C/N for 90 % fulfilment with the uniform long profile: below 5 dB
  (OFDM) and below 4 dB (TDM) in the suburban model at 50 km/h, which is 7
  to 8 dB below the reference setting; 9 dB and 8 dB in the tree-shadowed
  model at 50 km/h.
- **Suburban model at 3 km/h**: starting from reference values of 5.1 dB
  (OFDM) and 6.2 dB (TDM), the required C/N "is increased between 8 dB and
  9 dB" (clause A.12.2.3.5). The sentence can be read as "to 8 or 9 dB" or
  as "by 8 or 9 dB"; the figures it refers to were not legible in the text
  extract. On the first reading a pedestrian needs about 4 dB more than a
  vehicle in the same environment, on the second 9 to 11 dB more
  `[derived]`. Table A.23 (89.3 % at 10 dB) fits the second reading better;
  see section 16.
- For handheld reception at 3 km/h every configuration is below the 90 %
  target; the guidelines name longer interleavers or more link margin as the
  remedies.
- The uniform-late profile costs up to 4 dB against the uniform profile at
  the 90 % point in the suburban model at 50 km/h.
- MPE-IFEC on top of a long physical interleaver is "not recommended, but
  not strictly forbidden" (clause 7.2.3.3.4).

**Ratio of span to fade** `[derived]` (script D). A 10 s span divided by the
mean deep-shadow dwell is 8.5 (tree shadow) and 13 (suburban) at 50 km/h,
and 0.5 and 0.8 at 3 km/h. In 10 s a pedestrian covers 8.3 m, about one
state of the model; a vehicle covers 139 m. The simulated failure at 3 km/h
coincides with the span falling below one fade.

### 2.5 DVB-SH: limits of this precedent

- Frequency and geometry: S-band (2.2 GHz), 40° elevation, a
  geostationary-class satellite, a model fitted to vehicle measurements.
  Nothing here is a statement about 145 MHz, 435 MHz or a low-orbit pass.
- The system did not rely on interleaving for long blockage. Urban and
  indoor coverage was to come from terrestrial repeaters `[documentation]`
  (Kelley and Rigal 2007).
- It is a continuous stream with framing, pilots and a signalling channel
  that tells the receiver the interleaver profile.
- No field-trial performance was found in this pass. The standard had few
  deployments: one satellite in 2008, a second S-band payload that suffered
  an anomaly in 2009, and a 2016 statement by the DVB project that it was a
  commercial failure `[documentation, second-hand]` (Wikipedia, DVB-SH).

### 2.6 Sirius and XM satellite radio

Both are S-band (2.3 GHz) audio broadcast systems to vehicles in service
from 2001.

- **Sirius**: the two active satellites carry the same content with an
  intentional delay of four seconds between the two carriers, and the
  receiver buffers four seconds of one of them in 16 MB of memory; the code
  is concatenated Reed-Solomon and inner error correction `[documentation,
  second-hand]` (Wikipedia, Sirius Satellite Radio; the section is flagged
  there as needing citations). The same article states that an overpass
  fade of 8 s is needed before audio is lost; that figure is not sourced
  and exceeds the 4 s delay, see section 16.
- **XM**: a patent assigned to XM Satellite Radio describes a rate-1/3,
  constraint-length-7 convolutional code punctured to rate 3/8 overall, with
  the surviving bits divided between two satellite channels (rate 3/4 on
  each alone), a Reed-Solomon (255,223) outer code given as an example,
  frames of 432 ms, symbols dispersed over 10 frames against large-scale
  fading, and a design that tolerates a continuous blockage of about 4 s
  when both channels are otherwise available `[documentation]` (Marko, US
  6,229,824, filed 1999). Ten frames are 4.32 s `[derived]`.
- **Longer blockage is handled by terrestrial repeaters**, not by coding:
  about 800 sites in the United States for XM (1,000 when the service
  began), 20 or more in a typical city, to cover blockage by buildings,
  tunnels and bridges `[documentation, second-hand]` (Wikipedia, XM
  Satellite Radio). Sirius likewise used terrestrial repeaters on the same
  frequency.

Limits: these are vehicle systems at 2.3 GHz with high-elevation satellites
(Sirius used inclined elliptical orbits for elevation). The 4 s figure is a
design value for overpasses at road speed, not a measured outage
distribution. No published measured availability was obtained in this pass.

## 3 HF data standards

### 3.1 MIL-STD-188-110B serial tone: interleaver lengths

Read from a draft of MIL-STD-188-110B dated 9 March 2000 (superseding
110A of 1991). The serial-tone waveform sends 2,400 symbols per second of
8-phase-shift keying in 3 kHz, with a rate-1/2, constraint-length-7
convolutional code (in fixed-frequency operation the coded pairs are
repeated to give rates 1/4 and 1/8 at 300 and 150 bit/s) `[standard]`
(clauses 5.3.2.3.3, 5.3.2.3.4).

- The interleaver is a **block (matrix) interleaver** with three settings:
  zero, short **0.6 s** and long **4.8 s**; the sync preamble lasts 0.6 s or
  4.8 s to match `[standard]` (clauses 5.3.2.3.4, 5.3.2.2.1). The matrix
  dimensions of Table X reproduce those times at every rate: for example
  40 × 576 bits at 4,800 coded bit/s, and 20 × 36 bits at 150 coded bit/s
  for 75 bit/s `[derived]` (script E).
- The interleaver is bypassed at 4,800 bit/s (uncoded) `[standard]`.
- **75 bit/s** uses no known probe symbols and no repeat coding: every pair
  of coded bits selects one of four orthogonal sequences of 32 symbols
  `[standard]` (clause 5.3.2.3.7.1.1).
- **Late entry at 75 bit/s.** One set of 32 symbols in every 45 (short) or
  360 (long) uses an alternative mapping, placed at the interleaver block
  boundary. The standard requires the receiver to use this to synchronise
  without a preamble and to determine the rate and mode `[standard]` (same
  clause). The block boundary is therefore marked in the data itself, once
  per interleaver block.
- An optional "robust" mode uses this 75 bit/s waveform and must meet the
  performance requirements of STANAG 4415 `[standard]` (clauses 5.3.1.3,
  5.3.4).
- **Appendix C** (3,200 to 9,600 bit/s; the reviewer understands this to be
  the waveform of STANAG 4539, which the appendix text read does not say)
  has six block-interleaver lengths of 1, 3, 9, 18, 36 and 72 frames,
  stated as 0.12 s to 8.64 s, with the same code punctured to rate 3/4 and
  made into a block code of the interleaver's length by tail-biting; there
  is no zero setting `[standard]` (clause C.4). The rate and interleaver
  setting are sent in the initial preamble and again periodically in a
  reinserted preamble, and the receiver must be able to deduce them from
  the data portion alone `[standard]` (clauses C.4, C.5.2.1.2).

### 3.2 What the long interleaver is required to achieve

Minimum performance, "employing the maximum interleaving period", on a
two-path Rayleigh simulator with equal mean powers, signal and noise in
3 kHz `[standard]` (Table XX):

| User rate | Multipath | Fading bandwidth | SNR for the stated error rate |
|---|---|---|---|
| 2,400 bit/s | one fixed path | none | 10 dB for 1e-5 |
| 2,400 bit/s | 2 ms | 1 Hz | 18 dB for 1e-5 |
| 2,400 bit/s | 2 ms | 5 Hz | 30 dB for 1e-3 |
| 2,400 bit/s | 5 ms | 1 Hz | 30 dB for 1e-5 |
| 1,200 bit/s | 2 ms | 1 Hz | 11 dB for 1e-5 |
| 600 bit/s | 2 ms | 1 Hz | 7 dB for 1e-5 |
| 300 bit/s | 5 ms | 5 Hz | 7 dB for 1e-5 |
| 150 bit/s | 5 ms | 5 Hz | 5 dB for 1e-5 |
| 75 bit/s | 5 ms | 5 Hz | 2 dB for 1e-5 |

For Appendix C with its 8.64 s interleaver the requirement on the "poor"
channel (two paths, 2 ms, 1 Hz) is 15 dB at 3,200 bit/s against 9 dB on a
non-fading channel, and 33 dB at 9,600 bit/s against 21 dB `[standard]`
(Table C-XV).

At 2,400 bit/s the fading channel costs 8 dB against the non-fading one even
with the 4.8 s interleaver, and in Appendix C it costs 6 to 12 dB even with
8.64 s `[derived]`. The product of span and fading bandwidth is 4.8 at 1 Hz
and 24 at 5 Hz, but only 0.48 on the "good" channel of 0.1 Hz used for
link-establishment tests (section 3.5) `[derived]` (script E). The slowest
fading in either table is 0.5 Hz, and that row is the uncoded 4,800 bit/s
mode. The standard sets no coded performance requirement for fades as long
as the interleaver.

### 3.3 The designers' reasoning

Jorgenson and Moreland of the Communications Research Centre, Ottawa,
describe the design choices behind these waveforms `[documentation]`:

- Typical mid-latitude sky-wave channels have delay spreads of 1 to 4 ms
  and Doppler spreads of 1 Hz or less; high-latitude measurements showed
  more than 10 ms and more than 50 Hz.
- A fade can cover the whole synchronisation preamble. Two answers exist.
  STANAG 4285 reinserts an 80-symbol preamble every 256 symbols so that a
  receiver can acquire whenever the signal returns, at the cost of data
  capacity. MIL-STD-188-110A uses one long preamble (0.6 s, or 4.8 s with
  the long interleaver), on the judgement that a channel able to carry
  75 bit/s is very unlikely to fade for that long deeply enough to prevent
  detection.
- Convolutional codes do badly on bursts, so enough interleaving "to break
  up fades" is critical. A block interleaver needs no flush when packets
  fit a block, but a receiver can synchronise only at block boundaries; a
  convolutional interleaver allows synchronisation once per cycle and gives
  better performance for the same end-to-end delay, but must be flushed at
  the end of the transmission.
- Concatenated codes need two interleavers, which limits the interleaving
  available to the inner code within a delay budget.

### 3.4 STANAG 4285, 4415, 4539 and 5069: what was obtained

- **STANAG 4285**: 2,400 baud serial tone, with "short" and "long"
  interleaving and code rates from 1/2 down to 1/16 obtained by repetition
  `[documentation]` (Signal Identification Wiki, machine extract). It
  reinserts its preamble periodically (section 3.3). The interleaver type
  and lengths were not in any source opened. The reviewer recalls a
  convolutional interleaver of 0.853 s and 10.24 s; **recalled, not
  verified**.
- **STANAG 4415**: the 75 bit/s waveform of the 110 series with its own,
  stricter performance requirements `[standard]` (110B clause 5.3.4), for
  severely degraded channels with large Doppler and multipath spreads
  `[documentation]` (same wiki). Those requirements were not opened. The
  ordinary 110B requirement for 75 bit/s is 2 dB SNR at 5 ms and 5 Hz
  (section 3.2).
- **STANAG 4539**: not opened; see the note on Appendix C in section 3.1.
- **STANAG 5069** and MIL-STD-188-110C/D (wideband HF): not opened. A search
  summary of a manufacturer's slide set gives four interleavers of 0.128 s,
  0.51 s, 2.04 s and 8.16 s `[documentation, search-result summary only]`.

The longest interleaver in any HF data standard read or summarised here is
under 11 s. HF data links meant for file transfer rely on a return channel
(automatic repeat request) above the modem; that layer was not reviewed.

### 3.5 Automatic link establishment (MIL-STD-188-141B)

The second-generation ALE signal is 8-tone frequency-shift keying at 125
tones per second, 3 bits per tone `[standard]` (Appendix A, clause A.5.1).
Each 24-bit word is protected three ways `[standard]` (clause A.5.2.2):

1. **Golay (24,12)** coding of each half of the word;
2. **bit interleaving** of the two Golay words, plus a stuff bit, to 49 bits
   (130.67 ms);
3. **triple redundancy**: each 49-bit word is sent three times in
   succession (392 ms) and the receiver takes a two-of-three majority vote
   bit by bit before de-interleaving and Golay decoding. The count of
   unanimous votes is kept as a quality measure.

Overall 24 information bits are sent in 147 bits, rate 0.16; one whole copy
of the three (131 ms, one third) may be lost, and a burst of 6 bits (16 ms)
inside a word is correctable by the interleaved Golay pair `[derived]`
(script F). The standard gives the purpose of the redundancy as reducing
the effects of fading, interference and noise.

Required probability of linking against SNR in 3 kHz `[standard]`
(Table A-II; row alignment reconstructed from the extracted text):

| Probability | Gaussian | Good channel (0.52 ms, 0.1 Hz) | Poor channel (2.2 ms, 1 Hz) |
|---|---|---|---|
| ≥ 25 % | −2.5 dB | +0.5 dB | +1.0 dB |
| ≥ 50 % | −1.5 dB | +2.5 dB | +3.0 dB |
| ≥ 85 % | −0.5 dB | +5.5 dB | +6.0 dB |
| ≥ 95 % | 0.0 dB | +8.5 dB | +11.0 dB |

On the slowly fading "good" channel the requirement for 95 % is 8.5 dB above
Gaussian although the time diversity inside a word spans only 0.39 s: on a
0.1 Hz channel the three copies fade together `[review inference]`. ALE is a
two-way handshake; a failed call is repeated.

## 4 Amateur weak-signal and keyboard modes

### 4.1 Parameters of the WSJT-X modes

From the Protocol Specifications chapter of the WSJT-X User Guide (source
file read on 26 December 2026) `[documentation]`. The threshold is the SNR
in 2,500 Hz for 50 % decoding on a non-fading Gaussian channel.

| Mode | Code `(n,k)` | Modulation | Symbols (sync share of energy) | Duration | Threshold | Interleaver, as documented |
|---|---|---|---|---|---|---|
| JT65A | Reed-Solomon (63,12), 6-bit symbols | 65-FSK, 2.69 baud | 126 (0.50) | 46.8 s | −25 dB | 7 × 9 symbol matrix (section 4.2) |
| JT9A | convolutional K = 32, r = 1/2 (206,72) | 9-FSK, 1.736 baud | 85 (0.19) | 49.0 s | −26 dB | not described in the chapter |
| JT4A | same code | 4-FSK, 4.375 baud | 206 (0.50) | 47.1 s | −23 dB | order of coded bits scrambled by an interleaver |
| WSPR | K = 32, r = 1/2 (162,50) | 4-FSK, 1.465 baud | 162 (0.50) | 110.6 s | −31 dB | 162 symbols interleaved against short error bursts |
| FT8 | LDPC (174,91) | 8-GFSK, 6.25 baud | 79 (0.27) | 12.6 s | −21 dB | none described |
| FT4 | LDPC (174,91) | 4-GFSK, 20.83 baud | 103 plus ramp symbols (0.15) | 5.04 s | −17.5 dB | none described |
| Q65-60A | Q-ary repeat-accumulate (63,13) | 65-FSK, 1.667 baud | 85 (0.26) | 51.0 s | −27.6 dB | none described |
| Q65-300A | same | 65-FSK, 0.289 baud | 85 (0.26) | 293.8 s | −33.8 dB | none described |
| FST4-60 | LDPC (240,101) | 4-GFSK, 3.09 baud | 160 (0.25) | 51.8 s | −28.1 dB | none described |
| FST4W-120 | LDPC (240,74) | 4-GFSK, 1.46 baud | 160 (0.25) | 109.3 s | −32.8 dB | none described |
| FST4W-1800 | LDPC (240,74) | 4-GFSK, 0.089 baud | 160 (0.25) | 1,792 s | −44.8 dB | none described |
| MSK144 | LDPC (128,90) | offset QPSK, 2,000 baud | 144 bits (0.11) | 72 ms, repeated | not in table | none; frame repeated for the whole period |

In every slow mode **one code word covers the whole transmission**, and the
sync symbols are spread through it. There is no code across transmissions.
None of these modes has a return channel in the protocol; the operators'
exchange (repeat until acknowledged) supplies one.

### 4.2 JT65

From Taylor's protocol paper (QEX, 2005) `[documentation]` unless marked:

- 72 message bits become 63 six-bit Reed-Solomon symbols, a rate of 0.19.
  The paper states that signals discernible for as little as 10 to 15 s of
  a transmission can still give perfect copy.
- That is 21 to 32 % received, 68 to 79 % lost, equal to 4.9 to 6.7 dB of
  energy. The code bound is 51 of 63 symbols, 81 %; twelve data symbols
  occupy about 8.9 s on average because data and sync intervals alternate
  pseudo-randomly `[derived]` (script C). The documented tolerance is close
  to the bound, which is what a maximum-distance-separable code allows when
  the signal is strong while present.
- **The interleaver.** Symbols are written by rows into a 7 × 9 matrix and
  read by columns. The designer writes that he had believed this would give
  more immunity to dropouts and adds: "In fact, it does not" (Taylor 2005,
  section 6). It was kept for compatibility. For a code that corrects any
  pattern of erased symbols up to its limit, the order of symbols in time
  does not matter `[review inference]`.
- **Averaging.** The sync vector lets the receiver add successive
  transmissions of the same message. Simulation on a non-fading channel:
  averaging should succeed after about 3 transmissions at −26 dB, 8 at
  −28 dB and as many as 20 at −29 dB; synchronisation was found in 93 % of
  trials at −28 dB and 19 % at −31 dB `[simulated]`. Sync, not the code, is
  the limit.
- With Rayleigh fading the simulated curves move "several dB" to the right
  `[simulated]`; no fade rate is stated.

### 4.3 FT8 and FT4

From Franke, Somerville and Taylor (QEX, 2020) `[documentation]` and
`[simulated]` as marked:

- 77 message bits plus a 14-bit check are encoded by an LDPC (174,91) code
  and mapped in order, three bits per tone with a Gray code, onto 58 data
  symbols (FT8); three 7-symbol Costas arrays at the start, middle and end
  give synchronisation. The paper describes no interleaver, and the
  description of the mapping leaves no room for one `[review inference]`.
- Simulated 50 % thresholds for FT8 without prior information
  `[simulated]` (Table 6): −20.8 dB Gaussian; −20.0 dB mid-latitude quiet
  (0.1 Hz spread, 0.5 ms); −18.8 dB moderate (0.5 Hz, 1 ms); −18.6 dB
  disturbed (1 Hz, 2 ms); −8.6 dB high-latitude moderate (10 Hz, 3 ms),
  where the spread exceeds the 6.25 Hz tone spacing. FT4, with wider
  spacing, loses less there (−12.2 dB against −17.5 dB).
- **Late start, the only published interruption test found for these
  modes** `[simulated]` (Figure 9: mid-latitude moderate channel, SNR
  −10 dB). Without prior information, a transmission that begins more than
  5 s after the start of the 15 s interval is not decoded; when the decoder
  assumes the receiving station's own call sign, starts up to 8 s late are
  likely to decode.
- In fractions `[derived]` (script C): the nominal start is 0.5 s into the
  interval, so 4.5 to 5 s of 12.64 s is missing, 36 to 40 %, against a code
  bound of 48 %; with the call sign assumed, 59 to 63 % against a bound of
  64 to 66 %. The SNR of −10 dB is 8.8 dB above the threshold of that
  channel. An energy margin of 8.8 dB would cover a loss of 87 %; the code
  rate stopped it at 36 to 40 %.
- The loss in that test is at the start and removes the first Costas array;
  the paper notes that missing the middle array has little effect. A loss in
  the middle or of scattered parts was not reported.

### 4.4 WSPR, JT9 and JT4

WSPR sends 50 bits with the K = 32, rate-1/2 convolutional code as 162
one-bit symbols, each combined with one sync bit on a 4-tone symbol, over
110.6 s. The guide states that interleaving is applied to scramble the
order so as to minimise the effect of short bursts of errors from fading or
interference `[documentation]`. No figure for a tolerable burst was found.
The rate bound is 69 % `[derived]`; a sequential decoder of a long
constraint-length code is not expected to approach it `[review inference]`.
Published threshold values disagree (section 16).

### 4.5 Q65

From the Q65 quick-start guide (2021) `[documentation]`:

- Designed for paths with Doppler spread of more than a few hertz
  (troposcatter, rain scatter, ionospheric scatter, moonbounce). Periods of
  15 to 300 s; sub-modes A to E multiply the tone spacing by 1 to 16 so that
  the spacing can match the spread. Decoding is reported effective for
  spreads up to ten times the tone spacing.
- **Message averaging** over successive periods is built in, for cases where
  single transmissions are too weak or "signal enhancements too sparse".
  The guide's worked example: three recorded 30 s ionospheric-scatter
  transmissions, none decodable alone, decode when averaged; with one call
  sign known, two suffice `[documentation, operator recordings]`.
- Unlike JT65, synchronisation is stated to remain effective when the signal
  arrives in short enhancements (meteor pings).
- On a 1,150 km 50 MHz ionospheric-scatter path with 300 W, nearly every
  30 s transmission was copied `[operator report]` (the authors' own tests).

Q65 is the fielded precedent closest to the brief's signal: noncoherent
65-tone keying, a low-rate (0.21) non-binary code over the whole period, a
pseudo-random sync pattern, and accumulation over repeats. It has no
interleaver across periods and no code across messages; its answer to a
lost period is that the operator sends the same message again.

### 4.6 FST4 and FST4W

Periods from 15 s to 1,800 s; symbols of 60 ms to 11.2 s; thresholds from
−20.7 dB to −44.8 dB `[documentation]` (quick-start guide). The authors
state the condition for those sensitivities: oscillator drift and
path-induced Doppler shift must stay below the tone spacing (0.089 Hz at
1,800 s) over the full sequence. The documents read say nothing about
amplitude fading during a 30-minute transmission. The LDPC (240,74) code
bounds any loss at 69 % `[derived]`; no interruption test was found.

### 4.7 MSK144 and FSK441 (meteor scatter)

- MSK144 sends a 72 ms frame (144 bits; a (128,90) code in the current
  guide, (128,80) in the 2017 paper) and repeats it without gaps for the
  whole period, typically 15 s; a 20 ms short frame carries reports
  `[documentation]`.
- The channel is the opposite of a fade: the signal is absent except for
  pings. Most of a frame must be received, so pings shorter than about
  70 ms, common at 144 MHz, cannot carry a standard frame; for pings longer
  than about 100 ms the decoder coherently averages up to 7 frames, gaining
  3 dB for two and 8.5 dB for seven `[documentation]` (Franke and Taylor).
- A 15 s period holds 208 frames; one is enough, so 99.5 % of the period
  may be empty, provided one frame is above the single-frame threshold
  `[derived]` (script G). There is no coding across frames: energy in
  fragments shorter than a frame is wasted unless the fragments are
  coherent and adjacent.
- FSK441 (2001) uses four tones, noncoherent detection and 147 characters
  per second; the paper read describes no error-correcting code for it
  `[documentation]`.

### 4.8 Keyboard modes: Olivia, MT63, THOR, MFSK16, JS8

- **Olivia** (Jalocha, 2003). Default 32 tones in 1,000 Hz at 31.25
  baud. Sixty-four symbols form a block of 2.048 s carrying five 7-bit
  characters; each character is a 64-bit Walsh function, and its bits are
  taken one from each symbol of the block, so every character is spread
  over the whole block `[documentation]` (ARRL technical description).
  There is no interleaving across blocks. The (64,7) code has minimum
  distance 32: up to 31 of 64 symbols erased (0.99 s, 48 %) or 15 in error
  (0.48 s, 23 %) per block in the noise-free limit `[derived]` (script G).
  A decode SNR of −14 dB is quoted `[documentation, second-hand]`
  (Wikipedia). A loss longer than a block loses its five characters.
- **MT63** (Jalocha). Sixty-four tones, differential phase keying at 10
  baud in 1 kHz; each character is 64 Walsh-coded bits spread over all
  tones and over 32 symbols (3.2 s), or 64 symbols (6.4 s) with the long
  interleave; up to 16 of the 64 bits may be corrupted `[documentation]`
  (ARRL technical description). Sixteen bits are 25 % of a character; if a
  loss removes whole symbol periods that is about 0.8 s of 3.2 s
  `[derived]`. The description notes poor behaviour under ionospheric
  Doppler because of the differential phase detection.
- **MFSK16 and THOR**. MFSK16: 16 tones at 15.625 baud, a rate-1/2,
  constraint-length-7 convolutional code, and a self-synchronising diagonal
  interleaver of length 10 symbols (40 bits) `[documentation]` (Greenman).
  At 64 ms per symbol that is 0.64 s `[derived]`. THOR in the fldigi source
  uses the same interleaver with depth 10 by default, and depth 50 with a
  constraint-length-15 code in the faster sub-modes, annotated there as
  2 s, 1 s and 0.5 s of interleave `[documentation]` (fldigi source). These
  are continuous keyboard streams: a fade longer than a second or so loses
  text, and the operator asks for a repeat.
- **JS8**. Not opened in this pass (two addresses failed). The reviewer
  recalls that it reuses the FT8 frame code frame by frame for keyboard
  text, with no code across frames; **recalled, not verified**.

### 4.9 Reports of these modes through linear-transponder satellites

One report was opened: six authors describe using FT4 through RS-44,
CAS-4A/B and the XW-2 satellites in 2020 with steerable antennas and
computer Doppler correction `[operator report]` (Beumer and others, AMSAT
Journal).

- Earlier attempts at digital modes through linear transponders had "mixed
  results", attributed to the changing Doppler shift and to weak and
  varying signal strength.
- Updating the Doppler correction every 100 ms gave "excellent decoding",
  including at closest approach; residual frequency excursions of 200 to
  350 Hz over a pass were tolerated. Five stations logged about 36 contacts
  in one RS-44 pass.
- The article gives no fade depth, no fade duration and no failure rate. A
  5 s transmission was used; fading slower than that is seen as a missed
  period and answered by the next period.

The search did not find a published account of spin fading defeating these
modes on satellites. This repository's own RS-44 recordings are covered by
other reviews of this pass.

## 5 One-way message systems that rely on repetition or time diversity

### 5.1 Cospas-Sarsat 406 MHz distress beacons

- **First generation**: a 5 W burst of about 0.5 s, phase-modulated at
  400 bit/s, repeated every 50 s with the interval randomised between 47.5
  and 52.5 s `[standard, second-hand]` (Wikipedia quoting specification
  T.001). A programme slide gives 899 s of transmission in 24 hours, which
  at 1,728 bursts is 520 ms each, a duty cycle of 1.04 % `[derived]`
  (script G).
- **Second generation** (specification T.018): spread-spectrum offset QPSK,
  300 bit/s, a BCH (250,202) code, and the schedule 5 s ± 0.1 s for the
  first 30 s, 30 s ± 5 s until 30 minutes, 120 s ± 5 s afterwards
  `[standard, second-hand]` (Hoffman 2017, programme slides; code and rate
  from a search summary). The slide's 770 s per 24 hours over 770 bursts
  confirms a 1 s burst `[derived]`.
- Every burst carries the complete message. Within a burst there is only
  the BCH code against bit errors; a burst that is blocked is lost. The
  protection against interruption is the repetition: 1,728 or 770
  independent attempts per day, and several satellites in view. The
  randomised interval prevents two beacons, or a periodic obstruction, from
  colliding with every burst `[review inference]`.
- No return channel in the first generation.

### 5.2 Argos

Platform transmitters send short messages (a 28-bit identifier and 3 to 31
bytes) on 401.65 MHz at a fixed repetition interval, with no knowledge of
whether a satellite is in view; four to six receptions in one pass are
needed for a Doppler position `[documentation, second-hand]` (Wikipedia).
Message duration and the permitted range of repetition periods were not in
the source opened. The principle is the same as 5.1: complete short
messages, repeated blindly; a two-way option exists only on later
satellites.

### 5.3 Globalstar simplex (SPOT)

From summaries of the transmitter module's manual `[documentation,
search-result summary only]` and the manufacturer's product page
`[documentation]`:

- messages are one or more 9-byte packets;
- each message is sent three times by default with the same payload, at a
  randomised interval of nominally five minutes; duplicates are discarded
  at the gateway;
- the device cannot know whether a message was received;
- with an open view of the sky the three-burst scheme is claimed to give
  better than 99 % delivery.

Two of three copies (67 %) may be lost `[derived]`. The claim is a
manufacturer's figure for open sky, not a measured distribution, and it
says nothing about a station that is blocked for all three bursts.

### 5.4 Inmarsat-C and enhanced group call

The forward channel is 1,200 symbols per second binary phase-shift keying
with a rate-1/2, constraint-length-7 convolutional code (600 bit/s), in
frames of 10,368 symbols, 8.64 s, begun by an unscrambled unique word; the
data are interleaved over the frame "to combat slow fades"; errors that the
code cannot correct are handled by repeat request `[documentation]`
(a decoder manufacturer's manual). The rate bounds any loss at half a
frame, 4.3 s `[bound]`; a convolutional code falls well short of that. The
repetition rules of the broadcast service (SafetyNET) were not found. This
is an L-band link to ships with a clear sky view; the 8.64 s span was
chosen for slow multipath fading at sea, not for blockage.

### 5.5 NAVTEX and SITOR-B

NAVTEX broadcasts on 518 kHz at 100 baud using the forward-error-correcting
broadcast mode of SITOR `[documentation, second-hand]` (Wikipedia):

- each 7-bit character (always four marks and three spaces, which allows
  error detection) is sent twice, the repeat interleaved with later
  characters;
- from the published example the repeat starts five character slots after
  the original, 350 ms start to start, leaving a gap of 280 ms `[derived]`
  (script G). A contiguous loss shorter than 280 ms cannot remove both
  copies; a longer one loses characters, which are printed as errors;
- there is no code beyond this. Protection against a long loss is by
  schedule: each station has a 10-minute slot every 4 hours, and a serial
  number in each message lets a receiver avoid printing again a message it
  already holds. The article does not say how many cycles a message is
  repeated for.

SITOR-A, the two-way variant, sends three characters and waits for an
acknowledgement in a 450 ms cycle; it depends entirely on the return path.

### 5.6 POCSAG and FLEX paging

- **POCSAG**: 512, 1,200 or 2,400 bit/s; 32-bit code words of a BCH (31,21)
  code plus parity, which corrects two errors; batches of a sync word and
  16 code words `[documentation, second-hand]` (Wikipedia). No interleaving
  is described. Two bits are 3.9 ms at 512 bit/s and 0.8 ms at 2,400 bit/s
  `[derived]`.
- **FLEX**: 1,600 to 6,400 bit/s; 128 frames in a 4-minute cycle (1.875 s
  each); each frame is a sync part and 11 blocks; a block is eight 32-bit
  code words transmitted **interleaved bit by bit**, so that a burst is
  shared among the eight `[documentation]` (Wikipedia for the framing; the
  GNU Radio de-interleaver source for the eight-word column order). With
  two correctable errors per code word, a burst of 16 bits, 10 ms at
  1,600 bit/s, is covered `[derived]`; that is 6 % of a 160 ms block.
- Neither protocol protects against a loss longer than a few milliseconds
  to 10 ms. Paging networks obtain reliability from transmitter power,
  simulcast and, at the operator's choice, repeated pages. No figure for a
  building-penetration margin was found in this pass.

### 5.7 Iridium ring alert and paging

Each 90 ms Iridium frame begins with a 20.32 ms simplex period used to
alert terminals and for messaging; traffic time slots are 8.28 ms at 25,000
symbols per second `[documentation, second-hand]` (Wikipedia). The widely
repeated statement that the paging and ring-alert channel has a much larger
link margin than voice could **not be verified**: two searches returned no
source with the figures. What the searches did return, all `[documentation,
search-result summary only]`:

- module manuals that list link margins of 3 dB and 12 dB (the table was
  garbled in the summary) and 13.1 dB for one configuration, for a
  free-space model, with no comparison of paging and voice;
- a European patent stating the general point that a control-channel signal
  in a two-way system has a greater link margin than speech on the same
  path;
- a 1999 Canadian defence memorandum that evaluated Iridium paging, whose
  excerpt gave no margin.

See section 15.

### 5.8 WWVB phase-modulated time code

From the NIST description (Lowe, 2013) `[standard]`:

- The 60 kHz carrier carries binary phase modulation at 1 bit/s, added
  beside the old amplitude code (the description replaces a preliminary
  draft of December 2012). A normal frame lasts 60 s and
  contains a 13-bit sync word and a 26-bit time word protected by five
  Hamming (31,26) parity bits.
- For very low signal-to-noise-and-interference ratios, **a 6-minute
  "extended symbol" is sent every half hour**. It is one of 124 fixed
  sequences of 360 bits (two 127-bit pseudo-random sequences around a fixed
  106-bit timing word) and conveys only the time of day. NIST states that
  it contains six times the energy of a one-minute frame and, because it
  carries so little information, gains over an order of magnitude in link
  budget.
- Six times is 7.8 dB; 124 symbols are 6.95 bits `[derived]`.

This is a one-way, very-low-rate signal detected by correlation against a
known finite set. For such a detector the loss of any half of the symbol
costs 3 dB and no more, wherever the half lies `[review inference]`
(script A). It is the only fielded scheme in this review with that
property. It is also repeated every 30 minutes, and the receiver knows the
epoch of each symbol exactly from the calendar.

### 5.9 LoRaWAN LR-FHSS

From the overview by Boquet and others (2020) `[documentation]`:

- An uplink-only frequency-hopping waveform for very long range, including
  satellites. Each packet begins with **two or three complete replicas of
  the header** (0.233 s each, each on a different hop frequency); the
  receiver needs at least one, because the header carries the hopping
  sequence and length.
- The payload is convolutionally coded at rate 1/3 or 2/3 and split into
  fragments of about 50 ms, each sent once on its own hop frequency
  (488 Hz channels). Physical rates are 162 and 325 bit/s; a full packet is
  about 3.7 s on air (0.70 s of headers plus 3.06 s at rate 1/3).
- The paper states that a rate-2/3 packet is reassembled with high
  probability even if one of two headers and one third of the payload bits
  are lost. Elsewhere it says, without naming a rate, that the information
  is recoverable with high probability if one third of the fragments are
  lost. No larger figure is given for rate 1/3.

One third lost at rate 2/3 equals the bound `1 − R` exactly `[derived]`,
which no convolutional code attains for arbitrary loss patterns; the
statement should be read as a design aim for scattered collisions, not a
measured limit `[review inference]`. The loss it is built for is
interference on some hop frequencies, which hopping turns into scattered
fragments. A blockage is flat in frequency: it removes consecutive
fragments, and one longer than the header group (0.47 to 0.70 s) at the
start removes the whole packet. LoRaWAN devices then rely on repeated
uplinks.

## 6 Erasure coding above the physical layer

### 6.1 MPE-FEC and MPE-IFEC

Covered in sections 2.3 and 2.4. The lesson recorded by the standard itself:
a packet erasure code spanning about 10 s was not enough in a channel whose
blockages last about a second, the useful span saturated near 25 to 30 s,
and at equal span and total rate it was inferior to physical-layer
interleaving with soft decisions `[standard, simulated]`. A burst that fails
its check is discarded whole, including any good symbols in it
`[review inference]`.

### 6.2 Raptor and RaptorQ

- **Raptor** (RFC 5053, 2007; the same code as in 3GPP multimedia
  broadcast): a systematic fountain code for 4 to 8,192 source symbols per
  block. The example parameter derivation recommends a minimum target of
  1,024 symbols per source block (`Kmin = 1024`), obtained by making symbols
  small `[standard]` (machine extract). The RFC says decoding needs only
  slightly more symbols than the source count, without a number.
- **RaptorQ** (RFC 6330, 2011): 1 to 56,403 source symbols; blocks are
  padded up to a tabulated size of at least 10 `[standard]`. Its vendor's
  overview states recovery with probability above 99 % from any `K`
  received symbols, 99.99 % from `K + 1` and 99.9999 % from `K + 2`, across
  the whole range of block sizes `[documentation]` (Qualcomm 2010).
- **Very small source blocks.** The opened texts give no measured failure
  rates for blocks of tens of symbols. What they do show is that the older
  code's designers steered users to at least about a thousand symbols, and
  that the newer code was built to remove that restriction. For a block of
  a few symbols, a Reed-Solomon code is exactly optimal and small
  `[review inference]`; DVB-SH's link layer and JT65 both use one.

### 6.3 CCSDS erasure-correcting codes

The CCSDS experimental specification on erasure-correcting codes for
near-Earth and deep-space links could not be fetched (two addresses
returned "not found"). Nothing is reported from it.

## 7 Noncoherent and hopped links with long interleaving for scintillation or jamming

### 7.1 Interleaver span against decorrelation time

A General Electric patent on adaptive interleaving for an SHF link through
a scintillating ionosphere (Ross, filed 1988) states the practice of that
community `[documentation]` (machine extract):

- fixed interleaver spans are usually 3 to 10 times the expected mean time
  between fades, and spans of 5 to 20 s are typical;
- a span longer than 10 times the channel decorrelation time gives no
  appreciable further reduction in error rate, and about 3 times is the
  minimum for an appreciable reduction;
- the patent therefore measures the decorrelation time and sets the span to
  `K` times it, `K` between 3 and 10, with a convolutional code and
  differential phase keying.

A Defense Nuclear Agency report, "Investigation of Coding Techniques for
Memory and Delay Efficient Interleaving in Slow Rayleigh Fading" (Strater,
Mission Research Corporation, DNA-TR-91-33), is described as evaluating
codes over a range of ratios of interleaver span to scintillation
decorrelation time and converting the results to memory and delay
requirements `[documentation, search-result summary only]`. The report
itself could not be opened (access refused), nor could the papers of
Bogusch, Guigliano and Knepp, or of Dana, named in this review's scope. The
existence of a report on *memory- and delay-efficient* interleaving for
*slow* fading is itself evidence that the slow-fading limit was treated as
a cost problem, with no free remedy `[review inference]`.

### 7.2 Link-16

- Time slots of 7.8125 ms; pulses of 6.4 µs followed by 6.6 µs of silence,
  hopped over 51 frequencies between 969 and 1,206 MHz; each pulse carries
  five bits as one of 32 cyclic shifts of a 32-chip sequence
  `[documentation, second-hand]` (Wikipedia, JTIDS).
- A Reed-Solomon (31,15) code over the 5-bit symbols, and single-pulse and
  double-pulse formats in which a symbol is sent once or twice on different
  frequencies `[documentation, search-result summary only]` (abstracts of
  Naval Postgraduate School theses).
- The symbol interleaver's rule and span were not in any source opened.
  Since a message lies within one or a few 7.8 ms slots, the interleaving
  works against pulsed and partial-band jamming inside a slot, not against
  fades of seconds `[review inference]`. The (31,15) code bounds the loss
  at 16 of 31 symbols, 52 % `[derived]`.

### 7.3 MILSTAR low data rate

Only public generalities were found: 75 to 2,400 bit/s, an EHF uplink and
SHF downlink, designed to be hard to detect, jam-resistant and survivable
in nuclear war `[documentation, second-hand]` (Wikipedia). One search for
the waveform's modulation, code and interleaver span returned nothing
specific. Nothing further is claimed.

### 7.4 The slow-fading limit

Across sections 2, 3 and 7.1 the same boundary appears. When the span is
several times the fade (DVB-SH at 50 km/h, ratio 8 to 13; HF at 1 Hz with
4.8 s; the patent's 3 to 10), interleaving with a low-rate code works. When
the fade is as long as the span (DVB-SH at 3 km/h, ratio 0.5 to 0.8; HF at
0.1 Hz), the sources report failure or a large SNR penalty and prescribe a
longer span or more margin. None of them claims that interleaving helps
when the fade exceeds the span.

## 8 Very long interleavers for atmospheric fades in optical links

- **CCSDS 142.0-B-1** (Optical Communications Coding and Synchronization,
  August 2019), high-photon-efficiency signalling: pulse-position symbols
  from a serially concatenated code with 15,120-bit code words pass through
  a **convolutional channel interleaver of `N` rows whose `i`-th row holds
  `iB` symbols**; `N` and `B` are managed parameters, constrained so that
  `BN` is a multiple of the code word length in symbols `[standard]`
  (clause 3.9). The standard fixes no span. Memory at each end is
  `BN(N − 1)/2` symbols and the delay is twice that `[derived]` (script H).
- **Lunar Laser Communication Demonstration** (2013): a 622 Mbit/s
  downlink from the Moon used an error-correcting code with a data
  interleaver of up to one second, which averages the turbulence-induced
  fading; the uplink also used an array of four ground transmit
  telescopes `[documentation]` (MIT Lincoln Laboratory, machine extract). One second at 622 Mbit/s is 622
  Mbit of user bits in flight, before the code rate and soft values
  `[derived]`.
- **Memory.** NASA Glenn engineers state that the interleaver size follows
  from the channel coherence time and the data rate, and that the missions
  using this standard (the Psyche deep-space demonstration and the Orion
  Artemis 2 optical terminal, O2O) need
  interleavers larger than the block memory of the programmable logic
  device, so external memory and a parallel access scheme were required
  `[documentation]` (Downey, Shalkhauser and Bizon).

The fade durations these interleavers are sized against were not in the
sources opened here (they are of the order of milliseconds; **recalled, not
verified**). The precedent is that a span of a hundred or more fade
durations is affordable when fades are milliseconds, and that even then
memory, not coding theory, was the engineering difficulty.

## 9 Comparison table

"Loss survivable" is the longest contiguous loss inside one transmission
that the source documents, or else a bound from the code rate, marked as
such. "Fraction" is of one transmission or one code-word span. Labels apply
to the row's figures; details and sources are in the sections named. The
"Year" column is the approximate year of first service or publication; where
the source opened did not give it, it is the reviewer's recollection and
is not evidence.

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

## 10 Design patterns that recur, and their documented weaknesses

**10.1 A span several times longer than the fade, with a low-rate code.**
DVB-SH (10 s against about 1 s), HF serial tone (4.8 s against a 1 Hz
fade), the scintillation patent (3 to 10 decorrelation times), optical
links (1 s against much shorter fades).
*Weaknesses.* It fails when the fade is as long as the span: DVB-SH at
3 km/h, HF at 0.1 Hz. Memory and delay grow with the span: 64 times the
memory for the long DVB-SH class; external memory for the optical
missions. A receiver that joins late, or returns from a blockage, waits up
to a full span unless part of the code word is sent undelayed, and that
costs up to 4 dB in DVB-SH. A block interleaver can only be entered at
block boundaries.

**10.2 One low-rate code word across the whole transmission.** JT65, Q65,
FST4, WSPR; the DVB-SH turbo code at rate 1/5.
*Weaknesses.* The tolerable loss is capped at `1 − R` whatever the margin
(FT8: 36 to 40 % with 8.8 dB in hand). Only a maximum-distance-separable
code documents a loss near its bound (JT65). Synchronisation fails before
the code does (JT65 below −29 dB; FT8 losing its first sync array). A loss
that covers the whole transmission loses everything; these modes then rely
on the next period.

**10.3 An erasure code over packets above a short physical interleaver.**
MPE-IFEC; Raptor in broadcast file delivery.
*Weaknesses.* In DVB-SH's own simulations it was clearly worse than
physical-layer interleaving of the same span and rate, because a damaged
burst is discarded whole. It needs framing and a check on every burst to
declare erasures. Fountain codes were specified for blocks of a thousand
symbols and more; for a handful of packets a Reed-Solomon code is the
fielded choice.

**10.4 Complete short messages, repeated at independent times.** Distress
beacons, Argos, Globalstar simplex, NAVTEX schedules, paging, MSK144.
*Weaknesses.* Each copy must be decodable alone, so energy in partial
copies is wasted unless the receiver combines them. The transmitter cannot
know whether any copy arrived. Reliability figures are manufacturers'
open-sky claims. Time on air is multiplied by the number of copies.
Randomised intervals are used to avoid a periodic obstruction or a
colliding user; fixed intervals do not have that protection.

**10.5 Receiver-side combining of repeats.** JT65 and Q65 averaging,
MSK144 coherent averaging, ALE majority voting, the two satellites of
Sirius and XM.
*Weaknesses.* It needs the same content sent again and timing known well
enough to align copies. Hard majority voting (ALE) discards soft
information. Combining gain is limited by synchronisation of each copy
(JT65) or by phase coherence (MSK144, about half a second).

**10.6 A second path with a time offset.** Sirius's 4 s delay, the XM
split, SITOR-B's 280 ms, Link-16's double pulse.
*Weaknesses.* It covers only interruptions shorter than the offset and
doubles the transmitted energy or halves the throughput. Sirius and XM
still needed hundreds of terrestrial repeaters.

**10.7 A deliberately robust, very-low-rate signal for the essential
message.** WWVB's 6-minute symbol, the 75 bit/s HF waveform, ALE's
tripled words, paging channels.
*Weaknesses.* It carries very little (7 bits in 6 minutes for WWVB). The
gain is energy, and energy does not help when the loss is total for longer
than the signal. The margin claimed for satellite paging could not be
verified here.

**10.8 Self-contained pieces and reinserted synchronisation, so that a
receiver can start anywhere.** STANAG 4285's reinserted preamble, the
block-boundary marker of the 75 bit/s HF waveform and the reinserted
preamble of 110B Appendix C, DVB-SH's late part, LR-FHSS's header replicas,
MSK144's frames.
*Weaknesses.* Overhead: STANAG 4285 gives up data capacity for it. With a
block interleaver the receiver can still enter only at a block boundary,
up to 4.8 s or 8.64 s away. A piece that must be received (the LR-FHSS
header) is a single point of failure unless replicated.

**10.9 Frequency hopping or many tones to turn a narrowband loss into
scattered erasures.** LR-FHSS, Link-16, MT63, Olivia.
*Weakness.* It does nothing against blockage, which is the same at all
frequencies in a narrow channel.

## 11 What this evidence favours or rules out here (review inference)

These are inferences from precedent, with their conditions. They are not a
design and better arrangements may exist.

1. **Time scale.** The longest fielded interleaver for a stream is about
   30 s; the brief's single words last 5 s to 1,024 s and a message up to
   hours. The stream precedents (DVB-SH, HF, satellite radio) therefore
   speak to fades shorter than a word. For an interruption that covers
   most of a message, the only precedents are a code word that spans the
   whole transmission (10.2) and repeats (10.4, 10.5).
2. **A decibel margin maps to a lost fraction only for energy
   accumulation.** For a signal decided by total energy, 3 dB covers any
   half and 13 dB covers 95 % (script A). Fielded coded systems are capped
   at `1 − R` instead: 36 to 40 % for FT8 with 8.8 dB of margin. Precedent
   for "any loss up to the margin" exists only where the rate is very low
   or the detection is by correlation over the whole signal (WWVB long
   symbol; JT65 near its bound at 5 to 7 dB equivalent).
3. **A span shorter than the interruption protects nothing**, in every
   source that reports the case (sections 2.4, 3.2, 7.4).
4. **Soft information kept across the span was worth more than a
   packet-level erasure code** in the one direct comparison (section 2.4).
   That comparison is for a framed stream at high SNR per symbol when
   present; whether it transfers to a signal whose individual tones are
   below the noise is not shown by these sources.
5. **A maximum-distance-separable code makes interleaving within its span
   unnecessary** (JT65). Interleaving matters for codes and detectors that
   are sensitive to where the losses fall: convolutional codes, majority
   votes, per-word decisions.
6. **Late joining is a recognised design case**, answered by undelayed
   parts (DVB-SH), reinserted sync (STANAG 4285) and self-contained frames
   (MSK144). Each costs protection or capacity. FT8's late-start test shows
   a whole-transmission code tolerating a missing beginning up to its rate
   limit.
7. **Every fielded system here has framing, a known epoch or a sync
   pattern.** None acquires blind, unframed ciphertext. Their interleavers
   are found by the receiver from that framing. No precedent was found for
   the cost of searching for an interleaved signal without it.
8. **Memory precedent.** Receiver memory proportional to span times symbol
   rate was the limiting cost at megabit rates. At the brief's tone rates
   the stored quantity is different (per-tone energies over a search
   space); these sources do not quantify that.

## 12 Sources and reading status

Satellite broadcast

- ETSI EN 302 583 V1.2.1 (2011-12), "Digital Video Broadcasting (DVB);
  Framing Structure, channel coding and modulation for Satellite Services
  to Handheld devices (SH) below 3 GHz".
  <https://www.etsi.org/deliver/etsi_en/302500_302599/302583/01.02.01_60/en_302583v010201p.pdf>.
  Opened (text read: clauses 5.3, 5.4, history).
- ETSI TS 102 584 V1.1.1 (2008-12), "DVB-SH Implementation Guidelines".
  <https://www.etsi.org/deliver/etsi_ts/102500_102599/102584/01.01.01_60/ts_102584v010101p.pdf>.
  Opened (text read: clauses 4.2.2, 6.1 to 6.3, 7.2, 10.2, A.4, A.7, A.8,
  A.12).
- P. Kelley and C. Rigal, "DVB-SH — mobile digital TV in S-Band", EBU
  Technical Review, July 2007.
  <https://tech.ebu.ch/docs/techreview/trev_311-dvb_sh.pdf>. Opened (text
  read).
- "DVB-SH", Wikipedia. <https://en.wikipedia.org/wiki/DVB-SH>. Opened
  (machine extract).
- P. D. Marko, "Method and apparatus for concatenated convolutional
  encoding and interleaving", US 6,229,824, XM Satellite Radio, filed
  4 November 1999, granted 8 May 2001.
  <https://patents.google.com/patent/US6229824>. Opened (machine extract of
  the first part; the remainder returned only bibliographic tables).
- "Sirius Satellite Radio" and "XM Satellite Radio", Wikipedia.
  <https://en.wikipedia.org/wiki/Sirius_Satellite_Radio>,
  <https://en.wikipedia.org/wiki/XM_Satellite_Radio>. Opened (machine
  extract).

HF

- Department of Defense, DRAFT MIL-STD-188-110B, "Interoperability and
  Performance Standards for Data Modems", 9 March 2000.
  <http://hflink.com/standards/MIL_STD_188_110B.pdf>. Opened (text read:
  clauses 5.3.1, 5.3.2, Tables X and XX, Appendix C clause C.4 and
  Table C-IX).
- M. B. Jorgenson and K. W. Moreland, "HF Serial-Tone Waveform Design",
  Communications Research Centre, Ottawa; paper 33 of a proceedings volume
  whose title and year are not printed on the copy (its reference list
  cites work submitted in 1999).
  <http://hflink.com/standards/HF_modems_explained_stanag.pdf>. Opened
  (text read; the file is a scan with recognised text).
- Department of Defense, MIL-STD-188-141B, "Interoperability and
  Performance Standards for Medium and High Frequency Radio Systems",
  1 March 1999. <http://hflink.com/standards/ALE_standard_188_141B.pdf>.
  Opened (text read: Appendix A clauses A.4.2.3, A.5.1.3, A.5.2.2).
- MathWorks, "Defense Communications: US MIL-STD-188-110B Baseband
  End-to-End Link".
  <https://www.mathworks.com/help/comm/ug/defense-communications-us-mil-std-188-110b-baseband-link-level.html>.
  Opened (machine extract; confirms 0.6 s and 4.8 s).
- Signal Identification Wiki: "MIL-STD-188-110 Serial", "STANAG 4285",
  "STANAG 4415". <https://sigidwiki.com/wiki/MIL-STD-188-110_Serial>,
  <https://sigidwiki.com/wiki/STANAG_4285>,
  <https://www.sigidwiki.com/wiki/STANAG_4415>. Opened (machine extract).
- A manufacturer's slide set on wideband HF interleavers (hfindustry.com):
  search-result summary only; the address returned "not found".

Amateur modes

- WSJT-X User Guide, chapter "Protocol Specifications", source file
  `protocols.adoc`, master branch.
  <https://sourceforge.net/p/wsjt/wsjtx/ci/master/tree/doc/user_guide/en/protocols.adoc>.
  Opened (text read).
- J. Taylor, K1JT, "The JT65 Communications Protocol", QEX,
  September/October 2005. <https://wsjt.sourceforge.io/JT65.pdf>. Opened
  (text read).
- S. Franke, K9AN, B. Somerville, G4WJS, and J. Taylor, K1JT, "The FT4 and
  FT8 Communication Protocols", QEX, July/August 2020.
  <https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf>. Opened (text read).
- J. Taylor, B. Somerville, S. Franke and N. Palermo, "Quick-Start Guide to
  Q65", 3 April 2021. <https://wsjt.sourceforge.io/Q65_Quick_Start.pdf>.
  Opened (text read).
- S. Franke, B. Somerville and J. Taylor, "Quick-Start Guide to FST4 and
  FST4W" (WSJT-X 2.3.0). <https://wsjt.sourceforge.io/FST4_Quick_Start.pdf>.
  Opened (text read).
- S. J. Franke and J. H. Taylor, "The MSK144 Protocol for Meteor-Scatter
  Communication", QEX, July/August 2017.
  <https://wsjt.sourceforge.io/MSK144_Protocol_QEX.pdf>. Opened (text
  read).
- ARRL technical descriptions of MT63 and Olivia.
  <https://www.arrl.org/mt-63>, <https://www.arrl.org/olivia>. Opened
  (machine extract).
- "Olivia MFSK" and "MT63", Wikipedia.
  <https://en.wikipedia.org/wiki/Olivia_MFSK>,
  <https://en.wikipedia.org/wiki/MT63>. Opened (machine extract).
- M. Greenman, ZL1BPU, "MFSK16" technical page.
  <https://www.qsl.net/zl1bpu/MFSK/M16.htm>. Opened (machine extract).
- fldigi source file `src/thor/thor.cxx`.
  <https://raw.githubusercontent.com/w1hkj/fldigi/master/src/thor/thor.cxx>.
  Opened (machine extract).
- "WSPR (amateur radio software)", Wikipedia.
  <https://en.wikipedia.org/wiki/WSPR_(amateur_radio_software)>. Opened
  (machine extract).
- D. Beumer, W0DHB, and five co-authors, "Operating WSJT-X FT4 on
  Satellites", The AMSAT Journal, vol. 43 no. 3, May/June 2020.
  <https://www.flexradio.com/wp-content/uploads/assets/The-AMSAT-Journal-May-June-2020-FT4.pdf>.
  Opened (text read).

One-way systems

- Hoffman, "Second Generation Beacon Updates", RTCM, May 2017 (NOAA
  SARSAT site).
  <https://www.sarsat.noaa.gov/wp-content/uploads/2021/08/BMW-2017-SGB-T018-Changes_Hoffman.pdf>.
  Opened (text read).
- Recommendation ITU-R M.633-5 (09/2023), satellite EPIRB transmission
  characteristics in the 406.0 to 406.1 MHz band.
  <https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.633-5-202311-I!!PDF-E.pdf>.
  Opened (text read; it refers to the Cospas-Sarsat specifications and
  gives no parameters itself).
- "Emergency position-indicating radiobeacon", Wikipedia.
  <https://en.wikipedia.org/wiki/Emergency_position-indicating_radiobeacon>.
  Opened (machine extract, first part).
- "Argos (satellite system)", Wikipedia.
  <https://en.wikipedia.org/wiki/Argos_(satellite_system)>. Opened (machine
  extract).
- Globalstar, STX3 product page.
  <https://www.globalstar.com/en-ca/products/iot/stx3>. Opened (machine
  extract). STX3 user manual: search-result summary only.
- Wavecom decoder manual, "SAT-C-TDM, SAT-C-TDMA, SAT-C-EGC".
  <https://cartoonman.github.io/WAVECOM/wavecomhtm/satctdmsatctdmasatcegc.htm>.
  Opened (machine extract).
- "NAVTEX" and "SITOR", Wikipedia. <https://en.wikipedia.org/wiki/NAVTEX>,
  <https://en.wikipedia.org/wiki/SITOR>. Opened (machine extract).
- "Radio-paging code No. 1" and "FLEX (protocol)", Wikipedia.
  <https://en.wikipedia.org/wiki/Radio-paging_code_No._1>,
  <https://en.wikipedia.org/wiki/FLEX_(protocol)>. Opened (machine
  extract).
- GNU Radio, `gr-pager/lib/pager_flex_deinterleave.cc`.
  <https://gnuradio.org/cgit/gnuradio.git/plain/gr-pager/lib/pager_flex_deinterleave.cc?id=77ea309>.
  Opened (machine extract).
- "Iridium satellite constellation", Wikipedia.
  <https://en.wikipedia.org/wiki/Iridium_satellite_constellation>. Opened
  (machine extract, first part).
- J. Lowe, "Enhanced WWVB Broadcast Format", NIST Time and Frequency
  Services, revision 1.01, 6 November 2013.
  <https://www.nist.gov/system/files/documents/2017/05/09/NIST-Enhanced-WWVB-Broadcast-Format-1_01-2013-11-06.pdf>.
  Opened (text read).
- G. Boquet, P. Tuset-Peiró, F. Adelantado, T. Watteyne and X. Vilajosana,
  "LR-FHSS: Overview and Performance Analysis", arXiv:2010.00491 (2020).
  <https://arxiv.org/abs/2010.00491>; DOI as shown on the arXiv page:
  10.48550/arXiv.2010.00491. Opened (text read).

Erasure codes

- M. Luby, A. Shokrollahi, M. Watson and T. Stockhammer, RFC 5053, "Raptor
  Forward Error Correction Scheme for Object Delivery", October 2007.
  <https://www.rfc-editor.org/rfc/rfc5053.txt>. Opened (machine extract of
  the first 100,000 characters).
- M. Luby, A. Shokrollahi, M. Watson, T. Stockhammer and L. Minder,
  RFC 6330, "RaptorQ Forward Error Correction Scheme for Object Delivery",
  August 2011. <https://www.rfc-editor.org/rfc/rfc6330.txt>. Opened
  (machine extract of the first 100,000 characters).
- Qualcomm Incorporated, "RaptorQ Technical Overview", 2010.
  <https://www.qualcomm.com/media/documents/files/raptorq-technical-overview.pdf>.
  Opened (text read in part).

Scintillation, hopping and jamming

- D. P. Ross, "Transmission system with adaptive interleaving",
  US 4,901,319, General Electric, filed 18 March 1988, granted
  13 February 1990. <https://patents.google.com/patent/US4901319>. Opened
  (machine extract).
- J. W. Strater, "Investigation of Coding Techniques for Memory and Delay
  Efficient Interleaving in Slow Rayleigh Fading", DNA-TR-91-33, Mission
  Research Corporation for the Defense Nuclear Agency.
  <https://apps.dtic.mil/sti/pdfs/ADA243154.pdf>. Search-result summary
  only (access refused).
- "Joint Tactical Information Distribution System", "Link 16" and
  "Milstar", Wikipedia.
  <https://en.wikipedia.org/wiki/Joint_Tactical_Information_Distribution_System>,
  <https://en.wikipedia.org/wiki/Link_16>,
  <https://en.wikipedia.org/wiki/Milstar>. Opened (machine extract).

Optical

- CCSDS 142.0-B-1, "Optical Communications Coding and Synchronization",
  Recommended Standard, August 2019. <https://ccsds.org/Pubs/142x0b1.pdf>.
  Opened (text read: clauses 3.8.3, 3.9).
- MIT Lincoln Laboratory, "Lunar Laser Communication System" technical
  note page. <https://archive.ll.mit.edu/publications/technotes/LLCS.html>.
  Opened (machine extract).
- J. N. Downey, M. J. W. Shalkhauser and T. P. Bizon, "Parallelized
  convolutional interleaver implementation for efficient DDR memory
  access", NASA Glenn Research Center, NTRS document 20210026504.
  <https://ntrs.nasa.gov/citations/20210026504>. Opened (text read).

Related notes in this repository, not re-examined here: the earlier review
of codes and interleaving
([`review-coding-interleaving.md`](../../../algorithms-matrixModem/Fable-5.2/reviews/review-coding-interleaving.md))
and the review of the FT8 and Q65 designs
([`review-ft8-q65-design.md`](../../../algorithms-matrixModem/Fable-5.2/reviews/review-ft8-q65-design.md)).

## 13 What this review does not establish

- It does not establish measured field performance under long interruption
  for any system. The DVB-SH figures are simulations on a model channel;
  the amateur-mode figures are the authors' simulations and statements;
  the satellite-radio, beacon and Globalstar figures are design values or
  claims.
- It does not establish any distribution of fade or blockage durations.
  The durations in section 2.4 are means derived from a model at S-band
  and 40° elevation.
- It does not establish that any figure transfers to 145 MHz, 435 MHz, HF
  or lower, to a low-orbit pass, to a handheld station, or to a signal
  below the noise per tone.
- It does not establish the interleaver spans of STANAG 4285, the
  performance requirement of STANAG 4415, the wideband HF standards, the
  Link-16 interleaver, the MILSTAR waveform, or the Iridium paging margin.
- It does not establish what ratio of span to decorrelation time the
  Defense Nuclear Agency literature requires for noncoherent M-ary FSK,
  nor its treatment of the slow-fading limit: those reports were not
  opened.
- It does not establish failure rates of fountain codes for very small
  source blocks.
- It does not compare decoders, compute cost, or design anything for the
  modem.

## 14 Searches not run

Fourteen searches were run (satellite radio; HF interleaver lengths; FT8
and FT4 through linear transponders; lunar laser interleaver; scintillation
interleaver span; Cospas-Sarsat; Inmarsat-C; Iridium paging margin, twice;
Globalstar simplex; FLEX interleaving; Link-16; MT63, Olivia and THOR;
MILSTAR). Not run:

- DVB-SH or S-band field trials with measured outage statistics.
- 3GPP multimedia broadcast (TS 26.346) and DVB-H file delivery: Raptor
  performance against source block size.
- CCSDS erasure-correcting codes and long erasure codes for space links.
- STANAG 4285, 4415 and 5069 texts; MIL-STD-188-110C and 110D.
- Argos and Kinéis transmission parameters; Inmarsat SafetyNET repetition.
- JS8 documentation; DominoEX; Contestia; FSQ.
- Paging building-penetration margins; ReFLEX.
- Dana, and Bogusch, Guigliano and Knepp, by author.
- Deep-space optical interleaver analyses by Moision and colleagues.
- Reports of spin fading or polarisation fading defeating weak-signal modes
  on amateur satellites.

## 15 Sources named but not opened

- ETSI TS 102 584 V1.3.1 (the current guidelines): the file exceeded the
  fetch size limit. V1.1.1 (2008) was read instead; later editions may have
  amended the tables, as V1.1.1 itself warns for Table 6.11.
- ETSI TS 102 772 (MPE-IFEC specification).
- Cospas-Sarsat C/S T.001 and T.018: known only through a slide set, an
  ITU Recommendation that refers to them, an encyclopedia article and a
  search summary.
- Globalstar STX3 user manual: three addresses refused; search summary
  only.
- Strater, DNA-TR-91-33 (DTIC ADA243154): access refused; search summary
  only.
- Bogusch, Guigliano and Knepp; Dana: not found by the one search made.
- Koromilas; Lekkakos; Kao (Naval Postgraduate School theses on the
  Link-16 waveform, DTIC ADA508987 and ADA488647): search summary only.
- STANAG 4285, 4415, 4539, 5069 texts; MIL-STD-188-110C and 110D.
- Iridium system papers giving link margins; a Defence Research
  Establishment Ottawa memorandum on Iridium paging (DTIC ADA371293);
  Iridium module manuals and an ICAO manual on Iridium aeronautical
  service (search-result summaries only, or address not found).
- CCSDS 131.5-O-1, erasure-correcting codes: address not found.
- 3GPP TS 26.346.
- An SPIE paper on forward error correction and interleaving for laser
  communication terminals (publisher address containing 10.1117/12.2607413
  appeared in search results; the page returned no text).
- JS8Call documentation.
- **Figures recalled and not verified in this pass**: STANAG 4285
  interleavers of 0.853 s and 10.24 s (section 3.4); the proceedings and
  year of the Jorgenson and Moreland paper (believed to be a NATO Research
  and Technology Organisation meeting, 1999); millisecond-scale optical
  fades (section 8); the JS8 frame structure (section 4.8); a paging margin
  for Iridium far above its voice margin (section 5.7).

## 16 Contradictions and doubts

1. **Sirius: 4 s or 8 s.** The same article gives a 4 s delay between
   satellite carriers and states that an 8 s overpass fade is needed to
   lose audio. A 4 s offset protects against a simultaneous loss of both
   satellites of at most 4 s. The 8 s figure is unsourced and may assume
   something else. The XM patent's figure is about 4 s.
2. **DVB-SH, uniform-late penalty.** One clause gives the penalty against
   the uniform profile as below 2 dB in the tree-shadowed model and about
   1.5 dB in the suburban model at 3 km/h; a later clause says the
   difference falls below 1 dB for both.
3. **DVB-SH span.** The technology table says approximately 10 to 15 s for
   the long profiles and about 300 ms for the short; the profile clause
   gives 6.4 to 15.6 s, 12.8 to 31.2 s and 100 to 240 ms; the receiver
   clause allows up to 30 s. They are consistent only as ranges over
   modulation and guard interval.
4. **DVB-SH overview against DVB-SH simulation.** The 2007 overview says
   a Class 2 receiver handles long interruptions "(around 10 seconds)" at
   the physical layer. The 2008 simulations, with a span of about 10 s,
   show success against deep-shadow episodes averaging about 1 s (50 km/h)
   and failure of the 90 % target against episodes averaging 13 s (3 km/h,
   suburban). Ten seconds is the span, not the interruption survived. The
   overview does not state a speed.
5. **DVB-SH pedestrian C/N.** The sentence giving the required C/N at
   3 km/h can mean "to 8 or 9 dB" or "by 8 or 9 dB" (section 2.4). Table
   A.23 gives 89.3 % at 10 dB for a uniform long interleaver in the same
   model and speed, which is below target and so does not fit "to 8 or
   9 dB" unless the configurations differ; the table does not state its
   code rate.
6. **WSPR threshold.** The WSJT-X guide gives −31 dB; one encyclopedia
   article gives −28 dB in its introduction and about −34 dB in its
   protocol section. An earlier repository review already corrected −28 dB
   to −31 dB.
7. **MSK144 code.** (128,80) in the 2017 paper, (128,90) in the current
   guide: the protocol was revised.
8. **MT63 tolerance.** The ARRL description says up to 16 of the 64 bits
   of a character may be corrupted. A code of minimum distance 32
   guarantees correction of 15 errors; with 16 a tie is possible. The
   encyclopedia article calls the modulation 2-PSK, the ARRL description
   differential; both give 3.2 s and 6.4 s at 1 kHz.
9. **LR-FHSS tolerance.** "One third of fragments lost" at rate 2/3 equals
   the theoretical bound and cannot be a guaranteed property of a
   convolutional code; the paper says "with high probability" and gives no
   test.
10. **MIL-STD-188-110B copy.** The copy read is marked "DRAFT" and dated
   9 March 2000. The issued standard may differ in detail.
11. **ALE table.** The probability rows were reconstructed from extracted
    text in which labels and values were misaligned.
12. **With the brief.** The brief says fixed-frequency profiles stripe
    tones across at most seven adjacent words and that there is no code
    across words. No fielded system in this review is built that way: each
    either codes across its whole transmission or repeats complete
    messages. That is an observation about precedent, not a finding about
    the modem.
13. **With the brief's aim.** No fielded coded system reviewed here
    achieves "loss up to the margin" in the brief's sense. Whether that is
    a property of the systems reviewed or a limit of what is achievable is
    a question for the theory reviews of this pass.
