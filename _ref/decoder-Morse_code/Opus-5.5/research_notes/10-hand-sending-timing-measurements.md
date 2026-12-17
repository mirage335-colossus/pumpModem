# Measured timing structure and variability of human-sent (hand-keyed) International Morse ("fist")

Research strand 10, compiled 2026-12-17. Durable research notes: retain, correct and cross-reference; do not prune.

How to read these notes:

- Every number carries a label. **[measured]** means someone timed real sending. **[derived]** means arithmetic on published measured values; my derivations are in `../calculations/10-*.py` and their `.out.txt` files. **[modelled]** means a parameter someone chose for a model or simulation. **[theoretical]** means my own calculation from stated assumptions. **[anecdotal]** means operator lore or one illustrative example. **[definitional]** means a standard or rule.
- `Tu` is the dot unit. At PARIS speed, Tu (ms) = 1200 / wpm. `r` is the dash:dot duration ratio.
- Source classes are listed in the last section: peer-reviewed journal or conference, thesis, technical report, standard or rule, trade magazine, hobbyist book or web, software or data, and declassified agency article.
- Other strands cover keying mechanics and motor science (11), reception (20), channel (30), decoder algorithms (40), language (50), datasets (60) and usage (70). They appear here only where they show something about timing.

## Q1. Has hand-sent timing been "extremely thoroughly studied"? What is the nominal reference, and what measurements exist?

### Takeaway

No. Timing in hand-sent Morse has been measured only in scattered, small and mostly inaccessible studies. The work clusters in two periods. One is WWII to the 1950s: US OSRD and Army psychology work, and British, Canadian and US "TINA" fist analysis that remains largely classified or undigitised. The other is 1958–1981, in US and UK intercept-oriented machine-transcription research. That research produced the only systematic statistical description I found: a 1976 Technology Services Corporation analysis of 55 hand-keyed samples, which is known only through Bell (1977). I found no public study that reports, for a defined population of operators, the joint distribution of dot, dash and three space classes, their correlations within a word, and their drift through a transmission. The largest accessible modern measurement is an off-air corpus of 44 recordings published in 2026 as a side experiment in a neuromorphic benchmark paper. It reports per-word dash:dot ratios, word-level speed factors and per-recording jitter. Between-operator dispersion of the ratio is large, but most of the measured word-to-word variance lies within a transmission.

### Cited Findings

