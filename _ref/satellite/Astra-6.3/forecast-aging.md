# How long can the offline orbit guide reception?

25 December 2026. This updates the age assumption in [pass readouts](pass-readouts.md)
and uses the limitations in the [orbit evidence review](orbit-forecasts.md).
The question is how far ahead an old SGP4 solution still agrees with a later
publication well enough to guide a receiver. A later element set is a proxy
with its own errors. This experiment cannot measure absolute accuracy,
probability of successful reception, or whether a relay is operating.

The [later SONATE-2 study](sonate-aging.md) expands that spacecraft's
sample to 806 element sets and checks full scheduled windows at eight
forecast ages without new observations or updates.
The [ISS packet study](iss-aging.md) reuses the 77 archived ISS sets
to compare the two RF bands, including large timing misses and the
limits of a phase-only interpretation.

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

## Cold start and mixed signal replays

These tests use the [archived elements](measurements/forecast-aging.tle)
above and the same Cedar Park station. Only the test harness sees the
subsequent publications. They are proxies for the orbit. The receiver
gets local tuning opportunities and simulated measurements. The survey
uses no network, transmission, received packet content or TLE updates.

```sh
cmake --build build/dev --target test_satellite_passive_year test_satellite_relay_maintenance test_satellite_detector
build/dev/test_satellite_passive_year --cold
build/dev/test_satellite_passive_year --fleet
build/dev/test_satellite_relay_maintenance
build/dev/test_satellite_detector
```

**Cold start.** Start with a 330-day-old publication and no observation
history. Listen for 29 days, scoring the first suitable rise at each of
four weekly checks before taking observations from that pass. Require the
synthetic CW signal within 360 Hz of the actual search center. Earlier
wide sweeps could skip a narrow carrier, then lose a moving signal before
measuring a useful arc. FO-29 improved on none of four checks and three
exceeded the 1,200 Hz center allowance. Overlapping CW windows and
following measured RF recovered all four on each target. In one run
mean absolute rise errors fell from 50.72 to 0.067 seconds on RS-44 and
135.15 to 0.107 seconds on FO-29. The separate year experiment with a
three-day silence retained 51 RS-44 and 47 FO-29 rise checks inside
the 1,200 Hz window. Neither result implies that an unpowered or
unobservable satellite would have been recovered.

**Shared radio.** Start with the latest available publication for each
target at the common start epoch, day 177.431 of 2020. Run for 70 days,
taking one future pass per target per week. The extra targets include
both AO-7 modes sharing one orbit. The trial supplies no FT traffic. One
USB dial has two seconds to settle on a new reference. For CW the
accepted center lies within 360 Hz of mid-filter. For other signals the
audio must be between 700 and 2,300 Hz. An unobserved source cannot
inform the estimator. In particular, trying a different ISS frequency
does not generate activity there.

The fixed transmitter offsets include −2,600 Hz for RS-44 and −460 Hz
for TO-108, with another 2.5 Hz sinusoidal wander over 31 days. AO-7,
FO-29, AO-73 and TO-108 have scheduled outages. TO-108 emits for two
seconds in seven. SO-50 and the ISS lose observations under fixed,
different dropout patterns. Most ISS samples are absent. These are
post-detection tests, with no attempt to infer a physical link budget
from the simulated SNR. A rise can exist in the prediction and still be
unusable. Count >15 seconds of rise error **or** >250 Hz of Doppler
error as outside the test margin.

The earlier survey lost most of its ISS opportunities after an abrupt
change. In one run just two of nine Doppler checks improved. A tentative
center estimate helped, but a control that held the detected audio at
1,550 Hz across dial changes also steered the next search. That was
receiver feedback. The [regression](../../../tests/test_satellite_passive.cpp)
now exercises both a displaced BPSK source and fixed audio. A deliberate
off-center retune tests for independent audio motion. In the first
implementation of this check six of nine ISS forecasts exceeded the
margin, despite all 63 other checks staying inside it. The survey has to
cover missing modes quickly and allow time for intermittent bursts to
confirm a real signal.

