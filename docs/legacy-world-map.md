# Legacy World Map PNT

Choose **Legacy Modem → World Map PNT** for received locations and
positioning, navigation and timing (PNT). Reception continues on all
Legacy tabs. This geographic map uses decoded input from the tuned
receiver and the signal browser. It does not plot the transmit draft,
request your position, send reports to a server or download map tiles.
For antenna pointing, use the [satellite views](gui-contract.md#satellite-maps-and-antenna-pointing).

The buttons at the upper right change the panel beside or below the map.
The FT controls use a second row or stack beside the map when space
permits. Resizing the window preserves the 2:1 projection.

* **Reports** opens first. Select a row to highlight its marker. Choosing a
  marker on the map also brings its report into view when you return from
  the expanded map.
* **Time** shows clock corrections and the controls to review and apply them.
* **Frequency** shows the carrier and audio references, calibration estimates
  and controls to apply or reset receive calibration.
* **FT time** and **FT frequency** review accumulated slot timing and
  baseband clock estimates. Leave **Satellite Tuning** on **Auto**.
  To include satellite passes, check **Satellite FT4**. Click **Scan
  FT8/FT4**. The scan borrows the paired IC-7100 and USB audio even from
  Manual control. Your satellite station is a starting point. A strong
  local estimate from multiple bands can override a conflicting location
  or narrow a rough one for this scan. The progress line shows the
  location in use. Between passes the scanner checks terrestrial
  presets, including quick activity checks when a slot has already
  started. See [FT calibration](legacy-clock.md#ft-time-and-ft-frequency)
  for location estimates, selection rules and manual application.
* **GNSS** combines recent live FT observations into a rough receiver
  region and a clock estimate. It also offers an experimental parked
  reference for motion. You can use the region on satellite maps or
  opt in to a local, write-only snapshot.

Switching panels preserves the current scan, checked rows and held time.
The broadcast time controls and shared progress display stay at the
bottom. **Stop FT scan** ends reception for either kind of FT scan.

## Community GNSS

Open **Legacy Modem → World Map PNT → GNSS** and click **Scan FT8/FT4**.
Check **Satellite FT4** first to include eligible passes. Starting the
scan here gives the local bands early visits. A verified FT frequency
list scan or direct **FT4 search** on Legacy Satellite can also contribute.
The map preview, old waterfall replays and manually entered coordinates
provide no evidence of reception. Keep the receiver stationary. The
estimate uses up to 15 minutes of observations from one receiver.

The amber area and cross show where the receiver might be. Ordinary dots
still describe **senders**. HF alone may supply time while leaving
position blank. A [grid square](https://www.arrl.org/grid-squares) heard
over an HF path can be thousands of miles away.

* **Local VHF/UHF** requires a unique majority of at least five callers
  across three grids and two slots, within 250 km of a common reported
  grid. The displayed radius is at least 200 miles. Ducting, unusual
  propagation and incorrect locators can mislead this estimate.
* **FT4 visibility** uses the intersection of the predicted horizon
  areas at the middle of received bursts. For orbital height `h` and
  mean Earth radius `R`, the horizon angle is `acos(R / (R + h))`.
  The calculation needs at least two callers in three slots spanning
  a minute, with subpoints at least 180 miles apart. It retains up to
  64 observations and pads the enclosing radius by 50 miles. The result
  depends on the orbit, clock and relay identification. Shared frequencies
  can make identification ambiguous. A single pass often leaves a very
  large region. Relayed callers' grids never count as local reports.
* When the two ordinary estimates overlap, the smaller region is shown.
  Disjoint ordinary regions withhold position. The same rule applies if
  both estimates need the historical comparison. If only one needs it,
  the ordinary estimate takes priority. A geographic disagreement alone
  leaves independent time and motion estimates available. The radii are
  engineering estimates without a statistical coverage guarantee.
* **FT slot** shows the offset to add to the host clock and approximate
  UTC. It requires [automatic agreement](legacy-clock.md#ft-time-and-ft-frequency)
  among at least three callers over two slots. Manual checkmarks do
  not change this estimate. The host supplies the date and whole slot
  count. The [FT schedule](https://wsjt.sourceforge.io/wsjtx-main_en.html)
  repeats every 15 seconds for FT8 and 7.5 seconds for FT4. Agreement
  cannot resolve missed cycles, common sender error or receiver delay.

These unauthenticated observations provide neither satellite ranging
nor a navigation fix. To adopt the displayed region, stop scanning
and click **Use on satellite maps**. This changes the local station
in Legacy and Matrix for this session. The radius rounds **up** to the
next supported size. Areas wider than a 500-mile radius remain available
for review and export only. Finish pending station edits and disarm
scheduled transmissions before applying. Verify the station before
transmitting. The GNSS panel never sets the system clock or starts TX.

### Historical callsign and grid checks

Data Pump starts with **all eligible live traffic**, including calls
absent from the catalog, stations that have moved and senders whose
messages omit their grid. Each estimate still needs the measured fields
it uses. A missing grid supplies no location. A second calculation uses
only explicit matches to historical transmitter grids. **Catalog
comparison used** identifies which estimates came from this second
calculation. The exported file keeps its numeric fields and omits the
individual calls and review flags.

The comparison can fill a missing estimate if it independently passes
the same checks. Replacing a usable live estimate requires much stronger
evidence. For example, two 200-mile regions whose centers are 450 miles
apart leave a 50-mile gap. Data Pump keeps the ordinary region even
though those circles do not touch.

* **Local position** requires at least six matching callers for an
  override, with at least two callers in each of two slots. The gap
  beyond both radii must exceed 250 km and half the comparison radius.
  A wider comparison cannot win. A region corroborated on multiple
  bands can only lose to another corroborated region. Competing distant
  groups of matching callers disable the comparison.
* **FT4 visibility** keeps a feasible all-traffic intersection. If it
  fails, the comparison requires the same diversity and elapsed time.
  A matching sender grid must also be within the predicted satellite
  horizon plus 250 km. An uncertain uplink does not erase a live clock
  observation.
* **Slot time and baseband** use separate [agreement and uncertainty
  checks](legacy-clock.md#ft-time-and-ft-frequency). **Motion** compares
  independently qualified parked references and confirmed vectors. A
  replacement must have no greater estimated uncertainty and differ by
  more than 10 m/s and 1.5 times the sum of both uncertainties and both
  drift thresholds.

The compiled catalog contains past contest reports. It is used offline.
Portable, rover, missing-grid and unknown claims cannot strengthen the
comparison. Entries dated after the host-derived slot or at least 730
days old have no influence. A different live grid alone never gets a
caller excluded. **Timing collisions excluded** counts callers with
grossly incompatible phases on the same dial, mode, relay and slot.
A bounded list remembers up to 128 such callers for 15 minutes. Received
text and dots remain visible. **Clear received** clears the history.

**A copied callsign and grid can pass these checks.** Several coordinated
signals could create a false position or phase. A spoofed contradiction
can also suppress a genuine station. Treat the results as experimental.
The [catalog sources, selection and replay results](../_ref/satellite/Astra-6.3/ft-catalog/README.md)
describe the geographic bias and limits.

### Parked reference and motion

1. Apply a nearby station on either satellite map, or use a saved one.
   Select a radius of at most 50 miles. The factory location and broad
   community regions are too uncertain to use as the starting point.
2. While stationary, open **Legacy Modem → World Map PNT → GNSS** and click
   **Record parked**. This starts a receive-only scan or redirects an
   existing FT scan to 2 m FT8, 70 cm FT8 and 2 m FT4. The scanner holds
   a promising dial to hear repeats. Satellite and HF visits pause.
3. Stay parked until **Parked reference ready** or **timed out**. Each
   contributing caller needs at least three observations spanning **30
   seconds or more** between first and last received bursts. The **180
   seconds** from the button press include tuning, waiting and decoding.
   A change of dial or capture segment discards the unfinished sample
   without extending that deadline. Timeout leaves motion unavailable
   and resumes the ordinary FT scan. **Cancel parked** ends the attempt.
4. After a ready indication, leave the receiver running on the same
   frequency. A vector needs two further consistent slots. **Reset
   motion** releases the dial and discards the reference. Stopping
   the scan or clearing received data also discards it. A reference
   expires after five minutes. Data Pump never starts another parked
   measurement without a click.

The result is an experimental estimate of **course over ground** clockwise
from true north. It cannot tell which way a stationary antenna points.
If all the stations shift together, receiver frequency drift can explain
the observation. For example, a 0.5 ppm shift has the same fractional
size as roughly 150 m/s of radial motion. The estimator fits that common
term separately from the east and north components. It requires five
or more repeated callers with well-separated bearings across at least
four locator cells on a common terrestrial dial and slot. Each caller's
own parked carrier supplies its reference. Neither satellite downlinks
nor HF skywave transmitters supply a terrestrial bearing.

The speed must exceed **2.25 times the largest measured parked drift**
after subtracting the estimated velocity uncertainty. Drift is converted
to equivalent radial speed at each caller's RF frequency. If continuing
a caller's first-to-last parked trend would produce a larger drift by
the time of measurement, the 2.25 factor applies to that larger value.
This raises the threshold as a drifting reference ages. A single close
grid can cover too many bearings. Sparse traffic, one-sided coverage,
retuning, changing propagation or transmitters in motion can prevent a
result or bias it. A missing vector means unknown motion. The coarse
position is separate and is never advanced using the vector. Do not use
this experimental estimate for navigation decisions.

### Optional GNSS-community file

**Write ~/GNSS-community** starts unchecked. Enabling it allows Data Pump
to **replace** the file `~/GNSS-community` on Unix or
`%USERPROFILE%\GNSS-community` on Windows. It never reads the file's
contents. Use a local home directory. The desktop writer checks the
destination type, writes a temporary file in the same directory and
renames it over the previous snapshot. A write failure is shown and
retried while enabled. No network service or separate program is needed.

The snapshot is one JSON object, at most 1,024 bytes, with no message
text, sender identifiers or hardware identifiers. Each estimate can
independently be `null`.

| Field | Meaning |
|---|---|
| `version`, `host_unix_ms` | Format 1 and host time at the update in Unix milliseconds |
| `position` | `source` (`local_vhf_uhf` or `ft4_visibility`), `latitude_deg`, `longitude_deg` (east positive), `radius_miles` |
| `ft_slot_time` | `host_plus_offset_unix_ms`, signed `offset_ms` and `spread_ms` including sender disagreement and fit allowance |
| `motion` | `reference` (`parked`), `east_m_s`, `north_m_s`, `speed_m_s`, `course_deg_true`, `uncertainty_m_s`, `parked_drift_m_s`, `drift_gate_m_s` and `parked_span_s` |
| Each available estimate | `senders`, `last_observed_unix_ms` and `review_by_unix_ms` on the host time scale |

Motion expires 45 seconds after the latest qualifying slot or when the
parked reference expires, whichever comes first. An inconsistent full
measurement can withdraw it earlier. The uncertainty is an engineering
allowance, without a statistical coverage guarantee. The parked span is
the shortest accepted interval across reference callers. The drift gate
includes the elapsed-time allowance and the 2.25 factor. The separate
velocity uncertainty must also be cleared.

The first available result starts publication. Changes replace the
snapshot, including loss of an estimate on expiry or **Clear received**
in Legacy while the feature is active. Unchecking the box or exiting
leaves the last file in place. Consumers should check the deadlines and
host clock before using it. This file can disclose an approximate
location and direction of travel to software with access to your profile.

## Satellite FT4 preview

Check **Satellite FT4** to see the timing scanner's targets on the World
map and its expanded view. You can preview passes before clicking **Scan
FT8/FT4**. The preview leaves radio tuning and audio unchanged. Uncheck
the box to return to the plain report map.

* A plus marks a spacecraft with a usable local prediction and a direct
  FT4 receive preset. AO-7 has two search dials and one marker. Paths
  show future motion. Rings show geometric visibility at the Legacy
  minimum elevation. Actual relay service and reception can vary.
* A faint ring marks a potential target. Brighter rings indicate which
  passes currently qualify for a timing attempt. The caption names them.
  A cyan ring and **RX** identify the satellite the scanner is listening
  to after tuning and audio acquisition. This does not confirm a decode.
* The white diamond and distance label follow the scan's receive location
  and uncertainty radius. During a scan this can include a temporary
  [estimate from local reports](legacy-clock.md#location-used-for-ft-passes).
  Location report dots remain selectable above the tracks. Clicking the
  map never selects a new radio target.

If no predictions qualify, the caption suggests checking the local
elements and clock. The [FT timing checks](legacy-clock.md#ft-time-and-ft-frequency)
include prediction age, visibility through a full frame, and Doppler
uncertainty. The map and scanner both work offline.

## Location reports

* The **FT8/FT4**, **PSK**, **Olivia**, **Contestia** and **Morse** boxes start checked.
  Uncheck a family to hide its retained reports and stop collecting new ones.
  Re-enable it to see earlier observations. **Clear map** removes the
  session's history, including hidden observations, from **World Map PNT**
  and the Legacy satellite map. The top-bar **Clear received** in any
  modem also clears Matrix satellite spots and the active modem's
  receive history. Fresh reports can put a station back on the map.
* Click the map to fill the window. Click again or press **Escape** to
  return to the list and filters. Marker selection works at either size.
* Click a marker or select a row in the time-ordered list. The details show
  the reported callsign when available, local reception time in UTC, mode,
  audio frequency, location and signature status. The list is useful when
  several markers overlap. A grid's coordinates refer to the cell center.
* **Block Unsigned** on Console applies here too. Standard FT, Contestia and Morse
  transmissions have no Legacy signature, so this option hides them.
  A trusted signature authenticates a statement by the key holder. Neither a
  callsign in the statement nor a claimed location is independently verified.
  Quarantine withdraws the corresponding authenticated presentation.

The map keeps at most 256 recent reports in memory. Compatible duplicates
from the tuned and wideband decoders share a row. A later unsigned copy
cannot change a signed observation. Reports from different signers remain
separate. The history ends when the application closes.

## Review a radio time correction

Choose **Time** to see the decoder's progress. Use **Time signal** below
the map or select the same [time reference](legacy-frequencies.md#time-signals)
on **Frequencies**. With **IC-7100 USB**, Data Pump requests that dial
and mode and listens on the radio's USB audio input. With **Manual**,
tune the external receiver yourself. **Current dial** keeps the dial,
clears the service selection and returns to general audio monitoring.
Retuning starts a fresh acquisition. The map's location filters do not
control time reception.

For **WWVB / MSF / JJY 60 kHz**, the USB dial is **59,000 Hz**. The
receiver should hear a tone near **1,000 Hz**. Allow two complete clear
minutes after finding the frame boundary, often about three minutes from
an arbitrary start. Watch the elapsed audio time, beat and pulse progress.

* **Waiting for audio** calls for checking the input device, radio control
  and any other process using the radio. A timer that repeatedly starts
  over can indicate capture interruptions.
* **No steady LF beat** calls for checking the dial, antenna and interference.
  Shortwave, VHF and UHF antennas can be very inefficient at 60 kHz.
* **No pulse contrast** with a steady beat can mean a continuous carrier,
  rapid gain changes or interference. Check slow AGC, open squelch and filter
  settings. The WWVB phase receiver can still acquire a coherent signal.
* A pulse count alone does not establish a calendar. **1/2 frames** means
  the amplitude decoder needs a corroborating minute. Tick services and
  unverified calendar candidates remain observations only.

A validated calendar appears as a received UTC date and time and a
signed correction. A positive value advances the computer clock. The
preview uses elapsed time since the received sample, including while
you review a held observation. Check the source and listen for evidence
of live reception. A recording played at normal speed can pass the
cadence check. The broadcast has no Legacy signature.

For routine calibration, keep **Regional**, choose a **Precision target**
and press **Scan time · IC-7100**.

* **Quick** is the default. It checks whether RF needs an adjustment.
  An audio-clock estimate alone keeps the scan running.
* **Quick + time** also needs one reviewable broadcast time cue.
  A fractional-second cue is enough. It assumes the nearest second
  and cannot correct an error of whole seconds.
* **Standard** and **Fine** visit every dial in scope and seek both RF
  agreement and corroborated time readings including a full UTC date.

If the IC-7100 receives a known local GPSDO or atomic standard, check
**10 MHz ref** before scanning. Review the result in **Frequency**.
The [local reference sweep](legacy-clock.md#local-10-mhz-reference)
measures both oscillators. The receiver cannot verify the source of a
steady tone. Leave this off for ordinary WWV reception. Use **Quick +
time** for a separate broadcast timing cue.

**The scan repeats until its goals are met or you stop it.** Each
frequency gets a limited visit. Retries favor signals that showed
modulation or a carrier and revisit quiet dials as well. A weak or
unavailable signal can leave the radio scanning indefinitely.

**Frequency ready · phase only** means you can review the oscillator
estimates and a correction relative to the nearest cycle. **Frequency
ready · no time cue** means only the oscillator estimates are ready.

**Reference limited · unchanged** means the scanner found matching WWV
timing markers on different bands, the current RF setting fits the
observations and the received signals vary too much to justify a change.
Alternatively, a direct audio measurement can agree with the current
setting within its uncertainty while the RF range also includes the
current setting. The checked rows show which observations supported that decision.
**Apply** stays disabled. **Audio ready · RF unchanged** means you can
review an independent baseband estimate and use **Apply audio only**.
Neither outcome renews an old RF calibration. A time correction can
still be reviewed separately. These are judgments about this observation
window. Better signals later may resolve smaller errors.

**Stop time scan** leaves the suggested rows checked for review. At the
end of either short scan, a lone time correction within five seconds can
be checked as **single source · unconfirmed**. Verify the source and
assumed cycle before using it. Your manual choices during a scan take
precedence. Start another scan for fresh suggestions. No scan applies
a correction. See [how the short scans decide when to move on](legacy-clock.md#how-the-short-scans-decide-when-to-move-on).

The two lists fill independently. A stable 60 kHz tone may appear under
**Frequency references** while the receiver is still looking for time
markers. **Provisional** indicates a solvable pair without a cross-check.
The scanner checks agreeing references as they arrive. Review the
suggested shift and baseband errors, the number of comparisons and the
scatter. Click a row to include or exclude it manually.

**Apply audio only** means the scan can suggest a baseband correction
while leaving RF unchanged. One clear WWV modulation measurement can
supply this estimate. Check the **single source** label and the estimated
uncertainty. The scan keeps looking for consistent RF carriers and gives
later WWV signals a chance if an earlier measurement was inconclusive.
See [frequency selection](legacy-clock.md#what-the-scan-proposes).

**No calibration applied** describes the receiver settings. It says
nothing about how accurately the receiver is tuned. When the scan can
estimate RF error but cannot separate both clocks reliably, it may
offer **Apply RF only**. Quick can finish with a
[cross-checked RF proposal](legacy-clock.md#short-scan-rf-cross-check).
A frequency marked **RF only** contributes to this calculation. A line
shown below the RF range checks the result across another band despite
fading. The displayed interval depends on assumed HF path errors.
A **2-carrier partial** proposal on Stop remains a manual option and
cannot end the scan automatically.
Check the [RF-only limits](legacy-clock.md#rf-only-review)
before using it. The baseband correction stays unchanged. A scan
started from Manual restores Manual after measuring the radio. The
correction follows that radio when you select it again.

For diagnostics, choose **Time → Copy time list** or **Frequency → Copy
frequencies**. Each copies every row to the clipboard as plain
text, including offscreen readings, details and the `[x]` or `[ ]` mark.
Copying works during a scan and leaves the checkmarks, calibration and
system clock alone. An empty list has its Copy button disabled.

For part of a list, check **Select text** in either calibration panel.
Both lists become read-only snapshots. Switch between **Time** and
**Frequency** to view them. Drag across the text and press
**Ctrl+C**. To copy the entire snapshot, use its Copy button or click
inside it and press **Ctrl+A**, then **Ctrl+C**. On macOS use Command
instead of Ctrl.

Reception and the live estimates continue while the snapshots stay fixed.
Uncheck **Select text** to see the latest checkmarks, review a time, sync
the clock or apply calibration. Leaving World Map PNT, starting a new time
scan or using **Clear received** also closes the snapshots.

**Hold correction** reviews one checked time offset. **Hold average**
reviews the mean of several checked offsets. **Apply calibration**
applies the frequency estimates to Legacy reception and paired Matrix
live FSK reception until reset or exit. The [oscillator menu limits](legacy-clock.md#oscillator-declarations)
expire separately. Developer mode adds **Prior calibration** beside
the scan settings for a recent independent calibration.
See [scan targets and calibration](legacy-clock.md#scan-and-review-several-references)
for listening times, the station location, selection criteria and limits.

With no time rows checked, **Hold latest time** reviews the latest full
reading. Choose **Release time** to return to the latest observation
or **Sync system clock** to apply the held one. Receiving and holding leave the clock
untouched. Browser builds have no system clock setter. See the
[clock guide](legacy-clock.md) for permissions, uncertainty, stale readings
and the effect of a failed write. Clearing location reports is independent
of time review.

## Recognized reports

| Received text | What is plotted |
| --- | --- |
| `CQ DX K1ABC FN42` in FT8 | K1ABC at the center of FN42 |
| `K1ABC W9XYZ R EN37` in FT4 | W9XYZ at the center of EN37 |
| `DE K1ABC QTH IS FN42 73` in Morse | K1ABC at the center of FN42 |
| `GRID JO21AB` in PSK | The center of JO21AB |
| `QTH 40.7N 74.0W` or `QTH 40.7,-74.0` in Olivia | 40.7° N, 74° W |

The [FT4 and FT8 protocol](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf)
and [WSJT-X guide](https://wsjtx.github.io/wsjtx/guide-full.html) describe
the order of callsigns in standard exchanges. The parser uses the sending
station's field and a four-character grid. It excludes acknowledgements
such as `RR73`, numeric signal reports and unsupported message formats.
Even a valid-looking grid in an erroneously decoded message can be wrong.

Other modes accept an explicit `QTH`, `GRID`, `LOC`, `LOCATOR` or
`MAIDENHEAD` followed by a 4, 6, 8 or 10 character
[Maidenhead locator](https://mysarl.org.za/wp-content/uploads/2024/12/The-Maidenhead-Locator-System.pdf)
or decimal coordinates. Use latitude then longitude, with south and west
negative, or include compass letters. A four-character square spans 2° of
longitude and 1° of latitude. Extra pairs refine the cell. For exchange
conventions see the [ADIF specification](https://www.adif.org/316/ADIF_316_annotated.htm).
Only the first valid report per short line is used. Text reception can
require a line ending, a word boundary in Morse or three seconds of idle.
Plain conversation, city names and callsign prefixes alone do not supply
coordinates.

As in the project's [station observation review](../_ref/satellite/Astra-6.3/ft4-satellite-evidence.md),
the mode and observation source matter. Reported grids alone do not identify
a propagation mechanism. See also the [signal strength and path limitations](legacy-modem.md#spectrum-search-and-its-limits).

## Rendering and provenance

The map uses an equirectangular projection centered on the Greenwich meridian.
Longitude increases to the right and latitude increases upward. All coordinates
are decimal degrees, and the map includes the poles. The projection is useful
for locating reported grid cells. Distances and areas become distorted near
the poles. The map shows reported locations and does not establish the
physical position of a transmitter.

The offline coastline geometry is derived from
[Natural Earth 1:110m land](https://www.naturalearthdata.com/downloads/110m-physical-vectors/110m-land/)
under its [public-domain terms](https://www.naturalearthdata.com/about/terms-of-use/).
The source was the
[v5.1.2 GeoJSON](https://github.com/nvkelso/natural-earth-vector/blob/v5.1.2/geojson/ne_110m_land.geojson),
SHA-256 `9e0729ee253ca7d7a5c4ae9395fb1902264c5377c52e224d13dd85010e2835d9`.
The retained `src/gui/legacy/world_land.inc` contains polygon rings in source
order, with longitude and latitude rounded to tenths of a degree. Consecutive
duplicate coordinates were removed. A sentinel separates rings, and holes use
the even-odd fill rule. The source GeoJSON is not needed at runtime.

The map renders a small graticule, land, water and station markers. Authenticated
markers use blue with a white outline. Other markers use orange. A cyan ring
identifies the selected observation. Click detection uses the same projection
and pixel geometry as rendering. The map is a bounded view of the observations
provided by the application, with a maximum of 1,024 rendered markers.
