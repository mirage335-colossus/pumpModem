# Vegetation, wind and forest paths: attenuation and its variation in time and along a walk

26 December 2026 · evidence review (abbreviation VW) · research only: no modem
code, interface or planner value is changed

This review reports what the literature measured about trees and forest on a
narrowband radio path from HF to UHF: how much they attenuate, how the
attenuation varies in time when wind moves the vegetation, how it varies along
a path when a person walks, what wet and seasonal foliage add, and whether
turbulence in the clear lower atmosphere matters by itself at these
frequencies. The main findings are these.

- **Trees attenuate less as frequency falls, and a long horizontal path in
  forest saturates.** Recommendation ITU-R P.833-10 gives a typical woodland
  loss of about 0.03 to 0.06 dB per metre at 145 MHz and 0.09 to 0.12 dB per
  metre at 435 MHz `[standard, read from a plot]`, with a ceiling of about
  11 dB and 18 dB `[derived from the standard's fitted law]` because energy
  travelling over the tree tops takes over.
- **The lowest frequency at which the depth and the rate of wind-driven
  fading were both found measured is 220 MHz.** There, in light wind, the
  fading is shallower than 1 dB at a typical site and its rate is 1 to 2 Hz,
  the same rate as at 850 and 1,900 MHz `[measured]`. At 240 MHz inside a
  plantation, heavy rain with strong wind brought the fading close to the
  Rayleigh distribution, which means 10 dB fades for about 9 % of the time
  `[measured K factor; share of time derived]`. **No measurement of wind
  fading through vegetation at 145 MHz or at HF was found.**
- **For a walker the fade spacing is set by the wavelength**: about 0.8 s at
  145 MHz, 0.3 s at 435 MHz and 8.5 s at 14 MHz at 1.25 m/s `[derived]`.
  Shadowing by individual trees is superimposed, with measured fade lengths
  of 0.2 m (median) to 3.7 m (1 %) at 1.5 GHz `[measured]`, which a walker
  crosses in 0.15 s to 4 s `[derived]`.
- **On an elevated (satellite) path one tree in leaf cost about 11 dB on
  average and up to about 20 dB at 870 MHz** `[measured]`. Nothing opened
  tested the frequency scaling below 870 MHz; two published laws carried down
  to 145 MHz disagree by a factor of four `[derived, outside the tested
  range]`.
- **Turbulence in clear air, without vegetation, is negligible at 145 and
  435 MHz** above a few degrees of elevation: at 400 MHz the measured
  fluctuation was 0.2 dB rms or less above 2 degrees and at the receiver
  noise floor at 33 to 37 degrees `[measured, read from a plot]`.

## 1 Scope, labels, terms and sources

### 1.1 Scope

The frequencies of interest are HF (3 to 30 MHz), 145 MHz and 435 MHz. Most
measurements of vegetation were made at 800 MHz and above, so this review
states for every figure the frequency at which it was measured and marks every
figure carried to a lower frequency as scaled. Blockage by terrain and
buildings, the human body, satellite spin and the ionosphere are covered by
other reviews of this pass and appear here only where a source mixes them
with vegetation.

### 1.2 Evidence labels

Every figure carries one of the labels of the research brief: `[measured]`,
`[derived]` (arithmetic from stated inputs, by the source or by this review),
`[modelled]`, `[standard]` (a Recommendation), `[review inference]`. "Read
from a plot" means this reviewer took the value from a printed figure, with a
reading error of roughly 20 %. "Second-hand" means the figure is taken from a
source that cites the original, and the citing source is named. "Abstract
only" means only the abstract or an index entry was read.

### 1.3 Terms

- **Specific attenuation** is the loss in decibels per metre of path inside
  vegetation.
- **Excess attenuation** is the loss added by vegetation to the loss the same
  path would have without it.
- **Lateral wave** is energy that leaves the forest at a shallow angle, runs
  along the boundary between the tree tops and the air, and re-enters the
  forest near the receiver. Over a long path it is weaker than a path through
  free space but stronger than the heavily absorbed direct path through the
  trunks and foliage.
- **Rician fading** describes a signal made of one steady component and many
  small scattered components. The **K factor** is the ratio of the power in
  the steady component to the power in the scattered components, here always
  in decibels. A large K (20 dB and above) means the level hardly moves. K of
  0 dB or below is close to **Rayleigh fading**, the limiting case with no
  steady component, in which the level is more than 10 dB below its mean
  power for 9.5 % of the time and more than 20 dB below it for 1 %
  `[derived, script section 7]`.
- **Level crossing rate** is how many times per second the level falls
  through a stated threshold. **Mean fade duration** is the average length of
  the intervals spent below the threshold. The share of time below the
  threshold is the product of the two.
- **Effective maximum Doppler frequency** is a single number, in hertz, that
  summarises how fast a fixed link fades. It is the Doppler frequency that
  would give the observed crossing rate in the classical moving-receiver
  formula. A value of 1 Hz means the level changes appreciably over a few
  tenths of a second.
- **Shadowing** is the slower variation of the local average level as
  obstacles come between the two ends, as opposed to the fast variation
  caused by the interference of several arriving waves (**multipath fading**).
- **Elevation** is the angle of the path above the horizontal.

### 1.4 Sources and how each was read

| Key | Source | How read |
| --- | --- | --- |
| P833 | Recommendation ITU-R P.833-10, "Attenuation in vegetation", September 2021. <https://www.itu.int/rec/R-REC-P.833/en> | opened, in full |
| P618 | Recommendation ITU-R P.618-14, "Propagation data and prediction methods required for the design of Earth-space telecommunication systems", August 2023. <https://www.itu.int/rec/R-REC-P.618/en> | opened, sections 2.3 and 2.4 and Table 2 |
| P453 | Recommendation ITU-R P.453-14, "The radio refractive index: its formula and refractivity data", August 2019. <https://www.itu.int/rec/R-REC-P.453/en> | opened, formula section |
| P1406 | Recommendation ITU-R P.1406-2, "Propagation effects relating to terrestrial land mobile and broadcasting services in the VHF and UHF bands", July 2015. <https://www.itu.int/rec/R-REC-P.1406/en> | opened, sections 3.2 to 3.4 |
| SLM | A. Sivertsen, A. Liou, D. G. Michelson, "Depth and Rate of Fading on Fixed Wireless Channels between 200 MHz and 2 GHz in Suburban Macrocell Environments", IEEE Transactions on Antennas and Propagation, 2010 (authors' final manuscript AP0904-0381; volume and pages are not on the copy read). <https://rsl.ece.ubc.ca/papers/SivertsenLiouMichelson2010.pdf> | opened, in full |
| MLN-TVT | Y. S. Meng, Y. H. Lee, B. C. Ng, "The Effects of Tropical Weather on Radio-Wave Propagation Over Foliage Channel", IEEE Transactions on Vehicular Technology, volume 58, number 8, October 2009, pages 4023-4030 (pages from the running headers of the reproduction; DOI as printed on the reproduced paper: 10.1109/TVT.2009.2021480; a citing review gives a different issue, see section 14). | opened as a third-party text reproduction at <https://www.readkong.com/page/the-effects-of-tropical-weather-on-radio-wave-propagation-9549581>; Tables I to III were not legible |
| ML-105 | Y. S. Meng, Y. H. Lee, "Investigations of foliage effect on modern wireless communication systems: a review", Progress In Electromagnetics Research 105, 313-332, 2010. DOI 10.2528/PIER10042605 (seen on the journal page). <https://www.jpier.org/issues/volume.html?paper=10042605> | opened, in full |
| MLN-B17 | Y. S. Meng, Y. H. Lee, B. C. Ng, "Study of propagation loss prediction in forest environment", Progress In Electromagnetics Research B 17, 117-133, 2009. DOI 10.2528/PIERB09071901 (seen on the journal page). <https://www.jpier.org/issues/volume.html?paper=09071901> | opened, in full |
| GV98 | J. Goldhirsh, W. J. Vogel, "Handbook of Propagation Effects for Vehicular and Personal Mobile Satellite Systems: Overview of Experimental and Modeling Results", report A2A-98-U-0-021 (APL) / EERL-98-12A (EERL), December 1998. <https://courses.ece.ubc.ca/571s/MobSatSysHandbook.pdf> | opened: chapter 2 in full, parts of chapters 3 and 5 |
| VH | W. J. Vogel, G. H. Hagn, "Effects of Trees on Slant Propagation Paths", abstract of a presentation, hosted by the Institute for Telecommunication Sciences; the file carries no date (about 1999). <https://its.ntia.gov/media/30368/vog_abs.pdf> | abstract only (the abstract is all that the file contains) |
| CR76 | R. K. Crane, "Low Elevation Angle Measurement Limitations Imposed by the Troposphere: An Analysis of Scintillation Observations Made at Haystack and Millstone", MIT Lincoln Laboratory Technical Report 518, 18 May 1976. <https://www.ll.mit.edu/r-d/publications/low-elevation-angle-measurement-limitations-imposed-troposphere-and-analysis> (report file: <https://archive.ll.mit.edu/mission/aviation/publications/publication-files/technical_reports/Crane_1976_TR-518_WW-18359.pdf>) | opened as a scanned report: contents, introduction, observations (pages 10 and 11), analysis (pages 28 to 30), conclusions |
| NASA23 | E. Moore, Rymer, Glover, Ozturk, "Predicting GPS Fidelity in Heavily Forested Areas", presentation at IEEE/ION PLANS 2023, NASA Technical Reports Server document 20230005348. <https://ntrs.nasa.gov/citations/20230005348> | opened: the slides only |
| JOSHI | G. G. Joshi, C. B. Dietrich, C. R. Anderson, W. G. Newhall, W. A. Davis, J. Isaacs, G. Barnett, "Near-ground channel measurements over line-of-sight and forested paths", IEE Proceedings Microwaves, Antennas and Propagation 152(6), 589-596, 2005. | abstract only; one figure second-hand through MLN-B17 |
| HS | M. H. Hashim, S. Stavrou, "Measurements and modelling of wind influence on radiowave propagation through vegetation", IEEE Transactions on Wireless Communications 5(5), 1055-1064, 2006; and M. H. Hashim, "Dynamic Impact of Vegetation on Wireless Communication Systems", doctoral thesis, University of Surrey, 2005. | abstract only for both; second-hand through ML-105 |
| OVV | C. Oestges, B. Montenegro Villacieros, D. Vanhoenacker-Janvier, "Radio Channel Characterization for Moderate Antenna Heights in Forest Areas", IEEE Transactions on Vehicular Technology 58(8), 4031-4035, 2009. | abstract only |
| MLN-TWC | Y. S. Meng, Y. H. Lee, B. C. Ng, "Study of the diversity reception in a forested environment", IEEE Transactions on Wireless Communications 8(5), 2302-2305, 2009. | abstract only |
| LEO25 | N. Leonor, T. Fernandes, M. García Sánchez, R. Caldeirinha, "A 3D ray-tracing based model for radiowave simulations in vegetated environments with wind-induced dynamics", Frontiers in Antennas and Propagation 3, 2025. DOI 10.3389/fanpr.2025.1417976 (as given on the article page fetched). | opened through a page summary only |

Sources known only through the reference lists or the text of those above
(Tamir 1967 and 1977, Weissberger 1981, Pelet, Salt and Wells 2004, Perras
and Bouchard 2002, Crosby and others 2005, Cheffena and Ekman 2009, Vogel and
Goldhirsh 1986, Goldhirsh and Vogel 1987, Jansky and Bailey, and others) are
listed with their status in section 13.

### 1.5 Arithmetic

All arithmetic of this review is in
[`scripts/review-vegetation-wind-and-forest-paths.py`](scripts/review-vegetation-wind-and-forest-paths.py),
a standard-library Python 3 program run with `python3 -I`; its output is
[`scripts/review-vegetation-wind-and-forest-paths.out.txt`](scripts/review-vegetation-wind-and-forest-paths.out.txt).
The output is theoretical: it evaluates published formulas and converts
measured distances to times. "Script section N" below refers to the numbered
block of that output. The band centres used are 14.1, 145.9 and 435.5 MHz.

## 2 Steady attenuation by woodland: Recommendation ITU-R P.833-10

### 2.1 Status and range

P.833-10 (September 2021) is the version in force; earlier versions from
P.833-1 (1994) to P.833-9 (2016) are superseded `[standard]`. Its Annex 1
describes models "addressing a frequency range from 30 MHz to 100 GHz". HF
below 30 MHz is outside the Recommendation.

### 2.2 One terminal inside woodland

For a path on which one end is inside woodland and the other outside, the
excess attenuation is `[standard, equation (1)]`

    A_ev = A_m · [1 − exp(−d · γ / A_m)]

where `d` is the length of path inside the woodland in metres, `γ` is the
specific attenuation for very short paths in dB/m and `A_m` is the maximum
attenuation in dB. The Recommendation says that `A_m` "is equivalent to the
clutter loss" quoted for a terminal obstructed by ground cover, and describes
it as "limited by scattering from the surface wave", dependent on the species
and density of the vegetation, on the antenna pattern of the terminal inside
it and on the vertical distance between the antenna and the top of the
vegetation.

Specific attenuation is given in the Recommendation's Figure 2. Read from
that plot: vertical polarization about 0.02 dB/m at 30 MHz, horizontal about
0.006 dB/m at 30 MHz, the two lines meeting at about 0.2 dB/m at 1 GHz, and a
single line rising to about 6 dB/m near 30 GHz `[standard, read from a
plot]`. The text adds that "Below about 1 GHz there is a tendency for
vertically polarized signals to experience higher attenuation than
horizontally, this being thought due to scattering from tree-trunks", that
the figure's values "should be viewed as only typical" because attenuation
"varies widely", and that near 1 GHz trees in leaf attenuate about 20 % more
in dB/m than leafless trees `[standard]`.

Measured constants appear in the Recommendation's Table 1 (mixed coniferous
and deciduous forest near St Petersburg, mean tree height 16 m, paths from a
few hundred metres to 7 km) `[standard, reporting measurements]`:

| Frequency (MHz) | Polarization | γ (dB/m) | A_m (dB) |
| --- | --- | --- | --- |
| 105.9 | horizontal | 0.04 | 9.4 |
| 466.475 | slant | 0.12 | 18.0 |
| 949.0 | slant | 0.17 | 26.5 |
| 1852.2 | slant | 0.30 | 29.0 |
| 2117.5 | slant | 0.34 | 34.1 |

The maximum attenuation follows `A_m = A1 · f^α` with `f` in megahertz
`[standard, equation (2)]`. Three fitted sets are given:

| Site | Fitted range (MHz) | A1 (dB) | α | Conditions stated |
| --- | --- | --- | --- | --- |
| St Petersburg, mixed forest | 105.9 to 2117.5 | 1.37 | 0.42 | trees 12 to 16 m, spacing 2 to 3 m, receiver quarter-wave antenna at 1.5 m, paths 0.4 to 7 km chosen to have no obstacle other than the woodland, dry weather, wind 0 to 7 m/s |
| Mulhouse, France, forest | 900 to 2200 | 1.15 | 0.43 | trees 15 m, vehicle antenna at 1.6 m, transmitter at 25 m, paths to 6 km; standard deviation of the measurements 8.7 dB; seasonal variation 2 dB at 900 MHz and 8.5 dB at 2200 MHz |
| Rio de Janeiro, tropical park | 900 to 1800 | 0.18 | 0.752 | trees 15 m, receiver at 2.4 m |

A fourth site (southern England, 3605 MHz, 200 m of woodland) gave
`A_m` = 46 dB with no significant seasonal variation `[standard, reporting a
measurement]`.

### 2.3 What these give at 145 and 435 MHz

Interpolating Figure 2 on its logarithmic axes (script section 1) gives
`[derived from a plot reading]`:

| Frequency (MHz) | γ vertical (dB/m) | γ horizontal (dB/m) | Inside the Recommendation's range? |
| --- | --- | --- | --- |
| 14.1 | 0.012 | 0.003 | no: extrapolated below 30 MHz |
| 30 | 0.020 | 0.006 | yes (edge) |
| 145.9 | 0.057 | 0.029 | yes |
| 435.5 | 0.116 | 0.087 | yes |

The interpolation reproduces Table 1 within the reading error: 0.021 dB/m
against the measured 0.04 at 105.9 MHz horizontal is a factor of two low, and
0.12 against the measured 0.12 at 466 MHz agrees. The factor of two at
105.9 MHz is an honest measure of how "typical" the plotted line is.

The St Petersburg law gives `A_m` = 11.1 dB at 145.9 MHz and 17.6 dB at
435.5 MHz `[derived, script section 2]`; both are inside its fitted range.
The same law carried below 105.9 MHz gives 5.7 dB at 30 MHz and 4.2 dB at
14.1 MHz, which are extrapolations with no measurement behind them
`[derived, outside the fitted range]`. The Rio de Janeiro law, which was
fitted only from 900 MHz upward, gives 7.6 dB at 145.9 MHz and 17.4 dB at
435.5 MHz when carried down `[derived, outside the fitted range]`.

Equation (1) with these constants gives the following excess loss for one
terminal a depth `d` inside woodland `[modelled, script section 3]`:

| Case | 10 m | 50 m | 100 m | 200 m | 500 m | 1000 m |
| --- | --- | --- | --- | --- | --- | --- |
| 105.9 MHz, Table 1 constants | 0.4 | 1.8 | 3.3 | 5.4 | 8.3 | 9.3 |
| 145.9 MHz, vertical | 0.6 | 2.5 | 4.4 | 7.1 | 10.2 | 11.0 |
| 145.9 MHz, horizontal | 0.3 | 1.4 | 2.6 | 4.5 | 8.1 | 10.3 |
| 435.5 MHz, vertical | 1.1 | 4.9 | 8.5 | 12.9 | 16.9 | 17.6 |
| 466.475 MHz, Table 1 constants | 1.2 | 5.1 | 8.8 | 13.3 | 17.4 | 18.0 |

Ninety per cent of the ceiling is reached after about 350 m at 435 to
466 MHz and after 450 to 900 m at 145.9 MHz `[modelled]`. These are excess
losses on a mainly horizontal path with one end outside the forest. They are
medians over many positions; the 8.7 dB standard deviation at Mulhouse shows
how far a single position can lie from the median at 900 MHz and above.

### 2.4 Slant paths through woodland

For a path that climbs out of the woodland to a satellite or aircraft the
Recommendation gives `L = A · f^B · d^C · (θ + E)^G` with `f` in megahertz,
`d` the vegetation depth in metres and `θ` the elevation in degrees, and one
fit, to pine woodland in Austria: `L = 0.25 · f^0.39 · d^0.25 · θ^0.05`
`[standard, equations (3) and (4)]`. The text read does not state the
frequency range of that fit, and the Recommendation's worked figures for the
seasonal and site-general variants are for 2 GHz only. Evaluated at 145.9 MHz
for a canopy layer 10 m thick the formula gives 5.4 dB at 10 degrees and
3.9 dB at 60 degrees; at 435.5 MHz it gives 8.3 dB and 6.0 dB `[modelled,
frequency range of the fit unknown, script section 15(c)]`. The weak
dependence on depth (the fourth root) means the formula predicts several
decibels even for a few metres of vegetation, so it should not be read as a
per-metre law.

A seasonal variant is given with constants for Japanese cedar and Kenyan
juniper `[standard, equation (5), Table 3]`; it was not evaluated here
because its exponent is defined through a month index and only illustrated
at 2 GHz.

### 2.5 A single tree or a small stand

At or below 1 GHz, for a path through one tree with both ends outside the
vegetation, the Recommendation gives `A_et = d · γ` and limits it by the loss
of the alternative paths around and over the tree (diffraction), adding that
this "will tend to overestimate" the loss `[standard, section 3.1]`. With
the Figure 2 values a 10 m crown path costs 0.3 to 0.6 dB at 145.9 MHz and
0.9 to 1.2 dB at 435.5 MHz `[derived]`. These are far below the single-tree
losses measured at 870 MHz on elevated paths (section 4), which is one of
the contradictions listed in section 14. Above 1 GHz the Recommendation uses
a radiative energy transfer model, and for slant paths from 1 to 30 GHz a
stepwise method that yields a Rice factor and a Nakagami-Rice distribution
`[standard, section 3.2]`; neither is offered below 1 GHz.

### 2.6 What P.833-10 says about wind

Section 2.1 of the Annex says only: "There can also be variations of
attenuation due to the movement of foliage, such as due to wind." Section 5,
"Dynamic effects", rests on "measurements at 38 GHz and 42 GHz", which
showed "strong correlation between the amplitude fluctuation rate and wind
speed" `[standard, reporting measurements]`. It reports an average reduction
"of about 20 dB per tree" and "frequent drop-outs of up to 50 dB attenuation
lasting for around 10 ms". Its model at 40 GHz gives a standard deviation of
the signal of `v/4` decibels for a wind speed `v` in metres per second
`[standard, equation (57)]`, that is 1.25 dB at 5 m/s and 5 dB at 20 m/s
`[derived]`; the measured points in its Figure 12 lie between about 0.5 and
3.6 dB for 4 to 10 m/s `[standard, read from a plot]`. Its Table 13 gives, at
38 GHz, mean and standard deviation of attenuation without wind and in strong
wind: dog-rose bush 8.6 and 2.0 dB rising to 11.7 and 4.4 dB; apple tree 17.4
and 2.8 dB rising to 17.8 and 4.2 dB; pine 7.7 and 2.2 dB rising to 12.1 and
4.3 dB `[standard, reporting measurements]`.

### 2.7 What P.833-10 does not contain

The Recommendation contains no wind measurement below 38 GHz, no table of K
factor against wind speed, no fade-duration statistics for vegetation at any
frequency below 38 GHz, no figure for wet foliage at VHF or UHF, and nothing
below 30 MHz. Its only depolarization remark concerns 38 GHz.

## 3 Forest propagation at HF, VHF and UHF

Unless stated otherwise the content of this section is second-hand through
the review MLN-B17, which was opened in full; the original papers were not.

### 3.1 The lateral wave

Tamir (1967) treated the forest as "a dissipative slab" for 1 to 100 MHz and
showed that over a large foliage depth the field at a receiver inside the
forest is carried by the lateral wave of section 1.3 `[modelled, second-hand
through MLN-B17]`. Dence and Tamir (1969) and Tamir (1977, mixed paths with
one end outside the forest) extended the range to 2 to 200 MHz. MLN-B17
states that the slab representation "becomes poor for frequencies above
200 MHz", where four-layer models (ground, trunk layer, canopy layer, air)
are used for 200 to 2,000 MHz and still find that the lateral wave along the
canopy top dominates the far field. At microwave frequencies the lateral wave
no longer exists as such.

Three consequences are reported with measurements behind them.

- The loss with distance at large depth follows the fourth power of distance
  (40 log d): Burrows (1966) at 100 MHz in Thai jungle, foliage depth up to
  6.4 km, transmitter at 24.2 m, receiver at 5 to 30 m `[measured,
  second-hand through MLN-B17]`.
