# Review: Amateur satellites with linear (SSB/CW) transponders: inventory as of December 2026

17 December 2026 · Scope: every amateur satellite with a linear transponder
that is operational, intermittent, lost since about 2022, or planned for
2027–2028, with the transponder, beacon, orbit and anomaly data that bear on
Doppler compensation and narrowband weak-signal use. · Method: 8 web searches
(the shared search budget for this session then ran out, so the rest was done
by opening known primary pages directly); about 60 pages and data endpoints
opened; three PDF documents read (the 1974 AO-7 operations guide page by page
as scanned images, the FUNcube handbook and the XW-3 user manual as text);
orbital data taken from the CelesTrak catalogue and element sets on
17 December 2026; live status taken from the AMSAT status-page data interface
for 14–17 December 2026 and from the SatNOGS database. Pages opened through
the fetch tool arrive as a machine summary, so numbers were cross-checked
between sources where two existed. One script reproduces every derived number:
`scripts/review-linear-transponder-satellites-orbits.py`, output in
`scripts/review-linear-transponder-satellites-orbits.out.txt`.

Evidence labels follow the shared brief. In tables, the label is given per
column or per row in the line under the table.

## Summary of the most important findings

1. **Six satellites were reported in use through a linear transponder in the
   four days 14–17 December 2026**: RS-44 (100 reports, all positive), QO-100
   narrowband (40, all positive), JO-97 (32, all positive), AO-7 (65 reports
   over two modes, 43 positive), AO-73 (11 reports, 4 with the transponder, 7
   telemetry only) and FO-29 (13 reports, 1 positive). `[operator report]`
   (AMSAT status page, crowd-sourced, 261 reports in total, one 4-day window)
2. **Only two are on all the time with a working beacon: RS-44 and QO-100.**
   JO-97 is on all the time but its beacon died on 1 May 2021. AO-7 works only
   in sunlight and changes mode about once a day. FO-29 has no battery and is
   seasonal. AO-73 has a degraded battery and its transponder is listed as on
   in eclipse only. `[documentation]` `[review inference]`
3. **The 500 km fleet is gone.** Twenty catalogued objects that carried a
   linear transponder re-entered between March 2023 and November 2026: all six
   XW-2, both CAS-4, FO-118, HO-119, EO-88, AO-109, FO-99, HO-107, JAISAT-1,
   DO-64, the two NuSat, and on 29–30 November 2026 CatSat and MO-122.
   `[documentation]` (CelesTrak catalogue, downloaded 17 Dec 2026)
4. **Replacement has not kept up.** Five linear transponders reached orbit
   between December 2022 and December 2026 (FO-118, HO-119, MO-122, CatSat,
   Ten-Koh 2). Four have already re-entered. The fifth, Ten-Koh 2, was deployed
   on 11 March 2026 and no opened source confirms a contact through its
   transponder. `[documentation]` `[review inference]`
5. **Nothing planned has a launch date.** CAS-7A, CAS-8A to D and CAS-11 are
   all listed as launch to be decided (AMSAT, 25 Nov 2026); Fox-Plus A was
   described as on track for completion in 2026 with no launch named; GOLF-TEE
   is in bench testing; the geostationary successor study (futureGEO) is at the
   stage of collecting expressions of interest. `[documentation]`
6. **The translation frequency is documented as unstable on two families and
   undocumented on the rest.** The FUNcube passband moves by up to 15 kHz with
   on-board temperature. AO-7 frequency-modulates when its solar supply sags.
   For RS-44, FO-29, TO-108, HO-113 and Ten-Koh 2 no source opened gives a
   measured translation error or drift. For QO-100 one station measured the
   transponder oscillator 144 Hz high in 2019. `[documentation]` `[measured]`
7. **QO-100 is the only satellite whose beacon passes through the transponder
   itself**, from a GPS-locked ground uplink. Every LEO beacon is a separate
   on-board transmitter whose relation to the transponder's oscillators is not
   documented. `[documentation]` `[review inference]`
8. **FO-29 may not be used for this modem.** Its Japanese licence covers CW
   and SSB only; AMSAT reported in March 2026 that data modes are not
   permitted. `[documentation]`
9. **Shared-footprint time is short on the low satellites and comfortable on
   the high ones.** Two stations 2,000 km apart at 45° N, both needing 10°
   elevation, get about 3.4 windows a day of median 11 minutes on RS-44 and
   about 1.1 windows a day of median 3.5 minutes on JO-97. `[derived]`

## Findings

### 1. How status was established, and where sources disagree

Five dated sources were combined:

- **AMSAT status page data**, queried 17 December 2026. The interface returned
  only the last four days whatever period was asked for, so the snapshot covers
  14–17 December 2026. `[operator report]`
- **AMSAT frequency pages**: the linear-satellite summary (updated
  31 October 2026), the older live linear list (updated 21 February 2026) and
  the testing/upcoming list (updated 25 November 2026). `[documentation]`
- **JE9PEL satellite list** (updated 9 December 2026), with its analogue
  satellite sub-list dated 17 November 2026. `[documentation]` (maintained by
  one individual)
- **CelesTrak** catalogue for decay dates and element sets with epochs of
  16–17 December 2026 for orbits. `[documentation]`
- **SatNOGS database** records, each with its own update date.
  `[documentation]` (community database; several records are years old)

Disagreements found:

| Item | Source A | Source B |
|---|---|---|
| QO-100 status | JE9PEL main list (9 Dec 2026) flags both transponders inactive | AMSAT summary (31 Oct 2026) lists it; 40 positive reports 14–17 Dec 2026 |
| JO-97 status | JE9PEL main list: inactive | JE9PEL analogue list (17 Nov 2026): active; 32 positive reports 14–17 Dec 2026 |
| JO-97 telemetry | SatNOGS (record of 2020): active | FUNcube team: stopped 1 May 2021; AMSAT (31 Oct 2026): inoperative |
| Ten-Koh 2 | JE9PEL main list: active (CW); AMSAT status page has an entry for its transponder | JE9PEL analogue list: inactive; AMSAT upcoming list (25 Nov 2026): status unknown; no status reports 14–17 Dec 2026 |
| Ten-Koh 2 transponder sense | AMSAT News Service: inverting (LSB up, USB down) | SatNOGS record: not inverting; JE9PEL writes the downlink in ascending order, its convention for non-inverting |
| TO-108 catalogue number | AMSAT, JE9PEL, SatNOGS: 44881 (2019-093C) | CelesTrak names 44879 (2019-093A) as CAS-6 and 44881 as Tianyan 01 |
| IO-117 catalogue number | JE9PEL: 53106 | CelesTrak: 53109 (53106 is Robusta-1F) |
| HADES-ICM re-entry | SatNOGS: 21 May 2025 (a year error) | CelesTrak: 21 May 2026; AMSAT-EA: 20 May 2026 |
| AO-7 mode B beacon | AMSAT summary lists 29.502 MHz for both modes; JE9PEL 145.970 MHz | AMSAT AO-7 page and SatNOGS 145.9775 MHz; 1974 guide 145.975 MHz (marked as a precise measurement) |
| AO-7 13 cm beacon | SatNOGS lists it active | AMSAT: never switched on |

All rows `[documentation]` except the report counts, which are
`[operator report]`. On QO-100 and JO-97 the report counts make the "inactive"
flags untenable for December 2026. `[review inference]`

### 2. Inventory: linear transponders in orbit and not known to be dead

Orbits are computed from CelesTrak mean elements with epochs 16–17 December
2026 (script Table 1). Translation is the nominal sum (inverting) or difference
(non-inverting) implied by the published passband centres.

