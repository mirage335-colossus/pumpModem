# Review: accuracy of public orbit predictions (TLE / GP data with SGP4) for amateur-radio satellites

17 December 2026 (data snapshots taken 2026-12-18 00:07 UTC). Scope: how well
position, velocity and above all pass timing of amateur-radio satellites can be
predicted from public element sets 0 h to 30 d after the element epoch, and what
makes the prediction fail. Method: 23 web searches (the session's shared search
budget then ran out, so later sources were reached by direct URL and Crossref
look-ups), about 90 page fetches, about 20 papers read in the relevant part.
PDFs were read as extracted text or page images; most HTML pages were read
through the fetch tool's summariser, so "opened" below means the relevant part
was read that way, not that every page was read verbatim. Three small scripts
in `scripts/` reproduce the derived numbers and record two data snapshots.

Evidence labels follow the shared brief. Unit counts are given where they
matter. "Along-track" and "in-track" are used interchangeably.

## Summary of the most important findings

1. **The error is almost entirely along the track, and it is a timing error.**
   Every study opened agrees that the along-track component dominates and that
   radial and cross-track errors stay near 0.1 to 1 km even after a week
   [measured] (Flohrer et al. 2009, 8,454 LEO objects; Jankovic 2026, 501
   Starlink satellites; Aida & Kirschner 2013, one satellite). One kilometre
   along-track is 0.13 s of pass timing at 400 to 600 km and 0.14 s at 1,450 km
   [derived]. On an overhead pass at 500 km that 0.13 s moves the Doppler
   curve by at most about 20 Hz at 435.6 MHz and 7 Hz at 145.9 MHz (one way,
   at closest approach) [derived].
2. **At the element epoch, about 1 km is typical for a well-tracked LEO
   object, but not for every amateur satellite.** Typical figures are 0.3 to
   0.9 km (1σ, ±12 h around epoch, 14 of 16 laser-ranged satellites) [measured],
   0.8 ± 0.3 km (4 satellites) [measured], and a median of 1.1 km at 4 to 5 h
   for Starlink [measured against a proxy]. ISS-deployed CubeSats in 2014
   showed a median of 4.5 km with a third quartile of 10.6 km (10 satellites,
   634 element sets) [measured]. One Orbcomm satellite's newest set was 7.1 km
   off (one pass), which its authors call uncommon and attribute to a possible
   manoeuvre [measured].
3. **Growth with age depends on altitude far more than on anything else.**
   Above about 700 km the typical growth is about 1.5 km per day (4 satellites)
   [measured], so a week-old set is about 10 km (1.5 s) off. At 450 to 600 km
   medians are 3 to 5 km at 1 d, 6 to 25 km at 3 d and 16 to 100 km at 7 d
   [measured against a proxy, Starlink, April 2026]; one 1U CubeSat at 520 km
   with GPS showed 10 to 25 km at 12 d and 75 to 120 km at 24 to 36 d at solar
   minimum [measured]. Below 400 km, 10 to 30 km after one day and 20 to 70 km
   after two days were measured in 2014 [measured], and a week-old set is not
   usable for timing.
4. **Drag forecasting sets a floor that better software cannot remove.** With
   a precise GPS orbit and a numerical propagator, a 450 km satellite was still
   12 to 18 km off after 6 to 7 days at F10.7 ≈ 150, against 1.4 km at
   F10.7 ≈ 70 (one satellite) [measured]. Propagating a single public element
   set with a high-fidelity model did not beat SGP4 (24,641 pairs) [measured
   against a proxy].
5. **Geomagnetic storms are the main unpredictable failure.** Storm-time
   density rose 50 to 125 % at 200 to 400 km in a minor storm (February 2022)
   [modelled] and up to about 6× at 400 km in May 2024 [modelled]. One
   satellite's decay went from 38 to 180 m/day [measured]; that alone gives
   about 10 km (1.3 s) of unmodelled along-track error after one day of storm
   and about 40 km (5 s) after two, then a continuing drift of about 40 km/day
   until fresh elements arrive [derived]. Forecasts of the geomagnetic index
   missed the May 2024 onset by 100 to 300 ap units [measured].
6. **Solar cycle 25 peaked in October 2024 (smoothed sunspot number 160.9,
   smoothed F10.7 194.5 sfu) and is declining:** November 2026 monthly values
   were 67.0 and 110 sfu [measured]. The phase is comparable to late 2003,
   when the Halloween storms occurred [review inference].
7. **Public elements for established amateur satellites are fresh:** in one
   CelesTrak snapshot of 97 "amateur" objects the age was 3.2 h minimum,
   11.5 h median, 20 h at the 90th percentile and 62 h maximum (AO-10)
   [measured, one snapshot]. **New launches are the opposite:** GP data for five
   recent rideshare launches appeared 9 to 29 days after launch [measured],
   objects are swapped or share identical elements for days to weeks, and some
   are never identified.
8. **The five-digit catalogue numbers ran out on 11 July 2026 at 69999; new
   objects start at 100000.** CelesTrak publishes no TLE-format data for them;
   Space-Track uses Alpha-5 in TLEs; three objects in the amateur group already
   have six-digit numbers (AO-129, AO-130 and one unnamed) [documentation,
   measured].
9. **Station-side errors can be as large as element errors.** A six-character
   Maidenhead locator used as the station position is worth up to 3.3 to 5.2 km,
   or 0.46 to 0.73 s; a free-running PC clock at 10 ppm loses 0.86 s per day;
   treating SGP4's TEME output as J2000 misplaces things by up to about 40 km
   in 2026 [all derived].

## 1. What a public element set is, and what "accuracy" means here

A two-line element set (TLE), or the same content as "GP data" in a CCSDS Orbit
Mean-Elements Message, holds mean elements fitted with the SGP4 theory to
radar and optical tracking. It must be propagated with the same SGP4 theory;
using a different theory or version adds error [documentation] (Vallado et al.
2006; CelesTrak SGP4 tutorial, updated 26 July 2026). It carries no covariance
or any other accuracy statement [documentation] (Kelso 2007; NASA
State-of-the-Art chapter, 7 May 2026).

Three error sources add up:

- **orbit-determination error at epoch**, which depends on how many tracks the
  network collected and whether they were tagged to the right object;
- **model error**, because SGP4 truncates gravity, uses a static power-law
  atmosphere and absorbs other forces into the drag term B\*, which can even
  come out negative [documentation] (Vallado et al. 2006; Vallado & Cefola
  2012, abstract);
- **forecast error**, because the future thermospheric density is unknown.

Two procedural facts matter for anyone using elements hours ahead. The public
catalogue is extracted from the operational system roughly every eight hours,
so even an immediate download is already delayed [documentation] (Vallado,
Bastida Virgili & Flohrer 2013). And the fit is best before the epoch, not
after it: the epoch sits at the end of the fit span, so accuracy is generally
better backwards in time [measured] (same source; Kelso 2007 found for GPS
that the minimum error does not fall at zero propagation time).

Most published numbers are one of three different things, and they should not
be mixed:

| Kind of number | What it is | Example |
|---|---|---|
| comparison with a precise orbit | true error, for the few satellites that have one | Flohrer validation, Riesing, Kovář, Aida & Kirschner |
| consistency with a later element set | relative error; underestimates near epoch | Jankovic, Kelso's consistency plots, Osweiler |
| fit residual of a numerical orbit to SGP4 output | model self-consistency over 24 h, not error | Flohrer catalogue-wide table |

Kelso (2007) tested the second method against the first for 22 GPS satellites
over 61 days and found that it reproduces the shape and size of the error but
underestimates it near the epoch [measured].

## 2. Measured accuracy in low Earth orbit

### 2.1 Evidence table

Solar-flux values are monthly F10.7 from NOAA SWPC for the study month
(`scripts/review-orbit-prediction-accuracy-solar-indices.out.txt`) [measured].

