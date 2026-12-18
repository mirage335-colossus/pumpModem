# Satellites and transponders: what exists, and what each oscillator and beacon does

17 December 2026 · synthesis of evidence reviews and theoretical calculations, with no new web research · research only: no modem code changed

A linear transponder is a satellite repeater that moves a slice of spectrum from an uplink band to a downlink band without demodulating it; an inverting one also reverses the spectrum. **Six satellites were reported in use through one in the four days 14–17 December 2026. Only two, RS-44 and the geostationary QO-100, are on all the time with a working beacon.** Twenty objects that carried one re-entered between March 2023 and November 2026, and nothing planned has a launch date. Beyond operators' calibration files, the translation oscillator, which sets the frequency shift, is characterised on three satellites only: 144 Hz high on QO-100 (one station), about 4.2 kHz high on FO-29 (one pass), and up to 15 kHz with temperature on AO-73 (operator documentation). **For RS-44 the sources hold no measurement of translation error.** Only QO-100's beacon reveals that error. FO-29's licence excludes data modes, and QO-100's rules exclude automatic stations. Status rests on one four-day sample of crowd-sourced reports, and most oscillator figures on one or two passes.

## How to read the figures

- **Sources.** LT is [review-linear-transponder-satellites][lt], used in full with its [script output][lt-out]. LB, OR, DC, DK and SW are the reviews of [link budget and rules][lb], [orbit refinement][or], [compensation practice][dc], [kinematics][dk] and [software][sw]. Shared-window figures also use a theoretical [calculation][calc-sv].
- **Labels** are the reviews' own. Figures from `calc/` are `[modelled]` and theoretical. *Derived here* marks arithmetic done in this note.
- **Terms.** The *translation oscillator* is the transponder's frequency-conversion oscillator: its error moves every signal in the passband together, and no orbit model contains it. A *loop* is a station's own signal returned through the transponder. PEP is peak envelope power; EIRP is power times antenna gain; AGC is automatic gain control. CW is keyed Morse, BPSK a phase-keyed data signal, and FT4 and FT8 weak-signal data modes. A *word* is the modem's ten-bit unit, about 5 to 13 s at the reference profile.
- **Dates.** Report counts are from the AMSAT status page for 14–17 December 2026; orbits are from CelesTrak orbital elements of 16–17 December 2026.

## Six satellites carry a transponder reported in use

The sample is 261 crowd-sourced reports in four days `[operator report]` ([LT §1][lt-1]; [AMSAT status page][src-status]). Nothing older was returned, so availability over weeks is not measured. AO-7 carries two transponders, used one at a time.

| Satellite (launch) | Orbit, December 2026 | Uplink → downlink (MHz), width, sense | Output power | Reports, 14–17 Dec 2026 | When it is on |
|---|---|---|---|---|---|
| RS-44 (2019) | 1174 × 1511 km, 82.52°, 112.52 min | 145.935–145.995 → 435.670–435.610, 60 kHz, inverting | 5 W; PEP or mean, transponder or beacon, not stated | 100, all positive | Continuous; no off period recorded |
| QO-100 (2018) | Geostationary, 25.9° E | 2400.000–2400.500 → 10489.500–10490.000, 500 kHz, non-inverting | Not documented | 40, all positive | Continuous |
| JO-97 (2018) | 444 × 451 km, 97.39°, 93.54 min | 435.100–435.120 → 145.875–145.855, 20 kHz, inverting | Not stated | 32, all positive | Continuous |
| AO-7 (1974) | 1439 × 1459 km, 101.98°, 114.86 min | Mode B: 432.125–432.175 → 145.975–145.925, 50 kHz, inverting. Mode A: 145.850–145.950 → 29.400–29.500, 100 kHz, non-inverting | B: 8 W PEP by design. A: 2 W by design | 65 over both modes, 43 positive | Sunlight only |
| AO-73 (2013) | 508 × 554 km, 97.85°, 95.25 min | 435.150–435.130 → 145.950–145.970, 20 kHz, inverting | 300 mW PEP including 30 mW telemetry | 11: 4 with the transponder, 7 telemetry only | In eclipse only (AMSAT, 31 October 2026) |
| FO-29 (1996) | 800 × 1320 km, 98.51°, 106.41 min | 145.900–146.000 → 435.900–435.800, 100 kHz, inverting | 1 W in total, 100 mW of it the beacon | 13, 1 positive | No battery; seasonal and by command |

Orbits `[derived]` from CelesTrak elements; frequencies and powers `[documentation]`; counts `[operator report]` ([LT §2][lt-2]; [AMSAT summary, 31 October 2026][src-summary]).

