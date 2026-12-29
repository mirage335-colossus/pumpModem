# Elevation limits for Matrix Auto TX

**Offline proposal, evaluated against the 28 December 2026 recordings.**
Use the five limits as a candidate **station ceiling** for linear LEO links.
Keep the two-leg prediction for choosing a time, power and shared waveform.
A cap cannot supply a missing margin. In particular, avoid selecting a
weaker part of the pass just because the radio may transmit more power
there. No operating defaults or radio controls were changed in this study.

[Pass calculation](ao73.csv) · [Other relays at 20°](examples.csv) ·
[Native fade replays](../fade-study/README.md) · [Field evidence](../README.md#implications-for-auto-tx-power)

## What 20 W buys

Use local transmitting elevation and the higher-elevation band at an exact
boundary. With the full envelope, the nominal IC-7100 steps are as follows.
The last column compares to one aligned 8.75 W Matrix success at unchanged
geometry and assumes proportional power delivery.

| Elevation | Proposed PEP limit | 70 cm setting | 2 m setting | 70 cm change |
|---|---:|---:|---:|---:|
| −5° to below 10° | 35 W | 35 W | 35 W | +6.02 dB |
| 10° to below 15° | 25 W | 24.85 W | 25 W | +4.53 dB |
| 15° to below 30° | 20 W | 19.95 W | 20 W | +3.58 dB |
| 30° to below 60° | 25 W | 24.85 W | 25 W | +4.53 dB |
| 60° to 90° | 35 W | 35 W | 35 W | +6.02 dB |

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

![Combined carrier to noise density change with the proposed full-drive settings on both sides of the AO-73 pass](elevation.png)

The dashed reference is **3 dB above the modeled link at the 8.75 W
success**. The actual decoder threshold is unknown. This is a conditional
comparison using the proposed power at each instant. It is more optimistic
about available radio power than a cap alone. It does not prescribe a
continuous transmission or describe an actual power sweep.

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

## Interaction with Auto and AO-7

[Auto's requested output share](../../../automatic-demand.md), the RF
control, the envelope peak and the receiver reserve are different quantities.
These examples use the first descending 20° crossing at Cedar Park on the
archived UTC day, 0 dBi declared gain and ordinary demand. They isolate
the power calculation from scheduling and assume full drive except as
shown. They are illustrative even if a pass was unavailable for operation.

| Relay and envelope | Uncapped Auto RF setting | With proposed 20 W PEP ceiling | Nominal mean | Change |
|---|---:|---:|---:|---:|
| RS-44 full | 50 W | 20 W | 20 W | −3.98 dB |
| JO-97 full | 35 W | 19.95 W | 19.95 W | −2.44 dB |
| TO-108 full | 35 W | 19.95 W | 19.95 W | −2.44 dB |
| AO-73 full, 0 dBi | 24.85 W | 19.95 W | 19.95 W | −0.95 dB |
| AO-73 steady Auto courtesy | 35 W | 35 W | 7 W | 0 dB |

The final row has a modeled peak of **7.14 W**, already below 20 W.
Capping the RF control itself at 19.95 W would instead give 3.99 W mean
under the same envelope. AO-73 itself selects reduced Auto courtesy even
with no AO-7 overlap. The recorded tests used manual RF settings, full
envelope and different mixer settings from some Auto paths. The [radio
readings](../README.md#what-the-transmitter-meters-sampled) do not
calibrate emitted PEP or mean DATA power.

For a future implementation, apply the following rules together.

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
3. **Constrain each complete candidate.** Take the smallest PEP ceiling
   crossed over the on-air interval plus timing uncertainty. Divide by
   the largest planned peak fraction for a conservative RF-control ceiling,
   intersect with the existing hardware, operator and spacecraft limits,
   then round down. Do not let a floor override a ceiling. Hold RF fixed
   through playback. A flight through 29°–31° therefore still gets a
   20 W ceiling. Current [USB selection](../../../../../../include/datapump/satellite/uplink.hpp)
   treats values above 4 W as Auto, so it cannot directly specify this rule.
4. **Recompute the link at the permitted step.** Compare both legs through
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
