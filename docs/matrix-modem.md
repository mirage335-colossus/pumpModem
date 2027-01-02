# Matrix Modem

Matrix Modem is available in the Data Pump modem selector. The native
implementation in `src/matrix/` and `include/datapump/matrix/` provides
experimental ten-bit HF and [Sub9](#sub9-waveform-and-carrier) profiles.
The shared GUI, live audio and headless simulation use those same waveform
and receiver paths.

## Operation

Selecting Matrix Modem opens **Console** and starts listening automatically
when the audio device is available. The default **Operation → Live audio**
pauses input for transmission and reopens it afterward.

Choose **Live duplex audio** to keep receiving while transmitting. Once input
is ready, **Transmit** and **Transmit noise** open playback independently.
Capture, scoring, incoming messages and their quiet slots continue on the
same timeline. **Cancel** stops playback and leaves the listener running.
The usual transmit quiet wait still applies after sending DATA. During
playback, **Scope view** initially shows **Transmit output**. Select **Auto**,
**Captured I/Q** or **Decoded tones** to inspect reception while sending.
The display returns to receive follow when playback ends.

Duplex requires simultaneous input and output on the selected audio route.
Use separate, adequately isolated signal paths. Matrix does not cancel local
echo, so a coupled output can mask a peer or appear as a received message.
If the output cannot open, Matrix reports the failure and keeps listening.
Switching to **Simulation** stops both streams.

Console shows captured I/Q and its FFT before detector scoring.
With the 6.25 Hz profile the rows are 160 ms. It retains
512 rows and displays the newest 128 rows during live follow, about 82 seconds
of history and 20.48 seconds in the live viewport. Frequency is translated by
the configured tune offset. Captured rows and scored receiver decisions are
identified separately.
The waterfall uses dim blue for lower levels and white for the top of the
active plane's scale. Thin amber brackets sit outside the detected tone's
frequency bin so its intensity remains visible.

The compact link declarations at the top of Console apply automatically.
Normally leave **Carrier frequency** on **Auto** and set **RF shift (Hz)**
in the [shared transceiver row](gui-contract.md#shared-transceiver-controls).
Matrix can display shifts in kHz. Bare inputs and saved `--shift` values
are in Hz. You can also enter a frequency with units, such as `450,000 kHz`.
An entered carrier is the absolute frequency including RF shift. The local
audio center is the entered carrier minus the shift. The same carrier field
accepts manual entries and the [Sub9 presets](#sub9-waveform-and-carrier).
Choose **Acoustic**, **Sub9**, **EME**, **HF**, **VHF**, or **UHF** from
**Select preset** at the right of the tabs to apply a complete link
configuration. This selector and the QR brightness dropdown appear on Console.
The VHF and UHF presets use 144 MHz and 450 MHz RF shifts,
respectively. Both use 40 W, 200 dB path loss, −174 dBm/Hz noise, a 3 dB
reserve, a crystal baseband, an IC-7100-class RF reference, and HF Best
spread. Waveform, carrier, and oscillator environments are set to Auto.
Both presets use [coded MFSK](#preferred-fsk-rates-in-auto) with a
1,850 Hz audio center. With hopping off Auto selects 6.25 symbols/s
for both presets. Use matching Auto plans at both ends.
The QR preview shows the outgoing text draft if it fits a QR code. It excludes
any attached file. Use the dropdown to the left of **Select preset** to set
**Normal**, **Dim**, **Dark**, or **Off**. Click the preview to enlarge it
for scanning. [Optical QR transfers](qr.md)

For fixed-dial direct control, choose **Radio control → IC-7100 USB**.
For an attended contact using Legacy tracking, first choose the satellite
and operation on Legacy Satellite, then set **Satellite Tuning → FORCE:
Legacy Modem** and switch to Matrix Console. The satellite tuning bar
stays in the shared row. The [green forecast](matrix-satellite.md#satellite-tuning-bar)
on Legacy shows Matrix's nominal Auto search. Drag the upper needle to
correct the return without changing the uplink. Check that the relay
supports a linear data split and verify the pass and paired USB audio.
These Console paths
require operator keying. The moving
radio dial does not redefine the agreed Matrix channel on each Doppler
update. For automatic pass scheduling use [Matrix Satellite](matrix-satellite.md)
instead.

**Fixed RX → Force WideIF** lets fixed-frequency Console receive through the
IC-7100's 12 kHz IF. The [shared control](gui-contract.md#shared-transceiver-controls)
defaults to **Auto**, which uses ordinary audio for fixed-frequency Console
reception. Both settings keep WideIF for Matrix satellite reception,
including passive reception and Matrix Console following Legacy digital
satellite tracking. For a fixed USB or LSB dial, the second VFO keeps the
original DATA transmit frequency and sideband. Wait for the confirmed USB route.

The receiver translates the acknowledged RF dial and applies the local
clock corrections before the normal decoder. LSB is conjugated so the
tone order matches the original audio. On ordinary full-width coded
MFSK, a moving-tone search can first recenter a displaced signal by up
to ±6 kHz. The available range depends on dial placement and the
[measured IF shoulders](matrix-satellite.md#automatic-matrix-reception).
A persistent carrier alone cannot identify a word. Sparse or competing
signals can defeat coarse acquisition. Keep the agreed oscillator models
and fine search. Hopping, compact grids and active Helper tracking use
their own search on the translated input. This receiver choice is
independent of the wide-offset waveform settings in a link plan.

Turn on **Developer mode** to see the **Matrix Modem**, **Matrix Simulation**,
**Matrix Processing**, **Matrix Transmission** and **Test Suites** tabs.
Simulation-only sessions omit **Matrix Transmission**. The **Matrix FHSS**
tab appears for **Fake: List** outside satellite tuning.

Developer mode also shows **Link command** and **Load** in the QR
area. Copy the accepted declarations for diagnostics, or paste a Matrix
link command and choose **Load** to apply its link budget, oscillator and
spread settings. The preset selector is available in both views.
Advanced waveform overrides and message drafts are configured separately.
The Console action shows **Transmit** for either live mode and
**Run simulation** for Simulation. Switching into Simulation
clears the plots and their cursors. The received-message browser keeps up to
64 records. Starting a new simulation, changing keys or clearing history
removes earlier messages.
The Console **Security** and **Encryption key entry** controls select the
public Amateur key or a named entry from a keyfile. Use **Open keyfile…**
or **Generate keyfile…** to manage the file through the shared key service.
Set [**FEC Channels**](#frequency-and-fec-channels) to the same name or number
at both stations. The default is zero.

The transmit editors sit above the received-message browser,
followed by the I/Q scope and detector waterfall. The waterfall sits beside
the selected receiver decision and per-tone phase plot. Select a received message
to inspect its details and seek to its latest observed DATA tone.
The plots resume live follow after three seconds without inspection gestures.
If the plot history has expired, the message details show that the samples are
unavailable.
The editor label ending in `→` marks the draft selected for
transmission. **Transmit bits** previews encoded text when it fits and shows
the bit count for larger drafts and attachments. Editing the bits selects Raw.
**Use text** and **Use bits** stay beside their editors. A `+` marks the
selected text or bits. **Attach file…** stays visible and requires a loaded
private encryption key. With a file attached, **Use file** returns to it
from either editor and **Remove file** discards the selected file.

### Shared text dictionary

**Use matching builds at both ends.** This revision changes the text codes
used by Matrix and [Satellite Tunnel](satellite-tunnel.md). There is no
on-air version or automatic detection. An older peer could display different
text even when it received every word correctly. Raw bits, attachments,
ten-bit DATA words, keyed phase transitions, interleaving and physical
quiet-slot completion keep their existing formats.

The [shared codec](../src/compression_short.cpp) encodes each exact
lowercase occurrence of `ab3pi` as one ten-bit token, even within a longer
string. It preserves case and uses the following consecutive codes for
all other bytes, most significant bit first.

| Input in code order | Bits per byte | First code |
|---|---:|---|
| Space followed by `aknw301` | 4 | `0000` |
| `bcdefghijlmopqrstuvxyz2456789` | 6 | `100000` |
| `/-` | 7 | `1111010` |
| `.,:` | 8 | `11111000` |
| `;?!` | 8 | `11111100` |
| All other bytes, including uppercase | 16 | `11111111` followed by the original byte |

The four ten-bit patterns starting with `0xfb` have fixed assignments.

| Code | Assignment |
|---|---|
| `1111101100` | The five text bytes `ab3pi` |
| `1111101101` | Matrix private attachment collision escape, only with the full matching prefix |
| `1111101110` | Reserved |
| `1111101111` | Reserved |

Keep both reserved entries unused for ordinary compression. Assign either
only on explicit request and demonstrated need for a future callsign or
a crucially important message. The text decoder rejects both entries.

For short pages, type lowercase if appropriate. `ab3pi` fits one DATA
word. Both `ab3pi 0` and `ab3pi 1` take 18 bits before padding, two DATA
words. `ab3pi 1 go` takes 34 bits, four words. `AB3PI 0` still takes 76
bits. A callsign or trailing digit is ordinary text and triggers no action.
No station setting, callsign lookup or special syntax is required.

The original [theoretical comparison](../_ref/algorithms-matrixModem/fsk-short-dictionary.cpp)
weights each of the 4,689 distinct base calls in the bundled FT catalog
equally, in lowercase, with either suffix equally likely. Mean DATA words
per call plus space and digit fell from 6.24 to 4.17. Giving only space
and `aknw3` four bits and `ers457` five took 4.37. All 9,378 selected-table
examples fit within 44 bits. This sample excludes portable suffixes.
The [sample results](../_ref/algorithms-matrixModem/fsk-short-dictionary.txt)
also show the trade-off. Ordinary lowercase prose grew from 4.53 to 5.26
bits per byte, while a report with digits and punctuation fell from 6.34
to 5.15. The dedicated `ab3pi` token lowers that report to 4.91 bits
per byte and leaves the catalog results unchanged. These are source
lengths before channel coding and repetition.

Text of up to 64 bytes without a file uses the same compact format with
either key. It adds no marker or authentication tag. Matrix uses the fixed
prefix table, packs the compressed bits directly into ten-bit DATA words
and fills any unused bits of the last word with ones. The receiver consumes
whole prefix codes before discarding that final padding, which preserves
trailing spaces. Private dictionary text that would begin with the exact
120-bit raw attachment marker prefix has its first five bits replaced by
`11111`, yielding the first word `1111101101`. The
receiver restores those bits only on a full exact match. This adds no bits
and distinguishes generated text from attachments. Deliberate raw bits can
still match either format.
For example, `t` compresses to `110000` and sends the single word `1100001111`.
The Console estimates DATA airtime separately from the following quiet time.
After playback ends, **Cancel** counts down for up to five seconds of the
remaining quiet wait. If quiet time remains, **Cancel quiet wait** releases
the transmit wait while the receiver continues listening. Skipping the
remaining wait can leave the far-end receiver without a scored quiet slot.
Raw mode accepts 1 to 890 bits and pads an incomplete last word with zeros.
The receive browser shows each preview on one line. It labels a valid
interpretation **Possible text** because raw words can also form valid text.
A first quiet slot can produce a provisional preview when a second quiet
slot is required. Once the message closes, **Text** shows the filtered message
with its line breaks. **Info** returns to receiver details, including exact
bits when available. Compact messages normally open on their bits and long
private messages open on their text. A satellite **Pass ended** or
**Interrupted** row with possible text opens on that text with a partial
warning. Both text peers need the same framing version.

On Console or Satellite, double-click a completed text row in **Received
signals** to copy all pages of its filtered message with line breaks.
A single click selects the signal. Provisional previews, raw-only records,
attachments and potentially partial **Pass ended** or **Interrupted** messages
cannot be copied.

**Public Amateur** allows compact text and raw bits. For longer text or a file,
select **Private keyfile** and the same named key at both stations. Choose
**Attach file…** to select one binary file of up to 4 MiB. Attaching selects
the file draft. The text draft remains separate and can be selected with
**Use text**. Use **Remove file** to discard the file selection. Private text
uses the application's 4 MiB editor limit.
Use matching builds at both ends. Text-only messages use the fixed prefix table
and pad with ones at any length. Attaching prepares one XZ stream using
LZMA2 preset 9 extreme and CRC64. Every file is wrapped, including empty files
and existing .xz files. The dictionary is capped at the useful source size,
with a 4 KiB minimum and 4 MiB maximum. During **Compressing…** the GUI can
service other work without flushing the stream or resetting the dictionary.
**Remove file** cancels preparation. The shared in-band marker containing
the filename precedes the stream. A one bit followed by zeros pads the result
to a ten-bit word boundary. Matrix adds no file length, message authentication
tag, or message-level Reed–Solomon coding.
Check the airtime estimate before sending. The selected waveform, calibrated
playback workspace and simulation memory limits can further restrict a run.
At 62.5 Hz with one copy and no hopping, each ten-bit word takes 0.512 s.
Even 1 MiB **after compression** takes about 4.97 days for the payload alone
(838,861 words), before the filename, any lead-in and scored quiet.
For long direct playback, Matrix reserves UTC addresses as it prepares
the audio. A physical block can expose any word in the current interleave
group. Just before a group boundary, the transition also uses the first
transmitted tone of the next group. Stripe rotation can put a later
word first. Cancelling protects addresses through that word and leaves
the unused tail available.

After the configured scored quiet interval, Matrix checks the single XZ
stream incrementally. After **Checking XZ**, **Attachment** shows the filtered
filename and original size. **Save file…** stays disabled until the check passes. A
**Corrupted** result removes the decoded attachment from the receive entry.
Unsupported options or limits show the reason and prevent saving. An explicit
save decompresses one layer to the original bytes, even if the original was
itself an invalid .xz file. The dialog suggests the original basename if it
passes the [received filename check](security.md#received-attachment-names),
otherwise `received.bin`.
Choose a new local destination. The application never opens the saved file.
File transfer works with Shellcode mode off. For long messages, the arrows in
the text header step through the complete text in 128 KiB pages.
[Matrix integrity and replay limits](security.md#matrix-messages)

Choose one or two scored quiet slots on Console. One is the default, and both
peers must use the same count. Matrix Satellite uses five. See
[cross-word interleaving](#cross-word-interleaving-for-coded-mfsk) for
the extra listening time after some transmissions.
With two slots, the receiver previews possible
compact text after the first scored quiet slot. **Delete message**
is in the browser header. Use the standard top-right **Clear received** to
clear the list, plots and queued receive work. Both hide a removed incoming
entry through its scored closure while reception continues. Use the
scrollbar, wheel on any plot, **Previous row** or **Next row** to inspect
history. Moving through scored events updates the plots, receiver decisions
and selected message together. **Ctrl+wheel** on the scope, waterfall or phase
plot zooms all three in time around the current observation. Scroll out to
return to the normal scale. **Follow**, the scrollbar's down arrow, or three
seconds without inspection resumes live follow at normal scale. An active
scrollbar drag keeps the selected time in view while capture and scoring continue.
At normal scale the scope spans one configured word plus 20%. Captured I/Q
fills that window as samples arrive and uses bounded min/max summaries for
longer profiles. The compact **Scope view** selector is at the top of the right
sidebar, beside the plots. Visualization controls sit below the plots. The
bottom row shows replay controls, status, the FSK rate and tone spacing in Hz,
estimated link margin when available, and CPU/GPU activity. The waveform
selector starts in **Auto**. The diagnostic follows the active receive,
transmit or simulation waveform, including during replay. Otherwise it shows
the geometry ready for the next operation. **TX Volume** at the far right
adjusts playback gain for the next live transmission. The default **100%** preserves the original sound-card
output level. The Console leaves the system mixer alone. For eligible
[Satellite Matrix playback](matrix-satellite.md), values through 100%
scale the samples at the same temporary IC-7100 mixer reference.
TX Volume leaves received audio, simulated levels and link-planner power
unchanged. Higher values can clip ordinary output.
The embedded counts report completed work over the last ten seconds.
**J** includes simulation rendering, projection and scoring assignments.
Live rolling projection uses **C** for cells. The traces show Data Pump's process CPU utilization
relative to available CPU capacity and the monitored GPU's device-wide
utilization. Matrix matches the receiver or rendering adapter to driver telemetry using
its device UUID or unique PCI address. Short jobs can fall between samples.
Missing samples leave gaps. The display shows **N/A** when
the visible interval has no usable telemetry.
**Auto** uses decoded tones when a measured tone is
in the displayed time window and shows captured I/Q while waiting for tones.
During transmission, the scope shows decoded tones
from the generated signal for the submitted draft. The TX waterfall shows
that signal over the displayed Matrix frequency grid. TX observations use
source time before device buffering. At the end of transmission, both plots
return to receive follow and the previous receive scope view. Select
**Transmit output** to inspect the retained TX tones or the simulated signal
before the channel.

**Receive spectrum** is the default waterfall plane. It plots audio-bin
power from the receiver's actual input across the configured search band,
within the retained capture bins. Simulation uses the modeled noise power per
FFT bin as a common reference. Live audio tracks a smoothed noise estimate
across the receive band. The estimate rises gradually and falls more quickly
after the input quiets down. Noise and weak tones use a narrow color scale
relative to that floor. When a strong input would clip a substantial part of
the band, the live display extends the upper scale immediately and returns
gradually as the input quiets. Each captured row keeps its noise reference
and upper scale, so later input cannot recolor earlier rows. The caption
gives the reference and resolution. Retuning future link settings keeps the
original capture geometry when replaying a completed simulation.

For long held tones in live HF, Receive spectrum averages recent full FFTs
in linear power relative to their stored noise estimates. The lookback is
bounded to 256 FFTs and a quarter of one tone. A declared carrier slew
shortens it further to limit motion during the lookback to half a bin. The
caption reports the lookback, and the display uses a narrower −1 to +3 dB
noise-relative scale once 16 looks are available. Gaps, partial rows and
broadband overload reset the average. Power averaging reduces noise
variation at the raw FFT resolution. Each result is displayed at the time
of the newest contributing row. Captured FFT shows individual measurements.
A native synthetic check used a stable tone 9 dB below one FFT bin's noise.
Across 128 displayed rows, 256-look averaging put the tone above the local
background in 75% of rows versus 40% for individual FFTs. The line remained
faint in some rows. The lookback was 40.96 seconds at 6.25 Hz spacing.

For long simulations, the receive spectrum averages up to 256 evenly spaced,
non-overlapping FFTs per time interval in linear power. Each interval uses
up to a quarter of its complete FFTs, with a minimum of one when any fit.
The FFT length uses the active IQ rate, tone duration, Doppler spread and
oscillator slew. The caption shows how much IQ contributed and the elapsed
interval it represents.
This makes sustained weak tones easier to see against noise without using
decoded tone identities to build the spectrum. Narrow, stable tones benefit
from a longer FFT aperture, while spread and drift limit that aperture.
The noise-relative scale is normally −3 to +9 dB for a single FFT and
−1 to +3 dB for the long replay averages. For a strong single-FFT simulation,
Receive spectrum and Captured FFT use a higher ceiling fixed from the peak
measured above modeled noise across the replay. Levels through +3 dB keep
their original color scale and higher values share the upper half of the
palette. Both views report their display range in the caption. Sub9 averages
use shorter replay intervals when the tone hold is short and a fixed −5 to
+10 dB scale. Zero padding
samples each 200-second spectrum at 1.25 mHz steps. The aperture's 5 mHz
resolution remains the same. When pixels are wider than the frequency bins,
each pixel keeps the strongest included bin so narrow lines remain visible.
[Periodogram averaging](https://doi.org/10.1109/TAU.1967.1161901) · [Spectrum Lab QRSS settings](https://qsl.net/d/dl4yhf/speclab/qrss_quickstart.htm)

**Captured FFT** shows single measured snapshots on the audio grid. Long
simulations keep up to 2,048 snapshots with their original measured aperture
and spacing. **Receiver detector** and **Per-tone evidence** show corrected
receiver data for the selected track after it is scored. For long holds, the
detector tone averages span −0.5 to +3.0 dB relative to the normalized
background. The **Phase reference** selector changes phase readouts. The TX
waterfall shows the emitted waveform before the simulated channel. Follow
keeps the latest decision available as the plots advance on the capture timeline.
For the 1 mW, 175 dB HF Typical example with −174 dBm/Hz input noise,
the received C/N₀ is −1 dB-Hz. An aligned tone contributes −12.94 dB
signal-to-noise ratio in one 15.625 Hz raw FFT bin. Across 32,768 paired
native FFT observations with and without a centered tone, mean bin power
rose by 0.211 dB, compared with the calculated 0.215 dB. A native CPU replay
with the declared diffuse channel and oscillator motion retained 2,048 FFT
snapshots plus 512 averaged spectra, usually 256 FFTs at 1.953 Hz per bin
over 628 s intervals. A single quiet bin across the averaged rows fluctuated
by 0.28 dB RMS around the modeled floor. The 1,150-pixel-wide raster showed
faint narrow traces in DATA and the same background scale into scored quiet.
The run recovered the word and closed on one scored quiet slot. Capture and
progress observers together accounted for 2.07 s of the 96 s local run.
In the 1 mW, 180 dB HF moderate Console check, each regular FFT measured
0.16 s and snapshots were spaced 128.16 s apart. All 2,048 snapshots remained
available after quiet closure. Selecting `t` showed the same 13 DATA excerpts
in Auto and Decoded tones at a 1,138-pixel scope width. Each measured 0.16 s
and was mixed to 12.5 Hz.

Select **Decoded tones** under **Scope view** to inspect a word after the
receiver accepts it. The trace uses the fitted timing and carrier to mix each
measured tone to twice the waveform profile's nominal frequency spacing.
This gives two cycles in one reciprocal-spacing interval and four in a tone
held for two such intervals. The current 6.25 Hz spacing gives a 12.5 Hz
scope frequency, with two cycles in 160 ms. The blue reference uses the keyed
phase of the decoded candidate. When the observations agree, the display applies one
common receive phase correction per word. With insufficient agreement, the
keyed sine remains visible and the caption flags unverified alignment. A
receive phase offset can then contribute to the excursions.
When the measured trace follows the reference closely, the two read as one
thin blue line. Where the traces separate, the fill shifts from amber beside
the reference to red farther away. The measured red outline stays substantially
brighter than the fill. The fill and tone bracket brighten with the median
magnitude of the filtered complex samples. Fill contrast above the background
follows the square of the relative tone amplitude. Received tones are compared
with the strongest typical level in the same scored word through the cursor,
including tones outside the zoomed view. Transmit brightness uses the output
sample scale. Bright red spikes mark brief high-crest samples within the
observed tone intervals. Each bracket marks an observed flat tone interval.
At Sub9 word scale, a 10 mHz scope trace can contain dozens of cycles per
tone. The overview shows two measured cycles per visible tone in labeled
strips. Zooming resolves the elapsed-time trace. The caption labels the
downmix in mHz and reports the physical observation window.
With extended holds, the receiver retains brief I/Q excerpts and places them
at their original capture times. At broad zoom the main scope displays the
latest available excerpts side by side and separates them with blank columns
for the omitted portions of the holds. The detector waterfall shows the full
scored tone intervals. Select a received message to inspect its last DATA
excerpts. The caption distinguishes the latest shown excerpt from a later
inspection cursor. Coherence and impulse indicators describe the excerpt, and
phase alignment remains unverified because the detector combines power across
the hold. Ctrl+wheel magnifies the excerpts and restores elapsed-time spacing
when the scope window fits within one excerpt. For ordinary tones that are
too narrow to resolve, the scope draws their measured amplitude envelope
with a detail trace of the newest visible tone.
On TX, the observer uses the submitted waveform's known tone schedule and
measures the generated samples in each flat interval, taking only a brief
excerpt for extended holds.
The native observer filters and downsamples the mixed waveform, targeting
about 16 retained points per scope cycle. The per-tone storage bound can
reduce that density on long holds. Each recorded tone retains its timebase,
and the scope uses the physical time of each filtered point. Short impulse
markers retain their sample offsets separately from the filtered trace.
The number in each bracket is measured coherence as a percentage. It compares
coherently combined power with the mean power of independent in-tone
projections to measure phase consistency.
The caption shows the latest tone within the selected scope window when
the brackets are too narrow for text.

Use **Console** to declare the link and see its application state.
**Matrix Setup** contains the detailed estimate, manual geometry,
audio device, address namespace and compute policy. GPU is enabled by default.
**Default (fastest)** compares the eligible CPU and accelerator strategies as
work repeats. **CPU only** or turning GPU off uses host processing. **GPU only**
requires Vulkan for coarse energy scoring and sends supported projection and
coherent scoring work to devices. The host prepares work, checks device results
against the CPU reference and handles unsupported trials and numerical fallback.
Matrix Processing shows the active mode, work counts by stage and any fallback.
Coded MFSK supports Vulkan projection and word scoring. **GPU only**
requires device scoring. Automatic can split the search across host
workers and available adapters, with [CPU checks](#coded-mfsk-device-scoring).
A running simulation retains the settings it started with.
Agree on the address namespace (epoch), key, waveform, logical channel,
FEC channel, copies, tone hold, hopping and position pool at both ends.
For terrestrial use, the logical channel comes from the nominal carrier.
For satellite use, it is the canonical spacecraft name plus `/console` or
`/scheduled`. Keep both clocks synchronized to UTC.
The built-in Amateur key is public. Each admitted ten-bit word is an inert
numeric value.

### Transmit noise

In either live mode, **Transmit noise** sends random ten-bit Matrix DATA until you
choose **Stop noise** or **Cancel**. It works with empty editors. Each start
creates a temporary key in memory for both the waveform and a separate random
content stream. It leaves the selected key and both drafts alone and sends
no acquisition phrase. In duplex the receiver keeps listening with its
selected key throughout. In ordinary Live audio it resumes on stop.
There is no message-closing quiet wait after noise.

The output follows the current waveform, channel, audio device, TX volume,
FHSS calendar and Console carrier settings. One playback session holds
the DATA key and advances the word addresses until stopped. With Helper
or Aux only enabled, **the callsign is public even in private mode**.
Noise playback always uses the public Amateur key for the Auxiliary.
The pilot and beacon clock runs across DATA words.

Ordinary playback and analytically bounded calibrated modes generate
successive words on demand. Calibrated composite playback prepares and
checks bounded blocks ahead of audio output. Block boundaries preserve
the interpolation state, random cover, Helper phase and DATA calendar.
The guarded Helper starts with one lead. Peak drive and protected-band
checks still apply. A failed check stops playback.

The native audio fixture compares emitted samples against the disposable
DATA schedule and public beacon across successive 512 ms words and a
4 s hop. Direct paired pilots and calibrated Aux only each use one playback.
A separate 62 s guarded Helper and cover check crosses a preparation
boundary with one device open. The low PEP reference case rejects before
opening the device. These checks use a simulated audio provider.

Receivers using an unrelated key should reject the DATA, although statistical
false admissions remain possible. The public Helper can still be detected.
The one-use keys do not occupy the UTC reuse history for ordinary messages.

### Frequency and FEC channels

In **FEC Channels** beside the Console key controls, select **0 (default)**
through **10** or type a name such as `field`. Choose **Suggest** in the editable
dropdown to fill in a random five-digit channel number from 10000 through 99999.
Selecting it again changes the number. Other stations can independently pick
the same number. Both ends of a link must use exactly the same label of
1–5 lowercase ASCII letters (`a–z`) or 1–5 digits (`0–9`). Mixed labels,
uppercase, spaces and punctuation are rejected. Leading zeros matter, so `01` and `1`
select different channels. The GUI and native simulator accept
`--fec-channel field` or `--fec-channel 7`. The simulator reports `fec_channel`.
While a name is empty or invalid, the Console keeps the last accepted receive
setting and blocks new transmissions and simulations until corrected.

Console presets keep the selected channel. A partial link command leaves it
unchanged unless supplied. A complete link command without the option selects
zero. For terrestrial links, the link plan shows the rounded frequency, grid
and FEC channel.

Matrix uses a logical channel address as part of keyed schedule generation.
For ordinary terrestrial links, the address includes the nominal absolute
transmit carrier rounded to the nearest multiple of the smaller of **25 Hz**
and **40% of nominal modulation bandwidth**.
The bandwidth counts full tone slots, excluding receiver search room.
Midpoints round away from zero. The 2,200 Hz waveform uses 25 Hz intervals.
The 25 mHz Sub9 waveform uses 10 mHz intervals, so 8125.004 Hz maps to
8125.000 Hz and 8125.005 Hz maps to 8125.010 Hz.

Satellite operation uses a separate address independent of the physical
carrier. The canonical spacecraft identity and operating context form the
logical channel name. A Matrix Console following Legacy satellite tuning uses
`<satellite>/console`. Matrix Satellite scheduling uses
`<satellite>/scheduled`. Both ends must select the same identity and context.
Examples include `RS-44/console`, `RS-44/scheduled`, `JO-97/scheduled`
and `QO-100/scheduled`. AO-7 A and AO-7 B both use `AO-7`. SO-131 and
UNNE-1B both use `SO-131`. The [scheduled SO-131 grid](matrix-satellite.md#so-131-scheduled-fsk)
uses a distinct keyed placement domain (`0xc5`) and 16 positions. The
waveform distinguishes 31.25 and 62.5 Hz spacing. The additional
[SO-50 schedules](matrix-satellite.md#so-50-sensitivity-and-airtime)
use `0xc6` for the 1 kHz grid and `0xc7` for the 500 Hz grid with a
12.288 s opening period. The original FM placements remain `0xc2` and
`0xc3`. TO-108 retains `0xc4`. Console placements are unchanged.

Satellite uplink/downlink placement, Doppler, thermal displacement,
calibration, receiver acquisition width and the operator's fine tuning remain
physical frequency settings. Changing those values does not change the logical
satellite address. FEC remains an independent channel selector and defaults
to `0`. Waveform geometry, timing, interleaving and the key must still agree
at both ends. The satellite addressing change intentionally produces different
keyed schedules from the former frequency-based satellite address. Existing
terrestrial channel addresses and transmissions are unchanged. No extra
transmitted fields, packet header, reply or negotiation is added.

The FEC channel selects a keyed schedule for payload whitening, tone
generation and FHSS order. Changing the label leaves error correction,
keyfiles, word size, timing and on-air overhead unchanged.

Separate channels reduce accidental decoding, including on the public
Amateur key. They provide no spread-spectrum isolation. Competing FSK tones
can raise the energy in bins expected to be quiet and reduce the contrast
with active tones before error correction. Use separate frequencies or
transmit at different times to avoid interference. Occasional false
admissions are possible. A channel name or number provides no sender
authentication or secrecy.

### Matrix RF hopping

**FHSS** and **FHSS dwell** sit beside **Carrier frequency** on Console.
**Off** preserves the existing fixed-frequency waveform. The three **Fake**
modes illustrate external RF tuning at a fixed audio IF. The keyed tone
placement and dwell envelope affect the emitted audio, simulation and
receiver timing. Hops send no radio retuning commands. The model
assumes synchronized RF changes and a common path and noise floor across
hops. These examples do not establish regulatory compliance.

- **Fake: FCC** and **Fake: EU** share the project's illustrative channel
  sets. Below 800 MHz both use up to 200 closely spaced channels, separated
  by 1.25 times the nominal modulation bandwidth. At and above 800 MHz the
  named modes use their band-specific sets or explain that no set applies.
  The cutoff uses the nominal absolute carrier, including RF shift.
- **Fake: List** takes the order and relative spacing from the **Matrix
  FHSS** tab. The shared hop limits place the list on the RF dial. Add
  the fixed transmit audio center to each resolved dial to obtain its
  RF center. Enter 2–512 distinct values from 0 to 300 GHz
  in up to 16 KiB of text.
  Bare values are Hz. Units, newlines, commas, semicolons and end-of-line
  `#` comments are accepted. **Apply list** validates the draft and selects
  the list. Selecting **Fake: List** reveals the editor. Until the first
  valid Apply, the receiver keeps its previous schedule and transmission
  is blocked. Editing or
  clearing the draft leaves the last applied list intact. Select **Off**
  to stop hopping. The displayed nominal RF tone limits include the fixed
  audio center and the first and last available tone positions. Allow
  separately for modulation skirts, oscillator error and tuning transients.
  Both ends need support for lists longer than 200. Existing lists retain
  their original key derivation.
- **Auto** uses 0.4 s at or above 800 MHz. Below that, the planner first
  looks for the longest supported dwell under 40 s that splits the word
  across hops and yields [Observer/RX](#observerrx-time) above 1× for the
  candidate waveform, spread and scheduled word. If none qualifies, Auto
  minimizes average DATA word duration, including physical edge intervals.
  Equal word durations favor the longer dwell. Rolling words have no
  dwell padding, so their fallback stays at 40 s. Without a link C/N₀
  the below-800 MHz default remains 40 s. A manual dwell overrides Auto.
  Both stations must resolve the same dwell, ordered list,
  mode and waveform. The tab reports the dwell count and shows up to
  12 RF shifts from the start of a simulation's opening word.

**Setting the span.** Turn on **Developer mode** outside satellite
operation. The editable **FHSS Lower** and **FHSS Upper** dropdowns
accept signed offsets in Hz from **RF shift**. Lower offers `0`.
Upper offers `Auto` (default) and `0`. Choose `0` as the upper limit
when the lower offset is negative and the highest hop should fall
at RF shift. An explicit upper offset must exceed the lower one.
Hiding the controls retains the values. **Auto** adds the native FCC
or EU span, or the difference between
the highest and lowest list values, to the lower endpoint. This setting
is independent of **FHSS dwell → Auto**.

For example, with RF shift 14 MHz, Lower `-2000` and Upper `6000`,
the dial span is 13.998–14.006 MHz. Add the transmit audio center to
obtain the signal centers. The smallest original dial maps to the lower
endpoint and the largest to the upper endpoint. A dial a quarter of the
way through the original span maps to 14 MHz. This preserves relative
spacing and list order, including for a descending or irregular list.

New GUI plans apply `0` and `Auto` even with Developer mode off. An
imported command without either bound keeps the original named placement
or absolute list dials for compatibility with its peer. Check **Original
dial placement** and the resolved endpoints. The lower field shows the
offset to the lowest dial. Editing a bound selects relative placement.
A command can request the GUI defaults with `--fhss-lower 0 --fhss-upper Auto`.
Use the same placement at both ends.

**Satellite tuning suspends hopping** even when Matrix Console is using
a Legacy satellite selection. The terrestrial settings are retained.
The offline [geometry helper](../src/gui/fhss_profile.hpp) can fit relative
positions inside a guarded linear passband and use generic spacing when a
named set is too wide. It excludes FM and reference-only targets. The
GUI does not offer satellite hopping. The specified threshold would require
at least 20,000 distinct transparent linear LEO spacecraft with bandwidth
greater than 20 kHz each. Neither packet relays nor extra modes on the same
spacecraft count.

**Oscillator and retune model.** For List, Fake FCC and Fake EU, the
receiver search covers the nominal dial and the largest absolute converter
frequency of the resolved list. Named lists depend on waveform bandwidth.
The planner checks the generated frequencies again after waveform selection.
This can change the quote close to a reserve or receiver-work limit. The
generators, nominal address and keyed ordering are unchanged.

In simulation the oscillator follows the actual keyed dial. For a pairwise
reference error in ppm, a shift of 14 MHz contributes 14 Hz per ppm and a
shift of 28 MHz contributes 28 Hz per ppm. The same fractional error and
wander continue across both. With a separate IF, the signed converter
frequency is the dial plus tuning correction minus IF. Multiply each
stage's frequency by its own ppm rating and sum the resulting errors
in Hz using the existing common normalized RF trajectory. The IF term
stays fixed across hops. A tuned residual scales this combined trajectory.
The shared-clock option uses the baseband reference for RF too. Manual
offsets entered directly in Hz remain absolute. Only the simulator sees
the realized errors. The reported RF and carrier ranges are conservative
bounds, and slew describes motion within one setting.

At each actual frequency change the model draws separate TX and RX phase
offsets uniformly over a cycle, reproducible from the simulation seed.
TX phase follows each path through its delay. RX phase applies at reception,
including to an echo from the previous setting. Returning to an earlier
frequency after another setting counts as a new tune. Repeated settings,
word boundaries and processing blocks do not reset phase. Frequency lock
alone does not enable phase-coherent retuning. This generic assumption
reflects the [possible LO phase uncertainty after tuning](https://files.ettus.com/manual/page_sync.html).
Some synthesizers support [explicit phase resynchronization](https://www.analog.com/en/resources/technical-articles/2017/08/30/16/09/phase-alignment-and-control-on-the-adf4356-5356-devices.html).
The distribution has no specific radio calibration. The simulation retains
common propagation and background settings across frequencies, ideal
matched hop timing and the configured guards. It adds no hardware-specific
settling delay or frequency-selective RF front end.

For example, append these options to a Matrix GUI link command.

```sh
--fhss fake-list --fhss-dwell 0.4 --fhss-list '14 MHz,14.01 MHz,14.02 MHz'
```

**Dwell sets the RF hop cadence.** Queued DATA words can share an RF
setting. Each word keeps its own key address and payload. The transmitter
sends no extra copies to fill the last dwell. The receiver scores the next
quiet word on the same calendar.

For compact FHSS, let `D` be the dwell in samples, `E` the edge
interval, `T` the tone length and `N` the number of tones per word.
The number of complete useful tones per dwell is
`Q = floor((D - 2*E) / T)`. Set `q = gcd(N,Q)`. A calendar cycle
contains `K = Q/q` words and `G = N/q` physical dwells. Word boundaries
fall on tone boundaries. A word starting at the beginning of a dwell
starts at the RF boundary. An interior word starts at the first flat
sample of its first tone. Any residual time stays at the physical dwell
edge. The RF clock continues to advance by exactly `D` samples.

**Queued DATA stays at full amplitude inside a dwell.** The next keyed tone
starts immediately after the preceding tone, including at a word boundary.
The audio center oscillator advances continuously. Only the physical
ramps extend beyond scored tone intervals.
A physical RF change has quiet and a 20 ms raised-cosine ramp on each
side. The edge interval is 40 ms at a 0.4 s dwell and 80 ms at longer
dwells. At an interior start or end of a finite DATA train, the first or
last 20 ms of DATA tapers within the scheduled samples. Quiet slots stay
silent. The RF shift readout holds its setting through the guards.

The FHSS page and transmit joules per bit describe a continuous queue.
Active time includes the physical ramps. The mean energy calculation
accounts for their amplitude shape. Short trains can have less active time
than the continuous estimate. The receiver scores the scheduled tone
windows. A change in the transmit envelope alone does not establish a
sensitivity or interception improvement.

Within a word, coherent windows can span adjacent tones on the same RF
setting. A change of RF setting starts a new phase reference. The receiver
adds power across that boundary. The optional covariance score accounts
for elapsed time across physical gaps. A one-tone-per-dwell profile uses
its energy detector without the coherent window search.

For example, at 2 mW, 90 dB loss, −137 dBm/Hz noise, 10 dB reserve,
crystal baseband, IC-7100 RF oscillator, 14 MHz shift and FT8 Disturbed
spread, Fake FCC with Auto waveform sends 32 tones of 16 ms each.
The table gives the repeating schedule with DATA queued. Active time
includes ramps and is a fraction of elapsed time.

| Selected dwell | Words per cycle | Dwells per cycle | Mean seconds per word | Active time |
| --- | ---: | ---: | ---: | ---: |
| 0.4 s | 5 | 8 | 0.640 | 90.0% |
| 1 s | 13 | 8 | 0.615 | 87.2% |
| 2 s | 115 | 32 | 0.557 | 94.0% |
| 4 s | 15 | 2 | 0.533 | 97.0% |
| 10 s | 615 | 32 | 0.520 | 98.8% |
| 20 s | 155 | 4 | 0.516 | 99.4% |
| 40 s or Auto | 1245 | 16 | 0.514 | 99.7% |

At 4 s the first dwell carries seven words and the first 16 tones of
the eighth. The planner estimates 0.10280 mJ per payload bit at 2 mW.

The earlier 31.25 Hz control used 32 ms tones. At 4 s its previous
calendar averaged 1.23521 s of energy per word at 2 mW. With shared
dwells it averages 1.06667 s elapsed and 1.03467 s active per word.
Its energy is equivalent to about 1.02800 s at the configured power,
or 0.20560 mJ per scheduled payload bit. The first dwell carries three
complete words and the first 24 tones of the fourth. If the queue ends
after three words, the last tone tapers to zero at 3.152 s from the RF
boundary. That train uses 6.134 mJ at the configured power.

A native IQ check of that 31.25 Hz control measured one complete
dwell at each of the seven settings above, with more DATA queued.
The maximum sample magnitude error against the scheduled flat tones,
ramps and silence was below 0.000009 at unit amplitude. Integrated
energy differed from the analytic estimate by less than 0.0002%.
The three-word result uses a separate finite train. These checks cover
the generated samples and exclude amplifier and tuning overhead.

**Update both endpoints together.** The packed calendar and key domains
changed to version 2. An older peer can use different timing and keys
with the same manual dwell.

Rolling holds can span many dwells. They retain the existing cell clock
and apply the envelope within each hold, including a shortened final dwell.
The planner budgets the full quiet and ramp intervals as missing amplitude.
Gated rolling simulation uses the CPU source renderer, with receiver work
still assigned separately. Direct audio supports gated holds. Calibrated
rolling output requires a gated peak and mean power measurement and is
currently rejected. Sub9, Helper, transmitted cover and the separate
experimental in-band two-tone mode require RF hopping off.

The focused native checks cover shared dwells, UTC acquisition midway
through a train, mismatched lists and keys, obstruction accounting,
direct and calibrated playback, and physical quiet completion.
The audio checks compare keyed samples across tone and word boundaries
and verify the physical retune guards.
Native simulation checks also remove the known modulation from received
IQ to measure phase slope at 14 and 28 MHz, including a converter crossing
the IF, shared and tuned references and a radio restart. A 250 ms echo
straddling a retune checks phase ordering in the ideal baseband channel.
The loss check measures +90 dB contrast and validates the FFT noise reference.

A UTC planner check crossed 50 kHz, 175 kHz, 1.9, 14, 30, 144, 450, 915,
2,450 and 5,800 MHz with both named modes and a three-dial list (95%,
100% and 105% of nominal), Auto/0.4/20/40 s dwell, IC-7100/GPSDO XO/shared
crystal and 5/15/35 dB-Hz. It used HF Best below 1 GHz and EME Focused
above. All 720 accepted plans covered the largest dial, met reserve and
matched the peer's reconstructed carrier radius, slew and clock trials.
Another 348 quotes declined and 12 requests had no matching illustrative
set. This checks planning consistency only.

The earlier 5.8 GHz focused EME plan (1,500 W, 186 dB loss, −178 dBm/Hz,
3 dB reserve, crystal baseband, verified GPSDO-XO shift, Auto waveform,
Fake FCC at 1 s) used 32 tones, 13 groups per dwell and a 16 kHz IQ
grid. The ordinary 31.25 Hz control retains this geometry. Current
[Auto](#preferred-fsk-rates-in-auto) uses 32 coded 16 ms tones at 8 kHz IQ. On a Ryzen 5 PRO 5650U with 15 GiB of RAM, 24 receiver workers
and automatic processing on the local Radeon (RADV RENOIR), the receiver
at `13775e38` overflowed its converted-IQ queue after 39.34 s of input.
With [phase reuse and grouped scoring](#coarse-scoring-rounds), two
60 s runs reached 59.951 s of scored input with no gaps. Both used the
native live capture queues and nonblocking 20 ms packets of synthetic
48 kHz Gaussian audio (seed 4319). The capture observer counted rows
without drawing the GUI. These runs exclude microphone and radio hardware.

For a separate five-second CPU-only IQ noise replay with 20 ms pushes,
the 1 s case went from 868,864 projected cells to 261,824, with the
same 157,896 energy hypotheses and 80,842,752 coherent word scores.
Elapsed times at 0.4, 1 and 4 s dwell went from 3.77, 5.94 and 4.89 s
to 2.43, 3.13 and 3.18 s respectively. These single observations include
initial fill. They do not establish sustained capacity for other plans or
hardware. The native FHSS regression compares the serial and shared CPU
searches on identical noise and checks DATA followed by scored quiet.

Across 510 direct coherent trials on synthetic spectra (seed 991247,
32 tones, 0.4/1/2/4/10 s dwell, 17 addresses per dwell, three shifts and
two residuals), the winning word, window and score matched `13775e38`
exactly on each CPU path. Comparing AVX2 with scalar on either version
gave the same words and windows, with 61 score differences up to 0.00000334.

At a 2 s dwell, the native CPU replay uses a configured start, Fake FCC,
payload 173, a half-bin carrier offset, 32 tones of 32 ms and Gaussian
noise seeds 8031–8062. At 14 dB flat-tone word energy to noise density,
16 of 32 words on one frequency and 2 of 32 split after 25 tones with a
half-turn at the RF change decoded and closed on scored quiet. No wrong
word was decoded. At 44 dB the optional covariance detector initially
accepted three unrelated-key words across the two cases. Packed FHSS now
applies the existing keyed-position check to loud covariance candidates
when energy alone is insufficient. With 0.5 Hz covariance width, all 64
matching strong words decoded through quiet and none of the 64 wrong-key
or 64 noise-only controls admitted DATA. These fixed draws do not qualify
general sensitivity or false-admission probabilities.

An earlier native sample check covered nine compact waveforms and seven
dwell settings. Its 509 joins preserved the keyed phase on each side.
The scored IQ matched isolated words and the energy estimate agreed within
0.00022%. Those figures apply to the previous calendar.

The following earlier receiver measurements used the previous calendar.
Before the envelope change, a paired native CPU replay compared the
previous group boundaries with the longer same-frequency receive
windows. It used one known start,
32 tones of 32 ms, Fake FCC, payload 173, a half-bin offset, 14 dB
flat-tone word energy to noise density and 32 matched Gaussian noise
draws per case (seeds 8031–8062). At 2 s with both groups on the same
frequency, correct words followed by scored quiet rose from 3 to 14.
At 1 s they rose from 0 to 3. A half-turn at the second group gave
1 correct word with either receiver on the same RF and 3 with either
receiver across a real RF change. Neither receiver admitted an incorrect
word, including 32 noise-only and 32 wrong-key trials at 44 dB.
The longer windows use at most the existing full-word set of window
sizes and retain the provisional cutoff. These small, fixed-geometry
checks do not qualify false-admission rates, sensitivity in fading,
hardware tuning performance or interception probability.

### LowFER with an RF shift list

For a US 1750 m link, load the following Console command, select
**Fake: List** under **FHSS**, then paste
[the 448-shift list](lowfer-62.5hz.txt) into **Matrix FHSS** and select
**Apply list**. Both stations need the same ordered entries. With a local
development build, the executable is in `build/dev/`.

```sh
./datapump-gui --modem matrix --tx-power 50mW --path-loss-db 107 --noise-dbm-hz -100 --extra-margin-db 3 --oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-best --waveform auto --shift 175000 --carrier auto --oscillator-environment auto
```

Use the oscillator names as stability models. Start with **None** for a
single stable path. Try **Sub9 moderate** (0.005 Hz, 0.05 ms) and **HF best**
(0.1 Hz, 0.5 ms) as sensitivity checks against measured spread, keeping
the waveform on Auto. The Sub9 waveform itself is for direct low-frequency
audio. The list steps from 159,512.5 to 187,450 Hz in 62.5 Hz increments.
With the example's 1,550 Hz audio center and 32 positions from −1,000 to
+937.5 Hz, the **RF tones** cover 160,062.5–189,937.5 Hz. Each hop spans
1,937.5 Hz between tone centers. The 448 overlapping windows give 479
distinct nominal tone frequencies. The one-grid-step clearance at either
edge is an example choice. Check the reported limits again if Auto changes
the waveform or audio center. No LF-specific clipping or gating is applied.

**Power and range.** US [47 CFR §15.217](https://www.ecfr.gov/current/title-47/section-15.217)
limits total input to the final RF stage to 1 W excluding heater power,
and the combined feed line, antenna and ground lead to 15 m. Emissions
outside 160–190 kHz must be at least 20 dB below the unmodulated carrier.
Check the full hopping and modulation bandwidth and stability under
[§15.215(c)](https://www.ecfr.gov/current/title-47/section-15.215) and
the [interference rules](https://www.ecfr.gov/current/title-47/section-15.5).
Console TX power is the signal power used in the link budget. Measure
final-stage input and the emissions separately.

Include matching, antenna efficiency, propagation and receive gain in
the net loss. Measure noise density at that same receive reference after
directional E/H combining. A [capacity hat and low-loss loading](https://www.lwca.net/library/articles/k0lr/antennas/loferant.htm)
help, but efficiency is installation-dependent. For scale, 50 mW of RF
at an assumed 0.1% antenna efficiency radiates 50 µW. The ideal short
vertical reference in [ITU-R P.368](https://www.itu.int/rec/R-REC-P.368-10-202208-I/en)
gives `300 mV/m × sqrt(50 µW / 1 kW) / distance_km`, or 0.22 µV/m at
300 km **before** ground attenuation. Use local conductivity, terrain,
time of day and [noise measurements](https://www.itu.int/rec/R-REC-P.372/en)
for a real path. No distance is implied by the example loss.

Check the **within-hop** antenna response too. For a single resonance
at `f0`, the illustrative power loss at `f` is
`10 log10(1 + Q²(f/f0 − f0/f)²)` dB. At loaded Q = 100 the worst nominal
tone loses 25.06 dB with fixed 175 kHz tuning, or 3.90 dB with retuning
to each hop's tone midpoint. Even the latter consumes more than the
example reserve. Include it in loss if uncorrected. Verify external
settling during the RF guards. The guarded 128-position standard profile
spans only 793.75 Hz but missed 3 dB reserve at 9.99 dB-Hz in this check.

**Native Auto examples.** With those 448 dials, 50 mW, 107 dB net loss
and HF best, average time per queued ten-bit DATA word depends strongly on
the assumed noise density. An extra 10 dB loss has the same budget effect
as raising the noise by 10 dB.

| Noise (dBm/Hz) | C/N₀ (dB-Hz) | FSK rate (Hz) | Auto dwell (s) | Mean DATA (s) |
|---:|---:|---:|---:|---:|
| −110 | 19.99 | 15.625 | 4 | 4.27 |
| −100 | 9.99 | 6.25 | 20 | 41.29 |
| −90 | −0.01 | 3.125 | 20 | 1,950.97 |

At 9.99 dB-Hz, 4 s and 0.4 s dwells took 42.67 and 51.20 s per word.
All three dwells decoded two words and closed on quiet at nominal strength
(seeds 18438–40). Before the public tone grid was included, the modeled
[Observer/RX](#observerrx-time) at Auto dwell was 14.62× with hopping off,
14.82× with four shifts just 10 Hz apart, 54.23× with 165, 170, 175 and
180 kHz shifts and 198.7× with the 448 shifts. Evenly spacing 15 or 200
shifts over the same endpoints also gave 198.7×. The winning wideband
detector counts overlapping spectrum once. These estimates apply to
continuous DATA and a key-blind observer. A receiver with the public
key can use the actual schedule. Interference to another receiver also
depends on its passband, received level, overlap and dwell time.

At −0.01 dB-Hz with the four 5 kHz-spaced dials, the earlier 0.16-cycle
cutoff forced 64 s tones and 8,192 s per word. Coherently combining
twenty 16 ms looks now gives 0.32 s tones and 1,940.65 s per word.
With 500 mW, 127 dB loss and −100 dBm/Hz, the CPU
simulation decoded payload 341 and closed on one quiet slot at the
3 dB reserve with declared motion (seed 18427) and at both signed
100 ppm clock extremes with corresponding RF offsets (18425–6).
Forcing power addition with the same propagation seed and fresh noise
missed the 8.50 cutoff at 4.51 versus 9.97 coherently. With the 448
shifts at 50 mW and 117 dB loss the 1,950.97 s
word decoded at reserve (18442). A wrong-key control at 107 dB loss
gave no admission (18443).
At 2 mW and 93 dB loss with four shifts a two-word draw (18432) decoded
both at nominal strength but missed at reserve (8.35).

**Margin matters.** With the 448 shifts, Auto dwell and 50 mW at 107 dB
loss, six of six two-word trials closed correctly at nominal strength.
After a 3 dB signal reduction, three of six closed with the 3 dB plan.
A separate draw also missed at 6.77 against 8.50. Requesting 6 dB margin retained
6.25 Hz but changed eight copies to 27 and mean word time to 139.35 s.
All six then closed with the same 3 dB signal reduction. The native UTC
simulations used propagation seeds 18441–46, fresh noise on each run,
171.5 ms arrival, −5.75 s capture bias,
payloads 341 and 173 and one quiet slot. The earlier 15-shift check from
159,700 through 187,280 Hz in 1,970 Hz steps also passed at nominal
strength with 0.4 s, 4 s and Auto dwell but missed at reserve (8.34).
These small checks do not establish reception probabilities, interception
performance or hardware range.

### Low-power 160 m links

For a 160 m simulation, start with the HF noise and oscillator settings.
This example uses a 1.9 MHz shift, an automatic 1,550 Hz audio center,
FT8 Disturbed (1 Hz spread, 2 ms delay), 159 dB net loss and no hopping.
The US 160 m band spans 1.8–2.0 MHz. The 1 MHz example below is a
separate planner check. [US frequency allocations](https://www.law.cornell.edu/cfr/text/47/97.301)

```sh
./datapump-gui --modem matrix --tx-power 80mW --path-loss-db 159 --noise-dbm-hz -146 --extra-margin-db 3 --oscillator crystal --rf-oscillator ic-7100 --spread-preset ft8-disturbed --waveform auto --shift 1900000 --carrier auto --fhss off --oscillator-environment auto
```

Replace the illustrative loss and noise with measurements for the antenna
pair, path and time of operation. For example, a hypothetical 500 mW signal
reported at −20 dB in the [2,500 Hz WSPR reference bandwidth](https://wsjt.sourceforge.io/WSPR_QST_Nov_2010.pdf#page=3)
has C/N₀ near 14 dB-Hz. At −146 dBm/Hz that implies −132 dBm received,
or about 159 dB net loss including both antennas. An extra 10 dB of
loss, noise or reserve requires ten times the power for the same schedule.
The HF preset's 140 dB loss is a much stronger path.

The table records approximate **modeled** powers for a ten-bit
DATA word before the balanced interleaver. Its additional blind searches
can change a rate boundary. With adaptive keyed transitions the 140 dB
regression needs 71.68 s at 3.3 mW and 61.44 s at 3.5 mW with a 3 dB
reserve. An earlier planner used 61.44 s and 56.32 s respectively.
At 1 mW and 140 dB, the compact coherent control takes 517.12 s per
word but cannot protect a whole page. Fixed HF Auto instead spends
1,638.4 s per word on 40 copies with 1.28 s tones. This is about
3.17 times the airtime. The plan flags the added cost.
The earlier native UTC Auto sweep used 0.1 dB steps from −10 through
+27 dBm at 140 dB loss and scaled the same budgets by the difference in
net loss, noise and reserve. Allow one further word duration for each
quiet slot at the end of a message. Quiet slots consume no TX power.

| DATA time budget | 140 dB loss, −146 dBm/Hz, 3 dB reserve | 159 dB, −146 dBm/Hz, 3 dB | 120 dB, −108 dBm/Hz, 10 dB |
|---|---:|---:|---:|
| 10 s | 12.03 mW | 955 mW | 3.81 W |
| 1 min | 3.17 mW | 252 mW | 1 W |
| 10 min | 0.934 mW | 74.2 mW | 296 mW |
| 30 min or 1 h | 0.661 mW | 52.5 mW | 209 mW |
| 2 h | 0.468 mW | 37.2 mW | 148 mW |
| 4 h | 0.230 mW | 18.2 mW | 72.5 mW |

The 30- and 60-minute budgets reach the same point because the next
slower eligible geometry takes over an hour. At 159 dB, **80 mW**
gives 491.52 s of DATA at 6.25 symbols/s. **53 mW** keeps this rate
and takes 1,223.68 s. **38 mW** needs 1.28 s placements and 6,553.6 s,
while **19 mW** needs 51.2 s visits and 8,192 s. Lower power can cost
more total energy. Changing only the spread to HF Worst raises the
ten-minute estimate to about 178 mW. Measure the spread before relying
on a narrower model.

At 159 dB, native CPU simulations at 1 W, 260, 80, 53, 38 and 19 mW
each recovered payload 341 and both quiet slots with zero gaps. They
used channel seeds 20211–20216 respectively, fresh noise, 171.5 ms
arrival, a 480 ms acquisition window and −5.75 s capture clock offset.
At 140 dB, 13, 3.3 and 1 mW also decoded with the declared oscillators
and separately at both signed 100 ppm clock and corresponding RF
offset endpoints. The 3.3 mW checks decoded again with 3 dB less
signal, and one wrong-key control admitted no DATA (seeds 20000–20012).
These are individual simulated paths. They establish neither a minimum
power for a particular distance nor a delivery probability.

**Receiver load.** A separate uninterrupted noise check used the 140 dB
settings, two quiet slots and 24 native CPU workers on a Ryzen 5 PRO 5650U
with 15 GiB of RAM. After filling each acquisition aperture and processing
one more two-second chunk, the next two chunks advanced scoring by four
seconds without gaps. The two calls together took 0.089, 0.50 and 1.49 s
at 3.3, 1 and 0.66 mW respectively. Peak process RSS was 21, 85 and
197 MiB. These brief checks used the coherent CPU path without a GPU.
They measure blind search over continuous noise. Sustained device
capacity and full-message throughput require separate checks.

### Independent carriers from 50 kHz to 50 MHz

Start from the HF link budget. Set **Carrier frequency** to the desired
absolute RF center and **RF shift** to that center minus the audio center.
For example, 48,707,967 Hz with 1,850 Hz audio uses a 48,706,117 Hz shift.
This ten-minute HF Worst example plans 552.96 seconds of DATA per word
at 1.5625 Hz and supports all five blind widths.

```sh
./datapump-gui --modem matrix --tx-power 5.1dBm --path-loss-db 140 --noise-dbm-hz -146 --extra-margin-db 3 --oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-worst --waveform auto --shift 48706117 --carrier 48707967 --fhss off --oscillator-environment auto
```

The following sweep predates the extended five-width quote. It gives
the historical range of **lowest modeled mW** across 20 independent
carriers with FHSS off. Each column changes only the Doppler and delay
model. Each trial retains 140 dB net loss, −146 dBm/Hz noise, 3 dB reserve,
crystal baseband and the IC-7100 RF error model. Use measured values for
the actual path and antenna pair. These frequency samples are simulation
inputs. They imply neither radio tuning coverage nor usable on-air channels.

| Time per 10-bit DATA word | HF Worst | FT8 Disturbed | HF Midlatitude Moderate | HF Best |
|---|---:|---:|---:|---:|
| 10 s | 24.55–36.31 | 10–32.36 | 9.55–32.36 | 9.55–31.62 |
| 1 min | 7.413–10.72 | 2.138–9.55 | 2.089–9.55 | 2.042–9.55 |
| 10 min | 2.239–3.236 | 0.617–2.884 | 0.603–2.818 | 0.589–2.818 |
| 30 min | 1.259–1.820 | 0.275–1.660 | 0.200–1.660 | 0.186–1.660 |
| 1 h | 0.851–1.259 | 0.170–1.175 | 0.145–1.175 | 0.135–1.175 |
| 2 h | 0.589–1.259 | 0.141–1.175 | 0.107–1.175 | 0.0977–1.175 |
| 4 h | 0.417–1.023 | 0.120–0.912 | 0.0912–0.891 | 0.0832–0.891 |

The native UTC Auto sweep used both endpoints and one random integer-Hz
center per sixth of a decade. To reproduce the interior points, seed
`std::mt19937` with 501650. For `j = 0…17`, take the next output divided
by 2³² as `u` and round `50000 × 10^((j + u)/6)` to the nearest Hz. Use
1,550 Hz audio through the 28,719,317 Hz sample and 1,850 Hz for the two
highest samples. For each carrier and channel, scan upward from −12 to
+21 dBm in 0.1 dB increments. Record the first fitting plan at or below
each time limit. The discrete schedules can leave adjacent budgets tied.
The two final quiet slots add two word periods of listening. Lower power
can increase the total energy needed to send the message.

At fixed 2 mW and 50 MHz on HF Worst, choosing five FFT bins in place of
seven reduced modeled DATA time from 1,597.44 to 1,413.12 s and energy
from 0.3195 to 0.2826 J/bit. The ten-minute budget fell from 5.3 to
5.1 dBm. Of the 560 budget comparisons, 48 took less power and the rest
were unchanged. A separate 30-frequency check around search transitions
also found no increases in the first fitting power. The comparison includes
the full declared carrier uncertainty in both cases.

**Reception checks.** Native CPU simulations used payload 341, a 171.5 ms
arrival, a 480 ms acquisition window, −5.75 s date offset, fresh backgrounds
and two scored quiet slots. The ten-minute points decoded on all 20 HF Worst
carriers (seeds 501650–501669 in increasing order) and on seven FT8 Disturbed
carriers (50,000, 551,276, 3,370,638, 11,486,204, 28,719,317, 48,707,967 and
50,000,000 Hz, seeds 501670–501676). The one-minute HF Midlatitude Moderate
and HF Best points decoded on the same list excluding 48,707,967 Hz
(seeds 501690–501701, alternating by model).

At 31.1, 48.707967 and 50 MHz on HF Worst, a separate 56.32 s check
held the transmitted word fixed and tested
both signed 100 ppm clock and RF error limits. Both five and seven bins
decoded all six nominal signals. With 3 dB less signal, five bins decoded
all six and seven missed one at 31.1 MHz. Three five-bin wrong-key checks
admitted no DATA. These individual trials do not measure delivery probability.

The 50 kHz FT8 Disturbed point at −9.2 dBm (9,953.28 s) missed twice with
the declared oscillators and seed 501680. Dating the onset from the newest
timestamp could exclude the correct UTC address. With the original onset
date retained, it decoded with the declared oscillators and separately at
both signed clock and RF limits. The 30-minute, one-hour and two-hour points
also decoded at the same seed. A 76.8 s regression covers this timing error
at both edges of the ±6 s UTC search.

The 50 MHz HF Worst four-hour
point decoded at +0.1 dBm with a 13,107.2 s rolling word (seed 501681).
Short MFSK exceeded the receiver work or workspace allowance there.
At +1.0 dBm, Auto instead fits 3,112.96 s of coded MFSK and reduces
the modeled energy from 1.34 to 0.392 J/bit. Both +1.0 dBm and 2 mW
decoded (seeds 501702–501703). At 50 kHz the four-hour
points decoded at −10.8 dBm on HF Best and −3.8 dBm on HF Worst
(10,485.76 and 14,008.32 s, seeds 501682 and 501683 respectively).

**Receiver load.** A blind continuous-noise check used a Ryzen 5 PRO 5650U
with 15 GiB RAM and 24 native CPU workers. Two-second pushes could end
inside a scoring group. After filling the aperture and pushing 2.56 s more,
the next two 2.56 s pushes advanced scoring by 5.12 s in each case, with
no gaps or admissions. At the ten-minute HF Worst settings this took 0.69 s
at 50 kHz and 0.76 s at 50 MHz. At the four-hour 50 kHz settings it took
1.76 s on HF Best, 1.14 s on HF Worst and 1.64 s on FT8 Disturbed. At
50 MHz and +1.0 dBm on HF Worst it took 0.25 s. Peak process RSS ranged
from 90 to 1,029 MiB. These short post-fill intervals check scoring load
only. They cannot establish sustained receiver capacity.

### Sub9 waveform and carrier

On Console, set **Doppler / delay** to **None** (0 Hz, 0 ms), **Sub9 best**
(1 mHz, 0.005 ms), or **Sub9 moderate** (5 mHz, 0.05 ms). **None** disables
channel spread and still uses the declared oscillators. The **Carrier
frequency** presets run from
**8.12500 to 8.12595 kHz** in **50 mHz** steps. With **Waveform** on **Auto**,
an explicit absolute carrier below 9 kHz selects Sub9 and plans its tone hold
from the link settings. You can choose the fixed **Sub9** on Matrix Setup and
leave **Carrier frequency** on **Auto** to use an 8.12500 kHz audio center.
Both ends need the same effective tone hold and other waveform settings. The
word and its quiet slots use the same profile. When you enter an absolute frequency, Matrix subtracts the RF shift
to obtain the local audio center. Use RF shift zero for direct audio at the
carrier. For example, 8.12515 kHz with a 100 Hz shift uses 8025.15 Hz audio.

The Console's **TX power**, **Loss (dB)** and **Noise (dBm/Hz)** fields
offer editable Sub9kHz presets. Selecting **Sub9kHz 50mW** sets the power
to 50 and the unit to mW. For the modeled 8.971 kHz transatlantic link,
choose **Night** for 109 dB loss and −89 dBm/Hz noise, or **Day** for
117 dB loss and −94 dBm/Hz noise. Loss and noise are selected independently.
[Transatlantic reference case](../_ref/radio-Sub9kHz/200ft_vertical_antenna/VLF_Link_Budget_Report.md#6-empirical-propagation-transatlantic-anchor)

The Sub9 waveform uses a **25 mHz nominal bandwidth**, with five tone
centers from −10 to +10 mHz around the carrier at **5 mHz** spacing. The
nominal bandwidth spans five bins of 5 mHz. Auto considers holds of 400,
800, 1,600, 2,400, 3,200 and 4,000 seconds. At the fastest rate of **2.5 mHz**,
the two outer flat tones' first spectral nulls sit at the allocation edges.
Keyed transitions, sidelobes and channel spread can extend beyond this
nominal width. The fixed **0.25 mHz FSK rate** keeps the original 4,000-second
hold. One single-round ten-bit DATA word spans 32 tone visits and takes
**3 h 33 min 20 s** at the fastest rate or **35 h 33 min 20 s** at the original
rate. Moderate Auto uses two rounds of 32 visits. Each scored quiet
slot takes the same time as its preceding word. The UTC launch grid remains 2.048 seconds and the default receiver searches
six seconds on either side of the capture-time estimate. Each keyed
tone maps the 1,024 possible words across five positions with counts of
204 or 205 per position. Helper, noise cover, and frequency hopping stay off.

The receiver mixes the selected audio center and decimates to 2.56 complex
samples/s. Its 512-point FFT measures 200 seconds at a time. The detector
combines power across the cells in a tone and can include neighboring
bins for diffuse spread. DATA playback is streamed from the keyed tones at
the 48 kHz logical audio rate on the native application. The audio input and
output need to pass the local carrier and receive guard. The simulation uses
the lower I/Q rate, and timestamps and plots remain in physical seconds and
hertz. The receiver's carrier search can extend beyond the 25 mHz transmitted
allocation when the link plan allows it.

The link plan estimates tone contrast under the declared Gaussian spread,
reference phase noise and frequency motion. Auto selects the shortest hold
that clears the modeled reserve and carrier bounds for its spread. It retains
at least the original fixed hold's energy target when available. For
Sub9 Moderate, the two rounds use independently keyed label maps and space
paired visits a full round apart. Its plan accounts for lost visits by
reducing expected signal contrast and signal variance while retaining the
noise contribution across the whole word. It first plans for a one-third
interruption. If that geometry cannot meet the reserve, it estimates contrast
at the interruption limit implied by the uninterrupted energy margin.
Both ends must use the same Auto Moderate format. The explicit Sub9 profile
retains the original single-round waveform.

The fading analysis for noncoherent FSK relates the benefit of spreading
evidence over multiple visits to the independence of the fades. Its
orthogonal, memoryless channel assumptions differ from the Sub9 simulation
and its overlapping spectra. [Stark, 1985](https://stark.engin.umich.edu/wp-content/uploads/sites/384/2018/04/1985D.pdf)

At 8.12500 kHz with 50 mW, 109 dB loss, −89 dBm/Hz and 3 dB reserve, Auto
Moderate now uses 64 visits of **400 seconds with GPSDO OCXO** or **800
seconds with GPSDO TCXO**. Both take the same airtime as their former
32-visit plans at this link. Their modeled margins with one third of
visits erased are **+7.17 dB** and **+9.07 dB**, respectively. The single-round
Sub9 Best with GPSDO OCXO still plans 400-second tones and **+11.1 dB**
uninterrupted margin. A carrier may fit the
receive band yet move too far during a word for this stationary-frequency
search. Sub9 Best and Moderate name channel models and do not guarantee
delivery through severe solar activity. An outage loses the energy in the
affected interval. Its effect depends on duration, which tones survive, and
their remaining margin. Published VLF results establish propagation at these
frequencies with other waveforms. [Sub9 propagation and phase studies](../_ref/algorithms-matrixModem/Fable-5.2/sub9khz-fsk-rate-and-spacing.md#1-the-case) · [ARRL 8.271 kHz EbNaut report](https://www.arrl.org/news/new-amateur-vlf-transatlantic-record-set)

Local CPU simulations of the faster holds used the declared diffuse channel,
aperiodic oscillator motion and fresh background noise. Eight replays for
each sign of a 5.75-second clock mismatch at 109 dB Sub9 Best recovered
DATA and closed on physical quiet. Eight additional replays passed for each
of Sub9 Best at 117 dB and Sub9 Moderate at 109 and 113.7 dB. Eight wrong-key
and eight noise-only controls on the two-cell hold admitted no DATA. These
bounded checks exercised one payload with several channel realizations.
In a separate 109 dB stress check, erasing ten consecutive tones removed
31.25% of the nominal DATA energy. At −5.75 seconds of clock mismatch,
Sub9 Best recovered 15 of 16 words at the shorter hold and 16 at the fixed
hold. Sub9 Moderate recovered seven of 16 at both holds. These counts are
for a single payload and outage placement using fresh noise in each run.

For clipped Sub9 captures with spread processing, the receiver can now try
one more noncoherent score when its existing energy searches miss. It uses
the existing 200-second FFTs to include the shoulders at ±2.5 mHz, halfway
to the adjacent 5 mHz tone centers. The noise-weighted
score discounts near-floor tone intervals and limits the influence of strong
ones. The receiver scores all the same UTC, timing, carrier and word candidates
and checks absolute power from the original spectrum before accepting DATA.
The additional family uses the provisional trial-count allowance. Its weights
come from the captured spectra. Related noncoherent combining
research discusses normalization under fading and tone interference in a
different waveform geometry. [Chen and Wang, 2002](https://hub.hku.hk/handle/10722/42925)

For any single-round Sub9 word during blind UTC acquisition with the
default thresholds, the receiver can confirm a noise-weighted nominee
after the ordinary searches reject it. It checks
measured power and compares the nominee's score with the conditional
distribution over the five possible keyed placements in every visit.
Each visit uses its measured soft weights. A conservative quantization of
the deficits from each visit's strongest tone bounds the summed upper
tail, including ties. An erased visit with equal weights supplies no
placement evidence. The confirmation reserves an additional modeled
false-admission budget of one in a million per word duration across all
live alignments, UTC addresses, carrier shifts and DATA values. This
bound assumes independent uniform keyed placements for a fixed hypothesis
and interference independent of the tested schedule. The score shown on
an accepted placement check is the negative base-10 logarithm of that
tail bound. [Matrix presence calibration](../_ref/algorithms-matrixModem/fsk-presence-calibration.md)

Changing the schedule exposed a marginal 1,600-second-per-tone TCXO case
with nine of 32 visits interrupted. The score was 8.579 against 8.628.
Applying the existing 32-visit check to the longer hold gave a conditional
tail at most 8.39 × 10⁻¹⁷ against a limit of 2.21 × 10⁻¹⁵. All five
interrupted Moderate fixtures decoded with scored closure. Wrong-key,
noise and unkeyed-carrier controls for those five fixtures stayed closed.
These are regression checks with fresh background noise. The two-round
profile has 64 visits and remains outside this check.

At 109 dB path loss, the reported GPSDO OCXO Sub9 Best word lost nine of
32 visits despite a +9.70 dB energy-only margin. The CPU receiver before
the change recovered 0/5 fresh-noise replays of that opening and propagation
seed. The updated receiver recovered 16/16, including 15 through placement
confirmation. Each recovery included correct UTC DATA and scored quiet
at the same airtime and interruption. On 48 other nominal
Best cases with varied data, clocks and interruptions, recovery went from
43/48 to 48/48. At 117 dB it went from 14/16 to 15/16. No DATA was admitted
in 24 wrong-key and 24 quiet controls. A separate strong continuous
carrier control also rejected DATA. These are bounded CPU simulations,
with independently drawn noise in the two runs. They leave the field
false-admission rate unqualified.

At the fixed 109 dB Sub9 Moderate suite settings, all three reported
phase-reset cases missed on the prior CPU receiver on 16 fresh-noise replays
each. The updated receiver recovered all 48, with the exact DATA address and
one scored quiet slot. Another 48 channel scenarios with 8–10 interrupted
tones and different seeds returned 4 passes before and 23 after. Both runs
used the declared diffuse channel, aperiodic oscillator motion and fresh
noise in each replay. None of 24 wrong-key and 24 quiet controls admitted
DATA. These checks cover one payload at this budget. They leave delivery
under deeper fading and the field false-admission rate unqualified.

Subsequent 109 dB OCXO logs missed after losing seven or eight of the 32
visits despite about +6.6 dB of remaining energy margin. At the original
four-cell hold, an extra 30 dB did not recover one of the two captures.
The 64-visit format recovered **24/24** CPU replays of the two logged cases
at the same DATA airtime and physical interruption duration. It also
recovered **48/48** replays of the earlier 48-case interruption set, which
had recovered 23/48 with the 32-visit format and the same decoder. Another
48 two-round cases with distinct payload and channel combinations, up to
±5.75 seconds of clock mismatch and 20 of 64 visits muted, recovered DATA
and scored quiet. None of 24 wrong-key or 24 quiet controls admitted DATA.
Each run used fresh noise and the declared diffuse channel. These are
simulated recovery counts for the tested links and channel draws.
At 119 dB with GPSDO TCXO, Auto selected 64 visits of 3,200 seconds and
quoted +3.08 dB with a 20.26% interruption allowance. Six distinct CPU
replays with 12 muted visits and ±5.75 seconds of clock mismatch recovered
DATA and scored quiet.

Enter site and receiver noise as input-referred density in dBm/Hz, at the
same reference plane as the received signal after path loss. For total noise
measured in dBm over an equivalent noise bandwidth of `B` Hz, subtract
`10 log10(B)` to get dBm/Hz. For example, at 50 mW and 165 dB path loss,
−80 dBm/Hz gives −16.9 dB word E/N₀. With Sub9 Best, a GPSDO OCXO shared
with the RF oscillator and 3 dB reserve, the modeled noise limit is about
−126.9 dBm/Hz. The rejection detail shows the noise limit for the entered
power and loss. [ITU-R radio noise](https://www.itu.int/rec/R-REC-P.372-18-202609-I/en)

For the severe transpacific example at 8.12500 kHz, 50 mW radiated power,
165 dB equivalent loss and −80 dBm/Hz receiver noise give −68.01 dB-Hz C/N₀.
The 128,000-second word receives −16.94 dB word E/N₀. Using a narrower filter
can suppress noise outside its passband. In white Gaussian noise, the total
information remains bounded by `PT / (N₀ ln 2)`, about 0.029 bits here, even
with known timing and channel. For 1,024 equally likely words and the
declared mean energy, Fano's inequality bounds average correct reception at
about 1.25%. Even 95% correct requires at least 467 days of airtime at this
mean C/N₀, or 933 days with 3 dB energy reserve. With a constant received
level, a tighter finite-word converse gives about 0.19% correct and a
necessary airtime of 1,642 days for 95% correct with reserve. These are
optimistic bounds before charging for blind acquisition and quiet-slot
admission. [Link reference and loss cases](../_ref/radio-Sub9kHz/200ft_vertical_antenna/VLF_Link_Budget_Report.md#7-equivalent-path-loss-and-end-to-end-link-budget) · [Mean-energy bound](../_ref/algorithms-matrixModem/Sol-6.2/information-limits.md#high-loss-duration-and-the-160-ms-reference) · [Fixed-energy bound](https://people.lids.mit.edu/yp/homepage/data/journal_eneff.pdf#page=6)

In a native Sub9 Best replay at that C/N₀, the receiver exhausted its blind
start search without admitting DATA. At +30 dB word E/N₀ the same setup
recovered DATA and closed on quiet at both signs of a 5.75-second clock
mismatch. The runs used the declared GPSDO OCXO, a ten-second arrival search
and fresh background noise.

In local native CPU tests, both diffuse declarations recovered DATA and
scored the following quiet slot. The Moderate fixture included a 900-second
outage. A matched IQ test also recovered DATA and scored quiet with a
15 mHz-offset continuous line 40 dB stronger than the DATA signal. Sub9
limits each bin independently first. When clipping makes that search
inconclusive, a second score can preserve contrast among very strong tones
using the same measured FFT powers and candidate menu.

Three fresh-noise Moderate simulations at 8.12515 kHz used 1 mW,
190 dB path loss, −174 dBm/Hz receiver noise, a verified-lock GPSDO OCXO and
3 dB reserve. At the reserve point of 32.07 dB word E/N₀, all three recovered
the word and closed with zero input gaps. The checks covered both signs of
a 5.75-second clock mismatch. A 29.5 dB E/N₀ comparison with a 12-second
start search missed acquisition with no wrong DATA. This small check covers
the modeled channel and chosen reference. Field delivery rates remain
unverified.

This simulation example uses ideal reference clocks to exercise the spread
model. Use the actual oscillator declarations for a live link estimate.

```sh
datapump-gui --modem matrix --simulation --carrier 8.12515kHz --shift 0 \
  --oscillator off --rf-oscillator off --spread-preset sub9-moderate
```

### UTC addressing and acquisition

The live transmitter schedules first DATA on the next available launch point
after audio preparation and playback lead. An optional Helper can start earlier.
The remaining DATA words follow at the configured waveform cadence.

For [shared FHSS dwells](#matrix-rf-hopping) the public calendar counts
tones from the Unix epoch. Word `w` starts at tone `w*N`. Its physical
dwell is `floor(w*N/Q)` and its tone position in that dwell is
`w*N mod Q`. A zero position starts at the RF boundary. Other positions
start at the corresponding flat tone onset after the leading edge interval.
The residual samples remain at the physical edge. In the 4 s example,
a station ready at 2 s can launch at 2.128 s and retune at exactly 4 s.
A late receiver derives the same phase from each candidate word address.

For packed words with a long launch interval, additional launch points
target a maximum wait of 2.048 s. The calendar divides the shortest
word span into `h` launch intervals on the common sample grid and
reserves room for variation in word length. The address is `w*h + i`,
where `i` selects a launch offset. Each continuation adds `h`, keeping
that offset fixed for the entire transmission, including RF changes and
scored quiet slots. Shorter packed words can have `h = 1`. With long
manual tones, the residual time at the end of a dwell can itself exceed
the launch target. In that case the calendar allows a longer interval
at the boundary and spaces additional openings at least 0.5 s apart.
This keeps the default ±6 s search within the 32-address limit.

A native calendar check covered 322,962 word phases in 11,476 valid
compact FHSS configurations. It used each non-Sub9 waveform and dwell,
one through 32 cells per tone plus 64 where supported, and copy counts
1, 2, 3, 5, 9, 32 and 64. Word offsets and their inverse agreed with
direct tone counting. At the last launch substep of each shared-dwell
phase the receiver menu included the opening. For example, standard
one-copy words with 16- and 17-cell tones at 10 s dwell had maximum
launch waits of 2.742 s and 2.261 s respectively, rounded up. This is
a clock check. It does not establish decoding performance for all cases.

Outside shared dwells, the 6.25 Hz profile launches on even Unix UTC seconds. Its opening uses a separate key
context indexed by the even second divided by two. If the configured word
lasts `W` seconds, each continuation uses `floor(scheduled word start / W)`.

The compact profiles normally launch every **2.048 seconds** from the Unix
epoch. All DATA use the exact start time divided by the greatest common
divisor of `W` and the launch period. At 62.5 symbols/s with one copy, each
word lasts 0.512 s. Four contiguous words fill one launch period. The link
planner normally limits the launch period to **2.048 seconds**. The
[TO-108 short-page calendar](matrix-satellite.md#relay-gaps) uses a
separate placement domain with 12.288-second openings and 98.304-second
words to keep the additional blind search affordable. Explicitly provisioned
native compatibility profiles can retain their 2.560- or 3.072-second periods.
One compact example, 62.5 symbols/s with three copies, uses a 1.536-second
period and address step of one. A 2.000-second bucket calendar remains available
for geometries where nearby exact periods expand the blind menu. The calendar
adds no on-air bits.

During blind acquisition the receiver dates its sample apertures from the
capture clock. By default, for each possible DATA onset it searches from six seconds early
to six seconds late, with one coarse timing step for the nearest sampled
aperture. The compact exact receiver uses all key points in that interval.
The 6.25 Hz receiver searches continuation buckets that intersect it and every
even opening it contains. Passing DATA establishes physical arrival and the
key address. The exact and 6.25 Hz receivers advance the address by a fixed
stride for each tracked DATA or quiet observation. In a compact bucket
profile the receiver keeps up to two possible successor addresses until DATA
resolves the remaining clock interval. The receiver can join a transmission
at a later whole DATA word after a capture restart or missed opening.

The default six-second clock allowances overlap adjacent launch points. At 62.5 Hz
one copy the receiver examines about 500 timing rows per input second, with
about 24 possible absolute addresses at each row. Any of the four word
positions between successive launches can carry a continuation. Doubling
the symbol rate roughly doubles each of those counts before carrier and
oscillator trials. The exact calendar removes the ambiguity between two
tracked successor addresses, and removes about 6% of the blind addresses
in the 62.5 Hz one-copy case compared with the old half-second buckets.

The live capture clock uses provider timing where available. Browser timing
estimates UTC at the Web Audio graph; where capture timing is unavailable,
Matrix estimates it at audio ingress. Matrix Processing identifies the source.
Timestamp loss or recovery can update the UTC prior while continuous PCM keeps
its DATA-established lock. Clock error, propagation and timestamp error share
the default six-second allowance. [Web Audio graph clock](https://www.w3.org/TR/webaudio/#dom-baseaudiocontext-currenttime)

With [satellite Auto clock](legacy-clock.md#automatic-satellite-clock-adjustments)
enabled, **Track Matrix** can date a new receive stream using the local
FT phase estimate. Each tuning generation latches one signed correction
of at most six seconds, including a bounded projection through gaps in
FT reception. The automatic system adjustment remains limited to 4.32
seconds. The dial timeline and sample rate remain on
their original clocks. The receiver still tries the full UTC search and
requires physical quiet to close the message. In the native
`test_matrix_audio --live-satellite-tuning` fixture, two clocks four
seconds either side of UTC put the page eight seconds from the original
search center. Applying the local four-second estimate recovered the
coded MFSK word in both directions and completed after five quiet slots.
The uncorrected controls missed that word. The same test also recovered
both signs of a 5.5-second receive correction with a peer four seconds
the other way, a 9.5-second initial separation. This tests date alignment
with generated audio. It assumes an available estimate and says nothing
about the strength or availability of the satellite downlink.

**Clock sync on the Console** lets an operator who knows the clock and path
errors narrow the set of possible scheduled starts. It applies with or without
FHSS. A synchronized computer clock and a disciplined radio or audio oscillator
are independent. The controls change neither waveform selection nor oscillator
search bounds. DATA still establishes alignment and physical quiet closes a message.

| Editable duration | Meaning |
| --- | --- |
| Clock sync | Maximum absolute UTC error at each station, `C`. |
| Region | Total propagation-delay width, `R`, centered on Offset. |
| Offset | Expected one-way delay, `D`, including both legs of an EME path, e.g. 2564 ms. |
| Audio error | Maximum additional audio lag per station, `A`. Default allows 70 ms when timing guidance is active. |

Enter durations in `ns`, `us`, `ms` or `s`. Editing any of the first three
starts with 1 ms clock error, 1 ms region and 0 ms offset for unspecified
values. Audio error alone leaves acquisition broad. Selecting **Default** in
any field resets all four. The equivalent Link command options for the stress
suite are `--clock-sync GPS_10ms-10ms_region-0ms_offset --audio-error 70ms`.
The shared `GPS_` syntax accepts bounds from any time source.

For `H = 2C + R/2`, capture time minus scheduled start at audio ingress
lies in `[D − H, D + H + 2A]`. The two uncalibrated audio queues each
add a causal delay. A dated capture sample with reported uncertainty `U`
uses `[D − H − U, D + H + U + A]` because the capture queue is already
accounted for. The receiver allows for sample-clock slip since the timestamp
and retains the coarse timing step at both edges. As before, the calendar
search has a 12 s budget. Larger windows use the central 12 s and can miss
arrivals outside that interval. The Matrix Modem plan shows the ingress range
and flags over-wide declarations. Use Default when unsure of either clock.

The receiver filters existing UTC addresses and skips empty acquisition
groups without scoring them as quiet. It does not refine the timing grid or
lower detection thresholds. A profile with very few distinct addresses may
save little work. Blind simulations vary the capture date using independent
station clock errors and audio delays, plus nonnegative propagation delay
in the specified region. Only the date and declared bounds reach the receiver.

A key and namespace must have at most one transmitter using any given DATA
address. Give overlapping transmitters separate keys or namespaces. Across
restarts, keep the system clock advancing and avoid reusing a scheduled
opening, including when its playback was only partial. The 6.25 Hz opening
context stays unique when two openings fall in the same continuation bucket.
Its first continuation starts at least one full word later, so it has a
greater continuation address than any word emitted before the opening. A
compact opening falls on the start of a key interval, with an address greater
than any earlier onset. Each continuation advances by at least one address.
The transmitter checks local reuse within its current
process. Both live peers need the same UTC addressing version. Explicit
ordinal-based headless fixtures use a separate wire format.
[CTR counter uniqueness](https://nvlpubs.nist.gov/nistpubs/legacy/sp/nistspecialpublication800-38a.pdf#page=25)

Native regressions check both ends of the six-second window, flat and hopped
DATA, restart into a later word, interruption of an open message, and physical
quiet completion. Audio fixtures check the scheduled waveform and Helper lead
against submitted PCM, and exercise continued reception through timestamp loss
and recovery. These are synthetic checks of the calendar and capture mapping.
RF sensitivity and physical device timestamp error remain unmeasured.

Abbreviated blind-acquisition checks on the Ryzen 5 PRO 5650U used 24 workers,
matched fresh noise and two half-second windows per case after filling the
receiver. Projection work and the absence of DATA receipts matched within
each comparison. At 6.25 Hz with ±100 ppm clock trials, the retained two-family
calendar changed coherent work by +4% for one copy and −16% for two copies
against `0e16b661`. Measured processing changed from 0.10–0.15 to 0.10–0.14
s/s for one copy and 0.18–0.30 to 0.17–0.25 s/s for two copies.

The initial two-family implementation added about 60% and 30% coherent work
against `0e16b661` at 31.25 Hz and 62.5 Hz with one copy. A follow-up paired
replay used the same CPU and worker count to compare both two-second calendars.
The single-grid results retain about 11% and 7% more coherent work than the
original measurements on separate fresh captures at the same settings.

| One-copy FSK rate | Clock trials | Coherent work change from the two-family calendar | Two-family processing (s/s) | Single-grid processing (s/s) |
|---:|---|---:|---:|---:|
| 31.25 Hz | 0 and ±100 ppm | −31% | 0.88–0.90 | 0.64–0.65 |
| 62.5 Hz | Nominal only | −18% | 0.84–0.85 | 0.70–0.72 |

An earlier strong-signal suffix replay with a +4.875 s capture clock offset
recovered four DATA words and scored quiet in each of those two calendars. The
half-second grid required one extra address evaluation across the four tracked
opportunities because the acquired timestamp was a bucket.

The 2.048-second launch calendar and exact CPU kernels were then compared with
the preceding 2.000-second compact build, on the same CPU and with identical
fresh noise within each pair. There were 24 software workers, 20 ms input
chunks, three coarse carrier bins, and two measured half-second continuations
after filling the receiver. All pairs reached the same scored frontier and
projected the same number of cells. Neither version admitted DATA from the
quiet captures. The two CPU scorers use four SIMD lanes for three or four
carrier bins. Clock interpolation can share filter weights across neighboring
samples with the same interpolation phase. Each output retains its original
double-precision tap summation order.

| One-copy FSK rate | Clock trials | Prior processing (s/s) | Exact calendar and kernels (s/s) |
|---:|---|---:|---:|
| 31.25 Hz | 0 and ±100 ppm | 0.63–0.66 | 0.37 |
| 62.5 Hz | Nominal only | 0.70–0.71 | 0.42–0.43 |
| 62.5 Hz | 0 and ±100 ppm | 2.29–2.32 | 1.40–1.47 |

The signed-clock 62.5 Hz comparison ran on the final build in reverse arm
order. Its 118.0 million to 110.6 million word hypotheses per input second
matched the earlier pairs. Those pairs gave 1.35–1.55 s/s on the new path,
illustrating timing variation at the same work count. The largest gains came
from scoring the candidates that remain. In a separate matched-background replay,
both calendars acquired the 42nd transmitted word at a ±6 s clock limit,
recovered the next three DATA words and scored physical quiet at both 31.25
and 62.5 Hz. At the measured service rate, a full ±100 ppm 62.5 Hz blind
search would still build backlog on this CPU. The short windows do not
qualify sustained realtime capacity, weak-signal success rate or GPU
performance.

Forcing 2.048 s on a three-copy 62.5 Hz waveform shrank its key quantum from
1 s to 0.512 s. Despite the CPU kernel changes, the three-copy full-clock
search slowed from 4.09–4.11 to 4.64–4.81 s/s in a matched quiet replay. This
motivated selecting a compatible launch period for each profile. The selected
1.536-second period took 1.96–1.99 s/s on the very same input. A three-copy
31.25 Hz profile selected 3.072 seconds and took 0.63–0.67 s/s, down from
1.28–1.43. A five-carrier-bin, one-copy 31.25 Hz comparison with ±100 ppm took
0.57 s/s after the changes, down from 0.69 s/s.

A first-rung CPU experiment at the 62.5 Hz geometry reused a table of complex
sums across 24 keyed addresses. It matched 393,216 tone-pair lookups bit for
bit. The table took 22.32–23.65 ms versus 22.08–23.15 ms for direct four-lane
scoring even before accounting for cache traffic and later coherent rungs.
Direct scoring stays in production.

### Configure from the link budget

Enter DATA transmit power in W, mW, uW or dBm, net path loss, input-referred
receiver noise density and the extra margin to budget. The default −174 dBm/Hz
is an ideal thermal reference near 290 K. Enter a higher noise density for
receiver noise figure and site noise as appropriate. Spread, baseband oscillator
and shift oscillator use the same declarations as Fast. Physical RF translation
sets the oscillator error allowance. On terrestrial links, the nominal RF dial
and transmit audio center together determine the
[keyed frequency channel](#frequency-and-fec-channels). Satellite links use
the selected spacecraft and operating context for their logical address. The
physical RF settings still determine oscillator allowances and tuning.
The oscillator presets supply pairwise ppm allowances and illustrative phase
diffusion parameters. The spread preset supplies the Doppler law, width and
path delay. Constant radial motion shifts the
carrier. **Fixed Doppler** calculates an external RF oscillator setting for
constant radial motion. Positive velocity means receding and lowers the
magnitude of the shift. The link estimate shows the adjusted setting to use on
the radio or converter. At 450 MHz, 100 knots gives about 449,999.922780 kHz.
The launch command keeps the nominal `--shift` and the separate `--doppler`
value. Zero RF shift and Sub9 disable the adjustment. The modeled spread
remains governed by the selected spread preset.
A deterministic rate of change requires separate information about
motion or the oscillator, so routine link setup uses no linear drift trial.
Matrix Simulation retains independent actual drift and receiver drift trials
for stress tests. [ITU-R HF channel model](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I%21%21PDF-E.pdf#page=4)

The plan computes received dBm by subtracting loss from transmitted dBm. It
subtracts the noise density from received dBm to obtain C/N₀ in dB-Hz. Word
energy over noise density adds `10 log10(word seconds)` to C/N₀. The displayed
seconds and transmitter joules per bit divide the DATA duration and energy by
ten. Message completion adds the configured number of full quiet slots.

The provisional single-cell model starts at 26 dB block E/N₀ for 64 flat
cells, near the existing scoped flat off-grid checks. An independent energy
sum's noise standard deviation scales with the square root of its cell count,
so the target changes by `5 log10(cells/64)`. A bandwidth allowance models
increased noise in the occupied Doppler width and a timing allowance accounts
for the fraction of a tone overlapping the declared excess delay. The smaller
position pools also allow for the lower expected contrast between the wanted
word and a wrong word that shares some of its frequencies. Their blind search
uses a higher provisional energy cutoff of 8.5 and the link estimate charges
the increase from the standard cutoff of 6.7. The configured cutoff continues
to apply after DATA establishes tracking. A
rectangular-cell projection estimate accounts for residual drift between the
available signed trials when a separate drift bound is supplied through the
native planning API.
The displayed margin is available energy minus this provisional target. It
is a planning estimate for the selected waveform. Receiver admission,
channel fades and search trials still need statistical qualification.

#### Automatic weak-link planning

See [Preferred FSK rates in Auto](#preferred-fsk-rates-in-auto) for the final
airtime and energy comparison after selecting a reference waveform.

At low received C/N₀, Auto can retain the 6.25 Hz spacing, two-second UTC
opening grid and all 352 keyed positions while holding each transmitted
tone across multiple 160 ms receive cells. The receiver sums short-cell
power with a separate coherent scorer. Each keyed word hypothesis therefore
visits fewer tone rows while retaining energy from all the cells. The
extended candidates require sufficient separation for the declared Doppler
and sufficient dwell for the declared delay. They cover a static sample-clock
allowance up to 100 ppm and no declared affine drift. The
planner caps them at 256 scored tones and 8,192 receive cells. That is
32 MiB of raw IQ for the largest word, before projection, keyed maps and
temporary workspace. These bounds reflect the current tested geometries.

The held-tone estimate uses the receiver's 9.5 reference-unit absolute
energy support and `sqrt(number of cells)` scaling. It charges losses for
the residual carrier bin, sample-clock frequency spread across the occupied
band, cumulative timing slip, differential delay and Doppler width. Fixed
carrier candidates also charge for motion relative to the constant trial
nearest the word midpoint. The selected oscillator environment supplies the
rate allowance. Phase diffusion
applies over each short projection cell. The
receive decision still requires keyed contrast and applies the existing
cutoffs. For static clock tolerance the detector evaluates power on
nominal cells and expands the tracked timing window for the worst declared
slip, including a second quiet word when configured. DATA timing refinement
uses summed short-cell energy through the held tone. Explicit affine
searches still evaluate their configured signed trials.

For 1 mW DATA, −174 dBm/Hz input noise, a 3 dB reserve, HF Typical, a
crystal baseband clock and an IC-7100 at 30 MHz RF shift, the historical
daily model plans
2 copies with 64 cells per tone and 655.36 seconds per 10-bit word at
170 dB loss. At 171 dB it plans 4 copies and 1,310.72 seconds. Both peers
need a version supporting the 64-cell hold. The 64-cell geometry is limited
to the standard wide position pool and at most four copies. Each quiet
slot adds one word duration. The Console shows the
effective FSK rate, while Matrix Modem shows copies, cells per tone and
clock allowance. When these held profiles fall short, Auto considers the
long-duration power profile below. Rejected links report their best modeled
margin and airtime. Use measured input-referred noise for real links. For example,
−160 dBm/Hz instead of −174 dBm/Hz lowers C/N₀ at 170 dB to −10 dB-Hz.
[NTIA HF site-noise measurements](https://its.ntia.gov/publications/details?pub=4563)

Running a simulation with a rejected draft reports that rejection. Enter a
link that meets the estimate or edit Copies or Tone hold to switch to a
manual waveform. Set the channel parameters on Matrix Simulation to test
the weak signal directly.

Helper and a GPS-disciplined oscillator are optional. The declared RF
GPSDO cuts the initial carrier range in this example from about ±30.26 Hz
to ±0.27 Hz, with the crystal baseband unchanged. This makes the search
smaller. A receivable
Helper can supply a carrier hypothesis and consumes its own RF energy. DATA
establishes time and address. A disciplined oscillator or an estimate of
carrier center still leaves the path's diffuse Doppler and multipath phase
to the DATA detector. A 2026 GPS-disciplined HF beacon study still observed
spreading and identified carrier and delay changes within one minute as a
possible contributor. This motivates testing both diffuse spread and a
changing carrier center in long simulations. [Helper and DATA](../_ref/algorithms-matrixModem/fsk-blind-helper-acquisition.md) ·
[ITU-R HF delay and Doppler model](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1615-3-202311-I%21%21PDF-E.pdf#page=16) ·
[Aricoche et al., GPS-disciplined HF beacon measurements](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1848834/full)

Select tone spacing for the declared Doppler and choose the position pool
for the available passband, interference and frequency diversity. In white
noise a smaller position pool leaves the matched bandwidth and energy of
each tone unchanged for the same dwell. A narrower passband can exclude
strong interferers and reduce projection work. It can also make wrong words
share more tones and put more of a word in one fade or notch. In a prototype
trial with known timing and 0.01 Hz Doppler spread, longer dwell and closer
spacing reduced the band from 2,200 to 220 Hz while keeping all 352 positions.
Clean closure improved from 1/4 to 3/4, and the narrow case admitted 1/4
silent controls. This tests the combination of dwell and spacing under a
much quieter channel than HF Typical. [Matched prototype test](../_appraisal/algorithms-matrixModem/detector-ui/long-link-check.md) ·
[Tone separation and diversity](../_ref/algorithms-matrixModem/fsk-lattice-validity.md)

#### Long-duration power accumulation

For the 180 dB example above, Auto keeps the declared crystal and IC-7100
at 30 MHz and HF Typical spread. Both Live and the default Declared
simulation use the bounded carrier-trajectory search. All 352 frequency
positions remain available at 6.25 Hz spacing. Auto can divide each
logical tone's 25,600 receive cells across four physical visits of 6,400
cells (1,024 seconds, or 0.0009765625 visits per second). The modeled
margin is +3.05 dB. A 10-bit word takes 131,072 seconds (36 h 24 min 32 s),
followed by an equally long slot for each required quiet decision. The
2.048-second UTC launch grid permits an opening without waiting a word
length. Both peers need the same profile. The
launcher uses UTC and the default receiver checks ±6 seconds of capture
clock mismatch. Sparse capture timestamps stay with the power history so
audio-clock slip between opening and decision does not displace the UTC
search. DATA still establishes the continuation alignment.

The receiver evaluates each 160 ms FFT once, then uses differences of
cumulative spectra stored every 2.56 seconds to score each candidate onset.
It retains about 200 MiB of checkpoint spectra for this word, plus tracking
guards and scorer workspace. It checks all 1,024 payload candidates and
the allowed carrier bins and UTC addresses. Across-tone subtraction
suppresses fixed spectral lines, and adjacent-bin combining also tests
spread tone energy. The native transmitter and simulator produce samples
in chunks. The Console shows detector power, a bounded transmit preview and
short measured receive excerpts on accepted DATA. A 160 ms excerpt may look
noisy even when power accumulated over the full hold admits the word.
Native playback can stream multiword messages. Browser-local playback
keeps its existing 32-bit frame limit, which can rule out multiword runs
and the longest single-word profiles. On a platform with that limit,
planning reports the shortfall for the declared equipment and identifies
the unavailable long waveform. The hosted native worker uses 64-bit sample
indices.

For links that fall below the 36.4-hour profile's estimated reserve, native
Auto can try rolling holds of 262,144, 524,288 or 1,048,576 seconds per word.
The receiver still projects each 160 ms cell once. It merges 2, 4 or 8 base
checkpoints into one stored row so the longest history stays near 200 MiB.
The carrier bank grows from 128
to 256, 512 or 1,024 sections so each section still spans at most 1,024
seconds. More states are evaluated per onset, and the work estimate counts
them. The 2.048-second transmit grid and the ±6-second UTC search remain in
use. The deepest profile scores every 20.48 seconds during acquisition and
includes every opening within that larger timing aperture. It uses at most
26 UTC candidate addresses per onset and charges a provisional Gaussian-tail
allowance for the larger blind search. It falls within the tracked timing
limit with one or two quiet slots at 100 ppm. [Carrier coverage and arithmetic](../_ref/algorithms-matrixModem/fsk-long-duration.md#extended-trajectory-sections-and-deeper-link-bounds)

At 184 dB loss on the same declarations, Auto estimates a 3.23 dB margin
with four visits per tone and about 12.14 days of DATA airtime per ten-bit
word. Each required quiet slot takes the same elapsed time. Auto retains all
352 positions in this case. Fewer positions would leave the matched bandwidth
of each tone unchanged in white noise. A fine-carrier bench check with 64
positions used nearly the whole acquisition interval for row preparation
before scoring. [Narrower pool measurements](../_appraisal/algorithms-matrixModem/detector-ui/long-link-check.md#narrower-hopping-pools)

The modeled 190 dB link has −16 dB-Hz
C/N₀ and still falls about 5.79 dB short of the requested 3 dB reserve. With
the present power detector, extrapolating to that reserve would take about
175 days of DATA per word. The estimate assumes stable detector losses over
that duration. An ideal stationary diffuse detector would need at least 11.08
hours at 190 dB under the specification's provisional correct-word and
false-admission targets. Shorter coherent projections with finer carrier
hypotheses can use more of the available evidence within the channel's
coherence time. [Diffuse lower bound and projection outlook](../_ref/algorithms-matrixModem/fsk-long-duration.md#extended-trajectory-sections-and-deeper-link-bounds)

The native receiver decoded the 184 dB reserve case on both a local CPU
and a dual-Blackwell host under separate simulated channel realizations.
The hosted 190 dB nominal control on the same waveform exhausted its
blind search. [Production deep-hold tests](../_appraisal/algorithms-matrixModem/detector-ui/long-link-check.md#production-deep-hold-replays)

#### Long holds with a disciplined carrier

Auto can use a Doppler-weighted FFT when the equipment limits carrier error
to ±0.01 Hz and sample-clock error to ±0.0001 ppm. A GPSDO driving baseband
and the 30 MHz RF shift gives a ±3.0003 mHz equipment envelope. The planner
uses the oscillator's declared phase diffusion and the channel's Doppler
width to select an aperture and spectral weights. The receiver shares each
checkpoint across every UTC address and all 1,024 payloads. HF Typical
keeps its qualified 2.56-second, three-bin projection. Other declarations
can select a different aperture or number of bins. The shared-bank projection
can use a Vulkan FFT and Doppler-weighted power reduction. Automatic compares
the cost of rolling checkpoint batches on CPU and Vulkan. The three-center
projection remains on CPU. Device conditioning and reference checks can
send an individual checkpoint batch back through the CPU projection.
[Projection model](../_ref/algorithms-matrixModem/fsk-long-duration.md#shared-doppler-bins-for-a-disciplined-carrier)

For a wider spread, Auto selects the lowest-rate compatible grid and keeps
the greatest number of positions available at that rate. The 6.25 Hz grid
keeps all 352 positions. The 8 kHz IQ profiles use 15.625, 31.25, 62.5 or
125 Hz tone separation, with 128, 64, 32 or 16 positions in the audio
passband, respectively. Wider spacing is needed for these declarations.
Reducing the total pool alone does not confer white-noise sensitivity.
The narrower keyed choices have separate diversity and interception costs.
At 6 Hz spread and above, the 8 kHz projection can cover up to one quarter
of the declared spread in carrier displacement and up to ±100 ppm of
sample-clock error. It charges the whole carrier envelope in the spectral
response and includes clock slip in its timing support. A GPSDO is optional
when the declared equipment stays within those bounds.

The two additional native hold lengths use 327,680 or 409,600 cells per
logical tone. Sixteen base checkpoints share each stored row, so the
two histories are about 160 and 200 MiB before map and capture workspace.
The transmit grid remains 2.048 seconds. The blind receiver evaluates
up to 40.96-second timing intervals at 3.2 kHz or 16.384 seconds at 8 kHz.
It keeps the ±6-second UTC clock allowance and checks all eligible exact
addresses, up to 46 per onset. These profiles exceed
the 32-bit browser's sample range. The native Vulkan simulation renderer can
use the wider sample-coordinate range while retaining bounded batches.
Native audio transmission streams bounded chunks without allocating a whole word.

At 1 mW with −174 dBm/Hz input noise and a requested 3 dB reserve, the
declared GPSDO OCXO and shared 30 MHz shift on HF Typical give estimated
margins of 3.13 dB at 190 dB loss and 3.10 dB at 191 dB loss with three carrier
hypotheses. DATA airtime
is 12.14 and 19.42 days per 10-bit word respectively, and each quiet slot
adds one word duration. At 192 dB the deepest 24.27-day profile falls
0.39 dB short of reserve. [GPSDO replay evidence](../_appraisal/algorithms-matrixModem/detector-ui/long-link-check.md#gpsdo-and-a-shared-shift-reference)

At the same power, noise and reserve with GPSDO XO, the provisional planner
accepts 190 dB for Sub9 Best, Moderate and Worst, HF Best, HF Typical, HF Common
and Acoustic Worst. HF Best takes 6.07 days of DATA per word and HF Common
takes 24.27 days. The wider 6–55 Hz declarations have compatible rolling
waveforms at stronger signal levels. Their 8 kHz catalogue ends at 9.71 days
of DATA per word. At 190 dB and the full reserve even an ideal stationary
Gaussian detector needs about 22 days at 6 Hz, 37 at 10 Hz, 110 at 30 Hz and
200 at 55 Hz, given the stated reliability targets. Real reception can
require more time. [Finite diffuse bounds](../_ref/algorithms-matrixModem/fsk-long-duration.md#diffuse-bounds-across-spread-declarations)

The margin model assumes the declared Gaussian spread is centered. A
shared station clock does not remove common ionospheric Doppler shift,
nonstationary fading, or outages. Multi-day RF delivery and interception
performance need field qualification. [Channel-model limits](../_ref/algorithms-matrixModem/fsk-long-duration.md#shared-doppler-bins-for-a-disciplined-carrier)

On HF Typical, Auto can search three carrier hypotheses with one
FFT when their scoring allowance fits the original waveform and reserve.
The bank includes zero and ±0.390625 Hz, covering some common-Doppler
conditions outside the oscillator bound. The estimate still describes the
centered channel. A constant-shift diagnostic, `--common-doppler-hz`, applies
the same shift to simulated propagation without changing the declaration or
giving the receiver the shift. [Bank and limits](../_ref/algorithms-matrixModem/fsk-long-duration.md#bounded-common-doppler-search-for-hf-typical)

Manual extended words support one, two or four visits per logical tone,
with at least 400 cells per visit. Auto can partition an ordinary rolling
word into 5–64 visits if each contains more than 64 cells and at least
three whole checkpoints. The total must remain in the supported catalogue.
Each round covers all 32 symbols in the same keyed order. The new schedules
also refresh the label mapping per round. Frequency and phase are chosen
independently for each physical slot. A repeated word uses the same
UTC address and quiet timing as its one-visit equal-airtime counterpart.
Auto considers a shorter visit within the selected long waveform only at
the same airtime and energy, with sufficient modeled reserve and bounded
extra receiver work. Explicit visit count remains available on Matrix Modem.
Use the same visit schedule at both ends. Extended profiles disable experimental in-band
hopping, Helper, transmitted cover and affine search. The standard rolling
power route retains a ±100 ppm sample clock and a carrier location within
±31.25 Hz when its trajectory and tracking limits are met. Wider-spacing
rolling holds use the Doppler-weighted route. A fixed-offset search is part of the trajectory
receiver and can run alone when the declared movement budget allows it.
The receiver combines power from short cells, so phase continuity over a
visit is unnecessary. An RF fade removes wanted energy while noise and
capture continue. Spaced visits distribute a contiguous outage across the
word and can retain evidence for each label through a single long fade.
The energy removed still counts against sensitivity. Per-cell noise
normalization and a bin-power cap limit isolated broadband transients.
Sustained, colored interference and interruptions in captured audio have
different effects. Missing input samples reset the affected receiver
history. [Interruption and noise model](../_ref/algorithms-matrixModem/fsk-long-duration.md#interruptions-and-interleaved-visits)

The Console can show `Sim · RX accumulating` before a long word is ready
to score. The Console graphs count recent assignments across rendering and
reception, and Matrix Processing shows stage and per-adapter totals for each.
Utilization covers the whole process, including sample generation and display
work. The completed Console result shows the total GPU assignments.

Large simulated captures with declared oscillators and either extended
holds or coded MFSK render waveform, propagation and fresh cryptographic noise in independent
slabs. For FHSS the host prepares each block's retunes and delayed-path
history in order before parallel CPU rendering. On eligible non-hopping
flat and diffuse channels, Automatic compares CPU render
and Vulkan render wall time, including entropy generation and transfers.
Each Vulkan device renders a bounded portion using the shared emitted tone
table, the declared clock/carrier coefficients and the same covariance-normalized
Gaussian ray field. AES-256-CTR runs in native host code, supplying random
words for GPU Box–Muller conversion. Its keys stay on the host. Oscillator
phase diffusion retains the seeded sample-order recurrence and the 4,096-sample
clock interpolation intervals. After the delayed tail ends, the noise kernel
supplies fresh background through the physical quiet opportunity. Manual
carrier, bounded two-ray, stateful two-ray and explicit path-gain or impulse
tests use the CPU render path. All rendered IQ enters the same receiver in
capture order with the periodic UTC anchors.

The receiver projects large ready inputs in independent 16-cell checkpoints,
then commits their power history in order. Automatic compares the CPU,
Vulkan FFT and eligible Vulkan cooperative-matrix projection on warmed
adapters. The device computes clipped, parity-centered power and returns
only 1,024 integer increments per checkpoint. Small live captures on the
CPU-only path continue immediately. Automatic with Vulkan projection
enabled and GPU-only operation can stage split audio chunks until a
whole checkpoint is ready. This allows live audio to participate in
device selection even if a single callback is smaller than a batch.
The staging buffer can hold one submission of up to 16 checkpoints, and
only an incomplete checkpoint is retained between input pushes. A gap
discards that tail. This does not delay scoring because decisions already
require complete checkpoints. The explicit `matrix-dft` projection selects the
long-hold Vulkan cooperative-matrix FFT where the device supports FP16
inputs and FP32 accumulation. Both device routes return strong-interference
batches to the CPU reference before any checkpoint is committed. The guard
compares the spectral peak with the median-derived floor and is an empirical
conditioning limit. In Automatic and GPU only, each new automatically
selected Tensor adapter and every 64th subsequent assignment on it get a
CPU checkpoint comparison. A failed
comparison sends the uncommitted batch to the CPU and withdraws that
adapter's Tensor route while keeping its FFT eligible.

Once a full word is available, CPU trajectory workers claim whole paths as
they finish, within the receiver worker budget. Automatic warms the Vulkan
trajectory scorers during accumulation, then assigns carrier paths using
measured completion times. Matrix Processing reports simulation wall time,
average process CPU use, projection cells and scored hypotheses by processor,
and the CPU and GPU shares of simulation rendering in samples. The totals
cover the full run, including earlier groups.

At a ready onset the CPU prepares the common section spectra once. With one
section per tone, each path's corrected power is a circular shift of the same
row. The spread filter commutes with this shift. A Vulkan adapter uploads
the common fixed-bin and spread rows and the per-tone path offsets once per
onset. It reuses them for claims of up to 64 paths. For the 460-path,
128-visit geometry, that is about 1.22 MiB of power rows and offsets per
participating adapter per onset, excluding maps, descriptors and results.
The dense route remains available for more than one section per tone or a
rejected device workspace. It stages up to eight paths per claim, at most
8 MiB of power rows per adapter for 128 tone visits. The keyed maps can
remain resident across batches. The scoring ledger compares
completion costs, audits device output against host scores and repairs
withdrawn work on the CPU in Automatic. Near-admission scores use the
host arithmetic. GPU-only requires Vulkan energy scoring and keeps the
host decision checks. A zLab session continues to
use its deployed worker revision. Restart with a rebuilt checkout worker
or a matching package to use the new routing.

For sampled-IQ stress tests, `matrix_simulation` accepts repeatable
`--path-gain START_S:DURATION_S:DB` (or `off`) and
`--impulse START_S:DURATION_S:DB`. Times are measured from the first
capture sample. Path gain multiplies the propagated signal, including any
delayed component present. `--impulse` adds independent broadband noise
at the given excess power relative to the background during that interval.
Background noise remains fresh and present throughout, and the receiver
gets no information about these events. These options exercise blind
reception and physical quiet in the sampled model.

Earlier fixed-offset diagnostics of the 180 dB settings at the requested reserve used
−9 dB-Hz, fresh cryptographic background noise, 0.5 Hz diffuse Doppler
and 1 ms delay. The earlier 16,000-cell quote had +3.27 dB for a fixed
carrier. Two blind trials with opposite signed capture UTC
offsets (±5.75 s), carriers (±29 Hz), and sample clocks (±100 ppm)
recovered the word and scored one physical quiet slot while renewing
capture timestamps against the simulated sample clock. Each processed
about 525 million IQ samples in under two minutes on a Ryzen 5 PRO
5650U with four requested workers, at about 142 MiB peak process memory.
A third capture used an unrelated transmit key and checked all starts
in a 10.24-second arrival aperture. A noise-only capture searched 32,003
starts, slightly more than one complete 81,920-second opportunity after
the initial aperture filled. Neither control admitted DATA or completion.
Two 2.56-second windows at the end of the quiet replay took 1.1–1.8 ms of
receiver work per second of input and each advanced scoring by 2.56 seconds
without input gaps. These trials exercise the receiver at the declared
boundary. Delivery and false-admission probabilities remain unmeasured.
An end-to-end native Console run at the nominal −6 dB-Hz setting decoded
the one-word text `t`, confirmed physical quiet, and started replay in the
earlier fixed-offset simulator.

The positive-offset trial uses this native command. The negative-offset
trial reverses the three offsets and uses propagation seed `47110`.
The propagation seed leaves the cryptographic background noise fresh.

```sh
build/dev/matrix_simulation --copies 1 --hold 16000 --cn0 -9 \
  --channel diffuse --spread .5 --delay 1 --drift 0 --arrival 3.17 \
  --carrier 29 --search-radius 30.265 --clock-ppm 100 \
  --clock-tolerance-ppm 100 --utc-clock-offset 5.75 --seed 47109 \
  --workers 4 --no-detector
```

#### Declared day-scale oscillator stress

The same 180 dB conditions at the requested reserve of −9 dB-Hz were
repeated with the declared crystal and IC-7100 at 30 MHz. With stationary
offsets and phase diffusion, the standard receiver recovered DATA and
physical quiet. With the day-scale stress enabled, the modeled center
traversed −26.55 to +24.62 Hz and the sample clock −94.79 to +75.21 ppm.
The standard receiver missed the word despite the carrier staying inside
the declared static radius. Its best score was 3.35 against a 7.2 cutoff
over the 10.24-second search window. A separate full-start search with
an independently specified linear −15 to +15 Hz carrier sweep also
missed with a best score of 4.27. Both kept the HF Typical fading and
used fresh cryptographic noise.

The historical configuration below uses `--experimental-daily-carrier`.
The **Carrier trajectories** choice also remains an explicit Simulation
diagnostic. The receiver preserves the standard scorer and searches additional
24-hour sinusoids with unknown phase and signed linear ramps, using the
configured carrier radius. It uses 128 section power sums per word from
the existing FFT history, divided evenly across the physical visits.
Each candidate shifts the sections
before combining. The receiver uses the public bounds and neither the
simulator seed nor its realized trajectory. The added branch has a separate
provisional cutoff that charges for the extra trials. For the 180 dB plan,
the additional charge is 1.26 dB. It combines 0.46 dB for the installed
460 trajectories and 0.8 dB for the approximation of the RF-dominated
motion by the search grid and section shifts. In the same model the
16,000-cell hold falls short of 3 dB. Auto charges up to 1 dB for the
approximation at other radii and uses the bank's actual number of legal
carrier centers in the work estimate. [Trajectory power calculation](../_ref/algorithms-matrixModem/fsk-long-duration.md#projected-power-under-the-declared-oscillator-stress)

With the trajectory option, two initial 180 dB daily simulations at
−9 dB-Hz recovered one word and confirmed physical quiet. They used
different oscillator and propagation seeds, opposite ±5.75-second
capture UTC biases and a 10.24-second blind arrival window. With the
combined bank, one fresh-noise repeat recovered at 8.24 and another
missed at 7.67 below the trajectory cutoff. The separate linear
−15 to +15 Hz stress recovered with a trajectory score of 8.87 and
confirmed physical quiet. These outcomes show improved coverage with
some remaining misses on the earlier 16,000-cell geometry at the requested
reserve.
The same oscillator and propagation realization as the miss, with fresh
background noise and the existing 25,600-cell hold, recovered at 12.02
and confirmed quiet. That one check used 36 h 24 min 32 s of DATA per
word, an equally long quiet slot, and about 193 MiB peak process memory.
At the nominal −6 dB-Hz level, a native Console run with Declared and
Carrier trajectories enabled also decoded `t`, completed a quiet slot,
and displayed the realized carrier and sample-clock ranges during replay.

An unrelated-key run in the 10.24-second arrival window and a pure-noise
run across 217 starts admitted no DATA or completion. On a Ryzen 5 PRO
5650U with four requested workers and about 141 MiB peak process memory,
each of the last two 20.48-second noise windows advanced the score
frontier by 20.48 seconds, with no gaps, at 0.057–0.059 seconds of receiver
work per second of input. These bounded checks provide service evidence.
A false-admission rate over a day of independent opportunities remains
unmeasured.

The earlier one-visit 25,600-cell plan recovered DATA and scored physical quiet in
three further native reserve simulations with seeds `47113`, `47117` and
`47221`. The first two used unlimited blind acquisition with respective
capture-clock errors of +5.75 and −5.75 seconds. The third used +4.75
seconds and a 15-second blind arrival window. All selected a 25 Hz
trajectory. Their trajectory scores were 9.56, 11.24 and 10.44 against
8.0067. An unrelated-key control with seed `47323` and a 10.24-second
arrival window admitted no DATA or completion, and a noise-only control
scored 217 starts with no admissions or gaps. The exact 25,600-cell
geometry also scored two 20.48-second quiet windows with one CPU worker and
the detector on at 0.119–0.126 receiver seconds per input second when run
alone on the Ryzen 5 PRO 5650U. A 217-start check alongside four concurrent
simulations sustained 0.515–0.568 s/s in its final measured windows. These
are bounded service and delivery checks over fresh background noise. A
separate one-worker run at reserve with seed `47113` also decoded through
two quiet slots. Its largest trajectory-scoring group took 2.07 seconds,
and the process peaked at about 197 MiB of resident memory. This group
timing measures trajectory scoring, including the tracked timing search.
The exact Console configuration at nominal receive power decoded `t` and
closed on quiet with **Automatic** acquisition selected throughout.

```sh
build/dev/matrix_simulation --copies 1 --hold 25600 --cn0 -9 \
  --search-radius 30.264375 --long-carrier-wander-hz 30.264375 \
  --oscillator crystal --rf-oscillator ic-7100 --shift 3e+07 \
  --spread-preset hf-midlatitude-moderate --seed 47117 \
  --arrival 3.17 --utc-clock-offset -5.75 --workers 4 --no-detector
```

These tests cover two explicitly bounded families of carrier motion with
stationary Gaussian fading. They leave arbitrary oscillator trajectories,
day-long propagation changes, and field delivery probability unqualified.
Time variation in strong and weak periods changes the evidence accumulated
at a given average receive power. Field qualification needs the joint
power, noise, delay and Doppler history of the link. [Nonstationary diffuse limits](../_ref/algorithms-matrixModem/fsk-long-duration.md#changing-propagation-and-other-bands)

#### Cross-word interleaving for coded MFSK

**For a 50-bit page, look for a group width of at least five.** Spreading
all five words together lets a fade that would erase one contiguous word
remove a fraction of each word's tones instead. Auto can use wider groups,
and Console can use a longer agreed span. Both capabilities are part of the
[Matrix FSK design contract](../_appraisal/matrixModem-FSK.md#keyed-phases-and-interleaving).

**Use builds that support the same coded-MFSK layout search at both ends.**
Fixed-frequency coded MFSK stripes tones across adjacent words whenever its
public geometry admits more than one lane. In Auto the receiver
searches the single-word layout as well as legal striped widths. FHSS and other
waveforms retain their own visit ordering. This is a wire-order change for
new multiword coded-MFSK transmissions. Older receivers that only try the
contiguous word layout cannot decode a new striped group. A current receiver
in Auto can still consider width one for an older contiguous recording.
A manual span requires matching settings even when both builds are current.

**Console → MFSK span (words)** defaults to **Auto**. For a variable-size
message the transmitter spreads each logical word across the entire train
whenever it fits in one group. For example a three-copy, one-look profile
with 32 available lanes can spread an eight-word message over all eight
word periods. A single uninterrupted half-message loss then removes the
same number of whole stripes from every lane when the loss is aligned to
stripe boundaries. A loss starting between stripes can touch two partial
stripes as well. Even perfect spreading still loses half the signal energy
(3.01 dB) when half the airtime disappears. Noise in the lost interval and
uncertainty about the opening can cost more.

**Manual span.** To reduce the cost of continuously searching for an
unknown start, both stations can agree on the same opening width, from
2 to 1024 ten-bit DATA words. Enter it on Console or use
`--mfsk-message-words N` in the link command. An older complete command
without the option returns to Auto. Use Auto waveform, fixed RF and
no lead-in repeats or noise. The first span must be full. For a shorter
draft use Auto or agree on a smaller span. A receiver needs no local
draft. Existing payload limits still apply, including the 64-byte public
text limit. The setting does not carry over to Satellite.

A message can exceed the span. An agreement of five words admits 5,
6, 10 or 13 words as 5, 5+1, 5+5 or 5+5+3 respectively. Transmitters
repeat the complete span and send a packed remainder with no interior
gaps, filler or transmitted length. The tracked receiver tests short
continuations only after acquisition. All widths through 16 are legal
in a remainder, then two widths per octave (powers of two and three
times a power of two). The full width is always legal. Larger remainders
split at these widths, avoiding an unnecessary last singleton when
possible. This bounds the sum of lanes to check at a possible end.
While tracking, the receiver checks later lanes for surviving energy
before treating a missed first lane as quiet. It cannot reconstruct a
completely erased word from its neighbors.

Boundary decisions charge the full menu of widths, clock slopes, RF
windows and later-lane checks. A final singleton recheck retains that
charge. It cannot admit previously rejected evidence at the cheaper
locked threshold. Only the agreed full width is searched continuously
for a new opening. For admission, the planner compares that continuous
work with the tracked work per second of each possible prefix of the
menu, allowing a second pass over the chosen lanes. The higher estimate
counts. Slip and periodic outage checks include the smaller tail layouts.

After a full span the receiver needs up to another span of observation
to rule out a continuation before committing quiet. For example, a
358-word agreement at 20.48 s per word needs about two hours of capture
after the final full span. The transmitter adds no RF for this check.
This delay and the need to fill the opening are costs of choosing a
large manual span. A shorter agreement is useful for urgent pages.
All modes require scored physical quiet. Transport end, an input gap
and the known span cannot establish completion.

**Joining after an unknown beginning.** Start listening even if the
pass or transmission is already in progress. In ordinary blind UTC
reception, fixed-frequency coded MFSK with a striped layout searches for
openings before the first dated sample. At each permitted width the
earliest trial leaves one nominal stripe to observe. That is the search
boundary. Successful identification normally needs many surviving tones
in **each** lane. Auto needs no duration or word count. An agreed span
still needs the same setting at both ends.

For each width, the receiver advances one existing onset grid through
the possible earlier openings as new audio arrives. It reuses the usual
clock, frequency and UTC address trials and the same spectral history.
This moves processing into the initial fill period. It adds no second
steady-state sweep. A tone without a full observed aperture contributes
zero score and variance. A fade recorded as ordinary noise keeps that
noise in the measurement. Carrier estimation uses surviving looks.
A physical capture break drops previous uncommitted evidence and restarts
this search on the freshly dated side of the gap. Replaying a completed
boundary in the satellite bank starts at the retained boundary instead.

While waiting to distinguish quiet from a longer continuation, the
receiver can already check shorter new openings in the recorded audio.
It retains the first possible match for normal acquisition after closure.
Only previously rejected starts on the same grid with retained UTC dates
can be skipped. Continuing DATA discards those provisional results.
The planner prices this work alongside the continuation checks. This
spreads the search over the waiting time without using it to declare
quiet early.

Native callers date the **next real sample** with `set_capture_utc`.
The waterfall marks a late capture and shows how much of the group
appears to be missing. Its tone timeline uses the actual capture times.
The reported capture positions clip at zero for an earlier logical slot.
`missing_prefix_samples` gives the estimated missing extent of the shared
scoring aperture. No elapsed prefix is needed. Use `skip_input` only for
a known gap. Configured starts and explicitly bounded acquisition windows
keep their specified origin. The known-gap path still works for an agreed
span with a bounded window. None of these procedures recovers an entire
earlier group that never reached the receiver. No absent interval counts
toward physical quiet. See the [late-join checks](validation.md#matrix-late-acquisition).

A longer agreed group increases acquisition latency, clock drift and the
size of the spectral history. Planning charges that history, the actual
slope grid and the declared search aperture. Ordinary holds use the
original 32-bit span limit. Extended HF holds use native-width sample
positions and a compact spectral ring. Both reject spans beyond the
supported placement range or requiring more than 129 clock hypotheses
per width. A permitted count alone does not guarantee a link or
enough local DSP workspace. At 100 ppm and a 4 ms projection hop, for
example, 358 words of 20.48 s need 125 slopes. The receiver never reads
a count from the signal or allocates history according to received content.

**Automatic width.** Both ends compute the same layout from the agreed
link settings. Auto first prices the compact width at each candidate
cadence, then searches for the widest affordable group there. It rechecks
clock trials, search threshold, signal reserve, slew, relay interruptions,
relative receiver work and memory. With a pass bank it budgets expansion
against one seventh of the work allowance. The fastest calendar near a
known interruption floor can use two thirds where halving the word
would leave less than twice the design gap. The bank still has to fit as
a whole. A satellite link without a public duration keeps the compact
calendar. This avoids changing the grouping with small differences in
predicted path loss or selected transmit power. Keep both
ends on the same profile including the displayed width. Live worker count,
GPU availability, current load and private draft size never set this limit.

The ordinary Auto search supports at most 32 widths. Below ten looks
the history limit is 35,840 projection rows and 280 rounds. A second
bound limits width to 128 divided by copies, rounded down and clamped to
7–32. Ten or more looks ordinarily allow up to 128,000 rows, 1,024 s and
200 rounds. Ten-look words with at least 25 copies first price a
four-lane layout, then allow a fifth within those limits. A declared
five-word minimum prices at least five from the start. A shared satellite
calendar retains its declared width policy.

Fixed-frequency UTC Console Auto prices a whole 50-bit group even when
an ordinary one-copy word already runs at 62.5 symbols/s. A coded plan
at equal airtime and energy can replace that reference. Five-way or
wider protection normally costs at most twice a preferred ordinary
word's time and energy. The fixed HF exception is described below.
The 2.048 s Auto launch limit still applies. Within 10% of
the shortest qualified coded word, Auto prefers a whole page. If the
first search misses one, UTC Auto prices **all five blind widths** with
a longer history, even if the first search found no coded plan.
Within each set of candidate durations it favors the fastest symbol
rate within 10% of the shortest qualified five-word plan. When that
rate would more than double receiver work, the premium is 5%. Longer tones
can reduce the number of clock hypotheses and shorten a word despite
a slower symbol rate. The search can use up to 129 clock slopes per
width. Extra trials increase the decision threshold. This alternative must fit
the full nominal work budget. On fixed HF Console Auto links (including
160 m, from 1.8 MHz through the 30 MHz HF preset), a feasible five-word
page takes precedence over the compact plan's relative airtime, energy
and memory targets. Check the plan before sending. It flags more than
twice the compact airtime. Other blind alternatives retain the twofold
compact limit and at most three reference workspaces for the extended
history. The receiver enforces the operator's actual memory limit
before starting. Changing available RAM cannot silently change the
on-air schedule. Both stations must
use the same planner version and link settings. If the RF reference
is stable enough for a sub-hertz search and the normal center cannot
support a coherent five-word page, Auto also prices a 1,400 Hz audio
center. It can restore a missing page or shorten a power-only plan
by enabling coherent integration.
This reduces the contribution from a free-running audio clock. It moves
the RF center 150 Hz below the usual 1,550 Hz setting. A specified
carrier or explicit center takes precedence. The receiver continues
to accept one-word messages and longer trains without a length hint.

If five lanes fail admission, Auto tries four, three and two above the
currently qualified depth. It keeps the narrower plan if necessary and
reports the limit. Explicit waveforms and frequency hopping keep their
own geometry. The HF Console reports reduced protection when these
settings split a 50-bit page. Check that depth before relying on a whole-page
fade margin. On very long links an agreed span of five can still fit
because it searches only one opening width. It requires at least five
words and sufficient local workspace. A long single word always keeps
its own history. Blind Auto considers width one and every intermediate
width through the planned maximum. Above seven
widths the singleton keeps its previous share of the acquisition budget.
The planner prices the remaining layouts against the rest, so widening
the search need not sacrifice a marginal one-word signal.

In Auto the sender fills groups from the beginning. If the last group would be
short, it splits the last two groups as evenly as possible. For a maximum
of seven, a six-word message uses one group of six, eight uses 4+4, thirteen
uses 6+7 and sixteen uses 7+4+5. A single DATA word has no neighboring word
to interleave with, so it uses width one. At a maximum of two, an odd count
necessarily leaves one singleton.

Each word keeps its keyed UTC address and mask. Within each 32-visit round, a
public permutation selects the stripe index. A deterministic mixer rotates
lane order within the stripe. Each stripe carries one tone from each lane.
The order varies by width and lane. This matters
because a blind UTC search may consider a later lane's address at the
opening. With a shared order, sliding by just one tone could pass the
later word as the first and lose the true opening. Lane zero at width
seven reverses all visits. The remaining combinations through width seven
use distinct strides from 1 through 27 modulo 31 and leave visit 31 last.
Larger groups compose two fixed 32-entry permutations with two lane-dependent
shifts. Within each stripe a changing stride coprime to the width and a
rotation assign each lane exactly one physical slot. This avoids regularly
spacing all neighboring lanes together during periodic fades.

**The transmission remains ciphertext only.** There is no added length,
lane identifier, header, padding, final symbol or automatic reply. The
number of transmitted tones, RF duration and configured power stay the
same for a given waveform and message. In Auto only the sender uses the
local message length to choose groups. The receiver searches the possible
widths using one spectral history. It uses physical visit times for clock
and carrier correction, then releases results in logical address order.
The waterfall uses those same physical placements for replay.

**Keep listening after DATA.** A missing lane inside a detected group is
uncertain. At a group boundary the receiver checks for surviving later
lanes before counting quiet. It can also resume after a whole missing
group. For example, if the middle four words of 7+4+5 disappear, the
fifth apparent quiet opportunity can contain the start of five real words.
The receiver checks that possibility before closing. It cannot recreate
the four lost words. Only actual scored quiet counts. Missing audio,
capture end and a timeout never supply quiet.

With a maximum width of seven and 20.48 s words, ruling out continuation
can require seven word periods (143.36 s) on Console or nine (184.32 s)
on Matrix Satellite. Only one or two and five respectively count toward
the configured quiet requirement. A shorter final group can require the
same lookahead if another group could legally follow it. This wait adds
no RF airtime. A single
word or an automatic opening group too short to be the first
half of any balanced pair can finish after the ordinary quiet count.
If an entire transmission
or all evidence of its end is lost, interleaving cannot guarantee delivery.

The [RS-44 field study](../_ref/satellite/Astra-6.3/measurements/rs44-matrix-20261224/README.md)
and archived recordings used earlier contiguous or two-layout ordering.
They remain observations of those transmissions, not proof that the new
striped layout was used on air. Native regressions synthesize current layouts
and exercise short messages, erased lanes and groups, capture restart, long
multiword RS-44 and separate AO-7 A/B geometries. TO-108 cases vary its
repeating gate and include a completely missed opening. These are bounded
simulations of stated cases, not field delivery probabilities or a guarantee
for every satellite fade.

The [placement check](../tests/matrix_interleave_survival.hpp) covers
every word of lengths 1 through 28 and every worst-case blackout
alignment at 40 copies, 62.5 Bd, with the seven-width stripe permutation.
The entries below are **minimum intact tones out of 1,280 per word**. A
partially obscured tone counts as lost. The single-word column is the
width-one layout. These are geometric bounds, not decoding probabilities.

| Blackout | Single | 2 words | 3 words | 4 words | 5 words | 6 words | 7 words |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 5 s | 966 | 1,122 | 1,174 | 1,200 | 1,216 | 1,226 | 1,234 |
| 10 s | 654 | 966 | 1,070 | 1,122 | 1,154 | 1,174 | 1,189 |
| 20 s | 29 | 654 | 862 | 966 | 1,029 | 1,070 | 1,100 |
| 30 s | 0 | 341 | 654 | 810 | 904 | 966 | 1,011 |
| 60 s | 0 | 0 | 29 | 341 | 529 | 654 | 743 |

The native `--fade-sweep` replay passed 136 seeded cases for the
tone-striped layout at this nominal geometry.
For lengths 2–15 it placed a 20 s blackout at each word boundary (119
cases) and at 14 staggered offsets. Three further 13-word tests removed
60 s. The receiver recovered 1,397 DATA words and verified 680 physical
quiet slots. The new local CPU run finished the sweep. For the previous
layout the remote run reached its 240 s cutoff after 105 cases and the
local run finished all 136.

A single word cannot borrow time from neighbors. The separate
`--pass-fades` replay used a 225.28 s word with 44 copies at 6.25 Bd
and seed 471109. Payload 173 and all five quiet slots survived seven
cases covering the control, a 60 s outage at either end or the middle,
a central 120 s outage and two phases of the 2 s on, 5 s off relay.
Both sets isolate interruption tolerance with a known opening. They do
not measure blind acquisition probability or the complete satellite path.
See [pass duration and matching](matrix-satellite.md#pass-duration-and-matching)
for the separate live calendar selection.

#### Receiver cost and long fades

Each searched width has a separate onset cursor and address cache over the
same FFT history. Short calls can be acquired before the longest group fills.
For multi-layout profiles the receiver uses one clock hypothesis through
half a projection step of drift. Above that, an odd grid of three through
eleven includes zero and the configured extremes. Single-layout words keep
the original maximum of nine. The planner checks the
largest residual slip across **all** legal widths and charges for all
clock and frequency windows. For example, seven copies at 62.5 Bd and
±100 ppm use one clock at widths one through five and three clocks at
six and seven. Longer words leave fewer widths available.
Blind acquisition shares a calculation only when **every** tone of two
clock trials reads the same projected row. Tracked refinement retains
its full grid. On wide searches the CPU accumulates the six frequency
windows together, keeping separate powers, scores and cutoff checks.
Where the build and CPU support AVX2, the scorer prefetches later rows
and processes all six powers in parallel. Masked loads leave the history
at six floats per position. Other CPUs use the portable loop. The planner
budgets for the unfused trials. Individual words that take
hours or days keep a single search and their original history duration.

**Historical measurements for the earlier two-layout receiver.** These Release
CPU checks on a Ryzen 5 PRO 5650U, 12 logical processors,
24 receiver workers and 14.9 GiB RAM used two consecutive windows after
history fill. Values below are wall seconds inside receiver pushes per
second of incoming IQ. Every timed window advanced by exactly the input
length without a gap or exhausted search.

| Native blind listening case | Input per window | First | Second |
| --- | ---: | ---: | ---: |
| RS-44 Auto, 20 copies, one window | 1.024 s | 0.085 | 0.131 |
| TO-108 Auto, 29 copies, one window | 1.024 s | 0.131 | 0.179 |
| 7 copies, 62.5 Bd, six windows | 1.024 s | 0.083 | 0.098 |
| 40 copies, 62.5 Bd, six windows | 1.024 s | 0.628 | 0.738 |
| 66 copies, 62.5 Bd, six windows | 1.024 s | 0.674 | 0.887 |
| 33 copies, 31.25 Bd, 64 positions, six windows | 1.024 s | 0.289 | 0.329 |
| HF Auto 171 dB, 14,172.16 s word | 30.72 s | 0.250 | 0.254 |
| HF Auto 175 dB, 160,432.128 s word | 32.768 s | 0.026 | 0.026 |
| HF Auto 178 dB, 838,860.8 s word | 32.768 s | 0.031 | 0.032 |

Run `build/dev/test_matrix_interleave --timing` to exercise the
six-window cases. They use UTC acquisition, detector and tone capture,
the active clock grids and a ±291.16 Hz aperture for 32 positions or
±144.28 Hz for 64 positions. An earlier version
scored each frequency window separately. At 40 copies this cost 1.50
and 1.77 seconds per second, despite the initial fill appearing fast.
The portable combined scorer reached 1.18 and 1.33 at 66 copies during
a concurrent HF trial. The six-window table rows use AVX2 without that
concurrent trial. The difference includes the change in host load.
Do not count startup as steady listening.

These throughput numbers predate the seven-width receiver layout. They do not
qualify the current search cost. An earlier two-layout sweep called
`shared_satellite_plan` at each of seven linear LEO uplink centers, with Auto
relay gaps, 20 through 55 dB-Hz in 1 dB steps and 3, 8 or 13 dB reserve. Of 756 settings, 123 selected
seven-way interleaving. All used 32 positions and one search window.
`build/dev/test_satellite_interruptions --timing` checks the highest
estimated work found for each of the two relays in that subset,
RS-44 at 28 dB-Hz and TO-108 at 33 dB-Hz, both at 3 dB reserve.
Other profiles, receiver settings and station geometries can differ.

The HF checks use a timed window spanning whole decision intervals. A
10.24 s window was too short to reach even one 16.384 s checkpoint at
175 dB. A zero-progress window cannot establish throughput. At 178 dB
the native receiver ingested 6,711,017,472 samples before the two
measurements. Peak process RSS was 237 MiB. This was a blind listening
test with 9.71 days of simulated history, not a 9.71-day DATA decode.

```bash
for loss in 171 175 178; do
    window=30.72
    if [ "$loss" != 171 ]; then window=32.768; fi
    build/dev/matrix_simulation --link-auto --path-loss-db "$loss" \
        --oscillator crystal --rf-oscillator ic-7100 --shift 30000000 \
        --spread-preset hf-midlatitude-moderate --compute cpu \
        --at-reserve --quiet --quiet-window-seconds "$window"
done
```

Separate DATA trials used the same HF declarations at the planned
power, replacing the last line of options with `--arrival 2.23
--utc-clock-offset -5.75` and one blackout. At 171 dB and 3 dB-Hz,
`--path-gain 4500:1800:off` removed 30 minutes. At 175 dB and
−1 dB-Hz, `--path-gain 50000:14400:off` removed four hours. Each
accelerated native simulation recovered payload 173, scored its closing
quiet slot and recorded zero input gaps. These are individual channel
realizations. Neither two short timing windows nor one successful message
measures long-run reliability, GUI load or capacity on other hardware.

#### Coded MFSK device scoring

In Automatic, sustained CPU scoring or input pressure starts accelerator
discovery. Each eligible adapter uses the existing scoring lease, shared
worker budget and assignment ledger. A job contains the ready combinations
of arrival, address and clock. One claim covers all frequency windows of
each combination. CPU lanes pull from one end and devices from the other.
The rebalancer measures tile, transfer and completion costs, compares
against CPU progress and periodically retries devices that lost. A small
or short-lived search may run entirely on the CPU.

Up to 32 already available blind groups can share a round if their
address menus match and their projection phases agree. Each retains its
own UTC guard and clock hypotheses. The first passing group invalidates
later speculative results. Tracking and quiet decisions still run in
order. No group waits for new input to make a larger batch.

The Vulkan scorer mirrors the spectral ring and caches up to seven placement
banks per adapter using spare space after reserving the issue tile. New rows cross at most two ring segments. A new
capture invalidates reuse. For fixed-frequency groups on integral
projection hops, the shader advances a shared row table per clock trial
by each onset's exact row displacement. Hopping layouts retain independent
tables. One 128-thread workgroup per trial and window accumulates FP32
evidence and variance and reduces all 1,024 words, breaking ties in word
order. The CPU rechecks possible admissions, including the bright-row
test. Close window ties and continuation retry rankings retain
double-precision variance. The rebalancer audits
device samples against the host. Automatic repairs disagreeing work.
GPU only reports failure if required scoring fails. The device workspace
is 64 MiB including 1 MiB of headroom. If the full history cannot share
that space with one bank and one trial, the scorer gathers the exact
projected rows needed by each claimed batch directly into the same
device workspace. It retains every carrier window and clock hypothesis.
This can transfer a row more than once. Automatic can still score on the
host when even the minimum batch cannot fit.

Run `test_matrix_interleave --check-gpu` on a physical Vulkan device for
unbatched CPU, batched CPU, GPU and Automatic comparisons with identical
input. The seven- and nine-word DATA decisions and five physical quiet observations must
match for both one and six windows. `test_matrix_simulation --rolling-live-gpu`
checks device projection through short input pushes on the long HF path.
Both are registered when `DATAPUMP_TRIAD_VULKAN_REQUIRE_DEVICE` is enabled.
Use `--timing-auto` or `--timing-gpu` on the two blind listening probes
above to include routing and transfer. With `test_matrix_interleave`,
append `--stress` to a timing option to measure ten consecutive 1.024 s
intervals at 66 copies. These timing instructions and the throughput table
above describe the earlier two-layout geometry. Repeat them before applying
the numbers to the seven-width search. Processing debt adds time over the
interval and pays down past overruns with any spare time, starting at zero
after fill. This measures receiver pushes and excludes the GUI and capture.

**Earlier two-layout device measurements, 2026-12-25.** These measurements do
not qualify current seven-width search throughput. The stress test used the
same 860,762,112 word and frequency-window choices in the ten intervals
on each row. Times are wall seconds per incoming second after filling a
236.544 s history. All four runs ended with zero debt and no input gaps,
unexpected admissions or failed device audits.

| Host and scoring mode | Mean | Slowest interval | GPU share of choices | Device audits |
| --- | ---: | ---: | ---: | ---: |
| Ryzen 5 PRO 5650U and Radeon, Automatic | 0.667 | 0.898 | 0.077% | 26 |
| EPYC 9355 and Blackwell, Automatic | 0.0833 | 0.1434 | 33.69% | 211 |
| EPYC 9355 and Blackwell, GPU only | 0.0869 | 0.1390 | 100% | 377 |
| EPYC 9355, CPU only | 0.1003 | 0.1457 | 0% | 0 |

The local Ryzen used 24 workers, 14.9 GiB shared memory and the physical
Radeon Graphics (RADV RENOIR, Mesa 25.0.7). An earlier Radeon run with
the larger per-trial transfers averaged 0.817, accumulated 0.145 s of
debt over its first two intervals and cleared it during the third.
The small measured device share on this machine is consistent with the
CPU doing most of the work. Timing varies with host load and assignment.

The RunPod host allowed 13.6 CPUs, 26 workers and 233.8 GiB RAM. It had a
full NVIDIA RTX PRO 6000 Blackwell Server Edition (97,887 MiB reported,
MIG disabled), driver 595.112.07 and CUDA 13.2.86. The Release build
enabled CUDA and Vulkan. The MFSK scoring measurements used the Vulkan
FP32 shader. On that machine the earlier forced-device path wrote
1,194,335,496 map and index bytes and took 0.182 s/s. Sharing index
tables and moving ordinary variance reduction onto the device reduced
those writes to 43,596,824 bytes. Automatic overlapped host and device
scoring in 164 rounds and wrote 18,193,976 bytes. A previous iteration
before the close-tie check assigned 46.5% to the GPU and averaged
0.0764 s/s. These shares are measured outcomes, not fixed targets.

Device activity sampled by `nvidia-smi` every 200 ms **including fill**
averaged 2.4% (21% peak) in Automatic and 29% (49% peak) in GPU only.
Both peaked at 141 MiB of reported GPU memory. Those percentages measure
the whole probe, unlike the post-fill scoring shares. On both machines
the forced GPU parity test passed 34 host checks per window geometry.
The split-input HF check sampled 16 GPU cells in Auto on each machine.
It demonstrates access to the accelerator, not sustained GPU superiority
for small audio callbacks. No simultaneous multi-GPU machine was tested.
These are short service measurements, not an unattended endurance test.

**Balanced interleaver measurements, 25 December 2026 UTC.** On a second
full RTX PRO 6000 Blackwell Server Edition with the same driver, CUDA
version and CPU quota (188 GB host memory limit), the six-window,
66-copy stress case initially assigned just 3.24% of scores to Vulkan
and took 0.207 s/s in Auto. Issuing larger ready batches and sharing
assignment history across equal clock grids yielded the results below.
This comparison used the original seven-width 236.544 s aperture.

| EPYC 9355 with Blackwell | Mean s/s | Worst s/s | GPU scoring share | Audits |
| --- | ---: | ---: | ---: | ---: |
| Automatic | 0.1511 | 0.3286 | 52.25% | 160 |
| Vulkan only | 0.1748 | 0.3555 | 100% | 189 |
| CPU only | 0.1943 | 0.3537 | 0% | 0 |

Automatic issued 160 overlapping rounds. Device activity sampled every
200 ms including fill averaged 17.1% and peaked at 50%. Each mode kept
up over ten consecutive 1.024 s intervals. Forced GPU parity on the
seven- and nine-word cases passed 466 sampled comparisons on each of
Blackwell and Radeon.

The same seven-width stress geometry on the local 5650U accumulated
4.95 s of backlog in 10.24 s (1.484 s/s). This was the earlier search
before the current public history bounds. In the subsequent 24-worker
Automatic run on the 5650U and physical Radeon, all ten intervals kept
up (0.772 s/s mean, 0.965 worst, no debt, 34 clean audits, 0.43% of
scoring on the GPU). These measurements are from earlier wire and receiver
layouts. None qualify the current receiver's full multi-width search cost.

A subsequent four-width run on a full RTX PRO 6000 Blackwell Server Edition
(97,887 MiB, MIG disabled, driver 595.112.13, CUDA 13.2.86) with an EPYC
9554, 27.2 CPU quota, 54 workers and 188 GB RAM limit took 0.106 s/s mean
and 0.243 worst with zero debt. The Vulkan FP32 path handled 54.15% of
scoring, with 135 clean audits, 91 overlapping rounds and 23,622,364
mapped bytes during the ten intervals. Whole-probe device utilization
averaged 10% and peaked at 32% including fill. These separate stress
tests concern a single calendar. See [validation](validation.md#matrix-interleaving-and-shared-gpu-scoring-25-december-2026-utc)
for the satellite receiver searching several calendars together.

#### Equal-airtime interleaving checks

These long-word checks use a different geometry from short satellite
coded MFSK. For recurring interruptions on a linear transponder, see
[Relay gaps](matrix-satellite.md#relay-gaps) and the
[satellite replay cases](../_ref/satellite/Astra-6.3/relay-interruptions.md#native-recovery-checks).

At the 180 dB reserve point (−9 dB-Hz), one-, two- and four-visit geometry
all recovered DATA and confirmed one scored quiet slot for propagation
seed `58111` at +5.75 s UTC clock mismatch. The four-visit Auto geometry
and the one-visit control also recovered and closed with seed `58121` at
−5.75 s. That case blacked out 4,096 seconds of DATA, doubled signal
power for another 4,096 seconds and added three broadband bursts of
30–80 ms at +45 to +55 dB above the background, including one in the
quiet interval. These runs matched the declared channel and oscillator
models and used independent fresh background noise. The arrival was
3.17 seconds in a 10.24-second blind arrival window. Both passing
geometries are evidence of tolerance to this specific combination.
An unrelated-key run with the same impairment schedule and seed `58151`
admitted no DATA or completion within the bounded arrival window.
An unrestricted Auto run with seed `47117` and −5.75 s UTC mismatch
recovered DATA at the reserve and closed on physical quiet.

On a Ryzen 5 PRO 5650U, the impaired four-visit simulation took 199 s wall
time. Rolling projection and trajectory scoring accounted for about 14 s
and 3 s respectively. A separate detector-on, one-worker noise capture
scored both 20.48-second continuation windows without gaps at 0.55–0.79
receiver seconds per input second while other jobs were running. It
admitted no DATA and peaked at 215 MiB resident memory. A repeat on one
pinned logical CPU at the opposite capture clock offset scored the windows
at 0.545 and 0.601 s/s without gaps, at 227 MiB peak resident memory.
This distinguishes blind continuous service after the first aperture fills from total
accelerated simulation time. The planner caps interleaving at 3.0 on its
hardware-independent work scale (relative to nominal 62.5 Hz reference).
The 180 dB example quotes 2.75 on that scale. Model estimates and bounded
native trials do not establish field sensitivity equivalence, storm
tolerance or a full-day false-admission rate.

```sh
build/dev/matrix_simulation --link-auto --path-loss-db 180 --at-reserve --experimental-daily-carrier \
  --oscillator crystal --rf-oscillator ic-7100 --shift 30000000 \
  --spread-preset hf-midlatitude-moderate --seed 58121 \
  --arrival 3.17 --utc-clock-offset -5.75 --arrival-window 10.24 \
  --workers 4 --compute cpu --no-detector \
  --path-gain 4099.17:4096:off --path-gain 65539.17:4096:3.01029995664 \
  --impulse 4050.2:0.03:45 --impulse 70050.4:0.08:55 --impulse 131095.6:0.05:50
```

The earlier day-scale prototype used 2 mW, 180 dB loss and −160 dBm/Hz,
with supplied timing, aligned carrier and stationary 0.1 Hz spread. It
illustrated bounded accumulation under different conditions. Deep diffuse
fades can make required airtime grow roughly as the inverse square of
received power at low SNR. Weighted accumulation over short coherent
sections remains a candidate for reducing the current airtime. The gain
depends on stable short-term channel statistics and must be qualified with
a blind search and representative carrier wander. [Long-duration findings](../_ref/algorithms-matrixModem/fsk-long-duration.md) ·
[Post-detection integration](https://www.sciencedirect.com/science/article/abs/pii/S0165168423002694) ·
[Finite-energy fading-channel analysis](https://arxiv.org/abs/1507.03843)

#### Long-hold Vulkan scoring checks

A native zLab build ran on two full RTX PRO 6000 Blackwell Server Edition
GPUs with driver 595.112.07 and an EPYC 9554 host. A forced Vulkan run of
the compact 4 × 400 moving profile scored all 9,920 trajectory hypotheses
and recovered the same DATA and physical quiet as the CPU control. The
compact run took 6.64 s with Vulkan and 5.18 s on the CPU.

The exact 180 dB profile at reserve (−9 dB-Hz), with four worker lanes,
matched all 1,291,584 trajectory hypotheses across CPU, Auto with one
adapter and Auto with two adapters. Each quiet capture advanced both
20.48-second windows completely with no gaps or admissions. Auto with one
adapter scored 9,928 trajectory hypotheses on the GPU. Auto with two
scored 28,912 and each adapter contributed. All 36 dual-adapter host
audits agreed. The dual Auto windows took 0.122–0.123 receiver seconds per
input second versus 0.172–0.174 with the direct CPU route. The single
adapter run had similar window times, including a window with no GPU
trajectory work. The timing comparison also changes CPU path scheduling
and uses fresh noise, so it does not isolate a GPU speedup. Peak RSS was
370 MiB for CPU and 495 MiB for dual Auto on this host.
Forcing the same energy search onto both devices scored all 1,291,584
trajectory hypotheses and all 1,299,396 energy hypotheses without gaps or
admissions. The forced Vulkan windows took 0.317–0.318 s/s, slower than
the direct CPU route on this host.

Unrestricted Auto at the same reserve, with propagation seed 47117,
3.17-second arrival and −5.75-second capture UTC mismatch, recovered DATA
and scored physical quiet in 171 s wall time. It evaluated all 270,816
trajectory hypotheses for the observed decisions. Vulkan scored 1,112
of those hypotheses. The two adapters completed 628 and 652 energy
hypotheses overall, including the stationary search, and all 12 host
audits agreed.

The sandboxed zLab worker also ran the Console at the declared nominal
power with text `t`. It displayed `Sim 1/1 words · closed · 2 GPU total`.
Matrix Processing showed 1,112 of 208,320 trajectory hypotheses on Vulkan,
with one scoring assignment from each physical adapter. These physical
tests used an explicit Vulkan deployment. The combined CUDA and Vulkan
selection in automatic deployment was verified by the deployment shell
checks.

#### Parallel long simulation checks

On a Ryzen 5 PRO 5650U, the same nominal 180 dB capture with seed 47117,
3.17 s arrival, −5.75 s capture-clock mismatch and the default 24-worker
budget went from 160.90 s to 34.87 s. Both runs consumed 839,404,523
samples, evaluated 270,816 trajectory and 272,454 total energy hypotheses,
recovered DATA and completed one physical quiet slot. Whole-process CPU
use averaged 1.09 cores before and 7.72 after. Rolling projection wall
time went from 11.79 s to 3.27 s. Trajectory wall time was 1.80 s before
and 2.11 s after in that pair. In the new run serial phase preparation took
8.82 s, parallel rendering 19.94 s and all receiver pushes 6.06 s.
These intervals describe the simulator. They do not require a faster
capture clock or change the live acquisition or waveform budget.

The same zLab host ran both revisions on an EPYC 9335 with a 27.2-core
quota, a default budget of 54 receiver workers and two RTX PRO 6000
Blackwell Server Edition GPUs. The hosted Console's nominal 180 dB `t`
simulation went from 130.97 s to 17.40 s. Average process CPU use rose
from 1.06 to 9.70 cores. Both runs recovered and closed one word, projected
1,639,420 cells and scored 208,320 carrier trajectories. Both GPUs
completed three scoring assignments in each run. The 250 ms device samples
were at most 3% utilization. Carrier-trajectory scoring was 0.366 s before
and 0.204 s after.

The matched native nominal run went from 128.10 s to 14.85 s. Both runs
recovered DATA and scored physical quiet over 839,404,523 samples with
270,816 trajectories and 272,454 energy hypotheses. The new run averaged
11.49 CPU cores, compared with 1.06 before. It took 7.96 s to prepare the
seeded phase stream, 3.66 s for parallel rendering and 2.94 s for receiver
pushes. Projection accounted for 2.10 s of receiver time, down from 11.11 s.
Serial phase preparation is now the largest interval in this native run.
The unrestricted reserve test at −9 dB-Hz, limited to four workers on
the same host, recovered DATA and quiet in both revisions with the same
search coverage. Its wall time went from 129.45 s to 39.52 s.
A separate 54-worker noise-only run preserved its 1,291,584 trajectory
hypotheses and advanced both scored windows without gaps or DATA admissions.
The measured receiver time over those windows was 0.027–0.028 seconds
per capture second, compared with 0.030–0.031 before. That quiet probe
feeds the receiver with its own noise generator and excludes noise creation
from the measured continuation windows.

#### Dual Blackwell simulator and rolling projection

A matched zLab trial used two full RTX PRO 6000 Blackwell Server Edition
GPUs, NVIDIA driver 595.112.07 and an EPYC host with a 54.4-core quota.
The three-core worker was pinned to one hardware thread on each of three
physical cores on one NUMA node. The nominal 180 dB Console replay of `t`
ran in 72.14 s before GPU rendering. Batched GPU rendering reduced it to
25.95 s. Comparing solo and multiple adapters and overlapping the next
slab's phase preparation brought two fresh-noise runs to 21.74–21.94 s.
The full-quota comparison went from 24.31 s to 19.18 s. On three cores,
the CPU-only control was 72.60 s before and 72.31 s after the first
acceleration change. The GPU renderers completed 834,140,245 of the
839,383,125 received samples in each overlap run. Each run recovered DATA
and scored physical quiet, with the same 1,639,420 projected cells,
208,320 trajectory hypotheses and zero input gaps. One three-core overlap
run averaged 16.4% and 17.3% graphics/compute engine activity across the
two devices, with one-second peaks of 30% and 31%. The matched baseline
reported 0% whole-percent samples on both devices.

The matched forced Vulkan FFT projection took 4.39 s in the first native
180 dB replay and 3.35 s after introducing the subgroup median shader and
the overlapped renderer. The ordinary sort remains available on compatible
Vulkan devices without suitable subgroup shuffle support.
Strict deterministic checkpoints on both cards matched the CPU power to
within one Q12 unit on the ordinary and moderate-blocker fixtures. Exact
silence stayed zero and subfloor noise agreed with the CPU divisor rule.
A severe blocker caused the entire checkpoint batch to return to the CPU
before committing any increments. The wider acquisition tests and real HF
delivery rates are still separate from these device checks.

For the cooperative shader, the first two floating conversion splits
produced results on these Blackwells that matched an uncompensated FP16
emulation, with maximum moderate-blocker error 0.00326538 in normalized
checkpoint power. Explicit integer-bit rounding in the FP16 split restored
the correction. The fixed shader matched the Vulkan FFT's maximum ordinary
and moderate-blocker error of 1.52588e-5 against the CPU on both cards and
kept the subfloor, severe-blocker and fragmented-batch checks. Vendor
matrix arithmetic need not follow a CPU emulation in its accumulation
and rounding. [Blackwell numerical models](https://arxiv.org/abs/2512.07004)
· [Compensated matrix arithmetic](https://doi.org/10.1177/10943420221090256)

On a second dual Blackwell pod, three-core native 180 dB runs with the same
propagation seed and fresh background took 21.80 s with forced Vulkan FFT
and 20.72 s with forced Tensor projection. Projection took 7.47 s and
6.32 s respectively, and each device route committed 1,561,008 rolling
cells. Both runs searched 270,816 carrier trajectories, recovered DATA and
scored physical quiet. Across 80 complete 250 ms samples per card, the
native NVML Tensor counter averaged 0.00101% and 0.00674%, peaking at
0.00854% and 0.02796% with Tensor projection. Forced FFT read 0% in 84
samples per card. These are activity measurements across the entire
simulation. Whole-percent `nvidia-smi dmon` displayed zero for these loads.
[NVML device metrics](https://docs.nvidia.com/deploy/nvml-api/620/api/group__nvmlGpmEnums.html)

The final guarded Automatic worker ran two nominal Console trials on a
third dual Blackwell pod, with one hardware thread per selected physical
core. They took 19.89 s and 19.15 s. Each recovered `t` and scored physical
quiet with the same input length, rolling cell count and trajectory
coverage as the original hosted trials. Automatic committed 172,800 and
166,464 Tensor-projected cells across both adapters, with 19 and 17
successful sampled CPU checks. Both runs also used ordinary Vulkan FFT.
The nominal runs' largest Tensor activity sample was 0.00424%. The native
fresh-noise reserve trial at −9 dB-Hz also recovered DATA and one physical
quiet slot in 19.88 s. It committed 137,968 Tensor cells, passed 14 CPU
checks and admitted no wrong DATA. None of these three trials needed a
rolling CPU reference replay or withdrew a device result. The 19-second
trials ran on a different host from the same-host 72.14 versus 21.74–21.94 s
comparison.

#### CPU-only and GPU-only on the same host

On 11 December 2026, the nominal 180 dB Console simulation of `t` at
revision `07ae6b64` ran on one EPYC 9554 host with two full RTX PRO 6000
Blackwell Server Edition GPUs (driver 595.112.07).
At the 47.6-core quota (94 workers), two interleaved runs per mode took
19.23–19.69 s in **CPU only** and 26.36–28.49 s in **GPU only**. The
respective receiver intervals were 4.53–4.96 s and 12.16–13.15 s. GPU only
rendered every sample and sent all 208,320 carrier trajectories to Vulkan.
The trajectory stage took 6.90–6.96 s versus 0.16–0.18 s on the CPU.
At this revision, the Console's GPU-only mode still admitted CPU rolling
projection based on measured cost. Every run recovered DATA and scored
physical quiet with identical sample, rolling-cell and hypothesis counts.

Pinning the worker to one hardware thread on each of three physical cores
on that host gave 86.32 s on CPU only and 28.05 s on GPU only. The receiver
took 11.60 s and 13.83 s respectively. Channel and noise rendering took
65.67 s and 8.59 s, which accounts for the whole-simulation gain with
three cores. These were single trials at each setting with fresh noise.

A separate matched full-quota native simulator comparison used transmit word
173 and propagation seed 1, with fresh noise for each run. CPU only
took 18.95 s, forced GPU FFT took 31.31 s, and forced GPU Tensor projection
took 24.79 s. Both GPU routes rendered all samples, scored all trajectories
on the devices, and projected 1,560,912 of 1,639,420 rolling cells on the
specified GPU backend. The remaining 78,508 cells were outside eligible
checkpoint batches. Host oscillator and entropy preparation and receiver
checks still ran on the CPU. The FFT and Tensor projection stages took
4.33 s and 4.49 s respectively, so the whole-run difference does not
measure a speed advantage of the Tensor projection kernel.

#### GPU-only placement in zLab

A separate hosted zLab witness on 11 December 2026 used the same 180 dB
Console simulation of `t`, fresh noise, and a native worker built from
`f28df5cf` with GPU-only checkpoint staging. On an EPYC 9554 pod with a
54.4-core quota and two full RTX PRO 6000 Blackwell Server Edition GPUs
(driver 595.112.07), both adapters processed work. They rendered all
839,383,125 simulated samples and committed all 1,639,408 complete rolling
cells on the GPUs (1,142,272 Vulkan FFT and 497,136 Tensor). The remaining
6,229 IQ samples did not fill a checkpoint. Vulkan scored all 208,320
carrier trajectories. The CPU performed 69 sampled Tensor checks and
needed no reference replay. The worker recovered `t`, scored physical quiet,
and recorded zero input gaps. The single run took 24.85 s from Run, with
11.36 s in the receiver. It verifies placement on this hardware and profile.

The 154 dB Console simulation of `t` also verified short-profile routing
at 6.25 symbols/s and 6.25 Hz spacing. The updated worker ran CPU only and
GPU only on the same EPYC 9355 pod with a 27.2-core quota (54 workers) and two
full RTX PRO 6000 Blackwell Server Edition GPUs with driver 595.112.07. Both
runs received `t` and scored quiet with 68,332 samples, no gaps, 17,262
energy hypotheses and 8,838,144 coherent word scores. GPU only processed
all 5,905 projected FFT rows on Vulkan and assigned all energy and coherent
scores to both GPUs. It checked 12 results on the CPU and withdrew none.
CPU only projected 6,346 rows. Each run used fresh noise, and the arrival
fit changed projection work. The short simulator rendered on the CPU in
both runs. This fixture exercised coarse scoring. It had no CUDA fine search.

#### Simulator scaling on the 180 dB Console case

The updated simulator prepares the next multi-block phase slab while the
current slab renders on the CPU or GPU. One producer still generates seeded
oscillator phase in capture order. Automatic compares whole slab service,
including any phase preparation the renderer could not overlap. CPU fading
evaluates the original Catmull–Rom covariance normalization as a precomputed
polynomial. The sample clock, delay support and fresh cryptographic background
noise are unchanged.

On the Ryzen 5 PRO 5650U with 12 logical threads and no compatible GPU exposed
to the worker, the Console's 180 dB `t` run went from 35.37 s to 27.87 s in
CPU only and from 36.12 s to 28.35 s in Automatic. The CPU-only phase time
outside rendering went from 8.50 s to 1.34 s. Staging one next phase slab
raised peak simulation buffering from 16.00 MiB to 24.02 MiB. Both modes
received `t` and closed on physical quiet, with 839,383,125 samples, 208,320
carrier trajectory hypotheses and no input gaps in each run.

On one EPYC 9554 RunPod host with a 54.4-core quota, 108 software workers and
two full RTX PRO 6000 Blackwell Server Edition GPUs (driver 595.112.07),
two fresh-noise runs per mode compared the `72e0a3a1` worker with these
changes. Times run from pressing **Run simulation** to the computed result.

| Compute | Baseline (s) | Updated (s) |
| --- | ---: | ---: |
| CPU only | 24.45–25.60 | 22.19–22.36 |
| Default (fastest) | 18.33–18.63 | 17.23–18.66 |
| GPU only | 23.68–25.16 | 20.38–24.40 |

GPU-only carrier scoring fell from 6.05–6.16 s to 2.30–2.36 s, with all
208,320 carrier hypotheses on Vulkan in both revisions. Its complete receiver
averaged 10.36 s before and 7.36 s after. GPU render times varied from
8.23–8.98 s before to 8.60–12.31 s after, so the full GPU-only ranges overlap.
Default stayed fastest on this host, with overlapping baseline and updated
ranges. Default scored 912 of 208,320 carrier hypotheses on Vulkan in each
run. The full CPU carrier search took 0.21–0.26 s, so this stage still favored
the CPU on that allocation. All 12 runs processed 839,383,125 samples,
evaluated 209,580 total assigned energy hypotheses and received `t` with
physical quiet and no gaps.
The timing differences measure this profile on the tested hardware.

The same pod also ran one pair per mode pinned to three distinct physical
cores on one NUMA node (six software workers). CPU only went from 64.56 s
to 52.90 s, Default from 17.50 s to 18.11 s, and GPU only from 21.77 s to
17.28 s. GPU-only carrier scoring changed from 6.82 s to 2.25 s. Both
Default runs rendered 837,285,973 of 839,383,125 samples on the GPUs.
All six runs preserved the same search coverage, `t` payload and physical
quiet completion. This allocation check is one fresh-noise run per revision
and mode.

#### Preferred FSK rates in Auto

The Console uses the shared link planner for presets, edits and loaded
commands. It first resolves the ordinary or rolling reference with its
RF dwell calendar. It considers one-cell alternatives, then compares
coded MFSK at each eligible cadence. The entered reserve remains a
minimum. Explicit waveforms, Sub9, wide IF, automatic receiver tuning,
experimental daily motion and unsupported channel declarations keep
their dedicated paths. The table below describes the original 62.5 Hz
and 125 Hz coded spacing families.

| Symbols/s | Time on one keyed selection | 16 ms looks | Projection step | Acquisition step |
|---:|---:|---:|---:|---:|
| 62.5 | 16 ms | 1 | 4 ms | 4 ms |
| 31.25 | 32 ms | 2 | 8 ms | 8 ms |
| 15.625 | 64 ms | 4 | 8 ms | 8 ms |
| 6.25 | 160 ms | 10 | 8 ms | 16 ms |

Satellite Auto also opts into a **31.25 Hz, 64-position** candidate
on non-hopping HF Best links. The native planner also supports this
comparison with spread off. Ordinary Console Auto retains its existing
choices. These additional profiles use 32 ms looks. One, two, four,
five and ten looks give 31.25, 15.625, 7.8125, 6.25 and 3.125 Bd.
Longer holds can use 20, 40, 80 or 160 looks. The projection step is
8 ms with one look, 16 ms with two through ten, and 32 ms above ten.
Acquisition steps by one projection below ten looks and a tenth of a
symbol thereafter. The longer observation separates adjacent tones.
It also halves the maximum symbol rate. The
[matched study](../_ref/satellite/Astra-6.3/matched-spacing.md) describes
the search, trade-offs and current qualification limits.

For each rate, try whole copy counts from 1 through 256. Keep the
shortest scheduled ten-bit word among qualifying preferred rates,
breaking ties by emitted energy then faster cadence. An already
preferred reference only changes for a lower cost in **both** measures.
For the original families, when necessary try 320, 640, 1,280 and 2,560 ms per selection in
that order, with 16 ms projection steps and ten starts per symbol.
Each symbol must still fit the selected dwell. Delay, Doppler, guard
bands, clock uncertainty and the cost of the complete search constrain
the choice. A change of cadence or Auto dwell can increase elapsed
time even as the signal improves.

Compare mean scheduled DATA time and integrated RF energy per ten bits
at the same power. The target for each is **6 dB** (3.981 times the
viable reference). Coded MFSK may go up to **9 dB** (7.943 times)
when it at least halves tone residence. The link estimate calls out
this extra allowance. For fixed HF Auto the five-word protection
exception above can exceed both relative targets. Packed words include ramp energy and physical
retune guards. Rolling energy integrates squared gain. The reserve
calculation excludes untransmitted signal. A failed reference cannot
veto an otherwise viable coded plan by its quoted duration. The
estimate flags the missing comparison in this case.

Estimated acquisition work must fit the nominal fast-link budget or
stay within 15% of a more demanding viable reference. One-lane DSP
workspace without diagnostic plots must fit twice that reference.
The [extended Console search](#cross-word-interleaving-for-coded-mfsk)
can use three times the reference to retain the longer history. A
full fixed HF page uses the nominal work budget and actual workspace
admission in place of relative cost ceilings. Without a viable
reference the nominal work budget applies. Live
admission separately charges workers, source buffers, detector and
tone scope. The ordinary coded word is bounded to 2²⁷ IQ samples. When neither
the detector nor guarded carrier diagnostics need the original IQ,
the receiver keeps spectral history and only the raw overlap needed
for the next projection.

**Extended HF holds.** A blind page can also use 100 and 120 looks
between the 80- and 160-look choices. When the shorter holds cannot
carry the span, the planner tries 320, 640 and 1,280 looks, then
2,560, 5,120 and 10,240. Each look still contributes a full 16 ms
FFT. Above 160 the bank stores 80 completed sliding sums per tone,
so doubling the hold doubles the exposure without doubling the stored
rows. At 80 looks and above, extended blind Auto uses the spectral
detector without retaining a page of raw IQ for phase plots. The
longest supported 64-bit placement is 256 copies of 32 tones of
10,240 looks each, up to five such words per span. On 32-bit builds
the longer holds are limited to 2²⁹ samples per word and a complete
span must fit the 32-bit 48 kHz playback counter.
These are representation limits. They do not establish receiver capacity.

The long-page clock grid covers the entire declared error. The planner
prices centered slip, acquisition spacing, rounding to stored rows,
delay and the keyed transition loss. The long spectral search uses
the larger of 1.5 projection steps and 1/24 of a symbol. For a missed opening the
receiver applies each trial clock to the unobserved interval as well.
For example, a 100 ppm difference over one day moves the inferred start
by 8.64 seconds. The receiver compares a whole tone of candidate
starts before choosing an opening. For 81.92 s and 163.84 s tones,
it budgets 50 and 94 UTC addresses respectively, including the timing
guards. A partial match in an earlier part of the tone cannot commit
before the competing starts in that group have been scored.
See the [HF checks and limits](validation.md#matrix-hf-pages).

**Coded MFSK.** Each symbol carries one independently permuted
label on 64 positions spaced by 31.25 Hz, 32 spaced by 62.5 Hz or 16
spaced by 125 Hz on wider compatible channels. A keyed shuffle interleaves copies of 32 label
equations over the 1,024 possible words. Every occurrence has its own
frequency permutation. Eligible full groups also use
[cross-word interleaving](#cross-word-interleaving-for-coded-mfsk).
Adjacent symbols may coincide naturally. There
is no repeating pair, per-symbol oscillator reset, filler or extra gap.
All positions make whole baseband cycles per symbol and share a phase
reference across successive DATA words. RF dwell edges retain the
ordinary physical guards and ramps. Fake FHSS represents a radio
following the same keyed channel sequence at each end. The receiver
works in the resulting audio passband. Both ends need compatible
software and matching declarations. Non-default look counts enter the
keyed schedule domain. Ten looks retain the original schedule for the
same geometry. The simulation report distinguishes
`coded_mfsk`, `fsk_rate_hz` and `tone_positions` from the base lattice.

<a id="tone-transitions-and-occupied-spectrum"></a>

**Tone transitions and occupied spectrum.** Console and Satellite Matrix
use the same per-tone keyed quarter-turns. They travel with each logical
tone through interleaving. The transmitted neighbors determine each
smooth join, including repeated frequencies with different phases and
joins between words. An integrated quintic frequency change and a signed
shortest phase rotation meet both endpoint phases at constant envelope
without extending a symbol. No extra fields, known preamble, length,
response or termination signal are sent. Keep both peers on the same
planner version. The chosen timing, copies and layout can change.

Consecutive tones may draw the same phase. A repeated frequency can
also require a phase rotation. Preserve the [independent phase assignments](../_appraisal/matrixModem-FSK.md#keyed-phases-and-interleaving)
in both cases, including when the receiver scores only energy.

For SSB, all radios use adaptive transitions. The frequency change starts at
1.5 ms and uses the longest applicable width below.

| Tone duration | Frequency change | Width |
| --- | --- | --- |
| At least 32 ms | At least 250 Hz | 3 ms |
| At least 64 ms | At least 1 kHz | 6 ms |
| At least 64 ms | At least 500 Hz with either tone ≥750 Hz from grid center | 6 ms |

Where two keyed phases differ, the rotation also changes instantaneous
frequency. Measure the distance in Hz from the midpoint
of the two tones to the ±1,400 Hz edge in the direction of rotation.
Allow 1.5 divided by that distance in seconds for a quarter-turn and
2 divided by it for a half-turn. Coded MFSK rounds up to a supported
width satisfying both guards. Uncoded SSB profiles use the continuous
rotation duration, extended as necessary for the 3 and 6 ms jumps.

Longer transitions spend less time on the exact tone. For coded MFSK
Auto charges the full modeled projection loss before accepting a plan,
including after cyclic outages. The model averages the in-phase response
over ordered tone pairs on the selected grid and all 16 phase pairs.
It credits no unmeasured transmitter gain. Playback keeps the quoted
shape regardless of radio, drive or spare reserve. See the
[paired trials and their limits](validation.md#matrix-transmit-energy).

At 62.5 symbols/s a fixed 3 ms trial with alternating half-turns on the
lowest manual tone gave only 24.1 dB of integrated attenuation. A 6 ms
rotation cost about 1.82 dB in flat-tone projection for alternating
opposite edges and phases. A fixed 4.5 ms rotation missed the wanted
word under a 20 dB stronger station, four erased tones and a half-turn
on return. The adaptive rotation recovered the word and closing quiet
at the original threshold, with little margin in that particular test.

Both halves of a word join use the actual adjacent tones, including
continuous random DATA. The 48 kHz audio center advances across words
even with fractional tuning. Finite unguarded bursts taper for 4 ms
inside each end, capped at one sixteenth of a tone for manual profiles.
Guarded hops retain the existing RF ramps and silence.
A simulated obstruction mutes the affected samples after waveform
generation. The neighboring tones still follow the transmitted phase.
Long SSB holds retain their repeated interior cell. Only the actual
tone boundaries need adaptive phase and frequency corrections. Never
replay the transition on every cell of a long hold. Calibrated playback
uses the same corrected samples for the power estimate and output.
Sub9 draws a keyed phase at each placement. One IQ sample already
spans 390.625 ms, so millisecond SSB ramps cannot be represented there.

`test_matrix_audio --hf-fsk-spectrum` measures two-word bursts of
generated DATA with at least one second of zero padding at each end
and no analysis window. It compares integrated power outside ±1.4 kHz
with power inside, and separately compares the strongest outside and
inside 6.25 Hz bands. It also checks energy beyond ±2 kHz where sampled.
IQ uses both frequency signs and real audio uses the positive half.
The 202 IQ and PCM checks cover all three coded grids at one, two,
four and ten looks and the nine non-Sub9 manual grids at one cell per tone.
They exercise keyed DATA, extreme frequency and phase changes, 400 ms
FHSS guards where hopping is supported and 113-frame PCM chunks.
The reference is the DATA center on one RF setting. The test does
not collapse a hopping radio's total
RF span into that interval.

In the earlier common-phase 8.192 s, 62.5-symbol/s coded bursts, integrated out-of-band
power relative to in-band power changed as follows.

| Generated DATA | Abrupt changes | Shaped changes |
| --- | ---: | ---: |
| Keyed IQ | −31.73 dB | −43.58 dB |
| Alternating outer tones, IQ | −23.45 dB | −32.75 dB |
| Alternating outer tones, real audio | −25.55 dB | −33.01 dB |
| Alternating outer tones, IQ beyond ±2 kHz | −29.09 dB | −50.30 dB |

In the shorter two-word check, projecting each actual symbol onto
its original flat tone and summing squared magnitudes at matched
energy cost 0.035 dB for keyed coded DATA and 0.118 dB at alternating
edges. Fast manual DATA cost 0.061 dB keyed and 0.173 dB for alternating
edges with half-turns. These are waveform comparisons, not measured
changes in receiver threshold. In a separate 224-case single-word
manual IQ check at 62.5 symbols/s (four starting positions, 14 ending
positions and four relative phases), the worst integrated ratio was
−27.43 dB, with −40.43 dB beyond ±2 kHz.

Before the extension to rolling holds, 21 partial-word 48 kHz
audio excerpts covered keyed tones, alternating edges with half-turns
and repeated half-turns at the lower edge. These used the wide-offset
pool at 62.5 Hz spacing (16, 32 and 64 cells at 32 kHz IQ, 48 at
8 kHz) and 125 Hz spacing (32 and 64 cells at 32 kHz IQ, 32 at 8 kHz).
The worst integrated ratio was −31.80 dB over a 2.048 s excerpt.
Those excerpts used abrupt changes at hold boundaries.

The 26 dB design target follows the bandwidth definition in
[47 CFR 97.3(a)(8)](https://www.law.cornell.edu/cfr/text/47/97.3)
and the 2.8 kHz limit for the emissions specified by
[97.305(c)](https://www.law.cornell.edu/cfr/text/47/97.305) and
[97.307(f)(3)](https://www.law.cornell.edu/cfr/text/47/97.307).
Software checks cannot certify the complete RF emission. The optional
Auxiliary center is 1,500 Hz above DATA. In a 1.024 s 40 W composite
with 2 mW DATA the DATA-centered interval gave about −10.4 dB. Moving
the measurement center up 125 Hz to include both pilots and Auxiliary
gave −26.84 dB. A 10.24 s 1,500 W example gave −28.06 dB with a blank
call and −27.46 dB with `blah` at that center. With 4 W DATA and only
the +3 dB Auxiliary beacon, a 1.024 s example gave −36.50 dB at a
measurement center 250 Hz above DATA. No transmitted frequency moved.
The limited margin with both pilots depends on beacon contents, duration and
measurement placement. Radio filters, keying transients and amplifier
distortion require measurement at the transmitter output.

**Receiver.** On the 8 kHz IQ stream the native CPU projects 128 samples
coherently at a time on a 256-point FFT for the original coded families.
The 64-position receiver projects 256 samples on a 512-point FFT. Its
frequency step is 15.625 Hz. The half-bin and guarded search boundaries
are therefore 7.8125 and 15.625 Hz. The full ±19 bins reach ±296.875 Hz.
A wider required search excludes that candidate. The numerical examples
below use the original 16 ms family unless otherwise indicated. Overlapping start hypotheses share
projections. A single symbol sum uses disjoint looks of one timing
phase. The narrow search considers adding complex coefficients before
squaring when carrier uncertainty spans at most half a cycle from the
center over one symbol, with at most 0.2 rad RMS oscillator diffusion.
For example, ±2.15 Hz costs at most 0.344 cycles in 160 ms. Doppler
spread enters the lag covariance separately. Within these bounds the edge
of the carrier interval gives the weakest coherent response. Compare its
predicted energy requirement with
adding the separate 16 ms powers, including the detector's correction for
the number of looks. Use power addition outside the bounds or when it wins.
The planner still charges timing, delay and dwell losses before accepting
the requested reserve. Above 15.625 Hz combined uncertainty
the projection also includes the adjacent ±31.25 Hz half-bins.

For a carrier radius above 31.25 Hz or a measured slew declaration,
each 16 ms look covers the whole offset window, with up to 19 bins
on each side (±593.75 Hz). For radii above 31.25 through 62.5 Hz, compare
the worst-case finite-window response for five and seven bins, including
the correlated noise and overlap between positions. Five bins suffice
when their response wins. Near the outer edge seven can recover enough
additional signal to win, as on HF Worst at a 62.28 Hz radius. The
selected width also determines the saturation allowance and filter guard.
This requires a bounded slew and at most
100 ppm clock error. An offset-only declaration cannot supply a slew.
The automatic guarded center is 1,850 Hz through ±500 Hz and 1,900 Hz
for the extended range. Explicit carriers remain fixed.
The full spectral window, Doppler allowance and 50 Hz filter guard
must fit 250–3,500 Hz audio and ±1,650 Hz IQ.

Beyond ±500 Hz a single broad sum can count a strong Auxiliary line
in many possible DATA positions. The receiver keeps that full moving
window and also scores five overlapping nine-bin windows on the same
short-look FFT. Each has separate history and measured row statistics.
The center trial can remove nominal guard carriers outside its DATA
support. Other trials keep the original spectrum. All trials share
the same erasures. Planning charges the additional scoring work, storage
and six-way threshold and retains the full-window sensitivity estimate.
Using the extra trials on narrower links changed existing VHF/UHF Auto
choices and displaced a useful weak-signal FHSS prediction, so those
links retain the original single window and prediction retry.
After admission, the receiver aligns the
interior spectra of each decoded symbol and reports the aggregate peak
in 31.25 Hz steps (15.625 Hz for 64 positions). Automatic can use Vulkan
projection and [shared CPU/GPU scoring](#coded-mfsk-device-scoring).

**Persistent in-band signals on a fixed dial.** Short coherent symbols
with 32 or 64 tone positions and at most ten looks reuse the receiver's
existing projections to estimate interference at each physical frequency.
Only disjoint symbols train that estimate. An extra symbol of delay keeps
overlapping arrival trials out of their own reference. When a narrow peak
persists above the typical background, the receiver discounts positions
that have stayed loud and limits the contribution of new peaks. A gap
clears the estimate. The receiver still evaluates every position and uses
the conditioned powers for both scoring and the conditional moment check.

This automatic receive operation leaves the waveform, format, acquisition
cutoff and quiet-slot requirements unchanged. RF hopping, wide searches,
16-position symbols and long holds retain their existing processing.
The [fixed-dial checks](../_ref/satellite/Astra-6.3/hf-background.md)
describe when it helped, including two later HF recordings. The improvement
depends on what else is in the passband. A rapidly changing interferer or
a signal covering much of the band can evade the estimate.

**FHSS obstruction tolerance.** During both acquisition and tracking,
the coded MFSK receiver normalizes the 128 or 256 complex samples in each
look to unit RMS before the FFT. This bounds each look's contribution
to the sliding power or complex sum. It preserves phase within the look.
An empty look contributes zero. A completely attenuated hop that still
contains ordinary background noise can contribute noise.

The receiver also discards exceptionally loud broadband looks before
accumulation. It takes the peak power of each group of four disjoint looks
and keeps the lowest nonzero group peak in the current and preceding
intervals. Each interval spans the shorter of one dwell and one maximum
word, rounded down to whole looks. For a rise above 40 dB relative to that
reference, it checks the full unpadded FFT grid. A bin carrying at least
one eighth of the look's energy protects a strong tone. These are receiver
heuristics. A capture that starts in interference can use normalization
immediately, but needs a lower reference before it can reject a burst.
A sustained gain change can temporarily suppress weak signals until the
reference expires. A physical gap clears the history.

The same evidence supplies all payload hypotheses and the conditional
moment check. Guarded MFSK retains one byte per projected look so that
frequency retries and carrier measurements reuse the original rejection
decisions without advancing the noise reference. No outage map, extra
admission trial, longer transmission or lower cutoff is required.
See the [paired obstruction replays](#paired-fhss-obstruction-replays).

**FHSS frequency tracking.** On guarded coded MFSK, Auto also uses the
decoded spectra to predict the next DATA word's offset at each scheduled
dial. It normalizes each look by received power before pooling nearby
dials. The fit separates a common offset from a term proportional to the
change in dial frequency. A narrow hop set supplies a local offset only.
On a wide list the receiver waits for well-separated observations. The
fit uses the latest admitted word and can fill missing frequency groups
from one preceding word. Weak or inconsistent measurements expire, and
quiet, an uncertain decision or an input gap clears the prediction.
No phase crosses a retune. The receiver has no access to the simulated
oscillator trajectory or obstruction choices.

Acquisition and the full continuation search always run as before.
Only a continuation miss can trigger a narrower search. The window covers
at least three bins and widens for Doppler, fit residuals and declared
slew through the end of the next word. If there is no width saving the
receiver skips the retry. It checks the predicted start and clock for
each allowed continuation address and the strongest ordinary trial if
different. Each retry scores all 1,024 words using power normalized across
positions per symbol and the same conditional moment check. Its cutoff
is at least the larger of 8.5 and the configured acquisition and tracking
cutoffs, with an additional allowance for the possible candidate selections.
The DATA diagnostic reports **FHSS frequency tracking** and the window
width in bins only when this recovers a word. The link budget assumes
no tracking gain.

In a paired simulated replay, both receivers acquired 48 of 48 openings
and closed on scored quiet. Correct second words increased from 26 to 39,
with no incorrect DATA observed. The replay used Auto at 144 and 450 MHz,
40 W, 193 dB loss, −174 dBm/Hz, 3 dB reserve, crystal and IC-7100 oscillators,
HF Best and Fake FCC at 0.4, 20 and 40 s. Each combination used oscillator
seeds 7633 and 16176 with +10 dB opening gain and −10, −8, −6 or −4 dB
continuation gain. Each pair replayed the same post-channel IQ with blind
UTC timing, a −5.75 s clock offset and one quiet slot. The additional
workspace estimate was 27,224–79,448 bytes on the two-worker native CPU
path (Ryzen 5 PRO 5650U). These selected fades exercise recovery. They
do not estimate a general success probability or false-admission rate.

Before the obstruction correction, repeating the −6 dB condition with
30% FHSS loss and the same two fixture seeds gave six openings in 12
captures for both receivers.
Neither acquired any of the four 0.4 s cases. Among the six acquired
cases the ordinary receiver recovered two continuations and tracking
recovered five. This method needs an admitted word before it can help.

HF Worst declares 30 Hz spread and 7 ms differential delay. A common
phase is unreliable across a 160 ms tone and changes of frequency or
RF channel. The receiver accumulates soft evidence across those
boundaries. At each candidate symbol subtract the mean over possible
positions and use the conditional variance over those positions.
Undo the frequency permutations and accumulate a vector per label
equation. The resulting 32 vectors score all 1,024 words exactly for
this additive statistic. One sliding spectral history serves every
start, legal UTC address and clock slope. The receiver uses nine equally
spaced clock trials unless the full displacement over the longest word
is at most one eighth of a projection step. In that case the planner
charges the full residual for a single nominal trial. No transmitted payload,
arrival or measured channel phase is supplied to the search.

Long coded words retain sparse capture dates alongside their projected
history, as in the rolling receiver. The retention interval targets half
an acquisition step at 100 ppm, capped at 60 s. Shorter words use the
latest timestamp. A discontinuity clears the dates. The opening search
keeps the same UTC limits and uses a date near the candidate onset.

The provisional link estimate uses the finite-window Gaussian tap
covariance and phase diffusion. For guarded MFSK it checks the weakest
response across the carrier range, with allowances for between-sample
curvature and within-look slew. It accounts for shared bins in
overlapping position windows and the correlation of zero-padded FFT
bins in the variance after subtracting the position mean. It also charges
acquisition cutoff, timing quantization, mean slope mismatch, differential delay
and train-edge exposure. It charges partial-look power loss, the finite
score ceiling from signal in the position variance, and an approximate
first-order skew correction for accumulated exponential powers. A few
bright tones in a partial aperture previously caused wrong-key or early
admissions on short, strong signals. A candidate crossing the nominal
cutoff now also has to pass a conditional exponential-moment check.
For a fixed word under independent uniform permutations, evaluate the
log moment of each centered row at the cutoff divided by total standard
deviation. Sum over placements and subtract that sum from the scaled
winning evidence. The result must exceed half the squared cutoff.
This check can only lower the score. Neither the model nor these
bounded trials establish a miss or false-admission probability.

**Examples across link budgets.** The following comparisons cover
an earlier planner. With crystal baseband, IC-7100 and
3 dB reserve, the 4 W, 144 MHz HF Best case at 130 dB loss and
−174 dBm/Hz uses 64 independently keyed 16 ms tones. Fake FCC
selects 40 s dwells and averages 1.028 s per word, down from 41.124 s.

At 2 mW, 14 MHz, FT8 Disturbed, 130 dB loss, −137 dBm/Hz and
10 dB reserve with the same oscillators and no hopping, each placement
took 1.28 s. The 209 copies (6,688 placements) took 8,560.64 s per
word, compared with 245.76 s per selection and 15,728.64 s per word
on the earlier rolling plan. Reducing path loss to 120, 114, 108 and
103 dB selects 6.25, 15.625, 31.25 and 62.5 symbols/s respectively.
A GPSDO-XO shift at the original loss selected 926.72 s at 6.25
symbols/s. The absolute 1 Hz gate previously forced 5,816.32 s,
about 6.47 dB above the 1,310.72 s unrestricted reference.

With keyed adaptive transitions the 2 mW IC-7100 example at 130 dB
previously used 105 copies of 32 placements lasting 2.56 s each,
8,601.6 s per word and at most three words per group. Extended HF Auto
uses 108 copies with 2.56 s placements. This costs 8,847.36 s per word
and keeps all five words together at the requested 10 dB reserve.

A bounded UTC planner comparison against the preceding fixed 160 ms
coded selector varied C/N₀ after reserve from −10 to 90 dB-Hz in
1 dB steps. The nine declarations were the 4 W case, the 14 MHz
case with hopping off and Fake FCC, the same non-hopping case with
GPSDO-XO shift, HF Worst with Fake FCC, the two non-hopping VHF/UHF
cases below, verified-lock focused EME with Fake FCC at 1 s, and flat
zero-shift IC-7100. Of 909 quotes, all 838 previously accepted cases
still fit and 19 more fit. Among the 838, 633 increased cadence and
690 shortened DATA. Three chose a slower preferred cadence for a
much shorter word. These counts describe modeled plans only.

On the Ryzen 5 PRO 5650U below, native CPU simulations at the requested
reserve recovered 341 and scored physical quiet for both new examples
(seed 17154, 172 ms arrival, −5.75 s capture-clock error, 480 ms
acquisition search, fresh backgrounds). The VHF case also recovered
a second word 173 (17155). Both rejected wrong-key replays (17156).
The weak case recovered with diagnostics off as well (17157).

For a separate noise-only check, the native Release CPU receiver used
24 workers, detector history on, and Gaussian IQ (seed 17244). After
the initial fill and first scoring push, two successive 16,000-sample
pushes took 0.027 and 0.027 s at VHF, scoring 16,000 samples each.
On weak HF they took 0.651 and 0.403 s, scoring 20,480 then 10,240
samples as the search advanced by whole groups. Peak process RSS was
15,020 and 659,384 KiB respectively. Neither run admitted noise or
reported an input gap. These short runs do not qualify sustained
service or field performance.

**HF Console example.** At 2 mW, 140 dB loss, −146 dBm/Hz, crystal
baseband, IC-7100 at 30 MHz, HF Worst and 3 dB requested reserve,
fixed-frequency Auto now searches widths one through five. A ten-bit
word has 55 rounds of 32 symbols at 1.5625 Hz with 62.5 Hz spacing.
That gives 1,760 placements at 640 ms each. The previous 250 rounds
at 160 ms fit only a singleton. With Fake FCC and Auto dwell, 62 symbols
fit each 20 s dwell and a word uses 3,616 placements at 3.125 Hz.
The list reaches 30.4975 MHz. The 0.4, 1, 2 and 4 s dwells also select
3.125 Hz, with 114, 116, 114 and 113 rounds respectively.

| RF setting | Mean scheduled seconds per word | Modeled margin | Observer seconds from emission | Observer/RX |
|---|---:|---:|---:|---:|
| Off | 1,126.40 | 3.028 dB | 850.55 | 0.755× |
| Fake FCC, 20 s | 1,166.45 | 3.017 dB | 170,785 | 146.41× |
| Fake FCC, 0.4 s | 1,459.20 | 3.005 dB | 216,432 | 148.32× |

The [observer model](#observerrx-time) selects wideband energy here.
Its sufficient observation time can exceed the duration of a single
message. The retired alternating-pair waveform took 6,553.6 s and
13.1072 J with hopping off. Its predictable pair structure gave a
modeled 161 s observation time. The five-width plan uses 2.253 J per word with
hopping off and restores the approximately 851 s estimate of the slower
independent-visit control. These are detector-specific comparisons.
A public amateur key permits an observer to run the receiver as well.

**VHF and UHF Console examples.** Both use 40 W, 200 dB path loss,
−174 dBm/Hz, 3 dB reserve, crystal baseband, IC-7100 RF and HF Best.
The 32 positions are spaced by 62.5 Hz. Fixed-frequency UTC Auto uses
20 copies at 144 MHz and 32 at 450 MHz. With 64 ms and 160 ms tones
the ten-bit words take 40.96 s and 163.84 s respectively, with reserves
of 3.184 and 3.098 dB. Their maximum blind widths are seven and five.

With the same fixed-frequency settings, the public tone grid gives
sufficient observation times of 16.512 s at VHF and 10.880 s at UHF.
The earlier wideband estimate was 25.173 s for both. With Fake FCC,
Auto now selects 10 s dwells and 64 ms tones at VHF (33.464 s per
word, 35.456 s observation from DATA start). UHF retains 40 s dwells
and 160 ms tones (143.936 s per word, 16.480 s observation).
Replan both stations with the same version or agree on explicit
settings. Auto uses the estimated ratio when choosing a dwell.

The earlier comparison below used a narrower layout search and the
previous observer model. Times are
mean scheduled seconds per ten-bit DATA word. The reference uses the
15.625 Hz rolling lattice with FHSS off.

| Shift | Reference | Auto, FHSS off | Modeled margin | Required audio | Fake FCC or EU, Auto dwell |
|---|---:|---:|---:|---:|---:|
| 144 MHz | 131.072 s | 30.720 s | 3.23 dB | 612.5–3,025 Hz | 30.968 s at 20 s |
| 450 MHz | 98.304 s | 143.360 s | 3.10 dB | 300–3,337.5 Hz | 143.936 s at 40 s |

Without hopping VHF uses 76.56% less time and energy. Charging for the
second acquisition layout and the longer clock span moves this preset
from fifteen 64 ms copies per symbol to six 160 ms copies per symbol
at equal DATA duration. The hopped VHF preset still uses 64 ms symbols.
UHF uses 45.83% more (1.64 dB) for independent 160 ms symbols. With a
0.4 s dwell they take 38.4 and 179.2 s respectively. Shorter symbols alone do not establish
a lower probability of interception.

At the modeled reserve, the earlier non-hopping 64 ms VHF simulation recovered
two words on one propagation draw (17155) and missed acquisition on
another (17157, detector display off). A modeled reserve does not
guarantee recovery through a particular fade.

An earlier fixed-160-ms planner check compared 1,925 non-hopping links against `6c5d8ac3`.
It used the default ordinal calendar, crystal baseband, IC-7100, GPSDO XO,
CB SSB and crystal RF references, 14, 30, 50, 144, 450 and 5,800 MHz shifts,
plus zero shift with IC-7100. The channels were flat, HF Best, HF
Typical, HF Moderate, HF Worst, Aurora Worst and EME Focused.
The 3 dB reserve was fixed, with C/N₀ of 3, 6, 9.0103, 10, 13, 16,
20.0206, 26, 35, 54 and 65 dB-Hz. Of the 139 additional MFSK selections,
131 replaced slower plans and eight reached reserve on previously
rejected links. All 139 had a reference duration. The largest time
ratio was 1.875×. No accepted link became rejected. Repeating the new
planner check with UTC addressing selected MFSK on the same 430 links.
These are selection checks. They do not measure decoding success.

**Earlier fixed-rate native checks.** On a Ryzen 5 PRO 5650U with 15,677,412 KiB RAM,
the native Release CPU receiver with 24 workers recovered payload 341
at reserve under the 20 s Fake FCC declaration with a 168 ms arrival,
−5.75 s UTC error and propagation seed 15771. It produced 8,192 detector
and scope entries, then scored one physical quiet slot. At 0.4 s, seed
15772, 175 ms arrival and +5.75 s UTC error, it recovered 341 and 557,
then closed on quiet. A non-hopping replay with a 10.24 s interruption
at 650.24 s and RF returning from −30 to +30 Hz (15045) also closed
correctly. Wrong-key and noise-only controls (15043 and 15044) admitted
no DATA. The backgrounds use fresh randomness. These are bounded checks.

With detector output on, two consecutive two-second unsuccessful
acquisition windows after first score on the non-hopping HF case took
0.646 and 0.663 s wall time (173.1 MiB peak process RSS, no input gaps).
The 20 s Fake FCC profile took 0.901 and 0.956 s for the same two
post-fill intervals using local Gaussian IQ noise (MT19937 seed 15779,
16,000-sample pushes, 173.1 MiB peak RSS). It scored 15,360 then 16,640
samples, with no gaps or admitted words. These short checks exclude
initial fill and do not certify other hardware, audio devices or sustained
streaming.

On the same CPU, guarded MFSK recovered 341 and scored physical quiet
at both RF shifts, 3 dB below nominal signal, with 168 ms arrival,
−5.75 s capture-clock error and a 320 ms acquisition window. Flat tests
covered 0 Hz, both signed RF tolerances and 15.625 Hz at +100 ppm
(seeds 15960–15963). Further trials covered a one-second restart between
opposite RF limits at 45% of the word (15964), Fake FCC at 0.4 s (15965)
and Aurora Worst with that dwell (15967). Rapid Thermal and measured
slew bounds of 0 and 0.3 Hz/s each used seed 15968.
Wrong-key controls (15966) admitted no DATA. Two post-fill noise pushes
at 0.4 s dwell (16,000 samples each, MT19937 seed 15977) scored 15,360
then 16,640 samples in 0.036–0.041 s each at VHF and 0.061–0.079 s at
UHF, with no admissions or gaps. Peak process RSS for the combined
probe was 39,912 KiB. These checks use fresh simulation backgrounds
and establish neither a statistical error rate nor radio performance.

##### Flat coherent replay at the reserve boundary

The earlier 32-copy ordinary one-cell search on a flat 13 dB-Hz link
used about four seconds per second of input after fill. It remains
outside the automatic work budget. With a crystal baseband, no RF
shift and a flat channel at 10 dB-Hz and 3 dB reserve, adding only
short-look powers missed a 245.76 s word in a bounded trial (15891).
Using a full coherent symbol recovered DATA and quiet in the 40.96 s
word geometry for propagation seeds 15891 and 15892. This comparison
includes a change of schedule and fresh backgrounds.

In the low-band Auto regression run, that unchanged 40.96 s test
missed once at reserve (8.391 against 8.50) and passed on rerun.
An additional fixed screen of eight fresh backgrounds per level at
seed 15891 closed 8/8 words at nominal strength and 6/8 with 3 dB
less signal. The [160 m](#low-power-160-m-links) 3.3 mW case at seed
20009 closed 8/8 at each level. There were no wrong words or gaps.
During the FHSS update the same non-hopping 40.96 s control passed,
missed at 8.237 against 8.50, then passed on an unchanged replay.
Eight fresh backgrounds per level gave 8/8 nominal and 5/8 at reserve
with no wrong words or gaps.
During the FHSS obstruction checks this same non-hopping control
missed at 8.439 against 8.50. The unchanged replay passed. Eight fresh
backgrounds at each level gave 8/8 both at nominal strength and at
reserve without wrong DATA or gaps.
During channel label validation the same channel 0 control (seed 15891,
168 ms arrival, −5.75 s UTC offset, one CPU worker) missed at 8.451
and 8.382 against 8.50. The unchanged replay also passed with fresh
noise. These runs cannot isolate a change in sensitivity.
During the satellite interruption checks, the same continuous
non-satellite trial missed at 8.066 against 8.50. The unmodified
replay suite passed on a new background. No gap allowance or relay
gate was active in that trial.
With the balanced interleaver the same link budget selects nine copies
(46.08 s). In the 25 December 2026 test the word missed at 8.63871
against 8.68728 after subtracting the 3 dB reserve. Keeping propagation
seed 15891, arrival, clock error, profile and threshold fixed, 19 of 20
fresh backgrounds recovered the word and scored quiet. One missed at
8.20039. None admitted wrong DATA or reported a capture gap. The
background changes independently of the propagation seed. These small
screens cannot rank the two profiles' reliability.
Allow for misses near the provisional cutoff.

#### Shorter rolling visits

**Ordinary rolling words.** When short coded symbols cannot meet reserve,
Auto tries finer divisions of the selected catalogue hold. Every additional
visit carries DATA. The search keeps the fixed or diffuse carrier coverage,
charges the shorter timing support and actual RF guards, and checks tracking
through two quiet slots. Extra schedules must fit the existing work limit
and twice the reference one-lane workspace at most. Daily trajectories
retain their original section boundaries. Wide-offset words keep their
own restart and interleaving limits.

At a 1 MHz shift, 13 mW, 120 dB loss, −108 dBm/Hz, 10 dB reserve,
crystal audio, IC-7100, FT8 Disturbed and Fake FCC Auto, the receiver
gets −0.86 dB-Hz before reserve. At the 6.25 symbols/s preferred rate,
256 copies of 32 placements give at most 1,310.72 s of active DATA.
Even ignoring all losses, the coded power statistic would need about
67,100 s at the requested reserve. With `N` such placements, compare
available linear energy `0.0820 × 0.16 × N` with the leading acquisition
threshold `8.5 × √N`. This is a limit of this
detector and codebook. It does not bound other receiver designs.

Auto now divides each 51,200-cell allocation into **16 visits of
512 s** instead of four of 2,048 s. A 20-visit partition would require
18,560 tracked rows at 100 ppm with two quiet slots, exceeding the
18,432-row limit. The RF calendar still changes every 20 s within a
visit. DATA remains 262,144 s per ten bits at 338.3 J/bit, with a
modeled 10.65 dB margin. A complete native CPU replay at the declared
level recovered 341 and both quiet slots with zero input gaps over
2,517,871,665 IQ samples. It used 24 workers on a Ryzen 5 PRO 5650U,
fresh noise, propagation seed 20161, 171.5 ms arrival and −5.75 s UTC
offset. Peak process RSS was 384.5 MiB. The same noise and loss inputs
at 1.9 MHz with hopping off permit ten visits at 819.2 s each.

A planning comparison evaluated the centered diffuse weighting outside
its qualified envelope at the full carrier error and 1 Hz Doppler. Both
the 1 and 1.9 MHz cases chose one 160 ms cell per look. The projected
contrast allowances differed from ordinary powers by +0.24 and −0.18 dB
respectively. Neither bought a shorter word. A translated bank would
need its own cutoff and workspace assessment. The diffuse projection
limits remain unchanged.

In 1,824 UTC quotes against `b3ddeb8a`, all 1,660 previously feasible
cases still fit and 12 additional cases met reserve. Of the original
fits, 618 used faster FSK. Nine of those took up to 12% more word time
for 1.28 s placements in place of 64 s holds. Four used 6.25 instead
of 15.625 symbols/s and cut word time by over half. The grid combined
1, 1.9 and 14 MHz, crystal with IC-7100 or a shared GPSDO OCXO,
None, HF Best, FT8 Disturbed or HF Worst, hopping off, Fake FCC,
four listed shifts 4 kHz apart or Fake EU at 400 ms, and 19 C/N₀
levels after reserve from −13 to +32 dB-Hz. These are planner results.

**Wide-offset words.**
The **held-tone** reference remains selectable on the explicit 15.625 Hz
grid with 62.5 Hz spacing. The following equal-energy comparisons and
checks describe that reference, before the final Auto preference.

At 2 mW, 140 dB loss and −146 dBm/Hz, this HF reference sends 320
frequency slots of **10.24 seconds** each. The earlier schedule used
32 slots of 102.4 seconds. Both send ten bits in **3,276.8 seconds**
using 6.5536 J of DATA with hopping off. The shorter slots lower the
energy in an individual visit by 10 dB at fixed power. The keyed
placement can select the same position in adjacent slots.

| Requested reserve | Rounds of 32 | Seconds per visit | Modeled margin |
|---:|---:|---:|---:|
| 3 dB | 10 | 10.24 | 3.436 dB |
| 3.5 dB | 5 | 20.48 | 3.790 dB |
| 3.9 dB | 2 | 51.20 | 3.989 dB |
| 4 dB | 1 | 102.40 | 4.000 dB |

Each round visits all 32 symbols in the same keyed order, with new
label equations, masks, placements and phases. Both ends must resolve
the same visits and hold. The receiver projects 64 ms cells and adds
their normalized powers. It needs no common phase across visits through
the two diffuse HF Worst paths (30 Hz spread and 7 ms delay). The
[equal-energy calculation](../_appraisal/algorithms-matrixModem/observer-screen/hf-tone-duration.md)
includes timing loss from the arrival grid and sample-clock uncertainty.
Increasing the slot rate leaves the payload rate unchanged.

After selecting the passband, position pool and word energy, the planner
partitions eligible 8 kHz rolling holds with a declared carrier slew into
at most ten rounds. Each visit must contain at least three whole original
checkpoints. This preserves the FFT history grid, UTC addresses and word
duration, including on deeper holds. The four-position code, experimental
daily trajectories, short SSB and dedicated wide EME geometries retain
their own schedules. Sub9 has a separate planner.

Starting with the most rounds, the planner requotes capture, motion,
timing, spread, requested reserve and restart coverage. It accepts a
subdivision within the nominal fast-link work reference and at most twice
the original one-lane workspace estimate. That work includes checking
every possible restart split against all 1,024 words. Local admission still
accounts for actual workers, devices and workspace. Calibrated nonhopping
transmission stores one IQ cell per distinct position and quarter-phase,
plus an index per slot. Measurement and playback follow the same sequence,
including the actual transitions and quiet slots.

**Bounded native checks.** With a Ryzen 5 PRO 5650U, 24 software workers
and CPU processing, the ten-round HF reference recovered the word and
confirmed one scored quiet slot 3 dB below nominal C/N₀. The blind arrival
was 3.17 s in a 10.24 s window with UTC errors of −5.75 and +5.75 s
(propagation seeds 15041 and 15042). A wrong key and noise alone admitted
no DATA or completion (15043 and 15044). An RF interruption at 1,628.16 s
for 10.24 s with opposite RF tolerance endpoints also recovered and closed
(15045). The continuous search won that case. A separate noise run
(15046) took 0.81 and 0.86 s for two consecutive 12.288 s windows after
fill, with all input scored and no gaps. At 142 dB loss the five-round
1,280-cell schedule recovered and closed at reserve with +5.75 s UTC
error (15047).

With Fake FCC, the rolling reference used a 20 s RF dwell and the same 10.24 s
FSK slots at 3.37 dB margin. The forced 0.4 s RF dwell spends a larger
fraction of the word in guards. The planner needed a 13,107.2 s word with
five 81.92 s visits per symbol to meet the requested reserve. Both
configurations recovered and closed at reserve with −5.75 s UTC error
(seeds 15048 and 15448, 10.24 and 20 s blind arrival windows respectively).
RF dwell and FSK slot duration are independent on this rolling waveform.
These runs use fresh background noise. They check specific
captures and local processing cost. They establish neither an error rate
nor a measured change in interception probability.

#### Wide-offset SSB links

The CB SSB / ATS Mini V4 declaration allows ±20 ppm per radio. At a 30 MHz
RF shift the pair can differ by ±1,200 Hz before the baseband clock and
propagation allowances. The ordinary wide pool cannot fit this whole
envelope in a real SSB audio channel. Auto selects a separate keyed 8 kHz
IQ profile with 32, 16, 8 or 4 positions for spacings of 15.625, 31.25,
62.5 or 125 Hz, respectively. The usual audio center is 1,850 Hz. The
planner shows the audio interval the radio must pass and rejects a
configuration whose tones or guards would exceed 250–3,500 Hz or the
qualified ±1,650 Hz complex band. This requires a wide SSB filter. Filter
labels alone do not establish the actual passband.
[ATS Mini manual](https://esp32-si4732.github.io/ats-mini/manual.html) ·
[ITU-R F.1487](https://www.itu.int/rec/R-REC-F.1487/en)

One rolling FFT history supplies the full carrier search. The receiver
combines short-cell powers along candidate carrier paths and tries the
whole UTC address menu. Path endpoints use the half-FFT-bin grid. Under
the chosen [oscillator environment](#carrier-slew-without-a-prescribed-shape),
the planner accounts for rounding and bounded motion between checkpoints.
The historical daily experiment below uses its own curvature allowance.
The simulator keeps each time and phase realization private to the source.
On the 8 kHz single-cell rolling path, strong off-grid tones can saturate
the detector across several DATA positions through rectangular-window
sidelobes. When peak power exceeds 4,096 times the estimated floor, the
CPU reference applies a cubed Hann window from adjacent Fourier modes
and re-estimates the floor before the ordinary clip. A single Hann still
lost contrast ten positions from a strong fractional-bin tone in the
8 kHz checkpoint check. The Vulkan path already
returns those exceptional spectra for reference processing. This changes
receive processing only. The ordinary weak-signal projection is unchanged.
The wider main lobe trades resolution for sidelobe suppression, as in
[Harris's discussion of cosine-power windows](https://www.cs.cmu.edu/afs/cs/user/bhiksha/WWW/courses/dsp/spring2013/WWW/schedule/readings/windows_comparison2_harris.pdf).

For a check just beyond the short MFSK range, the 15 MHz CB-SSB Auto
plan used 196.608 s per word. Two native CPU receivers processed the
same 4,718,592 samples at a fixed +517 Hz error and 100 dB block E/N₀.
The matching key recovered the one 10-bit word and closed on physical
quiet. The other key yielded neither DATA nor closure. In separate
declared-oscillator simulations at the 14 MHz example's power, loss and
noise settings below, moving the shift to 15 MHz also recovered one
word with and without 400 ms Fake FCC, both with and without +3 dB
Aux only. The hopping Aux-only and fixed DATA-only wrong-key controls
gave no DATA or closure. These are bounded strong-signal checks.

Wider diffuse declarations use the
Doppler-tolerant weighted power branch. The four-position profile uses
two separately keyed visits to improve word discrimination and retain
frequency and time diversity.
[Previous trajectory costs](../_ref/algorithms-matrixModem/fsk-long-duration.md#fine-projections-from-adjacent-fft-bins) ·
[Multirate channelization](https://doi.org/10.1109/TMTT.2003.809176) ·
[2024 study of noncoherent FSK under residual Doppler](https://doi.org/10.1109/JSAC.2024.3365881)

Automatic selection first bounds receive work. It prefers the most useful
tone positions among comparable plans, then shorter airtime. A narrower
pool changes the observer's search and correlates some word candidates
more closely. Interception probability requires a calibrated observer model.
These plans describe a Gaussian diffuse simulator and a bounded oscillator
model. Field Doppler can change during reception even with a disciplined
reference, and abrupt radio retuning lies outside the declared
continuous-motion envelope.
[Measured HF Doppler and delay](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1848834/full)

**Rolling references for VHF and UHF.** The
[current Auto plans](#preferred-fsk-rates-in-auto) use independent MFSK.
The 128-position rolling references remain relevant to explicit waveform
selection and to links where short symbols miss the reserve or cost limit.

At 144 MHz the 64-cell rolling reference used 2.048 s checkpoints,
131.072 s per word and 4.96 dB modeled margin. On a Ryzen 5 PRO 5650U
with four CPU workers, two 30 s noise windows took 0.027–0.028 compute
seconds per scored second. The 96-cell predecessor took 196.608 s per
word and 0.030 compute seconds per scored second. A 48-cell alternative
met reserve but took 0.041–0.060. The 64-cell receiver added about 0.17 s
for bounded confirmation on a short-lead replay and recovered a diffuse
60 s arrival where the predecessor admitted false DATA.

At 450 MHz the 48-cell rolling reference used 15.625 Hz spacing, 1.024 s
checkpoints, 98.304 s per word and 3.47 dB modeled margin. It required
about 298–3,386 Hz of usable audio, ±450.28 Hz carrier coverage and
about 1.8 Hz/s of slew. The IC-7100-class setting models the oscillator.
Icom specifies its tolerance at 430 MHz and lists up to 35 W on the
430/440 MHz bands. [IC-7100 specifications](https://www.icomjapan.com/lineup/products/131/#Specifications)

For this rolling receiver, fixed 16-candidate confirmation missed a
19.7 s arrival. With 22 candidates it recovered that case but admitted
the wrong word at 30 and 60 s. Bounded sequential confirmation covered
both sides of the UTC allowance plus three tone dwells, extending by up to
half a word for ambiguous starts at the same cutoff. It recovered both
later arrivals, including a 60 s replay with 3 dB more signal. Once DATA
established timing, a local search allowed for clock slip. Replays covered
both carrier signs, ±5.75 s UTC error, continuation and quiet. Ordinary
48 kHz PCM recovered DATA and quiet at ±449 Hz and rejected a narrower
capture band. The four-worker CPU used 0.086–0.135 compute seconds per
scored second over two warmed 30 s noise windows with no gaps or admissions.
Separate wrong-key controls admitted false DATA on both rolling references.

A native steady-tone converter check over 250–3,500 Hz at the 1,850 Hz
center measured less than 0.002 dB of desired-signal gain variation and
no in-search-band image above −93 dB relative to the tone.

For the 1 mW, −174 dBm/Hz, 3 dB reserve HF suite, the original affine
limits ranged from 163.1 dB for Aurora Worst to 166.1 dB for HF Moderate
and Aurora Best. HF Typical reached 165.6 dB. Those words take about
28.4–54.6 minutes of DATA each, plus a quiet slot of the same duration.

An extra band of FFT weights lets the 1,600-cell tier retain response
as the bounded carrier residual crosses the first null of the raw
bin. The planner uses it when its lower-bound response improves and
complete work fits the provisional 4.8× wide-offset limit. It keeps
the more economical plan when it already meets the link reserve.
On 11 December 2026, a four-worker Ryzen 5 PRO 5650U sweep recovered
one correct 10-bit DATA word and scored physical quiet at all 13
per-spread loss limits, using fresh noise and alternating ±5.75 s of
capture-clock error. The simulated RF offsets reached +1,183.6 and
−1,193.6 Hz across the runs. Peak process RSS across the sweep was
about 55 MiB. With the same four-worker limit, the receiver
processed two requested 30 s noise-only windows per deeper profile
after history warmup. They advanced scoring by 28.672 and 30.720 s.
Across two runs of each profile, service took 0.183–0.197 compute seconds
per scored second for HF Typical and 0.191–0.193 for Aurora Worst,
with no false DATA or input gaps. Peak RSS in the repeated quiet runs
was below 27 MiB per process. The bounded wrong-key Aurora Worst control
at 161.3 dB with a 12 s onset menu produced no DATA or closure. The
unrestricted wrong-key control exceeded its 75 s wall-clock budget
before a result. Separate positive cases exercised both signed carrier
extremes and the four-tone code. Field delivery and observer detection
probabilities remain unmeasured.

RunPod checks on full RTX PRO 6000 Blackwell Server Edition GPUs passed
HF Typical at 164.7 dB, HF Worst at 164.6 dB, and Aurora Worst at
161.3 dB with modeled oscillator motion and diffuse fading. The forced
GPU Aurora Worst run scored all 214,368 moving carrier hypotheses on
Vulkan. Automatic placed 4,840 on Vulkan, with four host comparisons
and no withdrawals. For that test the RF offset stayed between +1,162.6
and +1,183.5 Hz. On the deeper plans, GPU-only HF Typical at 165.6 dB
ran all 52,757,955 render samples, 103,040 projection cells and 904,608
carrier trajectories on Vulkan and recovered DATA and physical quiet.
Native compute took 3.214 s, including 1.417 s of receive processing.
The same case in Automatic took 2.092 s, including 0.670 s of receive
processing. It scored 4,488 trajectories on Vulkan and passed all four
host audits. Automatic also recovered DATA and quiet at 163.1 dB for
Aurora Worst, scoring 4,728 of 451,704 trajectories on Vulkan and
passing all four audits. These are individual simulated trials, with
fresh noise in each run, using NVIDIA driver 595.112.07 and a 27.2-core
CPU quota with 54 configured workers.

##### Curved carrier search for longer words

When the affine tiers fall short of the requested reserve, the historical
daily experiment can use a quadratic common carrier path with up to 7,936 cells per logical tone
across its visits. The receiver searches unknown center, slope and
curvature. It bounds the error of a quadratic interpolant at three
Chebyshev nodes using the declared daily model's third derivative, then
charges coefficient quantization, within-section motion and the sample
clock. The coarse power checkpoint is 8.192 or 16.384 seconds. The
public opening and key cadence stays at 2.048 seconds, and acquisition
includes the corresponding UTC addresses across the default ±6 second clock
window. The receiver has no access to simulated oscillator phase or
fading taps. Actual motion that exceeds the declared derivative limits
is outside this qualification. [Interpolation remainder](https://dlmf.nist.gov/3.3) ·
[Measured changes in HF Doppler](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1848834/full)

The deeper tiers use a flat, symmetric stencil of existing short FFT
powers alongside the single-bin statistic. In quoting gain, the planner
uses the finite rectangular-look covariance for declared diffuse fading
and phase noise, subtracts a bound on within-cell motion and interpolation
error, and charges signal leakage into the average wrong-word energy.
The capture band must also contain the entire scored stencil. The GUI
suite accounts for the shared scorer's additional results at each onset.
The first curved catalogue used a 9× relative-work allowance. The
quadratic comparison shows diminishing sensitivity returns as word
duration increases in that model. Interception probability,
long-term false admissions, and real-radio delivery remain unmeasured.
[Hold-length comparison](../_ref/algorithms-matrixModem/fsk-long-duration.md#quadratic-wide-offset-hold-limits)

At the same HF suite settings, the new modeled limits are about
166.5–168.8 dB. HF Typical reaches 168.7 dB with 4.51 hours of DATA per
ten-bit word. The confirmed HF Worst 168.0 dB case took 4.37 hours of
DATA per word. Aurora Worst reaches about 166.5 dB with 2.62 hours per
word. A one-slot quiet observation takes the
same time as each word. A final native CPU sweep recovered one correct
DATA word and scored quiet for all 13 presets at conservative tenths of
a dB near those modeled limits, from 166.4 to 168.7 dB. The sweep
varied signed UTC clock mismatch and used oscillator curves near the carrier
edges as well as a high-slew curve. Initial native CPU trials at 168.3 dB HF
Typical, 167.6 dB HF Worst and 166.4 dB Aurora Worst recovered one DATA word
and scored physical quiet. Those six trials included both signs of UTC error
and oscillator motion, fresh noise, and ±5.75 seconds of capture-clock
error. Peak process RSS was about 57 MiB. Two consecutive 35-second input
pushes per profile after history warmup scored 32.768 seconds each. On
four workers of the Ryzen 5 PRO 5650U, the 6,400-cell HF Typical profile
used 0.280–0.281 wall seconds per scored second, and Aurora Worst used
0.232–0.234, with zero wrong DATA or input gaps in the measured windows.
These headless checks omitted display history.

The 7,936-cell HF Typical profile recovered at the full 3 dB reserve on
the same CPU. A wrong-key control bounded to an 18-second onset menu
admitted zero DATA and closed zero messages. Two warmed noise-only
windows scored 32.768 seconds each at 0.466–0.473 compute seconds per
scored second, with no input gaps or false DATA. The deep CPU controls
used about 52 MiB peak process RSS.

A full RTX PRO 6000 Blackwell Server Edition with driver 595.112.07 and a
13.6-core CPU quota received HF Typical at 168.3 dB with one 6,400-cell
visit. GPU-only mode scored all 3,419,180 carrier hypotheses on Vulkan
and took 7.797 s of native compute. Automatic took 3.790 s and passed
all 22 host audits. Automatic also recovered Aurora Worst at 166.4 dB
with two 2,304-cell visits and passed all four audits. A separate HF
Typical Automatic trial also recovered at the full 3 dB reserve using
the opposite UTC clock error and fresh noise. Every run obtained one
correct DATA and a scored quiet slot. Peak process RSS was about 287 MiB
for the GPU-only test and 222–232 MiB for the Automatic tests, including
driver and simulation memory.

At 168.7 dB and 7,936 cells, a separate full Blackwell with a 27.2-core
CPU quota received the word in GPU-only mode, scoring all 5,547,232
carrier hypotheses on Vulkan. It used 14.539 s of native compute and
about 306 MiB peak RSS. Automatic also received a fresh-noise trial at
the full 3 dB reserve with the opposite clock and carrier case. It used
7.485 s of native compute and about 244 MiB peak RSS, scored 73,540
hypotheses on Vulkan, and passed all 25 audits. Both trials scored
physical quiet after one correct DATA word, with no wrong DATA.

A 190 dB HF Typical link at 1 mW still needs at least 44.1 hours of DATA
under the idealized stationary diffuse model and its stated detection
targets, even with known timing and channel statistics. In the same model
the wider spreads need days of DATA. The current wide-offset waveform
and finite receiver have a lower sensitivity ceiling.
[Diffuse sensitivity bound and assumptions](../_ref/algorithms-matrixModem/fsk-long-duration.md#diffuse-bounds-across-spread-declarations)

##### Carrier slew without a prescribed shape

Matrix defaults to **Auto**, which resolves **Verified GPSDO lock** for a
GPSDO and **Indoor operation** for other oscillators. Enable **Developer mode** to see
**Baseband env.** and **RF env.** on the Console. An independent RF reference
can use its own environment or **Match baseband** to use the same conditions
with its own oscillator model. A shared physical reference uses the baseband
environment for both effects. Hiding Developer mode preserves the applied
settings.

Choose **Steady room** for settled equipment in a sheltered room with slow
temperature change. **Rapid thermal change** increases the continuous-motion
allowance for stronger airflow, warm-up and changing transmit duty. Each
dropdown gives the corresponding percentage, declared ppm and interval.
**Matrix Modem** shows the ppm changes and their audio-band and RF frequency
contributions in the link estimate. The environmental allowances are engineering estimates
drawn from measurements of the named or comparable devices.
[Measurements and scope](../_ref/algorithms-matrixModem/fsk-long-duration.md#oscillator-environment-estimates)

| Reference | Declared pairwise offset magnitude | Steady room | Indoor operation | Rapid thermal change |
| --- | ---: | ---: | ---: | ---: |
| Free-running crystal | 100 ppm | 1% / 5 min | 4% / 5 min | 20% / 5 min |
| CB SSB / ATS Mini V4 | 40 ppm | 2% / 5 min | 10% / 5 min | 20% / 5 min |
| IC-7100 | 1 ppm | 30% / 5 min | 24% / 1 min | 100% / 1 min |
| GPSDO XO | 0.5 ppm | 3% / 30 s | 30% / 30 s | 100% / 25 s |
| GPSDO TCXO | 0.2 ppm | 6% / 30 s | 60% / 30 s | 100% / 10 s |
| GPSDO OCXO | 0.1 ppm | 6% / 30 s | 60% / 30 s | 100% / 10 s |

IC-7100 Auto budgets 4 ppb/s pairwise. A comparable IC-705 measured
about 1.57 ppb/s during continuous 10 W transmit over a 30 s interval.
Two opposing endpoints at that rate give 3.14 ppb/s. The remaining allowance
covers some additional variability in the reference and operating conditions.
[IC-705 measurements, Fig. 53](https://www.qsl.net/ab4oj/icom/ic705/705notes.pdf#page=53)

The percentage uses the magnitude of the existing ±ppm allowance. For
example, 20% of a **pairwise** ±200 ppm declaration means 40 ppm over five
minutes, or 4 Hz/s at a 30 MHz translation. For two independent references
each rated ±200 ppm, the pairwise magnitude is 400 ppm, so the same
percentage gives 8 Hz/s. The standard free-running crystal declaration
uses ±100 ppm pairwise. At 30 MHz, a ±200 ppm pair needs ±6 kHz of receive
reach before the tones and guards, exceeding the current ±3.5 kHz wide IF.
Matrix scales RF motion by the RF translation
and clock motion by the sampled audio frequencies. It keeps the shared
reference relationship when both effects use the same clock. For example, at
30 MHz with a free-running audio clock and IC-7100 RF reference, the latter's
±1 ppm contributes ±30 Hz. The audio clock's ±100 ppm contributes about
±0.28 Hz at the audio-band edge of the HF Typical 175 dB Auto plan. The same
±100 ppm allowance also governs sample timing. The practical
GPSDO presets apply to usable output within the stated offset and rate.
**Indoor operation** budgets 5, 4 and 2 ppb/s for XO, TCXO and OCXO respectively.
Published unlocked output specifications for comparable warmed TCXO and OCXO
equipment give single-unit offsets of 75 and 25 ppb. Actual cold start,
output muting and relock depend on the hardware and its controller. The
**Verified GPSDO lock** model uses ±0.1 ppb pairwise offset and 0.1, 0.05
and 0.01 ppb/s bounds for XO, TCXO and OCXO, respectively. Establish a usable
lock at both stations before starting DATA and before resuming RF after a
loss of lock. Matrix plans from the declaration. Choose an explicit wider
environment for reception during holdover or before relock.
[TCXO output specifications](https://www.ettus.com/all-products/gpsdo-tcxo-module/) ·
[OCXO output specifications](https://www.ettus.com/all-products/gpsdo-mini/) ·
[GPSDO oscillator and loop measurements](https://ietresearch.onlinelibrary.wiley.com/doi/10.1049/rsn2.12475)

Use the same declarations at both stations. The link command uses
`--oscillator-environment auto|steady-room|indoor-hvac|rapid-thermal|offset-only|verified-lock`
as the common default. `--baseband-oscillator-environment` and
`--rf-oscillator-environment` override it for their respective references.
**Offset only** applies to the whole link and quotes it using the entire declared offset envelope
where the receiver supports it. An explicit measured override remains under
**Developer mode → Matrix Modem → Slew override (Hz/s)** or via
`--carrier-slew-hz-per-second`. The override accepts 0–1,000 Hz/s, with zero
for a stationary frequency offset. The requested rate, offset, spread and
bandwidth still have to fit a supported receive geometry.

Ordinary waveforms test a bank of constant-frequency trials. For a word of
duration `T` and a rate limit `S`, the projection loss can use the smaller
of the full absolute offset bound and the midpoint quantization allowance
plus `ST/2`, with clock allowance. Longer holds can require the wider
guarded rolling search.

The guarded receiver tests rounded endpoint pairs for each DATA aperture and
uses their chords as centers for the section projections. The true curve can
change slope or direction inside every section. For a word of duration `T`
and declared rate `S`, the departure from the chord at fraction `u` is at
most `2 S T u (1−u)`. The planner adds intra-section motion and quantization
before choosing the section apertures. It charges additional noise, keyed
tone overlap, clock and receive-window error, and the finite search family
before quoting margin. The provisional decision cutoff and the existing
CPU/Vulkan scorers use the same bounded geometry. The carrier alignment
still comes from received samples. OTA format and UTC search are preserved.

The default simulation combines seeded aperiodic motion
across several tones and faster disturbances within tones on the clock and RF
reference paths. Each reference receives its own rate allowance unless it
uses the shared clock curve. Both scales share the declared slew and offset
bounds. Each run uses fresh receiver noise and the selected propagation
spread. A PLL retune, unbounded phase jump or time-varying common propagation
offset needs its own allowance.
[Oscillator measurements and trajectory bounds](../_ref/algorithms-matrixModem/fsk-long-duration.md#rate-only-carrier-coverage)

The worst-case chord error grows with the word duration. A rate-bounded
search also scores a whole-word hypothesis at zero carrier offset. For each
uniform aperture the planner uses the stronger of two modeled lower
responses. One follows the chord bounds across the word, and one applies the
full absolute carrier envelope to the zero-offset hypothesis throughout.
Both include the sample-clock residual and finite-look slew allowance. The
same search family, capture guards and work limits apply to the quote.
With 1 mW, 175 dB loss, −174 dBm/Hz noise, a crystal audio clock and an
IC-7100 at 30 MHz on HF Typical, the quote now meets the 3 dB reserve at
160,432.128 s per DATA word (1.86 days, +3.08 dB estimated margin). The
previous quote selected 838,860.8 s (9.71 days). Two native eight-worker CPU
replays of the 1.86-day profile at −1 and −4 dB-Hz each recovered the expected
DATA and scored one quiet slot with zero input gaps or extra DATA. Each
processed 2,569,201,719 IQ samples. The original 9.71-day profile also
passed at −1 and −4 dB-Hz on an RTX PRO 6000 Blackwell Server Edition.
The previous planner's 4.85-day waveform selected at 174.6 dB also passed
at the actual −4 dB-Hz test level on that adapter.
These replays used separate fresh noise with the same declared diffuse and
aperiodic oscillator models, a −5.75 s capture-clock offset and 2.23 s arrival.
The new-profile replays used one oscillator realization spanning +25.40 to
+30.04 Hz, with peak absolute continuous slew of 0.00192 Hz/s under the
declared 0.12004 Hz/s bound.

The 176.2 dB example below is qualification of a specific
historical daily stress. It gives no field sensitivity limit for arbitrary
bounded-rate motion. With the 0.18 Hz/s test limit below and the same
1 mW Crystal/CB-SSB HF Typical declarations, the current planner accepts
159.6 dB and rejects 159.7 dB at the requested 3 dB reserve. The modeled
boundary uses a 393.216-second DATA word.

###### Radio restart during DATA

Eligible rolling-power plans can recover one change of carrier within a DATA
word. The fallback runs after the continuous search when it has no admitted
word. At every physical tone boundary it searches the full captured carrier
range independently on either side. Both fragments must support the same
word and UTC address. It nominates a center pair by their combined power,
then scores all words at that fixed pair to check keyed contrast. The search
charges all split and pair opportunities in its provisional cutoff. A
legal-tone power bound can rule out restart hypotheses before keyed scoring.
The CPU handles this stage, including under GPU only. Normal projection and
continuous search retain their configured backends. Matrix accounts for the
stage's work and scratch and omits it when the eligible geometry or work
budget would be exceeded. The ordinary link margin estimates continuous
operation. In particular, restart split timing is limited to tone edges,
the two carrier estimates are constant within their fragments, and a flat
aperture can absorb some residual motion. A return inside a tone can lose
some of that tone's evidence.

For 33 or more carrier centers on an AVX2 host, restart nomination
accumulates eight adjacent center powers at a time for each keyed word.
It preserves the double-precision prefix and suffix summation order.
A center that cannot beat the current second choice cannot displace
either retained center. Testing eligible centers in ascending order keeps
the earlier one on ties. The last vector excludes padding and wraps only
within the same FFT row. Shorter searches and other CPUs retain the
word-tiled implementation. The suite reports restart scoring time separately
from the continuous carrier search.

On a Ryzen 5 PRO 5650U, 72 comparisons with the previous nomination code
covered 2–64 tones, up to 1,024 centers, equal powers, different power
scales and partial vectors. All returned identical splits, words, center
pairs and FP32 powers. A five-lane CPU probe of EME Wide IF wrong-key
traffic searched 43.264 seconds in 36.6 seconds before this change and
19.6 seconds afterward. Restart scoring accounted for 30.4 and 13.6
seconds respectively. The captures used fresh keys and noise, so these
are illustrative timings. The deterministic comparisons check equivalence.

**Matrix Simulation → Simulation model → Declared · Radio restart** switches
off the middle quarter of the first DATA word. An independent RF reference
returns near the opposite edge of its pairwise tolerance with independent
phase. A shared reference keeps its ongoing clock and resets only the radio
output phase. The simulator applies the outage before propagation, leaving
the delayed tail, receive noise and UTC timing intact. The native CLI accepts
`--radio-restart START_S:DURATION_S:FROM:TO`, in transmitter seconds after
first DATA with signed offset fractions between −1 and 1. Use `0:0` for the
fraction pair of a shared reference. Reception uses the samples alone.

Loss of local capture still clears the interrupted word. A whole scored
quiet opportunity can close an episode during an RF-only outage, according
to the selected quiet-slot count. Repeated power cycles or a change in
sample timing from restarting the modem itself need separate qualification.

In a native CPU screening at 157 dB path loss, the Crystal/CB-SSB Auto plan
used a 196.608 s word at 30 MHz with HF Typical Gaussian diffuse spread.
The transmitter dropped RF for 55 s, then changed from about −1,139 to
+1,140 Hz. The replay used the 3 dB reserve, another 5 dB of path attenuation,
2.23 s arrival, −5.75 s capture offset, and fresh background noise. Across
two matched batches of five channel traces starting at seed 12050, restart
scoring recovered the word and scored quiet in seven of ten replays. The
same-center outage with an output phase reset passed seven of ten. A separate
pure attenuation control passed four of five. Neither isolated fragment
admitted DATA in either batch, and quiet and unrelated-key controls admitted
none. These are small receiver screens at one operating point. One additional
end-to-end check reversed exactly +1,200 to −1,200 Hz, used the reserve without
the additional attenuation and passed through the restart search with a
diagnostic energy cutoff of 13.5.

Two longer HF Typical CPU replays each used 13,107.2 s of DATA, a 3,276.8 s
interruption starting at 4,325.376 s, and `FROM:TO` of `-.95:.95`. The IC-7100
case at 165 dB changed from −27.76 to +28.5 Hz. The practical TCXO GPSDO case
at 167 dB changed from −5.55 to +5.7 Hz. Each recovered DATA and scored quiet
under the continuous search's existing power aperture, with zero input gaps.
These replays exercise multi-hour elapsed time with synthetic propagation and
oscillators. Field delivery, repeating restarts and multi-day interrupted
words remain unqualified.

###### Native coverage and replay checks

In the earlier Auto calibration, with 1 mW transmit power, 154 dB loss, −174 dBm/Hz noise,
3 dB reserve, 30 MHz RF shift and HF Typical diffuse spread, the native
planner selected 10.24 s of DATA for the IC-7100, with 3.69 dB modeled
margin. CB/ATS and the shared free-running crystal each selected 196.608 s,
with 6.13 and 6.09 dB modeled margin respectively. The free-running plan
required the wider receive IF. The three CPU replays used seed 12050 and
−5.75 s capture UTC offset. Each recovered DATA 341 and scored physical
quiet with zero gaps. The observed peak magnitudes of the combined slew were
0.0248, 0.3423 and 0.3962 Hz/s respectively, within their selected allowances.
These are individual synthetic replays under the engineering presets.

The same CB/ATS Auto fixture also recovered DATA and scored quiet in
separate Automatic and GPU-only replays on a full RTX PRO 6000 Blackwell
Server Edition. The two reference budgets were each 0.0133333 ppm/s,
with a combined carrier allowance of 0.400028 Hz/s. The realized motion
reached −0.34231 and +0.34134 Hz/s. Each run consumed 3,426,937 IQ samples
with fresh background noise and zero gaps. GPU-only rendered all IQ,
projected all 6,688 rolling rows and evaluated all 209,250 carrier hypotheses
on Vulkan. Automatic used Vulkan for rendering and part of carrier scoring.

The geometry check tests the two signed half-bin edges, an equal-endpoint
midpoint reversal, and a path with irregular slopes. Earlier explicit-override
replays on a full RTX PRO 6000 Blackwell Server Edition used 1 mW at 157 dB path loss,
−174 dBm/Hz noise density, the 3 dB reserve, 30 MHz crystal/CB-SSB and the
diffuse HF Typical 0.5 Hz / 1 ms declaration. The synthetic slew limit was
0.18 Hz/s for this test.
At the requested reserve the modeled test used +14 dB-Hz and 36.936 dB
block E/N₀. The 96-cell word occupied 196.608 seconds. With propagation
seed 12050, opening 1800000000000000000 Unix ns, 2.23 s arrival and −5.75 s
UTC mismatch, Automatic and GPU-only each recovered DATA 341 at 878906250
and scored quiet at 878906346. Each processed 3,426,937 samples and 6,688
rolling cells with zero gaps or extra DATA. The modeled frequency and phase
stayed continuous. The carrier spanned 1,104.734–1,110.464 Hz and its
instantaneous rate reached −0.15401 to +0.15357 Hz/s over the capture.
GPU-only used Vulkan for every rendered sample, rolling cell and explicit
carrier evaluation. Automatic shared rendering and carrier scoring with
Vulkan and kept rolling projection on the CPU in this run. Complete wall
times were 1.08 s in Automatic and 1.27 s in GPU-only.

During development, a 56 dB block E/N₀ strong-signal stress admitted a
wrong word in a purported quiet aperture starting 16.57 seconds before
quiet. The rate-only receiver now applies the existing tracked UTC and
sample-clock compatibility check before it evaluates those apertures.
Three fresh CPU runs and a Blackwell Automatic run recovered correct DATA
and physical quiet at that level, using opening 1800000002048000000 Unix ns
and the same oscillator declaration. A separate +5.75 s CPU replay recovered
two successive DATA words and scored quiet. A wrong-key test and quiet-only
control admitted no DATA. All replays retained fresh cryptographic background
noise. These checks cover the stated synthetic cases and preserve the
one-pass HF regression semantics. They leave field delivery and long-hold
false-admission rates unverified. A later stronger unrelated-key control
with the same explicit 0.18 Hz/s, 96-cell geometry at nominal 154 dB
(42.94 dB block E/N₀) admitted false DATA in two of six fresh-noise trials.
Three repeats of the 157 dB reserve control (36.94 dB block E/N₀) admitted
none. The regression uses the reserve control. The existing decision cutoff
has no qualified false-admission rate for a stronger transmission under an
unrelated key.

##### Daily carrier motion and adaptive apertures

Enter `daily` in **Slew override (Hz/s)** or use `--experimental-daily-carrier`
to reproduce the historical daily carrier-motion experiment. The built-in HF
test suites now exercise the Auto environment. Older reports labeled for the
daily model describe that conditional experiment.
Over a word, the experiment represents the common carrier as
`c + u sin(ωt) + v (cos(ωt) − 1)`, with the origin at the midpoint.
Search the unknown sine and cosine coefficients, including zero, and
allow any independent bias that keeps the complete curve inside the
declared carrier range. The search accounts for frequency quantization,
motion inside each section, and a daily period stretched by the declared
sample-clock error. The receiver estimates the curve from capture
evidence alone. The public UTC launch and key grid stays at 2.048 seconds.
The experiment's shorter affine and quadratic plans also draw their
derivative bounds from the daily law. The Console labels a conditional estimate
**Daily model only**. A radio's oscillator tolerance specifies a frequency
range. A drift law requires separate evidence.

On selected plans, each section uses the symmetric FFT stencil that
gives the best bounded diffuse response for its carrier uncertainty.
The receiver forms each normalized stencil once in the original band,
then shares the corrected rows across all carrier curves and payload
addresses. It accounts for the width-dependent noise and the power that
can leak into neighboring legal tones. The unweighted bin statistic
remains a separate trial. Wider FFT look lengths without tighter carrier
coverage gave little modeled benefit. [Spectral-look comparison](../_ref/algorithms-matrixModem/fsk-long-duration.md#daily-motion-search-and-spectral-loss)

The support bound sums each tone's
maximum legal bin power in the same order as the exact scorer. For
the daily-model tiers it can certify a candidate below the actual
admission threshold. Candidates that can pass still receive full
keyed scoring with the same cutoff and ranking. Automatic checks the
complete bound before allocating GPU score buffers. It runs the mixed
scorer when any candidate could pass. GPU-only scores the full menu.
The decision view
labels the evaluated score when a quiet search includes candidates
proved below admission. The processing tab counts these proofs
separately from exact scoring and exclusions below an exact incumbent.

The extended catalogue uses a separate provisional 20× work allowance
and explicit row, capture, and history limits. It considers longer words
when earlier tiers fall short of the modeled reserve. The most extended
options require a native build because their waveform sample counts exceed
32-bit audio frame ranges. The daily sensitivity claim applies to an
oscillator and HF path within the stated model.

Link and suite planning count the admissible harmonic coefficient cells
and their carrier centers directly. The receiver materializes section
offsets when it needs to score them. The initial implementation delayed
suite startup by materializing each candidate bank during planning.
The direct count matches the receiver's full bank and the native suite
startup and overlap checks pass with it.

Native four-worker checks recovered HF Typical at 169.4 dB with the
adaptive quadratic plan and at 170.0 dB with a daily-model plan at the
full 3 dB reserve. The Aurora Worst 167.0 dB case retained its diffuse
55 Hz and 11 ms declaration and recovered DATA plus physical quiet.

At 172.9 dB, a full RTX PRO 6000 Blackwell Server Edition recovered one
DATA and scored quiet with the 78,336-cell, 44.56-hour plan. GPU-only
scored all 11,442,914 trajectories on Vulkan. A separate Automatic
trial at the full 3 dB reserve recovered with fresh noise and the
opposite clock-error sign, passing all 22 host audits. The initial
CPU path that computed the exact peak even on quiet consumed
0.993–1.013 wall seconds per scored second on four Ryzen 5650U workers.
The admission bound processed two warmed noise-only windows on the same
CPU in 0.0517–0.0520 seconds per scored second, certifying about 21.89
million candidates per 32.768-second window, with no input gaps or false
DATA. A fresh native 170.0 dB full-reserve run still recovered DATA and
quiet. A bounded wrong-key control admitted zero DATA.

At 175.1 dB, the full Blackwell recovered and scored quiet at the full
3 dB reserve with the 204,800-cell, 4.855-day DATA profile. Automatic
passed all 24 score audits and reached 6.715 billion capture samples.
Peak process RSS was about 476 MiB. A separate GPU-only nominal run
scored all 12,437,950 carrier hypotheses on Vulkan, with the opposite
UTC clock-error sign, and also recovered one DATA and quiet. Each run
used the modeled 0.5 Hz diffuse channel, unknown carrier phase and fresh
cryptographic noise. A four-worker Ryzen 5650U run on this profile
processed two warmed quiet windows in 0.08329–0.08369 seconds per scored
second, with no input gaps and about 162 MiB peak process RSS.

On a full Blackwell host with four workers, Automatic's quiet prepass
certified 8,924,872 candidates in each 32.768-second window at the
10,240-cell profile. Both windows advanced without false DATA or input
gaps and took 0.00515–0.00683 wall seconds per scored second. The
separate 170 dB full-reserve DATA trial used the mixed scorer,
recovered the word, scored physical quiet and passed all 22 host audits.

The native 409,600-cell profile reached 176.2 dB HF Typical in a
Blackwell Automatic trial at the full 3 dB reserve. It recovered
one correct DATA and scored one quiet slot with fresh Gaussian diffuse
capture and no wrong words. The simulation processed 13.429 billion IQ
samples with 554.5 MiB peak process RSS, took about 253 seconds of
wall time, and passed all 28 host audits. The on-air duration at this
profile is 9.71 days per ten-bit word and a further 9.71 days to
score one quiet slot. The capture-clock offset was +5.75 seconds.
Four Ryzen 5650U workers processed two warmed noise-only windows in
0.09270–0.09435 seconds per scored second, certifying 21.89 million
candidates per 32.768-second window without input gaps or false DATA.
Peak process RSS was about 183 MiB.

For the same 1 mW HF Typical case, 190 dB remains about 13.7 dB
beyond the modeled limit of this waveform. The daily carrier
uncertainty calls for a substantially wider detector aperture than the
declared diffuse channel alone. Even a supplied carrier path with
ideal spectral weighting reaches about 188.9 dB at this duration
under the current admission target. [Sensitivity and airtime calculations](../_ref/algorithms-matrixModem/fsk-long-duration.md#daily-motion-search-and-spectral-loss)

##### Free-running crystal wide receive IF

The free-running crystal declaration permits 100 ppm of relative RF error.
At 30 MHz that is ±3,000 Hz before baseband clock and channel allowances.
Auto can use a wide receive IF when the SSB capture cannot cover both
signed extremes. The Console shows the required audio edges and receive
tuning. Matrix converts 48 kHz audio directly to 8 kHz complex samples
centered on a 4,500 Hz real input and supports 1,000–8,000 Hz at that input.
The transmitted keyed tones remain in their compact audio allocation,
centered at 1,850 Hz with the default settings.

For USB, set the **receive dial 2,650 Hz below the transmit dial** with the
default waveform, or supply the equivalent wide IF from an SDR. Use
separate receive and transmit tuning and a front end that passes the
indicated span. The sound-card format cannot indicate the upstream radio
filter. Fixed 250–3,500 Hz SSB cannot provide this coverage. The input
waterfall follows the wider receive IF. The transmit and corrected tone
views retain their own frequency references.

The receiver searches both carrier signs and retains the 2.048-second
launch and key grid. An acquired UTC address constrains continuation
timing against its capture clock anchor with allowance for sample-clock
slippage and the scoring aperture. This excludes physically impossible
continuation windows that could contain the previous word's tail. The
simulator uses the declared delayed complex-Gaussian channel for nonzero
spreads and the actual receive IF in its clock model. It renders
post-front-end IQ. Separate PCM checks exercise the converter and known
filter clipping. [HF simulation reference](https://www.itu.int/rec/R-REC-F.1487/en) ·
[Limits of assuming HF stationarity](https://doi.org/10.3389/fspas.2026.1848834)

Automatic can rule out individual carrier shifts below DATA admission and
share remaining exact scores between the CPU and GPU. Device scoring keeps
the active tile and full score evidence for selected audits, then reduces
each trajectory to its exact best result. Audit withdrawal can replay every
affected trajectory. GPU-only scores the complete bank. Suite admission
charges carrier path and scoring workspace alongside renderer memory. The
longest historical estimates below use the explicitly selected daily experiment.

All 13 spreads recovered correct DATA and physical quiet at 154 dB in
separate native four-worker trials at the full 3 dB reserve. The trials
used fresh noise and alternated signed carrier and UTC errors. At 167.5 dB,
HF Typical recovered at full reserve through a two-second interruption
and a 120 ms impulse. A bounded trial with the wrong key admitted zero DATA.
At 168.5 dB, a four-worker CPU replay recovered HF Typical at full reserve
with the derivative-bounded quadratic search and 3.64 hours of DATA airtime.
In the earlier daily-motion suite, the modeled limits were 166.6 dB for
Aurora Worst and 174.3–175.3 dB for the other 12 spreads. The latter plans use
daily carrier motion and 9.71 days of DATA per word, followed by a quiet
slot of the same duration. At 190 dB, the HF Typical plan is 14.78 dB
short of the requested reserve at this duration.

On a full RTX PRO 6000 Blackwell Server Edition, the HF Typical 167.5 dB
GPU-only run scored all 5.32 million moving hypotheses on Vulkan in a
4.93-second simulation. The same geometry completed in 1.77 seconds
on that host's CPU-only route, which proved many misses before exact
scoring. At 166.6 dB, Aurora Worst recovered and confirmed quiet in
Automatic with both independently keyed 3,200-cell visits and the full
55 Hz / 11 ms diffuse declaration. Vulkan took part in rendering and
projection. All trials applied the full 3 dB reserve.

At 175.2 dB, Blackwell Automatic recovered one correct HF Typical DATA
word and scored physical quiet at full reserve. It consumed 13.429
billion IQ samples, took 166.21 seconds in total and 40.20 seconds in
the receiver, and peaked at about 642 MiB process RSS. The realized RF
offset ranged from −2,961 to +2,140 Hz with a +5.75-second UTC clock
error. It certified 189.75 million carrier hypotheses below admission
and used Vulkan for 12,172 moving hypotheses. All 22 host audits passed.
On a Ryzen 5 PRO 5650U with 12 available logical CPUs, the automatic
24-worker CPU budget processed two warmed 32.768-second noise-only
windows at 0.224–0.225 compute seconds per scored second. Each window
certified 323.4 million carrier hypotheses with zero false DATA or input
gaps. Peak process RSS was about 333 MiB. With four workers the shorter
173.5 dB HF Typical profile used 0.351–0.383 compute seconds per scored
second; 166.6 dB Aurora Worst used 0.030–0.032. These service checks cover
warmed quiet input; the Blackwell runs cover receiving DATA and physical
completion at the reported losses.

For suite startup, exact affine and quadratic work counts use the
rounded extrema at the sampled endpoints and nearest sections around
the quadratic vertex. This yields the same carrier ranges as the full
bank without allocating every section offset during planning. The
Test Suites tab reuses its completed fixed-suite plans after the first
run, including when switching between a single suite and **All Test Suites**.

### Choose a waveform from the declared spread

Matrix offers the full set of Fast spread declarations. For ordinary links,
**Auto** compares compatible profiles that meet the modeled reserve. It
uses power-of-two copy counts from 1 through 64 where the position pool
permits and launch periods up to 2.048 seconds. It first keeps plans within
15% of the lowest estimated receiver work. Within that set it keeps plans
within 15% of the smallest reference DSP workspace estimate. The work band
reflects timing variation in brief matched CPU replays. The workspace band
is a planning allowance based on one CPU lane, before local worker stacks
and accelerator staging. Both peers use the same ranking. The operation
still checks the workspace available locally. A selected one-copy 15.625 Hz
word without a tone hold can switch to 31.25 Hz rate and spacing. The faster
plan must meet the requested reserve, keep the nominal keyed bandwidth and
clock and drift trials, and stay within the baseline workspace band and the
nominal fast-link work reference. With **None** spread, Auto can shorten an
unheld single-copy baseline to 62.5 Hz rate and spacing when the one-copy
candidate meets the reserve and both receive-work and workspace bounds with
nominal clock and drift trials. The long-word equal-airtime interleaving
refinement uses its existing absolute work cap to preserve
interruption tolerance. The wide-offset planner retains the shorter full-pool
alternative to extended four-tone holds when it fits the nominal receiver
work reference. These refinements have separate bounds from the base ranking.
After resolving the reference and its RF calendar, Auto applies the
[preferred FSK rates and DATA cost allowances](#preferred-fsk-rates-in-auto).

| FSK rate (Hz) | Tone spacing (Hz) | One-copy DATA airtime |
| ---: | ---: | ---: |
| 6.25 | 6.25 | 5.120 s |
| 15.625 | 15.625 | 2.048 s |
| 15.625 | 31.25 | 2.048 s |
| 15.625 | 62.5 | 2.048 s |
| 15.625 | 125 | 2.048 s |
| 31.25 | 31.25 | 1.024 s |
| 31.25 | 62.5 | 1.024 s |
| 62.5 | 62.5 | 0.512 s |
| 62.5 | 125 | 0.512 s |

For these profiles, tone spacing must be at least twice the declared Doppler value. For Gaussian
spread B = 2σ, the midpoint is at least two standard deviations from either
tone center. For a bounded deviation, the declared extent can reach the
midpoint at equality. Tone duration must be at least four times the
differential delay, leaving at least three quarters of a tone beyond that
delay. Temporal coherence can degrade even when the tone positions are well
separated. HF Worst declares 30 Hz and 7 ms, so 15.625 Hz rate with 62.5 Hz
spacing is eligible. Aurora Worst declares 55 Hz and 11 ms, so it needs the
125 Hz spacing and still benefits from short coherent windows and spread
combining. Auto also considers 125 Hz where it offers enough receiver
headroom to take priority over a larger tone pool. These are engineering limits
for geometry selection. [ITU-R F.1487 spread convention](https://www.itu.int/dms_pubrec/itu-r/rec/F/R-REC-F.1487-0-200005-I%21%21PDF-E.pdf#page=11) · [Coherence and spread](https://web.stanford.edu/~dntse/papers/main.pdf#page=51) · [Matrix tone-spacing analysis](../_ref/algorithms-matrixModem/fsk-lattice-validity.md#adjacent-tones-under-diffuse-doppler)

Selecting a waveform explicitly restricts the plan to that geometry. The
planner rejects a spread where no available geometry meets both conditions.
The guarded position pool, Helper and experimental two-tone hopping belong to the 6.25 Hz waveform.
The compact profiles use position pools of 128, 64, 32 or 16 tones.
All profiles preserve the 1,024 payload hypotheses.

The work estimate includes coarse arrival rows per second, UTC candidates in
the clock window, coarse carrier bins, clock and drift trials, and tones per
word. It also accounts for projection reuse on the rolling nominal grid and
for affine projections. The displayed **Receive work** index is relative to
nominal one-copy 62.5 Hz operation. The same link declarations select the
same geometry on both peers. Local scheduling still selects CPU and GPU
strategies independently. The estimate ranks profiles and cannot certify
sustained real-time capacity on a given processor. Among plans with comparable
work and workspace, Auto favors more keyed frequency positions and then
shorter individual tone dwell as practical measures of exposure. It then favors
less airtime and energy at the declared power. The weak-link path does not
enable Helper or cover. An observer's detection probability needs its own
measured signal, noise, observation length and decision model.
An unpaired 64-cell hold gives an observer with a stable channel and a correctly
placed matched aperture 18.06 dB more energy in one tone than a one-cell
hold at the same power. At equal word airtime it gives the same observer
3.01 dB more energy per tone than a 32-cell hold.
The position pool, fading and the observer's time-frequency uncertainty
also affect activity detection. [Observer trade-offs in wideband signaling](https://doi.org/10.1109/ACCESS.2023.3255181)

The planner sets carrier search from oscillator error, clock trials at zero
and their signed endpoints, and the spread energy aperture from the declared
Doppler width and the receiver's frequency resolution. The 125 Hz waveform
has 15.625 Hz analysis bins with one eligible tone every eight bins.
For a compact waveform on a declared flat link with no drift, the automatic
planner can use only the nominal clock trial when its flat-tone estimate
charges at most 1 dB for the declared clock error. This estimate accounts for
phase excursion across a word and the portion of each tone affected by
boundary slip. The simulation retains the oscillator declaration as its
source of actual injected clock error. Declared spread and explicit receiver
trials use the full selected clock search.

The 62.5 Hz waveform is eligible for Auto with a nominal clock and no signed
drift trials. Its affine search requires explicit waveform selection. This
qualification limit addresses the measured CPU backlog without changing
geometry based on the hardware at either station. The 31.25/62.5 Hz pair uses
the same physical tone frequencies as 62.5/62.5 Hz and half its I/Q rate.
It halves both coarse arrival density and the one-copy UTC address density
while retaining 62.5 Hz tone spacing. Carrier bins can multiply differently
when using the same physical search radius. Explicit 62.5/62.5 Hz with full
trials remains available when both stations can sustain it.

An abbreviated native CPU replay used a Ryzen 5 PRO 5650U, 24 software
workers, 20 ms ingress, a 15 Hz carrier radius and the full ±100 ppm clock
search. The three cases below used a 10 Hz Doppler setting for the spread
aperture. The replay measured two half-second continuations after filling
the receiver. Each profile used a rate-matched, energy-normalized capture
derived from the same fresh-noise source. None admitted DATA.

| One-copy rate / spacing (Hz) | Processing seconds per input second |
| ---: | ---: |
| 62.5 / 62.5 | 1.41–1.45 |
| 31.25 / 62.5 | 0.36–0.38 |
| 15.625 / 62.5 | 0.16 |

The 31.25 Hz rate used four times fewer coherent word scores at the same
62.5 Hz spacing. The 15.625 Hz rate used 9.4 times fewer scores. Its narrower
analysis bins required five carrier trials instead of three. In the 30 Hz
HF Worst control the 62.5 Hz and 125 Hz spacings at 15.625 Hz rate both took
about 0.17 seconds per input second. For HF Typical, the 6.25 Hz waveform
selected at a strong link budget averaged 0.15 seconds per input second
versus 0.37 at the old 31.25 Hz choice, with 5.12 s versus 1.024 s DATA
airtime per word. These CPU windows measure blind work under the stated
search. They give neither sustained capacity nor a receive threshold.

Strong native simulations recovered both DATA words and scored physical
quiet at 31.25/62.5 Hz with 10 Hz Doppler, 6 ms differential delay and 44 dB
block E/N₀, and at 15.625/62.5 Hz with 30 Hz Doppler, 7 ms delay and 47 dB.
Both used the full ±100 ppm clock trials and a capture date near a six-second
search limit. A wrong-key control at 15.625/62.5 Hz produced no admissions.
This checks geometry and the full receive path at those energies. Near-limit
sensitivity and the false-admission probability remain separate checks.

In a bounded native CPU check, the 125 Hz profile recovered and closed three
one-copy DATA runs at 37 dB block E/N₀ under simulated 55 Hz Gaussian width,
11 ms differential delay and a 30 ppm sample-clock offset. Three quiet inputs
and three wrong-key inputs produced no admissions with the same search
geometry. Those samples provide smoke coverage at the planned scale. They
used ±100 ppm clock trials, a 0.25 s acquisition window, an eight-address
explicit ordinal menu and fresh background noise.

In earlier checks on the Ryzen 5 PRO 5650U with 24 software workers, two 0.4 s continued quiet
intervals at 62.5 Hz rate took 0.60–0.65 s of receiver processing per input
second with the flat nominal-clock plan. Enabling ±100 ppm trials for the same
one-copy geometry took 2.04–2.15 s/s. A one-copy 31.25 Hz comparison using the
full clock search took 0.56–0.66 s/s. These short timing checks used UTC
acquisition, 20 ms input chunks, CPU processing and fresh quiet noise. They
show the compute cost of the faster search on this host. Finite samples,
over-the-air sensitivity and broader hardware capacity remain distinct.

The Console EME preset with a verified GPSDO and EME Focused spread
uses [62.5 Hz coded MFSK](#preferred-fsk-rates-in-auto). Without hopping,
DATA and each quiet slot last 0.512 s. Modeled margin is 28.87 dB and
DATA energy at 1.5 kW is 768 J per word.

The earlier 31.25 Hz control used equal rate and spacing. Compared
with 15.625 Hz, it reduces DATA and each
quiet slot from 2.048 to 1.024 seconds with about 28.0 dB modeled margin
against a 3 dB reserve. The 2 kHz nominal placement band has 64 positions
instead of 128. Peers using Auto need the same selection rules to agree on
the waveform. At 1.5 kW, DATA energy falls from 3,072 to 1,536 joules per
word. This reduces transmission exposure time and energy. Interception
probability also depends on the observer and frequency grid.

Two warmed 2-second blind quiet windows on the Ryzen 5 PRO 5650U used
0.390–0.410 receiver seconds per input second for the faster EME profile
with all 12 logical cores and 24 software workers, versus 0.116–0.122
for the slower one. Both kept the full ±100 ppm clock trials and scored
the complete windows without input gaps. On two physical cores with four
workers the faster profile took about 0.77 s/s. One worker on one core took
1.67–1.71 s/s in shorter 1.1-second windows. The two profiles quote the same
150.4 MiB reference workspace. These replay timings characterize the scoped
CPU allocation and blind quiet search.

On [live virtual radios](virtual-transceiver.md#what-the-propagation-model-covers)
the Console **Acoustic** preset keeps the station dial and oscillator
declarations when planning the link. Tune both stations to the same
frequency. The zero-shift baseband case below applies to the standalone
simulation.

The Console **Acoustic** preset leaves the waveform on **Auto** and sets
**None** spread and a 60 dB reserve. Auto selects 62.5 Hz rate and spacing
for the preset's declared budget. One DATA word and
each quiet slot last 0.512 seconds. The 1 W, 4.21 dB loss and −73.5 dBm/Hz
declarations give about 69.8 dB of modeled margin. The flat-link planner
accounts for the declared crystal clock tolerance using the nominal clock
trial. This preset assumes a strong direct path. The 60 dB reserve is an
energy allowance. With **None** spread, the nominal simulation uses a flat
channel. For substantial delayed paths, select
**Acoustic Worst** and **Auto** in Matrix Modem. Its 35 ms differential delay
requires at least 140 ms per tone under the ordinary guard, which selects
160 ms tones and a 5.120-second single-copy DATA word at the same link budget.

The Acoustic message `the quick brown fox jumps over the lazy dog lorem ipsum`
now uses 302 bits, or 31 DATA words and 15.872 seconds of DATA airtime.
The original nominal simulation used the previous dictionary, 30 words
and 15.360 seconds of DATA. Its measured FFT peaks were about 81 dB above the
modeled noise. The extended replay scale separates the strong tones and
their FFT leakage while showing the same input power values.

On the Ryzen 5 PRO 5650U with 24 receiver workers, two warmed 2-second quiet
windows fed in 20 ms IQ chunks took 0.420–0.433 compute seconds per scored
second with detector history enabled. A matched recheck with history enabled
across 20, 50, 128 and 512 ms chunks and full 2-second pushes took
0.414–0.472 s/s with the same scored coverage and no input gaps. The 512 ms
chunks match the maximum IQ prefix the native live queue can combine for
this waveform. An earlier history-off bulk run took 1.05–1.08 s/s, compared
with 0.424–0.430 s/s on recheck. A separate native IQ check with a single 35 ms echo at −12 dB,
±100 ppm clock offsets, and ±5.75 s UTC mismatch recovered DATA and scored
quiet in both runs. Room performance depends on the actual echo strength,
phase and delay.

For native planning with three drift trials, the largest
centered residual is a quarter of the drift bound times the word duration.
The automatic model admits durations with a residual of at most half the
analysis bin spacing. A link that
exceeds the available energy or receiver search limits is reported as outside
the plan. A fitting declaration commits to transmit and live receive and
populates the simulation's block E/N₀, spread and search setup. Console shows
**Applying…** briefly after an edit, including when it has already taken effect.
Text edits settle briefly before application, and active transmissions and
simulations finish with the configuration they started with. Rejected edits leave the
last accepted link active. Accepted plans set default simulated carrier and clock offsets within the
declared oscillator bounds and preserves explicitly edited test impairments.
An injected carrier outside the receiver search is reported with both its
offset and the search radius. Once scoring finishes, Console reports the
number of intended words recovered and whether the expected quiet slot
closed the message. Paced replay continues independently.
A manual geometry change resumes manual settings. Set matching waveform
geometry at both peers. The declared
power sets the drive when radio calibration is enabled. The radio or its
operator controls physical output power otherwise.

The original unshifted 6.25 Hz grid has 352 positions from 450 through 2,643.75 Hz, 6.25 Hz
apart. A cell lasts 160 ms. The profile sends one keyed, constant-amplitude
tone at a time with one phase assignment throughout each held tone. Label
copies change the number of tone slots and hold changes their duration. With
two copies and single-cell tones the DATA block lasts 10.24 s. Hold supports
1 through 32 cells, plus 64 cells on the standard wide grid with at most
four copies. Standard live output renders audio in chunks, so longer
durations do not require a full PCM tape in memory. The optional
experimental in-band 0.4 s schedule uses two one-cell tones per hop and takes 12.8 s for the
same word. Each hop has 20 ms quiet and 20 ms of raised-cosine ramp at each
edge. The guarded HF pool uses 128 positions from 1,475 to 2,268.75 Hz before
nominal shift. It uses a separately addressed codebook with two labels per
position and needs at least two independently mapped copies with in-band hopping off.
Each endpoint uses the selected one or two fully scored quiet blocks for
completion. Capture interruptions leave the interrupted episode incomplete,
and EOF supplies no quiet evidence. Following closure or loss of capture, the
receiver again searches UTC addresses from the observation timestamps.

**Matrix Simulation** defaults to **Declared**, using the accepted link's
oscillator and spread settings. The sample-clock error changes source time
and the audio frequencies. RF error scales with the declared RF shift,
including the [list excursion](#matrix-rf-hopping) when applicable.
A shared reference uses the same relative error for both, with no second
independent phase-noise contribution. Off contributes exactly zero. The
transmit sample grid is the time reference. The relative sample-rate error
warps the simulated capture timeline and determines its sample dates.
Capture UTC bias is a separate diagnostic setting in the native probe.

With an oscillator environment or a measured slew override, Declared mode
applies bounded irregular motion on two timescales. The explicit daily
experiment uses a seeded 24-hour sinusoid with amplitude 85% of the
pairwise ppm allowance and a seeded constant bias in the remaining 15%.
The rate error and carrier are integrated through the samples. Phase
diffusion uses the separate preset coefficient. **Stationary control** and
the **Offset only** environment keep the seeded relative frequency offsets
and phase diffusion. **Manual** keeps the
explicit channel, clock, carrier and drift controls. Editing any of those
controls selects Manual. The page reports the applied model, spread and
observed clock and carrier extrema. As a reference, Icom specifies the
IC-7100's ±0.5 ppm at 430 MHz over 0–50 °C. Applying that figure at 30 MHz
is an engineering assumption. The environment selects a separate motion
allowance from measured warm-up and thermal examples.
[Icom specifications](https://www.icomjapan.com/lineup/products/IC-7100EUR/) ·
[NIST frequency-stability handbook](https://www.nist.gov/publications/handbook-frequency-stability-analysis)

For Gaussian spread declarations the native simulator uses two independent
equal-mean-power Gaussian rays separated by the declared excess delay.
HF Typical gives 0 and 1 ms taps with 0.5 Hz full 2σ power-spectrum width.
The declared bounded profiles use two equal-power rays at the declared
delay and at opposite Doppler edges, separated by the declared width. This
is a fixed edge test. Manual **Gaussian rays** and **Two-ray** keep the
former diagnostic paths available. None is flat. The propagation
declarations do not describe diurnal changes in total path loss, outages,
interference or slow motion of the ionospheric carrier center. Multi-hour
HF measurements show that those can vary with path, local time and solar
conditions. [ITU-R F.1487](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I%21%21PDF-E.pdf#page=12) ·
[Grape HF Doppler observations](https://essd.copernicus.org/articles/15/1403/2023/essd-15-1403-2023.html#section4)

A run uses the active text, file or raw bits draft on Console.
The TX preview renders the first DATA word from the same draft.
Both operations require a valid draft. Developer mode exposes diagnostic search and
receiver overrides in Matrix Simulation. The applied-model readout identifies
diagnostic settings used for the run, including overrides that remain active
when Developer mode is hidden. The accepted link supplies the
initial block E/N₀, and editing that value sets the simulation and TX
preview noise reference. Each new simulation draws fresh Gaussian
background noise from an OS-seeded cryptographic generator. The propagation
seed repeats the fading and modeled oscillator parameters. Replay uses the original simulation's
captured observations. The ordinary simulation dates synthetic capture and
runs the same independent DATA search as live reception. The separately
labeled aligned comparison supplies the modeled DATA timing and address.
Optional, independently keyed cover
adds shaped Gaussian IQ across the selected position pool and its skirts
before the composite enters the channel. Its linear power setting is
referenced to unit mean-square DATA IQ. The cover stops with the last DATA
block and the receiver searches the resulting signal directly. The operation
row reports estimated transmit airtime, supplied playback progress, and a
simulation compute estimate once measured input progress is available.
Replay defaults to fitting the full episode into **3 s**. It reveals measured
post-channel I/Q and FFT rows along a shared sample timeline. Receiver decisions
appear at their scored sample times. Long episodes sample the display rows
across the episode and retain exact diagnostics for scored receipts. **Cancel**
stops computation or replay, and **Replay** starts the retained episode again.

### Observer/RX time

The Console shows **Observer/RX** in both key modes. It divides the modeled
time to detect DATA activity by the mean scheduled duration of one
accepted 10-bit DATA word, including its share of physical edge time. For shared dwells the
estimate bounds elapsed time over the possible opening phases. It counts
new RF choices at physical dwell changes. A smaller ratio means earlier detection relative to
that word. For comparisons across waveforms, read the **time from DATA
start** in the link plan. It includes leading quiet. A hopping plan also
shows the time from the first emission. The word duration can change the ratio
without changing either detection time.

All presets, edits with an accepted link plan, Auto dwell candidates and
suite replays use the [same native estimate](../src/matrix/data_observer.cpp).
A same-site observer knows the start, envelope, corrected frequency grid and
noise density and records all possible frequencies. It has no key or advance
knowledge of the transmitted tones or RF selections. The model chooses one
detector and one endpoint before observing any samples. The target is a
**sufficient time for 90% detection**, with at most 1% false alarm over the
chosen search. An observer may detect earlier. A longer bound alone cannot
establish a privacy improvement.

The denominator is a **word time**. Receiver acquisition, interleaving,
decoding and quiet time can make delivery take much longer. If the bound
exceeds the mean DATA time in the current draft, the Console flags that
in its airtime estimate. For example, a 3× result for a five-word page
is 60% of its mean scheduled DATA time. The same result for a two-word
draft needs more DATA than that draft provides. Neither result predicts
whether anyone will hear the message. The estimate assumes continuous
transmission through the observation, without a final taper or outage.

The link plan also shows a **100-alignment comparison**. This is a
sensitivity check for the cost of searching multiple possible starting
times or tuned grids. One cell must be correctly aligned. Each has its
own full frequency bank. The false-alarm budget is divided across the
cells, even when their statistics are correlated. This example neither
measures local oscillator errors nor changes the Auto dwell rule.

Keyed phase changes suppress persistent spectral lines. A listener can
still combine power without maintaining phase across tone boundaries.
The [native IQ checks](validation.md#matrix-observer-on-rendered-data)
compare both strategies, including a common-phase control confined to
tests. The estimate never assumes a persistent common phase or converts
a ratio of line energies to a detectability gain.

On the [FHSS calendar](#matrix-rf-hopping), a train can start at an RF
boundary or inside a dwell. The first-tone estimate checks both the
external ramp and the shorter observation with the ramp inside the tone.
Longer searches account for physical edge intervals crossed by the
observed tones.

For the 2 mW, 90 dB loss, −137 dBm/Hz, 10 dB reserve example with
32 tones of 16 ms, the native estimate at a 4 s dwell is 72.94 ms
from DATA start and 0.1368×. At 40 s it is 72.94 ms and 0.1419×.
The sufficient detection time is the same in this example while the
mean word duration changes. At 0.4 s it is 32.94 ms and 0.05148×.

For the Auto EME preset with 0.4 s dwell, the modeled times are 29.68 ms
for Fake EU and 29.92 ms for Fake FCC. Their ratios are 0.04637× and
0.04675×. These times fall within the first dwell. The observer searches
20 possible opening channels for EU and 75 for FCC. Below 800 MHz the
two named modes generate identical channel lists at the same settings,
so equal results are expected. The Console uses up to four significant
figures to distinguish nearby ratios.

The HF preset uses 2 mW, 140 dB path loss, −146 dBm/Hz noise and an
IC-7100 shift oscillator. See the [current HF example](#preferred-fsk-rates-in-auto)
for the symbol rate, RF dwell and modeled observation times.
Earlier published estimates for other presets
and dwell settings used the previous calendar. Recalculate the link plan
for the active settings to obtain the current estimate.

**How to read the selected detector**

- **First-tone search** tests all frequency alternatives using the voltage
  envelope. A flat channel has fixed amplitude and unknown phase. It
  accumulates squared gains at the native per-channel IQ cadence. The
  first sample of a shaped rise is zero. For example, the 99.29 dB-Hz
  Acoustic preset needs three 8 kHz samples (0.375 ms) at fixed frequency.
  The diffuse model has two Gaussian paths with the selected delay
  and Doppler correlation. It uses a continuous-time covariance
  integral over the voltage envelope. A single projection stops before
  the first keyed join, ramp-down or one inverse Doppler width, whichever
  comes first.
- **Tone power search** adds short projections while allowing the phase to
  change. It accounts for the number of unknown tone and RF choices. Several
  observations of a single stable tone share its frequency hypothesis.
  On nonhopping rolling holds it can stop after part of the final tone,
  retaining earlier words' observations and charging the whole position
  search for each tone touched.
- **Tone grid power** projects each short observation onto the space
  spanned by every public tone in that channel, then adds powers across
  observations. It charges up to one noise dimension per possible tone
  per observation. That can cost much less than monitoring the whole
  band for long, widely spaced tones. It also avoids trying every possible
  sequence. The model compares covering all RF alternatives at once
  with searching possible RF paths across physical retunes.
- A **channel radiometer** can sum power within each possible RF band during
  the opening dwell. A **wideband radiometer** sums across the entire union
  of bands, excluding gaps and counting overlaps once. Extra bandwidth adds
  noise. It cannot create independent signal fades.

The longer searches use conservative probability bounds. The tone
projections exclude the possible extent of each shaped join and wait for
the delayed path. The radiometers can include those joins under the
assumption that their energy stays in band. All charge the initial
rise once and retain actual elapsed time across guards and physical
retunes. A packed interior opening can taper across multiple tones.
A result above 1× assumes
continued DATA across words. Bounds can change in steps when an observation
needs another tone or dwell, or a different detector. Auto uses the
[candidate dwell rule](#matrix-rf-hopping) as a planning heuristic.

These are theoretical estimates for DATA alone. Unknown arrival time,
repeated testing, oscillator errors, uncertain noise, actual propagation,
interference, cover, Helper and lead-ins can change visibility. An observer
with the public key can also run the decoder. A dash marks an unaccepted
FHSS mode or dwell, missing plan or key, or unavailable estimate.
[Earlier derivation, checks and limits](../_appraisal/algorithms-matrixModem/observer-screen/README.md#observer-estimates-across-matrix-presets) ·
[Energy-detector background](lpi-estimates.md#ideal-radiometer-comparison) ·
[Wilson and Hilferty](https://pmc.ncbi.nlm.nih.gov/articles/PMC1076144/) ·
[Whole-band and channelized detection](../_ref/algorithms-matrixModem/fsk-fhss-interference.md#keyed-detection-can-have-an-advantage)

### DSP workspace

Matrix defaults to using up to **75% of available host memory** for live
receive or a simulation batch. On the Matrix **Console**, turn on
**Developer mode** to show **DSP workspace** at the right of the Operation
row. The dropdown offers 25%, 50%, or 75% explicitly. Matrix
resolves the allowance when an operation starts. Changes apply at the next
receive start or simulation and preserve a running receiver's history.

On native hosts the allowance uses available physical memory and visible
OS allocation limits, including Linux cgroup headroom. A hosted zLab
worker uses the memory available to that worker. In the browser-local
build Matrix uses bounded WebAssembly memory headroom. The allowance is
an admission estimate. An operation reserves its estimated peak DSP
work, including receiver history, worker stacks and host-side simulation
buffers. Allocations grow with the actual work. Concurrent suite cases
share one allowance, and new admissions account for the latest reported
free RAM. The host estimate accounts for accelerator buffers that may
reside in system memory. Discrete GPUs also enforce their device limits.

A session that needs more workspace reports the required and available
amounts. The estimate preserves the receiver's configured waveform,
timing coverage and physical quiet-slot rules. The separate 256 MiB GUI
budget covers received content and history metadata. The rolling prefix
uses the admitted DSP allowance and its geometry and arithmetic bounds.
[GUI content retention](gui-contract.md#received-content-and-drafts)

The ordinary waveform with **6.25 Hz tone spacing** supports an explicit longer link
with **4 visits** and **204800 cells per tone visit**. Use the same setting at
both endpoints and a declared oscillator and spread that support the centered
rolling projection. Start with an accepted link, select four visits and the
hold on **Matrix Modem**, then enter the higher path loss on the **Console** to apply its
updated timing and margin. The link command carries the declarations. Set the
manual visit length at each endpoint before loading a command for the higher
loss. The prefix grows to about **400 MiB** before tracking,
worker and renderer memory. Each per-visit power query retains the original Q12
range. With **Verified GPSDO lock**, the GPSDO None example quotes **195.5 dB**
at 1 mW, −174 dBm/Hz, a 30 MHz shared reference and 3 dB reserve, compared
with the **194.0 dB** quote for automatic waveform selection under the same
verified reference assumption.
It takes about **48.5 days per DATA word**. These are modeled values. The suite
uses the existing Auto catalogue and schedules one replay per enabled run for each case.
[Measured diurnal HF Doppler variation](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1713968/full) ·
[Waveform specification](../_appraisal/matrixModem-FSK.md#interleaver-span-and-lost-hops)

### Automatic interference suppression

On eligible fixed dials a shared FP32 [input filter](../src/matrix/interference.cpp)
examines incoming IQ before keyed search or low-precision projection.
It uses disjoint observations at several time scales. At 8 kHz these are
8, 64 and 256 ms. The receiver does this work once per sample stream,
independent of the number of search hypotheses. It needs no transmitter
settings for a particular interference type.

**Lookahead is automatic.** Live audio and simulation hold recent FP32
IQ before it enters spectral history. The detector keeps working on new
samples. A line that persists beyond the wanted-tone protection interval
can also be removed from its own buffered opening. Ordinary lines need
phase advance within 0.12 cycle of their measured frequency on at least
three quarters of adjacent frame pairs for this earlier treatment.
Dense teeth have their own phase test. Only the consecutive matched
frames of that track qualify. A missed frame, a reused slot or a new
frequency cannot authorize a notch in unrelated earlier audio.

Each opening uses the measured frequency at each original frame and
separate filter state seeded from its first frame. The ongoing filters,
short sweep tracker and impulse limiter run on arrival. The receiver
accounts for existing notches before adding any opening treatment.
The first samples of an ambiguous or unconfirmed line may remain.
The detector never reopens committed spectra. Satellite calendars share
the result through replay and can retain an independent, untouched view
for the long-window satellite background estimator.

The hold follows the longer of the two line confirmation intervals,
plus less than one ordinary detector frame for alignment. At 8 kHz a
16 ms tone needs about 0.51–0.58 s, and a 320 ms tone about 1.28–1.34 s.
The delay is capped at 4,194,304 samples. Each IQ view rounds that
storage up to a batch boundary and reserves one extra batch for input.
The ordinary batch is 16,384 samples. Fixed calendars and rolling
projection can take up to 131,072 at once. The receiver uses what is
already on hand without waiting for another read to fill a batch.
On very slow grids only the still-buffered portion can be treated.
The full confirmation requirement remains. Local admission
charges the buffers and track records separately from the common
waveform comparison used by both stations.

**Processing** shows held IQ separately from scorer backlog. Time,
address and quiet decisions follow the physical sample clock. Before a
retune or at the clean end of a recording the receiver can score the
remaining real samples. No zeros are appended. Cancellation and a
missing interval cannot establish message completion. Native finite
sources use `push_stream` with a final drain. The synchronous `push`
path provides the causal comparison for [paired tests](validation.md#bounded-line-lookahead).

* **Stationary or slowly moving lines.** Up to 24 tracks use a smoothed
  Hann spectrum. A fresh local peak must clear both the in-band median
  threshold and a fraction of the current maximum. Confirmation takes
  longer than three of the longest possible wanted tone holds. When
  more than eight peaks move through an ordinary fixed dial, the shorter
  detector uses the current lobe centers and predicts one frame ahead,
  limited to half a bin. This helps it follow drifting harmonic groups
  that move too far between the longer detector's observations. A satellite
  track can compensate a little filter lag once the measured excursion
  crosses the declared residual-frequency envelope.
* **Dense harmonics and AM sidebands.** A longer transform separates close
  lines. More than eight independently phase-confirmed peaks activate
  this detector. Six suffice to sustain it. One much brighter carrier
  cannot disqualify the group by itself. The ordinary tracker continues
  to follow other lines, skipping peaks within one ordinary bin of a
  confirmed tooth. The dense detector can follow up to 32 teeth. Two
  neighbouring components can briefly cancel, so an established tooth
  can coast for up to two frames with local power and supporting neighbours.
* **Swept whistles.** Short spectra of the residual after both line
  detectors give a coarse frequency. Adjacent
  complex phases refine it. Sustained motion on one dominant ridge beyond
  the declared slew allowance can engage a moving notch. On HF and
  satellites alike the continuous ridge must also travel farther than
  the full carrier uncertainty interval plus two ordinary detector bins.
  Neither test widens the declared search. The notch follows turns
  with fresh data and tolerates at most two consecutive missing short
  observations. A single jump does not establish a sweep.
* **Crashes and ignition ticks.** A smoothed median of residual power sets
  a soft radial limiter after line removal. This keeps a steady carrier
  from being chopped into clicks. During large pulses the receiver also
  reduces the excess entering the next spectral estimates and corrects
  the memory of all active filters in reverse order to avoid ringing.
  Power above 28 times the smoothed median lowers the trigger to eight
  times the median for eight short frames. Another high crest is needed
  to extend that interval. The limiter retains phase
  and a positive gain. Over any interval of `n` samples it can intervene
  at most `floor((n + 2 × short frame size) / 6)` times. No samples are
  dropped or inserted. An exact mute does not lower the estimated noise
  floor and cause a false crash on resumption. Suppression can still
  change downstream scores, including quiet decisions.

The standard flat-tone scope and rolling long-tone excerpts report
incoming IQ, including original impulse positions and phase reversals.
For the optional standard scope the workspace estimate includes the
additional unfiltered history. The rolling scope keeps its existing
excerpts. Coded MFSK diagnostics continue to use detector input, avoiding
a second copy of potentially very long IQ histories.

The three detectors share one budget for the sum of requested notch
half-widths, 9% of the occupied grid or 165 Hz, whichever is smaller.
While following a sweep the receiver allocates up to 65 Hz to it,
at most half the budget if persistent lines also need it. The remaining
line widths scale together. This parameter
does not measure the bandwidth of all attenuation. A wanted tone at the
same frequency can lose energy. Interference that fills the band, analog
overload, clipping and long AGC recovery can still prevent decoding.
The Processing view counts unique treated IQ samples, the maximum
persistent line count and swept and transient samples. The last two
counts can overlap. These are IQ counters. Spectral weighting can
recover a word even when the time-domain filter changed no samples.

Keep both weak and strong wanted signals in field regressions. In the
[Cedar Park HF replays](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261228/README.md),
the earlier suppressor recovered weak injections in crowded 40 m recordings
and lost some stronger ones. A separate 30 m call needed extra start-time
trials. Both cases now have [blind receiver checks](validation.md#blind-reception-on-recorded-hf).
The [archived inputs and controls](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261228/replay.md)
let developers check timing, interference treatment and physical completion
separately. Preserve the original samples for repeatable comparisons.

#### When the receiver cuts off part of DATA

With interference suppression on, the shared coded FSK receiver learns
which frequencies are deeply attenuated. A filter can remove the low
or high end of the signal or leave a gap in the middle. When confident
that a range is missing, the receiver lets a tone in that range contribute
zero evidence for or against a message. If a search window overlaps the
cutoff, it can still use power in the part that remains. This runs before
the keyed placements are compared. It needs no new search or radio tuning.
Normal Doppler tracking and the selected frequency range still apply.

Use the fraction of **signal energy** that survives as a first estimate
of sensitivity loss. For example, losing one quarter costs about 1.25 dB
and losing half costs about 3.01 dB. Half the displayed bandwidth need
not contain half the energy. The result depends on the actual tone visits,
noise and filter. Noise added after the filter can hide the cutoff.
Wide overlapping windows can also leave too little frequency information
to distinguish messages. More signal power cannot replace that information.
See the [paired filter and hopping results](../_ref/interleaving-matrixModem/20270102-receiver-passband/README.md)
for measured departures from the energy estimate.

#### Interference in spread searches

Eligible noncoherent coded spread searches also weight the energy of
each physical FFT bin before forming the shared sliding history. A
lower quintile of up to 64 preceding disjoint spectra provides a reference
when a crash raises the entire band. The receiver reduces the influence
of transient excess and repeatedly bright bins. For one or two looks per
tone, a peak carrying over a quarter of the energy and over 58% with its
two neighbours keeps its full contrast. This check covers the entire
capture because an offset edge tone or auxiliary carrier can be outside
the central noise sample. Longer integrations retain bounded
evidence for concentrated tones. All search windows see the same
background estimate. A pilot-subtracted view uses its own residual
energy and never trains the estimator a second time.

For 3–19 looks, repeated excess and **separated** peaks engage a
frequency-dependent window. A Hann check counts the strongest lobe and
its two neighbouring resolution cells on either side as a single source.
Only disjoint, full looks train the two activity estimates. This protects
isolated bright DATA and avoids treating the many sidelobes of a single
tone as separate interferers.

On a crowded look, each physical bin uses a weighted combination of its
original complex coefficient and its neighbours one **unpadded** bin
away. The receiver chooses a taper between rectangular and Hann, then
uses the resulting power to scale the original coefficient without
rotating it. The median and lower quartile together limit how far
interference can push up the local noise estimate. A moving peak loses
influence quickly while the bin retains useful evidence once the peak
has moved on. A strong observation above its own historical background
still contributes bounded positive contrast. After persistent frequencies
are attenuated in IQ, one keyed tone can dominate the rest of the look.
For each bin individually, the cap on that contrast rises from 1.25 to
4 as the tapered power rises from 10% to 40% of the full coherent
single-tone power. The history penalty still applies. A bright peak
cannot raise the cap for neighbouring interference.

This works on the existing CPU or device projection before any rolling
sum. The additional scratch is at most 256 float powers on the stack
and one running activity value per guard. There is no additional FFT,
keyed search, candidate list or retained IQ stream. See the
[implementation trials](validation.md#crowded-hf-spectra-and-sub9).

Blind timing also needs a narrow check when a stable tone falls near
the centre of a spread search. On fixed channels with 2–10 looks, one
padded bin on either side, one window and enough unused positions in
the row, the receiver keeps a second energy for each position. It adds
the complex centre coefficients **within one hold** before squaring.
It never adds phase across keyed changes. The broad search still tests
all words and starts. If it misses, the receiver can check the two
strongest distinct timing, address and clock proposals with positive
evidence. Each check uses just the proposed word and the same physical rows.
The cutoff includes a full extra alphabet penalty for selecting on the
same audio. The actual row distribution still limits the score, and
quiet completion still requires real samples. This operates independently
of the interference switch. It adds no second FFT or IQ replay. The
sliding complex buffer uses the existing workspace allowance. A full
row, configured start, hopping or wider search keeps its original path.

At 20 or more looks per tone the integration already averages many
ordinary fluctuations. The short-term weighting then requires stronger
evidence. It intervenes only if repeated peaks raise the smoothed
occupancy to 25%, the estimated floor exceeds five times its reference,
or a line exceeds 40 times the current floor. The independent long
multi-window satellite estimator still sees the original input.

For long single-window energy integration, the ordinary spread estimator
can also use earlier, disjoint whole holds. A line that is faint in each
short transform can dominate an entire word.

Fixed-frequency coded MFSK with 16–64 positions and at least 20 looks
per tone now also checks finer frequency structure. This applies both
to Auto's centre-only search and to a spread of one padded bin. The
receiver combines the existing complex projections for **four looks**
at 20–160 looks per tone, and **eight looks** at 320 and above. It adds
power between groups. For the 62.5 Hz grid this needs stable phase for
only 64 or 128 ms, even on an hours-long page. Groups that straddle a
candidate tone boundary stay out of its sum.

The receiver learns each frequency's background from disjoint holds,
delaying updates by one hold so a candidate never trains on itself.
After two reference holds, repeated excess in at least two frequency
cells can activate the finer estimate. These cells can belong to the
same source. It limits each position's contrast against its own history
and gives less weight to ambiguous edges. A refined hold with two
nearly tied positions contributes less than one with a distinct peak.
The whole row gets between one quarter and full weight as the gap
between the strongest and next position grows to four background RMS
units. Every placement retains the same ordering. The scorer computes
the moments of the resulting row. The ordinary estimator remains in
use during startup, on an unremarkable background and if saturation
leaves no useful contrast. During startup its row standard deviation
is bounded at three single-bin noise RMS to limit the influence of a
blocked opening. A retune clears the estimate.

The same host code processes CPU and accelerator projections once for
all clock, key, opening and interleave hypotheses. This adds a bounded
power ring to the workspace estimate, with no extra capture history
or new search dimension. Coherent, hopping, Helper-assisted, satellite
tracking, wider spread and multiple-window searches keep their own
estimators. See [long HF replay results](validation.md#long-hf-interference-and-drifting-sub9-lines).

#### Coherent sections for slow HF tones

The agreed schedule fixes the candidate tone boundaries. The receiver
still has to account for carrier error and the phase response of the
path. The [section integrator](../src/matrix/mfsk_sections.cpp)
rotates successive 16 or 32 ms FFT coefficients to each trial frequency,
sums them within a section and accumulates the powers of disjoint sections
inside the candidate tone. The standard ceiling of 640 ms comes from the
[30 m field comparison](validation.md#coherent-sections-on-30-m).
The [field record and maintenance lessons](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/README.md)
connect the Oregon and Virginia captures to the
[native replay](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/replay.md),
including the failed searches and the measured IC-7100 passband.

With interference suppression on, fixed-dial coded MFSK can use sections
for 16–64 positions, at least 20 looks, one window and tuning uncertainty
within one padded FFT bin. Hopping, Helper, satellite, wide-offset pools
and very long full-symbol coherent reception keep their own estimators.
The receiver chooses an exact divisor of the hold, at least four looks,
before testing words. For section duration `T` and tone duration `H` in
seconds it checks the following bounds.

- The frequency spacing is `0.5/T` Hz. A tuning radius `R` in Hz needs
  `1 + 2 floor(2 R T + 0.5)` offsets, limited to 29. The nearest trial
  is within a quarter cycle. At 640 ms, 10.938 Hz fits and 11.328125 Hz
  rounds outward to 31 offsets, requiring a shorter divisor.
- The propagation width times `T` must fit half a cycle. Declared
  oscillator phase diffusion times `sqrt(T)` must fit 0.2 rad.
- Each offset is accumulated across the whole tone. Declared slew
  times `H` must fit one section frequency step. Environmental slew
  also counts when the radio has no explicit guarded search.

A shared preference tracks recurring excess at each offset over about
48 sections. The maximum weight ratio is 3 to 1. Every offset stays
eligible after fades. The receiver limits individual powers to five
times the row mean and bounds the row variance. Exact clean-grid sums
and an active long-tone interference refinement take priority.

The receiver can retain complementary evidence in one physical row.

- A guarded five-bin search with at most 0.05 Hz/s slew and 0.1 Hz
  propagation width keeps 20% of the normalized broad power and 80% of
  the section estimate. The full capture guard stays in force. Faster
  or wider guarded searches keep the ordinary detector. A blend cannot
  guarantee every reception the broad detector would make alone.
- In centre-only power mode, a 640 ms bank can be joined by a 1.28 or
  2.56 s bank if the propagation width is at most 0.1 Hz, oscillator
  diffusion is declared and both banks fit. The longest eligible bank
  contributes 60% and the 640 ms bank 40% after separate normalization.
  This retains evidence through unexpected phase changes. Manual
  searches with no diffusion declaration keep the standard ceiling.
- For full-symbol coherent reception the existing mix is 35% full-symbol
  and 65% section power before scaling. With a single frequency in
  unguarded power mode the short-look sum contributes at a matched
  noise scale to protect against residual phase cancellation.

All these choices precede keyed placement. CPU and device scoring use
the measured moments of the combined row, including correlation, with
one word decision and the same quiet-slot rules. The planner charges
the selected banks for work and storage without extra link-budget
credit. These costs can affect Auto ranking. Both ends still need the
same agreed profile, including copies, layout and channel address.

#### Using scheduled phase across coded tones

A separate
[phase retry](../src/matrix/mfsk_phase.hpp) uses the canonical quarter-turn
draw for each tone and the candidate word's position at that tone.
It is restricted to an exact configured start with full-symbol coherent
reception, no clock search, one lane, 2–160 looks and at most 256 tones.
It requires explicit diffusion within 0.2 rad over the word, combined
carrier radius and propagation width within one eighth of a cycle over
the word, and slew times squared word duration at most one eighth of
a cycle. A discontinuity removes exact timing. Ordinary blind reception
and live GUI operation use the section and power detectors. The GUI
offers exact timing for aligned simulations.

Power has first admission with a two-branch allowance. On a miss the
CPU removes each scheduled rotation, combines normalized complex
coefficients and tests a common phase. Its conditional tail calculation
charges all 1,024 candidate words and 16 directions. A phase delivery
reports the full tone count in `coherent_window`. The [bank](../src/matrix/coded_mfsk.hpp)
charges the extra complex history only for eligible receivers. Frequency-
dependent multipath and rapid channel changes can still make power the
better detector. See the [paired receiver results](validation.md#scheduled-hf-receiver-checks)
and [earlier section experiments](../_ref/algorithms-matrixModem/fsk-hf-section-length.md).

#### Row weighting and line tracking

For narrow noncoherent coded spread searches and the long centre-only path, the receiver also
limits the influence of a high-variance row during acquisition. All
positions in that row get the same scale, including its mean and corresponding
variance. Centre-only rows with nearly all power concentrated on one
tone retain their original sum. This also applies when a clean window
straddles two consecutive on-grid tones, protecting the timing peak.
The [paired trials](validation.md#joint-interference-rejection)
include failures under strong mixtures. These treatments precede shared scoring and
leave the on-air waveform, search hypotheses, decision cutoffs, gap handling
and physical quiet requirements intact. No receiver precision mode changes.

The line detector bypasses hopping, Helper-assisted reception and
grids with fewer than 16 positions except for Sub9. On Sub9 the
detector measures a wider, decimated IQ band before the five-position
search. The notch budget still follows the narrow DATA grid. An ordinary
Sub9 line must keep its phase advance within 0.12 cycles of the estimate
from consecutive spectra during confirmation. A discontinuity restarts
confirmation. Once a line qualifies, the detector uses the current peak
and leads the measured drift by at most half a detector bin. This limits
lag during the long Sub9 measurement interval. Ordinary tracking still
tolerates brief phase noise and fades. The short-look spectral weighting above applies
only to eligible coded MFSK.

Alternative satellite calendars share one
filtered capture with the longest hold and narrowest bandwidth constraints.
Long noncoherent satellite searches with multiple spectral windows and
at least 20 looks keep their existing per-bin background estimator and
unmodified IQ. A mixed bank stores both versions of the same capture only
if the extra ring fits its workspace budget. Otherwise, or when another
calendar explicitly opts out, the bank shares original IQ. A capture gap
clears spectral, tracking and transient history. Reception needs neither a training signal nor a reply. See [the replay checks and limits](validation.md#matrix-interference-reception).

### Test Suites

The [case study of human-curated tests](../_ref/algorithms-matrixModem/human-curated-test-suites/README.md)
explains how the suite evolved and why some historical logs use different
conditions. The instructions below describe the current controls.

In Developer mode the last Matrix tab, **Test Suites**, has separate HF, Sub-9kHz,
Earth–Moon–Earth, Acoustic, and VHF/UHF groups. Each HF, VHF, and UHF
oscillator suite covers every Console Doppler / delay declaration, including None.
The suite names **Mediocre** and **IC-7100** replace the earlier
**CB-class** and **IC-class** labels. The underlying oscillator declarations
are unchanged, and historical results may use the earlier labels.
Each case logs its Wide IF, preamble and shift-tuning settings. Wide IF rows
include the receive center and required audio band. Preamble rows give the
number of lead-in words included in the late-entry replay. Fixed USB
receive-dial offsets are relative to the transmit dial. Completed automatic
sweeps include the command count, final correction relative to the configured
receive dial, and confirmation state. Unfinished replays label the RF setup
as planned.

**SSB filter** simulates receiver selectivity in HF, VHF, UHF and EME
suites, including Wide IF, Clock sync stress and False Admissions. The
default is **IC-7100 Soft · 2.4 kHz** to exercise a rounded passband.
The selection stays fixed through a batch and its **Test to Fail** rounds.
**Off** preserves the baseline, including the existing Helper tuner IF.
Acoustic and Sub9 cases show **n/a**. An HF case using a Sub9 *spread*
still uses the selected radio filter. The suite keeps the same transmit
waveform, oscillator errors, search and pre-filter link margin. A wide
search cannot recover energy lost outside the passband.

The [IC-7100 manual](https://www.icomjapan.com/support/manual/2288/)
lists SSB presets FIL1 (3.0 kHz) and FIL2 (2.4 kHz) in section 5. Both
offer **Sharp** and **Soft**. The simulation uses the USB tone sweep in
[Farson's IC-7100 evaluation, issue 3, Tables 6–7](https://www.qsl.net/ab4oj/icom/ic7100/7100notes.pdf#page=12).
Table 7 measured a single receiver at 14.1 MHz with AGC off, relative
to the response at 1 kHz. Soft attenuates tones well inside the passband,
and the low and high edges differ. The 2.4 kHz models interpolate the
measured levels in dB from 250 through 2800 Hz and align 1500 Hz audio
with the selected IF center. They assume the operator centers the filter
on the channel. The **3.0 kHz Wide** models expand the inner ±1200 Hz
to ±1500 Hz and retain the same transition widths. This extrapolation
has no independent 3.0 kHz calibration.

The unmeasured skirts use the approximate 3.5 kHz width at −60 dB
inferred from Table 6. Its S-meter test at 10.1 MHz gave −6 dB widths
of 2.57 kHz Sharp and 2.47 kHz Soft. The model prioritizes the more
detailed audio sweep where those methods differ. The resulting −6 dB
widths are about 2.50 and 2.31 kHz respectively. The modeled Sharp
width at −40 dB is about 2.95 kHz, consistent with
[Icom's 2.4 kHz Sharp selectivity limits](https://www.icomjapan.com/lineup/products/131/?open=4).
At 3.2 ksample/s the ±1600 Hz Nyquist limit truncates the outer skirts,
especially for Wide.

A complex linear-phase FIR with about 16 ms delay filters the entire
noisy IQ mixture, including interference, Helper and Auxiliary. Phase
and delay are modeling assumptions. Overlap-add carries history across
render blocks and dial changes, including the final decay. Tuning and
DATA scoring see the filtered samples without gain compensation.
Wrong-key exposure requires a whole word's residual carrier to stay
inside both the realized −6 dB edges and the active keyed search.
Individual tones can still be attenuated. The native
`test_matrix_simulation --ssb-filter` check covers response, continuous
filtering, pilot processing, noise, DATA and wrong-key exposure.

The separate **Clock sync stress** box runs **HF Mediocre - All Spreads
(clock sync)** with 10 ms clock error per station, a 10 ms region, 0 ms offset
and 70 ms audio error per station. This gives an ingress window from −25 to
+165 ms before sample-clock and aperture guards. The test uses the same HF
Mediocre plans, spreads, impairments, run selections and DATA/quiet checks.
Each replay logs the declared timing and the simulated arrival bias. The
ordinary HF and aggregate buttons keep their original coverage and timing.

A four-lane native CPU check of this button's 13 plans and three default
overlaps passed 38 of 39 replays. The Sub9 Moderate **spread** on the HF
link missed DATA at −20 dB overlap (propagation seed 834110, requested
start Unix 1800000000 s). A follow-up fed the same fresh IQ chunks
and timestamps to the guided and default searches. Both missed
that realization at the same peak energy score of 13.073. Both decoded
HF Typical and scored quiet at −20 dB overlap (seed 834119). For that
capture guidance cut CPU energy evaluations from 1,543,785 to 231,954.
The seeds reproduce the channel and timing draws. Each new simulation
uses fresh noise and a new interfering key. These observations compare
search work and decisions on individual captures, without establishing a
delivery rate or an end-to-end speedup.

**Wrong-key overlap** controls runs **1–3** of each regular reception case.
The defaults are **−20 dB**, **−3 dB** and **no overlap**. Each dropdown
offers skip, no overlap, +3 dB, −3 dB, −10 dB and −20 dB. A positive value
makes the unwanted station stronger. The setting compares nominal received
powers before fading and interruptions. **No overlap** retains the ordinary
noise, channel and scheduled outage.

Runs **4–7** test **FHSS** independently with the same suite settings. They
default to **Fake: FCC** with **0.4 s**, **20 s**, **40 s** and **0.4 s** dwells,
respectively, and **30% FHSS loss** each. Each run can use a different
channel set, dwell (including Auto) and loss probability. **Fake: List**
uses the last successfully applied list on the Matrix FHSS tab. The planner
quotes the link again with the selected hopping geometry. For HF, VHF
and UHF it repeats the suite's 0.1 dB loss search, since dwell guards can
reduce the supported path loss. Fixed-loss cases retain their declared loss.
The log explains skipped cases, including missing lists, incompatible Sub9
waveforms and Acoustic tones too long for a 0.4 s dwell.

Each of Runs 1–7 has its own **carrier** selector. Runs 1–6 default to **None**.
Run 7 defaults to **Helper Carrier +13dB**, so it uses Run 4's default
hopping conditions with added pilots and Auxiliary. The two runs draw
their obstructions independently. Changing one run leaves the others alone.

* **None** sends DATA without pilots or an Auxiliary beacon.
* **Helper Carrier** sets total power to 2 mW, 100 mW, 4 W, 40 W or
  1.5 kW, or to +3, +13, +16, +17, +26 or +42 dB relative to that
  suite's DATA power. DATA keeps its declared power. The remainder feeds
  the two pilots and the beacon using the Console split. For example, the
  HF suite's 1 mW DATA gives a +13 dB total of about 19.95 mW.
* **Aux only** keeps DATA, omits pilots and sends the beacon at +3, −3
  or −10 dB relative to DATA.

Regular suites use a blank callsign and the standard 90 dB ratio limit,
independent of the Console. The report identifies selected carriers and
explains skipped cases when a fixed total leaves no power after DATA or
the Sub9 waveform cannot carry the beacon. DATA reception and scored
quiet remain the success criteria.

**Run 8** adds one to three randomized steady carriers. **Run 9 family**
selects Mixed (the original combination of lines, a comb and bursts),
Swept whistle, AM harmonics, Dense comb, Lightning or Ignition.
The family controls simulation input only. The receiver gets no family
label, component frequencies or seed.
Each has an independent **skip** (default), **3**, **10**, **20**, **30**
or **40 dB** selector. To isolate one run, skip all the others. A positive
value is the total interference power above nominal wanted DATA power
before receiver filtering. These are regular reception runs, independent
of the wrong-key and hopping controls. The normal channel, noise,
scheduled interruptions and selected SSB filter still apply. The log
identifies the interference setting and seed. See the
[channel definition](channel-models.md#matrix-receiver-interference).

In four native CPU checks of the EME GPSDO OCXO suite, default Run 7
recovered DATA and scored quiet twice. Each miss had one fully attenuated
dwell and one elevated-noise dwell out of three. Switching just Run 7
to Fake EU, 20 s, 5% loss and Aux only −10 dB gave four completions,
each with one unobstructed dwell. These checks verify settings and
reporting. The small independent draws cannot compare sensitivity.

The oscillator report counts actual RF changes after the first tune.
Earlier hopping replays used one fixed RF error scale and omitted
synthesizer phase changes. Re-run them before relying on their sensitivity
or completion results. Earlier non-hopping controls keep their meaning.

In weak-link loss runs the simulator uses one gain throughout the capture,
limiting nominal complex noise RMS to one. The same gain applies to signal,
noise, echoes and the FFT noise reference, preserving the full +90 dB
contrast without tripping the receiver's external IQ amplitude guard.
The old unit-signal scaling produced 1,197 artificial input gaps in a
0.4 s HF check with 39 noisy dwells.

**Earlier bounded replay check.** Before the coded MFSK obstruction
correction, the native suite adapter ran one DATA word on
HF Worst, IC-7100, 159 dB fixed loss (15 dB-Hz), Fake FCC, UTC 1800000000,
seed 0x15492 and two CPU workers. At 0.4, 20 and 40 s the simulator counted
255, 4 and 2 changes. All three recovered DATA and scored quiet at nominal
strength and again with 3 dB attenuation. With fresh 30% obstruction
draws, 0.4 s missed (22 muted and 35 noisy of 256), 20 s recovered and
closed (one muted of five), and 40 s missed (two muted and one noisy of
three). All nine captures had zero input gaps. These are individual draws
at a bounded test loss, independent of the suite's maximum-loss search.

Each transmitted dwell has an independent chance of obstruction, selectable
from 1%, 5%, 10% through 90% in steps of 10%, 95% and 99%. An independent
cryptographic key for each replay selects affected dwells and assigns the
two effects with equal probability. One removes the wanted signal during
that dwell. The other raises the random background noise floor by 90 dB.
All DATA groups in a shared dwell use the same draw, even when the
payload changes. Repeated visits to a frequency have separate draws.
Quiet slots are excluded.
The receiver gets the resulting samples without the obstruction schedule.
These runs omit the overlapping station and the ordinary scheduled tone
interruption. The log gives transmitted, fully attenuated and noisy dwell
counts. A short replay can have uneven counts or no obstructions.

**Skip** omits a run. To replay a single baseline, select **no overlap** for
run 3, set its carrier to **None** and skip the other six runs. Skipping
all seven leaves regular suites idle. Neither False Admissions test reads
these settings.

Starting a suite fixes the selection for that batch and all its Test to Fail
rounds. Runs have independent seeds and can execute concurrently. The report
keeps their run numbers, including after a skip. For each enabled run the
receiver must still recover the intended DATA and satisfy the existing
physical completion, tuning and input coverage checks. An unexpected word
fails the replay even if the intended word also arrived.

An overlapping station sends continuous random DATA with one fresh unrelated
key on the planned FSK grid. It starts with a fractional-tone timing offset
and independent phase, stays active through the wanted outage and closing
slot, and has separate diffuse fading. The two stations start on the same
RF shift trajectory so a wide IF cannot silently separate them. Audio clocks
are independent unless they also set a nonzero shared RF shift. A restart
of the wanted radio can separate the two carriers. Both signals pass through
the same simulated receive tuning. The CPU mixer shares the receiver's
worker allocation and adds the second waveform to the existing noisy IQ
buffer before acquisition. The receiver has no access to the interfering
key, payload or timing. The log separates mixing work from receive work.

A [five-profile CPU comparison](../_appraisal/algorithms-matrixModem/keyed-overlap/README.md)
recovered the intended word and scored closure in 60 of 60 overlaps at the
four dropdown power levels and 15 of 15 standalone controls. Stronger
interferers beyond the menu exposed losses, including a long blind search
when Acoustic Worst missed the opening. These are individual simulated
outcomes. They do not establish a delivery probability or a hardware limit.

**Nearby Acoustic overlap.** The link margin compares the wanted signal
with background noise. A much louder asynchronous FSK station can change
tones during a receiver cell, spreading power into several bins and
masking the wanted signal even when that margin is large. The 62.5 Hz
rate and spacing receiver can also look for the beat between stations in
the measured IQ. This applies to one-copy, nonhopping UTC words with one
cell per tone, default thresholds and at most one half-bin of carrier
search on each side. It excludes fixed timing, fine-phase and Helper
searches. The ordinary detectors retain priority. If they admit a word,
the beat can refine timing only for that same word and UTC address.

Otherwise the additional detector needs at least 16 of 32 tone positions
and a conditional placement score that clears the full opening trial
count plus four decimal orders of safety. Interruption or an ambiguous
tone can cost a vote. The receiver still waits for scored quiet to close
the message. No extra bits, airtime, preamble or knowledge of either
station's signal level is required. This approach depends on reasonably
constant amplitudes within cells. Clipping, reverberation, deep fading
and additional stations can spoil the separation.
[Matched captures and limits](../_appraisal/algorithms-matrixModem/keyed-overlap/README.md#nearby-acoustic-recovery)

Accepted cases log **Modeled Observer/RX** using the same [observer
estimate as the Console](#observerrx-time). The suites use the replay's
configured C/N₀, including Acoustic attenuation and any simulator energy cap.
The ratio compares modeled DATA detection time with one planned DATA word's
airtime. Each logged estimate includes the detector and elapsed time. It
describes the intended link alone, before interference or random FHSS loss. The
log reports random interruptions and receive results separately.

The planned RX line gives the carrier search family, physical IQ rate and
declared RF and sample-clock allowances. A successful DATA receipt names
the detector statistic and whether it used a continuous carrier fit or a
split carrier fit. A split's tone boundary is the receiver's fit. The
scheduled RF interruption in runs 1–3 has its own timing in the log. Scores are
detector quantities, with keyed placement reported as a conditional tail
score. Their distance above cutoff gives no conversion to dB or to a
field delivery probability. One logged near-cutoff EME Wide IF replay and
one Sub9 OCXO Moderate replay both recovered DATA and scored quiet in
separate CPU controls with fresh noise. For a Sub9 suite replay use the
logged UTC opening and seed with `--arrival-window 20` to reproduce its
51-sample acquisition start window.

| HF suite | Baseband clock | RF shift oscillator |
| --- | --- | --- |
| IC-7100 | Free-running crystal | IC-7100, ±0.5 ppm per radio |
| GPSDO | GPSDO XO | Shared baseband reference |
| Mediocre | Free-running crystal | CB SSB / ATS Mini V4 SSB, ±20 ppm per radio |
| Free-Running Crystal | Free-running crystal | Independent free-running crystal |

The HF group uses 1 mW TX power, −174 dBm/Hz noise density, a 3 dB planning
reserve, a 30 MHz RF shift, Auto waveform selection and the Auto oscillator
environment for each equipment pair. Each case chooses
the highest accepted path loss at or below 210 dB in 0.1 dB steps. Accepted
loss can differ with the platform's supported sample range.

#### Paired FHSS obstruction replays

The native CPU check compared the receiver at `4918552f` with the
obstruction correction on the same post-channel IQ in each pair. Success
required every expected word in order and scored quiet closure. An opening
alone did not count for a two-word message.

| Obstruction per dwell | Captures | Previous complete | Revised complete |
|---|---:|---:|---:|
| Off | 42 | 41 | 41 |
| 10% | 8 | 4 | 8 |
| 30% | 66 | 14 | 57 |
| 50% | 8 | 0 | 7 |
| 70% | 8 | 0 | 1 |

At 30%, correct openings rose from 18 to 60. Three revised receptions
closed after the first word and missed the continuation. No previously
decoded word was lost. Neither receiver produced incorrect DATA or
admitted DATA in eight further wrong-key captures. These small case sets
differ in geometry and signal strength. They do not estimate a general
loss curve, false admission probability or on-air range.

The checks used Fake FCC, blind UTC acquisition, a −5.75 s clock offset,
one quiet slot, crystal and IC-7100 oscillator models, −174 dBm/Hz,
3 dB reserve and two CPU workers on a Ryzen 5 PRO 5650U. The two-word
cases included HF Worst at zero shift and HF Best at 14, 144 and 450 MHz.
At 30% obstruction, seeds 7633 and 16176 covered 0.4, 20 and 40 s dwells.
Of these, the eight 0.4 s captures went from zero openings to eight.
Seven also recovered the second word and closed on quiet. Additional
short-dwell pairs covered 1.9 MHz FT8 Disturbed, weaker signals and
single-word HF cases. Fresh 1 s dwell checks with seeds
50147 and 61871 recovered six of eight complete messages at 30% and one
of eight at 70%. A word wholly lost in one long dwell has no surviving
payload evidence. Interference can also look like physical quiet.

The 0.4 s comparison with seeds 4511 and 8191 used 1 mW and 155 dB
loss at zero shift or 152 dB at 14 MHz. At 144 and 450 MHz it used 40 W
and 193 dB loss with +10 dB on the opening and −6 dB on the continuation.
The two-word holdouts used nominal and 3 dB weaker paths with seeds
12931 and 23487. The single-word checks used seeds 20009 and 8769 at
159 dB loss and included 160 dB loss for the 1.9 MHz coherent case.
Over the first 108 paired captures, adding burst rejection to normalization
recovered four more openings and seven more continuations. Both a
sustained gain rise and a separate gap/reset control recovered both
words and closed on quiet on all eight clean 0.4 s captures.

With two passes per binary on those eight clean captures, median receiver
processing time was 1.29 ms per input second before and 1.31 ms after.
This short CPU check timed native IQ ingestion through decisions with the
detector display off. Estimated receiver workspace increased by at most
5,461 bytes in the 108 development captures. The later 1 s checks used
separate captures.

An additional HF IC-7100 comparison outside the table used the suite's
30 MHz shift, HF Worst, 1 mW, 30% obstruction and seeds 0x15492 and 9251.
The fixed 157 dB loss kept all received IQ available for paired replay.
At 0.4, 20 and 40 s dwell the previous receiver completed respectively
0/2, 1/2 and 1/2 single-word messages. The revised receiver completed
2/2 at each dwell. This check did not search for a new path-loss ceiling.

#### Comparing the earlier HF suites with Auto

The earlier 52-case runs used the experimental daily carrier family for
independent RF clocks and tight locked-reference allowances for GPSDO.
The earlier 130-case run used the Indoor operation bounds for every
oscillator and tested RF interruptions. GPSDO Auto now selects the locked
envelope. The following historical planner comparison used None,
1 mW, 30 MHz, −174 dBm/Hz and a 3 dB reserve. It predates extended
HF pages. At the GPSDO XO 194 dB test point, current fixed HF Auto
uses 35 rounds with 81.92 s tones (91,750.4 s per ten bits). This
is a planning estimate for the specified stable channel.

| Equipment | Auto quote | Conditional comparison |
| --- | --- | --- |
| GPSDO XO | 194.0 dB, 24.27 days, 32 visits of 12,800 cells at 6.25 Hz spacing | 179.8 dB, 9.71 days, 409,600 cells at 15.625 Hz spacing with Indoor operation |
| IC-7100 | 178.6 dB, 9.71 days under bounded slew | 184.2 dB, 12.14 days under the experimental daily model |
| CB SSB and free-running crystal | 157.2 dB, 98.304 s, 48 cells | Earlier 176.2 and 175.2 dB quotes each used a 409,600-cell daily trajectory |

At 30 MHz, the declared GPSDO XO envelope is about ±15 Hz with Indoor
operation and ±0.003 Hz in Auto. The locked envelope enables the centered
diffuse projection. Both quoted words contain about 6.71 billion IQ
samples. The 14.2 dB quote difference comes from about 4 dB of airtime
and about 10.2 dB of modeled required E/N₀. Verify the reference stability
over the operating interval before applying the locked estimate.
[GPS-disciplined clock response to environmental transients](https://www.nist.gov/publications/measurement-transient-environmental-effects-gps-disciplined-clocks)

A bounded 178 dB CPU replay of the earlier shared-reference Auto plan
recovered DATA and scored quiet after an oscillator phase interruption.
At the same loss, current Auto uses coded MFSK at 1.5625 symbols/s and
4,198.4 s per word. The native replay recovered DATA and quiet again.
A 165 dB replay with a separate RF GPSDO and ordinary crystal audio clock did
the same after a 3.84 s RF outage and a return from −2.80 mHz to +2.85 mHz.
The replays used blind UTC acquisition with −5.75 s of clock mismatch.
An earlier wrong-key control on the shared-reference case admitted zero DATA.
The deep 194.0 dB quote describes a 24.27-day word under the locked model.

Under the declared CB and crystal bounds, the native rate-only search
must cover a pairwise RF range of about ±1.2 or ±3 kHz and slew near
0.4 Hz/s. It approximates arbitrary bounded motion with a whole-word
chord and a conservative frequency allowance in each section. At 8 kHz
IQ, the residual response grid spans eight 15.625 Hz bins. The long
chord can exceed that range even when input buffers fit. The 48-cell
choice is the supported operating point in this search, and longer
holds stay in the catalogue for compatible motion. The earlier multi-day daily
replays used a prescribed family of continuous curves without scheduled RF interruptions.
The [rate-only analysis and frequency-state tracking limits](../_ref/algorithms-matrixModem/fsk-long-duration.md#bounded-trajectory-and-projection-loss)
describe the separate search and false-admission work for longer holds.

A forced full tone pool with the 4.5 kHz-centered wide IF quoted 158.9 dB
for CB HF Typical under the same Auto oscillator bounds. Its 393.216 s,
192-cell word requires receive audio from about 2.20 to 6.79 kHz. A native
CPU replay used seed `12050`, UTC opening `1800000000000000000` Unix ns,
2.23 s arrival, −5.75 s capture offset and a 49.152 s mute starting at
+147.456 s. The carrier returned from about −1,131 to +1,140 Hz. The
intended key decoded DATA 341 and scored quiet with zero input gaps. An
unrelated-key control with fresh background noise admitted DATA 586 and
scored quiet. The profile remains an experimental comparison. The pair
exercises one propagation realization and separate noise draws.
The ordinary 48-cell Auto plan at 157.2 dB used the same seed, UTC opening,
and fractional outage. It recovered DATA and scored quiet with the intended
key. Its unrelated-key control produced zero DATA and zero closures.

The **VHF and UHF Test Suites** group uses 40 W TX power, −174 dBm/Hz noise
density, a 3 dB planning reserve, and Auto waveform, carrier, and oscillator
environments. The VHF suites use 144 MHz RF shift and the UHF suites use
450 MHz. CB-class and IC-class use a free-running crystal baseband clock and
the corresponding CB SSB / ATS Mini V4 or IC-7100 RF oscillator declaration.
GPSDO uses a GPSDO XO with a shared RF reference. Each case searches the 0.1 dB
grid up to **250 dB path loss**. The results report the planned loss or the
reason a case was skipped. At 144 MHz, Auto can use the 12 kHz-centered direct
wide IF for compatible spreads. It keeps the ±5.76 kHz RF declaration and
admits the final guarded audio band only when it fits the 19.845 kHz
converter passband for 44.1 kHz hardware capture. Matrix converts that input
to its 48 kHz internal PCM rate. The radio must also pass the indicated band.
Common narrow SSB audio cannot supply it.

The IC-class Auto slew allowances are about 0.576 Hz/s at 144 MHz and
1.800 Hz/s at 450 MHz. The locked GPSDO XO Auto allowances at those shifts
are about 0.0144 Hz/s and 0.0450 Hz/s. Earlier suites used the Indoor operation
GPSDO allowance of 0.720 Hz/s and 2.250 Hz/s. In those earlier None-spread
controls, setting GPSDO slew to the IC-class bounds met the 3 dB reserve
at the IC-class points of 204.0 dB VHF and 201.4 dB UHF with the same
geometry. Those controls isolated the effect of the former slew assumption.

All 39 HF, VHF and UHF GPSDO cases passed in the fifth-generation run under
the verified-lock declaration. VHF and UHF both reached a 231.8 dB planner
quote with the same transmit power, noise density and spread declarations.
These are modeled operating points. The RF offset and slew allowances still
use the respective 144 MHz and 450 MHz shifts. In RF suites, **Sub9 Best**
names a spread declaration. The waveform follows the selected RF plan.

For non-EME direct wide IF, Auto quotes 62.5 Hz and 125 Hz tone spacing with
32- and 64-cell holds. These yield 1.953125 Hz and 0.9765625 Hz actual FSK
rates and 16.384 s and 32.768 s DATA words on the 2.048 s UTC opening grid.
The receiver shares short power projections, with two timing checkpoints per
tone. Auto checks the modeled reserve and the full guarded capture band,
then ranks the candidates by receiver work and DSP workspace before comparing
frequency diversity, tone dwell and airtime. The 125 Hz lattice keeps 16
keyed positions inside the nominal 2 kHz transmit allocation. This covers
Aurora Worst's 55 Hz Doppler width and 11 ms differential delay. The keyed
geometry provides frequency diversity. Interception probabilities require a
separate observer model.

The direct wide IF can run the split-carrier restart scorer within its quoted
receiver work limit. This scorer can recover evidence on both sides of an RF
restart. The modeled link margin still describes continuous reception.
The 450 MHz suites use IC-class and GPSDO references. The CB-class pair's
±18 kHz tolerance at 450 MHz spans 36 kHz even before tones and guards,
beyond the usable passband of a 44.1 kHz real-audio input. The current tuner
also cannot reacquire a frequency-changing restart in this setup.

The updated 144 MHz CB-class Auto planner admits all 13 spreads at 190 dB.
Aurora Worst selects 0.9765625 Hz rate and 125 Hz spacing, with a guarded
audio band of 5.101–18.774 kHz. With the same reserve, HF Typical selects
0.9765625 Hz rate and retains 32 keyed positions at 62.5 Hz spacing. Its
estimated receiver work drops from 4.51 to 2.81 relative units as DATA
airtime increases from 16.384 to 32.768 s. The one-lane reference DSP
workspace is about 104 MiB for both plans. These estimates rank the
configurations on the same workload model.

Two 198.7 dB Aurora Worst replays with fresh noise, 55 Hz Gaussian Doppler
spread and 11 ms differential delay recovered DATA with the split scorer
after opposing RF changes about 10.94 kHz apart and a 7.168 s outage. Both
scored quiet at the next word. With four CPU workers on a Ryzen 5650U, each
replay processed about 69 s of input in 0.39 s wall time. Two repeats with
opposing receiver clock errors of ±5.8 s also recovered DATA and scored
quiet. A wrong-key replay at 190 dB took about 20 s of receiver time for the
same input duration and admitted neither DATA nor closure. Separate 44.1 kHz PCM fixtures with
stationary tones recovered DATA and scored quiet at both signed RF edges.
Validation used controlled replays and software-generated PCM.

At 199 dB, the VHF CB-class suite using the Sub9 Best spread missed DATA
with seed `5225334605410469715` and opening `1797225756672000000` Unix ns.
The two simulated paths stayed nearly cancelled across the word. The
sampled channel-center gain averaged about −17.5 dB before the scheduled
0.28 dB interruption penalty. A flat-channel control with the same RF
trajectory decoded and scored quiet. The diffuse replay still missed
with 6 dB of diagnostic input gain. With 12 dB of gain the split restart
scorer recovered DATA and scored quiet. The 3 dB planning reserve uses
nominal channel power, so this replay remains a failure at its original
settings.

The fifth-generation HF Mediocre and VHF CB-class misses used this same
low-spread channel at 157.2 dB and 199.0 dB, respectively. Each missed with
the logged restart, a phase-only interruption and uninterrupted RF. The
seeded channel-center power averaged about −19.6 dB and −15.0 dB before
muting. The separate UHF IC-class miss at 201.4 dB had about −12.6 dB of
channel-center fading and also missed with the RF jump removed. Restoring
approximately the lost power with diagnostic input gains recovered all
three DATA addresses and their scored quiet slots with their original RF
jumps. The suite reports sampled channel-center fading for slowly varying
diffuse channels over the final DATA word's unmuted portions. This estimate
excludes the scheduled RF mute and any manual path-gain adjustment. Actual
tone power also depends on frequency and delay. The two-ray gain can remain
low across a whole word even when the modeled average link reserve is met.
[ITU-R F.1487 Gaussian-scatter channel model](https://www.itu.int/rec/R-REC-F.1487/en)

A separate V5 UHF IC-class control used an unmodified 201.4 dB Auto link at
seed `16000171924217470505` and opening `1797235474432000000` Unix ns. The
correct key recovered DATA and scored quiet. Substituting the unrelated key
admitted DATA at address `877556400` with no closure. The continuous carrier
route admitted it before any split-restart scoring. Compensated HF and UHF
fade controls also admitted one false DATA each with an unrelated key. These
replays expose active wrong-key false admission in supported configurations.
The false-admission rate remains unmeasured. Keyed contrast provides
statistical evidence of a word. [Matrix messages](security.md#matrix-messages)
have no message authentication or guaranteed integrity.
[Noise and wrong-key controls](../_ref/algorithms-matrixModem/fsk-presence-calibration.md#noise-reference-and-wrong-key-calibration)

The earlier 62.5 Hz/16.384 s VHF CB-class plan admitted 12 of the 13 suite
spreads at 190 dB and quoted an upper audio edge as high as 18.811 kHz. Native
44.1 kHz PCM fixtures recovered DATA and scored quiet at both signed carrier
edges. At a 197 dB HF Typical quote, two four-worker Ryzen 5650U
replays used fresh noise, 3 dB additional attenuation, and a 4.096 s
interruption with opposing RF returns about 10.94 kHz apart. Both recovered
the scheduled DATA with the split scorer and completed on quiet, with zero
input gaps or unexpected DATA. A 30 Hz HF Worst replay also recovered one
word and scored quiet with the return near a half-step carrier offset.
One restarted wrong-key control admitted no DATA or closure with the split
search enabled. It took 11.1 s wall time for 34.7 s of input on four workers.
These checks cover specific simulated channels and capture fixtures.

During this integration, the existing 144 MHz IC-7100 regression at a 60 s
arrival and propagation seed 16176 recovered word 173, then admitted word
235 in the scheduled quiet slot. The full native simulation validation passed
on rerun with fresh background noise.

The **Sub9kHz GPSDO TCXO - All Spreads** and **Sub9kHz GPSDO OCXO - All
Spreads** buttons each run **None**, **Sub9 Best** and **Sub9 Moderate**.
Both suites use 50 mW TX power, a fixed 109 dB path loss, −89 dBm/Hz noise,
and an 8125.00 Hz absolute carrier. The model uses a directional receiving
antenna that combines electric and magnetic fields. The suites use a 3 dB
planning reserve, a shared baseband reference, zero RF shift, and Auto
waveform and oscillator environment. TCXO uses the Console's **GPSDO:
TCXO (no oven)** model. OCXO uses **GPSDO: OCXO**. A rejected plan is
reported as skipped at the configured loss.

The boxed **Earth–Moon–Earth Test Suites** group models a 25 m transmitting
dish and a 3 m receiving dish. **EME GPSDO OCXO - Focused** and
**EME GPSDO hobbyist XO - Focused** each run the **EME focused** declaration
(6 Hz Doppler, 0.5 ms delay) at 1.5 kW TX power,
186 dB equivalent path loss, −178 dBm/Hz noise density and a 5.8 GHz RF
shift. The dish sizes describe the equivalent link loss.
Each test uses its named GPSDO as the shared baseband and RF reference,
with **Verified GPSDO lock**, Auto carrier and waveform, and a 3 dB planning
reserve. At 5.8 GHz the ordinary OCXO Auto allowance of ±580 Hz and
11.6 Hz/s exceeds the legacy narrow rolling search budget. The verified-lock
model budgets about ±0.58 Hz of reference error. The focused spread applies
around the tuned carrier. Compensate bulk lunar Doppler at the station.
Without hopping, Auto selects 62.5 Hz rate and spacing for both profiles,
with 0.512 s of DATA airtime and 28.89 dB estimated margin.
The verified OCXO allowance is
0.058 Hz/s carrier slew. The verified hobbyist XO allowance is 0.58 Hz/s.

The other three EME cases use a separate crystal audio clock. **EME Wide IF**
applies IC-7100-class oscillator tolerance to the full 5.8 GHz translation
and uses purpose-built wide receive audio. **EME IC-class Lead-in** uses
that capture mode. **EME CB-class Lead-in** applies the CB SSB / ATS Mini
V4-class oscillator model to the full 5.8 GHz translation. The IC case
captures the last three words of the acquisition phrase. The automatic CB
case sizes its late-entry capture for two RF sweeps and keyed confirmation,
which takes 14 lead-in words in the current plan. This leaves time for a
second sweep when an interruption covers the first pass. Both cases report
lead-in DATA and payload delivery separately and check scored quiet for
each burst. The three extended EME cases model about 2.56 s lunar
propagation delay in the capture UTC and apply phase-reset RF interruptions.
The oscillator continues through each interruption.

In a 186 dB CB-class replay with propagation seed `12392118959969779172`,
the interrupted first sweep missed the carrier. The former ten-word suffix
ended before the tuner decoded a lead-in word. Starting at the same capture
time, the 14-word suffix let the second sweep acquire during the lead-in.
It recovered four lead-in words, the payload and both physical quiet slots.

Bounded native CPU replays at the nominal EME link recovered DATA and scored
quiet with the 144 MHz IC-7100 IF and externally tuned OCXO and CB options.
The 27 MHz CB wide IF case recovered in two replays with phase-reset outages
of 2 and 12 of its 64 tone visits. It used 131.072 s per DATA word. A separate
27 MHz CB replay with verified converter lock and the narrow SSB plan missed
with and without a phase-reset outage in matched propagation draws even
though its link estimate fit. Explicit Wide EME capture recovered DATA and
scored quiet with the same converter, IF, propagation seed and interruption.
Field delivery and long holdover remain unmeasured.

#### EME converter and receiver tuning

In **Matrix Modem**, enter **Radio IF (Hz)** and select **IF radio oscillator**
for an independent IF radio. Keep the Console's **RF shift** at the total
translation from application audio to RF. Select the converter LO model in
**Shift osc.**. The planner budgets the IF oscillator at the radio IF and
the converter oscillator at the remaining translation. It adds their
worst-case offsets and slew rates and models the combined RF path with a
bounded aperiodic frequency curve. The baseband audio clock remains a
separate model. This setup describes a low-side converter with independent
references. For example, a 144 MHz IC-7100-class IF contributes ±144 Hz
for two radios at opposite ends of the ±0.5 ppm allowance. At a total
5.8 GHz shift, a converter pair within ±0.1 ppb at 5.656 GHz adds about
±0.57 Hz. Icom specifies ±0.5 ppm at 430 MHz and 0–50 °C. Verify the
actual IF radio's adjustment and stability at its operating IF.
[IC-7100 specifications](https://www.icomjapan.com/lineup/products/129/) · [5.7 GHz transverter with 144/432 MHz IF](https://db6nt.de/wp-content/uploads/2024/12/KIT-57-G2-Handbuch.pdf)

**Tuned RX error (±Hz)** declares a residual bound maintained by external
tuning for the duration of DATA and scored quiet. Use **Auto** for the full
untuned allowance. The bound leaves the RF shift, oscillator slew and phase
noise in place. A single retune is sufficient only while that bound holds.
The simulator generates the signal within the declared tuned envelope.
A full radio restart can invalidate the bound, so its simulation uses the
full RF envelope. On live hardware, set the receiver dial and passband
to cover the required receive audio shown in the link estimate. A 48 kHz
audio interface cannot recover frequencies filtered out by the radio.

To use a separate IF or external tuning from a saved link command, add
`--if-frequency 144MHz --if-oscillator ic-7100` or
`--rx-tuning-error-hz 15`. `--if-frequency off` and `--rx-tuning-error-hz auto`
clear those declarations. Load the same operating waveform at both ends.
An Auto replan can change the waveform and restart the live receiver.

A GPS outage can leave a usable free-running or holdover reference.
Choose an applicable non-verified environment and check the RF output and
system UTC separately. Holdover varies with the oscillator, lock history,
temperature and outage length. An error bound chosen while locked does
not establish the bound after loss of lock. At 5.8 GHz two radios using
±0.5 ppm references across the full translation may differ by ±5.8 kHz.
For two ±20 ppm references, that reaches ±232 kHz. Both untuned envelopes
exceed the legacy 1000–8000 Hz wide receive audio path. **Wide IF (12 kHz
center)** in **Receive IF** selects the wide front end with the bounded rolling
carrier search and 32 kHz complex processing. The planner verifies the entire
carrier envelope and tone allocation against the capture band. The audio
device must pass the indicated receive span. Use `--receive-if wide-eme` in a
link command.
At the stated EME link it plans a 16.384 s DATA word with 62.5 Hz tone spacing
and approximately 4.92–19.02 kHz of received audio. The 0.256 s acquisition
grid covers the full UTC search. After DATA establishes sample timing, the
receiver checks successor slots near that timing, allowing for sample-clock
slip. This keeps earlier DATA from supplying energy to a later quiet slot.
Native 48 kHz PCM fixtures recovered one DATA word and scored quiet at both
−5750 and +5750 Hz. Two additional diffuse simulations with 2.56 s lunar
delay, the full IC-7100-class drift allowance, and six muted tones recovered
DATA and scored quiet. With 0.512 s checkpoints the same seeded channel
missed at 0.273 s arrival with the interruption. It recovered at 0.08 s
arrival with the interruption and at 0.273 s without it. An earlier PCM
test acquired at +5750 Hz and admitted a false successor from a window
starting 1.536 s before quiet. The finer and anchored timing checks cover
both cases. A noise-only replay admitted no DATA. The diffuse simulations
used four CPU workers on a Ryzen 5 PRO 5650U. Full CB SSB-class operation at
5.8 GHz still needs external tuning or a faster capture interface.

**Receive IF: Auto** first tries the existing direct receive plans. For
EME Focused, it selects the custom Wide EME IF if direct reception cannot
fit the declared oscillator, and uses the coarse-tuned waveform only if the
wide untuned link cannot fit and the scan and DATA budgets allow it. The
resolved choice depends on the link declaration rather than available local
processors. **Ordinary IF** keeps the ordinary capture band
(`--receive-if ordinary`). An explicit IF-radio chain or tuned residual stays
under operator control.

At 5.8 GHz, 1.5 kW, 186 dB loss, −178 dBm/Hz noise and a 3 dB reserve, the
verified-lock GPSDO hobbyist XO RF reference with a separate crystal audio
clock uses coded MFSK at 62.5 symbols/s, 0.512 s per word without hopping,
and no lead-in.
**Lead-in repeats: Auto** sends a lead-in when the resolved link needs
coarse tuning. An operator can also select Off or a repeat count on any
Wide EME link. Each repeat
sends `preamble the quick brown fox jumps over the lazy dog preamble - `
as ordinary Matrix text in a distinct UTC-addressed burst. It uses 35 DATA
words followed by the configured quiet interval. The Console includes this
time in the TX and simulation estimates. A repeat takes 9m33s of DATA in
Wide EME, or 4m47s in **Wide EME · coarse tune**. The entered message then
uses its original text or raw bits. A receiver that starts partway through
the lead-in can use the captured DATA for historical search. After a valid
word the Console reports a signed RX offset, relative to its receive center.
Lead-in text stays available in received history.

**Wide EME · coarse tune** (`--receive-if wide-eme-coarse`) uses an 8.192 s
DATA word, the 12 kHz receive center and 62.5 Hz tone spacing. Both stations
select the same mode. Use the required receive audio passband shown in the
plan and keep the signal within ±3.5 kHz through external tuning. A drifting
CB-class reference can move out of the band after an initial dial adjustment.
The planner keeps the declared oscillator slew for this search. The 48 kHz
audio interface cannot sample the complete ±232 kHz relative CB-class offset
range at once. The repeats give the operator time to find the signal and
check the measured offset before the payload. Matrix does not command the
external tuner. Allow separate headroom for bulk lunar Doppler.

For a declared-model simulation of a link that needs tuning, Matrix
retains the full RF oscillator envelope. A simulated receiver sweeps
overlapping 4 kHz dial steps, settles for 128 ms and compares two spectral
looks at each position. At each edge, it reverses direction without repeating
the edge dwell. The return scan revisits frequencies at different times
within the transmitted lead-in. The sampled IF supplies the evidence for a
provisional correction. The normal keyed receiver confirms DATA at the
adjusted center and the simulation records the tune attempts. Time spent
tuning provides no quiet-slot evidence. The lead-in gives the sweep and
DATA confirmation time before the actual payload. The simulation checks the
payload and its physical closure even when acquisition misses early lead-in
words. The nominal CB-class plan quotes about 45 seconds for one sweep. One
repeat takes about 287 seconds of DATA.

In the logged CB-class Round 7 replay, two outbound passes met the signal
during outages. The bidirectional scan recovered the payload and both scored
quiet slots with the same seed, UTC opening and outage schedule. In Round 8,
the tuner had already confirmed the carrier and scored the preamble's quiet
slot. The correct payload candidate was below cutoff after a 10-tone mute.
A fresh receiver on the same samples also found the right address and
payload. Its keyed contrast was 8.87 and its noise-support score was 47.64,
against a 9.70 cutoff. Shortening the mute to three tones recovered DATA and
closure. A separate control kept the 10 muted tones and the phase reset and
attenuated only the final DATA by 10 dB. Keyed contrast rose to 13.06,
noise-support score rose to 54.23, and both receivers recovered DATA and
quiet. This single draw points to strong-signal loss of spectral contrast
in the clipped, centered projection. The existing Sub9 contrast fallback
requires preclip observations from its short projector. A private native
trial moved similar bounded contrast scaling ahead of long projection
clipping. The tuner confirmed on a false DATA receipt, and isolated receivers
on the same payload IQ admitted wrong words with both the intended and
unrelated keys. That variant was rejected. Qualifying an EME alternative requires
wanted weak-signal and active wrong-key controls.
Test Suites report the measured pass/fail result of each enabled replay.

The current model uses an idealized receive passband and a fixed settling
interval for initial tuning and actual dial changes. A scan or candidate
that retains the same setting incurs no additional settling gap.
After acquisition, the receiver uses measured carrier error from
decoded DATA to decide when to recenter. A recenter creates missing samples,
and the receiver needs fresh keyed DATA to requalify the dial. Scoring across
a physical quiet interval can close the message before recentering. A retune
inside a message can leave its affected words or closure unverified. An
actual radio backend would need to apply and confirm the VFO commands and
establish the hardware's usable IF, settling behavior and tracking limits. Existing
rig control libraries expose frequency operations suitable for such an
adapter. [Hamlib rigctl manual](https://hamlib.sourceforge.net/html/rigctl.1.html)

Nominal diffuse CPU replays acquired offsets near −217 kHz and +200 kHz
from the sampled IF, recovered the exact payloads, and scored both message
closures. A wrong-key replay proposed candidate dials and confirmed no DATA.
In a separate native test that substituted a +70 Hz/s RF ramp for the
aperiodic oscillator source, the original 32.768 s render slab applied
tuning decisions too late. Limiting tuned-simulation feedback to a quarter
of a DATA word let the receiver recenter and confirm again, then recover two
exact payload words and their scored closure. One lead-in word was missed
during the retune. This test exercises the simulator's timing and control
response. Commercial VFO settling and continuity across an arbitrary
mid-message retune remain hardware-dependent.

At the nominal EME settings, the coarse CB plan calls for about 7.09–16.85 kHz
of received audio and budgets 77.33 Hz/s of carrier slew. The original
0.256 s checkpoint grid missed a capture offset by half a checkpoint. The
0.128 s grid recovered that case and a new midpoint case, including
offsets near both edges of the search. In a separate diffuse CPU replay
with a fixed receiver correction, the residual followed a continuous
−3000 Hz to about +1590 Hz ramp at 70 Hz/s. The receiver recovered the three
lead-in words, raw payload, and two separate physical message closures
with no input gaps. The IC-class replay recovered all 35 lead-in words,
two raw words and both quiet boundaries with two quiet slots per burst.
These are bounded synthetic captures. Physical station tuning and GPU
performance were outside these measurements.

**EME Focused**
models a 6 Hz diffuse channel around the compensated carrier. Lunar echo
width varies with frequency and geometry, so choose the appropriate spread
for the actual station. [WSJT-X Doppler and transverter tuning](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.html) · [Taylor’s EME echo measurements](https://wsjt.sourceforge.io/EME2010_K1JT.pdf#page=5) · [NIST oscillator holdover measurements](https://www.nist.gov/publications/measurement-transient-environmental-effects-gps-disciplined-clocks)

**Acoustic - All Spreads** runs **None** and **Acoustic Worst** at fixed
1 W TX power, 4.21 dB path loss, −73.5 dBm/Hz noise, independent crystal
references, zero RF shift, Auto carrier and waveform, and the supplied
verified-lock setting. Each case asks the planner for the full **96 dB
sensitivity ceiling** and applies 96 dB additional attenuation in the replay.
The log shows the nominal link margin, applied attenuation and remaining
headroom after the scheduled interruption for runs 1–3. Both baseline plans use 6.25 Hz
spacing with four copies of 16-cell tones, giving 327.68 seconds of DATA
airtime and 3.29 dB-Hz replay C/N₀. A bounded native check recovered DATA
and scored quiet for both spreads with a six-tone phase-reset interruption
at that attenuation. The suite reports each fresh replay's own result.

The Console's **EME** button uses a crystal baseband clock and an
independent GPSDO XO RF reference with verified lock. The **Sub9**
Console preset uses a shared GPSDO XO reference and the Sub9 Best spread.
The Console also offers independent editable EME presets for TX power,
loss, noise and RF shift. **EME 1.5 kW** enters 1500 and sets the unit to W.

Each band group has its own **All Test Suites** button. **HF - All Test
Suites** queues all four HF suites. **Sub9kHz - All Test Suites** queues both
Sub-9kHz suites. **EME - All Test Suites** queues the five focused cases.
**Acoustic - All Test Suites** queues both Acoustic spreads. **VHF and UHF
All Test Suites** queues all five VHF and UHF suites. The **All Test
Suites** button queues all spread groups and reports results by suite.
It excludes **False Admissions** and **Clock sync stress**, including when
**Test to Fail** is checked.

**False Admissions** queues two separate simulations for each selected
preset with the spread set to **None**. One contains background noise
alone. The other adds repeated transmissions under a fresh unrelated key
at the modeled receive level. The receiver uses its usual suite key and
the preset's waveform, oscillator declarations and capture setup. Each
case requires at least **20 simulated minutes or five ten-bit DATA
intervals, whichever is longer**. A received word or message closure
fails the case immediately. The report shows the first admission and its
receive time, or the exposure completed. **False Admissions All Test
Suites** runs all 34 cases. Each suite can be cancelled from the same
toolbar.

While running, each row reports the fraction of its required observation
time already searched. The initial receiver fill does not count. For large
fixed-tuning coded MFSK batches, the first progress check follows the
acquisition fill plus two DATA intervals, rounded up to a rendering block.
The receiver scores the rest of the batch in order. After five
seconds of computation and 1% progress, the row estimates the time left at
the average rate so far. The round percentage weights each case equally.
A case has a **15-minute compute limit** measured from simulation setup,
excluding queue time. It stops at the first processing boundary after that
limit and two complete monitored DATA intervals. A run that reaches this
limit without full coverage fails with an incomplete-exposure diagnostic.
This is distinct from a false reception. The limit applies to suite runs,
including Test to Fail. Direct simulation callers can set their own limit.

The false-admission settings use a nominal 154 dB HF link and a 200 dB
VHF/UHF link, reducing loss where needed for an accepted quote. Sub9, EME
and Acoustic retain their family power, loss and noise settings. Acoustic
uses a 60 dB reserve at nominal receive level. Each Acoustic case now
targets 1,200 seconds (9.6 million nominal IQ samples at 8 kHz or
38.4 million at 32 kHz, depending on the selected waveform).
For a 12,800-second Sub9 word the five-interval minimum instead requires
64,000 seconds (17 h 46 min 40 s) per case. These are regression checks.
A clean round does not establish a daily false-admission rate. Use
**Test to Fail** for repeated, independently randomized exposure.

The renderer adds fresh Gaussian noise throughout each capture and
randomly chooses no, few or many short bursts of excess broadband
noise. These impulses are a synthetic disturbance model. The results
include the impulse scenario and simulation seed. For the automatic
EME tuner, the report separates its scan time from keyed receiver
scoring and excludes tuning settling from the searched exposure. A
wrong-key case requires at least one full transmission word within the
active keyed search before it can pass.

If an admission ends a case early, the log retains the scored seconds.
With continuous receiver service it shows the observed partial rate
separately from the full-exposure ceiling estimate. Scan and settling
time never add to the scored numerator. Coherent failures report the
winning window and, where verification ran, both log evidence values,
whether placement affected the decision, counts of strong and concentrated
rows and the required evidence. The two counts can overlap. The rejection
count includes finalists, so several rejections can refer to the same burst.

In one **False Admissions All Test Suites** round, the native zLab
worker completed all 34 cases in **604.1 seconds** in Automatic mode.
All reached their exposure targets, including 64,196.875 seconds of
scored input in each Sub9 case. All 17 wrong-key cases searched at
least one complete unrelated word. No case timed out or admitted DATA.
Acoustic took 498.45 seconds for noise and 507.30 seconds for wrong-key
traffic. The longest case was EME IC-class Lead-in with wrong-key traffic
at 591.48 seconds. The cases overlapped. An earlier pilot had two
[wrong-key EME admissions](#coherent-only-openings-in-white-noise).
The detector cutoffs did not change between runs.

This run used the Test Suites controls through the simulation bridge and
SSH relay on an AMD EPYC 7V13 with a 92.65-core quota, 184 worker lanes,
a 200.2 GiB memory limit and three full GeForce RTX 5090 GPUs (32,607 MiB
each, driver 595.112.13). Peak DSP leases totaled 20.9 GiB. All three
adapters reported Vulkan receiver work. Suite wall time excludes deployment
and build time. This is one concurrent regression run on that hardware.

After the [coherent opening change](#coherent-only-openings-in-white-noise),
all eight fresh EME checks below passed through the dedicated native
zLab controls in Automatic mode. Times are wall seconds per case.
Both stimuli reached the full target. Every transmitted wrong-key
word reached the keyed search.

| EME case | Lanes per case | Scored seconds each | Background | Wrong key | Unrelated words |
| --- | ---: | ---: | ---: | ---: | ---: |
| GPSDO OCXO | 13 | 1200.094 | 377.87 | 384.41 | 862 |
| GPSDO hobbyist XO | 13 | 1200.094 | 283.40 | 281.92 | 869 |
| Wide IF | 6 | 1220.096 | 251.76 | 556.53 | 39 |
| IC-class Lead-in | 6 | 1220.096 | 266.03 | 660.56 | 72 |

Three native workers shared an AMD EPYC 9335 (13.6-core quota,
175 GiB RAM limit) and one full NVIDIA RTX PRO 6000 Blackwell Server
Edition (97,887 MiB, driver 595.112.07). Wide IF and IC-class started
alongside the GPSDO worker, which ran OCXO then hobbyist XO. The
stimuli in each pair ran concurrently. Load varied during the run.
All eight reported CPU and Vulkan energy evaluations. CPU restart
scoring took 382.0 s and 499.8 s in the two wide searches with wrong-key
traffic. The OCXO run rejected one finalist at the placement check.
The log cannot attribute that rejection to a particular trigger.
These individual preset runs check the affected cases. They do not
measure the false-admission rate or the scheduling of all 34 cases together.

The bounded implementation checks exercise both stimuli, the compute
limit, cancellation of a separate 6.912-billion-sample direct probe and
early exit on an induced false admission. A 45-second EME CB-class
wrong-key probe used the full declared
RF envelope. It accumulated 34.944 seconds of tuning scan and 10.112
seconds of keyed scoring. Two complete wrong-key words reached that search
and there were no admissions. These checks exercise progress and
coverage accounting for the longer tests.

Enable **Test to Fail** before starting a suite to repeat that selection
until you press **Cancel**. Each round uses fresh simulation inputs. The
results record failed cases only, while the status shows progress, completed
rounds, failures and skips. When the failure log reaches 256 KiB, it drops the
oldest entries and shows how many were omitted in the status.

The **Estimated processing ceiling** is the number of seconds of captured IQ
processed per second of receiver service, expressed as a multiple of real
time. The numerator uses the physical IQ rate of the replayed profile,
including Sub9. Service time includes receiver setup once, sample ingest,
search, decisions and any tuner work. Rendering and display callbacks have
separate timings. Contention encountered by the receiver is already in its
elapsed service time. The ceiling is unavailable when the replay ends early,
has input gaps or stops scoring after exhausting bounded acquisition. A DATA
miss can still produce an estimate if the configured search ran to completion.

For relative comparisons, match the waveform, search and reception outcome,
and check worker lanes, DSP lease and suite overlap. The log shows peak cases
in flight and time with a peer case in flight. The **Scoring contention** line
shows elapsed completed scoring rounds, gaps in host progress detected by the
scheduler, and optional GPU scoring attempts declined because the adapter was
already in use. The CPU cgroup counter shows round intervals that overlapped
throttling anywhere in the allocation. Several overlapping rounds can count
the same event. A simulated tuner gap prevents a complete-input ceiling
estimate and is identified in the log. Projection prefetch start delay can
overlap other work. A single replay estimates capacity for its workload and
resource allocation. A continuous busy stream or a capture that never
acquires DATA can have a different cost.

The peak RX energy score reports the ordinary energy route. The RF restart
line separately reports the best fully scored restart candidate and its
cutoff when one reached scoring, alongside the number of restart apertures
excluded by their power bound. Busy GPU attempts count locks on shared
receiver scoring sessions. Render submission, device execution and fence
observation have their own timings.

In a bounded local check, a 150 dB HF Typical replay and two concurrent
copies of it each used one worker, pinned to the same logical CPU on a
Ryzen 5650U. All three captures recovered DATA and scored quiet, with 18 CPU
assignments and six scoring rounds per 11.11 s capture. The estimated ceiling
was 27.2× real time with one replay and 13.4–13.6× per replay with two. The
replays shared the propagation seed and used fresh background noise.

At a 30 MHz shift, the Mediocre declaration permits ±1,200 Hz of pairwise
RF error. Its cases use the [wide-offset SSB planner](#wide-offset-ssb-links).
The Free-Running Crystal declaration permits ±3,000 Hz of RF error and its
cases use the [wide receive IF](#free-running-crystal-wide-receive-if).
The native Auto planner found a supported profile for all 52 cases. Each
suite quote matched a direct plan, and each next 0.1 dB step below the
ceiling was rejected. For Free-Running Crystal with Aurora Worst, the
longer guarded profiles could not cover the declared motion and spread.
The fallback uses 125 Hz spacing and two 32-cell visits in the wide IF,
or 131.072 s per DATA word. At the 153.6 dB quote, an earlier four-worker CPU
replay recovered the scheduled DATA and one scored quiet slot with no
extra DATA or input gaps. That replay used the full 55 Hz Gaussian spread,
11 ms delay, independent aperiodic clock and RF motion, a −5.75 s UTC
capture offset and fresh background noise.
Each round runs the accepted cases once using the declared propagation and
oscillator models with fresh background noise. Each case gets its own seed
from AES-256-CTR, with a fresh key from the platform's secure random source
for every round, including the first. The logged propagation seed reproduces
the modeled frequency offsets, aperiodic slew, phase evolution, propagation
and RF restarts with the same build and replay settings. Background noise uses
separate fresh randomness. Completed cases report the simulated baseband clock
and RF ranges, plus carrier slew or its bounds after independent RF restarts.
HF, Sub-9kHz and EME use the nominal C/N₀ at their selected loss. Acoustic
uses 96 dB of added attenuation.
Each case uses the public Amateur key and sends `0101010101` in simulation.
Sub-9kHz cases use blind UTC acquisition over the first 20 seconds of
capture, which cover the one scheduled DATA opening. A missed word fails
the case without searching for further openings in the trailing quiet.
A fresh case seed selects one contiguous RF interruption per 10-bit word.
The start and duration are drawn at tone boundaries, with a surviving tone
at each end. The interruption can consume up to one third of the surplus
transmit energy allowed by the modeled link margin. At a nominal margin of
`M` dB, the limit is `(1 − 10^(−M/10)) / 3` of the word's nominal energy.
This uses the uninterrupted energy margin. For two-round Sub9 Moderate
the planner checks the requested reserve after modeling lost tone visits
and reports that estimate separately from uninterrupted energy.
The suite rounds down to whole tones, counting all visits and copies.
At a 3 dB margin, the continuous limit is 16.63% of nominal energy. A
32-tone word can therefore lose at most five tones, or 15.625% and 0.74 dB.
The source is muted before propagation, so
the audio clock, capture time, background noise and delayed paths continue.
At each return the radio output phase resets. An independent RF reference
starts at a fresh offset drawn across its declared pairwise tolerance and
then continues under its declared slew allowance. A shared reference keeps
its common clock and frequency behavior through the mute.
The result log records the position, duration, nominal lost energy,
energy penalty and energy-loss limit for each word. The penalty is `−10 log₁₀(1−lost fraction)`
and is at most 1.76 dB. The reported energy-adjusted margin deducts that
penalty from the modeled margin at the selected path loss. Actual reception
also depends on which tones were lost and on the channel realization. The
result log includes the peak reported receiver energy score when DATA is
missed and an energy score is available. The case seed and recorded
zero-based first tone, tone count and RF return
fraction make the outage reproducible.
`matrix_simulation --data-outage FIRST_TONE:TONE_COUNT:RETURN_FRACTION`
applies that outage and radio return in a one-word replay. Omitting the
return fraction gives a phase-continuous mute for comparison.

The former total-energy cap allowed 14 of 48 logged 109 dB Sub9 interruptions
past the surplus-energy limit. Seven of nine DATA misses were above it.
Two CPU replays of each of those seven cases, with the recorded UTC opening,
propagation seed and fresh noise, recovered 3 of 14 with the original durations
and 8 of 14 with durations capped to the new whole-tone limits. Reception can
still fail within the budget.

Two four-worker CPU replays exercised that 153.6 dB Aurora Worst quote with
a 43.008 s mute, removing 21 of 64 visits (32.81%). The phase-continuous
`--data-outage 23:21` replay recovered DATA and scored quiet. The
`--data-outage 23:21:0.7` replay resumed with a +2,100 Hz RF offset and
missed both DATA and completion. Neither replay had input gaps or extra
DATA. Each used fresh noise. The short wide-IF fallback selected for this
link has no separate restart scorer. This is one replay of each impairment
and leaves restart delivery at that loss unqualified.

A pass requires the correct DATA at the scheduled address and completion
after one scored quiet slot, with no extra DATA or input gaps. Results include
selected loss, DATA airtime, and observed receiver work. The run uses the
selected Compute mode, pauses live capture during the run, and keeps Console
settings and received history. Both native renderers handle the muted source
tones and RF return. Automatic mode rebalances eligible render and receive
batches with the existing dispatchers. Restart scoring follows the receiver's
selected geometry and currently runs its candidate nomination on the CPU.
Native builds start up to three cases together
and admit more while CPU or compatible-device utilization and memory leave
room. Cases share the receiver worker budget. When all cases can fit the CPU
concurrency limit, each gets its base share and spare lanes go to cases with
the most estimated work per lane. False Admissions ranks receiver work and
IQ ingestion over the entire requested exposure. A single short DATA word
can underestimate the cost of thousands of consecutive intervals.
The leases stay fixed once each case starts. Wrong-key DATA can keep
the CPU restart search busy even when the background-only case can skip
most of that work. For those wrong-key cases the scheduler raises a small
fair share toward the rounded-up relative work estimate, limited by the
number of UTC addresses across the clock window and half the worker budget.
It may start a lighter case while waiting for that many spare lanes.
The same workspace checks can still reduce a lease. This changes neither
the suite worker budget nor the link plan.

In a failure-only log, EME Wide IF and IC-class Lead-in each twice
reached the 15-minute limit with two lanes and up to 27 cases in flight.
They searched 764–1097 of 1200 seconds. Restart scoring used 564–595
seconds. These were incomplete tests with no admission observed.
Both geometries now request at least six lanes with that 54-lane budget.
On a Ryzen 5 PRO 5650U, two short CPU-only Wide IF wrong-key replays per
allocation searched 43.264 seconds each. Two lanes took 32.50–32.58 s,
four took 22.32–22.34 s and six took 14.67–14.79 s. The order was
2/4/6/6/4/2 with a 36 s development target, fresh keys and noise, identical
oscillator seed and no other suite cases. These timings measure the
effect of one case's allocation. They do not predict full-suite service
under contention. The GUI still requires the entire exposure.

The suite checks for memory headroom while cases run and reports why cases
are queued. GPU-only
admission uses available memory on compatible discrete adapters when their
telemetry is available. Automatic mode can keep admitting CPU work as the
native GPU backends manage their own memory and fallback. The browser-only
build runs one case at a time on its cooperative thread.
**Cancel** stops active and queued tests and keeps the results so far.

The CPU and GPU indicators count render and receive assignments completed in
the last ten seconds. The CPU trace shows Data Pump process utilization and the
GPU trace averages utilization across reporting devices. The result header
counts compatible Matrix accelerators and Vulkan renderer-capable devices.
It retains the peak total DSP lease after the run. Each row shows its own
estimated lease. These reservations and mapped transfer volumes are separate
from measured memory residency or physical bus traffic.
Each active result row shows
receive assignments and its projection route, then render assignments and
rendered samples by processor. Renderer fallback details appear when available.
Peak host render buffers exclude Vulkan allocations. The separate mapped
buffer total and its device-local portion cover the adapters that rendered
the case. Driver memory, heap exhaustion and PCIe traffic are distinct
measurements.
A GPU render assignment can cover a larger batch than a CPU receive assignment.
The graph shows unavailable utilization as **N/A**. Each result row is one
simulated trial.

A native routing check used a full RTX PRO 6000 Blackwell Server Edition
with driver 595.112.07, four receiver workers, and a 196.608 s CB/ATS word
at 154 dB loss with HF Typical diffuse spread. The `--data-outage 11:10:-0.85`
replay muted 10 of 32 visits (61.440 s, 31.25%) and returned at −1,020 Hz.
CPU-only, Automatic, and GPU-only each recovered scheduled DATA and one
scored quiet slot without input gaps or extra DATA. The phase-continuous
control passed in each mode as well. Each replay drew fresh noise. In the
restart check, Automatic rendered 2,097,152 samples on CPU and 1,329,785
on Vulkan and completed 12 CPU and seven GPU receive assignments.
GPU-only rendered all 3,426,937 samples on Vulkan and recorded two CPU
receive-scoring assignments. Each mode searched one CPU restart batch and
admitted the word through the continuous scorer. The physical Vulkan fixture
also matched direct and delayed CPU reference samples across restarts beyond
the 32-bit sample range. Cold wall times on the single-word routing check
were 0.597 s for CPU-only, 1.366 s for Automatic, and 1.589 s for GPU-only,
including setup. These checks cover routing, recovery and sample parity for
the tested inputs.

Concurrent simulations share a Vulkan renderer device by physical-adapter
UUID. Each case owns its own command context, buffers, and fence. The GPU
queue lock covers submission, and host preparation and per-case fence waits
can overlap. Receiver projection and scoring keep their own device routes.
The renderer leases 48 MiB per case from a budget of one eighth of the
adapter's device-local memory, with room for at least one renderer on a
supported adapter. An unavailable lease uses CPU rendering while the case
periodically retries Vulkan. Each compatible card can still participate.

### Interpreting the HF suite

The loss column is the highest **planned** loss on the 0.1 dB grid up to
210 dB. The planner estimates a 3 dB reserve. The suite replays one word
at the nominal link C/N₀, with independent cryptographic noise. DATA and
physical quiet on that run establish a functional pass at one operating
point. Neither the plotted loss nor a 52-row pass count estimates the
probability of detection or false admission at the boundary. The loss
calculation is deterministic. Small equal or inverted loss steps across
nearby spreads can result from rounding, finite spectral weights or a
different compatible waveform. Channel taps and delays still apply.
In the two wide-offset EME entries, the small advantage over a flat
declaration is already present in the unrounded response. With the
409,600-cell geometry and the original FFT stencils fixed, the declared
6 Hz spectrum improves the bounded in-bin response by 0.081 dB for CB
SSB and 0.145 dB for free-running crystal. Reoptimizing the stencils adds
about 0.022 dB in each case. With residual carrier mismatch, a finite FFT
can receive more expected power in its selected bins when the spectrum
broadens. The suite did not isolate this effect in field measurements.
[Reference on FFT scalloping](https://www.fceia.unr.edu.ar/prodivoz/Harris_1978.pdf#page=7)

In the supplied 52-case run, the first seven cases used Vulkan rendering.
The other 45 switched to CPU rendering after `vkAllocateMemory` returned
`VK_ERROR_OUT_OF_DEVICE_MEMORY`. All 45 continued to do GPU receiver work.
The GPUs rendered 46.77 billion of 623.31 billion IQ samples. The recorded
UTC openings span 16.384 s, consistent with overlapping allocations well
before the first case finished. The two adjacent IC-7100 cases used nearly
equal IQ counts and the same dwell geometry. Render/setup rose from 124.45
to 864.32 s on the second, when rendering fell back to the CPU. They used
different spreads and competed with different work, so the ratio describes
that suite run. [Vulkan memory allocation requirements](https://docs.vulkan.org/refpages/latest/refpages/source/vkAllocateMemory.html)

Each simulator renderer had its own Vulkan device and allocation lease.
The lease bounded that renderer and could not reserve physical heap space
against other cases. The allocator tried a single coherent memory type,
preferring device-local memory for mapped writes. The log does not identify
the failing adapter or heap. The renderer now keeps its normal memory
preference and can try other compatible host-visible coherent types on
allocation exhaustion. It omits phase and fading buffers when those
effects are off. A case with transient setup pressure continues rendering
on available processors and checks again with bounded backoff. The suite
reports attempted recoveries and mapped allocations separately from host
staging. The receiver and its acceleration routes continue independently.

A controlled run on two full RTX PRO 6000 Blackwell Server Edition GPUs
(driver 595.112.07) injected `VK_ERROR_OUT_OF_DEVICE_MEMORY` at the
renderer allocation boundary. It used the GPSDO Aurora Worst geometry
at +14 dB-Hz C/N₀ to exercise the compute path. The old code rendered all
419,695,642 IQ samples on the CPU after the preferred heap was denied.
The revised renderer used another compatible memory type and rendered the
same sample count on a GPU. Complete time was 20.87 s before the change and 7.10 s
after it in that pair. With all compatible types denied temporarily, the
revised renderer initially used the CPU, recovered one device, and sent
88.3% of the same input to the GPU. Both variants decoded the expected
DATA and scored physical quiet in each test. These controlled faults
qualify the recovery paths. The live heap conditions of the supplied
52-case run remain unknown.
The native renderer parity test also passed on each physical adapter with
the final code, including a flat-channel capture with no phase staging
and noisy samples across the old 32-bit source coordinate limit.

The former IC-7100 cutover had two eligibility gates. At more than
3.125 Hz Doppler, the 6.25 Hz waveform fails the spacing rule. At 8 kHz,
the centered rolling projection permits at most one quarter of the
Doppler declaration as equipment carrier error. This is 1.5–13.75 Hz
for the five affected spreads, below the IC-7100's roughly ±30 Hz
envelope at 30 MHz. The ordinary receiver only handed off to the
guarded carrier bank above 31.25 Hz. That left Auto with up to 64 short
copies, or 131.072 seconds for each affected waveform. The resulting CPU
FFT was a route for the shorter geometry. The cutoff occurred before
runtime assignment or device checks.
[Spread and link selection](../src/matrix/link_plan.cpp) ·
[Centered rolling envelope](../include/datapump/matrix/receiver.hpp)

When the centered rolling route is ineligible and short profiles fall
below reserve, Auto now quotes moving-carrier rolling with the full
compatible 128, 64, 32 or 16 tone positions. Its shared 8 kHz power bank
fits the normal guarded SSB audio range for the IC-7100 declaration at
30 MHz. For deep daily holds within the ordinary carrier envelope it
uses a one-bin harmonic coefficient lattice and charges the remaining
projection error and candidate family. It can also retain the full pool
above the ordinary 31.25 Hz search limit when the guarded SSB capture
and comparative scoring work permit it. A separate 14 dB-Hz prefilter
previously skipped all rolling choices at some stronger link levels
where the short catalogue still failed reserve. It now yields when no
short candidate qualifies. The original accepted IC-7100 HF Typical
rolling route remains available.

At the suite's 1 mW, −174 dBm/Hz, 30 MHz and 3 dB reserve settings, the
native planner accepted all 52 entries and rejected each at the next
0.1 dB step. These are the changed IC-7100 ceilings. Each revised ceiling
uses 9.71 days of DATA per word with one equally long quiet slot.

| Declared spread | Previous planned loss | Revised planned loss |
|---|---:|---:|
| EME Focused | 157.2 dB | 179.9 dB |
| HF Moderate | 155.9 dB | 179.7 dB |
| HF Worst | 153.0 dB | 178.6 dB |
| Aurora Best | 156.3 dB | 179.7 dB |
| Aurora Worst | 149.8 dB | 177.8 dB |

Keeping the full compatible pool preserves tone diversity. The suite
measures neither interception probability nor the effect of dwell time
on interception.

Aurora Worst requires 125 Hz spacing among these rolling waveforms.
For the wider oscillator declarations the guarded receive band limits
the allocation to four keyed positions, which use two independently
keyed visits. The previous daily two-visit catalogue stopped at 43,008
cells per visit, or 48.93 hours of DATA per word. Auto keeps that option
and can now use 102,400 or 131,072 cells per visit when the shorter holds
cannot meet the requested reserve. The deepest option takes 6.21 days of
DATA plus an equally long quiet slot. It raises the 0.1 dB planned
ceilings from 170.4 to 172.5 dB for CB SSB and from 170.8 to 172.8 dB for
free-running crystal. The full 55 Hz / 11 ms diffuse declaration and the
carrier path and center counts stay unchanged. The 4,096 corrected rows
fit the previous scoring bounds. The deepest rolling prefix requires
about 128.09 MiB with two quiet slots and the declared clock tolerance.
The added narrow holds preserve a shorter feasible full-pool plan when
its estimated work remains within the nominal fast-link reference. At
172 dB Aurora Worst near 31 MHz, the full-pool estimate is 0.036 of that
reference and takes 24.47 hours of DATA, compared with 4.85 days for
the added four-position alternative. The work ratio ranks geometry and
does not predict service capacity on a particular processor.
As with other daily holds, the ppm tolerance alone does not specify the
time law. [Native carrier geometry](../src/matrix/carrier_trajectory.hpp)

The dual-Blackwell replay recovered the CB SSB word and scored physical
quiet at **172.5 dB** with the full 3 dB reserve, 55 Hz spread, 11 ms delay
and −5.75 s of UTC mismatch. The simulated RF error ranged from −1002.19
to +1037.81 Hz. It processed 8.595 billion IQ samples, including 4.084
billion rendered on the GPUs, and admitted no wrong DATA.
The 172.8 dB wide-IF crystal geometry separately passed a fresh noise-only
run with four Ryzen 5650U workers. It filled 4.295 billion IQ samples of
history, then scored two 32.768 s windows with no DATA, completion, gaps
or exhaustion. Peak process RSS was 293 MiB. Measured warm receiver work
was 0.37–0.38 compute seconds per scored second for those two windows.

The small crystal advantage over CB SSB on this declaration compares a
wide receive IF with a normal SSB passband. The filters guard different
parts of the carrier trajectories. With the previous 43,008-cell shape
fixed, explicitly giving CB SSB the same wider IF lifts its modeled
ceiling from 170.467 to 171.068 dB. The wide IF requires a receiver that
can supply that capture. The oscillator declaration remains unchanged.

The quoted sample plateaus are arithmetic consequences of the hold
catalogue. One DATA word plus one quiet slot contains
`2 × 32 × 512 × total_cells_per_logical_tone` IQ samples before arrival,
clock, delay and scoring support. The 204,800- and 409,600-cell profiles
therefore give about 6.71 and 13.42 billion samples. The same 409,600-cell
count gives 24.27 days of DATA at 3.2 kHz or 9.71 days at 8 kHz. Native
simulation streams those samples. The limits come from the available
waveforms, the sixteen-checkpoint merge and signed Q12 difference bounds,
and timing and carrier geometry. Workspace admission uses the host allowance.
The renderer has a batch bound. The browser has a separate 32-bit audio
frame limit. Under fixed low-SNR stationary diffuse detection geometry,
time improves loss approximately as `5 log10(T)`. The coherent
`10 log10(T)` rule does not quantify these cross-mode comparisons.
[Diffuse detection calculations](../_ref/algorithms-matrixModem/fsk-long-duration.md#diffuse-bounds-across-spread-declarations) ·
[HF Gaussian-scatter model](https://www.itu.int/rec/R-REC-F.1487/en) ·
[Low-SNR fading limits](https://arxiv.org/abs/0712.2872)

`matrix_simulation --link-auto --plan-only` prints the accepted or rejected
quote, DATA IQ count, carrier menu and margin without rendering. For a
fixed waveform near a boundary, retain the declarations and use `--cn0`
to vary injected level independently of the quote. `--at-reserve` tests
at nominal C/N₀ minus the reserve. `--payload` changes the logical word
while retaining the waveform and declared channel. Multiple independent
episodes at a given geometry can characterize repeatability. Keep
discovery on quiet or wrong-key captures separate from quiet-slot closure
after DATA.

In the supplied run, the closest result was Free-Running Crystal with
Sub9 Moderate at 175.2 dB planned loss. Its score was 11.354 against
10.553, an excess of 0.801 in the detector statistic. The statistic uses
both keyed contrast and absolute support, with a cutoff for the searched
family. Its excess has no fixed conversion to dB. Nominal C/N₀ for that
geometry is −1.2 dB-Hz and the full-reserve replay is −4.2 dB-Hz. One
decode has a 5% one-sided exact 95% lower bound on the fixed-geometry
success probability under independent trials. The rolling search's
noise-only certificates use independent per-tone maxima as an upper bound
on every legal keyed map at a carrier shift. This preserves the configured
candidate family while allowing exact scoring to skip certified misses.
[Confidence bounds for probability of detection](https://www.nist.gov/publications/estimating-instrument-performance-confidence-intervals-and-confidence-bounds)

A dual-Blackwell holdout reused the 175.2 dB Crystal Sub9 Moderate
geometry with payload 777, one shared propagation seed and independent
cryptographic background noise for the two levels. Both the nominal
−1.2 and full-reserve −4.2 dB-Hz runs decoded DATA and scored physical
quiet with no wrong admissions. Each processed 13.429 billion IQ
samples and modeled an RF offset from −2667.68 to +2432.32 Hz. These two
episodes corroborate the planning reserve for that propagation draw.

In native full-reserve CPU replays of the restored IC-7100 routes, EME
Focused, HF Moderate, HF Worst and Aurora Best recovered at 165 dB.
Aurora Worst recovered at 162 dB. Every case used its declared Gaussian
spread and delay, and decoded the correct DATA and physical quiet.
An independent level check kept the same IC-7100 HF Worst geometry
(169 dB quote, 6,400 cells, 13,107.2 s DATA). Four fresh-noise episodes
each recovered at +5 and +2 dB-Hz. At −1 dB-Hz none of four admitted
DATA. One wrong-key control over the bounded 18-second opening window
also admitted none after processing the complete word. Four successful
episodes give a one-sided 95% exact lower confidence bound of about 47%
under independent trials at that geometry. [NIST binomial bounds](https://nvlpubs.nist.gov/nistpubs/TechnicalNotes/NIST.TN.2119.pdf)

A separate noise-only IC-7100 Aurora Worst control at the 172 dB quote
filled the full 43,008-cell daily history and scored two more 32.768 s
windows with no DATA, completion or gaps. It used the 16-position pool,
the ±30.27 Hz carrier search and a −5.75 s UTC mismatch.

A full RTX PRO 6000 Blackwell recovered IC-7100 HF Worst at **178.6 dB**
and Aurora Worst at **177.8 dB** with the full 3 dB reserve and the daily
carrier model. The simulated RF errors reached +29.82 Hz and −29.76 Hz,
respectively. Each run processed 13.429 billion IQ samples, covering
9.71 days of DATA and one equally long scored quiet slot. The same device
recovered Aurora Worst at full reserve with CB SSB at **170.4 dB** and the
free-running crystal at **170.8 dB**. Each run processed 2.821 billion IQ
samples and closed on physical quiet. Four Ryzen 5650U workers processed
the same plans' warmed quiet in 0.019–0.020 compute seconds per scored
second for CB SSB and 0.314–0.368 for the full crystal envelope. The CPU
timings cover two stationary noise windows after filling the complete
history. Multi-day delivery under changing propagation remains unmeasured.
Recent HF beacon measurements observed diurnal Doppler variability and
identified possible nonstationarity even within a one-minute processing
interval in high-latitude data. Agreement between shorter processing
intervals also supported local stationarity without settling it. The
declared Gaussian stress is a controlled simulation model for these
links. [HF Doppler residuals](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1713968/full) ·
[High-latitude beacon measurements](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1848834/full)

The suite reports batch wall time and per-case wall time. Parallel case
times overlap, so adding them does not measure the elapsed suite run.
Receiver evaluation counts, projection cells, certified misses and
rendered IQ measure different kinds of work. Simulation phase preparation,
rendering, receiver pushes and observers have separate wall counters.
For rolling receiver work, projection routes depend on batch size, the
available device strategy and measured cost. After certified misses,
trajectory dispatch also depends on the number and width of the remaining
carrier hypotheses. An aggregate assignment share cannot identify which
stage caused a high GPU count in an earlier run.
Vulkan timing also reports ray and entropy preparation, mapped logical
bytes and CPU staging time, submitted device command intervals where
supported, and fence wall time. Per-device stage totals overlap. Logical
bytes measure data staged and copied, while physical PCIe traffic and
GPU occupancy require device counters. Successful simulated rendering
shares the same propagation field and fresh-noise law across routes.

In one 349.3 s, 130-case suite on a 54-lane zLab allocation with two Vulkan
devices, the 26 long HF IC-7100 and GPSDO replays set the finish time.
Peak concurrency was 27 cases and peak DSP leases were 18.8 GiB. The GPU
rendered 99.7% of IQ samples and projected about half the rolling cells.
The long replays staged about 6.4 TiB of logical render input and 2.5 TiB
of output. Their reported AES preparation, mapped-buffer handling and
receiver projection costs were larger than the recorded GPU render command
time. This run points to host preparation, transfer volume and receiver
projection as performance costs on those profiles.

The 441.4 s and 349.3 s runs served different IQ workloads. Including phase
work overlapped with rendering, the median phase seconds per billion
rendered IQ were 11.03 in the earlier run and 11.65 in the later run for
IC-7100. GPSDO was 10.78 and 11.81. The later
critical case overlapped 148.12 s of phase preparation and spent 10.94 s
on it outside rendering. These runs used different hardware, geometry and
concurrency. For a matched workload, the log now counts the Gaussian
phase increments alongside the two timing fields. With a streamed source,
phase preparation stops after the source and delayed tail, while the IQ
count includes the remaining quiet interval.

The subsequent 130-case run passed every case, including the two misses
from the 349.3 s run. Both runs rendered about 349.3 billion IQ samples.
The later run took 635.4 s with three Vulkan GPUs and up to 92 active cases,
compared with two GPUs and 27 active cases in the earlier run. It recorded
380 render-buffer allocation retries to host-visible memory across 42 cases,
and GPU receive scoring handled a much smaller share of the work. Hardware,
concurrency and background noise differed, so the totals do not isolate a
single performance cause. An allocation retry can indicate pressure on the
mappable Vulkan heap even when the adapter has other free memory.

Concurrent suite cases now rotate the preferred starting adapter among
equivalent Vulkan devices. A case using two devices can therefore use a
different pair from another case on a three-GPU host. Rendering, receive
projection and scoring retain their respective adapter limits and existing
fallback policies. The change addresses a shared preference for the same
adapters. On a multi-GPU host, the suite log identifies each participating
adapter by a stable UUID prefix and shows rendered samples, receive work,
and render-buffer retries on that adapter. Allocation result masks use
`0x02` for Vulkan out-of-host-memory and `0x04` for out-of-device-memory.
Heap indices are local to each adapter. The throughput effect of the
placement change remains unmeasured.
[Vulkan heap budgets and usage](https://docs.vulkan.org/refpages/latest/refpages/source/VkPhysicalDeviceMemoryBudgetPropertiesEXT.html)

The fifth-generation run passed 128 of 130 cases. It rendered 590.91 billion
IQ samples in 646.8 s, compared with 349.34 billion in 635.4 s in V4. The
new VHF and UHF GPSDO geometries accounted for about 241.57 billion extra
samples. All three adapters executed render and RX work. Reported render
allocation retries fell from 380 to zero. GPU energy evaluations rose from
2,494 to 32.26 million, and the GPU rolling-cell share moved from 3.49% to
4.02%. The median host submit/fence interval per GPU batch on the 13
unchanged HF IC-7100 geometries was 24.19 ms in V4 and 24.58 ms in V5.
Hardware and concurrent load differed. The interval includes host waiting
around submission and fence observation.
[Vulkan queue submission](https://docs.vulkan.org/refpages/latest/refpages/source/vkQueueSubmit.html) ·
[Vulkan fence waiting](https://docs.vulkan.org/refpages/latest/refpages/source/vkWaitForFences.html)

Long projection now counts devices that can execute its selected route when
deciding to probe another adapter. A context retired for that route or one
lacking its arithmetic no longer fills the requested route width. The
existing device limit still bounds the number of open contexts. Physical
GPU throughput for this change remains unmeasured.

In the 178.6 dB HF Worst replay, complete wall time was 208.19 s.
Rendering took 167.32 s and receiver pushes 38.76 s. GPU rendering
processed 6.656 billion IQ samples. Host ray preparation and mapped
buffer copying for that route accumulated 48.10 s and 56.27 s,
respectively. Device command intervals accumulated 17.89 s. Mean device
busy was 9.89% across 250 ms samples, with a 16% peak. NVIDIA's Tensor
activity metric was unavailable on this host.

The renderer now batches four diffuse FIR outputs over a shared input
halo and preserves the original ordered double-precision sum for each
output. A matched GPU-only Aurora Worst replay at 171 dB, GPSDO, compared
the original FIR implementation with the batched version on the same
RTX PRO 6000 Blackwell. Complete time fell from 16.132 s to 7.534 s
(2.14×), and measured host ray preparation from 10.378 s to 2.791 s.
Both runs processed 419,754,681 IQ samples in 401 GPU render batches with
819,824 projection cells, the same propagation seed, independent
background noise and a correct DATA and physical quiet result. The
timing is a single controlled pair on one device. It measures faster
simulation preparation as part of the complete run.

On 11 December 2026, a full RTX PRO 6000 Blackwell Server Edition with
driver 595.112.07 passed the bounded wide-renderer and diffuse projection
checks. The renderer agreed with the CPU within 0.000105 absolute IQ error
in noisy windows of a 12.88-billion-sample source. The 0–55 Hz diffuse
fixtures agreed within one signed Q12 unit, including split batches and
restricted tone pools. A receiver prefix committed 256 cells through Vulkan
without gaps or CPU projection.

On the same device, the hosted HF GPSDO suite in Automatic used the full
planned geometry. With the first three cases running, the first update
showing both GPU stages recorded 29 GPU render assignments covering 30,408,704
samples and one Vulkan diffuse projection assignment on Acoustic Worst at
191.6 dB. The same update recorded 3 CPU render and 343 CPU receive
assignments while the cases warmed up. The suite was then cancelled. This
checks placement and reporting during startup, without qualifying sustained
throughput or full-word delivery at those losses.

A bounded CPU-only check on a Ryzen 5 PRO 5650U used four shortened
rolling-tone cases (None, Acoustic Worst, HF Typical, HF Common), 3,200 cells
per logical tone, and 70 dB block E/N₀. All four recovered DATA and scored
quiet in both execution modes. On 12 logical CPUs, elapsed time fell from
18.13 s serial to 16.40 s with overlap, and average process utilization rose
from 81.3% to 84.7%. Peak resident memory rose from 114 to 252 MiB. With
affinity restricted to three logical CPUs, the two-case start took 35.95 s
versus 36.94 s serial, with average utilization of 97.8% versus 93.2% and
peak RSS of 148 versus 92 MiB. These comparisons match case geometry and use
fresh noise. Physical GPU throughput and saturation remain unmeasured.

On the same 12-logical-CPU host, a native worker running the original weak
IC-7100 cases in Automatic reproduced a one-case stall while the monitor reported
about 37 MiB free in the integrated GPU's dedicated aperture. The worker
could access only software Vulkan. With compatible-device admission, nine
cases made progress within the matched 12-second startup window. A separate
28-second run reached ten active cases and used 96.1% of the CPU allocation
over its final twelve seconds, with 20 of 24 worker lanes leased. The worker
reported no compatible GPU. These bounded checks verify queue behavior and
CPU occupancy through startup, and leave reception outcomes and physical GPU
throughput outside their scope.

**Clear received** discards received messages, plots, replay, queued DSP
work and map spots across the application. Outgoing messages stay queued.
Active live capture reopens with a fresh receiver and acquires new DATA
from the timestamps of the new capture.
Changing the detector plane, track, phase reference or selected history row
leaves detection unchanged.
**Matrix Processing** shows executed assignment counts, stage wall times,
input and scored frontiers, and the input backlog. It shows the actual routes
for projection, coarse coherent scoring and fine search, including device work
and fallback. CPU and GPU assignment times may overlap. A device activity
sample and a completed receiver assignment measure different things.

The **Raw acquisition aperture** diagnostic is on Matrix Processing. It may
show one bounded below-cutoff candidate from live acquisition. It is not added
to the received-word history and cannot indicate DATA or message completion.
A completed simulation with no public receiver receipts can retain its final
raw candidate for inspection.

The separate emitted-composite preview shows the expected TX spectrum with the
configured DATA noise reference and source time. It uses the native waveform,
including the selected cover and Helper, before the propagation channel.
For coded MFSK, **Glide limit** gives the longest transition the applied
profile permits. Shorter jumps can use less. The preview computes the
requested FFT rows with the same phase law and edge tapers as the transmitter,
without allocating an entire long word. It does not model the radio filter.

### Console Helper Carrier

**TX power** is the mean power of active FSK. **Helper Carrier Power** is
the combined output budget. With **Aux only** Off, zero disables the carrier.
The two pilots and the modulated Auxiliary share the smaller of the power
remaining after FSK and the **Helper Carrier Ratio Limit** times FSK power
(convert dB to a power ratio). A budget at or below FSK leaves no carrier.
The low pilot runs 3 dB below the high pilot and the Auxiliary runs 9 dB
below the high pilot. These are active mean powers. The beacon can be
much stronger than DATA. For example, a 40 W budget with 2 mW FSK and
the 90 dB ratio limit leaves 39.998 W for all three carriers. The Console
shows 24.58 W for the high pilot, 12.32 W for the low pilot and 3.095 W
for the Auxiliary. The link plan continues to use the declared FSK power
alone.

**Aux only** keeps FSK and suppresses both pilots. Its three dB choices
are relative to FSK. Its four wattage choices specify independent Auxiliary
power. In either case the selected power applies to the shaped record mean,
including punctuation and symbol transitions. Retune guards, quiet slots and
burst edges reduce whole-transmission energy. The other two power controls
are disabled and retain their selections. In ordinary playback a common
gain reserves peak headroom for the composite. Calibrated playback checks a
conservative peak bound against the radio PEP reference and TX Volume.
These controls do not set physical radio gain. Verify the radio passband,
linearity and actual output separately. A very strong carrier can overload
a receiver or leak into the DATA band.

Enter zero to 16 printable ASCII characters in **Helper Carrier Callsign**.
Entering a callsign alone leaves the beacon off. Enable **Aux only** or
allocate Helper power above DATA to transmit it.
The Auxiliary sends successive records throughout DATA, including a time
record when the field is blank. Matrix uses the same nine-symbol APSK
codec and character cipher for public and private operation. The public
Amateur key is known to everyone and provides no secrecy. The clear time
phase repeats after 8.125 seconds. The encrypted 112 character and padding
bits use the absolute 400 ms UTC epoch, so they still change when that
phase repeats. The same key, epoch and text give the same result. Use a
station-specific private key and never change the text within a key's
epoch. Decoding requires a capture clock within about four seconds.
Update both endpoints together for public callsigns. The older clear
character format has no automatic fallback. No record authenticates the
sender. The link command
contains the configured callsign in plain text. The Matrix flags are
`--helper-power`, `--helper-ratio-limit`, `--helper-callsign` and `--aux-only`.
For example, `--tx-power 2mW --helper-power 40W --helper-ratio-limit 20
--helper-callsign=N0CALL` reserves 2 mW for FSK and allows 200 mW of
additional carrier power. With `--aux-only 100mW` this becomes 2 mW of FSK
and 100 mW of Auxiliary alone.

The normal record lasts 400 ms. A 400 ms hop uses the full 320 ms flat
interval by removing 80 ms of straight lead. All nine 20 ms transitions
remain intact. Each full hop starts a fresh record. A partial first or last
hop can have less time available. Word boundaries within a dwell preserve
the carrier clock. The mixture precedes oscillator errors, propagation,
obstruction and receiver noise. Eligible Vulkan channel renderers
generate the pilots and beacon from bounded batches of host-encoded APSK
records in the existing channel model buffer. The simulator
reports render routing separately from receiver compute. Hopping and
unsupported channel effects use CPU rendering. With or without hopping,
the coded MFSK receiver can batch zero-padded 256-bin or 512-bin FFTs on
Vulkan. Automatic compares elapsed projection time including packing,
transfer and ordered host processing. The CPU retains the authoritative
power history, measured interference rejection and physical quiet
decisions. Device scoring reuses a bounded mirror of projected rows.
If a device batch fails, Automatic discards the scratch results and uses
the original IQ on the CPU. Matrix Processing reports this fallback.
The Sub9 receiver samples at 2.56 Hz and cannot represent these records.
False Admissions excludes Console carriers.
The separate guarded experiment and calibrated cover
are incompatible with the Console carrier in calibrated playback.

In **Received signals**, the DATA time is an estimate from the first
admitted DATA sample to the receiver's clock-adjusted end of the last
DATA word. Each word uses its actual address and dwell layout. This span
includes retune intervals between those words. It omits closing quiet,
receiver search lookahead and any separate Helper lead or tail. The
selected details give both duration and start offset in capture seconds.
Previously the list showed only that offset. For example, a three-word
`fox` capture at 8 kHz with 6,688 tones of 1.28 s per word began 0.387 s
into capture. Its measured span was 25,679.694 s (7.13 h), close to the
nominal 25,681.920 s. Clock and arrival fits can shift the endpoints.

An **@** time locates the start of an Auxiliary observation. The row
shows a measured Auxiliary frequency and reference
level in dB relative to unit IQ, with a callsign only when recoverable.
The live monitor and simulation replay use received IQ independently of
DATA. A strong straight tone alone does not demonstrate a record. The
monitor checks local phase coherence, searches within 150 Hz of the
estimated Auxiliary frequency, then verifies the shaped phase reversal and
smooth transitions before resolving the APSK points. Only a very clean
record stands alone. Otherwise a second observation must agree in
frequency and record timing for a carrier report. Decoded text or a
decoded blank additionally needs three matching records and a majority
among nearby candidates within eight record intervals. **Blank callsign**
indicates a decoded time-only record. **Callsign unresolved** leaves the
contents unknown. A separate weak-signal measurement removes
the two pilot components and compares phase on opposite sides of the
reversal over 64 to 256 successive 400 ms records. It checks the phase
slope within the reference plateau and compares other record timings to
reject stationary narrowband noise. A straight reference followed by
modulation can produce a large timing contrast even without a reversal.
The signed reversal score must reach 5.5 standard errors above zero and
8 above the timing average. These empirical gates do not imply a calibrated
false-alarm probability. The history resets on gaps and after 102.4 s. The browser
shows the start and length of this measurement, which cannot decode a
callsign. It requires neither repeated ciphertext nor a known payload.
A previous callsign in the same receive
session is explicitly marked as the last decoded value. This record has no
checksum, so even a plausible-looking callsign can be wrong.
The result is a diagnostic, never evidence of sender identity, DATA, or
message closure. The wide EME simulation tuner can use the midpoint of
a strong measured pilot pair to center its next frequency trial. Ordinary
keyed DATA still confirms tuning. No joint decoding is performed.

**Wide Aux-only acquisition.** Without pilot tuning, a declared radius
above 150 Hz enables a coarse search on the captured 8, 16 or 32 kHz IQ.
For a strong signal, two consecutive 32 ms spectra must agree on a
dominant line. A measured pilot companion distinguishes the high pilot
from the beacon. The monitor can remix up to 128 ms of recent IQ into
its narrow decoder. It retains
the original capture dates and restores the measured frequency for display.

For weaker signals, the monitor reuses those spectra over two successive
blocks of 64 looks (4.096 s total). It sums clipped, normalized powers
inside the declared frequency range. Each peak must reach twice the
larger of the white-noise reference and the local median. The peaks
must agree within 31.25 Hz. A peak more than 90 Hz from the current
center can recenter the ±150 Hz decoder. Only fresh samples after that
change count toward a reversal. A waterfall stripe alone cannot create a
browser entry. Competing lines and rapid frequency changes can delay
acquisition.

This processing has no effect on DATA. Gaps reset the acquisition history.
Hopping can change the frequency error by up to the declared error times
the dial span divided by the highest dial. Three matching decoded records
can use this allowance across hops. Unresolved carrier confirmation retains
the 4 Hz tolerance. Live reception requires the signal to reach the input.
A beacon 1,500 Hz above center with a further +484 Hz error can be outside
a radio's filter even when the DATA tones pass.

**Helper tuning with a wide oscillator search.** With Console pilots on
and a carrier search wider than ±120 Hz, the 8, 16 and 32 kHz receivers
look for the two pilots at ±1,250 Hz before the Auxiliary monitor and
DATA scorer. Matrix Processing reports the tuning offset, scan steps,
locks, simulated hop predictions and residual error. Aux only and narrow
searches keep the ordinary receiver. The separate wide EME coarse scan
above retains its own settling and keyed confirmation.

The simulated receiver tunes the noisy mixture and applies an 8 ms
low-pass filter with a 1,750 Hz cutoff and 4 ms delay. This selected
band passes the pilots and the beacon when centered. It does not model
a particular radio's filter or tuning latency. A scene whose shifted
Helper sidebands would alias at the input sample rate is rejected.
The receiver tests overlapping dial positions in 600 Hz steps. Two
32 ms observations must agree on pilot spacing, relative level and
center. A measured correction affects subsequent samples only. The
public DATA search, clock and quiet requirements stay in force.

For simulated FHSS the matched receiver uses its nominal dial changes.
At first it scales the measured offset by the dial ratio. With enough
frequency diversity it estimates the slope separately from a common
offset. Each hop discards partial phase observations. Short outages
retain the estimate. Two seconds without a pair releases lock and
resumes acquisition, with periodic returns to the last working setting.
No actual oscillator error, payload or callsign is supplied to this fit.
Live audio adjusts the digital mixer before resampling and resets on
capture gaps. It has no nominal hardware dial events or physical radio
control. Both pilots must reach the audio input. A 2.2 kHz filter
cannot pass the 2.5 kHz pilot pair together.

In the earlier rolling configuration, a native 14 MHz flat simulation
with Fake FCC at 400 ms, 2 mW DATA,
40 W total, 100 dB loss, −165 dBm/Hz noise and 3 dB reserve, CB-SSB
put the beacon about 484 Hz off center in one realization. Before tuning
the ±150 Hz monitor reported no Auxiliary observations. With seed 1 and
UTC second 1,800,000,000 the receiver acquired the pilots in 0.626 s,
predicted 491 changes during a single long DATA word, resolved `blah`
and scored closure. One repeat with a 30% obstruction probability per
dwell (loss fixture 75) retained all 491 predictions, decoded the callsign
and closed DATA. With `fox` and no obstructions, all three words and
the callsign were received over 1,475 predicted changes. A 144 MHz
comparison acquired about 5 kHz of offset
on the 32 kHz clock. At 14 MHz the native Console also showed the decoded
callsign and closed DATA with the IC-7100 model, both at 40 W total
and with 40 mW DATA and +3 dB Aux only. The three Automatic runs used
CPU channel rendering and Vulkan energy scoring on RADV RENOIR.
These are simulated examples, with fresh noise on each run. Acquisition
can consume the first records of a short signal. A live-path PCM fixture
tracked a +460 Hz pair and released lock after the pilots stopped.

**14 MHz CB-SSB Auto check.** At 4 W DATA, 90 dB loss, −165 dBm/Hz,
3 dB reserve, crystal baseband and no spread, the pair's RF allowance
alone is ±560 Hz. The former ±500 Hz limit led to 196.608 s per 10 bits
and a nominal 98.32 dB margin without hopping. All four original
simulations missed `fox`. With expanded coverage Auto selects 128
independently keyed 16 ms tones at 62.5 symbols/s, with the following
results for either DATA alone or +3 dB Aux only.

| RF setting | Mean seconds per 10 bits | Estimated margin | Margin at the simulator's 100 dB block E/N₀ cap |
| --- | ---: | ---: | ---: |
| Off | 2.048 | 71.52 dB | 57.39 dB |
| Fake FCC, 400 ms | 2.560 | 70.35 dB | 56.22 dB |

The high C/N₀ of 111.02 dB-Hz leaves substantial excess energy even at
the fastest short-look rate. The margin is a link estimate. It cannot
predict front-end overload or guarantee acquisition. A native Console
replay recovered the full pangram and scored quiet in all four cases.
The two Aux-only cases also resolved `blah`. In each of four `fox`
runs Automatic used one 512-look Vulkan projection batch on RADV
RENOIR and CPU processing for the remaining projections and scoring.
A one-word Aux-only hopping probe initially missed callsign confirmation
on 5 of 60 oscillator seeds. Allowing bounded hop motion and recentering
before the edge of the narrow filter recovered the text and callsign
on those 60 seeds at UTC second 1,800,000,000. These are simulation
checks with fresh background noise, without physical radio qualification
or a measured probability of success.

At 8, 16 and 32 kHz the Auxiliary monitor filters before reducing to
800 samples/s. It first mixes to the Auxiliary center and averages pairs
or groups of four at the two higher rates. This puts both pilot beats
within the 8 kHz input band of the shared 161-tap, 350 Hz low-pass filter.
The filter runs at the reduced output cadence and its 10 ms delay is
removed from the reported time. Simple averaging all the way down to
800 samples/s let DATA and the pilot 2,750 Hz below the beacon alias
into the metadata band even on a flat link.

Sample clock error also changes the separation of the nearer pilot and
the beacon. A pilot fitted on the first plateau can leave a rotating
residual 250 Hz away during the symbols. On a detected record with a
stronger measured high pilot that fails the original pristine-record
check, the monitor filters again around the measured beacon frequency.
A centered 31-tap, 200 Hz low-pass precedes the final reduction to
400 samples/s. The monitor refits timing and symbols without relaxing
confirmation. Applying this filter to every record impaired single-record
decoding of a clean blank beacon. The DATA search stays independent.

The nine APSK symbols use 128 radii and 128 phases. Even a strong beacon
can change gain by more than a radial step during the metadata. When the
ordinary constant-channel decode fails on a strong shaped record, the
8, 16 and 32 kHz receivers can fit a direct path and a 2 ms echo with
cubic complex gains. This extra fit uses the nearest 400 ms epoch, the
public reversal and the locally keyed padding hypothesis for calls up
to eight characters.
It checks the measured padding, rejects a competing printable continuation,
and omits every fourth bucket from a second fit. The new channel must
predict the withheld reference samples and both fits must give the same
character decisions. The normal decoder retains its wider clock tolerance
and 16-character capacity. The fallback requires sufficiently accurate UTC
and enough undistorted records. Neither decoder reads the transmit entry.
Short messages, deep fades and other delays can leave the callsign unresolved.

**Flat link with strong pilots.** At 14 MHz with a crystal baseband,
IC-7100 shift oscillator, 2 mW DATA, 1,500 W combined, 20 dB loss,
−165 dBm/Hz noise and 3 dB reserve, Auto selected 62.5 Hz FSK and
32 kHz IQ. Spread Off leaves clock error, frequency wander and phase
diffusion enabled. At Unix second 1,800,000,000 with seed 1, the clock
error was about +88.8 ppm and the observed offset about +12.2 Hz.
The original monitor detected 13 Auxiliary observations during
`the quick brown fox` and resolved none. With ideal oscillators it
resolved all 14 observations. Replaying the original impaired IQ through
the updated monitor resolved `blah` on 12 of the 13 observations with
no incorrect text. At this UTC, `fox` (three words with the previous
dictionary) also yielded a confirmed callsign
with seeds 1, 2, 213, 421, 713, 972 and 973. A wrong-key run detected
the beacon without reporting text. With Helper disabled there was no
beacon report. A single 0.512 s word did not supply enough records for
confirmation. With the current dictionary `fox` takes just two words.
Fixed-frequency Auto and Fast 62 recovered those words and closure but
missed the callsign. Both confirmed it with the three-word `foxy` control.
A 16-character control remained unresolved with the
declared oscillators. These are simulated examples, without a guarantee
of decoding at every epoch, record length or physical receiver level.

Live monitoring consumes continuous capture IQ. Simulations inspect the
whole capture up to 24 minutes and eight evenly spaced 180 s windows in
longer runs. The earlier one-second windows at sparse waterfall snapshots
discarded the history needed to recognize a weak beacon. Short beacons
between windows can still be missed. The DATA receiver sees the whole
capture. The spectrum views retain the full output of the existing display
FFT. Enabling Helper or Aux only widens the view to include the carrier
frequencies while estimating contrast from DATA bins away from the carriers.
With both off the normal range applies even if a callsign is stored. This display
range adds no FSK positions, search hypotheses or detector FFTs. For held
coded MFSK, the scope shows two-cycle measured excerpts. The filtered red
trace uses received complex samples translated to the display IF. The
blue reference comes from the decoded schedule.

With 2 mW DATA, 100 mW total, 130 dB path loss, −137 dBm/Hz, 10 dB
reserve, crystal and IC-7100 clocks, FT8 disturbed and 14 MHz shift,
Auto selected 6,688 visits of 1.28 s. The native Console check used one
word and scored quiet. It showed the three carrier bands during simulation,
then restored early and late measured tones while scrubbing after replay.
An earlier detector-only history lost the start of this word when its
2,048 rows rolled over. The receive view spanned 159.4–3190.6 Hz.
With the Console carrier enabled and disabled, the receiver processed
137,044,609 samples with zero input gaps and reported the same 1,070,661
MFSK projection units. The CPU still has to synthesize the extra carriers
when simulated channel rendering falls back to the host.
The native GUI family test reached its existing timeout while other builds
ran. The isolated GUI check passed in 114 seconds with the same timeout.

Two 120 s narrowband noise controls at the expected Auxiliary frequency
(8 kHz IQ, correlation coefficients 0.99 and 0.999) previously produced
six spurious reports. The revised monitor produced none on the same
samples. A separate weak beacon at +17 Hz produced observations without
recoverable text. These checks do not bound the false alarm rate in the field.

In the 100 mW Console case above, DATA originally arrived without an
Auxiliary row. The revised receiver showed a separate unresolved beacon
and retained both rows after replay. The native regression includes
two 120 s disturbed-channel mixtures at the paired carrier level and
one Aux-only mixture. All three detected a beacon without inventing a
callsign. White noise, narrowband noise, and fading DATA with two pilots
but no Auxiliary produced no reports in 180 s controls. A separate 600 s
correlated noise run (coefficient 0.999, seed 67210) also had no reports.
A prototype without the phase-slope check had admitted colored noise.

**Weak beacon with CB-SSB error.** At 14 MHz, 2 mW DATA, 120 dB loss,
−137 dBm/Hz, 3 dB reserve, crystal baseband and FT8 disturbed spread,
Auto selected 40 s Fake FCC dwells. The 100 mW composite has 7.58 mW
of Auxiliary power and two tuning pilots. Aux only +3 dB has 3.99 mW
and no pilots. At UTC second 1,800,000,000 with oscillator seed 1, the
error ranged from +475 to +509 Hz. The original wide search required
a dominant fraction of the full 8 kHz IQ power and missed the weaker
beacon. The first successful measurement now ends at 26.3 s with pilots
and 30.4 s without. Additional Aux-only checks passed with seeds 213 and
54 at 40 s, seed 1 at 400 ms and seed 213 without hopping. The wrong-key
control retained the unresolved beacon without DATA or closure.

Both Console commands showed an unresolved Auxiliary row after replay
alongside the recovered one-word message on CPU and Automatic. The
latter used CPU rendering and scoring, with four and three Vulkan
projection batches respectively on RADV RENOIR. These simulations use
fresh noise and do not qualify physical radio reception.

In a 112 s control, leaving the amplitude taper, metadata, fading, DATA
and noise intact while undoing only the phase reversal exposed a false
report from timing contrast alone. Requiring the full contrast threshold
against zero instead lost an earlier weak 10 Hz spread case. The two
gates together retained those weak detections and rejected the modified
waveform. Tests also covered offsets of ±484 Hz, interrupted captures,
white and narrowband noise and fading DATA with pilots but no beacon.

The native Release build on a Ryzen 5 PRO 5650U (15 GiB visible RAM,
integrated Radeon 1002:1638, Mesa RADV RENOIR 25.0.7, Vulkan 1.4.305)
matched CPU DATA, quiet and timing with forced FP32 Vulkan FFT projection
across Helper off/40 W and no hopping/Fake FCC. Six batch sizes from
1 to 1,031 looks gave maximum relative complex error below 1.52 × 10⁻⁷.
On a one-word automatic 100 mW Console run the GPU rendered 134,947,457
of 137,044,609 samples and projected 6,528 of 1,070,661 looks. CPU
projection won most short batches. Actual assignment counts depend on
load. This checks routing and reception, without establishing a speedup.
In the 3.2 kHz renderer fixture near sample 2³², correcting the source
clock division with a fused multiply-add residual reduced a failing
0.000416 IQ error to a maximum of 0.000103 on this device.

The software Vulkan check used Mesa llvmpipe with test-only adapter
discovery. It exercised a 1,048,576-sample channel batch on that Console
profile with CPU MFSK scoring. Five carrier fixtures included a quiet
interval, a phase restart, 40 W Aux only, a long hold and coordinates
beyond 2³² samples. An initial extra binding, envelope cancellation and phase
precision at large coordinates needed corrections. Maximum complex sample
error against the native reference was below 0.0001 in these fixtures.
Software rendering establishes neither physical GPU throughput nor utilization.

For 8 kHz coded MFSK, a strong carrier can leak into DATA projections.
The old Blackman window reduced sidelobes but still weighted DATA according
to the fading pilots. The receiver now fits cubic complex envelopes around
−1250, +1250 and +1500 Hz in each 16 or 32 ms look. It subtracts the fitted
components and normalizes the residual before combining looks. The
subtraction fades in as a measured guard bin rises from 1/16 to 1/8 of
look power. The full DATA search must end at least three FFT bins
inside the pilot frequency (31.25 or 15.625 Hz per bin). Wider searches lack this protection. The fit
needs no decoded beacon, transmitter settings or change to the DATA calendar.

The short 32 kHz FSK grid uses the same cubic fit on 512
samples per look. It probes every fourth sample, then checks the full
look before subtracting anything. The fit requires the wide HF pool
with more than three bins between the pilots and the full search,
including carrier and spread bins. For external FHSS, the DATA guard
must span at least two 16 ms looks. Each fit starts fresh, so no pilot
phase estimate is carried across a retune. At 14 MHz with the IC-7100
and the same 40 W settings, the 400 ms hopping `fox` control improved
from zero to three decoded words and scored closure. Neither a wrong-key
control nor a carrier-only check at +12.3 Hz with per-hop phase changes
produced DATA or closure. Long holds and the experimental sample-grid
phase search are excluded. Normalization uses the residual
DATA-band median. All frequency trials in the subsequent arrival fit
share one conditioned copy of the observed word and its timing margins.
The input to the Auxiliary monitor and spectrum display is unchanged.

On the flat 1,500 W case above, the original receiver recovered zero
of 25 words of `the quick brown fox jumps over the lazy dog` at Unix
second 1,800,000,000. Conditioning the FFT input recovered all 25 at
that time. With starts requested at 1,797,460,471 and 1,797,460,502 it
recovered only 23 and 22 words. Timing refinement on the raw pilot-rich
input could move the next search off the word. Conditioning the timing
fit recovered all 25 words and a single closing quiet interval at each
of the three starts. Higher polynomial orders and tapering individual
looks did not reliably fix this loss. No decoded callsign or transmitted
signal settings enter the subtraction.

The native Console simulation recovered `blah`, all 25 words and scored
closure with no input gaps on CPU and in Automatic mode on the local
Ryzen 5 PRO 5650U and RADV RENOIR system. Automatic used three Vulkan
energy and two coherent assignments. The CPU rendered this short capture.
In separate 32 kHz checks the fit left 1,280 isolated DATA-tone looks
(32 positions, eight phases, five offsets spanning ±10 Hz) and 2,000
white-noise looks unchanged. These checks do not measure field sensitivity.

At 2 mW DATA and 40 W total with Fake FCC, 14 MHz, 130 dB path loss,
−137 dBm/Hz, 3 dB reserve and FT8 disturbed, Auto uses 2,560 symbols
at 6.25 Hz. In the matched 10 Hz, 3 ms two-ray fixture (seed 12, +13 Hz),
adding Helper originally dropped the known-start score from 14.22 to
3.78 against a 6.7 cutoff. After conditioning it scored 14.10. A separate
400 W, −11 Hz case at the reserve boundary scored 9.73 versus 9.82
without Helper. Beacon alone, noise and the unrelated key stayed below
cutoff. These are controlled comparisons, distinct from blind acquisition.
The Console recovered short DATA and physical quiet with the original
40 W link settings, and showed decoded tones when inspecting replay.
Turning both carriers off narrowed the spectrum from 159.4–3190.6 Hz to
534.4–2503.1 Hz even with the callsign retained.

**Large power differences in simulation.** With a 1,500 W combined
budget, 2 mW DATA and a blank callsign, the same link allocates about
921.90 W high, 462.04 W low and 116.06 W Auxiliary. The mean power
difference is 58.75 dB. After 130 dB loss the declared total is
−68.24 dBm and DATA is −126.99 dBm. DATA alone has 10.01 dB-Hz C/N₀.
The 2,560 placements of 160 ms accumulate 409.6 s of tone energy for
each ten bits, with a scheduled mean of 412.90 s including hop intervals.
The current `ft8-disturbed` preset means HF common, 1 Hz and 2 ms.
The native known-start comparison (seed 421, −11 Hz) scored 15.11 for
DATA alone and 14.80 for DATA with the full carrier against 6.7 admission.
Helper alone, noise alone and Helper with DATA reduced 30 dB scored
3.34, 3.13 and 3.34. The unrelated key failed each check. A separate
automatic Console simulation acquired all three words of `fox` and
scored closing quiet without a configured start.

This is a linear floating-point IQ result. The model includes oscillator
motion and phase diffusion. It does not establish converter headroom,
amplifier linearity, AGC behavior or the actual close-in noise spectrum
of a radio. Strong pilots can raise the effective noise floor through
[reciprocal mixing](https://www.analog.com/en/resources/technical-articles/specifications-and-measurement-of-local-oscillator-noise-in-integrated-circuit-base-station-mixers.html).
The calibrated playback bound for this combination is about 5.08 kW
peak envelope power, using the sum of component amplitudes and the
1.8 Auxiliary peak factor. Actual peaks depend on relative phase and
symbol timing. A 1,500 W peak rating alone cannot validate this mean-power
example.

**Auxiliary with DATA.** With 4 W DATA, Aux only +3 dB (7.98 W), 20 dB
loss, −165 dBm/Hz, 3 dB reserve, crystal and IC-7100 at 14 MHz, HF common
and Fake FCC, the Console caps simulated block E/N₀ at 100 dB. In the
automatic UTC case starting at Unix second 1,800,000,000 (seed 1), the
earlier receiver got 25 DATA words and quiet but no callsign. The updated
receiver also recovered `blah`. Three separate Console runs with the
25-word example recovered it. Three runs with the short `fox` message
recovered DATA and detected the beacon but left its name unresolved.
The message length determines how many independent records can be seen.

Filtering by itself produced occasional wrong printable characters.
Two agreeing channel fits even reported `K1TERT` for `K1TEST` on a
fading control (rays 281 and 714). The stricter confirmation and withheld
sample check rejected that error. A 16 s per case check with ten calls
of zero to 16 characters, direct seeds 281, 972, 679, 713 and 973,
echo seed plus 433 and 1 Hz / 2 ms fading yielded 257 resolved reports
among 1,530 detections before transition shaping. Repeating with
continuous shaped DATA across word joins yielded 424 resolved reports
among 1,530 detections. Neither check produced a wrong name. These correlated observations
from bounded software checks cannot establish a correct-identification rate.

In the earlier Blackman flat-channel check with two 10-bit words, 8 kHz coded MFSK,
two copies, four looks, +17 Hz offset, +18 ppm clock error, block E/N0
90 dB and the 40 W / 2 mW example above, both words and scored quiet
recovered at 400 ms and 4 s dwell. Before windowing, both openings failed.
The monitor recovered the correct callsign on 25 of 26 and 18 of 21
observations respectively. Fitting both ends of each APSK transition
removed a one-character error seen with sequential quantization. An
independent −21 Hz, −14 ppm check with a different callsign recovered both
words and closure with hopping off and at both dwell lengths.

At 2 µW DATA with the same 40 W budget, both openings still failed at
+17 Hz, even with block E/N0 at 90 dB. The monitor recovered the callsign
on 25 of 26 and 19 of 21 observations. These are individual simulated
captures, with observations counted independently of DATA decisions.
They do not qualify radio dynamic range, delivery probability or callsign
accuracy in other channels.

### Guarded Helper experiment

The guarded profile supports an experimental Helper pair and canonical
Auxiliary waveform. Helper lead and tail are independent of DATA timing.
The optional receiver aid measures the common carrier from observed IQ and
can add a coherent frequency trial after independent DATA search misses.
DATA establishes the start, address and message completion. A passing
independent DATA decision retains priority. Pilot phase is used only to
estimate the carrier.

In **Matrix Transmission**, calibrated live TX accepts independent FSK and
cover powers and a full-scale radio PEP reference in W, mW or dBm. With live
Helper enabled, the guarded, unshifted profile also checks modeled leakage
into the protected DATA band. The PEP estimate includes the generated
composite and its 48 kHz envelope reconstruction. The report describes the
modeled drive at **100% TX Volume**. A different TX Volume scales the delivered
amplitude. The transmitter checks the requested waveform and the adjusted drive
against the calibrated PEP limit before playback. Physical filters, emission
masks and radio gain require separate measurements.

### Review of the 1,273.7-second HF suite

The supplied run passed all 52 cases at nominal signal level. Across the
52 rows, the GPUs rendered **70.99% of 634.86 billion IQ samples** and
handled **79.67% of render batches**, **1.68% of receive assignments**,
**2.69% of explicit energy evaluations**, and **1.65% of rolling cells**.
The quantities have different units and batch sizes. CPU proofs can
eliminate carrier candidates before a GPU scorer receives work. The
crystal rows report 2.46 billion admission proofs and 55.35 million
explicit evaluations. The 97.8% ratio describes those two counters.
Other support bounds, row building and projections also consume receiver
time. Each case measures its competing routes by completed work and wall
time. Concurrent renderers and receivers can compete for the same GPU.
The summed render/setup and receive intervals, 65.54% and 33.89% of
summed case wall, overlap across cases. Phase preparation within the
render interval accounts for 28.77% of that interval.
[Suite accounting](../src/gui/matrix/test_suite_batch.hpp) ·
[CPU proofs and device scoring](../src/matrix/receiver.cpp) ·
[Render routing](../src/matrix/simulation.cpp)

The wide carrier bound now reuses circular range maxima across shifts
over the same legal tone pool. It keeps the direct sweep for small work,
the non-finite row guard and ascending FP32 tone additions. On a four-core
CPU replay of Crystal HF Typical at 166 dB, four matched warmed 8.192 s
quiet windows moved from a median 94.5 ms to 52.5 ms. Each version
advanced 65,536 scored samples per window, certified 5,728,212 hypotheses
and explicitly scored 21,588, with zero DATA, gaps or exhaustion.
Those timings cover warmed receiver work for that aperture. In a separate
full-reserve pair at the same quote, both receivers recovered word 683 at
the expected UTC address and scored one physical completion after
76,190,224 IQ samples. This pair used a +5.75 s receiver clock offset
and independent fresh background noise.
[Range maxima](../src/matrix/carrier_trajectory.hpp)

The Crystal EME Focused row took 309.01 s against a 1,244.73 s median
for its group, with 13.429 billion IQ samples and 26.229 million rolling
cells. It rendered 99.18% of the samples on the CPU and completed GPU
assignments as well. The batch scheduler grants the final queued case all
available worker lanes. With 52 cases admitted and a 184-lane budget, the
other 51 cases can each receive three and leave 31 for this last row.
The same arithmetic on a 162-lane budget leaves nine. The supplied log
lacks the per-case lease and launch time needed to attribute the full
timing difference. EME and the preceding 1,249.23 s Crystal Aurora Best
row share the same DATA address on the 2.048 s opening grid. The suite
now records the lease, launch offset and exact DATA opening. Its renderer
timings distinguish submit/fence time from device command time and label
sums that can overlap across devices.

Three fresh isolated replays used the supplied EME DATA address,
propagation seed, word and 175.3 dB crystal link. The host had an EPYC
7V13, 256 logical CPUs in the affinity set, an 81.6-core quota and three
full RTX 5090 GPUs. The native GCC 13.3.0 Vulkan binary had SHA-256
`3e8454c48d4a0b49e348b5ed0ba1c20db94b29deb6d133259687fa860268a3e7`.
The replays drew fresh background noise and each recovered word 341 at
address 877480163, completed at the expected scored quiet address
877889763, and processed 13,429,243,180 IQ samples and 26,228,976 rolling
cells with zero gaps.

| Compute | Workers | Wall time | Receive | Render/setup | GPU IQ | GPU rolling |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Automatic | 3 | 351.6 s | 140.7 s | 160.0 s | 99.93% | 75.15% |
| Automatic | 31 | 281.6 s | 66.1 s | 152.7 s | 49.57% | 2.97% |
| CPU only | 31 | 278.9 s | 51.8 s | 135.1 s | 0% | 0% |

More workers reduced Automatic wall time by 19.9%. Its CPU-only match
finished within 1% on this geometry and host, using about 4,091 sampled
process CPU seconds versus 1,685 in Automatic. The two captures had the
same IQ and rolling coverage. Fresh noise and placement can change the
number of explicit scores and admission proofs. Render routing reduced
exclusive phase preparation in Automatic, while CPU-only rendering and
receive intervals were shorter. Periodic device busy samples averaged
2.9–6.7% per adapter for Automatic at 31 workers and 3.9–6.2% at three.
The executed rolling GPU backend was Vulkan. Neither arm records Tensor
Core projection work. GPU assignment shares measure work volume.
The worker comparison accounts for part of the 4.03× cross-case EME
outlier. The supplied suite ran its cases concurrently and omitted the
worker lease, so the original assignment timing remains unresolved.
A fourth Automatic episode with 31 workers, word 0 and propagation
seed 13750026885568123279 recovered correct DATA and physical quiet at
the full 3 dB reserve (−4.3 dB-Hz). It processed 13.429 billion IQ samples
with zero gaps in 262.4 s. Its different input draw excludes it from
the timing comparison above.
[Case scheduling](../src/gui/matrix/test_suite_batch.hpp)

Thirty-four rows report no device-local mapped render bytes and 46
report successful allocation retries. Thirty-two report exactly 15.
A phase-enabled diffuse renderer has five write-side buffers and a
separate readback buffer. Five first-choice failures per card on three
cards explain that count if all five fall back once. The allocator tries
only memory types compatible with each buffer. The reported bytes describe
mapped buffers on used cards. A device can still render from coherent
host memory when the mapped device-local type is exhausted. The supplied
log does not identify the refused heap or establish total VRAM pressure.
On a fresh three-RTX-5090 RunPod allocation, NVIDIA driver 595.112.13
exposed the host-visible coherent device-local type on the same
32,607 MiB Vulkan heap as the GPU-only type. Before the trial, the
reported heap budget was 32,094–32,110 MiB. Both isolated EME Automatic
replays used all three adapters without allocation or map retries. On
the 31-worker run, each adapter held 42,736,976 mapped bytes, of which
34,348,352 were device-local. The supplied run lacks a co-timed heap
receipt.
New native diagnostics identify allocations and mappings that took
alternate types, including the chosen and refused types and heaps per
adapter. A failed mapping on the renderer's recoverable path can also
select another compatible type while holding one workspace charge.
On two physical RTX 5090 adapters, the native fault-injection fixture
exercised alternate mapped types and exhausted recovery, distinguished a
fatal driver result, and verified cleanup and reuse with two live renderer
owners. Ordinary, diffuse and wide-coordinate CPU/GPU IQ comparisons
also passed.
[Vulkan memory](https://docs.vulkan.org/spec/latest/chapters/memory.html) ·
[Memory budget reporting](https://docs.vulkan.org/refpages/latest/refpages/source/VkPhysicalDeviceMemoryBudgetPropertiesEXT.html)

**Planned loss and physical limits.** The old GPSDO None and Aurora Worst
quotes are 193.9 and 178.9 dB. Both use 409,600 logical cells, but the change
from 3.2 to 8 kHz shortens DATA airtime by 2.5× and costs 3.98 dB of
available block energy. The required block E/N₀ rises from 40.17 to
51.27 dB in the model, combining spread, projection and search costs.
The 15 dB quoted difference therefore includes 11.11 dB of modeled
threshold change across different geometries. At fixed low-SNR diffuse
geometry, the reduction from 409,600 total cells to 262,144 accounts for
about 0.97 dB of integration gain. The 409,600-cell rolling catalogue was
developed with a 256 MiB prefix bound and signed Q12 accumulation limits.
The eight favorable CB SSB and crystal rows all choose this
length at 8 kHz with 32 positions and 15.625 Hz spacing. Across these
rows, the modeled required E/N₀ changes by at most 0.0051 dB for CB SSB
and 0.0076 dB for crystal, within the suite's 0.1 dB loss increments.
The 64 ms power look and absolute carrier search dominate the variation
from 0–1 Hz spread. The two carrier banks span about ±1,200 and ±3,001 Hz
and approach their respective planner work allowances of 20 and 280.
These dimensionless work estimates express geometric cost. Measured
receiver throughput and workspace headroom use separate evidence.

The 131,072-cell Aurora option uses two visits and a smaller
prefix. Extending it requires checking the trajectory lattice, timing
coverage, Q12 differences, service capacity and qualification of the
declared daily motion. A scratch native quote with 204,800 cells per
visit and the same carrier family took about 56% more airtime for
0.3 dB higher planned crystal Aurora Worst loss. The CB SSB
quote stayed at 172.5 dB. This length remains outside the production
catalogue. A separate CB SSB quote at 173.0 dB moved the explicit
nominal audio shift from 300 to 390 Hz with the existing two-visit
geometry and standard SSB passband. Its modeled margin rose from 2.59
to 3.41 dB at essentially the same estimated work. After allowing for the
nominal shift change, the guarded receive range expands by about 31.3 Hz
on each side while staying inside the 250–3,500 Hz passband. Audio tuning
affects both endpoints. Both the 300 Hz and 390 Hz routes recovered word
682 at address 877480162 and scored physical quiet at address 877742306
at −2 dB-Hz, the full-reserve level for 173.0 dB. These blind replays
used −5.75 s UTC mismatch, propagation seed 13360229794855554856, fresh
independent background noise, and the declared 55 Hz / 11 ms scatter.
Each consumed 8,595,262,808 IQ samples with zero gaps and modeled RF error
from −1,086.11 to +953.89 Hz. The 300 Hz route completed in 311.7 s and the
390 Hz route in 331.6 s. This draw establishes that both tunings can
deliver at the tested level. Automatic retains its established tuning
pending a repeatable receive advantage. The 210 dB suite search horizon
did not bind this run. Under the ideal stationary 55 Hz Gaussian diffuse
converse, with known timing and channel statistics, 90% delivery, false
admission at most 10⁻⁴, and the suite’s 3 dB reserve, 9.71 days permits
at most about 183.4 dB at the stated power and noise. Reaching 190 dB under those
assumptions requires at least about 200 days. Field variability places
separate limits on extending stationary-model results to long real links.
[Rolling workspace](../src/matrix/long_power.hpp) ·
[Diffuse bound](../_ref/algorithms-matrixModem/fsk-long-duration.md#diffuse-bounds-across-spread-declarations) ·
[Low-SNR fading](https://arxiv.org/abs/0712.2872) ·
[Measured HF Doppler variation](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1713968/full)

The rolling planner previously considered its supported interleaved holds
only after a single visit met reserve. It now checks those alternatives
on the rejection path within the same work bound. The following historical
rolling limits predate extended HF pages. At the 0.1 dB suite grid,
GPSDO None, Sub9 Best and Sub9 Moderate rise from 193.9 to **194.0 dB**,
and HF Best rises from 193.7 to **193.8 dB**. All 52 selected quotes accept
and reject the immediate 0.1 dB harder neighbor. These are planning
results for the same public DATA and quiet rules.
[Planner](../src/matrix/link_plan.cpp)

**Testing around a quote.** Freeze the planning inputs and vary injected
`--cn0`. Moving `--path-loss-db` can enable another aperture family
without visibly changing the displayed hold or spacing. A suite row's
`DATA opening Unix ns` can be passed as `--data-utc-ns` to replay its
physical opening. `--data-address` is available for older row logs when
the address maps to one legal opening. Both preserve the keyed schedule
when paired with the quoted link and payload. Each capture draws fresh
cryptographic noise. At 165 dB,
GPSDO Aurora Worst uses 800 cells per tone, 125 Hz spacing and 1,638.4 s
of DATA. Two seed/payload pairs, 261407/85 and 261433/777, each recovered
DATA and scored quiet at nominal +9 and full-reserve +6 dB-Hz. Neither
admitted at +3 dB-Hz. A distinct quiet capture scored two additional
windows with zero gaps or admissions. A +15 dB-Hz active wrong-key
capture also admitted nothing. These are bounded screens at this shorter
geometry.

Use coarse level pairs to select a fixed boundary and keep independent
episodes for confirmation. Vary the propagation seed and logical payload
between pairs and retain fresh background noise. Require one correct
addressed DATA word, expected physical quiet and zero input gaps. Keep
quiet-only, active wrong-key, neighboring-window or interfering inputs in
separate strata and check that each null capture actually scored. Count
whole independent episodes. Correlated UTC hypotheses, carrier paths and
adjacent quiet slots belong to the same episode. At one fixed geometry,
29/29, 59/59 and 299/299 give one-sided exact 95% lower bounds of at
least 90%, 95% and 99%. Zero false admissions in 29,956 independent null
episodes give a 95% upper bound of 10⁻⁴ per episode. Treat the score/cutoff
as a detector statistic and keep propagation strata separate.
[NIST binomial bounds](https://nvlpubs.nist.gov/nistpubs/TechnicalNotes/NIST.TN.2119.pdf)

For further throughput comparisons, hold the geometry, carrier model,
opening, word and worker budget fixed. Compare using completed IQ, rolling
cells, carrier coverage and delivery, including unsuccessful acquisitions.
The three-lane result and the 31-lane parity motivate comparing competing
GPU render and receive queues under concurrent suite load before changing
their admission. The renderer calibrates CPU, individual GPU and wider
GPU routes separately for DATA and quiet, with 16 input blocks per GPU
in automatic mode. Phase preparation already overlaps one render slab.
Measure exclusive phase time and wait time before replacing its recurrence
or removing full-rate IQ materialization. Any fused path needs blind
decision parity under the same diffuse scatter, sample-clock, oscillator,
delay and fresh-noise model.
Compare mapped and staged input on matched batches only after recording
type flags, per-heap budget and usage where the driver reports them,
actual allocation or map status, and end-to-end service under contention.
Use frozen geometry and known-channel projection references before
qualifying longer holds or altered phase arithmetic.
[Render batching and phase overlap](../src/matrix/simulation.cpp)

### Review of the 530.4-second HF suite

The two-adapter run passed all 52 nominal replays. It enabled Vulkan
on both adapters in every case, with no reported allocation or mapping
retry. Vulkan rendered 99.87% of 634.86 billion IQ samples, projected
32.28% of rolling cells and handled 1.95% of explicit energy evaluations.
Seven rows ended on the Vulkan Tensor Core rolling route. The final route
and assignment counters describe completed work. Device utilization and
the fraction of all projection work done by Tensor Cores require separate
measurements. Crystal reported 2.46 billion admission certificates and
56.90 million explicit evaluations. The host corrects trajectory rows and
bounds legal shifts before submitting surviving keyed scores.
[Carrier admission and scoring](../src/matrix/receiver.cpp)

The closest passing score was 11.259 against a cutoff of 10.310 for
Mediocre Aurora Best. That difference belongs to the detector statistic.
The 3 dB link reserve is a separate planning quantity.

All cases started within 16.56 s of the simulation batch. Fifty-one cases
received two worker lanes and its final queued case, Crystal EME Focused,
received six. At 450 s, the 11 remaining cases held 22 of 108 lanes. The
slowest case, Crystal HF Best, took 513.16 s including 315.87 s of receive
work. These are lease and timing observations from one concurrent test.
Changing launch order alone can remove little of that tail. Elastic lane
growth would also need to account for receiver scratch, worker stacks and
renderer ownership while the active case runs.
[Suite admission](../src/gui/matrix/test_suite_batch.hpp)

The log reports 4,148 s of next-slab phase preparation overlapped with
5,926 s of render/setup across cases, alongside 3,639 s of phase outside
render. Phase overlap measures work already hidden by rendering. In the
same-airtime IC-7100 Aurora Best-to-Worst comparison, render/setup grew
from 138.64 to 228.54 s while total phase grew from 165.06 to 166.46 s.
At 8 kHz the 55 Hz Gaussian declaration prepares 5.5 times as many fading
knots per slab as the 10 Hz declaration. A pinned Ryzen 5650U core ran the
production four-field knot code over 100.66 million IQ-equivalent samples.
Median knot preparation was 0.43 s at 10 Hz and 1.68 s at 55 Hz. These
isolated host times exclude oscillator phase, GPU transfers and reception.
The suite now reports the existing ray-knot, entropy and mapped-copy
timers along with submit/fence and GPU command time. Those sums can
overlap across adapters. GPU command timestamps cover device execution
between recorded commands.
[Host knot implementation](../src/channel_random_process.hpp) ·
[Vulkan timestamp queries](https://docs.vulkan.org/spec/latest/chapters/queries.html#queries-timestamps)

On GCC and Clang x86-64 builds with AVX2, batched fading forms 16 adjacent
knots at once and accumulates each in the original 53-tap order with
separate double-precision multiply and add. The portable four-knot code
and scalar tail still cover other hosts and short windows. In four paired 55 Hz measurements on a
pinned Ryzen 5650U core, median host preparation for 22,149,737 knots
across four fields fell from 0.799 to 0.658 CPU seconds (17.6%). All knot
bit patterns matched the original at 0.001, 10 and 55 Hz.
[Batched Gaussian FIR](../src/channel_random_process.hpp)

Bulk AES-CTR noise generation now reads a reusable 32 KiB zero block
instead of clearing and rereading the destination. It preserves the same
continuous AES stream and still uses fresh private entropy. On the same
processor, median time for 2 GiB in 1 MiB requests fell from 0.331 to
0.313 s. At 16 MiB per request, median time fell from 0.736 to 0.444 s,
with more timing variation. These are host-stage timings. The native test
compares the output across multiple chunks with a single EVP update.
[Noise generator](../src/background_noise.cpp) ·
[OpenSSL EVP updates](https://docs.openssl.org/3.0/man3/EVP_EncryptInit/)

Matched native replays recovered the expected addressed DATA and scored
physical quiet with zero gaps before and after both changes. The Crystal
HF Typical case used a 157 dB quote with −5.75 s of UTC mismatch. The
GPSDO Aurora Worst case used a 165 dB quote at the full reserve. Each
replay drew fresh background noise.

The 409,600-cell aggregate is the largest Auto rolling profile. Its
16-checkpoint merge bounds both the signed Q12 differences and prefix
storage. At the same merge factor, retaining a DATA word at twice the
cell count would grow the 1024-column prefix from about 200 to 400 MiB,
before tracking and ingest support. That exceeded the former fixed DSP
prefix limit. The current workspace allowance can admit larger buffers
when the geometry supports them. Changing merge granularity changes the
scored acquisition grid. The clean-to-Aurora loss difference also includes a 2.5× shorter
GPSDO DATA duration and a different projection geometry, as measured in
the previous review. The suite continues to run each selected case once
using its declared channel, scheduled DATA and one scored quiet slot.
[Hold catalogue](../include/datapump/matrix/modem.hpp) ·
[Rolling workspace](../src/matrix/long_power.hpp)

### Review of the 432.1-second HF suite

The supplied 52-case Automatic log recorded 52 addressed DATA passes and
physical quiet completion on three Vulkan renderer-capable devices. It
reported a 196.6 GiB DSP allowance, and all cases started by 16.76 s.
Requoting its 52 profiles with the logged worker counts and adapter counts
gives about 55.9 GiB in simultaneous DSP leases. The log does not contain
process peak RAM. Forty-two cases reached 409,600 cells, the top of the
Auto catalogue. The favourable IC-7100 group instead reached its 204,800-cell
carrier-envelope limit. The GPSDO None quote of 194.0 dB and Aurora Worst
quote of 178.9 dB compare different airtimes and receive apertures. The same
distinction applies to the 0.3 dB Crystal advantage over the standard-passband
CB profile on Aurora Worst.

The original worker allocation gave 40 lanes to the last queued case,
Crystal EME, and four to the critical Crystal None case. The latter completed
at 431.44 s, including 222.93 s of receiver work. Reapplying the revised
allocator to the same plans assigns seven lanes to each, gives the other
Crystal cases six or seven, and uses all 244 lanes at the same estimated
55.9 GiB peak. Two alternating local CPU pairs for the shorter 165 dB
Crystal None profile finished in 2.26–2.40 s with four lanes and 2.00–2.08 s
with seven. All four processed 76,191,649 samples and 148,800 rolling cells
and recovered the scheduled DATA and physical quiet without gaps. The full
concurrent wall-time effect is unmeasured.
[Suite scheduling and workspace](../src/gui/matrix/test_suite_batch.hpp)

Aggregate Vulkan counts cover 98.74% of rendered samples, 17.43% of rolling
cells and 2.00% of explicit energy evaluations. The renderer generated and
uploaded at least 10 TB of AES input and read back at least 5 TB of IQ, summed
across the whole suite. Multiple adapter timings overlap. Scorer counts
exclude CPU carrier corrections and conservative admission proofs. The closest
DATA score was 11.375 against 10.553, a detector statistic separate from the
3 dB planned reserve. One pass per case remains the functional regression
criterion.

Bulk Gaussian generation for CPU render lanes preserves the AES stream and
double-precision Gaussian conversion. On four pinned Ryzen 5650U CPU lanes,
three alternating matched 180 dB GPSDO HF Typical replay pairs recovered word
341 and physical quiet after 104,973,525 IQ samples and 205,024 rolling cells
in every run. They drew fresh noise with a fixed propagation seed and UTC
opening. The median paired reduction was 14.9% in render/setup time and 14.3%
in wall time, with a 5.2–28.9% wall-time reduction across pairs under varying
machine load. The timings characterize that CPU route and geometry.
[Bulk noise generation](../src/background_noise.cpp)

A bounded native prefix check used 419,438,592 bytes and exercised all 128
visits after the ring and its modulo-32-bit sums wrapped. It supplied known
projection increments at a sample origin above 32-bit range. Native tests
checked the explicit margin, UTC continuation and workspace admission.
[Rolling power](../src/matrix/long_power.hpp)

One complete explicit 819,200-cell replay used the GPSDO XO / shared-reference
None declaration at **−21.5 dB-Hz** and **−5.75 s** UTC mismatch. This is the
nominal C/N₀ for the 195.5 dB quote above. It recovered word 341 at UTC
address 877499034 and scored physical quiet at 879547034 with zero extra DATA
or input gaps. It reused the logged propagation seed `14447312080920598599`
and scheduled opening `1797118021632000000` Unix ns, with fresh background
noise. The native Automatic run on one full RTX PRO 6000 Blackwell Server
Edition took **467.26 s** for 26,844,857,564 IQ samples and 52,431,360 rolling
cells with the Vulkan build. Vulkan rendered 13,294,895,104 samples and
projected 1,605,776 rolling cells. Field delivery and full-suite throughput
remain unmeasured.

### Review of the 441.4-second HF suite

The next supplied run passed all 52 cases at the same planned losses and
waveform settings. It took 441.4 s compared with 432.1 s. All cases launched
by 16.84 s. Crystal cases received six or seven lanes and peak workspace
leases were 55.9 GiB of 196.7 GiB available. Crystal HF Best finished last
at 440.71 s, including 221.83 s of receiver work and 144.45 s of rendering
and setup. At 425 s the remaining cases held 47 of 244 worker lanes. This
counts reservations. The runs used different propagation seeds and UTC
openings, and several four-lane groups also took longer in the latest run.

Vulkan accounted for 97.90% of rendered samples, 15.84% of rolling cells
and 1.70% of explicit energy evaluations. The renderer reported 11.43 TiB
of mapped input and 4.52 TiB of mapped output summed across the run. The
per-adapter timing intervals can overlap. The reported byte counts describe
logical mapped-buffer accesses. Entropy staging now retains the
largest used buffer size and overwrites the exact prefix for each job. In
a pinned host test using the production AES generator, alternating 64
and 128 renderer blocks reduced median staging and fill time from 0.297
to 0.285 s per approximately 1 GiB with identical bytes. Nearly fixed block
sizes showed no reliable change. [Simulation renderer](../src/matrix/simulation.cpp)

The suite coalesces recurring full-report snapshots while publishing status
changes and completion promptly. A bounded native check with three
overlapping cases reduced progress-only snapshots from 17 to 5–6 over 1.8 s
and delivered every final result with leases released. The report shows
projection and carrier-search times as parts of receiver wall time.
[Suite reporting](../src/gui/matrix/test_suite_batch.hpp)

Automatic's adaptive carrier search now corrects eight adjacent paths while
their common input rows are in cache, when enough paths can feed every lane.
Each path adds its sections in the same order and uses the same admission
bound. The workspace charges up to 2 MiB extra per active correction lane for
a 32-tone profile. The original single-path correction remains available
when the extra scratch would exceed the workspace lease. In a pinned
Ryzen 5650U probe using 1,360 paths from the 175.2 dB Crystal HF Best
geometry with synthetic power rows and the production helper, median
correction and bound time fell from 6.32 to 3.04 s. Both power planes and
the bounds matched bit for bit.
The rolling prefix also uses the power-of-two checkpoint merge to preserve
exact signed rounding with a shift. In a synthetic prefix test using
32,768 batches, median time fell from 0.180 to 0.146 s with the same digest.
[Carrier correction](../src/matrix/carrier_correction.hpp) ·
[Rolling prefix](../src/matrix/long_power.hpp)

Two paired complete replays used the Crystal/Crystal HF Best declaration at
172 dB path loss (2 dB-Hz), with seven worker lanes and Vulkan on one full
RTX PRO 6000 Blackwell Server Edition. The baseline was `93a47b58`. Each arm
used propagation seed `11967022962338095543`, UTC opening `1797121110016000000`
Unix ns, −5.75 s clock mismatch and fresh cryptographic background noise.
One attempt lost its supervising connection and yielded no result. It was
repeated on the same instance with the same binaries and original baseline.
All four arms recovered DATA 341 at address 877500542, scored quiet at
877578878, and processed 2,569,261,961 IQ samples without gaps. Each covered
5,018,080 rolling cells and 124,956,562 exact or bounded carrier families.
The updated arms each exercised 54,405 grouped paths. The paired
baseline-to-updated receiver times were 30.34 to 28.37 s and 29.29 to 29.22 s.
Overall wall times were 70.36 to 70.83 s and 69.40 to 68.80 s. The pairs
establish execution and matching coverage on this geometry. They leave
end-to-end speedup and full-suite wall time unresolved. The final
small-bank and workspace-pressure guards were checked separately.
The native timing-sensitive assignment check failed during the first run
while other builds and probes were active. It passed in both serial runs,
including the final build with workspace fallback. All seven final native
checks and both packaged browser checks passed.

## Experimental address and receiver

Keys use the existing independent AES and Serpent roots. The 6.25 Hz UTC
continuation context starts with `datapump/matrix-fsk/address/utc/word/v4`.
Its opening uses `datapump/matrix-fsk/address/utc/opening/v5`. Compact UTC
profiles with exact calendars use `datapump/matrix-fsk/address/utc/grid/v7`
for every DATA word. The compact bucket fallback keeps
`datapump/matrix-fsk/address/utc/grid/v6`.
For terrestrial addressing, append the ASCII suffix `/channel/v1` to each
address prefix, including the two ordinal prefixes below. Follow it with a zero
separator, a purpose string and a second zero separator. The guarded profile
appends `/hf128-experimental-v1` to the purpose before the second separator.
The fields are the namespace and UTC address as separate unsigned 64-bit
values, an unsigned 32-bit grid interval in millihertz, the rounded signed
carrier in millihertz encoded modulo 2⁶⁴, the FEC channel field, an unsigned
32-bit item index, copies and cells per tone as separate unsigned 32-bit values,
then one byte each for hopping, position pool and waveform. The opening
context appends the unsigned 64-bit even-second index. The multibyte fields
are big-endian. The explicit ordinal format uses `datapump/matrix-fsk/address/v1`,
an ordinal in place of the UTC address, and ends after the item index.
The compact profiles use `datapump/matrix-fsk/address/profile/v2` for explicit
ordinals and retain all the geometry fields.

For satellite addressing, append `/satellite-channel/v1` to the same address
prefix and use the same separators and purpose string. The guarded suffix is
unchanged. Replace the terrestrial grid interval and rounded carrier fields
with a one-byte ASCII byte length followed by the full ASCII logical channel
name, such as `RS-44/console` or `RS-44/scheduled`. The FEC channel field
follows unchanged. Continue with the same item index and any applicable
geometry fields. This distinct domain makes current satellite schedules
incompatible with prior frequency-addressed satellite transmissions. The
terrestrial `/channel/v1` layouts remain unchanged.

The FEC channel field for the canonical strings `0` through `10` is one byte equal
to the preset number. Every other valid name uses a length byte (`0x80` OR
the ASCII byte count, giving `0x81` through `0x85`) followed by the exact
ASCII bytes. This field belongs to the local keystream derivation and adds
no transmitted bits.

Enabled [RF hopping](#matrix-rf-hopping) appends a mode byte (FCC 1, EU 2,
List 3) and a big-endian 32-bit dwell in milliseconds. The
`datapump/matrix-fsk/rf-hop/v1` domain also binds the ordered Shift values
as big-endian IEEE 754 binary64 Hz, canonicalizing zero. For lists of
201–512 entries, use `datapump/matrix-fsk/rf-hop/list-sha512/v1` and
append the SHA-512 digest of those same concatenated frequency bytes
instead of the raw list to keep the derivation context bounded. The RF sequence
uses Fisher–Yates permutations indexed by cycle, with rejection sampling
for unbiased draws. For shared dwells, `datapump/matrix-fsk/address/packed/v2`
and `datapump/matrix-fsk/address/utc/packed/v2` identify the two address
modes. The RF permutation uses the launch offset and the global dwell
number. Whitening, tone positions and phases remain word addressed.
Other profiles restart the permutations for each word. Placement
and phase use the derived hop key and the RF index at tone onset. An
individual retune never changes the nominal FDMA or FEC address.

Distinct contexts derive the whitening, label
matrix, mask, slot order, placement, phase and hop streams. Purpose strings
use the prefix `datapump/matrix-fsk/` and suffix `/v1` for `payload-whitening`,
`matrices`, `symbol-masks`, `symbol-order`, `placement`, `phase` and
`hop-shift`. The item is the zero-based tone for placement and phase, the
zero-based hop for hop-shift, and zero for the other streams.

The mask uses the low ten bits of two little-endian bytes from the
AES-256-CTR and Serpent-256-CTR confidentiality cascade at byte offset zero.
The payload is XORed with that mask. Schedule random numbers use the AES
DATA stream at byte offset zero in each child. A 32-bit draw reads four
consecutive bytes in big-endian order. For a bound `N`, reject values below
`(2^32 − N) mod N` before taking the result modulo `N`. The same draw rule
drives backwards Fisher–Yates permutations.

Each of the 32 label matrices draws eight low-ten-bit rows. The guarded
profile resamples a row until it adds an independent equation. The XOR of
the row parity and the corresponding mask bit sets each label bit. Nonhopped
order shuffles the complete repeated symbol sequence. Hopped order shuffles
each copy independently and adds a separately drawn shift in −6 through +6
bins to its two marks. Draw the per-tone placement map in increasing
position order before shuffling. Its pool covers all 352 positions for
ordinary HF, indices 6 through 345 for hopping, or indices 164 through 291
for guarded HF. The byte label selects a position modulo the pool size.
The low two bits of the first per-tone phase byte give the keyed quarter-turn.
The [native and Wasm vectors](../tests/test_matrix_wire_vectors.cpp)
cover positive and negative nominal shifts, GHz and Sub9 rounding, all
eleven FEC channel presets, custom names, equivalent tuning and hopping, with fixed keys,
epochs, ordinals and words. They check the word mask, selected tone positions,
symbols and phases, and fingerprint the complete keyed schedule and geometry.
The appraisal waveform uses research schedules with a different address.

The receiver evaluates all 1,024 candidate words for each admitted timing,
ordinal and carrier hypothesis. The initial lattice uses 20 ms timing steps
and 3.125 Hz carrier steps. Data-supported refinement adjusts the next
calendar prediction using a fixed lookahead. Per-tone energy and a dyadic
coherent-window ladder score independently. The energy branch includes a
three-bin spread alternative and has priority when it passes. It requires both
energy support above the noise reference and contrast against all 1,024 word
scores in the same hypothesis. The contrast check rejects the reproduced
unrelated-key signal that otherwise crossed the absolute energy cutoff through
leakage. Per-row noise normalization is reused only for identical sample apertures. Coherent sums
remove the keyed phase and the trial carrier progression. Hopped coherent
windows stay inside one hop. Long coherent windows on the coarse lattice
can lose weak signals even when a finer coherent search can recover them.

#### Checking blind DATA openings

During ordinary nonhopping UTC acquisition outside Sub9, a candidate from
energy scoring must also have enough support at its keyed tone placements.
The check uses the existing power rows and the carrier shifts used to score
the candidate. It compares the sum of the selected tone powers with the
conditional distribution obtained by choosing an independent position from
each measured row. The provisional ordinary energy cutoff remains the first
gate. Strong coincidences in only a few rows can reach a high codebook
contrast score while remaining plausible under the independent-placement
model. A flat row provides no placement evidence.

The conditional Chernoff cutoff charges the eligible timing, address, word,
frequency, affine, projection and restart choices. It targets an expected
maximum of one covered false opening per day, or one per 10,000 word
durations when that interval is longer. This is a bound under the model of
independent receive-key placements for a fixed capture and opening lattice.
The live rate for a fixed key and real background interference remains
unmeasured. The [coherent check](#coherent-only-openings-in-white-noise)
shares this budget on eligible one-cell words. Statistical decisions,
already aligned DATA, Sub9, hopping, Helper-aided and fine-phase searches
retain their own admission rules.

The receiver checks passing energy, trajectory and restart finalists from
the search. If the highest-scoring energy or trajectory candidate fails,
a bounded list of distinct addresses and words can supply another candidate.
It uses their retained powers, rebuilding the selected correction from
rolling checkpoints when needed.
The check can reject a nominee before a displayed Incoming row is created.
The Matrix Processing tab and native CLI report how many opening candidates
were checked and rejected and the elapsed verification work.
[Conditional placement and wrong-key models](../_ref/algorithms-matrixModem/fsk-presence-calibration.md#noise-reference-and-wrong-key-calibration) ·
[Chernoff bound under independence](https://cs229.stanford.edu/notes_archive/cs229-notes-all/hoeffding.pdf)

In a bounded two-worker CPU comparison at the documented 201.4 dB UHF
opening and propagation seed, the previous receiver admitted one
unrelated-key word. With opening verification, all 134 shortlisted
candidates were rejected. No DATA or closure was emitted.
The verification took 0.070 s of the 18.20 s receiver service for 203 s of
capture. The receiver continued searching blind after rejected candidates,
so the previous run's early false alignment changes the total workload.
Correct-key controls at nominal level and at the reserve point about 3 dB
lower both recovered their scheduled DATA and scored quiet, with the
original RF interruption. These comparisons used independent background
noise and establish outcomes for the tested captures.

In a separate 6.25 Hz one-copy overlap check, the receiver recovered the
wanted word at 0.25 amplitude with a 0.8-amplitude unrelated-key word
starting 0.64 s later, then scored quiet. The unrelated-key-only control
admitted no DATA. This overlap check used no added noise and did not
isolate the effect of retaining alternate finalists.

Four 62.5 Hz one-copy flat-channel UTC controls at 22 dB word E/N₀ each
recovered DATA and scored quiet after passing one placement check. In a
separate three-capture quiet comparison at 62.5 Hz, each receiver processed
54,336 energy hypotheses per capture and emitted zero DATA. None of the
quiet nominees reached the verification stage in those short captures.

The existing 64-tone fine-phase fixture also recovered the same wanted word
when replayed with seven ordinal addresses and a ±18.75 Hz search. It scored
25.54 against a coherent cutoff of 20 and 3.98 against an energy cutoff of
6.70. Conditioning on the measured complex tone projections gave negative
log tails of 24.71 with the quadratic bound and 35.69 with the best tested
directional bound. Both fell short of the wide search's day-scale log trial
charge of 38.83. The directional bound narrowly cleared the original
one-address, ±4.6875 Hz phase-only charge of 35.51.

The same winner's placement evidence was 7.33. Combining it with the
directional phase check under the independent key-domain model gave a
negative log tail of 39.23. It cleared the wide search's 10,000-word charge
of 39.00 when phase received the entire false-opening budget. Dividing the
budget equally between phase and other scoring raised the charge to 39.70
and excluded this weak word.

An ordinary coarse UTC replay with 64 tones and a ±18.75 Hz carrier search
also recovered the correct DATA and scored quiet at 16 and 18 dB word E/N₀.
The replay used payload 173, opening `1797235474` Unix seconds, zero injected
carrier and arrival error, and Gaussian fixture seed 1. Each of its two
onsets considered seven openings and two continuation addresses.
At 16 dB the coherent and competing energy scores were 22.57 against 20
and 3.69 against 6.70. Combined directional and placement evidence was
24.50 against a day-scale charge of 28.67 for that UTC grid, even with the full
opening budget assigned to phase. The 18 dB case cleared that bound with
45.18. The 18 dB replay's same-noise quiet control admitted no DATA under
the current rule. The combined calculation remains experimental.
The directional approach was therefore not adopted.
[Quadratic tail bound, Remark 2.3](https://www.cs.columbia.edu/~djhsu/papers/quadratic-ecp.pdf)

#### Coherent-only openings in white noise

The ordinary blind UTC receiver now checks coherent candidates that could
open a message when no energy candidate passed in their group. It retains
up to three distinct address/word finalists per group and affine trial.
The same check covers both the CPU and accelerator search after projection
confirmation. It applies to one-cell tones with at most 1/16 cell of
accumulated clock slip at the outer trial. This includes Acoustic and EME.
It does not change the transmitted bits, power, duration, public search
menu, tracking or physical quiet-slot rules.

For each finalist the receiver compares each keyed bin with the other
orthogonal bins in its row, keeping the measured phase. The phase test
can succeed even when the energy test fails. A smooth power limit reduces
the influence of isolated loud bins. Only a nonzero clock trial needs
fresh FFTs, to keep the samples disjoint and avoid interpolation-induced
noise correlations. The check charges every searched coherent window,
word, address, carrier, clock, drift and timing choice. On these profiles
the two families each receive half the opening allowance. This is a
white-Gaussian model for phase and an independent-placement model for
energy. Neither certifies a rate in live interference or authenticates the
sender. [Derivation and assumptions](../_ref/algorithms-matrixModem/fsk-presence-calibration.md#coherent-opening-verification)

In a [stratified calculation](../_appraisal/algorithms-matrixModem/coherent-openings/README.md)
with 108,000 paired draws per preset, estimated passing **full-window
nominees per day at the center carrier and zero clock trial** fell from
4.36 to 0.0247 for Acoustic and from 1.23 to 0.00784 for EME. These are
counts for one part of the search. An operator sees only the winners
after the receiver compares overlapping trials and enters tracking.
The old cutoff alone admitted a conditioned Acoustic noise candidate
scoring 20.42 against 20. The new check rejected it. The 16 dB UTC
control above retained payload 173 and physical completion. Separate
18 dB controls passed with a 26 dB stronger stationary tone and with
each sign of 100 ppm clock error at a half-bin carrier offset.
There is a sensitivity cost near threshold. In 512 matched draws at
16 dB, correct full-window nominations fell from 471 to 413 for Acoustic
and from 485 to 430 for EME. At 18 and 20 dB each retained 512/512.
These counts exclude the independent energy fallback.
Run `build/dev/test_matrix_simulation --coherent-openings` for these
[native controls](../tests/test_matrix_simulation.cpp).

The 20-minute False Admissions pilot found actual wrong-key openings on
both EME GPSDO presets with spread set to None and 53.76 dB-Hz C/N₀.
The OCXO case admitted word 667 at +1,122.620 s with a coherent score of
20.521. The hobbyist XO case admitted word 390 at +538.876 s with a score
of 20.835. The initial cutoff was 20 in each case. The latter capture had
no added impulses. A strong unrelated FSK waveform falls outside the
white-noise model above. The log identifies the winning branch but does
not record the second check's tail value. The propagation seed alone
cannot reproduce the temporary wrong key or thermal noise. These are
individual failures, insufficient to estimate a rate.

#### Coherent openings under strong unrelated transmissions

A later 34-case report had 32 passes. Noise alone passed on all presets.
Wrong-key EME GPSDO hobbyist XO admitted word 6 at +509.582 s (20.268
against 20). Acoustic admitted word 422 at +2.462 s (20.388 against 20).
Both used 32 tones at 62.5 Hz with one cell per tone. Their fresh keys
and noise were unavailable for an exact replay.

For the same blind UTC openings, a coherent finalist that clears the
white-noise check now has to fit the keyed positions and phases when
strong peaks recur. The receiver compares the selected projection
with all allowed positions and quarter turns on each measured row.
It combines two readings of the word, one retaining bounded peaks
and one ignoring very loud bins. The latter preserves weak signals
overlapping a stronger transmission. The extra decision applies if at
least one eighth of the tone rows contain a bin above 32 times the
robust power estimate. It also applies on grids with at least 32 positions
if the strongest eighth of bins carry more than 70% of the total raw
power in at least three quarters of the rows. This catches power split
across a tone transition. Both triggers are heuristics. The search still
tries the other retained finalists on rejection. No new on-air data,
lookahead, thresholds on the primary scores or extra suite passes are
required. [Conditional calculation and limits](../_ref/algorithms-matrixModem/fsk-presence-calibration.md#conditional-check-under-strong-interference)

The second trigger addresses three later wrong-key openings from EME
GPSDO OCXO and hobbyist XO with spread None. All cleared the white-noise
check but had only 2, 3 and 0 strong rows. Accounting for the 370 ms
arrival delay, the scheduled transmissions covered the three receive
windows, which started about 5/8, 5/8 and 1/2 of a tone into a source
symbol. Seeds reconstruct burst timing. The ephemeral keys and noise
cannot be reconstructed. A failure-only log supplies no denominator for
an admission rate.

The [regression fixtures](../tests/test_matrix_simulation.cpp) use
unrelated tone positions with deliberately aligned leakage phases.
At those two timing offsets, the previous code accepted three examples
as word 173. The revised receiver rejected them. A broader two-peak
trigger discarded too many weak wanted words under asynchronous overlap
and was dropped. The [paired sensitivity controls](../_appraisal/algorithms-matrixModem/coherent-openings/README.md#asynchronous-overlap)
found no additional lost winners with the retained rule. They do not
establish reliable reception under arbitrary overlap.

For a short check of the common search path, a Ryzen 5 PRO 5650U with
six CPU lanes searched 12.126 s of EME GPSDO OCXO wrong-key input per
run. In original/revised/revised/original order, wall times were 5.93,
6.28, 6.23 and 6.29 s with fresh keys and noise. No candidate reached
verification in those runs. They check ordinary search cost only. For
a finalist, the added work uses the measured bins and their existing
partition, with no additional FFT or search workspace.

* A [controlled leakage fixture](../tests/test_matrix_simulation.cpp)
  uses an unrelated schedule's positions and deliberately aligns its
  quarter turns at a quarter-bin carrier offset. The earlier receiver
  admitted word 173 with a score of 20.596. The new check rejects it.
  This constructed case tests the mechanism, not its frequency.
* With unmodified keys, a 20 dB stronger overlapping word and four
  of 32 wanted tones erased at 18 dB nominal word E/N₀, using bounded
  peaks alone lost the wanted word. The combined check recovered it
  and physical quiet closure. It also recovered the 20 dB word with
  eight tones erased. After four erased tones and a half-turn phase
  reset, the 20 dB word passed using two 16-tone windows. The
  [paired projection checks](../_appraisal/algorithms-matrixModem/coherent-openings/README.md#overlap-check)
  show a remaining sensitivity cost near threshold under overlap.
* A fresh zLab regression ran the Acoustic and EME GPSDO hobbyist XO
  False Admissions buttons once each, using Automatic and spread None.
  All four cases passed. Acoustic scored 1,200.222 s per case, including
  885 in-band wrong-key words in its transmission case, in 57.1 s wall.
  EME scored 1,200.094 s per case, including 864 such words, in 57.8 s
  wall. The EME placement check rejected one of one eligible finalists.
  Neither wrong-key case had added impulses. The noise cases had four
  and 60 respectively. This was a pair of concurrent cases per preset,
  on an EPYC 9535 with a 54.4-core quota, 108 lanes, 351.1 GiB memory
  limit and two RTX PRO 6000 Blackwell Server Edition GPUs (97,887 MiB
  each, MIG disabled, driver 595.112.07). Both adapters reported Vulkan
  scoring work. These runs exercise the two affected buttons and do
  not establish a long-term admission rate.

Two preliminary CPU-only wrong-key checks on the Ryzen 5 PRO 5650U
shared the host with builds and tests, using five lanes per case and
the earlier bounded-only check. They reached 867.934 s (Acoustic) and
863.966 s (EME) without an admission. Both failed for incomplete
exposure at the 15-minute limit. Neither measures isolated throughput
or qualifies the final receiver.

#### Measuring false openings on Console presets

Use the native simulator with the [Console declarations](../src/gui/matrix/controller.cpp),
converting TX power to dBm. For example, this tests Acoustic.

```sh
build/dev/matrix_simulation --link-auto --waveform auto --tx-dbm 30 \
  --path-loss-db 4.21 --noise-dbm-hz -73.5 --extra-margin-db 60 \
  --oscillator crystal --rf-oscillator crystal --spread-preset none \
  --shift 0 --carrier auto --oscillator-environment auto --quiet-slots 1 \
  --quiet --quiet-listen-seconds 60 --compute cpu --workers 2 --no-detector
```

`--quiet-listen-seconds` feeds a continuous stream of fresh Gaussian IQ
through one receiver. The requested interval follows one word plus both
acquisition guards. The reported exposure excludes this fill and the
unscored tail. Each first DATA counts once until physical completion,
with separate counts by admitting branch. A gap, exhausted search, zero
scored span or any opening fails the check. The interval can be up to
seven days of simulated input. This developer probe leaves the GUI Test
Suites at one replay per case.

These historical two-worker CPU replays used the then-current Console
plans, including the VHF and UHF rolling references. On a Ryzen 5 PRO
5650U they each produced **zero
openings and zero input gaps**. Times are scored onset spans in seconds.
Scores are raw detector maxima before the finalist checks.

| Console setting | Requested s | Scored s | Energy peak / cutoff | Coherent peak / cutoff |
| --- | ---: | ---: | ---: | ---: |
| Acoustic | 60 | 60.00 | 5.48 / 8.50 | 17.37 / 20 |
| EME | 60 | 59.96 | 5.81 / 8.50 | 16.92 / 20 |
| Sub9 | 12800 | 12796.88 | 3.40 / 8.50 | — |
| HF | 196.608 | 196.61 | 3.87 / 9.33 | — |
| VHF | 131.072 | 129.02 | 4.40 / 9.33 | — |
| UHF | 98.304 | 97.28 | 4.30 / 9.26 | — |
| Startup | 15728.64 | 15728.64 | 4.08 / 9.55 | — |

No quiet finalist crossed the ordinary trigger in this screen. To stress
the second check, three-second runs lowered only the coherent trigger to
9. It rejected all 279 Acoustic and 414 EME finalists in 0.009 and
0.145 s of verification time respectively. Both of these presets also recovered
one wanted transmission and admitted no DATA on a separate unrelated-key
transmission at nominal level (payload 173, propagation seed 32531).
The two checks used independent background noise. These short replays
cannot establish a daily false-opening rate. Compare exposure and counts
per preset, without pooling different searches or treating adjacent
trials as independent.

The [audio fixture](../tests/test_matrix_audio.cpp) also tests the
production capture path with dated 48 kHz real PCM. It mixes and filters
to 4 kHz before interpolating to 32 kHz for Acoustic or 16 kHz for EME.
At the relaxed trigger of 9, white Gaussian PCM and a separate colored
stream with impulses each produced 87 rejected Acoustic nominees over
0.926 s and 126 rejected EME nominees over 0.892 s. There were no openings
or input gaps. The colored fixture adds half the previous innovation and
a 40-standard-deviation impulse every 19,313 samples. Reproduce with
`build/dev/test_matrix_audio --quiet-presets`. Physical devices and
long-term rates under live interference remain unqualified.

#### Optional fine phase and covariance searches

The optional simulation and command-line **Fine phase acquire** searches
integer sample apertures, sub-sample signed phase slopes, and residual carrier
at half a cycle across the block or finer. It covers every word in the local
start and carrier bank. It requires
one-cell tones and an explicit blind start window. It uses the nearest FFT
bin across the configured carrier radius and bounds retained score tiles.
The sub-sample phase correction leaves the integer window edges in place.
At half-bin residual, the reused single-cell bin projection can
lose up to about 0.92 dB from rectangular-aperture mismatch.

Optional clock and drift settings test zero and the two declared signed
values for each dimension. The clock trial resamples observed IQ with the
shared bandlimited interpolator. The drift trial removes a quadratic phase
term. These settings are discrete hypotheses. A declared diffuse covariance
adds an independent bounded eight-lag score for two equal-power Gaussian
rays. A strong unrelated-key replay under the channel-aware schedule scored
10.50 against 10 even after per-mark clipping and the codebook contrast guard.
For blind, nonhopping covariance openings with strong tones in at least
one eighth of rows (normalized bin power above 32), the receiver now checks
the keyed power placement of up to three distinct finalists. Weak captures
retain the covariance test without this additional power requirement.
An optional wider triangular energy aperture runs alongside single-bin and
coherent scoring. These branches use provisional cutoffs for the selected
search geometry.

### Native search strategies and dispatch

The receiver starts with CPU work and learns from bounded timing history for
comparable work shapes. Timings include host preparation and finishing work,
transfers and device completion. Eligible fine-phase batches can split
disjoint trials between the CPU and CUDA. A processor that takes longer alone
can still finish a useful shard while the other processor works.

#### Coarse scoring rounds

Coarse scoring of one projection tile is one round, shared by the host lanes
and every open Vulkan adapter. A round holds the narrow-row energy job, the
wide-row energy job and the coherent job. Each job is a queue of units. A
unit is one run of up to 32 hypotheses that differ only in timing shift. The
CPU scores a run in one pass over its tones, and its results are bit-identical
to scoring each hypothesis alone. When too few whole runs can occupy the
available host lanes, Matrix compares their service time with smaller runs
of the same hypotheses. When no scoring adapter is open, the round caps
active lanes at its runnable units. With devices, lanes can also run audits
and prepare apertures for the next round.

The round assigns nothing ahead of the work. One host lane per adapter
coordinates that device. Inside one device session per job, it claims
dispatch tiles from the front of a queue. The other lanes take single units
from the back. The two meet wherever their actual speeds put them. No
processor holds a share that another could have finished sooner, and a device
that slows during a round costs at most the tile it holds. Every round
therefore rebalances between the CPU and the GPUs, among adapters, and between
the energy and coherent strategies. Each device first takes the job where its
measured advantage over a host lane is largest, and the host lanes take the
jobs in the opposite order. With few host lanes a fast device ends up with
the coherent job and most of the energy jobs. With many lanes it keeps most of
the coherent job and the lanes keep the energy jobs.

A shared scoring job leaves an adapter busy with another receiver and lets
its host lanes continue. The skipped session supplies no device timing or
audit evidence. If a required device fails after its peers leave the queue,
the last coordinator retries unfinished ranges on an eligible survivor.
CPU audits count only samples of committed device scores. Results withdrawn
by an audit are rescored and reported as host work.

A device sizes each tile so that it and the other processors would finish
together. Its cost model has a dispatch cost and a cost per unit, fitted from
the tiles after a session's first. The first tile also carries the session's
uploads, kept as a separate overhead. That overhead is the smallest of the
last three sessions, so one stalled start does not change it and a lasting
increase is adopted after three. A device joins a job only when its share
would save more host lane time than its coordinating lane spends waiting.

The equal-finish share treats the host's remaining work as divisible among
its lanes. Units are not divisible. A unit left to the host takes one
host-unit time however many lanes are free, so near the end of a job the
share is too small. A device therefore also takes every unit that it would
finish within one host-unit time, and its tile is the larger of the two
shares. The host lanes follow the same rule from their side. A lane does
not begin a unit of a job while a device in session on that job is expected
to finish everything left in it sooner than the lane would finish that one
unit. The lane waits for the device's next claim and takes units again if
the device then leaves some. The test counts the device's remaining work
twice. A round cannot end before the tile in flight returns, so waiting on
a device that turns out late costs at most that remaining work, and the
lane waits only where the expected saving is at least as large. Where the
device then declines the units after all, the wait cost one host-unit
time. Lanes still take units at the start of a round, before any session
has published when its tile is due.

A Vulkan energy tile returns a maximum, moments and a candidate summary for
each hypothesis, and the coordinating lane then resolves the candidates in
the host's addition order. That host work overlaps the device's next run.
The lane reads a tile back, checks its summaries, submits the next tile and
only then resolves the one it read. A claimed range also runs in up to four
pieces, so that most of its own host work overlaps as well. The number of
pieces is the square root of the overlapping time over the time one
submission takes beyond the device's run. All three are measured on that
adapter, and a range stays whole while one is unmeasured or the device
reports no timestamps. The host work on a session's last piece has nothing
to overlap. The round measures that ending per unit, as the middle of the
last three sessions, and adds it to the cost of a unit wherever it sizes a
tile, ranks a job or decides whether a session repays. The round counts a
range as scored one claim later, or when its session ends well.

Another device in session counts as the host lanes that would score the
remaining work in the time that device needs for it. That work is the rest
of its present job and the jobs it has not yet opened, each at the device's
own rate for that job. Its rate on the job it happens to be in is not used
for the others. A device that scores coherent units a hundred times faster
than a lane, and energy units ten times faster, is not a hundred lanes of
energy work. Among jobs it gains the same on, a device opens one that no
other device is in, so each device opens fewer jobs and pays for fewer
uploads.

A device whose tiles keep to their estimates takes its whole equal-finish
share in one tile. The round tracks the fraction by which each device's
tiles outlast their estimates. A late tile holds units that the host lanes
could have scored. Where that loss exceeds the cost of one more dispatch,
the device takes 0.8 of its share and decides the remainder when the tile
returns. A device with a costly dispatch, or one that carries most of a
round, therefore pays for one dispatch per session.

A device and job without a cost model are measured in tiles of 4, 4 and 16
units. Later tiles grow up to fourfold while each one repays its lane. A
measuring tile never exceeds what would fit in the round if all of the last
tile's time had been a cost of its units. A device that does not repay is
left out and measured again after 4 rounds. That interval doubles up to 64
rounds while measurements keep confirming the result. A measurement expected
to take over half of the round waits until it fits in 2% of the time since
the device's last session. The fit keeps both costs non-negative. Time that
does not grow with tile size therefore counts as dispatch cost, which a
larger tile repays. A new measurement outweighs older history, and three
tiles in succession that surprise in the same direction replace it: all
past twice their estimate, or all below half. A stalled tile, a tile that
a pause lengthened and an ordinary tile that the inflated estimate then
makes look quick are three surprises and no changed device. Until then a
fit of at least five tiles counts a tile that ran past twice its estimate
as twice. One stalled tile, counted whole, would outweigh every tile on
record and leave the device out until it is measured again.

Tiles of one size cannot separate the dispatch cost from the cost of a
unit. A record that has never held two sizes, and whose typical tile is
below 16 units, therefore decides nothing. Sizing by it would keep every
later tile at the same small size and confirm it. The device is measured
again, and its first timed tile is at least 16 units and at least four
times the typical one. A record that has separated the two costs keeps its
dispatch cost when later tiles are of one size again, and those tiles move
the cost of a unit.

Tile timing cannot show a device that slows the host lanes through shared
memory traffic, a power limit or its own coordinating lane. Each work shape
therefore starts with one host-only round. The receiver repeats that round
every 16 to 128 rounds while devices score less than half of the work. The
baseline is kept as processor time for a unit. Lanes that outnumber the
processors take turns, so a round with fewer lanes, as during device setup,
measures the same baseline. A required device-only job can run in a
calibration round while another scoring kind measures its host baseline.
A shorter row table can start with host costs measured on a compatible
wider table where devices handled at least half the work. Local calibration
replaces the estimates, and the shorter table fits its own device costs.
A device whose shared rounds run slower than the host baseline is tried only at
its measurement interval, one such device per round. Shared rounds are
averaged by their time over the rounds on record, up to 16. An average of
speed ratios would let several quick rounds hide one that stalled for longer
than they saved. The comparison charges time through host confirmation of
device scores and committing projected lookahead. Tile timings still size
device claims, and host unit timings still measure ordinary scoring. The
chooser learns whole-round gain and standing-aside from valid, retained scores.
A device therefore leaves normal sharing once a stall has
cost more than its rounds on record saved, and the trials needed to resume
grow with the stall's length. A stall that the record has already repaid
changes nothing, and neither do stalls that keep costing less than the
rounds between them return. Two rounds in a row that each ran slower than
the host alone are a changed device and count as much as the whole record,
so a device that has turned slower than the host is left at its second such
round. A trial counts the same way. A trial that itself loses to the host
doubles the interval. A trial that gains while the average is still below
one keeps it, so a few trials repay one stall. A fall below one within twice
the interval of rounds since the last losing round also doubles it, and as
many good rounds in a row halve it. A device whose stalls outweigh its
rounds is tried less and less often.

A pause of the host is not a device's stall. A processor time quota stops
the lanes that were spending it, and a suspended process stops all of them.
A scoring lane finishes a unit or an audit every moment, and lanes that only
share too few processors finish them in turn. A stretch in which lanes were
scoring and none finished anything, longer than a millisecond plus four
times the longest unit, is therefore taken as a pause. A lane that only
waits spends no processor time, so a quota does not stop it. One host lane
and each coordinating lane that has turned to host work wait in steps of
half a millisecond. Those waits count only while no lane scores, where they
still show a suspended process. Pauses are left out of the device's tile timings and of
the comparison with the host-only baseline. Nothing is judged before the
host's unit costs are known. Nothing is judged either where no processor is
left for a host lane while every coordinating lane is busy, because silence
among the host lanes could then be a device's own preparation.

A quota can also stop the process where only a device's coordinating lane
was at work, and no host lane shows that. On Linux the receiver reads the
kernel's count of such stops before and after each round. It is the
`nr_throttled` field of every control group whose CPU quota applies. A
round during which the count moved judges no device. At most three shared
rounds in a row are left out in this way, so a host that is stopped in
every round still judges every fourth. A tile that ran past twice its
estimate while the count moved is not timed either: it adds nothing to the
device's tile costs, its lateness or its session overhead. The kernel adds
to the count when a period ends, so the count has moved by the time such a
tile returns. Other systems report no count, and only the measured pauses
are left out there. The standing-aside share is
the one decision that counts stopped rounds whole, as described below.

The default software worker count stays at twice the hardware threads, so a
device's coordinating lane shares its processors with the scoring lanes.
While a device session runs, a share of the host lanes stands aside for it.
The share starts where the lanes still running, with one coordinating lane
per device, number the processors that can run at the same instant within
the visible affinity. A coordinating lane that drives a fast device returns
far more units per processor second than a scoring lane. A processor time
quota is not counted in that start. It stops all lanes together and delays
no lane more than another, and lanes that burst inside an unused quota
finish a round sooner. The share starts again when the number of open
devices changes. From there it moves in eighths of the host lanes by
measurement. The receiver compares blocks of four rounds by their
gain over the host-only baseline. It adopts a share whose median is more
than 5% better and ends a trial at the first round 20% below the held
median. The interval between trials starts at 8 rounds and doubles up to
128 after each rejection. Projection that idle
lanes finish for the next group is credited to the round, so a share cannot
win by postponing that work. A round that the host scores alone for its
baseline is no part of a comparison. Rounds without a device session and
every other stage use all lanes.

Waking a lane must not cost more with more lanes. Every lane of a round,
and every lane of the worker pool behind projection and scoring, waits at
a place of its own with its own lock. A wake-up of many lanes spreads as a
tree: the waker wakes four lanes, each of those four more, and a lane that
is not waiting is passed over by whoever reached it. The pool's wake-up
stops where every job of the section is already claimed. A host lane with
nothing left to take leaves its round at once. It stays only while a
coordinating lane could still bring it work, which is an audit of a
claimed tile or a range that a failed session returns. One lane stays
while a device works, for the half-millisecond waits that show a pause.
The other waiting lanes sleep until they are woken, with 20 ms as the
bound on a wake-up that went missing.

A processor time quota changes what that comparison can see. Fewer running
lanes spend a quota more slowly, and the rounds that a spent quota stops are
the ones left out of the gain. Where a stop has fallen in a shared round
lately, the receiver therefore compares shares by whole rounds, stops
included. It runs 16 rounds at the held share, 32 at the other share and 16
at the held share again. It adopts the other share when the host-only time
over the whole round time is more than 5% better in its 32 rounds than in
the 32 around them. Rounds on both sides cancel a steady change in the
devices' own part, such as their first rounds after setup. A share that is
20% behind the 16 rounds before it at a quarter of its length is given up
there, and so is one that is 5% behind at half. Two judged rounds in a row
that each fall 20% below the held median also end it. One such round does
not, because a comparison of 32 rounds meets one in 30% to 77% of cases at
the rates measured on the quota host. A comparison
by whole rounds that changes nothing waits at least 64 rounds for the next.
One stop keeps this comparison in use for about 180 rounds, and a stop
inside a four-round comparison begins it again as the longer one. Hosts
without stops keep the four-round comparison.

When a device first scores a kind of work, 16 units are also scored by the
CPU reference. Each later session has one such unit. The receiver compares
them after the round, before it uses any device result. After a
disagreement it rescores that device's units for the job on the CPU and stops
using the device for that kind of scoring. The receipts `scoring_audits`,
`scoring_audit_failures`, `scoring_audit_energy_difference` and
`scoring_audit_coherent_difference` report the counts and the largest
differences seen. The guards are 0.05 on keyed energy contrast and 0.25 on
coherent score. A session that fails on a device returns its last two
ranges to their queue for another device or the host lanes, because the
host work on the earlier one may be unfinished. That device rests for 16
rounds, doubling up to 1,024. The CPU confirms coherent trials near the
admission cutoff or where rounding may conceal an admitting rung with
sufficient physical support. The device flags these hypotheses before the
host chooses a result. Audit CPU time is charged to its scoring stage,
while withdrawn results contribute only host units to completed coverage.
Transfer diagnostics still include bytes moved by the device.

A forced device route removes the host lanes from that job, and a failure
there is reported. Automatic requests Vulkan setup at once for a broad ready
search with backlog, and otherwise after 0.15 s of host scoring. Setup runs
in the background, and a search that requested it waits for it to settle
before the search is destroyed. With twice as many lanes as processors,
setup would get half a processor while the host alone scores every round.
The lanes that score therefore leave it one processor of those within
affinity and quota, for at most two seconds per requested adapter. After
that one lane stays back, as it does throughout on a host with spare
processors. Lanes that would wait for a device tile
project apertures for the next group. The design and its sources are in the
[rebalancing notes](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#claimed-rounds-instead-of-planned-splits).
Measured service, the remaining idle GPU time and the conditions that would
change these choices are in the
[Blackwell results](#coarse-scoring-rounds-on-blackwell).

Vulkan scoring can open up to four physical adapters with distinct UUIDs.
The initial candidate order favors discrete adapters and then local memory
capacity. Each adapter has its own coordinating lane, sessions and cost
models, and claims work in the same way. Results are consumed in public
hypothesis order. `--vulkan-adapters N` limits the native simulator's Vulkan
pools to one through four adapters per stage. Per-UUID receipts attribute
completed work, while the Console utilization indicator follows one active
device.

Cold Vulkan and CUDA FFT setup wait until recurring CPU projection has spent
0.35 s or 0.10 s respectively and at least 128 apertures are ready. The
setup budget accrues during backlog as well as ordinary reception. These
are scheduling heuristics based on the observed startup costs. Forced device
routes initialize immediately. A projection route that is not the best for
a shape of ready work is tried again when the receiver is not behind. The
visits between two trials are what keeps a trial's extra cost at 2% of the
best route's time: a route measured at fifty times the best is tried
again after 2,450 visits, and never sooner than after 24. A route's first
measurement may have held its setup, so it says what a second trial could
cost and not how the route compares. The second trial waits until the best
route has taken as long as the first trial did, and the shorter of the two
measurements is kept. Trying sooner could cost many times what the wait
can. Shapes of one kind of work that differ in their rows share a route's
costs, one for the call and one for each row. A route's time in another
such shape therefore says what a trial in a new one would cost at least,
in proportion where the new shape has fewer rows. Where that is above the
best route already measured in the new shape, the route's first trial
there waits: as a repeat trial where the other time is settled, and as a
second trial where it is a single measurement. A measured split can run disjoint CPU and
GPU FFT rows within one staging-fit assignment. Vulkan compares solo adapters
and splits of whole VkFFT row batches across physical adapters, within the
current coordinator and workspace budgets. It takes more measurements before
opening another adapter for a shape that can use only one queue. A split
preserves the number of padded device batches. The measured cost covers the
ready CPU rows, accelerator staging and the join before scoring. Separate
receipts record the combined assignment and each device's portion. Automatic
can rebuild a failed projection from the original input.
Solo measurements can refresh a previously winning split when the receiver
catches up. On CPU held tones, a bounded worker-local ring can reuse
normalized apertures among starts spaced one cell apart. The scheduler
measures reuse against projecting each row independently. Aggregate ring
workspace is capped at 8 MiB.

Calendar tracking and receipt commit stay ordered on the host. Idle CPU lanes
can project already received apertures for later work during a shared
scoring round. During sustained CPU scoring, Automatic can measure
whether a Vulkan FFT prepares those apertures in parallel. The planner covers
acquisition and aligned windows, including held cells and hopping when a
compatible processor assignment is available. It caches at most 128 raw FFT
rows by absolute input sample coordinate, before normalization. Future work
uses the received prefix and the current acquisition bound. It joins before
input or calendar state changes. An input gap retires the cache. The live
audio queue may coalesce already queued contiguous
packets up to one 16,384-sample push chunk, while preserving a discontinuity at
the front of the next chunk. Default software worker capacity remains twice
the effective logical CPU count.

Coarse search can submit two ready groups together in configured timing,
each with its own public ordinal. Blind acquisition can combine up to four
groups for eligible held tones and fractional FHSS dwells. It waits for
no extra input. Each onset retains its own legal addresses within the
shared menu. The receiver commits in chronological order and discards all
later guesses as soon as DATA establishes the calendar. Approximate quiet
results require the bounded DFT certificate for every group. Helper,
covariance and fine-phase searches use one group at a time. CUDA FFT and
matrix DFT retain one device per receiver.

During packed FHSS acquisition, neighboring dwell phases often place most
tones at identical sample offsets. For each clock trial, the CPU visits
phases in physical slot order and keeps the normalized FFT rows whose
start and offset are unchanged. It scores each keyed schedule separately
and resolves ties in the original phase order. A change of clock trial or
a failed device projection requires fresh rows. With explicit clock
guidance, acquisition keeps the UTC uncertainty window of each individual
group. Opposite drift trials retain their existing interpolation reuse.
On AVX2 hosts, four candidate words can accumulate power in parallel,
preserving tone order and each actual RF boundary. `--serial-groups`
provides a single-group, independent-phase comparison.

| Stage | Native strategies | Scope |
| --- | --- | --- |
| Aperture projection | CPU FFT, CPU sliding recurrence, batched Vulkan FFT, CUDA cuFFT, disjoint CPU and device FFT, compensated and bounded CUDA matrix DFT | Sliding reseeds from a full FFT on each eligible one-sample fine-phase tile. Exact held-cell projections on the same grid can share normalized CPU FFTs. Automatic keeps affine interpolation and FFTs together on the CPU where device staging slowed service. The compensated FP16 route remains explicit. The bounded INT8 route can compare against exact routes for eligible warm one-cell groups. It accepts certified negative results and replays other results using the reference FFT and complete scoring pipeline. See the [conditioning and decision bounds](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#conditioning-a-tensor-core-projection). |
| Coarse energy | CPU FP32 gather with AVX2 and scalar routes, scored in exact shift runs; Vulkan FP32 gather; both within one shared round | Vulkan shares strided projection rows and keyed maps across hypotheses. Position and quarter-turn phase are packed into one resident map bank, reused only while its map-bank identity and spans match. Each hypothesis returns a 20-byte maximum, moments and candidate summary. The host resolves candidates in the original FP32 addition and tie order, while the device runs its next tile. |
| Coarse coherent search | CPU direct sums in exact shift runs and Vulkan direct sums, sharing one round with the energy jobs | Nonhopping schedules of up to 2,048 tones use dyadic sums. With independent two-tone hops each scorer sums coherent pairs, then adds power across hops, including any final singleton at its actual exposure. Schedules joining groups on the same RF use the host coherent scorer. Explicit Vulkan coherent scoring requires supported geometry. Energy and coherent Vulkan scoring share packed position-and-phase maps. Large ordinal menus are split into banks of complete schedules that share the projection grid. |
| Fine-phase coherent search | CPU direct and shared keyed gathers, optional CUDA FP16 operands with FP32 matrix accumulation | CUDA batches compatible residuals within the same timing, ordinal and nearest FFT bin. Pair-only GEMM forms adjacent-tone sums, then a bounded device epilogue reconstructs the dyadic windows, including the final partial exposure. It requires a nonhopping schedule of up to 128 tones and at least eight residual trials per arrival. The CUDA pool can split complete arrival groups across devices when a batch has enough groups. CPU scoring covers other trials, including short residual groups. |

The affine clock interpolator keeps a double-precision resampled bank capped at
16 MiB for matching source and calendar geometry. Opposite drift trials can
reuse those samples while applying their distinct phase progression. Coherent
acceleration retains all 1,024 word scores within a trial and the dyadic window
normalization. A CUDA build with a CUDA C++ compiler builds the stacked FP16
matrices on the device and reduces the FP32 products to normalized maxima
before readback. Near the coherent admission cutoff and above it, the CPU
checks the trial with the reference scorer. Automatic comparisons check
agreement before preferring a device route. The first successful batch on
each CUDA adapter also receives a CPU comparison. These guards do not establish
rare-event false-admission or near-threshold recovery rates; matched capture
trials across the supported profiles are still required.

Live audio uses the automatic projection, energy and coarse coherent routes.
Fine-phase search retains its explicit one-cell and bounded arrival-window
configuration. The Console's ordinary live link plan uses coarse acquisition.
Fine search changes the number and spacing of searched timing hypotheses, so
deployment there requires its own sensitivity and backlog measurements.

Automatic mode completes a failed device assignment through the CPU and
reports the fallback. A required accelerator failure is reported instead.
The configured calendar, word space, physical quiet observations and ordered
completion rules apply to every route. The thread budget and device workspace
limits also apply during exploration.

The late-start regression covers broadband score saturation, capture
partitioning and a later sample gap. The simulator uses a bounded
bandlimited fractional-delay kernel. At a half-sample delay, linear
interpolation would have lost approximately 6.5 dB at the grid edge,
confounding any weak-link comparison. A two-ray diffuse simulation uses two
independent gain processes scaled to preserve mean link power. These
corrections apply to the simulation and do not establish physical channel
representativeness.

## Evidence and limits

The [live duplex fixture](../tests/test_gui_matrix_duplex.cpp) uses the native
Matrix controller, waveform and receiver with substitute audio endpoints.
It decodes a peer's `t` over timestamped noisy input while playback of a
local `e` is open. It also checks independent input and output failures,
cancellation, clearing history, mode changes and closing both streams.
This checks concurrent operation in software. Device timing, acoustic
isolation and simultaneous radio operation still depend on the installation.

The [native and WebAssembly wire vectors](../tests/test_matrix_wire_vectors.cpp)
cover separate text and file framing. On both builds, incremental XZ compression
matched a single uninterrupted call byte for byte for a 4 MiB incompressible
source and eight copies of a 32,771-byte pattern. The GUI scheduling steps
added zero DATA words in those checks. The
[GUI Matrix tests](../tests/test_gui_matrix.cpp) cover long text, binary
and nested archive replay, corruption, explicit saving, display filtering
and key-change revocation. XZ checks the file contents. Changes to the
filename or text, including truncation at a valid dictionary boundary, can
go undetected. These checks do not establish delivery on a physical link.

On 15 December 2026, the shared-dwell calendar passed all seven native
Matrix checks on a Ryzen 5 PRO 5650U. The subsequent longest-word drift
correction passed the native wire vectors and focused FHSS replay.
WebAssembly wire vectors passed. The final browser runtime check exceeded
CTest's 60 s limit, including an isolated rerun. The same SDK Node script
and WebAssembly files passed all assertions directly in 64.285 s. Keep
the short logs in `local-evidence/dense-tones/` until the browser timing
discrepancy is resolved. Recheck with
`ctest --test-dir build/wasm -R '^wasm_runtime$' --output-on-failure -j1`.

For the [shared dictionary](#shared-text-dictionary), native and WebAssembly
wire vectors passed. The compiled WebAssembly composer produced the
ten-bit `ab3pi` word and the simulation returned word 1004 followed by
scored quiet and the original read-only text. The broader `wasm_runtime`
test passed the new previews but exceeded its progress deadline while
preparing All Test Suites. Keep `local-evidence/tun-wasm-final-check.log`
until the isolated runtime check above passes or the stalled preparation
is independently diagnosed.

During FHSS tracking validation the host-pause assertion in
`matrix_assignment` failed once and passed on an unchanged isolated
rerun. The other seven native checks and both WebAssembly checks passed.
Keep `local-evidence/rftrack/assignment.log` and `assignment2.log` to
compare the failure and rerun until the host-pause variation is explained.

The earlier FHSS validation passed six of seven Matrix checks.
The separate `matrix_assignment` timing test failed its processor-quota
and host-pause checks across three runs. Its test object was byte-identical
when rebuilt with the previous modem header. It passed both subsequent
calendar runs without scheduler changes. Keep the short logs in
`local-evidence/dwell-pauses/` until the timing failures are explained.
Recheck with
`ctest --test-dir build/dev -R '^matrix_assignment$' --output-on-failure -j1`.

Joint timing and carrier error can harm step-phase FSK, even when each
offset alone looks benign. Recent work on noncoherent Doppler-uncertain FSK
also supports soft evidence, under a space-channel model without diffuse HF
fading. The prototype's implications for fine timing, phase-sensitive
combining and severe spread remain relevant to this profile.
[Hinedi, Simon and Raphaeli](https://doi.org/10.1109/26.380125) ·
[Gómez-Vilardebó et al.](https://doi.org/10.1109/JSAC.2024.3365881) ·
[Matrix timing coverage](../_ref/algorithms-matrixModem/fsk-timing-coverage.md) ·
[Soft combining](../_ref/algorithms-matrixModem/fsk-soft-combining.md)

The high-fidelity Robust studies separate carrier-phase motion, group delay
and disappearance of propagation modes. The Alaska HF beacon data report
Doppler and group delay at one-minute cadence, so they motivate testing
nonstationary paths while leaving subsecond Matrix phase behavior unresolved.
In particular, two extinguished active words and two transmitted quiet slots
can be observationally indistinguishable. An outage trial must evaluate
truncation and reacquisition, including when a real path resumes.
[Aricoche et al.](https://doi.org/10.3389/fspas.2026.1848834) ·
[High-fidelity skywave research](../_ref/highFidelity-triple_Robust_Modem/Astra-6/30-skywave-1-to-30mhz.md) ·
[Bounded phase refinement](../_appraisal/highFidelity-triple_Robust_Modem/hf-phase-refinement.md)

The nominal input power from 2 mW through 180 dB of net path loss is
`2 × 10⁻²¹ W`. With ideal 290 K thermal noise alone, approximately 317 s
of DATA exposure is needed to accumulate 22 dB block E/N₀. This is an
energy accounting example at the chosen E/N₀. Each additional 10 dB in
input-referred noise or net path loss multiplies the time to accumulate that
same E/N₀ by ten. If longer integration adds independent noncoherent looks,
the required E/N₀ also grows in the planner's model. Actual decoding also
depends on timing, fading, spread and missed coverage.
[Weak-link calculations](../_ref/algorithms-matrixModem/fsk-weak-link-sensitivity.md) ·
[ITU-R P.372-18 radio noise](https://www.itu.int/rec/R-REC-P.372-18-202609-I/en)

A bounded flat-channel comparison at 11 dB-Hz fixed received C/N₀ used two
seeded captures per duration with fractional arrival, 1.45 Hz offset and the
same local acquisition bounds. It recovered and closed 1/2 one-copy words
and 2/2 words at each of two and four copies. For a diffuse 22 dB block E/N₀
case with hidden ordinal and fractional timing, it closed 1/2 at 0.5 Hz and
0/2 at 20 Hz. Widening the declared energy aperture from ±1 to ±3 bins
recovered neither of the same scoped 20 Hz cases. At fixed 11.897 dB-Hz and
±3 bins, two, four and eight copies closed 0/2, 1/2 and 2/2 respectively
in those 20 Hz fixtures. A flat off-grid comparison
with 173 ppm and 0.087 Hz/s injected, against 0 and ±300 ppm and 0 and
±0.2 Hz/s trials, closed both 26 dB words. The broad and fine white-noise
holdouts admitted 0/8 and 0/4. The corresponding one-sided 95% upper bounds
are about 31% and 53% per capture under those fixtures.

At 18 dB in a flat guarded fixture, with +14.0625 Hz carrier offset and
an 18 dB high-pilot-to-DATA ratio, the same IQ missed without assistance
and completed through the measured carrier aid. Both settings completed at
20 and 22 dB on that seed. The native regression also verifies that a separately
offset pair preserves wanted DATA and physical closure with assistance enabled,
that disagreeing pilots yield no carrier estimate, and that a standalone pair
produces no DATA or completion. A separate 18 dB flat fixture at +4.6875 Hz
and a 4 ms declared arrival window missed in coarse acquisition in 0.019 s.
Fine acquisition recovered and closed after scoring 50,757,632 coherent word
hypotheses. This receiver result is scoped to a narrow arrival window.

Qualification still needs rare false-admission calibration over the supported
whole searches, low-power first-word trials, broader spread handling, and live
latency and backlog measurements.
The standard experimental profile leaves FHSS, Helper and cover off. The
[Sub9 profile](#sub9-waveform-and-carrier) has separate operating bounds.
Auxiliary metadata reception in weak or dispersive channels, wider words
and wire interoperability with other implementations remain unqualified. The
[FSK specification](../_appraisal/matrixModem-FSK.md) and the
[detector prototype](../_appraisal/algorithms-matrixModem/detector-ui/README.md)
retain their wider scope.

Run an unpaced native trial from a configured Release build.

```sh
./build.sh test matrix
cmake --build build/dev --target matrix_simulation
build/dev/matrix_simulation --compute cpu --channel diffuse \
  --search-radius 18.75 --ordinals 8 --seed 12031 --en0 36 \
  --ordinal-offset 5 --arrival 0.37109375 --carrier 14.2
build/dev/matrix_simulation --compute gpu --quiet --quiet-advance 32 \
  --search-radius 31.25 --ordinals 16 --no-detector
build/dev/matrix_simulation --compute cpu --channel diffuse --spread 20 \
  --cn0 11.897 --copies 8 --spread-bins 3 --seed 15137 \
  --ordinals 8 --ordinal-offset 3 --arrival .379 --arrival-window .42 --carrier 7.8
```

Compare `cpu`, `gpu` and `automatic` using fixed search geometry and propagation
settings with independent background noise draws. Test unsuccessful acquisition
as well as DATA and quiet completion. Parallel trial jobs
measure independent throughput. Keep one job for a continuous-stream capacity
comparison. Record CPU affinity and cgroup quota, device, driver, complete
wall time and the actual route counts. Use bounded representative workloads
and the [native cloud workflow](triad-performance.md#run-a-native-simulation-on-runpod).

For stage comparisons, use `--projection cpu|vulkan`, `--coherent cpu|vulkan`
and `--fine-search cpu|tensor` under `--compute automatic`. Pin the other
stages to CPU to isolate the route. `--fine-search tensor` needs `--fine-phase`
and enough residual trials in one nearest-bin group. Check the stage's device
assignment count alongside the decisions, elapsed time and full search work.
See the [Matrix accelerator build options](building.md#matrix-modem-accelerators).

### Checks of calculated link settings

The [LowFER comparison](#lowfer-with-an-rf-shift-list) against `d24a88b2`
used 1,320 UTC Auto quotes at 175 kHz, 500 mW, −100 dBm/Hz and 3 dB
reserve. Eleven loss points from 97 to 133 dB covered four oscillator
pairs and six spreads from None to HF Worst. Of 528 quotes with hopping
off or the four 5 kHz-spaced shifts, the same 506 met reserve. Nine
rates increased. Eight words shortened and 46 lengthened when the list
needed wider oscillator coverage. The remaining 792 illustrative FCC/EU
controls retained the same 754 admissions. These controls test the named
generators independently of any LF band plan.

With the 448-entry example, a native CPU noise acquisition check on a
Ryzen 5 PRO 5650U (24 workers, 8 kHz IQ) excluded initial fill and the
next two seconds. At 9.99 dB-Hz, two further two-second pushes took
0.075 and 0.066 s, advancing scoring by 4.00 s total, peak RSS 19 MiB.
At −0.01 dB-Hz, they took 1.055 and 1.088 s, advancing by 3.84 s total,
peak RSS 215 MiB. Both had zero gaps and zero receipts. This checks
short post-fill service only. It does not qualify sustained operation.

The dense-list change passed the seven native Matrix checks and GUI
launch parsing across separate runs. The wire check exercised all 512
indices. The native GUI applied and reloaded the 448-shift grid. A GUI
suite completion wait expired during concurrent compilation and passed
in isolation. The unshifted 40.96 s replay at reserve missed once at
8.456 against 8.50. Eight further runs with propagation seed 15891 and
fresh noise all decoded and closed correctly, and the unchanged complete
replay passed on rerun. Individual reserve draws can still miss.
During the Helper changes the same no-Helper replay missed at 8.398
and 7.774 against 8.50. Nine of ten separate fresh-noise repeats passed.
In a paired projection check at 7 dB-Hz with 256 symbols, ten looks
per symbol, +0.12 Hz, 168 ms arrival, and the two adjacent timing trials,
the earlier and current banks missed the same eight of twenty draws
(native Gaussian noise seeds 36032–36051). Mean scores were 9.23 and
9.31. This fixture compares the front ends at the reserve boundary,
without replacing the blind replay test or measuring field reliability.

During the 32 kHz pilot correction the same 8 kHz no-Helper replay
missed at 8.486 against 8.50. Five fresh-noise repeats and the complete
unchanged replay passed. Sharing the cubic basis construction changed
the 8 kHz FP32 coefficients by at most 1.45 × 10⁻¹⁵ in absolute magnitude
on the native build. This result is consistent with the earlier variation
at reserve. The new DATA timing fit runs only at 32 kHz.

The WebAssembly wire and runtime checks passed, including applying the
example file and exporting every shift. Earlier CTest runs reached the
60 s aggregate timeout. Direct runs passed in 68–70 s. The aggregate
allowance is now 120 s with unchanged per-operation deadlines. The
expanded runtime check finished in 52.91 s on the validation host.

A bounded Release CPU simulation used the same one-cell geometry and affine
trials as the link planner. Each wanted capture hid its actual ordinal in an
eight-ordinal menu and started at 0.371 s inside a 0.42 s acquisition window.
Each delivered word also had to close on a scored quiet opportunity.

| Channel | Received C/N₀ | Copies and block E/N₀ | Closed correctly | Base seed |
| --- | ---: | ---: | ---: | ---: |
| Flat | 20.5 dB-Hz | 1, 27.59 dB | 4/4 | 307064 |
| Diffuse, 0.5 Hz / 1 ms | 20.5 dB-Hz | 1, 27.59 dB | 4/4 | 307077 |
| Flat | 20 dB-Hz | 2, 30.10 dB | 8/8 | 306218 |
| Diffuse, 0.5 Hz / 1 ms | 20 dB-Hz | 2, 30.10 dB | 8/8 | 306231 |
| Diffuse, 10 Hz / 6 ms | 19.2 dB-Hz | 8, 35.32 dB | 8/8 | 306252 |
| Same spread, 3 dB more energy | 22.2 dB-Hz | 8, 38.32 dB | 8/8 | 306277 |

The first four rows used ±3.125 Hz carrier search, 0.15 Hz actual carrier,
±100 ppm clock trials, 30 ppm actual clock offset and zero drift. The last
two used ±12.5 Hz carrier search, 9.8 Hz actual carrier, ±100 ppm clock trials,
50 ppm actual clock offset, ±0.08 Hz/s drift trials, 0.04 Hz/s actual drift
and a two-bin spread aperture on each side. The same 19.2 dB-Hz geometry
produced no false DATA or completion in four quiet and four alternate-key
captures (base seeds 306299 and 306312 respectively). The quiet control
also advanced eight seconds. The native executable SHA-256 was
`763f554f47e1235dddd04b6ded4db30794de8f4caae149ebefc5d0b4657646e9`.
Eight of eight across one fixture leaves a one-sided 95% lower bound of
68.8% on that fixture's completion probability. These cases establish a
local simulation check of the planning model and leave rare failures,
unrestricted acquisition and physical channels unqualified.

An additional flat 17 dB-Hz fixture used eight copies and ±1 Hz/s drift
trials. It delivered and closed 4/4 at zero drift and 4/4 at the 0.5 Hz/s
midpoint (seed 307005). That forced setup falls outside the planner's
conservative residual-drift domain. A longer forced 64-copy pair at 14.2
dB-Hz and ±0.18 Hz/s had no trial reports before its 65-second command
limits. These checks do not establish a physical drift cutoff.

At the 170 dB example's 4 dB-Hz, the native receiver recovered a correct
10-bit word and scored the following quiet slot without Helper. The screen
used a 0.42 s onset window, eight candidate addresses, 0.371 s actual
arrival, +14.2 Hz with a ±31.25 Hz carrier search, +30 ppm with 0 and
±100 ppm trials, and +0.0002 Hz/s actual drift. The simulation used diffuse
0.5 Hz/1 ms fading, propagation seed 29401 and fresh cryptographic noise.
One AWGN-only capture per geometry scored no DATA through the full 0.42 s
window. These runs used the native Release CPU receiver, four workers on
a Ryzen 5 PRO 5650U, energy cutoff 6.7 and coherent cutoff 20.

| Geometry, both 327.68 s | Wanted closure | Silent admissions | Wall time, wanted / quiet | Peak process RSS, wanted / quiet |
| --- | ---: | ---: | ---: | ---: |
| 64 copies, one cell per tone | 1/1 | 0/1 | 19.07 / 16.06 s | 689 / 169 MiB |
| 8 copies, eight cells per tone | 1/1 | 0/1 | 1.15 / 1.58 s | 104 / 59 MiB |

The two silent searches each scored 10,838,016 coherent word hypotheses.
The held profile used fewer tone rows at an effective 0.78125 Hz rate with
6.25 Hz spacing. It is a manual waveform and this small test gives no
delivery probability or sustained-service result. The timings include IQ
generation and receiver initial fill. This screen establishes reception
feasibility with limited onset uncertainty. The wider search, rare false
admissions and field conditions require separate qualification.

The headless simulator can exercise the production UTC address search with
a signed capture-clock offset at the same C/N₀. The following uses the
default 6.25 Hz rate and spacing and bounds the physical onset search to
0.42 s. The UTC clock bias and sample-clock rate error are separate.

```sh
build/dev/matrix_simulation --compute cpu --workers 4 --channel diffuse \
  --spread .5 --delay 1 --cn0 4 --seed 29401 --copies 64 --hold 1 \
  --utc-clock-offset 5.75 --arrival .371 --arrival-window .42 \
  --carrier 14.2 --search-radius 31.25 --clock-ppm 30 --clock-trial 100 \
  --drift 0 --no-detector
```

At +5.75 s and −5.75 s capture-clock bias, the standard profile recovered
one correct DATA word and one physical completion in each wanted episode.
A silent episode at +5.75 s (`--quiet --quiet-advance .42`) and an
alternate-key episode at −5.75 s (`--wrong-key`) admitted no DATA. The held
profile (`--copies 8 --hold 8`) closed one wanted episode at −5.75 s and
admitted no DATA in a silent episode at +5.75 s. The two wanted standard
episodes shared one propagation seed and had independent background noise.
The standard UTC episodes took 14.3–17.2 s, and the held episodes took
1.36–1.44 s, including simulation and initial fill. The executable SHA-256
was `3d5f140bf3d3163208f594bff5dc711834be617e14e02f52e3ed8def5d5c54a7`.
The UTC results exercise address acquisition near both ends of the ±6 s
clock range. Sustained blind listening and deployment sensitivity remain open.

A separate CPU check measured continuous quiet search after initial fill.
Each geometry used one native receiver with unrestricted onset search, the
UTC address menu, ±31.25 Hz carrier search, 0 and ±100 ppm trials and a
one-bin spread aperture on either side. With the detector display disabled,
the four-worker Ryzen 5 PRO 5650U received exactly enough fresh AWGN to
score one initial group, then two consecutive 1,536-sample inputs.

| Geometry | Compute s per second of new input | Peak receiver process RSS |
| --- | ---: | ---: |
| 64 copies, one cell per tone | 34.53, 35.62 | 228 MiB |
| 8 copies, eight cells per tone | 3.33, 3.22 | 74 MiB |

Each push advanced the receiver by the full 0.48 s and neither geometry
issued a public receipt. Each geometry scored 10,967,040 then 10,838,016
coherent word hypotheses. Wall time excludes initial fill and noise
generation. The held profile made the same search cheaper by evaluating
fewer tone rows per word. Both profiles exceeded real-time cost in these
brief quiet windows on the stated allocation. GPU and other CPU allocations
require separate measurement.

#### Automatic held-tone checks

On the Ryzen 5 PRO 5650U, the detector-on native benchmark filled one
receiver up to its first scored group, then fed two successive 4,096-sample
quiet intervals. Each interval advanced the entire 1.28 seconds, with
9,676,800 coherent word hypotheses, no gaps and no public admissions.
Timing excludes noise generation and initial fill. The executable SHA-256
was `cb56bba6b5ad8696bd865de1861919f9e42a406b2da232614cde6c7eefa83a5a`.

| Geometry | CPU workers | Compute s per scored second | Peak process RSS |
| --- | ---: | ---: | ---: |
| 4 copies × 32 cells | 4 | 0.49–0.54 | 104 MiB |
| 4 copies × 32 cells | 24 (default) | 0.34–0.39 | 121 MiB |
| 8 copies × 32 cells | 4 | 0.96–1.06 | 195 MiB |
| 8 copies × 32 cells | 24 (default) | 0.75–0.82 | 213 MiB |

```sh
build/dev/matrix_simulation --copies 4 --hold 32 --clock-tolerance-ppm 100 \
  --search-radius 30.265 --utc-clock-offset 5.75 --drift 0 --compute cpu \
  --channel diffuse --spread .5 --delay 1 --cn0 4 \
  --quiet --quiet-window-seconds 1.28
```

Two fresh-noise wanted episodes per geometry used a 3.17 s leading
interval, unrestricted onset search, ±5.75 s opposing UTC offsets,
±29 Hz carrier offsets, ±100 ppm sample-clock errors and no Helper. All
four recovered the correct DATA and closed on physical quiet. Use
`--arrival 3.17 --carrier 29 --clock-ppm 100 --cn0 1 --seed 29516 --no-detector`
in place of the quiet options and `--cn0 4` for the first 4×32 wanted case.
For the opposite sign, use −5.75 s, −29 Hz, −100 ppm and seed 29517. The
8×32 pair used 0 dB-Hz and seeds 29518–29519. These C/N₀ values deduct
the requested 3 dB reserve from the declared link. A further detector-on
8×32 wanted episode (negative offsets, seed 29521) also recovered and closed,
with 308 MiB peak process RSS. One 8×32 alternate-key capture passed with a
3.9 s onset limit at 3 dB-Hz. An unrestricted 4×32 wrong-key run reached its
70-second command limit before reporting. These checks establish feasibility,
with separate qualification needed for whole-opportunity false admissions,
long-duration time variation, live audio scheduling and field reliability.
Short projections with differential terms are a candidate for recovering
more evidence from a hold under carrier error. [Differential post-detection integration](https://www.sciencedirect.com/science/article/abs/pii/S0165168423002694)

One scoped RunPod test used a full RTX PRO 6000 Blackwell Server Edition
with 97,887 MiB, driver 595.112.07, and four software CPU workers. With an
earlier snapshot of the held receiver and detector disabled, the 4×32 CPU
route used 0.38–0.43 compute seconds per scored second over two 0.48 s
continuations (242 MiB peak process RSS). Standard 64×1 Automatic with
signed clock trials used 10.29–11.33 (587 MiB peak) and performed native
Vulkan scoring and CUDA FFT work during the episode. These profiles score
different numbers of tone rows and affine projections. These timings cover
the short quiet path on the stated allocation. The remote executable
SHA-256 was `f63f05902dab02dad12f5357b61da8c95f27a6a769534d997c40e1816fe4fa3c`.
The pod was deleted and RunPod showed no remaining pod or queued request.

At equal word airtime, a matched-geometry screen compared 32-cell holds
with 64-cell holds using the same four-worker Ryzen and two 1.28 s
post-fill quiet intervals with the detector active. The 64-cell receiver
passed at both modeled reserve points with ±5.75 s UTC, ±100 ppm and
±29 Hz carrier offsets, 3.17 s lead and a fresh diffuse/noise realization
per sign. Both profiles retain the same raw IQ capacity for a given
airtime. Fewer tone rows reduce projection workspace and keyed scoring.

| Copies × cells | DATA seconds | Compute s per scored second | Peak process RSS |
| --- | ---: | ---: | ---: |
| 4 × 32 | 655.36 | 0.48–0.53 | 103 MiB |
| 2 × 64 | 655.36 | 0.29–0.40 | 96 MiB |
| 8 × 32 | 1,310.72 | 0.96–1.06 | 195 MiB |
| 4 × 64 | 1,310.72 | 0.71–0.80 | 119 MiB |

These four comparison rows used a private build that expanded the validation
cap for the experiment. The production validator admits the 64-cell
geometry only in the tested wide-pool envelope. The production build
repeated the four-worker quiet tests at 0.27–0.39 s/s and 99 MiB for 2×64,
and 0.70–0.78 s/s and 116 MiB for 4×64. Fresh wanted episodes on that build
at the two reserve points recovered DATA and scored physical closure at
opposite ±5.75 s UTC biases, ±100 ppm and ±29 Hz. A separate production
diffuse capture at 1 dB-Hz with zero actual/declared sample-clock error
also decoded and closed using the short-cell timing fit. The production
executable SHA-256 was `ba150ea44d032d1291750ae2f8184bc525f97134350780d178e265f23fc73c56`.

### Bounded admission calibration

`python3 tools/matrix-admission-calibration.py --workers 10` checks native
search counts, measures complete opening maxima and freezes each cutoff above
its maximum from 39 independent quiet captures before testing the holdouts.
This is a two-copy, one-ordinal, flat AWGN CPU search over a 40 ms arrival
window and ±3.125 Hz. Single-bin and spread energy share one family maximum.
The coherent ladder provides the other. The relaxed rank bound is 5% over
exchangeable quiet draws marginally over the training experiment. The separate
holdout confidence bounds condition on the frozen rule and this input model.

| Holdout | Relaxed energy 3.60204, coherent 10.67597 | Shipped energy 6.7, coherent 20 |
| --- | --- | --- |
| Quiet noise, 24 captures | 4 false DATA, 0 false completions | 0 false DATA, 0 false completions |
| Unrelated waveform key, 16 captures at 36 dB | 11 false DATA, 3 false completions | 0 false DATA, 0 false completions |
| Wanted word, 8 captures at 22 dB | 7 correct completions, 1 capture with a wrong word | 8 correct completions |

The recorded calibration used separately seeded noise captures and reused the
same alternate schedule for its unrelated-key holdouts. Current invocations use
fresh background draws at the same declared geometry. The recorded shipped
quiet and wrong-key results leave one-sided 95% upper
bounds of 11.7% and 17.1% per capture in their respective fixtures. The wanted
result gives a 68.8% lower bound. The relaxed settings worsened rejection and
also lost a correct completion, so the shipped cutoffs remain in use. These
counts leave the rare false-admission target open. The native Release executable
SHA-256 was `bfa3948316484dc1129bc6a669256f9992107e27e760823f03c9367dedc06749`.
[Presence calibration research](../_ref/algorithms-matrixModem/fsk-presence-calibration.md)

### Reusing fine-phase tone gathers

Fine search with up to 128 tones reuses keyed projections and clip gains within
the same timing, ordinal and nearest FFT bin. Jobs group up to 16 consecutive
residuals. Each residual still evaluates all eight fractional phase trials, all
words and each coherent window at its actual exposure. The shared gather adds
up to 1.5 MiB per active worker at the 128-tone limit. Longer schedules use the
direct CPU scorer. The CUDA residual route uses the same gather boundaries and
trial bank for eligible groups. [Reuse analysis](../_ref/algorithms-matrixModem/fsk-design-study.md#13-computation-and-simulation)

Two ten-worker Release pairs per case, in alternating order on a Ryzen 5 PRO
5650U, measured complete native simulation wall time and process peak RSS.
Both cases used a 4 ms start window, two copies, one ordinal, and the flat
channel model. The wanted case used +4.6875 Hz offset at 18 dB with seed 1.
The quiet case used seed 951031 and no transmitted signal.

| Case | Direct tone gathers | Shared tone gathers | Coherent word hypotheses |
| --- | ---: | ---: | ---: |
| Wanted, ±4.6875 Hz | 2.226–2.261 s | 1.306–1.366 s | 50,757,632 |
| Quiet, ±9.375 Hz | 2.161–2.327 s | 1.304–1.314 s | 44,255,232 |

The routes reported identical maxima and word and completion counts. Peak RSS
increased by 8.2–8.6 MiB across the pairs. This small comparison supports reuse
at these geometries. Broader fine-phase service remains unqualified. A transform
across tone sums may be useful where residual banks are much wider. Compare
short and partial coherent windows, each nearest bin's projections, frequency
endpoints and full-word score normalization when evaluating that route.
[Johnson and Frigo's FFT implementation chapter from 2008, reposted in 2026](https://arxiv.org/abs/2602.23525)

### Scope of the prototype alternatives

| Technique | Finding and applicability |
| --- | --- |
| Walsh–Hadamard additive word search | Direct lookup won at 10 bits in the matched synthetic CPU comparison. The transform won at 16 bits, where full codebook size and concurrent repetitions change the trade-off. [Measured word searches](../_ref/algorithms-matrixModem/fsk-design-study.md#132-measured) |
| Matrix DFT projection | Resident Blackwell batches with 32,768 apertures favored FP16 matrix DFT for the selected tone grid. Smaller 4,096-aperture batches favored the FFT. Concurrent word scoring made the two similar for the larger fixture. The native receiver's smaller aperture tiles and host normalization have a different transfer budget. [Prototype transform batches and scheduling](../_appraisal/algorithms-matrixModem/detector-ui/README.md#reference-strategy-timings) |
| INT8, FP8 and NVFP4 | The corrected 24-bit smoke check recovered the same planted result with INT8 operands and INT32 accumulation. The measured INT8 prototype throughput was below FP16 on its Blackwell workload. A separate NVFP4 projection probe spent more time than FFT plus gather on its padded input, and measured higher noise-only mean power. These results keep lower-precision alternatives candidates for qualified post-isolation work with suitable batch geometry. [Corrected search](../_appraisal/algorithms-matrixModem/search-validity/device-validation.md) · [Precision and throughput comparison](../_ref/algorithms-matrixModem/Fable-5.2/computation-and-simulation-speed.md#exhaustive-block-decode) · [NVFP4 probe](../_appraisal/algorithms-matrixModem/projection-probe/README.md) |
| Raw-history drift and cross-block device queues | Prototype history and queue experiments use different inputs and dependencies. Qualify either with the actual produced projections, all configured trials, bounded buffers and ordered quiet completion before comparing clearance of a live backlog. [History drift fixture](../_ref/algorithms-matrixModem/Sol-6.2/received-history-drift.md#measured-oscillator-drift-fixture) · [Queue transfer and dependency findings](../_ref/algorithms-matrixModem/fsk-reconciliation.md) |

### Bounded Blackwell comparison

The earlier 24-bit research search reached about 60% Tensor Core activity
over its sustained FP16 gather, matrix product and epilogue on a full RTX PRO
6000 Blackwell Server Edition. The product alone delivered 404 nominal TFLOP/s
for that workload. The original search used a smaller physical drift range
than intended. The first correction checked recovery on the physical grid
without measuring Tensor Core activity. A later run measured activity on the
corrected grid, as recorded below. The 24-bit workload and measurements have
a different geometry and timing boundary from the native 10-bit receiver.
[Original benchmark](../_appraisal/algorithms-matrixModem/sub9-fsk-rate/README.md#search_benchcpp-and-search_gpucu) ·
[Corrected CUDA check](../_appraisal/algorithms-matrixModem/search-validity/device-validation.md)

A RunPod allocation had 32 logical CPUs in simulator affinity, a 27.2-CPU
cgroup quota on an AMD EPYC 9555 host, and a full RTX PRO 6000 Blackwell
Server Edition (97,887 MiB, driver 595.112.07). The GCC 13.3 Release build
used FP32 GPU energy scoring and 54 software workers. Times include startup
and the complete simulator and receiver work, with one trial per route.

| Case | CPU | Required Vulkan | Automatic |
| --- | ---: | ---: | ---: |
| Two-copy, 36 dB diffuse DATA, fractional arrival, 14.2 Hz offset, two scored quiet blocks | 0.091 s | 0.493 s | 0.090 s |
| White-noise acquisition over 16 ordinals and ±31.25 Hz, 101 groups | 6.226 s | 6.519 s | 6.096 s |

Every route recovered the expected DATA and physically completed it in the
first case. Every route searched 1,085,952 energy hypotheses without an
admission in the second. Automatic ran 124,251 energy hypotheses on Vulkan
and the rest on CPU in that wider case. Its short-case route stayed on CPU.
Coherent and projection work remained on the CPU. These are bounded cases
on archive SHA-256 `72739b05b1f30dba5b8d32725c60960562fd7cb75075dca60a05d3aaf0d8e0ed`.

Earlier runs with full candidate masks and comparisons against GPU-mapped
position maps hit a 55 s limit on the same wide quiet work. Ordinary host
map comparison let it finish in 19.64 s on an EPYC 9554 host with the same
reported cgroup quota. Reducing result bytes from 140 to 20 per hypothesis
addressed the observed readback cost. The sessions used different hosts,
so their timings do not isolate the effect of each change. The bounded
comparisons leave sustained throughput, other GPU sizes and the actual
256-vCPU target open. The temporary pods were terminated without persistent
volumes.

On December 8, 2026 US Central time, a second full Server Edition device
with driver 595.112.07, CUDA 12.8.93 and a 27.2-CPU quota ran the corrected
appraisal. `search_gpu smoke 512 174 1` recovered the planted word,
frequency and drift with FP16 and FP32 GEMM output, INT32 output from INT8
operands, and cuFFT. `search_gpu sustain gemm 12 512 174 32` processed
2,708 batches of 131,072 candidates in 12 seconds. Eight steady one-second
NVML samples showed 59–60% Tensor Core activity and 99% graphics activity at
526–533 W. This reproduces the pipeline activity with corrected curvature
for the supplied timing offset. It does not measure complete Matrix receive
service. The corrected search source SHA-256 started `5c8e87422f55d2ef`.

The same device also ran the native Release simulator. Each forced and
automatic route scored 1,085,952 energy hypotheses with no DATA or completion
on the documented broad quiet case at seed 81093. Complete times were
6.799 s CPU, 5.733 s required Vulkan and 6.613 s automatic. Automatic sent
365,621 hypotheses to Vulkan. Coherent work remained on the CPU. Four
flat and four 0.5 Hz diffuse captures at 20 dB-Hz and two copies delivered
and closed on every route. Automatic stayed on CPU for these short cases,
where the Vulkan route took about 1.2 s against about 0.25–0.30 s on CPU.
This is one host and one matched trial per broad route. The native source
archive SHA-256 started `d69a8c1f739021c3`. The selected source upload was
3.3 MiB. Both task pods were removed and no persistent volume was allocated.

### Native strategy comparisons on Blackwell

The December 9 comparison used a full RTX PRO 6000 Blackwell Server Edition
(97,887 MiB, driver 595.112.07), with GCC 13.3, CUDA 13.2 and 54 native workers
in the effective 27.2-CPU allocation. Each matched comparison replayed the
same sample stream, generated with a fresh cryptographic background draw.

| Case | Complete CPU time | Complete accelerator or automatic time | Observed work |
| --- | ---: | ---: | --- |
| Quiet acquisition, 32 seconds, 16 ordinals, ±31.25 Hz, 101 groups | 4.938 s | 3.522 s automatic | 1,085,952 energy families and 556,007,424 coherent word scores in each route. Automatic ran 662,586 energy families and 481,105,920 coherent word scores on Vulkan. Neither route admitted DATA. |
| Quiet acquisition, 256 tones, 16 ordinals, ±31.25 Hz, 1-second start window | 0.862 s | 0.865 s required Vulkan coherent | All 17,547,264 coherent word scores and the same coherent maximum. The coherent stage took 0.486 s on CPU and 0.147 s on Vulkan. Startup and the other stages narrowed the whole-run difference. |
| Configured DATA and two scored quiet slots, 64 tones, fine phase | 0.150 s | 0.558 s required CUDA fine search | The same DATA, quiet and completion receipts. CUDA scored 9,412,608 of 9,483,264 coherent word trials. |

The threshold deck disabled energy admission. Both the CPU and the forced
Vulkan and CUDA routes rejected captures adjusted just below the shipped
coherent score of 20 and admitted the expected word just above it. Matching
checks also covered a wrong waveform key with an impulse and a 96-tone
partial-window case. Two additional local CPU pairs exercised sliding
projection on wanted and quiet inputs. They returned the same receipts with
equal work. The quiet projection stage improved slightly, and the complete
pair timings did not establish a speedup.

Nsight identified `nvjet_sm120_hss_mma` in the native CUDA route. The first
device epilogue accounted for 96.9% of GPU kernel time on the 64-tone fixture.
Device matrix preparation and contiguous FP32 rung reductions improved a
128-tone quiet fine search with a 4 ms start window and ±9.375 Hz bank from
19.73 s to 1.92 s. A separate CPU run took 1.11 s. These three runs used
independent fresh noise and scored 88,295,424 coherent word trials each. The
native runs did not reproduce the prototype's sustained Tensor Core
utilization. Native automatic dispatch compares service time before
preferring the CUDA route.

These tests cover one device and short captures. They leave sustained live
capacity and rare false admissions open. The RunPod allocation was removed
without a persistent volume. The initial source archive
SHA-256 started `efd29cec86273ce9` and the final paired update SHA-256
started `6912c77fc1f9c4d3`.

### Matched workload replay with concurrent stages and packed maps

Later on December 9, a full RTX PRO 6000 Blackwell Server Edition (97,887 MiB,
driver 595.112.07, CUDA 13.2) ran the prior native receiver at `d15948fc` and
the updated native receiver with 46 workers on an EPYC 9554 allocation
limited to 23.8 CPUs. The final receiver overlay hash starts with
`c9a27cd8dcce3cf6`. Each test used one fresh cryptographic draw, then replayed
the same samples across routes and builds. Complete time includes receiver
initialization, preparation, and scoring. The temporary RunPod instance was
removed after the tests.

| Matched quiet case | Prior receiver | Updated receiver | Completed public work |
| --- | ---: | ---: | --- |
| 32 seconds, 16 ordinals, ±31.25 Hz, unpaced automatic | 2.849 s | 2.146 s | 720,384 energy families and 368,836,608 coherent word scores in both. The updated run overlapped CPU energy with Vulkan coherent scoring in 50 batches and consumed 17 prefetched FFT rows. |
| Four ordinals, ±18.75 Hz, ±50 ppm clock and ±0.075 Hz/s drift, unpaced automatic | 3.044 s | 2.274 s | 359,424 energy families and 184,025,088 coherent word scores in both. The updated run reused 107,520 interpolated cells across drift trials. |
| 2,048 tones, 16 ordinals, ±9.375 Hz, required Vulkan coherent | 5.252 s | 2.094 s | 672 energy families and 344,064 coherent word scores in both. Coherent stage time fell from 3.327 s to 0.237 s. |

Every pair reached the same scored frontier without DATA admission and
reported matching maxima at the printed precision. The packed long-case
receiver uploaded 256 MiB of maps across the run, half the 512 MiB recorded
by the schedule-banked implementation before packing two entries per
32-bit storage word. Its GPU workspace remained bounded. The CPU-only
long-case run took 1.378 s complete, so the forced Vulkan speedup does not
make it the preferred route for this short search.

In the separate 3× wall-time replay, 61,200 of the 102,400 samples were
already queued at startup. Active receiver time fell from 2.367 s to
1.984 s. Elapsed time fell from 4.450 s to 4.413 s because the test
scheduled the last chunk. Both receivers cleared to the same 101,824-sample
scored frontier. This fixture characterizes bounded backlog and leaves
sustained live-radio capacity unmeasured.

The CUDA FFT and selected-bin DFT routes recovered the expected word and
preserved the ordered quiet and completion receipts. In the 64-tone
threshold fixtures, energy admission was disabled and the same input
was tested just below and above the coherent cutoff of 20 for Vulkan
coherent, CUDA fine phase, cuFFT and matrix DFT. CPU and accelerator
admission decisions and receipts agreed. Nsight Systems identified
`nvjet_sm120_hss_mma` kernels in the aligned DFT route on the guarded
128-position fixture. This establishes native Tensor Core execution in
projection and does not estimate sustained Tensor Core utilization.

On a separate phase-varied DATA capture, forced Vulkan coherent scoring
matched CPU receipts for four words, two message completions, and
reacquisition across a sample gap. Vulkan executed all 34,816 coherent word
scores and both routes reached the same scored frontier.

An interference holdout added an exact-bin 1,400 Hz tone outside the search
band to the same near-threshold capture. CPU FFT and forced FP16 matrix DFT
agreed through 277 times the background noise RMS amplitude. At 2,769 times
noise RMS, CPU FFT retained and admitted the word at 20.082 while the raw
FP16 route scored 13.156 and missed it. The score was too low to trigger the
near-cutoff CPU confirmation. This result restricts raw-input matrix DFT to
explicit selection while dynamic range is unqualified.

The corrected pair-only CUDA fine search evaluated the same 81,988,608
coherent word trials as the previous CUDA path on matched 128-tone quiet
input. It took 1.925 s complete against 1.858 s for the previous CUDA path
and 0.935 s for CPU on that host. The smaller intermediate matrix did not
improve complete time in that comparison. Ordinary live link plans still
use coarse acquisition.

### Conditioned Tensor Core DFT and transform assignment

A second December 9 run used a full RTX PRO 6000 Blackwell Server Edition
(97,887 MiB, 595.112.07, CUDA 13.2). Default worker count was 30 for this
allocation. The source overlay used for the matched scheduler replay starts
`93e6be101650`. Each test replayed the same cryptographically generated samples
through the before and after receivers. The comparison starts from the first
split implementation with immediate device probes and independent held-cell
FFT rows. It measures the cold-probe and held-cell revisions separately from
the earlier packed-map and affine improvements above. The test pod had no
persistent volume and was removed after qualification.

| Quiet replay | Earlier automatic receiver | Updated automatic receiver | Scope |
| --- | ---: | ---: | --- |
| Hopping, 30 workers, four ordinals, ±9.375 Hz | 0.507 s | 0.178 s | The 0.180 s CPU-projection control showed that cold GPU FFT setup dominated the earlier assignment. |
| Four cells per tone, 30 workers, four ordinals, ±9.375 Hz | 1.160 s | 0.088 s | The later receiver avoided cold setup and reused 23,040 normalized apertures within its CPU projection route. |
| Hopping, four workers, one ordinal, ±9.375 Hz, 20 s acquisition window | 1.419 s | 0.617 s | The later receiver still tried one 1,024-aperture CPU/cuFFT split, then used the faster measured solo. The CPU-projection control took 0.609 s. |

All paired arms preserved the scored frontiers and coherent trial counts,
with no DATA admission on these quiet captures. CPU and GPU projection now
have separate mixed-route receipts, so projection rows do not inflate energy
hypothesis counts. The elapsed improvement is dominated by deferring device
setup. An early dense shared CPU spectrum bank made held-tone projection
slower, from 0.0209 s to 0.0656 s on the matched input. The final worker-local
ring and measured dispatch took 0.0195 s on the same CPU-projection control,
with essentially unchanged complete time. On a separate held waveform the
CPU shared 5,376 apertures, while cuFFT processed 17,536. Both delivered the
same DATA and completion receipts.

For the calibrated near-threshold word, the compensated matrix route and
CPU FFT delivered the same DATA and quiet completion. The clean matrix
assignment used 128 apertures and no conditioning fallback. With 100,000
amplitude blockers at 1,400 Hz and 1,406.25 Hz, respectively, 64 of 128
apertures went through cuFFT before scoring and both routes still recovered.
A 1,403.125 Hz blocker plus an impulse produced no DATA admission in either
route. Direct comparison of selected bins,
including wraparound, found a largest complex difference around `3e-8` of
the input L1 norm on the well-conditioned apertures. Nsight identified
SM120 `nvjet_*_mma` kernels in the corrected matrix route. The profile
establishes execution of Tensor Core kernels and leaves utilization unmeasured.

Matrix readback on the 1,080-aperture broad fixture fell from cuFFT's
8,847,360 bytes to 6,281,420 bytes with the compensated route. Its warm
wide fixture took 0.814 s complete compared with 0.817 s for forced cuFFT
and 0.811 s for Automatic. The hopping and held-tone runs likewise showed no
consistent complete-service gain. Automatic keeps FFT and sliding routes
while the compensated route remains an explicit comparison.
[Numerical analysis and primary sources](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#conditioning-a-tensor-core-projection)

### Ready work on two Blackwell adapters and a restricted host

The Automatic column below is from the earlier planned splits. The claimed
rounds that replaced them are measured under
[coarse scoring rounds on Blackwell](#coarse-scoring-rounds-on-blackwell).

A December 9 RunPod run used two full RTX PRO 6000 Blackwell Server Edition
devices with 97,887 MiB each, driver 595.112.07 and CUDA 13.2. The native
receiver source starts at `8eeae53e1b3f` plus the ready-work overlay. CPU
affinity limited the timed receiver to two logical CPUs and four software
workers. These are tests of an uneven CPU/GPU allocation on that server.
Laptops and integrated GPUs have different cores, power and memory sharing.

Each row compared the same fresh cryptographic-noise capture across routing
arms. Times cover `Receiver::push` through the scored frontier, including
in-push calibration and any setup triggered there. Eager Vulkan construction
before `push` is excluded. With construction included, the one- and two-GPU
arms of the nonhopping run took 1.61 s and 1.09 s, respectively.

| 16-ordinal, ±31.25 Hz unsuccessful acquisition | CPU only | Automatic | One Vulkan adapter | Two Vulkan adapters |
| --- | ---: | ---: | ---: | ---: |
| Nonhopping, 72,408 samples | 13.89 s | 3.16 s | 0.349 s | 0.277 s |
| Hopping, 49,504 samples | 7.27 s | 7.27 s | 6.82 s | 6.76 s |

The nonhopping arms each finished 288,960 energy hypotheses and 295,895,040
coherent word scores, with the same frontier and no DATA. Both GPU UUIDs
completed distinct portions. Automatic assigned 243,105 energy hypotheses
to Vulkan and used both GPUs for coherent work. Its CPU startup and
comparison work still left a large gap to forced Vulkan. In the hopping
capture, Automatic used the Vulkan-energy/CPU-coherent overlap for 19
batches. CPU coherent scoring remained the limiting stage. A separate
configured capture recovered the same DATA word and closed at the same
scored quiet slot on CPU and Vulkan. An explicit Automatic one-adapter
control reported assignments from exactly one UUID.

Matched lookahead controls preserved receipts and the scored frontier in
four-cell acquisition and a configured two-word episode. The four-cell
fixture used 553 cached rows, including repeated use, from 336 prepared
apertures. The two-word fixture prefetched 26 rows and used 24 of them,
with a 128 KiB peak, before both arms closed on the same quiet slot. The
cache peaked at 1 MiB on the larger fixture. Both short captures took
roughly the same in-push time with and without lookahead. A push ending
exactly at a block boundary exposed no future samples for lookahead.

### Coarse scoring rounds on Blackwell

Twelve bounded RunPod sessions on 9 and 10 December 2026 (UTC) measured the
[claimed rounds](#coarse-scoring-rounds). The first server had one full RTX
PRO 6000 Blackwell Server Edition device and the others two, with 97,887 MiB
each (drivers 595.112.07 and 595.112.13, CUDA toolkit 12.8, GCC 13.3.0,
Release build with Vulkan scoring and CUDA projection). The first tables
are from the fourth and fifth sessions, and
[the later sessions](#later-sessions-of-the-coarse-scoring-rounds) follow
them. The third to tenth sessions ran on an AMD
EPYC 9335 with 128 logical processors visible and a container quota of 27.2
processors per 100 ms, which gives 54 software workers. The first two ran
on EPYC 9655 and EPYC 9575F servers, the second with a quota of 62.25
processors. The eleventh and twelfth
ran on two Intel Xeon 6952P with 384 logical processors visible, a quota of
81.6 processors and the `powersave` frequency governor, which gives 162
workers. No desktop, laptop or integrated GPU ran this
scheduler.

The workload is the native simulator's unsuccessful acquisition on a quiet
capture: `matrix_simulation --quiet --search-radius 31.25 --ordinals 16
--no-detector --quiet-advance N`, flat and with `--hopping`, for 8, 32 and
120 s of capture. Times are `complete_wall_seconds` of the whole run,
device setup included. A 120 s capture is 189 scoring rounds. Affinity and
`--workers` give the smaller hosts: 8 processors with 16 workers, 2 with 4,
and 1 with 2. Base is commit `81d38d90f3c8`, which planned its splits ahead.
"Earlier" is the claimed rounds as first measured (source archive SHA-256
`8e4eed6e961f43fa`). "Final" adds the processor for setup, the per-processor
baseline, the quota stop count, the scoring-lane pause rule and the trial
rule (source archive `fcb87d0c8652fca4`, simulator binary
`066b1fc81911b9e1`). All device results are FP32 Vulkan scoring. Final
Automatic runs wrote one trace line per round, except in the one-processor
hopping row. Every timed run passed except the false admissions noted
below.

Medians in seconds for the 120 s capture, fourth session. Automatic is the
earlier claimed rounds, with 9 runs on the quota host, 6 there with two
adapters and 3 elsewhere. The other columns have 1 to 3 runs.

| Host, capture | CPU only | Base Automatic | Automatic | All on devices |
| --- | ---: | ---: | ---: | ---: |
| Quota, flat, one adapter | 4.85 | 7.98 | 2.90 | 7.46 |
| Quota, flat, two adapters | | 6.13 | 2.96 | 4.56 |
| Quota, hopping, one adapter | 6.74 | 8.61 | 3.88 | 6.85 |
| Quota, hopping, two adapters | | 6.22 | 3.58 | 5.15 |
| 8 processors, flat, one adapter | 10.64 | 9.71 | 3.44 | 6.63 |
| 8 processors, flat, two adapters | | 7.87 | 2.89 | 4.07 |
| 8 processors, hopping, one adapter | 16.36 | 9.92 | 5.18 | 7.48 |
| 8 processors, hopping, two adapters | | 8.34 | 4.81 | 4.23 |
| 2 processors, flat, one adapter | 35.67 | 21.99 | 4.82 | 6.01 |
| 2 processors, flat, two adapters | | 19.61 | 3.98 | 3.19 |
| 2 processors, hopping, one adapter | 62.01 | 23.03 | 9.49 | 8.43 |
| 2 processors, hopping, two adapters | | 20.81 | 8.04 | 6.35 |

The same measurement with the final rules, fifth session. The quota rows
have 12 seeds per build, alternating in one session. The other rows have 2
to 8 runs for Automatic and one for the forced route.

| Host, capture | Earlier, median (range) | Final, median (range) | All on devices |
| --- | ---: | ---: | ---: |
| Quota, flat, one adapter | 2.76 (2.46 to 3.86) | 2.58 (2.38 to 2.82) | 4.83 |
| Quota, flat, two adapters | 2.43 (2.12 to 2.76) | 2.08 (1.78 to 2.58) | 3.41 |
| Quota, hopping, one adapter | 3.54 (3.10 to 4.84) | 3.23 (2.73 to 3.42) | 6.15 |
| Quota, hopping, two adapters | 2.91 (2.76 to 4.84) | 2.61 (2.42 to 3.01) | 3.89 |
| 8 processors, flat, one adapter | 3.28 | 3.13 | 4.82 |
| 8 processors, flat, two adapters | 2.56 | 2.41 | 2.96 |
| 8 processors, hopping, one adapter | 4.69 | 4.58 | 5.53 |
| 8 processors, hopping, two adapters | 3.63 (3.51 to 4.37) | 3.97 (3.81 to 4.16) | 3.91 |
| 2 processors, flat, one adapter | 4.87 | 4.68 | 4.69 |
| 2 processors, flat, two adapters | 3.46 | 3.34 | 2.92 |
| 2 processors, hopping, one adapter | 8.83 | 8.34 | 8.63 |
| 2 processors, hopping, two adapters | 7.34 | 7.34 | 5.95 to 6.19 |
| 1 processor, flat | 5.69 | 5.23 | 4.97 |
| 1 processor, hopping | 11.87 (11.78 to 12.03) | 11.90 (11.90 to 11.91) | 8.55 to 9.19 |

Eight traced runs of the one-processor hopping row took 10.84 to 12.66 s in
two groups. The groups differ in the projection stage's Vulkan time, 1.4 or
2.7 s, and their rounds took 6.47 to 6.63 s in every run.

CPU only took 4.03 s flat and 6.37 s hopping on the quota host in that
session. Shorter captures, one run each, as final Automatic, earlier
Automatic and CPU only:

| Host, capture | 32 s flat | 32 s hopping | 8 s flat | 8 s hopping |
| --- | ---: | ---: | ---: | ---: |
| Quota | 0.99, 1.24, 1.43 | 1.21, 1.82, 1.70 | 0.68, 0.73, 0.41 | 0.79, 0.80, 0.47 |
| 8 processors | 1.22, 1.25, 2.83 | 1.82, 1.83, 4.44 | 0.58, 0.73, 0.75 | 0.66, 0.78, 1.16 |
| 2 processors | 1.66, 1.87, 9.43 | 2.99, 2.67, 16.47 | 0.68, 0.90, 2.48 | 1.25, 1.09, 4.33 |

What the runs show:

- **Against the base.** Claimed rounds took 0.20 to 0.58 of the base
  scheduler's time in the rows of the first table. On the quota host the
  base was slower than CPU only, and about as slow as forcing all work onto
  one device.
- **Slow runs on the quota are gone.** With the earlier rules about one run
  in eight took up to 1.7 times the median, as
  [the notes](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#claimed-rounds-instead-of-planned-splits)
  explain under defects 8 to 10. With the final rules the slowest of each
  row's 12 runs took 1.06 to 1.24 times the row's median, against 1.14 to
  1.66 for the earlier build, and each median fell by 7% to 14%. The kernel
  count moved in 668 of 9,013 traced rounds, and 521 of
  those judged no device. After a device first scored coherent work, the
  host scored that job alone for at most 16 rounds of about 160, against
  141 of 157 in the earlier worst case.
- **Setup with a processor of its own.** In paired runs the change alone
  was 2% to 34% faster in all 24 pairs on 2 and 8 processors, and faster in
  13 of 16 pairs on the quota host, by medians of 1% to 16%.
- **Eight processors, two adapters, hopping.** The final build's rounds
  took 2.38 to 2.57 s in total where the earlier ones took 2.9 to 3.8 s in
  the fourth session. Its runs still read longer in the second table,
  because the projection stage tried its Vulkan route in all eight of them:
  about 3,000 projection units in 0.34 to 0.61 s, once. The earlier build
  made that trial in 3 of 7 runs. The route is a candidate only while the
  Vulkan device is ready, which is the likely reason: setup now settles
  sooner. Runs that made the trial took 4.07 to 4.37 s earlier and 3.81 to
  4.16 s finally. Without it the earlier build took 3.51 to 3.63 s. Two
  runs of a variant of the final build went without it and took 3.36 and
  3.37 s. The variant differs only in the pause rule and measured no pause
  there.
- **One or two processors with devices twenty to forty times faster.**
  Forcing all work onto the devices is then faster: by 13% to 19% on two
  processors with two adapters, and on one processor by 5% flat and 23% to
  28% hopping. With one adapter on two processors Automatic is level or
  ahead. A steady hopping round took 12.9 ms on two devices alone, 14.6 ms
  in Automatic and 13.6 ms without the audits (22.2, 23.7 and 22.7 ms on
  one processor with one device). The rest is paid once.
  The host-only rounds during setup and for each baseline took 0.65, 0.16
  and 0.30 s on two processors, and 0.97, 0.32 and 0.63 s on one. On eight
  processors and more, Automatic is the faster route in every row of the
  second table but one, where the two are level. The forced route has no
  host lane to finish the work if a device fails.
- **Devices mostly idle.** Sampled every 100 ms, each device was busy 14%
  to 33% of a run on average, with peaks of 35% to 60%, in Automatic and in
  the forced route alike. What holds the devices back was not separated.
  Candidates are the host's preparation of each group, the one tile at a
  time that a coordinating lane dispatches and waits for, and FP32 scoring
  that leaves the Tensor Cores unused. This is unrealized hardware benefit
  and no ceiling of the devices.
- **Exit.** The base binary crashed once at exit (signal 11) in the fourth
  session. Thirty further runs of the claimed rounds in each of the last
  two sessions, with one and two adapters, all exited cleanly.
- **False admissions.** Seven of 1,804 retained quiet captures reported
  DATA, with coherent maxima of 20.19 to 20.67 against the cutoff of 20.
  Two were CPU-only runs, and the others came from both claimed-rounds
  builds. They belong to this fixture with its detector off and not to an
  assignment. In the fifth session the flat maximum had a median of 17.7
  and a 90th percentile of 18.9 over 80 runs, and the hopping maximum
  stayed below 9.1 over 80 runs. The noise differs between runs with the
  same fixture seed.

<a id="later-sessions-of-the-coarse-scoring-rounds"></a>
**Later sessions.** The sixth to twelfth sessions found and removed further
defects. The
[notes](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#claimed-rounds-instead-of-planned-splits)
number them 12 to 22 and give each one's trace and measurement.

- **Sixth to ninth sessions, quota host.** The host's part of a device
  session now overlaps the device's next run, a session's ending is
  costed, and one stalled tile no longer outweighs a steady record. With
  an energy tile held for 250 ms on eight processors, no later round was
  host-only in 12 of 12 runs, where the earlier rules scored 4 to 7 of the
  next twelve rounds on the host alone in 11 of 12.
- **Ninth and tenth sessions, quota host.** Comparing standing-aside
  shares by whole rounds made the one-adapter hopping row 5% shorter, 2.97
  against 3.11 and 3.12 s for the two builds before it, in 7 of 10 pairs.
  The two-adapter rows read 1.5% and 2.4% longer than the build before,
  winning 9 and 7 of 22 pairs, which the sample does not separate from no
  difference. Rows on hosts without a quota did not change. Over half of
  those comparisons were ended by one slow round, and in 3 of 70 runs a
  record of one tile size left the second device on energy work alone.
  Both have rules now. Neither rule was measured on a quota host
  afterwards, because the later host's devices hardly score beside its
  processors.
- **Eleventh and twelfth sessions, 384 processors.** Waking lanes cost
  more with more lanes, in the worker pool and in the rounds, and the
  projection chooser repeated trials of routes that were 5 to 36 times
  slower than the best. Fewer lanes than the default ran faster there
  until those were removed. The default was kept. The table has medians
  in seconds for the 120 s capture in the twelfth session, which rebuilt
  the ninth session's final build ("before", 2 seeds) and the eleventh's final
  build ("dispatch", 4 to 6 seeds) beside its own ("waits and tail", 4 to
  6 seeds), with seeds alternating. The 27-processor rows are the same
  host restricted by affinity, with the default 54 workers.

  | Host, capture | Before | Dispatch | Waits and tail |
  | --- | ---: | ---: | ---: |
  | Whole host, flat, one adapter | 8.83 | 3.02 (2.76 to 3.29) | 3.04 (2.95 to 3.12) |
  | Whole host, flat, two adapters | 7.89 | 3.01 (2.65 to 3.12) | 3.09 (2.97 to 3.12) |
  | Whole host, hopping, one adapter | 20.12 | 4.83 (4.40 to 5.94) | 5.61 (5.37 to 5.71) |
  | Whole host, hopping, two adapters | 14.96 | 5.79 (4.87 to 6.21) | 5.24 (4.85 to 5.61) |
  | 27 processors, flat, one adapter | 4.42 | 3.37 (3.24 to 3.54) | 3.24 (3.18 to 3.28) |
  | 27 processors, flat, two adapters | 4.48 | 3.47 (3.32 to 3.50) | 2.86 (2.84 to 2.93) |
  | 27 processors, hopping, one adapter | 14.15 | 5.00 (4.45 to 5.19) | 4.81 (4.37 to 4.94) |
  | 27 processors, hopping, two adapters | 10.66 | 4.46 (3.72 to 5.08) | 3.39 (3.28 to 4.71) |

  The last column adds a waiting place for each lane of a round, the rule
  for the last units of a job on both sides, and the rules for surprising
  tiles. With two adapters on 27 processors a traced round's median fell
  from 12.3 to 8.6 ms flat and from 10.7 and 11.6 ms to 8.7 and 8.4 ms
  hopping. The three were not separated. Hopping rows hold the projection
  stage's first trials, which differ by a second between runs. A last
  build spaced a route's second trial, and its first trial in another
  shape, by what a trial costs. Over 8 seeds against the build of the last
  column, hopping on the whole host took 4.39 s (4.01 to 4.80) against
  5.34 s (4.38 to 5.70) with two adapters and 4.49 s (3.89 to 5.06)
  against 5.17 s (4.64 to 5.67) with one, shorter in 16 of 16 pairs. On 27
  processors it was level, 3.39 against 3.32 s, as was the flat capture,
  which makes no such trial (3.04 against 2.89 s, 2 of 8 pairs). After
  the session the estimate across shapes was reduced to the rows alone.
  The measured build also scaled it by the starts, which changes no trial
  in these runs. The twelfth session's builds are the ninth session's
  source archive `b5e60e774bc4206c` with overlays whose hashes are in
  `run30/hashes.txt` of the evidence directory, simulator binaries
  `ebf2e90a4de95689`, `3313406744005d28` and `1671bc760a74288f`.
- **What the whole host shows about devices.** With 162 lanes a round
  takes 6 to 8 ms, a coherent session's uploads took 6.4 ms, and the
  devices scored 0 to 6 of 508 coherent units a round. Automatic then runs
  as CPU only does: 2.74 and 2.96 s against 2.86 and 2.87 s hopping with
  CPU projection. Forcing all scoring onto the devices took 4.65 to
  4.76 s. On 27 of the same processors the devices scored every coherent
  unit. Hopping in Automatic stays about 1.5 s above CPU only on the whole
  host in a 120 s capture. That is device setup and the first trial of
  each projection route, 0.65 to 1.00 s for CUDA FFT and 0.75 to 0.95 s
  for Vulkan against 4.2 ms for an assignment on the processors. A
  reception pays them once.
- **Lanes on the whole host.** In the last two builds CPU-only hopping
  took 2.86 and 2.87 s with the default 162 workers, 2.79 and 3.08 s with
  54, 5.86 and 5.75 s with 16, and 4.37 and 4.28 s with 324, which is four
  times the quota.
  Before the dispatch defects were removed the same sweep read 8.39 s at
  the default, 5.59 s at 54 and 20.66 s at 324.
- **Checks.** The assignment test passed 4 of 5 runs on the twelfth
  session's host. The failing run had a compiler beside it, and the notes
  describe the block. The simulation test and the Vulkan parity test on
  both devices passed. Eight runs of each of the last two builds exited
  cleanly, as did 18 in the eleventh session. With the fortieth energy
  tile held for 250 ms a run passed in 4.43 s. Retained quiet captures
  that reported DATA: 4 of 581 in the ninth session and 1 of 411 in the
  tenth, with coherent maxima of 20.02 to 20.90 against the cutoff of 20,
  and none of 141 and 246 in the eleventh and twelfth.

Limits. Four server types were measured, three of them under a known
quota. Shorter rows
have one to three runs, and single runs on these servers differ by a tenth,
and by more on the 384-processor host. The
captures hold no signal, so these are unsuccessful acquisitions. Reception
probability was not measured. The 8 s quota row shows that Automatic costs
0.3 s more than CPU only where the whole search takes 0.4 s, because device
setup is not repaid. The rules for comparing shares under a quota, for a
record of one tile size and for a tile that spans a quota stop have
stand-in tests and no run on a host where they come into play. Open
candidates are in
[the notes](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#claimed-rounds-instead-of-planned-splits).
The traces and tables behind this section are in ignored
`local-evidence/matrix-assignment-2026-12-09/`. Remove that directory once
this change is reviewed and committed, or when a later measurement of the
rounds replaces these tables.

### Assignment regression audit on December 10

Review of `a8a2b118b30e` reproduced late device-only failover, unstable
worker admission during another receiver's initialization, and CPU
replacement results paying down the failed adapter's audit requirements.
The fixes keep worker admission stable for a round, hand late device-only
ranges to a surviving adapter, and qualify only committed device work.
Injected device, allocation, and worker-creation failures exercised the
production control paths with stand-in adapters. These are ownership and
completion checks.

Matched CPU-only replays on a Ryzen 5 PRO 5650U used two logical CPUs with
four software workers for the broad search and all 12 logical CPUs with 24
workers for held and configured profiles. Captures within a comparison
shared the same samples. All arms preserved public coverage, and the
configured arms delivered the same words and physical quiet completion.
The parent and original commit took 7.84 and 1.61 s on one 16-ordinal
hopping acquisition and 10.43 and 2.17 s for nonhopping. In two subsequent
draws, the original and repaired commit took 1.52–1.59 and 1.51–1.58 s
for hopping, 2.08–2.20 and 2.15–2.17 s for nonhopping, and about 0.077 s
for the held profile. Configured cases had small gains and losses.
An isolated 21-shift, 40-tone coherent case on six physical cores took
324 µs with one whole run and 135 µs split across the cores, with
bit-identical results. Production keeps both layouts and compares their
service where work is sparse enough for the distinction to matter.

Two full RTX PRO 6000 Blackwell Server Edition devices, each with 97,887 MiB,
ran driver 595.112.13 and CUDA 12.8 on an EPYC 9355 host. The mandatory
Vulkan checks on both devices passed banked energy and coherent parity,
valid-map ownership and fresh row uploads across calls. Within a banked
session, each row table uploaded once. On a matched Vulkan software
stand-in, the original energy scorer uploaded 32 MiB of rows for four
claims and the corrected scorer uploaded 8 MiB. The physical check
asserted the corrected byte counts and CPU parity.

On the physical host, two matched initiations with four workers pinned to
two logical CPUs processed 301,400,064 coherent word scores through sample
76,992. Both started with one capture prefix and scored a 28,000-sample
continuation in the same receiver. CPU projection isolated the assignment
changes. Original and repaired Automatic push times were 1.143 and 1.113 s
on the first capture, and 1.122 and 1.111 s on the second. The warm suffixes
were 0.272 and 0.265 s, then 0.271 and 0.267 s. Both devices executed real
work in every Automatic arm. Forced Vulkan scored the second continuation
in 0.115 s. These are two draws on one CPU/GPU allocation. They preserve
the measured wide-search gains and leave a difference in warm service
versus the forced route. The replays attribute completed work to physical
devices. They supply no duty-cycle or Tensor Core utilization measurement.

A separate matched replay on one logical CPU and one explicit worker
required GPU energy scoring and let the scheduler choose coherent scoring.
Original and repaired push times were 7.528 and 0.994 s. The original
routed no coherent work to Vulkan. The repaired receiver routed 281,788,416
of the 301,400,064 coherent word scores to the device. Coverage and receive
decisions matched. The host baseline for optional coherent scoring excludes
required device-only work. Its tile measurements remain useful, and it does
not learn a whole-round gain where there is no comparable complete baseline.

The matched native binaries have SHA-256 prefixes `fa34aa7f67dabb46` and
`3c4594d71c5e6038`. The audited source overlay used for the repaired
device runs has prefix `023ab9313d407753`. Earlier staged GPU comparisons
were invalid because an archive preserved old source timestamps and reused
compiled objects. The reported runs rebuilt the affected translation units.
RunPod confirmed termination of the disposable instance. It had no
persistent volume.

### Follow-up on coherent confirmation and short scoring rounds

The follow-up to `06ac12f0` accounts for exact host confirmation before
learning the value of a CPU/GPU scoring split. A stand-in route with a
winning dispatch lost against its host baseline once required confirmation
was charged. The test preserves the dispatch time, tile fit, and ordinary
host unit cost separately. A withdrawn device range contributes its
rescored host units to coverage.

Both full RTX PRO 6000 Blackwell Server Edition devices on the EPYC 9554
host ran Vulkan FP32 with driver 595.112.07 and 97,887 MiB each. The
64-tone near-flat fixture produced CPU score 31.9844 and device score zero.
Both devices requested exact confirmation. An eight-tone weak flat case
stayed below confirmation, and a 2,048-tone clipped and cancelling case
kept its admission on both devices. The suite also passed hop-local parity,
banked rows and map reuse. A CUDA 12.8 build with the same result layout
exercised compensated and bounded DFT, blocker fallback and quiet
certification on this hardware before the final scheduling changes.
[Numerical case and guard](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#coherent-scores-near-flat-word-powers)

With two pinned physical cores and four software workers, one traced
quiet hopping continuation spent 119 ms and 89 ms calibrating its 16-
and 12-start terminal scoring rounds on the CPU. The ordinary 32-start
rounds scored in about 7 ms. The shorter rounds now start from measured
host costs of the compatible wider shape. In two paired fresh-noise
captures from the same source geometry, warm service fell from
0.360 s to 0.170–0.175 s. Both builds evaluated 152,764,416 coherent
word scores in each continuation. The device share of that work rose from
143,130,624 to all 152,764,416. First-push plus continuation time fell from
1.621–1.633 s to 1.347–1.386 s. Forced Vulkan in the earlier comparison
took 0.137–0.140 s for the warm continuation.

Two active captures used the same broad hopping acquisition, 20-point
coherent cutoff and 10-point energy cutoff. CPU and both Automatic builds
recovered word 541 at ordinal 6, reached sample 91,776 and issued the same
physical quiet completion. Each Automatic comparison scored 269,939,712
coherent words. Whole-push time fell from 1.357–1.362 s to 1.317–1.337 s.
An initial control using a 13-point coherent cutoff admitted an earlier
noise word on the CPU. It was excluded from the timing comparison and
supplies a false-admission counterexample for that lower cutoff.

On one pinned Ryzen 5 PRO 5650U logical CPU, the 2,048-tone shift scorer
matched individual coherent scores bit for bit over 8, 16 and 32 shifts
in hopping and nonhopping. Three timing samples per route gave 3.5–3.8×
speedups for nonhopping and 3.8–7.6× for two-tone hopping. The nominal
cache targets are exceeded at the minimum SIMD width or word tile in these
extreme shapes. Nonhopping used 704 KiB for rung powers plus 128 KiB for
pair sums, and the 32-shift hop-local pass used 512 KiB total. These
are scoring measurements on a single logical CPU.

With 108 workers on the host's 54.4-CPU time quota, all four paired captures
scored on the CPU and produced the same coverage and decisions. Quiet
whole-push times were 0.419–0.446 s and 0.420–0.433 s for baseline and
candidate. Active times were 0.403–0.409 s and 0.376–0.401 s. On the local
5650U, matched CPU replays preserved broad hopping and flat coverage,
held-tone coverage, configured words and physical quiet completion.
Hopping timings varied across pairs, leaving local CPU throughput
indeterminate from those samples.

The four-worker device comparison pins CPU projection to isolate the
scoring change. Timings cover two quiet and two active inputs on one
allocation. Per-device receipts attribute useful scoring work. Sustained
service, hardware duty cycle, and field sensitivity require other
measurements. The matched baseline, active baseline and final receiver
binary hashes start `29e7aff057a71699`, `5501019acec2bad2` and
`2cb71d860ee854f0`. The measured source patch starts `0cc01f80d37dd2d7`.
The headless container used NVIDIA's EGL Vulkan ICD after its default
GLX ICD failed instance creation. The disposable Pod used container disk,
and RunPod confirmed its removal. [NVIDIA driver components](https://download.nvidia.com/XFree86/Linux-x86_64/595.99.02/README/installedcomponents.html)

### Bounded Tensor Core DFT qualification

The native INT8 route recovered the near-cutoff word and scored physical
quiet in the clean, even-bin blocker and odd-bin blocker captures. It
preserved the negative result with the off-bin blocker and impulse. The
matched clean capture used 128 bounded apertures with no conditioning
fallback. Each strong-blocker capture routed 64 apertures through cuFFT,
and both DATA and uncertain bounds used exact receive scoring. A
separate six-block noise-only check exercised certification with a raised
coherent cutoff. The tested draw certified all six quiet blocks. An earlier
draw with the ordinary cutoff required exact replay of both blocks and
preserved the reference decisions. Kernel profiling identified
`nvjet_sm120_bii_mma` for INT8 products. It did not measure Tensor Core
utilization.

In warm one-adapter replays with four logical CPUs and eight workers, the
rolling nonhopping case took 0.037 s with cuFFT and 0.046 s with bounded
DFT. The latter needed 12 exact confirmations. In the hopping geometry
the two routes took 0.250 s and 0.253 s, and all 12 bounded tiles certified
without exact confirmation. A cold cuFFT comparison had overstated the
matrix advantage. Automatic can measure the bounded route for eligible
warm groups, including its fallback cost. In an 8-ordinal, ±18.75 Hz hopping
replay with four workers, Automatic tried 640 cuFFT rows and 512 bounded
DFT rows. It certified one bounded tile, reached the same frontier as the
CPU-only run, and preserved its negative decisions. It took 5.54 s of push
time against the CPU's 4.74 s. The probe establishes automatic discovery,
with a measured service cost on this capture. The warm forced comparisons
remain the direct measurement of the projection alternatives.
[Numerical analysis](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#bounded-integer-leaves-in-production)

The representative verification for that run also covered the Ryzen 5 PRO 5650U
CPU with 24 software workers. A configured flat-path capture delivered DATA
and physical quiet completion. A 10-second, eight-ordinal unsuccessful
acquisition took 4.34 s complete at the stated wide thresholds (80 for both
scores). Local Vulkan enumeration exposed only software rendering. RunPod
offered the RTX 4090 through a future-availability subscription during
that run. The dual-device test pod used disposable storage
and was removed. The reciprocal scheduling path that prepares later FFTs
on Vulkan while CPU coherent scoring runs did not report work on these
captures. Its performance remains unqualified.

### Hopping and paired ready groups on desktop Ada

A December 9 native Release build from `6cd4f22e` plus the paired-group
and adapter overlay ran on a full RTX 4090 desktop (24,564 MiB, driver
595.112.07, CUDA 12.8.93). Both Vulkan and CUDA executed on the physical GPU.
The host reported an AMD EPYC 75F3, a 13.6-CPU cgroup quota and a 62 GB
memory limit. The GCC 13.3 receiver used four software workers pinned to two
logical CPUs for the matched timings. Two acquisitions used independent
cryptographic noise captures and all routing arms in each acquisition
shared its samples.
Both searches covered 16 ordinals over ±31.25 Hz in 49,504 samples. All
arms executed 150,700,032 coherent word scores, reached sample 48,960, and
produced no false DATA. Values are `Receiver::push` wall times in seconds.

| Routing | First capture | Second capture |
| --- | ---: | ---: |
| CPU, one group at a time | 7.39 | 6.92 |
| CPU, paired groups | 6.74 | 6.85 |
| Automatic, paired groups | 2.72 | 2.71 |
| Vulkan, one group at a time | 0.331 | 0.315 |
| Vulkan, paired groups | 0.272 | 0.268 |

Including receiver construction, the second capture took 6.94 s, 6.87 s,
2.73 s, 0.432 s and 0.398 s for the corresponding arms. Automatic scored
109,930,496 coherent word trials on Vulkan. An earlier routing configuration
took 3.23 s with 98,793,472 such trials on the device. Short-run timing
variation and a different noise draw limit that comparison. On a paired
configured test with an elevated energy cutoff, Vulkan and CPU recovered
the same two hopping DATA words and completed on the same scored quiet slot.
Direct Vulkan tests also matched CPU on changing hop phase, a final
singleton, a tie and a flat input.

An independent continuation kept the same receiver open after a 49,504-sample
calibration prefix, then pushed another 28,000 samples. The prefix took
2.70 s in Automatic and 0.292 s with forced Vulkan. The suffix took 0.276 s
and 0.298 s respectively. Both arms scored all 154,140,672 suffix coherent
word trials on Vulkan, reached sample 77,248, and published no DATA. This
separates the substantial first-push comparison cost from warm backlog
service on that geometry.

The CUDA bounded DFT now admits 128 apertures per chunk when the 24 MiB
workspace fits the measured cuFFT plan, with 64 as its smaller staging
shape. It queues each upload and its dependent kernels on the same stream
without a redundant wait. The Ada regression passed the clean and strong
blocker weak-word fixtures. A separate impulse fixture remained negative and
all six quiet tiles in the quiet check were certified. In a warmed two-ordinal hopping
replay, cuFFT took 0.065 s and bounded DFT 0.071 s. The latter processed
6,016 rows and certified all 12 ready tiles without exact replay. An
independent draw had the same ordering (0.075 s and 0.079 s). The route
remains eligible for Automatic's measured comparison with exact projection.
On a separate eight-ordinal hopping fixture, Automatic projected 3,072
rows through cuFFT and 2,048 through bounded DFT. Both bounded tiles
certified quiet and neither needed exact replay. The receiver reached the
requested acquisition bound without admitting DATA.
Nsight Compute identified the integer GEMM kernel but the host denied
performance counter access. These Ada runs do not measure utilization
comparable to the sustained 24-bit Blackwell appraisal.

Single-device forced Vulkan projection attributed 16,064 rows to the RTX
4090 UUID. Cold plan creation dominated that short run. A separate explicit
CUDA FP16 fine-search capture attributed 5,529,600 of 5,606,400 fine
coherent word trials to the RTX 4090 and reached DATA and quiet completion.
Native CPU-only checks covered group ordering, stale blind results, partition
boundaries and gaps. Temporary host stubs exercised four-device coarse and
fine dispatch, ordered output and failure recovery. Projection selection tests
exercised distinct solo routes and ranked combinations. These control checks
do not qualify physical multi-device throughput. This run could obtain one
RTX 4090. The previous two-Blackwell result applies to the previous coarse
implementation. Three or four physical GPUs, cross-stage contention, laptop
RTX 4090, RTX 4060 Ti 16 GB and integrated GPU service remain unqualified.
RunPod confirmed removal of the disposable RTX 4090 instance. It had no
persistent volume.

### Hosted Matrix GPU check

On December 10, the zLab checkout worker ran with Vulkan on two full RTX PRO
6000 Blackwell Server Edition GPUs (97,887 MiB each, driver 595.112.07).
The host exposed an 81.6-CPU quota and the receiver used 162 software workers.
The 6.25 Hz two-copy HF Typical control recovered `fox` and scored quiet
completion in 0.304 s. It recorded 40 CPU assignments, zero GPU assignments,
and deferred accelerator initialization. The worker saw utilization from both
GPUs.

For the broader case, load this link command in Console and enter `fox`.

```sh
./datapump-gui --modem matrix --tx-power 1mW --path-loss-db 100 \
  --noise-dbm-hz -174 --extra-margin-db 3 --oscillator crystal \
  --rf-oscillator baseband-clock --spread-preset none --waveform 62.5 \
  --shift 0 --carrier auto --oscillator-environment auto
```

Enable Developer mode, then choose Flat, Blind and Coarse in Matrix Simulation.
Set arrival offset to 18.037 s and block E/N₀ to 43 dB. Use a 31.25 Hz carrier
search radius, ±100 ppm receiver clock trials and ±0.08 Hz/s drift trials.
The injected errors were 17.2 Hz carrier, 50 ppm clock and 0.04 Hz/s drift.
This one-copy profile starts with more than 18 seconds of unsuccessful search
before DATA. Set the quiet-slot count to one.

| Compute | Receiver time | CPU assignments | GPU assignments | Peak sampled GPU busy |
| --- | ---: | ---: | ---: | ---: |
| CPU only | 33.050 s | 16,621 | 0 | 1% |
| Automatic | 32.200 s | 16,652 | 334 | 1% |
| GPU only | 47.002 s | 12,093 | 10,212 | 2% |

Each arm recovered all three words, scored physical quiet, and evaluated
5,849,459,712 coherent word scores over about 20.1 s of input. The arms used
independent fresh background noise. The Automatic GPU total included 167
energy, 164 coherent and three projection assignments. GPU only moved all
energy assignments to Vulkan. Projection and most coherent work remained
on the CPU. Device-wide utilization, queried every 200 ms, stayed low.
All three arms took longer than the 20.1 s of input. The timings cover
one fresh draw per setting. Speedup, sustained service and Tensor Core
activity require separate measurements.

A second two-GPU pod verified the updated hosted footer and Processing
readout. The short control displayed a measured trace before adapter
selection. A repeat of the broad Automatic run recovered and closed in
30.838 s. Processing reported 169 GPU assignments on one physical adapter
and 166 on the other. Device-wide utilization peaked at 3% and 2%.
Removing clock and drift errors and their affine trials gave a separate
Automatic result of 2.612 s with 19 GPU assignments across both adapters.
In that run the hosted worker reported a `cudaGetDevice` failure for its CUDA
projection attempt and used CPU FFT. Vulkan scoring continued. This is
consistent with the hosted worker's documented CUDA discovery limitation.
RunPod confirmed termination of both test pods.