| Satellite | Beacon: frequency, type, state | Data modes: what the sources say |
|---|---|---|
| RS-44 | 435.605 MHz, CW callsign about every 10 s; working; power unpublished | No power rule or mode segments on AMSAT's pages. FT4 was used through it in 2020 `[operator report]`. Not IARU-coordinated according to one operator (April 2020) `[operator report]` |
| QO-100 | Four ground-generated beacons in the passband: CW 10489.500, 400 bit/s BPSK 10489.750, 10490.000 and 10489.9935 MHz; working | Data-mode segments exist: up to 500 Hz wide at 2400.040–2400.080 MHz, up to 2.7 kHz at 2400.080–2400.150 MHz. Full-duplex monitoring is mandatory. No downlink above the beacons. Unmanned or automatic stations only for humanitarian disaster communication, with permission from AMSAT-DL and the national regulator |
| JO-97 | None working: 145.840 MHz BPSK silent since 1 May 2021 | Nothing found |
| AO-7 | Keyed CW telemetry, 200 mW by design: 29.502 MHz (mode A), about 145.975 MHz (mode B) | No prohibition found; the FT4 group avoided it as power-sensitive `[operator report]`. The mode B uplink is outside the 435–438 MHz satellite band; United States use relies on a 1974 waiver |
| AO-73 | 145.935 MHz, 1200 bit/s BPSK, 30 mW with the transponder and 300 mW without; working | No mode rule found; uplink at most 5 W into 7 dBi |
| FO-29 | 435.795 MHz CW telemetry, 100 mW; on only when the transmitter is | **Not permitted.** The Japanese licence lists only A1A and J3E (CW and SSB) on the downlink. AMSAT stated on 22 March 2026 that FT8, FT4, PSK31 and Olivia are not permitted, and that high-duty-cycle signals can overload or shut down the transponder |

`[documentation]` unless marked ([LT §3][lt-3]; [LB §1][lb-1], [§5][lb-5], [§8.4][lb-84]; [ANS-081][src-ans081]; [AMSAT-DL guidelines][src-dl]).

- **Permission has gaps.** No written rule on unattended operation through low-orbit amateur transponders was found, which OR calls "a gap, not a permission" ([OR §7][or-7]). Whether another satellite's licence restricts emissions as FO-29's does was not established ([LB limits][lb-limits]). National rules are in [note 50][n50], and the IC-7100's lack of full duplex in [note 60][n60].
- **QO-100 serves a different station.** North America is outside its footprint `[derived]`; the documented station is 5–10 W PEP into a 75 cm dish `[documentation]`; a beacon-level signal reaches a 0 dBi antenna at about 12 dB-Hz `[derived]` ([LT, QO-100][lt-qo100]; [LB summary][lb-sum]).
- **Sensitivity and AGC.** Only AO-7 has a documented sensitivity: about −100 dBm at the mode A input gives 1 W out, and about 50 W EIRP at 2,000 miles gives 3 W out in mode B `[documentation]`, implying gains of 130 and 146 dB `[derived]` ([LB §2.2][lb-22]). AGC range is 0–29 dB (AO-7 mode B), 0–27 dB (mode A) and 43 dB (AO-73) `[documentation]` ([LT §3][lt-3]). No AGC time constant was found for any amateur transponder ([LB §4.4][lb-44]). Power sharing is in [note 50][n50].
- **Band order and the loop.** RS-44 and FO-29 take a 145 MHz uplink, whose third harmonic falls at 435–438 MHz. For RS-44 it lies at 437.8–438.0 MHz, about 2.2 MHz above the downlink `[derived]`, so fundamental overload and transmitter noise are the likelier problems `[review inference]`. One operator's uplink blocked his own 435 MHz downlink on FO-29 in 2014 `[operator report]` ([OR §6.5][or-65]). Station remedies are in [note 60][n60].
- **Three more are in orbit and not usable** ([LT §3][lt-3]). TO-108 (599 × 617 km) cycles about 2 s on and 5 s off (AMSAT, 31 October 2026); its one report was negative. HO-113 (751 × 756 km) is listed inactive (SatNOGS 16 March 2026, JE9PEL 17 November 2026). Ten-Koh 2 (483 × 492 km, 51.66°), deployed 11 March 2026, was weak on 22 March; its status was unknown on 25 November 2026, and no opened source confirms a contact through it.

## Twenty re-entered since March 2023, and nothing planned has a launch date

