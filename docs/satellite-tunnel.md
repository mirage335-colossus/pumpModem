# Satellite Tunnel

Choose **Satellite Tunnel** immediately after Fast Modem. It opens on
**Satellite** and starts receiving with **IC-7100 USB** as soon as the
previous modem releases the station. No callsign or transmit approval is
needed to listen. Opening Tunnel cannot authorize a transmission.

**Source** defaults to **Live audio** on Satellite, the Developer-only
**Live / Test** page and **Satellite Predictions → Satellite Tunnel**.
Choosing **Simulation** for an offline test switches all three views
until you change the source or restart. Sessions without hardware
access show live audio as unavailable and keep radio actions disabled.

**Packet callsign** follows the local Legacy station identity until you
edit or clear the field. You can open Tunnel directly. The existing Web of
Trust scan can infer a callsign when exactly one local identity has a
matching private key. A correspondent's public key alone never supplies a
station identity. If there is no compatible callsign, enter your own.
This sets only the outer AX.25 source address. Tunnel keeps the draft
independent and uses no separate callsign file.

## Current satellite support and power

Tunnel currently supports the ISS ARISS and SONATE-2 packet services
listed below. AO-129 / ERMINAZ-2U was removed from tracking, receive
and transmit selection because Data Pump has no safe receive path for
its native packet format. References to AO-129 below describe historical
development measurements only.