A second hazard is fitting source wander when a publication is already
excellent. In an early run AO-7 mean rise error went from 0.12 to
0.29 seconds despite improved Doppler. The revised fit retains a
publication accurate to half a spectrum bin on either later pass.
Keeping all nine forecasts within one second and one hertz counts as
a useful result even without a strict improvement on most passes.

The diagnostic replay lost the third ISS check with zero rejections
by the physical-audio test throughout the run. Between checks three
and four only two additional detections entered the receiver. The
change was to widen a stale FM search earlier after repeated misses,
spend 16 seconds on a silent tile and allow a candidate up to 65 seconds
to establish motion. Applying the deliberate displacement just until
the first independent audio movement gave the same fleet scores.
The receiver keeps checking during the provisional visit. The final test
waits for each fit to finish before advancing simulated time, and
recalculates the scoring opportunity if a new archived element set
became effective before the chosen pass.

| Satellite | Mean rise error, original → maintained (s) | Mean rise Doppler error, original → maintained (Hz) | Within both margins |
| --- | ---: | ---: | ---: |
| RS-44 | 1.731 → 0.127 | 11.55 → 0.72 | 9/9 |
| FO-29 | 5.514 → 0.240 | 44.01 → 0.48 | 9/9 |
| AO-7 A | 0.126 → 0.110 | 0.16 → 0.15 | 9/9 |
| JO-97 | 27.739 → 0.594 | 101.61 → 2.13 | 9/9 |
| AO-73 | 4.486 → 0.178 | 13.86 → 0.49 | 9/9 |
| TO-108 | 2.014 → 0.116 | 7.53 → 0.45 | 9/9 |
| SO-50 | 1.895 → 0.436 | 26.46 → 1.72 | 9/9 |
| ISS | 306.49 → 127.17 | 9,169 → 4,357 | 7/9 |

There were 502 overlapping intervals. **70 of 72** checks fell within
both margins. The ISS had two large misses, the worst by 734 seconds
and 19.6 kHz. Two later checks recovered. This is a single replay with
sparse weekly orbit changes, not a probability of success. Maneuvers,
clock errors, interference and loss of all usable emitters can defeat
maintenance. LASARsat lacks the same archive coverage. A separate
catalog test verifies that the survey visits its beacon. A nearly
stationary GEO carrier cannot supply the LEO Doppler geometry.

**Independent checks.** In a JO-97 test with silent telemetry, an
89.9-second orbital displacement and a 2.25-second receive clock
correction, 123 of 407 simulated FT4 slots on eight passes fit the
physical dial and settling requirements. The next pass's Doppler error
fell from 2,864.46 to 1.73 Hz. This uses synthetic decoded measurements
and only changes reception. It supplies no evidence of successful uplink.

