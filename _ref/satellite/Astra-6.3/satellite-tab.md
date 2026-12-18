# Satellite tab and station control as research options

The design question is how to let two stations select the same signal while their radios continuously disagree about its RF frequency. A useful first version could run entirely from saved inputs with no transmitter control. Everything below is a candidate for comparison. No tab, controller, propagation dependency or permission to operate has been added. Better approaches may emerge from actual radio timing, pass recordings, different transponders or a different waveform.

## What a station operator would see

**Select a satellite and a payload.** A searchable list could separate catalog identity, amateur name, supported modes, inversion, input and output ranges, beacon, predicted next pass, reported activity and source date. One spacecraft can have multiple modes and incompatible schedules. Keep geometry available for historical study even if the payload is off or restricted. Show separate indications for *in view*, *reported active*, *frequency plan known*, *reception possible* and *transmission eligible*. Missing or conflicting evidence leaves the corresponding indication unknown. Never infer digital eligibility from the word “linear”.

**Inspect the map and timeline.** Given a local position, height datum, uncertainty and optional horizon mask, display the subpoint, direction, ground track, elevation contours, local rise, closest range, peak elevation and set. Draw track segments across the date line correctly and label the epoch and UTC direction. Keep a text/table view with azimuth, elevation, slant range, range rate, input and output shifts, slew and uncertainty. At zenith, azimuth can change abruptly without a frequency discontinuity. Clip contours at the horizon and refine grazing crossings numerically. A geometric footprint ignores obstructions, antenna pattern, link budget and spacecraft attitude.