Tunnel Auto applies a fixed 50 W PEP station limit to supported FM,
digipeater and tunnel transmissions. The limit is independent of LEO
elevation. The common power menu also provides scaled Auto choices and
fixed PEP selections. The IC-7100 rounds Auto up to the first sufficient
whole-percent RF setting and fixed power down. The band rating caps
both, so a 50 W target gives at most 35 W nominal on UHF. Below the
first step the station must provide attenuation. Verify actual output
independently. See the [shared PEP choices](matrix-satellite.md#choosing-tx-power).

## Continuous reception

Read the [receiver evidence](satellite-tunnel-reception.md) for the six
field passes, the FM audio and original IF discrepancy, timing, interference
and receiver limits. The [waveform study](satellite-tunnel-waveforms.md)
covers printable AX.25 payloads, line concentration and matched filters.

Live reception resumes automatically after a send, cancellation or test.
Tunnel retries an unavailable input after a short delay. **Restart RX**
reopens the receiver. If the radio reports an unconfirmed PTT release or
restoration, check the radio before choosing **Retry RX**. An interrupted
send requires separate approval to resume. Open **Satellite Predictions**
or **Screensaver** to release the receiver.

Between predicted passes, the IC-7100 listens at the nominal downlink
when no reference or clock survey is due. Those samples cannot confirm
a quiet pass or update the orbit.

The waterfall adds each new row at the bottom and scrolls previous rows
upward. During transmission it shows the actual Bell 202 uplink audio
after the selected digital gain. The **TX audio** caption identifies the
source. The display drops partial FFT input across an interruption or a
change of direction. FM-D transmit and USB/IF receive share the same
1,024-sample FFT and 3.6 kHz display range, so switching back to listening
preserves earlier rows. Display samples cannot enter either receiver.
Unused history stays blank, including after **Clear received**.
The display reuses a fixed single-precision FFT and computes levels only
for the visible bins. Audio arrivals update the waterfall independently
of map and tuner repaints. **Map time** under either map previews the
next 24 hours. Drag to hold a time, then release to advance with the
station clock. Return to the left edge to follow live time. Previewing
cannot move an approved transmission or retune the receiver.

The scheduled receiver examines its last available positions when the
selected pass and its receive extension end. It can deliver only a page
that passes normal integrity checks. It never waits for quiet from an
unrelated relay. An incomplete set of positions can support an explicitly
approved continuation. It cannot authorize another transmission.
For a missed virtual exchange, compare the two stations'
[local Bug reports](virtual-transceiver.md#copy-a-virtual-bug-report).

For an independently tuned receiver, choose **Manual** under **Radio
control**. Select **Audio device** and, if needed, **Channels** in
Developer mode. The decoder runs continuously, including outside predicted
passes. **RF shift (Hz)** records the dial for display. Tune the radio
yourself and follow Doppler as needed. Manual starts in **USB-D** unless
you have explicitly chosen a scan profile. Manual cannot tune the radio, key
PTT, send probes, collect orbital measurements or scan for time codes.

* For controlled **Auto** reception or 5× through 100×, Tunnel defaults to
  **IF 12 kHz**, preserving the raw passband for Doppler and carrier searches.
  Choose **USB-D** for demodulated audio with the downlink carrier near 550 Hz,
  or **IF inverted** for a receiver that reverses the spectrum. See
  [RX scan](#receiving-a-displaced-signal).
* For 1× through 3×, feed demodulated FM audio to the selected input.

With **Rate divider → Auto**, **SONATE-2 FM-D** remains an optional scan of the
145.825 MHz analog audio. IF 12 kHz is the default controlled IC-7100 scan and
can receive scheduled fields. USB-D remains available for demodulated audio.
Scheduled uplinks use FM-D. Turn on **Decode echoes** for local Wide IF
reception on that same radio. The passive scan selection stays independent.
With echo decoding off, the scheduled return dial stays in FM-D.

### Wide IF echoes on a scheduled SONATE-2 send

Enable **Decode echoes** before arming. The preview shows the listening,
transmit and echo modes separately. Even with a USB-D or FM-D listening
preset, the sender takes original IF samples at 48 kHz and follows the
approved field profile. **IF inverted** reverses the spectrum and the
frequency correction together. **Record pass** is a separate choice.

The IC-7100 keeps the receive VFO in FM FIL1 with **ACC/USB Output Select**
set to IF (12 kHz), and the transmit VFO in FM-D FIL1 with **DATA MOD**
set to USB. The [IC-7100 manual, Connectors](https://icomuk.co.uk/files/icom/pdf/productmanual/ic-7100_eng_paper_0.pdf#page=90)
describes the two controls separately. The app requires a paired USB
capture path reporting usable bandwidth through 18 kHz. A failed check
stops preparation. It cannot silently substitute demodulated audio.
The radio is half-duplex. Capture excludes PTT, then resumes on the dial
prepared for the delayed reply without an output switch or audio reopen.
The station attempts to restore the borrowed settings at session end.
If the GUI reports unconfirmed restoration after a CI-V interruption,
verify PTT, both dials and split on the radio before retrying.

Controlled Wide IF follows predicted downlink Doppler around
[145.825 MHz](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/).
For each active key, the app prepares both VFOs before PTT. It predicts
TX at the midpoint of the actual FM-D uplink and RX at the midpoint of
the regenerated reply, allowing 350 ms for turnaround. It holds that
receive dial through the reply. A passive listener also follows Doppler,
[timing the steps](#passive-wide-if-doppler-steps) to protect queued audio.
Manual operation leaves the dial with the operator.

Each scheduled field uses the existing short spectra to find a carrier
between **6 and 18 kHz** in real 48 kHz audio. For example, a +5.5 kHz
residual offset appears near 17.5 kHz in normal IF or 6.5 kHz in inverted IF.
The receiver can still use the inward sideband when the outward one is
clipped. The paired-sideband search stays within ±4 kHz where there can
be energy on both sides. The measured center belongs to that field and
its controls. A new reply can arrive on the opposite side without waiting
for confirmation. More frequency bins do not create more page histories,
extra passes over a frequency grid, tuning trials or retries. Auto listen
still checks its three public profiles. A scheduled sender monitors the
approved profile.

The **±6 kHz** center search is relative to the actual receive dial.
For example, with +3.5 kHz predicted Doppler the radio tunes to
145.828500 MHz. A further +4 kHz error now puts the carrier at 16 kHz
in normal IF. Spacecraft and ground oscillator errors, prediction error
and motion during a dial hold share this residual range. Sidebands can
be lost before the center reaches the limit. The [planner](#receiving-a-displaced-signal)
allows ±4 kHz of uncertainty with Wide IF headroom and ±200 Hz when
busy. The 240 and 500 Hz [dial-step thresholds](#passive-wide-if-doppler-steps)
apply to predicted motion. They do not narrow the field search to those
values. Leave a measured echo offset out of the next uplink correction.
[Icom's FM selectivity specification](https://www.icomjapan.com/lineup/products/131/?open=1)
and the [manual's IF output description](https://icomuk.co.uk/files/icom/pdf/productmanual/ic-7100_eng_paper_0.pdf#page=30)
do not establish the usable USB transfer function at every offset.
The [recorded pass comparisons](validation.md#doppler-tracked-wide-if-on-the-round-rock-pass)
measure decoding with a modeled filter. A pass may deliver using just the
intervals that remain in band.

Only genuine capture intervals enter the scheduled receiver. It can
decode a field ending at key + 2.56 s even when PTT hid its leading
samples. The next active key can also interrupt a delayed control window.
Real quiet keys supply additional controls. The receiver archives
qualified observations from before the scheduled window so that all 96 slots fit.
When the next key is active, extra pilot searches can wait for a
quiet interval or pass close. Only the original slot retains that work.
The receiver stops starting optional refinements within 1.15 s of the next active key or under
capture pressure. During the [23:43 UTC Round Rock pass](../_ref/satellites/SONATE-2/20270101-2343/README.md)
the normal GUI verified the page from the IC-7100 while sending. The
operator heard returns with FM above FM-D on the display. Check the
recorded IF and the USB output selection separately from those VFO
labels. See the [echo evidence and limits](satellite-tunnel-reception.md#scheduled-echo-reception).

### SONATE field profile and reply planning

For a new short unsigned page on a live radio, leave **SONATE profile**
and **Pass use** on **Auto**. The first choice on a strong link is
**Rapid · 32 bit**. It sends four protected bytes per active field with
the same 96-character AX.25 information field and four-second spacing as
Balanced. A page requiring 56 positions needs at least 14 completely
usable, non-overlapping Rapid replies. It needs at least 28 with Balanced.
Shorter lanes give each byte less signal energy. A weak link or interference
can erase some or all of a reply.

| Profile | Bytes per active field | Repeating UTC pattern | Active fields in 96 keys | Distinct positions possible | Planning C/N₀ after margin |
| --- | ---: | --- | ---: | ---: | ---: |
| Rapid | 4 | 2 active, 1 quiet | 64 | 150 | 38 dB-Hz |
| Balanced | 2 | 2 active, 1 quiet | 64 | 128 | 32 dB-Hz |
| Sensitive | 1 | All active | 96 | 96 | 24 dB-Hz |
| Extended quiet | 2 | 4 active, 2 quiet | 64 | 128 | 32 dB-Hz |
| Alternating | 2 | 1 active, 1 quiet | 48 | 96 | 32 dB-Hz |

Auto checks the downlink reference and the
[two-leg forecast](#prediction-confidence) at Self. It considers slower
profiles on the same pass if the faster offer is incomplete or Rapid's reply
forecast is at risk. Other can veto the selected local window. The virtual
station and fixed simulations still start with Balanced or Sensitive in Auto.
Select Rapid explicitly to exercise it there. The three C/N₀ values are
USB-D engineering references. The Rapid value is provisional. The
[analog tests](validation.md#sonate-2-rapid-fields-and-reply-forecasts)
do not establish an FM sensitivity threshold or how often the relay will
accept these uplinks. Review the actual offer before pressing **Transmit**.

Each Rapid field uses a three-character prefix, a seven-character marker
and four independent lanes of 22, 21, 22 and 21 characters. The paired
profiles use two 43-character lanes. A field's UTC fixes its positions
even when the listener starts late. Rapid starts at four times the absolute
active-field ordinal modulo 150 and advances through four consecutive
positions, wrapping as needed. Its 256 lane visits in a full pass include
106 repeat visits. A repeat can repair a missed position. It cannot supply
two independent positions. Quiet keys keep the radio listening.

Passive Auto and **Replay pass** independently test Sensitive, Balanced
and Rapid on the same samples. Each has its own timing, evidence and page
verifier. Never add the three counts. An isolated strong candidate can
occur on a mismatched profile. Only a verified page identifies a message.
The armed transmitter's echo receiver follows its resolved profile.
To use Extended quiet or Alternating, select the same profile at both ends.
A receiver built before Rapid support needs updating to decode Rapid.

**Usable replies** is separate from the 3 dB default margin. Live Auto
first removes quiet keys and RF failures. For example, if all 64 Balanced
uplinks are viable, selecting 50% (default), 25% or 10% leaves 32, 16 or 6
whole replies, worth 64, 32 or 12 positions. Partial replies can do worse.
For `G` viable fields, `r = floor(G × fraction)` and `L` twice-visited
positions, the estimate rounds down
`bytes per field × r − L × r × (r − 1) / (G × (G − 1))`.
Overlap is zero for fewer than two replies. This assumes uniform selection
without replacement. Real fades can be strongly correlated.

Auto also removes a contiguous gap of 14 or 23 UTC keys at every possible
start and recalculates the worst estimate, including repeats and quiet keys.
A low-yield warning means the ordinary scenario lacks four spare positions
or the 23-key scenario cannot fill the page. The best feasible complete
page may still be offered. These scenarios describe
[observed gaps](validation.md#sonate-2-scheduled-fields-and-missing-replies-31-december-2026-utc)
without assigning a cause or probability. Neither the fraction nor a received
reply changes an approved schedule.

The concrete profile is locked with a pending page, even in Auto. If a later
link falls below its reserve, the continuation cannot transmit. To change
profile, discard the pending send and prepare a new page.
With **Pass use → Auto** and **Next pass**
enabled, the transmitter retains the same sealed page even after playing
a complete window. This is useful when the forecast warns about low reply
yield. Inspect the updated forecast and press **Transmit** to approve each
later pass. Editing the message or pressing **Cancel** discards the continuation.
The receiver keeps its own position evidence separately. An echo or a
missing reply cannot authorize a transmission or select retransmit bytes.

With **Record pass** enabled, live SONATE operation stores a bounded
recording under the application data directory's `tunnel-passes/pass-…/`
folder. **Decode echoes** separately enables local decoding during a send.
For example, enable both options to keep the audio and evaluate the returns
on the transmitting station. A monitor already running restarts on a recording
change. A session records one pass, with at most 900 seconds of audio.

- `capture.f32le` holds the original 48 kHz mono radio input before the
  application projects or demodulates it. The mode distinguishes raw IF,
  inverted IF, USB-D and FM-D.
- `capture.tsv` indexes first-sample UTC, dial frequency, mode, discontinuity,
  sample offset and count. Columns `start_hz` and `end_hz`
  store the actual frequency correction applied across a USB or IF block,
  or two dashes when no correction was applied. Five more columns store
  the UTC, sample count, center offset and two correction endpoints of an
  additional IF view when the live search used one.
- `events.log` shares the sequence numbers and includes submission UTC and
  escaped tab-delimited details. The embedded public key UTC and sample map
  locate a field. The first TX audio callback and playback drain bound
  application playback, without measuring RF. Scheduled and quiet decisions,
  wide and narrow fits, controls, rejections and per-profile pass summaries are separate
  records. A played echo key adds `echo_if` with key UTC, physical RX dial,
  zero additional bias, profile and `doppler`. `echo_center` adds the dial and
  signed offset of a measured field. `echo_carrier` records the key UTC,
  observation UTC, absolute RF and signed field offset when an independent
  modulated carrier agrees within 100 Hz. Echo estimates are diagnostic.
  They never train the orbit or move either VFO. The journal admits
  16,384 events with at most 4 MiB of queued event text. The independent
  recording queue holds at most 64 s of audio and 1,024 blocks, whichever
  fills first. Losses appear in status and a final loss
  record when writable.

Check the saved path, gaps, missing rows and disk errors before relying on
a capture. The capture is not a replayed processing result
and does not itself prove satellite reception or page delivery. It can include
other audio received on that frequency, so treat it as potentially sensitive,
review contents before sharing, and remove it when the analysis purpose ends.
The opt-in applies to live audio only and resets when leaving the relevant
service/session.

### Replay a recorded SONATE-2 pass

Choose **Source → Simulation**, set the original channel and key, and
choose **Replay pass…**. Open the completed `capture.tsv` with
`capture.f32le` beside it. Replay reads only these two files. It uses a
fresh native receiver and honors the recorded UTC, gaps and IF orientation.
The continuous tracker applies any saved corrections to USB audio and
the IF display. The scheduled IF detector tracks the original samples
directly so it never corrects the carrier twice.
It never keys the radio, arms a pass, changes the draft or contributes
to live receiver history. **Cancel** stops the replay.

The status gives strong candidate positions and verified pages for each
profile. Verified messages appear as read-only **REPLAY · unsigned** rows
after the complete index and audio lengths agree. The events journal,
transmitted text and earlier live decisions play no part in decoding.
The receiver can reconstruct a saved off-center IF view from the same raw
interval. The status counts restored and unavailable views. Missing audio
is never padded. Earlier seven-column indexes have no recorded tuning
correction. The raw IF detector can still acquire its own center.
Nine-column indexes have no additional IF views. Replay cannot borrow
positions from an earlier pass. These limits can affect recovery.
The four web recordings from 31 December at 10:48 UTC use a
[separate archive reader](../_ref/satellites/SONATE-2/20261231-1048/README.md#offline-replay).
The [23:26 UTC IC-7100 recording](../_ref/satellites/SONATE-2/20261231-2326/README.md#open-a-recorded-pass)
opens directly in Replay pass. Its [six web streams](../_ref/satellites/SONATE-2/20261231-2326/replay/README.md)
required conversion and independent timing estimates.

The [1 January 23:43 UTC station recording](../_ref/satellites/SONATE-2/20270101-2343/README.md#replay-the-local-if)
opens directly with channel 0, **AMATEUR zeros** and **Auto**. The
[ordinary desktop replay](../_ref/satellites/SONATE-2/20270101-2343/station/desktop-replay.png)
using just those two files reproduced the live result of 114 strong Rapid
positions and one verified unsigned message, `ab3pi` at 23:43:34 UTC.
The 67 capture gaps are part of this recording. The planner preview below
the replay status describes a separate new draft.

In the [1 January 11:05 UTC Round Rock comparison](../_ref/satellites/SONATE-2/20270101-1105/replay/README.md#normal-application)
the original GUI verified a Rapid message from Alamogordo FM-D audio
alone. The nominal 12 kHz IF replay failed in that build. The
[later GUI replays](../_ref/satellites/SONATE-2/20270101-1105/replay/README.md#later-desktop-replays-of-wide-if)
verified the page directly from the original IF at both Alamogordo
and Fort Worth independently. For an
independently tuned radio supplying demodulated FM audio, select **Manual**,
**Rate divider → Auto**, **SONATE-2 FM-D** and the matching channel and key.
Tune the downlink and follow Doppler at the radio. Network arrival time
can differ from the original sample time. Avoid assuming a fixed web delay.

**The original IF failure exposed a carrier-tracking problem.** The reply
carrier was about 1.07 kHz above the expected IF. Correcting the center
alone recovered 20 strong Rapid positions and no page. In the
[offline receiver comparison](../_ref/satellites/SONATE-2/20270101-1105/receiver/README.md),
using the observed carrier phase with the IF recovered the page at
Alamogordo and independently at Fort Worth. The GUI replay
handler at the time verified both externally projected files. Do not transfer
that offset to another radio or infer an RF sensitivity margin from it.

The scheduled SONATE receiver now has a native raw-IF input path. Live Manual
and tracked reception pass captured 48 kHz IF samples to the scheduled field
detector. The GUI spectrum/audio display and ordinary stripe listeners
continue to use the existing USB audio projection. Replay pass applies the
same distinction from each row's recorded IF mode. The field detector can use
both sides of the measured IF carrier to form a real audio waveform for the
existing FSK detector. It translates the two-sided band to 12 ksample/s
complex baseband. At each sample a centered mean of 43 complex samples
(21 on either side, 3.58 ms total) estimates the local carrier. A running
sum in double precision limits cancellation drift in fades. The receiver
takes the quadrature component relative to this mean. The reference stays
inside the capture, with zero extension at its edges. Both the measured
and nominal IF views and their delayed controls use this same operation.
Normal and inverted IF select the corresponding quadrature orientation.
The detector receives no page bytes, future key or offline decisions.
The [operating tests](validation.md#scheduled-sonate-2-if-reception-1-january-2027)
now verify the page directly from each site's raw IF.

The raw-IF path does not add an FM discriminator. FM-D continues through its
existing audio path. The USB-D scheduled path now uses a measured audio
carrier in the 350–750 Hz range as a local phase reference, with a one-sided
real-audio projection limited to 200–3,450 Hz. A peak in 200–1,200 Hz
more than 20 dB above that reference can indicate leakage from a displaced
carrier and disables this view for the field. Every scheduled USB field also
retains an independent fixed 550 Hz projection using only the 500–2,800 Hz
upper sideband. It can recover a nominal-carrier field when the measured
center is displaced. The legacy recentered alternate view still extracts the
upper sideband around its own measured center. An off-time control uses the
same selected center and projection method as its corresponding on-time
field. Raw IF acquisition is bounded to the SONATE field and ±6 kHz about
12 kHz. Neither input can recover a carrier outside recorded bandwidth,
bridge capture gaps, or establish RF sensitivity from replay.
Scheduled fits remain subject to existing pilot, on-time/control and complete
page checks. For paired fields, an affine delay fit is considered only with
at least five accepted public pilot markers spanning at least 32 seconds and
a slope within ±2,000 ppm. Its per-key search is bounded to ±5 ms and has
corresponding off-time controls. Original ±34 ms and qualified ±12 ms trials
remain available. The fit cannot promote a marker that fails the existing
marker/pilot gate. Candidate ordering may use measured lane separation after
the established vote ranking, without changing waveform hypotheses or the
page-integrity verifier.

For a supervised pass, check **Record pass** and **Decode echoes** on the
operating instance before arming. Confirm the byte counters advance at
each independent receiver and keep its sample timing and tuning history.
The [Round Rock timeline](../_ref/satellites/SONATE-2/20270101-1105/README.md#evidence-by-scheduled-time)
shows why local silence alone is inconclusive. All 13 reported relays
fell inside local listening windows with zero strong local lanes. Two
remote sites together showed strong lanes at 31 of the 64 played fields.
Exclude planned quiet slots when comparing replies. Count each protected
position once across repeats and stations, and check page verification
before treating a candidate as correct.

## Automatic target schedule

**Pass use → Auto** sets a minimum scheduled span of **50% of the local
pass** at **Uplink (Self)**. Live operation uses the 5° horizon.
Predicted simulation uses its selected horizon. A fixed-duration
simulation uses the duration you chose.

Tunnel chooses a broadcast window from Self's pass. **Downlink (Other)**
is an optional filter. The chosen receiver must have coverage throughout
the planned exchanges. If that check fails, Tunnel skips the pass. It
cannot move the opening, shorten the transmission, change the rate or
switch profiles to suit that receiver. A later eligible pass can have
its own timing and profile. Clearing Other removes this filter.

The minimum is calculated before preparing the radio, removing edge guards
or splitting a pass at a Doppler limit. If a correction expires mid-pass,
the adjacent prediction windows keep their own guards and count as one
local pass. Tunnel chooses one plan across those windows. The entire
plan must fit one usable window on one valid trajectory. A late start or
an optimistic downlink estimate cannot shorten the minimum. If a pass
cannot fit, Auto checks later passes. The preview
shows the planned span and the minimum. **Page · one pass** and explicit
percentage or sweep choices keep their own rules. In particular, choosing
**50%** explicitly sets a budget, whereas **Auto** sets a minimum.

The span covers complete uplink and reply exchanges, including the scheduled
quiet keys of a SONATE-2 profile. The radio listens between uplinks.
Auto adds actual sweeps or page frames when needed. For example, on a
600-second local pass the minimum is 300 seconds, even if Other has only
400 seconds of simultaneous visibility. A standard 5× page needs seven
whole sweeps, or 56 exchanges, to cover it. A SONATE-2 page uses four-second
UTC opportunities and retains its 96-slot limit. Thus a local pass
longer than 768 seconds cannot fit a SONATE-2 Auto page. The same minimum
applies to each approved SONATE-2 Auto continuation. Resuming the sealed tail
of a standard bulk transfer keeps its original repetition count. A noise
test remains a single exchange.

The **Auto schedule** list controls which relays Auto may choose for a
live or simulated send. It appears on Satellite and Developer **Live / Test**. Click a
row to switch it between **ON** and **OFF**. The initial choices are SONATE-2
ON and ISS ARISS 145.825 / ISS ARISS 437.825 OFF. The selection is kept for
the current application session.

With **Target / tracking → Auto**, the planner considers only enabled relays
that support the selected rate and have a valid transmission plan. It prefers
the earliest complete feasible pass. A new scheduled SONATE-2 page in
Auto normally requires one complete window; with **Next pass**, it
can offer a continuation when no single pass supplies enough fresh positions.
The control does not relax the required page size. An empty enabled list prevents Auto scheduling and the
status gives an actionable reason. Choosing a concrete target explicitly
overrides the Auto schedule list for that target. The list does not filter
passive tracking or reception.

The scrollable pass outlook covers the next 24 hours at **Self** for the
selected services. Each line gives the local time and elevation at the
peak. A satellite can appear on the map yet stay below the 5° minimum,
leave too little time for the draft or miss the other station. Check the
line marked **TX preview** against the actual start and end in the preview.
The times use the time zone at Self, including the offset on the date of
the pass. The preview and armed status also show UTC. The scheduler always
uses UTC for the actual transmissions.

The preview gives the age of the published elements at the scheduled
start and identifies any checked fit or phase correction. A receive-only
hint cannot correct an uplink. With no validated fit, drift can move the
uplink outside the spacecraft's capture range even on a predicted pass.
For a new scheduled page, compare the number of fields with the distinct
correct positions needed. For example, 78 fields for a 54-position page
allow up to 24 erasures if every remaining position is correct. More
losses, errors, or overlapping spacecraft activity can prevent delivery.
The [dated simulation](validation.md#satellite-tunnel-playback-and-delivery)
shows how this can happen.

Before pressing **Transmit**, review the concrete relay and its time
window. The button can be used to approve a schedule while the IC-7100 is
disconnected. After approval, the application waits for station ownership and
the IC-7100 USB connection. SONATE-2 skips expired grid slots and keeps the
original UTC keys. A one-pass page needs enough positions for completion; an
enabled continuation can retain the same incomplete page for a later, separately
approved pass.
Standard trains require their original start. If the pass expires, the
application needs a new approval. A system clock jump, conflicting radio identity
or changed trajectory also stops the job for review. **Cancel** disarms a
waiting or active schedule. Closing the application ends the approval.
If **Transmit** is unavailable, check the reason for the next pass above
the operating mask and the other windows in the outlook. If the predicted
frequency uncertainty exceeds the displayed receive or uplink allowance,
use **Satellite Predictions → Files** to load updated elements, then
check the new forecast. The map alone cannot approve a send.
Live **Transmit
noise** and active probes always require a specific target.

## Virtual packet relays

For two processes on one computer follow the
[virtual practice instructions](virtual-transceiver.md#satellite-tunnel-practice).
Keep **Live audio** selected for the shared virtual radio. The separate
**Simulation** source runs the local offline experiment. **Acc** remains
available to the virtual host during a scheduled send. A forward jump
before transmission can reach an approved window. Skipping past it
cannot authorize the next pass. Clock rate changes do not relax the
pass coverage, station identity, power or key-time checks. **1×** keeps
the simulated date and time. **Reset** starts again at system UTC.
Rewinding past a previously observed key discards future SONATE-2 evidence
so the earlier calendar can be received again.

For each packet spacecraft the host derives one synthetic SGP4 trajectory
from the local publication. It shifts the initial phase by roughly half a
kilometre and varies BSTAR by at most 0.001. After five days the target
separation is 150 km for SONATE-2 and 100 km for ISS. Both cases
deliberately stress timing. Even a window accepted by the planner
can miss the simulated spacecraft. The [ISS](../_ref/satellite/Astra-6.3/iss-aging.md)
and [SONATE-2](../_ref/satellite/Astra-6.3/sonate-aging.md) studies
include larger errors. All stations see the same spacecraft. Their local
predictions, learned adjustments and oscillators stay independent. This
scenario cannot predict maneuvers, activation or atmospheric conditions.

Each virtual station has a private prediction history for its own radio.
It can use published elements and selected catalog imports. Motion checks,
fits and withdrawals stay in that session. They never update the physical
receiver’s history or the files reviewed by Satellite Predictions. A forward
skip breaks the capture while retaining dated observations. A rewind clears
training. Neither action renews a fit.

The host models one half-duplex packet service per spacecraft. An
explicitly approved local transmission supplies the uplink samples
and the two Bell 202 tone sequences. The host compares the actual
modulation to the uplink reference. Weak drive, clipping, corruption,
poor tuning, missing samples, an intervening key release or overlapping
uplinks can prevent capture. A successful modeled capture schedules
one regenerated FM waveform with the repeated path bit, fresh FCS and
different flag padding. Turnaround is 350 ms plus the two slant-range
delays. No decoded message or receiver decision goes to the transmitter.

Each receiving site sees its own downlink Doppler, antenna projection,
directional shadows, gain, indoor loss, HF Best multipath, oscillator
error, noise and filtering. The signal enters the RF sum before FM
detection or USB-D / IF projection. Both virtual and physical controls
set the shift oscillator for the predicted packet midpoint and hold it
while keyed. Scheduled FM-D sets the receive dial for the delayed return,
then resumes tracking. Sideband reception uses the captured dial and
sample UTC to correct the remaining drift. A large error or a retune
can lose the field.

During a return, other stations transmitting on the same channel enter
the receiver's RF sum. The [ground path](../src/virtual_radio/packet_relay.cpp)
uses power, station gains, indoor loss at the receiver and free-space
attenuation. **Indoor loss** affects reception of both the satellite
return and direct interference. It leaves the uplink to the relay alone.
For a deliberately strong interfering path the model assumes clear land,
each site's nonnegative elevation plus two metres of antenna height,
and an effective Earth radius of four thirds the geometric radius.
Beyond the combined radio horizon, it adds the change in the distance
term from [ITU-R P.526-16, §3.1.1.2](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.526-16-202511-I%21%21PDF-E.pdf#page=11)
with β = 1. This uses only the distance dependence. It omits the
height-loss terms, intervening terrain and anomalous propagation.
An unknown site gets a conservative local interference path. A ground
uplink on its own cannot serve as a regenerated satellite return.

**Assumptions.** Service is presumed active for practice. The
[SONATE-2 operator information](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/)
describes half-duplex operation and 500 mW at 145.825 MHz. The model
uses one consistent pose, the existing greeting and occupancy model,
and an illustrative −113 dBm uplink midpoint. The ISS VHF and UHF
alternatives share one busy period. ISS uses a conservative −113 dBm
uplink cutoff, a synthetic 1 W downlink and the greater of the selected
and modeled path loss. The 1,500 Hz uplink offset limit, nominal FM
drive requirements and assumed spacecraft sensitivities are engineering
choices. No onboard packet decoder, surveyed terrain, current activation
schedule or measured receiver curve is available in this model. Follow
the [simulation fidelity requirement](virtual-transceiver.md#simulation-fidelity)
when interpreting a result.

### Virtual page planning

Virtual radios use the same [two-leg pass forecast](#prediction-confidence)
as physical stations. The host models the actual signal separately.
For a new SONATE-2 page, **Pass use → Auto** on a virtual radio also
screens the entire proposed transmission. A high peak alone says little about
the two legs over several minutes. The planner keeps the usual signal,
visibility, prediction and tuning checks, then uses the public practice
model to compare candidate windows. A declined window can still appear
on the map. Check the pass outlook for the estimated usable positions
and the number needed. When none qualify, Auto offers no send.

* For an uncorrected publication the timing stress uses the larger of
  the current displacement allowance and 1 + 6 × age² km, with age in
  days. At 7.5 km/s this includes the virtual five-day drag scenario.
  A checked trajectory uses its own prediction envelope. This screen
  does not shorten the tracking lifetime or change the real radio's
  model.
* Each of three trajectories (early, nominal, late) uses eight fixed
  scenarios for attitude, greeting phase, traffic and uplink capture.
  At each four-second position the planner samples both ends and the
  middle of the uplink and return. It checks the held transmit dial,
  receiver search width, oscillator allowance, drive, power, vertical
  antenna, obstruction, indoor loss and received carrier density after
  reserve. This virtual Auto check models a listener at Self with the
  local **Noise** setting. Other can filter the resulting window.
* In **each** trajectory at least five of eight scenarios must retain
  the page dimension plus four positions. Each wrong coordinate costs
  twice as much redundancy as an erasure. A page needing 54 therefore
  requires 58 screened opportunities. An explicit **Page · one pass**
  requests a complete window with the ordinary link and geometry checks
  even when the extra virtual screen would decline it. Percentage limits
  retain their separate partial-page semantics.

This is a conservative engineering screen. Scenario counts do not
estimate a calibrated success probability. Activation, actual fades,
local interference, the guest's settings and successful decoding remain
uncertain. The scheduler cannot read the simulated trajectory, guest
observations or diagnostic log. No result authorizes a later transmission.

## Station and map

Select **Full Map and Coordinates** above the map. Choose **Uplink (Self)** or
**Downlink (Other)**, then click the site on a geographic map or globe.
Right-click there places your station directly. Choose Other to skip
[broadcasts](#automatic-target-schedule) that miss that site.
**Clear downlink** removes the receiver check. The footprint alone
cannot establish relay availability or reception of a complete message.

The full map offers the same **2D map**, **3D globe**, **Planetarium**
and directional zooms as the other satellite views. Drag the globe or sky
to rotate it, or choose a rotation from the menu. Planetarium looks out
from Self and supports following the selected satellite. Clicking in
Planetarium leaves the view and the station locations unchanged. Drag
from anywhere, release, then grab another part of the sky to keep turning
through 360°. Each drag starts from the current view and uses the distance
moved since that press, even when tracking refreshes the map. The
direction controls preserve the displayed inclination. Both views
remain rotatable during a send. The station locations stay locked.

Set the radius beside **Uplink (Self)** to your location uncertainty.
The default is 5 miles. For either station, choose from quick picks, search
the full offline catalog under **Filter locations** or browse by region and
country. All operators can also enter latitude and longitude in degrees
on the full map.
South and west are negative. Tunnel updates coordinates as you edit. Changing the
filter preserves both selections. Escape or **Back to Satellite** returns
to the compact map.

Applied station choices are shared across the satellite maps in this
session. Changing Self or accepting a Legacy GNSS fix updates the local
site and its uncertainty radius. Matrix and Tunnel also share Other.
Clearing Other on either map clears the destination for both. Tunnel
includes the Matrix reception radius in the coverage check. Legacy,
Recovery and Screensaver show the same destination on their satellite
maps. To keep Self across restarts use **Satellite Predictions → Files →
Save predictions**. Other stays in memory.

The fixed-channel tuner shows nominal and predicted Doppler-shifted uplink
and downlink RF centers in MHz. The middle tick is zero Doppler and the
moving mark indicates the offset on a ±30 ppm scale. Choose a relay with
**Target / tracking**. A packet relay has no continuous voice passband
to tune with the wheel. With **IC-7100 USB**, **RF shift (Hz)** shows a
receive dial preview while idle, then follows the session's tuning,
including observation scans. The sideband dial includes the audio carrier
offset. IC-7100 control uses
the paired IC-7100 USB codec, left input and stereo playback. Tunnel
sets the radio mode, dial and oscillator profile. **Gain (dBi)** shares
the station setting with Matrix and Legacy. Tunnel uses the same gain
for both ground stations in its forecast. **Auto** means **0 dBi**.
For every value through **5 dBi**, including zero and negative gains,
the [installed vertical model](matrix-satellite.md#antenna-gain-and-station-loss)
keeps the declared gain and subtracts 3 dB for installation and up to
12 dB more near zenith at each site. Above 5 dBi the forecast uses
net directional gain toward the spacecraft. Gain leaves TX power unchanged.

**FM-D drive.** Audio level sets deviation. On Auto, ordinary packets,
active probes, noise and scheduled fields all use the paired IC-7100
FM-D reference, even with USB-D reception. At USB MOD 1–44/255 and
positive TX volume through 100%, a recognized weak stereo pair can
rise to **−12 dB**. A higher volume leaves the mixer alone. Tunnel
rechecks the device and playback before PTT. It can keep the setting
between exchanges and restores it when releasing the session, preserving
operator edits. Verify deviation and actual RF output separately.
See the [paired drive checks](matrix-satellite.md#transmitting-under-direct-control).

## Operating procedure

1. Choose the same relay, group channel and key at both ends.
   The initial channel is **0**. A custom channel consists of one to five
   lowercase ASCII letters or one to five digits. Leading zeros matter.
   **Suggest** draws a number from 10000 through 99999. This group selector
   separates the keys used on air. Anyone with the same keyfile can try other
   channels. It gives no routing, personal addressing or access control.
2. Leave **Rate divider** on **Auto**. On other relays, leave **Pass use**
   on **Auto** for short pages. On the ISS the earliest usable pass prefers
   100× (12 Hz). It can choose
   50× (24 Hz) to fit the pass or provide extra repair through obstruction.
   Auto reception covers both, even when the stations see different pass
   durations. To use 1× through 25×, select the same rate manually at both
   stations.

   **Downlink loss** defaults to **145 dB (typical expectation)**. This
   estimates outdoor loss *from* the spacecraft, including propagation,
   antenna pattern and polarization effects. The planner uses the larger
   of this estimate and the geometric downlink loss including the selected
   antenna model. **Margin** defaults to **3 dB** for uncertainty in the
   receiving conditions. The 13 dB option remains available. The reserve
   affects planning only and does not change the minimum Auto duration.
   **Indoor loss** starts at **0 dB** and attenuates the modeled signal as
   well. Count each loss only once. Fixed-duration simulations use
   the selected loss alone. Predicted SONATE-2
   simulations [calculate both paths](#sonate-2-coverage) and leave the
   selection intact. **HF Best** is the default simulated two-path spread.
   **None** removes it.

   For standard packets, Live Auto requires a
   modeled downlink C/N₀ of at least 12 dB plus 10 log₁₀(nominal rate)
   plus the requested reserve. This engineering estimate gives 100× a
   nominal 3 dB advantage. It cannot predict which individual replies
   will arrive. Fixed-duration simulation permits testing below reserve.
   For SONATE-2, **Pass use → Auto**, **Page · one pass** and a percentage
   schedule use fixed 96-character analog fields for unsigned text up to
   16 packed source bytes. **Sensitive** carries one byte at 12.5 bit/s.
   Paired profiles carry two bytes at 25 bit/s and Rapid carries four at
   50 bit/s during active fields. Each opportunity uses a four-second UTC grid with
   profile-defined quiet opportunities. Missing positions stay erasures, and a
   received packet header or declared length never changes a page class or
   block boundary. Page requires a complete window. Auto also requires
   one unless **Next pass** is enabled. A percentage caps airtime and may
   leave a partial page. With continuation off, **Transmission complete**
   clears the sent text and releases the controls after local playback. Only a reply from the other
   operator can confirm receipt. You can send a new message requesting one.
   For a **partial** percentage page, press **Transmit** to approve
   one continuation with the same text, key and channel. Editing the draft
   or pressing **Cancel** discards the continuation. Signed text,
   attachments, larger text and an explicit divider retain the standard
   packet path. The field record includes a shortened
   standard packet attempt, so use scheduled fields for small high-sensitivity
   SONATE-2 text. Live scheduling requires at least 24 dB-Hz modeled USB-D
   C/N₀ for Sensitive, 32 dB-Hz for a pair or 38 dB-Hz for Rapid after
   the requested reserve. The scheduled preview shows
   this comparison. With 0 dBi and 145 dB outdoor loss, the
   **scalar reference** of about 46 dB-Hz before the 3 dB reserve leaves
   **43 dB-Hz after margin**, about **19 dB** above the Sensitive threshold,
   **11 dB** above the paired threshold and **5 dB** above Rapid.
   Selecting 10 dB of indoor loss
   leaves about 33 dB-Hz, enough for Sensitive and paired profiles at this
   scalar reference. Rapid still needs about 5 dB more.
   The [pass forecast](#prediction-confidence) can admit fewer positions
   once it checks both paths, including each vertical's elevation loss. The
   [antenna and propagation model](../_ref/satellite/Astra-6.3/sonate-vertical-coverage.md)
   does not establish the actual loss at a given site or predict whether the
   satellite will repeat a particular uplink.
3. Set **Packet callsign** for the outer AX.25 source address only.
   Tunnel encodes exactly the draft. Type a callsign in the message if
   you want one there. It can differ from the packet address and never
   substitutes for that address. Enter up to six uppercase letters
   and digits, including at least one of each, with an optional SSID from
   -0 to -15. Empty, malformed and placeholder sources block message,
   file, noise and probe sends. Passive listening needs no callsign.
   For a minimum scheduled page test, choose **Simulation**, use an unsigned
   key selection, leave **Rate divider** and **Pass use** on **Auto**, and
   type `ab3pi` as the example message. The preview should show scheduled
   analog fields and K=54. Use your own packet address for live operation.
   The fixed protected page uses the existing 54-position source mapping and
   RS parity across 150 public positions. Longer eligible text selects K=56,
   58, 60 or 72. On the ISS, the same diagnostic draft shows **extra
   parity (10-bit)**. Its **12-bit code** label describes the standard
   error correction on air.
   For an offline test, select **Simulation** before using **Transmit**. The simulation reports whether the
   modeled peer decoded the original bytes. Check **Show simulated RX**
   to show the latest decoded text or attachment in the corresponding
   list with a **SIM** label. The checkbox also works after the run.
   Unchecking hides the result. Starting a new simulation send, changing
   source or using **Clear received** discards it. A failed decode has
   no inbox entry. **Transmit noise** uses one random
   stripe in the usual outer framing.
   **Simulated pass** defaults to **Predicted pass**. For a repeatable
   ISS comparison, select 415 s and compare **Blocked each end** at 0% and
   10%. With sufficient reserve the preview changes from 100× to 50×.
   Each uses 62 exchanges.
4. With **Live audio** and **IC-7100 USB**, Tunnel uses paired 48 kHz
   audio. Auto and 5× through 100× default to IF 12 kHz and offer USB-D.
   The 1× through
   3× profiles listen in FM-D. Scheduled SONATE-2 fields use FM-D uplink
   and prepare the return dial before each simplex transmission.
   All supported uplinks use FM-D. Doppler
   tracking sets the transmit and receive dials independently, including
   for a relay using the same nominal frequency both ways. Auto scheduling
   uses the enabled **Auto schedule** list above. Verify your callsign,
   station, frequencies, authorization, RF power, deviation and relay
   availability. **TX power → Auto** requests 50 W throughout the pass,
   subject to the radio’s band limit. Neither the RF percentage nor audio
   volume measures radiated power. Review the displayed UTC window. **Transmit** or
   **Transmit noise** authorizes that send. **Cancel** disarms it.
5. Enable **Decode echoes** directly on **Satellite** to evaluate your own
   return. It starts off and is independent of **Record pass**. The same
   opt-in is available as **Decode live echoes** on **Live / Test**. Each exchange
   releases PTT and listens on the downlink. A locally completed playback
   gives no delivery assurance. An ordinary live send blanks decoding during
   its expected reply intervals, including the final one. FEC can complete
   before the final stripe. Other traffic overlapping those intervals can
   also be missed. There is no sent-message matching cache, automatic reply,
   delivery-driven retry or network service. The scheduled SONATE-2 analog
   receiver processes the return only with echo decoding enabled. Verified page content
   cannot request another pass or a transmission.

Use only traffic and power authorized for the operator, service and relay.
In the US, [47 CFR 97.113(a)(4)](https://www.law.cornell.edu/cfr/text/47/97.113)
restricts amateur traffic encoded to obscure its meaning. Selecting public keys
does not establish permission. The digital uplink
must be received successfully by the relay before any of the downlink
processing helps. Tests assume that acceptance. A rejected or colliding uplink
can lose the entire transmission.

## Relay profiles and observations

| Service | RF up and down | Operating constraint |
|---|---|---|
| [ISS ARISS](https://www.ariss.org/contact-the-iss.html) | 145.825 or 437.825 MHz | ARISS path. Verify which service is actually active. Both entries share one orbit. |
| [SONATE-2](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/) | 145.825 MHz | DP0SNX path. The operators announce individual half-duplex activation windows. |

**Choose the relay by spacecraft and packet route.** Both VHF services
use 145.825 MHz. The scheduled SONATE-2 page uses **DP0SNX**, with
FM-D uplink and Doppler-tracked Wide IF replies when **Decode echoes**
is enabled. For the [successful Round Rock setup](../_ref/satellites/SONATE-2/20270101-2343/README.md#what-happened),
enable **Record pass** as well. The live page used Rapid with 64 active
and 32 quiet slots. Auto can select a different profile on another pass.

On an **ISS 50× send**, the path is **ARISS** and Decode echoes listens
in Doppler-tracked USB-D. The scheduled SONATE-2 field receiver and its
recorder do not run on ISS stripes. For independent ISS Wide IF, arrange a second
receiver before the pass and check its horizon, moving carrier and both
sidebands. The [2 January UHF field test](../_ref/satellites/ISS/20270102-1102/README.md)
had operator-observed RF but no verified relay. The [ISS Manual IF controls](../_ref/satellites/ISS/20270102-1102/desktop/README.md#one-replay-at-a-time)
used synthetic stripes in recorded background. Their different results at
±3 kHz apply to that receiver and input. See the independent
[SONATE-2 field and offset evidence](satellite-tunnel-reception.md#scheduled-echo-reception)
for scheduled pages. Neither the planning margin nor a count of candidates
measures spare link margin. Retain the ISS raw
captures and timing maps for the unresolved relay and frequency-offset
comparisons. Regenerate derived audio as needed and remove duplicate
working copies after verification.

[AMSAT lists the ISS and SONATE-2 packet services as 1k2 AFSK](https://www.amsat.org/live-digipeater-satellites/).
[The SONATE-2 operator specifies F2D on both legs](https://www.informatik.uni-wuerzburg.de/index.php?id=260207).
The 1,200 and 2,200 Hz tones modulate an FM carrier. Sending them directly
as two alternate RF frequencies via SSB changes what the spacecraft sees.
Tunnel requires the catalog's 1,200-baud AX.25 AFSK/FM profile for TX.
An uplink using direct RF FSK would need its own verified modem profile.
The receiving station can choose a different demodulator because the
spacecraft has already decoded the uplink and generated a new waveform.

The historically examined Erminaz ground terminal
([operator discussion](https://community.libre.space/t/erminaz-2-digipeaters/15503))
converts addresses and payloads to a custom transfer format. Its one-byte
length fields and text handling give insufficient evidence for transparent
regeneration of these fixed analog codewords. Enabling that radio path
requires its own waveform, tested regeneration model, verified length limits
and payload-only acquisition. No terrestrial digipeater with verified regional
coverage and return behavior was included. Tunnel selects its own radio
services from the shared orbital catalog. Geometric visibility and the horizon footprint do not
establish activation or successful coverage.

## Offline prediction maintenance

Tunnel uses the same [published elements and incremental updates](matrix-satellite.md#get-published-elements-or-import-a-single-satellite)
as Matrix and Legacy. The common folder is normally
`~/.local/share/datapump/satellites-predictions` on Linux. One update can
replace just one spacecraft. Tunnel propagates the best available numbers
directly, including epoch and drag. A matching OMM KVN file can supply extra
digits beyond the TLE. See the [current compiled GP sources](matrix-satellite.md#precision-and-its-limits)
and [historical comparisons](../_ref/satellite/Astra-6.3/compiled-catalog.md#25-december-2026-shared-gp-refresh).
The idle preview checks for changes every three seconds. Monitoring checks
every two seconds and replays the files when arming a send. Use **Satellite Predictions → Files**
to manage the shared directory and import, reload or save elements. Use its **Satellite Tunnel** tab
for RX scan, probe consent, prior quiet-pass confirmation, relay, power, call and divider settings. Removing a
companion or replacing a publication can withdraw a local solution.

**Save predictions** on **Files** also saves the stopped live Tunnel
receiver’s pending numeric measurements, validated corrections, checked
orbit pairs and withdrawals, even with automatic saving off. It shares
the same action as Matrix and Legacy. A missing or incompatible station
binding cannot authorize a global phase update. Independently scoped
measurements and orbit pairs retain their own receiver binding. The review
shows screened samples held by the live receiver. After a restart the
receiver must restore the matching station and receiver history before
those samples appear. Simulated data, packet contents and unconfirmed
short tracks never become predictions through this action.

Set the receiving site and leave Tunnel on **Live audio** with **IC-7100 USB**.
**Auto** chooses among compatible packet relays. Monitoring collects numeric
observations even without a Tunnel message. **Active probes** starts off.
Ordinary listening cannot key the radio. Simulation and Satellite Predictions
do not claim the receiver. No received message, address or delivery result generates
a reply.

For a dedicated receive-only survey across all supported LEO targets, use
Legacy **Maintain predictions · RX only** with **Auto** and **All signals**.
Tunnel continues to maintain its own predictions. Both receivers check
SONATE-2's 145.840 MHz CW beacon against JO-97. On 145.825 MHz, packet
learning does not depend on having an ISS prediction. When an ISS trajectory
is available, the receiver excludes a burst if the two predicted Doppler
tracks remain close across it. A plausible frequency by itself does not
establish which spacecraft produced a burst.

The [packet check](../src/satellite/packet_history.hpp) projects orbit age,
drag, recent publication disagreement and station radius into frequency.
The initial receiver allowance is 500 Hz. For a checked packet reference
it uses the measured frequency offset, 12 Hz tracking tolerance and the
previous fit error. The combined search radius is capped at 4 kHz. These
are engineering estimates without a calibrated confidence level.
Only samples within 30 Hz of the frozen packet prediction can contribute to
renewal, which has tighter RMS limits. A larger discrepancy inside the
search range needs a coherent five-burst shape consistent with the frozen
offset after a phase shift. It cannot count against the checked prediction.
Any replacement must still pass independent later checks.

For an aging publication, the survey can encounter the real pass just
outside the predicted rise or set. It tests a visible time shift bounded by
the estimated displacement at 7.5 km/s and at most 180 seconds. One shift
must continue to explain the measurements. During a blind visit, two
consistent moving onsets can extend the current 16-second listen to 65
seconds. They cannot by themselves confirm motion or change the prediction.
This search does not change a transmit window.

The preview distinguishes the published orbit, a checked timing correction
and a checked orbital fit. The live display counts accepted measurements for
the monitored channel. A count alone does not establish a usable orbit.

* With wide IF or USB-D, Tunnel measures the residual
  carrier of regenerated FM packet bursts before software Doppler removal.
  It uses the actual receive dial and sample time. The FM-D audio profiles
  cannot recover this RF measurement. Audio gaps, retunes and keyed intervals
  break the measurement window. SONATE-2 packet bursts use a bounded target
  frequency and Doppler range. If an available ISS trajectory follows the
  same Doppler shape across the burst, the receiver excludes it as ambiguous.
  A missing ISS prediction leaves the independent SONATE-2 packet check
  available.
* Idle reference visits last up to 24 seconds. On a selected pass lasting at
  least five minutes the first and last 24 seconds can be used for other
  references on that spacecraft. Arming a transmission or detecting payload
  activity protects the remaining pass. During automatic SONATE-2 reception
  a silent shoulder can be lent to CW only inside an edge reserve of at
  least 12 seconds. Packet activity protects the pass. Between passes the tuner
  cycles among eligible visible sources, including RS-44, AO-7 and FO-29 CW.
* The [ISS channels](https://www.ariss.org/contact-the-iss.html) share a
  trajectory. Each packet channel, 437.800 MHz repeater and 145.800 MHz
  voice/SSTV carrier has its own history. The
  [SONATE-2 operator](https://www.informatik.uni-wuerzburg.de/index.php?id=260207)
  describes 145.840 MHz CW every 30 seconds when enabled, separately activated
  APRS and 437.025 MHz GMSK telemetry. Tunnel can learn from CW or regenerated
  APRS independently. While idle it can also visit this CW channel between
  0.5° and the 5° packet cutoff, joining compatible keyed observations over
  90 seconds once motion is confirmed. This opportunity depends on an open
  horizon. The threshold for packet operation stays at 5°.
The [shared orbit fitter](../src/satellite/fitting.cpp) requires moving RF
and at least three training passes plus two later checks. It freezes the
frequency offset before either check. A model must improve both predictions.
Two services on one spacecraft can contribute different passes to the
same fit. Each has a separate frequency bias, with training and independent
later checks for each service. Simultaneous observations count as one pass.
A failed check on either frequency vetoes the candidate. This lets an ISS
voice carrier and a UHF packet carrier, or SONATE-2 CW and APRS, support
a common orbit even when neither service alone supplies five passes.

When packet traffic is sparse, Tunnel and the Legacy and Matrix SONATE-2
surveys can retain bursts for 365 seconds. Motion confirmation can admit the
earlier matching measurements with their original times and absolute RF.
The [shared packet history](../src/satellite/packet_history.hpp)
can supplement one or two complete training visits with pairs of bursts
from the same service on other passes. At most 12 visits spanning 42 days
can contribute. Each missing training pass costs at least two pairs.
Overlapping detector windows count once. Each pair must span 20–90 seconds,
fall at least 80 Hz, move by at least 32 Hz in physical audio and agree in
Doppler residual within 8 Hz. Each reading gets a quarter to half the
normal weight depending on the time separation. This is a conservative
heuristic, not a measured variance. Training needs at least 12 equivalent
readings. A pair that misses the fitted trajectory by more than 12 Hz
vetoes the attempt. Two later complete passes must still verify a new
prediction. Pairs stay in memory. They cannot suppress a probe or enter
the saved observation history. For renewal only, two distinct pairs that
agree with the frozen trajectory and its fixed intercept within 6 Hz can
contribute one sparse credit. At most two such credits count and at least
two independent, confirmed moving arcs are still required.

On a steep arc, a few seconds of phase error can spoil a constant-offset
test. Five spaced bursts with falling RF and distinct physical audio can
support a bounded ±15-second shape search against the publication.
Only the measured absolute RF and original measurement times enter fitting.
A Tunnel restart screens those saved values again, including the fixed
phase and curved-arc tests. The file has no physical-audio witness. Its
SONATE-2 packet measurements can seed a fit but cannot renew an orbit
or establish a live receiver offset on replay.
A recent rejection disables this shortcut while the rejected seed would
have been eligible. A short return spread over at least 70 seconds can
still check a frozen orbit without displacing one of six recent dense
passes. This protection ends after seven days without new dense history.
It changes neither the optional probe power nor its transmit permissions.

For a fit with complete arcs the solver can retain a positive parent
BSTAR up to 0.001. If a zero-drag initialization fails it tries the fixed
value before the wide phase search after two days, or one day for a
high-drag parent. Ordinary new estimates remain capped at 0.0002.
For a published BSTAR above 0.0002 through 0.001, a separate fit can adjust
it by up to 40% within that same interval. The original publication anchors
the bound across save, reload and renewal. This needs four full training
visits over at least a day, at least 18 readings total and a material
training improvement. Each later pass must beat both the ordinary fit and
the fixed published drag by the solver's stricter margin, with under 10 Hz
RMS. Sparse pairs cannot establish new drag. These limits are engineering
choices. Apparent drag can include other modeling errors.
Once half of the estimated publication lifetime has elapsed, Tunnel
can confirm the unchanged publication when
each arc spans at least 80 Hz and agrees to under 3.91 Hz RMS. A packet
service also has a six-pass check. The first five arcs must each have
at least six readings over 40 seconds under 10 Hz RMS. The last may
instead have three readings over 70 seconds under 6 Hz RMS. Every arc
must show at least 80 Hz movement and at least one independent check must
still be below 3.91 Hz. The intercept comes only from training and both
later passes are held out. This confirms the original elements and epoch.
It never relaxes the tests for changing orbital parameters. A receive offset applies only to the measured downlink.
An independent direct beacon can support a timing-only correction if the full
fit fails. The map, pass list, scheduling and live Doppler tracking use the
same checked trajectory. An orbit change requires review of an armed plan.

### Prediction confidence

Check the **TX preview** for the specific draft and pass. A usable
interval depends on geometry, signal reserve, carrier uncertainty and
how much work fits before loss of contact. A local rise alone cannot
establish a feasible broadcast. The planner first estimates both legs
at **Self**, then checks the fixed window at **Other** when set. The indicated
receiver is a planning assumption based on the chosen listening profile.
The sender cannot know a remote station’s actual search capacity.

In the preview and outlook, **Self return** identifies the local check.
**Self → Other** identifies the check at the selected receiver.
Check the antenna label, for example **Auto vertical**, **5 dBi vertical**
or **6 dBi directional**. **RF min** shows the minimum uplink and
downlink margins alongside the usable and required records, exchanges
or positions. For each exchange the forecast uses the planned watts,
frequency, slant range, station
radius and [antenna model](matrix-satellite.md#antenna-gain-and-station-loss)
on the appropriate leg. A usable exchange needs a modeled packet input
at the spacecraft of at least −113 dBm and a downlink that clears its
profile threshold after indoor loss, noise and reserve. The geometric
loss on each leg includes 3 dB for polarization and up to 6 dB for
low elevation in addition to the station loss. The requested **Margin**
is extra downlink headroom. These allowances describe a scenario
with limited field calibration. Raising uplink power cannot strengthen
a regenerated reply.

For a scheduled SONATE-2 page, count the distinct positions on usable
replies. For ordinary trains, the planner checks whether the surviving
exchanges can recover each protected record, including initialization
and repair. A few weak exchanges need not cost an entire page.
When the planner cannot check a full record, as on a resumed transfer,
each remaining exchange must qualify. The [usable reply fraction](#sonate-field-profile-and-reply-planning),
interruption checks and virtual practice scenarios address additional
risks. None establishes actual packet capture or delivery.

**ISS without updates.** Both packet bands use the same orbit and
timing allowance. The larger Doppler shift at 437.825 MHz can rule out
a window that would fit at 145.825 MHz. Only select the announced
service. ISS remains opt-in for scheduled sends. A reboost can move a
pass beyond the displayed allowance, so refresh the orbit when possible.

For a short unsigned message, compare **Rate divider → 1×** and
**Pass use → Page** at both stations if the path supports full-rate
FM-D. Its wider frequency allowance and shorter train can sometimes
fit when Auto cannot. It needs a stronger signal. Repeating the
[two-week orbit comparison](../_ref/satellite/Astra-6.3/iss-aging.md)
with an explicit 12 dBi net gain at each ground station preserves the
original sample. Auto rate had no complete window on either band.
Of the first FM-D offers, 43 of 69 on VHF and 7 of 11 on UHF stayed
within the later orbit’s limits for the whole train. Even the flat
0 dBi test reference excluded all 11 UHF opportunities before the
orbit comparison. The GUI includes vertical losses at 0 dBi. The
12 dBi case isolates orbit errors. It does
not describe a typical vertical or verify activation, capture or delivery.

**SONATE-2 without updates.** Count from the epoch of the elements.
A short page can sometimes fit around day ten. Check the preview for
the actual draft. Reducing its size can change the number of four-second
positions needed. If the preview warns about drift, the spacecraft can
arrive earlier or later than the allowance shown. In the lower-orbit
September–December 2026 replay only **7 of 17** complete day-ten windows
agreed throughout with a later publication. At day fourteen only partial
windows fit, and just 23 of 69 agreed throughout. Use fresher elements
when available. The
[offline replay](../_ref/satellite/Astra-6.3/sonate-aging.md) measures
agreement between predictions and cannot establish delivery.

[The planner](../src/gui/tunnel/coverage.cpp) checks the following for
manual and automatic rate selections, including partial sends.

* At each station reserve a second for clock skew plus the sum of the
  predicted displacement and that site's radius divided by 7.5 km/s
  at each edge. The displacement
  keeps growing. A grazing pass can cost more than this along-track estimate.
* Sample the local path at two-second intervals and the endpoints. Keep
  contiguous intervals above 5° after allowing for line-of-sight rotation
  and station location uncertainty at the declared height. A gap near
  culmination can split a pass in two. A sample grid is an engineering
  screen and cannot exclude a shorter obstruction or excursion.
* Convert the possible change of radial speed to Hz on each leg. Include
  the sight-line effect, orbital angular speed times displacement, the
  declared local RF oscillator limit, rounding and packet dial holds.
  The modeled relay allowance is ±1,500 Hz independently of receiver
  capacity. A wide receiver cannot repair a missed uplink.
* The FM receive scenario uses ±1,500 Hz. Ordinary sideband stripes
  use ±450 Hz. Scheduled USB-D fields search ±200 Hz. A 12 kHz IF
  capture searches ±6 kHz about the Doppler-tracked dial. Only the
  remaining uncertainty counts against the planner's allowance of
  ±4 kHz with processing headroom and ±200 Hz while busy. A recentered USB view
  also depends on headroom. See [search limits](#receiving-a-displaced-signal).
  The preview gives modeled TX and RX error alongside the corresponding
  allowances. The receiver scenario uses the selected local profile and
  oscillator declaration, including for the separate **Other** check.
  It cannot measure a distant station's hardware, clock or processing load.
  A measurement or a wider search never establishes delivery.
* Fit the required exchanges inside one contiguous window, preserving
  the selected repair, margin and partial-send rules. For **Other**,
  recheck the fixed exchange interval with the remote site's elevation,
  radius, Doppler uncertainty and signal budget. Each station's edge guard
  uses its own radius and horizon. A failed check rules out the whole local pass,
  including any alternative window across a Doppler gap or a prediction
  handoff. The sender checks the approved trajectory and the planned
  interval on preparation, then
  checks the actual exchange again before keying. Changes cannot move or
  extend an approved window.

[Prediction lifetimes](../include/datapump/satellite/observed.hpp) use a
displacement scenario of 1 km plus the larger of quadratic growth and, for
published elements, recent orbital disagreement extrapolated linearly.
The quadratic coefficients in km/day² are 1 for ISS, 1.9 for SONATE-2,
0.013 for AO-7, 0.023 for RS-44, 0.035 for FO-29 and 2 for other spacecraft
including AO-129. These engineering assumptions express how quickly we
expect to lose the orbit. They are neither measured probabilities nor
maneuver predictions. Use current elements whenever available.

* The 50 km reference (about 7 days for ISS and 5.08 days for
  SONATE-2 without disagreement) remains a maintenance comparison and
  a cue to survey neighboring frequencies. It does not grant or expire
  message permission. An older publication can support a short message
  yet fail for a longer train, a different station or a narrower receiver.
  Brief maintenance probes retain a separate 100 km budget (9.95 and
  7.22 days). A listen-only hint never authorizes a probe or a message.
  A credible contradiction blocks the affected prediction even when new.
* All Tunnel packet relays use a directional model for forward forecasts
  from uncorrected publications within the studied
  [ISS](../_ref/satellite/Astra-6.3/iss-aging.md#planning-envelope) or
  [SONATE-2](../_ref/satellite/Astra-6.3/sonate-aging.md#planning-envelope)
  orbit range. Once the quadratic estimate exceeds 100 km, most additional uncertainty
  is modeled as a possible timing shift along the orbit. At age *d* days
  the allowance is (1 + 2.5 d²) / 7.5 seconds in each direction. The
  planner checks the entire range of phase shifts at each sample, with
  separate position and speed margins. It also keeps a 100 km allowance
  in every direction around the nominal position and preserves larger
  publication disagreement. The displayed distance uses the larger of
  the timing equivalent and the spatial allowance. Beyond the receiver’s
  ±180 s local phase search, the full distance applies in every direction
  again. The RF or visibility checks usually rule out a page much earlier.
  This calculation never changes the orbit, renews a fit or permits a probe.
* Checked fits start with two days of confidence from verification,
  or seven for RS-44, AO-7 and FO-29. A longer independent test interval
  can extend this. The interval runs from the end of training through
  the later checks, or between verifications on renewal. Above 6 Hz RMS
  it is discounted by 6 divided by the qualifying error in Hz. Extension
  stops at the 50 km scenario. For a checked SONATE-2 trajectory the
  quadratic term scales by absolute BSTAR relative to 0.00039, bounded
  between 0.1 and 2 times the default. The ISS retains a maneuver allowance
  even after an uneventful interval. Numeric test span and error travel
  with the checked prediction across modems and restarts. Older files
  without this evidence receive the starting interval only.
* Renewal needs four credits. Six measurements spanning at least 40 seconds
  with over 80 Hz motion and under 10 Hz RMS give two credits. Three
  packet measurements over at least 70 seconds with the same motion
  and under 6 Hz RMS give one. A pass that becomes dense counts once.
  Four or more samples over at least 15 seconds exceeding 30 Hz RMS retire
  a model. The receiver can still use an expired, uncontradicted trajectory
  as a starting point within a wider 400 km quadratic search budget
  (about 20 days for ISS and up to 46 for SONATE-2). Fresh checks on
  separate passes with a frozen intercept are required to reinstate it.

For context, a comparison of [archived publications](../_ref/satellite/Astra-6.3/measurements/forecast-aging.tle)
using the [overhead VHF comparison geometry](../tests/test_satellite_gp.cpp)
compared older SGP4 predictions to the later publication near its epoch.
For 74 ISS pairs about one week apart the median displacement was 42.8 km
and median Doppler RMS 144 Hz. The 90th percentiles reached 1,094 km and
3,018 Hz. At two weeks the medians for 71 pairs were 285 km and 901 Hz.
The single SONATE-2 pair in that earlier sample gave 48.5 km and 204 Hz
at 5.002 days. The separate [SONATE-2 study](../_ref/satellite/Astra-6.3/sonate-aging.md)
uses 806 element sets and evaluates complete windows through day 45.
AO-129 lacks comparable coverage here. The [CelesTrak accuracy discussion](https://celestrak.org/columns/v04n05/index.php)
explains why agreement between publications cannot establish true position.
A missed activation, an abrupt maneuver or an incorrect clock can still
prevent acquisition. Keep [offline updates](matrix-satellite.md#import-and-save-local-predictions)
available. Data Pump itself makes no network requests.

The Screensaver automatic file saving preference controls writes. With saving
off, compatible modems can still share checked orbits and validated direct
beacon phase corrections in the same application session. This requires
the same receiver, site, altitude, uncertainty radius and full parent GP.
The station must be precise or have at most five miles of uncertainty.
Different radios and frequencies do not inherit one another's carrier bias.
With saving on, the shared `satellites-predictions/observed/` directory gets
a timestamped TLE, higher-precision OMM KVN and numeric context together for
each verified orbit. The same parent elements, receiver, site and station
radius must match. A compatible modem can consume the same checked prediction.
A rejection event supersedes the corresponding fit. After a compatible
modem has saved a checked orbit or timing correction, the file controls
its lifetime. Withdrawing it cannot uncover an older unsaved copy in Tunnel
or the Recovery map. Bounded `.tunnelobs`
snapshots in the predictions directory retain up to six passes of 16
measurements per reference. They can reveal observation times and station
coordinates. No packets, messages or audio are saved. Restored history seeds
the next live fit without counting the same validation pass again. Only
checked full orbits produce new element pairs.

### Receiving a displaced signal

Configure **RX scan** on **Satellite Predictions → Satellite Tunnel**. Satellite and Live / Test use the shared selection.
Controlled IC-7100 reception defaults to **IF 12 kHz**. Choose **USB-D**
for a conventional receiver with demodulated audio. Each carrier measurement searches
up to 700 Hz either side of the local prediction within the actual passband.
As the geometry-dependent error grows beyond 700 Hz, or once the
publication crosses the maintenance reference, Tunnel visits neighboring
USB tiles. It returns to nominal between pairs of 12-second visits.
Offsets grow in 900 Hz increments up to ±3.6 kHz. A receive hint
keeps this wider search available and yields to the published pass when
the hint is below the horizon and the publication is visible.
A candidate holds its actual tuning for 30 seconds. Payload activity protects
the rest of that pass. The receiver cannot observe all of those tiles at once.

**IF 12 kHz** expects real IF output centered on 12 kHz.
Use **IF inverted** if the receiver reverses the spectrum. The 48 kHz
stream must report usable bandwidth through 18 kHz. In Manual, configure
the IF output yourself. With IC-7100 control, Tunnel borrows the output
selector and level, restores AF for other profiles and restores the
original settings on release. Verify the actual radio's spectrum and levels
before relying on it. See the [IC-7100 manual](https://www.icomamerica.com/api/download.php?fl=JTJGdXBsb2FkcyUyRnN1cHBvcnQlMkZtYW51YWwlMkZJQy03MTAwX0VOR19GTV81LnBkZg%3D%3D&post_id=2288#page=36).
The IC-7100 can display FM while delivering the raw 12 kHz IF over USB.
This receive-only setup uses the IF output with data mode off. The packet
carrier estimator for passive orbit learning retains its ±4 kHz search
about prediction. For scheduled SONATE-2, raw samples feed the independent
±6 kHz field receiver above. For the GUI and ordinary listeners the
projector removes coarse Doppler before its narrow filter and the
audio tracker removes the remaining ramp. Corrections up to ±500 Hz
retain their original processing. A missing display correction never
discards the corresponding raw scheduled IF samples.

The historical [IF search](../src/gui/tunnel/field_search.hpp) can retain at
most two seconds of actual mono IF to request an additional view when there is
headroom. The scheduled field detector now independently analyzes its bounded
field from raw IF and uses the measured carrier as phase reference. A requested
alternate view remains separately recorded/replayed and may contribute to the
same field under existing conflict checks. The direct raw-IF projection
works independently. Retunes and capture gaps still interrupt history.
This scheduled-receiver change leaves ordinary ISS stripe reception intact.

After an uncorrected publication passes its maintenance reference, an
idle controlled receiver can also follow predicted Doppler just before
rise and just after set. **Listening at pass edge** uses the page timing
reserve, capped at 180 seconds per edge. ISS supports this on either band
in FM-D at 1× through 3× and in wide IF at Auto or 5× through 100×.
SONATE-2 uses it for scheduled reception in wide IF. Wide IF requires a
virtual receiver or measured processing headroom for the active service.
The extra SONATE-2 field projection does not apply to ordinary ISS
stripes. Switching services discards the previous edge. A conflicting pass,
a clock or beacon survey, armed probes or a send takes priority. The
receiver may use these samples to recover traffic. It cannot use them to
learn an orbit, certify a quiet channel or extend a transmission window.

Physical operation measures processing time and the four-second capture
queue. Two seconds of audio processed in less than 75% of its duration
with under half a second queued can enable the extra view. One second
of queued input or a one-second processing stall suspends it. The normal
projection remains active. The virtual host waits for slower processing
and may achieve less than the selected acceleration. At any speed, a
carrier observation must pass separate attribution, motion and later
orbit checks before it can improve a prediction.

Direct beacons and
auxiliary FM centers use a fixed slice centered on 1,500 Hz in the software
detector. Scheduled SONATE-2 sends keep FM-D on TX and use
[Wide IF on RX when decoding echoes](#wide-if-echoes-on-a-scheduled-sonate-2-send).

A wide spectral peak is only a candidate. For a displaced stale FM signal
the receiver tests a bounded local timing displacement and holds that trial
fixed while checking physical motion. SONATE-2 packet searches retain sparse
bursts for up to 365 seconds and require a coherent five-burst shape before
they can enter separate acquisition evidence. They do not change the checked
orbit's renewal history. Rival predictions with matching Doppler shape,
single lines and invalid audio cannot supply a checked fit. Trial offsets
never move a TX window. The learner uses the original RF and capture time.

### Inter-pass clock maintenance

Leave Screensaver with **Auto clock** enabled, then use **Live audio**
with **IC-7100 USB**.
Tunnel looks for dated HF and LF codes when the satellite receiver is free.
It prioritizes nearby services, rotates across outlets, skips quiet channels
and yields to satellite observations. A full visit must fit before the
15-second guard ahead of the next selected pass. Gaps invalidate incomplete
codes. No timing scan runs while waiting to send an operator message.

The transceiver determines which time signals are available. The IC-7100
scan uses direct reception, including WWV and WWVB. Its [receive range](https://www.icomjapan.com/lineup/products/129/)
starts at 30 kHz. Tunnel has no converter setting.
See [Auto clock](legacy-clock.md#automatic-satellite-clock-adjustments)
for the limits and veto. **Clear received** discards the pending adjustment,
receiver offset and buffered time evidence along with received messages.
It cannot undo a completed clock step.

The receiver pauses during an OS clock update and restarts capture afterward.
It compares corrected UTC with a monotonic timer across the whole pause.
Replacing a receiver correction with an equal system clock step preserves
earlier observations. A discontinuity over 250 ms invalidates training.
If only the radio time estimate vanishes, Tunnel isolates the history in
memory for up to one hour. It can restore that history only after a quiet
gap with no intervening accepted RF input and a consistent returning
offset. The tolerance starts at 75 ms and grows at 50 ppm up to 200 ms.
Clear received, a host clock jump, a change of context or leaving the
listening session discards isolated history. No hold changes the expiry
of an already checked orbit.

### Optional active probes

Only use this under supervision on a confirmed active relay whose operator
permits it. Check [APRS satellite practice](https://www.aprs.org/ariss.html),
the particular service, station identification, power and channel use first.
Use **IC-7100 USB** for this operation. In **Satellite Predictions →
Satellite Tunnel**, select **Live audio**, pin one available 1200-baud
relay, choose Auto or 5× and above, enter the callsign and choose fixed
RF power. Check **Active probes** and, if you already monitored three
quiet passes, use **Confirm 3 quiet passes**. The manager does not open
audio or transmit.

Return directly to **Satellite Tunnel**. Reception starts automatically.
Press **Start probes** to authorize that run. **Stop probes** disarms
the probes and returns to passive reception. Before starting a run,
uncheck **Active probes** in Satellite Predictions to withdraw consent.
Changing the target or leaving the Tunnel/Predictions pair for another
mode also disarms probes. Probe monitoring excludes message and noise sends.

The [SONATE-2 operator](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/)
describes a half-duplex service with a greeting every two minutes during
announced activations. [ISS service](https://www.ariss.org/contact-the-iss.html)
can change configuration. Silence alone establishes neither service
availability nor permission to transmit.

* By default, wait for **three quiet monitored passes** of that spacecraft.
  Each needs at least 60 seconds of usable live audio. Retuning, clock steps
  and switching between ISS bands cannot create extra visits. If you have
  already monitored three quiet passes, **Confirm 3 quiet passes** covers
  the initial wait for one probe run. It cannot override known traffic.
  This history resides in memory only.
* A complete Tunnel reception or substantial outside activity resets the
  count. The thresholds are three separate bursts within a minute, six
  over a pass, or ten seconds of sustained activity. A partial Tunnel
  reception protects the pass, including a 20-minute hold across restarts
  of listening. Queued work takes priority. The radio must also listen
  quietly for a minute on the current pass. Outside activity after keying
  ends that train. Expected echo windows are excluded from external traffic
  accounting. Weak or overlapping traffic can be missed.
* While maintenance is needed, normally use every other eligible pass.
  If too few complete opportunities remain for independent validation,
  two consecutive attempts are allowed before a listening pass.
  A complete packet arc or a checked trajectory with more than 36 hours
  remaining suspends probes. Sparse returns can help without indefinitely
  postponing another opportunity. A failed return never grants validity.
* Up to 12 separately timed AX.25 status packets can fit around culmination.
  Each has the station callsign, local sequence number and a fixed public
  pattern. Slots are at least 12 seconds apart, allowing a wider span for
  the first three returns. Timing comes from the pass forecast. Received
  bytes never generate a reply, substitute packet or retry. Each transmit
  must still fit the applicable prediction window.
* Reserve twice the rendered duration plus 250 ms before PTT. The limit
  is 36 equivalent seconds per rolling hour across all targets in this
  application instance, with at most 1.35 seconds of audio per packet.
  Failed attempts consume their reservation. These limits estimate use,
  and actual relay airtime can differ. The radio listens for the delayed
  return with USB-D ready. Small changes of receive dial help distinguish
  moving RF from a fixed audio spur. Only numerical measurements enter
  orbit fitting.

### Offline maintenance checks

The [native maintenance test](../tests/test_tunnel_maintenance.cpp) starts
35 days after the built-in epoch at a simulated Cedar Park site. It injects
a four-second orbital phase displacement and a separate +35 Hz transmitter
offset at the numeric measurement boundary. It schedules a five-byte Auto
page on compatible relays and tests orbital Doppler on the **next unseen pass**, excluding the
transmitter offset. The table records an earlier set of elements and depends
on the simulated pass geometry.

| Reference | Eligible passes used | Published RMS | Maintained RMS |
|---|---:|---:|---:|
| ISS VHF packets | 5 | 88.84 Hz | 16.06 Hz |
| ISS UHF packets | 5 | 266.73 Hz | 0.008 Hz |
| SONATE-2 CW at pass edges | 9 | 128.42 Hz | 5.57 Hz |
| SONATE-2 packets alone | 5 | 130.87 Hz | 1.28 Hz |
| AO-129 CW, tracking only | 5 | 379.85 Hz | 0.36 Hz |

The [mixed-service check](../tests/test_satellite_multiband.cpp) alternates
two frequencies across six synthetic passes, with +147 and −213 Hz carrier
offsets. On the unseen seventh peak, absolute orbital Doppler error fell
from 363.01 to 0.12 Hz for ISS and from 318.75 to 0.68 Hz for SONATE-2.
This uses synthetic motion and frequency samples, with no RF acquisition
loss. By comparison, actual ISS publications a week apart disagreed by
up to 3,056 Hz RMS in the [historical checks](../_ref/satellite/Astra-6.3/compiled-catalog.md#25-december-2026-shared-gp-refresh).
Those comparisons measure publication disagreement without a truth orbit.

The extremely small UHF residual is specific to a noiseless orbital model.
Several short CW visits lacked enough motion to qualify. In particular, the
24-second pass edges alone failed a test with a five-second burst every
30 seconds. Adding idle low-elevation coverage and retaining earlier compatible
hits gave a checked orbit after 8, 5 and 10 eligible passes at three starting
phases. The next-pass RMS errors were 5.16, 1.28 and 6.51 Hz. This uses the
real visit selector with synthetic frequency measurements. It assumes the
signal is audible during each modeled burst. Counting live onset samples as already
tested had also suppressed valid fits. In a separate full-arc SONATE-2 trial
a zero-drag fit missed both checks by about 28 and 20 Hz. Keeping the original
published drag reduced those errors below 0.2 Hz. An unchanged ISS control
also exercises repeated renewal through missed opportunities, followed by
retirement on a 90 Hz discrepancy. A separately validated CW phase
correction can remain usable after the checked orbit expires. The test
checks that correction's own deadline and verifies receive-only
reacquisition after both expire, including across restart.

The separate [USB-D audio test](../tests/test_tunnel_packet_carrier.cpp)
uses simulated Bell 202 bursts with 2 kHz FM deviation. A mean instantaneous
frequency estimate was biased by about 893 Hz under sideband clipping.
Measuring the residual spectral line and checking for modulation instead
kept error below 0.02 Hz in this fixed-frequency fixture. With simulated RF
noise at 44 dB-Hz and acceleration of the received phase, using only the
strongest FFT bin gave up to 9.43 Hz error at −200 Hz/s. For a broad peak
the receiver now estimates the frequency independently at both ends of the
half-second interval and averages those estimates at its midpoint. All seven
packets at each of 0, −20, −70 and −200 Hz/s yielded estimates, with worst
errors of 0.05, 0.24, 0.61 and 1.93 Hz respectively. The slope is measured
from the samples, with no need to assume the predicted slope is correct.
A faint or suppressed carrier can yield no estimate. Neither test demonstrates live accuracy,
successful delivery or indefinite recovery through long outages.

### Recorded time and long-run experiments

The [clock scan check](../tests/test_tunnel_time_scan.cpp) replays the
[2.5 MHz IC-7100 recording](../tests/fixtures/legacy/ic7100-time/README.md)
and obtains 2026-12-24 00:00:59 UTC across midnight. The file label does
not establish a precision clock offset. A forced gap breaks the decode.
The same scanner recovers a synthetic 1.5 s WWVB error within 25 ms.
The [clock tests](../tests/test_satellite_clock.cpp) use a mock clock and
a temporary receipt directory.

In the [IF checks](../tests/test_tunnel_packet_carrier.cpp) the simulated
12 kHz center is a real 48 kHz audio stream with a modeled ±6 kHz slice.
Center estimates at offsets from −3,850 to +3,750 Hz stayed within 5 Hz.
Normal and inverted spectra projected to USB-D agree with the carrier
baseline within 3 Hz. The historical receiver recovered exact 5× and 10×
page stripes at 48 dB-Hz without spread. This checks the software projection,
not the physical IF response or field sensitivity of a specific receiver.

The [single-packet experiment](../tests/test_tunnel_probe.cpp) renders
12 separately timed regenerated packets with moving RF, noise and
different arrival phases. A shorter pattern missed the half-second
measurement window. With the longer public pattern, all 12 returns
contributed observations on each path. Worst errors were 1.18 Hz on
USB-D and 1.15 Hz on IF, rounded up. No data decode was required.
The earlier three-packet test gave 1.34 and 1.31 Hz respectively.

The separate [probe-only orbit experiment](../tests/tunnel_probe_arc.hpp)
assumes every permitted packet returns with exact numeric RF, a fixed
+31 Hz offset, correct UTC and a one-second orbital phase displacement.
At 69.65° N, 18.96° E, 39 packets in 17 visits reduced next-pass Doppler
RMS from 54.68 to 0.004 Hz. The earlier three-slot policy used 42 packets
in 39 visits and reached a different pass, reducing RMS from 16.62 to
0.03 Hz. Before the fixed-drag retry, the test required
48 packets in 47 visits and reached a different pass, with RMS falling
from 54.36 to 0.30 Hz. This was favorable geometry. In earlier trials,
Cedar Park reached only 15 packets and six retained samples with either a one- or
two-second displacement before the seven-day cutoff. At 64.84° N,
147.72° W even 36 packets and 18 samples failed to qualify a fit.
Those earlier results do not establish a success rate for other sites.

The [14-day return sweep](../tests/test_tunnel_probe_sweep.cpp) at that
northern site checks all 81 passes peaking above 12° before incorporating
that pass's samples. SONATE-2 is assumed active throughout. The synthetic
trajectory differs by 0.018° in mean anomaly and 0.000002 rev/day, with
a fixed +31 Hz carrier bias. The test uses rendered packet durations,
350 ms turnaround, a fixed random draw per slot, accurate UTC and exact
numeric RF when captured. A passive-only control with 120-second
greetings yielded 250 returns and 81 valid passes. Packet motion history
now spans 365 seconds to cover separated greetings and a missed burst.
A busy-channel control transmitted nothing.

| Assumed return probability | Sent | Returns in band | Whole passes valid | With local model |
|---|---:|---:|---:|---:|
| 0% | 228 | 0 | 28 | 0 |
| 25% | 277 | 84 | 81 | 59 |
| 50% | 196 | 104 | 81 | 59 |
| 75% | 132 | 102 | 81 | 63 |
| 90% | 104 | 95 | 81 | 67 |
| 100% | 98 | 98 | 81 | 65 |

The sweep also maps the **1× probe** planning margin through an
illustrative 4 dB logistic scale. At 145 dB loss, −9.80 dB margin gave
a 0.353% capture assumption. One of 228 attempts returned, leaving no
retained samples. At the former 140 dB simulation default, −4.80 dB
margin gave 5.93% capture, 23 of 228 returns and four retained samples.
Both left the original 28 valid passes. This curve is uncalibrated and
does not describe scheduled 96-character pages.

With fixed sampling around culmination and only
the narrow confirmation test, even 100% returns had left 28 valid
passes. Some arcs already agreed too closely to justify changing the
orbit while others failed the strict test for retaining it unchanged.
The six-pass check and varying the sampled portion of each visit address
that case. These controlled trials do not predict live delivery.

The [sparse ISS test](../tests/test_tunnel_sparse.cpp) gives the learner one
full training pass, five two-burst visits and two complete later checks.
On the unseen ninth pass, orbital Doppler RMS fell from 48.35 to 0.038 Hz.
This favorable synthetic case includes overlapping windows and small
frequency perturbations. The negative cases include fixed audio, corrupt
pairs, bad validation passes, insufficient data and expired evidence.

The [orbit change tests](../tests/test_tunnel_evolution.cpp) generate
synthetic RF from a second publication and give the fitter only the first.
For the December 19 and 24 SONATE-2 elements, BSTAR changed from 0.00031934
to 0.00039162726. The earlier fit could help acquisition but failed to
qualify for scheduling. On the tenth pass the checked fit reduced Doppler
RMS from 960.66 to 1.21 Hz. Denser sampling gave 996.54 to 0.15 Hz on
pass eleven. Earlier sampling gave 3.64 Hz and 0.11 Hz respectively. Restart preserved the exact GP and
expiry. For the January 8 and 15, 2024 ISS publications, the first six
Cedar Park UHF passes missed the acquisition range. At 50° N, 150° W a VHF
signal stayed in range and the unseen-pass error fell from 2,378 to 18.12 Hz.
Three consecutive weekly ISS comparisons with independent later passes
reduced VHF Doppler RMS from 312.29 to 10.23 Hz, 863.84 to 7.01 Hz and
32.05 to 19.30 Hz. The last case improved by 40%, well short of the
order-of-magnitude reduction in the first two.
Separately a synthetic −0.00055 rev/day change invalidated the old ISS fit.
Reacquisition reduced a later UHF error from 240.98 to 0.14 Hz. These
experiments test responses to disagreement between models. They cannot
establish the spacecraft's true trajectory or the cause of the change.

The [endurance experiment](../tests/test_tunnel_endurance.cpp) exercises
recurring maintenance and expiry on synthetic SONATE-2 geometry. The
original high-drag extrapolation ran out of useful passes well before a
year. Here both models use BSTAR 0.000015, with a 3.5-second phase shift
and 0.000018 rev/day added to the emitter, +31 Hz carrier bias and 1.5 Hz
RMS measurement noise. Up to three daily opportunities include missed
captures and multi-day outages. Each check asks whether a forecast is
current and visible on a later pass after the original seven-day window.
These forecasts overlap. The counts measure forecast availability, with
Doppler RMS computed only on accepted checks. They say nothing about
successful message delivery.

| Timing and available signals | 30 days | 90 days | 365 days | Annual RMS | Late checks |
|---|---:|---:|---:|---:|---:|
| Auto clock, packets + beacon | 34/38 | 138/142 | 571/579 | 7.18 Hz | 24/28 |
| Auto clock, packets only | 16/38 | 109/142 | 516/579 | 5.64 Hz | 24/28 |
| Daily 25 ms RMS, packets + beacon | 34/38 | 135/142 | 563/579 | 9.84 Hz | 28/28 |
| Daily 25 ms RMS, packets only | 16/38 | 107/142 | 493/579 | 6.18 Hz | 24/28 |
| Uncorrected +18 ppm, packets + beacon | 29/38 | 123/142 | 156/579 | 39.41 Hz | 0/28 |
| Uncorrected +18 ppm, packets only | 0/38 | 38/142 | 44/579 | 31.03 Hz | 0/28 |

Packet traffic occurs every third day before reception losses. Previously,
even perfect renewal at the last scheduled sample of every captured packet
pass could cover only 255 of 579 checks within 48 hours. Auto clock then
gave 203 packet-only checks and 573 combined. Allowing demonstrated
stability to carry through quiet periods gave 516 and 571 respectively.
Other changes include packet collection, pass selection and validation,
so the difference cannot be attributed to a single change.

A separate check plans a five-byte Auto page two minutes before rise.
It uses the host clock for TX, the corrected receive timeline for the RF
samples and a 5° cutoff for forecast and independent truth. A success
requires a schedule that fits both RF allowances and the corresponding
actual pass through the last exchange. With Auto clock the same 579
opportunities produced the following counts.

| Receiver scenario | Packets and beacon | Packets alone |
|---|---:|---:|
| Scheduled USB-D, ±200 Hz | 514 | 412 |
| 12 kHz IF with processing headroom, up to ±4 kHz | 570 | 519 |

The IF row assumes sufficient processing capacity throughout the pass.
Its additional search helps only when the separate uplink and visibility
checks also pass. The peak forecast and the page can use different
parts of the pass, so their counts need not agree. The earlier schedule
using a fixed displacement cutoff gave 567 and 516. An early
run without edge reserves had 567 prediction-valid combined plans but
only 490 fitting the actual pass. That diagnostic also used the receive
clock for both paths. The denominators count opportunities for an ideal
planner with the same rate and link budget. These are geometry and timing
checks. No payload reception or digipeater service is assumed for scoring.

With daily 25 ms timing and packets alone, probes raised eligible peak
checks from 493 to 504. Of 263 attempts, 53 returned, 156 encountered an
offline relay and 54 were lost. With a beacon the count rose from 563 to
573, with 77 captures, 384 offline and 84 losses from 545 attempts.
The annual trial models quiet passes and capture loss. The separate
14-day test exercises the live monitoring counter. When clock drift went
uncorrected, adding probes reduced the combined result from 156 to 141.
Probes cannot replace a usable time reference.

The [clock replay](../tests/tunnel_clock_replay.hpp) drives the production
estimator, approval logic and Tunnel capture timeline with a +18 ppm host,
synthetic decoded WWV and WWVB UTC, ±40 ms jitter, intermittent 650 ms errors,
missed scans, satellite windows and a daily two-hour blackout. It includes
an extra day for the last check. A mock clock accepted 358 adjustments.
Host and receive RMS were 921 and 38 ms respectively. Worst receive error
reached 1.51 s and 52 changes exceeded 250 ms. Discarding all training on
every such change previously gave 449 combined and 102 packet-only checks.
The replay uses the clock error at each pass peak for all samples of that
pass. It does not simulate a year of audio decoding. At ±50 ppm, jitter
can put an adjustment beyond the 4.32 s safety limit before the next
permitted step. The controller refuses excessive corrections.

Earlier fixed-drag tests with 25 ms timing gave 559 combined and 200
packet-only checks. In that packet-only run 69 probes yielded 28 captures.
Two short returns displaced better sampled passes, reducing availability
to 194 checks. The subsequent three-packet simulation used forecast slots, delayed returns
and echo exclusion, and charged attempts during spacecraft outages.
With 25 ms timing and packets alone, 171 attempts produced 73 captures,
18 offline attempts and 80 losses. With the beacon, 192 attempts gave
35 captures, 96 offline and 61 lost. Counts matched passive reception in
each case after protecting dense history. Probes remain optional and off
by default. That run demonstrated no general benefit.

Before the fixed-drag retry, timed packet-only availability was 0/142
and 85/579. Eleven of the first 15 attempts failed during training and
four on later checks. The retry raised combined availability from 535
to 559 with timing but reduced it from 187 to 112 with a drifting clock.
The earliest run gave 393 combined and 69 packet-only checks with timing.
Subsequent runs changed the elements and waited for each numerical job
to complete before the next simulated measurement. Comparisons across
those changes cannot isolate one algorithm or establish indefinite service.

## One-way format and file handling

Only [the Tunnel transmitter](../src/tunnel/transmit.cpp) generates the
outer APRS UI transmission. It uses APZDP1, one configured path, an
[experimental APRS information field](https://www.aprs.org/doc/APRS101.PDF#page=97)
beginning with `{{D`, FCS, bit stuffing, NRZI and continuous-phase
1200/2200 Hz Bell 202 audio. A third-party [IGate](https://www.aprs-is.net/igating.aspx)
may publish the outer transmission, including the callsign and time, at its
own discretion. Data Pump has no network or packet receiver. Even simulated
regeneration creates a new waveform from locally known symbols, with different
flags and path state. No AX.25 address, control, length, flag or FCS is decoded.

The [native receiver](../src/tunnel/receiver.cpp) correlates internal training
and a protected stripe identity in bounded raw audio. Live listening searches
both bulk and page training sequences, including while waiting for a
scheduled send. Standard Auto feeds the same capture to four local decoders,
one per format at each of 100× and 50×. SONATE-2 Auto also checks fixed
scheduled fields in the projected IF or USB-D audio. Its FM-D option listens for scheduled fields
alone. A manual choice runs only the two
formats at that rate. All have fixed local geometry. Most use
16 training and 40 identity characters. The 1× bulk format uses 8 and 8,
25× and 50× bulk use 24 and 40, and 100× bulk uses 48 and 80.
Coded pages use 40 and 40 at 50×, or 60 and 52 at 100×. These two
profiles have distinct training and identity sequences. Acquisition
searches audio frequency as well as arrival time to avoid cancellation
over the longer coherent intervals. Both line polarities
are tested. Public identities select only local fixed stripe slots.
The receiver uses a four-second rolling history, bounded candidate searches
and physical discontinuities between captures. Known content and channel
timing never authorize a transmission.

### How the USB-D search works

With USB-D explicitly selected, the IC-7100 uses FIL1 for slow reception, disables
the noise blanker and manual notch, and restores the borrowed settings
when leaving that mode. The [tracking code](../src/tunnel/tracking.cpp) places the predicted
carrier near 550 Hz, with first upper sidebands near 1,750 and 2,750 Hz.
It holds the dial through small changes and removes predicted phase drift
from the timestamped samples. A retune, PTT or capture gap ends the
coherent interval. The receiver checks the final partial search hop using
only the samples actually received. Previously decoded stripes survive.
The radio must pass enough of the upper spectrum. No software search
recovers energy already filtered out by the receiver.

The [sideband search](../src/tunnel/sideband.cpp) revisits up to four
seconds every 250 ms. Auto shares the channelized samples and spectra
across profiles with identical histories. It tests competing carrier
lines within ±450 Hz and the nominal bin, and can use a delayed product
to locate the training pattern when the carrier is weak. For each candidate
it isolates the modulation 500–2,800 Hz above the carrier. Training,
identity and data need separate support. The bulk identity bank has
more alternatives and a stronger acceptance threshold. A stronger pilot
whose data has yet to arrive can defer a premature sidelobe detection.

Tunnel uses the [same Fourier engine](../src/search_fft.hpp) and
[energy, coherent accumulation and robust power scaling](../src/fsk_history.hpp)
as Matrix. The frequency positions, matched waveforms and timing follow
Bell 202. On the repeated-row paths the receiver integrates each five-bit
hold at its physical tone, estimates background from eight nearby bins at
240 Hz spacing and keeps both energy and aligned complex sums. The
row rotations must agree with the decoded parity. The coded page search
uses both complex character templates over all eight native bits,
including the holds. It fits the carrier across the training and winning
identity together and checks residual frequency and slopes through ±3 Hz/s.
For 50× and 100× pages a strong carrier can peak at a different frequency
from the shorter pilot during a Doppler sweep. Intensive USB-D search also
checks about 1.5 Hz on each side of those lines within the original search
limits. The shortlist stays bounded. Only a nearby line allows weaker
identity and body evidence. A line alone cannot admit a stripe.
For weak pilots, check the header one 6 kHz sample either side of the USB-D
peak, or six 48 kHz samples to either side for plausible post-FM headers.
Only the winning timing enters the coded body search.

The two best distinct packet identities are compared against the **same**
strongest pilot-only fit. Previously a poor pilot fit at one frequency
could make an incorrect identity look unusually helpful there. The
receiver also checks how well each frequency and drift hypothesis for the
body accounts for the preceding header, keeping a separate test on the
modulated body. The header was already on air. This adds no symbols.
A weak identity needs additional evidence from the whole coded symbol.
A much stronger overlapping pilot at the other Auto rate can veto a
sidelobe, even before the competing reply is complete.
Independent regenerated packets have no assumed phase relationship.
The nominal 12 Hz rate at 100× does not imply an 83 ms continuous tone.
Matrix's keyed tone positions, message calendar and end detection do not
describe the regenerated AX.25 waveform.

Each 600-byte **bulk** record carries four copies of a fresh random 16-byte
initialization. Each byte needs a unique leading vote after erasure removal.
Two identical readings can outvote two different errors. A tie rejects
the record. The remaining 536 bytes use the existing Serpent and AES cascade
with independent cipher roots and a dedicated group-and-initialization
context. Reed–Solomon parity, the integrity tag, timestamp, message metadata,
content and any signature are all within the encrypted portion. The clock
does not select a keystream. UTC describes the source message and does not
establish replay protection. Waveform and record geometry are fixed locally. Text unpacking uses
validated numeric extents within the local message limit, after integrity
verification.

| Profile | Encoded bytes per cell including any signature | 16-bit parity symbols | Signed text or file in one cell |
|---|---:|---:|---:|
| 1× bulk | 384 | 16 | 184 B |
| Other bulk | 288 | 64 | 88 B |
| Standard read-only page | 16 | 32 | Unsigned only |
| Compact read-only page | 50 dictionary bits or 7 literal bytes | 38 | Unsigned only |
| Shorter read-only page | 34 dictionary bits or 5 literal bytes | 39 | Unsigned only |
| Shorter dictionary page | 26 dictionary bits | 40 | Unsigned only |
| Shortest dictionary page | 10 dictionary bits | 41 | Unsigned only |

Twice the unknown symbol errors plus known symbol erasures must fit
the parity budget for guaranteed inner correction. For bulk, initialization
votes are separate. A missing coordinate across all copies prevents delivery. The 64-symbol bulk code costs about 22% more records than the
earlier 32-symbol code for long transfers. The new 1× profile deliberately
retains less repair capacity for high-quality links.

All Tunnel text, including longer signed or unsigned bulk messages, uses
the [same byte codes as Matrix](matrix-modem.md#shared-text-dictionary) when it saves
at least one whole byte. Otherwise the encoder keeps the literal bytes.
Files bypass text coding. The shared dictionary assigns `1111101100`
to the exact lowercase text `ab3pi`. For example, `AB3PI A` fits as seven
literal bytes, `ab3pi` takes 10 dictionary bits, `ab3pi 1` takes 18 and
`ab3pi 1 go` takes 34. The two reserved dictionary words stay unused.
These examples work with an unrelated packet callsign such as `W2XYZ-2`.
An unsigned page above the compact limit can use the standard page
through 128 dictionary bits or 16 literal bytes. Larger text uses bulk.
The preview shows **compact · extra parity** with the chosen capacity.
The shorter forms buy six, seven, eight or nine additional 16-bit repair
symbols at unchanged airtime. Any qualifying packed text gets the same
protection. The receiver gets no callsign hint. Uppercase letters cost
more. The sender preserves case and never looks up a station address.

Bulk stores the exact dictionary bit count in encrypted metadata bytes
49–52, zero for literal content. Signed bulk still covers the original
length and digest. Each record must pass its integrity check, all records
must agree and any signature must verify before unpacking. The decoder
checks the restored length and digest before delivery.

Page v2 uses a separate key context. Each 160-byte sweep interleaves
20 public 16-bit equations of a fresh 16-byte random initialization with
60 encrypted 16-bit symbols. The public equations contain only initialization
data. Every page keeps the full 32-byte integrity tag. UTC, representation
and content together take 6, 8, 10, 12 or 24 bytes, requiring 19, 20, 21,
22 or 28 systematic 16-bit symbols including the tag. The 10- and 26-bit forms use
37 bits of UTC seconds and a leading one above the exact dictionary bits,
preserving leading zeroes. Later dates outside that timestamp range use
the 34-bit form. The 34- and 50-bit forms use 38 bits of UTC, two format
bits and, for packed text, six bits of exact bit count.

A single systematic Reed–Solomon code extends to 120 encrypted symbols.
The table counts first-sweep parity only. At 50× there can be up to
60 more repair symbols. Unsent positions are erasures. The receiver tries
five bounded local sizes and checks integrity before reading the representation,
UTC, bit count, padding or text. It checks the decoded text against the
canonical layout. No received length selects a waveform or a code size.
Repetitions of a verified page are suppressed using a four-entry in-memory
initialization history. This does not prevent replay.

**AMATEUR zeros** provides no confidentiality. Anyone can create a
convincing unsigned message with this setting. Both transmit screens show
the warning and received public unsigned text is marked **PUBLIC · UNSIGNED**.
A private keyring defaults to its signing option. Choose the **Unsigned**
entry for that group to send private read-only pages. Other group members
can also originate them. Neither readable text nor a shared-key integrity
check identifies the sender. The same Fast signing bundles,
public companions and named private keyring entries can be used here. With
a private signing keyring, **AMATEUR signing** also permits public traffic
verified with the public companion. A standalone verification key cannot sign.
Only verified SQIsign-I v3.0 (2026) under the selected trusted key enables
**Save selected**. Double-click a verified text row in **Received messages**
to copy the full filtered message, including permitted line breaks, beyond
the one-line preview. Unsigned text stays read-only. Attachments use
**Save selected**. Symmetric integrity alone cannot confer export permission.
The message limit is 65,536 source bytes, with a 200-byte signature when
signed. Received content stays in the bounded inbox until eviction, clearing
or exit. Saving requires an explicit choice of item and a new destination.
**Clear received** revokes a pending export. Nothing is copied automatically.

## Tone duration and interruption tolerance

The [December 29 short-reply study](../_ref/satellite/Astra-6.3/measurements/ao73-sonate2-20261229/short-pages.md)
compares the standard 25× format with shorter repeated rows and a single
coherent decision across a 17-byte field. The experiments require a
shared slot calendar and run only in the offline test. They do not alter
the on-air formats or qualify live reception of shorter replies.

The subsequent [SONATE-2 length experiment](../_ref/satellite/Astra-6.3/measurements/ao73-sonate2-20261229/lengths/README.md)
used a locally scheduled analog waveform for each protected byte.
The schedule fixes the window size and byte position before reception.
Missing windows stay erasures. A shorter waveform inside a block can
disturb its decision, but cannot start another block, change its extent,
or move the following slot. Received AX.25 headers and lengths never
enter this path. Only a verified protected page can deliver content.
The 96-character field profile is now the scheduled SONATE-2 path for eligible
short unsigned text when the rate divider is **Auto**. The shorter historical
field experiments remain research inputs, not active scheduler profiles.

The [scheduled 96-byte trial](../_ref/satellite/Astra-6.3/measurements/ao73-sonate2-20261229/scheduled96/README.md)
documents the original one-byte format. The production [page receiver](../src/tunnel/sonate_receiver.cpp)
keeps that behavior as **Sensitive · 8 bit** and supports paired and
Rapid profiles. The shared calendar assigns a pilot and up to four
coordinates to each four-second UTC opportunity. Quiet keys carry no field.
USB-D projection and post-FM audio use the same bounded native detector.
The receiver keeps observations by position across passes, tries a fresh pass independently,
then tries bounded combinations with prior passes. Each candidate still passes
the existing protected page verifier. The live decision uses current samples.
At the end of a segment the receiver can rescore the stored analog windows
against a common timing and frequency fit. The receiver checks the nominal
550 Hz USB-D projection independently even when the measured line is centered.
Disagreement reduces confidence. An active key contributes at most its profile's
scheduled coordinates. Verification of an unsigned page still grants no
sender authentication or export rights.

**One receiver serves live monitoring and replay.** Auto covers all three
public waveforms. Choosing a waveform pins the transmitted format and its
receive calendar. It does not select an IF algorithm. Every Rapid raw-IF
receiver uses the combination below. The isolated comparisons are confined
to the recording tests.

[ProfileReceiver](../src/tunnel/sonate_receiver.cpp) projects an identical
physical window just once. In Auto, a cold Balanced sweep also evaluates
the Rapid marker over its 14 frequency hypotheses, including the unshifted
carrier. Rapid may reuse that coarse peak only for the same pilot, nominal
frequency and exact samples in the same input view. Both profiles refine
timing and frequency independently, including the full competitor check.
A locked profile follows its own history. Sensitive still searches the
whole single-byte field, once per input view. The Rapid sideband trials
use their own pilot and lane decisions. They share a phase-accumulation
primitive with Matrix FSK and do not launch separate Matrix receivers.

The [marker bank](../src/tunnel/sonate_signal.cpp) sums the common
three-character prefix once per start, state and stream during competition.
During pilot search it skips rotations beyond the last possible marker.
Once aligned it computes only the character phases actually scored. No
frequency, timing, polarity or byte choices are taken out of the search.

**Rapid over raw IF also looks for paired sidebands.** The
[sideband acquisition](../src/tunnel/sonate_projection.cpp) looks for
matching upper and lower spectral components on both sides of each
possible center. It pairs only frequencies 500–2,800 Hz from that center,
including half-bin centers, so a carrier cannot pair with itself.
Each 8,192-sample Hann window contributes the squared magnitude of
its complex sum. A line at one frequency is capped at 12 times mean
band power before pairing. Phase can change between these looks.

The selected pair of bands stays complex and separate at 12 ksample/s.
Conjugating the lower band makes the audio phases agree and gives the
two bands opposite residual RF rotation. The same bounded phasor sum
used by [Matrix FSK](../src/fsk_history.hpp) tracks their relative phase
over ±10 ms. Each side rotates by half the correction in opposite directions.
The search holds that angle in a fade. There is still a possible sign
ambiguity after a long interruption.

The [native SONATE bank](../src/tunnel/sonate_signal.cpp) integrates
the ten-character pilot and the coded character history of each lane.
It adds separately normalized correlation **powers at matching hypotheses**
before choosing a start, NRZI state, audio offset or byte. It never adds
independent winners. Acquisition sweeps −18, −14, −10 and 0 Hz, then
±3 Hz in half-Hz steps near the best start. It requires a pilot score of
50 and the ordinary competitor gate. End-of-segment rescoring fits only
this trial's own active pilots and checks quiet keys and delayed controls.
It uses the same ±5 ms clock window and score floor of 32 as the other
clock trial. Each field keeps at most one extra 48 kHz input window
through the current 96-key segment. No upcoming key is required to
start the search.

**A third trial combines the phases before decoding.** It reuses the
sideband scan, favoring the guard-checked carrier line for a weak fold
(peak below six times mean) or agreement within 100 Hz. At the chosen
center the same samples supply the upper band, the conjugated lower band
and a narrow ±175 Hz carrier. The cross product of the two bands and the
negative square of the carrier point along the same doubled phase for
first-order phase modulation. Complex sums over ±10 ms give each source
weight in proportion to its local coherent amplitude. Where the sum is
below 8% of the accumulated magnitudes, the phase tracker holds its axis.
Otherwise it chooses the nearer of the two half angles. The two rotated
bands then combine into **one** real waveform. The Rapid bank scores that
waveform once, with a 4,600/6,000 bandwidth scale. This trial acquires
its own marker and clock. The sideband and joint trials share one retained
raw window per key. Neither uses the other's decisions or a later field
for its initial search.

**What survives regeneration.** [SONATE-2's packet service](https://www.informatik.uni-wuerzburg.de/index.php?id=260207)
regenerates 1,200-baud AFSK. The station can choose the printable data
characters. A new Bell 202 oscillator and FM exciter determine the downlink.
A half-cycle change in that oscillator's initial phase reverses the audio
polarity and swaps the RF sidebands. A fixed preference for one RF side
can therefore discard the stronger copy. Keep both sides in Wide IF.
The scheduled Rapid path uses the same two data characters, marker and
calendar for transmission, reception and replay. No independent selector
or extra on-air format is required.

In [whole-word synthesis tests](validation.md#inverse-synthesis-of-printable-fsk-words),
printable sequences placed measurable energy at prescribed frequencies.
The pure tone receiver lost weak pages. Matching the remaining RF waveform
recovered those pages, with no demonstrated advantage over Rapid. These
experimental words are confined to native tests.

[Combining groups of spectral lines](validation.md#coherent-groups-of-fsk-lines)
recovered weak simulated pages that either RF sign alone missed. Keeping
relative phase across both sides and both words of a byte mattered.
Concentrating more power in a few lines did not reliably separate the
16 possible symbols. No recording in this repository contains the
experimental words. The GUI keeps the interoperable Rapid payload.

The joint IF trial matches the first harmonic **in the unknown starting
Bell phase**. A [cached template](../src/tunnel/sonate_signal.cpp) integrates
the character at 48 ksample/s with a nominal 1,500 Hz deviation. At
12 ksample/s it projects each letter onto 500–2,800 Hz and normalizes its
energy. The sign still reverses on a half-cycle transition, so the same
four 256-choice Walsh transforms cover the four Rapid lanes. Acquisition,
fine timing and displaced controls use the same model. The separate
sideband-power and ordinary audio searches retain their Bell references.
There is no new FM demodulator, duplicated historical search or change to
the Matrix Modem exciter. The [regeneration study](validation.md#rapid-regeneration-and-sideband-concentration)
reports where the new model helped and where it cost time.

The receiver verifies all three Rapid trials separately and shares the
delivery owner. It reports the largest distinct-position count without
pooling the alternatives. The [recording comparisons](validation.md#scheduled-sonate-2-if-reception-1-january-2027)
illustrate why this matters. An intact narrow carrier helps in broad
noise. Paired sidebands may still support acquisition when the center
is missing. The combined estimate can bridge some intermittent fades.

### Unified Rapid IF search

A Rapid field gets one detailed waveform search. At field arrival the
[receiver](../src/tunnel/sonate_receiver.cpp) translates the selected
Wide IF center once for two additional pilot views. They share the
public marker and the input samples. A centered 481-sample average
estimates carrier phase over about 40 ms. Two 181-sample averages in
series give a triangular reference with a 361-sample span. In that view
an 81-tap centered Hann-windowed 700–2,650 Hz bandpass selects the
region around the two Bell tones. The two views provide timing evidence.
The filter never replaces the original complex samples for data scoring.
Alternate USB audio cannot supply these views. Neither view demodulates FM.

The receiver caches the projected samples and cold pilot estimates for
at most one 96-key segment. Only active fields can propose a clock.
Each view fits delay against UTC using at least five anchors across at
least 32 seconds. If necessary it tests a tighter consensus or the
original marker clock. A final ±5 ms timing search includes competing
markers and the same tone grid on the quiet and delayed controls.

As new fields arrive, the receiver visits up to four closed keys needing
work. It keeps just the latest result per key and view. A provisional
result is valid for the final fit only if the Bell tone and both rounded
search endpoints match for both the expected and the displaced window.
The field still receiving its delayed control is excluded. Late markers
can therefore change earlier results without creating a queue of old
clock estimates. At the 1.75 s input limit the two retained 12 kHz
float views add at most 16,128,000 bytes of sample storage across 96 keys.

For an unverified page, the receiver compares the original timing solution
(including an eligible sideband fit if carrier coverage falls short)
with the two additional solutions. Each uses its own controls. A full
raw field must have a marker score of at least 32 and a ratio of at
least 1.20 against its competitor. The score must exceed both its own
available delayed control and the 90th percentile of at least five
quiet or delayed controls. A solution covering at least 54 distinct
coordinates in the current segment takes priority. Otherwise, a fit
that can reach 54 with its own earlier positions in a single ranking
beats a fit that falls short. Within each group, the largest fresh
coverage wins. Ties favor the triangular view, then the long view.
At least one new observation is required to consider a continuation.
No candidate byte value or known message chooses between clocks. The
receiver never combines the clocks' positions or queues another pass.
A wrong choice can cost a page. See the
[comparisons and limits](validation.md#unified-rapid-if-acquisition).

The first 790 samples at 12 kHz are retained training. For each of the
four remaining lanes the matcher considers both NRZI states and 16
starting audio phases. It integrates native Bell 202 characters at
48 kHz to model a 1,500 Hz peak deviation, then compares the resulting
complex waveforms at 12 kHz. This is a trial deviation, not a measurement
of the satellite. No discriminator or decoded packet supplies symbols.
All 256 byte hypotheses reuse the same character correlations. Each
candidate's sequence determines which signed templates to use and how
their RF end phases carry forward.

The matcher groups each lane into 4, 4, 3 characters followed by
4, 4, 2 or 3 more. For each group the entering sign and up to four
sign changes select one of at most 32 table entries. Each holds the
character power sum, RF end phase and five complex correlations.
The residual phase uses each character's position in the lane. Carrying
RF phase from one group to the next lets every byte hypothesis reuse
these entries without assuming a phase reset. The third group ends at
the two-block split. For the symmetric Rapid alphabet, adding π to the
starting audio phase simply toggles every group's entering sign. Eight
explicit launch phases and their mirrors therefore cover all 16.
The tables belong to one scoring call and never retain received data
between keys. See the [parity and recording checks](validation.md#rapid-if-fragment-reuse).

| Separate ordering | Where RF phase can change | Coherent interval |
| --- | --- | --- |
| Character power | Every character | 6.67 ms |
| Two blocks | Once after character 11 | 73.33 ms then 66.67 or 73.33 ms |
| Entire lane | At the lane boundary | 140 or 146.67 ms |

With the original timing solution the two longer trials use five residual RF rates, −8 through
+8 Hz in 4 Hz steps. The correction changes at character boundaries,
leaving at most 0.0534 cycles of unmodeled within-character rotation
at the grid endpoints. They share the accumulated complex sums. Taking
the squared magnitude separately on either side of the midpoint permits
one phase jump. RF phase never needs to persist across spacecraft replies.

**Fine carrier fit.** When either additional pilot view wins, the
[waveform matcher](../src/tunnel/sonate_matched.cpp) uses a finer grid.
For each admitted window the receiver returns to the original complex
IF. The half and whole correlations now cover −8 through +8 Hz in 1 Hz
steps. Rapid's two data characters both preserve the entering NRZI tone.
Within one reply the whole-lane search can therefore test one tone state
and one residual RF rate across all four lanes. For each combination it
maximizes each candidate over its own Bell launch phases. A candidate
gets support from the best byte in each other lane at that same state
and rate, with power divided by lane length. Subtracting the maximum
possible peer support preserves ordering and leaves zero evidence in
a silent lane. The RF phase remains free per lane. The character and
two-block orderings retain independent lane fits.

The 2 × 4 × 256 × 17 FP32 powers occupy 136 KiB per active scorer,
released after that field. See the
[equal-energy checks](validation.md#rapid-wide-if-sensitivity-and-payload-energy).

**Triangular view.** A short marker can leave enough Bell frequency
uncertainty to lose phase across a lane. For each byte the character
ranking maximizes power over five Bell offsets at −2, −1, 0, +1 and +2 Hz
relative to the fitted tone. The center calculation also produces the
two coherent rankings. The four additional offsets compute character
power only.

The 790 known samples also provide a measure of how well this reply
matches a regenerated signal. For each entering tone the receiver
integrates the known complex Bell oscillator once, then projects its
integral onto 16 starting phases and ten deviation values from 750 to
3,000 Hz in 250 Hz steps. It tests ±2 samples of lag and −18 to +18 Hz
of residual carrier in 3 Hz steps, rotating once per character. All
lags use the same 786 central template samples and stay within the
pilot. The best correlation magnitude divided by the square root of
786 times the full pilot energy gives a weight from zero to one.
Silence has zero weight. This weight scales only the character ranking's
standardized gap. It cannot admit a pilot. Fitted deviation, lag and
residual RF are nuisance parameters, with no direct correction applied
to the payload. In particular, they do not establish the spacecraft's
modulation settings.

Each ordering selects one value per coordinate using the winner's gap
over its runner-up divided by the standard deviation across all 256
scores. The three sets go separately to the existing bounded ranked
page verifier. No matched power is converted into a strong position,
added to another trial or fed back into tracking. The shared assembler
suppresses duplicate deliveries. Each trial checks fresh evidence first
and can continue from up to three earlier segments within 48 hours. Each
saved set stays with its own receiver strategy and, for waveform matching,
its own clock strategy and integration length. Rewinding the receive clock clears later evidence.
Only compact position decisions survive rollover. The raw IF is released.

The final reduction runs at scheduled pass end or at a segment boundary
in continuous reception, including 96-key rollover and gaps longer than
90 seconds. The [live session](../src/gui/tunnel/session.cpp) checks
capture pressure during optional processing. At two seconds of queued
audio, half the physical FIFO, it stops optional work. The virtual
producer waits at one second for passive scheduled listening or at two
blocks otherwise. Normal virtual backpressure can slow the scene while
keeping the full search. Both inputs honor cancellation. These checks
are cooperative. Work already running can finish past the threshold.
A constrained pass reports
`refinement-limited` and retains completed evidence. Incomplete batches
cannot contribute a partial control distribution. Raw work cannot
accumulate across passes. Replay and post-capture processing have no live
queue limit. Stopping capture early can leave a segment incomplete.

Paired and Rapid fields use one timing and carrier estimate followed by
two or four independent 256-choice searches. A ten-character prefix
includes a seven-chip marker. For even a weak byte to count, the marker
score must reach 1.20 times the strongest competing marker. Both searches
check the two adjacent paired pilots (including wraparound), the competing
same-key format and the same-key Sensitive pilot. Rapid also checks its
own neighboring pilots. Each lane uses its own measured energy, so one
damaged lane can stay erased while another contributes a byte. The smallest
page needs 54 correct distinct positions. That takes at least 27 complete
pairs or 14 four-byte replies when their positions do not overlap.

The pass counter spans the 96-pilot buffer rollover and counts each
coordinate once. A mismatched Sensitive receiver can show many strong
candidates on a paired or Rapid transmission. In Auto, use the profile
of the verified message to identify a successful decode.

#### Passive Wide IF Doppler steps

During passive scheduled reception, the app compares the held dial with
predictions for now and the end of the next reply window. It holds within
240 Hz. Above that, a routine step waits until the previous late control
has passed both on the clock and in the consumed audio, and takes place
before the next reply starts. This protects the reply (1.00–2.56 s after
the key) and late control (2.60–3.96 s) despite queued samples. A predicted
departure over 500 Hz permits an immediate step. These thresholds concern
predicted motion alone. A displaced echo cannot trigger a retune. Actual
mode or dial changes, PTT and gaps break capture continuity. No invented
samples complete an interrupted field.

At a segment boundary, at least five consistent anchors support a ±34 ms
historical fit. Five strong anchors within ±12 ms of that fit also enable
the narrower trial. When captured, intentionally quiet opportunities and
contiguous off-time audio 1.32 s later provide controls at the matching
search radius. Missing, discontinuous or unmatched projections do not count
as a quiet observation. A new fitted vote must beat its paired control when
present and the empirical 90th percentile when five or more control votes
are available. This screens the additional fitted hypotheses. It leaves
the original evidence branch available and cannot retroactively withdraw
a verified message. Quiet keys never train the lock or add page evidence.
A low control count gives little information about false detections.

**Rapid IF timing recovery.** The receiver first seeks five anchors with
marker scores of at least 50 and ratios of at least 1.20. When this clock
fit fails and raw Rapid IF is available, it also tests whether weaker
peaks agree on a much tighter timing track. The proposal needs five
peaks scoring at least 32, each at least as strong as its competing
marker, and at least one original anchor. Two defining peaks must span
at least 32 seconds and differ by at most 1 Hz. Other peaks must lie
within 1 Hz of their midpoint frequency and 0.75 ms of their timing
line. Drift remains bounded to 2 ms/s. The receiver refits the selected
times and uses their median tone. This is a proposal for the existing
±5 ms rescan, with the usual marker, background and page checks.
The weaker observations never count directly as data. See the
[weak-pass controls](validation.md#rapid-if-clock-recovery).

The [field recordings and maintenance checks](../_ref/satellites/SONATE-2/README.md)
preserve three 29 December IC-7100 passes and selected remote IF. In live
testing the later 29 December pass verified only with 25 earlier observations.
The [31 December 2026 10:48 UTC Cedar Park record](../_ref/satellites/SONATE-2/20261231-1048/README.md)
includes four web-radio recordings, cursor and Doppler maps, decoded receiver
outputs, the 53-position local GUI export, gateway records and replay sources.
Its later offline verification found all 53 local strong choices correct,
while all 26 strong web-only additions were wrong. Automatic combining and
continuous audio replay failed. Adding one actual weak local choice to the 53
strong local positions recovered the unsigned page. The missed-uplink slot
and time-shifted audio controls also recovered it, so that result cannot
attribute the last coordinate to a real downlink. Keep these results and
source-specific conflicts visible. Preserve a local-only branch when combining
sites and count remote outages separately from failed detections.
The [mission team reports](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/)
half-duplex operation and a greeting every two minutes while active, with no
one-minute timeout documented. Fourteen intervening scheduled keys
occupied 56 seconds. The [listening report and strong-decision times](satellite-tunnel-reception.md#timing-gaps-and-local-setup)
measure different intervals. None establishes a duty limit. See the
[position-by-position analysis](../_ref/satellites/SONATE-2/20261231-1048/combine/README.md)
and [raw IF energy check](../_ref/satellites/SONATE-2/20261231-1048/combine/energy/README.md).

The [23:26 UTC Balanced pass](../_ref/satellites/SONATE-2/20261231-2326/README.md)
shows why a good interval near peak can overstate the usable reply fraction.
The local receiver found 21 strong pairs in 23 transmissions during its best
stretch, but 25 in 62 overall. The selected 50% planning estimate would
correspond to 31. Log missed transmit deadlines separately from missing
replies and compare all played keys against the actual receive windows.
The [site comparison](../_ref/satellites/SONATE-2/20261231-2326/diagnosis/README.md)
found four new strong positions at Alamogordo. The other 33 agreed with
local choices. The aggregate stopped at 54 strong positions for a page
requiring 56 correct ones. Ranked trials also failed. This pass supports
planning for bursts of losses, without establishing a new universal margin
or the cause of every missed reply.

The [few-byte trials](../_ref/satellite/Astra-6.3/measurements/ao73-sonate2-20261229/lengths/README.md#few-byte-sensitivity)
measure the slow analog symbol decision before page verification.
Their +15 to +17 dB-Hz post-FM results assume resolved common tone error
and replies present. At −17 dB-Hz the same test failed. The saved recording
replay verifies one continuation, not a calibrated RF sensitivity or current
relay availability. The [native tests](building.md#satellite-tunnel) exercise
the compiled detector and receiver.

The relay always regenerates native 1,200 baud AX.25. Stuffing and NRZI
constrain uninterrupted tone lengths. At 5× and slower the
printable characters `<` and `{` hold opposite tones for five native
intervals (4.167 ms), avoid stuffing and return to the incoming line state.
They differ by half a cycle of terminal phase. A two-state coherent
sequence detector handles repeated data rows. Each 5× stripe sends one
row. The 10× and 25× profiles send two and three. Bulk sends six at 50×
and fifteen at 100×. The 1×–3× profiles use a
32-character alphabet and a cheaper synchronous decision path. The listed
rates are nominal dividing ratios. Framing, coding, turnarounds and any
repetitions reduce delivered throughput.

For **50× and 100× pages** the [inner code](../src/tunnel/page_modulation.hpp)
replaces bit repetition. Two overlapping 12-bit words represent one
16-bit outer symbol. They share both bytes' high nibbles and each has
one distinct low nibble. Each word selects a punctured Walsh sequence.
The transmitter interleaves the signs across the packet and chooses the
next character to realize the desired relative phase. There are 44 signs
per word for two outer symbols at 50×, or 72 per word for one symbol at
100×. The training, identity and coded body still total 256 characters.
The outer code spreads recovery across the whole pass.

The receiver scores adjacent phase boundaries coherently, then uses
two 4,096-entry transforms per symbol. Comparing the best two results
conditional on each of 256 shared values recovers the best and runner-up
across all 65,536 symbol values. Each symbol competes with the best path
that gives it a **different value**, including paths at other frequencies
and slopes. A second fit for the same value cannot erase the confidence
gap. Weak pilot or identity support reduces that symbol's weight in the
outer decoder. This is a relative ranking, without a calibrated probability
interpretation. Related approaches include
[joint synchronization of continuous-phase bursts](https://arxiv.org/abs/1310.0757)
and [reliability-based erasure decoding](https://courses.csail.mit.edu/6.440/spring08/scribe/lec11.pdf).
The thresholds and operating results here come from Tunnel simulations.
No synchronization, coding or interleaver change carries into Matrix FSK.

| Divider | Nominal Hz | Bulk bytes per stripe | Exchanges per bulk cell | Exchanges per page sweep |
|---|---:|---:|---:|---:|
| 1× | 1200 | 150 | 4 | 2 |
| 2× | 600 | 60 | 10 | 4 |
| 3× | 400 | 40 | 15 | 4 |
| 5× | 240 | 24 | 25 | 8 |
| 10× | 120 | 12 | 50 | 16 |
| 25× | 48 | 8 | 75 | 20 |
| 50× | 24 | 4 | 150 | 40 |
| 100× | 12 | 1 | 600 | 60–80 |

**Upgrade both ends together for the coded pages and shared dictionary.** Earlier
page layouts are incompatible. Literal bulk and files keep their existing
geometry. Both ends must also support the selected bulk rate.

### Sending a page or file

**Pass use → Auto** sends unsigned text up to 16 encoded bytes as a page at
5× or slower. **Page · one pass** also permits the faster rates and
rejects attachments, longer text and signing keys. The application never
truncates the source or removes a chosen signature. For standard pages,
Auto takes an earlier 50× opportunity before waiting for a longer 100× pass.
If neither fits, the preview reports the shortfall. Auto never drops to a
faster profile. At manual rates through 5× the base preference is three
complete sweeps, and at 10× and 25× it is two. Auto adds whole sweeps
to meet the [local pass minimum](#automatic-target-schedule). It can reduce
the base count only if the remaining sweeps still meet that minimum.

SONATE-2 uses its
separate fixed analog page when the rate divider is Auto and the text is
eligible. Its scheduler searches the full 24-hour local forecast above 5°,
accounts for prediction validity and requires a complete window in Auto
or Page mode for a new message. Count distinct positions actually played across approved attempts,
excluding expired keys. Once their count reaches the page class minimum
and playback finishes, release the sealed record. An explicit percentage
send below that minimum can retain it for a continuation. Each continuation
needs its own approval. **Cancel** or a draft edit discards it. **Page · one
pass** does not continue. A station reset or other equipment failure can still
end a page attempt and require operator review.

The key times are Unix UTC seconds congruent to 2 modulo 4. For grid
index `i = (key − 2) / 4`, pilot `(i + 56) mod 96` and code position
`(i + 20) mod 150` advance independently. Use both updated endpoints
and check the station clocks before arming. A late key is skipped.
An OS clock jump during transmission disarms the schedule. The receiver
searches field starts from 1.33 to 1.85 seconds after the key and refines
consistent tone and time estimates. It keeps at most three previous
segments for up to 48 hours in memory. Keep the receiver, channel and
key selection stable between passes. Clear received or leaving Tunnel
discards this evidence. Approving a continuation prioritizes untried
positions, while allowing previously attempted positions to be repeated.
The transmitter never knows which ones arrived.

Scheduled fields also use the FM-D playback reference with fixed TX
power. Ordinary fixed-power packets and probes leave the mixer alone.

At 100× the first 60 replies contain 15 initialization equations and
45 encrypted symbols. Every extra reply through 80 adds one distinct
symbol. The scheduler charges both directions, a 350 ms reply delay
and 1.85 s of setup and guard per exchange. Each 50× or 100× page
exchange costs 6.68 s. The 100× train spans 400.8–534.4 s.

At 50× the first 40 replies take 267.2 s. Every extra exchange through
80 adds redundancy, even when a second full sweep would overrun the pass.
The second 50× sweep uses stripe identities 40–79. It sends twenty
new initialization equations and sixty new encrypted repair symbols.
The USB-D detector cross-checks training support for those extra identities
to avoid accepting a different profile at the wrong timing. At both slow rates the train is centered as close to peak elevation
as possible. A fast radio waits in receive between scheduled exchanges.
Slow turnaround cannot extend the approved closing time.

The default **Predicted pass** searches the next 24 hours using local
orbital elements and Self's location. The simulation masks elevations
below 10° to approximate vegetation or rooftops. **Clear horizon · 5°**
uses the less obstructed interval. The preview shows peak elevation,
local visibility and the time lost compared with a 5° horizon. This is a
simple engineering assumption. It cannot predict specific trees, obstacles
or local RF conditions. If Other is set, the fixed exchange interval must
also clear that mask at the receiving area. A fixed-duration simulation
replaces the orbital geometry and omits that check. Auto compares complete
trains across relays to find the earliest usable simulated opportunity.
IC-7100 Auto listening
follows local visibility even if the destination is outside the footprint.
Transmission still requires a valid prediction covering the exchange.

**Blocked each end** removes an additional fraction of the simulated pass
at each end. For live planning Auto instead assumes the outer 10% at each
end could be blocked. For each fitting slow page it tests every placement
of an additional contiguous outage covering 17% of the train, rounded up.
It requires at least ten initialization rows and six spare encrypted
symbols beyond the applicable 19, 20, 21, 22 or 28. This leaves room for one
unknown initialization error per byte lane and three unknown body errors
with otherwise known erasures. This screen estimates interruption reserve.
Auto keeps 100× when it passes and can spend the same time on 50× for
extra repair. It keeps a sole fitting rate and flags limited repair if
necessary. Live link reserve still applies to
each choice. Manual rates remain fixed and the edge replies still go out.
Simulation-only settings are hidden during live operation.

**Pass use → Auto** uses bulk for attachments, signed messages, longer text and
1×–3× traffic. It starts with one sweep at 1× or 25× and slower and two at
2× through 10×. It adds complete sweeps until it covers at least half of
the local pass. Auto at 25× or slower declines a transfer without a
single-pass fit. For large transfers, choose a faster divider or explicitly
use **Shortest** (one bulk sweep), **2 sweeps**, **3 sweeps** or a percentage
of the pass. **Shortest**, **2 sweeps** and **3 sweeps** select bulk.
Percentages keep eligible unsigned text in page format at 5× and slower,
with the exchange count capped at the selected share of the pass. One full
bulk record needs 150 exchanges at 50× and 600 at 100×. Neither fits the
sample LEO passes. An explicitly approved multi-pass transfer keeps the
original divider across continuations. A percentage too small to hold the
minimum page train produces no schedulable window. The 10-bit `ab3pi`
message uses its extra-parity format under these percentage choices.

Long bulk transfers can pause between exchanges. A later pass requires
another explicit click on **Transmit**. The sender retains the sealed data
and cursor only in memory. **Cancel** or leaving the modem discards pending
work. An equipment failure can leave the last transmission uncertain.
Changing the key, channel, divider or source can discard partial reception.
**Transmit noise** always sends one exchange.

Neighboring source cells share up to four public slots. For each successive
stripe the transmitter rotates the record order by a deterministic amount,
including in a partially filled final group. This spreads the losses from
a dropout synchronized with the former fixed round robin. Packet identities
and the stripe order within each record stay intact. There is no parity
across records. One missing packet can still defeat a single 1× sweep.
A second 5× sweep shifts
the body by half a stripe so a dropout at the same point damages different
bytes. The receiver restores both bytes and confidence to their original
positions. In 100× bulk, the two bytes of each error-correction symbol travel
in adjacent exchanges. Each sweep permutes those pairs and alternates their
internal order to spread periodic outages. A simplex gap discards incomplete
PCM while retaining previous stripe evidence.
The joiner retains bounded alternatives for fresh data, latest observations
and confidence-weighted votes. A single disagreement cannot discard an
entire previous sweep.

[Page interleaving](../src/tunnel/page_code.hpp) assigns one initialization
row per four symbols on average. The [100× sender](../src/tunnel/stream.cpp)
exchanges eleven pairs of adjacent transmission times without changing
the bytes identified by each ordinal. Receivers using the previous order
can collect all of these symbols. Each byte lane of the
random initialization has a separate shortened (40,8) Reed–Solomon code
over GF(256). Any eight clean rows per lane suffice. With all 20 first-sweep
rows received it can repair six unknown errors per lane. The earlier
[shortened binary Golay construction](https://maths.ucd.ie/~wgs/coding/prob-code.pdf#page=37)
had rank eight for only 64,800 of 125,970 eight-row subsets of the first
20. A partial pass can make this difference decisive.

The receiver retains a correctable initialization when retrying weak
body symbols. When an opening cannot be corrected directly, it can erase
weak initialization bytes independently by lane and also exchange the
two ranked observations either side of the cutoff. It never invents a
missing value. It ranks whole encrypted symbols by the product of their
two byte scores and tries up to five body erasure counts within a limit of
six assembly attempts per incoming stripe, including earlier projections.
When the budget permits, the receiver also combines the alternate opening
with the largest feasible body erasure count. An earlier receiver tried
each repair separately and missed a ten-bit page with two misranked errors
in ten opening rows and eleven weak errors among thirty body symbols.
The combined test now recovers the page from the surviving eight rows
and nineteen good symbols. The wrong channel still fails at this bound.
Delivery requires the full integrity check. Authentication requires a
separately verified signature.

## Simulation and evidence

The generic developer suites exercise all eight dividers at ten downlink losses from
110 to 200 dB. Five pass-use projections share each measured waveform trial.
An ordinary run reports received, failed and stopped trials separately
from unavailable pass-use rows and skipped relays. Missing coverage or an
unsupported-only run cannot establish a successful test.
For a predicted pass the grid uses the local span and checks whether
the selected receiving area can see the satellite throughout that span.

The **Test SONATE-2** grid measures the existing packet modes. Use the
scheduled simulation through **Simulation → SONATE-2 → Predicted pass** to
exercise the 96-character field transmitter and analog sample receiver.
`tunnel_sonate_live` also runs a local clean receive-path check. Neither
simulation establishes that SONATE-2 is currently activated or that an uplink
will be relayed.

**Test to fail** repeats the selected grid until **Stop tests**, even after
a miss. Each round uses a fresh deterministic noise realization. Only
failed waveform trials enter the log, identified by round and trial.
The running failure count includes older rows that roll out of the 1 MiB
log. Stopping leaves the log available and excludes the interrupted
trial from the failure count. Starting a new test clears the previous log.

The ordinary log separates exact
stripe recovery, timing, CPU cost and tracked buffers from the modeled pass
budgets. A separate erasure calculation combines surviving exchanges over
complete bulk sweeps or the available page prefix. It checks each bulk
initialization coordinate or page equation rank and counts missing 16-bit
symbols against the parity budget. Page results report standard, 50-, 34-,
26- and 10-bit bounds. The main suite status uses the standard bound. It assumes
all surviving bytes are correct. Page projections count the 60–80 frames
at 100× or 40–80 at 50×, including a partial second sweep. Both the
developer projections and ordinary simulation exclude replies whose
exchange midpoints fall in the blocked portion at either end. The
ordinary simulation sends the entire train through the local receiver
apart from those missing replies. Select **Page ·
one pass** before running the developer grid to test page stripes.
Other pass policies use bulk in this grid.
The GUI generates an FM waveform for 5× and slower. It adds complex RF
noise before the USB filter. The 1×–3× profiles use equivalent post-FM
audio with an illustrative transition near 40 dB-Hz. HF Best applies
0.1 Hz / 0.5 ms spread, while None removes those rays. Both models allow
controlled fading and interruptions. ISS uses an assumed 1 W, a 90 s fade
and a 4% outage every 180 s.

Predicted ISS simulation checks each uplink at the planned watts. Below
−113 dBm at the modeled spacecraft there is no regenerated reply. The
downlink uses the exchange's loss at the center of **Other**, or **Self**
when Other is clear. The station uncertainty disks and planning reserve
do not attenuate the generated waveform. The standard receiver still
has to decode the result.

The SONATE-2 manual loss grid and fixed
durations assume successful ingress, 0.5 W and a one-second interruption
every two minutes. The grid uses predicted geometry for time available
only. Earlier results with a 36 s fade and a 6% outage every 157 s describe
the former synthetic stress case. Neither period was measured on SONATE-2.
The waterfall uses the CPU. The CPU/GPU plots report resource activity.
This implementation has no qualified GPU demodulator.

### SONATE-2 coverage

Select **Simulation → SONATE-2 → Predicted pass** and enable **Show simulated RX**.
Choose **None** for a single radio path or **HF Best** for the existing
two-path stress. Compare **Clear horizon · 5°** with the 10° default.
The two **Tumble** options add 5°/s rotation at the corresponding masks.
The [flight report](https://www.dglr.de/publikationen/2024/630218.pdf)
describes that rate after launch and subsequent attitude control. Ordinary
predicted passes use an orientation fixed in inertial space during the pass.

The [operator](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/)
specifies a 500 mW half-duplex digipeater, activated separately from the
other payloads. All forecasts assume that it is active. Check its status
independently. After the pass check, simulation uses the actual modeled
receiver at the center of Other, or Self if Other is clear. It calculates
the two paths separately with the selected ground antenna gain and disables
manual **Downlink loss**. **TX power → Auto** models 50 W.
Auto percentages scale that power. Fixed settings use the selected watts. **TX Volume** affects live audio
only. Simulations assume nominal uplink AFSK deviation, since actual
deviation depends on the transmitter and audio chain. Indoor loss
applies only to the receiving station. The calculated power radiated toward the receiver varies
with spacecraft orientation. Raising uplink power can help packet capture
but cannot raise the power of a regenerated reply.

The simulator checks for overlap with a greeting or other traffic, and
models the chance that the complete uplink survives. It accounts for
changing polarization on both legs. Each ground vertical through 5 dBi
has a signed projection with a full overhead null and one 3 dB installation
allowance. Higher gain models a directional antenna tracking the ray in
the elevation plane. A shadow can lower power without changing the
declared antenna type. The [historical survey](../_ref/satellite/Astra-6.3/sonate-vertical-coverage.md)
keeps its original net vertical gains for reproducibility.
Only surviving returns enter the regular receiver. The final status gives
the causes of lost exchanges and the range of modeled midpoint C/N₀ for
actual replies. These estimates do not change live transmit permissions,
power, timing or retries.

For a **50×** short page, look for at least **267.2 s** of simultaneous
visibility covering the scheduled exchanges.
In the [Cedar Park coverage study](../_ref/satellite/Astra-6.3/sonate-vertical-coverage.md)
this took roughly an **11° peak** over a clear 5° horizon or a **25° peak**
above a 10° tree line. Those are rounded planning estimates for that orbit.
A **100×** page needed 400.8 s, which no pass in that week supplied above
10°. A different receiver site, altitude, local obstruction, additional
margin or pass timing can change the result. Use the actual time window.

### Developer checks

Run the native checks with `./build.sh test tunnel`.
`build/dev/test_tunnel_gui --all` additionally runs the developer grid.
`build/dev/test_tunnel_sensitivity --all` compares complete protected messages
with an optimistic binary FSK receiver at 1200 divided by the selected
divider. Both sides get equal source power, duration, noise density and
outage timeline. The FSK reference knows exact timing and pays no sync cost.
Tunnel receives regenerated audio windows with zero frequency error in
this comparison. Use `--stream-outage` in place of `--all` for the 5× and
100× streaming test with variable noise guards, arbitrary input chunks and
a simplex interruption before every reply. Add `--normal-search` to that
test to search ±3 Hz with automatic CPU allocation. Use `--sweeps 3` to
measure the longer train against the same duration of slow FSK. The test
defaults to two sweeps, one worker and a zero-width frequency search.
`--ebn0` selects the test point relative to the nominal divided rate,
before coding overhead.
`--first-trial 1` changes both noise and initial outage phase. The wall
limit is 110 s or 300 s for the normal search. A timeout is incomplete
coverage. The default fixture is fresh. Supply the same `--fixture PATH --divider N`
to compare identical protected records across runs. The streaming test
flushes the last partial search hop at the end of each recording, as at a
real simplex turnaround. Optional `--trace-stripes` runs a separate blind
detection on each intact recording and reports aggregate misses, wrong
ordinals and initialization/body byte errors. These diagnostics cannot
correct or steer the streaming receiver. They add work to the measured time.
Keep any temporary comparison record only for paired development runs and
remove it when those comparisons finish.

### RF simulation and historical search checks

`build/dev/test_tunnel_sideband --compare` regenerates a page stripe
at each of 50× and 100× at four peak deviations from 1.5 to 3 kHz.
The two front ends share the nominal RF power, noise density and seed.
One uses a 200–3,450 Hz USB slice. The other uses a 12 kHz FM channel,
a phase-difference discriminator and audio filtering. These checks use
white noise, no spread and no synthetic FM threshold. A success requires
the correct ordinal and every data byte.

| RF C/N₀ (dB-Hz) | USB-D exact | FM exact |
|---:|---:|---:|
| 48 and 40, each | 8/8 | 8/8 |
| 36 | 8/8 | 7/8 |
| 33, 30 and 27, each | 8/8 | 0/8 |

These compare different noise bandwidths and the nonlinear discriminator.
They establish neither a fixed coherent gain nor a hardware threshold.
In a separate `--stress` check varying payload, flag count, offset, deviation
and noise, both coded rates recovered 24/24 at each of 27, 30, 33 and
42 dB-Hz. Earlier repeated pages recovered 14/24 and 23/24 at 27 dB-Hz
and 24/24 at 30 dB-Hz. Their matched USB-D and FM counts at 36, 33, 30 and
27 dB-Hz were respectively 8/8 and 8/8, 8/8 and 3/8, 7/8 and 0/8, and
4/8 and 0/8. Isolated stripes can be easier than a complete page.

At 33 dB-Hz the short-page check (`--short`) removed 10% of exchanges
at each edge plus every seventeenth exchange starting at index nine.
Both pages completed once, with 30/40 and 45/60 replies available at
50× and 100× respectively. The earlier format used 19 of 20 inner erasures at 100×. With v2 the
standard pages used 16 and 26 of 32 respectively. An additional 50×
USB-D test used only 24 replies from the second sweep, starting at
identity 40 with two gaps. It recovered the complete 16-byte page once.

With `test_tunnel_sideband --50-bit` at 33 dB-Hz and ±450 Hz search,
the receiver joined late and decoded the original 50-bit dictionary text
exactly once from the last 18 of 40 replies at 50× and the last 34 of 60
at 100×. These openings cost 33 and 35 encrypted symbols respectively.
Both exceed a standard page's 32-symbol erasure budget and fit the compact
page's 38-symbol budget. This is a simulated USB-D downlink with the
remaining replies present, separate from the post-FM comparison below.

The obstructed USB-D test (`--nano-pass`) sends the ten-bit `ab3pi`
page with fresh initialization for each pair of rates. Six replies
at each end and one in six of the remainder are missing, leaving 40
of 60. The model uses 2 kHz deviation, mild audio roll-off, varying
initial phase, carriers from 430 to 665 Hz and alternating ±1 Hz/s
residual drift. At 24 dB-Hz RF C/N₀ the receiver delivered the correct
read-only page once in all three runs at each rate. The 50-bit
`--edge-pass` case recovered both trials at each rate. At 27 dB-Hz
the 50-bit `--pass` case recovered both rates in one pair.

Earlier 50-bit development trials at 24 dB-Hz delivered 1/4 at 50×.
Relaxing the body confidence guard from 0.80 to 0.58 increased detections
but delivered 0/4. Checking the identity one decimated sample to either
side of the estimated start delivered 2/4 with the stronger guard.
These small trials used synthetic downlink noise and no delay spread.
The current receiver retains the stronger guard when there is no nearby
carrier peak. Blanket relaxation in a later experiment admitted four
spurious stripes in 12 s of noise and was rejected.

Separate cases exercised 112 Hz/s predicted drift in both directions,
an additional 43.25 Hz offset, unmodeled slopes up to ±3 Hz/s, three
initial modulation phases and modest audio roll-off. Two further stripes
decoded with carriers at 120 and 980 Hz, 430 Hz either side of the target.
These cases do
not combine all impairments. They assume the digipeater accepted every
simulated uplink and regenerated continuous-phase tones.

The four Auto profiles ran together on a Ryzen 5 PRO 5650U CPU in
`test_tunnel_sideband --monitor`. The table compares single runs of the
same test against `135b2c0f` and the revised library.

| Input | Before, wall seconds | After, wall seconds | Revised detections |
|---|---:|---:|---|
| 12 s of noise | 3.59 | 3.59 | None |
| 12 s of steady 550 Hz carrier and noise | 0.84 | 1.07 | None |
| 13.73 s of alternating 100× and 50× replies | 5.35 | 5.73 | All six, correct profile only |

The extra frequency checks cost time when a carrier is present. All three
cases stayed ahead of the input. These are short checks, excluding radio
and GUI service. Actual filters,
oscillator errors, clipping, interference and relay regeneration still
need physical validation.

The earlier predicted-pass check in `test_tunnel_gui --all` used 30.5052° N,
97.8203° W and starts at the bundled ISS epoch. With the tested elements,
the first 10° intervals were 395 s for ISS and 299 s for SONATE-2. The
mask excluded about 110 s and 100 s respectively compared with 5°.
With HF Best, no extra edge loss and the bulk grid, the two ISS entries
each recovered 41/80 stripes and SONATE-2 recovered 39/80. The summary
counted 121 received, 119 failed and zero stopped. AO-129 had no supported
trials. The 1,323 unavailable pass-use rows across the grid were counted
separately. The grid samples fading at a time relative to the pass length,
so changing the site or orbital elements can change these results. These
are stress tests with an assumed accepted uplink. They do not measure
a probability of message delivery.

The earlier developer grid with HF Best, a fixed 600 s pass and unblocked edges
recovered 28 of 80 stripes for each ISS entry and 31 of 80 for SONATE-2.
The ISS entries use the same channel seed. This grid includes deliberate
failures at high loss and some failures even at low loss under two-path
spread. It mixes manual post-FM and slow RF profiles. The following older
`test_tunnel_sensitivity` comparisons operate on post-FM audio throughout.

### Single-pass checks

`test_tunnel_pass` passes regenerated audio through the streaming
receiver. It removes complete replies including four consecutive losses
at 25×, 50× and the 60-exchange 100× page. Separate trials remove 10%
from the beginning, end or both ends of the shortest 50× and 100× pages.
Both rates recovered through the four Auto listeners when the local
forecast would have picked the other rate. An erasure-only check also
covers all 40–80 and 60–80 exchange counts with independent losses of
up to 10% at each end. Those checks assume the remaining replies are
correct. The GUI simulation recovered a 53-exchange page with 10
blocked replies in a 360 s pass. The pass test also checks a signed
8,248-byte file on a strong, interruption-free simulated 1× link.
The 22 records use 88 exchanges in 587.84 modeled seconds, about 112
delivered file bits/s. This ten-minute benchmark exceeds the longest
pass in the local reference week. A 450-second window fits 16 complete
1× records, or 5,944 signed file bytes under the same assumptions.
The 1× mode cannot repair an entire lost stripe in one sweep.

`test_tunnel_gui` evaluates the seven days starting at each built-in orbit
epoch at 30.5052° N, 97.8203° W, 240 m. At 5° minimum elevation, zero
additional configured obstruction and sufficient downlink reserve, 18
ISS and three SONATE-2 windows fit 100×. For standard pages the live
obstruction screen retained eight ISS windows at 100×. It chose 50×
for ten other ISS and three SONATE-2 windows for extra repair. Eight
ISS and eleven SONATE-2 windows fit only 50×, for 40 total opportunities.
The longest passes were 510 and 415 s.
A rigid 80-exchange requirement would miss every opportunity in that
sample. These counts assume geometric visibility and say nothing about
actual relay activation.

For a bounded comparison at the shortest 100× duration, run

```sh
build/dev/test_tunnel_sensitivity --stream-outage --page --normal-search \
    --divider 100 --sweeps 1 --exchanges 60 --ebn0 12 --trials 3
```

The comparison charges the full exchange budget separately. The equal-power
FSK control and Tunnel share a continuous regenerated-audio outage clock,
excluding uplinks, receive guards and hardware gaps. Different ciphertext
and outage phases affect the result.

### Coded page erasure bounds

`test_tunnel_simulation` checks every supported prefix and every placement
of a single contiguous burst, including a missing beginning or end. The
table gives the maximum number of lost exchanges tolerated at **every**
position, assuming all surviving replies are correct. These are erasure
bounds only. Other outage patterns can leave different equation ranks.

| Divider | Exchanges | Earlier four-copy page | Standard | 10, 26, 34 or 50 bits |
|---|---:|---:|---:|---:|
| 50× | 40 | 15 | 21 | 23 |
| 50× | 60 | 15 | 41 | 43 |
| 50× | 68 | — | 49 | 51 |
| 50× | 76 | — | 57 | 59 |
| 50× | 80 | 55 | 61 | 64 |
| 100× | 60 | 12 | 22 | 27 |
| 100× | 68 | 18 | 30 | 35 |
| 100× | 76 | 27 | 37 | 42 |
| 100× | 80 | 31 | 41 | 47 |

The four short forms have different body repair budgets. Losing too
many initialization rows limits the guaranteed burst lengths here.
At 50× the [paired order study](../_ref/algorithms-matrixModem/tunnel-paired-order.cpp)
tested 5,002 edge and periodic loss patterns across 40–80 exchanges.
The revised order retained at least 12 initialization rows, up from 10.
Adding an independent 20% chance of losing each remaining reply gave
10.74 expected misses across these masks for 10-bit messages, down from
15.61. These are [theoretical values](../_ref/algorithms-matrixModem/tunnel-paired-order.txt)
for erasures alone. Corrupt surviving symbols can still prevent delivery.

A separate model used 1,000 phases of a 17% blackout every 17.3 s for
each pass length, testing the midpoint of each 1.922 s reply and losing
10% at both horizons. With an additional 20% independent reply loss and
5% symbol errors, the expected count outside the ten-bit correction
bound fell from 1,148 to 1,019 across 41,000 masks, or from 172 to 167
in the shortest 1,000. This calculation omits acquisition, partial
overlaps and soft repair. The audio tests below measure those separately.

The [order study](../_ref/algorithms-matrixModem/tunnel-page-order.cpp)
compares 2,562 equally weighted loss patterns across 60–80 exchanges
with 10% removed at each edge, one missing reply every 4–12, or two
adjacent missing replies every 8–12, at every phase. With the same
outer code, the first revision cut the 50-bit failure count from 24 to
4 and the standard count from 49 to 31. A further
[constrained search](../_ref/algorithms-matrixModem/tunnel-adjacent-search.cpp)
examined 166,163 central placements after pruning. Its selected schedule
leaves **zero failures in all 2,562 masks for each compact class through
50 bits**, and 19 for the 16-byte class. The masks have equal weight.
They are stress cases, not a distribution of satellite outages.

For example, remove six replies at both ends of 60 and every fourth reply
in between. One phase left only seven of eight required initialization
rows despite 36 received replies. All four phases now deliver the sealed
10, 18, 26, 34 and 50-bit test pages from correct stripes and reject a
wrong channel. With every sixth reply missing, all phases retain ten
initialization rows. The `--periodic-pass` USB-D test also delivers
`ab3pi` at both rates with 36 replies at 30 dB-Hz in the former failure phase.

The 50-bit single contiguous outage guarantee stays at 27 of 60 and
47 of 80. It improves from 27 to 31 at 63 exchanges and 42 to 47 at 79,
but drops from 35 to 31 at 66 and 42 to 37 at 74. See the
[per-prefix results](../_ref/algorithms-matrixModem/tunnel-page-order.txt).

At 100× every 60–80 exchange prefix also retained full rank and enough
standard-page symbols for all nine phases of two adjacent missing replies
in every nine, plus 10% lost at both ends (rounded down). None of these
calculations models weak surviving symbols or guarantees delivery by radio.

### Combined horizon loss and periodic interruption

For matched runs, use the same temporary `--fixture PATH`, trial indices
and `--exchanges 60` with the preceding command. Add `--lost-leading 6
--lost-trailing 6` to omit six replies on each side. For the 50× half use
`--divider 50 --sweeps 2 --ebn0 8.98970004336`. This matches the 100×
12 dB trial at 22.79 dB-Hz. Each pair uses 400.8 modeled seconds, common
noise seeds and the same protected message. A 17% blackout repeats every
17.3 s of regenerated audio. Boundary losses are additional. These tests
use zero actual frequency offset, ±3 Hz search and no spread.

The earlier four-copy format gave the following results.

| Exchanges | Lost at each end | 100× complete | 50× complete |
|---|---:|---:|---:|
| 60 | 0 | 3/3 | 3/3 |
| 60 | 6 | 0/6 | 6/6 |
| 68 | 6 | 0/3 | 3/3 |
| 76 | 7 | 3/3 | 3/3 |

Trials 0–2 used one initialization for both 60-exchange cases. Trials
3–5 shared a second fresh initialization across both rates and all three
obstructed durations. The longer trains test
additional airtime. Two alternative 100× transmission orders improved
some erasure projections but reduced the first unobstructed result to
1/3 and 2/3 without recovering the blocked pages. The original 100×
order was retained in that version. Pooling confidence helped resolve conflicting copies
in a focused receiver test but did not rescue the shortest combined-loss
case. These small samples motivate reserving room for a clear interval
when obstruction is expected. They do not establish a sensitivity ranking
or a guaranteed minimum pass length.

The earlier repeated-row v2 rerun used the same post-FM audio conditions, trial indices and
durations with freshly sealed v2 fixtures. The standard text is
`CQ TEST AB3PI`. For the then 50-bit text `ab3pi 1 go` replace `--page` with `--short-page`
and use batches starting at 6 and 12. For 21.29 dB-Hz set `--ebn0` to
10.5 at 100× and 7.48970004336 at 50×. Each pair of rates shares a fixture
and noise seeds. The four noise levels reuse the same compact fixtures.
For the two weakest rows, subtract 1.5 and 4.5 dB respectively from
each rate's 21.29 dB-Hz setting.

| Page | Exchanges | Lost at each end | Audio C/N₀ (dB-Hz) | 100× complete | 50× complete |
|---|---:|---:|---:|---:|---:|
| Standard | 60 | 0 | 22.79 | 3/3 | 3/3 |
| Standard | 60 | 6 | 22.79 | 6/6 | 6/6 |
| Standard | 68 | 6 | 22.79 | 3/3 | 3/3 |
| Standard | 76 | 7 | 22.79 | 3/3 | 3/3 |
| 50 bits | 60 | 6 | 22.79 | 6/6 | 6/6 |
| 50 bits | 60 | 6 | 21.29 | 6/6 | 6/6 |
| 50 bits | 60 | 6 | 19.79 | 5/6 | 5/6 |
| 50 bits | 60 | 6 | 16.79 | 0/6 | 0/6 |

The same trial missed at both rates at 19.79 dB-Hz. Before the shared
dictionary revision, two other 50-bit fixtures encoding `meet at noon et`
gave 6/6 at each of the three stronger levels and 0/6 at 16.79 dB-Hz
at both rates. The text and fresh random initialization changed together,
so the one-trial difference cannot be attributed to compression.

In one development trial the standard 100× page missed at 60 exchanges
when ranking a symbol by its weaker byte alone. Ordering by the product
of the two support values recovered that fixture. The standard cases
include development fixtures. These small tests exercise the whole page
decoder on regenerated audio. They cannot establish an RF threshold,
field reliability or a dB gain. In particular, the radio, uplink acceptance
and actual digipeater regeneration are outside the comparison.

### Soft-decision page comparison

The [interval study](../_ref/algorithms-matrixModem/tunnel-interval-study.cpp)
compared 8, 10, 12 and 16-bit intervals at equal energy. With ideal
synchronized coherent signs, Gaussian noise at 15.79 dB-Hz and a contiguous
25% signal outage, the 88-sign case gave 1,123, 901, 853 and 806 symbol
errors in 2,048 trials respectively. The 144-sign case gave 338, 185, 110
and 117. See [paired results](../_ref/algorithms-matrixModem/tunnel-interval-study.txt).
The 12-bit pair takes 2 × 4,096 × 12 transform operations against
65,536 × 16 for the full 16-bit search, about one eleventh before
combining the shared bits. These calculations exclude acquisition,
the actual Bell 202 waveform and outer repair.

The following development tests ran complete coded pages through regenerated audio
using the horizon and periodic losses above. Each pair uses identical
sealed content, exchange count and audio C/N₀. The receiver sees arbitrary
input chunks with no supplied start. Each row consists of two three-trial
batches with distinct initializations. The 60-exchange 50-bit rows reuse
the earlier repeated-row fixtures. The 40-exchange case is below the
100× minimum. These runs preceded the dedicated `ab3pi` token, the
additional initialization retry and the revised 50× order. The current
26-, 34- and 50-bit diagnostics substitute `ab3pj` for `ab3pi` to preserve
the tested source lengths.

| Text | Bits | Exchanges | Modeled seconds | Audio C/N₀ (dB-Hz) | 100× complete | 50× complete |
|---|---:|---:|---:|---:|---:|---:|
| `ab3pi` | 26 | 40 | 267.2 | 16.29 | — | 4/6 |
| `ab3pi` | 26 | 60 | 400.8 | 16.29 | 6/6 | 6/6 |
| `ab3pi 1` | 34 | 60 | 400.8 | 16.29 | 5/6 | 6/6 |
| `ab3pi 1 go` | 50 | 60 | 400.8 | 16.79 | 5/6 | 6/6 |
| `ab3pi 1 go` | 50 | 60 | 400.8 | 16.29 | 3/6 | 6/6 |
| `ab3pi 1 go` | 50 | 80 | 534.4 | 15.79 | 6/6 | 6/6 |

For `test_tunnel_sensitivity --stream-outage --normal-search --trials 3`,
use `--micro-page` starting at trials 50 and 56, `--tiny-page` at 38
and 44 or `--short-page` at 6 and 12 (26 and 32 for 80 exchanges).
Set both horizon losses to one tenth of the exchange count. Use 100×
with one sweep and `--ebn0` of 6, 5.5 or 5 for 16.79, 16.29 or
15.79 dB-Hz respectively. Use 50× with two sweeps and subtract
3.01029995664 dB. Share one temporary fixture per batch between rates.

The improvement over the earlier 0/6 at 16.79 dB-Hz combines acquisition,
coding, interleaving and erasure handling. The 80-exchange row spends a
third more time than the 60-exchange row. These small development samples
do not establish a fixed gain, a winning rate under all conditions or an
RF threshold. The post-FM experiment bypasses the radio discriminator
and assumes a successful uplink.

### Ten-bit callsign diagnostic

The current `--nano-page` test encodes `ab3pi` with the shared dictionary.
The receiver learns neither the expected text nor its length. At 100× it
can join late with **eight clean initialization rows and nineteen intact
encrypted symbols**. The stream test delivers exactly once from those
27 replies, rejects the wrong channel and withholds delivery at 26.
At 50× each reply carries two symbols. The same required information
can fit in fewer replies, depending on their positions.

The following counts are exact page recoveries in the regenerated audio
test above. Each pass loses the first and last 10% of replies plus 17%
of the signal every 17.3 seconds of audio. The receiver searches ±3 Hz
from arbitrary input chunks. The actual carrier error is zero. The
modeled exchange duration includes both directions and turnaround.

| Exchanges | Modeled seconds | Audio C/N₀ (dB-Hz) | 100× complete | 50× complete |
|---:|---:|---:|---:|---:|
| 40 | 267.2 | 16.29 | — | 2/6 development, 6/12 fresh |
| 60 | 400.8 | 16.29 | 6/6 | 6/6 |
| 60 | 400.8 | 15.79 | 5/6 | 4/6 |
| 80 | 534.4 | 15.79 | 6/6 | 6/6 |

Use `--stream-outage --normal-search --nano-page --trials 3` with
`--first-trial` 50 and 56 for 16.29 dB-Hz, 62 and 68 for 15.79 dB-Hz,
and 74, 80, 86 and 92 for the fresh 40-exchange comparison. Set
`--exchanges`, `--lost-leading`, `--lost-trailing`, `--divider`, `--sweeps`
and `--ebn0` as above. Within each batch reuse the same `--fixture` across
rates, orders and pass lengths. A new fixture changes the random
initialization and can change the outcome.

As a longer control, the current 50-bit `ab3pj 1 go` page completed
5/6 at 100× and 6/6 at 50× using 60 exchanges at 16.29 dB-Hz
(`--short-page`, starting trials 6 and 12). Different text and fresh
initializations prevent assigning a dB gain to the dictionary alone.

The earlier 50× order recovered 4/6 development and 8/12 fresh pages
at 40 exchanges. It recovered 6/6 at 60 exchanges and 16.29 dB-Hz,
and 3/6 at 60 exchanges and 6/6 at 80 exchanges at 15.79 dB-Hz.
Tunnel uses the revised order
for its stronger worst-case periodic loss protection across the full
range of pass lengths. These paired audio trials show **no demonstrated
short-pass sensitivity gain** from reordering. Keeping the first 40
exchanges unchanged in the order search yielded no improvement under
the same burst constraints. Revisit the order if larger independent
short-pass or recorded downlink trials confirm a disadvantage.
The clearest practical improvement here is using the available pass
for more distinct repair symbols. Even a ten-bit message still needs
its random initialization, timestamp and full integrity tag.

### Matched weak-page checks after joint header and body scoring

These paired simulations compare the Tunnel library at `135b2c0f` with
the revised receiver and transmission order using the **same current test
harness** on each. A success requires an intact, integrity-checked message
equal to the source. Neither the expected length nor the text is given
to acquisition. Each pair shares a sealed transmitter fixture, transmit
duration and noise settings. An incorrect-channel test independently
checks rejection. The packet callsign stays separate from the text.

The RF test uses the USB-D simulation described above with 60 exchanges,
40 visible, no delay spread and 23 dB-Hz. Two rates share each source.
The initial set uses one noise schedule across seven sealed fixtures.
The second set uses three further noise schedules, each with a separate
fixture for each of three lengths. Each cell counts complete pages out
of attempted pages.

| Dictionary bits | Initial RF before | Initial RF after | Additional RF before | Additional RF after |
|---:|---:|---:|---:|---:|
| 10 (`ab3pi`) | 0/4 | 4/4 | 3/6 | 4/6 |
| 18 (`ab3pi 1`) | 0/2 | 1/2 | 2/6 | 4/6 |
| 26 | 0/2 | 2/2 | — | — |
| 34 | 0/2 | 1/2 | — | — |
| 50 | 0/4 | 1/4 | 2/6 | 3/6 |
| **Total** | **0/14** | **9/14** | **7/18** | **11/18** |

The additional RF set kept all seven earlier successes. At 24 dB-Hz
both versions recovered four of four controls with one 10-bit and one
50-bit page at each divider. The 23 dB-Hz trials still missed six of ten
50-bit pages. Decoding more packets need not recover the initialization
or enough correct body symbols.

The separate **post-FM audio** test omits RF filtering and demodulation.
Its C/N₀ values cannot be compared directly with the RF numbers. It omits
10% of exchanges at each end and blanks 17% every 17.3 s within the
continuous audio scenario. It uses the normal ±3 Hz search, zero actual
offset and three trials per sealed fixture. For 40, 60 and 80 exchanges
respectively the test points are 16.29, 15.79 and 15.29 dB-Hz.

| Dictionary bits | 50× before | 50× after | 100× before | 100× after |
|---:|---:|---:|---:|---:|
| 10 | 11/15 | 12/15 | 8/12 | 11/12 |
| 18 | 9/9 | 8/9 | 2/3 | 2/3 |
| 26 | — | — | 0/3 | 1/3 |
| 34 | — | — | 3/3 | 3/3 |
| 50 | 8/9 | 9/9 | 6/9 | 7/9 |
| **Total** | **28/33** | **29/33** | **19/30** | **24/30** |

Development cases improved from 32/45 to 38/45, with nine gains and
three regressions. The separate 18 cases kept the same 15 successes.
At the shortest 40-exchange 50× setting the ten-bit result stayed 9/12.
In six of seven development misses, fewer than eight correctly received
initialization rows remained. Requiring more absolute header energy
before changing identity on a timing refinement gained an 18-bit case
but lost a 10-bit case, so the simpler rule remains. These small, partly
correlated samples establish neither a sensitivity threshold nor a field
delivery probability.

To reproduce the geometry with a fresh temporary test record, run

```sh
build/dev/test_tunnel_sensitivity --stream-outage --nano-page --normal-search \
    --divider 100 --sweeps 1 --exchanges 60 --lost-leading 6 --lost-trailing 6 \
    --ebn0 5 --trials 3 --first-trial 51 --fixture local-evidence/page.bin
build/dev/test_tunnel_sideband --rf-pass 23 10 local-evidence/page.bin 1
```

The RF command reads the fixture and runs both dividers. The optional
last argument selects a noise schedule (default 0, additional runs 1–3).
For 18, 26, 34 or 50 bits use `--status-page`, `--micro-page`,
`--tiny-page` or `--short-page` respectively, with a separate file per
batch. For 50× use two sweeps and subtract 3.0103 dB from the 100×
nominal Eb/N₀. The 40- and 80-exchange cases use 5.5 and 4.5 dB before
that subtraction, with four and eight exchanges removed at each end.
The table gives `--first-trial` for each three-trial audio batch. Bold
numbers are the additional cases. A missed page causes an unsuccessful
exit even when the harness finished the entire requested comparison.

| Bits | 50×, 40 exchanges | 50×, 60 | 100×, 60 | 100×, 80 |
|---:|---|---|---|---|
| 10 | 41, 44, **21**, **24** | 77 | 51, 54, **31** | 71 |
| 18 | 81, **34** | 87 | 84 | — |
| 26 | — | — | 61 | — |
| 34 | — | — | 64 | — |
| 50 | 47, **27** | 67 | 57, **37** | 74 |

A separate 25× post-FM experiment with shorter, 24-sign Walsh words
recovered a 10-bit page at nominal 2 dB Eb/N₀ in 40 exchanges where the
existing path missed through 60. At 4 dB it took 40 exchanges for the
50-bit control where the existing path needed 20. Neither recovered the
0 dB case. The extra processing and 50-bit regression weighed against
changing manual 25× operation on this evidence.

### Earlier single-pass comparison

The following comparison predates the revised 50× second sweep and the
additional page confidence check. It used the normal ±3 Hz search at zero
actual offset, no spread and a 17% blackout every 17.3 s with noise
continuing. The binary FSK control knew the timing and used the same
protected page, downlink airtime and power. Each three-trial batch used
one fresh initialization. The six-trial rows also include a second batch
with `--first-trial 3`. The first four rows use trials 3–5.

| Divider | Exchanges | Modeled seconds | Audio C/N₀ (dB-Hz) | Tunnel complete | Known-timing FSK complete |
|---|---:|---:|---:|---:|---:|
| 5× | 24 | 147.52 | 35.80 | 3/3 | 3/3 |
| 10× | 32 | 196.69 | 32.79 | 3/3 | 3/3 |
| 25× | 40 | 267.20 | 28.81 | 3/3 | 3/3 |
| 50× | 80 | 534.40 | 25.80 | 3/3 | 3/3 |
| 100× | 60 | 400.80 | 22.79 | 5/6 | 0/6 |
| 100× | 60 | 400.80 | 19.79 | 3/6 | 0/6 |
| 100× | 68 | 454.24 | 19.79 | 3/3 | 0/3 |
| 100× | 80 | 534.40 | 16.79 | 0/3 | 0/3 |

The shortest 100× page lost a trial even at the nominal 12 dB planning
point. Additional exchanges provide more repair opportunities, but at
6 dB even 80 exchanges failed in this sample. These small comparisons
do not establish an RF sensitivity threshold or a probability of delivery.
They omit the uplink packet acceptance and FM discriminator thresholds.

In a separate erasure-only check, the first 60 positions tolerated a
12-exchange blackout at all 60 cyclic starting positions. A periodic-loss
check varied the period from 12 to 24 s by 0.2 s, the phase in hundredths
of a cycle and the exchange interval between 1.922 s of contiguous audio
and 6.68 s of simplex operation. With 17% loss evaluated at each start,
stride 11 and offsets 0, 14, 9 retained enough data in 11,298 of 12,200
cases. Stride 7 and offsets 0, 3, 6 retained enough in 10,481. These are
design comparisons on the same grid used to choose the layout.

The eight-divider HF Best developer grid recovered 29/80 exact bulk
stripes for each ISS service and 28/80 for SONATE-2. AO-129 contributed
tracking-only projections. The 1,600 projected rows reuse the waveform
trials, which deliberately include losses beyond failure. They count
neither independent messages nor live contacts.

### Earlier bulk interruption experiments

These engineering comparisons use native generated audio. A full two-sweep
record occupies about 93.4 s of downlink audio at 5× or 2,242 s at 100×,
before the time for uplinks and relay turnarounds. The 100× test spans
more audio than an ordinary single LEO pass. Retaining partial reception
between passes matters.

* At 5× a 120 ms blackout in the same data position on every reply at
  34 dB-Hz defeated two identical data layouts despite 50 detections.
  Shifting the second layout by half a stripe recovered the same message
  in the matched experiment. At 100×, rotating a fixed order still lost
  the record in a 12 dB periodic-outage example. Permuting pairs of bytes
  between sweeps recovered it.
* At 100× a longer pilot alone still failed at 9 dB. Carrying the pilot
  phase into stripe identification recovered the example. Extending the
  identity from 40 to 80 characters at the expense of five data repeats
  helped at 6 dB. An interrupted example still had at least 28 missing
  and 11 wrong inner symbols. That costs 50 repair symbols. The 64-symbol
  code covers this mix, tested separately from acquisition.
* At 2× an interrupted run had enough remaining parity but two distinct
  erroneous readings blocked an agreeing pair in the initialization.
  Reweighting each stripe by its mean confidence failed to recover that
  record. The unique leading byte rule recovered it. The decoder still
  rejects two equally supported values and a wrong record integrity tag.
* The developer HF Best grid gave 19 exact stripes out of 60 waveform
  trials for each ISS service and 20 of 60 for SONATE-2. It deliberately
  includes losses past the failure point. Its 1,200 planning rows include
  300 unavailable AO-129 rows. These are neither independent messages nor
  measured probabilities. Strong two-path audio sometimes defeated even
  the fast profiles. A trial equalizer helped one 2× example but worsened
  a 3× example from 6 to 40 wrong bytes out of 40 and left a 1× failure
  unchanged. Choose the fast profiles manually only with a suitable link.

### Earlier six-divider bulk comparison

Each row compares six dividers in noise alone and again with the signal
absent for 17% of every 17.3 s. Noise continues during each outage. The
operator's downlink-loss setting and RF SNR are different quantities from
the nominal post-FM audio Eb/N0 used here. At 6 dB this gives 29.80 dB-Hz
at 5× and 16.79 dB-Hz at 100×. The FSK reference uses the same encrypted
record, parity and integrity checks. It combines across cyclic repetitions
while Tunnel searches the full regenerated audio for the payload.

| Nominal Eb/N0 | Trial and ciphertext SHA-256 prefix | Tunnel complete | Known-timing FSK complete |
|---|---|---:|---:|
| 9 dB | 0, `c1111c1b67c5` | 12/12 | 12/12 |
| 6 dB | 0, same record | 12/12 | 12/12 |
| 6 dB | 1, `1d617eb3d03a`, fresh initialization and changed noise and outage phase | 12/12 | 12/12 |

The streaming test also recovered both 5× and 100× at 6 dB with the
same outage pattern, the frequency search fixed at zero and a four-second
history bound checked on every input chunk. It took 24 and 912 stripe
detections respectively to recover the message. Detections can include
duplicates and errors. These bounded examples establish recovery in the
specified cases. They cannot establish equal sensitivity over a range of
RF conditions, oscillator errors or unknown relay behavior.

### Normal frequency search

The normal receiver searches ±3 Hz even when the test audio has no offset.
With automatic CPU allocation, both 5× and 100× recovered the interrupted
9 dB example in two sweeps. At 6 dB, 5× still completed but 100× **failed
with two sweeps**. The extra frequency hypotheses matter at low signal
levels. After 963 detections, the confidence-weighted reconstruction
had 59 erased and 13 wrong inner symbols, costing 85 checks against a
budget of 64. It also lacked a correct initialization vote at one position.
Keeping only the latest observations cost 127 checks. These diagnostic
counts compare against the original *after* reception. The decoder has
no access to the original.

On the same record and channel, the third sweep recovered the message
after 1,170 detections. The initialization was then correct and 42 erasures
plus 11 errors used the full 64-symbol budget. A fresh encrypted record
(`eea23481fdc0`, trial 1) with changed noise and outage phase also
completed after 1,307 detections. The known-timing FSK reference recovered
both records in the same allocated three-sweep airtime. These two examples
at the lower test point motivated the former three-sweep 100× Auto setting. A complete
three-sweep 100× train takes about 56 minutes of downlink audio per record
before any gaps. A long interruption, inadequate coverage over subsequent
passes or a lost relay uplink can still prevent delivery.