| Satellite (other names; catalogue no.) | Orbit, Dec 2026: perigee × apogee, inclination, period | Transponder: uplink → downlink, width, sense | Nominal translation | Output | Beacon | State in Dec 2026 |
|---|---|---|---|---|---|---|
| **AO-7** (Phase 2B; 7530) | 1439 × 1459 km, 101.98°, 114.86 min | B: 432.125–432.175 → 145.975–145.925 MHz, inverting, 50 kHz listed (40 kHz in the 1974 guide). A: 145.850–145.950 → 29.400–29.500 MHz, 100 kHz, non-inverting | B: up + down = 578.100 MHz. A: up − down = 116.450 MHz | B: 8 W PEP design. A: 2 W design | 29.502 MHz (A) and about 145.975 MHz (B), keyed CW telemetry, 200 mW each by design | Sunlight only; both modes reported 14–17 Dec 2026 |
| **FO-29** (JAS-2, Fuji-3; 24278) | 800 × 1320 km, 98.51°, 106.41 min | 145.900–146.000 → 435.900–435.800 MHz, inverting, 100 kHz | up + down = 581.800 MHz | 1 W total | 435.795 MHz CW telemetry, 100 mW | No battery; seasonal and commanded; 1 positive report of 13 |
| **RS-44** (DOSAAF-85; 44909, catalogued with its Breeze-KM stage) | 1174 × 1511 km, 82.52°, 112.52 min | 145.935–145.995 → 435.670–435.610 MHz, inverting, 60 kHz | up + down = 581.605 MHz | 5 W transmitter (PEP or mean not stated) | 435.605 MHz CW, callsign every 10 s; power not documented | Continuous; 100 positive reports |
| **QO-100** (Es'hail-2, Phase 4-A; 43700) | Geostationary, 25.9° E; 35,777 × 35,796 km, 0.02° | 2400.000–2400.500 → 10489.500–10490.000 MHz, non-inverting, 500 kHz | down − up = 8089.500 MHz | Not documented in opened sources | Ground-uplinked: CW at 10489.500, 400 bit/s BPSK at 10489.750, upper beacon at 10490.000, multimedia beacon at 10489.9935 MHz | Continuous; 40 positive reports |
| **AO-73** (FUNcube-1; 39444) | 508 × 554 km, 97.85°, 95.25 min | 435.150–435.130 → 145.950–145.970 MHz, inverting, 20 kHz | up + down = 581.100 MHz | 300 mW PEP including 30 mW telemetry | 145.935 MHz, 1200 bit/s BPSK, 30 mW with transponder, 300 mW without | Transponder in eclipse; 4 transponder and 7 telemetry-only reports |
| **JO-97** (JY1Sat, FUNcube-6; 43803) | 444 × 451 km, 97.39°, 93.54 min | 435.100–435.120 → 145.875–145.855 MHz, inverting, 20 kHz | up + down = 580.975 MHz | Not stated for this satellite | None working (145.840 MHz BPSK silent since 1 May 2021) | Continuous; 32 positive reports |
| **TO-108** (CAS-6, TQ-1; 44881 or 44879) | 599 × 617 km, 97.73° (44881); 571 × 587 km (44879) | 435.270–435.290 → 145.935–145.915 MHz, inverting, 20 kHz | up + down = 581.205 MHz | 20 dBm | 145.910 MHz (17 dBm) and 145.890 MHz (20 dBm), both bare carriers since 2020 | Transponder cycles about 2 s on, 5 s off; 1 report, negative |
| **HO-113** (XW-3, CAS-9; 50466) | 751 × 756 km, 98.50°, 99.90 min | 145.855–145.885 → 435.195–435.165 MHz, inverting, 30 kHz | up + down = 581.050 MHz | 20 dBm | 435.575 MHz CW 20 dBm; 435.725 MHz GMSK 23 dBm | Listed inactive; no reports |
| **Ten-Koh 2** (68261) | 483 × 492 km, 51.66°, 94.36 min | 145.895–145.935 → 435.915–435.875 MHz, 40 kHz, inverting per AMSAT (disputed, see above) | up + down = 581.810 MHz if inverting | Not documented | 435.860 MHz CW and data; 5839 MHz CW | Transponder use unconfirmed |

Orbit column `[derived]` from CelesTrak elements. Translation column
`[derived]` from the passband edges. Frequencies, widths, powers and beacons
`[documentation]` (sources in the notes below). State column
`[operator report]` for counts and `[documentation]` for the rest.

### 3. Notes on each satellite

#### AO-7

- Launched 15 November 1974 into 1444 × 1459 km at 101.7°; design life three
  years. `[documentation]` (AMSAT AO-7 page)
- The battery failed in mid-1981. The satellite came back on 21 June 2002 when
  a shorted cell opened, and has run from the solar panels alone since. It
  does not work in eclipse. `[documentation]`
- When continuously sunlit it alternates between modes A and B on a 24-hour
  on-board timer. `[documentation]` In the 1974 plan the timer switched at
  00:00 GMT after ground stations reset it. `[documentation]` It is no longer
  commanded, and in the December 2026 reports the changes fell at irregular
  hours: B until about 20:00 UTC on 14 Dec, A from about 23:30 that day to
  20:35 on 15 Dec, B from 21:53 to about 08:00 on 16 Dec, A from 13:45 on
  16 Dec to 08:26 on 17 Dec, B at 14:36 on 17 Dec. `[operator report]`
  (65 reports, 4 days, one satellite)
- It eclipses on every orbit during the northern summer and autumn and is in
  continuous sunlight for the rest of the year. `[documentation]` (Wikipedia,
  citing a 2015 AMSAT report; second-hand)
- Mode B repeater: built by AMSAT-DL; envelope elimination and restoration
  amplifier (HELAPS), 8 W PEP; a full-power state called 10 W and a
  quarter-power state of 2.5 W (mode C) exist. About 50 W EIRP from the ground
  gives 3 W output at 2,000 miles with 3 dB polarisation loss.
  `[documentation]` (The scanned 1974 guide appears to read 80 W at the
  resolution available; the AMSAT web text reads 50 W.)
- Mode A repeater: about −100 dBm at the input gives 1 W out, which the AMSAT
  page equates to about 90 W EIRP at 2,000 miles. A reduced-sensitivity
  setting of −14 dB exists. `[documentation]`
- AGC: the telemetry calibration tables give an AGC range of 0–29 dB for the
  mode B repeater and 0–27 dB for the mode A repeater. `[documentation]`
- Beacons: each repeater carries a keyed telemetry beacon at the upper edge of
  its downlink passband, described in 1974 as a frequency and amplitude marker
  for Doppler compensation and uplink power setting. Design powers are 200 mW
  at 29.502 MHz and 200 mW near 145.975 MHz. A 435.100 MHz beacon of
  300–400 mW also exists; the 2304.1 MHz beacon was never switched on.
  `[documentation]`
- Shared reference: not documented. The mode B telemetry lists separate test
  points for a transmit oscillator, a receive oscillator and a converter
  oscillator, so that repeater has at least three oscillators; which of them
  the beacon uses is not stated in the pages read. `[documentation]`
  `[review inference]`
- Antennas: a canted turnstile giving circular polarisation on VHF and UHF,
  and a dipole on 29 MHz. `[documentation]`
- Attitude: the 1974 guide refers to spacecraft spin and has Z-axis
  orientation sensors; the stabilisation method and spin rate are not given in
  the pages read. `[documentation]`
- Anomaly, "FM-ing": the AMSAT page states that the solar supply may not
  deliver enough power to the transmitter and that the signal may then
  frequency-modulate. No source opened quantifies the deviation.
  `[documentation]`
- Under-voltage logic in the 1974 design: mode C below 12.4 V and the
  recharge state (both repeaters off) below 12.1 V. With no battery, a supply
  sag under load can therefore switch the repeater off or change its state.
  `[documentation]` `[review inference]`
- The mode B uplink at 432.1 MHz lies outside the present 435–438 MHz
  satellite band; United States operation relies on a 1974 waiver.
  `[documentation]`

#### FO-29

- 50 kg polyhedron of 26 faces, 44 cm × 47 cm; launched 17 August 1996.
  `[documentation]` (JARL)
- Total transmitter power 1 W, of which the CW telemetry beacon takes
  100 mW. `[documentation]` AMSAT describes the 1 W as PEP shared across the
  100 kHz passband. `[documentation]`
- Attitude: sun and geomagnetic sensors with a magnetorquer; "wheel mode",
  spinning about the symmetry axis held perpendicular to the orbit plane.
  Spin rate not given. Antennas and polarisation not given on the page
  opened. `[documentation]`
- The 11-cell, 6 Ah nickel-cadmium battery has failed; the satellite works
  only while illuminated. `[documentation]`
- 2026 calendar: continuous operation in full sunlight from about 9 March to
  about 21 April; about a month of eclipses with commanded activations (for
  example 1–9, 15 and 16 May, each starting between 21:44 and 23:10 UTC); full
  sunlight again from about 20 May to mid-November; reports turned negative
  from 17–18 November; commanded passes listed for late November and early
  December; next full-sunlight season expected from about 19 December 2026,
  running into 2027 (the JARL page reads as through August 2027, but that text
  was partly garbled in retrieval). `[documentation]` (JARL through AMSAT News
  Service and AMSAT-SM)
- A commanded activation is abandoned if the transponder has not come on
  about two minutes after commanding starts. Once on, it runs until the supply
  falls below a safe level. `[documentation]`
- Licence: the Japanese station licence lists only A1A and J3E on the
  downlink. AMSAT reported on 22 March 2026 that FT8, FT4, PSK31 and Olivia
  are therefore not permitted, and that high-duty-cycle signals can overload
  the transponder or shut it down. `[documentation]`
- Published calibration: a 2018 example line in JE9PEL's SatPC32 file pairs
  435.850 MHz with 145.951 MHz, a sum 1 kHz above nominal. The current file
  uses nominal values with zero offsets. `[operator report]` (one line)

#### RS-44

- Built by ISS Reshetnev with students of the Siberian State Aerospace
  University on the Yubileiniy platform; launched 26 December 2019 from
  Plesetsk; transponder activated 30 April 2020. `[documentation]`
- It never separated from its Breeze-KM upper stage. The gravity-gradient boom
  faces the stage and cannot deploy. Signals are strong with short, deep fades
  as the combined body rotates. `[documentation]` (AMSAT, April 2025) The
  rotation period is not documented.
- Antennas: a 435 MHz antenna on top and a 145 MHz antenna on the bottom,
  from a photograph caption; type and polarisation not documented.
  `[documentation]`
- Beacon: CW on 435.605 MHz, 5 kHz below the passband edge, sending the
  callsign about every 10 seconds. `[documentation]` Whether it shares an
  oscillator with the transponder is not documented.
- AGC, receiver sensitivity, measured translation error and thermal drift: not
  found in any source opened.
- Off periods: none is recorded in the sources opened. This is an absence of
  evidence only; the operator's own pages could not be reached.
- Orbital life: drag is negligible at 1174 km. `[derived]`

#### QO-100

- Hosted payload on the Qatari Es'hail-2, launched 15 November 2018, planned
  mission 15 years. `[documentation]` That points to about 2033 if the
  satellite reaches its planned life. `[review inference]`
- Narrowband transponder: bent-pipe, non-inverting, uplink right-hand
  circular, downlink vertical linear, full-duplex monitoring mandatory.
  `[documentation]` (AMSAT-DL)
- Older lists (JE9PEL, DK3WN) still show the original 250 kHz plan
  (2400.050–2400.300 → 10489.550–10489.800 MHz). `[documentation]`
- Band plan relevant to a narrow modem: 2400.040–2400.080 MHz for data modes
  up to 500 Hz wide; 2400.080–2400.150 MHz for data modes up to 2.7 kHz wide.
  No FM. `[documentation]`
- Power rule: no downlink signal stronger than the beacon; an on-ground
  monitor (LEILA) marks offenders. `[documentation]`
- Beacons are generated at the ground station from a GPS-locked reference and
  sent up through the transponder. `[documentation]` In 2019 they were sent
  from the Es'hailSat teleport in Qatar; a 2021 remark by the same author
  refers to a transmitter at Bochum. `[operator report]`
- Measured in March 2019 with a GPS-disciplined receiver over several days:
  beacons about 144 Hz above their published frequencies, attributed to the
  transponder oscillator; Doppler about 5 parts in 10⁹ peak to peak.
  `[measured]` (one station, several days) 144 Hz is 1.8 × 10⁻⁸ of the
  8089.5 MHz oscillator; 5 parts in 10⁹ is 52 Hz at 10.49 GHz and 12 Hz at
  2.4 GHz. `[derived]`
- The same author measured the satellite's own engineering beacon at
  10706 MHz: 24 parts in 10⁹ low, with ageing apparently stopped, and a daily
  Doppler of about 3 parts in 10⁹ (0.8 just after arrival on station).
  `[measured]` (one station, 3 days)
- Coverage: within 81.3° of arc of the sub-satellite point for 0° elevation,
  71.4° for 10°. `[derived]` St John's (Newfoundland) is at −1° elevation and
  New York at −16°, so North America is outside; Recife is at 21°, Reykjavik
  at 8.5°, Bangkok at 6°. `[derived]`
- Station requirement: published guidance is 5–10 W PEP into a 75 cm dish on
  the uplink. `[documentation]` (Wikipedia) An omnidirectional antenna is not
  the documented way to use it, though a fixed dish needs no tracking.
  `[review inference]`
- Successor: AMSAT-DL and ESA are defining a future geostationary amateur
  payload (futureGEO). A request for expressions of interest went out on
  27 May 2025 with a 30 June 2025 deadline, naming a footprint of Canada,
  Europe, North and South America and Africa; a community workshop was
  announced for HAM RADIO 2026. No frequencies, funding decision or launch
  year are published in the pages opened. `[documentation]`

#### AO-73

- 1U CubeSat launched 21 November 2013. `[documentation]`
- Transponder chain: a receiver with AGC converts 20 kHz at 435 MHz to
  145 MHz; a class AB amplifier raises 30 mW to 400 mW and runs from the
  unregulated battery bus (6.8–8.2 V in normal use). AGC range 43 dB.
  `[documentation]` (FUNcube handbook)
- Antennas: one deployable dipole for 145 MHz and one for 435 MHz.
  `[documentation]`
- Attitude: passive magnetic, one permanent magnet and two hysteresis rods.
  `[documentation]` The team reported a spin of about 30 revolutions per
  minute in December 2023. `[documentation]`
- Passband drift: AMSAT-UK states that the passband may sit up to 15 kHz
  higher depending on on-board temperature, with lower temperature giving
  higher frequency. `[documentation]` In December 2023 the team advised tuning
  the 435 MHz input by hand because of temperature drift in the receiver.
  `[documentation]` The drift is therefore in the receive side; the 145.935 MHz
  telemetry carrier comes from the transmit chain and does not reveal it.
  `[review inference]`
- Designed modes: high-power telemetry only in sunlight, low-power telemetry
  plus transponder in eclipse, switching autonomously. `[documentation]`
- Power history: battery end-of-charge voltage fell from November 2020; safe
  mode on 18 November 2021; continuous transponder from 1 January 2022; bus
  near 7.45 V and transponder off by June 2022; a fourfold jump in 3.3 V bus
  consumption for four orbits on 11 November 2022; transponder restored on
  13 December 2023 with 8.13 V in sunlight and 7.8 V at the end of eclipse.
  `[documentation]`
- 2026: AMSAT's table (31 October 2026) says the transponder is active in
  eclipse. `[documentation]` Telemetry was copied on 29 November 2026, strong
  but fading. `[operator report]`
- Orbital life: semi-major axis falling about 9 km a year at present.
  `[derived]`

#### JO-97

- Enhanced FUNcube 1U launched 3 December 2018. `[documentation]`
- Telemetry stopped on 1 May 2021 for an unknown reason; the transponder kept
  running. `[documentation]` (FUNcube team, 1 January 2022)
- A June 2023 post by the FUNcube team gave its orbit as about 557 × 573 km
  (the figure itself is undated); it is at 444 × 451 km now, falling about
  22 km a year. `[documentation]` `[derived]`
- Being a FUNcube design, the same temperature-dependent receive drift is to
  be expected; no source opened documents it for this satellite.
  `[review inference]`
- Transponder power, spin and AGC are not documented separately from
  FUNcube-1 in the sources opened.

#### TO-108

- Microsatellite launched 20 December 2019; V/UHF antenna deployed and
  transponder activated on 20 June 2020. `[documentation]`
- Quarter-wave monopoles, VHF on +Z and UHF on −Z, 0 dBi at best; three-axis
  stabilised with +Y to Earth. `[documentation]`
- Repeated on-board computer failures left the CW beacon and the GMSK
  telemetry as unmodulated carriers. `[documentation]` (June 2020)
- AMSAT's table of 31 October 2026 describes the transponder as cycling about
  2 s on and 5 s off, with the beacons still carriers only.
  `[documentation]` A 2 s window is shorter than one ten-bit word of the
  modem (5–13 s at the reference profile). `[review inference]`
- Whether the two carriers are continuous is not stated.

#### HO-113

- 6U CubeSat of about 10 kg, launched 26 December 2021, three-axis
  stabilised, quarter-wave whips on both bands. `[documentation]` (CAMSAT
  user manual v1.11)
- The CW telemetry reports an AGC voltage and RF output power.
  `[documentation]`
- Listed inactive by JE9PEL (17 November 2026); the SatNOGS transponder record
  was set inactive on 16 March 2026; it is absent from AMSAT's linear lists of
  21 February and 31 October 2026. `[documentation]` The date and cause of
  failure were not established. At 751 km its orbit will last decades.
  `[derived]`

#### Ten-Koh 2

- 6U CubeSat of Nihon University's Okuyama laboratory with a transponder
  supported by JAMSAT; launched 26 October 2025 on HTV-X1 and released from it
  at about 500 km on 11 March 2026 at about 09:34 UTC. `[documentation]`
- The stated aim is continuous transponder operation, starting at two days a
  week. `[documentation]`
- Its 435.895 MHz high-speed data downlink lies at the centre of the
  transponder's downlink passband, so the two presumably share time.
  `[review inference]`
- On 22 March 2026 AMSAT reported the signal weaker than expected, with only
  very weak CW on 435.860 MHz. `[documentation]` Nothing later was found; the
  AMSAT list of 25 November 2026 gives its status as unknown.
  `[documentation]`
- Transponder power, antennas and attitude control are not documented in the
  pages opened.

#### Satellites that look like linear transponders but are not, or are dead

- **SO-132 (HADES-L)**, launched 1 October 2026, 506 × 508 km: listens on
  29.472 MHz upper sideband and retransmits on 436.665 MHz FM, four minutes in
  every twelve, experimental and not yet opened for general use; 2 of 16
  reports up to 5 December 2026 heard it relaying. `[documentation]` Because
  the output is FM, downlink Doppler does not shift the recovered audio; only
  the 29 MHz uplink Doppler does, at most about 0.7 kHz and 10 Hz/s.
  `[derived]` `[review inference]`
- **Other HADES satellites** are FM voice and FSK repeaters, not linear:
  SO-124 re-entered 2 February 2026, SO-125 on 20–21 May 2026; SO-127 and
  SO-131 are active. `[documentation]`
- **Jovian-1** carries AMSAT-UK's FUNcube Lite, an FM transponder with a
  145.895 MHz downlink, not a linear one. It was ground-tested on 24 July
  2025; no object of that name is in the catalogue downloaded on
  17 December 2026. `[documentation]`
- **EO-79 (FUNcube-3), UKube-1 (FUNcube-2), Delfi-n3Xt** remain in orbit near
  500–625 km and are flagged inactive. `[documentation]`
- **IO-117 (GreenCube)**, the only MEO precedent: 5832 × 5854 km, 70.12°,
  224.1 min, a 435.310 MHz digipeater. JE9PEL flags it inactive (9 Dec 2026);
  SatNOGS shows its transmitters inactive (one record changed 10 Sep 2026); it
  is not on the AMSAT status page. `[documentation]` `[derived]` When it
  stopped was not established.
- **AO-10 and AO-40** (high elliptical orbits) remain in orbit and inactive.
  No amateur linear transponder is working in a high elliptical orbit.
  `[documentation]`
- **Russian payloads**: no linear transponder other than RS-44 appears in the
  JE9PEL list of 9 December 2026. `[documentation]`

### 4. Recently lost, to show attrition

| Satellite | Linear transponder | Re-entry (catalogue) | Note |
|---|---|---|---|
| HO-119 (XW-4, CAS-10) | V/u, 30 kHz | 15 Mar 2023 | Space-station orbit, 41.5° |
| HO-107 (HuskySat-1) | V/u, 30 kHz | 10 Apr 2023 | |
| XW-2A | U/v, 20 kHz | 22 Apr 2023 | |
| EO-88 (Nayif-1, FUNcube-5) | U/v, 30 kHz | 18 Jul 2023 | |
| NuSat-2, NuSat-1 (LO-87) | U/v, 30 kHz | 4 and 21 Oct 2023 | |
| FO-99 (NEXUS) | V/u, 30 kHz | 9 Nov 2023 | |
| DO-64 (Delfi-C3) | U/v, 40 kHz | 13 Nov 2023 | |
| XW-2E, XW-2F | U/v, 20 kHz | 28 Mar and 1 Apr 2024 | |
| AO-109 (RadFxSat-2) | V/u, 30 kHz | 22 Apr 2024 | |
| JAISAT-1 | V/u, 30 kHz | 9 Jun 2024 | |
| XW-2D, XW-2B | U/v, 20 kHz | 15 and 22 Nov 2024 | |
| XW-2C | U/v, 20 kHz | 17 Feb 2025 | |
| FO-118 (CAS-5A) | 21→29 MHz, 21→435 MHz, V/u | 6 Mar 2025 | Launched Dec 2022 |
| CAS-4A, CAS-4B | U/v, 20 kHz | 9 and 15 Oct 2025 | 43° orbit |
| CatSat | 5.663 → 10.47 GHz, 200 kHz, on request | 29–30 Nov 2026 | Launched Jul 2024 |
| MO-122 (MESAT-1) | V/u, 30 kHz, AMSAT module | 30 Nov 2026 | Silent Aug 2025; mission ended Mar 2026 |

Re-entry dates `[documentation]` (CelesTrak catalogue). Transponder
descriptions `[documentation]` (JE9PEL, AMSAT). The table lists 20 objects.
Not all had a working transponder at the end.

Failed in orbit rather than by decay: HO-113 (inactive), TO-108 (cycling),
JO-97's beacon (2021), FO-29's and AO-7's batteries. `[documentation]`

### 5. Planned for 2027–2028

| Project | Transponders as coordinated | Stated plan | Latest dated status |
|---|---|---|---|
| CAS-11 (CAMSAT, 6U) | 21.3125–21.3275 → 435.5125–435.4975 MHz, 15 kHz; 145.845–145.875 → 435.555–435.525 MHz, 30 kHz; CW 435.570 MHz; multi-mode beacon 2405.5 MHz | 536 km polar, September 2025 | Not on the 11 Oct 2025 launch; postponement to later in 2026 relayed second-hand on 15 Oct 2025; still unlaunched 9 Dec 2026 |
| CAS-7A | 21.245–21.275 → 29.465–29.435 MHz; 21.3125–21.3275 → 435.3725–435.3575 MHz; 145.865–145.895 → 435.415–435.385 MHz | none | Launch to be decided (25 Nov 2026) |
| CAS-8A to D | Four V/u transponders, 30 kHz each, between 145.805 and 145.940 MHz up and 435.510 and 435.695 MHz down; CW beacons 435.575–435.590 MHz | none | Launch to be decided (25 Nov 2026) |
| Fox-Plus A (AMSAT, 1U) | V/u linear module of the MO-122 type | Commercial launch, date not given | On track for completion in 2026 (Aug 2026) |
| GOLF-TEE (AMSAT, 3U) | V/u linear module plus a multi-band SDR transponder with 10 GHz downlink | none | Subsystem and flat-sat testing (Aug 2026) |
| REALOP | 145.860–145.890 → 435.760–435.790 MHz | none | Launch to be decided (25 Nov 2026) |
| SOARR (AMSAT-HB) | A linear transponder in development | none | Mentioned 6 Dec 2026 |
| futureGEO (AMSAT-DL with ESA) | Not published | none | Definition phase (2025–2026) |

All rows `[documentation]`; the CAS-11 postponement is `[operator report]`.
AMSAT's own list warns that some of these may never launch.
`[documentation]` No linear transponder appears among the IARU coordination
items reported in September, November and December 2026 (three reports, more
than 20 missions). `[documentation]`

### 6. Beacons as a continuous Doppler reference

| Satellite | Beacon usable as a carrier reference? | Offset from passband | Same reference as the transponder? |
|---|---|---|---|
| QO-100 | Yes: continuous ground-uplinked beacons (CW, BPSK and others) | Inside the passband (edges and centre) | Yes in effect: the beacons traverse the transponder |
| RS-44 | Yes while keyed: CW about every 10 s | 5 kHz below the lower edge | Not documented |
| FO-29 | Only when the transmitter is on | 5 kHz below the lower edge | Not documented |
| AO-7 | Keyed CW telemetry in sunlight | Upper edge (B), 2 kHz above the edge (A) | Not documented; the beacon is part of each repeater unit |
| AO-73 | Yes: continuous BPSK, 30 or 300 mW | 15 kHz below the lower edge | No for the receive side, where the documented drift is |
| TO-108 | Two bare carriers, continuity not stated | 5 and 25 kHz below the lower edge | Not documented |
| JO-97 | No beacon since 1 May 2021 | — | — |
| HO-113 | Inactive | — | — |
| Ten-Koh 2 | Very weak CW reported in March 2026 | 15 kHz below the lower edge | Not documented |

`[documentation]` for the facts, `[review inference]` for the last column
except QO-100.

A beacon on the downlink band measures downlink Doppler only. It says nothing
about the uplink leg unless the orbit is solved from it, and nothing about the
translation oscillator unless the two share a reference. `[review inference]`

### 7. What is documented about translation error

| Satellite | Moderate | Severe | Worst case documented |
|---|---|---|---|
| QO-100 | Oscillator 144 Hz high (1.8 × 10⁻⁸), 2019 | Daily Doppler 52 Hz peak to peak on the downlink | Not documented beyond these |
| AO-73, and by design JO-97 | Passband displaced with temperature | Manual retuning of the uplink advised | Up to 15 kHz high when cold |
| AO-7 | Nominal | Frequency modulation when the supply sags | Repeater drops out or changes state; unquantified |
| FO-29 | One operator line 1 kHz off nominal (2018) | Not documented | Transponder shuts down on overload or low supply |
| RS-44 | Not documented | Not documented | Not documented |
| TO-108, HO-113, Ten-Koh 2 | Not documented | Not documented | Not documented |

`[measured]` for QO-100 (one station); `[documentation]` for AO-73, AO-7 and
FO-29's shutdown; `[operator report]` for the FO-29 offset.

The widely used JE9PEL SatPC32 frequency file (fetched 17 December 2026)
carries nominal pairs with zero offsets for every linear satellite, and its
mode A entry for AO-7 is marked as inverting, which is wrong.
`[documentation]` No published table of per-satellite calibration offsets was
found. Operators calibrate by ear on their own downlink.
`[review inference]`

### 8. Pass statistics

Model: Kepler orbit with secular J2 motion, spherical rotating Earth, 30
simulated days at 10 s steps; not a tracking model. All numbers `[derived]`.

Single station at 45° N, elevation at least 10° (the figures in brackets are
for at least 0°):

| Satellite | Passes per day | Median pass, min | Longest pass, min | Footprint diameter, km (0° / 10°) |
|---|---|---|---|---|
| AO-7 | 6.0 (9.2) | 14.3 (18.2) | 16.8 (22.2) | 7865 / 5908 |
| RS-44 | 5.3 (7.5) | 13.2 (17.8) | 17.2 (22.7) | 7208–8027 / 5282–6063 |
| FO-29 | 5.6 (8.1) | 12.3 (16.5) | 15.7 (21.0) | 6081–7582 / 4219–5638 |
| HO-113 | 4.4 (6.6) | 8.7 (12.5) | 10.2 (14.7) | 5909 / 4060 |
| TO-108 | 3.8 (6.0) | 7.5 (11.2) | 8.7 (13.0) | 5325 / 3520 |
| AO-73 | 3.7 (5.8) | 6.7 (10.5) | 8.0 (12.2) | 4930 / 3160 |
| JO-97 | 3.2 (5.3) | 5.8 (9.3) | 6.8 (10.8) | 4630 / 2889 |
| Ten-Koh 2 | 5.5 (6.7) | 7.0 (11.5) | 7.7 (12.0) | 4815 / 3056 |
| IO-117 (MEO, for scale) | 4.8 (5.4) | 62.5 (75.0) | 65.0 (78.3) | 13027 / 10919 |

At 30° N the pass count is about a quarter lower for the polar orbits and at
60° N about half higher; Ten-Koh 2, at 51.7° inclination, favours 45° N and
gives fewer passes at both 30° N and 60° N (script Table 3).

Two stations at 45° N separated east–west, both at 10° elevation or more.
Each cell is windows per day / median minutes / longest minutes:

| Satellite | 500 km | 1000 km | 2000 km | 3000 km | 4000 km | 5000 km |
|---|---|---|---|---|---|---|
| AO-7 | 5.6 / 13.7 / 16.2 | 5.1 / 13.2 / 15.7 | 4.3 / 11.8 / 14.2 | 3.3 / 10.2 / 12.2 | 2.4 / 7.7 / 9.2 | 1.5 / 4.5 / 5.3 |
| RS-44 | 4.8 / 12.8 / 16.7 | 4.3 / 12.5 / 16.3 | 3.4 / 11.3 / 15.2 | 2.5 / 9.8 / 13.7 | 1.6 / 7.5 / 11.0 | 0.6 / 3.8 / 6.8 |
| FO-29 | 5.2 / 11.8 / 15.2 | 4.6 / 11.3 / 14.8 | 3.7 / 9.8 / 13.5 | 2.7 / 8.7 / 11.5 | 1.7 / 6.7 / 8.8 | 0.6 / 3.7 / 4.3 |
| HO-113 | 3.9 / 8.3 / 9.7 | 3.4 / 7.8 / 9.2 | 2.3 / 6.7 / 7.8 | 1.3 / 4.8 / 5.3 | 0.2 / 0.5 / 0.7 | none |
| AO-73 | 3.2 / 6.5 / 7.7 | 2.6 / 6.0 / 7.2 | 1.6 / 4.8 / 5.5 | 0.5 / 1.7 / 2.2 | none | none |
| JO-97 | 2.7 / 5.7 / 6.5 | 2.2 / 5.0 / 5.8 | 1.1 / 3.5 / 4.0 | none | none | none |
| Ten-Koh 2 | 5.2 / 5.8 / 6.5 | 5.0 / 4.8 / 5.3 | 4.4 / 2.3 / 2.8 | 0.9 / 0.2 / 0.2 | none | none |

With a 0° horizon the reach extends: AO-7 to 7,000 km (2.5 windows a day of
median 3.7 min), RS-44 and FO-29 to 7,000 km at about one short window a day,
AO-73 to 4,000 km, JO-97 to 4,000 km at one window a day of 3.5 min. A
north–south pair of the same separation gets shorter windows than an
east–west pair on the polar orbits: on RS-44 at 3,000 km, 4.0 windows a day
of median 5.7 min against 2.5 of 9.8 min (script Tables 4 and 4b).

Doppler extremes seen from 45° N in the 30-day sample (highest pass 81–89°):

| Satellite | Max range rate, km/s | Max one-way Doppler up / down, kHz | Max rate up / down, Hz/s | Own-signal loop: kHz, Hz/s |
|---|---|---|---|---|
| AO-7 mode B | 5.94 | 8.56 / 2.89 | 43 / 15 | 5.67, 29 |
| AO-7 mode A | 5.94 | 2.89 / 0.58 | 15 / 3 | 3.47, 18 (adds) |
| RS-44 | 6.17 | 3.00 / 8.96 | 19 / 55 | 5.96, 37 |
| FO-29 | 6.62 | 3.22 / 9.62 | 24 / 73 | 6.40, 48 |
| HO-113 | 6.76 | 3.29 / 9.82 | 33 / 98 | 6.53, 65 |
| TO-108 | 6.98 | 10.14 / 3.40 | 128 / 43 | 6.74, 85 |
| AO-73 | 7.10 | 10.31 / 3.46 | 149 / 50 | 6.85, 99 |
| JO-97 | 7.21 | 10.46 / 3.51 | 178 / 60 | 6.95, 118 |
| Ten-Koh 2 | 6.80 | 3.31 / 9.89 | 49 / 147 | 6.58, 98 |

For an inverting transponder a station hearing itself sees the difference of
the two legs; for the non-inverting AO-7 mode A and QO-100 the legs add. The
rates are for near-overhead passes and are the worst case; a pass peaking at
low elevation has a far lower rate. QO-100's whole Doppler is tens of hertz.

### 9. Orbital life, attrition and the 2027–2028 outlook

Decay indicator from the element sets of 16–17 December 2026 (script Table 1,
`[derived]`): semi-major axis falling 22 km a year for JO-97, 9 km a year for
AO-73, 8 km a year for Ten-Koh 2, 13 km a year for SO-132. Dividing a 50–75 km
scale height by these rates gives a crude time scale of 2.3–3.4 years for
JO-97, 5.5–8.2 years for AO-73 and 5.9–8.9 years for Ten-Koh 2. These are not
re-entry predictions: the fitted rate is noisy and density at these heights
varies by about a factor of ten over a solar cycle. Drag does not limit AO-7,
FO-29, RS-44, HO-113, TO-108 or QO-100.

Counts (`[review inference]` from the tables above):

- Working linear transponders, December 2026: 6 reported in use, of which 2
  are continuous with a beacon, 1 continuous without, 3 conditional.
- Lost by re-entry in the 45 months to November 2026: 20 objects, about 5 a
  year.
- Gained in the 48 months to December 2026: 5 launched, 1 possibly alive.
- Launch years of the six in use: 1974, 1996, 2013, 2018, 2018, 2019. None is
  younger than six years.

Outlook for 2027–2028 (`[review inference]`, uncertain): the existing set can
only shrink. RS-44 and QO-100 have no orbital limit and no reported fault.
AO-7 (52 years old) and FO-29 (30) run without batteries and could stop at any
time. AO-73 is power-limited. JO-97 is the only one drag might remove inside
the period, and only if solar activity stays high. New capacity depends on
CAS-11, Fox-Plus A and Ten-Koh 2, none of which has a confirmed working
transponder or launch date. A plausible range is 3 to 9 usable linear
transponders, with 4 to 6 the likeliest, and the same two satellites carrying
most of the dependable service.

## Implications for the four compensation routes

These are constraints and options, not recommendations.

**Route 1, open-loop prediction.** Prediction removes orbital Doppler but not
translation error. On QO-100 both are small and one of them has been
measured, so open loop is closest to sufficient there, subject to the dish
and band requirements. On the FUNcube satellites the documented temperature
displacement (up to 15 kHz) is larger than the whole Doppler swing on the
145 MHz leg, so prediction alone cannot place a narrow signal. On RS-44, the
most dependable LEO transponder, the translation error is simply unknown; it
would have to be measured before open loop could be judged. AO-7's
supply-dependent frequency modulation is outside any orbit model.

**Route 2, beacon Doppler.** QO-100's beacons are the best case: continuous,
GPS-referenced and through the same oscillator. RS-44's keyed CW beacon 5 kHz
below the passband is the only continuous LEO reference on a continuously
available transponder. It gives downlink Doppler directly; whether it also
tracks the translation oscillator is not known. AO-73's beacon is continuous
but does not see the receive-side drift. JO-97 has none. On RS-44 the beacon,
like the transponder, fades deeply as the stage rotates.

**Route 3, sparse loop-back sounding.** Every satellite here returns the
user's own signal, and QO-100's rules require monitoring it. A loop
measurement gives the sum of orbital and translation offsets in one number,
which is what the FUNcube and AO-7 cases need. The loop shift on the LEO
inverting transponders reaches about 6–7 kHz and changes by up to about
120 Hz/s on overhead passes of the lowest satellites. Any AGC shared across
the passband (43 dB range on FUNcube, 27–29 dB on AO-7) and the shared
transmitter power (0.3 W to about 8 W) mean a probe signal is not invisible
to others.

**Route 4, other users' signals.** Their transmit frequencies are unknown, so
they give rates of change more readily than absolute offsets. Activity is very
uneven: 100 reports in four days on RS-44 against 11 on AO-73.

**Constraints that cut across all four.** FO-29 is closed to data modes by
its licence. TO-108's 2 s windows and HO-113's silence remove them. Pass time
shared by two stations at 10° elevation is 10–13 minutes a few times a day on
the 1,200–1,500 km satellites out to 2,000 km, and falls to a few minutes
once a day on the 450–550 km ones. A word that takes 5–13 s fits many times
into either; very long holds do not fit the low satellites.

## What this review could not establish

- **Translation accuracy and drift of RS-44, FO-29, TO-108, HO-113 and
  Ten-Koh 2.** No measurement or specification was found.
- **Whether any LEO beacon shares a frequency reference with its
  transponder.** Not stated in any document opened.
- **RS-44 off periods.** None found; the operator's pages (R4UAB) and the
  DK3WN page returned errors, and the search budget ran out before
  mailing-list archives could be searched.
- **RS-44 rotation period, antenna types, AGC and receiver sensitivity.**
- **Magnitude of AO-7's frequency modulation**, and its present spin and
  eclipse calendar; the mode log site could not be reached.
- **When and why HO-113 and IO-117 stopped.**
- **Whether Ten-Koh 2's transponder has ever been used**, and its sense.
- **FUNcube drift for JO-97 specifically**, and the rate of drift through an
  eclipse transition on either FUNcube satellite.
- **QO-100 oscillator behaviour after 2019**, the satellite's transponder
  power, and any end-of-service plan from the owner.
- **Receiver sensitivity** for every satellite except the AO-7 design
  figures.
- **Launch dates** for CAS-7A, CAS-8, CAS-11, Fox-Plus A, GOLF-TEE, REALOP.
  The IARU coordination database refused automated access.
- **A published table of per-satellite calibration offsets.** The one file
  examined has none. Other tracking programs' data files were not examined.
- **Status beyond four days.** The status interface returned 14–17 December
  only, so duty cycles over weeks are not measured here.
- Topics the exhausted search budget left unsearched: 2026 news on RS-44,
  HO-113, TO-108, JO-97, GreenCube and the HADES repeaters; AMSAT Journal and
  symposium papers; any HEO or MEO transponder proposals other than futureGEO
  and GOLF.

## Sources

### Status, lists and catalogues

- AMSAT, Live OSCAR Satellite Status Page and its data interface,
  <https://status.amsat.org/> — **opened** (queried 17 Dec 2026; reports of
  14–17 Dec 2026).
