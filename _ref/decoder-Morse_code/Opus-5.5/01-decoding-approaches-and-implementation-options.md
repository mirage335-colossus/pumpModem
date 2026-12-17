# Sloppy Morse awaits joint models and data

Machine decoders have copied keyer- and computer-sent Morse acceptably at moderate signal-to-noise ratio (SNR) since the 1970s. Every report from 1975 to 2026 says irregular hand sending degrades them far more than it degrades skilled listeners, yet **no controlled modern test on a shared corpus of real hand-sent Morse has measured that gap**. The only fully published joint Bayesian model of keying, speed, element and text (Bell 1977) still left **about 11–14% letter error for poor senders at high SNR** in simulation without linguistic context. Simple theory shows why: character boundaries exist only as gap durations, so per-element thresholds fail once timing jitter reaches about a quarter of a dot unit. Content and context modelling should therefore help, but unevenly. It should help **strongly for procedure, contest exchanges and fixed messages** such as beacons and repeater IDs, and **moderately for conversational ("ragchew") text**. It **cannot help, or does harm, for callsigns, serial numbers and names** unless "context" means per-stream state and repetition rather than typical-content priors. The only measured Morse language-model gains come from hobby projects, for example an 11.4% relative character-error cut on machine-timed prose, and those projects also document hallucination and language-mismatch harms. The premise that vast curated on/off timing records exist is **refuted as stated**: internet Morse relays already use the format, but nobody archives it, and the largest public timing set (1.8 million intervals) is measured from off-air audio by a single unreviewed contributor. Of the four background premises, "PSK31 at least as common as Morse" is contradicted and "comparable spectral efficiency" is overstated; poor decoder performance on sloppy Morse and firmware CW identification are supported but unquantified. The implementation options below are hypotheses that have never been measured in combination, and better designs may exist. The binding constraint is the stratified hand-sent benchmark that nobody has yet built.

**How to read this report.** It synthesizes research notes [10](research_notes/10-hand-sending-timing-measurements.md), [11](research_notes/11-keying-instruments-and-motor-timing.md), [20](research_notes/20-human-reception-and-cognition.md), [30](research_notes/30-channel-and-equipment-impairments.md), [40](research_notes/40-machine-decoding-literature.md), [50](research_notes/50-content-and-context-modelling.md), [60](research_notes/60-data-sources-and-datasets.md) and [70](research_notes/70-usage-prevalence-and-premises.md), and the calculation programs and outputs in [calculations/](calculations/). The companion report [00-phenomenon-and-literature-synthesis.md](00-phenomenon-and-literature-synthesis.md) covers the natural phenomenon: sending timing, instruments, human reception and the channel. This report repeats that material only where an implementation choice depends on it.

Evidence labels follow the notes:
- **[measured]**: real or recorded signals or data.
- **[simulated]**: an author's synthetic signals.
- **[derived]**: arithmetic on published values.
- **[modelled]**: someone else's model.
- **[theoretical]**: a model calculation with stated assumptions.
- **[claimed]**: an assertion without a described method.
- **[anecdotal]**: a single report or opinion.

Source classes appear as peer-reviewed, thesis, technical report, standard, preprint, trade magazine, software, dataset, hobbyist, or search-result summary (a search-engine excerpt of a page that was not read; lower confidence). Nothing here was implemented or tested in this repository.

## 1. Machines copy keyers well and hands poorly, but nobody has measured the gap

### Seven decades of decoders converge on one fragile recipe

Machine transcription of hand-sent Morse began with **Gold's MAUDE at MIT Lincoln Laboratory (built by 1958, published 1959)**. Its decisions used relative mark and space durations, code structure and elementary properties of language. It produced easily readable text for 90–95% of 184 operators [measured; peer-reviewed abstract]. Gold expected it to remain inferior to a human until word-level vocabulary was added ([Gold 1959 abstract](https://search.isc.ac/Inventory/49/944659.htm); [Gold 1959](https://doi.org/10.1109/tit.1959.1057478)). Dictionary correction followed within three years: the "degarbler" corrected about 70% of simulated Morse garbles when 0–10% of characters were garbled [simulated; abstract only] ([McElwain & Evens 1962](https://doi.org/10.1016/s0019-9958(62)90657-5)).

A US Navy-funded line at the Naval Postgraduate School, motivated by signals intercept, produced the most rigorous result. **E. L. Bell's 1977 dissertation** treats demodulation, element segmentation, speed tracking and decoding as one Bayesian state-estimation problem on a trellis of Kalman filters. A pruned "tree decoder" keeps 8–16 paths with a one-second decision delay. Bell explicitly compared the problem to continuous speech recognition ([Bell 1977](https://hdl.handle.net/10945/26668); [note 40](research_notes/40-machine-decoding-literature.md)).

Three conclusions from that era still stand:
- A per-element decoder cannot recover from its own boundary errors.
- Speed and operator variability must be tracked jointly with segmentation.
- Context, linguistic and format, is needed for non-random text.

Bell also wrote that transcribing hand-keyed Morse at an acceptable error rate, without knowing the sender's characteristics, remained unsolved in general. Hickey (1976) judged most decoding algorithms deficient ([Hickey 1976](https://calhoun.nps.edu/entities/publication/00bb69ba-5b2b-4f2e-afe9-ecde5a17c230)).

Since then, amateur and commercial decoders have mostly implemented variants of one recipe:
1. Narrowband tone detection.
2. An envelope threshold with hysteresis.
3. Speed estimation from dot/dash statistics.
4. Fixed decision ratios of about 2 dot units (dot versus dash) and about 4–5 units (character versus word space).
5. Table lookup.

The open-source examples are explicit. fldigi's legacy decoder updates speed only from consecutive marks whose ratio lies between 2 and 4, and a code comment notes that this suits keyer-sent code but varies on straight keys ([fldigi cw.cxx](https://github.com/w1hkj/fldigi/blob/master/src/cw_rtty/cw.cxx)). ggmorse grid-searches speed and threshold against ideal unit ratios ([ggmorse](https://github.com/ggerganov/ggmorse)). Commercial products such as CW Skimmer, MRP40, CwGet and built-in transceiver decoders are undocumented. CW Skimmer is described only as Bayesian and multichannel [claimed] ([CW Skimmer](https://www.dxatlas.com/CwSkimmer/)).

Two other literatures attacked parts of the problem.

