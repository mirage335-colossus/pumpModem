# Matrix Satellite operating guide

The Satellite tab predicts passes and configures Matrix for a selected linear
transponder or an explicitly enabled experimental FM-repeater path. It also
supports passive receive searches with one radio. The
catalog and initial orbital elements are built in. Data Pump does not contact
an orbital-data service or launch Gpredict. Use locally supplied files or paste
elements in **Satellite Predictions → Files**. The [research notes](../_ref/satellite/Astra-6.3/README.md)
cover the signal model, sources, catalog and limitations.

For LEO, Matrix plans a **broadcast** from **Uplink (Self)**. Set
[Downlink (Other)](#set-a-reception-area) to skip passes where a
particular listener or area would miss the broadcast. The receiver location
cannot move a transmission within a pass. Set realistic gain and building
loss for the intended receivers. They can be entirely passive.
[One-way operation](security.md#one-way-transfers) rules out automatic
delivery reports and retries. For an attended field test, see
[power decisions during a pass](#power-decisions-during-a-pass).

### Satellite logical channel

Matrix addressing identifies the spacecraft and operating context. Matrix
Satellite uses the canonical `<satellite>/scheduled` address, such as
`RS-44/scheduled`. Matrix Console following Legacy Satellite uses
`<satellite>/console`. Both stations must select the same satellite context
and FEC channel. The tuner position, uplink and downlink offsets, Doppler,
thermal displacement and receiver's acquisition search stay physical radio
settings. Fine tuning is therefore independent of the keyed channel address.

AO-7 A and B map to the same canonical spacecraft name, `AO-7`, so
transponder diversity retains the spacecraft identity. SO-131 and UNNE-1B
resolve to `SO-131`. This satellite address replaces the earlier
frequency-derived satellite address and is an intentional Matrix satellite
compatibility change. It adds no on-air header or negotiation. Both stations
still need matching key, waveform geometry, FEC channel and timing.

### Matrix FM repeater experiment

In the LEO list, scroll to **FM repeaters** and enable each wanted row
individually. **ISS FM**, **SO-50 FM** and **SO-131 / UNNE-1B FM** start
off every day, including Wednesday. Only enabled FM rows appear in the
target selector or enter Auto scheduling. Each offers one shared channel
with no user-set frequency offset or hopping. The on-air data remains
keyed Matrix FSK. The automatic plan targets about 25 seconds
of DATA, subject to complete word groups, the link reserve and the pass.
Both ends must enable the same repeater. Five scored quiet slots or a
[qualified pass end](#completion-at-pass-end) can close a satellite message.

| Repeater | Uplink MHz | Downlink MHz | Setup and checks |
|---|---:|---:|---|
| ISS | 145.990 | 437.800 | FM-D with 67.0 Hz access, upper sideband receive. Verify ARISS mode and operations. |
| SO-50 | 145.850 | 436.795 | Scheduled IC-7100 Auto or CI-V sends a two-second 74.4 Hz activation before each train, then switches to FM-D with 67.0 Hz throughout DATA. Receive the upper sideband. |
| SO-131 / UNNE-1B | 145.925 | 436.888 | Experimental USB-D uplink, upper sideband receive, no subtone. Requires active, non-regenerative Mode 1 and a compatible transfer function. |

These are spacecraft carrier frequencies. Doppler shifts the actual dials.
For ISS and SO-50 the IC-7100 normally acquires the upper sideband via
[wide IF](#automatic-matrix-reception). The transmit split uses USB-D receive and FM-D transmit.
Choose **PTT → Auto** or **CI-V** for controlled Matrix messages. The radio
generates the access tone. Tune a manual USB receiver **750 Hz below
the Doppler-corrected FM downlink carrier**. Use a 2.2 kHz passband
containing the tones and their tuning allowance. Auto includes the offset.
The IC-7100 profile selects 2.2 kHz USB-D receive and FM-D FIL2 transmit
([Icom FM filter settings](https://www.icomamerica.com/api/download.php?fl=JTJGdXBsb2FkcyUyRnN1cHBvcnQlMkZtYW51YWwlMkZJQy03MTAwX0VOR19GTV81LnBkZg%3D%3D&post_id=2288#page=86)).
The uplink dial still tracks the FM carrier.

| Matrix FM-D grid | Wanted RF above the relay carrier | USB receiver audio |
|---|---:|---:|
| 500 Hz, 16 positions, 31.25 Hz apart | 400–868.75 Hz | 1150–1618.75 Hz |
| 1 kHz, 16 positions, 62.5 Hz apart | 400–1337.5 Hz | 1150–2087.5 Hz |

For a strong 50-bit page Auto can use the 500 Hz grid at 31.25 baud. Its
lower frequencies concentrate more power in the wanted sideband. Longer
interleaves may need the 1 kHz grid to accommodate frequency drift. The
blind receiver checks both schedules on one dial. The **900 Hz RF reference**
becomes 1650 Hz audio. The 500 Hz grid uses only the lower half of the
1 kHz allocation. The receiver can hear the
residual FM carrier at 750 Hz. The decoder uses only the wanted positive
sideband. The wider IF helps find that sideband when the relay drifts.
The total transmitted FM signal
occupies more spectrum than the wanted tones.

On the [29 December SO-50 pass](../_ref/satellites/SO-50/20261229-1629/README.md),
both short messages decoded in an Arkansas recording after offline
recentering roughly 3.1–3.3 kHz below the site prediction. A 2.5 kHz
lower recording margin clipped the wanted sideband. For independent
wide recordings, include at least 4 kHz below nominal as well as the
alternate channel above it. The apparent offsets from that pass include
SDR error and are unsuitable as a fixed correction. For controlled Matrix
**Track**, leave RX trim on **Auto**. The [SO-50 WideIF search](#automatic-matrix-reception)
covers −7.5 to +5.5 kHz in one capture, including the alternate channel.

On the [second Cedar Park pass](../_ref/satellites/SO-50/20261229-1807/README.md),
the Arkansas recorder tuned 5 kHz below prediction and retained all 16
tone positions. The original receiver recovered `ab3pi` at one of
three capture starts. The [revised two-calendar receiver](validation.md#so-50-scheduled-access-and-recorded-reception)
recovered the same transmission at all three starts from a 12 kHz IF
projection of the recording. The [four-schedule receiver](validation.md#so-50-automatic-sensitivity)
also passed all three starts and the full recording. Keep RX trim on
**Auto** for an unknown return. These replays cannot establish a preferred lead time, a fixed
downlink correction or the probability of reception on another pass.

Use matching versions at both ends. This experimental FM-D change affects
tone placement and the keyed schedule. Retuning a receiver with the older
full grid cannot make it decode the new grid. The ciphertext has no added
header, pilot, length, or completion symbol. The ordinary Console and linear
satellites retain their existing grids. Scheduled SO-131 uses its own
[direct USB-D grid](#so-131-scheduled-fsk). Both USB dials still put
the Matrix center on the nominal RF pair.

The nominal playback level of 84% reserves room for the access tone in the
[deviation model](channel-models.md#matrix-satellite-fm-and-limiting-relays).
Radio USB gain, filtering, microphone processing and the repeater all affect
actual deviation. A power meter alone cannot verify it.

**Check channel availability and operator permission before transmitting.**
The [AMSAT FM list](https://www.amsat.org/live-fm-satellites/) and
[ARISS station information](https://www.ariss.org/contact-the-iss.html)
describe voice service. Neither the presence of an orbit record nor an open
squelch establishes permission for Matrix data.

**Scheduled SO-50 access.** Enable SO-50, choose **Track Matrix** with
IC-7100 control and **PTT → Auto** or **CI-V**, then schedule the message.
On both ends leave **Pass use**, **Shared C/N₀**, **Relay gaps** and
**RX trim** on **Auto** for the [four public waveforms](#so-50-sensitivity-and-airtime).
Keep the same key, satellite address and FEC channel. The sender can
leave **Margin** at its 3 dB default. Check the displayed duration before scheduling.
The displayed opening begins the launch window. The scheduler reserves at
least 25 s for setup and selection of a public UTC opening. It rejects a
train whose reservation would exceed the ten-minute timer. Each new
scheduled train gets its own activation, even if the relay was recently
heard. No timer carrier interrupts a multiword train.

Once playback is ready, the controller verifies the Doppler-corrected
FM-D split and radio-generated 74.4 Hz tone, keys for two seconds, checks
TX and confirms the return to RX. It restores the Matrix split with
67.0 Hz access before keying DATA on the next available public opening.
For the 12.288 s grid, the controller starts activation promptly and
waits in RX for the split restoration and DATA keying deadlines.
The [two tones serve different purposes](https://www.amsat.org/two-way-satellites/so-50-satellite-information/).
Cancellation, failed checks or too little time left prevent a new DATA
keying attempt. The software cannot read the spacecraft timer. Radio
readback does not measure tone deviation or confirm relay access.

**Manual activation** remains a separate operation. Pin SO-50 and select
**SO-50 · arm tone 74.4 Hz** during a visible pass to prepare manual
microphone PTT. This blocks Matrix scheduling. After two seconds of
manual PTT, release it and choose **Track Matrix** to restore 67 Hz
FM-D access and USB-D reception. A manually controlled station handles
its own timer and access tones.

The [AMSAT-EA operating overview](https://www.amsat-ea.org/app/download/14192756/AMSAT%2BEA%2B-%2BTransmissions%2Boverview%2Bfor%2BUNNE-1B.pdf)
distinguishes non-regenerative FM/FSK/AFSK Mode 1 from regenerative FSK
Mode 2. The [designation announcement](https://site.amsat-f.org/2026/11/15/unne-1b-et-hades-l-recoivent-les-designations-so-131-et-so-132-premiers-contacts-confirmes-via-le-relais-de-unne-1b/)
identifies UNNE-1B as SO-131. The AMSAT FM list describes Wednesday FSK
operation. Confirm the current mode and schedule.
Mode 1 can distort sustained tones. A successful link still depends on
the actual repeater response.

**TX power → Auto** requests **50 W** throughout the pass on all three
repeaters, including SO-131 in USB-D. The same rule covers
[Satellite Tunnel](satellite-tunnel.md). The [power menu](#choosing-tx-power)
also offers scaled Auto and fixed choices. IC-7100 control caps these
VHF uplinks at 50 W. The Matrix FM waveform keeps its normal envelope.
[AO-7 avoidance](#average-power-courtesy) still checks the occupied uplink.
The forecast distinguishes uplink capture from the reference downlink
EIRP of 5 W for ISS or 0.25 W for SO-50 and SO-131. SO-50's published
250 mW is transmitter output. The reference assumes 0 dBi spacecraft gain.
Extra uplink power
cannot remedy downlink loss after capture in this model. The estimates do
not establish delivered power, immunity to overload or successful access.
Check the return signal and follow the operator's power guidance.

**SO-50 with vertical antennas.** In Simulation, choose **Spacecraft →
Variable** for rotating whips, changing polarization and
single-channel interruptions. **Stressed** uses half the transmitter power
and slower rotation. Both simulation scenarios project the antenna
fields and polarization directly. An [installed vertical](#antenna-gain-and-station-loss)
uses the selected broadside gain and one installation allowance.
Directional antennas track the spacecraft in the model.
The simulated gap readout covers lost capture and interrupted service.
Deep downlink fades can also cost a page. **Reference** retains the
selected ground antennas without the rotating whips. A vertical can
have a deep null straight overhead even at excellent slant range. The map
ring and live schedule use the reference budget and configured reserve.
They cannot predict individual nulls or a busy channel.
In the [50-bit page trials](validation.md#so-50-omnidirectional-page-coverage),
6° was marginal. Allow at least 10° throughout the page when evaluating
clear outdoor paths. The most consistent results were at 20°–60°.
In Stressed, no elevation met the signal availability target. These
[simulation assumptions](channel-models.md#matrix-satellite-fm-and-limiting-relays)
describe two outdoor verticals and an already active repeater. The live
schedule can require a substantially higher elevation to retain the
requested margin.

**SO-131 with vertical antennas.** An earlier
[phase-preserving simulation](validation.md#so-131-omnidirectional-page-coverage)
suggested keeping both ends of a 50-bit page above roughly **20°**,
preferably around **30°–50°** on a clear pass. It used a 50 W uplink
and two outdoor 0 dBi verticals. A vertical can have
a deep null directly overhead. A clear horizon, access and adequate
time on the relay all matter. Indoor loss, slower rotation or another
user occupying the channel can defeat a good-looking pass. There is
no universal elevation cutoff or measured SO-131 EIRP in Data Pump.

Choose **Variable** or **Stressed** to see modeled transmitter power,
peak EIRP, rotation and lost relay time. **Reference** keeps the flat
antenna comparison. In an earlier test with an AC-coupled voice path
the original pages failed even at 40°. The live planner retains its
reserve, visibility and access checks.

In the [28 December SO-131 field recordings](../_ref/satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/SO-131-chirps.md),
some received frequencies swept across several tone positions within
one interval. Offline analysis matched the jumps between tones to the
sent word on one attempt. The standard receiver missed all three attempts.
A fixed trim cannot correct this effect. Treat the simulated coverage
as conditional on how the repeater handles sustained tones.

### SO-50 sensitivity and airtime

**Use the same version at both ends.** With **Pass use**, **Shared C/N₀**
and **Relay gaps** on **Auto**, allow at least **24.576 s of DATA per
message**. The automatic two-second activation brings minimum keyed
time to **26.576 s**. The 25 s launch allowance includes the activation,
return to RX and wait for the next opening. The total reservation
for that train is 49.576 s plus the pass guards. Check the displayed
duration before arming, particularly for longer messages on this
shared FM channel.

The receiver searches four public schedules on one WideIF capture.
It needs no draft length, peer wattage, pass choice or predicted start.
The new two-opening word replaces the 20.480 s word in live Auto.
[Saved recordings](../_ref/satellites/20270102-so50-airtime/README.md)
retain their original public settings.

| DATA per ten-bit word | Tone interval | Grid | Typical use |
|---:|---:|---:|---|
| 24.576 s | 64 ms | 500 Hz | One word, 12 copies across two openings |
| 12.288 s | 64 ms | 500 Hz | Two words in 24.576 s, six copies each |
| 5.120 s | 32 ms | 500 Hz | Five interleaved words in 25.600 s on a strong path |
| 147.456 s | 64 ms | 1 kHz | 72 copies when shorter choices miss the reserve |

The 64 ms schedules start on multiples of 12.288 s from the Unix epoch.
This period exceeds the entire ±6 s arrival search. Each uses a single
lane with successive words one, two or twelve openings apart. The
minimum applies to the complete train. Additional words do not increase
the energy available to decode a preceding word. The transmitter sends
only actual payload words.

At the default **3 dB Margin**, a 24.576 s word requires about
**29.66 dB-Hz** total downlink C/N₀, assuming uplink capture and the
default one-second gap. A 12.288 s word needs **32.67 dB-Hz** and a
147.456 s word needs **29.35 dB-Hz**. The long option buys only about
0.31 dB over the two-opening word in this model. At each
[broadcast area](#set-a-reception-area) the scheduler tries eligible
trains nearest 25 seconds first. Check the displayed plan because a
stricter reserve or wider area may require substantially more airtime.
An optional receiver can veto the frozen plan. Explicit **Shared C/N₀**,
a specified word minimum, **Shortest** and **Relay gaps → Off** retain
their separate behavior. A larger gap setting can also lengthen a
transmission. At **20 s** the only public Auto choice is **147.456 s
per word**, since each word must span at least twice the gap.

In the [Cedar Park forecast](../_ref/satellites/20270102-so50-airtime/README.md),
one-word Auto met the **4 dB sizing goal** over the half-footprint
reference on **21 of 31** local passes. All 21 used 24.576 s. The same
week with 100% selected admitted 31. The difference came from overlap
screening. Sherwood, Arkansas, retained 19 and 28 offers respectively.
The 4 dB goal guided waveform selection. Set **Margin** to 4 dB if
each booking must meet that value. These are modeled results.
The [December field transmission](../_ref/satellites/SO-50/20270102-replay/README.md)
used the earlier 20.480 s waveform.

**Keep listening after DATA.** Five quiet observations take another
122.880 s for a 24.576 s word. PTT stays off. A
[qualified pass end](#completion-at-pass-end) can finish reception
sooner. The scheduler protects the whole local SO-50 pass from survey
retunes. See the [reference week and replay checks](validation.md#so-50-automatic-sensitivity)
for the historical comparisons and receiver tests.

### SO-131 scheduled FSK

Select **SO-131 / UNNE-1B** at both stations and use matching versions
and the same scheduled settings. Only scheduled operation on this spacecraft
automatically selects the new 16-position grid. It sends direct USB-D
without a subtone. Its keyed placements differ from earlier SO-131
transmissions and from FM-D. Tuning to the same frequency in the Console
does not select this grid.

| Tone spacing | Target centers relative to nominal | Use |
| --- | --- | --- |
| 62.5 Hz | −500 to +437.5 Hz | Default brief and long schedules in the reference setup |
| 31.25 Hz | −250 to +218.75 Hz | When the narrower grid fits the requested schedule and receiver budget |

The brief schedule can interleave five words. The additional long schedule
can use two when five would exceed the receiver budget. The receiver checks
the physical carrier range and five overlapping local windows. It reserves
room for both residual motion and the transmitter's ±62.5 Hz centering
adjustment. If no protected plan fits, check the budget and schedule.
The planner will leave the link unavailable.

**For a weak predicted pass**, set **Pass use → 24 s · SO-131
sensitivity** at **both stations** before scheduling. Keep the satellite,
shared C/N₀, margin and relay-gap settings matched. In the reference setup,
this gives 24.576 s per ten-bit word, two interleaved lanes and an opening
every 12.288 s. It needs about 3.77 dB less *modeled* C/N₀ than the 20.48 s
calendar. If Auto cannot reserve a pass, the panel checks this alternative
and suggests it only when the forecast fits. It leaves both station
settings and the queue unchanged. The tradeoff is a longer wait and less DATA per
pass. Keep receiving for the indicated quiet tail, 122.88 s after a single
word. This choice uses a different UTC placement sequence. An Auto peer
with the two default calendars will miss it.

**Auto** retains the 6.144 s and 20.48 s calendars in the reference setup.
It only adds a search when both peers can fit the public set in the
receiver work budget. A fixed SO-131 schedule uses the actual fractional
C/N₀ when checking reserve. If the usual pass samples miss, the planner
also checks legal UTC starts that could still meet the request. It retains
the full uplink, downlink, occupied band, launch allowance and duration
checks. During reception the station protects the whole visible pass
against survey retunes.

**SO-131 reception.** Wide IF acquisition uses the actual 16-tone span
and keeps 4.096 s of samples while it checks the initial estimate. The
RF search still covers ±3 kHz. With the narrower grid a partial set of
tones can suggest several centers. The receiver waits for eight time
views and allows for the half-spacing between the alphabet midpoint and
the nominal reference.

Ordinary Matrix scoring runs first. The jump retry compares changes across
successive tones with the keyed sequence. It works with full-resolution
fixed coded FSK, up to seven interleaved words and 64 positions. The long
narrow schedule has another option when fades or weak peaks defeat those
checks. It integrates energy within a hold along flat, rising and falling
frequency paths and checks seven residual centers. The amount and direction
of sweep can change from tone to tone. On the two-look brief and four-look
sensitivity schedules the ordinary and jump receivers cover the short holds.

Both retries share the original FFTs. They omit missing observations,
use their own charged thresholds and cannot train fine frequency tracking.
A quiet decision alone cannot prove that the relay was silent.

**SO-131 transmit compensation.** The transmitter previews the actual
interleaved tone order and keyed phase turns. It prefers a common offset
near zero and falls back to sections of at most 10.24 s when necessary.
The model uses gain 1.25 and a 0.555 s relaxation time from the 29 December
return. The correction now decays with a 1.11 s time constant, reducing
the error when the relay produces much less chirp. The [paired trials](../_ref/satellites/SO-131/20261229-1652/tx-robustness.md)
show the cost near the fitted relay's weak-signal limit.

**Allow for the full −1000 to +937.5 Hz transmit command range**, plus
filter skirts and ground Doppler. Playback checks that range before keying.
The exciter smooths offset changes, updates its state from the bounded
command across words, and applies ground Doppler separately. A sustained
run at one edge can still reach the limit.

The [original 16-position test](../_ref/satellites/SO-131/20261229-1652/field/README.md)
returned evidence mainly in the second half of 20.48 s of DATA. The
receiver at the time missed the word. The [updated native replay](../_ref/satellites/SO-131/README.md#replaying-the-receiver)
recovers `ab3pi` and five quiet intervals with automatic tuning. It uses
the original recording, which predates the new transmit correction. This
one return cannot establish on-air sensitivity or longer-pass behavior.

**Earlier 32-position grid.** In the [29 December compensated field test](../_ref/satellite/Astra-6.3/measurements/so131-matrix-20261229/README.md),
the Arkansas recording yielded `ab3pi` and five scored quiet slots in
native wide-acquisition replay. Disabling jump recovery lost the word.
Median movement over the central 96 ms of a tone was about 12 Hz across
108 retained tones, compared with 82 Hz across 28 on the preceding pass.
The passes used different receivers and keyed sequences. Substantial
sweeps remained when the correction reached the edge of the tone grid.
Keep jump recovery enabled. The measured frequency offset applies to
that recording and should not become a general dial correction.

The [offline sensitivity study](../_ref/satellite/Astra-6.3/measurements/so131-matrix-20261229/sensitivity/README.md)
estimated about 2 dB of loss for that centered recording. The last
quarter hit the transmit limit on 18 of 28 usable tones. In three-minute
simulations, varied words lost about 1 dB, while words chosen to sustain
a low-frequency bias lost 4–5 dB. Shifting all desired tones together
before bounded inversion helped the recorded sequence. The best shift
depended on tone order. A fixed +125 Hz shift hurt the longer varied
messages, so the study supplies no universal setting.

## Work on the Satellite tab

Select **Satellite Matrix** immediately below **Matrix Modem** in the modem
menu to open this tab directly. The selected modem remains Matrix. On first
use the station is **Cedar Park TX** unless the latest valid local prediction
snapshot already names a station. Confirm your own location before using
the dials. Save predictions to remember a different station.

The top row shows **Satellite Tuning → FORCE: Matrix Modem**. The
[shared transceiver row](gui-contract.md#shared-transceiver-controls)
below it shows the radio settings and the tuning bar.
**Radio control** selects **IC-7100 USB** or **Manual**. The first
tracks the radio and uses its own USB sound card during live operation.
The second leaves the dials, audio route, power and keying with you.
**PTT → Manual** is a separate choice that keeps direct tuning but puts
keying in your hands. Simulation uses the selected model without
controlling a radio. Satellite tuning disables Matrix FHSS, including
when a Console borrows the Legacy tracker. Set **Gain (dBi)** on this
same row for the local antenna. Legacy, Matrix and Tunnel share the
selection. See [antenna gain and station loss](#antenna-gain-and-station-loss).

The lower right corner opens on **Pass and radio**. Under the pass details
you can set **Peer indoor loss** for LEO or the reference and optional gain
overrides for QO-100. Shared C/N₀, average courtesy power, relay gaps, and
pass-use details appear in Developer mode. Choose **Satellite Predictions** in the
Modem menu for shared orbit files and maintenance settings. **Developer mode** adds **Relay model** for simulation experiments
and **Calibration** for manual LEO frequency corrections. Turning it off
while either is open returns to **Pass and radio**. Applied settings stay
in effect. The send draft, received signals, selected text or file details,
controls and waterfall remain on the same page. Switching panels preserves
unsent text and unimported elements. **Full Map and Coordinates** uses the application
window. Return with **Back to Satellite** or Escape.

The text and file controls use the same drafts, received messages and
security settings as Console. Type a message or choose **Use text**. For
attachments, choose private mode and a suitable key, then **Attach file…**.
Select a received attachment and choose **Save file…** to save it locally.
Choose local files for keys, attachments and elements. The Satellite page
rejects URL and network-share path syntax. It cannot tell whether an
ordinary host path is backed by a remote mount.
Use **Text** and **Info** to switch views when available. If Console has
a raw bit draft selected, switch to text or an attachment to send here.
The raw bit editor stays on Console.

For a live LEO message, click [**Transmit**](#schedule-a-live-message-for-a-future-pass)
from **Listen only** or **Track Matrix**. With **Auto** PTT the IC-7100 can
key as soon as a suitable pass is available. Keep the station supervised.
Use **Run simulation** to try the same workflow with generated audio.

**Transmit noise** shares Console's continuous random Matrix DATA generator.
It requires Live audio and a ready transmit path. **Stop noise** or **Cancel**
ends it. This is a sustained transmit action for testing, independent of any
text draft. Use a nonradiating setup to check levels and routing. Tracking,
searching, and opening either subtab never start this action.

**Track Matrix** starts when you enter Satellite or switch between live
audio and simulation. During a Matrix receive window it follows the eligible
satellite's Matrix FSK channel. With a paired IC-7100 it also
[surveys LEO signals between windows](#automatic-observation-between-matrix-windows)
to improve predictions. Selecting it does not arm a transmission.
If Console is transmitting, tracking waits until playback ends. Releasing
Matrix tuning or selecting **Map only** cancels the deferred start.
Leave **Target** on **Auto** or pin a satellite in that dropdown. Map
and list clicks change eligibility. To dedicate the receiver to observation,
choose **Maintain orbits** with **Live audio** and **IC-7100 USB**.

Between LEO passes, **Track Matrix** with **Auto** reports the next
predicted local 5° crossing among enabled linear modes in the selected
radio bands. This is a visibility forecast. It does not establish relay
availability, a fit to the destination or a TX reservation. A future
message can already be scheduled while the satellite is below the horizon.

If scheduling fails, check **Target**, enabled relays, the radio bands and
CI-V dial coverage first. The panel distinguishes missing or stale
predictions from a missing local pass. A local pass can exist while the
fixed broadcast misses **Other**. Check that the receiving area can hear
the whole reservation, including launch time.

For a physical scheduled transmission the app may release half-duplex
reception and prepare playback up to ten seconds before the opening.
Preparation stays unkeyed. At the opening the GUI checks the station,
frozen plan and current predictions again. The audio worker still checks
UTC, readiness and fit on the permitted DATA grid. Cancelling during
preparation withdraws permission. Virtual operation keeps its own clock
and handoff at the opening. Compare **Window opens** with **Audio DATA
committed** and the delay in seconds. The opening is the earliest
permission to key. Audio handoff can require the next DATA grid even
with everything ready. The commitment is the audio provider's scheduled
start. Use the displayed **DATA address** for the first word when matching
the transmission to a recording. A one-grid delay can change every tone
placement. RF onset requires a separate measurement.

### Record a public Matrix pass

On Satellite with **Live audio** and the public key, check **Record pass**
before receiving or during a reception. Starting mid-pass captures only
subsequent audio. Watch for the active recording and path. Uncheck to
finish without stopping reception. A new session needs fresh consent.
Recordings from separate instances use distinct directories. Leave the
second instance on **Map only** when using it for the planetarium.

The app creates a folder under `matrix-passes/` beside the satellite
prediction directory. Allow up to 30 minutes of mono 48 kHz audio
(346 MB) plus the index and logs. The limit starts with the first
recorded samples. Leave room for the setting arc if you start early.
Keep these files together.

* `capture.f32le` contains raw little-endian float samples before frequency
  conversion. **Raw audio can contain private conversations.** Protect it
  accordingly and remove the recording when its purpose is complete.
* `capture.tsv` relates file offsets to the received frames, UTC source
  and uncertainty, signed tuning, generation, IF settings and boundaries.
  Honor the gaps. Adjacent saved samples need not be adjacent in time.
* `session.txt` identifies the receiver settings. `events.tsv` preserves
  numeric receiver evidence. Neither file stores the key or decoded text.

The disk writer has its own bounded queue. Check the final status and
`capture_summary` in `events.tsv` for missing blocks, samples or events,
the recording limit and any write failure. Compare these with receiver
input gaps and `session_end_reason`. An attached recording can report
`completed`, `cancelled`, `capture_overflow`, `receive_error` or cancellation
alongside either error. A recording closed before the receiver finished
can say `not_reported`. Check `session_end_stage` in the same footer.
It identifies setup, input, conversion or scoring for the error surfaced
by the receiver. It can also report an intentional stop (`stopped`),
normal return (`finished`) or an unavailable stage (`unknown`). A provider
error during cancellation still counts as an error. The stage cannot
establish which of several concurrent events happened first. No exception
text is stored. A clean file can contain a failed reception. Receiver
shutdown and message completion are separate events.

### Replay a saved Matrix pass

1. In the native GUI, select **Satellite Matrix** and the public key.
   Finish or cancel any scheduled operation. Save any live evidence you
   need first. Opening a recording releases live tracking and starts a new
   receive history.
2. Choose **Replay pass** and open the local `capture.tsv` in a finished
   recording directory. Keep `session.txt` and `capture.f32le` beside it.
   The [archived Loveland capture](../_ref/satellites/RS-44/20270101-0125/pass/calibrated/data/datapump/matrix-passes/pass-1798767015372717-0/capture.tsv)
   uses four ordered `capture.f32le.part00` through `.part03` files.
   Leave those parts together without a second, joined copy.
3. Inspect **Received signals** and the receiver status. **Cancel** stops
   the replay. After the file ends the station stays offline on this page.
   Choose **Live receive** to return to the station.

Replay accepts supported public, fixed-channel UTC MFSK recordings of
scheduled LEO relays with 48 kHz mono float audio. Use regular local files with
their original names and no symbolic links. A listening WAV or a raw
web-radio stream alone lacks the capture index and waveform settings.
The native receiver uses the saved sample times, tuning, calibration,
gaps and public calendars. It rebuilds its search and scores the audio
again without reading `events.tsv`, a known message or an expected DATA
address. Results can differ across receiver versions. A gap, the
30-minute limit and the end of the file supply no quiet slots. Keep
listening while the row says **Incoming**. A recorded, qualified pass
end can complete the message. If playback runs out of audio while a
public word still awaits confirmation, the row changes to **Interrupted**.
You can inspect possible text and bits, but copying and opening
attachments remain disabled. A previously completed message in the same
recording does not hide that warning.

### Log a scheduled transmission

On Satellite, select **Live audio** and the public key. Check **Log TX**
before clicking **Transmit**. This separate opt-in covers the first leg of
the next accepted public schedule, including a cancelled launch. It does
not arm the transmitter or change power, courtesy or preflight. Check it
again for another schedule. **Record pass** controls only the receiver.
A simplex station needs an independent receiver to record its downlink
during transmission. Arrange web-radio recordings separately.

After release or cancellation, check **Pass and radio** for the result
and the `matrix-passes/tx-pass-…` directory. The log excludes audio,
message contents, keys and device identifiers.

* `tx.tsv` identifies the satellite, queue time, planned window, preparation,
  authorization, observed keying, committed DATA start and address when
  available. Compare the frame count and waveform completion with
  cancellation, playback error, station fault and stop reason. If a launch
  expires, check `waiting_at_stop` for the last pending check, such as
  capture shutdown or the IC-7100 split and drive settings. A dash means
  no wait was recorded. Times with
  `_utc_ns` are Unix nanoseconds. Times with `_utc_s` and offsets from
  the opening use seconds. The log also records the DATA grid, playback
  gain, Auto power selection, preflight courtesy level and whether courtesy
  can change automatically. Where the paired mixer supplies them, both
  channel settings include the raw level, maximum, dB gain and switch state.
  The preflight level alone cannot reconstruct subsequent courtesy changes.
  A zero in `keyed` means the application did not observe keying. A manual
  station may have no radio readback at all.
* `meters.tsv` holds up to 1,024 timestamped IC-7100 polls with the
  acknowledged dial, nominal power setting, RF POWER and USB MOD, plus
  raw PO, ALC, SWR and Vd replies on the 0–255 scale. A dash means unavailable. Zero is a
  reading. Check the sample and drop counts. A complete meter log means
  at least one sample and no buffer drops. Polls are intermittent and
  cannot establish RF onset, delivered watts or reception.

### Survey other signals

Choose **Listen only** for an FT4/FT8 activity survey. While surveying,
the tuning needle follows the survey frequency and the Matrix pair is a
preview. Click the **Matrix** marker to return to that satellite's standard
FSK channel or select **Track Matrix** to keep your channel settings.
**Stop listening** returns to
**Map only** and stays off until you select another operation or re-enter the
page. In Live audio it releases satellite tuning and resumes ordinary Matrix
receive. A survey never opens an audio output or keys a transmitter.

**FT4/FT8 Intensive** enables a second search through recently retained
Doppler-corrected survey audio in live reception and simulation. It
starts off and shares its value with Legacy Console and Legacy Satellite.
The [weak FT4 search](../_ref/satellite/Astra-6.3/rs44-highland-reception.md)
uses both the energy in the four possible tones and recent carrier timing.
Only observations within a decoder bank are available for that timing check.
An FT decode does not acknowledge a Matrix transmission or set its power.
In automatic **Listen only**, Intensive also samples adjacent windows
when the ordinary tuning uncertainty fits one window. The five 30-second
visits use the primary window, +1.8 kHz, primary, −1.8 kHz and primary.
A current FT decode can keep the receiver there for the next dwell.
Coverage searches for large uncertainties and scheduled beacon visits
take precedence. This can miss a caller while the dial is elsewhere.
The **GPU** checkbox beside it controls Matrix FSK. Both Matrix FT passes
use the CPU. The live survey gives incoming samples priority over replay.
Overlapping 30 s banks start 15 s apart, so the available lookback varies
and an older bank may expire before a busy search finishes. A change of
capture or a timing gap discards incompatible observations. Delayed results
keep the original reception time. An additional decode can confirm a
signal but cannot by itself prove which relay carried it. See the
[recorded and synthetic checks](../_ref/satellite/Astra-6.3/intensive-ft-search.md).

**Switching to Legacy keeps a scheduled Matrix transmission armed.**
Legacy observes the Matrix capture and cannot start a competing send.
Use **Cancel Matrix TX** in the header to disarm it, or return using
**Satellite Matrix** to see the full plan without interrupting tracking.
Keep supervising the station even while a different waterfall is visible.
If you need the Legacy tracker itself, cancel first, then choose **Auto**
on Legacy Satellite or **FORCE: Legacy Modem**.

Choosing **Matrix Modem** in the selector opens Matrix Console. Choosing
**Screensaver** releases device control and cancels pending transmissions.
Opening a Matrix page that uses the Console settings or selecting Fast
releases Matrix tracking, cancels a scheduled message and restores the
preceding Matrix link controls. During controlled IC-7100 transmission
this stops playback and requests RX. With manual radio control, releasing
tracking stops scheduled playback. An immediate manual transmission
retains its configuration until it ends.
The radio handoff is best effort. Check the actual radio dials and split.

## Choose an orbit

The **Orbit** dropdown controls the list, map, targets and radio in both
live operation and simulation. Both map sizes share the setting.

- **LEO only** is the default. **Auto** rotates through enabled low Earth
  orbit targets and can reserve a future pass for a message.
- **GEO only** shows geostationary targets. Click the QO-100 row or marker,
  or choose **QO-100 NB** under **Target**, to use it exclusively. Until
  you do, no relay is selected. The map shows its geometric footprint
  at 5° minimum elevation even outside coverage or without a converter.
  Use the equipment and link checks in the list to assess local operation. Click again or return to **Select GEO**
  to clear it. GEO uses fixed power, initially **100mW**. A
  [QO-100 contact](#qo-100-narrowband) requires a separately equipped
  station with **Radio control → Manual**.

Returning to LEO restores the previous LEO target and enabled list. Each
visit to GEO starts with a fresh choice. Cancel a pending transfer before
changing orbit. Changing the frequency range never switches orbit.

## Choose a satellite frequency range

The **Frequency range** dropdown sits above the satellite list. It starts
at **Amateur HF/VHF/UHF**. It applies to both satellite RF frequencies
before converters, in both live and simulated Matrix transfers. Pinning a
target leaves this selection in effect. The range stays fixed through a
queued transfer. It does not change passive listening or frequency choices
in Matrix Console, Fast or Legacy.

| Selection | Matrix tracking, scheduling and coverage |
|---|---|
| **Amateur HF/VHF/UHF** | Uses the standard US amateur transceiver bands. This covers the built-in VHF/UHF and 10 m linear modes. |
| **HF/VHF/UHF** | Includes general coverage below 1 GHz, including gaps between published radio bands. |
| **Incl. microwave** | Includes microwave RF pairs. Use **Radio control → Manual** for a separately equipped QO-100 station. The IC-7100 profile does not support QO-100 transmission. |

**Outside range** keeps the satellite in the list without a Matrix FSK
range or send time. The QO-100 geometric footprint remains visible. The filter uses the two catalog center frequencies.
An offset within the passband, SSB audio placement, Doppler or an IF
after conversion can take the dial or signal across a band edge. Data Pump
keeps tracking and lets the radio confirm the requested dials. A failed
command or unexpected readback stops automatic operation.

**Needs converter** means a required dial cannot be encoded for USB
control. Check the receive LO for listening. For QO-100 transmission,
use **Radio control → Manual** with independent equipment. A displayed footprint or a successful dial readback cannot
establish actual RF coverage, output power or permission to transmit.
See [frequency and power assumptions](../_ref/satellite/Astra-6.3/qo100-matrix.md#station-frequency-ranges).

## Read the map and the list

The **QO-100 ring** shows geometric visibility at 5° elevation. It remains
visible even when no local Matrix link is possible.

Each **LEO ring** shows the predicted outer range for Matrix FSK
wherever the satellite is, including before it rises at your station.
The estimate places two stations like yours at the edge of the ring.
Both need at least 5° elevation and a supported waveform at your requested
margin. Power, gain, noise, courtesy and relay characteristics all matter.
The amber circle around your own station still shows location uncertainty.
The violet **RX** marker and dashed circle show the [reception target](#set-a-reception-area)
for your message. Setting one leaves the satellite rings and **R** values unchanged.

**R** in the list gives the estimated ground radius in kilometres. This
helps when a ring is only a few pixels across, as can happen with TO-108.
**No FSK fit** means no reference path works with the selected settings.
**Off band** means the chosen offset lies outside the usable passband.
In either case the LEO marker and future track remain visible without a ring.

The map assumes nominal operation with the selected relay model. Brief
simulated fades and low battery states leave the potential range visible.
A dashed ring indicates a simulated relay outage. The simulated signal
and transfer checks still account for changing spacecraft conditions.

Faint rings indicate disabled LEO targets in the selected range.
A target marked **Needs converter** stays available for selection without
an FSK range or a message duration. **FM repeaters** are a separate
single-channel list group; an enabled FM target can show a modeled ring and
duration. This is only a link estimate, not a guarantee that the shared
repeater is available. **Matrix relays** is the default in both views.
**All satellites** adds receive-reference markers and tracks within the
chosen orbit, including when reviewing history. The filter leaves listening
and selection unchanged.

Use **Pass and radio** to check your actual link. The ring estimates the
outer limit for comparable equipment. Even inside it, a radio power step,
an AO-7 exclusion, reduced envelope power or time left in a pass
can prevent a complete transfer. The [coverage calculation](../_ref/satellite/Astra-6.3/matrix-coverage.md)
explains the reference stations and the separate checks for a real pass.

In **LEO only**, the **Receive only** section stays at the bottom of the
list with either map filter. Select **LASARsat CW** for its 436.925 MHz beacon
or **SONATE-2** for its 145.840 MHz beacon. Both can help check reception
and Doppler tracking. Neither has a Matrix uplink or message duration.
The three FM entries have their own
**FM repeaters** group and require individual opt-in. Passive survey visits
still use the narrow USB-D path and may show a carrier or parts of modulation;
that is not FM voice demodulation or proof of Matrix delivery. The separate
Matrix FM experiment is described above. Simulated beacon and FM timing and
strength are illustrative.

The view selector below the map starts at **2D map**. In **Full Map and Coordinates**
this flat view can stretch the 2:1 map by up to 50% along either axis.
Use [**2D zoom** or **Planetarium**](gui-contract.md#satellite-maps-and-antenna-pointing)
to follow a footprint or point an antenna from Self. The
[**FT** rating](../_ref/satellite/Astra-6.3/ft-pass-popularity.md) gives
contacts per reported FT4 run or a qualitative rating, independently of
your own reception indicators.

Choose **3D globe** to see satellites above a round Earth. The first view
centers on your station. Drag to turn the globe, or use **Rotate** to
step north, south, east or west, see the opposite side or return to your
station. Both map sizes share the orientation and history
position. Rotation works while reviewing a pass. The globe draws actual
satellite altitude at **1×** above a spherical Earth of radius 6,371 km.
Each point of the future track uses its predicted altitude. Spacecraft labels
give altitude in kilometres where space permits. The globe hides the far side,
though a high spacecraft can still appear beyond the limb.

When fitting the orbits would make Earth small, **Orbit** and **Surface**
turn together. The **Surface** globe shows
the points directly below the satellites, FSK footprints, station, RX
area and decoded locations. Use this globe for station and RX placement.
Click a spacecraft or its surface marker to toggle it. Use the list for
overlapping modes. Camera settings leave predictions, coverage calculations,
scheduling and the radio unchanged. Shading helps show the shape of Earth
and does not indicate daylight or satellite power.

Open **Full Map and Coordinates** above the small map. This is where
all operators can set **Uplink (Self)** and **Downlink (Other)**. Pick a
preset or press the corresponding button and click the map or globe.
Choose the radius beside Self to describe your position uncertainty. It
defaults to 5 miles. All operators can enter signed coordinates for
either site, then use **Apply station** or **Apply RX** for that row.
Closing the map discards unapplied Self edits. Pending Other edits block
scheduling until you apply them or choose a destination. A GNSS-community
position accepted on the Legacy GNSS page sets Self. The applied Self site
and radius follow you between the satellite maps, including Screensaver.
Matrix and [Satellite Tunnel](satellite-tunnel.md#station-and-map) also
share Other and its marker for this session. Both use it to filter LEO
passes after choosing the broadcast window.

Use **Filter locations** to narrow both dropdowns as you type. With **Quick picks** selected, a blank
field shows ten shortcuts. Typing searches the [whole offline catalog](../_ref/satellite/Astra-6.3/place-catalog.md).
Try `sao pau` or `Ontario waterl`. Alternatively choose a **World region**,
**Country or territory** and optionally a **State / province**. The text
then narrows that selection. Clear it to restore that group's cities.
Browsing leaves both endpoints in place, even when neither matches.
Choose a city in the appropriate dropdown to move just that endpoint.

City coordinates and offline terrain heights are approximate. Refine them for your
station. Right-click the full map to place your station directly.
With **Default · no RX target**, the simulated receiver sits three
degrees of latitude toward the equator, about 330 km away. Live tracking
estimates the return to your own station. The [LEO broadcast
budget](#set-a-reception-area) starts with a wider area and can fall
back to the local return.

**Now** and **Sim** above the map show the current and completed simulation
times at the station. The clock on the map follows the selected preview
time. History, reception markers and scheduled openings
use the same station, with daylight saving evaluated at each instant.
**Pass and radio** includes the UTC offset. The [offline timezone map](../_ref/satellite/Astra-6.3/station-time.md)
uses bundled OpenStreetMap-derived timezone boundaries and IANA rules.
Unresolved border or ocean locations fall back to UTC. Orbital calculations,
waveform timing and prediction filenames continue to use UTC.

Each geographic track starts at the satellite marker and shows the predicted
path ahead. **3D globe** shows one full orbital period. Earth turns during
that time, so the track can finish at a different longitude. A geostationary
satellite may trace only a small path. **2D map** shows three quarters of
a period, up to 90 minutes. **Planetarium** also shows the approach to the
current position, clipped at the local horizon.

Drag the horizontal scrollbar below the map to **preview the next 24 hours**
in Live or Simulation. The right end is one day beyond the receiver clock.
In Simulation the left part of the bar also covers completed history.
While you drag, the selected time stays fixed. Release at the receiver's
current position to resume following. Elsewhere, a live virtual radio
advances the preview by the same amount as the shared station clock.
With physical radios and standalone Simulation the preview advances
at 1× even if the simulation catches up with it.
**Follow receiver** returns to the current live or processed simulation
time. The caption shows the selected station time. The tab and expanded
map share the same cursor, including when you rotate the globe.

The shaded part of Earth is in darkness. The soft edge approximates
twilight. A spacecraft above the night side can still see the Sun.
The map computes sunlight, positions, forward tracks and footprints
directly for the selected instant using local data. Previewing a later
pass does not wait for signal processing or run it ahead. The receiver,
clocks, list, radio status and waterfall keep advancing independently.
Clicks during a preview cannot move the station or toggle a relay.

History is local to the session. The display retains up to seven simulated
days or 32,768 changes, whichever fills first. If an accelerated
simulation evicts the observations you are reviewing, the map keeps
playing at 1× with the thumb at the left edge. **Geometry only** means
that evidence, grid dots and historical link estimates are no longer
available for that instant. Positions are recalculated
for the requested second. Rings use the link settings in effect at the
displayed time. The **R** values in the list follow the latest time.
Switching orbit returns to the latest map and keeps the history available.
The orbit selector filters past and current maps alike. Relay evidence
uses the completed receiver snapshots. Simulated FT4 and FT8 grid dots
use the estimated burst midpoint once the receiver has decoded the grid.
Rewind across a pass to see the dots appear in signal time, even when
several decodes arrived in one screen refresh. A dot lasts 24 hours from
each report. Repeats extend its visibility without erasing earlier
appearances. A future preview can show still-recent reports but never
invents a future decode.
Releasing Matrix tuning, moving the station, switching audio source or replacing
predictions clears this history. The scrollbar does not replay audio.

- **El** is the current local elevation. For GEO, **In view** means at
  least 5° at this station. Check the link budget and the other end as well.
  For LEO, **High** counts hours to culmination of the next local pass reaching
  the fixed high-pass forecast threshold of 60°. **Always**
  indicates continuously visible qualifying geometry. **None** means no
  qualifying peak in the cached six-to-seven-day forecast.
- **Orb ~** shows a [raw downlink Doppler sensitivity estimate](../_ref/satellite/Astra-6.3/pass-readouts.md).
  The [offline age model](#offline-forecast-uncertainty) accounts for the
  spacecraft and disagreement between recent local publications.
  A current direct-reference correction replaces this label
  with **Fit**, the absolute difference between raw and adjusted Doppler.
  The LEO comparison uses the local pass peak or the current time if
  the peak has passed.
  Neither gives a confidence bound or includes the site's uncertainty.
- **10b** tests one raw ten-bit word on a local LEO pass or the current
  GEO window, including automatic acquisition repeats and the gaps between
  bursts. If **Other** rules out a LEO broadcast, the row can check a
  later pass.
  The row uses the selected **Pass use**, relay gaps, power, margin and
  reception area. Live estimates reserve radio preparation and launch
  time just as the scheduler does. **Check orbit** means the predicted
  correction or orbit is unavailable for part of the reservation.
  **−3 dB** means the planner found a whole train with 3 dB better downlink
  sensitivity at the selected reserve and unchanged uplink noise. This
  [modeled shortfall](../_ref/satellite/Astra-6.3/pass-deficit.md) applies
  to the broadcast budget. The hypothetical train gives no assurance of
  coverage at **Other**. The shortfall may include the cost of needing
  a faster waveform to finish before the pass ends. **No fit** means the
  bounded check found no eligible train even with extra sensitivity.
  Check the band, power, courtesy and local window. **No path**
  can also mean the fixed broadcast misses **Other**. **Off band** flags
  a center outside the relay. **High** can refer to a different pass.
  A real draft usually
  needs more than one word. During a pass the list refreshes this estimate
  roughly every ten seconds of station time.
- Green map dots are centers of reported four-character Maidenhead grids
  decoded in the previous 24 hours. They indicate potential coverage. An
  FT report or free-text imitation of a grid cannot add a point. Nearby
  stations can share a grid. Several messages from one grid refresh the same
  dot. **Recent** lists up to six grid IDs, useful when dots overlap. Run
  totals can include older calls. Neither the grid nor satellite identity is verified.

**Matrix forecast** in a receive-only survey describes a possible link at
the current geometry. No Matrix signal is transmitted. Read **Bd** as the
signaling rate, **spacing** as the frequency step between adjacent tone
centers and **span** as the distance from the first center to the last.
Actual occupied bandwidth also depends on the pulse shape and motion.
**Carrier search** is a separate receiver allowance. Where the same link
and reserve admit a 15.625 Hz option, the panel compares its ten-bit duration
without changing Auto. This continuous comparison is omitted when planning
for relay interruptions or using an agreed waveform.

Satellite Auto also compares **64 coded positions at 31.25 Hz** where the
entire carrier search fits. A 32 ms coherent observation separates those
tones, so this family tops out at 31.25 Bd. At 62.5 Bd the standard family
fits two selections in that time. The 64 positions give each keyed
selection more possible frequencies. They do not change the ten-bit payload
or automatically halve the number of selections. Auto compares total
scheduled time and reserve, including repetitions. A wide carrier search
can make the closer spacing ineligible even with a small instantaneous
Doppler residual.

For the bundled RS-44 example at Unix second 1797778980, Cedar Park to
a station 3° south, Typical noise, flat 0 dBi test gains and 13 dB reserve, the historical
reference calculation used **3 W** of station output. This value is a test
input outside today's fixed menu. In this scenario the
uplink is strong and the modeled downlink sets the limit. Auto selects
31.25 Bd at **62.5 Hz spacing**. A raw ten-bit word occupies
**4.10 s** of RF time. The [broadcast pass test](../tests/test_satellite_transfer.cpp)
starts the search 20 minutes earlier with **Relay gaps → Off** and
**2.5 W** fixed input. Its word takes **76.80 s** on air. The earlier
point-to-point planner used 6.14 s. Both test inputs hold drive low
to isolate the waveform choice. **Auto** TX power can request much more.
At a manually declared 1 W the instantaneous quote becomes
6.25 Bd at 62.5 Hz and 15.36 s. With 1 W and 18 dB reserve the
instantaneous fallback occupies 327.68 s. A whole-pass forecast must
also sustain the required margin at the edges. The earlier 8.19 s,
12.29 s, 30.72 s and 655.36 s comparisons each included a final
one-word interval of listening. Increasing reserve can change the waveform abruptly.
See the [one-way tests and their limits](../_ref/satellite/Astra-6.3/one-way-link-margin.md).

For LEO, allow for both stations’ RF oscillators even if a receiver is
using good orbital predictions. With the IC-7100 preset the search is
about ±291 Hz for RS-44 and ±436 Hz for JO-97. A moving signal can use
the whole aperture. Where the modeled motion permits, the receiver also
scores five narrower overlapping windows to avoid collecting excess
noise. The planner charges the extra trials and work. A wrong translation
offset of several kHz still needs correcting at the receiving station.
Both endpoints must agree on a supported profile. See the
[matched comparisons](../_ref/satellite/Astra-6.3/matched-spacing.md) and
[earlier noise assumptions](../_ref/satellite/Astra-6.3/spacing-grids-and-corrections.md).

### Matching two Matrix stations

Leave **Pass use** on **Auto · 50%** at both stations to search the same
set of LEO waveforms. The receiver needs neither the number of words nor
the sender's local pass schedule. For a planned contact, agree on the
following before the pass.

1. Select the same satellite and operating context at both stations. Start
   with the same **Uplink Δ Hz** so the signal falls inside the receiver's
   search range. You can fine-tune independently without changing the
   [logical channel](#satellite-logical-channel). Match the Matrix version,
   key, address epoch, FEC channel (including leading zeroes) and clock
   settings. Check both UTC clocks.
2. Choose the same **Shared C/N₀** and [**Relay gaps**](#relay-gaps)
   under **Pass and radio**. With **Shared C/N₀** on Auto and pass
   extension active, each station can set its own **Margin**. If using
   an explicit reference, match Margin in the top row as well. For example,
   try 40 dB-Hz with 13 dB margin if both planned paths
   support that level. The choices run from 20 to 55 dB-Hz. The number
   is a common reference for selecting a waveform, in dB-Hz, distinct
   from an FT report in dB. Both stations still configure their actual
   antenna, location, power and receiver correction independently.
3. The receiving station selects **Track Matrix**. The scheduled plan
   shows the matching receiver settings. A station with a weak return
   path can still receive. The sender needs any explicit reference throughout its
   transmission. If there is no fit, check whether a lower shared
   reference leaves time for the longer waveform, or wait for a better pass.

**Auto** remains the default. The two applications exchange no settings.
The reference selects an existing Matrix waveform. It adds no cleartext
header or extra transmission. It can change the required signal level, but
provides no credit in the physical link budget. While listening with
either profile selection, a change in Auto radio power alone leaves
the current receive stream running.
See the [recorded contacts and planning checks](../_ref/satellite/Astra-6.3/contact-planning.md).

### Pass duration and matching

One deep fade can erase a short message even if the interleaver spreads
every word perfectly. Matrix Satellite therefore targets about half a
typical pass in useful coded DATA. It increases repetitions within the
waveform. This duration sets the public calendars and the transmit plan.
The [receive window](#automatic-observation-between-matrix-windows)
covers the guarded local pass. A normal reservation sends the message once, without filler, a
length field, an end marker or an acknowledgement. The explicit AO-7
two-mode target below schedules two independent trains. The Console and
GEO keep their separate timing policies.

| Relay | Single-site passes | Median duration | Auto DATA target |
| --- | ---: | ---: | ---: |
| RS-44 | 376 | 929 s | 480 s |
| JO-97 | 275 | 433 s | 225 s |
| AO-7 A and B | 401 | 1,042 s | 540 s |
| AO-73 | 307 | 498 s | 270 s |
| FO-29 | 394 | 885 s | 420 s |
| TO-108 | 317 | 531 s | 270 s |

The reference sample uses the bundled elements at days 356–357 of 2026,
two seven-day windows from each epoch, sites at 0°, 30°, 50° and 65° N,
97° W, sea level, and complete rise and set crossings above 5°. The two
AO-7 modes share one orbit. Rounded targets are public constants, so
updating an element set or moving a station cannot silently change them.
They estimate geometry only. They confer no permission to transmit.
In particular, FO-29's published SSB/CW guidance still applies.

The broadcast can miss a listener even when a differently timed
transmission would reach it. In a [geometric comparison](../_ref/satellite/Astra-6.3/contact-planning.md#shared-visibility-for-half-pass-data)
at 1,500 km, 81% of overlapping site-pass pairs had enough common
visibility for the target somewhere in the pass. Only 52% could fit it
centered on the sender's pass. The comparison excludes RF conditions
and launch overhead. Setting **Other** can therefore skip a pass that
would suit a transmission timed specifically for that listener.

Each endpoint independently proposes word durations for 1, 2, 4, 8, 16,
32, 64 and 128 words, rounding to the nearest public minimum and retaining
up to seven distinct feasible profiles within the combined receiver work
limit. It reserves the long profile and the fastest remaining profile
that fits before filling in intermediate choices. This keeps protection
for short pages while leaving a practical option for longer attachments.
The counts guide the search. They impose no message format or length
restriction.
Auto selects matching public waveforms at both stations using a fixed
13 dB reference reserve and 55 dB-Hz, or **42 dB-Hz for TO-108 with its
recurring gaps**. This reference stays fixed when the operator changes
**Margin**. The physical link pays the selected reserve only once.
TO-108 also has an [intermediate short-page option](#relay-gaps) at
39 dB-Hz when Shared C/N₀ is Auto.
The sender then recomputes the physical margin with its own
two-leg link budget and enforces its selected reserve. An
explicit Shared C/N₀ replaces the reference and also sets a hard path
requirement. During scheduled TX, **min RX margin** in the footer comes
from the reserved transfer, just as in **Pass and radio**. It includes
the reserve. On a [word-energy reservation](#word-energy-and-reserve)
this is the lowest usable word margin across possible launches. For LEO
it describes the [broadcast downlink](#set-a-reception-area).
**Other** has its own margin when selected. Live tracking outside TX can
show the current path estimate.

The live receiver evaluates the public profiles against
the same dated audio and follows a detected message through five scored
quiet slots. It accounts for the combined DSP workspace before opening
capture. When resources are scarce, both operators can choose one matching
minimum in seconds per word instead. That choice cannot shorten silently.

To allow for multiple opportunities to admit noise, the planner and
receiver reserve the full seven-profile search even when a station
chooses just one of these durations. The squared acquisition threshold
increases by `2 ln(7)` before the additional clock, interleaver and
frequency-window charges. This is the same approximate Gaussian-tail
allowance used for other searches. It does not establish a measured
false-alarm probability. After acquisition only the winning profile
scores quiet. If that decision takes extra samples, the receiver replays
the bounded, UTC-dated audio after the physical quiet boundary to check
for a following message on a different profile.

At each [broadcast area](#set-a-reception-area) the sender tries
whole-message durations nearest the target, including a shorter public
choice if necessary. It checks UTC alignment, launch
allowance, relay conditions, drive, courtesy and the broadcast budget
over the proposed interval. If rounding a centered public waveform up
to the next UTC opening loses the pass, the sender also tests the
preceding opening against the same requirements. Once it chooses the
broadcast, an unsuitable RX location rules out that pass. If no pass
fits, it leaves the message unsent. The
target is neither a fixed fraction of an individual pass nor a promise
that a distant station can acquire a partial word. Stations with different
FEC channels still share the amplifier and can interfere.

**Shortest** restores local link-based selection. With this setting, agree
on an explicit Shared C/N₀ or check the exact waveform at both ends.
Turning Relay gaps Off also disables automatic extension. The quiet
interval follows DATA and can last longer than the pass. For a 480 s
word, five quiet slots span 40 minutes. A qualified pass end can resolve
the message sooner. Keep receiving until the decision. Quiet time does
not hold PTT.

### Relay gaps

Leave **Relay gaps** at **Auto** for the LEO defaults below. A short
interruption can erase a whole word and look like the end of a message.
Auto spreads each coded MFSK word across more time and estimates how many
complete tone placements survive at an unfavorable start time. The planner
charges for those losses before comparing the remaining margin with your
reserve. **Pass and radio** shows the word length, tone loss allowance and
margins with and without the interruption. A longer message may require
a different pass. The scheduled end marks the last DATA word.

Within a pass Matrix Satellite waits for **five consecutively scored quiet
slots** before closing a message. The Console retains its own one- or
two-slot setting. Leave the receiver running through the decision.
A 20.48 s word needs another
102.4 s of quiet observations. With [balanced groups](matrix-modem.md#cross-word-interleaving-for-coded-mfsk)
on a seven-lane profile, the receiver can need up to 184.32 s of capture
after DATA to rule out a continuation hidden by four erased words. Auto holds
the active receive channel for this check, subject to a bounded timeout
and operator changes. A timeout, missing audio or loss of visibility alone
cannot complete the message. A brief fade can still erase DATA, so a
resumed message with a missing word remains incomplete.

Satellite Matrix shares the [keyed phase and interleaving requirements](../_appraisal/matrixModem-FSK.md#keyed-phases-and-interleaving)
with Console. The public pass calendars keep variable-length blind acquisition.
The Console's manual MFSK span does not carry over to Satellite.
Default pass-filling plans and Auto QO-100 plans prefer room for at
least **five ten-bit DATA words** in one group. This is a search
capacity, so a shorter page sends only its own words. A long, slow
one-word calendar may exhaust the pass or the history budget before
five words would fit. The planner checks the smaller alternative
against the same receiver and margin limits and shows the fallback
in the plan. Explicit waveform and duration overrides remain distinct.
The forecast and scheduled train show the maximum group width.
If terrain hides the start, keep receiving. Each live striped calendar
can [acquire an earlier opening](matrix-modem.md#cross-word-interleaving-for-coded-mfsk)
from the surviving part of the group using the first available audio
timestamp. A five-word page benefits if all five words occupy one group.
The five scored quiet slots still require actual observations after DATA.
Both ends recompute the public widths, including the clock and work cost
of each candidate. Without a public duration the compact
calendar stays fixed at a given rate and copy count, even if extra power
becomes available. A message longer than a profile's width still crosses
group boundaries. Losing a whole group remains unrecoverable by striping
alone. Check the planned group sizes when assessing a long outage.

The transmitter releases PTT at the end of playback and waits through
the quiet interval before another send. These slots consume no relay time.
For a scheduled pass this wait can end at that pass's qualified geometric
setting time. The virtual station counts this wait in elapsed virtual time.
LEO scheduling can reserve the next opening after the remaining wait. For
an attended GEO contact, let the interval finish before clicking Transmit.
The receive decisions never trigger a reply, retry or power change.

### Completion at pass end

In automatic satellite tracking the receiver can also close an active
episode at the end of its own noncontinuous pass. It holds the same relay
and tuning generation through the predicted zero-degree setting, the
estimated uncertainty of that **setting** and three seconds of signal
tails. This route requires a finite setting bound of at most 180 seconds.
Without one, ordinary reception rules continue. The five-degree planning
edge, a gap, a clock jump, a retune and end of input cannot establish this
boundary. The receiver drains the real samples and finishes pending DATA
decisions in order. It then uses the calendar that acquired the message,
even when Auto was also searching shorter word durations.

* **Pass ended · message complete** means the intact DATA run left less
  than one more complete 10-bit interval before the qualified boundary.
  The rest of the pass cannot carry another full word of this format.
  The receiver infers termination and lets you copy the decoded text.
* **Pass ended · possibly partial text** means another full interval
  could have fit, including one ending exactly at the boundary, or that
  the receiver could not establish the timing. An interval that went
  quiet during the pass could have contained a lost word. Five quiet
  decisions already scored before set still complete a message normally.

For the 1 January RS-44 recording, the 491.52 s word ended at
01:39:59.616 UTC. The recorded pass boundary was 01:44:07.306 UTC.
Only 247.69 s remained. The next word would have ended at 01:48:11.136.
An intact `ab3pi` therefore completes at the boundary. The 2.048 s
address grid does not set the length of a word.

No quiet samples or detector decisions are synthesized. This is a local
reception rule. Another ground station can have different visibility.
An earlier input gap, an unresolved interleaved lane, DATA resuming
after quiet, or a cut through DATA still leaves an incomplete reception.
Ordinary text interpretation and attachment checks still apply.

If the audio drops out, a valid public satellite word already in
**Received signals** stays visible as **Interrupted**. A valid text
interpretation opens with a partial warning. Use **Info** for the bits.
Words on opposite sides of a capture gap never join into one message.
An interrupted prefix cannot be copied or used to open an attachment.

For a repeated coded FSK word, a capture gap, device loss, a qualified
pass boundary or finite input end can also trigger one last search
after draining the actual audio. This
applies to blind UTC reception of a single word on supported satellite
profiles, before any DATA has been accepted in that interval. At most
one 32-tone repetition may be missing. Only fully observed tones
contribute evidence. The search charges the additional timing and
address trials against its threshold. A hit records DATA and the
missing sample count. It supplies no quiet or completion. Cancelling a
listener does not request this search. A device error is still reported.
Queue overflow is a failure. The extra search currently uses the CPU
and reports unavailable under a required GPU policy. A continuing
recording of an RF fade uses the normal full-word detector.

Long linear words with at least three repetitions and tones of at least
one second use two fixed views in that final search. One gives every
observed row equal weight. The other gives rows nearer the middle of
the pass more weight, using `4t(1−t)` at each tone midpoint as a
fraction of the physical word. It can help when both edges fade.
Each view uses its own noise normalization. Both count toward the
cutoff even if they agree. Neither view extrapolates missing tones.

In **Pass and radio** and **Receiver processing**, **Satellite IF** shows
the carrier scout's current offset and prior relative to the IF search
centre. Tracking alone cannot verify a word. **Last interrupted search**
shows the calendar, candidate count, peak, cutoff, missing IQ samples and
decision. A miss shows the closest margin across the calendars searched.
No proposed bits or address are exposed on a miss. Priority among
admitted calendars is unchanged.

| Relay | What Auto allows for |
| --- | --- |
| TO-108 | At least eight modeled cycles per word. Budget for one complete missed opening in addition to unfavorable timing. Check the actual service pattern. |
| RS-44 | A single 10 s deep fade per word. Try **20 s** at both ends for longer fades if the pass has time. Fades can exceed either allowance. |
| AO-73 | A single 1 s gap per word as a test assumption. The [thermal guard](#ao-73-acquisition-in-the-field) excludes deep eclipse and initial recovery. Check that the relay is active. |
| JO-97 | No fixed gap. After a restart, verify the return frequency. A step beyond the receiver search needs retuning. |
| AO-7 A/B and FO-29 | No fixed gap. Check illumination, mode and actual service. A power trip or mode change can end a contact. Follow FO-29's published SSB/CW guidance. |

**1 s**, **5 s**, **10 s** and **20 s** replace the single-fade assumption.
TO-108 also retains its cycle. The more demanding of those two cases
determines the allowance. **Off** selects the uninterrupted planning
baseline. Simulation still applies the physical fades and TO-108 cycle.
GEO uses its separate converter and frequency reference settings. Beacon-only
targets remain receive-only. The three cataloged FM targets use the explicit
single-channel experimental path described above; unsupported FM catalog
entries and beacon-only targets remain receive-only.

The [TO-108 operating report](https://www.amsat.org/two-way-satellites/to-108/)
describes roughly two seconds on and five off. A 56 s floor alone
cannot guarantee eight good openings. The planner checks unfavorable
phase for every legal lane and width, discounts partly interrupted tones,
and reserves another lost opening. More drive cannot fill a blackout.
The [longer minimum](validation.md#matrix-tone-interleaving-and-satellite-fades-26-december-2026)
costs airtime. A short or obstructed pass may now fit fewer words.
The receiver still scores actual quiet slots. The
[earlier replay measurements](../_ref/satellite/Astra-6.3/relay-interruptions.md)
use the earlier wire order and shorter interruption allowance.

For TO-108 the fast Auto calendar fits 55 copies at 31.25 Bd
into 56.32 s per ten-bit word. Five interleaved words take 281.6 s.
The previous 57.344 s calendar used fewer, longer tones. In an earlier
[fixed-orbit test](../tests/test_satellite_interruptions.cpp), the
56.32 s calendar admitted a one-word page on a high Cedar Park to Fort
Worth path with flat 0 dBi test gains, a 35 W ceiling and 13 dB reserve. The
4 W control failed the link budget. The broadcast reference can give a
different result from that point-to-point forecast. Both ends need
matching calendars.

**TO-108 field evidence.** On [29 December 2026 UTC](../_ref/satellite/Astra-6.3/measurements/to108-matrix-20261229/README.md),
the actual pass forecast gave only 10.938 dB minimum modeled margin at
35 W with the earlier flat 0 dBi assumption. The 13 dB reserve rejected
that transfer. The supervised
56.32 s attempt completed playback, with no confirmed relay at three
receivers. No offset or reserve change follows from these measurements.

Use the [original recordings and offline checks](../_ref/satellite/Astra-6.3/measurements/to108-matrix-20261229/replay.md)
when changing acquisition or satellite tracking. Compare logged tuning
against the ideal track, move all 32 normalization bins with each frequency
hypothesis, and match every active probe to a blank at the same frequency.
Keep the five real quiet slots in replay coverage. Count independent sites
separately from overlapping channels on one receiver. A useful detector must
also distinguish the known AO-73 signal from fixed ground lines and the
off-time bursts in this dataset.

**TO-108 short pages.** Auto can also use 98.304 s per word for one
or two words when the 286.720 s option runs into a weak pass edge
and 56.320 s gives too little energy. Both stations need a version
that supports this option. Leave **Pass use**, **Relay gaps** and
**Shared C/N₀** on Auto. Entering a duration by hand cannot select it.
Longer pages still use the existing calendars, including the five-word
interleave for 50 bits.

The additional profile uses 48 copies and four looks. It opens every
12.288 s from the Unix epoch, eight opening periods per word. This
spacing lets the receiver keep the full ±6 s clock search without
testing multiple UTC openings for the same onset. A separate placement
domain distinguishes the grid without a header or a length field.
The three profiles together cost about 0.980 of the modeled work limit
at the nominal channel. This is a planning estimate. Actual real-time
capacity depends on the host and available workspace.

In the [Cedar Park regression](../tests/test_satellite_transfer.cpp),
the old list showed **10b 1.3min** from an unrestricted link estimate
even though neither original Auto profile fit. The 59° pass on
2026-12-28 admits a 98.304 s word at 22:09:14 CST in the test with
the 6.25% area reference and flat 0 dBi study gains. The **40 W**
setting gives 35 W at the UHF limit. The word margin is 13.55 dB
over the possible launches and the weakest sample has 13.05 dB.

In a separate [Cedar Park to Fort Worth test](../tests/test_satellite_interruptions.cpp),
Auto power with the same study gains admits a 98.304 s word at the
6.25% area reference. Its 13.45 dB word margin clears the reserve
despite a 12.49 dB weakest sample. Fort Worth clears the check at
13.37 dB. A 45 s minimum gives a 56.32 s local fallback with 14.35 dB
for the reference and 13.02 dB at Fort Worth. At a 15 dB reserve the
estimated local sensitivity deficits are 0.25 and 0.75 dB respectively.
Fixed 35 W and Auto 150% at a 13 dB reserve both admit the same
98.304 s window with 14.24 dB at the reference and 15.44 dB at
Fort Worth. These flat study gains predate the current GUI vertical model.

The native `test_satellite_transfer --short-page-replay` check uses
an independently configured receiver searching all three profiles,
a 97 Hz offset and 37 dB-Hz during the two seconds of each seven-second
cycle with signal. It recovered the single word and scored five quiet
slots without losing input. Separate one- and two-word interruption
tests use a 5.5 s capture clock offset and lose the first seven seconds.
These are synthetic replays.

A separate five-word replay used 1.6 s on every 7.2 s, lost the first
11 s, imposed a 14 s fade of 22 dB and lost another 5 s. With an initial
−187.5 Hz offset and 0.1 Hz/s drift, the native decoder recovered all
five words at 38 dB-Hz and missed them at 34 dB-Hz. These individual
synthetic trials do not establish a threshold. The
[27 December](../_ref/satellite/Astra-6.3/measurements/to108-matrix-20261227/README.md)
and [28 December](../_ref/satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md)
tests did not confirm a relayed word. The planning improvement assumes
an active relay and gives no guarantee of coverage.

### AO-7 mode diversity

The default [Auto (Avoid Fragile)](#average-power-courtesy) excludes
direct scheduling on either AO-7 uplink, including the pair. The following
describes the two-mode plan when an operator chooses another courtesy
policy. Both antenna paths and frequencies must be suitable. [AO-7 can switch modes on a 24-hour cycle in continuous
sunlight](https://www.amsat.org/two-way-satellites/ao-7/). Neither a
mode change during a pass nor activation in sunlight is assured. When
the mode is known, select just A or B. Keep uplink demand low.

With this target, one attended live send reserves two complete, independently
decodable transmissions of the same draft. Both must fit the illuminated
local pass. The first must leave room for the launch allowance, the usual
five scored quiet slots, the full interleaver and timing search tail
and another 30 s for switching. The scheduler splits at **Self**'s
culmination. If you set **Other**, it checks the two fixed trains against
that receiver's path and local mode switch. A mismatch can rule out the
pair for the whole pass. A large position error can cause the receiver
to change modes at the wrong time.

The receiving operator selects the same target and **Track Matrix**.
Reception favors A before local culmination and B afterward. A message
already being received keeps priority until its quiet check. Each
transmission has its own UTC timing, frequency, pass budget and launch
checks. The second remains conditional on successful local playback of
the first. Cancel disarms both. Received data never arms a transmission.
The in-page simulation follows the modeled active mode. The native
regressions also exercise both reservations and the two paths separately.

Only AO-7 applies a 100 ms raised-cosine amplitude ramp at each end
of a finite Matrix train. The estimate charges lost energy and the
simulation approximates each ramp with 5 ms steps. It is a precaution
for the power-sensitive relay, with no demonstrated guarantee of
preventing a reset. A power interruption, full eclipse or a frequency
jump outside the declared search can still defeat reception.

## Try a pass without radio hardware

1. Select **Simulation** under **Matrix audio**. On **Full Map and Coordinates** try
   Austin and **Default · no RX target**, then **Back to Satellite**. Start **Listen only** and leave it
   running. In **Auto**, RS-44 and JO-97 are useful FT4 examples. Quiet
   periods, weak passes and elevation-dependent fades are intentional.
2. For an FT4 and FT8 exercise without waiting for a low-orbit pass, select
   **GEO only**, choose **QO-100 NB** and place the simulated station in London. Enter the
   example RX LO `10345000000` and click **Apply radio**. Open **Pass and
   radio** and compare **QO RX dBi** at **35 dBi** and **0 dBi**. Restore
   35 dBi to [try a Matrix message](#qo-100-narrowband).
3. Choose **1×, 10×, 100× or 1000×**. The clock starts at current UTC and
   defaults to a **1000× target**. **Pass and radio** shows achieved speed, simulated date,
   receiver counts, reported grids and modeled downlink drift in Hz/s.
   A diagonal streak can also reflect the remote station, local oscillator,
   a sweep or interference. The simulated slope excludes these effects.
   It describes one instant after tuning. It does not set Matrix tone spacing.
4. Try **Follow beacon** for a reference or **Search bands** to sweep. Use
   **Map only** for fast travel between passes. Changing speed keeps history.
   Changing receiver setup, site, radius, gain or target can start a new
   listening session. Switching between Simulation and live audio clears
   displayed marks and starts a fresh passive session on this page.
   Previously collected live prediction evidence remains separate.

During listening, completed signal processing sets the simulation clock.
The native worker feeds synthetic 8 kHz USB audio through the detector,
including silence and incomplete frames. A busy pass may run well below
the target. No simulated signal is played over the speakers, supplied to
the serial port or used for a saved orbit correction. RS-44, JO-97 and AO-73
rotate synthetic callers among regional grid squares when the catalog has
enough locations. The scenario does not assign real operators to those places.
Changing gain, switching between surveys or scheduling a Matrix attempt
keeps simulated beacon and FT learning within the same station and element set.
Changing the radius moves the synthetic station and clears that learning.

**Zero decodes with many power hits** can occur. The run counts accumulate
across targets. One carrier can produce several hits. Voice, CW and local
interference can give power without an FT message. **Sim FT in band**
counts whole modeled FT bursts whose nominal tones stayed inside the filter,
out of the complete bursts on a visible two-ended path while tuned to the
relay. **By relay** separates FT4 and FT8. For example, **FT8 0/0** means
there were no complete FT8 signals in the filter, whereas **FT8 0/3** means
there were three and the receiver decoded none. These are separate counts.
A partial burst can sometimes decode, and several calls can overlap.
**In band below −20 dB** counts weak simulated signals relative to white
noise in 2,500 Hz, before filtering or interference. This reference level
does not decide whether to attempt a decode. Zero opportunities suggest
checking visibility, activity and dwell.
A small fraction in band suggests checking the location radius. Even a
complete in-band signal can be too weak, fading, drifting or overlapping.
Both live and simulated satellite listening also search for residual
frequency drift using the received audio. Only a verified decoder output
can register FT evidence. A reported location needs a standard grid field.
Try **Exact site** for comparison with no simulated station displacement. A below-horizon message
refers to the simulated receiver, which can differ from the area center.
See the [Cedar Park comparison](../_ref/satellite/Astra-6.3/cedar-park-reception.md)
and [regional pass tests](../_ref/satellite/Astra-6.3/region-replay-update.md).

The scenario includes FT4 on RS-44, JO-97, AO-73 and QO-100, with FT8 on
QO-100 and occasionally RS-44. AO-73 digital activity is an illustrative
test with weaker supporting evidence. Pinning FO-29 and choosing **Listen
only** adds a **historical** FT4/FT8 example. Automatic FO-29 traffic uses
SSB and CW. On the three low-orbit digital examples, two callers adjust
uplink drive up to a limit and a third uses weaker fixed drive. These
signal levels and the repeating schedule are illustrative. Public spots
do not determine the rate a particular station will hear. The simulator
cannot establish permission or current activity.
See [pass replay and limits](../_ref/satellite/Astra-6.3/pass-replay.md).

### Compare FT4 signal levels

In **Simulation**, use the **FT4** dropdown above the satellite list. On RS-44
and JO-97, **Mixed** assigns the stronger class of FT4 callers a
repeatable mix of the original and higher levels. **Reference** restores
the original traffic levels. **Field** uses the drives that reproduced
the two recorded frame levels in the fixed replay. **Strong** puts
that class at the upper example. These four choices leave other relays
alone. Geometry, fading and the other users still matter.

**4 W EIRP** starts every simulated LEO FT4 caller at the same radiated
power, including antenna gain, without range compensation. Compare RS-44,
JO-97 and AO-73 under the same **Relay gain model**. This also works for
the separate historical FO-29 simulation if enabled. It does not add
transmissions to quiet slots or satellites without FT4 traffic. It is a
hypothetical distant station. FT8, voice, CW, GEO callers, live audio,
local Matrix power and courtesy stay the same.

Changing the caller setting clears the current survey, map history and
simulated learning. The clock continues. For a direct comparison at
identical times, see the [fixed pass replays](../_ref/satellite/Astra-6.3/ft4-received-levels.md).
The scenarios explore two unusually strong receptions. They give no
frequency of occurrence or minimum transmit power.

In **Pass and radio**, distinguish the following two readings.

* **Modeled max FT4** is the strongest complete in-band FT4 frame average
  for that satellite during the simulation run. It includes fading before
  the receiver filter and excludes competing signals. It can appear even
  when the receiver has decoded nothing.
* **Audio S/N** accompanies a recent FT4 or FT8 decode in live or simulated
  listening when enough of the waveform and adjacent noise are usable.
  It refers to 2,500 Hz of noise. The range shows how the estimate
  changes with neighboring noise and short-term variation. A filter
  edge or nearby interferer can leave a valid decode with no estimate.
  A report need not be for the strongest simulated frame.

Neither measurement identifies the satellite on its own or calibrates
the transmitter. The [recording analysis](../_ref/satellite/Astra-6.3/ft4-received-levels.md)
shows how different noise references affected the same signal.

### Compare relay assumptions

Enable **Developer mode** and open **Relay model** in the lower right. In
**Simulation**, pick a linear relay and a destination. When both ends
are above the horizon, the panel compares the same local drive under
the reference and selected assumptions. It shows the estimated combined
carrier-to-noise density ratio, spacecraft receiver temperature, available
shared power, delivered carrier, background and forwarded noise. Scroll
for the ten-bit quote. The list checks the whole pass, which can give
a different answer from the instantaneous quote.

| Control | What changes |
|---|---|
| Relay gain model | Start at 0 dB for the catalog gain. Apply a change from −14 to +13 dB, or select an idle noise comparison below. |
| Satellite RX noise | Scales spacecraft system noise from −3 to +14 dB. A +3 dB change roughly doubles the temperature. The ground noise control is separate. |
| Shared RF available | Scales the power remaining after the spacecraft condition model. At 100% that model still applies. |
| Other users' demand | Auto follows the scheduled load. A fixed percentage requests that fraction of the reference output before limiting. At 0% the signal still shares power with forwarded noise and any explicitly simulated companion. |

**At fixed drive** compares the profile and three choices of gain for
the current path. The figures keep the same station watts, courtesy,
spacecraft condition, noise and load. **Idle noise −20 dB** assumes that
amplifying the nominal receiver noise across the whole passband would
request 1% of the shared output. **−12 dB** uses about 6.3%. **0 dB
(stress)** asks what happens if noise alone reaches the limiter. None
of these percentages reserves a share for an individual carrier.
A gain comparison can make the link weaker on a high-gain relay.

**Ideal single-user ceiling** assumes sufficient gain and excludes competing
traffic. It still charges both receivers' noise and the current output
limit. Even that ceiling can fall short. A higher ceiling does not guarantee
that the relay will supply the gain, remain linear or stay powered for a
message. Only the selected model is used to quote a rate. See the
[comparison across eight modes](../_ref/satellite/Astra-6.3/relay-envelope.md).

The simulated spacecraft choices apply to all relays in this session, each with
its own reference. They also affect the survey audio. Changing them
clears simulated observations and learned corrections while the clock
continues. They are locked during a pending transfer and inactive in
live audio. **Sim FT4** changes distant callers separately. None of these
choices increases a radio power setting.

Try Reference spacecraft conditions and vary only relay gain first.
In the 2.5 W RS-44 [broadcast test](../tests/test_satellite_transfer.cpp)
with flat 0 dBi station gains,
−10 and −6 dB gain changes leave local shortfalls of 4.50 and 0.50 dB.
At −5 dB the 6.25% reference fits but the selected receiver fails.
At 0, +7 and +10 dB the admitted words take 76.80, 20.48 and 3.072 s.
The earlier point-to-point test at −10, −6, 0 and +10 dB gave a
3.25 dB shortfall, then 30.72, 6.14 and 1.02 s. Reserving an additional
word for silence gave 3.5 dB, 92.16 s, 12.29 s and 2.05 s respectively. A shorter
RF window can admit a faster waveform. These are examples of uncertainty.
A received call does not determine which gain fits your own uplink.
The [relay study](../_ref/satellite/Astra-6.3/relay-gain.md) explains
which values have measurement support.

For AO-7 A, the historical reduced-sensitivity setting is one reason to
try −14 dB gain. Compare 0 and +14 dB spacecraft noise at that gain to
see how the location of the lost sensitivity could matter. The present
setting is unknown. Restore both changes to 0 dB after the comparison.

### Compare tuning errors

The **Relay model** subtab also has two simulation controls.

* **FT caller uplink** changes the frequency sent by other FT4
  and FT8 stations. **Mixed compensation** uses three levels of tracking.
  Compare **Fully compensated**, **Fixed ground frequency** and **Retune
  every 30 s**. A steady ground transmitter can move rapidly across the
  downlink. A scheduled burst can miss the satellite passband, the USB
  filter or the decoder. The detector sees audio without the sender setting.
* **Simulated orbit** defaults to **Standard aging**, a modest timing drift.
  **No aging** removes only this timing error. **Early pass** and **Late
  pass** put the physical LEO ahead of or behind its predicted position.
  Errors can grow to many minutes with stale elements. Both the simulated
  survey and Matrix transfer use the chosen physical trajectory. The map,
  planning and receiver continue to work from the available prediction.
  GEO is unchanged. These are stress tests with no assigned likelihood.

The midpoint residual describes a frequency error on the simulated
Matrix path. Standard aging, a local correction and displacement inside
the selected site radius can all change the error during a transmission.
The simulation follows this motion on both legs, including the sign
reversal at an inverting relay. If the error exceeds the receiver search, the signal
can go undetected. Larger errors beyond ±31.25 Hz shift the simulated
frequencies along the entire path. The receiver still uses the original
search range. A signal outside the audio capture band can disappear
altogether. Neither a good planning margin nor a visible pass guarantees
acquisition.

To compare runs, keep the same site, antenna, relay, elements and start
time. A missing pass can be a real consequence of choosing the wrong time
to listen. **Search bands** can sample outside predicted visibility. One
narrow receiver cannot cover all times and frequencies at once. The
[recording study](../_ref/satellite/Astra-6.3/passive-tuning.md) compares
the scenarios with older element sets.

### Compare spacecraft conditions

**Spacecraft** is available in Simulation. **Variable** is the default.
At a fixed site and target, compare these three settings.

| Setting | What it simulates |
|---|---|
| Reference | The nominal link budget with basic service limits, including AO-7 sunlight and mode selection and TO-108's intermittent relay. |
| Variable | Adds solar power and battery state where applicable, command windows, sharing with other users, antenna fades and thermal or supply-related frequency changes. |
| Stressed | Challenges each payload with a different combination of reduced capacity, gain change, loading, outages and frequency instability. |

Changing the setting clears the simulated observation history, including
its learned corrections. The orbital elements and current simulated time
stay in place. These choices are independent of orbital prediction age.
The modeled schedules have no control over live reception, RF POWER or
transmission. A live forecast assumes the selected service is operating.

**Pass and radio** reports the simulated relay state, sunlight, and battery
estimate for a buffered spacecraft. **Output available** and **other demand** are
percentages of the assumed full shared output. Load is background demand
before limiting. **Shared gain reduction** also accounts for the wanted
carrier and forwarded passband noise. **Relay shift** is the simulated
hardware contribution on relayed signals. A separate **Own load shift**
can appear for AO-7. Neither is an orbital correction. A shift beyond
carrier search can defeat reception even when the ten-bit airtime fits.
A power-only detection or a direct beacon can remain while the relay is off.

For example, AO-7 uses one solar-only bus for both modes. It can lose
power in eclipse. Its nominal timer switches daily during continuous
sunlight. AO-73 can have a strong telemetry signal during maintenance,
or a cold receiver that shifts relayed signals. JO-97 can relay without
working telemetry. FO-29 can shut down even in sunlight. RS-44 can fade
briefly during an excellent pass. QO-100's modeled battery can carry
the host through eclipse. Its ground-generated beacon passes through
the same translator as other signals and cannot serve as a direct
one-way Doppler reference. The TO-108 example has only two seconds of
continuous service in each seven-second cycle.

These are reproducible **what-if cases**, with no current health feed or
calibrated availability probabilities. The [spacecraft study](../_ref/satellite/Astra-6.3/spacecraft-health.md)
lists the evidence, equations, estimated parameters and test results.
Do not use a simulated success as an assurance of emergency delivery.

### Send a simulated Matrix message

Use a short text such as “Hi”, then **Run simulation**. This selects **Track
Matrix** and reserves the virtual radio. **LEO only** tries the current pass
first, then later passes. **GEO only** tries the selected relay now.
The LEO planner checks the same broadcast geometry and optional RX
area as live scheduling. Simulation then delivers the signal through
the modeled path to one receiver. The planner tries enabled modes or
just the pinned one. An excellent local pass is not required.
For a vertical antenna example, use Cedar Park,
**Default · no RX target**, **RS-44**, **IC-7100 USB** in Simulation,
**Gain (dBi) → Auto** and the default 3 dB reserve. This can exclude passes that
fit earlier flat 0 dBi tests. It runs without opening a serial port. The separate high-gain
simulation uses **Radio control → Manual**, **40 W**, **18 dB** gain and **8 dB**
reserve. Neither example prescribes an on-air power setting.

The clock advances to the chosen UTC opening and through the whole train.
**Cancel** releases a queued attempt. At the end the clock holds while
the native Matrix receiver scores the simulated capture. Replay shows
that earlier capture. The prior listening operation resumes. A forecast
alone cannot create a successful receive. If no window fits, check the
selected stations, enabled modes, predicted elements, draft length and
link settings. **Run simulation** never arms the live transmitter.

## Set up the station

1. Open **Satellite → Full Map and Coordinates**. Right-click a location,
   choose a place or enter latitude and east longitude.
   **Height m MSL** estimates the ground height
   above mean sea level. Replace it with the antenna elevation above sea
   level, including mast height. Clear it or type **Auto** to recalculate.
   Choose **Apply station** after editing. This applies the location independently of radio settings or PEP confirmation. The [offline terrain table](../_ref/satellite/Astra-6.3/terrain/README.md)
   preserves roughly one-mile detail near preset cities and selected steep
   terrain. Elsewhere the estimate can be much coarser. Mapped sea is zero.
   A [geoid correction](../_ref/satellite/Astra-6.3/geoid.md) converts the displayed
   value to the ellipsoid height stored with a station. Previously saved
   ellipsoid heights retain their meaning. For a [week of modeled JO-97 passes](../_ref/satellite/Astra-6.3/height-sensitivity.md)
   at Cedar Park, a 250 m difference changed RX by up to 0.78 Hz and TX by
   2.33 Hz. The radius uses the center height throughout. Check local relief
   separately, especially in mountains.
2. Set **Radio control → IC-7100 USB** in the shared row. Under Linux, leave the
   port blank for one connected radio or select its A interface explicitly,
   for example `/dev/ttyUSB0`. Live direct control pairs that radio with
   the input and output of the PCM2901 USB codec on the same internal hub.
   It will wait if identification fails or is ambiguous. Once identified,
   the app follows that radio's serial even if the initial port was explicit
   and Linux reassigns it to another radio. To change radios, enter the new
   port and apply the station. If the replacement uses the same explicit
   port, first clear **USB port** and select **Apply radio**, then enter
   the port again and apply. Check the resolved port before transmitting.
   **Legacy Monitor** shares this capture.
   A missing radio or an input retry leaves the monitor waiting with no
   fallback to the computer microphone. A prior capture is stopped on
   takeover. Shared key generation also uses the paired input when directly
   controlled. Console retains its own audio selection after handoff.
   On other native systems select the radio's audio device and CI-V port
   explicitly. **Radio control → Manual** leaves tuning and audio selection with you.
   Keep CI-V at address `88h`, 19,200 baud, 8N1, with firmware supporting
   commands 25/26 (for example 1.10). Disable RTS/DTR keying before connecting.
   Keep the radio in receive during setup and handoff. The tested repeater
   memory allowed temporary retuning without writing channel memory.
   On first satellite DATA connection, Data Pump validates the initial
   readback (including a possible blank memory), verifies receive, selects
   VFO mode once and reads the VFOs and split again. A populated memory
   can have a valid frequency too. It restores those VFOs on release
   and leaves VFO mode selected. It never writes a memory channel.

   A confirmed disconnect during receive can make the previous settings
   impossible to restore. On a clean receive-only reconnect the app checks
   the current dials and borrows a fresh set of settings. Check frequency,
   mode and split yourself if the warning appears. A timeout, an uncertain
   write or an unresolved keying state cannot authorize that recovery.
   Reconnection never starts a transmission.
3. During **Track Matrix**, the IC-7100 normally supplies
   [12 kHz USB IF](#automatic-matrix-reception) in receive-only mode.
   For preflight the radio restores AF and verifies both VFOs, split,
   USB drive and RF power before playback. IF readback alone cannot
   confirm a PEP measurement or enable PTT. The ordinary linear split
   and FT survey use **USB-D** FIL1, demodulated AF and open USB audio.
   The LEO linear split and linear relay FT survey request 3.6 kHz. A wider
   receive filter can preserve outer tones but cannot recover signals
   outside the hardware passband. For manual dials use the displayed RX
   and TX frequencies. The ordinary Matrix audio center is 1650 Hz for a VHF
   uplink and 1775 Hz for UHF. This keeps the extra receive search inside
   the modeled passband while preserving the RF carrier. It restores muted RX
   audio to a working level for the session. It temporarily switches off
   RIT, the noise blanker, noise reduction and both notch filters. These
   can shift or suppress the tones being measured. It checks and restores
   the borrowed settings on normal release. Split setup selects **LSB-D**
   on an inverting uplink or **USB-D** otherwise, sets **DATA MOD** to USB,
   and reads USB MOD. Zero permits reception and prevents software
   transmission. **DATA OFF MOD** for voice stays as
   configured. Retain a measured USB drive setting and check it into a
   dummy load. Split setup temporarily turns VOX off. A changed VOX,
   dial, power or audio setting can invalidate the final preflight.
   Track Matrix with automatic USB control also sets and verifies the TX
   band's RF POWER setting. Receive-only surveys leave TX power and
   modulation input alone.
   In **Pass and radio**, check **Playback** for both channels of the
   paired Linux USB codec. During split setup, compare **USB MOD** with
   the radio's calibrated input level. The controls affect different
   points along the path. Matrix reads the mixer during setup. Some
   [controlled transmissions](#transmitting-under-direct-control) can
   temporarily raise its gain. [Legacy direct playback](legacy-modem.md#live-satellite-operation)
   can temporarily raise a recognized low setting. A muted channel or a change since the last display check
   prevents starting direct satellite playback. If the level is
   unavailable, verify it separately. A missing readout cannot confirm
   automatic Linux calibration.
4. For [QO-100](#qo-100-narrowband), use a separately controlled
   microwave station. Entering oscillator frequencies for a dial
   calculation does not add a converter to the IC-7100 profile.

### QO-100 narrowband

**QO-100 requires deliberate selection.** The
[AMSAT-DL operating guidelines](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/)
require you to monitor your own downlink in full duplex throughout
transmission and keep it below beacon level. They exclude ordinary
automatic or unattended stations. The narrow humanitarian disaster
exception requires prior approval from both AMSAT-DL on behalf of the
operator and the competent national authorities.

QO-100 covers a wide, nearly stationary region. Within it, two prepared
stations can arrange a contact now. Data Pump leaves QO-100 out of Auto
rotation and disables **Schedule TX** in **GEO only**. After selecting the
target, check **In view** or **Below 5°** in the list. For live use, confirm
the other station can see QO-100 too. **Transmit** uses the next waveform
opening on the current path and never reserves a later pass. Stay at the
controls, watch your return and use **Cancel** to disarm. Live planning
checks the local station and any specified RX destination. Simulation
uses the same target when set.

For the RF path, select **Incl. microwave** and **Radio control → Manual**.
**QO-100 has no IC-7100 transmit path.** The radio profile declares no
converter. A translated dial in range cannot enable transmission on
this satellite. For a separately controlled station, verify its actual
tuning and final output yourself. GEO offers **fixed TX power only**,
starting at **100mW**. Check the complete EIRP chain before selecting
any setting. Directional gain and amplifier gain can be substantial.

To compare links without hardware, select **Simulation**, **GEO only**,
**Incl. microwave**, **QO-100 NB** and **Manual** radio control. On the
full map choose London and Amsterdam as the two stations. In **Pass and
radio**, try **QO reference → Model only**, **QO TX net dB → 12 dB** and
**QO RX dBi → 35 dBi**. Leave the uplink offset on **Auto** and apply
the radio settings. Type `Hi` and check the forecast with **Run simulation**.
Both endpoints must see the satellite and the link must support the
message. The starting power does not guarantee a fit. Cedar Park, Texas
is outside the footprint.

| QO reference | Assumed remaining frequency error | Maximum slew | Intended use |
|---|---:|---:|---|
| Model only | ±100 Hz | 0.5 Hz/s | Default simulation and map example. The list marks the range as a model. |
| Verified ±100 Hz | ±100 Hz | 0.5 Hz/s | Operator has checked both limits across the whole link. |
| Verified ±250 Hz | ±250 Hz | 1.5 Hz/s | Wider measured envelope. The planner can choose a slower waveform. |
| Unverified | Unknown | Unknown | Passive survey or comparison. No qualified Matrix fit or ring. |

**Before live use**, measure the combined residual and rate after all
frequency corrections over at least the expected train duration. Include
both stations, IF radios, converters, LNB and relay. Entered LOs determine
dial translation only. Data Pump cannot verify the declaration or lock
an LNB automatically. The preview never qualifies a live transmission.

- Both QO gain controls default to **Same**, following **Gain (dBi)** on
  the shared radio bar. For QO-100 the bar's **Auto** means 0 dBi with
  no LEO station loss. If a path differs, set its total effective gain.
  Each override replaces the bar value for that path. Do not add the
  antenna gain twice. **QO TX net dB** converts the radio's PEP to microwave
  EIRP. Include converter and amplifier gain, feeder loss and dish gain.
  The estimate does not enforce an EIRP ceiling. **QO RX dBi** is the receiving antenna gain
  toward the spacecraft after losses. Measure your own chain before
  relying on the forecast. The example assumes a directional station.
- Enter effective low-side RX and TX LOs in Hz and click **Apply radio**.
  For example, 10345000000 and 2256000000 translate the default downlink
  and uplink to 144.600 and 144.100 MHz respectively, before subtracting
  the USB audio center and applying Doppler. A 9.75 GHz LNB by itself
  gives a 739.6 MHz receive IF. These are frequency examples for
  independent equipment.
- The [operator's band plan](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/)
  requires simultaneous monitoring of your own downlink. A split IC-7100
  alone cannot provide this. Arrange an independent receive path. Keep
  the return below beacon level and reduce drive immediately on
  a LEILA warning. Auto centers Matrix at 2400.100 MHz up and 10489.600 MHz
  down in the 2.7 kHz digital segment. Check actual occupied bandwidth,
  local authorization and the current plan, especially with a custom offset.
  For a fitted Matrix profile the panel estimates the DATA span from
  the outer tone positions, hopping, a spectral allowance and TX trim.
  It checks the 500 Hz digital and 2700 Hz digital or mixed segments.
  An edge warning calls for another channel or a narrower allocation.
  Verify the actual emission and any converter offsets independently.

See [QO-100 assumptions and checks](../_ref/satellite/Astra-6.3/qo100-matrix.md)
for the measurements behind the model and the limits of this example.

### Set a reception area

For LEO, **Transmit**, **Schedule TX** and **Run simulation** choose the
train first, then check the selected listener. Leave **Other** clear to
broadcast without requiring any particular receiving site.

Check the **Broadcast** line in **Pass and radio**. At each sample
Matrix uses the predicted uplink from **Self** and a representative
downlink. It tries the following references in order on each local pass.

1. **50% area reference** models a receiver on the circle enclosing half
   the ground area where the satellite is at least 5° above the horizon.
2. **Reduced coverage** tries **25%**, **12.5%** and **6.25%** of that
   same visible area. Matrix tries the available waveform calendars at
   each area before considering a smaller one.
3. **Self return fallback** uses the downlink geometry at the transmitting
   station. The selected peer gain and indoor loss still apply. There
   is no area estimate for this fallback.

Each percentage describes an instantaneous engineering target. The
circle moves with the satellite, so a 50% estimate cannot establish
that half the receivers can hear the whole message. The area estimate
is independent of both the **Auto · 50%** DATA duration target and the
map's equal-station RF ring.

**Other** filters the result. For example, if a broadcast runs from
01:32 to 01:40 UTC and the listener loses the satellite at 01:39, the
scheduler skips that pass even if an earlier opening could have reached
the listener. A failed receiver check cannot trigger a smaller area or
the Self fallback. If a correction expires during a pass, an approved
transmission must stay within one valid prediction. A receiver veto
also excludes the adjacent segment of that same pass. An eligible
listener leaves the opening, waveform, power curve and duration
unchanged. **High** and local listening still follow
your station. [QO-100](#qo-100-narrowband) keeps its direct, attended
check of the current path.

1. In **Full Map and Coordinates**, choose **Downlink (Other)**, then left-click the center
   of the intended service area. The next left click resumes normal
   satellite selection. Right-click still sets your transmitting station.
2. Alternatively, choose a city in **Downlink (Other)**. For a precise
   location, enter latitude and longitude in degrees on the full map,
   then choose **Apply RX**.
   South and west are negative.
3. Leave **RX point** for one location or choose an **RX radius** in
   miles. For example, select **Austin TX** and **RX radius 50 mi** to
   check receivers across that circle. Check the target in **Pass and
   radio**. Select **Default · no RX target** to clear it.

The target stays selected across Live and Simulation for this session.
Finish a map pick or apply pending coordinates before scheduling. Cancel a
queued transmission before moving the target. The receiver circle stays
independent of **Uplink (Self) radius**, which describes uncertainty about your
own location. Very small circles can be smaller than a map pixel.

Check **Other · min margin** in **Pass and radio** for the selected point
or disk. The entire area must clear 5° and meet the modeled link
requirement, including the selected reserve and any explicit **Shared
C/N₀**. The check covers acquisition, gaps between bursts and any live
launch allowance. The outer edge can fall short even when the center
has a good path. With a vertical receiving antenna, the planner also
checks the highest plausible elevation in the disk. This allows for a
nearby receiver in a zenith null as well as a distant one near the horizon.

For LEO, **Peer RX gain → Same** follows **Gain (dBi)** on the radio
bar, including its **Auto** setting. Select **Auto · vertical** to
model a vertical at the receiver independently of the uplink antenna.
For example, a sender with a 6 dBi tracking antenna can keep that
uplink gain and choose **Auto · vertical** for an unknown listener.
Each end uses its own [antenna model](#antenna-gain-and-station-loss).
For an area, use a value appropriate to its least favorable receivers.
Gain and indoor loss apply to both the broadcast budget and the separate
receiver check. These equipment assumptions can change the plan. Local
listening, uplink drive and equal-station map rings retain your own gain.
For a stress test, compare 0 and −18 dBi at the receiving end. Both
settings include the same vertical losses. The 18 dB difference is a
sensitivity test. It cannot establish the antenna gain at that station.

For an indoor destination, open **Pass and radio** and set **Peer indoor loss**
(default 0 dB, up to 70 dB). Compare 10, 20 and 40 dB, keeping the
requested **Margin** as additional reserve. Avoid charging the same
loss in **Peer RX gain**. This subtracts signal on the receive leg only.
It leaves the noise setting, local tracking and equal-station map rings
alone. A building can change the local noise too. Check that separately.
The app cannot establish the attenuation inside a particular room.
Even 40 dB may be optimistic behind foil or coated glass. See the
[building entry examples](../_ref/satellite/Astra-6.3/one-way-link-margin.md#an-indoor-receiver).

The [area calculation](../_ref/satellite/Astra-6.3/reception-area.md)
assumes comparable receivers, the selected noise environment and local
Doppler correction at each receiver. Simulation plays through one receiver
at the center after checking the whole area. Forecasts sample the pass in
time. Terrain blockage, local interference, antenna patterns, tracking
errors and actual relay availability can still prevent reception.

### Schedule a live message for a future pass

These steps apply to **LEO only**. For a current geostationary contact,
see [QO-100 narrowband](#qo-100-narrowband).

1. Confirm the station, enabled relays, antenna, power, courtesy and access
   conditions. Choose **Live audio** or **Live duplex audio**. Leave the
   radio on **IC-7100 USB** and PTT on **Auto** for automatic tuning and
   message keying. Choose one relay or leave the target on **Auto**.
   To save timing and meter samples for a public message, check
   [**Log TX**](#log-a-scheduled-transmission) now.
2. Prepare text or an attachment and click **Transmit** once. From **Listen
   only** this selects **Track Matrix** for the message. You can also select
   **Track Matrix** yourself first. Data Pump tries the current pass and
   queues a later window if necessary. **The radio can key later without
   another click.** Check the plan above **Transmit** and the latest
   finish in **Pass and radio**. **Cancel** disarms the request. If no pass
   fits, the message stays in the editor and nothing is armed.
3. Keep the application running and the station supervised. You can
   [observe from Legacy](#work-on-the-satellite-tab) without disarming.
   The scheduled relay and power selection stay reserved. The actual
   Auto setting can vary with elevation. Before the final
   30 seconds of preparation, the radio can still receive a Matrix message
   or survey other passes. Matrix continues updating Auto courtesy.
   With radio calibration enabled, check the PEP confirmation for that
   specific setting. While queued, **Apply + PEP** can confirm the existing
   measured reference at the verified setting. Cancel first to edit it.
4. On a physical half-duplex station, capture can stop up to ten seconds
   before the opening for unkeyed playback preparation. At the opening
   the application rechecks the plan before it permits keying.
   With Manual PTT under direct control, press only at the radio prompt.
   With **Radio control → Manual**, the application only schedules playback on the
   selected audio output. You supply tuning, split, power and keying.
   Check the playback result and return to RX. A completed playback cannot
   establish delivery.

The line above the send controls shows **Live TX scheduled**, the relay,
station-local start date, time and zone, countdown, duration and estimated
end. The duration covers the composed text or file, acquisition repeats,
and gaps between bursts. The **10b** estimate in the list is only a
one-word comparison. The start is the planned opening. For the TO-108
short-page grid, **first DATA** and estimated end include the 12.288 s
to the next opening after preparation starts. Manual keying can move
playback later within the **finish by** limit.
The plan is separate from actual playback progress and keying status.
**Sim TX** follows the simulation clock, in simulated seconds, even while
you preview another time on the map. **No TX scheduled** means there is no
message reservation.

While a reservation is armed, **Scheduled message** replaces the editor
with a grey, read-only view. Scroll to check the text or check the
attachment name and byte count. It remains visible during playback.
Successful live playback clears the sent draft. A later radio release
fault still requires attention. Only the remote operator can confirm
reception. Cancellation during playback, a failed launch or a simulation
leaves the draft available for editing.

Use **Clear received** before comparing configurations. It removes map
spots in both modems, including the history available when you move the
simulation time slider. It keeps your site, passive prediction corrections,
satellite evidence and scheduled message. Fresh reports can mark the same
grid again.

The queue holds **one message in memory**. It freezes the composed words,
key, relay, waveform, repetitions and quiet interval. **Cancel**,
**Cancel Matrix TX**, releasing Matrix tuning, replacing the key or
closing Data Pump disarms it. There is no background service, restart
recovery or automatic retry.
After an interruption, check for possible partial transmission before
scheduling again. If Data Pump selected tracking for you, the previous
operation resumes after the attempt or cancellation. If you started in
**Track Matrix**, it stays selected.

If you prefer time to prepare, select **Track Matrix** and use **Schedule
TX** beside the destination and radius above the map. This allows at
least 30 seconds and looks for a window near
the peak of a fitting pass. Both actions search the cached seven-day forecast
for the earliest finishing fit among eligible enabled relays. A selected
[RX destination](#set-a-reception-area) can exclude a local pass. The
actual equipment and relay availability are unknown.
The forecast checks the message plus a launch allowance of 15 seconds,
at least 25 seconds for automatic SO-50 activation, or 60 seconds for
manual PTT on the controlled radio. This includes time
for UTC alignment and the 45-second manual keying prompt. The allowance
is part of the checked path and courtesy interval.

An IC-7100 still being discovered has up to ten seconds after the click
to pair its serial port with its USB audio device. Once paired, the request
is bound to that device. The first dispatch requires recent polling within
five seconds of the opening. A slow capture handoff can use the remaining
allowance. Missed openings, changed USB pairing, invalid tracking or an
unconfirmed required PEP reference cancel the attempt. The audio worker checks timing before
keying, after readiness and at the actual UTC opening. The whole train,
including acquisition and its internal gaps, must still fit.

**CI-V acknowledged** means the radio accepted a tuning update. To check
an actual launch, look for playback progress and the radio's TX indicator.
If **Preparing TX** persists, check the named step. A timeout can identify
receiver shutdown, duplex capture, the quiet interval, Matrix channel and
power, PEP confirmation, or the IC-7100 split, RF power and USB MOD.
The latest possible start is **finish by** minus the entire train duration.
Increasing power cannot fix a preparation timeout.

During [continuous Doppler tracking](../_ref/satellite/Astra-6.3/rs44-matrix-launch.md),
Matrix can begin the audio handoff while a small frequency change is in
progress on a recently acknowledged split. Before playback can key the
radio, Data Pump still verifies the latest requested dials, sideband, power
and USB modulation. A changed power setting must be acknowledged first.
The handoff neither extends the launch window nor retries a cancelled send.

Satellite uses the planned UTC waveform and assigns the available
message power to DATA. A guarded Console tone pool, separate carrier,
auxiliary message, Helper and cover power stay on the Console. Leaving
tracking restores the borrowed Console settings.

### Transmitting under direct control

With **Live audio**, **Track Matrix** and **IC-7100 USB**, check the split,
antenna, selected path, duty setting, station authorization and actual output
before initiating any transmission. **Auto** is the default PTT setting.
It uses CI-V for live messages and requires manual PTT for **Transmit noise**.
Choose **Manual** to operate PTT yourself for all transmissions. Wait for the
manual PTT prompt in **Pass and radio**, press within 45 seconds, hold through
playback and release promptly when asked. **CI-V** also permits automatic
keying for noise. Leaving controlled tracking resets explicit **CI-V** to
**Auto**. An explicit **Manual** choice persists across operation changes.
**Radio control → Manual** leaves PTT and the entire radio with the operator. Listening
and simulation never key the radio.

The playback worker opens the selected output first. Direct control checks
the radio in RX, verifies the split and power, and waits for TX readback
before delivering audio. UTC waveform scheduling follows that check. A
missed opening can delay or abort the transmission. The worker checks
control on each audio block. Return to RX is requested on drain, cancellation,
loss of control or a three-second playback stall. Releasing Matrix tuning stops a
directly controlled transmission. These are software safeguards. An in-flight
serial transaction and cleanup can take additional time. A disconnected
radio or a held physical PTT can prevent release. **Monitor the radio and
be ready to stop TX independently.** A successful playback does not
establish an RF level, linear operation, relay reception or delivery.

Where available, raw PO and ALC peaks, peak SWR and minimum Vd
(supply voltage indication) are sparse CI-V samples. Each
**n** counts successful readings of that meter for this transmission.
Tuning takes priority, so a short burst may have very few samples.
Missing readings do not count as zero. A zero PO
reading at low drive can accompany nonzero ALC. Neither is a calibrated
power measurement. SWR and Vd use only time left in the same 100 ms
meter budget after PO and ALC. All readings are for the operator alone.
Their values and availability never select a pass, limit drive, change
RF power, inhibit PTT or stop playback. The separate PTT check detects
an actual return to receive.
See the [attended test and mixer readings](../_ref/satellite/Astra-6.3/ic7100-field-log.md).

**Check USB drive independently of RF POWER.** A full RF command can
coexist with nearly silent audio. On native Linux, Auto prepares the
paired IC-7100 playback control separately from the elevation curve.
This applies to scheduled and immediate Matrix playback, including
supported noise operation, at every Auto scale. It also applies to
Legacy data, tracked Recovery probes and the paired satellite split
lent to Fast or Matrix. Borrowed audio leaves PTT with the operator.
Tuning, watching a map and receiving never request a drive change.

| Exciter and input | Paired playback reference |
| --- | --- |
| Linear USB-D or LSB-D, USB MOD 44/255 | **−8 dB**, including AO-73, lower elevation-curve settings and SO-131 |
| FM-D, USB MOD 44/255 | **−12 dB** for deviation, including Tunnel packets and probes |
| USB MOD 1–43 | **−12 dB** fallback with unverified drive |
| Muted, unrecognized or higher USB MOD | No automatic increase. Verify the chain. Mute inhibits software keying. |

Use **TX Volume 100%** for the reference waveform. A lower positive
volume still attenuates it. At 50%, digital amplitude is halved.
Courtesy and any waveform-specific limits still apply. A boost above
100% or calibrated operation keeps its own audio chain. Fixed PEP
selections retain their previous policies. The application leaves USB MOD
unchanged. A recognized stereo codec must have matched, enabled channels
at or above −30 dB with the expected 1 dB steps. A higher mixer setting
stays in place. The app verifies the paired device and playback again
before software keying. It restores its change on the original device
when the playback owner releases it and preserves later operator edits.
Check the mixer after a disconnect or restoration warning.

The adjustment from −23 to −8 dB adds 15 dB of audio drive. The
[paired 70 cm readings](../_ref/satellite/Astra-6.3/measurements/ic7100-drive-20261227/README.md)
and [AO-73 Auto trial](../_ref/satellite/Astra-6.3/measurements/ao73-sonate2-20261229/README.md)
support the linear reference across the curve on this station.
Extending that reference to other linear waveforms is an engineering
choice. Crest factor, ALC, antenna loading and radio protection can
change actual power. Measure power into a load to establish a wattage
floor. No raw meter value drives an automatic gain increase.

Before keying, **Auto drive** in **Pass and radio** shows TX volume
and the proposed PCM setting or why the mixer will stay unchanged.
With a valid zero peak the monitor reports **No PO indicated yet**.
An unavailable reading does not trigger this warning. Check audio
routing and drive if PO remains at zero during DATA.

After release, **Last TX** in **Pass and radio** retains the opening
nominal setting, RF POWER and USB MOD readbacks, playback level and
reference, and available raw PO, ALC, SWR and Vd observations. Unavailable
readings are marked. A preflight without observed keying is identified
separately. Check the paired codec before arming.

For a field test, enable [**Log TX**](#log-a-scheduled-transmission)
before arming if you need the meter timeline. After the pass, capture
the entire scrollable **Pass and radio** pane before closing the window
or starting another transmission. The [2 January example](../_ref/satellites/RS-44/20270102-0150/station/closeout/README.md)
retained the opening setting and peaks after the radio disappeared.
The earlier [mixer restoration reading](../_ref/satellites/RS-44/20270102-0150/station/README.md#clock-and-audio)
was no longer on screen. Keep independent downlink recordings for a
simplex station. Playback completion alone cannot confirm delivery.

On 31 December 2026 at Cedar Park, the normal GUI
confirmed CI-V PTT and started playback with both PCM channels at
−23 dB. The operator saw almost no Po. Raising both to −12 dB during
the supervised transmission brought the indication to about 40% and
then above 50% as the Auto power target also rose. This observation
does not calibrate another station or establish the actual watts.
With the earlier UHF Matrix Auto rounding, the expected setting on this
pass rose from 57% (19.95 W nominal) near 20° to 71% (24.85 W nominal)
at the 49° peak and fell again. A 100% courtesy envelope does not
change that curve. The [FUNcube team's operating guidance](https://funcube.org.uk/overview/)
specifies a maximum uplink of 5 W into a 7 dBi antenna.

The [Icom manual, pp. 3-22–3-23](https://icomuk.co.uk/files/icom/pdf/productmanual/ic-7100_eng_paper_0.pdf#page=54)
describes Po as relative RF output and explains how ALC can limit it.
The [IC-7100 meter table](https://www.manualowl.com/m/Icom/IC-7100/Manual/366347?page=361)
maps raw Po 143 to 50% and 213 to 100%. The RF POWER control uses a
different scale. [A nearby 435.425 MHz FM check](../_ref/satellite/Astra-6.3/measurements/ic7100-drive-20261227/FM-summary.csv)
gave raw Po 212–214 at the maximum setting. An SSB data waveform can
give a different reading.

The [SO-50 field transmission](../_ref/satellites/SO-50/20261229-1807/README.md#observed-radio-operation)
used the −12 dB FM-D reference. The [SO-131 trial C record](../_ref/satellites/SO-131/20261229-1652/field/README.md)
used −8 dB on a linear USB-D exciter with a higher digital peak. Select
the reference by the actual uplink modulation. An FM relay can use a
linear exciter.

<a id="peak-limited-ic-7100-playback"></a>

**Adaptive playback.** Satellite and Console use the same
[keyed transitions](matrix-modem.md#tone-transitions-and-occupied-spectrum)
on every coded grid. The planner charges the modeled projection loss
before checking the reserve, including on a marginal pass. Neither a
receiver setting nor the transmitter's mixer, ramp, meter or selected
volume switches the pulse at launch. No radio currently has an
exception. The earlier IC-7100 test found higher median PO and lower
ALC for smoother frequency changes. It used the previous common-phase
waveform. The [new filter trials](validation.md#matrix-transmit-energy)
show the benefit depends on audio placement. The planner assumes no
extra RF power.

JO-97 has no assumed regular interruption. With a positive gap set for
JO-97, Auto budgets for a restart anywhere within the carrier search.
It requires the full search width to carry acquisition, since either
half alone may be too short to detect in a local frequency window.
This can cost additional copies or a slower plan. Gaps representing
only an amplitude fade retain the ordinary window comparison. A return
outside the declared search still requires retuning.

**TX Doppler** reports how a scheduled, uncalibrated, CI-V keyed
LEO message places its tones. The split dial compensates a change
in TX audio center, leaving the agreed satellite channel and RX center
unchanged. For coded MFSK that fits within a 400–2600 Hz audio
interval throughout the reservation, including late starts, Data Pump
can hold the split and follow Doppler continuously in playback.
Otherwise the radio follows Doppler in steps. During keyed playback
the inactive RX dial can stay still to reduce serial work. The
[JO-97 analysis](../_ref/satellite/Astra-6.3/jo97-matrix-launch.md#what-changed-after-the-pass)
explains the filter assumption and remaining timing error. These
adjustments leave calibrated, manual and Console playback alone.

### Linux IC-7100 USB access

Start Data Pump as your regular desktop user. When a live connection to
the IC-7100 A port is denied, Data Pump requests read/write access for
your account and retries the open. It includes an inaccessible B port
only when the radio serial and USB hub match A. It never sends CI-V on B.
If USB reconnection creates new device nodes, Data Pump can request
access again on the next connection. No background script is needed.

The first attempt uses `sudo -n`. If it needs authorization, look for a
system dialog for `/usr/bin/setfacl`. Approve it through your desktop
agent. After declining or letting the dialog expire, restart Data Pump
to try again. Automatic setup needs Linux ACL support, `setfacl` (the
`acl` package), and either authorized noninteractive sudo or `pkexec`
with a desktop authentication agent. If the launcher sets `no_new_privs`,
use a normal desktop launch or have an administrator provision access.
See [offline startup and local permissions](security.md#offline-native-operation).

To check a connected radio, release other controllers, disable RTS/DTR
keying and leave the radio in receive at CI-V address 88h and 19,200 baud.
Run the following from the build directory, without sudo.

```sh
./datapump-gui --check-ic7100
```

With several radios, append the desired A port, such as `/dev/ttyUSB0`.
The check discovers paired USB audio, reports serial access before and
after the normal open, queries RX status once and closes. It sends no
tuning or PTT command. A serial driver may change control lines on open.
If access succeeds but the query times out, check the radio power,
address and baud rate.

For access after reconnection, the optional [Linux setup tool](../tools/ic7100_usb_access.py)
can install a [udev rule](https://www.freedesktop.org/software/systemd/man/latest/udev.html)
for this radio and account. With the radio connected, run the preview from
the source tree as the intended user. Substitute the current A port.

```sh
python3 tools/ic7100_usb_access.py --dry-run /dev/ttyUSB0
python3 tools/ic7100_usb_access.py --install /dev/ttyUSB0
```

Review the printed rule before running the second command. It uses
`sudo -n` for exclusive file creation with GNU `dd` and a udev rules reload.
It leaves existing rules and sudo policy unchanged. On the next connection,
`setfacl` grants the invoking numeric UID read/write access to the matching
IC-7100 A serial port, even if its device number changes. This applies to
all processes running as that UID. To revoke persistent access, have an
administrator remove only the printed file, reload the rules and reconnect
the idle radio. Remove the rule before reassigning the UID.

### Antenna gain and station loss

For LEO, **Gain (dBi)** and **TX power** both default to **Auto**.
**Margin** starts at **3 dB**. Check **Vertical** in **Pass and
radio** to see which legs use the model. **Station loss** shows the
TX and RX penalties already included in the displayed budget.

Matrix and Satellite Tunnel classify each ground antenna by its
declared gain before losses. **Auto** and **0 dBi** give the same
forecast. Use the gain that describes the station.

| Gain setting | Scheduled LEO forecast |
|---|---|
| Auto, negative values and all values through **5 dBi** | Installed vertical. Keep the selected broadside gain and subtract 3 dB for installation plus 0–12 dB for the overhead null. |
| **Above 5 dBi** | Tracking directional antenna. Use net gain toward the spacecraft including feed loss. No vertical or installation allowance applies. |

For a vertical at elevation E the station loss in dB is
`3 − 10 log₁₀(max(10^(-1.2), cos²(E)))`. Each leg uses its own
elevation. Loss is about 3 dB near the horizon, 9 dB at 60° and 15 dB
overhead. At 60°, a 5 dBi vertical therefore contributes about −4 dBi
and a −3 dBi vertical about −12 dBi. Older flat 0 dBi comparisons
remain analytical test cases. Entering zero in the GUI models a vertical.

The [two-leg budget](../_ref/satellite/Astra-6.3/transponder-budget.md)
also includes free-space loss, 3 dB for polarization on each leg and
a low-elevation allowance of up to 6 dB per leg. The selected **Margin**
is additional to those losses, station loss and any receiver building
loss. Count each loss once. The antenna setting changes the forecast
independently of the radio's power setting.

On a linear relay, uplink loss can also reduce the power available on
the downlink. An FM repeater needs uplink capture and sufficient
downlink signal separately. The same planning assumptions apply on
virtual radios. A virtual radio transmits and listens at **Self**.
Selecting **Other** cannot move it. The [virtual channel](virtual-transceiver.md#what-the-propagation-model-covers)
uses each radio's own antenna and the simulated spacecraft conditions.
It can lose a scheduled word. The
[RS-44 recordings](#rs-44-near-zenith-pass-at-cedar-park) illustrate
the uncertainty in these assumptions. [QO-100](#qo-100-narrowband)
retains its separate station budget.

### Word energy and reserve

For ordinary scheduled LEO coded MFSK, **Margin** sets the extra
headroom required on **each DATA word**. The planner integrates the
two-leg C/N₀ in linear units during each transmitted tone. It gathers
the actual interleaved placements of each word, including the balanced
groups at the end of a long message. It checks every permitted UTC
start inside the launch allowance. No energy comes from setup time,
closing silence or other words.

Auto allows the modeled interruption to erase the strongest placements
and discounts energy concentrated in too few of the remaining tones.
The modem already prices the number of missed placements. The
[calculation](../_ref/satellites/20270101-matrix-admission/README.md#calculating-the-word-margin)
charges that loss once. **Weakest sample** identifies the instantaneous
low point for diagnosis. A short dip can be tolerable. The
[controlled AO-73 replays](../_ref/satellites/20270101-matrix-admission/fades.md)
also show how two words with equal total energy can decode differently.
Visibility, FM capture, usable pass time, relay constraints and an
explicit **Shared C/N₀** floor still apply throughout the reservation.

In a [Cedar Park comparison](../_ref/satellites/20270101-matrix-admission/README.md),
the planner admitted 31 of 110 one-word opportunities at 13 dB,
69 at 8 dB and 78 at 6 dB, with **Other** unset. The earlier minimum
sample calculation admitted 14, 58 and 74 respectively. A point receiver
at Loveland retained 7, 21 and 23 of the new bookings. **Other** can
exclude the chosen broadcast. It cannot move or reshape it.

The **3 dB** Matrix satellite default asks for about twice the
modeled threshold power after the station losses. Select **13 dB**
for a more conservative requirement of about twenty times the threshold.
Neither value predicts a success rate. The [five-relay comparison](../_ref/satellites/20270101-matrix-admission/README.md#checks-against-field-experiments)
includes recoveries with less than 6 dB of modeled headroom and misses
despite apparently adequate energy.

### Choosing TX power

**TX power** specifies peak envelope power (PEP) at the station. For
linear low Earth orbit (LEO) satellites, **Auto** reads the spacecraft's
elevation **at the transmitter** and the physical uplink band. Matrix and
Legacy share these [base settings](../include/datapump/satellite/uplink.hpp).

| Local elevation | UHF PEP | VHF PEP |
|---|---:|---:|
| −5° to below 10° | 35 W | 50 W |
| 10° to below 15° | 25 W | 35 W |
| 15° to below 30° | 20 W | 30 W |
| 30° to below 60° | 25 W | 35 W |
| 60° through 90° | 35 W | 50 W |

**Each transition spans 5° and is linear in watts.** Use the table outside
the intervals below. Follow the same curve in reverse on descent.

| Boundary | Matrix ramps on the higher-power side | Legacy ramps on the lower-power side |
|---|---|---|
| 10° | 5°–10° | 10°–15° |
| 15° | 10°–15° | 15°–20° |
| 30° | 30°–35° | 25°–30° |
| 60° | 60°–65° | 55°–60° |

For example, at 12.5° Matrix requests 22.5 W UHF and Legacy requests
30 W UHF. Interleaving lets Matrix spread some lost energy across a
message. A gap in unbroken radiotelegraphy can lose characters, so Legacy
retains the higher setting for more of the pass. The curve extends to
−5° for tracking. Matrix still requires at least 5° at each end
and sufficient reserve for the whole train.
A low pass may never reach the lower-power part of the curve.

**FM, digipeater and Tunnel** Auto requests 50 W at every elevation.
This includes ISS FM, SO-50, SO-131, SONATE-2 and ISS ARISS. **GEO**
uses only fixed power with a 100 mW default. Switching orbit restores
each orbit's previous power choice. See [QO-100](#qo-100-narrowband).

All satellite pages use the [same power menu](../src/gui/satellite_power.hpp).
**Auto 400%, 200%, 150%, 125%, 75% and 50%** multiply the Auto watts,
including the 50 W setting for FM and Tunnel. Use these only after
checking the losses or calibration they are meant to correct. Every
numeric selection from **1.5kW** down to **1uW** requests that fixed
power, including **40W**. For example, Auto 75% of 20 W requests 15 W.
The 75% applies to *power*, independently of the signal's
[average power courtesy](#average-power-courtesy).

Neither slant range, predicted relay demand, antenna gain, receiver
noise nor courtesy rescales these PEP values. Those factors still matter
to the forecast, waveform, choice of pass and actual return. The old
[demand targets](../_ref/satellite/Astra-6.3/automatic-demand.md) are
historical. A failed fit cannot promote the request to a higher target.

**Warning — check the antenna and the spacecraft's limits.** This profile
assumes roughly **−3 dBi net gain** toward a LEO satellite and a vertical
with a moderate zenith null. The station operator estimated that some
test paths could be nearer −6 dBi. Neither figure is a measured upper
bound. **Gain (dBi) → Auto** estimates link loss. It does not protect
the satellite. A finite ground plane can form a strong
lobe just above the trees. Tilt, reflections, a collinear antenna or a
directional array can weaken or move the overhead null. Near culmination
a short path and a filled null can combine with the highest power setting.
Use a characterized antenna with a null or reduce power to account for
the highest plausible gain, including any amplifier and feed losses.

For **AO-73**, [FUNcube specifies 5 W into a 7 dBi antenna](https://funcube.org.uk/space-segment/rf-board/),
about 25.1 W EIRP. At an actual 35 W, **−1.5 dBi or less** in that
direction gives about 24.8 W EIRP or less, with almost no allowance for
measurement error. Allow additional margin and check the operator's
current guidance. This calculation compares EIRP only. Data Pump cannot
measure antenna gain, apply the operator's limits for you or guarantee
that a given PEP is harmless.

The [AO-73 elevation study](../_ref/satellite/Astra-6.3/auto-tx-elevation.md)
compares an earlier stepped proposal with a constant 35 W. Reducing 35 W
to 20 W gives up 2.43 dB of uplink budget on a linear path. Neither
policy repairs a deep null. A weak downlink can also coincide with a
strong uplink. Monitor the return and other callers. Sustained FSK near
PEP can demand much more average power than SSB voice at the same PEP.
A high-gain station or a low pass can keep other signals attenuated for
a substantial part of the contact. Review new relays individually.

**A pass can fit at fixed power and miss at Auto.** In the earlier
[TO-108 page test](../tests/test_satellite_interruptions.cpp), the
transmitter near Cedar Park and the receiver near Fort Worth both had
flat 0 dBi test gains. The single 10-bit page plus 15 s of launch allowance crossed
the 65°–60° ramp on descent. With a 13 dB reserve and a 45 s minimum
per word, Auto power needed an estimated **1.75 dB of additional receive
sensitivity** to fit. With **Pass use → Auto** the deficit was 0.75 dB.
Fixed 35 W and Auto 150% then gave the same viable window because both
reached the IC-7100 ceiling on that segment.
This simulated deficit belongs to that point-to-point example. Recheck
the broadcast budget for the current pass.

**Choosing an opening.** The planner checks radio steps, UTC alignment
and launch slack on the [broadcast path](#set-a-reception-area).
**Transmit now** gives priority to a usable UTC opening in a current
pass. The listener's own peak can be minutes away and has no effect on
the selected opening.

Read **Planned RF**, **Min relay demand**, **min carrier** and **min RX
margin** together. These are separate estimates over the reserved window.
The opening RF setting can differ from later Auto settings. The weakest
modeled demand and weakest received signal may occur at different times.
**Extra RX loss after reserve** is the instantaneous minimum headroom
at the modeled broadcast receiver after building loss, margin and any
shared level. It accounts for noise at both receivers. A negative value
identifies a weak instant even when the integrated word clears the reserve.
For example, 10 dB of entered building loss and 2 dB extra means the
model could accommodate about 12 dB total under those same assumptions.
Neither a building survey nor a guarantee of reception is implied.
**Required carrier** shows the largest estimated relay carrier EIRP
needed at the modeled spacecraft input. **TX loss room** estimates
how far the ground signal can fall below plan at fixed effective relay
gain before losing the reserve or shared level. Less drive weakens
both legs. Treat this and extra RX loss as separate tests. Spending
both allowances at once can leave too little margin.
Check gain, audio drive, feed losses, RF output and tuning before attributing
a weak result to the satellite. For an agreed **Shared C/N₀**, the plan
must still supply that level on the broadcast path and at any selected
destination with the selected indoor loss. If it cannot, select a more
robust common profile or a better path.

**A failed fit is a forecast.** The planner can compare complete candidate
windows in the current pass before the first emission. There is no need
to wait for a pass to end or for an on-air failure. It sends no probe,
waits for no acknowledgment and never retries or raises power in response
to silence. See the [preflight calculation](../_ref/satellite/Astra-6.3/one-way-link-margin.md#decision-before-a-single-emission).

**Radio control → Manual** leaves RF output to you. Auto still models
the selected curve. Choose a numeric setting if the station will run
at constant power. Measure its actual output. Matrix Console keeps its
own fixed power and unit when you release satellite tuning.

**IC-7100 USB** caps requests at the nominal band limit. Auto uses
the lowest whole percentage step that reaches the target. A fixed
wattage uses the highest step within its ceiling. The [IC-7100 ratings](https://www.icomjapan.com/lineup/products/131/?open=4)
are 50 W on 144 MHz and 35 W on 430/440 MHz. On UHF, Auto
20 W commands 58% (20.30 W nominal) and Auto 25 W commands 72%
(25.20 W). Fixed 20 W commands 57% (19.95 W). A 40 W UHF request
saturates at 100%.
On extended dials the [scale is an estimate](../_ref/satellite/Astra-6.3/ic7100-power.md#extended-dials).

**Below the first step the radio still receives 1%.** A smaller numeric
value declares the output you expect after station attenuation. For
example, **2mW** on 2 m uses 2 mW in the estimate but still commands 1%,
nominally 500 mW in this model. At 70 cm the modeled first step is 350 mW.
Actual RF power can differ greatly. Verify attenuation and power into a
load. Avoid charging the same loss again in antenna gain.

In **Pass and radio**, **Est. relay demand** gives the public reference
for mean and peak demand using nominal relay gain and the planned radio
setting. For a linear LEO relay, **Modeled demand** includes the uplink
station loss and shows the signal's share of nominal output before
limiting. Neither measures the satellite's remaining headroom.

Read **Sat RX** and **Sat S/N** for the signal
reaching the satellite. The estimated gain translates that input into
**Carrier**, the EIRP of this signal alone. The shared rating is for
all users. **Ground RX** includes the separate downlink loss. **Net RF
loss** includes the relay gain. **Combined** accounts for noise at both
receivers. The wanted signal can grow past the former 1% comparison
when there is room. When the sum of demands exceeds available power,
the model reduces gain for everyone. Spare capacity does not increase
a weak signal automatically. Excessive drive can interfere with other
users. Most of the catalog lacks measured input-to-output curves.
For example, the [RS-44 comparison](../_ref/satellite/Astra-6.3/automatic-demand.md)
at about 2,135 km puts 50 W into a flat 0 dBi reference at 5.85% nominal demand. With
13 dB more gain the same signal requests about 117% before limiting.

**For live direct control**, including **Transmit noise**, choose
**Track Matrix**, apply the USB port and wait for confirmed split and
power. A fresh readback precedes playback. Linear LEO Auto can step RF
POWER during a keyed transmission as the elevation changes. Fixed
selections and flat FM power do not ramp. On release the controller
attempts to restore the previous settings when safe. Check dials, split
and power after an interrupted handoff. [CI-V readback](../_ref/satellite/Astra-6.3/ic7100-power.md)
confirms a setting only. Check actual output with a meter.

With **Radio calibration** enabled for live automatic tracking, first
verify the indicated setting, measure the PEP reference at that setting
and enter it on Transmission. Use **Apply + PEP** on Satellite to confirm
it. Changing the USB or audio device, band, mode, power setting, gain,
USB MOD, reported playback level, limit or measured reference requires
a matching confirmation. Doppler changes within the band preserve the
confirmation. With Auto, preflight confirms the opening setting only.
Later steps during a train have CI-V readback but no new PEP measurement.
Choose fixed power when a single measured reference must apply throughout.

In USB-D or LSB-D, keying alone with silent audio does not generate the
intended SSB signal. Confirm the correct USB source, nonzero waveform and
clean modulation independently of the RF power setting. At low drive
the transceiver can indicate zero forward power. Check the output with
a suitable low-power meter and dummy load before considering an increase.
See the [attended station check](../_ref/satellite/Astra-6.3/ic7100-field-log.md#rs-44-observation-and-attended-station-test).

**RX noise** defaults to **Typical**. **Quiet** and **Noisy** divide
or multiply the assumed local terrestrial noise contribution by ten.
**Est. Tsys** shows the estimated receiving system temperatures at the
local station on the downlink and at the satellite on the uplink. These
vary with frequency and include electronic and feeder noise. The satellite
estimate also depends on how much Earth its antenna sees. The stationary
listener's noise selection leaves that component alone. For example, the
Typical ground estimate is about 890 K on RS-44 and 1,210 K on JO-97.
Satellite link planning and synthetic relay audio now use the same
[two-leg noise model](../_ref/satellite/Astra-6.3/thermal-model.md).
These are scenarios, without measurements of your radio or the payload.
The menu changes the forecast and simulated signal levels. It does not
alter the live radio's noise figure or detector threshold.

### Power decisions during a pass

For an operator or an AI agent assisting with an authorized, supervised
experiment, **diagnose a weak return while the pass is still useful**.
Prepare the radio, clock and any independent receiver before acquisition.
An agent working within an operator-authorized test sequence can adjust
the next test in the same pass. Do not wait out the pass to see whether
a reporting website eventually posts a spot. These are decisions about
separate test transmissions. Data Pump does not run this procedure as
an automatic feedback loop.

1. **Check what went up.** Verify the slot, inversion, Doppler-corrected
   split, data mode, USB audio route and drive. Compare commanded power
   with measured RF output if available. Include antenna gain and feed
   loss. A power setting, Po indication or successful audio playback
   alone cannot establish radiated power.
2. **Check the uplink.** Use measured or estimated output, net gain
   and current range to estimate spacecraft input. **Sat RX** and
   **Sat S/N** show the modeled input and its ratio to receiver noise
   in 2.5 kHz. Compare demand before compression with **Carrier** after
   shared limiting. Correct routing or tuning errors first. Check again
   as elevation changes and the path shortens.
3. **Check what reaches the intended listener.** Compare a time-matched
   independent return, if available, with the downlink estimate for that
   receiver. Hearing another strong caller does not establish your uplink.
   A weak return alone cannot separate relay gain, loading, propagation
   and receiver losses. Check **Other · min margin** for the selected
   listener separately from **min RX margin** and **Extra RX loss after
   reserve** for the broadcast. Use realistic peer gain and indoor loss.
4. **Protect other users.** Check a stable independent signal before,
   during and after a test. Reduce drive or stop if other signals fade
   with your transmission, the beacon weakens or the return distorts.
   When the downlink limits reception, consider a more robust shared
   waveform, a better opening or a better receiver. Make any manual
   adjustments between authorized tests within the applicable limits.

Record the settings, geometry, measured levels and uncertainties separately.
The [Cedar Park examples](../_ref/satellite/Astra-6.3/one-way-link-margin.md#interpreting-evidence-during-a-pass)
show why a missing spot and a low meter reading are poor reasons to increase
drive on their own. The [AO-73 power sweep](../_ref/satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/README.md#implications-for-auto-tx-power)
separates Matrix DATA from the Morse identifier in the radio meter log.
It also shows why a complete 8.75 W replay at one elevation cannot establish
an Auto power floor for the pass.

### Average power courtesy

**Auto (Avoid Fragile)** is the Matrix Satellite default. It checks
whether a proposed transmission could reach either visible **AO-7**
uplink, including a transmission aimed at AO-7 itself. A possible overlap
excludes that opening. A different time or relay can still qualify.
The rule applies to Matrix FM plans as well as linear ones, even with
AO-7 disabled in the list. It leaves receive monitoring available.
[AMSAT describes AO-7's solar-only operation](https://www.amsat.org/two-way-satellites/ao-7/).

| Selection | Effect on a linear Matrix signal |
|---|---|
| **Auto (Avoid Fragile)** | Skip possible AO-7 overlap. Use **20%** mean power only for a deliberate **FO-29** target. Use **100%** for other eligible targets, including incidental FO-29 overlap and AO-73. |
| **Auto** | Use **20%** when AO-7, AO-73 or FO-29 could receive the uplink and **100%** otherwise. This older option reduces the envelope without the AO-7 scheduling veto. |
| **10%**, **50%**, **100%** | Use the selected mean fraction without automatic avoidance. |

A deliberate FO-29 target means that Matrix plans and tracks its channel
on that relay. **FO-29 starts disabled.** [AMSAT reports that its license
permits only SSB and CW](https://www.amsat.org/ans-081-amsat-news-service-bulletins/).
The 20% behavior provides no permission for digital operation.
Check operator guidance and authorization before any transmission.

Matrix checks the proposed transmit window and launch allowance before
scheduling and checks again before keying. It considers the station
radius, predicted horizon, Doppler for both spacecraft, channel and TX trim.
For a known waveform it allows for tone placement, occupied width and
spectral edges with a minimum center guard of ±1600 Hz. FM-D includes
both sidebands. If the frequencies could overlap AO-7, missing or
unusable orbit data prevents clearance under the default. The
[age check](../include/datapump/satellite/courtesy.hpp) requires the
entire interval to lie between one day before and seven days after
each relevant orbit epoch. Refresh [local predictions](#import-and-save-local-predictions) and
check UTC before scheduling. A disabled row, eclipse or absent beacon
cannot establish that an uplink is safe to ignore. Manual tracking
assumes you follow the displayed channel.

**TX courtesy** in **Pass and radio** reports envelope power relative to
the current RF setting. Several matches in the older Auto mode still
mean one 20% reduction. At fixed drive this costs about 7 dB on a
linear path. The planner charges the mean to the link and never increases
the RF command to compensate. The older Auto envelope can return to
full power as an incidental overlap ends. Reduced settings shape the
audio, with 50 ms blends between levels and no extra silent slots.
At a fixed 4 W, 20% aims for 0.8 W averaged over active words. The
settled **±2% relative power variation** gives a peak of 0.816 W from
this shaping alone. See the [voice comparison and envelope study](../_ref/satellite/Astra-6.3/courtesy-operators.md).

These envelope choices apply to Matrix Satellite linear transmissions.
They leave the receiver, Console, FM audio and Legacy radiotelegraphy
unchanged. Legacy operators check overlapping satellites themselves.
Verify actual mean and peak RF into a load. Compression and ALC can
change both. Software cannot control the spacecraft's duty cycle.

### Work within an area

On the full map, a new right-click sets a **5 mile** radius, drawn as a point. Repeat near
the center to cycle through **10, 25, 50, 100, 250 and 500 miles**, then back
to 5. The center stays fixed. A different location starts at 5 miles again.
**Uplink (Self) radius** also offers **Exact site** outside the right-click cycle.
Choose this only when the coordinates and height represent the actual
station. It removes the modeled location uncertainty. Timing, oscillator and
orbit errors still apply. A town center alone is approximate. For nonzero
radii the simulation places the local station halfway to the edge along a
meridian for both passive reception and the Matrix uplink. The planner
knows only the selected center. At world scale an amber marker
can stand in for a circle too small to draw. Use the mileage label for size.
Save predictions to keep the center and radius. Snapshots without a radius
assume 5 miles. Older versions may skip a snapshot saved with **Exact site**.

The **site Doppler RX** and **TX** values estimate how far Doppler can
change across the area at the displayed instant. They assume a stationary
operator at the same height. The receiver uses the projected satellite
velocity when available. The uplink keeps its conservative allowance.
**Orbit RX** shows the separate orbital contribution for the active
LEO downlink. Terrain, clock errors, oscillators, the remote station and
motion of the operator add further uncertainty. If **horizon varies**
appears, the center cannot establish visibility for everyone in the disk.
Compare the RX value with the indicated Matrix carrier search while tracking.
An area may exceed the available search even near the center of a pass.
Use a smaller area or update the station when accuracy is important.

**Listen only** follows a likely activity frequency and visits extra
overlapping windows in 30-second UTC dwells for large location errors.
The starting window rotates to reduce repeated misses of periodic callers.
With automatic USB tuning or simulation it can also visit the RS-44, FO-29
or AO-7 CW reference for one 30 s window on approach. This requires a
predicted pass reaching at least 10° near closest approach and the receiver
being on that satellite. Manual dials do not switch automatically.
A single radio can miss short bursts during those visits. The radius does not widen
the Matrix waveform, change its carrier search or retune the transmitter to
the edge of the disk. Reusing coordinates across an area cannot guarantee
delivery. Keep an accurate, fixed station for fitting a beacon track.

## Select a relay

**Map only** displays predicted subpoints, future tracks and estimated
Matrix FSK reach. Local obstructions, antenna nulls, polarization, interference
or relay outages can make the actual usable area smaller.
Click a satellite or a list row to toggle that frequency plan. Use the list
for overlapping markers and co-located modes. **Auto** schedules enabled
LEO plans on one radio. Ordinary automatic listening gives relay candidates
priority over receive-only targets. Receive-only targets can contribute
observations between Matrix windows but cannot carry Matrix messages.

**FO-29 starts off** because of
[the published SSB/CW restriction](https://www.amsat.org/ans-081-amsat-news-service-bulletins/).
Click its row or map marker to include it in Auto for listening, tracking
and simulated or scheduled messages. Selecting FO-29 in the target dropdown enables
and pins it. Returning to Auto keeps it enabled until you toggle it off.
The other LEO plans start enabled. [QO-100](#qo-100-narrowband) is a
separate attended choice under **GEO only**. Check the operator's current
instructions and your authorization before transmitting.

The default [Auto (Avoid Fragile)](#average-power-courtesy) leaves
other targets at full envelope during incidental FO-29 overlap. The
older **Auto** option also considers FO-29 when disabled and reduces
the envelope on a possible match.

Ordinary Auto listening favors the least recently served plan, using
elevation to break ties. It can change targets
after 180 seconds or on loss of visibility. If the center is below the
horizon but part of the region might still see the relay, Auto reconsiders
the target after 40 seconds of service. The transmitter stays with its
scheduled relay. Pin a specific target for a long reception.
This can hold a plan below its predicted horizon. Pinning keeps the
selected frequency range in effect. The [US IC-7100 specifications](https://icomamerica.com/uploads/support/catalog/download/IC-7100_USA.pdf#page=4)
describe one regional model. Check your equipment and the full occupied
bandwidth near an edge. Live QO-100 transmission also requires a verified reference.

**Track Matrix** calculates the uplink and downlink dials with signed Doppler
correction and configures Matrix's nominal channel. Select Live audio for
actual radio control and capture. The Matrix link planner uses its HF best
spread and IC-7100 oscillator assumptions. The footer displays an estimate
in dB-Hz and a margin in dB. The rate can stay fixed for a range of levels.
Live tracking holds the accepted waveform during reception as slant range
changes. Its margin can change without restarting acquisition. A new relay
or explicit change of budget can trigger a new plan. If a declaration is
rejected, check the warning and verify the radio before use. Direct IC-7100 control uses LSB-D transmit
on inverting relays and USB-D transmit on noninverting linear relays.
The receiver preserves the upper sideband tone order on both AF and IF.

### Satellite tuning bar

Select a relay or wait for **Auto** to acquire one. The tuning strip
lights up to the right of the oscillator selectors in the shared
transceiver row above the tabs. Until a target is available this area
stays blank. Both modems share one full-height strip. When Legacy observes
Matrix, its own satellite tuner is inactive. The **upper half** of the needle shows
the nominal **downlink**. The **lower half** shows the **uplink** on the
same downlink scale. Moving right increases downlink frequency. On an
inverting relay it decreases uplink frequency. Aligned halves mean a
nominal pair. A receive-only position has no transmit needle.

**Correcting a relay by ear.** Where you start a drag or wheel gesture
determines what moves.

| Start on the bar | What moves |
| --- | --- |
| Top third | Downlink only |
| Middle third | Both halves together, preserving their separation |
| Bottom third | Uplink only |

When the halves are apart, pressing in the middle puts the **downlink**
at the cursor immediately. The uplink follows at the same separation.
This lets you aim at an agreed FT8 downlink while keeping your correction.
A drag keeps its starting choice even when you cross into another third.
Each wheel step moves 100 Hz. Pause for 180 ms before starting a new
scroll gesture in another third.

If a return on RS-44 is 100 Hz high, scroll up one step in the top third.
The uplink stays put. Then scroll in the middle to follow the contact
elsewhere on the passband. A step to the right raises the downlink by
100 Hz and lowers the uplink by 100 Hz while
keeping your correction. A move that would put the uplink outside its
allowed range stops both halves. Agree on who will correct the offset.

**Reset or align.** Double-click the strip to clear the manual tuning
offset and return to the automatic reference for the current operation.
You can also drag each half onto the same FT or Matrix mark. Both halves
snap to the exact reference without recalling the mark's operating mode.
A single click recalls a preset after a brief double-click interval.
If the desktop recognizes a slower double-click, the reset also restores
the operation that was active before the first click.
Clicks and drags use a 50 Hz grid where each step spans at least three
pixels and a 100 Hz grid elsewhere. Each continuous strip uses its own
width, excluding beacon pads and gaps. Wheel steps keep exact offsets
(+1237 Hz becomes +1337 Hz) and preserve the current mode. After an FT
click the wheel retains the 1500 Hz audio reference.

**Reading the strip.** Move the pointer away. After about 0.4 seconds,
a readout appears along the bottom for two seconds. It shows the last
pointed reference or the tuned pair and its separation when split.
Returning to the strip hides it immediately. The radio dials can differ
from nominal centers because of audio frequency, sideband, Doppler,
local calibration and converters. A needle alone does not confirm that a
radio has tuned or that a relay is active.

On the IC-7100, the bar extends beyond the nominal passband and around
beacon and FM positions. Dark blue shows the usual acquisition region.
The outer background allows for prediction uncertainty. The full scale
stays fixed when you retune. It can include several receiver placements.
The highlighted search shows what the current placement covers.

Click or enter an exact downlink offset in a side region to listen.
**RX only** in the readout means that region offers no paired uplink.
Moving just the top half there during tracking preserves an existing
valid uplink. The bottom half stays within the usable transmit range.
The nominal limits stay marked. Click a preset to restore its normal
operation. The wheel stops at the edge of a continuous strip.
Gaps omit unavailable spectrum, so
equal pixel distances across gaps need not correspond to equal RF steps.
Choosing a position pins the displayed target. With an armed Matrix
reservation, the bar still shows frequencies but cannot retune the send.
Tuning alone never keys the radio.

For finer positioning, open **Satellite Tuning** to read the dimmed
**Offset frequency** line. Click in the text field, replace the value
with a signed whole number of hertz and press **Enter**. For example,
on RS-44, `+1237 Hz` selects 435.641237 MHz downlink and 145.963763 MHz
uplink in the spacecraft frame. The offset is measured from the nominal
downlink center. Positive offsets move the needle right on both inverting
and non-inverting relays. The paired uplink decreases on an inverting relay
and increases on a non-inverting relay. Matrix's **Uplink Δ Hz** field
continues to use the uplink reference.
Use `0` for the center if it is tunable. The field rejects gaps such as
QO-100's center beacon guard. Exact entry bypasses snapping and follows
the ordinary passband rules below, even at a named frequency. Click the
mark itself to recall its operating mode.

**Blue-gray** shows the active satellite-specific acquisition interval
during controlled Legacy reception over USB IF. During an FT search,
point at the band and move away to read the offset from the virtual USB dial. **Amber** shows ordinary
FT4/FT8 audio and preset previews. Its lighter center is the modeled
300–2700 Hz USB passband. The darker edges extend to the decoder's
0–3900 Hz audio range. The complete set of tones needs to fit the
available bins. Radio filters can be narrower or wider than the model.
The band follows the nominal survey dial as it moves, including the
current passband tile in **Search bands**. Outside an FT
survey, it previews the [FT preset](legacy-frequencies.md#satellite-search-presets).
The marker stays at the automatic first tone so you can click to return
after sweeping. Matrix **Listen only** can survey other windows until
you pin a channel.

**Green** shows Matrix's search. The brighter inner band is the carrier
search across the IF acquisition interval or one narrow AF step.
The outer band spans the possible DATA tone
centers across that search. Point at the band and move away for the carrier radius
and, on a wide plot, the outer downlink frequencies. These bounds exclude
emission skirts. The dimmer **forecast** uses the fitted link estimate.
**Track Matrix** uses the accepted receiver profile and current acquisition
step when available. A step can move the green range while the nominal
needle stays put. An unavailable estimate leaves just the preset.
Shading can cross the nominal passband edge into the receive-only area.
It stops at the strip boundary and never bridges a protected gap.
On the Legacy strip, the dim green forecast gives the nominal Matrix Auto
carrier search and tone envelope for the relay. It excludes extra prediction
uncertainty for a specific pass. Use it as a reference for manual Matrix
Console tuning. A live Matrix search can differ.

On Matrix, select **FT4/8** for an FT receive survey or a beacon for
reference reception. The FM markers describe nominal FM carrier positions;
passive survey remains receive-only. The explicitly selected Matrix FM path
uses its own fixed single-channel plan. In **Listen only**, a passband click
moves the receive survey. In **Track Matrix**,
an interior passband click can also change the paired Matrix channel for
that target. An edge position without room for the signal returns to
listening. Click **Matrix** to restore the standard channel and **Track
Matrix**. Coordinate a deliberate channel change with the other station.
[Legacy has its own preset behavior](legacy-modem.md#live-satellite-operation).

The LEO CW and SSB shading illustrates common usage. It cannot identify
clear spectrum, guarantee activity, or grant permission to transmit.
QO-100 has specific narrowband segments and separate beacon positions.
Check the applicable operating plan and listen across the full intended
width. A Matrix reference on FO-29 does not change its SSB/CW guidance.

### Choosing a Matrix frequency

Select a **Target** to preview its nominal uplink (UL) and downlink (DL)
in MHz, even below the horizon. **Pass and radio** explains the choice,
shows the applied offset in Hz and estimates the DATA width when a profile
fits. The separately displayed radio dials include sideband, audio,
converter, trim and Doppler corrections. **Listen only** can tune a
different frequency to look for FT signals.

**Uplink Δ Hz** defaults to **Auto**. Both ends use the same
[satellite-specific choices and operating evidence](../_ref/satellite/Astra-6.3/matrix-channels.md).
The three revised Auto channels invert. The tuning bar shows the downlink
offset. **Uplink Δ Hz** has the opposite sign. Both are relative to the
transponder center, before Doppler, trim and audio conversion.

| Satellite | Uplink MHz | Downlink MHz | Uplink Δ Hz | Downlink offset Hz |
|---|---:|---:|---:|---:|
| RS-44 | 145.969 | 435.636 | +4000 | −4000 |
| AO-73 | 435.142 | 145.958 | +2000 | −2000 |
| AO-7 B | 432.135 | 145.965 | −15000 | +15000 |

RS-44 stays above the lower FT window but its uplink also reaches
FO-29's passband. The higher AO-73 uplink leaves more room for cold
operation, though a large shift can still put it out of range. AO-7 B
and AO-73 share downlink spectrum. JO-97 remains at 435.104 MHz up
and 145.871 MHz down, above its 145.857 MHz FT dial. These channels
can still be busy. Check the full bandwidth for weak traffic, the relay
mode and operator guidance. An empty waterfall at one station cannot
rule out another user. FO-29 is SSB/CW only under its published rules.

To coordinate an alternative, enter a signed number in Hz from the
satellite's **uplink passband center** at both stations and click
**Apply radio**. This setting applies across targets, so pin the relay.
For a peer using an older build, confirm its nominal pair. Enter the
table's uplink offset on that build to match current Auto. To match
the immediately preceding defaults instead, use +16000 Hz for RS-44,
−6000 Hz for AO-73 or +12000 Hz for AO-7 B. **0** selects the LEO
passband center.
For QO-100 keep **Auto** or coordinate a suitable digital channel.
Its passband center is a beacon. Return to **Auto** after the contact.
Local listening, trim and updated orbital elements never renegotiate
this frequency.

### Automatic Matrix reception

Ordinary operation needs no manual calibration. **Track Matrix**
uses the active satellite mode, including when **Auto** changes targets.
**Pass and radio** shows the receive correction, any additional radio
window displacement and the planned carrier search radius. On automatic
USB control, Data Pump tracks the continuous predicted downlink against
the radio's acknowledged dial at the time each audio block was captured.
It removes the difference before the Matrix receiver scores tones.
The **Radio control → Manual** option lacks this independent radio history.

The first word still has to tolerate both ground oscillators and unknown
relay error. A quoted ±291 Hz on RS-44 describes the initial guarded
search, even when far less motion remains in the audio. The receiver
retains that search. Eligible coded FSK profiles also get a narrower
continuation attempt after two sufficiently strong, consistent DATA words.
Quiet, conflicting estimates, tuning gaps or a new channel retire the
old prediction. A short one-word message gets no assumed tracking gain.

For long, noncoherent, non-hopping satellite FSK with at least 20 looks
and six search windows, the full moving-carrier window stays unchanged.
The five local windows normally retain their ordinary integrated energy.
When the measured spectrum contains a dominant line or a steep filter
edge, they can instead emphasize changes at each physical frequency.
The receiver normalizes and clips each look, tracks the mean and variance
per bin over about two symbols, bounds excursions to three standard
deviations and integrates each bin over a whole symbol before choosing a
contiguous three-bin peak in each local window. It recomputes the null
moments from those same rows. The gate uses the spectrum independently
of the keyed tone sequence. This keeps all six score lanes, all addresses,
onsets, clock trials, cutoffs and the CPU/GPU assignment mechanism.
A power rise by itself cannot admit a word. See the
[recording checks](#rs-44-acquisition-replay).

**Wide acquisition.** Matrix and [Legacy Satellite](legacy-frequencies.md#satellite-search-presets)
share the [acquisition table and physical IF placement](../include/datapump/satellite/if_acquisition.hpp).
Update that table once for a new relay or revised displacement. Each
modem retains its own nominal channels and demodulation. The AO-73
thermal scheduling rule applies only to Matrix.

The [Fixed RX selector](gui-contract.md#shared-transceiver-controls) has
**Auto** as its default and **Force WideIF** as its other choice. Both use
the wide IF for eligible Matrix satellite reception because satellite
frequency translation can exceed the narrower acquisition range. This
includes passive Listen, Search, Beacon and automatic prediction maintenance
when the IC-7100 is controlled. The stored choice still controls
fixed-frequency Console reception. PEP calibration and transmit preparation
retain their required radio modes under either setting.

During a controlled survey the receiver keeps one 48 ksample/s capture
open across changes between Listen, Search, Follow beacon and Maintain
orbits. Five overlapping USB channels cover the selected dial and offsets
of ±3 and ±6 kHz. Numeric carrier and telemetry searches also use the
intermediate 1.5 kHz steps. The waterfall follows the central channel.
The receiver uses each confirmed physical VFO and its timestamp to
reconstruct the held USB dial, so the detector applies Doppler once.
A missing or unconfirmed dial interrupts observation.

During wide acquisition a controlled IC-7100 listening for Matrix DATA
uses FM FIL1 with USB set to pre-demodulator IF. The signal at the
radio dial appears at 12 kHz in 48 ksample/s real audio. High RF maps to
high IF. The [Cedar Park measurements](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261228/README.md)
showed useful response from about 3.5 to 20.5 kHz (±8.5 kHz). The
upper shoulder attenuates signals sooner. In the [5 MHz carrier sweep](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261228/analysis/if-sweep.tsv)
the five on-dial readings had a median of −28.1 dBFS. Interpolating
the first crossings of −31.1 dBFS gives offsets of −8.71 and +6.84 kHz,
about **15.6 kHz at −3 dB**. The wider **17 kHz** estimate includes
attenuated signal. The sequential readings include propagation and
source variations. They do not establish a calibrated filter response,
an equal loss of signal-to-noise ratio, or VHF/UHF performance.

The [29 December background measurements](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/README.md)
give a narrower contiguous **10.98 kHz at −3 dB** relative to center
and **17.00 kHz at −6 dB** in FM FIL1. The loss near +6.8 kHz was
about 5 dB. These measurements used repeated sweeps at both 5 MHz and
10 MHz. Use the newer curve to estimate attenuation across the window.
The placement limits below allow attenuated signals near the edges.

The receiver examines ±7.5 kHz around its **digital** search center.
In **Track**, the receive VFO follows predicted downlink Doppler as
the pass progresses. The uplink follows the transmit plan with its own
Doppler correction. During a stepped split transmission, both VFOs
receive frequency updates without exchanging their roles. The IC-7100
still operates simplex and cannot receive its own return while keyed.

The receive planner places the center near 12 kHz and reserves the
whole satellite error search, outer tones and a 500 Hz guard on each
side within 3.5–18.8 kHz. The host capture must still pass 19.5 kHz.
At ±3 kHz uncertainty, the RS-44 grid including guards spans 9 kHz.
The predicted downlink can move by more than 10 kHz during DATA and
the radio follows it. For a ±6 kHz search with a ±1 kHz grid the
15 kHz guarded window needs a +700 Hz dial offset. The compact ±500 Hz
grid with ±6.5 kHz uncertainty needs the same offset. Whole-Hz rounding
stays inside the permitted interval.

For every dated audio segment the first mixer corrects the difference
between the continuous predicted frequency and the **acknowledged**
radio dial. Each CI-V acknowledgement changes the dial used for new
samples. Delayed samples retain the earlier dial. Hardware can switch
slightly before acknowledgement. The shared frequency scout searches
for residual satellite error digitally and does not steer the radio
toward individual tones. Normal Doppler updates preserve interleaved
evidence. Unexplained changes, stale predictions and missing
acknowledgements retain their gap checks. The virtual transceiver
receives the same dial commands.

These are initial engineering ranges **after** the normal RX trim and
Doppler correction. The prediction allowance expands the search up to
±6 kHz about the digital search center. SO-50 DATA always uses the full
±6.5 kHz available to its compact grid. Unknown LEO uncertainty uses the
full interval. A numeric RX trim or an accepted local correction centers
the interval on that correction. Neither sets the transmitter.

| Relay | Initial center search, Hz | Starting estimate, Hz |
|---|---:|---:|
| RS-44 | −3000 to +3000 | 0 after the existing −2600 Hz RX trim |
| JO-97 | −3500 to +3500 | −1700 |
| AO-73 | −500 to +11100 | 0 warm, +1000 during cooling |
| AO-7 A / B | ±2500 / ±3600 | 0 |
| TO-108 | ±2500 | 0, includes the tentative +800 Hz correction |
| QO-100 | ±1500 | 0 after converter adjustments |
| ISS | ±2500 | 0 |
| SO-50 | −7500 to +5500 | 0 |
| SO-131 | ±3000 | −500 |
| FO-29 | −2000 to +6000 | 0, SSB/CW restrictions still apply |

For SO-50, the range is centered between the [436.788 MHz operator
report](https://mail.amsat.org/archives/pipermail/amsat-bb/2014-June/049513.html)
and [436.800 MHz alternate](https://amsat-uk.org/beginners/how-to-work-fm-satellites/).
The receiver starts at the nominal 436.795 MHz carrier and searches the
whole range simultaneously. The +900 Hz upper sideband reference, −1000 Hz
search displacement and +700 Hz IF placement put the VFO about
600 Hz above the Doppler-corrected carrier before local oscillator
correction and rounding. The tuning needle stays at the +900 Hz reference. A numeric
trim replaces the −1000 Hz displacement and centers the same 13 kHz
window on the trimmed reference. The former −10 to −7.5 kHz portion of
the automatic search now requires such a trim. The uplink is unchanged.

LASARsat and SONATE-2 have no Matrix uplink. Beacon and FT surveys keep their own
receive profiles. The programmed VFO can differ from the nominal
downlink shown by the tuning needle. For instance, AO-73's initial
search center is +5300 Hz. With no extra prediction allowance the dial
tracks about 500 Hz higher. One window covers the warm return and most
of the thermally shifted returns still reachable by the agreed uplink. The
+1000 Hz cooling estimate biases only the initial digital mixer. It
does not exclude zero or move the uplink into other traffic.

At each capture timestamp, the receiver removes the predicted motion
relative to the acknowledged physical dial. A 1024-point FFT examines
the whole interval at once. A second, 2048-point view can find weaker
tones when the shorter view is inconclusive. The receiver never adds
the two scores from the same samples. Local noise estimates, clipped peak
votes and a requirement for changing frequencies on both sides reject
isolated strong lines. The compact FM grids use the upper sideband,
with a residual carrier and mirror as optional supporting evidence.
The receiver buffers 2.048 s of real input so the first estimate can
correct the beginning. It rechecks every 85 ms. Long held tones can
outlast this buffer. For these, the receiver keeps one bit per frequency
cell per 171 ms and examines 4.096, 8.192 and 16.384 s of peak history.
An 8192-point view can also reveal weak, long tones. A peak from this
view must recur in consecutive blocks. On a continuous 2 kHz grid,
the receiver can refine the center using up to 65.536 s of history
when one grid accounts for at least 90% of the peak votes. This can
acquire partway into a word. Only the last 2.048 s of raw input can
be recentered retrospectively. The receiver reserves 1200 KiB for
the acquisition stage, independent of word length.

Repeated displaced estimates can move the mixer when there is no quiet
gap between overlapping signals. When the tones disappear, the mixer
keeps its last frequency while the receiver waits for a new lock.
For **SO-50** with 32 or 64 ms tones, the receiver prefers the 2048-point
view and falls back to the 1024-point view. It skips the long held-tone
votes. An established track needs at least three changing positions in
the last 341 ms. Moving more than 190 Hz requires consistent proposals
over 12 updates, about one second, when fresh positions extend past the
old grid or the residual carrier has simultaneous mirrored peaks at
several offsets. An overlapping one-sided signal can qualify over 24
updates. After 4.096 s without support, acquisition can start anywhere
in the search band again. The 2.048 s FIFO and fine searches are unchanged.
When a 64 ms waveform is in the bank, a second estimate combines 48
disjoint 4096-point spectra over 4.096 s. It compares the power on the
16 tone positions with the intervening gaps at both spacings. A single
line cannot establish a grid. The peak tracker also requires activity
in more than one cell in each outer third of a full-width candidate.
This prevents an intermittent residual carrier from widening a strong
half-width return. Both estimates steer the same buffered stream.
For these calendars an acknowledged 48 kHz IF converts to 8 kHz complex
samples without the extra 4 kHz audio image filter and interpolation.
An ordinary audio input still needs that filter. Other compact FM
profiles keep the 171 ms recent-peak check for displaced retunes.
TO-108 holds for 8.192 s without a clear estimate to bridge its
approximately 5 s off interval. Reacquiring from scratch on each opening
lost an otherwise recoverable page in a gated injection test.
The Legacy observer hears virtual USB audio without that buffering delay.

Only one candidate band feeds the normal fine receiver and its full set
of calendars. A weak signal lacking identifiable peaks can stay on the
prior. Simultaneous moving interferers can win the coarse search. These
ranges describe **capture**, not uniform sensitivity at every offset.
No beacon, remote command or response is required. The coarse estimate
cannot change TX timing, power, frequency, payload or the stored orbit.
An unconfirmed calibrated PEP setting keeps the verified AF split active
for measurement. That path can still visit successive SSB windows and
hold a window for DATA. Manual tuning remains USB audio.

#### Checking the wide receiver

Run the native synthetic checks and the optional recorded-signal checks
from the repository root with the development build configured.

```sh
cmake --build build/dev --target test_matrix_audio test_matrix_so131 test_matrix_satellite_recordings
build/dev/test_matrix_audio --satellite-if
build/dev/test_matrix_audio --satellite-if-contrast
build/dev/test_matrix_audio --satellite-if-ao7a
build/dev/test_matrix_so131
build/dev/test_matrix_satellite_recordings --all
```

The [recorded-signal check](../tests/test_matrix_satellite_recordings.cpp)
puts the surviving USB sideband into its original RF position relative
to the simulated 12 kHz IF. It has no samples from outside the SDR's
filter. It checks the expected word and UTC address independently of
the search. AO-73 in New York, JO-97 in New Mexico and SO-131 in
Arkansas each yielded one correct word followed by five scored quiet
slots. The earlier SO-131 controls without jump recovery yielded no word.
Use `--so131-narrow` for the 16-position return and its shifted-UTC control.
These are software replays and cannot measure the IC-7100's RF bandwidth.

The optional [SO-50 replay](validation.md#so-50-scheduled-access-and-recorded-reception)
requires single-precision FFTW. The [field archive](../_ref/satellites/SO-50/README.md#offline-verification)
includes the original inputs and both sites' recordings of the cancelled
opening. The longer Arkansas check below exercises the current four schedules.
The test provides the audio callbacks in memory and rejects playback.
Use `full` to process the recording from its first sample to its last.
A numeric argument selects seconds of recorded audio before A. The B
control uses its own 63 s excerpt. Changing `--chunk` changes delivery
boundaries while keeping each 200 ms synthetic dial step intact.

```sh
(
    set -e
    cmake --build build/dev --target test_so50_replay
    dir=_ref/satellites/SO-50/20261229-1807/recordings
    (cd "$dir" && sha256sum -c SHA256SUMS)
    stem=$dir/so50-AR-2026-12-29T18-09-21-454Z-a1
    replay_so50_recording() { build/dev/test_so50_replay "$stem" "$dir/AR.orbit.tsv" "$@"; }
    for lead in full 2.5 24 86.112 B; do
        replay_so50_recording "$lead"
    done
    replay_so50_recording 24 --chunk 127
    replay_so50_recording 24 --utc-shift 20
)
```

For the [earlier two-calendar comparison](validation.md#so-50-scheduled-access-and-recorded-reception),
the additional leads were 2.436, 2.513, 6.4 and 17.321 s, plus 11.079 s
with `--chunk 1373`, 43.777 s with `--chunk 1024` and 2.5 s with
`--chunk 997`. The earlier 24 s negative control used `--utc-shift 28`.

Neither 75 s TO-108 clip from West Virginia yielded a word. As a
positive control, two different synthetic words were mixed separately
into the first recording before acquisition. Both used a 96 ms delay
and two seconds of signal in every seven. The receiver recovered the
correct DATA at +281.25 Hz and 25 dB-Hz and at +800 Hz and 35 dB-Hz.
These nominal on-state values use the recorded background including
interference. The clips are too short to check five quiet slots. See
[acquisition limits and controls](validation.md#matrix-satellite-wide-acquisition).

### Optional frequency calibration

Check the [frequency history for the selected satellite](../_ref/satellite/Astra-6.3/satellite-frequency-stability.md)
before carrying a correction across passes. A beacon can stay steady while
the relay chirps. A cold uplink can also move beyond the satellite's input
passband, where adjusting the ground receiver alone cannot recover the signal.

Enable **Developer mode** and open **Calibration** in the lower right
for a measured override. The pane initially follows
the selected or active LEO mode unless it has an unfinished edit. Choose
the mode, enter **RX Hz** and **TX Hz**, then choose **Apply radio**
with the pane open. Applying station coordinates while the pane is hidden
leaves a draft alone. **Reset to Auto** immediately restores automatic RX
and zero TX correction for that mode. Entries last for the session.
AO-7 A and B have separate entries. GEO uses its converter and reference
controls in **Pass and radio**.

* **RX Hz** moves the physical receive window before Doppler. **Auto** or
  blank starts at −2600 Hz for RS-44 and zero for other relays. With a
  matching USB receiver and a five-mile site, two compatible passes can
  refine the RS-44 receive setting. During controlled Matrix tracking,
  **Auto · live beacon** can supply a provisional center while those
  passes accumulate. It needs at least six distinct live moving peaks
  spanning 15 seconds, at least 32 Hz of predicted and measured motion,
  and offsets within 12 Hz of their median in the displaced beacon range.
  Restored observations cannot qualify this provisional center. Direct
  monitoring and background surveys must agree if both qualify.
  A survey is tied to its receiver, station and orbit model. The evidence
  must be less than 90 seconds old at entry. Hold the center through
  contiguous tracking to avoid stepping mid-word. A conflict, a change of
  receiver or model, or a new allocation requires rechecking the evidence.
  The transfer is specific to RS-44, where the beacon and relay were
  compared on air. Other beacons may have independent oscillators.

  An operator-applied receiver correction follows the controlled RX
  dial across bands. A high USB local oscillator lowers the dial and its
  matching continuous receive trajectory. A measured local beacon center
  already includes that receiver error, so the dial correction is skipped
  in that case. The audio sample-rate correction remains separate. Manual
  dials have no paired CI-V history. These adjustments leave uplink,
  agreed waveform, shared orbit and transmit schedule alone.

  An explicit trim disables serial AF window stepping and takes priority
  over a learned bias. IF acquisition still covers neighboring frequencies.
  Time-dependent Doppler correction remains active.
  Enter **0** for nominal Matrix tuning. Listen only shifts its measured
  relay window by the change from the starting estimate. Direct CW searches
  use a separate reference. On a beacon-only row, RX Hz trims that beacon.
* **TX Hz** adds to the physical uplink before Doppler. Leave it at zero
  unless an independently measured return supports a change. Positive
  raises TX and lowers the return on an inverting relay. The scheduler
  checks both the selected and corrected uplink against the relay passband.
  Overlap checks include the correction. Receive-only targets have no TX trim.
  For AO-73 a measured positive adjustment can follow the cold uplink
  up to 15 kHz higher. The software never assumes that full shift is present.

These settings leave the agreed Matrix channel, waveform and orbital
elements unchanged. Received messages cannot set the transmit correction.
See [calibration evidence and limits](../_ref/satellite/Astra-6.3/frequency-acquisition.md).

RS-44 **Listen only** uses a separate center at 435.612040 MHz, or
435.610490 MHz USB before Doppler. The two [recorded return reports](../_ref/satellite/Astra-6.3/rs44-morning-pass.md)
fall near 523 and 761 Hz. The [earlier 435.6115 MHz callers](../_ref/satellite/Astra-6.3/rs44-live-reception.md)
and the 435.613 MHz channel also fit.

The JO-97 **Listen only** window centers on 145.857238 MHz, or
145.855688 MHz USB before Doppler. It includes the [low callers from
the later pass](../_ref/satellite/Astra-6.3/second-pass.md) and the
[earlier high caller](../_ref/satellite/Astra-6.3/jo97-live-reception.md)
with little room at the filter edges. These choices leave Legacy's
split dials, the Matrix channel and simulated caller frequencies unchanged.

During automatic live **Listen only**, one physical dial setting can cover
one FT8 or two FT4 UTC slots. The software uses the predicted midpoint if
the larger endpoint excursion plus the site allowance fits within a 200 Hz
guard. Otherwise it follows the changing dial. In both cases the receiver
continues Doppler compensation in the audio stream. The guard is an
engineering choice. Instantaneous transmitter tuning, oscillator offsets
and radio filter response can still move a caller out of the passband.

**Search bands** uses 40-second UTC windows across enabled plans and
their Doppler envelopes, even outside predicted passes. With a stable
selection each supported plan gets a turn, including the receive-only
entries when a relay is continuously visible. A plan with a separate
LEO reference alternates beacon and passband visits. Each successive
visit to the same band advances its own search window.
**Follow beacon** tunes the predicted reference for
passive measurements. These and **Listen only** are receive-only surveys. A survey
pauses during Matrix transmission. A single radio cannot observe every
frequency or satellite simultaneously, and a signal may be missed while
another window is being visited. Pin one target to revisit its windows more
often. **Follow beacon** requires a cataloged reference frequency. It visits
the reported 145.910 and 145.890 MHz TO-108 carriers in alternating 30-second
windows. Search bands covers the Doppler ranges of both. These operations
use the TO-108 carriers for activity checks. **Maintain orbits** can
separately test their motion for local reception.

Pin **JO-97** and select **Follow beacon** to check its historical
145.840 MHz BPSK channel. Auto spends its time on the relay instead.
The receiver can show telemetry activity without decoding BPSK packets.
**Search bands** covers SO-50's reported alternate 436.800 MHz channel
as well as 436.795 MHz. Use **Developer mode → Calibration → RX Hz**
for that mode to follow a displaced signal.
RF checks in live and simulated reception include the selected receive
window and the measured low edge of RS-44. A hit in either window can
still belong to another station or satellite.

Auto following skips AO-7 in predicted full shadow. Pinning a mode for
reception or using **Search bands** remains useful with obsolete elements.
Live Matrix scheduling checks sunlight during the train and launch
allowance, tries illuminated portions of a mixed pass, and checks again
before transmission. Sunlight alone cannot tell which mode is running.
On TO-108, check that the relay keeps returning for the duration of the
train. The simulator applies the [cycle](#relay-gaps) to received samples
with an illustrative phase independent of live use. A simulated loss of
power, a mode change or an inactive command state still rules out a train.

During live surveys Matrix message decoding pauses. The waterfall shows
roughly 305–2,750 Hz of the detector's audio spectrum. Each 128 ms row shows
power relative to the median bin in that row, with newest at the top.
A horizontal separator marks a retune on the same receiver. Audio gaps,
clock discontinuities and changes of source can clear history. Return to
**Track Matrix** for the Matrix message receiver and its normal waterfall.

The list uses a red **X** for unconfirmed, a yellow **+** for excess power
or tentative Morse text and a green **+** for an FT4 or FT8 decode near
the predicted band or a complete expected CW identifier in a beacon window.
**Pass and radio** shows recent decoded text. Partial CW transcriptions can
contain errors. The listener matches whole words for LASARsat, RS-44 and
FO-29 after decoding. Seeing a beacon does not establish relay availability.
The decoder can finish a word from a measured Morse gap even when the
beacon sends no next character. The frequency tracker evaluates carrier
motion separately. An identifier alone cannot update the orbit.
Repeated messages from the same four-character grid share one dot. Evidence
expires after 24 hours on the active clock. The displayed time is local to the station. The dB value for a power hit
compares a tracked spectral peak with the median in-band bin. It does not
measure absolute RF power or a WSJT-X signal report. The power counter counts
observations, so one sustained carrier can contribute many hits.
A decode can come from another relay or a terrestrial
station. A power rise can be interference or a receiver artifact. Neither
establishes a unique spacecraft identity or permission to transmit.

### AO-73 acquisition in the field

The [FUNcube team](https://funcube.org.uk/overview/) reports that the
cold uplink passband can move up to 15 kHz higher. That can put the
435.142 MHz Matrix signal outside the satellite receiver entirely.
Live and simulated Matrix scheduling use the orbit and UTC to exclude
transmission after **15 minutes in shadow** and for **five minutes
after leaving a deep eclipse**. Shadow here means less than half the
Sun is visible at the spacecraft. Short eclipses do not trigger the
recovery delay. The planner tries the usable portion of a mixed pass
and checks the entire train including launch slack. Changing TX trim
does not bypass this check. These times are engineering assumptions.
No beacon, temperature report or measured return is needed to decide.

In the [AO-73 field test and replay](../_ref/satellite/Astra-6.3/measurements/ao73-matrix-20261228/README.md),
the New York receiver saw the return move about 516 Hz in under two minutes
after Doppler correction. A correction that worked early in the pass missed
the second message. Rechecking both the downlink frequency and the SDR
recording time recovered `ab3pi` offline. The measured +80 ms alignment
applies to that recording chain only. Keep the station clock independent.
Check the relay return separately from the telemetry beacon, since the
beacon bypasses the temperature-sensitive uplink receiver.

On 31 December 2026 the Cedar Park GUI scheduled one 286.72 s FSK
word on 435.142 MHz. The IC-7100 audio stream ran from about 11:12:07
to 11:16:54 UTC. Two remote receivers recorded the 145.958 MHz return
channel using a fixed 145.947 MHz USB dial. The live Fort Worth GUI
feed missed the start of the word. Its waterfall alone cannot confirm
reception.

Replaying the Fort Worth recording with site Doppler and the native
wide IF search moved the initial +1 kHz correction to about +2.42 kHz
and later +2.75 kHz. The production receiver on the scheduled word
duration found DATA 1004 at 11:12:07.163 UTC. After input crossed the
predicted Fort Worth pass end, the production text decoder returned
`ab3pi`. No expected payload or ordinal was supplied. Timing used packet
arrivals with an assumed 100 ms transport delay and ±350 ms search
uncertainty. It cannot measure propagation delay. North Texas produced
no DATA with the same search and its own orbit and timing. These
site-specific offsets are unsuitable as general calibration values.

The unmodified GUI also found `1111101100` (1004) at UTC address
878279066 with all five Auto durations enabled. This was a recording
replay at 3× wall speed using a private clock. The acquired I/Q was
translated to 1,775 Hz mono audio and supplied through ALSA in full
2,400-frame blocks at 48 kHz. The captured PCM matched the input
byte for byte through the decision. Earlier short FIFO writes made the
sample counter advance five times too fast. Reject those runs.
Manual dials showed an incoming word. They lack the automatic radio
tuning information used to close a message at the predicted pass end.
Only about 189 s of audio followed DATA, less than one 286.72 s slot.
The five quiet slots would take 1,433.6 s. Neither EOF nor appended
silence can qualify that result.

The transmitting GUI showed `ab3pi` and one ten-bit word. A separate
post-decode check ran the production text encoder on those five bytes.
The short dictionary encodes them as exactly `1111101100`, with no
padding. The Fort Worth DATA matches the entire intended payload.
This comparison establishes payload agreement independently of the
receiver's indication of how the message ended.

In a separate test the Fort Worth recording was cut at 11:16:45 UTC
before conversion, removing the final 8.883 s of DATA. The native
receiver recovered 1004 at the same address with score 10.608 against
a 9.831 cutoff. It reported 71,064 missing IQ samples at 8 kHz, zero
quiet and no completion. Replacing 11:16:45–55 with ten seconds of
background from 110 s later in the same capture also preserved the
word. Shifting the input date by 31 s in either length test and
cutting the recording after 180 s yielded no DATA. These examples
do not establish a guaranteed dropout duration.

The rebuilt desktop GUI displayed `ab3pi` when reception was interrupted
after DATA on the intact tracked 1,775 Hz recording. It also displayed
the same text in a controlled replay where 15 s of recorded background
replaced the end of DATA from 11:16:45 UTC, followed by a separate
15 s ALSA capture gap at 11:17:25 UTC. Both used the normal five
Auto durations on manual dials. **Info** retained all ten bits. No
expected word entered the receiver.

In the original replay, an abrupt cut at 11:16:45 on the 1,775 Hz audio path yielded no GUI
receipt. A separate dated PCM replay through the native audio converter
measured a peak of 9.460 against 9.831 for 5,700 terminal candidates.
That extra audio conversion differs from direct I/Q reception, which
passed on the same recording. The terminal cutoff includes an additional
trial allowance. It has no calibrated day-long false-admission rate.
An independent test with a simulated tracking radio and moving 12 kHz
IF recovered the bits in one run but failed to reproduce them reliably,
including on intact input. These replays establish neither reliable
live IC-7100 acquisition nor a delivery acknowledgement.

With the two-view search, the same 290 s prefix gave **1004** at
**878279066** on both native paths. Direct I/Q scored 10.7644 and the
reconstructed audio scored 9.94645 against 9.9017. The audio converter
withheld 216 IQ samples at the boundary, leaving 71,280 missing.
Neither run supplied quiet or completion. The small audio margin makes
this a useful regression, with no general claim about dropout tolerance.

Desktop Auto results varied. One accelerated replay missed. In another
the normal GUI displayed `ab3pi` as **Interrupted** on the first of five
calendars. **Record pass** revealed an earlier timestamp discontinuity
at 262.85 s, before the intended 290 s ALSA overrun. The first interval
alone scored 9.95384 against 9.81345 with 288,480 missing IQ samples.
The resumed segments yielded no additional DATA. Verify the actual
boundaries in `capture.tsv` before comparing desktop and fixed-cut tests.

With ingress dating from startup the rebuilt desktop also displayed
**ab3pi** at the intended 290 s cutoff, with the same score, cutoff
and missing sample count as the native PCM check. A separate replay
lost device timestamps at 90.35 s and gave no receipt. See the
[controlled desktop comparison](validation.md#recorded-receiver-controls).
An early clock break can leave too few repetitions on either side.

The [31 December field record](../_ref/satellites/AO-73/20261231-1107/README.md)
preserves both [web-radio streams and listening copies](../_ref/satellites/AO-73/20261231-1107/remote/README.md),
timing maps, station screenshots, predictions, measured decisions and
negative controls. The [replay instructions](../_ref/satellites/AO-73/20261231-1107/REPRODUCE.md)
reconstruct the exact audio inputs for investigating the abrupt cutoff
and moving-IF misses. Keep the research measurements and methods together.
Regenerate scratch projections and audio echoes as needed and discard
them after comparing the hashes. The earlier TX eligibility warning
cleared without a bypass. Its cause remains separate from the observed
receive survey interruption.

The [2 January AO-73 field record](../_ref/satellites/AO-73/20270102-1043/README.md)
adds a complete 286.72 s word on a near-overhead pass. The ordinary GUI
decoded the Fort Worth web audio while the observed frequency residual
rose from roughly +1.9 to +3.2 kHz. It completed at the predicted local
boundary. In the [tracking IF comparison](../_ref/satellites/AO-73/20270102-1043/desktop/README.md)
the unchanged tuning journal succeeded with flat gain and missed with
an earlier HF filter response. That response is a proxy for the VHF IF.
Small additions of broadband noise also caused misses. Allow for site
and receiver differences when comparing a broadcast forecast to a
specific recording. The 6.7 dB forecast on this pass did not establish
that amount of extra noise tolerance at the web receiver.

The [AO-73 margin study](../_ref/satellites/AO-73/20270102-1043/margins/README.md)
repeated the full Fort Worth word with six new noise sequences. Native
replay completed 4/6 at 0.10 dB target loss, 3/6 at 0.25 dB and 0/6 at
both 1 and 3 dB. The ordinary five-calendar GUI completed a selected
0.254 dB measured case. Treat this as evidence of very little repeatable
headroom on one capture. A narrower power measurement also missed some
tone energy. Widening it from 20 Hz to 96–128 Hz raised apparent C/N₀ by
about 1.4 dB, still about 8.5 dB below the assumed Fort Worth model.
The remote antenna assumptions materially changed rise/set comparisons.
Retain separate estimates for the whole word, receiver acquisition and
local fade depth. Raw radio SWR codes and shared spacecraft PA samples
cannot assign a link shortfall to either leg or calibrate a fleet-wide
correction.

The [matched AO-73 receiver comparison](../_ref/satellites/AO-73/receiver-comparison/README.md)
found Alamogordo ahead of Fort Worth by 11.52 dB on the 28 December
evening 35 W word and 12.03 dB on 166 shared tone visits on 2 January.
Alamogordo was farther from the spacecraft on every one of those January
visits. These simultaneous comparisons favor a receive-path explanation
for the difference. Preserve site identity when using recorded margins.
Alamogordo lacked usable measurements on 58 January visits, so its
stronger tones cannot establish full-word reception.

The [AO-73 archive](../_ref/satellites/AO-73/README.md) places the weak
Fort Worth result in context. Its comparatively weak receive path is
the leading explanation for the repeated gap with Alamogordo. In the
[frequency and elevation checks](../_ref/satellites/AO-73/downlink-analysis/README.md),
Alamogordo still led by 11.55 dB on 85 January visits below 50° at
Fort Worth and more than 1 kHz from a previously seen local line.
Use the full Fort Worth recording to qualify that receiver's decoding
margin. Applying the site difference to every uplink or adding it to the
8.5 dB forecast shortfall would overstate what these data establish.

### Interference in recorded Matrix passes

In the [JO-97 comparison](../_ref/satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/interference.md),
a line stable in ground RF swept across the Doppler-corrected tone grid.
On the same 400 s recording the original single-window receiver missed DATA. Weighting
the spectrum using earlier observations or rejecting that measured line
recovered the full message offline. Both used assisted alignment.
The study includes tone crossings, missed messages, HF controls and
SO-131 sweeps that carried wanted information. These experiments do
not establish a universal notch frequency or a live link margin.

The [automatic line detector](matrix-modem.md#automatic-interference-suppression)
operates on receiver IQ after tuning. Tracking allows faster continuous
motion between spectral measurements. A line moving farther than the
full declared residual interval plus two detector bins gets a bounded
frequency lead to reduce tracking lag. This does not infer a transmitter's
location or relax the receiver's oscillator and orbit assumptions.
A discontinuity resets the tracker.

In the new replay the single-window search recovered the same word and
five quiet decisions using the built-in treatment. The six-window search
retained its original background estimator. Both needed the offline
frequency and time alignment. See [thresholds, controls and remaining
limitations](validation.md#matrix-interference-reception).

### What the recordings establish

The [seven-satellite comparison](../_ref/satellites/20270102-reception-margins/README.md)
separates the planner's reserve, measured SNR in a stated bandwidth and
additional SNR loss tolerated on the same recording. Use the whole word
to account for interleaving. Also check when the energy arrived and
whether the entire tone grid reached the receiver.

* [SO-50](../_ref/satellites/SO-50/20270102-replay/README.md) decoded in
  **Replay pass** with the full grid available. A higher SNR measured
  over a surviving subset of an earlier, filtered word did not predict
  successful reception.
* [ISS FM](../_ref/satellites/ISS/20270102-0419/README.md) produced a
  moving carrier and late tone energy without a GUI message. In the
  [equal-energy test](../_ref/satellites/20270102-reception-margins/iss/README.md)
  a steady signal decoded and a late-rising one missed.
* [SO-131](../_ref/satellites/SO-131/20270102-0404/README.md) recovered
  through a weak tail. [JO-97](../_ref/satellites/JO-97/20270102-0340/README.md)
  decoded on original and flat-response audio, then missed with a
  modeled IF response at similar measured tone SNR. Projected responses
  leave the actual radio's passband at satellite frequencies unverified.

The [follow-up replay](../_ref/satellites/20270102-satellite-reception/README.md)
examines that JO-97 miss alongside the Fort Worth AO-73 recording and a
synthetic SO-50 pass. Long, spread tones on a tracked linear transponder
can accumulate a small bias across the filter passband. The single-window
receiver compares the high and low background power at physical tone
positions with the median. Wider tone measurements have less noise
scatter, so a smaller persistent difference can trigger correction.
Earlier observations supply the bounded weights. This uses the same
Doppler track, frequency search and DATA cutoff. It cannot restore
information removed by a deep notch or an out-of-band signal.

### RS-44 acquisition replay

The [2 January 2027 UTC test](../_ref/satellites/RS-44/20270102-0150/README.md)
shows why **total residual error** matters. After Doppler and the RS-44
trim, Loveland still measured about −352 Hz and Arkansas about −992 Hz.
In the tracked Loveland replay, adding −3000 Hz put the signal about
352 Hz beyond the −3000 Hz search edge. That trial missed. Adding
−2640 Hz instead placed it near the edge and the [ordinary GUI](../_ref/satellites/RS-44/20270102-0150/desktop/README.md)
recovered the word. The same GUI recovered a +3000 Hz displacement
with [3.83 dB of added SNR loss](../_ref/satellites/RS-44/20270102-0150/analysis/README.md#sensitivity-of-the-desktop-replay).
These are individual trials on real web audio with modeled tuning and an
HF filter measurement. Keep site-specific errors separate from any
common satellite correction.

For the 1 January 2027 UTC pass, see the
[fixed-dial Loveland replay and TX reconstruction](../_ref/satellites/RS-44/20270101-wideif/README.md).
It uses the original 435.622 MHz web receiver audio and the recorded
orbit. The center traversed 10.115 kHz during DATA. That exceeds the
IC-7100's estimated 6.3 kHz of travel with the full ±3 kHz search.
The broader web receiver could stay on one dial. The IC-7100 follows
the predicted downlink from 435.635356 to 435.625241 MHz at Loveland,
keeping the modeled IF center near 12 kHz. During a split transmission,
both VFOs follow their respective Doppler predictions. A simplex
transceiver still cannot receive the return while keyed.
The [replay checks](building.md#rs-44-recorded-receive-checks)
keep the known tone reference on the scoring side.

The [26 December capture](../_ref/satellite/Astra-6.3/measurements/rs44-matrix-20261226/README.md)
includes local Doppler predictions and a −2600 Hz reference trim.
On the three overlapping words the original diagnostic residuals differed
by 1184–1215 Hz between receivers, roughly 2.75 ppm at 435.624 MHz.
The offset is consistent with different receiver references. The recordings
cannot uniquely separate local oscillators, dial timing, orbit error and
the two transponder legs. Do not turn either residual into a global trim
or broaden the live oscillator declaration to fit these SDRs.

Run these offline checks from the repository root.

~~~sh
cmake --build build/dev --target matrix_rs44_replay test_matrix_simulation
archive=_ref/satellite/Astra-6.3/measurements/rs44-matrix-20261226
build/dev/matrix_rs44_replay "$archive" NM 540 survey
build/dev/matrix_rs44_replay "$archive" NY 540 survey
build/dev/matrix_rs44_replay "$archive" WV 540 survey
build/dev/matrix_rs44_replay "$archive" NY 540 1615 control
build/dev/matrix_rs44_replay "$archive" NY 540 1615
build/dev/matrix_rs44_replay "$archive" NY 540 0 compare
build/dev/matrix_rs44_replay "$archive" NM 540 406.25 compare
build/dev/matrix_rs44_replay "$archive" NY 540 1615 compare
build/dev/test_matrix_simulation --satellite-carrier
~~~

The optional tool decodes the archived ADPCM, tracks stepped USB dials
against each site's orbital table and low-passes the nominal center at
1925 Hz before digital recentering. Missing leading NM samples are zeros
in memory only. There is no synthetic tail. The 540 seconds include all
four scheduled word boundaries in NM but only part of the quiet interval.
The tool fixes the original 145.981 MHz uplink and 435.624 MHz downlink
independently of today's Auto pair, along with the field profile,
UTC addressing and Public Amateur FEC 0.
It takes no expected payload. **survey** repeats the ordinary ±291.16 Hz
receiver independently every 250 Hz from −1750 to +1750 Hz on recorded
IQ only. Each result belongs to its own trial. Overlapping detections
do not count as independent words. This diagnostic sweep is absent from
the GUI and its processing budget. **control** disables satellite carrier
tracking and the associated interference treatment.

At the nominal center none of the three sites admitted DATA. The NM
survey recovered words 2 and 3 at a residual of about +406 Hz. NY
recovered words 2–4 at about +1625, +1609 and +1578 Hz. WV had no
accepted words. At +1615 Hz in NY the unconditioned control missed all
three. The archived, separately assisted NM experiment used a much
narrower search and offline interference suppression to recover all four.
The first word was partly missing when the SDRs joined. No single
recording established the entire message and five quiet slots. These are
retrospective checks on one transmission. Indoor margin and the cause of
each receiver's error remain unmeasured.

Applying the temporal normalization unconditionally lost an 8 dB-Hz
clean-channel decision in a paired simulation. Checking for a colored
spectrum first preserved the decisions and scores in 16 paired weak
clean trials at 8–14 dB-Hz. A fixed interfering tone defeated the
unconditioned control at both +280 and −280 Hz in two 24 dB-Hz trials.
The conditioned receiver decoded both. The near-threshold regression
uses the exact paired input from the missed case. These deterministic
cases test acquisition and completion, without estimating a general
detection rate.

**compare** runs off/on/on/off on one converted excerpt. Both sides
declare a 2 Hz/s slew, making the continuation predictor ineligible with
122.88 s words. The search radius stays unchanged. An earlier version
also normalized every look when the gate was closed. Its paired mean
was about 6% slower on nominal NY and 11% slower on corrected NM, though
that earlier control also disabled continuation. The current path
skips that work, shares the three-bin sums, and refills the ordinary
integrator before returning to it. On a Ryzen 5 PRO 5650U with 15 GiB
visible RAM, GCC 14.2 Release, native CPU projections and two receiver
workers, the two measurements per condition gave these elapsed ranges.

| 540 s input | Ordinary | Adaptive | DATA words |
|---|---:|---:|---|
| NY nominal, unsuccessful search | 854–884 ms | 880–885 ms | 0 on both |
| NM +406.25 Hz | 365–366 ms | 355–370 ms | 2 on both |
| NY +1615 Hz | 844–860 ms | 248–259 ms | 0 ordinary, 3 adaptive |

The timer covers receiver construction and IQ processing, excluding
archive conversion and digital recentering. All runs had zero input
gaps. Successful acquisition changes subsequent work. These timings
do not establish a hardware ceiling, GPU performance or a speedup for
general inputs.

### RS-44 near-zenith pass at Cedar Park

The [1 January 2027 pass archive](../_ref/satellites/RS-44/20270101-0125/README.md)
preserves the Texas station record, 15 external web-radio recordings,
timestamped packet maps, tone measurements, SNR plot data and GUI reception
evidence. RS-44 culminated at 76.51°. The station scheduled the 491.52 s
DATA train with Auto transmit power and no courtesy reduction. The opening
setting was 32.5 W and the model reached 50 W near the peak. Forward power
was not measured.

Colorado and West Virginia covered the whole pass. New York also covered the
complete transmission. Colorado's expected-tone SNR averaged +13.1 dB in the
minute around culmination. At the same modeled 35 W and 40–50° Cedar Park
elevation, the rising arc measured +16.5 dB and the setting arc +0.4 dB. A
simple two-leg distance model predicts about 6.3 dB of the difference.
Bearing and receive elevation also changed. Polarization, interference and
satellite rotation can affect the result. The remainder cannot be assigned
to the Cedar Park vertical, trees or terrain. These relative SNR
measurements have no absolute power calibration.

The [reconstructed link budget](../_ref/satellites/RS-44/20270101-link-budget/README.md)
explains why the archived TX footer's +41.3 dB was misleading. It used
the waveform reference. The scheduled Cedar Park return had 23.2 dB
minimum modeled margin, including 13 dB reserve. Substituting the actual
web receivers' geometry, the original flat-gain model exceeded the
full-word tone estimates by **18.17 dB at Loveland, Colorado** and
**26.57 dB at Highland, New York**. The free-space terms checked out.
Unmeasured TX efficiency, relay gain, antenna patterns and receiver noise
prevent a unique correction. Applying the [Auto vertical model](#antenna-gain-and-station-loss)
at both ends [reduced the excess](../_ref/satellites/RS-44/20270101-link-budget/AUTO.md)
to 1.01 dB at Loveland and 14.49 dB at Highland on this same word.
The worst part of the original Loveland booking falls 5.00 dB short
of the requested reserve under Auto. These two observations cannot
establish a fixed loss for another station or spacecraft.

The station was simplex and could not receive its own live downlink. In a
calibrated, normal-speed replay of Colorado audio after the pass, the
ordinary GUI displayed the exact ten bits for `ab3pi` at the matching UTC
address. The GUI used a receiver trim of −2920 Hz, adding the measured −320
Hz for this recording to the −2600 Hz default. Its score exceeded the cutoff
narrowly. Auto switched to survey with 117 s of DATA left. The 2×
default-trim replay and both completed manual-dial comparisons yielded no
word. This one post-pass decode does not establish live reception,
unassisted default acquisition, repeatability or five-quiet-slot completion.
A later recording exception followed the DATA and pass-end decisions. The
capture writer reported no missing blocks, samples or events. Receiver
input-gap flags and writer loss counts are separate counters. Interpret them
alongside a comparison of the recorded frames with the delivered audio.

Long tones can outlast the IF tracker's 2.048 s short history. For a
general linear-relay calendar with a longer tone, the tracker looks for a
peak that stays within one fine frequency bin over six consecutive
8,192-sample views at 48 kHz. The 1.024 s of evidence helps separate a
held position from a crossing carrier in the Doppler-corrected band. An
Auto bank that also contains shorter tones retains the fast acquisition
path when there is no recent held train. All calendars must bound
residual drift to about 6.87 Hz/s or less for this discriminator. That
is one 5.859 Hz bin over the five intervals between the six views.
Faster or unspecified motion keeps the existing search. This steers the shared mixer.
The DATA receiver still has to find the address and clear its own cutoff.
The [matched Colorado replay](validation.md#rs-44-receive-and-transmit-evidence-1-january-2027-utc)
recovered the word with the default tuning difference reproduced. Leave
other sites' trims independent of the Colorado measurement.

In that trial, selecting RS-44 and 480 s of pass use kept the 491.52 s
profile active through the last tone. [Auto reception](#automatic-observation-between-matrix-windows)
now protects the full guarded local pass. For another field run, check
visibility at both sites and allow for the actual grid opening.
Enable [Log TX](#log-a-scheduled-transmission) at the sender and
[Record pass](#record-a-public-matrix-pass) at each receiving station.
Keep the original web SDR streams and their own timestamp and tuning maps.
Use [Replay pass](#replay-a-saved-matrix-pass) to recheck a saved GUI
capture. Keep modeled power, raw meter
observations, listener packet timing, display estimates and relative SNR as
distinct evidence. Do not attribute an antenna or terrain effect without
matched controls.

## Import and save local predictions

Choose **Satellite Predictions → Files → Open file…** for a local Gpredict `.sat` file,
two- or three-line elements, or an AMSAT GP KVN file. Alternatively paste text and
choose **Import paste**. Only cataloged objects are updated. Invalid input
is rejected without replacing the existing set. The tab warns when elements are more
than seven days old or in the future. A fresh TLE is generally preferable to
an extrapolation of an old one.

New elements update positions and Doppler. They carry no payload status.
Check the [mode-specific operating guidance](../_ref/satellite/Astra-6.3/operating-requirements.md)
and the operator's latest notices. The application never fetches them.

Matrix, Legacy, Screensaver and Satellite Tunnel read the same local directory.
Validated one-satellite imports staged on **Satellite Predictions → Files** are available to the
other modems in the same application session. Use **Save predictions** to keep
a staged import or **Reload predictions** to discard it. Automatic observation
saving does not commit a staged import. Each running satellite modem refreshes
its own active orbit state before using a new element.

On Linux the directory is
`~/.local/share/datapump/satellites-predictions` unless an absolute
`XDG_DATA_HOME` replaces `~/.local/share`. On macOS it is
`~/Library/Application Support/datapump/satellites-predictions`, and on
Windows it is `%LOCALAPPDATA%\DataPump\satellites-predictions`. The editor
abbreviates the home directory as `~/`. Use local storage with hard links.
Avoid network drives, automounted shares and redirected home directories.

### Get published elements or import a single satellite

Run the [standalone Bash script](../update-satellite-predictions.sh) on
Linux or macOS. With no arguments, it requests the full built-in catalog
from the AMSAT GP bulletin, then queries CelesTrak for any satellite missing
from that response or older than the built-in orbit.

```bash
./update-satellite-predictions.sh                    # Refresh all built-in satellites
./update-satellite-predictions.sh --no-rebuild       # Save prediction files only
./update-satellite-predictions.sh received.tle       # Local TLE file
./update-satellite-predictions.sh received.kvn       # Local GP KVN file
./update-satellite-predictions.sh - < received.tle   # Standard input
```

The script carries its own list of the 12 required NORAD numbers. The
default network command needs `curl` and requests their records from the
AMSAT bulletin, followed by individual CelesTrak queries for missing or
older orbits. Beside a matching `datapump-gui` or `pump`, the script calls
the binary's headless `--orbit-update` mode. This works on Linux and macOS
with Bash and `curl`, without a compiler or source checkout. Source
responses pass through the offline numeric parser and only validated values
are retained. A failed download, invalid reply or incomplete catalog stops
the update before either file is published. The timestamped `-TLE.tle`
and `-OMM.kvn` pair holds all 12 satellites. Local file or stdin imports
work offline for one or more satellites. Existing local prediction files take
precedence over built-in records.

Older binaries without `--orbit-update` support need a matching
`datapump-orbit-update` helper or a newer application build. In a writable
source checkout the script can compile its native helper when needed, update
the generated initializer
[`src/satellite/elements.inc`](../src/satellite/elements.inc), and invoke
`./build.sh`. This rebuilds the normal `build/dev` profile. If the include
is already current, the build still runs so an earlier incomplete build can
be retried. Without source, the script saves local files only. Use
`--no-rebuild` to skip a source-tree build. A rebuild failure is reported
even though the complete prediction pair has already been saved.

Run the updater manually when you need a new publication.
[AMSAT](https://orbdata.amsat.org/) asks automated clients to download once
or twice a day, a few minutes after 00:00 or 12:00 UTC.
[CelesTrak](https://celestrak.org/usage-policy.php) limits each GP query
to once per two-hour update.

For a single satellite received over HF, place the two intact 69-character
lines with checksums in a plain text file. A name line is optional. Run the
local command above to generate both formats, or put the file directly in
the predictions directory as `2026-12-25-18_03-TLE.tle`, substituting the
actual UTC update time. A standalone `2026-12-25-18_03-OMM.kvn` works too.
Use a new stem for a different update. Only matching companions should
share one stem. Check the source and element epoch yourself. A checksum
cannot establish authenticity or freshness.

The updater discards names and descriptive fields and regenerates both
files from validated numbers. Limits include 4 MiB per file, 8,192
records and one entry per catalog number. AMSAT placeholders with
`None` for every orbital field supply no orbit and are skipped. A partial
record, duplicate ID, bad checksum, unsupported theory or empty result
fails the update before publication.

### Precision and its limits

Matrix, Legacy, Screensaver, Satellite Recovery and [Satellite Tunnel](satellite-tunnel.md#offline-prediction-maintenance)
start with the [shared orbital records](../src/satellite/elements.cpp).
The 31 December 2026 refresh uses **30 December UTC epochs** for all
twelve spacecraft. The [AMSAT GP bulletin](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn)
supplied eleven, including ISS, SONATE-2 and SO-131. [CelesTrak](https://celestrak.org/NORAD/elements/gp.php?CATNR=62391&FORMAT=KVN)
supplied LASARsat (62391), which was absent from the bulletin.
All twelve retain extra GP digits alongside their TLEs. For example,
the ISS eccentricity is 0.00064118 and rounds to 0.0006412 in the TLE.
SONATE-2 has a receive-only CW reference in the shared Matrix and Legacy
catalog. Its packet operation remains in Satellite Tunnel. A single local
orbit update applies to every user of that orbit.

The rotating KVN files used for the built-in 31 December 2026 refresh
were retrieved at 04:50–04:51 UTC. Their SHA-256 digests were
`91d4ed5adcb3bb7b375e216325bec9bfb6bab407efd19507781817b9dc5cbdc8`
(AMSAT) and `e51af76f42db435c88b31988485324d41f664f3fdf2f8955b83a0d326022adc5`
(CelesTrak). This is a dated snapshot, not an assertion that those feeds
remain the newest available records. The [25 December snapshot and historical
comparisons](../_ref/satellite/Astra-6.3/compiled-catalog.md#25-december-2026-shared-gp-refresh)
document the earlier publications.

The `-OMM.kvn` file uses the [AMSAT GP key/value format](https://orbdata.amsat.org/)
with OMM keywords, Earth, TEME, UTC and SGP4. This is a numeric subset.
Software that requires a complete CCSDS message with descriptive metadata
may need the TLE instead. The same SGP4 model uses the available numeric
precision directly, including the epoch and BSTAR drag term. Converting
a TLE to KVN cannot recreate missing digits. The pair must be representable
as TLE, including its 1957–2056 epoch convention and numeric or Alpha-5
catalog number through 339999.

The [orbit test](../tests/test_satellite_orbit.cpp) compares two AMSAT
records obtained on 2026-12-25 with the same records rounded to TLE.
The table gives the distance between the two SGP4 positions at identical
UTC instants, measured in the same local Cartesian frame.

| Satellite | At epoch | After 7 days | After 30 days |
|---|---:|---:|---:|
| RS-44 | 0.27 m | 0.19 m | 0.27 m |
| JO-97 | 0.00 m | 3.77 m | 70.24 m |

This quantifies only rounding. Neither trajectory is a measured position.
Atmospheric drag changes, maneuvers and uncertainty in the original fit
remain. These examples give no basis for lengthening the update interval.

### Offline forecast uncertainty

A week-old orbit can be useful when the receiver knows where to look.
[Replaying older publications against later ones](../_ref/satellite/Astra-6.3/forecast-aging.md)
supports slower initial growth for AO-7, RS-44 and FO-29 within their
observed orbital ranges. For example, at seven days the RS-44 scenario
allows 2.13 km of displacement, down from 8 km. By four weeks it allows
19 km. For JO-97, AO-73, TO-108 and SO-50, the same study found much
larger excursions. Allow wider searches and refresh those elements often.
The seven-day warning remains a prompt to check the source.

Near rise and set, a small change in viewing direction can affect the
received frequency even when moving the satellite along its track makes
little difference. For the characterized orbits the receiver uses the
larger of the phase estimate and an estimate allowing for displacement
in any direction and a change in orbital velocity.

A fresh local publication can show that the previous forecast was off.
On loading the history, the receiver compares the two orbits at the
later epoch. Disagreement can widen the allowance for that satellite
alone. This comparison adds no file and makes no change to the published
orbit. The built-in estimates work with no local history.

**Orbit RX** uses the residual spread of a supported direct-beacon fit
when available, including the error on later verification passes. The
receiver already tunes to the fitted path. It does not charge the entire
correction again as uncertainty. A missing or ambiguous estimate retains
the bounded search. The **Fit** number in the satellite list still shows
the difference from the raw orbit.

These estimates guide listening. They give no probability of contact.
Generic sensitivity uses 1 km at epoch plus 1 km per elapsed day.
This can seriously underestimate errors after maneuvers, particularly
for the ISS or a station-kept spacecraft such as QO-100. Check the latest
published orbit before relying on visibility or planning an uplink.
Neither the passive correction lifetime nor the transmit overlap checks
are extended.

### Save, reload or undo changes

The application reads local predictions at startup. On Screensaver,
**Automatic File Saving - Satellite Predictions and Web of Trust** starts
checked. No automatic writes occur on Screensaver. Choosing a modem from
there with the box checked saves eligible live updates already in memory
and enables future saves. This also permits Legacy to
[save accepted public keys](legacy-modem.md#sign-text-and-exchange-public-keys).
Launching directly into a modem keeps saving off until you make that choice
on Screensaver. Returning to Screensaver pauses saving. Uncheck the box
before leaving to keep updates in memory.

When a later pass confirms or retires a live direct-beacon fit, the
satellite panel can save the changes using the same prediction files as an
explicit save. A station edit alone, an unsaved orbit import, simulated
results and relayed traffic are excluded. Both satellite panels skip an
identical update already on disk. Check the station and elements first.
Changing the station or receiver invalidates earlier fits. Turning saving
off pauses future automatic writes and leaves existing files intact.

On **Satellite Predictions → Files**, use **Save predictions** once for
Matrix, Legacy and Satellite Tunnel. Apply Legacy station edits first.
The latest applied station takes precedence. Saving does not require a
return to the originating modem or enabling automatic file saving.

* **Est km** estimates displacement of the published orbit at review time,
  before local corrections. It uses the forecast aging model and any
  larger disagreement between publications. It is a search allowance,
  not a measured position error.
* **Beacons** and **Tunnel** each show retained samples / passes. The
  first column combines compatible Matrix and Legacy beacon measurements.
  Tunnel counts complete arcs for its pass total. Counts alone cannot
  validate a prediction.
* **Validated UTC** gives the latest available successful phase or orbit
  check for that parent, to the minute. A dash means none is available.
  Check the operating modem for applicability at the current receiver.
* **Unsaved** identifies imports, measurements, phase changes, checked
  orbits and retirements. The summary above the table also flags station
  changes. Reviewing the page does not write files.

The shared editor installs imports before dependent observations. A change
to one parent invalidates its old evidence only. Direct measurements merge
only for the same parent, site, radius and receiver. Checked orbits keep
their original receiver scope and validation rules. Simulation, message
content and relative FT tracks stay out of the files. Each publication,
station change or learning event is independent. A partial failure can
leave earlier events saved. Check the remaining changes and retry after
resolving the reported problem. Saving again without changes writes
nothing. A new orbital publication consists of `-TLE.tle` and `-OMM.kvn`
companions. Station changes and local corrections remain separate
`.satpred` events, marked `DATAPUMP-STATION 1` or `DATAPUMP-LEARNING 2`.
The reader also accepts older `DATAPUMP-SATELLITES 1` snapshots and
`DATAPUMP-LEARNING 1` files. Older programs that only scan for `.satpred`
files can import the new TLE manually.

A saved direct-beacon adjustment estimates a local time shift and rate
against one orbit. It cannot replace the parent elements. Learning files
retain their full numeric precision,
station and receiver context, and bounded direct-beacon observations.
They bind to the catalog number and a local SHA-256 digest of the exact
parent orbit. The digest uses the canonical GP KVN when extra digits are
available and the concatenated 69-character lines for ordinary TLEs.
This prevents reuse of a correction for another fit even when the two
orbits round to the same TLE. For a phase correction, the two standard
files under `references/` contain the exact parent at their respective
precisions. Their stem matches the learning event. Only the local
`.satpred` can represent the station-specific time shift and rate.
A simultaneous orbital publication already supplies the pair. A station
edit alone has no orbit to export.
Keep station, learning and older snapshot files private. They can contain
coordinates, receiver fingerprints and observation history. For complete
orbits fitted from observations, see [Recovery exports](satellite-recovery.md#export-a-recovered-orbit).

On load, Data Pump starts with bundled elements and replays updates in
UTC filename order. Within a minute the stem `YYYY-MM-DD-HH_MM` comes
first, then `YYYY-MM-DD-HH_MM-001`, `YYYY-MM-DD-HH_MM-002` and so on.
Modification times have no effect. The last valid update for **each
NORAD ID** wins even if its element epoch is older. A later RS-44 TLE
supersedes an older precise RS-44 orbit and leaves JO-97 alone.

- Matching companions form one event. The precise record drives propagation
  if it rounds to the TLE orbital fields. Either member works alone.
  A malformed file is skipped with a warning. If both files are valid
  but disagree, that satellite retains its earlier orbit and the other
  satellites still update. Check the warning before choosing which file to keep.
- A changed orbit invalidates earlier fits for that satellite. Repeating
  the same orbit preserves them. A learning event replaces the affected
  satellite's history and cannot install an orbit. A station, radius or
  receiver change invalidates incompatible observations. Identified
  measurements take precedence over older ones without a receiver binding.
- To undo a publication, move both companions outside the directory. To
  test one representation, move only its sibling. To supersede a bad
  update, add a later file for the affected satellite. Keep earlier files
  needed by other satellites. The newest file alone is generally incomplete.

Both live schedulers watch the local directory at roughly two-second
intervals. They update the affected spacecraft separately, preserving
compatible in-memory work and pending operator edits. They recheck the
files before committing a live transmission. Matrix recomputes an armed
plan if the selected geometry changes more than 30 seconds before opening.
Check the revised time. A change during preflight can cancel the launch.
Legacy requires a fresh split after a change. Neither switches geometry
during playback. Even a revision at the same epoch with the same rounded
TLE can invalidate a plan.

For an explicit reset use **Satellite Predictions → Files → Reload predictions**.
Reload replaces unsaved prediction and station edits. Save anything you want to keep first. Finish or cancel
any pending Matrix transmission before reloading.

### Automatic observation between Matrix windows

With **Track Matrix**, **Live audio** and a paired **IC-7100 USB**, use
the defaults for **Pass use** and **Relay gaps**. Developer mode shows them
as **Auto · 50%** and **Auto**. The shared **Satellite Predictions → Satellite Matrix**
source selector offers **All signals**, **Spacecraft references** or **Relay traffic** for passive surveys.
This choice is shared with Legacy’s **Maintain predictions** operation. Outside Matrix
windows, the radio rotates through **all enabled, tunable LEO plans**,
even when you pin one relay for Matrix. A pinned receive-only reference
has no Matrix window. Track Matrix keeps listening to that reference
until you change targets or operations. During overlapping relay
passes it can leave an RS-44 beacon, check JO-97 for FT4, then return for
Matrix reception. **Pass and radio** identifies the current survey and
receive dial. A single receiver can miss a burst while it visits another
frequency.

For every eligible scheduled relay, **Auto · 50%** protects the full
predicted local pass above 5° against survey retunes. The percentage
sets the [public DATA duration](#pass-duration-and-matching). The sender
and receiver can reach peak elevation at different times, as in the
[Cedar Park to Loveland pass](#rs-44-near-zenith-pass-at-cedar-park).
Even the first word may require the receiver to stay on channel well
past its own peak before there is a DATA decision to hold.

Each end gets 15 seconds plus the local rise-time uncertainty and the
estimated phase error for a peer using seven-day-old published elements,
rounded up to whole seconds. New acquisition still requires a predicted
elevation of at least 0°. Relay selection, band limits, individual opt-in,
AO-73 thermal checks and AO-7 sunlight and paired-mode rules still apply.
Without a shared calendar, Matrix keeps the eligible visible relay for
reception. One receiver can miss another overlapping pass. Longer
protected intervals leave less time for background observations.

After DATA, the receiver can retain the channel through the bounded pass
tail while waiting for five scored quiet slots or a
[qualified pass end](#completion-at-pass-end). Survey audio and elapsed
time cannot supply these observations. The transmit reservation stays
unchanged and takes priority starting 30 seconds before launch. Physical
playback preparation can take the receiver off the air up to ten seconds
before the opening.

For full-time observation choose **Maintain orbits** on Matrix or
**Maintain predictions · RX only** on [Legacy](legacy-modem.md#live-satellite-operation).
In these dedicated modes, **Auto** rotates among eligible LEO plans and a
pinned target limits the survey to that plan. Confirm the station position,
radius and UTC clock first. The receiver must be identifiable by its USB
serial number. Observation requires no transmissions, network access or
automatic file saving.

The survey visits each source separately. Priority depends on visibility,
time since the last visit, orbit uncertainty, elevation and recent activity.
An ordinary visit lasts up to 24 seconds for CW or telemetry, 38 seconds
for intermittent carriers, 45 seconds for FM and 33 seconds for an FT
window. A blind FM search tries the next tile after 16 seconds of silence.
When predicted displacement exceeds 8 km, two missed FM visits also
trigger this shorter dwell and every third visit can search the full
Doppler range, one tile at a time.
The survey revisits recently heard FM frequencies more often while
continuing to check the other modes. The longer visits allow several
bursts despite an interruption.
A detected reference can extend a visit to 65 seconds and a decoded FT
signal can extend it to 68 seconds. Matrix can interrupt any visit. Repeated misses widen the
search while retaining regular visits near the expected frequency. If
the forecast has aged enough to put visibility in doubt, gaps between
predicted passes also allow fixed-dial searches across the Doppler range.
A visible pass normally preempts a silent blind search. If predicted
visits produce three minutes of uninterrupted silence, one complete
blind visit can check a frequency that has waited at least 45 minutes.
This lets the receiver look beyond stale forecasts even during
overlapping passes. Protected Matrix work still preempts the search.
The receiver keeps separate
positions in its predicted and blind sweeps. Blind passband visits step
through absolute downlink frequencies at most 1.8 kHz apart, including
the Doppler limits and known relay displacement. This avoids repeatedly
missing the same strips of spectrum when passes interrupt the sweep.
Blind CW visits use overlapping centers at most 700 Hz apart, including
the full displaced RS-44 range. On a confirmed falling arc, the tuner can
move the filter to keep the carrier in view. The fitter still receives the
original measured RF. The search displacement never becomes a saved trim.

| Signals | What can improve |
| --- | --- |
| RS-44, AO-7 A and B, FO-29, LASARsat and SONATE-2 CW | A moving reference can support a [direct-beacon correction](#passive-recovery) and a local orbit estimate. |
| AO-73 and historical JO-97 BPSK, TO-108 at 145.910 and 145.890 MHz, ISS and SO-50 FM including SO-50's alternate channel | Each frequency has its own motion history. A stable center can support a local receive estimate. Modulation, intermittent operation and the narrow USB filter can prevent a usable measurement. |
| SONATE-2 FM packet carrier at 145.825 MHz | A sparse sequence of moving carrier bursts can support its own local receive estimate, even when no ISS prediction is available. If an available ISS orbit explains the same changing Doppler, the shared burst is excluded. A checked SONATE-2 orbit uses a narrow measured-intercept range for renewal. Bursts outside it may start a separate acquisition sequence, but cannot vote against the checked orbit. |
| FT4 and FT8 on linear relays | The survey revisits the usual calling window and steps across the rest of the passband in overlapping windows. [Independent caller tracks](#learn-from-other-stations-without-a-beacon) can support a local timing correction even if the spacecraft beacon is silent. |

The survey also visits the [ARISS downlinks](https://www.ariss.org/contact-the-iss.html)
at 145.800 MHz for voice, 145.825 and 437.825 MHz for packet, and
437.550 MHz for SSTV, alongside the 437.800 MHz repeater. These are
possible sources of moving FM centers. Availability depends on the station's
operating mode. No packets or images are needed, and the additional receive
frequencies do not create transmit presets.

The [SONATE-2 operator](https://www.informatik.uni-wuerzburg.de/index.php?id=260207)
describes sporadic CW operation at 145.840 MHz. This frequency overlaps
[JO-97's historical BPSK telemetry](https://www.arrl.org/w1awbulletinssatelliteissue?code=ARLS010&issue=2018-12-11).
A measurement that also fits a visible JO-97 orbit cannot train SONATE-2's
CW reference. Its CW and 145.825 MHz FM packet-carrier histories remain
separate. Matrix, Legacy and Satellite Tunnel check the available competing
geometry before learning. For the packet carrier, a missing ISS orbit does
not block SONATE-2 learning. When both trajectories are available, the survey
compares their Doppler motion across the burst instead of rejecting a signal
from frequency proximity alone. A broad search candidate must first show a
coherent five-burst shape. It stays separate from the evidence that checks or
renews an existing prediction. These frequency and motion ranges are
engineering screening rules. They are not calibrated probabilities of
spacecraft identity.

The FM and BPSK monitors analyze one second of USB audio at a time.
They can remove a dominant steady tone before estimating the center.
FM tracking compares four quarter-second measurements to distinguish
rapid, smooth Doppler from a sudden change of channel. A gap starts
a new measurement, so a short burst can be useful without a continuous
transmission. A center is evidence of motion only after checks across
multiple measurements. It cannot establish the identity of the emitter.

**Unverified search only** is a temporary way to aim the survey when a
predicted pass is badly displaced. A measured FM or BPSK center can guide
the current dwell. The tuner moves the expected tone 250 Hz to the
opposite side of the filter midpoint. A later reading must move by at
least 32 Hz in audio in the expected direction. This prevents a fixed
audio artifact from following the dial and imitating Doppler. The measured
RF must also agree before the survey can try that timing again.
A checked orbit can become inaccurate before its expiry. When a new
FM or BPSK center differs by more than 150 Hz from that same reference's
checked prediction, including its measured frequency bias, the survey
tries this test while the signal is still in the filter. A successful
test can guide the next visit. The receiver keeps checking the original
forecast as well. A single burst cannot replace a validated orbit.
A separate search fits a unique falling arc
while allowing a constant frequency bias. Such hints expire within a day.
They cannot move a scheduled pass, set the clock or update a saved orbit.
The original forecast and independent blind sweeps remain available.
A productive blind visit can finish its short arc when another survey
target rises. A protected Matrix reception or transmit window takes
priority over either survey visit.
Brief glimpses remain available to complete a pass. When the six-pass
history fills, an incomplete older pass gives way ahead of a complete one,
regardless of how well any observation agrees with a prediction.

**Checked RX orbit** means the receiver has tested a new local trajectory.
For **Exact site** or a **5 mile** radius, the native fitter can refine
six orbital elements from five or six passes of one moving reference.
It estimates a constant frequency bias on the training passes, then checks
both later passes without adjusting the bias. Each check must improve the
previous prediction by more than 1 Hz and have at most 15 Hz RMS error.
When either check already fits a published orbit within half a spectrum
bin (about 3.9 Hz), the survey retains the published elements. This limits
the effect of small transmitter frequency changes on the orbit fit.
Within the spacecraft's wider [receive-only horizon](satellite-tunnel.md#prediction-confidence),
an expired orbit can still suggest where to listen and provide starting
values for a new fit.
Rejection removes that hint. The hint cannot extend the validity of
the operational predictions.
The fitter checks both later passes against the active forecast. A change
of receiver, site, publication or time reference invalidates the search
history for affected satellites.

When training spans more than two days and the first zero-drag fit fails,
the shared solver tries the parent’s fixed positive BSTAR up to 0.001
before the wide phase search. For high-drag publications above 0.0002
that retry starts after one day. Four well-sampled training visits can
support a separate [publication-constrained drag estimate](satellite-tunnel.md#offline-maintenance-checks)
within 40% of the original value, capped at 0.001. Both later passes
must improve independently to under 10 Hz RMS. A local fit cannot
move the original bounds.
With four training passes spanning at least two days the fitter can also test
an effective drag term, retaining it only with additional improvement on
both checks. Two fresh passes can confirm a good trajectory again. Poor
agreement can retire it sooner. The starting lifetime is seven days for
RS-44, AO-7 and FO-29, or two days for other LEOs. A longer independently
tested interval can extend this within the shared displacement estimate.

**Short-term RX fit** helps the receiver keep listening through a rapid
change in apparent orbital rate. When ordinary fits fail, four training
passes spanning at least six hours can support a temporary signed
curvature estimate. Both later passes must independently improve on the
published and zero-drag predictions. The estimate lasts at most one
quarter of the training span or six hours, whichever is shorter. With
less than 3 Hz RMS on the training data and each check, it can last
up to the training span, capped at 18 hours. Three bad checks at least
four seconds apart on that reference retire it early. It stays in memory
and cannot become a saved orbit, seed the next fit, authorize a clock
adjustment or change transmit scheduling.

See the [cold-start and shared-radio tests](../_ref/satellite/Astra-6.3/forecast-aging.md#cold-start-and-mixed-signal-replays)
for the measured limits of this strategy, including large ISS changes.
See [Auto clock](legacy-clock.md) for the separate timing requirements.

Both live schedulers prefer a current, independently checked whole orbit
for the same parent, station, radius and receiver. The replacement already
includes the change in trajectory. The scheduler never applies the parent
phase correction on top. Otherwise the current direct-beacon adjustment
can refine the published elements. Auxiliary phase fits and relative FT
tracks can help the receiver find signals. They stay in memory and cannot
change the uplink, arm a message or trigger an automatic reply.

**Review and reuse.** The status lists the assumed identity, station and
time since validation. **Save predictions** publishes checked fits as
matching TLE and precise GP KVN files in a dated folder under `observed/`.
With [automatic saving](#save-reload-or-undo-changes) active, new checks
also go there. A separate numeric context file binds both companions
to the source, verification time, station, receiver and original orbit.
Only complete matching events qualify. A failed later check can retire a
saved fit. To remove an event, move its entire folder out of `observed/`.
During reception, Data Pump checks the companion names, sizes and
modification times every two seconds. Removing or damaging a companion
invalidates that event. The next eligible older fit for that satellite
can then be used, subject to the same expiry and rejection checks.
A new publication for that spacecraft invalidates the previous local fit.

Within one running application, checked orbital fits and validated direct
beacon phase corrections also follow the operator between compatible modems
when saving is off. Matching requires the same receiver, coordinates,
altitude, station radius and numerical parent, including precision beyond
TLE resolution. Changing the station or replacing the source cannot transfer
the old calibration. The read-only viewer may use the last checked station
without opening its own radio. A checked orbit supersedes the parent phase
correction. Carrier bias stays on its measured frequency. Temporary search
curves, pending trials and receive histories remain local to their learners.
Separate running copies share results only through the files.

Use the TLE or KVN alone for other software. Keep the local context
private. The ordinary catalog loader ignores `observed/`, `references/`,
exports and simulations. A fit to local Doppler can still identify the
wrong spacecraft or predict a distant path poorly. Check another pass
before relying on it.

The default-on **Auto clock** preference on Screensaver lets the receiver
use [satellite timing](legacy-clock.md#automatic-satellite-clock-adjustments)
from independent FT callers while an OS clock change is pending. The
survey applies the estimate to both the Doppler prediction and the
observation timestamp. Track Matrix uses it for receive geometry and the
[UTC address search](matrix-modem.md#utc-addressing-and-acquisition). It leaves the transmit calendar
and the on-air ciphertext unchanged. A steady spacecraft carrier can
improve orbit predictions without providing any UTC slot information.

If the operator clicks **Clear received** during the three-hour review,
Matrix discards the pending timing estimate and abandons a partial receive
that used it. The next capture uses the current system clock. Clearing
received data in either satellite modem also clears the shared timing
evidence. Save wanted messages first. Auto clock remains enabled and fresh
observations may begin a new three-hour review. A clock adjustment already
completed is not undone, and the daily update limit remains in force.

If a timing estimate appears or disappears, the survey checks whether
the observation times still agree with elapsed time. When a correction
changes by more than 200 ms and the time bases disagree beyond the
200 ms and 50 ppm allowance, the survey starts fresh training. It
discards queued samples and incompatible local fits from that session.
Published elements and files remain intact. A system clock adjustment
which takes over the same correction preserves the dated history.
The native `satellite_passive` test acquires ±2.5 seconds of correction
after two simulated RS-44 passes, trains on five fresh passes and checks
the next pass before using any of its measurements.

An always-on receiver still needs enough independent passes. If the orbit
changes abruptly or signals disappear for too long, load fresh elements.
The [year replay](../_ref/satellite/Astra-6.3/forecast-aging.md#one-year-of-passive-maintenance)
measures this method with synthetic observations and archived elements.
The [shared-radio replay](../_ref/satellite/Astra-6.3/forecast-aging.md#shared-radio-constellation-replay)
tests competing passes and outages on one simulated receiver.

### Passive recovery

The passive recovery path can estimate a bounded local phase correction from
candidate direct-beacon measurements. Automatic USB control supplies
the dial history. With enough room in the filter, **3 s dial hold** means
that the receiver holds the physical dial for a direct beacon while software
continues correcting Doppler. This reduces tuning interruptions and gives
a moving signal time to change pitch relative to a local audio tone.

The live listener compares the absolute RF track with the predicted
trajectory and checks for stationary RF and fixed audio interference.
It gives more weight to persistent peaks when many weaker lines appear
around a keyed signal. Slow motion or very sparse marks can leave several
explanations indistinguishable. A decoded Morse identifier helps identify
the source but cannot calibrate either oscillator by itself. Repeated
consistent moving peaks can recenter just that beacon's receive window for
up to a day. **RX center** shows the offset in Hz. A later moving arc
after a gap of at least 30 minutes checks the previous center before updating
it. A conflict over 24 Hz drops the center and blocks reuse for 90 seconds.
The displaced RS-44 beacon allows up to 64 Hz **between** passes because
two Cedar Park visits differed by 37–52 Hz. Same-pass checks stay at 24 Hz.
A single beacon cannot isolate the radio oscillator from timing, orbit or
spacecraft errors. The offset is never
subtracted from the observations used for fitting. For RS-44's 435.605 MHz
CW reference, controlled following searches −3100 through −1400 Hz and
the nominal ±500 Hz window. Cold acquisition spends three 30-second
windows near −2250 Hz and one near nominal per two-minute UTC cycle.
An active arc takes priority. After 90 seconds without supporting peaks,
the alternate window gets another turn. The multi-pass ± value describes
observed scatter with a screening allowance, without a confidence guarantee.
The simulation's **Reference** control keeps nominal acquisition against
nominal hardware. The other hardware scenarios exercise displaced signals. Other
beacons retain their original limits. Stale elements
can also cause this filter to miss real carriers. Search bands admits a
broader falling track for collection. The orbit fit still needs at least three training passes
followed by **two validation passes for an area** or **one for Exact site**.
Both the default five-mile setting and larger areas therefore need at least
five usable passes. **Beacon** counts samples and usable passes.
Each needs at least three samples spanning 15 s. A burst of power hits or FT
decodes alone cannot authorize an update. Pin one relay with a direct CW
reference and use **Follow beacon** to collect longer arcs. Longer listening
cannot compensate for an incorrect location. The tab reports
active corrections, rejected fits and retained prior fits. A newer fit must
beat the admissible original forecast and any qualifying current correction
on each validation pass after accounting for frequency bias estimated on training
data. Reloading an already complete validation group waits for another pass
before trying again. Retention alone does not renew a fit. Two fresh
validation passes can renew the same trajectory when a separately fitted
solution also passes the checks and agrees with it. The **TLE** age always
counts from the original element epoch, even with a validated local correction.
Learning records identify the original orbit by its fingerprint. Keep
that publication alongside the correction. With automatic USB control,
**Save predictions** can also preserve recent moving peaks for the same
receiver. At Exact site or 5 miles, the app can reconstruct a center
from these observations on restart. Look for **(restored)**. This requires
a matching USB serial fingerprint, station, radius, mode, beacon, elements
and enough motion after thinning the data. If no center survives the
initial replay, the last saved arc can still qualify when it contains
at least four independent measurements, all consistent with the same
median offset. Sparse or conflicting marks can leave the receiver on
the geometric prediction. Search hits and older untagged
samples cannot restore a center. Snapshots also keep a receiver fingerprint
with learned data when available, even after a fit consumes the center
evidence. A different identified receiver clears those observations and
corrections. Older files without a fingerprint cannot establish continuity.
Neither this center nor a simulated signal can retune the uplink.

After recalibration or a receiver change the app cannot detect, use
**Satellite Predictions → Satellite Matrix → Reset Matrix learning** with the live source. This clears the live
measurements, fits and diagnostic marks in memory. It keeps the site,
elements and existing files. Use **Save predictions** to record the reset
for the next start. In Simulation, **Reset Matrix learning** clears only
the simulated survey and its history. Finish or cancel a pending transfer
first.

Check the computer clock before saving. At startup and after both host
and estimated observation time move backwards by more than two seconds,
the live receiver drops observations
and fit references dated in the future. A running transmission defers
this check. An adjustment only applies from its reference time onward.

Changing the station or
importing revised elements invalidates
incompatible observations. Corrections expire after seven days or on
rejection by a completed later fit. With automatic saving off, use
**Save predictions** to keep the change. Relayed FT
signals have unknown sender frequency and are not treated as direct beacons.
This procedure cannot in general recover a unique new TLE or guarantee
contact from a month-old prediction. Oscillator error, beacon drift, timing,
interference and sparse passes can defeat the fit.

### Learn from other stations without a beacon

Leave **Listen only** running with **Exact site** or a **5 mile** radius.
For live learning select automatic USB control so the receiver knows the
dial history. **FT tracks** counts retained drift measurements from decoded
FT4 or FT8 audio. Some decodes have no reliable slope or identifiable
sender. The tab also counts completed usable passes per relay. A pass
closes after a long gap, so its count can lag the map dots and decodes.

**Caller motion** counts caller and protocol groups by pass. **Downlink**
means repeated frequencies and slopes agree with a compensated sender
and the sampled fixed-uplink alternatives did not fit. **Fixed uplink**
fits a fixed ground frequency. **Ambiguous** includes conflicting grids or
two plausible models. **Inconsistent** can indicate retuning, drift,
attribution errors or a poor prediction. Those last three classes cannot
support a timing estimate. **Pending** means the receiver lacks a repeat or a
reported grid to distinguish the models fully. Such bursts can still
contribute slopes under the original pass checks. Counts include recent
diagnostic groups that lacked enough usable callers to keep the pass.
A repeated caller has only one vote per pass. No class proves identity.

The receiver tests a small orbital timing shift against at least three
training passes with several callers on different parts of the passes.
It must then improve on the original prediction and a constant drift
estimate on **each of two later passes**, with independent caller support.
**RX only** gives the accepted shift in seconds. A conflicting pass can
withdraw it. In **Listen only** the search spans ±12 seconds and the
correction expires within 24 hours of the last validating observation.
The [maintenance survey](#automatic-observation-between-matrix-windows)
searches up to ±120 seconds. A later qualifying pass can update the
estimate by up to 3 seconds and renew it for up to seven days.
A current direct beacon correction takes priority. New FT observations
and their corrections stay in memory. Even an explicit **Save predictions**
omits the burst times, drift, received RF, caller fingerprints and reported
grids. Relay observations alone never create a prediction file.

Older files can contain private FT observations. The receiver can still
read them, check the exact parent elements, site, radius and mode, and
repeat pass validation. Reopening the app does not refresh an expired
result. This affects automatic listening only. Transmit tuning,
scheduled contacts, the map and the TLE epoch stay unchanged. Simulation
has its own history and cannot train or save a live correction.

Even a very stable ground transmitter can contribute a large uplink drift.
Shared errors in how operators track the satellite can masquerade as an
orbital shift. More accurate centering need not increase decode counts.
See [how FT audio is measured](../_ref/satellite/Astra-6.3/ft-slope.md) and
[the held-out pass results](../_ref/satellite/Astra-6.3/relay-slope-tracking.md).

## Operating limits

Use the native threaded desktop build for live surveys, automatic correction
fitting and direct IC-7100 control. The browser build has no USB serial
control or native prediction directory. The radio control is local USB serial
and the audio path uses the selected local devices. No network service,
Internet download or remote radio daemon
is required or provided by the Satellite feature. Check the serial status,
actual dial readback and audio before transmitting. A readback confirms a
setting reported by the radio. It cannot verify RF accuracy, filter response or
settling time. Before tuning, the controller reads both VFOs, mode, DATA,
filters and split. When releasing the port it attempts to restore the fields
it changed and reads them back. It skips unsafe restoration if it cannot
verify ownership or RX state, if Matrix TX interrupts a survey, or if the
station changed the controls. A disconnect or partial write can leave the
radio in an intermediate state. Check the dials manually after any fault. Sample timestamps are affected by audio buffering and the
computer clock. Frequent CAT changes may interrupt reception or alter phase.

An omnidirectional antenna has direction-dependent gain and can have deep
nulls. Satellite motion, polarization, transponder loading, fading and
interference can dominate the link. Low-power Matrix performance and
coexistence have not been qualified on air. The operator remains responsible
for current licensing, emission restrictions, frequency selection, power and
avoiding harmful interference. In particular, the published FO-29 licensing
restriction covers SSB and CW, and QO-100 has a segmented band plan. Check
current operator notices for every spacecraft.
