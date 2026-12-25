# How long can the offline orbit guide reception?

25 December 2026. This updates the age assumption in [pass readouts](pass-readouts.md)
and uses the limitations in the [orbit evidence review](orbit-forecasts.md).
The question is how far ahead an old SGP4 solution still agrees with a later
publication well enough to guide a receiver. A later element set is a proxy
with its own errors. This experiment cannot measure absolute accuracy,
probability of successful reception, or whether a relay is operating.

## Reproduce the comparison

Build the native developer profile, then run from the repository root.

```sh
cmake --build build/dev --target test_satellite_longevity
./build/dev/test_satellite_longevity
```

The [native regression](../../../tests/test_satellite_longevity.cpp) uses the
[fixed input](measurements/forecast-aging.tle), 917 two-line sets sorted by
catalog number and epoch. The fixture is test data only. No station needs
this archive, a connection or an update for the built-in curves to work.
The retained sample allows comparisons at the original epochs even when
the public feeds change.

- The [AMSAT 2020 archive](https://www.amsat.org/tle/historical/2020keps/)
  supplied weekly NASA-format bulletins ORBS2L.002 through ORBS2L.366.
- The [ETH Zurich satellite database](https://satdb.ethz.ch/api-documentation/)
  supplied the [2023 query for RS-44](https://satdb.ethz.ch/api/satellitedata/?norad-id=44909&start-datetime=20230101T0000&end-datetime=20231231T0000&without-frequency-data=True)
  and corresponding 2023 and 2024 results for the nine numbers below.
  Only the available first result sets (at most 500 rows each) contributed.
  Coverage varies by satellite, from March 2023 to February 2024 with gaps.
  Keep one record per epoch, then the earliest per seven-day block of
  the UTC year. For the three possible extensions, also sample the first
  available epoch from day four onward in each block in the later period.
  This checks intermediate ages that a weekly series undersamples.
- Six later sets each for RS-44 and JO-97 come from the dated
  [FT replay](calculations/ft-epoch-replay.cpp), the
  [geometry fixture](../../../tests/satellite_fixture_elements.cpp) and
  the [December 2026 catalog](../../../src/satellite/elements.cpp).
  The archive freezes those values independently of future catalog updates.

Each earlier solution runs forward unchanged to the later solution's epoch.
Separate the two positions in a common Cartesian frame. The test places a
station directly below the later position, so the old horizontal range and
the difference in vertical components suffice. Compare all strictly forward
pairs within 84 days and within one time block. Block 0 ends before
2023-09-01 UTC, block 1 covers the later 2023 and 2024 sample, and block 2
contains the separate 2026 check. The first block informed the three
extension curves. The higher-drag controls also informed the decision to
widen searches. This is retrospective engineering evidence. Pairs share
records, successive orbital fits can share tracking data, and these counts
do not describe independent trials.

## What persisted

The four-week column is the lower median 3-D separation in the later
block for ages within 3.5 days of 28 days. Each value in the last column
counts comparisons inside the selected displacement scenario over the
whole later block, including short ages.

| Satellite | Number | Four-week km | Four-week pairs | Inside scenario through 84 days |
|---|---:|---:|---:|---:|
| AO-7 | 7530 | 3.19 | 52 | 571 / 571 |
| RS-44 | 44909 | 3.97 | 84 | 880 / 880 |
| FO-29 | 24278 | 4.83 | 75 | 803 / 803 |
| TO-108 | 44881 | 116.91 | 4 | 28 / 28 |
| SO-50 | 27607 | 126.22 | 17 | 172 / 172 |
| AO-73 | 39444 | 535.71 | 21 | 210 / 211 |
| JO-97 | 43803 | 652.22 | 21 | 194 / 211 |
| QO-100 | 43700 | 575.56 | 11 | 3 / 98 |
| ISS | 25544 | 7052.19 | 4 | 0 / 28 |

The last two rows test the generic 1 km plus 1 km/day scenario. It failed
badly as a predictor of position for these spacecraft. Keep it only as an
illustrative phase perturbation. Maneuvers and station keeping make a small
displayed Doppler sensitivity especially poor evidence of a reliable
position or an unchanged orbit. No age extension applies to these objects.
LASARsat lacked comparable history. Fresh local elements remain important.

Removing BSTAR sometimes helped RS-44 in the earlier block. It made the
later four-week median worse for all three proposed extensions, increasing
it to 6.92, 4.17 and 19.47 km for AO-7, RS-44 and FO-29 respectively.
Keep the original SGP4 solution and drag term. No additional derivative
integration, modified export, or confidence benefit from extra decimal
places follows from this result. See [CelesTrak's discussion of comparing
successive element sets](https://celestrak.org/columns/v04n05/) and the
[NASA IceCube tracking case](https://ntrs.nasa.gov/api/citations/20190004996/downloads/20190004996.pdf)
for context on consistency and filtered predictions.

## Receiver policy

The [age model](../../../include/datapump/satellite/orbit_error.hpp) retains a
1 km initial allowance. A drag mismatch can produce approximately quadratic
along-track error. For forward age d in days, use 1 + k d² km. The coefficients
are rounded engineering allowances selected from the high end of observed
growth, with no probability interpretation. In block 0 the 99th ranked
percentile of max(0, separation − 1) / d² was about 0.0103, 0.0207 and
0.0310 km/day² for AO-7, RS-44 and FO-29. A few older comparisons outside
the extended listening interval still exceeded the curves.

| Matching orbit | k (km/day²) | Day 7 | Day 14 | Age at 8 km |
|---|---:|---:|---:|---:|
| AO-7 A/B | 0.013 | 1.64 km | 3.55 km | 23.2 days |
| RS-44 | 0.023 | 2.13 km | 5.51 km | 17.4 days |
| FO-29 | 0.035 | 2.72 km | 7.86 km | 14.1 days |

Check catalog number, mean motion, inclination, eccentricity and BSTAR.
Blind fits and backward propagation cannot use the extension. Beyond 84
days, never use less than the former linear allowance or narrow an already
larger one. SO-50, TO-108, AO-73 and JO-97 use k of 1, 0.5, 1.7 and 1.7
respectively as widening terms only. These account for large differences
across observation years. Conditions during future decay or storms can
exceed the sample. The generic fallback has no demonstrated coverage.

For the Legacy FT4 calibration scan the original seven-day rule corresponds
to 8 km. Require that displacement budget at both ends of the slot, or a
current validated local correction covering the entire interval. Both
endpoint Doppler checks still require at most 250 Hz. Retain visibility,
illumination and other radio gates. The age column is a ceiling for this
receive-only test. It does not set the validity of a satellite pass or
permit transmission.

At ages past seven days within the new 8 km screen, test the subpoint and
two stations displaced east and west by 0.32 rad along great circles.
Compare the actual 5° rise of each forecast with the later solution's
crossing and compare radial velocities at the original predicted peak.
The solver resolves crossings to 0.01 s. A phase-only rise estimate missed
two of 258 earlier RS-44 geometries. Bounding the sight-angle change from
the full 3-D displacement at the nearest possible station covered both.
All 383 later-block pairs (146 AO-7, 133 RS-44, 104 FO-29) were inside
the displacement allowance. All 1,149 corresponding geometries stayed
inside the rise and peak Doppler estimates. Three additional 2026 RS-44
pairs passed at all nine sites. A vanishing, clipped or grazing rise can
still have no reliable estimate.

Peak checks alone missed an important failure. At 0, 10, 25, 50, 75,
90 and 100 percent of the predicted rise-to-set interval, perturbing
only the orbital phase understated the radial speed difference in
464 of 5,040 earlier samples, 528 of 8,043 later samples and 6 of 63
recent RS-44 samples. Expressed at a common 435.640 MHz, the largest
excess was 1.98 Hz overall and 1.13 Hz in the later block.

For the spatial scenario let D be the 3-D displacement and r the range.
When D < r the sight line can turn through at most α = asin(D/r).
Use the transverse speed times sin α plus the absolute radial speed
times (1 − cos α) for the change in projection. Add 2πD / period as
the scale of a velocity change in a circular orbit. This last term is
an engineering allowance. Position error alone cannot bound velocity
error. Take the larger of this result and the phase perturbation. Keep
the spatial calculation when extrapolating past the sampled ages.
All 13,146 samples then fell inside the estimate in the replay. The
seven-point check informed this revision, so it is a regression test
on the same archive. It cannot establish coverage between samples,
in future conditions or after an unexpected orbit change.

The [local loader](../../../src/satellite/storage.cpp) additionally compares
successive publications separated by 0.5 to 28 days at the later epoch.
After the 1 km floor, use the excess separation divided by elapsed days,
capped at 1,000 km/day, as a linear minimum growth term. A rapid series
accumulates against its anchor. Rollback, replacement at the same epoch or
a long gap starts a new comparison. A small discrepancy cannot shrink
the archived allowance. The diagnostic is rebuilt from local publication
files, bound to the current elements, and never saved or treated as a
beacon observation.

## Cedar Park example

The regression takes the highest pass touching days seven to eight after
RS-44 epoch 26357.04453255 at 30.5° N, 97.8° W, 275 m ellipsoid height
and a five-mile radius. At age 8.006 days and 68.26° peak elevation, the
former model gave ±136.68 Hz at 435.640 MHz. The revised scenario gives
±77.20 Hz, of which 20.69 Hz is orbital and 56.52 Hz comes from the site
(components rounded separately). Using only the orbital phase perturbation
would have given ±70.47 Hz total.
This comparison measures receiver allowances. Neither figure is a
measurement of a particular on-air signal.

The [regional calculation](../../../src/satellite/region.cpp) intersects
the previous speed bound with angular and surface projection bounds for
RX. Direct beacon fits still require independent validation. Their residual
phase and rate spread include the held-out measurements and fresh growth
since validation. The seven-day fit lifetime and transmit overlap checks
are unchanged. See the [operating guide](../../../docs/matrix-satellite.md#offline-forecast-uncertainty).

## One year of passive maintenance

The [native replay](../../../tests/test_satellite_passive_year.cpp) asks
whether a continuously listening station can maintain its own receive
trajectory without installing any subsequent orbit publication.

```sh
cmake --build build/dev --target test_satellite_passive_year
./build/dev/test_satellite_passive_year --year
```

The default test covers 70 days. For the year run, freeze the first 2020
entry per object in the archive above and advance 365 days from its epoch.
Use one satellite at a time at 30.503322° N, 97.801092° W, 275 m. The
receiver sees only the initial orbit and synthetic absolute RF measurements
at the dials the production survey actually selects. The signal generator
uses the latest archived elements available at each simulated time. A
moving CW signal above 5° must lie within 360 Hz of the search center.
Add −2,600 Hz on RS-44 and sinusoidal wander of amplitude 1.25 Hz and
period 83 days on both satellites. Suppress all signals from day 21 to
day 24. Passband and FT visits cost time even though neither yields any
measurements here.

Each week, use the archive at the checkpoint to find an upcoming pass in
the next two days. Skip clipped or unavailable passes. Score the prediction
at the 5° rise **before** using observations from that pass and use the same
frozen solution to predict the Doppler at culmination. Absolute errors
compare the unchanged initial elements with the maintained solution.
The improvement count compares Doppler at rise. The numbers below are
from one local run. Background fit completion can change visit timing.

| Satellite | Checks | Improved at rise | Mean rise error, original → maintained | Mean peak Doppler error, original → maintained |
| --- | ---: | ---: | ---: | ---: |
| RS-44 | 51 | 50 | 18.68 → 0.087 s | 486.54 → 2.01 Hz |
| FO-29 | 47 | 46 | 47.61 → 0.107 s | 1,790.89 → 2.48 Hz |

A second run with the scoped prediction export and reload checks enabled
improved 49 of 51 RS-44 and 46 of 47 FO-29 rise Doppler estimates. Mean
maintained rise errors were 0.075 and 0.111 seconds respectively. Mean
maintained peak Doppler errors were 2.20 and 2.78 Hz. The two runs reuse
the same history and do not add independent trials.

Neither case lost a scored rise or exceeded the ±1,200 Hz nominal receive
aperture at those checks. In an earlier version, FO-29 lost four of 52
weekly checks near rise. An already good orbit could expire when a refit
offered no improvement. The revised receiver allows two later independent
passes to renew it against its original fixed frequency bias. A poor
subsequent fit can retire the local orbit. The original test used a
different checkpoint near rise, so these counts are not matched trials.

The [separate drag test](../../../tests/test_gui_recovery_refresh.cpp)
uses six synthetic FO-29 passes two days apart. A simulated BSTAR of
0.0001 gave a day-12 Doppler error of 16.72 Hz with zero drag and 0.77 Hz
with the checked drag fit. A dense six-pass history often covers too little
time to constrain curvature. Keep the simpler fit if either later pass
fails to support the addition.

### Shared-radio constellation replay

Run `build/dev/test_satellite_passive_year --constellation` for the
70-day one-radio scenario. It starts RS-44, FO-29 and AO-7 from their first
archived elements, drives the production scheduler across all enabled direct
beacons and competing relay/passband search windows, and applies a two-second
settling interval whenever the selected reference changes. Direct CW
observations are supplied only after the scheduler's radio plan reaches the
reference, the spacecraft is above 5°, and the signal lies within 360 Hz of
the selected search center. Observations include an RS-44 offset, small
common wander, and recurring two-day AO-7 gaps. No later archived elements
reach the prediction or observation path.

Weekly checks use each object's later archive solely as truth. Each check
measures both Doppler at the next predicted rise and the error in the predicted
5° rise time. The replay also measures intervals when at least two targets are
simultaneously above 5°, while the one receiver remains limited to one
frequency. Its output reports per-satellite beacon readings and heldouts,
original and maintained mean errors, missing rises, plus the number and
sampled duration of overlap intervals. Regression gates require observations
and improving, available rise and Doppler estimates for every target.

One run yielded the following results. Values are **original → maintained**
mean absolute held-out error. All nine checked passes per satellite had a
usable 5° rise prediction.

| Satellite | Beacon readings | Improved Doppler checks | Rise timing error | Rise Doppler error |
| --- | ---: | ---: | ---: | ---: |
| RS-44 | 107,352 | 8 / 9 | 1.743 → 0.126 s | 9.869 → 0.543 Hz |
| FO-29 | 80,820 | 9 / 9 | 26.283 → 0.037 s | 211.503 → 0.348 Hz |
| AO-7 A | 82,373 | 9 / 9 | 22.362 → 0.253 s | 7.472 → 0.133 Hz |

Across the three targets, the receiver encountered **85 overlapping-pass
intervals**, totaling **39,362 sampled seconds**. Each target's nine heldout
passes had no missed rise.

This is a deterministic scheduler/estimator regression, not a live satellite
availability claim. Its clean synthetic beacons omit audio acquisition noise,
fading, oscillator drift, orbit maneuvers, radio-control latency beyond the
two-second settling allowance, and traffic from other stations. It does not
show that every constellation signal can be observed often enough, nor that
all three orbits can be held indefinitely with one station. Telemetry, FM
center and relayed FT observations are covered in other receiver tests and
are not used as independent orbital truth in this particular replay.

These checks use later publications as proxies for the physical orbit.
They assume precise UTC, a fixed station and clean in-band detections.
They do not exercise RF acquisition from noisy recordings, real spacecraft
duty cycles, simultaneous on-air users, receiver oscillator faults or the
availability of FO-29. Separate tests exercise source rotation, overlapping
passes, missed signals and Matrix handoffs. The year replay establishes
neither indefinite operation nor accuracy away from the observing site.
