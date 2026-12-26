# Blockage and shadowing of satellite and elevated paths: state statistics and durations

26 December 2026 · evidence review for the interruption-tolerance research
pass · research only: no modem code, interface or planner value is changed

This review covers one kind of interruption: a path that arrives from
above (a satellite, or another elevated source) and is blocked or shadowed
by terrain, buildings and roadside objects near the ground terminal. It
reports how often such a path is clear, shadowed or blocked, how long each
condition lasts, how deep the loss is, how these depend on elevation angle
and surroundings, and how a rising or setting low-orbit satellite clears
terrain. Vegetation under wind, entry into buildings, the human body,
satellite spin and the ionosphere belong to other reviews of this pass and
appear here only where a source read for this review gives numbers.

Arithmetic is in
`reviews/scripts/review-blockage-shadowing-state-statistics.py`; its output
is `reviews/scripts/review-blockage-shadowing-state-statistics.out.txt`.
Every value the script prints is a conversion or combination of cited
inputs and carries the label [derived] or [review inference] here. Nothing
in the script is a measurement.

## 1. The phenomenon

### 1.1 Clear, shadowed and blocked paths

A signal from an elevated source reaches a terminal near the ground at
some elevation angle above the horizon. An object whose top stands a
height H above the antenna at horizontal distance d hides every direction
below the angle arctan(H/d) in its own azimuth. A two-storey house 15 m
away hides the sky below about 20 degrees; the far side of a city street
hides it below 45 to 60 degrees (section 4.6); a ridge 200 m high at 2 km
hides it below about 6 degrees [derived, simple trigonometry].

The measurement literature sorts the received signal into three
conditions. The definitions used by Goldhirsh and Vogel (source GV98,
chapter 10) are physical. The path is *clear* when the line of sight is
unobstructed and only reflections disturb it. It is *shadowed* when an
attenuating medium, typically a tree canopy, lies within the first Fresnel
zone. It is *blocked* when the first Fresnel zone is completely obstructed
by a building or a mountain, so that what arrives comes by diffraction
over or around the obstacle and by reflection from other surfaces. Other
sources define states statistically, from thresholds on the measured
signal, and the resulting state durations differ by an order of magnitude
(section 4.5 and section 15, item 3).

### 1.2 Four scales of variation

The sources separate variations that this review keeps apart throughout.

| Scale | Cause | Size in the sources | Where |
|---|---|---|---|
| Fine fading | interference of the direct signal with reflections; edges of branches | 0.02 m to about 1 m of travel; median fade 0.22 m at 1.5 GHz [standard] | 4.3 |
| One obstacle | a tree, a house, a gap between houses | about 2 m to 50 m of travel [standard], [modelled] | 4.4, 4.5, 5 |
| A run of obstacles, a change of surroundings | a street of joined buildings, a tunnel, a cutting, leaving a wood | 50 m to kilometres; no source read gives a distribution | 7.5, 10 |
| Geometry of the source | a low-orbit satellite changes elevation by 0.02 to 1 degree per second and is in view for 6 to 23 minutes [derived] | whole pass | 8 |

### 1.3 Whose motion sets the clock

Blockage has no time structure of its own. Time enters in one of three
ways, and the sources measured almost exclusively the first.

1. **The terminal moves and the source direction is fixed.** This is the
   condition of nearly every measurement cited here: a van or car, a
   geostationary satellite or a helicopter, balloon or airship flying to
   hold a constant elevation. Durations are measured as distances
   travelled. Time is distance divided by speed.
2. **The terminal is stationary and the source moves.** The pattern of
   shadows sweeps over the terminal at a speed equal to the obstacle's
   distance multiplied by the angular rate of the line of sight. Durations
   are angles divided by angular rates. No source read for this review
   reports measured blockage *durations* for this case; one reports
   signal-level distributions from stationary receivers watching GPS
   satellites (section 7.2). Section 7.4 derives durations from geometry.
3. **Neither moves.** A geostationary path to a fixed or standing terminal
   is clear, shadowed or blocked for as long as nothing moves. The loss is
   then a property of the place, not an interruption with a duration. The
   DVB-SH guidelines treat this case with first-order statistics only
   (section 5.3).

### 1.4 How to read the figures

Labels follow the research brief: [measured], [derived], [modelled],
[standard], [documentation], [review inference]. A label in a table
caption applies to every value in the table. Distances are converted to
time at 1.0 m/s and 1.5 m/s (walking), 50 km/h (13.9 m/s) and 90 km/h
(25 m/s). Every such conversion is [derived] and assumes straight travel
at constant speed past obstacles statistically like those of the
measurement; a pedestrian who stops, turns or stands under a tree is not
described by it.

All measurements in this review are at 860 MHz or above, and most are at
1.5 to 2.2 GHz. Section 9 states what can and cannot be said about
145 MHz, 435 MHz and HF.

## 2. Sources and how each was read

| Key | Source | Read |
|---|---|---|
| P681-11 | Recommendation ITU-R P.681-11, "Propagation data required for the design systems in the land mobile-satellite service", 08/2019, in force. https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.681-11-201908-I!!PDF-E.pdf ; revision list https://www.itu.int/rec/R-REC-P.681/en | opened, full text |
| P681-6 | Recommendation ITU-R P.681-6, 04/2003, superseded. https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.681-6-200304-S!!PDF-E.pdf | opened, full text |
| P526-16 | Recommendation ITU-R P.526-16, "Propagation by diffraction", 11/2025, in force. https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.526-16-202511-I!!PDF-E.pdf | opened, section 4.1 |
| P2145-2 | Report ITU-R P.2145-2, "Model parameters for the physical-statistical wideband model in Recommendation ITU-R P.681", 2017. https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-P.2145-2-2017-PDF-E.pdf | opened, scenery parameters |
| FAS11 | ITU-R Study Group 3 fascicle 3M/FAS/11-E, "Guidelines for parameter extraction and testing of land mobile satellite narrowband channel models", 4 July 2018. https://www.itu.int/dms_pub/itu-r/oth/0a/04/R0A0400008A0001MSWE.docx | opened |
| GV98 | J. Goldhirsh and W. J. Vogel, "Handbook of Propagation Effects for Vehicular and Personal Mobile Satellite Systems: Overview of Experimental and Modeling Results", Johns Hopkins APL A2A-98-U-0-021 and University of Texas EERL-98-12A, December 1998. https://courses.ece.ubc.ca/571s/MobSatSysHandbook.pdf | opened, full text |
| ETSI584 | ETSI TS 102 584 V1.1.1 (2008-12), "Digital Video Broadcasting (DVB); DVB-SH Implementation Guidelines". https://www.etsi.org/deliver/etsi_ts/102500_102599/102584/01.01.01_60/ts_102584v010101p.pdf | opened; V1.3.1 was too large to fetch |
| Lutz91 | E. Lutz, D. Cygan, M. Dippold, F. Dolainsky, W. Papke, "The land mobile satellite communication channel: recording, statistics, and channel model", IEEE Transactions on Vehicular Technology 40(2), 375-386, 1991. DOI 10.1109/25.289418 (confirmed in the Crossref registry). | abstract only; parameter table not obtained |
| Cygan88 | D. Cygan, M. Dippold, J. Finkenzeller, "Kanalmodelle für die satellitengestützte Kommunikation landmobiler Teilnehmer", Archiv für Elektronik und Übertragungstechnik 42(6), 329-339, 1988. | second-hand (GV98 Table 11-6) |
| Lutz86 | E. Lutz, W. Papke, E. Ploechinger, "Land mobile satellite communications: channel model, modulation and error control", 7th International Conference on Digital Satellite Communications, 1986, 537-543. | second-hand (GV98 Table 11-4) |
| Fontan01 | F. Pérez-Fontán, M. Vázquez-Castro, C. Enjamio Cabado, J. Pita García, E. Kubista, "Statistical modeling of the LMS channel", IEEE Transactions on Vehicular Technology 50(6), 1549-1567, 2001. DOI 10.1109/25.966585 (Crossref). | second-hand (ETSI584 Tables A.11, A.12; arXiv:1303.3110) |
| Prieto10 | R. Prieto-Cerdeira, F. Pérez-Fontán, P. Burzigotti, A. Bolea-Alamañac, I. Sánchez-Lago, "Versatile two-state land mobile satellite channel model with first application to DVB-SH analysis", International Journal of Satellite Communications and Networking 28, 291-315, 2010. DOI 10.1002/sat.964 (Crossref). | abstract only; its model is the one standardised in P681-11 section 6 |
| Arndt12 | D. Arndt, A. Ihlow, T. Heyn, A. Heuberger, R. Prieto-Cerdeira, E. Eberlein, "State modelling of the land mobile propagation channel for dual-satellite systems", EURASIP Journal on Wireless Communications and Networking 2012:228. DOI 10.1186/1687-1499-2012-228 (Crossref). | abstract only; full text refused the fetch |
| BT02 | L. E. Bråten and T. Tjelta, "Semi-Markov multistate modeling of the land mobile propagation channel for geostationary satellites", IEEE Transactions on Antennas and Propagation 50(12), 1795-1802, 2002. DOI 10.1109/TAP.2002.807441 (Crossref). | abstract only (search-result summary) |
| VH88 | W. J. Vogel and U.-S. Hong, "Measurement and modeling of land mobile satellite propagation at UHF and L-band", IEEE Transactions on Antennas and Propagation 36(5), 707-719, 1988. | abstract only (search-result summary); GV98 cites it |
| AV97 | R. Akturan and W. J. Vogel, "Path diversity for LEO satellite-PCS in the urban environment", IEEE Transactions on Antennas and Propagation 45(7), 1107-1116, 1997. DOI 10.1109/8.596901 (Crossref). | abstract only; results second-hand in GV98 chapter 10 |
| LAV97 | H.-P. Lin, R. Akturan, W. J. Vogel, "Satellite-PCS channel simulation in mobile user environments using photogrammetry and Markov chains", Wireless Networks 3, 1997. DOI 10.1023/A:1019173721318 (Crossref; the doi.org redirect was seen). | not opened (publisher page returned an error) |
| AV95 | R. Akturan and W. J. Vogel, "Optically derived elevation angle dependence of fading for satellite PCS", NAPEX XIX, 1995. NASA NTRS 19960000454, https://ntrs.nasa.gov/citations/19960000454 | opened (scanned text) |
| VT95 | W. J. Vogel and G. W. Torrence, "Measurement of satellite PCS fading using GPS", NAPEX XIX, 1995. NASA NTRS 19960000456, https://ntrs.nasa.gov/citations/19960000456 | opened (scanned text, some figures unreadable) |
| Stutz88 | W. L. Stutzman and others, "Mobile satellite propagation measurements and modeling: a review of results for systems engineers", Mobile Satellite Conference, JPL, 1988. NASA NTRS 19880016312, https://ntrs.nasa.gov/citations/19880016312 | opened (scanned text, badly garbled) |
| Parks93 | M. A. N. Parks, G. Butt, B. G. Evans, M. Richharia, "Results of multiband (L, S, Ku band) propagation measurements and model for high elevation angle land mobile satellite channel", NAPEX XVII, 1993. NASA NTRS 19940010197, https://ntrs.nasa.gov/citations/19940010197 | opened (scanned text) |
| Lehner09 | A. Lehner, A. Steingass, F. Schubert, "A location and movement dependent GNSS multipath error model for pedestrian applications", Atti dell'Istituto Italiano di Navigazione 189, 108-119, 2009. https://elib.dlr.de/60228/1/pedmodel.pdf | opened |
| A1303 | J. Arnau, A. Rico-Alvariño, C. Mosquera, "Adaptive transmission techniques for mobile satellite links", arXiv:1303.3110, 2013. https://arxiv.org/abs/1303.3110 | opened; used only for its restatement of Fontan01 |
| A1103 | C. Hollanti, R. Vehkalahti, Y. Nasser, "Algebraic hybrid satellite-terrestrial space-time codes for digital broadcasting in SFN", arXiv:1103.0484, 2011. https://arxiv.org/abs/1103.0484 | opened; one sentence on Fontan01 used |
| Skyline26 | Lee and Baccelli, "The Skyline Process: Quantifying Sky Visibility in 3D Urban Environments", arXiv:2603.26072, March 2026. https://arxiv.org/abs/2603.26072 | opened (first part); a model, no data |
| MW | MathWorks Satellite Communications Toolbox example, "Simulate and visualize a land mobile-satellite channel". https://www.mathworks.com/help/satcom/ug/simulate-and-visualization-of-a-land-mobile-satellite-channel.html | opened |

