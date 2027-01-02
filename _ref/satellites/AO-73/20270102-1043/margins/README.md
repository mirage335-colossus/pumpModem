# AO-73 margin on the 2 January 2027 Cedar Park pass

**The Fort Worth recording had very little spare decoding margin.**
The ordinary Data Pump GUI recovered `ab3pi` from both the
[unaltered web audio](../desktop/FW-raw-gui.png) and
[a copy with 0.254 dB measured additional noise penalty](noise/desktop/final.png).
With six fresh sequences the native receiver completed **4/6 at 0.10 dB,
3/6 at 0.25 dB, 0/6 at 1 dB and 0/6 at 3 dB**. A few tenths of a dB
mattered. Even 0.10 dB was unreliable. This updates the initial
[single-seed finding](../README.md#frequency-tolerance-and-usable-margin)
while preserving both of its GUI misses. The test does not establish a
sharp threshold, a guaranteed positive reserve or the satellite's
standalone uplink or downlink margin.

[![Five-calendar desktop replay, 0.25 dB design loss](noise/desktop/final.png)](noise/README.md)

## Three different quantities in dB

1. **Receiver tolerance.** The [paired test](noise/README.md) changed
   only the saved Fort Worth audio with known broadband noise and common
   attenuation. Every new trial covered the full capture and the same
   public 286.72 s calendar. The ordinary GUI checked a prespecified
   selection from the successes with all five Auto calendars. It showed
   [the correct word and UTC address](noise/desktop/info.png) and
   [the reason for completion](noise/desktop/reason.png). Its 0.254 dB
   result is one measured example. Other draws missed at smaller losses.
   For this recording, treat a reliable 3 dB spare margin as unsupported.
   The six outcomes per level are too few to estimate a precise reliability
   curve. They reuse one realization of the propagation and receiver chain.
2. **Received tone energy.** From the [224 visits](../strength/fine/visits.csv),
   using opposite visits to fit frequency and summing powers before taking
   ratios, Fort Worth had **+4.28 dB in 20 Hz, +1.76 dB in 48 Hz**.
   At Loveland those were +2.83 and +0.49 dB. Loveland's
   [desktop replay](../desktop/LV-raw-gui.png) missed. These estimates
   use the known tone pattern offline. They include the actual web radio's
   filter, noise and gain control. They do not measure signal level in dBm.
3. **Scheduler prediction.** At the actual opening, the [native reconstruction](planner/README.md)
   gives a **6.70 dB** whole-word margin for the broadcast reference,
   **3.70 dB above the requested 3 dB reserve**. With Fort Worth geometry
   it predicts 9.78 dB and with Loveland geometry 5.66 dB assuming the
   standard verticals, typical noise and normal relay gain. These are
   predictions for assumed stations. The IC-7100 was simplex. Actual
   receiving stations were different web radios.

### How optimistic was the forecast?

The following comparison uses `apparent C/N₀ = SNR + 10 log10(width in Hz)`.
It assumes locally flat noise and depends on the fraction of wanted energy
inside the measurement band. The final column subtracts the planner's
**17.46 dB-Hz** waveform requirement as a diagnostic. This comparison
cannot supply the blind receiver with a fitted track or remove acquisition,
interference, integration and distribution losses.

| Site and method | Apparent or modeled C/N₀ | Difference from model requirement |
|---|---:|---:|
| Fort Worth, forecast | 27.24 dB-Hz | +9.78 dB |
| Fort Worth, recorded 20 Hz | 17.29 dB-Hz | −0.17 dB |
| Fort Worth, recorded 48 Hz | 18.58 dB-Hz | +1.12 dB |
| Fort Worth, recorded 96–128 Hz | 18.70–18.72 dB-Hz | +1.24 to +1.26 dB |
| Loveland, forecast | 23.12 dB-Hz | +5.66 dB |
| Loveland, recorded 20 Hz | 15.84 dB-Hz | −1.62 dB |
| Loveland, recorded 48 Hz | 17.30 dB-Hz | −0.16 dB |

The [bandwidth sweep](aperture/README.md) recovers roughly 1.4 dB more
apparent energy in Fort Worth than the original 20 Hz measurement.
The two background choices converge to within 0.02 dB at 96–128 Hz,
about **−15.27 dB referred to 2.5 kHz**. The displaced control remains
far lower and is sensitive to the background choice. The wider estimate
still falls **about 8.5 dB below the Fort Worth forecast**. At Loveland
the 48 Hz comparison is about 5.8 dB below its forecast. These differences
compare distinct estimators on real, uncalibrated receivers with idealized
station assumptions. A universal 8.5 dB penalty or an 8.5 dB error in
downlink free-space loss is unjustified. No planner constants were changed.

## Antenna rotation, mismatch and spacecraft power

[![Measured site SNR, frequency residual and elevation](../strength/fine/downlink.svg)](../strength/README.md)

* **Rise versus set.** The operator recalled that the 2 m vertical might
  have been between the satellite and the 70 cm antenna on the rise,
  with a less favorable ground plane. In [11 elevation-matched pairs per
  site](sites/rise-set-matches.tsv), correcting just for receiver distance
  left a median setting advantage of 2.50 dB at Fort Worth and 2.07 dB at
  Loveland. Using the [full modeled change](planner/changes.tsv) instead
  left −0.34 and +4.60 dB. This sensitivity to the assumed receive patterns
  makes a single common loss from rotation impossible to estimate here.
  Coupling or a pattern change can occur with little change in SWR.
* **Scale of a possible loss.** The [radio record and calculations](station/README.md)
  distinguish a peak SWR code of 113/255 from an actual ratio. An ideal
  change from 1.5:1 to 2:1 would cost 0.33 dB at constant incident power.
  The station did not measure that change. In a linear path, recovering
  1 dB over the entire rising leg would add **0.59 dB**
  to the pooled 48 Hz word at Fort Worth, or **0.23 dB** if confined to
  the first minute. The [calculation](station/exposure.tsv) holds background
  and gain fixed. It does not equate RF changes with post-recording noise.
* **Around 10:53:56.608 UTC.** In the 10.24 s bin nearest the predicted
  80.95° peak, Fort Worth, Loveland and Blumenort fell 6.34, 3.34 and
  3.24 dB relative to their two adjacent bins in 48 Hz. Inverse-square
  distance changes on both legs predict at most 0.11 dB difference here.
  The [native model](planner/bins.tsv) already assumes a broad overhead
  loss, but misses the brief dip. Fort Worth's two frequency estimates
  agreed within 12 Hz on only half the center windows. The [site evidence](sites/README.md)
  is compatible with a sharper vertical null, fading, shared tracking error
  or a relay change. A 10.24 s minimum cannot stand in for word energy.
* **Satellite output.** Of [24 distinct housekeeping frames](spacecraft/frames.tsv),
  11 fell in DATA. The warehouse's indicated forward power had a median of
  158.5 mW then and 43.3 mW beforehand, including 206.9 mW before keying.
  The nearest observation to the dip was 169.4 mW, 1.608 s earlier.
  The [telemetry analysis](spacecraft/README.md) preserves both possible
  power field labels and the timing limits. The PA serves beacon and other
  traffic together. There is no clear sampled collapse or measurement
  of this carrier's power. A low or variable share remains possible.

## What to carry forward

Use the integrated word and actual pass-end decision for link validation.
Retain the [failed and successful tracking IF checks](../desktop/README.md)
alongside the native noise trials. An extra frequency offset can move
signal energy through a non-flat receive filter even when the digital
search covers the offset. The web audio proves reception through a
changing residual of about +1.9 to +3.2 kHz in this case. It cannot
qualify every VHF IF setting. Record antenna positions, a synchronized
forward/reflected power trace and an independent calibrated receiver
reference in comparable future passes to separate the candidate causes.
The working desktop, decoded scratch PCM and noise copies can be removed
after hash checks. Keep the measurements and originals for reproducible
cross-pass comparisons.

The [original archive](../README.md#recordings-and-provenance) contains
all nine web sites, including incomplete captures, and the timing, orbit,
station and replay evidence. Its [445-entry manifest](../SHA256SUMS) is
unchanged. This addendum has a [separate manifest](SHA256SUMS).
From the repository root, verify both with the following commands.

```sh
r=_ref/satellites/AO-73/20270102-1043
(cd "$r" && sha256sum --quiet -c SHA256SUMS)
(cd "$r/margins" && sha256sum --quiet -c SHA256SUMS)
```