| Study (status) | Objects, reference | Altitude, date, F10.7 | Result | Label |
|---|---|---|---|---|
| Vallado et al. 2006 (opened) | general statement citing Hartman 1993 | all | about a kilometre at epoch, degrading quickly | [documentation] |
| Flohrer et al. 2009, catalogue table (opened) | 8,454 of 8,463 LEO objects, snapshot of 1 Jan 2008; numerical fit to SGP4 output over 24 h centred on epoch | apogee < 2,000 km | mean 1σ: radial 0.102 km, along-track 0.471 km, cross-track 0.126 km | [modelled] self-consistency |
| Flohrer et al. 2009, validation (opened) | 16 laser-ranged satellites against ILRS predictions (themselves good to < 40 m along-track), 1 to 18 prediction sets each, 2005 to 2008 | a = 6,677 to 12,273 km | along-track 1σ 0.28 to 0.91 km for 14 satellites; 1.5 km (a ≈ 6,677 km, 2 sets) and 2.9 km (1 set) for the other two; radial 0.08 to 0.25 km; cross-track 0.09 to 0.44 km | [measured] |
| same, radar set | 9 objects with dedicated radar orbits, 3 to 6 tracks each | a ≈ 7,150 km, mostly 74° | along-track 0.68 to 1.29 km, about twice the catalogue-table estimate for that inclination | [measured] |
| Levit & Marshall 2011 (opened) | 4 laser-ranged satellites (Stella 800 km, Starlette 812 km, Ajisai 1,490 km, Etalon-2 19,120 km) against ILRS orbits | 2010 or earlier | initial bias 0.8 ± 0.3 km; typical growth about 1.5 km/day; the SGP4 error at 30 d was 3 to 50 times (average 15 times) that of their fitted numerical orbit, which reached about 3 km | [measured] |
| Aida & Kirschner 2013 (opened) | GRACE-1, GPS orbit good to < 2 m; SGP4 elements fitted by the authors to the GPS orbit | 450 km, Dec 2011, F10.7 "150" in the paper (NOAA monthly mean 141) | fit span: along-track 1σ 0.55 to 0.70 km; 2 to 3 d ahead: mean 5.0 to 7.8 km (σ 1.6 to 2.0); 6 to 7 d ahead: mean 24 to 35 km (σ 2.5 to 3.3); radial ≤ 1 km; cross-track ≈ 0.17 km | [measured], one satellite |
| same, numerical propagator from the precise orbit | GRACE-1 | Dec 2011 (F10.7 "150"; NOAA 141) and Jun 2009 (F10.7 "70"; NOAA 69) | high flux: 1.3 to 2.4 km at 2 to 3 d, 12 to 18 km at 6 to 7 d; low flux: 0.25 km and 1.4 km | [measured], one satellite, a few arcs |
| Kahr, Montenbruck & O'Keefe 2013 (abstract only) | one nanosatellite (10 × 10 × 35 cm) with intermittent dual-frequency GPS, two microsatellites with continuous GPS | LEO | public elements good to a few kilometres; spread of five-day along-track propagation errors about 10 km, reducible to about 2 km with GPS-fitted elements | [measured] |
| Foster, Hallam & Mason 2015 (opened) | one Planet Dove ("Flock 1c") against the operator's ranging orbit (ranging 1σ 650 m per measurement) | about 590 × 620 km | public elements within 24 h of epoch: 1.45 km RMS, 3.46 km max; predicted 24 h ahead: 1.82 km RMS, 3.84 km max. Over a few months one object's elements ranged from better than 1 km to several hundred km | [measured], one satellite |
| Riesing 2015 (abstract only) | 10 Planet Flock 1B CubeSats deployed from the ISS, 634 element sets, against two-way ranging orbits | about 400 km, Sept 2014, F10.7 147 | newest element set propagated forward: median 4.52 km, quartiles 2.01 and 10.6 km; 1σ in-track 10 to 30 km after 1 d and 20 to 70 km after 2 d across the 10 satellites | [measured] |
| Kovář et al. 2022 (opened, values read from Fig. 8) | Lucky-7 1U CubeSat with GPS receiver (< 10 m), 33 h of fixes, 4 element sets | 520 km polar, Aug 2021, F10.7 78 | along-track error: within ±5 km (epoch inside the window); −10 to −25 km (set about 11 to 12 d old); +75 to +95 km (about 23 to 24 d); −95 to −120 km (about 35 to 36 d); radius error ±0.4 km to ±2.4 km | [measured], one satellite |
| Khairallah & Kassas 2024 (opened) | one Orbcomm satellite broadcasting its GPS position | altitude not noted | newest public set: 7.1 km and 7.3 m/s off, mostly along-track. The authors call this uncommon and suspect a manoeuvre; they cite about 1 km at epoch and 1 to 3 km at any time under daily updates as usual | [measured], one satellite, one pass |
| Jankovic 2026, preprint (opened) | 501 Starlink satellites, 24,641 pairs of an element set and a later one used as proxy truth | 540 to 560 km, April 2026, F10.7 120 | pooled median 3-D error: 1.11 km at 4 to 5 h (IQR 0.23 to 2.89), 0.94 km at 6 h, 11.7 km at 3 d, 38.5 km at 7 d. By type at 550 km: v1.x 1.0 / 2.6 / 5.6 / 15.7 km and v2-mini 1.0 / 4.5 / 25.1 / 101.7 km at 6 h / 1 d / 3 d / 7 d. Radial and cross-track medians 0.03 to 0.1 km at 6 h and 0.3 to 1 km at 7 d | [measured] against a proxy; not peer reviewed |
| Vallado & Cefola 2012 (abstract only; figure second-hand through the a.i. solutions article) | — | — | in-track error dominates and can reach 25 km after a few days | second-hand |
| Geul, Mooij & Noomen 2017 (not opened; second-hand through Hallgarten La Casta & Amato 2024) | derived from low-orbit objects with GPS validation on GOCE | very low orbit | "enhanced" post-2013 element sets at epoch: σ radial 0.12 km, along-track 2.0 km, cross-track 0.08 km | second-hand |
| GOCE (second-hand through Kovář et al.) | GOCE with GPS | below 300 km | under 2.5 km at epoch, growing to about 100 km within a week | second-hand |

Qualitative findings that the table cannot show:

- **Bias dominates scatter once the set ages.** In the GRACE-1 case the
  along-track error at 6 to 7 days is a mean of 24 to 35 km with a scatter of
  only about 3 km [measured]. Kelso found the same for GPS: the bias grew with
  time while the variance often did not, and the error was not symmetric
  forwards and backwards [measured, 22 satellites]. The error within one
  propagation is therefore mostly a smooth drift, not noise [review inference].
- **The sign is not predictable from age alone.** The Lucky-7 errors at about
  12, 24 and 36 days have signs −, +, − [measured, one satellite].
- **Satellites in similar orbits differ.** Kelso concluded that each
  satellite's error behaviour has to be determined separately [measured].
  The median error of Starlink v2-mini at 7 days was 6.5 times that of v1.x in
  the same shell [measured against a proxy].
- **Inclination matters.** The catalogue-wide ESA analysis found along-track
  uncertainty rising with inclination to about 0.6 km near polar orbits, and
  larger values for eccentric low-inclination orbits [modelled].
- **Earlier claims of "within 1 km" do not hold for small, low objects.**
  Riesing states this directly for ISS-deployed CubeSats [measured]. Those
  were Planet satellites; the same operator's paper describes deliberate
  attitude changes for differential drag, with 10 to 20 km offsets for sub-ISS
  satellites during attitude and space-weather variability [measured], so the
  2014 figures may be worse than a passively tumbling amateur CubeSat would
  show [review inference].
- **A better propagator does not rescue a single element set.** Starting from
  one public set, a high-fidelity model (70 × 70 gravity, NRLMSISE-00 drag,
  Sun, Moon, radiation pressure) was closer to the proxy truth on only 25 to
  35 % of pairs [measured against a proxy]. Fitting a numerical orbit to
  *many* past sets is a different thing and did reduce growth from about
  1.5 km/day to about 0.1 km/day for satellites at 800 km and above
  [measured, 4 satellites] (Levit & Marshall). The two results do not
  contradict each other; they use different inputs.

### 2.2 From kilometres to seconds

Arithmetic (`scripts/review-orbit-prediction-accuracy-conversions.py`,
section 1) [derived]: circular speed v = √(μ/r); time shift = along-track
error / v.

| Altitude (km) | v (km/s) | Period (min) | Seconds per km | km per second |
|---|---|---|---|---|
| 300 | 7.726 | 90.5 | 0.129 | 7.73 |
| 400 | 7.669 | 92.6 | 0.130 | 7.67 |
| 500 | 7.613 | 94.6 | 0.131 | 7.61 |
| 800 | 7.452 | 100.9 | 0.134 | 7.45 |
| 1,200 | 7.252 | 109.4 | 0.138 | 7.25 |
| 1,450 | 7.136 | 114.9 | 0.140 | 7.14 |

The brief's rule of thumb, 7.5 km ≈ 1 s, holds within 5 % from 300 to
1,500 km [derived]. A shift of the satellite along its orbit by Δs shifts the
whole Doppler curve in time by Δs/v. The largest resulting frequency error
occurs at closest approach, where the Doppler rate peaks:
rate_max = f·R·r·n²·cos γ / (c·d₀), with R the Earth radius, r the orbit
radius, n the mean motion, γ the Earth-central angle between station and
orbit plane and d₀ the slant range at closest approach (spherical,
non-rotating Earth) [derived].

| Peak one-way Doppler rate (Hz/s) | 90° pass | 45° | 20° | 10° |
|---|---|---|---|---|
| 145.9 MHz, 400 km | 67 | 49 | 27 | 18 |
| 145.9 MHz, 500 km | 52 | 38 | 22 | 15 |
| 145.9 MHz, 800 km | 30 | 22 | 13 | 10 |
| 145.9 MHz, 1,450 km | 14 | 11 | 7 | 5 |
| 435.6 MHz, 400 km | 201 | 146 | 81 | 55 |
| 435.6 MHz, 500 km | 156 | 114 | 65 | 45 |
| 435.6 MHz, 800 km | 90 | 66 | 39 | 29 |
| 435.6 MHz, 1,450 km | 42 | 32 | 20 | 15 |

So each second of timing error costs up to 156 Hz at 435.6 MHz and 52 Hz at
145.9 MHz on an overhead 500 km pass, and each kilometre of along-track error
costs up to 20 Hz and 7 Hz [derived]. Conversely, holding the one-way peak
error under 6.25 Hz on an overhead pass needs an along-track error under
0.30 km at 435.6 MHz and 0.91 km at 145.9 MHz at 500 km, or 1.07 km and
3.20 km at 1,450 km [derived]. These are single-link figures; the two-leg
transponder path is treated in the Doppler kinematics review.

### 2.3 Planning ranges against element age

These ranges are [review inference], assembled from the table above and the
drag arithmetic of section 3. They are not a measurement of amateur
satellites. "Moderate" is the central tendency for a correctly identified,
non-manoeuvring object in quiet to moderately active space weather. "Severe"
is active Sun, a storm inside the span, a high area-to-mass ratio or sparse
tracking. "Worst" lists documented mechanisms without an upper bound.
Seconds use 0.137 s/km (class A), 0.131 s/km (B) and 0.130 s/km (C).

**Class A: 700 km and above** (AO-7, RS-44, FO-29, XW-3 and the older
microsatellites; the element sets' own drag term is below about 0.3 km/day²
[derived from the snapshot]).

