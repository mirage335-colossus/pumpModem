# Scattered Studies Bound Received-Morse Variability

*Synthesis report for the Morse decoder research pass `Opus-5.5`, compiled 2026-12-17. This is durable research material under `_ref/`. Correct it and add cross-references; do not prune it.*

**Question.** What does the academic and technical literature establish about received Morse code as a natural phenomenon, from moderate through worst-case conditions? The report covers four parts:

- human sending variability, including how '.' and '-' lengths vary within one word, phrase and transmission;
- keying instruments and motor timing;
- human reception and cognition;
- the radio and equipment channel.

It also asks how thoroughly the phenomenon has been studied, and what remains unknown.

**Scope boundary.** Decoder algorithms, context and language modelling, datasets and implementation belong to the parallel report [01-decoding-approaches-and-implementation-options.md](01-decoding-approaches-and-implementation-options.md). This report does not repeat them. It ends with the *requirements* the phenomenon places on a decoder (section 13), not designs.

**Inputs.**

- Research notes, read in full:
  - [10 — hand-sending timing](research_notes/10-hand-sending-timing-measurements.md)
  - [11 — keying instruments and motor timing](research_notes/11-keying-instruments-and-motor-timing.md)
  - [20 — human reception and cognition](research_notes/20-human-reception-and-cognition.md)
  - [30 — channel and equipment impairments](research_notes/30-channel-and-equipment-impairments.md)
- The premise-test sections of [60 — data sources](research_notes/60-data-sources-and-datasets.md) and [70 — usage and premises](research_notes/70-usage-prevalence-and-premises.md).
- The calculation outputs in [calculations/](calculations/).

Two extra checks were made for this report. One tested whether the TEMPO and cw-morse1 corpora share recordings (section 9.6). The other verified two claims about older repository research (section 12).

---

## Bottom line

The expectation that received Morse has been "extremely thoroughly studied" holds only for its generic parts, and fails for the part a decoder depends on most: the timing of human sending.

**What is well studied:**

- the physics of the HF channel;
- noise statistics;
- generic psychoacoustics;
- laboratory motor timing.

These were studied for data modems, radar, audiology and tapping research, not for Morse.

**What is thin.** International Morse hand-sending timing rests on about five quantitative bodies of work:

- The most systematic one, a 1976 laboratory analysis of 55 hand-keyed samples, is inaccessible. It is known only through a 1977 thesis.
- The largest accessible measurement is a calibration side experiment on 44 off-air amateur recordings, published in 2026.
- No designed study has recorded key contacts across a defined population of operators.

**What the evidence agrees on.** Hand-sent timing is operator-specific and non-stationary on three time scales:

1. a static per-sender bias in dash:dot ratio, weight, spacing habits and "swing";
2. frequent speed changes at word or segment level, averaging about 2.5 WPM between ten-element segments, with 8–10 WPM jumps not uncommon;
3. element jitter that depends on position in the character.

**The ranges are wide:**

- per-recording mean dash:dot ratios run from 1.7 to 6.6;
- element jitter reaches about 0.5 of a dot;
- letter and word spaces overlap;
- in the modern corpus, 84% of word-to-word ratio variance lies *within* recordings.

**What has never been measured:**

- the within-word dot–dash correlation;
- fatigue effects;
- text-type effects (call signs, numbers);
- error-sign frequencies;
- how human copy degrades under controlled timing distortion.

**Human reception** is understood qualitatively: it is hierarchical and tuned to the sender's rate, and commitment to a reading is delayed. Published "human CW threshold" figures span about 20 dB, because their criteria, speeds and bandwidths differ.

**A confound runs through all off-air timing data.** Off-air timing data mix the sender with the channel and the detector. On machine-sent intercept tapes, detection bias was as large as human variation.

---

## 1. Reading conventions

**Evidence labels**, carried over from the notes:

| Label | Meaning |
|---|---|
| **[measured]** | Someone timed or counted real material. |
| **[derived]** | Arithmetic on published measured values. |
| **[modelled]** | A parameter someone chose for a model or simulator. |
| **[theoretical]** | A calculation from stated assumptions; the programs are in `calculations/`. |
| **[prescribed]** | A standard, rule or test condition. |
| **[anecdotal]** | An operator report or single example. |
| **[secondary]** | Known only through another source's summary. |

**Source classes** used in the reference list:

| Code | Class |
|---|---|
| PR | peer-reviewed journal or conference |
| TH | thesis |
| TR | technical report |
| STD | standard or regulation |
| M | trade magazine |
| B | book or handbook |
| C | non-peer-reviewed conference paper or slides |
| SW | software source or documentation |
| D | dataset |
| H | hobbyist web, blog or forum |
| A | declassified agency article |
| W | encyclopedia |

**Notation:**

- Tu is the dot unit. At PARIS speed, Tu (ms) = 1200 / WPM.
- r is the dash:dot duration ratio.
- ω is TEMPO's word-level speed factor.
- σ_elem is a recording's element-timing jitter, in Tu.
- SNR2500 is key-down signal-to-noise ratio in 2500 Hz.
- At 20 WPM, the energy of one dot is Ed/N0 = SNR2500 + 21.8 dB.

**Nominal reference** [prescribed]. ITU-R M.1677-1 sets a dash at three dots. Spaces are one dot within a character, three between letters and seven between words. The error sign is eight dots.

---

## 2. How thoroughly has it been studied?

| Area | Depth | Largest evidence base | Main limitation |
|---|---|---|---|
| Nominal code and timing | Fully specified | ITU-R M.1677-1 | Prescribes; does not describe practice |
| International Morse hand-sending timing | **Thin** | TSC 1976 (55 samples, via Bell 1977); Hagger 1979 (23 tabulated HF tapes); TEMPO 2026 (44 off-air recordings) | Mostly secondary or off-air (channel-confounded), and decoder-motivated; no designed key-contact study |
| Variation within a word, phrase and transmission | **Fragmentary** | TSC segment speed change; TEMPO variance shares; position effects from Bell and TSC | Dot–dash covariance, fatigue and text-type effects never measured |
| Worst-case (impaired) senders | Recognition rates only | Taiwanese assistive-technology papers, 1996–2006 | No duration statistics published |
| Instruments and keyers | Specifications well documented; usage unmeasured | Manuals, datasheets, keyer source code, ARRL Lab reviews | No survey of settings in use; bug mechanics unmeasured |
| Motor timing in general | **Thorough** | Tapping and rhythm research | Transfer to 20–100 ms key-down marks untested |
| Motor timing in telegraphy | One instrumented study | Bryan & Harter 1897 (16 operators) | American Morse on a sounder; about 10 ms resolution |
| Reception cognition | Rich qualitatively; small samples quantitatively | Bryan & Harter (n = 1–2); Koch (n = 4); WWII training studies (largely not accessed) | No controlled sloppy-fist study; the learning "plateau" is contested |
| Character confusions | One large clean dataset | Rothkopf 1957 (598 untrained listeners) | No matrices for noisy, hand-sent or trained-operator conditions |
| Aural thresholds | Generic: thorough. Morse-specific: one laboratory series | Montnémery et al. 1991–95 (n = 5–10) | Their SNR definitions unavailable; published figures span about 20 dB |
| Human versus machine | Old and few | Hagger 1979; Montnémery et al. 1995 | Predates modern decoders |
| HF propagation | **Thorough** | ITU-R F.1487; Watterson et al. 1970; Leicester sounder papers | Mark-length distortion on real skywave not measured |
| Radio noise | **Thorough** (statistics) | ITU-R P.372; NTIA amplitude-probability reports | On/off-keying error rates in measured atmospheric noise not found |
| Interference density | Measurable from open data | Reverse Beacon Network archives (analysed in this pass) | Lower bounds; skimmer selection effects |
| Transmitter and receiver artefacts | Practice-grade | QST/QEX, ARRL Lab reviews, software | Chirp, hum, backwave and FM capture unquantified |

**Verdict.** The physics of the channel and the general science of hearing and timing are mature. The Morse-specific layer on top of them is mostly practice literature, small-sample studies and decoder-motivated summaries:

- how people actually key International Morse;
- how trained listeners cope with bad fists in noise;
- how equipment distorts element lengths.

---

## 3. Human sending variability

Detailed evidence: [note 10](research_notes/10-hand-sending-timing-measurements.md). Instrument mechanisms: [note 11](research_notes/11-keying-instruments-and-motor-timing.md).

### 3.1 The evidence base

| Source | Material | Scale | What it gives | Access | Class |
|---|---|---|---|---|---|
| Meisel et al. (TSC) 1976, via Bell 1977 | Laboratory hand-keyed samples | 55 samples | Speed change per 10 mark-space pairs; error at the optimum threshold; shape of the duration densities; key-type effects | Secondary only; the report is not public | TR |
| Bell 1975 | On-air amateurs | n = 2 | Dots and element spaces least variable | OCR | TH |
| Bell 1977 | Model fitted to the TSC findings | — | Laplacian durations; speed increments conditioned on key state | OCR | TH |
| Hickey 1976 | Test messages | n = 1 per key type | Ratios; letter and word spaces overlap; four bug sub-populations | Poor OCR | TH |
| Gold 1959 (MAUDE) | Messages from 184 operators | Decoder outcome | 90–95% decoded readably; spaces after dots longer (via Hickey) | Abstract | PR |
| Blair 1959 | One "typical operator" | Histograms | Four-cluster histogram shape | Via Althoff 1973 | PR |
| Guenther 1973/74 | Three hand-key sessions of 10–15 min | Graphs only | Letter and word spaces overlap heavily; dash length depends on the type of the following space | Via Hagger and Hickey, and the Pich digitisation (note 60) | TH |
| Koch 1935/36 | Four experienced operators sending a fixed letter sequence | Graphs and a comparison table | Averaged dot, dash and gap measures | Via Santos 2023 (with scan) | TH |
| Hagger 1979 | UK TAMUS HF intercept tapes (36, about 400 characters each); key-recorded CTS tapes; 40 MEXFAC tapes | 23 tapes tabulated | Class-mean ratios by key type; machine agreement with operator copy | Read | TH |
| Hindman & Cantley 2026 (TEMPO) | 44 off-air amateur recordings | 27,323 word-level ratios | r, ω and σ_elem per recording | Read; open access | PR |
| Taiwanese assistive-technology group | Single-switch users with disabilities | E.g. 3 users × 15 samples | Decoder limits and recognition rates | Abstracts; one full text | PR |
| Bryan & Harter 1897 | American Morse, 16 operators | About 20,000 intervals | Motor mechanisms only (section 4.4) | Scan | PR |
| cw-morse1 (Hugging Face, 2026-12-14) | Off-air audio from one contributor | 1,811,576 intervals | Clip-level ratio and jitter statistics | Dataset card and statistics only | D |
| Windle 1955; Keller & Herbert 1945 | Sending variation; quality of signal formation | Unknown | — | **Not accessed** | PR; TR |

Windle (1955) is probably the most directly relevant psychology paper on sending variation. It was not accessed, and no abstract was found.

### 3.2 Measured ratios, spacing and jitter

| Quantity | Value | Conditions | Label | Source |
|---|---|---|---|---|
| Speed change between successive 10-pair segments | About 2.5 WPM on average; 8–10 WPM "not uncommon" | TSC laboratory data, hand-sent | measured, secondary | Bell 1977 |
| Error of dot/dash and element/character-space decisions at the optimum threshold | 1.35% average | 55 hand-keyed samples, speed-conditioned | measured, secondary | Bell 1977 |
| Dash:dot ratio of class means, manual | 1.74–4.67 (median 3.34) | 8 HF intercept tapes, after filtering, envelope detection and an adaptive threshold | derived ([calc](calculations/10-hagger1979-table5-3-ratios.out.txt)) | Hagger 1979, Table 5.3 |
| Character/element-space ratio, manual | 2.16–4.20 (median 3.00) | as above | derived | Hagger 1979 |
| Dot/element-space ratio, manual | 0.29–1.59 (median 0.87); weight 0.22–0.61 | as above | derived | Hagger 1979 |
| Dash:dot ratio, bug | 2.38–3.27 (median 2.97); character/element 2.87–6.67 (median 5.17) | 7 tapes | derived | Hagger 1979 |
| Dash:dot ratio, **automatic** (machine-sent, received over HF) | 2.29–3.56; character/element 1.98–8.62; dot/element 0.40–2.25 | 8 tapes | derived | Hagger 1979 |
| Per-word dash:dot ratio r, pooled | Mean 3.61, median 3.03, SD 1.82, p5–p95 2.58–5.97 | 36 off-air recordings, 10.6–57.5 WPM, six key styles | measured | Hindman & Cantley 2026 |
| Per-recording mean r | 2.78–6.63; high-speed net 3.17–3.45 | as above, plus 8 net recordings | measured | TEMPO data |
| Element jitter σ_elem | Mean 0.209, median 0.191, p5–p95 0.050–0.430, maximum 0.477 Tu | 36 recordings | measured | Hindman & Cantley 2026 |
| Paddle/keyer floor of the same method | σ_elem 0.038–0.118 Tu; within-recording SD of r 0.16–0.89 | 8 fast paddle/keyer recordings | measured; reading it as a floor is an inference | TEMPO data |
| Group means (r̄, s_r, σ_elem) | Slow nets 3.97, 1.79, 0.212; fast paddle/keyer 3.13, 0.38, 0.071; bug 4.11, 0.92, 0.111; slow mixed 4.30, 2.00, 0.337; slow sideswiper 4.93, 2.55, 0.298 | Per group | measured | Hindman & Cantley 2026, Table 8 |
| Hand key, single sample | Dash 3.6, intra-character space 1.1, letter space 3.8, word space 5.6 units; letter and word spaces "thoroughly intermixed" | One test message | measured (n = 1) | Hickey 1976 |
| Bug, single sample | Dash 3.9, word space 6.0 units | One test message | measured (n = 1) | Hickey 1976 |
| Bug "TEST" at about 25 WPM | Dots 47–51 ms, dashes 144–145 ms, intra-character 47–51 ms, inter-character 160–211 ms | One protocol example | anecdotal | Kerr, CWCom protocol note (note 60) |
| Off-air clip statistics | Dash/dit median 2.97–3.01, SD about 0.3; element jitter median about 2% | Validation and test splits | measured (automatic) | cw-morse1 card (note 60) |

