# Satellite paths: how a pass interrupts a signal, and for how long

26 December 2026 · topic note of the interleaving research pass · synthesis of evidence reviews and one measurement, with no new web research · research only: no modem code, interface or planner value is changed · corrected against an [independent audit][audit] of its figures, labels and citations

Built from the [satellite-path review][sp] (SP) in full with its [script output][sp-out]; the [fade record][meas] measured in this pass (MEAS) with its [output][meas-out]; sections 4.1 to 4.5 of the [repository review][rc] (RC), with its sections 2.3 and 2.6 for the length of a tone and of the stretch the receiver integrates coherently; and the [calculations][calc] (CALC), used in the closing section only. The question and the modem facts are in the [research brief][brief], as corrected by the [synthesis brief][synth].

**On a path through a low-orbit satellite, the losses the evidence supports best are long: tens of seconds to minutes, in one or a few unbroken stretches per pass.** The largest is the horizon: a satellite spends 45–59 % of its time above the horizon below 10° elevation, 44–57 % of passes never rise above 20°, and an obstruction 10° high hides it for two to five minutes at each end of a pass `[derived]`. RS-44, the satellite of the recent tests, has no published rotation period; two operator accounts and one recording put its fades at about 20 dB for 10–20 s up to a minute or more `[operator report; measured, one pass]`. **In both RS-44 transmissions that left a level record, the words of one message arrived with unequal energy: at least 21 dB apart among seven 20 s words on 24 December 2026, and 5.4–5.6 dB apart among 123 s words at the better receiver on 26 December, when a second receiver found the tone in 1 of the 57 recorded slots of the first word** `[measured; one pass each; the 24 December series is from one receiver with an uncalibrated audio chain, and its two lowest values may be noise]`. Regular losses exist too. One transponder is documented as about 2 s on and 5 s off, which removes 71 % of the time `[documentation; derived]`. Small satellites are documented as turning once in 2 s to 20 minutes, which by the squared-cosine law of section 4 would put nulls 1 s to 10 minutes apart `[documentation; derived]`; no amplitude record accompanies those documented states, and fading itself was recorded only at one site, with periods of 20 s to 1.5 minutes `[measured; one site]`. A transponder that stops removes the rest of the pass. The fast fades of ionospheric scintillation, 10–500 ms long, occur only inside disturbed regions. A mid-latitude pass crosses such a region in under a minute to about seven minutes `[derived]`; a pass beneath the auroral region or inside an equatorial patch can stay in it from horizon to horizon `[review inference]`. **No measured distribution of fade duration, interval or depth was found for any amateur linear transponder**, so nearly every duration below comes from geometry, a documented period or a single recording.

## 1. How to read the figures

- **Labels** are the sources' own (`[measured]`, `[derived]`, `[modelled]`, `[documentation]`, `[operator report]`, `[simulated]`, `[bound]`, `[review inference]`) and cover the figures before them in a sentence, bullet or table cell. *Derived here* marks arithmetic done in this note, with the sum shown.
- **Citations** give the source's abbreviation and section, as in ([SP §3.4][sp-34]). External sources are linked once; how each was read is in [SP §11][sp-11].
- **"Not measured"** means the searches that were run found no measurement, not that none exists.
- **Geometry** assumes a spherical Earth and circular orbits and ignores Earth rotation (a few per cent on durations). Heights of 500, 800 and 1,340 km stand for the small transponder satellites, FO-29-class orbits and RS-44.
- **Decibel references differ.** A rotation law is given below its own peak, the 24 December levels below the strongest word, and the 26 December strengths over the median noise bin of each recording.
- **Tiers.** *Moderate, severe, worst* order cases by what they do to a coded word of 5 to 123 s. They are not probabilities. Section 12 writes the convention out.

| Term | Meaning in this note |
|---|---|
| Linear transponder | A satellite relay that retransmits a band of spectrum on another band and shares its output power among all the signals in it |
| AO-7, AO-73, FO-29, JO-97, RS-44, TO-108 | Amateur satellites that carry linear transponders |
| XI-IV, XI-V, Cute-1, Compass-1 | Four 10 cm satellites whose Morse beacons near 437 MHz were recorded in 2009 (section 4) |
| Gain control, loading | The circuit that holds a transponder's total output steady, which one source calls level control; the fall in a weaker user's signal when a stronger one raises the total |
| Pass, elevation, mask | The time a satellite is above a station's horizon; its angle above the horizon; an elevation below which the station cannot use it |
| Loss | Any interval in which the signal is absent or too weak to use |
| Fade, null, swing | A fall in level and its recovery; the minimum of a regular fade; the difference between highest and lowest level as recorded |
| Patch, pierce point | A region of disturbed ionosphere; where the line of sight crosses a thin shell at 350 km height |
| S4, Rayleigh fading | The scintillation index of received power; the fully random fading for which S4 is 1 |
| One-sigma width (σ) | The standard deviation of a Gaussian Doppler spectrum, in hertz |
| TECU | A unit of electron content, 10^16 electrons/m² |
| Word, tone | Ten message bits sent as one coded unit; one frequency held for one tone duration |
| Slot, found | In MEAS, one 1.28 s tone interval; a tone measured at 14 dB or more over the median noise bin |

## 2. How this note relates to the earlier satellite note

The [earlier satellite note][n40] gave the depth and rate of each kind of fading. It is note 40 of the earlier satellite pass and so shares this file's number; here it is always called the earlier satellite note. This note gives durations and does not restate it.

- **Agrees.** The slow causes the earlier satellite note named (satellite rotation, Faraday rotation at 145 MHz, ground reflection, the antenna pattern) are the ones whose durations dominate here. Pass lengths and the path-loss swing reproduce its values, and RS-44's rotation period is still unpublished. Its one measured disturbed pass corresponds to one-sigma widths of 5.2 and 3.2 Hz, consistent with its lower bounds of 2.6–3.5 and 2.0–2.2 Hz `[derived]` ([SP §6.1][sp-61]).
- **Adds.** The time in one null, the time to clear a mask, the spread of passes by highest elevation, the time a pass stays inside a disturbed region, transponder behaviour, whole-link availability measurements, and three records of RS-44 itself.
- **Differs.** (1) The earlier satellite note found [no measured depth of rotation fades][n40-rot]. SP found one measured set, with swings of 1–10 dB (section 4), and one recording gives lower bounds of 14.6 and 21.2 dB for RS-44 without separating the cause (section 5). (2) The earlier note carried a planning bound of 10–20 dB for seconds at a time `[review inference]`; the two operator accounts and the one recording read here put RS-44's losses at tens of seconds `[review inference; two accounts, one recorded pass]`. (3) The earlier note set rotation against words of 5–13 s and called AO-7 static; against a 123 s word no documented rotation is static (section 4). (4) The earlier note reports a signal meter near the bottom of its scale at 0–10° elevation and near the top at 60–90° on an omnidirectional antenna `[operator report]`; on 26 December the receiver at 8.6–17.5° did best `[measured; antennas not documented]` (section 6).
- **Left there.** Noise and interference. Terrain, buildings, vegetation and the human body belong to other notes of this pass.

## 3. The pass: horizon, masks and the slow swing of path loss

**The pass itself sets the largest loss. A mask is one unbroken loss of one to six minutes at each end of the pass, and most passes are low.** Everything here is `[derived]` from geometry; none of it is measured.

| | 500 km | 800 km | 1,340 km |
|---|---|---|---|
| Overhead pass: minutes above 0° / 10° / 20° | 11.5 / 7.4 / 4.9 | 15.3 / 10.6 / 7.5 | 21.4 / 15.9 / 11.9 |
| Overhead pass: share of its time below 10° / 20° | 36 / 57 % | 31 / 51 % | 26 / 44 % |
| Pass peaking at 20°: minutes above 0° / 10° | 10.5 / 5.5 | 13.4 / 7.6 | 18.1 / 10.8 |
| All passes: share whose highest elevation is below 10° / 20° / 30° | 36 / 57 / 70 % | 31 / 51 / 65 % | 26 / 44 / 58 % |
| All passes: share of above-horizon time spent below 10° / 20° | 59 / 82 % | 52 / 76 % | 45 / 69 % |
| Mean length above 10° of the passes that reach 10° | 5.8 min | 8.4 min | 12.6 min |

([SP §2.1][sp-21]; [§2.2][sp-22].) The "all passes" rows assume that ground tracks cross a station's neighbourhood evenly, which is fair well below the orbit's inclination. One outside table for a 530 km satellite puts 57–62 % of passes below 20° at four cities, against 57 % here (Zhao et al. 2025, section 10). It is a weak cross-check: SP judges that the table was probably computed from the orbit, not measured, and the percentage was worked out from it by the review's fetch tool and is not stated by the paper. Only 11–16 % of passes peak above 60°.

| Seconds from rise (0°) to clearing the mask | 500 km | 800 km | 1,340 km |
|---|---|---|---|
| Overhead pass, mask 5° / 10° / 20° | 70 / 125 / 198 | 77 / 140 / 234 | 88 / 164 / 285 |
| Pass peaking at 30°, mask 5° / 10° / 20° | 75 / 135 / 225 | 84 / 156 / 275 | 99 / 189 / 351 |
| Pass peaking at 20°, mask 5° / 10° | 80 / 149 | 92 / 176 | 112 / 220 |
| Pass peaking at 12°, mask 5° / 10° | 95 / 194 | 111 / 238 | 139 / 307 |

([SP §2.3][sp-23].) The same time is lost again at setting.