- AMSAT, Linear Satellite Frequency Summary (updated 31 Oct 2026),
  <https://www.amsat.org/linear-satellite-frequency-summary/> — **opened**.
- AMSAT, Live Linear Satellites (updated 21 Feb 2026),
  <https://www.amsat.org/live-linear-satellites-2/> — **opened**.
- AMSAT, Testing/Upcoming/Unknown Satellites (updated 25 Nov 2026),
  <https://www.amsat.org/?p=63646> — **opened**.
- AMSAT, Project Status (updated August 2026),
  <https://www.amsat.org/?p=65287> — **opened**.
- JE9PEL (Mineo Wakita), Satellite Frequency List (updated 9 Dec 2026;
  analogue list 17 Nov 2026),
  <https://www.ne.jp/asahi/hamradio/je9pel/satslist.htm> — **opened** (full
  text parsed locally).
- JE9PEL, SatPC32 frequency file and notes,
  <https://www.ne.jp/asahi/hamradio/je9pel/doppler.sqf>,
  <https://www.ne.jp/asahi/hamradio/je9pel/sqf_hint.htm>,
  <https://www.ne.jp/asahi/hamradio/je9pel/dopp_sqf.htm> — **opened**.
- CelesTrak, satellite catalogue and GP element sets,
  <https://celestrak.org/pub/satcat.csv>,
  <https://celestrak.org/NORAD/elements/gp.php?GROUP=amateur&FORMAT=tle> and
  per-object queries — **opened** (17 Dec 2026).
