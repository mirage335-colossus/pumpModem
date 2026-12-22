# FT4 calls during overlapping TO-108 and JO-97 passes

**Cedar Park, Texas · 21 December 2026 evening CST · 22 December UTC**

The IC-7100 indicated output on all 29 attended plays of `CQ AB3PI EM10`.
**No independent reception was confirmed.** There was no decoded incoming
FT4 or FT8 message to answer. The transmitter test below helps separate
message encoding from the still unmeasured radio and relay path.

## What the station did

The station used vertical antennas without an external amplifier. A native
diagnostic ran the [Legacy controller](../../../src/gui/legacy/controller.cpp),
[satellite panel](../../../src/gui/legacy/satellite_panel.cpp) and
[radio monitor](../../../src/satellite/monitor.cpp) from revision
`2894c3cfd427e624142020d0b00f091920872121` with the offline guard enabled.
CI-V and the radio's USB audio codec were connected directly. The instrumented
receive path also passed the same audio to the satellite detector. The
second and third transmit runs added a temporary upper limit to the power
returned by the panel's Auto calculation. No reporting client was part of
the radio process.

| Relay | Predicted visibility UTC, 0° horizon | Peak UTC | Elevation | Element age | FT4 plays |
|---|---|---|---:|---:|---:|
| TO-108 · 44881 | 04:04:33–04:17:24 | 04:10:58 | 60.1° | 1.4 d | 3 |
| JO-97 · 43803 | 04:12:38–04:23:23 | 04:17:59 | 69.9° | 1.8 d | 26 |

