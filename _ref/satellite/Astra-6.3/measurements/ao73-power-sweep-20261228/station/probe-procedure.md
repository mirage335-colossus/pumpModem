# AO-73 interleaved Matrix power sweep

The offline model uses the AMSAT orbital snapshot in this directory and
the Cedar Park estimate 30.5052° N, 97.8203° W, 240 m. The candidate
29 December pass clears 10° from 11:31:44 to 11:38:14 UTC and peaks at
25.8° at 11:35:01 UTC. Refresh the elements and recompute if the selected
window or observing site changes. The [offline output](probe-plan-20261229.txt)
gives individual public opening times, predicted LSB dial and Doppler,
geometry, proposed CI-V power settings and physical quiet intervals.
The plan verified native waveform rendering and calendar arithmetic. USB
drive, RF output and relay operation require checks during the pass.

- Verify the independent receiver is recording continuously with a known
  tuning trajectory and stable gain. Favor Fort Worth and Alamogordo for
  simultaneous visibility. Capture a wide downlink including clear bands
  around the nominal 145.958 MHz channel. Log receiver timing source,
  transport delay, continuity, gain/AGC, filter and any retuning. Require a
  verified active relay and a clear channel before any probe. A beacon alone
  does not confirm a relay. Keep UTC correction separate from per-receiver
  sample alignment.
- The existing short public profile encodes lowercase `ab3pi` as word
  1004, with FEC channel 0, 31.25 Bd, 62.5 Hz spacing, three copies, and
  exactly 147,456 audio frames at 48 ksample/s. Use verified −8 dB PCM
  on both paired codec channels at every setting, USB MOD 44, LSB-D
  on the inverting 435.142 MHz uplink, and nominal USB downlink at
  145.958 MHz, allowing uncertain transponder translation. Hold digital
  amplitude, audio placement, filter, sideband and recording gain
  constant. Confirm that the final −8 dB readback matches both channels.
- Use one initial 35 W reference if the supervised purpose requires it
  and the uplink limits permit it. Use 17.5 W as the repeated reference,
  with the lower steps in order 8.75, 7, 4.9, 4.9, 7 and 8.75 W. Every low
  step sits between adjacent 17.5 W references. The last planned row is
  a silent control. The nominal steps of 35, 17.5, 8.75, 7 and 4.9 W
  map to 100%, 50%, 25%, 20% and 14%, or CI-V values 255, 128, 64, 51
  and 36. Relative to 17.5 W, the lower steps are −3.01, −3.98 and
  −5.53 dB in nominal power. Reference failures invalidate their paired
  comparisons. Abort or skip openings for existing traffic, lost capture,
  a changed radio, an unconfirmed return to RX or excessive relay loading.
- Allow a full DATA slot and five consecutive physical quiet slots
  after each opening, ending 18.432 seconds from the DATA start. The
  24.576-second opening cadence gives another 6.144 seconds before the
  next DATA start. Do not place test tones or identification in a
  quiet slot. For this single short supervised sequence, the plan leaves
  a final CW AB3PI identifier after the last DATA quiet slots and before
  the silent control. Log its actual timing and retain any identified
  transmission whose follow-up opening must be omitted.
- Use one exclusive native `Rig` and one paired PCM lease. After each
  DATA playback drains, call `Rig::finish_transmit()` and verify RX.
  Keep the same split, mode, band group, and active radio session. While
  unkeyed, set the next `RigPlan::tx_power_watts` and Doppler-corrected
  dials with `Rig::tune(plan, true, false)`. The native power update
  verifies the previous setting, applies the new value through CI-V and
  reads it back. Compare `rf_power_level()` with the planned raw value
  and recheck the mixer and USB MOD. Prepare audio and radio settings
  within the quiet interval while maintaining RF silence. Call
  `key_transmit` with a fresh explicit authorization check for each
  opening only after the required quiet interval. Skip an opening if
  verification is late. Finish in RX, restore the mixer and release the
  borrowed settings once at the end. A keyed Doppler update may change
  frequency within the band while holding power fixed. Changes to RF
  power while keyed are rejected by the native rig.
- Use a conservative upper bound on conducted peak envelope power from
  the radio rating, a justified estimate, or a measurement. Confirm a
  conservative upper bound on net antenna gain toward the spacecraft
  along the used azimuths and elevations. In dBW, EIRP is
  conducted power plus net gain. The station cap must satisfy the applicable
  operator guidance after uncertainties. The operator's 5 W into 7 dBi
  reference is about 25 W EIRP or 14 dBW. At nominal 35 W and the upper
  −1.5 dBi net gain declared for the 28 December test, the estimate is
  24.8 W EIRP with negligible headroom. Re-establish the gain bound
  for the new geometry and apply measurement uncertainty before relying on
  that estimate. Absolute RF watts and per-leg margins require calibrated
  measurements. Confirm station compliance and supervision before enabling TX.
- Log UTC PTT/readback/data/ID intervals, opening and word address, RF
  dials, audio drive and mixer/USB MOD, power setting, external PEP if
  available, sparse Po/ALC/SWR/Vd, capture gaps and geometry. Extract
  relative signal and noise versus UTC, calibrated C/N0 if available,
  receiver frequency residual, and unmodified full native decode and
  quiet-slot outcomes. Preserve the captured audio or IQ and show gaps as
  gaps. Receiver detector scores are dimensionless.
- Compare local pairs only when references are present and receiver gain,
  capture geometry, interference and passband state support the comparison.
  A lower-power decode establishes observed delivery at that setting and
  opening. Repeats and a measured C/N0 reserve support a margin estimate
  for similar conditions. Use a controlled receiver-side noise degradation
  of captured trials to estimate a decoder margin where the C/N0 measurement
  and capture justify it. A low miss with neighboring successes is limited
  bracketing evidence. A missing high reference, capture drop, changed gain,
  or unverified relay gives no threshold. Separate uplink input, onboard
  output and path margins require an RF/receiver calibration and an
  independently characterized relay transfer curve or telemetry.

The checker has no hardware operations. The proposed cadence fits the offline
slot and geometry constraints. Actual CI-V and PCM timing at this cadence is
unmeasured.