An optional second site or service region makes common visibility and latest feasible start meaningful. Intersect *time* intervals after applying each station's own constraints. For a region show the assumption, such as every sampled point versus at least one. A station with no peer location can still compensate its own leg. Label the other leg unknown. Do not guess a peer's position from a callsign. A coarse locator can be propagated as a cell with a range of predicted corrections. Keep coordinates local by default. An offline shoreline layer, for example [Natural Earth's public-domain data](https://www.naturalearthdata.com/about/terms-of-use/), avoids sending map requests tied to the station.

**Inspect the channel.** Plot input and translated output together with the whole waveform envelope, beacon exclusion regions, uncertainty, radio filters and passband edges. State the reference of every frequency, in particular satellite-frame center, emitted RF, received RF, displayed suppressed-carrier dial and audio center. Indicate when a complete word, the remaining message and the configured quiet observations would fit. Show why a window was excluded, including stale evidence, unknown transfer, inadequate guard, incompatible modulation or insufficient time. Recompute after changes to receiver or propagation assumptions.

**Edit corrections.** An editable text box with a type selector, source and preview could accept freshly pasted elements or a dated observation. Show the current value, proposed change, validity window, local and peer effects, maximum frequency and slope deltas, changed pass times and any lost margin. Keep the last accepted model during editing. An explicit Apply action commits a coherent revision. Undo restores the previous model as data, subject to current validity checks. Staging a new model during a word avoids an unannounced phase, schedule or timing jump. A safety problem can require an immediate stop.

**Apply to Console.** Selecting a valid plan can populate and gray out the dropdowns it owns on the Console. For example the channel, RF mapping, sidebands, waveform, spacing, copies, timing, eligible assistance and associated search settings would display the resulting values and a link back to Satellite. Keep message composition, local device choice, receive-only, stop and stricter local resource limits available. Clearly display an incompatible plan instead of silently reducing work or changing the waveform. Selection by itself need never tune hardware, key a transmitter or arrange an unattended retry.

## What goes in the correction box?

A single unlabeled “Doppler correction” admits several physically incompatible interpretations. These possible types have different transfer rules.

| Type | Required meaning | Scope and failure mode |
|---|---|---|
| New orbit | Exact received GP record, object ID, source, acquisition time, epoch, issue time if known, declared theory, frame and time system | Recompute geometry. A newer file can contain older elements. An update invalidates any residual tied to its predecessor until re-evaluated. |
| Curve displacement | Seconds δ in $d_{old}(t+\delta)$, underlying model ID, fitted arc, station and interval | Changes only the argument of the prediction. Never change UTC, sample times or word identity. Evaluate transfer separately at another site or pass. |
| Local residual | Observed minus predicted **received RF**, Hz at a UTC epoch, slope in Hz/s, uncertainty, receiver chain and reference signal | Add to that prediction in its validity interval. Applying it to a transmit VFO, another band or a different station can double an error. |
| Spacecraft frequency correction | Separate beacon and converter offsets, covariance and a tested relationship to temperature, mode or time | Transfer across sites only after removing local references and both propagation terms as applicable. A beacon oscillator can drift independently. |
| Updated dynamical state | State vector, covariance, frame, epoch, dynamics and provenance of contributing observations | Propagate using the corresponding model. Never paste an osculating state as SGP4 mean elements. A poor fit can seriously degrade future passes. |

One **inert example** of text for a local observation, with arbitrary values and no object capable of live use, illustrates how explicit the sign and half-open interval could be.

```text
type = local_received_rf_residual
object = laboratory-example
model = model-17
site = test-station-B
receiver = calibrated-chain-2
signal = test-carrier-1
reference_utc = 2020-05-01T16:36:10Z
observed_minus_predicted_hz = +12.0
slope_hz_per_s = -0.10
absolute_envelope_hz = 3.0
valid_from_utc = 2020-05-01T16:36:10Z
valid_until_exclusive_utc = 2020-05-01T16:36:40Z
```

At 16:36:30 the proposed addition is +10 Hz with an assumed ±3 Hz envelope. At 16:36:40 the record no longer applies. The sign of the eventual audio correction follows the [sideband equation](signal-model.md#sideband-tone-order-and-the-time-axis). A missing uncertainty makes an observation exploratory. It cannot provide a guaranteed filter margin.

For orbital input, support a bounded, documented subset of modern GP formats using Orbit Mean-Elements Message (OMM) fields. Preserve a legacy two-line element (TLE) paste path. [CelesTrak's format notice](https://celestrak.org/NORAD/documentation/gp-data-formats.php) reports exhaustion of five-digit catalog numbers on 11 July 2026. A TLE-only selector loses newly numbered objects. Normalize provider-specific omissions only under that provider's documented conventions. Check identifier agreement, record count, lengths, checksums when defined, units, epoch and admissible ranges. Check propagation status, continuity and plausible geometry against the previous solution. Checksums cannot establish authority or correct object selection. Do not silently substitute a different orbit or drop an unsupported digit.

Keep unknown issue time visible. Store original input and attribution with the accepted revision, subject to data rights. Limit input size, reject duplicates, nonfinite values and ambiguous units, and treat text as data throughout. Reject an unrecognized record without modifying the active plan. A manual offline workflow can suffice. A network alternative could cache one request for multiple selections, honor the [provider's usage policy](https://celestrak.org/usage-policy.php) and back off on failure. Report data age separately from the predicted uncertainty and mode report age. A calendar-age cutoff alone has little physical justification across spacecraft.

## One Matrix identity, several physical frequencies

This is an integration issue even in a noiseless emulator. In the current [channel contract](../../../docs/matrix-modem.md#frequency-and-fec-channels), [profile](../../../include/datapump/matrix/modem.hpp#L286) and [implementation](../../../src/matrix/modem.cpp#L574), the nominal absolute **transmit** carrier is rounded on a grid of the smaller of 25 Hz and 40% of nominal modulation bandwidth. Midpoint ties go away from zero. The rounded channel and exact FEC label enter the [keyed schedule](../../../src/matrix/modem.cpp#L113). Physical receiver translation, individual hops and fixed Doppler corrections already have separate meanings. Two identical audio waveforms described by different nominal channels can select unrelated tone schedules.

A candidate convention is to name the link by its fixed nominal satellite **input** carrier. With the [RS-44 arithmetic example](signal-model.md#place-the-signal-once-in-satellite-coordinates) at band center, both stations would use 145,965,000 Hz for that identity. The receiver also needs the separate nominal 435,640,000 Hz output and the instantaneous local RF. Neither that output nor either moving dial should reselect the key schedule. Using the default dial-plus-audio convention without accounting for LSB can move the nominal carrier in the wrong direction. Verify the explicit carrier path through planning, simulation, transmit generation and receive scoring. An alternative is a versioned, independent logical channel agreed by both stations. That changes interoperability and needs a reason to prefer it over the existing mechanism.

The existing [VHF and UHF presets](../../../docs/matrix-modem.md#operation) assume a 1,850 Hz audio center, 40 W, a modeled link and HF Best spread. Their Auto examples select **different** rates, 15.625 and 6.25 symbols/s. Two peers independently choosing the preset for their local band could disagree before propagation even begins. The power field is a simulation assumption and unsuitable as a satellite transmit instruction. Agree on one public waveform, key policy, copies, tone positions, FEC label, UTC schedule, completion policy and frequency identity. Keep oscillator calibration, receive search room, admissible work and dial trajectory local. A common plan may have to reject a case if the receiver cannot admit it.

## When could fixed dials and moving audio suffice?

For the standard, non-hopping 352-position example the extreme [tone centers](../../../include/datapump/matrix/modem.hpp#L404) are −176 and +175 bins of 6.25 Hz about the audio center. Let $l,h$ be the lowest and highest centers, $a,b$ the **measured usable** edges at one stage, $z(t)$ the common translation there, $E$ a bound on placement error and $g$ the additional per-edge skirt and guard. Containment requires

$$
a-l+E+g\ \le z(t)\le\ b-h-E-g .
$$

A freely selected constant bias can help when the whole predicted excursion fits. The necessary ideal travel criterion is $\max z-\min z+2(E+g)\le b-a-(h-l)$. Additional pilot tones, occupied sidebands or an asymmetric mask can tighten it. Use a different test at each stage. At transmission test the actual audio envelope, the RF chain and what the satellite receives. At reception test what reaches the sampler **before** digital correction.

| Audio center | Extremes | Hypothetical rectangular window | Permitted common offset with zero guard |
|---:|---:|---:|---:|
| 1,550 Hz | 450–2,643.75 Hz | 100–2,900 Hz | −350 to +256.25 Hz |
| 1,550 Hz | 450–2,643.75 Hz | 300–2,700 Hz | −150 to +56.25 Hz |
| 1,850 Hz | 750–2,943.75 Hz | 100–2,900 Hz | −650 to −43.75 Hz |
| 1,850 Hz | 750–2,943.75 Hz | 300–2,700 Hz | −450 to −243.75 Hz |

These [calculated intervals](calculations/limits.txt) borrow the IC-7100's nominal WIDE and MID **transmit** edges for illustration. The [hardware evidence](ic-7100.md#audio-paths-and-their-limits) gives measured examples and warns about mode dependence. The receive path has its own response. At 1,850 Hz even zero offset fails the ideal WIDE test. A suitable dial bias can recenter the waveform without changing its nominal RF identity. The total unguarded travel remains 606.25 Hz for WIDE or 206.25 Hz for MID, independent of that bias. Edge attenuation is continuous, so a system could instead bound tolerated losses over all keyed positions and prove the resulting service.

For a receiver with that hypothetical wider window, the [historical RS-44 calculation](historical-replay.md#what-a-remote-recipient-would-hear) has up to 252.25 Hz of downlink travel in 5.12 s. That leaves at most 177 Hz per edge for uncertainty and guard on that interval if centered optimally. The 15.36 s and 60 s excursions reach 756 and 2,921 Hz. The [ideal 500 km overhead case](signal-model.md#what-moves-quickly-and-where) reaches about 800 Hz within **one** 5.12 s word. Knowing the Doppler exactly cannot make the lost tones emerge from the audio port. The uplink of the RS-44 example moves just 60.40 Hz over 5.12 s, so the two stations may reasonably need different solutions.

## Alternatives worth comparing

| Arrangement | Where it helps | Cost or decisive test |
|---|---|---|
| Predict and display only, use saved recordings | Lowest coupling to the existing application. Useful for visibility, measurement and independent checks. | No automatic protection from manual dial error. Compare the annotation with a calibrated carrier and record biases. |
| Fixed dials for each admitted interval, native audio translation | Smooth phase is possible, no in-word radio commands. Fits short windows or low slew. | Test the containment inequality with measured filters, actual buffering and endpoints. Restrict scheduling to intervals with sufficient margin. |
| Occasional coarse dial change and continuous digital correction | Extends coverage beyond the audio travel and reduces command demand. | Measure command-to-RF latency, granularity, muting, phase and transient emissions. Provide new phase references or a scored erasure policy. Disallow unsafe keyed retunes. |
| Independent wider receiver plus IC-7100 for a separately controlled transmit chain | Simultaneous monitoring, captures the beacon and payload together with adequate span. | Requires isolation, blocking tests, calibrated time and frequency, and adequate dynamic range. A second receiver can be desensitized during transmission. |
| Wider integrated IF or a different waveform | More filter room or shorter sensitive apertures, possibly simpler tuning. | Establish actual bandwidth, latency, power and service. A smaller pool changes diversity and rate. The existing [guarded 128 pool](../../../src/matrix/modem.cpp#L657) requires at least two copies and has incompatibilities. |

On the [nominal RS-44 plan](spacecraft.md#examples-and-their-actual-limits) the beacon is 35 kHz from the arithmetic center of the translated band. One usual SSB audio slice cannot follow both. A single IC-7100 can be investigated for receive-only tracking or sequential observations where allowed. Split memories do not supply an independent simultaneous receiver. Measuring the beacon before changing frequencies creates a prediction gap. The [radio study](ic-7100.md#half-duplex-and-the-return-path) explains why a self-return or required continuous monitoring needs another proven arrangement. The [operating constraints](operating-boundaries.md) can rule out a seemingly attractive architecture entirely.

Changing a dial during a scheduled quiet observation can corrupt evidence of absence. An unobserved interval must invalidate the affected score and quiet count. Avoid a retune in a required observation, or measure the gap and accept a longer deadline or failed attempt. Loss of the satellite, transport end or local cancellation cannot complete a page. The [receiver study](matrix-receiver.md) compares residual tracking, phase and acquisition options.

## Where a possible implementation would fit

* **Shared native model.** A proposed immutable pass plan would combine an orbit revision, station histories, payload definition, signed per-leg trajectories at sample epochs, confidence envelopes and admissible intervals. A separate mutable monitor could retain measured offsets with provenance and expiration. A new orbit should re-evaluate raw observations before reapplying a fitted correction. Applying both the old residual and the updated orbit can count the same observation twice.
* **Numerical choices.** Compare a native implementation of the [Vallado reference](https://celestrak.org/publications/AIAA/2006-6753/) with candidates such as [dnwrnr/sgp4](https://github.com/dnwrnr/sgp4) or [libpredict](https://github.com/la1k/libpredict). Check licenses, supported formats and deep-space conventions, verification vectors, frame transforms and threading before adoption. Exact per-event evaluation and adaptively spaced interpolation are both plausible. Bound interpolation in signed frequency **and integrated phase**. A map redraw must never clock the waveform.
* **Radio ownership.** [Gpredict's controller](https://github.com/csete/gpredict/blob/master/src/gtk-rig-ctrl.c) illustrates separate uplink and downlink corrections and checking radio state. The [Hamlib command model](https://github.com/Hamlib/Hamlib/blob/master/doc/man1/rigctl.1) is useful for comparing split, VFO and readback capabilities against direct CI-V. These are precedents. Neither establishes actual radio settling or phase continuity. Compare one in-process adapter with direct control. Give one owner exclusive control, distinguish pending from applied hardware state, and abort stale commands after disconnect, unexpected knob movement, clock step, model change or manual takeover. Do not automatically re-key on recovery.
* **Audio and DSP.** The existing [Matrix audio path](../../../src/matrix/audio.cpp) and [receiver](../../../src/matrix/receiver.cpp) are the places to evaluate a native sample-clock mapping and phase-continuous mixer. For real audio, check image rejection and sideband ordering. Reuse immutable input and apply common corrections once where possible. Preserve the ordinary independent DATA search, explicit work and memory limits and ordered physical completion. Compare full receive service including failed acquisition and gaps. A research orbit script supplies reference numbers only.
* **Shared controls.** The [GUI contract](../../../docs/gui-contract.md), [shared slots](../../../src/gui/ui_contract.hpp), [Matrix screen](../../../src/gui/matrix/screen.cpp), [controller](../../../src/gui/matrix/controller.cpp) and [layout](../../../src/gui/desktop_layout.hpp) provide existing points of comparison. Enforce ownership in the shared controller for presets, key commands, restored settings and imports as well as mouse actions. Make the source of each locked value accessible without relying on color. Leaving satellite control should release ownership and restore only settings still attributable to its own revision. Preserve deliberate external changes and always leave transmit disarmed.

A small discriminating demonstration would generate the same keyed tones with both role configurations, then use independent synthetic trajectories with known signs, two unequal tones and a time-stamped interruption. Check identity, reconstructed tone order, frequency, timing, missing scores and completion. Repeat with a wrong FEC label, changed catalog ID, obsolete correction, reversed sideband, out-of-window pass, unavailable hardware, reconnect and manual override. Such a test could reject an attractive design without occupying a satellite. The [evidence plan](scenarios-and-evidence.md) separates it from real propagation and service claims.
