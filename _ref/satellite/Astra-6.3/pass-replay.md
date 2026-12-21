# Satellite pass replay, evidence and remaining limits

**Spacecraft condition update.** The [illumination, supply, sharing and drift study](spacecraft-health.md) describes the Variable simulation default. Earlier fixed-gain examples and duty cycles are retained under their original assumptions. Simulated hardware condition is independent of TLE age and is never a live service prediction.

**Later comparison.** See [the revised regional sweep](region-replay-update.md) for the current Listen only dwell, whole-burst counters, paired pass measurements and CPU timings. The original scenarios below remain useful comparisons.

20 December 2026 · Implementation study, native desktop build. These checks
use compiled orbital elements and generated audio. They do not estimate a
real station's probability of making a contact. The source of a synthetic
pass is the model described here. No live station was observed for these tests.

Read the [operating guide](../../../docs/matrix-satellite.md) for the controls.
This record updates the implementation described in the
[earlier regional replay](regional-simulation.md). The earlier failures,
sampling assumptions and citations remain useful for comparison.

## What changed and what would falsify it

The former Satellite send action could run the ordinary Matrix test
immediately. Its inputs included a wall-clock launch and a ground-link
declaration. The displayed 69.8 dB margin and unchanged rate could therefore
survive a change of elevation or even absence of a pass. The former
diagnostic example had sparse bursts. The combination of the one-radio
schedule, aging elements, oscillator and site errors, uplink motion, fading,
short detector history and the strength of the chosen pass matters more
than the nominal availability of a transmitted frame.

The revised design separates three observables.

1. A forecast is a statement about the loaded orbit, sites and time. It
   supplies neither radio evidence nor a successful receipt.
2. Passive evidence requires a spectral track or a demodulated message in a
   particular receiving window. Its grid can be wrong. Neither traffic power
   nor a relayed FT message is treated as a direct beacon for orbit fitting.
3. A Matrix simulation needs a forecast window for the whole composed train,
   then the independent waveform receiver must score what survived. A missed
   signal or a missing terminal observation cannot be repaired by a favorable
   pass prediction.

A negative test for each distinction is more informative than an isolated
screenshot. Move the remote station outside the footprint, remove all useful
RF while leaving the predicted pass in place, then try a strong input whose
payload is text containing a grid-like substring. None should create the
corresponding successful contact or reported location.

## From reports to a receiver test

The [LEO sample](leo-spot-sampling.md) examines 24 activity groups on
RS-44 and JO-97, individual pass summaries and stations with partially
documented antennas. The [GEO sample](spot-sampling.md) separates QO-100
skimmer observations, contacts and self-monitoring. Activity groups span
many observers. Reports are conditional on decoding and uploading. Shared
receivers, beam steering and an unknown listening duty factor can all bias
them. In particular, a stronger median near the horizon can arise when
only the strongest stations remain. A report without a credible antenna
record cannot be assigned to an omnidirectional receiver by signal level.

Use the [spacecraft-output check](spot-power-check.md) before fitting a
level distribution. Keep the calibration class, uncertainty interval and
reasons for any exclusion. In the cited RS-44 geometry the raw three-carrier
example exceeds the assumed 5 W, yet an alternative receive gain or report
uncertainty brings it under the cap. No automatic live veto follows from
the calculation. The simulator does not import contact records or assign
their signals to actual people.

The [audio generator](../../../src/gui/satellite_traffic.cpp) emits quiet,
sparse, regular and busy illustrative intervals on a deterministic eight-hour
cycle. The cycle and offsets support matched experiments. They are not an
inferred diurnal schedule. Sparse means short CW activity. Regular digital
intervals stagger calls on legal 7.5 s and 15 s frame grids within two minutes.
Busy LEO intervals add a second caller on a separate frequency in alternating
two-minute windows. Even that understates some reported clusters. AO-73 has
more quiet intervals and its FT4 case has substantially less evidence.
Occasional RS-44 FT8 is an exercise, with no claim of a measured fraction.
AO-7 alternates A/B in illustrative 90-minute blocks. TO-108 uses a two-second
on interval every seven seconds. Both require independent verification on air.
The underlying live hardware does not receive these assumed schedules.

Three illustrative transmitters are offset in latitude and longitude from
the receiving site by (−2.5°, −4°), (+1.5°, −2.5°) and (+4°, +5.5°).
These sites can be offshore. They are synthetic local examples rather than
a population map. Each transmitter's geometry, independent frequency track
and four-character Maidenhead locator refer to the same location. Uplink
compensation fractions are 0.999, 0.998 and 0.94. Voice and CW use different
corrections. An interfering carrier can be unrelated to the relay.