| Age | Moderate | Severe | Basis |
|---|---|---|---|
| 0 h | 0.3 to 1 km (0.04 to 0.14 s) | 2 to 3 km (0.3 to 0.4 s) | Flohrer validation; Levit & Marshall 0.8 ± 0.3 km; outliers 1.5 and 2.9 km |
| 6 h | 0.5 to 1.5 km (0.07 to 0.2 s) | 2 to 4 km | epoch value + 0.4 to 0.8 km |
| 1 d | 1 to 2.5 km (0.15 to 0.35 s) | about 4 km (0.5 s) | 0.8 + 1.5 × 1 = 2.3 km |
| 3 d | 2.5 to 5.5 km (0.35 to 0.75 s) | about 10 km (1.4 s) | 0.8 + 1.5 × 3 = 5.3 km |
| 7 d | 6 to 11 km (0.8 to 1.6 s) | about 22 km (3 s) | 0.8 + 1.5 × 7 = 11.3 km |
| 14 d | 11 to 22 km (1.5 to 3 s) | about 43 km (6 s) | 0.8 + 1.5 × 14 = 21.8 km |
| 30 d | 23 to 46 km (3.2 to 6.3 s) | about 90 km (12 s) | 0.8 + 1.5 × 30 = 45.8 km |

The moderate column's upper end is Levit & Marshall's typical growth (4
satellites); the lower end assumes 0.3 km at epoch and half that growth. The
severe column is 0.8 km plus
twice the typical growth, an assumption: the literature opened here does not
establish a severe case for this class, although the same paper's spread of
3 to 50 in the ratio at 30 days shows that individual satellites differ by an
order of magnitude. Worst case: wrong object (section 5), 7 km at epoch
(one Orbcomm satellite, suspected manoeuvre), or a stale set.

**Class B: 450 to 600 km** (most current amateur CubeSats; drag term in the
snapshot 0.05 to 4.8 km/day², median 1.2).

| Age | Moderate | Severe | Worst (mechanism) | Basis |
|---|---|---|---|---|
| 0 h | 0.5 to 1.5 km (0.07 to 0.2 s) | 3 to 5 km (0.4 to 0.65 s) | ≥ 7 km | Jankovic median 1.1, Q3 2.9; Planet 1.45 RMS, 3.5 max; Lucky-7 ±5 |
| 6 h | about 1 km (0.13 s) | about 3 km (0.4 s) | — | Jankovic 0.94 median |
| 1 d | 2 to 5 km (0.25 to 0.65 s) | 5 to 15 km (0.65 to 2 s) | 10 to 40 km (storm day) | Jankovic 2.6 to 4.5; Planet 1.8 RMS; storm arithmetic in 3.2 |
| 3 d | 5 to 25 km (0.7 to 3.3 s) | 25 to 60 km (3.3 to 8 s) | > 100 km (storm) | Jankovic 5.6 to 25; GRACE-1 5 to 8; Vallado & Cefola 25 |
| 7 d | 15 to 40 km (2 to 5 s) | 75 to 100 km (10 to 13 s) | 300 km or more | Jankovic 15.7 (v1.x), 38.5 (pooled), 90 to 102 (v2-mini); GRACE-1 24 to 35 |
| 14 d | 15 to 60 km (2 to 8 s) | 100 to 250 km (13 to 33 s) | — | Lucky-7 10 to 25 km at 12 d (solar minimum); Jankovic power laws extrapolated beyond their 7-day fit: 18 km and 213 km |
| 30 d | 75 to 120 km (10 to 16 s) | 300 to 650 km (40 to 85 s) | thousands of km | Lucky-7 75 to 120 km at 24 to 36 d (solar minimum); extrapolated power laws 32 km and 638 km |

The 14 and 30 day rows rest on one satellite at solar minimum and on
extrapolating fits past their range; treat them as orders of magnitude.

**Class C: below 400 km, decaying** (ISS-deployed CubeSats and satellites in
their last months; drag term in the snapshot 16 to 159 km/day² below 390 km).

| Age | Moderate | Severe to worst | Basis |
|---|---|---|---|
| 0 h | 2 to 10 km (0.26 to 1.3 s) | — | Riesing quartiles 2.0 and 10.6 km |
| 1 d | 10 to 30 km (1.3 to 3.9 s) | 30 to 160 km (4 to 21 s) | Riesing 1σ; drag term × (density error 1.0) |
| 2 d | 20 to 70 km (2.6 to 9 s) | hundreds of km | Riesing 1σ |
| 7 d | about 100 km (13 s) | above 1,000 km (minutes) | GOCE (second-hand); 15 % density error × drag term × 49 |
| 14 to 30 d | not meaningful | the object may have re-entered | — |

## 3. What makes predictions fail: drag and space weather

### 3.1 The drag term and the density forecast

An element set encodes the decay it expects. The along-track displacement it
attributes to drag after t days is (ṅ/2)·2πa·t², with ṅ/2 the first-derivative
field in rev/day² [derived]. SGP4 itself uses B\*, not ṅ, so this is a scale
indicator only [documentation] (CelesTrak column v04n03). If the mean density
over the prediction span differs from the fitted one by a fraction ε, the
along-track error is about ε times that displacement [derived].

Values from the CelesTrak amateur-group snapshot of 2026-12-18 (97 objects,
`scripts/review-orbit-prediction-accuracy-element-ages.out.txt`) [derived from
measured elements]:

| Perigee band | Objects | Drag term, km/day² (median; range) | Error for ε = 0.15 at 1 / 3 / 7 d (median object) | Error for ε = 1.0 at 1 / 3 / 7 d (median object) |
|---|---|---|---|---|
| below 350 km | 5 | 74; 23 to 159 | 11 / 100 / 547 km | 74 / 670 / 3,650 km |
| 350 to 450 km | 24 | 5.1; 1.7 to 26 | 0.8 / 6.9 / 38 km | 5.1 / 46 / 251 km |
| 450 to 600 km | 42 | 1.2; 0.05 to 4.8 | 0.2 / 1.6 / 8.9 km | 1.2 / 11 / 60 km |
| 600 to 900 km | 18 | 0.07; −0.02 to 0.28 | below 0.6 km | 0.07 / 0.6 / 3.4 km |
| 900 to 2,500 km | 5 | about −0.02; −0.13 to 0.01 | negligible | negligible |

Examples from the same snapshot [derived]: ISS 1.9 km/day²; AO-73
(508 × 554 km) 1.8; JO-97 (444 × 451 km) 4.3; the nine TEVEL2 satellites
(about 440 to 458 km) 4.4 to 5.7; SO-50 (573 × 664 km) 0.18; XW-3
(751 × 756 km) 0.21; AO-7, RS-44 and FO-29 below 0.02 in magnitude, with
signs that are fit noise. The lowest object, at 272 × 277 km, has a drag term
of 159 km/day², equivalent to 21 s of timing per day squared.

How large is ε? This review did not open a primary evaluation of density
models. The following bracket it:

- A 15 % error is a common planning value, but no source opened here states
  it; Jankovic notes that changing the empirical model version alone shifts
  densities by 10 to 20 % [modelled].
