# Satellite Recovery

Enable **Developer mode**, then choose **Satellite Recovery** at the end of
**Modem**. Use this page to find a missing relay, find it again on a later
visit, and collect measurements for the ordinary satellite modems. Each
damaged spacecraft is an untested case. A new failure mode can require
further software development. Recovery starts in **Simulation**, with
transmission off. Entering it releases the ordinary modems and cancels any
scheduled Matrix send.

For published orbits, **Predictions** separates the orbit and station
contributions to peak receive Doppler uncertainty in Hz. **Historical
sensitivity** uses [archived forecast comparisons](matrix-satellite.md#offline-forecast-uncertainty).
A blind fit cannot inherit a catalog object's longer listening window
from its number alone. Use its independent pass checks to assess it.

The live catalog map and pass outlook follow the [shared prediction files](matrix-satellite.md#save-reload-or-undo-changes).
With an identified receiver and matching station they also show checked
orbits and validated direct-beacon phase corrections from other modems.
A fitted orbit already incorporates the trajectory change. The parent
phase correction applies only when using the publication. A running search
retains its original fitting reference. Blind discovery and simulations
do not inherit these local fits.

## Export a recovered orbit

1. Open **TLE export** after a later pass has checked a blind orbital fit.
   This works for **Unknown transponder** and for a named search without
   usable elements. A provisional map pin, a short frequency track or an
   adjustment to an existing orbit alone cannot supply a new element set.
   Select a saved live discovery under the radio discovery source to export
   it without starting another search.
2. Choose **Recovered orbit**. Check the UTC epoch, last verification,
   reference frequency and residuals. Independent mode fits have separate
   entries. An association supported by both modes uses one shared fit.
   The target name describes the search. Spacecraft identity is uncertain.
3. Check **TLE number** against the destination tracker. Data Pump proposes
   a temporary local number, even for a named search. Change it to an
   unused value from 1 through 99999 if necessary. Data Pump reserves its
   own catalog numbers. Another tracker might already use the proposed
   number and replace an unrelated object on import. Reuse the same local
   number for later revisions of the same track.
4. Copy the preview or click **Save TLE**. **Export status** always shows
   the folder, normally `~/.local/share/datapump/satellites-predictions/exports/`.
   Each click writes a UTC-stamped pair with the same temporary number.
   The `-TLE.tle` file starts with `LOCAL` for a radio observation or `SIM`
   for a simulation. The `-OMM.kvn` companion carries the full fitted
   SGP4 numbers using [GP keywords](matrix-satellite.md#precision-and-its-limits).
   It has no title. Keep the `simulation-` prefix on both simulation files
   and use them only for tests. The normal prediction loader ignores
   the exports folder. The destination must support hard links to publish
   completed files without overwriting earlier exports. If saving fails,
   the preview remains available to copy or retry.
5. Import the file into a tracker that accepts local SGP4 elements.
   For a two-line input paste only lines 1 and 2 below the name. Set the
   observer location, time, pass elevation threshold and radio frequencies
   in that software. Compare the next rise, peak and Doppler with Recovery
   at the same site and UTC. Verify a new pass before scheduling around it.

Both files contain orbital geometry. They omit receiver coordinates, decoded
traffic, radio offsets, operating schedules and fit errors. A fitted
reference frequency can include oscillator and uplink errors. Drag is
unmeasured and modeled as zero. Recheck old fits, especially after long
silences. The [export measurements](../_ref/satellite/Astra-6.3/unknown-orbit-discovery.md#standard-tle-export)
separate the rounding error from the uncertainty of the original fit.
**Predictions → Save predictions** includes the full-precision local
record alongside the portable files for a recovered orbit and displays
its own destination folder. Export does not arm,
retune or automatically schedule a radio.

## Save and review a simulation

In **Simulation**, run a **No orbit** or AO-7 sunlight scenario. In
**Unknown transponder · simulation**, run a search for moving signals.
Open **Predictions**. When a later pass verifies an orbit, **Save
predictions** writes the checked fits together in one timestamped
`.simorbit` file and two matching `-TLE.tle` and `-OMM.kvn` files.
Both portable files contain all the checked orbits with temporary
numbers, including separate numbers for independent AO-7 mode fits.
Use these files only for simulation. The normal prediction loader
ignores this folder. The page shows the folder and the saved filename.
The usual Linux folder is
`~/.local/share/datapump/satellites-predictions/simulation/`.
The button becomes available again when new checks or fits arrive.
If writing fails, the checked results remain available for another attempt.

The checks depend on the search. A named TO-108 fit can qualify with two
distinct slots on a later pass. An anonymous fit needs at least four
training arcs and four later check slots as well as the fit quality checks.
Provisional tracks, short RF forecasts and simulations that only use
existing elements have no new orbit to save.

After the search stops, use **Prediction view** in either simulation source
to review one of the 32 most recent valid saves, including after a restart.
The forecast uses the stored receiver coordinates, full-precision fitted
elements and simulated UTC. A named fit also preserves the predicted
receive frequency for the specific pass peak where the surviving fits
agreed, when available. The filename uses the computer's save time.
**TLE export** follows the selected view and labels the export `SIM`.
Choose **Current search** to return. The map keeps showing the current
search. Reviewing a file leaves the station, live tracking and radio
unchanged. Only the `.simorbit` file contains the simulated receiver
location and fit statistics. All three files omit received text,
probe settings and raw observations.
They support reviewing predictions and exporting elements. Continuing
an active search still requires its in-memory observation history.

## Search without a catalog entry

### Try the example

Select **Unknown transponder · simulation** under **Source** and leave
**FT4 probes** off. For the Cedar Park example, use **Center frequency
(Hz)** 145825000 and **Search width (Hz)** 10000, then **Start search**.
The simulator plays synthetic FT4 and FT8 through the receiver, skipping
the long quiet intervals between passes. Two transmitting sites and a
direct signal share a CQ. The receiver searches both tone orders. The
simulation uses ascending FT4 and descending FT8, and continues until
both have later checks or the observation windows run out. The example
frequency is a test fixture. The receiver gets no catalog entry, initial
orbit or nominal tone frequency.

1. **Survey** shows which parts of the receive interval have been visited.
   **Evidence** lists individual receptions, partial support and probe
   attempts. Short RF tracks help the receiver listen again within a pass.
   Their numbers are separate from the orbit IDs.
2. **Overview** starts with an empty map. A provisional fit can appear
   after four separate passes spanning at least six hours. Compare **Map**
   and **Globe** for its position, future path and geometric visibility.
   The footprint says nothing about transmitter health or link margin.
3. **Predictions** shows each local **Unknown #** with mode, estimated
   tone-zero rest frequency, epoch, mean elements, period, fit residual
   and later checks. Look for up to three passes exceeding 3° in the next
   24 hours, with UTC times and predicted received tone-zero Hz at the
   beginning, peak and end. These are signal frequencies, before the USB
   audio offset. A separate later pass must agree with the frozen fit
   before it can be marked **checked**. One spacecraft may have several
   local IDs. A checked orbit does not identify the spacecraft or prove
   that the signal came through a transponder. **Reversed tones** describes
   the received audio. The transmitter's sideband also affects tone order.
4. For a checked live fit, look for **Orbit comparison only** in Predictions.
   It lists nearby objects from recent local elements and shows whether
   the estimated frequency lies inside each nominal linear passband.
   Eight position comparisons over one revolution must all be within
   200 km. An absent comparison may just mean missing or old local elements.
   Comparison results never select a relay for transmission.

### Search and revisit a live downlink

Choose **Unknown transponder · IC-7100** with radio access enabled.
Enter the receive center and **total** width in whole Hz at the radio,
after any external converter. Select a **Frequency range** containing
the whole interval. Start receive-only with **Start search**. Keep
the receiving site and UTC clock stable. The search runs until **Stop**.

* Try a narrow interval first. Each 15 s visit covers at most 1.6 kHz.
  At least every other visit continues the sweep, interspersed with
  motion or orbit follow-ups. A 10 kHz window takes seven blind visits,
  about 105–210 s of listening per sweep. At 2 MHz, a sweep needs at
  least 5 h 12 min 30 s. Tuning, probes and processing add time. An
  entire pass can fall between visits.
* A gap of 20 minutes in moving observations normally closes a pass.
  Within one session, stop and resume with the same receiver, site,
  clock and RX interval to keep accumulating evidence. To inspect a
  fit, stop and click its row or map marker. In live mode this recenters
  **RX** on the fitted frequency and disarms probes. Changing the RX
  window starts a new collection of raw observations.
* **Predictions → Save predictions** appends later-checked live fits as
  individual timestamped files in the shared predictions directory under
  `discovery/` (usually
  `~/.local/share/datapump/satellites-predictions/discovery/`).
  The newest valid observation for each local ID loads on return to live
  discovery. Up to 32 are displayed. Fits over 28 days old are excluded.
  Move an unwanted file out of this directory and reopen the source to
  fall back to an older valid record. The records include the receiver
  coordinates. Each new `.orbit` record also has `-TLE.tle` and `-OMM.kvn`
  companions with the same stem and a proposed local tracker number.
  Use those two files for sharing geometry and keep the `.orbit` record
  private. Recovery reads the private record for identity, validation and
  site context. Check the proposed number for collisions before use, or
  choose another number in **TLE export**. Simulation and provisional fits
  cannot be saved here.
  They never become catalog entries or scheduled transmission targets.

The orbit search needs recurring, individually decoded, moving signals
consistent with a stable satellite-frame frequency. Its present fit
covers low-eccentricity LEO and 10 MHz–1 GHz downlinks. A broader
receiver search may yield useful evidence without a fit. Review the
[experiment and limitations](../_ref/satellite/Astra-6.3/unknown-orbit-discovery.md)
before drawing conclusions about unusual orbits or changing uplinks.

### Optional probes during discovery

The receive and transmit intervals are independent. Enter **Probe
center (Hz)** and **Probe width (Hz)** for an operator-chosen interval
1 kHz to 2 MHz wide, entirely within **Frequency range**. **No TX below
30 MHz** starts checked and rejects the whole probe interval if any
part lies below 30 MHz. It leaves HF reception available. Entering live
discovery clears both TX fields and restores the exclusion.

Unknown-transponder discovery has no reliable satellite elevation.
Choose a fixed TX power (initially **4 W**) to enable live probes. Auto
still allows listening. Verify the local CQ and shared duty, then check **FT4
probes** last. Confirm the live button reads **Start RX + TX**. Each
probe uses a randomly selected guarded frequency in that TX interval.
Received callsigns, motion and estimated orbits never decide what or
where to transmit. The operator must independently establish suitable
frequencies and check restrictions on any suspected relay. Record the
return with a second receiver or independent observer. See
[supervised operation](#optional-supervised-probes).

## First catalog search

1. On **Overview**, select one or more linear relay modes. A check marks a
   search target, including when the published orbit places it below the
   horizon. Click either the list or a map pin. AO-7 A and B share a pin
   and have separate list entries. Choose **Globe** and drag to rotate.
   Outside **No orbit** experiments the map uses current local predictions and geometric visibility. It
   cannot confirm a signal, the relay's power state or the orbit of an
   unidentified transmitter.
2. Check the station on **Predictions**. The page uses the Legacy station,
   the saved site, or Cedar Park, Texas as a fallback. Right-click the map
   before starting to place the station. A point chosen on a small map
   can be many miles off. Set a more precise position and an honest radius
   in the satellite controls before collecting precision measurements.
   Keep the receiver stationary and its clock continuous. GPS and Internet
   access are unnecessary. Correct UTC and station geometry still matter
   for relating an observation to a predicted pass.
3. Try **Periodic gaps** with TO-108. The simulation uses two synthetic
   callers and an independent short arc. Fixed power is the simulated
   remote station's omnidirectional EIRP. Compare **Omni**, **Fixed beam**
   and **Random aim**, then try **Displaced orbit**, **Random gaps**,
   **Collision**, **Continuous** or **Silent relay**. These short exercises
   leave the ordinary map and forecast on the real catalog. For a full
   multi-day experiment use [No orbit](#recover-a-pass-without-predictions).
4. For live reception, choose **IC-7100 USB**, then select targets again.
   This resets the radio power choice to **Auto** and clears the probe checkbox.
   Leave **FT4 probes** off. **Start search** claims the paired serial port
   and built-in USB audio after the other controllers release them. It
   receives in wide USB-D. The search stays active until stopped or a
   station fault occurs. Switching modem, disabling Developer mode, or
   closing the application stops the worker and disarms transmission.
5. Check **Survey** for coverage and **Evidence** for the newest candidate
   signals. **Predictions** shows the next two predicted opportunities in
   the coming day above 5°, local listening hints, progress toward better
   predictions and available corrections. Stop before changing targets or
   radio settings. Save useful direct-beacon measurements or checked
   discovery orbits before leaving the page.

## Recover a pass without predictions

Choose **Simulation**, select **TO-108** alone and set **No orbit · fixed TX**.
Leave **FT4 probes** off. Choose **Omni**, 150 W simulated remote EIRP and
±25 km/s. Use Cedar Park, Texas for the documented example. Press **Start
search** and watch **Predictions**. This exercise needs no radio. The
simulation runs as fast as the receiver can process the visits.

The receiver knows the site, UTC and the relay's radio plan. Its initial
map has no satellite pins. It searches even while the spacecraft is below
the horizon. An *arc* is a group of distinct checked FT4 measurements
that move together during one passage. The receiver needs at least four
separated arcs, 12 readings and six hours of data to try a fit. It can
need considerably more. The map then shows a **candidate**. Its location
is a model estimate, including while verification is pending.

To check the fit, the receiver freezes the orbit and frequency bias and
aims a fresh decoder on a later pass. **Later reception verified** requires
at least two distinct checked slots on that forecast with no more than
350 Hz worst disagreement on the accepted moving sequence. The display
reports the period, training error, later error, next available local
window above 3° and predicted FT4 tone-zero RF at its peak. A competing
solution can prevent steering. A conflicting pass can retire an unverified
fit. For an already checked fit, a single contradictory moving arc triggers
a recheck without refreshing the prediction. A successful later check
clears the conflict. A second separated contradiction suspends steering.
The receiver keeps one dormant hypothesis per orbit model until its
original expiry. Fresh motion on a previously verified band can bring it
back as a candidate. Only a separate later pass can verify it again.
By default, the experiment stops when it has checked an orbit for each
selected spacecraft. A check on one transponder leaves the other mode
unverified. The AO-7 experiments also require a successful forecast after
at least three days between usable arcs. Press **Stop** to end a search
with insufficient reception.

| Scenario | What the simulated receiver must find |
|---|---|
| No orbit | A hidden catalog trajectory with distant transmitters correcting their uplinks. TO-108 has a weakened relay and periodic interruptions. |
| No orbit · gaps | A similar search with irregular bursts and missing openings. |
| No orbit · moved | An invented inclined orbit, independent of all element files. The distant transmitters compensate for motion. |
| No orbit · fixed TX | An invented orbit and nearby transmitters without Doppler correction. Neither end has predictions. The receiver tests both uplink models in every scenario. |
| AO-7 sunlight | An invented orbit, two mutually exclusive transponders, a weakened relay and days without bus power. Distant callers correct their uplinks. |
| AO-7 · TO-108 gaps | Adds a two-second opening every seven seconds. The simulated uplink is a nearby fixed-frequency station. |
| AO-7 · irregular gaps | Varies and skips openings, hours and entire activation periods. The relay frequency can shift after a restart. |

### Recovering an intermittent relay

Select **AO-7 · irregular gaps** to try the most severe example. Both
modes are selected automatically. Use the same site and search width as
above, with **Omni** and 150 W of simulated remote EIRP. The radio is
unused. Watch **Predictions** for the observation count, simulated dates,
estimated sunlight at the next geometric peak and measured forecast error.
A sunlit pass is a chance to listen. Power and operating mode remain unknown.

The A/B comparison asks whether both observed signals could come from
the same trajectory. It tests one orbit with separate frequency offsets
alongside an independent orbit for each mode, including different uplink
correction practices. Look for three possible results.

* **Orbit association unresolved** means the evidence is sparse, stale
  or ambiguous. One usable pass forecast can still be valuable.
* **Consistent with one orbit** means each mode's separate fit predicted
  the other mode's later motion repeatedly and the joint fit passed
  independent checks on both. Different spacecraft can share an orbit.
* **Different orbits supported** means that later passes repeatedly
  contradict the opposite trajectory in both directions. The receiver
  follows separate forecasts and withholds the common simulation pin.
  Interference or another transmitter can also cause a disagreement.

Each mode shows checks of its current individual fit. **Across fits**
counts successive qualifying passes that agree or conflict with the
other mode's orbit. Replacing a fit can restart the first counter while
leaving earlier comparisons useful. You need evidence in both directions.

The examples assume frequent FT4 traffic during usable openings. Forecast
accuracy applies to this station and the tested receive signal. An accurate
local estimate alone cannot establish identity or a safe uplink.

### Keep a recovered prediction up to date

On **Overview**, check **Maintain after recovery**, select the targets
to keep listening to and press **Start search**. You can do this before
the first search or restart after inspecting its result. Changing this
option disarms probes. Leave them off for passive maintenance until
**Stop**. If you explicitly re-arm **FT4 probes**, their independent
schedule continues until stopped, including after a successful recovery.
The three AO-7 solar experiments always run without probes. Received
traffic never triggers a transmission. For live reception, the **Blind LEO** estimator
runs for missing or old elements. Near a current published orbit the
ordinary beacon and relay learners continue as described below.

New observations can produce a proposed update. The receiver keeps the
verified forecast until a later pass shows lower total squared error
without a larger worst error. It also compares up to three previously
verified fits in case a recent update extrapolates poorly over a long
silence. **Predictions** reports improvements, declined proposals and
restored fits. After a day without a check, treat a forecast as an aged
search estimate. After 28 days without confirmation the fit expires.
The receiver can still combine up to 12 arcs spanning 42 days.

Resume during the same application session with the same receiver, site
and radius. Simulations have a separate history and resume at the saved
simulated time with the same scenario, antenna and power. Starting a
simulation without maintenance starts over. Closing Data Pump discards
the in-memory search estimates. [Save the simulation](#save-and-review-a-simulation)
or [export the checked fit](#export-a-recovered-orbit) before clearing the
search, changing targets or leaving Recovery. For named radio searches,
**Save predictions** applies only to direct-beacon learning tied to
existing elements. It never publishes a blind estimate.
See the [multi-day simulation results](../_ref/satellite/Astra-6.3/ao7-dormant-recovery.md)
and the [original no-orbit trials](../_ref/satellite/Astra-6.3/cold-recovery.md).

## Reading the evidence

| Display | Interpretation | Useful next step |
|---|---|---|
| Dark or blue range | Unvisited or visited frequency interval, scaled separately in each row | Complete more sweeps. A burst can fall in the time spent elsewhere. |
| Amber candidate, e.g. 28/87 × 1 | Partial FT4 data support. Noise, another user or a bad alignment can look similar. | Watch for a later compatible slot. |
| Joined | Multiple compatible slots yielded a checked FT4 or FT8 word. They can establish local activity during a relay outage cycle. | Seek another pass with fresh evidence. Reusing a fragment cannot validate a forecast. |
| Content only | Matching data could be reconstructed across incompatible or ambiguous RF paths. | Treat the text as a clue. These endpoints do not train or verify motion. |
| Decoded, green | A complete message was recovered. A callsign is unauthenticated. | Check frequency and drift on later visits. Overlapping relays and terrestrial stations can produce the same message. |
| Next RX and later checks | An estimate of tone zero in the next receiving window, and independent checks against earlier predictions | Follow the short arc while retaining blind coverage. |
| Possible local revisit | Consistent recurrence in the listening history, including a later check | Listen at the indicated UTC and frequency. It might reflect a ground station's schedule. |
| FT slopes | Independent waveform fits with measurement uncertainty | Collect diverse callers over multiple passes at a known site. |
| CW samples | Motion-screened observations of a cataloged direct carrier | Collect separated arcs including later validation passes. |

The white stripe is the last or current dial plus 1.5 kHz for that row.
The strip retains the strongest result in each bin during a run. Sweep
counts track completed blind visits separately. The event list holds up to
128 entries, newest first. RF is the estimated absolute downlink of FT4 or FT8
tone zero at burst onset. Times are UTC, or synthetic UTC in simulation.
Fragment association requires overlapping coded **data**. Common sync
or an initial CQ field alone is insufficient. Signals with different
payloads can come from the same person without being safe to combine.
Conversely, **identical callsigns, grids and even entire messages can come
from different places**. The receiver keeps RF alternatives and separate
FT4 and FT8 histories. It never looks up a callsign to assign the uplink
site. A 58-position DATA count identifies FT8 and 87 identifies FT4.
The [multisite tests and limitations](../_ref/satellite/Astra-6.3/multisite-discovery.md)
describe where two paths can remain indistinguishable.

**Frequency range** filters the catalog. **Amateur HF/VHF/UHF** is the
default. **HF/VHF/UHF** broadens the search limits. With today's catalog
the two menus can have the same targets. **Incl. microwave** includes
QO-100 NB. Receiving that mode requires a suitable converter and the
low-side receive LO configured in Legacy Satellite. A menu choice cannot
give an IC-7100 direct microwave capability. FM and beacon-only entries
have no linear FT4 channel. FO-29 and QO-100 are receive-only in this
procedure. See [individual spacecraft requirements](../_ref/satellite/Astra-6.3/operating-requirements.md).

**Velocity search** sets a two-sided search allowance on both links,
including offsets well beyond normal LEO Doppler. ±25 km/s is the default.
A larger bound takes longer to revisit each frequency. It does not imply
such a speed is consistent with a bound Earth orbit. The receiver
alternates nominal or predicted windows with a shuffled sweep of every
tile, plus bounded follow-ups and direct-beacon visits. Each capture
lasts 15 seconds. The fragment search tests slopes within ±300 Hz/s
for FT4 and ±48 Hz/s for FT8. One USB receiver can miss a rapidly moving signal even
with full tile coverage.

## When a prediction can be used

* A **short RF forecast** only aims the receiver over the next seconds.
  It expires with age or excessive uncertainty. The separate **local
  revisit** estimate requires at least three training arcs and a fourth
  check. Each arc requires at least two distinct slots. A verified join
  can supply those slots during severe interruptions. Joins span at most
  three minutes, while separate arcs require at least 20 minutes of
  separation. The estimate suggests one future listening opportunity.
  Both forecasts are temporary.
* **Blind LEO** also runs during live searches for a missing element set
  or one more than 14 days from its epoch. It can steer local FT4/FT8 receive
  visits while retaining sweep visits. The ordinary live map and shared
  orbital files remain separate. This mode has simulation coverage only.
* **FT4 relay learning** requires a compatible LEO orbit and station radius
  at most five miles. A second decode of the original audio measures drift
  and its uncertainty. A qualifying multi-caller, five-pass fit can
  correct local receive timing within a small ±12 s neighborhood for up
  to a day. It cannot retarget a transmitter. Relay observations, including
  caller fingerprints, burst times and grids, stay in memory. A missing
  relay fit can coexist with many good FT4 messages.
* **Direct beacon learning** is available on RS-44, AO-7 A/B and FO-29.
  A phase and phase-rate estimate must survive separate later passes.
  Expect at least four passes for an exact site or five for an area.
  An accepted correction changes the future forecast and the map. Its
  lifetime is seven days from validation. These corrections can be used
  with the same elements and station by both satellite modems.
* For a named satellite, **Save predictions** appends live direct-beacon
  learning to the shared local
  [predictions directory](matrix-satellite.md), normally
  `~/.local/share/datapump/satellites-predictions`. Save before a fit is
  complete to continue a multi-pass collection later. The file retains
  the original elements and their measurement context. Changing site
  or receiver can retire old learning. A conflicting simultaneous update
  requires reloading. Reopen the ordinary satellite page to reload local
  updates. **Clear evidence** clears the displayed search history. It
  leaves qualified measurements and saved files intact. After stopping,
  **Discard unsaved** on **Predictions** reverts pending observations
  without changing files. Simulation,
  received text, unverified fragments and provisional RF tracks never
  become shared orbit updates.

If repeated arcs contradict the catalog, keep **Survey** running with a
broad allowance. A phase correction cannot fix a different orbital plane
or arbitrary eccentricity. Compare additional observers, a known beacon
or an independently obtained replacement element set. Consult the
[passive orbit estimation guide](../_ref/satellite/Astra-6.3/passive-orbit-estimation.md).
No satellite identification, command link, telemetry authentication or
spacecraft control is implied by a match. Once a useful pass is found,
use the ordinary Legacy or Matrix satellite page for communications.

## Optional supervised probes

Configure your own callsign and four-character grid in **Legacy Modem →
Templates**. Verify the displayed **CQ** in Recovery. Choose TX power
and duty, check **FT4 probes** last and start the run. The probe contains
only the local CQ, e.g. `CQ AB3PI EM10`. There is no reply, repetition
train or courtesy envelope.

Tracked radio probes default to **Auto**. Each uses the [Legacy elevation
profile](legacy-modem.md) at the predicted station elevation near the next
FT4 slot and holds that setting through the probe. The IC-7100 rounds
Auto up to the next sufficient whole-percent setting within its band
rating. Fixed power rounds down and needs no elevation estimate.
Unknown-transponder discovery still requires fixed power to transmit.

Tracked Auto probes can temporarily raise a weak paired Linux IC-7100
codec to **−8 dB** at USB MOD **44/255**. At USB MOD 1–43, or on fixed
power at 1–44, the reference is −12 dB. Recovery checks the pairing and
playback again before PTT. The live probe log records radio settings,
playback and available meter readings. Verify actual RF power separately,
especially below the first step, where the station needs attenuation.
See the [shared drive checks](matrix-satellite.md#transmitting-under-direct-control).

Simulation uses a remote caller EIRP of 50 W for Auto or the selected fixed
watts. Reception success and received text never control probe power.

The first probe becomes eligible after a receive visit. Catalog probes
rotate through eligible targets and use their nominal uplinks and
inversion settings. Unknown-transponder probes use the separate TX
window and USB-D. Both choose random tone-zero frequencies with a 150 Hz
edge guard and use the next FT4 UTC slot. The **1% default is total**. Even
counting only 5.04 s of modulation gives at least 504 s between starts.
Measured PTT time, reception, processing and slot alignment can extend
the interval. The running application retains the radio cooldown across
stops, target changes and mode changes. Separate processes and restarts
do not coordinate airtime. A half-duplex station cannot hear its own
probe through the relay. Obtain independent reception evidence.

Keep the radio supervised. The search deliberately works outside
predicted visibility. Verify current permissions, band plan, pointing,
RF output, simultaneous users and relay condition independently before
arming. Low duty does not limit peak load or guarantee a clear channel.
Simulation values up to 1.5 kW cannot transfer to the IC-7100 controls.
Uncheck probes or press **Stop** to disarm. Inspect the radio if release
or restoration cannot be confirmed. There is no network service or
automatic download.

See the [technical results and failure cases](../_ref/satellite/Astra-6.3/recovery-workbench.md).
