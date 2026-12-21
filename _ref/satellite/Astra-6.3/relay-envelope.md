# How far can we generalize the observed linear relay behavior?

**21 December 2026 · Matrix satellite simulation**

The two [Cedar Park FT4 recordings](ft4-received-levels.md) establish that
strong individual calls can arrive low on the horizon. They cannot say
which other satellite has the same gain. The [AO-7 transfer points](relay-gain.md)
and [QO-100 operating experiment](https://amsat-dl.org/anpassung-der-betriebseinstellungen-des-nb-transponders-von-qo-100/)
supply two more useful constraints. A weak carrier grows with input, and a
relay can run out of output power even with very few callers because it
also amplifies noise. A spacecraft with less available power can have more
gain. Those mechanisms apply across the eight linear modes in the catalog.

The simulator now compares the same station through several gains and
calculates a separate ceiling. **Keep the reference, weak cases and
outages.** A successful high-gain simulation demonstrates dependence on
an unknown. It does not establish a reliable link. None of the comparisons
changes live radio drive, courtesy, operator guidance or band permissions.

## What transfers between spacecraft?

| Evidence | What it supports | Limits on transfer |
|---|---|---|
| [AMSAT AO-7 geometry](https://www.amsat.org/two-way-satellites/ao-7/) and [King et al., pp. 9–11 and 34–36](https://www.amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=9) | Different small-signal gains for A and B. Solar supply, saturation, frequency pulling and gain can change independently. | Use each historical slope on its own mode. The modeled A idle level is about −20.5 dB relative to 1.3 W. Changing that reference to 2 W PEP moves the ratio. B gives −9.6 dB relative to 1.6 W average and about −16.6 dB relative to 8 W PEP. These are calculated ratios. |
| [AMSAT-DL, 30 March 2019](https://amsat-dl.org/anpassung-der-betriebseinstellungen-des-nb-transponders-von-qo-100/) | The team calculated that internal noise drove QO-100 NB into saturation. After gain reduction it reported noise about 12 dB below PEP. Weak stations lost little and the beacons were separately adjusted. | A dated operating state of a commandable GEO payload. Current bandwidth, telemetry, beam, gain and available power cannot be inferred from it. The [2026 station study, Table 2](https://doi.org/10.3390/s26051515) supplies an independent worked example with assumed internal gains. Its beam terms stay specific to QO-100. |
| [RS-44](rs44-live-reception.md), [JO-97](jo97-live-reception.md) and [independent low-power FT4 contacts](https://www.bester.com/ag7nr/AG7NR%20-%20Experimenting%20with%20Digital%20Mode%20FT4%20via%20Satellite%2020211020.pdf#page=20) | Include strong as well as very weak calls and allow substantial output when sufficient input is present. | Unknown uplink power, antenna patterns, absolute receive calibration, load and selection by successful decode. No observed FT8 power distribution. The same fixed downlink carrier in mW is an especially poor way to compare a 5 W payload with a 100 mW one. |
| [AO-73 RF design, p. 3](https://rsgb.org/main/files/2020/01/201020_FUNcube-1_RadCom_November-2013.pdf#page=3), [RF board](https://funcube.org.uk/wp-content/uploads/2010/11/funcube_rf_board_block_diagramv2-1_pa3weg_open-1.pdf) and [JO-97 mission description](https://amsat-uk.org/2018/11/16/jy1sat-cubesat-information/) | FUNcube-1 has more than 40 dB of gain control and roughly two seconds of decay. JY1SAT uses an enhanced FUNcube transponder. Test sustained load and relief on both. | Control range does not specify absolute gain. The two payloads have different output references. No identical AGC law or time constant is assumed. A quiet interval right after a strong call can be less favorable than an instantaneous model predicts. |
| [FO-29 specifications](https://www.jarl.org/Japanese/3_Fuji/spec/spec.htm) and [JARL operations](https://www.jarl.org/Japanese/3_Fuji/fo29-status202603.pdf) | Retain the 1 W analog reference and test power reduction and shutdown independently. | Command state, current conversion gain and available energy are uncertain. A gain change cannot restart a disabled relay. The modeled Matrix path is a physical comparison only. |
| [CAMSAT CAS-6 design](https://www.amsat.org/wordpress/wp-content/uploads/2019/12/CAMSAT-News-Release-for-CAS-6-Satellie.pdf#page=1) and [TO-108 reports](https://www.amsat.org/two-way-satellites/to-108/) | A 20 kHz transponder with 20 dBm design output and a separate 17 dBm CW specification. Keep the reported short service intervals in the simulation. | A strong CW carrier does not establish a continuous linear path. The modeled interruption pattern is an example, not a current schedule. |

See the [source table for shared ratings and receive antennas](transponder-budget.md)
and [hardware cases](spacecraft-health.md). The linear modes are seven
spacecraft with AO-7 counted twice. The three receive-only targets lack
a modeled linear path and cannot acquire a ceiling or a Matrix link this way.

## Two different questions about gain

**How strongly could a relay amplify a weak input?** Start with the
catalog profile. Five LEO gains still come from a provisional working
point. An additional 13 dB leaves their nominal idle noise about 20–25 dB
below the shared output. That short sweep cannot reach the historical
QO-100 ratio or even the B example. A fixed 130 or 146 dB for every
transponder would discard known differences in bandwidth and power.

For the three alternatives select an idle noise ratio *q*. Use the
reference shared EIRP *R* in watts, nominal spacecraft system temperature
*T₀* in K and equivalent noise bandwidth *B* in Hz. The catalog passband
width approximates the noise bandwidth. The profiles do not contain a
measured filter integral. The calculated gain includes the transmit beam once.

```
q = 10^(idle_dB / 10)
G = q R / (k T₀ B)                            linear power gain to beam EIRP
```

* **−20 dB** is a quiet comparison close to the derived AO-7 A example.
  The 1% here is the demand of the entire idle passband. It imposes no
  percentage limit on a carrier.
* **−12 dB** borrows the approximate ratio reported for QO-100. On another
  mode this is 6.31% of its own **reference** power. Several ratings are
  average, design or assumed EIRP rather than a measured peak. This
  deliberate approximation makes the comparison conditional even on GEO.
* **0 dB** is a stress case where noise alone reaches nominal capacity.
  Real distortion, gain control and increased noise can make reception
  worse. This case exercises shared limiting, not an operating objective.

Freeze *G* at nominal temperature and altitude. Then apply spacecraft gain
variation, actual temperature, output availability, other demand and fades
using the [shared calculation](../../../include/datapump/satellite/noise.hpp).
Changing receiver temperature does not covertly change gain. Halving available
RF does not halve the input signal. Background is specified as *requested
output* and held fixed for a comparison. A separately rendered simultaneous
caller instead experiences the selected gain too. Neither convention models
the reaction of real operators to a changing return.

**How strong could this path be at any gain?** Let *C* be the wanted
signal in watts at the spacecraft receiver, *T* its actual system
temperature, *U = C/(kT)* its carrier-to-noise density in linear Hz and
*A* the available shared EIRP. With gain *g* and nonnegative additional
demand *O*, the delivered carrier obeys

```
P = g C × min(1, A / [g (C + k T B) + O])
P ≤ A C / (C + k T B) = A U / (U + B)
Dmax = Pmax × downlink power transfer / (k Tground)
combined ceiling = 1 / (1/U + 1/Dmax)
```

This is an upper limit inside a transparent, flat, common-gain model.
It assumes the other users disappear and sufficient gain is attainable.
It retains the selected output, uplink, receive gain, downlink loss, fade
and both noise densities. With *U = B* even a lone user can get at most
half of *A*. The other half is translated noise. Counting the same noise
again in the ground receiver temperature would double-charge the uplink.
The lower bound across outages is zero usable signal. Neither bound is
a probability. There is no ceiling through an unavailable path.

At nominal temperature with no other demand, the 0 dB case reaches the
ceiling by construction. The simple limiter scales noise and signal alike.
This explains why increasing gain can improve calculated S/N all the way
to the knee, even though the operator observed degradation under overload.
[Wideband measurements](https://destevez.net/2023/04/measuring-the-qo-100-wb-transponder-power-budget/)
also caution against assuming linearity through saturation, without
establishing the NB transfer curve. Estimating AM/AM, AM/PM, recovery
time or unwanted spectral products requires payload-specific evidence.
The present comparisons do not bound those nonlinear effects.

## Equal geometry and drive

One watt ground EIRP, 0 dBi ground receive, 30° on both legs, 1,700 km
each for LEO or 38,000 km for GEO, Typical ground noise, reference
spacecraft state, nominal altitude and no other demand. These are paired
test vectors, not simultaneous orbital geometries. QO-100 has no ground
dish gain here. Idle is calculated from the **profile**. The four right
columns give combined S/N in dB relative to 2,500 Hz before audio fading.

| Relay | Profile gain to EIRP, dB | Idle, dB | Profile | −20 | −12 | 0 / solo ceiling |
|---|---:|---:|---:|---:|---:|---:|
| RS-44 | 122.99 | −35.61 | −8.07 | 7.39 | 14.67 | 17.04 |
| JO-97 | 115.99 | −38.47 | −16.39 | 1.80 | 8.51 | 11.73 |
| QO-100 NB | 157.30 | −9.02 | −55.28 | −66.25 | −58.25 | −46.26 |
| AO-7 A | 130.00 | −20.53 | 9.64 | 10.14 | 16.69 | 19.50 |
| AO-7 B | 146.10 | −9.60 | 10.83 | 3.01 | 9.45 | 12.93 |
| AO-73 | 113.77 | −38.48 | −18.61 | −0.30 | 6.86 | 10.80 |
| FO-29 | 116.00 | −33.38 | −15.06 | −1.70 | 6.20 | 10.96 |
| TO-108 | 109.00 | −38.47 | −23.38 | −4.96 | 2.73 | 7.85 |

The −12 comparison reduces gain for B and GEO. For the five provisional
profiles it increases gain by 21.38 to 26.48 dB. This spread is a reason
to display all cases and leave the profile selected by default. The
[96 calculations](calculations/relay-envelope.csv) also include 25% available
power with 90% background demand and a separate 6 dB increase in receiver
temperature. For example, JO-97 at −12 changes from 8.51 dB to 3.08 dB
under load or 5.71 dB with the hotter receiver. A crowded, depleted payload
and a noisy receiver do not impose the same penalty.

## What would match the two recorded cases?

Repeat the [original field comparison](relay-gain.md) at the decoded
grid centers and rounded geometry. Invert the **combined** pre-fade
C/N₀ through the forward model at each gain. Hold the same subsequent
slot fade as in the [audio replay](ft4-received-levels.md). The reference
520 and 6 mW are equivalent simulated outputs selected to reproduce those
frames. Holding those outputs fixed at every gain would ignore changes in
the contribution from the uplink. The pre-fade targets are −1.05 and
−4.14 dB per 2,500 Hz. They differ from the post-fade frame estimates.

| Hypothesis | RS-44 remote EIRP for match | JO-97 remote EIRP for match | RS-44 at fixed 4 W, dB | JO-97 at fixed 4 W, dB |
|---|---:|---:|---:|---:|
| Profile | 80.08 W | 8.06 W | −14.06 | −7.18 |
| Idle −20 dB | 2.21 W | 119 mW | 1.54 | 11.12 |
| Idle −12 dB | 356 mW | 22.8 mW | 8.49 | 14.58 |
| Noise knee | 32.3 mW | 5.82 mW | 8.49 | 14.58 |

These [eight inversions](calculations/relay-field.csv) fit the selected
examples by construction. They give no evidence that the extreme operating
points actually occurred. At 4 W the two high-gain cases already agree
because both hit the same available RF and signal-to-noise limit.
This is the distant station transmitting toward Cedar Park. Reversing
the link changes both path losses and the participating equipment.

**Sim FT4 · 4 W EIRP** now allows an independent comparison in the
[native traffic generator](../../../src/gui/satellite_traffic.cpp).
It holds distant EIRP for all LEO FT4 peers and applies the actual modeled
uplink geometry. It leaves the traffic calendar, both noise terms, power
sharing, fading, detector, non-FT4 callers and GEO untouched. This
comparison neither presumes identical caller populations nor assigns
RS-44-strength signals to unmeasured spacecraft.

## Whole-pass check

The [native transfer test](../../../tests/test_satellite_transfer.cpp)
uses the first common window in one day from Unix second 1797777780,
the frozen test elements, 30.5129° N and 27.5129° N at 97.8187° W, 5 mile
radius, 0 dBi, 13 dB reserve, automatic power, full mean power, reference
health and one word with one quiet slot. These cases test the simulated
calendar. They are neither live pass predictions nor transmission requests.

| Relay | Frozen ground setting | Profile | Idle −12 dB |
|---|---:|---|---|
| JO-97 | 2.10 W | 0.25 dB short | 262.144 s |
| AO-73 | 2.80 W | 1.25 dB short | 262.144 s |
| FO-29 | 4.00 W | 19.25 dB short | 81.920 s |
| TO-108 | 3.85 W | No complete window | No complete window |

The shortfall is an extra downlink sensitivity credit sufficient to admit
a train after recombining both noise densities. It is not an estimate of
missing transponder gain. A fit still has to survive the simulated path
and be decoded. The conditional live forecast ignores these gain choices.

## Reproduce from the repository root

```sh
d=_ref/satellite/Astra-6.3/calculations
c++ -std=c++20 -O2 -Wall -Wextra -Werror -Iinclude "$d/relay-envelope.cpp" src/satellite/catalog.cpp -o /tmp/relay-envelope
/tmp/relay-envelope > /tmp/relay-envelope.csv
/tmp/relay-envelope --field > /tmp/relay-field.csv
cmp "$d/relay-envelope.csv" /tmp/relay-envelope.csv
cmp "$d/relay-field.csv" /tmp/relay-field.csv
```

The [calculator](calculations/relay-envelope.cpp) uses the production
budget. Its checks include idle normalization, common power, independent
temperature changes and the ceiling. The [link tests](../../../tests/test_satellite_link.cpp)
also derive the limit from uplink C/N₀. The [survey tests](../../../tests/test_satellite_simulation.cpp)
compare actual generated FT4 opportunities on AO-73. Absolute gain still
requires known uplink drive and simultaneous calibrated reception across
different loads, orientations and passes. Measurements of the passband
noise step and gain recovery after a strong call would help distinguish
a low fixed gain from gain control or loading.