- The GRACE-1 experiment is the cleanest measurement of the forecast floor:
  12 to 18 km at 6 to 7 days at F10.7 about 150 against 1.4 km at about 70
  (the authors' values; NOAA monthly means 141 and 69), with a numerical
  propagator and a precise starting orbit [measured, one satellite]. The authors attribute the difference to solar-flux prediction
  error, which grows with flux.
- NOAA's Space Weather Prediction Center describes drag as the largest
  uncertainty in LEO orbit determination, and says the surveillance network
  itself predicts only about three days ahead [documentation].
- For re-entry forecasts, Geul et al. (2017, abstract) conclude that density
  uncertainty dominates the decay-time uncertainty and that the initial state
  matters little [modelled].

### 3.2 Geomagnetic storms

| Event | What was reported | Units behind it | Label |
|---|---|---|---|
| 3 to 4 Feb 2022, Starlink Group 4-7 | 38 of 49 satellites lost from a 350 × 210 km insertion orbit; storm was minor (Kp 5 for more than 6 h on two days); physics-based model shows 50 to 125 % density rise at 200 to 400 km; the empirical model used before launch showed at most about 20 % at 210 km | one launch; one model comparison | [measured] loss, [modelled] density (Fang et al. 2022) |
| same event, other analyses | 20 to 30 % rise near 210 km with regional peaks above 60 %; under 25 % from another empirical model and up to 50 % from a real-time simulation | — | second-hand (search-result summaries of Dang et al. 2022 and a J. Space Weather Space Clim. paper; not opened) |
| 10 to 12 May 2024, "Gannon" | ap peaked at 400 with F10.7 near 220 sfu; modelled density at 400 km up to 6 times the value 12 h earlier; one satellite's decay (KANOPUS-V 3) rose from about 38 to about 180 m/day; three-day ap forecasts under-predicted the onset by 100 to 300 units; nearly half of all active LEO satellites manoeuvred, mostly Starlink, making conjunction screening very difficult for days | whole LEO catalogue through element sets; one satellite for the decay rate | [measured] decay, forecasts and manoeuvres; [modelled] density (Parker & Linares 2024) |
| same event, element-set errors | tracking error from element sets against precise orbits rose 2 to 4 times from pre-storm to storm, more than 80 % of it along-track | unknown | second-hand (search-result summary of a UCL poster, Bhattarai et al.; file too large to open) |
| 10 to 11 Oct 2024 | Dst minimum about −335 nT; one re-entering Starlink satellite went from 1.82 to 128.5 km/day of decay, fell nearly 200 km in 48 h and re-entered 10 days before the prediction; across 4 Starlink re-entries the prediction error was −10, −7, −2 and +2 days for extreme, severe, moderate and quiet conditions | 4 satellites | [measured] (Oliveira, Zesta & Nandy 2024, preprint; satellite Starlink-1089; based on preliminary geomagnetic indices) |
| same event | density up to 13 times baseline | — | second-hand (search-result summary of Basak et al. 2026; only the abstract was opened and it does not give this figure) |
| March 1989 | the surveillance network had to re-identify hundreds of objects | — | [documentation] (NOAA SWPC) |

Sources disagree on the February 2022 density rise by a factor of about five
(under 25 % to 125 %), depending on the model. That spread is itself the
finding: the storm response is not known in advance to better than a factor
of a few.

Converting the measured May 2024 decay change into timing [derived,
`conversions` script section 5]: the along-track displacement from a decay
rate ȧ is (3/4)(ȧ/a)·v·t². The paper's altitude for this satellite was not
captured; 510 km is assumed here, and the result is insensitive to it. For
38 m/day that is 2.7 km × t², which the element set already models. The unmodelled 142 m/day gives 2.5 km
(0.33 s) after half a day, 10.2 km (1.3 s) after one day and 40.6 km (5.3 s)
after two days of storm. When the storm ends the orbit is 284 m lower than
the old set assumes, which leaves a drift of 40.6 km/day (5.3 s/day) until a
post-storm set is used. This is for one satellite's ballistic coefficient;
lower or lighter objects scale with their drag term.

A storm also degrades the catalogue itself: tracks are harder to associate
and sets issued during the storm are fitted across changing drag [review
inference from the Parker & Linares and SWPC descriptions].

### 3.3 Solar cycle 25 through 2026

From NOAA SWPC's observed indices, retrieved 2026-12-18 [measured]:

- smoothed sunspot number peaked at 160.9 in October 2024; smoothed F10.7
  peaked at 194.5 sfu in the same month;
- cycle 24 peaked at 116.4 (April 2014); cycle 23 at 180.3 (November 2001);
- monthly F10.7 in 2026 ranged from 105 to 151 sfu; November 2026 was
  110.1 sfu with a sunspot number of 67.0; the latest smoothed values
  (May 2026) are 84.7 and 129.5 sfu.

So in December 2026 the mean density is well below the 2024 peak but far above
solar minimum (F10.7 near 70). The Halloween storms of October 2003 came when
the smoothed sunspot number was 89.1, about two years after that cycle's
maximum [measured]; the present phase is similar, so severe storms remain
plausible through 2027 [review inference]. All quantitative results in
section 2 should be read with their flux: 69 to 78 sfu for the two
solar-minimum cases, 120 sfu for the Starlink sample, 141 to 147 sfu for
GRACE-1 and the ISS-deployed CubeSats.

### 3.4 Low, decaying CubeSats and the re-entry phase

In the snapshot, 29 of 97 amateur-group objects have a perigee below 450 km
and 5 are below 350 km [measured]. For the latter the drag term is 23 to
159 km/day²: even a 15 % density error is 3.5 to 24 km (0.5 to 3 s) after
one day [derived]. Riesing's 2014 results and Planet's own experience
(fit spans of 0.5 to 1 day in sub-ISS orbits against 3 to 4 days at 600 km)
[measured] say the same thing: below about 400 km a prediction made more
than a day ahead does not give sub-second timing. Many such objects are
never identified at all: of the objects whose identity was unresolved in the
catalogue in February 2025, 227 had decayed unidentified, including 34 of 37
ISS-deployed CubeSats in that set [measured, as presented by Kelso 2025].

### 3.5 Manoeuvres

An in-track velocity change Δv produces an along-track drift of 3·Δv·t
[derived]: 1 cm/s gives 2.6 km/day, 1 m/s gives 259 km/day (34 s/day at
400 km). Most amateur satellites cannot manoeuvre. The ISS can; AMSAT cites
drag and periodic reboosts as the reason it publishes ISS elements daily
[documentation]. For the ISS and the Chinese station CelesTrak derives
supplemental elements from the agencies' own ephemerides in 6-hour segments
[documentation]. Kelso's 2025 comparison of supplemental and standard GP data
found 279 objects (mostly manoeuvring Starlinks) whose standard elements
differed by 25 km RMS or more, GPS satellites "lost" for 17 and 20 days after
manoeuvres with discrepancies of 2,785 and 1,001 km, and noted that element
age does not reliably predict the error for manoeuvring objects [measured].

## 4. Element sources and cadence

| Source | What it provides | Cadence and limits | Status |
|---|---|---|---|
| Space-Track (18th Space Defense Squadron) | origin of almost all public elements; `gp` class (newest set per object), `gp_history` (over 138 million sets); TLE/3LE, OMM XML/KVN, JSON, CSV; times in UTC | query `gp` at most once per hour; under 30 requests per minute and 300 per hour; account required | [documentation], opened 2026-12-18 |
| CelesTrak GP | redistribution with groups (including `amateur`); CSV default since 9 May 2026; OMM XML/KVN, JSON, TLE | data update about every 2 hours; one download per update, repeats answered with HTTP 403 | [documentation], page updated 2026-12-06 |
| CelesTrak SupGP | elements fitted to operator ephemerides: Starlink, OneWeb, Kuiper, Planet, Iridium, Orbcomm, SES, Intelsat, Telesat, AST, EUMETSAT, GPS, GLONASS, ISS, CSS, laser-ranging predictions | sources checked daily; 8,272 of 11,054 payloads with GP data were covered in February 2025 | [documentation]; **no amateur-radio operator source is listed**; ISS and CSS are the only amateur-relevant entries |
| AMSAT (North America) | daily bulletin and bare-element file for satellites of amateur interest; weekly e-mail bulletin; JSON/XML/KVN service (announced July 2026; called "beta" in one forum comment) | bulletin refreshed at least every 24 h; AMSAT calls weekly updates adequate for most amateur satellites, daily for the ISS | [documentation]; the page does not state where AMSAT's elements come from |
| SatNOGS DB | newest element set per satellite with a `tle_source` field; temporary identifiers for new launches | one record checked: AO-7, source "Space-Track.org", updated 2026-12-17 22:47 UTC for an epoch of 13:00 UTC | [documentation], one record |

Accuracy of supplemental data where a truth exists: for GPS on 31 Dec 2007
standard elements averaged 7.54 km error (maximum 32.45 km) against 0.87 km
(maximum 2.37 km) for supplemental ones; for GLONASS on 25 Jan 2008, 3.30 km
against 0.20 km [measured, one day each]. Planet's satellites received
supplemental elements 2 to 4 hours after deployment [measured, Kelso 2025].

**How old are elements for amateur satellites?** One measurement
(`element-ages` script): CelesTrak's amateur group at 2026-12-18 00:07 UTC,
97 objects [measured, one snapshot, one moment]:

| Statistic | Age of newest set |
|---|---|
| minimum | 3.2 h |
| 25th percentile | 10.1 h |
| median | 11.5 h |
| 75th percentile | 15.3 h |
| 90th percentile | 20.0 h |
| 95th percentile | 30.8 h |
| maximum | 61.8 h (AO-10, 4,160 × 35,287 km) |

Six of 97 were older than 24 h and one older than 48 h. Median age did not
depend strongly on perigee band (10.9 to 14.7 h below 2,500 km). QO-100's set
was 3.2 h old, IO-117's 22.8 h. All 97 were ephemeris type 0 (ordinary SGP4).

For comparison, Starlink sets in April 2026 arrived about six times per day:
median gap 4.8 h, 90th percentile 15.9 h, 99th percentile 23.9 h, maximum
108 h [measured, about 56,000 sets] (Jankovic). Intelsat geostationary
satellites in 1999 were updated every 2.3 to 4.6 days [measured, 16
satellites] (Chan & Navarro). The ISS-deployed CubeSats of September 2014
averaged about 2.1 sets per satellite per day (634 sets, 10 satellites, 30
days) [derived from the abstract]; that paper reports the largest benefit of
its correction method when updates were sparse, but the abstract gives no gap
statistics.

The age at the moment of *use* adds the user's own refresh interval. A station
that refreshes once a day from a daily file uses sets roughly 0.5 to 2 days
old; one that relies on a weekly bulletin, up to 7 to 8 days [derived].

## 5. Newly launched satellites: delay, misidentification, cross-tagging

- For the last five Transporter and Bandwagon rideshare launches before
  February 2025 (29 to 131 passengers each), public GP data appeared at least
  9 days and up to 29 days after launch; a large share of passengers on each
  remained unidentified, and some decayed first. Starlink releases were
  delayed 5 to 8 days; the first two launches of another constellation took
  7 days and almost a month [measured, Kelso 2025].
- NASA's small-spacecraft state-of-the-art chapter (7 May 2026) says sorting
  out which object is which takes weeks to months and that some objects are
  never positively identified; with 10 unidentified objects there are
  3,628,800 possible assignments [documentation].
- AMSAT describes the usual sequence: pre-launch elements from the launch
  provider with dummy object numbers, then catalogue sets for the cluster,
  then about 5 to 10 days of tracking until objects separate enough to match
  one by comparing observed and predicted Doppler, after which AMSAT tells the
  catalogue which object is theirs [documentation] (article dated 2018,
  reposted 2024).
- The catalogue has assigned names to objects of a launch arbitrarily and
  waited for corrections; two Lithuanian CubeSats were shown by an amateur's
  Doppler measurements to be swapped in 2014 [operator report] (AMSAT-UK).
  Planet states that cross-tagging of measurements between objects inevitably
  occurs and can corrupt orbit fits [documentation].
- Transporter-17 (7 July 2026), two to three days after launch: five CubeSats
  and an "unknown" shared one identical element set, as did another pair;
  identification relied on analyst-range objects (88xxx) and temporary
  database numbers (98xxx) fitted with a Doppler tool; one pass was first
  reported as about five minutes from its predicted time and then attributed
  to a different vehicle [operator report] (Libre Space community thread).

For timing this means: in the first one to four weeks after a rideshare
launch, a set may belong to a neighbouring object. Objects from one
deployment spread along the track, so the wrong one can be tens of seconds
to minutes away [review inference; the five-minute report above is the only
figure found].

## 6. Formats and their limits

**Catalogue numbers.** CelesTrak's notice (page updated 2026-12-06): the
five-digit numbers ran out on 11 July 2026, at 69999 and not 99999; the
catalogue had reached 101691 by 18 December 2026; newly catalogued objects
have six-digit numbers and no TLE-format GP data at CelesTrak [documentation].
AMSAT's news service reported the first six-digit number, 100000, assigned on
11 July 2026 [documentation] (ANS item reposted by AMSAT-SM, 20 July 2026).
In the snapshot three amateur-group objects are already above 99999: 100465
(still unnamed), 101095 (AO-130) and 101098 (AO-129) [measured].

**Alpha-5.** Space-Track's stopgap replaces the first digit of the TLE
catalogue field with a letter, omitting I and O, covering 100000 to 339999
(100000 = A0000, 339999 = Z9999). It appears only in TLE/3LE output; API
queries still take integers. Space-Track recommends moving to OMM formats
[documentation]. CelesTrak's documentation argues against letter schemes: the
catalogue already uses nine-digit identifiers for some objects, letters break
integer handling, and software must change anyway [documentation]. One forum
statement that CelesTrak also serves Alpha-5 TLEs [operator report]
contradicts CelesTrak's own page; the page is the better source.

**Consequences now** [review inference from the above]: a TLE-only pipeline
fed from CelesTrak cannot receive the three six-digit amateur objects at all;
fed from Space-Track it must decode Alpha-5; AMSAT continues legacy TLE
bulletins only for satellites catalogued before the transition and offers
JSON, XML and KVN for the rest [documentation]. An unofficial conformance
project (README dated 2026-11-22) lists parsers that read Alpha-5 fields as
catalogue number 0, dropped such sets silently, or rejected nine-digit
identifiers, with several fixed during 2026 [operator report]. Software
status belongs to the software review; the point here is that a silent
mis-parse yields the wrong satellite or none, which is an unbounded timing
error.

**OMM.** The recommended carrier is the CCSDS Orbit Mean-Elements Message,
part of the Orbit Data Messages standard CCSDS 502.0-B-3, in XML or KVN;
CelesTrak's JSON and CSV use the same keywords without being part of the
standard [standard, as cited by CelesTrak; the CCSDS document was not
opened]. OMM removes the two-digit year (the TLE convention maps 57 to 99 to
1957 to 1999 and 00 to 56 to 2000 to 2056) and the five-digit catalogue field
[documentation]. It does not change the physics: the content is still SGP4
mean elements with the same accuracy.

**Precision of the fields** is not a limit: epoch resolution 0.864 ms
(6.6 m), angles 10⁻⁴ degree (12 m at 500 km), mean motion 10⁻⁸ rev/day
(0.4 m/day) [derived]. CelesTrak notes that millisecond epoch rounding in
some outputs is worth up to 3.75 m in LEO [documentation].

**SGP4-XP.** Payne et al. (2022) describe an extended theory with better
lunisolar, resonance and radiation-pressure terms and a Jacchia-70 atmosphere.
Element sets for it are flagged by ephemeris type 4 in column 63 of line 1;
the B\* field then holds a true ballistic coefficient, the second-derivative
field holds a radiation-pressure coefficient, and the mean motion is Brouwer
rather than Kozai. The paper states in capitals that it is "NOT BACKWARD
COMPATIBLE": either mismatch of set and propagator gives very poor results
[documentation]. Reported improvement against tracking data: 1.2 times for
near-Earth orbits, 1.9 times for low-inclination GEO, 6.9 times for inclined
GEO, 3.6 times for eccentric deep-space orbits [measured by the developers].
Run-time is 15 to 35 % above SGP4 according to the paper, 50 to 100 %
according to an earlier Space Force statement quoted by a.i. solutions
[documentation; sources differ]. The official implementation is a binary
library on Space-Track; public type-4 sets were expected in spring 2023
[documentation, as of 2022]. In the snapshot all 97 amateur objects were type
0 [measured]. Whether type-4 sets are now distributed for any object an
amateur would use was not established. The practical rule is to check the
ephemeris-type field and refuse anything but 0 unless an SGP4-XP propagator
is present [review inference]; one widely used library had an open report in
November 2026 of a type-4 set being propagated as ordinary SGP4 [operator
report].

## 7. Frames and time

**Epoch time scale.** The epoch is taken to be UTC, though Vallado et al.
(2006) note that no formal documentation said so; Space-Track now states that
all its dates and times are UTC [documentation].

**Output frame.** SGP4 returns position and velocity in TEME (true equator,
mean equinox); Space-Track's JSON labels the frame so. No official definition
exists, and Vallado et al. recommend converting to a standard frame before
exchanging data. The Earth-fixed position follows from TEME by a rotation
through Greenwich *mean* sidereal time (1982 model) computed from UT1, then
polar motion [documentation].

Sizes of the common mistakes (`conversions` script section 4) [derived]:

| Mistake | Size | As pass timing at 500 km |
|---|---|---|
| treating TEME as J2000/GCRF (ignoring 27 years of precession: 50.288″/yr × 26.96 yr = 0.377°, of which about 0.346° in right ascension) | up to 41 km at the satellite, 38 km at an equatorial station | up to 5.4 s if it falls along-track; mostly cross-track for polar orbits |
| using apparent instead of mean sidereal time (equation of the equinoxes, up to about 15.8″) | up to 0.49 km on the ground | up to 69 ms |
| ignoring UT1−UTC of 0.1 s (the value announced from 29 Oct 2026) | 47 m at the equator | up to 6.6 ms, about 1 Hz at 435.6 MHz overhead |
| ignoring UT1−UTC of 0.9 s (the pre-2027 limit) | 419 m | up to 59 ms, about 9 Hz at 435.6 MHz overhead |
| ignoring polar motion of 0.1 to 0.5″ | 3 to 15 m | 0.4 to 2.2 ms |
| one mishandled leap second | 7.6 km along-track | 1 s |
| WGS-84 instead of WGS-72 constants inside SGP4 | metre-level disagreement with the reference implementation | negligible here [documentation, CelesTrak tutorial] |

The precession constant is the IAU value 5,028.796195″ per Julian century
[standard, read from a tertiary source]. Vallado et al. judge that
approximating UT1 by UTC is within SGP4's own uncertainty [documentation];
the table agrees for today's 0.1 s but not necessarily for the finest tone
spacings at 0.9 s.

A probable real example of the first mistake: the Lucky-7 paper shows a
latitude-dependent cross-track term of ±30 to 40 km that is the same for all
four element sets, largest at the equator and unlike any other study's
cross-track error of 0.1 to 0.5 km. Ignoring precession from J2000 to 2021.6
would produce 33 km at the equator for that orbit [derived]. This reading is
mine, not the authors' [review inference]; it does not affect the paper's
along-track values for a polar orbit to first order.

**Leap seconds.** The last leap second was at the end of December 2016;
UTC−TAI has been −37 s since [standard] (IERS Bulletin C 72, 6 July 2026,
which also announces none for the end of December 2026). DUT1 is −0.1 s from
29 October 2026 [standard] (IERS Bulletin D 147). Resolution 5 of the 28th
General Conference on Weights and Measures (2026) makes UTC continuous from
20 May 2027 and raises the permitted |UT1−UTC| to 3,600 s, citing the risk of
a never-used negative leap second [standard] (BIPM page; adoption date of
15 October 2026 from secondary reports). After that date software can no
longer assume |UT1−UTC| < 0.9 s; the difference will have to be taken from
IERS or GNSS data if 0.47 km of station displacement per second of UT1−UTC
(at the equator) matters [review inference].

## 8. The observer side

A station-position error along the ground track is equivalent to a time shift
of error / (R·n), the speed of the sub-satellite point: 142 ms per km at
500 km, 172 ms per km at 1,450 km. A clock error is a time shift one for one
[derived, `conversions` script section 3].

| Position source | Worst-case error | Equivalent time (500 km) | Peak one-way error, overhead 500 km pass, 145.9 / 435.6 MHz |
|---|---|---|---|
| GNSS fix, 5 to 10 m | 5 to 10 m | 0.7 to 1.4 ms | 0.04 to 0.07 / 0.11 to 0.22 Hz |
| 10-character locator (1.25″ × 0.625″) | 14 to 22 m | 1.9 to 3.1 ms | 0.1 to 0.16 / 0.3 to 0.5 Hz |
| 8-character locator (30″ × 15″) | 0.33 to 0.52 km | 46 to 74 ms | 2.4 to 3.8 / 7.3 to 11.5 Hz |
| 6-character locator (5′ × 2.5′), cell centre assumed | 3.3 km (60° latitude) to 5.2 km (equator) | 0.46 to 0.73 s | 24 to 38 / 73 to 115 Hz |
| town centre, 5 km | 5 km | 0.71 s | 37 / 111 Hz |

Arithmetic for the six-character case: the cell is 5′ of longitude by 2.5′ of
latitude, 9.28 km × cos(latitude) by 4.64 km; the worst error from the centre
is half the diagonal, 5.19 km at the equator, 4.02 km at 45°, 3.28 km at 60°;
the RMS for a uniformly placed station is the diagonal divided by √12, 1.9 to
3.0 km [derived]. A six-character locator is therefore comparable to a class B
element set about a day old. Cross-track station error and height error
change the slant range at closest approach by a fraction of a kilometre in
several hundred and are two orders of magnitude less important [derived].

| Clock source | Time error | Note |
|---|---|---|
| GNSS-disciplined | microseconds | negligible |
| free-running quartz, 1 / 10 / 50 ppm | 0.09 / 0.86 / 4.3 s per day | [derived]; a PC left unsynchronised for a week at 10 ppm is 6 s off |
| network time | not quantified here | depends on the path; no source opened |

Delays inside the radio and audio chain add to the clock error in the same
way; they were not examined in this review.

## 9. Higher orbits

### 9.1 Evidence

| Regime | Study (status) | Result | Label |
|---|---|---|---|
| MEO | Flohrer et al. 2009 table, 317 objects (opened) | 1σ radial 0.073, along-track 0.131, cross-track 0.054 km over 24 h | [modelled] self-consistency |
| MEO | Vallado et al. 2013 (opened) | epoch uncertainty about 1 to 2 km; LEO about 1 km | [modelled] from fits to element sets |
| MEO, GPS | Kelso 2007, 22 satellites, 61 days in 2006, 78 to 149 sets each (opened; values read from two example figures) | in-track error a few km near epoch; about 50 to 60 km at +15 d for one satellite and about 15 km for another; radial and cross-track within about ±3 km | [measured] |
| MEO, GPS / GLONASS | CelesTrak SupGP page (opened) | standard elements 7.54 km mean, 32.45 km max (GPS, 31 Dec 2007); 3.30 km mean, 9.39 km max (GLONASS, 25 Jan 2008) | [measured], one day each |
| MEO, laser-ranged | Hallgarten La Casta & Amato 2024 (opened), 4 satellites, 2022 | position RMSE over 30 d after epoch: LAGEOS-1 mostly below 1 km, LAGEOS-2 0.75 to 2.5 km, Etalon-1 and -2 1 to 4.5 km; along-track bias oscillates with a period of about 27 days | [measured] |
| GTO / HEO | Flohrer et al. 2009 table | GTO (371 objects): radial 1.96, along-track 3.90, cross-track 1.81 km; other HEO (1,237): 0.82, 1.37, 1.06 km | [modelled] self-consistency |
| HEO | Flohrer validation, XMM (a = 66,924 km, e = 0.583) | radial 12.1, along-track 20.6, cross-track 9.6 km | [measured], one satellite |
| GTO / HEO | Vallado et al. 2013 | epoch uncertainty about 6 to 8 km, the largest of all classes | [modelled] |
| GTO / HEO | Früh & Schildknecht 2010 conference paper (opened), citing their earlier optical work; 8 HEO objects studied here | residuals of order 35 km in-track and 25 km cross-track | [measured] |
| GEO | Flohrer et al. 2009 table, 878 objects | radial 0.36, along-track 0.43, cross-track 0.09 km | [modelled] self-consistency |
| GEO | Flohrer validation, 10 uncontrolled objects with optical orbits good to about 100 m | along-track 1.0 to 22.9 km, radial 0.4 to 11.3 km, cross-track 0.2 to 1.7 km; separately, observed positions up to 0.1° (about 70 km) from predictions | [measured]; the authors conclude several kilometres at best and that the table above is too optimistic |
| GEO | Vallado et al. 2013 | epoch uncertainty about 2 to 4 km; radial component unusually large | [modelled] |
| GEO | Früh & Schildknecht 2010; 14 GEO objects studied | residuals of order 20 to 30 km in-track, about 10 km cross-track | [measured] |
| GEO, station-kept | Chan & Navarro 2001, 16 Intelsat satellites, one year (1999), against operator ranging orbits | RMS along-track 23 to 67 km, radial 2.6 to 10 km, cross-track 2.6 to 22 km; position 30 to 60 km RMS, velocity 2 to 4 m/s; longitude RMS 0.07 to 0.09° in the two rows read; sets updated every 2.3 to 4.6 days, manoeuvres every 8.5 to 40 days; manoeuvre effects within the element uncertainty | [measured]; old data |
| MEO / GEO | Kelso 2025 talk | one MEO satellite's standard elements 11,200 km from a 45-day-old operator ephemeris; GPS satellites off by 1,000 to 2,800 km for 17 to 20 days after manoeuvres | [measured]; extreme cases |

The sources disagree for GEO by two orders of magnitude (0.4 km to 60 km).
The smallest figure is a self-consistency measure, the largest is 1999 data
with a theory whose missing short-period lunisolar terms the authors blame;
the 2009 optical validation, 1 to 23 km for objects that do not manoeuvre, is
the most relevant measurement found. Nothing newer than 2013 with independent
truth was opened for GEO.

### 9.2 Amateur payloads in higher orbits

- **QO-100 on Es'hail-2 (geostationary).** The snapshot set was 3.2 h old,
  with eccentricity 0.000227 and inclination 0.019° [measured]. An amateur
  orbit determination from the transponder beacons in August to September
  2022 estimated eccentricity 0.00045 to 0.00080 and inclination 0.10° to
  0.33°, with a station-keeping burn on 8 August 2022 that roughly doubled
  the estimated inclination, and with poorly separated node and perigee
  angles [measured, one observer] (Estévez 2022). That study did not compare
  against the public elements.
  Scale of the Doppler (`conversions` script section 7) [derived]: radial
  velocity amplitude is about e·a·n, 0.6 m/s at e = 0.0002 and 2.5 m/s at
  e = 0.0008, which is 26 to 106 Hz over both legs (assumed 2,400.25 MHz up
  plus 10,489.75 MHz down, adding), varying over a sidereal day with a peak
  rate below 0.01 Hz/s. An
  inclination of 0.02° to 0.33° adds about 6 to 97 Hz for a station at 50°
  latitude. An element error that produces a 5 to 50 km daily position
  oscillation corresponds to at most 0.4 to 3.6 m/s, or 16 to 157 Hz over
  both legs if fully along the line of sight. So for QO-100 the open-loop
  residual from public elements is probably tens of hertz, slowly varying,
  and a manoeuvre between element updates can change it [review inference].
  No measurement of QO-100 element accuracy was found.
- **AO-10 (4,160 × 35,287 km, 26°).** Its set was the oldest in the snapshot
  at 61.8 h [measured]. The GTO/HEO figures above (4 to 35 km along-track
  near epoch) apply; error varies strongly around the orbit, being largest in
  time terms near perigee [review inference].
- **IO-117 GreenCube (5,832 × 5,854 km).** Set 22.8 h old [measured]. MEO
  figures apply: of order 1 to 5 km for weeks, with no drag. Its operational
  status was not checked here.

## Implications for the four compensation routes

These are constraints and options, not recommendations. Each rests on the
ranges of section 2.3, which are themselves inferences from few satellites.

**Route 1, open-loop prediction.**

- The unknown is essentially one number per pass: a time offset of the whole
  Doppler curve. Radial and cross-track errors are about a hundred times
  smaller in their effect [derived]. A receiver that searches one time-offset
  parameter per pass, or equivalently a carrier offset and drift that follow
  the known curve shape, addresses nearly all of the element error
  [review inference].
- With elements under a day old, a class A satellite should be within about
  0.15 to 0.35 s (moderate) and a class B satellite within 0.25 to 0.65 s.
  On an overhead pass at 435.6 MHz that is still up to about 15 Hz at
  1,450 km and 40 to 100 Hz at 500 km near closest approach, falling by two
  thirds on a 10° pass [derived]. Open-loop prediction from public elements
  alone therefore does not reach the finest tone spacings near closest
  approach on high passes; it does bound the search to a small region.
- Prediction "days ahead" is workable for class A (about 1.5 s at a week,
  moderate) and uncertain for class B (2 to 13 s at a week; worse with a
  storm). For class C it is limited to about a day.
- A storm between element epoch and use is the case that cannot be planned
  for: seconds of error within a day or two at 500 km. A check of the
  geomagnetic indices before trusting old elements is an obvious mitigation
  [review inference].
- Station position should come from GNSS or at least a ten-character locator;
  a six-character locator costs as much as days of element age. The clock
  needs to be good to a few tens of milliseconds to stay below the element
  error at epoch [derived].
- Implementation hygiene matters at the same scale: TEME handled correctly,
  UT1 rather than UTC once the difference grows after 2027, ephemeris type
  checked, six-digit catalogue numbers and Alpha-5 parsed or OMM used.

**Route 2, beacon Doppler.** One beacon pass determines the time offset
directly. In a published experiment just over six minutes of carrier-phase
tracking on one pass reduced an Orbcomm satellite's position error from
7.1 km to 0.70 km and its velocity error from 7.3 to 1.8 m/s [measured, one
satellite] (Khairallah & Kassas). Because the element error is a smooth,
bias-dominated drift, an offset measured on one pass should predict the next
few passes much better than the raw elements [review inference; not tested
in any source opened]. AMSAT's own identification practice is the same
comparison of observed and predicted Doppler [documentation].

**Route 3, sparing radar-like probes.** The same single parameter is
observable from one probe near closest approach. How long the correction
stays valid follows the growth rates above: roughly a day at 450 to 600 km in
quiet conditions before another kilometre or two accumulates, a week or more
at 1,200 km and above, and hours during a storm [review inference]. That
suggests probing more often for low satellites and after storms, and rarely
for high ones.

**Route 4, other users' signals.** They carry the same time-offset
information, but their own uplink Doppler correction is unknown, so they
constrain the satellite's position less directly [review inference]. This
review found no measurement on the point.

For all routes, newly launched satellites (first one to four weeks) and
objects below 400 km are a separate, much worse regime in which public
elements may describe the wrong object or be minutes off.

## What this review could not establish

- **No study compares public elements of an amateur linear-transponder
  satellite (AO-7, RS-44, FO-29, XW-3, QO-100) with an independent precise
  orbit.** Class A ranges rest on four laser-ranged satellites and the ESA
  validation set, all dense, compact objects.
- **Severe and worst-case growth above 700 km** at 14 to 30 days: only one
  typical rate was found.
- **Errors at 14 and 30 days at 450 to 600 km** rest on one CubeSat at solar
  minimum and on extrapolated fits.
- **Update-gap history for amateur satellites.** One snapshot gives ages at a
  moment, not the distribution of gaps or the longest stale periods. That
  needs Space-Track's history class, which requires an account.
- **Thermospheric density model accuracy** (quiet-time and storm-time,
  empirical and assimilative) from primary evaluations; the search budget ran
  out before these were reached. The 15 % used in section 3.1 is an
  illustration, not a sourced value.
- **The storm-time multiplier on element-set error** (2 to 4 times) is known
  here only from a search-result summary of a poster.
- **Full texts** of Riesing (2015), Kahr et al. (2013), Vallado & Cefola
  (2012), Früh & Schildknecht (2012), Racelis & Joerger (2018), Geul et al.
  (2017), Wang et al. (2009), Osweiler (2006) and Easthope (2015) were not
  read; Bennett et al. on bias correction and Wei & Zhao on SGP4/SDP4
  accuracy were not found. Kelso's GPS results were read from two example
  figures, not from all 22 satellites.
- **Whether SGP4-XP (type 4) element sets are publicly distributed in
  December 2026**, and for which objects.
- **AMSAT's upstream source and processing delay**, and whether its legacy
  TLE files will ever carry satellites numbered 100000 and above.
- **QO-100 element accuracy and the size of its station-keeping box**; the
  inclination in the public set (0.019°) and the amateur estimates of 2022
  (0.10° to 0.33°) differ, and no source reconciles them.
- **Network-time accuracy and radio-chain latency** at a typical station.
- **The commonly quoted ±20 % rule for re-entry time** was not found on the
  ESA page consulted.
- The Jankovic and Oliveira et al. papers were read as arXiv preprints;
  whether either has since passed peer review was not checked. The first uses
  later element sets as truth, so its errors near epoch are relative.

## Sources

Marks: **opened** (relevant part read, see the method note at the top),
**abstract only**, **second-hand** (through the source named).

### SGP4, element-set accuracy in LEO

- Vallado, Crawford, Hujsak & Kelso (2006), "Revisiting Spacetrack Report #3",
  AIAA 2006-6753, revision 3. <https://celestrak.org/publications/AIAA/2006-6753/>
  — **opened** (extracted text of the Rev 3 PDF).
- Kelso (2007), "Validation of SGP4 and IS-GPS-200D against GPS precision
  ephemerides", AAS 07-127. <https://celestrak.org/publications/AAS/07-127/>
  — **opened** (text and two figure pages).
- Flohrer, Krag, Klinkrad, Bastida Virgili & Früh (2009), "Improving ESA's
  collision risk estimates by an assessment of the TLE orbit errors of the US
  SSN catalogue", 5th European Conference on Space Debris.
  <https://conference.sdo.esoc.esa.int/proceedings/sdc5/paper/111/SDC5-paper111.pdf>
  — **opened** (all pages).
- Vallado, Bastida Virgili & Flohrer (2013), "Improved SSA through orbit
  determination of two-line element sets", 6th European Conference on Space
  Debris. <https://conference.sdo.esoc.esa.int/proceedings/sdc6/paper/153/SDC6-paper153.pdf>
  — **opened**.
- Aida & Kirschner (2013), "Accuracy assessment of SGP4 orbit information
  conversion into osculating elements", 6th European Conference on Space
  Debris. <https://conference.sdo.esoc.esa.int/proceedings/sdc6/paper/41/SDC6-paper41.pdf>
  — **opened**.
- Levit & Marshall (2011), "Improved orbit predictions using two-line
  elements", Advances in Space Research 47(7), 1107–1115,
  doi:10.1016/j.asr.2010.10.017 (Crossref); arXiv:1002.2277.
  <https://arxiv.org/abs/1002.2277> — **opened** (arXiv HTML rendering).
- Mason (2009), "Development of a MATLAB/STK TLE accuracy assessment tool",
  ISU project report at NASA Ames, arXiv:1304.0842.
  <https://arxiv.org/abs/1304.0842> — **opened** (qualitative use only).
- Riesing (2015), "Orbit determination from two line element sets of
  ISS-deployed CubeSats", SSC15-VIII-5.
  <https://digitalcommons.usu.edu/smallsat/2015/all2015/58> — **abstract only**
  (PDF refused).
- Kahr, Montenbruck & O'Keefe (2013), "Estimation and analysis of two-line
  elements for small satellites", J. Spacecraft and Rockets 50(2), 433–439,
  doi:10.2514/1.A32352 (Crossref). <https://elib.dlr.de/87387/> — **abstract only**.
- Foster, Hallam & Mason (2015), "Orbit determination and differential-drag
  control of Planet Labs cubesat constellations", arXiv:1509.03270.
  <https://arxiv.org/abs/1509.03270> — **opened**.
- Kovář, Puričer & Kovářová (2022), "Study of the two-line element accuracy by
  1U CubeSat with a GPS receiver", Sensors 22, 2902, doi:10.3390/s22082902.
  <https://pmc.ncbi.nlm.nih.gov/articles/PMC9030488> — **opened** (text and
  figure pages of the publisher PDF).
