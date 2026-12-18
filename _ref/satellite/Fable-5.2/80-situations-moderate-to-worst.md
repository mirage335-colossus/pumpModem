# Situations from moderate to worst: what a receiver would face on a satellite pass

17 December 2026 · cross-cutting synthesis of the evidence reviews and theoretical calculations, with no new web research · research only: no modem code changed

Built from the theoretical [residual budget][calc-rb] and its [program][calc-rb-py], the [pass kinematics][calc-dk], the [tone-loss tables][calc-tl] and the [shared-visibility tables][calc-sv], indexed in the [calculation README][calc]; and from the evidence reviews on [orbit prediction accuracy][r-op] (OP), [compensation practice][r-dc] (DC), [kinematics][r-dk] (DK), [estimation][r-es] (ES), [orbit refinement][r-or] (OR), [satellites][r-lt] (LT), [link budget and rules][r-lb] (LB), [propagation][r-pf] (PF), [station hardware][r-ic] (IC), [software and data][r-sw] (SW) and the [repository context][r-mm] (MM). The topic notes [10][n10], [20][n20], [30][n30], [40][n40], [50][n50], [60][n60], [65][n65] and [70][n70] carry the detail behind each paragraph here.

This note asks one question of every situation: after both stations have corrected their own hop from an orbit prediction, what is left for the receiver, and what else is wrong at the same time? **The answer separates into three parts that behave differently. A constant frequency error, set by the satellite's translation oscillator and the two radios, is 66 Hz in the best-calibrated case and kilohertz when nothing has been calibrated. A part that follows the Doppler-rate curve is set by one timing error, 0.15 to 0.65 s (13 to 114 Hz in the cases computed, which take the upper end of each planning range) for elements under a day old and seconds (kilohertz on a low satellite) for elements a week old. A drift of 1 to 4 Hz/s in the moderate cases comes mostly from the radios and the transponder, not from the orbit.** None of this is a measurement of the modem: the budget is theoretical, several of its inputs are assumptions, and no satellite path has been tested. Fading, the link level and the hours when no satellite is in view are separate from frequency and are often the harder limits.

## How to read the figures

- **Labels** are the reviews' own: `[measured]`, `[derived]`, `[modelled]`, `[standard]`, `[documentation]`, `[operator report]`, `[review inference]`. Figures from `calc/` are `[modelled]` and theoretical. *Derived here* marks arithmetic done in this note. A label with "one pass" or "one unit" means exactly that.
- **Situation keys** (M1, S3, W2 and so on) are those of the [residual budget output][calc-rb]: M moderate, S severe, W worst found in the evidence, H a hypothetical orbit.
- **Terms.** The *timing error* δt is the sum of every error that moves the predicted Doppler curve earlier or later: the satellite's along-track position error, the computer clock, uncalibrated delay in the audio and radio-control path, and the station position error expressed as time. The *residual* is what remains after the prediction is applied. The *translation oscillator* is the satellite's frequency-conversion oscillator. *Offset* is a frequency error; *drift* is its rate of change. A *word* is the modem's ten-bit unit of 32 tones: 5.12 s at 160 ms tones, 0.512 s at 16 ms tones, in one copy.
- **Linear sum** adds the magnitudes of all terms and is an upper bound that no single geometry reaches. Where a range of search is named beside a total, that is arithmetic on the ranges the application declares ([MM §2][r-mm]); none has been run on a satellite path.
- **The orbit examples** are round-number orbits, named "-like" for the satellite they resemble. They are not the elements of a real satellite.

## The scale with no correction

With neither station correcting, two stations on an inverting 145.9/435.1 MHz transponder see a net shift bounded by the sum of the two bands times the largest range rate, and a net rate of up to the higher band's full rate `[modelled]` ([budget Table E][calc-rb]; the same bound is derived in [DK §6][r-dk]):

| Orbit example | Bound on net shift | Largest net rate | Movement in one 5.12 s word |
| --- | ---: | ---: | ---: |
| 400 km circular | ±13.4 kHz | 185 Hz/s | 950 Hz |
| 500 km circular | ±13.8 kHz | 159 Hz/s | 814 Hz |
| 800 × 1320 km (FO-29-like), perigee | ±13.2 kHz | 95 Hz/s | 488 Hz |
| 1175 × 1510 km (RS-44-like), perigee | ±11.9 kHz | 56 Hz/s | 285 Hz |
| 1450 km circular (AO-7-like) | ±11.5 kHz | 43 Hz/s | 221 Hz |
| 250 × 6000 km example, perigee | ±16.2 kHz | 421 Hz/s | 2.16 kHz |