- **Re-entered** `[documentation]` (CelesTrak catalogue of 17 December 2026; [LT §4][lt-4]). 2023: HO-119 (15 March), HO-107 (10 April), XW-2A (22 April), EO-88 (18 July), NuSat-2 and NuSat-1 (4 and 21 October), FO-99 (9 November), DO-64 (13 November). 2024: XW-2E and XW-2F (28 March, 1 April), AO-109 (22 April), JAISAT-1 (9 June), XW-2D and XW-2B (15 and 22 November). 2025: XW-2C (17 February), FO-118 (6 March), CAS-4A and CAS-4B (9 and 15 October). 2026: CatSat (29–30 November) and MO-122 (30 November; silent since August 2025). That is 20 objects in 45 months, about five a year; not all had a working transponder at the end.
- **Launched.** Five linear transponders reached orbit between December 2022 and December 2026: FO-118, HO-119, MO-122, CatSat and Ten-Koh 2. Four have re-entered `[documentation]` ([LT §9][lt-9]).
- **Planned without a date** `[documentation]` ([LT §5][lt-5]; [AMSAT list, 25 November 2026][src-upcoming]). CAS-7A, CAS-8A to D and REALOP: launch to be decided. CAS-11: planned for September 2025, unlaunched on 9 December 2026. Fox-Plus A: no launch named (August 2026). GOLF-TEE: bench testing (August 2026). SOARR: in development (6 December 2026). futureGEO, a geostationary successor: definition phase. AMSAT warns that some may never launch.
- **Orbital life.** JO-97 is falling 22 km a year and AO-73 9 km a year: crude time scales of 2.3–3.4 and 5.5–8.2 years, not re-entry predictions `[derived]`. Drag does not limit the others. QO-100's planned 15-year mission points to about 2033 `[review inference]` ([LT §9][lt-9], [QO-100][lt-qo100]).
- **For 2027–2028 the review estimates** 3 to 9 usable linear transponders, 4 to 6 the likeliest, with the same two carrying most of the dependable service `[review inference]`, and marks the estimate uncertain ([LT §9][lt-9]). The set in use can only shrink: launch years are 1974, 1996, 2013, 2018, 2018 and 2019, and AO-7 and FO-29 run without batteries.

Stated plainly: a service that needs a low-orbit transponder at any hour, with a beacon, depends today on RS-44 alone. RS-44 has no reported fault and no orbital limit, but it is one spacecraft, and no satellite of its kind is in orbit or dated for launch. QO-100 is the other dependable transponder, for a different station, a different region and attended operation only. Nothing in the sources would replace either within the period.

## The translation oscillator is a frequency error outside any orbit model

Each row is the whole of the evidence found.

| Satellite | What was measured or documented | Size | How fast it moves | Evidence |
|---|---|---|---|---|
| FO-29 | Beacon, and the observer's own FT8 signal through the transponder; one 40° pass, November 2017 | Beacon about 3.6 kHz high; transponded signal about 4.2 kHz high | Linear drift of 85 mHz/s (beacon) and 111 mHz/s (transponded), about 100 Hz over the pass; attributed to the oscillator in eclipse | `[measured]` one satellite, one pass, one observer ([DC §6.1][dc-61]; [Estévez 2017][src-fo29]) |
| FO-29 | Calibrations in circulated tracking files, 2018 | Uplink plus downlink 1.5 kHz high in one operator's file; 1 kHz in one example line; zero in the current JE9PEL file | — | `[derived]` one operator, one file ([SW §7][sw-7]; [gist][src-gist]); `[operator report]` one line ([LT, FO-29][lt-fo29]) |
| AO-7 mode B | The same operator's file | Sum 1.7 kHz high | — | `[derived]` one operator, one file ([SW §7][sw-7]) |
| AO-7 | Frequency modulation when the solar supply sags | Not quantified | — | `[documentation]` ([LT, AO-7][lt-ao7]) |
| AO-73 | Passband against on-board temperature; the drift is in the receiver | Up to 15 kHz high; colder is higher | Receiver board swings about 30 °C per orbit; rate at eclipse transitions not established | `[documentation]` ([LT, AO-73][lt-ao73]; [OR §5.3][or-53]; [AMSAT-UK][src-funcube]) |
| AO-73 | Telemetry beacon, two passes, 2013 | About 600 Hz down (sunlit pass) and 800 Hz up (eclipse pass); sudden steps of 1.0–1.5 kHz | About 1.2 Hz/s for 700 Hz in 600 s `[derived]` | `[measured]` one satellite, two passes; steps `[operator report]` ([OR §5.3][or-53]) |
| JO-97 | Nothing | The same receive drift is expected from the shared design | — | `[review inference]` ([LT, JO-97][lt-jo97]) |
| RS-44 | Translation error: nothing. Beacon after computer Doppler correction with the newest elements, 2020 | Wander of up to about 350 Hz (85° pass) and 200 Hz (9° pass) from its value at closest approach | Within one pass | `[measured]` one satellite, two passes, one station ([DC §6.1][dc-61]; [LB §6.1][lb-61]; [AMSAT Journal 2020][src-ft4]) |
| QO-100 | Beacons against a GPS-disciplined receiver, March 2019 | About 144 Hz high, 1.8 × 10⁻⁸ of the 8089.5 MHz oscillator `[derived]` | Drifts by more than the daily Doppler `[operator report]` | `[measured]` one station, several days ([LT, QO-100][lt-qo100]; [OR §6.6][or-66]; [Estévez 2019][src-qo100]) |
| TO-108, HO-113, Ten-Koh 2 | Nothing | — | — | ([LT §7][lt-7]) |