- Khairallah & Kassas (2024), "Ephemeris tracking and error propagation
  analysis of LEO satellites with application to opportunistic navigation",
  IEEE Trans. Aerospace and Electronic Systems 60(2), 1242–1259,
  doi:10.1109/TAES.2023.3325797 (Crossref).
  <https://people.engineering.osu.edu/media/document/2024-04-15/kassas_ephemeris_tracking_and_error_propagation_analysis_of_leo_satellites_with_application_to_opportunistic_navigation.pdf>
  — **opened**.
- Jankovic (2026), "How long can you trust a Starlink TLE?", arXiv:2605.19850
  (preprint, 19 May 2026). <https://arxiv.org/abs/2605.19850> — **opened**
  (first 200,000 of 228,000 characters).
- Vallado & Cefola (2012), "Two-line element sets – practice and use",
  IAC-12-C1.6.12. <https://iafastro.directory/iac/archive/browse/IAC-12/C1/6/13640/>
  — **abstract only**; the 25 km figure is **second-hand** through the
  a.i. solutions article below.
- Geul, Mooij & Noomen (2017), "TLE uncertainty estimation using robust
  weighted differencing", Advances in Space Research 59(10), 2522–2535,
  doi:10.1016/j.asr.2017.02.038 (Crossref) — **second-hand** through
  Hallgarten La Casta & Amato; companion conference record
  <https://repository.tudelft.nl/record/uuid:439dfe2c-df80-4b56-9ee8-35578c0a2ba4>
  — **abstract only**.