**What these ranges show:**

- Hand-sent class means straddle the nominal 3 widely. Individual words go far beyond it.
- Fast keyer-timed sending sits close to nominal. Its measured jitter is mostly the measuring chain.
- cw-morse1's narrow per-clip ratio spread (SD about 0.3) and 2% jitter suggest mostly keyer-timed material. This is an inference: its sender types are not labelled. TEMPO's per-word r has SD 1.82, so the two corpora measure different populations (section 9.6).

### 3.3 Variation within a word, phrase and transmission

This is the user's central question. The answer is that the literature documents variation at every scale, but quantifies it only at the segment and recording level.

**Within a character:**

- Inner dots are produced more consistently than first or last dots. Bell reports this held for almost every operator [measured, secondary].
- Element spaces after a dot are less variable (TSC) [measured, secondary].
- Bug intra-character spaces fall into four sub-populations: automatic dot to dot, dot to manual dash, dash to dot, and dash to dash. Only dot-to-dot is regular (Hickey) [measured, n = 1].
- Named "swings" stretch particular dashes or junction spaces. Examples are a dragged first dash in C and a drawn-out second dash in Q (Pierpont ch. 15) [anecdotal].
- In 1897 American Morse, position-dependent variation of nominally identical dots ("inflection", 0.035–0.18) was *not* smaller in experts. Random variation was (Bryan & Harter) [measured; mechanism evidence only].

**Within a word:**

- TEMPO measures one ratio per word. Most of its scatter is not a stable property of the sender:
  - In the main group, the word-weighted within-recording SD of r is 1.66, against a between-recording SD of 0.74. So 84% of the variance lies within recordings. In the high-speed group it is 99% [derived from the per-recording table, [calc](calculations/10-tempo2026-per-recording-summary.out.txt)].
  - Part of this is estimator noise. With independent Gaussian jitter s, a word with one dot and one dash gives SD(r) ≈ 0.63 at s = 0.2 Tu and 1.36 at s = 0.43 Tu. A word with four dots and three dashes gives 0.32 and 0.69 [theoretical].
  - Within-recording SDs of about 0.2–1.3 for paddle and high-speed operators are therefore largely what jitter alone predicts.
  - Only the slow straight-key, sideswiper and cootie recordings (s_r ≈ 2–5) clearly need more. The possible causes are genuine ratio drift, very long dashes on some characters, split or merged marks under fading, or misread elements. The published table cannot separate these.
- Mean ratio and its scatter are strongly linked (Spearman +0.83 across recordings). So does jitter with ratio scatter (+0.73). High-ratio senders are driven by a heavy right tail of long-dash words, not a uniformly stretched dash [derived; inference from summary statistics].
- **No study has measured the correlation between dot length and dash length inside a word.** No study has measured familiar-word versus call-sign or number timing either.

**Within a phrase:**

- Within-recording SD of the word speed factor ω ranges 0.03–1.61 across recordings. For speed, 96–99% of variance lies within recordings [measured; derived].
- Letter and word spaces overlap heavily in hand sending (Hickey; Guenther via Pich).
- Bryan & Harter's word/letter-gap ratio was 1.11–2.09, against an ideal of 2 in their scheme.
- Deliberate personalisations exist. Examples are a long first dash in "DE" between call signs and keyer users speeding up "5NN" (Hinson 2022) [anecdotal].

**Within a transmission:**

- Speed changes about 2.5 WPM on average per ten mark-space pairs, and 8–10 WPM steps are not uncommon (TSC) [measured, secondary].
- Operators start slowly and speed up once rhythm is established, and vary speed with message type (Althoff 1973) [anecdotal].
- Speed and duration distributions depend on alertness, fatigue, traffic importance and intended recipient (Bell 1977) [expert opinion, secondary].
- Motor-timing science predicts slow 1/f-type drift of the unit length (Gilden et al. 1995) [theoretical transfer, untested on Morse].
- **No fatigue or time-on-key curve exists.**

**Between sessions.** Fist stability across days, keys or fatigue is unquantified. WWII TINA analysts relied on it, but no accuracy figures survive in accessible sources (section 3.6).

**Consequences for error rates** [theoretical, [calc](calculations/10-tempo2026-per-recording-summary.out.txt)]. Assume independent Gaussian jitter, a fixed 2 Tu dot/dash threshold, and no drift:

| Jitter s (Tu) | Misclassified elements at r = 3 | Dashes read as dots at r = 2.5 |
|---|---|---|
| 0.20 (TEMPO median) | about 3 × 10⁻⁷ | 0.6% |
| 0.43 (TEMPO p95) | 1% | 12% |
| 0.575 (TEMPO stress setting, modelled) | about 4% | about 19% |

- TSC's 1.35% optimum-threshold error corresponds to an equal-variance Gaussian SD of about 0.45 Tu. Bell's Laplacian model gives SD 0.39 Tu.
- Real errors are dominated by ratio and speed drift and by overlap between space classes, not by stationary jitter. These figures are lower bounds for poor senders.

### 3.4 Sloppy sending: failure modes, but no frequencies

**Documented failure modes** (notes 10 Q6 and 11 §1):

- **Weight errors.** Light ("choppy") weight shortens marks and lengthens spaces; heavy weight does the reverse.
- **Distorted ratios.**
- **Missing spaces.** Letters run together, as in "DROM" for "DR OM", or CQCQCQ with no letter spaces.
- **Inserted spaces that split characters.** X can read as "DT", and L as an E-D-like pair.
- **Extra or missing dots in long runs:** H/5, S/H, B/6, V/4, Z/7.
- **Missed first or last elements:** J/1, C/Y, P/J, W/J.
- **Clipped first elements** from slow transmit changeover. A 5 can become H, or CQ become "FQ".
- **Key-bounce split marks.**
- **Word spaces sent as letter spaces**, and the reverse.
- **Abrupt speed steps.**
- **Error strings followed by a restart:** eight dots, 8–10 Es, or "?" and a resend.

Sources: Hinson 2022; Pierpont chs. 9 and 17; Bell 1977; Hagger 1979; ITU-R M.1677-1; IARU HST rules.

**Quantitative anchors are few:**

- TSC's 1.35% optimum-threshold symbol error over 55 samples [measured, secondary].
- Bell's definitions of good, fair and poor senders as 1%, 10% and 25% of letters with at least one wrong symbol [modelled].
- Howe's simulated "moderate" sender: element CV 0.2 and 10% letter error [modelled].
- Hagger's machine agreement with operator copy:
  - manual tapes typically 79–89%, with two poor tapes at about 60% and 28–61%;
  - bug tapes about 70–80%;
  - automatic tapes 90% or more.

  Some manual tapes were partly impossible even for a listener who replayed them three or four times [measured].
- IARU HST referees deduct 0.01–0.05 for uneven keying and spacing [prescribed]. They give no timing tolerances.

**Not measured in any population:** the frequency of error signs, restarts, run-together or split characters, or extra and missing dots.

### 3.5 Worst case: unstable senders in the assistive literature

The clearest documentation of senders who break every fixed-ratio assumption comes from single-switch Morse typing by people with disabilities. It is characterised only through decoder limits:

- An early LMS tracker could follow speed changes of only 0.67× to 2× from one character to the next. Beginners and heavily disabled users exceeded this, and recognition fell to about 20% (Shih & Luo 1997) [measured, indirect].
- Three users (cerebral palsy, athetoid cerebral palsy, incomplete quadriparesis) each typed 15 samples. Matches per 100 characters were 21.69, 73.46 and 83.07 for successive algorithms (Yang et al. 2002) [measured].
- Recognition rates for later methods:
  - 93.2% for a teenager with cerebral palsy;
  - 97.2% for an amputee using a prosthesis;
  - 99.2% for a skilled expert (Fuh & Luo 2001) [measured];
  - 94% for a variable-ratio predictor, per a search excerpt of a JMBE 2002 paper [unverified].
- The long:short ratio itself drifts within a session (Hsieh, Luo & Mao 2000; Wu & Luo 2002) [qualitative].

**Limits of this evidence.** These are recognition rates of algorithms, not timing statistics. They should not be converted to CVs. The population, single-switch input and slow speeds also differ from radio CW. The literature bounds the worst case qualitatively: speed changes of more than twofold between characters, a moving ratio, and spurious or stretched elements from involuntary movement.

### 3.6 Individuality of the fist

Fists are strongly individual:

- TSC found individual operators' duration densities non-Gaussian, with no general normalisation. Averaged over operators, they approach a Gaussian [measured, secondary].
- Bell found the distributions depend on key, traffic and recipient.
- In 1897, even the single letter V was enough to identify each of 16 American Morse operators by its ratio profile [measured].
- WWII Allied "TINA" analysts measured dot and dash lengths and the ratios between adjacent elements from undulator tape and 35 mm film, and matched operators by eye and memory. The method reportedly failed against semi-automatic keys and uniformly trained senders. No accuracy figures survive in accessible sources (Proc) [hobbyist history].
- An NSA article records experimentation with fist recognition. It proposes procedural "chatter" habits as a fallback identifier (Stoffel) [A].

**Not found:**

- a modern peer-reviewed fist-biometrics study. One student project reports 97% identification accuracy on *simulated* keyers only (Tiresias);
- any measure of session-to-session stability.

---

## 4. Keying instruments and motor timing

Detailed evidence: [note 11](research_notes/11-keying-instruments-and-motor-timing.md) and [calculations/11-morse_timing_mechanisms_output.txt](calculations/11-morse_timing_mechanisms_output.txt).

### 4.1 Which timing quantities each instrument leaves to the hand

| Instrument | Machine-made | Human-made | Characteristic distortion | Evidence |
|---|---|---|---|---|
| Straight key | Nothing | Dot, dash, intra-character gap, letter gap, word gap | Ratio compression or exaggeration, spacing compression, unreliable counts in dot runs, key bounce | Bryan & Harter (mechanism); Hickey n = 1; TEMPO slow groups |
| Sideswiper (cootie) | Nothing | All five, with alternating motion | Practitioners report converging dot and dash lengths; highest TEMPO scatter (s_r 2.55) | KA9S [H]; TEMPO; otherwise unmeasured |
| Bug | Dot-train rate and dot/gap split | Dot count, dashes, all spaces | Long dashes: a pendulum faster than the operator's tempo gives an apparent ratio of about 3.5–7.5 [theoretical, calc §13]. Also dot-count errors, swings, four intra-character sub-populations | Hickey; Hagger; W7IS |
| Paddle + electronic keyer | All within-character marks and gaps | Element selection; letter and word gaps (partly regularised by autospace) | Discrete substitutions from Mode A/B mismatch (R↔A, C↔K), extra or missing elements from memory timing, merged letters when the human letter gap falls below about 1–2 units | Emm 2004; Olson; K3NG source |
| Keyboard or computer | Everything | Nothing (text only) | Settings, buffering, software jitter. When the typist is slower than the transmission rate, the typist sets the character and word spacing | Hagger pp. 3–4 |

**Implications of the instrument classes:**

- The variance structure differs *qualitatively* between instrument classes, not just in size.
- The instrument also sets a speed ceiling. A straight key needs one hand cycle per element. The fastest measured 1890s professionals made 7.2–8.1 key closures per second, equivalent to about 31–35 WPM International [derived, indicative]. Hand-movement counts for the alphabet and digits are 132 (straight key), 87 (bug), 73 (non-iambic keyer) and 65 (iambic keyer), per K7QO via Emm.
- How the instrument classes divide the population is unknown. No survey of hand-keyed versus keyer versus computer-keyed CW exists. The SKCC's about 31,600 cumulative manual-key member numbers show only that a substantial hand-keying population exists (note 70).

### 4.2 Legitimate machine departures from nominal

Keyers and radios expose controls that depart from 1:3:1:3:7 by design [prescribed by manufacturer documentation]:

- dash:dot ratio about 2.4–4.5;
- proportional weighting 10–90%;
- fixed key compensation and first-element extension of 0–250 ms (WinKeyer3);
- a 6-unit contest word space;
- letter-space extension;
- Farnsworth spacing, with letter gaps of 7–27 units and word gaps of 17–62 units at learner settings;
- speed changes buffered at word boundaries;
- speed-dependent automatic weighting: Kenwood AUTO uses 2.8 at 24 WPM or slower, 3.0 in between, and 3.2 at 45 WPM or faster;
- deliberate randomisation: the K3NG keyer's QLF mode multiplies dots by U(0.75, 1.25) and dashes by U(1, 2).

**What this means for "machine" CW:**