- **RS-44 is the important gap.** No source gives its translation error, drift or eclipse behaviour ([LT limits][lt-limits]). The 200–350 Hz is a residual on the beacon, which its authors did not analyse. A timing error would have to be about 9 s to produce 350 Hz `[derived]`, so DC judges a transponder or receiver drift as likely `[review inference]` ([DC §6.1][dc-61]). A 2021 report of calibration within 10 Hz on RS-44 was seen only as a search snippet ([LB §6.1][lb-61]).
- **The FO-29 figures are different quantities.** The 2017 value is one eclipse pass. The 2018 values are operators' calibrations, which include the operator's own radio error `[operator report]` ([SW §7][sw-7]), and the two lines may not be independent. Two ±0.5 ppm stations differ by at most 291 Hz on such a transponder `[derived]` ([DC §6.3][dc-63]).
- **AO-73 has two moving oscillators.** The 15 kHz displacement is on the receive side and exceeds the whole Doppler swing of the 145 MHz hop ([LT, route 1][lt-routes]); in December 2023 the team advised tuning the uplink by hand `[documentation]` ([AMSAT-UK 2023][src-ao73-2023]). The 600–800 Hz drift and the steps are on the beacon; OR's sources for AO-73 are an AMSAT-UK update of 26 November 2013 and AMSAT-BB posts of [2013][src-w5rkn-2013] and [2020][src-w5rkn-2020].
- **Eclipse and temperature drive every measured case.** FO-29 drifted in an eclipse pass. AO-73's beacon moved in opposite directions in sunlight and eclipse, and its transponder is on in eclipse. One 2010 article wants the uplink-to-downlink relation set to 25 Hz or better and retouched a few times a year for ageing and temperature `[operator report]` ([DK §6][dk-6]; [Biddle 2010][src-wa4sca]). One program's guide puts most satellite transmitters up to a few kilohertz from nominal `[documentation]` ([DC §2.3][dc-23]).
- **AO-7 under supply sag.** The 1974 logic drops to quarter power below 12.4 V and switches both repeaters off below 12.1 V, so with no battery a sag under load can change the repeater's state `[documentation]` `[review inference]` ([LT, AO-7][lt-ao7]). One observer heard it switch to mode A twice under strong uplinks in 2016 `[operator report]` ([LB §4.3][lb-43]).
- **QO-100's Doppler is smaller than its oscillator error.** It is about 5 parts in 10⁹ peak to peak, 52 Hz at 10.49 GHz and 12 Hz at 2.4 GHz `[measured]` `[derived]` (one station, several days; [LT, QO-100][lt-qo100]). DC notes that the figure was measured on the beacon spacing and applied to the carrier ([DC §9.1][dc-91]). A user path with 2.5 parts in 10⁹ on both hops would see about ±32 Hz, slewing at most 2.4 mHz/s `[derived]` ([DK §3][dk-3]).
- **In the modem's terms** these are carrier offsets and drifts before any calibration. The repository's receive geometries reach ±31.25 Hz (ordinary search), ±593.75 Hz (guarded coded MFSK), ±1,650 Hz (8 kHz wide-offset profile), ±3,500 Hz (wide receive IF) and ±9,500 Hz (32 kHz EME front end) `[documentation]` ([repository context][ctx]). QO-100's 144 Hz fits the second, FO-29's 4.2 kHz only the last, and AO-73's 15 kHz none.

## Beacons as a Doppler reference

A beacon on the downlink band measures downlink Doppler only. It says nothing about the uplink hop, and nothing about the translation oscillator unless the two share a reference `[review inference]` ([LT §6][lt-6]).

