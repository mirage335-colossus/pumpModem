# Audit of notes 30 and 40 against their sources

26 December 2026 · independent check · the notes were not edited · no web
research, no code change

**What was checked.** Both notes were read in full against their sources.
For `30-vegetation-wind-and-walking.md` the sources read were the whole of
VW and its script output, CALC (`calc/README.md`) and the synthesis brief.
Checked completely: the opening, all 16 tables cell by cell, sections 9 to
12, and the lists of sections 13 and 14 item by item against VW §11, §12
and §14. In sections 2 to 8 about 150 further figures in the prose were
compared, and 14 sums were recomputed. All 69 link targets were resolved
(file and heading exist) and the roughly 80 section citations were read
against the section cited. For `40-satellite-paths.md` the sources read
were the whole of SP and its script output, the MEAS note and
`fade_record.out.txt`, RC §4 and §8 (with RC §2.3 and §2.6 for the layout
facts), the cited sections of the earlier satellite note, the 24 December
measurement note it cites, CALC with Table E of
`calc/layout_retained_energy.out.txt`, and the synthesis brief. Checked
completely: the opening, all 15 tables cell by cell, sections 11 to 15. In
sections 2 to 10 about 180 further figures were compared and about 30 sums
recomputed. All 85 link targets were resolved for local files and headings,
and the roughly 55 section citations were read. Not checked: any external
address, and whether VW, SP, RC or MEAS report their own sources correctly.

Severity words: *wrong*, *unsupported*, *label strengthened*, *condition
dropped*, *omission*, *unclear*. "Derived by the checker" marks arithmetic
done for this audit.

## Note 30, vegetation, wind and walking

