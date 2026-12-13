# TCXO transceivers slew fastest while transmitting

12 December 2026. Built from five evidence reviews ([review-tcxo-amateur-transceivers][tcxo] in full; the ±0.5 ppm transceiver, TCXO kit, TCXO step, product-review and specification findings of [review-radio-frequency-time-traces][traces]; section 2 and the TCXO parts of sections 1, 3, 6 and 7 of [review-recent-literature-thermal-dynamics-and-device-drift][recent]; the TCXO content of [review-standards-and-system-drift-requirements][std]; section 5 and the TCXO parts of sections 4 and 8 of [review-quartz-thermal-physics][quartz]), the theoretical [thermal-slew model][model] and this pass's [WSPR drift census][census]; no new web research was done.

An amateur transceiver specified at ±0.5 ppm, the class of the Icom IC-7100, moves at **0.02 ppb/s or less once it has been on for 30–60 minutes and is only receiving**, at **0.05–0.3 ppb/s while it warms up or transmits intermittently**, and at **1.0–1.6 ppb/s for 15–60 seconds at continuous key-down or when its fan switches**. These are fractional rates for one radio. The largest credible modern figure is 1.57 ppb/s over 30 s on one IC-705 at 10 W, in a trace that moved 203 ppb inside five minutes and reversed direction. The radio's own transmitter sets these rates, not the room: no measurement of such a radio under air-conditioning cycling, in a vehicle or outdoors was found, and those states rest on datasheet arithmetic (0.03–0.17 ppb/s at 0.1 °C/min, 1.7–8.3 ppb/s at 5 °C/min). "±0.5 ppm" does not identify the oscillator. The IC-9700, source of the fan figures, steers an uncompensated crystal oscillator in firmware, and the fastest reported case, 7–21 ppb/s for 10–20 s at each transmit start on older Icom radios, is an anecdote whose oscillator type the reviews dispute. Where a radio's reference is positively a packaged TCXO, the largest instrumented rate is 0.32 ppb/s over one WSPR transmission, on one kit; one bare TCXO on a bench ramped at about 1.5 ppb/s between compensation steps. Steps are separate from slew: 1.85 ppb at a fan start, 83 ppb at a reference synchronisation, 50–140 ppb from one TCXO's digital compensation. Nearly every figure is one unit, and the named example, the IC-7100, has one warm-up figure (0.23 ppb/s) that could not be re-verified. Judging the planner's allowances is left to [a separate note][allow-note].

## Findings in brief

1. **Settled in receive: ≤0.02 ppb/s.** Under 0.02 ppb/s over 30 min on one TCXO radio (an upper bound, partly from memory); 0.002–0.003 ppb/s over 3 h on two station radios.
2. **Warm-up: 0.08–0.27 ppb/s.** 0.23 ppb/s over minutes 5–10 on one IC-7100; 0.09–0.27 ppb/s over 60 s on one IC-9700, with 27–39 ppb in 10–20 min.
3. **Intermittent transmit: 0.04–0.5 ppb/s.** 0.32 ppb/s per WSPR transmission on one TCXO kit; about 0.2–0.3 ppb/s on one IC-7300's first transmission and zero on the next; ≤0.10 ppb/s inside a 15 s transmission on one IC-9700.
4. **Continuous key-down: 1.57 / 1.28 / 0.97 ppb/s over 30 / 60 / 120 s** (one IC-705, 10 W, read from a figure). 203 ppb peak to peak inside five minutes, 76 ppb in the worst minute, a sign reversal near 180 s, and a rate of change of rate of 0.025–0.037 ppb/s².
5. **Fan switching: +0.97 and −1.13 ppb/s over 15 s** (one IC-9700, 75 W), with a 1.85 ppb jump at fan start. That radio's reference is not a TCXO.
6. **After transmit: about 0.2 ppb/s at first, minutes to settle.** One TCXO kit: 75 ppb shift, 230 s time constant, 20 ppb left over (if the test carrier was 10 MHz, which the paper does not state).
7. **Transmit–receive transitions.** 7–21 ppb/s for 10–20 s is reported for IC-746 and IC-910 radios (anecdote, low confidence, attributed to supply voltage). Modern radios show about 0.2–0.3 ppb/s averaged over a first WSPR transmission.
8. **Ambient change: nothing measured on a transceiver.** Three small TCXO units give 2, 3.5 and 17 ppb/°C; datasheets allow 20–100 ppb/°C.
9. **Three kinds of reference share the label:** packaged TCXO, firmware-steered uncompensated oscillator, table-compensated synthesiser. Some radios cited for the class had a plain or heated crystal.
10. **Steps:** 1.85 ppb (fan start), 83 ppb (reference synchronisation), 2 to 140 ppb (digital compensation, three single units), 1–300 ppb with 10 ppb typical (micro-jumps, secondary and patent figures). No source says how often.
11. **Datasheets** limit slope to 0.1 ppm/°C, tested at steps of 2 °C or ramps of 0.5–1 °C/min. Hysteresis is 0.6 ppm at most on two datasheets and 0.53–0.92 ppm measured on ten parts. Only MEMS vendors print ppb/s, and that figure is slope times ramp.
12. **Specification clauses** of the form "±0.5 ppm after 1 or 5 minutes" leave the first interval unlimited: 8.3 or 1.67 ppb/s on average would comply.
13. **The theoretical model** gives 2.4–12 ppb/s over 10 s for transmit duty with residual slopes of 20–100 ppb/K, 1.1 to 5.6 times the largest modern measurement at an equal 30 s window; its steep-spot case (1 ppm/K locally) gives 30 ppb/s over 10 s and 27 over 30 s, about 17 times that measurement.
14. **The WSPR census** covers thousands of stations and cannot be assigned to this class.

## How to read the figures

- **Terms.** A TCXO (temperature-compensated crystal oscillator) corrects a quartz crystal's frequency from a temperature sensor. A VCXO is a crystal oscillator tuned by a voltage, with no compensation of its own. "ppb/s" is the rate of change of fractional frequency: 1 ppb/s is 0.014 Hz/s at 14.097 MHz and 0.03 Hz/s at 30 MHz. Key-down means a continuous carrier. FT8, WSPR and FST4W are weak-signal modes whose transmissions last 12.6 s, 110.6 s and 120–1800 s. A GPSDO is a GPS-disciplined oscillator. PA is the power amplifier. An LNB is a satellite down-converter whose 25–27 MHz reference is multiplied to 9750 MHz.
- **One radio.** Every rate is fractional and for one radio or one oscillator unless "pairwise" is written. No source measured two radios against each other.
- **Secants.** A rate is the change across the stated window divided by the window. It is a lower bound on the peak rate inside the window. The shortest window on any transceiver is about 10 s (approximate, one IC-9700 run); otherwise 15 s.
- **Evidence classes**, as the reviews assign them: **[P]** peer-reviewed; **[P-conf]** conference paper; **[P-tut]** expert tutorial; **[S]** standard or standards-body document; **[M]** manufacturer document or vendor article; **[M-pat]** patent; **[L]** laboratory-style review with a stated method; **[C]** community bench measurement with a stated reference; **[A]** anecdote, forum, by-ear or second-hand report. The main review classes the AB4OJ test reports [C]; the gap-closing review classes them [L]. Both are shown.
- **Arithmetic.** Unless marked otherwise, ppb and ppb/s values were computed in the reviews from the hertz figures of the sources ([review-derived]; the script outputs are [here][calc-rig], [here][calc-705] and [here][calc-traces]). **[derived]** is arithmetic done in this note, shown in place. "Plot" or "read from figure" marks a value a review read off a published figure.
- **Row labels.** R1–R25 are the rows of the main review's summary table. G-numbers are rows of the gap-closing review's closing table.
- **Reference type (Ref.).** T: packaged TCXO, by maker or owner. T?: ±0.5 ppm by specification, part not identified. V: uncompensated VCXO steered by firmware. S: synthesiser corrected from a temperature table. H: crystal with a heater. X: plain crystal. ?: not stated.
- **Moderate, severe, worst case** in the closing table are tiers of evidence within a state, defined there. They are not probabilities and not the planner's classes.

## One label covers at least three kinds of reference

Radios sold at ±0.5 ppm do not all contain a TCXO, and several radios cited for this class did not have one fitted. The two fastest thermal figures come from a radio whose reference type is not identified (IC-705) and from one with no TCXO (IC-9700).

| Radio | Stated stability | What the inputs say the reference is | Evidence it supplies |
|---|---|---|---|
| Icom IC-7100 | ±0.5 ppm, 0…+50 °C, at 430 MHz ([M], [Icom][icom-7100]); "after 5 minutes" in a third-party transcription ([rigpix][rigpix-ic7100]) | A ±0.5 ppm master oscillator, standard ([AB4OJ report][ab4oj-7100], no drift test). No source names the part | Warm-up, one unit; a WSPR pattern by report |
| IC-7300 | ±0.5 ppm, −10…+60 °C, no time clause ([Icom][icom-7300]) | Type not named | First-transmission WSPR drift, one unit |
| IC-705 | Same ([Icom][icom-705]) | Not named. A magazine review, relayed second-hand, attributes the 0.5 ppm to the crystal oscillator, not the built-in GPS ([A], [EI7GL][ei7gl]) | Key-down trace, one unit |
| IC-9700 | Same ([Icom][icom-9700]; [service manual][icom-9700-sm]) | Master oscillator X8601 is a **non-compensated, ambient-temperature 49.152 MHz VCXO**. Firmware corrects it periodically toward the 10 MHz reference input; it is not phase-locked ([AB4OJ, Appendix 2][ab4oj-9700]; [Icom V1.20 sheet][icom-v120]). Community pages call the part a TCXO; the review saw those only as search results | Fan transitions, warm-up under FT8 duty, steps |
| IC-7610 | ±0.5 ppm, 0…+50 °C ([Icom][icom-7610]) | Low-phase-noise VCXO master clock with a 10 MHz reference input | None |
| IC-746, IC-746PRO/IC-7400, IC-910 | IC-7400 and IC-706MKIIG standard reference: under ±7 ppm from 1 to 60 min after power-on, then under ±1 ppm/h; ±5 ppm over 0–50 °C ([IC-7400 manual][ic7400]; [IC-706MKIIG manual][ic706]). Optional CR-338: ±0.5 ppm ([ON7EQ][on7eq]) | A plain crystal as standard. Two anecdotes say the chirping units had the TCXO option. The one instrumented unit had a 40 °C clip-on crystal heater | Transmit-start chirp (anecdote); non-TCXO baselines |
| Yaesu FT-1000MP Mark-V Field | — | TCXO, per its owner | Settled, warm-up |
| Kenwood TS-2000 | "0.5 ppm TCXO" per an owner; one unit over ten years old sat 1.9 ppm off ([Klofas][klofas-ts2000]) | TCXO | Transmit drift (anecdote) |
| Ten-Tec Orion, Icom IC-756PROII | — | Not stated | Settled |
| Elecraft KX3 | KX2: ±1 ppm after 5 min at 25 °C ([rigpix][rigpix-kx2]) | An Si570 synthesiser corrected from a temperature table; not a packaged TCXO ([Elecraft][kx3-proc]; [KE6BB][ke6bb]) | Contrast |
| QRP Labs QDX | No ppm figure on the [product page][qdx]; ±0.07 ppm over +10…+50 °C measured on one unit | Si5351A synthesiser with a 25 MHz TCXO | Transmit slot, recovery, sensitivity to 1 °C |
| Hermes-Lite 2 | — | Not stated | Qualitative |
| KiwiSDR | — | A "cheap" 66.666 MHz crystal corrected from GPS every few seconds ([Klofas][klofas-kiwi]) | Step context |

What this does to the conclusions:

