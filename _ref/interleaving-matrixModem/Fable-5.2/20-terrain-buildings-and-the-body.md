# Terrain, buildings and the body: how they interrupt a signal, and for how long

26 December 2026 · research note · written from two evidence reviews of
this pass and their script outputs · no modem code, interface or planner
value is changed

Terrain, buildings and the operator's own body take a signal away in long
unbroken pieces, not in a scatter of short gaps. **For every terminal
except a vehicle, one blocked event outlasts a short word and often several
words.** A blocked event is one unbroken stretch in which an obstacle hides
the source. A word is ten message bits sent as one unit, about 5 s, 20 s,
123 s or 1,024 s long, or hours at the longest. On foot a blocked event
lasts 8 to 70 s on average and 0.7 to
7 minutes once in a hundred events. For a standing terminal, a house or a
hill in the path of a passing satellite hides it for minutes, up to the
rest of the pass. The walking figures are distances measured from a road at
1.5 to 2.2 GHz and divided by a walking speed `[derived]`. No source read
measured such durations with a walking or a standing receiver. **No source
read bounds the longest outage**: the laws that fit the recordings have no
upper limit, and in the city sets 12 to 17 % of all blocked distance lies
in events longer than 300 m `[derived]`.

**The two examples in the user's request are both supported, but
differently.** Going indoors is a change of level that arrives within about
0.7 to 5 s on foot `[review inference]` and then lasts for as long as the
person stays. Its depth runs from inside the margin (the signal available
beyond what the receiver needs) to total loss: a median of 5 to 10 dB in a
house of ordinary construction `[measured, 88 to 756 MHz]`, and 17.5 to
73.1 dB as the median along walks through large buildings `[measured, near
150 MHz]`. A satellite climbing over terrain is
hidden for one unbroken stretch at the start of the pass. A skyline 10°
high all round hides 25 to 38 % of an overhead pass, split between its two
ends `[derived]`, and the signal then returns through a ramp of tens of
seconds to minutes, still 6 dB down when the satellite reaches the skyline
`[derived, theory]`. **None of this was measured on a satellite path at
145 MHz or 435 MHz.** The outdoor blockage statistics are at 860 MHz and
above, the building figures come from transmitters on the ground at
neighbouring frequencies, and the skyline ramp is diffraction theory.

## 1. How to read the figures

**Labels.** Every figure keeps the label its review gave it: `[measured]`;
`[derived]` (arithmetic from stated inputs); `[modelled]`; `[standard]` (a
Recommendation or a specification); `[simulated]`; `[operator report]`;
`[review inference]` (a reading that can be wrong). "Second-hand" means
read in a later document that reports the figure; "abstract only" that the
paper itself was not read; "read from plot" taken off a printed graph by
eye, good to 1 or 2 dB. Arithmetic done for this note is marked *derived
here* and shown. A label in a table caption covers the whole table.

**Sources.** BS is the [review of blockage and shadowing][bs]. BE is the
[review of building entry, the body and a person on foot][be]. CALC is the
[theoretical calculations][calc] of this pass. Section numbers follow the
abbreviation. "BS script" and "BE script" are the printed outputs of the
reviews' arithmetic ([BS][bs-out], [BE][be-out]). "The Recommendation"
without a number is ITU-R P.681, the International Telecommunication
Union's propagation data for the land mobile-satellite service. "The
handbook" is the 1998 handbook of Goldhirsh and Vogel on propagation
effects for vehicular and personal mobile satellite systems. "The ETSI
guidelines" are the implementation guidelines of the European
Telecommunications Standards Institute (ETSI) for DVB-SH, a satellite
broadcast standard for handheld receivers. NIST (the National Institute of
Standards and Technology) and NTIA (the National Telecommunications and
Information Administration) are United States government agencies whose
reports are cited by number.

**Frequencies.** The modem's satellite links are at 145 and 435 MHz. HF is
3 to 30 MHz, VHF 30 to 300 MHz and UHF 300 MHz to 3 GHz. "L band" here is
1.3 to 1.6 GHz and "S band" about 2.2 GHz. **Every measured outdoor
blockage figure in sections 2 to 5 comes from 860 MHz or above, most from
1.5 to 2.2 GHz, and almost all from a moving vehicle, with a geostationary
satellite or a helicopter, balloon or airship as the source**
([BS §1.3][bs-1], [§9.1][bs-9]). A statement about 145 MHz, 435 MHz or HF
is marked as theory, as scaled with its law, or as not found.

**Whose motion sets the clock.** Blockage has no time structure of its
own. An obstacle hides a direction, and time enters only through motion
([BS §1.3][bs-1]):

- *The terminal moves under a fixed source.* A duration is a distance
  divided by a speed. Nearly every measurement is of this kind.
- *The terminal stands and the satellite moves.* A duration is the angle an
  obstacle covers divided by the angular rate of the path. No measured
  durations were found; they come from geometry (section 4).
- *Neither moves.* The loss is a property of the place and has no
  duration: the path works at that spot or it does not.

**Terms**, each used in one sense.

| Term | Meaning |
|---|---|
| Elevation | The angle of the path above the horizon |
| First Fresnel zone | The region around the direct path that carries most of the energy. For a distant source its radius at an obstacle `d` away is `√(λd)`, `λ` being the wavelength |
| Clear, shadowed, blocked | Clear: the zone is unobstructed. Shadowed: something that attenuates, usually a tree crown, lies in it. Blocked: a building or a hill fills it, and what arrives has bent over the edge (diffraction) or bounced off other surfaces |
| State model | A description of the path as switching among two or three states, each with its own distribution of signal level |
| Event, event length | One unbroken stay in a state. The sources measure it in metres travelled |
| Markov chain | A state model in which the next state depends only on the present one. Its event lengths are exponential: the chance of exceeding `x` is `exp(−x/mean)` |
| Semi-Markov model | A state model whose event lengths are drawn from a fitted distribution instead |
| Mask | The elevation of the skyline in a given direction. A satellite below it is hidden |
| Building entry loss | The median level just outside a building less the median level inside it at the same height |
| Margin | Signal available beyond what the receiver needs, in dB |
| Tone, word | A tone is one frequency held for one tone duration, 16 ms to 1.28 s. A word is ten message bits, coded and sent as one unit; it lasts about 5 s, 20 s, 123 s or 1,024 s, and a message is 1 to about 130 words ([note 10][n10]) |

**A duration belongs to the rule that classified it.** One Recommendation
gives two answers ten times apart. Its 2003 edition sorts samples by
thresholds of 5 and 10 dB on the local average and finds blocked events
with a median of 1.5 to 3.3 m. Its 2019 edition groups the slowly varying
level over a window of 10 to 30 wavelengths, absorbs short interruptions
into the surrounding state, and finds medians of 5 to 44 m `[standard, from
measurements]`. Place and frequency differ, but the main cause is the
definition ([BS §4.4][bs-44], [§4.5][bs-45]). Every duration below names
its model.

**Lognormal and power-law tails.** A length is *lognormal* when its
logarithm follows the bell curve. Most events are then short, a few are
many times the median, and the fitted curve has no upper limit: in the city
set at 20° the median is 44 m, the mean 70 m, and one event in a hundred
exceeds 403 m. A *power law* says that the chance of exceeding a length
falls as a fixed power of the length. When that power is below 1, as for
every clear interval fitted here, the average is not finite: it is set by
the longest stretch in the record. Both are called heavy-tailed, against
the exponential law of a Markov chain, whose long events die away quickly.

**Converted figures.** Distances are turned into time at 1.0 and 1.5 m/s
(walking), 50 km/h (13.9 m/s) and 90 km/h (25 m/s). Every such figure is
`[derived]` and assumes straight travel at constant speed past obstacles
like those of the measurement. It does not describe a person who stops,
turns or stands under a tree ([BS §1.4][bs-1]).

**Moderate, severe, worst.** Three words, one sense throughout.

- *Moderate*: the middle of the distribution (median or mean) in ordinary
  surroundings: a suburban or residential street, a skyline of about 5°, a
  house of ordinary construction.
- *Severe*: the middle of the distribution in the most obstructed
  surroundings that were measured (a city street, a large masonry
  building), or the value exceeded once in ten in ordinary surroundings.
- *Worst*: the value exceeded once in a hundred in the most obstructed
  surroundings measured, or the largest value any source records. It is the
  worst the evidence records. It is not a limit.

For buildings these are the three classes of [BE §11.1][be-111].

## 2. Durations of blocked events by terminal motion

**A vehicle crosses a blocked event in seconds and a walker in tens of
seconds to minutes. For a standing terminal these models give no duration
at all.** Every length below was measured in metres, from a road. Every
time is a conversion.

### 2.1 The model in force: lognormal events at 2.2 GHz

Recommendation [ITU-R P.681-11][p681-11] (2019) alternates two kinds of
event. It calls them GOOD and BAD and says that they need not coincide
with clear and blocked. Lengths are lognormal in metres of travel, cut off
below at a minimum. The level of the direct signal is drawn afresh for
every event. The parameters here are for 2.2 GHz, from a helicopter
holding each elevation in and around one medium-sized city in France, on
an antenna 1.5 to 2 m above a road with a gain below 5 dBi (decibels over
an antenna that radiates equally in all directions). The model is stated
for elevations of 20° and above ([BS §4.1, §4.4][bs-44]).

BAD events at 2.2 GHz. Lengths and levels `[standard, from measurements]`;
event statistics and times `[derived]` (BS script §2). Entries are mean /
exceeded by one event in ten / exceeded by one event in a hundred. A
length in metres is also the time in seconds at 1.0 m/s.

| Surroundings, elevation | Share of distance in BAD | BAD level, dB below line of sight (spread) | BAD length, m | At 1.5 m/s | At 50 km/h, s | At 90 km/h, s | GOOD mean at 1.0 m/s |
|---|---|---|---|---|---|---|---|
| Urban 20° | 0.75 | 18.2 (3.3) | 70 / 147 / 403 | 47 s / 98 s / 4.5 min | 5.0 / 10.6 / 29 | 2.8 / 5.9 / 16 | 21 s |
| Urban 30° | 0.53 | 17.4 (4.0) | 41 / 88 / 299 | 27 s / 59 s / 3.3 min | 2.9 / 6.3 / 22 | 1.6 / 3.5 / 12 | 36 s |
| Urban 45° | 0.28 | 15.5 (3.3) | 49 / 107 / 380 | 33 s / 71 s / 4.2 min | 3.5 / 7.7 / 27 | 2.0 / 4.3 / 15 | 2.2 min |
| Suburban 20° | 0.55 | 13.9 (2.6) | 30 / 65 / 263 | 20 s / 44 s / 2.9 min | 2.1 / 4.7 / 19 | 1.2 / 2.6 / 10.5 | 24 s |
| Suburban 30° | 0.22 | 12.0 (3.5) | 18 / 34 / 73 | 12 s / 23 s / 49 s | 1.3 / 2.4 / 5.2 | 0.7 / 1.4 / 2.9 | 74 s |
| Suburban 45° | 0.04 | 10.4 (2.4) | 15 / 28 / 62 | 9.8 s / 19 s / 41 s | 1.1 / 2.0 / 4.5 | 0.6 / 1.1 / 2.5 | 8.9 min |
| Village 20° | 0.45 | 15.2 (5.1) | 30 / 64 / 257 | 20 s / 43 s / 2.9 min | 2.1 / 4.6 / 18.5 | 1.2 / 2.6 / 10 | 37 s |
| Rural wooded 20° | 0.51 | 10.7 (2.6) | 27 / 59 / 284 | 18 s / 39 s / 3.2 min | 2.0 / 4.2 / 20 | 1.1 / 2.4 / 11 | 26 s |
| Rural wooded 30° | 0.43 | 10.4 (2.4) | 24 / 52 / 175 | 16 s / 35 s / 1.9 min | 1.7 / 3.8 / 13 | 0.9 / 2.1 / 7.0 | 33 s |
| Rural wooded 45° | 0.30 | 10.3 (2.3) | 27 / 58 / 185 | 18 s / 39 s / 2.1 min | 1.9 / 4.2 / 13 | 1.1 / 2.3 / 7.4 | 71 s |
| Residential 20° | 0.13 | 10.8 (2.3) | 12 / 26 / 84 | 8.2 s / 18 s / 56 s | 0.9 / 1.9 / 6.1 | 0.5 / 1.1 / 3.4 | 99 s |

In the suburb the mean falls from 30 m at 20° to 15 m at 45°. In the city
it stays between 41 and 70 m up to 45°, and only the share of distance
falls. In the rows at 20° and 30° a GOOD event lasts 21 to 99 s on average
at 1.0 m/s, so on foot the path changes state about once or twice a
minute (*derived here*: in those rows one GOOD event, one BAD event and
two transitions together average 60 to 118 m, from BS script §2, and hold
two changes of state). In
summary `[derived]` ([BS §7.1][bs-7], [§11.1][bs-11]): **at 50 to 90 km/h
a BAD event lasts 0.5 to 5 s on average and 2.5 to 29 s once in a hundred;
at walking speed 8 to 70 s on average and 0.7 to 7 minutes once in a
hundred.**

### 2.2 Older and other state models

Mean lengths `[measured fit, second-hand]` for the two-state chain and
`[modelled from measurements, second-hand]` for the three-state chain;
times `[derived]` ([BS §3.2, §3.3][bs-3], [§5.2][bs-52]).

| Model, band, elevation | State | Mean, m | 1.0 m/s | 1.5 m/s | 50 km/h | 90 km/h |
|---|---|---|---|---|---|---|
| Two-state Markov chain (Cygan and others 1988), L band, 21° to 24°, van | Urban, bad | 88 | 88 s | 59 s | 6.3 s | 3.5 s |
| | Suburban, bad | 60 | 60 s | 40 s | 4.3 s | 2.4 s |
| | Highway, bad | 161 | 2.7 min | 107 s | 11.6 s | 6.4 s |
| Three-state Markov chain (Pérez-Fontán and others 2001, as reproduced in [ETSI TS 102 584][etsi584]), about 2.2 GHz, 40°, vehicle | Suburban, not line of sight | 23.6 | 23.6 s | 15.7 s | 1.7 s | 0.94 s |
| | Suburban, deep shadow | 10.6 | 10.6 s | 7.1 s | 0.76 s | 0.42 s |
| | Intermediate tree shadow, not line of sight | 30.6 | 30.6 s | 20.4 s | 2.2 s | 1.2 s |
| | Intermediate tree shadow, deep shadow | 16.4 | 16.4 s | 10.9 s | 1.2 s | 0.66 s |