- Empirical decay models with a ground-reflection term predict well at short
  foliage depth but poorly at about 1 km, because they omit the lateral wave
  (Meng and others, 2009) `[measured, second-hand through MLN-B17]`.
- Signals at two receiving antennas are highly correlated at VHF, because
  both receive the same lateral wave (Vincent and Hagn 1969; MLN-TWC, where
  the abstract reports a correlation coefficient above 0.5 even with antennas
  more than 1.5 wavelengths apart, for forest depths of 330, 400 and 710 m)
  `[measured, abstract only]`. This bears on section 7.5.

### 3.2 Empirical decay models and where they were fitted

The formulas below are as tabulated in ML-105; `f` and `d` are frequency and
foliage depth.

| Model | Formula (dB) | Fitted from |
| --- | --- | --- |
| Weissberger (1981) | 1.33 · f^0.284 · d^0.588 for 14 m < d ≤ 400 m; 0.45 · f^0.284 · d for d < 14 m (f in GHz) | 230 MHz to 95 GHz; "dense, dry, in-leaf trees found in temperate climates" (MLN-B17) |
| CCIR, later ITU-R (1986) | 0.2 · f^0.3 · d^0.6 (f in MHz, d < 400 m) | "measurements carried out mainly at UHF" (MLN-B17) |
| COST 235 (1996) | in leaf 15.6 · f^−0.009 · d^0.26; out of leaf 26.6 · f^−0.2 · d^0.5 (f in MHz) | 9.6 to 57.6 GHz, d < 200 m |
| FITU-R | in leaf 0.39 · f^0.39 · d^0.25; out of leaf 0.37 · f^0.18 · d^0.59 (f in MHz) | 11.2 and 20 GHz |

The frequency range quoted for the Weissberger model (230 MHz to 95 GHz) is
this reviewer's recollection of the usual statement and was not confirmed in
a source opened for this pass; MLN-B17 confirms only the vegetation type.

Evaluated at the two bands (script section 4) `[modelled]`:

| Frequency | Depth | Weissberger | CCIR/ITU-R | P.833-10 eq. (1), vertical |
| --- | --- | --- | --- | --- |
| 145.9 MHz | 10 m | 2.6 | 3.6 | 0.6 |
| 145.9 MHz | 100 m | 11.5 | 14.1 | 4.4 |
| 145.9 MHz | 400 m | 26.1 | 32.5 | 9.7 |
| 435.5 MHz | 10 m | 3.6 | 4.9 | 1.1 |
| 435.5 MHz | 100 m | 15.8 | 19.6 | 8.5 |
| 435.5 MHz | 400 m | 35.6 | 45.1 | 16.3 |

The decay models have no ceiling and exceed P.833-10 by a factor of two to
three at 400 m. At 145.9 MHz the Weissberger formula is being used below the
lowest frequency usually quoted for it. COST 235 and FITU-R, carried down
from 10 GHz and above, give absurd values (for example 196 dB at 145.9 MHz
and 400 m, out of leaf) and are shown in the script only to demonstrate that
formulas fitted at centimetre wavelengths must not be carried to VHF.

### 3.3 Measurements near 30, 150 and 450 MHz

| Frequency | What was measured | Conditions | Source and status |
| --- | --- | --- | --- |
| 25, 50, 100, 250 MHz | Basic transmission loss against distance out to 1.4 miles; a model stated valid for 8 to 1,600 m, 25 to 400 MHz, antennas below 7 m | Thai tropical forest, 1960s (Jansky and Bailey, "Tropical Propagation Research") | search-result snippets only; reports not opened; no figure is taken from them here |
| 100 MHz | Fourth-power distance law | Thai jungle, depth to 6.4 km (Burrows 1966) | `[measured]`, second-hand through MLN-B17 |
| 105.9 MHz | γ = 0.04 dB/m, A_m = 9.4 dB | St Petersburg mixed forest, horizontal polarization, 0.4 to 7 km | `[standard, reporting measurements]`, P833 opened |
| 50 to 800 MHz | Lateral-wave loss model; vertical polarization depolarized 5 to 15 dB more than horizontal | Indian tropical forest, to 4 km (Tewari and others 1990; Swarup and Tewari 1979) | `[measured]`, second-hand through MLN-B17 |
| 50 to 400 MHz | Median attenuation constant on slant paths "approximately 0.05 to 0.5 dB/m" | Not stated in the abstract | `[measured]`, VH abstract only |
| 240 MHz | Fair-weather to storm change of 8 dB in mean received power over 400 m; a separately stated extra attenuation of 43.7 dB/km in extreme weather (17.5 dB over 400 m) that the paper does not reconcile with the 8 dB | Palm plantation, Singapore, both antennas at 2.15 m | `[measured]`, MLN-TVT opened as a reproduction |
| 300 MHz | Foliage effects "more significant" at 1,900 MHz than at 300 MHz; loss follows the inverse square of receiver height | Near-ground, line-of-sight and forested paths | JOSHI abstract only |
| 457 and 914 MHz | Received power 2 to 3 dB higher when trunks are frozen (below 0 °C); seasonal variation almost independent of frequency and similar for deciduous and coniferous trees | (Low 1988) | `[measured]`, second-hand through MLN-B17 |
| 462 MHz | Winter (no leaf) to late summer (full leaf) difference at most 8 dB; wet to dry within a day 1 to 1.5 dB | Beech and oak grove 150 m across, one year (Evans 1995) | `[measured]`, second-hand through MLN-B17 |
| 466.475 MHz | γ = 0.12 dB/m, A_m = 18.0 dB | St Petersburg mixed forest | `[standard, reporting measurements]`, P833 opened |

### 3.4 Polarization

P.833-10 has vertical polarization attenuated more than horizontal below
about 1 GHz (section 2.2); at 30 MHz the two plotted lines differ by a factor
of about three in dB/m `[standard, read from a plot]`. The VH abstract
reports "the polarization dependence of both loss and fading on frequencies
up to about 600 MHz" `[abstract only]`, which says that the fading, not only
the mean loss, depends on polarization at VHF, but gives no numbers. Trunks
are vertical and tens of wavelengths apart at UHF but a fraction of a
wavelength thick and a large fraction of a wavelength tall at HF and VHF; the
attribution to trunk scattering is the Recommendation's own, hedged with
"thought".

### 3.5 Antenna height and diversity

A height-gain expression from Tewari (1984) is quoted in MLN-B17:
`G_h = −12 − 4 log f + 20 log h_T + 20 log h_R` decibels `[modelled,
second-hand]`. JOSHI (abstract) reports loss following the inverse square of
receiver height near the ground. For a handheld station both say the same
thing: every halving of antenna height inside forest costs about 6 dB
`[derived from the quoted laws]`. The high correlation between two antennas
at VHF (section 3.1) means that space diversity over a few wavelengths buys
little against the slow variation of the lateral-wave field
`[review inference from an abstract]`.

### 3.6 HF

No measurement of vegetation loss or vegetation fading below 25 MHz was
opened, and the 25 MHz data (Jansky and Bailey) were seen only as search
snippets. Three statements can be made.

- The slab model of Tamir was built for 1 to 100 MHz, so the theory exists
  for HF `[modelled, second-hand]`.
- P.833-10 begins at 30 MHz with 0.006 to 0.02 dB/m `[standard, read from a
  plot]`. Extrapolating its lines to 14.1 MHz gives 0.003 to 0.012 dB/m
  `[derived, outside the range]`.
- A sky-wave signal arrives from above. Through a canopy layer 10 m thick at
  30 degrees elevation the path in vegetation is 20 m, and at the
  extrapolated values the loss is 0.06 to 0.24 dB `[review inference, script
  section 15(b)]`. On that reckoning the canopy is a negligible attenuator
  for HF sky wave. The estimate ignores the fact that at 14 MHz a tree 5 to
  20 m tall is between a quarter and one wavelength high and stands in the
  near field of an antenna beneath it; coupling to trunks is a different
  mechanism from path attenuation and was not researched here.

## 4 Single trees and elevated (satellite) paths

### 4.1 One tree at 870 MHz

GV98 chapter 2 summarises two campaigns in which a transmitter on an aircraft
was flown so that the line of sight to a stationary van passed through one
tree: Vogel and Goldhirsh (1986), remotely piloted aircraft, Wallops Island,
Virginia, June 1985; and Goldhirsh and Vogel (1987), helicopter, central
Maryland, October 1985. The frequency was 870 MHz, the trees were in full
foliage, the receiver sampled 1,024 times a second and the figure recorded
for each pass was the highest one-second median fade. Individual samples
"were observed to fluctuate on the average ±2 dB about the median due to the
influence of variable shadowing and multipath" `[measured]`.

| Tree | Largest attenuation (dB) | Average (dB) | Largest coefficient (dB/m) | Average (dB/m) |
| --- | --- | --- | --- | --- |
| Burr oak | 13.9 | 11.1 | 1.0 | 0.8 |
| Callery pear | 18.4 | 10.6 | 1.7 | 1.0 |
| Holly | 19.9 | 12.1 | 2.3 | 1.2 |
| Norway maple | 10.8 | 10.0 | 3.5 | 3.2 |
| Pin oak (Maryland) | 8.4 | 6.3 | 0.85 | 0.6 |
| Pin oak (Wallops) | 18.4 | 13.1 | 1.85 | 1.3 |
| Pine grove | 17.2 | 15.4 | 1.3 | 1.1 |
| Sassafras | 16.1 | 9.8 | 3.2 | 1.9 |
| Scotch pine | 7.7 | 6.6 | 0.9 | 0.7 |
| White pine | 12.1 | 10.6 | 1.5 | 1.2 |
| Average of the ten | 14.3 | 10.6 | 1.8 | 1.3 |
| Root-mean-square spread | 4.15 | 2.6 | 0.9 | 0.7 |

All values `[measured]`, GV98 Table 2-1, 870 MHz. The elevation of each
entry is not in the table as read; the handbook limits these results to
elevations above about 15 degrees. Butterworth (1984), at 800 MHz with
circular polarization in
Ottawa, elevation 15 to 20 degrees, receiver antenna at 0.6 m, 19 days in
June 1981, found a lognormal distribution with fades exceeding 3 dB for 80 %
and 17 dB for 1 % of samples, a median near 7 dB and about 0.3 dB/m over a
mean foliage depth of 24 m `[measured, second-hand through GV98]`. At
1.6 GHz Cavdar found an average of 11.0 dB (spread 5.1 dB) and 1.3 dB/m
`[measured, second-hand through GV98]`. The VH abstract summarises the
field: "the average attenuation due to a single tree is approximately 10.5,
11, and 23 dB at UHF, L-Band and K-Band".

The dependence on elevation for one Callery pear at 870 MHz was
`A = −0.48 θ + 26.2` dB in full foliage and `A = −0.35 θ + 19.2` dB bare, for
15 to 40 degrees `[measured, GV98]`: 19.0 dB in leaf at 15 degrees falling to
7.0 dB at 40 degrees `[derived, script section 5]`. A lower satellite is
attenuated more because the path through the crown is longer.

### 4.2 Leaves against wood

Full foliage attenuated 35 % more in decibels than the bare tree in the
static measurement at 870 MHz, and 24 % more in the mobile measurement along
a road with 75 % of its length shadowed, for the range 1 % to 80 % of the
distance `[measured, GV98]`. GV98 concludes that "the predominant attenuation
at 870 MHz arises from the tree branches". At 1.5 GHz the relation was
`A(full) = 2.33 + 0.9 · A(bare)` dB; at 19.6 GHz leaves doubled or tripled
the attenuation (a pecan with a 9 m path at about 30 degrees: median 10.3 dB
bare and 11.6 dB in leaf at 1.5 GHz, 6.9 dB bare and 22.7 dB in leaf at
19.6 GHz) `[measured, GV98 Table 2-3]`.