- **Nominal reference [definitional].** ITU-R M.1677-1 (10/2009), §2, sets a dash equal to three dots. The space between signals of one letter is one dot, between letters three dots, and between words seven dots. Its error signal is eight dots. — [ITU-R M.1677-1](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf)
- **Speed definitions [definitional].** NPS decoder research defined local speed in wpm as 1.2 divided by the element duration in seconds, averaged over 10–20 mark-space pairs, for example a 60 ms dash being "60 wpm" instantaneously. It treated the "element duration" itself as a random variable. — [Bell 1977, pp. 15–16, 93–94](https://archive.org/details/optimalbayesiane00bell)
- **The only systematic multi-operator statistical analysis I found is not public.** It is A. Meisel et al., "Morse Laboratory Data Analysis Report", Technology Services Corporation (TSC), May 1976, cited by Bell as reference [13]. Bell reports several of its findings, all **[measured, secondary]**:
  - After speed normalisation, each symbol's duration density averaged over several operators approaches a Gaussian.
  - Individual operators' densities are far from Gaussian, and no single normalising technique allowed parametric estimation of them.
  - With optimum separation thresholds, the average dot/dash and element/character-space symbol error over 55 hand-keyed samples was 1.35%.
  - Hand-sent speed differed by about 2.5 wpm on average between segments of 10 mark-space pairs, and differences of 8–10 wpm were not uncommon.
  - Element-space variability was lower when the preceding symbol was a dot.
  - Key type changes the statistics for the same operator.
  — [Bell 1977, pp. 90–93, 97, 101–102](https://archive.org/details/optimalbayesiane00bell)
- **Earlier, symbol duration densities had been assumed truncated-Gaussian or uniform** for lack of sufficient empirical data [modelled]. — [Bell 1977, p. 93](https://archive.org/details/optimalbayesiane00bell)
- **Largest accessible modern measurement [measured].** Hindman & Cantley (2026) analysed 44 off-air HF amateur recordings, about 1,154 valid segments in the main group. The main group of 36 recordings ran at 10.6–57.5 wpm and covered paddle, electronic keyer, bug, sideswiper, cootie and vertical key; a separate group of 8 high-speed net recordings ran at 28.2–36.5 wpm. They report 27,323 word-level dash:dot measurements. Pooled main-group r had mean 3.61, median 3.03, SD 1.82 and p5–p95 of [2.58, 5.97]. Per-recording mean r ranged 2.78–6.63. — [Hindman & Cantley 2026, §4.5, Table 1, Table 8](https://doi.org/10.1088/2634-4386/ae84f7)
- **Summary of the main quantitative values found.** All values are as reported. Q2–Q5 give the conditions in detail.

| Quantity | Value | Conditions | Label | Source |
|---|---|---|---|---|
| Speed change between successive 10-pair segments | ~2.5 wpm average; 8–10 wpm "not uncommon" | TSC lab data, hand-sent; n not stated in Bell | measured (secondary) | [Bell 1977](https://archive.org/details/optimalbayesiane00bell) |
| Dot/dash and element/character space error at optimum threshold | 1.35% average | 55 hand-keyed samples, speed-conditioned | measured (secondary) | [Bell 1977](https://archive.org/details/optimalbayesiane00bell) |
| Per-word dash:dot r, pooled | mean 3.61, median 3.03, SD 1.82, p5–p95 2.58–5.97 | 36 off-air amateur recordings, 10.6–57.5 wpm, mixed keys | measured | [Hindman & Cantley 2026](https://doi.org/10.1088/2634-4386/ae84f7) |
| Per-recording mean r | 2.78–6.63 (high-speed net: 3.17–3.45) | as above | measured | [TEMPO data](https://github.com/tessercode/tempo) |
| Per-element jitter σ_elem | mean 0.209, median 0.191, p5–p95 0.050–0.430, max 0.477 Tu | per-recording SD of within-word residuals | measured | [Hindman & Cantley 2026](https://doi.org/10.1088/2634-4386/ae84f7) |
| Paddle/keyer floor of the same method | σ_elem 0.038–0.118 Tu; within-recording r SD 0.16–0.89 | 8 QRQ paddle/keyer recordings | measured; floor interpretation is my inference | [TEMPO data](https://github.com/tessercode/tempo) |
| Manual dash:dot ratio of class means | 1.74–4.67 (median 3.34) | 8 HF intercept tapes, about 400 characters each, after detector | derived from measured means | [Hagger 1979, Table 5.3](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346) |
| Manual dot / element-space ratio | 0.29–1.59 | same | derived | same |
| Hand-key single sample | dash ≈3.6, intra-character space ≈1.1, letter space ≈3.8, word space ≈5.6 units | one test message, normalised to dot | measured (n=1) | [Hickey 1976](https://archive.org/details/quasirealtimetra1094517918) |
| Bug single sample | dash ≈3.9, word space ≈6.0 units | one test message | measured (n=1) | [Hickey 1976](https://archive.org/details/quasirealtimetra1094517918) |
| Disabled users' character-to-character speed change | exceeded the 0.67×–2× range that the 1996 LMS method could follow; that method then scored ~20% | beginners and heavily disabled users | measured (indirect) | [Shih & Luo 1997](https://doi.org/10.1016/S1386-5056(97)00020-8) |

### Inferences

- The user's expectation of an "extremely thorough" literature is not borne out for timing. The phenomenon is well known qualitatively, and operators, intercept services and decoder designers all treat the fist as highly individual. Published quantitative characterisation is thin, mostly secondary, and dominated by decoder-motivated summaries rather than designed measurement studies. The richest descriptions (TSC 1976, Guenther 1973/74, Howe 1976, Gold 1959 data, WWII TINA files, the OSRD sending studies) are paywalled, undigitised, restricted or known only through citations. See Q9.
- Almost every measured value above includes channel, receiver and detector effects. The exceptions are the CTS tapes recorded straight from the key in Hagger, whose statistics were not tabulated, and the assistive-technology switch data. A paddle/keyer floor of σ_elem ≈ 0.04–0.12 Tu, and automatic-Morse intercepts showing a dot/element-space ratio of 0.40–2.25, both show that measurement conditions can impose biases of the same order as human sending variation (Q2, Q3).

### Gaps

- No accessible primary source reports per-operator, per-element-class duration histograms with CVs over a defined population and speed range. The TSC 1976 report and Guenther's thesis are the most likely candidates; neither was accessed.
- No study found reports the within-word correlation between dot length and dash length. The closest are the per-word ratio statistics in Q3 and the adjacent-mark ratio clusters in Q2.

## Q2. What did the early machine-recognition literature (1958–1981) measure or assume about timing?

### Takeaway

The early work treated hand-sent timing as non-stationary and operator-specific, and it either adapted thresholds locally or modelled speed as a slowly varying random process. Gold's MAUDE decoded 90–95% of 184 operators' messages to readable text. Blair published empirical mark and space histograms. TSC (via Bell) measured segment-to-segment speed changes and overall threshold error. Bell turned this into a Markov model with Laplacian duration densities and speed increments conditioned on symbol type. Hagger's UK intercept work with real HF manual, bug and automatic traffic found that class-mean ratios and SDs vary wildly between and within tapes. It also found a dot/element-space imbalance that is large and sign-variable, and split marks from key bounce and noise. Several early observations conflict on how space length depends on the preceding element.

### Cited Findings

**Gold 1959 (MAUDE, MIT Lincoln Laboratory).**

- MAUDE was a transistorised special-purpose computer that decoded hand-sent Morse to teletype. It made decisions at several levels from relative mark and space durations, Morse code structure and elementary language properties. It "successfully decoded" 90–95% of 184 operators, where success meant text easily readable by someone who knows the language. The author expected it to stay inferior to a human until word-level vocabulary was added [measured: decoder outcome, not timing statistics]. — [Gold 1959 abstract (index page)](https://search.isc.ac/Inventory/49/944659.htm); [DOI](https://doi.org/10.1109/TIT.1959.1057478)
- Method as summarised by Hagger: decisions over the next six log-transformed spaces. Using the longest and shortest intervals in each group plus rules, about 75% of character spaces and 50% of element spaces could be identified outright. A threshold between the identified classes handled the rest. Invalid characters were split at their longest element space. Short text windows were used to follow speed changes. — [Hagger 1979, pp. 5–6](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- Hickey cites Gold for the premise that spaces preceded by dots tend to be longer than spaces preceded by dashes [measured (secondary), conditions unknown]. — [Hickey 1976, p. 19](https://archive.org/details/quasirealtimetra1094517918)

**Blair 1959 (J. ACM).**

- Althoff reproduces Blair's figure of "a typical operator's" element-length distributions. Marks form a dot cluster and a dash cluster. Spaces form element-space and character-space clusters, with word spaces spread out to the right. Althoff also defines weight as dot/(dot + element space), 50% being perfect, and notes that operators change speed with message type, and may start slowly and speed up once they establish a rhythm [measured histogram (secondary); qualitative statements]. — [Althoff 1973, pp. 10–12](https://archive.org/details/automaticradiote00alth); original [Blair 1959](https://doi.org/10.1145/320986.320997) not accessed

**McElwain & Evens 1962 (the "Degarbler").** A language-based post-corrector for machine-read Morse. As summarised by Hagger, it was tested only on messages with at most 9% incorrect characters and corrected 60–70% of those errors. It tells us nothing directly about timing. — [Hagger 1979, p. 7](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346); [DOI](https://doi.org/10.1016/S0019-9958(62)90657-5)

**Petit 1971 (QST "Morse-A-Verter"), as summarised by Hagger.** Its rules show what simple hobby decoders assumed [modelled]:

- A mark or space at least twice the previous one is "long"; one at most half the previous one is "short"; anything in between is the same class as the previous one.
- A space of at least 3/4 of the dash length is a character space.
- A space of at least twice the last dash is a word space.

Hagger judged such decoders adequate for good Morse but expected them to fail on poorly formed sending. — [Hagger 1979, p. 7](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)

**Guenther (AFIT thesis, PDP-12).** As summarised by Hagger, class means and boundaries came from averaging formulae, slightly modified for each space according to whether a dot or a dash preceded it. Intervals shorter than half the dot mean were eliminated, and the longest space in an invalid character was reclassified once. Hagger inferred that Guenther's data must have been fairly clean [secondary]. — [Hagger 1979, p. 6](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346). Hagger lists it as a June 1974 PhD thesis and Hickey as a Master's thesis; the degree and year conflict between them. — [Hickey 1976, references](https://archive.org/details/quasirealtimetra1094517918)

**Howe 1976 (Catholic University PhD) and Bell 1977 (NPS Doctor of Engineering thesis).**

- Bell tested against simulated hand-keyed files built from Howe's mark/space specifications [modelled]:
  - S1: nominal 1:3:7, element SD/mean 0.2, 15 wpm, 10% sending letter error.
  - S2: SD/mean 0.15, with abrupt speed changes among 10, 15 and 20 wpm and 3% error per segment.
  - S3: as S2 but with a gradual change between about 10 and 20 wpm over 30 s.
- High-SNR letter error: Bell's tree decoder 11% (S1) and 4% (S2); MAUDE 20% and 12%; Howe's quasi-Bayes 8% and 5%. The S3 entries were illegible in the scan.
— [Bell 1977, pp. 136–139](https://archive.org/details/optimalbayesiane00bell)
- Bell's keystate and speed model **[modelled; parameters chosen to match TSC observations "and intuitive appeal"]**:
  - Durations normalised by an instantaneous speed follow a Laplacian with mode m = 1, 3, 7 or 14 units. For dots, dashes, element spaces and character spaces a = 3.61, chosen so that 1.35% of each class crosses the midpoint threshold, the TSC figure. For word spaces a = 1.81; for pauses a = 0.90.
  - Speed lies in 10–60 wpm and may change only at keystate transitions.
  - After a dot, dash or element space it changes by 0/±2/±4 wpm with probabilities 0.4/0.2/0.1 each side, an average increment of 1.6 wpm.
  - After a character space: 0.3/0.2/0.15, average 2.0 wpm.
  - After a word space: 0/±5/±10, average 4.0 wpm.
  - After a pause: 0/±10/±20, average 10 wpm.
  - "Good", "fair" and "poor" senders are defined as 1%, 10% and 25% of letters containing at least one wrong Morse symbol.
  — [Bell 1977, pp. 44–46, 96–104](https://archive.org/details/optimalbayesiane00bell)
- Bell's qualitative statements **[measured (secondary, TSC/Gold) or expert opinion]**:
  - Typical sending mistakes are insertion and deletion of symbols, especially dots, and substitution of word spaces for character spaces and of character spaces for element spaces.
  - Speed varies with alertness, proficiency, fatigue and the importance of the traffic.
  - Each operator's duration distributions are unique, and in most cases depend on traffic type and the intended recipient.
  - Inter-element dots are more consistent than beginning or ending dots, which Bell says holds for almost every operator.
  - Hand keys, mechanical bugs and electronic bugs give different statistics for the same operator and message.
  - Extra-dot insertion, slurs and character splitting are highly individual and little modelled.
  — [Bell 1977, pp. 16, 46, 54–55, 90–91, 101](https://archive.org/details/optimalbayesiane00bell)

**Bell 1975 (NPS EE thesis).** Character-duration histograms of two amateur operators recorded on the air were clearly different. In both, the dot and element-space durations were the least variable [measured, n=2]. Bell also says actual signals vary widely from standard code in duration, speed variability and consistency of element duration, often uniquely to the operator and dependent on the traffic. — [Bell 1975, pp. 15–16](https://archive.org/details/processingofmanu1094521000)

**Hickey 1976 (NPS MS thesis).** OCR of the scan is poor, so treat digits with caution.

- In a hand-keyed test sample, normalised to the dot, the dash was about 3.6 units and intra-character spaces about 1.1. Letter spaces (~3.8) and word spaces (~5.6) were "thoroughly intermixed".
- A semi-automatic (bug) sample had regular dots, dashes about 3.9 and word spaces about 6.0.
- Bug intra-character spaces fall into four kinds: automatic dot to dot, automatic dot to manual dash, manual dash to dot, and manual dash to dash. Only the first is regular; the others may overlap the letter-space boundary.
- Sending over about 20 wpm normally uses a bug, and few operators can send manually above about 45–50 wpm.
- Difficulty factors include sloppiness during certain traffic, such as call-sign traffic, and cut numbers. All of the above are measured (single samples) or anecdotal.
— [Hickey 1976, pp. 17–20](https://archive.org/details/quasirealtimetra1094517918)

**Hagger 1979 (Surrey MPhil; data from the UK "TAMUS" automatic HF Morse transcription project).**

- Data [measured]: 36 TAMUS HF intercept tapes of manual, bug and automatic traffic, about 400 characters each, with plain language, five-figure and five-letter groups. They were digitised after filtering, envelope detection and an adaptive threshold, in 2 ms counts. The thesis also used CTS tapes, recorded directly from the operator's key and in some cases by more than one person and on different keys, and 40 automatic MEXFAC tapes. — [Hagger 1979, pp. 8–9](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- Class SDs were "very inconsistent", both between messages and at different positions in the same tape, so SD was abandoned as a key-type feature. Ratios of class means varied so much within each key type that manual, bug and automatic did not separate [measured; figure 5.2]. — [Hagger 1979, pp. 51–52](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- From the class means in Table 5.3 **[derived, in `10-hagger1979-table5-3-ratios.out.txt`]**:
  - Manual (8 tapes): dash:dot 1.74–4.67 (median 3.34); character/element space 2.16–4.20; dot/element space 0.29–1.59; weight 0.22–0.61.
  - Bug (7 tapes): dash:dot 2.38–3.27; character/element space 2.87–6.67 (median 5.17).
  - Automatic (8 tapes, received over HF): dash:dot 2.29–3.56; dot/element space 0.40–2.25.
  - Hagger notes that the dot and element space are "not generally equal", with the dot longer in some tapes and the space in others.
  — [Hagger 1979, pp. 71–72](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- Split marks and spaces [measured, qualitative]: many errors came from a very short mark-space pair before a genuine mark, or a short space dividing a mark, caused by key bounce or noise. Later, longer tapes also showed many short marks between spaces. Merging intervals shorter than about one quarter of the mean element space, and in one version a fixed 10 ms, fixed most of these. — [Hagger 1979, pp. 26–28, 89](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- Bug sending had constant dots but variable dashes; manual sending gave poorly defined ratio clusters; automatic Morse gave tight clusters [measured, two-dimensional adjacent-mark-ratio plots, one tape each]. King's FAST decoder (1978) needed a reduction factor for longer spaces between dashes, seen in bug and some manual sending. — [Hagger 1979, pp. 54–55, 64–69](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- Moments printed for one manual tape (Fig. 5.11), read from the scan [measured; units and log base not stated on the pages read]:
  - Cluster counts: B 139, C 99, D 113, E 267, F 141, G 125, H 115. A and I, the impossible 9:3:1 patterns, were zero.
  - Dash/dot clusters had mean log ratios of ±0.89 to ±0.98. If these are natural logs, the ratio is about 2.4–2.7.
  - The equal-type cluster E had printed "S.D." of about 0.011–0.012, against about 0.006 for an automatic tape and a bug tape.
  - The interpretation of these values as SDs of natural-log ratios is unconfirmed.
  — [Hagger 1979, Figs 5.8–5.11](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- Outcomes [measured]:
  - Manual tapes typically scored 79–89% agreement with operator copy, with two poor tapes at about 60% and 28–61%.
  - Bug tapes were "of the order of 70–80%", with some much lower.
  - Automatic tapes reached at least 90%.
  - Some manual tapes were very difficult, in parts impossible, for an amateur listener, who needed three or four replays to produce reference copy.
  - Continuous parameter updating was unstable on noisy data and at step changes in rate.
  - Block re-estimation over at least 50 mark-space pairs, plus re-estimation at long pauses, worked best.
  — [Hagger 1979, pp. 73, 88–91](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- Normal manual rate was 13–23 wpm, with proficient operators approaching 40 wpm [anecdotal]. — [Hagger 1979, p. 4](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)

### Inferences

- The early literature agrees that per-operator, per-traffic non-stationarity dominates. It disagrees on which spaces are longer:
  - Gold, via Hickey: spaces after dots are longer.
  - TSC, via Bell: element spaces after dots are less variable.
  - King, via Hagger: spaces between dashes are longer in bug and some manual sending.
  These are compatible if the effect depends on key type and on the following element, but no source resolves it with measurements.
- Hagger's automatic-tape ratios (dot/element space up to 2.25, character/element space down to 1.98) show that HF detection bias can exceed typical hand-sending bias. A decoder timing model fitted to off-air data therefore absorbs channel and detector "weight" errors. Separating sender weight from detector weight needs either clean-key recordings or explicit modelling.

### Gaps

- Not accessed: Gold's full paper and figures; Blair's full paper; Guenther's thesis; Howe's dissertation; the TSC 1976 report; and the DTIC items ADA051001, ADA030083 and AD0786492 (HTTP 403 from this host), whose titles were not confirmed.
- Also not accessed: a 1981 McMaster MEng thesis by E. G. Callway, which surfaced in a Morse-decoding search but whose topic was not confirmed (bot check), and Evens et al., MIT Lincoln Laboratory report 54G-0022 (1960), seen only as a citation in a 1964 Nature article whose page redirected to a login.

## Q3. What does the largest accessible modern measured corpus (Hindman & Cantley 2026, "TEMPO") show?

### Takeaway

Off-air amateur sending across 10.6–57.5 wpm and six key styles gives a per-word dash:dot ratio r that is right-skewed. The median is about 3.0 and the mean 3.6, and the per-recording means span 2.78–6.63. Fast net operators are much more consistent (mean r 3.17–3.45). Slow straight-key, sideswiper and cootie operators are the most extreme in both mean ratio and scatter. Per-element jitter is 0.05–0.48 Tu and roughly independent of speed. In my variance decomposition of the published per-recording table, 84% of main-group per-word r variance lies within recordings, and 99% in the high-speed group; for word speed the within share is 96–99%. Part of that within-recording scatter must be estimator noise from element jitter on words with few dots and dashes. This is a benchmark paper's calibration experiment, not a designed timing study.

### Cited Findings

- **Method [measured]:**
  - The 44 recordings come from two amateur archives used with permission: an Italian off-air CW archive and a CC BY-NC-ND high-speed "CFO net" archive.
  - Processing was a 350–1200 Hz band-pass with notches, manual message segmentation in Audacity, per-segment RMS normalisation, and a ±150 Hz band-pass around the sidetone peak found by Welch PSD.
  - Segments needed at least 8 marks, and at least 2 words for ω.
  - Per word: r = mean dash / mean dot, and ω = WPM_reference / WPM_word, with the reference being the per-message mean.
  - σ_elem is the per-recording SD of within-word residuals of element durations from their class-expected values under the estimated Tu.
  - The paper does not give the mark/space extraction rule or describe how dots and dashes were labelled.
  — [Hindman & Cantley 2026, §4.5.1](https://doi.org/10.1088/2634-4386/ae84f7)
- **Group results [measured]** (r̄ is the mean dash:dot ratio, s_r its mean within-recording SD, ω̄ the mean speed factor, s_ω its SD, σ_elem the jitter):

| Group | Recordings | Speed | r̄ | s_r | ω̄ | s_ω | σ_elem |
|---|---|---|---|---|---|---|---|
| QRS nets | 6 | 15.1–19.4 wpm | 3.97 | 1.79 | 1.168 | 0.694 | 0.212 |
| QRQ paddle/keyer | 8 | 25.7–55.9 wpm | 3.13 | 0.38 | 1.028 | 0.207 | 0.071 |
| Bug | 2 | 26.6–29.4 wpm | 4.11 | 0.92 | | | 0.111 |
| Slow, diverse | 7 | 10.6–25.5 wpm | 4.30 | 2.00 | 1.230 | 0.875 | 0.337 |
| Slow, sideswiper | 5 | 13.4–19.3 wpm | 4.93 | 2.55 | 1.285 | 0.642 | 0.298 |
| High-speed net (reference) | 8 | 28.2–36.5 wpm | 3.31 | 0.99 | 1.100 | 0.428 | 0.222 |

  — [Hindman & Cantley 2026, Table 8](https://doi.org/10.1088/2634-4386/ae84f7)
- **Pooled main-group distributions [measured]:**
  - r: n = 27,323 words; mean 3.61, median 3.03, SD 1.82, p5–p95 [2.58, 5.97].
  - ω: n = 34,443; mean 1.08, median 1.00, SD 0.53, p5–p95 [0.84, 1.49].
  - σ_elem: n = 36 recordings; mean 0.209, median 0.191, SD 0.122, p5–p95 [0.050, 0.430] Tu, p99 0.462, maximum 0.477 Tu.
  - LogNormal fitted r and ω best among the candidates, but poorly in absolute terms (KS 0.183 for r, 0.282 for ω). HalfNormal fitted σ_elem and σ_gap.
  — [Hindman & Cantley 2026, §4.5.2](https://doi.org/10.1088/2634-4386/ae84f7); [fit table](https://github.com/tessercode/tempo)
- **Speed dependence [measured]:**
  - Two-sample KS tests found the high-speed group significantly different from the main group in r and ω (p < 1e−40), with a narrower r distribution (p95 4.73 against 5.97).
  - The high-speed group's ω had a slightly heavier upper tail (p95 1.63 against 1.49).
  - σ_elem did not differ significantly (p > 0.4).
  - The authors read this as fast operators varying their overall rate more than their ratio, and motor jitter being roughly speed-independent.
  - Slow recordings showed greater r variability.
  — [Hindman & Cantley 2026, §4.5.2, Fig. 9](https://doi.org/10.1088/2634-4386/ae84f7)
- **My re-analysis of the per-recording CSV [derived; `10-tempo2026-per-recording-summary.out.txt`]:**
  - Main group: word-weighted within-recording SD of r is 1.66 and between-recording SD of means 0.74; 84% of variance lies within recordings. This reproduces the paper's pooled SD of 1.82.
  - High-speed group: within 1.04, between 0.11, 99% within.
  - ω: 96–99% of variance lies within recordings.
  - Spearman correlations across the 44 recordings: wpm with s_r −0.17, wpm with σ_elem −0.29, wpm with σ_gap −0.30, σ_elem with s_r +0.73, σ_elem with σ_gap +0.79, r̄ with s_r +0.83.
  - Within-recording CV of r: 0.05–0.25 for the paddle/keyer group, up to 0.98 for one sideswiper-group recording.
- **Internal inconsistency [derived].** The stated LogNormal parameters for r (μ_r = 1.2269, σ_r = 0.2916, Eq. 2) imply a median of 3.41 and p5–p95 of [2.11, 5.51]. The empirical values are median 3.03 and p5–p95 [2.58, 5.97], yet the Fig. 9 caption labels the empirical band as the "model's" interval. The empirical distribution is more peaked near 3 and heavier-tailed to the right than the fitted LogNormal. — [Hindman & Cantley 2026](https://doi.org/10.1088/2634-4386/ae84f7); my calculation in `../calculations/10-tempo2026-per-recording-summary.out.txt`
- **Benchmark operating point [modelled].** TEMPO's generator uses σ = 0.575 Tu, above every measured recording, as a deliberate stress test. Element jitter is Gaussian and independent, r is drawn per word, ω scales all marks and gaps in a word, gaps are 1/3/7 Tu × ω plus jitter, and the threshold is 1.92 Tu. — [Hindman & Cantley 2026, §3.4](https://doi.org/10.1088/2634-4386/ae84f7)

### Inferences

- **How much word-to-word r scatter is real?** **[theoretical]** If dot and dash durations carry independent Gaussian jitter s (in Tu), a word with one dot and one dash yields SD(r) ≈ 0.63 at s = 0.2 Tu and ≈ 1.36 at s = 0.43 Tu. A word with four dots and three dashes yields 0.32 and 0.69 (delta method, r = 3; `10-tempo2026-per-recording-summary.out.txt`). Within-recording r SDs of about 0.2–1.3 for paddle and high-speed operators are therefore largely what element jitter alone would produce. Only the large values, s_r ≈ 2–5 in slow straight-key, sideswiper and cootie recordings, clearly need more: genuine ratio drift, characters sent with very long dashes, extraction artefacts (split or merged marks under QSB), or misclassified elements. The published table cannot separate these.
- The paddle/keyer group (σ_elem 0.04–0.12 Tu) shows what the measurement chain adds when element timing is machine-generated. Human motor jitter is better read as the excess over that floor, not as the raw σ_elem.
- r̄ correlates strongly with s_r (+0.83). High mean ratios in this corpus are driven partly by a right tail of very long-dash words, not by a uniformly stretched dash. For a decoder, a per-operator heavy right tail on dash length matters as much as the median ratio. This is an inference from summary statistics.

### Gaps

- The per-word arrays in the repository are pooled without per-recording labels that I could confirm, so I did not test speed drift along a transmission, the dot–dash correlation inside a word, or whether ratio drifts with position or text type.
- Gap ratios (character/element and word/character) are not reported, only σ_gap. Recordings and segmentation are not redistributed, so independent re-measurement needs the archives themselves; strand 60 covers this.

## Q4. What did the assistive-technology ("unstable Morse typing") literature measure?

### Takeaway

This literature, mainly from Ching-Hsing Luo's group at NCKU and Cheng-Hong Yang's group at NKUAS in Taiwan, 1996–2006, is the clearest documentation that severely impaired senders break every fixed-ratio assumption. They break the speed ratio, the long:short ratio and the space classes. In the abstracts and the one full text I could read, the timing is characterised almost entirely through decoder limits and recognition rates, not through published duration statistics:

- An early LMS tracker failed when speed changed outside 0.67×–2× from one character to the next.
- Successive algorithms raised recognition on unstable data from about 20–29% to 75–97%.
- Skilled typists reached about 99%.

I found no paper giving CVs, ratio histograms or drift curves for these users; those are probably in figures of the paywalled full texts.

### Cited Findings

- **Early adaptive system [measured outcome].** Luo & Shih (1996) built an LMS-based recogniser for varying typing speeds in single-switch Morse. — [Luo & Shih 1996](https://doi.org/10.1016/0020-7101(96)01163-4)
- **Speed-change limit [measured, indirect].** Shih & Luo (1997) report that their 1996 method required speed variation within 0.67–2 times the present speed. Beginners and people with heavy disabilities could not keep to this, giving about 20% recognition. LMS plus character-by-character matching reached about 75% or more on simulated and real data. — [Shih & Luo 1997 (PubMed abstract)](https://doi.org/10.1016/S1386-5056(97)00020-8)
- **Clinical comparison [measured].** Yang, Chung, Chuang & Yang (2002) report the following, from the full text:
  - Participants: a 14-year-old male with cerebral palsy, who had delayed initiation and involuntary movements; a 14-year-old female with athetoid cerebral palsy; and an adult with incomplete quadriparesis after spinal cord injury.
  - Each typed 100 characters in 15 test samples.
  - Average matches per 100 were 21.69 with the 1996 method, 73.46 with the 1997 method and 83.07 with theirs.
  - The authors restate that the 1996 method could not follow character-to-character speed rising more than twofold or falling below 0.67.
  - They assume a person's typing rate is roughly constant over a short period, similar to the preceding several words.
  - The paper's worked example uses a data stream with silent intervals of 64–157 (intra-character) and 242–555 (inter-character), in units the paper does not state. This is illustrative only, not a statistic.
  — [Yang et al. 2002](https://doi.org/10.1016/S0898-1221(01)00330-3)
- **Variable ratio [measured outcome].** Hsieh, Luo & Mao (2000) note that most physically disabled users cannot keep Morse typing stable. Their AVRTP algorithm tracks a variable unit period and a variable dot–dash ratio with two LMS predictors, one for the dot interval and one for the dot–dash difference, and applies the same approach to character spaces. — [Hsieh, Luo & Mao 2000 (abstract)](https://doi.org/10.1109/86.867882)
- **Recognition rates on unstable typing [measured outcome; via a search-engine excerpt of a 2002 JMBE paper, not read directly].** 29.1% with AUSP, 81.6% with LMS&M and 94.0% with AVRTP. — [JMBE 2002 copy hosted at STUST (excerpt only)](https://my.stust.edu.tw/sys/read_attach.php?id=183326)
- **Neural network [measured outcome].** Fuh & Luo (2001) report 93.2% average recognition for a teenager with cerebral palsy, 97.2% for a 40-year-old amputee typing with a prosthesis, and 99.2% for a skilled expert. They call the series "severely unstable" with respect to both typing speed and the long-to-short ratio. — [Fuh & Luo 2001 (abstract)](https://doi.org/10.1080/03091900110052441)
- **Fuzzy recognition [qualitative].** Wu & Luo (2002) state that the long-to-short ratio "variation for a disabled person is so large" that recognition is difficult; the definition is 3:1. — [Wu & Luo 2002 (abstract)](https://doi.org/10.1080/03091900210156904)
- **Training studies [not accessed].** Further work includes an interactive emulation system (2003) reporting improvement in "speed variation coefficient" and "ratio variation coefficient" over training (numbers not seen; search snippet only), case studies of adolescents with cerebral palsy (1999), and a series of LMS, VDVSLMS, neural, fuzzy and fuzzy-SVM recognisers (1998–2006). — [Yang 2003 CAMWA](https://doi.org/10.1016/S0898-1221(03)90040-X); [Hsieh & Luo 1999 AAC](https://doi.org/10.1080/07434619912331278755); [Hsieh & Luo 1999 TAD](https://doi.org/10.3233/TAD-1999-10305); [Yang et al. 2000](https://doi.org/10.1016/S0378-4754(00)00180-4); [Yang 2000](https://doi.org/10.1016/S1350-4533(00)00005-9); [Yang et al. 2001](https://doi.org/10.1243/0954411011535920); [Fuh & Luo 2002](https://doi.org/10.4015/S1016237202000036); [Yang et al. 2003](https://doi.org/10.1109/TNSRE.2003.819905); [Yang, Jin & Chuang 2006](https://doi.org/10.1016/j.medengphy.2005.12.007)

### Inferences

- The worst cases a decoder must handle include sudden, over-twofold character-to-character speed changes, a long:short ratio that moves within a session, and delayed initiation or involuntary movement producing spurious or stretched elements. These are documented in switch users, not in radio operators. They are a useful bound on "worst case" human timing, but the population, single-switch input, no sidetone requirement and slow speeds differ from radio CW.
- The recognition rates measure algorithms on unstable data. They are not timing statistics and should not be converted into CVs.

### Gaps

- I found no table or figure values for dot, dash or space CVs, ratio drift or speed drift for disabled users in accessible text. Candidates for full-text retrieval: Hsieh, Luo & Mao 2000 (IEEE TRE 8(3)); Hsieh & Luo 1999 (AAC 15(4)); Fuh's 2003 NCKU doctoral thesis (the thesis catalogue timed out); Yang 2003 (CAMWA 46); and the 2002 JMBE paper (could not be downloaded).

## Q5. How does timing vary within a character, word, phrase and transmission?

### Takeaway

The evidence is fragmentary but consistent on several points:

- Speed varies continuously through a transmission. TSC measured about 2.5 wpm average change between 10-pair segments, with 8–10 wpm not unusual.
- Operators change speed with traffic type, warm-up, fatigue and recipient.
- Dash length is the least stable element for bug users and many straight-key users, while dots are most stable. For bug users this is mechanical; for hand senders the dot and element space are the most consistent.
- Within-character context matters: inner dots are steadier than first or last dots, and space length and variability depend on the preceding element.
- Character and word spaces overlap heavily in hand sending.
- Named "swings" systematically stretch particular dashes or junction spaces.

No study measured the correlation of dot and dash durations within a word, or quantified familiar-word versus call-sign or number timing.

### Cited Findings

- **Segment-to-segment speed change [measured, secondary].** About 2.5 wpm average between segments of 10 mark-space pairs; 8–10 wpm not uncommon (TSC 1976). — [Bell 1977, pp. 101–102](https://archive.org/details/optimalbayesiane00bell)
- **Word-level speed factor [measured].** Within-recording SD of ω is 0.03–1.61 across recordings. The high-speed group's ω p95 is 1.63 against 1.49 for the main group. — [Hindman & Cantley 2026](https://doi.org/10.1088/2634-4386/ae84f7); [per-recording CSV](https://github.com/tessercode/tempo)
- **Drift with rhythm and message type [anecdotal/expert].** Operators may start slowly and speed up once they establish rhythm, and vary speed with message type. — [Althoff 1973, p. 12](https://archive.org/details/automaticradiote00alth)
- **Influences on speed and durations [expert/secondary].** Speed varies with alertness, proficiency, fatigue and traffic importance. Duration distributions depend on traffic type and intended recipient. — [Bell 1977, pp. 16, 46](https://archive.org/details/optimalbayesiane00bell)
- **Sloppier call-sign traffic [anecdotal].** Hickey lists sloppiness during some traffic types, such as call-sign traffic, among decoding difficulties. — [Hickey 1976, p. 20](https://archive.org/details/quasirealtimetra1094517918)
- **Fatigue in the fist [anecdotal].** Fatigue, excitement, boredom and laziness can be heard in a fist. — [Pierpont, ch. 9](https://qsl.net/w5sf/n0hff_morse_article/c09a.htm)
- **Within-character regularities [measured, secondary/expert]:**
  - Inter-element dots are more consistently produced than beginning or ending dots.
  - Element spaces after a dot are less variable (TSC).
  - Spaces after dots are longer than spaces after dashes (Gold via Hickey).
  - Bug and some manual sending have longer spaces between dashes (King via Hagger).
  - Bug intra-character spaces form four sub-populations depending on whether automatic or manual elements are on either side; only dot-to-dot is regular.
  — [Bell 1977, pp. 55, 90–91](https://archive.org/details/optimalbayesiane00bell); [Hickey 1976](https://archive.org/details/quasirealtimetra1094517918); [Hagger 1979, p. 55](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- **Least-variable classes [measured, n = 2].** Dots and element spaces were the least variable classes in two on-air amateur operators. — [Bell 1975](https://archive.org/details/processingofmanu1094521000)
- **Bug versus straight-key structure [measured qualitative; trade/hobbyist]:**
  - Bug dots are constant and dashes variable (Hagger, two-dimensional ratio plots).
  - Bug dots run at a fixed spring rate, often 20+ wpm, while dashes are timed by hand, so dots may be at 20 wpm and dashes at 15 or 25 wpm.
  - Dots set too fast relative to hand-formed dashes and spaces produce "choppy" code.
  — [Hagger 1979, p. 65](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346); [Hinson 2022, p. 10](https://www.g4ifb.com/FOC_Guide_to_Morse_Code_Proficiency.pdf); [Pierpont, ch. 10](https://qsl.net/w5sf/n0hff_morse_article/c10.htm)
- **Character and word space overlap [measured, n = 1 per key type].** In a hand-keyed sample, letter spaces (~3.8 units) and word spaces (~5.6) were thoroughly intermixed; the bug sample gave word spaces of about 6.0. — [Hickey 1976, pp. 17–19](https://archive.org/details/quasirealtimetra1094517918)
- **Space ratios across tapes [measured, figure].** Hagger's figure 5.2 shows word/element-space mean ratios from about 3 to about 17 across tapes. My table derivation gives character/element ratios of 2.16–4.20 for manual tapes, 2.87–6.67 for bug tapes and up to 8.62 for automatic/keyboard tapes. Hagger notes that keyboard Morse leaves character and word spacing to the typist whenever the typist is slower than the transmission rate. — [Hagger 1979, pp. 3–4, 52, 72](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- **Named swings [anecdotal/historical]:**
  - "Banana boat" swing came from United Fruit Company marine operators; it is attributed either to the KFUC general call or to the rolling of ships.
  - "Lake Erie" swing is named but not described.
  - The "Cuban/Latin" swing ran words together.
  - The "sea-going" swing exaggerated letter spaces at dash-to-dash and dot-to-dot junctions and lengthened the spaces around an internal E.
  - Common habits: a dragged first dash in C and a drawn-out second dash in Q; call-sign-specific stretching of WPA and WAX in Gulf static.
  - An airline supervisor's 1936 repositioning of bug dot posts left lasting effects on operators.
  - Sideswiper (cootie) keys produce a peculiar rhythm.
  - The earliest printed comment on swing that Pierpont found is in Radio News, Dec. 1921, p. 565.
  — [Pierpont, ch. 15](https://qsl.net/w5sf/n0hff_morse_article/c15.htm); [ch. 10](https://qsl.net/w5sf/n0hff_morse_article/c10.htm)
- **Deliberate personalisations [anecdotal].** Examples include a long first dash in "DE" between call signs, an extended final dash at end of over, a single long dash for zero, and keyer users speeding up the "5NN" report. — [Hinson 2022, pp. 10–11](https://www.g4ifb.com/FOC_Guide_to_Morse_Code_Proficiency.pdf)

### Inferences

- For a decoder, the evidence points to three time-scales of variation in a fist:
  1. A per-operator, per-key-type static bias: dash:dot ratio, weight (dot/element-space imbalance), character/word spacing habits and swing.
  2. Slow but frequent speed changes at word or segment level: TSC's 2.5 wpm per 10 pairs, ω within-recording SD of 0.2–0.7 for most operators.
  3. Element-level jitter that depends on position in the character and on the previous element.

  Bell's model covers the second scale and part of the third. No published model covers the first scale's swing-like, character-specific distortions, which Bell himself conjectured cannot be modelled generally. A better, data-driven per-operator model may exist or be buildable; none was found.
- Familiar-word versus call-sign or number timing, fatigue curves, and dot–dash covariance within a word are untested in the accessible literature. Claims about them remain anecdotal.

### Gaps

- No measured within-word dot–dash correlation was found.
- No measurement of speed versus text type (plain language, call signs, numbers, cut numbers) was found, despite repeated anecdotal mention.
- No measured fatigue or time-on-key effect on timing was found.
- No measurement shows whether slow hand senders naturally use Farnsworth-like exaggerated spacing. Pierpont's chapter on the Farnsworth method is about teaching, not sender behaviour; the QEX timing standard (Bloom 1990) is a scanned image I could not read. Hickey's single hand-key sample showed compressed word spaces (~5.6 units), not exaggerated ones.

## Q6. Sloppy sending from moderate to worst case: failure modes, ambiguous parses and error correction

### Takeaway

The documented failure modes are:

- Wrong weight: light or choppy, or heavy.
- Distorted ratios.
- Spaces missing, so letters or words run together.
- Spaces inserted inside characters, splitting them: L → "E D"-like, X → "DT".
- Extra or missing dots, especially in long runs: H/5, S/H, B/6, V/4.
- Clipped first elements caused by slow transmit changeover.
- Key-bounce split marks.
- Word spaces sent as character spaces and vice versa.
- Abrupt speed steps.
- Strings of 8–10 Es, or an error sign, followed by a restart.

Frequencies are essentially unmeasured. The only quantitative anchors are TSC's 1.35% average optimum-threshold symbol error over 55 samples, Bell's definitional good/fair/poor letter-error grades (1%, 10%, 25%), Hagger's typical 79–89% machine agreement on manual intercepts with very poor tapes near 30–60%, and the HST judges' penalty scale.

### Cited Findings

- **Weight, run-together and split characters [trade/hobbyist, with on-air examples]:**
  - Light weight ("choppy" or "dotty") shortens marks and lengthens spaces; maladjusted break-in (QSK) and slow T/R relays truncate or lose the first mark, so a "5" becomes "H" or CQ becomes "FQ".
  - Heavy weight lengthens marks until the signal sounds like solid tone with short gaps.
  - Missing spaces produce strings such as "CQCQCQ…" without letter spaces, call signs run together, and "DROM" for "DR OM".
  - A recorded L with an internal space of about two dot lengths was spotted wrongly by an automatic skimmer; a recorded X with its third internal space at 2–3 dot lengths read as "DT".
  — [Hinson 2022, pp. 4–6](https://www.g4ifb.com/FOC_Guide_to_Morse_Code_Proficiency.pdf)
- **Dotting and boundary errors [hobbyist].**
  - Dotting errors (too many or too few dots): H/5, S/H, B/6, V/4, Z/7.
  - Missed initial or final elements: J/1, C/Y, P/J, Z/Q, W/J, W/P.
  - Commonly confused pairs: F/L, G/W, Y/Q, 6/5.
  These are given for both sending and receiving, without frequencies. — [Pierpont, ch. 17](https://qsl.net/w5sf/n0hff_morse_article/c17.htm)
- **Typical operator mistakes [expert/secondary].** Insertion and deletion of symbols, especially dots, and substitution of word spaces for character spaces and of character spaces for element spaces. — [Bell 1977, p. 46](https://archive.org/details/optimalbayesiane00bell)
- **Error-correction practice [measured qualitative from intercepts].** It is common in manual and bug sending to send 8–10 Es after an error and resume at the last correct character. Hagger warns that such strings inflate counts of one-element characters. — [Hagger 1979, p. 50](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- **Error-signal conventions [definitional and hobbyist]:**
  - ITU: eight dots.
  - Amateur practice: eight dits (HH run together), or "?" and then resend the word, sometimes with the preceding word. In casual conversation a sender may simply pause and resend.
  - HST rules: at least six dots, then resend the whole group, going back at most one group.
  — [ITU-R M.1677-1](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf); [Pierpont, ch. 9](https://qsl.net/w5sf/n0hff_morse_article/c09a.htm); [IARU R1 HST rules, App. F](https://www.iaru-r1.org/index.php/hst/hst-rules)
- **Quantitative anchors:**
  - 1.35% average dot/dash and element/character-space error at optimum speed-conditioned thresholds, over 55 hand-keyed samples [measured, secondary]. — [Bell 1977, p. 97](https://archive.org/details/optimalbayesiane00bell)
  - Good, fair and poor senders defined as 1%, 10% and 25% of letters with at least one wrong symbol [definitional/modelled]; Howe's "moderate variance" simulation used CV 0.2 and 10% letter error [modelled]. — [Bell 1977, pp. 44, 136](https://archive.org/details/optimalbayesiane00bell)
  - Manual intercept tapes gave 79–89% agreement typically; two poorly sent tapes gave about 60% and 28–61%, and an experienced listener found parts impossible [measured]. — [Hagger 1979, pp. 73–74, 90](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- **A qualitative scale from worst to best [hobbyist].** Hinson's Morse quality metric runs from 0% ("seemingly random", element lengths vary randomly, speed varies frequently, undecipherable even by experts) through 33% (several malformed characters, timing varies noticeably but classes still distinguishable, speed varies markedly) to 67% (occasional minor errors, reasonably consistent timing, slight speed drift). — [Hinson 2022, p. 11](https://www.g4ifb.com/FOC_Guide_to_Morse_Code_Proficiency.pdf)

### Inferences

- **Ambiguous parses (e.g. AN vs P, ET vs N).** Whether a long intra-character space is read as a character space is exactly the element/character-space boundary problem. TSC's 1.35% is the best available estimate of the per-space error rate at an oracle-optimal, speed-conditioned threshold for average operators. Worst-case operators, such as Hickey's intermixed letter and word spaces, the long-space outliers in the slow TEMPO groups, and Hagger's poor tapes, will be far above it. No source measures parse-ambiguity frequency directly.
- **[theoretical]** Under independent Gaussian jitter with a fixed 2 Tu threshold and r = 3, misclassification is about 3e−7 per element at s = 0.2 Tu, 1% at 0.43 Tu and 4% at 0.575 Tu. If r falls to 2.5, dash-to-dot errors rise to 0.6%, 12% and 19% (`10-tempo2026-per-recording-summary.out.txt`). An equal-variance Gaussian matching TSC's 1.35% needs SD ≈ 0.45 Tu, consistent with Bell's Laplacian SD of 0.39 Tu and the upper end of the TEMPO jitter range. Real errors are dominated more by ratio and speed drift and by space-class overlap than by stationary jitter, so these figures are a lower bound for poor senders.

### Gaps

- No measured frequencies were found for error-sign use, restarts, repeated words, run-together characters, split characters, or extra or missing dots in any population.

## Q7. Does high-speed telegraphy judging, or any other judging, quantify sending quality?

### Takeaway

IARU Region 1 HST judging is human-rated, not measured. Three international referees count transmission errors and assign a small "uneven keying and spacing" penalty. Final multipliers range from 0.80 to 1.00. No timing tolerances are specified and no timing statistics are published. Electronic keys are constrained to a 1:3 ratio.

### Cited Findings

- **Transmission test [definitional].** 60 five-character groups are sent in a one-minute test after "VVV" and "=". All tests are recorded. Three International Class Referees separately determine marks, errors and a quality multiplier, and their mean is used. Speed is measured in real marks. — [IARU R1 HST rules (April 2024), D2.2](https://www.iaru-r1.org/index.php/hst/hst-rules)
- **Errors and penalties [definitional].** Counted errors are a wrong mark, an extra mark, an omitted mark, an inversion and a badly sent error sign. After three uncorrected errors, scoring stops at the fourth. Penalties are 0.05 per uncorrected error (at most 0.15) and 0.01–0.05 for uneven keying and spacing, capped at 0.20 in total. Corrections are not penalised. Straight keys and single or double paddles are allowed, and electronic keys must have a 1:3 dot-to-dash ratio. — [IARU R1 HST rules, D2.2.1–2, App. F, App. G](https://www.iaru-r1.org/index.php/hst/hst-rules)
- **Historical contests [historical].** The ARRL contest of 1933 tested receiving, not sending quality. — [Pierpont, ch. 26](https://qsl.net/w5sf/n0hff_morse_article/c26.htm)

### Inferences

- HST quality scoring is a five-level subjective scale on top of error counts. It confirms that experts treat timing evenness as gradable, but it supplies no numerical timing reference for decoders.

### Gaps

- I did not find published referee score distributions, and no HST software analysis of keying timing (the rules mention a checking program only).

## Q8. Operator identification by fist: what was done, what features, how stable?

### Takeaway

Operator identification by fist was an operational WWII Allied intelligence technique called TINA. It was used alongside RFP (transmitter fingerprinting) and direction finding. Analysts recorded hand-sent Morse on undulator tape and later 35 mm film, measured dot and dash lengths and the ratios between adjacent elements, coded them on a 1–10 scale, noted holds, pauses and rhythm, and matched by eye and memory. It worked on straight-key sending and was reportedly defeated by semi-automatic keys and uniform training. Post-war NSA writing confirms continued interest in fist recognition and treated operators' procedural "chatter" habits as a fallback identifier. I found no accessible quantitative accuracy, feature-stability or cross-session results, and no peer-reviewed modern academic study of fist identification. Indirect evidence of individuality is strong: TSC found individual duration densities non-parametric and unique, Bell found them dependent on key, traffic and recipient, and TEMPO found between-operator differences.

### Cited Findings

- **TINA and RFP [hobbyist history; edited version in AWA Review 36, 2023].**
  - TINA identified Morse operators by their characteristics; RFP fingerprinted transmitters by their waveform. Together they formed "Z" intelligence.
  - Early TINA used siphon-pen undulator tape; later records were made on 35 mm film by a slow RFP machine, readable through noise.
  - Measured features: dot and dash lengths; ratios between adjacent elements, e.g. a long dash before a dot in D, B and 6, and similar patterns in U, V and 4, while A and N did not fit; ratios coded 1–10 without needing an average dot length; key holding, inter-element pauses and general rhythm.
  - Pairs of WRNS ratings measured film under an enlarger, plotted dots and dashes in red and blue, and matched by observation and memory. Automation and punched-card sorting were considered.
  - Agents sent the alphabet and digits 0–9 on tape running at 16 ft/min (a dot about 1/4 inch) as reference before deployment.
  - The method was limited to straight-key sending. Semi-automatic keys sent "relatively clean" code, and standardised U-boat operator training was said to make TINA impractical, although the same page says Atlantic U-boats were watched. British and American signals gave poor TINA results, attributed to uniform hardware and training.
  - Canada received TINA/RFP equipment in December 1941, with operations from January 1942. New Zealand's station RNW at Rapaura ran 1942–May 1944. The US OP-20-G handled TINA and RFP. About 40 Allied stations used TINA, RFP, HFDF and Y by 1943.
  - No accuracy figures are given.
  — [Proc, "Allied analysis of electronic transmissions in WWII"](https://jproc.ca/rrp/rfp_tina.html)
- **Archive file [archival, seen only via search snippet].** UK National Archives HW 18/206 (1941–42) concerns using RFP, R/E and TINA against enemy vessels, with TINA defined as identifying Morse operators by their operating characteristics. — [TNA catalogue C6024973](https://beta.nationalarchives.gov.uk/catalogue/id/C6024973) (HTTP 403 when fetched)
- **NSA [declassified agency article].** Stoffel, "Chatter Patterns: A Last Resort", NSA in-house journal pp. 63–69, undated in the copy fetched:
  - There had been "considerable experimentation" with recording and analysing a Morse operator's transmitting habits, or "fist", for ready recognition of the individual at the key.
  - He proposes systematic cataloguing of procedural chatter habits instead, arguing that operators differ but each is self-consistent.
  - Many experienced operators prefer to recognise a fist by ear and ask the other end to "send V's".
  — [Stoffel, NSA (archived copy)](https://webarchive.library.unt.edu/eot2008/20080916214816/http:/www.nsa.gov/public/pdf/chatter_patterns.pdf); [NSA current copy (403 from this host)](https://media.defense.gov/2021/Jul/02/2002755774/-1/-1/0/CHATTER-PATTERNS.PDF)
- **Individuality of duration statistics [measured, secondary].** TSC found individual operators' densities non-Gaussian, with no general normalisation. Bell states that each operator's distributions are unique and depend on traffic and recipient, and that the same operator's statistics differ by key type. — [Bell 1977, pp. 16, 91–93](https://archive.org/details/optimalbayesiane00bell)
- **Practitioner view [hobbyist].** Receiving operators recognise fists, sometimes before the sender identifies; keys are "as individual as violins". — [Pierpont, ch. 9](https://qsl.net/w5sf/n0hff_morse_article/c09a.htm)
- **Bug-to-keyer conversion [anecdotal].** Converting from bug to electronic keyer takes about three weeks and typically ruins the bug fist. — [Pierpont, ch. 10](https://qsl.net/w5sf/n0hff_morse_article/c10.htm)
- **Modern work [student project, simulation only].** "Tiresias" (INSAT Tunis, GitHub) classifies keyers with XGBoost on unspecified fist features. It reports about 97% operator-ID accuracy and a 1.8% unknown-keyer EER, but only on simulated keyers; the planned real recordings (10 keyers × about 10 min) were not yet made. — [Tiresias repository](https://github.com/Mayssam-Hergli/Tiresias)
- **TEMPO [measured, not identification].** Models a fist with three parameters (ratio, word speed, jitter) and shows significant between-group differences. It does not attempt identification. — [Hindman & Cantley 2026](https://doi.org/10.1088/2634-4386/ae84f7)

### Inferences

- The TINA feature set (adjacent-element ratios per character, holds, pauses) is close to what a modern per-operator timing model would estimate: character-conditioned ratios and transition-conditioned spaces. Its reported limits suggest identifiability falls sharply for bugs, keyers and uniformly trained senders. Session-to-session stability is unquantified. For a decoder, operator individuality argues for on-line per-operator adaptation, as Bell and TSC concluded, rather than one population model.

### Gaps

- I found no accessible WWII or Cold War quantitative TINA results: hit rates, confusion rates, or how long a fist stayed recognisable across weeks, ship changes, fatigue or a key change.
- No peer-reviewed modern academic fist-biometrics study was found. A Chinese-language search for "报务员手法识别" (operator manipulation-style recognition) returned nothing relevant within budget.
- Not accessed: Hinsley's official history, Kahn's "Secret Warfare", Roscoe's "A Few Measurements" (Morsum Magnificat, Autumn 1987), Admiralty "Radio Warfare" (1949) and the FOIA cases cited by Proc.

## Q9. Sources: bibliography, classification, verification, access status and negative results

### Takeaway

DOIs below were checked against doi.org handles and Crossref on 2026-12-17, and all those listed resolved. Access status is marked for each source. Key primary sources remain unread (see Gaps). The web-search budget for this session ran out before the trade-magazine (QST, QEX, CQ, RadCom, SPRAT), Lake Erie swing and amateur-blog searches were done, so those areas are under-covered rather than shown to be empty.

### Cited Findings

**Bibliography.** Each entry gives the full citation, the source class, and access status: read means read in full; "OCR" means read from a digitised scan; "abstract" means the abstract only; "secondary" means known through another source.

*Standards and rules*

1. ITU-R. (2009). *Recommendation ITU-R M.1677-1: International Morse code* (10/2009). Geneva: ITU. Standard. Read. [PDF](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf)
2. IARU Region 1 HST Working Group. (2024, April; page updated 1 Aug 2025). *Rules for High Speed Telegraphy Championships*. Competition rules. Read. [Web](https://www.iaru-r1.org/index.php/hst/hst-rules)

*Peer-reviewed journal and conference papers*

3. Gold, B. (1959). Machine recognition of hand-sent Morse code. *IRE Transactions on Information Theory*, 5(1), 17–24. DOI 10.1109/TIT.1959.1057478 (verified). Abstract and secondary. [DOI](https://doi.org/10.1109/TIT.1959.1057478)
4. Blair, C. R. (1959). On computer transcription of manual Morse. *Journal of the ACM*, 6(3), 429–442. DOI 10.1145/320986.320997 (verified). Secondary, via Althoff 1973. Earlier version in the ACM '58 national meeting preprints, DOI 10.1145/610972.610974 (verified). [DOI](https://doi.org/10.1145/320986.320997)
5. McElwain, C. K., & Evens, M. B. (1962). The degarbler—a program for correcting machine-read Morse code. *Information and Control*, 5(4), 368–384. DOI 10.1016/S0019-9958(62)90657-5 (verified). Secondary. [DOI](https://doi.org/10.1016/S0019-9958(62)90657-5)
6. Selfridge, O. G., & Neisser, U. (1960). Pattern recognition by machine. *Scientific American*, 203(2), 60–68. DOI 10.1038/scientificamerican0860-60 (verified). Popular-science magazine; not accessed; it describes MAUDE's use of context, per a search snippet. [DOI](https://doi.org/10.1038/scientificamerican0860-60)
7. Windle, C. (1955). Variations in sending Morse code. *Journal of Experimental Psychology*, 50(1), 75–80. DOI 10.1037/h0041159 (verified). **Not accessed; no abstract found.** This is probably the most directly relevant psychology paper. [DOI](https://doi.org/10.1037/h0041159)
8. Bryan, W. L., & Harter, N. (1897). Studies in the physiology and psychology of the telegraphic language. *Psychological Review*, 4(1), 27–53. DOI 10.1037/h0073806 (verified). Not accessed. [DOI](https://doi.org/10.1037/h0073806). Also Bryan & Harter (1899), *Psychological Review*, 6(4), 345–375, DOI 10.1037/h0073117 (verified). Not accessed. The topic is learning curves; strands 11 and 20 should cover it.
9. Hindman, L. S., & Cantley, K. D. (2026). TEMPO: a stochastic benchmarking protocol for evaluating temporal robustness in spiking neural networks. *Neuromorphic Computing and Engineering*, 6(3), 034002. DOI 10.1088/2634-4386/ae84f7 (verified). Open access, CC BY 4.0; read. Code and analysis outputs: [GitHub tessercode/tempo](https://github.com/tessercode/tempo) (MIT licence; per-recording CSV and fit table read). Archive: DOI 10.5281/zenodo.20648716 (handle verified; not fetched). [DOI](https://doi.org/10.1088/2634-4386/ae84f7)
10. Luo, C.-H., & Shih, C.-H. (1996). Adaptive Morse-coded single-switch communication system for the disabled. *International Journal of Bio-Medical Computing*, 41(2), 99–106. DOI 10.1016/0020-7101(96)01163-4 (verified). Abstract. [DOI](https://doi.org/10.1016/0020-7101(96)01163-4)
11. Shih, C.-H., & Luo, C.-H. (1997). A Morse-code recognition system with LMS and matching algorithms for persons with disabilities. *International Journal of Medical Informatics*, 44(3), 193–202. DOI 10.1016/S1386-5056(97)00020-8 (verified). Abstract. [DOI](https://doi.org/10.1016/S1386-5056(97)00020-8)
12. Hsieh, M.-C., & Luo, C.-H. (1999). Morse code typing training of an adolescent with cerebral palsy using microcomputer technology: case study. *Augmentative and Alternative Communication*, 15(4), 216–221. DOI 10.1080/07434619912331278755 (verified). Not accessed. [DOI](https://doi.org/10.1080/07434619912331278755)
13. Hsieh, M.-C., & Luo, C.-H. (1999). Morse code text typing training of a teenager with cerebral palsy using a six-switch Morse keyboard. *Technology and Disability*, 10(3), 169–173. DOI 10.3233/TAD-1999-10305 (verified). Not accessed. [DOI](https://doi.org/10.3233/TAD-1999-10305)
14. Hsieh, M.-C., Luo, C.-H., & Mao, C.-W. (2000). Unstable Morse code recognition with adaptive variable-ratio threshold prediction for physically disabled persons. *IEEE Transactions on Rehabilitation Engineering*, 8(3), 405–413. DOI 10.1109/86.867882 (verified). Abstract. [DOI](https://doi.org/10.1109/86.867882)
15. Yang, C.-H. (2000). Adaptive Morse code communication system for severely disabled individuals. *Medical Engineering & Physics*, 22(1), 59–66. DOI 10.1016/S1350-4533(00)00005-9 (verified). Abstract. [DOI](https://doi.org/10.1016/S1350-4533(00)00005-9)
16. Yang, C.-H., Luo, C.-H., Jeang, Y.-L., & Jon, G.-J. (2000). A novel approach to adaptive Morse code recognition for disabled persons. *Mathematics and Computers in Simulation*, 54(1–3), 23–32. DOI 10.1016/S0378-4754(00)00180-4 (verified). Abstract (via search). [DOI](https://doi.org/10.1016/S0378-4754(00)00180-4)
17. Fuh, D.-T., & Luo, C.-H. (2001). Unstable Morse code recognition system with back propagation neural network for person with disabilities. *Journal of Medical Engineering & Technology*, 25(3), 118–123. DOI 10.1080/03091900110052441 (verified). Abstract. [DOI](https://doi.org/10.1080/03091900110052441)
18. Yang, C.-H., Yang, C.-H., Chuang, L.-Y., & Truong, T.-K. (2001). The application of the neural network on Morse code recognition for users with physical impairments. *Proc. IMechE Part H*, 215(3), 325–331. DOI 10.1243/0954411011535920 (verified). Abstract. [DOI](https://doi.org/10.1243/0954411011535920)
19. Yang, C.-H., Chung, P.-C., Chuang, L.-Y., & Yang, C.-H. (2002). Communication aid system for users with physical impairments. *Computers & Mathematics with Applications*, 43(6–7), 901–910. DOI 10.1016/S0898-1221(01)00330-3 (verified via Crossref lookup). **Full text read** (copy on the NCKU lab server). [DOI](https://doi.org/10.1016/S0898-1221(01)00330-3)
20. Wu, C.-M., & Luo, C.-H. (2002). Morse code recognition system with fuzzy algorithm for disabled persons. *Journal of Medical Engineering & Technology*, 26(5), 202–207. DOI 10.1080/03091900210156904 (verified). Abstract. [DOI](https://doi.org/10.1080/03091900210156904)
21. Fuh, D.-T., & Luo, C.-H. (2002). Unstable Morse code recognition system with expert-gating neural network. *Biomedical Engineering: Applications, Basis and Communications*, 14(1), 12–19. DOI 10.4015/S1016237202000036 (verified). Not read (listed as OA by Semantic Scholar). [DOI](https://doi.org/10.4015/S1016237202000036)
22. JMBE 2002 paper on adaptive fuzzy Morse recognition for unstable typing (C.-M. Wu, C.-H. Luo et al.; *Journal of Medical and Biological Engineering*, 22(4), 205–210 per NCKU listing). Seen only via search excerpts; title, authors and DOI not verified. [Hosted copy (download failed)](https://my.stust.edu.tw/sys/read_attach.php?id=183326)
23. Yang, C.-H. (2003). An interactive Morse code emulation management system. *Computers & Mathematics with Applications*, 46(2–3), 479–492. DOI 10.1016/S0898-1221(03)90040-X (verified). Not accessed. [DOI](https://doi.org/10.1016/S0898-1221(03)90040-X)
24. Yang, C.-H., Chuang, L.-Y., Yang, C.-H., & Luo, C.-H. (2003). Morse code application for wireless environmental control systems for severely disabled individuals. *IEEE Transactions on Neural Systems and Rehabilitation Engineering*, 11(4), 463–469. DOI 10.1109/TNSRE.2003.819905 (verified). Abstract. [DOI](https://doi.org/10.1109/TNSRE.2003.819905)
25. Yang, C.-H., Jin, L.-C., & Chuang, L.-Y. (2006). Fuzzy support vector machines for adaptive Morse code recognition. *Medical Engineering & Physics*, 28(9), 925–931. DOI 10.1016/j.medengphy.2005.12.007 (verified). Abstract. [DOI](https://doi.org/10.1016/j.medengphy.2005.12.007)
26. Yang, C.-H. (1998). Adaptive Morse code recognition using variable degree variable step size LMS for persons with disabilities. *Bio-Medical Materials and Engineering*, 8(5–6), 343–352. No DOI found (PMID 10081597). Abstract. Also Yang, Luo, Yang & Chuang (2004), *Bio-Medical Materials and Engineering*, 14(1), 23–32 (PMID 14757950). Abstract. [PubMed](https://pubmed.ncbi.nlm.nih.gov/10081597/)

*Theses and dissertations*

27. Althoff, W. E. (1973). *An automatic radiotelegraph translator and transcriber for manually sent Morse* (MS thesis). Naval Postgraduate School. Read (OCR). [Internet Archive](https://archive.org/details/automaticradiote00alth)
28. Bell, E. L. (1975). *Processing of the manual Morse signal using optimal linear filtering, smoothing and decoding* (EE thesis). Naval Postgraduate School. Partly read (OCR). [Internet Archive](https://archive.org/details/processingofmanu1094521000)
29. Bell, E. L. (1977). *Optimal Bayesian estimation of the state of a probabilistically mapped memory-conditional Markov process with application to manual Morse decoding* (Doctor of Engineering thesis). Naval Postgraduate School. Probably DTIC ADA046503 (seen as a search-result link; the DTIC PDF returned 403, so the match is unconfirmed). Read (OCR). [Internet Archive](https://archive.org/details/optimalbayesiane00bell)
30. Hickey, W. A., III (William Alexander Hickey III). (1976). *Quasi-real time translation of Morse-coded signals using digital delay processing* (MS thesis). Naval Postgraduate School. Partly read (poor OCR). [Internet Archive](https://archive.org/details/quasirealtimetra1094517918)
31. Hagger, C. E. (1979). *Some algorithms for the decoding of morse code* (MPhil thesis). University of Surrey. CC BY-NC-SA 4.0. Read (OCR plus page images). [Surrey Open Research](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
32. Guenther, J. A. (1973 or 1974). *Machine recognition of hand-sent Morse code using the PDP-12 computer* (AFIT thesis; MS per Hickey, PhD per Hagger). Not accessed; secondary. Possibly a DTIC item; not confirmed.
33. Howe, D. (1976). *Decision-directed modified quasi-Bayes estimation and tracking of the nonstationary stochastic parameters of a communication signal* (PhD dissertation). Catholic University of America. Not accessed; secondary via Bell.
34. Fuh, D.-T. (2003). *Unstable Morse code auto-recognition system using neural networks* (doctoral thesis, NCKU; advisor C.-H. Luo). Not accessed (catalogue timed out). [NCKU catalogue](https://thesis.lib.ncku.edu.tw/thesis/detail/70b59b9e9e5a1bb03779e168bb80081c)

*Technical reports*

35. Meisel, A., et al. (1976, May). *Morse Laboratory Data Analysis Report*. Technology Services Corporation. Not accessed; secondary via Bell. **Highest-value missing source.**
36. Keller, F. S., & Herbert, M. J. (1945). *Goodness of signal formation in sending international Morse code* (OSRD Report 5364, 23 July 1945; Publication Board No. 12152). PsycEXTRA DOI 10.1037/e424502004-001 (verified). Not accessed; catalogue entries only. [DOI](https://doi.org/10.1037/e424502004-001); [UNT Monthly Catalog entry](https://mocat.library.unt.edu/catalog/629-ch1295)
37. Evens, M. W., et al. (1960). MIT Lincoln Laboratory Report 54G-0022. Seen only as a citation in a 1964 *Nature* article (vol. 204, p. 103). Not accessed.

*Trade magazines*

38. Petit, R. C. (1971, Jan.). The Morse-A-Verter. *QST*, 30–35. Secondary, via Hagger.
39. Steber, G. R., & Reyer, S. E. (1977, Jan.). The Morse-A-Letter. *Popular Electronics*. Secondary, via Hagger.
40. Bloom, J. (KE3Z) (1990). A standard for Morse timing using the Farnsworth technique. *QEX*, pp. 8–9. A scanned PDF with no text layer was fetched; it could not be read. [ARRL PDF](https://www.arrl.org/files/file/Technology/x9004008.pdf)

*Hobbyist books and web pages*

41. Pierpont, W. G. (N0HFF). *The Art & Skill of Radio-Telegraphy* (2nd revised ed.). Web edition; chapters 9, 10, 15, 17, 26 and 31 read. [Contents](https://qsl.net/w5sf/n0hff_morse_article/contents.htm)
42. Hinson, G. (ZL2iFB). (2022). *The FOC Guide to Morse Code Proficiency* (v1.62). First Class CW Operators' Club. Read. [PDF](https://www.g4ifb.com/FOC_Guide_to_Morse_Code_Proficiency.pdf)
43. Proc, J. (VE3FAB). *Allied analysis of electronic transmissions in WWII (RFP and TINA)*. An edited version appeared in *AWA Review* 36 (2023). Read. [Web](https://jproc.ca/rrp/rfp_tina.html)

*Declassified agency article*

44. Stoffel, W. E. (n.d.). Chatter patterns: a last resort. NSA in-house technical journal, pp. 63–69. Unclassified release. Read. [Archived copy](https://webarchive.library.unt.edu/eot2008/20080916214816/http:/www.nsa.gov/public/pdf/chatter_patterns.pdf)

*Software and student project*

45. Hergli, M., et al. *Tiresias* (GitHub repository, INSAT Tunis; undated, 2026 footer). Read (README summary). [GitHub](https://github.com/Mayssam-Hergli/Tiresias)

**Calculations produced for this strand** (stdlib Python):

- `../calculations/10-hagger1979-table5-3-ratios.py` and `.out.txt`: derived ratios from Hagger's Table 5.3.
- `../calculations/10-tempo2026-per-recording-summary.py` and `.out.txt`: derived variance decomposition and rank correlations from the TEMPO per-recording CSV, plus theoretical jitter, threshold and LogNormal checks with stated assumptions.

**Datasets noted in passing** (strand 60 inventories them):

- TEMPO per-word arrays (r, ω, σ) and the per-recording CSV (MIT licence).
- The underlying Italian off-air CW archive and the "CFO net" recordings, which are not redistributed.
- Hagger's TAMUS, CTS and MEXFAC interval files: not public as far as found.
- TSC laboratory data and Howe's mark/space files: not public as far as found.
- The assistive groups' typing time series: not published as data as far as found.

### Inferences

- The quantitative core of current knowledge rests on four bodies of work:
  1. TSC 1976 as relayed by Bell 1977: segment-to-segment speed change, optimum-threshold error, and the non-parametric individuality of operators.
  2. Hagger 1979: the enormous between-tape spread of class-mean ratios in real HF manual traffic.
  3. Hindman & Cantley 2026: modern per-word ratio, speed and jitter distributions with key-style and speed contrasts.
  4. The Taiwanese assistive literature: an over-twofold character-to-character speed instability that defeated simple trackers.

  None of these is a dedicated, designed study of the human sending process with clean key-contact timing across many operators. Such a study, recording at the key or paddle contacts across a stratified operator population with repeated sessions, would fill most of the gaps listed here.

### Gaps

- **Identified but not accessed (paywall, 403, bot check, undigitised):**
  - Windle 1955; Keller & Herbert 1945.
  - Gold 1959 full text; Blair 1959 full text.
  - Guenther; Howe; TSC 1976.
  - DTIC ADA051001, ADA030083 and AD0786492 (titles unconfirmed).
  - Callway 1981 (McMaster).
  - The full texts of Hsieh, Luo & Mao 2000, Hsieh & Luo 1999 (both), Yang 2003 and the JMBE 2002 paper.
  - The NSA "Chatter Patterns" current host (403; the archived copy was read).
  - TNA HW 18/206.
  - Bloom 1990 (no OCR available).
- **Searched and not found:**
  - A study measuring the within-word dot–dash correlation.
  - Measured frequency of error signs or restarts.
  - Measured familiar-word versus call-sign or number timing.
  - Fatigue curves.
  - Measured Farnsworth-like spacing by slow senders.
  - Peer-reviewed modern fist biometrics.
  - Chinese-language operator-style ("手法") identification literature.
  - HST referee score data.
  - TINA accuracy or stability data.
- **Not searched (web-search budget exhausted):**
  - QST, QEX, CQ, RadCom and SPRAT articles measuring fists or keying.
  - Descriptions of the "Lake Erie" swing.
  - Amateur blog analyses of real-QSO timing statistics, such as the author of a Bayesian decoder based on Bell's thesis.
  - Cold War fist-identification histories beyond Stoffel.
  - German or Soviet intercept practice.

  A follow-up search session is warranted for these.