Good runs of the two-state chain average 24 m (urban), 45 m (suburban) and
704 m (highway). In the superseded threshold model ([P.681-6][p681-6],
1.5 GHz, van, London suburbs in winter) a stretch that is not clear
averages 7.2 to 12.1 m, which is 7 to 12 s at 1.0 m/s and 0.5 to 0.9 s at
50 km/h; its fully blocked state alone averages 2.6 to 5.6 m, with 17 to
37 m once in a hundred `[standard, from measurements; derived]`
([BS §4.5][bs-45]).

### 2.3 What was measured and what was converted

- **Measured:** lengths in metres, with the source fixed in direction, at
  L band, 1.5 GHz and 2.2 GHz, at elevations of 13° to 70°, from a van or
  an antenna at road height.
- **Converted:** every time in this section. The vehicle columns are
  closest to the measurement. The walking columns assume that a pedestrian
  meets the same obstacles along the same roads. **No source read reports
  state durations measured with a walking receiver** ([BS §7.1][bs-7]).
  Sources that bear on it were not opened or not searched for (section
  13): Lehner and Steingass 2003 on the pedestrian satellite channel, and
  later campaigns of the German Aerospace Center (DLR) at 1.82 GHz for
  handheld terminals.
- **A pedestrian campaign exists but gives no durations.** In Munich in
  2002 an airship transmitted at 1,460 to 1,560 MHz to an antenna carried
  by a walking person. Its output is a navigation model and street
  statistics ([ITU-R P.2145-2][p2145]). From those (houses 22 m wide in the
  city and 16 m in a suburb, gaps of 27 and 15 m) the review infers that a
  walker beside a row that hides the satellite is blocked for a mean of
  122 m in the city (2.0 min at 1.0 m/s, 82 s at 1.5 m/s) and 57 m in a
  suburb (57 s, 38 s), and that 14 % of city runs exceed ten houses
  `[review inference]`. It rests on one reading of a term the report does
  not define. It is of the same order as the Urban 20° row, obtained
  independently ([BS §7.2, §7.5][bs-7]).
- **Fine structure is a separate thing.** Inside a stretch shadowed by
  roadside trees the signal fades at the scale of the wavelength. At
  1.5 GHz and 51°, with a 5 dB threshold, from vehicles at 5 to 25 m/s on
  2.4 to 33 km of Australian road, a fade has a median length of 0.22 m
  `[standard, from measurements]` and exceeds 3.72 m once in a hundred
  `[derived]` from the fitted lognormal law: 9 to 16 ms
  at 50 to 90 km/h and 0.15 to 0.22 s on foot at the median, 0.15 to
  0.27 s and 2.5 to 3.7 s once in a hundred `[derived]`. The clear
  intervals between follow a power law with a median of 0.18 to 0.22 m.
  Roads differed in how often they were shadowed (the fade exceeded 5 dB
  for 5.9 % to 36 % of the distance), not in how long a fade lasted
  ([BS §4.3][bs-4]). Vegetation has a note of its own.
- **Not covered:** a standing terminal (section 4); and elevations below
  20° in the model in force, where a low-orbit satellite spends 67 to 84 %
  of its time in view `[derived]`.
- **At 145 and 435 MHz:** no measurement was found. Diffraction theory
  makes shadow edges 3.2 and 1.9 times wider than at 1.5 GHz, so events
  would be
  expected to lengthen and the two levels to move together. No source read
  tests this `[review inference]` ([BS §9.3][bs-9]).

## 3. The heavy tail

**The longest events hold a large part of all blocked time, and nothing in
the sources read limits them.**

**What the fitted laws say.** The model in force cuts its lognormal curves
off from below and not from above. In its three city sets one BAD event in
a hundred exceeds 300 to 400 m, and 12 to 17 % of all BAD distance lies in
events longer than 300 m, which is 5 minutes at 1.0 m/s `[derived]`
([BS §4.4][bs-44], [§10.1][bs-10]). Not every set has such a tail:
Suburban 30° has 0.02 of its BAD distance beyond 100 m and none beyond
300 m.

Share of BAD distance, and so of blocked time at constant speed, in events
longer than a given length, 2.2 GHz `[derived]`. The last column is
*derived here*: for an exponential law with mean `m` the share of distance
in events longer than `x` is `(1 + x/m)·exp(−x/m)`.

| Set | Mean BAD length, m | Longer than 100 m | Longer than 300 m | Exponential law of the same mean, longer than 300 m |
|---|---|---|---|---|
| Urban 20° | 70 | 0.52 | 0.14 | 0.072 |
| Urban 30° | 41 | 0.39 | 0.12 | 0.005 |
| Urban 45° | 49 | 0.47 | 0.17 | 0.016 |
| Suburban 20° | 30 | 0.38 | 0.14 | 0.0005 |
| Rural wooded 20° | 27 | 0.44 | 0.19 | 0.0002 |

The fitted law puts 2 to about 900 times more of the blocked distance
beyond 300 m than an exponential law of the same mean.

**What first-order Markov chains miss** ([BS §3.4][bs-3], [§5.4][bs-54],
[§10.2][bs-10]):

- *The long events.* The two-state chain gives a bad run longer than 300 m
  a chance of 0.033 in the city and 0.0067 in the suburb, and longer than
  1 km about 1 in 100,000 and 6 in 100 million. The three-state chain
  gives its deep state a chance of 2 in 100,000 (suburban) of exceeding
  100 m `[derived]`.
- *The many short fades.* The handbook of [Goldhirsh and Vogel][gv98]
  judges the two-state lengths reasonable where buildings block the path
  and says that under suburban trees the model fails to predict the many
  short fades of real recordings.
- *The variety of surroundings.* The ETSI guidelines judge two states too
  few and use three.
- *More than one length scale per state.* The authors of the two-state
  chain also fitted a four-state one, which is itself evidence that one
  exponential per state did not describe the recordings.
- Three groups replaced exponential lengths with lognormal or power-law
  ones after looking at recordings: Bråten and Tjelta 2002 and Arndt and
  others 2012 (both abstract only), and the Recommendation between 2003
  and 2019. They are not fully independent.

**No source read bounds the longest outage** ([BS §10.1, §10.3][bs-10]):

- No source read gives a maximum blockage length or a distribution fitted
  to the longest events. The fits rest on finite records.
- Tunnels, overpasses and bridges are named as causes of the extreme tail
  on Japanese expressways, in Pasadena and in the Recommendation, without
  a single duration ([BS §6.4][bs-6]).
- At 5° to 8° elevation the handbook reports fades beyond the measuring
  range for 1 % of distance, from terrain and several trees in line.
- Statistics from the three-state chain need 1 hour of simulated time at
  50 km/h and 3 hours at 3 km/h to settle; the Recommendation asks for
  100 km. A few minutes of travel are far from an average.
- Every model is steady within one class of surroundings at one elevation.
  None describes leaving a building, entering a street canyon or a tunnel,
  passing from open road into forest, or the change of elevation during a
  pass. Such a change has no characteristic duration in these sources: it
  lasts until the user or the satellite leaves the condition.

## 4. The standing terminal under a moving satellite

**For a standing terminal the loss is set by the skyline and the pass. It
comes as one unbroken block per obstacle, minutes long. It is derived from
geometry: no source read measured it.**

### 4.1 Why the vehicle models do not apply

For a standing terminal the path turns, and the shadow of an obstacle at
distance `d` crosses the terminal at `d` times the angular rate. The
elevation of a low-orbit satellite changes by 0.02 to 0.07° per second
near the horizon and by up to 0.27° (1,500 km altitude) or 1.0° (420 km)
per second overhead. Shadows of objects 20 m away therefore cross a
standing terminal at 0.017 to 0.31 m/s, against 1.0 to 1.5 m/s for a
walker `[derived]` ([BS §7.4][bs-74]).

### 4.2 How high skylines are

The only measured skyline statistics found are optical, from fisheye
photographs classified direction by direction `[measured, optical]`
([BS §6.2][bs-62], [§8.1][bs-8]).

| Place | Images | Mean skyline | 90th percentile | Sky visible above 10° |
|---|---|---|---|---|
| Rural Austin, Texas (sparsely tree-lined road) | 39 | 5.3° | 10.9° | 98 % |
| Suburban Austin (one- and two-storey houses) | 86 | 7.4° | 16.6° | 95 % |
| Austin business district | 106 | 25.8° | 55.2° | 77 % |
| San Antonio business district | 96 | 27.7° | 53.5° | 68 % |

These are flat sites without significant tree shadowing. **No skyline
statistics for hilly, mountainous or forested country were found**, which
is the case the user's request names. The mask is therefore a free
parameter in what follows.

From 236 photographs at the pavement edge in five Japanese cities in 1993,
the blocked share of directions falls from 0.95 below 5° through 0.75 at
10° to 14°, 0.56 at 20° to 24° and 0.42 at 30° to 34° to 0.06 above 80°
`[measured, optical]`. Weighted by the time a single low-orbit satellite
spends at each elevation, that street blocks it for 53 to 59 % of the time
it is above 10° `[review inference: an optical classification made for
1.5 GHz, applied to another orbit]` ([BS §6.2][bs-62] for the photographs
and their blocked shares, [§7.3][bs-7] for the weighting).

### 4.3 The share of a pass below a mask

For a circular orbit over a sphere, ignoring Earth rotation and refraction
`[derived, theoretical geometry]` ([BS §8.2][bs-82]). An overhead pass
lasts 10.4 to 23.1 minutes from horizon to horizon and 6.4 to 17.5 minutes
above 10°, for altitudes of 420 to 1,500 km. Each cell gives (a) the part
of an overhead pass below the mask, (b) the part of all time in view over
all passes, and (c) the share of passes that never rise above it.

| Mask all round | 420 km: a / b / c | 800 km | 1,200 km | 1,500 km |
|---|---|---|---|---|
| 3° | 14 / 25 / 13 % | 10 / 19 / 10 % | 9 / 16 / 8 % | 8 / 15 / 7 % |
| 5° | 22 / 39 / 21 % | 17 / 30 / 16 % | 14 / 26 / 13 % | 13 / 24 / 12 % |
| 10° | 38 / 62 / 38 % | 31 / 51 / 29 % | 27 / 45 / 25 % | 25 / 42 / 22 % |
| 15° | 51 / 75 / 50 % | 42 / 66 / 40 % | 37 / 60 / 35 % | 34 / 56 / 32 % |
| 20° | 60 / 84 / 59 % | 51 / 76 / 50 % | 46 / 70 / 44 % | 43 / 67 / 40 % |
| 30° | 72 / 92 / 72 % | 65 / 87 / 63 % | 60 / 83 / 58 % | 57 / 81 / 55 % |

With the same mask all round the lost time is split between the two ends
of the pass. With a ridge on one side it is one block at one end. In
minutes, *derived here* from the pass durations above: a 10° mask hides
10.4 − 6.4 = 4.0 minutes of an overhead pass at 420 km and 23.1 − 17.5 =
5.6 minutes at 1,500 km, that is 2.0 to 2.8 minutes at each end. A low
pass loses more and crosses the mask more slowly: at 1,500 km a pass that
peaks at 12° is above a 10° mask for 5.9 minutes and crosses it at 0.021°
per second.

### 4.4 A house or a hill in the path

Time behind one obstacle, crossed squarely `[derived, geometry only]`
([BS §7.4][bs-74]):

| Obstacle | Angular width | At 0.05°/s | At 0.3°/s |
|---|---|---|---|
| Lamp post 0.2 m wide at 5 m | 2.3° | 46 s | 7.6 s |
| Tree trunk 0.5 m at 10 m | 2.9° | 57 s | 9.5 s |
| Tree crown 5 m at 10 m | 28° | 9.4 min | 94 s |
| House 16 m wide at 15 m | 56° | 19 min | 3.1 min |
| Building 60 m wide at 30 m | 90° | 30 min | 5.0 min |
| Hill 2 km wide at 5 km | 23° | 7.5 min | 75 s |

The review also lists 0.02° per second, which gives 19 to 75 minutes for
the last three rows. A pass lasts at most 23 minutes, so such an entry
means only that the satellite stays hidden for the rest of the pass. The
rates are elevation rates, and the review does not tabulate how fast the
path sweeps sideways behind an obstacle, so the table is an order of
magnitude (section 11, item N7). The conclusion does not depend on that:
**a house or a hill in the wrong direction removes one unbroken part of a
pass, often a large part, and not a scatter of short gaps.**

A narrow object casts a deep shadow only if it is wide against the first
Fresnel zone, whose radius at 5 m is 3.2 m at 145 MHz, 1.9 m at 435 MHz
and 1.0 m at 1.5 GHz `[derived]`. A pole or a trunk cannot block the zone
at 145 or 435 MHz `[review inference from diffraction theory; no
measurement at 145 or 435 MHz was found]`.

### 4.5 The ramp at the skyline

A satellite does not switch on as it clears a ridge. Recommendation
[ITU-R P.526-16][p526] gives the loss behind a single sharp edge
`[standard]`. From the exact formula `[derived]`: the loss is 6 dB exactly
at the geometric skyline, and it falls to 1 dB only when the satellite is
1.1° (145 MHz) or 0.66° (435 MHz) above a ridge 1 km away, and 0.36° or
0.21° above one 10 km away. The ramp is wider at lower frequency and for
nearer obstacles ([BS §8.3][bs-83]).

Time for the loss to fall from 20 dB to 1 dB `[derived, theory]`:

| Frequency | Ridge distance | Angle | At 0.02°/s | At 0.05°/s | At 0.3°/s |
|---|---|---|---|---|---|
| 145 MHz | 1 km | 5.3° | 4.4 min | 105 s | 18 s |
| 145 MHz | 10 km | 1.7° | 83 s | 33 s | 5.5 s |
| 145 MHz | 30 km | 0.96° | 48 s | 19 s | 3.2 s |
| 435 MHz | 1 km | 3.0° | 2.5 min | 61 s | 10 s |
| 435 MHz | 10 km | 0.96° | 48 s | 19 s | 3.2 s |
| 435 MHz | 30 km | 0.55° | 28 s | 11 s | 1.8 s |

Behind a ridge 1 km away the signal is already within 13 dB when the
satellite is still 1.6° (145 MHz) or 0.93° (435 MHz) below the skyline,
which is 32 s and 19 s early at 0.05° per second; for a ridge 10 km away,
10 s and 5.9 s `[derived, theory]`.

Limits ([BS §8.5][bs-85]). Real ridges are rounded, wooded and multiple,
which adds loss. Ground reflection at low elevation and bending in the
atmosphere are left out. For obstacles 100 m away or nearer the computed
widths at 145 and 435 MHz (10° to 37°) break the small-angle condition of
the formula: the ramp is then broad, but the numbers are not reliable
([BS §8.3][bs-83]).
**No measurement of a low-orbit satellite emerging from behind terrain at
145 or 435 MHz was found. These durations are theory.**

### 4.6 What the evidence supports for "a satellite climbing over obstructing terrain"

