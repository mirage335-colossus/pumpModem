# Matrix Auto TX power by elevation

**Implementation update.** The [operating profile](../../../docs/matrix-satellite.md#choosing-tx-power)
now uses the five UHF values below and **50 / 35 / 30 / 35 / 50 W** on VHF.
Matrix and Legacy interpolate in watts over **5°** on opposite sides of
each boundary. The [default Matrix courtesy](../../../docs/matrix-satellite.md#average-power-courtesy)
skips possible AO-7 uplink overlap and reduces the envelope only for a
deliberate FO-29 target. FM and Tunnel use a flat 50 W Auto setting.
GEO uses a fixed setting starting at 100 mW. The evaluation below
preserves the original stepped model, the earlier VHF scaling and the
then-current demand-based baseline. Its graphs and comparisons do not
measure the implemented ramps or establish a safe EIRP.

---

**Evaluation only · AO-73 observations from 28 December 2026 UTC.**
For a station with an uncertain vertical antenna, the five steps are a
promising way to preserve reception through difficult parts of a pass
while reducing the depth and duration of attenuation for other callers.
**The evidence does not establish a reliable few-watt setting, a 3 dB
reserve throughout 10°–30°, or a safe common default for new satellites.**
The [operating application](../../../docs/matrix-satellite.md#choosing-tx-power)
still uses [demand-based Auto](automatic-demand.md) and separate audio courtesy.

## What the proposal would do

Local **transmitter elevation** directly selects the radio peak envelope
power (PEP) for the supplied waveform. No second reduction for range,
antenna gain, transponder demand or courtesy is applied. Active coded
Matrix FSK stays close to its peak in the ideal model. Ramps and quiet
intervals still reduce energy. The VHF alternative scales the UHF
requests by 50/35. The table gives the IC-7100 settings after rounding
down to whole percentages of each band's maximum.

| TX elevation | UHF request → setting | Scaled VHF setting | Why use this step? | Seconds in band on the high pass |
|---|---:|---:|---|---:|
| −5° to below 10° | 35 → 35 W | 50 W | Allow for distance and the uncertain tree line. | 56 |
| 10° to below 15° | 25 → 24.85 W | 35.5 W | Retain some clutter allowance just above the tree line. | 66 |
| 15° to below 30° | 20 → 19.95 W | 28.5 W | Reduce demand where an elevated lobe may be strongest. | 161 |
| 30° to below 60° | 25 → 24.85 W | 35.5 W | Allow for falling vertical gain while slant range shrinks. | 144 |
| 60° through 90° | 35 → 35 W | 50 W | Allow for a zenith null. A filled null makes this step risky. | 80 |

Counts group the [507 one-second samples](measurements/ao73-power-sweep-20261228/cap-study/ao73.csv)
by local elevation while **both** Cedar Park and Alamogordo saw at least
5°. They describe available geometry, not actual airtime. The −5° lower
edge does not extend current eligibility. [Control steps and assumptions](measurements/ao73-power-sweep-20261228/cap-study/README.md#what-20-w-buys)
· [VHF scaling](measurements/ao73-power-sweep-20261228/cap-study/fixed.md#vhf-scaling-and-other-geometries)

## What was actually heard

The [station and orbit record](measurements/ao73-power-sweep-20261228/README.md#station-and-orbital-provenance)
identifies the IC-7100, separate verticals, no external amplifier and
estimated net gain no greater than −1.5 dBi toward AO-73 **for that pass**.
The seven evening trials used manual settings and full waveform drive.
The first two used −12 dB USB playback, the last five −8 dB.
[Meter readings](measurements/ao73-power-sweep-20261228/README.md#what-the-transmitter-meters-sampled)
separate DATA and Morse. Actual emitted PEP remains uncalibrated.

* **Delivery.** Aligned native replays completed `ab3pi` at 35, 17.5
  and 8.75 W. Neither 4.9 W opening gave a verified return. At the
  same mixer setting the move from 8.75 to 4.9 W cost 2.52 dB in nominal
  power while distance added another 2.32 dB uplink and 1.88 dB downlink
  loss. These trials cannot bracket a power threshold. A late 35 W
  return near 12° had identifiable structure but failed native DATA acceptance.
  [Field results and recordings](measurements/ao73-power-sweep-20261228/README.md)
* **Possible excess loss.** Between the two evening 35 W bursts,
  Matrix SNR in 100 Hz fell from 15.14 to 1.94 dB. Distance alone
  predicts a 13.07 dB drop, leaving **0.13 dB** unexplained. Ideal
  upright verticals predict 8.94 dB of gain recovery away from the null,
  leaving a **9.07 dB shortfall** instead. Neither residual is a tree
  loss measurement. Do not add it to a model that already charges clutter.
  [Measured versus predicted SNR and sensitivity checks](measurements/ao73-power-sweep-20261228/comparison/README.md#how-much-depends-on-the-antenna-model)
* **Fade tolerance.** At fixed geometry 19.95 W adds 3.58 dB over
  8.75 W if RF and relay output scale linearly. One of three
  [8.75 W replays with 1 dB more background](measurements/ao73-power-sweep-20261228/analysis/noise-replay.md)
  already missed. Replacing 24 of 96 tones in a stronger Highland word
  gave three completions with periodic losses and none with one continuous
  gap. The [40 replay trials](measurements/ao73-power-sweep-20261228/fade-study/README.md)
  used only two words. They give no fixed allowance for interleaving.
  The graphs test the proposed 3 dB goal against one successful opening.
  The planner's [default 13 dB reserve](../../../docs/matrix-satellite.md#choosing-tx-power)
  is a separate input to the forecast.

## Why the whole pass matters

![Modeled stepped and fixed power over the high pass, with the two measured 35 W returns](measurements/ao73-power-sweep-20261228/cap-study/fixed.png)

The curves compare combined carrier-to-noise density with the model at
the 8.75 W success. The diamonds use changes in recorded SNR from that
same burst. The reference has an unknown decoding margin.

| Question | What changes the decision? |
|---|---|
| Which end is weak? | At about 20° TX, RX elevation was 9.71° rising and 24.79° setting. The modeled combined link differed by **5.49 dB** at the same setting. The strongest upright sample was around 39.5° TX on descent. A weak destination can coexist with a strong uplink. [Two-leg geometry](measurements/ao73-power-sweep-20261228/cap-study/README.md#geometry-can-outweigh-all-five-steps) |
| Does maximum power fix the weakest part? | On the 84.24° pass both policies already used 35 W in the model at the deepest overhead and setting fades. Fixed 35 W raised the lower decile by 0.77 dB and added 50 samples at or above reference. Stepping saved about 26% nominal RF energy for uniform airtime. Neither count measures completed messages. [Weakest intervals](measurements/ao73-power-sweep-20261228/cap-study/fixed.md#the-weakest-portions) |
| Does the pass ever reach a different band? | A window peaking below 10° stays at full power throughout. For the 19.30° AO-73 example, fixed power improved the minimum by 1.49 dB with a 10° mask and by zero with a 5° mask. A low pass cannot test the zenith correction. [Complete windows](measurements/ao73-power-sweep-20261228/cap-study/windows.csv) |
| Does higher orbit mean more loading? | At equal 20° peak elevation, simulated 550 and 1,350 km passes spent 221 and 425 seconds above 15°. The longer range weakened peak satellite input by 6.38 dB. Evaluate duration and strength separately. [Controlled altitude comparison](measurements/ao73-power-sweep-20261228/cap-study/sharing.md#altitude-and-time-in-the-lobe) |

The reported 5°–10° tree line varies with bearing. A [terrain height](terrain/README.md)
cannot identify a clear path, shadow, reflection or diffraction. A
[low-angle Morse return](measurements/ao73-power-sweep-20261228/comparison/README.md#what-the-other-pass-adds)
at 6.93° RX accompanied a Matrix DATA miss. Polarization, satellite
attitude, noise and [local scattering](antennas-and-local-channel.md)
can also change during a pass.

An irregular ground plane, electrically short or long elements, and
collinear sections can move gain between elevations. In the [supplied
finite-disk illustration](measurements/ao73-power-sweep-20261228/cap-study/finite-ground-plane.png),
70° from zenith means 20° elevation. It supplies no calibrated station
gain. A 5° tilt can move a deep null across culmination. Conversely, a
filled null puts full power on the shortest path. The first actual 35 W
burst came **41 seconds after culmination**. The overhead behavior and
the [alternative antenna cuts](measurements/ao73-power-sweep-20261228/cap-study/sharing.md#ground-plane-and-elevation-uncertainty)
remain model predictions.

## Sharing and future adoption

Against fixed maximum power the middle steps reduce uncompressed demand
by 29% or 43% at a cost of 1.49 or 2.44 dB on a linear link. Against
[current Auto](measurements/ao73-power-sweep-20261228/cap-study/README.md#direct-settings-versus-current-auto)
the direction can reverse. At 20° the AO-73 example goes from a modeled
7 W active mean to 19.95 W, **up 4.55 dB**. The proposed profile does
not always reduce loading relative to today's software.

Evaluate the **extra attenuation of existing signals** and its longest
uninterrupted duration across the shared passband. In one busy 20°-lobe
simulation with 90% pre-existing signal demand, the steps removed all
91 seconds of ≥3 dB loss but left up
to 95 consecutive seconds of ≥1 dB loss. A higher-gain case left 496
consecutive seconds at ≥1 dB. The nominal case gave zero. These are
[sensitivity comparisons](measurements/ao73-power-sweep-20261228/cap-study/sharing.md#what-another-caller-could-experience),
not observed loading or limits for intelligible speech. Constant-envelope
DATA can demand more sustained output than [SSB voice](courtesy-operators.md#a-voice-comparison)
even at lower PEP. A low activity rating cannot establish available
headroom or exclude [gain control or compression](measurements/ao73-power-sweep-20261228/comparison/README.md#can-the-power-steps-reveal-limiting).

### Checks before adopting the profile for a linear LEO relay

1. Review spacecraft guidance, actual net gain and the full occupied
   uplink. The proposal excludes possible AO-7 overlap independently
   of courtesy, including Doppler, uncertainty and both input modes.
   Do not automatically extend the profile to new satellites, FM or GEO.
2. Compare both ends over the whole message. The radio holds RF power
   fixed during playback. Check [step crossings and launch slack](measurements/ao73-power-sweep-20261228/cap-study/README.md#eligibility-and-timing-for-a-future-implementation).
   Prefer a better opening or shorter successful train if sustained
   loading would impair others.
3. Use the [repeat measurement plan](measurements/ao73-power-sweep-20261228/comparison/high-pass-protocol.md)
   to compare calibrated RF steps and complete messages on both sides
   of culmination. Monitor a stable independent signal before, during and
   after each burst. Record gain recovery, missed calls and successes.
   Until then, keep the proposed curve separate from the operating defaults.