- SatNOGS DB, satellite and transmitter records,
  <https://db.satnogs.org/satellite/44909> and the equivalent records for
  7530, 24278, 43700, 39444, 43803, 44881, 50466, 68261, 53109, 60209, 63492,
  98533, 101102 — **opened** (through the database interface).

### News bulletins

- AMSAT News Service ANS-340 (6 Dec 2026),
  <https://www.amsat.org/ans-340-amsat-news-service-weekly-bulletins/> —
  **opened**.
- AMSAT News Service ANS-333 (29 Nov 2026),
  <https://www.amsat.org/ans-333-amsat-news-service-weekly-bulletins/> —
  **opened**.
- AMSAT News Service ANS-123 (3 May 2026), <https://www.amsat.org/?p=64450> —
  **opened**.
- AMSAT News Service ANS-081 (22 Mar 2026),
  <https://www.amsat.org/ans-081-amsat-news-service-bulletins/> — **opened**.
- AMSAT-SM reposts: FO-29 updates
  <https://www.amsat.se/2026/01/25/fo-29-operating-schedule-february-2026/>,
  <https://www.amsat.se/2026/04/12/fo-29-update-april-2026/>,
  <https://www.amsat.se/2026/05/03/fo-29-update-may-2026/>,
  <https://www.amsat.se/2026/11/06/fo-29-full-sunlight-season-enters-its-final-weeks/>;
  Ten-Koh 2 <https://www.amsat.se/2026/03/15/ten-koh-2-satellite-deployed/>;
  SO-131/SO-132
  <https://www.amsat.se/2026/11/16/unne-1b-and-hades-l-receive-oscar-designations-so-131-and-so-132/>;
  IARU coordination
  <https://www.amsat.se/2026/09/27/iaru-frequency-coordination-september-2026/>;
  CAS-11 <https://www.amsat.se/tag/cas-11/>; AO-73 telemetry
  <https://www.amsat.se/2026/11/29/ao-73-funcube-telemetry-2026-11-29/> — all
  **opened**.