| Satellite | On continuously? | Signal; offset from the passband | Does it reveal the translation error? |
|---|---|---|---|
| QO-100 | Yes | CW, 400 bit/s BPSK and others from a GPS-locked ground uplink; inside the passband | Yes in effect: the beacons pass through the transponder, and the 144 Hz was read from them |
| RS-44 | Yes, while keyed | CW callsign about every 10 s; 5 kHz below the lower edge; called fairly weak by one observer in July 2020 `[operator report]` | Not documented |
| AO-73 | Yes | 1200 bit/s BPSK, 30 or 300 mW; 15 kHz below the lower edge | No: the documented drift is in the receiver, and the beacon comes from the transmit chain |
| FO-29 | Only when the transmitter is on | CW telemetry; 5 kHz below the lower edge | Not documented; one measurement, below |
| AO-7 | In sunlight | Keyed CW telemetry; upper edge (mode B), 2 kHz above the edge (mode A) | Not documented; the mode B repeater has at least three oscillators |
| TO-108 | Not stated | Two bare carriers since 2020; 5 and 25 kHz below | Not documented |
| Ten-Koh 2 | Very weak in March 2026 | CW and data; 15 kHz below | Not documented |
| JO-97, HO-113 | No beacon | — | — |

`[documentation]`; last column `[review inference]` except QO-100 ([LT §6][lt-6]; [LB §1][lb-1]).

No source says that any low-orbit beacon shares a reference with its transponder ([LT limits][lt-limits]; [OR limits][or-limits]). One measurement bears on it: on the FO-29 pass the transponded signal and the beacon drifted in the ratio 1.306, against 1.335 expected if one oscillator drove both `[measured]` (one pass; [DC §9.2][dc-92]). That is 2 % apart (*derived here*), suggestive and not a demonstration; the static offsets from that pass, about 4.2 and 3.6 kHz, are in the ratio 1.17 (*derived here*). Carrier estimation from keyed and modulated beacons is in [note 65][n65], and the beacon route in [note 70][n70].

## Schedules and behaviours that break a paging-like service

- **AO-7** works only in sunlight, having run from its panels alone since 21 June 2002. It eclipses on every orbit during the northern summer and autumn `[documentation]` (second-hand, from a 2015 report). Its mode timer is no longer commanded. In the December 2026 reports the changes fell at irregular hours: B until about 20:00 UTC on 14 December, A from about 23:30 to 20:35 on the 15th, B from 21:53 to about 08:00 on the 16th, A from 13:45 to 08:26 on the 17th, B at 14:36 `[operator report]` (65 reports, four days; [LT, AO-7][lt-ao7]). The two modes use different bands.
- **FO-29** runs only while illuminated. In 2026 it was in full sunlight from about 9 March to 21 April and from about 20 May to mid-November, with commanded passes between; reports turned negative from 17–18 November, and the next season was expected from about 19 December 2026. A commanded activation is abandoned if the transponder is not on after about two minutes `[documentation]` ([LT, FO-29][lt-fo29]; [JARL][src-jarl]).
- **AO-73** was off from about June 2022 until 13 December 2023 and is now listed as on in eclipse only `[documentation]` ([LT, AO-73][lt-ao73]).
- **TO-108**'s 2 s on-period is shorter than one word `[review inference]` ([LT, TO-108][lt-to108]).
- **Ten-Koh 2** aims at continuous operation, starting at two days a week; its data downlink sits in the middle of the transponder passband, so the two presumably share time `[documentation]` `[review inference]` ([LT, Ten-Koh 2][lt-tk2]).
- **RS-44** has no recorded off period, which the review calls an absence of evidence only. It never separated from its upper stage, and signals fade briefly and deeply as the body rotates `[documentation]` (AMSAT, April 2025; [LT, RS-44][lt-rs44]). Fading and spin are in [note 40][n40].

## Pass statistics and shared footprints

Two calculations exist. The [review script][lt-out] (Tables 3, 4 and 4b) uses each satellite's elements of 16–17 December 2026, stations at 45° N, and pairs east–west on one latitude or north–south about 45° N. The [theoretical calculation][calc-sv] uses round-number orbit classes and a base at 40° N 10° E with the second station displaced east or north, and adds the waits between windows. Both simulate 30 days with no drag. Figures below use a 10° elevation mask (the calculation's 10° block); review figures are `[derived]` ([LT §8][lt-8]) and calculation figures `[modelled]`.