The separate audio detector test generated 24-second pulse-shaped BPSK
and narrow tone-modulated FM visits with falling centers of 8 and 21 Hz/s
respectively. At 22 dB SNR over the sampled audio band before fading,
both gave at least four detections within 10 Hz on each side of a
four-second 20 dB fade. This does not measure detection probability in
the fade, identify a spacecraft or establish recovery from arbitrary
voice or packet signals. For the distinct paging and clock conditions,
see the [Auto clock tests](../../../docs/legacy-clock.md#automatic-satellite-clock-adjustments).

### Short-lived changes in apparent rate and intermittent reception

The 70-day shared-radio replay above exposed a second failure after
acquisition. The ISS could be in the filter with usable training arcs
while both later checks disagreed with a constant-rate extrapolation.
In this archive the hidden element at day 20212.83262328 uses a fitted
BSTAR of −0.0030319. The replay propagates that one bulletin for nearly
a week. [Vallado et al., *Revisiting Spacetrack Report #3*, p. 4](https://celestrak.org/publications/aiaa/2006-6753/aiaa-2006-6753.pdf#page=4)
describe how a negative fitted term can absorb force-model errors.
The sign does not establish physical negative drag. Reproducing the
archive cannot demonstrate prediction of an unobserved maneuver.

The receiver can now test curvature outside the normal local drag range.
The fit needs four training arcs over at least six hours with interior
observations. It reoptimizes the six mean elements and frequency bias as
the signed term changes, then freezes them before opening either later
arc. Absolute BSTAR is bounded by 0.01. Each independent check must
stay within 15 Hz RMS, beat the parent by over 1 Hz and beat 75% of
the zero-drag error by over 1 Hz. Only a failed ordinary forecast can
yield this temporary alternative. A separate seventh-pass test in
`test_gui_recovery_refresh` removes the term from the parent at the
same epoch. It checks the prediction within its lifetime, a constant
frequency offset control, a damaged validation pass and the prohibition
on export or reuse as a fitting seed.

Results from `test_satellite_passive_year --fleet` use the same unobserved
weekly checks and the same single radio as above.

| Satellite | Mean rise error (s) | Mean rise Doppler error (Hz) | Worst rise error (s) | Worst Doppler error (Hz) |
| --- | ---: | ---: | ---: | ---: |
| RS-44 | 0.163 | 0.98 | 0.404 | 2.67 |
| FO-29 | 0.231 | 0.61 | 0.515 | 1.83 |
| AO-7 A | 0.110 | 0.15 | 0.241 | 0.41 |
| JO-97 | 0.611 | 2.39 | 2.482 | 6.14 |
| AO-73 | 0.182 | 0.44 | 0.354 | 0.85 |
| TO-108 | 0.116 | 0.52 | 0.447 | 1.11 |
| SO-50 | 0.441 | 1.73 | 1.755 | 4.46 |
| ISS | 0.152 | 4.01 | 0.419 | 20.94 |

Giving a blind channel another visit after only three minutes away
cost two ISS checks. The survey now reserves a dwell after three minutes
of silent predicted visits only for a channel that has waited 45 minutes.
The first replay then met both margins on all 72 checks. Repeating it
with `--fleet-shifted` moved the FM dropout pattern by seven two-second
samples and the TO-108 emission by half a cycle. That exposed one remaining
ISS miss of 734.087 seconds and 19,601 Hz. Only two observations fell
in the radio filter on day 36 and none on days 37 through 41. There
was no new six-pass fit to reject in that interval.

A previously checked trajectory could keep control of the dial through
a large change. A typed FM or BPSK measurement more than 150 Hz from
the checked intercept now triggers an early trial on another dial.
The same independent audio movement and RF checks apply. In the
shifted diagnostic replay, days 37 through 41 then supplied 532
in-filter ISS observations. The day 42 check missed by only 0.51 Hz.
The ordinary schedule still used its own validated trajectory.

The final **two runs each met both margins on 72 of 72 checks**.
Each used one temporary ISS estimate. The table shows the original
dropout pattern. The shifted repeat had worst ISS errors of 0.391 s
and 20.18 Hz, and worst rise error across the fleet of 2.817 s on JO-97.
These repeats share the same orbital history. They test sensitivity to
when the radio listens, with no claim of independent flight trials.
The test now enforces 15 seconds and 250 Hz for every check, including
the ISS.

**Audio controls.** The fleet scores start from synthetic detections.
Separately, `test_satellite_detector` used 24 seconds of generated USB
audio at 14 dB desired signal to noise before fading, with a fixed
interferer at 1,700 or 1,423.375 Hz and a four-second 20 dB fade.
Both directions of frequency motion and two interference levels gave
eight usable centers on each side of the fade and one in the central
interval. Worst reported errors across those trials were 11.91 Hz for
pulse-shaped BPSK and 1.83 Hz for narrow FM. A weaker phase-coherence
check had allowed a BPSK error over 200 Hz during a fade. The FM test
also accepts a −180 Hz/s modulated signal while rejecting a plain
sweep and an abrupt frequency change.

In `test_satellite_passive`, six 1.05-second FM audio bursts six seconds
apart steered a subsequent visit to a simulated SO-50 pass displaced
by 1,000 seconds on 90-day-old elements. This exercises the detector,
receiver dial and search hint through gaps. The single arc did not
produce a checked or saved orbit. Actual filter response, competition
for radio time, unmodeled interference and long transmitter outages
remain limits on unattended operation.
