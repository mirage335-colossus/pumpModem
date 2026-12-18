# Review: Refining orbit and timing predictions from measured Doppler and range

17 December 2026 · Scope: measurement-driven correction of satellite orbit
predictions from (a) a beacon's Doppler, (b) one's own signal returned through
a linear transponder, and (c) other users' signals, and how the result can be
fed back into an open-loop prediction. Covers routes 2, 3 and 4 of the shared
brief. · Method: 28 web searches ran before the search budget shared by all
reviews was exhausted; after that only pages whose addresses were already known
were fetched (about 75 fetches in all, 21 documents converted to text and read
locally). One stdlib Python script reproduces every number marked `[derived]`
that is not simple arithmetic:
`scripts/review-orbit-refinement-from-measurements-doppler-observability.py`
(output in the matching `.out.txt`). Topics that were planned but could not be
searched are listed under "What this review could not establish".

Evidence labels follow the shared brief. "Developer report" means a project
author's own blog or forum post and carries the `[operator report]` label.

## Summary of the most important findings

1. **One pass at one station fixes two things well and little else.** A
   Doppler curve's inflection time gives the time of closest approach, and its
   steepness gives the slant range there. This was already the working method
   of Guier and Weiffenbach in 1957 `[documentation]`. In a linearised model
   of a full pass, the time offset and the constant frequency offset form one
   group, and cross-track offset, orbit height and linear oscillator drift form
   a second group that is almost unseparable internally (correlations 0.98 to
   1.00) `[derived]`. Full orbits need several passes, several stations, or
   prior knowledge.
2. **A one-parameter "time bias" correction is established professional
   practice.** The laser-ranging community has distributed per-satellite,
   per-prediction time biases between stations since the 1990s, served on
   request since 2002 and with a JSON interface since about 2019
   `[documentation]`. Reported sizes run from a few milliseconds for well
   tracked geodetic satellites to several seconds for stale or sparsely tracked
   predictions `[measured]`.
3. **The same one-parameter correction has been applied to two-line elements
   from Doppler alone**, by amateur-grade equipment (2 s and 7 s corrections,
   one CubeSat, January 2008) `[measured]`, by the strf toolkit (4 s, one
   pass) `[operator report]`, and in the signals-of-opportunity literature
   (0.9 s removing most of a 7 km error, one satellite, one pass)
   `[measured]`.
4. **Thermal noise is not the limit for a beacon measurement.** The frequency
   bound for a steady carrier at 30 dB-Hz is about 0.01 Hz in one second
   `[derived]`, while published amateur fits show 15 to 220 Hz RMS residuals
   `[operator report]`. The gap is modulation, manual point picking,
   oscillator behaviour and time tagging. A station clock error is
   indistinguishable from an along-track time bias; two sources report
   station timing errors of 1 s and up to 8 s that had to be absorbed
   `[measured]`.
5. **Half a pass is not enough unless something is known beforehand.** With
   frequency offset, drift and cross-track offset all free, data ending 60 s
   before closest approach need 0.06 to 11 Hz measurement noise to reach
   ±0.1 s; a full pass needs only 3 to 108 Hz `[derived]`. If the beacon
   frequency is already known to a few hertz, two minutes after acquisition
   suffice `[derived]`. One satellite's beacon was measured drifting 600 to
   800 Hz within a pass `[measured]`, which removes that shortcut for that
   satellite.
6. **Sounding through a transponder has amateur precedent, with ranging
   precision from 30 m to 1 km**, but only by command stations or on the
   geostationary QO-100 `[documentation]` `[operator report]`. No documented
   precedent was found for ranging or Doppler sounding of a low-orbit linear
   transponder by an ordinary user. Range adds what Doppler lacks early in a
   pass: one range measurement good to 1 km gives the time bias to 0.14 to
   0.44 s between acquisition and the middle of the rise `[derived]`.
7. **Etiquette sources agree on three points**: hear your own downlink (full
   duplex), use no more uplink power than needed, and do not sweep carriers
   across the passband `[documentation]`. QO-100 adds a hard rule that no
   signal exceeds the beacon, and forbids unattended stations outside
   emergencies `[documentation]`.
8. **For other users' signals the literature gives methods but no
   demonstration on an amateur transponder.** Blind Doppler tracking of
   unknown signals reaches the hertz level on strong broadband downlinks
   `[measured]`; each tracked signal carries an unknown constant that must be
   estimated. On a linear transponder that constant is not constant unless the
   other operator keeps a fixed frequency at the satellite, which about half
   did in one 2010 listening survey `[operator report]`.

## 1. Classical foundations

### 1.1 Guier and Weiffenbach, and Transit

Guier and Weiffenbach recorded Sputnik 1 at 20 MHz against the WWV standard;
the satellite's offset of about 1 kHz gave an audio tone that fell from roughly
1500 Hz to 500 Hz through a pass `[measured]` (one satellite, October 1957;
their own account). They first used the total swing to confirm orbital speed
and then the maximum slope of the curve to estimate the distance of closest
approach, a method taken from missile miss-distance work `[documentation]`.
Their first orbit work fitted "multiple sets of times and distances of closest
approach" from successive passes `[documentation]`.

Their later computer study with archived Sputnik 1 data, and some Sputnik 2
dual-frequency data, showed that a complete element set could be inferred to
useful accuracy from a single pass, on three conditions: nearly the whole
curve from horizon to horizon, a first-order ionospheric correction, and a
solved-for oscillator frequency and drift `[documentation]`. The unknowns
were six orbital and three system parameters `[documentation]`. The account
gives no accuracy figure, describes the orbit as approximate, and notes that
the fit needed special numerical methods for a nearly singular problem
`[documentation]`. The inverse problem, with the orbit known, has five
unknowns (two of position, three of system), and three with a stable
two-frequency transmitter `[documentation]`. That inversion became Transit.

Transit used 150 and 400 MHz `[documentation]`. Its early goal was a 0.1
nautical mile fix; a later requirement was 0.042 nmi (3 sigma) per axis at a
fixed site `[documentation]`. A single pass gave a fix of the order of 200 m
when the user's velocity and height were known `[documentation]` (Psiaki's
summary). The orbit side needed a network of tracking stations, a gravity
model that was improved over two decades, and orbit computation twice a day
during intense solar activity because of drag `[documentation]`. The lesson
for this project is that single-pass Doppler works when the problem is cut
down to two or three unknowns by good prior knowledge of everything else.

### 1.2 What one pass determines: a linearised calculation

This subsection is a theoretical calculation, not a measurement. The script
computes pass geometry for circular orbits and the Fisher
(Cramér-Rao) covariance of five parameters fitted to one pass of beacon
Doppler: time bias `t0`, constant frequency offset `f0`, cross-track ground
offset `x`, linear drift `f1` and orbit height `h`. It assumes a spherical,
non-rotating Earth, no ionosphere, and independent 1 s frequency samples with
noise `sigma_f`. It is a bound on sensitivity, not a prediction of what an
estimator achieves `[derived]`.

Key geometry (acquisition and loss at 5° elevation) `[derived]`:

| Height | Max. elevation | Slant range at closest approach | Pass length | Peak range rate | Peak Doppler rate, 145.95 / 435.65 MHz | Shift caused by 0.1 s time bias at closest approach, 145.95 / 435.65 MHz |
|---|---|---|---|---|---|---|
| 500 km | 10° | 1695 km | 333 s | 4.16 km/s | 15 / 45 Hz/s | 1.5 / 4.5 Hz |
| 500 km | 85° | 502 km | 552 s | 7.03 km/s | 52 / 156 Hz/s | 5.2 / 15.6 Hz |
| 800 km | 10° | 2366 km | 430 s | 3.57 km/s | 10 / 29 Hz/s | 1.0 / 2.9 Hz |
| 800 km | 60° | 907 km | 754 s | 6.51 km/s | 26 / 79 Hz/s | 2.6 / 7.9 Hz |
| 1400 km | 10° | 3479 km | 596 s | 2.83 km/s | 5 / 16 Hz/s | 0.5 / 1.6 Hz |
| 1400 km | 85° | 1404 km | 1145 s | 5.85 km/s | 15 / 44 Hz/s | 1.5 / 4.4 Hz |

The peak shifts agree with an AMSAT Journal table (±3.0 kHz at 145.9 MHz and
±9.0 kHz at 436 MHz for 800 km) to within 7 % `[documentation]`; the
difference is consistent with the script's neglect of Earth rotation
`[review inference]`.

Findings from the covariance `[derived]`:

- **Symmetry splits the parameters into two groups.** The Doppler curve is
  odd about closest approach. Its sensitivity to `t0` is the Doppler rate (an
  even, bell-shaped function) and to `f0` a constant (even). Its
  sensitivities to `x`, `h` and `f1` are odd. Over a symmetric full pass the
  two groups decouple: the uncertainty of `t0` is the same whether or not
  `x`, `f1` and `h` are solved for.