### Satellite documents and operator pages

- AMSAT, AO-7 page, <https://www.amsat.org/two-way-satellites/ao-7/> —
  **opened**.
- AMSAT, AMSAT-OSCAR 7 Technical Operations Plan and Experimenter's Guide
  (1974),
  <https://www.amsat.org/wordpress/wp-content/uploads/2018/10/AMSAT-OSCAR-7-Guide.pdf>
  — **opened** (20 scanned pages read as images).
- Wikipedia, AMSAT-OSCAR 7 (edited 27 Aug 2026),
  <https://en.wikipedia.org/wiki/AMSAT-OSCAR_7> — **opened**.
- JARL, Outline of JAS-2, <https://www.jarl.org/English/5_Fuji/espec.htm> —
  **opened**.
- JARL, FO-29 operation page (updated November 2026, Japanese),
  <https://www.jarl.org/Japanese/3_Fuji/fuji3-202210.htm> — **opened**
  (retrieved text partly garbled).
- AMSAT, RS-44 page (updated 27 Apr 2025), <https://www.amsat.org/?p=60481>
  — **opened**.
- AMSAT-UK, RS-44 activation (30 Apr 2020),
  <https://amsat-uk.org/tag/rs-44/> — **opened**.
- AMSAT-DL, QO-100 NB transponder band plan and operating guidelines,
  <https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/>
  — **opened**.
