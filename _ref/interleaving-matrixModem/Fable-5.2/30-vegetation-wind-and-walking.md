# Vegetation, wind and walking: how trees interrupt a signal, and for how long

26 December 2026 · research note · built from the evidence review VW and its
script output; the calculations CALC are used in section 11 only ·
corrected against an [independent audit][audit] of its figures, labels and
citations

**No measurement of fading through vegetation was found at 145 MHz or at HF
(3 to 30 MHz), whether from wind or for a person walking.** The nearest
wind measurements are at 220 and 240 MHz. The only measured fade lengths
under trees are at 1.3 to 1.5 GHz, from vehicles. Every duration given
here for 145 MHz, 435 MHz or HF is therefore modelled, derived or scaled,
and is marked so.

Within that limit the evidence shows three kinds of loss on three time
scales `[review inference]`:

- **A steady loss, constant while the station stays put.** One end of a
  path inside woodland loses a median of up to about 11 dB at 145 MHz and
  18 dB at 435 MHz `[modelled from a standard]`.
- **A slow loss of seconds to minutes**, as a walker or a satellite's line
  of sight moves between crowns, gaps and stands. One tree in leaf on an
  elevated path cost 10.6 dB on average and 19.9 dB at most. That was
  measured at 870 MHz, above both bands `[measured]`. A walker passes a
  crown 8 m across in 5 to 8 s. A station standing still under a pass of
  a satellite at 1,000 to 1,500 km may stay behind a crown 5 m across,
  10 to 20 m away, for 50 to 570 s `[review inference from an assumed
  sweep rate, which section 13 checks against pass geometry]`.
- **A fast loss of tenths of a second.** Wind fading has a rate of 1 to
  2 Hz at 220, 850 and 1,900 MHz alike `[measured]`. Its depth ran from
  under 1 dB at a typical site (220 MHz, light wind) to 10 dB down for
  about 9 % of the time (240 MHz, heavy rain with strong wind) `[measured
  K factor; share derived]`. The K factor is the power of the steady part
  of a fading signal over the power of its scattered parts (section 1).
  For a walker at 1.25 m/s the spacing of fades follows the wavelength:
  about 0.8 s at 145 MHz, 0.3 s at 435 MHz and 8.5 s at 14 MHz, each the
  time to walk half a wavelength `[derived]`.

The request names two examples. **"Atmospheric turbulence interacting with
vegetation" is supported in one sense only: gusty wind moving branches and
leaves.** Turbulence of the clear air itself was 0.2 dB or less at 400 MHz
above 2 degrees of elevation, the angle of the path above the horizontal
`[measured, read from a plot]`. **"Walking through a forested area" is
supported by a planning standard's general statement and by arithmetic,
not by a measurement at these frequencies.**

## 1. How to read the figures

**Sources and labels.** VW is the [vegetation review][vw]. "Script" is its
[arithmetic output][vw-out], cited by numbered block. CALC is the
[calculations][calc] of this pass. RC is its [repository review][rc] and
SP its [satellite-path review][sp]; each is cited here for one check
(sections 11 and 13). Each figure keeps the label VW gave it
([VW §1.2][vw-12]): `[measured]`; `[derived]`, arithmetic from stated
inputs by a source or by the review; `[modelled]`, a published formula
evaluated; `[standard]`, a Recommendation of the International
Telecommunication Union's radio sector (ITU-R), which is a planning text;
`[review inference]`, the reviewer's reading, which can be wrong.
Three qualifiers weaken a label: "read from a plot" (error about 20 %),
"second-hand" (from a source that cites the original) and "abstract only".
*Derived here* marks arithmetic done in this note, shown where it is used.

**Frequencies.** "145 MHz" and "435 MHz" stand for 145.9 and 435.5 MHz,
and 14.1 MHz is the example for HF ([VW §1.5][vw-15]). VHF and UHF are
the usual names for 30 to 300 MHz and 300 MHz to 3 GHz. "Scaled"
means a figure measured at one frequency was carried to another by a stated
law. "Outside the tested range" means the law was never checked there.

**Terms** ([VW §1.3][vw-13]):

| Term | Meaning |
| --- | --- |
| Excess loss | Loss added by vegetation to the loss the same path would have without it. Specific attenuation is that loss per metre of path inside vegetation |
| Multipath fading | Fast variation as several arriving waves add and cancel |
| Shadowing | Slower variation of the local average level as obstacles come between the two ends |
| K factor | A fading signal is one steady part plus many small scattered parts. K is the power of the steady part over the power of the scattered parts, in dB. At 20 dB and above the level hardly moves |
| Rayleigh fading | The case with no steady part, approached when K is 0 dB or less. The level is more than 10 dB below its mean power for 9.5 % of the time and more than 20 dB below it for 1 % `[derived]` |
| Fade | An interval with the level below a stated threshold. Thresholds are in dB below the mean power of the fading signal (its root-mean-square, or rms, level), so a fade adds to any steady loss |
| Fade rate | The "effective maximum Doppler frequency" of a fixed link, in hertz. At 1 Hz the level changes appreciably over a few tenths of a second |
| Level crossing rate | Times per second the level falls through the threshold. Its inverse is the time from the start of one fade to the start of the next |
| Mean fade duration | Average length of one fade. Times the level crossing rate, it gives the share of time below the threshold |
| Lateral wave | Energy that leaves the forest at a shallow angle, runs along the tree tops and re-enters near the receiver |

**Moderate, severe, worst** ([VW §9][vw-s9]). Moderate is a source's own
central value. Severe is roughly the worst tenth of sites, or the source's
strongest ordinary class. Worst is the most adverse condition any opened
source measured, or the limiting distribution where none did. The review
applies "severe" unevenly: two standard deviations below the mean at
220 MHz, one at 850 MHz. This note names the case each time.

**Two inputs the reviewer flagged as its own and unverified.** They stay
flagged wherever they appear.

1. The frequency range of the Weissberger loss model, 230 MHz to 95 GHz,
   is the reviewer's recollection ([VW §3.2][vw-32]).
2. A satellite's direction seen from a standing station is assumed to
   change at 0.05 to 0.3 degrees per second, for a satellite at about 1,000
   to 1,500 km ([VW §7.4][vw-74]). Section 13 checks this range against
   the pass geometry of the satellite-path review. On average rates it holds for an
   overhead pass at 1,340 km, and a lower satellite exceeds it near the
   zenith. The check is geometry, not a measurement.

**Sources behind the review.** How each was read sets how much weight its
figures carry ([VW §1.4][vw-14]). Read in full: Recommendation ITU-R
[P.833-10][p833] (attenuation in vegetation, 2021), the fixed-link study at
220, 850 and 1,900 MHz by [Sivertsen, Liou and Michelson][slm] (2010), and
two literature reviews by [Meng and Lee][ml105] (2010) and
[Meng, Lee and Ng][mlnb17] (2009), whose reports of other papers are
second-hand. Read in part: Recommendations ITU-R [P.1406-2][p1406] (land
mobile propagation, 2015), [P.618-14][p618] and [P.453-14][p453]; the
mobile-satellite handbook of [Goldhirsh and Vogel][gv98] (1998); the
scintillation report of [Crane][cr76] (1976), as a scan. Read in a
third-party reproduction with illegible tables: the weather paper of
[Meng, Lee and Ng][mln-tvt] (2009) at 240 and 700 MHz. Slides only:
[Moore and others][nasa23] (2023). Abstract only: [Vogel and Hagn][vh] on
slant paths through trees, and four papers by Joshi and others (2005,
near-ground paths), Hashim and Stavrou (2006, wind), Oestges and others
(2009, forest channel) and Meng, Lee and Ng (2009, antenna diversity).

## 2. Steady loss through woodland and single trees

**This loss has no duration of its own. It is constant for as long as the
station stays where it is, which means for the whole of any message.** It
changes when the station moves, over the minutes a walker needs to go some
hundreds of metres into or out of a stand, and with weather and season
(section 6). It is a median over many positions. All of it is `[modelled]`
from Recommendation ITU-R P.833-10. The measured constants nearest the
bands are at 105.9 and 466 MHz, from mainly horizontal paths of 0.4 to
7 km through mixed forest near St Petersburg, with the receiving antenna
at 1.5 m and the other end outside the forest ([VW §2.2][vw-22]).

| Excess loss (dB), one end this deep in woodland | 10 m | 50 m | 100 m | 200 m | 500 m | 1,000 m |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 105.9 MHz, measured constants | 0.4 | 1.8 | 3.3 | 5.4 | 8.3 | 9.3 |
| 145.9 MHz, vertical polarization | 0.6 | 2.5 | 4.4 | 7.1 | 10.2 | 11.0 |
| 145.9 MHz, horizontal polarization | 0.3 | 1.4 | 2.6 | 4.5 | 8.1 | 10.3 |
| 435.5 MHz, vertical polarization | 1.1 | 4.9 | 8.5 | 12.9 | 16.9 | 17.6 |
| 466.475 MHz, measured constants | 1.2 | 5.1 | 8.8 | 13.3 | 17.4 | 18.0 |

All values are `[modelled]` ([VW §2.3][vw-23]).

- **Per metre.** Specific attenuation is 0.03 to 0.06 dB/m at 145.9 MHz and
  0.09 to 0.12 dB/m at 435.5 MHz, horizontal to vertical polarization
  `[derived from a plot reading]`. The Recommendation calls its plot only
  typical. The review's interpolation gives 0.021 dB/m where the
  Recommendation's own table has a measured 0.04 dB/m (105.9 MHz,
  horizontal): a factor of two.