- **Depth, regularity and share.** Complete below the mask, once at each end, predictable from the orbit and the mask angle. A 10° mask takes 26–36 % of an overhead pass, and the whole pass for the 26–36 % of passes that never reach 10°.
- **Path loss.** Free-space loss at 10° elevation is 10.6, 9.4 and 8.0 dB above its zenith value at the three heights. Its fastest change, near 40° on an overhead pass, is 3.8, 2.3 and 1.3 dB per minute: 0.4–1.3 dB across a 20.48 s word and 2.6–7.8 dB across a 122.88 s word ([SP §2.4][sp-24]). It is smooth and predictable.

## 4. Satellite rotation and tumbling

**Documented turns of these satellites last from 2 s to 20 minutes `[documentation]`. By the law below, nulls would then come 1 s to 10 minutes apart and one null would last from a fraction of a second to minutes `[derived]`. No amplitude record accompanies any of those documented states. Fading was recorded in one set only: ten passes at one site in 2009, with swings of 1–10 dB and periods of 20 s to 1.5 minutes `[measured; one site]`. Its depths are lower bounds `[review inference]`.**

**The measured set.** [Voormansik 2009][src-voormansik] recorded the keyed Morse beacons of four 10 cm satellites near 437 MHz at Strasbourg on 1 and 7 April 2009, with a circularly polarised directional antenna that tracked the satellite. The receiver's signal meter was read about once a second and calibrated to about ±1 dB above a floor of −110 dBm (decibels relative to one milliwatt). The envelope is the largest of seven neighbouring samples, then smoothed ([SP §3.1][sp-31]).

| Satellite (passes) | Period of the fluctuation | Swing |
|---|---|---|
| XI-IV (1) | 1–1.5 min | 5–10 dB |
| Cute-1 (3) | about 1 min, nearly constant on one pass | 5–10 dB |
| Compass-1 (3) | about 30 s | 1–3 dB |
| XI-V (3) | about 20 s | 2–3 dB |

`[measured; 10 passes, one site, 2009; periods read by the author from peak spacing]`. The larger swings were slower and more regular. Three limits make the swings lower bounds on null depth `[review inference]`: the circular tracking antenna removed the polarisation part of the fade; a null deeper than 10–15 dB lay below the floor; and the sampling fills in any null shorter than several seconds.

**The law for a null.** A linear antenna turning about the line of sight, a dipole tumbling end over end, and Faraday rotation between linear antennas all give received power proportional to the squared cosine of a steadily advancing angle, with two nulls per turn `[derived; standard antenna theory]`. The signal is then more than 3, 10 and 20 dB below its peak for 50, 20.5 and 6.4 % of the time, and its mean is 3 dB below the peak ([SP §3.3][sp-33]).

| Null spacing | Case it stands for | Time in one null below −3 / −10 / −20 dB |
|---|---|---|
| 1 s | AO-73 at about 30 turns a minute (December 2023) | 0.5 / 0.2 / 0.06 s |
| 2.5 s | AO-73 at 5 s per turn (November 2022) | 1.3 / 0.5 / 0.16 s |
| 5–8 s | FO-29 at its June 1999 rate; nothing later | 2.5–4.0 / 1.0–1.6 / 0.3–0.5 s |
| 10 s | XI-V, if its 20 s period is one turn | 5 / 2.1 / 0.6 s |
| 30–45 s | Cute-1 and XI-IV, if their 1–1.5 min period is one turn | 15–23 / 6–9 / 1.9–2.9 s |
| 600 s | AO-7 at 20 minutes per turn (2023), if the law applied to it | 300 / 123 / 38 s |

Periods `[documentation]` or `[measured]`; durations `[derived]`. The first three rows and the last rest on documented spin states with no amplitude record ([SP §3.2][sp-32]): a spacing of 1 s is half of a 2 s turn, and 600 s is half of a 20 minute turn. The [earlier satellite note][n40-rot] gives AO-7 a circularly polarised main antenna, so the law for linear antennas may not apply to it. SP treats the measured periods in two ways: the table above halves them, while its summary table takes the period itself as the time between losses and about half of it, 10–45 s, as one loss ([SP §8][sp-8]). If a period read from peak spacing is the null spacing, the law gives 10–45 s below −3 dB and 4–18 s below −10 dB (*derived here*: 50 % and 20.5 % of 20–90 s). The source does not settle which reading is right.

- **Departures from the law** `[review inference]`. A circular ground antenna leaves only pattern nulls. A body or attached stage that shadows the antenna gives a flat-bottomed loss set by the shadowing angle. Uplink and downlink nulls through one spacecraft multiply: if they coincide, the product is more than 20 dB below its peak for 20.5 % of the time instead of 6.4 % `[derived]`.
- **Other records** ([SP §3.2][sp-32]). Two abstracts report tumbling seen in received signals, without a period or depth ([Dascal et al. 2014][src-dascal]; [Huang et al. 2018][src-huang]). Satellites spinning at 150 turns a minute showed no more than about 0.07 dB of fluctuation at 401 MHz `[measured]`; a spin about the axis of a symmetric antenna pattern does not fade, so the fading belongs to tumble and asymmetric patterns `[review inference]`. On the older RS-15, fading was slight when the satellite receded tail-on and often serious at other aspects ([GM4IHJ 1996][src-gm4ihj]) `[operator report]`.
- **Share and steadiness.** The share of time lost is not measured; the law gives 20.5 % more than 10 dB down. The period was nearly constant on one pass, rates drift over months, and depth may change with the satellite's aspect through a pass.

## 5. RS-44: accounts, the 24 December 2026 series and other repository records

**In the two operator accounts and the one level series found, RS-44's losses last tens of seconds and are at least 12–21 dB deep at the bottom `[review inference; two accounts, one recorded pass, uncalibrated]`. In the level series two began within 143 s `[measured; one pass]`. No source gives a period, and whether the fades are periodic is not established. In the record of 26 December (section 6) the better receiver has no loss to below its detection floor lasting 10 s or more.**

**Documentation and accounts** ([SP §3.4][sp-34]).

- The [page][src-rs44] of AMSAT, the amateur satellite organisation (27 April 2025), says the satellite never separated from its upper stage and that operators should expect strong signals with short, deep fades as the stage rotates. It gives no period, depth or duration `[documentation]`.
- [Meade][src-meade] (15 May 2022) describes fades of about 20 dB that come from time to time and last 10–20 s and perhaps a minute, on omnidirectional antennas `[operator report; no interval, no instrument]`.
- [Baker 2023][src-baker] describes very deep downlink fades even on close overhead passes, calls them periodic without a period, suggests the rocket body shadows both antennas, and reports that raising uplink power during a fade has little or no effect `[operator report]`.

**The 24 December 2026 series.** Seven 20.48 s words of 16 ms tones were sent through RS-44 from Texas and recorded in New Mexico. The [measurement note][m24] gives one level ratio per word, treated as proportional to signal power.

