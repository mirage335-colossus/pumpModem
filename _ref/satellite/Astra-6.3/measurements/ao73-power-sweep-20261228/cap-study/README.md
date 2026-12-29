# Direct PEP by elevation for Matrix Auto TX

**Offline proposal, evaluated against the 28 December 2026 recordings.**
The proposed replacement sets the radio PEP **directly** from the local
transmitting elevation. Apply the given waveform unchanged. No demand
target, range or gain adjustment, courtesy multiplier or further backoff
sets the watts. A possible AO-7 uplink overlap excludes an opening entirely.
Two-leg prediction can still compare times and shared waveforms.
No operating defaults or radio controls were changed.

This clarification supersedes the earlier interpretation of the schedule
as an upper bound on existing Auto. The original pass plot already used
the direct settings. The distinction matters most for AO-73, where a
20 W step **increases** nominal active signal power by 4.55 dB over
steady Auto in the comparison below. On three other relays it **decreases**
it by 2.44–3.98 dB. The recordings do not demonstrate a common 3 dB reserve.

[Sharing with SSB callers and uncertain antenna patterns](sharing.md) ·
[Weakest portions versus fixed 35 W, including VHF scaling](fixed.md) ·
[Pass calculation](ao73.csv) · [Other relays at 20°](examples.csv) ·
[Native fade replays](../fade-study/README.md) · [Field evidence](../README.md#implications-for-auto-tx-power)

## What 20 W buys

Use the higher-elevation band at an exact boundary. Quantize downward to
the IC-7100's nominal integer percent steps. The 20/25/35 W settings
map to 57/71/100% on 70 cm and 40/50/70% on 2 m.
The last column compares to one aligned 8.75 W Matrix success at unchanged
geometry and assumes proportional power delivery.

| Local TX elevation | Requested PEP | 70 cm setting | 2 m setting | 70 cm change |
|---|---:|---:|---:|---:|
| −5° to below 10° | 35 W | 35 W | 35 W | +6.02 dB |
| 10° to below 15° | 25 W | 24.85 W | 25 W | +4.53 dB |
| 15° to below 30° | 20 W | 19.95 W | 20 W | +3.58 dB |
| 30° to below 60° | 25 W | 24.85 W | 25 W | +4.53 dB |
| 60° to 90° | 35 W | 35 W | 35 W | +6.02 dB |

The [native coded MFSK model](../../../../../../src/matrix/audio.cpp)
uses one constant-envelope tone at a time. Phase glides preserve magnitude.
On an ideal full-drive link the active tone power is close to PEP. Ramps,
gaps and silent slots still reduce time-averaged energy. For a waveform
with a varying envelope, use its own mean-to-peak ratio. Do not amplify
weak parts to force the average to the selected PEP. Neither CI-V readback
nor the [recorded meters](../README.md#what-the-transmitter-meters-sampled)
calibrate actual PEP or guarantee that the audio reaches it.

**At the reference geometry** the 20 W step leaves only 0.58 dB beyond a
3 dB increase. With equal energy per tone and complete loss of fraction
`f`, the energy comparison is `10 log10((19.95 / 8.75) × (1 − f))`.
Losing 12 of 96 tones consumes 0.58 dB, leaving about 3.00 dB. Losing
24 leaves 2.33 dB and losing half leaves 0.57 dB. This is energy arithmetic.
It cannot predict acquisition, coherence, interference rejection or COMPLETE.

The [40 native replay trials](../fade-study/results.csv) provide a more
direct check. At Highland 35 W, replacing a quarter of the received word
at periodic intervals gave 3/3 completions. A contiguous loss of the same
duration gave 0/3. On the Alamogordo 8.75 W recording, even the shorter
12-tone loss gave only 1/3 periodic and 0/3 contiguous completions. These
were two recordings under different conditions. They support a benefit
from surviving fragments in some cases without establishing a fixed
interleaving gain. A 1 dB rise in receive background also defeated one
of three [8.75 W noise replays](../analysis/noise-replay.md).

## Geometry can outweigh all five steps

![Combined carrier to noise density change with the direct settings on both sides of the AO-73 pass](elevation.png)

The dashed reference is **3 dB above the modeled link at the 8.75 W
success**. The actual decoder threshold is unknown. This is a conditional
comparison using the proposed power at each instant. It does not prescribe
a continuous transmission or describe an actual power sweep.

| Transmitter elevation | Receiver elevation | Nominal W | Change at satellite input | Change over both legs |
|---|---:|---:|---:|---:|
| 20.05° rising | 9.71° | 19.95 | +2.47 dB | −3.82 dB |
| 19.95° setting | 24.79° | 19.95 | +2.31 dB | +1.67 dB |
| 24.85° setting | 28.95° | 19.95 | +3.59 dB | +3.59 dB |
| 39.51° setting | 35.79° | 24.85 | +5.64 dB | +6.07 dB |
| 84.22° peak | 30.88° | 35 | −8.36 dB | −8.13 dB |

At nearly identical 20° TX elevations the modeled combined levels differ
by **5.49 dB**. Receiver elevation and range changed along with the
transmitting geometry. In the 10°–30° TX band the upright case reached the
+3 dB line on 31 of 125 setting samples and 0 of 102 rising samples.
Only times with both endpoints at least 5° high were sampled. These counts
describe one-second samples of one geometry, never independent trials.
For comparison, constant full-drive 35 W at this same station would give
60 of 125 and 0 of 102 respectively. At 11.78° on the setting side the
actual 35 W burst [failed native DATA acceptance](../comparison/data-method.md).
The proposed 24.85 W at that angle is another 1.49 dB lower.

The best upright sample was near 39.5° on descent. At the peak, raising
24.85 W to 35 W gains only 1.49 dB. With a fixed 5° antenna tilt of unknown
azimuth, the peak prediction relative to the same tilted reference ranges
from −25.5 to −2.7 dB. An exact vertical null cannot be overcome with
finite power. For this path, prefer a shoulder of the pass where **both**
ends have good geometry. That angle depends on the receiver and orbit.

## At the recorded DATA openings

At each [observed DATA return](../comparison/comparison.csv), hold the
recorded path, noise and −8 dB USB mixer setting fixed. Assume both
transmitter output and relay response scale linearly. Add
`10 log10(direct setting / recorded setting)` to the measured 100 Hz
SNR. These are conditional estimates at the DATA midpoint. This method
retains the observed variation between openings and cannot recover an SNR
for an unconfirmed return.

| UTC start · RX | TX elevation | Recorded W → direct W | Observed SNR | Change | Projected SNR |
|---|---:|---:|---:|---:|---:|
| 10:08:15 · NY | 10.84° | 35 → 24.85 | 8.18 dB | −1.49 dB | 6.69 dB |
| 10:10:09 · NY | 19.17° | 35 → 19.95 | 7.00 dB | −2.44 dB | 4.56 dB |
| 22:22:15 · NM | 58.63° | 35 → 24.85 | 15.14 dB | −1.49 dB | 13.65 dB |
| 22:22:55 · NM | 39.50° | 17.5 → 24.85 | 12.66 dB | +1.52 dB | 14.18 dB |
| 22:23:47 · NM | 24.80° | 8.75 → 19.95 | 4.87 dB | +3.58 dB | 8.45 dB |
| 22:25:13 · NM | 11.78° | 35 → 24.85 | 1.94 dB | −1.49 dB | 0.45 dB |

The 19.17° and 24.80° openings would both use 19.95 W. Their projected
SNRs differ by 3.89 dB across two receivers and passes. This comparison
cannot be used to fit a common decoding threshold. The last NM opening
already missed at 35 W. The 4.9 W NM miss at 15.94° has no SNR anchor.

### Does the 19.17° word survive the proposed step?

Use the [native noise replay](../analysis/noise-replay.md) on the
successful 35 W NY word. The change to 19.95 W would cost 2.441 dB
if output and receive SNR tracked the command linearly. Hold the
recording fixed and raise its background by that amount, then test
another 3 dB of loss. The [replay traces](ny-direct.txt) give the
exact commands, measured increases and accepted DATA scores.

| Added background | Seed 39444 | Seed 50003 | Seed 7100 |
|---|---|---|---|
| 2.441 dB | Complete | Complete | No DATA |
| 5.441 dB | Complete | No DATA | No DATA |

The baseline and the earlier +3 dB seed 7100 control reproduced the
original success and miss. Every completion delivered `ab3pi`, with no
input gaps across all eight runs. Noise added to a fixed recording
changes the noise realization. It cannot reproduce a lower-power RF
transmission, transmitter nonlinearity or a changing relay. The six
perturbations are paired checks of one aligned word. They do not support
a dependable 3 dB reserve at this opening or estimate a success rate.

## Direct settings versus current Auto

These [point comparisons](examples.csv) use the first descending 20°
crossing at Cedar Park on the archived UTC day, 0 dBi declared gain
and no other sensitive overlap. The current comparator uses [ordinary
demand](../../../automatic-demand.md) and the indicated envelope.
The proposal sets the radio directly in all cases. These are power
calculations independent of scheduling, visibility of the destination
or actual relay availability.

| Relay and current envelope | Current RF setting | Current active mean | Direct setting | Change vs active mean |
|---|---:|---:|---:|---:|
| RS-44 full | 50 W | 50 W | 20 W | −3.98 dB |
| JO-97 full | 35 W | 35 W | 19.95 W | −2.44 dB |
| TO-108 full | 35 W | 35 W | 19.95 W | −2.44 dB |
| AO-73 steady Auto courtesy | 35 W | 7 W | 19.95 W | +4.55 dB |
| AO-73 with courtesy off, comparison only | 24.85 W | 24.85 W | 19.95 W | −0.95 dB |

AO-73 itself selects the [reduced envelope](../../../../../../include/datapump/matrix/session.hpp)
even without AO-7 overlap. Its steady modeled peak is 7.14 W, so the
change against peak is +4.46 dB. The earlier ceiling-only calculation
in the CSV's `capped_*` and `change_db` columns would leave current
Auto at 7 W mean. Use the `direct_*` columns for the clarified proposal.
The field tests used manual RF settings and full envelope. Neither
their mixer setting nor their RF output follows automatically from
[current USB audio handling](../../../../../../docs/matrix-satellite.md#choosing-tx-power).

For all 507 evening samples at −1.5 dBi declared TX gain, the steady
Auto comparator gives 35 W RF setting and 7 W nominal active mean.
The direct schedule improves modeled combined C/N₀ by 4.55, 5.50 or
6.99 dB for 19.95, 24.85 or 35 W respectively. With the upright patterns
and nominal gain, wanted output before limiting peaks at **1.56%**
of the 0.3 W reference near 38.47° and the model applies zero compression.
This percentage includes the assumed TX pattern and low-angle loss.
It is highly sensitive to unknown payload gain. It is not measured
spacecraft loading or evidence that the real transponder stayed linear.

## Eligibility and timing for a future implementation

These are recommendations for screening openings separately from the
requested power. If a constraint prevents using the scheduled setting,
skip the opening without silently applying a different power.

1. **Screen AO-7 independently.** Reject a candidate if the complete emitted
   uplink could reach either [AO-7 input](https://www.amsat.org/live-linear-satellites/)
   while in view, including uncertainty. Check the occupied spectrum,
   hopping, tuning offsets, differential Doppler, possible visibility over
   the whole train and launch slack, including a disabled AO-7 target.
   Recheck before keying. Missing orbit information cannot clear a plausible
   frequency overlap. The [current courtesy helper](../../../../../../include/datapump/satellite/courtesy.hpp)
   returns a first match and reduces drive through its callers. An exclusion
   needs an explicit check of both modes and a veto independent of courtesy.
   AO-73's 435.142 MHz uplink misses both inputs. The lower part of
   [RS-44's uplink](https://www.amsat.org/two-way-satellites/rs-44/) intersects
   Mode A. Shared downlink frequencies alone cannot expose AO-7's receiver.
2. **Keep other spacecraft restrictions.** [FUNcube guidance](https://funcube.org.uk/overview/)
   of 5 W into 7 dBi corresponds to about 25.06 W peak EIRP in the planner.
   The operator's −1.5 dBi upper estimate allowed about 24.78 W EIRP at
   35 W on this pass only. Avoid carrying that assumption to another
   station or angle without evidence. [FO-29 is SSB/CW only](https://www.amsat.org/ans-081-amsat-news-service-bulletins/).
   Keep FM and GEO outside this proposed linear LEO curve. A station-wide
   AO-7 veto would need to handle FM uplink occupancy separately.
3. **Handle boundary crossings explicitly.** Current [radio control](../../../../../../src/satellite/rig.cpp)
   sets RF in RX and holds it fixed through playback. For a strict
   schedule, fit a complete emission and launch uncertainty inside one
   band, or change the setting between independently keyed transmissions.
   A continuous 29°–31° train would need both 20 and 25 W. Holding it
   at 20 W would implement a different rule. Current [USB selection](../../../../../../include/datapump/satellite/uplink.hpp)
   treats values above 4 W as Auto, so it cannot directly specify this rule.
4. **Evaluate the link at the direct step.** Compare both legs through
   the whole message and preserve the agreed public profile and configured
   reserve. If the goal is another 3 dB, require the extra margin explicitly.
   The current default reserve is 13 dB. The existing 3 dB preference for
   trying higher demand is a different test. If a candidate falls short,
   move the opening or choose a slower common waveform if allowed and
   recheck the longer window. Current scheduled Matrix plans require
   both endpoints at least 5° high. The −5° to 5° portion would require
   a separate eligibility change.
   [Power and margin guide](../../../../../../docs/matrix-satellite.md#choosing-tx-power)
   · [Native planning](../../../../../../src/gui/matrix/satellite_transfer.cpp)

## Reproduce the theoretical comparison

[Calculation](caps.cpp) · [Figure](plot.py) · [Archived orbital elements](../orbits/AMSAT-GP.kvn)

Use the project's native SGP4, [power](../../../../../../include/datapump/satellite/uplink.hpp)
and [two-leg budget](../../../../../../include/datapump/satellite/noise.hpp)
at source `874e1a22`. With the existing development libraries built, run
from this directory with C++20, Python 3 and Matplotlib.

```bash
root=../../../../../..
tmp=$(mktemp -d)
c++ -std=c++20 -Wall -Wextra -O2 -I"$root/include" caps.cpp \
    "$root/build/dev/libdatapump_satellite.a" "$root/build/dev/libdatapump_orbital_files.a" \
    -o "$tmp/caps"
"$tmp/caps"
python3 -B plot.py
```

The historical AO-73 pass calculation adds the [normalized half-wave
vertical patterns](../comparison/README.md#calculation-and-assumptions)
to the native reference case. Use −1.5 dBi at TX broadside and 0 dBi at RX
as illustrative normalizations. The actual site patterns are unknown.
Use the native typical noise temperatures, nominal relay gain, full
availability, no competing load, 3 dB polarization allowance and
`6 max(0, 1 − elevation / 30°)²` dB low-angle allowance on each leg.
This last assumption is a generic planning penalty. The earlier
[distance and pattern comparison](../comparison/README.md) omits it.
No measured residual is charged again. No fixed tree attenuation, terrain
profile, calibrated relay curve or reception probability is implied.

Compare modeled combined carrier-to-noise density with the model evaluated
at 22:23:49.248 UTC, the midpoint of the 8.75 W word, for each consistent
tilt heading. The shaded envelope varies TX heading in 1° steps at fixed
5° tilt. It is a sensitivity range. The model samples 507 instants, one
per second with both sites above the scheduling threshold. The plotted
power can change at a band boundary even though a real send holds a
single RF setting. The 20° examples use the ordinary demand calculation
at one instant, with no antenna model added to the declared 0 dBi.
They do not assert pass eligibility, duty cycle, tuning or service.