- **Time bias and frequency offset separate only through the curvature.**
  Their correlation over a full pass is −0.68 (80° pass) to −0.96 (15° pass)
  at 800 km. Inside ±30 s of closest approach the curve is nearly a straight
  line and the two are almost degenerate: the time-bias uncertainty is 12 to
  350 times worse than over the full pass.
- **Cross-track, height and drift are nearly one quantity.** At 800 km the
  correlation between `x` and `h` is −0.999 to −1.000, and between `x` and
  `f1` +0.98 to +0.998. A slow oscillator drift is therefore confounded with
  cross-track error, as the brief anticipated, and both with a radial error.
  With height taken from the prediction and drift free, cross-track is good
  to 0.02 to 0.2 km per hertz of noise at 435.65 MHz; with height also free
  it degrades to 0.6 to 21 km per hertz.
- **The sign of the cross-track offset is not observable** in this model,
  because the Doppler depends on the offset only through its cosine. Earth
  rotation breaks the symmetry weakly; the prediction normally supplies the
  side. With drift and height both known, near-overhead passes are the
  poorest for cross-track (0.05 to 0.09 km per hertz at 435.65 MHz, against
  0.015 to 0.035 km for lower passes); once drift or height is free, low
  passes are the poorest.

This is the same structure the literature reports. Khairallah and Kassas find
cross-track the least observable direction from one station, in simulation
and in one experiment `[modelled]` `[measured]`. Liu and co-authors report
the mirror result for single-satellite positioning: large cross-track error,
small along-track error `[modelled]` (abstract only). Sharma and Cutler note
that height information comes from the zero-Doppler crossing and total swing
`[modelled]`. Estévez's guide to strf advises fitting mean anomaly first,
because it shifts the curve in time and is the best-determined element, and
warns that fitting many elements to one pass gives a matching curve with a
wrong sky track `[operator report]`.

### 1.3 What needs several passes or stations

- **Phase 3 ranging**: six ranges determine six elements in principle; in
  practice a couple of dozen time-and-range pairs over about five days,
  preferably from stations in different directions, were used
  `[documentation]`.
- **Deng, Qin and Zhang (2024)** obtain only a coarse orbit from one pass of
  Iridium Doppler, and only after fixing semi-major axis, eccentricity and
  inclination from a public filing; three angles remain. Passes 1.4 to 1.6 h
  and 9.4 to 11.4 h apart are then associated and fitted. Results agree with
  two-line elements within 1 km and 1 m/s `[measured]` (two satellites, one
  station; the reference is itself the two-line elements).
- **Sharma and Cutler (2018)**: three and four passes within six hours at one
  station gave an initial position 30 km from the catalogue orbit for one
  CubeSat; the mean over 200 simulated orbits was 47 km `[measured]`
  `[modelled]`.
- **QO-100 (Estévez, 2022)**: 2.45 days of range-rate at about 1 cm/s from
  one receiving station left node and perigee uncertain by several degrees
  (correlation −0.99) and needed a 100 km artificial position constraint
  `[operator report]`. His own conclusion: "Having only one stations doesn't
  give very good results" (Estévez, AMSAT-UK Colloquium 2022).
- **Oda, Nakasuka and Fernando (2008)** show that a 0.15° station position
  error produces an apparent along-track offset that changes from pass to
  pass, and conclude that elements other than orbital phase need several
  passes or stations `[measured]` (one satellite).

## 2. Single-station Doppler work in the CubeSat era

| Source | Object and signal | Data | What was fitted | Result | Label |
|---|---|---|---|---|---|
| Oda et al. 2008 | CubeSat XI-IV, about 840 km, keyed CW beacon near 436.8 MHz; IC-910H in CW mode, sound card, 93 ms FFTs | passes in January 2008, one station (Kiruna) | epoch (time) shift of the elements | elements 3 weeks old: satellite about 2 s (15 km) ahead; elements 4 months old: 7 s correction, after which the residual was small | `[measured]` one satellite |
| Estévez 2019 (strf guide) | BeEagleSat, CW beacon 437.37 MHz | one pass, 29 May 2017 | frequency, then mean anomaly | RMS 223 Hz to 102 Hz; closest approach moved 4 s (28 km); two candidate objects 6 s apart could not be told apart | `[operator report]` one pass |
| Same | TW-1A, unknown signal | one pass | catalogue match | best match 33 Hz RMS; carrier 9 kHz from nominal | `[operator report]` |
| Sharma and Cutler 2018 | GRIFEX, MCubed-2; 437.485 MHz, 9600 bit/s GMSK bursts about every 10 s | 3 + 4 passes in 6 h, one station | six elements by a learning method | 30 km (GRIFEX); frequency noise treated as 200 Hz wide | `[measured]` two satellites |
| Hayek, Saroufim and Kassas | Orbcomm FM107, 137 MHz, carrier phase | one pass | epoch time adjustment, then position and velocity filter | −902 ms adjustment cut the error from over 7.1 km to about 700 m; 242 m RMS after tracking | `[measured]` one satellite |
| Khairallah and Kassas 2024 | same satellite and band | just over 6 min | position and velocity in a filter | 7.1 km and 7.3 m/s to 699 m and 1.8 m/s | `[measured]` one satellite |
| Kozhaya and Kassas 2023 | six Starlink, 11.325 GHz, unknown signal | about 800 s | epoch time per satellite, by minimising range-rate residuals; one frequency bias per satellite | hertz-level Doppler tracking; receiver located to 4.3 m (2-D) | `[measured]` six satellites |
| libre.space thread, April 2026 | S-band satellite, 2221.95 MHz | several passes | per-pass fits with rffit | RMS typically 50 Hz, 15 Hz when mean anomaly, mean motion and node are fitted per pass; frequency offset varied 0.4, 2.2 and 5.1 kHz between passes, unexplained | `[operator report]` |
| Deng et al. 2024 | two Iridium NEXT, L band | multi-day | full orbit | within 1 km of two-line elements | `[measured]` |

**Tools.** strf (Cees Bassa) records time-stamped spectrograms and fits
Doppler curves to identify satellites or determine orbits; its `rffit` fits a
transmitter frequency and selected elements to points picked from the
spectrogram `[documentation]` `[operator report]`. A community guide treats
a fit below 100 Hz RMS as a strong sign of a correct identification
`[operator report]`. ikhnos overlays the curve predicted from candidate
elements on SatNOGS waterfall images; its maintainers describe it as a check
of element sets, not a generator of them, and say the method does not use
high-accuracy calculations `[documentation]` `[operator report]`. A
contributor declined to identify an object from one faint pass because the
observation and the overlay both introduce errors `[operator report]`
(October 2025).

**Identification after shared launches.** Catalogue numbers appear hours to
days after deployment without names; owners identify their object by
comparing its Doppler with each candidate set or by telemetry
`[documentation]` (Libre Space Foundation talk, 2019). After the Transporter-1
launch it took about five weeks until the last of 140 satellites was listed
`[documentation]` (conference abstract). Los Alamos used a simple Doppler
comparison to pick its CubeSats among more than 20 objects `[documentation]`
(abstract only; method and accuracy not read).

**DopTrack (TU Delft).** Two master's theses describe a Doppler tracking
station aimed at orbits of similar quality to two-line elements, and a
portable version. Only the abstracts were read. They report a time-tagging
bias of the order of one second in the portable system, to be estimated in
the orbit fit, and performance on a par with the fixed station when the same
omnidirectional antenna is used `[measured]` (abstracts; no figures for
range-rate residuals). No DopTrack figure for time-of-closest-approach
accuracy was obtained.

**Reading across these.** Every demonstrated single-station result either
solves for one along-track parameter with everything else taken from the
catalogue, or uses several passes. Residuals in amateur practice are tens to
hundreds of hertz, which the calculation in section 5 shows is still enough
for a time bias of a few tenths of a second over a full pass
`[review inference]`.

## 3. The laser-ranging "time bias"

Laser stations must point a narrow beam, so prediction error matters. Since
drag acts along the track, prediction error appears mainly as an along-track
displacement, which the community expresses as a time bias: the time shift
of the prediction that best fits the observed ranges `[documentation]`.

- **Computation and distribution.** Herstmonceux fitted time-bias functions
  to normal-point data from the whole network and, from about 1997,
  distributed them daily by e-mail. From 2002 a server in Switzerland
  returned current values on request, recomputed every 15 minutes from data
  deposited hourly `[documentation]`. Each line gave satellite, bias in
  milliseconds, prediction set, time since the last contributing pass, number
  of passes used and the drag part `[documentation]`.
- **Sizes in that 2002 example** (one moment, about a dozen entries shown):
  −1 to +28 ms for Ajisai and Etalon with current predictions, −115 ms for
  CHAMP from the drag function, +194 ms for ERS-2 with one provider against
  −30 ms with another, and +2371 ms for Beacon-C with an old prediction set
  `[measured]`. Large values were still determined to within a few
  milliseconds `[documentation]`. The latest contributing observation was
  often less than one revolution old `[documentation]`.