- AMSAT-DL, RFEI for futureGEO project (27 May 2025),
  <https://amsat-dl.org/en/rfei-for-futuregeo-project/>, and the ESA tag
  index <https://amsat-dl.org/en/tag/esa-en/> — **opened**.
- Wikipedia, Es'hail 2 (edited 27 Aug 2026),
  <https://en.wikipedia.org/wiki/Es%27hail_2> — **opened**.
- D. Estévez (EA4GPZ), Measuring QO-100 beacons frequency (23 Mar 2019),
  <https://destevez.net/2019/03/measuring-qo-100-beacons-frequency/>;
  Es'hail 2 frequency measurements (10 Mar 2019),
  <https://destevez.net/2019/03/eshail-2-frequency-measurements/>; month
  index <https://destevez.net/2019/03/> — **opened**.
- DK3WN, Es'hail-2 page, <https://www.dk3wn.info/wp/satelliten/qo-100/> —
  **opened**.
- AMSAT-UK, FUNcube-1 page, <https://amsat-uk.org/funcube/funcube-cubesat/>
  — **opened**.
- AMSAT-UK, FUNcube Handbook v1.3 (November 2013),
  <https://funcube.org.uk/wp-content/uploads/2010/11/funcube-handbook-en_v13.pdf>
  — **opened** (text extracted).
