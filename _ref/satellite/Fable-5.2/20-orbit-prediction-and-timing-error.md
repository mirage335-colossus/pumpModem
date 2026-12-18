# Orbit prediction and timing error: how good, how old, how it fails

17 December 2026 · planning ranges inferred from measurements on other satellites, with derived conversions and theoretical Doppler rates, from [the orbit-prediction review][opa], parts of the [software][sds], [station][stn], [refinement][ref] and [practice][prac] reviews, and the theoretical [pass kinematics][calc] · research only: no modem code changed

Route 1 of the [research brief][brief] removes satellite Doppler open-loop, from the station's position and an orbit prediction made hours or days earlier. Public orbital elements are wrong mostly along the track, so the predicted Doppler curve arrives early or late by a **timing error** δt; the computer clock, station position, radio latency and software shortcuts give the same symptom and add to it. For a correctly identified satellite above 700 km the planning range is **0.04–0.14 s at the element epoch, 0.15–0.35 s at one day and 0.8–1.6 s at one week**; at 450–600 km, where most amateur CubeSats fly, **0.07–0.2 s, 0.25–0.65 s and 2–5 s**; below 400 km **0.26–1.3 s at epoch and 1.3–3.9 s after a day**. On an overhead pass each second is worth 43–185 Hz at 435.1 MHz and 14–62 Hz at 145.9 MHz, one way. A geomagnetic storm can add about 1.3 s in a day. The newest public set for 97 amateur satellites was 3.2–62 hours old in one snapshot; new objects wait 9–29 days. No study compares the public elements of an amateur linear-transponder satellite with a precise orbit, so every range is transferred from other satellites. Receiving under the residual is in [note 65][n65], combined budgets in [note 80][n80], the routes in [note 70][n70].

## How to read the figures

- **Terms.** An *element set* is the public orbit description (two-line elements or equivalent "GP data"), fitted to tracking and meant for the SGP4 propagator; its *epoch* is the instant it describes and its *age* the time since. *Timing error* (δt) is how early or late the predicted Doppler curve is, whatever the cause; the *residual* is what remains after prediction. Hertz are *one-way*; two hops are in [note 10][n10].
- **Labels** are the reviews'. "Proxy" marks error measured against a later element set, which understates it near epoch. Arithmetic done here is marked [derived].
- **Moderate, severe, worst** follow [the orbit review][opa-ranges], as [review inference]: moderate is the central tendency for a correctly identified, non-manoeuvring object in quiet to moderately active space weather; severe adds an active Sun, a storm, high area-to-mass or sparse tracking; worst names documented mechanisms without an upper bound.
- **Hertz** are δt × the pass's largest Doppler rate, [modelled] for a two-body orbit over a spherical rotating Earth from 40° N. The reviews' own rates (435.6 MHz, non-rotating Earth) are 201, 156, 90 and 42 Hz/s overhead at 400, 500, 800 and 1,450 km, against 185, 159, 92 and 43 here; the 400 km gap is Earth rotation ([output][opa-conv]; [README][calc]).

## The error lies along the track, so it is a timing error

Every study the orbit review opened finds the along-track part dominant ([evidence table][opa-table]): drag acts along the track and future air density is unknown.

- **Across and up are small.** Against 16 laser-ranged satellites, radial error was 0.08–0.25 km and cross-track 0.09–0.44 km (1σ) while along-track was 0.28–0.91 km for 14 of them ([measured], [Flohrer et al. 2009][flohrer]). For 501 Starlink satellites the two medians reached 0.3–1 km at 7 d while the total reached 38.5 km ([measured] against a proxy, [Jankovic 2026][jankovic], preprint). On a 500 km overhead pass at 435.1 MHz, 1 km of orbit height moves the curve 9.8 Hz and 1 km of node shift 3.7 Hz ([modelled], [Table 4][calc-out]), against 21 Hz per km along the track [derived: 159.2 Hz/s × 0.131 s/km].
- **It is a bias of unpredictable sign.** One 450 km satellite at 6–7 d was 24–35 km off with about 3 km of scatter, using SGP4 elements its authors fitted to a GPS orbit, not public sets ([measured], [Aida and Kirschner 2013][aida]); another's error at about 12, 24 and 36 d had signs −, +, − ([measured], one satellite, [Kovář et al. 2022][kovar]).
- **The fit looks backwards.** A set is generally better before its epoch than after, and the catalogue is extracted roughly every eight hours ([measured]; [documentation]; [review][opa-kinds]).

Conversions are [derived] ([output][opa-conv]): seconds = along-track error ÷ orbital speed, or station displacement along the ground track ÷ sub-satellite speed. Rates are [modelled] ([Table 2b][calc-out] overhead, Table 4 nearest 30°); 145.9 MHz at 30° is [derived: × 145.9 ÷ 435.1].

| Orbit example | s per km along-track | s per km of station position | Hz per second of δt, 435.1 MHz: overhead / 30° | 145.9 MHz: overhead / 30° |
| --- | ---: | ---: | ---: | ---: |
| 400 km, 51.6° | 0.130 | 0.139 | 185 / 101 | 62 / 34 |
| 500 km, 97.4° | 0.131 | 0.142 | 159 / 83 | 53 / 28 |
| 600 km, 97.8° | 0.132 | — | 129 / 71 | 43 / 24 |
| 800 km, 98.6° | 0.134 | 0.151 | 92 / 51 | 31 / 17 |
| 1,175 × 1,510 km (RS-44-like), at perigee | 0.138 at 1,200 km | — | 56 / 25 | 19 / 8.2 |
| 1,450 km (AO-7-like) | 0.140 | 0.172 | 43 / 25 | 14 / 8.3 |