| # | Location | What the note says | What the source says | Severity | Suggested correction |
| ---: | --- | --- | --- | --- | --- |
| 30-1 | §11 item 1, "Fades inside a long tone are where that applies" | The more-than-proportional cost of a partial loss (6.02 dB for half an interval) applies to a fade inside a long tone | CALC §1.2 condition 1 concerns "each interval the receiver integrates coherently". RC §2.3: the base look is 16 ms, or 32 ms on the 31.25 Hz lattice. RC §2.6 and MEAS §2.6: the flown 1.28 s tone is 40 looks, "3,840 energies per word". A fade of 0.1 to 0.6 s covers 3 to 19 looks of 32 ms (derived by the checker) | unsupported | Say the condition applies inside one coherent look, or inside a coherent window where that branch is used. Give the look length. A fade longer than a look costs its share |
| 30-2 | §7 table, rows "0.25 to 1 degree" and "1 to 2 degrees", scaled columns | 0.15–0.58 and 0.14–0.42 dB at 435.5 MHz, 0.08–0.31 and 0.07–0.22 dB at 145.9 MHz, by a law "the source confirms between 0.4 and 7.3 GHz" | VW §8.2: the data agree with the 7/12 law "above 2 to 3 degrees; below that 'strong scintillation occurred' with multipath". VW §8.3 scales the 2–4.5 degree row only. The two lower rows exist in script §12 alone, where the lowest is marked "ground multipath too" | condition dropped | Mark both rows "law not confirmed at this elevation", or leave them unscaled |
| 30-3 | §3, caption under the wind table: "K and rate are `[measured]`" | K of 17.8 and 12.1 dB, with rates of 1.45 and 1.76 Hz, are measured | VW §5.2: measured are the mean K (31.4, 19.3 dB), its spread between sites (6.8, 7.2 dB) and the mean rate. The "standard deviations worse" rows are the mean less one or two spreads, `[derived from the measured K]`. No such site is reported, and the mean rate is assigned to it | label strengthened | "Mean K, spread and mean rate `[measured]`; the two 'worse' rows are constructed from them" |
| 30-4 | §11, table "Where the losses of this note fall" and the list after it | No entry for a station that stands still in a multipath null | VW §10 item 8: "Standing still is not safe. A stationary handheld station in a multipath null stays there; only wind, the walker or the satellite's motion ends the fade" `[review inference]`. The note has this in §4.1 only | omission | Add the case to §11: depth by the Rayleigh shares, duration unbounded while nothing moves, so it can outlast a message |
| 30-5 | Opening; §5 lead; §9 row "One tree"; §10(c) "Time behind one crown" | 5 to 8 s walking against 50 to 570 s standing | VW §7.4: the walker's time is for a crown 8 m across. The standing time is for a 5 m crown 10 to 20 m away. The note's own item 20 says 5 m | condition dropped | State both sizes wherever the two times are set side by side |
| 30-6 | §13, last "Also not found" bullet; §14 question 10 | The assumed 0.05–0.3 degrees per second could not be checked; a text search of SP found no angular rate | SP §2.3 gives seconds from rise to each mask angle. At 1,340 km, overhead: 88 s to 5°, 164 s to 10°, 285 s to 20°, 374 s to 30°, which is 0.066 to 0.11 degrees per second. At 500 km, 20° to 30° takes 45 s: 0.22 degrees per second (both derived by the checker). SP §6.2: the line of sight turns 3–7° in 20 s against the field shell `[measured]` | omission | Report the check from SP §2.3. It supports the range at low and middle elevation for RS-44's height. Limit "50 to 570 s" to that height; lower satellites turn faster near the zenith |
| 30-7 | Opening, third bullet | "about 0.8 s at 145 MHz, 0.3 s at 435 MHz and 8.5 s at 14 MHz" | VW opening and §7.2: the same figures "at 1.25 m/s"; each is the time to walk half a wavelength | condition dropped | Add the speed |
| 30-8 | §3, second experiment: "No rate or duration was reported"; table cells "not reported" | The paper reported none | VW §5.3: "Not available from the text read", a third-party reproduction whose Tables I to III were illegible; the sampling "would have supported them" | condition dropped | "Not available in the text read" |
| 30-9 | §2, "Why it stops": "The ceiling is on the excess loss, not on the total" | Stated as fact, with the 100 MHz fourth-power law as its support | VW §2.2 defines the ceiling for excess attenuation. VW §3.1 reports the fourth-power law as a consequence of the lateral wave. The review does not draw the contrast | unsupported | Mark the sentence as this note's reading |
| 30-10 | §9 row "Tree shadows along a route", last column; §10(b) row "One tree shadow" | "Lengths `[measured]`"; the median, 10 % and 1 % lengths stand under moderate, severe and worst | VW §7.3: the lognormal median and spread are `[measured]`; the 10 %, 1 % and 0.1 % lengths are `[derived, script section 11]`, as the note's §4.2 says. VW §9 uses 5.9 % and 36 % of distance for moderate and severe, not quantiles of one distribution | label strengthened | "Median `[measured]`; other lengths `[derived from the fit]`". Say that this row uses quantiles and departs from the §1 convention |
| 30-11 | §11 loss table, row "The same if lengths scale with wavelength" | 31 s and 77 s fall at "Stripe to a word of 5 to 20 s" | Both exceed a 20 s word. They are 0.25 and 0.63 of a 122.88 s word (derived by the checker) | wrong | "Stripe to a share of a 123 s word" |
| 30-12 | §11 item 2: "About one tone long: ... and walking at HF" | Walking fades at HF are about one tone long, and the scattered-loss bound applies | The note's own table gives 2 to 6 s, "several long tones, up to a stripe". VW §10 item 3: "At HF a walker's multipath fade is as long as a short word". CALC §4.1: the bound is for stripes with an independently drawn order and a loss that does not depend on the placement | unclear | Keep HF in item 3 only. Add the two conditions of the bound |
| 30-13 | §11 loss table, three rows "Walking multipath" | 0.07–0.2 s, 0.2–0.6 s and 2–6 s, with no label | VW §7.2 and §9: `[derived]` mean fade lengths at the 10 dB and 3 dB thresholds, a Rayleigh field assumed, 1.25 m/s. Nothing measured | condition dropped | Add the label and the three conditions under the table |
| 30-14 | §5, "A formula for woodland on a slant path" | 5.4 and 3.9 dB at 145.9 MHz, 8.3 and 6.0 dB at 435.5 MHz, for a 10 m layer | VW §2.4: one fit, to pine woodland in Austria. Depth enters as a fourth root, so the formula "predicts several decibels even for a few metres" and "should not be read as a per-metre law" | condition dropped | Add both |
| 30-15 | §3 caption: "The sources give mean fade lengths only, no distribution" | The durations rest on formulas alone | VW §5.2: the paper checked the formulas against its records and plots measured mean fade duration; the 850 MHz site at 1,555 m is "a good match" | omission | Add that the formula was checked at that site |
| 30-16 | §3 lead, citation "VW §5.2, §5.3, §5.6" | These sections carry the 31 % of records | The 69 % behind it is in VW §5.7, Table II | wrong | Add §5.7 |
| 30-17 | Clarity | "K factor" is used in the opening before §1 defines it. "Word", "tone", "stripe", "group", "margin", "the satellite panel", "the planner" and "the energy rule" are used in §11 and never defined in the note. "Lognormal", "power law" and "sky wave" are not explained. §9, "Past 5 dB; past 10 dB for 2 % or 14 % of distance", cannot be followed without §4.2 | — | unclear | Define the modem terms in a sentence each at the head of §11. Gloss the others on first use |
| 30-18 | §7, last paragraph: "At HF the troposphere does not matter to fading; the ionosphere does, and belongs to another review" | No figure for the ionosphere at any band | VW §8.4 gives the contrast in figures: P.618-14 Table 2, mid-latitude ionospheric fade depths exceeded for 0.1 % of the time, "25 dB at 100 MHz, 6.2 dB at 200 MHz and 1 dB at 500 MHz" `[standard]`. Note 40 of this pass does not carry them either; the earlier satellite note has them (11.7 dB at 145.9 MHz, interpolated, read "as an order of magnitude") | omission | Carry the three figures with their label, or point to the earlier satellite note. They show that at 145 MHz, not only at HF, the ionosphere outweighs the tenth of a decibel this section finds |
| 30-19 | §4.1, walking table | Time to walk half a wavelength only | VW §7.1 and §7.2: samples are independent 0.8 wavelength apart and the local mean is an average over about 40 wavelengths `[standard]`; at 1.25 m/s that is 1.3 s and 66 s at 145.9 MHz, 0.44 s and 22 s at 435.5 MHz, 13.6 s and 680 s at 14.1 MHz `[derived]` | omission | Add the two columns. They are the times after which a walker's fade is independent of the last, and over which multipath averages out and shadowing remains |

