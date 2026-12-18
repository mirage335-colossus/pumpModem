# Review: Doppler kinematics of LEO links and two-hop linear-transponder links

17 December 2026 · Scope: magnitudes, rates and higher derivatives of Doppler
shift on LEO–ground links; time-scale effects; two-hop (bent-pipe) links
through inverting and non-inverting transponders; relativistic and atmospheric
contributions; sensitivity of a predicted curve to errors. · Method: 14 web
searches (four further searches were refused because the search budget shared
by the reviewing agents ran out, so discovery stopped early), about 30 pages
or documents opened and read, five identifiers checked against Crossref, and
one stdlib-only script that tabulates the cited formulas and checks them
against each other and against published tables
(`scripts/review-doppler-kinematics-formula-check.py`, output in
`scripts/review-doppler-kinematics-formula-check.out.txt`). Everything the
script produces is a theoretical calculation under stated assumptions.

Notation: `R` Earth radius, `h` altitude, `r = R + h`, `v` orbital speed,
`rho` slant range, `beta = (d rho/dt)/c` (positive when receding), `E`
elevation, `TCA` time of closest approach. "ppm" means 10^-6 of the carrier;
1 ppm is 145.9 Hz at 145.9 MHz and 435 Hz at 435 MHz.

## Summary

- One-way Doppler on a circular LEO peaks at the horizon at `(v/c)(R/r)`:
  24.1 ppm at 400 km, 22.1 ppm at 800 km, 19.2 ppm at 1500 km, that is ±2.8 to
  ±3.5 kHz at 145.9 MHz and ±8.4 to ±10.5 kHz at 435 MHz [derived]. Published
  tables agree within a few percent: 3GPP gives ±48 kHz at 2 GHz (24 ppm) for
  600 km [standard], and an amateur table gives ±3.27 kHz and ±9.76 kHz at
  800 km [operator report].
- The rate peaks at closest approach of an overhead pass at `R v^2/(r h c)`:
  0.46 ppm/s at 400 km, 0.21 ppm/s at 800 km, 0.09 ppm/s at 1500 km, or 201,
  90 and 40 Hz/s at 435 MHz [derived]. It falls to about one third of that on
  a 10° pass [derived]. 3GPP's 544 Hz/s at 2 GHz for 600 km [standard] is 6 %
  below the spherical-Earth value of 581 Hz/s; its 1500 km and 10 000 km
  rates agree with the formula to within about 5 % [derived].
- The rate itself changes fast. The second derivative of Doppler peaks about
  one minute either side of closest approach at 0.68 Hz/s² (435 MHz, 800 km,
  overhead) and 3.2 Hz/s² at 400 km [derived]. A constant-drift model then
  departs from the true curve by about 8.5 Hz after 5 s and 57 Hz after 13 s
  at 800 km [derived].
- Through an inverting transponder the carrier Dopplers of the two hops
  subtract, and in the circular-orbit model the hop rates always have the
  same sign. A station hearing
  itself on V/U sees ±6.4 kHz and up to 60 Hz/s at 800 km; a distant station's
  signal can sit anywhere within about ±12.8 kHz and slew at up to 90 Hz/s
  [derived]. The time-scale factors of the two hops add in both transponder
  types, up to about 44 ppm [derived].
- The closed form of Ali, Al-Dhahir and Hershey (1998) reproduces an exact
  rotating-Earth circular-orbit simulation to 0.2–0.7 ppm on LEO passes (about
  70–320 Hz at 435 MHz) and 1.2 ppm at 5800 km [derived]. That is good for
  sizing a search and far too coarse to steer a modem with tone spacings of a
  few hertz.
- A timing or along-track error of 1 s (about 7.5 km) moves the predicted
  curve by up to 90 Hz at 435 MHz on an 800 km overhead pass and 156 Hz at
  500 km; a 1 km cross-track error by 2–4 Hz; a 1 km altitude error by up to
  4–7 Hz [derived].
- The ionosphere adds a Doppler term of `1.345e-7 * (dSTEC/dt) / f` hertz
  [derived from ITU-R P.531-14, standard]. Geometry alone gives roughly 0.7 to
  7 Hz at 145.9 MHz and 0.2 to 2 Hz at 435 MHz for vertical TEC of 10 to
  100 TECU on an 800 km overhead pass [derived]. The troposphere adds 0.1–0.8 Hz
  at 435 MHz below 10° [derived], consistent with a measured Transit pass
  [measured, one pass].
- Relativistic and second-order terms are 0.06–0.25 Hz at 435 MHz, smooth and
  predictable [derived].

## Findings

### 1. One-hop formulas and their assumptions

**First-order shift.** `f_rx = f_tx (1 - beta)`. 3GPP TR 38.811 uses
`dF = Fo * V * cos(theta) / c` and states that a non-relativistic treatment is
adequate because `v/c` is about 0.000025 for a 7.5 km/s satellite [standard].
The same report neglects Earth rotation to first order, noting 464 m/s at the
equator and 327 m/s at 45° latitude [standard].

**Closed form of Ali, Al-Dhahir and Hershey (1998).** Assumptions: circular
orbit; spherical Earth; fixed terminal; during visibility the satellite's
track in the Earth-fixed frame is approximated by a great-circle arc; the
satellite's angular velocity in that frame is taken as constant
[documentation; abstract and an equation-less transcript of the paper]. With
`psi = w_F (t - t0)`, `w_F = w_s - w_E cos(i)` and
`gamma_min = arccos((R/r) cos(theta_max)) - theta_max`:

    rho(t)  = sqrt(R^2 + r^2 - 2 R r cos(psi) cos(gamma_min))
    df/f    = -(1/c) * R r w_F sin(psi) cos(gamma_min) / rho(t)

The copy of the paper I could read had its equations stripped, so the
expression above is taken from Tanash, Wichman and González-Prelcic (2025),
whose Lemma 1 is algebraically the same once `cos(Upsilon_t) = cos(psi)
cos(Upsilon_min)` is substituted [derived]. They state the same three
assumptions and `w_F = w_s - w_E cos(i)` explicitly [modelled]. The paper's
example is 1000 km, 53° inclination, a terminal at 39° N, a 10° elevation
mask and passes of 11.4°, 30.3°, 50.9° and 90° maximum elevation; its authors
say the visibility window is under 14 minutes there
[documentation, transcript]. The geometry gives 13.2 minutes for an overhead
pass with their `w_F` [derived], which agrees.

**In-plane special case.** For a station in the orbit plane the same geometry
reduces to `d rho/dt = v (R/r) cos(E)`, so the largest shift is at the horizon
and equals `f (v/c)(R/r)` [derived]. TR 38.811 section 5.3.4.4 gives a closed
form in elevation for this case and attributes it to Guidotti et al. (2017)
[standard]; the equation images did not survive text extraction, so I could
not compare it term by term.

**Maximum rate.** Differentiating `rho * (d rho/dt) = R r w cos(gamma_min)
sin(psi)` gives, at closest approach,

    d2rho/dt2 = R r w^2 cos(gamma_min) / rho_min        (any pass)
              = R v^2 / (r h)                           (overhead pass)

and the range acceleration is zero at the geometric horizon and positive
everywhere above it, so Doppler falls monotonically through a pass [derived].
TR 38.811 makes the matching remark that the largest Doppler variation is
negative and occurs where the shift is zero [standard].

**Flat-Earth shorthand.** Replacing the geometry by a straight track at
effective speed `v_e = v sqrt(R/r)` and miss distance `d` gives
`d rho/dt = v_e^2 t / sqrt(d^2 + v_e^2 t^2)`, peak rate `v_e^2/d`, and a peak
second derivative of `0.859 v_e^3/d^2` at `t = ± d/(2 v_e)` [derived]. At
800 km this reproduces the spherical value of 1.55 ppb/s² [derived].