- **A poorly tracked low satellite.** For STSAT-2C (300 × 1500 km, no
  on-board GNSS), 52 passes in 2015 gave time biases from −1.95 to +1.90 s
  for predictions based on two-line elements (median magnitude 0.19 s, 90th
  percentile 0.96 s) and from −11.8 to +3.2 s for predictions from sparse
  laser data (median 0.40 s) `[measured]` `[derived]`. Four independent
  estimates of the same pass, one of them made in real time during tracking,
  agreed within roughly 10 to 110 ms `[measured]` (11 passes compared).
- **Current service.** GFZ and DiGOS have run a Time Bias Service since
  November 2017 for low-orbit, geodetic, navigation and debris targets. It
  fits the trend of recent time biases per prediction and provider and
  forecasts the value for the present moment; a JSON interface feeds station
  control software `[documentation]`. The journal paper reports systematic
  trends over time for most targets and providers `[documentation]`
  (abstract, second-hand). Fast submission of each pass and overlapping
  predictions improve the forecast `[documentation]`.
- **Conversion.** One microsecond corresponds to 6 to 7 mm along-track for
  low orbits `[documentation]`; 0.1 s is therefore 0.6 to 0.7 km
  `[derived]`. (The paper giving that figure uses "time bias" for station
  clock errors of microseconds, a different quantity.)

This is the closest precedent found for a compact correction shared between
stations: one number per satellite and prediction set, with its age and the
count of observations behind it, plus a fitted trend. The typical growth rate
of time bias with prediction age was not obtained (the journal paper was not
accessible).

## 4. Signals-of-opportunity literature

- **Error model.** Element-set error is described as a few hundred metres to
  a few kilometres, mostly along-track; about 1 km at epoch and 1 to 3 km
  with daily updates `[documentation]` (statements in Khairallah and Kassas,
  partly citing others). Hayek and co-authors replace the open-loop elements
  by the same elements with a shifted epoch, estimated from ten seconds of
  argument-of-latitude tracking, then track position and velocity
  `[measured]`. Kozhaya and Kassas simply minimise each satellite's
  range-rate residual over an epoch shift `[measured]`.
- **What is and is not observable.** From one receiver, along-track position
  and radial velocity improve most; cross-track is least observable; a clock
  bias cannot be observed from Doppler alone `[modelled]` `[measured]`.
  Pseudorange does better than Doppler, and adding Doppler to pseudorange
  adds little `[modelled]`.
- **Doppler precision.** Psiaki assumes 0.01 m/s range-rate precision
  `[modelled]`. Khairallah and Kassas simulate range-rate noise variances of
  0.13 to 1.17 (m/s)² at 1 Hz `[modelled]`, which is 0.36 to 1.08 m/s, or
  0.16 to 0.49 Hz at 137 MHz `[derived]`. The blind trackers report
  hertz-level tracking at 11.3 GHz and at 137 MHz with a consumer antenna
  `[measured]` (six Starlink; one NOAA pass). One hertz is 0.027 m/s at
  11.3 GHz but 2.2 m/s at 137 MHz `[derived]`.
- **Timing sensitivity.** Psiaki's precision rule is that clock-offset
  precision equals range-rate precision divided by the peak range
  acceleration `[modelled]`. With the range accelerations at closest
  approach from the script's table 1 (11 to 107 m/s²) `[derived]`, a 5 Hz
  error at 435.65 MHz (3.4 m/s) is 0.03 to
  0.3 s from a single sample at closest approach `[derived]`, consistent
  with the table above.
- **Sharing.** In one experiment the ephemeris refined at a known receiver
  was used by a second receiver, whose position error fell from 13.5 km to
  343 m, against 6.85 km with the uncorrected elements `[measured]` (one
  satellite, one pass). This is a demonstrated case of a correction measured
  at one station serving another.
- **Unknown carrier.** A blind tracker does not know the nominal carrier, so
  its Doppler has an unknown constant per satellite that is estimated as a
  bias `[documentation]`. This is the same unknown as a beacon's oscillator
  offset or a third-party signal's uplink frequency.

## 5. Precision of a Doppler measurement on an amateur beacon

### 5.1 Thermal-noise bound

For a steady carrier observed coherently for `T` seconds the frequency bound
is `sigma_f = sqrt(3 / (2 pi² (C/N0) T³))` `[derived]`, the continuous form
of the Rife and Boorstyn bound (the 1974 paper itself was not opened).

| C/N0 | T = 0.1 s | 0.25 s | 1 s | 10 s |
|---|---|---|---|---|
| 20 dB-Hz | 1.2 Hz | 0.31 Hz | 0.039 Hz | 0.0012 Hz |
| 30 dB-Hz | 0.39 Hz | 0.10 Hz | 0.012 Hz | 0.0004 Hz |
| 40 dB-Hz | 0.12 Hz | 0.03 Hz | 0.004 Hz | 0.0001 Hz |

Two cautions. The bound applies above a signal-to-noise threshold that was
not sourced here. And the Doppler rate limits coherent time: an uncompensated
rate `R` smears one FFT bin once `T` exceeds `1/sqrt(R)`, which is 0.08 to
0.4 s for the peak rates in section 1.2 `[derived]`. Removing the predicted
Doppler first restores long integration, since only the error of the
prediction remains.

The practical conclusion is that any carrier strong enough to be seen in a
0.1 to 0.25 s spectrogram is measurable to about 1 Hz or better as far as
noise is concerned `[derived]`.

### 5.2 Turning real beacons into a carrier estimate

- **Keyed CW.** Oda and co-authors used FFT peaks every 93 ms and kept only
  the long Morse elements from the middle of each frame onward, because the
  frequency was disturbed at the start of a frame `[measured]`. Estévez
  calls a CW beacon with high duty cycle ideal for Doppler work
  `[operator report]`. On QO-100's keyed beacon a phase-locked loop could
  lock only on the long tones at the end of each transmission
  `[operator report]`.
- **BPSK.** Estévez tracks the 400 baud beacon with a Costas loop
  `[operator report]`. The usual alternative, a nonlinearity that strips the
  modulation, costs signal-to-noise ratio `[documentation]` (noted by
  Kozhaya and Kassas; the squaring-loss figures were not sourced).
  Half-cycle phase ambiguity appears as phase jumps `[operator report]`.
- **FSK and GMSK telemetry.** Sharma and Cutler extracted Doppler, time and
  symbol rate from 9600 bit/s GMSK bursts by cyclostationary features,
  without decoding, and treated the result as 200 Hz-wide noise `[measured]`.
  Decoding needed about 13 dB energy per bit to noise density; the feature
  extraction did not `[documentation]`.
- **Unknown repetitive signals.** Correlating successive spectra against a
  learned template tracks Doppler without a carrier `[measured]`.

### 5.3 Separating oscillator behaviour from orbital Doppler

A constant offset is separated by the curve's shape, as section 1.2 shows,
at a cost that depends on how much of the curve is seen. Guier and
Weiffenbach solved for frequency and drift as system parameters
`[documentation]`. Real spacecraft oscillators can be far from constant:

| Case | Behaviour | Label |
|---|---|---|
| Moderate | Uplink-to-downlink relation of a linear transponder set once to 25 Hz or better, touched up a few times a year for ageing and temperature | `[documentation]` AMSAT Journal 2010 |
| Severe | AO-73 telemetry beacon drifted about 600 Hz down in one sunlit pass and 800 Hz up in one eclipse pass | `[measured]` one satellite, two passes, 2013 |
| Worst reported | Same satellite: sudden steps of 1.0 to 1.5 kHz; passband up to 15 kHz high depending on temperature; receiver board swings about 30 °C per orbit | `[operator report]` `[documentation]` |
| Geostationary | QO-100 beacons about 144 Hz above nominal from the transponder oscillator, with daily drift that distorts the single-beacon Doppler curve | `[operator report]` |

A drift of 700 Hz across a 600 s pass is about 1.2 Hz/s `[derived]`. If it
is linear it mainly corrupts the cross-track estimate; if it is curved or
stepped it corrupts the time bias too `[review inference]`.

The ionosphere adds a further term that is antisymmetric about closest
approach. From Miller's delay figures for 145 MHz (0.4 km at night and 2 km
by day at zenith, about three times that at the horizon) the range-rate is
about 2 to 20 m/s at 145.95 MHz (1 to 10 Hz) and 0.2 to 2 m/s at 435.65 MHz
(0.3 to 3 Hz) `[derived]`. Those figures are for a high-orbit satellite above the whole
ionosphere, so they are upper values for a low orbit `[review inference]`.
Being antisymmetric, the term falls in the cross-track and drift group, not
the time-bias group `[review inference]`.

The receiver matters as well. A ±0.5 ppm reference is ±73 Hz at 145.95 MHz
and ±218 Hz at 435.65 MHz `[derived]`; it is absorbed by the frequency
offset parameter as long as it is steady through the pass.

### 5.4 How much of a pass is needed for ±0.1 s