Design proposals in note 30: none found. Section references other than
30-16: clean. Statements about the modem other than 30-1: consistent with
the corrections and the scales table.

## Note 40, satellite paths

| # | Location | What the note says | What the source says | Severity | Suggested correction |
| ---: | --- | --- | --- | --- | --- |
| 40-1 | §8 title and lead: "Near the horizon the ground, the site and the troposphere add slow fades ... site suppressions of minutes tied to direction" | The site suppressions are a low-elevation effect | SP §3.1: they "cluster at azimuths of 40–100° and 300–340° with elevation above about 17°"; recorded with a tracking Yagi | wrong | Take the site suppressions out of the low-elevation frame and give the elevation |
| 40-2 | §8 "Troposphere"; §11 row "Troposphere below 2–5°" | 1–10 dB rms below 2°, "the two bands not separated" | SP §5.2 continues: at 401 MHz "the slow fluctuations below 1° were mainly interference from ground reflections"; the figures it gives by band are at 7.3 GHz (11 dB peak to peak at 2°, 3 dB at 3°). Note 30 §7, from VW §8.2 (the same report, read as a scan), gives the 400 MHz five-minute rms as 0.14–0.55 dB at 0.25–1°, 0.13–0.4 dB at 1–2° and 0.2 dB or less above 2° | omission | Carry SP's two further bullets, cite note 30 §7, and list the disagreement in §15. The 1–10 dB figure should not stand as a depth near 435 MHz |
| 40-3 | §5 lead; §2 "Differs (2)"; §12 column "Severe" | "RS-44's losses last tens of seconds and are at least 12–21 dB deep at the bottom", with no label | SP §3.4, "Reading the three together `[review inference]`": two operator accounts (one with figures, "no interval, no instrument") and one uncalibrated 143 s series. The note's own §6 finds no loss below the floor of 10 s or more at New Mexico on 26 December | label strengthened | Add `[review inference; two accounts, one recorded pass]` and "in those sources" |
| 40-4 | §11 row "RS-44 with its attached stage", duration cell | "about 60 s at two receivers `[measured; one pass]`", beside depths of "about 20 dB" and "at least 14.6 and 21.2 dB" | MEAS §2.3: in that dip New Mexico's block medians were 16.0, 15.6 and 14.5 dB, against 20 to 22 dB in the blocks before, and the tone was found in 32 of 48 slots. "The measurement cannot separate uplink obstruction, satellite attitude and transponder loading" | condition dropped | Give the dip its own depth (about 5 dB in New Mexico's medians; under the floor at New York) and say its cause is unknown, or move it to the 26 December row |
| 40-5 | Opening: "occur only inside disturbed regions that a pass crosses in under a minute to about seven minutes" | Seven minutes is the upper end | SP §6.2: "a station under the disturbed region sees it for the whole pass". SP §6.3 and §7 item 5: a pass may lie inside one equatorial bubble from horizon to horizon. The note's own §9 lead says so | condition dropped | Add "or for the whole pass beneath the auroral region or inside an equatorial patch" |
| 40-6 | §13 item 3: "half at 3 dB, 95 % at 13 dB, on stated conditions ([CALC §1])" | Reads as leaving half, or 95 % | CALC §1.1: a margin covers a loss of "any half for 3 dB ... any 95 % for 13 dB". CALC §1.2 condition 6 and §5.3, added late in the pass: with 96 tones per word a 95 % loss leaves five tones; the separation loss is 2.2 dB at the median and 4.0 dB in one case in ten, and 4.3 × 10⁻⁴ of cases are ambiguous. "At a 13 dB loss a word of few tones is not protected by its energy" | condition dropped | Write "a loss of half at 3 dB, of 95 % at 13 dB". Add condition 6 for the 96-tone word flown on 26 December |
| 40-7 | §13 item 1 | "Scintillation fades and a fast tumble are the only losses much shorter than a 5 s word, and a word of seconds holds tens to hundreds of independent fades" | SP §9 item 6 says this of scintillation inside a patch only. Fast-tumble nulls come every 1–2.5 s (SP §3.3): two to five in a 5 s word. The earlier note says "several" | unsupported | Limit "tens to hundreds" to scintillation |
| 40-8 | §9, auroral paragraph | The enhancement of "no more than 10 s ... in the one pass examined in detail" is cited to Basu et al. 1981 | SP §6.2 gives it under Fremouw, Lansinger and Miller 1981 (Poker Flat). Basu et al. 1981 gives where the enhancement lies and a worst-case phase of about 20 rad | wrong | Cite Fremouw et al. 1981 |
| 40-9 | §11 row "RS-44, 26 December", column "Share of time lost" | Tone not found in 21 of 345 slots at one receiver and 196 of 345 at the other | MEAS §2.2 and §2.4: New York's all-slot figures "are upper figures for the path", because 32 of 288 slots in words 2 to 4 lay above its audio passband. Inside the passband 100 of 238 were not found. MEAS §6: a slot without a found tone "has between nothing and about 14 dB". MEAS §2.2: many misses are "a tone a few dB under the floor, not a total loss" | condition dropped | Head the cell "tone not found above a 14 dB floor". Give 100 of 238 for words 2 to 4 and 56 of 57 for word 1 |
| 40-10 | §6 | Absent | MEAS §5: "The New York counts moved by up to 23 slots per word" when the noise reference was corrected, "which shows how close that signal sat to the detection floor". MEAS §2.3: the two receivers' strengths correlate at 0.46 over 137 common slots | omission | Add both. The first bears on every New York count in the table |
| 40-11 | §7 "The gate"; §11 row "Gate" | "Described as regular"; only the 2 s on, 5 s off cycle | SP §3.5: an operator report cited in the repository "describes an opening of about 6 s followed by minutes without service, which need not be the same state" `[operator report; second-hand]`. The live list "calls the transponder intermittent" | omission | Add it. It is the one account of TO-108 that is not a regular gate |
| 40-12 | §4 lead; opening, "fade with periods from 1 s to 1.5 minutes" | "A turning satellite fades with a period that runs from 1 s to 20 minutes across the satellites documented" | SP §3.2: these are documented spin states and "No amplitude record accompanies any of them". 1 s is a null spacing (half of a 2 s turn); 20 minutes is a turn, with nulls 600 s apart. Fading was recorded only in the 437 MHz set, at 20 s to 1.5 minutes. The earlier note gives AO-7 a circular antenna | label strengthened | "Documented turns last 2 s to 20 minutes; by the law nulls come 1 s to 10 minutes apart `[derived]`. Fading was recorded for periods of 20 s to 1.5 minutes only" |
| 40-13 | §3: "One outside table for a 530 km satellite ..." | An outside cross-check; "the percentage is worked out from the source's table" | SP §2.2: the table was "probably computed from the orbit", and the percentage was "worked out by the fetch tool, not stated by the paper" | condition dropped | Say it is probably a computed table, not a measurement |
| 40-14 | §8: "Its source moved about 1.75° per hour" | Stated as fact | SP §5.2: `[review inference; rate computed by the fetch tool from the report's beam-width statement]` | label strengthened | Restore the label |
| 40-15 | §9 "Faraday nulls"; §11 row | Null spacing of 25–506 s; "Circular polarisation at either end removes them" | Earlier note, Faraday section: `[derived]`, "an upper bound", for 50° magnetic latitude and an overhead pass in the magnetic meridian; "The content values are illustrative". Omnidirectional "circular" antennas are nearly linear at the horizon, "so nulls return on low passes" `[review inference]` | condition dropped | Add the three conditions |
| 40-16 | §11 rows "Equatorial patch" and "Single scintillation fades"; §12 "Worst" | "Saturated at 145 MHz (note 40)"; "0.05–0.08 s below −3 dB `[measured; one pass]`" | Earlier note, compound case 2: "Saturated VHF fading on most evenings `[standard; measured, GEO]`", that is on geostationary paths. SP §6.1: 0.05 and 0.08 s are mean times, at 150 and 400 MHz | condition dropped | Add the label and "geostationary paths"; add "mean" and the two frequencies |
| 40-17 | §12 tier table | RS-44 stands under "Severe" only. Other users, single fades and the brief enhancement have no entry | SP §8: RS-44 "Severe to worst"; gain sharing "Moderate to severe"; single scintillation fades "Moderate within a patch"; localized enhancement "Moderate" | omission | Add the four |
| 40-18 | §15 "Disagreements between sources that remain open" | Five items | SP §15 has two more. The Swarm paper names precipitation and cloud as causes and offers no measurement that separates them. Zhao et al. describe 60 passes over ten months where a search summary says 90 days | omission | Add both, or say the list is a selection |
| 40-19 | §5, 24 December series, "What the receiver did" | "It decoded words 1 to 3, closed at word 4" | RC §4.1: an "Alamogordo replay"; "Word 6 was recovered only by a separate restart ... Highland was negative". The 24 December measurement note: the refined frequency search "was informed by that text", and the level statistic "is sensitive to timing and frequency alignment" | omission | Say it was a replay. Add word 6 and the negative second site. Put the alignment caveat under the level table |
| 40-20 | §13 item 6 | "can be 1.91 dB short ... and 3.82 dB short at three quarters `[bound]`" | CALC §4.2: a shortfall "exceeded with probability at most 10⁻³". CALC §4.1: for stripes with an independently drawn order and a loss that does not depend on the placement | condition dropped | Add the probability and the two conditions |
| 40-21 | Opening, "`[measured; one pass each]`" | "at least 21 dB apart among seven 20 s words" | SP §3.4: `[measured; one pass, one receiver, 20.48 s resolution, uncalibrated audio chain; decibels derived]`; the values for words 4 and 7 "may be noise" | condition dropped | Add "one receiver, uncalibrated" |
| 40-22 | §5 "What is not evidence", citation RC §4.3 | The 83 s cycle of 12 or 23 dB is in RC §4.3 | It is in the last paragraph of RC §4.2. The 10 s, 20 s and 60 s cases are in §4.3 | wrong | Cite both sections |
| 40-23 | §13 item 2 against §5 and §11 | Words 4 and 7 arrived "at least 13 and 20 dB below the reference level" | §5 and §11 give the same two words as at least 14.6 and 21.2 dB below the strongest word. Both follow from the ratios in SP output §11 | unclear | Use one reference, or state both together once |
| 40-24 | §13 item 5 | "the present mixed order did not" lose a word "in the cases calculated" | `calc/layout_retained_energy.out.txt`, Table E: with 96 tones of 1.28 s and a gate period equal to the stripe period (half off, 3.01 dB on average) the worst word of the present layout needs 7.04 to 7.78 dB | omission | Add the figure |
| 40-25 | §8 lead: "Only one site's records measure any depth" | One site | The Strasbourg records (SP §3.1) cover the site and the reflection. Crane's records at Millstone and Haystack (SP §5.2) are the tropospheric depth quoted two paragraphs on | unclear | "For reflection and site effects only one site's records measure a depth" |
| 40-26 | Clarity | "Note 40" names the earlier satellite note throughout, in a file that is itself numbered 40. §1 says a label covers the figures before it, yet the lead sentences of §4, §5, §8 and §9 carry none. AO-7, AO-73, FO-29, JO-97, XI-IV and Cute-1 appear with no word on what they are. "Level control", "gain control" and "loading" name one thing. "Closed", "rendered", "looking like quiet", "stock search" and "eggbeater" are not explained | — | unclear | Call the earlier note "the earlier satellite note". Label the leads. Gloss each term once |