For 145 and 435 MHz the direction of this evidence is that wood, not leaf,
is the attenuator, so a leafless winter forest remains an obstacle. That the
leaf contribution keeps shrinking below 870 MHz is plausible (leaves are a
few hundredths of a wavelength across at 145 MHz) but was not found measured
`[review inference]`.

### 4.3 Frequency scaling and how far down it was tested

GV98 gives two laws.

- Square-root law: `A(f2) = A(f1) · sqrt(f2/f1)`, established between
  870 MHz and 1.6 GHz and used between UHF and S band `[measured fit, GV98
  equation (2-7)]`.
- Exponential law: `A(f2) = A(f1) · exp{b · [(1/f1)^0.5 − (1/f2)^0.5]}` with
  `f` in gigahertz and `b` = 1.5, recommended from 870 MHz to 20 GHz
  `[measured fit, GV98 equation (2-11)]`. ML-105 quotes the same law with
  `b` = 1.173 from an earlier paper.

**The lowest frequency at which either law was tested is 870 MHz** (800 MHz
if Butterworth's and Cavdar's data are counted). Carrying them down is
therefore an extrapolation, and the two disagree (script section 5)
`[derived, outside the tested range]`:

| 870 MHz value | Law | 435.5 MHz | 145.9 MHz | 50.2 MHz |
| --- | --- | --- | --- | --- |
| 10.6 dB (average tree) | square root | 7.5 | 4.3 | 2.5 |
| 10.6 dB (average tree) | exponential, b = 1.5 | 5.5 | 1.0 | 0.1 |
| 19.9 dB (largest value) | square root | 14.1 | 8.1 | 4.8 |
| 19.9 dB (largest value) | exponential, b = 1.5 | 10.2 | 2.0 | 0.1 |

At 435.5 MHz the two laws differ by a factor of about 1.4, so "one tree
costs 5 to 8 dB on average and 10 to 14 dB at worst" is a defensible
`[review inference]`. At 145.9 MHz they differ by a factor of four and
neither can be preferred from the evidence opened.

### 4.4 The only direct statement for 50 to 400 MHz

The VH abstract says: "Measured median attenuation constants for slant paths
through the vegetation vary from approximately 0.05 to 0.5 dB/m from 50 MHz
to 400 MHz, 1 to 2 dB/m at 1 to 4 GHz, and 2.5 to 4.5 dB/m at 20 GHz"
`[measured, abstract only]`. The underlying measurements, their geometry and
which end of the range belongs to which frequency are not in the abstract.
Over a 10 m crown path the range is 0.5 to 5 dB; over the 58 m slant path
through a 10 m canopy layer at 10 degrees elevation it is 3 to 29 dB if no
saturation is assumed `[derived, script section 15(b)]`. The factor of ten
in the constant is the measure of what is not known.

The same abstract makes the point that matters for a low-orbit satellite:
"Even a cooperative pedestrian user with a hand-held terminal for a
Low-Earth-Orbit (LEO) satellite system can hardly avoid tree shadowing as
look angles change continually."

### 4.5 Why the low-frequency end is uncertain: obstacle size against wavelength

The first Fresnel zone is the region around the direct line through which
most of the received energy passes. For a distant source its radius at a
distance `d` from the receiver is `sqrt(λ · d)`. At 10 m from the receiver
that is 1.4 m at 1.5 GHz, 1.9 m at 870 MHz, 2.6 m at 435.5 MHz, 4.5 m at
145.9 MHz and 14.6 m at 14.1 MHz `[derived, script section 6]`. A crown 5 to
8 m across fills the zone at 870 MHz and above, which is the condition under
which "attenuation through the tree" is a sound description. At 145.9 MHz
the zone is as wide as the crown, so energy passes around the tree as well
as through it and the loss of one isolated tree should be less than a
per-metre figure suggests; a closed stand has no such gaps
`[review inference]`. This is the same reasoning as the Recommendation's
limit in section 2.5 and is the physical reason the single-tree figures
cannot be scaled with confidence.

### 4.6 Satellite navigation receivers under canopy

NASA23 compared the carrier-to-noise density of GPS signals (1,575 and
1,228 MHz) with the foliage depth along each ray, taken from a lidar survey,
at four wooded sites at NASA Langley between November 2018 and February
2021 (for example 48 recordings on the first frequency at one site). The
slides fit the saturating form of section 2.2 and state "60% loss @ 10m" and
"90% loss @ 20m" `[measured, slides only]`. If the percentages are of power
they are 4 dB and 10 dB; the slides do not say, and the authors caution that
"With fading, much of the signal drops below the detector minimum of 10
dB-Hz", so the deepest losses are censored `[derived; script section 14]`.
Dropouts are shown for about 25 m of blockage. The scatter is attributed to
interference that varies as the satellites move; season was disregarded. No
statistics of the duration of loss of lock were given, and the search of
this pass did not find any for receivers under forest canopy.

## 5 Variation in time when wind moves the vegetation

### 5.1 The mechanism

A fixed link through or beside trees receives a steady component (the direct
or diffracted wave, and at VHF the lateral wave) and components scattered by
branches and leaves. When wind moves the scatterers their phases change and
the sum fluctuates. Two ideas about the rate are in the literature.

