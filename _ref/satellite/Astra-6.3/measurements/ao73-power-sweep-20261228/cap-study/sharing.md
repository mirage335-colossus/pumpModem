# Sharing a linear transponder with SSB callers

**Offline sensitivity study using the 28 December 2026 AO-73 geometry.**
Keep a useful Matrix link through clutter and near the vertical null while
limiting **how much and how long** the signal reduces the power of existing
calls. Brief excursions and a pass-long reduction have different costs.
No voice tolerance or required maximum duration has been established.
This rationale accompanies the [direct PEP proposal](README.md).
The application, radio and historical observations are unchanged.

**Prefer the steps over fixed maximum power for this sharing objective.**
Where an unexpected lobe might illuminate the satellite, the steps cut
instantaneous uncompressed Matrix demand by **43% at 15°–30°** and
**29% at 10°–15° and 30°–60°** at unchanged geometry. On the archived
high pass those savings cost [0.77 dB at the weak end of the link
distribution](fixed.md#the-weakest-portions) with the original upright
model and 5° mask. The schedule has no such protection below 10° or
from 60° up. A satellite with a sensitive receiver and high conversion
gain can still be dominated for minutes.

## What another caller could experience

![Two busy-transponder sensitivity examples with different gains. Both power settings can reduce existing carriers for extended periods.](sharing.png)

These are **hypothetical stress cases**. In each panel other signals
request 90% of the reference output before translated noise. The two
panels use different gains to illustrate risks. Compare the two lines
within each panel. The [altitude comparison](#altitude-and-time-in-the-lobe)
holds the gain fixed. Uninterrupted DATA is a way to expose prolonged
loading, not a record of what was sent. A short message occupies only
its actual part of a curve.

The following examples use one 507-second window, a stylized lobe
centered at 20° and the same 90% background. Pairs are **fixed 35 W →
stepped PEP**. The gain cases are the project's [existing alternatives](../../../relay-envelope.md#two-different-questions-about-gain).
Nominal uses an uncalibrated slope. The last two set the gain so the
entire translated idle noise band would demand 1% or 6.31% of reference
power under nominal conditions. These are separate sensitivity cases,
not measurements of the particular satellite.

| Relay model | Peak loss to another carrier | Seconds ≥1 dB | Longest run ≥1 dB | Seconds ≥3 dB | Peak Matrix share of available output |
|---|---:|---:|---:|---:|---:|
| Nominal | 0 → 0 dB | 0 → 0 | 0 → 0 | 0 → 0 | 1.93% → 1.10% |
| Nominal +13 dB gain | 1.10 → 0.50 dB | 51 → 0 | 28 → 0 | 0 → 0 | 30.0% → 19.6% |
| 1% idle noise | 3.57 → 2.27 dB | 318 → 270 | 123 → 95 | 91 → 0 | 60.0% → 46.1% |
| 6.31% idle noise | 9.81 → 7.69 dB | 496 → 496 | 496 → 496 | 452 → 417 | 89.9% → 83.6% |

**The two fairness measures can disagree.** With the 1% idle case but
other signals requesting only 25%, the profile uses at least half the
available output for 141 seconds while the peak additional carrier loss
is just 0.16 dB. It uses idle capacity. At 90% demand, the same profile
never takes half yet causes up to 2.27 dB loss. A maximum percentage
alone cannot distinguish these conditions.

For existing signals plus forwarded noise requesting fraction `b` of
available power, and Matrix requesting fraction `m`, the [native
shared limiter](../../../../../../include/datapump/satellite/noise.hpp)
gives

```
added loss to existing carriers (dB) = 10 log10(max(1,b+m) / max(1,b))
Matrix fraction delivered           = m / max(1,b+m)
```

The denominator in the loss calculation removes compression that was
already present. At `b = 0.91`, 1 dB additional loss occurs at
`m ≈ 0.349`, 3 dB at `m ≈ 1.085`. These lines are comparison levels.
The carrier loss applies throughout the common gain path, including
listeners outside the intended contact area. A narrow emission can
therefore affect users elsewhere in the passband. It does not by itself
identify how many listeners are present or their loss of intelligibility.

If fraction `f` of the listener's pre-existing noise is forwarded by
that same transponder and the rest stays local, a common carrier loss
of `A` dB costs `10 log10(f + (1−f) × 10^(A/10))` dB of SNR. At 3 dB,
that is 3 dB for local noise alone and 1.75 dB for equal noise contributions.
The model omits intermodulation, adjacent-channel effects and dynamic AGC.
The [FUNcube RF board description](https://rsgb.org/main/files/2020/01/201020_FUNcube-1_RadCom_November-2013.pdf#page=3)
reports roughly two seconds of AGC decay. Quiet gaps may not restore gain
immediately. The [recordings](../comparison/README.md#can-the-power-steps-reveal-limiting)
cannot calibrate the payload response or other callers' attenuation.

## Ground plane and elevation uncertainty

The [operator-supplied illustration](finite-ground-plane.png) credits
Stutzman & Thiele (1981, Fig. 9-30). The PNG preserves the original
input to this qualitative comparison. Its drawing and scale were not
independently calibrated.
Its quarter-wave monopole sits on a disk six wavelengths across.
The polar angle is measured from zenith. A maximum near θ = 70° means
**20° above the horizon**. [Georgia Tech's monopole example, p. 5](https://propagation.ece.gatech.edu/ECE4370/notes/ANT6.pdf#page=5)
discusses edge diffraction and the elevated peak. No absolute gain
or sidelobe depth was read off the illustration. Roof, feed line,
radials, other elements and electrical length can change the [actual
pattern](../../../antennas-and-local-channel.md).

Use the same illustrative −1.5 dBi peak gain for all UHF cuts to isolate
shape. The original [half-wave vertical](station.hpp) and a constant
upper envelope bracket several plausible behaviors without bounding the
actual installation. Three synthetic lobes use
`max(−12, −3 × ((elevation − center)/10°)²)` dB relative to peak.
These are sensitivity functions, not electromagnetic simulations.
With 1% idle noise and 90% other demand on the high pass:

| TX response | Peak other-carrier loss, fixed → stepped | Seconds ≥3 dB, fixed → stepped |
|---|---:|---:|
| Lobe at 12° | 2.09 → 1.28 dB | 0 → 0 |
| Lobe at 20° | 3.57 → 2.27 dB | 91 → 0 |
| Lobe at 32° | 5.33 → 4.30 dB | 134 → 85 |
| Upright half-wave | 3.91 → 3.04 dB | 194 → 20 |
| Broad response with no zenith null | 8.91 → 8.91 dB | 317 → 242 |

The lobe center need not be the time of greatest demand. Slant range
shortens as the satellite climbs and the schedule steps up at 30°.
If the expected zenith null fills in, the shortest path also receives
maximum drive. An unexpected 3 dB of path gain would put 19.95 W about
0.56 dB above the input predicted for 35 W on the original path. On
that stronger path the steps still save 2.44 dB relative to using 35 W
there. In the 20° example removing just the generic uplink
clutter penalty increases stepped time at ≥1 dB from 270 to 318 seconds.
Antenna gain, clutter and real satellite gain can all differ from these
examples. The historical gain estimate and [FUNcube guidance](https://funcube.org.uk/overview/)
must be checked separately for another station or pass.

## Altitude and time in the lobe

Compare ideal circular passes each peaking at 20° with identical UHF
payload, antenna cuts and traffic. From 5° up to 20° and back to 5°,
the 550 km and 1,350 km tracks have 495 and 869 one-second samples.
They spend **221 and 425 seconds** at 15° or higher. At culmination the
ranges are 1,294 and 2,697 km. Distance alone costs the higher spacecraft
**6.38 dB** at its input. Greater altitude can lengthen exposure while
reducing its strength. A larger footprint also permits more distant
stations to share the same passband.

| 20° lobe, 90% traffic | Peak loss at 550 km, fixed → stepped | Peak loss at 1,350 km, fixed → stepped |
|---|---:|---:|
| Nominal | 0 → 0 dB | 0 → 0 dB |
| 1% idle noise | 2.97 → 1.82 dB | 0.63 → 0.21 dB |
| 6.31% idle noise | 8.88 → 6.83 dB | 4.01 → 2.67 dB |

In the higher, more sensitive example the stepped drive removes all 365
seconds at ≥3 dB but still leaves **597 consecutive seconds at ≥1 dB**.
The strongest reduction in peak loss and the shortest sustained loss
need not coincide. None of these synthetic cases represents a specific
future spacecraft.

## How to compare with SSB

[ARRL Table 5.4](https://www.arrl.org/files/file/Technology/RFsafetyCommittee/RF%20Exposure%20and%20You.pdf#page=55)
uses 20% and 40% as illustrative conversational SSB duty factors without
and with heavy processing. These are [exposure estimates](../../../courtesy-operators.md#a-voice-comparison).
They include syllabic variation during transmission and do not establish
voice tolerance for compression. At equal gain and 35 W PEP the examples
average 7 and 14 W while keyed. At **19.95 W**, continuous Matrix DATA
still averages about **4.55 and 1.54 dB more**. The VHF 28.5 W step
relative to a 50 W PEP voice station gives the same ratios.

At unchanged geometry, 19.95 W DATA occupying about 35% or 70% of the
comparison interval matches those two voice energies. Neither energy
equality nor equal PEP reproduces the same AGC history. Long interleaved
trains may tolerate partial fades, but interleaving does not release
power during active tones. Actual quiet intervals and transmitter
occupancy matter.

**Future Auto choice.** Keep the direct settings for a candidate link.
Before a new relay inherits them, check its specific guidance, uplink
overlap including AO-7, plausible gain and duration of added loss to
other signals. Prefer a shorter successful train or another opening if
a long one could depress the passband. The same carrier can be strong
at the satellite while its own destination has poor geometry. A weak
return alone cannot justify increasing drive. A useful field check is
a stable independent passband signal before, during and after short
identified bursts at fixed RX gain, with nearby off-air controls and
calibrated forward RF. Track both the depth of any dip and recovery time.

## Reproduction

[360 paired cases](sharing.csv) · [Native calculation](sharing.cpp) ·
[Plot](sharing.py) · [Archived elements](../orbits/AMSAT-GP.kvn)

Use the [existing development libraries](README.md#reproduce-the-theoretical-comparison)
and Matplotlib. Run these commands from this directory.

```bash
set -euo pipefail
root=../../../../../..
tmp=$(mktemp -d)
c++ -std=c++20 -O2 -Wall -Wextra -Werror -I"$root/include" sharing.cpp \
    "$root/build/dev/libdatapump_satellite.a" "$root/build/dev/libdatapump_orbital_files.a" \
    -o "$tmp/sharing"
"$tmp/sharing" | python3 -B sharing.py
```

The summary contains 360 paired comparisons. `fixed=0` uses direct PEP.
`traffic` is pre-limit demand from other signals in units of shared
reference output. Forwarded noise is added by the native budget.
`clear=1` removes only the planning clutter loss. Both cases keep 3 dB
polarization loss. `mean_demand` and `peak_demand` are uncompressed
fractions. `peak_share` is delivered Matrix power divided by available
power. Counts and longest runs use one-second samples, with `half`
referring to at least half the available output. They assume a
memoryless shared limiter, full availability and no independent AGC
recovery model. The native program checks the two equations at every
sample. The plotting stream contains the 20° lobe, 90% traffic cases
with the planning clutter loss.

The historical window uses the same SGP4 orbit, sites and two-site
5° mask as [the earlier study](fixed.md). The hypothetical tracks use
a nonrotating spherical Earth (6,371 km), circular motion with
μ = 398600.4418 km³/s², a 5° TX mask and no destination mask. For radius
`r`, Earth radius `R` and peak elevation `e`, the closest geocentric
angle is `acos((R/r) cos e) − e`. Its cosine times `cos(t √(μ/r³))`
gives the instantaneous geocentric separation cosine. Only satellite
quantities are used here. Ground receiver geometry does not enter the
shared gain calculation.