- **The 1.0–1.6 ppb/s figures describe the specification class, not the TCXO component.** The gap-closing review says of the IC-9700 that it "belongs to the ±0.5 ppm transceiver class by specification" but "is not evidence about TCXO component behaviour". The main review still counts it among modern ±0.5 ppm radios, and a user cannot tell the difference from the label.
- **In radios with a positively identified TCXO, the instrumented rates are lower.** The largest is 0.32 ppb/s over 110.6 s (QDX), then 0.24 ppb/s in recovery (QDX) and under 0.02 ppb/s settled (FT-1000MP). For the TS-2000 an owner reports 1–2 Hz on VHF; the main review converts this to 0.12–0.46 ppb/s [review-derived] over an assumed 30–60 s window. Outside a radio, one bench TCXO ramped at about 1.5 ppb/s between compensation steps under an unknown temperature ramp.
- **The 7–21 ppb/s chirp is the only double-digit figure tied to a TCXO**, and its tie is the weakest point (see [Where sources disagree](#where-sources-disagree)).
- **The named example is thinly measured.** The IC-7100 has one warm-up figure from one unit and one author, on file and not re-verified, plus fan changes of "several hertz" and a second-hand WSPR remark. The main review calls its "representative" label a judgement, from the similarity of 0.23 ppb/s to the IC-9700 and IC-7300 figures. The worst modern cases are 5–7 times faster than the IC-7100 figure and the chirp is 30–90 times faster.

## Measured behaviour in each operating state

### Settled in receive: 0.02 ppb/s or less

A radio that has been on for 30–60 minutes and is not transmitting moves at under 0.02 ppb/s, and at 0.002–0.003 ppb/s after three hours. None of these is a trace. Each is a difference between two readings, so wander inside the window is unknown.

| Row | Radio (units), condition | Ref. | Carrier | Observation | Window | ppb/s (Hz/s) | Reference, method | Class | Source |
|---|---|---|---|---|---|---|---|---|---|
| R1 | Yaesu FT-1000MP Mark-V Field (1), receive, 30–60 min after switch-on | T | 14 MHz | "Much less than 0.5 Hz" (under 36 ppb) | 30 min | <0.02 (<0.0003), an upper bound | HP 5370A, 1 s gate, GPSDO for the offset; drift figures partly from memory | C/A | [KO4BB 2006][fmt-thread] |
| R2 | Ten-Tec Orion (1) and Icom IC-756PROII (1), 3–6 h after switch-on | ? | 40 m; 80 m and 160 m | 0.12 Hz; 0.11 and 0.04 Hz (17–31 ppb, band-edge carriers assumed) | 3 h | 0.002–0.003 | Counter | C/A | [NJ1Q][fmt-thread] |
| R4, G19 | Icom IC-9700, firmware 1.30 (1), receive, 19.3 °C, 1 h warm-up, synchronised to the reference input | V, disciplined | 144.1, 432.1, 1260.1 MHz | Readings at 10, 20 and 30 min within +0.15 Hz at 144.1 MHz, ±0.2 Hz at 432.1 MHz and +0.3 Hz at 1260.1 MHz (≤1.0, ≤0.46, ≤0.24 ppb) | 30 min | 0.0006 at 144.1 MHz; not free-running | GPS standard, 0.01 Hz counter | C; L | [AB4OJ, Appendix 5][ab4oj-9700] |
| — | QRP Labs QDX (1), receive | T | 10 MHz | Standard deviation of one-second frequency error 0.008 Hz (0.8 ppb); FST4W-300 spectral width 0.0198 Hz from a GPSDO transmitter | 1 s; 300 s | A deviation and a spread, not rates | GPSDO, fldigi | C; P-conf | [Griffiths et al. 2022][griffiths] |
| G25 | Connor-Winfield D75F 25 MHz TCXO as an LNB reference (1), indoors, after decoupling, taping and a copper enclosure | T | 9750 MHz | About 500 Hz (51 ppb) | 4 h | 0.0036 | RTL-SDR with a 1 ppm TCXO | A | [AMSAT-DL forum, pages 3–4][amsat-dl-tcxo] |
| — | RTL-SDR sticks with a 0.5 ppm TCXO (2) | T | 739.75 MHz | One needs 15–30 min to settle; another stays within ±20 Hz (±27 ppb) after a few hours | Not stated | None | Not stated | A | [AMSAT-DL forum][amsat-dl-rtl] |

Before it was shielded, the same D75F held a 10706 MHz beacon within ±3 kHz (±0.31 ppm) but "changed every second", so signals chirped; another builder found the part hunting about a mean unless kept at constant temperature ([A], [AMSAT-DL forum][amsat-dl-tcxo]). The gap-closing review concludes that TCXOs are not automatically better at second-to-second scale.

### Warm-up from cold: 0.1–0.3 ppb/s over minutes, tens of ppb in total

The largest credible warm-up rate is 0.27 ppb/s over 60 s (one IC-9700, first minute, with transmit duty), and 0.23 ppb/s over five minutes on the named example. Totals are 27–70 ppb in 5–20 minutes.

| Row | Radio (units), condition | Ref. | Carrier | Observation | Window | ppb/s (Hz/s) | Reference, method | Class | Source |
|---|---|---|---|---|---|---|---|---|---|
| R7 | Icom IC-7100 (1), minutes 5–10 after switch-on | T? | 430 MHz | About 30 Hz (70 ppb) | 5 min | 0.23 (0.10) | Rubidium | C, on file; the page could not be re-opened | [PA2S][pa2s] |
| R8 | IC-9700, firmware 1.11 (1), from room temperature, no external reference, 15 s full-power transmit / 15 s receive for 30 min | V | 432 MHz | About 7 Hz at 1 min, 12 Hz at 5 min, plateau 17 Hz (39 ppb by 17 min) | 60 s | 0.27 (0.12), first minute; 0.039 averaged over 17 min | GPS-locked HP 5351B counter on the transmit frequency; read from Figure A | C | [ARRL Lab, QST January 2020][qst-9700] |
| R9 | Same | V | 1296 MHz | About 5, 11, 18, 21, 23, 29 Hz at 1…6 min; plateau 32–35 Hz from about 10 min (27 ppb by 12 min) | 60 s | 0.09 (0.12), steepest minute; 0.038 averaged over 12 min | Same | C | Same |
| — | Same; fan ran regularly in this test only | V | 144 MHz | About 2 Hz at 3 min, 4 Hz at 9 min, 5 Hz at 20 min (35 ppb) | 20 min | 0.029 average | Same | C | Same |
| R10 | FT-1000MP Mark-V Field (1), receive, first 30 min | T | 14 MHz | "A couple of hertz" (about 143 ppb), from memory | 30 min | ≈0.08 average | — | A | [KO4BB 2006][fmt-thread] |
| — | IC-781, TS-2000, FT-1000, FT-1000MP Mark V (one each presumed), first hour | ? | Not stated; 10 MHz assumed | ±1, ±4, ±2, ±1 Hz (100–400 ppb) | 60 min | 0.03–0.11 | Not stated | L, secondary table | [QST October 2002][qst-2002] |
| G11 | Bullseye TCXO LNB feeding a non-TCXO RTL-SDR (1 system), outdoors at night, warming | T or X | 10368 MHz | 2–3 kHz, reversing and returning | 3–4 min | 0.85–1.71 if the LNB's TCXO moved; 13.5–27.0 if the dongle's crystal did | Moonbounce beacon; the author leaves the cause open | C | [N1BUG][n1bug] |
| — | RTL-SDR TCXO dongle (1), 30 min in a freezer, then under a warm lamp | T | — | Offset about 0.5 ppm at start and end, at a readout resolution of about 0.5 ppm | — | None | Own readout | C, coarse | [rtl-sdr.com][rtlsdr-2014] |
| — | Pluto SDR and LNB, both refitted with 0.2 ppm TCXOs (1 system), after switch-on | T | Not stated | About 25 Hz (about 25 kHz before the refit) | Not stated | None | Not stated | A | [DK7AC][dk7ac] |

The IC-9700 rows combine warm-up with transmit heat. The 60 s secants understate the first seconds. A classic application note warns that a TCXO inside an instrument has no warm-up specification and may keep changing by parts in 10⁷ or more, for about three hours in its example, while the interior warms ([M], [HP AN 200-2][hp200-2]). For contrast, a non-TCXO TS-440S drifted about 100 Hz at 14 MHz in its first 30 minutes ([A], [same thread][fmt-thread]), which is 7.1 ppm and 4.0 ppb/s on average [derived: 100 ÷ 14 × 10⁶; ÷ 1800 s].

### Intermittent transmit: 0.04–0.5 ppb/s per transmission

Under FT8 or WSPR duty a single radio moves at up to 0.32 ppb/s averaged over a transmission. That figure is one TCXO kit, measured with a 0.001 Hz counter. The larger numbers in the table are quantisation bounds or assumed windows.

| Row | Radio (units), condition | Ref. | Carrier | Observation | Window | ppb/s (Hz/s) | Reference, method | Class | Source |
|---|---|---|---|---|---|---|---|---|---|
| R13 | IC-9700, firmware 1.11 (1), 15 s on / 15 s off, first 10 min | V | 1296 MHz | At most 2 Hz (1.5 ppb) within one transmission | 15 s | 0.10 (0.13) | GPS-locked counter; stated in the text | C | [ARRL Lab][qst-9700] |
| R3 | Same, after warm-up | V | 1296 MHz | 1 Hz or less within a transmission; plateau wander 1–2 Hz per minute | 15 s; 60 s | ≤0.05 (≤0.07); 0.01–0.03 | Same | C | Same |
| R14 | Icom IC-705 (1), WSPR, power not stated | T? | 432 MHz | About 2 Hz (4.6 ppb) across one transmission | 110.6 s | 0.042 (0.018) | WSPR decode | A, second-hand | [EI7GL relaying VK7HH][ei7gl] |
| R15, G24 | Icom IC-7300 (1), first WSPR transmission; an IC-7100 (1) "similar" by report | T? | 14–50 MHz; 70 MHz | Drift −1 on 14–50 MHz and −2 on 70 MHz; the same at 0 % and 100 % drive; 0 on an immediately following transmission | 110.6 s | 70 MHz: 0.26 (0.018), or 0.48 if the field were per minute. Gap-closing review: 0.64 at 14.1 MHz, 0.32 at 28.1 MHz, 0.18 at 50.3 MHz | WSPR decodes; integer field; no reference, warm-up time or date | A (main review); C (gap-closing) | [G0MJI][g0mji] |
| R17 | Kenwood TS-2000 (an owner's units), transmitting | T | 144 MHz | "Typically" 1–2 Hz (7–14 ppb) per transmission | Not stated; 30–60 s assumed | 0.12–0.46 | Not stated | A | [W7IUV 2008][pnwvhfs] |
| G20 | QDX (1), one WSPR transmission, unmodified | T | 14.1 MHz | About 0.5 Hz (35 ppb) | 110.6 s | 0.32 | Own time-interval counter, 0.001 Hz resolution, 50 samples/s, external 10 MHz reference | C | [WB6CXC][wb6cxc] |
| G21 | Same, one FST4W-1800 transmission | T | 10.14 MHz | About 1.25 Hz (123 ppb) | 1800 s | 0.068 | Same | C | Same |
| — | Hermes-Lite 2 (1, a new board) | ? | — | Drift between FT8 cycles for several minutes after transmitting, 60–70 % fewer decodes; no hertz values; no correlation with the 37 °C board temperature | — | None | — | A | [Hermes-Lite group][hl2] |
| G26 | Worst stations among QO-100 satellite FT8 users, January 2026: a mixed population, moving element not stated | ? | 10.49 GHz or 2.4 GHz | About 250 Hz in several minutes, about 0.5 Hz/s | Several min | 0.048 referred to 10.49 GHz, or 0.21 referred to 2.4 GHz | Oscilloquartz 8663 reference | C | [PA1EJO][pa1ejo] |

- **The second consecutive transmission drifts less.** The IC-7300 reports zero on a transmission that immediately follows the first, and an IC-7100 is said to behave the same way. Because 0 % and 100 % drive gave the same result, the gap-closing review infers that the transmit transition, not PA dissipation, is the cause.
- **In the QDX the cause is PA heat reaching the TCXO through the circuit board.** Added thermal mass did not cure it and software correction from a GPS pulse was too slow ([WB6CXC][wb6cxc]). The group with the best instruments adds that a transceiver sending FST4W, even at 5 W, can need "many minutes" before its "quite likely TCXO" oscillator suits 300 s sequences ([Griffiths et al. 2022][griffiths]).
- **Plain-crystal kits are several times faster.** A kit with an uncompensated 27 MHz crystal "may" drift 4 Hz on 10 m in one WSPR transmission, 1.29 ppb/s ([M], [QRP Labs AN001][qrp-an001]). The gap-closing review puts the TCXO QDX about nine times slower than the first-revision crystal QDX (3.0 ppb/s, on file).
- **Unit of the WSPR drift field.** This pass's [census][census] read the decoder source: the field is the fitted linear change in hertz across the 110.6 s signal. That supports the per-transmission reading. Its truncation rule complicates the lower-band figures (see [Where sources disagree](#where-sources-disagree)).

### Continuous key-down: 1.0–1.6 ppb/s for tens of seconds, 0.2 ppm in five minutes

The only continuous key-down curve for a modern ±0.5 ppm radio shows 1.57 ppb/s over 30 s and 203 ppb of movement inside five minutes, with a reversal. It is one IC-705 at 10 W, read from a waterfall image. The main review calls this the closest analogue to a long modem transmission.

| Row | Radio (units), condition | Ref. | Carrier | Observation | Window | ppb/s (Hz/s) | Reference, method | Class | Source |
|---|---|---|---|---|---|---|---|---|---|
| R11 | Icom IC-705 (1), RTTY key-down for 7 min at 10 W, 7 November 2020; temperature indicator reached two orange bars | T? | 432.1 MHz | Sag of about 3 Hz over about 60 s; rise of about 41 Hz in about 115 s; turnover near 180 s at +40 Hz; fall to −48 Hz at the end of the capture, still falling | 30 s; 60 s; 120 s; last 4 min | +1.57; +1.28; −0.97 (0.68; 0.55; 0.42). −0.85 (−0.37) averaged over the last 4 min. All 14 % lower (1.40; 1.15; 0.85) on the other reading of the figure's time labels | HP 8563E spectrum analyser clocked from a GPS-derived 10 MHz standard; waterfall, digitised by the review | C | [AB4OJ, Test 31, Fig. 53][ab4oj-705] |
| — | IC-9700, unmodified (units not stated), continuous transmit and receive periods | V | 144, 432, 1296 MHz | Extreme excursions of order 50, 150 and 400 Hz, inferred from recommended lock ranges of 100, 300 and 800 Hz | Not stated | None; about 0.31–0.35 ppm, indirect | Not stated | C/A | [PA2V][pa2v] |
| R20 | Icom IC-746, stock crystal (several): a non-TCXO baseline | X | 144 MHz | Up to 100 Hz (694 ppb) in a 2 min key-down. With added insulation, 60 W, after overnight warm-up: 20–30 Hz on the first key-down, 15–20 Hz later, most in the first 15 s | 120 s; 15 s | 5.8; 6.9–9.3 | Second receiver (FT-736R) and SpecJT | A/C | [pnwvhfs 2008][pnwvhfs] |
| R21 | Elecraft KX3 (1), oscillator heated from 25 to 52 °C by transmitting | S | 50 MHz, from context | About 50 Hz (1.0 ppm), most of it between 45 and 52 °C; 37 ppb/°C on average; 25 Hz (0.5 ppm) of hysteresis on cooling to 38 °C | 27 °C; no time base | 0.3–0.6 at 0.5–1 °C/min, roughly 1–2 in the steep region: a coefficient times an assumed ramp, not a measured rate | Not stated | A | [OZ7BQ 2018][oz7bq] |

- The digitised trace also gives +0.48 ppb/s from start to maximum over 181 s and −0.45 ppb/s as the steepest 300 s secant ([script output][calc-705]). The 41 Hz rise is 95 ppb [derived: 41 ÷ 432.1 MHz].
- The main review notes that 1.3–1.6 ppb/s needs, for example, a 30–50 ppb/°C slope at 2–3 °C/min at the reference. No temperature was measured. The [environments note][env-note] found no temperature-rate measurement inside any radio.
- An older page tested an FT-817 and an IC-746PRO, both with TCXOs, in a five-minute key-down, but gives its results only as plots that the review did not read ([C], [febo.com][febo]).
- With Elecraft's extended table the KX3's pitch varies by "a few hertz" at 50 MHz over 25–50 °C, about 60 ppb or 2–3 ppb/°C ([M], [Elecraft][kx3-proc]). One owner measured an average shift of 0.04 ppm at 10 MHz over about 15 minutes after a custom run ([C], [K6AQ][k6aq]). Elecraft advises 1–3 W for long transmissions on 6 m.

### Fan switching: about 1 ppb/s over 15 s, on a radio without a TCXO

The largest fan-related rate is −1.13 ppb/s over 15 s at fan stop, with +0.97 ppb/s at fan start. Both come from one IC-9700 at 75 W, whose reference is an uncompensated VCXO then being steered toward an external reference. The test report attributes the effect to the fan moving warm PA air across the oscillator.

| Row | Radio (units), condition | Ref. | Carrier | Observation | Window | ppb/s (Hz/s) | Reference, method | Class | Source |
|---|---|---|---|---|---|---|---|---|---|
| R12, G17, G18 | IC-9700, firmware 1.10 (1), 75 W RTTY on 432.1 MHz while receiving, room ambient, 7 June 2019 | V, disciplined | 1241.1 MHz (receive) | Error at 0, 15, …, 120 s: +2, +20, +30, +30, +9, +8, +2, −3, +1 Hz. Fan on at the 15 s sample, off at about 60 s | 15 s | +0.97 (1.2) at 0–15 s; +0.54 at 15–30 s; 0 at 30–45 s; −1.13 (−1.4) at 45–60 s; −0.32 at 75–90 s | GPS-derived standard feeding radio and counter; audio tone counted to 0.1 Hz | C; L | [AB4OJ, Appendix 2, Table 21][ab4oj-9700] |
| — | Same, an earlier run | V, disciplined | 1241.1 MHz | −0.3 to −0.6 Hz in about 15 s of key-down; jump to +1.7 Hz at fan start; +3 then −5 Hz within about 10 s of fan running; +6 then +3 Hz 15 s after unkeying; +1 Hz about 5 min later | About 10 s; 15 s | −0.65 with the fan running; +0.59 across unkeying ([script output][calc-rig]) | Same | C; L | Same |
| — | IC-7100 (1) | T? | 430 MHz | Fan-speed-related changes of "several hertz" (about 2.3 ppb per hertz) | Not stated | None | Rubidium | C, on file | [PA2S][pa2s] |

No fan-switching rate exists for a radio with a packaged TCXO. Component evidence points the same way without giving a rate. Two Rakon datasheets warn that drafts cause short-term drift ([RST2520A][rst2520a]; [IT3205CE][it3205ce]). A MEMS vendor reports that switching on a test chamber's fan degraded one unnamed "50-ppb" quartz TCXO's Allan deviation by up to 38 times ([M], [SiTime TN10028][tn10028]). An Allan deviation is a statistical spread, not a rate.

### After transmit: about 0.2 ppb/s at first, minutes to settle

One TCXO kit recovers from two five-minute transmissions at about 0.2 ppb/s initially, with a 230 s time constant, and does not return to where it started.

| Row | Radio (units), condition | Ref. | Carrier | Observation | Window | ppb/s (Hz/s) | Reference, method | Class | Source |
|---|---|---|---|---|---|---|---|---|---|
| R16 | QDX (1), receive frequency after two FST4W-300 transmit cycles | T | Not stated in the paper | Shifted 0.75 Hz, relaxing with a time constant of about 230 s to a 0.2 Hz residual | 230 s | 0.24 at 10 MHz (main review: 0.55 Hz ÷ 230 s); 0.17 at 14.1 MHz (standards review); 0.23 at 14.1 MHz (gap-closing review: 0.75 Hz ÷ 230 s) | GPSDO, fldigi | C; P-conf | [Griffiths et al. 2022][griffiths] |
| — | IC-9700, firmware 1.10 (1), after a 75 W key-down | V, disciplined | 1241.1 MHz | +6 Hz at 15 s after unkeying, then +3 Hz, then +1 Hz about 5 min later | 5 min | 0.013 average [derived: 5 Hz ÷ 1241.1 MHz = 4.0 ppb; ÷ 300 s] | As R12 | C; L | [AB4OJ, Appendix 2][ab4oj-9700] |
| R18, G13 | Icom IC-746PRO/IC-7400 (1), 32 MHz crystal with a 40 °C clip-on heater; 1 min transmit / 1 min receive, JT65B at about 5 W, after 15 min warm-up | H | 144 MHz, from context | About 10 Hz (69 ppb) downward by the end of each receive minute | 60 s | 1.16 (0.17) | GPSDO-controlled counter | C | [ON7EQ][on7eq] |

The QDX shift is 75 ppb at 10 MHz or 53 ppb at 14.1 MHz. If it built up evenly over the 600 s of transmission, the mean while heating was about 0.125 ppb/s at 10 MHz (standards review, conditional). The heated-crystal Icom is not a TCXO; its author blames a fan that runs only in transmit. On the same radio, connecting an unterminated reference cable shifted the oscillator by 400–500 Hz at 144 MHz, a 3.1 ppm loading step. The KX3's 0.5 ppm hysteresis and the QDX's residual both show that the frequency after a transmission does not return along the path it left by.

### Transmit–receive transitions: a disputed chirp, and small first-transmission drifts

The fastest figure reported for any radio said to carry a TCXO is a chirp at the start of each transmission: 20–30 Hz at 144 MHz within 10–20 s, about 7–21 ppb/s. It is two forum anecdotes combined by the main review at low confidence. Modern radios show about 0.2–0.3 ppb/s averaged over a first WSPR transmission (row R15).

| Row | Radio (units), condition | Ref. | Carrier | Observation | Window | ppb/s (Hz/s) | Reference, method | Class | Source |
|---|---|---|---|---|---|---|---|---|---|
| R19 | Icom IC-746 "with the TCXO option"; IC-910 (several) | T by the anecdotes; disputed | 144 MHz | "Always" 20–30 Hz (139–208 ppb), costing 2–3 dB of sensitivity; a second source puts the chirp in the first 10–20 s | 10–20 s, from the second source | ≈7–21 (1–3), low confidence | Waterfall, WSJT | A | [W7IUV][pnwvhfs]; [N6GN][n6gn] |
| G14 | IC-746PRO/IC-7400 with crystal heater (1), transmit minute | H | 144 MHz | Under 2–3 Hz | 60 s | <0.35 | GPSDO-controlled counter | C | [ON7EQ][on7eq-o] |

- **Cause.** N6GN attributes the chirp to supply-voltage dependence of the Icom TCXO, cured by a fixed regulator, and not to temperature. Datasheets make that plausible: ±0.1 ppm for a ±5 % supply change on one ±0.5 ppm part ([IT3205CE][it3205ce]) and ±0.2 ppm on another ([Jauch JT21GLE][jauch]). The quartz review derives 20 ppb for a 10 mV step at about 2 ppm/V, the worst case that datasheet allows, and found no measurement of supply sag in a radio.
- **Fast thermal coupling is asserted without a size.** One patent says an oscillator responds to PA switching at rates above 10 Hz, even above 1 kHz, and gives no magnitude ([M-pat], [US 9,197,254][us9197254]).
- **Supply pulling at keying has been measured on a kit**, though not a TCXO one. An ovenised Si5351A synthesiser drifted 0.4 Hz per two-minute keying cycle on 30 m with thin supply leads (0.33 ppb/s), 0.05 Hz with thick leads (0.04 ppb/s) and under 0.01 Hz with separate regulators ([C], [QRP Labs][qrp-ocxo]).

### Ambient change: no measurement on a transceiver

No source measured a TCXO transceiver against room temperature, air-conditioning cycling, a vehicle, sunlight or shade. Rows R5 and R22 are datasheet arithmetic, which the main review says is "not evidence of what radios do". The few measured coefficients, each from one small unit, sit well below the datasheet maximum.

| Row | Unit, condition | Carrier | Observation | ppb/s | Basis | Class | Source |
|---|---|---|---|---|---|---|---|
| R5 | Room or HVAC cycling | — | **No measurement found** | 0.03–0.17 for 20–100 ppb/°C at 0.1 °C/min; 0.006 for a 3.5 ppb/°C part | Datasheet slope times an assumed ramp | M, arithmetic | [RPT7050D][rpt7050d]; [RST2520A][rst2520a] |
| R22 | Vehicle, outdoors, sunlit | — | **No measurement found** | 0.33–1.7 at 1 °C/min; 1.7–8.3 at 5 °C/min, for 20–100 ppb/°C | Datasheet slope times a qualification ramp | M, arithmetic | [RPT7050D][rpt7050d]; [SiTime][sitime-top8] |
| R6 | 2 m WSPR stations, day to night | 144 MHz | "As much as" 50 Hz (347 ppb) as the shack warms and cools | 0.008 average over about 12 h | Excursion only | A | [N6GN][n6gn] |
| G22 | QDX's TCXO on the bench (1) | 25 MHz, assumed | A 1 °C cycle gives roughly 0.05 Hz (2 ppb). ±0.07 ppm over +10…+50 °C in a chamber. From its plot: about 4.3 Hz peak to peak over 6–60 °C (172 ppb) and about 2.9 Hz in about an hour of chamber cycling | Under 0.01 for a 1 °C room cycle (assumed cycle); 0.03 in the chamber | Measured sensitivity; assumed room cycle | C | [WB6CXC][wb6cxc] |
| — | LoRa module with a TCXO (1), room against hours at −20 °C | 434.5 MHz | Receive window centred 300 Hz lower (0.69 ppm over 40 °C): 17 ppb/°C | 0.033 at 7 °C/h; 0.28 at 1 °C/min; 0.45 at a measured outdoor cloud event of 1.6 °C/min | Coefficient times ramp | C | [StuartsProjects][stuarts]; cloud event [P], [Elsts et al. 2018][elsts] |
| — | TXC 25 MHz TCXO as an LNB reference (1), fed from the shack | 9750 MHz | Moved ±5 kHz (±0.51 ppm) with room temperature | None | Excursion only | A | [AMSAT-DL forum][amsat-dl-tcxo] |
| R25 | Abracon ASTX-H11 25 MHz TCXO (1), bare, cold spray then soldering iron, about 5 to 50 °C | 144.42 MHz, multiplied | Under 100 Hz (under 0.69 ppm), settling in a few seconds | Under about 230 over about 3 s; a crude upper bound | By ear | A | [NZ0I][nz0i] |
| — | A ±50 ppb carrier-grade quartz TCXO under a heat gun | — | Up to 450 ppb, nine times its specification | None: no time base. It would have to take at least 54 s to stay under 8.3 ppb/s | Vendor demonstration | M | [Holbrook 2017][holbrook] |

- **Measured slopes are 2–17 ppb/°C on three units:** about 2 ppb per 1 °C and 3.5 ppb/°C averaged over 10–50 °C for the QDX's part [derived: 140 ppb ÷ 40 °C]; about 3.5 ppb/°C for a chamber-tested TCXO on file ([P], [Bui et al. 2022][bui]); 17 ppb/°C for the LoRa module. The 20–100 ppb/°C used in rows R5 and R22 is a datasheet range. Typical slopes and their spread for ±0.5 ppm quartz TCXOs were not found.
- **Outside its rated range a TCXO's compensation collapses.** Quartz TCXOs rated to +85 °C go from about 10 ppb/°C at 85–95 °C to almost 3000 ppb/°C at 125 °C in a vendor comparison of five industrial and two commercial parts ([M], [SiTime AN10063][an10063]). At 0.5 °C/min that is 25 ppb/s. The main review notes this matters for a radio left in a hot vehicle only if the oscillator exceeds its rated range.

## Excursion, reversal and curvature matter as much as rate

Over minutes the frequency moves by tens to hundreds of ppb and changes direction, so a single rate describes it poorly. The main review concludes that a constant-rate model holds for "at most a few tens of seconds" around a thermal event.

| Event | Excursion | Window | Radio | Source |
|---|---|---|---|---|
| Key-down, 10 W | 203 ppb peak to peak; 76 ppb in the worst 60 s | 5 min | IC-705 (1) | [AB4OJ][ab4oj-705] |
| Fan on and off, 75 W | 27 ppb peak to peak (main review); 22.6 ppb from the start (gap-closing review) | 105 s | IC-9700 (1) | [AB4OJ][ab4oj-9700] |
| Warm-up with FT8 duty | 27, 39 and 35 ppb at 1296, 432 and 144 MHz | 10–20 min | IC-9700 (1) | [ARRL Lab][qst-9700] |
| Warm-up | 70 ppb | 5 min | IC-7100 (1) | [PA2S][pa2s] |
| One WSPR transmission; one FST4W-1800 transmission | 35 ppb; 123 ppb | 110.6 s; 30 min | QDX (1) | [WB6CXC][wb6cxc] |
| After two FST4W-300 transmissions | 75 ppb, 20 ppb retained (10 MHz assumed) | — | QDX (1) | [Griffiths et al.][griffiths] |
| Transmit-start chirp | 139–208 ppb | 10–20 s | IC-746 with TCXO option, IC-910 | [pnwvhfs][pnwvhfs] |
| Unmodified radio, continuous transmit and receive | About 0.31–0.35 ppm, indirect | Not stated | IC-9700 | [PA2V][pa2v] |
| Transmit heating 25 → 52 °C | 1.0 ppm, with 0.5 ppm hysteresis | Not stated | KX3 (1) | [OZ7BQ][oz7bq] |
| Day to night | 0.35 ppm | About 12 h | 2 m stations | [N6GN][n6gn] |

- **Reversals.** The IC-705 sags, rises and then falls. The IC-9700 swings from +0.97 to −1.13 ppb/s within a minute. The Bullseye LNB system reversed inside 3–4 minutes. The main review reads the IC-705 reversal as compensation lag, a thermal gradient or a turning point of the residual curve, and notes that a static slope cannot reproduce it.
- **Rate of change of rate.** 0.025–0.037 ppb/s² at the IC-705 turnover (+1.3 to −0.9 ppb/s within 60–90 s) and about 0.075 ppb/s² across the IC-9700 fan stop. Two events on two radios.
- **Warm-up and light duty** stay within about 70 ppb per five minutes (main review).
- **The tolerance band caps long excursions.** Two ±0.5 ppm radios cannot keep a pairwise 8.3 ppb/s for more than about 240 s, or 1.0 ppb/s for more than about 2000 s, without one leaving its band (standards review).

## Steps exist independently of slew

Discrete jumps of 2 to 140 ppb are documented on single units. No source says how often they occur. A slew figure cannot represent them: a 100 ppb step equals 8.3 ppb/s sustained for 12 s (gap-closing review). The closing section tabulates them.

- **Fan start.** +2.3 Hz at 1241.1 MHz, 1.85 ppb, effectively instantaneous at the counter's update rate; one run on one IC-9700 ([AB4OJ][ab4oj-9700]).
- **Reference synchronisation.** Engaging "Sync to REF IN" on one IC-9700 removed a +12.0 Hz error at 144.1 MHz, 83 ppb, in one operation. The scheme is a periodic correction, so smaller steps recur in use; nothing opened gives their size or interval. An external reference makes them more frequent and smaller, without removing the drift ([A], [amsat-bb][amsat-bb]). Only injection locking the 49.152 MHz oscillator is reported to remove it: within 0.1 Hz, band and method not stated ([C/A], [PA2V][pa2v]). A 2025 blog expects 1 Hz on all bands from the reference input alone and reports no measurement ([A], [W8TN][w8tn]).
- **Digital compensation steps.** A "Fox" 10 MHz TCXO (row G23) stepped by about 0.5 Hz, at most about 1.4 Hz (50–140 ppb), as its temperature rose slowly, ramping at about 1.5 ppb/s between steps (−1.4 Hz in 96 s); an "ECS" part of the same specification varied smoothly. One unit each, read from a plot, ramp rate illegible ([C], [WB6CXC][wb6cxc]). A Fox FOX924B 25 MHz TCXO jumped by about 10 Hz at 112 MHz and above, about 90 ppb, by ear ([A], [NZ0I][nz0i]). A third 10 MHz TCXO stepped up 20 mHz (2 ppb) within a second every 110 s or so and back about 25 s later, while "well within spec" ([A], [time-nuts][tn-steps]).
- **Micro-jumps** are spontaneous small frequency steps in quartz oscillators. Sizes: order 10 ppb typical with peaks to 300 ppb, a secondary figure quoting a 1997 paper that was not opened ([P], [Haapala et al. 2020][haapala]); 1–100 ppb, with parts screened out above about 33 ppb ([M-pat], [US 9,476,989][us9476989]); a worked example of about 20 ppb, with a few ppb enough to break satellite tracking ([M-pat], [US 10,802,156][us10802156]). A tutorial strip chart shows steps of about 1 ppb on one of three units in 10 h ([P-tut], [Vig][vig]).
- **Intermittent GPS correction.** A GPS-aided KiwiSDR, whose crystal is corrected every few seconds, shows a one-second frequency error with a standard deviation of 0.046 Hz at 10 MHz, 4.6 ppb ([C], [Griffiths et al. 2022][griffiths]). It is a spread that includes steps, not a step size.
- **Power cycle.** About 0.225 Hz, 9 ppb at 25 MHz, on the QDX's TCXO ([WB6CXC][wb6cxc]).
- **Orientation.** 2 ppb per g on one ±0.5 ppm part and 0.2–0.5 ppb per g on another ([RST2520A][rst2520a]; [RPT7050D][rpt7050d]).

## Component evidence: slope limits, sensor lag and hysteresis

Datasheets bound a quasi-static slope and say nothing about fast events. The mechanisms that produce fast TCXO slew are named in the literature but not measured at stated rates.

### Slopes and the one printed slew

| Part | Specification | Test condition | ppb/s at the stated ramp | Class | Source |
|---|---|---|---|---|---|
| Rakon RST2520A, ±0.5 ppm, −40…+85 °C | Slope ±0.1 ppm/°C maximum; static hysteresis 0.6 ppm; draft warning | One reading at least every 2 °C | No ramp stated | M | [Rakon][rst2520a] |
| Jauch JT21GLE, ±0.5 ppm GPS TCXO | Slope 0.1 ppm/°C maximum; static hysteresis 0.6 ppm maximum | Maximum temperature step 2 °C | No ramp stated | M | [Jauch][jauch] |
| Rakon RPT7050D, ±0.2–0.5 ppm, −55…+105 °C | Slope 20–100 ppb/°C by grade | 1 °C/min ramp | 0.33–1.67 | M | [Rakon][rpt7050d] |
| TXC 7N19471003, ±0.25 ppm quartz | Slope ±0.1 ppm/°C maximum | No ramp attached | 0.83 at 0.5 °C/min; 1.67 at 1 °C/min; 8.3 at 5 °C/min | M | [TXC][txc] |
| Kyocera KT2520K, ±0.5 ppm "for GNSS"; CTS 579; Microchip TX-552 | Static band only | — | — | M | [Kyocera][kt2520]; [CTS][cts579]; [Microchip][tx552] |
| R23: SiTime SiT5186 (MEMS), ±0.5 ppm grade | Slope ±15 ppb/°C typical; "dynamic frequency change during temperature ramp" **±0.13 ppb/s typical** (±0.21 and ±0.50 for the ±1 and ±2.5 ppm grades) | 0.5 °C/min, −40…105 °C | 0.13 | M | [SiTime][sit5186] |
| SiTime SiT5155 (MEMS), ±0.5 ppm GNSS TCXO | ±15 ppb/°C | 0.5 °C/min | 0.125; 0.25 at 1 °C/min | M | [SiTime][sit5155] |
| SiTime SiT5357 and SiT5356 (MEMS), ±0.1 and ±0.2–0.25 ppm grades | Slope ±2 and ±10 ppb/°C maximum; dynamic ±0.02 and ±0.08 ppb/s maximum (±0.008 and ±0.05 typical); hysteresis ±20–27 ppb maximum | 0.5 °C/min | 0.02; 0.08 | M | [SiT5357][sit5357]; [SiT5356][sit5356] |

The main review's conversion, rate = slope × ramp at the crystal (ppb/s, one oscillator):

| Slope | 0.02 °C/min | 0.1 °C/min | 0.5 °C/min | 1 °C/min | 2 °C/min | 5 °C/min |
|---|---|---|---|---|---|---|
| 3.5 ppb/°C (one measured part) | 0.001 | 0.006 | 0.029 | 0.058 | 0.12 | 0.29 |
| 15 ppb/°C (SiT5186 typical) | 0.005 | 0.025 | 0.125 | 0.25 | 0.50 | 1.25 |
| 20 ppb/°C (RPT7050D best grade) | 0.007 | 0.033 | 0.17 | 0.33 | 0.67 | 1.67 |
| 100 ppb/°C (datasheet maximum) | 0.033 | 0.17 | 0.83 | 1.67 | 3.3 | 8.3 |

The last cell equals the planner's 8.3 ppb/s. The main review calls 5 °C/min "a harsh-environment qualification rate".

### Why a datasheet ramp figure cannot be scaled to fast events

- **The specification is quasi-static.** Slopes are tested at 2 °C steps or at 0.5–1 °C/min. The one printed slew equals slope times ramp: 2 ppb/°C × 0.5 °C/min = 0.017 ppb/s against ±0.02 specified. The quartz review reads it as "not a test of fast transients". No quartz TCXO datasheet opened covers faster ramps or switched airflow. A crystal-industry contribution to a standards group says frequency against time is "never specified for frequency control products", and that chamber ramps above 5 °C/min are erratic ([S], [McCormick, February 2021][mccormick-feb]; [March 2021][mccormick-mar]).
- **Transceiver-class parts carry no slope guarantee.** A ±0.5 ppm quartz TCXO with no slope specification, the KT2520 class, is covered by none of the figures above; taking 100 ppb/°C for it is "an assumption by analogy" (standards review). The 0.5 °C/min ramp is a test convention shared with telecom standards ([S], [ITU-T G.8273][itu-g8273]), not a claim about environments.
- **The sensor leads the crystal.** A TCXO corrects on its sensor's temperature, so a ramp leaves an error until the crystal catches up: about 25 s in one patent's example ([M-pat], [US 10,404,209][us10404209]). The quartz review estimates 0.13–0.42 ppm of error, growing at **5–17 ppb/s for a few tens of seconds at the onset of a 1 °C/min ramp**, for an uncompensated slope of 0.3–1 ppm/°C; it reverses when the ramp stops. This is an upper-range estimate, not a measurement. A vendor puts quartz TCXO compensation bandwidth at 5–10 Hz ([M], [SiTime 2018][sitime-tech2018]), a time constant of 16–32 ms, so the recent-literature review places the dynamic error in the sensor-to-crystal temperature difference, not in loop speed.
- **The crystal has a rate-dependent term.** A classical tutorial says the thermal-transient effect distorts a TCXO's static curve and shows up as apparent hysteresis that grows with the rate of temperature change ([P-tut], [Vig][vig-dyn]). No opened source quantifies it for a TCXO.
- **Local perturbations.** Two TCXO examples in a maker's note show perturbations of about 4.5 ppm within about 3 °C near −10 °C and about 1 ppm near −20 °C; that maker screens all production with a fine temperature sweep ([M], [Rakon][rakon-pert]). The quartz review notes that an unscreened part crossing a 1 ppm/°C perturbation at more than 0.5 °C/min would exceed 8.3 ppb/s. A tutorial puts older TCXOs' maximum slopes "on the order of 1 ppm/°C" ([Vig][vig]); the quartz review reads that as about ten times a modern ±0.5 ppm part inside its rated range.

### Hysteresis

Hysteresis is the difference in frequency at one temperature between heating and cooling. It is an offset that appears after a thermal cycle, not a rate.

- **Datasheets:** 0.6 ppm maximum, defined at 25 °C before and after a full cycle ([RST2520A][rst2520a]; [Jauch][jauch]).
- **Measured:** ten 10 MHz TCXOs gave 529–916 ppb over a −40 to 80 °C cycle, mean 689 ppb; seven of the ten exceed 0.6 ppm. A history-based correction cut it to 131–170 ppb. The ramp rate is not stated and the paper itself notes sensor-to-crystal lag at fast changes ([P], [Wang and Wu 2020][wang-wu]).
- **In radios:** 0.5 ppm on a KX3 between 52 and 38 °C ([OZ7BQ][oz7bq]); an opening of up to about 60 ppb on the QDX's TCXO over 6–60 °C (plot, coarse; [WB6CXC][wb6cxc]).
- **After soldering.** 125 TCXOs at 38.88 MHz sat 1.1 ± 0.22 ppm from their final frequency 48 h after reflow soldering and took about 30 days to settle, with a logarithmic decay; 25 TCXOs at 19.44 MHz showed 7.9 ± 2.6 ppm at 1 h and 5.4 ± 1.7 ppm at 24 h ([M] conference paper, [Neubig][neubig]). As a slew this is about 0.03 ppb/s (quartz review).
- The recent-literature review points out that part of any hysteresis measured at a finite ramp is sensor lag, and that no source separates the two.

### What MEMS TCXOs claim, and on whose authority

A MEMS TCXO uses a silicon resonator in place of quartz. Every MEMS figure here is a vendor's own.

- **Datasheets** give slopes of ±2 to ±15 ppb/°C, hysteresis of ±20–27 ppb and "no activity dips or micro jumps" (the tables above; [SiT5356][sit5356]).
- **A vendor-authored conference paper** gives ±100 ppb over −40…85 °C, hysteresis under 30 ppb at 1 °C/min, and a telecom target of ±0.1 ppm held during ramps of 1 °C/s ([P-conf], [Roshan et al. 2016][roshan]).
- **Vendor comparisons** report quartz TCXOs degrading by ±200 to ±500 ppb under transients ([SiTime][sitime-top8]) and the airflow and heat-gun results above. They name no quartz part, or one.
- **Independent context.** An ovenised MEMS oscillator in a peer-reviewed paper, not a TCXO, showed no discernible change under a 32 °C ramp in 4 minutes, at a residual −1.2 ppb/°C; the review bounds it at 0.16–0.32 ppb/s from the static coefficient ([P], [Wojciechowski and Olsson 2015][wojciechowski]).
- No independent test of a MEMS TCXO under airflow or fast ramps was found (quartz review). No radio in the evidence is known to contain one.

## Specifications and other systems' requirements leave rate open

No specification opened for this class states a rate, a slope or a behaviour under transmit duty. Clauses with a time condition say nothing about the interval before it.

- **Icom:** ±0.5 ppm over −10…+60 °C (IC-7300, IC-9700, IC-705) or 0…+50 °C (IC-7100 at 430 MHz, IC-7610), with no warm-up condition on the pages opened ([M]).
- **Time clauses** ([M]; some from a third-party transcription): IC-7100 and IC-9100, ±0.5 ppm from 5 minutes after power-on ([rigpix][rigpix-ic7100]; [IC-9100 manual][ic9100]); FT-991A and FTDX10, ±0.5 ppm after 1 minute ([FT-991A][rigpix-ft991a]; [FTDX10][rigpix-ftdx10]); FT-818, ±0.5 ppm at 25 °C; FT-891, ±0.5 ppm over −10…+50 °C ([FT-818][rigpix-ft818]; [FT-891][rigpix-ft891]); FT-817 and FT-857D, ±4 ppm for 60 minutes then ±1 ppm/h, ±0.5 ppm with the optional TCXO-9 ([FT-817][rigpix-ft817]; [FT-857D][rigpix-ft857d]); TS-590SG, ±5 ppm, ±0.5 ppm with its option ([TS-590SG][rigpix-ts590sg]).
- **What the clause permits.** ±0.5 ppm reached within 5 minutes allows 1.67 ppb/s on average, and within 1 minute 8.3 ppb/s, without a violation. The gap-closing review calls the match with the planner's 8.3 ppb/s "a coincidence of arithmetic, not a measurement".
- **Non-TCXO clauses, for scale.** ±7 ppm in the first hour permits 1.98 ppb/s one-sided, ±4 ppm in 60 minutes 1.11 ppb/s, and ±1 ppm/h is 0.278 ppb/s (gap-closing review).
- **What the band permits.** It is 1 ppm wide; it limits neither how fast nor how often the frequency crosses it. For scale, ±0.5 ppm is ±7 Hz on 20 m ([WB6CXC][wb6cxc]).
- **Laboratory reviews do not fill the gap.** Of about 35 review documents the gap-closing review opened (QST, RadCom, AB4OJ), only the AB4OJ IC-9700 report contains a frequency-against-time table. The IC-705 report and the QST January 2020 Lab Notes, already on file from the main review, are the only others. The AB4OJ reports for the IC-7300, IC-7610, IC-7100, FT-710 and FT-991 have no drift test ([AB4OJ index][ab4oj-index]; list in [the main review][tcxo]). The regulatory test stabilises at each temperature step before measuring, which removes ramp effects by construction ([S], [47 CFR 2.1055][cfr]).

Other systems that use TCXOs state requirements, not behaviour:

- **Satellite navigation receivers.** One module maker defines the stress as Δf/Δt, warns that a quick temperature change at the oscillator can lose phase lock, advises distance from fans, and gives no number ([M], [u-blox][ublox-neo]; [u-blox][ublox-max]). A trade article gives "common limits" of 40–500 ppb in the first seconds after power-up and **5 ppb/s thereafter**, with no primary source (R24; [A/M], [EDN 2013][edn]). One disciplined-clock design limits its own steering to **3 ppb/s** ([C] restating a manual, [SparkFun][sparkfun]); the later GPS-disciplined review found no primary document for this figure, considers it possibly a transcription of the 30 ppb/s limit in another receiver family's documentation, and judges it unsupported (see [note 32](32-gps-disciplined-references.md)). Receiver-clock noise at 1 s is 0.5–1.3 ppb on two phones and one mid-grade receiver on two antennas, and 0.1 ppb on a geodetic receiver ([P], [Lehtola et al. 2019][lehtola]): deviations, not slews.
- **Low-power wide-area modules.** With a TCXO beside a +15 dBm PA, drift in the first 2 s is "below 20 Hz/s" at 915 MHz, under 21.9 ppb/s. That is an upper reading of a maker's graph and does not show a TCXO reaches it ([Hofmann et al.][hofmann], from [Semtech][semtech-an37]). The maker says that at +22 dBm "for a 1 second transmission, a TCXO is necessary"; another calls a TCXO about ten times better than a crystal and restates Sigfox certification limits of 30 Hz/s for 320 ms and 20 Hz/s for 1.76 s, which are 34.6 and 22.2 ppb/s at assumed carriers ([M], [ST][st-an5646]). The standards review stresses these are phone-module-sized boards, not desktop transceivers.
- **Cellular modems with compensated crystals.** A 3GPP study assumes 10 ppb/s idle and 25 ppb/s while transmitting at 23 dBm and cites no measurement ([S], [TR 45.820][tr45820]). A patent assumes a worst case of 600 ppb/s ([M-pat], [US 10,708,875][us10708875]). A sensor-plus-table scheme reached 27 ppb (3σ) at a ramp of 7 °C/h, limited by self-heating, sensor error, gradients, hysteresis and micro-jumps ([P], [Haapala et al. 2020][haapala]).
- **Weak-signal modes.** The WSPR decoder searches ±4 Hz of linear drift over 110.6 s: 2.6 ppb/s at 14.1 MHz, 1.3 at 28.1 MHz, 0.25 at 144 MHz ([C], [wsprd.c][wsprd]). With its half-step refinement the effective edge is about ±4.5 Hz, which gives the 2.9 and 1.45 ppb/s used in the census section below. FST4 and FST4W need oscillator drift plus path Doppler below the tone spacing over the whole sequence: 0.56 Hz in 300 s and 0.089 Hz in 1800 s, which at 14 MHz are 0.13 and 0.0035 ppb/s ([FST4 guide][fst4]). FT8 tolerates about 3 Hz in 12.6 s, 16.9 ppb/s at 14.074 MHz ([A], [wsjt-devel][wsjt-devel]). A satellite-modem author asks for under 0.5 Hz/s on transmit and receive ([A], [AMSAT-DL forum][amsat-dl-transponder]). The standards review notes that a decoder's range cannot bound real drift, because faster drifters are not decoded.

## The theoretical model runs above the transmit measurements

The [thermal-slew model][model] is a calculation from stated assumptions, not a measurement. For this class it adds short windows that no measurement resolves and a mechanism: in a quartz TCXO the fastest modelled slew comes from sensor lag, not residual slope. In the transmit cases it is higher than the largest modern measurement.

Its quartz TCXO cases are 20, 50 and 100 ppb/K of residual slope, with the crystal 5, 10 and 25 s behind the sensor and an uncompensated slope of 0.5 ppm/K, and a fourth "steep spot" case at 1 ppm/K locally with a 25 s lag. Only the 25 s lag rests on a patent example; the 5 and 10 s lags and the crystal slope are assumptions. Largest ten-second rates, one reference ([results][model-results]):

| Case (theoretical) | Moderate | Severe | Worst |
|---|---|---|---|
| 20 ppb/K, 5 s lag | 0.09 | 2.4 | 11 |
| 50 ppb/K, 10 s lag | 0.18 | 5.0 | 24 |
| 100 ppb/K, 25 s lag | 0.45 | 12 | 57 |
| Steep spot, 1 ppm/K locally, 25 s lag | 1.2 | 39 | 156 |
| MEMS TCXO, 5 ppb/K, no lag | 0.006 | 0.2 | 0.75 |

The moderate maximum is a mild load change, the severe maximum is transmit duty (2 minutes in every 10) and the worst maximum is a reference beside a PA at 9 °C/min. Selected scenarios, ppb/s over 10 s for the three quartz cases:

| Scenario (theoretical) | 20 ppb/K | 50 ppb/K | 100 ppb/K |
|---|---|---|---|
| Room cycling, 1.3 °C peak to peak, cased | 0.026 | 0.061 | 0.13 |
| Bare board, 3.7 °C cycling | 0.24 | 0.54 | 1.2 |
| Start of sustained transmission (25 °C rise, 15 min time constant) | 1.9 | 3.7 | 9.4 |
| Transmit duty | 2.4 | 5.0 | 12 |
| Parked vehicle in sun, +0.5 °C/min | 0.20 | 0.49 | 1.0 |
| Vehicle air-conditioning pull-down, −3 °C/min | 0.95 | 2.3 | 4.8 |
| Sun and cloud alternating | 1.9 | 3.9 | 9.6 |
| Carried between environments 30 °C apart | 11 | 22 | 55 |

How it compares with the measured traces:

- **Against the IC-705** (1.57 ppb/s over 30 s, 0.97 over 120 s), the model's mildest case under transmit duty gives 2.8 ppb/s over 1 s, 2.4 over 10 s and 1.8 over 30 s ([case table][model-cases]); at 30 s the 20, 50 and 100 ppb/K cases are 1.1, 2.3 and 5.6 times the measurement and the steep-spot case about 17 times. Its README calls such comparisons loose: "on the right scale", not calibrated.
- **At an equal 30 s window** the transmit-duty cases give 1.76, 3.66 and 8.80 ppb/s, which is 1.1, 2.3 and 5.6 times the measured 1.57 [derived from the [case table][model-csv]: 30 s excursions of 52.8, 109.9 and 264.1 ppb ÷ 30 s; ÷ 1.57]. The ten-second severe figures are 1.5, 3.2 and 7.6 times 1.57, across unequal windows [derived].
- **Sustained transmission**, the nearer scenario to a key-down, gives 1.23, 2.36 and 6.16 ppb/s over 30 s (0.8, 1.5 and 3.9 times the measurement) and 147, 360 and 733 ppb over 300 s against the measured 203 ppb [derived from the same table]. The measurement falls between the 20 and 50 ppb/K cases.

Why the model may be high:

- Its transmit scenarios rest on one example of a 25 °C internal rise and an assumed 15-minute time constant. No temperature rate inside a radio has been measured, and the README calls these its weakest inputs.
- 100 ppb/K is a datasheet limit; measured slopes on three units are 2–17 ppb/°C.
- The lag term dominates short windows and comes from one patent example plus assumptions.
- The measured secants are lower bounds, and nothing measured resolves 1–10 s, where the model's excess is largest.
- The measurement is one unit at 10 W.

The model also omits what the traces show beyond rate: it has no hysteresis, compensation steps, micro-jumps or supply effects, and its smooth scenarios do not reproduce the IC-705's reversal.

## The WSPR census cannot be assigned to this class

The [census][census] counts the drift field of 176 million WSPR reports from four weeks of 2026. Its stations mix GPS-disciplined beacons, TCXO transceivers and plain-crystal kits without labels, and its README states that no row can be assigned to one reference class. Everything below describes the amateur population, not ±0.5 ppm TCXO radios.

- **Transmitting moves the frequency more often than receiving.** On 14 MHz, 9.33 % of 1,442,036 transmissions show a nonzero transmitter-side drift (threshold 0.48 ppb/s, carrier-referred) against 1.18 % of 3,641,347 receive intervals. On 28 MHz it is 15.35 % against 2.62 % (threshold 0.24 ppb/s). The transmit side is five to twenty-five times the receive side from 1.8 to 28 MHz, and mostly downward on 14 MHz. This agrees in kind with this note's finding that the transmitter sets the rate.
- **A minority drifts habitually.** On 14 MHz, 59 % of transmitter station-weeks never show a nonzero median and 9.6 % show one in at least half their transmissions.
- **Receivers:** 98.8 % of 14 MHz receive intervals are under 0.48 ppb/s; 0.013 % reach 2.4 ppb/s.
- **Several ppb/s occur while transmitting.** On 3.5 MHz, 0.55 % of transmissions change at 4.4 ppb/s or more and 0.22 % at 9.5 ppb/s or more.
- **What it cannot show.** It is censored above the decoder's search limit (2.9 ppb/s on 14 MHz, 1.45 on 28 MHz). It fits a straight line over 110.6 s, so a 10 s chirp appears as a small slope or not at all. It favours working equipment. It covers one duty pattern.

The gap-closing review offers a mechanism for the rise with band, a fixed fractional self-heating drift scaled by the carrier and quantised to 1 Hz, and found no analysis by transmitter type. A peer-reviewed study of 45 mixed amateur recordings of a 5 MHz time signal discarded two data sets for drift and corrected five for a constant offset, without per-radio rates ([P], [Collins et al., DOI 10.1109/LGRS.2021.3063361][collins-grsl]).

## What each review concluded about the allowances

The planner allows 0.33, 1.0 and 8.3 ppb/s pairwise for steady room, indoor HVAC and rapid thermal change. This note does not judge those values; [the allowances note][allow-note] does. Each review's own verdict:

| Review | 0.33 (steady room) | 1.0 (indoor HVAC) | 8.3 (rapid thermal change) |
|---|---|---|---|
| [Main review][tcxo] | Supported, with about tenfold margin, only for two warmed-up radios in a receive-like steady state. Exceeded by one radio in warm-up, intermittent transmit or key-down; one key-down IC-705 alone moves 203 ppb in five minutes against 100 ppb allowed for the pair | Plausible as an HVAC bound by datasheet arithmetic only, with no measurement. Too low for transmitting pairs: one radio reaches 1.0–1.6 ppb/s for 15–60 s | Above every measured modern thermal slew by about 2.5–5 times. Equal to one maximum-slope part at 5 °C/min; two opposed would give 16.7. At the low edge of the chirp anecdote. Says nothing about steps |
| [Gap-closing, radio traces][traces] | At the limit or exceeded during ordinary transmit duty in a steady room (QDX 0.97 of it for one unit; IC-9700 3.4 times). Receive-only figures are far inside | Exceeded by keying and fan transients (1.13 and 1.57 times); untested for HVAC itself | Not contradicted by any measured slew (largest ratio 0.14–0.19). Steps of 50–140 ppb equal 8.3 ppb/s for 6–17 s and are not slew |
| [Gap-closing, recent literature][recent] | Not contradicted, "but supported only by derived values from one community coefficient" (0.03 ppb/s at 7 °C/h) | 50 ppb/°C would use 0.83 of it at 1 °C/min | The heat-gun excursion would need at least 54 s. Hysteresis and steps fall outside a slew allowance |
| [Standards review][std] | Marginal immediately after a long transmission; otherwise not contradicted | Depends on the radio's unspecified slope: 1.67 ppb/s for an opposed pair of 100 ppb/°C parts at 0.5 °C/min; 0.25 for a 15 ppb/°C pair | "Not demonstrated safe for a compact keyed radio". Over long integrations the static band binds, not the rate |
| [Quartz physics review][quartz] | Consistent with 0.1 ppm/°C at 0.10 °C/min per end | The same at 0.30 °C/min per end | The same at 2.5 °C/min per end, but the same size as the estimated lag transient at a 1 °C/min onset (5–17 ppb/s). Hysteresis and steps are separate |

The main review also proposes single-radio ranges "from few units": at most 0.05 ppb/s and 20 ppb per five minutes when settled; 0.3–0.5 ppb/s and 70–100 ppb per five minutes in warm-up, intermittent transmit and fan cycling; 1–1.6 ppb/s for up to a minute and about 200 ppb per five minutes at key-down from rest; 8–20 ppb/s for 10–20 s for a harsh ramp on a maximum-slope part or the older chirp.

## Closing tables

### Single-radio rate by state

Rates in ppb/s for one radio. **Moderate** is the low or typical measured value in that state. **Severe** is the largest credible measurement on a modern radio. **Worst case** is the largest figure of any kind: an anecdote, an older design, a specification or datasheet product, or the theoretical model, each marked. Windows are in parentheses.

| State | Moderate | Severe | Worst case |
|---|---|---|---|
| Settled in receive | 0.002–0.003 (3 h). Two station radios, reference type unstated [C/A]. 0.0006 (30 min) for an IC-9700 held to an external reference | <0.02 (30 min). One FT-1000MP with TCXO; an upper bound [C/A] | Not established. No window under 30 min was measured. One TCXO used as an LNB reference "changed every second" within ±0.31 ppm until shielded [A] |
| Warm-up from cold | 0.03–0.11 (first hour). Four radios, carrier assumed [L, secondary]. ≈0.08 (30 min), one TCXO radio [A] | 0.27 (60 s). One IC-9700 with FT8 duty, VCXO reference [C]. 0.23 (5 min), one IC-7100 [C, on file] | 1.67 (5 min) or 8.3 (1 min) permitted by an "after N minutes" clause; a specification, not a measurement. 0.85–1.7 (3–4 min) if one LNB's TCXO moved; ambiguous [C] |
| Intermittent transmit | ≤0.05 (15 s) after warm-up, one IC-9700 [C]. 0.042 (110.6 s), one IC-705 [A]. 0.068 (1800 s), one QDX [C] | 0.32 (110.6 s). One QDX with TCXO [C]. 0.2–0.3 (110.6 s), one IC-7300, integer field [A; C] | 0.64 (110.6 s), the IC-7300's 14 MHz reading, limited by quantisation. 0.12–0.46, TS-2000, window assumed [A]. Model, transmit duty: 2.4–12 (10 s), theoretical |
| Continuous key-down | 0.97 (120 s); 0.85 (last 4 min). One IC-705 at 10 W [C] | 1.57 (30 s); 1.28 (60 s). The same trace, read from a figure | 5.8 (120 s) and 6.9–9.3 (15 s) for a non-TCXO IC-746 [A/C]. Model, sustained transmission: 1.9–9.4 (10 s), theoretical |
| Fan switching | No rate; "several hertz" at 430 MHz on one IC-7100 [C, on file] | 0.97 and 1.13 (15 s). One IC-9700 at 75 W, VCXO reference [C; L] | Not established for a packaged TCXO |
| After transmit | 0.013 (5 min). One IC-9700 [derived] | 0.17–0.24 initially (time constant 230 s). One QDX; carrier not stated [C] | 1.16 (60 s). One IC-746PRO with a heated crystal, not a TCXO [C] |
| Transmit–receive transition | 0 on a second consecutive WSPR transmission, one IC-7300 [A; C] | 0.2–0.3 (110.6 s), first transmission, one IC-7300 [A; C] | ≈7–21 (10–20 s). IC-746 with TCXO option and IC-910; anecdote, low confidence, TCXO status disputed, attributed to supply voltage |
| Room and HVAC | Not measured. Under 0.01, from 2 ppb per 1 °C on one TCXO and an assumed cycle [C]. Model, cased: 0.03–0.13, theoretical | Not measured. 0.03–0.17 from 20–100 ppb/°C at 0.1 °C/min, datasheet arithmetic | Not measured in a radio. 0.83 from 100 ppb/°C at 0.5 °C/min. One bare TCXO on a bench: about 1.5 (96 s) between steps, ramp rate unknown [C, plot]. Model, bare board: 0.24–1.2, theoretical |
| Vehicle and outdoors | Not measured. 0.28–0.45 from one 17 ppb/°C module at 1–1.6 °C/min [C coefficient] | Not measured. 0.33–1.7 from 20–100 ppb/°C at 1 °C/min | Not measured. 1.7–8.3 at 5 °C/min. Lag transient 5–17 at a 1 °C/min onset, an estimate. Model: up to 11–55 for the 20–100 ppb/K cases carried between environments 30 °C apart, and 75–118 for the steep-spot case (vehicle vent, carried), theoretical. Under about 230 for a deliberate thermal shock of a bare TCXO [A] |

### Steps

| Step | Size | How often | Unit | Class | Source |
|---|---|---|---|---|---|
| Fan start | 2.3 Hz at 1241.1 MHz = 1.85 ppb | Seen at one fan start | IC-9700 (1), VCXO | C; L | [AB4OJ][ab4oj-9700] |
| Reference synchronisation engaged | 12.0 Hz at 144.1 MHz = 83 ppb | Once on engaging; smaller periodic corrections of undocumented size and interval | IC-9700 (1) | C | [AB4OJ][ab4oj-9700] |
| Digital compensation | 0.5–1.4 Hz at 10 MHz = 50–140 ppb | Several in one slow ramp, about 96 s apart in the plot | "Fox" 10 MHz TCXO (1) | C, plot | [WB6CXC][wb6cxc] |
| Digital compensation | About 10 Hz at 112 MHz ≈ 90 ppb | Not stated | Fox FOX924B (1), by ear | A | [NZ0I][nz0i] |
| Periodic step | 20 mHz at 10 MHz = 2 ppb | Every 110 s or so, back after about 25 s | 10 MHz TCXO (1) | A | [time-nuts][tn-steps] |
| Micro-jump | 10 ppb typical, 300 ppb peak; 1–100 ppb, screened at 33 ppb; about 20 ppb example | No statistics found | Quartz TCXOs in general | P (secondary); M-pat | [Haapala et al.][haapala]; [US 9,476,989][us9476989]; [US 10,802,156][us10802156] |
| Power cycle | 0.225 Hz at 25 MHz = 9 ppb | Each power cycle | QDX's TCXO (1) | C | [WB6CXC][wb6cxc] |
| Hysteresis (an offset after a thermal cycle) | 0.53–0.92 ppm measured; 0.6 ppm datasheet maximum; 0.5 ppm on one KX3 | After a large temperature cycle | Ten TCXOs; two datasheets; one radio | P; M; A | [Wang and Wu][wang-wu]; [Jauch][jauch]; [OZ7BQ][oz7bq] |
| Supply change | ±0.1 to ±0.2 ppm for ±5 % | At keying if the oscillator supply sags; not measured in a radio | Two ±0.5 ppm parts | M | [IT3205CE][it3205ce]; [Jauch][jauch] |
| Orientation | 0.2–2 ppb per g | On tilting | Two parts | M | [RST2520A][rst2520a]; [RPT7050D][rpt7050d] |

## Where sources disagree

1. **Did the chirping radios have a TCXO?** The main review files the 7–21 ppb/s chirp under TCXO-equipped radios, because W7IUV writes of IC-746 units "with the TCXO option" and N6GN of "the Icom TCXO" in the IC-746 and IC-910. The gap-closing review moves it to free-running crystals "unless the optional unit was fitted", because the standard IC-746PRO/IC-7400 reference is a ±7 ppm crystal, and because one heated-crystal unit measured 6 to 60 times lower. The specification it cites is the IC-7400's and the IC-706MKIIG's; the anecdotes name the IC-746 and IC-910. The gap-closing review itself says the instrumented unit and the anecdote "do not describe the same configuration". It also describes that unit's fan as running "only in transmit" in one place and as "continuous" in another. The chirp stays an anecdote about TCXO-optioned units by its sources' own words, with no instrument, no stated window from the first source, and a non-thermal cause.
2. **IC-9700 reference.** A VCXO steered by firmware (test report) against a TCXO (community pages, unopened). The main review keeps its figures among "modern ±0.5 ppm" radios; the gap-closing review says they are not TCXO evidence. Neither explains what the firmware steers toward when no external reference is connected, as in the ARRL Lab test.
3. **Evidence class.** AB4OJ reports: [C] in the main review, [L] in the gap-closing review. The G0MJI IC-7300 report: [A] against [C]. The Griffiths paper: [C, non-refereed] against [P-conf].
4. **Hysteresis.** "Up to 0.6 ppm" (datasheets; main and quartz reviews) against 0.53–0.92 ppm measured, which the recent-literature review calls "contradicted upward". The definitions differ: a return to 25 °C after a full cycle against the largest gap between branches over −40 to 80 °C. A tutorial plot shows 0.2–0.3 ppm ([Vig][vig]).
5. **Step sizes.** The quartz review carries about 2 ppb for digital compensation steps and up to about 20 ppb for micro-jumps. The gap-closing reviews report 50–140 ppb compensation steps, and 10 ppb typical with 300 ppb peaks or 1–100 ppb for micro-jumps. All are single units, secondary citations or patents. The main review declined to use the two patents because it retrieved them only as scanned images; the quartz review cites text from the same patents (the 25 s lag and the 20 ppb example).
6. **IC-705.** A 203 ppb key-down excursion against a blog's "no drift" on HF WSPR ([OH8STN][oh8stn]) and 2 Hz per transmission at 432 MHz. The main review reconciles them: duty and power differ by an order of magnitude, and WSPR at HF cannot resolve 10⁻⁸.
7. **Day-to-night 50 Hz at 2 m.** "Oscillator class not stated" (main review) against "a station with a high-stability TCXO" (gap-closing review), from the same post.
8. **QDX recovery.** Three readings of one measurement: 0.55 Hz at 10 MHz (0.24 ppb/s), 0.55 Hz at 14.1 MHz (0.17) and 0.75 Hz at 14.1 MHz (0.23). The paper does not state the carrier. The full amplitude at 10 MHz would give 0.33 ppb/s [derived: 0.75 Hz ÷ 230 s ÷ 10 MHz].
9. **WSPR drift field.** The main review cites a database schema giving the range as −3…3 with an unknown unit. The census reads the decoder: a search over −4…+4, in hertz across the transmission, printed after truncation toward zero, so a report of 1 needs a true change of about 0.75 Hz or more. The gap-closing review treats the IC-7300's "−1" on lower bands as an upper bound (0.64 ppb/s at 14.1 MHz). Under the census's reading it is a lower bound: at least 0.48 ppb/s at 14.1 MHz. The same fractional drift at 50.3 MHz would then be at least 2.7 Hz [derived: 0.75 × 50.3 ÷ 14.1], reported as 2 or more, yet the report is −1. A constant "−1" from 14 to 50 MHz is hard to square with one fixed fractional drift. This note cannot resolve it; the receiving stations' own drift is one unknown.
10. **Cause of first-transmission drift.** Transmit transition (gap-closing review, from the 0 % and 100 % drive result) against PA heating (QDX author; the usual assumption).
11. **Datasheet reading of 1.0 ppb/s.** "Conservative by arithmetic" for HVAC (main review: a maximum-slope part needs about 0.6 °C/min) against "not guaranteed" (standards review: an opposed pair of such parts at 0.5 °C/min gives 1.67). The arithmetic agrees; one counts one end and the other two.
12. **Old and new views of a TCXO radio.** "Stable to a fraction of a hertz once warm" (2006, HF, receive) against "about 1 ppb/s" (2019 on, UHF, transmit, GPS-referenced instruments). The main review attributes the difference to resolution and operating condition, not oscillator generation.
13. **Inside sources**, as the reviews note. The IC-705 figure's time labels allow 420 s or 486 s. One IC-9700 table entry is printed "_3" and read as −3. A QDX slide equates ±0.07 ppm with ±3.125 Hz on 20 m; it is ±0.99 Hz. One datasheet prints a one-second stability in "ppb/s". A classic application note prints two TCXO supply sensitivities a thousand times apart (5 × 10⁻⁸ in its chart, 5 × 10⁻¹¹ in its text; [HP AN 200-2][hp200-2]). One paper's abstract gives 50 ppb (3σ) where its body gives 93 ppb for one group of units ([Haapala et al.][haapala]).

## What was not found

- **Ambient:** any trace of a TCXO transceiver against room or HVAC temperature, in a vehicle, in sun or shade, under external airflow or humidity.
- **The named example:** an IC-7100 key-down or fan trace with a time axis; a re-verified warm-up figure; the TCXO part number of any listed radio.
- **Short windows:** any transceiver slew under about 10 s, and only one approximate one at 10 s. The fan-start jump shows that sub-second structure exists.
- **Populations:** more than one unit of a model under one protocol; any statistic; two radios measured against each other.
- **Other models:** measurements for the FT-991A, FT-891, FT-710, FTDX10, FT-818 or FT-817 with TCXO-9, TS-590 with its option, K3, KX2, Flex or SunSDR; no KX3 trace during a long transmission.
- **Components:** typical slopes and unit spread for ±0.5 ppm quartz TCXOs; frequency error against ramp rate above 1 °C/min or under switched airflow; an Allan deviation curve in still air and in airflow; how often steps and micro-jumps occur; a datasheet step specification; a measured sensor-to-crystal lag; an independent test of MEMS claims.
- **IC-9700:** size and interval of its firmware corrections; the fan-cycle sawtooth reported before the firmware fix.
- **Radios in general:** steps from synthesiser relock, reference switching or tuning-word truncation; supply sag at the oscillator during keying.
- **Limits:** any chipset maker's numeric limit on reference drift rate; any regulatory drift-rate limit.
- **Analyses:** WSPR, FST4W or FT8 drift by transmitter type; new quantitative drift measurements dated 2024–2026 for this class.
- **Leads seen only in search summaries and not used:** 10–20 Hz per 30 s after transmit on an FT-897D with TCXO-9, cured by foam; TCXO compensation steps of about 3 Hz on a synthesiser board; locked and unlocked IC-9700 stability from a phase-noise test set; an IC-7300 forum thread.

## Limits of this note

- **The first-round reviews ran out of web-search allowance.** The main TCXO review, the standards review and the quartz review each lost web search part-way through and cite only what they had opened. Whole source families were never searched for the main review: the navigation and cellular literature on oscillator dynamics, time-nuts and similar archives, frequency-measuring-test results, satellite and microwave operators' pages, and manuals for Yaesu, Kenwood, Elecraft, Flex and SunSDR. Their not-accessed lists are under "Gaps" at the end of the last section of [the main review][tcxo], and at the end of section 8 of [the standards review][std] and of [the quartz review][quartz]. The two gap-closing reviews searched normally; their lists are in the closing section (d) of [the radio-trace review][traces] and section 7(d) of [the recent-literature review][recent].
- **Nearly every figure is one unit**, measured once, by one author. The gap-closing review counts eight units with numbers for this class in its pass: one IC-9700, one IC-7300, one IC-7100 by report, one QDX, two bench TCXOs and two TCXOs used as LNB references. No rate here is a population value.
- **This note opened no source.** It relies on the reviews' readings, including values digitised from one waterfall image and read from plots. It read the reviews' saved arithmetic and the model's case table without re-running them.
- **The IC-7100 figure is on file** from an earlier project record; its page could not be re-opened on the review date.
- **Fractional rates measured at 432–1296 MHz are carried to HF as fractions.** That holds only where the whole carrier comes from one reference.
- **The [thermal-slew model][model] is theoretical**, and the [WSPR census][census] is unlabelled by equipment. Neither is evidence about this class on its own.

## Sources

Links and DOIs are copied from the reviews.

**Peer-reviewed [P]**

- [Wang and Wu 2020, Sensors 20, 6812][wang-wu], DOI 10.3390/s20236812
- [Bui, Elango and Landry 2022, Sensors 22, 3135][bui], DOI 10.3390/s22093135 (on file, not re-read)
- [Haapala, Liscidini and Halonen 2020, IEEE Trans. Circuits and Systems I][haapala], DOI 10.1109/TCSI.2020.2973908
- [Wojciechowski and Olsson 2015, J. Microelectromechanical Systems][wojciechowski], DOI 10.1109/JMEMS.2015.2441045
- [Lehtola et al. 2019, Sensors 19, 3018][lehtola], DOI 10.3390/s19133018
- [Elsts et al. 2018, IEEE Trans. Industrial Informatics][elsts], DOI 10.1109/TII.2017.2778746
- [Collins, Montare, Frissell and Kazdan, IEEE GRSL][collins-grsl], DOI [10.1109/LGRS.2021.3063361](https://doi.org/10.1109/LGRS.2021.3063361)

**Conference papers, preprints and tutorials [P-conf], [P-tut]**

- [Griffiths et al., TAPR/ARRL DCC 2022][griffiths] (non-refereed proceedings)
- [Roshan et al., ISSCC 2016][roshan], DOI 10.1109/ISSCC.2016.7417976 (vendor-hosted copy)
- [Hofmann, Storek and Knopp, arXiv:2101.06016][hofmann]
- [Vig tutorial][vig]; [Vig, dynamic f–T stability][vig-dyn] (third-party copy)

**Standards and standards-body documents [S]**

- [3GPP TR 45.820 V13.1.0][tr45820]; [47 CFR 2.1055][cfr]; [ITU-T G.8273 (03/2018)][itu-g8273]
- IEEE 802.1 contributions: [McCormick, February 2021][mccormick-feb]; [McCormick, March 2021][mccormick-mar]

**Manufacturer documents and vendor articles [M]**

- Icom: [IC-7300][icom-7300]; [IC-9700][icom-9700]; [IC-9700 service manual][icom-9700-sm]; [IC-9700 V1.20 sheet][icom-v120]; [IC-7100][icom-7100]; [IC-705][icom-705]; [IC-7610][icom-7610]; manuals for the [IC-706MKIIG][ic706], [IC-7400][ic7400] and [IC-9100][ic9100]
- Third-party transcriptions of specifications (rigpix): [IC-7100][rigpix-ic7100]; [FT-817][rigpix-ft817]; [FT-857D][rigpix-ft857d]; [FT-991A][rigpix-ft991a]; [FTDX10][rigpix-ftdx10]; [FT-818][rigpix-ft818]; [FT-891][rigpix-ft891]; [TS-590SG][rigpix-ts590sg]; [KX2][rigpix-kx2]
- [Elecraft KX3 extended temperature-compensation procedure][kx3-proc]; [QRP Labs QDX][qdx]; [QRP Labs AN001][qrp-an001]; [HP AN 200-2][hp200-2]; [Neubig, reflow hysteresis paper][neubig]
- Quartz TCXOs: [Rakon RST2520A][rst2520a]; [Rakon IT3205CE][it3205ce]; [Rakon RPT7050D][rpt7050d]; [Rakon perturbation and slope note][rakon-pert]; [Jauch JT21GLE][jauch]; [TXC 7N19471003][txc]; [Kyocera KT2520K][kt2520]; [CTS 579][cts579]; [Microchip TX-552][tx552]
- SiTime: [SiT5186][sit5186]; [SiT5155][sit5155]; [SiT5357][sit5357]; [SiT5356][sit5356]; [AN10063][an10063]; [TN10028][tn10028]; [technology paper 2018][sitime-tech2018]; ["Top 8 influencers"][sitime-top8]; [Holbrook, Microwave Journal 2017][holbrook]
- Modules and receivers: [u-blox UBX-21003407][ublox-neo]; [u-blox UBX-20056846][ublox-max]; [Semtech AN1200.37][semtech-an37]; [ST AN5646][st-an5646]
- WSJT-X: [FST4 Quick-Start Guide][fst4] ([C] in the standards review)

**Patents [M-pat]**

- [US 10,404,209 B2][us10404209]; [US 10,802,156 B2][us10802156]; [US 9,476,989 B2][us9476989]; [US 10,708,875 B2][us10708875]; [US 9,197,254 B2][us9197254]

**Laboratory-style reviews and community measurements [L], [C]**

- AB4OJ/VA7OJ test reports: [IC-705][ab4oj-705]; [IC-9700][ab4oj-9700]; [IC-7100][ab4oj-7100]; [index][ab4oj-index]
- ARRL: [QST January 2020 product review and Lab Notes][qst-9700]; [QST October 2002][qst-2002]
- [PA2S][pa2s] (on file); [PA2V][pa2v] ([C/A]); ON7EQ, at [the main review's address][on7eq] and [the gap-closing review's address][on7eq-o]; [WB6CXC slides][wb6cxc]; [N1BUG][n1bug]; [rtl-sdr.com 2014][rtlsdr-2014]; [febo.com][febo] (plots not read)
- [Klofas, TS-2000][klofas-ts2000]; [Klofas, KiwiSDR][klofas-kiwi]; [QRP Labs OCXO page][qrp-ocxo]; [StuartsProjects][stuarts]; [SparkFun GNSSDO documentation][sparkfun]; [wsprd.c][wsprd]; [PA1EJO][pa1ejo]; [K6AQ, Elecraft list][k6aq]

**Anecdote, forum and trade articles [A]**

- [time-nuts "FMT" thread, KO4BB and NJ1Q][fmt-thread] ([C/A]); [pnwvhfs 2008][pnwvhfs] ([A/C]); [N6GN, 2 m WSPR group][n6gn]; [G0MJI][g0mji]; [EI7GL][ei7gl]; [OH8STN][oh8stn]
- Elecraft list: [OZ7BQ][oz7bq]; [KE6BB][ke6bb]
- [NZ0I][nz0i]; [time-nuts, TCXO steps][tn-steps]; [Hermes-Lite group][hl2]; [amsat-bb][amsat-bb]; [W8TN][w8tn]; [DK7AC][dk7ac]; [wsjt-devel][wsjt-devel]
- AMSAT-DL forum: [TCXOs as LNB references][amsat-dl-tcxo]; [RTL-SDR drift][amsat-dl-rtl]; [transponder stability][amsat-dl-transponder]
- [EDN 2013][edn] ([A/M])

**Project documents**

- [review-tcxo-amateur-transceivers][tcxo]; [review-radio-frequency-time-traces][traces]; [review-recent-literature-thermal-dynamics-and-device-drift][recent]; [review-standards-and-system-drift-requirements][std]; [review-quartz-thermal-physics][quartz]
- [Thermal-slew model README][model] (theoretical), [results][model-results] and [case table][model-csv]; [WSPR drift census][census]
- Saved arithmetic: [transceiver rate conversions][calc-rig]; [IC-705 figure digitisation][calc-705]; [radio-trace conversions][calc-traces]
- Sibling notes: [Environments and temperature rates][env-note]; [Allowances against the evidence][allow-note]

[tcxo]: reviews/review-tcxo-amateur-transceivers.md
[traces]: reviews/review-radio-frequency-time-traces.md
[recent]: reviews/review-recent-literature-thermal-dynamics-and-device-drift.md
[std]: reviews/review-standards-and-system-drift-requirements.md
[quartz]: reviews/review-quartz-thermal-physics.md
[model]: ../../../_appraisal/oscillator/Fable-5.2/thermal-slew/README.md
[model-results]: ../../../_appraisal/oscillator/Fable-5.2/thermal-slew/results/thermal_slew.md
[model-cases]: ../../../_appraisal/oscillator/Fable-5.2/thermal-slew/results/thermal_slew_cases.csv
[model-csv]: ../../../_appraisal/oscillator/Fable-5.2/thermal-slew/results/thermal_slew_cases.csv
[census]: ../../../_appraisal/oscillator/Fable-5.2/wspr-drift/README.md
[calc-rig]: ../../../_appraisal/oscillator/Fable-5.2/literature-checks/tcxo_rig_rate_conversions.out.txt
[calc-705]: ../../../_appraisal/oscillator/Fable-5.2/literature-checks/ic705_ab4oj_fig53_digitize.out.txt
[calc-traces]: ../../../_appraisal/oscillator/Fable-5.2/literature-checks/radio_frequency_time_trace_conversions.out.txt
[env-note]: 20-environments-and-temperature-rates.md
[allow-note]: 50-allowances-against-the-evidence.md
[ab4oj-705]: https://www.qsl.net/ab4oj/icom/ic705/705notes.pdf
[ab4oj-9700]: https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf
[ab4oj-7100]: https://www.qsl.net/ab4oj/icom/ic7100/7100notes.pdf
[ab4oj-index]: https://www.qsl.net/ab4oj/test/reports.html
[icom-v120]: https://www.qsl.net/ab4oj/icom/ic9700/IC-9700_ENG_info_V120_0.pdf
[qst-9700]: https://www.arrl.org/files/file/ProductReviewsForDeb/2020/0120.pdf
[qst-2002]: https://fmt.arrl.org/FMTOct2002QST.pdf
[icom-7300]: https://www.icomamerica.com/lineup/products/IC-7300/
[icom-9700]: https://www.icomamerica.com/lineup/products/IC-9700/
[icom-9700-sm]: https://www.manualslib.com/manual/1580864/Icom-Ic-9700.html?page=4
[icom-7100]: https://www.icomamerica.com/lineup/products/IC-7100USA/
[icom-705]: https://www.icomamerica.com/lineup/products/IC-705/
[icom-7610]: https://www.icomamerica.com/lineup/products/IC-7610/
[ic706]: https://www.manualslib.com/manual/75716/Icom-I706mktmg.html?page=69
[ic7400]: https://www.manualslib.com/manual/605931/Icom-Ic-7400.html?page=112
[ic9100]: https://www.manualslib.com/manual/794555/Icom-Ic-9100.html?page=4
[rigpix-ic7100]: https://www.rigpix.com/icom/ic7100.htm
[rigpix-ft817]: https://www.rigpix.com/yaesu/ft817.htm
[rigpix-ft857d]: https://www.rigpix.com/yaesu/ft857d.htm
[rigpix-ft991a]: https://www.rigpix.com/yaesu/ft991a.htm
[rigpix-ftdx10]: https://www.rigpix.com/yaesu/ftdx10.htm
[rigpix-ft818]: https://www.rigpix.com/yaesu/ft818.htm
[rigpix-ft891]: https://www.rigpix.com/yaesu/ft891.htm
[rigpix-ts590sg]: https://www.rigpix.com/kenwood/ts590sg.htm
[rigpix-kx2]: https://www.rigpix.com/elecraft/kx2.htm
[ei7gl]: https://ei7gl.blogspot.com/search/label/G3SJX
[oh8stn]: https://oh8stn.org/blog/2020/10/29/icom-ic-705-frequency-drift/
[klofas-ts2000]: https://klofas.com/blog/2021/TS-2000-calibration/
[klofas-kiwi]: https://klofas.com/blog/2022/adding-bodnar-gpsdo-to-kiwisdr/
[kx3-proc]: https://ftp.elecraft.com/KX3/Mod%20Notes%20Alerts/KX3%20Custom%20VFO%20TC%20rev%20A9.pdf
[qdx]: https://qrp-labs.com/qdx.html
[kt2520]: https://mouser.com/datasheet/2/40/KYOCERA_kt2520_e-3181468.pdf
[pa2v]: https://www.ok2kkw.com/pa2v/ic9700_drift_solution.htm
[amsat-bb]: https://mail.amsat.org/archives/pipermail/amsat-bb/2020-February/076291.html
[w8tn]: https://w8tn.blogspot.com/2025/09/adding-leo-bodnar-gpsdo-to-ic-9700.html
[pa2s]: https://dx.nl/?p=1200
[g0mji]: https://www.qsl.net/g0mji/IC-7300%20A%20Wsprers%20View.html
[pnwvhfs]: https://groups.google.com/g/pnwvhfs/c/rvPW1-Hgn48
[n6gn]: https://groups.google.com/g/2-meter-wspr/c/-hDK071K1iM
[on7eq]: https://www.qsl.net/on7eq/projects/ic746pro_ic7400_master_oscillator_sync.htm
[on7eq-o]: https://www.qsl.net/o/on7eq/projects/ic746pro_ic7400_master_oscillator_sync.htm
[fmt-thread]: https://www.mail-archive.com/time-nuts@febo.com/msg04405.html
[febo]: https://febo.com/pages/hf_phase_noise/freq.html
[griffiths]: https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf
[rtlsdr-2014]: https://www.rtl-sdr.com/?p=4384
[hl2]: https://groups.google.com/g/hermes-lite/c/vD_hmoyAa9A
[collins-grsl]: https://www.nist.gov/document/citizenscienceieeegeoscience2021pdf
[oz7bq]: https://www.mail-archive.com/elecraft@mailman.qth.net/msg221834.html
[ke6bb]: https://go.mail-archive.com/elecraft@mailman.qth.net/msg166435.html
[rst2520a]: https://www.rakon.com/hubfs/Files/Product%20datasheets/TCXO/TCXO%20RST2520A.pdf
[it3205ce]: https://www.rfmw.com/datasheets/rakon/IT3205CE%2026.000%20MHz%20%28T6237%29.pdf
[rpt7050d]: https://www.rakon.com/hubfs/Files/Product%20datasheets/TCXO/TCXO%20RPT7050D.pdf
[rakon-pert]: https://escies.org/download/webDocumentFile?id=62207
[jauch]: https://www.jauch.com/downloadfile/671f8a8c6a4d4ebb067c0457b72173a2a/jt21gle_250205.pdf
[txc]: https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/5039/7N19471003.pdf
[cts579]: https://www.ctscorp.com/wp-content/uploads/579.pdf
[tx552]: https://www.rfmw.com/datasheets/microchip/TX-552.pdf
[sit5186]: https://www.sitime.com/datasheet/SiT5186
[sit5155]: https://www.sitime.com/products/ultrastable-mhz-super-tcxos/super-tcxos/sit5155
[sit5357]: https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/7159/SiT5357-datasheet.pdf
[sit5356]: https://www.sitime.com/datasheet/SiT5356
[sitime-top8]: https://www.sitime.com/company/newsroom/blog/top-8-influencers-stability-precision-timing
[an10063]: https://www.sitime.com/support/resource-library/application-notes/an10063-tcxo-and-ocxo-stability-degradation
[tn10028]: https://www.sitime.com/sites/default/files/gated/Synch-System-Benefits-MEMS-Super-TCXO-under-Environmental-Stress.pdf
[sitime-tech2018]: https://www.sitime.com/sites/default/files/gated/TechPaper-DualMEMS-Temp-Sensing-2018.pdf
[holbrook]: https://www.microwavejournal.com/articles/28101-mems-oscillators-enable-resilient-outdoor-small-cells
[roshan]: https://www.sitime.com/sites/default/files/gated/DualMEMS-Resonator-TDC.pdf
[wojciechowski]: https://www.osti.gov/servlets/purl/1236202
[edn]: https://www.edn.com/gnss-receiver-frequency-reference-for-successful-satellite-navigation/
[ublox-max]: https://content.u-blox.com/sites/default/files/MAX-TCXO-to-Crystal-MigrationGuide_AppNote_UBX-20056846.pdf
[ublox-neo]: https://content.u-blox.com/sites/default/files/NEO-TCXO-to-Crystal-MigrationGuide_AppNote_UBX-21003407.pdf
[sparkfun]: https://docs.sparkfun.com/SparkFun_GNSSDO/oscillator/
[lehtola]: https://pmc.ncbi.nlm.nih.gov/articles/PMC6651479/
[vig]: https://www.mikrocontroller.net/attachment/346608/vig_2008.pdf
[vig-dyn]: https://pe2bz.philpem.me.uk/Detect-Sense/-%20Sound-Vibration/Info-903-Piezo-Quartz/Intro-01/vigdyntc.htm
[hp200-2]: https://www.hpmemoryproject.org/an/pdf/an_200-2.pdf
[nz0i]: https://groups.google.com/g/receiver-development-platform/c/igZDPQjMGv8
[tn-steps]: https://www.mail-archive.com/time-nuts@lists.febo.com/msg11638.html
[wang-wu]: https://www.mdpi.com/1424-8220/20/23/6812
[bui]: https://doi.org/10.3390/s22093135
[haapala]: https://doi.org/10.1109/TCSI.2020.2973908
[elsts]: https://e-archivo.uc3m.es/bitstream/10016/27087/1/temperature_IEEETII_2018_ps.pdf
[stuarts]: https://stuartsprojects.github.io/2019/10/08/sx1262-improved-LoRa-device.html
[us10404209]: https://patents.google.com/patent/US10404209B2/en
[us10802156]: https://patents.google.com/patent/US10802156B2/en
[us9476989]: https://patents.google.com/patent/US9476989B2/en
[us10708875]: https://patents.google.com/patent/US10708875B2/en
[tr45820]: https://www.3gpp.org/ftp/Specs/archive/45_series/45.820/45820-d10.zip
[mccormick-feb]: https://www.ieee802.org/1/files/public/docs2021/60802-McCormick-Osc-Stability-0221-v01.pdf
[mccormick-mar]: https://grouper.ieee.org/groups/802/1/files/public/docs2021/60802-McCormick-Osc-Stability-0321-v02.pdf
[cfr]: https://www.law.cornell.edu/cfr/text/47/2.1055
[semtech-an37]: https://cdn.sparkfun.com/assets/f/f/b/4/2/SX1262_AN-Recommendations_for_Best_Performance.pdf
[hofmann]: https://arxiv.org/abs/2101.06016
[st-an5646]: https://www.st.com/resource/en/application_note/an5646-how-to-select-a-32-mhz-hse-oscillator-for-stm32wl5xex-mcus-stmicroelectronics.pdf
[wsprd]: https://sourceforge.net/p/wsjt/wsjtx/ci/master/tree/lib/wsprd/wsprd.c?format=raw
[fst4]: https://wsjt.sourceforge.io/FST4_Quick_Start.pdf
[wsjt-devel]: https://sourceforge.net/p/wsjt/mailman/wsjt-devel/thread/007701d3cdbe$e07b1780$a1714680$@alloza.eu/
[wb6cxc]: http://wb6cxc.com/wp-content/uploads/2023/03/Freq-Stability.pdf
[qrp-ocxo]: https://qrp-labs.com/ultimate3/u3info/ocxo-zl2ik.html
[n1bug]: http://www.n1bug.com/10ghz/
[dk7ac]: https://www.dk7ac.de/QO-100/Baubeschreibung%20QO-100.pdf
[amsat-dl-tcxo]: https://forum.amsat-dl.org/index.php?thread/60-captures-of-pll-lnb-drifts-over-time-with-without-mods/&pageNo=3
[amsat-dl-rtl]: https://forum.amsat-dl.org/index.php?thread/3251-rx-frequency-drift-with-gpsdo-rtl-sdr-vs-ocxo-rtl-sdr/
[amsat-dl-transponder]: https://forum.amsat-dl.org/index.php?thread/3061-frequency-stability-of-the-qo-100-nb-transponder/
[pa1ejo]: https://pa1ejo.wordpress.com/2026/01/10/qo100-ft4-ft8-frequency-stability/
[qrp-an001]: https://www.qrp-labs.com/images/appnotes/AN001_A4.pdf
[neubig]: https://www.qsl.net/dk1ag/reflow_e.pdf
[k6aq]: https://www.mail-archive.com/elecraft@mailman.qth.net/msg236920.html
[us9197254]: https://patents.google.com/patent/US9197254B2/en
[itu-g8273]: https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8273-201803-S!!PDF-E&type=items
