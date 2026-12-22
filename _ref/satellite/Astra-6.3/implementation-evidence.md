# Satellite tab evidence and limits

**Reading the dated results.** The [Cedar Park lessons](field-lessons.md)
reconcile the 21–22 December UTC radio observations with the current
Legacy and Matrix paths. The original implementation description below
is a 20 December snapshot. For direct USB data modes and PTT see
[the later update](#field-recordings-in-the-application). For the two
radio legs, simultaneous users and Auto drive see the [relay model](relay-envelope.md)
and [power calculation](automatic-demand.md). The attended FT4 attempts
did not exercise scheduled Matrix delivery.

Review date 20 December 2026. This note applies the existing satellite studies to the offline Matrix interface. It describes conditional calculations and evidence, with no live radio or on-air qualification. See [signal model](signal-model.md), [station control](station-control.md), [IC-7100](ic-7100.md), [Matrix receiver](matrix-receiver.md), [passive measurements](passive-measurements.md) and [link and coexistence](link-and-coexistence.md) for the underlying derivations and sources.

## What the interface can establish

An orbital prediction and an explicit frequency plan can supply a geometric visibility estimate and signed tuning trajectory. They cannot establish transponder activity, an RF path, a usable antenna pattern or permission to transmit. Each satellite mode needs its own mapping and restrictions. A point on the map represents the subpoint. The horizon footprint assumes an unobstructed spherical Earth and zero elevation, and is larger than the actual radio service area. A nearby satellite with a similar path can produce similar observed Doppler.

The [2025 LEO terminal study](https://www.mdpi.com/2673-4001/6/4/81) develops staged carrier detection, frequency estimation and uplink precompensation before data is decodable. Its §§1–2 assume regenerative Ku/Ka-band links and a dedicated access channel, and discuss directional spatial isolation. Those assumptions differ substantially from a shared amateur linear transponder and an omnidirectional antenna. Its thresholds and false-alarm rates cannot be imported as Matrix guarantees. Its caution that downlink-based precompensation assumes Doppler dominates oscillator errors is particularly relevant here.

The [2025 ESA conference study](https://conference.sdo.esoc.esa.int/proceedings/sdc9/paper/282/SDC9-paper282.pdf) reports systematic biases in MEO TLE-based pseudo-observations and cases where fitting worsens future predictions. Its selected cases and reference ephemerides differ from amateur LEO. The [related preprint](https://arxiv.org/abs/2412.15793) reports improvements for selected MEO cases, including approximately 5 km to 1 km in post-fit position error, with external reference information. This is not a bound on month-old LEO TLE errors. Refit only identifiable parameters and compare frozen predictions on later passes. Retain the original elements and the provenance of any local correction.

## Frequency and control error

For a positive receding range rate, the first-order downlink factor is q = 1 − range_rate/c. Let U and D be spacecraft-frame centers and s be −1 for an inverting transponder or +1 for a noninverting one. A desired spacecraft offset x gives uplink ground RF (U+x)/q_u and expected downlink ground RF q_d(D+s x). The two factors can differ for geographically separated stations. For a suppressed-carrier USB receive dial, subtract the desired positive audio center from the expected downlink RF. For LSB transmit, add the desired audio center to the desired ground RF. LSB transmit and USB receive preserve tone order for an inverting relay. Verify the radio's actual mode and filter conventions using two distinct tones in a nonradiating setup. Noninverting modes need a different sideband choice for the same tone order. A transverter adds an independent frequency mapping and possible inversion.

The [IC-7100 service-manual evidence](ic-7100.md) gives a conditional ±0.5 ppm specification at 430 MHz after warmup. At 435.64 MHz this corresponds to ±218 Hz, and at 145.965 MHz to ±73 Hz. These are scale conversions, with no assumed probability distribution. They exceed the Matrix 6.25 Hz base-grid spacing. Calibration, temperature, mode, converter and shared-reference correlations matter. A CAT setpoint or successful Hamlib reply does not measure the RF frequency or prove phase continuity.

Let L bound the frequency slew in Hz/s, and Δ the interval between effective radio updates. A causal zero-order hold can accumulate LΔ Hz error. A perfect midpoint setpoint can reduce that component to LΔ/2, provided the actual command takes effect at the assumed time. Latency τ adds up to Lτ, and quantization, oscillator error and orbit error are separate. The ideal overhead 400 km example in [signal model](signal-model.md) has L about 201 Hz/s at 435.64 MHz. At 0.2 s this is about 40 Hz causal or 20 Hz midpoint error. A 0.1 s unknown delay adds up to 20 Hz. These numbers are conditional examples, not worst-case bounds for all orbits. A 5.12 s Matrix word centered on a linear 201 Hz/s residual would sweep about 1,029 Hz without correction. The default 160 ms cell sees about 32 Hz change under that residual. A 1 Hz numeric dial setting does not solve this.

Rig updates may create phase discontinuities, muted samples or moving filters. An audio-domain derotation can correct smooth residual phase only while the signal remains in the captured passband. Integrate the estimated residual frequency over sample time. Derive timing from captured frames and retain discontinuity flags. A measured fixed delay can be predicted forward, but variable delay, rejected commands and radio settling must be observed. Do not count a gap as physical quiet. Native receiver acquisition, word addresses, completion and transmit waveform geometry should remain consistent across retunes.

The [2020 satellite FT4 operator report](https://edge.flexradio.com/www/uploads/20200818232601/The-AMSAT-Journal-May-June-2020-FT4.pdf) describes successful coordinated contacts with frequent CAT correction. It reports residual variations of hundreds of Hz on particular passes. The equipment, antennas and operator schedules differ from a single scanning radio. Its success does not establish Matrix reception or a universal update interval.

## Detecting activity and associating a spacecraft

Power above a local spectral floor provides a candidate observation. Interference, filter edges, gain control and receiver artifacts can cause similar changes. FT4 or FT8 decoding gives stronger evidence of a structured signal, but a decoded callsign identifies the transmitting station in the message. It does not identify the relay. A direct terrestrial signal can also enter the receiver. Multiple transponders can overlap, and the same sender can apply unknown uplink compensation. A decoded burst's frequency depends on the sender's path as well as the receiver's path. A constant satellite beacon, when present and identified, is a much better absolute frequency reference. Beacons can have oscillator offsets or continue while the transponder is off.

The [FT4/FT8 protocol paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) compares decoding under specific additive-noise and fading models. Its reported advantage for FT8 under some conditions does not imply equal tolerance of uncompensated slew. The longer FT8 sequence and smaller tone spacing make the time variation relevant. FT4's real satellite successes and a synthetic decoder test cannot establish a false-association probability. Log the actual tuned RF, mode, sample interval, clock uncertainty, candidate trajectories and competing hypotheses. A green indication can mean a valid FT decode near the predicted passband. It should expose the association uncertainty and age. A yellow indication can mean excess power. A red mark should distinguish unobserved, no evidence, stale evidence and failed control where possible.

Henault and Guimond’s [2025 passive RF orbit study](https://doi.org/10.1016/j.asr.2024.12.073) demonstrated approximately 100 m and 0.1 m/s orbit accuracy using less than 15 minutes of observation in its two-collocated-antenna experiment. It used interferometry together with Doppler and reference ephemerides. That result provides no such accuracy for one narrowband radio using an unknown amateur relay. A single frequency observation mixes orbit, station time, radio reference, translator and sender effects. The [passive estimation study](passive-orbit-estimation.md) explains the conditioning of a time shift versus an unknown offset and slope. Use a separated-pass holdout and preserve multiple candidate identities. Do not write a fitted phase adjustment into TLE fields and present it as a new orbit.

## Link and coexistence

The [link calculation](link-and-coexistence.md) separates per-user spacecraft output from total transponder power and includes forwarded uplink noise. For one free-space leg, C/N0 in dB-Hz is EIRP in dBW minus path and other losses plus receiver G/T in dB/K plus 228.60. At 500 km, 145.965 MHz has about 129.7 dB free-space loss. At 1,350 km it is about 138.3 dB. The difference alone is 8.6 dB. Feed loss, polarization mismatch, antenna pattern, local noise and interference can dominate. An omnidirectional antenna has direction-dependent gain and may have deep nulls. A rotating spacecraft can fade during a word. Multipath and polarization are not removed by frequency correction.

A 5.12 s ideal constant-power word accumulates 7.09 dB more energy than one second. This is an energy identity, not a decoder gain or a delivery probability. The real receiver must search unknown timing, carrier and code hypotheses while dealing with interference, fading and frequency error. A low average power relative to a 60 kHz noise pedestal can still disturb a narrowband user. Measure occupied bandwidth, peak power, spectral density, transponder loading and reception outcomes. Two equal independent uplink and downlink noise contributions cause a 3.01 dB loss relative to either leg alone under the flat linear model. No result here establishes that low-power omnidirectional operation is as reliable as HF best or better.

## Practical qualification

1. Compare SGP4 state and signed Doppler with an independent Gpredict reference at multiple epochs, including a deep-space case. Compare position, range rate and frequency separately. The [tracking comparison](tracking-comparison.md) provides fixed reference inputs. A matching propagator does not validate old elements.
2. Use an in-memory CI-V transport and recorded or synthesized audio to check command ordering, sideband signs, bounded failures and stale data. Then measure actual radio command latency, settling and phase using a suitable conducted nonradiating setup. Record firmware, temperature, sample clocks and readback. Compare different update rates with a fixed input and preserve all failed trials.
3. Replay known FT4/FT8 and Matrix waveforms through recorded noise and controlled offsets, slews, fades, dropped samples and overlapping signals. Include no-signal, direct-terrestrial and wrong-satellite controls. Report search coverage, false associations and misses by pass geometry. Test both stale and fresh priors, and freeze corrections before evaluating new passes.
4. Compare stepped tuning against a sample-time numerical correction after isolation of the wanted audio. The latter may preserve phase when the radio cannot. Quantify actual filter containment and residual frequency on the complete Matrix word. A hybrid coarse radio tune with continuous audio correction may be preferable if independently validated.
5. Verify real antenna patterns, calibrated link margins and shared-band effects with operator-controlled, permitted tests. For QO-100, external microwave equipment and the operator's segmented band plan and full-duplex requirements apply. For other spacecraft, check current restrictions and local authorization independently. A satellite tab cannot establish legal authorization or prevent harmful interference by itself.


## What the current build implements

This section describes the **20 December build**. Its ordinary USB,
PTT, drive and simplified link descriptions are historical.

The [orbit wrapper](../../../src/satellite/orbit.cpp) uses Vallado SGP4 with WGS-72 gravity and improved mode. It uses WGS-84 station coordinates, approximates UT1 with UTC and omits polar motion. It accepts validated two-line elements from text and Gpredict satellite files. Gpredict is a reference for file compatibility and comparison. The application does not invoke it, use a radio daemon, fetch map tiles, synchronize time or retrieve ephemerides. The [compiled snapshot](compiled-catalog.md) preserves the source epochs. Different propagation conventions, converter offsets and timing uncertainty remain material. The [orbit tests](../../../tests/test_satellite_orbit.cpp) compare fixed LEO and deep-space cases, independently of the GUI.

The [IC-7100 full manual](https://www.icomjapan.com/support/manual/2288/) describes CI-V and split operation. The [firmware 1.10 release supplement, commands 25 and 26](https://device.report/m/9fceb11d50a5efe7793a43704acd00eefee67194e5a974ff03102cdda5ae2acf) distinguishes selected and unselected VFOs. The [direct serial implementation](../../../src/satellite/rig.cpp) uses 19,200 baud, 8N1 and address 88h. It requests ordinary USB for reception, LSB or USB for transmission and the appropriate split state. The local transport checks the BCD dial response and periodically rechecks mode, dials and split. The [in-memory transport tests](../../../tests/test_satellite_rig.cpp) exercise replies, echo, rejection, timeouts and mismatches. They cannot validate a given radio's firmware, changes while keyed, driver control lines, audio route or retune latency. The code issues no PTT, level or antenna command. Disabling serial-line keying is important even when no PTT command is issued.

The [manufacturer's European specification](https://www.icomjapan.com/lineup/products/129/) lists 30 kHz to just below 200 MHz and 400–470 MHz receive ranges with exceptions and regional differences. It lists 35 W maximum SSB power on 430 MHz. A 40 W planning default therefore already exceeds one plausible station's UHF capability. A 9.75 GHz low-side LO places the QO-100 candidate near 739.6 MHz, outside those ranges. Check both converters and the actual station before selecting a microwave path. The automatic USB scheduler skips known incompatible QO-100 IFs. A deliberately pinned target still displays the calculation.

The gain selection reduces the declared pre-track path loss once. For example, with loss 130 dB, gain 6 dB and 40 W (46.02 dBm), the simplified model predicts −77.98 dBm before noise-density and margin accounting. It does not measure satellite gain or include both ground terminals independently. A two-hop link estimate should include separately measured uplink and downlink noise, payload gain and compression, and the recipient's G/T. The 13 dB reserve and HF-best spread are planning inputs. Current direction-dependent geometry controls tuning and visibility, while the operator supplies effective loss and noise. A fast waveform chosen from optimistic values can fail despite perfect geometric visibility. Ensure the peer uses compatible accepted geometry, nominal channel, FEC label, key and epoch.

The [detector](../../../src/gui/satellite_detector.cpp) uses 8 kHz analytic audio, overlapping FT decode windows and a separate 1,024-sample Hann spectrum. Four associated spectral peaks exceeding ten times the median bin power can produce a yellow marker. This is a local peak-to-floor ratio with no calibrated false-alarm interpretation. A 25 Hz association tolerance in these short frames admits terrestrial carriers and nearby modulated signals. The green marker requires a successful FT4 or FT8 decode in the selected frequency envelope. The [independent audio fixtures](../../../tests/fixtures/legacy/ft-fixtures.md) exercise both modes, while synthetic sloped bursts check frequency and time bookkeeping. They are not recordings of these satellites. The live tap estimates capture time from delivery time and subsequent sample counts. It smooths dial steps only for passive detection. Matrix reception still depends on the actual retuned audio. The 0.2 s target interval is a scheduling request, without an established upper bound on hardware latency.

The [recovery implementation](recovery-implementation.md) explains the held-out phase and rate fit. A spectral line in a beacon window is only a candidate. An FT burst can itself produce such spectral peaks, even though the FT decoder results are excluded from direct-beacon fitting. Overlapping bands, incorrect manual dial settings and a drifting payload can produce a convincing wrong association. Preserve the original snapshot and compare independent later passes. Independent second-site observations or a better dynamic estimator could outperform this first approach. A recovery claim would require blind tests with dated old elements, controlled clock errors, misassociations, unsuccessful passes and complete end-to-end messages.

## Failure cases reproduced in the implementation

The [recovery regression](../../../tests/test_satellite_recovery.cpp)
constructs three training arcs from a valid RS-44 orbit perturbed by 0.15 s
of apparent phase and a 42 Hz offset, then a fourth arc consistent with the
original orbit and the training mean bias to within 0.01 Hz. Before the
baseline check the fitter accepted the inferior extrapolation. Absolute
RMS gates alone were insufficient. The new comparison uses the original
and candidate trajectories with independently frozen training biases. A
separate example imposes a 240 s phase and 0.00007 s/s drift. It checks
that a real displacement remains recoverable in the synthetic model.
Changing the next pass by 400 Hz must retire the previous correction only
once a new fit completes. The [storage test](../../../tests/test_satellite_storage.cpp)
checks that saving and reopening after rejection preserves the base orbit.
These deliberately constructed cases have no population error bars.

The live survey and the ordinary Matrix receiver use different audio
paths. Reading the ordinary waterfall during a survey initially showed
no new data. The [live controller regression](../../../tests/test_satellite_live.cpp)
now uses paced 8 kHz input with a 1,550 Hz test carrier. It checks excess
power, the corresponding waterfall bin and absence of audio output. The
survey reuses the detector spectrum and holds at most 96 rows of 314
bins, each 128 ms apart. Brightness spans −5 through +35 dB relative to
the in-band median, with peak aggregation on a reduced display. This can
make a narrow interferer visible even when no signal is decodable. The
display gives neither calibrated received power nor a link margin.

## Local checks on 20 December 2026

The Linux Release build with the FLTK frontend passed all 23 cases in
`./build.sh test matrix --build-jobs 4 --jobs 2`, including 11 satellite
cases. The contract group passed 26 cases. After extending the local-path
check to shared file pickers, a targeted run passed 26 cases covering the
satellite code, GUI services, layout, input, overlays, bindings, duplex and
adapter boundaries. In particular a nonlocal attachment reply after a tab
switch is rejected, and a subsequent local attachment still works. Source
bundle, WebAssembly packaging and JavaScript renderer checks also passed.
An offline source boundary check and a symbol inspection of the satellite
archive found no matching network calls. These checks cannot characterize
an operating system's file picker, network mounts or audio device routing.

The earlier Matrix run missed one simulation replay with maximum energy
8.129 versus an 8.5 cutoff. Unchanged retries passed separately and with
the group. No detection threshold was changed and the cause is unresolved.
An earlier GUI run hit the Matrix family-suite time limit and ended during
Fast live testing after 40 of 45 results. The isolated Matrix retry then
reached an outdated assertion requiring a single audio selector declaration.
It now checks one shared state across the two operating pages. The Matrix
group subsequently passed. This is not a completed full GUI group run.

Native simulated pointer checks exercised station placement, the default
pass panel, the Gpredict panel with an abbreviated home path, and the
expanded map. The shared noise button was visible and disabled in simulation.
No real audio output, serial device, antenna transmission or hardware-based
satellite reception was used for these satellite checks.

### 21 December 2026 UTC update

The earlier ordinary USB and untested-radio description above predates [direct CI-V and USB-D work](ic-7100.md#21-december-2026-utc--direct-usb-station-checks). The [JO-97 field observation](jo97-live-reception.md) establishes a reproducibly decoded FT4 signal. Its relay attribution remains conditional. This observation does not validate the transmit path.

The [field log](ic7100-field-log.md) records additional USB-D sweeps,
[LASARsat CW](lasarsat-live-reception.md), a later [JO-97 pass](jo97-live-reception.md#second-pass-on-21-december-044947045850-utc)
and [RS-44 FT4](rs44-live-reception.md). The retained short audio
samples support repeatable detector checks. Longer sweeps include
negative observations and incomplete coverage. The attended transmission
used a separate station harness and does not demonstrate live Matrix
delivery or automatic PTT. The [FM targets](fm-receive-targets.md) test
only the receive path.

## Field recordings in the application

The [received-level comparison](ft4-received-levels.md) adds a separate
diagnostic on qualified FT4 and FT8 decodes. Its two observed levels come
from the retained FT4 recordings. **Sim FT4** compares caller levels
under the same schedule. Earlier counts below describe the scenario
at the time of each test.

**21 December 2026 UTC.** The [operator guide](../../../docs/matrix-satellite.md)
describes the current controls. This section supersedes the older ordinary
USB, command, volatile-history and laboratory-only descriptions above.
All network retrieval and comparison with reporting sites were research
activities outside the application. The deployed listener uses local
elements, the station and clock, direct serial control and PCM.

### What survived uninterrupted playback

The short [JO-97](jo97-live-reception.md), [RS-44](rs44-live-reception.md)
and two [LASARsat](lasarsat-live-reception.md) WAVs are captured on-air
audio, distinct from the synthetic survey. The [FT test](../../../tests/test_satellite_detector.cpp)
and [CW test](../../../tests/test_satellite_cw.cpp) use the native streaming
detector. The second RS-44 slot returns the expected text with a 15 Hz/s
compensating ramp and fails that check without correction. The earlier
JO-97 slot decodes over a wider range of compensation. A test receiver
that sees no ordinary drift-dependent losses would overstate coverage.

We also replayed the longer 48 kHz mono captures through the native detector,
using their start times and logged IC-7100 dial changes. The harness integrated
the centered one-second predicted range-rate difference, updated every
200 ms and independently every 250 ms. It applied the signed physical-minus-
virtual dial shift and negative virtual dial rate, split the PCM at each
logged change and recovered RF from the virtual dial history at each event.
The station was the local surveyed site, with 250 m used for the replay
height. No sender text, measured residual or fitted identity was given to
the decoder. The site-specific absolute frequency is not a portable preset.

| Recording | 200 ms updates | 250 ms updates |
|---|---|---|
| Later JO-97 | 4 FT4, CQ KJ5PKU DM61 | Same four |
| RS-44 after the attended test | 3 FT4, CQ WM6Y DM13 | Same three |
| Earlier LASARsat | DE OK0LSR, 142 moving peaks | DE OK0LSR, 135 moving peaks |
| Later LASARsat | DE OK0LSR, 17 moving peaks | DE OK0LSR, 19 moving peaks |
| TO-108, both channels | 26 fixed, 21 tentative, 0 moving | 26 fixed, 20 tentative, 0 moving |

No FT8 was recovered from those sweeps. These are observations of a few
repeated callers and direct beacon transmissions. The two replays reuse
identical audio and do not increase the number of independent passes.
The spacecraft carrying an FT signal remains a conditional attribution.
The peak counts use one detector and a shared screening history in the
diagnostic harness. The panel maintains independent histories per carrier.
The field log's screening spectra use different frequency bins, windows
and admission rules, so their counts need not match.

Rounding each dial change up to the next callback initially lost both
complete IDs at 250 ms and one at 200 ms. Correcting the replay to use
the recorded tune boundary, as in the [live worker](../../../src/satellite/monitor.cpp),
restored both. CAT acknowledgement time still approximates physical
actuation time. Successful replay does not bound latency or phase jumps
on a future radio. Long captures and serial logs were temporary. The
retained clips have timing inputs in the tests and hashes in their studies.
The CW tests repeat both update intervals on each clip.

### What the receiver infers

* **Automatic FT listening.** The [listening plan](../../../src/satellite/simulation.cpp)
  keeps a physical dial through a 15 s UTC window if the larger of the two
  endpoint excursions from the midpoint plus the station allowance fits
  inside 200 Hz. This is an empirical passband reserve for these dial centers.
  The signed virtual correction continues throughout. Larger excursions,
  the Matrix path and explicit band searches use their own schedules.
  A full passband receiver or calibrated tuning latency could improve this.
* **Beacon text.** The [CW front end](../../../src/gui/satellite_cw.cpp)
  works on virtual analytic audio. It searches within 500 Hz of the expected
  carrier using 1,024 samples at 8 kHz every 64 ms, tracks the measured
  residual, retains at most 2.048 s for acquisition and uses a 40 ms
  coherent envelope with the existing native Morse receiver. The empirical
  acquisition regimes can fail in fades. A stationary tone followed by a
  different keyed signal exposed a lock renewed by an unrelated peak.
  Only a nearby peak now sustains the lock. Noise, an unkeyed tone, an
  out-of-window keyed tone, a drifting test message and the carrier switch
  are regression cases. Some post-ID words in the field replays were
  corrupted. Never infer a message from a partial ID.
* **Identification.** The display uses whole words in decoded text.
  [AMSAT](https://www.amsat.org/two-way-satellites/rs-44/) gives RS44,
  [JARL](https://www.jarl.org/Japanese/7_Technical/satellite/japanese-amateur-satellite.htm)
  gives 8J1JCS, and the [LASARsat study](lasarsat-live-reception.md)
  documents OK0LSR. These are comparisons after decoding. No matched
  identifier supplies a frequency measurement to the orbit solver.
* **Motion and bias.** The [trajectory screen](../../../include/datapump/satellite/beacon_track.hpp)
  compares absolute RF with predicted motion and stationary RF over up to
  90 s and 192 samples. It needs three separated epochs, 32 Hz motion
  and a resolved intermediate level, with a 12 Hz matching tolerance.
  Switching between two fixed carriers initially passed a looser test.
  A competing stationary track now wins and the two-level regression is
  checked. A stale search can admit a resolved falling arc with at least
  four observations. Only ordinary tracking with at least four coherent
  samples can learn a bounded median offset. Estimated offsets for the
  earlier pass were +289 and +287 Hz. The later pass gave +286 Hz with
  200 ms updates and no surviving estimate at 250 ms. The receiver
  deliberately withholds a bias on conflict. This combines radio,
  location, beacon and orbit error. It recenters only the same beacon
  within 24 hours. The fit receives original RF, never pre-adjusted data.
  The two passes cannot independently qualify an orbital update.
* **Chronological replay.** The [later measurement study](passive-tuning.md)
  scores the first center against a withheld pass and tests sparse
  restoration from tagged direct-beacon observations. The same study
  compares earlier real elements with the optional stress cases and
  tests repeated FT frequencies against independent uplink hypotheses.
* **Beyond a single session.** Saved live FT observations bind to the
  exact parent element lines, station, radius, mode and nominal downlink.
  The [storage test](../../../tests/test_satellite_storage.cpp) checks
  replay, stale or mixed contexts, malformed records and partial validation.
  At most eight closed passes and one open pass of up to 32 observations
  each are retained per mode. The receiver rebuilds the geometry from the
  measurements and repeats the [three training and two validation pass
  procedure](relay-slope-tracking.md). A stored correction is never accepted
  on trust from an FT message. Raw text is omitted. A stable caller hash
  and a grid can still reveal activity and deserve local protection.
  Sparse or correlated uplinks can leave no credible correction. Beacon
  fits and listen-only FT timing corrections have separate scopes.

### Playback and control evidence

The [attended FT4 test](ic7100-field-log.md) used a separate harness.
It motivated a verified playback boundary in the application. The
[Matrix output path](../../../src/matrix/audio.cpp) asks for radio readiness
after format admission and before selecting a UTC opening. The
[serial owner](../../../src/satellite/monitor.cpp) checks manual PTT or
uses an explicit CI-V opt-in on a requested transmission. The final
authorization is checked again after the power read and VFO restoration.
Cancelling during that read originally produced a late TX command followed
by RX. The same delayed-read test now observes zero TX commands. Losing
an acknowledgement after the TX write is a different case and demands
RX cleanup without repeating TX. A thrown serial operation originally
left the fake radio keyed in manual mode. Taking cleanup ownership before
manual preflight restored RX in the same test.

Playback renews a three-second lease with advancing PCM. This is a
software timeout. A current serial exchange can take up to another two
seconds. RX verification has its own bounded interval and an operator can
physically hold PTT. Direct handoff stops playback. A failed return to RX
is surfaced even if audio drained. Where available, opportunistic PO/ALC
samples use a shared 100 ms read budget and are displayed as raw peaks.
They do not adjust RF drive. The [fake-device integration](../../../tests/test_satellite_live.cpp)
exercises a failed open and one complete Matrix word through the production
panel, playback callback and serial owner. No real transmitter was keyed
in these application checks. Neither the software watchdog nor a meter
readback replaces independent supervision and RF measurement.

## From the December recordings to the operating software

The [all-peak replay](passive-tuning.md#later-check-with-every-detected-peak-21-december-2026)
identified a failure that survived both a successful Morse decode and
the earlier strongest-per-second calculation. In a streaming replay the
receiver could discard a useful center while still reporting the correct
identifier. The tests now check **both** outputs. They also exercise a
fixed audio interferer that crosses a moving keyed signal at four relative
levels, in both arrival orders. The three-second physical dial cadence
comes from the later LASARsat pass. The new midpoint rule and ambiguity
screen have not been tested with a live radio. Retune settling, AGC and
hardware latency remain potential sources of error.

The other transfers from observations to software have different
evidence limits.

* **USB recovery.** The [field setup](ic-7100.md) and Linux renumbering
  motivated a retained A-interface identity. The [USB fixture](../../../tests/test_satellite_usb.cpp)
  simulates that change with a second device occupying a former port.
  The [CI-V fixture](../../../tests/test_satellite_rig.cpp) distinguishes a
  disconnected receiving radio from a timeout, unexpected VFO change or
  uncertain write. A clean receive-only restart borrows the newly read
  state. The original may have been lost. A warning survives that session.
  These fixtures do not exercise a real disconnect while transmitting.
* **Prediction recovery.** A matching fingerprint no longer depends on
  whether a recent peak can still recenter a dial. Mismatched learned
  data and observations dated after a clock rollback are discarded in
  memory. Reset learning lets the operator invalidate a calibration the
  software cannot observe. No radio supplies a known absolute frequency
  solely by having the same serial number.
* **Blind search.** A continuously visible relay could indefinitely
  displace receive-only candidates. Search now rotates over every
  supported enabled plan in the [survey scheduler](../../../src/satellite/simulation.cpp).
  Each gets 40 s per cycle when selection is stable. Narrow single-radio
  time sharing can still miss entire transmissions. With ten enabled
  plans the revisit interval for one plan is 400 s, or 800 s between
  consecutive passband visits if beacon and passband alternate. Reaching
  the same frequency tile can take much longer. Pinning a known beacon
  remains valuable with stale elements.
* **Error bounds.** The [simulated transfer](../../../src/gui/matrix/satellite_transfer.cpp)
  now carries midpoint errors beyond ±31.25 Hz on the frequency path.
  This retains the existing frequency variation and finite ±1 MHz path
  limit. The source-clock scaling of those large shifts can change the
  received offset by the fractional clock error times the shift. A
  signal can fall outside the capture band or receiver search. Planning
  assumptions and receiver search limits are unchanged.
* **Deliberate target selection.** The [AMSAT notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/)
  identifies FO-29 as SSB/CW only. The first implementation skipped
  FO-29 during automatic Matrix targeting even after explicit enablement.
  The revised panel starts it off in the list. Enabling it admits it to
  automatic listening, tracking and simulated scheduling under the same
  conditions as other relays. Courtesy still considers its input when
  disabled. This reduces modeled average loading without establishing a
  safe power limit. Historical test traffic is not evidence of an operating
  permission. There is no online lookup.

The [FO-29 selection regression](../../../tests/test_satellite_panel.cpp)
uses the fixed test elements at Cedar Park. At UTC epoch 1797902710 the
RS-44 plan with a +15 kHz offset puts the nominal uplink at 145.980 MHz,
within FO-29's input and above AO-7 A's input. Auto courtesy selects 20%
even with FO-29 off. A separate simulated message uses FO-29 after opt-in.
These are software checks. They measure neither delivered RF nor spacecraft
power supply behavior.

See the [operating guide](../../../docs/matrix-satellite.md) for the
controls and [validation record](../../../docs/validation.md) for scope.
