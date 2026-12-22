# Operating requirements across the satellite catalog

Reviewed 22 December 2026. This review covers **11 radio plans on 10
spacecraft**. It updates the evidence in the [worldwide linear survey](operational-ssb-satellites.md)
and explains what belongs in an offline application that may run for years.

## What stays useful when the binary gets old

1. **Load orbital elements locally.** A current TLE describes a trajectory.
   It says nothing about a command to switch a payload on, a broken battery,
   a warm oscillator, a timer reset or the mode the operators want used.
   In Matrix, import the updated elements and save a snapshot to share them
   with Legacy. Recheck UTC, station and element epoch. Keep the original
   parent of any empirical correction. See [storage and recovery](../../../docs/matrix-satellite.md#import-and-save-local-predictions).
2. **Choose the intended signal.** The catalog gives satellite-frame RF.
   For inverting transponders, increasing the uplink frequency decreases
   the downlink frequency. Pair LSB up with USB down. For non-inverting
   plans use USB on both legs. Subtract or add the actual audio frequency
   to get the radio dial. Conversion LOs, Doppler and calibration are
   separate from the channel choice. FM voice uses a fixed pair and an
   access tone. A telemetry signal has no corresponding user uplink.
3. **Check service separately.** Illumination can be predicted from
   geometry. Timer phase, available battery energy, traffic, commands,
   modes, antenna nulls and successful activation usually cannot. Plan a
   complete common window with reserve for both endpoints. Listen for the
   requested service and check current operator guidance independently.
   Application advisories describe mechanisms or reported patterns. No
   outage date, externally reported spot, guessed daily mode or simulated
   duty-cycle phase sets the state of a real radio.
4. **Keep observations one way.** A power rise can be local interference.
   A Doppler-consistent line can be another satellite. A decoded callsign
   can belong to a terrestrial or overlapping path. An identified beacon
   strengthens the attribution but still leaves the relay and uplink
   untested. Only an operator initiates a transmission. No spot collector,
   network client, relay control service, automatic acknowledgment or
   received-message power feedback is required.

## Frequency and service checklist

MHz, before Doppler. Arrows pair **corresponding edges**, so an inverted
downlink runs high to low. These values use the [AMSAT linear list](https://www.amsat.org/live-linear-satellites/)
and the individual sources below. A frequency range describes the hardware.
Check emission restrictions, reference channels and applicable authorization
separately. An FT search preset is a listening starting point.

| Service | Uplink → downlink in MHz | What to check over multiple passes |
|---|---|---|
| [RS-44](https://www.amsat.org/two-way-satellites/rs-44/) · 44909 | 145.935–145.995 → 435.670–435.610 | 435.605 CW. Rotation fades, receiver sensitivity and measured translation error matter. Recheck the offset at the station. A deep fade is weak evidence for increasing power. |
| [JO-97 / JY1Sat](https://www.amsat.org/two-way-satellites/jo-97/) · 43803 | 435.100–435.120 → 145.875–145.855 | The [FUNcube team](https://funcube.org.uk/working-documents/funcube-telemetry-dashboard/) documents relay service after telemetry loss. Check the passband first. 145.840 BPSK is available as a deliberate historical check. Fast 70 cm uplink motion can spoil a burst near culmination. |
| [AO-7 A](https://www.amsat.org/two-way-satellites/ao-7/) · 7530 | 145.850–145.950 → 29.400–29.500 | Non-inverting. 29.502 CW. Check sunlight, which mode is on and local 10 m noise. Use the A-specific gain and ground noise. |
| [AO-7 B](https://www.amsat.org/two-way-satellites/ao-7/) · 7530 | 432.125–432.175 → 145.975–145.925 | 145.9775 CW per the mode-specific frequency table. Check local access to the unusual uplink, use low drive and listen for chirp. The 435.1 telemetry transmitter is separate. |
| [AO-73 / FUNcube-1](https://funcube.org.uk/overview/) · 39444 | 435.130–435.150 → 145.970–145.950 | 145.935 BPSK. Educational telemetry can operate alone. Check the actual uplink displacement and the team's [5 W into 7 dBi guidance](https://funcube.org.uk/2014/03/18/fulltime-transponder-test-amateur-mode/). |
| [FO-29 / Fuji-3](https://www.jarl.org/Japanese/3_Fuji/spec/spec.htm) · 24278 | 145.900–146.000 → 435.900–435.800 | 435.795 CW. Activation, undervoltage and shutdown in sunlight are possible. [AMSAT reports SSB and CW only](https://www.amsat.org/ans-081-amsat-news-service-bulletins/), including an explicit warning against digital modes. Legacy supports voice and Morse. Matrix starts unselected. Courtesy does not authorize digital operation. |
| [TO-108 / CAS-6](https://www.amsat.org/live-linear-satellites/) · 44881 in this catalog | 435.270–435.290 → 145.935–145.915 | Reported intermittent service around 2 s on and 5 s off. 145.910 CW and 145.890 telemetry have both been reported as unmodulated carriers. Verify uninterrupted service and [orbital identity](operational-ssb-satellites.md#intermittent-or-unconfirmed-linear-payloads) independently. |
| [QO-100 NB](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/) · 43700 | 2400.000–2400.500 → 10489.500–10490.000 | Non-inverting GEO envelope. Use the segments below. Check the footprint, converters, frequency references and a separate simultaneous downlink receiver. No direct IC-7100 microwave path. |
| [LASARsat](https://lasar.io/lasarsat/) · 62391 | Receive 436.925 | OK0LSR CW, also 9k6 telemetry. The [coordination record](https://iaru.amsat-uk.org/formal_detail.php?serialnum=987) describes several functions. Use identified CW arcs for acquisition, never assume continuous CW or linear service. |
| [SO-50](https://www.amsat.org/two-way-satellites/so-50-satellite-information/) · 27607 | 145.850 → 436.795 FM | 67 Hz voice access. A separate 2 s 74.4 Hz tone arms the ten-minute timer. Check for activity first. Data Pump never sends an activation burst. [AMSAT-UK](https://amsat-uk.org/beginners/how-to-work-fm-satellites/) also describes 436.800 and occasional upward 5 kHz steps. Try RX trim before changing the nominal plan. |
| [ISS / ARISS](https://www.ariss.org/contact-the-iss.html) · 25544 | 145.990 → 437.800 FM | 67 Hz voice access. Check [crew activities, radio state and other modes](https://www.ariss.org/current-status-of-iss-stations.html). Scheduled school contacts, packet and images use different arrangements. No SO-50 timer or alternate channel is implied. |

Matrix treats the last three as receive-only. Legacy provides the two
FM voice splits for operator PTT and supports beacon monitoring. Its
QO-100 preset is a converter reference only. Matrix has the attended
GEO converter path. Neither tab turns FM or a beacon into a linear relay.

## Which corrections transfer

For a local radial velocity positive on recession, let
`q = 1 − range_rate / c`. To first order the physical receiver observes
`q × (downlink + RX correction)`. Aim an independently calibrated
uplink at `(uplink + TX correction) / q`. Use the receiver's own range
rate for each ground station. A far station need not be approaching
when the sender is. Inversion affects the translation between channels,
not the sign of propagation. Follow the [dial examples](../../../docs/legacy-frequencies.md#satellite-search-presets).

* **RS-44.** The [two-pass comparison](frequency-acquisition.md) supports
  both a nominal and a displaced search. A return 2642 Hz below the
  435.610 MHz lower edge can arrive at 435.607358 MHz before Doppler.
  A nominal-only gate with 500 Hz tolerance discards it even if the
  operator tuned correctly. Live and synthetic receivers check separate
  physical windows. Raw sample validation and blind search retain that
  possibility at the edges of the ±30 ppm geometric sweep. Keep absolute
  RF in the log. This extension does not move the transmit band.
* **JO-97 and AO-73.** Both 1k2 telemetry channels benefit from placing
  their carrier near the middle of the USB filter. This is an activity
  check, with no BPSK packet decoder or direct orbital fit. A [JO-97
  uplink analysis](jo97-uplink.md) found that 250 ms dial steps at
  169 Hz/s give roughly 42 Hz jumps, twice the FT4 tone spacing. Holding
  a split and varying transmit audio continuously within an explicit
  timed burst addresses that impairment. It cannot establish actual
  transponder gain. On AO-73 the [cold input shift](https://funcube.org.uk/2014/03/18/fulltime-transponder-test-amateur-mode/)
  can reach +15 kHz. The [operator report](https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/)
  recommends separate uplink adjustment while tracking the downlink.
  A 20 kHz passband that slides by 15 kHz still admits only 20 kHz
  at any one temperature. A channel near an extreme needs verification.
* **AO-7.** The [engineering retrospective](https://www.amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=35)
  describes reduced array power and load-dependent instability. The
  [mode-specific table](https://www.amsat.org/two-way-satellites/ao-7/)
  resolves several less precise historical beacon descriptions. Treat
  each mode's carrier and tuning separately. Check predicted full shadow
  across the proposed train, launch allowance and remaining path. Try
  illuminated parts of a mixed pass. Penumbra is only potential service.
  The model samples at most 30 s apart and refines detected transitions.
  A grazing interruption or low supply can escape that test. Reset,
  command and a roughly 24 h A/B timer make live parity unknowable from
  UTC alone. The [simulation scenarios](spacecraft-health.md) exercise
  explicit hypotheses about these states.
* **TO-108.** A single radio can alternate between both references.
  The 30 s follow windows and 40 s scan tiles are receiver choices.
  They do not synchronize to the reported relay interruptions. Even
  a precisely timed 5.04 s FT4 or 12.64 s FT8 waveform exceeds a 2 s
  continuous interval. A partial decode, a changed duty cycle or an
  alternate RF source remains possible. A modeled continuous Matrix
  train has to fit entirely in an on interval in the interrupted
  scenario. Real forecasts are conditional on actual service.
* **Other receivers.** [LASARsat across passes](lasarsat-live-reception.md)
  supports local centering. A beacon-specific offset cannot be exported
  as a radio correction across bands. Broad FM energy has no unique
  carrier identity or oscillator interpretation. Matrix uses narrow SSB
  slices for activity. Legacy follows FM directly. On SO-50, search
  includes the reported upper channel and its own Doppler envelope.
  Automatic FM retuning by 5 kHz in response to received energy would
  risk following a neighboring signal.

The [2024 single-station orbit study](https://www.mdpi.com/2072-4292/16/5/912)
uses association across passes followed by a dynamical fit. A [2026
multi-station study](https://www.mdpi.com/1424-8220/26/18/5932) uses
a TLE prior and adaptively weighted observations of Iridium NEXT.
Multiple receivers and a known transmitting spacecraft constrain errors
that an unknown amateur uplink adds to a transparent relay. Neither
study establishes that a single FT caller, an anonymous carrier or a
receiver trim identifies orbital elements. Keep independent future-pass
validation, rejection of stationary lines and distinct caller histories.
See the [passive evidence review](passive-evidence.md) and the
[relay-slope experiments](relay-slope-tracking.md).

## Power, bandwidth and the return path

Evaluate ground EIRP, uplink loss, spacecraft receive noise, conversion
gain, available shared RF, downlink loss and receiving station noise
separately. In linear units an ideal transparent relay combines noise as
`1/(C/N₀)total = 1/(C/N₀)up + 1/(C/N₀)down`. A stronger downlink cannot
remove uplink noise. Load, antenna orientation, nonlinearity and local
noise add uncertainty. [Measured FT4 levels](ft4-received-levels.md)
constrain combinations of quantities. They cannot identify an unknown
caller's uplink EIRP or guarantee indoor reception. No uniform power
increase or percentage of shared output follows from those observations.
Use the [two-leg budget](transponder-budget.md), [thermal model](thermal-model.md)
and [power and overlap analysis](courtesy-operators.md).

For QO-100 the [AMSAT-DL plan](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/)
gives these candidate digital allocations. Keep the complete emission
inside one suitable segment. The nominal midpoint is a beacon.

| Uplink MHz | Downlink MHz | Service and maximum bandwidth |
|---|---|---|
| 2400.040–2400.080 | 10489.540–10489.580 | Digital, 500 Hz |
| 2400.080–2400.150 | 10489.580–10489.650 | Digital, 2700 Hz |
| 2400.365–2400.490 | 10489.865–10489.990 | Mixed, 2700 Hz |

Matrix defaults to 2400.100 → 10489.600. Check the full DATA tone
allocation, TX trim, sideband orientation and any hopping. The estimate
adds the larger of half a tone spacing and the symbol rate at each edge.
It does not measure sidelobes, reference error, drift, distortion or
converter images. Compare actual emissions and the current plan.
Use full duplex and keep the return below the beacon. Reduce immediately
on a LEILA warning. This is an attended use case. Special authorization
for unattended emergency operation cannot be inferred from a menu
selection. No FM operation on the narrowband relay.

## Dated evidence, kept out of live availability decisions

* [JARL's 21 December update](https://www.jarl.org/Japanese/3_Fuji/fuji3-202210.htm)
  supersedes the earlier expectation of continuous FO-29 operation from
  around 19 December. Continuous operation did not resume and ON
  commands were still failing. Preserve the earlier evidence of working
  passes. Treat the status at this review as uncertain, with no assumed
  return date. This also illustrates why a sunlight-only rule for FO-29
  would be misleading.
* [ARISS on 22 December](https://www.ariss.org/current-status-of-iss-stations.html)
  announced a planned voice-radio shutdown at 17:20 UTC for a spacewalk,
  with restart undetermined. The notice establishes a plan. Only a
  subsequent status report or observation could establish its execution.
* The [AO-73 October notice](https://www.amsat.org/ans-277-amsat-news-service-weekly-bulletins/)
  scheduled battery testing after extensive transponder operation.
  Eclipse-only and continuous operation are both poor permanent rules.
* Cross-checking the [AMSAT list](https://www.amsat.org/live-linear-satellites/),
  [community reports](https://status.amsat.org/) and the earlier worldwide
  survey found no additional verified operating linear SSB relay. The
  older list includes CatSat, whose [reported 30 November decay](https://www.amsat.org/ans-340-amsat-news-service-weekly-bulletins/)
  rules it out. [PUCHACZ](https://satlab.agh.edu.pl/puchacz.html) is a
  future candidate. [HADES-ICM](https://www.amsat.org/two-way-satellites/hades-icm/)
  uses FM/FSK. TO-108 remains an uncertain candidate. These classifications
  are a dated evidence assessment, not a guarantee of completeness or
  continuous service.

**A useful counterexample is SO-131 / UNNE-1B.** The [December AMSAT
bulletin](https://www.amsat.org/ans-340-amsat-news-service-weekly-bulletins/)
describes a 145.925 MHz input and 436.888 MHz output with level activation,
no access tone, periodic telemetry interruptions and Wednesday digital
experiments. The reported recurring plan included slow digital modes
such as FT4 on second and fifth Wednesdays. [AMSAT's packet list](https://www.amsat.org/live-digipeater-satellites/)
also distinguishes Wednesday use. Support for receiving a waveform via
USB equipment does not establish a linear SSB transfer function. Likewise
[HADES-L](https://www.amsat-ea.org/proyectos/) uses a 29.472 MHz USB input
and a 436.665 MHz FM output. Neither should inherit the linear relay
model or the SO-50/ISS access tone. SO-131's input lies inside both
AO-7 A and FO-29. A signal received on an overlapping input is another
reason to check the actual downlink, mode and pass before attributing
an observation. Data Pump does not track those two FM-output spacecraft.

The [native tests](../../../tests/test_satellite_recovery.cpp) check the
RF windows, [Legacy tests](../../../tests/test_satellite_legacy.cpp) check
radio plans, [link tests](../../../tests/test_satellite_link.cpp) check
placement, and [transfer tests](../../../tests/test_satellite_transfer.cpp)
exercise illumination. They cannot establish an on-air contact or measure
the condition of a particular spacecraft.