- Defaults are usually nominal, so machine CW is nominal *up to a station-specific multiplicative and additive distortion*, constant over a transmission.
- Perfect regularity is not proof of machine origin, and irregularity is not proof of a human.
- Two different weighting algebras are in use. One is proportional (scaled with the unit length); the other is additive in milliseconds.
- What settings operators actually use is unmeasured.

### 4.3 Additive offsets after the keyer

Most modern transceivers delay keying by a roughly constant few milliseconds, which preserves element lengths. Several mechanisms do change them [measured on single rigs, or theoretical]:

- **QSK shortening.** On a 1990s rig, receive-to-transmit switching took 15 ms and transmit-to-receive 3 ms, a 12 ms loss per element (Wolbert, K6XX, TS-950). At 40–50 WPM this makes dots 40–50% short and the apparent dash:dot ratio 4.3–5.0, with a perfect keyer [derived, calc §7]. The 8 ms Elecraft K3 TX delay figure is a user's claim.
- **First-element chopping** occurs after receive periods longer than the rig's recovery time. ARRL Lab reviews confirm it on specific rigs. WinKeyer3 offers up to 250 ms of compensation, which implies large chops exist.
- **Envelope and threshold interaction.** With raised-cosine edges of ramp time τ, the apparent mark length shifts by up to ±0.6τ between 10% and 90% slicing thresholds. That is ±4.7 ms for an 8 ms ramp [theoretical].
  - Grammer (1966) measured the same effect directly. With 5 ms edges at about 20 ms elements, a dot sliced 1 dB down read 15 ms, with a 25 ms space [measured].
- **On/off delay asymmetry.** One 2024 ARRL Lab measurement found 1.5 ms on and 3.6 ms off for a first dot, about +2 ms per mark. That is 10% of a dot at 60 WPM (Danzer 2024) [measured].
- **Remote and software keying.**
  - One remote-keying protocol quantises durations in 1/4/16 ms steps (DL4YHF).
  - Operating-system scheduling and USB-serial latency make software keying "choppy" in forum reports.
  - The jitter distributions are **unmeasured**.

Shortened marks lengthen the following gaps by the same amount when the period is conserved. Post-keyer distortion is therefore an additive millisecond offset applied with opposite signs to a mark and its following space. Its relative effect grows with speed.

### 4.4 What motor-timing science predicts

This subsection transfers results from tapping and rhythm research to key-down and key-up durations. The transfer is plausible but has **not been tested on Morse** [theoretical, calc §2–6].

- **Variance by element.** A generalized Weber law, var = k²T² + σ₀², fits produced intervals. For practised tapping k ≈ 0.04 (Green, Ivry & Woodruff-Pak 1999: 0.039).
  - With σ₀ = 5–10 ms it predicts, at 25 WPM, CVs of about 0.11–0.21 for dots and intra-character gaps, 0.05–0.08 for dashes and letter gaps, and 0.04–0.05 for word gaps.
  - At 35 WPM the dot CV rises to 0.15–0.29.
  - So short elements carry the largest relative jitter at high speed.
- **Random jitter is not the main risk for practised senders.** With these parameters, random dot/dash crossings of the 2-unit midpoint occur at most once in 10⁷ even at 35 WPM. Percent-level crossings need novice-like parameters (k ≥ 0.15, σ₀ ≥ 15 ms). Real errors come from *systematic* distortions: ratio compression, spacing compression, position-dependent inflection and drift.
- **Mark/space anti-correlation.** In the Wing–Kristofferson two-level model, each press and release is a motor event. Extending it this way makes each mark negatively correlated with its following gap: −0.41 for equal press and release noise, −0.72 when release noise dominates. Onset-to-onset intervals then carry less noise than either.
- **Drift.** Produced intervals show 1/f-type fluctuation (Gilden et al. 1995). Practice reduces both drift and local jitter (Madison et al. 2013).
- **Pull toward simple ratios.** Produced rhythms are pulled toward small integer ratios, especially 1:2, and short fractions are overproduced (Repp, London & Keller 2012; Jacoby & McDermott 2017). In Morse, the within-character onset intervals are already 1:2 (dot plus gap is 2 units; dash plus gap is 4). The theory therefore predicts stable onset rhythm but compressed mark ratios below 3. Bryan & Harter's median dash of 2.64 dots is consistent with this, but no study has tested it.
- **Expertise.** Random variation falls with skill, but intentional individual patterning does not (Bryan & Harter). Experts have low jitter and a strong, stable, personal "template". Novices have high jitter and exaggerated ratios; one 5-month student sent dashes of 4.66 dots.
- **Runs of identical elements.** Counts are unreliable even for experts. In 1897, the six-dot American "6" was sent with 5.0 to 12.2 dots on average across operators. Run *duration* is controlled better than run *count* [measured, American Morse]. The International analogues are H, 5, S, B, 6 and the error sign.
- **Speed.** Speed was gained mainly by shortening the long elements (Bryan & Harter). Ratios and spacing therefore change with speed within one sender.

