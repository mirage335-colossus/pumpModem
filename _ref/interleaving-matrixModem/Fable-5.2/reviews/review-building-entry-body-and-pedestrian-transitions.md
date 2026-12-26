# Buildings, the human body and a person on foot: entry loss, transitions and their time course

26 December 2026 · evidence review for the interleaving research pass ·
research only: no modem code, interface or planner value is changed

This review covers the first example in the user's request: "a user walking
outdoors from indoors", a sustained interruption that can lie across most of
a message. It reports what the literature says about five things: the
decibels lost inside buildings at HF, near 145 MHz and near 435 MHz, for
terrestrial and for elevated (satellite) sources; the time course of the
change when a person walks through a door or past a window; the loss caused
by the human body and by the way a handheld or body-worn radio is carried;
the fading seen by a stationary indoor terminal while people move; and the
rise of man-made noise indoors. Outdoor blockage by terrain and buildings,
vegetation, satellite spin and the ionosphere belong to other reviews.

Arithmetic is in `scripts/review-building-entry-body-and-pedestrian-transitions.py`
(standard-library Python 3, run with `python3 -I`); its output is
`scripts/review-building-entry-body-and-pedestrian-transitions.out.txt`.
Everything in that output is theoretical or derived, not measured.

Every figure carries a label: `[measured]`, `[derived]`, `[modelled]`,
`[standard]`, `[operator report]`, `[review inference]`. "Second-hand" means
that the figure was read in a later document that reports it, not in the
original; "read from plot" means that this reviewer took the value off a
printed graph by eye, with an uncertainty of roughly 1 dB to 2 dB. The
reading status of every source is in section 13.

## 1 The phenomenon

### 1.1 What changes when a radio is carried through a door

A wave that reaches a terminal inside a building has passed through or
around walls, windows, roof and floors, and it arrives as many components
that have been reflected and scattered inside the rooms. Four separate
things change when a person carries a radio from inside to outside, or the
reverse.

1. **The level averaged over a room changes.** The difference between the
   median level just outside a building and the median level inside it, at
   the same height, is called building entry loss. It depends on the
   building, on where in the building the terminal is, on the floor, and on
   the direction from which the wave arrives. It is a property of a place,
   so it lasts for as long as the terminal stays in that place.
2. **The fine pattern in space changes.** Indoors the field is a standing
   pattern with narrow, deep minima about half a wavelength apart. A person
   walking through it converts the pattern in space into fading in time.
3. **The body and the way the radio is carried matter.** A radio on a belt,
   in a pocket or on the far side of the body from the source loses many
   decibels compared with the same radio held clear of the body. This is a
   standing offset that is also present outdoors; it changes when the person
   turns, bends, or moves the radio.
4. **The noise changes.** Indoors the terminal is close to power supplies,
   computers and lighting. The signal-to-noise ratio can fall because the
   noise rises, not only because the signal falls.

### 1.2 Findings in brief

- Houses and other small buildings of ordinary construction lose a median
  of about 5 dB to 10 dB between 88 MHz and 756 MHz, with a spread between
  positions of 3 dB to 6 dB standard deviation `[measured]` (section 3.1).
  No measurement at exactly 145 MHz or 435 MHz in a house was found; the
  nearest are at 180 MHz, 217 MHz to 223 MHz, 460 MHz to 500 MHz and
  588 MHz.
- Large masonry, concrete and steel buildings lose far more. Medians along
  walks through twelve large structures were 17.5 dB to 73.1 dB near
  150 MHz and 17.9 dB to 58.9 dB near 450 MHz, relative to a line-of-sight
  reference outside, with a standard deviation along each walk of about
  12 dB `[measured]` (section 3.2). The largest values are limited by the
  measuring receiver's noise floor, so they are lower bounds.
- The standard model, Recommendation ITU-R P.2109-2, gives a median of
  14 dB to 15 dB at both frequencies for a horizontal path into a
  "traditional" building and 33 dB to 38 dB into a "thermally efficient"
  one, and adds 0.212 dB per degree of elevation `[standard]` (section 2.1).
  Measurements disagree with it in both directions and disagree with its
  elevation term (section 17).
- No measurement of the level against time for a person walking through a
  doorway at VHF or UHF was found by the searches that were run. The time
  course in section 6 is assembled from measurements in space: a change of
  10 dB to 30 dB within one or two metres at a wall or window `[measured,
  0.5 GHz to 3 GHz]`, then a further 0.5 dB to 4 dB per metre of depth
  `[derived from measurements at 0.5 MHz to 500 MHz]`. At walking speed
  that is a step lasting about one to five seconds followed by a ramp of
  the order of one decibel per second `[review inference]`.
- While the person walks indoors, minima 20 dB to 40 dB deep occur about
  every half wavelength `[measured at 88 MHz and above]`: about every 0.7 s
  to 1.0 s at 145 MHz and every 0.23 s to 0.34 s at 435 MHz at 1.0 m/s to
  1.5 m/s `[derived]` (section 7).
- A portable radio at waist level loses a median of about 19 dB near
  150 MHz and about 13 dB near 450 MHz; at head level about 10 dB and
  about 4.5 dB `[standard, read from plot]` (section 8).
- A stationary indoor terminal in a quiet building is steady to within
  0.5 dB; a person stepping into the path costs 6 dB to 10 dB `[measured,
  0.7 GHz to 2.5 GHz]`; with movement close to the link one study found
  about 15 dB of fading range with occasional nulls deeper than 25 dB
  `[measured, second-hand]` (section 9).
- Indoor man-made noise has been measured both below and above the outdoor
  level: 1 dB to 3 dB lower in three of four cases and 10 dB higher in the
  fourth `[measured, 210 MHz and 425 MHz]`; 20 dB to more than 40 dB above
  the standard outdoor curves in semi-enclosed sites `[measured, limited
  data]` (section 10).

## 2 Models and standards for building entry loss

### 2.1 Recommendation ITU-R P.2109-2

**What it is.** A statistical model of building entry loss, in force in its
second revision of August 2023. The text states a range of about 80 MHz to
100 GHz, says that the method is not specific to a site and that it is
intended mainly for sharing and compatibility studies, and says that it has
been validated against data only for probabilities from 0.01 to 0.99
`[standard]`. It is built on the measurements compiled in Report ITU-R
P.2346. It assumes an omnidirectional indoor antenna and a terminal equally
likely to be anywhere in the building. It does not separate the loss of the
outer wall from the loss inside the building, and it does not model the
azimuth of the path relative to the building face. The text notes that the
loss varies with the type of building, the place inside it and movement
inside it, and that the signal inside can be stronger than outside.

**The formula.** The loss not exceeded for probability P is the power sum of
three terms, L(P) = 10 log10(10^(0.1A) + 10^(0.1B) + 10^(0.1C)), with
A = F^-1(P) σ1 + μ1, B = F^-1(P) σ2 + μ2 and C = -3.0, where F^-1 is the
inverse normal distribution. μ1 = Lh + Le, with Lh = r + s log f + t (log f)^2
and Le = 0.212 |θ| for elevation θ in degrees; μ2 = w + x log f;
σ1 = u + v log f; σ2 = y + z log f; f is in GHz. For "traditional" buildings
r, s, t, u, v, w, x, y, z are 12.64, 3.72, 0.96, 9.6, 2.0, 9.1, -3.0, 4.5,
-2.0; for "thermally efficient" buildings they are 28.19, -3.00, 8.48, 13.5,
3.8, 27.8, -2.9, 9.4, -2.1 `[standard]`. A footnote gives thermal
transmittance below 0.3 for the main structure and below 0.9 for metallised
glass as representative of the thermally efficient class.

**Values at the amateur satellite frequencies.** All values in this table
are `[standard]` evaluated by the script (`[modelled]` for these particular
frequencies and elevations); none is a measurement.

| Frequency, class | Elevation | 1 % | 10 % | 50 % | 90 % | 99 % |
|---|---|---|---|---|---|---|
| 145.865 MHz, traditional | 0° | 0.7 | 5.9 | 14.1 | 23.0 | 30.5 |
| 145.865 MHz, traditional | 30° | 2.3 | 8.6 | 17.8 | 27.5 | 35.5 |
| 145.865 MHz, traditional | 60° | 5.8 | 13.4 | 23.2 | 33.3 | 41.5 |
| 145.865 MHz, traditional | 90° | 11.2 | 19.3 | 29.4 | 39.5 | 47.8 |
| 145.865 MHz, thermally efficient | 0° | 13.3 | 24.1 | 37.5 | 51.0 | 62.0 |
| 145.865 MHz, thermally efficient | 30° | 19.1 | 29.9 | 43.2 | 56.5 | 67.3 |
| 145.865 MHz, thermally efficient | 90° | 31.7 | 42.5 | 55.7 | 69.0 | 79.7 |
| 435.640 MHz, traditional | 0° | 1.0 | 5.7 | 13.9 | 23.8 | 32.5 |
| 435.640 MHz, traditional | 30° | 2.2 | 8.5 | 18.5 | 29.4 | 38.5 |
| 435.640 MHz, traditional | 60° | 5.3 | 13.4 | 24.3 | 35.6 | 44.8 |
| 435.640 MHz, traditional | 90° | 10.3 | 19.3 | 30.5 | 41.9 | 51.2 |
| 435.640 MHz, thermally efficient | 0° | 7.4 | 18.4 | 32.7 | 47.4 | 59.5 |
| 435.640 MHz, thermally efficient | 30° | 10.4 | 22.3 | 37.4 | 52.7 | 65.2 |
| 435.640 MHz, thermally efficient | 90° | 21.4 | 34.0 | 49.5 | 65.0 | 77.7 |