These are SGP4 predictions for the Cedar Park site using the
[compiled elements](../../../src/satellite/elements.cpp) at that revision
(epochs 26354.82238147 and 26354.41881063 respectively). Reception began
on TO-108 around 04:08:30. The single radio switched to JO-97 during the
overlap. [AMSAT](https://www.amsat.org/live-linear-satellites/) has
reported TO-108 cycling roughly two seconds on and five seconds off.
That pattern would interrupt any 5.04 s FT4 burst. We did not establish
its duty cycle during these calls.

The [paired dials and inversion calculation](legacy-satellite-presets.md#translating-a-search-window-to-a-moving-radio-dial)
use USB-D on receive and LSB-D on transmit. Nominal receive/transmit
dials in MHz were 145.917000/435.288000 for TO-108 and
145.857000/435.118000 for JO-97. We tried JO-97 receive trims of 0,
−1,200 and −1,850 Hz, with the opposite change on the uplink. At
04:18:00 the JO-97 prediction gave about 477 km range and roughly
169 Hz/s magnitude of uplink Doppler rate at 435.118 MHz, from the
range rates half a second either side. Even a small tracking delay
could matter. We have no independent RF trace of the residual.

## The local record

The [per-call observations](measurements/jo97-to108-20261222/calls.csv)
span slot starts 04:11:37.500–04:22:22.500 UTC. Each call was initiated
individually. Parity is the index of the 7.5 s slot modulo two, starting
with zero at UTC midnight. Elevation, azimuth and Doppler-adjusted dials
are panel samples at request time. They can precede the slot by several
seconds. The target is the nominal radio setting. Po and ALC are the
last displayed raw peaks for that play on the 0–255 scale.

| Relay | Nominal target | Plays | Raw Po | Raw ALC |
|---|---:|---:|---:|---:|
| TO-108 | 1.75 W | 3 | 3–4 | 44–45 |
| JO-97 | 3.85 W | 3 | 33–34 | 48 |
| JO-97 | 7 W | 7 | 64–66 | 43–45 |
| JO-97 | 14 W | 10 | 108–113 | 13–20 |
| JO-97 | 21 W | 6 | 145 | 15–20 |

The first two rows used the 2 and 4 W choices with radio step rounding.
The last three used Auto with temporary ceilings of 7, 14 and 21 W.
The 7 W group included culmination. The six 21 W requests occurred
on the descent at 17.3° or lower. Power, geometry, tone and time
changed together. These are neither calibrated watts nor measurements
of the fraction of shared spacecraft output in use. There is no basis
here for raising the [modeled demand target](automatic-demand.md).

The host reported synchronized time with a sampled offset of about
−16 ms. Each send checked the kernel clock state. All 29 calls produced
a CI-V PTT verification, a local text echo and a return to listening.
The logged verification event ranged from 248 ms before to 130 ms after
the slot boundary. The [scheduled ramp](../../../include/datapump/legacy/session.hpp)
starts 452 ms after that boundary. The listening status returned
5.576–5.799 s after the boundary. These are controller observations.
USB latency, actual RF timing and transmitter spectral quality remain
unmeasured. A simplex radio also misses its own return and can lose
part of a reply during turnaround or a tracking change.

The radio reported USB MOD 44/255. Playback used 100% application
amplitude with the USB mixer at 116/128 (−12 dB), then restored
105/128 (−23 dB). After the tracker closed, two CI-V reads showed PTT
off. The restored dial was 435.605013 MHz USB-D with split enabled.
USB disconnected before a separate quiet 440 MHz FM park could be set.

**Software follow-up.** [Legacy Satellite](../../../src/gui/legacy/satellite_panel.cpp)
now retains the serial worker's release outcome when tracking stops.
The [memory-only transport tests](../../../tests/test_satellite_monitor.cpp)
exercise a successful restore, a failed VFO write and release without
restoring. The [panel tests](../../../tests/test_satellite_legacy.cpp)
also change the dial externally and check that the warning survives
refresh without overriding the operator's dial. A successful restore
refers to the saved session settings. It cannot establish quiet parking,
continued physical RX or the state after a later USB loss. Check the
radio locally if the result is uncertain.

## Time available to hear a reply

For each CSV row, subtract the UTC slot start from the request,
PTT verification and return-to-listening timestamps. The median
request preceded the slot by 5.408 s. The narrowest lead was 1.851 s,
only 53 ms above the [nominal FT4 selection cutoff](rs44-auto-field.md#the-direct-radio-timing-budget)
of 1.798 s before the boundary. The latest PTT verification was
322 ms before the planned first audio sample. The earliest and latest
listening status changes left 2.376 s and 2.153 s respectively before
the following slot's nominal first sample at 7.952 s. A status change
does not timestamp the first usable receive sample.

The TO-108 calls occupied one even and two odd slots. The JO-97 calls
occupied 15 even and 11 odd slots. Within each relay, the 27 successive
start-to-start intervals were 15 s (11), 22.5 s (9) and 30 s (7).
The other interval was a 67.5 s change of target. No consecutive pair
used adjacent 7.5 s slots. This left a potential reply slot after
each CQ. It does not prove uninterrupted coverage of that slot.
For example, at 15 s spacing the planned next capture release is
15 + 0.452 − 2.250 = 13.202 s, only 210 ms after a nominal reply
ends at 7.5 + 0.452 + 5.040 = 12.992 s. A late caller, settling,
an audio gap or decoder reset could matter. Preserve actual sample
boundaries before concluding that all replies could have been decoded.

Near JO-97 culmination, a hypothetical 0.2 s delay at 169 Hz/s would
leave about 34 Hz of instantaneous uplink error. Compare the FT4 tone
spacing of about 20.83 Hz. A steady displacement can still be found
by frequency search. Steps or changing errors within the burst pose
a different problem. This is a sensitivity example, with no measured
retune delay or resulting decode loss for this pass.

## Independent checks and limits

* The receive searches included live FT4 and FT8 with Doppler correction
  and historical search in the later JO-97 runs. The auxiliary detector
  counted 3, 28 and 15 power events in the three attended runs. Those
  events may include repeated energy from one source or local interference.
  No remote message was recovered. No receive audio was retained from
  these passes for further replay.
* At 04:27:41 UTC, over five minutes after the final play, a separate
  [PSK Reporter query](https://pskreporter.info/pskdev.html) for sender
  AB3PI over the preceding hour returned zero reception reports.
  The query used `senderCallsign=AB3PI&flowStartSeconds=-3600&noactive=1`.
  It left the default locator filter in place, so reports without a
  locator could have been missed.
  [OscarWatch's JO-97 list](https://www.oscarwatch.org/spots/passes?satellite=JO-97)
  still ended with the 01:42 UTC pass. TO-108 was absent from its selector.
  These are snapshots of incomplete volunteer reporting. A silent list
  cannot distinguish missing coverage, relay loss, tuning error or failure
  to decode.
* For a separate **offline encoder check**, we regenerated the CQ with
  [Data Pump's FT4 transmitter](../../../src/legacy/ftx.cpp) at first
  audio tones of 1,460, 1,480, 1,740 and 2,130 Hz. In each 60,000-sample
  8 kHz slot, 3,616 silent samples preceded the 40,320-sample waveform.
  We zero-padded the remainder, resampled with libsamplerate medium sinc
  to 12 kHz, and rounded after multiplying by 14,000 for mono signed
  16-bit PCM. WSJT-X `jt9 -5 -p 7 -w 0 -m 1 -f TONE -F 80` decoded
  `CQ AB3PI EM10` at each requested tone with displayed DT of −0.0 s.
  The decoder SHA-256 was
  `b4e0ea1c2a5781c9ec455904d55078081f2733676bfebd73a5eead613c85d2ac`.
  This verifies clean baseband interoperability at the intended
  [FT4 timing](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf). The samples
  bypassed the USB device, RF path and transponder.

The [earlier JO-97 receive study](jo97-live-reception.md) remains useful
evidence for downlink acquisition. Neither it nor this run measures
the uplink gain. A time-stamped independent receiver recording of a
known transmission could distinguish a displaced or drifting return
from an absent decode. A measured forward power trace would separately
test how the local Po readings relate to delivered RF.