- Moving-scatterer models (the P.833-10 model of sinusoidally moving
  scatterers; Cheffena and Ekman's mass-and-spring tree) make the rate
  proportional to the scatterer speed divided by the wavelength, so the rate
  should fall in proportion to frequency `[modelled]`.
- The random-aperture model of Pearce, Burr and Tozer (1999), as described in
  SLM, treats the vegetation as a screen whose gaps open and close; then
  "the rate of fading is strictly a function of the rate at which the random
  apertures open and close" and does not depend on the carrier frequency,
  while the depth grows with frequency `[modelled, second-hand through SLM]`.

The measurements in section 5.2 support the second.

### 5.2 220, 850 and 1,900 MHz in a leafy suburb (SLM)

This is the lowest-frequency source found that reports both the depth and
the rate of fading caused by wind-blown foliage.

- **Geometry.** Unmodulated carriers at 220, 850 and 1,900 MHz transmitted
  simultaneously from 80 m above ground on an 18-storey tower in Burnaby,
  British Columbia; 92 fixed receiving positions at 1 to 4 km; receiving
  antennas omnidirectional (1 dBi) at 2.3 m on a parked van.
- **Environment.** Flat suburb, "light to moderate foliage", one- and
  two-storey houses; trees mostly deciduous, 4 to 7 m, with at least a third
  coniferous up to 15 m; leaves on. "Almost all the motion in the environment
  arose from windblown foliage."
- **Records.** Six minutes at each position (fifteen 24-second sweeps), 20.9
  samples per second at 850 and 1,900 MHz and 23.0 at 220 MHz, so rates above
  about 10 Hz (half the sampling rate) could not be seen.
- **Wind.** One-minute averages from a station about 30 m from the
  transmitter, that is 1 to 4 km from the trees near the receiver. The range
  in the paper's figures is 0 to 15 km/h (0 to about 4 m/s): light winds
  only. Gusts were not resolved.

Results `[measured]`:

| Quantity | 220 MHz | 850 MHz | 1,900 MHz |
| --- | --- | --- | --- |
| Mean K factor (dB) | 31.4 | 19.3 | 15.2 |
| Standard deviation of K between sites (dB) | 6.8 | 7.2 | 7.4 |
| Mean effective maximum Doppler frequency (Hz) | 1.45 | 1.76 | 1.08 |
| Its spread between sites (dB) | 2.03 | 2.99 | 2.87 |
| K against wind speed v in km/h (dB) | 0.066 v + 31.0 | −0.47 v + 21.7 | −0.64 v + 18.42 |
| Correlation of K with wind speed | 0.03 | −0.23 | −0.31 |
| K against distance d in km (dB) | −5.8 log d + 33.2 | −6.8 log d + 21.4 | −1.83 log d + 15.7 |

The authors conclude that "the rate of signal fading is very similar in all
three bands. In particular, it is not proportional to carrier frequency". The
Doppler frequency is lognormally distributed about a mean which "typically
falls between 1 and 2" hertz, all estimates were "significantly lower than
10 Hz", and its values in the three bands are correlated with coefficients
of 0.61 to 0.64. At 220 MHz, "K and the average wind speed are effectively
uncorrelated".

What those K factors mean as fade depth (script section 7) `[derived from
the measured K]`:

| Case | K (dB) | Fade exceeded 10 % of time (dB) | 1 % (dB) | 0.1 % (dB) |
| --- | --- | --- | --- | --- |
| 220 MHz, mean site | 31.4 | 0.2 | 0.4 | 0.5 |
| 220 MHz, one standard deviation worse | 24.6 | 0.5 | 0.9 | 1.2 |
| 220 MHz, two standard deviations worse | 17.8 | 1.1 | 2.1 | 2.9 |
| 850 MHz, mean site | 19.3 | 0.9 | 1.7 | 2.4 |
| 850 MHz, one standard deviation worse | 12.1 | 2.3 | 4.5 | 6.7 |
| 1,900 MHz, mean site | 15.2 | 1.5 | 3.0 | 4.2 |

At 220 MHz in light wind, with a high transmitter and suburban trees, wind
fading is a ripple of a fraction of a decibel at about 1 Hz. Even two
standard deviations below the mean it is a 2 dB effect.

The paper checks the Rician crossing-rate and fade-duration formulas against
its records. A good match: 850 MHz at 1,555 m, K = 7.9 dB, Doppler 0.47 Hz
`[measured]`. For that site the formulas give 16 % of the time more than
3 dB below the mean, in fades 0.77 s long on average arriving every 4.8 s;
and 0.5 % of the time more than 10 dB below, in fades 0.38 s long on average
`[derived, script sections 8 and 16]`. The paper gives means from the
formula and plots of measured mean fade duration; it gives no distribution
of individual fade lengths.

Limits stated by the authors: a high transmitter site, moderate foliage, one
season, omnidirectional antennas. They expect a lower transmitter to give a
lower K at the same rate, and did not test it.

### 5.3 240 and 700 MHz inside a plantation in tropical weather (MLN-TVT)

- **Geometry.** Both antennas inside an oil-palm plantation in Singapore on
  nearly flat ground, 400 m apart, discone antennas (about 2.4 dBi) at 2.15 m,
  vertical polarization, 10 W carriers at 240 and 700 MHz.
- **Trees.** Palms about 5.6 m tall and about 7 m apart, trunks about 0.4 m
  thick at antenna height.
- **Records.** Two weeks in December 2006 (north-east monsoon); 5,001 samples
  at 0.01 s, so each record is 50 s long.
- **Weather classes.** Wind: light (measured 0.7 to 17.6 km/h), windy (24.1
  to 30.7 km/h), strong (40.6 to 54.1 km/h, that is 11 to 15 m/s). Rain:
  slight (0.2 to 1.8 mm/h), moderate (2.6 to 8.6 mm/h), heavy (12 to
  24.2 mm/h). Weather radar every four minutes.

Results `[measured]`: the mean received power fell from −63 to −71 dBm at
240 MHz and from −84 to −98 dBm at 700 MHz as the weather went from fair to
heavy rain with strong wind, a change of 8 dB and 14 dB, which the paper
calls "purely due to the weather-induced effects". The paper also gives an
extra attenuation in extreme weather, "normalized to fair weather condition:
no rain and no wind", of 43.7 dB/km at 240 MHz and 62.2 dB/km at 700 MHz
(62.3 in another place); the citing review MLN-B17 restates these as "up to
17.5 dB and 24.9 dB" over the 400 m. The text read does not say how the
per-kilometre figures were computed or how they relate to the 8 and 14 dB
changes of mean power, and it notes that "the data for the extreme weather
conditions are limited due to the halt in measurements". The temporal fading
fitted a
Rician distribution, and the "Rician K factor gradually decreases as the
strength of either wind or rain increases". In heavy rain with strong wind
"its Rician K factor is −3.19 and −1.99 dB for 240 and 700 MHz,
respectively". The range of K across the weather classes was 29 to 30 dB at
240 MHz and 22 to 23 dB at 700 MHz, so the fair-weather K was about +26 dB
at 240 MHz and about +20 dB at 700 MHz `[derived]`. The authors add that
"even without the effects of wind, the falling rain can also decrease the
temporal Rician K factor", because palm leaves are "easily moved by the
falling raindrops", while the movement of trunks is limited.

As fade depth (script section 7) `[derived from the measured K]`: in fair
weather at 240 MHz the 1 % fade is 0.7 dB; in heavy rain with strong wind it
is 19.6 dB, against 20.0 dB for pure Rayleigh fading, and the level is more
than 3 dB below its mean for 38 % of the time, more than 6 dB for 21 %, more
than 10 dB for 8.8 % and more than 20 dB for 0.9 %.

**Not available from the text read:** the K factor of each weather class
separately (wind without rain, rain without wind), and any crossing rate,
fade duration or spectrum. The sampling (100 per second for 50 s) would have
supported them. If the 1 to 2 Hz rate of SLM is assumed to hold, a K of
−3.19 dB gives fades below −10 dB about 0.8 times a second lasting 0.11 s on
average, and fades below −3 dB about 1.3 times a second lasting 0.3 s
`[review inference: the measured K of one experiment combined with the
measured rate of another, script section 8]`.

### 5.4 Higher frequencies

All of the following are second-hand through ML-105 unless marked.

| Source | Frequency | Wind | Vegetation and geometry | Depth | Rate or duration |
| --- | --- | --- | --- | --- | --- |
| Lewenz 1999 | 2 GHz | standard deviation rises with wind | path of about 4.5 km partly blocked by trees | fade margin of 3.4 dB recommended | not given |
| Pelet, Salt and Wells 2004 | 2.545 GHz, 6 MHz channel | "as low as 15 km/h" | bluff of poplar about four trees deep | fades of 15 dB at 15 km/h | attenuation rates up to 50 dB per second; fades as little as 0.5 s apart |
| Hashim and Stavrou 2006 | 0.9, 2, 12, 17 GHz in a chamber with a wind generator; 1.8 GHz outdoors at three sites (thesis abstract) | calm to windy | single tree, line of trees, group | Rician over periods under 60 s; K falls exponentially with wind speed, then levels off; lower K at higher frequency and for larger vegetation | rate depends on the flexibility and density of the vegetation (thesis abstract); no numbers obtained |
| Crosby and others 2005 | 3.5 GHz | one year of data | link up to 17 km | median K about inversely proportional to averaged wind speed | not given |
| Liou, Sivertsen and Michelson 2009 | 1.9 GHz | averaged wind | suburban | K linear in averaged wind speed | not given |
| Kajiwara 2000 | 5 and 29.5 GHz | not stated here | foliage depth 1.6 to 1.8 m | over 10 dB at 29.5 GHz, about 2 dB at 5 GHz; Rician | not given |
| Perras and Bouchard 2002 | 2.45, 5.25, 29, 60 GHz | not stated here | distances to 110 m | extreme-value and lognormal distributions fitted best | not given |
| Naz and Falconer 2000 | 29.5 GHz | not stated here | green against dry foliage | dense trees attenuate but vary little | coniferous slower, deciduous faster |
| P.833-10 section 5 (opened) | 38 and 42 GHz | 0 to 20 m/s | single trees and bushes | about 20 dB per tree; drop-outs to 50 dB; standard deviation v/4 dB | drop-outs "lasting for around 10 ms" |
| LEO25 (page summary) | 20 and 62.4 GHz | artificial, 0, 1.9 and 4.7 m/s | ficus trees | model study | not relevant below 20 GHz |

Cheffena and Ekman (2009) modelled a tree as masses on springs driven by
turbulent wind and compared with measurements at 2.45, 5.25, 29 and 60 GHz;
the paper could not be opened, so its crossing rates and fade durations are
not reported here.

### 5.5 Does the depth depend on wind speed?

The sources disagree on the form: exponential (Hashim and Stavrou), inverse
(Crosby), linear (Liou; SLM at 850 and 1,900 MHz) and no dependence at all
(SLM at 220 MHz, in winds below 15 km/h). ML-105 concludes that the relation
"is not conclusive at present". The 220 MHz result covers light wind only;
MLN-TVT shows that at 240 MHz K does fall, by nearly 30 dB, when strong wind
and heavy rain are combined. No source found separates strong wind from rain
at VHF.

### 5.6 Milliseconds, seconds or minutes?

| Frequency | Source | Time scale of a fade | Label |
| --- | --- | --- | --- |
| 220, 850, 1,900 MHz | SLM | rate 1 to 2 Hz: fades of 0.1 to 1 s, a few seconds apart | `[measured rate; durations derived]` |
| 2.5 GHz | Pelet and others | fades 0.5 s apart, edges of 50 dB per second | `[measured]`, second-hand |
| 38 to 42 GHz | P.833-10 | drop-outs of about 10 ms | `[standard, reporting measurements]` |
| 220 MHz | SLM, Table II | slow fades over tens of seconds to minutes in 9 % of records; changes of state within a 6-minute record in 3 % | `[measured]` |

So wind fading through vegetation at VHF and UHF, where it was measured, is
a process of tenths of a second to a few seconds, with a slower component of
tens of seconds to minutes described in section 5.7. The 10 ms drop-outs
belong to millimetre wavelengths. The rate measured between 220 and
1,900 MHz does not scale with frequency, so there is no measured basis for
expecting either much slower or much faster wind fading at 145 or 435 MHz
`[review inference]`.

### 5.7 Gusts and non-stationarity

SLM classified each six-minute record `[measured, Table II]`:

| Feature of the record | 220 MHz | 850 MHz | 1,900 MHz |
| --- | --- | --- | --- |
| None (consistent fading throughout) | 69 % | 75 % | 85 % |
| Slow fades superimposed | 9 % | 7 % | 10 % |
| Transient peaks | 16 % | 9 % | 1 % |
| Non-stationary fading | 3 % | 3 % | 3 % |
| Transition between two states | 3 % | 6 % | 1 % |

About a third of the 220 MHz records, then, were not a steady process over
six minutes. The example the authors print is a 220 MHz record at 3,170 m
with K = 33 dB and a Doppler frequency of 1.30 Hz in which "the signal is
virtually flat for the first 100 seconds (with the exception of a brief fade
and enhancement at t = 80 seconds) then begins to experience rapid and
consistent scintillation"; they interpret it as "a transition between two
channel states" (the plot is within about ±1 dB). Slow fading was seen more
often at high K, which the authors read as fading of the steady component
itself. None of the opened sources measured wind at the trees with a
resolution of seconds, so the link between an individual gust and an
individual burst of fading is not documented at these frequencies; SLM used
one-minute averages from a station kilometres away and MLN-TVT used weather
classes.

### 5.8 Where the lowest measurement is, and the extrapolation to 145 MHz and HF

- **Lowest frequency with measured depth and rate of wind fading:** 220 MHz
  (SLM), in light wind, from a high site, in a suburb.
- **Lowest frequency with measured depth in strong wind:** 240 MHz
  (MLN-TVT), inside a plantation, strong wind together with heavy rain, depth
  only.
- **Lowest frequency in the standard's wind section:** 38 GHz.
- **145 MHz and HF:** nothing found.

For 145 MHz the extrapolation is over a factor of 1.5 in frequency from
220 MHz. The measured trend (K of 31, 19 and 15 dB at 220, 850 and
1,900 MHz) says the depth shrinks as frequency falls; a branch displaced by
0.1 to 0.5 m moves by less than a quarter of the 2.05 m wavelength, so the
phase of each scattered wave changes by less than half a cycle and the
scattered sum changes only in part `[review inference, script section 13]`.
It is reasonable, but unmeasured, that light-wind fading at 145 MHz is
no deeper than at 220 MHz. The storm result at 240 MHz shows that this
argument has a limit: with both antennas low inside wet, moving vegetation
there may be no steady component left to protect. Whether a temperate forest
in a gale without rain reaches the same state at 145 MHz is unknown.

For HF the wavelength (10 to 80 m) exceeds any displacement of vegetation by
a large factor, and the canopy is a weak attenuator (section 3.6). Wind
fading through vegetation should be negligible beside ionospheric fading
`[review inference; nothing measured was found]`.

## 6 Wet and seasonal foliage

| Source | Frequency | Condition | Change | Label |
| --- | --- | --- | --- | --- |
| P.833-10 | about 1 GHz | in leaf against leafless | 20 % more in dB/m | `[standard]` |
| P.833-10, Mulhouse | 900 and 2,200 MHz | seasonal | 2 dB and 8.5 dB | `[standard, reporting measurements]` |
| GV98 | 870 MHz, one tree, elevated path | full foliage against bare | 35 % more in dB (24 % mobile) | `[measured]` |
| Evans 1995 | 462 MHz, grove 150 m across, one year | winter against late summer | at most 8 dB | `[measured]`, second-hand through MLN-B17 |
| Evans 1995 | 462 MHz | wet against dry within a day, including mist | 1 to 1.5 dB | `[measured]`, second-hand |
| Low 1988 | 457 and 914 MHz | trunks frozen, below 0 °C | 2 to 3 dB more signal | `[measured]`, second-hand |
| Weissberger | UHF | in leaf against out of leaf | "about 3 to 5 dB" | second-hand through MLN-B17 |
| MLN-TVT | 240 and 700 MHz, 400 m of palms | heavy rain with strong wind against fair weather | 8 and 14 dB in mean received power; separately, 43.7 and 62.2 dB/km "normalized to fair weather condition" (17.5 and 24.9 dB over 400 m) | `[measured]`; the two pairs are not reconciled in the text read |
| Joshi 2005 | 1,900 MHz, foliage depth 50 to 150 m | wet against dry | "approximately 29–32 dB greater" | `[measured]`, second-hand through MLN-B17; doubtful, see section 14 |
| Pelet 2004 | 2.5 GHz, poplar cluster | rain of 6 mm/h | about 5 dB | `[measured]`, second-hand through ML-105 |
| Dilworth | 38 GHz | wet against dry | 6 to 8 dB/m against 2 to 4 dB/m | second-hand through ML-105 |
| Seville | 37 GHz | wet against dry | little difference | second-hand through ML-105 |

Per metre, the larger pair of storm figures is 0.044 dB/m at 240 MHz and
0.062 dB/m at 700 MHz `[measured, as the paper's 43.7 and 62.2 dB/km]`; the
smaller pair (8 and 14 dB of mean power over 400 m) is 0.02 and 0.035 dB/m
`[derived]`. The larger pair is close to the dry specific
attenuation P.833-10 plots for 240 MHz (0.05 to 0.08 dB/m) and about half of
what it plots for 700 MHz (0.14 to 0.16 dB/m) `[derived, script section 1]`,
so the storm added a loss of the same order as the dry excess loss of the
stand `[review inference]`. The time scale of these changes is that of the
weather: minutes for the onset of a shower (the plantation data were
classified from radar scans four minutes apart), hours for drying, months
for the season. Within one transmission of seconds to tens of minutes the
seasonal state is fixed, and a shower is a slow step in level, not a fade.
No measurement of snow or ice loading on foliage at VHF or UHF was found;
the only cold-weather figure is the 2 to 3 dB improvement when trunks
freeze.

## 7 Variation along a walk through forest

### 7.1 Two regimes

P.1406-2 states that spatial variability "is seen as time variability by a
moving receiver", and separates rapid multipath fading "on the scale of a few
wavelengths" from slower shadowing `[standard]`. It adds: "In urban or
forested areas, there are many reflected waves, and the instantaneous field
strength when measured over distances of a few tens of wavelengths follows
approximately a Rayleigh distribution", with minima of the interference
pattern "at least one half wavelength" apart, and "Fades of 30 dB or more
below the mean level are common." Samples must be at least 0.8 wavelength
apart to be uncorrelated, and the local mean is found by averaging over
about 40 wavelengths `[standard]`. The local mean varies lognormally from
place to place with a standard deviation, for small areas at UHF, of
2.8 dB at 145.9 MHz and 3.4 dB at 435.5 MHz `[standard formula stated for
100 to 3,000 MHz, evaluated in script section 16]`; the P.833-10 Mulhouse
forest data show 8.7 dB at 900 to 2,200 MHz `[standard, reporting
measurements]`. The Recommendation is a planning text for land mobile
services with a base station; it does not give data for a satellite path or
for two low stations.

### 7.2 The multipath pattern at walking speed

Walking at speed `v` through a pattern of wavelength `λ` gives a maximum
Doppler frequency `v/λ` and crosses half a wavelength in `λ/(2v)` (script
section 9) `[derived]`:

| Band | Wavelength (m) | Doppler at 1.0 to 1.5 m/s (Hz) | Time to walk half a wavelength at 1.25 m/s (s) | Time to walk 0.8 wavelength (s) | Time to walk 40 wavelengths (s) |
| --- | --- | --- | --- | --- | --- |
| 3.6 MHz | 83.3 | 0.012 to 0.018 | 33 | 53 | 2,665 |
| 14.1 MHz | 21.3 | 0.047 to 0.071 | 8.5 | 13.6 | 680 |
| 50.2 MHz | 5.97 | 0.17 to 0.25 | 2.4 | 3.8 | 191 |
| 145.9 MHz | 2.05 | 0.49 to 0.73 | 0.82 | 1.3 | 66 |
| 435.5 MHz | 0.69 | 1.45 to 2.18 | 0.28 | 0.44 | 22 |

If the field is Rayleigh distributed with scatterers all around, the
classical formulas give, at 1.25 m/s `[derived, script sections 9 and 16]`:

| Band | Threshold below the root-mean-square level | Fades per second | Mean fade length (s) | Mean gap between fades (s) |
| --- | --- | --- | --- | --- |
| 14.1 MHz | 3 dB | 0.063 | 6.2 | 9.6 |
| 14.1 MHz | 10 dB | 0.042 | 2.3 | 21 |
| 14.1 MHz | 20 dB | 0.015 | 0.68 | 68 |
| 145.9 MHz | 3 dB | 0.65 | 0.60 | 0.93 |
| 145.9 MHz | 10 dB | 0.44 | 0.22 | 2.1 |
| 145.9 MHz | 20 dB | 0.15 | 0.066 | 6.6 |
| 435.5 MHz | 3 dB | 1.95 | 0.20 | 0.31 |
| 435.5 MHz | 10 dB | 1.30 | 0.073 | 0.69 |
| 435.5 MHz | 20 dB | 0.45 | 0.022 | 2.2 |

The share of time below the threshold does not depend on speed or band: 39 %
below −3 dB, 22 % below −6 dB, 9.5 % below −10 dB and 1.0 % below −20 dB
`[derived]`. These are mean lengths from a formula, not a measured
distribution. The classical theory also gives the distribution of the lengths
of deep fades (durations several times the mean are rare, falling roughly as
the inverse cube of the length), but no source for it was opened in this
pass and it is not used here.

A walker who stops is not protected by motion: standing in a null lasts
until the walker, the vegetation or the satellite moves.

### 7.3 Shadowing by individual trees: measured fade and non-fade lengths

The only fade-length distributions found for tree shadowing are for vehicles
on tree-lined roads receiving a satellite, summarised in GV98 chapter 5. The
main data set is from south-eastern Australia: 1.5 GHz, the satellite at 51
degrees elevation, an antenna with an omnidirectional pattern in azimuth,
vehicle speeds of 5 to 25 m/s, lengths expressed as distance travelled, and
a threshold of 5 dB.

- **Fade lengths** are lognormal: the median is 0.22 m and the standard
  deviation of the natural logarithm is 1.215, for lengths of 0.02 m and
  above, the same for roads with "moderate" and "extreme" shadowing
  `[measured, adopted by ITU-R]`. That gives 10 % of fades longer than
  1.04 m, 1 % longer than 3.7 m and 0.1 % longer than 9.4 m `[derived,
  script section 11]`.
- **Share of the distance in a fade** deeper than `A` decibels is
  `u · exp(−v · A)` per cent, with `u` = 17.57 and `v` = 0.2184 for moderate
  shadowing (2 to 13 dB) and `u` = 95.78 and `v` = 0.1951 for extreme
  shadowing (2 to 15 dB) `[measured fit]`: 5.9 % and 36 % of the distance
  deeper than 5 dB, 2.0 % and 14 % deeper than 10 dB `[derived]`.
- **Non-fade lengths** follow a power law, `β · dd^−γ` per cent of non-fade
  intervals longer than `dd` metres, with `β` = 20.54 and `γ` = 0.58 for
  moderate shadowing (two runs, 33.0 and 8.1 km) and `β` = 11.71 and
  `γ` = 0.8371 for extreme shadowing (one run, 2.4 km) `[measured fit]`. Ten
  per cent of non-fade intervals exceed 3.5 m (moderate) and 1.2 m (extreme);
  half exceed 0.22 m and 0.18 m `[derived, script section 11; see section 14
  for a discrepancy in the handbook's own wording]`.
- **Other elevations** (GV98 Table 5-3, fade length exceeded by 50 % and by
  10 % of fades): central Maryland, 1.5 GHz, 30 degrees: 0.22 and 1.26 m; 45
  degrees: 0.15 and 0.83 m; 60 degrees: 0.12 and 0.59 m. England, 1.3 GHz,
  6 dB threshold, wooded roads: 40 degrees: 0.05 and 0.25 m; 60 degrees: 0.04
  and 0.13 m; 80 degrees: 0.02 and 0.05 m `[measured, second-hand through
  GV98]`. Fades are longer at low elevation.

Converted to a walker `[derived, script section 11]`:

| Share of fades longer than | Length at 1.5 GHz (m) | Time at 1.0 m/s (s) | Time at 1.5 m/s (s) | If lengths scale with wavelength: 435.5 MHz at 1.25 m/s (s) | 145.9 MHz at 1.25 m/s (s) |
| --- | --- | --- | --- | --- | --- |
| 50 % | 0.22 | 0.22 | 0.15 | 0.6 | 1.8 |
| 10 % | 1.04 | 1.0 | 0.70 | 2.9 | 8.6 |
| 1 % | 3.7 | 3.7 | 2.5 | 10 | 31 |
| 0.1 % | 9.4 | 9.4 | 6.3 | 26 | 77 |

The first three columns assume that the lengths are set by the geometry of
branches and gaps and are the same at any frequency; the last two assume
that they are set by the wavelength. Neither assumption was tested below
1.3 GHz. The truth for 145 and 435 MHz probably lies between them, because a
5 dB fade at 1.5 GHz mixes true shadowing (geometric) with interference
between the direct and scattered waves (wavelength-scaled), and because at
145 MHz a single branch is too small against the Fresnel zone of section 4.5
to cast a shadow `[review inference]`. The measurements were also made from
a road beside the trees, not from under a closed canopy.

### 7.4 The dimensions of the forest itself

Whatever the frequency, the obstacles have sizes, and a walker crosses them
in fixed times `[review inference: illustrative dimensions, times derived,
script section 10]`: a trunk 0.4 m thick in about 0.3 s; the 2 to 3 m between
trunks of the dense St Petersburg stand in about 2 s; the 7 m between palms
of the Singapore plantation in 5 to 7 s; a crown 8 m across in 5 to 8 s; a
30 m gap in 20 to 30 s; a 300 m stand in 200 to 300 s. The entry into or
exit from a stand changes the median level by up to the ceiling of
section 2.3 (about 11 dB at 145 MHz, 18 dB at 435 MHz) over the few hundred
metres, that is the few minutes, needed to reach it.

For a station that stands still under trees while a low-orbit satellite
passes, the line of sight sweeps through the canopy instead. If the
satellite's direction changes at 0.05 to 0.3 degrees per second (an assumed
range for a satellite at about 1,000 to 1,500 km altitude, to be checked
against the satellite review of this pass), the line of sight moves at 0.009
to 0.1 m/s at a branch 10 to 20 m away, so it takes 50 to 570 s to cross a
5 m crown and 2 to 23 s to cross a 0.2 m limb `[review inference from an
assumed angular rate]`. Shadowing of a standing station during a pass is
therefore one to two orders of magnitude slower than for a walker.