**Other orbits.** Tanash et al. cite Vilar and Austin (1991) for analytical
Doppler and elevation on elliptical orbits as functions of perigee time
[second-hand]. Diniz, Eriksson and Gustavsson (2024) write Doppler for any
orbit shape from Keplerian elements: position and velocity in the inertial
frame, rotation into the Earth-fixed frame with the term from the rotation
matrix's derivative, then projection on the line of sight; they credit Amiri
and Mehdipour and Rouzegar and Ghanbarisabagh for the formulation and use a
series solution of Kepler's equation [modelled]. This is the standard
numerical recipe and carries no small-angle or great-circle approximation
[review inference].

### 2. How good is the closed form? Earth rotation and pass asymmetry

I compared the closed form, given the true maximum elevation and true time of
closest approach, with an exact circular-orbit and rotating-station
calculation (spherical Earth, no J2, no drag; script section E).

| Case (altitude, inclination, station latitude) | Worst closed-form error, elevation ≥ 0° / ≥ 10° (ppm) | Same at 435 MHz (Hz) | Asymmetry about TCA (ppm) | True peak (ppm); no-rotation value | True peak rate (ppm/s); no-rotation value |
|---|---|---|---|---|---|
| 1000 km, 53°, 39° N (the paper's example) | 0.39 / 0.35 | 171 / 152 | 0.16 | 20.30; 21.20 | 0.1427; 0.1559 |
| 420 km, 51.6°, 45° N | 0.28 / 0.18 | 120 / 80 | 0.05 | 23.03; 23.97 | 0.4031; 0.4373 |
| 500 km, 97.4°, 45° N | 0.38 / 0.25 | 166 / 110 | 0.13 | 23.80; 23.56 | 0.3652; 0.3589 |
| 800 km, 98.6°, 45° N | 0.52 / 0.35 | 227 / 153 | 0.20 | 22.37; 22.10 | 0.2108; 0.2059 |
| 600 km, 97.8°, equator | 0.16 / 0.10 | 68 / 43 | 0.16 | 23.31; 23.05 | 0.2971; 0.2905 |
| 1450 km, 101.7°, 45° N | 0.74 / 0.53 | 324 / 229 | 0.34 | 19.77; 19.40 | 0.0989; 0.0955 |
| 5800 km, 70.2°, 45° N | 1.21 / 0.96 | 528 / 417 | 0.57 | 9.57; 9.99 | 0.0090; 0.0099 |

All entries [derived]; worst case over every pass above 8° found in a 1° scan
of node longitude (2° for the 5800 km case). The no-rotation values are those
of an overhead pass.

Readings:

- The closed form is accurate to about 1–4 % of peak Doppler on LEO and about
  13 % at 5800 km. Its error is largest on low passes and small
  (0.02–0.07 ppm on LEO) on near-overhead ones [derived]. Replacing `w_F` by the true Earth-fixed
  angular rate at closest approach does not help, so the residual comes from
  the great-circle approximation, not from the choice of `w_F` [derived].
- Earth rotation changes the peak rate by about −8 % for the two prograde
  LEO cases near 52° inclination and by +2 to +4 % for the four retrograde
  sun-synchronous-type cases, relative to the non-rotating formula [derived].
  The `w_F` correction captures this to within a few percent.
- The S-curve is not antisymmetric about closest approach. The mismatch
  between the two halves reaches 0.05–0.34 ppm on LEO (22–150 Hz at 435 MHz)
  from Earth rotation alone [derived]. Elliptical orbits and oblateness add
  to it; I did not quantify those.
- To first order the zero of one-hop Doppler is the instant of minimum range
  by definition, with or without Earth rotation. Light-time moves it by
  `rho_min/c`, 2.7 ms for an 800 km overhead pass [derived]. An unknown
  frequency offset `df` moves the apparent zero by `df/rate`, which is why the
  Transit developers treated oscillator offset and drift as unknowns
  [documentation, Guier and Weiffenbach 1997].

### 3. Magnitudes: one hop, circular orbit

Formula values, no Earth rotation (script sections A–C). The elevation-mask
columns show how little the peak depends on the mask.

| Altitude (km) | Peak at 0° / 10° (ppm) | Peak rate, overhead (ppm/s) | 145.9 MHz: ±kHz; Hz/s | 435 MHz: ±kHz; Hz/s | Visible above 0° / 10°, overhead (s) |
|---|---|---|---|---|---|
| 400 | 24.08 / 23.72 | 0.462 | 3.51; 67.4 | 10.48; 200.9 | 610 / 372 |
| 500 | 23.56 / 23.20 | 0.359 | 3.44; 52.4 | 10.25; 156.1 | 693 / 443 |
| 600 | 23.05 / 22.70 | 0.291 | 3.36; 42.4 | 10.03; 126.4 | 771 / 510 |
| 800 | 22.10 / 21.76 | 0.206 | 3.22; 30.0 | 9.61; 89.6 | 917 / 637 |
| 1200 | 20.37 / 20.06 | 0.123 | 2.97; 18.0 | 8.86; 53.6 | 1191 / 875 |
| 1500 | 19.21 / 18.92 | 0.091 | 2.80; 13.3 | 8.36; 39.7 | 1388 / 1048 |
| 5800 | 9.99 / 9.84 | 0.0099 | 1.46; 1.4 | 4.35; 4.3 | 4338 / 3635 |
| 8000 | 7.79 / 7.67 | 0.0051 | 1.14; 0.7 | 3.39; 2.2 | 6066 / 5154 |
| 10000 | 6.41 / 6.31 | 0.0032 | 0.93; 0.5 | 2.79; 1.4 | 7771 / 6655 |

All [derived]. For other bands multiply the ppm columns by the frequency: at
800 km the peak is ±0.65 kHz at 29.45 MHz, ±28.0 kHz at 1268 MHz, ±53.0 kHz at
2400 MHz and ±232 kHz at 10.49 GHz, with peak rates of 6.1, 261, 494 and
2160 Hz/s [derived]. The MEO rows ignore Earth rotation, which is not small
there (`w_E/w_s` is 0.155 at 5800 km) [derived].

Peak rate against maximum elevation, 435 MHz (multiply by 0.335 for
145.9 MHz):

| Altitude | 10° | 20° | 30° | 45° | 60° | 90° |
|---|---|---|---|---|---|---|
| 500 km | 44.7 | 64.6 | 85.3 | 114.0 | 136.7 | 156.1 Hz/s |
| 800 km | 28.6 | 39.4 | 50.6 | 66.3 | 78.8 | 89.6 Hz/s |
| 1200 km | 18.8 | 24.9 | 31.3 | 40.2 | 47.4 | 53.6 Hz/s |

All [derived]. Peak Doppler also falls on low passes: 15.6 ppm on a 10° pass
at 800 km against 22.1 ppm overhead [derived].

**Published figures and how they compare.**

- 3GPP TR 38.811 V15.1.0, Table 5.3.4.3.2-7, for a terminal in the orbit plane
  at 2 GHz: ±48 kHz (0.0024 %) and −544 Hz/s at 600 km; ±40 kHz (0.002 %) and
  −180 Hz/s at 1500 km; ±15 kHz (0.00075 %) and −6 Hz/s at 10 000 km
  [standard]. The formula gives 46.1 kHz and 581 Hz/s; 38.4 kHz and 182 Hz/s;
  12.8 kHz and 6.3 Hz/s [derived]. So the published shifts are 4 %, 4 % and
  17 % above the horizon value, and the 600 km rate is 6 % below. The report
  does not say how the numbers were read off; a prograde orbit near 50°
  inclination with the `w_F` correction would give 0.27 ppm/s at 600 km
  [derived], but that is my guess at a possible origin, not a finding.
- 3GPP TR 38.821 is widely quoted as 24 ppm and 0.27 ppm/s at 600 km
  [second-hand: Liberg et al. 2020; Lin et al. 2021; a patent text returned
  by search]. I could not open the report, so its 1200 km row is not
  reported here; my unverified recollection is 21 ppm and 0.13 ppm/s, and
  the formula gives 20.4 ppm and 0.123 ppm/s [derived].
- A. Langdon, VK3JED, "A Closeup of Doppler Shift", for an 800 km orbit:
  ±477 Hz at 21.28 MHz, ±659 Hz at 29.4 MHz, ±3.27 kHz at 145.9 MHz, ±9.76 kHz
  at 435.07 MHz, ±28.5 kHz at 1269 MHz, ±53.8 kHz at 2401 MHz, ±230 kHz at
  10.25 GHz [operator report]. These are a uniform 1.4–1.6 % above the
  non-rotating formula [derived], which a retrograde orbit would explain
  [review inference]. The page
  also describes an overhead pass where the mid-pass rate is about
  5.8 kHz per minute [operator report], that is 97 Hz/s; the band is not
  stated in what I read, and 435 MHz would give 90–92 Hz/s [derived].
- A. Biddle, WA4SCA, AMSAT Journal July/August 2010, Table 1, maximum shift
  for circular orbits: 800 km ±3.0, ±9.0, ±26.2, ±49.6 kHz at 145.9, 436,
  1280 and 2401 MHz; 1500 km ±2.9, ±8.6, ±25.0, ±47.3 kHz; 8000 km ±2.1, ±6.4,
  ±18.5, ±35.0 kHz [operator report]. The 800 and 1500 km rows are within
  8 % of the formula [derived]. **The 8000 km row is 1.85 times the horizon
  value**
  (1.14 kHz at 145.9 MHz) [derived]; every row equals about 0.83 `v/c`, so the
  table appears to scale with orbital speed without the `R/r` factor. I would
  not use the 8000 km row.
- Sputnik 1 at 20 MHz produced an audio tone running from about 1500 Hz to
  about 500 Hz through a pass, a swing of ±500 Hz or ±25 ppm
  [measured, historical account by the observers].

**MEO at about 5800 km (GreenCube-like).** Peak 9.6–10.0 ppm, ±4.2 to
±4.35 kHz at 435 MHz; peak rate at most 0.009–0.010 ppm/s, about 4 Hz/s;
passes of roughly an hour [derived; altitude from the brief, 70.2° inclination
assumed].

**HEO (Molniya-type).** I found no published table for AO-10, AO-13 or AO-40.
For assumed apsides of 1000 × 58 800 km, the bound for a station on the limb
is 28–29 ppm near perigee (above circular LEO because perigee speed is
9.9 km/s), 22 ppm at 6900 km altitude, 8 ppm at 36 000 km and under 3 ppm
within 10° of apogee; a station under the satellite sees at most 14.6 ppm, the
peak radial velocity [derived, script section K, assumed orbit]. Near apogee
Earth rotation (up to 1.55 ppm for an equatorial station) is of the same
order as the orbital term [derived].

**Geostationary: QO-100.** The narrowband transponder is non-inverting, uplink
2400.005–2400.490 MHz, downlink 10489.500–10489.990 MHz, a translation of
8089.5 MHz [documentation, AMSAT-DL page dated 19 October 2018 and later
extended]. Measurements by one station with a GPS-disciplined receiver over
several days in March 2019 found about 5 ppb peak-to-peak of Doppler on the
beacons, about 52 Hz at 10.49 GHz, and a downlink 144 Hz above specification
from the transponder oscillator, which drifts [measured, one station]. The
transponder being non-inverting, uplink and downlink Doppler add, the uplink
contributing 0.23 of the downlink for the same range-rate
[operator report]. In late 2018 the same observer saw a sinusoid of one
sidereal day, explained by latitude excursions of 0.05–0.1° and altitude
excursions of about 5 km, distorted for days around station-keeping
manoeuvres that the public elements reflected only later
[measured, one station, about one month]. His 2022 orbit fits give
eccentricity 0.00045–0.00080 and inclination 0.10–0.33°, from a single
three-way baseline with poorly constrained node [modelled, one observer]. For
comparison, TR 38.811 assumes a station-keeping box of ±37.5 km in latitude
and longitude and ±17.5 km radially, a mean tangential speed of 2.74 m/s, and
gives 0.25–2.25 Hz at 2 GHz (0.1–1.1 ppb), rising to about 300 Hz at 2 GHz for
6° inclination [standard]. Liberg et al. show up to 500 Hz at 2 GHz for 10°
inclination seen from 59° N [modelled]. A user path with 2.5 ppb amplitude on
both hops would see about ±32 Hz net, slewing at most 2.4 mHz/s [derived].

### 4. Higher derivatives

Extremes over a pass, no Earth rotation (script section B). "Second
derivative" is the rate of change of the Doppler rate.

| Altitude, max elevation | Peak rate (ppm/s) | Peak second derivative (ppb/s²) | Where (s from TCA) | Peak third derivative (ppb/s³) | 435 MHz: Hz/s; Hz/s²; Hz/s³ |
|---|---|---|---|---|---|
| 400 km, 90° | 0.462 | 7.39 | ±27 | 0.480 | 201; 3.21; 0.209 |
| 400 km, 30° | 0.249 | 2.16 | ±50 | 0.076 | 108; 0.94; 0.033 |
| 500 km, 90° | 0.359 | 4.53 | ±34 | 0.232 | 156; 1.97; 0.101 |
| 500 km, 30° | 0.196 | 1.36 | ±62 | 0.038 | 85; 0.59; 0.017 |
| 800 km, 90° | 0.206 | 1.56 | ±57 | 0.048 | 90; 0.68; 0.021 |
| 800 km, 30° | 0.116 | 0.51 | ±100 | 0.0089 | 51; 0.22; 0.0039 |
| 800 km, 10° | 0.066 | 0.17 | ±174 | 0.0017 | 29; 0.074; 0.0007 |
| 1200 km, 90° | 0.123 | 0.59 | ±90 | 0.011 | 54; 0.26; 0.0050 |
| 1500 km, 90° | 0.091 | 0.34 | ±117 | 0.0051 | 40; 0.15; 0.0022 |

All [derived]. The second derivative scales as `1/h^2` and the third as
`1/h^3`, so low satellites are much harder than the peak-Doppler figure
suggests [derived].

What this means for a model with an offset and a constant drift per decoding
window: the departure after time `t` is `0.5 * f'' * t^2`. At the worst point
of an overhead pass at 435 MHz this is 8.5 Hz after 5 s and 57 Hz after 13 s
at 800 km, 25 Hz and 166 Hz at 500 km, 2.8 Hz and 19 Hz on a 30° pass at
800 km, and 0.9 Hz and 6.3 Hz on a 10° pass [derived]. At 145.9 MHz the
figures are a third of these. I found no published tables of the second or
third derivative for LEO; the cellular literature stops at the rate.

### 5. Time-scale effects and delay

The received waveform is the transmitted one on a time axis scaled by
`(1 - beta)` per hop, so every spectral component, the tone lattice and the
symbol clock are scaled alike [derived]. Liberg et al. state the same for the
3GPP case: delay varies at a rate proportional to the Doppler shift, up to
24 µs/s at 600 km [modelled].

| Altitude | One-way delay overhead / at 0° (ms) | Change over half a pass (ms) | Peak time-scale (µs/s) | Spread across 3 kHz (Hz) |
|---|---|---|---|---|
| 400 km | 1.33 / 7.65 | 6.3 | 24.1 | 0.072 |
| 800 km | 2.67 / 10.98 | 8.3 | 22.1 | 0.066 |
| 1500 km | 5.00 / 15.42 | 10.4 | 19.2 | 0.058 |

All [derived]. TR 38.811 gives 6.44 ms at 10° and 2 ms overhead for 600 km,
and 14.2 ms one way for a bent-pipe path with the gateway at 5° and the
terminal at 10° [standard]. For two hops the delays add. The time-scale
factors also add, `beta_A + beta_B`, for inverting and non-inverting
transponders alike, because a frequency translation does not touch the time
axis [derived]. Co-located stations at the horizon therefore see about 44 ppm
of time-scale change and 0.13 Hz of spread across 3 kHz, even where the
carrier Dopplers of an inverting transponder largely cancel [derived].

**When does a pure frequency shift fail for a 3 kHz signal?**

- Tone positions. If the receiver removes the carrier Doppler exactly, a tone
  at audio frequency `f_a` is still off by `f_a * beta`: at most 0.066 Hz at
  3 kHz on one hop, 0.13 Hz on two [derived]. Against 6.25 Hz spacing this is
  1–2 %; it starts to matter only for bins narrower than a few tenths of a
  hertz, that is tones held for several seconds or longer.
- Symbol timing. The slip is `beta * T`: 110 µs in 5 s, 290 µs in 13 s, 1.3 ms
  in a minute per hop at the peak; over a whole pass it is the delay change,
  6–10 ms per hop for 400–1500 km [derived]. Against a 160 ms symbol this is under
  7 % per hop over a full half-pass.
- Whole-band coherence. If the full 3 kHz were correlated as one waveform, the
  criterion `beta * B * T << 1` reaches 0.1 after 1.5 s at the peak
  [derived]. For a single tone of 6.25 Hz bandwidth the same criterion reaches
  0.1 only after about 12 minutes [derived].

So the narrowband approximation is adequate for per-tone energy detection
over one word and becomes marginal for long coherent windows or very long
holds; the exact remedy is to scale the lattice and clock by the predicted
`(1 - beta)` [review inference]. I did not open the classical wideband
ambiguity-function literature that states this criterion.

Differential Doppler across a transponder passband on one hop at 800 km is
0.66 Hz across 30 kHz and 1.33 Hz across 60 kHz; across QO-100's 250 kHz
beacon spacing a 22 ppm LEO-like value would be 5.5 Hz, but the real figure
there is about 1.25 mHz peak-to-peak [derived; measured, one station].

### 6. Bent-pipe (linear) transponders

Let station A transmit `f_u` with uplink range-rate `beta_A`, and station B
receive with downlink range-rate `beta_B`. To first order, with `f_d` the
nominal downlink frequency and `df_LO` the error of the translation
oscillator:

    non-inverting (f_d = f_u + f_T):   f_rx = f_d - (f_u beta_A + f_d beta_B) ± df_LO
    inverting     (f_d = f_LO - f_u):  f_rx = f_d + (f_u beta_A - f_d beta_B) + df_LO

[derived]. Consequences:

- **Loopback** (`beta_A = beta_B`): non-inverting Dopplers add, effective
  frequency `f_u + f_d`; inverting ones subtract, effective frequency
  `f_d - f_u` [derived].
- **Two stations.** For an inverting transponder the net shift lies within
  `±(f_u + f_d) * beta_max`, approached when the satellite is between two
  widely separated stations [derived].
- **Rates.** In the circular, non-rotating model both hop rates are negative
  throughout a pass (section 1). They add for a non-inverting transponder,
  at most `(f_u + f_d) * rate_max` when the stations are co-located. They
  subtract for an inverting one, at most `max(f_u, f_d) * rate_max` when one
  station is at closest approach and the other is far from it [derived].
- **Second-order terms.** The product `beta_A * beta_B` and the difference
  between `1 - beta` and `1/(1 + beta)` are each 4–6 × 10^-10 of the carrier
  at the horizon, about 0.2 Hz at 435 MHz [derived]. Evaluating a hop at
  reception instead of emission time is worth 0.24 Hz at 435 MHz at closest
  approach of an 800 km overhead pass, and under 1 Hz as a loose bound
  [derived].
- **Sideband.** An inverting transponder reverses the audio spectrum, so the
  lattice arrives mirrored; the time-scale factor is unchanged
  [review inference].

| Mode | Loopback: ±kHz; peak Hz/s | Two stations: bound ±kHz; peak Hz/s |
|---|---|---|
| V/U inverting, 145.9 up / 435 down, 500 km | 6.81; 104 | 13.68; 156 |
| same, 800 km | 6.39; 59.5 | 12.83; 89.6 |
| same, 1200 km | 5.89; 35.6 | 11.83; 53.6 |
| U/V inverting, 435 up / 145.9 down | same magnitudes, opposite sign | same |
| AO-7 Mode B, 432.15 up / 145.95 down, 1450 km, inverting | about 5.6; 27 | 11.3; 41 |
| AO-7 Mode A, 145.9 up / 29.45 down, 1450 km, non-inverting | 3.40; 16.7 | 3.40; 16.7 |
| QO-100, 2400 up / 10 490 down, non-inverting | about ±0.03; 2 × 10^-3 | similar |

All [derived], overhead passes, no Earth rotation. AO-7's orbit is
1444 × 1459 km at 101.7°; Mode A is non-inverting, 145.850–145.950 MHz up and
29.400–29.500 MHz down; Mode B is inverting, 432.125–432.175 MHz up and
145.975–145.925 MHz down [documentation, AMSAT page read 17 December 2026].

Two stations on one ground track, both seeing overhead passes at 800 km,
through a V/U inverting transponder (script section F2):

| B ahead of A by | Mutual window above 5° (s) | Net shift range (Hz) | Peak net rate (Hz/s) | Zero of net shift, after A's TCA (s); B's TCA (s) |
|---|---|---|---|---|
| 0 km | 764 | −6363 to +6363 | 59.5 | 0; 0 |
| 500 km | 688 | −6220 to +6411 | 73.3 | 102; 76 |
| 1000 km | 612 | −5862 to +8282 | 83.3 | 185; 151 |
| 2000 km | 462 | −2624 to +11 095 | 88.5 | 340; 302 |
| 3000 km | 310 | +8625 to +12 188 | 53.8 | none; 453 |
| 4000 km | 160 | +12 223 to +12 624 | 7.5 | none; 604 |

All [derived]. Two things stand out. A distant station's signal slews faster
than one's own (up to the full downlink-band rate). And the zero of the net
shift is at neither station's closest approach. It lies outside the interval
between the two, on the side of the station using the higher band: after both
for V/U in this geometry, and 26 to 38 s before A's closest approach for U/V
at separations of 500–2000 km [derived]. For a non-inverting transponder it
falls between the two [derived].

**Tuning conventions.**

- *Constant frequency at the satellite.* P. Williamson, KB5MU, "The One True
  Rule for Doppler Tuning", OSCAR Satellite Report no. 284, 1 January 1994,
  with author's updates of 8 April and 14 December 1999: adjust both
  transmitter and receiver so that the frequency at the satellite stays
  constant. He says this needs computer control from the same orbit model
  used for antenna pointing, and that few operators could follow it in 1994
  [documentation]. Each station then needs only its own range-rate, and
  everyone using the rule shares one frequency at the satellite
  [review inference].
- *Tune the higher band only.* The same article gives the manual substitute:
  since Doppler is proportional to frequency, tune the radio on the higher
  band, the transmitter on Mode B and the receiver on Mode J [documentation].
- *Fixed uplink or fixed downlink.* A 2013 mailing-list question reports that
  two ARRL publications gave opposite advice for linear transponders, one to
  tune only the downlink and one to tune only the uplink [operator report]. I
  did not open either book.
- *Full Doppler Tuning.* Biddle (2010) describes software implementations of
  the rule: the program works in frequencies at the satellite and computes
  both rig frequencies; the rig frequency plus the displayed correction is
  the frequency at the spacecraft. He reports that on a listening survey of
  AO-7, FO-29 and VU-52 about half the stations used it
  [operator report, one listener]. He adds that the uplink–downlink
  relationship must be calibrated to better than the nearest kilohertz for SSB
  and CW, that 25 Hz or better is desirable, and that the calibration needs
  touching up a few times a year for ageing and temperature in the spacecraft
  [operator report]. His Figure 1 shows two stations about 600 miles apart on
  a north–south pass applying corrections of opposite sign for about two
  minutes [modelled].
- R. Parsons, W5RKN, notes his own "A Recommendation for Doppler Tuning",
  AMSAT Journal March/April 1996 [second-hand; not opened].

### 7. Relativistic and second-order terms

Larson, Ashby, Hackman and Bertiger (2007) give the fractional frequency
shift of an orbiting clock as `(Phi(r) - Phi_0)/c^2 - v^2/(2 c^2)` with
`Phi_0/c^2 = -6.969290134e-10` [modelled]. Ashby (2003) gives the mean value
for a circular orbit through the term `-3GM/(2 a c^2)`, with the two effects
cancelling near a radius of 9545 km, and notes that for low orbits time
dilation dominates [modelled].

| Altitude | `v^2/(2c^2)` | Gravitational | Net offset of an orbiting oscillator | At 145.9 MHz | At 435 MHz |
|---|---|---|---|---|---|
| 400 km | 3.28e-10 | 0.42e-10 | −2.86e-10 | −0.042 Hz | −0.124 Hz |
| 800 km | 3.09e-10 | 0.78e-10 | −2.31e-10 | −0.034 Hz | −0.100 Hz |
| 1500 km | 2.82e-10 | 1.34e-10 | −1.48e-10 | −0.022 Hz | −0.065 Hz |
| 5800 km | 1.82e-10 | 3.33e-10 | +1.50e-10 | +0.022 Hz | +0.065 Hz |

All [derived]. These are constant offsets and cannot be told apart from the
satellite oscillator's own error, which is orders of magnitude larger. The
periodic part scales as `2 e v^2/c^2`: about 2.6 × 10^-12, or 1 mHz at
435 MHz, for an eccentricity of 0.002 [derived from the paper's equation 1].
For a pure transponder the constant terms cancel between the hops except on
the translation oscillator itself [review inference]. The kinematic
second-order term `beta^2` is 4–6 × 10^-10 at the horizon, 0.16–0.25 Hz at
435 MHz and 0.05–0.08 Hz at 145.9 MHz, zero at closest approach, and changes
by at most a few millihertz per second [derived]. None of this matters at
6.25 Hz spacing; it matters only for sub-hertz coherent tracking over
minutes, and then a predictor that uses the exact expression removes it
[review inference].

### 8. Atmospheric contributions to the Doppler itself

**Ionosphere.** ITU-R P.531-14 gives the group delay as
`t = 1.345e-7 * N_T / f^2` seconds and says the phase is advanced by the same
amount [standard]. Differentiating the phase path gives an added shift

    df_iono = + 1.345e-7 * (dN_T/dt) / f      (Hz; N_T in el/m^2, f in Hz)

[derived]: 45.6, 9.21, 3.09, 1.06 and 0.56 Hz per TECU/s at 29.45, 145.9, 435,
1268 and 2400 MHz. The sign is such that the ionosphere flattens the S-curve
(the satellite looks farther away) [derived]. The term scales as `1/f`, the
opposite of geometric Doppler.

- P.531-14 reports a largest observed TEC rate of 0.7 × 10^16 el/m²/s for a
  satellite at 22 000 km crossing the auroral zone, equal to 0.11 m/s of
  apparent velocity at navigation frequencies [standard, citing
  measurement]. The same rate would be 6.4 Hz at 145.9 MHz, 2.2 Hz at 435 MHz
  and 32 Hz at 29.45 MHz [derived].
- P.531-14 puts vertical TEC between 10^16 and 10^18 el/m² [standard]. Its
  Table 3 gives 0.25 µs of delay at 1 GHz for 10^18 el/m² at 30° elevation
  [standard], which scales to 11.7 µs (3.5 km) at 145.9 MHz and 1.3 µs
  (396 m) at 435 MHz [derived].
- Geometry alone changes slant TEC by a factor of about three between 5°
  elevation and the zenith. With a thin shell at 350 km and a satellite
  assumed to be above it, an 800 km overhead pass gives a peak
  `dSTEC/dt` of 0.0073 × VTEC per second [derived].

| One hop, 800 km overhead pass, elevation ≥ 5° | 145.9 MHz | 435 MHz | 29.45 MHz |
|---|---|---|---|
| Moderate: VTEC 10 TECU | 0.67 Hz; 0.007 Hz/s | 0.22 Hz; 0.002 Hz/s | 3.3 Hz |
| Severe: VTEC 30 TECU | 2.0 Hz; 0.022 Hz/s | 0.67 Hz; 0.007 Hz/s | 10 Hz |
| Worst case: VTEC 100 TECU | 6.7 Hz; 0.072 Hz/s | 2.2 Hz; 0.024 Hz/s | 33 Hz |
| Travelling disturbance, 3 TECU, 750 km wavelength | 0.76 Hz; 0.02 Hz/s | 0.25 Hz | 3.7 Hz |
| Medium-scale disturbance, 0.5 TECU, 200 km (assumed) | 0.47 Hz; 0.05 Hz/s | 0.16 Hz | 2.3 Hz |
| Gradient 10 TECU per 100 km (assumed) | 3.0 Hz | 1.0 Hz | 15 Hz |
| Gradient 50 TECU per 100 km (assumed) | 15 Hz | 5.0 Hz | 74 Hz |

All [derived]. The VTEC rows assume all of the stated content lies below the
satellite, which overstates the effect for satellites at 400–600 km. The
structure rows assume the ray's pierce point crosses the ionosphere at about
`v * 350/h`, 3.3 km/s for an 800 km satellite [derived]. The travelling
disturbance row uses Ohta et al. (1998), who measured with the 150/400 MHz
Transit pair over Japan a structure of fractional amplitude 0.14–0.22,
horizontal width 240–420 km and wavelength 660–840 km moving at 51–96 m/s
[measured, two passes on one night]. The two gradient rows are my own
illustrative inputs for an equatorial-anomaly crest and for the wall of a
depletion; I did not retrieve published gradient statistics, and the
companion propagation review may hold them.

The Transit literature frames the same physics. Guier and Weiffenbach found
that inferring an orbit from Sputnik's Doppler needed a first-order
ionospheric correction, which they handled with a one-parameter model of
electron density, and that two stable, sufficiently high frequencies would
remove it [documentation]. Transit used 150 and 400 MHz for that purpose
[documentation, Danchik 1998]. Ohta et al. describe the resulting differential
Doppler measurement at 149.988 and 399.968 MHz from about 1100 km, passes of
about 10 minutes, with only elevations above 10° used [documentation]. Their
constant relating differential phase to TEC, mantissa 7.70, agrees with
`1.345e-7/f_1 * (1 - f_1^2/f_2^2) = 7.70e-16` cycles per el/m² [derived]. A
1963 APL report by Guier is quoted as concluding that the two-frequency
method leaves negligible higher-order error if the lower frequency is above
100 MHz, under ordinary conditions [second-hand, search snippet].

**Troposphere.** Hopfield (1972) explains that the excess path is smallest at
closest approach and larger at both ends of a pass, so the observed Doppler
curve is too steep and the satellite appears closer than it is
[documentation]. Her Figure 8 shows the uncorrected Doppler residuals of one
pass with a 24° maximum elevation, on an axis I read as scaled to 300 MHz: a
few tenths of a hertz near 3–5° and beyond 1 Hz below about 1°
[measured, one pass; values read from the figure]. The dry zenith effect is
2.3 m; uncorrected, it shortened the navigated station-to-orbit range by
about 20 m on high passes, 40 m on a 30° pass and 100 m on a 10° pass
[measured, two days of passes of one satellite]. Danchik gives about 80 m at
low elevation and 2.3 m overhead [documentation].

| Elevation, 800 km overhead pass | Apparent velocity (m/s) | Fraction of carrier | 145.9 MHz | 435 MHz |
|---|---|---|---|---|
| 2° | 0.49 | 1.6e-9 | 0.24 Hz | 0.71 Hz |
| 5° | 0.27 | 0.9e-9 | 0.13 Hz | 0.38 Hz |
| 10° | 0.10 | 0.35e-9 | 0.05 Hz | 0.15 Hz |
| 20° | 0.04 | 0.14e-9 | 0.02 Hz | 0.06 Hz |

All [derived] for a 2.3 m zenith delay and an assumed simple mapping function.
A wet component of 0.1–0.4 m, which is my assumption and not from a source
opened here, would add 4–17 %. At 300 MHz the 5° row is 0.27 Hz, matching
the figure [derived]. The tropospheric term is the same fraction at
every frequency.

### 9. Sensitivity of a predicted curve

Formulas [derived]:

- Timing or along-track error `dt`: `df(t) = (df/dt) * dt`, largest at closest
  approach, `f R v^2 dt / (r h c)` on an overhead pass. One second is 7.5 km
  along the orbit.
- Cross-track error `dx`: changes `rho_min` and so the slope,
  `d(slope)/slope ≈ -d(rho_min)/rho_min`; first-order zero on an exactly
  overhead pass.
- Altitude error `dh`: changes `rho_min` directly. An error in semi-major axis
  also changes the period, `dT/T = 1.5 da/a`: 100 m at 800 km is 0.13 s per
  revolution, 1.8 s per day, which becomes about 160 Hz per day at 435 MHz on
  an overhead pass.
- Station position error: equivalent to an equal and opposite satellite
  position error; 1 km along the track is 0.13 s.
- Frequency reference error `eps`: `df = eps * f` per radio. For ±0.5 ppm that
  is ±73 Hz at 145.9 MHz and ±218 Hz at 435 MHz, and up to ±290 Hz through a
  V/U transponder with two independent radios, before the satellite's own
  oscillator error.

| 435 MHz, elevation ≥ 5°, worst over the pass | 1 s timing | 1 km cross-track | 1 km altitude |
|---|---|---|---|
| 500 km: 15° / 30° / 60° / 90° pass | 54 / 85 / 137 / 156 Hz | 2.9 / 4.0 / 3.6 / 0 Hz | 0.6 / 2.0 / 5.6 / 7.4 Hz |
| 800 km | 34 / 51 / 79 / 90 Hz | 2.0 / 2.5 / 2.2 / 0 Hz | 0.3 / 1.1 / 3.2 / 4.2 Hz |
| 1200 km | 22 / 31 / 47 / 54 Hz | 1.5 / 1.8 / 1.4 / 0 Hz | 0.2 / 0.7 / 1.9 / 2.5 Hz |

All [derived]; multiply by 0.335 for 145.9 MHz and by 0.665 for V/U loopback.
Timing dominates: holding the error under 1 Hz at 435 MHz near closest
approach needs 11 ms (about 80 m along-track) at 800 km and 6 ms at 500 km
[derived].

**Published budgets.** I found none for amateur open-loop Doppler prediction.
Related evidence:

- Guier and Weiffenbach: a single pass of Doppler can fix an orbit to useful
  accuracy only with nearly the whole curve from horizon to horizon, an
  ionospheric correction, and the oscillator's offset and drift as unknowns,
  nine parameters in all; with the orbit known, five; with two clean
  frequencies, three [documentation]. They estimated closest approach from
  the maximum slope of the curve [documentation].
- Danchik: Transit met 0.1 nautical mile and later far better; during intense
  solar activity orbits were recomputed twice daily because of drag; air
  density at 1000 km may vary by a factor of 2 to 4 [documentation].
- Lin et al. (2021): a 5G terminal pre-compensates from its GNSS position and
  the broadcast ephemeris, and their target for the residual is ±1.5 kHz at
  2 GHz, 0.75 ppm [modelled]. That is 5 to 50 times coarser than a tone
  spacing of 6.25–62.5 Hz at 435 MHz (0.014–0.14 ppm) [derived], so the
  cellular literature's residual budgets do not transfer.

## Implications for the four compensation routes

These are constraints read from the numbers above. They are not
recommendations, and the orbit-error inputs belong to the companion review on
prediction accuracy. Every statement in this section is [review inference]
unless it carries another label.

1. **Open-loop prediction.** Apart from the atmospheric terms of section 8,
   the curve is fixed by geometry once the orbit and station are known; the
   open question is the orbit's timing error. Each 0.1 s of along-track error costs up to 9 Hz
   at 435 MHz at 800 km (16 Hz at 500 km) for about a minute around closest
   approach, and much less near the ends of a pass [derived]. Low passes and
   higher satellites are several times more forgiving. Absolute frequency is
   not predictable to that level in any case: the radio's ±0.5 ppm and the
   transponder oscillator are each worth tens to hundreds of hertz, so an
   offset search or calibration is needed regardless, and it is the
   time-varying part that prediction must supply. Curvature must come from
   the model: an offset-plus-drift fit per word leaves several hertz to tens
   of hertz on high passes [derived]. A closed form of the Ali type is not
   accurate enough; a full propagator is needed [derived].
2. **Beacon Doppler.** A beacon gives the downlink range-rate and the
   satellite oscillator together. Scaling to another frequency in the same
   band is safe (about 1.3 Hz across 60 kHz if not scaled) [derived]. Scaling
   to the other band is correct for geometry and wrong for the ionosphere,
   which goes as `1/f`; at 145.9 MHz that part is 0.7–7 Hz [derived]. The
   uplink term still needs the transmitting station's own range-rate. A
   beacon on each band would separate the ionospheric part, as Transit did.
3. **Radar-like loopback.** The observable is `(f_d - f_u) * beta` plus the
   oscillator offset for an inverting transponder. The zero crossing alone
   cannot separate a timing error from an oscillator offset (100 Hz of offset
   mimics 1.7 s at 800 km on V/U) [derived]; the shape near the steepest
   point can, which matches the Transit finding that most of the curve is
   needed. A measurement good to 1 Hz near closest approach corresponds to
   about 17 ms, roughly 125 m along-track, on V/U at 800 km [derived]. Low
   passes constrain timing less tightly, and cross-track position better,
   than overhead ones [derived].
4. **Other users' signals.** What they reveal depends on a convention the
   listener cannot see. A station following the constant-frequency-at-the-
   satellite rule shows only downlink Doppler and behaves like a beacon at an
   unknown frequency; one holding its uplink fixed adds its own uplink
   Doppler, which depends on its location and can slew faster than the
   listener's own loopback [derived]. About half of stations used the rule in
   one 2010 survey [operator report], so neither case can be assumed. SSB
   voice has no carrier, and CW has a keyed one.

Common to all four: at 29 MHz (AO-7 Mode A downlink) the ionospheric term is
five times its 145.9 MHz value and may dominate; at 435 MHz the geometric
part stays below 1 Hz for vertical TEC under about 45 TECU [derived]. Time-scale effects
are small for one word and need only the predicted `(1 - beta_A - beta_B)`
factor for long holds [derived].

## What this review could not establish

- The web-search budget shared by the reviewing agents ran out after 14
  searches. Several items below are absent for that reason, and their absence
  says nothing about whether sources exist.
- The full text of Ali, Al-Dhahir and Hershey (1998), including their own
  error figure, was not available; I read the abstract and a transcript
  without equations and verified the formula through a later paper and by
  calculation.
- 3GPP TR 38.821 could not be opened (HTTP 403); its 24 ppm and 0.27 ppm/s are
  second-hand, and the 1200 km figures are from memory. The Liberg et al.
  preprint prints 24 ppm and 0.93 ppm under swapped column headings in its
  Table 2 while its text assigns 24 ppm to LEO.
- Why TR 38.811's 600 km rate is 6 % below the spherical formula, and its
  10 000 km shift 17 % above.
- No textbook was opened: Davidoff, Maral and Bousquet, Vallado, Seeber,
  Hofmann-Wellenhof. No statement here rests on them.
- Guier and Weiffenbach (1960), Guier (1963) and Hopfield (1963) were not
  opened; the Transit refraction figures in hertz that those papers probably
  contain are missing. The DORIS literature was not searched at all because
  the search budget ran out.
- Measured ionospheric Doppler in hertz at 145 and 435 MHz on LEO passes,
  quiet or disturbed: none found. Section 8 is derived from TEC rates, with
  assumed gradients for the anomaly and depletion cases.
- Published Doppler tables for AO-10, AO-13, AO-40 and GreenCube, and their
  actual orbits, were not retrieved; section 3 uses assumed apsides.
- Published second and third derivatives of LEO Doppler: none found.
- Published error budgets for open-loop Doppler prediction on amateur
  satellites, and measured oscillator offsets and drifts of LEO linear
  transponders: none found. Only QO-100's 144 Hz offset was documented.
- The classical statement of the narrowband criterion was not opened.
- Effects of orbital eccentricity, oblateness and drag on pass asymmetry were
  not computed.
- The in-force edition of ITU-R P.531 was not checked; the edition read is
  marked superseded.

## Sources

### Standards

- 3GPP TR 38.811 V15.1.0 (2019-06), "Study on New Radio (NR) to support
  non-terrestrial networks", sections 5.3.1–5.3.5.
  <https://hscc.csie.ncu.edu.tw/38811.pdf> (university mirror) — **opened**;
  equation images not extractable.
- Recommendation ITU-R P.531-14 (08/2019), "Ionospheric propagation data and
  prediction methods required for the design of satellite networks and
  systems".
  <https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.531-14-201908-S!!PDF-E.pdf>
  — **opened**; superseded edition.

### Peer-reviewed and agency literature

- I. Ali, N. Al-Dhahir, J. E. Hershey, "Doppler characterization for LEO
  satellites", IEEE Trans. Commun. 46(3), 309–313, 1998.
  <https://doi.org/10.1109/26.662636> (identifier checked on Crossref) —
  **abstract only**, plus an equation-less transcript at
  <https://www.slideshare.net/ssuser4b3dc8/202204211pdfpdf>.
- I. M. Tanash, R. Wichman, N. González-Prelcic, "Statistical Modeling for
  Accurate Characterization of Doppler Effect in LEO-Terrestrial Networks",
  arXiv:2506.23817, 2025. <https://arxiv.org/html/2506.23817v1> — **opened**.
- A. B. de F. Diniz, T. Eriksson, U. Gustavsson, "An Algorithm for Harsh
  Doppler Shift Estimation for Satellite Communications", 58th Asilomar
  Conference, 706–710, 2024.
  <https://doi.org/10.1109/IEEECONF60004.2024.10943109> (checked on Crossref);
  copy at <https://research.chalmers.se/publication/546045/file/546045_Fulltext.pdf>
  — **opened**.
- X. Lin, Z. Lin, S. E. Löwenmark, J. Rune, R. Karlsson, "Doppler Shift
  Estimation in 5G New Radio Non-Terrestrial Networks", arXiv:2108.07757,
  2021. <https://arxiv.org/abs/2108.07757> — **opened**.
- O. Liberg et al., "Narrowband Internet of Things for Non-Terrestrial
  Networks", IEEE Communications Standards Magazine 4(4), 49–55, 2020;
  arXiv:2010.04906. <https://arxiv.org/abs/2010.04906> — **opened**.
- A. Guidotti et al., "Satellite-enabled LTE systems in LEO constellations",
  IEEE ICC Workshops 2017, 876–881.
  <https://doi.org/10.1109/ICCW.2017.7962769> (checked on Crossref) —
  **second-hand**, cited by TR 38.811.
- H. S. Hopfield, "Tropospheric Refraction Effects on Satellite Range
  Measurements", APL Technical Digest 11(4), 11–19, March–April 1972.
  <https://secwww.jhuapl.edu/techdigest/Content/techdigest/pdf/APL-V11-N04/APL-11-04-Hopfield.pdf>
  — **opened**.
- W. H. Guier, G. C. Weiffenbach, "Genesis of Satellite Navigation", Johns
  Hopkins APL Technical Digest 18(2), 178–181, 1997.
  <https://secwww.jhuapl.edu/techdigest/Content/techdigest/pdf/V18-N02/18-02-Guier.pdf>
  — **opened**.
- R. J. Danchik, "An Overview of Transit Development", Johns Hopkins APL
  Technical Digest 19(1), 1998.
  <https://secwww.jhuapl.edu/techdigest/Content/techdigest/pdf/V19-N01/19-01-Danchik.pdf>
  — **opened**.
- A. J. Tucker, "Computerized Ionospheric Tomography", Johns Hopkins APL
  Technical Digest 19(1), 1998.
  <https://secwww.jhuapl.edu/techdigest/Content/techdigest/pdf/V19-N01/19-01-Tucker.pdf>
  — **opened**; no Doppler magnitudes.
- Y. Ohta, T. Maruyama, T. Okuzawa, K. Ohtaka, A. Morioka, H. Kato, "Optimum
  mean ionospheric height in total electron content observations", Proc. NIPR
  Symp. Upper Atmos. Phys. 11, 121–130, 1998.
  <https://nipr.repo.nii.ac.jp/record/4243/files/KJ00000035946.pdf> —
  **opened**; the exponent of the phase constant is garbled in the scan.
- K. M. Larson, N. Ashby, C. Hackman, W. Bertiger, "An assessment of
  relativistic effects for low Earth orbiters: the GRACE satellites",
  Metrologia 44, 484–490, 2007. <https://doi.org/10.1088/0026-1394/44/6/007>;
  copy at <https://www.kristinelarson.net/wp-content/uploads/2015/10/met7_6_007.pdf>
  — **opened**.
- N. Ashby, "Relativity in the Global Positioning System", Living Reviews in
  Relativity 6, 1, 2003. <https://doi.org/10.12942/lrr-2003-1> (checked on
  Crossref); read at <https://pmc.ncbi.nlm.nih.gov/articles/PMC5253894/> —
  **opened**; equations are images there.

### Amateur technical sources and operator reports

- P. Williamson, KB5MU, "The One True Rule for Doppler Tuning", OSCAR
  Satellite Report no. 284, 1 January 1994, updated 1999.
  <https://www.amsat.org/?p=1084> — **opened**.
- A. Biddle, WA4SCA, "Bringing the One True Rule of Doppler Tuning into the
  21st Century", The AMSAT Journal, July/August 2010, 9–12.
  <https://www.amsat.org/wordpress/wp-content/uploads/2015/02/FDT-WA4SCA.pdf>
  — **opened**.
- A. Langdon, VK3JED, "A Closeup of Doppler Shift" (undated; author as given
  in Biddle's footnote). <http://vkradio.com/doppler.html> — **opened**.
- AMSAT, AO-7 satellite page. <https://www.amsat.org/two-way-satellites/ao-7/>
  — **opened**, read 17 December 2026.
- AMSAT-DL, "QO-100 NB Transponder Bandplan and Operating Guidelines",
  19 October 2018, later extended.
  <https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/>
  — **opened**.
- D. Estévez, EA4GPZ: "Studying Es'hail 2 Doppler", 9 December 2018,
  <https://destevez.net/?p=5932>; "One month of Es'hail 2 Doppler data",
  26 December 2018, <https://destevez.net/?p=5979>; "Measuring QO-100 beacons
  frequency", 23 March 2019, <https://destevez.net/?p=6296>; "More QO-100
  orbit determination", 3 September 2022, <https://destevez.net/?p=12492> —
  all **opened**.
- R. Parsons, W5RKN, "[amsat-bb] Full Doppler Tuning", 29 September 2010.
  <https://mail.amsat.org/archives/pipermail/amsat-bb/2010-September/029441.html>
  — **opened**.
- R. Krogstad, NR0T, and reply by Trevor, M5AKA, "[amsat-bb] Re: adjusting for
  Doppler", 14 May 2013.
  <https://mail.amsat.org/archives/pipermail/amsat-bb/2013-May/044898.html> —
  **opened**.
- C. Bassa, strf (satellite tracking from RF Doppler curves), README.
  <https://github.com/cbassa/strf> — **opened**; states no accuracy figures.

### Not opened

- 3GPP TR 38.821, "Solutions for NR to support non-terrestrial networks" —
  3gpp.org returned HTTP 403; **second-hand** via Liberg et al., Lin et al.
  and a patent text.
- H. S. Hopfield, "The effect of tropospheric refraction on the Doppler shift
  of a satellite signal", J. Geophys. Res. 68(18), 5157–5168, 1963.
  <https://doi.org/10.1029/JZ068i018p05157> (checked on Crossref) —
  **abstract only**.
- W. H. Guier, "Ionospheric Contributions to the Doppler Shift at VHF from
  Near-Earth Satellites", APL report CM-1040, 1963.
  <https://apps.dtic.mil/sti/pdfs/AD0600285.pdf> — HTTP 403; **second-hand**
  via a search snippet.
- W. H. Guier, G. C. Weiffenbach, "A Satellite Doppler Navigation System",
  Proc. IRE 48, 507–516, 1960 — **second-hand**, cited by Hopfield 1972; the
  copy at psl.nmsu.edu returned 404.
- H. D. Black, "Satellites for Earth Surveying and Ocean Navigating", Johns
  Hopkins APL Technical Digest 2(1), 3–13, 1981.
  <https://secwww.jhuapl.edu/techdigest/Content/techdigest/pdf/V02-N01/02-01-Black.pdf>
  — file too large to fetch.
- A. Khan, M. Afshang, "A Stochastic Geometry Approach to Doppler
  Characterization in a LEO Satellite Network", arXiv:2005.03205 — listing
  seen only.
- J. Vilar, J. Austin, "Analysis and correction techniques of Doppler shift
  for non-geosynchronous communication satellites", Int. J. Satellite
  Communications 9, 1991 — **second-hand** via Tanash et al.
- S. Amiri, M. Mehdipour, on accurate Doppler estimation for any satellite
  orbit; H. Rouzegar, M. Ghanbarisabagh, on estimating the LEO Doppler curve;
  A. Al-Hourani, B. Al Homssi, on Doppler shift distribution in
  constellations — **second-hand** via Diniz et al.; full titles and venues
  not verified.
- D. Vallado, P. Crawford, R. Hujsak, T. S. Kelso, "Revisiting Spacetrack
  Report #3", AIAA 2006-6753.
  <https://celestrak.org/publications/AIAA/2006-6753/> — abstract page only;
  no accuracy figures taken from it.
- R. Parsons, W5RKN, "A Recommendation for Doppler Tuning", AMSAT Journal,
  March/April 1996 — not found online.
- M. Davidoff, *The Radio Amateur's Satellite Handbook*; G. Maral and
  M. Bousquet, *Satellite Communications Systems*; D. Vallado, *Fundamentals
  of Astrodynamics and Applications*; G. Seeber, *Satellite Geodesy*;
  B. Hofmann-Wellenhof et al. — not opened.
- An Earth, Planets and Space article at
  <https://link.springer.com/article/10.1186/BF03353137> — redirected to a
  login page; content not verified.
- DORIS ionospheric-correction literature, and the classical wideband
  ambiguity-function papers — not searched.

## Brief

Objective: a rigorous, citable account of what the literature says about
Doppler shift, Doppler rate and higher derivatives on LEO–ground links,
extended to a linear transponder where the uplink and downlink are on
different bands and the two stations are at different places. Formulas with
their assumptions, published magnitudes against altitude and elevation, and
error sensitivities.

Key questions:

- Closed-form and approximate expressions: Ali, Al-Dhahir and Hershey 1998
  "Doppler characterization for LEO satellites" (IEEE Trans. Commun.), later
  extensions and corrections (elliptical orbits, any-orbit formulas,
  Earth-rotation treatment), textbook treatments (Maral and Bousquet; Vallado;
  Davidoff's Satellite Experimenter's Handbook), 3GPP TR 38.811 and TR 38.821
  figures for NTN (maximum Doppler in ppm, maximum Doppler rate in ppm/s at
  600 km and 1200 km). Maximum Doppler near the horizon, maximum rate at
  closest approach, and the second and third derivatives (how fast the rate
  itself changes), as functions of altitude and maximum elevation.
- Time-scale effects: the received signal is compressed or stretched by
  (1 − range-rate/c), about ±25 ppm one way at LEO; propagation delay and its
  change over a pass, for one hop and for two hops. When does the narrowband
  approximation (pure frequency shift) fail for a ~3 kHz signal lasting 5 s to
  several minutes?
- Bent-pipe transponders: write the received frequency for an inverting and a
  non-inverting transponder in terms of transmit frequency, the uplink
  range-rate (transmitting station to satellite), the downlink range-rate
  (satellite to receiving station) and the translation oscillator. Net Doppler
  and net rate for the amateur mode combinations: V/U inverting (uplink
  ~145.9, downlink ~435 MHz), U/V inverting (uplink ~435, downlink ~145.9),
  2 m/10 m (AO-7 Mode A, non-inverting), and S/X on the geostationary QO-100.
  Document the conventions: "constant frequency at the satellite" (Paul
  Williamson KB5MU's "One True Rule for Doppler tuning", AMSAT Journal),
  versus fixed uplink or fixed downlink. Find the original sources.
- Published magnitude tables for 29, 145.9, 435, 1268, 2400 MHz and 10.49 GHz
  at altitudes of about 400, 500–600, 800, 1200–1500 km, MEO (~5800 km,
  GreenCube) and HEO (Molniya-type, AO-10/13/40), plus measured residual
  Doppler of the geostationary QO-100 (inclination, eccentricity,
  station-keeping).
- Relativistic and second-order terms (transverse Doppler v²/2c²,
  gravitational shift): size in Hz at 145 and 435 MHz, and whether they matter
  for coherent processing over seconds to minutes.
- Atmospheric contributions to the Doppler itself: ionospheric phase advance
  (proportional to the rate of change of slant TEC divided by frequency) at
  145 and 435 MHz during a LEO pass, quiet and disturbed (travelling
  ionospheric disturbances, gradients at the equatorial anomaly, storms), and
  tropospheric contribution at low elevation. The Transit/NNSS (150/400 MHz)
  and DORIS (401.25/2036.25 MHz) literature quantified exactly this, e.g.
  Guier and Weiffenbach and later Transit refraction-correction papers,
  Seeber's Satellite Geodesy, Hofmann-Wellenhof. Give Hz and Hz/s ranges,
  moderate through worst case.
- Sensitivity of a predicted Doppler curve to errors: an along-track or clock
  error δt gives δf ≈ (rate)·δt; a cross-track error changes the closest range
  and thus the slope; station position error; frequency reference error. Give
  formulas and any published error budgets.
- Pass asymmetry and Earth rotation; zero-Doppler time versus time of closest
  approach; differential Doppler across a 3 kHz signal and across a 30–60 kHz
  transponder passband.

Constraints: state assumptions of every formula (circular orbit, spherical
Earth, rotation ignored or not); moderate through worst case; do not
overstate.
