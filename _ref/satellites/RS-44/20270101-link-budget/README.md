# RS-44 link budget against two web receivers

**1 January 2027 UTC, Cedar Park uplink.** The reference model overpredicted
the full-word tone measurements by **18.2 dB at Loveland, CO** and **26.6 dB
at Highland, NY**. The two sites also disagree after allowing for geometry
and shared fades. The evidence supports an additional receiver-dependent
effect. It does not identify how much of the common deficit arose before
the satellite, inside it or after it.

The [Auto station comparison](AUTO.md) reuses these recordings and
weights with the updated planner. The tables below retain the original
flat 0 dBi assumption.

## What the operator saw

In the [TX screenshot](../20270101-0125/pass/station/013148.png), the
footer said +41.3 dB while **Pass and radio** said 23.2 dB minimum RX
margin. The [station plan](../20270101-0125/pass/plan.png) had no remote
target. The budget assumed the signal returned to Cedar Park. The simplex
radio could not measure that path during TX.

| Quantity | Reconstructed from the archived orbit and public calendar |
|---|---:|
| Waveform reference for choosing the public RS-44 timing | 55.000 dB-Hz |
| Modeled requirement for one 491.52 s DATA word, including a 10 s fade allowance | 13.651 dB-Hz |
| Reference minus requirement, mistakenly shown during TX | 41.349 dB |
| Minimum modeled two-leg C/N₀ back to Cedar Park | 36.853 dB-Hz |
| Minimum less the modeled requirement | 23.202 dB |
| Remaining margin after reserving 13 dB | 10.202 dB |

The [waveform selection](../../../../src/gui/matrix/satellite_link.cpp)
lets separately configured stations choose the same word. The
[transfer planner](../../../../src/gui/matrix/satellite_transfer.cpp)
prices the actual path separately. This reconstruction samples 103 times
from the booked 01:31:46.048 opening through the word plus 15 s launch
slack. It reproduces the displayed figures to their precision. The 13 dB
is included in 23.2 dB. The TX and RX loss allowances each spend the
same margin. The scheduled [controller](../../../../src/gui/matrix/controller.cpp)
now takes the reserved transfer's minimum for the footer. The fix leaves
the booking criteria, radio settings and waveform intact.

Holding that exact booking fixed and changing only the destination to
Loveland gives a minimum of 31.68 dB-Hz, **18.03 dB modeled margin**
and **5.03 dB left after reserve**. Highland falls below the 5° floor
before the end. A new booking could choose a different time. These
are hypothetical window checks, separate from the word averages below.

## Compare like quantities

The [recorded transmission](../20270101-0125/pass/RECORDING.md) used
01:31:48.096–01:39:59.616, one opening later than planned. Hold the
uplink and its time-varying Auto power common and substitute each site's
own range and elevation on the downlink. This is a retrospective prediction
with the same 0 dBi ground gains, no indoor loss, typical noise and reference
relay at each site. Those receiver assumptions are uncalibrated.

| Receiver and interval | Model C/N₀ (dB-Hz) | Tone SNR (dB in 20 Hz) | Tone C/N₀ (dB-Hz) | Model high by (dB) |
|---|---:|---:|---:|---:|
| Loveland, whole word | 42.01 | +10.83 | 23.84 | 18.17 |
| Highland, whole word | 34.79 | −4.79 | 8.22 | 26.57 |
| Loveland, 01:35:28–01:36:28 | 43.42 | +13.06 | 26.07 | 17.35 |
| Highland, same minute | 36.71 | −1.49 | 11.52 | 25.19 |
| Loveland, both at least 5° | 42.35 | +11.14 | 24.15 | 18.20 |
| Highland, both at least 5° | 35.17 | −4.34 | 8.67 | 26.51 |

The full word includes 52 one-second bins with Highland below the 5°
planning floor. These samples are for diagnosis only. A schedule targeted
at Highland could not cover this same interval under that rule. The
440 common bins and the peak minute give much the same conclusion.

In the 20 Hz aperture the forecast equates to +29.0 and +21.8 dB SNR
respectively. For scale, subtracting the modeled 13.65 dB-Hz requirement
from the pooled observations gives **+10.2 and −5.4 dB**. Both are below
the desired 13 dB reserve. These are energy comparisons, not measured
decode margins or minimums. Loveland's numerical match to the 10.2 dB
Cedar Park planning allowance is coincidental. Frequency acquisition,
interference, when deep fades occur and how energy is distributed across
tones all matter. The GUI's detection statistic and cutoff are not dB.

## Where could the missing signal have gone?

**Distance and frequency.** At 01:35:58, the 76.51° Texas culmination,
the [orbit](../20270101-0125/pass/2027-01-01-01_15-OMM.kvn) puts the
satellite at three different ranges.

| Leg | Range (km) | Elevation | Free space (dB) | Polarization + low elevation (dB) | Total (dB) |
|---|---:|---:|---:|---:|---:|
| Texas up, 145.965 MHz | 1,425 | 76.51° | 138.81 | 3.00 | 141.81 |
| Texas return, 435.640 MHz | 1,425 | 76.51° | 148.31 | 3.00 | 151.31 |
| Colorado down | 1,911 | 41.13° | 150.86 | 3.00 | 153.86 |
| New York down | 3,267 | 12.54° | 155.51 | 5.03 | 160.55 |

