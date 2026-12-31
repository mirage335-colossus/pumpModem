# SONATE-2 without observations or new elements

31 December 2026 UTC. A frozen orbit sometimes still places an entire short
Satellite Tunnel page correctly ten days later. The evidence does **not**
support a dependable ten-day service or a two-week schedule. In the lower,
later orbit, ten of the seventeen ten-day complete plans failed even the
minimum field count when audited against later publications. **Prefer fresh
elements.** The [operating guide](../../../docs/satellite-tunnel.md#prediction-confidence)
describes the limits shown to the operator.

## Reproduction and data separation

Run `./build.sh test tunnel` and then `build/dev/test_tunnel_offline` for the
numeric tables. The [native study](../../../tests/test_tunnel_offline.cpp)
uses [806 archived public element sets](measurements/sonate-aging.md).
The archives are test inputs only. No recording, new observation, clock
correction, checked orbit or newer publication enters the planner during
a trial. A later TLE supplies a separate SGP4 consistency comparison.
[CelesTrak discusses the distinction from actual accuracy](https://celestrak.org/columns/v04n05/index.php).
Epoch separation is measured from the elements, so time already elapsed
when the operator starts offline has to be deducted.

For each older TLE use the closest later epoch to 3, 7, 10, 13, 14, 21, 30
or 45 days within ±18 hours, within the same set. For the costlier pass
replay take the first matched parent in each three-day UTC bucket since
the Unix epoch. The fixed ground site is 30.5052° N, 97.8203° W at 240 m.
Score all nominal peaks in the day centered on the requested age.
The forecast day and station depend only on the parent and test design.
The later epoch can differ from a scored peak by up to 30 hours.
Pairs, atmospheric conditions and passes overlap. These counts are
descriptive, with no assumption of independent trials.

* Development used September–December 2025 and May–August 2026.
  Sampling began with 210 SatNOGS publications and was augmented by
  SatChecker in August.
* September–December 2026 was withheld until the first model was fixed.
  Its first-week regression led to retaining the full 100 km sphere.
  Results after that change on these dates are a replay, not a second
  independent validation.
* The separate January–April 2026 archive was retrieved after the
  100 km decision. It provides a separate higher-orbit control for that
  model. The additional day-thirteen comparison and expansion to the
  receiver phase limit used all three periods. None of the three periods
  is a new holdout for those later design decisions.

## What an older orbit gets wrong

The [alignment calculation](../../../tests/sonate_residual.hpp) compares
Earth-fixed WGS-84 positions at the later epoch. It minimizes separation
over a half-period on each side of the raw prediction, retaining Earth
rotation at the true UTC. It measures the full residual after alignment
and compares the two Earth-fixed velocities by centered one-second
differences. The optimum is available only to the scorer. At long ages
even a wrapped phase can be ambiguous. A small aligned residual does not
mean the correct revolution or timing is known.

| Age | Development pairs | Median / p90 km | Sep–Dec pairs | Median / p90 km | Sep–Dec max aligned km / m/s | Winter pairs | Median / p90 km |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 3 d | 237 | 12.8 / 39.0 | 215 | 22.0 / 70.2 | 0.67 / 0.58 | 290 | 14.6 / 39.1 |
| 7 d | 209 | 75.8 / 249 | 216 | 158 / 470 | 1.83 / 1.24 | 279 | 99.2 / 248 |
| 10 d | 177 | 197 / 543 | 203 | 354 / 994 | 2.40 / 1.54 | 275 | 240 / 563 |
| 13 d | 187 | 357 / 952 | 201 | 700 / 2,074 | 3.37 / 2.19 | 269 | 426 / 1,056 |
| 14 d | 162 | 447 / 1,090 | 197 | 854 / 2,475 | 3.78 / 2.49 | 265 | 486 / 1,264 |
| 21 d | 166 | 1,014 / 2,582 | 181 | 2,165 / 5,504 | 5.83 / 3.71 | 254 | 1,155 / 3,012 |
| 30 d | 134 | 2,245 / 5,183 | 167 | 3,937 / 9,061 | 9.00 / 5.71 | 229 | 2,090 / 5,358 |
| 45 d | 121 | 4,466 / 10,375 | 137 | 9,022 / 13,217 | 297 / 343 | 197 | 4,623 / 11,113 |

Only 72 of 203 September–December ten-day alignments were within the
trial timing allowance. Unpredictable drag can dominate the timing even
when the full residual after alignment is small. See also
[NOAA on satellite drag](https://www.spaceweather.gov/impacts/satellite-drag).
No independent evidence supports assigning 10% of total error to the
other directions, or treating the resulting window as certain.

### Alternatives tested

Using the first 210 records, replacing only the parent's BSTAR with its
trailing 7, 14 or 28 day median worsened median separation in **all four**
near-term bands. This diagnostic used all ordered pairs within each band,
rather than nearest pairs. At ten days (222 pairs) the raw median of
175 km rose to 243, 267 and 225 km. At fourteen days (197 pairs) 377 km
rose to 466, 531 and 436 km. The 28-day alternative did reduce the 14-day
90th percentile from 1,218 to 982 km. Retain raw SGP4 for now. Consider
a different fit if it improves complete windows on new time intervals
without hiding marginal passes or losing useful earlier coverage.
[Levit and Marshall](https://arxiv.org/abs/1002.2277) used a different
propagator and higher objects. Their accuracy gains cannot be assumed here.

With a directional arc at 1.9 km/day² and little remaining spatial guard,
the development trial gave 58 fully consistent plans among 95 offers
at ten days and 13 among 18 at fourteen days. That narrower timing range
missed more observed errors. Increasing the timing curvature to 2.5 and keeping a 50 km sphere
gave 48 of 68. On first inspection of the later interval that version
gave 10 of 22 at ten days but reduced seven-day fully consistent windows
from 45 to 38. The final design keeps the full 100 km scenario through
the initial week and as a floor thereafter. In the seven-day band some
peaks already lie beyond that boundary. The later comparison still gives
42 instead of 45, with 26 instead of 27 inconsistent offers. These losses
matter even though more late opportunities are available. The coefficients
are engineering choices with observed counterexamples, not fitted
confidence quantiles.

An intermediate limit restored the full sphere at 400 km of timing
equivalent, about day 12.63. At thirteen days it allowed only four
consistent complete windows out of five in development and one out of
two in winter. A matched replay with the same timing curvature, spatial
floor and RF limits, extending the arc to 1,300 km, recovered five and
three additional consistent complete windows respectively. It also
recovered some partial windows at fourteen days, without a complete
five-byte page. The planner now uses the existing ±180 s local packet
acquisition range. The limiting conditions for a complete page in this
sample arise well before that search limit.

## Planning envelope

[Mission](../../../src/tunnel/mission.cpp) keeps one unmodified GP for
tuning, map and pass prediction. Only forward, published NORAD 59112
trajectories are eligible, with 15.39–15.83 revolutions/day, inclination
97.5–97.6°, eccentricity at most 0.002, positive BSTAR at most 0.0012 and
positive TLE half-ndot at most 0.0015. No local correction, checked orbit
or contradiction qualifies for this extension. Ordinary model handoffs,
rejections, probe validity and observation lifetimes stay independent.

At age *d* days, keep the original sphere through 1 + 1.9 d² = 100 km.
Beyond this threshold use the union of two scenarios.

* At nominal position keep at least 100 km in **every direction** and
  all of 1 km plus recent publication disagreement in km/day times *d*,
  with the usual angular-velocity allowance.
* Propagate both ways by (1 + 2.5 d²) / 7.5 seconds, holding the observer
  at the actual UTC. Keep an additional 1 + 0.5 d km and 2 + 0.5 d m/s
  around the entire arc. At ten days these allowances exceed the observed
  aligned residuals in all three samples. The timing allowance can still
  be exceeded. Beyond ±180 s (1,350 km, about 23.23 days) use the
  larger full sphere again. An orbit outside the local phase search
  cannot gain credit from truncating its timing uncertainty to that range.

[Coverage](../../../src/gui/tunnel/coverage.cpp) partitions each direction
into cells of at most four seconds. For each midpoint, add 8 km/s times
the half-width to the residual position and 12 m/s² times the half-width
to the residual velocity. These local motion budgets cover the near-circular
260–560 km scenario. Shifted samples outside it fail closed. At most 90
shifted evaluations per site are needed. A failing scheduling sample
can stop early. A coverage report retains the extrema. The nominal station and a
coincident destination with the same radius share geometry. The separate
two-second schedule grid remains a sampling assumption. No mathematical
guarantee against brief excursions between grid points is claimed.

## Complete page results

Use five miles of site uncertainty on both legs, ±0.5 ppm RF, the
controlled IF with processing headroom, 5° minimum elevation and a
five-byte planning class requiring 58 distinct four-second positions.
Run the actual single-pass candidate through scheduling and preparation.
For the independent audit sample each second including both ends of every
offered position with the later orbit. Include site uncertainty, oscillator,
dial holds and both frequency limits. "Entire" requires every offered
position. "Enough" requires at least 58 eligible positions and includes
the entire-window subset. No fade, activation, orbital correction or
actual bit recovery is credited. Multiple dates can refer to the same
disturbance. No successful communication is inferred.

| Set | Age | Nominal passes | Complete offers | Entire | Enough | Partial offers |
|---|---:|---:|---:|---:|---:|---:|
| Development | 3 d | 224 | 180 | 180 | 180 | 37 |
| Development | 7 d | 199 | 140 | 131 | 140 | 29 |
| Development | 10 d | 180 | 56 | 41 | 43 | 92 |
| Development | 13 d | 198 | 16 | 9 | 9 | 143 |
| Development | 14 d | 174 | 0 | 0 | 0 | 144 |
| September–December | 3 d | 120 | 90 | 90 | 90 | 25 |
| September–December | 7 d | 113 | 68 | 42 | 52 | 16 |
| September–December | 10 d | 106 | 17 | 7 | 7 | 63 |
| September–December | 13 d | 104 | 0 | 0 | 0 | 77 |
| September–December | 14 d | 115 | 0 | 0 | 0 | 69 |
| Winter control | 3 d | 128 | 101 | 101 | 101 | 22 |
| Winter control | 7 d | 121 | 83 | 72 | 83 | 16 |
| Winter control | 10 d | 120 | 42 | 30 | 31 | 55 |
| Winter control | 13 d | 110 | 7 | 4 | 4 | 83 |
| Winter control | 14 d | 121 | 0 | 0 | 0 | 96 |

At fourteen days the complete **partial interval** still agreed in
91 of 144 development offers, 23 of 69 September–December offers and
54 of 96 winter offers. In September–December only 153 of the 398
individual positions in those offers were in bounds. Combining partial
intervals across passes needs separate approval and enough distinct
coordinates. These counts give no evidence of multi-pass recovery.

No complete or partial window was offered at 21, 30 or 45 days in
these samples. With the same replay on revision `822a5015`, ten-day
full-window agreement was 17 of 26 development offers and zero offers
in September–December. The earlier revision did not run the winter
control. It offered 72 at seven days in September–December.

For a worked example, freeze the 13 September 2026 09:52:26 UTC TLE.
At 10:41:50–10:47:06 UTC on 23 September the planner found 79 positions.
The 27.53° peak gave a predicted lower elevation of 5.017° over the
chosen interval. The phase allowance was ±33.72 s, uplink 1,440 Hz and
downlink 1,383 Hz. All 79 passed the later-publication audit.

A separate fixture freezes the 28 December 2026 17:26:16 UTC GP.
Its last complete 58-position-class opportunity in the 15-day IF survey
opened at 10:43:38 UTC on 5 January. The 8 January 11:33:10 UTC pass
provided only 56 positions, still enough for a smaller class, with no
repair surplus for that class. This is a conditional planning example.
The dated GP alone has no later orbital audit for those January passes.
