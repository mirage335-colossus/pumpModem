# Shared GUI contract

The FLTK and Rev adapters consume the same toolkit-neutral application state,
field declarations, actions, document records, and presentation data. Application
code owns modem workflows and declares each control's value, options, and
availability; adapters own native widgets, drawing, file choosers, and platform
services. Keep user-visible values and actions consistent across adapters.
See [GUI architecture](gui-architecture.md) for shared-code structure.

## Modems and current availability

The Modem dropdown offers **Fast Modem**, **Robust Modem**, **Legacy Modem** and
**Matrix Modem**.
Ordinary launches default to Fast. Each modem retains its own controller and
settings. Robust connects the shared controls to the native C++ session linked
into the application. Starting Fast does not start a Robust receiver or acquire
its audio device. Mode changes and pending key loads preserve active intent
without starting a session with a different key.

zLab Simulation uses the shared modem selector in the native package worker.
Fast and Robust expose their simulated channels there. Legacy requires live
audio. Matrix offers an experimental ten-bit HF simulation, detector replay
and a processing view. Selecting Matrix opens Console, which presents the
native Live receiver, which starts automatically when its audio device is
available and resumes after transmission. Console shows captured I/Q and a
noise-relative receive waterfall beside its decision and phase plot, a
received-message browser, and adjacent text and transmit-bit drafts.
Waterfall intensity rises from dim blue to white. Thin amber brackets sit
beside detected tones, leaving the tone pixels visible.
The draft editors sit above the received browser, which sits above the
I/Q scope and waterfall. The draft selected for transmission has a trailing
arrow. **Delete message** stays in the browser header. The standard top-right
**Clear received** clears Matrix messages, plots and queued receiver work.
**Transmit** sends the selected draft. **Transmit noise** on Console and
Matrix Transmission sends continuous random DATA with its own disposable
key in Live audio. With Helper or Aux only enabled, **Transmit noise uses
the public Amateur key for the callsign even in private mode**.
**Stop noise** and **Cancel** both return to receive without a
message quiet wait. [Calibrated noise and Helper behavior](matrix-modem.md#transmit-noise)

The [Matrix Helper Carrier row](matrix-modem.md#console-helper-carrier)
reserves TX power for FSK and divides the remaining budget among the
pilots and the continuous Auxiliary. **Aux only** keeps DATA and callsign
entry enabled while disabling both pilot controls. A blank callsign is
valid. Received Auxiliary observations appear separately in **Received
signals** and cannot open or close a DATA message. DATA history rollover
preserves the last decoded callsign. A weaker observation can update its
frequency and level while retaining the last decoded text. A decoded
time-only record is labeled **Blank callsign**. **Callsign unresolved**
means the measurement does not establish what was sent.

The DATA time column is the estimated span from the first received word
through the fitted end of the last DATA word. It includes intervening hop
intervals and excludes subsequent quiet, search lookahead and replay time.
The details retain the start offset in the original capture. An **@** time
on an Auxiliary row locates the measured record or integration window.
Sparse observations cannot establish a continuous beacon duration.

Live history keeps 512 rows, with the newest 128 shown during live follow.
Simulation initially shows the emitted source, then incoming measurements
as they arrive. Replay uses the same bounded FFT snapshots at their capture
times. Scrolling back through a retained word restores measured tone
excerpts and brackets even after later quiet observations. For longer
runs, Matrix keeps older decisions without their plots in a separate
64 MiB replay budget. If that fills, the Console reports **replay storage
full** and skips replay.
The default **Receive spectrum** averages captured power across long
simulation intervals and labels the FFT aperture and look count.
**Captured FFT** shows the original snapshots and labels their cadence.
Both spectrum views include the pilot and Auxiliary frequencies when Helper
or Aux only is enabled. A stored callsign alone leaves the normal DATA view
unchanged. The DATA band sets the contrast, excluding active carrier neighborhoods.
**Receiver detector** uses its own scored time intervals, frequency grid and
normalization. The waterfall scrollbar's down arrow returns to live.
Selecting a received message
seeks to its last observed DATA tone while those samples are retained. Plot
navigation moves the scope, waterfall, phase plot, receiver decisions and
message selection together. Ctrl+wheel on a plot zooms the time window at the
selected observation. Zooming out stops at the normal scale. After three
seconds without inspection gestures, the plots resume live follow at normal
scale. The compact scope selector sits at the top of the right sidebar. Visualization
controls are below the plots, with replay, live status and **TX Volume** in the
bottom row. The live status shows active FSK rate and tone spacing, whole
seconds scored out of capture, and the estimated link margin when available.
Beside the modem selector, the Matrix header identifies the active operation.
A seriously backed-up receive queue or scorer shows a red warning. Capture
overflow stays red until another receive session starts or received data is
cleared.
The CPU and GPU footer counts cover the last ten seconds. During simulation
**J** counts completed channel rendering and receiver jobs. Live rolling
projection uses **C** for completed cells. Other live modes show jobs.
The traces show sampled utilization. The GPU trace matches the active
receiver or renderer to telemetry by UUID or unique PCI address. Before
Matrix selects a device it shows the highest reported GPU utilization.
Short GPU jobs may finish between utilization samples.
Matrix Processing shows the active mode and the run's stage totals, CPU
reference checks and per-adapter work.
The volume sets software output gain for the next live transmission.
Auto shows bracketed decoded tones where available in the visible interval
and otherwise shows captured I/Q. The decoded-tone scope downmixes measured
samples to twice the waveform profile's tone spacing. The filtered sampling
cadence follows that frequency. Extended holds retain short measured excerpts
at their original times. At broad zoom the main scope shows recent excerpts
side by side with gaps between them. Zooming in magnifies the excerpts and
returns to elapsed time when the scope window fits within one excerpt. The
waterfall and shared cursor use capture time throughout. A thin blue sine
follows the candidate's keyed phase. The caption flags unverified receive
phase alignment.
The fill between the traces shifts from amber beside the blue reference to red
farther away. Fill and tone-bracket brightness indicate measured tone strength.
The measured red trace stays substantially brighter than the fill.
Bright red marks identify short capture peaks.
Tone brackets show measured coherence. During transmission the scope
uses that format and the waterfall shows generated output. At playback end,
the plots return to receive follow and restore the prior receive scope view.
Transmit output remains available for inspection until the operator switches
to Simulation or clears the plots. For compact messages the receiver shows
exact bits and possible text interpretations. Both peers use the same
quiet-slot count, defaulting to one.
Console holds Security, the named key entry selector, and the keyfile open
and generation actions.

**Public Amateur** allows up to 64 bytes of text and disables file transfer.
With **Private keyfile**, the normal 4 MiB text editor limit applies.
**Attach file…**, **Use text** and **Use bits** stay visible. A `+` marks
the selected text or bit draft. **Attach file…** requires a loaded private
encryption key and selects one file of up to 4 MiB. While the file is
selected, **Remove file** discards it and cancels pending compression.
After switching to text or bits, **Use file** restores it. Larger files show
**Compressing…** while the GUI prepares a single XZ stream. After scored
completion, the details show **Checking XZ** and then the filtered filename
and original byte count on success. **Save file…** stays disabled until the
check passes. It suggests the [accepted name or `received.bin`](security.md#received-attachment-names)
and requires a new local path chosen by the operator. **Corrupted** removes the decoded attachment
from the entry and disables saving. Unsupported options or resource limits
show the reason and prevent saving. An explicit save restores the original
file by decompressing exactly one layer.
For text over 128 KiB, use the arrows in the details header to read each
page. The Console filters each page before displaying it. Changing the key
clears Matrix history and private drafts and invalidates pending file dialogs.
[Matrix drafts and operating limits](matrix-modem.md#operation)

**Shellcode mode** appears only in Developer mode. In Matrix it stays
unchecked and disabled unless a private key is available. Entering or
leaving Matrix, changing the active key or turning off Developer mode
clears the check. Only [private long text](security.md#matrix-messages) can use the wider
printable character set when enabled. Compact text, raw bits and filenames
retain the conservative policy.

The editable **FEC Channels** dropdown keeps presets
0 (default) through 10 and accepts 1–5 lowercase ASCII letters or 1–5
digits. Mixed labels are rejected.
Selecting **Suggest** fills the field with a random five-digit number from
10000 through 99999, excluding the current entry.
Both stations use the [exact channel label](matrix-modem.md#frequency-and-fec-channels).
**Observer/RX** sits above the Amateur warning in
the same row. It compares a same-site
observer's modeled detection time with one DATA word in the
accepted link plan. Both security modes show the same estimate for a given link.
The Console and suite log use up to four significant figures. During edits
the Console keeps the accepted estimate unless the selected FHSS mode or
dwell differs from the accepted one. In that case it shows a dash.
The observer captures the whole hop set continuously. Every preset uses
the same channel-aware estimate. Link plans and suite logs identify the
selected search, the sufficient modeled time from DATA start and, for
hopping, time from the first emission. Sub-interval results are marked
at the per-channel IQ resolution limit.
[Observer/RX assumptions](matrix-modem.md#observerrx-time)

**FHSS** and **FHSS dwell** follow Carrier frequency on the first Console
row. Selecting **Fake: List** reveals **Matrix FHSS** in either view.
The tab holds the multiline RF Shift list and **Apply list**. Until the first
successful Apply, reception keeps the previous schedule and transmission
is blocked. An empty or invalid draft preserves the last
applied list. The Console reports the active RF channel count. The link
plan and FHSS page show how many DATA words fit in the indicated number
of dwells. The FHSS page gives mean active audio time per dwell with DATA
queued, including the physical ramps. Adjacent DATA tones fill the
scored intervals without extra tones between words.
The three Fake modes keep the audio IF and external radio tuning fixed.
During FHSS transmission, **RF shift** displays the current scheduled shift.
It holds that value through the joined words, ramps and muted guards.
The readout changes at the scheduled RF transition.
Opening the dropdown still shows its ordinary choices and configured value.
The diagnostic follows audio supplied for playback and the transmit clock.
The audio device can introduce additional latency. The display returns to
the configured value during quiet slots and when transmission stops.

**Rejected** and **Apply a list** appear in bright red and disable
**Transmit**, including noise transmission. Resolve a rejected setting by
applying a valid configuration. For a missing or rejected list, apply a valid
list or explicitly choose an available FHSS mode. A retained link cannot be
sent while the warning is active.
[Channel sets, keyed order and Auto dwell](matrix-modem.md#matrix-rf-hopping)

The next row after the oscillator settings contains **Clock sync**, **Region**,
**Offset** and **Audio error**. All are editable duration dropdowns, also in
normal mode. Choosing **Default** in any one clears the group. A synchronized
PC clock does not select a GPSDO or change the audio or RF oscillator model.
[Matrix timing guidance](matrix-modem.md#utc-addressing-and-acquisition)

**Developer mode** reveals **Matrix Modem**, **Matrix Simulation**,
**Matrix Processing**, **Matrix Transmission** and **Test Suites**.
Simulation-only builds keep **Matrix Transmission** hidden. Leaving a
developer tab by turning Developer mode off returns to Console.
**Matrix Modem** holds calendar, audio, compute,
wide EME capture, independent IF-radio and external receive-tuning declarations.
**Lead-in repeats** sits beside **DSP workspace** in Developer mode. Its
default Auto adds airtime when the selected Wide EME link needs coarse receiver
tuning. Each copy has its own scored quiet boundary. The decision panel reports the measured signed RX offset for
Wide EME DATA to assist external tuning. A declared-model simulation can
exercise the tuner and reports its commanded offset and step count.
Matrix Simulation holds channel and receiver settings plus the emitted
composite preview. Matrix Processing holds processing details and the raw
acquisition aperture diagnostic. **Test Suites** is the last Matrix tab.
Scroll the page to reach the remaining controls and the results panel.
**Clock sync stress** sits at the top left and runs HF Mediocre independently with
10 ms clock accuracy, 10 ms total region, 0 ms offset and 70 ms audio lag
per station. It leaves the Console settings and aggregate suites unchanged.
The Sub-9kHz group to its right shows the fixed 109 dB link and directional
combined electrical and magnetic receiving antenna used for its GPSDO TCXO
and OCXO suites. The full-width HF group below shows the link settings and
210 dB ceiling shared by its four oscillator suites.
The boxed Earth–Moon–Earth group runs 5.8 GHz
focused tests with verified GPSDO references, custom wide EME capture, and
late entry during an IC-7100 lead-in and automatic tuning during a Mediocre
lead-in. The boxed Acoustic
group runs None and Acoustic Worst at the 96 dB sensitivity ceiling with Auto
waveform selection. On Console, the preset selector at the right end of the tabs offers
Acoustic, Sub9, EME, HF, VHF and UHF. It briefly shows the selected preset before
returning to **Select preset**. In normal view, QR brightness sits to its left
and the larger outgoing text QR stays on the Console. Developer mode shows
**Link command** and **Load** in the preview area.
A complete pasted link command starts from the default IF, tuner and timing settings.
A partial command edits its supplied fields.
The tab runs individual suites, all suites in a selected group, or all regular
reception suites. Wrong-key runs 1–3 default to −20 dB, −3 dB and
no overlap. Runs 4–7 have no wrong-key overlap. Each has **FHSS**,
**FHSS dwell** and **FHSS loss** selectors. Their defaults are **Fake: FCC**,
dwells of **0.4 s**, **20 s**, **40 s** and **0.4 s** respectively, and
**30%** loss per transmitted dwell. **Skip** omits a run.

The **SSB filter** dropdown beside runs 1–3 applies to the whole batch,
including **False Admissions** and **Test to Fail**. It defaults to
**IC-7100 Soft · 2.4 kHz**. Select **Off** for the unfiltered baseline.
Both **Sharp** and **Soft** are available at 2.4 kHz and 3.0 kHz (Wide).
The 2.4 kHz settings use IC-7100 measurements. The Wide settings extend
those measured shapes. HF, VHF, UHF and EME apply the selection, including Wide IF.
Acoustic and Sub9 bypass it. The log identifies the setting on each case.
The selector locks during a batch and retains its value after cancellation.

All seven runs have independent carrier selectors. Runs 1–6 default to
**None** and Run 7 defaults to **Helper Carrier +13dB**. **None** keeps the
DATA test active. Each batch uses a snapshot of the selections, including
when **Test to Fail** repeats a round. The separate False Admissions group
always runs its own background and wrong-key controls independently.
It shows CPU and GPU activity and admits concurrent cases on native builds.
Completed replays log an estimated processing ceiling relative to real time,
with receiver timing, scoring contention and concurrent-case overlap.
[Matrix Test Suites](matrix-modem.md#test-suites)

A new modem declares its simulation capability and startup state in
the shared C++ application alongside its normal controller. The desktop and
browser consume the same declarations. [zLab application selection](../_zLab/README.md#choose-the-application-to-simulate)

Robust GUI operation requires a key for transmission and reception. A normal
startup selects the built-in public Amateur key. A file-backed key replaces
that key after the file validates. The key selector lists only loaded keys,
and the Keyfile menu switches between Amateur and file-backed keys.
After a failed key operation, the Keyfile menu offers **Resume with current
key** when a previous key is available. Select it to resume using the retained
key, which the menu identifies by keyfile or as public Amateur. A
startup explicitly configured with a keyfile remains inactive until that key
loads successfully or the operator selects Amateur. Saved commands that ask
for plaintext Robust operation are rejected and must be updated to select
Amateur or a named key.

**Calendar anchor** defaults to **Auto**. Both peers derive the same public
schedule and waveform ordinals from UTC. Match the DATA cadence, key and
waveform/FEC settings and keep both computers' clocks synchronized. A peer
should be listening before the first transmission is submitted. **New shared
anchor** remains available for an explicitly planned session. It sets a UTC
start about two minutes ahead and ordinal 0. Share its Link Planner command
with the peer or enter the same UTC anchor and ordinal directly.

**Live noise calibration** defaults to **Auto** in ordinary live setup. Keep
the channel idle while it measures a few seconds of dated input. Auto takes a
fresh measurement after a rejected window and shows the reason while it retries.
The receiver shows the usable baseline in dBFS/Hz, normalized PCM power per
hertz, and uses it for that settings generation. **Recalibrate input** starts a
fresh measurement on the existing calendar after an audio adjustment.
A measured numeric value
is available for manual use on that device and gain. Explicit Unspecified
retains transmit-only operation. Simulation derives noise from its link model.
Finite duplex requires an explicit numeric value.

Target SNR is the shared C/N₀ design point, initially 32 dB-Hz. Keep it as a
starting point while learning the radio path. It sets provisional DATA duration
and live reference amplitude, but it does not measure received SNR or determine
the local audio noise value. There is no universal dBFS/Hz value for live use.

The first automatic live transmission of a message leaves two upcoming slots
idle for the listening peer to score before DATA. A peer joining during DATA
waits for a scored quiet boundary. Both peers advance their calendar through
DATA and quiet slots. Native waveform duration, Helper timing, cadence and
burst waits determine slot spacing. Leave Symbol Burst Off and Random extra
at 0 for short messages. The Console's calendar estimate includes the DATA
slots and the selected one or two scored quiet slots used to confirm physical completion. With
one-hour slot spacing, one raw bit takes about three hours from its first slot
and the text `e` with FEC Off takes about five hours. First-send startup on Auto
can add the selected quiet-slot count plus alignment. Audio device preparation and receiver
processing can add time. Physical reliability and real-time capacity require
separate qualification.

The former 2.4 kHz startup profile with Added Symbols Off and a 265 Hz spacing
floor used 24-second slots for its 8.8-second DATA bit. Its modeled first Send
started DATA in about 61–85 seconds, depending on UTC alignment and with the
receiver listening through startup. Its second trailing quiet observation
ended about 55 seconds after final DATA support.

With no explicit saved or launch override, the Robust waveform defaults to
**Rate 10 Hz**, **Added Symbols Interleave**, **Spreading 10×**, and a
**31.25 Hz minimum carrier spacing**. Explicit saved or launch choices remain
in effect. **Audio sample rate** on **Auto** chooses the smallest
standard logical rate at or above 6 kHz whose converter passband fits the
guarded waveform. Rate 3.6 kHz with Added Symbols Off at a 1725 Hz audio
Carrier uses 8 kHz. A numeric sample rate remains available for experiments.
The negotiated device passband
limits live operation. The GUI reports both the required and available upper
edges before receiving or transmitting with an incompatible device. A public
observation that exceeds the local input cap reports its sample count, duration
and limit. DSP workspace is admitted separately.

Simulation can use its own local calendar. The finite duplex test requires an
explicit anchor and numeric noise density.
See [current architecture](robust-current.md) and
[current validation](validation.md#native-gui-integration).

Fast Modem opens to **Console**. **Sim / live** and **Modem details** are
available in Developer mode. Turning Developer mode off returns an active
Developer page to Console. Security and keyfile controls stay on Console.
Ordinary launches select **Speakers / mic · short** with **Acoustic worst
0.5Hz 35ms** and **Auto: Generous -20%bw 10dB SNR 17.5kHz bw**. The
full-length Speakers / microphone profile uses the same spread and Expected
selection. IC-7100 SSB and FM start at HF Best and Generous 30 dB. Audio cable
uses no declared spread and starts at Generous 50 dB. Previously edited
channel declarations are kept when switching profiles during a session.
The channel opens on Tested if those declarations or a retained OFDM setting
rule out the usual Generous default.

Selecting Audio cable enables **Exclusive** on supported audio backends.
**Audio device** offers **System default** for exclusive input and output,
**Shared TX · Exclusive RX** for exclusive input gain with shared default
playback, and enumerated raw hardware choices on Linux. An already selected
Linux hardware device stays selected when available. Changing only output
sharing leaves the active capture running. Turning **Exclusive** off
restores the previous shared audio device.

**Search margin** appears in Developer mode. **Shift frequency** also
appears with either IC-7100 channel. Audio cable hides **Doppler / delay**.

Sim / live offers
**Live audio** (the default), **Simulation**, and **Live loopback test**.
Its **Test suite** panel runs the ordinary action for each combination in
the selected scope. **All spreads** keeps the current channel and Expected
selection. The other scopes cross spreads with Expected choices on the
current channel or on every channel. Each channel supplies its own spread
menu and saved audio and oscillator settings. When sweeping Expected choices,
the Manual case starts from that spread's Tested waveform and clears its
numeric SNR assumption. Unavailable cases are logged with their reason.
Cancel stops the active test and leaves later cases unstarted. The suite
restores the original selections when it ends.

**Add Expected SNR noise** starts unchecked. Enable it to add a flat
cryptographically random noise floor during a Simulation or Live loopback
suite. The injection uses the SNR and reference bandwidth shown in each
Expected choice, before any Generous margin. Manual cases have no named SNR
and skip the injection. The log records the injection separately from the
existing simulated link budget and any measured loopback input SNR.

Each suite button shows the estimated total audio duration for its scope and
the current source. Unavailable configurations contribute no audio. Text uses
its compressed size and attachments use an upper bound from their size. The
estimate covers scheduled audio in the selected mode. Simulation processing,
audio setup, and extra receive time when a loopback misses its terminal marker
can change the suite's elapsed time.

Use the editable **Test log** to review or annotate the effective settings,
results, and executable SHA-256. It keeps the results even as older Signals
rows leave the signal browser. The ordinary receive restrictions govern
which content the log can include. Live audio records transmission results.
Simulation and live loopback record reception results, public waveform epoch,
channel seed, acquisition and physical completion, and decoder counts. Live
loopback also records sample counts and peak receiver backlog. Replaying the
same physical test requires its captured PCM. Each suite uses the selected
source and audio device across all its cases.

The **OFDM** choice in Modem details offers **Auto** and **Force Disable**.
The constellation dropdown lists the FSK tone count, tone spacing and symbol
rate. For acoustic **2-FSK · 125.00 Hz spacing · 15.625 symbols/s**, Auto can
use 32 groups and Force Disable uses one group. Modem details shows the
resolved waveform and the observation count when Short Generous uses
parallel FSK diversity. Policy changes refresh waveform availability immediately
and retain an explicit constellation choice. Both peers must resolve the same
waveform. The policy persists while switching Fast channel profiles.

Fast security offers private keyfile encryption, **AMATEUR zeros**, and
**AMATEUR authentication**. AMATEUR authentication loads a locally trusted
verification keyfile or a private signing bundle for transmission. Fast
keyfile generation writes a separate `.pub` companion containing only
verification keys. The private signing bundle is needed for MAC-only short
AMATEUR messages. By default, Fast
file transfer and saving require authentication, and unauthenticated clipboard
exports are limited to 128 original bytes. **Shellcode mode** allows public
attachments and copying larger received text when the transfer used **Audio
cable** or **Speakers / microphone**. Enable it before receiving an attachment.
The profile is recorded with the result, and disabling Shellcode revokes pending
public saves and clipboard requests. **Speakers / mic · short** uses the
default export limits.
Public Robust raw-bit copying applies the same limit to the emitted ASCII
bit string.

Fast exposes the waveform epoch in the editable **Tape time (UTC)** Console field using
`YYYY-MM-DD N`, where the date is UTC and `N` is the number of seconds after
midnight. The transmitter displays the selected epoch. For a tape transfer,
copy that value alongside the recording, such as by writing it on the cassette
case. Before playing the recording into the receiver, enter the same value and
start listening. Match the waveform profile, sample rate and private keyfile
settings at both ends. Clearing the field restores the live receiver's normal
automatic time search. A new live transmission replaces any entered replay time
with its own informational epoch and restores automatic receive acquisition.
Fast-generated WAV files retain their epoch in their `dpfe` chunk.

**Mark tape** starts unchecked and is available in Developer mode. Clearing
Developer mode clears the mark setting and cancels any pending or active
marked transmission. Enable it at both ends to send and receive the
public tape timestamp before the ordinary keyed opening. The mark uses the
selected constellation and symbol rate, and its airtime is included in the
estimates. After the ordinary receiver completes the transfer, Console displays
the received time as informational metadata.
A displayed time does not pin the receiver to that epoch for the next
recorded transfer. Entering a time manually still pins the receive epoch
until it is cleared. It can acquire an unmarked recording directly and can
check for a matching mark when the checkbox is on. Content still follows
the normal authentication requirements.

Digitized recordings without a `dpfe` chunk can also be decoded with
`fast-rx --epoch N`, where `N` is the matching unsigned waveform epoch in
seconds. The GUI and CLI epoch controls help delayed playback find the recorded
transmission. They do not change private encryption or the received-content
policy.

Modem details contains selectors for Pure Ciphertext Keystream, Line Coding,
Differential Encoding, Timing Marker, Frame Marker, Terminator Marker, and
Preamble Marker. Pure Ciphertext Keystream is the default, and its **Force
Disabled** choice is greyed out. Line Coding **None** and the discouraged
timing and noise endpoint choices are also greyed out. Line Coding **Auto**
and **Arbitrary** select the same code. Differential Encoding **Auto** and
**Force Enabled** both enable it as a safeguard for unambiguous constellation
lock during acquisition and reacquisition. Auto and Sync Words are available
for timing. Both peers must use matching effective differential encoding and
marker settings. The Fast encoder rejects unsupported combinations before
transmission.
[Differential DATA decisions and lock checks](fast-capacity-codec.md#current-source-protection-and-marker-rules).

Ordinary Live uses the selected audio device and clean application
PCM. The compact Console row declares Baseband and Shift oscillator bounds,
Doppler/delay spread, receiver search margin, and RF Shift coordinate.
Developer mode reveals the selective AM dropdown in that row. Audio cable
and both microphone profiles start with Free-running crystal at Baseband
and Shift, a 1× search margin, and zero Shift frequency.

IC-7100 SSB and FM start with Free-running crystal at Baseband, the IC-7100
±0.5 ppm per radio model at Shift, and a 1× RF search margin. SSB starts at
54 MHz for a ±54 Hz relative tuning allowance. FM starts at 450 MHz for
±450 Hz. Console shows the RF tuning allowance alongside the audio bandwidth.
The SSB servo follows carrier offset in captured audio and shows the measured
correction separately from the operator's Shift setting. Each channel retains
its oscillator, spread, margin, and Shift edits across reception and profile
changes.

Sim / live configures
assumed transmit power (W), path loss (dB), and receiver noise density (dBm/Hz
or Off); only software Simulation injects those link-budget effects. In
Simulation, the locally emitted Fast waveform passes through the Fast native
sampled channel and Fast receiver. Simulation or an explicitly started loopback
test applies the selected audio oscillator, spread and AM effects. Cable and
acoustic test modes can also inject the declared RF translation effect. The
IC-7100 SSB exercises a captured-audio carrier offset and both radio profiles
exercise their declared audio clock and spread. Simulation results are labeled separately
from live audio results. A simulation begins from a local transmission and
retains the channel's delayed tail. The receiver verifies terminal and lock-loss
evidence without opening hardware audio. Mode changes alter effect injection and audio ownership, not the
transmitted format; peers must match the resolved local waveform settings.
Power, path loss and noise define the modeled signal-to-noise ratio in normalized
receiver-input units: link power and path loss set the equivalent received level
relative to independent receiver noise. Noise is added at the simulated receiver
boundary after propagation. These values do not attenuate audio-DAC playback or
change a physical receiver's gain.
The independent Doppler/delay dropdown declares expected diffuse spread and
receiver bounds. In software Simulation it selects a corresponding simplified
channel model and bounds. **IC-7100 FM** offers **None 0Hz 0ms** for direct
line-of-sight and satellite paths, and **HF best 0.1Hz 0.5ms** for small terrestrial
multipath on direct or repeater paths. The Fast test suite uses the choices
for the selected channel. In Simulation, independent cases can run
concurrently. The suite uses up to the effective logical CPU count,
with admission limited by source size, available memory, and log space.
Its Test log commits whole case blocks in channel, spread and Expected menu order.
Progress shows running, finished and skipped cases while earlier cases
are still processing. Cancelling stops new admissions and requests a
stop from every running case. Live audio and Live loopback run serially.
The button estimates remain sums of waveform airtime.

Where available the presets are ordered
**HF typical 0.5Hz 1ms**, **HF common 1Hz 2ms**, then **HF moderate 10Hz 6ms**.
Every nonzero preset uses the native Gaussian two-ray approximation with full
2σ Doppler width on both rays and the selected nominal differential delay.
Admission retains a conservative diffuse envelope with no claim of a universal
worst realization. Gaussian receiver admission and simulation band checks reserve
±3B for spectral tails, where B = 2σ. The separate
Developer selective-AM dropdown starts at **None** and retains its
existing None, slow, fast and Each percentage choices. Slow 0.1Hz and Fast
1Hz are diagnostic effects in manual Simulation and explicit loopback only.
Each applies both. They do not change expected spread, Auto selection, ordinary
Live audio or idle loopback monitoring, and they do not qualify reception. See
[the channel model guide](channel-models.md) for their filter details. Other
waveform and profile declarations are validated by the same profile-specific
bounds.

The shared Modulation / QAM selector includes the currently admitted 2-FSK and
4-FSK modes. Both acoustic profiles offer the 32-group parallel FSK waveform with 125 Hz
spacing within each pair and 15.625 symbols/s per group. It requires native
48 kHz capture, a compatible declaration and at least 22 dB for Short
or 25 dB for Bulk. **Force Disable** excludes both multicarrier waveforms.
**Expected** offers **Manual**, **Auto: Tested** and calculated **Generous**
choices for the selected channel. Automatic labels show the declared SNR
and its reference bandwidth. Manual waveform edits in Modem details use the
reference SNR for admission while **Tested** is selected. Choosing **Manual**
clears the numeric assumption and keeps the current waveform. Generous choices
disable manual waveform overrides and appear disabled if the calculation finds
no admitted waveform. Switching channels or reselecting **Tested** restores the
channel's automatic reference. Each Fast profile starts with Left mono output and
100% TX volume and remembers later audio selections for that profile.
The transmit-side sound card mixer sets hardware headroom separately.
[Fast Expected profiles](fast-snr-presets.md).

Profile and waveform changes revalidate the retained receiver declarations.
Invalid receiver declarations keep their fields editable but block new listening,
transmission, Simulation, and loopback start in every mode. Separately, invalid
synthetic channel or link-budget settings disable Simulation and explicit
loopback only. Audio-band diagnostics state the required frequency range,
available sampled band, and oscillator/channel allowances.
An invalid declaration or waveform draft preserves the current monitor and
any already-admitted restart using its last validated settings. Its PCM and
plots continue while the draft error remains visible. Valid edits update that
snapshot through the normal serial handoff; device, key, mode and cancellation
changes retain their explicit audio-ownership behavior.

**Run loopback test** sends the selected nonempty Console text or file with the
selected profile, key/encryption, device, and output routing. It copies the
declared oscillator, spread and selective-AM effects into the test waveform;
the copied search margin is fixed at one because margin is receiver-only.
It prepares the complete source and checks encoded airtime before opening audio;
an oversized source/profile combination is rejected without truncating or
replacing the source. It acquires the shared audio service, starts capture before
playback, and sends the selected waveform impairments through the physical
loopback path into the native Fast receiver. Transmit power, path loss and noise
apply only to software Simulation; they are disabled and retained in Live
loopback mode. Oscillator, spread and selective-AM effects remain available as
synthetic waveform stress before playback. Playback uses the selected TX volume,
with no mixer change or automatic level adjustment. The test derives audio and
elapsed-time limits from the complete selected source, waveform, declared clock
and channel tails, and receiver guards, with a maximum of 1,200 seconds for
each. The elapsed-time limit includes source preparation. Oversized
source/profile combinations are rejected before audio without truncation or a
substitute source. Capture must begin within 5 seconds. After playback,
capture can stay open for up to 92 seconds within the overall test budget
to observe lock-loss fallback. An unacquired receiver gets the normal
two-second capture drain. Physical completion requires the receiver's
own observations. Silence continues while the receiver
finishes to avoid an audio-server drain wait. Progress distinguishes audio
samples queued for playback from receiver samples captured. The queued count
includes silence and does not confirm speaker output. Shared audio handoff waits
at most 2 seconds and remains cancellable. Draft text/file selections remain
intact after sending.
A pass requires exact selected text bytes or file bytes and filename, integrity,
and either a verified terminal or an observed loss-of-lock deadline.
Cancellation, limits and audio discontinuities remain incomplete.
A verified result is added once to the ordinary Signals or
Files list with **LOOPBACK TEST** provenance. It uses the shared restricted text
view and copy/paste behavior; completed attachments remain available only by an
explicit Save action. Public mode checks integrity but does not authenticate a
sender. Encrypted mode requires successful authentication. A launched incomplete
test adds a Signals diagnostic row even if acquisition fails. The row shows the
failure reason and exposes no source actions. Cancellation uses the status field.

When Fast is selected, **Live loopback test** also runs the normal receive-only
session while idle. The bounded duplex test takes over only after that session
closes, then receive-only monitoring resumes when the test completes or is
cancelled. Only one Fast session owns audio at a time. Status retains the last
test outcome alongside current monitor state. Tab changes do not stop capture;
hiding Fast for another modem stops idle monitoring for the shared audio
handoff, while an active bounded test can finish. Both native frontends use this
same in-process workflow.
See [Fast mode](fast-mode.md#fast-simulation) for operation and qualification limits.

Fast Live and loopback waveform/waterfall snapshots follow captured PCM on a
bounded display path independent of receiver acquisition and decoding. Loopback
never substitutes generated playback samples for received plots. Raw and fitted
QAM observations come from receiver processing and may lag capture. The plot
and status distinguish a timing candidate, a tracking fit during preamble
verification, and a verified opening. The Console also shows available carrier
and sample-clock estimates during preamble verification. A configured settling
period can precede the receiver's first timing evidence.

The FSK scatter uses the same fixed axes for preamble and DATA. Binary FSK
places lower and upper tones on the left and right with energy outside the
dominant tone on the vertical axis. Parallel FSK uses those axes for each
pair and plots the energy at the intervening frequency as its leakage
indicator. Four-tone FSK weights the four reference corners by measured tone
energy. Interference, noise and timing errors can all broaden the scatter.
Retained observations are
identified by their receiver-sample age. During or
after an eligible loopback test, **Last loopback signal SNR** compares a payload
signal estimate near decoded receiver progress with microphone noise captured during the 250 ms
before playback. The baseline uses detrended 2,048-sample Hann windows and is
reported with its reference bandwidth and observation age. A bounded history
matches completed captured-audio windows against native receiver payload sample
ticks. The estimate is omitted when the baseline is unstable, clipped, too quiet, lacks
frequency resolution or has no comparable payload observation. It measures
signal-to-noise power, not EVM, and is never measured during physical absence.
Ordinary Live and software Simulation do not show a calibrated physical SNR;
Live input level and plots remain available. Automatic waveform selection uses
the SNR assumption from **Expected** for settings such as the fade-capped
acoustic symbol rate and coding rate. Both peers must use matching geometry.
Display timing never controls receiver decisions or completion.

The TX generation scope keeps the selected frame's two DATA pattern alternatives
as separate **Bit 0 pattern** and **Bit 1 pattern** rows. Each row shows up to
16 inner symbols from the first tile as hexadecimal 16-bit words, most-significant
byte first.
Bits 11–9 encode the amplitude permutation, followed by the three carrier phase
octants in left-to-right order. The rows show the guaranteed inner-symbol count,
and the scope caption identifies the frame epoch and ordinal. The FHSS row
shows the eight bytes used as the UTC-cycle hop seed. Its channel schedule is
illustrative and leaves external radio tuning fixed.

The scope format defaults to **Hex, auto-hide**, which displays the scope during
transmission and hides it when transmission ends. **None** always hides the
scope. **Hex** and **Bits** keep the last generated frame visible after
transmission. These options only change the diagnostic display.

| Shared control | Native meaning |
| --- | --- |
| Robust key | Reception and ordinary DATA transmission use the selected key. The built-in Amateur key is public and provides no confidentiality or sender authentication. Open a keyfile to use one of its named keys. |
| Helper power, ratio limit, callsign | Requested Helper watts, native power allocation/ratio clamp and Helper metadata. Zero power disables Helper; these settings do not control radio hardware. |
| Transmit power, path loss | DATA power and simulated link attenuation, separate from playback volume. |
| Clock sync, region, offset, audio error | Public arrival bounds and sampled timing model. Audio error starts at **Default** and saved settings preserve that choice. Live capture also needs actual provider timestamps and uncertainty. |
| Base/Shift oscillator, Margin | Declared oscillator bounds and public receiver search multiplier. Simulation draws synthetic oscillator errors from the selected model. |
| Doppler, Doppler/delay spread, selective amplitude | Declared receiver search allowances in every mode. Simulation applies the selected effects to the sampled channel. Live playback uses the clean emitted waveform. |
| Rate, Carrier, Shift | Rate is the native inner rate and defaults to 10 Hz. Robust starts with Interleave and 10× spreading. Carrier accepts a custom absolute frequency or a computed preset. Bare numbers are Hz. The baseband frequency is Carrier minus Shift. Configuration edits preserve a valid baseband frequency, including custom values, and translate it back to an absolute Carrier. Runtime FHSS hops keep the same baseband plan. |
| Audio sample rate | Shared logical PCM rate for live and Simulation. Auto follows the guarded DATA and Helper band and displays the resolved rate. Higher settings increase input samples per second and require enough device passband for live audio. `--audio-sample-rate` accepts `auto` or an explicit rate in Hz. |
| Added Symbols, Spreading | Off uses a factor of 1. Interleave uses the selected `N×` factor. The nominal bandwidth of each DATA carrier is `1.25 × Rate × N / 6`. |
| Minimum carrier spacing | Robust setup offers 0, 3.5, 6.25, 18.75, 31.25, 62.50, 125, and 265 Hz, with 31.25 Hz as the startup default. Adjacent centers use the greater of the selected minimum and the nominal single-carrier bandwidth. The triplet spans twice the center spacing plus one carrier bandwidth before shaping allowances. Select 0 Hz to use the original rate-derived spacing. Both peers must use matching spacing. The launch option accepts each listed value. |
| DATA cadence | Scheduled + short transitions is selected at startup and stays selected with Helper or FHSS. It fills the DATA gaps at the DATA gain and follows the original FHSS envelope. Scheduled + gap fill protects eligible same-band fill with a guard and requires Helper and FHSS Off. Both filled cadences keep the temporary key at the transmitter. Continuous DATA places successive gates on adjacent samples and requires Helper, FHSS and both Symbol Burst waits Off. Match cadence and settings at both endpoints. Explicit saved or launch choices are preserved. `--data-cadence` accepts `scheduled`, `scheduled-fill`, `scheduled-bridge`, or `continuous`. Older commands using `default` load `scheduled-bridge`. [Burst scheduling](symbol-burst.md) |
| Calendar anchor, Initial ordinal | Auto derives the public calendar and waveform ordinal from UTC. `--calendar-epoch auto` saves that choice. A manual anchor and ordinal can be shared for a planned session. Slot spacing follows the planned waveform, Helper timing, cadence and waits. |
| Symbol burst, Random extra | Optional shared whole-bit waits. Leave Symbol Burst Off and Random extra at 0 for short messages to avoid adding idle time. See [burst scheduling](symbol-burst.md). |
| Wrong Key Admission | Reversible Robust history/browser filter. Unfiltered shows the baseline; stronger choices hide completed records when fewer than half their admitted DATA bits pass. Pattern evidence marks the selected filter's pass/reject results for rated slots. The original likelihoods, decisions and decoded content are retained. The dB labels are approximate HF reference visibility losses. Strong wanted signals can also be hidden. |
| FHSS | Canonical envelope and illustrative frequency schedule. Short transitions applies the original FHSS envelope to filler and preserves the guards and ramps. The illustration leaves external radio tuning fixed. |
| Target SNR | Shared C/N₀ design point, initially 32 dB-Hz. It drives provisional duration planning and the live reference DATA amplitude. The adjacent Budget target is a starting value from the nominal DATA link budget, rounded down to a whole dB-Hz within the supported range before fades. It leaves the selected target in place. |
| Live noise calibration (dBFS/Hz) | Auto measures a startup baseline on the local audio input. A manual numeric value also sets the receiver noise reference. At fixed Target C/N₀, changing the baseline scales receiver variance and reference DATA amplitude together. See the [calibration scope](robust-current.md#configured-calendar-reception). |
| DATA duration, slot spacing | Native modeled values for the selected waveform and cadence. DATA duration sets each bit's integration time. Slot spacing also accounts for Helper timing and configured waits. The airtime estimate includes the selected one or two scored quiet slots after DATA for physical completion; receiver processing can add time beyond the audio schedule. |
| Error correction | Configured Off, RS20 or RS60 native short/long text profiles. Raw bits bypass text coding and FEC exactly. |
| Search arithmetic | Default (fastest) selects the fastest supported complete receiver route for the hardware and workload. FP32 minimum selects FP32 products/FFT with higher-precision guards. FP64 force selects its native CPU reference policy. Sensitive stages retain higher precision. |
| GPU | Runtime choice for native CUDA or Vulkan DATA processing, shared by live reception and simulation. The selector prefers usable CUDA when included, then a compatible physical Vulkan device. The checkbox is off and disabled during discovery, and defaults to checked when a compatible physical GPU initializes on the receiver machine. Without a usable device, it stays off and disabled and diagnostics explain CPU use. Desktop and zLab workers share this default. |
| Simulation | The native emitted waveform runs through the continuous sampled channel and complete receiver without real-time pacing. The console shows modeled receiver-input time and compute wall time. Waveform, I/Q and spectrum details preview the newest accepted post-channel samples. The preview stops when input ends. The receiver can still be finishing queued scoring and quiet slots, as shown by the status. A three-second excerpt of signal activity replays at its original rate after finite processing. Live audio follows the device clock. |
| Audio device, channel routing, Live/Duplex, TX volume, Exclusive | Native device selection, channel layout, capture/playback policy and output gain. Live/Duplex keeps live capture active during playback. |
| Waterfall, Waveform, Receiver input I/Q | Bounded actual session observations; receiver I/Q is not a substitute TX trace. |
| Pattern evidence, Pattern steps | Native public-slot classifications, scores, completeness, resource and stage diagnostics. |

The simulation waterfall keeps a common scale relative to modeled FFT-bin
noise. Strong configured links extend the bright end of the scale so carrier
fades can remain visible across rows. The display retains the same brightness
for noise near the modeled reference. For DATA bits lasting at least a minute,
the first bit sets the Console overview's time scale. Rows fill the view from
the first DATA arrival and then scroll through later DATA and quiet intervals.
Each row averages FFT-bin power from evenly spaced windows within its time span.
The caption gives the fill progress or the visible modeled-time range and the
averaging interval. Cleared rows stay blank until they scroll out. The final
overview stays visible through the three-second replay. **Replay sim** restores
it with its original frequency and scale after a tuning change.

**Robust setup** samples the compute host twice per second and retains up to
one minute for its CPU, RAM, GPU and VRAM charts. CPU is the worker process
share of its effective CPU-time capacity. On Linux the caption distinguishes
a limiting cgroup quota from a wider CPU affinity mask. For example, a
27.20-core quota permits 27.20 CPU seconds per wall second, even with 32 CPUs
in the affinity mask. The active receiver's software worker ceiling appears
separately. The default in this example is 54 workers for 27 whole effective
CPUs. RAM shows usage against the visible container limit or physical system
RAM. On Linux, available NVIDIA NVML and AMD `amdgpu` driver counters provide
device-wide GPU utilization and VRAM usage for up to eight GPUs. Captions show
the NVIDIA driver index or AMD DRM card number. The receiver's selected NVIDIA
device is marked when its UUID matches. AMD VRAM shows the memory pool reported
by the driver. The Vulkan workspace display reports temporary receiver leases
and their peaks. The Console reports actual Vulkan search
arithmetic and the sum of completed device-command intervals when timestamps
are available. Command intervals can overlap. Device-wide VRAM usage and GPU
busy time appear in the setup charts. Blank traces indicate unavailable
observations.

**Replay sim** beside **Clear waterfall** displays the previous completed
simulation's retained activity again at its original frequency and scale.
Retained Pattern evidence advances in public-slot order across the replay.
The caption shows slots revealed and their modeled elapsed time. Replay leaves
decoded reception and the public calendar in place. **Cancel TX** can stop it.
Explicit raw simulations display the received bits even when the same bits
also form a short-codec character.

While computing, the waveform and short Console preview show the latest
available window. Click the Console waterfall for the expanded amplitude and
phase view. In simulation it shows 7.2 modeled seconds in 45 ms rows, using
individual FFTs from a bounded tail of accepted receiver samples. UI updates
can skip whole views while the native sample history still covers that span.
The caption gives the modeled receive time at the end of the displayed batch.
Each image stays in place until delivery of a newer batch.
Unavailable input and the unfilled part of the three-second replay appear
blank. The Pattern evidence axis uses a signed logarithmic scale for log
evidence and its threshold, with exact values in **Pattern steps**.

Carrier presets use the native occupied DATA bandwidth, including spreading,
pulse shaping and gating, plus the declared oscillator and channel allowances.
The Link Planner reports the same planned band. Half the inner Rate is offered
when it fits the waveform, sampled band and any enabled Helper. This choice
is intended for radio hardware with suitable baseband conversion and filtering.
Higher recommendations leave a lower edge of at least 375 Hz without Helper
or 1400 Hz with effective Helper power. The preferred higher carrier is
1725 Hz if it fits. With Helper it tries 1775 Hz next, then searches upward
in 5 Hz steps. Without Helper it searches upward in 5 Hz steps from 1725 Hz.
With Helper the list also offers 1525, 1575 and 1775 Hz when they fit.
When the current baseband frequency becomes invalid, the higher recommendation
is used if it fits. The half-rate preset is the fallback when it is the only
recommendation that fits.

The shared **GPU** checkbox sits immediately left of **Developer**. Fast Modem
and Legacy Modem use the CPU and show **GPU** unchecked and disabled. Returning
to Robust Modem applies its existing GPU preference and device availability.
The checkbox remains off and disabled during startup discovery. When no explicit
`--gpu` preference is loaded, it defaults on if a compatible physical GPU initializes
on the machine running that receiver. Without one, it stays off and disabled, the
receiver uses CPU processing, and diagnostics show the discovery reason. The
same rule applies to desktop and zLab workers using the devices they can
initialize. Explicit launch settings `--gpu yes|no` and manual changes remain
preferences. Generated launch commands omit `--gpu` in automatic mode so they
use device discovery when run on another host. `--require-gpu` requires GPU
initialization and reports failure if it cannot initialize.
Enabling GPU initializes the selected physical device on the native session
manager, away from the UI thread. The selector tries usable CUDA first when
compiled, then a compatible physical Vulkan device. FP64 force uses CPU when
GPU selection is automatic. An explicit GPU request with FP64 force is invalid.
The selected device and selection or fallback reason appear in diagnostics.
Clear **GPU** between runs to use the native CPU path in the same application.

The [Search arithmetic preference](search-arithmetic.md) persists as
`--search-arithmetic default|fp32-min|fp64-force`. Automatic native CPU processing
can use Q15 spectral products with FP32 FFTs, FP32 products or a qualified FP64
chirp-Z route; sensitive stages retain FP64. With GPU enabled, FP32 minimum
selects FP32 CUDA bulk work (the current CUDA automatic FFT path already uses
FP32), with higher precision retained for sensitive stages. Vulkan FP32 minimum
selects its FP32 search path and disables the Default-only native chirp-Z
crossover. Combining GPU with FP64 force is explicitly unavailable and rejected.
The displayed policy is distinct from actual per-slot routing and precision in
receiver diagnostics/receipts.

GPU readiness identifies the device; positive GPU scored-row evidence identifies
executed work. CUDA performs GPU coarse and bulk fine work when selected by its
automatic route. Vulkan performs GPU
frequency-grid search while Helper processing, FIR/template preparation,
native lag/tight-clock routes, fine tracking and sensitive host scoring retain
native CPU processing. On an NVIDIA Blackwell device with the OpenCL module,
eligible searches use the dense FP4 search with its device template bank and
qualified fine statistics use resident FP4 projection instead. The CUDA automatic policy also routes qualified small public
fine blocks through canonical native fine processing while retaining CUDA
coarse work; its native-fine session count and fallback reason are shown
separately from arithmetic precision. The supported geometry and bounded
[complete-stream measurements](validation.md#nvidia-and-intel-gpu-toggle-integration)
define its qualification; routing alone does not prove acceleration. Receipts and
diagnostics distinguish backend, executed stage work and fallback/selection
reason. CUDA workspace admission is shared
across sessions, bounded by available device memory with runtime headroom, and
cancellable; status polling uses a cheap receipt query. Automatic Vulkan
admission discovers a backend-wide workspace budget from available physical
device memory after runtime headroom, and leases each whole coarse session from
that shared pool. Diagnostics show current and peak leases, the largest owner
lease, waiting sessions and any native coarse fallback count. If a geometry
cannot fit even the smallest admissible Vulkan shape, its coarse work falls
back to the native CPU path and is reported as `native-vulkan-workspace`, never
as GPU work. Explicit pinned Vulkan probes may still use their configured
per-owner limit. Vulkan's bounded persistent program cache remains separately
charged; on an APU, device allocations count against shared host RAM. Both
routes preserve the default `W=2*H` worker budget. This control does not promise
a speedup for every geometry. Actual device and performance qualification is
recorded separately in [validation](validation.md#native-gui-integration) and
[measured scope and limits](triad-performance.md#local-radeon-vulkan-processing).

Robust keeps one Target SNR shared by Console, Link Planner and saved
`--target-snr`. Waveform selection uses canonical automatic defaults. Helper
placement uses the fixed high/low pilots and separate auxiliary tone; an invalid
selected IF/rate fails configuration explicitly. Pattern/tone and Helper
frequency controls and their launch overrides remain removed.

The Robust **Wrong Key Admission** choice is immediately left of Encryption key
entry and persists in launch settings as
`--wrong-key-admission`. It defaults to `current`. GUI reception always uses
the unfiltered baseline for acquisition and decoding, retaining compact counts
for the stronger choices. Changing this dropdown refreshes Signals and Files without
reconfiguring the receiver, including during reception/transmission. It leaves
the transmitted waveform, duration and original decoded content intact and
remains retained while Fast or Legacy is selected.

Choices show approximate HF reference visibility losses:

| Choice | Estimated loss shown |
| --- | --- |
| Unfiltered | No added filter loss |
| 2/3 reduction | ~1 dB |
| 1/3 reduction | ~2 dB |
| 1/10 reduction | ~3 dB |
| 1/100 reduction | ~6 dB* |
| 1/1000 reduction | ~6 dB* |

The compact labels omit the space before `dB`; `*` identifies an extrapolated
model target, as explained in the control's help.
The rounded estimates summarize coarse tested grids, not confidence bounds or
universal sensitivity limits. The deeper choices share an estimate because the
measurements do not resolve distinct dB costs. These estimates concern visibility; the
original unfiltered reception is preserved.
Here a fraction means wrong-key DATA bits **remaining relative to Unfiltered**
in the static-HF reference: 1/10 means 90% filtered. The two deepest choices
are extrapolated model targets. Saved tokens are respectively `current`,
`guarded`, `strict`, `very-strict`, `extreme`, `maximum`; existing settings
remain valid. The numeric target is distinct from the multi-bit row rule.

Completed rated Robust records are visible when at least half their baseline
DATA bits pass the chosen filter; ties stay visible. The view reports passing
bits over admitted DATA bits, excluding physical erasures and quiet slots.
Pending records remain visible until completion. Fast, Legacy, Helper and
unrated records stay visible; missing Robust evidence is identified rather than
assigned confidence. Hidden selections cannot supply copy, paste or save
actions. Selecting Unfiltered restores hidden records still retained in memory;
already exported files are unchanged. This is a browser visibility policy,
not bit erasure followed by FEC re-decoding or a message-level probability.
The display reports the hidden count. Strong wanted signals can also be hidden,
and higher SNR need not restore visibility; see the measured
[tradeoffs](validation.md#reversible-wrong-key-admission-history--15-november-2026).
No calibrated wrong-key/day rate, universal dB loss or authentication guarantee
is provided.

Robust text accepts up to 1 MiB of decoded bytes, with up to 4 MiB of escaped
editor representation. Local edit frames allow up to 4 MiB for this declared
Message control; the shared bridge enforces each control's published limit. Other
event kinds and ordinary fields retain their 1 MiB ceiling. A 6 MiB JSON-text
expansion preflight preserves the 8 MiB snapshot/frame envelope and rejects
drafts whose escaped presentation would exceed it. Text of at most
16 bytes keeps its short profile; longer
text uses fixed marker/codeword intervals. Attachments remain unsupported by
Robust. Exact raw-bit drafts remain 1–208 bits. Long compression and wire-length
preparation run off the UI thread on Transmit; the active transmission retains
its own count while the user edits the next draft. Received long messages retain
bounded diagnostic bits, so exact-raw copy is available only when the complete
bit sequence was retained. Source limits and authentication caveats are in
[protocol](protocol.md#native-long-message-intervals).

Transmit, Cancel TX, Transmit noise and Helper-only transmission dispatch to the
same native session. Noise uses fresh independent DATA keys and encryption;
Helper metadata uses the public Amateur key in that mode. **Force next
transmission** appears only for the same-key waveform-address reuse lock. It is
a one-shot override of that lock and separation wait, preserves reuse history,
and retains draft, key, device and resource checks. Cancellation does not reset
the public calendar or erase reuse history.

The bounded TX generation scope shows source and wire previews, both current
frame DATA pattern alternatives, and the FHSS hop seed. The separate live
Pattern evidence and Pattern steps views show native receiver observations and
score records.

The **Link Planner** shares the Target SNR and shows native DATA duration,
modeled detection, nominal host workspace, and available local receiver
samples on one target graph. Committed targets and the Stronger/Weaker controls
use the nominal workspace check. Committing a changed planner target starts the
same two-trial simulation as **Run simulation**. The trials have no elapsed-time
cutoff. Cancel the simulation on the Link Planner or with **Cancel TX** on the
Console. The launch-command editor preserves shared on-air settings. A
scheduled live transmission shows the seconds remaining until its start.
See [Link Planner](link-planner.md) for sample and model scope.

## Received content and drafts

Apply the same received-text restrictions before content appears in a GUI field,
clipboard request, draft, or preview. Use the sanitized presentation, not
original received bytes; preserve the original payload only for bounded in-memory
storage and an explicit operator-selected save. Raw-bit views may retain exact
bits without turning rejected source bytes into text. See the
[received-text policy](security.md#received-content-presentation) and
[receive processing boundaries](receive-processing-hardening.md).

Use `received_row_text` on received fragments in signal previews, filenames and
single-line reports. It maps each LF to a space in addition to the ordinary
byte filter. Keep status and message content distinct even without color.
Robust and Fast use separate record cells. Matrix previews are labelled,
including while awaiting a second quiet slot. For a completed text candidate,
**Text** and **Info** switch the selected readout between a message body and
receiver diagnostics. Its heading stays outside the scrollable content.
Dedicated text views, including the Legacy transcript, and explicit clipboard
copies retain permitted line breaks. Copy from the filtered source, never
from the preview label. Recheck pending platform actions before dispatch.

Keep draft edits separate from received records. A receive result must retain its
identity and status while an adapter redraws or changes pages; stale asynchronous
updates must not overwrite a newer selection. Pending content, when supplied by
an active modem, must remain visibly pending and must not gain completed-message
copy or save actions prematurely. Shared rows, selection, and safe copy behavior
belong in the application layer, not separate toolkit-specific modem logic.

An abandoned pending Robust episode is marked rejected before its display
identity is released. While boundary recovery is active, its status explains
that the receiver is waiting for its configured count of scored quiet slots. Raw Pattern steps
continue during recovery, and a later episode gets a fresh identity. Rejection
does not grant completed-message actions or transfer a later episode's evidence
to the old row.

Reception history remains RAM-only. The Matrix browser keeps up to 64
records. It also evicts older entries to keep received text, files, row
labels and rendered details within a combined 128 MiB budget.

The separate Signals browser retains at most 4,096 records
(formerly 64), with the existing bounded text/raw-bit previews. It applies
one combined 256 MiB retained-workspace budget to cached content and charged
history/metadata, evicting old records/content as necessary. This is not raw
audio/IQ retention or persistent storage across restarts. File filter evidence
shares the cached payload's identity/lifetime, even if its signal row expires.
Changing a filter never itself evicts or supersedes an underlying reception.
The lists show bounded pages of 64 records, with Older/Newer navigation and
stable reception identities; all retained matching records remain reachable.
Navigation rows cannot supply content actions. This keeps dense history within
the shared 8 MiB frontend snapshot envelope even with a large editor draft.
Retained-workspace charging is distinct from total process or transient RSS.

## Audio and lifecycle

Audio-device selection, channel routing, playback volume, and format labels are
shared application settings. Platform audio adapters report failures through
the owning service response, preserve the selected mode, and do not silently
replace user settings. Starting or stopping one modem must not dispatch stale
work to another. Cancellation and close operations stop only the work owned by
the active application generation; delayed replies from an earlier generation
are ignored.

Hiding Fast preserves an active transmission or duplex loopback test and its
audio ownership until it finishes or is cancelled. Receive-only Fast listening,
including idle monitoring in loopback mode, stops when another modem is
selected, allowing the shared device handoff.

## Presentation and native adapters

Pages declare controls and actions once. Adapters present the same text, values,
availability, and state, subject to native glyph metrics, popup placement, and
platform dialogs. Shared colors and application chrome preferences come from
the shared theme/layout declarations. Full-window plots and bitmap content are
produced by shared code; native adapters do not compute modem or receive state.

Fast uses an 800-logical-pixel default height and a 720-logical-pixel minimum.
Its compact layout places the six receiver-declaration fields together in the
Console row. Fields retain their positions and widths when Developer mode hides
or reveals a setting. The Signals browser has room for a wrapped preview at
the minimum height and grows at the ordinary height. The layout covers Console,
Simulation and Modem details, with profile, audio and action controls accessible
across tabs. Both adapters apply the same
content-size limits through their native window sizing APIs.

Matrix opens at 1244×840 logical pixels with an 800-pixel minimum height.
The Console plots grow with the window, with the active FSK rate and tone
spacing in the bottom diagnostic row. Switching to Matrix fits an oversized
restored window vertically to keep the footer on the display.

Robust uses a 1244×976 logical default and a 920-pixel minimum height. Legacy
uses a 1040×760 logical target and an 880×600 minimum. The Robust Setup page keeps
its calendar, local noise model, carrier-spacing and DATA-cadence choices,
reception notes and resource charts within the compact viewport.

Features using existing controls should change shared declarations and
application mapping only. Preserve selection and draft state when changing tabs
or switching active modems. Keep unsupported or unconfigured actions explicitly unavailable with their
reason; implementation coverage and validation limits must remain visible.