One-sigma time bias per hertz of measurement noise, 1 s samples, ranges over
heights of 500 to 1400 km and maximum elevations of 15° to 80° `[derived]`.
"Noise allowed" is the noise that yields 0.1 s.

| Data used | Solved for | 145.95 MHz: s per Hz | Noise allowed | 435.65 MHz: s per Hz | Noise allowed |
|---|---|---|---|---|---|
| Whole pass | t0, f0 (and any of x, f1, h) | 0.003 to 0.033 | 3 to 36 Hz | 0.001 to 0.011 | 9 to 108 Hz |
| Acquisition to 60 s after closest approach | t0, f0, x, f1 | 0.006 to 0.41 | 0.25 to 16 Hz | 0.002 to 0.14 | 0.7 to 48 Hz |
| Acquisition to closest approach | t0, f0, x, f1 | 0.009 to 0.78 | 0.13 to 11 Hz | 0.003 to 0.26 | 0.4 to 33 Hz |
| Acquisition to 60 s before closest approach | t0, f0, x, f1 | 0.028 to 1.6 | 0.06 to 3.6 Hz | 0.009 to 0.53 | 0.2 to 11 Hz |
| Same | t0, f0, x (drift assumed zero) | 0.017 to 0.15 | 0.7 to 6 Hz | 0.006 to 0.050 | 2 to 18 Hz |
| Same | all five | 0.6 to 7.2 | not practical | 0.2 to 2.4 | 0.04 to 0.5 Hz |
| ±60 s around closest approach | t0, f0 | 0.010 to 2.1 | 0.05 to 11 Hz | 0.003 to 0.72 | 0.14 to 31 Hz |
| First 120 s | t0, f0, x, f1 | 1.8 to 180 | not practical | 0.6 to 60 | not practical |
| First 120 s | t0 only (f0 known) | 0.010 to 0.16 | 0.6 to 10 Hz | 0.003 to 0.053 | 1.9 to 30 Hz |

The worst figures in each row belong to low passes of high satellites, where
the Doppler-rate bell is wide and flat.

Reading the table:

- Over a whole pass, measurements as coarse as the published amateur fits
  (15 to 100 Hz RMS at 437 MHz) reach 0.1 s or better for all but low passes
  of high satellites, as far as random error goes.
- A correction wanted before closest approach, in time to help the same
  pass, needs a few hertz of noise and a well-behaved oscillator, or prior
  knowledge. The most valuable prior is the beacon's rest frequency: with it,
  the first two minutes are enough. Its required accuracy is the last column
  of the section 1.2 table, 0.5 to 16 Hz for 0.1 s.
- Systematic errors do not average: clock error maps one-for-one into time
  bias; a frequency step during the pass does not fit any of the five
  parameters.

### 5.5 Published examples against this calculation

Oda's corrections of 2 s and 7 s were resolved with a 93 ms FFT and an
ordinary transceiver `[measured]`. Estévez resolved a 4 s shift with 100 Hz
residuals from one pass `[operator report]`. Neither states an uncertainty.
Hayek and co-authors estimated −0.90 s from ten seconds of carrier-phase
data with a disciplined reference `[measured]`. No published example was
found that demonstrates ±0.1 s from an amateur beacon with a stated
reference; the laser-ranging comparison (10 to 110 ms agreement between
methods) is the nearest evidence that the quantity is well defined at that
level.

### 5.6 Station timing

A station clock or recording-latency error cannot be distinguished from an
along-track time bias. Sharma and Cutler had 0 to 8 s start-up bias per
recording and removed it by aligning to the catalogue curve, which gave up
any measurement of the true time bias `[measured]`. The DopTrackBox thesis
reports a bias of about 1 s `[measured]` (abstract). For 0.1 s the whole
chain, including audio buffering, must be known to a few tens of
milliseconds `[review inference]`.

## 6. Radar-like sounding through a transponder

### 6.1 Amateur precedents

- **Phase 3 command-station ranging (AO-10, AO-13, AO-40).** A continuous
  255-bit pseudo-random sequence at 400 bit/s PSK was sent up and correlated
  on return; the period of 0.64 s gave 96,000 km unambiguous range
  `[documentation]`. With the transponder off, the flight computer
  demodulated the uplink and re-keyed it onto the beacon, a regenerative
  turn-around `[documentation]`. Bit timing was resolved to about 200 ns
  (30 m); the error budget was 10 m for modem and software, 30 m for the
  radios, 50 m for propagation on strong signals and 350 m on the weakest
  `[documentation]`. The equipment delay, equivalent to 1446 km in the worked
  example, was calibrated out `[documentation]`. The correlation still worked
  at about one-twentieth of the weakest signal usable for telemetry
  `[documentation]`. At 145 MHz the ionosphere dominated: two weeks of AO-10
  ranging left about 5 km RMS, mostly below 30° elevation `[measured]`. After
  AO-13's first motor burn the ranged elements matched the later official
  set to 0.16° in inclination and 0.1 km in semi-major axis `[measured]`
  (one burn). The same article says OSCAR 6 was ranged in 1973 with
  slow-scan television equipment `[documentation]` (second-hand; that
  reference was not read).
- **QO-100 narrowband (Estévez, 2019 and 2022).** One-way beacon Doppler
  through the non-inverting transponder is about 5 parts in 10⁹ peak to peak
  `[operator report]`, 52 Hz at 10.49 GHz `[derived]`, and is contaminated by
  the transponder oscillator. The phase difference of two beacons 245 kHz
  apart cancels that oscillator and gives the transmitter-satellite-receiver
  range with an unknown constant; its derivative gave range-rate at about
  1 cm/s with 100 s integration `[operator report]`. Published elements were
  found poor for predicting geostationary Doppler `[operator report]`.
- **QO-100 wideband ranging (Estévez, June 2020).** A 255.75 kchip/s code
  filtered to 1.35 MHz and repeating every 400 ms, sent with a 100 W
  amplifier and a 24 dBi dish, returned at about 2.5 dB signal-plus-noise to
  noise, and gave about 1 m RMS code noise `[operator report]`. Measured
  one-way range was 38,234,322 m and 120 m more 52 minutes later
  `[operator report]`. Transmit-to-receive timing had a repeatable 93-sample
  offset found by loop-back; an unmodelled sample-clock error could still
  amount to hundreds of metres `[operator report]`. An earlier experiment by
  DK3SB used 10 kchip/s and reached about 1 km `[operator report]`
  (second-hand).
- **Moon echoes.** WSJT-X has an Echo mode for measuring one's own lunar
  echoes, with automatic Doppler tracking `[documentation]` (introduction
  only read). It shows that self-echo measurement is ordinary amateur
  practice where the delay is seconds.
- **Low-orbit linear transponders.** No documented ranging or echo-delay
  measurement by a user station was found. This is an absence in the pages
  reached, not evidence that none exists.

### 6.2 Professional practice

Deep-space and near-Earth ranging uses either sequential tones or a
pseudo-noise code built on a range clock, standardised as CCSDS 414.1-B-2
`[standard]` (cited through the DSN handbook; the standard was not opened).
A transponder either turns the signal around transparently or regenerates
it; regeneration performs better `[documentation]`. Thermal range error for
a range clock of frequency `f_RC` is
`c / (f_RC sqrt(32 pi² T P_R/N0))` `[documentation]` (DSN 810-005 module
214, eq. 85, with unit correlation factors). Standard chip rates are 1.5 to
24 MHz `[documentation]`.

Scaled to tones that fit an SSB passband `[derived]`:

| Tone | P/N0 | 1 s | 10 s | 60 s |
|---|---|---|---|---|
| 300 Hz | 20 dB-Hz | 5.6 km | 1.8 km | 0.73 km |
| 1000 Hz | 20 dB-Hz | 1.7 km | 0.53 km | 0.22 km |
| 1000 Hz | 30 dB-Hz | 0.53 km | 0.17 km | 0.07 km |
| 2400 Hz | 30 dB-Hz | 0.22 km | 0.07 km | 0.03 km |

Noise is again not the limit. Calibration is: a timing error `dt` in the
loop is `c dt / 2` of range, so one 48 kHz audio sample (20.8 µs) is 3.1 km
and 1 ms is 150 km `[derived]`. The Phase 3 system and the QO-100 experiment
both had to measure and subtract their own equipment delay
`[documentation]` `[operator report]`. A single tone is ambiguous at half
its wavelength (150 km for 1 kHz) `[derived]`; codes or several tones
resolve this.

### 6.3 What two-way Doppler through a transponder measures

For the same station on uplink and downlink, to first order in range rate
`[derived]` (script, table 5):

- inverting transponder: received offset =
  −(range rate / c) × (f_down − f_up) + translation-oscillator error;
- non-inverting: −(range rate / c) × (f_down + f_up) + the same error.

Estévez gives the equivalent decomposition for QO-100: the uplink
contributes 0.23 of the downlink Doppler, and each beacon's Doppler mixes a
through-path term with a downlink-only term weighted by the oscillator
frequency `[operator report]`.

