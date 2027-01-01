# Shared GUI contract

The FLTK and Rev adapters consume the same toolkit-neutral application state,
field declarations, actions, document records, and presentation data. Application
code owns modem workflows and declares each control's value, options, and
availability; adapters own native widgets, drawing, file choosers, and platform
services. Keep user-visible values and actions consistent across adapters.
See [GUI architecture](gui-architecture.md) for shared-code structure.

## Modems and current availability

The Modem dropdown offers **Screensaver**, **Fast Modem**, **Satellite Tunnel**,
**Matrix Modem**, **Satellite Matrix**, **Legacy Modem**, **Satellite Radiotellegraphy**,
**Legacy Monitor** and **Satellite Predictions**, in that order. Developer mode
inserts [Virtual Transceiver Recording](virtual-transceiver.md#supervised-recording)
immediately after **Legacy Monitor** on supported native Linux builds.
**Satellite Predictions** still immediately precedes
[Satellite Recovery](satellite-recovery.md), the last Developer mode choice.
Turning Developer mode off from either developer page returns to Screensaver.
It cancels recording and clears consent, or stops recovery and disarms probes.
Recovery owns its own exclusive radio session only while a live search is running.

Hover over a disabled transmit button to see what prevents transmission.
For example, Legacy satellite operation set to **Voice** requires **Morse / data**
to send text. The current reason comes from the same checks that govern the
action and appears before any permanent help. Changing settings updates the
reason without enabling a blocked action or interfering with cancellation.

**Satellite Predictions** manages the shared catalog without opening audio
or operating the radio. Entering it releases the passive Tunnel receiver.
First finish or stop an active Tunnel send, probe run or test, or cancel
an armed Matrix transmission.

* **Files** shows the shared directory and one row per spacecraft. Import
  from a local file or paste. **Save predictions** keeps the staged orbits,
  the latest applied station and eligible live observations from Matrix,
  Legacy and Satellite Tunnel together. The button works even with automatic
  saving off. **Reload predictions** discards staged imports and Matrix
  station edits and refreshes the shared parents. It does not clear the
  stopped Tunnel receiver or unapplied Legacy edits. See
  [what the review and save include](matrix-satellite.md#save-reload-or-undo-changes).
* **Satellite Matrix** selects which signals Matrix and Legacy survey during
  passive maintenance. **Reset Matrix learning** acts on the indicated live
  or simulated source. Tracking and message operation stay on the modem pages.
* **Satellite Tunnel** sets RX scan and optional probe settings. Return
  directly to Tunnel to listen. Only **Start probes** authorizes probe
  transmissions. **Stop probes** returns to passive reception. Leaving
  the two modes for another modem disarms probes.

Ordinary launches default to **Screensaver**, which shows the
[satellite views](#satellite-maps-and-antenna-pointing) and next 24 hours
of passes without opening audio or radio devices. **Orbit** defaults to
**LEO**. Choose **GEO** for geostationary satellites or **LEO Tunnel**
to add Tunnel spacecraft to the full LEO list. A spacecraft listed by
both services, such as the ISS, appears once. These filters affect the
map and pass list. The world map shows global positions even when the
station has no local pass. Changing orbit
clears the highlighted satellite and pass without changing any modem settings.
Screensaver uses the station and minimum elevation applied in Legacy. A fresh
launch uses the locally saved station, falling back to Cedar Park, Texas.
Selecting a satellite highlights it. Selecting the selected satellite again
clears the selection. Selecting a pass previews its peak. Use the timeline to
browse the next 24 hours or return to live time.
Screensaver defers device discovery until a modem is selected.

**Simple mode** on Screensaver starts unchecked. Checking it turns off
Developer mode and the Matrix Helper carrier, resets Matrix clock and audio
error settings to their defaults and hides these controls. It also hides
Satellite Matrix, Satellite Tunnel and Satellite Predictions. The Legacy
satellite view stays available. Uncheck Simple mode on Screensaver to restore
the standard controls and pages. Developer mode and the Helper carrier stay
off until you enable them again.

The **Automatic File Saving - Satellite Predictions and Web of Trust**
preference is on Screensaver. It starts checked on every launch.
**Uncheck it before choosing a modem to keep updates in memory.** Changing
the box on Screensaver never writes files. Selecting a modem while it is
checked saves eligible [passive prediction updates](matrix-satellite.md#save-reload-or-undo-changes)
and [accepted Legacy public keys](legacy-modem.md#sign-text-and-exchange-public-keys)
already in memory and enables future saves. Returning to Screensaver pauses
saving and leaves existing files in place. A direct launch into a modem
stays memory-only until the operator visits Screensaver and explicitly
chooses a modem with the box checked.

Automatic saving leaves Legacy key reception and offer approval under
separate controls. It excludes received messages, attachments,
signatures, trust decisions and sender metadata. The optional
[GNSS-community file](legacy-world-map.md#optional-gnss-community-file)
has its own independent permission.

[Satellite Tunnel](satellite-tunnel.md) opens directly on Satellite with
**Live audio** selected. Developer mode adds a separate Live / Test page.
The shared source also defaults to Live audio in hardware-disabled
sessions, where it shows as unavailable. Select **Simulation** explicitly
for offline testing. Switching pages preserves the selection.

Live Tunnel starts passive reception automatically once the previous
modem releases its devices. Reception resumes after a send or cancellation.
The shared row defaults to **IC-7100 USB** with paired audio, mode, dial
and fixed-channel Doppler scale. Target selection determines the channel.
[Manual reception](satellite-tunnel.md#continuous-reception) runs continuously
on the selected audio input, independent of predicted pass times. The
operator supplies the dial and tuning. Manual cannot transmit, collect
orbital measurements or scan for time codes. Leaving Tunnel releases the
receiver.

The Tunnel waterfall shows post-gain TX audio during an uplink, isolated
from reception. The full map shares the globe, planetarium, rotation and
directional zoom controls. See [Tunnel map use](satellite-tunnel.md#station-and-map).

Tunnel and Matrix offer **Full Map and Coordinates** with independent
**Uplink (Self)** and **Downlink (Other)** presets and map placement.
All operators can edit both sites' coordinates on these full maps and
Self height on Matrix. These maps and the Legacy full map offer a Self
uncertainty radius, initially 5 miles. Escape closes the map and cancels
a pending placement. The most recent applied Self location and radius
follow the operator between Matrix, Legacy, Tunnel, Screensaver and
Recovery. A right-click station choice in Recovery and an applied Legacy
GNSS fix also update Self. Matrix and Tunnel share Other independently,
including a clear. The other satellite maps display this marker.
Unapplied coordinates remain local to the editor. These choices use
session memory. **Save predictions** keeps the applied Self station in
the existing prediction files.

For LEO broadcasts, **Other** filters the window chosen at **Self**.
Both [Matrix](matrix-satellite.md#set-a-reception-area) and
[Satellite Tunnel](satellite-tunnel.md#automatic-target-schedule) skip a
pass that misses the selected site or area. The receiver location cannot
change the opening, waveform or duration within a pass. Approval binds
the chosen window. Local listening is independent of Other.

**Decode echoes** on Satellite works with Developer mode off. An idle
poll preserves the operator's choice on this page. Leaving the page while
idle or monitoring passively, or changing the source, clears it. **Record
pass** and **Show simulated RX** are separate switches. All three start off.
Passive SONATE Auto tests Sensitive, Balanced and Rapid independently.
Echo decoding uses the approved transmit profile. Only verified pages
enter the inbox. See [field planning](satellite-tunnel.md#sonate-field-profile-and-reply-planning).

**Packet callsign** is required to send, including noise and probes.
It sets only the outer packet address. Tunnel can use the local Web of
Trust identity even on direct startup. A public key alone cannot supply a
packet address. Editing or clearing the packet address overrides inference
for this session. The message draft retains its own text and case.

Tunnel's controlled IC-7100 receiver defaults to **IF 12 kHz** for its wide
passband and direct-reference searches. USB-D and inverted IF are explicit
options in the shared **RX scan** selection under **Satellite Predictions →
Satellite Tunnel**. Scheduled SONATE-2 transmissions still switch to the
paired FM-D uplink and return profile. The live waterfall adds new history
at its normal row height and scrolls it into view as history fills.

The **Auto schedule** list on Satellite and Developer **Live / Test** controls
which services Auto may choose for a transmission. Rows toggle between ON
and OFF, starting with SONATE-2 enabled and both ISS ARISS bands disabled.
The list is session-local. A concrete **Target / tracking** selection
overrides the list, while passive tracking and reception remain available for
all supported relays. The transmission preview resolves Auto to a concrete
eligible relay and shows the window in station-local time and UTC. The
scrollable outlook gives the local peak time and elevation for each pass
in the next 24 hours, including low passes below the 5° operating mask.
Scheduling can be approved while the IC-7100
is disconnected. The approved job waits for shared station ownership and USB,
then skips expired scheduled slots. Clock changes and bound receiver identity
changes require a new review. Cancel disarms an armed job. The interface
displays actionable reasons when transmission prerequisites are missing.

Live IC-7100 reception collects inter-pass terrestrial
clock evidence when Screensaver Auto clock is enabled. See the
[probe controls](satellite-tunnel.md#optional-active-probes) for prior
quiet-pass confirmation and authorization.

Fast, Matrix and Legacy open their respective Consoles. Satellite Matrix
opens Matrix Satellite and Satellite Radiotellegraphy opens Legacy Satellite
using the corresponding modem's settings and controller. An explicit
simulation or Matrix launch still starts Matrix. Each modem retains its own
controller and drafts. Entering Screensaver releases active radio and audio
control, cancels pending transmissions including scheduled Matrix sends,
and closes the separate monitor.

Legacy Monitor opens or raises the separate monitor. Show the choice for
one second while the active modem and page continue unchanged. From
Screensaver, open Legacy Console as well so the monitor can operate. An
explicit modem selection supersedes the confirmation. Mode changes and
pending key loads preserve active intent without starting a session with a
different key. Robust Modem is retired. See the
[retirement record](robust-retirement.md).

### Satellite maps and antenna pointing

**Screensaver**, **Satellite Matrix** and **Legacy Modem → Satellite**
share the following views. Changing the projection leaves the radio alone.
The outlined clock in the upper left shows the station time at the
displayed instant, including during a preview or simulation. It uses
`YYYY-MM-DD HH:MM:SS TZ` and the [offline time zones](../_ref/satellite/Astra-6.3/station-time.md)
with UTC as a fallback.

* **2D map** shows the world. **2D zoom N** through **2D zoom NW** put
  the chosen compass bearing at the top. A compass rose shows the other
  directions. The view centers on the active satellite's subpoint, or
  the highest satellite in the view if none is active. The central map
  disk covers about twice the projected footprint area when available.
* **3D globe** shows a full orbit ahead. Drag to rotate. Color displays
  give a subtle red/cyan stereo effect, with red over the left eye.
  Screensaver alone offers **Terrain** at 1×, 10× (default), 25× and 50×.
  During a drag, the globe samples a coarser Earth and keeps tracks,
  labels and selection at display resolution. After 140 ms of stillness
  it restores stereo and relief. Screensaver refreshes the stationary
  live globe every five seconds and the sky or a playing preview every second.
  The relief comes from a coarse sample of the offline elevation data.
  Radial profiles fill the slopes from the visible face to the limb.
  Exaggeration changes the drawing only. It has no effect on orbital
  altitude, visibility, Doppler or the station height.
* **Planetarium** looks out from **Uplink (Self)**. Set Self at the
  antenna on a geographic view. Drag horizontally to turn and vertically
  to look up or down. **Rotate** also offers **Face north**, **Zenith**
  and **Follow satellite**. Follow starts on the active satellite if
  visible, otherwise the highest visible one. Dragging releases it.
  The default view puts the horizon about 19 pixels above the bottom
  across the entire width, leaving room for compass bearings. Looking
  higher or following a high pass can move the horizon out of view.
  True azimuth increases clockwise from north. The compass ticks sit on
  the geometric horizon and the dashed arcs mark 30° and 60° elevation.
  Each visible satellite shows its own azimuth and elevation alongside
  its approach and the path ahead. The lower-left readout gives the
  direction the camera is facing.

  The [Sun and phase-shaded Moon](../_ref/satellite/Astra-6.3/planetarium-bodies.md),
  [bright planets](../_ref/satellite/Astra-6.3/planetarium-planets.md)
  and [star patterns](../_ref/satellite/Astra-6.3/planetarium-stars.md)
  follow the displayed time and station. Mercury, Venus, Mars, Jupiter
  and Saturn appear in warm white when above the horizon and bright
  enough for the simulated twilight. Stars appear once the Sun is
  more than 5° below the horizon.
  The disks are enlarged for recognition. The sky omits refraction,
  local obstructions and weather.

**FT rating** shows historical popularity beside each satellite in
Screensaver and Legacy pass forecasts. Legacy and Matrix satellite lists
use the same ratings. **FT High** and **FT Med** indicate high and moderate
activity. **FT Low**, **FT Rare** and **FT V Low** flag intermittent,
sparse or very limited activity. **FT N/A** indicates no applicable FT
path for the listed service. **FT ?** indicates missing evidence.

Where the [December 2026 survey](../_ref/satellite/Astra-6.3/ft-pass-popularity.md)
provides a count, **FT/run** shows average completed FT4 contacts per
reported run. For example, RS-44 had 402 contacts in 31 reported runs,
shown as **13/run** in compact forecasts. Silent passes are absent and GEO
runs can be much longer than LEO passes. The ratings are bundled offline
and have no effect on scheduling or power.

**World Map PNT** keeps its own geographic projection for received reports.

### Shared transceiver controls

**[Virtual transceiver GUI scope](virtual-transceiver.md#gui-scope).**
Limit additions to the host and guest choices in **Radio control** and
time acceleration, added noise and terrestrial spread in this row. Hide
spread for satellite tuning. Keep the host's **Acc** and **Skip to satellite**
available when a send is scheduled, armed or keyed. **Reset** is the first
command in **Acc** and returns the group to system UTC at 1×. Selecting
**1×** alone preserves the timeline. A transmitting host can still launch
a guest. Keep station changes locked and the guest clock read-only.
While virtual, **Audio device** selects the local RX and TX monitor output.
Its momentary [Bug action](virtual-transceiver.md#copy-a-virtual-bug-report)
copies metadata and restores the display without changing the device.
Defer speaker discovery and opening
until an operating modem starts. Screensaver releases the local speaker
and cancels any pending reopen while retaining the selection and shared
clock. During operation, keep the monitor audible at 1×, 2× and 6×
even between modem capture sessions. Show muted output at faster
rates and retain the device for resumption. Keep monitor gain and playback
rate adaptation independent of the modem and of transmitted RF. The sole
exception is one
**Virtual Transceiver Recording** entry with its own page, available only
in **Developer mode**. Preserve the interface of every existing modem.

Refresh visible satellite maps, globes and sky views at least once per
second while time advances. A released timeline preview moves with elapsed
station time, including achieved virtual acceleration. A drag holds the
selected time. Previewing does not change the operating clock or tuning.
In Satellite Tunnel, keep globe and sky rotation available throughout
an armed send. Preserve the original drag coordinates across repaints.
Use the same pan events as Screensaver. Each press replaces the anchor
without moving the camera. After a drag the adapter may send no release.
A stationary click in Planetarium does nothing. Site picking is available
only on geographic maps and the globe.
Changes to station coordinates still require an editable station.
Keep visible waterfall rows across simplex turns. A completed local page
returns to passive receive with an empty editor and no pending retry.
Matrix Console, Matrix Satellite, Fast Console and Satellite Tunnel clear
the submitted text only after successful local playback. A different draft,
unrelated text during a file or noise send, and text from interrupted
playback remain available. A later rig cleanup fault must still be shown.
Only the operator can initiate a new transmission. Remote delivery
never controls the local send state.

The row between the modem selector and the tabs controls the station.
Changing the visible modem and changing the station owner are separate
actions. Use **Radio control** and **Radio mode** to select manual or
direct tuning and a sideband or mode. **RF shift (Hz)** accepts bare
hertz or a frequency with units. **Baseband osc.** and **Shift osc.**
describe oscillator uncertainty for the modem models. These are distinct
from Legacy's named **Dial presets**. Selecting **IC-7100 USB** sets
**Free-run** at baseband and **IC-7100** at RF. The radio's RF rating
does not specify the USB sampling clock. The menus still allow wider
error allowances for a less stable peer. Tighter choices remain visible
in grey. A [recent calibration](legacy-clock.md#oscillator-declarations)
can qualify only for classes offered by Radio control. The IC-7100
already sets the tightest available hardware limits.
**Developer mode** adds **ATS Mini V4 (unsupported)** to **Radio control**
for manual tuning. Data Pump cannot control the ATS hardware. Turning
Developer mode off returns a selected ATS profile to **Manual**.
The profile uses a free-running audio clock and a ±20 ppm local RF
allowance. Its [guided WWV check](legacy-clock.md#ats-mini-v4-wwv-guide)
can temporarily enable the IC-7100 RF declaration on the measured USB
interval in Legacy and Matrix Console. Fast keeps its native allowance.
This profile supplies no satellite or transmit control.
Manual control leaves the model choices unrestricted. A Matrix satellite
plan supplies its own models. An active tracker supplies its own dial and
mode. Check the radio's readback before using PTT.

The IC-7100 USB receive preference follows you between modems for the
session. It appears as **Fixed RX** in Legacy and Matrix, and as
**Satellite RX** when [Fast follows Legacy satellite tuning](fast-mode.md#fast-satellite-reception).
On fixed Legacy and Matrix Console dials and on Fast satellite DATA channels,
**Auto** (the default) uses ordinary demodulated audio. **Force WideIF**
selects the 12 kHz IF over USB. This puts the receiver and speaker in FM FIL1.

Legacy and Matrix satellite data reception uses WideIF with either selection.
This includes Matrix Console following Legacy satellite tracking, passive
Matrix Listen, Search, Beacon and prediction maintenance.

Legacy voice, FM and AM reception, time-station measurements and fixed
Fast operation keep their normal audio paths. PEP calibration and transmit preparation use the
radio modes required by those operations. Tunnel retains its own scan selection.
WideIF needs a paired 48 kHz input usable through 19.5 kHz. The row shows
the requested mode and logical dial. Check the radio status for the actual
receive path. Switching Fast between SSB audio and WideIF resets incompatible
receiver history and preserves the selected satellite frequency. On
fixed-frequency Console, changing Fixed RX discards incompatible receiver
history and IF-only tuner offsets.
The control is locked during a scan, a transmission or an armed Matrix pass.
It never changes the agreed waveform, power
declaration or the operator's oscillator settings.

**Audio device** sets the ordinary modem input, monitor source and playback
path. **Developer mode** reveals **Channels**. The selection survives hiding
the control. **Left** and **Right** select the corresponding
input and output where available. A single input supplies the mono
receiver either way. **Stereo** plays on both outputs and receives on the
first input. Direct IC-7100 control uses the paired USB codec, with first
input and stereo output. If pairing fails, wait for that device and never
open the system microphone as a substitute. Preserve the manual choices
for release. Practice and live loopback follow the manually selected
audio device by default. A separate output override allows local speakers
or a physical loopback cable without changing the receiver input.

**Satellite Tuning** is on the modem selector row, immediately to the
left of **Clear received** or **Cancel Matrix TX**.

| Satellite Tuning | Station behavior |
|---|---|
| **Auto** | Legacy Satellite follows its own target. Ordinary Console operation uses the fixed dial. Entering Matrix Satellite selects the Matrix owner. |
| **FORCE: Matrix Modem** | Matrix Satellite runs its pass selection and any armed send. Switching to Legacy keeps that owner, with Legacy observing the same capture. Fast and the Matrix Console pages cannot select this owner. |
| **FORCE: Legacy Modem** | Keep the Legacy satellite selection and tracking while using another page, including Matrix Console or Fast. Those modems can use the paired audio with operator keying. They do not acquire a Matrix pass reservation or automatically key the Legacy rig. |

The menu's dimmed **Offset frequency** line shows the current signed
offset from the nominal downlink center. A dash means the current
position is outside the editable scale. On a tunable strip, click the text
area, replace the value with a whole number of hertz and press **Enter**.
The closed, unfocused field shows the tuning owner. Editing the
frequency keeps that owner.
Only Enter applies a draft. Automatic scanning can move the needle while
you type. A deliberate retune, target change or transmit lock discards
an unfinished edit. See the [tuning examples](matrix-satellite.md#satellite-tuning-bar).

While Legacy observes Matrix, a scheduled transmission **remains armed**.
Show **Cancel Matrix TX**, inhibit competing Legacy sends and lock tuning
during the reservation. Returning via **Satellite Matrix** preserves it.
Use **Cancel Matrix TX** before changing the owner from Legacy.
Switching to Fast or to a Matrix page using Console settings releases the
Matrix scheduler. Opening the detached **Legacy Monitor** alone never
changes ownership. No received message can arm a send.

Outside satellite operation, Developer mode exposes the editable
**FHSS Lower** and **FHSS Upper** [Matrix hop offsets](matrix-modem.md#matrix-rf-hopping).
When a satellite owner supplies tuning, suspend hopping and show
**Gain (dBi)** beside the oscillator selectors. Legacy, Matrix and Tunnel
share the selected value. **Auto** is the default. Preserve explicit
whole dBi from **−12** through **+40** when changing owners. Legacy
displays numeric 0 dBi for Auto and restores Auto on returning to
Matrix or Tunnel. QO-100 **Same** also uses 0 dBi for Auto. Lock the
field during an armed Matrix send. Ordinary fixed-dial operation has
no satellite gain control.

Matrix LEO and Tunnel classify the declared gain on each ground leg.
**Auto** resolves to **0 dBi**. Every value through **5 dBi**, including
zero and negative values, keeps its gain and uses the
[installed vertical model](matrix-satellite.md#antenna-gain-and-station-loss).
Higher values describe net directional gain toward the spacecraft.
Matrix **Peer RX gain → Same** follows the shared selection. An explicit
receiver model or gain overrides only the receiving leg. Apply the same
planning choices on virtual radios. None of these controls detects the
attached antenna or enforces a transmit limit based on its gain. Operators
choose a suitable fixed or automatic PEP limit for their station and path.
QO-100 is not supported for IC-7100 transmission.

Give the remaining width to the
[satellite tuning bar](matrix-satellite.md#satellite-tuning-bar).
There is one bar and one tuning owner, including when another modem
observes. Use the full row height for the plot. Keep the lower edge clear
while pointing. After 400 ms away show the advisory there for two
seconds of wall time. Re-entry hides it. On linear relays, drag and
wheel gestures select downlink in the top third and uplink in the bottom
third. A middle-third gesture moves both by the same displacement along
the downlink axis, preserving any split. When split, place the downlink
on the cursor at the initial middle press, before the first motion event.
Keep the starting choice throughout the gesture. Double-click restores
automatic pairing for the original operation. Honor a platform
double-click even if the first click has already recalled a preset.
Resolve clicks, drag coordinates and wheel steps against the displayed
satellite and owner. Reject stale input after a selection change.
Resolve the FT marker, snapping, hover and automatic Legacy search from
the [same preset and downlink placement](../src/gui/satellite_ft.hpp).
A preset recall restores Auto. Typed offsets remain exact. Within a
continuous passband, wheel steps move the chosen half along the scale by
100 Hz per step at every plot width. Reserve snapping and preset recall
for clicks and drags. Keep the receive reference on relative moves.
Use the same fixed IC-7100 acquisition extent for drawing, hover, dragging,
clicks, wheel and exact entry. Areas outside a paired passband are
receive-only. Keep the nominal edges and the QO-100 center guard visible.
Render the nominal FT dial and Matrix search bounds from the current tuning owner.
Show the nominal Matrix Auto forecast on Legacy as well. Distinguish the
forecast from the applied carrier and tone ranges.
Receive calibration, converter shifts and Doppler stay off this scale.

### Legacy operation

Legacy has **Console**, **Satellite**, **Templates**, **Web of trust**, **World Map PNT** and
**Frequencies** tabs. **Developer mode** adds **Morse practice** and **Sim / Live**.
[Legacy Satellite](legacy-modem.md#live-satellite-operation) shares the
draft, waterfall, receiver and monitor with Console. Console optionally
uses **IC-7100 USB** to follow RF Shift without changing RF power. With
**Auto**, Satellite takes exclusive tracking control with the paired USB codec and shows its
own live map. Its full-window and tab views share the same projection,
camera, station and satellite. Escape returns from the expanded map.
Legacy, Matrix and Tunnel keep a horizontal time scrollbar below each satellite map and
globe, including the expanded view. The shared cursor for each modem
previews 24 hours of orbital geometry and day/night shading without
advancing the receiver, scheduling a message or tuning the radio.
A drag holds the selected time. Release away from the receiver marker
starts playback from that instant. With a virtual radio it advances by
the actual elapsed virtual time, including slowdown under load. Physical
radios and standalone simulations use wall time. Release at the marker
to follow the receiver. This applies
to Screensaver, the compact maps and their full-window counterparts.
Legacy and Tunnel follow live time at the left edge. Matrix also retains simulation
history and provides **Follow receiver** to return from either direction.
Legacy's **Satellites** and **Passes** rows share a second line for
[pass-start and receive Doppler uncertainty](legacy-modem.md#live-satellite-operation).
The first list uses the ongoing or next local pass. The second uses each
listed window. Both stay on the live forecast clock during a map preview.
**Pass list** defaults to **All passes**, including passes outside the
current radio selection. **Match radio** restricts the list to the active
operation and any pinned target. This display filter never retunes the
radio or changes which satellites are eligible for tracking.
The mouse wheel over the satellite list scrolls its rows. If all rows
fit, the enclosing page can scroll. Neither action should seek the
waterfall history or scroll another editor.
Both views continuously search for FT4 and FT8. Place the shared
**FT4/FT8 Intensive** checkbox immediately left of **GPU**. Keep
Legacy Console, Legacy Satellite and Matrix Satellite synchronized
when a modem is hidden. Legacy uses its GPU checkbox for live and
historical FT candidate search. Matrix FT searches stay on CPU.
Preserve the full distress warning if it needs the header space.
Under **Auto**, entering Legacy Satellite starts passive tracking unless
the operator explicitly stopped it.
[Templates](legacy-modem.md#quick-diagnostic-templates) shares the originating
Console or Satellite operating context, including the draft, history and FT slot.
**Use CQ** and **Use 73** replace only the draft, with no routing change,
slot reservation, automatic reply or transmission. Leaving satellite
operation cancels the Legacy live send and releases the station.
Never transfer an outstanding request
to another relay, a future pass, Console audio or practice playback.
Legacy Console, Templates and Satellite share one **FT TX slot (UTC)**
selector for FT4 and FT8. Honor the chosen parity in the preview and
reservation on direct radio, manual audio and live loopback. A change
of view cannot transfer a reservation between tuning owners. Only the
active satellite context offers recent signal tuning suggestions.
Date received periods from the original audio. Keep any suggested reply
parity in the filtered RX transcript. Received data never selects TX timing.
Freeze the chosen period on Transmit and retain the draft on a missed
handoff. Distinguish local playback completion from the generated echo.
Report the actual release outcome when tracking stops, including uncertainty
if the original radio settings could not be recovered.
**Frequencies** also owns a [receive-only scan](legacy-modem.md#scan-the-ic-7100).
Require an explicit start, keep presets editable while stopped and
never carry a scan across page or modem changes. Dwell starts with
verified tuning and capture. Keep the same paired USB identity across
fixed-dial and satellite handoffs. Neither scan path can arm playback.
Voice uses the radio's microphone and physical PTT. Show confirmed tuning
separately from predicted visibility. Keep direct digital audio drive
independent of RF power. A muted USB modulation input allows reception
and inhibits software keying. Preserve manual volume and higher mixer
levels. [Satellite Auto](matrix-satellite.md#transmitting-under-direct-control)
uses the smallest whole RF POWER step meeting the target up to the band
limit. Fixed wattages retain their ceiling. Apply the linear or FM-D
reference according to the physical exciter. A playback-only borrower
cannot key the rig. Release a borrowed mixer setting after PTT using the original
device handle. Distinguish zero indicated output from a missing sample.
The default **Simulation** runs the Morse suite offline and keeps Console
transmission simplex. **Live loopback** changes the Console action to
**Run loopback**. Start playback only after input samples arrive. Keep
receiving from the selected input throughout playback and drain. Display
locally generated text in dim orange and keep it separate from decoded input.
Clicking the world map toggles a full-window view with the same report
selection and filters. Escape also returns to the normal layout.

Waterfalls mark a stop with a five-pixel red bar across the plot (white
in monochrome). When capture resumes, a measured interruption shorter
than one second leaves a one-pixel line. Exactly one second, longer gaps
and gaps of unknown duration keep the five-pixel bar. Use the first stop
report and the first fresh row, or the missing samples on a continuous
sample clock. Keep that width with the history when scrolling and
resizing. A repaint or an uninterrupted tab change creates no marker.

Turning Developer mode off on either developer page releases the key, stops playback and returns
to **Console**. On [Morse practice](legacy-modem.md#morse-practice), the
focused main window routes unmodified arrow presses and releases to the
shared keyer before widget navigation. Editable text keeps normal arrow
navigation and spaces. Clicking the practice waterfall returns the arrows
to the keyer without sending a mark or retuning. Drop repeat presses, accept a held
key's release even if modifiers change, and cancel held and inverted keys
on focus loss. Never install a desktop-wide shortcut. The alphabet test
shares the practice pitch and output.
The [Morse suite](legacy-modem.md#test-the-morse-receiver) defaults to
silent accelerated **Simulation**. **Live loopback** uses the physical
practice output and Console input. Each displays decoded audio separately
from sender progress. A new speed or All command clears the previous log,
decoded readout and totals. **Test to Fail** repeats the selection under
fixed settings and keeps failed cases from that event. Leaving the page
cancels simulation or playback and stops collection.
The selectable **Test log** remains available for explicit **Save log**
to a new file. The save request freezes a snapshot of the displayed text.
**Modulation** starts with separate BPSK and QPSK groups, each ordered
31, 63, 125. Group headings cannot be selected. **RF shift (Hz)** in
the shared row edits the external dial. Each entry under **Dial presets**
identifies one dial even when several stations
share it. Frequency, callsign, signing identity, draft, receive policy and
trust handling belong to the shared controller. The
[Legacy guide](legacy-modem.md) describes the visible behavior.

Legacy **Transmit** and **Ctrl+Enter** share the
[distress review](legacy-modem.md#review-a-possible-distress-call).
Check the operator's text before queuing audio. The full-window overlay
blocks background controls while reception continues. The draft is read-only
there. **Edit message** and Escape preserve it. Require three fresh checks
and an explicit **Transmit now** action for one reviewed transmission.
Retire the overlay generation on dismissal so delayed callbacks cannot
authorize a later draft. Keep this warning specific to potentially confusing
calls. [Vance et al.](https://www.usenix.org/conference/soups2019/presentation/vance)
found that routine notifications can reduce attention to similar warnings
in a computer security study. That study did not test radio operators.

**SOS Notifications** starts checked. **Morse SOS historical search**
starts unchecked and adds weak-signal processing independently.
Only a typed match from the live audio search can produce
a white SOS span or bypass **Block Unsigned**. Keep these events out of
signature processing, the key inventory, location reports and practice
scoring. Use the original capture interval for replay. Format the signed
SNR locally from numeric metadata. The text filter still applies to ordinary
received bytes, including a literal `SOS`. Hovering an alert replaces the
displayed key with `SOS` and disarms single-key quarantine. Its dB badge
is a replay control and never grants a verification mark.

Show **Legacy SOS Distress Received** in bold red in the shared header
while the Legacy transcript holds a distress record. Give the alert sole
use of the status area. Keep Fast airtime and Matrix status current so
the selected modem can show its latest value when the alert clears.
All modem selections use that same record, consistent
with the cross-display principle in [IMO MSC.302(87), §7.1.2](https://wwwcdn.imo.org/localresources/en/KnowledgeCentre/IndexofIMOResolutions/MSCResolutions/MSC.302%2887%29.pdf#page=7).
This visual notification makes no claim of bridge alarm compliance.
Record UTC at the estimated first mark. The 64 KiB transcript trims
ordinary traffic first. If distress records alone exceed the limit,
keep the first and the newest complete records. Legacy **Clear received**
also discards queued alerts and pre-clear search history.

The frequency preference applies to new alerts. With notifications off,
use the saved Legacy carrier and the normal Morse channel tolerance
(7.8125 Hz either side), independently of modulation. Other carriers
keep their plot labels and manual replay. For a notified call, visit
the saved rows at 1.5×, hold the last mark for ten seconds, then return
at 10×. While the view is hidden, retain the latest pending visit.
Expired spectrum cannot be replayed and does not dismiss the header.

On-air signature and key data remains visible in the bounded transcript.
Received wire text uses the ordinary display filter and never carries a
signer identity. The verified copy has its own span. A separate read-only
field keeps the latest signature result visible across audio status changes.
Before the first result it can show unverified signature or key progress.
Verification publishes the worker's public inventory before attributing
chat, labels and map reports. This handles a shared directory changing
between the previous scan and receipt of a signed message. Each completed line
keeps its own waterfall label, even when a later line repeats it.
Newly observed suffixes enter at the top and descend with the spectrum.
The tuned receiver and signal browser report the end of each decoded
batch on their 8 kHz input clocks. The waterfall uses 512-sample windows
with a 256-sample hop (32 ms). Acquisition replay uses historical
sample positions. A background Legacy listener uses the same session
clock as the Console. A monitor borrowing another modem's input has an
independent capture clock. Both the tuned PSK or Olivia decoder and the
browser can start a label. Match nearby copies once by mode, frequency,
time and common text prefix. For MFSK, consider estimates up to half a
tone spacing apart for comparison. Suppression of a second off-channel
packet echo requires matching raw bytes and timing. Compare the retained
prefix as well as the recent suffix. Keep divergent observations separate.
Allow a leading browser up to three seconds to resolve an uncertain tail. After
a browser overrun the two time origins can differ, so use the current
display row for browser batches with uncertain timing. The display reflects decoder
observations. [QPSK traceback](legacy-psk.md#qpsk63-and-qpsk125) and
[Olivia block decoding](legacy-mfsk.md) limit exact alignment.

Verify each complete signed telegram independently, including identical
repeats in one batch. When both decoders verify the same capture, present
one verified copy and start waterfall replay once. Pair only opposite
decoders on the same input segment, within three seconds on the sample
clock, with matching signer, displayed text and compatible tuning. This
pairing affects the display only. Legacy uses signed UTC for freshness.

Keep the packet completion time independent of verification delay. Carry
the readable prefix and its line identifiers from the same decoder assembly
through the verification queue. Reuse a preview's coordinates only when the
entire prefix equals the on-air rendering of the verified message, including
quoting and line breaks, and the retained lines still agree. Draw and hit
test the independently verified text at those coordinates. Leave the
original observation unsigned in chat and the label reader. Show a small
check at completion. If the prefix was lost, changed or already expired
at completion, use one column at packet completion for the verified text.
Never search other traffic for a similar phrase.

Keep each growing line in a single column. Place it in retained audio
coordinates before clipping the viewport. The live plot starts at one
pixel per row and can increase to two for PSK63 or four for PSK125 and
Olivia-4/2k. At four pixels per row, the
[two characters per 128 ms Olivia block](legacy-mfsk.md) fit exactly
at eight pixels per character. PSK character durations vary. Hold the
scale through pauses and history inspection until the next clear.
Each column keeps the decoded frequency, mode and signer for hit testing.
Signature and key material stays unverified. Keep each verified line in
one column with a continuous outline across short decoder gaps. **Verified**
centers the latest visible verified message or brings its beginning into
view if it exceeds one page. It uses the same coordinates as painting and
hit testing.

On a new visible incoming verification, replay from the first retained
glyph through the last at 1.5×, then catch up at 10×. Mark a fallback
at packet completion in the caption. A blue checkmark replays the exact
message identified in the painted frame, subject to current visibility,
trust and retention. That press, including any ensuing drag, cannot retune
the receiver. Clicking the text still tunes it.

Advance the shared display on the monotonic clock using 32 ms per spectrum
row. Derive the offset from the moving capture head. With continuous input
the gap to Live closes by 0.5 and then 9 seconds per second. Carry elapsed
time across the speed change, even on a late poll. Drawing another view
does not advance the clock. Capture, decoding and transmission continue.
Allow a partial oldest page when a message starts near the beginning of
capture. Leave unrecorded rows empty. Retain at most the newest additional
verification for replay when the current one catches up.
**Read labels** displays a frozen, filtered snapshot
in a separate read-only field while the live transcript continues to update.
The snapshot includes complete retained text even when only part of a line
fits on screen. Close and erase it on visibility policy changes or loss of
a displayed signer's trust.

The [2025 study on consistent dynamic labeling](https://doi.org/10.1109/TVCG.2025.3527582)
examines how often labels disappear and return as a time window moves.
Its static map geometry differs from a scrolling radio spectrum. Here
the practical test is whether one row of scrolling moves the same visible
letters with the corresponding audio. The [W3C scroll anchoring draft](https://www.w3.org/TR/css-scroll-anchoring/)
likewise motivates keeping content under inspection stationary during
updates. The native anchor is a retained audio row.

Keep the horizontal transcript available for reading. In English reading
tasks, [Yu et al. (2010)](https://pubmed.ncbi.nlm.nih.gov/20462322/) found
faster reading with horizontal text than with rotated or vertically stacked
letters. A [2025 eye movement study](https://doi.org/10.1080/23273798.2025.2462184)
also measured longer reading times with clockwise rotation. In a different
layout, [Özkan et al. (2025)](https://doi.org/10.1007/s00426-025-02154-9)
arranged upright Spanish words vertically. Reading slowed, but the effect
of word frequency remained similar. [Harvey and Walker (2018)](https://pubmed.ncbi.nlm.nih.gov/28766371/)
found that horizontal scrolling preserved much literal comprehension but
made inference harder. None of these studies tested moving radio annotations.
Use the waterfall to locate signals and keep a stationary reading option.

In any modem, **Clear received** also clears this instance's Legacy world
and satellite map spots and Matrix satellite grid history, including
hidden reports and earlier simulation times. Other modems keep their chat
and alerts. In Legacy the action removes both directions of retained and
queued chat, the label snapshot, waterfall history and stale bitmap and
hover targets. Admitted key verification can finish without republishing
cleared chat or map spots. Capture, pending sends, draft progress and
trust decisions are preserved.
Spectrum hits refer to the same immutable revision and sample extent that
the adapter painted. Text hits carry a byte offset into a specific filtered
transcript revision. Stale hits cannot select a replacement signer. A verified
message carries a trusted fingerprint, while display filenames are obtained
locally. Revocation removes the style and hover target from retained messages.
Receive-only signal annotations have no chat tuning target. The main and
detached waterfalls share a bounded history and one scroll position.
Both scrollbars follow the spectrum. Live is at the top, position zero.
Scrolling down moves into older audio. The scrollbar range depends on
retained spectrum rows (up to 8192, or 262.144 seconds) and the page size,
including a partial oldest page during replay or subsequent inspection. Wheel
steps move three rows. Page buttons use the Console plot height, or the
detached plot when another modem is selected. A thumb drag retains the starting range and time origin through
release. A new verification cannot interrupt a drag. Manual scrolling,
**Live** and **Verified** cancel current and pending replay. During manual
inspection, incoming rows preserve the selected content until it expires
or a new verification starts replay. New text waits for **Live**,
**Verified** or replay.
Visibility and trust changes apply immediately. Keep the time offset
readable alongside warnings when inspecting history.

Momentary controls declare separate press and release commands. Adapters
suppress repeated key-down events and release on focus loss, cancellation
or withdrawal. The straight key and paddle contacts are scoped to the
practice page. **Keyer** defaults to **Classic** with Left dot and Right
dash. Paddle reversal applies to the arrows and on-screen controls
together. Each side combines keyboard and pointer holds. The audio
renderer times automatic repeats, squeeze memory and element gaps.
Changing keyer, reversing paddles or opening **Keyer guide** cancels
held contacts and pending elements. The guide blocks background input
until **Esc** or **Close**. Web clients renew held controls and the
bridge releases them when the three-second lease expires.
The speed selector defaults to **Auto**. Learn speed only from straight-key
events, including the sideswiper. Show the acquisition state or estimated WPM and preserve the manual
5–60 WPM choices. Generated elements in Auto start at 15 WPM and use the
last learned speed when available. Clear discards that estimate. The speaker
output is opt-in and separate from chat playback. Silent practice renders
elapsed audio from the same key events. With sidetone enabled the observer
receives the actual playback buffers. One producer at a time feeds a
separate Legacy monitor, with its own waterfall and scroll position. On
the receiver worker the measured audio cable model processes the full
stream, including quiet, before the browser and plot. Its
CW detections feed only the practice page. The browser receives no speed
or decoded letters from the key controls. Use the original end of each
mark to place delayed characters in both practice and Live RX. Leaving
practice releases the key and stops its monitor. **Example text** updates
the Morse preview locally. Enter and the practice **Transmit** button play
the example through the practice keyer, with the same opt-in sidetone.
Keep the example, key timing, receiver output and Console draft separate.

Use the same 8 kHz mark and gap schedule to size a passage, render an example
and prepare the [sending check](legacy-modem.md#check-your-sending-speed).
**Fill 5 min** preserves existing text. **Start check** requires a fixed
speed of at least 20 WPM and five minutes of valid text. While scoring,
replace the editor with a read-only cue, update its Morse preview and
disable example playback. Score completed manual or paddle marks on the
renderer clock, independently of the audio decoder. Show net and target
WPM, time, clean interval and errors. Interrupt the check on key cancellation,
audio discontinuity or lost feedback. Keep the passage for another attempt.

On **Legacy Modem → World Map PNT**, the operator must hold a decoded time observation
or average before requesting a clock change. The separate [Auto clock
preference on Screensaver](legacy-clock.md#automatic-satellite-clock-adjustments)
allows Matrix and Legacy to propose a small adjustment from agreeing
FT4/FT8 observations. Tunnel uses agreeing terrestrial time codes.
All three show the same three-hour notice. **Clear
received** in any modem rejects the shared estimate, including buffered
bursts that started before the click. A Matrix satellite capture using
the estimate restarts on system time. Each modem clears its own message
history and both maps' spots. Fresh timing needs a new review. Returning
to Screensaver also cancels the proposal. Console and Fast Modem do not
gather satellite timing or apply clock updates.

The detached monitor uses the same controller and one capture observer.
Its presence must not reserve hardware against a foreground live modem.
[World Map PNT](legacy-world-map.md) shares one received-report history,
filter state and selection across adapters. A marker click refers to the
painted map revision and opens **Reports** for that marker. The report
list also reaches overlapping markers. **Reports**, **Time**, **Frequency**,
**FT time**, **FT frequency** and **GNSS** share one panel, placed beside or below the map according
to which arrangement gives the 2:1 projection more room. Changing panels
preserves scan progress, tuning, held time and correction selections.
No adapter needs a map tile service or OS location access. The shared
[GNSS panel](legacy-world-map.md#community-gnss) offers independent
actions for applying a reviewed region to both satellite maps and
enabling replacement of a fixed local file. The checkbox defaults off.
Keep received text and user-supplied paths out of this export.

### Matrix operation

zLab Simulation uses the shared modem selector in the native package worker.
Fast and Matrix expose their simulated channels there. Legacy requires live
audio. Matrix offers an experimental ten-bit HF simulation, detector replay
and a processing view. Its Satellite tab shares the map, selection, local predictions and station settings across adapters.
Use the separate **Satellite Predictions** selector option to import, reload or save shared orbital
files and change prediction maintenance settings. Matrix’s manager tab holds survey-source choices
and learning reset. The operating page keeps **Pass and radio** and simulation **Relay model** controls. Matrix text, file, transmit noise and waterfall controls remain
on the page. On the full map, repeated right-clicks near the station change its radius.
Present new moving-map revisions on the same poll so that right-clicks
continue to address the displayed map during accelerated playback.
**Track Matrix** starts on entry so the default live receiver follows
the Matrix FSK channel. Starting tracking does not schedule or key TX.
With automatic pass use and relay gaps, each eligible scheduled relay
has priority over surveys for its [full guarded local pass](matrix-satellite.md#automatic-observation-between-matrix-windows).
The DATA duration still sets the public calendars. Existing reservation,
preflight and eligibility checks apply.

**Record pass** is a separate opt-in for public Matrix satellite reception.
It can attach to an active listener without restarting acquisition.
Show recording errors and losses separately from receiver input gaps and
the receiver's reason for stopping. **Log TX** independently reserves a
numeric [transmission log](matrix-satellite.md#log-a-scheduled-transmission)
for the first leg of one public live schedule. Neither control authorizes TX.
The scheduled receipt reports the window opening, committed audio time,
delay and first DATA address when available.

In the native GUI, [**Replay pass**](matrix-satellite.md#replay-a-saved-matrix-pass)
opens a local `capture.tsv` for public reception. Release live tracking
before processing the recording. Keep transmission disabled and stay
offline after the file ends until the operator selects **Live receive**.
Recompute decisions from dated audio with the native receiver. Saved
results supply no decisions and file end supplies no quiet slots.
A recorded pass boundary can establish message completion when the
receiver reaches it on the same uninterrupted tuning generation and
there was no room for another full 10-bit word on the acquired calendar.
Replay reports this separately from completion by scored quiet slots.
An interrupted search may expose its score, cutoff and extent on a miss.
Only an admitted DATA decision can contribute received bits. A capture
gap cannot supply quiet slots, join two messages or acknowledge delivery.
See the [satellite operating guide](matrix-satellite.md) for the files,
retention limits, drive policy and recorded pass examples.
**Listen only** explicitly switches to an FT4/FT8 survey. It uses input
capture for live surveys and a local synthetic audio worker for simulated
surveys. Switching between live and simulated sources clears evidence
and selects unarmed Matrix tracking. Releasing Matrix tuning
cancels a queued simulated pass and restores the Console declarations.
The [Legacy observer handoff](#shared-transceiver-controls) keeps a
simulated reservation just as it keeps a live one.
Clicks, tracks, footprints and decoded grid dots use the displayed
projection. The expanded flat map allows up to 50% stretch. The optional
orthographic globe stays round. Both sizes share camera direction and use actual
orbital altitudes. On a pannable bitmap, native desktop and web adapters send
a press anchor and then either drag positions or a deferred click. Recheck
the painted target on release because the simulation can advance during a
click. The **Rotate** selector also works on click-only hosts. Camera changes
do not restart the survey. The expanded map's local geographic
selectors and editable location filter narrow both endpoint lists without
moving either endpoint. Both map sizes share the station time readout
and a horizontal simulation history control. Review leaves processing
running and disables map edits. **Follow receiver** resumes following. The
default simulation target is 1000×. Show actual processing speed separately.
A simulated send waits for shared
visibility and its actual train duration before scoring the capture. Passive simulation and direct serial
control require a supported native build. See the
[Satellite operating guide](matrix-satellite.md) for the supported workflows
and their limits. Selecting Matrix normally opens Console, which presents the
native Live receiver, which starts automatically when its audio device is
available and resumes after transmission. Console shows captured I/Q and a
noise-relative receive waterfall beside its decision and phase plot, a
received-message browser, and adjacent text and transmit-bit drafts.
Waterfall intensity rises from dim blue to white. Thin amber brackets sit
beside detected tones, leaving the tone pixels visible.
The draft editors sit above the received browser, which sits above the
I/Q scope and waterfall. The draft selected for transmission has a trailing
arrow. **Delete message** stays in the browser header. The standard top-right
**Clear received** clears Matrix received messages, plots, queued receiver
work and map spots. It leaves outgoing drafts and reservations alone.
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
The Matrix text preview uses the [shared text dictionary](matrix-modem.md#shared-text-dictionary).
Lowercase `ab3pi` takes one ten-bit word. The token still counts as five
bytes towards the editor limit. Changing a station callsign never rewrites
the text or changes the dictionary.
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
For satellite use, the selected spacecraft and **Console** or **Scheduled**
context determine the Matrix logical channel independently of the frequency
needle, Doppler correction and receiver search width.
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
hopping, time from the first emission. A resolution flag identifies
the earliest informative IQ interval. The plan compares the known
onset and corrected grid with a separate 100-alignment search. Only
the first estimate controls Auto dwell. The draft airtime flags an
estimate longer than the draft's mean DATA time, excluding Helper,
lead-in and quiet slots. No ratio certifies privacy or payload delivery.
[Observer/RX assumptions](matrix-modem.md#observerrx-time)

**FHSS** and **FHSS dwell** follow Carrier frequency on the first Console
row. Outside satellite tuning, selecting **Fake: List** reveals **Matrix FHSS**.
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

The Console timing row contains **Clock sync**, **Region**,
**Offset** and **Audio error**. All are editable duration dropdowns, also in
normal mode. Choosing **Default** in any one clears the group. A synchronized
PC clock does not select a GPSDO or change the audio or RF oscillator model.
[Matrix timing guidance](matrix-modem.md#utc-addressing-and-acquisition)

**Developer mode** reveals **Matrix Modem**, **Matrix Simulation**,
**Matrix Processing**, **Matrix Transmission** and **Test Suites**.
Simulation-only builds keep **Matrix Transmission** hidden. Leaving a
developer tab by turning Developer mode off returns to Console.
On [Satellite](matrix-satellite.md#work-on-the-satellite-tab), Developer mode adds **Relay model**
and **Calibration** alongside **Pass and radio**. Prediction-file and maintenance settings live on
Satellite Predictions.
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

Matrix uses the shared keyfile controls. The public Amateur key is available
by default. A private keyfile must validate before its named entries are
available for use. A failed key operation retains the previous key where
available and offers an explicit resume action. Matrix and Fast retain their
separate message and security contracts.

### Fast operation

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

**Search margin** appears in Developer mode. **RF shift (Hz)** remains
in the shared row. Audio cable hides **Doppler / delay**.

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
PCM. The shared row declares Baseband and Shift oscillator bounds and
RF Shift. The compact Console row holds Doppler/delay spread and receiver search margin.
Developer mode reveals the selective AM dropdown in that row. Audio cable
and both microphone profiles start with Free-running crystal at Baseband
and Shift, a 1× search margin, and zero Shift frequency.

IC-7100 SSB and FM start with Free-running crystal at Baseband, the IC-7100
±0.5 ppm per radio model at Shift, and a 1× RF search margin. SSB starts at
54 MHz for a ±54 Hz relative tuning allowance. FM starts at 450 MHz for
±450 Hz. Console shows the RF tuning allowance alongside the audio bandwidth.
The SSB servo follows carrier offset in captured audio and shows the measured
correction separately from the operator's Shift setting. Channel-specific
spread and margin edits survive profile changes. Explicit station choices
for oscillators, RF shift and audio supersede the profile defaults.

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
channel's automatic reference. Each Fast profile initially uses the left
channel and 100% TX volume. Volume remains profile-specific. Later changes
to shared channel routing apply across profiles.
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

The retired Robust setup, planner, waveform controls and diagnostic plots are
described in the [historical architecture](robust-current.md). The Matrix
Console and Fast Console provide their own controls and diagnostic views.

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
Fast uses separate record cells. Matrix previews are labelled,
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

In Matrix Console and Satellite **Received signals**, double-click a completed
text row to copy its full filtered body, even when **Info** or just one page
of text is showing. This includes **Pass ended · message complete** when
the remaining pass was shorter than the next word. Pending, raw-only,
**Interrupted** and possibly partial rows remain selectable without a
copy action. A contiguous public satellite prefix that decodes as text
opens with a visible partial warning after a gap, or at a pass end where
another word could have fit. **Info** retains its bits and the reason
for the boundary decision. An interrupted prefix cannot
start private decoding, offer an attachment or count as a completed
message. Clear or deletion still suppresses it. In Satellite Tunnel **Received
messages**, double-clicking copies only signature-verified text. Neither
gesture copies attachments. A single click selects the row.

Bind the request to the activated record ID. Clear, deletion or loss of
permission revokes pending copies. The web renderer can write directly only
for the matching local double-click. If the host denies clipboard access,
it offers the filtered text for manual copying. The [web presentation
limit](web-frontends.md) applies to the whole view and the copy together.
An oversized request fails with a size notice and leaves the clipboard intact.

Reception history remains RAM-only. The Matrix browser keeps up to 64
records. It also evicts older entries to keep received text, files, row
labels and rendered details within a combined 128 MiB budget.

Fast uses its own bounded Signals and Files history. Both the Matrix browser
and Fast history apply the shared received-content presentation restrictions.
Clicking a completed Fast text message in **Signals** requests a clipboard
copy of that specific message, subject to the same limits as **Copy selected**.
Reception, automatic selection and redraw alone never request a copy.
Saving a received attachment requires choosing that attachment and its
destination. **Clear received** removes the in-app history and cancels
pending clipboard requests. It cannot recall copies already handed to
another application.

Retained-workspace charging is distinct from total process or transient RSS.

## Audio and lifecycle

Audio-device selection and channel routing use the shared station controls.
Playback volume and format labels remain with the modem. Platform audio adapters report failures through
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

The transceiver row adds 36 logical pixels to the working window heights.
Fast uses an 836-logical-pixel default height and a 756-logical-pixel minimum.
The shared row and Console together hold the receiver declarations.
Fields retain their positions and widths when Developer mode hides
or reveals a setting. The Signals browser has room for a wrapped preview at
the minimum height and grows at the ordinary height. The layout covers Console,
Simulation and Modem details, with profile, audio and action controls accessible
across tabs. Both adapters apply the same
content-size limits through their native window sizing APIs.

Matrix opens at 1244×876 logical pixels with an 836-pixel minimum height.
The Console plots grow with the window, with the active FSK rate and tone
spacing in the bottom diagnostic row. Switching to Matrix fits an oversized
restored window vertically to keep the footer on the display.

Legacy uses a 1040×796 logical target and an 880×636 minimum.

Features using existing controls should change shared declarations and
application mapping only. Preserve selection and draft state when changing tabs
or switching active modems. Keep unsupported or unconfigured actions explicitly unavailable with their
reason; implementation coverage and validation limits must remain visible.
