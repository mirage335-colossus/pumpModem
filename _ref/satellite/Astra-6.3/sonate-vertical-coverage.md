# SONATE-2 with ground verticals

**Simulation study · 28 December 2026 UTC**
Satellite Tunnel, native C++ receiver. No radio was keyed. The calculations
assume the digipeater is active and willing to repeat the packet. Coverage
depends on both ground sites. A packet heard at a very low angle does not
mean enough time remains to receive a page.

## What is known

* The [University of Würzburg operating page](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/)
  gives 145.825 MHz, half duplex, 1,200-baud AFSK, AX.25 via DP0SNX and
  **500 mW transmitter output**. A greeting is sent every two minutes
  when active. The published schedule is dated and includes interruption
  for SSTV. Do not infer today's availability from a TLE, CW reception or
  a historical activation.
* The [flight report, sections 2 and 4](https://www.dglr.de/publikationen/2024/630218.pdf)
  identifies VHF TT&C as the amateur service hardware, shows the antenna
  arrangement and confirms deployment. The spacecraft initially rotated at
  roughly 5°/s, slowing naturally. The team commissioned three-axis
  attitude control and used Sun pointing to address cold batteries.
  The nominal simulation holds an inertial orientation over a pass.
  A separate 5°/s case revisits the early flight rate. Neither specifies
  the actual commanded attitude on a particular day. The approximately
  200 daily APRS messages reported during early operations cannot determine
  the local contention rate on a later pass.
* These sources do not specify a measured VHF gain pattern, delivered
  EIRP as a function of look direction, effective polarization, APRS
  packet error curve, exact greeting length or reply timing. The model
  varies influential unknowns. It does not estimate an always-on duty cycle.

## Model and scope

The [two-leg model](../../../src/tunnel/sonate.cpp) propagates both sites at
the start, middle and end of their respective packets. It uses SGP4 with
the selected local orbit and any applicable correction. The reference
experiment uses the bundled NORAD 59112 elements from revision `ca773eb7`
at 2026-12-24 10:08:48.387 UTC and seven subsequent days. The two ground
sites coincide at 30.5052° N, 97.8203° W, 240 m for the Cedar Park test.
This models two nearby users. The graphical simulator also accepts a
separate receiving site. Staggered visibility at separated sites can
substantially shorten the window.

* Use 50 W ground TX, ground verticals with net 0 dBi broadside gain
  including feed loss, outdoor RX, and −164 dBm/Hz input noise density.
  The assumed station noise is 10 dB above a room-temperature thermal
  floor. One stress case adds 13 dB of indoor attenuation on reception.
* Use a common linear VHF element on the spacecraft as a proxy. As in
  the [SO-50 field study](so50-vertical-coverage.md#field-model-and-limits),
  take short-dipole directivity 1.5 and project both antennas transversely.
  Here the assumed spacecraft loss is 2 dB. The 500 mW PA then gives
  315 mW total radiated power, a maximum modeled EIRP of **473 mW** and
  roughly 355 mW median directional EIRP for uniform attitudes. EIRP
  excludes ground polarization and path loss. The receive projection
  combines both patterns and polarization once. A vertical has a zenith
  null. Buildings, multipath, vehicle bodies and real antenna patterns can
  move or fill it.
* Draw an isotropic antenna axis and independent spin axis **once** per
  trial. Rotate in inertial space, accounting for Earth rotation. Retain
  the sign of field amplitude through nulls. Use free-space range loss
  plus the existing low-angle allowance, 6 dB at the horizon falling
  quadratically to zero by 30°. Use 5 vertical TECU below the spacecraft
  with a 350 km thin shell and an aligned dipole magnetic field, following
  [ITU-R P.531-16, equation 4](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.531-16-202509-I%21%21PDF-E.pdf#page=7).
  Both unit sight lines point outwards. Reverse the rotation in the
  downlink projection. Zero and 20 TECU are comparison cases. These are
  assumptions about propagation, without a measured ionosphere.
* A full packet has to survive the uplink. Use the weakest sampled
  received power, treating a sign crossing as a null. The illustrative
  logistic acceptance curve has midpoint −113 dBm and scale 1.5 dB.
  A 12 kHz bandwidth, 6 dB noise figure and 14 dB carrier/noise allowance
  put the midpoint near −174 + 40.8 + 6 + 14 = −113.2 dBm. The actual
  spacecraft receiver could differ. A captured packet starts a new
  fixed-power downlink after an assumed 350 ms turnaround.
* Any overlap of the exchange with an assumed one-second greeting every
  120 s or competing occupancy suppresses the reply. Assume 4% occupied
  time in a randomly placed block per 173 s, with a new position in each
  block. Packet losses can exceed that fraction because the entire
  exchange must be clear. The combined stress case uses 5°/s rotation,
  5 dB spacecraft loss, −108 dBm capture midpoint and 10% occupancy.
  A silent service yields no replies. Competing traffic is represented
  by erasure, without simulating a colliding waveform.

## Airtime and pass peaks

The production page planner needs 40 whole 6.68 s exchanges at 50× or
60 at 100×. The geometric lower bounds below assume the full pass is
available, with no late start, extra clock/orbit guard or extra blocked
edges. To measure the boundary, move the test station east and west
in longitude at the same latitude until the highest track of the week
just fits. This keeps the satellite motion physical. These two artificial
station locations do not bracket all possible ground tracks.

| Horizon mask | Longest Cedar Park window | Cedar Park passes fitting 50× | Lowest fitting peak | Boundary peaks on shifted track | Cedar Park passes fitting 100× |
|---|---:|---:|---:|---:|---:|
| 0°, ideal geometric horizon | 545.7 s | 26/26 | 2.66° | 2.39–2.49° | 20/26 |
| 5°, clear | 414.9 s | 14/20 | 14.61° | 10.08–10.23° | 3/20 |
| 10°, trees or roofs | 319.7 s | 8/14 | 28.13° | 23.84–24.18° | 0/14 |
| 15°, obstructed | 251.7 s | 0/13 | — | no fit | 0/13 |

For 100× over 5°, the boundary peaks were 39.93–41.54° and the lowest
fitting Cedar Park peak was 40.75°. A 9.82° peak gave 263.5 s above
5°, less than the 267.2 s needed at 50×. Favor actual overlap time over
a hard-coded peak cutoff. The GUI retains the default 10° vegetation
mask and offers an explicit 5° alternative. The ideal 0° case is a
diagnostic lower bound outside those operational choices.

## Instantaneous RF screen

![Modeled packet opportunities with vertical antennas](calculations/sonate-coverage.svg)

Use all rising and setting crossings of each integral elevation in the
week and 512 seeded orientations per crossing. Count each crossing
equally. Higher angles have fewer tracks. Use nominal 2.193 s uplinks and
2.021 s replies rendered by the packet generator, with elevation at the
reply midpoint. A 24 dB-Hz C/N₀ screen is motivated by the
[obstructed USB-D trials](../../../docs/satellite-tunnel.md#simulation-and-evidence).
It is a convenient comparison, not a measured packet threshold. Downlink
alone asks whether a hypothetical emission clears that screen. Both
requires actual modeled regeneration, with greetings and other users
included. Adding 13 dB receive loss raises the equivalent screen to
37 dB-Hz. Counts pool correlated geometry and are descriptive.

| Elevation | Samples | Median potential C/N₀, dB-Hz | Downlink alone | Both | Both, 13 dB extra loss | Both, combined stress |
|---:|---:|---:|---:|---:|---:|---:|
| 1° | 26,624 | 37.5 | 89.6% | 60.8% | 38.1% | 25.3% |
| 2° | 26,624 | 38.4 | 90.6% | 63.5% | 42.4% | 30.2% |
| 5° | 20,480 | 40.8 | 92.9% | 68.3% | 50.5% | 39.7% |
| 10° | 14,336 | 44.3 | 95.2% | 74.7% | 61.6% | 52.4% |
| 15° | 13,312 | 47.1 | 96.5% | 77.9% | 68.0% | 59.4% |
| 20° | 8,192 | 49.3 | 97.4% | 80.0% | 72.8% | 64.9% |
| 30° | 7,168 | 51.8 | 98.0% | 81.6% | 76.4% | 66.6% |
| 45° | 2,048 | 52.6 | 98.1% | 82.3% | 77.4% | 70.4% |
| 60° | 2,048 | 51.3 | 98.2% | 80.9% | 74.5% | 66.1% |
| 75° | 2,048 | 46.7 | 96.8% | 75.3% | 67.3% | 58.7% |
| 85° | 1,024 | 37.7 | 90.9% | 48.0% | 34.8% | 22.4% |

As an engineering convention, the first five consecutive 1° bins clearing
80% for both legs began at **20°**. No bin reached 90%. Combined stress
never reached 80%. This is not a recommendation to wait until 20° to
start a page. Multiple exposed exchanges let a coded message survive many
individual misses. The modeled high-angle decline is particularly severe
because both verticals have the same overhead null.

For a separate whole-page screen, give the existing erasure projector
only those repeated exchanges above the threshold. At the 10.23° peak
over 5°, these are counts of algebraically feasible **50-bit** pages
in 256 orientations. Each column assumes perfect surviving stripes.

| Variation | 24 dB-Hz | 27 dB-Hz | 37 dB-Hz |
|---|---:|---:|---:|
| Steady, 50 W, 5 TECU | 250 | 249 | 226 |
| 5°/s rotation | 256 | 256 | 240 |
| Zero Faraday rotation | 231 | 230 | 202 |
| 20 TECU | 256 | 256 | 244 |
| 5 W uplink | 199 | 196 | 157 |
| Combined stress | 214 | 206 | 95 |

Changing orientation or polarization can break up long nulls even when
it reduces per-exchange capture. In this geometry, more changes sometimes
help the code. Do not infer a general advantage for tumbling or high TEC.
The simplified screen can overstate reception. For example it indicated
254/256 feasible at the 24.18° boundary under combined stress, yet a
complete waveform trial there failed with 19 recovered stripes.

## Complete receiver trials

The [native page trial](../../../tests/tunnel_sonate_wave.hpp) uses the
shared dictionary, a freshly initialized public unsigned page, actual
packet lengths and a regenerated frame with different flag padding and
initial phase. The channel applies the signed field envelope to the
FM signal before receiver noise and the USB-D filter. Allow a residual
+43 Hz offset and alternating ±1 Hz/s drift after nominal tracking.
The receiver searches ±450 Hz. It gets no sent message, ordinal or
C/N₀ hint. Capture boundaries are supplied around each returned frame.
No raw uplink demodulator, arbitrary continuous background scan, real
turnaround jitter or hardware response is tested. Exact read-only
delivery once is success. All other outcomes count as misses.

The first eight runs per case use seeds 1–8 for the physical scenarios,
with separate noise draws and fresh page initialization. The two main
50× boundary cases also use seeds 9–32. The table reports successes
over attempts. A dash means untested. These are small conditional
samples, not measured probabilities or a best-case radio specification.

| Ground case | Rate | Peak | 10 bits | 18 bits | 50 bits |
|---|---:|---:|---:|---:|---:|
| 0° mask, shifted station | 50× | 2.49° | 7/8 | — | 7/8 |
| 0° mask, Cedar Park | 50× | 2.66° | — | — | 7/8 |
| 0° mask, shifted, combined stress | 50× | 2.49° | — | — | 1/8 |
| 5° mask, shifted station | 50× | 10.23° | 8/8 | 8/8 | 30/32 |
| 5° mask, shifted, 5°/s | 50× | 10.23° | — | — | 8/8 |
| 5° mask, shifted, combined stress | 50× | 10.23° | — | — | 7/8 |
| 5° mask, shifted, 13 dB indoor loss | 50× | 10.23° | — | — | 7/8 |
| 5° mask, shifted, HF Best | 50× | 10.23° | — | — | 8/8 |
| 5° mask, Cedar Park | 50× | 14.61° | 8/8 | — | 8/8 |
| 5° mask, shifted station | 100× | 41.54° | 8/8 | — | 8/8 |
| 5° mask, Cedar Park | 100× | 87.48° | — | — | 8/8 |
| 10° mask, shifted station | 50× | 24.18° | 8/8 | — | 32/32 |
| 10° mask, shifted, combined stress | 50× | 24.18° | — | — | 7/8 |
| 10° mask, shifted, HF Best | 50× | 24.18° | — | — | 8/8 |
| 10° mask, Cedar Park | 50× | 28.13° | — | — | 8/8 |
| 10° mask, Cedar Park, combined stress | 50× | 28.13° | — | — | 8/8 |

At 10.23° combined stress seed 2 lost three exchanges to greetings,
six to contention and fourteen to uplink failure. Seventeen came back
and fifteen stripes were detected. The indoor miss at seed 3 had 23
returns and fourteen detections. No increase in ground power recovers
a reply lost entirely on the receiving side. Treat the projected
height thresholds as guidance about pass selection, without discarding
useful shoulders or inferring actual availability.

## Reproduction

From the repository root, run the following commands.

```sh
./build.sh test tunnel
build/dev/test_tunnel_sonate --survey
build/dev/test_tunnel_sonate --page 5 edge 50 10 1 steady
build/dev/test_tunnel_sonate --page 5 edge 50 50 2 stress
build/dev/test_tunnel_sonate --page 10 12 50 50 1 steady
```

Arguments after `--page` are mask in degrees, zero-based pass index
for that mask or `edge` for the eastward boundary, divider, source bits,
seed and scenario. Scenarios are `steady`, `spin`, `stress`, `indoor`,
`hf`, `inactive`, `low-power`, `high-tec` and `no-rotation`. Only `hf`
adds the 0.1 Hz / 0.5 ms two-ray channel. Cedar Park indices in the
table are 12 at 0°, 14 and 7 at 5°, and 12 at 10°. The command exits
0 on delivery, 1 on a miss and 2 on invalid input or a contract error.
Different packet initialization can move a marginal result. New bundled
elements change the pass indices and bounds. For this exact geometry
use the element snapshot identified above.
