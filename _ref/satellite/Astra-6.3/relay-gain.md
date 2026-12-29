# What limits an individual carrier on a shared satellite?

**21 December 2026 · Matrix satellite simulation and planning**

A quiet transponder can have considerable unused output power. In the
[previous model](transponder-budget.md), an RS-44 carrier stopped growing at
50 mW whether or not anybody else was there. The 1% was a planning assumption.
It did not measure competing users, the receiver noise floor, or compression.
It also set the slope of the transfer function. That double use could make
additional received uplink power disappear even while the model reported zero
shared compression.

The [current profiles](../../../include/datapump/satellite/transponder.hpp)
separate conversion gain from shared output. The
[station drive rule](../../../include/datapump/satellite/uplink.hpp) is a
separate input to the [two-leg calculation](../../../include/datapump/satellite/noise.hpp).
The operator can now vary four uncertain quantities in **Satellite → Relay
model**. The controls affect simulation. Experiments never command the radio
to compensate for reduced gain or to exploit assumed headroom.

The [cross-relay extension](relay-envelope.md) adds comparisons at
equal relative idle noise, a single-user limit and matched remote EIRP
experiments. The original reference slopes and calculations below remain
the baseline.

## What is actually constrained?

1. **Measured audio** constrains the combined path of particular calls. The
   [two retained Cedar Park recordings](ft4-received-levels.md) have independent
   decoder and noise-reference checks. Neither has a simultaneous calibrated
   measurement of the other station's EIRP or either antenna pattern. They do
   not isolate satellite gain. Eight successful calls are a selected sample,
   with only two short recordings retained. There is no equivalent FT8 power
   calibration.
2. **Historical transfer points** provide a stronger basis for a gain
   calculation. AO-7 has specified drive, geometry and approximate output.
   Its power supply and possibly its gain have subsequently changed. A
   current measurement with those reference planes would take precedence.
3. **Equipment specifications and coordination filings** may give peak,
   design, upper or shared output. They generally do not specify the slope
   from receiver input to RF output. **Provisional** coefficients in the
   table below preserve the previous weak-signal prediction. They are still
   derived from the former 1% comparison at −106 dBm VHF or −109 dBm UHF.
   This provenance matters. Removing the ceiling does not measure the slope.