- **By geometry `[derived]`:** one unbroken block at the start of the
  pass, and another at the end if the mask is all round. For a 10° mask it
  is 25 to 38 % of an overhead pass, 2.0 to 2.8 minutes at each end, and
  42 to 62 % of all time in view; 22 to 38 % of passes never clear it.
- **By diffraction theory `[derived]`:** a ramp of 33 to 105 s at 145 MHz
  and 19 to 61 s at 435 MHz from 20 dB to 1 dB, for a ridge 1 to 10 km
  away at 0.05° per second, 6 dB down at the geometric skyline.
- **Measured:** only skylines, photographed at four flat sites in Texas
  and from the pavement in five Japanese cities (section 4.2), and one set
  of signal levels (not durations) from standing receivers watching
  navigation satellites at 1.575 GHz: beside a water tower the fade
  exceeded for 1 % of samples was 13.5 dB when blocked and 4 dB when clear
  `[measured; scanned text, partly unreadable]`. The receiver could
  measure fades of up to about 15 dB, so the blocked figure lies near the
  limit of the instrument (this note's reading) ([BS §7.2][bs-7]).
- **Not supported:** any measured duration; any measurement at 145 or
  435 MHz; any skyline statistics for hills or mountains; and the share of
  a message lost, which depends on when in the pass the message is sent.

## 5. Depth

**At 1.5 to 2.2 GHz the level takes one of two values: near the clear
level, or 10 to 20 dB below it. Little distance is spent in between, so in
a model fitted to street photographs at 1.5 GHz a margin between about 5
and 13 dB may buy almost nothing in a city street. At
145 and 435 MHz the blocked level is expected to be shallower and its
edges softer, and no source read measured either.**

### 5.1 Two values at L and S band

| Source, band, elevation | Shadowed by trees | Blocked | Label |
|---|---|---|---|
| P.681-11, 2.2 GHz, 20° to 70°, one French city region (GOOD level 0 to 3.4 dB down) | | BAD level: urban 12.9 to 18.2 dB down; suburban 10.4 to 13.9; village 8.4 to 15.2; rural wooded 6.8 to 10.7. Spread between events 1.8 to 5.1 dB | `[standard, from measurements]` |
| Urban three-state fade model, 1.5 GHz, fitted to a Tokyo measurement at 32° | Mean 10 dB down, spread 3 dB | Mean 20 dB down, spread 7.3 dB | `[modelled]` |
| Lutz and others 1986, L band, 24°, van | | "Shadowed" mean 10.7 dB down (urban), 9.3 (suburban), 7.7 (highway); spread 3.0, 2.8, 6.0 dB | `[measured fit, second-hand]` |
| Pérez-Fontán three-state chain, about 2.2 GHz, 40° | 3.7 and 8.2 dB down | Deep state 15.0 dB down (spread 5.9) and 17.0 (3.1) | `[modelled from measurements, second-hand]` |
| Hess 1980, 860 and 1,550 MHz, Denver | | Fades of 25 dB typical in urban areas, about 10 dB in suburban and rural areas | `[measured, second-hand]` |

([BS §3.2][bs-3], [§4.4][bs-44], [§5.1][bs-51], [§6.1][bs-6],
[§6.3][bs-63].) With a clear line of sight, reflections alone keep the
fade below about 8 dB for 99 % of distance at 870 MHz and 1.5 GHz
`[derived from the stated ranges of the fits]`. The lowest measured
frequency and elevation found is 870 MHz at 5° in Canadian woodland, one
distribution: the fade exceeded 21.5 dB for a tenth of the distance and
30 dB for a hundredth `[measured, second-hand]`.

The review's summary `[review inference]`: near 0 dB when clear; 13 to
20 dB down with a spread of 2 to 7 dB when blocked by buildings; about
10 dB down when shadowed by trees. A 13 dB margin covers most tree
shadowing and a minority of building blockage ([BS §11.2][bs-11]).

### 5.2 The terrace between about 5 and 13 dB

With the urban three-state model applied to the Japanese photographs, the
cumulative distribution of the fade is flat between about 5 and 13 dB at
every elevation `[modelled from measured images, 1.5 GHz]`. The handbook
concludes that raising the margin beyond about 5 dB may bring no return
until 13 dB is passed: between the two, the margin is more than the clear
state needs and less than the blocked state demands. The same terrace was
seen in measurements on open freeways, where overpasses remove the direct
signal and the reflections together. At the level exceeded for 10 % of
directions the fade is about 6 dB at 82° and about 28 dB at 7°, and a
25 dB margin gives 90 % coverage only above about 17°
([BS §6.3][bs-63]).

### 5.3 What is and is not known at 145 and 435 MHz

- **No measurement found.** Every blockage and shadowing measurement found
  is at
  860 MHz or above. One search aimed at 137, 150 and 400 MHz low-orbit
  systems found no blockage statistics. That is a statement about one
  search ([BS §9.1][bs-9]).
- **Diffraction theory, valid at all frequencies `[derived]`.** For the
  same geometry the loss behind an edge is 3 to 5 dB less at 435 MHz and 5
  to 10 dB less at 145 MHz than at 1.5 GHz, and shadow edges are 1.9 and
  3.2 times wider. With the path 5 m below a roof line 20 m away the loss
  is 14.5 dB at 145 MHz, 18.7 dB at 435 MHz and 23.9 dB at 1.5 GHz; 2 m
  below, 9.8, 12.2 and 16.3 dB; 15 m below, 23.3, 28.1 and 33.5 dB
  ([BS §8.4][bs-8]). Section 9 (c) gives the same for a ridge.
- **In streets the measured level is shallower than a single edge gives**,
  because reflections from other buildings fill the shadow: 13 to 20 dB
  at 1.5 to 2.2 GHz. Whether a blocked interval at 145 or 435 MHz is a
  complete loss or a partial one is settled by no source read.
- **Trees.** Two published laws scale tree loss with frequency, one
  supported from 870 MHz to 3 GHz and one stated for 0.8 to 20 GHz.
  Applied below their ranges they turn the roadside-tree fade exceeded
  for 10 % of the distance at 30° elevation, 11.0 dB at 1.5 GHz, into 5.9
  or 3.8 dB at 435 MHz and 3.4 or 0.7 dB at 145 MHz `[review inference;
  scaled by a square-root law and by an exponential law, both
  extrapolated]`. The sources read do not constrain tree depth at 145 MHz
  ([BS §9.3][bs-9]).
- **The head.** One illustrative measurement at 1.5 GHz and 32° found
  about 6 dB in the shadow of the head `[standard, from one measurement]`.
  Section 7.2 has the figures near 150 and 450 MHz.
- **HF.** Nothing in the blockage review applies to HF.

## 6. Building entry

**Going indoors costs a median of 5 to 10 dB in a house and 20 to more
than 70 dB in a large building. It arrives within seconds and then stays.
The standard model sits between the two groups and matches neither.**

### 6.1 Houses

Measured from transmitters on the ground ([BE §3.1][be-31]). No
measurement in a house at exactly 145 or 435 MHz was found. Placing those
frequencies in the same range is `[review inference]`, on the ground that
the medians vary by only a few dB from 88 to 756 MHz with no consistent
slope. The review could not open Report ITU-R P.2346-6 (2026), which it
names as the likeliest source of measured values close to 145 MHz and
calls its most important gap (section 13.3).

| Source | Frequency | Median or mean | Spread | Label |
|---|---|---|---|---|
| Germany, buildings typical for Germany ([ITU-R P.2346-1][p2346]) | 220, 223, 588, 756 MHz | 9.1, 8.5, 7.0, 8.5 dB; from the front into a far-side room 14.8, 13.3, 17.8, 16 dB | 3.5 dB between places at 220 MHz, 5.5 dB at 588 MHz | `[measured]` |
| United Kingdom suburban houses | UHF | 8.1 dB; far-side rooms 10.3, near-side 5.4 | 4.7 dB; about 3 dB within a room | `[measured]` |
| United Kingdom small modern house; large Victorian house | 88, 217, 698 MHz | About 10, 7.3, 5 dB; about 6.7, 9.5, 11.5 dB | 5.5 dB within a room, against 1.8 dB outside (88 MHz) | `[measured, read from plot]`; spread `[measured]` |
| Snider 1965, 16 to 17 masonry buildings, ground floor | 180 MHz | 5.5 dB horizontal, 1.2 dB vertical polarisation | 90 % of values between 24 and −9 dB, and 15 and −10 dB | `[measured, second-hand]` |

A negative value means the field inside was stronger than outside. Metal
in the envelope adds loss: foil-backed plasterboard and metallised double
glazing raised it by 5 to 10 dB, and foil over every window and door by a
further 5 dB `[measured, 88 to 5,760 MHz]`. If the loss is taken as normal
in decibels `[derived]`, the three rows nearest in frequency put 9 to
15 % of indoor positions beyond 13 dB, 34 to 40 % beyond 10 dB and 86 to
98 % beyond 3 dB. Two of the three are measured house sets (United Kingdom
houses at UHF, and Germany at 220 MHz). The third is the planning value of
Report ITU-R P.2346-1 for frequencies up to 200 MHz, 9.0 dB with a spread
of 3.0 dB `[standard]`, and the 9 % and the 98 % come from it. The two
measured sets alone give 13 and 15 %, 34 and 40 %, and 86 and 96 % (BE
script §2; [BE §12][be-12]; section 11, row N18).

### 6.2 Large buildings

| Source | Frequency | Loss | Label |
|---|---|---|---|
| Rice 1959, eleven large concrete and brick buildings in New York, main floor against the street | 150 MHz | Median about 22 dB; 8 dB at the 10 % point, 38 dB at 90 %, 51 dB at 99 % | `[measured, second-hand, read from plot]` |
| Mir and White 1974, five telephone exchanges | 104 to 470 MHz; 140 and 500 MHz | 4 to 8 dB 1.8 m inside the outer wall; 14 dB and 30 dB 13.7 m inside | `[measured, second-hand]` |
| [NIST Technical Note 1545][nist1545], transmitters carried through twelve large structures | 154 to 162 MHz, 23 walks | Walk medians 17.5 to 73.1 dB; quartiles 36.5, 42.5, 58.9 | Walk medians `[measured]`; quartiles `[derived from measured]`, across the walks recorded in the review |
| Same | 439 to 449 MHz, 22 walks | Walk medians 17.9 to 58.9 dB; quartiles 32.9, 38.6, 48.2 | Walk medians `[measured]`; quartiles `[derived from measured]`, across the walks recorded in the review |
| Stockholm, inside buildings | 460 to 1,860 MHz | Mean near 30 dB, spread near 8 dB | `[measured]` |

([BE §3.2][be-32].) Every NIST walk median exceeds 13 dB, and 19 of 23
near 150 MHz and 18 of 22 near 450 MHz exceed 30 dB `[derived]`. The
spread along one walk is about 12 dB. **The NIST values are not building
entry loss.** They are levels below a line-of-sight reference 15 to 80 m
outside, they include the distance walked and paths through basements and
garages, and the largest sit on the receiver's noise floor, so they are
lower bounds. They are the right evidence for how much a person loses by
walking deep into a large building, and the wrong evidence for what one
wall costs.

A plain wall explains little of this: a single slab costs 3.9 dB
(145.865 MHz) and 5.3 dB (435.640 MHz) for 0.2 m of concrete `[modelled;
the fit is extrapolated below its range]`. The tens of decibels come from
steel, foil and coated glass, several walls and floors in series, and
distance `[review inference]` ([BE §2.3][be-2]).

### 6.3 The standard model against the measurements

Recommendation [ITU-R P.2109-2][p2109] is a statistical model for sharing
studies, stated for about 80 MHz to 100 GHz, not specific to a site, and
validated only between probabilities of 0.01 and 0.99. It has two classes
of building and adds 0.212 dB per degree of elevation. Loss not exceeded
at 10 % / 50 % / 90 % of places, dB `[standard, evaluated; modelled for
these frequencies]` ([BE §2.1][be-21], BE script §1):

| Class, frequency | Elevation 0° | 30° | 60° | 90° |
|---|---|---|---|---|
| Traditional, 145.865 MHz | 5.9 / 14.1 / 23.0 | 8.6 / 17.8 / 27.5 | 13.4 / 23.2 / 33.3 | 19.3 / 29.4 / 39.5 |
| Traditional, 435.640 MHz | 5.7 / 13.9 / 23.8 | 8.5 / 18.5 / 29.4 | 13.4 / 24.3 / 35.6 | 19.3 / 30.5 / 41.9 |
| Thermally efficient, 145.865 MHz | 24.1 / 37.5 / 51.0 | 29.9 / 43.2 / 56.5 | 36.2 / 49.4 / 62.6 | 42.5 / 55.7 / 69.0 |
| Thermally efficient, 435.640 MHz | 18.4 / 32.7 / 47.4 | 22.3 / 37.4 / 52.7 | 27.8 / 43.3 / 58.7 | 34.0 / 49.5 / 65.0 |

How it compares ([BE §17.1, §17.2][be-17]):

- **Median.** The model's 14 dB sits above the measured house medians (5
  to 10 dB) and far below the large buildings (20 to 70 dB). Taken as "the
  indoor loss" it is about 5 to 9 dB pessimistic for a light house and
  optimistic by anything up to about 55 dB for a large building.
- **Classes.** A comparison at 1.755 GHz in 2024 found the two classes
  inadequate: a 1907 brick building behaved like the "thermally efficient"
  class and one floor of a building finished in 2020 like the
  "traditional" one `[measured]`.
- **Elevation.** The model adds 6.4 dB at 30°, 12.7 dB at 60° and 19.1 dB
  at 90°. A real satellite into timber houses showed no dependence between
  36° and 55° at 860 to 2,569 MHz `[measured, second-hand]`; a tethered
  balloon into four domestic buildings at 1.4, 2.4 and 5.8 GHz a slight
  decrease, except at the lowest of the three frequencies
  `[measured]`; an office room at 5 GHz an increase of 0.375 dB per degree
  `[derived from measured]`. **No measurement of the elevation dependence
  at 145 or 435 MHz was found** ([BE §4.3][be-4]).
- **HF.** The model says nothing below about 80 MHz.

### 6.4 Satellite sources, and HF

**The searches found no measurement of entry loss from a satellite or any
elevated source at 145 or 435 MHz.** The lowest slant-path data are at
500 MHz and 700 to 860 MHz, and because the direction of the frequency
trend is itself disputed the review offers no scaled value
([BE §4.5][be-4]). What was found `[measured, second-hand]`: a real satellite
at 860 to 2,569 MHz into houses in five United States cities at 36° to
55°, 6.3 dB on average, with 23.6 dB in two mobile homes and 17.1 dB in
two houses with foil-backed plasterboard; and a tower standing in for a
satellite at 700 to 1,800 MHz at six sites, 12.7 dB on average with a
spread of 5.5 dB over positions. The handbook's authors conclude that
reliable reception inside buildings needs a margin of 30 dB or more, for
0.7 to 3 GHz.

