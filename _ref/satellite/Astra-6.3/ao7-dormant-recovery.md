# Recovering an intermittent relay across days of silence

**24 December 2026 · Simulation and software regression**

[Operating procedure](../../../docs/satellite-recovery.md#recovering-an-intermittent-relay) ·
[Original no-orbit experiment](cold-recovery.md) · [Spacecraft health](spacecraft-health.md)

A later successful reception and a decision that two signals share
one orbit are different results. The receiver can predict a useful
local return long before it has the evidence to decide whether to
combine signals from different transponders. A long period of silence
can mean a failed power supply, a silent band, an unsuitable antenna
pattern, missed frequency coverage or an incorrect orbit.

## Evidence and assumptions

The [AO-7 engineering retrospective, pp. 34–35 and 42–43](https://www.amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=35)
and [AMSAT operating history](https://www.amsat.org/ao-7-eclipses-return-satellite-now-primarily-in-mode-uv/)
support dependence on illumination, interruption of a 24-hour mode
timer by eclipse and frequent return to Mode B. See the
[earlier electrical assessment](health-ao7-fo29.md) for gain, saturation
and load-dependent behavior. [AMSAT's linear relay list](https://www.amsat.org/live-linear-satellites/)
reports a roughly two-second opening and five-second outage on TO-108.
Combining those interruptions with AO-7 is deliberately hypothetical.
There is no evidence here for a five-day AO-7 fault cycle or for a
probability distribution of solar restarts.

[Single-station orbit determination using opportunistic LEO Doppler](https://www.mdpi.com/2072-4292/16/5/912)
motivates coarse acquisition, pass association and repeated orbit
refinement. That paper makes use of prior orbital design information.
Its accuracy cannot be transferred directly to an intermittently powered
linear transponder with unknown uplink correction. See the
[passive estimation study](passive-orbit-estimation.md) for additional
observability limits. A second orbit fit has more freedom. Its smaller
training error alone cannot establish that two spacecraft were received.

## Hidden experiment

The software generates an artificial trajectory at 2026-12-24 00:00 UTC
with SGP4, inclination 101.9847°, node 328°, eccentricity 0.0012,
argument of perigee 137.39°, mean anomaly 234.7° and 12.53701 revolutions
per day. This node exercises both extended illumination and an eclipse
season over 42 days. The orbit contains no drag or maneuvers. Neither
end reads an element file. The test overrides the embedded element
provider to throw. The receiver starts with the radio plan, UTC and a
station at 30.503322° N, 97.801092° W, 275 m. There is no solution here
for unknown date, station location and orbit simultaneously.

* One serial receiver alternates 15-second visits. The default search
  spans ±25 km/s. It runs the production FT4 decoder and fragment
  association on synthetic USB audio. The [earlier channel description](cold-recovery.md)
  covers filter, signal generation, propagation delays and source errors.
  Both scenarios with short openings use a fixed-frequency source 5 km
  away. The sunlight-only case uses uplink compensation from 175 km away.
* A candidate bus window opens for 15 hours starting on elapsed day one
  and repeats every five days. At least 15% solar illumination is required.
  Sustained illumination permits alternating 24-hour A/B intervals. A
  sampled power interruption in the preceding day favors B. The reset
  history samples every 15 minutes and can miss short interruptions.
  The simulator samples bus availability at the start of a dwell.
  These choices approximate an electrical failure, without modeling
  a particular battery chemistry or actual controller firmware.
* All three cases impose 4 dB lower gain, 29% available aggregate
  output and 4% background demand in the existing [two-leg budget](transponder-budget.md).
  The periodic stress adds 2 s on and 5 s off. In the irregular case
  an entire activation can be lost (0.12), an hour can be lost (0.13)
  and a seven-second cycle can be missed (0.12). Otherwise an opening
  lasts 0.55–3.85 s. Each activation adds an offset within ±15 Hz on
  A or ±45 Hz on B. These are test settings. They do not measure
  current gain or oscillator behavior.
* The generator uses a deterministic seed and frequent alternating
  messages from two callers. Empty visits that cannot yield an in-band
  signal skip waveform generation. The experiment measures conditional
  acquisition with real decoding work and omits the false-alarm burden
  of weeks of uninterrupted off-target receiver noise. Simulated EIRP
  is an input to the remote caller model only.

## What the software learns

For each mode, write the observed tone-zero displacement approximately
as `bias − S × range_rate / c`. For a compensated uplink, S is the
downlink reference. For a nearby fixed uplink, add the uplink tone
frequency for a non-inverting transponder and subtract it for an
inverting transponder. Mode B can therefore have the opposite sweep
direction. The receiver evaluates all four A/B combinations. It fits
one bias per observed mode in measured Hz. Letting every short pass have
an arbitrary offset would hide errors in the integer revolution count.

The bounded solver keeps up to 12 moving arcs over 42 days, preserving
time span and rare modes when pruning dense clusters. At least four
arcs, 12 readings and six hours are required. The search enumerates
integer cycles and candidate planes over 11.5–16.35 revolutions/day,
then refines up to 48 seeds with SGP4. It limits eccentricity to 0.06.
Candidate fits require at most 65 Hz RMS and ±600 Hz fitted offsets.
Up to nine observations per arc enter the refinement. The 28-day
retirement policy is a search horizon, not a promise of accuracy. The
software marks a forecast aged after one day and never refreshes it
from silence.

A later forecast must place the signal in the receiver and yield at
least two distinct checked FT4 observations consistent with motion.
The maximum accepted disagreement is 350 Hz. A mode with no trained
bias cannot be checked by borrowing another mode's frequency. Geometry
is checked against withheld truth only in the test, at the verified
pass and again at the next predicted peak. Peak sampling uses a 0.25 s
grid. A reported zero means agreement within that sampling resolution.

### Are these the same orbit?

Each mode also has its own independent station-local solutions. A
comparison needs at least four checked slots over 45 s on a later pass
with both orbits already frozen. It examines the opposite orbit's
predicted visibility and range rate. It checks that the observing
mode predicts its own curve and tests alternative revolution counts.
A constant shift alone cannot count as a conflicting Doppler shape.

The velocity tolerance is the larger of 0.10 km/s and five times the
observing model's training RMS converted to km/s. The comparison
abstains above 0.35 km/s. Agreement requires the mean and centered
deviation within tolerance and no sample below −5° on the opposite
orbit. Conflict requires every retained opposite alternative to be
below −5° throughout or to miss the shape by more than the larger
of 0.65 km/s and three times tolerance. Intermediate results are
inconclusive. Each direction needs two qualifying later passes.
The one-orbit result additionally requires successful checks on
both modes with the common fit.

These engineering thresholds provide evidence categories, without
calibrated statistical confidence. The controlled association regression
uses synthetic frequency samples, nine readings spanning four minutes
per normal pass. It compares the same orbit with separate offsets,
the same orbit with mixed uplink compensation, and two distinct
trajectories under the same catalog pair and identical message text.
The second trajectory has 55° inclination and 14.49 revolutions/day.
Brief two-point arcs, insufficient passes and a 720 Hz retune are
negative controls. Close formation flight, mixed callers within one
pass and indistinguishable range-rate curves can remain unresolved.

### Maintenance

A proposed improvement is frozen before comparison with the working
estimate on the same later observations. Promotion requires lower
squared error, no worse peak error and retention of the trained modes.
The initial short-term update experiment predicted the long-gap return
less well than the original estimate. Retaining up to three earlier
verified solutions allows reconsideration on a later pass. Choosing
a model using that pass is model selection. The following independent
peak is a separate check against hidden truth.

Only numeric track state and bounded models remain in the Recovery
controller between searches in the same application. Receiver identity,
station, radius, time direction and age guard live resumption. Simulation
state stays separate. A blind estimate is never written into the
shared orbital files or used to trigger a probe. There is no automatic
reply or steering of a transmitter from received traffic.

## Results at the Cedar Park test site

The native audio runs started without predictions. Elapsed day zero is
the artificial epoch above. The gap is the longest interval between
usable observations. The day column gives the last verification of the
reported model at the test stop. In a maintenance run this can be well
after the first usable forecast. Peak errors compare predicted and
hidden maximum elevation times in seconds.

| Outages | Remote EIRP | Receive antenna | Maintain | Day | Gap, days | Worst checked error, Hz | Checked peak, s | Next peak, s |
|---|---:|---|---|---:|---:|---:|---:|---:|
| Solar | 150 W | Omni | Off | 16.41 | 4.86 | 13.44 | 1.75 | 1.50 |
| Solar and periodic | 150 W | Omni | Off | 16.41 | 4.86 | 48.60 | 4.00 | 4.00 |
| Solar and irregular | 150 W | Omni | Off | 31.41 | 19.86 | 29.68 | 2.25 | 1.50 |
| Solar and irregular | 150 W | Omni | On | 31.41 | 19.86 | 27.17 | 2.25 | 1.50 |
| Solar and irregular | 50 W | Omni | On | 31.41 | 19.86 | 24.46 | 0.25 | 0.00 |
| Solar and irregular | 150 W | Fixed beam | Off | 31.41 | 19.86 | 95.59 | 7.00 | 6.00 |
| Solar and irregular | 1,500 W | Random aim | Off | 11.38 | 4.86 | 20.35 | 0.50 | 0.25 |

Different receiver visits and surviving fragments change which fit is
tested. In particular these single-seed results do not rank transmitter
powers, antennas or chances of recovery. The 150 W maintained irregular
case accepted two updates, declined two and restored one earlier fit.
The restored model used both modes in training and was checked on 15
distinct B slots on the return pass. Its error counter starts with the
restoration. The earlier approach retaining only the latest update
reached about 111 Hz worst error and 6.25 s next-peak error in that
experiment. This regression motivated the backup comparison. There is
no guarantee that another long gap will favor the same solution.

The audio runs still reported **orbit association unresolved** at
these early stopping points. A good local forecast did not supply
independent observations from both modes. A longer test continued
the 150 W omni **AO-7 sunlight** case with **Maintain after recovery**
through elapsed day 42 (4 February 2027 at 00:00 simulated UTC).
By day 36 the receiver had seen ten qualifying B passes that agreed
with the A orbit, but no reciprocal agreements on A. By day 40 the
independent A fit had expired. On day 42 the working model had been
checked on 56 B slots and the association was still unresolved.
Longer listening alone cannot guarantee a second direction of evidence.

In a separate
[frequency-level test](../../../tests/test_gui_recovery_association.cpp)
the shared-orbit and mixed-uplink cases each produced four agreements
and zero conflicts in each direction. The two-orbit case produced four
conflicts and zero agreements in each direction. Short arcs stayed
unresolved and one frequency jump did not cause a split. The
[sparse fit test](../../../tests/test_gui_recovery_initial.cpp) used
passes on days 0, 3, 7, 11 and 15, then checked 18 withheld slots
on days 20 and 24 with 0.655 Hz maximum error rounded up. These tests
inject measured frequencies directly and omit acquisition and noise
decoding. The [restart test](../../../tests/test_gui_recovery_maintenance.cpp)
checks resumption, isolation and both better and worse proposed updates.

An early peak check used the last blind search hit, which could fall
outside the evaluated pass. The check now uses the actual withheld
observation timestamp. The results above use that corrected test.
All results are synthetic. No live AO-7 association, spacecraft
identification, command link or actual long-term recovery was tested.

## Reproducing the tests

Build the native test targets with the normal development profile.
Run the following from the repository root. The numerical tests use the
same C++ fitter as the GUI.

```sh
cmake --build build/dev --target test_gui_recovery_solar test_gui_recovery_initial \
  test_gui_recovery_maintenance test_gui_recovery_association
ctest --test-dir build/dev --output-on-failure -R '^gui_recovery_(solar.*|initial|maintenance|association)$'
```

The [solar audio test](../../../tests/test_gui_recovery_solar.cpp) also
accepts a scenario index (0 solar, 1 periodic, 2 irregular), remote EIRP
in watts and receive antenna index (0 omni, 1 fixed beam, 2 random aim).
A fourth argument enables continued maintenance. The 42-day simulation
deadline and 120 s peak-error rejection apply to these constructed
test cases. They are not operating guarantees.

## Multisite receiver recheck, 24 December 2026

The earlier table describes its own receiver revision. After the
[multisite changes](multisite-discovery.md), the sweep, parent choice
and number of admitted arcs can change. A first attempt that rejected
every join beyond 60 s failed to check the periodic case over 42 days.
The newer rule requires measured motion of the same sign at both ends
of long joins. At least one in four planned blind tiles during a
predicted intercept remains a sweep in accelerated trials. Live searches
retain every scheduled sweep. These are new deterministic runs at 150 W
simulated remote EIRP and 0 dBi receive gain, using the same four CTest
cases and unchanged 42-day limit.

| Solar scenario | Day | Gap, days | Worst checked error, Hz | Checked peak, s | Next peak, s |
|---|---:|---:|---:|---:|---:|
| Sunlight only | 16.41 | 4.86 | 13.89 | 1.75 | 1.75 |
| Periodic gaps | 16.41 | 4.86 | 22.58 | 1.50 | 1.50 |
| Irregular gaps | 31.41 | 19.86 | 53.55 | 3.75 | 3.25 |
| Irregular gaps with maintenance | 31.41 | 19.86 | 65.29 | 3.75 | 3.25 |

Some errors increased relative to the earlier trials. The results show
that the independent pass check can still succeed under these conditions.
They do not establish a general improvement in orbit accuracy.

After restricting full-frame replacement to a unique match across
both waveform endpoints, all four cases passed again. The day and
gap columns remained the same at the displayed precision. Final
(worst checked Hz, checked peak s, next peak s) values in table order
were (4.88, 1.00, 0.25), (22.58, 1.50, 1.50), (50.00, 3.25, 3.00)
and (60.75, 3.25, 3.00). These are deterministic regressions on the
same simulated channels, not four independent field observations.
