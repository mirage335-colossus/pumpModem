# Finding later passes with no starting orbit

**24 December 2026 · Native receiver simulation.** The receiver recovered a
local listening window from FT4 audio for TO-108, JO-97 and RS-44. In the
strictest experiment the simulated transmitters also had no predictions.
The time to a checked result ranged from about 20 to 25 simulated hours
for those three examples at 150 W. These are individual constructed
cases. They do not estimate recovery probability or time on the air.

See the [operator procedure](../../../docs/satellite-recovery.md#recover-a-pass-without-predictions)
and [earlier fragment experiments](recovery-workbench.md). The earlier
105-minute spacing was imposed. Here a rotating Earth and continuously
propagated orbit determine which visits get signals. Reception can skip
entire revolutions. The estimator never receives a pass schedule, an
orbital period, the simulated spacecraft position, a true
carrier frequency, the transmit tuning strategy or a list of good visits.

The subsequent [AO-7 experiments](ao7-dormant-recovery.md) extend the
original one-day search lifetime and evaluate separate transponder
offsets, multi-day outages and ongoing maintenance. The limits below
describe the original experiments.

## What is known

The operator selects the radio plan. The station is stationary at
30.503322° N, 97.801092° W, 275 m, with correct UTC. The receiver knows
the nominal frequencies, passband, inversion sense and the ordinary FT4
search center. The 350 Hz check below concerns FT4 tone zero at burst
onset, before adding any audio pitch to a dial. There is a broad prior
that the object is in a bound, roughly circular LEO. No experiment
estimates hemisphere, station motion, clock epoch and orbit jointly.

Two simulated sources alternate 7.5 s slots whenever the relay is visible
from both ends. Each sends its own repeating standard FT4 message. The
calls and grids are test data and play no part in orbit determination.
The simulated receiver has an unknown constant offset within ±35 Hz.
Each source has a separate frequency error within ±25 Hz. The channel
adds a small linear drift, two-leg light time, time-varying Doppler, link
losses, amplification, limiting, receiver noise and a nominal 300–2700 Hz
USB filter. RF changes are interpolated between 20 ms propagation steps.

The [AMSAT TO-108 profile](https://www.amsat.org/two-way-satellites/to-108/)
reports approximately two seconds on and five seconds off. The simulated
gate has independent phase. The irregular case can omit an opening with
probability 0.12 and otherwise places a 0.55–3.85 s opening within a cycle.
The weakened TO-108 scenario has 29% available output, a −4 dB gain
change and 4% background demand, following the existing
[hardware stress case](spacecraft-health.md). The other two relays use the
nominal [two-leg model](transponder-budget.md). These settings are
assumptions. Neither current service nor any safe uplink power follows
from the experiment.

**Fixed TX** uses an invented 51.6° orbit with 14.5 revolutions/day,
eccentricity 0.012 and argument of perigee 42°. The node and phase
differ by target. This is a deliberately unfamiliar geometry, not a claim
about a physically achievable maneuver. Both sources are 5 km from the
receiver at bearing 108°. They send at fixed RF without corrections.
The code never supplies this separation, direction or the synthetic
elements to the fit. **Moved** uses the same invented trajectory with
compensated senders 175 km away. In both experiments the test executable
throws on any call to the built-in orbital element provider.

**No orbit** and **gaps** use a different population of trajectories.
Only the signal generator accesses the [frozen December element fixture](../../../tests/satellite_fixture_elements.cpp)
during a test run. The GUI uses the compiled snapshot as channel truth in
these two cases, so its results can change with an updated binary. The
receiver has no parent TLE in any of the four experiments.

## From sound to a forecast

1. The [single-radio scheduler](../../../src/gui/recovery/run.cpp) advances
   in 15 s visits, including long intervals with no pass. It alternates
   the nominal channel and shuffled sweep tiles, with short follow-ups.
   The simulation skips rendering intervals outside the common horizon
   or receive band. These visits still consume time and search coverage.
   They deliver no evidence. This shortcut does not measure the
   false-alarm rate of continuously processing days of noise or terrestrial
   interference.
2. The [FT4 receiver](../../../src/legacy/ft4_recovery.cpp) gets only
   samples, dial, UTC and target index. A checked reconstruction may
   contribute the measured first and last slots. Unchecked fragments,
   duplicate reports within 6.75 s, stationary traffic and implausible
   jumps cannot by themselves train an orbit. The bounded sequence filter
   retains a physically plausible range-rate trend across at least half
   the readings in an arc, with at least 0.1 km/s total change. A gap of
   20 minutes closes the arc.
3. The [acquisition tracker](../../../src/gui/recovery/cold_track.cpp)
   compares two hypotheses without consulting the channel. For downlink
   frequency D, translated uplink U, inversion sign s and range rates v
   positive on recession, the first-order observation in Hz is
   `f ≈ D + bias − (D v_down + s U v_up) / c`. A compensated sender removes
   the second velocity term. A nearby fixed transmitter lets us approximate
   both rates by the receiver's rate. The scale is then `D + s U`, which
   can be **negative** on an inverting U/v transponder. Discarding rising
   tracks would lose this case. Reflections, a remote uncompensated sender
   or changes of manual tuning can invalidate both models.
4. After four arcs spanning at least six hours and 12 measurements, the
   [initial fit](../../../src/gui/recovery/initial.cpp) enumerates directions
   around the observing site, plane offsets and whole revolution counts
   between the first and last observations near the reference. A spherical
   approximation with Earth rotation and secular J2 motion screens these
   starts against intermediate arcs. At most 48 separated starts go to
   a damped least-squares fit with the native WGS-72 SGP4 propagator.
   The six coordinates are mean argument of latitude, mean motion,
   inclination, node and two eccentricity-vector components. One common
   frequency bias is eliminated at each evaluation. No drag parameter
   is fitted. At most nine points per arc, ten arcs and seven days enter
   a fit. The bounds are 11.5–16.35 rev/day, eccentricity at most 0.06
   and nominal perigee height at least 130 km.
5. Candidate limits are 65 Hz training RMS and 600 Hz absolute fitted bias.
   Alternatives within 1.3 times the best RMS plus 4 Hz must agree about
   visibility and predicted RF within 650 Hz before steering. At a
   predicted elevation above 3° the simulation aims its next visit using
   the frozen fit alone. A new decoder has no support from training. It
   must receive a later moving sequence of at least two distinct slots
   with at most 350 Hz absolute error on the accepted sequence. Off-dial
   motion alone cannot validate a candidate. A conflicting later arc
   retires the fit and can only become training for a new, unverified fit.
   The 24 h lifetime runs from fitting. These are engineering thresholds,
   not confidence intervals.

The [single-station study by Deng and colleagues](https://www.mdpi.com/2072-4292/16/5/912)
uses design values for semimajor axis, eccentricity and inclination in an
Iridium problem. It provides motivation for constrained estimation. Its
accuracy cannot be transferred to this six-coordinate search or to FT4
through a relay. See the [passive estimation study](passive-orbit-estimation.md)
for single-site ambiguities and alternative initialization methods.

## Results

Each row is one deterministic run beginning 2026-12-24 00:00 UTC, with
±25 km/s search allowance, channel seed 1, sweep seed 27 and 0 dBi receive
gain unless indicated. **Fit** and **Check** are simulated hours since
start, including the quiet interval to close a pass. **Slots** counts
distinct accepted measurement times, which can include two endpoints
of one joined decode. **Worst** is the largest accepted frequency residual
in the check arc. **Peak** and **Next** compare the pass of verification
and the following predicted pass against the withheld trajectory only
after the receiver stops, sampled every 0.25 s within ±300 s of the
predicted peak. Zero here means agreement to the sampling resolution.
The regression fails if the recovered pass peak misses by more than
120 s or falls below the horizon. A small peak error does not certify
the track at another station.

| Scenario and remote EIRP | Fit h | Check h | Slots | Worst Hz | Peak s | Next s |
|---|---:|---:|---:|---:|---:|---:|
| TO-108, fixed TX 150 W | 19.64 | 24.90 | 2 | 28.3 | 1.00 | 1.75 |
| JO-97, fixed TX 150 W | 17.82 | 19.54 | 85 | 81.1 | 1.75 | 3.50 |
| RS-44, fixed TX 150 W | 19.07 | 20.80 | 92 | 15.3 | 0.25 | 0.75 |
| TO-108, fixed TX 50 W | 19.61 | 26.63 | 17 | 283.6 | 6.25 | 5.00 |
| TO-108, moved 150 W | 19.64 | 24.90 | 7 | 56.6 | 1.75 | 2.25 |
| TO-108, historical geometry 150 W | 41.08 | 51.85 | 17 | 46.6 | 0 | 0.25 |
| TO-108, irregular gaps 150 W | 41.09 | 51.86 | 13 | 77.7 | 0.50 | 0.50 |
| JO-97, historical geometry 150 W | 26.87 | 28.48 | 57 | 59.3 | 0.75 | 1.50 |
| RS-44, historical geometry 150 W | 13.32 | 15.20 | 113 | 9.9 | 0 | 0 |
| TO-108, historical geometry 50 W | 41.08 | 53.45 | 15 | 37.2 | 0 | 0 |
| TO-108, 150 W, fixed beam | 89.52 | 100.32 | 15 | 35.3 | 0.75 | 1.00 |
| TO-108, irregular gaps 1,500 W, random aim | 41.09 | 51.88 | 2 | 23.3 | 0 | 0.25 |

JO-97's first historical-geometry candidate was retired before a later
fit succeeded. The fixed north-pointing 12 dBi beam **failed the four-day
deadline**. Extending the same trajectory to seven days gave the reported
check at 100.32 h. The high-power random-beam case and the TO-108 fixed
150 W case passed with only two accepted times. These are particularly
weak evidence for repeatability. A higher EIRP changes the initially
decoded subset and subsequent dial choices. More slots at lower power
do not establish a power advantage.

## Reproduce and interpret

Build the development test targets, then run the following from the
repository root. The last four commands are additional experiments. The
arguments are catalog ID, scenario (0 historical, 1 irregular, 2 moved,
3 fixed TX), simulated remote watts, antenna (0 omni, 1 fixed, 2 random)
and optional simulated-day deadline (default four).

```sh
cmake --build build/dev --target test_gui_recovery_initial test_gui_recovery_cold_channel test_gui_recovery_cold test_gui_recovery_cold_fixed
ctest --test-dir build/dev -V -R '^gui_recovery_(initial|cold.*)$'
build/dev/test_gui_recovery_cold_fixed 44881 3 50
build/dev/test_gui_recovery_cold 44881 0 50
build/dev/test_gui_recovery_cold 44881 0 150 1 7
build/dev/test_gui_recovery_cold 44881 1 1500 2
```

Separate controls check isolated frequency fits, insufficient passes,
bad timestamps, duplicate observations, stationary decoded traffic,
unchecked fragments, a retuned later pass, an off-forecast pass, expiry,
cancellation and out-of-band or below-horizon channel output. The fit
does not write a TLE, select an uplink, initiate a probe or authenticate
spacecraft identity. All listening and verification here was synthetic.

This experiment is deliberately favorable in having frequent repeating
traffic, correct timing, a known station and compatible oscillator and
propagation models. It cannot establish performance after a large impulse
into a highly eccentric orbit, in sparse or hostile traffic, or when
essential timing and station information are missing. Those cases need
independent observations. Further improvement could come from direct
beacons, different sites or explicit fitting of remote uplink geometry.