4. **Contacts with modest station equipment** constrain feasibility.
   [Bester, slides 13–24](https://www.bester.com/ag7nr/AG7NR%20-%20Experimenting%20with%20Digital%20Mode%20FT4%20via%20Satellite%2020211020.pdf#page=20)
   describes RS-44 FT4 contacts at 2.4 W with indoor tilted eggbeaters.
   Feed losses, receiver equipment, geometry and other stations matter.
   That observation weighs against treating tens of watts as a general
   requirement. It does not establish a calibrated omnidirectional threshold.
   See the [spot review](leo-spot-sampling.md) for reporting biases.

### The AO-7 cross-check

[AMSAT's history](https://www.amsat.org/two-way-satellites/ao-7/) gives a
2,000 mile (3,218.688 km) test geometry with 3 dB polarization loss.
For A, a nominal 90 W ground EIRP produces about −100 dBm at the spacecraft
and 1 W out. The implied receive antenna term at 145.9 MHz is −0.66 dBi,
and the conversion gain is 130 dB. For B the 50 W EIRP to 3 W point gives
146.10 dB with a 0 dBi receive antenna assumed. Mode B's receive gain and
converter gain cannot be identified separately from that point. Both
examples assume 0 dBi downlink antenna gain. Ground EIRPs here describe
the historical calculation only.

[King and colleagues, 2024, pp. 9–11](https://www.amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=9)
report approximately 2 W PEP on A, and distinguish roughly 1.6 W average
from 8 W PEP on B. The latter pair is consistent with about 7 dB
peak-to-average ratio. The [AMSAT-DL summary](https://amsat-dl.org/amsat-oscar-7/)
lists 1.3 W for A. We retain 1.3 W as A's planning reference and use 1.6 W
for B's sustained illustration. Neither is a verified current continuous
rating. A carrier's average power, historical test output and the maximum
envelope of several users are different quantities.

[Davidoff's 1978 guide, pp. 4-10 through 4-14](https://files.eric.ed.gov/fulltext/ED162635.pdf#page=97)
also gives 1.3 W PEP on A. It distinguishes Mode B's peak-based AGC
from a reduced-output Mode C using average-power control. King describes
a dual AGC design to manage crest factor. B's 1.6 W average is therefore
a useful sustained comparison based on the historical signal ensemble.
It cannot identify a present hard threshold or the output of a single
continuous tone. The simulation has no fitted attack or release times.

The historical peak envelopes allow the full 1 W and 3 W examples.
Under the sustained B scenario, the same 3 W linear demand competes with
0.175 W of translated noise. The model gives **1.512 W carrier and 0.088 W
noise**, or 2.98 dB common reduction with no other users. The 200 mW
comparison survives only in the fixed drive policy. No present beacon
power measurement is implied. The historical accounts also differ about
beacon levels.

King and colleagues report a Mode A receiver G/T of order −20 dB/K. Combining
that directly with −0.66 dBi would imply roughly 86 K, below the assumed
external antenna contribution alone. The nominal thermal model gives
832 K and −29.86 dB/K. These estimates cannot all represent identical
conditions. Unknown patterns, directions, noise conventions and the
approximate historical values preclude substituting that 86 K as a measured
system temperature. The [thermal assumptions](thermal-model.md) remain
explicit. A received downlink alone cannot resolve this discrepancy.

[Davidoff's command table 4b](https://files.eric.ed.gov/fulltext/ED162635.pdf#page=100)
lists a full and a 14 dB reduced-sensitivity setting on the 2 m to
10 m repeater. It does not specify whether the reduction was before or
after the dominant noise source. For a 1 W uplink and the equal 1,700 km
geometry below, the simulator now permits two conditional comparisons.
A 14 dB reduction of conversion gain alone gives 1.59 mW wanted output,
0.46 mW forwarded noise and −4.08 dB combined S/N in 2,500 Hz. Also
increasing effective input noise by 14 dB gives the same wanted output,
11.49 mW noise and −4.36 dB combined. The second choice approximates
a loss ahead of the receiver. The precise effect would require its physical
temperature and a measured noise figure. No current command state is
inferred, and the application sends no spacecraft commands.

[The authors' later operating observations, pp. 34–36](https://www.amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=35)
describe possible increased B gain, spurs, a visible transponded noise
floor and distortion on collective peaks with a solar-only supply. Their
roughly 5 dB difference between modes was not a controlled equal-EIRP test.
The [hardware scenarios](spacecraft-health.md) therefore allow rising gain
and falling maximum output together. They also retain eclipse outages,
mode selection and load-dependent shifts. No fixed 5 dB offset is added.

At 1,700 km and 60° on both legs with 0 dBi ground antennas, Typical noise,
1,450 km spacecraft altitude and no extra hardware loss, B leads by
3.84 dB on the downlink alone and 1.19 dB combined at each of 50 mW,
1 W and 4 W ground EIRP. At 4 W A gives 159 mW and B 860 mW in this model.
The earlier reversal at 4 W depended on capping both at 200 mW. Under
heavy compression the ordering can still change. The two modes cannot
actually be compared simultaneously in one pass.

## Calculation and bounds

Use watts for sums and dBW for logarithmic powers. Let G be conversion
gain plus satellite transmit antenna gain, hardware gain offset and the
chosen experiment offset. The [propagation terms](transponder-budget.md)
retain independent distances, frequencies, polarization and elevation losses.
For the station, apply courtesy once to mean RF drive before propagation.

```
I = ground EIRP − uplink loss + satellite RX gain                   [dBW]
W = 10^((I + G)/10)                                               [W EIRP]
N = k Tspacecraft Btransponder × 10^(G/10)                        [W EIRP]
A = shared EIRP reference × hardware availability × output scale   [W EIRP]
O = shared EIRP reference × background demand + other carriers     [W EIRP]
s = min(1, A / (W + N + O))
delivered wanted, noise, other = sW, sN, sO
ground input = 10 log10(sW) − downlink loss + ground RX gain      [dBW]
U = 10^(I/10) / (k Tspacecraft)                                   [Hz]
D = ground input in watts / (k Tground)                          [Hz]
combined C/N₀ = 1 / (1/U + 1/D)                                  [Hz]
```

The whole translated passband consumes amplifier headroom. The noise
density used in U already accounts for the forwarded input noise in the
combined result. Counting it again at the ground receiver would double
charge it. With independent additive noise a better downlink can approach
the uplink limit but never exceed it. See the
[ITU handbook, §2.3.4](https://www.itu.int/dms_pub/itu-r/opb/hdb/R-HDB-42-2002-PDF-E.pdf#page=105).
The receiver sensitivity for a given bandwidth and target S/N follows
from temperature. There is no assumption that a transparent repeater
must first decode the uplink.

The shared limiter applies even in the Reference case. Background is
requested **output** in units of the reference total, before compression.
A gain experiment holds this unobserved demand fixed while changing the
gain of the explicit carriers and passband noise. It does not keep all
unknown uplink EIRPs fixed. In the [synthetic survey](../../../src/satellite/simulation.cpp)
the concurrent FT4 pair uses both stations' linear demands, one noise
allowance and one reduction. The extra 28% of the busy traffic multiplier
is replaced by explicit companion demand in those slots. A manual load
override specifies remaining background. On QO-100 the ground-fed beacon
also shares the amplifier with the caller. Key-up gaps release the
other signal's demand, even when only one signal is in the receive
filter. During key-down the model uses each nominal demand, without
following every amplitude ramp. The nominal beam capacity
is an illustrative 80 times 3.85 dBW **converted to watts first**. The
[2026 study, Table 2](https://doi.org/10.3390/s26051515) supplies an example
120.3 dB converter and 37 dBi transmit beam. That does not establish the
actual shared narrowband capacity.

This is a common linear scaling approximation with a hard knee. The
[wideband QO-100 measurements by Estévez](https://destevez.net/2023/04/measuring-the-qo-100-wb-transponder-power-budget/)
show about 1.5 dB output change across a 5 dB input span in compression.
That supports considering a smooth knee. It supplies no transferable
narrowband or LEO curve. AGC time constants, instantaneous multi-carrier peaks, intermodulation,
passband ripple, antenna nulls and burst-dependent power supply recovery
can all make the actual result worse. The controls vary effective RF
headroom and loading at the current state. They do not recompute historical
battery charge, command decisions or the other users' waveforms. Thermal
and orbital models have their own uncertainties.

## How much difference can gain make?

The [native calculation](calculations/relay-gain.cpp) and its
[reproducible table](calculations/relay-gain.csv) use the same production
budget. This is a sensitivity analysis. The interval is a set of deliberately
chosen alternatives, without a confidence level. The table holds each
ground EIRP at 1 W on the uplink, with a 0 dBi receiving station and no
background. Use 30° elevation on both legs, 1,700 km each for LEO and
38,000 km each for QO-100. These artificial paired ranges let us compare
coefficients independently of service, antenna pointing or actual passes.
The GEO example deliberately lacks a ground dish and converter gain.
See [source ratings and band assignments](transponder-budget.md).

| Relay | Reference gain to EIRP, dB | Basis | Nominal carrier, mW EIRP | S/N in 2,500 Hz at −10 / 0 / +10 dB gain change |
|---|---:|---|---:|---:|
| RS-44 | 122.99 | Provisional | 9.22 | −18.07 / −8.07 / +1.89 |
| JO-97 | 115.99 | Provisional | 0.207 | −26.38 / −16.39 / −6.42 |
| QO-100 NB | 157.30 | Beam example | 45.5 | −65.28 / −55.28 / −46.26 |
| AO-7 A | 130.00 | Historical | 39.8 | −0.09 / +9.64 / +17.60 |
| AO-7 B | 146.10 | Historical | 215 | +3.38 / +10.83 / +12.93 |
| AO-73 | 113.77 | Provisional | 0.124 | −28.61 / −18.61 / −8.63 |
| FO-29 | 116.00 | Provisional | 1.84 | −25.06 / −15.06 / −5.07 |
| TO-108 | 109.00 | Provisional | 0.041 | −33.38 / −23.38 / −13.39 |

At −106 dBm input on RS-44, the reference 50 mW becomes approximately
251, 500 or 998 mW under +7, +10 or +13 dB of extra gain at low load.
This is where the critique's 5%, 10% and 20% hypotheses belong. None is
a reservation, a permission, or a required minimum output.

## Testing the local interpretation of the recordings

Use the retained geometry and the remote four-character grid centers
in the [FT4 study](ft4-received-levels.md). The 520 mW and 6 mW cases
are **equivalent pre-fade EIRPs for the specified synthetic slot**.
They were chosen to reproduce the measured frame levels under the
assumed propagation, noise and fade law. They are not wattmeter readings.

| Conditional calculation | RS-44 | JO-97 |
|---|---:|---:|
| Remote uplink, slant range and elevation | 2,025.82 km, 34.276° | 890.847 km, 27.092° |
| Downlink to Cedar Park | 3,683 km, 6.2° | 1,613 km, 9.4° |
| Remote EIRP for the selected example at reference gain | 80.08 W | 8.06 W |
| Same output demand at +10 dB gain | 8.01 W | 0.806 W |
| Satellite EIRP for 4 W **remote** EIRP, nominal gain | 25.98 mW | 2.98 mW |
| Satellite EIRP for 4 W **from Cedar Park**, nominal gain | 3.29 mW | 0.480 mW |
| Modeled automatic setting at Cedar Park with a 4 W limit | 4 W | 3.85 W |
| Resulting satellite EIRP from Cedar Park at 0 dBi, full mean drive | 3.29 mW | 0.462 mW |

Reversing direction swaps the ranges and elevations, while keeping the
uplink and downlink frequencies assigned to their original legs. The
remote receiver characteristics are unknown. Even the same emitted
satellite EIRP can yield a slightly different combined S/N if a lower
remote drive degrades the uplink. The inverse holds **linear demand**
fixed. It cannot invert a saturated curve from a single observation.

The [audio test](../../../tests/test_satellite_traffic.cpp) renders the
field case through the ordinary filter and receiver, at Unix second
1800000007.5 using borrowed geometry. Isolated filtered frame S/N was
−3.232 and −6.323 dB. The corresponding estimates from noisy synthetic
audio were −2.85 and −6.45 dB. The retained recordings gave −3.23 and
−6.33 dB. This checks the scaling of an in-sample example. It is not a
second independent experiment.

### A full Matrix pass

The [transfer test](../../../tests/test_satellite_transfer.cpp) uses the
[frozen orbit fixture](../../../tests/satellite_fixture_elements.cpp) and
the earlier Cedar Park benchmark site (30.5129°, −97.8187°, 0 m),
a peer 3° south, 5 mi uncertainty, search starting 1,200 seconds before
Unix second 1797778980, Typical noise, Reference hardware, 13 dB reserve
and a single ten-bit word with one closing slot. Automatic power is fixed
at 2.5 W for this pass. This fixture differs from the actual recording site.

| Gain change | Complete simulated train |
|---:|---:|
| −10 dB | No fit, 3.75 dB receive shortfall |
| −6 dB | 122.880 s |
| 0 dB | 12.288 s |
| +7 dB | 3.072 s |
| +10 dB | 2.048 s |

These are discrete waveform and scheduling decisions. A marginal
change can also make a train too long for the common window. The
[link test](../../../tests/test_satellite_link.cpp) checks the two-leg
limits and the [panel test](../../../tests/test_satellite_panel.cpp)
checks that live controls remain independent.

### Reproduction and better measurements

**Historical calculation.** Use the source, headers and any linked
libraries together from revision `71af71f4` for the demand-based baseline.
The [current elevation profile](../../../docs/matrix-satellite.md#choosing-tx-power)
replaced that controller and its calculation API.

From the repository root, use the following commands.

```sh
d=_ref/satellite/Astra-6.3/calculations
c++ -std=c++20 -O2 -Wall -Wextra -Iinclude "$d/relay-gain.cpp" src/satellite/catalog.cpp -o /tmp/relay-gain
/tmp/relay-gain > /tmp/relay-gain.csv
diff -u "$d/relay-gain.csv" /tmp/relay-gain.csv
./build.sh test matrix
```

The CSV retains extra digits for regression checks. A different math
library can change the last digit. Use the [recording replay commands](ft4-received-levels.md)
to check absolute audio normalization separately.

To identify the actual slope, collect simultaneous calibrated uplink
EIRP, slant range, antenna pattern and polarization, independent downlink
measurements with receiver G/T and bandwidth, and a reference for aggregate
passband occupancy. Prefer existing supervised transmissions and passive
records. Repeated weak, unclipped levels can help distinguish small-signal
gain from compression. Validate against other passes and retain misses,
off-air periods and intervals below the detector threshold. A single
successful return, an uncalibrated S-meter or a few repeated CQs cannot
separate gain, illumination, polarization and noise. Until such evidence
exists, both the provisional slopes and the hard-knee approximation remain
open to improvement.