Papers that GV98 summarises and that this review cites through it
(Hess 1980; Butterworth 1984; Bundrock and Harvey 1989; Obara et al. 1993;
Ryuko and Saruwatari 1991; Sforza and Buonomo 1993; Karasawa et al.;
Vaisnys and Vogel 1995; Vogel 1997; Wakana 1991) are all second-hand
through GV98 and are listed in section 14.

## 3. Two-state models: Lutz et al. and the Gilbert-Elliott family

### 3.1 What Lutz et al. (1991) reported

Lutz91 is the origin of the two-state description. From its abstract
(read as an abstract only): the German aerospace laboratory recorded an
L-band signal from the MARECS satellite with a cruising van in several
European areas, at elevation angles from 13 to 43 degrees [measured]. The
signal is described as Rician while the line of sight is unobstructed (the
"good" state) and as Rayleigh with a lognormally distributed mean power
while it is shadowed (the "bad" state). The abstract names the fraction of
time spent shadowed, the "time-share of shadowing", as the most important
parameter, and gives a range of Rice factor from 3.9 to 18.1 dB
[measured, abstract only]. A two-state Markov chain (the Gilbert-Elliott form)
switches between the states, with mean good and bad lengths in metres as
parameters.

**The paper's table of parameters by environment, elevation and antenna
was not obtained**, after four attempts (publisher page, two repositories,
two targeted searches). The figures below from the same laboratory's data
come through GV98.

### 3.2 Numbers from the same data set, second-hand

GV98 Table 11-4 gives the "total shadowing" model of Lutz86, fitted to
satellite measurements at 24 degrees elevation with a hemispherical vehicle
antenna [measured fit, second-hand]:

| Environment | Shadowed share S | Rice factor in clear state (dB) | Mean of shadowed power (dB) | Standard deviation (dB) |
|---|---|---|---|---|
| Urban | 0.60 | 3 | -10.7 | 3.0 |
| Suburban | 0.59 | 9.9 | -9.3 | 2.8 |
| Highway | 0.25 | 11.9 | -7.7 | 6.0 |

GV98 adds that three receiving antennas were used and that S depended on
the antenna, which it reads as a sign that the "shadowed share" is coupled
to multipath and is not a pure property of the surroundings.

GV98 Table 11-6 gives the two-state model of Cygan88, from the same L-band
data at 21 to 24 degrees elevation [measured fit, second-hand]. The
transition probabilities are per step of the model; the handbook does not
state the step, and its derived lengths imply about 9 mm of travel per
step in the urban and suburban cases and 21 mm on the highway [review
inference]. The lengths are the handbook's derived values.

| Quantity | Urban | Suburban | Highway |
|---|---|---|---|
| Probability good to bad, per step | 3.95e-4 | 2.1e-4 | 2.96e-5 |
| Probability bad to good, per step | 1.05e-4 | 1.54e-4 | 1.29e-4 |
| Error rate, good state | 2.1e-4 | 3.4e-4 | 1.1e-4 |
| Error rate, bad state | 0.317 | 0.298 | 0.194 |
| Mean good length (m) | 24 | 45 | 704 |
| Mean bad length (m) | 88 | 60 | 161 |
| Bad share, bad/(good+bad) [derived] | 0.79 | 0.57 | 0.19 |

Cygan88 also fitted a four-state model (good and bad, each short or long).
GV98 quotes "transitional durations" between short and long of 0.46 m
(good) and 1.85 m (bad) in urban driving, 0.92 m and 0.65 m in suburban and
5.2 m and 2.5 m on the highway [measured fit, second-hand]. The existence
of that model is itself evidence that one exponential duration per state
did not describe the recordings.

### 3.3 Conversion to time

Mean durations of the Cygan88 two-state model [derived]:

| Environment | State | 1.0 m/s | 1.5 m/s | 50 km/h | 90 km/h |
|---|---|---|---|---|---|
| Urban | good | 24 s | 16 s | 1.7 s | 0.96 s |
| Urban | bad | 88 s | 59 s | 6.3 s | 3.5 s |
| Suburban | good | 45 s | 30 s | 3.2 s | 1.8 s |
| Suburban | bad | 60 s | 40 s | 4.3 s | 2.4 s |
| Highway | good | 11.7 min | 7.8 min | 51 s | 28 s |
| Highway | bad | 2.7 min | 107 s | 11.6 s | 6.4 s |

The model was fitted to van recordings; the walking columns assume a
pedestrian meets the same obstacles along the same roads. The model does
not apply to a stationary terminal (section 1.3).

### 3.4 What the two-state Markov form assumes, and where sources say it fails

A first-order Markov chain gives each state a geometric (in the limit,
exponential) duration distribution: the probability that a bad run exceeds
x is exp(-x/mean). With the lengths above, a bad run longer than 300 m has
probability 0.033 in the urban case and 0.0067 in the suburban case, and
longer than 1 km about 1e-5 and 6e-8 [derived]. Later measurements
contradict that shape (sections 4.4, 4.5 and 5.4): fitted state durations
are lognormal or power-law, with far heavier tails.

Three sources state limits of the two-state form.

- GV98 (section 11.4.6.1) judges the derived bad lengths reasonable in the
  urban case, where buildings block the path, and says that for suburban
  tree shadowing the model fails to predict the many short fades seen in
  real recordings.
- ETSI584 (clause 4.2.2.2.2) judges two states insufficient to represent
  the variety of conditions met in different surroundings, and adopts
  three states.
- P681-11 keeps two states but drops the Markov chain: durations are drawn
  from lognormal distributions and the depth of each bad event is drawn
  afresh (section 4.4).

### 3.5 A documentation example

The MathWorks example (source MW) configures a "Lutz" channel with a Rice
factor of 5.5 dB, a lognormal shadowed mean of -13.6 dB with standard
deviation 3.8 dB, exponentially distributed state durations with means of
21 s (good) and 24.5 s (bad), and a maximum Doppler shift of 2.8538 Hz for
a data set at 1.54 GHz [documentation]. It does not say which row of
Lutz91 this is. The Doppler shift corresponds to 0.556 m/s (2.0 km/h), at
which the durations would be 11.7 m and 13.6 m [derived]; see section 15,
item 10. The example is evidence of how the model is commonly used
(exponential durations), not of the channel.

## 4. Recommendation ITU-R P.681

### 4.1 Status, range and basis

P.681-11 (August 2019) is the version in force; the ITU list shows
versions -6 (2003) to -10 (2017) as superseded [standard]. Its Annex 1
states that it rests on measurements from 870 MHz to 20 GHz. The
roadside-tree model is stated for 800 MHz to 20 GHz and 7
to 60 degrees elevation. The two-state model of its section 6 is stated
for 20 to 90 degrees elevation, with parameter tables from 1.5 to 20 GHz.
**No part of P.681 is stated for 145 MHz or 435 MHz, and the state model
does not cover elevations below 20 degrees**, where a low-orbit satellite
spends 67 to 84 percent of its time in view (section 8.2) [derived].

### 4.2 Roadside tree shadowing: depth