The first is assistive technology (Taiwan, 1996–2007). It built adaptive recognisers for single-switch Morse typing by people with motor disabilities: least-mean-squares (LMS) speed predictors, adaptive variable-ratio thresholds, neural networks, fuzzy rules and support-vector machines. Recognition on unstable typing rose from about 20% to 75–97% against about 99% for skilled typists [measured; clean switch timing, small N] ([Shih & Luo 1997](https://doi.org/10.1016/s1386-5056(97)00020-8); [Hsieh, Luo & Mao 2000](https://doi.org/10.1109/86.867882); [Luo & Fuh 2001](https://doi.org/10.1080/03091900110052441)). Those methods never faced RF noise, fading or interference.

The second is the post-2017 neural literature, mostly Chinese spectrum-monitoring groups and amateur developers. It converged on spectrogram → CNN → recurrent layers → connectionist temporal classification (CTC) ([Graves et al. 2006](https://doi.org/10.1145/1143844.1143891)), plus detection networks for wideband waterfalls ([DeepMorse](https://doi.org/10.1109/access.2019.2923084); [MorseNet](https://doi.org/10.1109/access.2020.3020860); [YFDM](https://doi.org/10.1038/s41598-023-48030-7)). Training and much testing are synthetic, SNR definitions are usually missing, and hand-sent evaluation is rare. The YFDM authors state that no open manual-Morse dataset exists ([note 40](research_notes/40-machine-decoding-literature.md)).

### Comparable numbers are scarce, and few share an axis

SNR figures are comparable only when the reference bandwidth and the power basis are known. The keying duty cycle alone creates a **2.7–3.6 dB ambiguity** between key-down and average power ([calculations/40-morse_decoding_theory.out.txt](calculations/40-morse_decoding_theory.out.txt), section 5). The table converts each figure to SNR in 2500 Hz only where the source states its bandwidth. Conversions: −0.97 dB from 2 kHz, −13.98 dB from 100 Hz, −6.99 dB from 500 Hz, −10.0 dB from 250 Hz, and +0.79 dB from 3 kHz.

| Result | Material | As published | SNR in 2500 Hz [derived] | Label and class |
|---|---|---|---|---|
| Two amateur operators, 25 WPM (Bell 1975) | random letters, keyboard-sent | 5–6% letter error at −13 dB/2 kHz; 1–2% at −10 | −14.0; −11.0 | [measured; 2 subjects; thesis] |
| Pickering 230-D commercial decoder, 25 WPM | same | 4% at −4.4 dB, 22% at −8.9 dB, 61% at −10.5 dB (2 kHz) | −5.4; −9.9; −11.5 | [measured; ~100 letters/cell; thesis] |
| Bell 1975 pre-detection Kalman processor | same | about 10% at −14 dB/2 kHz | −15.0 | [measured; small sample, some entries raised subjectively] |
| Bell 1977 tree decoder, GOOD / POOR sender, 20 WPM | simulated hand keying | 1% / 11% at 9 dB; 6% / 14% at 4 dB (100 Hz) | −5.0; −10.0 | [simulated; ~200 letters/cell, 90% CI ±4–6 points] |
| Bell 1977 field cuts | real off-air, keyboard and hand | 1–10% and 3–15% at 16–20 dB/100 Hz | +2 to +6 | [measured; nine 50 s cuts] |
| AG1LE fldigi SOM/matched filter, 20 WPM | one synthetic file | ~1–1.4% CER at −10 dB, 15–19% at −13 dB (3 kHz noise) | ≈ −9.2; ≈ −12.2 (power basis unstated) | [simulated; hobbyist] |
| DeepCW neural decoder | AWGN, speeds unlisted | under 1.5% at −8 dB, under 8% at −10 dB (2500 Hz) | −8; −10 | [simulated; self-reported] |
| Theory: ideal noncoherent per-dot detector, 20 WPM | perfect timing | 1% / 10% element error | −10.4 / −14.6 (key-down) | [theoretical] |
| RBN per-skimmer reporting floor | contest and weekday | 1st-percentile SNR median 4 dB/500 Hz | ≈ −3.0 | [measured; reflects spot validation, not detection] |
| Gao et al. CCBC network; Wang et al. DNN-HMM; AG1LE CNN-LSTM-CTC | synthetic and terminal audio | SNR definitions not given | not convertible | [simulated / measured] |

Sources: [Bell 1975](https://hdl.handle.net/10945/21000); [Bell 1977](https://hdl.handle.net/10945/26668); [AG1LE 2013](https://ag1le.blogspot.com/2013/01/morse-decoder-snr-vs-cer-testing.html); [DeepCW](https://github.com/e04/web-deep-cw-decoder); [calculations/30-ook-detection-limits-output.txt](calculations/30-ook-detection-limits-output.txt); [calculations/30-rbn-occupancy-output.txt](calculations/30-rbn-occupancy-output.txt).

Outside the SNR axis, the real-signal figures are these:
- **Fu, Lin & Pao (1993):** about 96.4% recognition on real amateur hand-keyed recordings, with 6.5% of characters rejected [measured; abstract only] ([Fu et al. 1993](https://doi.org/10.1117/12.152533)).
- **Hagger (1979):** machine transcription reached about 70% of a human operator's copy quality on manual Morse against 95% or better on automatic Morse [measured; thesis abstract]. Individual manual tapes typically scored 79–89% agreement, and poor tapes 28–61% ([Hagger 1979](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)).
- **Montnémery et al. (1995):** humans outperformed early-1990s commercial decoders at low SNR below about 20 WPM [measured; abstract-level] ([Montnémery, Almqvist & Harris 1995](https://doi.org/10.3109/01050399509042211)).
- **Gao et al. (2022):** 96.68% character accuracy on 447 ten-second segments from a telegraph-training terminal. The CRNN baseline's sample accuracy fell from 94% on synthetic data to 61% on that terminal audio [measured; preprint] ([Gao et al. 2022](https://doi.org/10.21203/rs.3.rs-1988996/v1)).
- **DeepFist:** about 7% character error rate (CER) on 198 machine-sent ARRL practice clips [measured; self-reported] ([DeepFist](https://github.com/n9bc/DeepFist)).
- **morseformer:** the only hand-keyed over-the-air bench found reports **17.75% CER and 44.31% word error rate (WER) on 26 ragchew clips (31 minutes) from two operators** [measured; hobbyist] ([morseformer](https://github.com/sderhy/morseformer)).
- **Contest callsigns:** skimmer extraction is about 98–99% correct per skimmer, aided by repetition rules and pattern files [measured; method unstated] ([N6TV 2012](https://www.kkn.net/~n6tv/N6TV_Dayton_2012_Using_the_RBN.pdf)).

No benchmark, competition or dataset ties these together. The 2014–15 Kaggle "Morse Learning Machine" was won by exploiting the generator's constant speed and fixed pauses ([AG1LE 2015](https://ag1le.blogspot.com/2015/01)).

One derived observation deserves caution. At 25 WPM, Bell's operators copied random letters at 5–6% error at about −14 dB in 2500 Hz. There each dot carries only about 6.8 dB Ed/N0, close to the 7.2 dB an ideal noncoherent detector needs for 10% per-dot error ([calculations/30-ook-detection-limits-output.txt](calculations/30-ook-detection-limits-output.txt)). If Bell's SNR was key-down power, listeners beat per-element detection by integrating whole character patterns. If it was average power, the gap shrinks by about 3 dB. Either way, **per-element detection limits are the wrong ceiling for character recognition**, and no character-level or joint-sequence bound for realistic fists exists ([note 40](research_notes/40-machine-decoding-literature.md), theory gaps).

### Why local decisions fail on sloppy fists

Morse is a variable-length code that is not prefix-free (E is a prefix of A), so only gap durations mark character boundaries. Shannon computed the noiseless capacity of the telegraph constraint as about 0.539 bit per unit time, and uniformly random letters use about 78% of it [theoretical] ([Shannon 1948](https://doi.org/10.1002/j.1538-7305.1948.tb01338.x); [calculations/40-morse_decoding_theory.out.txt](calculations/40-morse_decoding_theory.out.txt)). Removing the letter spaces from random five-letter groups leaves a **median of about 18,000 valid parses, about 2.8 bits of boundary uncertainty per character** [theoretical]. Most of the information that resolves a parse therefore lives in gap durations.

Under i.i.d. proportional Gaussian jitter, a fixed 2-unit threshold gives **11.3% character error at σ/mean = 0.2 against 2.95% with the optimal threshold**. Above σ/mean ≈ 0.25, even optimal per-element thresholds exceed 10% ([calculations/40-morse_decoding_theory.out.txt](calculations/40-morse_decoding_theory.out.txt)).

Measured fists sit in that range. Off-air amateur recordings show per-element jitter of 0.05–0.48 dot units (median 0.19) and per-recording mean dash:dot ratios of 2.78–6.63. Within-recording variance dominates: 84% of per-word ratio variance and 96–99% of word-speed variance [measured; derived] ([Hindman & Cantley 2026](https://doi.org/10.1088/2634-4386/ae84f7); [calculations/10-tempo2026-per-recording-summary.out.txt](calculations/10-tempo2026-per-recording-summary.out.txt)). A 1976 Technology Services Corporation (TSC) analysis of 55 hand-keyed samples, known only through Bell, found:
- individual duration densities that are non-Gaussian and unique to each operator;
- statistics that change with key type;
- speed changes averaging 2.5 WPM between ten-pair segments, with 8–10 WPM not uncommon [measured; secondary] ([Bell 1977](https://archive.org/details/optimalbayesiane00bell)).

The companion report and notes [10](research_notes/10-hand-sending-timing-measurements.md) and [11](research_notes/11-keying-instruments-and-motor-timing.md) develop this into three time scales:
1. A per-operator, per-instrument static bias in ratio, weight, spacing and "swing".
2. Slow but frequent speed changes.
3. Position-dependent element jitter.

Note 11 also gives a generative sketch per instrument class (keyboard, paddle with keyer, bug, straight key, sideswiper) with characteristic failure events. The channel adds its own distortions ([note 30](research_notes/30-channel-and-equipment-impairments.md)):
- Fading against a fixed threshold changes measured mark length by up to one filter rise time, −34% to +41% of a dot at 40 WPM with a 50 Hz filter [theoretical].
- Slow Rayleigh fading raises the 1% element-error requirement by about 14 dB [theoretical], using the noncoherent and fluctuating-target statistics of [Marcum 1960](https://doi.org/10.1109/TIT.1960.1057560) and [Swerling 1960](https://doi.org/10.1109/TIT.1960.1057561).
- Impulsive noise mostly creates false marks.

Humans handle all this with strategies note 20 identifies as best supported ([note 20](research_notes/20-human-reception-and-cognition.md)):
- delayed, lattice-like commitment ("copying behind" by one to two words, more for experts);
- hierarchical letter, word and phrase units;
- rate-relative whole-pattern recognition;
- explicit erasures with later repair;
- stream separation by pitch and style;
- fist adaptation.

These strategies are documented mostly by testimony, not by measurement ([Bryan & Harter 1899](https://doi.org/10.1037/h0073117)).

## 2. Two background premises are contradicted and two are unmeasured

| Premise | Verdict | Principal evidence | Label |
|---|---|---|---|
| (a) PSK31 at least as common as Morse | **Contradicted** in every mode-share dataset found (2006–2026) | Club Log, all days: CW 40.8% vs PSK 6.1% (2011) and 40.6% vs 4.6% (2016), so CW was 6.7–8.9× PSK. Mon–Thu only: 38.1% vs 11.4% (2011), 3.3–5.1×. 2025: CW 17.27% vs PSK 0.12%, about 143×. PSK peaked around 12–14% in 2009–2011 (chart reading). | [measured] |
| (b) Comparable spectral efficiency | **Same order of magnitude but overstated**; CW is 3–5× lower per hertz | CW about 0.10 bit/s/Hz at any speed (first-order 4.1 bit/char in the ITU necessary bandwidth 5×WPM/1.2 Hz); PSK31 0.32 bit/s/Hz in 62.5 Hz, 0.43 in its 46 Hz simulated 99% bandwidth, 0.50 raw; FT8 0.10–0.12. Eb/N0: FT8 about 5.3 dB, PSK31 about 9–11 dB, ear-copied CW 9–19 dB peak depending on the copy threshold assumed. | [theoretical; derived] |
| (c) Basic amateur decoders not very effective on sloppy Morse | **Supported qualitatively and consistently, 1975–2026; never quantified in a controlled modern test** | Bell 1977 and Hickey 1976 assessments; 1983 reviews (bug keying gave very high error rates; a slightly mis-spaced QSO phrase garbled by the machine was fully copied by the reviewer); 2002 SDR decoder manual blaming bad keying; RBN guidance asking for good spacing and repeated callsigns; hobbyist 2020–2026 statements that hand-sent fists remain unsolved | [measured, old; anecdotal] |
| (d) Embedded firmware Morse for repeater users | **Supported as regulated common practice; prevalence unquantified** | 47 CFR 97.119 permits CW identification and caps automatic ID devices at 20 WPM; controller defaults of 18–20 WPM (RC-100 at 500 Hz, Yaesu DR-1); Arcom RC210 programmable 5–50 WPM; the NHRC-2's PIC firmware generates its CW; open-source Arduino and Raspberry Pi controllers. No census of CW versus voice IDs was found, and several manuals were seen only as search-result summaries. | [standard; software; search-result summary] |

Sources: [Club Log modes.csv](https://clublog.org/modes.csv) via [calculations/70-clublog_mode_shares.out.txt](calculations/70-clublog_mode_shares.out.txt); [G7VJR 2021 chart](https://g7vjr.org/2021/03/club-log-activity-report-2021-update/); [calculations/70-mode_efficiency.out.txt](calculations/70-mode_efficiency.out.txt); [ITU-R SM.1138-3](https://www.itu.int/dms_pubrec/itu-r/rec/sm/R-REC-SM.1138-3-201910-I!!PDF-E.pdf); [G3PLX PSK31](https://det.bi.ehu.es/jtpjatae/pdf/p31g3plx.pdf); [Franke, Somerville & Taylor 2020](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf); [Siwiak & Pontius 2013](https://www.k0nr.com/wordpress/wp-content/uploads/2025/03/Mode-sensitivity-2013-Dec-QST-Siwiak-Pontius-1.pdf); [HRT Apr 1983](https://worldradiohistory.com/UK/Ham-Radio-Today/80s/HRT-1983-04-Page-0060.pdf); [5B4AZ manual](https://www.qsl.net/5/5b4az/pkg/hpsdr/lhpsdr/doc/morse/morse.html); [RBN guidance](https://www.reversebeacon.net/pages/How+to+get+spotted+by+the+RBN+44); [47 CFR 97.119](https://www.law.cornell.edu/cfr/text/47/97.119); [RC-100 manual](https://www.repeater-builder.com/mcc/pdfs/rc-100-man-v3_7.pdf); [NHRC-2 manual](https://www.repeater-builder.com/nhrc/manuals/obsolete/nhrc-2-manual-reva.pdf); [note 70](research_notes/70-usage-prevalence-and-premises.md).

The PSK31 premise probably reflects PSK31's real prominence among sound-card *keyboard* modes. On ordinary weekdays in Club Log it exceeded RTTY (11.4% against 5.1% in 2011), so "the most common keyboard digital mode before FT8" holds. Club Log's computer-logging DXer bias cannot plausibly reverse a 3–9× gap, but **1998–2005 remains unmeasured** because no mode-share data before 2006 were found.

For a decoder project the relevant framing is the following ([note 70](research_notes/70-usage-prevalence-and-premises.md)):
- CW is today the second most-logged amateur HF mode after FT8, at **16–20 million logged QSOs per year** (flat since 2011).
- It is about one QSO in five on Parks on the Air (POTA) ([POTACAT](https://potacat.com/pota-statistics/)).
- It dominates the Reverse Beacon Network (RBN).
- Its weekend excess (17% of all-days QSOs against 11% Mon–Thu in 2025) points to contest operating: fast, formatted and largely keyer- or computer-sent.

The efficiency premise has a corollary for context modelling. The redundancy that makes CW spectrally inefficient for random information is exactly what a context model spends. English drops from about 4 bits per letter at first order to about 1–2 bits under word and long-range models ([Shannon 1951](https://doi.org/10.1002/j.1538-7305.1951.tb01366.x)).

## 3. Context pays most where traffic is formulaic and least where it is informative

### Proposal 1, common words, abbreviations and phrases: plausible, standard-backed, but unquantified

The structure of most CW turns is mandated or conventional:
- **Procedure.** ITU-R M.1677-1 fixes the calling order: called call up to twice, `DE`, own call, `K`. It also defines procedural signals such as the eight-dot error signal, `.-.-.` and `...-.-` ([ITU-R M.1677-1](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf)).
- **Contest exchanges.** Sponsor rules fix them. CQ WW sends RST plus CQ zone; CQ WPX sends RST plus serial; ARRL Sweepstakes sends serial, precedence, own call, check and section; the CWT sends name plus member number ([CQ WW rules](https://cqww.com/rules.htm); [CQ WPX rules](https://www.cqwpx.com/rules.htm); [ARRL Sweepstakes](https://www.arrl.org/sweepstakes); [CWops tests](https://cwops.org/cwops-tests/)).
- **Teaching.** The CW Academy curriculum teaches a consistent rubber-stamp QSO order with about 100 abbreviations ([CW Academy curriculum](https://cwops.org/wp-content/uploads/2025/02/Beginner-curriculum.htm)).

The proposal is therefore **strongly supported for procedural tokens and contest exchanges**. It is **unquantified for real conversations**: no published, provenance-documented corpus or frequency study of real amateur CW QSO text was found. Word lists such as Morse Code Ninja's top-N sets do not state their source. The only linguistic study of amateur radio talk found (Gibbon 1981) could not be read in full, and whether it covered CW or phone is unknown ([Gibbon 1981](https://doi.org/10.1017/S004740450000840X); [note 50](research_notes/50-content-and-context-modelling.md)).

Several tokens also need **field context to be decoded at all**:
- Cut numbers make digits into letters (T for 0, N for 9, A for 1). The sources conflict on 7 (G in one club table, B by the "keep one dash" rule).
- `5NN` is an RST in a fixed slot.
- Prosigns are run-together letter pairs.

An open neural decoder trained on standard spaced text split `SK`, `KN` and `BK` into separate letters and decoded `5NN` as `5MN` or `ENN`. Targeted fine-tuning fixed this at some cost in recall [measured; hobbyist] ([morseformer CHANGELOG](https://github.com/sderhy/morseformer/blob/main/CHANGELOG.md)). A token lexicon must therefore hold spaced and run-together forms and cut-number aliases, and should be typed by slot.

### Proposal 2, whole words, phrases and transmissions as hypotheses: right for structure, wrong for slots

Four lines of evidence support choosing hypotheses at the word, phrase and transmission level.

1. **Human listeners.** Meaningful text supports a buffer of 40–60 or more elements against 3–4 for disconnected items. Experts deliberately delay commitment, and familiar phrase openings can also mislead them ([Bryan & Harter 1897](https://doi.org/10.1037/h0073806); [Bryan & Harter 1899](https://doi.org/10.1037/h0073117)). A 1983 reviewer reported fully copying a slightly mis-spaced QSO phrase that a decoder garbled [anecdotal] ([HRT Apr 1983](https://worldradiohistory.com/UK/Ham-Radio-Today/80s/HRT-1983-04-Page-0060.pdf)).
2. **Machine evidence on higher-level units.** In Bell's simulations of keyboard-sent signals at 50 WPM (7 dB in 100 Hz), an independent-letter source model gave **16% letter error against 36% for a first-order symbol Markov model** [simulated; OCR-parsed] ([Bell 1977](https://hdl.handle.net/10945/26668)). Bell (1975) found that symbol-level Viterbi decoding helped only when the input error rate was already about 10% or less [measured] ([Bell 1975](https://hdl.handle.net/10945/21000)). Weak, low-order context cannot rescue poor acoustics.
3. **Turn structure and built-in redundancy.** Calls are sent twice, exchanges are repeated on `AGN` or `NR?`, CQ loops repeat, the radiogram check is a word count, and Sweepstakes requires one's own call in the exchange. These give repeated acoustic observations of the same unpredictable item.
4. **Behaviour patterns themselves are modellable events** ([note 10](research_notes/10-hand-sending-timing-measurements.md); [K4SWL 2023](https://onallbands.com/?p=6276)):
   - error signals (eight dots, run-together HH, or 8–10 Es followed by a restart at the last good character);
   - partial-call queries such as `R?` in pileups;
   - keyer users speeding up `5NN`.

The same evidence marks the limits. Callsigns are the least predictable content. Over the [Super Check Partial](https://www.supercheckpartial.com/) (SCP) list of 50,024 active contest calls, a known call costs **15.6 bits (3.0 bits per character)**, and a held-out novel call about **25 bits (about 4.0 bits per character)** under a smoothed character model [measured; modelled]. That is roughly the uncertainty of English letters under a unigram model, and two to four times that of English under word or long-range models. Worse, **40.4% of listed calls have another listed call one Morse element away**, and 64.0% have one at a single-character substitution [measured] ([calculations/50-callsign-and-exchange-entropy.out.txt](calculations/50-callsign-and-exchange-entropy.out.txt)). Contest log checking shows the trade-off ([CQ WW CW 2013 log-checking report](https://cqww.com/blog/cq-ww-cw-2013-log-checking-reports/)):
- 1.5% of CQ WW CW 2013 calls were busted;
- 56.3% of unique calls were judged busts;
- the remaining 43.7% were real rare stations, which a closed-vocabulary constraint would have destroyed [measured; derived].

| Content class | Predictability | Context that is safe | Main risk |
|---|---|---|---|
| Procedural tokens (`CQ`, `DE`, `K`, `KN`, `TU`, `73`, `<SK>`, `AGN`, `?`) | very high, closed set | lexicon, turn grammar | insertion into noise |
| Fixed messages (beacons, ARDF, navaid and repeater IDs) | near-total | known templates plus schedule | forced fit when absent |
| Contest fixed tokens (`5NN`, precedence, class) | very high | contest rules, slot typing | cut-number aliasing |
| Station-dependent fields (zone, state, section, name, member number) | high *given the call* | call-to-field mapping, rosters | wrong call gives wrong field; stale data |
| Serial numbers | low stateless; high with per-station counter | per-station counter, elapsed time | jumps, multi-transmitter sequences |
| Names, QTH, rig, WX | moderate | class lists, in-QSO cache | substituting common values |
| Free ragchew text | English-like | word or character LM matched to the language | language mismatch, plausible fabrication |
| Callsigns | lowest | format grammar, repetition, in-QSO cache, multiple receivers, soft activity prior | rare-call suppression, valid-neighbour busts |

The table is condensed from [note 50](research_notes/50-content-and-context-modelling.md). Its rankings are derived, not measured.

The verdict on proposal 2: **use it to select turn-level structure and to pool repeated observations; do not let it override character evidence inside unpredictable slots.** The uniform upper bounds per contest field show the content is not uniformly informative: zone 5.32 bits, Sweepstakes precedence 2.58 bits, serial 6.6–12.3 bits [theoretical] ([calculations/50-callsign-and-exchange-entropy.out.txt](calculations/50-callsign-and-exchange-entropy.out.txt)). The decoder should weight context by slot type.

### What measured context gains exist, and what they cost

No peer-reviewed evaluation of language models, lexicons or weighted finite-state transducers (WFSTs) for Morse was found. The hobbyist morseformer project (a conformer with CTC and RNN-T heads) is the best-documented case [measured; hobbyist; small benches] ([morseformer README](https://github.com/sderhy/morseformer); [CHANGELOG](https://github.com/sderhy/morseformer/blob/main/CHANGELOG.md)). Its offline character-LM shallow fusion **cut CER by 11.4% relative on 120 chunks of machine-timed ebook2cw prose audio**. Against that:
- A language model trained only on ham-radio templates was null on synthetic data and **hurt real prose**.
- An English language model **hurt French**.
- Streaming fusion regressed.
- Internal-LM-estimation fusion was catastrophic (+83% CER).
- On 150 noise-only samples, false characters per sample were 1.50 for the baseline, 1.01 with LM fusion alone, and **0.17 with an acoustic confidence gate applied before the language model**.
- Its anti-hallucination training caused an AWGN regression at low SNR.

Speech recognition independently documents these failure modes. About 1% of Whisper transcriptions contained invented phrases, more often for speakers with long non-vocal stretches [measured] ([Koenecke et al. 2024](https://doi.org/10.1145/3630106.3658996)). For hand-sent real audio, **the size of any context gain is unmeasured**. The morseformer hand-keyed bench reports no with-and-without comparison in the material reviewed.

## 4. Curated on/off timing archives do not exist yet

### Proposal 3: the format exists, the archives do not

Several internet Morse systems already transmit exactly the requested minimal record ([note 60](research_notes/60-data-sources-and-datasets.md)):
- **CWCom and MorseKOB** send signed-millisecond mark/space arrays per character ([CWCom protocol](https://github.com/Morse-Code-over-IP/protocol-cwcom)).
- **Vail** relays uint16 millisecond duration arrays with a millisecond timestamp ([Vail protocol](https://github.com/Vail-CW/vail_repeater_depricated/blob/HEAD/docs/protocol.md)).
- **PyKOB** writes a local JSON-lines recording with timing arrays, wire and station IDs ([PyKOB recorder.py](https://github.com/MorseKOB/PyKOB/blob/master/src.py/pykob/recorder.py)).

But the relays are relays. The KOB server logs only connections. The current Vail repeater keeps state in memory and retains only recent text chat ([MorseKOB server](https://sites.google.com/site/morsekob/server); [Vail web repeater](https://github.com/Vail-CW/vail_web_repeater)). Morserino's MOPP protocol discards fist timing, sending only symbols and the origin speed ([MOPP](https://github.com/Morse-Code-over-IP/protocol-mopp)). Much traffic on these systems is machine-generated news and practice feeds. Sending trainers that score against a target text (Vail Master, PCW Fistcheck) publish no user data.

**No curated, published archive of human key timing with ground-truth text was found** from any operator, club, academic group or repository. Every human-sent timing study found from 1935 to 2023 is small and unreleased. Machine-sent "polite" Morse is plentiful, for example W1AW practice audio with exact text ([ARRL code practice](https://www.arrl.org/code-practice-files)). It adds little beyond what a generator produces, because machine timing is reproducible from text and speed.

The barrier is curation, consent and retention policy, not technology. Callsign-linked fist timing is re-identifying, and recent RBN-derived deposits publish only callsign-free aggregates ([Mir 2026](https://zenodo.org/records/24540914)).

### What actually exists, and how independent it is

| Source | Ground truth | Scale | Access | Limits |
|---|---|---|---|---|
| **cw-morse1** (Hugging Face, created 2026-12-14) | consensus transcripts with character times; audio-measured marks and gaps | 59 source recordings; 135,441 accepted excerpts; **1,811,576 key-down intervals**; test split 5,566 clips | mixed: owner-authorized for decoder training and evaluation only; some CC0 and CC BY 4.0 | single contributor; labels mostly from agreement checks, explicitly not fully human-reviewed; sender type unlabelled; median element jitter about 2% and dash:dot about 3.0 suggest keyer-dominated material (an inference) |
| **TEMPO** (Hindman & Cantley 2026) | per-word dash:dot ratio, word-speed factor, per-recording jitter | 44 off-air recordings; 27,323 word ratios | paper CC BY 4.0; code and derived data MIT; audio not redistributed | calibration experiment inside a neuromorphic benchmark paper; extraction rule unstated; per-word arrays lack confirmable recording labels |
| **HamSCI 2017 Solar Eclipse QSO Party (SEQP)** | submitted logs (calls, exchanges, minute times), RBN, cluster and PSKReporter spots | 20,211 CW QSO lines in 312 logs; roughly 0.5 TB of 192 kHz multi-site I/Q | CC BY 4.0 | minute times and integer kHz; contest-stylised; senders mostly keyer-timed; no full text |
| **RBN raw archive** | spotted call, 0.1 kHz frequency, SNR in 500 Hz, skimmer WPM, spot type | 6,498 daily files, 2009-02-21 to 2026-12-16, about 24 GB zipped | free for study; results to be shared | no timing or text beyond calls; biased toward clean, repeated, keyer-sent CQs |
| **Public contest logs** | per-QSO calls and exchanges, minute times | CQ WW CW 7,961 logs (2024); CQ WPX | public, contact fields stripped | stylised content; busted entries included |
| **Beacons, satellites, W1AW off-air** | known or schedule-derived text through real channels | NCDXF 18 beacons; SatNOGS CW observations | varied; ARRL text all rights reserved | machine-sent; separates channel from fist only |
| **SCP list** | 50,024 active contest calls | — | licence not found | contest- and activity-biased |

Sources: [cw-morse1 card](https://huggingface.co/datasets/parsimo2010/cw-morse1); [cw-morse1 licence](https://huggingface.co/datasets/parsimo2010/cw-morse1/blob/main/LICENSE.md); [Hindman & Cantley 2026](https://doi.org/10.1088/2634-4386/ae84f7); [TEMPO repository](https://github.com/tessercode/tempo); [KC2LRC I/Q](https://zenodo.org/records/858422); [SEQP data](https://zenodo.org/records/2483022) with [calculations/60-seqp_log_summary.out](calculations/60-seqp_log_summary.out) and the analysis paper [Frissell et al. 2018](https://doi.org/10.1029/2018gl077324); [RBN raw data](https://www.reversebeacon.net/raw_data/); [CQ WW public logs](https://cqww.com/publiclogs/); [NCDXF beacons](https://www.ncdxf.org/beacon/); [SatNOGS API](https://network.satnogs.org/api/observations/?format=json&transmitter_mode=CW&status=good).

**Are TEMPO and cw-morse1 related?** On 2026-12-17 this report checked the published manifests: the cw-morse1 dataset card and its `manifests/recordings.json`, and the TEMPO repository README. They show **no shared recordings and no cross-citation**.

TEMPO's repository lists Audacity label files for six Italian slow-speed recordings dated 2026-03-12 (3557 and 7030 kHz) and one QRQcw "CFO net" recording dated 2011-12-20. It does not name its remaining recordings; the paper attributes the 44 to an Italian off-air archive and a CC BY-NC-ND CFO-net archive.

The 59 cw-morse1 sources are:
- the contributor's HDSDR, Gqrx and WebSDR captures dated 2026-11-19 to 2026-12-12;
- two Freesound clips;
- the 1944 US film *Technique of Hand Sending*;
- three noise recordings;
- an undated file named `forty.wav`;
- the 2017 KC2LRC recording.

The two are therefore independent at the recording level, with residual uncertainty only for TEMPO's unnamed recordings and cw-morse1's undated items. Whether the contributors overlap is unknown. Both derive timing from received audio, so they share a method limitation: detector and channel bias in apparent durations. They do not share data.

Two other links matter. TEMPO's word list is NeuroMorse's top-50 English words, so TEMPO and the NeuroMorse dataset are related ([NeuroMorse](https://doi.org/10.1088/2634-4386/add36c)). More consequentially, **3,650 of cw-morse1's 5,566 test clips come from the KC2LRC 20 m recording of 21 August 2017, which is one of the HamSCI SEQP I/Q deposits** ([Zenodo 858422](https://zenodo.org/records/858422)). An evaluation that uses both cw-morse1 and SEQP must deduplicate.

Two further derived facts shape what these sources can support. cw-morse1's median clip SNR is 10.5–12.2 dB in 250 Hz, **about +0.5 to +2 dB in 2500 Hz** [derived; measurement definition not inspected]. That is far above the theoretical element-detection limits near −10 dB at 20 WPM, so the set is mostly not a weak-signal benchmark. Second, every RBN speed and SNR statistic is a CW Skimmer estimate whose algorithm, and whether it follows PARIS timing, is undocumented.

## 5. Ten candidate designs, all still hypotheses

No design below has been measured on a shared real hand-sent benchmark, and none can be ranked best on current evidence. The components are well understood individually; the evidence gap is in their combination and in real data. Note 40 lists the combinations not found in the public literature: a joint timing, speed and lexicon/LM decoder with calibrated confidence evaluated on real hand-sent audio; explicit per-operator adaptation; self-supervised training on large untranscribed off-air audio; neural front ends with Bayesian duration back ends; joint decoding of co-channel signals; and particle-filter or interacting-multiple-model (IMM) speed tracking ([note 40](research_notes/40-machine-decoding-literature.md)). Better designs, such as end-to-end joint discriminative models, RNN-T variants or neural lattice rescoring, may outperform anything listed here.

| # | Option | Demonstrated (label) | Plausible but untried | Failure modes (documented or expected) | Evaluation it needs |
|---|---|---|---|---|---|
| 1 | Narrowband detection and multi-signal front end | universal; whole-passband decoding up to 700 signals [claimed]; fldigi 30-channel viewer [software]; CNN/YOLO detection in spectrograms [simulated or real background] | matched detection bandwidth gains 3–6.5 dB over a 500 Hz energy detector at 1% element error [theoretical]; joint separation of co-channel signals | AGC capture; noise bursts accepted as marks; a weaker interferer decoded in the wanted signal's spaces (Bell field cuts); zero-beat pileups; LEO beacon drift of about 67 Hz/s at 145.9 MHz and 201 Hz/s at 435 MHz at closest approach [theoretical] | false marks on noise-only input; co-channel and drift strata |
| 2 | Soft envelope and element likelihoods | Kalman envelope filtering cut letter error by ≥50%, 65% with smoothing [measured; lab, small] | probabilities propagated up to the lexicon; robust statistics for impulsive noise | threshold-dependent mark lengths under fading; sender weight confounded with detector weight | likelihood calibration; ablation by channel factor |
| 3 | Speed and timing tracking | switching-Kalman tree decoder [simulated]; 90 h without divergence [measured]; LMS/variable-ratio trackers raised recognition of unstable switch typing from about 20% to 75–97% [measured; clean input] | explicit-duration HMM/HSMM; particle filter; IMM | characters lost after speed steps; level-sensitive estimators; pair-based trackers fail when dash:dot leaves 2–4 | lock-in time; error after speed steps; instrument strata |
| 4 | Joint segmentation and decoding, composed WFST (H∘C∘L∘G), beam search, n-best | standard in speech recognition [peer-reviewed]; letter-level model 16% vs 36% [simulated]; degarbler [simulated]; character-LM fusion −11.4% relative CER on machine-timed prose [measured; hobbyist] | full composition with explicit durations on real hand-sent audio | LM fills noise; mismatched LMs harm; familiar-phrase capture; streaming fusion regressions | with/without each context layer; latency–accuracy curve |
| 5 | Per-sender (fist) adaptation | per-user adaptive recognisers 75–97% [measured; small N; clean input]; Bell 1975's processor did better on sloppy than on perfect code because it was tuned for sloppy statistics [measured] | MLLR-style adaptation of duration models; per-station ratio priors; features in the style of WWII TINA fist identification | stations alternate within a QSO; short transmissions; adapting to errors | cold versus warm start; per-sender learning curves |
| 6 | Neural CTC, CRNN, conformer or transformer | 96.68% on terminal audio [measured; preprint]; about 7% CER on machine-sent practice [self-reported]; 17.75% CER on hand-keyed ragchew [hobbyist] | generators calibrated to measured fists; self-supervised pretraining on untranscribed off-air audio | synthetic-to-real gap; 1.5 false characters per noise sample before gating; prosign and cut-number tokenization | stratified real test; false characters on noise; calibration |
| 7 | Hybrid: neural front end with explicit duration and lexicon back end | DNN-HMM 1.1% WER at 8 dB and 18% at −3 dB [simulated; SNR undefined] | neural posteriors fed into a Bell-type speed state and an HSMM/WFST | double-counted internal LM; mismatch between frame posteriors and the duration model | ablation against pure neural and pure explicit systems |
| 8 | Known-message and template detection | fixed formats documented [standard]; RBN labels beacon spots [measured]; schedule-labelled beacon clips used as test data [software] | whole-message matched templates with schedule priors | forced fit when absent; schedule changes; voice over an ID; overlapping repeater IDs | false-alarm rate when absent; detection probability versus SNR |
| 9 | Callsign priors that stay open-vocabulary | 2–4 repetitions plus a pattern file; about 1–2% probable busts per skimmer [measured; method unstated] | activity-weighted format transducer with mass for unseen calls; in-QSO cache; multi-receiver fusion | rare-call suppression; busts between two valid calls; run-together prefixes | exact match and false-call rate; not-in-SCP stratum |
| 10 | Erasures and second-pass repair | human practice [expert]; mature noisy-channel correction in OCR and spelling [peer-reviewed]; single-edit autocorrect [software, no numbers] | a Morse-specific confusion and fist-failure error model | repair inventing plausible text; error-signal runs misparsed | marking of changed characters; repair precision |

### Front end, soft features and timing tracking

Options 1–3 address the phenomenon the companion report describes: an arbitrary pitch that drifts; contest neighbours at a median spacing of 300–400 Hz, with 12–22% within 200 Hz; flutter and auroral fading of 10–70 Hz; impulsive noise that produces false marks; and receivers whose filters and automatic gain control (AGC) reshape envelopes ([note 30](research_notes/30-channel-and-equipment-impairments.md); [calculations/30-rbn-occupancy-output.txt](calculations/30-rbn-occupancy-output.txt)).

The theory favours matching the detection bandwidth to the element rate, a 3–6.5 dB gain over a 500 Hz energy detector at 1% element error. Coherent detection gains only about 1 dB more, so phase tracking buys little for on/off keying [theoretical] ([calculations/30-ook-detection-limits-output.txt](calculations/30-ook-detection-limits-output.txt)).

Bell's field cuts show the dominant real failures were not thermal noise:
- noise bursts accepted as faded marks;
- a weaker interferer decoded during the wanted signal's spaces under receiver AGC;
- one leg of a teletype signal.

A credible front end must therefore treat stream separation and impulse rejection as first-class problems. It should also report detector-induced duration bias separately from sender timing. Hagger's automatic-tape ratios show that detection bias can exceed hand-sending bias ([Hagger 1979](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346); [note 10](research_notes/10-hand-sending-timing-measurements.md)).

For speed tracking, Bell's switching-Kalman trellis is the only joint model published with simulations and field cuts ([Bell 1977](https://hdl.handle.net/10945/26668)). Its only public port, an fldigi experiment, never reported error rates; its speed estimator was hypersensitive to audio level and swung between 13 and 48 WPM on a 40 WPM signal [anecdotal] ([AG1LE 2013](https://ag1le.blogspot.com/2013/12/new-morse-decoder-part-3.html)). Implementation robustness is therefore part of the hypothesis, not a detail.

The phenomenon argues for per-class rather than single-unit tracking. A bug's dots run at a fixed pendulum rate while its dashes and gaps follow the operator's own tempo, so dots may be at 20 WPM and dashes at 15 or 25 WPM [measured, qualitative; hobbyist]. Machine-sent code changes speed in steps at word boundaries, and assistive users show over-twofold character-to-character jumps ([note 10](research_notes/10-hand-sending-timing-measurements.md); [note 11](research_notes/11-keying-instruments-and-motor-timing.md)). An abrupt speed change already cost Althoff's 1973 decoder several characters ([Althoff 1973](https://calhoun.nps.edu/entities/publication/7329edfb-2e86-40e8-b033-182b5ec68f7b)). Explicit-duration HMMs, particle filters and IMM trackers are natural candidates. None was found applied to Morse, and the particle-filter search was limited, so absence is not proven.

### Joint decoding, context layers and adaptation

Option 4 is the modern form of Bell's formulation. In the speech cascade H∘C∘L∘G, an element and timing model (H) is composed with a Morse character lexicon including prosigns and run-together forms (C), a token lexicon with abbreviations, Q-codes and cut-number aliases (L), and a turn, QSO or contest grammar with typed slots (G). Decoding uses beam search with lattices, n-best lists and posterior confidences ([Mohri, Pereira & Riley 2002](https://doi.org/10.1006/csla.2001.0184); [Allauzen et al. 2007](https://doi.org/10.1007/978-3-540-76336-9_3); [Mangu, Brill & Stolcke 2000](https://doi.org/10.1006/csla.2000.0152); [Wessel et al. 2001](https://doi.org/10.1109/89.906002)).

Pieces exist only in isolation. Hamfist, a Raspberry Pi Pico decoder, combines a log-probability beam search with dictionary and abbreviation bonuses and a single-edit autocorrect pass, but publishes no accuracy [claimed] ([Hamfist](https://101-things.readthedocs.io/en/latest/ham_fist.html)).

Its expected strengths follow from the parse-ambiguity calculation:
- Gap likelihoods kept soft let a lexicon resolve AN versus P, ET versus N, and run-on prosigns.
- A decision delay of at least one word mirrors human copying behind.

Its documented risks all come from priors: insertion of common tokens into noise, mismatched-language harm, and the human-like capture of familiar phrases. Mitigations are standard in speech recognition but untested for Morse:
- a confidence gate on acoustic evidence before fusion;
- slot-dependent LM weights near zero for callsign characters and numbers;
- an acoustic-only decode kept alongside the context decode;
- marking of characters the prior changed ([Jiang 2005](https://doi.org/10.1016/j.specom.2004.12.004); [Guo et al. 2017](https://doi.org/10.48550/arXiv.1706.04599)).

Per-stream "cache" context is grounded in the same signal and is probably the safest valuable context: the call heard earlier in the QSO, a running station's last serial, a contest roster ([Kuhn & De Mori 1990](https://doi.org/10.1109/34.56193)). Biasing toward known lists has speech precedents, but their failure modes for unlisted rare items were not checked ([Pundak et al. 2018](https://doi.org/10.1109/SLT.2018.8639034); [Williams et al. 2018](https://doi.org/10.21437/Interspeech.2018-2416)).

Option 5 follows from every timing source. Individual densities are unique and change with key type. Per-recording mean ratios span 2.78–6.63, and a single sample's letter and word spaces can be thoroughly intermixed ([Hickey 1976](https://archive.org/details/quasirealtimetra1094517918)). The assistive literature demonstrates per-user adaptation only on clean timing. A radio decoder must adapt per *station*, because QSO turns alternate senders on one frequency. It must also tolerate short transmissions: a word with one dot and one dash yields a per-word ratio standard deviation of about 0.6–1.4 from jitter alone [theoretical] ([calculations/10-tempo2026-per-recording-summary.out.txt](calculations/10-tempo2026-per-recording-summary.out.txt)). The WWII TINA fist-identification features (adjacent-element ratios per character, holds and pauses) suggest a per-operator parameterisation. Their accuracy was never published ([TINA history](https://jproc.ca/rrp/rfp_tina.html)).

### Neural and hybrid models

Neural acoustic models are the only family with recent real-signal numbers, and those numbers show both promise and a large real-data gap (Option 6). Their training data are almost entirely synthetic from generators with exact or assumed timing. ebook2cw and Morse Runner produce integer-unit timing, and newer "fist" generators cite no measurement basis ([Morse Runner source](https://github.com/w7sst/MorseRunner/blob/main/VCL/MorseKey.pas); [note 60](research_notes/60-data-sources-and-datasets.md)). Morse Runner's unit is 1.25 s/WPM rather than PARIS's 1.2 s/WPM, about 4% slower at a nominal speed, which matters if its audio is used as speed-labelled data.

Training on synthetic audio from a measured, instrument-specific generative model (note 11's classes) plus real off-air audio is plausible but untried. So is self-supervised pretraining on untranscribed audio: the MorseBase collector reports about 3,000 IQ-hours, unreleased ([cwatlas-collector](https://github.com/kk4cnm/cwatlas-collector)). No neural Morse study reports calibrated confidence. Only Fu et al. (1993) report a rejection rate.

The hybrid (Option 7) would use neural element posteriors for robustness to fading and QRM, and keep explicit, adaptable duration and lexicon models for interpretability and per-sender adaptation. A speech-toolkit DNN-HMM on synthetic Morse is the closest precedent ([Wang et al. 2018](https://doi.org/10.2991/mecae-18.2018.46)). morseformer's catastrophic internal-LM-estimation result warns against double-counting priors already learned inside a neural model.

### Templates, callsigns and repair

Option 8 exploits the strongest prior available: fully known messages on known schedules. These include ([note 50](research_notes/50-content-and-context-modelling.md); [note 30](research_notes/30-channel-and-equipment-impairments.md); [NCDXF](https://www.ncdxf.org/beacon/); [IARU R1 ARDF rules](https://www.iaru-r1.org/wp-content/uploads/2025/01/ARDF-Rules_B_2025.pdf); [47 CFR 97.119](https://www.law.cornell.edu/cfr/text/47/97.119); [ICAO Doc 8071](https://caa.gov.lv/lv/media/1029/download); [Klofas 2013](https://www.klofas.com/papers/Klofas_Comm_Survey_Presentation.pdf)):
- NCDXF beacons: 18 calls at 22 WPM in 10-second slots, with the slot a function of UTC and band.
- ARDF foxes: `MOE` to `MO5` at 8–15 WPM in fixed minutes.
- Aviation idents: 1020 Hz tones at about 7 WPM.
- Repeater IDs: 20 WPM or slower under US rules, usually MCW tones of 400–2000 Hz set below voice deviation and often overlapped by voice, CTCSS or squelch tails.
- CubeSat CW beacons: 13 of 68 CubeSat transmitters in 2009–2012 used CW.

Integrating the whole keyed waveform as a matched template should yield a large processing gain over character-by-character decisions. These notes do not quantify that gain, and no published Morse evaluation of template detection was found. The design must be able to say "absent" and report which template matched and how strongly, or it will hallucinate a beacon call during interference. Variable telemetry fields need an open, field-typed alphabet. One hobby decoder already uses the NCDXF schedule the other way round, to label 380+ off-air beacon clips automatically as a test set; whether the clips are released is not stated ([Sagnik-Barman Morse-CW-Decoder](https://github.com/Sagnik-Barman/Morse-CW-Decoder); [note 60](research_notes/60-data-sources-and-datasets.md)).

Option 9 is the RBN's demonstrated recipe made probabilistic. RBN spotting requires a keyword plus 2–4 repetitions of the call, depending on how common its pattern is, and cluster filters treat a call as valid after two spots ([RBN guidance](https://www.reversebeacon.net/pages/How+to+get+spotted+by+the+RBN+44); [RBN Update CQWW 2023](https://reversebeacon.net/pages/Update+-+CQWW+2023+51)). The hypothesis has four parts:
- a call-format transducer from the ITU rules, weighted by an activity prior from RBN token frequencies;
- explicit probability mass for unseen, portable and special-event calls;
- cross-transmission and multi-receiver repetition as the main disambiguator;
- n-best calls with posteriors instead of auto-completion.

Two failure classes are already documented:
- prefix busts from run-together words (`CWT N4ZR` skimmed as `TN4ZR`, about 2% of that station's spots);
- busts between two valid calls (`N3AD` and `N3AM`), which the RBN considers unlikely ever to be fully solvable.

A contester's critique adds that call-history prefill propagates errors and erases legitimately unusual data ([VE3VN 2020](https://ve3vn.blogspot.com/2020/01/call-history.html)). Cross-skimmer consensus confusion models exist in code without published results ([N2WQ rbn-spot-analytics](https://github.com/N2WQ/rbn-spot-analytics)).

Option 10 mirrors how operators leave gaps for lost signal and repair them from keywords afterwards ([Pierpont](https://qsl.net/w5sf/n0hff_morse_article/c17.htm)). The first pass emits characters with confidences and erasures; the second applies noisy-channel correction ([Kukich 1992](https://doi.org/10.1145/146370.146380); [Brill & Moore 2000](https://doi.org/10.3115/1075218.1075255)). A Morse error model should start from two sources:
- **Measured perceptual confusions** (Rothkopf 1957; 598 untrained listeners): single dot↔dash substitutions within a length (9/0, D/K, B/X), and dot insertions or deletions (B/6, H/5, V/4) ([Rothkopf 1957](https://doi.org/10.1037/h0041867); [calculations/20-rothkopf_morse_confusions.out.txt](calculations/20-rothkopf_morse_confusions.out.txt)).
- **Documented sending failures**: split characters (an X with a long internal space read as `DT`), run-together characters, clipped first elements, and error-signal runs that inflate counts of E ([Hinson 2022](https://www.g4ifb.com/FOC_Guide_to_Morse_Code_Proficiency.pdf); [note 10](research_notes/10-hand-sending-timing-measurements.md)).

Should this repository later implement a decoder, its development contract requires the operating signal chain to run as native C++ in-process: front end, tracking, decoding, context models and any learned inference. Python is limited to launching tests, collecting measurements and analysis ([AGENTS.md](../../../AGENTS.md); [development contract](../../../docs/development.md#native-processing-and-integration)). This constrains Options 6 and 7 most, because they would need native in-process inference. It does not favour any option on evidence.

## 6. A benchmark must separate callsigns, fields, text and noise

### Metrics and strata

One aggregate character error rate would hide exactly the trade-offs above. Bell already argued that the same 10% letter error is readable in plain English but not in high-information messages ([Bell 1977](https://hdl.handle.net/10945/26668)). The evaluation design below extends note 50's proposal. It is proposed, not validated.

| Metric | Definition | Why it stands alone |
|---|---|---|
| Callsign exact match and false-call rate | per transmitted call; false calls per hour on noise and on other traffic | most informative and least predictable content; priors most dangerous |
| Exchange-field accuracy by type | RST, zone, serial, name, QTH, section, member number, cut-number fields | field entropy ranges from about 2.6 to 12 bits, and context safety differs |
| Free-text CER and WER | after alignment, reported both with spaces and space-normalised | segmentation failures (run-on words, split prosigns) are distinct |
| False characters on noise-only, silence and QRN-only input | per second and per sample | hallucination: 1.50 → 0.17 per sample with gating in morseformer |
| Calibration and rejection | reliability diagrams and expected calibration error for per-character and per-call confidence; rejection rate reported with accuracy | a 6.5% rejection rate (Fu 1993) changes any comparison |
| Decision delay and real-time factor | latency to commitment; signals decoded per core | copy-behind trade-off; multi-signal operation |
| Context ablation | every metric with and without each context source, with acoustic-only output alongside | measures both gains and induced errors |

| Stratum | Levels | Basis |
|---|---|---|
| Sender instrument | keyboard/computer, paddle with keyer, bug, straight key, sideswiper; an assistive-like extreme as stress | [note 11](research_notes/11-keying-instruments-and-motor-timing.md) classes |
| Speed | 5–15, 15–25, 25–35 and 35–45+ WPM; Farnsworth spacing | RBN distributions; [note 30](research_notes/30-channel-and-equipment-impairments.md) taxonomy |
| SNR | stated bandwidth (2500 Hz recommended) and stated key-down or average power; steps from +10 to −20 dB | [calculations/40-morse_decoding_theory.out.txt](calculations/40-morse_decoding_theory.out.txt) |
| Channel scenario | HF moderate, hard and worst factors (fading, Doppler, echoes, impulsive noise, QRM, transmitter and receiver artefacts) run singly and then combined with seeded processes; FM repeater ID; EME, meteor, aurora, LEO | [note 30](research_notes/30-channel-and-equipment-impairments.md) section 9; fading anchored on [ITU-R F.1487](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf) and [Watterson et al. 1970](https://doi.org/10.1109/tcom.1970.1090438) |
| Content type | procedural, contest exchange, ragchew, random groups, telemetry, fixed templates | [note 50](research_notes/50-content-and-context-modelling.md) |
| Rare and confusable calls | absent from SCP; one Morse element from very active calls; portable and special-event forms; leading T/E merges | [calculations/50-callsign-and-exchange-entropy.out.txt](calculations/50-callsign-and-exchange-entropy.out.txt) |
| Language and code set | non-English text, accented characters, Wabun (`DO`…`SN`), cut numbers | [note 50](research_notes/50-content-and-context-modelling.md) |
| Human baseline | skilled operators scored on the same material and metric | [note 20](research_notes/20-human-reception-and-cognition.md) |

**Sample size is a sender problem more than a character problem.** For independent characters, the 95% binomial half-width at 5% error is 1.96·√(0.05·0.95/n). A ±1-point resolution therefore needs about 1,800 characters per cell, and ±2 points about 460 [derived]. Bell's 200-letter cells gave ±4–6 points at 90% confidence. Characters from one sender are correlated, however, and per-recording mean ratios differ widely between senders. The number of distinct senders per instrument class, not characters, will bound most conclusions. The sender count needed for stable per-instrument distributions is unknown ([note 60](research_notes/60-data-sources-and-datasets.md), gaps).

### Data collection plan

Note 60 orders six feasible designs by cost ([note 60](research_notes/60-data-sources-and-datasets.md)):
1. **Opt-in logging on an internet relay.** A server-side append of the existing Vail message or volunteered PyKOB `.pkrec` files gives exact, polite, millisecond timing at almost no cost. It needs sender-type labels, because much relay traffic is machine-generated.
2. **Target-text sending sessions.** Operators send fixed CC0 texts (calls, exchanges, plain language) on several instruments through trainer-style tools. This yields aligned ground truth for elements, letter gaps and word gaps per instrument.
3. **Keyer and firmware logging.** Logging paddle contacts and keyer output separately separates human paddle timing from keyer quantisation.
4. **Contest-aligned off-air capture.** Wideband I/Q from Skimmer-Server nodes during major contests, joined with public logs and RBN spots for callsign-level weak labels, as SEQP 2017 demonstrates.
5. **Machine-sent signals through real channels.** Systematic KiwiSDR or WebSDR capture of NCDXF beacons, satellite beacons and W1AW separates channel effects from fist effects. W1AW text needs ARRL permission.
6. **Double-blind human transcription of a stratified off-air hand-sent subset.** Straight-key and bug traffic from existing I/Q. This is the expensive step nobody has done at scale.

This report adds four requirements that follow from Sections 3–5:
- **Record key contacts and off-air audio of the same sending** wherever possible, so that detector-induced duration bias can be separated from the fist. TEMPO's paddle/keyer floor of 0.04–0.12 dot units of measured jitter shows how large that bias can be.
- **Annotate slots** (callsign, RST, serial, name, QTH, rig, WX, free text) so that per-slot predictability and context gains can be measured.
- **Include non-English traffic and rare calls deliberately.**
- **Collect under opt-in consent with pseudonymous operator IDs and callsign-free releases where possible.** Callsigns resolve to licensees, and fist timing linked to a call is personal data in practice. National secrecy-of-communications law was not researched.

## 7. Conflicts that remain and limits of this research pass

### Reconciled and unreconciled numbers

| Item | Values in the notes | Reason | Resolution |
|---|---|---|---|
| Everyday RBN CW speed | note 30: per-spot median 25 WPM (2023-11-22); note 60: 24 WPM (2026-01-20, beacons included); note 70: 23 per-spot and 22 per-callsign (2026-11-17, beacons excluded); Mir 2026: 25 per-spot and 24 per-callsign over five weeks without major contests | different days, unit (spot or callsign), beacon inclusion and skimmer sets | consistent at 22–25 WPM depending on definition; all are skimmer estimates biased to clean, repeated, keyer-sent CQs |
| Contest RBN speed | note 30: per-spot median 31 (2023 CQ WW); note 70: 30 per-spot and per-callsign (2026 CQ WW); N6TV means 29.4–30.8 (2013–2018) | median versus mean; year | consistent at about 30 WPM |
| Decoder SNRs | 2 kHz, 2.5 kHz, 3 kHz, 100 Hz, 250 Hz, 500 Hz or undefined | source conventions | normalised in Section 1 where defined; a 2.7–3.6 dB power-basis ambiguity remains |
| Bell 1975 reference bandwidth | 2 kHz in the thesis text, 3 kHz in the repository abstract | metadata error | thesis text used |
| Bell 1975 human error at −13 dB/2 kHz | 6% and 5% in note 40's findings; "5–8%" in its inference | rounding in the inference | 5–6% used |
| Hagger's manual-Morse result | 70% (abstract) versus 79–89% typical per tape, 28–61% for poor tapes | different aggregation | unresolved; both reported |
| MAUDE performance | 90–95% of 184 operators readable (Gold) versus 12–20% letter error in Howe's simulated re-implementation | readability criterion on real traffic versus letter error on simulated files | not comparable |
| Gao et al. real data | 447 ten-second segments (note 40, full text) versus "about 400 recordings" (note 60, search summary) | source quality | 447 used |
| Bell's human and Kalman figures versus theory | about −14 to −15 dB in 2500 Hz at 25 WPM, near or below the ideal per-dot detection limit | unstated power basis; whole-character integration | unresolved; flagged in Section 1 |
| Cut number for 7 | G (LICW table) versus B ("keep one dash") | variant conventions | accept both only in numeric slots |
| TEMPO ratio distribution | fitted LogNormal median 3.41 versus empirical 3.03 | fit quality | empirical values used |
| morseformer ham-only LM effect | "−9% CER" label but described as harmful | sign convention unclear | treated as harmful on real prose, null on synthetic |
| SCP selection rule | ≥6 logs in two years versus past 24 months of logs | inconsistent descriptions | unresolved |
| RBN accuracy | "about 99%" (no method) versus 0.85–1.88% probable busts per skimmer in 2011 | different units and methods | both are callsign-extraction figures, not CER |
| Human CW copy thresholds | −3 to −19 dB in 2500 Hz across sources | criterion, speed, bandwidth | not a single number; context and speed dominate |
| Which spaces are longer | Gold: after dots; TSC: after-dot spaces less variable; Hagger citing King: between dashes for bugs | instrument and sample differences | unresolved; model per instrument |

### What was not searched versus not found

The session's shared web-search budget ran out during the research, and several topics were **never searched**:
- patents (one US patent title seen only);
- the internals of MRP40, CwGet and MultiPSK;
- HAL, Info-Tech, Kantronics and later AEA products;
- decoders built into Icom, Yaesu, Kenwood and Elecraft transceivers, and *QST* decoder reviews;
- further RBN accuracy analyses;
- particle-filter- and IMM-specific searches;
- ISED (Canada), ACMA (Australia) and current Ofcom repeater-identification rules;
- current military Morse use;
- PSKReporter and eQSL mode statistics.

Several items were **identified but not accessed**:
- DTIC reports that returned HTTP 403: Guenther 1973 (AD0786492), ADA051001, ADA030083;
- full texts of Gold 1959, Blair 1959 and McElwain & Evens 1962;
- the 1976 TSC report and Howe 1976;
- IEEE full texts of DeepMorse and MorseNet;
- CNKI-indexed Chinese papers;
- Titchener's 2024 *QEX* article on self-synchronising decoding.

These items were **searched for and not found** (absence is not proven where only one targeted search was run, as for particle filters):
- a public real hand-sent benchmark;
- a modern controlled human-versus-machine comparison;
- any particle-filter Morse decoder;
- a peer-reviewed transformer or Whisper-style Morse decoder with metrics;
- CW Skimmer algorithm or validation documentation;
- any corpus or frequency study of real CW QSO text;
- a curated on/off timing archive;
- a census of CW versus voice repeater IDs;
- any measurement of the hand-keyed share of traffic;
- user surveys of decoder effectiveness;
- the outcome of a second Morse Learning Machine.

This report ran no experiment. Its only new check was the manifest comparison of cw-morse1 and TEMPO on 2026-12-17; the fetched files were temporary and not retained. Hobby-project figures are self-reported and unreviewed.

## Conclusion

The evidence moves the question from "can context help?" to **"which context is grounded in the same signal?"** Repetition within a QSO, per-station state, turn grammar, contest rules and known schedules are all observed or mandated properties of the transmission. They point toward an architecture whose priors are mostly *about this stream*, with generic language models confined to free text behind acoustic confidence gates. Typical-content priors are safest exactly where errors matter least (procedural tokens) and most dangerous where they matter most (callsigns and numbers, where 40% of active calls have a one-element neighbour). The hand-sent problem also behaves like speech recognition with a speaker-specific, slowly varying time warp. Bell saw this in 1977, but his model was never combined with modern lexicons, adaptation or neural front ends, and never tested on real data. A joint model is therefore the obvious hypothesis, not a demonstrated answer.

The practical bottleneck is measurement, not algorithms. Without a stratified hand-sent benchmark with slot-annotated ground truth, separated metrics, noise-only trials and a human baseline, no proposed decoder can show that it beats fldigi, CW Skimmer or a skilled operator on sloppy Morse. The cheapest decisive step is not new DSP. It is consented key-event logging through relay formats that already exist, paired with simultaneous off-air capture and the deduplicated public sources above (SEQP, cw-morse1, RBN, contest logs). Any implementation judged against that benchmark should be expected to be superseded: the literature is thin enough that better designs probably exist.

## References

**Peer-reviewed journals and conferences**
- Allauzen, C., Riley, M., Schalkwyk, J., Skut, W., & Mohri, M. (2007). OpenFst: A general and efficient weighted finite-state transducer library. *Implementation and Application of Automata (CIAA)*, LNCS, pp. 11–23. Springer. https://doi.org/10.1007/978-3-540-76336-9_3
- Brill, E., & Moore, R. C. (2000). An improved error model for noisy channel spelling correction. *Proc. 38th Annual Meeting of the ACL*, pp. 286–293. https://doi.org/10.3115/1075218.1075255
- Bryan, W. L., & Harter, N. (1897). Studies in the physiology and psychology of the telegraphic language. *Psychological Review* 4(1):27–53. https://doi.org/10.1037/h0073806
- Bryan, W. L., & Harter, N. (1899). Studies on the telegraphic language: The acquisition of a hierarchy of habits. *Psychological Review* 6(4):345–375. https://doi.org/10.1037/h0073117
- Frissell, N. A., et al. (2018). Modeling amateur radio soundings of the ionospheric response to the 2017 Great American Eclipse. *Geophysical Research Letters* 45(10):4665–4674. https://doi.org/10.1029/2018gl077324
- Fu, H.-C., Lin, Y.-T., & Pao, H.-T. (1993). Neural nets for radio Morse code recognizing. *Proc. SPIE* 1965:334–345. https://doi.org/10.1117/12.152533
- Gibbon, D. (1981). Idiomaticity and functional variation: A case study of international amateur radio talk. *Language in Society* 10(1):21–42. https://doi.org/10.1017/S004740450000840X
- Gold, B. (1959). Machine recognition of hand-sent Morse code. *IRE Transactions on Information Theory* 5(1):17–24. https://doi.org/10.1109/tit.1959.1057478 (abstract index: https://search.isc.ac/Inventory/49/944659.htm)
- Graves, A., Fernández, S., Gomez, F., & Schmidhuber, J. (2006). Connectionist temporal classification. *Proc. 23rd ICML*, pp. 369–376. https://doi.org/10.1145/1143844.1143891
- Hindman, L. S., & Cantley, K. D. (2026). TEMPO: a stochastic benchmarking protocol for evaluating temporal robustness in spiking neural networks. *Neuromorphic Computing and Engineering* 6(3):034002. https://doi.org/10.1088/2634-4386/ae84f7 (code and derived data: https://github.com/tessercode/tempo)
- Hsieh, M.-C., Luo, C.-H., & Mao, C.-W. (2000). Unstable Morse code recognition with adaptive variable-ratio threshold prediction for physically disabled persons. *IEEE Transactions on Rehabilitation Engineering* 8(3):405–413. https://doi.org/10.1109/86.867882
- Jiang, H. (2005). Confidence measures for speech recognition: A survey. *Speech Communication* 45(4):455–470. https://doi.org/10.1016/j.specom.2004.12.004
- Koenecke, A., Choi, A. S. G., Mei, K. X., Schellmann, H., & Sloane, M. (2024). Careless Whisper: Speech-to-text hallucination harms. *ACM FAccT 2024*, pp. 1672–1681. https://doi.org/10.1145/3630106.3658996
- Kuhn, R., & De Mori, R. (1990). A cache-based natural language model for speech recognition. *IEEE TPAMI* 12(6):570–583. https://doi.org/10.1109/34.56193
- Kukich, K. (1992). Techniques for automatically correcting words in text. *ACM Computing Surveys* 24(4):377–439. https://doi.org/10.1145/146370.146380
- Li, W., Wang, K., & You, L. (2020). MorseNet [unified detection and recognition of Morse signals in spectrograms]. *IEEE Access* 8:161005–161017. https://doi.org/10.1109/access.2020.3020860
- Luo, C.-H., & Fuh, D.-T. (2001). Unstable Morse code recognition system with back propagation neural network for person with disabilities. *Journal of Medical Engineering & Technology* 25(3):118–123. https://doi.org/10.1080/03091900110052441
- Mangu, L., Brill, E., & Stolcke, A. (2000). Finding consensus in speech recognition: word error minimization and other applications of confusion networks. *Computer Speech & Language* 14(4):373–400. https://doi.org/10.1006/csla.2000.0152
- Marcum, J. (1960). A statistical theory of target detection by pulsed radar. *IRE Transactions on Information Theory* 6(2):59–267. https://doi.org/10.1109/TIT.1960.1057560 (theory behind [calculations/30-ook-detection-limits-output.txt](calculations/30-ook-detection-limits-output.txt))
- McElwain, C. K., & Evens, M. B. (1962). The degarbler—a program for correcting machine-read Morse code. *Information and Control* 5(4):368–384. https://doi.org/10.1016/s0019-9958(62)90657-5
- Mohri, M., Pereira, F., & Riley, M. (2002). Weighted finite-state transducers in speech recognition. *Computer Speech & Language* 16(1):69–88. https://doi.org/10.1006/csla.2001.0184
- Montnémery, P., Almqvist, B., & Harris, S. (1995). Performance of electronic Morse decoders in decoding telegraphy masked by noise. *Scandinavian Audiology* 24(1):57–62. https://doi.org/10.3109/01050399509042211
- Pundak, G., Sainath, T. N., Prabhavalkar, R., Kannan, A., & Zhao, D. (2018). Deep context: End-to-end contextual speech recognition. *IEEE SLT 2018*, pp. 418–425. https://doi.org/10.1109/SLT.2018.8639034
- Rothkopf, E. Z. (1957). A measure of stimulus similarity and errors in some paired-associate learning tasks. *Journal of Experimental Psychology* 53(2):94–101. https://doi.org/10.1037/h0041867
- Shannon, C. E. (1948). A mathematical theory of communication. *Bell System Technical Journal* 27(3):379–423 and 27(4):623–656. https://doi.org/10.1002/j.1538-7305.1948.tb01338.x
- Shannon, C. E. (1951). Prediction and entropy of printed English. *Bell System Technical Journal* 30(1):50–64. https://doi.org/10.1002/j.1538-7305.1951.tb01366.x
- Shih, C.-H., & Luo, C.-H. (1997). [LMS and character-matching recognition of unstable Morse typing; title not recorded in the notes]. *International Journal of Medical Informatics* 44(3):193–202. https://doi.org/10.1016/s1386-5056(97)00020-8
- Swerling, P. (1960). Probability of detection for fluctuating targets. *IRE Transactions on Information Theory* 6(2):269–308. https://doi.org/10.1109/TIT.1960.1057561
- Walters, B., et al. (2025). NeuroMorse: a temporally structured dataset for neuromorphic computing. *Neuromorphic Computing and Engineering* 5(2):027001. https://doi.org/10.1088/2634-4386/add36c (data: https://doi.org/10.5281/zenodo.12702379)
- Wang, X., Zhao, Q., Ma, C., & Xiong, J. (2018). Automatic Morse code recognition under low SNR. *Proc. MECAE 2018*, Atlantis Press. https://doi.org/10.2991/mecae-18.2018.46
- Watterson, C. C., Juroshek, J. R., & Bensema, W. D. (1970). Experimental confirmation of an HF channel model. *IEEE Transactions on Communication Technology* 18(6):792–803. https://doi.org/10.1109/tcom.1970.1090438
- Wei, Z., Li, Z., & Han, S. (2023). YFDM: YOLO for detecting Morse code. *Scientific Reports* 13:20614. https://doi.org/10.1038/s41598-023-48030-7
- Wessel, F., Schlüter, R., Macherey, K., & Ney, H. (2001). Confidence measures for large vocabulary continuous speech recognition. *IEEE Transactions on Speech and Audio Processing* 9(3):288–298. https://doi.org/10.1109/89.906002
- Williams, I., Kannan, A., Aleksic, P., Rybach, D., & Sainath, T. (2018). Contextual speech recognition in end-to-end neural network systems using beam search. *Interspeech 2018*, pp. 2227–2231. https://doi.org/10.21437/Interspeech.2018-2416
- Yuan, Y., Sun, Z., Wei, Z., & Jia, K. (2019). DeepMorse [blind detection of Morse signals in wideband spectrum]. *IEEE Access* 7:80577–80587. https://doi.org/10.1109/access.2019.2923084

**Theses and technical reports**
- Althoff, W. E. (1973). *An automatic radiotelegraph translator and transcriber for manually sent morse*. MS thesis, Naval Postgraduate School. https://calhoun.nps.edu/entities/publication/7329edfb-2e86-40e8-b033-182b5ec68f7b
- Bell, E. L. (1975). *Processing of the manual morse signal using optimal linear filtering, smoothing and decoding*. Engineer's thesis, Naval Postgraduate School. https://hdl.handle.net/10945/21000
- Bell, E. L. (1977). *Optimal Bayesian estimation of the state of a probabilistically mapped memory-conditional Markov process with application to manual Morse decoding*. PhD dissertation, Naval Postgraduate School (DTIC ADA046503). https://hdl.handle.net/10945/26668; scan https://archive.org/details/optimalbayesiane00bell
- Hagger, C. E. (1979). *Some algorithms for the decoding of morse code*. MPhil thesis, University of Surrey. https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346
- Hickey, W. A. III (1976). *Quasi-real time translation of morse-coded signals using digital delay processing*. MS thesis, Naval Postgraduate School. https://calhoun.nps.edu/entities/publication/00bb69ba-5b2b-4f2e-afe9-ecde5a17c230; scan https://archive.org/details/quasirealtimetra1094517918
- Meisel, A., et al. (1976). *Morse Laboratory Data Analysis Report*. Technology Services Corporation (cited via Bell 1977; not accessed).

**Preprints**
- Gao, Z.-B., Zhang, Y., Su, S., & Liu, J. (2022). Detection and recognition based on machine learning and deep learning for Morse signal in wide-band wireless spectrum. Research Square preprint. https://doi.org/10.21203/rs.3.rs-1988996/v1
- Guo, C., Pleiss, G., Sun, Y., & Weinberger, K. Q. (2017). On calibration of modern neural networks. arXiv:1706.04599. https://doi.org/10.48550/arXiv.1706.04599

**Standards and regulations**
- ITU-R (2009). Recommendation M.1677-1, *International Morse code*. https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf
- ITU-R (2000). Recommendation F.1487-0, *Testing of HF modems with bandwidths of up to about 12 kHz using ionospheric channel simulators* (cited via note 30; not re-read). https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf
- ITU-R (2019). Recommendation SM.1138-3, *Determination of necessary bandwidths*. https://www.itu.int/dms_pubrec/itu-r/rec/sm/R-REC-SM.1138-3-201910-I!!PDF-E.pdf
- US Code of Federal Regulations, 47 CFR § 97.119, Station identification. https://www.law.cornell.edu/cfr/text/47/97.119
- IARU Region 1 (2025). *Rules for Championships in ARDF, Part B*. https://www.iaru-r1.org/wp-content/uploads/2025/01/ARDF-Rules_B_2025.pdf
- ICAO (2000). Doc 8071, *Manual on Testing of Radio Navigation Aids*, Vol. I, 4th ed. Copy: https://caa.gov.lv/lv/media/1029/download
- Contest rules: CQ WW DX Contest, https://cqww.com/rules.htm; CQ WPX Contest, https://www.cqwpx.com/rules.htm; ARRL Sweepstakes, https://www.arrl.org/sweepstakes; CWops tests, https://cwops.org/cwops-tests/

**Datasets and statistics**
- parsimo2010 (2026). *cw-morse1* dataset card, licence and recordings manifest. https://huggingface.co/datasets/parsimo2010/cw-morse1 ; https://huggingface.co/datasets/parsimo2010/cw-morse1/blob/main/LICENSE.md
- HamSCI / KC2LRC (2017). 20 m wideband I/Q recording, Zenodo. https://doi.org/10.5281/zenodo.858422
- Frissell, N. (2018). *HamSCI 2017 Solar Eclipse QSO Party (SEQP) Data*, Zenodo. https://doi.org/10.5281/zenodo.2483022
- Reverse Beacon Network. Raw daily spot archives. https://www.reversebeacon.net/raw_data/
- Mir, A. (2026). *Morse Code Sending Speeds from Reverse Beacon Network Spots: Aggregate Statistics for Five Sampled Weeks, 2025 to 2026*, Zenodo v1.0. https://doi.org/10.5281/zenodo.24540914
- Club Log. `modes.csv`. https://clublog.org/modes.csv ; Wells, M. (G7VJR) (2021). Club Log activity report – 2021 update. https://g7vjr.org/2021/03/club-log-activity-report-2021-update/
- POTACAT. POTA statistics 2026. https://potacat.com/pota-statistics/
- CQ WW public logs. https://cqww.com/publiclogs/ ; K5ZD (2014). CQ WW CW 2013 log checking reports. https://cqww.com/blog/cq-ww-cw-2013-log-checking-reports/
- Super Check Partial. `MASTER.SCP`, release 2026.12.11. https://www.supercheckpartial.com/
- SatNOGS Network API, CW observations. https://network.satnogs.org/api/observations/?format=json&transmitter_mode=CW&status=good
- ARRL. Code practice files. https://www.arrl.org/code-practice-files
- NCDXF/IARU International Beacon Project. https://www.ncdxf.org/beacon/

**Software and documentation**
- fldigi CW decoder source (w1hkj GitHub mirror, v4.1.23). https://github.com/w1hkj/fldigi/blob/master/src/cw_rtty/cw.cxx
- Gerganov, G. ggmorse. https://github.com/ggerganov/ggmorse
- Afreet Software (VE3NEA). CW Skimmer. https://www.dxatlas.com/CwSkimmer/
- e04. DeepCW (web-deep-cw-decoder). https://github.com/e04/web-deep-cw-decoder
- n9bc. DeepFist. https://github.com/n9bc/DeepFist
- Sagnik-Barman. Morse-CW-Decoder (README; created 2026-10, no licence file). https://github.com/Sagnik-Barman/Morse-CW-Decoder
- Dawson, J. Hamfist (Raspberry Pi Pico CW decoder), *101 Things*. https://101-things.readthedocs.io/en/latest/ham_fist.html
- sderhy. morseformer README and CHANGELOG (v0.6.4, 2026). https://github.com/sderhy/morseformer ; https://github.com/sderhy/morseformer/blob/main/CHANGELOG.md
- N2WQ. rbn-spot-analytics. https://github.com/N2WQ/rbn-spot-analytics
- w7sst. Morse Runner Community Edition, `MorseKey.pas`. https://github.com/w7sst/MorseRunner/blob/main/VCL/MorseKey.pas
- kk4cnm. cwatlas-collector (MorseBase). https://github.com/kk4cnm/cwatlas-collector
- Morse-Code-over-IP. CWCom protocol README. https://github.com/Morse-Code-over-IP/protocol-cwcom ; MOPP protocol README. https://github.com/Morse-Code-over-IP/protocol-mopp
- MorseKOB. PyKOB `recorder.py`. https://github.com/MorseKOB/PyKOB/blob/master/src.py/pykob/recorder.py ; MorseKOB server page. https://sites.google.com/site/morsekob/server
- Vail-CW. Repeater protocol. https://github.com/Vail-CW/vail_repeater_depricated/blob/HEAD/docs/protocol.md ; Vail Web Repeater. https://github.com/Vail-CW/vail_web_repeater
- Repeater controller manuals: RC-100, https://www.repeater-builder.com/mcc/pdfs/rc-100-man-v3_7.pdf ; NHRC-2, https://www.repeater-builder.com/nhrc/manuals/obsolete/nhrc-2-manual-reva.pdf (search-result summaries)

**Trade magazines, organizational and hobbyist sources**
- *Ham Radio Today*, April 1983, p. 60 (AEA MBA-RC review). https://worldradiohistory.com/UK/Ham-Radio-Today/80s/HRT-1983-04-Page-0060.pdf
- Franke, S. J., Somerville, B., & Taylor, J. H. (2020). The FT4 and FT8 communication protocols. *QEX*, July/August 2020, pp. 7–17. https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf
- Martinez, P. (G3PLX). PSK31: A new radio-teletype mode with a traditional philosophy (RadCom, 1998–99). https://det.bi.ehu.es/jtpjatae/pdf/p31g3plx.pdf
- Siwiak, K., & Pontius, B. (2013, corrected 2014). How much "punch" can you get from different modes? *QST*, December 2013. https://www.k0nr.com/wordpress/wp-content/uploads/2025/03/Mode-sensitivity-2013-Dec-QST-Siwiak-Pontius-1.pdf
- N6TV (2012). Using the Reverse Beacon Network, Dayton Hamvention. https://www.kkn.net/~n6tv/N6TV_Dayton_2012_Using_the_RBN.pdf
- N4ZR. How to get spotted by the RBN. https://www.reversebeacon.net/pages/How+to+get+spotted+by+the+RBN+44
- Reverse Beacon Network. Update – CQWW 2023. https://reversebeacon.net/pages/Update+-+CQWW+2023+51
- Niininen, M. (AG1LE). Morse decoder SNR vs CER testing (Jan 2013), https://ag1le.blogspot.com/2013/01/morse-decoder-snr-vs-cer-testing.html ; New Morse decoder part 3 (Dec 2013), https://ag1le.blogspot.com/2013/12/new-morse-decoder-part-3.html ; Morse Learning Machine results (Jan 2015), https://ag1le.blogspot.com/2015/01
- Schwartz, R. (VE3VN) (2020). Call history. https://ve3vn.blogspot.com/2020/01/call-history.html
- Witherspoon, T. (K4SWL) (2023). CW activating 101: Managing partial calls. https://onallbands.com/?p=6276
- CWops. CW Academy Beginner curriculum. https://cwops.org/wp-content/uploads/2025/02/Beginner-curriculum.htm
- Hinson, D. (2022). *FOC Guide to Morse Code Proficiency*. https://www.g4ifb.com/FOC_Guide_to_Morse_Code_Proficiency.pdf
- Pierpont, W. G. (N0HFF). *The Art & Skill of Radio-Telegraphy*, ch. 17. https://qsl.net/w5sf/n0hff_morse_article/c17.htm
- Proc, J. Allied analysis of electronic transmissions in WWII (RFP and TINA). https://jproc.ca/rrp/rfp_tina.html
- 5B4AZ (2002). lhpsdr Morse decoder user manual. https://www.qsl.net/5/5b4az/pkg/hpsdr/lhpsdr/doc/morse/morse.html
- Klofas, B. (2013). Survey of CubeSat communication systems: 2009–2012. https://www.klofas.com/papers/Klofas_Comm_Survey_Presentation.pdf

**Repository research material**
- Research notes: [10](research_notes/10-hand-sending-timing-measurements.md), [11](research_notes/11-keying-instruments-and-motor-timing.md), [20](research_notes/20-human-reception-and-cognition.md), [30](research_notes/30-channel-and-equipment-impairments.md), [40](research_notes/40-machine-decoding-literature.md), [50](research_notes/50-content-and-context-modelling.md), [60](research_notes/60-data-sources-and-datasets.md), [70](research_notes/70-usage-prevalence-and-premises.md); companion report [00-phenomenon-and-literature-synthesis.md](00-phenomenon-and-literature-synthesis.md).
- Calculations cited: [10-tempo2026-per-recording-summary.out.txt](calculations/10-tempo2026-per-recording-summary.out.txt), [20-rothkopf_morse_confusions.out.txt](calculations/20-rothkopf_morse_confusions.out.txt), [30-ook-detection-limits-output.txt](calculations/30-ook-detection-limits-output.txt), [30-rbn-occupancy-output.txt](calculations/30-rbn-occupancy-output.txt), [40-morse_decoding_theory.out.txt](calculations/40-morse_decoding_theory.out.txt), [50-callsign-and-exchange-entropy.out.txt](calculations/50-callsign-and-exchange-entropy.out.txt), [60-rbn_day_summary_20260120.out](calculations/60-rbn_day_summary_20260120.out), [60-rbn_speed_aggregate_shares.out](calculations/60-rbn_speed_aggregate_shares.out), [60-seqp_log_summary.out](calculations/60-seqp_log_summary.out), [70-clublog_mode_shares.out.txt](calculations/70-clublog_mode_shares.out.txt), [70-mode_efficiency.out.txt](calculations/70-mode_efficiency.out.txt), [70-rbn_day_speed_distribution.out.txt](calculations/70-rbn_day_speed_distribution.out.txt).
