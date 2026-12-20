# Satellite tab evidence and limits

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
