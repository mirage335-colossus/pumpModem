# Where fixed 35 W helps the AO-73 link

**Offline comparison · 28 December 2026 UTC · Cedar Park to Alamogordo.**
On the high pass, fixed 35 W buys up to **2.44 dB** during approach and
departure. Both choices give the same minimum at the setting horizon and
the same deep fade overhead. The [direct elevation schedule](README.md)
averages 26.02 W across the 507 sampled instants. With identical uniformly
distributed full-envelope DATA airtime, that saves about **26% of RF
energy** relative to 35 W. Energy at the antenna, battery drain and
thermal duty limits were not measured.

![The fixed and stepped curves coincide at the zenith null and at the low setting end. The separation is largest at 15 to 30 degrees.](fixed.png)

The two policies use the same timing, waveform and full audio envelope,
without further reductions. Fixed means the RF setting stays at 35 W
whenever transmitting. The comparison assumes the stepped setting is
available at each instant. The [existing radio control](README.md#eligibility-and-timing-for-a-future-implementation)
changes it between transmissions. This calculation neither keys the
radio nor qualifies a continuous duty cycle.

## The weakest portions

Each entry is a [one-second sample](ao73.csv) of the nominal two-leg
link with upright half-wave verticals. Levels are changes in combined
carrier-to-noise density (C/N₀) from the model at the one successful
8.75 W opening. Zero is a useful comparison point with an unknown
distance to the decode threshold. A negative number means weaker than
that opening. Both endpoints must see at least 5°.

| UTC · circumstance | TX / RX elevation | Up / down km | Profile | Fixed 35 W | Gain |
|---|---:|---:|---:|---:|---:|
| 22:18:02 · first common sample | 12.28° / 5.04° | 1,652 / 2,180 | −8.88 dB | −7.39 dB | 1.49 dB |
| 22:18:24 · enter 20 W rising | 15.03° / 6.79° | 1,501 / 2,034 | −7.43 dB | −4.98 dB | 2.44 dB |
| 22:19:01 · first both above 10° | 20.76° / 10.09° | 1,253 / 1,793 | −3.40 dB | −0.96 dB | 2.44 dB |
| 22:21:34 · deepest overhead fade | 84.22° / 30.73° | 551 / 973 | −8.13 dB | −8.13 dB | 0 dB |
| 22:24:48 · leave 20 W setting | 15.06° / 19.90° | 1,524 / 1,304 | −1.47 dB | +0.98 dB | 2.44 dB |
| 22:25:32 · last both above 10° | 10.01° / 14.38° | 1,827 / 1,561 | −5.15 dB | −3.66 dB | 1.49 dB |
| 22:26:28 · last common sample | 5.04° / 8.78° | 2,218 / 1,915 | −9.59 dB | −9.59 dB | 0 dB |

Values and differences are rounded independently. The 15° settings on
opposite sides have almost the same uplink range. Their downlink ranges
differ by about 730 km and the combined levels by about 6 dB. At the
overhead dip, a 5° tilt with an unfavorable heading can deepen the
relative loss to **25.53 dB** in this model. Both policies already use
35 W there. A true antenna null has no finite worst-case power remedy.
At low elevation, unmeasured obstructions can move the worst point to
a part of the pass where the two settings differ.

| Two-site minimum elevation | Samples | Minimum, stepped / fixed | Lower 10th percentile, stepped / fixed | Fixed gain at percentile |
|---|---:|---:|---:|---:|
| 5° | 507 | −9.59 / −9.59 dB | −7.18 / −6.41 dB | 0.77 dB |
| 10° | 392 | −8.13 / −8.13 dB | −3.33 / −2.23 dB | 1.10 dB |

Sort each policy independently and take rank `ceil(0.10 × count)`, starting
at one. The percentile comparison describes the weak tail of one pass.
It is not the power difference at one particular time. The 10° mask
is a sensitivity check for the reported tree line. No exact terrain
clearance, diffraction gain or fading distribution is known.

At or above the 8.75 W reference the two curves give **260 vs 310**
one-second samples. Fixed power reaches that level 26 seconds earlier
and leaves it 24 seconds later. The 37 samples below it around zenith
remain unchanged. At or above reference +3 dB, the counts are **173 vs
227**. These are potential signal levels, with no allowance for message
length, launch slack, receiver acquisition, occupancy or relay state.
They do not predict 50 or 54 more seconds of successful communication.

## Where the decibels go

At the same instant, raising nominal PEP from 19.95 W to 35 W multiplies
the uplink power by 1.754. The gain is `10 log10(35 / 19.95) = 2.44 dB`.
The analogous gain from 24.85 W is 1.49 dB. In the linear model the same
factor carries through to the downlink carrier. The two C/N₀ values
combine by adding their reciprocals in linear units, so the **end-to-end
improvement is also 2.44 dB**, counted once.

For example, at 22:18:24 the reference calculation gives the following
**theoretical** values. The weak downlink sets the combined level in
this model. Actual spacecraft input and output were never measured.

| Quantity | Stepped 19.95 W | Fixed 35 W |
|---|---:|---:|
| Satellite input | −112.18 dBm | −109.74 dBm |
| Uplink C/N₀ | 58.28 dB-Hz | 60.72 dB-Hz |
| Wanted downlink carrier EIRP | 1.44 mW | 2.53 mW |
| Ground receiver input | −146.99 dBm | −144.55 dBm |
| Downlink C/N₀ | 20.78 dB-Hz | 23.22 dB-Hz |
| Combined C/N₀ | 20.78 dB-Hz | 23.22 dB-Hz |

The link calculation uses the [same nominal gain, noise, patterns,
polarization and low-angle terms](README.md#reproduce-the-theoretical-comparison)
for both choices. The historical AO-73 model gives the reference
28.21 dB-Hz. The measured 100 Hz SNR at that opening was 4.87 dB.
The plot uses separate relative zeros for modeled C/N₀ and measured
tone-following SNR. The absolute scales are uncalibrated. The native
model saw no compression in either case. The [spacecraft RF design](https://rsgb.org/main/files/2020/01/201020_FUNcube-1_RadCom_November-2013.pdf#page=3)
has automatic gain control. A gain reduction, radio ALC or inadequate
audio drive could lower the realized improvement. The [observations](../comparison/README.md#can-the-power-steps-reveal-limiting)
cannot isolate any of these.

### Check against real returns

* At **11.78° TX / 16.34° RX**, 35 W yielded **1.94 dB SNR in 100 Hz**
  and failed native DATA acceptance. The proposed 24.85 W projects to
  **0.45 dB** if RF output scales linearly. The final weak return gives
  no evidence that either policy suffices there. The two 35 W diamonds
  are the [measured changes](../comparison/comparison.csv) relative to
  4.87 dB. The 13.20 dB swing between them exceeds the power-policy
  difference several times over.
* At **19.17° TX** on the earlier pass to Highland, 35 W completed.
  [Native receiver replays](README.md#does-the-1917-word-survive-the-proposed-step)
  with the corresponding 2.44 dB background increase completed twice
  in three perturbations. Another 3 dB left one completion. A marginal
  word can benefit from the extra power. This is one aligned recording,
  not a calibrated threshold. A few watts and a dependable 3 dB reserve
  remain unproven.

## VHF scaling and other geometries

Assume proportional scaling by 50/35 and round down to [nominal
IC-7100 steps](../../../../../../include/datapump/satellite/uplink.hpp).
[Icom](https://www.icomjapan.com/lineup/products/131/?open=4) rates
SSB at 50 W on 144 MHz and 35 W on 430/440 MHz.

| Local TX elevation | UHF profile | Scaled VHF profile | RF control on either band | Fixed maximum advantage |
|---|---:|---:|---:|---:|
| −5° to below 10°, 60° through 90° | 35 W | 50 W | 100% | 0 dB |
| 10° to below 15°, 30° to below 60° | 24.85 W | 35.5 W | 71% | 1.49 dB |
| 15° to below 30° | 19.95 W | 28.5 W | 57% | 2.44 dB |

This adds 1.55 dB of transmitter power at equal percent settings. It
does not predict a 1.55 dB advantage between satellites. Uplink frequency,
antenna response, relay characteristics and downlink noise change.
VHF is a separate example. No AO-73 antenna-gain declaration applies to it.

[All complete windows](windows.csv) use the same stations and archived
UTC day, at one-second resolution. The simulation uses the same vertical
shape with 0 dBi VHF TX broadside on RS-44 and the historical illustrative
−1.5 dBi UHF normalization on AO-73. RX uses 0 dBi broadside. The columns
below give the improvement in the minimum and lower decile from holding
the corresponding band maximum. Angles are the highest local TX elevation
within the stated two-site mask.

| Spacecraft · UTC start | Mask | TX peak | Fixed gain at minimum | Fixed gain at lower decile |
|---|---:|---:|---:|---:|
| AO-73 · 10:08:38 | 5° | 20.75° | 1.49 dB | 1.73 dB |
| AO-73 · 11:41:12 | 5° | 19.30° | 0 dB | 0 dB |
| AO-73 · 11:42:24 | 10° | 19.30° | 1.49 dB | 1.49 dB |
| AO-73 · 22:18:02 | 5° | 84.22° | 0 dB | 0.77 dB |
| RS-44 · 01:45:18 | 5° | 85.71° | 0 dB | 0.59 dB |
| RS-44 · 03:44:50 | 10° | 11.00° | 1.49 dB | 1.49 dB |
| RS-44 · 14:18:37 | 5° | 84.98° | 0 dB | 0.32 dB |
| RS-44 · 16:16:28 | 5° | 9.18° | 0 dB | 0 dB |

These are geometry examples. Windows cut by midnight are excluded.
Neither service nor eligibility was assumed for real operation. A
possible AO-7 overlap remains a separate exclusion in the proposal.
The earlier pass-specific gain estimate matters for [FUNcube uplink
guidance](https://funcube.org.uk/overview/). These calculations do
not qualify the settings on another antenna.

Rebuild [caps.cpp](caps.cpp) with the [study commands](README.md#reproduce-the-theoretical-comparison)
to write the extended [one-second table](ao73.csv) and [daily windows](windows.csv).
Run `python3 -B fixed.py` in this directory with Matplotlib to regenerate
the [figure](fixed.png) using the [plot source](fixed.py). The native
calculation rejects nonfinite or compressed daily reference links.