- **Ceiling.** The loss stops growing at 11.1 dB (145.9 MHz) and 17.6 dB
  (435.5 MHz) `[derived]`, by a law fitted between 105.9 and 2,117.5 MHz.
  Ninety per cent of the ceiling is reached after about 350 m at 435 to
  466 MHz and 450 to 900 m at 145.9 MHz `[modelled]`. At 1.25 m/s a walker
  covers those distances in 280 s and in 360 to 720 s (*derived here*:
  distance divided by speed).
- **Why it stops.** Over a long path the lateral wave takes over from the
  path through trunks and foliage `[modelled, second-hand]`. The
  Recommendation defines the ceiling for the excess loss
  ([VW §2.2][vw-22]). That the total loss keeps growing past it is this
  note's reading; the review does not draw that contrast. What the review
  reports, as a consequence of the lateral wave, is that at 100 MHz in
  Thai jungle, to a foliage depth of 6.4 km, the loss followed the fourth
  power of distance `[measured, second-hand]` ([VW §3.1][vw-31]).
- **Spread about the median.** One forest measured at 900 to 2,200 MHz,
  above both bands, had a standard deviation of 8.7 dB `[standard,
  reporting measurements]`. Recommendation ITU-R P.1406-2 gives 2.8 dB at
  145.9 MHz and 3.4 dB at 435.5 MHz for small areas `[standard formula]`
  ([VW §7.1][vw-71]).
- **Polarization and height.** Below about 1 GHz vertical polarization is
  attenuated more than horizontal, by a factor of about three in dB/m at
  30 MHz `[standard, read from a plot]`. Each halving of antenna height
  inside forest costs about 6 dB `[derived from the quoted laws]`, which
  rest on one second-hand model and one abstract
  ([VW §3.4][vw-34], [§3.5][vw-35]).