| Satellite | One station at 45° N: passes a day; median; longest (min) | Two stations 2000 km east–west: windows a day; median; longest (min) | Farthest east–west pair with any window | Calculation, same orbit class, 2000 km east: windows a day; median (min); longest wait (h) |
|---|---|---|---|---|
| AO-7 | 6.0; 14.3; 16.8 | 4.3; 11.8; 14.2 | 5000 km (1.5 a day) | 3.67; 12.0; 13.67 |
| RS-44 | 5.3; 13.2; 17.2 | 3.4; 11.3; 15.2 | 5000 km (0.6 a day) | 3.23; 12.5; 12.39 |
| FO-29 | 5.6; 12.3; 15.7 | 3.7; 9.8; 13.5 | 5000 km (0.6 a day) | 3.10; 9.2; 12.73 |
| AO-73 | 3.7; 6.7; 8.0 | 1.6; 4.8; 5.5 | 3000 km (0.5 a day) | 500 km example: 1.23; 4.0; 59.38 |
| JO-97 | 3.2; 5.8; 6.8 | 1.1; 3.5; 4.0 | 2000 km | As above; JO-97 flies lower than the example |

- **Reconciling the two.** For RS-44 at 2000 km the review gives 3.4 windows of median 11.3 min and the calculation 3.23 of 12.5 min. The calculation's station is 5° further south, and the review finds about a quarter fewer polar-orbit passes at 30° N than at 45° N. North–south pairs differ more: at 3000 km on RS-44 the review has 4.0 windows of median 5.7 min and the calculation 5.03 of 6.8 min. The review's pair straddles 45° N; the calculation's second station lies about 27° north of its base (*derived here*: 3000 km ÷ 111 km per degree).
- **Waits, from the calculation only.** At one site the RS-44-like example has a median wait of 1.69 h and a longest of 10.51 h; at 2000 km the median is 9.65 h. For the 500 km example at 2000 km the median is 12.99 h and the longest 59.38 h. Longest waits of 10–13 hours recur because one satellite's passes come in one or two groups a day ([calc README][calc-readme]).
- **QO-100** is shared continuously by stations inside its footprint, within 71.4° of arc of the sub-satellite point for 10° elevation `[derived]` ([LT, QO-100][lt-qo100]).
- **Neither calculation includes schedules.** AO-7's sunlight-only and AO-73's eclipse-only operation remove part of every figure above, by an amount the sources do not compute. Doppler extremes for each satellite are in [note 10][n10].

## Where sources disagree

1. **Status flags against reports.** JE9PEL's main list (9 December 2026) flags QO-100 and JO-97 inactive; they had 40 and 32 positive reports on 14–17 December, which the review says makes the flags untenable `[review inference]` ([LT §1][lt-1]; [JE9PEL list][src-je9pel]).
2. **Catalogue numbers.** TO-108 is 44881 in AMSAT, JE9PEL and SatNOGS, but CelesTrak names 44879 as CAS-6; the two objects are at 599 × 617 and 571 × 587 km. IO-117 is 53106 in JE9PEL and 53109 in CelesTrak.
3. **Inverting or not.** Ten-Koh 2 is inverting according to AMSAT, and non-inverting in SatNOGS and by JE9PEL's convention. JE9PEL's tracking file marks AO-7 mode A as inverting, which is wrong ([LT §7][lt-7]); another circulated file had the wrong sense for RS-44 `[operator report]` ([SW §6][sw-6]).
4. **AO-7.** Mode B beacon: 145.970 (JE9PEL), 145.975 (1974 guide) or 145.9775 MHz (AMSAT page, SatNOGS); AMSAT's summary lists 29.502 MHz for both modes. Mode B passband: 50 kHz listed, 40 kHz in the 1974 guide. Uplink for 3 W out: 50 W EIRP on the web page, apparently 80 W in the scanned guide.
5. **JO-97 telemetry** is active in SatNOGS (a 2020 record) and stopped on 1 May 2021 according to the FUNcube team.
6. **QO-100.** The passband is 500 kHz in LT and 2400.005–2400.490 → 10489.500–10489.990 MHz in DK; older lists keep the original 250 kHz plan. The power monitor is on the ground in LT and LB and "on-board" in OR. The 144 Hz figure is `[measured]` in LT, DC and DK and `[operator report]` in OR.
7. **Between reviews.** DK reports no measured oscillator offset for any low-orbit transponder; DC found the FO-29 pass and OR the AO-73 passes. LB and OR took status from AMSAT's list of 21 February 2026, which still shows MO-122; LT has it re-entered on 30 November 2026. LB treats FO-29's 100 mW beacon power as second-hand; LT labels it `[documentation]` from JARL. AO-73's amplifier output is 400 mW in the handbook and 300 mW PEP on the operator's page.

## What this note does not establish