The "extended empirical roadside shadowing" model gives the fade exceeded
for a percentage p of the *distance travelled* along tree-lined roads
where 55 to 75 percent of the roadside is optically shadowed. At 1.5 GHz,
for 1 to 20 percent and 20 to 60 degrees, A = -M ln p + N with
M = 3.44 + 0.0975 θ - 0.002 θ² and N = -0.443 θ + 34.76 (θ in degrees); a
frequency factor exp{1.5 [1/√1.5 - 1/√f]} (f in GHz) applies from 0.8 to
20 GHz; between 20 and 80 percent the fade falls as ln(80/p); below 20
degrees the 20-degree value is used [standard]. Evaluated by the script
[derived from the standard's formula]:

| Elevation | p = 1% | 5% | 10% | 20% | 50% | frequency |
|---|---|---|---|---|---|---|
| 20° | 25.9 dB | 18.5 | 15.3 | 12.1 | 4.1 | 1.5 GHz |
| 30° | 21.5 | 14.1 | 11.0 | 7.8 | 2.6 | 1.5 GHz |
| 45° | 14.8 | 8.7 | 6.1 | 3.5 | 1.2 | 1.5 GHz |
| 60° | 8.2 | 4.8 | 3.4 | 1.9 | 0.7 | 1.5 GHz |
| 20° | 17.7 | 12.6 | 10.4 | 8.3 | 2.8 | 0.87 GHz |
| 30° | 14.6 | 9.6 | 7.5 | 5.3 | 1.8 | 0.87 GHz |
| 45° | 10.1 | 6.0 | 4.2 | 2.4 | 0.8 | 0.87 GHz |

These are percentages of distance on a particular class of road. For a
non-geostationary satellite P681-11 (section 4.1.1.2) says to weight the
result for each elevation by the share of time spent at that elevation.

### 4.3 Fade and non-fade durations within shadowing

P681-11 sections 4.1.2 and 4.1.3 give the duration of individual fades
below a 5 dB threshold and of the intervals between them, fitted to
measurements in the United States and Australia, based on an elevation of
51 degrees, on roads with 55 to 90 percent optical shadowing ("moderate"
is 55 to 75 percent, "extreme" 75 to 90 percent) [standard, from
measurements]. GV98 chapter 5 gives the underlying
experiment: the ETS-V satellite at 1.5 GHz, samples every 1 ms, vehicle
speeds 5 to 25 m/s, run lengths 33.0 km and 8.1 km ("moderate" shadowing)
and 2.4 km ("extreme") [measured].

- **Fade duration** is lognormal in distance: P(duration > d) =
  ½(1 - erf[(ln d - ln α)/(√2 σ)]) with α = 0.22 m and σ = 1.215, valid
  for d of at least 0.02 m [standard]. GV98 reports that the same two
  parameters fitted the moderate and the extreme roads, with RMS
  deviations of 13.6 to 18.0 percent: roads differed in how often they
  were shadowed, not in how long a fade lasted once it began [measured].
  P681-11 adds that fades at 30 degrees elevation last about twice as long
  as at 60 degrees [standard].
- **Non-fade duration** follows a power law: P(duration > d) = β d^-γ
  percent, with β = 20.54, γ = 0.58 (moderate) and β = 11.71, γ = 0.8371
  (extreme) [standard].

| Quantity [derived] | Distance | 1.0 m/s | 1.5 m/s | 50 km/h | 90 km/h |
|---|---|---|---|---|---|
| Fade, median | 0.22 m | 220 ms | 147 ms | 16 ms | 9 ms |
| Fade, mean | 0.46 m | 0.46 s | 0.31 s | 33 ms | 18 ms |
| Fade, exceeded by 10% of fades | 1.04 m | 1.0 s | 0.70 s | 75 ms | 42 ms |
| Fade, exceeded by 1% of fades | 3.72 m | 3.7 s | 2.5 s | 0.27 s | 0.15 s |
| Clear interval, median, moderate / extreme | 0.22 m / 0.18 m | 0.22 s / 0.18 s | 0.14 s / 0.12 s | 16 ms / 13 ms | 9 ms / 7 ms |
| Clear interval exceeded by 10%, moderate / extreme | 3.5 m / 1.2 m | 3.5 s / 1.2 s | 2.3 s / 0.8 s | 0.25 s / 87 ms | 0.14 s / 48 ms |
| Clear interval exceeded by 1%, moderate / extreme | 183 m / 19 m | 3.1 min / 19 s | 2.0 min / 13 s | 13 s / 1.4 s | 7.3 s / 0.76 s |

GV98's own conversion at 25 m/s is 8.8 ms and 41.6 ms for the median and
10 percent fade durations [derived by the source]. By the same lognormal,
49 percent of all faded distance lies in fades longer than 1 m, 17 percent
in fades longer than 3 m and 2.7 percent in fades longer than 10 m
[derived]. Both power-law exponents are below 1, so the mean clear
interval of the fitted law is unbounded: it is set by the longest clear
stretch in the record, not by the law [derived].

On the same Australian roads the fade exceeded 5 dB for 5.9 percent of
the distance (moderate) and 36 percent (extreme), and 13 dB for 1.0 and
7.6 percent [derived from the fit P = u exp(-vA) in GV98, u = 17.57,
v = 0.2184 and u = 95.78, v = 0.1951].

Other fade-duration measurements in GV98 Table 5-3 (5 to 6 dB threshold,
L band; median and 10 percent value) [measured]: central Maryland,
helicopter, 75 percent optical shadowing, 0.22 m and 1.26 m at 30 degrees,
0.15 m and 0.83 m at 45 degrees, 0.12 m and 0.59 m at 60 degrees; North
Yorkshire, aircraft, 1.3 GHz, wooded, 35 to 85 percent optical shadowing,
0.05 m and 0.25 m at 40 degrees, 0.04 m and 0.13 m at 60 degrees, 0.02 m
and 0.05 m at 80 degrees. GV98 attributes the four-fold difference between
England and the other sets to different canopies.

This is the *fine* structure inside a shadowed stretch. It is not the
duration of a blocked state.

### 4.4 The two-state semi-Markov model of P.681-11

P681-11 section 6 (the model of Prieto10) alternates GOOD and BAD events.
The Recommendation states that the two states need not coincide with
line-of-sight and non-line-of-sight conditions. Event lengths are
lognormal in metres of travel with parameters μ and σ of the natural
logarithm, truncated below at a minimum length "durmin". Within an event
the signal follows a Loo distribution (a lognormally varying direct
component plus diffuse multipath) whose mean direct level M_A is drawn
anew for every event from a normal distribution in decibels; between
events a transition length is inserted that grows with the difference of
the two levels. For accurate statistics the Recommendation asks for time
series generated over 100 km of travel [standard].

FAS11 describes how such parameters are extracted: states are classified
by clustering the slow direct-signal level computed over a sliding window
of 10 to 30 wavelengths, and some fits use only events longer than the
15th percentile [standard]. Short interruptions are therefore
absorbed into the surrounding state by construction.

Parameters for 2.2 GHz (the tables for 1.5 to 3 GHz), from helicopter
measurements in and around a medium-sized city in France with an antenna
gain below 5 dBi [standard, from measurements]. Values are rounded here;
the script holds the published four decimals.

| Environment, elevation | GOOD μ, σ, durmin (m) | BAD μ, σ, durmin (m) | Mean direct level GOOD / BAD (dB) | Std. dev. of BAD level (dB) |
|---|---|---|---|---|
| Urban 20° | 2.00, 1.20, 4.0 | 3.69, 0.98, 10.3 | -3.4 / -18.2 | 3.3 |
| Urban 30° | 2.73, 1.10, 7.3 | 2.76, 1.22, 5.7 | -2.4 / -17.4 | 4.0 |
| Urban 45° | 3.06, 1.70, 10.0 | 2.91, 1.26, 6.0 | -1.8 / -15.5 | 3.3 |
| Urban 60° | 2.81, 1.60, 10.0 | 2.02, 0.66, 1.9 | -1.6 / -14.1 | 3.3 |
| Urban 70° | 4.29, 2.47, 118.3 | 2.10, 1.03, 4.9 | -1.8 / -12.9 | 1.8 |
| Suburban 20° | 2.22, 1.28, 2.3 | 2.27, 1.38, 2.6 | -2.7 / -13.9 | 2.6 |
| Suburban 30° | 3.01, 1.42, 8.3 | 2.45, 0.76, 5.9 | -0.7 / -12.0 | 3.5 |
| Suburban 45° | 4.59, 1.39, 126.8 | 2.24, 0.79, 4.3 | -1.1 / -10.4 | 2.4 |
| Suburban 60° | 3.41, 1.43, 19.5 | 1.99, 0.71, 3.1 | -0.8 / -12.1 | 3.2 |
| Village 20° | 2.77, 1.12, 6.5 | 2.23, 1.38, 2.8 | -2.5 / -15.2 | 5.1 |
| Village 30° | 2.42, 1.30, 5.4 | 1.90, 1.05, 2.5 | -2.2 / -15.2 | 4.1 |
| Village 45° | 2.84, 1.46, 10.5 | 1.85, 0.87, 2.7 | -1.3 / -12.7 | 3.2 |
| Village 60° | 3.76, 1.29, 17.7 | 1.72, 1.14, 2.6 | -0.5 / -9.5 | 2.1 |
| Village 70° | 4.07, 1.25, 30.9 | 1.57, 0.59, 2.2 | -0.3 / -8.4 | 2.6 |
| Rural wooded 20° | 2.16, 1.38, 2.1 | 1.96, 1.55, 1.4 | -0.8 / -10.7 | 2.6 |
| Rural wooded 30° | 2.56, 1.24, 3.6 | 2.38, 1.18, 2.3 | -1.3 / -10.4 | 2.4 |
| Rural wooded 45° | 3.18, 1.34, 6.8 | 2.54, 1.13, 3.4 | -1.0 / -10.3 | 2.3 |
| Rural wooded 60° | 2.93, 1.32, 5.7 | 2.20, 1.11, 1.7 | -0.6 / -10.0 | 2.2 |
| Rural wooded 70° | 3.88, 1.47, 16.1 | 1.84, 0.89, 3.0 | -0.8 / -6.8 | 2.1 |
| Residential 20° | 2.58, 1.73, 9.2 | 1.71, 1.14, 1.6 | -0.8 / -10.8 | 2.3 |
| Residential 30° | 3.28, 1.42, 14.5 | 1.84, 0.97, 2.8 | -1.4 / -11.2 | 2.5 |
| Residential 60° | 3.26, 1.29, 6.5 | 3.28, 1.26, 7.8 | 0.0 / -2.3 | 2.1 |
| Residential 70° | 4.33, 0.72, 27.4 | 3.45, 0.98, 8.9 | -0.2 / -1.6 | 0.6 |

The published Suburban 70° table is identical to Urban 70° in every entry
and is omitted (section 15, item 1). In the Residential 60° and 70° sets
the BAD level is only about 2 dB below the GOOD level, so "BAD" there is
not a blockage.

Event statistics computed from these parameters [derived]: median, mean
(the Recommendation's equation 17a), and the lengths exceeded by 10 and 1
percent of events; the mean transition length; and the share of distance
in the BAD state including half the transitions (equation 19b).

| Environment, elevation | GOOD median / mean / 10% / 1% (m) | BAD median / mean / 10% / 1% (m) | Transition (m) | BAD share |
|---|---|---|---|---|
| Urban 20° | 12 / 21 / 44 / 144 | 44 / 70 / 147 / 403 | 4.1 | 0.75 |
| Urban 30° | 22 / 36 / 75 / 225 | 22 / 41 / 88 / 299 | 5.4 | 0.53 |
| Urban 45° | 44 / 132 / 272 / 1,423 | 25 / 49 / 107 / 380 | 3.2 | 0.28 |
| Urban 60° | 36 / 93 / 193 / 898 | 7.7 / 9.5 / 18 / 35 | 3.9 | 0.12 |
| Urban 70° | 530 / 3,614 / 5,182 / 48,879 | 12 / 19 / 38 / 104 | 2.0 | 0.01 |
| Suburban 20° | 12 / 24 / 53 / 193 | 13 / 30 / 65 / 263 | 4.3 | 0.55 |
| Suburban 30° | 33 / 74 / 159 / 644 | 14 / 18 / 34 / 73 | 4.5 | 0.22 |
| Suburban 45° | 297 / 537 / 1,075 / 3,814 | 11 / 15 / 28 / 62 | 6.0 | 0.04 |
| Suburban 60° | 62 / 131 / 275 / 1,092 | 8.1 / 10 / 19 / 40 | 4.1 | 0.10 |
| Village 20° | 22 / 37 / 78 / 238 | 13 / 30 / 64 / 257 | 3.5 | 0.45 |
| Village 30° | 18 / 36 / 76 / 275 | 8.4 / 14 / 29 / 83 | 2.7 | 0.30 |
| Village 45° | 34 / 75 / 159 / 647 | 7.6 / 11 / 21 / 51 | 4.8 | 0.16 |
| Village 60° | 64 / 127 / 273 / 978 | 8.0 / 14 / 29 / 90 | 2.2 | 0.11 |
| Village 70° | 95 / 176 / 371 / 1,261 | 5.1 / 6.1 / 11 / 20 | 2.3 | 0.05 |
| Rural wooded 20° | 11 / 26 / 57 / 232 | 9.4 / 27 / 59 / 284 | 3.2 | 0.51 |
| Rural wooded 30° | 16 / 33 / 71 / 252 | 12 / 24 / 52 / 175 | 4.1 | 0.43 |
| Rural wooded 45° | 32 / 71 / 155 / 601 | 15 / 27 / 58 / 185 | 6.6 | 0.30 |
| Rural wooded 60° | 26 / 55 / 119 / 451 | 9.8 / 18 / 39 / 123 | 5.2 | 0.28 |
| Rural wooded 70° | 74 / 183 / 394 / 1,713 | 7.9 / 11 / 22 / 54 | 4.3 | 0.08 |
| Residential 20° | 34 / 99 / 200 / 1,042 | 6.8 / 12 / 26 / 84 | 3.4 | 0.13 |
| Residential 30° | 49 / 106 / 224 / 894 | 8.0 / 12 / 25 / 65 | 4.1 | 0.13 |

Most blocked *distance* lies in the long events, because long events
weigh more than short ones [derived]:

| Environment, elevation | Share of BAD distance in events longer than 30 m | 100 m | 300 m |
|---|---|---|---|
| Urban 20° | 0.91 | 0.52 | 0.14 |
| Urban 30° | 0.77 | 0.39 | 0.12 |
| Urban 45° | 0.82 | 0.47 | 0.17 |
| Suburban 20° | 0.72 | 0.38 | 0.14 |
| Suburban 30° | 0.33 | 0.02 | 0.00 |
| Village 20° | 0.71 | 0.37 | 0.13 |
| Rural wooded 20° | 0.73 | 0.44 | 0.19 |
| Rural wooded 30° | 0.63 | 0.24 | 0.05 |
| Rural wooded 45° | 0.65 | 0.24 | 0.05 |

BAD event durations in time [derived]: mean, and the durations exceeded
by 10 percent and 1 percent of events; last column, mean GOOD event at
1.0 m/s.

| Environment, elevation | 1.0 m/s | 1.5 m/s | 50 km/h | 90 km/h | GOOD mean, 1.0 m/s |
|---|---|---|---|---|---|
| Urban 20° | 70 s / 2.5 min / 6.7 min | 47 s / 98 s / 4.5 min | 5.0 / 10.6 / 29 s | 2.8 / 5.9 / 16 s | 21 s |
| Urban 30° | 41 s / 88 s / 5.0 min | 27 s / 59 s / 3.3 min | 2.9 / 6.3 / 22 s | 1.6 / 3.5 / 12 s | 36 s |
| Urban 45° | 49 s / 107 s / 6.3 min | 33 s / 71 s / 4.2 min | 3.5 / 7.7 / 27 s | 2.0 / 4.3 / 15 s | 2.2 min |
| Suburban 20° | 30 s / 65 s / 4.4 min | 20 s / 44 s / 2.9 min | 2.1 / 4.7 / 19 s | 1.2 / 2.6 / 10.5 s | 24 s |
| Suburban 30° | 18 s / 34 s / 73 s | 12 s / 23 s / 49 s | 1.3 / 2.4 / 5.2 s | 0.7 / 1.4 / 2.9 s | 74 s |
| Suburban 45° | 15 s / 28 s / 62 s | 9.8 s / 19 s / 41 s | 1.1 / 2.0 / 4.5 s | 0.6 / 1.1 / 2.5 s | 8.9 min |
| Village 20° | 30 s / 64 s / 4.3 min | 20 s / 43 s / 2.9 min | 2.1 / 4.6 / 18.5 s | 1.2 / 2.6 / 10 s | 37 s |
| Rural wooded 20° | 27 s / 59 s / 4.7 min | 18 s / 39 s / 3.2 min | 2.0 / 4.2 / 20 s | 1.1 / 2.4 / 11 s | 26 s |
| Rural wooded 30° | 24 s / 52 s / 2.9 min | 16 s / 35 s / 1.9 min | 1.7 / 3.8 / 13 s | 0.9 / 2.1 / 7.0 s | 33 s |
| Rural wooded 45° | 27 s / 58 s / 3.1 min | 18 s / 39 s / 2.1 min | 1.9 / 4.2 / 13 s | 1.1 / 2.3 / 7.4 s | 71 s |
| Residential 20° | 12 s / 26 s / 84 s | 8.2 s / 18 s / 56 s | 0.9 / 1.9 / 6.1 s | 0.5 / 1.1 / 3.4 s | 99 s |

Limits: 2.2 GHz; one city region; a helicopter holding each elevation;
elevations of 20 degrees and above; an antenna 1.5 to 2 m above a road;
and a lognormal with no upper bound fitted to a finite record. The model
does not apply to a stationary terminal.

### 4.5 The three-state duration model of P.681-6 (superseded)

P.681-6 (2003) gave a three-state model for 1.5 to 2.5 GHz, 10 to 90
degrees and antenna gains below about 10 dBi: State A clear, State B
slightly shadowed (lognormal mean level -10 dB, standard deviation 3 dB),
State C fully blocked. Occurrence probabilities are P_A = 1 - a(90 - θ)²
with a = 1.43e-4 (urban) and 6.0e-5 (suburban), P_C = (1 - P_A)/(1 + b)
and P_B = b P_C with b = 1/4 (urban) and 4 (suburban) [standard].
Evaluated [derived]:

| Elevation | Urban A / B / C | Suburban A / B / C |
|---|---|---|
| 10° | 0.08 / 0.18 / 0.73 | 0.62 / 0.31 / 0.08 |
| 20° | 0.30 / 0.14 / 0.56 | 0.71 / 0.24 / 0.06 |
| 30° | 0.49 / 0.10 / 0.41 | 0.78 / 0.17 / 0.04 |
| 45° | 0.71 / 0.06 / 0.23 | 0.88 / 0.10 / 0.02 |
| 60° | 0.87 / 0.03 / 0.10 | 0.95 / 0.04 / 0.01 |

State durations (its section 6.2) come from roadside measurements at
about 1.5 GHz from geostationary satellites in the suburbs of London in
winter, with an omnidirectional antenna on a van; thresholds of 5 dB and
10 dB on the local average power sorted the samples into the three states
[standard, from measurements]. State A follows a power law,
P(D > d) = β d^-γ; States B and C are lognormal (valid from 0.1 m) with
median α and logarithmic standard deviation σ. From State A the path
always goes to B; from C always to B; from B it goes to A or to C with the
probabilities shown.

| Environment, elevation | A: β, γ | B: α (m), σ | C: α (m), σ | B to A / B to C |
|---|---|---|---|---|
| Suburban (I), 29° | 0.88, 0.61 | 1.73, 1.11 | 2.62, 0.98 | 0.65 / 0.35 |
| Suburban (II), 13° | 0.83, 0.66 | 1.89, 0.93 | 3.28, 1.04 | 0.65 / 0.35 |
| Wooded, 29° | 0.60, 0.84 | 2.05, 1.05 | 1.55, 1.02 | 0.42 / 0.58 |

Derived from the table [derived]:

| Environment | Clear run longer than 10 m / 100 m / 1 km | Shadowed B: mean, 1% value (m) | Blocked C: mean, 1% value (m) | Mean non-clear episode | Episode at 1.0 / 1.5 m/s / 50 km/h |
|---|---|---|---|---|---|
| Suburban (I), 29° | 0.22 / 0.053 / 0.013 | 3.2, 23 | 4.2, 26 | 7.2 m | 7.2 s / 4.8 s / 0.52 s |
| Suburban (II), 13° | 0.18 / 0.040 / 0.009 | 2.9, 16 | 5.6, 37 | 7.5 m | 7.5 s / 5.0 s / 0.54 s |
| Wooded, 29° | 0.087 / 0.013 / 0.002 | 3.6, 24 | 2.6, 17 | 12.1 m | 12.1 s / 8.0 s / 0.87 s |

All three clear-state exponents are below 1: the fitted clear-run
distribution has no finite mean. About 1 clear run in 100 exceeds 1 km in
the suburban sets.

The blocked events of this model (median 1.5 to 3.3 m) are about ten
times shorter than the BAD events of P.681-11 (median 5 to 44 m). The
difference is one of definition: thresholds on a local mean in the older
model, clustered slow signal level with minimum event lengths in the
newer (section 15, item 3). **A state duration is a property of the
classification rule as much as of the surroundings.**

### 4.6 Building blockage and street masking

P681-11 section 4.2 gives the percentage of locations along a street at
which a row of buildings blocks the path, assuming Rayleigh-distributed
building heights: p = 100 exp[-(h1 - h2)²/(2 hb²)], with h1 the height of
the ray above ground where it crosses the building line, h2 the clearance
demanded, and hb the most common building height. Its example uses
hb = 15 m, antenna height 1.5 m and a distance of 17.5 m from the building
line at 1.6 GHz [standard]. Evaluated for a path at right angles to the
street [derived]: 95 percent blocked at 10 degrees elevation, 87 at 20,
74 at 30, 56 at 40, 33 at 50, 11 at 60 and 0.4 at 70 degrees; for a path
at 45 degrees to the street, 93, 78, 58, 33, 12 and 1.3 percent at 10 to
60 degrees. The Recommendation warns that, although the model shows no
blockage at the highest elevations, overpasses, overhanging poles and
branches still cause occasional shadowing and blockage.

Its section 4.4 defines a masking angle for a street of width w between
buildings of height h: arctan(h/(w/2)) [standard]. With the Munich
scenery of P2145-2 (mean house height 16 m in the city, 10 m in suburbs)
the masking angle is 53 degrees for the urban vehicle geometry, 63
degrees for the urban pedestrian geometry and 55 degrees for the suburban
one; a pedestrian 1.5 m from the near house front has a mask of about 84
degrees on that side and 45 degrees toward the far side [derived].

### 4.7 Fading with a clear line of sight

P681-11 section 5 gives fade distributions where the line of sight is
clear and the loss is multipath only [standard, from measurements at 870
MHz and 1.5 GHz in canyons of Colorado and on tree-lined roads]. In
mountainous terrain, for 1 to 10 percent of distance, p = a A^-b: at 870
MHz and 30 degrees elevation a = 34.52, b = 1.855 (valid for 2 to 7 dB);
at 45 degrees a = 31.64, b = 2.464 (2 to 4 dB); at 1.5 GHz and 30 degrees
a = 33.19, b = 1.710 (2 to 8 dB). On tree-lined roads p = u exp(-vA): at
870 MHz u = 125.6, v = 1.116 (1 to 4.5 dB); at 1.5 GHz u = 127.7,
v = 0.8573 (1 to 6 dB). Clear-path fading therefore stays below about
8 dB for 99 percent of distance in these measurements [derived from the
stated ranges of the fits]. GV98 chapter 4 adds
that at 7 to 14 degrees elevation in hilly terrain (1.5 GHz) the fade was
below 1 dB when stationary in the open, below 2 dB moving over flat
ground, and about 7 dB at 1 percent for the worst aspect [measured].

### 4.8 Handheld and non-geostationary notes

P681-11 section 4.3 says the user of a handheld terminal on a
geostationary or high-orbit system is expected to cooperate, that is, to
stand where neither head nor surroundings block the path, and that this
cannot be assumed for low-orbit systems. A field
experiment in Japan at 1.5 GHz and 32 degrees elevation with a 10 cm
antenna of 1 dBi gain found a maximum reduction of about 6 dB when the
terminal was in the shadow of the head [standard, from one measurement;
the Recommendation calls it illustrative].

## 5. The three-state Markov model of Pérez-Fontán et al.

### 5.1 Parameters as reproduced by ETSI

Fontan01 was not opened. ETSI584 Annex A reproduces its S-band (about
2.2 GHz) parameters for 40 degrees elevation, which the DVB-SH project
used for its mobile satellite simulations. State 1 is line of sight, state 2
moderate shadowing, state 3 deep shadowing. Each state has a Loo
distribution: α is the mean and ψ the standard deviation of the direct
signal in decibels, MP the multipath power [modelled from measurements,
second-hand].

| Environment | State 1: α, ψ, MP (dB) | State 2 | State 3 |
|---|---|---|---|
| Open | 0.1, 0.37, -22.0 | -1.0, 0.5, -22.0 | -2.25, 0.13, -21.2 |
| Suburban | -1.0, 0.5, -13.0 | -3.7, 0.98, -12.2 | -15.0, 5.9, -13.0 |
| Intermediate tree shadow | -0.4, 1.5, -13.2 | -8.2, 3.9, -12.7 | -17.0, 3.14, -10.0 |
| Heavy tree shadow | none | -10.1, 2.25, -10.0 | -19.0, 4.0, -10.0 |

The chain makes one step per minimum state length ("Lframe"), which
differs by state. ETSI584 Table A.12 [modelled, second-hand]:

| Environment | Probability of staying in state 1 / 2 / 3 | State probabilities W | Lframe (m), state 1 / 2 / 3 | Correlation distance (m) | Transition length (m) |
|---|---|---|---|---|---|
| Open | 0.9530 / 0.9347 / 0.9428 | 0.5 / 0.375 / 0.125 | 8.9 / 7.5 / 4.0 | 2.5 | 12.4 |
| Suburban | 0.8177 / 0.7997 / 0.7167 | 0.4545 / 0.4545 / 0.091 | 5.2 / 3.7 / 3.0 | 1.7 | 2.2 |
| Intermediate tree shadow | 0.7193 / 0.7269 / 0.7258 | 0.3929 / 0.3571 / 0.25 | 6.3 / 6.3 / 4.5 | 1.5 | 2.6 |
| Heavy tree shadow | 0.7792 / 0.9259 / 0.9259 | 0 / 0.5 / 0.5 | none / 4.8 / 4.5 | 1.7 | 3.5 |

ETSI marks the Open and Heavy tree shadow rows "not simulated, for
information only" and the state-3 frame lengths of Open and Suburban as
extrapolated. The full transition matrices are in the script.

### 5.2 Run lengths and times

A state that persists with probability P_ii per frame has a geometric run
with mean Lframe/(1 - P_ii) [derived]:

| Environment | Mean run, state 1 / 2 / 3 (m) | Mean non-line-of-sight episode (m) | Share of distance in state 1 / 2 / 3 | Deep run longer than 50 m / 100 m |
|---|---|---|---|---|
| Open | 189 / 115 / 70 | 141 | 0.57 / 0.36 / 0.06 | 0.48 / 0.23 |
| Suburban | 28.5 / 18.5 / 10.6 | 23.6 | 0.55 / 0.39 / 0.06 | 0.004 / 2e-5 |
| Intermediate tree shadow | 22.4 / 23.1 / 16.4 | 30.6 | 0.42 / 0.39 / 0.19 | 0.028 / 0.0008 |

| Environment [derived] | Speed | Line-of-sight run | Non-line-of-sight episode | Deep-shadow run |
|---|---|---|---|---|
| Suburban | 1.0 m/s | 28.5 s | 23.6 s | 10.6 s |
| Suburban | 1.5 m/s | 19.0 s | 15.7 s | 7.1 s |
| Suburban | 50 km/h | 2.1 s | 1.7 s | 0.76 s |
| Suburban | 90 km/h | 1.1 s | 0.94 s | 0.42 s |
| Intermediate tree shadow | 1.0 m/s | 22.4 s | 30.6 s | 16.4 s |
| Intermediate tree shadow | 1.5 m/s | 15.0 s | 20.4 s | 10.9 s |
| Intermediate tree shadow | 50 km/h | 1.6 s | 2.2 s | 1.2 s |
| Intermediate tree shadow | 90 km/h | 0.90 s | 1.2 s | 0.66 s |

In the Open set the "deep shadow" state is only 2.25 dB below line of
sight, so its long runs are not blockages. A1303 restates the model as
having states with a correlation length of 3 to 5 m at S band, A1103
calls the same 3 to 5 m a minimum state length, and A1303 tabulates a
"state 2 average length" equal to Lframe (7.5 s, 500 ms and
188 ms at 1, 15 and 40 m/s in the Open set); that is the minimum, not the
mean of the chain (section 15, item 7).

Limits: about 2.2 GHz, 40 degrees elevation only, vehicle measurements,
exponential-type runs. Fontan01 itself is said by ETSI to tabulate other
bands, environments and elevations; those were not obtained.

### 5.3 What the adopting standard says about slow and stationary users

ETSI584 is a design guide for a satellite broadcast system with a long
time interleaver (the interleaver length is configurable from 100 ms to
30 s, and about 10 s was used for the mobile simulations). Five of its
statements bear directly on blockage durations [standard; these are
engineering judgements of the standard's authors, not measurements]:

- For pedestrian users (below 3 km/h), because of the low speed,
  continuity of service is generally obtained by raising the link margin
  "rather than by increasing the time interleaving depth" (clause
  4.2.6.2), and the user may have to cooperate by keeping a line of sight
  to the satellite.
- Pedestrian reception is characterised by slow, deep fades caused by
  slow movement of the antenna and of nearby blocking objects (clause
  11.2.1).
- For a quasi-static handheld terminal the fading is correlated over
  times longer than the physical or upper layers can decorrelate, so
  availability is computed from first-order fade statistics (clause
  4.2.2.2.4): the channel either supports the link at that place or does
  not.
- Simulations with the three-state chain must cover at least 1 hour of
  simulated time at 50 km/h and at least 3 hours at 3 km/h for the
  statistics to settle (Annex A).
- Interleaving is described as a time average of the received
  signal-to-noise ratio over the interleaver length. With a margin below
  4 dB, interleaving over a long span (the example is 10 s) may worsen
  reception because it spreads short errors over a long time; with a
  margin above 7 dB it can strongly improve reception (clause 7.2.3.1).
  With about 10 s of interleaving in the "intermediate tree shadow"
  channel, the receiver class with the long interleaver met the quality
  target for 86 to 100 percent of cases and the class without it could
  not reach 90 percent [simulated].

For a broadcast system with an interleaver of at most 30 s, blockage at
walking speed was thus judged too long to interleave across. Section 4.4
gives the same order: mean blocked events of 8 to 70 s at walking speed
and one event in a hundred lasting 0.7 to 7 minutes.

### 5.4 Markov versus semi-Markov

BT02 (abstract only) proposes a semi-Markov three-state model for
geostationary satellites in which state durations follow fitted power-law
and lognormal distributions, and reports an improvement over Markov
models, whose durations are exponential [modelled, abstract only].
Arndt12 (abstract only) analysed measurements of United States satellite
radio signals and navigation satellites and concluded with a semi-Markov
model with lognormal state durations for two satellites [modelled from
measurements, abstract only]. P.681 moved the same way between 2003 and
2019. Three groups therefore replaced exponential state durations with
heavier-tailed ones after looking at recordings. They are not fully
independent: Arndt12 shares an author with the model standardised in
P.681-11. Their fitted tables were not obtained, except the ITU ones
above.

## 6. Goldhirsh and Vogel's handbook: measured distributions

### 6.1 Fade depth against frequency and elevation

GV98 Table 7-2 collects 54 measured fade distributions from tree-lined,
wooded and suburban roads in Australia, Belgium, Canada, England, France,
Germany, Japan and the United States. The entries are the fade exceeded
for 1 percent and 10 percent of distance; in parentheses is the value of
the roadside-tree model of section 4.2 [measured; ranges across
campaigns].

| Frequency (GHz) | Elevation | Fade at 1% (dB) | Fade at 10% (dB) | Number of distributions |
|---|---|---|---|---|
| 0.87 | 5° | above 30 (18) | 21.5 (10.5) | 1 |
| 0.87 | 15-20° | 13-18 (18) | 5.5-8 (10.5) | 2 |
| 0.87 | 30° | 14-20 (15) | 6-10 (7.5) | 1 |
| 0.87-0.893 | 45° | 7-15 (10.5) | 2-7.5 (4) | 2 |
| 0.87 | 60° | 3-12 (5.5) | 2-5 (2.5) | 1 |
| 1.5 | 19-26° | 11-21 (26) | 3.5-16 (15.5) | 5 |
| 1.5-1.55 | 30° | 17.5-25 (22) | 8-13 (11) | 2 |
| 1.5-1.6 | 40-50° | 2.5-32 (18) | 1-20 (8) | 7 |
| 1.3-1.6 | 50-60° | 5-18.5 (13) | 2-7.5 (5) | 7 |
| 1.3-1.6 | 80° | 8-12 | 2-3 | 3 |
| 2.05-2.09 | 18-21° | above 30 (31) | above 15 (18.5) | 2 |

The 870 MHz rows at 5, 15 and 20 degrees are from woodland in Canada with
35 percent tree density (Butterworth 1984). They are the lowest-frequency,
lowest-elevation measured distributions found for this review: at 5
degrees the fade exceeded 21.5 dB for a tenth of the distance and 30 dB
for a hundredth. GV98 (sections 3.3.2, 3.4.4, 3.4.5) explains why
elevations below 20 degrees are worse than the tree model predicts: the
path crosses several canopies, terrain itself begins to block it, and
ground reflections interfere. Hess (1980), with ATS-6 at 860 and 1550 MHz
in Denver, found fades of 25 dB typical in urban areas and about 10 dB
typical in suburban and rural areas [measured, second-hand].

Parks93 gives the margins needed for 99 percent of distance in a suburban
area in England with foliage [measured]: at 60 degrees elevation 16.5 dB
at 1.3 GHz, 18.5 dB at 2.5 GHz and 27.5 dB at 10.4 GHz; at 80 degrees
12 dB, 16 dB and 26 dB; in an open area 2 to 4 dB. It notes that its
duration statistics were sensitive to the sampling rate.

### 6.2 Skylines and sky states from photographs

GV98 chapter 10 reports a method in which a fisheye photograph of the sky
is classified, direction by direction, as clear, shadowed by foliage or
blocked. It is the only source found that gives *statistics of the
skyline itself*.

Skyline elevation in Texas, averaged over azimuth and over images
(Table 10-1) [measured, optical]:

| Location | Images | Mean skyline elevation | Standard deviation | 90th percentile | Sky visible above 10° |
|---|---|---|---|---|---|
| Rural Austin (sparsely tree-lined road) | 39 | 5.3° | 3.7° | 10.9° | 98% |
| Suburban Austin (one- and two-storey houses) | 86 | 7.4° | 5.8° | 16.6° | 95% |
| Austin business district | 106 | 25.8° | 20.2° | 55.2° | 77% |
| San Antonio business district | 96 | 27.7° | 18.1° | 53.5° | 68% |

GV98 notes that neither the rural nor the suburban site had significant
tree shadowing. These are flat-terrain sites; no mountain or forest
skylines were found.

Share of directions clear (C), shadowed (S) and blocked (B) by elevation,
from 236 photographs taken in autumn 1993 at the street-side edge of the
pavement, about 1.5 m above ground, in Tokyo, Kyoto, Nara, Hiroshima and
Kamakura (Table 10-4; AV95) [measured, optical; azimuth-averaged]:

| Elevation | C | S | B | Elevation | C | S | B |
|---|---|---|---|---|---|---|---|
| 0-4° | 0.02 | 0.03 | 0.95 | 45-49° | 0.67 | 0.05 | 0.27 |
| 5-9° | 0.07 | 0.06 | 0.86 | 50-54° | 0.72 | 0.05 | 0.23 |
| 10-14° | 0.17 | 0.08 | 0.75 | 55-59° | 0.76 | 0.04 | 0.20 |
| 15-19° | 0.28 | 0.08 | 0.64 | 60-64° | 0.80 | 0.03 | 0.17 |
| 20-24° | 0.37 | 0.08 | 0.56 | 65-69° | 0.83 | 0.03 | 0.14 |
| 25-29° | 0.44 | 0.07 | 0.48 | 70-74° | 0.86 | 0.03 | 0.11 |
| 30-34° | 0.51 | 0.07 | 0.42 | 75-79° | 0.89 | 0.02 | 0.09 |
| 35-39° | 0.58 | 0.06 | 0.36 | 80-84° | 0.92 | 0.02 | 0.06 |
| 40-44° | 0.63 | 0.06 | 0.31 | 85-89° | 0.93 | 0.02 | 0.06 |

A satellite beacon measurement in urban Tokyo at 1.5 GHz and 32 degrees
gave C, S, B of 0.55, 0.10, 0.35 (Karasawa et al.) against 0.51, 0.07,
0.42 from the photographs [measured]. The urban formula of P.681-6
(section 4.5) reproduces the blocked column closely (0.56 at 20 degrees,
0.41 at 30) and is probably fitted to the same Japanese data.

### 6.3 The urban three-state fade model and the margin "terrace"

For each state GV98 Table 10-3 gives a fade distribution at 1.5 GHz:
clear, Rician with the direct signal 7.7 to 8 dB above the multipath;
shadowed, Loo with mean -10 dB and standard deviation 3 dB; blocked,
either Rayleigh or, in the "urban three-state fade model", Loo with mean
-20 dB and standard deviation 7.3 dB [modelled, fitted to the Tokyo
measurement with 0.5 dB RMS error].

Two results follow that concern margin [modelled from measured images]:

- The cumulative fade distribution has a flat "terrace" between about 5
  and 13 dB at every elevation. GV98 concludes that raising the fade
  margin beyond about 5 dB may bring no return until 13 dB is exceeded.
  Between those values the margin is more than the clear state needs and
  less than the blocked state demands.
- At the 10 percent level the fade is about 6 dB at 82 degrees elevation
  and about 28 dB at 7 degrees, changing by about 0.2 dB per degree
  between 12 and 67 degrees. AV95 adds that a margin of 25 dB gives 90
  percent coverage only above about 17 degrees.

The terrace was also seen in measurements on open freeways, where GV98
says overpasses block the direct signal and the multipath together for a
fraction of the distance.

### 6.4 Mountains, expressways and tunnels

GV98 summarises three Japanese campaigns at 1.5 GHz [measured,
second-hand]. On expressways through mountains (elevation 46 to 47
degrees) the fading depended mainly on the density of overpasses; on trunk
roads through towns, tall buildings, pedestrian bridges, trees, poles and
signs caused it (Ryuko and Saruwatari 1991). Over about 4,000 km of
expressway at 40 to 50 degrees elevation the shadowing came from
overpasses, tunnels, trees, buildings and roadside posts, and one of the
fade distributions shows a short period of extreme fades that GV98
attributes to blockage by tunnels (Obara et al. 1993). A 33 km
drive in Pasadena at 2.05 GHz and 21 degrees elevation included two
tunnels (Vaisnys and Vogel 1995). None of these gives the *duration* of
the tunnel or overpass losses; they appear only as the tail of a fade
distribution.

## 7. Pedestrian, handheld and low-orbit terminals

### 7.1 Walking speed

No source read reports state durations measured with a walking receiver.
The walking columns in sections 3 to 5 are vehicle-measured distances
divided by 1.0 or 1.5 m/s. Their order of magnitude: a fine fade lasts
0.15 to 0.22 s (median) and up to 2.5 to 3.7 s (1 in 100); a blocked or
BAD event lasts 8 to 70 s on average and 0.7 to 7 minutes for 1 event in
100; a clear or GOOD event lasts 15 s to several minutes [derived].

### 7.2 Measurements with handheld, pedestrian or stationary receivers

- **Hand-carried receiver, 2 GHz, Austin** (Vogel 1997, in GV98 section
  6.6.4) [measured, second-hand]: paths to two relay satellites at 24 and
  49 degrees elevation, in a clear place, in a grove of trees
  ("shadowed") and beside a three-storey apartment complex ("blocked").
  Switching to the better satellite gained 8 to 13 dB at the 1 percent
  level when shadowed and 8 to 10 dB when blocked. In the clear place the
  fades, from ground reflection and the carrier's head, reached about
  6 dB at 1 percent. No durations are reported.
- **Stationary receivers watching GPS satellites, 1.575 GHz** (VT95)
  [measured; scanned text, some figures unreadable]: a six-channel
  receiver with a tilted, slowly rotating patch antenna recorded signal
  levels for 12 hours or more at each site, with a measurable fade range
  of about 15 dB. Under pecan and oak trees more than 96 percent of
  samples were shadowed, with a shadowed median fade of 1.5 dB and a
  1 percent value of 10 dB. Beside a water tower the 1 percent fade was
  13.5 dB when blocked and 4 dB when clear. Choosing the better of two
  satellites gained more than 6 dB at the 10 percent level. This is the
  one stationary-terminal, moving-satellite data set found; it reports
  level distributions, not durations.
- **Pedestrian wideband campaign, Munich, 2002** (Lehner09; P2145-2)
  [measured campaign; modelled output]: an airship transmitted at 1,460
  to 1,560 MHz to an antenna carried by a walking person, at elevations
  of 5 to 90 degrees, in shopping streets and squares, in more than 60
  runs of about 15 minutes. The resulting model represents house fronts
  by knife-edge diffraction, trees by an attenuating cylinder
  (1.1 dB per metre of canopy) and lamp posts by a double knife edge.
  Its purpose is navigation multipath; it publishes scenery statistics
  (section 7.5), not state durations.
- **Head blockage**, about 6 dB at 1.5 GHz (section 4.8).

### 7.3 Low-orbit constellations seen from a city

AV97, as reported in GV98 section 10.6, combined the 236 Japanese
photographs with computed positions of the 48 Globalstar satellites
(eight planes inclined at 52 degrees, 114-minute period), sampled every
18 s for 24 hours and counted only above 10 degrees elevation
[modelled from measured images]:

| City (latitude) | Highest satellite: C / S / B | Best satellite: C / S / B |
|---|---|---|
| London (51.5°) | 0.689 / 0.086 / 0.225 | 0.817 / 0.081 / 0.102 |
| Tokyo (35.5°) | 0.583 / 0.103 / 0.314 | 0.782 / 0.095 / 0.124 |
| Singapore (1°) | 0.567 / 0.110 / 0.323 | 0.668 / 0.121 / 0.211 |

With the highest satellite a fade of 15 dB was exceeded for 20 percent
(London) to about 30 percent (Tokyo, Singapore) of locations or time.
Even with a free choice among several satellites, 10 to 21 percent of
urban street locations had no clear or shadowed path. The abstract of
AV97 adds that two-fold diversity lowers the margin needed for 80 and 95
percent coverage from 16 to 6 dB and from 25 to 16 dB [modelled from
measured images, abstract only].

For a *single* low-orbit satellite, weighting the Japanese table by the
time a satellite spends at each elevation (all passes, sub-satellite
point uniform over the visibility cap) gives [review inference; an L-band
optical classification applied to a different orbit]:

| Orbit altitude | Above the horizon: C / S / B | Above 10° only: C / S / B | Share of in-view time above 10° |
|---|---|---|---|
| 420 km | 0.15 / 0.05 / 0.79 | 0.34 / 0.07 / 0.59 | 38% |
| 800 km | 0.20 / 0.06 / 0.74 | 0.37 / 0.07 / 0.56 | 49% |
| 1,200 km | 0.23 / 0.06 / 0.71 | 0.39 / 0.07 / 0.54 | 55% |
| 1,500 km | 0.25 / 0.06 / 0.69 | 0.40 / 0.07 / 0.53 | 58% |

At a Japanese urban pavement edge a single low-orbit satellite above 10
degrees is blocked more than half the time. The search for measured
handheld availability of Iridium, Globalstar or Orbcomm found nothing
specific (section 13).

### 7.4 A stationary terminal watching a moving satellite

**The distance-based models of sections 3 to 5 do not apply to a
stationary terminal.** They describe a terminal moving past obstacles
under a fixed source direction. For a stationary terminal the line of
sight turns, and the shadow of an obstacle at distance d crosses the
terminal at a speed d multiplied by the angular rate. Angular rates of
low-orbit satellites are 0.02 to 0.07 degrees per second near the horizon
and up to 0.27 (1,500 km) or 1.0 (420 km) degrees per second overhead
(section 8.2) [derived]. The equivalent ground speeds are [derived]:

| Obstacle distance | 0.05°/s | 0.3°/s | 0.9°/s |
|---|---|---|---|
| 20 m | 0.017 m/s | 0.10 m/s | 0.31 m/s |
| 100 m | 0.087 m/s | 0.52 m/s | 1.6 m/s |
| 1 km | 0.87 m/s | 5.2 m/s | 15.7 m/s |

Shadows of buildings and trees about 20 m away thus cross a standing
terminal ten to a hundred times more slowly than a pedestrian crosses
them. The time a
satellite spends behind one obstacle, crossing it squarely [derived;
geometry only]:

| Obstacle | Angular width | 0.02°/s | 0.05°/s | 0.3°/s |
|---|---|---|---|---|
| Lamp post 0.2 m at 5 m | 2.3° | 115 s | 46 s | 7.6 s |
| Tree trunk 0.5 m at 10 m | 2.9° | 2.4 min | 57 s | 9.5 s |
| Tree crown 5 m at 10 m | 28° | 23 min | 9.4 min | 94 s |
| House 16 m wide at 15 m | 56° | 47 min | 19 min | 3.1 min |
| Building 60 m wide at 30 m | 90° | 75 min | 30 min | 5.0 min |
| Hill 2 km wide at 5 km | 23° | 19 min | 7.5 min | 75 s |

A whole pass lasts 6 to 23 minutes (section 8.2). A house or a hill in
the wrong direction therefore removes one contiguous part of a pass,
often a large part, and not a scatter of short gaps. Whether a narrow
object casts a deep shadow depends on its width against the first Fresnel
zone, whose radius √(λd) at 5 m is 3.2 m at 145 MHz, 1.9 m at 435 MHz and
1.0 m at 1.5 GHz, and at 20 m is 6.4 m, 3.7 m and 2.0 m [derived]. A pole
or trunk is far narrower than the zone at 145 and 435 MHz and cannot
block it; the strong lamp-post effect in the Munich data is at 1.5 GHz
[review inference from diffraction theory; no measurement at 145 or
435 MHz was found].

### 7.5 Walking along a row of buildings

P2145-2 recommends scenery statistics from the Munich campaign for
generating streets [standard report, from observation]:

| Quantity | Urban | Suburban |
|---|---|---|
| House width: mean, standard deviation, minimum (m) | 22, 25, 10 | 16, 11, 5 |
| House height: mean, standard deviation, minimum, maximum (m) | 16, 6.4, 4, 50 | 10, 3.6, 3, 15 |
| Gap width: mean, standard deviation, minimum (m) | 27, 25, 10 | 15, 22, 2 |
| "Gap likelihood" | 0.18 | 0.28 |
| Building rows from the road centre (m) | ±12 (vehicle), ±8 (pedestrian) | ±7 |
| Trees: height, crown diameter, mean spacing (m) | 8, 5, 60 (vehicle); 6, 3 (pedestrian) | 7, 4, 40 |

If "gap likelihood" is the probability that a gap follows a house (the
text read does not define it), a pedestrian walking beside a row that
hides the satellite is blocked for a mean of 122 m in the city (2.0 min
at 1.0 m/s, 82 s at 1.5 m/s) and 57 m in a suburb (57 s, 38 s), between
gaps of 27 m and 15 m (27 s and 15 s at 1.0 m/s); 14 percent of urban
runs would exceed ten houses [review inference]. This is of the same
order as the 70 s mean and 2.5 to 6.7 minute tail of the Urban 20° set of
section 4.4, obtained independently.

## 8. A satellite rising or setting behind terrain

### 8.1 How high skylines are

The only measured skyline statistics found are those of section 6.2:
mean skyline elevations of 5 to 7 degrees with 90th percentiles of 11 to
17 degrees at flat rural and suburban sites in Texas, and 26 to 28
degrees with 90th percentiles near 55 degrees in two city centres
[measured]. One search for statistics of horizon elevation from terrain
models in hilly or mountainous country found methods and tools but no
distribution (section 13). Skyline26 is a model of city skylines with no
data; it reports that the blockage angle decorrelates over about 40
degrees of azimuth for its example density [modelled]. What follows
therefore treats the mask elevation as a free parameter.

### 8.2 Share of a pass below a mask

For a circular orbit over a spherical Earth, ignoring Earth rotation and
refraction [derived; theoretical geometry]:

| Altitude | Period | Overhead pass, horizon to horizon | Overhead pass above 10° | Elevation rate at 0° / 10° / 90° (overhead pass) |
|---|---|---|---|---|
| 420 km | 92.8 min | 10.4 min | 6.4 min | 0.065 / 0.113 / 1.05 °/s |
| 800 km | 100.7 min | 15.3 min | 10.6 min | 0.060 / 0.087 / 0.53 °/s |
| 1,200 km | 109.3 min | 19.9 min | 14.6 min | 0.055 / 0.074 / 0.35 °/s |
| 1,500 km | 115.8 min | 23.1 min | 17.5 min | 0.052 / 0.068 / 0.27 °/s |

Three shares for a mask at a uniform elevation all round [derived]:
(a) the part of an overhead pass spent below the mask; (b) the part of
all in-view time, over all passes, spent below it; (c) the share of
in-view passes that never rise above it. Share (b) assumes the point
beneath the satellite is equally likely anywhere within the visibility
circle, and (c) that ground tracks run in all directions equally; a
particular orbit inclination and site latitude depart from both.

| Mask | 420 km: a / b / c | 800 km | 1,200 km | 1,500 km |
|---|---|---|---|---|
| 3° | 14 / 25 / 13 % | 10 / 19 / 10 % | 9 / 16 / 8 % | 8 / 15 / 7 % |
| 5° | 22 / 39 / 21 % | 17 / 30 / 16 % | 14 / 26 / 13 % | 13 / 24 / 12 % |
| 10° | 38 / 62 / 38 % | 31 / 51 / 29 % | 27 / 45 / 25 % | 25 / 42 / 22 % |
| 15° | 51 / 75 / 50 % | 42 / 66 / 40 % | 37 / 60 / 35 % | 34 / 56 / 32 % |
| 20° | 60 / 84 / 59 % | 51 / 76 / 50 % | 46 / 70 / 44 % | 43 / 67 / 40 % |
| 30° | 72 / 92 / 72 % | 65 / 87 / 63 % | 60 / 83 / 58 % | 57 / 81 / 55 % |

With a uniform mask the lost time is split between the start and the end
of the pass. With a ridge on one side only, the loss is one contiguous
block at one end. For a low pass the loss is larger and the crossing
slower: at 1,500 km a pass culminating at 12 degrees is above a 10-degree
mask for 5.9 minutes and crosses it at 0.021 degrees per second; one
culminating at 20 degrees is above it for 11.7 minutes and crosses at
0.043 degrees per second [derived].

### 8.3 The diffraction transition at the skyline

A satellite does not switch on as it clears a ridge. P526-16 section 4.1
gives the loss J behind a single sharp edge as a function of the parameter
ν = h √[(2/λ)(1/d1 + 1/d2)], where h is the height of the edge above the
direct ray and d1, d2 the distances to the two ends. For a satellite d2 is
effectively infinite, so ν = θ √(2 d1/λ), with θ the angle of the ray
below the edge as seen from the terminal. The Recommendation's
approximation, for ν above -0.78, is J = 6.9 + 20 log(√((ν - 0.1)² + 1) +
ν - 0.1) dB, and it assumes θ below about 0.2 radian [standard]. From the
exact Fresnel integrals [derived]:

| Loss | 0 dB | 1 dB | 3 dB | 6.0 dB | 10 dB | 13 dB | 16 dB | 20 dB | 25 dB | 30 dB |
|---|---|---|---|---|---|---|---|---|---|---|
| ν | -0.78 | -0.62 | -0.35 | 0 | 0.47 | 0.87 | 1.35 | 2.23 | 4.00 | 7.12 |

At the geometric skyline (ν = 0) the loss is 6 dB. The angular width of
the transition scales as √(λ/d1): wider at lower frequency and for nearer
obstacles [derived].

| Frequency | Obstacle distance | Fresnel radius at obstacle | Angle from 20 dB to 1 dB | Time at 0.02°/s | at 0.05°/s | at 0.3°/s |
|---|---|---|---|---|---|---|
| 145 MHz | 1 km | 45 m | 5.3° | 4.4 min | 105 s | 18 s |
| 145 MHz | 10 km | 144 m | 1.7° | 83 s | 33 s | 5.5 s |
| 145 MHz | 30 km | 249 m | 0.96° | 48 s | 19 s | 3.2 s |
| 435 MHz | 1 km | 26 m | 3.0° | 2.5 min | 61 s | 10 s |
| 435 MHz | 10 km | 83 m | 0.96° | 48 s | 19 s | 3.2 s |
| 435 MHz | 30 km | 144 m | 0.55° | 28 s | 11 s | 1.8 s |
| 1.5 GHz | 1 km | 14 m | 1.6° | 82 s | 33 s | 5.4 s |
| 1.5 GHz | 10 km | 45 m | 0.52° | 26 s | 10 s | 1.7 s |

For obstacles at 100 m or nearer the computed widths at 145 and 435 MHz
(10 to 37 degrees) exceed the small-angle condition of the formula; the
transition is then broad, but the numbers are not reliable.

How far below the geometric skyline a signal is still within a given
margin, and the time that buys at 0.05 degrees per second [derived]:

| Frequency | Obstacle distance | Within 10 dB | Within 13 dB | Within 20 dB |
|---|---|---|---|---|
| 145 MHz | 1 km | 0.87° (17 s) | 1.6° (32 s) | 4.1° (82 s) |
| 145 MHz | 10 km | 0.27° (5.5 s) | 0.51° (10 s) | 1.3° (26 s) |
| 435 MHz | 1 km | 0.50° (10 s) | 0.93° (19 s) | 2.4° (47 s) |
| 435 MHz | 10 km | 0.16° (3.2 s) | 0.29° (5.9 s) | 0.75° (15 s) |

The loss falls to 1 dB only when the satellite is 1.1 degrees (145 MHz)
or 0.66 degrees (435 MHz) *above* a ridge 1 km away, and 0.36 or 0.21
degrees above one 10 km away [derived].

### 8.4 Depth inside the shadow

By the same formula [derived]:

| Geometry | 145 MHz | 435 MHz | 1.5 GHz |
|---|---|---|---|
| Roof line 20 m away, ray 2 m below the edge | 9.8 dB | 12.2 dB | 16.3 dB |
| Roof line 20 m away, ray 5 m below | 14.5 dB | 18.7 dB | 23.9 dB |
| Roof line 20 m away, ray 15 m below | 23.3 dB | 28.1 dB | 33.5 dB |
| Ridge 1 km away, ray 10 m below | 8.7 dB | 10.5 dB | 13.9 dB |
| Ridge 1 km away, ray 50 m below | 17.1 dB | 21.6 dB | 26.9 dB |
| Ridge 1 km away, ray 200 m below | 28.8 dB | 33.6 dB | 39.0 dB |

For the same geometry the diffraction loss is 3 to 5 dB less at 435 MHz
and 5 to 10 dB less at 145 MHz than at 1.5 GHz; deep in the shadow the
loss varies as 10 log f, which gives 5.4 and 10.1 dB. In streets the measured
blocked level at 1.5 to 2.2 GHz (-13 to -20 dB, sections 4.4 and 6.3) is
shallower than deep single-edge diffraction because reflections from
other buildings fill the shadow.

### 8.5 Limits of this section

The single sharp edge is the simplest diffraction case. Real ridges are
rounded, wooded and multiple, which adds loss (P526-16 treats rounded
obstacles and several edges in sections not used here). Ground reflection
at low elevation, which produces its own lobes, and tropospheric bending
are not included. The orbit geometry ignores Earth rotation,
eccentricity, and the particular inclination and latitude. No measurement
of a low-orbit satellite emerging from behind terrain at 145 or 435 MHz
was found; the durations in section 8.3 are theory.

## 9. Below 800 MHz: what was measured and what scaling can support

### 9.1 Lowest measured frequencies

Every blockage and shadowing measurement found is at 860 MHz or above:
860 MHz (Hess 1980, ATS-6, Denver), 869 and 870 MHz (balloon and
helicopter transmitters of Vogel, Hong and Goldhirsh in Texas, New Mexico
and Maryland; Butterworth 1984 in Canada), 893 MHz (Bundrock and Harvey
1989, Australia), then 1.3 GHz upward [measured, GV98 Tables 7-1 and 7-2;
Stutz88]. One search aimed at 137, 150 and 400 MHz low-orbit systems
(Orbcomm, Argos) found no blockage or shadowing statistics. That is a
statement about one search, not about the literature (section 13).

### 9.2 Published scaling laws and their stated ranges

- GV98 (sections 2.7 and 3.6): tree attenuation in decibels scales as the
  square root of frequency, A(f2) = A(f1) √(f2/f1), supported between 870
  MHz and 3 GHz for fades exceeded 1 to 30 percent of distance [measured
  fit].
- P681-11 equation (3): factor exp{1.5 [1/√f1 - 1/√f2]}, stated for 0.8
  to 20 GHz [standard].
- Stutz88: shadowing fades at L band are 1.35 ± 0.1 times those at UHF
  (about 870 MHz) [measured, garbled scan]. √(1.5/0.87) is 1.31.
- VH88 (abstract): the ratio of L-band to UHF attenuation in decibels
  fell from 1.3 at a fade of 6 dB to 1.0 at 23 dB (balloon transmitter,
  870 and 1,502 MHz, 25 to 45 degrees elevation, western Texas and New
  Mexico); trees and multipath together cost 3 dB at L band and 2 dB at
  UHF for 1 percent of locations on the roads driven [measured, abstract
  only]. Deep
  fades thus scaled *less* with frequency than shallow ones.
- GV98 chapter 11 quotes a tree model giving up to about 12 dB at L band
  against 8 dB at UHF [modelled, second-hand].

### 9.3 Extrapolation to 435 MHz and 145 MHz

Applying the two laws outside their ranges, relative to the 1.5 GHz
value in decibels, gives factors of 0.54 (square root) or 0.35
(exponential) at 435 MHz, and 0.31 or 0.066 at 145 MHz. For the
roadside-tree fade exceeded for 10 percent of distance at 30 degrees
elevation, 11.0 dB at 1.5 GHz would become 5.9 or 3.8 dB at 435 MHz and
3.4 or 0.7 dB at 145 MHz [review inference; both laws are extrapolated
by a factor of 2 to 6 below their lowest supporting frequency]. The two
laws disagree by a factor of 1.5 at 435 MHz and 5 at 145 MHz. **The
sources read do not constrain tree shadowing depth at 145 MHz**, and
constrain it only loosely at 435 MHz.

For buildings and terrain the relevant physics is diffraction, which
P526-16 states for all frequencies; the frequency dependence is that of
sections 8.3 and 8.4 [derived]. Two consequences follow [review
inference]. First, shadows are shallower at lower frequency for the same
geometry, by up to about 5 dB at 435 MHz and 10 dB at 145 MHz against
1.5 GHz.
Second, shadow edges are wider in proportion to √λ: 1.9 times wider at
435 MHz and 3.2 times wider at 145 MHz than at 1.5 GHz. A stretch of
road or an interval of time that is cleanly "blocked" or "clear" at
L band becomes a slower, shallower variation. The state durations of
sections 3 to 5 would be expected to lengthen and their state levels to
converge, but no source read tests this. Applying the building formula of
section 4.6 with its 0.7-Fresnel-zone criterion gives a *higher*
percentage "blocked" at lower frequency (at 30 degrees, 79 percent at
1.6 GHz, 84 at 435 MHz, 90 at 145 MHz, against 74 percent for pure line
of sight [review inference]); that criterion marks where any diffraction
loss begins, not where the loss is deep.

How many metres or seconds a fine fade lasts also depends on wavelength:
the 0.22 m median of section 4.3 is about one wavelength at 1.5 GHz
(Stutz88 expresses fade durations in wavelengths). If fine fades scale
with wavelength, the median would be about 0.8 m at 435 MHz and 2.3 m at
145 MHz, or 0.5 to 2.3 s at walking speed [review inference].

### 9.4 HF

Nothing in this review applies to HF. The sources concern line-of-sight
paths from above at 0.86 GHz and higher. An HF skywave path is not
blocked by buildings or trees in this sense, and near-vertical or
low-angle skywave interruption is the subject of another review.

## 10. Longest blockages and non-stationary changes

### 10.1 What the sources say about the longest blockages

No source read gives a maximum blockage length or a distribution fitted
to the longest events. What they say:

- **The lognormal and power-law fits are unbounded.** P681-11 truncates
  event lengths from below (durmin) and not from above. In its urban sets
  1 BAD event in 100 exceeds 300 to 400 m and 12 to 17 percent of all
  blocked distance lies in events longer than 300 m [derived, section
  4.4]. The fits were made to finite records; the fade-duration fits of
  section 4.3 rest on runs of 2.4 to 33 km.
- **Tunnels, overpasses and bridges** are named as causes of the extreme
  tail by GV98 (Japanese expressways, Pasadena) and by P681-11, without
  durations (sections 4.6 and 6.4).
- **Low elevation.** At 5 to 8 degrees GV98 reports fades that exceed the
  measuring range for 1 percent of distance and attributes them to
  terrain blockage and multiple trees (section 6.1).
- **Simulation length.** ETSI584 found that statistics from the
  three-state chain need 1 hour (50 km/h) to 3 hours (3 km/h) of
  simulated time to converge; P681-11 asks for 100 km. The state process
  is therefore far from averaged over a few minutes of travel.
- **A stationary or slowly moving terminal** is treated as permanently in
  one state (ETSI584 quasi-static channel; P681-11's "cooperative" user).

### 10.2 Tails compared

Probability that a blocked (or bad, or deep) event exceeds a length
[derived from each model's own parameters]:

| Model | Set | Longer than 100 m | Longer than 300 m |
|---|---|---|---|
| Two-state Markov (Cygan88, 21-24°) | urban | 0.32 | 0.033 |
| Two-state Markov | suburban | 0.19 | 0.0067 |
| Three-state Markov (Fontan01, 40°), deep state | suburban | 2e-5 | below 1e-9 |
| Three-state Markov, deep state | intermediate tree shadow | 0.0008 | below 1e-9 |
| Semi-Markov lognormal (P681-11), share of BAD *distance* | urban 20° | 0.52 | 0.14 |
| Semi-Markov lognormal, share of BAD distance | suburban 20° | 0.38 | 0.14 |
| Semi-Markov lognormal, share of BAD distance | suburban 30° | 0.02 | 0.00 |

The Markov rows are probabilities per event and the lognormal rows are
shares of blocked distance, so the columns are not directly comparable;
the point is the shape. A Markov chain fitted to typical events predicts
that very long blockages essentially never occur; the lognormal fits and
the named causes (tunnels, joined building rows) say they carry a
substantial part of all blocked time.

### 10.3 What the stationary models leave out

Every model in sections 3 to 5 is stationary within one named class of
surroundings at one elevation. None describes a transition between
classes: leaving a building, entering a street canyon or a tunnel,
passing from open road into forest, or the steady change of elevation
during a low-orbit pass. P681-11 handles a changing elevation only by
weighting first-order statistics by time spent at each elevation
(section 4.2), and handles mixed surroundings by a weighted sum of the
availabilities of each. In the terms of section 1.2 the third and fourth
scales are outside the models. An interruption caused by a change of
surroundings has no characteristic duration in these sources: it lasts
until the user or the satellite leaves the condition.

## 11. Durations against the scales of a slow one-way message

This section is [review inference] throughout. It places the durations
found against the modem scales stated in the brief (a tone of 16 ms to
1.28 s, a ten-bit word of 5 s to 20 s or 123 s or longer, a message of 1
to about 130 words, a cross-word interleave of at most seven words, a
margin commonly of 13 dB). It does not propose a design.

### 11.1 Time scales side by side

| Phenomenon | Duration | Basis | Against a tone | Against a 5-20 s word |
|---|---|---|---|---|
| Fine fade inside tree shadow, vehicle 50-90 km/h | 9-16 ms median, 0.15-0.27 s at 1 in 100 | 4.3, 1.5 GHz | shorter than or equal to one tone | averaged within a word |
| Fine fade, walking | 0.15-0.22 s median, 2.5-3.7 s at 1 in 100 | 4.3, 1.5 GHz | one to many tones | a fraction of a word |
| Blocked or BAD event, vehicle | 0.5-5 s mean, 2.5-29 s at 1 in 100 | 4.4, 2.2 GHz | many tones | a fraction of a word up to a whole word |
| Blocked or BAD event, walking | 8-70 s mean, 0.7-7 min at 1 in 100 | 4.4, 3.3, 7.5 | many tones | one to tens of words |
| Clear or GOOD event, walking, 20-30° | 14-110 s mean | 4.4 | | one to several words |
| Building, tree crown or hill crossing the path of a standing terminal | 1 to 47 min | 7.4, geometry | | a large part or all of a pass |
| Rising-satellite transition, 20 dB to 1 dB, ridge 1-10 km | 33-105 s at 145 MHz, 19-61 s at 435 MHz (0.05°/s) | 8.3, theory | | one to several words |
| Part of a pass below a 10° mask | 25-38% of an overhead pass; 42-62% of all in-view time | 8.2, geometry | | a contiguous run of words |
| Standing terminal, fixed source | unbounded | 5.3 | | the whole message |

### 11.2 What the evidence favours

1. **Blockage is long compared with a word for every user except a
   vehicle.** At walking speed or for a standing terminal, a blocked event
   covers whole words, often several, and sometimes most of a pass. At
   vehicle speed it covers a fraction of a word to a word.
2. **Loss comes as a few long contiguous intervals, not many scattered
   short ones**, with a heavy tail (sections 4.4, 10). At the start and
   end of a pass over terrain it is one contiguous block at one or both
   ends, taking a quarter to a half of the pass for a 10-degree mask.
3. **Depth is two-valued at L and S band**: near 0 dB when clear, 13 to
   20 dB down with a spread of 2 to 7 dB when blocked by buildings, about
   10 dB down when shadowed by trees. A margin of 13 dB covers most tree
   shadowing and a minority of building blockage; between 5 and 13 dB an
   added decibel buys little availability in a city (section 6.3). At 145
   and 435 MHz the blocked level is expected to be shallower and the
   edges softer, but that is unmeasured in the sources read (section 9).
4. **The blocked share of time ranges from a few percent to well over
   half.** It is 2 to 5 percent of the sky above 10 degrees at flat rural
   and suburban sites, 40 to 75 percent of distance in a city at 20 to 30
   degrees elevation, and more than half the in-view time of a single
   low-orbit satellite at a city pavement edge (sections 4.4, 4.5, 6.2,
   7.3). A blocked share above one half is ordinary in a city street,
   and for a satellite pass it follows from a uniform terrain mask of 15
   to 20 degrees on an overhead pass, or of about 10 degrees averaged
   over all passes (section 8.2).
5. **At a skyline the signal ramps over tens of seconds to minutes**, in
   decibels, not as a switch (section 8.3).

### 11.3 What the evidence rules out

1. Treating tone losses within a word as independent for a pedestrian,
   handheld or standing terminal.
2. Treating outage durations as exponentially distributed, or assuming a
   known longest outage. The models that fit recordings are lognormal or
   power-law, and the longest events have causes outside the models.
3. Using a distance-based state model, converted at some assumed speed,
   to describe a stationary terminal under a low-orbit satellite.
4. Using P.681's state model below 20 degrees elevation, where low-orbit
   satellites spend most of their time in view.
5. Quoting any depth or duration from this review as measured at 145 MHz
   or 435 MHz.

## 12. What this review does not establish

- **No measured blockage or shadowing statistics at 145 MHz or 435 MHz**,
  for any terminal type. Sections 8 and 9 are theory and extrapolation.
- **No measured state durations for a walking user or for a stationary
  user under a moving satellite.** All walking and stationary figures are
  converted from vehicle measurements or derived from geometry.
- **The parameter table of Lutz et al. (1991)** (time-share of shadowing,
  Rice factor, lognormal parameters and mean good and bad lengths by
  environment, elevation and antenna) was not obtained.
- **The full tables of Pérez-Fontán et al. (2001)** for L band, other
  elevations and urban areas were not obtained; only the S-band,
  40-degree subset used by ETSI.
- **Measured state durations of Bråten and Tjelta (2002), Arndt et al.
  (2012), Lin, Akturan and Vogel (1997)** were not obtained.
- **Skyline elevation statistics for hilly, mountainous or forested
  terrain** were not found; the only measured skylines are four flat sites
  in Texas and Japanese city streets.
- **No measured duration of tunnel, overpass or canyon losses**, only
  their mention as causes.
- **No measured availability of handheld low-orbit services** (Iridium,
  Globalstar, Orbcomm) was found.
- The review does not establish how blocked-state depth and duration vary
  with antenna pattern or polarisation. GV98 reports that the shadowed
  share depended on the antenna (section 3.2).
- The geometry of section 8.2 is for idealised circular orbits over a
  non-rotating sphere; it does not give the statistics for a particular
  satellite, latitude or site.
- The knife-edge results do not include rounded or multiple ridges, trees
  on the ridge, or ground reflection.

## 13. Searches not run

Fourteen web searches were run, on: the Lutz table (four formulations);
the Goldhirsh and Vogel handbook; Pérez-Fontán (2001); Prieto-Cerdeira
(2010); Akturan and Vogel (1997); the DLR pedestrian campaign; Vogel and
Hong (1988); handheld Iridium and Globalstar availability; skyline and
horizon-mask statistics; land-mobile-satellite measurements below
800 MHz; and Bråten and Tjelta (2002). The Crossref registry was queried
by title to confirm identifiers. Not run, for lack of allowance:

- textbooks that reprint the Lutz table (for example Lutz, Werner and
  Jahn, *Satellite Systems for Personal and Broadband Communications*,
  2000) and later DLR channel campaigns at 1.82 GHz for handheld
  terminals at elevations of 10 to 80 degrees;
- physical-statistical street models with explicit frequency dependence
  (Saunders and Evans; Tzaras, Evans and Saunders; Oestges and
  Vanhoenacker-Janvier);
- horizon profiles from terrain models in the solar-energy and satellite
  navigation literature ("horizon elevation angle", "sky view factor");
- reports by operators of 137 to 150 MHz and 400 MHz low-orbit data
  services, weather-satellite reception and amateur satellites on usable
  horizon and blockage;
- measured Iridium, Globalstar and ICO handheld campaigns in forests and
  cities;
- ITU-R P.1812, P.452 and the remainder of P.526 for rounded and multiple
  terrain obstacles;
- two-ray ground reflection lobing at VHF and UHF for low elevation;
- the K-band and Ka-band mobile campaigns, which are far from the
  frequencies of interest.

## 14. Sources named but not opened

- Lutz et al. (1991); Pérez-Fontán et al. (2001); Prieto-Cerdeira et al.
  (2010); Arndt et al. (2012); Bråten and Tjelta (2002); Vogel and Hong
  (1988); Akturan and Vogel (1997); Lin, Akturan and Vogel (1997):
  abstracts or registry records only (section 2).
- F. Pérez-Fontán, M. Vázquez-Castro, S. Buonomo, J. P. Poiares-Baptista,
  B. Arbesser-Rastburg, "S-band LMS channel behaviour for different
  environments, degrees of shadowing and elevation angles", IEEE
  Transactions on Broadcasting 44(1), 40-75, 1998 (the source of the
  frame lengths in ETSI584): not opened.
- Second-hand through GV98 only: G. C. Hess, "Land-mobile satellite
  excess path loss measurements", IEEE Transactions on Vehicular
  Technology 29, 290-297, 1980 (DOI 10.1109/T-VT.1980.23854, Crossref);
  J. S. Butterworth, Communications Research Centre Technical Notes 723
  and 724, 1984; A. Bundrock and R. Harvey, Australian Telecommunication
  Research 23(1), 1989; N. Obara, K. Tanaka, S. Yamamoto, H. Wakana,
  IMSC-93, 313-318; H. Ryuko and T. Saruwatari, Journal of the
  Communications Research Laboratory 38(2), 295-302, 1991; M. Sforza and
  S. Buonomo, NAPEX XVII, 1993; Y. Karasawa, K. Minamisono, T. Matsudo,
  "A propagation channel model for personal mobile-satellite services",
  1995; A. Vaisnys and W. J. Vogel, 1995; W. J. Vogel, "Satellite
  diversity for personal satellite communications: modeling and
  measurements", ICAP 1997; H. Wakana, 1991; W. J. Vogel and J.
  Goldhirsh, "Fade measurements at L-band and UHF in mountainous terrain
  for land mobile satellite systems", IEEE Transactions on Antennas and
  Propagation 36, 104-113, 1988 (DOI 10.1109/8.1081, Crossref);
  J. Goldhirsh and W. J. Vogel, "Mobile satellite system fade statistics
  for shadowing and multipath from roadside trees at UHF and L-band",
  IEEE Transactions on Antennas and Propagation 37, 489-498, 1989
  (DOI 10.1109/8.24169, Crossref).
- E. Lutz, "The land mobile satellite channel: recording and modelling",
  EuCAP 2009 (record https://elib.dlr.de/58473/), and "Modelling of the
  land mobile satellite communications channel", IEEE APWC 2013 (record
  https://elib.dlr.de/85338/): repository records without full text.
- R. Akturan, H.-P. Lin, W. J. Vogel, "Image analysis as a tool for
  satellite-Earth propagation studies", 1996 (NASA NTRS 19970004354):
  record only.
- A. Lehner and A. Steingass, "Measuring Galileo's channel: the
  pedestrian satellite channel", 2003 (found in the Crossref registry):
  not opened.
- An Air Force Institute of Technology thesis of 1999 comparing
  low-orbit handheld paths (DTIC ADA361712), seen in search results: not
  opened.
- ETSI TS 102 584 V1.3.1 (later edition): too large to fetch.
- NASA NTRS 19940018325 (two scanned pages): unreadable, not used.
- Two documents on the Ilmenau repository (db-thueringen.de) that may
  contain Arndt's measured state durations: the server presented an
  automated-access challenge, which was not bypassed.

## 15. Contradictions and doubts

1. **P.681-11 duplicates a parameter set.** The table for Suburban, 70
   degrees, 2.2 GHz is identical in every entry to Urban, 70 degrees. One
   of them is probably a copying error in the Recommendation.
2. **P.681-11 mislabels rows** in the Village, 30 degrees, 2.2 GHz table
   (the row holding the mean direct levels is labelled as multipath
   coefficients). The values were assigned here by position.
3. **Two ITU versions give blocked durations that differ tenfold.**
   P.681-6: blocked-state median 1.5 to 3.3 m (1.5 GHz, thresholds on
   local mean, suburban and wooded). P.681-11: BAD-event median 7 to 44 m
   (2.2 GHz, clustered slow level, minimum event lengths). Frequency and
   place differ, but the main cause is the definition of a state. Any
   duration quoted from either must carry its definition.
4. **GV98 contradicts itself on non-fade durations**: its section 5.7
   gives 0.22 m and 0.18 m at the "90%" level, its section 5.10 gives the
   same distances at the 50 percent level. The fitted formula gives them
   at 50 percent, which is used here.
5. **GV98 Figure 3-22** is captioned as L band where the text describes
   870 MHz (foliage against no foliage, 24 percent mobile and 35 percent
   static). The figure was not used.
6. **The shadowed share from one data set depends on the model.** The
   total-shadowing fit gives S = 0.60, 0.59, 0.25 (urban, suburban,
   highway); the two-state fit to the same recordings gives bad shares of
   0.79, 0.57, 0.19. GV98 also reports that S changed with the antenna.
7. **A1303 calls the minimum state length the "average length".** Its
   "state 2 average length" equals Lframe, whereas the chain it describes
   has a mean run of Lframe/(1 - P_ii), four to fifteen times longer.
8. **The three-state "state probabilities" are per frame.** Because frame
   lengths differ by state, the share of distance differs from the
   tabulated W (0.57, 0.36, 0.06 against 0.5, 0.375, 0.125 in the Open
   set). Which of the two Fontan01 intends was not checked.
9. **Citation slips in the sources.** ETSI584 cites Lutz91 as volume 43;
   the registry gives volume 40. GV98 cites Karasawa et al. as 1994 in
   its text and 1995 in its reference list.
10. **The MathWorks example is internally odd.** Mean state durations of
    21 s and 24.5 s with a Doppler shift implying 2 km/h correspond to
    about 12 m and 14 m, shorter than any bad length in section 3.2. It
    may pair durations computed for one speed with a Doppler shift for
    another. It is not used as evidence of the channel.
11. **VT95 is partly unreadable.** The scanned text gives two different
    sampling intervals and pecan-tree medians that do not agree with each
    other. Only the figures repeated consistently are used in section
    7.2.
12. **GV98 Table 10-2 could not be reconciled with Table 10-1.** Read as
    a lognormal in θ/c, its parameters give a city-centre 90th percentile
    above 90 degrees. Only the directly tabulated statistics are used.
13. **"Gap likelihood" in P2145-2 is undefined in the text read.** The
    building-run lengths of section 7.5 rest on one reading of it.
14. **A design judgement in ETSI584 against the aim of the brief.** The
    DVB-SH guidelines say that at pedestrian speed continuity comes from
    link margin and user cooperation and not from deeper time
    interleaving, and treat a quasi-static terminal by first-order
    statistics. They also say that long interleaving can worsen reception
    when the margin is below 4 dB (section 5.3). The brief asks that interleaving "do the remainder" up to
    the margin. The two are consistent only if the interleaving span is
    long against the blocked durations of sections 4.4 and 7.4 (tens of
    seconds to minutes when walking, a large part of a pass when
    standing); the ETSI statement was made for an interleaver of at most
    30 s and a broadcast service.
15. **Margin and the brief's rule of thumb.** The brief relates a 3 dB
    margin to losing half the message. The sources describe building
    blockage at L and S band as 13 to 20 dB deep with a wide spread, that
    is, mostly beyond a 13 dB margin, and report a 5 to 13 dB range in
    which added margin buys little urban availability. Tree shadowing
    (about 10 dB) falls inside a 13 dB margin. Whether a blocked interval
    at 145 or 435 MHz is a complete loss or a partial one is not settled
    by any source read.
16. **Validity against use.** P.681's state model is stated for 20 degrees
    and above; a low-orbit satellite spends 67 to 84 percent of its
    in-view time below 20 degrees. The knife-edge formula assumes small
    angles; nearby obstacles at 145 and 435 MHz violate it.
17. **Independence of the corroboration is limited.** The P.681-6 urban
    state probabilities, the Karasawa beacon measurement and the
    photogrammetric table agree, but all rest on Japanese urban data of
    the early 1990s. The two P.681-11 urban sets and the Munich scenery
    are European. Nothing here represents North American or Asian
    high-rise cores, forests in leaf at VHF, or mountain valleys.