Values are decibels not exceeded at the stated probability. The script
reproduces the ten medians and 90th percentiles already recorded in
`_ref/satellite/Astra-6.3/one-way-link-margin.md` (section "An indoor
receiver") to within 0.05 dB `[derived]`.

**The spread inside the model.** At 145.865 MHz the two normal components of
the traditional class have standard deviations of 7.9 dB and 6.2 dB; at
435.640 MHz, 8.9 dB and 5.2 dB `[standard, evaluated]`. Between the 10 % and
90 % points the model spans 17 dB to 18 dB (traditional) and 27 dB to 29 dB
(thermally efficient) `[derived]`. The model's probability that the loss
exceeds 13 dB is 56 % at 0° elevation, 74 % at 30° and 91 % at 60° for the
traditional class at 145.865 MHz, and 55 %, 75 % and 91 % at 435.640 MHz;
for the thermally efficient class it is 96 % or more in every case
`[modelled]`.

**Limits.** The model's own lower limit is "about 80 MHz", so it says
nothing about HF. Its two classes were found insufficient in a 2024
comparison at 1.755 GHz: a building finished in 2020 measured a mean of
14.5 dB (standard deviation 7.7 dB) on its first floor and 28.8 dB (6.1 dB)
on its fifth floor, where metallised glass was used, and a 1907 brick and
block building measured 29.9 dB (6.2 dB), against model means of 14.8 dB
(traditional) and 30.6 dB (thermally efficient) `[measured, Anderson 2024]`.
The old thick-walled building behaved like the model's "thermally efficient"
class and one floor of the modern building like its "traditional" class.

### 2.2 Report ITU-R P.2346: the compilation behind the model

The Report compiles the measurements. The edition in force (P.2346-6, 2026)
could not be opened because the file is larger than the fetch tool accepts;
its contents list was read. The 2016 edition (P.2346-1) was opened and is
the source of the figures cited from it below. The contents list of the
edition in force names three sections that bear directly on this review and
were **not read**: measurements in United Kingdom domestic buildings from
169 MHz to 60 GHz, building entry loss at 47 MHz and 65 MHz, and traditional
buildings below 80 MHz.

Annex 1 of the 2016 edition gives planning values for point-to-area
prediction below 3 GHz: median 9 dB with standard deviation 3 dB at 0.2 GHz
(and the same below 0.2 GHz), and 11 dB with 6 dB at 0.6 GHz and at 1.5 GHz
`[standard]`. It combines the entry-loss standard deviation with the outdoor
location standard deviation by root-sum-square, giving 6.3 dB at VHF and
8.1 dB in the UHF television bands `[standard]`. If the loss is taken as
normal in decibels, the planning value for VHF puts 9 % of indoor positions
beyond 13 dB and the 0.6 GHz value puts 37 % beyond 13 dB `[derived]`.

### 2.3 Recommendation ITU-R P.2040-4: what a plain wall does

P.2040-4 (September 2025, in force) gives the electrical properties of
building materials as fitted functions of frequency and the transmission
through a slab. Its title now covers 1 MHz to 450 GHz, but its table of
materials gives concrete, brick and plasterboard only from about 1 GHz
upward, wood from 0.001 GHz and glass from 0.1 GHz; the text says the ranges
are indicative, not hard limits `[standard]`. The script evaluates a single
homogeneous slab at normal incidence. The 145 MHz and 435 MHz values for
concrete and brick therefore **extrapolate** the fit below its range.

| Slab | 145.865 MHz | 435.640 MHz | 1,000 MHz |
|---|---|---|---|
| Concrete, 0.20 m | 3.9 dB | 5.3 dB | 7.8 dB |
| Concrete, 0.30 m | 3.9 dB | 6.2 dB | 11.4 dB |
| Brick, 0.22 m | 4.7 dB | 5.0 dB | 5.0 dB |
| Brick, 0.44 m | 6.9 dB | 8.7 dB | 9.6 dB |
| Plasterboard, 25 mm | 0.1 dB | 0.3 dB | 0.9 dB |
| Wood, 50 mm | 0.1 dB | 0.3 dB | 0.8 dB |
| Glass, 12 mm | 0.0 dB | 0.4 dB | 1.5 dB |

All values `[modelled]`. A plain dielectric wall costs only a few decibels
at these frequencies. The tens of decibels measured in large buildings
(section 3.2) therefore come from what the slab model leaves out: steel
reinforcement and frames, foil and metallised glass, several walls and
floors in series, and the extra distance inside `[review inference]`.

### 2.4 The NTIA preliminary model of 1992

Kobayashi and Patrick reviewed 31 references from 1 MHz to 30 GHz and fitted
two curves for positions roughly 1 m to 2 m inside the outer wall
`[modelled]`. Expressed as a loss, the commercial-building curve is
28.6 − 14.9 log f decibels for f from 1 MHz to 60 MHz and −1.3 + 1.7 log f
above 60 MHz (f in MHz); the residential curve is 23.7 − 8.9 log f from
0.1 MHz to 200 MHz and −4.0 + 3.1 log f above. Evaluated by the script:

| Frequency | Commercial | Residential |
|---|---|---|
| 3.5 MHz | 20.5 dB | 18.9 dB |
| 7 MHz | 16.0 dB | 16.2 dB |
| 14 MHz | 11.5 dB | 13.5 dB |
| 28 MHz | 7.0 dB | 10.8 dB |
| 50 MHz | 3.3 dB | 8.6 dB |
| 145.865 MHz | 2.4 dB | 4.4 dB |
| 435.640 MHz | 3.2 dB | 4.2 dB |

All values `[modelled]`. Two limits matter. The residential curve rests on
one wood-and-brick house measured by one author, with single measured points
at most frequencies; the authors themselves say that few measurements exist
at the lower frequencies, especially for houses. And the curves describe
positions close to the outer wall, so they are a floor for the loss, not a
description of a building's interior.

## 3 Measured entry loss near 145 MHz and 435 MHz, terrestrial sources

### 3.1 Houses and small buildings

| Source and conditions | Frequency | Median or mean | Spread | Label |
|---|---|---|---|---|
| Germany, buildings described as typical for Germany, median over all measurements (P.2346-1 section 2) | 220 MHz | 9.1 dB | location standard deviation 3.5 dB (1.5 MHz bandwidth) | `[measured]` |
| same | 223 MHz | 8.5 dB | 3.5 dB | `[measured]` |
| same | 588 MHz | 7.0 dB | 5.5 dB (120 kHz bandwidth) | `[measured]` |
| same | 756 MHz | 8.5 dB | 5.5 dB | `[measured]` |
| Germany, from the front of the building (the side with the higher level) into a room on the opposite side | 220, 223, 588, 756 MHz | 14.8, 13.3, 17.8, 16 dB | not given | `[measured]` |
| United Kingdom suburban houses, several frequencies in the UHF band (P.2346-1 section 2) | UHF | 8.1 dB | 4.7 dB; far-side rooms 10.3 dB, near-side 5.4 dB; within a room about 3 dB; per floor about 4 dB | `[measured]` |
| United Kingdom small modern detached house, unmodified (P.2346-1 section 6) | 88 MHz | about 10 dB | within-room standard deviation 5.5 dB inside against 1.8 dB outside | `[measured, read from plot]` for the median, `[measured]` for the spread |
| same | 217 MHz | about 7.3 dB | room-to-room about half the within-room value | `[measured, read from plot]` |
| same | 698 MHz | about 5 dB | | `[measured, read from plot]` |
| Large Victorian house ("the Mansion"), same campaign | 88, 217, 698 MHz | about 6.7, 9.5, 11.5 dB | room-to-room spread larger than in the small house | `[measured, read from plot]` |
| Snider 1965, 16 to 17 masonry buildings, ground floor (second-hand, NTIA TM 92-155) | 180 MHz | 5.5 dB horizontal polarisation, 1.2 dB vertical | 90 % limits 24 dB to −9 dB, and 15 dB to −10 dB | `[measured, second-hand]` |
| same | 750 MHz | 7.8 dB and 5.8 dB | 25 dB to −7 dB, and 20 dB to −7 dB | `[measured, second-hand]` |
| Smith 1978, one wood-and-brick house, single points (second-hand) | 70 to 105 MHz | 3, 4, 15, 5, 5 dB | single points | `[measured, second-hand]` |
| same | 200 to 203 MHz | 3, 0, −3 dB | single points | `[measured, second-hand]` |
| same | 500 MHz | −5, −2, 5, 8 dB | mean 1.5 dB, standard deviation 6.0 dB | `[measured, second-hand]` |
| Stockholm, shielding of the exterior wall alone (P.2346-1 section 8) | 460 MHz | 12 dB | | `[measured]` |

The report's authors call the higher 88 MHz loss in the small house an
anomaly of that house; it disappeared on a more oblique path, where the
698 MHz value in turn looked anomalous. Negative values in the Snider and
Smith rows mean that the field inside was stronger than outside at those
points.

**Height.** The United Kingdom data show a median gain of 13.5 dB when the
outdoor reference is raised from 1.5 m to 10 m, and 5.4 dB less loss on the
first floor than on the ground floor `[measured]`. Rice found about 1 dB
less loss per 1.2 m of height in a low-ceilinged building at 150 MHz
`[measured, second-hand]`; the NTIA review summarises this as about 4 dB per
floor at VHF and 3 dB at UHF `[modelled]`; Turkmani and de Toledo measured
1.4 dB per floor up to the sixth floor at 1,800 MHz `[measured]`.

**Metal in the envelope.** In the United Kingdom house, fitting foil-backed
plasterboard and metallised double glazing raised the loss by 5 dB to 10 dB
with little dependence on frequency, and covering every window and door
with foil added a further 5 dB `[measured, 88 MHz to 5,760 MHz]`. Read from
the plot, the treated house lost about 12 dB to 17.5 dB at 88 MHz, 8 dB to
14 dB at 217 MHz and 10 dB to 24 dB at 698 MHz, depending on glazing and
angle `[measured, read from plot]`.

### 3.2 Large buildings

**Rice 1959 (second-hand, NTIA TM 92-155, with the original plot
reproduced).** Eleven large reinforced-concrete and brick buildings in New
York; the main floor compared with the median level in the street. The
median loss was about 22 dB at 150 MHz and about 24 dB at 35 MHz
`[measured, second-hand]`. From the reproduced cumulative plot, at 150 MHz
the loss was about −4 dB at the 0.5 % point, 8 dB at 10 %, 22 dB at 50 %,
38 dB at 90 %, 51 dB at 99 % and 54 dB at 99.5 %; at 35 MHz about 0, 9,
24 to 25, 44, 54 and 56 dB `[measured, second-hand, read from plot]`. The
10 % and 90 % points give standard deviations of about 11.7 dB at 150 MHz
and 13.7 dB at 35 MHz `[derived]`.

**Mir and White 1974 and Smith 1978 (second-hand, NTIA TM 92-155).** Five
Canadian telephone exchanges of steel-frame brick or reinforced concrete
with few or no windows, and a four-storey steel-frame concrete office.

| Position | Frequency | Mean loss (standard deviation) | Label |
|---|---|---|---|
| 1.8 m inside the outer wall (Mir and White) | 104 MHz | 8 dB (3) | `[measured, second-hand]` |
| same | 116 MHz | 7 dB (6) | `[measured, second-hand]` |
| same | 200 MHz | 4 dB (1) | `[measured, second-hand]` |
| same | 470 MHz | 8 dB (5) | `[measured, second-hand]` |
| 13.7 m inside (Mir and White) | 140 MHz | 14 dB (6) | `[measured, second-hand]` |
| same | 500 MHz | 30 dB (10) | `[measured, second-hand]` |
| 1 m inside (Smith, office) | 200 MHz and 500 MHz | 3 dB and 3 dB | `[measured, second-hand]` |
| 5 m inside (Smith, office) | 90 MHz and 500 MHz | 2 dB and 14 dB; average standard deviation 9.2 dB, range 0.5 dB to 19 dB | `[measured, second-hand]` |

**NIST Technical Note 1545 (2008).** Transmitters were carried through
twelve large structures: four office buildings, two apartment buildings, a
hotel, a grocery store, a shopping mall, a convention centre, a sports
stadium and an oil refinery. A fixed receiver stood 15 m to 80 m outside.
The bands were near 50, 150, 225, 450 and 900 MHz and 1.8, 2.4 and 4.9 GHz.
Every value is the level below a line-of-sight reference outside. That is
**not** building entry loss as defined in section 1.1: it includes the extra
distance walked into the building, the report notes that the reference was
not always the strongest level, and in several walks the signal sat on the
receiver's noise floor, so the largest numbers are lower bounds. People were
moving in most of the buildings.

| Walk | Median, mean, standard deviation near 150 MHz | Near 450 MHz | Label |
|---|---|---|---|
| Boulder eleven-storey occupied apartment building (two walks) | 25.9 / 24.9 / 10.4 and 27.8 / 27.4 / 10.1 dB | 27.2 / 25.4 / 11.0 and 17.9 / 18.7 / 9.6 dB | `[measured]` |
| New Orleans apartment building (stripped for demolition) | 28.2 / 27.9 / 11.8 | 42.6 / 39.7 / 10.3 | `[measured]` |
| Colorado Springs hotel (four walks) | 17.5 to 48.2 median | 22.7 to 38.7 median | `[measured]` |
| Grocery store | 38.6 / 36.0 / 11.8 | 30.7 / 29.2 / 11.7 | `[measured]` |
| Gaithersburg ten-storey reinforced-concrete office | 42.8 / 41.6 / 12.5 | 46.7 / 46.9 / 14.1 | `[measured]` |
| Shopping mall (two receivers) | 48.6 / 46.5 / 5.8 and 38.0 / 35.8 / 8.1 | 54.7 / 52.8 / 5.6 and 39.9 / 35.7 / 12.2 | `[measured]`, near the noise floor |
| Silver Spring eleven-storey office with underground garage | 57.9 / 55.7 / 10.3 | 52.6 / 52.4 / 11.2 | `[measured]` |
| Convention centre (three walks) | 61.9, 65.0, 68.9 median | 56.2, 58.1, 58.9 median | `[measured]` |
| Phoenix office | 62.3 / 60.9 / 18.4 | not recorded in this review | `[measured]` |
| Laboratory building (two walks) | 73.1 / 54.8 / 33.7 and 59.9 / 50.8 / 14.6 | 48.4 / 37.9 / 28.2 and 37.1 / 30.7 / 13.9 | `[measured]` |

Across the walks recorded in this review, the medians near 150 MHz (23
walks) run from 17.5 dB to 73.1 dB with quartiles at 36.5, 42.5 and 58.9 dB,
and near 450 MHz (22 walks) from 17.9 dB to 58.9 dB with quartiles at 32.9,
38.6 and 48.2 dB `[derived from measured]`. Every walk median exceeds 13 dB;
19 of 23 near 150 MHz and 18 of 22 near 450 MHz exceed 30 dB `[derived]`.
The report's own summary gives a median standard deviation along a walk of
12.3 dB near 150 MHz and 12.2 dB near 450 MHz, with a smallest value near
5.6 dB and a largest near 19 dB to 21 dB, and says that the median is
typically 2 dB to 3 dB more loss than the mean and that the histograms
follow no single standard distribution `[measured]`. Near 50 MHz the medians
run from 14.9 dB to 68.6 dB `[measured]`.

**Other large-building values.** In Stockholm the excess loss inside
buildings at 460 MHz to 1,860 MHz had a mean near 30 dB and a standard
deviation near 8 dB with little dependence on frequency `[measured,
P.2346-1 section 8]`. At 850 MHz in Chicago the first-floor loss was 18.0 dB
(standard deviation 7.7 dB) in urban buildings and 13.1 dB (9.5 dB) in
suburban ones, falling about 2 dB per storey, with about 6 dB less near
windows `[measured, second-hand, Walker 1983]`. A metal building at 900 MHz
gave medians of 26 dB to 32 dB with Rayleigh small-scale statistics
`[measured, second-hand, Hoffman and Cox 1982]`. At 1,800 MHz in Liverpool
university buildings the ground-floor loss averaged 13.4 dB, against 14.2 dB
from the same group's earlier work at 900 MHz; the room-scale variation was
lognormal with a standard deviation near 5 dB without a line of sight and
8.5 dB with a partial one `[measured, Turkmani and de Toledo 1991]`. The
same group's 1988 study at 441 MHz, 900 MHz and 1,400 MHz was not obtained;
its abstract, as returned by a search listing, says that the loss falls as
the frequency rises, by a figure the listing rendered ambiguously (1.5 dB or
15 dB) between 441 MHz and 896 MHz `[measured, abstract only, ambiguous]`.

### 3.3 What the spread looks like

Three separate spreads appear in these sources and they should not be
merged.

1. **Between buildings.** Medians differ by tens of decibels between
   building types: 5 dB to 10 dB for houses, 20 dB to 30 dB for the ground
   floors of large masonry buildings, 40 dB to 70 dB for the interiors of
   large concrete and steel structures `[measured]`.
2. **Between places in one building.** Standard deviations of 3 dB to 6 dB
   in houses and about 12 dB (5.6 dB to 21 dB) along walks through large
   buildings `[measured]`. In Germany a room on the far side lost 5 dB to
   11 dB more than the median over all rooms, and in the United Kingdom
   far-side rooms lost 5 dB more than near-side rooms `[derived from
   measured, 220 MHz to 756 MHz]`.
3. **Within one room.** A standard deviation of 5.5 dB at 88 MHz and 6.8 dB
   at 5.7 GHz inside against 1.8 dB and 3.8 dB outside `[measured]`, caused
   by multipath. This is the fine pattern of section 7.

## 4 Elevated and satellite sources

### 4.1 Wells 1977: a real satellite into houses

Wells measured the signal of the ATS-6 satellite at 860 MHz, 1,550 MHz and
2,569 MHz in houses in five United States cities, at elevations of 36.1° to
55.4°, at about 16 positions per house (second-hand: Goldhirsh and Vogel,
and P.2346-1). The overall average loss was 6.3 dB `[measured,
second-hand]`. In timber-framed houses, in rooms next to an outside wall,
the loss at 860 MHz was 2.9 dB (vertical polarisation) to 4.7 dB
(horizontal) with wood siding and ceiling insulation only, and 5.7 dB to
7.5 dB with brick veneer and insulated walls; interior rooms lost 0.6 dB
more `[measured, second-hand]`. The standard deviation between houses was
about 3 dB `[measured, second-hand, attributed to Wells and Tryon in NTIA
TM 92-155]`. Two mobile homes averaged 23.6 dB, and
two houses with aluminium-foil-backed plasterboard averaged 17.1 dB (14.6 dB
to 22 dB) `[measured, second-hand]`. Wells found no significant dependence
on elevation over his range and little variation with weather.

### 4.2 Vogel and Torrence: a tower standing in for a satellite

**700 MHz to 1,800 MHz, six sites, elevations 12° to 48° (1993 paper,
second-hand from the authors' own 1998 handbook).** The mean loss and its
standard deviation over positions were 7.9 dB (5.5) in a corner office, 9.1
(4.4) in a small room, 15.4 (8.4) in a foyer with reflective glass, 9.7
(6.3) in a sheet-metal shack, 9.0 (4.5) in a wooden farmhouse and 24.9 (3.8)
in a mobile home; 12.7 dB (5.5) over all six and 10.2 dB (5.8) without the
mobile home `[measured]`. At an average position the loss rose from 6 dB to
12 dB between 750 MHz and 1,750 MHz, and moving the antenna by less than
0.3 m reduced it to 2 dB to 6 dB `[measured, abstract page of the 1991
conference paper]`. Crests and troughs of the indoor pattern were a median
of 0.35 m to 0.45 m apart (mean 0.41 m, standard deviation 0.17 m),
independent of frequency, and up to 30 dB apart in level `[measured]`. The
loss in decibels was fitted best by a normal distribution.

**500 MHz to 3,000 MHz, six buildings (1995, second-hand from the
handbook).** Means and standard deviations were 13.2 dB (10.0), 9.2 (6.9),
5.0 (3.8), 19.5 (11.6, a house with a metal roof and an aluminium heat
shield, with positions at 25 dB to 45 dB), 11.5 (5.4) and 13.1 (6.6);
11.9 dB (7.4) overall `[measured]`. The dependence on frequency was at most
3 dB per GHz. The distance over which the level decorrelated had a median of
0.5 m to 1.1 m (average 0.71 m) with no clear dependence on frequency
`[measured]`.

**1,618 MHz and 2,492 MHz, six buildings, elevations 16° to 57° (1995
conference paper, opened).** Median fades were 6.5 dB to 18.6 dB at the
lower frequency and 7.5 dB to 19.7 dB at the higher; the spread over
positions was 5.7 dB to 8.1 dB standard deviation `[measured]`.

The handbook concludes that reasonably reliable reception inside buildings
needs a margin of 30 dB or more (mean plus two standard deviations) and
40 dB at the worst sites `[review of measured data by the handbook's
authors]`. That conclusion is for 0.7 GHz to 3 GHz.

### 4.3 Does the loss depend on elevation?

The sources disagree, and the disagreement appears to follow the type of
building.

- P.2109-2 adds 0.212 dB per degree: 6.4 dB at 30°, 12.7 dB at 60° and
  19.1 dB at 90° `[standard]`.
- Wells found no significant dependence between 36° and 55° in timber
  houses at 860 MHz to 2,569 MHz `[measured, second-hand]`.
- United Kingdom measurements with a tethered balloon into four domestic
  buildings at 1.4 GHz, 2.4 GHz and 5.8 GHz, up to about 70°, gave mean
  losses of 9.2 dB, 11.2 dB and 12.7 dB and, except at the lowest
  frequency, a slight **decrease** with elevation; the report attributes
  this to light wooden floors and ceilings `[measured, P.2346-1 section
  5.4]`.
- In an office room at 5 GHz, medians of 20 dB and 35 dB were measured at
  15° and 55° `[measured, P.2346-1 section 5]`, an increase of 0.375 dB per
  degree `[derived]`.
- A physical-optics calculation for a 0.2 m concrete wall found that the
  loss rises with elevation and with depth into the building `[simulated,
  Fiebig et al.]`.
- The 2016 edition of P.2346 states that none of its measurements below
  3 GHz covered elevations above 41°, and suggests about 20 dB for a path
  through a metal roof `[review inference by the Report's authors]`.

No measurement of the elevation dependence at 145 MHz or 435 MHz was found.
For a house with a light roof and wooden floors the measurements point to
little or no increase with elevation; for a concrete office they point to a
large one `[review inference]`. The model's single slope is an average over
both.

### 4.4 Satellite navigation receivers as a witness

Two papers on detecting whether a phone is indoors were opened. One reports
carrier-to-noise densities above 30 dB-Hz outdoors, mostly 15 dB-Hz to
20 dB-Hz behind a window and none above 30 dB-Hz with no view of the sky,
and quotes 20 dB to 25 dB for coated glass against 7 dB for a single
uncoated pane `[measured, 1.575 GHz, device-specific, Ruehrup 2020]`. The
other reports that detectors of the indoor–outdoor transition respond in
3 s to 4 s in 80 % of cases for the proposed method and in 4 s to 18 s for
others `[measured, Zhu et al. 2019]`. That is the delay of a classifier fed
at one sample per second, not the physical time of the change. These are at
1.575 GHz and are not scaled here.

### 4.5 What exists for satellites at 145 MHz and 435 MHz

The searches that were run found no measurement of entry loss from a
satellite or an elevated source at 145 MHz or at 435 MHz. The lowest
frequency with slant-path data in the sources opened is 500 MHz (one
tower campaign) and 700 MHz to 860 MHz. The direction of the frequency
trend is itself disputed (section 17.3), so no scaled value is offered.

## 5 HF indoors

### 5.1 Measurements

| Source and conditions | Frequency | Loss | Label |
|---|---|---|---|
| Smith 1978, one wood-and-brick house, single point | 7.0 MHz | 7 dB | `[measured, second-hand, single point]` |
| same | 30 MHz | 17 dB | `[measured, second-hand, single point]` |
| same | 1.2 MHz and 1.3 MHz | 13 dB and 12 dB | `[measured, second-hand, single points]` |
| same | 0.1 MHz to 0.9 MHz | 20 dB to 40 dB | `[measured, second-hand, single points]` |
| Mir and White 1974, telephone exchanges, 1.8 m inside the outer wall | 10 MHz | 27 dB (standard deviation 6) | `[measured, second-hand]` |
| same | 18 MHz | 16 dB (6) | `[measured, second-hand]` |
| same | 35 MHz | 15 dB (9) | `[measured, second-hand]` |
| same, 13.7 m inside | 10 MHz | 40 dB | `[measured, second-hand]` |
| same, 13.7 m inside | 35 MHz | 34 dB (2) | `[measured, second-hand]` |
| same, 1.8 m and 13.7 m inside | 0.5 MHz | 55 dB and 64 dB | `[measured, second-hand]` |
| Smith 1978, steel-frame office, 1 m and 5 m inside | 1.0 MHz | 28 dB and 43 dB | `[measured, second-hand]` |
| Rice 1959, main floors of large buildings | 35 MHz | median about 24 dB; about 44 dB at the 90 % point | `[measured, second-hand, read from plot]` |
| NIST TN 1545, twelve large structures, below a line-of-sight reference | 49.6 MHz | walk medians 14.9 dB to 68.6 dB | `[measured]`, 50 MHz, not HF |
| One operator, two identical small loops and 200 mW beacons, one beside a glass patio door indoors and one 10 m away in the garden, 133 simultaneous reports | 7.04 MHz | indoor weaker by a mean of 6.8 dB, standard deviation 2.5 dB | `[operator report]` |

The one house measured across HF and the one operator's comparison agree at
7 MHz (7 dB `[measured, second-hand, single point]` and 6.8 dB `[operator
report]`), but both are single buildings and both were at a
favourable position: a single point in the house, and a loop beside a glass
door. No distribution over houses or over positions at HF was found.

### 5.2 What the model says

The NTIA curves of section 2.4 rise toward low frequency: 16 dB at 7 MHz and
11 dB to 14 dB at 14 MHz for both building types `[modelled]`. The authors
note a scarcity of data at HF and call the attenuation there high. P.2109
does not apply below about 80 MHz. An earlier note in this repository,
`_ref/highFidelity-triple_Robust_Modem/Fable-5.2/25-groundwave-30mhz.md`,
likewise records that no measured distribution of entry loss at 30 MHz was
found.

### 5.3 Why HF behaves differently

At 7 MHz the wavelength is 43 m and at 28 MHz it is 11 m `[derived]`. A room
is a small fraction of a wavelength, so the picture of rays passing through
walls no longer holds. The field inside is set by the conducting skeleton of
the building (reinforcement, frames, wiring, pipes), which acts as a
partial shield below its mesh cutoff. This explains why steel-framed
buildings without windows lose more at 1 MHz than at 100 MHz
`[review inference, consistent with the Mir and White and Smith data]`. Two
consequences follow, both `[review inference]`. First, the fine half-wave
pattern of section 7 has a spacing of 5 m to 21 m at HF, so a person walking
across a room does not pass through repeated nulls; the indoor level changes
slowly with position. Second, the antenna itself is electrically small and
couples to nearby wiring, so the received signal and the received noise both
depend on the building's wiring more than on its walls.

## 6 The time course of the indoor–outdoor transition

### 6.1 What was looked for and not found

The searches that were run found no published record of received level
against time, at 145 MHz or 435 MHz, for a person carrying a receiver
through a doorway. One search was aimed directly at this. What exists is
measured structure in space, walk-through records with a coarse or unstated
time base, and detector delays from satellite-navigation work. The time
course below is therefore assembled, and is labelled accordingly.

### 6.2 Evidence in space

- **At the envelope.** A scan across positions in a building with a concrete
  wall and a window area found levels 15 dB to 30 dB below the outdoor
  reference behind the wall and within 5 dB either side of it across the
  window area and an open door, over a scan of 4 m to 5.5 m; the change
  between the two regions occupies roughly one to two metres on the plot
  `[measured, 0.5 GHz to 3 GHz, second-hand, read from plot]`. In Chicago at
  850 MHz positions near windows had about 6 dB less loss `[measured,
  second-hand]`.
- **With depth.** Paired measurements at two depths give the gradient
  `[derived from measured, second-hand]`:

| Measurement | Near | Far | Gradient | At 1.0 m/s to 1.5 m/s |
|---|---|---|---|---|
| Mir and White, 0.5 MHz, 1.8 m to 13.7 m | 55 dB | 64 dB | 0.76 dB/m | 0.76 to 1.13 dB/s |
| Mir and White, 10 MHz | 25 dB | 40 dB | 1.26 dB/m | 1.26 to 1.89 dB/s |
| Mir and White, 70 MHz | 5 dB | 16 dB | 0.92 dB/m | 0.92 to 1.39 dB/s |
| Mir and White, 500 MHz | 8 dB | 30 dB | 1.85 dB/m | 1.85 to 2.77 dB/s |
| Smith office, 1.0 MHz, 1 m to 5 m | 28 dB | 43 dB | 3.75 dB/m | 3.75 to 5.62 dB/s |
| Smith office, 90 MHz | 0 dB | 2 dB | 0.50 dB/m | 0.50 to 0.75 dB/s |
| Smith office, 500 MHz | 3 dB | 14 dB | 2.75 dB/m | 2.75 to 4.12 dB/s |

  Two depths support only a straight line; the true shape between them is
  unknown.
- **Across a house.** A far-side room loses about 5 dB to 11 dB more than
  the front of the house `[derived from measured, 220 MHz to 756 MHz]`;
  over roughly 10 m of house depth that is 0.5 dB to 1.1 dB per metre
  `[review inference: the 10 m is this reviewer's assumed house depth, not
  from the source]`.
- **Walk-through records.** In the NIST report the plot for the ten-storey
  office at 162 MHz starts about 5 dB below the reference outside, falls to
  25 dB to 30 dB below it within about 50 samples of the marker for entering
  the building, and reaches the noise floor, 55 dB to 58 dB down, within
  about 100 samples as the carrier goes down to the basement; at 49.6 MHz
  the same walk falls about 60 dB in about 150 samples. In the apartment
  building at 162 MHz to 439 MHz the level falls 15 dB to 25 dB within about
  100 samples of entry, lies 25 dB to 45 dB down deeper inside with
  excursions to 55 dB to 70 dB, and recovers to within 10 dB of the
  reference near windows and exposed positions on each floor `[measured,
  read from plot]`. The report gives the sampling interval only as a range,
  0.5 s to 7 s over the whole campaign, so these ramps took between 50 s and
  700 s `[derived bound]`. These walks have 2,500 to 3,800 samples; at 7 s
  per sample one walk would have lasted five to seven hours, at 0.5 s per
  sample 21 to 32 minutes, so the short interval is the likely one and the
  ramps took of the order of one minute `[review inference]`.

### 6.3 A description of the transition in time

Putting section 6.2 together, the change that a walker sees has three parts.
All three statements are `[review inference]` from the measured spatial
data; none is a measured time series at 145 MHz or 435 MHz.

1. **A step at the envelope.** Within about 1 m to 5 m of the doorway or
   window the room-average level changes by roughly the entry loss of that
   wall: a few decibels for a light house, 10 dB to 30 dB for a masonry or
   concrete wall or coated glass. At 1.0 m/s to 1.5 m/s that takes about
   0.7 s to 5 s `[derived]`. A doorway is itself an aperture, so the step is
   softened while the person is in line with it.
2. **A ramp with depth.** Going further in, the level keeps falling at
   about 0.5 dB to 4 dB per metre, that is 0.5 dB to 6 dB per second on
   foot, until the person stops or the signal is lost. In a large building
   the ramp continues for tens of seconds to minutes and reaches 40 dB to
   70 dB; in a house it ends after a few seconds at about 5 dB to 11 dB more
   than at the front.
3. **Fine fading on top**, described in section 7, which begins as soon as
   the person is among the reflections of the building.

Against the word durations in the brief, a step of 1.2 s occupies 24 % of a
5 s word, 6 % of a 20 s word, 1 % of a 123 s word and 0.1 % of a 1,024 s
word; a 4 s transition occupies 80 %, 20 %, 3 % and 0.4 % `[derived]`. For
the longer words the transition is, in effect, instantaneous, and what
matters is on which side of it each part of the message falls.

### 6.4 How long the indoor state lasts

No source in this review measures how long a person stays indoors during a
transmission; that is a matter of behaviour, not of propagation. The
physical evidence says only that the loss persists for as long as the
terminal stays where it is, and that inside an empty building it is steady
to a fraction of a decibel (section 9). The indoor state can therefore cover
any fraction of a message, from none to all of it, and it has no period.

## 7 Fine fading while walking indoors

### 7.1 Depth and spacing

- Recommendation ITU-R P.1406-2 states of multipath in the mobile
  environment: "Fades of 30 dB or more below the mean level are common."
  It adds that the minima are at least half a wavelength apart
  `[standard]`.
- Turkmani and de Toledo state that fades of 40 dB or more below the mean
  are not uncommon, with successive minima about every half wavelength, and
  report that the small-scale variation inside buildings was Rayleigh
  distributed at 1,800 MHz `[measured for the distribution; the 40 dB
  statement is the authors' summary of earlier work]`.
- In the United Kingdom house at 88 MHz, a record taken while exploring one
  room shows a typical level of about 70 dBµV to 75 dBµV with minima at
  about 45 dBµV to 55 dBµV and one near 33 dBµV, that is nulls 20 dB to
  40 dB below the typical level `[measured, read from plot]`. The standard
  deviation was 5.5 dB inside and 1.8 dB outside `[measured]`. This is the
  nearest record to 145 MHz that was found.
- At 0.7 GHz to 1.8 GHz the crest-to-trough spacing was 0.35 m to 0.45 m
  regardless of frequency, with up to 30 dB between crest and trough
  `[measured, Vogel and Torrence]`.

The last item does not scale with wavelength, which the half-wavelength rule
would require: half a wavelength is 0.21 m at 700 MHz and 0.08 m at
1,800 MHz. The authors' receiving antenna had a 90° beam, which limits the
directions from which reflections are received and lengthens the pattern.
For an omnidirectional antenna at 145 MHz and 435 MHz the half-wavelength
rule is the better guide `[review inference]`.

### 7.2 Converted to time on foot

| Frequency | Half wavelength | At 1.0 m/s | At 1.25 m/s | At 1.5 m/s |
|---|---|---|---|---|
| 7 MHz | 21.4 m | 21.4 s | 17.1 s | 14.3 s |
| 14 MHz | 10.7 m | 10.7 s | 8.6 s | 7.1 s |
| 28 MHz | 5.35 m | 5.4 s | 4.3 s | 3.6 s |
| 145.865 MHz | 1.03 m | 1.03 s | 0.82 s | 0.69 s |
| 435.640 MHz | 0.344 m | 0.34 s | 0.28 s | 0.23 s |

All values `[derived]`. At 145 MHz successive minima arrive roughly once a
second; at 435 MHz three or four times a second.

### 7.3 How long each fade lasts: a model, not a measurement

If the indoor field is taken as Rayleigh with scattering from all
directions (the classical model of Clarke and Jakes), the fraction of time
below a level, the number of fades and their mean duration follow from the
speed and the wavelength. The assumption is supported by measurement at
900 MHz and 1,800 MHz; at 145 MHz, where a room is only two or three
wavelengths across, and at HF, where it is a fraction of one, it is an
assumption of this review. All values in this table are `[modelled]`.

| Frequency, speed | Depth below the root-mean-square level | Time below | Fades per minute | Mean fade | Mean gap |
|---|---|---|---|---|---|
| 145.865 MHz, 1.0 m/s | 10 dB | 9.5 % | 21 | 0.27 s | 2.6 s |
| 145.865 MHz, 1.0 m/s | 20 dB | 1.0 % | 7.2 | 0.082 s | 8.2 s |
| 145.865 MHz, 1.0 m/s | 30 dB | 0.1 % | 2.3 | 0.026 s | 26 s |
| 145.865 MHz, 1.5 m/s | 10 dB | 9.5 % | 31 | 0.18 s | 1.7 s |
| 145.865 MHz, 1.5 m/s | 20 dB | 1.0 % | 11 | 0.055 s | 5.5 s |
| 435.640 MHz, 1.0 m/s | 10 dB | 9.5 % | 63 | 0.091 s | 0.9 s |
| 435.640 MHz, 1.0 m/s | 20 dB | 1.0 % | 22 | 0.028 s | 2.7 s |
| 435.640 MHz, 1.5 m/s | 10 dB | 9.5 % | 94 | 0.061 s | 0.6 s |
| 435.640 MHz, 1.5 m/s | 20 dB | 1.0 % | 32 | 0.018 s | 1.8 s |
| 14 MHz, 1.0 m/s | 10 dB | 9.5 % | 2.0 | 2.8 s | 27 s |

The table gives only mean durations. The distribution of durations about
the mean was not computed, and no measured distribution of fade duration
for a walker at VHF or UHF was found. Against the tone durations in the
brief, a mean 10 dB fade at 145.865 MHz and 1.0 m/s (0.27 s) spans 17 tones
of 16 ms, 3.4 tones of 80 ms, 0.85 of a 0.32 s tone and 0.21 of a 1.28 s
tone; at 435.640 MHz (0.091 s) it spans 5.7, 1.1, 0.29 and 0.07 `[derived]`.
When the walker stops, the fading stops with it: a person standing still in
a null stays in it (section 9).

## 8 The human body and how the radio is carried

### 8.1 Loss by carrying position

| Source and conditions | Frequency | Value | Label |
|---|---|---|---|
| P.1406-2 Figure 2, portable transceiver, median body loss, waist level | about 150 MHz | about 19 dB | `[standard, read from plot]` |
| same | about 450 MHz | about 13 dB | `[standard, read from plot]` |
| same | about 800 MHz and 900 MHz | about 14 dB and 15 dB | `[standard, read from plot]` |
| same, head level | about 150 MHz | about 10 dB | `[standard, read from plot]` |
| same, head level | about 450 MHz | about 4.5 dB | `[standard, read from plot]` |
| same, head level | about 800 MHz and 900 MHz | about 8.5 dB and 10 dB | `[standard, read from plot]` |
| P.1406-2 Table 2, gain of a pager's built-in antenna worn on the hip | 160, 460, 930 MHz | −25, −22, −19 dB | `[standard]` |
| P.1238-13 section 9, dipole terminal held at the waist, relative to several wavelengths from the body | 900 MHz | 4 dB to 7 dB | `[standard, citing measurement]` |
| same, held against the head | 900 MHz | 1 dB to 2 dB | `[standard, citing measurement]` |
| King 1973, measured patterns of antennas on a person: lowering the antenna from shoulder to waist | 160 MHz | 10 dB to 20 dB less gain (the plotted waist pattern lies about 15 dB to 22 dB below the shoulder pattern) | `[measured]`, plot value read by this reviewer |
| same: a multi-turn loop on the shoulder against a 150 mm helical whip, average over azimuth | 160 MHz | loop better by 3.8 dB | `[measured]` |
| King and Yowell 1973, survey: small inconspicuous antennas | VHF and UHF | 5 dB to 15 dB lost in the antenna plus a further 10 dB to 30 dB in nulls caused by the body | `[measured, second-hand, survey of earlier work]` |
| same: about 5,000 portable transmissions by a city police force, face level against belt level | 450 MHz | 3 dB difference | `[measured, second-hand]` |
| same: a manufacturer's quarter-wave portable at face level, relative to a quarter-wave vehicle antenna | 450 MHz | 2 dB down toward the front, 12 dB down toward the rear | `[measured, second-hand]` |
| same: at belt level | 450 MHz | a further 4 dB to 5 dB down toward the front; 2 dB to 17 dB below the reference depending on direction and position | `[measured, second-hand]` |
| same: peak gain of a short whip (0.1 wavelength) at the side of the body | 153 MHz | about −15 dB to −17 dB | `[measured, second-hand, read from plot]` |

Recommendation P.1406-2 says that its Figure 2 rests on a detailed study of
portable transceivers at four commonly used frequencies. That matches the
study by Hill and Kneisel (1991) of the 150, 450, 800 and 900 MHz bands at
head level, with a shoulder speaker-microphone antenna, in belt and swivel
cases and inside a vehicle `[review inference; the Recommendation does not
name its source]`. Only the abstract of that paper was read, so its own
figures, including its in-vehicle values, are not reported here.

The values are not all the same quantity. The P.1406 figure and the King and
Yowell values include the inefficiency of a short antenna on a small radio;
the P.1238 value is the change caused by the body alone for a dipole. That
is why 900 MHz appears as about 15 dB at the waist in one `[standard, read
from plot]` and 4 dB to 7 dB in the other `[standard, citing measurement]`
(section 17.6).

### 8.2 Direction: the body as a shield

A radio worn or held close to the body has a heart-shaped pattern: strongest
on the side where the radio is, weakest through the body. At 450 MHz the
front-to-back difference at face level was 10 dB `[measured, second-hand,
derived from the 2 dB and 12 dB figures above]`. At 500 MHz to 2,400 MHz a
user facing the transmitter received up to 20 dB more than one facing away,
with the receiver in the hand, in a trouser pocket or in a backpack; under
trees the difference was 6 dB to 8 dB and in brush 3 dB to 7 dB, and a user
facing the transmitter sometimes received up to 4.4 dB more than a reference
receiver on a tripod `[measured, Shi et al.]`. No measured pattern at
145 MHz for a handheld radio was obtained beyond the 153 MHz and 160 MHz
items above.

### 8.3 Posture and movement

- At 160 MHz, repeated patterns of the same body-mounted antenna agreed
  within 2 dB in the maxima and differed by 7 dB to 10 dB in the minima
  because of movement of the head and arms `[measured, King 1973]`.
- A backpack antenna for 250 MHz to 300 MHz was omnidirectional within
  2.5 dB on a standing person; when the person bent over, the gain ranged
  from −28 dB to +1 dB `[measured, second-hand, King and Yowell 1973]`.
- A short whip held within about 75 mm of a metal wall detuned to a standing
  wave ratio near 19:1 `[measured, King 1973, 160 MHz]`.
- No measurement of fading caused by gait (the swing of an arm holding the
  radio, or of the body past a belt-worn radio) at VHF or UHF was found by
  the one search aimed at it.

### 8.4 Tilt and polarisation

P.1406-2 gives the cross-polar discrimination of the land-mobile channel as
5 dB to 8 dB in urban and residential areas at 900 MHz and more than 10 dB
in open areas, rising to about 18 dB at 35 MHz, lognormally distributed with
about 15 dB between the 10 % and 90 % points from 30 MHz to 1,000 MHz, and
notes that a linearly polarised antenna receiving a circularly polarised
wave loses 3 dB `[standard]`. A tilted handheld whip therefore loses up to
the discrimination figure against a vertically polarised terrestrial source
in the open and less among reflections, and loses 3 dB against a circularly
polarised satellite whatever its tilt, before any change of polarisation on
the way `[review inference]`.

### 8.5 The body at HF

No measurement of body loss for a handheld or body-worn radio at HF was
found, and none was searched for specifically. At HF a person is a small
fraction of a wavelength tall, so the shielding picture of section 8.2 does
not apply `[review inference]`.

### 8.6 Time structure of body effects

The carrying offset is constant while the posture is constant. A change of
heading changes the level by up to 10 dB to 20 dB and lasts until the person
turns again; nothing in the sources limits that duration. Movements of head
and arms change the level by several decibels in the minima of the pattern,
at the rhythm of the movement. For ordinary walking that is roughly one to
two cycles per second `[review inference; no walking cadence was sourced in
this review]`. Bending or crouching over the radio is the worst single
movement recorded, at up to 28 dB.

## 9 A stationary indoor terminal while people move

### 9.1 Depth

| Source and conditions | Frequency | Value | Label |
|---|---|---|---|
| Vogel, Torrence and Lin 1995: fixed receiver and tower transmitter, light wind, buildings not busy | 1,618 MHz and 2,492 MHz | standard deviation in time below 0.2 dB in the example and below 0.5 dB on average, against about 6.5 dB over positions | `[measured]` |
| Vogel and Torrence 1991: people moving near the antenna but outside the direct path | 0.7 GHz to 1.8 GHz | less than 0.5 dB | `[measured, abstract page]` |
| same: a person standing in the direct path | 0.7 GHz to 1.8 GHz | 6 dB to 10 dB | `[measured, abstract page]` |
| P.1238-13 section 9: a person moving into a line-of-sight path | 1.7 GHz | 6 dB to 8 dB, with a marked fall in the Rician factor | `[standard, citing measurement]` |
| same: without a line of sight, people moving near the antennas | not stated | no significant effect | `[standard, citing measurement]` |
| Bultitude 1987 (second-hand, Ganesh and Pahlavan 1993): indoor link, the periods with local movement separated from the periods without | not stated in the passage read (the citing paper's own measurements are at 910 MHz) | fading range about 15 dB on average with occasional nulls deeper than 25 dB; the channel was statistically stationary for at least 3.4 s | `[measured, second-hand]` |
| Rappaport (second-hand, same source): factory during working hours, 100 s record | not stated in the passage read | fading range about 10 dB; Rician | `[measured, second-hand]` |

The first group and the Bultitude result do not contradict each other. The
first was taken in quiet buildings and separates people near the path from
people in it; the second describes the periods in which there was movement
close to the link (section 17.8). Vogel, Torrence and Lin conclude that, for
margins below about 15 dB, variation in time is variation in space turned
into time, mainly by the user's own movement and secondarily by the
satellite's.

### 9.2 Duration and rate

P.1238-13 describes the fading of fixed indoor links as bursty and not
statistically stationary, caused either by disturbance of the reflections
around the link or by people passing through it `[standard]`. Its numbers
for duration are at much higher frequencies: at 37 GHz, a mean of 0.11 s
(standard deviation 0.47 s) at 10 dB depth and 0.05 s (0.15 s) at 15 dB,
lognormally distributed; at 70 GHz, means of 0.52 s, 0.25 s and 0.09 s at
10 dB, 20 dB and 30 dB for people walking at a mean 0.74 m/s with an assumed
body thickness of 0.3 m `[standard, citing measurement]`. It gives the mean
number of shadowing events per hour in an office as 260 times the number of
people per square metre, for 0.05 to 0.08 people per square metre, that is
13 to 21 events per hour; and 180 to 280 per hour in an exhibition-hall
passage with 0.09 to 0.13 people per square metre `[standard, citing
measurement; the 13 to 21 is derived]`.

A study aimed exactly at this question (Hashemi and others 1994: an office
at 1,100 MHz, antenna separations of 5 m to 30 m, 192 one-minute records
with none to four people walking around one or both antennas, reporting
amplitude distributions, level-crossing rates, fade durations and spectral
widths) was found only as an abstract; the conditions just listed are from
that abstract `[measured, abstract only]` and its results were not
obtained.

### 9.3 What carries over to 145 MHz and 435 MHz

Nothing here was measured below 700 MHz. A person is 0.3 m to 0.45 m wide.
The first Fresnel zone, the region around the direct path that carries most
of the energy, has a radius of 0.29 m at 1.7 GHz, 0.57 m at 435.640 MHz and
0.99 m at 145.865 MHz for a person 0.5 m from the antenna on a 10 m path,
and 0.66 m, 1.31 m and 2.27 m at mid-path `[derived]`. At 1.7 GHz a body
fills the zone; at 145 MHz it covers a fraction of it. A person crossing the
path at some distance should therefore cause less than the measured 6 dB to
10 dB at 435 MHz and less again at 145 MHz, and the crossing should last
longer because the zone is wider `[review inference, not measured]`. A
person right beside the antenna is a different case: at 145 MHz a body is
close to one wavelength tall and acts as part of the antenna, as the 160 MHz
patterns of section 8 show `[review inference]`.

## 10 Man-made noise indoors

### 10.1 The outdoor reference

Recommendation ITU-R P.372 gives the median man-made noise outdoors as an
external noise figure in decibels above thermal noise, Fam = c − d log f
with f in MHz, for 0.3 MHz to 250 MHz. In the 2016 edition (P.372-13), c and
d are 76.8 and 27.7 for city, 72.5 and 27.7 for residential, 67.2 and 27.7
for rural and 53.6 and 28.6 for quiet rural sites, with galactic noise at
52.0 and 23.0 `[standard]`. The edition in force (P.372-18, September 2026)
could not be opened.

| Frequency | City | Residential | Rural | Quiet rural | Galactic |
|---|---|---|---|---|---|
| 7 MHz | 53.4 | 49.1 | 43.8 | 29.4 | 32.6 |
| 14 MHz | 45.1 | 40.8 | 35.5 | 20.8 | 25.6 |
| 28 MHz | 36.7 | 32.4 | 27.1 | 12.2 | 18.7 |
| 145.865 MHz | 16.9 | 12.6 | 7.3 | below galactic | 2.2 |

Values in decibels above thermal noise `[standard, evaluated]`. The formula
does not reach 435 MHz. The decile deviations in time are 11.0 dB upward and
6.7 dB downward for city, 10.6 dB and 5.3 dB for residential and 9.2 dB and
4.6 dB for rural sites, and in location 8.4 dB, 5.8 dB and 6.8 dB
`[standard]`. A footnote says that these values describe only the Gaussian
part and that man-made noise often has an impulsive part.

Later outdoor measurements in the same Recommendation give medians for city,
residential and rural sites of 12, 8 and 6 dB at 140 MHz and 6, 4 and 3 dB
at 425 MHz (Europe, 2006 to 2007), and 13.0 and 9.1 dB at 163 MHz for city
and residential sites (Japan, 2009 to 2011) `[measured]`. Outdoor HF
measurements in Germany with a vertical dipole 8 m to 10 m above ground gave
medians for city, residential and rural sites of 53.6, 49.9 and 49.5 dB at
5 MHz, 47.2, 44.7 and 43.4 dB at 12 MHz and 35.2, 27.1 and 25.3 dB at
20 MHz, described as preliminary with an uncertainty of 5 dB `[measured,
Report ITU-R SM.2155]`.

### 10.2 Indoors

| Source and conditions | Frequency | Indoor value | Compared with outdoors | Label |
|---|---|---|---|---|
| P.372-13 Table 5, Europe, city | 210 MHz | 14 dB (upper decile +3, lower −2) | outdoor 16 dB: indoor 2 dB lower | `[measured]` |
| same, residential | 210 MHz | 5 dB (+3, −1) | outdoor 8 dB: 3 dB lower | `[measured]` |
| same, city | 425 MHz | 16 dB (+4, −1) | outdoor 6 dB: 10 dB higher | `[measured]` |
| same, residential | 425 MHz | 3 dB (+1, −1) | outdoor 4 dB: 1 dB lower | `[measured]` |
| Leferink and others 2010, semi-enclosed living and working environments, mostly industrial, some measured at less than 2 m from sources | broad range | 20 dB to more than 40 dB above the P.372 curves; about 40 dB lower during a lunch break | higher | `[measured, limited data]` |
| One operator, battery spectrum analyser and wire loop in apartments, houses and an office | 88 MHz to 108 MHz | up to 20 dB to 30 dB above the level in the car park or on the pavement outside; described as a rough estimate | higher | `[operator report]` |

The first source shows the indoor level a little below the outdoor level in
three cases out of four; the building attenuates outdoor noise as it
attenuates the signal. The second and third show the opposite when sources
inside the building dominate. Leferink and others note that almost no data
exist for semi-enclosed environments and that modern noise is mostly
impulsive. No measurement of indoor noise at HF or at 145 MHz was found in
a source that could be opened; the search listing reports that the edition
of P.372 in force has a section on indoor man-made noise and refers to
Recommendation ITU-R SM.2093 for the method, and neither was read.

### 10.3 What a rise in noise does to the signal-to-noise ratio

When external noise dominates the receiver's own noise, a rise in external
noise lowers the signal-to-noise ratio by the same number of decibels. At
14 MHz in a residential area (40.8 dB) this holds for any receiver. At
145.865 MHz in a residential area (12.6 dB), a 10 dB rise costs 9.9 dB with
a 2 dB receiver noise figure and 8.5 dB with a 10 dB one; at 425 MHz in a
residential area (4 dB), a 10 dB rise costs 9.2 dB, 7.7 dB and 4.7 dB for
noise figures of 2 dB, 5 dB and 10 dB, and a 40 dB rise costs 39.1 dB to
33.4 dB `[derived]`.

### 10.4 Time structure of indoor noise

The sources give little. P.372's decile deviations describe hour-to-hour
change outdoors. Report SM.2155 defines impulsive noise by burst level,
burst length, repetition time and the fraction of time occupied, and its
worked examples show a dominant source repeating every 20 ms and total burst
times of 0.63 % and 10.49 % of the measurement `[measured, examples in a
methods report, outdoor HF]`. The 40 dB fall at lunchtime in an industrial
site shows that indoor noise follows human activity on a scale of hours
`[measured, limited data]`. Nothing was found on how quickly the noise
changes for a person walking past indoor sources.

## 11 Decibels lost and for how long

### 11.1 Entry loss by band and severity

"Moderate" is a house or small building of ordinary construction, in a room
facing the source or near a window. "Severe" is the ground floor or a
far-side room of a large masonry or concrete building, or a house with foil
or coated glass. "Worst" is the deep interior, basement or garage of a large
concrete and steel building, or a metal structure. "No measurement found"
means that the searches run for this review found none, not that none
exists.

| Band, case | Decibels lost (room median; spread) | Label and source | For how long |
|---|---|---|---|
| HF, moderate | 7 dB at 7 MHz and 17 dB at 30 MHz in one house; 6.8 dB (standard deviation 2.5 dB) at 7.04 MHz beside a glass door. Spread over houses and positions: no measurement found | `[measured, second-hand, single points]` Smith 1978; `[operator report]`. Model: 11 dB to 16 dB `[modelled]` NTIA | While the terminal is indoors. Envelope step in about 1 s to 5 s on foot `[review inference]` |
| HF, severe | 15 dB to 27 dB at 10 MHz to 35 MHz, 1.8 m inside a steel or concrete building (standard deviation 6 dB to 9 dB); median 24 dB, 44 dB at the 90 % point, on main floors at 35 MHz | `[measured, second-hand]` Mir and White 1974; `[measured, second-hand, read from plot]` Rice 1959 | While indoors |
| HF, worst | 34 dB at 35 MHz and 40 dB at 10 MHz, 13.7 m inside; 52 dB to 64 dB below 2 MHz. At 49.6 MHz walk medians up to 68.6 dB | `[measured, second-hand]` Mir and White 1974; `[measured]` NIST TN 1545 at 50 MHz, not HF | While indoors; ramp of 0.8 dB to 1.9 dB per second at 0.5 MHz and 10 MHz, 3.8 dB to 6 dB per second at 1.0 MHz to 1.5 MHz in an office `[derived]` |
| 145 MHz, moderate | 5 dB to 10 dB median, standard deviation 3 dB to 6 dB. Measured at 180 MHz, 217 MHz and 220 MHz to 223 MHz and at 88 MHz, not at 145 MHz | `[measured]` P.2346-1 sections 2 and 6; `[measured, second-hand]` Snider 1965. Placing 145 MHz in this range is `[review inference]`. Model: 14.1 dB median, 5.9 dB to 23.0 dB between the 10 % and 90 % points `[standard]` P.2109-2 | While indoors. Envelope step in about 1 s to 5 s; about 5 dB to 11 dB more toward the far side over a few seconds `[review inference]` |
| 145 MHz, severe | 22 dB median and 38 dB at the 90 % point on main floors of large buildings at 150 MHz; 26 dB to 28 dB median (standard deviation 10 dB) through an apartment building at 162 MHz; 12 dB to 17.5 dB in a foil-and-coated-glass house at 88 MHz | `[measured, second-hand, read from plot]` Rice 1959; `[measured]` NIST TN 1545; `[measured, read from plot]` P.2346-1 section 6. Model: 37.5 dB median `[standard]` P.2109-2 thermally efficient | While indoors; ramp of the order of 1 dB per second on entry `[review inference]` |
| 145 MHz, worst | 58 dB to 73 dB walk medians in offices, a convention centre and a laboratory at 154 MHz to 162 MHz, limited by the receiver noise floor | `[measured]` NIST TN 1545; lower bounds; relative to a line-of-sight reference, including distance | While indoors; reached about a minute after entry in the plotted walks `[review inference]` |
| 435 MHz, moderate | 5 dB to 9 dB median, standard deviation about 5 dB. Measured at 460 MHz to 500 MHz, 588 MHz, 698 MHz, 756 MHz and at several unstated frequencies in the UHF band, not at 435 MHz | `[measured]` P.2346-1 section 2; `[measured, second-hand]` Mir and White 1974, Smith 1978. Placing 435 MHz in this range is `[review inference]`. Model: 13.9 dB median, 5.7 dB to 23.8 dB `[standard]` P.2109-2 | While indoors. Envelope step in about 1 s to 5 s `[review inference]` |
| 435 MHz, severe | 27 dB to 47 dB walk medians (standard deviation 11 dB to 14 dB) in apartment, hotel and office buildings at 439 MHz to 449 MHz; mean 30 dB (standard deviation 8 dB) inside buildings at 460 MHz; 30 dB (10 dB) 13.7 m inside at 500 MHz | `[measured]` NIST TN 1545; `[measured]` P.2346-1 section 8; `[measured, second-hand]` Mir and White 1974. Model: 32.7 dB median `[standard]` P.2109-2 thermally efficient | While indoors; ramp of 1.9 dB to 4.1 dB per second at 500 MHz `[derived]` |
| 435 MHz, worst | 53 dB to 59 dB walk medians in an office with garage, a mall and a convention centre at 448 MHz | `[measured]` NIST TN 1545; lower bounds; relative to a line-of-sight reference | While indoors |

### 11.2 The other losses and their timing

| Effect | Moderate | Severe | Worst | Timing |
|---|---|---|---|---|
| Fine fading while walking indoors | 5.5 dB standard deviation within a room `[measured, 88 MHz]` | nulls of 20 dB to 30 dB `[measured, read from plot, 88 MHz; standard, P.1406]` | nulls of 40 dB `[measured, read from plot, 88 MHz; authors' statement, 1,800 MHz]` | A minimum every 0.7 s to 1.0 s at 145 MHz and every 0.23 s to 0.34 s at 435 MHz; every 3.6 s to 21 s at 28 MHz to 7 MHz `[derived]`. Mean fade at 10 dB depth 0.18 s to 0.27 s at 145 MHz, 0.06 s to 0.09 s at 435 MHz `[modelled]`. Stops when the walker stops |
| Carrying position, near 150 MHz | about 10 dB at head level `[standard, read from plot]` | about 19 dB at the waist `[standard, read from plot]`; 10 dB to 20 dB from shoulder to waist `[measured, 160 MHz]` | −25 dB antenna gain for a pager on the hip `[standard]`; down to −28 dB when bending over a backpack antenna `[measured, second-hand, 250 MHz to 300 MHz]` | Constant while the posture holds; changes with heading and movement |
| Carrying position, near 450 MHz | about 4.5 dB at head level `[standard, read from plot]` | about 13 dB at the waist `[standard, read from plot]`; 10 dB front to back `[measured, second-hand]` | −22 dB for a pager on the hip `[standard]`; up to 20 dB between facing toward and away `[measured, 500 MHz]` | As above |
| Carrying position, HF | no measurement found | no measurement found | no measurement found | not applicable |
| People moving near a stationary indoor terminal | less than 0.5 dB `[measured, 0.7 GHz to 2.5 GHz]` | 6 dB to 10 dB with a person in the path `[measured, 0.7 GHz to 1.8 GHz]` | about 15 dB range with nulls deeper than 25 dB during movement close to the link `[measured, second-hand, frequency not stated in the passage read]` | Bursty; 13 to 21 crossings per hour in an office `[derived from standard]`; no duration measured below 37 GHz. At 145 MHz and 435 MHz: no measurement found |
| Rise of noise indoors | 1 dB to 3 dB lower than outdoors `[measured, 210 MHz and 425 MHz]` | 10 dB higher `[measured, 425 MHz, city]` | 20 dB to more than 40 dB higher `[measured, limited data, mostly industrial]` | Follows activity over hours `[measured, limited data]`; one outdoor HF example shows bursts repeating every 20 ms `[measured]`. At HF and 145 MHz indoors: no measurement found in a source opened |

### 11.3 Which figures are at the frequency and geometry in question

**Measured at or within about 10 % of the frequency, terrestrial source,
large buildings:** Rice at 150 MHz; NIST at 154 MHz to 162 MHz and at
439 MHz to 449 MHz; Stockholm at 460 MHz; Mir and White at 140 MHz and
470 MHz. **Measured at or near the frequency for the body:** King at
153 MHz and 160 MHz; the 450 MHz police and manufacturer data; P.1406
Figure 2 near 150 MHz and 450 MHz (a standard's curve based on a study).

**Measured at neighbouring frequencies and placed at 145 MHz or 435 MHz by
this review:** every figure for houses (88, 180, 217, 220 to 223, 500, 588,
698 and 756 MHz and the UHF television band). The measured medians vary by
only a few decibels across 88 MHz to 756 MHz with no consistent slope, which
is the basis for placing 145 MHz and 435 MHz in the same range `[review
inference]`.

**Not measured at these frequencies, and not scaled:** every figure for a
satellite or elevated source (500 MHz and above); the fine spatial scales of
Vogel and Torrence (0.5 GHz to 3 GHz); the effect of people moving (0.7 GHz
and above); the detector delays from satellite navigation (1.575 GHz); the
noise indoors (210 MHz and 425 MHz only).

**Derived or modelled:** every time in seconds; the Rayleigh fade
statistics; the depth gradients in decibels per second; the P.2109, P.2040
and NTIA values; every percentage "beyond a margin".

**HF:** the measured figures are second-hand, from one house (single
points), five telephone exchanges and one office, plus one operator's
comparison. The 50 MHz NIST data are the nearest large modern set and are
not HF.

## 12 What the evidence favours and rules out

Everything in this section is `[review inference]`. It is not a design; it
states what any design would have to be consistent with, on the evidence
above and within its limits.

1. **The indoor part of a message is a level shift of arbitrary length, not
   a short burst.** It begins or ends at a moment unrelated to the message,
   it changes within seconds, and it then persists. It can lie over the
   first part, the last part or all of a message. Nothing in the evidence
   gives it a period or a typical duration.
2. **Its depth spans the whole range from "inside the margin" to "total
   loss".** For houses of ordinary construction the measured medians (5 dB
   to 10 dB) and spreads (3 dB to 6 dB) put roughly 9 % to 15 % of positions
   beyond a 13 dB reserve and 34 % to 40 % beyond 10 dB `[derived, assuming
   a normal distribution in decibels]`. For large buildings every measured
   walk median exceeds 13 dB and most exceed 30 dB. So the same event is a
   moderate attenuation in one building and an erasure in another, and the
   operator cannot know which in advance.
3. **Energy arithmetic sets the scale of what a reserve could cover.** If a
   loss far deeper than the reserve covers a fraction p of a word, the
   energy left is 10 log10(1 − p): half the word costs 3.0 dB, three
   quarters 6.0 dB, 90 % costs 10 dB and 95 % costs 13 dB `[derived]`. This
   is the user's own example restated, and it is only a statement about
   energy. Whether a given code and receiver recover a message from that
   energy is the subject of other reviews.
4. **The standard model's "traditional" median is not a worst case and not
   a typical house.** It sits above the measured house medians and far
   below the measured large-building values. A reserve sized to it would be
   generous for a timber house and useless in a concrete office.
5. **Loss indoors is not constant even at a fixed median.** A walker at
   145 MHz meets a null of 20 dB or more about once a second, lasting of the
   order of a tenth of a second; at 435 MHz three times as often and a third
   as long. These durations are comparable with the longer tones in the
   brief and much longer than the shortest. A person who stops in a null
   stays in it.
6. **Body and carrying effects are comparable in size with entry loss.** A
   radio moved from head height to the belt near 150 MHz loses about as much
   as walking into a house. These changes are tied to posture and heading
   and can last for the whole message.
7. **At HF the building matters less through its walls and more through its
   noise.** The measured signal loss in a house is modest at 7 MHz, but HF
   reception is limited by external noise, so any rise in noise indoors
   comes straight off the signal-to-noise ratio. The evidence on that rise
   is thin.
8. **What the evidence rules out:** treating the indoor–outdoor transition
   as a brief fade that a short interleaving span would bridge; treating
   entry loss at VHF as negligible; using one number for "indoors"; and
   assuming that a quiet frequency implies a quiet receiver indoors.

## 13 Sources and reading status

**ITU-R**

- Recommendation ITU-R P.2109-2, "Prediction of building entry loss",
  August 2023, in force. https://www.itu.int/rec/R-REC-P.2109/en —
  **opened** (full text).
- Report ITU-R P.2346-1, "Compilation of measurement data relating to
  building entry loss", 2016.
  https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-P.2346-1-2016-PDF-E.pdf —
  **opened** (sections 2, 5, 6, 8 and Annex 1; a superseded edition).
  Edition in force, P.2346-6 (2026): contents list read; body **not
  opened**.
- Recommendation ITU-R P.2040-4, "Effects of building materials and
  structures on radiowave propagation in the range of 1 MHz to 450 GHz",
  September 2025, in force. https://www.itu.int/rec/R-REC-P.2040/en —
  **opened** (material table and slab equations).
- Recommendation ITU-R P.1406-2, "Propagation effects relating to
  terrestrial land mobile and broadcasting services in the VHF and UHF
  bands", July 2015.
  https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.1406-2-201507-I!!PDF-E.pdf
  — **opened**.
- Recommendation ITU-R P.1238-13, "Propagation data and prediction methods
  for the planning of indoor radiocommunication systems and radio local
  area networks in the frequency range from 300 MHz to 450 GHz", September
  2025, in force.
  https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.1238-13-202509-I!!PDF-E.pdf
  — **opened** (section 9).
- Recommendation ITU-R P.372-13, "Radio noise", September 2016.
  https://www.itu.int/rec/R-REC-P.372/en — **opened** (a superseded
  edition). Edition in force, P.372-18 (September 2026): **not opened**.
- Report ITU-R SM.2155, "Man-made noise measurements in the HF range",
  September 2009.
  https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-SM.2155-2009-PDF-E.pdf —
  **opened** (definitions, examples, German results).

**Measurements and reviews opened**

- C. L. Holloway, W. F. Young, G. Koepke, K. A. Remley, D. Camell and
  Y. Becquet, "Attenuation of Radio Wave Signals Coupled Into Twelve Large
  Building Structures", NIST Technical Note 1545, August 2008.
  https://www.nist.gov/publications/attenuation-radio-wave-signals-coupled-twelve-large-building-structures
  — **opened** (text, summary tables, several walk-through plots).
- D. T. Kobayashi and G. Patrick, "Preliminary Building Attenuation Model",
  NTIA Technical Memorandum 92-155, May 1992.
  https://its.ntia.gov/publications/download/92-155.pdf — **opened**
  (scanned text and page images).
- J. Goldhirsh and W. J. Vogel, "Handbook of Propagation Effects for
  Vehicular and Personal Mobile Satellite Systems", Johns Hopkins University
  Applied Physics Laboratory A2A-98-U-0-021 and University of Texas
  EERL-98-12A, December 1998, chapter 8.
  https://courses.ece.ubc.ca/571s/MobSatSysHandbook.pdf — **opened**.
- W. J. Vogel, G. W. Torrence and H. P. Lin, "Into Building Fading at L- and
  S-Band for Satellite PCS", NASA Propagation Experimenters Meeting
  (NAPEX XIX), 1995, NASA Technical Reports Server document 19960000455 —
  **opened**.
- W. J. Vogel and G. W. Torrence, conference paper on signal variability
  inside buildings, NAPEX XV, 1991, NASA Technical Reports Server document
  19940011574 — **abstract page only**. Their 1990 paper "Satellite Sound
  Broadcast Propagation Studies and Measurements" (document 19910002651) was
  opened and is a measurement plan without results.
- A. M. D. Turkmani and A. F. de Toledo, "Radio transmission at 1800 MHz
  into, and within, multistory buildings", IEE Proceedings I, volume 138,
  number 6, December 1991.
  https://www.lcs.poli.usp.br/~aftoledo/papers/paper03.pdf — **opened**.
- A. M. D. Turkmani and A. F. de Toledo, "Characterisation of Radio
  Transmissions Into and Within Buildings", conference paper, venue not
  identified on the copy read.
  https://www.lcs.poli.usp.br/~aftoledo/papers/paper09.pdf — **opened**
  (first page); no figure is taken from it.
- C. R. Anderson, "An In Situ Characterization of 1.7 GHz Building Entry
  Loss", United States National Committee of URSI National Radio Science
  Meeting, Boulder, January 2024.
  https://its.ntia.gov/publications/download/Anderson_InBuilding_URSI2024.pdf
  — **opened**.
- U.-C. Fiebig and eight others, "Channel modelling activities related to
  the satellite navigation channel in the SatNEx project", venue not
  identified on the copy read, about 2009.
  https://elib.dlr.de/58851/1/404883707.pdf — **opened** (the
  satellite-to-indoor section).
- H. E. King and C. O. Yowell, "Assessment of Technology Applicable to
  Body-Mounted Antennas", Aerospace Corporation report
  TOR-0073(3653-01)-1, March 1973.
  https://www.ojp.gov/pdffiles1/Digitization/18020NCJRS.pdf — **opened**
  (page images).
- H. E. King, "Investigation of Body-Mounted Antennas for Law Enforcement
  Application", Aerospace Corporation report TOR-0073(3653-01)-2, June 1973.
  https://www.ojp.gov/pdffiles1/Digitization/15606NCJRS.pdf — **opened**
  (page images).
- Y. Shi, E. Johnson, J. Wensowitch and J. Camp, "A Measurement Study of
  User-Induced Propagation Effects for UHF Frequency Bands", Southern
  Methodist University; venue not identified on the copy read (file dated
  October 2020). https://s2.smu.edu/~camp/pubs/user-induced-uhf.pdf —
  **opened** (abstract and introduction; the tables were not worked
  through).
- F. Leferink, F. Silva, J. Catrysse, S. Batterman, V. Beauvois and
  A. Roc'h, "Man-Made Noise in Our Living Environments", URSI Radio Science
  Bulletin number 334, September 2010, pages 49 to 57.
  https://orbi.uliege.be/bitstream/2268/78353/1/2010_URSI_RSB_334_Man-Made%20Noise%20in%20Our%20Living%20Environments.pdf
  — **opened**.
- R. Ganesh and K. Pahlavan, "Statistics of short time and spatial
  variations measured in wideband indoor radio channels", IEE Proceedings H,
  volume 140, number 4, August 1993. Copy at cwins.wpi.edu — **opened**
  (introduction only).
- Y. Zhu and others, "A Fast Indoor/Outdoor Transition Detection Algorithm
  Based on Machine Learning", Sensors, volume 19, number 4, article 786,
  2019. DOI 10.3390/s19040786 (seen on the article page). — **opened**.
- S. Ruehrup, "On the use of GNSS for Automatic Detection of Attenuating
  Environments", arXiv:2007.14329, 2020. — **opened**.
- "Indoor HF antennas – does it make much difference?", SOTABEAMS blog,
  updated 5 May 2017.
  https://sotabeams.co.uk/blog/indoor-hf-antennas-does-it-make-much-difference
  — **opened**; an operator's account.
- S. Johnston, posting to the AMRadio mailing list on indoor noise in the
  FM broadcast band, 27 September 2009.
  https://www.mail-archive.com/amradio@mailman.qth.net/msg23791.html —
  **opened**; an operator's account.
- NIJ Standard-0205.02, "Mobile Antennas", United States National Institute
  of Justice. https://www.ojp.gov/pdffiles1/nij/228495.pdf — **opened**; a
  test standard for vehicle antennas with nothing on body, building or
  vehicle loss. Recorded so that it is not opened again for this purpose.

**Second-hand and abstract only**

- L. P. Rice, "Radio Transmission into Buildings at 35 and 150 mc", Bell
  System Technical Journal, volume 38, number 1, pages 197 to 210, 1959.
  DOI 10.1002/j.1538-7305.1959.tb01575.x (confirmed on the Crossref
  registry). — **second-hand** (NTIA TM 92-155, which reproduces its
  cumulative plot); the original page refused the fetch.
- P. I. Wells, "The attenuation of UHF radio signals by houses", IEEE
  Transactions on Vehicular Technology, volume 26, number 4, pages 358 to
  362, 1977. DOI 10.1109/t-vt.1977.23708 (Crossref). — **second-hand**
  (Goldhirsh and Vogel; P.2346-1).
- W. J. Vogel and G. W. Torrence, "Propagation measurements for satellite
  radio reception inside buildings", IEEE Transactions on Antennas and
  Propagation, volume 41, number 7, pages 954 to 961, 1993.
  DOI 10.1109/8.237628 (Crossref). — **second-hand** (Goldhirsh and Vogel,
  written by one of the same authors).
- W. J. Vogel and G. W. Torrence, 500 MHz to 3,000 MHz building
  measurements, 1995. — **second-hand** (Goldhirsh and Vogel).
- C. Hill and T. Kneisel, "Portable radio antenna performance in the 150,
  450, 800, and 900 MHz bands 'outside' and in-vehicle", IEEE Transactions
  on Vehicular Technology, volume 40, number 4, pages 750 to 756, 1991.
  DOI 10.1109/25.108386 (Crossref). — **abstract only**.
- H. Hashemi, M. McGuire, T. Vlasschaert and D. Tholl, "Measurements and
  modeling of temporal variations of the indoor radio propagation channel",
  IEEE Transactions on Vehicular Technology, volume 43, number 3, pages 733
  to 737, 1994. DOI 10.1109/25.312774 (Crossref). — **abstract only**.
- A. M. D. Turkmani, J. D. Parsons and D. G. Lewis, "Measurement of building
  penetration loss on radio signals at 441, 900 and 1400 MHz", Journal of
  the Institution of Electronic and Radio Engineers, volume 58, number 6
  supplement, pages S169 to S174, 1988. — **abstract only**, through a
  search listing with a garbled figure, and as reference 8 of Turkmani and
  de Toledo 1991.
- Mir and White 1974; A. A. Smith 1978 (IEEE Transactions on
  Electromagnetic Compatibility, volume 20, number 3, pages 411 to 418);
  Snider 1965; Walker 1983; Cox and others; Wells and Tryon; Allen and
  others 1992 — all **second-hand** (NTIA TM 92-155).
- Hoffman and Cox 1982 — **second-hand** (Goldhirsh and Vogel).
- R. J. C. Bultitude 1987 and T. S. Rappaport (factory measurements) —
  **second-hand** (Ganesh and Pahlavan 1993).

## 14 What this review does not establish

Figures repeated in sections 14 to 17 keep the labels given where they first
appear in sections 2 to 11.

1. It does not establish the distribution of entry loss into houses at
   145 MHz or 435 MHz. The house figures come from neighbouring frequencies
   and from a small number of campaigns in Germany and the United Kingdom.
2. It does not establish any entry loss from a satellite or elevated source
   at 145 MHz or 435 MHz, nor the dependence on elevation at those
   frequencies.
3. It does not establish the level against time for a person walking
   through a doorway. The time course in section 6 is inferred from
   measurements in space and from plots with an uncertain time base.
4. It does not establish a distribution of entry loss at HF. The HF figures
   are single points in one house, a few steel and concrete buildings, and
   one operator's comparison at one frequency.
5. It does not establish the distribution of fade durations for a walker
   indoors at VHF or UHF. Section 7.3 is the output of a standard model
   under an assumption that is supported only at 900 MHz and above.
6. It does not establish the effect of gait, or of people moving near a
   stationary terminal, at 145 MHz or 435 MHz.
7. It does not establish body loss at HF, or the loss inside a vehicle at
   any frequency.
8. It does not establish indoor noise levels at HF or at 145 MHz, nor the
   time structure of indoor impulsive noise at any frequency.
9. It does not establish how long, how often or at what point in a message
   a user is indoors. That is behaviour and was not searched.
10. It does not establish whether the measured losses apply to the
    polarisation, antenna and tilt of a particular handheld station.
11. It says nothing about how the modem performs under any of these
    conditions; nothing was run.
12. The NIST values are levels below a line-of-sight reference, not entry
    loss in the strict sense, and their largest values are limited by the
    instrument. They bound the severe and worst cases from below; they do
    not give a clean distribution of entry loss.

## 15 Searches not run

Fourteen searches were run: the satellite-to-indoor tower measurements; Rice
1959; indoor–outdoor transitions in satellite navigation; the Hill and
Kneisel body-loss study; indoor man-made noise; temporal variation indoors
(Hashemi, Bultitude); entry loss at VHF and UHF in houses; HF indoors; body
loss in land-mobile standards together with in-vehicle loss; the Turkmani
441 MHz study; the DLR satellite-to-indoor work; received level against
distance through a doorway; body-worn antenna patterns and gait at VHF and
UHF; and indoor HF noise. The following were not run.

1. Loss inside a vehicle at VHF and UHF as a search of its own (it was
   combined with another search, which returned nothing on it).
2. Off-body and wearable channel measurements near 400 MHz to 435 MHz
   (medical and short-range device bands), which are the most likely place
   to find fading caused by gait and by turning at UHF.
3. TETRA, ETSI and the land-mobile coverage bulletins as separate searches
   for tabulated body-loss allowances.
4. Efficiency of the short flexible antennas supplied with amateur handheld
   radios at 145 MHz and 435 MHz.
5. Operator reports of receiving amateur satellites from indoors or through
   a window.
6. Further HF indoor comparisons, and entry loss at 27 MHz to 50 MHz
   (citizens' band, low-band VHF, military low VHF).
7. Entry loss in Japanese, Korean or Scandinavian housing at VHF, and in
   steel-clad or metal-roofed houses.
8. Lifts, stairwells, tunnels and underground car parks as separate cases.
9. Walking speed distributions and time spent indoors.
10. The current Ofcom and ITU work on indoor noise beyond what one search
    returned.

## 16 Sources named but not opened

- Report ITU-R P.2346-6 (2026), in particular its sections on United Kingdom
  domestic buildings from 169 MHz to 60 GHz, entry loss at 47 MHz and
  65 MHz, traditional buildings below 80 MHz, and elevation dependence. The
  file exceeds the size the fetch tool accepts. This is the most important
  gap: those sections are the likeliest source of measured values close to
  145 MHz and below 80 MHz.
- Recommendation ITU-R P.372-18 (September 2026), in particular its section
  on indoor man-made noise, and Recommendation ITU-R SM.2093 on measuring
  it. Same reason.
- Hill and Kneisel 1991, Hashemi and others 1994, Turkmani, Parsons and
  Lewis 1988: abstracts only.
- The originals of Rice 1959, Wells 1977, Vogel and Torrence 1993, Mir and
  White 1974, Smith 1978, Snider 1965, Walker 1983, Hoffman and Cox 1982 and
  Bultitude 1987.
- T. Jost and others, satellite-to-indoor entry-loss model and wideband
  channel model, IEEE Transactions on Antennas and Propagation, 2013 and
  2014, and the DLR 2008 measurement data sets (L band and C band). Seen
  only in a search listing.
- R. Rudd, K. Craig and M. Ganley and co-authors, on problems of definition
  of building entry loss, 88 MHz to 5.8 GHz, 2014. Abstract seen in a
  search listing.
- Swiss Federal Office of Communications report on the effect of the human
  body on wireless-microphone transmission. The file exceeds the fetch
  limit.
- Ofcom, report on its long-term radio noise monitoring campaign. The fetch
  was refused. A search listing says it found negligible noise above
  400 MHz at three outdoor sites and noticeable indoor noise in all premises
  measured.
- NTIA 2011 report on wideband man-made noise at 112.5 MHz, 221.5 MHz and
  401 MHz; Norwegian Defence Research Establishment report 16-00869;
  Fockens, Zwamborn and Leferink on HF noise in the Netherlands; Report
  ITU-R SM.1753.
- United States Army Research Laboratory report on lower-VHF propagation
  indoors (the fetch was refused); a University of Oviedo conference paper
  on low-frequency indoor propagation (access denied).
- A University of Pisa survey of wearable VHF and UHF antennas, a Tampere
  University thesis on body-worn antennas, and a University of Surrey thesis
  on hand-portable antennas, all seen in one search listing.
- Dogan-Tusha and others on outdoor reception of indoor 6 GHz networks, and
  Houts and McDonough (NASA Glenn) on entry loss at 5 GHz to 32 GHz. Seen in
  a search listing; outside the frequency range of interest.

## 17 Contradictions and doubts

### 17.1 The standard model against the measurements

P.2109-2 gives a median of 14 dB at 145 MHz and 435 MHz for traditional
buildings on a horizontal path. Measured medians in houses at 88 MHz to
756 MHz are 5 dB to 10 dB; the Report's own planning table gives 9 dB to
11 dB; measured medians in large buildings are 20 dB to 70 dB. The model is
a single population average and matches neither group. The 2024 comparison
at 1.755 GHz found its two classes inadequate. A reader who takes the
model's "traditional" median as the indoor loss will be about 5 dB to 9 dB
pessimistic for a light house and optimistic by anything up to about 55 dB
for a large building.

### 17.2 Elevation

P.2109-2 adds 0.212 dB per degree. Wells measured no dependence in timber
houses, the United Kingdom balloon measurements a slight decrease in
domestic buildings, an office at 5 GHz an increase of about 0.4 dB per
degree, and a physical-optics calculation an increase. The existing
indoor-receiver table in `_ref/satellite/Astra-6.3/one-way-link-margin.md`
uses the model's term, so its high-elevation values (29.4 dB median at 90°
for a traditional building at 145.865 MHz) are larger than the house
measurements support and may be smaller than a concrete building would give.
That table is correctly labelled as theoretical; this is a doubt about the
model, not an error in the table.

### 17.3 The direction of the frequency trend

The NTIA review has the loss falling with frequency up to 60 MHz to 200 MHz
and nearly flat above. Turkmani and co-workers report the loss falling
slightly as frequency rises from 441 MHz to 1,800 MHz. Vogel and Torrence
report it rising from 6 dB to 12 dB between 750 MHz and 1,750 MHz, and Wells
a small rise from 860 MHz to 2,569 MHz. The United Kingdom house shows a
minimum near 700 MHz with more loss at 88 MHz, which its authors call an
anomaly of the house. The NIST medians show no consistent ordering between
50 MHz, 150 MHz and 450 MHz from building to building. No scaling law from
these data to 145 MHz, 435 MHz or HF can be defended, which is why this
review places figures by neighbouring measurements and does not scale.

### 17.4 A probable misprint in a secondary source

NTIA TM 92-155 tabulates the standard deviation of Rice's 150 MHz data as
22 dB. The plot it reproduces gives about 11.7 dB between the 10 % and 90 %
points, and 22 dB is the median. This review uses the value from the plot.
The original paper was not opened to settle it.

### 17.5 NIST values are not entry loss

The largest numbers in this review come from NIST TN 1545. They are relative
to a line-of-sight reference at a different distance, they include paths
through basements and garages, and several are limited by the noise floor.
They are the right evidence for "how much signal does a person lose by
walking deep into a large building" and the wrong evidence for "what does
one wall cost".

### 17.6 Body-loss figures that seem to disagree

At 900 MHz P.1406-2 shows about 15 dB at the waist and P.1238-13 gives 4 dB
to 7 dB. At 450 MHz the police survey found 3 dB between face and belt while
P.1406-2 shows about 8.5 dB between head and waist. The quantities differ:
one includes the efficiency of the radio's own antenna and is a median over
directions, another is the change for a dipole, another is an average over
real transmissions in which direction and posture varied. The pager figures
(−19 dB to −25 dB) are the gain of a very small built-in antenna and are not
comparable with a handheld radio with a whip. The source of the P.1406
figure was not opened, so its reference level is not confirmed.

### 17.7 Indoor noise: lower or higher than outdoors

The four indoor values in P.372-13 put the indoor level below the outdoor
level in three cases and 10 dB above it in one. Leferink and others, and one
operator, report 20 dB to 40 dB above. The difference is the distance to
indoor sources: a measurement well away from equipment sees mostly outdoor
noise attenuated by the building, a measurement a metre or two from a power
supply sees the supply. Both are true of the same room. In the other
direction, the German outdoor HF medians are mostly below the P.372 curves
at 20 MHz and above them at 12 MHz in rural sites, so the outdoor reference
itself is uncertain by several decibels.

### 17.8 Is an indoor channel steady or not?

Vogel and co-workers found variation below 0.5 dB in time; Bultitude found
about 15 dB with nulls deeper than 25 dB during periods of local movement.
The buildings differed in occupancy and the links in geometry. The first
result is at 0.7 GHz to 2.5 GHz; the frequency of the second was not stated
in the passage read.
For 145 MHz and 435 MHz the question is open.

### 17.9 "Sharp" or "smooth" transition

The satellite-navigation literature describes the indoor–outdoor transition
as gradual and detects it over several seconds. The wall-and-window scan
shows 10 dB to 30 dB within a metre or two. These are compatible: the first
describes many satellites at different angles sampled once a second, the
second one source and one wall. For a single source and a walker, the
envelope step is short compared with every word duration in the brief except
the shortest.

### 17.10 The spacing of indoor minima

P.1406-2 and Turkmani and de Toledo give about half a wavelength. Vogel and
Torrence measured 0.35 m to 0.45 m independent of frequency from 0.7 GHz to
1.8 GHz, which is two to five half-wavelengths. The directional receiving
antenna is the likely reason, but this was not confirmed in the original
paper. The timing in section 7 uses the half-wavelength rule and would be
several times slower if the Vogel and Torrence spacing applied.

### 17.11 Against the brief

The brief describes the first example as a sustained interruption across
most of a message. The evidence agrees that the indoor state is sustained
and of arbitrary length. It adds two qualifications. In an ordinary house
the indoor state is often an attenuation inside a 13 dB reserve, not an
interruption. And the same walk also changes the fine fading, the body
shielding and possibly the noise, so "walking outdoors from indoors" is
several simultaneous changes, of which the entry loss is only the most
persistent.

### 17.12 Doubts about this review's own readings

Values marked "read from plot" carry an uncertainty of 1 dB to 2 dB, and
the sample counts read from the NIST walk-through plots carry perhaps 20 %.
The transition distance of "one to two metres" at a wall was read from a
position scan reproduced in the handbook, not from the original paper. The
ten-metre house depth used in section 6.2 is an assumption. The Rayleigh
fade statistics assume scattering from all directions, which a room at
145 MHz may not provide.