- Wang, Liu & Zhang (2009), "Propagation errors analysis of TLE data",
  Advances in Space Research 43(7), 1065–1069, doi:10.1016/j.asr.2008.11.017
  (Crossref) — **abstract only** (third-party index).
- Osweiler (2006), "Covariance estimation and autocorrelation of NORAD
  two-line element sets", AFIT thesis AFIT-GSS-ENY-06-M09.
  <https://scholar.afit.edu/etd/3531> — **abstract only**.
- Easthope (2015), "Examination of SGP4 along-track errors for initially
  circular orbits", IMA J. Applied Mathematics 80(2), 554–568,
  doi:10.1093/imamat/hxt056 (Crossref) — metadata only.

### Higher orbits

- Chan & Navarro (2001), "Comparisons of NORAD two-line elements with Intelsat
  orbital elements", 3rd European Conference on Space Debris.
  <https://conference.sdo.esoc.esa.int/proceedings/sdc3/paper/17/SDC3-paper17.pdf>
  — **opened**.
- Früh & Schildknecht (2010), "Orbit propagation and validation with
  angle-only observations", conference paper from the Bern publication list.
  <https://ccd.aiub.unibe.ch/publist/data/2010/artproc/CF_ASC2010.pdf> — **opened**.
- Hallgarten La Casta & Amato (2024), "Debiasing of two-line element sets for
  batch least squares pseudo-orbit determination in MEO and GEO",
  arXiv:2412.15793. <https://arxiv.org/abs/2412.15793> — **opened**.