Design proposals in note 40: none found. SP §9 items 4 and 5 lean towards
design ("the placement would have to be safe against a range of periods",
"favours arrangements in which an early part ... is useful by itself");
the note left both out. Section references other than 40-8 and 40-22:
clean. Statements about the modem other than 40-6 and 40-7: consistent
with the corrections and the scales table.

## Findings by severity

| Note | wrong | unsupported | label strengthened | condition dropped | omission | unclear | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 30 | 2 | 2 | 2 | 6 | 5 | 2 | 19 |
| 40 | 3 | 1 | 3 | 9 | 7 | 3 | 26 |

## Important statements checked and found correct

Note 30:

- No measurement of wind or walking fades through vegetation at 145 MHz or
  HF; nearest wind data at 220 and 240 MHz; fade lengths under trees only
  at 1.3 to 1.5 GHz (VW opening, §5.8, §7.6, §11).
- The woodland loss table and the ceilings of 11.1 and 17.6 dB, with their
  `[modelled]` and `[derived]` labels (VW §2.3, script §2 and §3).
- All eight rows of the wind table against script §7, §8 and §16, and the
  three intervals derived in the note (1.9, 2.1 and 72 s).
- The walking tables of §4.1 and §4.2 and the one-tree table of §5, every
  cell (VW §7.2, §7.3, script §5, §9, §11).