The [free-space calculation](../../../../include/datapump/satellite/path_loss.hpp)
includes the 9.50 dB frequency penalty at equal range. An independent
check using 20 log₁₀(4πdf/c), 3 dB per leg and 6 max(0, 1 − elevation/30°)²
matched every budget sample. The free-space term follows
[ITU-R P.525-5, equation 5](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.525-5-202411-I!!PDF-E.pdf#page=5).
See also [ITU-R RA.2259, §3.3.1](https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-RA.2259-2012-PDF-E.pdf#page=15).
Using the 145.969/435.636 MHz working pair instead of the catalog centers
changes either result by less than 0.001 dB. A wrong UHF frequency or
distance factor does not explain these deficits.

**Common losses.** The [relay model](../../../../include/datapump/satellite/noise.hpp)
combines the two noise contributions by adding reciprocal linear C/N₀.
The predicted uplink is 69.3–74.6 dB-Hz. The modeled carrier reaches
0.195–0.656 W EIRP with no compression. The 5 W reference is a shared
ceiling. The assumed [122.99 dB conversion gain](../../../satellite/Astra-6.3/relay-gain.md)
is provisional. The model predicts that receiver noise dominates, but
a weaker uplink also drives the linear relay less. At culmination a 10 dB
drop in actual TX EIRP, a 10 dB drop in conversion gain or a 10 dB
worsening of the destination gain-to-noise-temperature ratio would each
cost about 10 dB at that destination. Neither the nominal 33–50 W Auto
steps during DATA nor the raw radio meters measure radiated power.
No spacecraft input, output or calibrated ground noise was recorded.
The 435.605 MHz beacon lies outside the recorded USB audio.

**Different downlinks.** Loveland led by 15.63 dB versus 7.22 dB in the
weighted model. To test whether time-varying common uplink power could
explain that, use the measured Loveland signal-to-noise density each
second, including signed negative excess. Multiply by that second's
modeled NY/LV linear ratio and pool with NY's noise weights. This predicts
17.78 dB-Hz at Highland against 8.22 observed, a **9.56 dB additional
shortfall**. It is 9.47 dB when both clear 5° and 7.99 dB around the peak.
This comparison follows Colorado's measured fades, so it differs from
subtracting the two independent model errors. The 48 Hz check gives
9.72, 9.69 and 8.16 dB respectively. Subsecond changes, different receivers,
gain control, interference and signal extraction can contribute. The
result cannot distinguish unusually good Colorado reception from extra
loss in New York. A fixed common TX loss alone is insufficient.

**Direction changes.** At 40–50° Texas elevation and the same nominal
35 W, Colorado fell by 16.16 dB from rising to setting. The full model
predicts 6.93 dB, leaving 9.23 dB beyond its allowances. Highland's setting
arc was indistinguishable from its wrong-tone control. Do not interpret
its weak numerical excess as a detected signal. Ground antenna patterns,
obstructions, polarization and the satellite's directional gain are
unresolved. [AMSAT describes rotation-related fades on RS-44](https://www.amsat.org/two-way-satellites/rs-44/).
The recordings cannot attribute a particular fade to rotation or to trees.
[Earlier passes](../../../satellite/Astra-6.3/one-way-link-margin.md)
also had variable errors, including stronger-than-predicted signals. A
single per-satellite correction would not describe this evidence.

## Reproduction and data

* [compare.py](compare.py) builds [link.cpp](link.cpp) against the native
  planner using an existing Linux Ninja development build. The study
  used the source at `fc42d764` with subsequent local GUI/receiver changes.
  The RF budget and public calendar equations were unchanged. Historical
  software and physical inputs are identified in the [archive](../20270101-0125/README.md).
* [track.csv](track.csv) joins the 492 UTC bins. PEP and carrier EIRP are
  modeled watts, losses are dB and all CN0 columns are dB-Hz. CP is
  Cedar Park, LV Loveland and NY Highland. Combined columns are the model.
  Tone columns are fixed 20 Hz observations. Blank dB values denote
  nonpositive excess in 11 Loveland and 155 Highland bins. All 984 site
  values agree with the signed powers in the [archived trace](../20270101-0125/pass/results/tone-trace.csv).
  No moving average or interpolation is applied.
* [comparison.csv](comparison.csv) retains both apertures, intervals,
  counts and diagnostic control contrasts. Each site used all 192 tones.
  Use the original [frozen series and method](../20270101-0125/pass/snr/README.md)
  for signed powers, excluding invalid windows only. For target-plus-noise
  power A, adjacent equal-width noise B and bandwidth W, the pooled
  estimate is 10 log₁₀(W Σ(A−B)/ΣB). This assumes locally flat noise and
  energy contained in the aperture. The 48 Hz full-word estimates were
  24.22 and 8.29 dB-Hz. The overlapped windows are correlated.
* For the corresponding modeled result, average linear C/N₀ with the
  same B weights before converting to dB-Hz. This mimics pooling under
  varying recorded gain. Giving each UTC second equal weight instead
  yields 41.71 and 34.77 dB-Hz. No receiver gain calibration is implied.
  Timing is indexed by the exported UTC second, as in the [original
  analysis](../20270101-0125/pass/analysis/compare.py).

After building `test_satellite_link` in the normal development profile,
run from the repository root with Python 3 and Ninja. No radio is opened.

```sh
study=_ref/satellites/RS-44/20270101-link-budget
out=local-evidence/rs44-margin-recheck
mkdir -p "$out"
python3 "$study/compare.py" build/dev "$out/track.csv" >"$out/comparison.csv"
diff -u "$study/comparison.csv" "$out/comparison.csv"
diff -u "$study/track.csv" "$out/track.csv"
```

The probe also prints the scheduled minimum and cross-site checks.
Keep the research tables with the original recording provenance. Scratch
copies can be discarded after comparing the results.
