# Estimating an orbit without a transponder catalog entry

**24 December 2026 · Single-site numerical and PCM experiments**

The operational question is whether an observer can plan a later listening
window from a group of moving signals. A name, a callsign, and an uplink
frequency are unnecessary for this narrower question. They also cannot be
deduced uniquely from a successful Doppler fit. See the
[operating procedure](../../../docs/satellite-recovery.md#search-without-a-catalog-entry)
and the [original short-track experiment](multisite-discovery.md).

## Evidence and model

[Richmond and colleagues, AMOS 2019, pp. 2 and 7](https://amostech.com/TechnicalPapers/2019/Space-Situational-Awareness/Richmond.pdf)
describe starting with an estimated carrier when processing Doppler
observations and refining the frequency. [Deng, Qin and Zhang, Remote
Sensing 16, 912 (2024)](https://www.mdpi.com/2072-4292/16/5/912)
study single-station, multi-pass LEO determination for opportunistic
positioning. Their section 3.2.1 uses design values of the Iridium
semi-major axis, eccentricity and inclination to narrow the initial
search. That precedent has stronger prior information than this
uncatalogued experiment.
A burst relayed from an unknown moving uplink can violate a stable
spacecraft-transmitter model even if its FT check passes.

For a stationary observer at known coordinates, the implemented model is

    received tone zero(t) ≈ F × (1 − range_rate(t) / c)

where positive range rate means recession. F is an effective constant
over the training passes, so a constant receiver or transmitter bias
can enter F. The spacecraft motion and one common frequency offset are
fitted jointly. An uncompensated uplink adds another range-rate term
whose scale and sign depend on its carrier and transponder translation.
One station, a random unknown uplink and one returned CQ do not fix
both range rates and the orbit. A changing oscillator or a receiver in
motion can create similar residuals. Retain the original observations
and seek another geometry when possible.

## From audio to a local forecast

* The native [discovery loop](../../../src/gui/recovery/run.cpp) visits
  15 s USB recordings. At least half the receive visits sweep blindly.
  Remaining visits can use a short track or a propagated orbit. There is
  no catalog orbit in the estimator input. The paired receiver and UTC
  clock must remain stable. The same receiver, site and interval can
  resume the in-memory fit across stops.
* For real 8 ksample/s PCM, alternating the sign of successive samples
  reflects positive audio frequency f to 4000 − f Hz. A second independent
  receiver uses this transform and a reflected dial reference fixed
  across retunes. Reflecting both endpoints and restoring the drift
  sign returns physical RF. Ascending and descending tone sets keep
  separate fragment histories, paths and fits. A descending tone set
  alone cannot distinguish an inverting relay from an LSB transmitter.
* The [fit](../../../src/gui/recovery/discovery_fit.cpp) needs checked
  single-burst detections with measured descending RF motion of at least
  0.8 Hz/s. Joined fragments can steer listening but cannot validate
  themselves. The bounded bank admits 128 readings per mode and tone
  order. It extracts up to four separate curves per group, requiring at
  least four distinct slots over 40 s, measurable excursion and consistency
  of frequency and slope. A straight flyby approximation at trial speeds
  of 6–8 km/s helps separate paths and estimate F. It never supplies a
  map position.
* The [SGP4 fitting stage](../../../src/gui/recovery/initial.cpp) tests
  orbital orientation, phase, mean motion and eccentricity. It starts
  after at least four arcs spanning six hours, with at least 20 minutes
  between arcs. Up to 12 families and 12 arcs each are retained, with a
  42-day observation history. Bounds include 11.5–16.35 revolutions per
  day, eccentricity ≤0.06, perigee ≥130 km and reference 10 MHz–1 GHz.
  These engineering choices exclude many possible orbits. The RF search
  itself can range beyond the fit.
* Provisional fits require training RMS ≤35 Hz. A new arc must match the
  frozen orbit and frequency above the horizon to within 100 Hz at
  **every** retained slot. Competing fits are compared at three epochs
  around one revolution. A difference exceeding 1° in latitude or wrapped
  longitude, or 50 km in altitude, withholds checked status. These are
  rejection tests, not statistical confidence bounds. The search can miss
  an alternate minimum. The map stays provisional when an ambiguity is
  detected. A provisional fit can be retired after a failing check.
  Once checked, an incompatible curve can start another family.
  Silence alone does not disprove an orbit.
* **Save predictions** records only checked live fits, separately from
  the named catalog. The [local record](../../../src/gui/recovery/discovery_store.cpp)
  contains numeric SGP4 mean elements, UTC epoch, site, estimated RF, FT
  mode and tone order, and validation statistics. Each new record has a
  fresh timestamped filename. The latest usable verification for each
  local ID wins. Both epoch and last check expire after 28 days. That
  is a retention limit, not a claim of 28-day prediction accuracy.
  No verified identity, new NORAD allocation or portable official TLE is
  implied.

## Controlled tests and limits

Run the native `gui_recovery_discovery`, `gui_recovery_map`,
`gui_recovery_store`, `gui_recovery_search` and `gui_recovery_radio`
tests. The [synthetic source](../../../src/gui/recovery/discovery_sim.cpp)
uses a hidden near-polar orbit of 15.18 rev/day, a stationary Cedar Park
receiver, 145.820–145.830 MHz and two different uplink sites. One site
compensates the uplink, another retains 65% of its simplified uplink
range-rate contribution. A direct signal repeats the same CQ. Only the
generator and test oracle know the true orbit. The generator selects
up to eight visible intervals in ten simulated days and skips the time
between them. It assumes strong repeatable traffic and clocks, synthetic
noise and the same propagation model for generation and estimation.
This measures conditional recovery and forecast error. It does not
measure how long an uncontrolled blind search takes or its probability
of success.

In the initial ascending-tone control, 212 visits produced two separate
fits from the same hidden orbit. Four training arcs preceded the test
pass. The following peak used the first subsequent pass above 10°.
Times below are differences from synthetic truth, not clock precision.

| Signal | F fitted, Hz | Training RMS, Hz | Later slots | Largest residual, Hz | Following peak error, s |
|---|---:|---:|---:|---:|---:|
| FT4 | 145826550.1 | 0.6 | 27 | 2.4 | 0.0155 |
| FT8 | 145825699.9 | 0.2 | 22 | 3.0 | 0.0890 |

The mixed-tone regression reverses FT8 at the signal generator and
leaves FT4 unchanged. The first attempt stopped at the FT4 check
after five passes, leaving the FT8 fit provisional because one curved
segment had formed a separate family. Continuing to the next observation
window supplied an independent check for FT8. In 253 visits the FT4
fit had 62 later slots (worst 2.8 Hz), the FT8 fit had 18 (worst 3.8 Hz).
The following peak errors were 0.020 s and 0.134 s, respectively.
The test requires each error below ten seconds and a saved/reloaded
forecast within 0.01 s of its in-memory prediction. It writes only to
an isolated temporary directory. The GUI blocks simulation saves.

Matching one peak does not establish the mapped ground track. Starting
at that future peak, the test propagates the orbit given to the map at
24 equally spaced times over one true revolution and compares its
subpoint and altitude with the generator. The largest sampled surface
separation (6,371 km spherical radius) was 0.47 km for FT4 and 3.94 km
for reversed FT8. Both met the regression limits of 100 km horizontal
and 50 km vertical at every sample. These limits test this one geometry.
Unknown receiver position, oscillator changes, drag, maneuvers or long
intervals between observations can all make the real errors larger.

A provisional solution for the partly corrected second path failed the
later-pass test. The stationary copy did not become a checked orbit.
A separate numerical counterexample gave the same CQ an extra path
250 Hz away with roughly twice the observations. Letting the most
populous curve claim the passage first lost the verified track after
two conflicts. Ranking disjoint curves by agreement with the frozen
prediction first retained the nine correct slots on each of five passes.
A stricter trial then removed the original source for two passes. The
old fallback to the nearest rest frequency could wrongly discard the
original orbit in that gap. The revised rule lets the rival establish
its own fit and checks the returning original against its earlier orbit.
Unresolved coincidences remain possible. Multiple signal IDs may refer
to one spacecraft, and matching payloads provide no vote for identity.

## Following up a candidate

For checked live fits, Predictions lists local catalog orbits within
200 km at all eight simultaneous samples spaced around one revolution.
This uses 3-D separation from range, azimuth and elevation in the same
observer frame. The comparison excludes catalog epochs more than 14 days
from the last successful check. It also flags whether the measured RF
falls inside each nominal linear downlink. The distance and age cutoffs
are filters for review. Co-orbiting spacecraft, drag and changed hardware
can defeat identification. Comparison results never feed the estimator
or the transmit controls.

Use a new pass to compare the entire predicted frequency curve, timing
and visibility, ideally from another site. Compare propagated tracks at
several times with independently supplied orbital elements. Similar
periods or a single crossing are poor identifiers. Preserve separate
hypotheses for a beacon, direct transmission, reflection and active
relay until the observations discriminate them. To test translation
or inversion, compare separately logged, authorized transmissions and
independent reception at several frequencies and times. An unknown
response path cannot be inferred from transmit power or PTT status.

The operator can independently schedule occasional single FT4 CQs in a
bounded TX interval. The software never chooses probes from received
data. A simplex radio misses its own immediate return. Simulation
exercises airtime and missed receive intervals, without fabricating
a successful echo. The USB tests use a fake radio and audio device.
They provide no live RF or link-budget measurement.

## Standard TLE export

The [Recovery export page](../../../docs/satellite-recovery.md#export-a-recovered-orbit)
uses the fitted **SGP4 mean elements at their fitted epoch**. The model
already supplies mean motion in revolutions per day, so the exporter
does not reconstruct it from the perturbed orbital period. Epoch rounding
uses 10⁻⁸ day ticks (864 µs) with midnight carry. The angles have four
decimal places, eccentricity seven and mean motion eight. The serializer
checks both 69-character records. See CelesTrak's
[field layout](https://celestrak.org/NORAD/documentation/tle-fmt.php)
and [epoch, designator and checksum conventions](https://celestrak.org/columns/v04n03/).

The fit has no measured drag or revolution count. The export uses zero
for BSTAR, both motion derivatives and revolution count, element set
number 1 and a blank international designator. The numeric field is a
local placeholder chosen for interoperability, never evidence of an
official assignment. The conventional two-digit epoch covers 1957–2056.
Data Pump keeps the internal orbit at full precision. Local phase, receiver
bias, transponder operating modes and frequency offsets are outside the
element set. Do not use an exported file to infer those quantities.

### Interchange test

The 2026-12-25 native `gui_recovery_discovery` regression reused the
mixed-tone simulation above. Each later-checked fit was exported,
parsed back and propagated from the end of the simulation for 24 hours at
the original Cedar Park site. Both versions used the same 10° elevation
cutoff. For each pair of predictions we compared rise, peak and set, and
sampled range rate every five seconds while visible. The Doppler column
uses 435 MHz to expose small changes in range rate. It is a calculated
comparison frequency, not the simulated downlink frequency.

| Recovered fit | Matched passes | Largest time change from rounding | Largest Doppler change from rounding | First future peak error of full fit versus simulated truth |
|---|---:|---:|---:|---:|
| FT4 | 3 | 0.000865 s | 0.0307 Hz | 0.0204 s |
| Reversed FT8 | 3 | 0.00695 s | 0.1031 Hz | 0.1337 s |

The two pairs of lines also passed a separate Python sgp4 2.25
`verify_checksum` and strict `twoline2rv` parse. The package's WGS-72
Satrec propagated both without errors at 0, 15, 60, 360, 720 and 1440 minutes
from epoch. This was an external test only. The application uses the native
implementation offline. A separate storage test compares the exact saved
bytes with the preview and checks that exporting leaves both the local
discovery store and operational predictions alone.

These comparisons exercise two fits of the **same synthetic orbit**.
Rounding was small on these particular passes. This is not a field estimate
of Doppler error, a timing guarantee for a grazing pass, an identification
test, or an acceptance test of a specific third-party modem. A common
clock bias or a plausible but incorrect path can survive a single-station
fit. Independent later passes and, where possible, a second receiving
site remain valuable.
