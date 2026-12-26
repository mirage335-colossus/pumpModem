# Audit of notes 20 and 50 against their sources

26 December 2026 · independent check · the notes were not edited · no web
research, no code change

**What was checked.** Both notes were read in full against their sources.
For `20-terrain-buildings-and-the-body.md` the sources read were the whole
of BS and BE, BS script §2, BE script §1 to §3, §9 and §10, CALC
(`calc/README.md`) and the synthesis brief. Checked completely: the opening,
22 of the 23 tables cell by cell (the terms table of section 1 has no source
figures), sections 8 to 11, and the lists of sections 12 and 13 item by item
against BS §12 to §15 and BE §14 to §17. In sections 2 to 7 roughly 80
further figures in the prose were compared. All 9 figures marked "derived
here" and 6 other sums were recomputed. All 61 link targets resolve (file
and heading exist); about 50 of the roughly 110 section citations were read
against the section cited. For `50-hf-lf-and-terrestrial-paths.md` the
sources read were the whole of HT, blocks C to F, J and K of its script
output, CALC, the synthesis brief, the research brief (for the user's words
and the word lengths), and one paragraph of the earlier noise note that
section 7.4 says it checked. Checked completely: the opening, 19 of the 21
tables cell by cell (the terms table has no source figures; the table of
section 8 was sampled, 8 of 16 rows), sections 2 and 9 to 12, and the lists
of section 13 item by item against HT §13 to §15. In sections 3 to 7 roughly
70 further figures in the prose were compared. All 8 figures marked "derived
here" and about 15 other sums were recomputed, among them the Faraday,
troposcatter and fadeout-share figures that come from script blocks not
read (A, B, G, H, I). All 69 link targets resolve; about 40 of the roughly
85 section citations were read. Not checked: any external address, and
whether BS, BE or HT report their own sources correctly.

Two findings apply to both notes and are listed under each. The group-span
figures of 143 s to 1,024 s are caps, not spans (row 1 of the first table,
row 7 of the second). CALC section 5 limits the energy rule, which both
notes cite without that limit (row 5 of the first table, row 3 of the
second); the synthesis brief already records that notes 20 to 50 were
written before CALC section 5 existed.

Counts. Note 20: 20 findings (wrong 3, wrong reference 1, unsupported 1,
omission 2, label strengthened 5, condition dropped 6, unclear 2). Note 50:
16 findings (wrong 1, unsupported 1, label strengthened 1, condition dropped
6, omission 4, unclear 3).

## Note 20: terrain, buildings and the body