- **Other formulas disagree.** Two older formulas without a ceiling
  (Weissberger 1981; a 1986 formula of ITU-R's predecessor) give 26.1 and
  32.5 dB at 145.9 MHz for 400 m, against 9.7 dB from the Recommendation,
  and 35.6 and 45.1 dB at 435.5 MHz against 16.3 dB `[modelled]`. If the
  Weissberger range starts at 230 MHz (unverified, section 1), 145.9 MHz
  lies below it ([VW §3.2][vw-32]).
- **One tree, by the Recommendation's rule.** A 10 m path through a crown
  costs 0.3 to 0.6 dB at 145.9 MHz and 0.9 to 1.2 dB at 435.5 MHz
  `[derived]`. Measurements on elevated paths at 870 MHz found far more
  (section 5; contradiction 7) ([VW §2.5][vw-25]).
- **HF.** No measurement below 25 MHz was opened. The Recommendation starts
  at 30 MHz with 0.006 to 0.02 dB/m `[standard, read from a plot]`.
  Carried to 14.1 MHz that is 0.003 to 0.012 dB/m, and the ceiling law
  gives 4.2 dB there `[derived, outside the range]`. A sky wave is a
  signal returned by the ionosphere, so it arrives from above. At 30
  degrees through a canopy layer 10 m thick it loses 0.06 to 0.24 dB
  `[review inference]`. The estimate ignores coupling between an HF antenna and
  trunks beside it, which was not researched ([VW §3.6][vw-36]).

## 3. Fading from wind moving foliage and branches

**Where it was measured, wind fading is a flutter at 1 to 2 Hz: single
fades of about 0.1 to 1 s, a few seconds apart `[measured rate; durations
derived]`. It was measured at 220 MHz and above, never at 145 MHz or at
HF.** The rate was the same at 220, 850 and 1,900 MHz `[measured]`. The
depth was not: a fraction of a decibel at 220 MHz in light wind, and close
to Rayleigh fading at 240 MHz in heavy rain with strong wind. Nor is the
process steady over minutes: 31 % of six-minute records at 220 MHz were
not consistent fading throughout `[measured]`
([VW §5.2][vw-52], [§5.3][vw-53], [§5.6][vw-56], [§5.7][vw-57]).

| Case | K (dB) | Rate (Hz) | Fade exceeded 1 % of time (dB) | Share of time below threshold | Mean length of one fade (s) | One fade every (s) |
| --- | ---: | ---: | ---: | --- | --- | --- |
| 220 MHz, suburb, light wind, mean site | 31.4 | 1.45 | 0.4 | none 1 dB down | — | — |
| 220 MHz, site two standard deviations worse | 17.8 | 1.45 | 2.1 | 12 % 1 dB down; 0.07 % 3 dB down | 0.23 (1 dB); 0.11 (3 dB) | 1.9 (1 dB) |
| 850 MHz, mean site | 19.3 | 1.76 | 1.7 | 8 % 1 dB down | 0.17 (1 dB) | 2.1 (1 dB) |
| 850 MHz, site one standard deviation worse | 12.1 | 1.76 | 4.5 | 5.0 % 3 dB down | 0.15 (3 dB) | 3.1 (3 dB) |
| 850 MHz, one site at 1,555 m | 7.9 | 0.47 | 8.6 | 16 % 3 dB down; 0.5 % 10 dB down | 0.77 (3 dB); 0.38 (10 dB) | 4.8 (3 dB); 72 (10 dB) |
| 1,900 MHz, mean site | 15.2 | 1.08 | 3.0 | 0.9 % 3 dB down | — | — |
| 240 MHz, inside a plantation, fair weather | about 26 | not available in the text read | 0.7 | none 3 dB down | — | — |
| 240 MHz, same, heavy rain with strong wind | −3.19 | not available in the text read; 1.45 assumed | 19.6 | 38 % 3 dB down; 21 % 6 dB; 8.8 % 10 dB; 0.9 % 20 dB | 0.30 (3 dB); 0.11 (10 dB) | 0.8 (3 dB); 1.25 (10 dB) |

The mean K at each frequency, its spread between sites and the mean rate
are `[measured]`. So are the K and rate of the one 850 MHz site at 1,555 m
and the storm K at 240 MHz ([VW §5.2][vw-52], [§5.3][vw-53]). The two
"standard deviations worse" rows are constructed from the measured values:
the mean K less one or two spreads, with the mean rate assigned to it. No
site with that K is reported. The fair-weather K at 240 MHz is `[derived]`
from the paper's stated range. Depths, shares and lengths are `[derived
from the measured K]` by the standard formulas for this kind of fading
([script §7, §8, §16][vw-out]). The lengths and intervals of the last row
are `[review inference]`: the K of one experiment joined to the rate of
another. The 1.9, 2.1 and 72 s entries are *derived here* as the inverse
of the script's crossing rates (0.524, 0.474 and 0.0138 per second). The
sources give mean fade lengths only, no distribution. The 220 to 1,900 MHz
paper did check the formulas against its records, and it plots measured
mean fade duration; the 850 MHz site at 1,555 m is the review's example of
a good match.

**The two experiments differ in every respect that matters.**

- **220, 850 and 1,900 MHz** (Sivertsen and others): carriers from 80 m up
  a tower in Burnaby, British Columbia; 92 fixed positions at 1 to 4 km;
  omnidirectional antennas at 2.3 m; a flat suburb with light to moderate
  foliage, trees of 4 to 15 m in leaf; six minutes per position; wind of 0
  to 15 km/h, as one-minute averages taken 1 to 4 km from the trees. K
  varied between sites with a standard deviation of 6.8 dB at 220 MHz and
  was uncorrelated with wind speed there. Rates above about 10 Hz could
  not have been seen. The authors expect a lower transmitter to give a
  lower K at the same rate, and did not test it.
- **240 and 700 MHz** (Meng, Lee and Ng): both antennas at 2.15 m inside an
  oil-palm plantation in Singapore, 400 m apart, vertical polarization;
  two weeks in December 2006; records of 50 s. K fell as wind or rain
  grew, to −3.19 dB at 240 MHz and −1.99 dB at 700 MHz in heavy rain (12 to
  24.2 mm/h) with strong wind (40.6 to 54.1 km/h) `[measured]`. Rain alone
  lowered K, because drops move the palm leaves. The extreme-weather sample
  was small. No rate or duration was available in the text read, a
  third-party reproduction whose Tables I to III were not legible. The
  sampling, 100 per second for 50 s, would have supported them
  ([VW §5.3][vw-53]).

**Slow changes on top of the flutter.** The 220 MHz campaign classed each
six-minute record `[measured]` ([VW §5.7][vw-57]). At 220 MHz 69 % showed
consistent fading throughout, 9 % had slow fades superimposed, 16 %
transient peaks, 3 % non-stationary fading and 3 % a transition between
two states. The same shares were 75, 7, 9, 3 and 6 % at 850 MHz and 85,
10, 1, 3 and 1 % at 1,900 MHz.

The printed example is a 220 MHz record that is flat for its first 100 s
and then scintillates rapidly, all within about ±1 dB. The review describes
the slow fades as lasting tens of seconds to minutes; the source's table
gives shares of records, not durations.

**Wind speed and mechanism.** Sources report K falling exponentially,
inversely and linearly with wind speed, and not at all (220 MHz, below
15 km/h); a review of the field calls the relation not conclusive, and no
source separates strong wind from rain at VHF ([VW §5.5][vw-55]). One
family of models has the rate grow with carrier frequency. Another treats
vegetation as a screen whose gaps open and close, so that only the depth
grows `[modelled]`. The measurements at 220 to 1,900 MHz support the
second ([VW §5.1][vw-51]).

**Above the bands.** At 2.5 GHz: fades of 15 dB in wind of 15 km/h, as
little as 0.5 s apart, with edges of up to 50 dB per second `[measured,
second-hand]`. At 38 to 42 GHz: about 20 dB per tree, with drop-outs of up
to 50 dB lasting about 10 ms `[standard, reporting measurements]`. Those
drop-outs belong to millimetre wavelengths
([VW §5.4][vw-54], [§2.6][vw-26]).

**145 MHz and HF: nothing measured.** The review argues that light-wind
fading at 145 MHz is no deeper than at 220 MHz, because K rises as
frequency falls and a branch moving 0.1 to 0.5 m moves less than a quarter
of the 2.05 m wavelength `[review inference]`. The storm result at 240 MHz
limits that argument: with both antennas low inside wet, moving vegetation
there may be no steady part left. Whether a temperate forest in a gale
without rain reaches that state at 145 MHz is unknown. A reader who needs a
worst case has only the Rayleigh distribution. At HF the wavelength of 10
to 80 m far exceeds any movement of vegetation, so wind fading should be
negligible beside ionospheric fading `[review inference; nothing measured
was found]` ([VW §5.8][vw-58], [§10][vw-s10]).

## 4. A person walking through forest or along tree lines

**A walker meets three variations at once: an interference pattern crossed
in tenths of a second at 145 and 435 MHz and in seconds at HF; shadows of
single trees lasting 0.15 s to about 4 s, by lengths measured at 1.5 GHz;
and crowns, gaps and stands lasting seconds to minutes. None was found
measured for a pedestrian in forest at HF, 145 MHz or 435 MHz**
([VW §7.6][vw-76]).

### 4.1 The interference pattern

Walking through a standing pattern turns its spacing into time. If the
field is Rayleigh, the classical formulas give, at 1.25 m/s `[derived]`
([VW §7.2][vw-72]):

| Band | Half a wavelength walked in (s) | 0.8 wavelength walked in (s) | 40 wavelengths walked in (s) | Threshold below the rms level | Fades per second | Mean fade length (s) | Mean gap (s) |
| --- | ---: | ---: | ---: | --- | ---: | ---: | ---: |
| 14.1 MHz | 8.5 | 13.6 | 680 | 3 dB | 0.063 | 6.2 | 9.6 |
| | | | | 10 dB | 0.042 | 2.3 | 21 |
| | | | | 20 dB | 0.015 | 0.68 | 68 |
| 145.9 MHz | 0.82 | 1.3 | 66 | 3 dB | 0.65 | 0.60 | 0.93 |
| | | | | 10 dB | 0.44 | 0.22 | 2.1 |
| | | | | 20 dB | 0.15 | 0.066 | 6.6 |
| 435.5 MHz | 0.28 | 0.44 | 22 | 3 dB | 1.95 | 0.20 | 0.31 |
| | | | | 10 dB | 1.30 | 0.073 | 0.69 |
| | | | | 20 dB | 0.45 | 0.022 | 2.2 |

The share of time below the threshold is the same at any speed and in any
band: 39 % at 3 dB, 22 % at 6 dB, 9.5 % at 10 dB and 1.0 % at 20 dB
`[derived]`. At 3.6 MHz half a wavelength takes 33 s. These are mean
lengths from a formula, not a measured distribution.

The two columns of 0.8 and 40 wavelengths come from the same planning
standard: samples must be at least 0.8 wavelength apart to be
uncorrelated, and the local mean is found by averaging over about 40
wavelengths `[standard]` ([VW §7.1][vw-71]). Turned into walking time
`[derived]`, the first is the time after which a walker's level no longer
depends on its earlier value: 1.3 s at 145.9 MHz, 0.44 s at 435.5 MHz and
13.6 s at 14.1 MHz. The second is the time over which the multipath
averages out and the shadowing remains: 66 s, 22 s and 680 s. At 3.6 MHz
they are 53 s and 2,665 s ([script §10][vw-out]).

Whether the field in forest is Rayleigh is itself open. Recommendation
ITU-R P.1406-2 says that in forested areas the field over a few tens of
wavelengths is approximately Rayleigh, with minima at least half a
wavelength apart and fades of 30 dB or more common `[standard]`. It is a
planning text for services with a base station and has no data for a
satellite path or for two low stations ([VW §7.1][vw-71]). Against it, two
antennas more than 1.5 wavelengths apart deep in forest at VHF stay
correlated above 0.5 `[measured, abstract only]`, and fixed points in a
suburb at 220 MHz showed a K of 31 dB. The review's statement is that
Rayleigh fading along a walk is the conservative assumption at 145 MHz and
a realistic one at 435 MHz `[review inference]` ([VW §7.5][vw-75]).

A walker who stops in a null stays in it until the walker, the vegetation
or the satellite moves.

### 4.2 Shadows of single trees

The only fade-length distributions found are for vehicles on tree-lined
roads receiving a satellite: 1.5 GHz, well above both bands, the satellite
at 51 degrees, south-eastern Australia, speeds of 5 to 25 m/s, a threshold
of 5 dB. Fade lengths are lognormal: their logarithms follow the normal
distribution, so a few fades are many times the median. The median is
0.22 m, the same on roads with "moderate" and "extreme" shadowing
`[measured]` ([VW §7.3][vw-73]).

| Share of fades longer than | Length at 1.5 GHz (m) | Walker at 1.0 to 1.5 m/s (s) | If lengths scale with wavelength: 435.5 MHz at 1.25 m/s (s) | 145.9 MHz at 1.25 m/s (s) |
| --- | ---: | --- | ---: | ---: |
| 50 % | 0.22 | 0.22 to 0.15 | 0.6 | 1.8 |
| 10 % | 1.04 | 1.0 to 0.70 | 2.9 | 8.6 |
| 1 % | 3.7 | 3.7 to 2.5 | 10 | 31 |
| 0.1 % | 9.4 | 9.4 to 6.3 | 26 | 77 |

The median is `[measured]`; the other lengths and all times are
`[derived]`. The last two columns are scaled by wavelength, an assumption
never tested below 1.3 GHz.

- **Share of the route in a fade.** Deeper than 5 dB: 5.9 % of the distance
  (moderate) and 36 % (extreme). Deeper than 10 dB: 2.0 % and 14 %
  `[derived from a measured fit]`.
- **Clear runs between fades** follow a power law: the share of runs
  longer than a given length falls as a fixed power of that length. Half
  are longer than 0.22 m (moderate) and 0.18 m (extreme); a tenth are
  longer than 3.5 m and 1.2 m `[derived from a measured fit]`. For a walker at 1.25 m/s those are
  0.2 and 0.1 s, and 2.8 and 1.0 s. The fit rests on two runs (33.0 and
  8.1 km) and one run (2.4 km).
- **Elevation.** Fades are longer when the satellite is lower: at 1.5 GHz
  in Maryland the median and the 10 % length were 0.22 and 1.26 m at 30
  degrees and 0.12 and 0.59 m at 60 degrees `[measured, second-hand]`.
- **Limits.** The roads ran beside trees, not under a closed canopy. The
  review expects the truth at 145 and 435 MHz to lie between the unscaled
  and scaled columns, and notes that at 145 MHz a single branch is too
  small to cast a shadow `[review inference]`.

### 4.3 Crowns, gaps and stands

Whatever the frequency, obstacles have sizes and a walker crosses them in
fixed times `[review inference: illustrative sizes; times derived]`
([VW §7.4][vw-74], [script §10][vw-out]):

| Feature and illustrative size | Walker at 1.0 to 1.5 m/s |
| --- | --- |
| Trunk, 0.4 m | 0.3 to 0.4 s |
| Trunk spacing in a dense stand, 2.5 m | 1.7 to 2.5 s |
| Trunk spacing in a plantation, 7 m | 4.7 to 7 s |
| Crown, 8 m | 5.3 to 8 s |
| Gap or clearing, 30 m | 20 to 30 s |
| Stand, 300 m | 200 to 300 s |

Walking into or out of a stand moves the median level by up to the ceiling
of section 2 over the minutes needed to reach it.

## 5. Elevated (satellite) paths through canopy

**For a walker one crown 8 m across is a loss of 5 to 8 s. For a station
standing still the satellite's own motion carries the line of sight across
a crown 5 m across, 10 to 20 m away, in 50 to 570 s and across a limb
0.2 m thick in 2 to 23 s `[review inference from an assumed angular
rate]`. That rate, 0.05 to 0.3 degrees per second, is the review's
assumption for a satellite at 1,000 to 1,500 km. Geometry supports it at
that height and not near the zenith for a lower satellite (section 13).
The depth of one tree was measured at 800 MHz and above; for 50 to 400 MHz
there is one abstract.**
([VW §7.4][vw-74], [§4.1][vw-41])

| One tree in leaf on an elevated path (dB) | Average of ten trees | Average of each tree's largest value | Largest value |
| --- | ---: | ---: | ---: |
| 870 MHz `[measured]` | 10.6 | 14.3 | 19.9 |
| Scaled to 435.5 MHz, square-root law | 7.5 | 10.1 | 14.1 |
| Scaled to 435.5 MHz, exponential law | 5.5 | 7.4 | 10.2 |
| Scaled to 145.9 MHz, square-root law | 4.3 | 5.9 | 8.1 |
| Scaled to 145.9 MHz, exponential law | 1.0 | 1.4 | 2.0 |

Scaled rows are `[derived, outside the tested range]`
([VW §4.3][vw-43], [script §5][vw-out]).

- **The measurement.** A transmitter on an aircraft, a stationary van, ten
  trees in full leaf, Virginia and Maryland, 1985, elevations above about
  15 degrees. Each figure is the highest one-second median of a pass;
  single samples moved ±2 dB about it on average. Per metre the average
  was 1.3 dB/m. At 800 MHz in Ottawa, at 15 to 20 degrees, fades exceeded
  3 dB for 80 % and 17 dB for 1 % of samples `[measured, second-hand]`.
- **Lower is worse.** One tree in leaf went from 19.0 dB at 15 degrees to
  7.0 dB at 40 degrees, and bare from 13.9 to 5.2 dB `[derived from a
  measured fit at 870 MHz]`.
- **Wood, not leaf.** Full foliage added 35 % in dB over the bare tree
  (24 % in a mobile measurement) at 870 MHz `[measured]`. So a leafless
  forest remains an obstacle. That leaves matter still less at 145 and
  435 MHz is plausible but was not found measured `[review inference]`
  ([VW §4.2][vw-42]).
- **Scaling is untested below 870 MHz.** The two published laws differ by a
  factor of about 1.4 at 435.5 MHz and four at 145.9 MHz. The review
  accepts "5 to 8 dB on average, 10 to 14 dB at worst" for 435 MHz as a
  defensible `[review inference]` and prefers neither law at 145 MHz.
- **The one direct statement for 50 to 400 MHz** is a median of 0.05 to
  0.5 dB/m on slant paths `[measured, abstract only]`. That is 0.5 to 5 dB
  over 10 m of crown, and 3 to 29 dB over the 58 m of a canopy layer 10 m
  thick seen at 10 degrees, if nothing saturates `[derived]`
  ([VW §4.4][vw-44]).
- **A formula for woodland on a slant path** gives 5.4 dB at 10 degrees
  and 3.9 dB at 60 degrees at 145.9 MHz, and 8.3 and 6.0 dB at 435.5 MHz,
  for a 10 m canopy layer `[modelled, frequency range of the fit
  unknown]`. The formula is one fit, to pine woodland in Austria. Depth
  enters it as a fourth root, so it gives several decibels even for a few
  metres of vegetation and should not be read as a per-metre law
  ([VW §2.4][vw-24]).
- **Why 145 MHz is uncertain.** Ten metres from the receiver, most of the
  energy passes within about 1.9 m of the direct line at 870 MHz, 2.6 m at
  435.5 MHz and 4.5 m at 145.9 MHz `[derived]`. A crown 5 to 8 m across
  fills that zone at 870 MHz. At 145.9 MHz energy also passes around one
  isolated tree; a closed stand has no such gaps `[review inference]`
  ([VW §4.5][vw-45]).
- **Satellite navigation under canopy** (1,575 and 1,228 MHz, above both
  bands): a saturating fit with "60 % loss" at 10 m of foliage and "90 %
  loss" at 20 m `[measured, slides only]`, which is 4 and 10 dB if the
  percentages are of power `[derived]`. No statistics of the duration of
  lost lock were found ([VW §4.6][vw-46]).
- **A moving target.** One abstract observes that a pedestrian with a
  handheld terminal can hardly avoid tree shadowing on a low-orbit path,
  because the direction to the satellite keeps changing `[abstract only]`.

## 6. Wet foliage, rain and season

**These change over minutes to months, not within a fade. A shower is a
slow step in level; the season is fixed within any transmission** `[review
inference]` ([VW §6][vw-s6]). The steps found:

| Frequency and place | Change | Size | Label |
| --- | --- | --- | --- |
| 462 MHz, beech and oak grove 150 m across, one year | Wet against dry within a day | 1 to 1.5 dB | `[measured]`, second-hand |
| 462 MHz, same | Winter against late summer | at most 8 dB | `[measured]`, second-hand |
| 457 and 914 MHz | Trunks frozen | 2 to 3 dB more signal | `[measured]`, second-hand |
| UHF; 870 MHz, one tree | In leaf against out of leaf | about 3 to 5 dB (second-hand); 35 % more in dB | `[measured]` at 870 MHz |
| About 1 GHz | In leaf against leafless | 20 % more in dB/m | `[standard]` |
| 900 and 2,200 MHz, one forest | Seasonal | 2 dB and 8.5 dB | `[standard, reporting measurements]` |
| 240 and 700 MHz, 400 m of palms | Heavy rain with strong wind against fair | 8 and 14 dB of mean power; or 17.5 and 24.9 dB by the paper's per-kilometre figures | `[measured]`; the two pairs are not reconciled |
| 1,900 MHz, 50 to 150 m of foliage | Wet against dry | 29 to 32 dB | `[measured]`, second-hand; doubtful |
| 2.5 GHz, poplars | Rain of 6 mm/h | about 5 dB | `[measured]`, second-hand |
| 37 and 38 GHz | Wet against dry | little difference; or 6 to 8 against 2 to 4 dB/m | second-hand |

The storm added a loss of the same order as the dry excess loss of the
stand `[review inference]`. A shower sets in over minutes (the plantation
data were classed from radar scans four minutes apart) and foliage dries
over hours. No measurement of snow or ice on foliage at VHF or UHF was
found.

## 7. Clear-air turbulence on its own

**Turbulence of the clear lower atmosphere, without vegetation, is
negligible at 145 and 435 MHz above a few degrees of elevation. It varies
over minutes.** Recommendation ITU-R P.618-14 states that clear-air
effects are unlikely to produce serious fading below about 10 GHz above
10 degrees `[standard]`. One campaign measured it at 400 MHz: 19 data
sets, 458 hours, 1975, Massachusetts, a tracking antenna with a 2.5 degree
beam ([VW §8.1][vw-81], [§8.2][vw-82], [§8.3][vw-83]).

| Elevation | 400 MHz, five-minute rms (dB) | Scaled to 435.5 MHz | Scaled to 145.9 MHz |
| --- | --- | --- | --- |
| 0.25 to 1 degree | 0.14 to 0.55, with ground reflection | 0.15 to 0.58; law not confirmed at this elevation | 0.08 to 0.31; law not confirmed at this elevation |
| 1 to 2 degrees | 0.13 to 0.4 | 0.14 to 0.42; law not confirmed at this elevation | 0.07 to 0.22; law not confirmed at this elevation |
| 2 to 4.5 degrees | 0.075 to 0.2 | 0.08 to 0.21 | 0.04 to 0.11 |
| 33 to 37 degrees | 0.06 to 0.075, the receiver noise floor | not scaled | not scaled |

The 400 MHz column is `[measured, read from a plot]`, mostly from one day.
The scaled columns are `[derived]` by a seven-twelfths power of frequency;
145.9 MHz is below the lowest measured frequency. The source confirms
that law between 0.4 and 7.3 GHz above 2 to 3 degrees of elevation only.
Below that it reports strong scintillation with multipath. The review
scales the 2 to 4.5 degree row alone; the two lower rows are scaled only
in its script output, which marks the lowest as including ground multipath
([VW §8.2][vw-82], [§8.3][vw-83], [script §12][vw-out]). The P.618-14 formula,
applied outside its 4 to 55 GHz range, gives a standard deviation of 0.11
and 0.21 dB at 5 degrees in humid tropical air, and 0.01 and 0.03 dB at 30
degrees, at 145.9 and 435.5 MHz `[standard formula used outside its
validity]`.

Over one hour in which a satellite set from 1.5 degrees to the horizon the
400 MHz record varied by 1.06 dB rms. The author attributes the slow part,
with periods of 20 to 60 minutes and longer, mainly to reflections from the
ground `[measured]`.

At HF the troposphere does not matter to fading; the ionosphere does, and
belongs to another review ([VW §8.4][vw-84]). For contrast the review
quotes Recommendation ITU-R P.618-14, Table 2: at mid-latitudes the
ionospheric fade depth exceeded for 0.1 % of the time is 25 dB at 100 MHz,
6.2 dB at 200 MHz and 1 dB at 500 MHz `[standard]`. The
[earlier satellite note][n40e-quiet] interpolates the same table to
11.7 dB at 145.9 MHz and 1.3 dB at 435.6 MHz `[derived from a standard
table]` and reads it as an order of magnitude, not as a statistic of a
low-orbit path. On those figures the ionosphere outweighs this section's
tenth of a decibel at 145 MHz, not only at HF (this note's reading).

## 8. The two examples in the request

**"Atmospheric turbulence interacting with vegetation."**

- *Supported:* turbulent wind moves branches and leaves, and the signal
  flutters at 1 to 2 Hz. Measured at 220, 850 and 1,900 MHz in light wind,
  with a depth of a fraction of a decibel at 220 MHz. Measured as depth
  only at 240 and 700 MHz in a tropical storm, where it came close to
  Rayleigh fading.
- *Not supported:* turbulence of the air's refractive index as a cause of
  loss. It was 0.2 dB rms or less at 400 MHz above 2 degrees, and is about
  the same or less at 435 and 145 MHz by scaling.
- *Not established:* anything at 145 MHz or HF; the rate in strong wind;
  strong wind without rain; a temperate forest in a gale; the link between
  one gust and one burst of fading, since no source measured wind at the
  trees second by second ([VW §5.7][vw-57], [§14][vw-s14]).

**"Walking through a forested area."**

- *Supported:* repeated fading is what a planning standard describes for
  forested areas, and its timing follows from the wavelength and the
  walking speed. Tree-by-tree shadowing is measured, at 1.3 to 1.5 GHz
  from road vehicles.
- *Not established:* any fade length, gap length or K factor for a
  pedestrian inside forest at HF, 145 MHz or 435 MHz. Whether fade lengths
  under trees scale with wavelength below 1.3 GHz is untested, and that
  choice moves the 1 % fade at 145 MHz from 2.5 to 3.7 s up to about 31 s.

## 9. Summary of losses by cause

| Cause | Band and geometry measured | Depth | One loss lasts | Time between losses | Share of time lost | Label and strength |
| --- | --- | --- | --- | --- | --- | --- |
| Median loss, one end in woodland | 105.9 and 466 MHz constants; horizontal paths of 0.4 to 7 km; one forest | To 11 dB at 145 MHz, 18 dB at 435 MHz | As long as the station stays. A walker reaches 90 % of it in 280 s (435 MHz) or 360 to 720 s (145 MHz) | — | All | `[modelled]` from a standard; typical values only; times *derived here* |
| One tree, elevated path | 870 MHz; ten trees in leaf; above about 15 degrees | 10.6 dB average, 19.9 dB largest | 5 to 8 s walking past a crown 8 m across; 50 to 570 s standing under a pass, for a crown 5 m across 10 to 20 m away (assumed rate; section 13) | Depends on the stand | Not given | Depth `[measured]` above both bands; times `[review inference]` |
| Tree shadows along a route | 1.5 GHz; road vehicles; satellite at 51 degrees | Fades are counted at 5 dB down. Deeper than 10 dB: 2.0 % of the distance on the moderate road, 14 % on the extreme one | 0.15 to 0.22 s median; 2.5 to 3.7 s at 1 % (walker) | Half the gaps under 0.2 s; a tenth over 2.8 s or 1.0 s | 5.9 % (moderate) or 36 % (extreme) deeper than 5 dB | Median length `[measured]`; the 1 % length and the shares `[derived from the measured fit]`; all above both bands; walker times `[derived]` |
| Wind, light | 220, 850, 1,900 MHz; fixed links from a high site; suburb | 1 % fade 0.4 dB (220 MHz), 1.7 dB (850), 3.0 dB (1,900) | 0.1 to 1 s | A few seconds | None 1 dB down at the mean 220 MHz site | K and rate `[measured]`; rest `[derived]`. One campaign, 92 sites |
| Wind with heavy rain | 240 and 700 MHz; 400 m inside a plantation; antennas at 2.15 m | Near Rayleigh; mean power also 8 dB down (240 MHz) | 0.1 to 0.3 s if the 220 MHz rate holds | About 1 s, same assumption | 38 % 3 dB down; 8.8 % 10 dB down | K `[measured]`, small sample; durations `[review inference]` |
| Change of fading state | 220 MHz, the light-wind campaign | Within about ±1 dB in the example | Tens of seconds to minutes (the review's description) | — | 31 % of six-minute records not consistent throughout | Shares `[measured]` |
| Walking through multipath | Not measured; a standard's general statement | Rayleigh assumed | 0.2 to 0.6 s (145 MHz); 0.07 to 0.2 s (435 MHz); 2 to 6 s (14 MHz) | 1 to 2 s; 0.3 to 0.7 s; 10 to 20 s | 39 % 3 dB down; 9.5 % 10 dB down | `[derived]` from classical formulas |
| Rain and wet foliage | 462 MHz grove; 240 and 700 MHz plantation | 1 to 1.5 dB; 8 to 17.5 dB in a tropical storm (240 MHz) | Minutes to set in, hours to dry | Weather | — | `[measured]`, partly second-hand |
| Season | 462 MHz; 870 MHz; 900 and 2,200 MHz | At most 8 dB at 462 MHz | Months | — | — | `[measured]`, second-hand |
| Clear-air turbulence | 400 MHz; satellite beacons; 0 to 43 degrees | 0.2 dB rms or less above 2 degrees | Minutes | — | — | `[measured, read from a plot]` |
| Canopy at HF | Not measured | 0.06 to 0.24 dB | — | — | — | `[review inference]`, extrapolated |

## 10. Moderate, severe and worst cases side by side

The convention is that of section 1. Each cell keeps its frequency.

**(a) A fixed station behind trees in wind** ([VW §5.2][vw-52],
[§5.3][vw-53], [§9][vw-s9])

| | Moderate | Severe | Worst |
| --- | --- | --- | --- |
| Condition | 220 MHz, suburb, light wind, mean site | Same campaign, 220 MHz: the mean K less two standard deviations between sites, a constructed case with no reported site | 240 MHz, both antennas low in a plantation, heavy rain with strong wind |
| Fade exceeded 1 % of time | 0.4 dB | 2.1 dB (850 MHz, one standard deviation worse: 4.5 dB) | 19.6 dB |
| Time 3 dB down; 10 dB down | none; none | 0.07 %; none (850 MHz: 5 %; 0.003 %) | 38 %; 8.8 % |
| One fade | none 1 dB deep | 0.1 to 0.2 s, every 2 s at 1 dB | 0.1 to 0.3 s, about once a second, if the 220 MHz rate holds |
| Mean level | unchanged | unchanged | 8 dB down, or 17.5 dB by the per-kilometre figure |
| At 145 MHz | not measured | not measured | not measured; only the Rayleigh distribution is available |

**(b) A person walking in forest** ([VW §7.2][vw-72], [§7.3][vw-73],
[§9][vw-s9])

| | Moderate | Severe | Worst |
| --- | --- | --- | --- |
| Median loss by depth, 145 MHz `[modelled]` | 0.6 to 2.5 dB at 10 to 50 m | 7 dB at 200 m | 11 dB ceiling |
| Median loss by depth, 435 MHz `[modelled]` | 1 to 5 dB at 10 to 50 m | 13 dB at 200 m | 18 dB ceiling |
| Route more than 5 dB down in tree shadow, 1.5 GHz `[measured fit]` | 5.9 % | 36 % ("extreme" road) | not given |
| One tree shadow, 1.5 GHz lengths, walker `[median measured; other lengths derived from the fit]` | median 0.15 to 0.22 s | a tenth longer than 0.7 to 1.0 s | 1 % longer than 2.5 to 3.7 s; scaled to 145 MHz, 31 s |
| Multipath | no value found | no value found | Rayleigh: 39 % of time 3 dB down, 9.5 % 10 dB down; fades of 0.2 to 0.6 s at 145 MHz, 0.07 to 0.2 s at 435 MHz, 2 to 6 s at 14 MHz `[derived]` |

The tree-shadow row departs from the convention of section 1. Its three
cells are the median, the 10 % length and the 1 % length of one fitted
distribution, not three conditions. The review's own moderate and severe
cases for tree shadow are the 5.9 % and 36 % of distance in the row above
it ([VW §9][vw-s9]).

**(c) A satellite path through canopy** ([VW §4.1][vw-41],
[§4.3][vw-43], [§9][vw-s9])

| | Moderate | Severe | Worst |
| --- | --- | --- | --- |
| One tree in leaf, 870 MHz `[measured]` | 10.6 dB | 14.3 dB | 19.9 dB |
| Scaled to 435 MHz `[derived, outside the tested range]` | 5 to 8 dB | 7 to 10 dB | 10 to 14 dB |
| Scaled to 145 MHz `[derived, far outside the tested range]` | 1 to 4 dB | 1.4 to 6 dB | 2 to 8 dB |
| Canopy on a slant path, 50 to 400 MHz `[measured, abstract only]` | 0.05 dB/m | — | 0.5 dB/m: 29 dB at 10 degrees through a 10 m layer, if nothing saturates |
| Time behind one crown | 5 to 8 s walking, crown 8 m across | — | 50 to 570 s standing still, crown 5 m across 10 to 20 m away (assumed sweep rate; section 13) |

## 11. What this means for interruption tolerance

This section is inference: the review's where cited
([VW §10][vw-s10]), otherwise this note's. It sets durations against the
waveform and proposes no design.

**Terms of the modem**, from the [research brief][brief-modem], its
[corrections][syn-corr] and the repository review. A *word* is ten message
bits sent as one coded unit: 32 labels, each a few keyed equations of the
ten bits, and each sent several times. Every copy is one *tone*, a single
frequency held for one tone duration. The receiver adds the energies of
all the tones of a word. A *stripe* is one tone from each of several
adjacent words in turn, and the words striped together are a *group*.
*The planner* is the part of the modem that sizes a waveform for a path.
*Margin* is the energy it finds available above what the waveform needs,
in decibels, and it must cover a reserve that the operator chooses. That
reserve defaults to 3 dB in the planner and to 13 dB in *the satellite
panel*, the modem's settings for satellite contacts ([RC §3.1][rc-31]).
This note, like the calculations, says margin for the reserve so chosen.

*The energy rule* is the first result of the calculations. On stated
conditions, a margin of M dB covers any loss that leaves 10^(−M/10) of a
word's energy, whichever tones are lost ([CALC §1.1][calc-11],
[§1.2][calc-12]). The sixth condition was added late in the pass: the
surviving tones must still tell the words apart. At a 13 dB loss a word of
96 tones keeps five tones, and the wrong word nearest to it then shares
two of them at the median (2.2 dB of separation loss, 4.0 dB in one case
in ten), so a few-tone word is not protected by its energy alone at large
margins `[derived]`. Those figures are geometry for random draws of the
label equations, not a failure rate ([CALC §5][calc-5]).

The scales of the layout, from the [synthesis brief][syn-scales]. "Width"
is the number of words striped together, at most seven today, and only
some profiles stripe at all ([corrections][syn-corr]).

| Scale | Size | A loss of this length |
| --- | --- | --- |
| Tone | 16 ms to 1.28 s; thousands of seconds below 9 kHz | Shorter: attenuates every tone alike |
| Stripe (width × tone) | 0.1 s to 9 s at width seven | Between tone and stripe: falls on single tones of whichever words hold those slots |
| Word | 5 s, 20 s, 123 s, 1,024 s, hours | |
| Group span (width × word) | up to 143 s, 287 s, 573 s or 1,024 s by profile | Between stripe and group: costs every word of the group the same share |
| Message | one group up to seven words; then several groups | Longer than a group: removes whole words, which nothing rebuilds |

Where the losses of this note fall:

| Loss | One loss lasts | Falls at |
| --- | --- | --- |
| Wind flutter (220 to 1,900 MHz) | 0.1 to 1 s, every few seconds | Around a tone: inside a 1.28 s tone, many times a 16 ms tone |
| Walking multipath, 435 MHz | 0.07 to 0.2 s | Inside a long tone: 4.6 half-wavelength cells per 1.28 s tone, 18 per 5 s word |
| Walking multipath, 145 MHz | 0.2 to 0.6 s | About one long tone: 1.6 cells per 1.28 s tone, 6 per 5 s word, 150 per 123 s word |
| Walking multipath, 14 MHz | 2 to 6 s | Several long tones, up to a stripe; a 5 s word holds 0.6 cells, a 20 s word 2.4 |
| Standing still in a multipath null | As long as nothing moves; no bound was found | Any scale, up to the whole message and beyond |
| Tree shadow, walker, 1.5 GHz lengths | 0.2 s median; 2.5 to 3.7 s at 1 % | Tone to stripe |
| The same if lengths scale with wavelength | 145 MHz: 1.8 s median, 31 s at 1 %, 77 s at 0.1 % | Stripe at the median; 31 s and 77 s exceed a 20 s word and are 0.25 and 0.63 of a 123 s word |
| Crown or gap, walker | 5 to 8 s; 20 to 30 s | A word of 5 or 20 s; a share of a 123 s word |
| Crown, station standing under a pass (assumed rate; section 13) | 50 to 570 s | 0.4 to 4.6 words of 123 s; up to a whole group |
| Change of fading state (220 MHz) | Tens of seconds to minutes | Word to group |
| Stand; walking into forest | 200 to 300 s; about 5 to 12 minutes | A group span; a whole message of short words |
| Shower, drying, season | Minutes, hours, months | A message and longer |
| Median woodland loss, station at rest | The whole message | Outlasts any message |

Cell counts are from [script §9][vw-out]. The word counts in the crown row
are *derived here*: 50 and 570 s divided by 122.88 s. So are the shares in
the scaled tree-shadow row: 31 and 77 s divided by 122.88 s. The three
walking-multipath rows are `[derived]` mean fade lengths at the 10 dB and
3 dB thresholds, for a field assumed to be Rayleigh and a walker at
1.25 m/s. Nothing in them is measured ([VW §7.2][vw-72], [§9][vw-s9]).

1. **Short against a word:** wind flutter, walking multipath at 145 and
   435 MHz, and the median tree shadow. By the energy rule, on its stated
   conditions, a word is affected only through the total energy that
   arrives in it ([CALC §1.1][calc-11]). Fade depths here are relative to
   the mean power, so many fades inside one word take little beyond the
   steady loss. What remains is the variation of that total from word to
   word, larger the fewer separate fades a word spans. One condition of
   the rule matters at the shortest scale: a loss covering part of an
   interval the receiver integrates coherently costs more than its share,
   6.02 dB for half an interval instead of 3.01 dB
   ([CALC §1.2][calc-12]). That interval is one look, the stretch the
   receiver integrates coherently before it adds energies, and not a
   whole tone. A look is 16 ms, or 32 ms on the waveforms whose tone
   frequencies are 31.25 Hz apart ([RC §2.3][rc-23]), and the 1.28 s tone
   flown on 26 December 2026 is 40 looks of 32 ms ([RC §2.6][rc-26]). A
   fade of 0.1 to 0.6 s covers 3 to 19 such looks (*derived here*: 0.1
   and 0.6 s divided by 0.032 s). Inside a long tone it therefore costs
   its share of the tone. The doubled cost falls only on a look that the
   fade covers in part, or on a longer coherent window on paths where the
   receiver uses one; the [research brief][brief-modem] says it has
   coherent branches where the path allows.
2. **From about one tone to one stripe long:** walking at 145 MHz against
   1.28 s tones (0.2 to 0.6 s, about one tone), and walking at HF against
   the same tones (2 to 6 s, several tones). For four words of 96 tones
   the calculations bound the worst word's shortfall at 1.91 dB when half
   the message is lost in a pattern scattered over single tones, and at
   0.54 dB for 64 words of 1,280 tones, each exceeded with probability at
   most 10⁻³ `[bound]` ([CALC §4.2][calc-42]). The bound holds for words
   sent in stripes whose order is drawn independently for each stripe,
   and for a loss that does not depend on that placement
   ([CALC §4.1][calc-41]). It treats a tone as kept or lost.
   Fading attenuates in part, and the calculations place real fades
   between "every tone alike" and that bound ([CALC §4.4][calc-44]).
3. **Comparable with a word or a group of seven words:** crowns and gaps
   for a walker; a crown for a station standing under a pass; changes of
   fading state; walking multipath at HF against words of 5 to 20 s; the
   tail of tree shadows if their lengths scale with wavelength. These are
   partial losses. An average tree scaled to 435 MHz, 5 to 8 dB, leaves 16
   to 32 % of the power (*derived here*: 10^(−0.8) and 10^(−0.5)). On the
   rule's conditions a word wholly behind it is covered by a margin at
   least that large: by the satellite panel's default of 13 dB, not by the
   planner's own default of 3 dB ([corrections][syn-corr]). The largest
   tree measured, 19.9 dB at 870 MHz, exceeds 13 dB; its scaled values at
   435 MHz, 10 to 14 dB, straddle it.
4. **Comparable with a whole message, or longer:** stands, walking into
   forest, showers, and the steady loss for a station at rest. When the
   obstruction is slow against the message, the calculations find that
   nothing helps but margin and time ([CALC §3][calc-3]). The steady loss
   is then a subtraction from margin: up to 11 dB at 145 MHz and 18 dB at
   435 MHz `[modelled]`.
5. **No bound on duration: standing still in a multipath null.** A
   stationary handheld station in a null stays there; only wind, the
   walker or the satellite's motion ends the fade `[review inference]`
   ([VW §10][vw-s10], item 8). If the field is Rayleigh, the level is
   more than 10 dB below the mean power at 9.5 % of positions and more
   than 20 dB below it at 1.0 % `[derived]`; reading the shares of time
   of section 4.1 as shares of positions is this note's step. While
   nothing moves the loss is steady, so it can outlast a message, and it
   then acts like the steady loss of item 4.
6. **Not one steady process.** A third of six-minute records at 220 MHz
   changed character, so a long word or a group cannot be assumed to see
   one fading state ([VW §10][vw-s10]).
7. **No bound from evidence.** For wind at 145 MHz the light-wind data
   point to a fraction of a decibel and the storm data to Rayleigh fading.

**Check against the calculations.** No figure of the review and no figure
of the calculations address the same quantity, so there is no numerical
disagreement to report. The calculations' sixth condition and their
section 5 were added after this note was first written; the paragraph on
the energy rule above takes them up. One point bears on their use. The
delivery calculation draws obstruction lengths from an exponential law and
says itself that measured ones are long-tailed ([CALC, limits][calc-not]). The
tree-shadow lengths here are lognormal and the clear runs follow a power
law, both long-tailed, at 1.5 GHz. Its delivery figures are therefore not
a model of tree shadowing.

## 12. Contradictions in the evidence

The review lists 16 ([VW §14][vw-s14]). None is dropped.

| # | What disagrees | How it stands |
| ---: | --- | --- |
| 1 | K at VHF spans 34 dB: 31.4 dB at 220 MHz against −3.19 dB at 240 MHz | The geometries differ in every respect. A range, not a conflict; wind fading at VHF has no single value |
| 2 | In the storm data K is lower at 240 MHz (−3.19 dB) than at 700 MHz (−1.99 dB), against the trend elsewhere | 1.2 dB between two near-Rayleigh states; may be within estimation error, which was not available |
| 3 | K against wind speed: exponential, inverse, linear and none are all reported | Not conclusive |
| 4 | Rate against carrier frequency: equal at 220, 850 and 1,900 MHz; models and the 10 ms drop-outs at 38 to 42 GHz imply growth | Both can hold if mechanisms differ; no opened source measures the transition |
| 5 | Wet foliage: 1 to 1.5 dB (462 MHz), 8 and 14 dB (240 and 700 MHz, storm), 29 to 32 dB (1,900 MHz, second-hand), little difference (37 GHz) | The 1,900 MHz figure is three to ten times the 700 MHz storm figure per metre; not to be used without the original |
| 6 | Per-metre figures differ about eightfold: 1.3 dB/m (single trees, 870 MHz), 0.3 dB/m (800 MHz), 0.17 dB/m (woodland, 949 MHz) | Partly the definition of path length, partly one crown against a stand with gaps. A per-metre constant must not be moved between geometries |
| 7 | The Recommendation's one-tree rule gives about 2 dB for a 10 m crown at 870 MHz; the measured average is 10.6 dB | The Recommendation says its rule overestimates; the measurements say it underestimates five- to sixfold on elevated paths |
| 8 | The exponential scaling law is quoted with constants 1.173 and 1.5 | At 145 MHz the square-root and exponential laws give 4.3 and 1.0 dB for the average tree |
| 9 | The handbook calls clear-run lengths of 0.22 and 0.18 m the "90 %" points | By its own equation they are the 50 % points; the 90 % points are 0.08 and 0.09 m. The 10 % values agree. The review uses the equation |
| 10 | A standard says the field in forest is about Rayleigh; other sources find separated antennas correlated at VHF | Unresolved; Rayleigh is the conservative assumption |
| 11 | The research brief names turbulence interacting with vegetation | The measurements support wind moving vegetation; refractive turbulence is negligible. "Walking through a forested area" is supported, with derived durations only |
| 12 | The weather paper is cited elsewhere as volume 58 number 9, May 2009 | The paper's own header says number 8, October 2009, pages 4023 to 4030; it was read in a third-party reproduction |
| 13 | The same paper gives 8 and 14 dB, and 43.7 and 62.2 dB/km (17.5 and 24.9 dB over 400 m), for the storm | Not explained in the text read; small sample. Treat 8 to 17.5 dB at 240 MHz as the range |
| 14 | The reviewer's scope named three authors for one literature review | The paper as opened has two, Meng and Lee |
| 15 | "60 % loss" and "90 % loss" under canopy | From slides; may be of power or of carrier-to-noise density in decibels; affected by the receiver's detection threshold |
| 16 | Values read from plots | The interpolated line misses the Recommendation's own 105.9 MHz entry by a factor of two |

Noticed while writing this note, and not in the review's list:

17. The review's opening labels the per-metre values at 145 and 435 MHz
    `[standard, read from a plot]`. Its section 2.3 labels them `[derived
    from a plot reading]`, because they are interpolated between readings
    at 30 MHz and 1 GHz. This note uses the weaker label.
18. "Severe" means two standard deviations at 220 MHz and one at 850 MHz
    (section 1).
19. The review gives the slow fades at 220 MHz a duration under a
    `[measured]` label. The source table as the review reproduces it holds
    shares of records only, so the duration could not be traced further.
20. The review says all its arithmetic is in its script. The crossing
    times for a standing station are not in the script output. Recomputed,
    they agree: 48 to 573 s for a 5 m crown and 1.9 to 23 s for a 0.2 m
    limb (*derived here*: size divided by the angular rate in radians per
    second times a distance of 10 to 20 m).
21. The review's section 8.4 puts clear-air turbulence at a tenth of a
    decibel above about 5 degrees. Its own table gives 0.21 dB at 435.5 MHz
    at 5 degrees in humid tropical air.

Found when this note was checked against its sources ([audit][audit]):

22. Troposphere at 400 MHz, between two notes of this pass. Section 7
    gives five-minute rms values of 0.14 to 0.55 dB below 1 degree and
    0.13 to 0.4 dB at 1 to 2 degrees, which the vegetation review read
    from the plots of the scanned report. [Note 40][n40s-8] takes from the
    satellite-path review, which read a text extract of the same report,
    1 to 10 dB rms below 2 degrees with the band not named in the sentence
    extracted ([SP §5.2][sp-52]). The same extract puts the large swings
    at 7.3 GHz (11 dB peak to peak at 2 degrees) and calls the slow
    401 MHz variation below 1 degree mainly ground reflection. The 1 to
    10 dB is therefore not established as a depth at 400 MHz, and the
    figures of section 7 stand for that band. The two reviews also
    describe the campaign differently, as 19 data sets and as 37 days,
    with 458 hours in both; the two need not conflict.
23. The script output scales the 400 MHz values below 2 degrees by the
    seven-twelfths law. The review's section 8.2 says the data agree with
    that law only above 2 to 3 degrees, and its section 8.3 scales the 2
    to 4.5 degree row alone. Section 7 marks the two lower rows.
24. The review's opening and its section 9 label the tree-shadow fade
    lengths `[measured]`, the 3.7 m length at 1 % among them. Its section
    7.3 labels only the fitted median and spread `[measured]`, and the
    10 %, 1 % and 0.1 % lengths `[derived]` from that fit. This note uses
    the weaker label.
25. The review's section 9 says the fade rate at 240 MHz was "not
    reported". Its section 5.3 says the rate was not available in the
    text read, whose tables were not legible, and that the sampling would
    have supported one. This note follows section 5.3.
26. The review's section 9 labels its severe wind case at 220 MHz, a 1 %
    fade of 2 dB, `[measured; depths derived]`. By its section 5.2 the K
    behind that case is the measured mean less two measured spreads; no
    site with that K is reported (section 3).

## 13. What this note does not establish

From the review's closing section ([VW §11][vw-s11]), in full:

- The depth, rate or duration of wind-driven fading through vegetation at
  145 MHz or at any HF frequency. The nearest measurements are at 220 and
  240 MHz.
- The rate of fading in strong wind at any frequency below 2.5 GHz. The
  220 MHz rates are for winds below 15 km/h; the 240 MHz storm data give
  depth only.
- The separate effects of strong wind without rain and of rain without
  wind at VHF. The per-class tables of the weather paper were not legible.
- A measured distribution of the durations of single wind fades at any
  frequency. The sources give K factors, rates and mean durations from a
  formula.
- Any spatial fading statistic (decorrelation distance, fade length, clear
  length) for a pedestrian inside forest at HF, VHF or UHF.
- The loss of one tree, or of a closed canopy, on an elevated path at
  145 MHz. The scaling laws were tested only down to 870 MHz, and the one
  direct statement for 50 to 400 MHz is an abstract with a tenfold range.
- Whether fade lengths under trees scale with wavelength or stay fixed in
  metres below 1.3 GHz.
- Any effect of vegetation on HF beyond an extrapolated per-metre loss; in
  particular coupling between an HF antenna and nearby trunks.
- The behaviour of snow- or ice-loaded foliage.
- Statistics for temperate forest in a gale. The storm data are from a
  tropical palm plantation, the light-wind data from a Canadian suburb.
- Anything about gust-by-gust correlation between wind and fading; no
  source opened measured wind at the trees with a resolution of seconds.
- The duration of loss of lock for satellite navigation receivers under
  canopy.
- That the plotted per-metre values of the Recommendation apply to any
  particular forest; it calls them only typical.

Also not found, from the body of the review:

- In Recommendation ITU-R P.833-10: any wind measurement below 38 GHz, a
  table of K against wind speed, fade-duration statistics below 38 GHz, a
  figure for wet foliage at VHF or UHF, anything below 30 MHz, or the
  frequency range of its slant-path fit ([VW §2.7][vw-27], [§2.4][vw-24]).
- A measurement of vegetation loss or fading below 25 MHz. The 25 MHz data
  were seen only as search snippets ([VW §3.6][vw-36]).
- A measurement showing that leaves matter less below 870 MHz.
- In the weather paper: K for each weather class, and any crossing rate,
  fade duration or spectrum ([VW §5.3][vw-53]).
- The K factor along a walk in forest, and a source for the distribution
  of deep-fade lengths in the classical theory ([VW §7.5][vw-75],
  [§7.2][vw-72]).
- A source for the frequency range of the Weissberger model, the first of
  the two unverified inputs of section 1.
- A measured angular rate of the line of sight, the second of those
  inputs. The satellite-path review states no such rate. Its tables of
  pass geometry give one for an overhead pass, where the direction
  changes in elevation only (*derived here*: degrees climbed divided by
  seconds taken). At 1,340 km, the height that stands for the satellite
  RS-44 of the recent tests, the satellite reaches 5, 10, 20 and 30
  degrees 88, 164, 285 and 374 s after it rises ([SP §2.3][sp-23]): 0.06
  to 0.11 degrees per second. It then spends 8.9 minutes above 30 degrees
  ([SP §2.1][sp-21]), 120 degrees of arc at 0.22 degrees per second on
  average. Those averages lie inside the assumed 0.05 to 0.3. The rate at
  the zenith itself is above the average for that arc and was not worked
  out. At 500 km the same sums give 0.07 to 0.22 degrees per second below
  30 degrees (70, 125, 198 and 243 s) and 0.57 on average above it (120
  degrees in 3.5 minutes), nearly twice the top of the range. The 50 to
  570 s per crown is therefore supported for a satellite near RS-44's
  height, and a lower satellite near the zenith crosses a crown faster
  than the range allows. These rates are `[derived]` from a spherical
  Earth and circular orbits. One rate in that review is labelled
  `[measured]`: on the passes of one satellite over Alaska the angle
  between the line of sight and the magnetic field shell changed by 3 to
  7 degrees in 20 s ([SP §6.2][sp-62]), which is 0.15 to 0.35 degrees per
  second (*derived here*: divided by 20 s). Passes that are not overhead
  were not checked.

Sources the review names but did not open are listed in full in
[VW §13][vw-s13]. Those most likely to hold what is missing here:

- Oestges and others (2009), 1.9 GHz, links of roughly 40 to 110 m in
  forest: the paper most likely to hold pedestrian-scale fading data at a
  nearby frequency. Abstract only ([VW §7.6][vw-76]).
- Hicks and Sykes (1972), said to hold VHF distance-correlation functions
  from Thai forest, and the Jansky and Bailey reports on Thai forest from
  25 MHz up. Not opened; search snippets only.
- Cheffena and Ekman (2009), a model of swaying vegetation with crossing
  rates and fade durations. Three addresses failed.
- Hashim and Stavrou (2006) and Hashim's thesis on wind and vegetation;
  Joshi and others (2005). Abstracts only.
- The two 870 MHz single-tree papers (Vogel and Goldhirsh 1986; Goldhirsh
  and Vogel 1987). Known through the handbook.
- The original Weissberger report (1981), and Recommendation ITU-R P.681
  on land mobile-satellite propagation. Not opened.

Everything reported here from Tamir, Burrows, Tewari, Low, Evans,
Butterworth, Cavdar, Pelet and the other papers on wind above 2 GHz is
second-hand through the two literature reviews or the handbook.

## 14. Open questions

Searches the review did not run, for lack of budget ([VW §12][vw-s12]):

1. Recommendation ITU-R P.681, which carries the roadside-tree shadowing
   and fade-duration models in their current form.
2. Kovacs, Eggers and Olesen on the forest channel at VHF and UHF, and any
   pedestrian or manpack measurements in forest (tactical radio at 30 to
   88 MHz).
3. Tree sway mechanics: natural frequencies and amplitudes of trunks and
   branches against wind speed, which would give the fade rate
   independently of radio measurements.
4. Loss-of-lock durations for satellite navigation receivers in forest.
5. Trees and HF: trees as HF antennas, HF antennas under canopy.
6. Snow and ice on foliage at VHF and UHF.
7. Operator reports of working low-orbit satellites at 145 and 435 MHz
   from under trees.
8. Radar clutter spectra of wind-blown trees at VHF and UHF, a direct
   measurement of how fast moving vegetation shifts a signal.
9. The original Weissberger report and its stated frequency range.

Questions this note adds:

10. What is the angular rate of the line of sight during the passes this
    modem uses? The 50 to 570 s per crown rests on it. Geometry supports
    the assumed range for an overhead pass at RS-44's height (section
    13). Passes that are not overhead, lower satellites near the zenith
    and a measured rate remain open.
11. How deep and how fast is wind fading at 145 and 435 MHz with a low
    antenna inside temperate forest, in a gale without rain?
12. Do fade lengths under trees stay fixed in metres or grow with
    wavelength at 145 and 435 MHz?
13. How long do the slow fades and changes of state at 220 MHz last? The
    source table gives shares of records only.

[vw]: reviews/review-vegetation-wind-and-forest-paths.md
[vw-out]: reviews/scripts/review-vegetation-wind-and-forest-paths.out.txt
[calc]: calc/README.md
[vw-12]: reviews/review-vegetation-wind-and-forest-paths.md#12-evidence-labels
[vw-13]: reviews/review-vegetation-wind-and-forest-paths.md#13-terms
[vw-14]: reviews/review-vegetation-wind-and-forest-paths.md#14-sources-and-how-each-was-read
[vw-15]: reviews/review-vegetation-wind-and-forest-paths.md#15-arithmetic
[vw-22]: reviews/review-vegetation-wind-and-forest-paths.md#22-one-terminal-inside-woodland
[vw-23]: reviews/review-vegetation-wind-and-forest-paths.md#23-what-these-give-at-145-and-435-mhz
[vw-24]: reviews/review-vegetation-wind-and-forest-paths.md#24-slant-paths-through-woodland
[vw-25]: reviews/review-vegetation-wind-and-forest-paths.md#25-a-single-tree-or-a-small-stand
[vw-26]: reviews/review-vegetation-wind-and-forest-paths.md#26-what-p833-10-says-about-wind
[vw-27]: reviews/review-vegetation-wind-and-forest-paths.md#27-what-p833-10-does-not-contain
[vw-31]: reviews/review-vegetation-wind-and-forest-paths.md#31-the-lateral-wave
[vw-32]: reviews/review-vegetation-wind-and-forest-paths.md#32-empirical-decay-models-and-where-they-were-fitted
[vw-34]: reviews/review-vegetation-wind-and-forest-paths.md#34-polarization
[vw-35]: reviews/review-vegetation-wind-and-forest-paths.md#35-antenna-height-and-diversity
[vw-36]: reviews/review-vegetation-wind-and-forest-paths.md#36-hf
[vw-41]: reviews/review-vegetation-wind-and-forest-paths.md#41-one-tree-at-870-mhz
[vw-42]: reviews/review-vegetation-wind-and-forest-paths.md#42-leaves-against-wood
[vw-43]: reviews/review-vegetation-wind-and-forest-paths.md#43-frequency-scaling-and-how-far-down-it-was-tested
[vw-44]: reviews/review-vegetation-wind-and-forest-paths.md#44-the-only-direct-statement-for-50-to-400-mhz
[vw-45]: reviews/review-vegetation-wind-and-forest-paths.md#45-why-the-low-frequency-end-is-uncertain-obstacle-size-against-wavelength
[vw-46]: reviews/review-vegetation-wind-and-forest-paths.md#46-satellite-navigation-receivers-under-canopy
[vw-51]: reviews/review-vegetation-wind-and-forest-paths.md#51-the-mechanism
[vw-52]: reviews/review-vegetation-wind-and-forest-paths.md#52-220-850-and-1900-mhz-in-a-leafy-suburb-slm
[vw-53]: reviews/review-vegetation-wind-and-forest-paths.md#53-240-and-700-mhz-inside-a-plantation-in-tropical-weather-mln-tvt
[vw-54]: reviews/review-vegetation-wind-and-forest-paths.md#54-higher-frequencies
[vw-55]: reviews/review-vegetation-wind-and-forest-paths.md#55-does-the-depth-depend-on-wind-speed
[vw-56]: reviews/review-vegetation-wind-and-forest-paths.md#56-milliseconds-seconds-or-minutes
[vw-57]: reviews/review-vegetation-wind-and-forest-paths.md#57-gusts-and-non-stationarity
[vw-58]: reviews/review-vegetation-wind-and-forest-paths.md#58-where-the-lowest-measurement-is-and-the-extrapolation-to-145-mhz-and-hf
[vw-s6]: reviews/review-vegetation-wind-and-forest-paths.md#6-wet-and-seasonal-foliage
[vw-71]: reviews/review-vegetation-wind-and-forest-paths.md#71-two-regimes
[vw-72]: reviews/review-vegetation-wind-and-forest-paths.md#72-the-multipath-pattern-at-walking-speed
[vw-73]: reviews/review-vegetation-wind-and-forest-paths.md#73-shadowing-by-individual-trees-measured-fade-and-non-fade-lengths
[vw-74]: reviews/review-vegetation-wind-and-forest-paths.md#74-the-dimensions-of-the-forest-itself
[vw-75]: reviews/review-vegetation-wind-and-forest-paths.md#75-is-the-field-inside-a-forest-really-rayleigh-at-vhf
[vw-76]: reviews/review-vegetation-wind-and-forest-paths.md#76-what-was-not-found
[vw-81]: reviews/review-vegetation-wind-and-forest-paths.md#81-the-standard
[vw-82]: reviews/review-vegetation-wind-and-forest-paths.md#82-a-measurement-at-400-mhz
[vw-83]: reviews/review-vegetation-wind-and-forest-paths.md#83-values-for-145-and-435-mhz
[vw-84]: reviews/review-vegetation-wind-and-forest-paths.md#84-what-this-means-for-the-phrase-in-the-brief
[vw-s9]: reviews/review-vegetation-wind-and-forest-paths.md#9-from-moderate-to-worst-case-with-time-scales
[vw-s10]: reviews/review-vegetation-wind-and-forest-paths.md#10-what-the-evidence-favours-or-rules-out-review-inference
[vw-s11]: reviews/review-vegetation-wind-and-forest-paths.md#11-what-this-review-does-not-establish
[vw-s12]: reviews/review-vegetation-wind-and-forest-paths.md#12-searches-not-run
[vw-s13]: reviews/review-vegetation-wind-and-forest-paths.md#13-sources-named-but-not-opened
[vw-s14]: reviews/review-vegetation-wind-and-forest-paths.md#14-contradictions-and-doubts
[calc-11]: calc/README.md#11-statement
[calc-12]: calc/README.md#12-conditions
[calc-3]: calc/README.md#3-delivery-through-random-obstruction
[calc-41]: calc/README.md#41-model-and-bound
[calc-42]: calc/README.md#42-results
[calc-44]: calc/README.md#44-what-follows-and-what-does-not
[calc-5]: calc/README.md#5-how-many-labels-must-survive
[calc-not]: calc/README.md#what-these-calculations-do-not-establish
[syn-scales]: reviews/synthesis-brief.md#scales-of-the-layout-for-the-closing-section-of-each-note
[syn-corr]: reviews/synthesis-brief.md#corrections-to-the-research-brief
[brief-modem]: reviews/research-brief.md#the-modem-as-far-as-a-reviewer-needs-it
[audit]: reviews/audit-notes-30-40.md
[rc]: reviews/review-repository-interleaving-and-field-evidence.md
[rc-23]: reviews/review-repository-interleaving-and-field-evidence.md#23-the-width-rule
[rc-26]: reviews/review-repository-interleaving-and-field-evidence.md#26-worked-examples
[rc-31]: reviews/review-repository-interleaving-and-field-evidence.md#31-what-margin-and-reserve-mean
[sp]: reviews/review-satellite-path-interruption-time-structure.md
[sp-21]: reviews/review-satellite-path-interruption-time-structure.md#21-how-long-a-pass-is-and-how-much-of-it-is-low
[sp-23]: reviews/review-satellite-path-interruption-time-structure.md#23-clearing-a-mask-rising-over-terrain
[sp-52]: reviews/review-satellite-path-interruption-time-structure.md#52-troposphere
[sp-62]: reviews/review-satellite-path-interruption-time-structure.md#62-auroral-and-sub-auroral-passes
[n40s-8]: 40-satellite-paths.md#8-at-the-station-ground-reflection-site-and-troposphere
[n40e-quiet]: ../../satellite/Fable-5.2/40-propagation-fading-and-noise.md#quiet-mid-latitude
[p833]: https://www.itu.int/rec/R-REC-P.833/en
[p1406]: https://www.itu.int/rec/R-REC-P.1406/en
[p618]: https://www.itu.int/rec/R-REC-P.618/en
[p453]: https://www.itu.int/rec/R-REC-P.453/en
[slm]: https://rsl.ece.ubc.ca/papers/SivertsenLiouMichelson2010.pdf
[mln-tvt]: https://www.readkong.com/page/the-effects-of-tropical-weather-on-radio-wave-propagation-9549581
[ml105]: https://www.jpier.org/issues/volume.html?paper=10042605
[mlnb17]: https://www.jpier.org/issues/volume.html?paper=09071901
[gv98]: https://courses.ece.ubc.ca/571s/MobSatSysHandbook.pdf
[vh]: https://its.ntia.gov/media/30368/vog_abs.pdf
[cr76]: https://www.ll.mit.edu/r-d/publications/low-elevation-angle-measurement-limitations-imposed-troposphere-and-analysis
[nasa23]: https://ntrs.nasa.gov/citations/20230005348