| Word | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|
| Starts (s) | 0 | 20.5 | 41.0 | 61.4 | 81.9 | 102.4 | 122.9 |
| Level ratio (1 is the note's reference) | 0.796 | 1.408 | 0.894 | 0.048 | 0.148 | 0.347 | 0.011 |
| Below the strongest word (dB) | 2.5 | 0 | 2.0 | 14.6 | 9.8 | 6.1 | 21.2 |

`[measured; one pass, one receiver, 20.48 s resolution, uncalibrated audio chain; decibels derived]` ([SP §3.4][sp-34]; [RC §4.1][rc-41]). The values for words 4 and 7 may be noise, so those two depths are lower bounds. The measurement note adds two cautions: the level statistic is sensitive to timing and frequency alignment, and the refined frequency search behind it was informed by the known text.

- **Time structure.** About 60 s of steady signal; a fall of at least 12 dB from one word to the next; at least 60 s more than 6 dB down, with a partial recovery; then a second fall of at least 15 dB. RC reads the same numbers as 61 s strong, 41 s of deep loss, 20 s partial and 20 s of deep loss.
- **Share.** Four of seven words were more than 6 dB down, and the mean power over the 143 s was 4.3 dB below the best word.
- **What the receiver did.** This was a replay of the New Mexico recording, not a live reception. The receiver decoded words 1 to 3, then closed at word 4, that is, it took the message as ended, and rendered (displayed) `AB`. Word 6 was recovered only by a separate restart, words 4, 5 and 7 were not confirmed, and the comparison at the second site, in New York, was negative `[measured]` ([RC §4.1][rc-41]). The early close came from faded words looking like the quiet word slots by which the receiver recognises the end of a message `[review inference]` ([RC §4.4][rc-44]).
- **Cause.** Not separable. The transmitter saw the satellite at about 81° elevation at word 4, and the recording cannot tell satellite rotation from a ground antenna null near the zenith, polarisation, uplink drive, other users or relay behaviour.

The operator's 10–20 s and the recording's 20–60 s or more agree within the resolution of either. "Short" on AMSAT's page means short against a voice contact, not against a 20 s word `[review inference]`.

**Another station's signal.** On 23 December 2026 a receiver logged decoder reports for 77 consecutive 7.5 s slots of FT4, an amateur digital mode, through RS-44. One station repeating a call every 15 s was reported at −1, −12, no decode, −13, −7, −6, −9 and −3 dB while a second stayed between −3 and 0 dB; it dipped again two minutes later while the second did not `[measured]`. One station's signal therefore fell by about 10 dB for 30 s or more, twice in three minutes, on its own path and not in a common downlink fade `[review inference; two stations, decoder estimates, decoded slots only]` ([RC §4.2][rc-42]).

**What is not evidence.** The transmissions of 23 December through RS-44 and JO-97 decoded nothing, and their transmitted state or received level is unknown. The repository's simulated fades (an 83 s cycle of 12 or 23 dB; fades of 20 dB for 10 or 20 s; blackouts of 60 s) are chosen test cases ([RC §4.2][rc-42], last paragraph, for the 83 s cycle; [RC §4.3][rc-43] for the others). The repository says of itself that it knows little about real interruptions ([RC §4.5][rc-45]).

## 6. The 26 December 2026 fade record at two receivers

**On this one pass the losses were slow. Strength moved by 11 dB over minutes at the better receiver, with no deep fade lasting one or two tones. One receiver found almost nothing for the first 73 s it recorded, and one dip of about a minute appeared at both receivers at once. It is one example of what a real path did, not a distribution.**

**What was measured.** A message of four 122.88 s words (96 tones of 1.28 s each, no interleaving between words) was sent from Texas through RS-44. MEAS measured the tone's strength in every slot of the archived recordings of three public receivers, without using the message or its tone schedule ([MEAS §1][meas-1]; [§4][meas-4]). The New Mexico and New York recordings begin 48.736 s after the opening, which left 57 of the first word's 96 slots. That is a late start by the listener, not a property of the path. The two sites are about 2,975 km apart. A third receiver, in West Virginia at up to 81° elevation, showed no tone in 439 slots and serves only as a check of the method.

| | Word 1 (57 slots) | Word 2 | Word 3 | Word 4 |
|---|---|---|---|---|
| New Mexico (8.6° rising to 17.5°, then 13°): slots with the tone found | 54 of 57 | 96 of 96 | 89 of 96 | 85 of 96 |
| New Mexico: median strength where found; longest run without the tone | 18.0 dB; 1.3 s | 21.3 dB; none | 21.1 dB; 5.1 s | 17.1 dB; 5.1 s |
| New Mexico: summed energy below its strongest word | 6.2–6.3 dB | 0 | 0.4 dB | 5.4–5.6 dB |
| New York (6.5° rising to 55°): slots with the tone found, all slots; only slots in its audio passband where New Mexico found the tone | 1 of 57; — | 57 of 96; 54 of 83 | 65 of 96; 59 of 81 | 26 of 96; 25 of 74 |
| New York: longest run without the tone, all slots; passband slots only | 39.7 s; — | 12.8 s; 11.5 s | 7.7 s; 7.7 s | 30.7 s; 15.4 s |
| New York: summed energy below New Mexico's strongest word | 10.9–27.8 dB | 5.3–6.3 dB | 3.1–3.5 dB | 7.4–10.9 dB |

`[measured; energies on a derived scale]` ([MEAS §2][meas-2]; [output][meas-out]). Elevations are orbit predictions `[modelled]`. Each energy range runs from found tones only to every other slot counted at the 14 dB floor.

- **Slow change.** New Mexico's medians over 20.48 s rose from 16.5 dB at the start of the recording to 25.8 dB at 246 s after the opening, fell to 20 dB by 300 s, dipped to 14.5–16.0 dB from 348 to 409 s, and ended near 18 dB.
- **No deep short fades at the better receiver.** In words 2 and 3 the tone was found in 185 of 192 slots. About its local median the strength had a standard deviation of 2.0 dB, part of it a fixed tilt across the audio band and the estimate's own noise `[derived]`. Adjacent slots were uncorrelated, and no found slot lay 6 dB or more below the local median. A fade shorter than one slot cannot be seen.
- **Nothing at first at New York, then a weak signal.** In word 1 the tone was found in 1 of 57 slots while the satellite stood at 9–15° there `[modelled]`; the cause is not known. Afterwards the tone, where found, had a median of 17.7 dB, 3.7 dB above the floor. Many misses are a tone a few decibels under the floor, moving by several decibels over tens of seconds, not on/off blockage.
- **One common dip.** From 348 to 409 s New Mexico found the tone in 32 of 48 slots and New York in 7 of 16, 0 of 13 and 3 of 15; from 266 to 307 s they had found 32 of 32 and 29 of 29. A loss at two receivers 2,975 km apart at once is consistent with a cause on the uplink or at the satellite `[review inference]`. It is one event, and coincidence is not excluded. The measurement cannot separate uplink obstruction, satellite attitude and loading by other users. Over the 137 slots in which both receivers showed the same tone, the two strengths in decibels had a correlation of 0.46 `[measured]` ([MEAS §2.3][meas-2]).
- **Elevation.** New York was strongest at 27–33° and weakest at 44–55°. Higher elevation did not mean a stronger signal at these receivers, whose antennas are not documented.
- **Two losses that are not time losses.** New York's audio passband cut off the tones above about 2,700 Hz, a scattered ninth of every word. At New Mexico other narrow signals of 14–19 dB were present in 6–20 % of slots, so its counts in the weakest class are upper figures, and a lost interval does not always hold only ordinary noise.

**Against the other RS-44 evidence** (this note's reading). New Mexico had no run of more than four slots (5.1 s) without the tone, so its record holds no loss to below the floor lasting 10 s or more. The one event of the length the operators describe is the dip of about a minute, in which New Mexico still found two tones in three. The 24 December series fell by at least 12 dB between adjacent 20 s words; here the whole range was 11 dB, reached over minutes. SP states that no fade record could be taken from the 26 December transmission; MEAS is that record.

**Limits** ([MEAS §3][meas-3]; [§6][meas-6]). Four words, 7.5 minutes, one pass. A slot without a found tone has between nothing and about 14 dB of strength, so the depth of every miss is unknown. Strength is relative to each recording's own noise and passed through each receiver's gain control. Slot timing rests on network-delayed audio. Every New York count in the table sits close to the detection floor: when an earlier version of the analysis had its noise reference corrected, the New York counts moved by up to 23 slots per word ([MEAS §5][meas-5]). The record says nothing about fading faster than about one second, about how often such losses occur, about absolute level or margin, or about the cause of any loss.

## 7. Transponder behaviour: gates, other users, stops and eclipse

**A transponder can remove the signal on its own schedule: a gate of seconds, a reduction that follows other users' transmissions, or a stop that lasts the rest of the pass. Only the gate has figures, and they are documentation, not measurement.**

| Behaviour | Depth | One loss | Between losses | Share of time lost | Evidence |
|---|---|---|---|---|---|
| Gate (TO-108) | Complete | About 5 s | About 2 s of signal | 71 % (5.44 dB mean) | `[documentation]`; shares `[derived]` |
| Other users in the passband | 3, 10.4 or 20 dB for a newcomer equal to, 10 dB above or 20 dB above everything present `[derived; ideal model]` | Follows their keying: 5.04 s of each 7.5 s (FT4), 12.64 s of each 15 s (FT8, a sister mode) `[documentation]` | Irregular; worst in contests | Not measured | Mechanism `[documentation]`; two `[operator report]` |
| Stop: low supply voltage, eclipse, mode switch | Complete | Rest of the pass; an eclipse lasts up to 34.8–35.7 min `[derived]` | How often: not given | Up to all of the remainder | `[documentation]`; `[operator report]` |

- **The gate.** [AMSAT's page][src-to108] says TO-108 presently operates about 2 s on and 5 s off, cause under investigation; its [live list][src-live] (31 October 2026) repeats the cycle and calls the transponder intermittent `[documentation]`. One account is not of a regular gate: an operator report cited in the repository describes an opening of about 6 s followed by minutes without service, which need not be the same state `[operator report; second-hand]`. Whether the cycle is a stable clock, and its phase, are not documented. Under an ideal gate a 5.12 s word can receive as little as 0.12 s of signal; words of 20.48 s and 122.88 s receive 26.8–29.3 % and 27.7–29.3 % whatever the phase `[derived]` ([SP §3.5][sp-35]).
- **Other users.** The strongest signal sets the spacecraft's gain control, which lowers every other signal ([Miller 1986][src-miller]) `[documentation of a mechanism]`. One operator's 5 W signal through FO-29, normally strong at 5–10° elevation, was hard to copy even above 40–50° on a contest weekend ([Stoetzer 2015][src-stoetzer]) `[operator report; no decibels]`. Baker reports that RS-44's gain control seems to act by part of the passband. No attack or release time of any amateur transponder's gain control was found ([SP §3.6][sp-36]).
- **Stops.** AO-7 runs from its solar panels only and is off in eclipse; too strong a signal can pull its supply down far enough to switch mode. FO-29's transponder stays on until the supply voltage falls below a threshold, which strong signals in eclipse can bring about `[documentation; operator reports]`. The longest eclipse is 30–38 % of the orbit `[derived]`. No source says how often a stop happens.
- **During a transmission.** The gate is described as regular in the documentation, and as one short opening followed by minutes without service in the operator report. Loading follows whoever else is transmitting. A stop is a single event with nothing after it.

## 8. At the station: ground reflection, site and troposphere

**Near the horizon the ground and the troposphere add slow fades: reflection nulls of seconds to tens of seconds that recur every 23–421 s at 10° elevation, and tropospheric fading confined to the first and last one or two minutes `[derived]`. The site adds suppressions of minutes tied to direction. In the one set of records that shows them they lie above about 17° elevation, so they are not a low-elevation effect `[measured; one site, tracking antenna]`. For reflection and site effects only that one site's records measure a depth; the tropospheric depths come from one other report, at 400 MHz and 7.3 GHz.**

**Ground reflection.** The direct ray and a ray reflected from the ground alternately add and cancel as elevation changes. The [earlier satellite note][n40-gnd] derived the period at 10° elevation: 23–421 s depending on antenna height, band and orbit. SP adds the time spent in a fade for a reflected ray of relative amplitude G ([SP §5.1][sp-51]):

| G | Peak | Null | Share of a cycle more than 3 / 6 / 10 dB below the direct ray |
|---|---|---|---|
| 0.3 | +2.3 dB | −3.1 dB | 6 / 0 / 0 % |
| 0.5 | +3.5 dB | −6.0 dB | 23 / 2 / 0 % |
| 0.7 | +4.6 dB | −10.5 dB | 25 / 15 / 4 % |
| 0.9 | +5.6 dB | −20.0 dB | 24 / 17 / 10 % |

`[derived; two-ray model]`. With G of 0.9, a cycle of 23, 68, 137 or 421 s spends 2.3, 6.9, 14 or 43 s more than 10 dB down. G is not measured for any station of interest. The fades are regular and lengthen as elevation rises.

**Site.** In the Strasbourg records the approaching side of the pass was weaker than the receding side on six of ten passes, by up to about 10 dB `[measured; one site, 437 MHz]`. The suppressed stretches last roughly one to six minutes `[review inference from tabulated ranges]` and recur at fixed directions. They cluster at azimuths of 40–100° and 300–340°, at elevations above about 17° `[measured]`, in records made with a directional antenna that tracked the satellite. The author suspects reflections from the building roof. On one overhead pass the signal at 2–6° elevation was up to 7 dB above the calculated level `[measured]` ([SP §3.1][sp-31]).

**Troposphere.** [Crane 1976][src-crane76] tracked 401 MHz and 7.3 GHz beacons on slowly drifting satellites for 458 hours in 1975. Its abstract gives fluctuations of received power of 1–10 dB root-mean-square below 2° elevation and under 0.1 dB above 10°. Its body gives five-minute values of 0.5–14 dB below 1° and under 0.2 dB above 10° `[measured; neither sentence, as extracted, names the band]`. These figures are not established as depths near 435 MHz, and SP's two further points speak against reading them so. At 401 MHz, with a 2.5° beam, the slow fluctuations below 1° were mainly interference from ground reflections, and the UHF data, those at 401 MHz, were judged consistent with the expected frequency dependence of tropospheric scintillation `[measured; author's reading]`. At 7.3 GHz the peak-to-peak fluctuation fell from 11 dB at 2° to 3 dB at 3° and 1.5 dB at 5°, with quasi-periodic variations of 2–4 minutes and occasional deep multipath fades between 1° and 2° `[measured; 7.3 GHz; near-stationary path]`. [Note 30][n30-7] of this pass, on vegetation, rests on a reading of the same report as a scan. It gives the 400 MHz five-minute values as 0.14–0.55 dB at 0.25–1°, 0.13–0.4 dB at 1–2° and 0.2 dB or less above 2° `[measured, read from a plot, mostly one day]`. Section 15 sets the two readings side by side. The source moved about 1.75° per hour, so its minutes-long time scales do not transfer to a low orbit `[review inference; rate computed by the fetch tool from the report's beam-width statement]`. A low-orbit satellite spends 30–55 s below 2° and 70–139 s below 5° at each end of a pass `[derived]`. No measurement of tropospheric fading on a low-orbit path at 145 or 435 MHz was found, and the best ionospheric data sets discarded low elevation ([SP §5.2][sp-52]; §5.3).

## 9. Ionosphere: single fades, disturbed regions and Faraday nulls

**Ionospheric disturbance has two time scales. A single fade lasts from a few milliseconds to about a second `[derived; Rayleigh statistics assumed]`. The disturbed region is crossed in under a minute to about seven minutes, usually as one stretch at the poleward, low end of a mid-latitude pass `[derived]`; beneath the auroral region or inside an equatorial patch it can last the whole pass `[review inference]`.**

**Single fades.** For Rayleigh fading with a Gaussian Doppler spectrum of one-sigma width σ, the standard level-crossing result gives the mean length of a fade and the number per second ([SP §6.1][sp-61]):

| σ | Case from the earlier pass | Below −3 dB: mean length; per second | Below −10 dB | Below −20 dB |
|---|---|---|---|---|
| 0.2 Hz | Weak scatter, moderate | 1.3 s; 0.30 | 0.47 s; 0.20 | 0.14 s; 0.07 |
| 1.6 Hz | 413 MHz, equatorial, 1979, 95th percentile | 0.16 s; 2.4 | 59 ms; 1.6 | 18 ms; 0.56 |
| 2.6 Hz | 150 MHz, 1972 storm pass, lower bound | 0.10 s; 4.0 | 36 ms; 2.6 | 11 ms; 0.91 |
| 4.9 Hz | 137.67 MHz, equatorial, 1979, 95th percentile | 53 ms; 7.5 | 19 ms; 5.0 | 6 ms; 1.7 |
| 7.5 Hz | 137.67 MHz, 99th percentile | 35 ms; 11.4 | 13 ms; 7.6 | 4 ms; 2.6 |

`[derived; Rayleigh statistics assumed, so the weak-scatter row overstates the fading]`. In Rayleigh fading the signal is more than 10 dB below its mean for 9.5 % of the time ([earlier satellite note][n40-tones]).

**Crossing a disturbed region.** The pierce point moves along the 350 km shell at 5.3–7.1 km/s for a 500 km satellite, 3.3–6.3 km/s at 800 km and 1.9–5.4 km/s at 1,340 km, fastest at low elevation `[derived]`. This is not the speed across the line of sight (1.5–5.3 km/s) that the earlier satellite note tabulates and that sets the fading rate. A patch 100 km across is crossed in 14–50 s, 400 km in 57–200 s and 1,000 km in 143–500 s.

**Auroral and sub-auroral passes.** For a mid-latitude station the disturbed region lies poleward, and the line of sight is inside it only at the poleward, low-elevation end of the pass ([SP §6.2][sp-62]):

| Boundary this far poleward of the station | 500 km | 800 km | 1,340 km |
|---|---|---|---|
| 300 km | 40 % of the pass above 5° (220 s) | 38 % (292 s) | 36 % (400 s) |
| 555 km (5° of latitude) | 32 % (174 s) | 29 % (222 s) | 26 % (290 s) |
| 1,110 km (10°) | 15 % (82 s) | 13 % (97 s) | 11 % (119 s) |
| 1,400 km | 7 % (38 s) | 6 % (44 s) | 5 % (53 s) |

`[derived; overhead pass along the magnetic meridian]`. A station beneath the disturbed region sees it for the whole pass. The structure behind the table is `[measured]` at 137–138 MHz: a boundary between a quiet trough and a region of sustained activity, whose position follows geomagnetic activity, and a brief enhancement where the line of sight lies along sheet-like irregularities, no more than 10 s long in the one pass examined in detail (both from [Fremouw et al. 1981][src-fremouw], at Poker Flat in Alaska); a band of strong phase disturbance about 280 km wide at Tromsø, crossed in 40–140 s ([Basu et al. 1988][src-basu-hilat]; crossing time `[derived]`); and the place of that enhancement, at 63–64° invariant latitude at Goose Bay and 60–61° at Anchorage, with a worst-case root-mean-square phase of about 20 rad near it ([Basu et al. 1981][src-basu-wb]; text partly garbled, pass count not stated). The edge of the disturbed zone lies 3–7° equatorward of the ring of aurora around the magnetic pole ([Aarons 1975][src-aarons]; second-hand within a review). The published indices are 20 s and 30 s values and cannot resolve anything shorter.

**Equatorial passes.** After sunset near the magnetic equator, patches are about 400 km wide east to west, last at least three hours and drift at 110–160 m/s ([Basu et al. 1981, reprints][src-basu-eq]) `[measured; as extracted]`. Two passes are described: one with scintillation over part of the track, one with scintillation throughout the minute examined. The eleven selected passes behind the earlier satellite note's Doppler widths each lasted about 15–18 minutes, and the report does not say how much of each scintillated ([Mokole 1991][src-mokole]). A satellite moving along the magnetic field can stay inside one patch for most of a pass or miss it `[review inference]`. No distribution was found ([SP §6.3][sp-63]).

**Faraday nulls.** With linear antennas at both ends at 145.9 MHz, the earlier satellite note derived a shortest null spacing within a pass of 25–506 s (100 to 5 TECU, 1,340 km) ([Faraday rotation][n40-far]). That note labels its table `[derived]` and calls it an upper bound, for 50° magnetic latitude and an overhead pass in the magnetic meridian. Its content values are illustrative; none was sourced for a given day. Under the squared-cosine law each null is more than 10 dB deep for 5–104 s and more than 20 dB deep for 1.6–32 s `[derived]`. The nulls are regular over a few cycles and bunch towards the ends of the pass. Circular polarisation at either end removes them ([SP §6.4][sp-64]). The earlier note qualifies that: omnidirectional "circular" antennas are nearly linear at the horizon, where rotation is largest, so the nulls return on low passes `[review inference]`.

**During a transmission.** The fades are random and fast. The region is entered or left once, at a place set by geometry and by the day's activity.

## 10. Whole-link statistics from other low-orbit systems

**The only measured availability figures found for low-orbit links to simple stations count delivered packets. They show links that work in short runs, and they cannot be divided among propagation, protocol, interference and satellite attitude** ([SP §4][sp-4]).

| Study | Link and sample | Finding |
|---|---|---|
| [Ren et al. 2024][src-ren] | Swarm messaging terminals at 137 and 148 MHz; four terminals, 120 hours, twelve places on a farm | Connected in 14.1 % of one-minute windows on average (median 11.9 %); below 20 % in 80 % of passes; only 2 % of delivery runs longer than 120 s; no visible dependence on the pass's highest elevation `[measured]` |
| [Zhao et al. 2025][src-zhao] | A packet beacon at 503 MHz every 30 s from about 530 km; 60 passes | Loss of up to 90 %, conditions not stated; detection improved with highest elevation, yet fewer than 40 % of devices detected a packet on passes peaking above 80° `[measured]` |
| [VSB – Technical University of Ostrava 2026][src-vsb] | Packet frames at 400–438 MHz from 34 satellites; 48 hours, three receivers at one site | 243 of 389 observable passes (62.5 %) heard by at least one receiver; the untracked whip logged the most frames, 86 % of them from 0–30° elevation `[measured; project web page]` |

As an energy share, 11.9–14.1 % is 8.5–9.2 dB `[derived]`. The Swarm study quotes passes of 14–45 minutes, longer than one satellite's 11.5–21.4 minutes above the horizon, so its 14 % is not a share of one geometric pass. A study of 27 low-cost stations reports a significant gap between effective and theoretical connection time ([Chai et al. 2025][src-chai]) `[measured; abstract only; no numbers]`. A simulation at 915 MHz with one assumed time scale is no evidence for durations at 145 or 435 MHz ([Fernandez et al. 2020][src-fernandez]) `[simulated]`. No burst-length statistics were found for Orbcomm, Argos or ship-identification signals received in orbit.

## 11. Losses by cause

Durations are for one loss. A cell without a label carries the label in the last column.

| Cause | Depth | Duration of one loss | Time between losses | Share of time lost | Evidence label and strength |
|---|---|---|---|---|---|
| Horizon and mask | Complete below the mask | 70–139 s to clear 5°; 125–307 s to clear 10°; 198–351 s to clear 20° | Once at each end; predictable | 26–36 % of an overhead pass below 10°; 45–59 % of all above-horizon time | `[derived]`; geometry only |
| Path-loss swing | 8.0–10.6 dB between 10° and zenith | Whole pass, smooth | — | — | `[derived]` |
| Fast tumble, linear antennas (AO-73 class) | Not measured; by law more than 10 dB for 20 % of the time | Not measured; 0.2–0.5 s below −10 dB | 1–2.5 s; near-periodic, rate drifts over months | By law 20 % more than 10 dB down; mean 3 dB | Periods `[documentation]`; rest `[derived]`; no amplitude record |
| Slow tumble, 10 cm satellites, 437 MHz | Swing 5–10 dB (two satellites), 1–3 dB (two); lower bounds | Not measured; by law 10–45 s below −3 dB, or 5–23 s if the period is one turn | 20 s to 1.5 min; near-constant on one pass | Not measured | `[measured; 10 passes, one site, 2009, circular tracking antenna]` |
| RS-44 with its attached stage | About 20 dB `[operator report]`; at least 14.6 and 21.2 dB below the best word `[measured; one pass]` | 10–20 s, perhaps a minute `[operator report]`; at least 20–60 s `[measured; one pass]` | Not measured; occasional by one account, periodic by another | 4 of 7 words more than 6 dB down in one 143 s record | One page of `[documentation]`, two `[operator report]`, one recorded pass (24 December). The dip of 26 December is in the next row, because its cause is unknown |
| RS-44, 26 December: slow change and one common dip | 11 dB range of 20 s medians at New Mexico. In the dip: about 5 dB there (block medians of 14.5–16.0 dB against 20–22 dB in the four blocks before it, with the tone found in 32 of 48 slots) and under the floor at New York in 34 of 44 slots ([MEAS §2.3][meas-2]; the 5 dB and the 34 are *derived here* from those figures and the block table of the [output][meas-out]) | Minutes for the slow change. About 60 s for the dip, seen at both receivers; the record cannot separate uplink obstruction, satellite attitude and loading by other users | — | Tone not found above a 14 dB floor: 21 of 345 slots at New Mexico; at New York 56 of 57 in word 1 and 100 of the 238 passband slots of words 2 to 4 where New Mexico found the tone. Counting every slot, New York missed 196 of 345, an upper figure for the path, because 32 of 288 slots in words 2 to 4 lay above its audio passband. A missed slot holds between nothing and about 14 dB, and many are a tone a few decibels under the floor (*derived here* from section 6) | `[measured; one pass, two receivers, 7.5 min]` |
| Gate (TO-108) | Complete | About 5 s | About 2 s of signal; described as regular. One operator report differs: an opening of about 6 s, then minutes without service | 71 % `[derived]` | `[documentation]`; clock and phase not verified; one `[operator report; second-hand]` |
| Other users in the passband | Not measured; 10·log10 of the rise in total input `[derived]` | Not measured; follows their keying (5.04 s, 12.64 s, voice) | Irregular | Not measured | Mechanism `[documentation]`; two `[operator report]` |
| Transponder stop | Complete | Rest of the pass; up to 35 min of eclipse `[derived]` | Not given | Up to all of the remainder | `[documentation]`; `[operator report]` |
| Ground-reflection nulls | Not measured; 6–20 dB for G of 0.5–0.9 | 2–43 s more than 10 dB down per cycle at G of 0.9 | 23–421 s at 10°; regular, lengthening | 10 % of the low part of the pass at G of 0.9 | `[derived]`; one `[measured]` enhancement of up to 7 dB |
| Site reflections and obstructions | Up to about 10 dB | About 1–6 min `[review inference]` | One or two per pass, at fixed directions and above about 17° elevation | Not measured; present on 6 of 10 passes | `[measured; one site, 437 MHz, tracking antenna]` |
| Troposphere below 2–5° | At 400 MHz, 0.13–0.55 dB five-minute root-mean-square below 2° `[measured, read from a plot]` (note 30 of this pass). The report's 1–10 dB below 2° names no band; at 7.3 GHz the swing was 11 dB peak to peak at 2° | Not measured for a low orbit; confined to 30–139 s | Once at each end | Not measured | `[measured]` on a near-stationary source; two readings of one report (section 15); confinement `[derived]` |
| Faraday nulls, linear antennas, 145 MHz | Not measured; by law | 5–104 s below −10 dB | 25–506 s at the shortest; regular over a few cycles | By law 20 % more than 10 dB down | `[derived]`, called an upper bound, for 50° magnetic latitude, an overhead pass in the magnetic meridian and illustrative content values. Omnidirectional "circular" antennas are nearly linear at the horizon, so nulls return on low passes `[review inference]`. Fade counts by one operator in the earlier pass |
| Auroral region or boundary | S4 of 0.15–0.47 as night means; Rayleigh at worst (earlier satellite note) | 38–400 s for a mid-latitude station `[derived]`; the whole pass beneath it | Once per pass | 5–40 % of an overhead pass; up to 100 % | Structure `[measured]`, three reports; durations `[derived]` |
| Brief enhancement along the irregularities | Phase disturbance, to about 20 rad at worst; amplitude not measured | No more than 10 s | Once per pass | Under 2 % | `[measured; one pass in detail]` |
| Equatorial patch | Fading at VHF saturated on most evenings `[standard; measured on geostationary paths]` (earlier satellite note) | 57–200 s per 400 km patch `[derived]`; the whole pass when aligned | Not measured | Part of a pass to all of it; no distribution | Patch size `[measured]`; two described passes |
| Single scintillation fades | 10 dB and more | 13–470 ms below −10 dB `[derived]`; mean times of 0.05 s at 150 MHz and 0.08 s at 400 MHz more than 3 dB below the mean `[measured; one pass]` | 0.1–5 s; random | 9.5 % more than 10 dB down in Rayleigh fading | `[derived]`; one `[measured]` pass through the earlier note |
| Whole-system intermittency (Swarm) | Packet delivered or not | Gaps of minutes | Delivery runs under 2 min in 98 % of cases | 86 % of one-minute windows | `[measured; system-level]`; one study |

([SP §8][sp-8], with the 26 December entries from MEAS.)

## 12. Moderate, severe and worst passes side by side

**Convention.** SP orders cases by what they do to a coded word of 5 to 123 s and does not write the criteria out ([SP §1.2][sp-12]). This note reads them as follows and keeps to that reading. *Moderate*: the loss is shallow, short against a word, or predictable so that a transmission can avoid it. *Severe*: the loss takes most or all of one or several words and leaves a usable part of the pass. *Worst*: the loss removes most of the pass or everything after it begins. The tiers are not probabilities, and each cell keeps the label of the section it comes from.

| | Moderate | Severe | Worst |
|---|---|---|---|
| What interrupts | The horizon at both ends, avoided by timing; the smooth path-loss swing; a fast tumble or a shallow rotation swing; the troposphere at the ends; single scintillation fades within a patch; the brief enhancement along the irregularities; loading by other users at its mildest | A deep fade of tens of seconds (RS-44, a slow tumble, a Faraday or reflection null); a gate; a site suppression; a disturbed stretch at the low end; loading by other users at its heaviest | A transponder that stops; a mask not allowed for, or a pass that never clears it; a whole pass inside a disturbed region; a link connected in 14 % of minutes; RS-44's fades at their worst |
| Depth | 8.0–10.6 dB from 10° to zenith; 1–3 dB measured swing; nulls by law | For RS-44, about 20 dB `[operator report]` and at least 12–21 dB `[measured; one pass, one receiver, uncalibrated]`, a reading of two accounts and one recorded pass `[review inference]`; up to about 10 dB at one site; complete in the gate | Complete; fading at VHF saturated on most evenings `[standard; measured on geostationary paths]` |
| Length of one loss | 0.2–0.5 s (fast tumble, below −10 dB); 30–139 s at each end (troposphere) | 10 s to a minute or more; about 5 s (gate); 1–6 min (site); 38–400 s (disturbed stretch) | The rest of the pass; up to 35 min of eclipse; the whole pass |
| Time between losses | 1–2.5 s; once at each end | Two within 143 s in one record; about 2 s (gate); one or two per pass | No return within the pass |
| Share of the pass with signal | 64–74 % of an overhead pass is above 10° (*derived here*: 100 less 36, 31 and 26 %) | 26–48 % (case 1 below); 2.1–3.0 min in 2 s pieces (case 2) | Nothing after a stop; 14 % of one-minute windows in the one system measured |

SP's own table of losses ranks four causes across tiers or outside this note's first reading: RS-44 with its attached stage as severe to worst, loading by other users as moderate to severe, single scintillation fades as moderate within a patch, and the brief enhancement as moderate ([SP §8][sp-8]). The table above places each accordingly.

**Compound cases behind the table.** Each combines findings above; the products assume independent causes, which no source establishes `[review inference throughout]` ([SP §7][sp-7]).

1. **A rotating satellite on a low pass with an antenna that favours the zenith.** A 1,340 km pass peaking at 20° is above 10° for 10.8 of its 18.1 minutes, and operators report almost no signal below 10° on such antennas `[operator report]`. If rotation leaves the signal within 10 dB of its peak 80 % of the time, about 48 % of the pass carries signal. At the rate of the 24 December series (three words in seven within 3 dB), about 26 %: 4.6 minutes in pieces of tens of seconds (*derived here*: 10.8 × 3/7; SP prints 4.7 from the rounded share).
2. **A gated transponder.** The TO-108 cycle leaves 2.1–3.0 minutes of signal, in 2 s pieces, from the 7.4–10.6 minutes a 500–800 km overhead pass spends above 10°.
3. **A poleward pass in a storm at mid-latitude.** The scintillating stretch is the last 5–40 % of the pass, where path loss is 8–11 dB above its zenith value. Inside it fades last 10–100 ms and come several times a second.
4. **An equatorial evening.** The pass may lie inside one patch from horizon to horizon, with fading at VHF saturated on most evenings `[standard; measured on geostationary paths]` and about 21–42 Faraday nulls on linear antennas at 50–100 TECU ([earlier satellite note][n40-comp]).
5. **A transponder that stops, and a shared scheduled system.** Nothing sent after a stop arrives. The Swarm figure is a compound case observed directly.

## 13. What this means for interruption tolerance

Everything in this section is inference. The readings of the review are SP's ([SP §9][sp-9]); setting them against the layout is this note's. It states what the durations imply and proposes no design.

The first three columns are the [synthesis brief's][synth-scales] scales of the layout; the last places the satellite losses. The two waveforms flown had tones of 16 ms and 1.28 s and words of 20.48 s and 122.88 s. Their group spans would be 143 s for seven of the short words and, under the present rule, 492 s for the four long ones ([CALC §2][calc-2]).

| Scale | Size | A loss of this length | Satellite losses at this scale |
|---|---|---|---|
| Tone | 16 ms to 1.28 s; thousands of seconds below 9 kHz | Shorter: attenuates every tone alike | Against 1.28 s tones: scintillation fades and fast-tumble nulls of 0.06–0.5 s. Against 16 ms tones: only the shortest scintillation fades |
| Stripe (width × tone) | 0.1 s to 9 s at width seven | Between tone and stripe: falls on single tones of whichever words hold those slots | Against 1.28 s tones: nulls of 1–2 s every 5–10 s, the TO-108 gate, FT4 keying by other users, New Mexico's runs of 1.3–5.1 s without a tone. Against 16 ms tones: scintillation fades of 13–100 ms |
| Word | 5 s, 20 s, 123 s, 1,024 s, hours | | A 5 s or 20 s word lies wholly inside an RS-44 fade, a slow-tumble null, a Faraday or reflection null. A 123 s word is matched by a site suppression, a disturbed stretch and the 73 s of near silence at New York |
| Group span (width × word) | Up to 143 s, 287 s, 573 s or 1,024 s by profile | Between stripe and group: costs every word of the group the same share | The whole 24 December series; the dip of about a minute; New York's runs of 7.7–15.4 s; mask clearing of 70–351 s; a disturbed stretch of 38–400 s |
| Message | One group up to seven words; then several groups | Longer than a group: removes whole words, which nothing rebuilds | A transponder stop; setting; an eclipse of up to 35 min; a pass that never clears the mask |

1. **Short against a word: only the fast fades.** Scintillation fades and a fast tumble are the only losses much shorter than a 5 s word. Inside a scintillating patch a word of seconds holds tens to hundreds of independent fades, and what matters there is the region's duration and the Doppler width ([SP §9][sp-9], item 6). A fast tumble puts far fewer in a word: nulls 1–2.5 s apart make two to five in a 5 s word (*derived here*: 5 s divided by 2.5 s and by 1 s). A fade that covers part of an interval the receiver integrates coherently leaves the square of the remaining share of that interval, not the share ([CALC §1.2][calc-12]). That interval is one look, the stretch the receiver integrates coherently before it adds energies, and not a whole tone. A look is 16 ms, or 32 ms on the waveforms whose tone frequencies are 31.25 Hz apart ([RC §2.3][rc-23]), and the 1.28 s tone flown on 26 December is 40 looks of 32 ms ([RC §2.6][rc-26]). A fade of 0.06–0.5 s inside such a tone covers about 2 to 16 looks (*derived here*: 0.06 and 0.5 s divided by 0.032 s) and costs its share of the tone. The squared cost falls only on a look that a fade covers in part, as the shortest scintillation fades of 13 ms do, or on a longer coherent window on paths where the receiver uses one.
2. **Comparable with a word or a group of seven words: nearly everything else.** Losses longer than a short word are ordinary, and they come in one or a few stretches. A word sent in one block inside such a stretch receives nothing, and margin does not help it. On 24 December words 4 and 7 arrived at least 14.6 and 21.2 dB below the strongest word, as in sections 5 and 11. Against the measurement note's reference of 1, which the strongest word exceeded by 1.5 dB, the same two words are at least 13.2 and 19.7 dB down (*derived here*: 10 log10 of 0.048, 0.011 and 1.408). Shared evenly, the seven levels average 0.52 of the reference, 2.8 dB below it (*derived here*: 10 log10 0.52) ([RC §4.3][rc-43]). On 26 December even sharing would have given each word 38.4–38.5 dB at New Mexico and 33.5–34.8 dB at New York, at or above the 29.7–33.2 dB of the weakest word New York decoded `[derived]` ([MEAS §2.6][meas-2]). Neither figure shows that a receiver would have decoded: those layouts were not sent.
3. **Comparable with a whole message: the mask, the site and the disturbed stretch.** A 10° mask at 1,340 km lasts 164–307 s, which is 33–62 % of a message of four 123 s words (*derived here*: 164 / 491.52 and 307 / 491.52). On stated conditions, the energy rule turns a margin of M dB into tolerance of any loss that leaves 10^(−M/10) of a word's energy: a loss of half at 3 dB, of 95 % at 13 dB ([CALC §1][calc-1]; [conditions][calc-12]). The sixth condition was added late in the pass: the surviving tones must still tell the words apart. At a 13 dB loss a word of 96 tones, the size flown on 26 December, keeps five tones, and the wrong word nearest to it then shares two of them at the median (2.2 dB of separation loss, 4.0 dB in one case in ten), so a few-tone word is not protected by its energy alone at large margins `[derived]`. In 4.3 × 10⁻⁴ of the cases drawn for 32 tone positions, the surviving tones could not tell the true word from a rival at all. These figures are geometry for random draws of the label equations, not a failure rate ([CALC §5][calc-5]). The shares of time lost found here are 71 % for the gate, 57 % of the 24 December record more than 6 dB down, 86 % of minutes in the Swarm study, and half or more of a typical pass below 10–20°. As energy these are 3–9 dB, used up by absence alone before any noise margin remains.
4. **Longer than any message: stops and setting.** Nothing sent after a stop arrives, so only what was already sent can count. Where an obstruction is slow against the message, the calculations find that nothing helps but margin and time ([CALC §3][calc-3]). The pass also bounds the message: a mean pass above 10° of 5.8–12.6 minutes holds 2.8 to 6.2 words of 122.88 s or 17 to 37 of 20.48 s (*derived here*: 348–756 s divided by the word length).
5. **Regular losses can coincide with a regular layout.** The gate (7 s) and a fast tumble (1–8 s) are near-periodic, and no source gives a stable period. The calculations agree with the review on the gate's cost: 5.44 dB on average in both, and 5.77–5.80 dB for the worst word of 1,280 tones under the present layout against SP's 5.73 dB for a 20.48 s word. An unmixed round-robin order loses every tone of some word when the gate period equals the stripe period; the present mixed order did not in the cases calculated. It still paid more than the average there. With words of 96 tones of 1.28 s and a gate half off whose period equals one stripe of four words, the loss averages 3.01 dB, yet the worst word of the present layout needs 7.04–7.78 dB for messages of 4 to 64 words `[derived]` ([CALC §2][calc-2]; [output][calc-layout], Table E).
6. **Losses between a tone and a stripe meet the limit of 96 tones per word.** With 1.28 s tones the gate, the 1–2 s nulls and the shorter runs of missed tones fall on single tones. For a loss scattered at that scale the worst of four words of 96 tones can be 1.91 dB short of its fair share when half the message is lost, and 3.82 dB short at three quarters, each exceeded with probability at most 10⁻³ `[bound]` ([CALC §4][calc-4]). The bound holds for words sent in stripes whose order is drawn independently for each stripe, and for a loss that does not depend on that placement. It treats a tone as kept or lost; New York's misses were often a tone a few decibels under the floor, which lies between the two.
7. **Some satellite losses fall outside what an energy margin covers** ([CALC §1.2][calc-12]). A lost interval must hold ordinary noise only, yet loading by a stronger user puts that user's signal in the transponder, and other narrow signals were present in 6–20 % of New Mexico's slots. Timing and frequency must be known, yet on 26 December the stock search, the modem's standard frequency search of ±291 Hz about the predicted centre, found nothing because the carrier lay about 406 and 1,615 Hz from that centre, and a late join lost the first word ([RC §4.1][rc-41]). No second receiver removes a loss on the uplink or at the satellite, and no record found measures the uplink alone. A quiet frequency assures nothing: every cause in section 11 except loading by other users acts on a channel with no other user.

The calculations model an idealised energy detector with known timing. The real receiver normalises and limits its energies and must first find the signal ([CALC, limits][calc-not]).

## 14. What this note does not establish

**About the phenomenon** ([SP §12][sp-not]).

- **No measured distribution of fade duration, interval or depth for any amateur linear transponder.** Sections 5 and 6 are all that was found for RS-44. Nothing comparable was found for AO-7, FO-29, JO-97, AO-73 or TO-108.
- **The 437 MHz rotation records do not transfer directly.** One site, ten passes, 2009, 10 cm satellites, a circular tracking antenna, one-second sampling and a usable range of 10–15 dB. They do not describe an omnidirectional station, 145 MHz, a transponder, or a satellite joined to a rocket stage.
- **The squared-cosine tables are a law, not a measurement.** Real patterns, shadowing and mixed polarisation were not measured in any source read.
- **Loading by other users is unquantified.** No source gives the decibels a weak user loses, how often, or a time constant.
- **Whether TO-108's cycle is a stable clock**, and how long it has persisted in that form.
- **How often transponders stop in mid-pass** from low voltage, eclipse or a mode change.
- **Burst statistics for Orbcomm, Argos and ship-identification links.** One search did not find them, which is not evidence that none exist.
- **The Swarm and packet-beacon figures are system-level.** They include protocol schedule, modem threshold, interference and satellite attitude.
- **Tropospheric fading and ducting at 145 and 435 MHz on a low-orbit path.** Crane 1976 used a nearly stationary source, and its band attribution was not verified in the text extracted. [Note 30][n30-7] of this pass gives the 400 MHz values as read from the plots of the scanned report, a fraction of a decibel (section 8).
- **The reflection strength and null depth of ground reflection** for omnidirectional antennas at either band.
- **The share of a pass that scintillates**, as a distribution, for any region. Section 9 rests on geometry, reports of where enhancements lie and two described equatorial passes.
- **Anything from the present solar cycle.** All ionospheric sources here date from 1975–1991.
- **Exact geometry.** Earth rotation, orbit eccentricity and station latitude are ignored, and RS-44's 1,175 × 1,511 km orbit is treated as 1,340 km circular.
- **The modem's response.** No source tested the modem, or any comparable weak-signal code, against these time structures.

**About the two RS-44 records** ([MEAS §3][meas-3]; [RC §8][rc-8]).

- How often such losses occur at any site, satellite or elevation; fading faster than about one second; an absolute level, path loss or margin; the cause of any loss.
- The depth of a missed slot on 26 December, which lies anywhere below about 14 dB over the noise bin.
- That striping would have rescued either message. A fitted simulation and the mean level make it plausible for 24 December. The present layout has never been transmitted, and no test read covers a receiver that joins a striped group late.
- Fade statistics. The repository holds one seven-point level series, one table of FT4 reports, operator accounts and assumed test patterns.

**Searches not run** ([SP §13][sp-13]): weather-satellite picture reception at 137 MHz against elevation; Argos and other 401 MHz data-collection uplinks by name; Lacuna Space and FOSSA Systems reports; observation data for RS-44 in the SatNOGS station network; optical light curves of Briz-KM rocket stages, which might bound RS-44's rotation independently of radio; later status of AO-73, JO-97, FO-29 and AO-7; the cause and history of TO-108's cycle; two papers on localized auroral enhancements, by title; recent equatorial bubble and polar-cap patch statistics; ducting on Earth-space paths; measured reflection coefficients for amateur satellite antennas.

**Sources named but not opened** ([SP §14][sp-14]): the current AMSAT mailing-list threads on RS-44 and on transponder gain control, which refused the fetch; three full texts refused by their host (believed to be a tumbling-rate paper, a beacon study sampled at 8 Hz, and 150 and 400 MHz beacon scintillation in the October 2003 storm); the full text of Chai et al. 2025; a 2023 paper using S4 from a 400 MHz low-orbit beacon; Fremouw et al. 1978, Rino 1979, Aarons 1982 and Kintner et al. 2007; two 1980 papers on auroral enhancements; beacon results over artificial irregularities and several conference items returned by search; the land-mobile handbooks at 870 MHz and above; sources used through the earlier pass and not re-opened (the AO-7 history, the FO-29 notice, the AO-73 pages, Recommendation ITU-R P.618-14); and the parts of three scanned reports beyond their first 100,000 characters. Figures in every source were unreadable, and numerals in scanned text can be wrong.

## 15. Open questions

**What remains unmeasured for RS-44** ([SP §10][sp-10]). No source found gives any of these:

1. The rotation period or periods of the satellite and stage, the axis, whether the motion is a steady spin or a tumble, and whether the period has changed since 2020.
2. Whether the fades are periodic at all. One operator says periodic, one says from time to time, and the 24 December record is too short and too coarse to tell.
3. The distribution of fade depth. About 20 dB is one operator's estimate; the recording gives two lower bounds.
4. The distribution of fade duration and of the time between fades, on any scale shorter than 20 s or longer than 143 s. The 26 December record adds 7.5 minutes at 1.28 s resolution on one pass, as detections above a floor and not as depths.
5. The share of a pass in a fade, and how it varies with the aspect of the pass.
6. Uplink and downlink separately: the antenna types, their polarisation and position, and whether the stage shadows one, both or neither. That more uplink power does not help suggests the downlink or the pair, but is not a measurement.
7. The transponder's gain control: whether it acts by part of the passband, its range in decibels, and its attack and release times.
8. Behaviour in eclipse and at low supply voltage. The repository's health note found no battery or power data.
9. Whether the fade is the same across the 60 kHz passband and on the 435.605 MHz beacon, which would let the beacon serve as a fade monitor.
10. The contribution of the ground station. The 24 December fall happened near 81° elevation at the transmitter, where a vertical or "eggbeater" omnidirectional antenna (the second is a pair of crossed loops) has its own null; no recording separates the two.

A calibrated record of the beacon's amplitude over several whole passes at more than one site, together with a station's own carrier through the transponder, would address items 1–6 and 9 `[review inference]`. The beacon is keyed, so its envelope needs peak-holding of the kind Voormansik used. Nearer to hand, the archived raw streams of 26 December and the public tone schedule would give a signed depth for every slot in place of a floor; that needs the modem's schedule code and was left for a later pass ([MEAS §7][meas-7]).

**Raised by the 26 December record.** Why did New York find nothing for 73 s at 9–15° elevation while New Mexico, also low, received? Did the dip seen at both sites have a common cause on the uplink or at the satellite? Why did higher elevation not give a stronger signal?

**Disagreements between sources that remain open** ([SP §15][sp-15]).

- **RS-44's fades: short or long, periodic or not, and why.** AMSAT says short and blames rotation of the stage; Meade gives 10–20 s and perhaps a minute; Baker says periodic and blames shadowing by the rocket body; the 24 December record shows at least 20–60 s. On 26 December the better receiver recorded no loss to below its detection floor lasting 10 s or more, and the one dip of about a minute was about 5 dB deep there (section 6). Baker gives the transponder width as 30 kHz, AMSAT as 60 kHz.
- **Measured swing against planning figures.** The 2–10 dB measured at 437 MHz is well below the 10–20 dB allowed in the earlier pass and the roughly 20 dB reported for RS-44. The measurement could not register deep or brief nulls, so the figures are not in direct conflict.
- **Inside the 437 MHz thesis.** Its text assigns the 1–1.5 minute period to one satellite under a figure captioned with another; its table is followed here. One satellite with working attitude control still shows a 30 s fluctuation, cause left open.
- **Elevation.** One study finds detection improving with highest elevation, one finds no dependence, one station received most frames below 30°, and on 26 December the lowest receiver did best. The systems differ, and none isolates elevation.
- **Scanned reports.** Crane 1976 gives different pairs of figures in its abstract and body, and neither sentence as extracted names the band. The direction of the auroral boundary's displacement, as extracted, is the reverse of the usual geometry. One equatorial pass has its scintillating stretch given both as six degrees of longitude and as about 20° of latitude.
- **Troposphere at 400 MHz: two readings of one report.** SP read a text extract of Crane 1976 and took from it 1–10 dB root-mean-square below 2°, with no band named. The vegetation review read the scanned plots and gives the 400 MHz five-minute values as 0.14–0.55 dB at 0.25–1° and 0.13–0.4 dB at 1–2° `[measured, read from a plot]` ([note 30][n30-7]). SP's own further points agree with the smaller figures: the large swings it attributes by band are at 7.3 GHz, and the slow 401 MHz variation below 1° was mainly ground reflection. The 1–10 dB is therefore not established as a depth near 435 MHz (section 8). The two reviews also describe the campaign differently, as 37 days here and as 19 data sets there, with 458 hours in both; the two need not conflict. Found when this note was checked against its sources ([audit][audit]).
- **Causes named in the Swarm study.** The paper lists precipitation and cloud among the causes of variation on its VHF links and offers no measurement that separates weather from other causes. The ITU-R texts read in the earlier pass treat tropospheric attenuation below 1 GHz as negligible except at low elevation.
- **The packet-beacon campaign.** The text of Zhao et al., as extracted, describes 60 passes over ten months; a search summary of the same paper speaks of a 90-day campaign. Its loss of up to 90 % has no stated conditions.
- **Swarm pass lengths.** The study's passes of 14–45 minutes exceed the 11.5–21.4 minutes one satellite spends above the horizon, so its "pass" is not one geometric pass (section 10).

**Against the research brief.** The brief's repeated fading that obstructs much of many ten-bit words is supported for 20 s words on RS-44 by one record. For 123 s words SP found the 26 December test neutral, because all four words were recovered at one site; MEAS adds that their energies differed by 5.4–5.6 dB there and that the other site lost the first word. The brief says a receiver joined after the first word; the record says during it, 48.7 s in ([corrections][synth]). The brief's stations are mostly omnidirectional, while the only measured amplitude records from outside the repository used a tracking directional antenna.

[sp]: reviews/review-satellite-path-interruption-time-structure.md
[sp-out]: reviews/scripts/review-satellite-path-interruption-time-structure.out.txt
[sp-12]: reviews/review-satellite-path-interruption-time-structure.md#12-labels-and-terms
[sp-21]: reviews/review-satellite-path-interruption-time-structure.md#21-how-long-a-pass-is-and-how-much-of-it-is-low
[sp-22]: reviews/review-satellite-path-interruption-time-structure.md#22-most-passes-are-low-passes
[sp-23]: reviews/review-satellite-path-interruption-time-structure.md#23-clearing-a-mask-rising-over-terrain
[sp-24]: reviews/review-satellite-path-interruption-time-structure.md#24-the-slow-swing-of-path-loss
[sp-31]: reviews/review-satellite-path-interruption-time-structure.md#31-measured-rotation-fading-at-437-mhz-voormansik-2009
[sp-32]: reviews/review-satellite-path-interruption-time-structure.md#32-other-records-of-rotation-and-tumble
[sp-33]: reviews/review-satellite-path-interruption-time-structure.md#33-what-one-rotation-null-looks-like-in-time
[sp-34]: reviews/review-satellite-path-interruption-time-structure.md#34-rs-44-everything-found-on-the-time-structure
[sp-35]: reviews/review-satellite-path-interruption-time-structure.md#35-gating-to-108
[sp-36]: reviews/review-satellite-path-interruption-time-structure.md#36-gain-sharing-undervoltage-eclipse-and-mode-switching
[sp-4]: reviews/review-satellite-path-interruption-time-structure.md#4-measured-loss-statistics-on-low-orbit-vhf-and-uhf-links-to-simple-stations
[sp-51]: reviews/review-satellite-path-interruption-time-structure.md#51-ground-reflection
[sp-52]: reviews/review-satellite-path-interruption-time-structure.md#52-troposphere
[sp-61]: reviews/review-satellite-path-interruption-time-structure.md#61-two-time-scales
[sp-62]: reviews/review-satellite-path-interruption-time-structure.md#62-auroral-and-sub-auroral-passes
[sp-63]: reviews/review-satellite-path-interruption-time-structure.md#63-equatorial-passes
[sp-64]: reviews/review-satellite-path-interruption-time-structure.md#64-faraday-nulls-in-time
[sp-7]: reviews/review-satellite-path-interruption-time-structure.md#7-compound-cases-within-one-pass
[sp-8]: reviews/review-satellite-path-interruption-time-structure.md#8-table-of-losses-by-cause
[sp-9]: reviews/review-satellite-path-interruption-time-structure.md#9-what-the-evidence-favours-and-rules-out
[sp-10]: reviews/review-satellite-path-interruption-time-structure.md#10-what-remains-unmeasured-for-rs-44
[sp-11]: reviews/review-satellite-path-interruption-time-structure.md#11-sources
[sp-not]: reviews/review-satellite-path-interruption-time-structure.md#12-what-this-review-does-not-establish
[sp-13]: reviews/review-satellite-path-interruption-time-structure.md#13-searches-not-run
[sp-14]: reviews/review-satellite-path-interruption-time-structure.md#14-sources-named-but-not-opened
[sp-15]: reviews/review-satellite-path-interruption-time-structure.md#15-contradictions-and-doubts
[meas]: measurements/rs44-20261226-fade-record/README.md
[meas-out]: measurements/rs44-20261226-fade-record/fade_record.out.txt
[meas-1]: measurements/rs44-20261226-fade-record/README.md#1-what-was-measured
[meas-2]: measurements/rs44-20261226-fade-record/README.md#2-findings
[meas-3]: measurements/rs44-20261226-fade-record/README.md#3-what-this-does-and-does-not-support
[meas-4]: measurements/rs44-20261226-fade-record/README.md#4-method
[meas-5]: measurements/rs44-20261226-fade-record/README.md#5-checks
[meas-6]: measurements/rs44-20261226-fade-record/README.md#6-limits
[meas-7]: measurements/rs44-20261226-fade-record/README.md#7-a-better-measurement-that-was-not-made
[rc]: reviews/review-repository-interleaving-and-field-evidence.md
[rc-23]: reviews/review-repository-interleaving-and-field-evidence.md#23-the-width-rule
[rc-26]: reviews/review-repository-interleaving-and-field-evidence.md#26-worked-examples
[rc-41]: reviews/review-repository-interleaving-and-field-evidence.md#41-on-air-transmissions
[rc-42]: reviews/review-repository-interleaving-and-field-evidence.md#42-other-recorded-evidence-of-level-variation-on-rs-44
[rc-43]: reviews/review-repository-interleaving-and-field-evidence.md#43-replays-and-simulations
[rc-44]: reviews/review-repository-interleaving-and-field-evidence.md#44-for-each-failure-what-would-have-changed-the-outcome
[rc-45]: reviews/review-repository-interleaving-and-field-evidence.md#45-what-the-repository-knows-about-real-interruptions
[rc-8]: reviews/review-repository-interleaving-and-field-evidence.md#8-what-this-review-does-not-establish
[calc]: calc/README.md
[calc-1]: calc/README.md#1-the-energy-rule-for-one-word
[calc-12]: calc/README.md#12-conditions
[calc-2]: calc/README.md#2-retained-energy-of-the-worst-word-by-layout
[calc-3]: calc/README.md#3-delivery-through-random-obstruction
[calc-4]: calc/README.md#4-scattered-loss-and-the-number-of-tones-per-word
[calc-5]: calc/README.md#5-how-many-labels-must-survive
[calc-layout]: calc/layout_retained_energy.out.txt
[calc-not]: calc/README.md#what-these-calculations-do-not-establish
[brief]: reviews/research-brief.md
[synth]: reviews/synthesis-brief.md#corrections-to-the-research-brief
[synth-scales]: reviews/synthesis-brief.md#scales-of-the-layout-for-the-closing-section-of-each-note
[audit]: reviews/audit-notes-30-40.md
[n30-7]: 30-vegetation-wind-and-walking.md#7-clear-air-turbulence-on-its-own
[n40]: ../../satellite/Fable-5.2/40-propagation-fading-and-noise.md
[n40-rot]: ../../satellite/Fable-5.2/40-propagation-fading-and-noise.md#satellite-rotation-spans-three-orders-of-magnitude-and-rs-44s-period-is-not-known
[n40-far]: ../../satellite/Fable-5.2/40-propagation-fading-and-noise.md#faraday-rotation-is-a-2-m-problem-for-linear-antennas
[n40-gnd]: ../../satellite/Fable-5.2/40-propagation-fading-and-noise.md#ground-reflections-blockage-and-low-elevation-at-a-fixed-omni-antenna
[n40-tones]: ../../satellite/Fable-5.2/40-propagation-fading-and-noise.md#tones-and-coherent-windows
[n40-comp]: ../../satellite/Fable-5.2/40-propagation-fading-and-noise.md#compound-worst-cases-the-evidence-supports
[m24]: ../../satellite/Astra-6.3/measurements/rs44-matrix-20261224/README.md
[src-voormansik]: https://portia.astrophysik.uni-kiel.de/~koeppen/GENSO/docs/VoormansikThesis.pdf
[src-ren]: https://par.nsf.gov/servlets/purl/10578570
[src-zhao]: https://arxiv.org/abs/2505.24140
[src-vsb]: https://lora.vsb.cz/?p=9075
[src-chai]: https://api.openalex.org/works/doi:10.1145/3730567.3764496
[src-fernandez]: https://upcommons.upc.edu/bitstream/handle/2117/335069/09187602.pdf;sequence=3
[src-dascal]: https://manuscript.isc.ac/Inventory/49/1770576.htm
[src-huang]: https://digitalcommons.usu.edu/smallsat/2018/all2018/478
[src-crane76]: https://archive.org/stream/DTIC_ADA031575/DTIC_ADA031575_djvu.txt
[src-fremouw]: https://archive.org/stream/DTIC_ADA110773/DTIC_ADA110773_djvu.txt
[src-basu-wb]: https://archive.org/stream/DTIC_ADA111871/DTIC_ADA111871_djvu.txt
[src-basu-eq]: https://archive.org/stream/DTIC_ADA103898/DTIC_ADA103898_djvu.txt
[src-basu-hilat]: https://archive.org/stream/DTIC_ADA200761/DTIC_ADA200761_djvu.txt
[src-aarons]: https://archive.org/stream/DTIC_ADA013785/DTIC_ADA013785_djvu.txt
[src-mokole]: https://archive.org/stream/DTIC_ADA239534/DTIC_ADA239534_djvu.txt
[src-rs44]: https://www.amsat.org/two-way-satellites/rs-44/
[src-to108]: https://www.amsat.org/two-way-satellites/to-108/
[src-live]: https://www.amsat.org/live-linear-satellites/
[src-baker]: https://www.rac.ca/mivahih/2023/10/November2023TCA_small.pdf
[src-meade]: https://r3radioresearch.com/p/ft4-satellite-operations/
[src-miller]: https://amsat.org/articles/g3ruh/102.html
[src-stoetzer]: https://mail.amsat.org/archives/pipermail/amsat-bb/2015-July/054255.html
[src-gm4ihj]: https://www.amsat.org/amsat/ftp/articles/satgen/sgen402.txt