- **RS-44:** translation error, drift, eclipse behaviour, whether the beacon shares the transponder's reference, beacon power, AGC, receiver sensitivity, rotation period, antenna types, off periods, and the cause of the 200–350 Hz wander.
- **Any shared reference** between a low-orbit beacon and its transponder. The FO-29 ratio is one pass.
- **Size of AO-7's frequency modulation**, and its present spin and eclipse calendar. **FUNcube drift for JO-97**, and the rate through an eclipse transition on either FUNcube satellite. **QO-100's oscillator after 2019**, and its transponder power.
- **Status beyond four days**, and anything operators did not report.
- **Permission:** written guidance on unattended or automatic stations and on probe signals for low-orbit transponders; other satellites' licence terms; national rules ([note 50][n50]). This note reports what the reviews read and is not legal advice.
- **How much shared-window time survives** eclipse and sunlight schedules.
- **A published table of per-satellite calibration offsets.** The one current file examined has none.
- **Launch dates** for every planned transponder, and whether Ten-Koh 2's has ever been used.
- **Not searched or not opened by the reviews**, because the shared search allowance ran out: 2026 news on RS-44, HO-113, TO-108, JO-97, GreenCube and the HADES repeaters; AMSAT Journal and symposium papers; mailing-list archives; proposals for higher orbits other than futureGEO and GOLF; the IARU coordination database (access refused); the AO-7 mode log; the RS-44 operator's pages; the FUNcube telemetry warehouse. Absence from this note is not evidence of absence.
- **This note opened no primary source.** Pages reached the reviewers as machine summaries, and the JARL FO-29 page was partly garbled in retrieval.

## Open questions

1. What is RS-44's translation error, and how does it move through a pass, an eclipse and a season?
2. Does RS-44's beacon track its translation oscillator? Is the FO-29 ratio repeatable?
3. Was the 200–350 Hz wander on RS-44's beacon the satellite, the prediction or the station?
4. How fast does a FUNcube passband move at eclipse entry, when its transponder switches on, and does JO-97 behave as AO-73 does?
5. Can AO-7's mode changes and drop-outs be predicted from sunlight and load?
6. Has QO-100's 144 Hz offset changed since 2019?
7. Do the operators of RS-44, AO-7, AO-73 and JO-97 accept slow data modes at low power, and stations that answer unattended?
8. Will Ten-Koh 2, CAS-11 or Fox-Plus A provide a second continuous low-orbit transponder before 2028?