| # | Location | What the note says | What the source says | Severity | Suggested correction |
|---|---|---|---|---|---|
| 1 | §10.3 "The group spans in use today, 143 s to 1,024 s"; §10.1 "short against every group span", "below every group span", "longer than the 143 s and 287 s spans" | The group spans are 143 s to 1,024 s, and blocked events on foot (8 to 70 s mean) are below every one of them | Synthesis brief, scales table: group span is width × word, "up to" 143, 287, 573 or 1,024 s by profile. Correction 2: those four values are history-budget caps, and the lane cap is four to seven. Seven 5 s words span 35 s and seven 20 s words 140 s, which the note itself uses in §10.4 item 1. The mean city event on foot (41 to 70 s) is longer than a 35 s group; the once-in-a-hundred vehicle event (29 s) is not short against it | wrong | Call them the largest spans the profiles allow. Compare the events with 35 s and 140 s as well |
| 2 | §10.1 "Short against a word (tone to stripe)" … "the step at a doorway (0.7 to 5 s, 1 to 3 % of a 123 s word) and blocked events at vehicle speed (0.5 to 5 s mean, 2.5 to 29 s once in a hundred" | A doorway step and a vehicle's blocked events are short against a word | BS §11.1: a vehicle event is "a fraction of a word up to a whole word" for a 5 to 20 s word. BE §6.3: a 1.2 s step is 24 % of a 5 s word and a 4 s step 80 %; BE §17.9: short against every word duration "except the shortest". The 1 % and 3 % belong to 1.2 s and 4 s; 0.7 to 5 s is 0.6 to 4.1 % of 123 s | wrong | Place both under "comparable with a word" for 5 to 20 s words, or state the word length. Pair 1 to 3 % with 1.2 to 4 s |
| 3 | §7.1 "if that held, the timing would be several times slower"; §11 BE row 10, same words | A spacing of 0.35 to 0.45 m regardless of frequency would slow the timing given for 145.865 MHz, 435.640 MHz and HF | Carried from BE §17.10, where it is true only at the frequencies of that measurement (0.7 to 1.8 GHz; "two to five half-wavelengths"). Recomputed: 0.35 to 0.45 m is 0.34 to 0.44 of the half wavelength at 145.865 MHz (1.028 m), so the minima would come 2.3 to 2.9 times more often; at 435.640 MHz (0.344 m) it is 1.0 to 1.3, about the same; at HF it is many times faster. BE §7.1 also calls the figure a crest-to-trough spacing | wrong (inherited from BE) | State the direction per frequency, or drop the clause and list it as a doubt about BE |
| 4 | §10.4 item 2 "should be read as optimistic for a real path … The direction is this note's inference"; §12 "the direction in which a heavy tail changes CALC's figures is inferred" | A heavy tail makes CALC's delivery probabilities too high | CALC, "What these calculations do not establish": a long-tailed law of the same mean "lowers the probability of delivery where the average loss is inside the margin and raises it where the average loss is beyond it. Neither effect is computed here." CALC was changed after the note (file times 16:43 and 16:41) | unsupported | Give both directions as CALC states them |
| 5 | §10.4 "The energy arithmetic agrees" … "95 % 13 dB" … "proves the same rule"; §11 row N6 | CALC §1 proves that a loss of 95 % of a word costs 13 dB, subject to two noise conditions | CALC §1.2 condition 6 and §5 (added later): the surviving tones must still tell the words apart. With 96 tones and 95 % lost, five remain: separation loss 2.2 dB at the median and 4.0 dB in one case in ten, ambiguity 4.3 × 10⁻⁴. With 32 tones and 95 % lost, 69 % of cases are ambiguous. BE §12 item 3 itself says the arithmetic "is only a statement about energy" | omission | Add condition 6 and the §5 figures beside the 13 dB example |
| 6 | §10.3 "with a margin below 4 dB a long span may worsen reception, and that above 7 dB it can strongly improve it" | The ETSI statements on pedestrians and on margin | BS §5.3 also gives the reason (a long span "spreads short errors over a long time"), the result `[simulated]` that with about 10 s of interleaving in the intermediate-tree-shadow channel the receiver class with the long interleaver met the target in 86 to 100 % of cases and the class without it could not reach 90 %, and the statement that pedestrian reception is characterised by slow, deep fades (clause 11.2.1). None of the three is in the note | omission | Add the simulated result and the stated reason |
| 7 | §2.3 "3.72 m once in a hundred `[standard, from measurements]`" | The 1 % fade length is a standard's figure | BS §4.3: the lognormal parameters are `[standard]`; 3.72 m is in the table headed `[derived]` | label strengthened | Label 3.72 m `[derived]` from the fitted law |
| 8 | §6.2 table "quartiles 36.5, 42.5, 58.9" and "32.9, 38.6, 48.2", `[measured]` | Quartiles of the NIST walk medians are measured | BE §3.2: `[derived from measured]`, across the walks recorded in the review | label strengthened | Use the review's label |
| 9 | §8 row "Entering a large building", "Step, then a ramp of 0.5 to 4 dB per metre for tens of seconds to minutes", label "`[measured]` at the frequencies" | The time course carries the row's `[measured]` label | BE §6.3: all three parts of the time course are `[review inference]` from spatial data; none is a measured time series. The row above ("Entering a house") says so; this row does not | label strengthened | Add "time course `[review inference]`" to the label cell |
| 10 | §6.1 "the three house sets nearest in frequency put 9 to 15 %" | Three measured house sets give the shares beyond 13, 10 and 3 dB | BE script §2: the three rows are one planning value of the Report (9.0 dB, 3.0 dB, up to 200 MHz, `[standard]`) and two measured sets (United Kingdom houses at UHF; Germany at 220 MHz). The 9 % and the 98 % come from the planning value | label strengthened (inherited from BE §12 item 2) | Say "two measured sets and the Report's planning value" |
| 11 | §5 lead "a margin between about 5 and 13 dB buys almost nothing in a city street" | Stated as fact in the bold lead | BS §6.3: the terrace is `[modelled from measured images, 1.5 GHz]`, and the handbook says a larger margin "may" bring no return until 13 dB is passed. §5.2 of the note has both | label strengthened | Put "in the model fitted to street photographs" in the lead |
| 12 | §5.3 "they turn 11.0 dB at 1.5 GHz into 5.9 or 3.8 dB" | A tree loss of 11.0 dB | BS §9.3: the roadside-tree fade exceeded for 10 % of distance at 30° elevation | condition dropped | Add the percentile and the elevation |
| 13 | §4.6 "13.5 dB when blocked and 4 dB when clear"; "Measured: only skylines at four flat sites" | A blocked level of 13.5 dB at 1 % | BS §7.2: the instrument's measurable fade range was about 15 dB, so 13.5 dB lies near its ceiling. The street photographs of five Japanese cities (§4.2 of the note, BS §6.2) are also measured skylines | condition dropped | Add the fade range; name the Japanese set |
| 14 | §6.3 "a slight decrease" (balloon, 1.4 to 5.8 GHz) | Loss fell slightly with elevation | BE §4.3: "except at the lowest frequency" | condition dropped | Add the exception |
| 15 | §9 (a) row "Carrying position, near 150 / 450 MHz" … "bent over: down to −28 dB" | −28 dB near 150 or 450 MHz | BE §8 and the note's own §7.2: a backpack antenna at 250 to 300 MHz, second-hand | condition dropped | Give the frequency in the cell |
| 16 | §7.1 "fades of 30 dB or more below the mean are common"; "Minima lie about half a wavelength apart `[standard]`" | Both are given for walking indoors | BE §7.1: P.1406-2 says this "of multipath in the mobile environment", and that minima are "at least" half a wavelength apart. "About every half wavelength" is Turkmani and de Toledo. Note 50 §6 quotes "at least" | condition dropped | Say "mobile environment" and "at least" for the standard |
| 17 | §6.5 "In the NIST walks at 162 MHz the level fell 15 to 30 dB within about 50 to 100 samples" | One figure for the walks | BE §6.2: the office at 162 MHz fell to 25 to 30 dB below the reference, from 5 dB below it, within about 50 samples; the apartment building, at 162 to 439 MHz, fell 15 to 25 dB within about 100 samples | condition dropped | Give the two buildings separately |
| 18 | §4.5 "Limits ([BS §8.5][bs-8])"; link `[bs-5]`; §4.2 last paragraph "([BS §7.3][bs-7])" | Section citations | The caveat on obstacles 100 m away or nearer is in BS §8.3, not §8.5. `[bs-5]` points at BS §5.1 and is used for §5.2 and §5.4. The 236 photographs and their blocked shares are BS §6.2; only the weighting is §7.3 | wrong (reference) | Correct the three citations |
| 19 | §2.1 "the path changes state about once or twice a minute"; opening, §8, §9 "about 1 to 5 s" against §6.5, §10.1 "0.7 to 5 s" | Own arithmetic without the "derived here" mark; one quantity with two ranges | Not in BS. It follows from the note's own cycle length (88 to 101 m at 1.0 m/s). BE §6.3 gives 0.7 s to 5 s | unclear | Mark the first "derived here"; use one range |
| 20 | Opening and §10 | "Word", "blocked event" and "margin" are used in the opening before section 1 defines them. Not defined anywhere: "even spreading", "narrower layout", "slow rows", "cell of its table" (CALC terms, §10.3 and §10.4), "first-order statistics" (§10.3), "Rice factor" (§12). Not expanded: DLR, ICO, TETRA, Ofcom (§13) | Synthesis brief rule 8 | unclear | Define or expand at first use |