| Transponder | Uplink / downlink | Equivalent one-way carrier | Loop shift at 6.5 km/s | Beacon-like downlink shift |
|---|---|---|---|---|
| U/V inverting (AO-73 band centre) | 435.14 / 145.96 MHz | −289 MHz (sign reversed) | +6.3 kHz | −3.2 kHz |
| V/U inverting (RS-44 band centre) | 145.965 / 435.64 MHz | +290 MHz | −6.3 kHz | −9.4 kHz |
| V/A non-inverting (AO-7 mode A) | 145.90 / 29.45 MHz | +175 MHz | −3.8 kHz | −0.6 kHz |
| S/X non-inverting (QO-100) | 2400.25 / 10489.75 MHz | +12,890 MHz | not applicable | not applicable |

What the loop adds to a beacon `[review inference]`:

1. It measures the translation error, which is what decides where an uplink
   lands. A beacon generated by a different oscillator cannot give this.
2. The transmitted frequency and waveform are the station's own, so the
   estimator can be matched and coherent, unlike a keyed or modulated
   beacon.
3. On a U/V satellite the loop has twice the Doppler leverage of the 2 m
   beacon; on a V/U satellite it has two-thirds of the 70 cm beacon's.
4. It has the same single-pass observability as a beacon: one curve, one
   unknown offset. It does not by itself separate oscillator error from
   orbit error any better.
5. The station's own reference error enters as (f_up + f_down) × fractional
   error for an inverting transponder, ±290 Hz at ±0.5 ppm `[derived]`, and
   is not separable from the satellite's error without an external standard.
6. The delay gives range, which is new information (next section).

Two tones through the same transponder cancel the oscillator, but their
differential Doppler is only 0.02 to 0.05 Hz for audio spacings `[derived]`.
At audio spacing a tone pair is a ranging signal, not a Doppler one.

### 6.4 What range adds

Sensitivity of range to time bias is the range rate. One range measurement
with 1 km error gives the time bias to 0.14 to 0.27 s at acquisition and
0.15 to 0.44 s midway up, across 500 to 1400 km and 15° to 80° passes; 5 km
gives 0.7 to 2.2 s `[derived]`. The value is immediate, does not wait for
the inflection, and is unaffected by any oscillator. At closest approach the
range rate is zero and range instead gives the cross-track and height
combination directly `[derived]`. Kassas's group finds range-type
measurements better than Doppler for tracking the orbit `[modelled]`.

So a few hundred metres to a kilometre of calibrated range, once, early in
a pass, is worth about as much as a whole pass of good Doppler for the time
bias `[review inference]`.

### 6.5 Full duplex, delay and desensitisation

Round-trip delay is 3.3 to 9.4 ms at closest approach on high passes and
14 to 26 ms at 5° elevation for 500 to 1400 km `[derived]`, and about 255 ms
at QO-100 `[derived]` from the measured range. A radio that cannot receive
while it transmits cannot hear a low-orbit echo; this review did not check
the duplex capability or turn-around time of the IC-7100 in Icom's
documentation. A separate receiver on the downlink band is then needed, with
the timing of both paths referred to one clock.

Reported problems are from operators `[operator report]`:

- The third harmonic of a 145 MHz uplink falls at 435 to 438 MHz. One
  operator's 2 m uplink completely blocked his 435 MHz downlink on FO-29 with
  two different receivers, while U/V satellites gave no trouble (2014).
- Suggested remedies are a low-pass filter on the 2 m transmitter, a
  diplexer or band-pass filter ahead of the 70 cm receiver, crossed
  polarisation and antenna separation. One contributor judged that keeping
  the fundamental out of a wideband receiver matters more than the harmonic.
- A filter whose passband includes 435 MHz cannot remove a harmonic that is
  already on 435 MHz (a software-radio user group post, second-hand: seen
  only in a search-result summary).

With RS-44's bands (uplink 145.935 to 145.995 MHz, downlink 435.610 to
435.670 MHz) `[documentation]` the third harmonic lies at 437.8 to 438.0
MHz, about 2.2 MHz above the downlink `[derived]`, so fundamental overload
and transmitter noise are the likelier mechanisms there
`[review inference]`.

### 6.6 What is specific to a geostationary satellite

- There is no pass and no inflection, so the time-bias idea has no direct
  equivalent. The daily Doppler is tens of hertz at 10 GHz and is smaller
  than the transponder's oscillator drift `[operator report]`.
- The transponder oscillator is removed by referencing to the beacons. A
  free-running station corrected this way would be left with about 50 Hz
  `[operator report]`.
- The echo arrives after a quarter of a second, and uplink and downlink use
  separate chains, so self-monitoring is natural and is mandatory
  `[documentation]`.
- One receiving station gives a poorly conditioned orbit even with
  centimetre-per-second data `[operator report]`.
- Station-keeping burns (one of about 0.6 m/s seen in range-rate) reset the
  orbit `[operator report]`.

## 7. Low-impact probing and etiquette

What the guidance says:

- **Monitor your own downlink.** AMSAT's beginner series treats linear
  transponder work as full duplex and says the common practice is to listen
  for your own signal first `[documentation]` (AMSAT Journal, 2011). On
  QO-100 full duplex is mandatory `[documentation]` (AMSAT-DL guidelines,
  page dated 19 October 2018 with a later band-plan extension).
- **Power.** Use only enough uplink power for a readable downlink; excess
  power pumps the transponder's gain control and reduces everyone else's
  signal, and a single over-powered uplink is enough to do so
  `[documentation]`. FUNcube-1 guidance was at most 5 W to a 7 dBi antenna
  against a 300 mW transponder `[documentation]` (2013). On QO-100 no
  downlink may be stronger than the beacon, and an on-board monitor marks
  offenders, who must reduce power at once `[documentation]`.
- **Finding yourself.** The same AMSAT article recommends sending a few CW
  dits in the middle of the passband while tuning the receiver
  `[documentation]`. The 2010 article on computer tuning presents as an
  advantage that nobody drags a sustained tone across a contact in progress
  `[documentation]`. Short keyed test signals are accepted; swept carriers
  are disliked.
- **Mode.** FM and other wide constant-carrier modes are to be avoided on
  linear transponders because they take a large share of output power
  `[documentation]`. QO-100 limits narrowband signals to 2.7 kHz and keeps
  guard bands at the beacons `[documentation]`.
- **Unattended operation.** QO-100 allows unmanned or automatic stations
  only for disaster communication with permission `[documentation]`. No
  equivalent written rule for low-orbit AMSAT transponders was found; that
  is a gap, not a permission.
- **Precedent for a wideband probe.** Estévez shaped his ranging signal to
  occupy one standard channel, chose a free channel, transmitted for a few
  minutes, and identified in Morse `[operator report]`.

No AMSAT text was found that addresses spread or below-noise probe signals,
duty cycle limits, or a numerical power ratio to the beacon for low-orbit
satellites. The Phase 3 ranging signal worked about 13 dB below the weakest
telemetry signal `[documentation]`, and the tables in sections 5 and 6 show
that frequency and delay precision remain ample at 20 dB-Hz `[derived]`.
Together these suggest a probe can sit well below a normal contact's level,
but no source demonstrates this on a shared amateur transponder
`[review inference]`.

Status of linear transponders, from AMSAT's list last updated 21 February
2026 `[documentation]`: AO-7 (sunlight only, modes A and B), AO-73
(transponder in eclipse), FO-29 (scheduled), RS-44, MO-122, TO-108
(intermittent, about 2 s on and 5 s off), JO-97 (telemetry inoperative), and
QO-100. Listed beacons: RS-44 CW at 435.605 MHz, FO-29 CW at 435.795 MHz,
AO-73 1200 bit/s BPSK at 145.935 MHz, MO-122 1200 bit/s BPSK at 435.800 MHz,
TO-108 CW at 145.910 MHz (currently carrier only), AO-7 at 29.502 MHz.

## 8. Other users' signals

**What they share.** Every signal in the passband passes through the same
translation oscillator and the same downlink path to the listening station
`[review inference]`.

**What differs.** The frequency at the satellite depends on how each
operator tunes:

- Under computer control of both uplink and downlink (the "One True Rule",
  implemented as full Doppler tuning in common tracking programs), the
  signal holds a constant frequency at the satellite `[documentation]`. To a
  listener it then behaves exactly like a beacon of unknown rest frequency:
  its curve carries the listener's downlink Doppler plus a constant
  `[review inference]`.
- Under manual rules the operator adjusts only the higher band, or tunes to
  keep their own downlink steady, with one-off corrections at each
  transmission `[documentation]`. The signal then walks at the satellite by
  some part of that operator's own Doppler, and jumps between transmissions
  `[review inference]`.
- A 2010 listening survey on three satellites found about half of stations
  using computer tuning `[operator report]` (one author, not quantified
  further). Manual operation spreads uplinks over a few hundred hertz to a
  few kilohertz during a contact `[documentation]`.