### 7.5 Is the field inside a forest really Rayleigh at VHF?

P.1406-2 says approximately yes over a few tens of wavelengths. The
lateral-wave evidence of section 3.1 says that deep inside a forest at VHF
two antennas more than 1.5 wavelengths apart still see correlated signals
(coefficient above 0.5), which is not what a fully diffuse field gives
`[measured, abstract only]`. SLM found K of 31 dB at 220 MHz at fixed points
in a suburb, which is a strong steady component. The honest statement is
that Rayleigh fading along a walk is the conservative assumption at 145 MHz
and a realistic one at 435 MHz, and that the actual K along a walk in forest
at these frequencies was not found measured `[review inference]`.

### 7.6 What was not found

No measured decorrelation distance, fade-length distribution or
non-fade-length distribution was found for a pedestrian or any slow receiver
inside forest at HF, 145 MHz or 435 MHz. The paper most likely to hold such
data at a nearby frequency (Oestges and others, 1.9 GHz, moderate antenna
heights, links of roughly 40 to 110 m, which reports temporal fading and
temporal coherence) was read as an abstract only. A 1972 report (Hicks and
Sykes) is described in search results as containing VHF distance-correlation
functions measured in Thai forest; it could not be opened.

## 8 Tropospheric turbulence without vegetation

### 8.1 The standard

P.618-14 states that clear-air effects "are unlikely to produce serious
fading in space telecommunication systems operating at frequencies below
about 10 GHz and at elevation angles above 10°" `[standard]`. Its
scintillation method is stated for 4 to 55 GHz and elevations of 5 degrees
and above: the standard deviation is
`σ = σ_ref · f^(7/12) · g(x) / (sin θ)^1.2` with
`σ_ref = 3.6·10^−3 + 10^−4 · N_wet` decibels, `f` in gigahertz, `g(x)` an
antenna-averaging factor near 1 for small antennas and `N_wet` the wet term
of the radio refractivity, which P.453-14 gives as
`72 e/T + 3.75·10^5 e/T²` from the water-vapour pressure `e` and the
temperature `T` `[standard]`. The fade exceeded for a percentage `p` of the
time is `a(p) · σ`, with `a` = 7.2 at 0.01 %. A separate deep-fade model
applies below 5 degrees and is "expected to be valid at least" from 1 to
45 GHz.