At HF the evidence is single points ([BE §5.1][be-5]): 7 dB at 7.0 MHz and
17 dB at 30 MHz in one wood-and-brick house `[measured, second-hand,
single points]`; 6.8 dB (spread 2.5 dB) at 7.04 MHz for a loop beside a
glass door against one in the garden `[operator report]`; 15 to 27 dB at
10 to 35 MHz just inside steel and concrete buildings and 34 to 40 dB
13.7 m inside `[measured, second-hand]`. No distribution over houses or
positions at HF was found.

### 6.5 The time course of walking through a doorway

**No source read recorded level against time for a person carrying a
receiver through a doorway at 145 or 435 MHz**, and one search was aimed
directly at it. The review assembled a time course from measurements in
space. Every statement in it is `[review inference]`; none is a measured
time series ([BE §6.1 to §6.3][be-6]).

1. **A step at the wall.** Within about 1 to 5 m of the doorway or window
   the room-average level changes by roughly the entry loss of that wall:
   a few dB for a light house, 10 to 30 dB for masonry, concrete or coated
   glass. At 1.0 to 1.5 m/s that takes about 0.7 to 5 s `[derived]`.
2. **A ramp with depth.** Further in, the level keeps falling at about 0.5
   to 4 dB per metre, 0.5 to 6 dB per second on foot. In a house it ends
   after a few seconds; in a large building it runs for tens of seconds to
   minutes and reaches 40 to 70 dB.
3. **Fine fading on top**, from the moment the person is among the
   reflections of the building (section 7.1).

The spatial evidence behind it:

- A scan across a concrete wall with a window area found 15 to 30 dB of
  loss behind the wall and within 5 dB of the outdoor level across the
  window and an open door, the change taking roughly 1 to 2 m `[measured,
  0.5 to 3 GHz, second-hand, read from plot]`.
- Pairs of measurements at two depths give slopes of 0.92 dB per metre at
  70 MHz and 1.85 at 500 MHz in telephone exchanges, and 0.50 at 90 MHz
  and 2.75 at 500 MHz in a steel-frame office `[derived from measured,
  second-hand]`. Two depths support only a straight line.
- A far-side room loses about 5 to 11 dB more than the median over all
  rooms (Germany) and 5 dB more than a near-side room (United Kingdom)
  `[derived from measured, 220 to 756 MHz]`.
- In the NIST walk through a ten-storey office at 162 MHz the level
  started about 5 dB below the reference outside, fell to 25 to 30 dB
  below it within about 50 samples of the entry marker, and reached the
  noise floor, 55 to 58 dB down, within about 100 samples on the way to a
  basement. In an apartment building, at 162 to 439 MHz, it fell 15 to
  25 dB within about 100 samples of entry
  `[measured, read from plot]`. The report gives the sampling interval
  only as 0.5 to 7 s for the whole campaign, so these ramps took between
  50 and 700 s `[derived bound]`, probably of the order of one minute
  `[review inference]`.

Against a word, a step of 1.2 s is 24 % of a 5 s word, 6 % of a 20 s word
and 1 % of a 123 s word, and a step of 4 s is 80 %, 20 % and 3 %
`[derived]`. For the longer words the step is in
effect instantaneous, and what matters is on which side of it each part
of the message falls. Against a 5 s word it is not short.

**How long the indoor state lasts is not a matter of propagation.** No
source read measures it. The loss persists for as long as the terminal stays
where it is, so it can cover any share of a message and has no period
([BE §6.4][be-6]).

### 6.6 What the evidence supports for "a user walking outdoors from indoors"

- **Supported:** the indoor state is sustained and of arbitrary length. It
  begins or ends within seconds, at a moment unrelated to the message. Its
  depth spans the whole range from inside the margin to total loss, and
  the operator cannot know which in advance ([BE §12][be-12]).