- Each computer-tuned station's constancy at the satellite is only as good
  as its own elements, clock and calibration `[review inference]`.

**What can be estimated blindly, with literature support.**

- A carrier-bearing or repetitive signal can be Doppler-tracked without
  knowing its content, with an unknown constant per emitter `[measured]`
  (Kozhaya and Kassas; strong signals, directional or good antennas).
- Cyclostationary features give frequency and timing of digital bursts
  below the decoding threshold `[measured]` (Sharma and Cutler; one station,
  two satellites, 200 Hz noise).
- CW with long elements, and steady FT8 or FT4 tones, are the amateur
  signals closest to those cases `[review inference]`. SSB voice has no
  carrier; no source was found for blind Doppler estimation from suppressed
  carrier voice to hertz accuracy.

**What was not found.** No paper or developer report was found on
estimating a common drift rate across many transponder users, on tracking
the passband's noise pedestal edges, or on any use of third-party signals to
correct an orbit prediction for an amateur satellite. The search for
cyclostationary and blind methods specific to this case could not be run.

**Honest limits** `[review inference]`:

- A third-party signal is at best a beacon with unknown offset and an
  unknown tuning history, available for seconds to tens of seconds. Section
  5.4 shows that short windows with free offset give almost no time-bias
  information.
- A consensus across several signals could reject the manual tuners, since
  computer-tuned signals all show the same Doppler rate at the listener.
  That rate differs from the predicted rate by the time bias multiplied by
  the curve's second derivative, which is zero at closest approach and
  small elsewhere, so the measurement is weak.
- A decoded FT8 or FT4 message identifies its sender but not the sender's
  position unless a locator is included, so the sender's own Doppler cannot
  generally be removed.
- Using other people's transmissions adds no load to the transponder, which
  is its one clear advantage.

## 9. Decision-directed refinement and shared corrections

**The measurement.** Each message a station decodes has a measured
frequency, drift and arrival time. After the open-loop correction, a time
bias `dt` leaves a frequency residual of `dt` times the applied Doppler rate
and a drift residual of `dt` times its derivative; a translation or
reference error leaves a constant `[derived]` (first-order expansion). For
a looped path with a 290 MHz equivalent carrier, 0.1 s of bias is 1 to
10 Hz near closest approach `[derived]`, which is of the order of the
modem's narrowest tone spacings. A sequence of decodes spread across a pass
therefore samples the same curve as a beacon would, with the station's own
well-defined waveform `[review inference]`.

**Precedents.**

- Laser stations estimate the time bias in real time from their own returns
  and use it for the rest of the pass; in one comparison the real-time
  values agreed with post-processing to about 15 to 80 ms `[measured]` (five
  passes). The network then shares the value (section 3).
- Hayek and co-authors estimate an epoch adjustment from the first ten
  seconds of tracking and use it to initialise the rest `[measured]`.
- Amateur full-Doppler-tuning practice already stores one calibrated
  uplink-to-downlink relation per transponder and revises it a few times a
  year `[documentation]`.
- Fitted element sets from strf are posted on community forums after
  launches `[operator report]`.

No precedent was found for amateur stations exchanging a time bias or
translation offset as a short text for use on a linear transponder.

**Minimal parameterisations that the sources support.**

| Parameters | Supported by | Valid for | Caveats |
|---|---|---|---|
| Time bias only | Laser ranging; Oda 2008; Kozhaya and Kassas | One pass to a few revolutions | Station clock error is included in it; cross-track and height errors alias into it differently on each pass |
| Time bias and its rate (a trend) | Laser-ranging time-bias functions and trend forecasts | Days, while drag behaves | Growth rate not quantified here |
| Mean anomaly, then mean motion | strf practice | Until the next manoeuvre or drag change | Needs several passes for mean motion; the drag term should not be fitted from Doppler, per one strf contributor |
| Time bias and one frequency constant | Section 1.2; every beacon fit | One pass | The constant mixes satellite and station oscillators |
| Add cross-track | Section 1.2 | One pass, if the oscillator drift is small | Confounded with drift, height and ionosphere |

A time shift of the whole predicted pass is not identical to an epoch shift
of the elements: the Earth turns under the orbit by up to 0.46 km per second
of shift `[derived]`, which is negligible for shifts of a few seconds.

What a shared correction must carry, by analogy with the laser-ranging
record `[review inference]`: which element set it refers to (epoch or
identifier), the bias, the time of the measurement, and some count or
quality figure. A translation offset can be shared only if each station
knows its own reference error.

## Implications for the four compensation routes

**Open-loop prediction (route 1).** The sources support treating the
dominant error of a catalogue prediction as one along-track number that
grows with age. Reported sizes of that number span 0.1 to 2 s for typical
and sparsely tracked cases and several seconds for elements weeks old or
shortly after deployment. Whether it stays below what the modem's own search
can absorb is a question for the prediction-accuracy review; this review
only shows that a single measured number can remove most of it, and that
professional networks share exactly such a number.

**Beacon Doppler (route 2).** A whole pass of even coarse beacon
measurements bounds the time bias well below 0.1 s in the random-error
sense. The constraints are elsewhere: the correction arrives late in the
pass unless the beacon's rest frequency is known beforehand; some beacons
drift or step by hundreds of hertz; station time tagging must be trusted to
tens of milliseconds; and a beacon says nothing about the transponder's
translation error unless both come from one oscillator, which was not
established for any satellite here. A beacon measurement from one pass is
most useful for the next passes.

**Radar-like sounding (route 3).** Looped Doppler gives the translation
error directly and the same single-pass orbit information as a beacon.
Delay gives range, which fixes the time bias early in a pass and without
regard to oscillators, provided the station's own loop delay is calibrated
to tens of microseconds. Thermal noise would permit a probe far below normal
signal levels. The costs are a second receive path, desensitisation on V/U
satellites, and the absence of any documented precedent or written guidance
for such probes on low-orbit amateur transponders. The etiquette that does
exist points to short, narrow, low-power transmissions that the operator
monitors, and on QO-100 to attended operation below beacon level.

**Other users' signals (route 4).** Supported in principle by the blind
tracking literature, unsupported by any demonstration on a linear
transponder. Each signal has an unknown offset and an unknown tuning
history, and is brief. The route may help confirm that the satellite is
present and roughly where expected in frequency; the evidence does not
support relying on it for a time bias.

