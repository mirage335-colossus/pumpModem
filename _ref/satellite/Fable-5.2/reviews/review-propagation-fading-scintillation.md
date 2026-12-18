# Review: Propagation, fading and scintillation on amateur LEO linear-transponder links (channel effects other than bulk orbital Doppler, 145.8–146 MHz and 435–438 MHz)

Date: 17 December 2026. Scope: every channel effect other than the bulk orbital Doppler shift that disturbs a narrowband weak signal through an amateur low-Earth-orbit (LEO) linear transponder with fixed omnidirectional ground antennas: ionospheric scintillation, Faraday rotation and other smooth-ionosphere terms, satellite spin and tumble, ground multipath, low-elevation effects, noise and interference; 29 MHz briefly, with notes for 1.2, 2.4 and 10 GHz. Method: about 26 web searches were completed before a search budget shared with other work ran out (eight further queries, listed in "What this review could not establish", were not run); about 75 page fetches of roughly 60 distinct documents, of which about 40 were read in substance, most of them as full text (ITU-R PDFs, DTIC technical reports through an open full-text mirror, NTIA reports, AMSAT documents). Derived numbers come from a standard-library Python script, `scripts/review-propagation-fading-scintillation-derived.py`, whose output is `scripts/review-propagation-fading-scintillation-derived.out.txt`.

Conventions. Every quantitative claim carries an evidence label in square brackets, with the number of independent units where it matters. "LEO" and "GEO" (geostationary or quasi-stationary source) are marked on every scintillation result, with the frequency at which it was measured, because the time scales of the two cases differ by an order of magnitude. Nothing is scaled across frequency without naming the law and where it stops being valid. "One-way" means a single ground-to-satellite or satellite-to-ground traverse; a complete transponder contact has two such traverses at two frequencies.

## Summary of the most important findings

1. **Time scales are set by the satellite, not by the ionosphere.** A LEO line of sight sweeps through the ionosphere at about 1.5–5 km/s, against 0.03–0.3 km/s of plasma drift for a geostationary path [derived; measured drift values from GEO spaced-receiver work]. The ITU-R guidance that scintillation fades at roughly 0.1–1 Hz is illustrated with geostationary 4 GHz data and does not transfer to LEO at VHF/UHF [standard, review inference]. Measured LEO fading at 150 and 400 MHz is one to two orders of magnitude faster: fade rates of 4–9 Hz and mean fade durations of 50–80 ms on one severely disturbed pass [measured; one site, one pass in detail].
2. **Measured worst cases on LEO paths.** Peak-to-peak fading of 40 dB at 150 MHz and 45 dB at 400 MHz on one pass seen from a mid-latitude site looking north at about 8° elevation during the storm of 4 August 1972 (Kp 8) [measured; one satellite pass]. Complex decorrelation times down to 24 ms and one-sigma Doppler spreads of 4.9 Hz (95th percentile) and 7.5 Hz (99th) at 137.7 MHz, and 1.6 Hz and 2.1 Hz at 413 MHz, on eleven selected near-midnight equatorial passes at solar maximum [measured; one satellite, one site, 11 passes; selection rule not stated].
3. **Quiet mid-latitude paths are benign as far as the ionosphere goes.** The ITU-R mid-latitude fade-depth table, interpolated, gives about 3 dB exceeded for 1% of the time and about 12 dB for 0.1% at 146 MHz, and 0.3 dB and 1.3 dB at 436 MHz [derived from a standard table whose underlying data and orbit type are not stated]. In those conditions coherence is limited by satellite rotation, ground multipath and the two radios, not by the ionosphere [review inference].
4. **A mid-latitude station is not always a mid-latitude path.** At 10° elevation the line of sight crosses the F region about 1,200 km away, and at 5° about 1,600 km away [derived]. Low passes toward the pole therefore look through the auroral ionosphere; the 40–45 dB event in item 2 was exactly that geometry [measured; one pass].
5. **Frequency scaling is steep but breaks down when it matters most.** In weak and moderate scintillation S4 falls as f^-1.5, so 436 MHz sees about one fifth of the S4 at 146 MHz; phase scintillation falls as 1/f [standard]. In strong scatter both bands saturate towards Rayleigh fading and the scaling of S4 stops, while the coherence time still lengthens roughly in proportion to frequency (index about 0.9 between 158 and 422 MHz) [measured; one radar, five passes].
6. **Faraday rotation is a 2 m (and 10 m) problem, not a 70 cm one.** A smooth-ionosphere model gives roughly 1–6 linear-polarisation nulls per pass at 145.9 MHz for vertical electron content of 5–20 TECU and 14–29 for 50–100 TECU, against 0–3 per pass at 435.6 MHz and hundreds at 29.5 MHz [derived, upper bound]. Operators report about 3–6 fades per pass at 145 MHz and one or two at 435 MHz [operator report; one author, 1994–2000]. With a circularly polarised antenna at either end the rotation costs no amplitude and shifts the frequency by 0.02 Hz or less [derived].
7. **The ionosphere also adds a small frequency offset that orbital prediction does not contain.** The changing slant electron content of a smooth ionosphere shifts 145.9 MHz by about 0.2–5 Hz and 435.6 MHz by about 0.1–1.6 Hz at the fastest point of a pass, for 5–100 TECU, and it scales as 1/f, the opposite way to geometric Doppler [derived]. It changes over minutes, so it is an offset rather than a spread.
8. **Satellite rotation spans three orders of magnitude.** AO-7 turns once in about 20 minutes (2023) [documentation]; FO-29 was measured at 10.7–16.3 s per turn in 1999 [measured; one telemetry analysis]; AO-73 has tumbled at 2–5 s per turn and about 30 rpm [documentation, 2022–2023]; RS-44, still bolted to its upper stage, gives strong signals with short deep fades and no published period was found [documentation]. Rotation puts spectral lines at the rotation rate (0.001–0.5 Hz), negligible against 6.25 Hz tone spacing, but its amplitude nulls recur every 1–8 s on the fast spinners, comparable with a single 5–13 s word [derived].
9. **Ground reflection lobing is slow and deep at low elevation.** An antenna h above flat ground has 2h/λ lobes between horizon and zenith: about 10 at 146 MHz and 29 at 436 MHz for 10 m [derived], matching an operator's rule of ten fades for a 10 m mast [operator report]. Fade periods at 10° elevation are tens of seconds to minutes [derived]. The ITU-R land-mobile-satellite models rest on measurements at 870 MHz and above and give no validated statistics for 146 or 436 MHz [standard].
10. **Noise at 2 m is site-dominated and impulsive; 70 cm is quiet on the ground and noisy in orbit.** Measured median man-made noise near 137 MHz ranges from about 4 dB above thermal at quiet residential sites to 17.5 dB in business districts, and a later campaign found 14 dB (interpolated) at "residential" sites near roads and shops [measured; two campaigns, four sites each, one metropolitan area]. Near 401 MHz man-made noise was at or below a 6 dB receiver [measured]. In orbit the 435–438 MHz band carries pulsed, radar-like, non-Gaussian interference over Europe and North America, 6–7 dB above elsewhere for the strongest fifth of samples [measured; one CubeSat, 300 five-second records, relative levels only].
11. **Solar-cycle context.** Solar Cycle 25 reached its maximum in October 2024 according to the SILSO home page read on 17 December 2026 [documentation]. The current period is therefore the early declining phase; the equatorial and auroral statistics quoted here for solar maximum (1979–1981, 1989) describe conditions more severe than a typical evening in 2027–2029, and those for solar minimum (1976–1977, 1984–1986, 2005–2006) less severe [review inference].

## 1. Geometry that fixes the scales

All values in this section are [derived] with a spherical Earth, circular orbits, an overhead pass in the magnetic meridian and a thin ionospheric shell at 350 km (script sections 1, 2 and 11). Satellite heights are generic: 500 km for CubeSats, 800 km and 1,340 km as round figures for the higher linear-transponder satellites, 1,450 km for AO-7 (1,444 × 1,459 km, inclination 101.7° [documentation, AMSAT page read December 2026]).

### 1.1 Path-loss swing and pass duration

| Satellite height | Extra free-space loss over zenith at 0° / 5° / 10° / 20° / 30° / 45° elevation (dB) | Overhead pass above 0° / above 10° (min) |
|---|---|---|
| 500 km | 14.2 / 12.4 / 10.6 / 7.6 / 5.2 / 2.7 | 11.5 / 7.4 |
| 800 km | 12.3 / 10.8 / 9.4 / 6.9 / 4.8 / 2.6 | 15.3 / 10.6 |
| 1,340 km | 10.2 / 9.1 / 8.0 / 6.0 / 4.3 / 2.3 | 21.4 / 15.9 |
| 1,450 km | 9.9 / 8.8 / 7.8 / 5.9 / 4.2 / 2.3 | 22.6 / 17.0 |

The "10–12 dB" swing in the brief is the horizon-to-zenith figure for 800–1,340 km [derived]. It is independent of frequency.

### 1.2 Where the path meets the ionosphere

| Elevation | Ground distance to the 350 km pierce point |
|---|---|
| 5° | 1,580 km |
| 10° | 1,224 km |
| 20° | 782 km |
| 30° | 536 km |
| 45° | 324 km |
| 60° | 190 km |

A station at 50° geomagnetic latitude looking north at 10° elevation samples the ionosphere near 61°, inside the night-time auroral scintillation region during disturbed periods [derived; boundary positions in section 2.6].

### 1.3 Scan speed, Fresnel scale and corner frequency

The intensity pattern of weak scintillation is dominated by irregularities near the Fresnel scale sqrt(λ·z), with z the reduced distance z1·z2/(z1+z2) between screen, receiver and satellite; the spectrum of intensity flattens below a corner frequency equal to the scan speed across the line of sight divided by that scale [standard physics; formula as used by Crane 1974].

| Satellite height | Scan speed across the path at the pierce point, overhead pass, 10° / 20° / 45° / 85° elevation (km/s) | Fresnel scale at 145.9 MHz, 10° → 85° (m) | Fresnel scale at 435.6 MHz (m) | Corner frequency at 145.9 MHz (Hz) | Corner frequency at 435.6 MHz (Hz) |
|---|---|---|---|---|---|
| 500 km | 2.39 / 2.74 / 4.06 / 5.31 | – | – | 3.0–11.4 | 5.3–19.7 |
| 800 km | 1.99 / 2.03 / 2.61 / 3.25 | 1,097 → 637 | 635 → 369 | 1.8–5.1 | 3.1–8.8 |
| 1,340 km | 1.61 / 1.48 / 1.61 / 1.87 | 1,282 → 730 | 742 → 423 | 1.3–2.6 | 2.2–4.4 |
| 1,450 km | 1.56 / 1.41 / 1.49 / 1.72 | – | – | 1.2–2.3 | 2.1–4.0 |

Three cautions apply. First, a side pass at closest approach scans faster than an overhead pass at the same elevation (for example 2.8 km/s against 1.6 km/s at 10° for 1,340 km), giving corner frequencies of 2.1–2.3 Hz at 145.9 MHz and 3.7–4.0 Hz at 435.6 MHz for that satellite [derived]. Second, these are full geometric speeds. Irregularities are elongated along the magnetic field, and a path that scans along them sees a much lower effective speed: effective scan velocities of 200–1,630 m/s, mean 730 m/s, were fitted for a 767 km target over Kwajalein, where the geometric speed is several km/s [measured; one radar, five passes; Rogers et al. 2009]. Third, the corner frequency describes weak scatter; in strong scatter the spectrum broadens well beyond it (section 2.5). As a check on the model, Crane (1974) quotes a ray speed near 1.0 km/s and Fresnel-zone sizes of 1.1 km (150 MHz) and 0.7 km (400 MHz) at 18° elevation for a pass off to the north-west of a 1,000 km satellite, with weak-scatter spectra flattening near 0.9 Hz and 1.5 Hz; the script gives 1,028 m and 595 m and, for an overhead pass, 1.77 km/s [measured against derived].

The corner frequency rises only as the square root of frequency: 1.73 times higher at 435.6 MHz than at 145.9 MHz, 1.7 times higher again at 1,269 MHz [derived]. At 29.5 MHz it is 0.5–1.1 Hz for AO-7 [derived].

## 2. Ionospheric scintillation

### 2.1 What the current ITU-R texts say

Recommendation ITU-R P.531-16 (September 2025, in force; it supersedes P.531-15 of August 2023) is the current ionospheric text [standard; opened]. Its points relevant here:

