# Legacy Modem

Choose **Legacy Modem** in the Modem dropdown to open Console. Choose
**Satellite Radiotellegraphy** to open Legacy Satellite directly.
**Console** normally starts simplex reception on the selected audio device.
After a switch from Matrix Satellite it observes Matrix instead.
**Web of trust** manages independent Legacy signing keys.
**[World Map PNT](legacy-world-map.md)** plots received
FT8/FT4 grids and location reports such as `DE K1ABC QTH FN42` or
`QTH 42.5N 71.2W`. Use **Frequencies** for calling and reference
stations. Enable **Developer mode** to reveal **Morse practice** and
**Sim / Live** for local keying and receiver checks. Changing tabs keeps the draft.

## Quick diagnostic templates

Open **Templates** from **Console** or **Satellite**. Enter **My callsign**
(shared with Console and Web of trust) and verify the four-character grid.
Leave **Grid** blank to use the applied satellite station when available.
Type **Other callsign** yourself for a sign-off.

| Button | Example draft |
| --- | --- |
| **Use CQ** | `CQ AB3PI EM10` |
| **Use 73** | `K4YYL AB3PI 73` |

Each button replaces the editable draft with one line. Check it and press
**Transmit** separately. Changing the inputs leaves the existing draft
alone. An incomplete template stays disabled. In FT4 and FT8 the line must
also fit one packet. No call is taken from received text.

Choose **FT4** or **FT8** under **Modulation** to enable **FT TX slot
(UTC)**. Console, Templates and Satellite share **Next available**,
**Even** and **Odd**. Opening Templates keeps the current tuning,
tracking state and slot. A draft button never changes the period.

## Live satellite operation

