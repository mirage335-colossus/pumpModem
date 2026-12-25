# Satellite Recovery

Enable **Developer mode**, then choose **Satellite Recovery** at the end of
**Modem**. Use this page to find a missing relay, find it again on a later
visit, and collect measurements for the ordinary satellite modems. Each
damaged spacecraft is an untested case. A new failure mode can require
further software development. Recovery starts in **Simulation**, with
transmission off. Entering it releases the ordinary modems and cancels any
scheduled Matrix send.

## First search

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
   This resets the radio power choice to 5 W and clears the probe checkbox.
   Leave **FT4 probes** off. **Start search** claims the paired serial port
   and built-in USB audio after the other controllers release them. It
   receives in wide USB-D. The search stays active until stopped or a
   station fault occurs. Switching modem, disabling Developer mode, or
   closing the application stops the worker and disarms transmission.
5. Check **Survey** for coverage and **Evidence** for the newest candidate
   signals. **Predictions** shows the next two predicted opportunities in
   the coming day above 5°, local listening hints, progress toward better
   predictions and available corrections. Stop before changing targets or
   radio settings. Save useful live observations before leaving the page.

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
solution can prevent steering. A contradiction can retire the estimate.
Once every selected relay has a checked prediction the simulation stops
for inspection. Press **Stop** yourself if reception remains inadequate.

| Scenario | What the simulated receiver must find |
|---|---|
| No orbit | A hidden catalog trajectory with distant transmitters correcting their uplinks. TO-108 has a weakened relay and periodic interruptions. |
| No orbit · gaps | A similar search with irregular bursts and missing openings. |
| No orbit · moved | An invented inclined orbit, independent of all element files. The distant transmitters compensate for motion. |
| No orbit · fixed TX | An invented orbit and nearby transmitters without Doppler correction. Neither end has predictions. The receiver tests both uplink models in every scenario. |

These experiments model linear LEO relays with frequent FT4 traffic.
The fitted orbit can help aim a receiver for a day after the fit. A
successful check at one site does not establish satellite identity,
worldwide positional accuracy, or a safe uplink. The estimates stay in
the recovery session. **Save predictions** cannot publish them. See the
[measured examples and limitations](../_ref/satellite/Astra-6.3/cold-recovery.md).

## Reading the evidence

| Display | Interpretation | Useful next step |
|---|---|---|
| Dark or blue range | Unvisited or visited frequency interval, scaled separately in each row | Complete more sweeps. A burst can fall in the time spent elsewhere. |
| Amber candidate, e.g. 28/87 × 1 | Partial FT4 data support. Noise, another user or a bad alignment can look similar. | Watch for a later compatible slot. |
| Joined | Multiple compatible slots yielded a checked FT4 word. They can establish local activity during a relay outage cycle. | Seek another pass with fresh evidence. Reusing a fragment cannot validate a forecast. |
| Decoded, green | A complete message was recovered. A callsign is unauthenticated. | Check frequency and drift on later visits. Overlapping relays and terrestrial stations can produce the same message. |
| Next RX and later checks | An estimate of tone zero in the next receiving window, and independent checks against earlier predictions | Follow the short arc while retaining blind coverage. |
| Possible local revisit | Consistent recurrence in the listening history, including a later check | Listen at the indicated UTC and frequency. It might reflect a ground station's schedule. |
| FT slopes | Independent waveform fits with measurement uncertainty | Collect diverse callers over multiple passes at a known site. |
| CW samples | Motion-screened observations of a cataloged direct carrier | Collect separated arcs including later validation passes. |

The white stripe is the last or current dial plus 1.5 kHz for that row.
The strip retains the strongest result in each bin during a run. Sweep
counts track completed blind visits separately. The event list holds up to
128 entries, newest first. RF is the estimated absolute downlink of FT4
tone zero at burst onset. Times are UTC, or synthetic UTC in simulation.
Fragment association requires overlapping coded **data**. Common FT4 sync
or an initial CQ field alone is insufficient. Signals with different
payloads can come from the same person without being safe to combine.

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
lasts 15 seconds. The receiver tests slopes within ±300 Hz/s in the
fragment path. One USB receiver can miss a rapidly moving signal even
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
  or one more than 14 days from its epoch. It can steer local FT4 receive
  visits while retaining sweep visits. The ordinary live map and shared
  orbital files remain separate. This mode has simulation coverage only.
* **FT4 relay learning** requires a compatible LEO orbit and station radius
  at most five miles. A second decode of the original audio measures drift
  and its uncertainty. A qualifying multi-caller, five-pass fit can
  correct local receive timing within a small ±12 s neighborhood for up
  to a day. It cannot retarget a transmitter. Matrix Listen can replay the
  saved measurements against the same parent. A missing relay fit can
  coexist with many good FT4 messages.
* **Direct beacon learning** is available on RS-44, AO-7 A/B and FO-29.
  A phase and phase-rate estimate must survive separate later passes.
  Expect at least four passes for an exact site or five for an area.
  An accepted correction changes the future forecast and the map. Its
  lifetime is seven days from validation. These corrections can be used
  with the same elements and station by both satellite modems.
* **Save predictions** appends new live learning to the shared local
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
Templates**. Verify the displayed **CQ** in Recovery. Choose fixed power
and duty, check **FT4 probes** last and start the run. The probe contains
only the local CQ, e.g. `CQ AB3PI EM10`. There is no reply, repetition
train, automatic power adjustment or courtesy envelope. Received text,
reception success and inferred corrections never supply a probe message,
frequency or transmit power.

The first probe becomes eligible after a receive visit. Subsequent probes
rotate through eligible targets, each on a new random frequency inside
its nominal uplink with a 150 Hz edge guard. The emitter uses the target's
inversion and the next FT4 UTC slot. The **1% default is total**. Even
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
