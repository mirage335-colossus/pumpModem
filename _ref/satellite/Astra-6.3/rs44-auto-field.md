# RS-44 return pass with higher FT4 drive

**22 December 2026, 03:10–03:26 UTC** · Cedar Park, Texas · 21 December evening local time

The useful result is a reproducible response of the IC-7100's **local
output indicator** during real FT4 audio. There was **no confirmed
AB3PI return or contact**. This run cannot identify an uplink threshold,
the spacecraft's gain, or the fraction of its RF supply actually used.

## Setup and evidence

An attended native diagnostic ran the Legacy controller, offline guard,
serial CI-V and paired USB audio. It used the station's vertical antennas,
no external amplifier and a nominal net gain of 0 dBi. The latter is a
model assumption. The [previous field study](rs44-legacy-field.md#choosing-a-receive-window)
gives the same element pair and RF translation. The elements were about
1.3 days old. Predicted peak elevation was 40.7° near 03:18:30 UTC.
Of the local passes checked, RS-44 was the only confirmed FT4 relay.

The [AMSAT frequency plan](https://www.amsat.org/two-way-satellites/rs-44/)
uses an inverting transponder. The Doppler-tracked USB-D receive dial
started from a satellite-frame reference of 435.610300 MHz, 1,700 Hz
below the nominal search preset. The corresponding LSB-D transmit dial
started from 145.994700 MHz. At zero range rate, first tones at 1,440 and
1,820 Hz put the signal at 145.993260 and 145.992880 MHz on the uplink,
respectively, and at 435.611740 and 435.612120 MHz on the downlink.
The software applied Doppler before forming the actual dials. These are
calculated frequencies. There was no independent measurement of the RF
spectrum, EIRP or passband placement.

The host reported synchronized time. A preflight sample showed about
18 ms offset. The controller used UTC and monotonic time checks. One
earlier request failed preflight without PTT. The [native timing code](../../../include/datapump/legacy/session.hpp)
targets the first FT4 ramp sample 452 ms after each 7.5 s slot boundary.
The [FT waveform](../../../src/legacy/ftx.cpp) spans 105 periods of
48 ms, including the ramps. The UTC slots below are reconstructed from
local playback events. They do not measure the RF start time after USB,
audio and radio latency. See also the [FT4 and FT8 protocol paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf).

## Transmission record

Each row had CI-V PTT verification and a local completed message.
CQ means `CQ AB3PI EM10`. The other messages were `NF3R AB3PI EM10`
and `AB9BH AB3PI EM10`. Elevation and power target are status samples
near local audio completion. Po and ALC are the **first available raw
peak indications after PTT verification** on a scale of 0–255.
Later polls can show a higher value. The radio's power control is a
nominal percentage of its band rating, without an inline wattmeter.

| UTC slot | To | Elevation | Target W | Raw Po | Raw ALC |
|---|---|---:|---:|---:|---:|
| 03:15:52.5 | CQ | 32.3° | 4 | 13 | 13 |
| 03:16:07.5 | CQ | 33.6° | 4 | 9 | 11 |
| 03:16:22.5 | CQ | 34.9° | 4 | 7 | 11 |
| 03:16:45.0 | CQ | 36.7° | 7 | 44 | 11 |
| 03:17:00.0 | CQ | 37.7° | 6.5 | 36 | 12 |
| 03:17:15.0 | CQ | 38.6° | 6.5 | 27 | 11 |
| 03:17:45.0 | CQ | 40.0° | 6.5 | 28 | 11 |
| 03:18:00.0 | CQ | 40.4° | 6 | 25 | 11 |
| 03:18:15.0 | CQ | 40.7° | 6 | 25 | 11 |
| 03:18:45.0 | CQ | 40.6° | 6 | 31 | 12 |
| 03:19:15.0 | NF3R | 39.7° | 6.5 | 31 | 12 |
| 03:19:45.0 | NF3R | 38.1° | 6.5 | 32 | 12 |
| 03:20:15.0 | AB9BH | 36.1° | 7 | 35 | 12 |
| 03:23:45.0 | CQ | 18.8° | 20 | 75 | 11 |
| 03:24:15.0 | CQ | 16.6° | 30 | 101 | 11 |
| 03:24:45.0 | CQ | 14.5° | 30 | 95 | 11 |
| 03:25:07.5 | CQ | 13.0° | 30 | 97 | 11 |

The first 13 transmissions used the previous controller build, first
at a 4 W limit and then the earlier Auto setting. After changing the
test harness, four individually initiated CQs used the revised controller
with a temporary additional ceiling of 20 W, then 30 W. These ceilings
were specific to this measurement. The latter three commands correspond
to 60% of the 50 W nominal VHF scale. The final two CQs used the lower
tone position again. The two programs closed normally. Both playback
channels were observed at 116/128 (−12 dB) during transmit and 105/128
(−23 dB) again in receive. USB MOD read 44/255. There was no physical
unplug or on-air test of unrestricted Auto, Matrix scheduling or the
Matrix courtesy envelope.

## What the higher settings tell us

The [nominal demand model](automatic-demand.md) gives about 1.4% of
RS-44's shared output for the 20 W test and roughly 1.5–1.9% for 30 W
as range increased. For example, at 3,000 km the assumed slope requires
337.7 W EIRP to request 20%. At 30 W and 0 dBi it predicts 1.78%.
Adding 13 dB to the assumed gain would make the same request about
35.5%. Neither 20% nor 85% was measured. Changing power, range, aspect,
tone and time together prevents attribution of an on-air result to
power alone. Do not infer a larger usable drive from a missing spot.

The [receiver transcript rows](measurements/rs44-20261222/return-ft4.csv)
contain 16, 5, 19 and 0 inbound FT4 lines from the listen, attended,
radio and bounded runs. Two display events in the first run each contained
a second decoded line. Each CSV row inherits its display event's time,
predicted elevation and planned RX dial. The tracked flag records the
display label. The CSV preserves the original underscores. These
timestamps can lag the RF by several seconds and are unsuitable for precise
Doppler fitting. The 40 lines include repetitions and tracked searches,
with 11 distinct message texts and four callsigns, AB9BH, N2YZH,
NF3R and WM6Y.
No remote FT4 message addressed AB3PI and no FT8 decode was established.
The local transcript prints sent text when PCM generation finishes. It
must be excluded from remote evidence. There was no simultaneous receive
path while keyed. By the higher-drive trial the last local FT4 activity
had already subsided. The receiver could miss replies during handoff.

The later [OscarWatch pass record](https://www.oscarwatch.org/spots/passes/1383)
listed KT8O as the only reporter, hearing NF3R and WM6Y. Its nine reports
covered 03:18–03:21 UTC. The higher-drive CQs came after this interval.
Neither the pass record nor the [PSK Reporter](https://pskreporter.info/)
AB3PI sender queries covering the preceding hour at 03:36:54 and
03:49:50 UTC showed a reception of this station. These public checks
ran separately from Data Pump.
Reporting coverage and station availability were unknown. Neither an
empty listing nor a local Po value establishes reception elsewhere.

The [Legacy handoff](../../../src/gui/legacy/controller.cpp) now reserves
the intended slot at the operator's request and keeps simplex RX active
until 2.25 s before planned audio. This includes 150 ms to release
capture and 2.1 s for the radio. The last four sends exercised that path.
A missed slot or a clock discontinuity cancels the send. This preserves
more of the preceding RX interval without guaranteeing an on-time decode.
An independently time-stamped recording of the return at a known station
and calibrated ground output would separate RF drive, timing and path
uncertainty better than additional local meter readings.

## Choosing a reply slot

**A CQ can be intelligible and a correctly timed reply can still miss
the caller.** Stations usually alternate between even and odd sequences.
For FT4, even slots begin at seconds 00, 15, 30 and 45 of a UTC minute.
Odd slots begin at 07.5, 22.5, 37.5 and 52.5. For FT8 use 00 and 30
versus 15 and 45. See the [WSJT-X guide, Tx even/1st](https://wsjt.sourceforge.io/wsjtx-main_en.html)
and the [protocol paper, pp. 5–6](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf#page=5).
When both radios are simplex, a call on the other station's transmit
parity risks finding it transmitting too.

### What the two RS-44 passes suggest

For the [first pass](measurements/rs44-20261222/ft4.csv), assign each
decoded FT4 midpoint to the enclosing 7.5 s UTC slot. A nominal midpoint
is 0.452 + 5.04/2 = 2.972 s into the slot. Filter on CQ and the **sender**
field. A call appearing as the addressee of another message is different
evidence.

* The first 11 N2YZH CQs were in even slots, through midpoint 01:23:17.965.
  The next 12 were in odd slots from 01:26:25.464 onward. Their tracked
  audio frequencies also moved from roughly 920 Hz to 1,360–1,401 Hz.
  The gap leaves the time and cause of the change unknown. Recheck
  parity and frequency from recent bursts even within the same pass.
* All 11 NF3R CQs had even parity. The [four addressed attempts](rs44-legacy-field.md#attended-uplink-attempts)
  to N2YZH at 01:30:00 and 01:30:45 and to NF3R at 01:31:22.5 and
  01:33:07.5 were opposite the respective **latest observed** CQ parity.
  That does not establish that either station was still listening.

For the [return pass](measurements/rs44-20261222/return-ft4.csv) only
display times survive. As a hypothesis, associate each recent CQ with
the slot that started roughly five to seven seconds before display.

| CQ sender | Display times UTC | Plausible CQ slot starts | Our intended reply slots | Comparison |
|---|---|---|---|---|
| NF3R | 03:18:58.522, 03:19:28.512 | 03:18:52.5, 03:19:22.5 | 03:19:15, 03:19:45 | Opposite |
| AB9BH | 03:19:36.295, 03:20:05.365 | 03:19:30, 03:20:00 | 03:20:15 | Same |

The AB9BH attempt could have coincided with another CQ. The second
display time is even 127 ms **earlier** than the nominal end of the
proposed burst. Display time cannot serve as an RF clock. Decoder latency,
historical search and a change in the remote station's behavior can all
invalidate this inference. There was no simultaneous recording. The
result warrants checking parity and does not explain all failed replies.

### The direct-radio timing budget

At revision `2894c3cf`, [Legacy](../../../src/gui/legacy/controller.cpp)
reserves the earliest feasible slot for a direct IC-7100 request. It
does **not** take the other station's slot into account.
[FtSlot](../../../include/datapump/legacy/session.hpp) requires 2.250 s
before the first audio sample, including 0.150 s to release capture.
For period T, ramp offset A and waveform length L, the latest selection
of the immediately following slot is at T + A − 2.250 seconds after
the current slot boundary. The nominal incoming waveform ends at A + L.

| Mode | T | A | L | Incoming end | Latest selection | Time left after waveform |
|---|---:|---:|---:|---:|---:|---:|
| FT4 | 7.500 s | 0.452 s | 5.040 s | 5.492 s | 5.702 s | **210 ms** |
| FT8 | 15.000 s | 0.500 s | 12.640 s | 13.140 s | 13.250 s | **110 ms** |

These ideal differences exclude clock offset, propagation, audio buffers,
decoding, display and operator reaction. The 50 ms
[handoff and clock checks](../../../src/legacy/session.cpp) are cancellation
guards. They supply no extra time to choose a slot and cannot establish
absolute UTC accuracy. The table describes the revised path. Earlier
diagnostic builds had different handoff behavior.

For example, after a CQ starting at :00, a request at :06 ordinarily
selects :15, on the caller's parity. A request at :16 instead targets
:22.5, if the pass and checks still permit it. Prefer a later opposite
slot to an unverified immediate reply. Leave room to hear the answer.
For a future reply control, attach a sample-derived UTC slot and uncertainty
to the selected decode, show the proposed opposite slot before commitment,
and decline to infer it from stale or ambiguous text. If that slot is
missed, retain the draft for a new operator decision. This is a design
recommendation, with no automatic retry or future-pass queue in Legacy.
See also the [measured simplex intervals](jo97-to108-field.md#time-available-to-hear-a-reply).

### Reply timing in Legacy Satellite

The follow-up implementation keeps the [original trial](#choosing-a-reply-slot)
separate from the [new operating procedure](../../../docs/legacy-modem.md#live-satellite-operation).
The operator chooses **Next available**, **Even** or **Odd**. Only a
Transmit click reserves a period. The controller keeps receiving until
the handoff, tracks the same pass and uses the same cancellation checks
as the original next-slot path. The preference never initiates a send,
retunes to a decoded caller or schedules a later pass. The operator
can use the same parity repeatedly or change it after a new CQ.

The [monitor](../../../src/legacy/monitor.cpp) dates the first ramp
sample from the segment origin and the detector's signed start index at
8 kHz. Corrected and historical windows add their own starting indices
before conversion. A negative segment index or disagreement above 50 ms
between accumulated samples and a block timestamp suppresses the time.
After a discontinuity the mapping stays invalid for the rest of that
segment. Previously delivered rows retain their original labels.
Capture jitter or accumulated clock drift can therefore cost timing
labels even when decoding continues.

The [transcript](../../../src/gui/legacy/ft_slots.hpp) subtracts the
mode's audio offset and tests the nearest period boundary. An absolute
residual above 1 s gives an unknown slot. This is a display heuristic,
well below half the shorter period. It is neither a protocol limit nor
a confidence interval. A whole-period clock error could give a convincing
wrong answer. A reply hint requires a current capture without reported
loss, an ordinary live detection and a display time from the estimated
start until two periods after the boundary. That last bound keeps a
delayed decode from suggesting a reply after another same-parity CQ
could have begun. It does not expire text already in the transcript.
Clock time at display can suppress a hint but cannot assign parity.
No sender identity, relay identity or future listening schedule follows
from the estimate.

#### Replaying the recorded slot times

The [D3 input and provenance](rs44-legacy-field.md#reproducing-the-short-comparison)
cover 287,748 samples or 35.9685 s. The [slot replay](calculations/rs44-ft-slots.cpp)
uses the production monitor with the logged block-end dates, no new
Doppler correction and the CPU search. It first processes every block
and then searches retained history before ending the segment. It waits
for each block to be consumed, so this measures decode and timing
behavior without testing real-time service. The six results below use
the same receive labels as the GUI. Residual is estimated ramp start
minus the nominal ramp start in that period, rounded to milliseconds.

| UTC boundary | Parity | Search | Message | Residual |
|---|---|---|---|---:|
| 01:28:45 | Even | Ordinary | `CQ NF3R FN20` | +60 ms |
| 01:28:52.5 | Odd | Ordinary | `CQ N2YZH FN22` | 0 ms |
| 01:29:00 | Even | Ordinary | `CQ NF3R FN20` | +60 ms |
| 01:29:07.5 | Odd | Ordinary | `CQ N2YZH FN22` | 0 ms |
| 01:29:07.5 | Odd | Ordinary | `KT8O N4ZWQ -16` | 0 ms |
| 01:28:45 | Even | History addition | `N4ZWQ WD0GOL R-10` | −36 ms |

Two transmissions can occupy one period. The last result was emitted
after later calls yet retained the earlier, even slot. Five ordinary
texts also occur in the original tracked detector log. The historical
addition and the tracked-only `N4ZWQ WD0GOL 73` differ, as in the earlier
comparison. These small residuals describe one receiver and one excerpt
using its recorded clock. They establish neither absolute UTC precision
nor a measured RF start for the local station. There is no FT8 in this
excerpt. Synthetic native tests exercise both modes.

To repeat with the Ninja development build, build `test_legacy_monitor_native`
and run from the repository root. The command links the existing native
libraries. It reads only the saved recording and timestamps.

```sh
cd build/dev
ref=../../_ref/satellite/Astra-6.3
tmp=$(mktemp -d)
libs=$(ninja -t commands test_legacy_monitor_native | tail -1 | sed -E 's/^.* -o test_legacy_monitor_native +//;s/ +&&.*$//')
c++ -std=c++20 -O2 -I../../include -I../../src "$ref/calculations/rs44-ft-slots.cpp" -o "$tmp/slots" $libs
base="$ref/measurements/rs44-20261222/d3"
"$tmp/slots" "$base.f32" "$base.samples"
rm "$tmp/slots"
rmdir "$tmp"
```