- Estévez (2022), "More QO-100 orbit determination", 3 Sept 2022.
  <https://destevez.net/?p=12492> — **opened**.

### Space weather and drag

- Fang et al. (2022), "Space weather environment during the SpaceX Starlink
  satellite loss in February 2022", Space Weather 20, e2022SW003193,
  doi:10.1029/2022SW003193. <https://repository.library.noaa.gov/view/noaa/53091>
  — **opened**.
- Parker & Linares (2024), "Satellite drag analysis during the May 2024 Gannon
  geomagnetic storm", J. Spacecraft and Rockets 61(5), 1412–1416,
  doi:10.2514/1.A36164 (Crossref); arXiv:2406.08617.
  <https://arxiv.org/abs/2406.08617> — **opened** (arXiv v2).
- Oliveira, Zesta & Nandy (2024), "The 10 October 2024 geomagnetic storm may
  have caused the premature reentry of a Starlink satellite", arXiv:2411.01654.
  <https://arxiv.org/abs/2411.01654> — **opened**.
- Basak, Pal & Bhattacherjee (2026), "CosmicDancePro", arXiv:2604.22685.
  <https://arxiv.org/abs/2604.22685> — **abstract only**.
- NOAA SWPC, observed solar-cycle indices (JSON), retrieved 2026-12-18.
  <https://services.swpc.noaa.gov/json/solar-cycle/observed-solar-cycle-indices.json>
  — **opened** (data).
- NOAA SWPC, "Satellite drag". <https://www.spaceweather.gov/impacts/satellite-drag>
  — **opened**.

### Element sources, formats, identification

- CelesTrak, "A new way to obtain GP data" with notices, page updated
  2026-12-06. <https://celestrak.org/NORAD/documentation/gp-data-formats.php>
  — **opened**.
