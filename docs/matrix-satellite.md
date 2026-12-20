# Matrix Satellite operating guide

The Satellite tab predicts passes and configures Matrix for a selected linear
transponder. It also supports passive receive searches with one radio. The
catalog and initial orbital elements are built in. Data Pump does not contact
an orbital-data service or start Gpredict. Use locally supplied files or paste
elements into the tab. The [research notes](../_ref/satellite/Astra-6.3/README.md)
cover the signal model, sources, catalog and limitations.

## Work on the Satellite tab

The lower right corner opens on **Pass and radio**. Choose **Gpredict** there
to manage predictions. Return to **Pass and radio** to hide the directory and
editor. The send draft, received signals, selected text or file details,
controls and waterfall remain on the same page. Switching panels preserves
unsent text and unimported elements. **Full screen map** uses the application
window and keeps both map buttons active. Return with **Back** or Escape.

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

**Transmit noise** shares Console's continuous random Matrix DATA generator.
It requires Live audio and a ready transmit path. **Stop noise** or **Cancel**
ends it. This is a sustained transmit action for testing, independent of any
text draft. Use a nonradiating setup to check levels and routing. Tracking,
searching, and opening either subtab never start this action.

**Listen only** starts a passive satellite survey. Set the station first, then
choose **Auto** or pin one target. The button changes to **Stop listening**,
which returns to **Map only**. In Live audio this releases satellite tuning
and resumes the usual Matrix receive path. The survey itself never opens an
audio output or keys a transmitter. The separate transmit controls remain
operator actions. Check the actual radio dials and split after a survey.

## Try a pass without radio hardware

1. Choose **Simulation** under **Matrix audio**. Right-click your position
   on the map. For a reproducible type of geometry, try the area around
   0° latitude and 26° east and select **QO-100 NB**. This example assumes
   suitable microwave equipment at the simulated station.
2. Choose **Sim speed**, then **Listen only**. Watch the date, UTC, target,
   achieved rate, counters and simulated waterfall under **Pass and radio**.
   Allow for quiet intervals. The example activity repeats on the scale of
   minutes. The **Run simulation** button still runs a Matrix message test.
3. Try **Auto** to follow passes, **Follow beacon** for a reference, or
   **Search bands** to sample successive parts of the band. Return to **Map
   only** for faster travel between passes. Selecting a different target,
   site, radius or survey resets the listening session. Changing speed retains
   the current signal history. Switching between Simulation and live audio
   stops the survey and clears the diagnostic marks.

The clock starts at current UTC and defaults to **10×**, with settings from
**1× to 1,000×**. The requested speed applies to orbital motion and simulated
survey time. During reception the clock follows completed signal processing.
It can run substantially slower than the selection. This preserves whole FT
frames and periods of noise. The native worker processes synthetic USB audio
at 8 kHz. Playback through speakers, microphone capture and radio control are
unused. The ordinary Matrix message simulator has its own timing.

The example includes FT4 on RS-44, JO-97, AO-73 and QO-100, with FT8 on
QO-100 and occasionally RS-44. Pinning FO-29 and choosing **Listen only**
in Simulation adds a **historical** FT4/FT8 example. Automatic FO-29 traffic
uses SSB and CW. This scenario makes no statement about present permission
to transmit. Traffic, propagation and interference are synthetic. A simulated
mark is labeled in the list and never enters saved observations or orbit fits.
See the [scenario, replay and limitations](../_ref/satellite/Astra-6.3/regional-simulation.md).

## Set up the station

1. Open Matrix Modem and select **Satellite**. Right-click the map to set the
   station location, or enter latitude, east longitude and height in metres.
   Select **Apply station** after editing the station, serial port or converter settings.
   Refine the map location with the actual coordinates for tracking.
2. Choose **Manual dials** to see the predicted radio settings without CAT
   control. For automatic control, connect the IC-7100 by USB, enter the local
   serial port and select **IC-7100 USB**. Common port names include
   `/dev/ttyUSB0` and `COM4`. Select the radio's CI-V USB port, configured for
   address `88h`, 19200 baud and 8N1. The control uses CI-V commands 25 and 26
   and requires supporting firmware such as 1.10.