So 7.5 km ≈ 1 s within 5 % from 300 to 1,500 km ([review][opa-km]). The residual is largest at closest approach and vanishes toward the horizon. Inside one word it is close to a constant carrier offset plus a drift: 16 Hz and 0.20 Hz/s per 0.1 s on the 500 km overhead pass, 5.3 Hz and 0.025 Hz/s on an RS-44-like 87° pass ([modelled], [README][calc]; [note 10][n10]).

## Timing error by altitude and element age

Seconds, from the [planning ranges][opa-ranges] ([review inference]). † marks kilometres converted here at 0.137 s/km (700 km and above) or 0.131 s/km (450–600 km) [derived].

| Age | ≥700 km: moderate | severe | 450–600 km: moderate | severe | worst | <400 km: moderate | severe to worst |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | 0.04–0.14 | 0.3–0.4 | 0.07–0.2 | 0.4–0.65 | ≥0.9 † | 0.26–1.3 | — |
| 6 h | 0.07–0.2 | 0.27–0.55 † | about 0.13 | about 0.4 | — | no figure | no figure |
| 1 d | 0.15–0.35 | about 0.5 | 0.25–0.65 | 0.65–2 | 1.3–5.2 † (storm day) | 1.3–3.9 | 4–21 |
| 3 d | 0.35–0.75 | about 1.4 | 0.7–3.3 | 3.3–8 | >13 † (storm) | 2.6–9 at 2 d | hundreds of km at 2 d |
| 7 d | 0.8–1.6 | about 3 | 2–5 | 10–13 | ≥39 † | about 13 | minutes |
| 14 d | 1.5–3 | about 6 | 2–8 | 13–33 | — | not meaningful | may have re-entered |
| 30 d | 3.2–6.3 | about 12 | 10–16 | 40–85 | minutes | not meaningful | may have re-entered |

Above 700 km the review's worst cases are a wrong object, a stale set, or 7 km (about 1 s) at epoch.

What stands behind the cells ([evidence table][opa-table]):

| Cells | Evidence | Kind |
| --- | --- | --- |
| ≥700 km, epoch and 6 h | 16 laser-ranged satellites: 14 at 0.28–0.91 km (1σ), two at 1.5 and 2.9 km ([Flohrer et al.][flohrer]); 4 laser-ranged satellites at 0.8 ± 0.3 km ([Levit and Marshall 2011][levit]); 9 radar objects at 0.68–1.29 km. The 6 h row adds 0.4–0.8 km | [measured]; 6 h derived |
| ≥700 km, 1–30 d, moderate | One growth rate, about 1.5 km/day, from those 4 satellites (800 to 19,120 km); the lower end assumes half. At 30 d the SGP4 error was 3 to 50 times (average 15 times) that of the authors' fitted numerical orbit, which reached about 3 km, so individual satellites differ by an order of magnitude | Derived from [measured] |
| ≥700 km, severe | 0.8 km plus twice that growth: an assumption; no severe case is established | Assumed |
| 450–600 km, 0–7 d | 501 Starlink satellites at 540–560 km, 24,641 pairs against later sets, April 2026: medians 0.94 km at 6 h, 2.6–4.5 at 1 d, 5.6–25 at 3 d, 16–102 at 7 d by type ([Jankovic][jankovic]). One Planet satellite against ranging: 1.45 km RMS within 24 h ([Foster et al. 2015][foster]). One 450 km satellite with GPS: 5.0–7.8 km at 2–3 d, 24–35 at 6–7 d, with SGP4 elements fitted by the authors to the GPS orbit, not public sets ([Aida and Kirschner][aida]) | [measured] against a proxy; [measured], one satellite each |
| 450–600 km, 14 and 30 d | One 1U CubeSat with GPS at 520 km near solar minimum: 10–25 km at 12 d, 75–120 km at 24–36 d ([Kovář et al.][kovar]); Starlink fits extended past their 7-day range. Orders of magnitude only | [measured], one satellite; extrapolated |
| 450–600 km, worst | 7.1 km at epoch: one Orbcomm satellite, one pass, suspected manoeuvre ([Khairallah and Kassas 2024][khairallah]); storm arithmetic below | [measured]; [derived] |
| <400 km, 0–2 d | 10 ISS-deployed CubeSats, 634 sets, September 2014: quartiles 2.0 and 10.6 km at epoch, 10–30 km (1σ) at 1 d, 20–70 at 2 d ([Riesing 2015][riesing], abstract only) | [measured] |
| <400 km, severe; 7 d | Drag term × an assumed density error; one second-hand figure of about 100 km in a week | [derived]; second-hand |