### 8.2 A measurement at 400 MHz

CR76 measured amplitude and angle fluctuations of satellite beacons
simultaneously at 0.4 GHz (the Millstone tracker, beamwidth 2.5 degrees) and
7.3 GHz (the Haystack antenna): 19 data sets between 27 January and 11
December 1975, 458 hours, elevations from 43 degrees to the horizon, in all
weather, in Massachusetts `[measured]`. The author's summary is that
"Tropospheric propagation errors occur at all elevation angles but are of
major concern only at elevation angles below 5 to 10°." At 400 MHz the
root-mean-square fluctuation of the logarithm of power, computed over
five-minute intervals after removing a slow trend, was (Figure III-4, one
day, 1 December 1975) `[measured, read from a plot]`:

| Elevation | 400 MHz, five-minute rms (dB) |
| --- | --- |
| 0.25 to 1 degree | 0.14 to 0.55 |
| 1 to 2 degrees | 0.13 to 0.4 (including Figure IV-17, 29 and 30 April 1975) |
| 2 to 4.5 degrees | 0.075 to 0.2 |
| 33 to 37 degrees | 0.06 to 0.075, which is the receiver noise floor |

Over a full hour during which a satellite set from 1.5 degrees to the
horizon the 400 MHz rms was 1.06 dB, but the author attributes the slow part
of this (periods of 20 to 60 minutes and longer) "primarily" to "interfering
reflections from the ground", not to the atmosphere; the 7.3 GHz record in
the same hour showed 1.95 dB with quasi-periodic fluctuations of 2 to 4
minutes that were atmospheric `[measured]`. The 400 MHz noise floor of
0.07 dB was set by "satellite rotation and thermal noise". The data agree
with the weak-scintillation law in which the fluctuation varies as the 7/12
power of frequency, above 2 to 3 degrees; below that "strong scintillation
occurred" with multipath events.

### 8.3 Values for 145 and 435 MHz

Scaling the 400 MHz measurements by the 7/12 power gives, for 2 to 4.5
degrees, 0.08 to 0.21 dB rms at 435.5 MHz and 0.04 to 0.11 dB rms at
145.9 MHz `[derived by a law the source confirms between 0.4 and 7.3 GHz;
145.9 MHz is below the lowest measured frequency, script section 12]`.

Applying the P.618-14 formula outside its stated range, for a small antenna
and a humid tropical atmosphere (`N_wet` = 150; the P.453-14 formula gives
156 at 30 °C and 85 % humidity and 49 at 15 °C and 60 %) `[standard formula
used outside its validity, script section 12]`:

| Band | Elevation | Standard deviation (dB) | Fade exceeded 1 % of time (dB) | 0.01 % (dB) |
| --- | --- | --- | --- | --- |
| 145.9 MHz | 5 degrees | 0.11 | 0.3 | 0.8 |
| 145.9 MHz | 10 degrees | 0.05 | 0.15 | 0.4 |
| 145.9 MHz | 30 degrees | 0.01 | 0.04 | 0.1 |
| 435.5 MHz | 5 degrees | 0.21 | 0.6 | 1.5 |
| 435.5 MHz | 10 degrees | 0.09 | 0.3 | 0.7 |
| 435.5 MHz | 30 degrees | 0.03 | 0.08 | 0.2 |

The two routes are of the same order at 435 MHz: 0.1 to 0.2 dB from the
formula at 5 degrees (for `N_wet` of 50 to 150) against 0.08 to 0.21 dB
scaled from the measurement at 2 to 4.5 degrees.

### 8.4 What this means for the phrase in the brief

The research brief quotes the concern as "atmospheric turbulence interacting
with vegetation". Clear-air turbulence acting on the radio path by itself is
a tenth of a decibel at 145 and 435 MHz above about 5 degrees, and below
that elevation the measured variation at 400 MHz was mostly ground
reflection `[measured at 400 MHz; derived for 145 MHz]`. The mechanism the
evidence supports is the mechanical one: turbulent wind moves branches and
leaves (section 5). At HF the troposphere is irrelevant to fading and the
ionosphere dominates; P.618-14 Table 2 gives, for contrast, mid-latitude
ionospheric fade depths exceeded for 0.1 % of the time of 25 dB at 100 MHz,
6.2 dB at 200 MHz and 1 dB at 500 MHz `[standard]`, which is the subject of
another review.

## 9 From moderate to worst case, with time scales

The convention used here: **moderate** is the condition described by a
source's own central value; **severe** is roughly the worst tenth of sites or
the source's strongest ordinary class; **worst** is the most adverse
condition any opened source measured, or the limiting distribution where
none did. Every row keeps the frequency at which the evidence was obtained.

| Impairment | Moderate | Severe | Worst | Time structure | Basis |
| --- | --- | --- | --- | --- | --- |
| Median loss, one end in forest, 145 MHz | 0.6 to 2.5 dB at 10 to 50 m depth | 7 dB at 200 m | 11 dB ceiling | constant while the station stays put; changes over minutes when walking in or out | `[modelled from P.833-10]` |
| Median loss, one end in forest, 435 MHz | 1 to 5 dB at 10 to 50 m | 13 dB at 200 m | 18 dB ceiling | as above | `[modelled from P.833-10; Table 1 measured at 466 MHz]` |
| One tree on an elevated path, 870 MHz | 10.6 dB average | 14.3 dB average of the largest | 19.9 dB | for a walker, seconds per crown; for a standing station during a satellite pass, tens to hundreds of seconds | `[measured]`; times `[review inference]` |
| The same scaled to 435 MHz | 5 to 8 dB | 7 to 10 dB | 10 to 14 dB | as above | `[derived, outside the tested range]` |
| The same scaled to 145 MHz | 1 to 4 dB | 1.4 to 6 dB | 2 to 8 dB | as above | `[derived, far outside the tested range]` |
| Slant path through canopy, 50 to 400 MHz | 0.05 dB/m | — | 0.5 dB/m | — | `[measured, abstract only]` |
| Wind fading, 220 MHz, light wind, suburb | 1 % fade 0.4 dB | 1 % fade 2 dB (two standard deviations) | not measured in strong wind | rate 1 to 2 Hz; a third of six-minute records not steady | `[measured; depths derived]` |
| Wind and rain fading, 240 MHz, inside plantation | 1 % fade 0.7 dB in fair weather | — | near Rayleigh in heavy rain with strong wind: 10 dB fades 8.8 % of the time, 20 dB fades 0.9 % | rate not reported; 0.1 to 0.3 s fades about once a second if the 220 MHz rate holds | `[measured K; rest derived or inferred]` |
| Wind fading, 850 and 1,900 MHz | 1 % fade 1.7 and 3.0 dB | 4.5 dB at 850 MHz one standard deviation worse | 15 dB fades at 2.5 GHz in 15 km/h wind | 1 to 2 Hz; fades 0.5 s apart at 2.5 GHz | `[measured]`, 2.5 GHz second-hand |
| Rain and season, 240 to 700 MHz | 1 to 1.5 dB wet against dry (462 MHz) | 8 dB winter to summer (462 MHz) | 8 and 14 dB of mean power, or 17.5 and 24.9 dB by the paper's per-kilometre figure, in a tropical storm over 400 m (240 and 700 MHz) | minutes to months | `[measured]`, partly second-hand |
| Walking through multipath, 145 MHz | — | — | Rayleigh: 39 % of time below −3 dB, 9.5 % below −10 dB | fades 0.2 to 0.6 s, gaps 1 to 2 s | `[derived]` |
| Walking through multipath, 435 MHz | — | — | Rayleigh, same shares | fades 0.07 to 0.2 s, gaps 0.3 to 0.7 s | `[derived]` |
| Walking through multipath, 14 MHz | — | — | Rayleigh, same shares | fades 2 to 6 s, gaps 10 to 20 s | `[derived]` |
| Tree shadowing along a route, 1.5 GHz, 51 degrees | 5.9 % of distance deeper than 5 dB | 36 % of distance deeper than 5 dB ("extreme" road) | — | fades 0.22 m median, 3.7 m at 1 %; gaps 3.5 m and 1.2 m at 10 % | `[measured]` |
| Clear-air turbulence, 400 MHz | at the noise floor above 30 degrees | 0.2 dB rms at 2 to 4.5 degrees | 0.55 dB rms below 1 degree, with ground reflection | minutes | `[measured, read from a plot]` |

## 10 What the evidence favours or rules out (review inference)

Everything in this section is `[review inference]` and describes the
phenomenon, not a design.

1. **Vegetation produces three kinds of loss with three different time
   scales.** A median loss that is constant for a station that does not move
   (up to about 11 dB at 145 MHz and 18 dB at 435 MHz on a long horizontal
   forest path); a slow variation of that median over tens of seconds to
   minutes as a walker or a satellite's line of sight moves between crowns,
   gaps and stands; and a fast variation of tenths of a second to seconds
   from wind and from walking through the interference pattern.
2. **The fast variation is short against a word of 5 s or longer and
   comparable with a tone.** Wind fading at 1 to 2 Hz and walking fades of
   0.07 to 0.6 s at 145 and 435 MHz fall inside the range of tone lengths
   (16 ms to 1.28 s). A long tone spans several fades and a short tone sits
   inside one. Over a word of 5 s or more, many independent fades are
   averaged at 435 MHz (about 18 half-wavelength cells in 5 s at 1.25 m/s),
   fewer at 145 MHz (about 6), and less than one at 14 MHz (script
   section 9).
3. **At HF a walker's multipath fade is as long as a short word.** At 14 MHz
   a walker takes 8.5 s to cross half a wavelength, so a 5 s word can lie
   wholly inside one fade and a 20 s word spans about two cells. This is in
   addition to ionospheric fading.
4. **The slow variation is comparable with a word or with several words.**
   Crossing a crown (5 to 8 s walking; 50 to 570 s for a standing station
   under a satellite pass), a gap (20 to 30 s) or a stand (minutes) removes
   or restores several decibels for a time comparable with words of 5 to
   123 s.
5. **The evidence rules out clear-air turbulence** as a source of loss worth
   designing for at 145 and 435 MHz above about 5 degrees elevation.
6. **The evidence does not allow the depth of wind fading at 145 MHz to be
   bounded.** The light-wind data point to a fraction of a decibel; the storm
   data at 240 MHz point to Rayleigh fading. A reader who needs a worst case
   has, from this evidence, only the Rayleigh distribution.
7. **A steady state cannot be assumed over minutes.** A third of the
   six-minute records at 220 MHz changed character within the record.
8. **Standing still is not safe.** A stationary handheld station in a
   multipath null stays there; only wind, the walker or the satellite's
   motion ends the fade.

## 11 What this review does not establish

- The depth, rate or duration of wind-driven fading through vegetation at
  145 MHz or at any HF frequency. The nearest measurements are at 220 and
  240 MHz.
- The rate of fading in strong wind at any frequency below 2.5 GHz. The
  220 MHz rates are for winds below 15 km/h; the 240 MHz storm data give
  depth only.
- The separate effects of strong wind without rain and of rain without wind
  at VHF. The per-class tables of the 240 and 700 MHz paper were not legible.
- A measured distribution of the durations of individual wind fades at any
  frequency. The sources give K factors, rates and mean durations from a
  formula.
- Any spatial fading statistic (decorrelation distance, fade length,
  non-fade length) for a pedestrian inside forest at HF, VHF or UHF.