3. Configure the radio's DATA OFF modulation input for USB audio as appropriate
   for your station. Verify the selected audio devices and levels on Console.
   Disable RTS/DTR keying on the serial port. Some drivers can change these
   lines on opening a port. Check the station in a nonradiating setup first.
   Satellite control sets VFO frequencies, modes and split. It sends no PTT
   command and does not set physical RF output power.
4. For QO-100, enter the actual low-side RX and TX converter oscillator
   frequencies in Hz. Zero means direct RF. The IC-7100 alone cannot cover the
   microwave links. Check converter sign, frequency limits, full-duplex
   monitoring and current band-plan restrictions before using the mode.

The antenna gain, TX power and margin menus default to **0 dB**, **40 W** and
**13 dB**. These values feed the Matrix link estimate while tracking. Gain is
credited once against the pre-track Console path loss. TX power is a declared
budget value. Set the radio's actual output separately. Tracking restores the
previous Console values when you return to Map only or leave Matrix. If Radio
calibration is enabled, the declared TX power also influences the existing
calibrated audio scaling. Verify the actual station output. The
[IC-7100 specifications](https://www.icomjapan.com/lineup/products/129/)
give a maximum of 35 W on the 430 MHz band for SSB. Choose the actual
supported value and check transponder loading. A single gain or loss
entry cannot describe a two-leg satellite path and a shared amplifier.

### Work within an area

A new right-click sets a **5 mile** radius, drawn as a point. Repeat near
the center to cycle through **10, 25, 50, 100, 250 and 500 miles**, then back
to 5. The center stays fixed. A different location starts at 5 miles again.
**Site radius** selects a value directly. At world scale an amber marker
can stand in for a circle too small to draw. Use the mileage label for size.
Save predictions to keep the center and radius. Older snapshots assume 5 miles.

The RX and TX ± values estimate how far Doppler can change across the area
at the displayed instant. They assume a stationary operator at the same
height. Terrain, clock and orbit errors, oscillators, the remote station and
motion of the operator are additional uncertainties. If **horizon varies**
appears, the center cannot establish visibility for everyone in the disk.
Compare the RX value with the indicated Matrix carrier search while tracking.
An area may exceed the available search even near the center of a pass.
Use a smaller area or update the station when accuracy is important.

**Listen only** follows a likely activity frequency and visits extra
overlapping windows in 40-second dwells for large location errors. A single
radio can miss short bursts during those visits. The radius does not widen
the Matrix waveform, change its carrier search or retune the transmitter to
the edge of the disk. Reusing coordinates across an area cannot guarantee
delivery. Keep an accurate, fixed station for fitting a beacon track.

## Select a relay

**Map only** displays predicted subpoints, tracks and approximate horizon
footprints. The footprint assumes an unobstructed horizon and does not account
for antenna patterns, terrain, polarization, interference or relay availability.
Click a satellite or a list row to toggle that frequency plan. Use the list
for overlapping markers and co-located modes. **Auto** schedules enabled
visible plans on one radio. They start enabled. Auto favors the least
recently served plan, using elevation to break ties. It can change targets
after 180 seconds or on loss of visibility. It holds the target during a
queued or ongoing transmission. Pin a specific target for a long reception.
This can hold a plan below its predicted horizon. Live automatic USB skips
QO-100 when the configured conversion leaves the dials outside radio coverage.

**Track Matrix** calculates the uplink and downlink dials with signed Doppler
correction and configures Matrix's nominal channel. Select Live audio for
actual radio control and capture. The Matrix link planner uses its HF best
spread and IC-7100 oscillator assumptions. Check the Console loss and noise
settings for your station. Controls managed by tracking become read-only on
Console while that plan is active. Inverting relays use LSB transmit
and USB receive to preserve tone order. Noninverting plans use USB for both.
The automatic uplink offset selects the catalog's default channel, including a
digital-segment candidate for QO-100. An explicit offset is measured in Hz
from the spacecraft's uplink center. Check the complete occupied bandwidth
against the current allocation and band plan.

**Search bands** uses 40-second UTC windows across enabled plans and
their Doppler envelopes, even outside predicted passes. It alternates a
separate LEO beacon search where a known reference is available.
**Follow beacon** tunes the predicted reference for
passive measurements. These and **Listen only** are receive-only surveys. A survey
pauses during Matrix transmission. A single radio cannot observe every
frequency or satellite simultaneously, and a signal may be missed while
another window is being visited. Pin one target to revisit its windows more
often. **Follow beacon** requires a cataloged reference frequency.

During live surveys Matrix message decoding pauses. The waterfall shows
roughly 305–2,750 Hz of the detector's audio spectrum. Each 128 ms row shows
power relative to the median bin in that row, with newest at the top.
Retunes across windows and audio gaps clear the history. Return to
**Track Matrix** for the Matrix message receiver and its normal waterfall.

The list uses a red **X** for unconfirmed, a yellow **+** for excess power and
a green **+** for an FT4 or FT8 decode near the predicted band. Evidence
expires after 15 minutes on the active clock. The dB value for a power hit
compares a tracked spectral peak with the median in-band bin. It does not
measure absolute RF power or a WSJT-X signal report. The power counter counts
observations, so one sustained carrier can contribute many hits.
A decode can come from another relay or a terrestrial
station. A power rise can be interference or a receiver artifact. Neither
establishes a unique spacecraft identity or permission to transmit.

## Import and save local predictions

Choose **Gpredict** and **Open file…** for a local Gpredict `.sat` file or a
collection of two- or three-line elements. Alternatively paste text and
choose **Import paste**. Only cataloged objects are updated. Invalid input
is rejected without replacing the existing set. The tab warns when elements are more
than seven days old or in the future. A fresh TLE is generally preferable to
an extrapolation of an old one.

**Save predictions** creates a timestamped `YYYY-MM-DD-HH_MM.satpred` snapshot
in the directory displayed in the editor. The timestamp is UTC. On first use
in a session, Data Pump loads the newest valid snapshot and falls back to the compiled
elements when none is available. The displayed home prefix is `~/` where
applicable. On Linux the usual location is
`~/.local/share/datapump/satellites-predictions`, or the corresponding
`XDG_DATA_HOME` location. Other platforms use their user application-data
directory. Files can be managed with the local file manager. Keep the latest
valid snapshot if you want to retain its station, elements and observations.
Saves in the same minute receive a numeric suffix. Use a genuinely local
directory on a filesystem supporting hard links. Avoid network-backed drives,
automounted shares and redirected home directories. The snapshot contains
station coordinates even though the on-screen path abbreviates your home.

The passive recovery path can estimate a bounded local phase correction from
candidate direct-beacon measurements over at least three training passes
and a later validation pass. When both predictions are physically admissible,
the correction must beat the original on the later pass after accounting for
constant frequency bias. A snapshot keeps the original TLE and can also
store measurements and a validated correction. Changing the station or
importing revised elements invalidates
incompatible observations. Corrections expire after seven days or on
rejection by a completed later fit. Save again to persist a change. Relayed FT
signals have unknown sender frequency and are not treated as direct beacons.
This procedure cannot in general recover a unique new TLE or guarantee
contact from a month-old prediction. Oscillator error, beacon drift, timing,
interference and sparse passes can defeat the fit.

## Operating limits

Use the native threaded desktop build for live surveys, automatic correction
fitting and direct IC-7100 control. The browser build has no USB serial
control or native prediction directory. The radio control is local USB serial
and the audio path uses the selected local devices. No network service,
Internet download or remote radio daemon
is required or provided by the Satellite feature. Check the serial status,
actual dial readback and audio before transmitting. A readback confirms a
setting reported by the radio. It cannot verify RF accuracy, filter response or
settling time. Stopping tracking does not restore the radio's previous VFOs
or split state. Sample timestamps are affected by audio buffering and the
computer clock. Frequent CAT changes may interrupt reception or alter phase.

An omnidirectional antenna has direction-dependent gain and can have deep
nulls. Satellite motion, polarization, transponder loading, fading and
interference can dominate the link. Low-power Matrix performance and
coexistence have not been qualified on air. The operator remains responsible
for current licensing, emission restrictions, frequency selection, power and
avoiding harmful interference. In particular, the published FO-29 licensing
restriction covers SSB and CW, and QO-100 has a segmented band plan. Check
current operator notices for every spacecraft.