Movement is *derived here* as rate × 5.12 s, except the 500 km row, which is the simulated 814 Hz of the [kinematics Table 3][calc-dk]; the simulated RS-44-like 87° pass gives 271 Hz where the peak-rate product gives 285 Hz. The uncorrected signal therefore crosses the whole of a 2.4 kHz SSB passband several times in a pass and moves by tens to hundreds of the modem's tone spacings inside one word. At 160 Hz/s a 160 ms tone loses 4.2 dB to the sweep alone and a 16 ms tone nothing measurable `[modelled]` ([tone-loss Table 3][calc-tl]). Tuning only the higher band by hand, the usual manual practice, still leaves the signal walking 4.5 to 6.9 kHz over a pass, with operator jumps `[derived]` ([DC §10][r-dc]); that is not a basis for a narrow data mode. Everything below assumes a prediction is applied.

## What a prediction leaves behind

The [residual budget][calc-rb] adds, term by term, what is left at the receiver when both stations correct their own hop, the "constant frequency at the satellite" convention ([DK §6][r-dk]; [DC §1][r-dc]). Its geometry is theoretical. Its inputs are taken from the reviews where a figure exists and are otherwise assumptions, named in the output.

| Key | Situation | Offset, linear sum | Constant part | Part following the rate curve | Drift | Narrowest declared range that encloses the sum |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| M1 | RS-44-like, 30° pass, elements under a day old, station and satellite calibrated | 80 Hz | 66 Hz | 13 Hz | 1.3 Hz/s | guarded coded MFSK, ±593.75 Hz |
| M2 | the same, overhead at perigee | 90 Hz | 66 Hz | 23 Hz | 1.4 Hz/s | guarded coded MFSK |
| M3 | RS-44-like, overhead, nothing calibrated (translation ±2 kHz assumed) | 2.3 kHz | 2.3 kHz | 23 Hz | 1.4 Hz/s | wide receive IF, ±3.5 kHz |
| M4 | RS-44-like, overhead, elements a week old | 160 Hz | 66 Hz | 93 Hz | 1.7 Hz/s | guarded coded MFSK |
| M5 | AO-7-like mode B, overhead, radios at specification, translation ±1 kHz assumed | 1.3 kHz | 1.3 kHz | 18 Hz | 1.3 Hz/s | wide-offset profile, ±1.65 kHz |
| M6 | 500 km, 30° pass, elements under a day old, calibrated | 129 Hz | 66 Hz | 62 Hz | 2.8 Hz/s | guarded coded MFSK |
| M7 | the same, overhead | 181 Hz | 66 Hz | 114 Hz | 3.8 Hz/s | guarded coded MFSK |
| S1 | RS-44-like, overhead, elements 30 days old (severe) | 738 Hz | 66 Hz | 671 Hz | 4.6 Hz/s | wide-offset profile |
| S2 | 500 km, overhead, passband displaced 15 kHz and not calibrated | 15.4 kHz | 15.3 kHz | 114 Hz | 3.8 Hz/s | none |
| S3 | 500 km, overhead, elements three days old | 603 Hz | 66 Hz | 536 Hz | 9.2 Hz/s | wide-offset profile |
| S4 | 500 km, overhead, elements a week old (severe) | 2.1 kHz | 66 Hz | 2.1 kHz | 29 Hz/s | wide receive IF |
| S5 | 500 km, overhead, six-character locators and clocks 1 s off at both stations | 788 Hz | 316 Hz | 471 Hz | 8.4 Hz/s | wide-offset profile |
| W1 | 400 km decaying, overhead, elements a day old | 802 Hz | 66 Hz | 735 Hz | 14 Hz/s | wide-offset profile |
| W2 | the same, severe to worst | 4.0 kHz | 66 Hz | 3.9 kHz | 62 Hz/s | wide EME IF, ±9.5 kHz |
| H1 | hypothetical 250 × 6000 km, overhead at perigee, timing error 1 s | 517 Hz | 66 Hz | 450 Hz | 14 Hz/s | guarded coded MFSK |
| H2 | the same, timing error 10 s | 4.3 kHz | 66 Hz | 4.2 kHz | 126 Hz/s | wide EME IF |

All `[modelled]` ([budget Tables C and D][calc-rb]). Four readings follow, each a `[review inference]` of this note.