**Feeding back.** The laser-ranging model (measure during the pass, publish
the bias with its age, forecast its trend) and the signals-of-opportunity
experiments (a correction from one receiver improving another's result) are
the two demonstrated patterns. Decoded messages as measurements are a
natural extension with no direct precedent found.

## What this review could not establish

- **DopTrack results.** Only two thesis abstracts were read; the full
  theses (107 MB and 231 MB) exceeded the fetch limit, and the project site
  had an expired certificate. No figures for Delfi-C3 time-of-closest-
  approach or range-rate residuals were obtained.
- **Growth rate of time bias with prediction age.** Bauer and Steinborn
  (2019) is behind a login; only its abstract was seen through a catalogue.
- **A published ±0.1 s demonstration from an amateur beacon** with a stated
  time and frequency reference. None was found.
- **Carrier recovery losses** (squaring loss, decision-directed loops) and
  the threshold of the frequency bound: the planned search could not run;
  Rife and Boorstyn (1974) was not opened.
- **Professional turn-around ranging of geostationary satellites** (tone
  systems, single- versus two-station observability): not searched. CCSDS
  414.1-B was not opened; its content is cited through the DSN handbook.
- **Echo-delay or ranging experiments on low-orbit amateur transponders**,
  the 1973 OSCAR 6 ranging reference, and DK3SB's QO-100 ranging: not found
  or only second-hand.
- **Whether any satellite's beacon and transponder share an oscillator**,
  which decides whether a beacon measurement predicts the translation error.
- **Third-party-signal methods** for SSB, CW and FT8 traffic in a shared
  passband, including cyclostationary estimators and pedestal-edge
  tracking: not searched; nothing found in what was read.
- **Tracking-program calibration files and their sharing** (for example
  SatPC32's per-satellite frequency file), **FT4/FT8 practice through linear
  satellites**, and **the SIDLOC beacon proposal**: not searched.
- **Written AMSAT guidance for low-orbit satellites** on test carriers,
  probe signals, automatic stations and power relative to the beacon. The
  AMSAT-BB thread that addresses excess uplink power refused the fetch.
- **Single-station theses and papers not reached**: Dykstra (University of
  Texas) and two papers by Spiridonov and co-authors (refused or timed out);
  the Los Alamos paper beyond its abstract.
- **IC-7100 duplex behaviour and turn-around time**: not checked.
- **Real signal levels** of the listed beacons at an omnidirectional
  antenna, which decide whether section 5's bounds are reachable: outside
  this review.
- The covariance in section 1.2 ignores Earth rotation, the ionosphere and
  non-linear oscillator drift. It bounds random error only.

## Sources

Marks: **opened** (relevant part read), **abstract only**, **second-hand**
(named intermediary).

### Classical foundations

- W. H. Guier and G. C. Weiffenbach, "Genesis of Satellite Navigation,"
  Johns Hopkins APL Technical Digest 18(2), 1997, pp. 178–181.
  <https://secwww.jhuapl.edu/techdigest/Content/techdigest/pdf/V18-N02/18-02-Guier.pdf>
  — **opened**.
- R. J. Danchik, "An Overview of Transit Development," Johns Hopkins APL
  Technical Digest 19(1), 1998, pp. 18–26.
  <https://secwww.jhuapl.edu/techdigest/Content/techdigest/pdf/V19-N01/19-01-Danchik.pdf>
  — **opened** (requirements, accuracy history, perturbations).
- M. L. Psiaki, "Navigation using carrier Doppler shift from a LEO
  constellation: TRANSIT on steroids," NAVIGATION 68(3), 2021, pp. 621–641,
  DOI 10.1002/navi.438 (confirmed on Crossref).
  <https://navi.ion.org/content/navi/68/3/621.full.pdf> — **opened**
  (introduction, assumptions, precision scaling).

### Doppler-based orbit and element refinement

- Y. Oda, S. Nakasuka and P. Fernando, "A Correction Method of Orbit
  Elements Using Amateur Radio Facilities for Nano-Satellites," Space
  Technology Japan 7, 2008, pp. 33–36, DOI 10.2322/stj.7.33 (J-STAGE page
  and Crossref). <https://www.jstage.jst.go.jp/article/stj/7/0/7_0_33/_article/-char/en>
  — **opened** (full text, in Japanese).
- S. Sharma and J. W. Cutler, "Kernel Embedding Approaches to Orbit
  Determination of Spacecraft Clusters," arXiv:1803.00650, 2018.
  <https://arxiv.org/abs/1803.00650> — **opened** (experimental section).
- R. Deng, H. Qin and Y. Zhang, "Non-Cooperative LEO Satellite Orbit
  Determination Using Single Station for Space-Based Opportunistic
  Positioning," Remote Sensing 16(5), 912, 2024, DOI 10.3390/rs16050912
  (printed on the article and confirmed on Crossref).
  <https://mdpi-res.com/d_attachment/remotesensing/remotesensing-16-00912/article_deploy/remotesensing-16-00912.pdf>
  — **opened**.
- N. Khairallah and Z. M. Kassas, "Ephemeris Tracking and Error Propagation
  Analysis of LEO Satellites With Application to Opportunistic Navigation,"
  IEEE Transactions on Aerospace and Electronic Systems 60(2), 2024,
  pp. 1242–1259, DOI 10.1109/TAES.2023.3325797 (confirmed on Crossref).
  <https://people.engineering.osu.edu/media/document/2024-04-15/kassas_ephemeris_tracking_and_error_propagation_analysis_of_leo_satellites_with_application_to_opportunistic_navigation.pdf>
  — **opened**.
- S. Hayek, J. Saroufim and Z. M. Kassas, "Ephemeris Error Modeling in
  Opportunistic LEO Satellite Tracking with Pseudorange and Doppler
  Measurements" (conference paper; venue and year not confirmed from the
  copy read).
  <https://people.engineering.osu.edu/sites/default/files/2023-10/Kassas_Ephemeris_error_modeling_in_opportunistic_LEO_satellite_tracking_with_pseudorange_and_Doppler_measurements.pdf>
  — **opened**.
- S. E. Kozhaya and Z. M. Kassas, "Positioning with Starlink LEO Satellites:
  A Blind Doppler Spectral Approach" (conference paper, about 2023; venue
  not confirmed).
  <https://people.engineering.osu.edu/sites/default/files/2023-08/Kassas_Positioning_with_Starlink_LEO_satellites_A_blind_Doppler_spectral_approach.pdf>
  — **opened**.
- S. Kozhaya, H. Kanj and Z. M. Kassas, "Blind Doppler Tracking and
  Positioning with NOAA LEO Satellite Signals" (conference paper; venue not
  confirmed).
  <https://people.engineering.osu.edu/sites/default/files/2023-10/Kassas_Blind_Doppler_Tracking_and_Positioning_with_NOAA_LEO_Satellite_Signals.pdf>
  — **opened** (abstract and experiment section).
- Q. Liu et al., "Geometric Performance Analysis of Doppler-Based
  Positioning with a Single LEO Satellite," arXiv:2603.19499, 2026.
  <https://arxiv.org/abs/2603.19499> — **abstract only**.
- N. Dallmann et al., "On-Orbit Ephemeris Determination with Radio Doppler
  Validation," Los Alamos report LA-UR-16-20763, for the Small Satellite
  Conference 2016. <https://www.osti.gov/servlets/purl/1237417> —
  **abstract only**.
- A. Hornig and D. Fritsch, "An opensource method for fast preliminary
  identification and orbit-determination of individual (cube/small)
  satellites in super-clusters deployed from rideshare launches," 72nd
  International Astronautical Congress, 2021, paper 66524.
  <https://p.iafastro.directory/iac/paper/id/66524/abstract-pdf/IAC-21,B6,IP,2,x66524.brief.pdf>
  — **abstract only**.
- D. van Oijen, "Evaluation and Design of the DopTrackBox Concept," MSc
  thesis, TU Delft, 2025.
  <https://repository.tudelft.nl/record/uuid:6bc77cd9-47d4-47d5-b8f8-77f50e279290>
  — **abstract only**.
- A. Sprenkels, "Portable Doppler Tracking Ground Station," MSc thesis, TU
  Delft, 2023.
  <https://repository.tudelft.nl/record/uuid:c0dc901a-e7b5-4e55-9a49-e82d22451ec7>
  — **abstract only**.

### Tools and developer reports

- C. Bassa, strf, source repository README.
  <https://github.com/cbassa/strf> — **opened**.
- D. Estévez, "An STRF crash course," 3 January 2019.
  <https://destevez.net/2019/01/an-strf-crash-course/> — **opened**.
- M. Jessop, "Setting up STRF Capture & Processing" (gist, last active
  October 2025).
  <https://gist.github.com/darksidelemm/861cef5e35d5679684932666d4de8ad2>
  — **opened**.
- A. Damkalis, "Satellite Hunting: NORAD ID Assignment," Libre Space
  Foundation, Open Source CubeSat Workshop 2019 slides.
  <https://events.libre.space/event/3/contributions/79/attachments/54/75/satnogs_norad_id_oscw_2019.pdf>
  — **opened**.
- ikhnos project page. <https://gitlab.com/adamkalis/ikhnos> — **opened**
  (project description only).
- Libre Space community threads: "Varying S-Band frequency offsets," April
  2026, <https://community.libre.space/t/varying-s-band-frequency-offsets/14602>;
  "Observations analysis," October 2025,
  <https://community.libre.space/t/observations-analysis/13888>; "Fun
  playing with strf," 2019–2025,
  <https://community.libre.space/t/fun-playing-with-strf/4229> — **opened**.
- WSJT-X User Guide, version 2.6.1.
  <https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.6.1.html> —
  **opened** (introduction and release notes only; Echo-mode section not
  reached).

### Laser-ranging time bias

- R. Wood and W. Gurtner, "Herstmonceux/Bern Timebias Service," 13th
  International Laser Ranging Workshop, 2002.
  <https://ilrs.gsfc.nasa.gov/lw13/docs/papers/auto_wood_1m.pdf> —
  **opened**.
- Y.-R. Kim, E. Park, D. Kucharski and H.-C. Lim, "Time bias analysis of
  STSAT-2C orbit predictions," ILRS Technical Workshop 2015.
  <https://ilrs.gsfc.nasa.gov/2015_Technical_Workshop/docs/papers/P4.1_KimYoungRok_paper.pdf>
  — **opened**.
- S. Bauer and J. Steinborn, "Time Bias Service: latest status,
  implementation and prediction quality analysis," ILRS Technical Workshop
  2019 abstract.
  <https://ilrs.cddis.eosdis.nasa.gov/2019_Technical_Workshop/docs/2019/abstracts/session2_Bauer_abstract.pdf>
  — **opened**.
- S. Bauer, SLR-Mail No. 2467, "Time bias prediction service beta test," 14
  November 2017. <https://edc.dgfi.tum.de/pub/slr/slrmail/2017/slrmail.02467>
  — **opened**.
- A. Belli, P. Exertier, E. C. Pavlis and F. G. Lemoine, "Time Bias of Laser
  Ranging Observations," ILRS Technical Workshop 2017 paper (dated 7
  February 2018).
  <https://ilrs.gsfc.nasa.gov/2017_Technical_Workshop/docs/papers/session2/ilrsTW2017_s2_paper_Belli.pdf>
  — **opened** (first pages).
- ILRS, "Predictions" page.
  <https://ilrs.gsfc.nasa.gov/data_and_products/predictions/index.html> —
  **opened**.

### Ranging and transponder measurements

- J. Miller G3RUH, "Phase III Ranging System," Oscar News 127 (October
  1997), pp. 34–37; also The AMSAT Journal 20(5), 1997.
  <https://amsat.org/articles/g3ruh/123.html> — **opened**.