- AMSAT-UK, AO-73 back in transponder mode (13 Dec 2023),
  <https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/>, and tag
  index <https://amsat-uk.org/tag/ao-73/> — **opened**.
- FUNcube team news, <https://funcube.org.uk/> — **opened**.
- AMSAT-UK, JY1Sat posts, <https://amsat-uk.org/tag/jy1sat/> — **opened**.
- AMSAT-UK, CAS-6 posts, <https://amsat-uk.org/tag/cas-6/> — **opened**.
- AMSAT-UK, XW-3 (CAS-9) post, <https://amsat-uk.org/tag/xw-3/>, and CAMSAT,
  XW-3 (CAS-9) Amateur Radio Satellite User's Manual V1.11,
  <https://amsat-uk.org/wp-content/uploads/2021/12/xw-3efbc88cas-9efbc89-amateur-radio-satellite-users-manual-v1.11.pdf>
  — **opened** (text extracted).
- Nihon University Okuyama Laboratory, Ten-Koh 2,
  <https://aero.cst.nihon-u.ac.jp/okuyama/ten-koh-2/> — **opened**.
- JAMSAT, news index, <https://www.jamsat.or.jp/> — **opened**.
- AMSAT-EA, projects, <https://www.amsat-ea.org/proyectos/> — **opened**.
- AMSAT-UK, Jovian-1 posts, <https://amsat-uk.org/tag/jovian-1/> —
  **opened**.
