# ISS packet forecasts without updates

31 December 2026 UTC. Both ARISS packet frequencies share one orbit.
At the same radial speed error, 437.825 MHz costs about three times as
many hertz as 145.825 MHz. A useful window on one band can be impossible
on the other. No geometric test establishes which service, if any, is on.

## Evidence and reproduction

Run `./build.sh test tunnel`, then `build/dev/test_tunnel_offline` for
the numeric tables. The [native replay](../../../tests/test_tunnel_offline.cpp)
uses all 77 ISS entries in the [fixed archive](measurements/forecast-aging.tle).
The [archive provenance](forecast-aging.md#reproduce-the-comparison)
covers weekly AMSAT data for 2020 and sampled ETH Zurich data for 2023–24.
The last ISS entry is 19 February 2024. These test inputs cannot establish
the accuracy of a current prediction.

Pair an older publication with the first later one within 0.75 day of
the requested age. Freeze the older publication alone through the normal
import path. Only the scorer sees the later one. The periods are reported
separately, but both informed the engineering choice. Pairs overlap and
reuse elements. The later orbit is a second estimate with its own errors.
These are consistency checks, with no live radio, traffic, or inferred
activation. The two bands are alternative uses of each pair.

At the later epoch compare WGS-84 Earth-fixed positions and
[align orbital phase](../../../tests/orbit_residual.hpp) over half a
revolution either side of nominal. Hold Earth rotation at the observation
time. Measure the remaining three-dimensional separation and the difference
between centered one-second velocities. Large shifts can be ambiguous
modulo one revolution. Quantiles below use sorted index floor(p × (n − 1)).

| Age | Pairs | Separation median / p90, km | Absolute shift median / p90, s | Max aligned km for shifts ≤180 s |
|---:|---:|---:|---:|---:|
| 7 d | 73 | 42.8 / 804.6 | 5.6 / 105.0 | 5.18 |
| 14 d | 69 | 273.0 / 2,376.4 | 35.6 / 311.5 | 4.29 |
| 21 d | 67 | 1,046.9 / 4,126.0 | 136.8 / 547.2 | 6.43 |
| 28 d | 64 | 1,337.7 / 5,838.1 | 174.8 / 788.2 | 161.12 |

At 14 days one phase difference reached 2,578 seconds. At 27.81 days
a shift of only −107 seconds left a **161 km** residual. Timing alone
cannot recover all stale predictions. The pairs do not identify the cause
of each excursion. [NASA's trajectory information](https://www.nasa.gov/spot-the-station/)
accounts for upcoming maneuvers separately. An old element set carries
no such plan. Refresh it after a reboost or avoidance maneuver.

## Planning envelope

[Mission](../../../src/tunnel/mission.cpp) admits the forward arc for
published ISS elements with 15.45–15.55 revolutions/day, inclination
51.6–51.7°, eccentricity ≤0.001, absolute BSTAR ≤0.0012 and absolute TLE
half-ndot ≤0.0007. These are rounded operating limits around the ordinary
archived and compiled orbits. Negative values occur in this series. The
extreme −0.0050811 BSTAR publication stays outside this regime. The
[SONATE-2 regime](sonate-aging.md#planning-envelope) has its own bounds.
Each Tunnel relay must have a spacecraft profile. Other reference beacons
cannot inherit the arc merely by resembling one of these orbits.

* Keep the ISS maintenance curvature at 1 km/day². Retain the whole
  1 + d² km sphere through 100 km, about 9.95 days. Keep any larger
  publication disagreement as a full spatial allowance at every age.
* Beyond that threshold use the union of the 100 km or larger sphere
  and the same timing stress as the other low orbit packet relay,
  ±(1 + 2.5 d²) / 7.5 s. Keep 1 + 0.5 d km and 2 + 0.5 d m/s of residual
  error along the whole arc. The [geometry check](../../../src/gui/tunnel/coverage.cpp)
  encloses four-second phase cells independently of its two-second pass
  sampling. It tests both sites, the 5° floor and each leg's own frequency
  budget. At 14 days the modeled timing range is ±65.47 s. Just 39 of
  69 pairs qualified and fell inside it at their exact comparison ages.
  Their maximum aligned errors were 3.88 km and 3.51 m/s. At 21 days
  34 of 67 were inside, with maxima 6.43 km and 5.12 m/s.
* Reducing the timing coefficient in proportion to maintenance curvature
  would give only ±34.52 s at 14 days, below the median shift, and extend
  the arc into the large 28-day residual. Keep the stronger timing stress.
  Beyond ±180 s, about 23.23 days, restore the entire growing distance
  as a sphere. An unsupported orbit or a backward forecast uses the
  ordinary spatial estimate. Checked fits, correction expiry, observed
  contradictions, receive hints and probe authorization remain independent.
  No propagation result renews its own epoch.

## What the operator could schedule

At 30.5052° N, 97.8203° W, 240 m, use the same site on both ends,
five miles of radius, ±0.5 ppm, an unsigned five-byte page and no
observations or corrections. Ask `offer_pass` for the first complete
train in the 24 hours centered on each requested age. Compare the whole
train against the later orbit at one-second intervals and both ends,
including site, oscillator, dial rounding and hold allowances. A single
visibility or RF miss fails the comparison. This samples the schedule,
without predicting packet demodulation, fading or successful relay use.

| Cohort | Age | Pairs | VHF Auto | VHF 1× FM-D | UHF Auto | UHF 1× FM-D |
|---|---:|---:|---:|---:|---:|---:|
| 2020 | 7 d | 52 | 37/49 | 44/52 | 0/0 | 41/52 |
| 2023–24 | 7 d | 21 | 7/17 | 16/21 | 0/0 | 10/21 |
| 2020 | 14 d | 50 | 0/0 | 35/50 | 0/0 | 6/9 |
| 2023–24 | 14 d | 19 | 0/0 | 8/19 | 0/0 | 1/2 |
| Both | 21 d | 67 | 0/0 | 0/0 | 0/0 | 0/0 |
| Both | 28 d | 64 | 0/0 | 0/0 | 0/0 | 0/0 |

Cells give consistent trains / offers. Zero offers means the planner
found no complete window. Auto uses the ordinary ±450 Hz sideband
receiver even with wide IF. FM-D uses ±1,500 Hz on both legs and can send
a shorter train. The SONATE-2 displaced field search cannot recover an
ordinary ISS stripe. A faster rate also requires a stronger link.

With the same scorer and the spherical ISS model from `fd2ce596`, the
two-week FM-D comparison gave 34/50 and 7/19 on VHF, 0/1 and 0/0 on UHF.
The directional model therefore recovered two more consistent first
offers on VHF and seven on UHF in aggregate. It also produced four
inconsistent UHF offers, up from one. The other sampled ages were
unchanged. This is a conditional opportunity, not a reliable two-week
lifetime. With the compiled 25 December 2026 ISS orbit the same site
gained a UHF offer in the day-13 search. The day-10 UHF search had
two fitting passes instead of four. Day 16 on VHF had one instead of
two. Stronger timing stress can rule out a formerly plausible pass.

## Practice

The [host](../../../src/virtual_radio/satellite.cpp) keeps one
unpublished ISS path for both RF services. An initial phase offset and
a bounded BSTAR perturbation target 100 km at five days. The compiled
orbit gave 195.54 km at seven days and 780.64 km at fourteen, between
the archive median and p90 at each age. These are stress choices, not
estimates of typical drag. A smooth offset does not recreate a discrete
burn or cover the extreme tail. The planner and receiver cannot see it.
The [flight check](../../../tests/test_virtual_satellite.cpp) compares
separation and continuity. The [packet scene](../../../tests/test_virtual_scene.cpp)
checks a real Bell 202 waveform against independent virtual uplink
capture on both frequencies. Physical radio operation is untested.