The same ranges in hertz, one-way, as overhead / 30° pass [derived: seconds × the example orbit's rates]. Beyond about 30 s the product overstates the residual and is omitted.

| Band (example orbit) | Age | Moderate, 435.1 MHz | Moderate, 145.9 MHz | Severe, 435.1 MHz | Severe, 145.9 MHz |
| --- | --- | --- | --- | --- | --- |
| ≥700 km (800 km) | 0 | 3.7–13 / 2.0–7.2 | 1.2–4.3 / 0.7–2.4 | 28–37 / 15–20 | 9.2–12 / 5.1–6.9 |
| | 6 h | 6.4–18 / 3.6–10 | 2.2–6.2 / 1.2–3.4 | 25–50 / 14–28 | 8.3–17 / 4.6–9.4 |
| | 1 d | 14–32 / 7.7–18 | 4.6–11 / 2.6–6.0 | 46 / 26 | 15 / 8.6 |
| | 3 d | 32–69 / 18–38 | 11–23 / 6.0–13 | 128 / 72 | 43 / 24 |
| | 7 d | 73–147 / 41–82 | 25–49 / 14–27 | 275 / 153 | 92 / 51 |
| | 14 d | 138–275 / 77–153 | 46–92 / 26–51 | 550 / 307 | 185 / 103 |
| | 30 d | 293–578 / 164–322 | 98–194 / 55–108 | 1,100 / 613 | 369 / 206 |
| 450–600 km (500 km) | 0 | 11–32 / 5.8–17 | 3.7–11 / 1.9–5.6 | 64–103 / 33–54 | 21–35 / 11–18 |
| | 6 h | 21 / 11 | 6.9 / 3.6 | 64 / 33 | 21 / 11 |
| | 1 d | 40–103 / 21–54 | 13–35 / 6.9–18 | 103–318 / 54–166 | 35–107 / 18–56 |
| | 3 d | 111–525 / 58–273 | 37–176 / 19–92 | 525–1,270 / 273–662 | 176–427 / 92–222 |
| | 7 d | 318–796 / 166–414 | 107–267 / 56–139 | 1,590–2,070 / 828–1,080 | 534–694 / 278–361 |
| | 14 d | 318–1,270 / 166–662 | 107–427 / 56–222 | 2,070–5,250 / 1,080–2,730 | 694–1,760 / 361–916 |
| | 30 d | 1,590–2,550 / 828–1,320 | 534–854 / 278–444 | kilohertz | kilohertz |
| <400 km (400 km) | 0 | 48–241 / 26–131 | 16–81 / 8.8–44 | — | — |
| | 1 d | 241–723 / 131–393 | 81–242 / 44–132 | 742–3,890 / 403–2,110 | 249–1,310 / 135–709 |
| | 2 d | 482–1,670 / 262–906 | 162–560 / 88–304 | — | — |
| | 7 d | 2,410 / 1,310 | 808 / 439 | — | — |

For 1,450 km multiply the first block by 0.47; for 600 km the second by 0.81 [derived: 43.1 ÷ 91.7; 129.0 ÷ 159.2].

Three other kinds of measurement give the same scale:

- **Laser-ranging time bias**, the shift stations share to fit observed ranges: −1 to +28 ms for well-tracked geodetic satellites and +2,371 ms for an old prediction set in one 2002 listing ([measured], about a dozen entries, [Wood and Gurtner 2002][wood]); −1.95 to +1.90 s over 52 passes of one poorly tracked 300 × 1,500 km satellite predicted from two-line elements, median magnitude 0.19 s ([measured], [Kim et al. 2015][kim]; [review][ref-slr]).
- **One-parameter Doppler fits.** An 840 km CubeSat needed 2 s with elements three weeks old and 7 s at four months ([measured], one satellite, one station, [Oda et al. 2008][oda]): about 0.1 and 0.06 s/day [derived: 2 ÷ 21; 7 ÷ 120]. A new CubeSat needed 4 s on one pass ([operator report], [Estévez 2019][estevez-strf]); an Orbcomm satellite −0.90 s for a 7.1 km error ([measured], one pass, [Hayek et al.][hayek]; [review][ref-doppler]).
- **Set-to-set differences.** A 420 km satellite's elements six days and nine hours old needed 7.38 s ([modelled], one satellite, one pass). Consecutive 2017 sets of several amateur satellites imply 0.011–0.11 s per day, sometimes 1.1 ([measured]; [derived]; [review][prac-shift]).

## CubeSat or large satellite, quiet or active Sun

- **Area-to-mass.** In one 550 km shell two Starlink types' median errors at 7 d were 15.7 and 101.7 km ([measured] against a proxy, [Jankovic][jankovic]). The amateur sets' own drag term spans 0.05–4.8 km/day² among 42 objects at 450–600 km and 23–159 among 5 below 350 km; for AO-7, RS-44 and FO-29 it is below 0.02 ([derived] from one snapshot, [output][opa-ages]).
- **CubeSats.** Ten ISS-deployed CubeSats had a median error of 4.5 km for the newest set; they changed attitude on purpose, so a passive amateur CubeSat may do better ([measured], [Riesing 2015][riesing]; [review inference]). One nanosatellite's elements were good to a few kilometres, spreading to about 10 km at five days ([measured], [Kahr et al. 2013][kahr], abstract only).
- **Solar activity.** From a GPS orbit and a numerical propagator, one 450 km satellite was 12–18 km off at 6–7 d at a solar flux (F10.7) near 150 and 1.4 km near 70 ([measured], one satellite, [Aida and Kirschner][aida]). A high-fidelity model started from one public set beat SGP4 on only 25–35 % of 24,641 pairs ([measured] against a proxy; [review][opa-drag]).

## Space weather

Storms are the failure that element age does not announce ([review][opa-storms]).

- **May 2024.** Modelled density at 400 km rose up to sixfold in 12 hours; one satellite's decay rose from about 38 to about 180 m/day; three-day forecasts of the geomagnetic index missed the onset by 100–300 units; nearly half of active low-orbit satellites manoeuvred ([modelled] density, otherwise [measured], [Parker and Linares 2024][parker]). The unmodelled 142 m/day becomes 0.33 s after half a storm day, 1.3 s after one and 5.3 s after two, then 5.3 s per day until a post-storm set is used ([derived], 510 km assumed, [output][opa-conv]). A two- to fourfold rise in element-set error is known only second-hand.
- **February 2022.** A minor storm cost 38 of 49 new Starlink satellites; density rose 50–125 % at 200–400 km in a physics-based model and at most about 20 % in the empirical one used beforehand ([measured] loss, [modelled] density, [Fang et al. 2022][fang]). The review reads the roughly fivefold spread between models as the finding.
- **October 2024.** One re-entering Starlink satellite's decay went from 1.82 to 128.5 km/day; it re-entered 10 days before the prediction ([measured], four satellites, [Oliveira et al. 2024][oliveira], preprint).
- **How fast prediction degrades.** The surveillance network itself predicts drag only about three days ahead ([documentation], [NOAA SWPC][swpc-drag]).
- **Solar cycle.** Cycle 25's smoothed sunspot number peaked at 160.9 in October 2024; November 2026 was 67.0, and monthly F10.7 in 2026 ran from 105 to 151 sfu ([measured], [NOAA SWPC][swpc-idx], [output][opa-solar]). The October 2003 storms came about two years after their cycle's maximum, so severe storms remain plausible through 2027 ([review inference], [review][opa-cycle]).

## How old the elements are, and how they fail

- **Age at the source.** [CelesTrak's amateur group][celestrak-amateur] at 00:07 UTC on 18 December 2026 held 97 objects whose newest sets were 3.2 h old at least, 11.5 h at the median, 20.0 h at the 90th percentile and 61.8 h at most (AO-10); six were older than 24 h ([measured], one snapshot, [output][opa-ages]).
- **Age at use** adds the refresh interval: 0.5–2 days with a daily fetch, up to 7–8 days with a weekly bulletin ([derived], [review][opa-sources]). AMSAT calls weekly adequate for most amateur satellites and daily for the ISS ([documentation], [AMSAT][amsat-keps]). No operator-derived elements are listed for amateur satellites apart from the two crewed stations ([documentation], [review][opa-sources]).
- **Stale and wrong sets.** One object's public elements ranged from under 1 km to several hundred km over a few months ([measured], one satellite, [Foster et al.][foster]). For manoeuvring objects age does not predict error: 279 objects were 25 km RMS or more from operator-derived sets ([measured], [Kelso 2025][kelso2025]). Most amateur satellites cannot manoeuvre; the ISS can, and 1 cm/s along the track is 2.6 km/day ([derived], [review][opa-man]).
- **New launches.** After five rideshare launches of 29–131 passengers, public elements appeared 9–29 days later and many passengers stayed unidentified ([measured], [Kelso 2025][kelso2025]). AMSAT describes 5–10 days of tracking before objects separate enough to match by Doppler ([documentation], [AMSAT][amsat-confusion]). After a July 2026 launch five CubeSats and an unknown object shared one identical set, and one pass was first reported about five minutes from prediction and then attributed to a different vehicle ([operator report], [Libre Space thread][libre-t17]). Two CubeSats were swapped in 2014 ([operator report], [AMSAT-UK][amsat-uk-ids]). The wrong object can be tens of seconds to minutes away ([review inference]; [review][opa-new]).
- **Low orbits end.** 29 of the 97 objects have a perigee below 450 km ([measured], [output][opa-ages]). Of objects unidentified in February 2025, 227 had decayed unidentified, among them 34 of 37 ISS-deployed CubeSats ([measured], [review][opa-low]).

Formats are a further failure mode, left to [note 85][n85]. Five-digit catalogue numbers ran out on 11 July 2026; three amateur-group objects already carry six-digit numbers, for which CelesTrak serves no two-line sets ([documentation]; [measured]; [review][opa-formats]). A parser that reads such a number as 0, or runs an ephemeris-type-4 set through ordinary SGP4, yields the wrong satellite or none: an unbounded timing error ([review inference]; [software review][sds-formats]).

## Higher orbits

Drag is absent, so growth is slow; the starting error is larger and the sources disagree ([review][opa-high]).

- **IO-117 (5,832 × 5,854 km)**: of the order of 1–5 km for weeks ([review inference]); a second is worth 3.9 Hz at 435.1 MHz ([modelled], [Table 2b][calc-out]).
- **AO-10 (4,160 × 35,287 km)**: such orbits show 3.9 km along-track in a self-consistency test of 371 objects ([modelled]) and 20.6 km for one satellite ([measured]; both [Flohrer et al.][flohrer]), and about 35 km for 8 objects ([measured], [Früh and Schildknecht 2010][frueh]).
- **Geostationary.** Sources differ by two orders of magnitude: 0.43 km along-track (self-consistency of 878 objects, [modelled]); 2–4 km at epoch ([modelled], [Vallado et al. 2013][vallado2013]); 1.0–22.9 km for 10 uncontrolled objects against optical orbits ([measured], [Flohrer et al.][flohrer]); 20–30 km for 14 objects ([measured], Früh and Schildknecht); 23–67 km RMS for 16 station-kept Intelsat satellites in 1999 ([measured], [Chan and Navarro 2001][chan]). The review takes the optical validation as most relevant and opened nothing newer than 2013 with independent truth.
- **QO-100.** No measurement of its element accuracy was found. The public set gives an inclination of 0.019°, an amateur orbit determination in 2022 0.10–0.33° ([measured], one observer, [Estévez 2022][estevez-qo100]); nothing reconciles them. The review expects tens of hertz of open-loop residual over both legs, changing at under 0.01 Hz/s ([review inference]): not a pass-timing error.

## Everything else that looks like timing error

Ranked by size. Hertz are seconds × 159 Hz/s (500 km overhead, 435.1 MHz) [derived] unless a review's own figure is quoted; multiply by 0.27 for 1,450 km and 0.34 for 145.9 MHz. Element rows are bold.

| Cause | Seconds | Hz at 435.1 MHz | Evidence |
| --- | --- | --- | --- |
| Wrong object after a shared launch; mis-parsed set | Tens of seconds to minutes | Kilohertz; 1.4 kHz RMS for one wrong object at 437 MHz | [review inference]; [measured], one case ([review][prac-cases]) |
| **Elements a week old, 450–600 km** | 2–5; severe 10–13 | 318–796; 1,590–2,070 | Tables above |
| Computer clock free-running | 0.86 per day at 10 ppm; 0.66 over a 32,768 s poll gap at 20 ppm | 137; 105 | [derived]; no clock measured ([orbit][opa-observer], [station][stn-clock]) |
| SGP4's output frame (TEME) taken as J2000 | Up to 5.4 if along the track; mostly across it for polar orbits | Up to 860 | [derived] ([review][opa-frames]) |
| Station latitude used as geocentric (spherical Earth; 23.9 km at 45°) | 1.8–4.1 equivalent [derived: Hz ÷ that pass's rate] | 82–324 (review's own: 1,450 km at 21° to 400 km overhead) | [derived] ([review][sds-shortcuts]) |
| Time-tag bias in published Doppler recordings | About 1 (one station, abstract); 0–8 per recording (one station, [Sharma and Cutler 2018][sharma]) | 159; up to 1,270 | [measured] ([review][ref-timing]) |
| Clock only "within a second": GPS sentences without a pulse; default stand-alone Windows; one mishandled leap second | About 1 | 159 | [documentation]; [derived] ([station][stn-clock], [orbit][opa-frames]) |
| **Elements under a day old** | 0.07–0.65 at 450–600 km; 0.04–0.35 above 700 km | 11–103; 3.7–32 at 800 km | Tables above |
| Six-character locator, cell centre | 0.46–0.73 worst; 0.27–0.43 RMS [derived: 1.9–3.0 km × 0.142] | 73–116 | [derived] ([review][opa-observer]) |
| Range rate differenced over 1 s; prediction held 1 s | 0.5; up to 1 | 10–90; 20–180 (review's own) | [derived] ([review][sds-shortcuts]) |
| Internet NTP | 0.005–0.1 ([NTP FAQ][ntpfaq]); ±0.03 typical, ±0.1 worst ([GPSD][gpsd-howto]); about 0.001 ([NIST][novick-nist], abstract only) | 0.2–16 | [documentation]; [measured] on controlled networks ([review][stn-clock]) |
| Uncalibrated audio and command latency | 0.035–0.06 each way; 0.2 with large buffers | 5.6–9.6; 32 | [review inference], none measured ([audio][stn-audio], [commands][stn-cmd]) |
| Apparent instead of mean sidereal time | Up to 0.069 | Up to 11; 0.56–8.5 simulated | [derived] ([orbit][opa-frames], [software][sds-shortcuts]) |
| Eight-character locator | 0.046–0.074 | 7.3–12 | [derived] ([review][opa-observer]) |
| UT1−UTC ignored | Up to 0.0066 at today's 0.1 s; 0.059 at 0.9 s | 1.1 and 9.4; 0.05–0.74 and 0.44–6.7 simulated | [derived]; [standard], [IERS][iers-d] ([orbit][opa-frames], [software][sds-shortcuts]) |
| Light time neglected | 0.0014–0.015 | 0.19–0.26 (review's own) | [modelled], [README][calc]; [derived] ([review][sds-shortcuts]) |
| GNSS fix, ten-character locator, pulse-per-second clock, polar motion | 0.003 or less | 0.5 or less | [derived]; [documentation] ([orbit][opa-observer], [station][stn-clock]) |

- **Only the element part is common to all stations.** One δt applies worldwide and holds for hours ([modelled], [review][prac-shift]). Clock, position and latency are each station's own and add as times before the rate multiplies them ([review][stn-clock]). A Doppler curve alone cannot separate a clock error from an along-track error ([review inference]; [software][sds-time], [refinement][ref-timing]).
- **Network time.** The three NTP statements span two orders of magnitude, and the lowest is an abstract about controlled networks; the orbit review left network time unquantified. Microsoft states 1 s, 50 ms or 1 ms for Windows 10 and later under stated conditions ([documentation], [Microsoft][ms-boundary]); a stand-alone machine's defaults poll every 1,024 to 32,768 s and set the clock directly once it is more than 1 s off ([documentation], [review][stn-clock]). No measurement on consumer links was found.
- **What programs ask.** SatPC32's manual and the [WSJT-X guide][wsjtx] ask for one second ([documentation]); the software review derives 8–75 ms for a 1.5 Hz budget at 435 MHz ([derived], [review][sds-time]).
- **Figures differ by geometry.** A six-character locator is 73–115 Hz at 435.6 MHz in the orbit review (3.3–5.2 km along the track, 500 km), 28–112 Hz in the station review (4.0 km at 45°, 1,500 to 400 km; [section][stn-pos]) and 19–65 Hz for 5 km north in the software review. Direction matters: 1 km north is 21.8 Hz and 1 km east 4.8 Hz on the near-polar 500 km example ([modelled], [Table 4][calc-out]). For sidereal time and UT1−UTC the orbit review gives upper bounds with the whole displacement along the track; the software review simulates passes from 45° N and gets less.
- **Earth orientation later.** The orbit review cites a 2026 resolution making UTC continuous from 20 May 2027, with |UT1−UTC| allowed to reach 3,600 s ([standard], [BIPM][bipm-2026]); the software review cites the 2022 decision to enlarge the tolerance in or before 2035 ([standard], [BIPM][bipm-2022]). They agree that 0.9 s is not a permanent bound and differ on the date.
- **Stepped tuning** is a self-inflicted error of the same form, treated in [note 60][n60].

## The SatPC32 FAQ against the measured growth

The [SatPC32 FAQ][satpc32-faq] says one second of clock error changes its results more than four weeks of element age ([documentation]). That needs growth under 0.036 s/day [derived: 1 s ÷ 28 d]. Against it:

- Estévez's set-to-set range gives 0.3–3 s in four weeks, and his 420 km example 7.38 s in under a week ([derived] from [measured]; [review][prac-disagree]).
- The planning ranges at 30 days are 3.2–6.3 s above 700 km and 10–16 s at 450–600 km.
- The 840 km CubeSat above averaged about 0.06 s/day over four months.

The practice review concludes that the FAQ fits high, low-drag satellites and fails for low ones ([review inference]). The orbit review's figures put even a typical high satellite above one second at four weeks. The FAQ itself advises new elements every one to two weeks ([documentation], [review][prac-satpc32]).

## No study tests the satellites in question

No study compares the public elements of AO-7, RS-44, FO-29, XW-3 or QO-100 with an independent precise orbit ([review][opa-gaps]). The ranges above 700 km rest on four laser-ranged satellites and a validation set of sixteen, none an amateur satellite. The nearest evidence is indirect: the 840 km CubeSat's Doppler fits, the 2017 set-to-set differences, and one snapshot's low drag terms. The one published measurement on RS-44, a beacon wandering 200–350 Hz under computer correction on two passes, would need about 9 s of timing error; the practice review thinks oscillator drift as likely ([measured], two passes; [review inference]; [review][prac-meas]). Oscillators are in [note 30][n30].

## What this implies for hours and days ahead

Element age runs from the epoch, not the download: a set fetched at the last moment is already 3–62 hours old, so "hours ahead" starts near the 6 h and 1 d rows.

| δt stays under | 700 km and above | 450–600 km | Below 400 km |
| --- | --- | --- | --- |
| 0.1 s | Near epoch only; the moderate range straddles it from epoch | Not as a bound at any age: the median was 0.12–0.15 s at 4–6 h [derived: 0.94 and 1.11 km × 0.131] | No |
| 0.3 s | Moderate to 6 h, straddled at 1 d; severe reaches it at epoch | Moderate to 6 h, straddled at 1 d; severe exceeds it at epoch | Lower quartile at epoch only |
| 1 s | Moderate to 3 d, straddled at 7 d; severe to 1 d | Moderate to 1 d, straddled at 3 d; severe to 6 h; one storm day adds about 1.3 s | Straddled at epoch |
| 3 s | Moderate to 14 d; severe to 3 d, reached at 7 d | Moderate to 1 d, straddled at 3 and 7 d; severe to 1 d | At epoch; straddled at 1 d |

At 435.1 MHz overhead those bounds are 9.2, 28, 92 and 275 Hz at 800 km; 4.3, 13, 43 and 129 Hz at 1,450 km; 16, 48, 159 and 478 Hz at 500 km [derived]. A 30° pass gives about half, 145.9 MHz a third.

- The table is [review inference] from other satellites, with an assumed severe column above 700 km and one-satellite rows at 14 and 30 days. It is evidence with limits, not a guarantee.
- It covers the elements alone, for a correctly identified, non-manoeuvring object with no storm between epoch and pass. A clock known only to a second, or a six-character locator, matches or exceeds a fresh set's error.
- For scale in the modem's terms ([repository context][ctx], [documentation]): the ordinary carrier-offset search reaches ±31.25 Hz, the guarded coded-MFSK window ±593.75 Hz, the Tuned RX error presets are ±15, ±30 and ±100 Hz, and the Auto drift allowance for an IC-7100 pair is 1.8 Hz/s at 450 MHz. One second of δt on a 500 km overhead pass leaves 159 Hz and 2.0 Hz/s ([modelled]).
- Keeping the one-way residual under one 6.25 Hz spacing on an overhead pass needs δt under 40 ms at 435.6 MHz and 119 ms at 145.9 MHz at 500 km, or 150 and 449 ms at 1,450 km ([derived], [output][opa-conv]). At 500 km the moderate range at epoch already exceeds the 435.6 MHz figure; at 1,450 km it stays under 150 ms only near epoch.

## What this note does not establish

- **Accuracy for the actual satellites.** Every seconds figure is transferred from other objects.
- **A severe or worst case above 700 km**, or growth there beyond one rate from four satellites, one of them at 19,120 km.
- **Errors at 14 and 30 days at 450–600 km**, beyond one CubeSat at solar minimum and extrapolated fits.
- **How long amateur satellites go without a new set.** One snapshot gives ages at one moment.
- **Density-model accuracy.** The 15 % behind the drag arithmetic is an illustration, and the storm multiplier on element error is second-hand.
- **Growth of laser-ranging time bias with prediction age** (journal paper not accessible).
- **Measured clock accuracy on consumer networks, and measured audio and command latency** of any radio.
- **QO-100 element accuracy**, and whether type-4 sets are publicly distributed.
- **Unread sources.** Riesing 2015 and Kahr et al. 2013 were read as abstracts; Jankovic and Oliveira et al. are preprints; the reviews' searches were cut short, so a source not found is not evidence that none exists.
- **This note opened no source.** Its hertz tables multiply inferred ranges by theoretical peak rates: one-way values at closest approach for round-number orbits.

## Open questions

1. What is the timing error of public elements for RS-44, AO-7, FO-29 and XW-3 at ages of hours to weeks, measured against a beacon with a calibrated clock?
2. Does a time bias measured on one pass predict the next, and for how long by altitude and space weather? The reviews infer it; no opened source tests it.
3. Can a station separate its own clock, position and latency from the element error at all?
4. How large is the storm-time error for objects with the amateur CubeSats' drag terms, and how late do post-storm sets arrive?
5. What clock accuracy do ordinary computers reach on consumer networks, and what bound do they report?
6. How long do amateur satellites go between public sets, from the catalogue's history?

[brief]: reviews/research-brief.md
[opa]: reviews/review-orbit-prediction-accuracy.md
[opa-kinds]: reviews/review-orbit-prediction-accuracy.md#1-what-a-public-element-set-is-and-what-accuracy-means-here
[opa-table]: reviews/review-orbit-prediction-accuracy.md#21-evidence-table
[opa-km]: reviews/review-orbit-prediction-accuracy.md#22-from-kilometres-to-seconds
[opa-ranges]: reviews/review-orbit-prediction-accuracy.md#23-planning-ranges-against-element-age
[opa-drag]: reviews/review-orbit-prediction-accuracy.md#31-the-drag-term-and-the-density-forecast
[opa-storms]: reviews/review-orbit-prediction-accuracy.md#32-geomagnetic-storms
[opa-cycle]: reviews/review-orbit-prediction-accuracy.md#33-solar-cycle-25-through-2026
[opa-low]: reviews/review-orbit-prediction-accuracy.md#34-low-decaying-cubesats-and-the-re-entry-phase
[opa-man]: reviews/review-orbit-prediction-accuracy.md#35-manoeuvres
[opa-sources]: reviews/review-orbit-prediction-accuracy.md#4-element-sources-and-cadence
[opa-new]: reviews/review-orbit-prediction-accuracy.md#5-newly-launched-satellites-delay-misidentification-cross-tagging
[opa-formats]: reviews/review-orbit-prediction-accuracy.md#6-formats-and-their-limits
[opa-frames]: reviews/review-orbit-prediction-accuracy.md#7-frames-and-time
[opa-observer]: reviews/review-orbit-prediction-accuracy.md#8-the-observer-side
[opa-high]: reviews/review-orbit-prediction-accuracy.md#9-higher-orbits
[opa-gaps]: reviews/review-orbit-prediction-accuracy.md#what-this-review-could-not-establish
[opa-conv]: reviews/scripts/review-orbit-prediction-accuracy-conversions.out.txt
[opa-ages]: reviews/scripts/review-orbit-prediction-accuracy-element-ages.out.txt
[opa-solar]: reviews/scripts/review-orbit-prediction-accuracy-solar-indices.out.txt
[sds]: reviews/review-software-and-data-sources.md
[sds-shortcuts]: reviews/review-software-and-data-sources.md#sizes-of-the-error-from-each-shortcut
[sds-formats]: reviews/review-software-and-data-sources.md#5-formats-the-catalogue-number-change-and-safe-parsing
[sds-time]: reviews/review-software-and-data-sources.md#12-time-knowing-and-showing-the-quality-of-utc
[stn]: reviews/review-ic7100-and-station-hardware.md
[stn-audio]: reviews/review-ic7100-and-station-hardware.md#6-audio-path-and-sample-clocks
[stn-cmd]: reviews/review-ic7100-and-station-hardware.md#7-command-timing-and-stepped-tuning
[stn-clock]: reviews/review-ic7100-and-station-hardware.md#8-station-clock
[stn-pos]: reviews/review-ic7100-and-station-hardware.md#9-station-position
[ref]: reviews/review-orbit-refinement-from-measurements.md
[ref-doppler]: reviews/review-orbit-refinement-from-measurements.md#2-single-station-doppler-work-in-the-cubesat-era
[ref-slr]: reviews/review-orbit-refinement-from-measurements.md#3-the-laser-ranging-time-bias
[ref-timing]: reviews/review-orbit-refinement-from-measurements.md#56-station-timing
[prac]: reviews/review-doppler-compensation-practice.md
[prac-satpc32]: reviews/review-doppler-compensation-practice.md#21-satpc32
[prac-meas]: reviews/review-doppler-compensation-practice.md#61-measurements-found
[prac-shift]: reviews/review-doppler-compensation-practice.md#62-the-time-shift-model-and-element-age
[prac-cases]: reviews/review-doppler-compensation-practice.md#63-moderate-severe-and-worst-case
[prac-disagree]: reviews/review-doppler-compensation-practice.md#64-disagreement-between-sources
[ctx]: reviews/review-matrix-modem-repository-context.md
[calc]: calc/README.md
[calc-out]: calc/doppler_pass_kinematics.out.txt
[n10]: 10-doppler-over-a-pass.md
[n30]: 30-satellites-and-transponders.md
[n60]: 60-station-radio-clock-and-control.md
[n65]: 65-receiving-under-residual-doppler.md
[n70]: 70-compensation-routes-against-the-evidence.md
[n80]: 80-situations-moderate-to-worst.md
[n85]: 85-satellite-tab-data-and-software.md
[flohrer]: https://conference.sdo.esoc.esa.int/proceedings/sdc5/paper/111/SDC5-paper111.pdf
[levit]: https://arxiv.org/abs/1002.2277
[aida]: https://conference.sdo.esoc.esa.int/proceedings/sdc6/paper/41/SDC6-paper41.pdf
[vallado2013]: https://conference.sdo.esoc.esa.int/proceedings/sdc6/paper/153/SDC6-paper153.pdf
[riesing]: https://digitalcommons.usu.edu/smallsat/2015/all2015/58
[kahr]: https://elib.dlr.de/87387/
[foster]: https://arxiv.org/abs/1509.03270
[kovar]: https://pmc.ncbi.nlm.nih.gov/articles/PMC9030488
[khairallah]: https://people.engineering.osu.edu/media/document/2024-04-15/kassas_ephemeris_tracking_and_error_propagation_analysis_of_leo_satellites_with_application_to_opportunistic_navigation.pdf
[jankovic]: https://arxiv.org/abs/2605.19850
[fang]: https://repository.library.noaa.gov/view/noaa/53091
[parker]: https://arxiv.org/abs/2406.08617
[oliveira]: https://arxiv.org/abs/2411.01654
[swpc-idx]: https://services.swpc.noaa.gov/json/solar-cycle/observed-solar-cycle-indices.json
[swpc-drag]: https://www.spaceweather.gov/impacts/satellite-drag
[celestrak-amateur]: https://celestrak.org/NORAD/elements/gp.php?GROUP=amateur&FORMAT=csv
[kelso2025]: https://celestrak.org/publications/SDA-TAP-Lab/2025/
[amsat-keps]: https://www.amsat.org/keplerian-elements-res
[amsat-confusion]: https://www.amsat.org/?p=20649
[libre-t17]: https://community.libre.space/t/transporter-17-rideshare-vsfb-slc-4e-2026-07-07-07-10-utc/14950?page=7
[amsat-uk-ids]: https://amsat-uk.org/2014/03/08/satellite-object-ids/
[chan]: https://conference.sdo.esoc.esa.int/proceedings/sdc3/paper/17/SDC3-paper17.pdf
[frueh]: https://ccd.aiub.unibe.ch/publist/data/2010/artproc/CF_ASC2010.pdf
[estevez-qo100]: https://destevez.net/?p=12492
[bipm-2026]: https://www.bipm.org/en/cgpm-2026/resolution-5
[bipm-2022]: https://www.bipm.org/en/cgpm-2022/resolution-4
[iers-d]: https://datacenter.iers.org/data/latestVersion/bulletinD.txt
[ntpfaq]: https://www.ntp.org/ntpfaq/ntp-s-algo/
[gpsd-howto]: https://gpsd.gitlab.io/gpsd/gpsd-time-service-howto.html
[novick-nist]: https://www.nist.gov/publications/practical-limitations-ntp-time-transfer
[ms-boundary]: https://learn.microsoft.com/en-us/windows-server/networking/windows-time-service/support-boundary
[wsjtx]: https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.6.1.html
[satpc32-faq]: http://www.dk1tb.de/FAQ_e.htm
[wood]: https://ilrs.gsfc.nasa.gov/lw13/docs/papers/auto_wood_1m.pdf
[kim]: https://ilrs.gsfc.nasa.gov/2015_Technical_Workshop/docs/papers/P4.1_KimYoungRok_paper.pdf
[oda]: https://www.jstage.jst.go.jp/article/stj/7/0/7_0_33/_article/-char/en
[estevez-strf]: https://destevez.net/2019/01/an-strf-crash-course/
[hayek]: https://people.engineering.osu.edu/sites/default/files/2023-10/Kassas_Ephemeris_error_modeling_in_opportunistic_LEO_satellite_tracking_with_pseudorange_and_Doppler_measurements.pdf
[sharma]: https://arxiv.org/abs/1803.00650