- It covers 0.1–12 GHz and states that its frequency laws hold down to about 100 MHz except in very severe disturbance [standard]. It notes that effects may be particularly significant for non-geostationary systems [standard].
- S4 below 0.3 is weak, 0.3–0.6 moderate, above 0.6 strong. In weak and moderate conditions S4 varies as f^-1.5; in strong conditions the exponent falls because of saturation; S4 tends to 1 (Rayleigh fading) and occasionally reaches 1.5 [standard].
- Phase scintillation is Gaussian with zero mean; in equatorial weak and moderate conditions its standard deviation in radians is numerically similar to S4 [standard].
- Peak-to-peak fluctuation is related to S4 by Pfluc = 27.5·S4^1.26 dB: 1.5 dB at S4 = 0.1, 6.0 dB at 0.3, 11.5 dB at 0.5, 14.4 dB at 0.6, 20.8 dB at 0.8 and 27.5 dB at 1.0 [standard; values recomputed in the script].
- Two regions matter: high latitudes, and within about 20° of the magnetic equator, where activity begins after sunset, lasts from half an hour to hours and occurs on nearly every evening at solar maximum. Mid-latitude scintillation is described as exceptional, tied to storms [standard].
- The fading rate is given as roughly 0.1–1 Hz, with power spectra falling as f^-1 to f^-6 and f^-3 recommended; the accompanying spectra are from a geostationary satellite at 4 GHz [standard; GEO, 4 GHz].
- S4 squared grows as the secant of the zenith angle up to about 70° [standard].
- Its Figure 5 shows S4 at 150 and 400 MHz from polar-orbiting Tsykada satellites at Kiruna, Luleå and Kokkola during the storm of 30 October 2003, covering weak to strong scintillation at both frequencies [standard figure; LEO, 150/400 MHz, three sites, one day; values not extracted].

Recommendation ITU-R P.618-14 (August 2023, in force) gives the only tabulated mid-latitude numbers found [standard; opened]:

| Percentage of time | 0.1 GHz | 0.2 GHz | 0.5 GHz | 1 GHz | Interpolated to 145.9 MHz | Interpolated to 435.6 MHz |
|---|---|---|---|---|---|---|
| 1% | 5.9 dB | 1.5 dB | 0.2 dB | 0.1 dB | 2.8 dB | 0.3 dB |
| 0.5% | 9.3 dB | 2.3 dB | 0.4 dB | 0.1 dB | 4.3 dB | 0.5 dB |
| 0.2% | 16.6 dB | 4.2 dB | 0.7 dB | 0.2 dB | 7.8 dB | 0.9 dB |
| 0.1% | 25 dB | 6.2 dB | 1 dB | 0.3 dB | 11.7 dB | 1.3 dB |

The four ITU columns are [standard]; the last two are log-log interpolations [derived]. The table's own values fall as about f^-2 between 0.1 and 0.5 GHz [derived], steeper than the f^-1.5 law for S4, and the text does not say whether the source data were geostationary or orbiting or from which years. It should be read as an order of magnitude for an ordinary mid-latitude path, not as a LEO statistic.

P.618-14 Table 1 adds that equatorial scintillation near the early-evening equinox at high sunspot number exceeds 20 dB peak-to-peak at 1 GHz, about 10 dB at 3 GHz and about 4 dB at 10 GHz, and refers to P.531 for lower frequencies [standard].

### 2.2 Measurements on LEO paths at VHF and UHF

| Source (mark in Sources) | Path and frequency | Place and period | Sample | Result |
|---|---|---|---|---|
| Crane 1974 | LEO, about 1,000 km navigation satellites, 150 and 400 MHz, one-way, large tracking antenna, 15 samples/s | Millstone Hill, Massachusetts, invariant latitude 56°, January 1971 – March 1973 | 2,471 passes for statistics; one pass (4 August 1972, Kp 8) in detail | See below [measured] |
| Fremouw, Lansinger & Miller 1981 | LEO, Wideband satellite (about 1,030 km), 138 MHz, phase detrended at 10 s | Poker Flat, Alaska, May 1976 – February 1979 | 1,043 passes; 35,223 three-frequency records | Night-time seasonal means: S4 0.15–0.47; S4 > 0.3 for 10–68% of the time; phase 0.6–2.5 rad rms; above 1 rad for 17–69% of the time, rising with solar activity [measured; OCR of the table partly uncertain] |
| Livingston, Rino et al. 1977 | LEO, Wideband, VHF/UHF/L band | Poker Flat, Ancon (Peru), Kwajalein, 1976–1977 | more than 700 passes | Saturated VHF scintillation (S4 about 1) generally accompanies active auroral passes; phase scales with wavelength; phase spectral index between 2 and 4 [measured] |
| Mokole 1991 | LEO, Wideband (1,030 km), 137.67, 413.02 and 1,239.07 MHz, complex decorrelation time, 2 ms samples | Kwajalein 1979 (solar maximum, 11 selected passes near local midnight, days 162–212) and Ancon 1977 (near solar minimum) | pass selection rule and sample counts not stated | See section 2.5 [measured] |
| Rogers, Cannon & Groves 2009 | LEO target at 767 km, two-way radar, 158 and 422 MHz | Kwajalein (9.4°N), 2005–2006, 20:51–22:31 local time, solar minimum | 5 passes; 609 scattering functions of 3.6 s; elevation above 20° | See section 2.5 [measured] |
| Basu et al. 1988 (AFGL-TR-88-0274) | LEO, HiLat (about 800 km), 137 MHz, 30 s phase window | Tromsø, Norway, 1984–1985, quiet (Kp < 3.5), solar minimum | pass count not stated | Rms phase above 5 rad in the 65–67.5° invariant-latitude band from before midnight to dawn, where the path lies along the magnetic L shell; the S4 enhancement there is much weaker than the phase enhancement [measured] |
| MacKenzie, Basu & Pruneau 1990 | LEO, HiLat, 137 MHz | Tromsø, February–April of 1984, 1988 and 1989 | values in figures only | 1984 and 1988 similar; in 1989 (sunspot number rising to about 160) phase scintillation much higher in every bin and S4 higher near noon and midnight [measured; numbers not extracted] |
| Kersley, Pryse & Russell (about 1989) | LEO navigation satellites, 150 MHz referenced to 400 MHz | Lerwick, Shetland (60.1°N), from July 1987 | more than 13,500 passes, about 450,000 twenty-second records | Occurrence of S4 > 0.2 much lower than at auroral sites, higher at equinox than in winter; numbers only in contour plots; mean scintillation boundary 68.9°N (standard deviation 3.7°, 87 cases) [measured] |
| van de Kamp & Cannon (title in Sources) | LEO beacons, 150 and 400 MHz, spaced antennas | Ascension Island | not known | Spatial decorrelation distance of phase about 10 km without scintillation, falling to about 100 m at VHF and 300 m at UHF as scintillation strengthens [measured; second-hand, from a search-engine summary] |
| Amateur operators, May 2019 | LEO FM CubeSats (AO-91/92/95), 145 MHz down, 435 MHz up | Taiwan, near the northern anomaly crest, solar minimum | one mailing-list thread | Deep fast fading and difficulty opening the satellites, attributed by the reporters to equatorial scintillation, with an estimated 20 dB of extra loss on 70 cm [operator report; attribution not verified] |

**Crane 1974 in detail** [measured, all of this paragraph; LEO; 150 and 400 MHz; one site]. On the Kp 8 pass, with the path through the auroral region at elevations below 10°, the peak-to-peak fluctuation reached 45 dB at 400 MHz and 40 dB at 150 MHz. The rms deviation of log-power saturated near 5.6 dB at both frequencies, the Rayleigh value, and the 150 MHz amplitude distribution tested as Rayleigh. The mean time spent more than 3 dB below the mean log-power was 0.08 s at 400 MHz and 0.05 s at 150 MHz, at the limit of the 15 Hz sampling. Fade rates were 3.8 Hz (400 MHz) and 6.2 Hz (150 MHz) in the quiet part of the pass, where receiver noise contributes, and 7.2 Hz and 9.2 Hz in the disturbed part. Strong-scatter spectra were flat out to the 7.5 Hz Nyquist limit, so the true width was not resolved. The two frequencies were uncorrelated, and the author concluded that neither frequency nor polarisation diversity would help at UHF. Data below 2° elevation were discarded as contaminated by tropospheric scintillation and surface multipath. In the statistical set, the 64–66° invariant-latitude band showed S4 > 0.2 at 400 MHz on fewer than 10% of occasions, and the 44–46° band so rarely (0–2 passes per three-hour local-time bin, outside 21–24 h) that no diurnal trend could be drawn. Only the auroral band depended on Kp.

The fade durations convert, for Rayleigh fading and a Gaussian Doppler spectrum, to rms Doppler widths of at least 3.5 Hz at 150 MHz and at least 2.2 Hz at 400 MHz (fade-rate route: at least 2.6 Hz and 2.0 Hz), or complex decorrelation times of at most about 60–110 ms [derived; lower bounds on width because the record was sampled at 15 Hz; script sections 13 and 14a].

### 2.3 Measurements on geostationary and quasi-stationary paths (244–257 MHz, 1.5 GHz)

These are the densest long-term statistics available, but the source hardly moves, so their time scales are set by plasma drift. They are listed separately for that reason.

| Source | Path and frequency | Place, period | Result |
|---|---|---|---|
| Basu, MacKenzie & Basu 1988 (Radio Science 23, 363–378) | GEO and quasi-stationary polar beacons, 250 MHz; GEO 1.5 GHz | Goose Bay (auroral), Thule (polar cap), Ascension Island (anomaly crest), Huancayo (magnetic equator); 1979–1986 | Solar maximum: median fades about 15 dB and rms phase about 3 rad (82 s detrend) at Goose Bay under disturbance; about 20 dB and 3–4 rad at Thule, upper decile 12 rad, with 20 dB fades about half the time in 1979. Solar minimum: 5 dB fades at Thule for under 5% (abstract) or 10% (summary) of the time, an internal inconsistency in the paper. Ascension, 244 MHz: median rms phase about 5 rad (100 s detrend), upper decile about 16 rad; decorrelation time about 0.1 s in intense events; Thule smallest decorrelation time about 0.3 s; L band 0.4 s [measured; GEO] |
| Basu et al. 1987 (AFGL-TR-87-0148) | GEO, 244 and 257 MHz, 1.5 and 3.9 GHz | Ascension Island; Thule; Goose Bay | 257 MHz S4 0.88 while 1.5 GHz was saturated; decorrelation time at 244 MHz falling from about 1 s to 0.05 s as phase spectral strength rose; about 0.1–0.13 s at 257 MHz; drift 100–200 m/s at the equator, 65–390 m/s in one night and 100–1,000 m/s within 30 minutes at Goose Bay [measured; GEO] |
| Basu & Whitney 1983 (in AFGL-TR-84-0032) | GEO, 249 MHz | Ancon, Peru (dip 2°N) | Intensity correlation time 4.6 → 2.6 s as S4 rose from 0.50 to 0.92 at about 70 m/s drift; 0.83 s at about 160 m/s for S4 near 0.9 [measured; GEO; four three-minute segments] |
| Yeh & Liu 1979 | GEO, 257.55 MHz | Natal, Brazil, 27 February – 13 March 1978 | Night-time fading on 10 of 15 nights; peak-to-peak commonly above 20 dB; fading rate from about 1 per second to 6 per minute; drift 30–150 m/s [measured; GEO; 15 nights] |
| DasGupta et al. 1982 (in AFGL-TR-84-0032) | GEO, 137 MHz | Arequipa, Peru | VHF scintillation usually saturated when present; patches lasting about 1 h (September) to 6 h (December) [measured; GEO] |

For the same irregularities a LEO path with an effective scan speed of 0.7–3 km/s decorrelates roughly 5–30 times faster than a geostationary path with 100–150 m/s drift [review inference]. The LEO data bear this out: 0.1 s at 244 MHz from Ascension (GEO) against 24–60 ms at 137–150 MHz (LEO).

### 2.4 Frequency scaling: laws and limits