Design proposals: none found. §10 restates the reviews' inferences and
marks them as such.

## Note 50: HF, LF and terrestrial paths

| # | Location | What the note says | What the source says | Severity | Suggested correction |
|---|---|---|---|---|---|
| 1 | §11.3 "At 0.01 Hz no span of the layout holds it"; "more than every word except the 1,024 s one" | No span of the layout reaches 6,360 s (1 dB) and only the 1,024 s word reaches 840 s (3 dB) | Synthesis brief, scales table: word lengths are 5 s, 20 s, 123 s, 1,024 s and hours. The research brief places words of hours to days on extreme HF paths, as row 18 of the note says. 6,360 s is 1.8 hours | wrong | Say "no span up to 1,024 s"; a word of about 1.8 hours or more would hold it |
| 2 | §10 (b) moderate "A flare anomaly of 40 to 49 min"; §11.2 "The losses found there (night nulls of tens of minutes, a terminator minimum of about an hour, a flare anomaly of 40 to 49 minutes)" | A flare anomaly is a loss of 40 to 49 minutes, found below 9 kHz | HT §6.4 and §9.2: the 500 events are sudden phase anomalies at 10.2 kHz; the row's depth is "amplitude −6 to +2 in one example; mainly phase" (the example is at 5.17 kHz). The terminator minima are plot readings at 10.2 to 13.6 kHz on paths of 9,000 to 10,000 km (the note's own §4.2). Below 9 kHz the review has one 168 km path at 5.17 kHz: the night nulls, a sunrise minimum of at least 20 dB with no stated length, and the one amplitude example (HT §6.2 to §6.4). HT §6.5 applies the three items to words of hours as an inference | condition dropped | Keep "mainly phase; amplitude −6 to +2 dB in one example" with the 40 to 49 minutes, and the frequencies with each item |
| 3 | §2.1 "a margin of `M` dB covers every pattern of loss that leaves at least `10^(−M/10)` of a word's energy"; §11.5 "What the calculations exclude" | The energy rule holds for every pattern; three exclusions are listed | CALC §1.2 has six conditions. Condition 6 and §5 (added later): the surviving tones must still tell the words apart. With 96 tones and 95 % lost the separation loss is 2.2 dB at the median and ambiguity is 4.3 × 10⁻⁴; with 32 tones, 69 % ambiguous. Conditions 3 and 4 (equal-weight scorer, known timing) appear only in §13 of the note | omission | Add condition 6 with the §5 figures to §2.1, §2.5 and §11.5 |
| 4 | §10 "keeps their labels"; column head "(b) LF or VLF link" | The cells keep the labels of the rows they draw on | No cell carries a label. Lost with them: the focusing depth of 20 to 30 dB is for single modes and second-hand from a search summary (HT §3.3); "about 1.5 h at 432 MHz" is `[derived]` from one measured evening; the night nulls of 10 to 40 dB are `[operator report]` read from a plot; "13 to 39 min on average" is `[modelled]`, abstract only. Column (b) also holds MF figures (539 kHz, the MF day and night step) | condition dropped | Put the label and the basis in each cell, or drop the claim. Head the column "LF, MF or VLF" |
| 5 | §4 lead "The only measured distribution of fade lengths found in this pass is here" … "1% last longer than 8 to 10 minutes" | A measured distribution, the only one in the pass | HT §6.1: a gamma law fitted by the Recommendation to two years of records, `[standard]` from `[measured]`; the mean and the 10 %, 1 % and 0.1 % points are `[derived]` from it (the note's own row 20). "In this pass": BS §4.3 and §4.4 of the same pass give fade and event lengths fitted to measurements at 1.5 to 2.2 GHz | label strengthened | "The only distribution of fade lengths taken from measurement in this review"; label the 1 % point `[derived]` |
| 6 | §8 row "LF and MF night fading", "Steady within the night hours measured" | The process is steady during those hours | Not in HT. HT §6.1 gives a range of hourly counts (1.5 to 2.6 between 18 h and 03 h) and hourly medians that vary from night to night with a semi-interdecile range of 3.5 to 9 dB | unsupported | Mark it as this note's reading, or replace it with the two ranges |
| 7 | §11.3 "less than every group-span limit"; "more than three of the four group-span limits" | The spans a margin needs are set against the four limits | Synthesis brief: the limits are caps on width × word, with at most seven words. Seven 5 s words span 35 s, which is less than the 84 s that 3 dB needs at 0.1 Hz; seven 20 s words span 140 s | unclear | Add the spans reached at width seven (35 s, 140 s) beside the caps |
| 8 | §11.2 "the 4.8-minute beat null"; §3.2 table rows "1.3 s", "4.7 s, 7.2 s" | A beat null of 4.8 minutes is listed among the losses | HT §2.4: 4.8 minutes is for equal rays at the 2,000 s period of the E mode against one-hop F. For that pair the measured ratio is 6 dB, the null is 7.0 dB deep and never reaches −10 dB (the note's own §3.2 text). The three table values are from HT script block K, not HT §2.4 as cited | condition dropped | Add "if the rays were equal" in §11.2; cite block K for the table |
| 9 | §5.1 "events that begin after local sunset and last 30 minutes to hours `[documentation]`"; "The half hour in the table is for an antenna 10 m above flat ground"; §6 "a walker covers in 12 minutes", table rows "walking" | Scintillation events on these paths; a ground-lobe half hour; walking figures | HT §7.1: the handbook is "writing of satellite paths in general" and gives 0.1 to 1 Hz. The half hour is for horizontal polarization at 144 MHz with the Moon near the horizon at latitude 45°. HT §8: walking is 1.4 m/s | condition dropped | Add the three conditions |
| 10 | §9 class B "(2 to 19 s on average, 1% four times longer)"; class C; §11.4 point 5 and "In every case … from about a tenth"; §4 lead "the fade rates quoted for the same paths" | Shortened versions of HT §12.1 to §12.3 and §16 item 2 | HT §12.1: "at −10 dB"; class C also says "the statistics of the first half of a message do not describe the second half". HT §12.3 item 5 opens with onsets that remove everything after a moment and openings that supply only a beginning or a middle. HT §12.2: "up to all of it" for 10 s and "a fifth to all" for 17 minutes. HT §16 item 2: the 10 to 30 fades an hour are for night sky-wave modes in general, in the same Recommendation, not for the two measured paths | condition dropped | Restore the four conditions |
| 11 | §11.5 "An unmixed regular layout loses every tone of some word" | CALC §2 agrees with point 3 | CALC §2 adds: "The present mixed order never lost a word in these cases", and that a mixed order costs the worst of 64 words 3.10 dB where the average loss is 1.76 dB | condition dropped | Add that the present order is mixed and what CALC found for it |
| 12 | §3.4 "Short-wave fadeout" | Mean and 90th-percentile durations by class | HT §4.1 also records a typical event of 10 to 20 minutes of blackout plus about 40 minutes of recovery, with 3 % longer than 90 minutes (earlier note) | omission | Add the sentence |
| 13 | §4.1 "does not give the depth of the lower decile for these links" | Only the 3 dB law within the hour is given | HT §6.1: hourly medians vary from night to night with a semi-interdecile range of 3.5 to 9 dB `[standard]` | omission | Add the night-to-night range |
| 14 | §13 "two related papers to which access was refused" | Two unnamed papers | HT §15 names them: the AGARD paper ADP006284, and Pantjiaros, Wylie, Brown, Gott and Laycock, "Extended UK models for high frequency spectral occupancy", 1998, doi:10.1049/ip-com:19981711 (coordinator's note) | omission | Name both |
| 15 | §13 "second-hand from an abstract" against §3.3 "second-hand from a search summary" | Two descriptions of how the 20 to 30 dB was read | HT §3.3: from a search summary; "the abstract page did not open". HT §13 says "from an abstract". The note carries both | unclear (inherited from HT) | Use the §3.3 wording in both places |
| 16 | Opening, §2.2, §3.1, §12 | "Reciprocal Doppler spreads" and "word" are used in the opening before section 1. Not defined: "independent looks", "second moment", "Lorentzian", "test point" (§2.2, §3.1), "near-vertical incidence" (§3.4), "libration" (§5.1), "lane cap", "history budget" (§12 row 16). Not expanded: NBS, CCIR, NOAA, NTIA, ARRL | Synthesis brief rule 8 | unclear | Define or expand at first use |

Design proposals: none made by the note. Three sentences that name remedies
are carried from HT §12.1 and §12.3 and attributed to the review ("Only
spreading across words, or a code across words, can average it"; "The
remedies in the literature are …"; "Regular losses argue against regular
placement").

## Checked and found correct

Note 20:

- No depth or duration is presented as measured at 145 or 435 MHz. Every
  on-foot duration is marked as converted from road measurements, with the
  frequency, and labelled `[derived]`.
- Opening: 8 to 70 s on average and 0.7 to 7 minutes once in a hundred on
  foot (BS §4.4, §7.1); 12 to 17 % of blocked distance in events longer than
  300 m (BS §4.4, §10.3); 25 to 38 % of an overhead pass below a 10° mask
  (BS §8.2); 17.5 to 73.1 dB walk medians (BE §3.2).
- §2.1 table of the 2019 model, all 11 rows, and the exponential comparison
  of §3 (recomputed: 0.072, 0.0054, 0.016, 0.0005, 0.0002).
- §6.1: 9 to 15 %, 34 to 40 % and 86 to 98 % of house positions beyond 13,
  10 and 3 dB (BE script §2). §6.2: 19 of 23 and 18 of 22 walk medians over
  30 dB.
- §9: every cell of the three moderate, severe and worst tables, including
  the combined sums (BE script §10).
- §10.4 items 1 and 6 (recomputed: cycles of 99, 88 and 101 m; 4.9 to 5.6,
  1.4 to 1.6 and 0.35 to 0.40 cycles on foot; 1.2 and 2.1 dB).
- §11: all 17 items of BS §15 and all 12 of BE §17 are carried. The note's
  own rows N7, N8 and N14 recompute correctly (0.12° per second; 0.15;
  19 to 23 dB).

Note 50:

- Every HF fade length is presented as a model result. The opening's "no
  measured distribution" and "parts of three selected intervals" match HT
  §1.3 and §2.5.
- §2.3 and §2.4: every cell against HT script blocks C and D, including the
  0.5 Hz column (block D) and the simulated spans of about 2.1, 0.8 and 0.4
  (HT §2.3). The 0.44 dB difference at the 0.1 % level is right.
- §3.5, §4.3, §5.5, §6 and §7.4: row for row with HT §9.1 to §9.5; the two
  added rows are marked.
- "1 % four times longer" holds at −10 dB as well as for deep fades: in the
  simulation 2.65 % of −10 dB fades exceed three times the average and
  0.23 % exceed five times (block C), which puts the 1 % point near 3.8.
- §4.1 and row 20: 7.3 to 12.9 % is the script's figure (block F).
- §7.4, last paragraph: the survey swept once a minute, as the earlier noise
  note records.
- §11.1 reproduces the scales table of the synthesis brief. Correction 5
  (3 dB planner default, 13 dB satellite panel) is applied. Rows 16 to 19
  are correct, including row 18 on "hours to days".
- §12: all 15 items of HT §16 are carried.
- Recomputed: 7.6; 130 word lengths (11 min, 43 min, 4.4 h, 37 h); 840, 84,
  8.4 s and 6,360, 636, 64 s; 11.7 % and 6 %; 0.62 % and 1.2 %; the Faraday
  figures (50 min; 25, 10 and 5.7 min; 7.5 h; 92 min); the troposcatter
  scaling to 50, 145 and 432 MHz; 19 and 26 dB at dusk and dawn.

## Seen in passing, outside the two notes

- CALC, "What these calculations do not establish", cites "note 20,
  section 11" for long-tailed blockage durations. The tail is in note 20
  section 3, and CALC is read against it in section 10.4.
- HT §12 and §6.5 cite the research brief for words of "hours to days" below
  9 kHz. The research brief gives that for extreme HF paths (note 50 row 18
  records this).