- D. Estévez, "Measuring QO-100 beacons frequency," 23 March 2019,
  <https://destevez.net/?p=6296>; "Ranging through the QO-100 WB
  transponder," 14 June 2020, <https://destevez.net/?p=8334>; "Measuring the
  QO-100 beacons phase difference," 1 August 2022,
  <https://destevez.net/?p=12000>; "QO-100 orbit determination," 8 August
  2022, <https://destevez.net/?p=12336>; "More QO-100 orbit determination,"
  3 September 2022, <https://destevez.net/?p=12492> — **opened**.
- D. Estévez, "gr-satellites and related experiments," AMSAT-UK Colloquium
  2022 slides.
  <https://destevez.net/wp-content/uploads/2022/10/destevez-amsatuk2022.pdf>
  — **opened**.
- NASA/JPL Deep Space Network, 810-005 module 214 rev. C, "Pseudo-Noise and
  Regenerative Ranging," 3 August 2023.
  <https://deepspace.jpl.nasa.gov/dsndocs/810-005/214/214C.pdf> —
  **opened**.

### Operating practice

- P. Williamson KB5MU, "The One True Rule for Doppler Tuning," OSCAR
  Satellite Report 284, 1 January 1994, with 1999 updates.
  <https://amsat.org/?p=1084> — **opened**.
- A. Biddle WA4SCA, "Bringing the One True Rule of Doppler Tuning into the
  21st Century," The AMSAT Journal, July/August 2010.
  <https://www.amsat.org/wordpress/wp-content/uploads/2015/02/FDT-WA4SCA.pdf>
  — **opened**.
- K. Baker KB1SF/VA3KSF, "Getting Started on the Amateur Radio Satellites
  (Part V)," The AMSAT Journal, March/April 2011.
  <https://www.amsat.org/wordpress/xtra/Getting%20Started%205.pdf> —
  **opened**.
- AMSAT, linear transponder satellite list, updated 21 February 2026.
  <https://www.amsat.org/live-linear-satellites-2/> — **opened**.
- AMSAT-DL, "QO-100 NB Transponder Bandplan and Operating Guidelines," page
  dated 19 October 2018.
  <https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines>
  — **opened**.
- AMSAT-UK, "FUNcube-1 (AO-73) Update November 26," 2013.
  <https://amsat-uk.org/2013/11/26/funcube-1-ao-73-update-november-26/> —
  **opened**.
- AMSAT-BB posts: R. Parsons W5RKN, "AO-73 frequency fluctuations," 29
  November 2013,
  <https://mail.amsat.org/archives/pipermail/amsat-bb/2013-November/047404.html>;
  "AO-73 Frequency Shifts," 30 July 2020,
  <https://mail.amsat.org/archives/pipermail/amsat-bb/2020-July/079045.html>;
  "145 MHz signal blocking 435 MHz downlink," January 2014,
  <https://mail.amsat.org/archives/pipermail/amsat-bb/2014-January/047998.html>
  — **opened**.

### Not opened

- D. C. Rife and R. R. Boorstyn, "Single tone parameter estimation from
  discrete-time observations," IEEE Transactions on Information Theory
  20(5), 1974, pp. 591–598, DOI 10.1109/TIT.1974.1055282 (Crossref record
  only) — bibliographic record only; the bound is used in its commonly
  quoted form.
- S. Bauer and J. Steinborn, "Time bias service: analysis and monitoring of
  satellite orbit prediction quality," Journal of Geodesy 93(11), 2019,
  pp. 2367–2377, DOI 10.1007/s00190-019-01304-3 (Crossref) — login
  required; abstract seen **second-hand** through a library catalogue.
- CCSDS 414.1-B-2, "Pseudo-Noise (PN) Ranging Systems," February 2014 —
  **second-hand** through DSN 810-005 module 214; the public review copy
  redirected.
- W. H. Guier and G. C. Weiffenbach, Nature 181, 1958, pp. 1525–1526 —
  **second-hand** (search result only); not used for any figure.
- R. B. Patton, "Orbit determination from single pass Doppler
  observations," IRE Transactions on Military Electronics, 1960 —
  **second-hand** through Deng et al.
- Dykstra, "Single station Doppler tracking for satellite orbit prediction
  and propagation," University of Texas thesis — repository refused the
  fetch.
- Spiridonov et al., IEEE MetroAeroSpace 2020 and 2021 papers on
  single-station Doppler orbit determination (Belarusian State University
  repository) — timed out twice; known from search snippets only and not
  used.
- DopTrack theses, full text — too large for the fetch tool; DopTrack
  project site — certificate expired.
- DK3SB's QO-100 ranging — **second-hand** through Estévez.
- OSCAR 6 ranging, 1973 — **second-hand** through Miller.
- AMSAT-BB thread on excess uplink power (mailman archive) — refused.
- SkyRoof user group thread on receiver desensitisation with a 2 m uplink
  (Google Groups) — **second-hand**: search-result summary only.
- DTIC report ADA167992 on single-tone estimation bounds — refused.

## Brief

The key questions given for this review, reproduced:

- Classical foundations: Guier & Weiffenbach's determination of Sputnik's
  orbit from Doppler and the Transit system; what a single pass at a single
  station determines (time and slant range of closest approach, hence
  along-track and cross-track offsets) and what needs several passes or
  stations (observability of the full element set).
- CubeSat-era literature and tools on Doppler-based orbit determination, TLE
  identification and TLE refinement from a single ground station: the
  DopTrack project at TU Delft (Delfi-C3 Doppler tracking, theses and
  papers), Cees Bassa's strf/rffit, SatNOGS tools (e.g. ikhnos) and their
  documented results, papers on identifying which TLE belongs to which
  CubeSat after a rideshare deployment, single-station range-rate orbit
  determination papers, QB50-related work, and any study that estimates a
  time offset or along-track correction to a TLE from Doppler. Record
  achieved accuracies (seconds of along-track time, Hz of residual), data
  spans, and beacon types used.
- Satellite-laser-ranging practice of "time bias" corrections to predictions
  (ILRS, CPF predictions, real-time time-bias services) as a precedent for a
  one- or two-parameter correction that is shared between stations; typical
  sizes and growth rates of time bias.
- Signals-of-opportunity literature on tracking LEO Doppler blindly and
  estimating ephemeris errors (Kassas and co-workers on
  Orbcomm/Starlink/Iridium/OneWeb; Psiaki; Neinavaie; Khairallah): the error
  models used, and reported Doppler measurement precision.
- Precision of a Doppler measurement on an amateur beacon: carrier
  estimation variance against C/N0 and time; how keyed CW, BPSK or FSK
  telemetry beacons are turned into a carrier estimate (squaring,
  decision-directed, keying gaps); how beacon oscillator offset and thermal
  drift are separated from orbital Doppler (the curve shape separates a
  constant offset; slow drift is partly confounded with cross-track error).
  How much of a pass is needed to fix the time offset to ±0.1 s for a given
  C/N0? Published examples.
- Radar-like sounding through a transponder (two-way Doppler and ranging):
  amateur precedents such as AMSAT-DL ranging of Phase 3 satellites (AO-10,
  AO-13, AO-40) by command stations, ranging and Doppler experiments on
  QO-100 (for instance Daniel Estévez EA4GPZ's measurements of QO-100 beacon
  Doppler, orbit determination and transponder ranging), echo-delay
  measurements on LEO transponders; professional practice (tone ranging,
  pseudo-noise ranging per CCSDS 414.1-B, turn-around ranging of
  geostationary satellites). What does two-way Doppler through an inverting
  transponder measure (which combination of uplink and downlink range-rate
  and translation-oscillator error), and what does it add to a beacon
  measurement? Full-duplex requirement: round-trip delay is 3–25 ms in LEO
  and about 250 ms at GEO, so a half-duplex radio cannot hear its own LEO
  echo; what second receiver is needed and what problems arise
  (third-harmonic desense on V/U).
- Low-impact probing: spread or sub-noise probe signals, duty cycle, power
  relative to the beacon; what AMSAT guidance says about test carriers and
  tuning up in the passband.
- Other users' signals: CW, SSB, FT4/FT8 and telemetry in the passband each
  carry an unknown uplink frequency and an operator- or software-dependent
  tuning history, but share the downlink Doppler and the translation
  oscillator. What can be estimated blindly (common drift rate, passband
  pedestal edges, carrier-bearing signals), with what literature support
  (blind Doppler estimation, cyclostationary methods), and what are the
  honest limits?
- Decision-directed refinement: using the frequency, drift and arrival time
  of one's own successfully decoded messages as measurements for a time-bias
  and offset tracker, and sharing a compact correction (a time bias, a
  translation offset, an epoch) between stations by text. Any precedent.

Constraints given: separate demonstrated results (with data span and number
of passes) from proposals; do not overstate what a single pass can
determine; note what is specific to a geostationary satellite.