Choose **Legacy Modem → Satellite** for a live contact. Check
[**Satellite Tuning**](gui-contract.md#shared-transceiver-controls)
on the top row. With **Auto**, opening the tab starts receive
tracking on native Linux. **Stop tracking** releases the
radio and stays in effect until you choose **Start tracking**. The
**Satellite Matrix** shortcut in the main dropdown opens Matrix instead.
For a device-free view of the satellites and next 24 hours of passes, choose
**Screensaver**. Its orbit dropdown filters the map and pass list to **LEO**
(default), **GEO**, or **LEO Tunnel**. LEO includes SONATE-2. LEO Tunnel also
shows the Tunnel packet-service labels for the ISS and SONATE-2. The list
groups services on the same spacecraft into a single entry per pass.
Its satellite selections and pass previews are for
visualization only. Entering Screensaver releases active radio and audio
control and cancels pending transmissions.

* **FORCE: Matrix Modem** leaves Matrix in control while you watch the
  waterfall. **A scheduled Matrix send stays armed.** Legacy has no
  independent transmitter in this view. Use **Cancel Matrix TX** to
  disarm it or choose **Satellite Matrix** to inspect it. After cancellation,
  switch to **Auto** to operate Legacy from this page.
* **FORCE: Legacy Modem** keeps the Legacy tracker selected across pages.
  You can follow one satellite with the Matrix Console or Fast modem on
  its paired audio. Use a linear data split for software audio and operate
  PTT yourself. Check the active split, sidebands and pass first. Voice
  microphone and receive-only routes are for listening from the borrowing
  modem. Borrowing supplies no pass scheduling or automatic keying.
  **Radio control → Manual** stops Legacy tracking. Return to **Auto**
  under **Satellite Tuning** for fixed-dial operation outside Satellite.

The three buttons above the list switch between **Satellites** for live
selection, **Passes** for the next 24 hours and **Setup** for station
settings and operating notes. You can browse predictions with tracking
stopped.

1. Connect the IC-7100 directly by USB. Use CI-V address `88h` at 19200
   baud with firmware supporting commands 25 and 26. Close other radio
   controllers. Under **Setup**, leave **IC-7100 USB port** blank or give the
   local A port, such as `/dev/ttyUSB0`. Data Pump pairs the radio with its
   built-in USB sound card. If it disappears, tracking retries the same
   radio by USB identity, including a changed port number during automatic
   discovery. A missing pair stops satellite audio. Reconnection resumes
   listening only. Press **Transmit** again for a new send. See
   [serial access and optional persistent setup](matrix-satellite.md#transmitting-under-direct-control).
2. Check the station marker. The initial site comes from saved predictions,
   otherwise Cedar Park, Texas. Right-click the map to place it. For manual
   coordinate entry, enable **Developer mode** and open **Setup**. Enter
   negative longitude for locations west of Greenwich. Use
   **Satellite Predictions → Files → Reload predictions**
   to explicitly reload the shared orbit files. **Apply** applies station edits for this session and refreshes
   the shared data in its station context. Use **Satellite Predictions → Files → Save predictions** to keep the applied station and changes
   to live beacon measurements and fits alongside eligible Matrix and Tunnel updates. No modem
   downloads orbital data. See [updating, reloading and undoing predictions](matrix-satellite.md#import-and-save-local-predictions).
3. Select an operation. Click a satellite or use **Auto**. Normally Auto
   takes the highest eligible pass and stays with it above **Min. elevation**.
   The default is 5°. Choose **−5°** to start listening early or keep
   listening after predicted set. Below 0° Legacy prepares only the receiver.
   Keep physical PTT released. The extra listening time is useful when
   the predicted rise or local horizon is uncertain. It does not establish
   a usable path or relax clock validation.
   **Maintain predictions · RX only** rotates among eligible passes instead.
   The list shows predicted elevation, planned RX dial in MHz for compatible
   modes, and status. A visible satellite can have an inactive transponder.
   Left-click a satellite on the live map to pin it. Click it again to
   return to **Auto**. Right-click Earth
   to place your station. Rings show geometric visibility at the selected
   minimum elevation. Geographic tracks project forward. Green dots come from Legacy
   station reports and do not establish which satellite carried a message.
   Choose **3D globe** and drag to rotate the view. For [antenna pointing](gui-contract.md#satellite-maps-and-antenna-pointing),
   use a compass-aligned **2D zoom** view or **Planetarium**. **Full map**
   expands the current view. Set **Uplink (Self) radius** here to indicate your
   location uncertainty. It defaults to 5 miles. Developer mode adds
   latitude and longitude fields in **Setup**. Choose **GEO** under
   **Orbit** to view QO-100. Changing this filter alone leaves the radio
   on its current target.
   Drag the scrollbar below the map to preview up to 24 hours ahead.
   Release to watch the pass advance in real time from the selected
   moment. The clock shows the station time at that point in the pass. Positions, tracks,
   rings and daylight follow that time. The darker side of Earth is night.
   The radio and pass list stay live. You can rotate the preview without
   selecting a new target. Return to the left edge for live map controls.
   Press **Escape** or **Back to Satellite** to return without retuning.
   Check the schedule and listen before calling. Auto can follow FO-29
   and both AO-7 modes for CW or SSB. AO-7 needs sunlight. When both
   modes fit, Auto tries the other after 120 seconds on the current one.
   A software send, held microphone PTT or pinned target prevents that
   switch. Pin a mode to stay with a conversation. A listed transponder
   may be silent, in another mode or unavailable for data.
4. Wait for tuning confirmation. With no eligible pass, tracking requests
   **440.000 MHz FM**, simplex VFO, with **254.1 Hz TSQL**. A matching tone
   can still open the squelch. Keep physical PTT released while parking,
   receiving a beacon or changing modes. The software cannot lock out the
   microphone. Under **Auto**, leaving the tab cancels Legacy playback and attempts to restore
   the borrowed radio settings if still unchanged. **Stop tracking** reports
   the result of that attempt. A restored dial can be the split you started
   with. Parking is a separate operation. If USB disappeared, settings
   were skipped or the state is unknown, check PTT, both VFOs, split,
   modes, power and audio at the station before using the radio again.

**Resuming satellite audio.** When Legacy takes over from Matrix, it waits
for the previous input to close and the IC-7100 to confirm tuning. The
waterfall keeps its history while the radio is parked between passes.
The status below it distinguishes this idle period from stopped tracking,
missing USB hardware and an input that is still opening.

During passive satellite reception, Legacy requests a restart if the
paired sound card delivers no samples for two seconds, including when
the first block never arrives. Silent samples count as working audio.
Legacy waits for capture to close before trying the paired device again.
It never switches to the computer microphone or retries a transmission.

**Finding a pass.** Choose **Passes** to see the next 24 hours in order
of rise. **Pass list** defaults to **All passes**. With the same station,
predictions and elevation cutoff, this includes the same LEO passes as
Screensaver, even when you pin a satellite or select a different radio
operation. During **Maintain predictions · RX only**, the pass list and
map can use a more recent local receive estimate. The **GEO** view lists
QO-100 when it is above the cutoff.

Choose **Match radio** to show only passes compatible with the current
operation. With a pinned target, this narrows the list to that target.
Changing the filter leaves tracking and tuning alone. If a preview drops
out of the list, the map returns to live time. **Min. elevation** in
**Setup** sets the cutoff for both the forecast and live tracking.
Each row shows the start in station time, peak elevation, total time above
the cutoff and wait until rise. **Now** marks a pass already in progress.
Both AO-7 modes share a row unless you pin one mode and choose
**Match radio**. **Dark** means AO-7 is in eclipse at the peak.
The [**FT rating**](gui-contract.md#satellite-maps-and-antenna-pointing)
beside each name summarizes public FT activity. For example, **FT High**
and **13/run** on RS-44 indicate high popularity and about 13 completed
contacts per reported FT4 run. **FT N/A** means no applicable FT path.
Visibility alone cannot confirm an active relay.

**How early should I listen?** The second line under **Satellites** describes
the current or next pass above the cutoff in the next 24 hours. **Passes**
shows the same estimates for each window. For example, **Start ±5.5s**
suggests starting at least 5.5 seconds early. **Doppler ±63 Hz peak**
estimates the remaining RX frequency uncertainty at peak elevation. Allow
extra room for clock error, oscillators, transponder drift and other users'
uplinks. A combined AO-7 row uses the larger RX allowance for the
included modes.
**Start —** means no reliable rise time, including continuous coverage,
no pass in the window or a marginal pass that might disappear. **Hz now**
uses the current geometry when there is no distinct peak to quote.

These are [model estimates](../_ref/satellite/Astra-6.3/pass-readouts.md#legacy-pass-start-and-receive-doppler),
including the site radius in the shared station settings (default 5 mi).
**Orbit** and **site** separate the contributions in Hz. Each is rounded
up for display, so their sum may exceed the displayed total by 1 Hz.
If the site term dominates, improve the station coordinates and height
before choosing a smaller radius. The receiver uses the actual projected
velocity where available and retains a conservative fallback for warped
trajectories. **TLE** uses element age. **Hist.** marks the
[spacecraft-specific age scenario](matrix-satellite.md#offline-forecast-uncertainty).
**Fit** uses a local correction supported by beacon measurements. **Fit (age)** retains the correction with the
age-based allowance when the data cannot support a narrower estimate.
**Fit/TLE** means the correction expires between rise and peak.

Click a pass to highlight the satellite at its peak in the current view.
If the peak falls outside the preview window, the map shows the nearest
available time. The live radio target stays unchanged and no transmission
is scheduled. Drag the scrollbar to the left edge to return to live time.
If the list warns about old orbital elements, update the local predictions
and click **Apply**.

**Voice.** Use **Voice · FM / SSB**, **FM voice** or **SSB voice** with the radio's
speaker, microphone and physical PTT. FM sets the 67 Hz uplink access tone
for SO-50 and the ISS cross-band repeater. SO-50 may need separate timer
activation. **SO-50 · arm tone 74.4 Hz** pins SO-50 and sets the uplink
tone only. Listen first. If needed, wait for tuning confirmation, use
physical PTT for two seconds and release it, then select **FM voice** to
restore 67 Hz for the ten-minute window. Legacy voice leaves the burst to
the operator. [Scheduled Matrix messages](matrix-satellite.md#matrix-fm-repeater-experiment)
have their own automatic activation. If the SO-50 downlink steps up, try
+5000 Hz on RX. Leave the uplink alone.
Inverting linear transponders use USB down and LSB up. Noninverting ones
use USB both ways. Detected microphone PTT holds both tuning and RF power
until you release it, so use short overs when Doppler is changing rapidly.

**Tuning by ear.** The [tuning bar](matrix-satellite.md#satellite-tuning-bar)
in the shared transceiver row shows downlink above and uplink below.
Start dragging or scrolling in the top third to adjust reception or the
bottom third to adjust transmission. Start in the middle third to move
both together and keep your correction on a linear relay. If the halves
are apart, the downlink moves to the cursor as soon as you press.
Double-click for automatic tuning, or drag both halves to the same snap
point to pair them again. Move away to see a brief frequency readout.
Within a passband, scroll to move 100 Hz per step
without snapping to presets. This keeps your audio cursor and receiver
calibration, even when the needle lands on the FT marker. Click or drag
to tune in 50 Hz steps where the strip has at least three pixels per
step, otherwise 100 Hz. FT and Matrix presets have wider snap zones. A click
pins the displayed satellite. **FT4/8** recalls the same automatic
placement as **FT4 search**, keeping FT8 if already selected. Both
restore the 1500 Hz first tone and clear a previous manual channel
offset. The blue-gray band shows the active wide IF search. The amber
preview follows the nominal USB dial. Moving the audio cursor moves the
needle within that window. See the
[search placements and radio dials](legacy-frequencies.md#satellite-search-presets). Selecting a
beacon switches to receive-only monitoring. An FM marker selects voice
without activating a repeater timer. An ordinary sweep keeps a compatible
voice or data mode. The **Matrix** mark is a frequency reference here.
The dim green band shows the nominal Matrix Auto search around it.
The inner band marks possible carrier centers and the outer band the
tone extent. It helps a Matrix Console operator using Legacy tracking
estimate how much translation error a search could cover. Actual
acquisition depends on the pass and receiver settings.
When following Matrix, the strip uses the Matrix tracker's tuning rules.
Frequency changes never trigger a transmission.

For an exact channel on the displayed linear satellite, replace the
number in **Satellite Tuning** and press **Enter**. The dimmed **Offset
frequency** menu item tracks the signed displacement from the nominal
downlink center. Legacy converts that displacement to its receive offset
relative to the selected mode or FT preset. The two numbers can differ
in magnitude or sign. An edit here pins the displayed satellite.

**Offset (Hz)** is available with Developer mode off. Leave it on **Auto**
for ordinary operation. Click the field to enter a signed channel offset
and click **Apply**. On a linear relay this moves the receive channel and
its paired uplink. On FM or a beacon it moves reception only. Doppler
tracking continues in either case. Enter **0** for the nominal channel.
To return to automatic tuning, clear the field or type **Auto**, then
click **Apply**. A manual offset carries over when the satellite changes.
Once you tune on the bar, the new offset belongs to that relay and operation.
See the [satellite tuning examples](legacy-frequencies.md#satellite-search-presets).

**Satellite calibration.** In **Setup**, use **Trim for** to select a
mode, edit **RX trim Hz** and **TX trim Hz**, then **Apply** before
switching rows. This edits the named mode even in Auto tracking. These
session settings are local to Legacy. They cover SSB voice, Morse, PSK31,
FT and other linear-passband data. The two AO-7 modes are independent.
The FM rows allow RX adjustment and retain their fixed voice uplinks.
For AO-73, the possible cold uplink extends up to 15 kHz above nominal.
Enter a measured TX correction only. Legacy continues to let you select
and operate AO-73 in deep eclipse and during warm-up. The thermal
exclusion used for Matrix scheduling applies only to Matrix. The wide
Legacy receiver searches the displaced range even when no beacon is heard.
An RX correction leaves TX unchanged. For the distinction between
changing channel and calibrating either dial, see the
[frequency examples](legacy-frequencies.md) and
[field comparison](../_ref/satellite/Astra-6.3/frequency-acquisition.md).

**Radiotelegraphy and monitoring.** Choose **Morse / data** for
700 Hz CW audio or select another modulation. Click a signal in the
waterfall to move the audio cursor. During eligible satellite data
reception the paired IC-7100 supplies
[wide IF over USB](legacy-frequencies.md#satellite-search-presets) under
either Fixed RX setting. On a fixed-frequency Console channel, choose
**Force WideIF** to enable it.
The selected channel feeds the ordinary 8 kHz waterfall, tuned decoder
and FT history. Overlapping channels spaced 3 kHz apart add live FT4,
FT8, Morse, PSK and other browser searches. **IF up** or **IF down**
gives the channel's displacement from the virtual dial. Add that signed
displacement to the displayed audio pitch to locate the signal. Side
channels have no cursor on the primary waterfall. FT grid reports still
reach the map. Recenter before replying, since one-click replies use
the primary channel only. **Beacon** listens to catalogued downlinks.
On TO-108 a blank **Offset** alternates the 145.910 and 145.890 MHz
carriers every 30 seconds. Enter zero to hold the primary or −20000 to
hold the second. A tone on either frequency cannot establish sustained
relay service. On JO-97, select the satellite explicitly for the historical
145.840 MHz BPSK check. Auto does not depend on that telemetry returning.
JO-97, AO-73 and the 145.890 MHz TO-108 telemetry channel use 1550 Hz
audio for inspection. The primary waterfall shows only a slice of the
TO-108 4k8 signal. This does not decode telemetry packets. See the
[operating checklist](../_ref/satellite/Astra-6.3/operating-requirements.md)
for published limits and the distinction between orbital and service data.

With blank Offset and a paired radio, **Beacon** can follow a moving CW
line and reuse eligible local measurements saved by Matrix. Cold acquisition
uses the middle of the audio filter, then tracks the measured line at
700 Hz. On RS-44, consistent displaced measurements on separate passes
can refine Auto RX for the relay. Numeric Offset or an explicit RX trim
overrides that automatic relay adjustment.

**Keeping predictions current.** With the paired IC-7100, confirm the
station and UTC clock. In **Satellite Predictions → Satellite Matrix**, set
**Signals to survey** to **All signals**. In Legacy, select **Auto** and
**Maintain predictions · RX only**, then choose **Start tracking**. One radio
rotates through all supported LEO spacecraft, including overlapping passes.
It listens for onboard beacons, telemetry, FM centers, FT4/FT8 activity and
other signals across linear passbands. It can search beyond a predicted pass
when the forecast becomes uncertain. QO-100 requires manual GEO selection.
Pin a satellite to concentrate on it, or narrow the survey to **Spacecraft
references** or **Relay traffic**. Matrix and Satellite Tunnel continue their
own maintenance during normal operation.

The [survey](matrix-satellite.md#automatic-observation-between-matrix-windows)
keeps separate histories for SONATE-2's 145.840 MHz CW beacon and 145.825 MHz
packet carrier. The packet carrier can be learned without an ISS orbit record.
When a competing orbit is available, overlapping Doppler motion can make a
burst ambiguous and exclude it. For packet reception, a plausible frequency
alone is not enough. The survey checks the burst sequence's changing RF and
audio before allowing it to contribute to a fit. A sequence far from an
existing checked packet orbit is kept as an acquisition candidate and cannot
vote against that checked orbit. Both new and renewed predictions still need
independent later-pass checks. Silence and fixed tones supply no evidence.

**Satellite Predictions → Files → Save predictions** writes matching TLE and precise GP KVN files under
`observed/` with a separate numeric scope record. The schedules refresh
automatically as compatible updates arrive. To save automatically, keep
**Automatic File Saving - Satellite Predictions and Web of Trust** enabled on
Screensaver before opening Legacy. Otherwise use **Save predictions** from the
manager. Modems do not download orbital data. Auxiliary phase estimates and
FT tracking corrections stay local to reception. The [Auto clock
preference](legacy-clock.md#automatic-satellite-clock-adjustments) on
Screensaver controls the separate system clock adjustment.

To concentrate on direct CW timing, leave **Beacon · RX only** tracking with
**Offset** on **Auto**. Choose **Auto** for available passes or pin a
specific beacon. **Setup** shows the number of usable beacon passes
collected for the active reference. The native application can fit a local
orbital phase and rate from moving direct CW beacons on RS-44, AO-7,
FO-29, LASARsat and SONATE-2. SONATE-2's 145.825 MHz packet carrier remains
a separate passive FM measurement and is not selected by **Beacon**. A valid
solution needs at least five separate passes
with a station radius, or four for an exact site. The last two passes
(one for an exact site) independently check the prediction. A fixed
frequency offset, FT contacts, FM activity and time spent running alone
do not qualify. A weak, silent or unavailable beacon may give no update.

Legacy applies a successful fit to the local forecast and subsequent
Doppler tracking. It retains new evidence in memory while the station,
receiver and local prediction source stay the same.
**Automatic File Saving - Satellite Predictions and Web of Trust** starts
checked on **Screensaver**. Choosing a modem from there with the box
checked saves eligible updates already in memory and enables future saves.
Returning to Screensaver pauses automatic saving.
The prediction files can include direct beacon measurements
and the local station and receiver information needed to apply them.
Observations of relayed traffic stay in memory. Passive updates never
schedule a message or key the radio. A later failed comparison can retire a
direct-beacon correction. Without fresh validation it expires after seven
days. A new launch starts from local files.

**FT8 search** and **FT4 search** start at 1500 Hz. Selecting a satellite row in
**Frequencies** prepares the same target. See the
[search dials and offset examples](legacy-frequencies.md#satellite-search-presets).
The radio receives separate Doppler-corrected RX and TX dial settings.
Residual oscillator drift, discrete tuning steps and other operators'
uplink corrections can still prevent decoding.

**FT monitoring.** The waterfall looks for both FT4 and FT8 in the received
passband even when another modulation is selected. The search presets
choose the RF window. One radio cannot cover other windows simultaneously.
For an acknowledged SSB satellite dial, a second search compensates for
predicted Doppler between dial updates and for discrete tuning changes.
Raw audio remains available. Matching reports are merged. A tracked
audio coordinate describes the corrected window and can differ from
the instantaneous waterfall frequency. A decoded call alone cannot
identify the relay.
**FT4/FT8 Intensive** revisits up to 60 seconds of continuous audio from
the same capture, giving new input priority. Raw and Doppler-corrected
audio have separate histories. A correction gap splits the corrected
history. A retune or capture gap starts a new recording. The checkbox
starts off and stays synchronized across Legacy Console, Legacy Satellite
and Matrix Satellite for this application session. Enabling it can find
additional bursts, take longer and increase the chance of a false decode.
For weak FT4 signals it can also combine the phases of three adjacent
symbols when ordinary decoding of a stationary candidate fails. In a
[crowded RS-44 recording](../_ref/satellite/Astra-6.3/rs44-morning-pass.md#a-bounded-intensive-ft4-retry)
this recovered three more callers. The retry is specific to FT4.

For FT4, Intensive also looks for weak bursts with energy concentrated
in the four possible tones. After a decode, it can check the same audio
frequency and slot timing again 15 and 30 seconds later while the recording
remains continuous. Each new message must pass its own parity, CRC and
format checks. These are receive-only searches. They neither reply nor
adjust transmit power. See the [Highland replay and limits](../_ref/satellite/Astra-6.3/rs44-highland-reception.md).

The **GPU** checkbox immediately to its right requests the shared Matrix
Vulkan backend for Legacy live and historical synchronization candidates,
including the drift search. The protocol-specific transform, ranking,
decoding, checks and signal subtraction run on the CPU. The readout
indicates actual routing or fallback. Switching search processors keeps
the recording. A restart or history overrun can lose older candidates.
Matrix Satellite keeps FT decoding on the CPU so its GPU remains
available for Matrix FSK. Each modem retains its own GPU preference.

**Transmit** sends the current text on the current pass, including Morse
as keyed audio. Verify the modulation, signature setting, duration, audio
level and split first. This is a live simplex operation. Reception pauses
for transmit setup and playback. Use **Cancel** to stop. A lost pass,
stale tracking or changed USB device cancels the attempt. There is no
send queue for later passes and no automatic retransmission. The Console
and Morse practice audio settings do not choose the satellite device.

**Choosing a reply slot.** On Satellite select **FT4 search** or **FT8 search**.
In the Satellite transcript, `RX 012852.5Z odd / reply even` means that the
received waveform fits the 01:28:52.5 UTC period. If that station keeps
alternating between transmit and receive, try **Even** under **FT TX slot
(UTC)**. Check the caller's latest message, mode and frequency before
answering. Operators can change periods.

The same dropdown offers **Tune / reply** entries for recent ordinary FT
decodes in the current uninterrupted capture. Each entry shows the received
UTC slot, audio frequency and full filtered message. Choosing it moves the
audio cursor to that signal and selects the opposite TX period. Check the
draft and preview, then press **Transmit**. The choice preserves your draft
and does not start transmission. Entries expire after two periods from the
received boundary. Historic, ambiguous, unsupported and wrong-mode results
are omitted. Changing station, target, tuning or capture removes the choices.
Your own sender callsign is omitted when **Amateur callsign** is configured
under Web of trust. The 16-entry list puts exchanges addressed to that
callsign first, newest slot first within each group. A recognized signal
report is also written out in the menu, for example **report plus 7 dB**.
This preserves the sign when the filtered transcript displays an underscore.
Receiving a report leaves the draft, dial and transmit period alone.
The displayed sender and signal remain unauthenticated.

| Mode | Even starts each minute | Odd starts each minute | First audio after boundary |
|---|---|---|---|
| FT4 | 00, 15, 30, 45 s | 07.5, 22.5, 37.5, 52.5 s | 452 ms |
| FT8 | 00, 30 s | 15, 45 s | 500 ms |

The RX time comes from the original capture samples. **Deep** marks
historical search and **tracked** marks a corrected dial. A late result
can still show the original slot. Reply hints appear only for recent
ordinary decodes from the active, uninterrupted capture. Hints remain
part of the transcript as it ages. `RX slot unknown` means timing is
missing, discontinuous or too far from a nominal start. Both stations'
clocks, propagation and audio timing affect this estimate.

**Next available** accepts either parity. **Even** or **Odd** keeps that
preference for subsequent clicks while using the satellite FT controls.
The preview gives the next feasible UTC boundary and the draft airtime.
When you press **Transmit**, Legacy checks that the draft fits a single
FT message before reserving time or interrupting reception. The displayed
**Reserved** time fixes that attempt. If you press too late for the
immediate period, your choice of
parity still applies. For example, answering an even FT4 call at :06
with **Odd** targets :22.5 instead of :15. **Cancel** withdraws the
reservation. The parity selection persists between FT views. Switching
to a non-FT operation resets it to **Next available**. Leaving satellite
operation cancels an outstanding transmission. You can visit
[Templates](#quick-diagnostic-templates) and return without leaving
satellite operation.

Legacy continues listening until about **2.25 s before the first audio
sample**, allowing 150 ms for the changeover and 2.1 s for playback
setup, radio checks and PTT. That puts the nominal selection deadline
1.798 s before the FT4 boundary or 1.750 s before the FT8 boundary.
The radio can key before the first tone. A clock step beyond the 50 ms
tolerance, a failed handoff or a missed reservation cancels the attempt.
Check the draft and press **Transmit** again to try another slot. A
**Local FT4 playback** or **Local FT8 playback** line records the planned
slot after local playback completes. Generated text alone can appear
before a failure. Neither verifies RF output or remote reception.
See the [field replay and timing limits](../_ref/satellite/Astra-6.3/rs44-auto-field.md#reply-timing-in-legacy-satellite).

**Satellite FT Doppler during playback.** Keep the waterfall cursor on
the wanted first tone. For a reserved FT4 or FT8 burst, Legacy normally
holds the transmit dial steady and varies the audio frequency smoothly
as the spacecraft moves. The displayed TX dial can change at handoff.
The receive dial also holds during simplex playback and resumes tracking
on release. **Setup** shows the fixed dial, audio range and first-tone
targets at the relay. If the sweep exceeds the usable audio band or
a local prediction correction expires during the burst, Setup reports
stepped radio tuning instead. Fast passes can be harder to decode then.

For JO-97, select **Trim for → JO-97 U/v** and leave **TX trim Hz** at zero until an
independent receiver measures your own return with downlink Doppler
removed. If tone zero arrives 250 Hz high, enter **+250** and click
**Apply**. This raises the uplink by 250 Hz, moving the inverted return
down while keeping the receiver in place. A low return needs a negative
adjustment. A missing spot or another caller's drift cannot establish this
correction. See the [JO-97 comparison and limitations](../_ref/satellite/Astra-6.3/jo97-uplink.md).

**RF power and audio drive.** Legacy Satellite and Matrix Satellite
use the same ordered **TX power** menu. Each tab keeps its own selection.
**Auto** uses the physical uplink frequency and transmitter elevation for
LEO linear transponders. Its UHF station PEP targets are 35 W from 60° to
90°, 25 W from 30° to 60°, 20 W from 15° to 30°, 25 W from 10° to 15°,
and 35 W from −5° to 10°. VHF uses 50, 35, 30, 35 and 50 W over those
same regions. Legacy ramps over five degrees on the lower-power side of
each boundary, increasing during entry to the higher-power region. This
reduces clipped portions of continuous, noninterleaved radiotelegraphy.
Outside the Auto elevation interval the profile does not authorize an
automatic transmit level.

The **Auto 400%**, **Auto 200%**, **Auto 150%**, **Auto 125%**,
**Auto 75%** and **Auto 50%** choices scale those PEP targets. For FM and
digipeater/tunnel services, Auto is a fixed 50 W PEP limit. GEO links use
a static selection and default to **100 mW**. QO-100 is not available for
IC-7100 transmission. Fixed watt selections are station PEP declarations.
The IC-7100 uses the lowest whole-percent RF POWER setting that reaches
the Auto target, capped at the dial's nominal rating. A fixed selection
rounds down to stay within the declared ceiling. For example, 20 W on
UHF gives 58% (20.30 W nominal) in Auto and 57% (19.95 W nominal) for
fixed power. The displayed scale cannot verify antenna output.

Operators remain responsible for selecting a suitable limit for their
station, antenna, path, service and local rules. The documentation's
−3 dBi planning assumption does not describe every antenna. Measurements
in the Cedar Park tests may be closer to −6 dBi, while at least 1.5 dB
attenuation was requested for AO-73. Vertical antennas can put substantial
energy near the horizon and have a zenith null. Auto does not inspect an
attached antenna or enforce an antenna-gain limit. For a directional or
otherwise higher-gain antenna, select an appropriate lower limit.

Legacy has no courtesy power modulation. Its radio telegraphy modes rely on
continuous level, and operators should check nearby satellite use manually.
AO-7 and FO-29 FT presets remain receive-only. Scans leave RF power alone.
Hearing a call cannot start a transmission or change the power setting.


**FM voice on the ISS and SO-50.** Auto uses the fixed 50 W PEP
station limit for these FM services and the manually keyed SO-50 timer
tone. The limit does not change with range, elevation, activity or missed
replies. Use a lower fixed selection when appropriate. Listen first and
wait for a clear channel. See the
[FM reception assumptions](../_ref/satellite/Astra-6.3/fm-receive-targets.md).

The pass display reports the planned radio setting. The IC-7100 command
uses whole-percent RF steps, so settings below the first step require
external attenuation or calibration to achieve the declared station
output. Confirm output at the station. Estimates do not measure the
antenna output or the repeater's available downlink power.

Use **TX volume** at 100% for the normal modem waveform. Direct Legacy
data playback sends the same signal to both codec channels. Reducing RF
power does not scale those samples. A manual volume change still applies.
Too little drive can give little useful output, while too much can cause
distortion. Verify the signal separately before relying on a level.

On direct Linux IC-7100 data sends, Legacy checks USB modulation,
the paired codec and its playback level before keying. With **Auto**
and USB MOD **44/255**, linear data uses a **−8 dB** reference throughout
the RF ramp. At USB MOD 1–43, or with fixed power at 1–44, the reference
is −12 dB. Auto also scales Olivia and Contestia by 1.6 to bring their
0.5 peak bound up to the 0.8 used by other Legacy waveforms. The user’s
volume still applies once. Above 100% neither increase applies.

Only equal, enabled channels at −30 dB or higher on the recognized
0–128 stereo control with 1 dB steps can rise to a reference. Legacy
preserves louder settings and leaves operator edits in place when
restoring after PTT. A mute blocks software keying. Check unknown levels
independently. See the [paired IC-7100 drive evidence](matrix-satellite.md#transmitting-under-direct-control).

Fast and Matrix Console can use the same Auto reference while playing
through a Legacy linear satellite data split. **You operate PTT** on
these borrowed routes. The software releases the mixer when playback
ends. Microphone voice and ordinary audio devices remain independent.

**Setup** shows the paired mixer and USB MOD for satellite data.
Check raw Po and ALC after sending. Zero Po merits a drive and output
check, even with a nonzero ALC reading. Missing readings are distinct
from zero. In the [Cedar Park trial](../_ref/satellite/Astra-6.3/rs44-legacy-field.md#the-terrestrial-drive-check)
the temporary level produced a nonzero Po indication at a fixed RF
setting on one station. The meter does not establish watts, linearity,
noise, access to a relay or remote reception.
Monitor the radio and be prepared to stop transmission independently.
Use only SSB or CW on FO-29.

### QO-100 receive

QO-100 transmission is not supported through the IC-7100. Data Pump's
IC-7100 support does not include an external frequency converter, and no
converter-backed transmit path is assumed. This receive-only view can
monitor the downlink through an externally provided receive conversion
path. The converter frequency and receive calibration remain operator
settings.

GEO automatic elevation power is unavailable. Where another supported
GEO transmit path is implemented, select a static station PEP, with
**100 mW** as the default. Do not treat the IC-7100 radio power display
as a calibrated antenna-output reading.


## Tune and send

**Modulation** lists **BPSK** first and **QPSK** second. Each group offers
31, 63 and 125 in order. Match the other station's modulation and rate.
The red marker starts at 1500 Hz. Click the waterfall to set the audio
frequency or click a vertical chat message to select its mode and frequency
together. New letters enter at the top of the plot at the decoded
frequency and travel down with the signal. For example, when you receive ABC, A appears first and
moves down. B appears above A, then C above B. Read the vertical text
from bottom to top, or read the horizontal transcript. Decoders sometimes
deliver several letters together, so their timing is approximate.

Each line travels in one column at its carrier. Concurrent messages can
use adjacent columns. Click the text to tune to its original frequency.
When the tuned receiver and the signal browser copy the same transmission,
you should see the signature or public-key data once, in orange, including
the repeated markers sent over the air. Before the first signature check,
the status field shows how much unverified data has arrived.

When the signature verifies and the original words match exactly, the
waterfall shows the verified words in blue with a single white border
where you received them. The line continues in the same column even
when it is longer than the screen. A small blue check marks the end of
the signature. The signature data stays orange. Chat and **Read labels**
keep the unverified reception and the verified copy separate.

When a message verifies, the waterfall jumps to its first letter. It
scrolls through the words at **1.5×** and then through the signature and
any intervening traffic at **10×** until it catches up with **Live**.
The caption shows the speed and how far behind live reception you are.
Only the display moves back. Reception continues at the current tuning.
Click a **blue checkmark** to replay that particular message again.
Clicking the words themselves still tunes the receiver.

Scroll manually to stop replay, or choose **Live** to catch up immediately.
Choose **Verified** for a stationary view of the latest visible verified
message. If it fills more than one screen, start at the bottom and scroll
up toward newer audio to read the rest. A verification during a scrollbar
drag leaves you in control. If several messages verify during replay, the
newest one plays next.

If the original words were missing, different or already gone from history
when the signature arrived, the verified copy appears at packet completion.
The caption says **packet end** during this part of replay. Replay can only
show audio still in the waterfall history.

Choose **Read labels** to see a stationary, copyable list in place of
the chat pane. It includes the complete retained labels, even for
signals away from your chosen frequency or too crowded to fit on the
plot. Each entry identifies the frequency and, for chat, the mode.
Verified entries include the local public-key filename. **Chat** returns
to the transcript, which keeps updating while you read. Open **Read
labels** again for a fresh snapshot. Hiding messages, changing the
unsigned filter or losing trust in a displayed signer closes the snapshot.

**Clear received** empties **Received and transmitted text**, closes
the label snapshot and clears the hovered key, last signature check and
shared waterfall history. It also removes spots from **World Map PNT** and
both satellite maps, including hidden reports. Your draft, tuning and keys
are preserved. Reception and any transmission in progress continue.

Drag the scrollbar down for older rows or back to the top to follow
live audio. The Console and monitor share the same position. Each wheel
step moves three rows (96 ms). Scroll down for older audio and up for newer
audio. **Older** and **Newer** move one visible page. **Live** returns
to the newest page and reveals text received during inspection.
During manual inspection the selected audio stays in place until a new
verification starts replay or the audio leaves the history. The waterfall
holds about 4 minutes 22 seconds (8192 rows including the live page).
For PSK63, PSK125 and Olivia-4/2k, the live plot can spread the same audio
over more pixels to make room for the letters. This scale stays fixed
while you scroll. **Clear received** resets it. The plot retains up
to 8192 filtered bytes per label, 640 labels and 256 KiB of text in total.

Refine an estimated frequency by typing in **Carrier (Hz)**.
Keep the signal within the 0–3900 Hz usable range and the physical device passband. FT8 and FT4 use the
lowest tone as their reference. Other modes use the carrier center.

**Est. TX** gives approximate waveform time rounded up to seconds.
The draft estimate includes framing, error correction and representative
signature characters when signing is selected. Actual PSK time varies with
the encoded characters. Web of trust shows estimates for your key and the
checked set. During playback the counter tracks audio remaining to generate
for the current part. Device buffering, signing, final drain and the wait
for an FT slot are additional.

**Transmit** or **Ctrl+Enter** requests one transmission of the draft.
[Possible distress calls](#review-a-possible-distress-call) require confirmation.
PSK, Olivia and Contestia
send three leading line breaks and a trailing line break. Enter and Shift+Enter
insert line breaks. Morse uses keyed spacing. Each FT transmission carries
one standard message. **Cancel** stops playback and keeps the draft.
Repeated Ctrl+Enter during playback has no effect. Successful playback removes
the submitted draft prefix, preserving appended text. The transcript echoes
each character as its audio is generated, including the labelled signature or key. Cancelling leaves that
prefix visible. A separate signed completion appears only after playback
drains. Sending keys leaves the draft alone. Playback success does not
confirm remote reception.

To test the Console through real audio, open **Developer mode → Sim / Live**,
select **Live loopback** and choose **Audio device** in the shared row.
Leave **Loopback output** on **Follow Audio device** for the same endpoint
or select a separate output.
Use a cable or speakers and a microphone, with radio VOX off. Return to
**Console** and press **Run loopback** or **Ctrl+Enter**. The output plays
the chosen modulation at the Console volume while the receiver stays open.
The waterfall and received copy come from the input. Look for a separate
received message to confirm the path. This setting also applies to signed
messages and key transmissions. Select **Simulation** again to restore
ordinary simplex **Transmit**. Simulation applies to the Morse tests only.

**Hide Messages** hides the labels while leaving the spectrum visible.
**Block Unsigned** hides unverified received chat, map reports and labels, including FT and
ordinary Morse. It preserves possible Morse SOS alerts, your outgoing text and the underlying receiver work.
Turning the option off restores retained text. Accepted signatures use blue
`#0072B2` on black with a white outline for received messages. Ordinary
unsigned reception uses bright orange `#FF9900` on black with no outline.
Outgoing text uses dimmer orange `#B05000`, with an outline for signed
completion. The terminal uses an additional underline cue where
glyph outlines are unavailable. Hover over authenticated chat or a waterfall
label to read and copy its public key's short filename. The last identified
key stays visible until replaced or removed.

Select **Legacy Monitor** from the Modem dropdown to open the monitor.
The current modem remains selected after a one-second confirmation. From
Screensaver, Legacy Console opens as well. **Open Legacy Monitor Window** on Console
also keeps the browser running when switching to
Fast or Matrix. The monitor observes the current input stream and uses the
Legacy device when no foreground modem owns audio. It yields to live audio
and entropy capture. It never monitors key-generation entropy. A simplex
transmission, a device change, unavailable input or a queue overrun can leave
a gap. A red bar marks the interruption. Once capture resumes, a gap
measured at less than one second leaves a thin red line. Longer gaps and
gaps of unknown duration keep the thick bar. A gap invalidates partial
decodes. Inspect the spectrum as well as
the annotations before transmitting. Unlabelled spectrum can contain traffic.

FLTK and Rev provide a detached window. Web views use a popup or a separate
view in the original page if popups are blocked. Single-surface terminal and
framebuffer adapters use a monitor view with a return action. In these
two views, Tab to the scrollbar and use Up/Down for individual rows,
Page Up/Page Down for pages, Home for live and End for the oldest view.
The browser does not get host filesystem access for Legacy keys.

## Review a possible distress call

Before sending, Legacy checks the draft for `SOS`, `MAYDAY` and the SOS
prosign written as `...---...`. It recognizes repeated calls and forms
such as `S.O.S.`, `S O S` and `<SOS>` anywhere in a message. Words
such as `ISOSCELES` pass normally. In Morse mode it also compares the
marks for whole groups such as `EEE TTT EEE` with the nine SOS marks.
This conservative check ignores differences in spacing for that comparison.
It leaves the encoder unchanged. In Morse mode, type `SOS` to send the
three letters. Dots and hyphens send punctuation and the Morse alphabet
does not accept angle brackets. A warning does not guarantee the selected
mode can encode the text.

The full-window warning names the detected signal and shows your draft.
**Edit message** or Escape returns to the original text. To send or relay
a real distress call, confirm grave and imminent danger, the immediate
need for help and the accuracy of your report, then choose **Transmit now**.
The confirmations apply once. Changing the draft or transmit settings
requires a new review. The check is independent of receive notifications,
historical search and signing. It examines operator text before adding
signature data. It does not monitor manual key presses or practice audio.

### Laws on false distress calls

In the United States, [47 U.S.C. § 325(a)](https://uscode.house.gov/us/usc/t47/s325/)
prohibits knowingly sending false distress signals. For willful and knowing
violations covered by [47 U.S.C. § 501](https://uscode.house.gov/us/usc/t47/s501/),
the maximum prison term is one year. A prior conviction for an offense
punishable under that section raises the maximum on a subsequent qualifying
conviction to two years, in the [Class E felony range](https://uscode.house.gov/us/usc/t18/s3559/).
Knowingly and willfully sending a false distress message to the U.S. Coast
Guard is separately a [Class D felony](https://uscode.house.gov/us/usc/t14/s521/).
One [MAYDAY hoax prosecution](https://www.justice.gov/usao-me/pr/vinalhaven-man-sentenced-one-year-making-hoax-distress-calls)
resulted in a prison sentence and repayment of search costs. The FCC
[may consider felony convictions in amateur licensing decisions](https://docs.fcc.gov/public/attachments/DA-05-2015A1.pdf#page=2).

Other countries also impose criminal penalties. The applicable offense
and the intent required vary, including among EU member states. These
examples give maximum penalties for individuals.

| Jurisdiction | Examples of conduct and penalties |
| --- | --- |
| Australia | Using a transmitter to create an intentionally false belief about injury, death, property damage or a risk of such harm can carry five years in prison under the [Radiocommunications Act 1992, s 198](https://www.legislation.gov.au/C2004A04465/2025-07-01/2025-07-01/text/original/epub/OEBPS/document_1/document_1.html). |
| France | Knowingly sending or circulating false or misleading radio distress calls can bring a year in prison, a €3,750 fine or both under [CPCE art. L39-7](https://www.legifrance.gouv.fr/codes/article_lc/LEGIARTI000006465929). |
| Germany | Intentional or knowing misuse of an emergency call or distress signal can bring a year in prison or a fine under [StGB § 145(1)](https://www.gesetze-im-internet.de/stgb/__145.html). |
| United Kingdom | Knowingly sending or attempting to send a false radio report of a ship or aircraft in distress can bring two years in prison, a fine or both on conviction on indictment under the [Wireless Telegraphy Act 2006, s 47](https://www.legislation.gov.uk/ukpga/2006/36/section/47). |
| Canada | [Knowingly sending false distress signals](https://laws-lois.justice.gc.ca/eng/acts/R-2/section-9.html?txthl=does+not+apply+in+respect) can bring [a year in prison, a C$5,000 fine or both](https://laws-lois.justice.gc.ca/eng/acts/R-2/section-10.html?txthl=leases+lease). The Minister can [suspend or revoke radio authorization](https://laws-lois.justice.gc.ca/eng/acts/R-2/section-5.html?txthl=considers) for violations after notice and an opportunity to respond. |

## Look for a Morse SOS

**SOS Notifications** starts on. A possible Morse call anywhere in the
monitored band puts **Legacy SOS Distress Received** in bold red beside
the modem selector. This works with Legacy, Fast and Matrix whenever
the application is receiving audio. It does not open another input or
require the detached monitor. Legacy adds a white entry to **Received
and transmitted text** with the carrier, SNR and estimated UTC time of
the first mark, for example `2026-12-19-12_34_56_007ms`. The final field
is always three digits of milliseconds. Capture buffering, receiver latency and clock error still limit comparisons between stations.

The alert replaces the transmit time or modem status beside the selector
and stays there across modem changes and new traffic.
Use **Clear received** in Legacy to restore the normal header and remove the
alerts, transcript and waterfall history. Both checkbox settings stay as
you left them. Turning **SOS Notifications** off limits new alerts and
automatic replays to the Legacy carrier. Off-frequency calls still appear
on the waterfall when messages are visible.

On an alert the waterfall returns to the first mark, runs at **1.5×**
through the signal, holds for **10 seconds** and catches up at **10×**.
Reception continues. Scroll or choose **Live** to stop replay. If the
plot is hidden, the newest pending call plays when the plot and its
messages are visible again, provided its audio is still in history.

For weak signals, select **Morse SOS historical search** on **Console**.
This optional search checks up to 4 minutes 22 seconds of uninterrupted
receiver audio and continues with incoming audio. Starting a new capture,
retuning or losing input starts a new history. Turning off the deeper
search leaves ordinary alerts active.

A **white SOS** marks a possible call. The detector looks directly for
the keyed tone and gaps of the continuous nine-mark signal or separately
keyed letters. A call can stand alone, repeat or occur between other
words, as in `CQ SOS DE K1ABC`. It also accepts `S OS`, `SO S` or `S O S`.
An embedded sequence such as `ASOSA` or a digital message containing
the text `SOS` does not qualify.
The pauses can differ. For example, a pause as long as a complete S
(three dots and two short gaps) can work with either practice control
in **Auto**. The search also checks for a steady tapping beat, where
a dash leaves less silence before the next press than a dot does.
It can tolerate one unusually long dash. It waits for quiet after the
last dot to check that the letters are separate from a longer word.

For regular timing the historical search can combine weak repetitions at a similar speed on
the same carrier even when no single copy would trigger an alert. A combined result
marks the most recent contributing call. Its time, frequency and dB reading
refer to that copy. Strong calls can still appear separately.

The receiver cannot determine intent, identity or whether help is needed.
Practice audio picked up by a microphone can match. Noise and similar
patterns can cause false alerts. Weak, irregular or widely separated
calls can be missed. Listen to the channel and check the surrounding traffic.

In the transcript and **Read labels**, look for the audio frequency and
a signed SNR such as `-12dB`. On the waterfall the white dB badge takes
the place of a blue check. Click the badge to review the signal in the
waterfall or click **SOS** to tune. Hovering shows `SOS` in the public key
field and disables key quarantine. No key or trusted identity is assigned.

The [SNR estimate](legacy-morse.md#historical-sos-search) compares key-down
tone power with the rest of the full 0–4 kHz audio band. Other stations,
receiver filtering and gain control can affect the reading. Keep receiver
settings consistent when comparing antenna orientations. The display does
not calculate a bearing.

## Calling frequencies and receive-only signals

On **[Frequencies](legacy-frequencies.md)** select PSK31, Olivia,
Contestia, WSPR, FT8, FT4, Time or LowFER. Select a row to load the dial,
radio mode and suggested audio frequency. Chat presets, including FT8
and FT4, change the modulation and carrier. WSPR, Time and LowFER
presets leave the chat transmitter configured as before. The
[WSJT-X working frequencies](https://github.com/WSJTX/wsjtx/blob/v3.0.2/models/FrequencyList.cpp)
are conventional USB dial settings. Check the actual radio and local
band plan before sending.

### Scan the IC-7100

Use **Add / remove** on a selected frequency or **Add group** to collect
presets. **FT4 satellite** and **FT8 satellite** narrow the list to
satellite windows. The other scan groups include FT4, FT8, WSPR,
Contestia, Olivia and PSK31. Selecting a row in the scan list chooses
what **Remove** will delete. Duplicate entries are ignored. **Clear list**
empties the list. The selection lasts for this application session.

**Start scan · IC-7100** explicitly borrows the paired USB radio and its
audio input, even if Console ordinarily uses manual tuning. It never
keys the radio or sets transmit power. Leave physical PTT released.
The active row, countdown and transcript appear on **Frequencies**.
Scan results include FT4 and FT8 even on a different selected profile,
plus WSPR reports. **Earlier RX** marks a result without a safe
association to the current dial. A **sync only** report indicates a
possible signal without a decoded WSPR message.
The receiver waits for tuning confirmation and audio before counting
down. A physical PTT hold pauses scanning and restarts the dwell after
release. An unavailable device cannot select the computer microphone.

| Preset | Nominal listening time, including a 2 s allowance |
|---|---:|
| FT4 | 17 s |
| FT8 | 32 s |
| WSPR | 242 s |
| PSK31, Olivia or Contestia | 47 s |

The scanner visits the list in order. It skips satellite windows when
the tracker lacks a usable pass, applies downlink Doppler while tracking,
and retries when all windows are unavailable. **Stop tracking** or
unapplied station edits on Satellite can make those rows ineligible.
WSPR uses its independent monitor decoder. The dwell covers WSPR-2.
Use a single continuous channel for WSPR-15. [QO-100](#qo-100-with-converters)
requires deliberate selection outside this direct-radio scan. Scanning covers one window
at a time, so long lists can miss passes or split messages. With one
available entry in a one-row list, capture continues across countdowns.
**Stop scan** or leave **Frequencies** to release the scan and resume
the previous settings. Check the physical rig after a disconnection.

### Manual dial and radio control

**Dial presets** lists external radio frequencies by station, mode or
band. Choose a preset on **Frequencies** or edit **RF shift (Hz)** above
the tabs. Both use the same dial in whole Hz. **Shift osc.** selects an
oscillator accuracy model. Enter `0` for audio only in the RF shift field.
A 30,000,000 Hz dial and a
1000 Hz tone place the signal at 30.001000 MHz on USB and 29.999000 MHz
on LSB. AM and FM show the dial as the RF carrier. The app displays RF
and audio tuning separately. Changing the dial or radio mode starts
fresh decoder state so a calendar frame cannot span two stations.

**Radio control → Manual** leaves tuning and audio device selection with you.
Select **IC-7100 USB** in the shared row to follow RF Shift and the selected sideband
on the radio. Set a positive dial in whole Hz. Wait for the confirmed
frequency after an edit. Direct control pairs the USB codec and selects
simplex USB-D or LSB-D for text by default, with AM and FM available for reception.
The radio keeps its own RF power setting. Check it before sending.

**Fixed RX → Force WideIF** adds four overlapping browser channels at
±3 and ±6 kHz on either side of the primary USB or LSB channel during
fixed-frequency Console reception. Both Fixed RX settings use the wide
receiver for eligible satellite data reception. Only the
primary channel feeds the waterfall and one-click replies. **IF up** and
**IF down** give signed RF displacement. Add that displacement to the
dial, then add audio pitch for USB or subtract it for LSB. Recenter on
an adjacent signal before replying. Side channels can contribute FT
timing and sample-rate evidence. Only primary detections supply motion
measurements. AM, FM and time references retain their ordinary receivers.

For WideIF, RX uses FM FIL1 with USB IF output. For the usual 1850 Hz
audio center, the physical dial is 2800 Hz above the logical USB dial
or 900 Hz below the logical LSB dial. This places the center 950 Hz
below the 12 kHz IF center to balance the measured shoulders.
The transmit VFO retains the original DATA mode and requested dial.
For fixed-frequency Console reception, **Auto** uses AF. Satellite data
reception continues to use WideIF under either Fixed RX setting.

For FT4 or FT8, **FT TX slot (UTC)** is beside **Carrier** in Console.
**Next available** uses the first feasible period of either parity.
**Even** or **Odd** waits for the next matching period. Check the UTC
preview, then press **Transmit** to reserve that period. **Cancel**
releases the reservation and keeps the draft. The recent **Tune / reply**
entries are specific to satellite tracking.

With direct radio control, Console keeps listening until about 2.25 s
before the first audio sample. Manual simplex audio allows 150 ms to
release capture and 250 ms to open output. In live loopback the capture
continues. Manual audio never keys the radio. The selected period also
applies to loopback. A missed reservation requires a new operator action.
See [live transmit timing](#live-satellite-operation).
A lost device cancels pending playback and retries reception. Switching
to Satellite under **Auto** hands tuning to the tracker. Returning to Console
reacquires the fixed dial if direct control is still selected.

Broadcast time decoding starts only on an explicit Time preset, including a
[World Map PNT time scan](legacy-clock.md#scan-and-review-several-references).
A separate live FT8 cue can estimate relative slot timing. For time
reception, use a path that passes the required audio. The LF decoders listen for a 1000 Hz beat, independently of the
chat marker. The following observations share the existing capture
stream. Click a receive-only label to inspect it without retuning chat.

* Use **World Map PNT → Time signal** or **Frequencies → Time**.
  [WWV/WWVH](legacy-wwv.md) can use 100 Hz audio in AM or either
  sideband around a 1000 Hz USB beat. For
  [WWVB, DCF77, MSF and JJY](legacy-lf-time.md), set USB 1000 Hz
  below the carrier. See the receiver guides for [ALS162](legacy-als.md),
  [BPC](legacy-bpc.md), [RBU/RTZ](legacy-rbu.md) and
  [PCSK225](legacy-pcsk.md). Use the explicit **MIKES** preset for
  its UTC interpretation of a DCF-like signal at 25 MHz.
* A validated calendar produces a UTC waterfall label, an RX timestamp and a signed
  [clock correction](legacy-clock.md) on **World Map PNT**. Inspect the
  source, sign and size. **Hold latest time** freezes the choice.
  **Sync system clock** is a separate, privileged action. Radio time
  is unauthenticated. Recordings, propagation delay, receiver filters,
  buffering or incorrect tuning can all produce a misleading correction.
  Never sync from playback. [Second and minute ticks](legacy-ticks.md)
  alone cannot set the clock.
* [CTCSS, DCS and 1750 Hz bursts](legacy-tones.md) need demodulated
  audio that retains the signaling. Some speaker and USB audio paths
  filter out subaudible signaling. DCS polarity aliases are displayed
  together. A code is evidence of channel use, not operator identity.
* [LowFER](legacy-lowfer.md) can take minutes to identify strong QRSS,
  FSK/CW or DFCW. The monitor also looks for [WSPR-2 and WSPR-15](legacy-wspr.md)
  and [Opera-32](legacy-opera.md). An unclassified carrier indicates activity without
  claiming that a message has been recovered. Always check the spectrum
  before transmitting. An empty label area cannot establish a clear channel.

## Morse practice

Enable **Developer mode** and open **Morse practice**. Practice starts
silent at 700 Hz with **Speed (WPM)** set to **Auto** and the **Classic**
keyer selected. **Keyer guide** opens a full-window reference. Press
**Esc** or click **Close** to return. Opening the guide stops keying and
example playback.

Type a phrase such as `CQ TEST` in **Example text**. **Morse code** updates
as you type. A space separates letters and `/` marks a word gap. A literal
slash in the input has its own code, `-..-.`. The field accepts up to
4096 bytes. If a character has no Morse code, the preview gives its position
and **Transmit** stays disabled until you edit it.

Choose your headphones or speakers and check **Local sidetone** to hear
the example. Keep radio VOX off. Click **Transmit** or press **Enter** in
the field to play it once at the selected pitch and speed. In **Auto** the
keyer uses your learned speed or starts at 15 WPM. Watch **Decoded from
audio** for the receiver's copy. The example remains available for another
listen. **Stop**, editing the example or starting to key ends playback.

While editing, the arrows move the cursor. **Click the practice waterfall**
to use the arrows for keying again. The click itself is silent and leaves
the pitch unchanged. With the main window focused, the default controls are
as follows.

| Key | Action |
| --- | --- |
| **Left** | Send one timed dot. |
| **Right** | Send one timed dash. |
| **Down** | Hold for a mark. Release for silence. This also exits inverted keying. |
| **Up** | Hold for silence. Release to start a continuous mark. Hold and release again to key the gaps. |

Choose **Keyer** to change how Left and Right respond. **Swap paddles**
reverses both arrows and the matching on-screen buttons. Down and Up
keep their functions in every mode. Use the two arrows together for a
squeeze. Try **Single lever** for simple repeats or **Iambic A** for
squeezing. At 15 WPM, hold the dot paddle, add the dash paddle during the
dot, then release both during the dash. That sends `A` (`.-`) in A mode
and `R` (`.-.`) in B mode.

| Keyer | How to send |
| --- | --- |
| Classic | Tap for one timed element. Holding does not repeat. |
| Single lever | Hold either paddle to repeat. If they overlap, the first held paddle has priority. |
| Iambic A | Hold either to repeat or both to alternate. Release an established squeeze to finish the current element. |
| Iambic B | Squeeze as in A. Releasing both during an alternating mark adds the opposite element. |
| Ultimatic | Hold both to repeat the last paddle pressed. Release it to return to the other paddle. |
| Bug | Hold the dot paddle for automatic dots. Time dashes yourself with the other paddle. |
| Sideswiper | Either paddle closes the same manual key. Release both for silence. |

Automatic keyers set the element lengths and one-dot gaps. Space letters
and words yourself. A fresh opposite tap can be remembered during a
mark or gap. Mode B also remembers a contact held over from the previous
mark. The [WinKeyer 3 manual, page 11](https://www.k1elsystems.com/files/WK3_Datasheet_v1.3.pdf)
describes the squeeze, bug, swap and Ultimatic conventions.
[Morse Code World](https://morsecode.world/iambic.html) explains the A/B
memory difference. The [keying research notes](../_ref/decoder-Morse_code/Opus-5.5/research_notes/11-keying-instruments-and-motor-timing.md)
discuss why operators may prefer different techniques.

**Inverted** appears in the status line until you return to straight
keying. Tap **Down** before using dots and dashes again. You can also
hold the on-screen straight key or focus it and hold **Space**.
The arrows leave ordinary controls alone in open menus and on other
tabs. Losing window focus, clearing practice or changing the practice
settings disarms the key. Returning to the window never starts a mark.
On a [press-only terminal](frontend-interfaces.md), choose **Classic** and
use Left and Right for individual taps. The terminal cannot report how
long you hold a key.

Send a few characters with both dots and dashes, such as `CQ TEST`.
The status line shows **learning** until it can estimate your speed.
The first letters can appear together once the rhythm becomes clear.

Auto listens for speeds from 2 to 60 WPM. While learning, it can wait
up to 4.35 seconds after a slow mark. Try three short taps for `S`, then
try the same taps with about three tap lengths of silence between them
for `EEE`. The key readout favours a single character in an isolated
drill with equal marks and gaps. On the waterfall, that rhythm can also
sound like three faster `T`s. Sending `SOS` gives both readouts more evidence.

Select a fixed speed from 5 to 60 WPM to practise a particular rhythm
or to interpret isolated taps at a known speed. In Auto, generated elements
start at 15 WPM and follow the measured speed once you have used the
straight key or sideswiper. Generated marks do not teach Auto your speed.
Changing keyers keeps the learned speed. **Clear practice** resets it.
In both Auto and fixed-speed practice, the key timing readout measures
silence from the end of the scheduled tone. Quick taps play in order,
with a minimum one-dot gap. Let the
last dash finish before counting the pause between characters. Once
those marks and the required gap have played, you can use the straight
key immediately, including during a received message replay. The joined nine-mark
distress signal can appear as ordinary `SOS` text. Practice timing and
generated sidetone alone never issue alerts. The live input can hear
practice audio through a microphone or loopback and flag it.

Compare **From key timing** with **Decoded from audio**. The first readout
uses your key presses and the estimated or chosen speed. The practice
waterfall and decoder hear the same [simulated audio cable](channel-models.md#measured-audio-cable-budget),
even with the speakers off. They use the ordinary Live RX signal browser.
The faint background is the modeled cable noise. The red marker follows
the chosen pitch. Key a
few letters such as `SOS` and leave a pause for acquisition. A single
mark may only appear in the timing readout. Uneven spacing can give
different results in the two readouts. Scroll down for earlier practice
audio and return to the top to follow the key. **Clear practice** resets
the speed estimate, keying and receive readouts, labels and history.
It keeps the example and leaves the Console draft alone.

**Local sidetone** also plays the manual key. **Follow Audio device**
uses the saved manual endpoint and channel selection. An automatically
paired radio does not redirect practice audio. Choose an explicit local
speaker or headphones if the manual device is a radio. Keep the output away from
the radio input and disable VOX. A computer's default playback device can
be a radio. Practice never submits the draft, keys PTT or sends a chat
message. Leaving this page stops the sidetone and releases the key.
Turning off **Developer mode** during practice also returns to **Console**.
The straight key times out after three seconds. An inverted mark can
continue while the practice window responds. If it stops responding,
the sidetone expires within three seconds of the last renewal.
Practice requests short playback
buffers. Actual key-to-speaker delay also depends on the audio driver, mixer
and output device. For ordinary Morse chat,
select Morse on **Console** and send a text draft.

### Check your sending speed

1. Choose **20 WPM** for the former US Amateur Extra pace or **40 WPM**
   for the top ARRL code endorsement pace. A faster keyer setting gives
   you some margin for pauses. Settings from 20 through 39 target 20 WPM,
   and settings from 40 through 60 target 40 WPM.
2. Click **Fill 5 min** to append practice sentences to **Example text**.
   Start from an empty field for a mix of letters, digits and punctuation.
   You can also paste your own passage. The duration uses the Morse timing
   of that text at the selected speed. Have at least five minutes ready.
3. Click **Start check**. Send the leftmost character with the practice
   keys, then follow the moving prompt. Leave three dots between letters
   and seven between words. Each completed attempt advances one character
   even if you miss it. The passage repeats if you reach the end.

**PASS on this text** requires at least five minutes of sending at or
above the target net WPM, including a continuous error-free minute at that
pace. Watch the elapsed time, net/target WPM, best clean interval and
error count. Time runs from the first mark through the latest completed
character, including pauses. Only correct characters and correctly spaced
adjacent matches earn [standard Morse timing credit](https://www.arrl.org/files/file/Technology/x9004008.pdf)
(50 dot units per word). A wrong word break counts as an error. You can
keep sending to improve your average or use **End check** to stop early.
**Clear practice** clears the score and keeps the passage.

This is a local sending exercise. It cannot establish copying ability or
award a credential. The [former FCC exam](https://www.govinfo.gov/content/pkg/CFR-1996-title47-vol5/pdf/CFR-1996-title47-vol5-part97.pdf#page=32)
used 20 WPM for Extra and [at least five minutes of unfamiliar text](https://www.govinfo.gov/content/pkg/CFR-1996-title47-vol5/pdf/CFR-1996-title47-vol5-part97.pdf#page=34).
[Today's US Extra license](https://www.ecfr.gov/current/title-47/chapter-I/subchapter-D/part-97/subpart-F/section-97.501)
has no Morse requirement. The [ARRL Code Proficiency Certificate](https://www.arrl.org/code-proficiency-certificate)
requires one minute of solid copy from a [qualifying run](https://www.arrl.org/qualifying-run-schedule)
and offers endorsements through 40 WPM.

## Test the Morse receiver

Launch Data Pump normally. In **Legacy Modem**, turn on **Developer
mode** and open **Sim / Live**. Choose a **Mode** and a pitch. Both
modes use the same practice sidetone and untuned spectrum browser.
The web worker's separate `--simulation-only` option disables Legacy Modem.

* **Simulation** is the default. It runs as fast as the computer can
  process the audio. Choose **Audio cable** for a clean baseline,
  **Speakers / mic** for the measured room, or **Speakers / mic ·
  Acoustic worst** for that room with changing echoes. **TX power**,
  **Path loss**, **Noise** and **Doppler / delay** adjust the chosen
  path. An edit switches the budget to **Custom** and keeps the
  front end. Reselect a preset to restore its values. Noise **Off**
  and spread **None** disable those effects independently. The test
  needs no audio device. An open separate Legacy monitor can keep
  listening independently.
* **Live loopback** plays through **Loopback output** and listens on
  the shared **Audio device**. Use the ends of a physical loopback cable or
  speakers near the microphone. Keep radio VOX off. The pitch and
  output are shared with **Morse practice**, and the input and squelch
  with **Console**. The test plays even if you usually practise silently.
  To watch the waterfall, select **Open Legacy Monitor Window** on
  Console beforehand and leave **Hide Messages** and **Block Unsigned** off.

The [calibrated paths](channel-models.md#measured-audio-cable-budget)
include 48 kHz signed 16-bit conversion. The power and noise values are
equivalent PCM levels. The percentages identify the mixer settings used
during calibration. Selecting a model never changes hardware volume.

**Doppler / delay** offers the full Fast Modem list on either simulated
audio path. Choose **None** for the measured path alone, or select
Acoustic worst, Sub9, HF, Aurora or EME conditions. Each label gives
the Doppler width in Hz and differential delay in ms. The log records
that choice. For example, **Acoustic worst 0.5Hz 35ms** adds a delay
longer than a 60 WPM dot (20 ms), so an echo can cover a whole gap.

1. Select a WPM button for one A–Z alphabet or **Run all Morse tests**
   for all 15 fixed speeds, 5 to 60 WPM. Live playback takes about six
   minutes for all speeds. Simulation reports modeled time and elapsed
   processing time. **Auto** has no fixed sending rate.
2. Watch **Decoded reception** for the letters the receiver actually
   found. **Test log** records each speed and compares the received
   text with A–Z. **Starting a speed or choosing Run all Morse tests
   clears the previous log and decoded text.** Save the current log
   before starting another test.
3. To collect failures, check **Test to Fail** before starting. It repeats
   the selection until **Stop**. Successful cases count toward the totals
   and only failures appear as individual records. These internal rounds
   share one log. Leaving the page, disabling developer mode or changing
   modems also stops the run.
4. Copy the log or use **Save log…** to save a snapshot to a new text
   file. Existing files are preserved. Review device names and decoded
   radio text before sharing.

The simulated receiver gets only channel output. Live loopback collects
this instance's Live RX detections before display filtering. A second
instance can listen independently. Neither decoder receives the expected
text, timing or carrier. The evaluator groups Morse detections within
30 Hz of the selected pitch by their original audio positions and waits
for two seconds of processed audio beyond the last scheduled mark.
Times are relative to the first scheduled mark at each speed. Live
times include device latency.

A **PASS** requires exactly A–Z in order on one track, ignoring spacing
and line breaks. Missing, extra or substituted characters, no decoded
Morse, multiple nearby tracks and truncated observations give **FAIL**.
An interrupted input or output gives **ERROR** and stops repetition.
Review the filtered text, measured carriers and individual letter times
to locate a mismatch. Nearby operators can also contribute text. The
256 KiB log drops the oldest complete records first and reports how many
were omitted. It contains no microphone recording.

If echoes obscure short gaps, try another pitch. On the test laptop,
1000 Hz gave the clearest [full run](validation.md#untuned-morse-practice-reception-19-december-2026).
The best pitch depends on the room and audio hardware. See the
[receiver tests](legacy-morse.md) for the difference between rendered
audio, simulated channels and physical speaker-to-microphone reception.

## Sign text and exchange public keys

1. In **Web of trust**, check the Legacy keys directory and enter an amateur
   callsign. **Generate Legacy Keyfiles** creates a private seed and matching
   public key in this directory. **Open Keys Directory** creates or scans the
   directory and requests the platform folder viewer. It infers the callsign
   when exactly one eligible private file is present. With several private
   keys, select a **Local signing key**. The cipher field is read-only.
2. Pick any PSK or Olivia profile on Console. Check **Signature**
   to sign chat. A missing or mismatched callsign blocks a requested signature.
   Clear the checkbox explicitly to send unsigned. Contestia cannot preserve
   case-sensitive signatures. FT8, FT4 and Morse retain
   their standard alphabets and framing. A Legacy signature cannot fit in one
   standard FT message.
3. **Transmit Signed Public Key** announces your own key. On the trust page
   click public-file rows to mark endorsements. **Check All** and **Uncheck
   All** affect the visible list. Aliases share one selection by fingerprint.
   Return to Console and choose **Transmit Signed Selected Public Keys** to
   sign and send the checked identities, one at a time. Endorse only public
   keys that you have independently checked.
4. **Receive Signed Public Keys** is off by default. You can still verify
   signed text with existing keys. Printable key announcements may appear
   in the transcript, but the receiver skips their public keys until you
   enable reception. Self-announcements and conflicts appear on **Web of
   trust** for review. Verify the displayed fingerprint independently before
   choosing **Accept Received Key**. This trusts the key for the current
   session. A verified endorsement by an already trusted key can admit a
   new public key automatically. Review and quarantine a conflicting public
   file before accepting a replacement. A received announcement can never
   replace a private-key identity.
5. To keep admitted public keys in the current keys directory, leave
   **Automatic File Saving - Satellite Predictions and Web of Trust**
   checked on **Screensaver**, then choose a modem. This also saves eligible
   keys already in memory. A direct launch into a modem keeps saving off
   until you make that choice on Screensaver. Pending offers still require
   review. Trust decisions stay in memory. If a file conflicts, resolve the
   conflict, return to Screensaver and choose a modem again with saving
   checked. Changing directories starts a different keyring.
6. To organize a local group, prefix the names of selected `DPLKEY1` public
   files with `party-`. **Filter** starts off with the disabled pattern `party-*`.
   Enable it to edit the case-sensitive glob. `*` matches any sequence and
   `?` matches one character. **!NOT Filter** inverts the match. The prefix
   is an organizational aid and supplies no proof of identity. Received names
   with a group prefix require explicit review even from a trusted endorser.
7. **Quarantine All** uses the current pattern and inversion even while the
   full list is displayed. **Quarantine Public Key** targets the last hovered
   signer. Review the proposed operation and confirm with the same button.
   Quarantine removes public aliases and keys whose only remaining trust
   paths use a removed signer. Existing files move under `.quarantine`.
   Memory-only keys leave no file. A second independent trusted path
   preserves a key. Private-key identities are protected. Quarantine also
   withdraws the affected messages' authenticated styling.

Locally generated filenames have the exact forms
`CALLSIGN-YYYY-MM-DD.SQIsign-I--v3.0_2026.key` and
`CALLSIGN-YYYY-MM-DD.SQIsign-I--v3.0_2026.pub`. The date is UTC. A portable
callsign slash becomes `%2F` within the short name. The private file contains
secret material **without encryption**. Restrict access to the directory and
share only public files. A manually installed original public file is a local
trust decision. Other modems' credentials are incompatible even if renamed.

An automatically saved public key uses the filename
`FINGERPRINT.SQIsign-I--v3.0_2026.pub`. Keep the 64-digit hexadecimal
fingerprint intact. The file contains only the key in lowercase hexadecimal.
The sender's name, signature and trust path stay in memory. After a restart,
a saved received key by itself is untrusted. Review a fresh announcement
or obtain a new endorsement from a trusted key.

Running native instances check the selected directory about once a second
after Legacy is selected. A new valid key appears without reopening the
folder. Editing the directory releases the previous signing identity,
checked rows and pending offers and turns off key reception. Automatic
discovery waits for a complete Legacy key. Use **Open Keys Directory** to
create or check an empty store. An empty callsign field can be filled from a single private key.
An existing operator choice is preserved. Each instance can select its own
signer. A partially copied file is ignored while the other keys remain
available for display. Wait for both halves of a new pair to finish copying
before signing. Instances sharing a directory can see each other's file
changes. Each keeps its own trust decisions.

An ordinary PSK or Olivia receiver can read the chat before the signature
arrives. The transmission starts with `-signed- SQIsign`, followed by the
text and an error-corrected record labelled `-signature-` at intervals.
Key announcements show the public filename and repeat `-pubkey-`. The
transcript keeps the plaintext, those labels and the random-looking data.
The browser also identifies off-channel attachments by mode and frequency.
If a tuned message arrives while an attachment is being displayed, the
two records grow on separate rows. A heading identifies the return to the
tuned channel. The order of the rows follows the start of each record.
The [received-text filter](security.md) still applies, so a received `+`
in the printable encoding appears as `_` under the normal policy.

Treat the orange text and its labels as unverified. The receiver appends
the independently recovered message, even if it matches the preview.
Only a verified message from a trusted key gets the blue and white style.
**Block Unsigned** hides received wire text while keeping that verified copy.

Check both stations' UTC clocks before signing. The signed time is when the
sender expects the transmission to finish, so even a long transmission can
arrive on time. A difference of more than 30 seconds in either direction
prevents verification. This applies to chat and key announcements. Legacy
keeps no replay history. The same signed message can verify again within
the time window. A key offer received on time can wait for your review.
Both stations need the version that signs completion UTC.

The readout below the transcript keeps the last signature check with
its mode and audio frequency. A verified result names the public key.
For a missing signer, check that the receiving instance has the sender's
trusted `.pub` file in **Web of trust**. **Receive Signed Public Keys**
controls key announcements. Leave it off to verify chat with existing keys.
If the readout reports incomplete or damaged data, wait for the end of
the transmission and a few seconds of quiet before requesting a repeat.
An intact preview alone cannot authenticate the message.

Signed chat is limited to 8192 bytes, ordinary drafts to 32768 bytes and the
transcript to 65536 bytes. A signature is 200 bytes before error correction
and printable encoding. A measured short signed BPSK125 message occupied
56.36 seconds including line feeds. BPSK31 can take several minutes.
The progress percentage tracks encoded wire characters. The remaining
waveform and the playback buffer can still be draining at 100%.
See [the measured FEC tradeoffs](legacy-fec.md) and
[authentication boundaries](security.md#legacy-signatures-and-key-admission).
This feature provides authentication only. Traffic remains readable.

## Radio formats

Logical audio is 8000 Hz. The audio service converts hardware rates as needed.

* **BPSK31**, **BPSK63** and **BPSK125** use 31.25, 62.5 and 125 symbols per
  second respectively, differential phase shifts, cosine transitions, PSK
  varicode and two-zero character delimiters.
* **QPSK31**, **QPSK63** and **QPSK125** use four differential phases and
  convolutional coding at 31.25, 62.5 and 125 symbols per second respectively. For the [Wikipedia sample](legacy-psk.md),
  select QPSK31 near **1007 Hz** or click the QPSK31 waterfall label.
* **Olivia-4/2k** uses four tones at 500 symbols/second, Gray mapping and two
  interleaved scrambled 64-symbol Walsh lanes. At 1500 Hz the tone centers are
  750, 1250, 1750 and 2250 Hz. In FLDigi use custom Olivia with four tones and
  2000 Hz bandwidth. The extended-byte escape is supported. ASCII 0–7 and DEL
  are reserved. Matching endpoint encodings are needed for non-ASCII text.
* **Olivia 8/250, 16/1000 and 32/1000** list tones first and bandwidth in
  hertz second. **Contestia 125/4, 250/8, 500/16, 1000/32 and 2000/64** list
  bandwidth first and tones second. Contestia uppercases letters and supports
  spaces, line breaks, digits and punctuation from ASCII `!` through `@`.
  Unsupported characters stop transmission and leave the draft intact.
  See [timings and interoperability](legacy-mfsk.md).
* **Morse** sends 20 WPM with a 60 ms dot. Reception estimates timing from
  keying and gaps and [compensates for room echoes](legacy-morse.md).
  It can hold the first few characters while comparing speeds. The letters
  then appear at their original marks in the waterfall history.
  For two instances sharing a laptop speaker and microphone, start with
  **TX volume 10%**, **Normal** squelch and matching **1500 Hz** carriers.
  Adjust for your devices. Excess speaker level can overload the microphone.
  The next message starts on a new row after at least a second and twelve
  fitted dots of quiet, longer when it detects stretched spacing.
  A normal seven-dot gap separates words on one row.
  Isolated dots and dashes, uneven hand sending, fading and
  interfering carriers can make timing or character boundaries ambiguous.
  Following the [timing study](../_ref/decoder-Morse_code/Astra-6.3/07-implementation-options.md),
  the receiver does not use [example messages](../_appraisal/decoder-Morse_code/exampleMessageList/README.md)
  or a callsign list to invent missing characters.
* **FT8** uses 15 s UTC slots and **FT4** uses 7.5 s slots. The first sync
  symbol targets slot + 0.5 s. FT4 begins a 48 ms ramp at +0.452 s. Keep the
  computer clock accurate and allow for device startup latency. Use a standard
  callsign, grid or report exchange, or up to 13 free-text characters in the
  supported alphabet. The encoder checks round-trip text after uppercasing
  and trimming. ARRL RTTY Roundup exchanges are receive-only.
  Unsupported transmissions are rejected. Some contest,
  expedition and hashed callsign formats are unavailable. On reception a
  recognized but unsupported format that passes LDPC and CRC checks gets
  a clickable, unsigned `[unsupported format]` label. Reception does not
  require starting capture at a slot boundary.

The implementation uses native codecs and a
[pinned FT8/FT4 core](../third_party/ft8_lib/README.datapump.md). It does not embed
FLDigi. Specifications and interoperability references include the
[ARRL PSK31 specification](https://www.arrl.org/psk31-spec),
[FLDigi PSK documentation](https://www.w1hkj.org/FldigiHelp/psk_page.html),
[FLDigi Olivia documentation](https://www.w1hkj.org/FldigiHelp/olivia_page.html),
[FLDigi source reference](https://github.com/w1hkj/fldigi),
[ITU-R M.1677-1](https://www.itu.int/rec/R-REC-M.1677-1-200910-I/en) and
[Franke, Somerville and Taylor, QEX 2020](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf).

## Spectrum search and its limits

One bounded native worker consumes shared capture samples. PSK, Olivia, Contestia
and Morse discovery share 4096-point spectral observations every 2048 samples,
including a square-law view for phase-reversing carriers and a shared
fourth-power search for all three QPSK rates. Recent PCM allows
a new decoder to revisit the start of a signal. Up to 48 tracks are admitted.
Each FT mode reuses its own rolling symbol-matched spectra across carrier and
timing hypotheses. Selecting an FT mode routes those results to chat without
a second full-band search. Full-band discovery is best effort. In particular,
[squaring loss at low SNR](https://tmo.jpl.nasa.gov/progress_report/42-139/139I.pdf),
overlap, close spacing and admission limits can hide an otherwise decodable
station. A tuned decoder remains available for the ordinary text modes.

The browser compares each new spectrum and a rolling average of up to
16 spectra against plausible tone spacings. A shared sum over equally
spaced bins, power near both band edges and a circular frequency estimate
propose centers. New Olivia and Contestia receivers can revisit six
seconds of PCM. The [native code-block checks](legacy-mfsk.md#separating-psk-leakage-from-contestia)
then distinguish paths with identical tone counts and bandwidth. The
browser limits simultaneous guesses so speculative receivers leave room
for other stations. A mode change, overlap or a late start can still lose
part of a message.

Morse discovery checks carrier stability across 64 short observations
within each half-second spectrum window. For short calls it also looks
for stable tone frequency within marks and a drop in audio power between
them. This helps distinguish Morse from a transmitter hopping between
tones. Another station can fill the gaps and hide a short call. The
[tuned detector](legacy-morse.md) works from mark timing and local
spectral measurements independently.

Some radios produce a second copy of a keyed tone at a multiple of its
frequency. The browser checks the relative phases and keying envelopes
before hiding a likely harmonic. Independently keyed stations an octave
apart can still appear together. See the [beacon recording and limits](legacy-morse.md#beacon-identification).

Quarter-turn phase changes in a hopping signal can resemble BPSK when
sampled only once per symbol. The browser checks the phase of half-symbol
observations before proposing a BPSK decoder. See the
[PSK observation limits](legacy-psk.md#rejecting-hopping-tones).

**FT4/FT8 Intensive** revisits the retained audio window. It fits
and subtracts up to two successfully decoded standard waveforms, recomputes
the residual spectra and increases the belief-propagation iteration budget.
It reuses the same spectral observations along rising and falling frequency
tracks, then refines timing and drift on selected candidates in the audio.
See the [search limits and RS-44 replay](../_ref/satellite/Astra-6.3/intensive-ft-search.md).
The ordinary results remain available. **FT8 deep** and **FT4 deep** identify
observations recovered by the additional pass. This adapts the retained-history idea
from [Matrix research](../_ref/algorithms-matrixModem/Sol-6.2/received-history-design.md)
to unmodified FT transmitters. It uses neither Matrix's keyed signal geometry
nor guessed callsigns. The [FT8/Q65 review](../_ref/algorithms-matrixModem/Fable-5.2/reviews/review-ft8-q65-design.md)
and [WSJT-X decoding guide](https://wsjtx.github.io/wsjtx/guide-full.html#_ap_decoding)
explain why code checks, search breadth and false decodes must be considered
together. A CRC is not station authentication. A weak signal alone cannot
identify a distant path. A [2026 HF propagation study](https://doi.org/10.1029/2025SW004917)
also identifies transmit power, antennas and receiver chains as biases in
reported signal strength. Its WSPR observations are a warning about interpreting
path evidence, not a calibration for FT8. See
[independent recordings and overlap limits](../tests/fixtures/legacy/ft-fixtures.md).

## Regression-only channel

`tests/legacy_simulation.hpp` is a sampled-audio test fixture. It is not linked
into a production GUI, CLI or audio session. Its sole variable channel setting
is fixed SNR; a seed makes noise repeatable. It uses the
[FLDigi LinSim convention](https://www.w1hkj.org/files/test_suite/guide.html):
400–3400 Hz band-limited Gaussian noise, with S/N in dB relative to the input
audio signal power. A fixed FIR supplies that noise band. This is distinct from
FLDigi's live PSK S/N meter, which estimates a mode-dependent ratio of spectral
bins, and from the retired Robust dB-Hz link model.

The fixed PSK125 regression design reference is 0 dB, chosen from the sampled
receiver's complete-text transition between −5 and +5 dB. This is a regression
anchor, not a guarantee of complete-text reception or measured hardware
sensitivity. The sweep spans −25 through +25 dB at 5 dB increments, within
25 dB of that reference, and exercises the actual sampled receiver. It records
exact-text successes on both sides of the failure region. No propagation,
power, path-loss, oscillator, weak-signal probability or LPI model is used.

## Isolation and checks

Production DSP lives in `include/datapump/legacy` and `src/legacy`. A build-time
`legacy_boundary` check rejects cross-imports with Fast and Matrix. Shared
facilities include audio, bounded native tasks, the existing Reed–Solomon
codec and a narrow level-I signing primitive. Keys, wire domains and trust
decisions remain specific to Legacy.

Run the focused tests with:

```sh
./build.sh test legacy
```

Independent wire vectors and FLDigi-generated waveform fixtures accompany the
sampled tests. Session tests replace hardware only, checking incremental text
and exclusive receive/transmit ownership. The existing development-contract
and Fast suites remain necessary to verify isolation. See
[validation](validation.md) for the actual test runs and their limits.

### Receive squelch

The dropdown below the waterfall offers Low, Normal and High.
Normal preserves the previous thresholds: PSK differential confidence 0.55 and
Olivia and Contestia block confidence 0.72. Low uses 0.35/0.60; High uses 0.80/0.85. Acquisition
and the signal-presence floor remain active at every setting. Both MFSK families also
require a 0.15 best-to-runner-up margin to reject partial Walsh blocks
whose high normalized peak can be shared by several characters. Changing squelch
restarts idle reception; the draft and transcript remain in memory.