- The loss of one tree, or of a closed canopy, on an elevated path at
  145 MHz. The scaling laws were tested only down to 870 MHz, and the one
  direct statement for 50 to 400 MHz is an abstract with a tenfold range.
- Whether fade lengths under trees scale with wavelength or stay fixed in
  metres below 1.3 GHz.
- Any effect of vegetation on HF beyond an extrapolated per-metre loss; in
  particular coupling between an HF antenna and nearby trunks.
- The behaviour of snow- or ice-loaded foliage.
- Statistics for temperate forest in a gale. The storm data are from a
  tropical palm plantation; the light-wind data from a Canadian suburb.
- Anything about gust-by-gust correlation between wind and fading; no source
  opened measured wind at the trees with a resolution of seconds.
- The duration of loss of lock for satellite navigation receivers under
  canopy.
- That the figures of P.833-10 Figure 2 apply to any particular forest; the
  Recommendation itself calls them "only typical".

## 12 Searches not run

Fourteen searches were used, on: the 240 and 700 MHz tropical foliage paper
(twice, the second for its details); near-ground forest measurements at 300
and 1,900 MHz; the forest propagation review and Tamir's lateral wave; wind
influence on propagation through vegetation (Hashim and Stavrou); forest
channel characterization at moderate antenna heights (Oestges); the
Goldhirsh and Vogel handbook; satellite navigation signals under forest
canopy; the Jansky and Bailey tropical propagation reports; spatial fading in
forest at VHF and UHF; the swaying-vegetation fading model (Cheffena and
Ekman); tropospheric scintillation at VHF and UHF; diversity reception in
forest; and the 220, 850 and 1,900 MHz fixed-link study (twice).

Not run, for lack of budget:

- Recommendation ITU-R P.681 (land mobile-satellite propagation), which
  carries the roadside-tree shadowing and fade-duration models in their
  current form.
- Kovacs, Eggers and Olesen on the forest radio channel at VHF and UHF, and
  any pedestrian or manpack forest measurements (military tactical radio
  literature at 30 to 88 MHz).
- Tree sway mechanics: natural frequencies and amplitudes of trunks and
  branches against wind speed, which would give the rate of the random
  apertures independently of radio measurements.
- Loss-of-lock duration statistics for satellite navigation receivers in
  forest (forestry surveying literature).
- Trees and HF: trees as HF antennas, HF antenna performance under canopy.
- Snow and ice on foliage at VHF and UHF.
- Amateur and operator reports of working low-orbit satellites at 145 and
  435 MHz from under trees.
- Radar clutter spectra of wind-blown trees at VHF and UHF, which are a
  direct measurement of the Doppler spectrum of moving vegetation.
- The original Weissberger report and its stated frequency range.

## 13 Sources named but not opened

| Source | Status | Where it is named |
| --- | --- | --- |
| T. Tamir, "On radio-wave propagation in forest environments", IEEE Trans. Antennas Propag. 15(6), 806-817, 1967; and "Radio wave propagation along mixed paths in forest environments", IEEE Trans. Antennas Propag. 25(4), 471-477, 1977; Dence and Tamir, Radio Science 4(4), 1969 | not opened; second-hand through MLN-B17 | section 3.1 |
| M. A. Weissberger, "An initial critical summary of models for predicting the attenuation of radio waves by trees", ECAC-TR-81-101, 1981 | not opened (the repository copy refused the request); second-hand through ML-105 and MLN-B17 | section 3.2 |
| Jansky and Bailey (Atlantic Research Corporation), "Tropical Propagation Research", final reports, 1960s; Sachs and Wyatt; Hicks and Sykes (1972) | not opened (the repository refused the requests); search snippets only | sections 3.3, 7.6 |
| Burrows 1966; Tewari and others 1984, 1990; Swarup and Tewari 1979; Low 1988; Evans 1995; Vincent and Hagn 1969; Sarabandi and Koh 2002; Li and Ling 2009 | not opened; second-hand through MLN-B17 | section 3 |
| W. J. Vogel, J. Goldhirsh, "Tree attenuation at 869 MHz derived from remotely piloted aircraft measurements", IEEE Trans. Antennas Propag., 1986; J. Goldhirsh, W. J. Vogel, "Roadside tree attenuation measurements at UHF for land mobile satellite systems", IEEE Trans. Antennas Propag. 35(5), 589-596, 1987 | not opened; second-hand through GV98 (a search snippet for the 1987 paper mentions worst-case single-tree median fades as high as 15 dB) | section 4.1 |
| Butterworth 1984; Cavdar 1994 and 2003; Sforza and Buonomo 1993; Benzair | not opened; second-hand through GV98 and ML-105 | sections 4.1, 7.3 |
| J. Goldhirsh, W. J. Vogel, NASA Reference Publication 1274, 1992 (predecessor of GV98) | not opened | — |
| Pelet, Salt and Wells 2004; Lewenz 1999; Naz and Falconer 2000; Kajiwara 2000; Perras and Bouchard 2002; Crosby and others 2005; Dal Bello 2000; Liou, Sivertsen and Michelson 2009; Dilworth; Seville; Dalley; Pechac and others 2004 | not opened; second-hand through ML-105 | sections 5.4, 6 |
| M. Cheffena, T. Ekman, "Dynamic Model of Signal Fading due to Swaying Vegetation", EURASIP Journal on Wireless Communications and Networking, 2009 | not opened (three publisher and repository addresses failed); second-hand through ML-105 | section 5.4 |
| Pearce, Burr and Tozer 1999 (random-aperture model) | not opened; second-hand through SLM | section 5.1 |
| Hashim and Stavrou 2006 full text; Hashim thesis full text | abstract only (the thesis file exceeded the fetch limit) | section 5.4 |
| Oestges and others 2009 full text | abstract only (the repository file exceeded the fetch limit) | section 7.6 |
| Joshi and others 2005 full text | abstract only | sections 3.3, 6 |
| Ndzi and others, Progress In Electromagnetics Research B 36, 2012 (plantations, 0.4 to 7.2 GHz) | downloaded; only the header was read; not used | — |
| A University of British Columbia thesis underlying SLM | not opened | — |
| Recommendation ITU-R P.681 | not opened | section 12 |

Identifier strings for Cheffena and Ekman (2009) and for MLN-TWC appeared
only in search results, not on a source or registry page, and are therefore
not recorded as DOIs here.

## 14 Contradictions and doubts

1. **K factor at VHF spans 34 dB between two experiments.** 31.4 dB at
   220 MHz (SLM) against −3.19 dB at 240 MHz (MLN-TVT). The geometries differ
   in every respect that matters (transmitter at 80 m against both antennas
   at 2.15 m; suburb against 400 m of plantation; wind below 15 km/h against
   wind above 40 km/h with heavy rain), so this is a range, not a conflict,
   but it means "wind fading at VHF" has no single value.
2. **Frequency dependence of K reverses in the storm data.** MLN-TVT reports
   a lower K at 240 MHz (−3.19 dB) than at 700 MHz (−1.99 dB) in the worst
   weather, against the trend of SLM and of Hashim and Stavrou (lower K at
   higher frequency). The difference is 1.2 dB between two near-Rayleigh
   states and may be within the estimation error of the moment method, which
   is unreliable near K of 0 dB; the paper's uncertainty was not available.
3. **K against wind speed.** Exponential, inverse, linear and none have all
   been reported (section 5.5). The review ML-105 calls the matter "not
   conclusive".
4. **Rate against carrier frequency.** SLM measures the same rate at 220, 850
   and 1,900 MHz; the P.833-10 and Cheffena models, and the 10 ms drop-outs
   at 38 to 42 GHz, imply a rate that grows with frequency. Both can be true
   if different mechanisms dominate below and above a few gigahertz, but no
   opened source measures the transition.
5. **Wet foliage.** 1 to 1.5 dB at 462 MHz (Evans), 8 and 14 dB at 240 and
   700 MHz in a tropical storm (MLN-TVT), 29 to 32 dB at 1,900 MHz (Joshi,
   second-hand), "very little difference" at 37 GHz (Seville). The Joshi
   figure is 0.2 to 0.6 dB/m of extra loss, three to ten times the storm
   figure at 700 MHz, and is seen only through a citing review; it should not
   be used without the original.
6. **Per-metre figures differ about eightfold between geometries.**
   About 1.3 dB/m for single trees at 870 MHz (GV98), 0.3 dB/m for Butterworth
   at 800 MHz, 0.17 dB/m for woodland at 949 MHz (P.833-10 Table 1). GV98
   explains part of this by the definition of path length and by the
   difference between one crown and a stand with gaps. A per-metre constant
   must not be moved from one geometry to another.
7. **P.833-10 against the 870 MHz single-tree data.** The Recommendation's
   own rule for one tree at or below 1 GHz (specific attenuation times path)
   gives about 2 dB for a 10 m crown at 870 MHz against the measured 10.6 dB
   average. The Recommendation says its rule overestimates; the measurements
   say it underestimates by a factor of five to six on elevated paths.
8. **Scaling exponent.** The exponential law is quoted with `b` = 1.173
   (ML-105, from a 1993 paper) and `b` = 1.5 (GV98). Carried to 145 MHz the
   square-root and exponential laws give 4.3 and 1.0 dB for the average tree.
9. **Handbook wording on non-fade lengths.** GV98 states non-fade lengths of
   0.22 m and 0.18 m "at the 10% and 90% levels" (with 3.5 m and 1.2 m). By
   its own equation (5-6) and Table 5-4 constants, 0.22 m and 0.18 m are the
   50 % points; the 90 % points are 0.08 m and 0.09 m (script section 11).
   The 10 % values agree. This review uses the equation.
10. **Rayleigh field against correlated field in forest.** P.1406-2 says the
    field in forested areas is approximately Rayleigh over tens of
    wavelengths; MLN-TWC (abstract) and Vincent and Hagn find high
    correlation between separated antennas at VHF because of the lateral
    wave (section 7.5).
11. **The brief against the evidence.** The brief names "atmospheric
    turbulence interacting with vegetation". The measurements support wind
    moving vegetation; turbulence of the refractive index is negligible at
    these frequencies and elevations (section 8.4). The brief's "repeated
    fading" from "walking through a forested area" is supported, with the
    qualification that no measurement of it at 145 or 435 MHz was found and
    the durations in section 7 are derived.
12. **Citation of MLN-TVT.** The reference list of MLN-B17 gives volume 58
    number 9, May 2009. The reproduction of the paper itself carries volume
    58, number 8, October 2009, with running page numbers 4023 to 4030; this
    review uses the paper's own. The paper was read in a third-party
    reproduction, not from the publisher.
13. **Two sizes of storm loss in MLN-TVT.** The same paper gives an 8 and
    14 dB fall of mean received power and an extra attenuation of 43.7 and
    62.2 dB/km (17.5 and 24.9 dB over its 400 m) for extreme weather, without
    explaining the difference in the text read; its Table I was not legible.
    The extreme-weather sample was small by the authors' own account. A
    reader should treat 8 to 17.5 dB at 240 MHz as the range.
14. **Authors of ML-105.** The scope given to this reviewer named Meng, Lee
    and Ng as authors of the review in Progress In Electromagnetics Research
    105; the paper as opened has two authors, Meng and Lee.
15. **The NASA Langley percentages.** "60% loss @ 10m" and "90% loss @ 20m"
    come from slides, may be of power or of carrier-to-noise density in
    decibels, and are affected by the receiver's detection threshold by the
    authors' own account.
16. **Reading of plots.** The Figure 2 values of P.833-10 and the Crane
    figures were read from printed plots by this reviewer; the interpolated
    line misses the Recommendation's own 105.9 MHz table entry by a factor
    of two.