**Bryan & Harter 1897 values** [measured; American Morse on a sounder, 11 OCR-consistent operators, ratios to each operator's mean dot]. *These describe motor mechanisms only. They are not International Morse parameters.*

| Quantity | Range | Median |
|---|---|---|
| Dash | 2.27–3.47 | 2.64 |
| Intra-character gap | 0.70–1.24 | 0.95 |
| Letter gap | 1.92–5.32 | 2.71 |
| Word gap | 2.87–6.76 | 4.15 |

The dot CV-equivalent was 0.034–0.147 and fell with skill [derived].

### 4.5 Fatigue, injury, tremor and age

- **Telegraphists' cramp.** An Australian survey found occupational cramp in 14% of 516 telegraphists. Of those with cramp, 74% reported difficulty with Morse (Ferguson 1971) [measured]. The condition is now classed with task-specific focal dystonias (Torres-Russotto & Perlmutter 2008). It is a plausible origin of the uncontrolled long dot runs reported in 1897 [inference].
- **Tremor.** Tremors of about 4–12 Hz (Deuschl et al. 1998) have periods of 80–250 ms, comparable to dot durations at roughly 5–25 WPM. **No study of tremor effects on keying was found.** The predicted effects are quasi-periodic modulation of marks and extra contact closures; with a keyer, each extra closure becomes a full machine-timed element [theoretical].
- **Age.** Laboratory tapping shows age-related timing changes only late in life (Turgeon & Wing 2012). There are no Morse-specific age data beyond 1897 informant opinion.
- **Fatigue.** Not searched (budget). It is named qualitatively by Bell and Pierpont.

### 4.6 American Morse is not International Morse

American Morse has extra element classes: a long intra-character gap, a long dash and a longer zero dash. It was sent on sounders with light landline dots. Its timing data — Bryan & Harter, and MorseKOB-type landline recordings — are valid evidence for mechanisms: variance against skill, inflection, unreliable run counts and non-proportional speed scaling. They would mis-set dash and gap priors if used as International Morse parameters (note 11 §6).

---

## 5. Human reception and cognition

Detailed evidence: [note 20](research_notes/20-human-reception-and-cognition.md).

### 5.1 Units, delay and rate tuning

**Units and delayed commitment** [measured qualitatively; small samples]. Skilled receivers build a hierarchy of letter, word and phrase habits. They deliberately copy behind the signal (Bryan & Harter 1897, 1899; n = 1–2 learning curves plus interviews). Disconnected material — figures, cipher, call signs — cannot use the higher units and stays hard. Keller (1958) challenged the famous learning "plateau"; it should not be treated as established.

**Rate-tuned templates** [measured, n = 4, secondary via Pierpont]. Koch tested four experienced operators on perfectly timed German Morse:

| Speed | Recognition |
|---|---|
| About 5 WPM | Hardly any characters recognised |
| 7 WPM | 40–60% |
| 10 WPM | About 95% |
| 12 WPM | 100% |

Doubling the gaps between letters restored recognition. Character templates are therefore tuned to the rate of the character pattern, slower is not always easier, and inter-character gap length is a strong segmentation cue.

US Army training doctrine (TM 11-459, 1957) warns against copying too close behind the signal and names "dotting errors" above 15 groups/min [institutional].

**Copy-behind spans** of 1–2 words, or 6–12 for exceptional experts, and expert accounts of reading through bad fists and fading are testimony, not measurement. The quoted degradations — 25 to 15 WPM in static, 50 to 10 WPM on a bad fist — are uncontrolled. A study by Guediche & Fiez (2021) is the closest to a controlled result: Morse comprehension tracked short-term item memory independently of perceptual fluency [measured, abstract only].

### 5.2 Which characters are confused

Rothkopf's 1957 36×36 same/different matrix is the only large public Morse confusion dataset found. It used 598 untrained listeners and clean machine timing. Re-analysis [derived, [calc](calculations/20-rothkopf_morse_confusions.out.txt)]:

- Identical pairs were judged "same" only 89.4% of the time, so the scale includes response bias.
- Mean P(same) by the kind of difference between two codes:

| Difference | Mean P(same) |
|---|---|
| One dot↔dash substitution, same length | 0.471 |
| One inserted or deleted **dot** | 0.334 |
| One inserted or deleted **dash** | 0.196 |
| All other pairs | 0.120 |

- The most-confused pairs were 9/0 (0.795), D/K (0.770), B/6 (0.770), B/X, C/Y, J/P, G/O, H/5, Q/Z and V/4.

Wish (1967) and Shepard (1963) organise perceived similarity by three dimensions: overall length, dot/dash composition, and whether the code starts with a dot or a dash.

**No confusion matrix was found** for trained operators, noise, fading, hand-sent timing, other speeds, or prosigns. The Rothkopf timing is itself uncertain: the dataset documentation implies 24 WPM, while a secondary listing says 20 WPM (section 9.9).

### 5.3 Human thresholds, normalised

Published human CW threshold figures span about 20 dB. The table re-expresses them as key-down SNR in 2500 Hz where the notes allow.

| Figure | Criterion | Speed | SNR2500 | Label and class |
|---|---|---|---|---|
| Steady-carrier audibility (critical-ratio theory at 500–700 Hz; Pierpont's 3000/50 Hz arithmetic) | Hearing a steady tone, not copy | — | −17 to −19 dB (Pierpont arithmetic −17 dB) | theoretical / derived; B |
| One 20 WPM dot (60 ms), ear model at 600 Hz | Audibility of one dot | 20 WPM | about −13 dB (−16 to −11.5 for integration times of 100–300 ms) | theoretical |
| ZRO satellite tests, by ear | Copy of digit groups sent three times | 10 WPM | −18 dB | reported; H/M (PA3FWM 2015) |
| K1JT 2008, EME "best human operators" | Unstated | Unstated | −18 dB | expert estimate; C |
| K1JT 2002 and SimJT guide | Weakest copyable; "marginal" | Unstated | −11 dB; −15 dB | snippet-level; M/SW |
| K9LA 2018 bench test | Perfect copy | Unstated | −12 dB (−2 dB in 250 Hz) | anecdotal measurement; H |
| Siwiak & Pontius 2013 | 95% correct "PARIS" groups | Unstated | −4.8 dB (9.2 dB in 100 Hz) | modelled; M |
| ITU-R F.339-8, A1A aural reception, 8 Bd (about 10 WPM) | Service planning, 90% of time | About 10 WPM | −3.0 dB stable (31 dB-Hz); +4.0 dB with fading (38 dB-Hz) | prescribed; STD |
| Ideal noncoherent matched filter | 1% / 10% element error | 20 WPM | −10.4 / −14.6 dB | theoretical |
| Ideal matched filter, slow Rayleigh fading | 1% element error | 20 WPM | +3.5 dB | theoretical |
| RBN skimmer reporting floor | Spot validation | Mixed | about −3 dB (4 dB in 500 Hz) | measured; D |

Theoretical rows: [calculations/20-aural_cw_threshold_theory.out.txt](calculations/20-aural_cw_threshold_theory.out.txt) and [calculations/30-ook-detection-limits-output.txt](calculations/30-ook-detection-limits-output.txt).

**Not normalisable:**

- Montnémery's lowest test SNRs of −13 and −14 dB (SNR definition not given);
- Smith's 1964 6.4 dB, cited by Richards 1968 (definition and bandwidth unknown);
- expert claims of copy "10 dB below the noise" (bandwidth unspecified);
- forum claims at FT8-reported levels below −20 dB, or at 0 dB.

**Why the span is about 20 dB.** The figures differ in:

- criterion: audibility, versus near-error-free random groups;
- speed;
- bandwidth reference;
- key-down versus average power;
- context: repeats, expected call signs, limited vocabulary.

They do not show a 20 dB range in the human.

The −18 dB "best human" figure implies only 3.8 dB of energy per dot at 20 WPM. That is below what an ideal *coherent* detector needs for 10% element error (5.2 dB). It is credible only for slow, repeated or expected material, where copy rests on context rather than per-element decisions [theoretical].

### 5.4 Psychoacoustics measured on Morse

The Lund series (Montnémery et al. 1991–95; n = 5–10 per study) is the only controlled laboratory work found [measured]. Its findings:

- Recognition falls with rising speed and falling SNR, following short-tone audiometry relations.
- Lower pitch is better: 500 Hz, sometimes 250 Hz, beats 1–2 kHz.
- The best listening level is about 70 dB SPL.
- Antiphasic signal against in-phase noise (NoSπ) gives the best recognition, at 500 Hz.
- Telegraph operators with high-frequency hearing loss were worse at low SNR.

Washburn (1995, AFIT) also found 500 Hz and 70 dB SPL best for intercept operators. Richards (1968) found Navy radiomen's copy stayed steady down to a critical SNR in white noise, then fell sharply. Simulated atmospheric noise caused no appreciable loss at the SNRs tested.

**Not found:**

- human copy under Rayleigh fading or as a function of fading rate;
- copy of one signal among several as a function of frequency separation;
- copy at speed from irregular fists.

The only quantitative fading figure for aural CW is ITU-R F.339's planning allowance of +7 dB.

### 5.5 Human versus machine

- Montnémery et al. (1995): humans beat early-1990s electronic decoders at low SNR below about 100 signs/min (about 20 WPM).
- Hagger (1979): machine transcription reached about 70% of operator copy on manual Morse, against 95% or better on automatic Morse (thesis abstract). The per-tape figures appear in section 3.4.
- A 1970s DTIC thesis recommended hybrid human–machine use [snippet].

**No comparison of skilled operators with modern Bayesian or neural decoders was found.** The current frontier is unknown.

**The structural differences are clear:**

- Machines can decode many simultaneous signals.
- Machines are not limited by short-term memory on random groups and call signs; humans fall to about 3–4 items there.
- Machines do not tire.
- Humans adapt to fists and use context.

### 5.6 Neuroscience and touch

Imaging treats learned Morse as a non-lexical "reading by ear" route into the language network [PR, abstracts]:

- Schlaffke et al. 2015, and Junker et al. 2020–2024;
- Maier et al. 2004, with four experts who read Morse as well as print.

**Correction:** Schmidt-Wilcke et al. (2010) is a learning study in 16 *novices*, not a study of operators. Note 20 corrected the brief on this point. No imaging study of experts copying at speed, in noise or from irregular fists exists. Tactile and vibrotactile Morse reception has been measured (Tan et al. 1997), but it is outside this report's radio scope.

---

## 6. The radio and equipment channel

Detailed evidence: [note 30](research_notes/30-channel-and-equipment-impairments.md) and its calculation outputs. Most quantitative values come from HF data-modem, sounder and radar research, cited through the repository's earlier Fable-5.2 chapters with their primary sources.

### 6.1 HF skywave

**Fading** [measured, prescribed, theoretical]. The 2σ Doppler spread sets the fade rate:

| Condition | 2σ spread | Source |
|---|---|---|
| Moderate | 0.01–0.5 Hz (Watterson's quiet paths: 0.005–0.4 Hz per mode) | Watterson et al. 1970; ITU-R F.1487 |
| Disturbed mid-latitude | 1–2 Hz | ITU-R F.1487 |
| Flutter | 10 Hz | ITU-R F.520; ITU-R F.1487 high-latitude moderate |
| High-latitude disturbed | 30 Hz | ITU-R F.1487 |
| Worst observed | 49.5–73 Hz on an auroral path (instrument-limited) | Fable-5.2 ch. 32 |

Mean −10 dB fade durations for a Rayleigh envelope are 2.1 s at 0.1 Hz, 207 ms at 1 Hz and 21 ms at 10 Hz [theoretical, Rice level crossings]:

- Slow QSB removes whole characters or words.
- Flutter at 10 Hz or more removes or splits dots and inserts false short spaces inside dashes.

**Doppler shift:**

- ±0.1–0.3 Hz is typical.
- About 3.4–3.9 Hz occurs briefly in flares, changing at 0.1–0.25 Hz/s (Chum et al. 2018).
- One high-latitude event reached 13–25 Hz (NRL).

**Multipath.** Delay spread is 0.1–3 ms in nearly all conditions and 7–12 ms in the worst high-latitude cases. Two-ray notches at 3 ms or less are at least 330 Hz apart, so fading is flat across a CW signal except in the worst tails [derived].

**Discrete echoes** are the impairment most specific to Morse:

- The long-path minus short-path delay is 7–125 ms, depending on distance [theoretical].
- A 28 MHz long-path echo arrived 130–140 ms after the short path and only about 3 dB weaker (Egano 2016) [measured, single station].
- A long-delayed echo of about 220 ms reached near S9 (Codella 2009) [anecdotal].

Each echo repeats elements one to four dots later, filling spaces and merging dots into dashes.

**Mark-length distortion at a fixed threshold** [theoretical]. With a 50 Hz Gaussian filter at 40 WPM, level errors of −4.4 to +12 dB change apparent mark length by −34% to +41% of a dot. A threshold that tracks the current amplitude removes most of this.

**No measurement of Morse mark and space distortion on real skywave was found.**

### 6.2 Noise

External noise sets the HF floor and varies by tens of dB with site, time and frequency (ITU-R P.372). Impulsiveness is measured by Vd. In a 250 Hz bandwidth:

| Condition | Vd |
|---|---|
| Moderate | 1.5–4 dB |
| Adverse | 4–7 dB |
| Worst | 8–11 dB |

Noise becomes nearly Gaussian at about 1 Hz bandwidth [derived from P.372 conversions].

**Static crashes and mains noise:**

- Local thunderstorms are outside P.372. A flash produces impulse clusters spread over about a second. In a CW receiver these become bursts of 0.1–3 s that mimic marks and capture AGC.
- Man-made noise has 20 ms mains-periodic structure.

**Effect on decisions.** Impulsive noise mainly creates false marks in spaces. Gaussian noise with fading mainly removes marks.

**Not found:** on/off-keying error rates in *measured* atmospheric noise.

### 6.3 Interference

These figures come from RBN archives analysed in this pass [measured, [calc](calculations/30-rbn-occupancy-output.txt)]. They are lower bounds, because search-and-pounce and pileup callers are not spotted.

**CQ WW CW 2023, one well-equipped skimmer:**

- 150–176 distinct CQ-calling stations in a 10-minute window over 59–72 kHz;
- 2.4–2.6 per kHz overall, and 3.4–4.0 per kHz in the densest 5 kHz;
- nearest-neighbour spacing median 300–400 Hz;
- 12–22% of neighbours within 200 Hz.

**All 220 skimmers combined:** 8.9–11 distinct stations per kHz per 10 minutes.

**On a non-contest weekday (2023-11-22):** a single skimmer saw 0.9–1.7 distinct stations per kHz (2.0–2.8 in its densest 5 kHz), with median spacing 500 Hz.

**Other interference:**

- Pileup callers cluster around zero beat. The only description is a trainer model with σ = 150 Hz [software].
- FT8 and FT4 bursts.
- Over-the-horizon radars sweeping 10–81 times per second over 12–360 kHz.
- Key clicks from hard-keyed neighbours.

### 6.4 Transmitter artefacts

**Key clicks:**

- 5–7 ms shaped edges were recommended in 1966 and remain the reference (Grammer).
- The 2026 ARRL Clean Signal Initiative benchmark is −20/−40/−60 dBc at 180/300/675 Hz from the carrier at 40 WPM (Spatta 2026) [prescribed].
- A 0.8 ms hard rise was still measured in a 2024 review (Danzer 2024).

**Frequency stability:**

- 1 ppm or better for a warmed TCXO;
- 20–100 ppm uncalibrated;
- 50 ppm allowed for ARDF transmitters, which is ±7.2 kHz at 144 MHz.

**Unquantified:** chirp, hum and ripple, backwave and parasitics. No current measurement series was found (section 11).

### 6.5 Receiver and remote-audio artefacts

- **Filter rise time.** A Gaussian filter's rise time is about 0.68/B: 14 ms at 50 Hz, 7 ms at 100 Hz, 2.7 ms at 250 Hz. It biases mark length at a fixed threshold.
- **AGC.** Attack is about 10–30 ms and release 25 ms to 1.2 s. Fast AGC raises the noise floor between marks. A static crash can hold slow AGC down for 0.1–1 s.
- **Network SDRs.** They add about 2 s of latency. The KiwiSDR client defaults to 4-bit IMA-ADPCM audio; its README describes the audio as uncompressed, contradicting the code [software].
- **Pitch.** The BFO offset is arbitrary.

**Noise blankers.** No measured timing effect of noise blankers on CW elements was found.

### 6.6 FM repeaters and embedded identifiers

Automatic Morse identifiers on FM are tone-keyed audio (MCW):

- 400–2000 Hz tone at 16–25 WPM;
- US amateur automatic IDs limited to 20 WPM;
- US Part 90 IDs at 20–25 WPM with 30–50% deviation;
- 6–20 dB below voice peaks, often under voice, CTCSS and squelch tails of up to 1.5 s.

Mobile fading at VHF/UHF is fast: 5–31 fades per second below −10 dB at 15–30 m/s [theoretical]. Below the FM threshold it appears as noise bursts ("picket fencing") rather than tone-level changes [inference].

**Unmeasured:** FM capture ratios, picket-fencing rates and on-air ID levels.

### 6.7 Other paths

Note 30 §7 and §9 tabulate these:

- **EME:** libration spread from 0.4–4 Hz at 144 MHz to 25–300 Hz at 5.76–10 GHz. The best human operators are credited with about −18 dB.
- **Meteor scatter:** pings of 0.1 s or less at 144 MHz, which drove high-speed CW of 400–2000 WPM or more.
- **VHF aurora:** a rough, hissing note.
- **LEO satellite beacons:** drift of 67–201 Hz/s near closest approach [theoretical].
- **Aviation navaid identifiers:** 1020 Hz at about 7 WPM.
- **ARDF:** 8–15 WPM at a 50 ppm tolerance.

### 6.8 Theoretical detection limits

[theoretical, [calc](calculations/30-ook-detection-limits-output.txt)]

- **Perfect timing, white Gaussian noise.** A 1% element error needs Ed/N0 ≈ 11.4 dB noncoherent (10.3 dB coherent). That is SNR2500 ≈ −10.4 dB at 20 WPM, −16.4 dB at 5 WPM and −7.4 dB at 40 WPM.
- **Practical filtering.** A 500 Hz filter with energy integration costs about 4 dB more at 20 WPM.
- **Slow Rayleigh fading without diversity** raises the 1% point to about +3.5 dB, 14 dB worse.

These bound per-element decisions only. Sequence- and context-level decoding can do better per character (report 01).

---

## 7. Scenario taxonomy: sender, channel and equipment combined

Each row is a factor with sourced ranges. **Worst-case cells combine separately observed values. No source observes them together.** They are stress points, and failing there is informative rather than disqualifying. State SNRs with their bandwidth and on a key-down basis. FM and other-path tables are in [note 30 §9](research_notes/30-channel-and-equipment-impairments.md).

| Factor | Moderate | Hard | Worst (combined stress) | Sources |
|---|---|---|---|---|
| Sender and instrument | Keyboard, keyer, or practised paddle | Practised straight key, bug, cootie; slow nets | Novice, impaired, or switch-user-like sender | §3–4 |
| Speed (population) | 14–38 WPM (non-contest RBN p5–p95, per spot) | 25–41 WPM (contest p5–p99) | 5–60 WPM; Farnsworth learners; meteor-scatter high-speed CW | Note 30 calc; note 70 |
| Dash:dot ratio | 2.8–3.5 (keyer defaults; fast paddle group mean 3.13) | 2.4–4.5 keyer range; manual class means 1.74–4.67; per-word p5–p95 2.58–5.97 | Per-recording means up to 6.63; per-word right tail beyond 6; bug 3.5–7.5 [theoretical]; QSK-induced 4.3–5.0 | Hagger; TEMPO; note 11 calc |
| Element jitter σ_elem | 0.04–0.12 Tu (keyer floor, includes measurement) | 0.19–0.34 Tu (TEMPO median to slow-group means) | 0.43–0.48 Tu measured (p95 to maximum); 0.575 Tu stress [modelled] | TEMPO |
| Space classes | Character/element ≈ 3; word ≈ 7 (6 contest) | Manual character/element 2.16–4.20; letter and word spaces overlap (3.8 vs 5.6 units) | Character/element 1.98–8.62; Farnsworth letter gaps 7–27 and word gaps 17–62 units | Hagger; Hickey; note 11 |
| Weight (dot/element space) | ≈ 1 (keyer weight about 40–60%, usage unmeasured) | Manual 0.29–1.59 | 0.40–2.25 on machine tapes after HF detection | Hagger |
| Speed drift | Steps at word boundaries (macros) | About 2.5 WPM per 10 elements; within-recording SD of ω 0.2–0.7 | 8–10 WPM steps; character-to-character change beyond 2× (assistive) | TSC via Bell; TEMPO; Shih & Luo |
| Discrete sending events | Rare | Mode A/B substitutions; key-bounce splits; 8–10-E error strings | Perseverative dot runs (a 6-dot character sent with up to 12 dots, American Morse); first-element chop | Note 11; Hagger; Bryan & Harter |
| Post-keyer offsets | Constant latency; 5 ms edges | First-element chop; ±0.6τ envelope/threshold; 1/4/16 ms quantisation | 12 ms QSK loss per element at 40–50 WPM; unmeasured software jitter | Note 11 |
| SNR2500 (key-down) | +10 to −5 dB | −5 to −15 dB | −15 to −20 dB | Note 30 §9 |
| Fading | Rician/Rayleigh, 2σ 0.05–0.5 Hz | Rayleigh 1–2 Hz and/or 10 Hz flutter | 30 Hz to 50–73 Hz (auroral, instrument-limited) | F.1487; F.520; ch. 32 |
| Doppler shift | ±0.1–0.3 Hz | ±1–5 Hz; 0.1–0.25 Hz/s | 13–25 Hz; ±60 Hz plume spreads | Note 30 |
| Multipath and echoes | 0.5–1 ms, flat; no echo | 2–7 ms; LP/SP echo 35–125 ms at −3 to −10 dB | 7–12 ms (selective); round-the-world 130–140 ms plus 270 ms; long-delayed echo about 220 ms | Note 30 |
| Noise | Gaussian; Vd(250 Hz) 1.5–4 dB | Vd 4–7 dB; 20 ms mains bursts | Vd 8–11 dB; crash bursts 0.1–3 s | Note 30 |
| Interference | 0.9–1.7 signals/kHz; median spacing 500 Hz | 2.4–4 /kHz; median 300–400 Hz; 12–22% within 200 Hz | Zero-beat callers (σ 150 Hz model); clicks from 0.8 ms-rise neighbours; OTH radar | RBN; Morse Runner |
| Transmitter | 5 ms shaped edges; drift under 1 Hz/min | 1–2 ms edges; 1.5/3.6 ms on/off asymmetry | Chirp, hum and backwave (magnitudes unsourced: parameterise); 20–100 ppm offsets | Note 30 |
| Receiver | 250–500 Hz filter; slow AGC | 50–100 Hz filter (7–14 ms rise); fast AGC; noise blanker on | AGC captured by impulses; ADC clipping; ADPCM audio with 2 s latency | Note 30 |
| Content (for context) | Plain-language QSO | Contest exchanges | Call signs, numbers, random groups (human context fails) | Note 20 |

**Sender rows versus channel rows.** The two blocks are not independent in the evidence. Every off-air sender figure — TEMPO, Hagger and cw-morse1 — already includes some channel and detector effects (section 9.4). Only clean key-contact recordings can separate them.

---

## 8. Background premises: verdicts

| Premise | Verdict | Evidence | Source |
|---|---|---|---|
| Received Morse is "extremely thoroughly studied" | **Holds only for the generic layers** | Channel physics, noise statistics, psychoacoustics and motor timing are mature. International Morse sending timing rests on about five bodies of work, the most systematic inaccessible. Reception thresholds rest on one small laboratory series. | §2–3, 5 |
| PSK31 was more common than Morse before FT8 | **Contradicted** | Club Log: CW 3–9 times PSK in 2011–2016 depending on weighting; about 143 times in 2025 [measured] | Note 70 §1 |
| CW is about as spectrally efficient as PSK31 | **Contradicted as stated** | CW carries about 0.1 bit/s/Hz at any speed, 3–5 times below PSK31. Energy per bit ranges from about equal to 7–10 dB worse, depending on the copy threshold assumed [theoretical / derived] | Note 70 §1, §4 |
| Irregular hand timing defeats decoders | **Supported qualitatively; unquantified today** | Hagger's manual versus automatic agreement; MAUDE and Bell simulations; assistive decoders failing beyond 2× speed change; decoder manuals and RBN guidance. No modern measured miss rate on hand-sent CW. | Notes 10, 70 |
| Automatic CW identifiers are common | **Supported as practice; prevalence unquantified** | US rules allow automatic IDs at up to 20 WPM; controller defaults are 18–20 WPM; no census | Note 70 §1 |
| Vast, "polite", curated on/off timing data exist | **Refuted as stated** | Minimal timing formats exist (CWCom/MorseKOB signed milliseconds; Vail duration arrays), but no curated archive of them was found. The largest public set is cw-morse1: about 1.8 M intervals measured from audio, one contributor, released 2026-12-14, unreviewed. | Note 60 |

---

## 9. Reconciliations and conflicts

### 9.1 Bryan & Harter is mechanism evidence, not International Morse data

The 1897 study is the only instrumented telegraph-timing study. It covered 16 operators, about 20,000 intervals, at about 10 ms resolution. But it used American Morse on sounders, with extra element classes and light landline dots. Its medians — dash 2.64 dots, letter gap 2.71, word gap 4.15 — must not be used as International Morse priors. Its mechanisms transfer: skill-dependent random variation, skill-independent inflection, unreliable dot-run counts, and speed gained by compressing long elements.

### 9.2 Schmidt-Wilcke 2010 studied novices

The brief described Schmidt-Wilcke et al. (2010) as an operator study. Note 20 corrected this: it is a learning study in 16 novices. Only Maier et al. (2004) imaged experts (n = 4), and that study did not involve noise or speed.

### 9.3 Which spaces are longer: conflicting early claims

- Gold (1959), via Hickey: spaces after dots are longer than spaces after dashes.
- TSC, via Bell: element spaces after dots are *less variable*. This is a different property and does not contradict Gold.
- King's FAST decoder (1978), via Hagger: spaces between dashes are longer in bug and some manual sending.
- Guenther, via Pich: dash length depends on the type of the *following* space.

These are compatible if the effect depends on key type and on both neighbouring elements, but **no accessible source resolves it with measurements**. A dash-to-dash effect is expected from the bug's mechanics, since both dashes are manual.

### 9.4 Channel and detector bias is as large as human variation

Hagger's eight *machine-sent* tapes, received over HF, showed:

- dot/element-space ratios of 0.40–2.25, against a manual range of 0.29–1.59;
- character/element ratios of 1.98–8.62.

Some of the character-spacing spread reflects keyboard Morse, where the typist sets letter and word spacing (Hagger pp. 3–4). The dot/element imbalance on machine-timed elements is detection bias.

TEMPO's machine-timed paddle/keyer group still showed σ_elem of 0.04–0.12 Tu. Timing statistics fitted to off-air audio therefore absorb channel and detector "weight" errors. Human motor jitter is better read as the excess over that floor.

### 9.5 RBN speed medians depend on definition and day

| Source | Day and scope | Definition | Median (WPM) |
|---|---|---|---|
| Note 30 ([calc](calculations/30-rbn-occupancy-output.txt)) | 2023-11-25, CQ WW CW Saturday | Per spot, all CW spots | 31 (p5 25, p95 38, p99 41) |
| Note 30 | 2023-11-22, Wednesday | Per spot, all CW spots | 25 (p5 14, p95 38) |
| Note 60 ([calc](calculations/60-rbn_day_summary_20260120.out)) | 2026-01-20 (Tuesday) | Per spot, all CW spots | 24 (p10 16, p90 32) |
| Note 70 ([calc](calculations/70-rbn_day_speed_distribution.out.txt)) | 2026-11-17, Tuesday | Per spot, non-beacon | 23 (p10 17, p90 31) |
| Note 70 | 2026-11-17 | Per-callsign median, 8,554 calls | 22 (10.9% of calls at 15 WPM or less) |
| Note 70 | 2026-11-17 | Beacon spots | 18 |
| Note 70 | 2026-11-29, CQ WW CW Sunday | Per spot, non-beacon | 30 |
| Note 70 | 2026-11-29 | Per-callsign median, 41,270 calls | 30 |
| Mir 2026 (Zenodo) | 5 sampled weeks, Dec 2025 – Nov 2026, six major contests excluded | Per callsign / per spot | 24 / 25 |
| N6TV (2015, 2018 slides) | CQ WW CW 2013–2017 | Mean per spot | 30.6–30.8 |

**Reconciliation:**

- Ordinary-day CW runs at about 22–25 WPM, and contests at about 30–31 WPM.
- Per-callsign medians run about 1 WPM below per-spot medians on ordinary days, because fast, busy stations generate more spots.
- Including beacons (median 18–19 WPM) lowers all-spot figures slightly.
- All RBN figures over-represent CQ-calling, machine-keyed, cleanly decodable stations. Slow and hand-sent CW is under-represented.

### 9.6 TEMPO and cw-morse1 are independent

**Checked for this report** against the projects' own documentation, fetched 2026-12-17.

**TEMPO:**

- Its README lists experiment label files for Italian slow-speed recordings dated 2026-03-12. They were made on 7030 and 3557 kHz with named Italian call signs.
- It also lists a 2011 high-speed "CFOnet" recording.
- The paper describes an Italian off-air archive and the CC BY-NC-ND CFO-net archive.

**cw-morse1:**

- Its card and recordings manifest list the contributor's own HDSDR, Gqrx and WebSDR captures from 2026-11-19 to 2026-12-12.
- It adds Freesound items, a 1944 DoD training film and a 2017 KC2LRC Zenodo deposit.
- Its annotation provenance points to the contributor's MorseDecode project.

**Conclusion.** The documented sources share no recording, author, date range or archive. Treat them as independent bodies of evidence.

**Caveat.** TEMPO's README names label files for only part of its 44 recordings, so complete independence is not proven, but overlap is implausible. They also measure different populations: TEMPO's per-word r has SD 1.82, while cw-morse1's per-clip ratio has SD of about 0.3.

### 9.7 Human threshold figures

Section 5.3 normalises them. The span of about 20 dB comes from criterion, speed and bandwidth, not from people.

### 9.8 TEMPO's fitted distribution contradicts its own data

TEMPO's stated LogNormal parameters for r (μ = 1.2269, σ = 0.2916) imply a median of 3.41 and p5–p95 of 2.11–5.51. The empirical values are median 3.03 and p5–p95 2.58–5.97, yet a figure caption calls the empirical band the model's interval. The empirical distribution is more peaked near 3 and heavier-tailed to the right [derived].

Use the empirical quantiles, not the fit.

### 9.9 Smaller conflicts

| Conflict | Positions | Source of the conflict |
|---|---|---|
| Rothkopf element timing | 20 WPM (secondary listing) vs 24 WPM (dataset documentation: 0.05 s dots) | Unresolved |
| Koch dissertation year | 1935 (note 60, Santos 2023 with scan) vs 1936 (note 20, journal publication) | Probably dissertation versus journal printing; unconfirmed |
| Guenther thesis | MS (Hickey) vs PhD (Hagger); 1973 vs June 1974 | Unconfirmed |
| Hagger's success rates | About 70% vs 95% or better (abstract) and 79–89% typical manual (body) | The measures differ; both are recorded |
| Iambic default mode | "Mode B on most keyers" vs a Mode A Elecraft claim; WinKeyer3 defaults to Mode B | Forum and tertiary sources |
| K3NG Farnsworth constant | 1.15 in settings vs 0.35 in a changelog | Unresolved |
| "Weight" | Dot/(dot + element space) in decoder literature vs keyer weighting percentages | Different algebras; not interchangeable |
| KiwiSDR audio | Uncompressed (README) vs ADPCM by default (code) | Code governs |

---

## 10. What remains unknown

These are ranked by likely impact on a decoder's model of the phenomenon. Section 11 separates what was searched and not found from what was not searched.

1. **Key-contact timing of International Morse senders by instrument class.** No designed study covers a stratified operator population, repeated sessions, joint distributions of dot, dash and the three space classes, and their within-word correlations. This is the central empirical gap.
2. **Within-word dot–dash covariance, and position effects in International Morse.** The best available data are TEMPO's per-word ratio statistics; Bryan & Harter are American Morse only.
3. **Drift along a transmission:** fatigue, warm-up, and text-type effects (call signs, numbers, cut numbers). Only anecdotes exist.
4. **Frequencies of discrete sending events:** error signs, restarts, split and merged characters, dot-count errors, Mode A/B substitutions.
5. **Which settings and instruments are actually in use:** keyer ratio and weight, QSK behaviour, and the share of straight key, bug, paddle and keyboard sending.
6. **Software and remote keying jitter distributions.**
7. **How human copy depends on timing distortion:** jitter, ratio and gap overlap, at stated speed and SNR. No controlled sloppy-fist reception study exists.
8. **Confusion matrices under noise, fading and hand-sent timing, for trained operators.**
9. **Human copy under fading and in interference** as a function of rate, separation and level.
10. **The modern human-versus-decoder frontier** on matched material and metrics.
11. **Measured Morse mark and space distortion on real skywave paths.**
12. **Magnitudes of chirp, hum and backwave, FM capture and picket fencing, and the timing effects of noise blankers.**
13. **Session-to-session fist stability,** for example any surviving TINA accuracy data.

---

## 11. Limits of this research pass

The shared web-search budget ran out during this pass. Absence of evidence below is therefore graded. Better sources may exist in every "not searched" area.

**Not searched (budget exhausted):**

- QST, QEX, CQ, RadCom and SPRAT articles measuring fists, keying or swings, including the "Lake Erie" swing;
- amateur blog analyses of real-QSO timing;
- magnitudes of chirp, hum and backwave;
- FM capture-ratio and picket-fencing measurements (partly searched; see the next list);
- fatigue and tremor effects on keying and tapping;
- DTIC military keying-training reports;
- N1MM, Win-Test and DXLog timing documentation;
- RemoteRig and Flex jitter-buffer documentation;
- Wabun and other national variants (deliberately brief);
- German and Soviet intercept practice;
- Cold War fist-identification histories beyond Stoffel.

**Searched and not found:**

- a measured within-word dot–dash correlation;
- error-sign and restart frequencies;
- familiar-word versus call-sign timing;
- fatigue curves;
- Farnsworth-like spacing by slow senders;
- peer-reviewed modern fist biometrics;
- HST referee score data and TINA accuracy data;
- controlled timing-distortion reception experiments;
- noisy, hand-sent or trained-operator confusion matrices;
- human copy under Rayleigh fading;
- quantitative chirp measurements;
- FM capture and picket-fencing measurements;
- on/off-keying error rates in measured atmospheric noise;
- measured pileup structure;
- measured serial/DTR keying jitter;
- W9CF's iambic analysis;
- Seibel's or HumRRO's Morse work.

**Identified but not accessed** (paywall, HTTP 403, bot checks, or not digitised):

- Windle 1955;
- Keller & Herbert 1945, and Keller's 1943–46 series;
- the full texts of Gold 1959 and Blair 1959;
- the Guenther and Howe theses;
- the TSC 1976 report — the highest-value missing source;
- DTIC ADA051001, ADA030083, AD0786492 and AD0672893 (full text);
- Callway 1981;
- the assistive-technology full texts;
- Fonte & Cocconcelli 2022;
- Smith, Culpin & Farmer 1927;
- Wing & Kristofferson 1973;
- Collier & Wright 1995;
- Bloom 1990 (scan without text layer);
- TNA HW 18/206;
- ICAO Annex 10;
- K1JT's primary documents.

---

## 12. Cross-references to older repository research

Both claims were verified by reading the cited passages on 2026-12-17. Neither file was edited.

1. **Fable-5.2 chapter 50, §6 "Time structure", line 190** ([50-noise-and-interference-mf-hf.md](../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md)). **Issue confirmed.**
   - The passage says a 250 Hz filter has an impulse response of about 0.25 s, and so merges the impulses of a lightning flash. It cites Le Vine, NASA TM-87788.
   - For B = 250 Hz the response is of order 1/B ≈ 4 ms. Note 30 gives a 10–90% rise of 2.7 ms (Gaussian) and 3.5 ms (brick-wall).
   - A 0.25 s response corresponds to a bandwidth of about 4 Hz.
   - The conclusion that the filter merges the flash's impulses is therefore overstated for a 250 Hz filter. The chapter's next sentence already cautions that merging does not by itself establish Gaussian output.
   - Le Vine's report itself was not re-read for this check. So it is not known whether the figure was mistranscribed in chapter 50 or appears in the source with different conditions. Whoever next maintains that chapter should check the source passage before correcting it.
2. **Fable-5.2 chapter 32, Stocker, Warrington & Siddle (2013)** ([32-skywave-dispersion-highlatitude-equatorial.md](../../highFidelity-triple_Robust_Modem/Fable-5.2/32-skywave-dispersion-highlatitude-equatorial.md)). **Note 30's claim is refuted; the error is in note 30.**
   - Note 30 §10 lists "10.1029/2013RS005264" as chapter 32's DOI and reports that it does not resolve.
   - Chapter 32 actually cites **10.1002/2013RS005264** (bibliography entry 20 at line 472, plus inline uses).
   - That DOI resolves: the doi.org handle returned response code 1, and Crossref confirms the title, journal, volume, pages and authors.
   - `git log -S` shows the 10.1029 string never appeared in `_ref/`.
   - Note 30 mistranscribed the prefix. Chapter 32 is correct. Note 30's two affected passages (a skywave "Gaps" list and the §10 source-verification list) were corrected on 2026-12-17, with a visible correction note.

---

## 13. Requirements the phenomenon places on a decoder

These are requirements only. For designs that might meet them, see [01-decoding-approaches-and-implementation-options.md](01-decoding-approaches-and-implementation-options.md).

**Sender timing:**

- **R1.** Accept per-sender dash:dot ratios from about 1.7 to 6.6, with per-word values beyond 6, and element jitter up to about 0.5 Tu. Accept letter and word spaces whose distributions overlap.
- **R2.** Do not assume stationarity within a transmission:
  - follow speed changes of about 2.5 WPM per ten elements routinely, and steps of 8–10 WPM;
  - degrade gracefully, without collapse, under character-to-character speed changes of more than 2×.
- **R3.** Treat per-sender static bias (ratio, weight, spacing habit, character-specific swing), slow drift and element jitter as distinct sources of variation. Evidence shows all three, on different time scales.
- **R4.** Tolerate additive millisecond offsets on marks with equal and opposite offsets on the following spaces: QSK loss, first-element chop, envelope and threshold, weighting, on/off asymmetry. Their relative size grows with speed, reaching 40–50% of a dot at 40–50 WPM.
- **R5.** Handle discrete sending events:
  - split and merged characters;
  - extra or missing dots in runs;
  - Mode A/B substitutions;
  - error strings (eight dots, 8–10 Es, "?") and restarts;
  - dot runs longer than any legal character.
- **R6.** Make no inference about machine versus human origin from regularity alone. Keyers randomise and keyboards inherit the typist's spacing.

**Channel and equipment:**

- **R7.** State operating limits as key-down SNR in 2500 Hz, at stated speed and criterion, so they can be compared with section 5.3. Cover at least +10 to −15 dB, and characterise behaviour down to −20 dB.
- **R8.** Survive fading at every observed time scale. Slow QSB removes whole words for seconds; flutter at 10–30 Hz or more chops elements; echoes at 35–220 ms duplicate elements.
- **R9.** Resist impulsive noise (Vd up to 8–11 dB in 250 Hz) and static-crash bursts of 0.1–3 s. Expect false marks in spaces, and level disturbances from AGC capture in the input.
- **R10.** Operate with interfering CW within 200 Hz in 12–22% of contest cases, and with zero-beat callers that filtering cannot separate.
- **R11.** Find and track an unknown, drifting pitch:
  - Hz-scale offsets on HF;
  - kHz-scale for ARDF and EME Doppler;
  - 67–201 Hz/s on LEO beacons.
- **R12.** Accept input chains that reshape the envelope: narrow filters with rise times of 7–14 ms, fast and slow AGC, ADPCM-compressed network audio, and MCW tones under voice and squelch noise on FM.

**Content and commitment:**

- **R13.** Do not assume slower is easier. Handle 5–60 WPM and Farnsworth spacing, and, if in scope, meteor-scatter high-speed CW.
- **R14.** Expose a configurable commitment delay of at least about a word. Skilled humans gain from delayed commitment.
- **R15.** Report uncertainty or erasures rather than invented completions for content without linguistic context: call signs, numbers, random groups. Human context fails there too.

**Evaluation:**

- **R16.** Separate sender effects from channel effects:
  - test each factor of section 7 independently before combining;
  - prefer key-contact or machine-generated ground truth for timing;
  - do not take timing priors from American Morse data;
  - compare against humans only on matched material, SNR definition and scoring.

---

## 14. Conclusion

Received Morse is a well-understood phenomenon in outline and a poorly measured one in detail.

**Mature:**

- channel physics;
- noise statistics;
- generic hearing and motor timing.

**Thin:**

- how people actually key International Morse;
- how equipment shifts element boundaries;
- how listeners cope with bad fists in noise.

The thin parts rest on a few small, old, secondary or channel-confounded studies.

The evidence that does exist points the same way. Fists are individual and non-stationary, the variation within a transmission is large, and the worst cases reach ratios near 6.6, jitter near 0.5 Tu and more-than-twofold speed jumps.

The next gains in understanding would come less from more literature search than from new measurement:

- key-contact recordings by instrument class;
- controlled human-copy trials with distorted timing;
- measured equipment offsets.

The unsearched trade-magazine literature listed in section 11 is the main place where earlier measurements may still be hiding.

---

## References

DOIs were checked against Crossref or the doi.org handle API in the source notes on 2026-12-17, except where marked. Access status is abbreviated: *read*; *OCR*; *abstract*; *secondary* (known via another source); *not accessed*.

### Standards and regulations [STD]

- ITU-R (2009). *Recommendation ITU-R M.1677-1: International Morse code* (10/2009). Geneva: ITU. https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf — read.
- ITU-R (2013). *Recommendation ITU-R F.339-8: Bandwidths, signal-to-noise ratios and fading allowances in HF fixed and land mobile radiocommunication systems* (02/2013). https://itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.339-8-201302-I!!PDF-E.pdf — read (Table 1 and notes).
- ITU-R (2000). *Recommendation ITU-R F.1487: Testing of HF modems with bandwidths of up to about 12 kHz using ionospheric channel simulators* (05/2000). https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf — via Fable-5.2 ch. 33.
- ITU-R (1992). *Recommendation ITU-R F.520-2: Use of high frequency ionospheric channel simulators* (withdrawn). https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.520-2-199203-W!!PDF-E.pdf — via Fable-5.2 ch. 33.
- ITU-R. *Recommendation ITU-R P.372: Radio noise* (P.372-18 cited). Via Fable-5.2 ch. 50.
- ITU-R (2019). *Recommendation ITU-R SM.1138-3: Determination of necessary bandwidths including examples for their calculation and associated examples for the designation of emissions* (10/2019). https://www.itu.int/dms_pubrec/itu-r/rec/sm/R-REC-SM.1138-3-201910-I!!PDF-E.pdf — via note 70.
- US Code of Federal Regulations, 47 CFR § 97.119 (Station identification). https://www.law.cornell.edu/cfr/text/47/97.119 — read.
- US Code of Federal Regulations, 47 CFR § 90.425 (Station identification). https://www.law.cornell.edu/cfr/text/47/90.425 — read.
- IARU Region 1 HST Working Group (2024; page updated 1 Aug 2025). *Rules for High Speed Telegraphy Championships*. https://www.iaru-r1.org/index.php/hst/hst-rules — read.
- IARU Region 1 ARDF Working Group (2025). *Rules for Championships in Amateur Radio Direction Finding, Part B — Competition*. https://www.iaru-r1.org/wp-content/uploads/2025/01/ARDF-Rules_B_2025.pdf — read.
- Departments of the Army and the Air Force (1957). *TM 11-459 / TO 31-3-16, International Morse Code (Instructions)*, 17 Sept 1957. https://archive.org/stream/Tm11-4591957/Tm11-4591957_djvu.txt — OCR. [Government manual]

### Peer-reviewed journals and conferences [PR]

*Sending, decoding and assistive technology*

- Blair, C. R. (1959). On computer transcription of manual Morse. *Journal of the ACM*, 6(3), 429–442. https://doi.org/10.1145/320986.320997 — secondary (via Althoff 1973).
- Bryan, W. L., & Harter, N. (1897). Studies in the physiology and psychology of the telegraphic language. *Psychological Review*, 4(1), 27–53. https://doi.org/10.1037/h0073806 — scan.
- Bryan, W. L., & Harter, N. (1899). Studies on the telegraphic language: The acquisition of a hierarchy of habits. *Psychological Review*, 6(4), 345–375. https://doi.org/10.1037/h0073117 — scan (note 20).
- Fuh, D.-T., & Luo, C.-H. (2001). Unstable Morse code recognition system with back propagation neural network for person with disabilities. *Journal of Medical Engineering & Technology*, 25(3), 118–123. https://doi.org/10.1080/03091900110052441 — abstract.
- Gold, B. (1959). Machine recognition of hand-sent Morse code. *IRE Transactions on Information Theory*, 5(1), 17–24. https://doi.org/10.1109/TIT.1959.1057478 — abstract and secondary.
- Hindman, L. S., & Cantley, K. D. (2026). TEMPO: a stochastic benchmarking protocol for evaluating temporal robustness in spiking neural networks. *Neuromorphic Computing and Engineering*, 6(3), 034002. https://doi.org/10.1088/2634-4386/ae84f7 — read (open access, CC BY 4.0). Code and outputs: https://github.com/tessercode/tempo (MIT licence). Archive: https://doi.org/10.5281/zenodo.20648716.
- Hsieh, M.-C., Luo, C.-H., & Mao, C.-W. (2000). Unstable Morse code recognition with adaptive variable-ratio threshold prediction for physically disabled persons. *IEEE Transactions on Rehabilitation Engineering*, 8(3), 405–413. https://doi.org/10.1109/86.867882 — abstract.
- Luo, C.-H., & Shih, C.-H. (1996). Adaptive Morse-coded single-switch communication system for the disabled. *International Journal of Bio-Medical Computing*, 41(2), 99–106. https://doi.org/10.1016/0020-7101(96)01163-4 — abstract.
- Shih, C.-H., & Luo, C.-H. (1997). A Morse-code recognition system with LMS and matching algorithms for persons with disabilities. *International Journal of Medical Informatics*, 44(3), 193–202. https://doi.org/10.1016/S1386-5056(97)00020-8 — abstract.
- Windle, C. (1955). Variations in sending Morse code. *Journal of Experimental Psychology*, 50(1), 75–80. https://doi.org/10.1037/h0041159 — not accessed.
- Wu, C.-M., & Luo, C.-H. (2002). Morse code recognition system with fuzzy algorithm for disabled persons. *Journal of Medical Engineering & Technology*, 26(5), 202–207. https://doi.org/10.1080/03091900210156904 — abstract.
- Wu, C.-M., Luo, C.-H., et al. (2002). [Paper on adaptive fuzzy Morse recognition for unstable typing; exact title, authors and DOI **unverified**.] *Journal of Medical and Biological Engineering*, 22(4), 205–210 (per the NCKU listing). Seen only via a search excerpt. Hosted copy: https://my.stust.edu.tw/sys/read_attach.php?id=183326 (download failed).
- Yang, C.-H., Chung, P.-C., Chuang, L.-Y., & Yang, C.-H. (2002). Communication aid system for users with physical impairments. *Computers & Mathematics with Applications*, 43(6–7), 901–910. https://doi.org/10.1016/S0898-1221(01)00330-3 — full text read.
- Further assistive-technology papers used in note 10 (Hsieh & Luo 1999 ×2; Yang 1998, 2000, 2003; Yang et al. 2000, 2001, 2003, 2004; Fuh & Luo 2002; Yang, Jin & Chuang 2006) are listed with full references and DOIs in [note 10, Q9](research_notes/10-hand-sending-timing-measurements.md).

*Motor timing, ergonomics and typing*

- Deuschl, G., Bain, P., & Brin, M. (1998). Consensus statement of the Movement Disorder Society on tremor. *Movement Disorders*, 13(S3), 2–23. https://doi.org/10.1002/mds.870131303 — abstract.
- Dhakal, V., Feit, A. M., Kristensson, P. O., & Oulasvirta, A. (2018). Observations on typing from 136 million keystrokes. *Proc. CHI 2018*, 1–12. https://doi.org/10.1145/3173574.3174220 — read.
- Ferguson, D. (1971). An Australian study of telegraphists' cramp. *British Journal of Industrial Medicine*, 28(3), 280–285. https://doi.org/10.1136/oem.28.3.280 — abstract.
- Fonte, C., & Cocconcelli, M. (2022). Dynamic analysis of a semi-automatic telegraph key. In *History of Mechanism and Machine Science* (vol. 40; HMM 2022), 382–394. Springer. https://doi.org/10.1007/978-3-030-98499-1_31 — abstract only.
- Gilden, D. L., Thornton, T., & Mallon, M. W. (1995). 1/f noise in human cognition. *Science*, 267(5205), 1837–1839. https://doi.org/10.1126/science.7892611 — abstract.
- Green, J. T., Ivry, R. B., & Woodruff-Pak, D. S. (1999). Timing in eyeblink classical conditioning and timed-interval tapping. *Psychological Science*, 10(1), 19–23. https://doi.org/10.1111/1467-9280.00100 — read.
- Ivry, R. B., & Hazeltine, R. E. (1995). Perception and production of temporal intervals across a range of durations: Evidence for a common timing mechanism. *JEP: Human Perception and Performance*, 21(1), 3–18. https://doi.org/10.1037/0096-1523.21.1.3 — via Green et al.
- Jacoby, N., & McDermott, J. H. (2017). Integer ratio priors on musical rhythm revealed cross-culturally by iterated reproduction. *Current Biology*, 27(3), 359–370. https://doi.org/10.1016/j.cub.2016.12.031 — abstract.
- Madison, G., Karampela, O., Ullén, F., & Holm, L. (2013). Effects of practice on variability in an isochronous serial interval production task. *Acta Psychologica*, 143(1), 119–128. https://doi.org/10.1016/j.actpsy.2013.02.010 — abstract.
- Repp, B. H., London, J., & Keller, P. E. (2012). Distortions in reproduction of two-interval rhythms: When the "attractor ratio" is not exactly 1:2. *Music Perception*, 30(2), 205–223. https://doi.org/10.1525/mp.2012.30.2.205 — abstract.
- Torres-Russotto, D., & Perlmutter, J. S. (2008). Task-specific dystonias: A review. *Annals of the New York Academy of Sciences*, 1142, 179–199. https://doi.org/10.1196/annals.1444.012 — abstract.
- Turgeon, M., & Wing, A. M. (2012). Late onset of age-related difference in unpaced tapping with no age-related difference in phase-shift error detection and correction. *Psychology and Aging*, 27(4), 1152–1163. https://doi.org/10.1037/a0029925 — abstract.
- Vorberg, D., & Wing, A. (1996). Modeling variability and dependence in timing. In H. Heuer & S. W. Keele (Eds.), *Handbook of Perception and Action*, vol. 2, 181–262. Academic Press. https://doi.org/10.1016/s1874-5822(06)80007-1 — attribution from standard citation.
- Wing, A. M., & Kristofferson, A. B. (1973a). The timing of interresponse intervals. *Perception & Psychophysics*, 13(3), 455–460. https://doi.org/10.3758/bf03205802 — metadata only.
- Wing, A. M., & Kristofferson, A. B. (1973b). Response delays and the timing of discrete motor responses. *Perception & Psychophysics*, 14(1), 5–12. https://doi.org/10.3758/bf03198607 — metadata only.
- The remaining motor-timing, rhythm, injury and typing sources of note 11 (about 40 entries) are listed with DOIs in [note 11, §8](research_notes/11-keying-instruments-and-motor-timing.md).

*Reception, psychoacoustics and neuroscience*

- Glasberg, B. R., & Moore, B. C. J. (1990). Derivation of auditory filter shapes from notched-noise data. *Hearing Research*, 47(1–2), 103–138. https://doi.org/10.1016/0378-5955(90)90170-T — formula only.
- Guediche, S., & Fiez, J. A. (2021). Comprehension of Morse code predicted by item recall from short-term memory. *Journal of Speech, Language, and Hearing Research*, 64(9), 3465–3475. https://doi.org/10.1044/2021_JSLHR-21-00042 — abstract.
- Junker, F. B., Schlaffke, L., Bellebaum, C., Ghio, M., Brühl, S., Axmacher, N., & Schmidt-Wilcke, T. (2020). Transition from sublexical to lexico-semantic stimulus processing. *Frontiers in Systems Neuroscience*, 14, 522384. https://doi.org/10.3389/fnsys.2020.522384 — abstract.
- Junker, F. B., Schlaffke, L., Lange, J., & Schmidt-Wilcke, T. (2024). The angular gyrus serves as an interface between the non-lexical reading network and the semantic system. *Brain Structure and Function*, 229(3), 561–575. https://doi.org/10.1007/s00429-023-02624-z — abstract.
- Keller, F. S. (1958). The phantom plateau. *Journal of the Experimental Analysis of Behavior*, 1(1), 1–13. https://doi.org/10.1901/jeab.1958.1-1 — not accessed.
- Maier, J., Hartvig, N. V., Green, A. C., & Stødkilde-Jørgensen, H. (2004). Reading with the ears. *Neuroscience Letters*, 364(3), 185–188. https://doi.org/10.1016/j.neulet.2004.04.040 — abstract.
- Montnémery, P., Almqvist, B., & Harris, S. (1991). Recognition of telegraphy disturbed by noise at different S/N-ratios and different telegraphy speeds: A comparison to short-tone audiometry. *Scandinavian Audiology*, 20(1), 33–39. https://doi.org/10.3109/01050399109070788 — abstract and blog figure reading.
- Montnémery, P., Almqvist, B., & Harris, S. (1992). Recognition of telegraphy signs at different listening levels and frequencies. *Scandinavian Audiology*, 21(4), 255–260. https://doi.org/10.3109/01050399209046009 — abstract and blog figure reading.
- Montnémery, P., & Harris, S. (1995a). Effect of dichotic presentation on the recognition of telegraphy signs. *Scandinavian Audiology*, 24(1), 39–45. https://doi.org/10.3109/01050399509042208 — abstract.
- Montnémery, P., Almqvist, B., & Harris, S. (1995). Performance of electronic Morse decoders in decoding telegraphy masked by noise. *Scandinavian Audiology*, 24(1), 57–62. https://doi.org/10.3109/01050399509042211 — TLDR only.
- Montnémery, P., & Harris, S. (1995b). Recognition of telegraphy in hearing-impaired telegraph operators. *Scandinavian Audiology*, 24(2), 107–115. https://doi.org/10.3109/01050399509047523 — abstract.
- Rothkopf, E. Z. (1957). A measure of stimulus similarity and errors in some paired-associate learning tasks. *Journal of Experimental Psychology*, 53(2), 94–101. https://doi.org/10.1037/h0041867 — abstract plus dataset (smacof `morse2`).
- Schlaffke, L., Rüther, N. N., Heba, S., Haag, L. M., Schultz, T., Rosengarth, K., Tegenthoff, M., Bellebaum, C., & Schmidt-Wilcke, T. (2015). From perceptual to lexico-semantic analysis — cortical plasticity enabling new levels of processing. *Human Brain Mapping*, 36(11), 4512–4528. https://doi.org/10.1002/hbm.22939 — abstract.
- Schmidt-Wilcke, T., Rosengarth, K., Luerding, R., Bogdahn, U., & Greenlee, M. W. (2010). Distinct patterns of functional and structural neuroplasticity associated with learning Morse code. *NeuroImage*, 51(3), 1234–1241. https://doi.org/10.1016/j.neuroimage.2010.03.042 — abstract via summaries.
- Shepard, R. N. (1963). Analysis of proximities as a technique for the study of information processing in man. *Human Factors*, 5(1), 33–48. https://doi.org/10.1177/001872086300500104 — not accessed.
- Tan, H. Z., Durlach, N. I., Rabinowitz, W. M., Reed, C. M., & Santos, J. R. (1997). Reception of Morse code through motional, vibrotactile, and auditory stimulation. *Perception & Psychophysics*, 59(7), 1004–1017. https://doi.org/10.3758/BF03205516 — abstract.
- Wish, M. (1967). A model for the perception of Morse code-like signals. *Human Factors*, 9(6), 529–539. https://doi.org/10.1177/001872086700900603 — abstract.
- The remaining reception, learning and neuroscience sources of note 20 (Keller's 1943–46 series, Morsh & Stannard, Allan, Clawson et al., Hirsh, Licklider, Plomp & Bouman, Hawkins & Stevens, the other Junker and Schlaffke papers, Kujala, Uther, Wyler & Ray, and others) are listed with DOIs in [note 20, consolidated bibliography](research_notes/20-human-reception-and-cognition.md).

*Channel*

- Chum, J., Urbář, J., Laštovička, J., Cabrera, M. A., Liu, J.-Y., Bonomi, F. A. M., et al. (2018). Continuous Doppler sounding of the ionosphere during solar flares. *Earth, Planets and Space*, 70, 198. https://doi.org/10.1186/s40623-018-0976-4 — via Fable-5.2 ch. 31.
- Clarke, R. H. (1968). A statistical theory of mobile-radio reception. *Bell System Technical Journal*, 47(6), 957–1000. https://doi.org/10.1002/j.1538-7305.1968.tb00069.x.
- Luo, Y., Chernogor, L., Garmash, K., Guo, Q., Rozumenko, V., & Zheng, Y. (2021). Dynamic processes in the magnetic field and in the ionosphere during the 30 August–2 September 2019 geospace storm: influence on high frequency radio wave characteristics. *Annales Geophysicae*, 39(4), 657–685. https://doi.org/10.5194/angeo-39-657-2021 — via Fable-5.2 ch. 31.
- Rice, S. O. (1945). Mathematical analysis of random noise. *Bell System Technical Journal*, 24(1), 46–156. https://doi.org/10.1002/j.1538-7305.1945.tb00453.x.
- Stocker, A. J., & Warrington, E. M. (2011). The effect of solar activity on the Doppler and multipath spread of HF signals received over paths oriented along the midlatitude trough. *Radio Science*, 46(1), RS1014. https://doi.org/10.1029/2010RS004482 — abstract.
- Stocker, A. J., Warrington, E. M., & Siddle, D. R. (2013). Observations of Doppler and delay spreads on HF signals received over polar cap and trough paths at various stages of the solar cycle. *Radio Science*, 48, 638–645. https://doi.org/10.1002/2013RS005264 — DOI verified for this report (section 12); read in Fable-5.2 ch. 32.
- Warrington, E. M., & Stocker, A. J. (2003). Measurements of the Doppler and multipath spread of HF signals received over a path oriented along the midlatitude trough. *Radio Science*, 38(5). https://doi.org/10.1029/2002RS002815.
- Watterson, C. C., Juroshek, J. R., & Bensema, W. D. (1970). Experimental confirmation of an HF channel model. *IEEE Transactions on Communication Technology*, 18(6), 792–803. https://doi.org/10.1109/TCOM.1970.1090438 — via Fable-5.2 ch. 33.
- Further channel sources of note 30 (Balser & Smith 1962; Spaulding, Roubique & Crichlow 1962; Christian et al. 2003; Spaulding & Middleton 1977; Marcum 1960; Swerling 1960; Sklar 1997; Lange-Hesse 1964) are listed with DOIs in [note 30, §10](research_notes/30-channel-and-equipment-impairments.md).

*Usage and information*

- Shannon, C. E. (1951). Prediction and entropy of printed English. *Bell System Technical Journal*, 30(1), 50–64. https://doi.org/10.1002/j.1538-7305.1951.tb01366.x — via note 70.

### Theses [TH]

- Althoff, W. E. (1973). *An automatic radiotelegraph translator and transcriber for manually sent Morse* (MS thesis). Naval Postgraduate School. https://archive.org/details/automaticradiote00alth — OCR.
- Bell, E. L. (1975). *Processing of the manual Morse signal using optimal linear filtering, smoothing and decoding* (EE thesis). Naval Postgraduate School. https://archive.org/details/processingofmanu1094521000 — partly read (OCR).
- Bell, E. L. (1977). *Optimal Bayesian estimation of the state of a probabilistically mapped memory-conditional Markov process with application to manual Morse decoding* (Doctor of Engineering thesis). Naval Postgraduate School. https://archive.org/details/optimalbayesiane00bell — OCR. Possibly DTIC ADA046503 (unconfirmed).
- Guenther, J. A. (1973 or 1974). *Machine recognition of hand-sent Morse code using the PDP-12 computer* (AFIT thesis; MS per Hickey, PhD per Hagger). Not accessed. Graphs via A. Pich's 2014 digitisation: http://alanpich.github.io/Morse-Code-Recognition/data-analysis-procedure/data-analysis.html [H].
- Hagger, C. E. (1979). *Some algorithms for the decoding of morse code* (MPhil thesis). University of Surrey. CC BY-NC-SA 4.0. https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346 — read (OCR and page images).
- Hickey, W. A., III (1976). *Quasi-real time translation of Morse-coded signals using digital delay processing* (MS thesis). Naval Postgraduate School. https://archive.org/details/quasirealtimetra1094517918 — partly read (poor OCR).
- Howe, D. (1976). *Decision-directed modified quasi-Bayes estimation and tracking of the nonstationary stochastic parameters of a communication signal* (PhD dissertation). Catholic University of America. Secondary, via Bell.
- Koch, L. (1936). *Arbeitspsychologische Untersuchung der Tätigkeit bei der Aufnahme von Morsezeichen, zugleich ein neues Anlernverfahren für Funker* (Dissertation, TH Braunschweig); also *Zeitschrift für angewandte Psychologie und Charakterkunde*, 50, 1–70. Leipzig: J. A. Barth. Dated 1935 in Santos (2023), "Koch's Dissertation on Learning Morse Code", https://qsantos.fr/2023/09/22/koch-dissertation-on-learning-morse-code/ [H, with scan]. Secondary.
- Washburn, J. M. (1995). *Improving the Morse Intercept Operator's Audio Display* (MS thesis, AFIT/GE/ENG/95D-27). Air Force Institute of Technology. DTIC ADA305780. https://scholar.afit.edu/etd/6206 — record and abstract.

### Technical reports [TR]

- Keller, F. S., & Herbert, M. J. (1945). *Goodness of signal formation in sending international Morse code* (OSRD Report 5364). https://doi.org/10.1037/e424502004-001 — not accessed.
- Le Vine, D. M. (1986). NASA Technical Memorandum 87788 (review of lightning radio-frequency radiation measurements). Cited via Fable-5.2 ch. 50; not re-read here.
- Meisel, A., et al. (1976, May). *Morse Laboratory Data Analysis Report*. Technology Services Corporation. Not accessed; secondary via Bell 1977. **Highest-value missing source.**
- Meissner, C. W., Jr. (1969). *A Navigation-Aids Identification Decoder and Display* (NASA TN D-5445). Langley Research Center. https://ntrs.nasa.gov/api/citations/19690029467/downloads/19690029467.pdf — read.
- Richards, A. M. (1968). *The Code-Copying Capabilities of Radiomen Under Simulated Atmospheric Noise Conditions* (Naval Submarine Medical Center Report No. 523). DTIC AD0672893. https://apps.dtic.mil/sti/pdfs/AD0672893.pdf — snippet and abstract only.
- Naval Research Laboratory (1993). [Report on high-latitude HF Doppler and delay-spread measurements; title not recorded in note 30.] DTIC ADA273363. https://apps.dtic.mil/sti/pdfs/ADA273363.pdf — via Fable-5.2 ch. 32.

### Trade magazines [M]

- Bloom, J. (KE3Z) (1990). A standard for Morse timing using the Farnsworth technique. *QEX*, April 1990, 8–9. https://www.arrl.org/files/file/Technology/x9004008.pdf — scan without a text layer; not read.
- Danzer, P. (N1II) (2024). Product Review: PreppComm MMX. *QST*, March 2024, 42–46. https://www.arrl.org/files/file/ProductReviewsForDeb/2024/pr032024.pdf — read.
- Egano, F. (IK3XTV) (2016). A study of long path echoes. *QEX*, November/December 2016. https://www.qsl.net/ik3xtv/ARCHIVIO/QEX%20JanFeb%202017%20Article%20%20a%20study%20of%20long%20path%20echoes.pdf — read.
- Ennis, S. (W8WN) (2000). Utilizing the constant bombardment of cosmic debris for routine communication. *QST*, November 2000, 28–32. https://www.qsl.net/w8wn/hscw/papers/hscw_art.html — read.
- Grammer, G. (W1DF) (1966). Why key clicks? *QST*, October 1966. https://rfcafe.com/references/qst/why-key-clicks-october-1966-qst.htm — read.
- Hansen, M. (VE7CA) (2006). Perfecting a QSK system. *QEX*, March/April 2006. https://www.qsl.net/ve7ca/HBR/HBR200/Perf_QSK_QEX_Mar06.pdf — read.
- Siwiak, K. (KE4PT), & Pontius, B. (N0ADL) (2013; corrected 11 Aug 2014). How much "punch" can you get from different modes? *QST*, December 2013. https://qsl.net/k4fk/presentations/Mode-sensitivity-2013-Dec-QST-Siwiak-Pontius-1.pdf — read.
- Spatta, G. (W1GKS) (2026). The launch of the Clean Signal Initiative. *QST*, April 2026. https://www.arrl.org/files/file/QST%20Binaries/April%202026/Spatta%20Clean%20Signal%20Initiative.pdf — read.
- Taylor, J. (K1JT) (2002). WSJT article, *QST*, June 2002; JT65 column (2005); SimJT user guide. Snippet-level only; primary files unreachable.

### Books [B]

- Hinson, G. (ZL2iFB) (2022). *The FOC Guide to Morse Code Proficiency* (v1.62). First Class CW Operators' Club. https://www.g4ifb.com/FOC_Guide_to_Morse_Code_Proficiency.pdf — read.
- Pierpont, W. G. (N0HFF). *The Art & Skill of Radio-Telegraphy* (2nd revised and 3rd editions; web). Chapters 9, 10, 14, 15, 17, 26, 29 and 31 used. https://qsl.net/w5sf/n0hff_morse_article/contents.htm ; https://wiki.oarc.uk/_media/morse:the_art_and_skill_of_radio_telegraphy-3rd-edition.pdf — read.

### Non-peer-reviewed conference papers and slides [C]

- N6TV (2015). *CW and RTTY Skimmer and the Reverse Beacon Network* (Dayton Hamvention slides). https://www.kkn.net/~n6tv/N6TV_Dayton_2015_CW_Skimmer.pdf — read.
- N6TV (2018). *CW and RTTY Skimmers and the Reverse Beacon Network* (Contest University slides). https://www.contestuniversity.com/wp-content/uploads/2018/05/4.-N6TV-CW-and-RTTY-Skimmers-and-the-Reverse-Beacon-Network.pdf — via note 70.
- Taylor, J. (K1JT) (2008). Quest for optimum coding and modulation schemes for EME. 13th International EME Conference, Florence. https://wsjt.sourceforge.io/EME_Florence_2008.pdf — read.

### Declassified agency article [A]

- Stoffel, W. E. (n.d.). Chatter patterns: a last resort. NSA in-house technical journal, 63–69. https://webarchive.library.unt.edu/eot2008/20080916214816/http:/www.nsa.gov/public/pdf/chatter_patterns.pdf — read (archived copy).

### Software and documentation [SW]

- DL4YHF (2026). *Remote CW Keyer* documentation. https://www.qsl.net/dl4yhf/Remote_CW_Keyer/Remote_CW_Keyer.htm — read.
- jks-prv. *kiwiclient* (KiwiSDR Python client), README and `kiwi/client.py`. https://github.com/jks-prv/kiwiclient — read.
- K1EL Systems (2019). *WinKeyer3 IC Interface & Operation Manual*, rev 1.3. https://www.k1elsystems.com/files/WK3_Datasheet_v1.3.pdf — read.
- K3NG and contributors. *K3NG Arduino CW Keyer* source (`k3ng_keyer.ino`, `keyer_settings.h`), accessed 2026-12-17. https://github.com/k3ng/k3ng_cw_keyer — read.
- Kenwood. *TS-990S Operation Manual*, p. 98 (CW keying weight). https://www.manualsdir.com/manuals/410855/kenwood-ts-990s.html?page=98 — read.
- Kerr, L. (2006, revised 2008). CWCom/MorseKOB protocol note, as reproduced in https://github.com/Morse-Code-over-IP/protocol-cwcom — via note 60.
- VE3NEA. *Morse Runner* source (Delphi; MPL 2.0). https://github.com/VE3NEA/MorseRunner — read.
- Hergli, M., et al. *Tiresias* (student project, INSAT Tunis). https://github.com/Mayssam-Hergli/Tiresias — README read.

### Datasets [D]

- parsimo2010. *cw-morse1* (Hugging Face dataset, created 2026-12-14). https://huggingface.co/datasets/parsimo2010/cw-morse1 — card, licence and manifests read.
- Mir, A. (2026). *Morse Code Sending Speeds from Reverse Beacon Network Spots: Aggregate Statistics for Five Sampled Weeks, 2025 to 2026* (v1.0). Zenodo. https://doi.org/10.5281/zenodo.24540914 — handle verified (note 60); summarised in Amateur Radio Daily, 8 Dec 2026, https://daily.hamweekly.com/2026/12/median-callsign-reverse-beacon-network-sends-cw-24-wpm/.
- Reverse Beacon Network daily archives 20231122, 20231125, 20260120, 20261117 and 20261129. https://data.reversebeacon.net/rbn_history/ — analysed temporarily; not stored.
- Club Log. `modes.csv`. https://clublog.org/modes.csv — via note 70.
- smacof R package, Morse confusion data `morse`/`morse2` (Rothkopf 1957). https://raw.githubusercontent.com/cran/smacof/master/man/morse.Rd — read.

### Hobbyist web, blogs and forums [H]

- Codella, C. (W2PA) (2009). 80m echo observations. https://sites.google.com/site/radiow2pa/Home/articles/80m-echo-observations — read.
- Emm, M. G. (N1FN) (2004). Iambic keying – debunking the myth. https://cwops.org/old/pdf/iambicmyth.pdf — read.
- Holm, S. (LA3ZA) (2013). Studies on Morse code recognition. https://la3za.blogspot.com/2013/10/studies-on-morse-code-recognition.html — read.
- K9LA (2018). Above-the-MUF propagation and JT65/FT8 advantages over CW [title from file name]. https://k9la.us/Mar18_Above-the-MUF_Propagation_and_JT65-FT8_Advantages_over_CW.pdf — via note 70.
- KA9S. Side Swiper Page. https://qsl.net/ka9s/Swiper/Swiper.html — via note 11.
- Olson, C. (WB9KZY). What's all this iambic keyer mode A and B stuff, anyhow? https://www.qsl.net/w8rit/iambic_mode_a_modeb.htm — via note 11.
- PA3FWM (2015). Technical note 9b [comparison of mode thresholds; adapted from *Electron*; descriptive title]. http://www.pa3fwm.nl/technotes/tn09b.html — via note 70.
- Proc, J. (VE3FAB). Allied analysis of electronic transmissions in WWII (RFP and TINA). https://jproc.ca/rrp/rfp_tina.html — read. An edited version appeared in *AWA Review* 36 (2023).
- VanAlstyne, B. (W5WVO) (2010). Elecraft mailing-list post on CW weighting and TX delay. https://go.mail-archive.com/elecraft@mailman.qth.net/msg93761.html — user claim.
- W7IS (2018/2020). Vertical placement of Vibroplex style speed keys. https://vibroplexadjustment.blogspot.com/2018/03/vertical-placement-of-vibroplex-style.html — via note 11.
- Wolbert, B. (K6XX) (1996/1998). Better QSK waveforms. https://www.k6xx.com/radio/betrqsk.pdf — measured, one rig.

### Repository material

**Research notes** (this pass):

- [research_notes/10-hand-sending-timing-measurements.md](research_notes/10-hand-sending-timing-measurements.md)
- [research_notes/11-keying-instruments-and-motor-timing.md](research_notes/11-keying-instruments-and-motor-timing.md)
- [research_notes/20-human-reception-and-cognition.md](research_notes/20-human-reception-and-cognition.md)
- [research_notes/30-channel-and-equipment-impairments.md](research_notes/30-channel-and-equipment-impairments.md)
- [research_notes/60-data-sources-and-datasets.md](research_notes/60-data-sources-and-datasets.md)
- [research_notes/70-usage-prevalence-and-premises.md](research_notes/70-usage-prevalence-and-premises.md)

**Calculations** (stdlib Python; each `.py` has a matching output):

- [10-hagger1979-table5-3-ratios.out.txt](calculations/10-hagger1979-table5-3-ratios.out.txt) [derived]
- [10-tempo2026-per-recording-summary.out.txt](calculations/10-tempo2026-per-recording-summary.out.txt) [derived and theoretical]
- [11-morse_timing_mechanisms_output.txt](calculations/11-morse_timing_mechanisms_output.txt) [derived and theoretical]
- [20-aural_cw_threshold_theory.out.txt](calculations/20-aural_cw_threshold_theory.out.txt) [theoretical]
- [20-rothkopf_morse_confusions.out.txt](calculations/20-rothkopf_morse_confusions.out.txt) [derived]
- [30-ook-detection-limits-output.txt](calculations/30-ook-detection-limits-output.txt) [theoretical]
- [30-rbn-occupancy-output.txt](calculations/30-rbn-occupancy-output.txt) [measured-data analysis]
- [60-rbn_day_summary_20260120.out](calculations/60-rbn_day_summary_20260120.out)
- [70-rbn_day_speed_distribution.out.txt](calculations/70-rbn_day_speed_distribution.out.txt)

**Earlier repository research** cited through note 30: Fable-5.2 chapters
[31](../../highFidelity-triple_Robust_Modem/Fable-5.2/31-skywave-dispersion-midlatitude-nvis-longhaul.md),
[32](../../highFidelity-triple_Robust_Modem/Fable-5.2/32-skywave-dispersion-highlatitude-equatorial.md),
[33](../../highFidelity-triple_Robust_Modem/Fable-5.2/33-hf-channel-models-and-simulators.md),
[50](../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md) and
[55](../../highFidelity-triple_Robust_Modem/Fable-5.2/55-equipment-and-front-end-effects.md).

**Parallel report:** [01-decoding-approaches-and-implementation-options.md](01-decoding-approaches-and-implementation-options.md).