- **The constant part is a calibration question, not an orbit question.** In the calibrated rows it is 66 Hz: 25 Hz of translation error and 0.07 ppm at each radio. The 25 Hz is the calibration one operator called desirable ([DK §6][r-dk]), assumed achieved; the 0.07 ppm is the IC-7100's service adjustment tolerance of ±30 Hz at 440 MHz `[documentation]` ([IC §3][r-ic]). At the radio's ±0.5 ppm specification the two radios alone contribute 291 Hz across the two bands `[derived]` ([IC summary][r-ic]). An uncalibrated translation oscillator contributes kilohertz: about 4 kHz was measured on FO-29 on one pass `[measured]` ([DC §6.1][r-dc]), two operators' 2018 calibration files imply 1.0 and 1.5 kHz for the same satellite `[operator report]`, `[derived]` ([LT §7][r-lt]; [note 85][n85]), and up to 15 kHz is documented for the FUNcube-1 passband when cold ([LT §7][r-lt]). The reviews do not reconcile the FO-29 figures. **For RS-44, the one continuously available low-orbit transponder, no translation error has been measured**, so the ±2 kHz of row M3 is an assumption.
- **The curve-following part is one number.** Element error is almost entirely along the track `[measured]` ([OP summary][r-op]), and the clock, latency and position errors act the same way. For elements under a day old the reviews' planning ranges are 0.15 to 0.35 s above 700 km and 0.25 to 0.65 s at 450 to 600 km; at a week they are 0.8 to 1.6 s and 2 to 5 s, with 3 s and 10 to 13 s as the severe values `[review inference]` ([OP §2.3][r-op]). These ranges rest on a few well-tracked satellites and on Starlink, not on any amateur transponder satellite.
- **In the moderate rows most of the drift does not come from the orbit.** The two radios' reference drift is 1.2 Hz/s at half the application's planning figure for each radio, and a transponder drifting like the one FUNcube beacon measured adds 1.2 Hz/s more. The orbit term is 0.03 to 0.10 Hz/s for the RS-44-like rows with fresh elements (0.44 Hz/s with week-old ones, M4) and 0.4 to 1.3 Hz/s at 500 km, where on the overhead pass (M7) it is the largest single term at 1.3 Hz/s against 1.2 Hz/s each for the transponder and the radios. The application already plans for about 1.8 Hz/s from an IC-7100 pair at 450 MHz ([MM §3][r-mm]). Whether its drift search works as planned on a path that also fades is not established.
- **The sender matters as much as the receiver.** On a 70 cm uplink (AO-7 mode B, AO-73, JO-97) the sender's timing and reference errors act at 435 MHz and the receiver's at 146 MHz. In row S5 the sender's poor clock and locator contribute 275 Hz and the receiver's 92 Hz. A receiver cannot improve the sender's station.

How much timing error a word tolerates depends on the square of the tone length. Movement during a 32-tone word, in tone spacings, is 32 × drift × T² for tone length T. The timing error at which that movement reaches half a tone spacing at closest approach of an overhead pass, at 435.1 MHz `[modelled]` ([budget Table B][calc-rb]):

| Orbit example | 160 ms tones | 64 ms tones | 32 ms tones | 16 ms tones |
| --- | ---: | ---: | ---: | ---: |
| 400 km circular | 0.21 s | 1.3 s | 5.4 s | 21 s |
| 500 km circular | 0.30 s | 1.9 s | 7.5 s | 30 s |
| FO-29-like, perigee | 0.82 s | 5.1 s | 20 s | 82 s |
| RS-44-like, perigee | 2.2 s | 14 s | 55 s | 222 s |
| AO-7-like | 3.6 s | 22 s | 90 s | 359 s |
| 250 × 6000 km example, perigee | 0.05 s | 0.31 s | 1.2 s | 4.9 s |

On a 30° pass each figure is about three times larger, and at 145.9 MHz three times larger again. This is the tolerance of a receiver that searches one offset per word and no drift. A receiver that also searches a drift per word is left with the curvature only: for a 1 s timing error on the 500 km overhead pass, 0.2 Hz in a 5.12 s word and 1.4 Hz in a 12.8 s word `[modelled]` ([kinematics Table 3][calc-dk]). Shorter tones cost sensitivity for a fixed number of copies; that trade is in [note 65][n65].

## Moderate situations

