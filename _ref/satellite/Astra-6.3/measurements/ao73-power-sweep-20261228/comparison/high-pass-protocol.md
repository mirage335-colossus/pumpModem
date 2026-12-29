# AO-73 high-elevation power sweep

**Proposed field experiment.** Choose a pass that crosses the steep part of
the transmitting vertical's pattern, ideally near its tilted zenith null.
Record from before geometric rise until after set. Repeat the same descending
sequence from the first usable low-elevation opening, through culmination and
back down to the last usable opening. Sample both sides even if one is much
weaker. A pass peaking near 10° samples only the low-angle path.

The [28 December evening test](../README.md) captured both independent SDRs
through the full pass. The first 35 W reference came 41 s after the 84.24°
culmination, by which time elevation had dropped to 59.56°.
The seven keyed trials included Morse IDs and one descending series. They
left large changes in geometry between levels and no continuous tone ramp.
The [29 December candidate schedule](../station/probe-plan-20261229.txt)
checks interleaved Matrix openings at a peak elevation of 25.8°. Its timing
and waveform checks do not cover the tone transitions proposed here.

## One cycle

1. At the highest permitted reference power, send lowercase `ab3pi` on the
   public Matrix calendar. Select a short profile expected to give an outdoor
   omnidirectional receiver ample reserve at the edges of the pass. Verify
   this expectation with ordinary complete decodes and measured noise margin.
   The demonstrated starting profile is Public Amateur, FEC 0, word 1004,
   31.25 Bd, 62.5 Hz spacing, three copies and 3.072 s of DATA. Retain the
   same rate, copies, DATA amplitude and filtering at every level. Recompute
   each opening's native schedule and waveform for its UTC address.
2. Leave the five following satellite slots quiet. Then send a short
   straight tone at a fixed spacecraft frequency, following Doppler. Hold
   the upper level briefly, decrease power to one third and hold the lower
   level. Mark the transition, settling time and both plateaus. At the next
   eligible DATA opening send the same callsign at the lower power.
3. Repeat the quiet interval, tone descent and callsign until the first
   level below one tenth of full power. Preserve the faintest tone windows
   even when they disappear into noise. After the last quiet interval,
   restore the reference and start the next cycle. The returning high
   reference tests whether the path still works after a low-level miss.
   Record partial cycles at the edges.

Here “3× reduction” means **divide RF power by three** at each transition,
an ideal drop of 4.77 dB. For a 35 W reference the native whole-percent
control rounds each ideal target down independently. Recompute the table
if the reference changes. [Control mapping](../../../../../../include/datapump/satellite/uplink.hpp)
· [CI-V encoding and session behavior](../../../../../../src/satellite/rig.cpp)

| Level | Ideal RF target | RF POWER | CI-V raw | Nominal setting | Relative to full |
|---|---:|---:|---:|---:|---:|
| Full | 35 W | 100% | 255 | 35 W | 0 dB |
| 1/3 | 11.67 W | 33% | 84 | 11.55 W | −4.81 dB |
| 1/9 | 3.89 W | 11% | 28 | 3.85 W | −9.59 dB |
| 1/27 | 1.30 W | 3% | 8 | 1.05 W | −15.23 dB |

The last nominal step is below the IC-7100's specified 2 W UHF lower
endpoint. Log any measured output, zero indications or power floor there.
The register and raw Po values alone cannot establish those wattages.
[IC-7100 power evidence](../../../ic7100-power.md)

## Radio and timing