[lt]: reviews/review-linear-transponder-satellites.md
[lt-out]: reviews/scripts/review-linear-transponder-satellites-orbits.out.txt
[lt-1]: reviews/review-linear-transponder-satellites.md#1-how-status-was-established-and-where-sources-disagree
[lt-2]: reviews/review-linear-transponder-satellites.md#2-inventory-linear-transponders-in-orbit-and-not-known-to-be-dead
[lt-3]: reviews/review-linear-transponder-satellites.md#3-notes-on-each-satellite
[lt-ao7]: reviews/review-linear-transponder-satellites.md#ao-7
[lt-fo29]: reviews/review-linear-transponder-satellites.md#fo-29
[lt-rs44]: reviews/review-linear-transponder-satellites.md#rs-44
[lt-qo100]: reviews/review-linear-transponder-satellites.md#qo-100
[lt-ao73]: reviews/review-linear-transponder-satellites.md#ao-73
[lt-jo97]: reviews/review-linear-transponder-satellites.md#jo-97
[lt-to108]: reviews/review-linear-transponder-satellites.md#to-108
[lt-tk2]: reviews/review-linear-transponder-satellites.md#ten-koh-2
[lt-4]: reviews/review-linear-transponder-satellites.md#4-recently-lost-to-show-attrition
[lt-5]: reviews/review-linear-transponder-satellites.md#5-planned-for-20272028
[lt-6]: reviews/review-linear-transponder-satellites.md#6-beacons-as-a-continuous-doppler-reference
[lt-7]: reviews/review-linear-transponder-satellites.md#7-what-is-documented-about-translation-error
[lt-8]: reviews/review-linear-transponder-satellites.md#8-pass-statistics
[lt-9]: reviews/review-linear-transponder-satellites.md#9-orbital-life-attrition-and-the-20272028-outlook
[lt-routes]: reviews/review-linear-transponder-satellites.md#implications-for-the-four-compensation-routes
[lt-limits]: reviews/review-linear-transponder-satellites.md#what-this-review-could-not-establish
[lb]: reviews/review-link-budget-and-operating-rules.md
[lb-sum]: reviews/review-link-budget-and-operating-rules.md#summary-of-the-most-important-findings
[lb-1]: reviews/review-link-budget-and-operating-rules.md#1-the-satellites-and-their-status-sources
[lb-22]: reviews/review-link-budget-and-operating-rules.md#22-satellite-power-sensitivity-gain-and-agc-threshold
[lb-43]: reviews/review-link-budget-and-operating-rules.md#43-operator-accounts-for-leo-and-phase-3-transponders
[lb-44]: reviews/review-link-budget-and-operating-rules.md#44-syllabic-pumping-and-intermodulation
[lb-5]: reviews/review-link-budget-and-operating-rules.md#5-operating-guidelines
[lb-61]: reviews/review-link-budget-and-operating-rules.md#61-ft4-and-ft8-on-leo-transponders
[lb-84]: reviews/review-link-budget-and-operating-rules.md#84-other-administrations
[lb-limits]: reviews/review-link-budget-and-operating-rules.md#what-this-review-could-not-establish
[or]: reviews/review-orbit-refinement-from-measurements.md
[or-53]: reviews/review-orbit-refinement-from-measurements.md#53-separating-oscillator-behaviour-from-orbital-doppler
[or-65]: reviews/review-orbit-refinement-from-measurements.md#65-full-duplex-delay-and-desensitisation
[or-66]: reviews/review-orbit-refinement-from-measurements.md#66-what-is-specific-to-a-geostationary-satellite
[or-7]: reviews/review-orbit-refinement-from-measurements.md#7-low-impact-probing-and-etiquette
[or-limits]: reviews/review-orbit-refinement-from-measurements.md#what-this-review-could-not-establish
[dc]: reviews/review-doppler-compensation-practice.md
[dc-23]: reviews/review-doppler-compensation-practice.md#23-skyroof
[dc-61]: reviews/review-doppler-compensation-practice.md#61-measurements-found
[dc-63]: reviews/review-doppler-compensation-practice.md#63-moderate-severe-and-worst-case
[dc-91]: reviews/review-doppler-compensation-practice.md#91-qo-100-beacon-lock
[dc-92]: reviews/review-doppler-compensation-practice.md#92-the-transponders-own-beacon-on-leo-satellites
[dk]: reviews/review-doppler-kinematics.md
[dk-3]: reviews/review-doppler-kinematics.md#3-magnitudes-one-hop-circular-orbit
[dk-6]: reviews/review-doppler-kinematics.md#6-bent-pipe-linear-transponders
[sw]: reviews/review-software-and-data-sources.md
[sw-6]: reviews/review-software-and-data-sources.md#6-transponder-metadata
[sw-7]: reviews/review-software-and-data-sources.md#7-what-corrections-to-paste-could-be-from-existing-practice
[ctx]: reviews/review-matrix-modem-repository-context.md#summary
[calc-sv]: calc/shared_visibility.out.txt
[calc-readme]: calc/README.md
[n10]: 10-doppler-over-a-pass.md
[n40]: 40-propagation-fading-and-noise.md
[n50]: 50-link-budget-coexistence-and-rules.md
[n60]: 60-station-radio-clock-and-control.md
[n65]: 65-receiving-under-residual-doppler.md
[n70]: 70-compensation-routes-against-the-evidence.md
[src-status]: https://status.amsat.org/
[src-summary]: https://www.amsat.org/linear-satellite-frequency-summary/
[src-upcoming]: https://www.amsat.org/?p=63646
[src-je9pel]: https://www.ne.jp/asahi/hamradio/je9pel/satslist.htm
[src-ans081]: https://www.amsat.org/ans-081-amsat-news-service-bulletins/
[src-dl]: https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/
[src-jarl]: https://www.jarl.org/Japanese/3_Fuji/fuji3-202210.htm
[src-fo29]: https://destevez.net/2017/11/first-ft8-test-through-fo-29/
[src-qo100]: https://destevez.net/2019/03/measuring-qo-100-beacons-frequency/
[src-ft4]: https://edge.flexradio.com/www/uploads/20200818232601/The-AMSAT-Journal-May-June-2020-FT4.pdf
[src-funcube]: https://amsat-uk.org/funcube/funcube-cubesat/
[src-ao73-2023]: https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/
[src-w5rkn-2013]: https://mail.amsat.org/archives/pipermail/amsat-bb/2013-November/047404.html
[src-w5rkn-2020]: https://mail.amsat.org/archives/pipermail/amsat-bb/2020-July/079045.html
[src-gist]: https://gist.github.com/magicbug/a0eaa67b8afa188d400bc482f7fe90f4
[src-wa4sca]: https://www.amsat.org/wordpress/wp-content/uploads/2015/02/FDT-WA4SCA.pdf