- **Qualified:** in a house of ordinary construction it is usually an
  attenuation inside a 13 dB margin and not an interruption, though 86 to
  98 % of positions exceed a 3 dB margin (86 and 96 % in the two measured
  house sets; 98 % for the Report's planning value; section 6.1). In a
  large building it is an interruption for any margin in use.
- **More than one change at once:** the same walk also changes the fine
  fading, the shielding by the body and possibly the noise. The entry loss
  is only the most persistent of them ([BE §17.11][be-17]).
- **Not supported:** any time series through a doorway; any figure for a
  satellite path at 145 or 435 MHz; any distribution at HF; how often or
  when a user is indoors.

## 7. Walking indoors, the body and indoor noise

**Indoors the signal is not steady even at a fixed median, the body costs
about as much as a house wall, and the noise can rise as the signal
falls.**

### 7.1 Fine fading while walking indoors

Indoors the field is a standing pattern with narrow deep minima. A walker
turns it into fading in time ([BE §7][be-7]).

- **Depth.** A standard says of multipath in the mobile environment, not
  of rooms in particular, that fades of 30 dB or more below the mean
  are common (Recommendation [ITU-R P.1406-2][p1406]) `[standard]`. In a
  United Kingdom house at 88 MHz one room showed nulls 20 to 40 dB below
  the typical level `[measured, read from plot]`. This is the nearest
  record to 145 MHz that was found.
- **Spacing.** The same standard puts the minima at least half a
  wavelength apart `[standard]`. Turkmani and de Toledo, who measured
  inside buildings at 1,800 MHz, state that successive minima come about
  every half wavelength, and that is the spacing used here:
  every 0.69 to 1.03 s at 145.865 MHz and every 0.23 to 0.34 s at
  435.640 MHz at 1.5 to 1.0 m/s, and every 3.6 to 21 s from 28 to 7 MHz
  `[derived]`. One measurement at 0.7 to 1.8 GHz found a spacing between
  crest and trough of 0.35 to 0.45 m regardless of frequency `[measured]`.
  The review says that with that spacing the timing would be several
  times slower. That holds only at the frequencies of the measurement,
  where 0.35 to 0.45 m is two to five half wavelengths. *Derived here*,
  taking the figure as the spacing of minima: at 145.865 MHz it is 0.34
  to 0.44 of the half wavelength (1.028 m), so the minima would come 2.3
  to 2.9 times as often; at 435.640 MHz it is 1.0 to 1.3 half wavelengths
  (0.344 m), about the same timing; from 7 to 28 MHz the minima would come
  12 to 61 times as often (section 11, row N17).
- **How long each fade lasts** is a model, not a measurement. The indoor
  field is taken as Rayleigh (many reflections of similar strength and no
  dominant direct signal) arriving from all directions, which is supported
  by measurement at 900 and 1,800 MHz and is an assumption at 145 MHz and
  at HF `[modelled]` ([BE §7.3][be-7]):

| Frequency, speed | Depth below the root-mean-square level | Time below | Fades per minute | Mean fade | Mean gap |
|---|---|---|---|---|---|
| 145.865 MHz, 1.0 m/s | 10 dB | 9.5 % | 21 | 0.27 s | 2.6 s |
| 145.865 MHz, 1.0 m/s | 20 dB | 1.0 % | 7.2 | 0.082 s | 8.2 s |
| 145.865 MHz, 1.5 m/s | 10 dB | 9.5 % | 31 | 0.18 s | 1.7 s |
| 435.640 MHz, 1.0 m/s | 10 dB | 9.5 % | 63 | 0.091 s | 0.9 s |
| 435.640 MHz, 1.5 m/s | 10 dB | 9.5 % | 94 | 0.061 s | 0.6 s |
| 14 MHz, 1.0 m/s | 10 dB | 9.5 % | 2.0 | 2.8 s | 27 s |

  Only means are given. No measured distribution of fade duration for a
  walker at VHF or UHF was found.
- **When the walker stops, the fading stops.** A person standing in a null
  stays in it.

### 7.2 The body and how the radio is carried

A radio close to the body is strongest on its own side and weakest
through the body. The loss is a standing offset, present outdoors as
well, that changes when the person turns, bends or moves the radio
([BE §8][be-8]).

| Position or movement | Near 150 MHz | Near 450 MHz | Label |
|---|---|---|---|
| Portable radio at head level, median body loss | About 10 dB | About 4.5 dB | `[standard, read from plot]` |
| Same at waist level | About 19 dB | About 13 dB | `[standard, read from plot]` |
| Built-in antenna of a pager on the hip, antenna gain | −25 dB (160 MHz) | −22 dB (460 MHz) | `[standard]` |
| Antenna lowered from shoulder to waist | 10 to 20 dB less gain (160 MHz) | Face against belt: 3 dB over about 5,000 police transmissions | `[measured]`; `[measured, second-hand]` |
| Facing away from the source | Not obtained for a handheld at 145 MHz | 10 dB front to back at face level; up to 20 dB at 500 to 2,400 MHz | `[measured, second-hand]`; `[measured]` |
| Bending over a backpack antenna (250 to 300 MHz) | Gain from −28 dB to +1 dB, against within 2.5 dB when standing | | `[measured, second-hand]` |

The first two rows include the poor efficiency of a short antenna on a
small radio. For the body alone, with a dipole at 900 MHz, a standard
gives 4 to 7 dB at the waist and 1 to 2 dB against the head. No
measurement of body loss at HF was found, and none of fading caused by
the swing of walking at VHF or UHF.

**Time structure.** The offset is constant while the posture holds. A
change of heading changes the level by up to 10 to 20 dB and lasts until
the person turns again; nothing in the sources limits that. Head and arm
movements change the level by several dB at the rhythm of the movement,
roughly one to two cycles a second for walking `[review inference; no
walking cadence was sourced]`.

### 7.3 A standing indoor terminal while people move

In quiet buildings a fixed indoor path is steady to within 0.5 dB
`[measured, 0.7 to 2.5 GHz]`. A person standing in the direct path costs
6 to 10 dB `[measured, 0.7 to 1.8 GHz]`. With movement close to the link,
one study found a fading range of about 15 dB with occasional nulls deeper
than 25 dB `[measured, second-hand, frequency not stated in the passage
read]`. A standard calls such fading bursty and not statistically steady,
and gives 13 to 21 crossings an hour in an office `[derived from
standard]`; its durations are at 37 GHz and above. **Nothing here was
measured below 700 MHz.** At 145 MHz a body covers only a fraction of the
first Fresnel zone, so a person crossing at some distance should cost less
and take longer `[review inference, not measured]` ([BE §9][be-9]).

### 7.4 Noise that changes with the surroundings

The signal-to-noise ratio can fall indoors because the noise rises
([BE §10][be-10]).

- **Lower or higher than outdoors.** Four measured indoor medians put the
  noise 2 and 3 dB below the outdoor level at 210 MHz, 1 dB below at
  425 MHz in a residential area, and 10 dB above at 425 MHz in a city
  `[measured]`. In semi-enclosed sites, mostly industrial and some within
  2 m of a source, it was 20 to more than 40 dB above the standard outdoor
  curves, and about 40 dB lower during a lunch break `[measured, limited
  data]`. One operator found up to 20 to 30 dB more indoors at 88 to
  108 MHz `[operator report]`. Both pictures are true of the same room:
  away from equipment a receiver sees outdoor noise weakened by the
  building; a metre from a power supply it sees the supply.
- **What a rise costs.** Where outside noise dominates the receiver's own,
  a rise comes straight off the signal-to-noise ratio: 10 dB costs 10 dB
  at 14 MHz, 8.5 to 9.9 dB at 145.865 MHz and 4.7 to 9.2 dB at 425 MHz in
  a residential area, for receiver noise figures of 10 to 2 dB `[derived]`.
- **Time structure.** Little is known. Indoor noise follows human activity
  over hours. One outdoor HF example shows a source repeating every 20 ms
  `[measured, example in a methods report]`. Nothing was found on how
  quickly the noise changes for a person walking past indoor sources, and
  no indoor measurement at HF or 145 MHz in a source that could be opened.

## 8. Losses by cause

| Cause | Band, speed and geometry measured | Depth | Duration of one loss | Time between losses | Share of time lost | Evidence label and strength |
|---|---|---|---|---|---|---|
| Buildings and street objects, moving terminal (model in force) | 2.2 GHz; helicopter at 20° to 70°; antenna 1.5 to 2 m above a road; one French city region | 10 to 18 dB below line of sight, spread 2 to 5 dB | Vehicle: 0.5 to 5 s mean, 2.5 to 29 s once in 100. Walking, converted: 8 to 70 s mean, 0.7 to 7 min once in 100. No upper limit | GOOD mean 0.8 to 39 s by vehicle; 21 s to 8.9 min at 1.0 m/s | 0.04 to 0.75 of distance | Lengths `[standard, from measurements]`, one campaign. Times `[derived]`. No source read measured them on foot |
| Same, Markov chains | L band at 21° to 24° from a van; about 2.2 GHz at 40° | Bad state 7.7 to 10.7 dB down; deep state 15 to 17 dB down | Bad run 60 to 161 m: 2.4 to 11.6 s by vehicle, 40 s to 2.7 min on foot | Good run 24 to 704 m | 0.19 to 0.79; deep state 0.06 to 0.19 | `[measured fit, second-hand]`, `[modelled, second-hand]`. Times `[derived]` |
| Fine fading under roadside trees | 1.5 GHz; 51°; vehicle at 5 to 25 m/s; 5 dB threshold | More than 5 dB | Median 9 to 16 ms by vehicle, 0.15 to 0.22 s on foot; once in 100, 0.15 to 0.27 s and 2.5 to 3.7 s | Median 0.18 to 0.22 m; no finite mean | 5.9 % to 36 % of distance | `[standard, from measurements]`. The once-in-100 length and all times `[derived]` |
| Terrain or a building toward a passing satellite, standing terminal | Geometry of circular orbits at 420 to 1,500 km; skylines photographed at four flat Texas sites | 6 dB at the skyline; 8.7 to 33.6 dB behind an edge at 145 and 435 MHz, theory | One block: 2.0 to 2.8 min at each end of an overhead pass for a 10° mask *(derived here)*; a house at 15 m, 3.1 to 19 min | Once or twice per pass | 25 to 38 % of an overhead pass; 42 to 62 % of all time in view (10° mask) | `[derived]`, theory. No measured duration was found at any frequency |
| Ramp at the skyline | Single sharp edge, theory; 145 and 435 MHz | From 20 dB to 1 dB | Ridge 1 to 10 km at 0.05°/s: 33 to 105 s at 145 MHz, 19 to 61 s at 435 MHz | Once at rise, once at set | | `[derived]` from `[standard]`. No measurement found |
| Entering a house | Transmitters on the ground, 88 to 756 MHz; a satellite only at 860 MHz and above | Median 5 to 10 dB, spread 3 to 6 dB | Step in about 0.7 to 5 s, then for as long as the person stays | No period | Any share of a message | `[measured]` at neighbouring frequencies; placement at 145 and 435 MHz and the time course are `[review inference]` |
| Entering a large building | 154 to 162 and 439 to 449 MHz; transmitter carried through twelve structures | Walk medians 17.5 to 73.1 dB and 17.9 to 58.9 dB; largest are lower bounds | Step, then a ramp of 0.5 to 4 dB per metre for tens of seconds to minutes, then for as long as the person stays | No period | Any share of a message | Depth `[measured]` at the frequencies, from the ground; not entry loss in the strict sense. The time course is `[review inference]` from spatial data, not a measured time series |
| Fine fading while walking indoors | One house at 88 MHz; Rayleigh statistics measured at 900 and 1,800 MHz | Spread 5.5 dB in a room; nulls 20 to 40 dB | Mean at 10 dB depth: 0.18 to 0.27 s at 145 MHz, 0.06 to 0.09 s at 435 MHz | A minimum every 0.7 to 1.0 s at 145 MHz, 0.23 to 0.34 s at 435 MHz | 9.5 % below 10 dB, 1.0 % below 20 dB | Depth `[measured, read from plot]`. Timing `[derived]`, `[modelled]`. No measured durations were found |
| Carrying position and heading | Near 150 and 450 MHz (a standard's curve); 160 MHz patterns; 450 MHz police data | Head level about 10 and 4.5 dB; waist about 19 and 13 dB; heading 10 to 20 dB | Constant while the posture holds | Changes when the person turns or moves | Up to the whole message | `[standard, read from plot]`, `[measured]`, `[measured, second-hand]` |
| People moving near a standing indoor terminal | 0.7 to 2.5 GHz only | Below 0.5 dB when quiet; 6 to 10 dB with a person in the path; about 15 dB range during movement | No measured duration found below 37 GHz | 13 to 21 crossings an hour in an office | Not given | `[measured]`, `[measured, second-hand]`. Nothing found below 700 MHz |
| Noise indoors | 210 and 425 MHz in Europe; semi-enclosed, mostly industrial sites | 1 to 3 dB below outdoors in three cases, 10 dB above in one; 20 to more than 40 dB above in semi-enclosed sites | Follows activity over hours | Not given | Not given | `[measured]`, `[measured, limited data]`. Nothing found indoors at HF or 145 MHz in a source that could be opened |

Regularity, and whether the process is steady during a transmission:

| Cause | Regular? | Steady during a transmission? |
|---|---|---|
| Blocked events, moving terminal | No. Lengths are lognormal; there is no period | Only within one class of surroundings at one elevation. A message of minutes sees a few events |
| Terrain or building, standing terminal | Fixed by the place and the pass, not random | No. It changes once, as the satellite clears or meets the obstacle |
| Building entry | A single shift at a moment unrelated to the message | Steady until the person moves |
| Fine fading indoors | Roughly regular, about half a wavelength apart, while walking | Stops when the walker stops |
| Body and heading | Follows the person's movements | Steady while the posture holds |
| People near a standing indoor terminal | Bursty | Not statistically steady |
| Indoor noise | Follows human activity; often impulsive | Not known |

## 9. Moderate, severe and worst cases side by side

The convention is that of section 1. Every figure keeps the label and the
conditions given where it first appears.

**(a) A person walking outdoors with a handheld terminal.** Blockage rows:
2.2 GHz, measured from a road and converted at 1.0 m/s `[derived]`; not
measured on foot and not at 145 or 435 MHz.

| | Moderate | Severe | Worst |
|---|---|---|---|
| Setting | Suburban street at 30° to 45°, residential street at 20° | City street, satellite at 20° to 45° | The one-in-a-hundred event in a city street |
| One blocked event | 12 to 18 s mean | 41 to 70 s mean; 88 s to 2.5 min once in ten | 5.0 to 6.7 min; no upper limit |
| Clear time between | 74 s to 8.9 min mean | 21 s to 2.2 min mean | 21 s mean at 20° |
| Share of time blocked | 0.04 to 0.22 | 0.28 to 0.75 | 0.75 at 20° |
| Depth when blocked | 10 to 12 dB, spread 2.3 to 3.5 dB | 15.5 to 18.2 dB, spread 3.3 to 4.0 dB | Model mean 20 dB, spread 7.3 dB (1.5 GHz) |
| Carrying position, near 150 / 450 MHz | Head level: about 10 / 4.5 dB | Waist: about 19 / 13 dB; turned away: 10 to 20 dB | Pager on the hip: −25 / −22 dB gain; bent over a backpack antenna for 250 to 300 MHz: gain down to −28 dB (second-hand) |

**(b) A person who goes indoors or comes out during a message.** Classes of
[BE §11.1][be-111].

| | Moderate | Severe | Worst |
|---|---|---|---|
| Building | House or small building of ordinary construction, room facing the source or near a window | Ground floor or far-side room of a large masonry or concrete building, or a house with foil or coated glass | Deep interior, basement or garage of a large concrete and steel building, or a metal structure |
| Near 145 MHz | Median 5 to 10 dB, spread 3 to 6 dB; measured at 88, 180, 217 and 220 to 223 MHz | Median 22 dB, 38 dB at the 90 % point (150 MHz); 26 to 28 dB through an apartment building (162 MHz) | Walk medians 58 to 73 dB (154 to 162 MHz); lower bounds |
| Near 435 MHz | Median 5 to 9 dB, spread about 5 dB; measured at 460 to 756 MHz | Walk medians 27 to 47 dB (439 to 449 MHz); mean 30 dB (460 MHz) | Walk medians 53 to 59 dB (448 MHz); lower bounds |
| Standard model, horizontal path | 14.1 and 13.9 dB median (traditional) | 37.5 and 32.7 dB median (thermally efficient) | |
| How fast | Step in about 0.7 to 5 s; 5 to 11 dB more toward the far side over a few seconds | Ramp of the order of 1 dB per second | Reached about a minute after entry in the plotted walks |
| With the carrying position added `[derived]` (BE script §10) | 15 to 20 dB at 145 MHz; 9.5 to 13.5 dB at 435 MHz | 41 to 57 dB; 40 to 60 dB | 77 to 103 dB; 73 to 81 dB |
| Fine fading on top, walking | Spread 5.5 dB in a room | Nulls of 20 to 30 dB | Nulls of 40 dB |
| Noise against outdoors | 1 to 3 dB lower | 10 dB higher | 20 to more than 40 dB higher |
| How long | For as long as the person stays: any share of the message, no period | | |

Adding medians in decibels assumes the effects are independent. The
carrying term is present outdoors too; only the entry term, and any change
of position or heading, changes at the door.

**(c) A standing terminal with terrain or a building toward a passing
satellite.** All `[derived]` from geometry and diffraction theory;
skylines `[measured, optical]` at flat sites only. Ranges are for
altitudes of 1,500 to 420 km.

| | Moderate | Severe | Worst |
|---|---|---|---|
| Skyline | 5° (the mean at flat rural and suburban Texas sites is 5.3° and 7.4°) | 10° to 15° (the 90th percentile there is 10.9° and 16.6°) | 20° to 30° (two city centres average 25.8° and 27.7°), or a building close by |
| Part of an overhead pass hidden | 13 to 22 % | 25 to 38 % at 10°; 34 to 51 % at 15° | 43 to 60 % at 20°; 57 to 72 % at 30° |
| Part of all time in view hidden | 24 to 39 % | 42 to 62 %; 56 to 75 % | 67 to 84 %; 81 to 92 % |
| Passes that never clear it | 12 to 21 % | 22 to 38 %; 32 to 50 % | 40 to 59 %; 55 to 72 % |
| One obstacle at 0.3 to 0.05°/s | Hill 2 km wide at 5 km: 75 s to 7.5 min | House 16 m wide at 15 m: 3.1 to 19 min | Building 60 m wide at 30 m: 5 to 30 min, the rest of the pass |
| Ramp from 20 dB to 1 dB | Ridge at 10 km, 0.05°/s: 33 s (145 MHz), 19 s (435 MHz) | Ridge at 1 km, 0.05°/s: 105 s, 61 s | Low pass at 0.02°/s, ridge at 1 km: 4.4 min, 2.5 min |
| Depth behind a ridge 1 km away | Path 10 m below the edge: 8.7 dB (145 MHz), 10.5 dB (435 MHz) | 50 m below: 17.1, 21.6 dB | 200 m below: 28.8, 33.6 dB |

No skyline statistics were found for the hilly or mountainous country the
request names, so which column applies at a given site is not known.

## 10. What this means for interruption tolerance

This section is inference throughout. It sets the durations found against
the scales of the layout given in the [synthesis brief][synth]. It
proposes no design.

### 10.1 Durations against the scales of the layout

"Width" is the number of words striped together: two to seven by profile
today, and one, which is no striping, for a word longer than half the
history budget ([RC §2.3][rc-23]).

| Scale | Size | A loss of this length |
|---|---|---|
| Tone | 16 ms to 1.28 s; thousands of seconds below 9 kHz | Shorter: attenuates every tone alike |
| Stripe (width × tone) | 0.1 s to 9 s at width seven | Between tone and stripe: falls on single tones of whichever words hold those slots ([CALC §4][calc-4]) |
| Word | 5 s, 20 s, 123 s, 1,024 s, hours | |
| Group span (width × word) | Up to 143 s, 287 s, 573 s or 1,024 s by profile | Between stripe and group: costs every word of the group the same share |
| Message | One group up to seven words; then several groups | Longer than a group: removes whole words, which nothing rebuilds |

The 143 s, 287 s, 573 s and 1,024 s of the table are the largest spans the
profiles allow. They are caps set by the receiver's history budget
([synthesis brief][synth], correction 2), not the spans in use. The span
of a group is its width times its word, which can be much less: seven
words of 5 s span 35 s and seven words of 20 s span 140 s. The seven words
of 20.48 s sent on 24 December 2026 would under the present rule be one
group that fills its 143.36 s cap `[derived]`; that message was sent with
its words in sequence, not striped `[measured]` ([RC §2.6][rc-26]). The
comparisons below use the range 35 s to 1,024 s and say which end they
mean.

The brief has since corrected three other entries of the table
([synthesis brief][synth], corrections to its table of scales).
"Attenuates every tone alike" is true only of a repeated loss much shorter
than one coherent look; a loss inside one look costs twice its decibels
(section 10.4, condition 1). "Costs every word of the group the same
share" holds for a loss long against a stripe; for words of few long tones
under repeated fades shorter than a word, striped words need 0.2 to 1.8 dB
more margin than unstriped words in the cases calculated
([CALC §2][calc-2], Table E, `[derived]`). "Which nothing rebuilds"
describes the present structure, which has no code across words.

- **Short against a word (tone to stripe).** Fine fading on foot: a mean of
  0.06 to 0.27 s at 10 dB depth indoors `[modelled]`, and 0.15 to 0.22 s at
  the median under street trees (1.5 GHz, converted). At 145 MHz and 1.0 m/s
  a mean indoor fade spans 17 tones of 16 ms and 0.21 of a 1.28 s tone
  `[derived]`. Inside the 1.28 s tone that is about eight of the tone's 40
  coherent looks (*derived here*: 0.27 s / 0.032 s), so by condition 1 of
  section 10.4 the fade counts as about its share of the tone's energy and
  not at double (this note's reading). Also, against words of 123 s and
  longer, the step at a doorway (0.7 to 5 s; a step of 1.2 s is 1 % of a 123
  s word and one of 4 s is 3 %) and blocked events at vehicle speed (0.5 to
  5 s mean, 2.5 to 29 s once in a hundred at 2.2 GHz). Both are short
  against the largest group spans the profiles allow. Against words of 5 s
  and 20 s they are comparable with a word and belong in the next item: a
  step of 1.2 s is 24 % of a 5 s word and 6 % of a 20 s word, and one of 4 s
  is 80 % and 20 % `[derived]` ([BE §6.3][be-6]); the blockage review puts a
  blocked event at vehicle speed at a fraction of such a word up to a whole
  word ([BS §11.1][bs-11]). The once-in-a-hundred vehicle event of 29 s is
  not short against a group of seven 5 s words (35 s).
- **Comparable with a word or a group of seven words.** Blocked events on
  foot (8 to 70 s mean, converted from road measurements at 2.2 GHz): whole
  short words, often several. They are below the largest group spans the
  profiles allow, but not below every span in use. *Derived here* from the
  table of section 2.1 at 1.0 m/s: the mean city event (41 to 70 s) outlasts
  a group of seven 5 s words (35 s); outside the city sets the mean event is
  12 to 30 s, and 35 s is 1.2 to 2.9 times that; a group of seven 20 s words
  (140 s) is 2.0 to 3.4 times the mean city event. The skyline ramp (19 to
  105 s, theory). The ramp into a large building (of the order of a minute).
  The part of an overhead pass below a 10° mask at one end (2.0 to 2.8
  minutes, *derived here*).
- **Comparable with a whole message.** The one-in-a-hundred blocked event on
  foot in a city (299 to 403 s at 1.0 m/s, converted as above, longer than
  the 143 s and 287 s caps and than any group of 5 s or 20 s words); a
  house, hill or building in the path of a standing terminal (75 s to 30
  minutes, geometry); a change of heading or carrying position; the indoor
  state.
- **Outlasting any message.** A standing terminal blocked from a fixed
  source, and an indoor stay that begins before the message and ends
  after it.

### 10.2 What the evidence favours and rules out

Favoured ([BS §11.2][bs-11], [BE §12][be-12]): loss from these causes
comes as a few long unbroken intervals with a heavy tail, not as many
scattered short ones; at the start or end of a pass it is one block; depth
at L and S band is two-valued; a blocked share above one half is ordinary
in a city street; the indoor part of a message is a shift of level of
arbitrary length; body effects are comparable in size with entry loss.

Ruled out ([BS §11.3][bs-11], [BE §12][be-12] item 8): treating tone
losses within a word as independent for a pedestrian, handheld or standing
terminal; treating outage durations as exponential, or assuming a known
longest outage; using a distance-based state model at some assumed speed
for a standing terminal under a low-orbit satellite; using the
Recommendation's state model below 20°; quoting any depth or duration here
as measured at 145 or 435 MHz; treating the change between indoors and
outdoors as a brief fade that a short span would bridge; treating entry
loss at VHF as negligible; using one number for "indoors"; and assuming
that a quiet frequency means a quiet receiver indoors.

### 10.3 The ETSI judgement on pedestrians

The implementation guidelines for DVB-SH, a satellite broadcast standard
for handheld receivers, were written for a time interleaver of 100 ms to
30 s, with about 10 s used in the mobile simulations. They say that for
pedestrians, below 3 km/h, continuity of service is generally obtained by
raising the link margin "rather than by increasing the time interleaving
depth"; that the user may have to keep a line of sight; and that a nearly
static handheld is judged by first-order statistics, meaning the share of
places at which the level supports the link: at a given place the channel
either supports it or does not. They add that
interleaving acts as a time average of the signal-to-noise ratio over its
length, that with a margin below 4 dB a long span may worsen reception,
and that above 7 dB it can strongly improve it `[standard; engineering
judgements of its authors, not measurements]` ([BS §5.3][bs-53]).

The guidelines give their reason and one result. The reason for the
warning below 4 dB is that a long span (their example is 10 s) spreads
short errors over a long time. Pedestrian reception is characterised by
slow, deep fades caused by slow movement of the antenna and of nearby
blocking objects (their clause 11.2.1). With about 10 s of interleaving
on their intermediate-tree-shadow channel, the class of receiver with the
long interleaver met the quality target in 86 to 100 % of cases and the
class without it could not reach 90 % `[simulated]`
([BS §5.3][bs-53]).

Set against the user's aim, that interleaving should do the remainder up
to the margin ([BS §15][bs-15] item 14):

- **Consistent where the span is 30 s or less.** A mean blocked event on
  foot lasts 8 to 70 s (converted from road measurements at 2.2 GHz). A
  span of 30 s is no longer than one such event and cannot average across
  it. For such a span the guideline and the durations of section 2 say the
  same thing.
- **Consistent with the aim only when the span is long against the
  blocked events:** longer than tens of seconds to minutes on foot, and
  for a standing terminal longer than the part of the pass the obstacle
  hides. The largest group spans the profiles allow today, 143 s to
  1,024 s, are of that order: 143 s is two to three and a half times the
  mean city event at 1.0 m/s and about equal to the one-in-ten event at
  20° (147 s); the one-in-a-hundred event (299 to 403 s) is longer than
  the two shorter caps. The spans in use can be shorter (section 10.1). A
  group of seven 5 s words spans 35 s, which is shorter than the mean
  city event (41 to 70 s at 1.0 m/s) and falls with the first item of
  this list. A group of seven 20 s words spans 140 s, about the same as
  the 143 s cap. The fits have no upper limit, so no span is long against
  every event.
- **Not consistent at any span** for a terminal that does not move under
  a source that does not move.
- **The margin condition is a separate matter.** The warning below 4 dB
  was written for a continuous broadcast, which this note reads as judged
  moment by moment and not message by message. The planner's
  own default margin is 3 dB and the satellite panel's is 13 dB
  ([synthesis brief][synth], correction 5). CALC counts whole messages.
  Its table of delivery through random obstruction has one cell for each
  combination of margin, share of time obstructed and rate of change. In
  every cell even spreading, a model in which each word's energy is
  spread uniformly over the whole message, is never worse than a narrower
  layout, one that spreads a word over fewer words or none
  ([CALC §3][calc-3]). That equality holds by construction: the program
  spreads a word perfectly evenly in continuous time, and it does not
  show that a layout of whole tones reaches it. With whole tones CALC
  finds the opposite for one case: for words of 96 tones of 1.28 s under
  every periodic gate it calculated, striping needs more margin than no
  striping, 0.2 to 1.8 dB more for groups of seven and 0.2 to 1.1 dB
  more for striping over the whole message, and between the two striped
  layouts it goes either way. With 1,280 tones of 16 ms the three are
  within 0.2 dB of one another, and striping still wins against a loss as
  long as a word ([CALC §2][calc-2], Table E, `[derived]`). So on a count
  of whole tones a wider layout is not always the better one (this note's
  reading). Whether the ETSI warning carries over to a receiver that sums
  energy over a word is not established by either source.

### 10.4 Reading CALC against this evidence

**The energy arithmetic agrees.** BE restates the user's example as
energy: a loss far deeper than the margin over half a word costs 3.0 dB,
three quarters 6.0 dB, 90 % 10 dB and 95 % 13 dB `[derived]`
([BE §12][be-12] item 3). The review says that this "is only a statement
about energy". [CALC §1][calc-1] proves the same rule for a
receiver that sums tone energies: a margin of M dB covers every pattern
of loss that leaves at least 10^(−M/10) of a word's energy. It holds on
six stated conditions ([CALC §1.2][calc-12]):

1. The loss is constant over each interval the receiver integrates
   coherently before it takes an energy. That interval is one coherent
   look, not one tone. A look is 16 ms, or 32 ms on the waveforms whose
   tone frequencies are 31.25 Hz apart ([RC §2.3][rc-23]). A 1.28 s tone
   of the waveform flown on 26 December 2026 is 40 looks of 32 ms
   ([RC §2.6][rc-26]), so a fade inside such a tone costs its share of
   the tone's energy. A loss costs twice its decibels (6.02 dB for half an
   interval, not 3.01 dB) only on a look that it covers in part, or on a
   longer coherent window on paths where the receiver uses one; the
   [research brief][brief-modem] says it has coherent branches where the
   path allows.
2. A lost interval holds the ordinary noise and nothing else.
3. The receiver adds raw energies with equal weight, with no
   normalising, clipping or saturation.
4. Timing, frequency and drift are known.
5. The noise level is the same in every tone and is known.
6. The surviving tones still tell the words apart. CALC added this
   condition later in the pass.

A rise of noise indoors (section 7.4) breaks the second and the fifth, so
the rule does not cover it.

The sixth condition limits the rule at large losses
([CALC §5][calc-5]). A word is sent as 32 labels, each a few keyed
equations of the ten message bits, and a rival word agrees with the true
word on some of them. "Separation loss" is the share of the surviving
signal energy that lies in labels where the true word and its nearest
rival differ, in decibels below all of it. A draw is "ambiguous" when
some rival agrees with the true word on every surviving tone, so that no
signal power separates them. At a 13 dB loss a word of 96 tones keeps
five tones: the separation loss is 2.2 dB at the median (0.74 dB with
nothing lost) and 4.0 dB in one case in ten, and 4.3 × 10⁻⁴ of draws are
ambiguous. A 32-tone word that loses 95 % of its tones is ambiguous in
69 % of draws. These figures are for 32 tone positions; for 64 the same
two rows give 4.5 × 10⁻⁵ and 21 %. All are `[derived]`. They are geometry
for random draws of the label equations and of the surviving tones, with
the survivors at full strength. They are not failure rates.

**CALC section 3 uses exponential durations; the measured ones are
heavy-tailed.** CALC says so itself ([CALC][calc-not]). What the
difference means:

1. **Where a walker and a vehicle sit in CALC's table.** Its rows are
   indexed by cycles per message, a cycle being one clear and one
   obstructed interval. *Derived here* from the model in force: the mean
   cycle is the mean GOOD length plus the mean BAD length plus two
   transitions, 21.1 + 69.9 + 2 × 4.1 = 99 m for Urban 20°, 88 m for
   Urban 30° and 101 m for Suburban 30° (BS script §2). A message of
   duration `T` at speed `v` sees `T·v` divided by that length. Four words
   of 123 s (492 s) see 4.9 to 5.6 cycles at 1.0 m/s and 68 to 78 at
   50 km/h; seven words of 20 s (140 s) see 1.4 to 1.6 and 19 to 22; seven
   words of 5 s (35 s) see 0.35 to 0.40 and 4.8 to 5.5. A walker is in
   CALC's slow rows, those with few cycles per message (0.3 and 3 in its
   examples), where layout matters most and where, at the slowest,
   "nothing helps but margin and time". A vehicle is in its fast rows,
   those with ten cycles or more.
   This is at 2.2 GHz and by conversion.
2. **At the same mean, the measured law puts more of the obstruction into
   a few long events** (section 3). That widens the spread of the share
   that one message loses. CALC now states what follows, in both
   directions: a long-tailed law of the same mean lowers the probability
   of delivery where the average loss is inside the margin, and raises it
   where the average loss is beyond the margin. Neither effect is
   computed ([CALC][calc-not]). On that statement, and other things
   equal, CALC's probabilities are too high for a path with the measured
   law in the first kind of cell and too low in the second, by amounts no
   calculation in this pass gives.
3. **The cycle count is itself poorly defined** when clear intervals
   follow a power law with no finite mean and the statistics need hours
   to settle. One message sees a few events, and which events fall on it
   decides the outcome.
4. **CALC's qualitative results do not depend on the exponential law**
   (this note's inference; CALC does not say so). That even spreading
   equals the limit follows from the energy rule, which on its six
   conditions holds for any pattern of loss, and from the way the program
   spreads a word evenly in continuous time; a layout of whole tones
   falls short of it by the amounts of [CALC §2][calc-2]. A heavier tail
   makes the regime in which only margin and time help more common. It is
   not expected to change the ranking of the layouts in CALC's table, and
   that was not computed.
5. **CALC's obstruction either removes the signal or costs 10 dB.** The
   measured BAD level at 2.2 GHz is 10 to 18 dB with a spread of 2 to
   5 dB, drawn afresh for each event, so some events lie inside a 13 dB
   margin and some beyond it. At 145 and 435 MHz no measurement of the
   depth was found.
6. **A standing terminal is not a random process.** Its loss is one block
   fixed by the skyline. The calculation that applies is the single
   contiguous loss of [CALC §2][calc-2], not section 3. In the terms of
   the energy rule, *derived here*: a 10° mask that hides 25 to 38 % of an
   overhead pass removes 10·log10(1/(1 − 0.25)) = 1.2 dB to
   10·log10(1/(1 − 0.38)) = 2.1 dB from a message spread evenly over the
   whole pass, and everything from a message sent while the satellite is
   below the mask.

## 11. Contradictions and doubts

None of the reviews' items is dropped.

**From the blockage review ([BS §15][bs-15]).**

| No. | Contradiction or doubt |
|---|---|
| 1 | P.681-11 gives a Suburban 70° table at 2.2 GHz identical in every entry to Urban 70°. One is probably a copying error in the Recommendation. Neither row is used here |
| 2 | P.681-11 mislabels rows in its Village 30° table: the row of mean direct levels is labelled as multipath coefficients. The review assigned values by position |
| 3 | Two ITU editions give blocked durations ten times apart: median 1.5 to 3.3 m (2003, thresholds on the local mean, 1.5 GHz) against 7 to 44 m (2019, clustered level with minimum lengths, 2.2 GHz). The main cause is the definition of a state. Any duration must carry its definition |
| 4 | The handbook contradicts itself on clear intervals: 0.22 and 0.18 m at the "90 %" level in one section and at 50 % in another. The fitted formula gives 50 %, which is used |
| 5 | The handbook's Figure 3-22 is captioned L band where the text describes 870 MHz. Not used |
| 6 | The shadowed share from one set of recordings depends on the model: 0.60, 0.59, 0.25 (urban, suburban, highway) by one fit and 0.79, 0.57, 0.19 by another. The handbook also reports that it changed with the antenna |
| 7 | A later paper calls the minimum state length of the three-state chain its "average length". The mean run is four to fifteen times longer |
| 8 | The three-state chain's "state probabilities" are per step. Steps differ in length by state, so the share of distance differs (0.57, 0.36, 0.06 against 0.5, 0.375, 0.125 in the Open set). Which the original intends was not checked |
| 9 | Citation slips: the ETSI guidelines cite Lutz and others 1991 as volume 43 where the registry gives 40; the handbook dates Karasawa and others 1994 in its text and 1995 in its list |
| 10 | A MathWorks documentation example pairs mean state durations of 21 and 24.5 s with a Doppler shift implying 2 km/h, which gives lengths of about 12 and 14 m, shorter than any bad length of the same model. Not used as evidence of the channel |
| 11 | The scanned report on standing navigation receivers is partly unreadable: two sampling intervals, and tree medians that do not agree. Only the figures repeated consistently are used |
| 12 | The handbook's fitted skyline parameters (its Table 10-2) could not be reconciled with its tabulated statistics (Table 10-1). Only the tabulated statistics are used |
| 13 | "Gap likelihood" in Report P.2145-2 is undefined in the text read. The row-of-houses figures rest on one reading of it |
| 14 | The ETSI guidelines judge that at pedestrian speed continuity comes from margin and user cooperation and not from deeper interleaving, treat a nearly static terminal by first-order statistics, and say that long interleaving can worsen reception below 4 dB of margin. The research brief asks that interleaving do the remainder up to the margin. The two are consistent only if the span is long against the blocked durations; the ETSI statement was made for a span of at most 30 s and a broadcast service (section 10.3) |
| 15 | The research brief relates a 3 dB margin to losing half the message. The sources put building blockage at L and S band at 13 to 20 dB with a wide spread, mostly beyond a 13 dB margin, and report a range of 5 to 13 dB in which added margin buys little in a city. Tree shadowing, about 10 dB, lies inside 13 dB. Whether a blocked interval at 145 or 435 MHz is a complete or a partial loss is settled by no source read |
| 16 | Validity against use. The state model is stated for 20° and above; a low-orbit satellite spends 67 to 84 % of its time in view below 20°. The sharp-edge formula assumes small angles; nearby obstacles at 145 and 435 MHz break it |
| 17 | The corroboration is not independent. The 2003 urban state probabilities, the Tokyo beacon measurement and the photograph table agree, but all rest on Japanese urban data of the early 1990s. The 2019 urban sets and the Munich street statistics are European. Nothing represents North American or Asian high-rise cores, forests in leaf at VHF, or mountain valleys |

**From the building review ([BE §17][be-17]).**

| No. | Contradiction or doubt |
|---|---|
| 1 | The standard model against the measurements: 14 dB median against 5 to 10 dB in houses, 9 to 11 dB in the Report's planning table and 20 to 70 dB in large buildings. Its two classes were found inadequate in 2024 |
| 2 | Elevation: 0.212 dB per degree in the model; none in timber houses; a slight decrease in domestic buildings, except at the lowest frequency measured (1.4 GHz); about 0.4 dB per degree in an office at 5 GHz; an increase in a calculation. An existing repository table of indoor loss uses the model's term, so its high-elevation values are larger than house measurements support and may be smaller than a concrete building would give. That table is correctly labelled as theoretical |
| 3 | The direction of the frequency trend: falling to 60 to 200 MHz and flat above in one review; falling from 441 to 1,800 MHz in one group's work; rising from 750 to 1,750 MHz and from 860 to 2,569 MHz in two others; a minimum near 700 MHz in one house; no consistent order in the NIST medians. No scaling law to 145 MHz, 435 MHz or HF can be defended, so nothing is scaled |
| 4 | A probable misprint: the NTIA memorandum tabulates the spread of the 1959 data at 150 MHz as 22 dB, which is the median; its own plot gives about 11.7 dB, which is used. The original was not opened |
| 5 | The NIST values are not entry loss: they are relative to a line-of-sight reference at another distance, include basements and garages, and several are limited by the noise floor |
| 6 | Body-loss figures that seem to disagree: about 15 dB at the waist at 900 MHz in one standard and 4 to 7 dB in another; 3 dB between face and belt in police data against about 8.5 dB between head and waist in the standard's plot; −19 to −25 dB for pagers. The quantities differ (antenna efficiency included or not; a median over directions or an average over real use). The source of the standard's plot was not opened, so its reference level is not confirmed |
| 7 | Indoor noise is lower than outdoors in three measured cases and 10 dB higher in one, and 20 to 40 dB higher in two other sources. The difference is the distance to indoor sources. The outdoor reference is itself uncertain by several dB |
| 8 | Is an indoor channel steady? Below 0.5 dB of change in one group's work at 0.7 to 2.5 GHz; about 15 dB with nulls beyond 25 dB in another during local movement, at a frequency not stated in the passage read. For 145 and 435 MHz the question is open |
| 9 | "Sharp" or "smooth" transition: the satellite-navigation literature calls it gradual and detects it over several seconds (3 to 4 s in 80 % of cases by one method, 4 to 18 s by others, at 1.575 GHz); a wall scan shows 10 to 30 dB within a metre or two. They are compatible: many satellites sampled once a second against one source and one wall |
| 10 | The spacing of indoor minima: about half a wavelength in two sources; 0.35 to 0.45 m regardless of frequency in a third, probably because of its directional antenna, which was not confirmed. The timing here uses half a wavelength. The review says it would be several times slower otherwise; that holds at the 0.7 to 1.8 GHz of the measurement and not at 145 MHz, where the minima would come more often (row N17) |
| 11 | Against the research brief: the evidence agrees that the indoor state is sustained and of arbitrary length, and adds that in an ordinary house it is often an attenuation inside a 13 dB margin and not an interruption, and that the walk changes several things at once |
| 12 | The review's own readings: values read from plots are good to 1 to 2 dB and sample counts from the NIST plots to perhaps 20 %; the "one to two metres" at a wall was read from a scan reproduced in the handbook; the 10 m house depth is an assumption; the Rayleigh statistics assume reflections from all directions, which a room at 145 MHz may not provide |

**Found in writing this note.**

| No. | Between | Contradiction or doubt |
|---|---|---|
| N1 | BS and BE | BS §9.3 scales the length of a fine fade with wavelength (0.8 m at 435 MHz, 2.3 m at 145 MHz, `[review inference]`). BE §7.1 reports a measured indoor pattern whose spacing did not change with frequency from 0.7 to 1.8 GHz. Neither was measured at 145 MHz |
| N2 | BS and BE | The head costs about 6 dB at 1.5 GHz (BS §4.8), 1 to 2 dB at 900 MHz for a dipole against the head, and 8.5 to 10 dB at 800 to 900 MHz as the median for a portable radio at head level (BE §8.1). The quantities differ |
| N3 | BS and BE | Elevation works in opposite directions: outdoors a higher satellite is blocked less; indoors the standard model adds loss with elevation, which house measurements do not confirm |
| N4 | Reviews and the synthesis brief | Both reviews measure against 13 dB as the common margin. By correction 5 that is the satellite panel's default and the planner's own is 3 dB. Against 3 dB, 86 to 98 % of house positions are beyond the margin (BE script §2; 86 and 96 % in the two measured sets and 98 % for the Report's planning value, row N18), and the margin lies below the terrace of section 5.2 |
| N5 | BS and CALC | CALC §3 draws exponential durations from a random process, with an obstruction that removes the signal or costs 10 dB. The fitted laws are lognormal and power-law, the BAD level at 2.2 GHz is 10 to 18 dB drawn afresh per event, and a standing terminal's loss is one block fixed by the skyline. CALC states the first limit itself, and the direction of its effect: a long-tailed law of the same mean lowers the probability of delivery where the average loss is inside the margin and raises it where the average loss is beyond it, and neither effect is computed (section 10.4) |
| N6 | BE and CALC | The energy arithmetic agrees, and BE calls it "only a statement about energy". CALC puts six conditions on it. Its conditions on noise fail when noise rises indoors. Its sixth, added later, is that the surviving tones still tell the words apart: at the 13 dB loss of BE's example (95 % of a word) a word of 96 tones keeps five tones, with a separation loss of 2.2 dB at the median and 4.0 dB in one case in ten, and a 32-tone word is ambiguous in 69 % of draws `[derived]`, geometry and not failure rates (CALC §5; section 10.4). BE's arithmetic does not carry this limit |
| N7 | Inside BS | §7.4 applies elevation rates to the sideways width of an obstacle. Its 0.02° per second is the elevation rate of a low pass at a mask, where the path moves mainly sideways and faster. *Derived here*, with an Earth radius of 6,371 km: at 1,500 km the orbital rate of 0.0518° per second is 7.12 km/s; the range at 12° elevation is 3,483 km; at the peak of the pass the motion is across the line of sight, so the rate is 7.12 / 3,483 radians per second, or 0.12° per second. Also, "ten to a hundred times more slowly than a pedestrian" holds for 0.05 to 0.3° per second and not for the 0.9° per second column |
| N8 | Inside BS | §10.2 compares chances per event (Markov) with shares of distance (lognormal), as it says. On a like basis the two-state city fit, with its mean of 88 m, puts (1 + 300/88)·exp(−300/88) = 0.15 of bad distance beyond 300 m *(derived here)*, the same as the lognormal city sets. The contrast holds at equal means and against the three-state chain (section 3) |
| N9 | Inside BS | The 2019 BAD median is "5 to 44 m" in §4.5 and "7 to 44 m" in §15 item 3; the tables give 5.1 to 44.3 m. "In view for 6 to 23 minutes" joins two definitions: 6.4 minutes above 10° at 420 km and 23.1 minutes horizon to horizon at 1,500 km |
| N10 | Inside BE | The loss 1.8 m inside at 10 MHz is 27 dB in §5.1 and 25 dB in §6.2. The 70 MHz row of §6.2 does not appear in the review's measurement tables |
| N11 | Inside BE | The 5 to 11 dB of a far-side room is "more than the median over all rooms" in §3.3 and "more than the front of the house" in §6.2 and §6.3. The arithmetic matches the first |
| N12 | Inside BE | The spread along a NIST walk is given as 5.6 to 21 dB, but two laboratory-building walks are tabulated at 33.7 and 28.2 dB |
| N13 | Inside BE | §12 item 5 says a walker at 145 MHz meets a null of 20 dB or more about once a second. Once a second is the spacing of minima; the review's own model gives 7 to 11 fades a minute below 20 dB |
| N14 | Inside BE | Minor. The model's span of 17 to 18 dB between its 10 % and 90 % points holds on a horizontal path only (19 to 23 dB at 30° to 90°, BE script §1). "27 to 47 dB" for the severe case near 435 MHz leaves out lower walk medians in the same kinds of building (17.9 and 22.7 dB) |
| N15 | BS and BE | Only apparent. Standing outdoors behind a city building costs 13 to 20 dB at 1.5 to 2.2 GHz, more than the 5 to 10 dB of being inside an ordinary house at 88 to 756 MHz. The buildings, bands and sources differ, so the two cannot be compared; together they show that "blocked" at 145 or 435 MHz has no measured depth in the sources read |
| N16 | BS (ETSI) and CALC | The ETSI guidelines say a long span may worsen reception when the margin is below 4 dB. CALC §3 finds even spreading equal to the limit in every cell, including 3 dB of margin. The first judges a continuous broadcast and the second counts whole messages, so they answer different questions; neither source settles whether the warning applies to a receiver that sums energy over a word (section 10.3). CALC's equality holds by construction, for a word spread perfectly evenly in continuous time. With whole tones CALC §2 (Table E) finds that words of 96 tones of 1.28 s need 0.2 to 1.8 dB more margin striped in groups of seven than unstriped, under every periodic gate it calculated. CALC therefore holds one case in which a wider layout needs more margin. Its cause there is whole tones meeting the edges of a gate, which is not the cause the guidelines name (short errors spread over a long time), so the two are not the same finding |
| N17 | Inside BE | BE §7.1 and its script call the 0.35 to 0.45 m of Vogel and Torrence a spacing between crest and trough. BE §17 item 10 treats it as the spacing of minima and says the timing would be several times slower than with half a wavelength. *Derived here*: that is so at the 0.7 to 1.8 GHz of the measurement (two to five half wavelengths). At 145.865 MHz the half wavelength is 1.028 m, so minima 0.35 to 0.45 m apart would come 2.3 to 2.9 times as often; at 435.640 MHz (0.344 m) about as often; at 7 to 28 MHz 12 to 61 times as often. If the figure is crest to trough, minima are 0.7 to 0.9 m apart, which is 0.7 to 0.9 of the half wavelength at 145.865 MHz. Which of the two the source means was not checked; the original was not opened |
| N18 | Inside BE | BE §12 item 2 calls the basis of "9 to 15 % of positions beyond 13 dB and 34 to 40 % beyond 10 dB" measured medians. BE script §2 shows that one of the three rows is the planning value of Report P.2346-1 for frequencies up to 200 MHz (9.0 dB, spread 3.0 dB), a `[standard]` value, and that the 9 % comes from it. The two measured sets give 13 and 15 %, and 34 and 40 % (section 6.1) |
| N19 | Inside BE | The time for the step at a doorway is "about 0.7 s to 5 s" in §6.3, "about one to five seconds" in §1 and "about 1 s to 5 s" in §11.1. This note uses 0.7 to 5 s throughout |
| N20 | Reviews and the synthesis brief | The reviews set durations against a tone and against words of 5 s to 1,024 s, not against group spans (BS §11.1; BE §6.3). The comparison with group spans in sections 10.1 and 10.3 is this note's. The 143 s to 1,024 s of the synthesis brief are the largest spans the profiles allow, set by the history budget (correction 2). A group in use can be as short as 35 s (seven 5 s words), which a mean blocked event on foot in a city (41 to 70 s at 1.0 m/s) outlasts |

## 12. What this note does not establish

From the blockage review ([BS §12][bs-12]):

- **No measured blockage or shadowing statistics at 145 MHz or 435 MHz**,
  for any kind of terminal. What is said about them is theory and
  extrapolation.
- **No measured state durations for a walking user or for a standing user
  under a moving satellite.** All such figures are converted from vehicle
  measurements or derived from geometry.
- The parameter table of Lutz and others 1991 (share of time shadowed,
  Rice factor, which is the ratio of the power of the direct signal to
  that of the scattered signal, lognormal parameters and mean good and
  bad lengths by
  surroundings, elevation and antenna) was not obtained.
- The full tables of Pérez-Fontán and others 2001 for L band, other
  elevations and urban areas were not obtained; only the S-band subset at
  40° used by ETSI.
- The measured state durations of Bråten and Tjelta 2002, Arndt and others
  2012, and Lin, Akturan and Vogel 1997 were not obtained.
- Skyline statistics for hilly, mountainous or forested terrain were not
  found. The only measured skylines are four flat sites in Texas and
  Japanese city streets.
- No measured duration of tunnel, overpass or canyon losses, only their
  mention as causes.
- No measured availability of handheld low-orbit services (Iridium,
  Globalstar, Orbcomm) was found.
- How the depth and duration of the blocked state vary with antenna
  pattern or polarisation.
- The statistics for a particular satellite, latitude or site: the pass
  geometry is for ideal circular orbits over a sphere that does not turn.
- Rounded or multiple ridges, trees on the ridge, and ground reflection,
  which the sharp-edge results leave out.

From the building review ([BE §14][be-14]):

1. The distribution of entry loss into houses at 145 or 435 MHz. The house
   figures come from neighbouring frequencies and a few campaigns in
   Germany and the United Kingdom.
2. Any entry loss from a satellite or elevated source at 145 or 435 MHz,
   or its dependence on elevation there.
3. The level against time for a person walking through a doorway. The time
   course is inferred from measurements in space and from plots with an
   uncertain time base.
4. A distribution of entry loss at HF. The HF figures are single points in
   one house, a few steel and concrete buildings, and one operator's
   comparison at one frequency.
5. The distribution of fade durations for a walker indoors at VHF or UHF.
   The durations are the output of a standard model under an assumption
   supported only at 900 MHz and above.
6. The effect of the swing of walking, or of people moving near a standing
   terminal, at 145 or 435 MHz.
7. Body loss at HF, or the loss inside a vehicle at any frequency.
8. Indoor noise levels at HF or at 145 MHz, or the time structure of
   indoor impulsive noise at any frequency.
9. How long, how often or at what point in a message a user is indoors.
   That is behaviour and was not searched.
10. Whether the measured losses apply to the polarisation, antenna and
    tilt of a particular handheld station.
11. How the modem performs under any of these conditions. Nothing was run.
12. A clean distribution of entry loss for large buildings. The NIST
    values are levels below a line-of-sight reference and are limited by
    the instrument; they bound the severe and worst cases from below.

From the calculations ([CALC][calc-not]): the real receiver, which
normalises and clips and searches timing, frequency and drift; acquisition
from a fragment; the end of a message, where a loss looks like quiet; and
real obstruction statistics.

Added by this note: every conversion to walking speed or to a standing
terminal is arithmetic on measurements made another way; the comparison of
tails at equal means and the cycle counts of section 10.4 are this note's
own arithmetic on the review's tables; and the directions in which a heavy
tail changes CALC's figures (lower delivery where the average loss is
inside the margin, higher where it is beyond it) are stated by CALC and
computed by neither CALC nor this note. The comparisons with group spans
in sections 10.1 and 10.3, and the conversion of the indoor spacing of
section 7.1 to other frequencies, are also this note's own arithmetic.

## 13. Open questions

### 13.1 Questions the evidence leaves open

1. What do blocked durations look like for a walking and for a standing
   receiver under a low-orbit satellite at 145 and 435 MHz? Nothing read
   measures them at any frequency.
2. Is a blocked interval at 145 or 435 MHz a complete loss or a partial
   one, in a street and behind a ridge?
3. How high are skylines in hilly, mountainous and forested country?
4. What is the entry loss from a satellite at 145 and 435 MHz, and does it
   rise with elevation?
5. What does the level do, second by second, as a person walks through a
   doorway?
6. Is the field in a room at 145 MHz Rayleigh, and are its minima half a
   wavelength apart? How long do the fades of a walker last?
7. How much do the swing of walking and people moving nearby change the
   level at 145 and 435 MHz?
8. How high is indoor noise at HF and 145 MHz, and how fast does it change
   for a person walking past indoor sources?
9. How long, how often and when in a message is a user indoors?
10. What does "gap likelihood" mean in Report P.2145-2?
11. How do CALC's delivery figures change when durations are lognormal
    with the measured parameters instead of exponential? CALC states the
    two directions (lower where the average loss is inside the margin,
    higher where it is beyond it) and computes neither.
12. Does the ETSI finding that long interleaving can worsen reception at a
    small margin carry over to a receiver that sums energy over a word?

### 13.2 Searches not run

Blockage review ([BS §13][bs-13]). Fourteen searches were run, on the
Lutz table (four wordings), the handbook, Pérez-Fontán 2001,
Prieto-Cerdeira 2010, Akturan and Vogel 1997, the DLR pedestrian campaign,
Vogel and Hong 1988, handheld Iridium and Globalstar availability, skyline
and horizon-mask statistics, mobile-satellite measurements below 800 MHz,
and Bråten and Tjelta 2002. Not run:

- textbooks that reprint the Lutz table (for example Lutz, Werner and
  Jahn, *Satellite Systems for Personal and Broadband Communications*,
  2000) and later DLR campaigns at 1.82 GHz for handheld terminals at 10°
  to 80°;
- physical-statistical street models with explicit frequency dependence
  (Saunders and Evans; Tzaras, Evans and Saunders; Oestges and
  Vanhoenacker-Janvier);
- horizon profiles from terrain models in the solar-energy and
  satellite-navigation literature ("horizon elevation angle", "sky view
  factor");
- reports by operators of 137 to 150 MHz and 400 MHz low-orbit data
  services, weather-satellite reception and amateur satellites on usable
  horizon and blockage;
- measured Iridium, Globalstar and ICO handheld campaigns in forests and
  cities (ICO was a satellite telephone system planned for an
  intermediate circular orbit);
- ITU-R P.1812, P.452 and the rest of P.526 for rounded and multiple
  terrain obstacles;
- two-ray ground-reflection lobing at VHF and UHF at low elevation;
- the K-band and Ka-band mobile campaigns, far from the frequencies of
  interest.

Building review ([BE §15][be-15]). Fourteen searches were run, on the
satellite-to-indoor tower measurements, Rice 1959, indoor–outdoor
transitions in satellite navigation, the Hill and Kneisel body-loss study,
indoor man-made noise, change in time indoors (Hashemi, Bultitude), entry
loss at VHF and UHF in houses, HF indoors, body loss in land-mobile
standards together with in-vehicle loss, the Turkmani 441 MHz study, the
DLR satellite-to-indoor work, level against distance through a doorway,
body-worn antenna patterns and gait at VHF and UHF, and indoor HF noise.
Not run:

1. Loss inside a vehicle at VHF and UHF as a search of its own.
2. Off-body and wearable channel measurements near 400 to 435 MHz, the
   most likely place to find fading caused by gait and turning at UHF.
3. TETRA (Terrestrial Trunked Radio), ETSI and land-mobile coverage
   bulletins, for tabulated body-loss allowances.
4. Efficiency of the short flexible antennas supplied with amateur
   handheld radios at 145 and 435 MHz.
5. Operator reports of receiving amateur satellites from indoors or
   through a window.
6. Further HF indoor comparisons, and entry loss at 27 to 50 MHz.
7. Entry loss in Japanese, Korean or Scandinavian housing at VHF, and in
   steel-clad or metal-roofed houses.
8. Lifts, stairwells, tunnels and underground car parks as separate
   cases.
9. Distributions of walking speed and of time spent indoors.
10. Current work on indoor noise by Ofcom (the United Kingdom's
    communications regulator) and the ITU, beyond what one search
    returned.

### 13.3 Sources named but not opened, or not obtained

Blockage review ([BS §14][bs-14]):

- Lutz and others 1991; Pérez-Fontán and others 2001; Prieto-Cerdeira and
  others 2010; Arndt and others 2012; Bråten and Tjelta 2002; Vogel and
  Hong 1988; Akturan and Vogel 1997; Lin, Akturan and Vogel 1997:
  abstracts or registry records only.
- Pérez-Fontán and others, "S-band LMS channel behaviour for different
  environments, degrees of shadowing and elevation angles", 1998, the
  source of the step lengths in the ETSI guidelines: not opened.
- Second-hand through the handbook only: Hess 1980; Butterworth 1984;
  Bundrock and Harvey 1989; Obara and others 1993; Ryuko and Saruwatari
  1991; Sforza and Buonomo 1993; Karasawa, Minamisono and Matsudo 1995;
  Vaisnys and Vogel 1995; Vogel 1997; Wakana 1991; Vogel and Goldhirsh
  1988 on mountainous terrain; Goldhirsh and Vogel 1989 on roadside
  trees.
- Lutz, conference papers of 2009 and 2013: repository records without
  full text.
- Akturan, Lin and Vogel 1996 on image analysis: record only.
- Lehner and Steingass 2003, "Measuring Galileo's channel: the pedestrian
  satellite channel": not opened.
- An Air Force Institute of Technology thesis of 1999 comparing low-orbit
  handheld paths: not opened.
- ETSI TS 102 584 V1.3.1, the later edition: too large to fetch.
- A scanned NASA document of two pages: unreadable, not used.
- Two documents on the Ilmenau repository that may hold Arndt's measured
  state durations: the server asked for an automated-access check, which
  was not bypassed.

Building review ([BE §16][be-16]):

- Report ITU-R P.2346-6 (2026), in particular its sections on United
  Kingdom domestic buildings from 169 MHz to 60 GHz, entry loss at 47 and
  65 MHz, traditional buildings below 80 MHz, and elevation dependence.
  The file is larger than the fetch tool accepts. **The review calls this
  its most important gap**: those sections are the likeliest source of
  measured values close to 145 MHz and below 80 MHz.
- Recommendation ITU-R P.372-18 (September 2026), in particular its
  section on indoor man-made noise, and Recommendation ITU-R SM.2093 on
  measuring it.
- Hill and Kneisel 1991; Hashemi and others 1994; Turkmani, Parsons and
  Lewis 1988: abstracts only.
- The originals of Rice 1959, Wells 1977, Vogel and Torrence 1993, Mir and
  White 1974, Smith 1978, Snider 1965, Walker 1983, Hoffman and Cox 1982
  and Bultitude 1987.
- Jost and others, satellite-to-indoor entry-loss and wideband channel
  models, 2013 and 2014, and the DLR 2008 measurement sets at L and C
  band: seen only in a search listing.
- Rudd, Craig, Ganley and co-authors on the definition of building entry
  loss, 88 MHz to 5.8 GHz, 2014: abstract seen in a search listing.
- A Swiss Federal Office of Communications report on the effect of the
  body on wireless-microphone transmission: over the fetch limit.
- Ofcom's report on its long-term radio noise monitoring: the fetch was
  refused. A search listing says it found negligible noise above 400 MHz
  at three outdoor sites and noticeable indoor noise in all premises
  measured.
- An NTIA report of 2011 on wideband man-made noise at 112.5, 221.5 and
  401 MHz; Norwegian Defence Research Establishment report 16-00869;
  Fockens, Zwamborn and Leferink on HF noise in the Netherlands; Report
  ITU-R SM.1753.
- A United States Army Research Laboratory report on lower-VHF propagation
  indoors (fetch refused); a University of Oviedo conference paper on
  low-frequency indoor propagation (access denied).
- A University of Pisa survey of wearable VHF and UHF antennas, a Tampere
  University thesis on body-worn antennas and a University of Surrey
  thesis on hand-portable antennas, all seen in one search listing.
- Dogan-Tusha and others on outdoor reception of indoor 6 GHz networks,
  and Houts and McDonough on entry loss at 5 to 32 GHz: outside the
  frequency range of interest.

[bs]: reviews/review-blockage-shadowing-state-statistics.md
[be]: reviews/review-building-entry-body-and-pedestrian-transitions.md
[calc]: calc/README.md
[synth]: reviews/synthesis-brief.md
[n10]: 10-the-requirement-and-the-present-structure.md
[bs-out]: reviews/scripts/review-blockage-shadowing-state-statistics.out.txt
[be-out]: reviews/scripts/review-building-entry-body-and-pedestrian-transitions.out.txt

[bs-1]: reviews/review-blockage-shadowing-state-statistics.md#1-the-phenomenon
[bs-3]: reviews/review-blockage-shadowing-state-statistics.md#3-two-state-models-lutz-et-al-and-the-gilbert-elliott-family
[bs-4]: reviews/review-blockage-shadowing-state-statistics.md#4-recommendation-itu-r-p681
[bs-44]: reviews/review-blockage-shadowing-state-statistics.md#44-the-two-state-semi-markov-model-of-p681-11
[bs-45]: reviews/review-blockage-shadowing-state-statistics.md#45-the-three-state-duration-model-of-p681-6-superseded
[bs-51]: reviews/review-blockage-shadowing-state-statistics.md#51-parameters-as-reproduced-by-etsi
[bs-52]: reviews/review-blockage-shadowing-state-statistics.md#52-run-lengths-and-times
[bs-54]: reviews/review-blockage-shadowing-state-statistics.md#54-markov-versus-semi-markov
[bs-53]: reviews/review-blockage-shadowing-state-statistics.md#53-what-the-adopting-standard-says-about-slow-and-stationary-users
[bs-6]: reviews/review-blockage-shadowing-state-statistics.md#6-goldhirsh-and-vogels-handbook-measured-distributions
[bs-62]: reviews/review-blockage-shadowing-state-statistics.md#62-skylines-and-sky-states-from-photographs
[bs-63]: reviews/review-blockage-shadowing-state-statistics.md#63-the-urban-three-state-fade-model-and-the-margin-terrace
[bs-7]: reviews/review-blockage-shadowing-state-statistics.md#7-pedestrian-handheld-and-low-orbit-terminals
[bs-74]: reviews/review-blockage-shadowing-state-statistics.md#74-a-stationary-terminal-watching-a-moving-satellite
[bs-8]: reviews/review-blockage-shadowing-state-statistics.md#8-a-satellite-rising-or-setting-behind-terrain
[bs-82]: reviews/review-blockage-shadowing-state-statistics.md#82-share-of-a-pass-below-a-mask
[bs-83]: reviews/review-blockage-shadowing-state-statistics.md#83-the-diffraction-transition-at-the-skyline
[bs-85]: reviews/review-blockage-shadowing-state-statistics.md#85-limits-of-this-section
[bs-9]: reviews/review-blockage-shadowing-state-statistics.md#9-below-800-mhz-what-was-measured-and-what-scaling-can-support
[bs-10]: reviews/review-blockage-shadowing-state-statistics.md#10-longest-blockages-and-non-stationary-changes
[bs-11]: reviews/review-blockage-shadowing-state-statistics.md#11-durations-against-the-scales-of-a-slow-one-way-message
[bs-12]: reviews/review-blockage-shadowing-state-statistics.md#12-what-this-review-does-not-establish
[bs-13]: reviews/review-blockage-shadowing-state-statistics.md#13-searches-not-run
[bs-14]: reviews/review-blockage-shadowing-state-statistics.md#14-sources-named-but-not-opened
[bs-15]: reviews/review-blockage-shadowing-state-statistics.md#15-contradictions-and-doubts

[be-2]: reviews/review-building-entry-body-and-pedestrian-transitions.md#2-models-and-standards-for-building-entry-loss
[be-21]: reviews/review-building-entry-body-and-pedestrian-transitions.md#21-recommendation-itu-r-p2109-2
[be-31]: reviews/review-building-entry-body-and-pedestrian-transitions.md#31-houses-and-small-buildings
[be-32]: reviews/review-building-entry-body-and-pedestrian-transitions.md#32-large-buildings
[be-4]: reviews/review-building-entry-body-and-pedestrian-transitions.md#4-elevated-and-satellite-sources
[be-5]: reviews/review-building-entry-body-and-pedestrian-transitions.md#5-hf-indoors
[be-6]: reviews/review-building-entry-body-and-pedestrian-transitions.md#6-the-time-course-of-the-indooroutdoor-transition
[be-7]: reviews/review-building-entry-body-and-pedestrian-transitions.md#7-fine-fading-while-walking-indoors
[be-8]: reviews/review-building-entry-body-and-pedestrian-transitions.md#8-the-human-body-and-how-the-radio-is-carried
[be-9]: reviews/review-building-entry-body-and-pedestrian-transitions.md#9-a-stationary-indoor-terminal-while-people-move
[be-10]: reviews/review-building-entry-body-and-pedestrian-transitions.md#10-man-made-noise-indoors
[be-111]: reviews/review-building-entry-body-and-pedestrian-transitions.md#111-entry-loss-by-band-and-severity
[be-12]: reviews/review-building-entry-body-and-pedestrian-transitions.md#12-what-the-evidence-favours-and-rules-out
[be-14]: reviews/review-building-entry-body-and-pedestrian-transitions.md#14-what-this-review-does-not-establish
[be-15]: reviews/review-building-entry-body-and-pedestrian-transitions.md#15-searches-not-run
[be-16]: reviews/review-building-entry-body-and-pedestrian-transitions.md#16-sources-named-but-not-opened
[be-17]: reviews/review-building-entry-body-and-pedestrian-transitions.md#17-contradictions-and-doubts

[calc-1]: calc/README.md#1-the-energy-rule-for-one-word
[calc-12]: calc/README.md#12-conditions
[calc-5]: calc/README.md#5-how-many-labels-must-survive
[rc-23]: reviews/review-repository-interleaving-and-field-evidence.md#23-the-width-rule
[rc-26]: reviews/review-repository-interleaving-and-field-evidence.md#26-worked-examples
[brief-modem]: reviews/research-brief.md#the-modem-as-far-as-a-reviewer-needs-it
[calc-2]: calc/README.md#2-retained-energy-of-the-worst-word-by-layout
[calc-3]: calc/README.md#3-delivery-through-random-obstruction
[calc-4]: calc/README.md#4-scattered-loss-and-the-number-of-tones-per-word
[calc-not]: calc/README.md#what-these-calculations-do-not-establish

[p681-11]: https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.681-11-201908-I!!PDF-E.pdf
[p681-6]: https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.681-6-200304-S!!PDF-E.pdf
[p526]: https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.526-16-202511-I!!PDF-E.pdf
[p2145]: https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-P.2145-2-2017-PDF-E.pdf
[gv98]: https://courses.ece.ubc.ca/571s/MobSatSysHandbook.pdf
[etsi584]: https://www.etsi.org/deliver/etsi_ts/102500_102599/102584/01.01.01_60/ts_102584v010101p.pdf
[p2109]: https://www.itu.int/rec/R-REC-P.2109/en
[p2346]: https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-P.2346-1-2016-PDF-E.pdf
[p1406]: https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.1406-2-201507-I!!PDF-E.pdf
[nist1545]: https://www.nist.gov/publications/attenuation-radio-wave-signals-coupled-twelve-large-building-structures