- CelesTrak, supplemental GP data, page of 2026-12-18.
  <https://celestrak.org/NORAD/elements/supplemental/> — **opened**.
- CelesTrak, amateur group GP data (CSV), retrieved 2026-12-18 00:07 UTC.
  <https://celestrak.org/NORAD/elements/gp.php?GROUP=amateur&FORMAT=csv>
  — **opened** (data).
- CelesTrak, SGP4 software tutorial, updated 2026-07-26.
  <https://celestrak.org/software/tutorials/sgp4.php> — **opened**.
- Kelso, "Frequently asked questions: two-line element set format".
  <https://celestrak.org/columns/v04n03/> — **opened**.
- Kelso (2025), expert talk to the SDA TAP Lab, 26 Feb 2025.
  <https://celestrak.org/publications/SDA-TAP-Lab/2025/> — **opened**.
- Space-Track documentation. <https://www.space-track.org/documentation>
  — **opened** 2026-12-18.
- Payne, Hoots, Butkus, Slatton & Nguyen (2022), "Improvements to the SGP4
  propagator (SGP4-XP)", AMOS 2022.
  <https://amostech.com/TechnicalPapers/2022/Astrodynamics/Payne_2.pdf> — **opened**.
- a.i. solutions (2023), "Assessing performance characteristics of the SGP4-XP
  propagation algorithm", 31 Jan 2023.
  <https://ai-solutions.com/newsroom/assessing-performance-characteristics-of-the-sgp4-xp-propagation-algorithm/>
  — **opened**.
- AMSAT, "TLE/Keplerian element resources" (copyright 2026).
  <https://www.amsat.org/keplerian-elements-res> — **opened**.
- AMSAT, "Why is there so much TLE confusion when new Cubesats are launched?"
  (2018, reposted 2024). <https://www.amsat.org/?p=20649> — **opened**.
- AMSAT-SM, "Satellite kepler reaches six-digit numbers", 20 July 2026 (repost
  of an AMSAT News Service item).
  <https://www.amsat.se/2026/07/20/satellite-kepler-reaches-six-digit-numbers/>
  — **opened**.
- AMSAT-UK, "Satellite object IDs", 8 March 2014.
  <https://amsat-uk.org/2014/03/08/satellite-object-ids/> — **opened**
  (operator report).
- NASA, State-of-the-Art of Small Spacecraft Technology, chapter 12
  "Identification and tracking systems", 7 May 2026.
  <https://www.nasa.gov/smallsat-institute/sst-soa/identification-and-tracking-systems>
  — **opened**.
- SatNOGS DB, TLE API record for object 7530, 2026-12-17.
  <https://db.satnogs.org/api/tle/?format=json&norad_cat_id=7530> — **opened**.
- Libre Space community, Transporter-17 thread, posts of 9 to 10 July 2026.
  <https://community.libre.space/t/transporter-17-rideshare-vsfb-slc-4e-2026-07-07-07-10-utc/14950?page=7>
  — **opened** (operator reports).
- Gpredict pull request 412, 18 July 2026.
  <https://github.com/csete/gpredict/pull/412> — **opened** (operator report).
- gp-omm-conformance README, 22 Nov 2026.
  <https://github.com/hneogy/gp-omm-conformance> — **opened** (operator report).

### Time and frames

- IERS Bulletin C 72, 6 July 2026.
  <https://datacenter.iers.org/data/latestVersion/bulletinC.txt> — **opened**.
- IERS Bulletin D 147, 12 October 2026.
  <https://datacenter.iers.org/data/latestVersion/bulletinD.txt> — **opened**.
- BIPM, Resolution 5 of the 28th CGPM (2026).
  <https://www.bipm.org/en/cgpm-2026/resolution-5> — **opened**.
- PTB, "Will there be a leap second any time soon?".
  <https://www.ptb.de/cms/en/ptb/fachabteilungen/abt4/fb-44/fragenzurzeit/fragenzurzeit04.html>
  — **opened**.
- Wikipedia, "Axial precession" (for the IAU precession constant; tertiary).
  <https://en.wikipedia.org/wiki/Axial_precession> — **opened**.

### Not opened

- Früh & Schildknecht (2012), "Accuracy of two-line-element data for
  geostationary and high-eccentricity orbits", J. Guidance, Control, and
  Dynamics 35(5), 1483–1491, doi:10.2514/1.55843 (Crossref) — paywalled;
  the 2010 conference paper was used instead.
- Racelis & Joerger (2018), "High-integrity TLE error models for MEO and GEO
  satellites", AIAA SPACE Forum, doi:10.2514/6.2018-5241 (Crossref) — the
  university record refused the request.
- Bhattarai et al., UCL poster on element-set errors in the May 2024 storm.
  <https://discovery.ucl.ac.uk/10204526/1/Bhattarai_MothersDayStormPoster_v2_extracted.pdf>
  — file too large for the fetch tool; known only from a search-result summary.
- Dang et al. (2022) and a J. Space Weather Space Clim. paper on the February
  2022 event — seen only as search-result summaries.
- Hayek, Saroufim & Kassas on LEO ephemeris error propagation
  (<https://par.nsf.gov/servlets/purl/10652788>) — file too large.
- CCSDS 502.0-B-3, Orbit Data Messages — cited through CelesTrak; the standard
  itself was not opened (<https://public.ccsds.org/>).
- Hartman (1993), cited by Vallado et al. for the "about a kilometre" figure
  — not sought.
- Bennett, Sang, Smith & Zhang on bias correction of element-set predictions;
  Wei & Zhao on SGP4/SDP4 accuracy; primary evaluations of thermospheric
  density models; an ESA statement of re-entry prediction uncertainty — not
  found before the shared search budget ran out. A source not found here is
  not evidence that none exists.
- Riesing's full paper (<https://core.ac.uk/download/32558758.pdf>) — refused.

## Brief

Research the accuracy of public orbit predictions (two-line elements / GP data
propagated with SGP4) for amateur-radio satellites, hours to weeks ahead, and
what makes them fail.

Objective: a dense, citable review that quantifies how well the position,
velocity and above all the TIMING (along-track position) of low-Earth-orbit
satellites at 300–1500 km, and for completeness MEO/HEO/GEO amateur payloads,
can be predicted 0 h, 6 h, 1 d, 3 d, 7 d, 14 d and 30 d after the element
epoch, and under what conditions prediction fails badly. The downstream use is
open-loop Doppler prediction: an along-track error of 7.5 km is roughly a 1 s
shift of the whole Doppler curve.

Key questions:

- SGP4/TLE accuracy at epoch and its growth with element age, split into
  in-track, cross-track and radial, as a function of altitude, area-to-mass
  ratio (CubeSats versus large satellites), eccentricity and solar activity.
  Candidate literature to find and read: Vallado, Crawford, Hujsak & Kelso 2006
  "Revisiting Spacetrack Report #3"; Kelso 2007 validation of SGP4 against GPS
  precise ephemerides; Flohrer, Krag & Klinkrad 2008 on TLE orbit errors for
  the SSN catalogue; Vallado & Cefola 2012 "Two-line element sets – practice
  and use"; Levit & Marshall 2011 "Improved orbit predictions using two-line
  elements"; Riesing 2015 (MIT thesis on TLEs of ISS-deployed CubeSats); Kahr,
  Montenbruck & O'Keefe 2013 on TLE estimation for small satellites; Osweiler
  2006 (AFIT thesis on TLE covariance); Geul, Mooij & Noomen 2017 TLE
  uncertainty estimation; Wang, Liu & co-authors on TLE propagation error;
  Easthope on SGP4 along-track errors; Bennett et al. on bias correction; Früh
  & Schildknecht and Racelis & Joerger for GEO/MEO; any study comparing CubeSat
  on-board GPS or operator ephemerides (e.g. Planet) with TLEs. Find others.
- Convert the position errors into equivalent time-of-closest-approach errors
  in seconds for typical altitudes, and tabulate moderate / severe / worst case
  against element age. Show the arithmetic.
- Space weather: how geomagnetic storms and solar activity change drag and
  prediction error (February 2022 Starlink loss, the May 2024 "Gannon" storm
  and October 2024 storm analyses such as Parker & Linares, thermospheric
  density model errors), the state of solar cycle 25 through 2026, and
  behaviour of low (<450 km) decaying CubeSats and re-entry phases.
- Element sources and cadence: Space-Track GP data, CelesTrak GP and SupGP
  (which satellites have operator-derived supplemental data; any amateur
  ones?), AMSAT keps distribution, SatNOGS. How old are the elements for
  amateur satellites typically and at worst (update gaps, stale sets)?
  Misidentification and cross-tagging after rideshare launches (objects swapped
  or unassigned for weeks), which matters for newly launched amateur
  satellites.
- Formats and their limits: the 5-digit catalogue number exhaustion and what
  has actually happened by December 2026, Alpha-5, CCSDS OMM (502.0-B),
  CelesTrak's guidance, SGP4-XP and its incompatibility with ordinary SGP4.
- Frames and time: TLE epoch in UTC, SGP4 output in TEME; size of errors from
  frame misuse, from ignoring UT1−UTC and polar motion; leap-second status.
- Observer side: how accurately the station position and clock must be known
  for a given Doppler timing error (GPS position versus a 6-character
  Maidenhead locator; show the conversion).
- Higher orbits: TLE accuracy for HEO/GTO and GEO (QO-100/Es'hail-2 at 25.9°E,
  station-keeping manoeuvres).

Suggested sources: AIAA/AAS conference papers, Advances in Space Research,
Acta Astronautica, Journal of Guidance/Spacecraft and Rockets, theses,
CelesTrak documentation pages by T.S. Kelso, Space-Track documentation, AMSAT
pages, ESA and NASA reports.

Constraints: evidence current to December 2026; ranges not single values; do
not overstate; note how many satellites and how much data stand behind each
figure.