- The 870 MHz single-tree figures and the "outside the tested range"
  label on every scaled value.
- All 16 contradictions of VW §14 are carried. The five the note adds are
  correct, including the recomputed crossing times of 48 to 573 s and 1.9
  to 23 s.
- VW §11 is carried in full (13 of 13 items) and VW §12 likewise (9 of 9).
- CALC figures: 6.02 against 3.01 dB, the 1.91 and 0.54 dB bounds, and
  "nothing helps but margin and time". The 13 dB and 3 dB defaults match
  correction 5. The scales table matches the synthesis brief.

Note 40:

- Every cell of the pass, mask, null-law, ground-reflection, fade-length
  and auroral-boundary tables (SP §2, §3.3, §5.1, §6.1, §6.2 and the
  script output).
- The 24 December ratios and decibels, the 4.3 dB mean, and the 0.52 mean
  level as 2.8 dB.
- Every cell of the 26 December table against MEAS §2 and its output; 21
  and 196 of 345 as sums.
- TO-108: 71 %, 5.44 dB, 0.12 s, 26.8–29.3 % and 27.7–29.3 %.
- The Swarm, Zhao and Ostrava figures (SP §4).
- §13: group spans of 143 s and 492 s agree with corrections 2 and 3 and
  RC §2.6; 5.77–5.80 against 5.73 dB; 33–62 % of a four-word message; 2.8
  to 6.2 and 17 to 37 words per mean pass.
- The compound cases: 48 %, 26 %, 4.6 minutes (SP prints 4.7), 2.1–3.0
  minutes.
- §14 carries SP §12 in full (14 of 14) and SP §13 (11 of 11).
- "Joined during the first word, 48.7 s in" matches correction 3.
- The note's own remark on SP's two readings of the measured periods
  (halved in SP §3.3, not halved in SP §8) is correct.