- Libre Space community forum, Gravity-1 launch thread (October 2025),
  <https://community.libre.space/t/gravity-1-orienspace-2025-10-11-02-15utc/13892>
  — **opened** (operator reports).

### Second-hand

- AMSAT's former satellite list dated 27 April 2025, seen only as a search
  result summary of <https://www.amsat.org/?p=177>; the page itself now says
  it was withdrawn on 28 May 2025.
- P. Klein and others, IEEE Proceedings, October 1975, on AO-6 and AO-7,
  cited through the Wikipedia AO-7 article; not opened, no identifier seen.
- IARU coordination text for CAS-11 and Ten-Koh 2, cited through AMSAT-SM and
  AMSAT News Service.

### Not opened

- IARU satellite frequency coordination database
  (<http://www.amsatuk.me.uk/iaru/finished.php>): automated access refused.
- AO-7 mode log (<https://www.planetemily.com/ao7/>): host not resolved.
- R4UAB RS-44 page and DK3WN RS-44 page: guessed addresses returned 404.
- JARL current-schedule page at a guessed address: 404.
- AMSAT digipeater frequency page at a guessed address: 404.
- Wikipedia GreenCube article at a guessed address: 404.
- nanosats.eu CAS-11 entry (<https://www.nanosats.eu/sat/cas-11>): page
  opened but the entry text was not in the retrieved portion.
- FUNcube Data Warehouse live telemetry: not queried.
- AMSAT-BB and AMSAT News Service mailing-list archives, AMSAT Journal and
  symposium proceedings: not searched (search budget exhausted).

## Brief

Research the inventory, as of December 2026, of amateur-radio satellites that
carry linear (SSB/CW) transponders, with the transponder and beacon
parameters and documented quirks that matter for Doppler compensation and
weak-signal use.

Objective: one table plus per-satellite notes covering every amateur satellite
with a linear transponder that is operational, intermittently operational,
recently lost (since about 2022, to show attrition), or planned for
2027–2028. Status must be verified against dated sources from 2026 where
possible, because many 500 km CubeSats decayed around the cycle-25 solar
maximum.

Candidates to check (verify, correct and extend; do not trust): AO-7; FO-29
(JAS-2); RS-44 (DOSAAF-85); QO-100 (Es'hail-2, geostationary); AO-73
(FUNcube-1); EO-88 (Nayif-1); JO-97 (JY1Sat); XW-2A to XW-2F (CAS-3);
CAS-4A/4B; TO-108 (CAS-6); HO-113 (CAS-9/XW-3); FO-118 (CAS-5A); HO-119
(CAS-10/XW-4); AO-109 (RadFxSat-2); MO-122 (MESAT-1); SO-125 (HADES-ICM) and
other HADES satellites; any FUNcube payloads newly flown (e.g. on Jovian-1);
AMSAT Fox-Plus / GOLF; JAMSAT and Japanese university satellites; newer
CAMSAT (CAS-11 etc.) and Russian payloads; any MEO/HEO/GEO amateur linear
transponder flown or funded (GreenCube IO-117 was a MEO digipeater, not
linear, but note its status and orbit as the only MEO precedent).

For each satellite give, with source and date:

- names, OSCAR designation, NORAD catalogue number; orbit (perigee, apogee,
  inclination, period) and expected remaining life or decay date;
- transponder type (inverting or non-inverting), uplink and downlink
  passbands, bandwidth, the nominal translation (sum or difference)
  frequency, and any reported deviation of the actual translation from
  nominal and its drift with temperature, eclipse or battery state;
- beacons: frequency, type (CW, BPSK/FSK telemetry, unmodulated), power, duty
  (always on? only with transponder?), and whether the beacon and the
  transponder share a frequency reference;
- transponder output power (PEP), antennas and polarisation, attitude control
  or spin;
- AGC behaviour and receiver sensitivity where documented;
- operating schedule and constraints (AO-7 works only in sunlight and
  alternates modes; FO-29 scheduled activations; RS-44 off periods), and
  status;
- known anomalies that matter to a narrowband weak signal: AO-7 "FM-ing" and
  frequency pulling under load, transponder passband drift of the FUNcube
  family with temperature, oscillators that jump at eclipse entry or exit,
  transponders that switch off or reset, published per-satellite calibration
  offsets (e.g. in SatPC32 Doppler.SQF files or AMSAT frequency guides);
- pass statistics: typical and longest pass duration, passes per day at mid
  latitude, footprint diameter, and how long two stations a given distance
  apart share the footprint.

Also establish: which satellites have a beacon that could serve as a
continuous Doppler reference; which have none; and what the attrition and
replacement rate looks like (how many linear transponders are likely to exist
in 2027–2028).

Suggested sources: AMSAT-NA status page and satellite pages, AMSAT News
Service bulletins of 2026, AMSAT-UK, AMSAT-DL, JAMSAT, CAMSAT documents, R4UAB
(RS-44), JE9PEL's satellite list, the SatNOGS database, CelesTrak for orbits,
DK3WN and similar telemetry pages, satellite handbooks (FUNcube handbook,
JAS-2 documents), AMSAT Journal and symposium papers.

Constraints: give the date of every status claim; where sources disagree on a
frequency or status, show both; where a parameter is undocumented, say so
instead of guessing.