**RS-44 with elements under a day old, a quiet mid-latitude path, a careful station (M1 to M3).** This is the best case that exists in December 2026. RS-44 is continuously on, has a beacon, and is high enough that its largest rate is about 56 Hz/s at 435 MHz and its elements age slowly ([LT §2][r-lt]; [OP §2.3][r-op]). The curve-following residual is 13 to 23 Hz at the upper end of the planning range. The constant part is unknown until someone measures it. The drift is 1.3 to 1.4 Hz/s and is mostly the radios. What is not benign:

- RS-44 never separated from its upper stage, and AMSAT warns of strong signals with short, deep fades `[documentation]`; no rotation period or fade depth has been published ([PF summary][r-pf]; [LB §1][r-lb]).
- The one field measurement on it found the computer-corrected beacon deviating by up to about 350 Hz on an 85° pass and 200 Hz on a 9° pass from its value at closest approach `[measured]` (two passes), while FT4 through the transponder still decoded ([DC §6.1][r-dc]; [LB summary][r-lb]). That is a one-hop measurement of the beacon, not of the transponder. Its authors did not analyse it. A pure timing error would need about 9 s to produce 350 Hz at this height `[derived]`, which is large for current elements, so a drift in the satellite or the receiver is as likely (the review's words are "a transponder or receiver drift") `[review inference]` ([DC §6.1][r-dc]). One second-hand operator report from 2021, not opened, says Doppler calibration held within 10 Hz on RS-44 against 40 to 60 Hz on two other satellites `[operator report]` ([LB §6][r-lb]). It is several times what rows M1 and M2 allow on the downlink for a calibrated station. If the transponder's translation moves as the beacon did, the budget's 0.1 Hz/s and constant-f₀ assumptions are optimistic for RS-44.
- The uplink is at 2 m, where Faraday rotation gives roughly 1 to 6 polarisation nulls per pass with linear antennas at low electron content and more at high `[derived]` (a smooth-ionosphere model; the review labels the count an upper bound), and where man-made noise at the receiving end of other links is highest ([PF summary][r-pf]).
- Two stations 1,000 km apart share about 4.2 to 4.6 windows a day totalling 53 to 56 minutes on an orbit of this class, and the longest wait between windows is 10 to 13 hours `[modelled]` ([shared visibility][calc-sv]).

**AO-7 mode B (M5).** The slowest dynamics of the low-orbit set (43 Hz/s at 435 MHz), and the weakest guarantees. The satellite has run from its solar panels alone since 2002, works only in sunlight, changes mode at irregular hours, and its downlink may be frequency-modulated when the supply sags `[documentation]` ([LT §3][r-lt]; [LB §1][r-lb]). That last effect is a frequency disturbance common to every signal in the passband and is not quantified in any source read. Its rotation is slow, about 20 minutes a turn `[documentation]` ([PF summary][r-pf]). Its mode B uplink is at 432.1 MHz, outside the present 435–438 MHz satellite segment; United States operation relies on a 1974 waiver `[documentation]` ([LT §3][r-lt]). Row M5 uses 435.1 MHz in its place, 0.7 % high.

**A 450 to 600 km CubeSat with elements under a day old (M6, M7).** JO-97 and AO-73 are the examples. The rate is three times RS-44's, the timing error grows about twice as fast at one day and three to four times as fast at a week (*derived here* from the planning ranges), and the uplink is on the higher band, so the sender's errors count in full. The curve-following residual is 62 to 114 Hz and the drift 3 to 4 Hz/s. JO-97 has no working beacon. AO-73's transponder is on only in eclipse, it spins at about 30 turns a minute, and its passband moves with temperature ([LT §2, §7][r-lt]). Passes are short: two stations at one site share about 18 minutes a day, and 11 minutes at 1,000 km separation `[modelled]` ([shared visibility][calc-sv]).

## Severe situations

**Elements several days old.** Above 700 km a week costs about 1.6 s and the curve-following residual stays near 100 Hz (93 Hz in M4, 160 Hz with the constant part); a month is still inside a kilohertz in the severe column (S1). At 450 to 600 km three days cost up to 3.3 s and 536 Hz (S3), and a week 2 to 13 s and up to 2.1 kHz with 29 Hz/s of drift (S4). Older sets at these heights are worse than any row computed: the review's table gives 13 to 33 s (severe) at two weeks and 10 to 16 s (moderate) or 40 to 85 s (severe) at a month, with "worst" entries of 10 to 40 km on a storm day, more than 100 km at three days in a storm, 300 km or more at a week and thousands of kilometres at a month `[review inference]` ([OP §2.3][r-op]). The two-week and one-month rows rest on one satellite at solar minimum and on fits extrapolated past their range, and are orders of magnitude. At tens of seconds the rate × δt estimate no longer applies and the error approaches the uncorrected shift itself. For an application meant to work offline, a stale set at these heights is a realistic worst case. The user's preferred route, predictions made hours or days ahead, is therefore workable for the high satellites and marginal to poor for the low ones unless the timing error is re-measured near the time of use ([note 20][n20]; [note 70][n70]).

**A geomagnetic storm between element epoch and use.** One satellite's decay rate rose from 38 to 180 m/day in the May 2024 storm `[measured]`; that alone gives about 1.3 s after one storm day and 5.3 s after two `[derived]` (one satellite's drag; its altitude was not captured and 510 km is assumed in the review), and forecasts of the geomagnetic index missed that storm's onset by 100 to 300 units `[measured]` ([OP summary][r-op]). A storm therefore takes a fresh-element situation at 500 km to about 5 s within two days, between rows S3 and S4, and to S4's 13 s after about three days of storm or about a day and a half after a two-day storm if a pre-storm set is still in use, since the lowered orbit then drifts 5.3 s per day (*derived here* from the review's figures); lighter or lower objects get there sooner. There is no warning in the elements themselves. Solar cycle 25 is in its declining phase, comparable to late 2003, when large storms occurred `[review inference]` ([OP summary][r-op]). The same storms disturb the propagation path (below).

**A careless station (S5).** A six-character locator is worth 0.46 to 0.73 s; a free-running computer clock at 10 ppm loses 0.86 s a day; a default Windows clock has no sub-second specification; audio and command latency has never been measured for this radio ([OP summary][r-op]; [IC §8, §14][r-ic]). Station errors of 1 s and up to 8 s had to be absorbed in two published Doppler experiments `[measured]` ([OR summary][r-or]). Row S5 totals 788 Hz and 8.4 Hz/s, of which 658 Hz comes from the two stations (368 Hz from timing, 291 Hz from references at specification). That is more than the 525 Hz that three-day-old elements contribute in row S3.

**A transponder oscillator that moves (S2).** The FUNcube-1 passband may sit up to 15 kHz high when cold `[documentation]`; the same satellite's telemetry beacon drifted about 600 Hz down in one sunlit pass and 800 Hz up in one eclipse pass `[measured]` (one satellite, two passes, 2013), with sudden steps of 1.0 to 1.5 kHz also reported `[operator report]`; on one FO-29 pass the transponded signal sat about 4.2 kHz and the beacon about 3.6 kHz above nominal, drifting 0.111 and 0.085 Hz/s in eclipse `[measured]` ([LT §7][r-lt]; [OR summary][r-or]; [DC §6][r-dc]). An uncalibrated offset of this size lies beyond every search range the application declares, and a calibration made on one pass may not hold on the next if the cause is temperature. Operators retouch their calibration a few times a year on the stable satellites `[operator report]` ([DK §6][r-dk]).

**A disturbed path.** The propagation review's regimes ([PF §9][r-pf]) are the source; [note 40][n40] sets them out.

- *Low passes toward the pole from a mid-latitude station.* At 10° elevation the line of sight crosses the ionosphere about 1,200 km away, so it can pass through the auroral zone. The worst measured case is such a path in a major storm: 40 dB peak-to-peak fading at 150 MHz and 45 dB at 400 MHz, with fades lasting 50 to 80 ms `[measured]` (one pass, 1972).
- *Equatorial evenings.* Measured one-sigma Doppler spreads reach 4.9 Hz at the 95th percentile and 7.5 Hz at the 99th at 137.7 MHz, and 1.6 and 2.1 Hz at 413 MHz; the decorrelation time was under 0.256 s on 59 % of the solar-maximum samples at VHF and has a floor of 24 ms `[measured]` (one satellite, eleven selected passes). A 160 ms tone at 6.25 Hz spacing is then neither coherent for its length nor well separated from its neighbours. The application's own planning rule asks for spacing of at least twice the declared Doppler width, which it defines as the full two-sigma width: about 10 to 15 Hz for these VHF figures ([MM §4][r-mm]; [note 40][n40]).
- *Rotation.* Nulls recur every 1 to 8 s on the fast-spinning satellites `[derived]`, comparable with one word. Their depth is not measured for any of these satellites.
- *Ground reflection at low elevation.* Fade periods of tens of seconds to minutes at 10° `[derived]`; whole words are lost regardless of frequency accuracy.
- *Noise at 2 m.* Measured median man-made noise ranges from about 4 dB above thermal at quiet sites to 17.5 dB in business districts `[measured]` (two campaigns, one metropolitan area), which comes straight off the link on the 2 m downlink satellites.

All of these act while the frequency budget above is unchanged. All quantitative low-orbit scintillation data found are from 1971 to 1989 and 2005 to 2006; none is from the present solar cycle ([PF limits][r-pf]).

**A busy transponder.** A weak signal shares the transponder's output with every other user. The only measurement is from QO-100's wideband transponder, where the beacon lost 3.45 dB when others loaded the transponder `[measured]` (one receiver, about three weeks; a geostationary wideband transponder in compression, not a low-orbit SSB one). The review's worked example for a 5 W low-orbit transponder at 2,000 km is harsher: a 100 mW signal arrives at an omni receiver at 31.6 dB-Hz beside a 25 W EIRP user and at 15.6 dB-Hz beside a 1 kW EIRP user, a loss of 16 dB that a downlink-limited omni station takes in full `[derived]` ([LB §4][r-lb]). Level steps of several decibels inside one tone are plausible and unmeasured `[review inference]`. Strong uplinks were heard to switch AO-7 to mode A twice `[operator report]` (one observer); AMSAT lists overload, distortion and temporary shutdown as risks of high-duty-cycle signals on FO-29 `[documentation]`; and one FO-29 operator who normally got in with 3 to 4 W could not while an MSK144 signal was in the passband `[operator report]` (one pass). No source gives gain-control time constants for any of the low-orbit satellites ([LB §4][r-lb]). A hand-tuned SSB or CW station is not stationary at the satellite and can walk across a narrow data channel during a word; about half of stations kept a fixed frequency at the satellite in one 2010 listening survey `[operator report]` ([DK §6][r-dk]). In orbit the 435 to 438 MHz band also carries pulsed interference over Europe and North America `[measured]` (one CubeSat, relative levels only) ([PF summary][r-pf]), which reaches the satellite's receiver on the 70 cm uplink satellites.

## Worst situations found

**A decaying satellite below 400 km (W1, W2).** Elements a day old are 1.3 to 3.9 s off in the moderate column and 4 to 21 s in the severe; a week-old set is not usable for timing `[measured]`, `[review inference]` ([OP §2.3][r-op]). The residual is then 0.8 to 4 kHz with 14 to 62 Hz/s of drift, which is no longer a small correction to a prediction. JO-97 is at 444 × 451 km and falling about 22 km a year `[derived]` ([LT §9][r-lt]), so it will enter this class within its remaining life.

**A newly launched satellite.** Public elements for five recent rideshare launches appeared 9 to 29 days after launch, objects are swapped or share identical elements for days to weeks, and some are never identified `[measured]`, `[documentation]` ([OP summary][r-op]). A wrong object gave a 1.4 kHz RMS Doppler misfit at 437 MHz in one case `[measured]` ([DC §6][r-dc]). Since 11 July 2026 new objects carry six-digit catalogue numbers that the classic element format cannot hold ([SW summary][r-sw]). For the first weeks of a new satellite, route 1 has nothing to stand on.

**A manoeuvre or a bad element set.** One Orbcomm satellite's newest set was 7.1 km (about 0.9 s) off on one pass `[measured]` ([OP summary][r-op]). None of the amateur transponder satellites manoeuvres, so this is rare here.

**The satellite is not there to be used.** TO-108's transponder cycles about 2 s on and 5 s off, shorter than a word; HO-113 is listed inactive; AO-7 is off in eclipse and in the wrong mode at unpredictable hours; FO-29 is on seasonally and its licence excludes data modes; twenty objects with such transponders re-entered between March 2023 and November 2026 and nothing planned has a launch date ([LT §2 to §5][r-lt]; [note 30][n30]). On that evidence the low-orbit set that is both always on and has a working beacon in December 2026 is RS-44 alone `[review inference]`. JO-97 is also on all the time, with 32 of 32 reports positive in the four days sampled, but has no beacon and is decaying; six satellites in all were reported in use ([LT summary][r-lt]).

**No pass for half a day.** One satellite's passes come in one or two groups a day. The longest wait between shared windows is 10 to 13 hours in most rows of the [shared-visibility tables][calc-sv] `[modelled]`. A paging-like service with one satellite is a store-and-wait service whatever the modem does.

**Everything at once.** Nothing prevents a week-old element set, a storm, a low poleward pass at 2 m and a busy passband from coinciding; the storm causes three of the four. The frequency totals add as in S4, the channel is that of the disturbed-path paragraph, and the link level is that of the next section. No source measures such a combination, and this note does not estimate its probability.

## A hypothetical: a simple satellite on a low-perigee orbit (H1, H2)

The project's future-work notes imagine simple transponder satellites on elliptical orbits that dispose of themselves by drag at perigee. No amateur linear transponder flies in such an orbit. The theoretical dynamics at an overhead perigee pass of a 250 × 6000 km example are 421 Hz/s and 12.3 Hz/s² at 435 MHz, about 2.6 times the rate and six times the second derivative of a 500 km circular orbit `[modelled]` ([kinematics][calc-dk]). A 1 s timing error then leaves 450 Hz and 14 Hz/s, and the half-spacing tolerance for 160 ms tones is 0.05 s. Away from perigee the same orbit is far gentler and visible for much longer. No evidence was found for how well such an orbit is predicted. Drag acts at every perigee, so its timing error may grow faster than any class in the prediction review `[review inference]`. Such a design would lean on routes 2 and 3 (a beacon tied to the translation oscillator, or sounding) more than on prediction, and would favour use away from perigee.

## QO-100, for contrast

The geostationary transponder is the opposite regime: daily Doppler of about 5 parts in 10⁹ peak to peak `[measured]` (one station, several days), which is 52 Hz on the 10.49 GHz downlink `[derived]`, and an oscillator 144 Hz high in 2019, with ground-generated beacons inside the passband that reveal both ([LT §3][r-lt]; [DK §3][r-dk]). Frequency is not the difficulty. Its guidelines permit unmanned or automatic stations only for humanitarian disaster communication with prior permission, require full duplex, and it is below the horizon from the contiguous United States; a beacon-level signal is put at about 12 dB-Hz on a 0 dBi antenna `[derived]` ([LB summary][r-lb]). It needs a dish and microwave equipment, not an IC-7100 and an omnidirectional antenna.

## The link level in the same situations

Frequency accuracy is necessary and not sufficient. The link-budget review's central table needs only two numbers: how far below the transponder's noise pedestal the signal sits, and how well the omni station hears that pedestal ([LB §7][r-lb]; [note 50][n50]).

| Signal relative to the pedestal in 2.4 kHz | Reaches an omni station at | Others perceive |
| --- | --- | --- |
| +20 dB (an ordinary SSB user) | 32 to 51 dB-Hz | a normal signal |
| 0 dB | 12 to 31 dB-Hz | a thin visible line; negligible share of power |
| −15 dB | −3 to 16 dB-Hz | at the limit of audibility for very good hearing |
| −26 dB | −14 to 5 dB-Hz | at the limit of visibility on a waterfall |

All `[derived]` in the review, for the pedestal arriving 0 to 22 dB below the ground receiver's noise. This table needs no knowledge of the transponder's gain; what it depends on, how well an omni station hears the pedestal, is unmeasured for every low-orbit transponder. The review's caution that its model may be optimistic by 2 to 13 dB applies to a different figure, the uplink power that equals the pedestal ([LB §7][r-lb]; [note 50][n50]). The modem's reference profile is put provisionally at about 17.4 dB-Hz for one copy and 15.9 dB-Hz for two, *derived* in the repository review from the planner's uncalibrated model, before losses and before the planner's reserve of 3 dB by default and 10 dB in the Console ([MM §6][r-mm]). Read together:

- A signal that listeners cannot hear arrives at or below the reference profile's provisional threshold in every case, and far below it when the omni station hears the pedestal poorly. Closing that gap means more copies and longer words, which is where the drift and fading tolerances above become the constraint: the pass is 10 to 20 minutes long, the fades are seconds to minutes apart, and the residual drift acts over the whole combining time.
- A signal at the pedestal's own level, plainly visible as a line but 20 dB below an ordinary user, arrives at 12 to 31 dB-Hz. That is around or above the provisional threshold when the omni station hears the pedestal within about 16 dB of its own noise, and below it otherwise; with any reserve added to the threshold the margin at 16 dB is gone.
- Antenna nulls, spin and polarisation fades can remove a further 10 to 20 dB for seconds at a time `[review inference]` ([LB summary][r-lb]).
- No documented contact in a digital mode through a linear transponder with omnidirectional antennas at both ends was found ([LB summary][r-lb]). The FT4 contacts on RS-44 used steerable antennas.
- Transmitting without hearing one's own downlink runs against the IARU Region 1 recommendation for every linear transponder and is forbidden outright on QO-100 `[standard]`, `[documentation]`; a single half-duplex transceiver cannot provide that monitoring ([LB §5][r-lb]; [note 50][n50]).

So the "unnoticeable" requirement and the omnidirectional-antenna requirement pull against each other, and the frequency problem this pass set out to study decides only whether the energy that does arrive can be collected.

## What this note does not establish

- **Any probability.** The situations are cases, not a distribution. The severe and worst columns of the prediction ranges are review inferences with few satellites behind them ([OP §2.3][r-op]).
- **The budget's inputs for the satellites that matter.** No translation error is measured for RS-44. The translation drift figures come from one pass of FO-29 and one FUNcube beacon. The radio drift is half of a planning figure that itself rests on one bench measurement of a different radio ([MM §3][r-mm]). The latency term is an inference.
- **That any declared search range works on a satellite path.** The ranges named in the table were qualified, where they were, on synthetic replays for terrestrial and Earth-Moon-Earth cases ([MM §2][r-mm]).
- **How the terms combine in practice.** The linear sum over-counts; the one field measurement (200 to 350 Hz of deviation on RS-44's beacon, two passes) is larger than the calibrated rows and is not decomposed.
- **Fade depths for satellite rotation and ground reflection**, and any scintillation statistics from the present solar cycle ([PF limits][r-pf]).
- **The link level with real antennas.** The pedestal's level at an omni station spans 22 dB in the review's scenarios and has not been measured.
- **Anything about a combination of severe conditions** beyond naming it.

## Open questions

1. What is RS-44's translation error, how does it move with temperature and eclipse, and does its beacon share the transponder's oscillator? A receive-only recording of the beacon and passband over a few passes would begin to answer this.
2. What is the real timing error of public elements for RS-44, AO-7 and JO-97 on the day of use? The beacon of RS-44 would give it directly ([note 70][n70]).
3. Of the 200 to 350 Hz deviation seen on RS-44's beacon, how much is the beacon's oscillator, the station and the orbit, and does the transponder's translation move with it?
4. What are the rotation period and fade depth of RS-44 as seen on an omnidirectional antenna?
5. How well does an omni station hear the pedestal of each satellite, in decibels relative to its own noise?
6. What do an IC-7100's reference and latency actually contribute, measured on the bench ([note 60][n60])?
7. Does the application's existing drift search behave as planned when the signal also fades every few seconds?

[calc]: calc/README.md
[calc-rb]: calc/residual_budget_by_situation.out.txt
[calc-rb-py]: calc/residual_budget_by_situation.py
[calc-dk]: calc/doppler_pass_kinematics.out.txt
[calc-tl]: calc/tone_loss_under_residual_doppler.out.txt
[calc-sv]: calc/shared_visibility.out.txt
[r-op]: reviews/review-orbit-prediction-accuracy.md
[r-dc]: reviews/review-doppler-compensation-practice.md
[r-dk]: reviews/review-doppler-kinematics.md
[r-es]: reviews/review-doppler-estimation-signal-processing.md
[r-or]: reviews/review-orbit-refinement-from-measurements.md
[r-lt]: reviews/review-linear-transponder-satellites.md
[r-lb]: reviews/review-link-budget-and-operating-rules.md
[r-pf]: reviews/review-propagation-fading-scintillation.md
[r-ic]: reviews/review-ic7100-and-station-hardware.md
[r-sw]: reviews/review-software-and-data-sources.md
[r-mm]: reviews/review-matrix-modem-repository-context.md
[n10]: 10-doppler-over-a-pass.md
[n20]: 20-orbit-prediction-and-timing-error.md
[n30]: 30-satellites-and-transponders.md
[n40]: 40-propagation-fading-and-noise.md
[n50]: 50-link-budget-coexistence-and-rules.md
[n60]: 60-station-radio-clock-and-control.md
[n65]: 65-receiving-under-residual-doppler.md
[n70]: 70-compensation-routes-against-the-evidence.md
[n85]: 85-satellite-tab-data-and-software.md