**Later update.** The [Cedar Park study](cedar-park-reception.md#signal-level-assumptions)
replaces the fixed-drive calculation below for two digital callers on RS-44,
JO-97 and AO-73. The earlier calculation and results remain here for comparison.
The third caller, analog examples and GEO model retain their earlier levels.

The initial sinusoidal peak is 0.02671 against 0.06 RMS noise over 4000 Hz,
about −8 dB in 2500 Hz before geometry. The three relative amplitude factors
are 1, 1.5 and 0.8. Multiply by

- an attenuating uplink range factor capped at unity, with reference ranges
  of 1500 km for RS-44, 1000 km for other LEO and 40,000 km for GEO,
- a downlink amplitude factor of reference range divided by slant range,
  clipped to 0.05–2, using 1000 km for LEO or 40,000 km for GEO,
- the square root of the larger of 0.04 and sine of local elevation while
  the path is visible, and
- ten raised to (receiving gain in dBi minus reference gain) divided by 20.
  The reference is 0 dBi for LEO and 31.3 dBi for GEO. The latter represents
  an assumed 45 cm dish with 55% efficiency at 10.49 GHz.

The resulting peak A is reduced to A / sqrt(1 + (A/0.377)²) before fading.
This models a finite relay signal-to-noise ratio. Changing antenna gain
does not grant unlimited separation from forwarded noise. These choices
do not implement measured per-spacecraft AGC, intermodulation, patterns,
or a calibrated power allocation across every simultaneous caller.
The [power study](traffic-power.md) explains why narrow-bin detector power
above a median is different from a decoded signal report in 2500 Hz.
Use the latter only where its convention and receiver are known.

### Matched LEO replays

Use the built-in December 2026 elements, station 30.2672° N, 97.7431° W at
0 m, radius 5 mi, all modes enabled, Auto, Listen only, and 0 dBi. Construct
a fresh SurveyScene for each UTC start below. Step it 600 times at 125 ms
per step. The earlier baseline and revised scene were compared with the
ordinary detector. A repeated power hit on one continuous carrier is
counted again. A grid appears once even after repeated decodes.

| Unix start | Initial relay | Earlier FT / power | Revised FT4 / power | Different grids |
|---|---|---:|---:|---:|
| 1797778980 | RS-44 | 0 / 0 | 4 / 19 | 2 |
| 1797738990 | JO-97 | 0 / 12 | 4 / 23 | 3 |
| 1797804510 | AO-73 | 0 / 0 | 2 / 22 | 2 |

These are fixed positive examples chosen during diagnosis. They do not
supply an out-of-sample success rate. With the first start shortened to 30 s,
−12, 0, +6 and +12 dBi gave 0, 1, 2 and 2 FT4 messages and 0, 6, 13 and 18
power events respectively. This saturation is one reason to keep raw
receiver opportunities and failed passes in future data collection.
The [native survey test](../../../tests/test_satellite_simulation.cpp)
includes a shorter automatic JO-97 case with grid checks and a GEO gain
comparison. It also checks equal completed observations at different clock
budgets. A requested 1000× is an upper target. Detector work can dominate.

In a native desktop check the QO-100 example near 0° N, 26.29° E at
36 dBi produced 18 FT4 and 5 FT8 decodes and 3 unique reported grids on
the map. The observed processing rate at one refresh was 28× for a 100×
request. The counters depend on time spent in the scene and initial UTC.
This is a check of the display and signal path, not a throughput benchmark.

### Interpreting a diagonal

The virtual receiver corrects the predicted downlink. The [physical
scene](../../../src/satellite/simulation.cpp) displaces the receiving station
halfway to the edge of the declared radius along a meridian. It also applies
a signed time shift of 12 tanh(rate × age in days / 12) seconds, with slope
included in range rate. For orbital periods below 6000 seconds the absolute
rate is 0.35 s/day. From 6000 through 7200 seconds it is 0.10 s/day. Longer
periods have zero assigned shift. NORAD parity fixes the sign only for
repeatability. This bounded stress example is not a drag forecast. A local
empirical fit can change the receiver, never the synthetic truth.

The displayed residual in Hz/s is the physical downlink slope minus the
virtual dial slope. It omits remote uplink motion, modulation, interference
and oscillator drift. It is known only in Simulation. For a controlled
comparison use the FO-29 direct reference at Unix 1800000000 for 10 s,
10 dBi and a point station at the subpoint 50 seconds later. With exact
elements the modeled residual was zero and the track moved about
1528.4 → 1528.3 Hz. With the synthetic −2.610 s shift at 26.52 days,
the residual changed from +1.75 to +1.63 Hz/s and the track moved about
1708.5 → 1722.6 Hz. This isolates one mechanism. It does not identify
the original AO-73 or RS-44 streak. Rapid angular motion near culmination
can increase a Doppler rate even when instantaneous Doppler is small.
A physical retune must reset the decoder's assumptions. The bounded
display can retain its last rows and mark the boundary separately.

## Predicting and simulating a Matrix train

The [forecast](../../../src/satellite/passes.cpp) searches up to seven days
and refreshes once per simulated day or on changed inputs. For two stations
use the smaller elevation. Bracket maxima on a period-dependent coarse
grid, refine peaks and threshold crossings, and retain continuous GEO
separately. Short grazing intervals can be missed. Peak times are measured
from the loaded elements. Neither the two-decimal hour readout nor the
boundary refinement accounts for stale-element prediction error.
The operator's **Excellent pass** threshold affects the local countdown.
The shared pass scheduler uses 5° at both ends.

The [link calculator](../../../src/gui/matrix/satellite_link.cpp) uses the
[transparent relay equations](pass-link-budget.md). The implemented
finite-transfer scenario sets the reference EIRP **equal to** the cap,
−20 dBW per illustrative LEO signal and −10 dBW per illustrative GEO signal.
The alternative −30 dBW reference example in the study intentionally tests
a weaker transfer. Reference uplinks are 40 W with 0 dBi at 1000 km and
5 W with 21 dBi at 38,000 km. Each leg includes 3 dB plus 6 times the
square of max(0, 1 − elevation / 30°) in dB. Spacecraft receive G/T is
−30 dB/K and ground system temperature is 500 K. Station gain applies
once at each ground end. The equivalent loss is rounded up to one dB for
the Matrix planner at −174 dBm/Hz reference density. The real system
temperature is already charged. The instantaneous unrounded ratio drives
the simulated energy. Do not substitute a ground HF loss or add noise twice.

The [scheduler](../../../src/gui/matrix/satellite_transfer.cpp) searches
candidate peaks, aligns first DATA to the waveform calendar, includes
acquisition, quiet intervals and the actual encoded payload, and samples
17 points across the train. If the weakest sample crosses a planning bin,
it retries conservatively, at most eight times. Among accepted opportunities
it uses the earliest finish. There is no proof of optimality. This may
miss a shorter off-center opportunity. Local orbit-correction expiry,
unknown remote motion and transponder state can all invalidate a choice.
The live receiver holds an accepted waveform through level-only changes
to avoid repeatedly discarding acquisition. It shows the revised margin.

The scheduled simulation reserves the one virtual radio. It advances the
map to the end of the reserved train before starting receiver computation.
The map holds there during computation. A replay is historical. This
separates air time from processor time. The test is a simulated one-way
receive with no acknowledgement from a real second station. No prior
survey is required. The scheduled Matrix run uses DATA with blind UTC
acquisition, automatic channel search, the planned link model, no cover
or auxiliary Helper transmitter, and the selected FEC channel. Console
diagnostic overrides such as aligned starts are intentionally separate.

Synthetic path gain changes use up to 64 intervals referenced to the
first DATA sample, after source lead and arrival, in the same native
channel used by ordinary Matrix simulations. The independent pass supplies
relative power or a blackout. The simulated duty schedule is checked over
the whole interval before arming. Midpoint residual carrier offset after
two-leg Doppler correction is constant for this train. The native ±31.25 Hz
simulation limit is reported when exceeded. Long-train residual curvature,
receiver and spacecraft oscillator correlation, payload gain dynamics,
eclipses and unmodeled shutdowns need stronger tests. A nominal situation
can be optimistic, especially for AO-7, AO-73, FO-29 and TO-108.

The [transfer test](../../../tests/test_satellite_transfer.cpp) checks a
late start, weak link, overlong draft, remote horizon and a deliberately
misplaced predicted window 2000 s early. All physical gain intervals in
that last case were dark. The [application test](../../../tests/test_satellite_panel.cpp)
uses a fixed clock at Unix 1797778800, Austin, RS-44, 18 dBi gain, 8 dB
reserve and the amateur test waveform. Sydney has no shared pass in the
forecast. The nearby receiver queues, cancellation and leaving the tab
release it, and a fresh “Hi” attempt produces two scored words and physical
closure. This selected strong-link result cannot qualify omnidirectional
message service. The gain and reserve are test conditions, not advice for RF.

## What remains unmeasured

Acquire time-stamped local captures of complete passes, with the operator's
station and antenna pattern, feed losses, AGC, oscillator reference, receiver
settings and a clear record of when the receiver was actually listening.
Use different passes for fitting and testing. Compare blind recovery, false
positive rates, simultaneous carriers, interruptions, spectrum-only peaks,
grid recovery, blackout durations and failed closures. Include the same
receiver with both broad and directional antennas and a calibrated noise
source if possible. Keep unknown and contradictory records identifiable.
A favorable synthetic result cannot take the place of that experiment.