| Quantity | Law | Valid | Not valid | Factor 145.9 → 435.6 MHz |
|---|---|---|---|---|
| S4 | f^-1.5 [standard] | S4 below about 0.6 at the lower frequency | Strong scatter: both bands saturate near 1; exponent falls towards 0 | 0.19 |
| Rms phase | f^-1 [standard; measured on Wideband] | Fixed detrend interval; refractive (large-scale) regime | Comparisons across different detrend intervals (10 s, 30 s, 82 s, 100 s all appear above) | 0.34 |
| Fresnel corner frequency | f^+0.5 [derived] | Weak scatter | Strong scatter | 1.73 |
| Coherence time in strong scatter | about f^+0.9 [measured; 158 → 422 MHz, one radar] | Between about 150 and 450 MHz in the conditions sampled | Extrapolation to 29 MHz or above 1 GHz is untested here | about 2.7 |
| S4 index between 158 and 422 MHz | falls from 1.6 to 0.8 as scintillation strengthens [measured; same radar] | – | – | – |
| Faraday rotation, absorption, group delay | f^-2 [standard] | Above the plasma frequency by a wide margin | 29 MHz near critical frequency | 0.11 |
| Ionospheric (phase) Doppler | f^-1 [derived from the standard's phase advance] | as above | – | 0.33 |

Scaling factors between the measurement frequencies and the amateur bands are small in the weak regime: 137.67 → 145.9 MHz multiplies S4 by 0.92; 150 → 145.9 MHz by 1.04; 413 → 435.6 MHz by 0.92; 400 → 435.6 MHz by 0.88; 250 → 145.9 MHz by 2.2 and 250 → 435.6 MHz by 0.44 [derived]. The Wideband and navigation-satellite frequencies are therefore near-direct proxies for the two amateur bands; the 250 MHz geostationary data are not.

### 2.5 Coherence time and Doppler spread on LEO paths

**Mokole 1991** [measured; LEO, 1,030 km; one-way; equatorial; near midnight]. The complex decorrelation time τ0 is tied to a Gaussian Doppler spectrum of one-sigma width σ = 1/(π·τ0·√2).

| Quantity | 137.67 MHz, Kwajalein 1979 (solar maximum) | 137.67 MHz, Ancon 1977 | 413.02 MHz, Kwajalein 1979 | 413.02 MHz, Ancon 1977 | 1,239 MHz, Kwajalein / Ancon |
|---|---|---|---|---|---|
| Share of samples with τ0 < 0.256 s | 58.9% | 26.3% | 17.4% | 3.4% | 0.05% / 0.10% |
| Share with τ0 > 4.5 s | 17.5% | 4.9% | 44.8% | 34.1% | 70.8% / 84.4% |
| One-sigma Doppler width, 95th percentile | 4.90 Hz | 2.74 Hz | 1.58 Hz | 0.74 Hz | 0.26 / 0.10 Hz |
| One-sigma Doppler width, 99th percentile | 7.46 Hz | 4.66 Hz | 2.14 Hz | 1.38 Hz | 0.46 / 0.22 Hz |
| Smallest τ0 (largest width) | 24 ms (9.38 Hz) | 24 ms | 24 ms | 24 ms | 24 ms |

The 24 ms minimum is the same at every frequency and in both data sets, which suggests a processing floor rather than physics; the report does not explain it [review inference]. The passes were chosen by the author as representative of the most severe conditions, at daily sunspot numbers of 135–218, so the percentages describe disturbed equatorial nights near midnight, not all nights. The full two-sigma width is twice the tabulated value.

**Rogers, Cannon & Groves 2009** [measured; LEO target; two-way radar path; equatorial; solar minimum]. The coherence time, defined as the reciprocal of the Doppler spread, follows CT = 1.46·exp(−1.40·S4) s at 158 MHz and CT = 2.31·exp(−1.10·S4) s at 422 MHz, where S4 is the two-way index at 422 MHz. That gives 0.73 s and 1.33 s at S4 = 0.5, 0.36 s and 0.77 s at S4 = 1 (Doppler spreads of 2.8 and 1.3 Hz), 0.18 s and 0.44 s at S4 = 1.5 [derived from the fits]. At fixed S4 the coherence time varied by a factor of two to three with effective scan velocity: 0.39 s against 0.23 s at 158 MHz and 0.95 s against 0.48 s at 422 MHz at S4 = 1 for the slow and fast velocity groups. Below 100 ms was reached at S4 above 1.5 with the highest effective velocities. The coherence bandwidth fell as low as 0.7 MHz at 158 MHz, far wider than an SSB channel, so the fading is flat across the passband [measured]. A two-way path crosses the same irregularities twice; a one-way link in the same ionosphere would show longer coherence times, by a factor this review cannot state with confidence [review inference].

**Consistency check** [review inference]. For a 1,000 km satellite overhead the diffraction pattern crosses the ground at about 4 km/s; the Ascension Island decorrelation distances of 100 m (VHF) and 300 m (UHF) then correspond to 25 ms and 76 ms, the same order as Mokole's floor and Crane's fade durations (script section 14h).

**Auroral and polar LEO paths.** No distribution of decorrelation time from HiLat, Polar BEAR or Wideband auroral data was found in the texts opened. Crane's single disturbed pass is the only direct LEO evidence here (rms width at least 2–3.5 Hz at both frequencies). Auroral plasma drifts of up to 1 km/s add to or subtract from the satellite scan, and sheet-like irregularities aligned with L shells produce strong localised phase enhancements when the path runs along them [measured; Fremouw et al. 1981; Basu et al. 1988].

**What the numbers mean for tone spacing** [review inference]. Taking the brief's planning rule (spacing at least twice the declared Doppler width) and reading "width" as the one-sigma value, 6.25 Hz spacing tolerates 3.1 Hz, 15.625 Hz tolerates 7.8 Hz and 31.25 Hz tolerates 15.6 Hz. On that reading 6.25 Hz spacing at 137.7 MHz fails on more than 5% of Mokole's Kwajalein solar-maximum samples (95th percentile 4.9 Hz) and on between 1% and 5% of the Ancon samples (95th percentile 2.7 Hz, 99th 4.7 Hz), and survives more than 99% of both sets at 413 MHz (99th percentile 2.1 Hz); 15.625 Hz spacing survives about 99% of the Kwajalein samples at VHF (99th percentile 7.5 Hz). If "width" is read as the full two-sigma width, each spacing tolerates half as much: 6.25 Hz spacing then also fails on about 5% of the Kwajalein samples at 413 MHz (95th percentile 1.6 Hz against a limit of 1.56 Hz), and 15.625 Hz spacing fails on more than 5% at VHF. The rule needs its definition of width fixed before these data can size anything, and the percentages apply only to disturbed equatorial nights of the kind Mokole selected. When the coherence time is shorter than the 160 ms tone, lengthening the coherent window gains nothing; when it is seconds or more (quiet mid-latitude), the ionosphere is not what limits the window.

### 2.6 Amplitude statistics

With the Nakagami-m distribution and m = 1/S4², the fraction of time the signal lies more than a given depth below its mean is [derived; the distribution is the one P.531-16 recommends]:

| S4 | > 3 dB below mean | > 6 dB | > 10 dB | > 15 dB | > 20 dB |
|---|---|---|---|---|---|
| 0.3 | 2.5% | 0.01% | – | – | – |
| 0.5 | 14% | 1.9% | 0.08% | 0.001% | – |
| 0.6 | 21% | 4.9% | 0.5% | 0.02% | 0.001% |
| 0.8 | 31% | 13% | 3.6% | 0.6% | 0.1% |
| 1.0 (Rayleigh) | 39% | 22% | 9.5% | 3.1% | 1.0% |

Crane found the measured distributions on the disturbed pass to be Rayleigh at 150 MHz but neither log-normal nor Nakagami at 400 MHz at the 5% level [measured; two one-minute samples]. The table is therefore a planning approximation. A single tone of 16–160 ms sits inside one fade or one peak whenever the coherence time exceeds the tone; a 5–13 s word spans many independent fades in strong LEO scintillation, which is favourable for coding and unfavourable for any scheme that needs the amplitude to hold still [review inference].

### 2.7 Regions, seasons and the solar cycle

- **Equatorial and anomaly-crest paths (within about 20° of the magnetic equator).** Onset after sunset, patches lasting tens of minutes to hours, equinoctial maxima at most longitudes, nearly nightly at solar maximum [standard; measured, GEO]. VHF (137 MHz) saturates in most events regardless of solar cycle; gigahertz scintillation is strongly solar-cycle dependent and far stronger at the anomaly crests than at the magnetic equator [measured; GEO; Basu et al. 1988].
- **Auroral and polar paths.** Night-time maximum, strong dependence on magnetic activity at every phase of the solar cycle, and a clear rise of phase scintillation with sunspot number (Poker Flat 1976 → 1979; Tromsø 1988 → 1989) [measured; LEO, 137–138 MHz]. The equatorward boundary of the scintillation region moved from about 65° dip latitude at Kp 0 to about 55° at Kp 7 near midnight in Alaska [measured; second-hand via Kersley et al., citing Rino and Matthews 1980]; Crane (1974) quotes boundary positions between 54° and 76° invariant latitude depending on time of day and magnetic activity, moving south as Kp rises [measured; as summarised by Crane].
- **Mid-latitudes.** Weak on average [measured; second-hand, as summarised in the review article by Mrak et al. 2023, citing Aarons 1982 and Kintner et al. 2007]. A 2021 survey cited there found nine storms (mean peak Dst −131 nT, Kp 7−) with observable mid-latitude GNSS scintillation; most resembled extreme poleward extension of equatorial bubbles, and drifts above 1 km/s can occur [measured; second-hand via the same article; L band]. No mid-latitude VHF or UHF LEO occurrence statistics with numbers were found; the Lerwick report holds them only in figures.
- **Amateur observations.** One long-running bulletin author noted that amateur satellite signals from 29 MHz upward often flicker, least over middle latitudes and most over the Arctic, Antarctic and equator [operator report; GM4IHJ 1994]. No report of auroral "flutter" on a satellite pass with measured rates was found; the planned search for it was not run.
- **Solar Cycle 25.** Maximum in October 2024 [documentation; SILSO home page, read 17 December 2026]; the 2019 panel forecast had been a peak of 115 in July 2025 [documentation; NOAA SWPC page, read December 2026]. The smoothed maximum value was not obtained.

### 2.8 Absorption

Auroral absorption at 127 MHz is 1.5 dB at 20° elevation and 2.9 dB at 5° for 0.1% of the time, 0.9 and 1.7 dB for 1%, and 0.2 and 0.4 dB for 50% [standard; P.531-16 Table 2]. Scaled by f^-2 this is at most 2.2 dB at 145.9 MHz and 0.25 dB at 435.6 MHz [derived]. Polar-cap absorption occurs above 64° geomagnetic latitude in 10–12 events a year at solar maximum [standard]. At mid-latitudes absorption is under 1 dB at 100 MHz [standard; P.618-14 Table 1]. Absorption is a minor term on both bands.

## 3. Smooth-ionosphere effects: Faraday rotation, ionospheric Doppler, delay

### 3.1 Faraday rotation: standard values

P.531-16 gives the rotation as θ = 2.36·10^-14 · B_av · N_T / f² (radians, with B_av in tesla, N_T in electrons/m² and f in GHz), with a predictable regular component and unpredictable departures during storms and travelling disturbances; it adds that fast Faraday fluctuations accompany strong scintillation at VHF near the anomaly crests, and that cross-polar discrimination is −20·log10(tan θ) [standard]. P.618-14 Table 1 lists 30 rotations at 0.1 GHz, 4.8 at 0.25 GHz and 1.2 at 0.5 GHz for a slant content of 10^18 electrons/m², a high daytime low-latitude value at high solar activity [standard]. Scaled by f^-2 that is 14 rotations at 145.9 MHz, 1.6 at 435.6 MHz, 0.19 at 1,269 MHz, 0.05 at 2,400 MHz and 345 at 29.5 MHz [derived; f^-2 is valid well above the plasma frequency, so the 29.5 MHz figure is formal].

### 3.2 Faraday rotation through a LEO pass

The script places all of the vertical content (vTEC) in a shell at 350 km below the satellite, uses a centred dipole field and an overhead pass in the magnetic meridian, and counts a null each time the rotation changes by half a turn while the satellite is above 5° [derived; an upper bound, because part of the electron content lies above lower satellites and off-meridian passes change the field-aligned geometry less]. For a 1,340 km satellite and a station at 50° magnetic latitude:

| vTEC | 145.9 MHz: turns overhead / maximum in pass | 145.9 MHz: nulls per pass | 145.9 MHz: shortest null spacing | 435.6 MHz: turns overhead / maximum | 435.6 MHz: nulls per pass | 29.5 MHz: nulls per pass (shortest spacing) |
|---|---|---|---|---|---|---|
| 5 TECU | 0.36 / 0.82 | 1.4 | 506 s | 0.04 / 0.09 | 0.2 | 35 (21 s) |
| 20 TECU | 1.44 / 3.28 | 5.8 | 127 s | 0.16 / 0.37 | 0.6 | 141 (5 s) |
| 50 TECU | 3.59 / 8.20 | 14.4 | 51 s | 0.40 / 0.92 | 1.6 (451 s) | 353 (2 s) |
| 100 TECU | 7.19 / 16.4 | 28.8 | 25 s | 0.81 / 1.84 | 3.2 (226 s) | 705 (1 s) |

For an 800 km satellite the turn counts are the same and the spacings shorter (361, 90, 36 and 18 s at 145.9 MHz). At 65° magnetic latitude the 145.9 MHz null counts are 1.0, 4.2, 10.5 and 20.9; at 15° they are 2.1, 8.3, 20.8 and 41.5, and 0.2–4.7 at 435.6 MHz, because the field component along the path changes sign during the pass [derived]. The four content values are illustrative: P.531-16 gives the range of total content as 10^16–10^18 electrons/m² (1–100 TECU) [standard]; which value applies on a given day was not sourced here.

### 3.3 Faraday rotation: observations

- A bulletin series by GM4IHJ reports, at VHF, about four rotations near the horizon and one overhead, about six turns over a pass, and a long deep fade about every two minutes on a 12-minute pass for a fixed linear antenna [operator report; 1990s; one author].
- The same author counted 20–30 fades in a 17-minute pass on 29 MHz downlinks (RS-10, RS-12), about five times fewer at 145 MHz, and one or at most two long fades per pass at 435 MHz, with none noticeable at 1,269 MHz and above (1994); and, later, 15 fades on a 29 MHz pass against 3 at 145 MHz (2000) [operator report].
- He also logged the angle of strongest polarisation at 150 MHz every half minute through one pass; it wandered between 20° and 90° from vertical with no simple trend, which he attributed to Faraday rotation, path geometry and the tilt of the satellite antenna together [measured; one pass, 1998].
- Crane (1974) shows Faraday nulls on the linearly polarised VHF signal within his records [measured; one site].

The 145 MHz and 435 MHz counts agree with the derived table for 5–20 TECU. The 29 MHz counts do not: the f^-2 law predicts about 25 times more nulls at 29.5 MHz than at 145.9 MHz, not five times, so 15–30 nulls at 29 MHz would go with roughly one at 145 MHz [derived]. Either the content was low on the passes he counted, or fades faster than a few seconds at 29 MHz were not counted individually, or the 145 MHz counts include satellite rotation. The sources do not allow a choice [review inference].

### 3.4 What Faraday rotation costs

- **Linear antenna at both ends**: periodic nulls as tabulated, with depth limited by the cross-polar response of the antennas and by multipath; the mean loss over a full rotation is 3 dB [derived; review inference on depth].
- **Circular antenna at either end**: no amplitude effect; the rotation appears as a phase change, equivalent to a frequency shift of 0.001–0.02 Hz for the null spacings above [derived]. A fixed 3 dB loss applies between circular and linear.
- **Omnidirectional "circular" antennas at low elevation** are close to linear near the horizon (section 6), where the rotation is largest and changes fastest, so Faraday nulls return on low passes even with such antennas [review inference].
- **Fast polarisation fluctuations** during strong low-latitude scintillation are noted by P.531-16 at VHF without numbers [standard].

### 3.5 Ionospheric Doppler

A changing slant electron content advances the carrier phase by 1.345·10^-7 · N/f cycles, so the frequency is shifted by 1.345·10^-7/f times the rate of change of slant content [derived from the phase-advance and group-delay expressions in P.531-16]. For a smooth shell and an overhead pass the largest value during a pass is:

| vTEC | 145.9 MHz, 500 / 800 / 1,340 km satellite | 435.6 MHz, 500 / 800 / 1,340 km | 29.5 MHz, 1,340 km |
|---|---|---|---|
| 5 TECU | 0.48 / 0.34 / 0.24 Hz | 0.16 / 0.11 / 0.08 Hz | 1.2 Hz |
| 20 TECU | 1.9 / 1.3 / 0.96 Hz | 0.64 / 0.45 / 0.32 Hz | 4.7 Hz |
| 50 TECU | 4.8 / 3.4 / 2.4 Hz | 1.6 / 1.1 / 0.80 Hz | 11.9 Hz |
| 100 TECU | 9.6 / 6.7 / 4.8 Hz | 3.2 / 2.2 / 1.6 Hz | 23.7 Hz |

All [derived]. The term changes sign near closest approach and varies over minutes. Structure adds to it: a gradient of 1 TECU crossed in 10 s gives 0.9 Hz at 145.9 MHz and 0.3 Hz at 435.6 MHz; 10 TECU in 60 s gives 1.5 and 0.5 Hz; a 10 TECU bubble wall crossed in 10 s would give 9 and 3 Hz [derived; illustrative gradients, with equatorial depletions of 1–20 TECU lasting 2–30 minutes reported on geostationary paths, where the crossing is far slower, by DasGupta et al. 1982 and Yeh & Liu 1979]. Travelling disturbances of 0.1 TECU are typical and up to about 10 TECU occur in storms [measured; second-hand via Mrak et al. 2023; L-band receivers]. Because this term scales as 1/f, it is three times larger on a 145.9 MHz uplink than on a 435.6 MHz downlink, the reverse of geometric Doppler.

The group delay is of the order of 10 microseconds at 146 MHz for 10^18 electrons/m² and is irrelevant to tones of 16 ms and longer [derived from P.531-16].

## 4. Satellite attitude, antennas and rotation fading

### 4.1 What is documented for the satellites of interest

| Satellite | Attitude | Antennas and polarisation | Rotation evidence | Notes |
|---|---|---|---|---|
| AO-7 (1,444 × 1,459 km, 101.7°) | Passive: bar magnet locks the Z axis to the field, so Z turns twice per orbit; hysteresis rods damp; antenna blades painted black on one side and white on the other act as a "photon propeller" spinning the body about Z [documentation; King et al. 2024] | VHF/UHF canted turnstile (four tape-measure monopoles on a 70° cone, fed in quadrature, used at 145.9 MHz and at its third harmonic near 435 MHz): circular, no pattern nulls, but the sense of circular polarisation swaps between the upper and lower hemispheres of the pattern; 29.5 MHz dipole (linear) [documentation] | About 3 min per rotation at separation; equilibrium after six months; average 16 min; 14.6 min in 1974 and about 20.1 min in 2023; faster in full sun (annual cycle, minimum period in November, maximum in July) [documentation, from telemetry]. An operator recalls 2 min at launch slowing to more than 10 min [operator report] | Runs from solar panels only since a 2002 battery fault; off in eclipse; low supply can frequency-modulate the transmitter; alternates Mode A and B daily in full sun [documentation; AMSAT page, read December 2026] |
| FO-29 (JAS-2) | Sun sensor, geomagnetic sensor, magnetorquer [documentation; AMSAT page] | Not stated in the pages opened | Spin period 10.7 s (CW telemetry) and 16.3 s (digital telemetry) from two decoders in June 1999; the difference was attributed to sensor sensitivity [measured; one newsletter, 27 years old] | Current spin state not found |
| RS-44 (DOSAAF-85) | Never separated from its Briz-KM upper stage; gravity-gradient boom cannot deploy; the stage rotates [documentation; AMSAT page updated 27 April 2025] | Not stated | AMSAT tells operators to "expect to experience strong signals with short, deep fading"; no period published in the sources found | Perigee 1,175 km, apogee 1,511 km, 82.5°, 5 W, beacon 435.605 MHz [documentation; second-hand, from a search-engine summary of 2020 news items; the AMSAT page confirms inclination and beacon] |
| AO-73 (FUNcube-1, 1U CubeSat) | Passive: magnet and two hysteresis rods [documentation; AMSAT-UK 2017] | Linear monopoles (typical of the class; not confirmed in the pages opened) | Spin rate fell then rose in the first 100 days (2014); varies for reasons not explained (2017); tumble period of 2–5 s for some months (November 2022); about 30 rpm (December 2023) [documentation from telemetry; AMSAT-UK] | Fast tumble reported as hindering telemetry reception |
| Fox-1 FM CubeSats (AO-91/92/95) | Tumbling | Linear | The rotating pattern has nulls that sweep the station and can prevent the transponder from opening [operator report; one mailing-list post, May 2019] | – |
| LUME-1 (2U, 510 km) | Tumbling at about 1 rpm | Turnstile, gain −1.5 to +1.6 dBi with pointing [measured, pre-flight; Quintana-Diaz et al. 2021] | – | Not a transponder satellite; quoted for CubeSat antenna figures |

### 4.2 Amplitude effects of rotation

A rotating satellite presents a changing pattern cut and a changing polarisation. For linear antennas at both ends, a rotation about the line of sight gives two nulls per turn; pattern nulls add more [derived]. With measured periods this means nulls roughly every 10 minutes for AO-7, every 5–8 s for FO-29 at its 1999 rate, and every 1–2.5 s for AO-73 at 2–5 s per turn [derived from the documented periods]. A circular ground antenna removes the polarisation component of this fading but not the pattern component [operator report; AMSAT-BB 2019]. Depths were not found as measurements; operators describe RS-44's as deep and short [documentation]. For AO-7 the sense reversal between hemispheres means a fixed-sense circular ground antenna can meet the opposite sense when the other end of the spacecraft faces the station, which follows the magnetic field direction along the orbit rather than the 20-minute spin [review inference from the documented design].

For a word of 5–13 s these periods fall into three classes [review inference]: AO-7's rotation is static within a word; FO-29-class rotation puts one or two nulls inside each word; AO-73-class tumble puts several nulls in each word, each null long compared with a 16–160 ms tone.

### 4.3 Phase and frequency effects of rotation

- An antenna phase centre at radius r from the spin axis, with the axis across the line of sight, is Doppler-modulated by up to 2π·r·f_rot/λ: 0.06–0.09 Hz at 145.9 MHz and 0.17–0.26 Hz at 435.6 MHz for FO-29's 1999 rate with r = 0.3 m; 0.09–0.23 Hz and 0.27–0.69 Hz for a 1U CubeSat at 2–5 s per turn with r = 0.15 m; about 0.001–0.002 Hz for AO-7 [derived; radii assumed].
- A linear antenna turning about the line of sight is received on a circular antenna with a frequency shift equal to the rotation rate, and on a linear antenna with amplitude modulation at twice the rate (sidebands at plus and minus the rate): 0.06–0.09 Hz for FO-29 (1999), 0.2–0.5 Hz for AO-73, 0.0008 Hz for AO-7 [derived].
- For RS-44 no rotation period or lever arm is known. With an assumed 2 m offset from the stage's axis, a 60 s period would give 0.1 Hz at 145.9 MHz and 0.3 Hz at 435.6 MHz, and a 10 s period 0.6 and 1.8 Hz [derived from assumptions; not a measurement].

Against a 6.25 Hz tone spacing all the documented cases are small (under 0.7 Hz). They matter for coherent windows of many seconds, where a 0.2–0.5 Hz line from an AO-73-class tumble limits the useful window to about 2–5 s regardless of the ionosphere [review inference].

## 5. Ground multipath, blockage and the troposphere at a fixed omni antenna

### 5.1 Ground-reflection lobing

For an antenna at height h over flat reflecting ground the direct and reflected rays cancel when 2h·sin(elevation) is a whole number of wavelengths (reflection coefficient −1), giving 2h/λ lobes between horizon and zenith [derived].

| Antenna height | 145.9 MHz: lobes; first null above the horizon | 435.6 MHz: lobes; first null | 29.5 MHz: lobes; first null | Fade period at 10° elevation, 145.9 MHz (800 / 1,340 km overhead pass) | Fade period at 10°, 435.6 MHz |
|---|---|---|---|---|---|
| 2 m | 1.9; 30.9° | 5.8; 9.9° | 0.4; none | 342 / 421 s | 115 / 141 s |
| 5 m | 4.9; 11.9° | 14.5; 3.9° | 1.0; none | 137 / 169 s | 46 / 56 s |
| 10 m | 9.7; 5.9° | 29.1; 2.0° | 2.0; 30.5° | 68 / 84 s | 23 / 28 s |
| 20 m | 19.5; 2.9° | 58.1; 1.0° | 3.9; 14.7° | 34 / 42 s | 11.5 / 14 s |

All [derived]. Side passes change elevation more slowly, so their periods are longer; at 30° elevation on an overhead pass they are about half the tabulated values. GM4IHJ describes a 15–20 s fade as a VHF satellite clears the horizon, then recovery to a stronger signal, and about ten fades and ten peaks from horizon to overhead for a 10 m mast, with the first fade the troublesome one on low passes and much worse over sea water [operator report; 1998]. His count matches 2h/λ = 9.7 [derived].

How deep the nulls are depends on what the table ignores [review inference]: the reflection coefficient falls for vertical polarisation towards the pseudo-Brewster angle (about 15° elevation for a relative permittivity of 13, 26° for dry ground at 4, 6° for 80 [derived, lossless approximation]); above that angle a circular wave is reflected mainly in the opposite sense, which a good circular antenna rejects; rough or cluttered ground scatters instead of reflecting; and the antenna's own pattern towards the ground weights the reflected ray. Lobing is therefore strongest at low elevation, over smooth ground or water, with antennas that are linear and horizontally polarised near the horizon, which is the condition of turnstile and eggbeater types (section 6). No measured null depths at 146 or 436 MHz for fixed omni satellite antennas were found.

Lobing is a slow amplitude effect. Its phase contribution is bounded by the path difference 2h·sin(elevation): the reflected ray's Doppler differs from the direct ray's by one cycle per lobe, that is 0.002–0.09 Hz for the periods above [derived].

### 5.2 Scatterers off the path

A fixed scatterer at horizontal distance D produces fringes at a rate of at most D·ω/λ, where ω is the angular rate of the satellite direction [derived]:

| Scatterer distance | 145.9 MHz, low elevation (0.1°/s) / overhead 800 km satellite (0.53°/s) | 435.6 MHz, low elevation / overhead |
|---|---|---|
| 10 m | 0.009 / 0.045 Hz | 0.025 / 0.14 Hz |
| 30 m | 0.026 / 0.14 Hz | 0.076 / 0.41 Hz |
| 100 m | 0.085 / 0.45 Hz | 0.25 / 1.4 Hz |
| 300 m | 0.26 / 1.4 Hz | 0.76 / 4.1 Hz |
| 1,000 m | 0.85 / 4.5 Hz | 2.5 / 13.5 Hz |

All [derived]. Strong scatterers within tens of metres (roof, mast, nearby buildings) give fading slower than 0.5 Hz; only large, distant reflectors (hillsides, tall buildings at hundreds of metres) reach rates of several hertz, and their amplitudes relative to the direct ray are normally small for an unobstructed antenna [review inference]. A fixed station has no vehicle motion, so the classical land-mobile Doppler spread is absent.

### 5.3 What the ITU-R models cover

- **P.681-11** (August 2019, in force): its shadowing and multipath models are based on measurements from 870 MHz to 20 GHz; the roadside-shadowing method is for 0.8–20 GHz; mountain multipath at 0.87 GHz and 30° elevation gives fades in the 2–7 dB range (2–4 dB at 45°); the statistical channel is a two-state semi-Markov model with Loo-distributed fading [standard; opened]. Nothing in it is validated at 146 or 436 MHz, and its mobile time scales do not apply to a fixed antenna.
- **P.833-10** (September 2021, in force): woodland specific attenuation of 0.04 dB/m with a ceiling of 9.4 dB at 105.9 MHz, and 0.12 dB/m with a ceiling of 18.0 dB at 466 MHz, on terrestrial paths through mixed forest; below about 1 GHz vertical polarisation tends to be attenuated more than horizontal [standard; opened]. The ceiling formula gives 11 dB at 145.9 MHz and 18 dB at 435.6 MHz; the slant-path fit for pine gives 3.5–5.5 dB at 145.9 MHz and 5–8 dB at 435.6 MHz for 10–50 m of canopy at 10–30° elevation [derived from the standard; the frequency range of the slant fit is not stated].
- **P.618-14**: clear-air fading is unlikely to be serious above 10° elevation below about 10 GHz; multipath fading can be severe below about 4° on inland paths and 5° over water or at the coast; its tropospheric scintillation method is valid for 4–55 GHz [standard]. Crane (1974) discarded data below 2° for tropospheric scintillation and surface multipath at 150 and 400 MHz [measured; one site].
- **P.834-9** (December 2017, in force): ray bending is nearly independent of frequency, about 0.45–0.65° at 1° elevation, 0.21–0.27° at 4° and 0.10–0.14° at 10°; beam-spreading loss is insignificant above 5° [standard]. Tropospheric attenuation is negligible below about 1 GHz except at very low elevation [standard; P.681-11].

Blockage by buildings and terrain is site-specific; no general statistics for fixed amateur stations were found.

## 6. Omnidirectional ground antennas and the path-loss swing

| Source | Antenna | Finding |
|---|---|---|
| ON6WG/F5VIF, "Eggbeater antenna VHF/UHF, part 1" (undated) [modelled with 4nec2; operator tests] | Two full-wave loops in quadrature over a reflector one-eighth wavelength below; compared with a turnstile over a reflector | Free pattern peak 3.76 dBi; with 8 radials at 5 m over average ground the 70 cm pattern peaks near 8 dBi at about 25° with large losses above 30° unless the reflector is made solid; polarisation is linear and horizontal at the horizon and becomes more circular with elevation; a turnstile favours 55–90°, the eggbeater 30–55°; overhead the turnstile is about 2 dB better, at 40° the eggbeater about 2 dB better. On three 435–437 MHz LEO downlinks the S-meter rose from S0–S2 at 0–10° to S7–S9 and above at 60–90° [operator report; three satellites; uncalibrated meter] |
| Baker, AMSAT Journal, November/December 2010 [operator report] | Commercial eggbeaters with radials | Usable on most overhead or near-overhead passes with a preamplifier and 25 W or less; the author does not attempt passes peaking below 45–50°. Quadrifilar helix: circular, beamwidth often above 90°. Lindenblad: four dipoles canted 30° on a one-third-wavelength circle |
| Cebik, "Notes on fixed satellite antennas" (2006) [modelled; 300 MHz; average ground] | Dipole turnstile, turnstile over reflector, turnstiled loops, turnstiled Moxon rectangles, Lindenblad variants, at several heights | No fixed antenna gives uniform sky coverage at every height. Plain turnstiles and loop turnstiles show deep elevation nulls at all practical heights; a turnstile over a reflector (about 8–8.5 dBi) is good near zenith and poor near the horizon; turnstiled Moxons are best above about 30°; a modified Lindenblad is best from about 10° to 50° at 1–2 wavelengths height, with low-angle lobes and nulls becoming serious at 5 wavelengths and above. Numeric tables are images and were not extracted |
| GM4IHJ, satellite antenna notes [operator report] | Linear, crossed and circular antennas | A fixed linear antenna fades as the polarisation turns; opposite-sense circular gives a large loss; small satellites often have imperfect circular polarisation |

One point of disagreement: the AMSAT Journal article says the loss between right-hand and left-hand circular polarisation is only about 3 dB, whereas GM4IHJ describes opposite-sense reception as a large loss and antenna theory gives 3 dB for circular against linear and, ideally, complete rejection for opposite senses [operator reports in conflict; review inference that the 3 dB figure belongs to the circular-to-linear case].

Combined with section 1.1 [review inference]: a zenith-favouring omni (turnstile or eggbeater over a reflector) loses gain towards the horizon exactly where free-space loss is 8–11 dB higher, where its polarisation has become linear, and where ground lobing is deepest. The horizon-to-zenith swing in received level is then well above the 10–12 dB of path loss alone; the uncalibrated S-meter series above spans seven or more S-units between the horizon and overhead. A low-angle omni (Lindenblad, vertical) trades zenith gain for a flatter level through the pass at the cost of deeper lobing and more terrestrial noise and interference pickup. Since about two thirds of the time above 10° on an overhead pass is spent below 45° [derived], and all of a pass that peaks below 45°, the low-elevation behaviour dominates the availability of a fixed omni station. No measured gain-against-elevation data for quadrifilar helix or eggbeater antennas at 146 or 436 MHz were obtained.

## 7. Noise and interference

### 7.1 External noise on the ground

The ITU-R P.372 model expresses median man-made noise as Fam = c − d·log10(f) dB above thermal (f in MHz). With the constants quoted by NTIA TR-02-390 (c = 76.8, 72.5 and 67.2 for business, residential and rural, d = 27.7, below 200 MHz; Hagn's c = 49.2, 45.2 and 39.3, d = 15.8, above 200 MHz) [standard, second-hand via NTIA; the P.372 PDFs exceeded the fetch limit]:

| Environment | 145.9 MHz | 435.6 MHz | 29.5 MHz |
|---|---|---|---|
| Business | 16.9 dB (14,000 K) | 7.5 dB (1,600 K) | 36.1 dB |
| Residential | 12.6 dB (5,200 K) | 3.5 dB (650 K) | 31.8 dB |
| Rural | 7.3 dB (1,500 K) | −2.4 dB (170 K) | 26.5 dB |
| Galactic | 2.2 dB (480 K) | −8.7 dB (39 K) | 18.2 dB |

All [modelled; derived from the quoted constants; the galactic constants were chosen to reproduce NTIA's Table 1]. The underlying man-made measurements date from the 1960s and 1970s [documentation; NTIA].

Measurements disagree with the model in both directions:

| Campaign | Frequency | Sites | Result |
|---|---|---|---|
| NTIA TR-02-390 (Achatz & Dalke; measurements in 1999, 24-hour records) | 137.5 MHz | Two residential (Lakewood and Boulder, Colorado), two business (downtown Boulder and Denver) | Median Fam 3.6 dB residential (model 13.2) and 17.5 dB business (model 17.6); earlier measurements by the same laboratory gave 18.0, 6.0 and 6.3 dB for business, residential and rural [measured] |
| same | 402.5 MHz | same | Median within one standard deviation of receiver noise, so below Hagn's model (8.1 and 4.1 dB); business noise at low percentiles still high enough to affect some systems, following working hours [measured] |
| NTIA TR-11-478 (Wepman & Sanders; summer 2009, 24-hour records) | 112.5 and 221.5 MHz | One residential and one business site each in Boulder and Denver | Residential 17.8 dB at 112.5 MHz (model 15.7) and 8.9 dB at 221.5 MHz (model 7.5); business 28.1 dB (model 20.0) and 15.5 dB (model 11.8). The authors caution that the "residential" sites had nearby businesses, roads or broadcast transmitters, and the business sites were near overhead power lines; 60 Hz-related impulsive noise was evident [measured] |
| same | 401 MHz | same | Not computable: hourly medians not more than 0.5 dB above a 6.0 dB receiver noise figure [measured] |

Interpolating the 2009 values in log-frequency gives about 14 dB (residential with nearby activity) and 23 dB (downtown business) at 145.9 MHz [derived]. A defensible range for the 2 m external noise figure is therefore about 4 dB (quiet residential, 1999) through 13–14 dB (model residential; mixed residential 2009) to 17–23 dB (business) [review inference; two campaigns, eight site-days per frequency, one metropolitan area, 17 and 27 years old]. In a 2.5 kHz bandwidth these correspond to −136, −126 and −117 dBm; in a 6.25 Hz bin to −162, −152 and −143 dBm [derived]. The spread of nearly 20 dB between sites is larger than any propagation term in this review except strong scintillation. Both campaigns found the noise non-Gaussian: impulsive components were present in all 137.5 MHz and 402.5 MHz records [measured]. A weak-signal demodulator that assumes Gaussian noise will be optimistic at 2 m in built-up areas [review inference]. No quantitative noise-floor measurements from amateur stations in 145.8–146 MHz were found. At 70 cm the external floor on the ground is at or below a good receiver's own noise except in business districts [measured, as above].

### 7.2 Interference at the satellite (uplink side)

The transponder receiver looks down on a whole footprint, so its noise floor is the sum of everything radiated upward in its passband.

- **435–438 MHz, measured in orbit.** LUME-1 (510 km, 2U, tumbling) recorded 300 five-second spectra in 2020–2021 near 435 MHz and 170 more near 437.28 MHz in 2022–2023, with uncalibrated (relative) power [measured; one satellite]. Over unpopulated ocean the floor had a median of −41 dB on its relative scale with a 10th–90th percentile spread of 5 dB; over northern Europe the strongest 20% of samples were 6–7 dB higher than in the south; about 20% of samples over parts of North America exceeded the floor median by 5 dB; a band-limited signal near Greenland stood about 7 dB above the rest. The 437 MHz band was about 7 dB higher at the median than the 435 MHz band. The interference is pulsed: a band-limited component about 300 kHz wide with high variability where space-surveillance radars are located, and a wider pulsed component over central Europe; most records were stationary only over windows shorter than 7 ms [measured]. The authors name ground radars in the 420–450 MHz radiolocation allocation (sites in the United States, Greenland, the United Kingdom and Turkey) as the likely source and do not mention 433.92 MHz devices. They state that their own uplink is severely affected [measured; documentation].
- **Earlier in-orbit reports**: UWE-3 operators reported uplink failure rates of 90–95% on average in 2014 and wide-band interference between 437.0 and 437.6 MHz over central Europe; a related paper reports up to −70 dBm over Europe; HumSat-D saw pulsed interference in the northern hemisphere [measured; all second-hand here, from search-engine summaries and from the LUME-1 papers' reference lists].
- **PAVE PAWS-type radars**: United States amateurs are secondary on 70 cm and limited to 50 W within about 100 miles of the Cape Cod and Beale radars [documentation; ARRL, 5 September 2025]. No radar parameters were given there.
- **Amateur and unlicensed terrestrial use in the satellite segments**: repeater outputs in 145.8–146.0 MHz in Italy and land stations in Thailand were reported as blocking transponders (AMSAT-UK, 30 October 2013); a digital-voice hotspot on an FM satellite uplink at 435.35 MHz in the United States was reported in 2018 [operator reports; no levels]. For a linear transponder such signals are retransmitted in the downlink passband and capture a share of the transponder's power.
- **145.8–146 MHz in orbit**: no quantitative uplink-band noise measurement from orbit was found.
- **433.92 MHz short-range devices**: no evidence either way was found; the planned search was not run.

For a low-power narrowband uplink the consequence is that the limiting noise over Europe and North America at 435–438 MHz is bursty and radar-like rather than thermal, with a floor that varies by several decibels along the track [review inference]. For the V/U satellites of interest (145.9 MHz up, 435.6 MHz down) this 70 cm in-orbit interference affects other satellites' uplinks, not theirs; their uplink exposure is the unmeasured 145.8–146 MHz terrestrial contribution.

## 8. 29 MHz (AO-7 Mode A downlink) and the higher bands

**29.5 MHz** [derived unless marked]. Every ionospheric term is larger: S4 scales to saturation from any measurable VHF value (formal factor 11 from 145.9 MHz); Faraday nulls number in the tens to hundreds per pass with spacings of 1–20 s, consistent in order with operator counts of 15–30 [operator report]; smooth-ionosphere Doppler reaches 1–24 Hz; the Fresnel corner frequency for AO-7 is only 0.5–1.1 Hz, but strong-scatter broadening would exceed it. Auroral absorption scaled formally from 127 MHz reaches tens of decibels at the 0.1% level, and vertical absorption at 30 MHz is 0.2–0.5 dB normally and up to 5 dB in a flare [standard; P.531-16]. Man-made noise is 26–36 dB above thermal in the model and galactic noise 18 dB [modelled]. AO-7's 29.5 MHz antenna is a linear dipole [documentation], so Faraday fading is unavoidable with a linear ground antenna. The f^-2 and f^-1.5 laws are not reliable this close to the plasma frequency; no LEO scintillation measurements at 29 MHz were found.

**1.2, 2.4 and 10 GHz.** From 435.6 MHz, weak-scatter S4 falls by factors of 0.20, 0.08 and 0.009 and phase scintillation by 0.34, 0.18 and 0.04; Faraday rotation for 10^18 electrons/m² is 67°, 19° and 1°; the Fresnel corner frequency rises by 1.7, 2.4 and 4.9 [derived]. Measured Wideband L-band (1,239 MHz) decorrelation times were below 0.256 s on 0.05–0.10% of equatorial samples, with 95th-percentile one-sigma widths of 0.1–0.26 Hz [measured; LEO; Mokole 1991]. Strong gigahertz scintillation is confined to the anomaly crests at high solar activity: fades above 20 dB at 1.5 GHz about 30% of the pre-midnight time at Ascension Island in March 1980 and none in 1985–1986 [measured; GEO]; more than 20 dB peak-to-peak at 1 GHz, about 10 dB at 3 GHz and 4 dB at 10 GHz in the worst equatorial conditions [standard]. Geometric Doppler and its rate grow in proportion to frequency while the ionospheric terms shrink, so above 1 GHz the channel is dominated by orbit prediction, oscillators, antenna pointing and, at 10 GHz, rain and tropospheric scintillation, which are outside this review.

## 9. Summary table by regime

The cells give the ionospheric contribution only. Columns are fade depth, coherence time and one-sigma Doppler spread for moderate, severe and worst conditions; the last column states what stands behind the row. "Scaled" means the weak-scatter laws of section 2.4 were applied to a measurement at a neighbouring frequency.

### 9.1 145.8–146 MHz

| Regime | Fade depth: moderate / severe / worst | Coherence time: moderate / severe / worst | Doppler spread (one sigma): moderate / severe / worst | Evidence behind the row |
|---|---|---|---|---|
| Quiet mid-latitude | under 1 dB / 3 dB (1% of time) / 12 dB (0.1% of time) | seconds or more; not limited by the ionosphere / same / not known | under 0.1 Hz / same / not known | Fade depths: P.618-14 Table 2 interpolated [standard, derived; data origin not stated]. Time scales: no measurement found [review inference]. Occurrence: Crane 1974, mid-latitude band, 0–2 scintillating passes per three-hour bin in 2,471 passes [measured; LEO, 400 MHz, one site] |
| Disturbed mid-latitude (storm; low passes toward the pole) | 6–12 dB peak-to-peak (S4 0.3–0.5) / 21 dB peak-to-peak (S4 0.8) / Rayleigh, 40 dB peak-to-peak | 0.5–1 s / about 0.1–0.3 s / at most 60–90 ms | 0.2–0.5 Hz / 1–2 Hz / at least 2.6–3.5 Hz | Worst: Crane 1974, one pass, Kp 8, 150 MHz [measured; LEO; widths are lower bounds]. Moderate: Crane's weak-scatter correlation time of about 0.8 s at 150 MHz [measured; few passes]. Severe: interpolation between them [review inference] |
| Auroral (station under or near the oval) | S4 0.15–0.25, 2–5 dB peak-to-peak / S4 0.4–0.5 as a night-time mean, 9–12 dB peak-to-peak, S4 > 0.3 for 55–68% of the night / Rayleigh, 40 dB peak-to-peak | about 1 s / not measured / at most 60–90 ms | 0.2 Hz / not measured / at least 2.6–3.5 Hz | Moderate and severe S4: Wideband 138 MHz at Poker Flat, 1,043 passes, 1976–1979 [measured; LEO]. Worst: Crane 1974 [measured; one pass]. Moderate time scales carried over from Crane's weak-scatter correlation times [review inference]. No LEO auroral coherence-time distribution found |
| Equatorial post-sunset | Rayleigh-like in most events at VHF: above 20 dB peak-to-peak / same / same | τ0 under 0.256 s on 26% of samples / on 59% of samples / 24 ms | 2.7 Hz (95th percentile, solar minimum set) / 4.9 Hz (95th, solar maximum set) / 7.5 Hz (99th) to 9.4 Hz (largest) | Wideband 137.7 MHz, Ancon 1977 and Kwajalein 1979, 11 selected passes at Kwajalein [measured; LEO]. Saturation: DasGupta et al. 1982, 137 MHz [measured; GEO]. Supporting: ALTAIR 158 MHz, 5 passes [measured; two-way] |

### 9.2 435–438 MHz

| Regime | Fade depth: moderate / severe / worst | Coherence time: moderate / severe / worst | Doppler spread (one sigma): moderate / severe / worst | Evidence behind the row |
|---|---|---|---|---|
| Quiet mid-latitude | under 0.2 dB / 0.3 dB (1%) / 1.3 dB (0.1%) | not limited by the ionosphere | under 0.1 Hz | As for 146 MHz |
| Disturbed mid-latitude | 1–2 dB peak-to-peak (S4 0.06–0.1, scaled) / not measured / Rayleigh, 45 dB peak-to-peak | about 0.5 s / not measured / at most 100–110 ms | 0.3–0.5 Hz / not measured / at least 2.0–2.2 Hz | Worst: Crane 1974, one pass, 400 MHz [measured; LEO; lower bounds]. Moderate: scaled from VHF by f^-1.5 [derived] and Crane's weak-scatter correlation time of about 0.5 s at 400 MHz [measured] |
| Auroral | S4 0.03–0.05 (scaled) / S4 0.08–0.1 (scaled), with S4 > 0.2 on fewer than 10% of occasions at 400 MHz / Rayleigh, 45 dB peak-to-peak | about 1 s or more / not measured / at most 100–110 ms | under 0.2 Hz / not measured / at least 2.0–2.2 Hz | Scaled from Poker Flat 138 MHz [derived]; occurrence from Crane 1974, 64–66° band [measured; LEO, 400 MHz, 1971–1973]; worst from Crane's one pass |
| Equatorial post-sunset | patchy, moderate S4 / frequent strong fading, operators estimate about 20 dB / Rayleigh-like at the anomaly crests at solar maximum | τ0 under 0.256 s on 3% of samples; over 4.5 s on 34% / under 0.256 s on 17% / 24 ms | 0.7 Hz (95th, solar minimum set) / 1.6 Hz (95th, solar maximum set) / 2.1 Hz (99th) to 9.4 Hz (largest) | Wideband 413 MHz, Ancon 1977 and Kwajalein 1979 [measured; LEO]. ALTAIR 422 MHz: coherence 0.8 s at two-way S4 of 1, 0.44 s at 1.5 [measured; two-way, 5 passes]. Amplitude at the crests inferred from 257 MHz S4 of 0.88 with 1.5 GHz saturated [measured; GEO] and one amateur report from Taiwan [operator report] |

In the "moderate" columns of the two mid- and high-latitude rows the scattering is weak: the quoted time and spread describe the small fluctuating part of the signal, while most of the power stays coherent, so a long coherent window loses little [review inference]. The cells marked "not measured" and the review-inference entries should not be used as design numbers. The best-supported cells are the equatorial coherence-time and Doppler-spread rows (direct LEO measurements at 137.7 and 413 MHz) and the two "worst" amplitude entries from Crane's pass.

### 9.3 Non-ionospheric contributors on the same scale

| Effect | Amplitude | Time scale | Frequency effect | Basis |
|---|---|---|---|---|
| Faraday rotation, linear antennas | nulls to the cross-polar floor | 25–500 s between nulls at 146 MHz; 230 s or more at 436 MHz | 0.02 Hz or less | [derived]; [operator report] |
| Smooth-ionosphere Doppler | none | minutes | 0.2–5 Hz offset at 146 MHz; 0.1–1.6 Hz at 436 MHz | [derived] |
| Satellite rotation | pattern and polarisation nulls, depth not measured | 10 min (AO-7); 5–8 s (FO-29, 1999); 1–2.5 s (AO-73) | lines at 0.001–0.5 Hz | [documentation]; [derived] |
| Ground lobing | deep at low elevation over smooth ground; not measured | 10–400 s at 10° elevation | under 0.1 Hz | [derived]; [operator report] |
| Off-path scatter | small for a clear site | 0.1–100 s | up to a few Hz for reflectors beyond 300 m | [derived] |
| Free-space loss and antenna pattern | 10–12 dB swing plus pattern | minutes | none | [derived]; [operator report] |
| Man-made noise at 2 m | floor varies 4–23 dB above thermal between sites; impulsive | – | – | [measured; two campaigns] |

## Implications for the four compensation routes

These follow from the findings above and are deliberately modest. None of the four routes can remove fading or Doppler spread; they only place the signal in frequency. Two channel terms bear on frequency placement itself: the smooth-ionosphere Doppler offset (section 3.5) and, in disturbed auroral or equatorial conditions, the spread of several hertz at 2 m (section 2.5). Everything else in this review acts on amplitude, with spectral content below about 1 Hz.

**Open-loop prediction from location and orbit predictions made hours or days ahead.** An orbital prediction contains no ionospheric term. The unmodelled offset is about 0.2–5 Hz on a 145.9 MHz uplink and 0.1–1.6 Hz on a 435.6 MHz downlink at the fastest point of a pass for 5–100 TECU, and through an inverting transponder the two partly cancel to a net of about 0.2–3.2 Hz for a station hearing its own signal [derived]. At 6.25 Hz tone spacing the upper end of that range is a sizeable fraction of a tone bin; at 15.625 Hz and wider it is minor [review inference]. The term varies smoothly over minutes and reverses near closest approach, so a slow tracking loop or a public electron-content map could absorb most of it; whether such maps are accurate enough was not examined. Open-loop operation also has no warning of fades: rotation nulls every 1–8 s on fast-spinning satellites and ground-lobing nulls lasting tens of seconds at low elevation will remove whole words regardless of frequency accuracy [derived; review inference].

**Measured Doppler of the satellite's beacon.** The beacons are on the downlink band (RS-44 at 435.605 MHz; FO-29 at 435.795 MHz; AO-7 at 29.502, 145.9775 and 435.100 MHz) [documentation]. Three consequences follow. First, a beacon measurement includes the downlink ionospheric term, which scales as 1/f; converting the measured shift to an uplink correction by the frequency ratio mis-scales that part, leaving an error of about 0.2–4 Hz on a 145.9 MHz uplink for 5–100 TECU [derived]. Second, the beacon fades with satellite rotation, Faraday rotation and ground lobing exactly as the traffic does, so the measurement has gaps of seconds to tens of seconds and the estimator must coast through them [review inference]. Third, in strong scintillation the beacon line is itself spread (one-sigma 1.6–2.1 Hz at 413 MHz at the 95th–99th percentile of the solar-maximum equatorial set [measured]); a centroid estimate should remain unbiased if it averages over many coherence times, but its variance grows [review inference]. On the positive side, the beacon's amplitude record is a free sounding of the downlink: it shows the current rotation period, null depth and scintillation state. It does not show the 2 m uplink, where weak-scatter S4 is about five times larger [derived from the f^-1.5 law].

**A sparing radar-like transmission through the satellite, used to update the orbit model.** The loop-back signal crosses the ionosphere twice at two frequencies and passes both satellite antennas. For an inverting 145.9/435.6 MHz transponder a frequency bias of 1 Hz reads as about 1.0 m/s of range rate, so the net ionospheric term of 0.2–3.2 Hz would be read as 0.2–3.3 m/s if left uncorrected [derived]. That bias changes sign through the pass, which distinguishes it in principle from an along-track orbit error, but this review did not test that. A short probe can fall wholly inside a rotation or lobing null; probes shorter than the local fade period (1–8 s for fast-spinning satellites, tens of seconds for ground lobing at low elevation) need repetition at spacings that are not multiples of the rotation period, or scheduling at elevations above the first few ground lobes [review inference]. In strong equatorial scatter the only two-way measurements found (a radar at 158 and 422 MHz) show two-way S4 above 1 and coherence times of 0.2–0.4 s, falling below 0.1 s [measured; 5 passes]; a probe through a transponder in such conditions would return a line several hertz wide at 2 m, and its centroid, not its peak, is the usable quantity [review inference].

**Transmissions of other users of the satellite.** Other users' signals share the downlink path, the satellite's rotation and the local multipath with the wanted signal, so they reveal fade timing and downlink spread as well as the beacon does and across the whole passband [review inference]. Their absolute frequency is a weaker reference: each carries its own unknown uplink Doppler, its own uplink ionospheric term at 2 m (the larger of the two), its operator's tuning and its transmitter's frequency error. Terrestrial interferers heard through the transponder (section 7.2) are probably fixed in position but their locations and frequencies are unknown. No measurement bearing directly on this route was found. One related fact is documented: AO-7's transmitter may be frequency-modulated when its supply is low [documentation], so on that satellite any signal passed through the transponder, including other users', can carry a common disturbance that is not propagation.

**For all four.** The declared Doppler width that sets tone spacing has to come from the regime the service is meant to work in. For quiet mid-latitude paths the ionosphere contributes almost nothing and the width is set by rotation lines, multipath and oscillators (all under about 1 Hz in the documented cases). For paths that can cross the auroral zone at low elevation, or equatorial evening paths, the measured LEO values at 137–150 MHz reach 3–9 Hz one-sigma; at 400–436 MHz they reach about 2 Hz, with one storm pass showing at least 2 Hz at 400 MHz [measured]. These are 2 m uplink numbers for the V/U satellites of interest, and the uplink is the leg none of the four routes observes directly.

## What this review could not establish

- **Searches not run.** A search budget shared with other work was exhausted after about 26 queries. Eight planned queries were not run: the full text of Rogers et al. 2009 (later fetched directly), NASA Reference Publication 1108 (Flock), the current revisions of the ITU-R P-series (later confirmed by fetching the ITU pages directly), amateur reports of auroral flutter on satellite passes, the smoothed maximum of Solar Cycle 25, Fresnel-frequency formulae for LEO scans, aggregate 433 MHz short-range-device interference seen from orbit, and e-POP CER beacon results. A source not found here is not evidence that none exists.
- **Auroral LEO time scales.** No distribution of decorrelation time or Doppler spread from HiLat, Polar BEAR or Wideband auroral data was found. The auroral "worst" cells rest on one pass from 1972.
- **Mid-latitude VHF/UHF occurrence.** No numerical occurrence statistics for S4 at 150 or 400 MHz on LEO paths at mid-latitudes were extracted; the Lerwick data set (more than 13,500 passes) holds them only in contour plots. The provenance of the P.618-14 mid-latitude fade table (orbit type, years, sites) is not stated in the Recommendation.
- **Solar Cycle 25 observations.** No VHF/UHF scintillation measurements from 2024–2026 were found. All the quantitative LEO data are from 1971–1989 and 2005–2006.
- **One-way against two-way.** The factor between the radar (two-way) coherence times of Rogers et al. and a one-way link in the same ionosphere was not established.
- **Mokole's data.** The pass-selection rule, the number of samples, the estimator and the meaning of the 24 ms minimum are not given in the report.
- **A formula in P.531-16.** As extracted from the PDF, the expression relating the Nakagami m coefficient to S4 evaluates to about 2 at S4 = 1 instead of 1. This is probably a text-extraction artefact; the script uses m = 1/S4². It should be checked against the printed Recommendation.
- **Electron content.** No climatology of vertical electron content for 2026–2030 was sourced; the 5, 20, 50 and 100 TECU cases are illustrative.
- **Measured Faraday rotation on amateur links.** Only one author's fade counts and one logged pass were found, and his 29 MHz and 145 MHz counts are not mutually consistent with the f^-2 law.
- **Satellite rotation.** No measured rotation period, lever arm, antenna type or polarisation for RS-44; no spin measurement for FO-29 later than 1999, and neither its antennas nor its orbit were confirmed from an opened source; no measured depth of rotation fades for any of the satellites; AO-73's antenna type was not confirmed.
- **Ground multipath.** No measured null depths or fade statistics at 146 or 436 MHz for fixed omnidirectional satellite antennas; no ITU-R land-mobile-satellite model validated below 800 MHz; no general blockage statistics for fixed stations.
- **Omni antenna patterns.** Cebik's numeric tables are images and were not extracted; no gain-against-elevation data for quadrifilar helix antennas at these bands were obtained; the eggbeater figures come from one modelling article.
- **Noise.** Recommendation ITU-R P.372 (the -18 revision of September 2026 appears to be in force; its PDF and that of -17 exceeded the fetch size limit) was not opened; its constants are quoted second-hand from NTIA, and its quiet-rural curve was not verified. No measured amateur-station noise floors in 145.8–146 MHz were found. The measured data are from one metropolitan area in 1999 and 2009.
- **Interference.** No in-orbit measurement of the 145.8–146 MHz uplink band; no absolute (dBm) levels from an opened source for 435–438 MHz in orbit; no evidence on 433.92 MHz devices; no radar parameters.
- **29 MHz.** No LEO scintillation or Faraday measurements at 29 MHz beyond operator fade counts.
- **Troposphere at low elevation.** No measurements of tropospheric scintillation or low-angle fading at 146 or 436 MHz were found; the ITU-R method starts at 4 GHz.
- **Named literature not opened.** Fremouw et al. 1978, Aarons 1982, Rino 1979, Kintner et al. 2007, Carrano and Groves, the WBMOD model documentation, CERTO/CIDR results, COSMIC-2 tri-band beacon papers, e-POP CER results and the text of Forte 2008 (see "Not opened").

## Sources

Marks: **opened** means the text was read in this review (for long reports, the part stated); **abstract only**; **second-hand** names the intermediary. All web sources were read on or shortly before 17 December 2026.

### Standards

- Recommendation ITU-R P.531-16 (09/2025), ionospheric propagation data and prediction methods for satellite networks and systems. <https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.531-16-202509-I!!PDF-E.pdf> — **opened**.
- Recommendation ITU-R P.618-14 (08/2023), propagation data and prediction methods for Earth-space systems. <https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.618-14-202308-I!!PDF-E.pdf> — **opened**. Status page: <https://www.itu.int/rec/R-REC-P.618/en> — **opened**.
- Recommendation ITU-R P.681-11 (08/2019), propagation data for the land mobile-satellite service. <https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.681-11-201908-I!!PDF-E.pdf> — **opened**. Status page: <https://www.itu.int/rec/R-REC-P.681/en> — **opened**.
- Recommendation ITU-R P.833-10 (09/2021), attenuation in vegetation. <https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.833-10-202109-I!!PDF-E.pdf> — **opened**. Status page: <https://www.itu.int/rec/R-REC-P.833/en> — **opened**.
- Recommendation ITU-R P.834-9 (12/2017), effects of tropospheric refraction. <https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.834-9-201712-I!!PDF-E.pdf> — **opened**. Status page: <https://www.itu.int/rec/R-REC-P.834/en> — **opened**.
- Recommendation ITU-R P.372 (radio noise): constants **second-hand** via NTIA TR-02-390; see "Not opened".

### Scintillation measured on LEO paths

- Crane, R. K. (1974), "Morphology of ionospheric scintillation", MIT Lincoln Laboratory, MS-3633. <https://archive.ll.mit.edu/mission/aviation/publications/publication-files/ms-papers/Crane_1974_ASM_MS-3633_WW-20658.pdf> — **opened** (scanned two-column text; some numerals read with difficulty).
- Fremouw, E. J., Lansinger, J. M. and Miller, D. A. (1981), "Geophysical Analysis of Coherent Satellite Scintillation Data", Physical Dynamics PD-NW-81-261R, DTIC ADA110773. <https://archive.org/stream/DTIC_ADA110773/DTIC_ADA110773_djvu.txt> — **opened** (OCR; table labels partly uncertain).
- Livingston, R. C., Rino, C. L., Cousins, M. D., Fremouw, E. J. and Fair, B. C. (1977), "Wideband Satellite Observations", SRI International final report, DTIC ADA048801. <https://archive.org/stream/DTIC_ADA048801/DTIC_ADA048801_djvu.txt> — **opened** (first 100,000 characters).
- Mokole, E. L. (1991), "Integration Losses and Clutter-Doppler Spread for a Space-Based Radar Caused by Ionospheric Scintillation During a Solar Maximum", NRL Report 9343, DTIC ADA239534. <https://archive.org/stream/DTIC_ADA239534/DTIC_ADA239534_djvu.txt> — **opened**.
- Rogers, N. C., Cannon, P. S. and Groves, K. M. (2009), "Measurements and simulation of ionospheric scattering on VHF and UHF radar signals: coherence times, coherence bandwidths and S4", Radio Science 44, RS0A33, doi:10.1029/2008RS004035 (DOI as printed in the published PDF). <https://eprints.lancs.ac.uk/id/eprint/67109/1/rds5638.pdf> — **opened**; record page <https://eprints.lancs.ac.uk/id/eprint/67109> — **opened**.
- Basu, S., Basu, Su., MacKenzie, E. and Weimer, D. (1988), "Ionospheric Scintillations and In-Situ Measurements at an Auroral Location in the European Sector", AFGL-TR-88-0274 (reprint from AGARD CP-419), DTIC ADA200761. <https://archive.org/stream/DTIC_ADA200761/DTIC_ADA200761_djvu.txt> — **opened**.
- MacKenzie, E., Basu, Su. and Pruneau, P. (1990), "Scintillation and In-situ Irregularity Parameters in the Auroral Oval and Polar Cap", GL-TR-90-0351, DTIC ADA282459. <https://archive.org/stream/DTIC_ADA282459/DTIC_ADA282459_djvu.txt> — **opened**.
- Kersley, L., Pryse, S. E. and Russell, C. D. (about 1989), "Amplitude and Phase Scintillation and Ionospheric Irregularities at Sub-Auroral Latitudes", interim report under AFOSR-87-0378, DTIC ADA222861. <https://archive.org/stream/DTIC_ADA222861/DTIC_ADA222861_djvu.txt> — **opened**.
- Rino, C. L., Gonzalez, V. H. and Hessing, A. R. (1980), "Coherence Bandwidth Loss in Transionospheric Radio Propagation", DNA 5338T, DTIC ADA093044. <https://archive.org/stream/DTIC_ADA093044/DTIC_ADA093044_djvu.txt> — **opened**; no coherence-time data, not used for numbers.
- Rino, C. L., Fremouw, E. J., Hessing, A. R. and Hatfield, V. E. (1978), "Two FORTRAN Programs for Calculating Global Ionospheric Amplitude and Phase Scintillation", RADC-TR-78-87, DTIC ADA055273. <https://archive.org/stream/DTIC_ADA055273/DTIC_ADA055273_djvu.txt> — **opened**; no measurements, not used for numbers.
- Fremouw, E. J. and Wittwer, L. A. (1984), "The HiLat satellite program: introduction and objectives", Johns Hopkins APL Technical Digest 5(2). <https://secwww.jhuapl.edu/techdigest/Content/techdigest/pdf/V05-N02/05-02-Fremouw.pdf> — **opened** (used for orbit and launch date only).
- van de Kamp, M. and Cannon, P. S., "Spatial decorrelation of VHF and UHF trans-ionospheric signals measured at Ascension Island" and "V/UHF space radars: spatial phase decorrelation of transionospheric signals in the equatorial region". <https://researchportal.bath.ac.uk/en/publications/spatial-decorrelation-of-vhf-and-uhf-trans-ionospheric-signals-me/> — **second-hand** (search-engine summary of the repository abstract; authorship as given there).
- Forte, B. (2008), "Refractive scattering evidence from multifrequency scintillation spectra observed at auroral latitudes", Radio Science 43, RS2012 — **second-hand** (search-engine summary; its data appear as Figure 5 of P.531-16, which was opened).

### Scintillation measured on geostationary and quasi-stationary paths

- Basu, Su., MacKenzie, E. and Basu, S. (1988), "Ionospheric constraints on VHF/UHF communications links during solar maximum and minimum periods", Radio Science 23(3), 363–378; DTIC reprint ADA201770. <https://archive.org/stream/DTIC_ADA201770/DTIC_ADA201770_djvu.txt> — **opened** (OCR of the reprint).
- Basu, Su., Doherty, P., MacKenzie, E. and Hagan, M. P. (1987), "Multi-Technique Study of Ionospheric Structures Causing Degradation in Trans-Ionospheric Communications Systems", AFGL-TR-87-0148, DTIC ADA183542. <https://archive.org/stream/DTIC_ADA183542/DTIC_ADA183542_djvu.txt> — **opened** (first 100,000 characters).
- Basu, S., Basu, Su., Doherty, P., MacKenzie, E. and Hagan, M. P. (1983), "Modelling of Ionospheric Irregularities and Total Electron Content", AFGL-TR-84-0032, DTIC ADA141236, containing reprints of Basu and Whitney (1983) and DasGupta et al. (1982). <https://archive.org/stream/DTIC_ADA141236/DTIC_ADA141236_djvu.txt> — **opened** (first 100,000 characters).
- Yeh, K. C. and Liu, C. H. (1979), "Studies of Equatorial Scintillation Problems", University of Illinois Technical Report 65, DTIC ADA076622. <https://archive.org/stream/DTIC_ADA076622/DTIC_ADA076622_djvu.txt> — **opened** (first 100,000 characters).

### Reviews and context

- Mrak, S., Coster, A. J., Groves, K. and Nikoukar, R. (2023), "Ground-based infrastructure for monitoring and characterizing intermediate-scale ionospheric irregularities at mid-latitudes", Frontiers in Astronomy and Space Sciences 10, doi:10.3389/fspas.2023.1091340. <https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2023.1091340/full> — **opened**.
- Fallows, R. A. et al. (2020), "A LOFAR observation of ionospheric scintillation from two simultaneous travelling ionospheric disturbances", arXiv:2003.04013. <https://arxiv.org/abs/2003.04013> — **abstract only** (10–80 MHz, radio-source scintillation; context only).
- Aarons (1982) and Kintner et al. (2007) on mid-latitude weakness; Rino and Matthews (1980) on the Alaskan scintillation boundary — **second-hand** (via Mrak et al. 2023 and Kersley et al. respectively).
- SILSO, Royal Observatory of Belgium, home page. <https://www.sidc.be/SILSO/home> — **opened** (17 December 2026).
- NOAA Space Weather Prediction Center, solar cycle progression. <https://www.spaceweather.gov/products/solar-cycle-progression> and <https://www.swpc.noaa.gov/products/solar-cycle-progression> — **opened** (text only; charts not readable).

### Satellites: documentation and operator reports

- King, J. A., Wiesenmeyer, F. and Wiesenmeyer, S. (2024), "AMSAT-OSCAR-7: A Still Operational, Small-Satellite History Lesson", 38th Annual Small Satellite Conference. <https://amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf> — **opened**.
- AMSAT, AO-7 page. <https://www.amsat.org/two-way-satellites/ao-7/> — **opened**.
- AMSAT, RS-44 page (updated 27 April 2025). <https://www.amsat.org/two-way-satellites/rs-44/> — **opened**.
- AMSAT, FO-29 page. <https://www.amsat.org/two-way-satellites/fo-29-jas-2/> — **opened**.
- Japanese amateur newsletter No. 178 (19 June 1999) on the FO-29 spin period. <https://www.asahi-net.or.jp/~ei7m-wkt/numbr178.htm> — **opened** (character encoding partly garbled; author not identified).
- AMSAT-UK, "FUNcube-1 (AO-73) 100 days in orbit" (6 March 2014). <https://amsat-uk.org/2014/03/06/funcube-1-ao-73-100-days-in-orbit/> — **opened**.
- AMSAT-UK, "AO-73 spin period and illumination" (3 December 2017). <https://amsat-uk.org/2017/12/03/ao73-spin-period-illumination/> — **opened**.
- AMSAT-UK, FUNcube-1 tag page (posts of 13 June 2022, 22 November 2022, 13 December 2023). <https://amsat-uk.org/tag/funcube-1/> — **opened**.
- AMSAT-BB mailing list, thread of 8–10 May 2019 on fading and equatorial scintillation. <https://mail.amsat.org/archives/pipermail/amsat-bb/2019-May/073163.html> — **opened**.
- GM4IHJ, "Satellite Antennas" parts 3 and 4. <https://www.qsl.net/kd4cga/ant3.htm>, <https://www.qsl.net/kd4cga/ant4.htm> — **opened**.
- GM4IHJ, Satgen bulletins 257 (26 February 1994), 464 (14 February 1998), 486 (18 July 1998) and 566 (29 January 2000). <https://www.amsat.org/amsat/ftp/articles/satgen/sgen257.txt>, <https://www.amsat.org/amsat/ftp/articles/satgen/sgen464.txt>, <https://www.amsat.org/amsat/ftp/articles/satgen/sgen486.txt>, <https://www.amsat.org/amsat/ftp/articles/satgen/sgen566.txt> — **opened**.
- RS-44 orbit (1,175 × 1,511 km) and 5 W transmitter power — **second-hand** (search-engine summary of 2020 news items from AMSAT, ARRL and others).

### Ground antennas

- ON6WG/F5VIF, "Eggbeater antenna VHF/UHF, part 1". <https://qsl.net/k/kd7tww/Antennas/Antenne%20Eggbeater-Engl-Part1-Full.pdf> — **opened**.
- Baker, K. (KB1SF/VA3KSF), "Getting Started on the Amateur Radio Satellites (Part III)", The AMSAT Journal, November/December 2010. <https://www.amsat.org/wordpress/xtra/Getting%20Started%203.pdf> — **opened**.
- Cebik, L. B. (W4RNL), "Notes on Fixed Satellite Antennas" (updated 1 May 2006). <https://antenna2.github.io/cebik/content/vhf/fsat.html> — **opened** (text; tables are images).

### Noise and interference

- Achatz, R. J. and Dalke, R. A. (2001), "Man-Made Noise Power Measurements at VHF and UHF Frequencies", NTIA Report TR-02-390. <https://its.ntia.gov/publications/download/TR-02-390.pdf> — **opened**.
- Wepman, J. A. and Sanders, G. A. (2011), "Wideband Man-Made Radio Noise Measurements in the VHF and Low UHF Bands", NTIA Technical Report TR-11-478. <https://its.ntia.gov/publications/download/11-478.pdf> — **opened**.
- Quintana-Diaz, G., Ekman, T., Lago Agra, J. M., Hurtado de Mendoza, D., González Muíño, A. and Aguado Agelet, F. (2021), "In-Orbit Measurements and Analysis of Radio Interference in the UHF Amateur Radio Band from the LUME-1 Satellite", Remote Sensing 13(16), 3252, doi:10.3390/rs13163252. <https://www.mdpi.com/2072-4292/13/16/3252> — **opened** (first 100,000 characters).
- Quintana-Diaz, G., Ekman, T., Camanzo, A., Birkeland, R., Lago, J. M., González Muíño, A. and Aguado Agelet, F. (2023), "Satellite uplink interference measurements in the 437 MHz UHF amateur radio band onboard LUME-1", Acta Astronautica 212, 624–629, doi:10.1016/j.actaastro.2023.08.010 (DOI as printed in the published PDF). <https://rogerbi.folk.ntnu.no/publ/2024_Acta_A_LUME-1_UHF-measurements.pdf> — **opened**.
- AMSAT-UK, "Interference to the amateur satellite service" (30 October 2013). <https://amsat-uk.org/2013/10/30/interference-to-the-amateur-satellite-service/> — **opened**.
- ARRL, "Digital mobile radio hotspots may be interfering with satellite uplinks, AMSAT reports" (5 September 2018). <https://www.arrl.org/news/digital-mobile-radio-hotspots-may-be-interfering-with-satellite-uplinks-amsat-reports> — **opened**.
- ARRL, "ARRL Lab helps radio amateurs avoid interfering with US Space Force radar" (5 September 2025). <https://www.arrl.org/news/view/arrl-lab-helps-radio-amateurs-avoid-interfering-with-us-space-force-radar> — **opened**.
- UWE-3 uplink failure rates and interference band; HumSat-D pulsed interference; "up to −70 dBm over Europe" — **second-hand** (search-engine summaries and the reference lists of the two LUME-1 papers).

### Not opened

- Recommendation ITU-R P.372-18 (09/2026) and P.372-17 (08/2024): <https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.372-18-202609-I!!PDF-E.pdf> exceeded the fetch size limit; the -17 file likewise.
- Fremouw, E. J. et al. (1978), "Early results from the DNA Wideband satellite experiment: complex-signal scintillation", Radio Science 13, 167–187 (publisher page refused the fetch).
- Aarons, J. (1982), "Global morphology of ionospheric scintillations", Proceedings of the IEEE.
- Rino, C. L. (1979), power-law phase-screen model papers, Radio Science.
- Kintner, P. M., Ledvina, B. M. and de Paula, E. R. (2007), "GPS and ionospheric scintillations", Space Weather (publisher page refused the fetch).
- Carrano and Groves, work on intensity decorrelation and LEO scan geometry; WBMOD model documentation (Secan and co-workers); CERTO/CIDR beacon results; e-POP CER results: not located before the search budget ran out.
- Crane, R. K. (1974), MIT Lincoln Laboratory Technical Note 1974-29, the longer version of the paper opened above: <https://www.ll.mit.edu/sites/default/files/publication/doc/morphology-ionospheric-scintillation-crane-tn-1974-29.pdf>.
- FORMOSAT-7/COSMIC-2 beacon receiver paper: <https://link.springer.com/article/10.1007/s44195-022-00010-6> (redirected to a login page).
- Earth, Planets and Space (2023) paper using 400 MHz LEO beacon S4 with GNSS: <https://earth-planets-space.springeropen.com/articles/10.1186/s40623-023-01877-6> (redirected to a login page).
- Subash and Cannon (2022), wideband equatorial fading on MUOS signals, Radio Science (seen only in a search summary).
- Busch, S. et al. (2015), UWE-3 in-orbit results, Acta Astronautica; the Würzburg UWE-3 interference page returned "not found".
- Flock, W. L., NASA Reference Publication 1108, "Propagation Effects on Satellite Systems at Frequencies Below 10 GHz".
- AMSAT-BB threads on RS-44 fading in the current list archive (fetch refused).

## Brief

Research every channel effect, other than the bulk orbital Doppler shift, that disturbs a narrowband weak signal passing through an amateur LEO linear transponder with omnidirectional ground antennas at 145.8–146 MHz and 435–438 MHz: ionospheric scintillation, Faraday rotation, satellite spin and tumble, ground multipath, low-elevation effects, noise and interference.

Objective: characterise, from moderate through worst case, the amplitude fading, phase and frequency disturbance (Doppler spread, coherence time), polarisation loss and outages on VHF/UHF LEO links with fixed omni antennas, so that a weak-signal M-FSK modem (tones of 16–160 ms and longer, spacings of 6.25–125 Hz, coherent windows from one tone to many seconds) can be sized. Cover 29 MHz (AO-7 Mode A downlink) briefly and note what changes at 1.2, 2.4 and 10 GHz.

Key questions:

1. Ionospheric scintillation at VHF and UHF on LEO beacons: S4, phase statistics, fade depths and rates, decorrelation times and spectral widths at 137–150 MHz and 378–447 MHz; equatorial, auroral and mid-latitude behaviour; dependence on the solar cycle, including the Cycle 25 maximum of 2024–2026; frequency scaling; Fresnel frequencies. Named literature: Fremouw et al. 1978 (Wideband), Rino, HiLat and Polar BEAR, Aarons 1982, Basu, the latest ITU-R P.531, WBMOD, Kintner, Carrano and Groves, CERTO/CIDR, COSMIC-2, e-POP CER; amateur reports of auroral flutter.
2. Faraday rotation at 145 and 435 MHz: number of turns, rate, period and depth of polarisation fades; the P.531 formula and measured values.
3. Satellite attitude (AO-7, FO-29, RS-44 on its rocket stage, CubeSats): antenna patterns and polarisation, spin fading, and phase or frequency modulation from a rotating antenna.
4. Ground multipath for fixed omni antennas: lobing against elevation and height, scatterers, land-mobile-satellite models (Loo, Lutz, P.681), blockage and foliage (P.833), tropospheric effects (P.618, P.834).
5. Omni antenna patterns (turnstile over reflector, eggbeater, quadrifilar helix, Lindenblad, vertical) against elevation, combined with the roughly 10–12 dB change in free-space loss.
6. External noise at 145 and 435 MHz (P.372, measured amateur noise floors, impulsive noise) and interference: terrestrial signals on uplinks heard through the transponder, 70 cm radars of the PAVE PAWS type, 433.92 MHz ISM devices.
7. A summary table of coherence time, Doppler spread and fade depth for quiet mid-latitude, disturbed mid-latitude, auroral and equatorial post-sunset conditions at 145 and 435 MHz, moderate, severe and worst, with the number and kind of measurements behind each cell.

Constraints: mark clearly which results are for geostationary links and which for LEO, and at which frequency; do not scale across frequency without stating the law and its validity; give moderate through worst case; do not overstate.