Prepare the **whole pass before rise**. Refresh the orbital elements,
verify UTC synchronization and station location, predict each site's
geometry separately, and start independent receivers with a noise baseline.
The operator confirms applicable station constraints. Use a clear channel
and monitor relay loading and frequency drift. The FUNcube team's
5 W into 7 dBi corresponds to about 25 W EIRP. The operator's −1.5 dBi
maximum net gain for the December pass gave an estimated 24.8 W EIRP at
35 W. Check the gain bound and measurement uncertainty for the new geometry.
[FUNcube operations](https://funcube.org.uk/overview/)
· [Power decisions during a pass](../../../../../../docs/matrix-satellite.md#power-decisions-during-a-pass)

The December reference used 435.142 MHz nominal LSB-D up, 145.958 MHz USB
down and a 1,531.25 Hz audio reference. The local FM display was the
receive-only wide IF mode. The half-duplex IC-7100 cannot record its own
simultaneous return. Capture the full transponder and, where feasible,
simultaneous 145.935 MHz telemetry. [Station procedure](../station/probe-procedure.md)

Use one exclusive native radio session and paired audio lease. Keep the
playback gain and USB MOD fixed. For the earlier descending series they were
−8 dB and 44/255. The present rig allows same-band Doppler updates while
keyed and requires confirmed RX for RF POWER changes.

- For a **continuous descent**, hold the RF control fixed during the tone
  and use a calibrated audio envelope. In a linear chain a power ratio of
  1/3 requires an amplitude ratio of 1/√3. Check actual RF versus time for
  ALC, compression and settling. Then match the following DATA power by
  changing the hardware setting while unkeyed. Keep the DATA drive fixed.
- For a **stepped descent**, end the upper tone, release PTT with
  `Rig::finish_transmit()`, confirm RX, then apply and verify the next
  power and dial through `Rig::tune(plan, true, false)`.
  Rekey the same tone at the lower level. Record the interruption as
  a gap. Bench-check timing and actual RF response for the chosen method.

For one 3.072 s word, reserve 15.360 s of observable quiet after DATA.
The earliest tone is therefore 18.432 s from the opening. Eight slots
between openings leave 6.144 s for the tone, power handoff, settling and
keying checks. Increase the spacing by whole slots if needed. At this
illustrative cadence one four-level cycle occupies 98.304 s. Near the
zenith null the path can change substantially even within one step. Use
the adjacent tone plateaus for local comparisons and compute geometry at
each sample. Keep tones and Morse AB3PI identification outside the five
quiet slots. The receiver
must actually score those slots. Preserve any additional capture tail and
log skipped openings and gaps. [Satellite completion](../../../../../../docs/matrix-satellite.md)

## Measurements and interpretation

- Preserve timestamped audio or IQ, receiver gain and AGC state, tuning,
  packet gaps, power readbacks, PTT and waveform times, measured forward
  and reflected power where available, and native DATA and COMPLETE
  outcomes. Record antenna tilt and azimuth, ground plane, tree lines and
  terrain horizons. Keep rising and setting tracks separate.
- Measure fixed-band tone power and nearby noise repeatedly within each
  plateau and along the ramp. Fit frequency and timing from strong returns
  and check weak levels in predicted windows against off-tone controls.
  Report detection limits for unresolved points when supported. Selecting
  the strongest noise peak at each step biases low-power results upward.
  Keep a 100 Hz series for comparison to the [earlier Morse measurements](../analysis/analysis-methods.md).
  For example, save nonoverlapping 100 ms measurements throughout each
  tone, with synchronized RF and nearby noise readings. Keep the raw
  audio for finer analysis. Mark the noise crossings and retain negative
  linear excess estimates before converting positive values to dB.
  Adjacent windows through a single fade are correlated.
- Correct for both changing slant ranges, elevation patterns and receiver
  noise. Compare measured RF steps with received changes in dB. Repeatable
  flattening at high drive warrants checking spacecraft gain control, ground
  ALC, receiver AGC and forwarded noise. Separate transient and settled
  windows, since the published transponder AGC decay is about two seconds.
  A low FT4 activity rating cannot establish available output headroom.
  [FUNcube transponder design](https://rsgb.org/main/files/2020/01/201020_FUNcube-1_RadCom_November-2013.pdf#page=3)
- A tone can survive below the threshold for Matrix delivery. Qualify Auto
  margins with repeated complete callsigns, including the lower-power
  transitions, and report the geometry and uncertainty. Separating satellite
  input from its output contribution needs an independent relay calibration
  or a suitable simultaneous measurement. The available telemetry reports
  aggregate PA power and command-receiver RSSI. [Telemetry limits](../analysis/telemetry-methods.md)
