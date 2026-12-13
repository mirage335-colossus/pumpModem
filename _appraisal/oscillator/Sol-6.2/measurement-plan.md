# Measurement plan for finite-scale oscillator slew

## Purpose and status

This protocol proposes a bounded, reproducible campaign to estimate oscillator frequency motion at the intervals used by Matrix Modem. Its stages lead from instrument qualification to selected device and environmental tests. Use the desired receiver coverage to choose any numerical thresholds before confirmatory measurements.

The present Matrix search consumes a received-carrier rate bound in Hz/s. Its environmental presets convert fractions of existing pairwise ppm declarations over chosen time intervals into continuous rate limits. The search geometry permits reversals within those limits. The device examples in the existing research include isolated units, unlike hardware and sparse secants, so they do not establish population coverage. A static ppm limit, Allan deviation at a selected averaging time, warm-up total, or before/after frequency difference does not determine the largest finite-interval rate.

Use this campaign to estimate a distribution of finite-window slopes for each named reference and operating stratum, retain uncertainty and unit-to-unit variation, and decide whether existing engineering allowances cover the measured evidence at the receiver's useful time scales. A model may need a wider stress envelope than the observed sample supports. Describe that as a design choice with explicit provenance.

## Estimands and coordinate conversions

For a reference output with nominal frequency `f_ref`, record fractional frequency `y(t) = (f(t) - f_ref) / f_ref`. Keep the signed frequency observations, phase or time-error observations, estimator bandwidth, averaging interval, and uncertainty. For each declared window `tau`, compute average signed fractional frequency from the time-error slope.

```text
y_bar(t, tau) = [x(t + tau) - x(t)] / tau
```

Here `x` is time error in seconds. Compute frequency slew as `[y_hat(t + h) - y_hat(t)] / h` with frequency estimate centers separated by `h`, gate `tau` or a specified filter, and include its absolute maximum. Phase-difference and direct counter estimates can have different filtering and noise. Retain overlapping windows for excursion discovery. Use independent runs or dependence-aware blocks when estimating uncertainty.

Report both (a) an empirical finite-window distribution and (b) an excursion bound observed under the stated bandwidth, event, hardware and duration coverage. Neither is an instantaneous derivative bound. A maximum finite-window secant can miss a shorter reversal. The search's continuous Lipschitz bound is a mathematical envelope for every instant, so compare data at multiple windows and state any unresolved bandwidth gap.

For an ideal translation with RF sensitivity `F_RF`, fractional motion maps to `Delta f_RF = F_RF * Delta y_RF`. The sample-clock timing error is the integral of the signed relative rate error over the observation. A constant relative rate error `y_clock` produces a displacement of magnitude `abs(t * y_clock)`. At a sampled audio tone the magnitude of the first-order frequency change is `abs(f_audio * Delta y_clock)`. Preserve RF and sample-clock errors separately. Use a magnitude sum when both signs are possible and combine the signed coefficients of a verified shared reference. Verify the clock tree and common control path on the measured hardware.

For two stations, construct pairwise samples from synchronized time series. Preserve common-mode and differential components. Two independent endpoints each bounded by ±200 ppm give a pairwise envelope of ±400 ppm. The Matrix free-running class currently has a ±100 ppm pairwise declaration.

## Reference instrument and acquisition

Choose the reference chain to resolve the oscillator class under test with stated margin. Use a traceable frequency/time reference, such as a recently calibrated rubidium or GPS-disciplined lab source with published uncertainty at the tested frequency and averaging intervals. Characterize the reference chain before and after each measurement block. Record exact reference model, serial number, calibration date and certificate, distribution amplifier, cables, impedance, counter or phase recorder, software/firmware, and timebase locking topology.

For direct RF outputs, use a reciprocal counter or phase measurement system where possible. Record gate time, dead time, trigger configuration, input level, bandwidth, and any prescaling or mixer chain. For sample clocks, use an audio loopback or codec clock probe that exposes physical sample timing. A host monotonic clock, NTP-disciplined UTC, nominal sample count, or playback API timestamp alone does not measure the ADC's physical sample rate. Calibrate the audio tone generator and acquisition path independently. Check whether resampling, ASRC, PLL correction, driver buffering, or operating-system clock steering changes the observed output.

Prefer continuous phase/time-error capture when the setup supports it, with a frequency estimate reconstructed at multiple declared taus. Otherwise save raw counter readings at the shortest stable gate supported and document gate overlap and dead time. Candidate analysis windows should include subsecond-to-seconds windows where phase data support them, 1, 5, 15, 30, 60 and 300 seconds, plus receiver aperture and complete-word durations relevant to current Matrix configurations. These are analysis choices to predeclare, not claims that every instrument resolves each interval. Include longer warm-up and holdover summaries without replacing short windows by whole-run secants.

Synchronize event markers, reference observations, DUT observations, and temperature sensors to one clock. Record sensor sampling cadence, response time, resolution and calibration. Measure room air near the enclosure, enclosure surface, and an internal oscillator-neighborhood proxy where a safe sensor can be installed without materially changing airflow or thermal mass. For exposed or purpose-built test units, add a crystal or oven sensor channel where the device provides one. Keep ambient temperature distinct from die/crystal temperature. Log relative humidity, dew point, pressure if available, supply voltage/current, fan state, RF output power, transmit keying, receiver state, and GNSS lock/holdover/loop flags.

Preserve the unfiltered raw records and metadata. Derive filtered or resampled series as separate reproducible products. Quantify instrument noise with a common-reference control and a known stable oscillator. Do not subtract a DUT/reference variance unless independence and the calculation are justified.

## Equipment strata

Characterize actual clocks, not only device labels. Record model, serial number, board revision, oscillator part and cut when known, firmware, component modifications, calibration/aging, power arrangement, radio band, mode, synthesizer settings, load, antenna or dummy load, duty cycle, and physical placement.

- **Free-running computer and audio clocks.** Sample a cross-section of PCs and audio interfaces with raw ADC timing observable. Include system-board clocks and external USB interfaces separately. Keep NTP/OS synchronization disabled for a physical-rate run or log every correction and slewing action. If the operating system's disciplined clock is an intended input, test it as a separate composite system. Cover the ±200 ppm search label as an absolute-offset scenario without implying it predicts slew.
- **CB SSB radios.** Select exact radio models and revisions, including representative crystal-controlled and synthesized designs where available. Measure transmitted RF against the reference and receive a stable injected RF signal while tracking demodulated audio separately. Record BFO/product-detector and frequency-display behavior. Keying may heat the PA, mixer, reference and cabinet differently, so vary transmit power and duty cycle and observe post-transmit recovery.
- **ATS Mini V4.** Record the PCB revision (V4, V4a, V4b or other), installed SI4732 module/clock source, firmware and patch, band-specific SSB calibration value, and any modifications. Measure the physical reference where accessible. In parallel, inject a stable RF tone and record recovered audio pitch. Begin at fixed tuning and BFO. In separate, time-marked runs, change the center frequency at fixed BFO, change BFO at fixed center frequency, and repeat with each patch state under investigation. Changes confined to those event markers implicate the combined tuning and DSP chain. Motion at fixed tuning warrants checking the reference and temperature channels before inferring crystal drift. [ATS Mini experimental-patch observations, 2026](https://github.com/esp32-si4732/ats-mini/discussions/377)
- **Icom IC-7100.** Record unit revision/serial, band and frequency, mode, selected reference/TCXO setting, supply, fan operation, receive and transmit power/duty, and warm-up state. Measure the actual transmitted carrier against the reference. Its published ±0.5 ppm specification at 430 MHz over 0–50 °C is an offset specification, not a rate guarantee. Extrapolation to another band is a separate model assumption.
- **GPSDO XO, TCXO and OCXO.** Identify the exact GPSDO, inner oscillator, firmware and loop configuration. Test locked steady operation, acquisition, deliberate loss of GNSS, holdover, reacquisition and output settling separately. Capture 1PPS time error and 10 MHz phase/frequency when available. Log steering commands and lock status. PPS residuals and disciplined 10 MHz output are different observables. Do not infer intrinsic free-running oscillator behavior from a closed-loop output without recording controller state.

Treat each physical oscillator, its paired receiver/transmitter, and each enclosure as sampling units. Repeated environmental cycles on one device are repeated measures, not independent hardware. Preserve individual traces and use hierarchical summaries that separate unit, run, event and residual variation.

## Environmental and operating event strata

Define each event by measured conditions and state transitions, not labels alone. Hold the device and reference wiring fixed within a paired control/event block. Randomize event order where practical, include a settled baseline between events, and retain repeated runs after the baseline returns. Avoid changing several factors at once in the first phase.

1. **Settled indoor baseline.** Use a sheltered, stable room with no deliberate nearby heating or cooling and no direct sun. Record local air and device temperatures. This anchors repeatability and counter noise.
2. **Ordinary room/HVAC.** Run realistic HVAC cycling and airflow changes while preserving device placement. Log supply and return airflow, room temperature, nearby electronics activity and fan state. Include a quiet reference unit isolated from the airflow as a concurrent control.
3. **Neighboring electronics.** Apply reproducible power/load cycles to nearby equipment with its temperature and fan state logged. Include heating and subsequent cooling airflow. Keep distance and orientation fixed and report them.
4. **Warm-up, transmit and duty cycle.** Begin from documented cold and equilibrated states. For radios, use a predeclared transmit-power and keying schedule followed by receive-only recovery. Mark every key transition. For computers and audio interfaces, mark boot, codec enable, sample-rate change and workload changes. Repeat with fans in automatic, fixed and off modes only where device limits permit.
5. **Parked vehicle exposure.** Compare shade and direct solar exposure at fixed placement, and record cabin air, enclosure and oscillator proxy temperatures, solar irradiance, window/vent state and wind when available. Include sun-to-cloud, cloud-to-sun or shade transitions when naturally available. Do not convert vehicle cabin air rates directly into crystal temperature rates. A parked-car thermal study measured major air/surface differences and tens-of-minutes heating, while a 10-second field study found substantial cabin/body temperature heterogeneity. These inform event capture, not oscillator response. [Horak et al., parked-car cabin temperature](https://link.springer.com/article/10.1007/s00704-016-1861-3) · [Al-Khulaifi et al., multi-car temperature and humidity study](https://www.frontiersin.org/journals/built-environment/articles/10.3389/fbuil.2022.1041305/full)
6. **Humidity and condensation.** Measure humidity and dew point independently. First test slow humidity variation within a dry, non-condensing envelope. Treat condensation, water exposure and rapid dew-point crossing as separate events with electrical safety and instrument protection. Quartz studies report humidity sensitivity that can have multi-day time constants, so ordinary outdoor RH variation should not be assumed to create a fast frequency ramp. [Wallis, humidity effects on precision oscillators](https://tf.nist.gov/general/pdf/786.pdf)
7. **Supply and mechanical disturbance.** Apply only manufacturer-compliant input-supply variation and representative vibration. Log the waveform and acceleration at the device, orientation, mount, cable stress and event time. Keep these runs separate from thermal ramps. Fan airflow can produce different stability changes in different OCXO constructions, so report direction and model rather than a universal airflow correction. [Microchip/Vectron, environmental influences on short-term stability](https://www.microchip.com/content/dam/mchp/documents/VOP/ApplicationNotes/ApplicationNotes/Environmental%20Influences%20on%20Quartz%20Oscillator%20Short%20Term%20Stability.pdf)

Include moderate conditions and the most challenging manufacturer-compliant condition of interest. Do not call an unconstrained global environment a bounded worst case. Bound the tested temperature range, ramp, airflow, sun exposure, humidity, voltage, vibration and operating state. Suspend runs at equipment-specific safety limits.

## Staged and bounded execution

### Stage A — Setup and signal-chain controls

Verify instrument calibration and noise floor with the common-reference control. Confirm that the DUT path actually measures physical sample timing or RF frequency. Test known frequency offsets and a known synthetic phase/frequency ramp through the measurement chain, then verify recovered values and uncertainties. Measure a stationary control for at least the longest planned short analysis interval and a full environmental block. Check timestamp alignment and inspect missing samples, counter dead time, clipping, unlock, resampling or mode changes. Resolve setup errors before collecting environmental records.

### Stage B — Low-cost screening

Use a small set of units across all requested classes, with one clearly defined baseline and a limited, repeatable subset of event strata. Run enough cycles to check repeatability and reveal whether the largest excursions cluster around warm-up, fan switching, transmit, environmental transition or servo state. This is discovery only. Do not estimate a population tail from this screen. Use it to identify the more informative hardware/state/event combinations for Stage C.

### Stage C — Targeted replication

Choose device and event strata from Stage B before examining the confirming traces. Add independent units and repeat the distinguishing event with its control. Where multiple devices are necessary to construct a pairwise bound, measure both concurrently against the same reference and preserve correlations. Keep sample size and runtime proportionate to the specific claim. If estimating a percentile, state the target percentile and confidence method before collecting the confirmatory sample. Rare events need enough independent event opportunities to support the chosen tail claim. Otherwise report observed maxima and the limits of the sample.

For example, under independent identically distributed event trials and a fixed threshold, zero exceedances in n trials give a one-sided 95% upper exceedance limit of `1 - 0.05^(1/n)`. It takes 59 such trials for this upper limit to be at most 5%, and 299 for at most 1%. These are sample-size illustrations for that model. Sliding windows on one thermal transient, paired instruments sharing disturbances and repeated tests of one device cannot be counted as independent draws from deployed equipment.

### Stage D — Map measurements to Matrix

For every valid trace, calculate signed and absolute finite-window slopes at the predeclared windows, including shorter intervals than the useful receiver aperture when instrument bandwidth permits. Report median, quantiles chosen in advance, maximum, run-level range, unit-level variation and uncertainty. Include thermal-response lag, reversal and any piecewise or abrupt events in plots and data. Mark retunes, NTP corrections, GPSDO steering and mode changes so their apparent slopes are not treated as continuous free-running behavior.

Convert measured reference changes to RF Hz/s and audio-tone Hz/s at the actual frequency coordinates. For Tx/Rx independent oscillators, combine to a conservative pairwise envelope by adding magnitudes. Use covariance-aware pairwise evidence when the references are demonstrably shared or correlated. Compare each proposed rate to both the empirical event distribution and the existing declared offset envelope. Identify cases where a rate could drive the receiver beyond its offset or IF support before the measurement window ends.

No one filter or low-order trajectory is presumed adequate. Candidate fits may include piecewise-linear segments, thermal static curve plus lagged state, hysteresis branch, and correlated stochastic frequency noise. Compare each candidate on held-out complete events, including a reversal or transient not used for fitting. Preserve the residual trace and evaluate finite-window extrema, not only RMS fit. A more detailed physical model is justified when its inputs are observable and it improves held-out prediction. A bounded rate-only path remains useful when only a conservative search envelope is needed.

### Stage E — Bounded native replay qualification

After a measurement-derived or explicitly proposed envelope exists, create replay traces from measured held-out events and separate synthetic boundary trajectories. Exercise exact Matrix input coordinates and declarations. Include monotone ramps, same-endpoint reversals, irregular slopes, rapid event transitions and shared/independent reference cases. Preserve the existing full offset bounds and every public hypothesis. Check that the planned geometry covers the trajectory across each DATA aperture, that interval transitions do not exceed the claimed bound, and that resource admission handles the resulting complete search. Treat synthetic boundary replay as geometry coverage, measured trace replay as evidence-specific performance, and complete receiver delivery as a separate qualification result.

This protocol does not authorize or report a production edit or a receiver campaign. It provides a measurement specification for subsequent scoped work.

## Trace record

Store one immutable raw trace per run with a sidecar metadata record. The exact file format may be CSV plus JSON or an equivalent openly readable form. Include at least:

```text
run_id, device_id, oscillator_id, pair_id, event_id, replicate_id
manufacturer, model, serial_hash, board_revision, oscillator_part, firmware
radio_band, RF_frequency_Hz, audio_frequency_Hz, mode, load, transmit_state
sample_index_or_UTC, phase_or_time_error_s, measured_frequency_Hz
reference_frequency_Hz, measured_fractional_frequency, estimator_tau_s
counter_gate_s, dead_time_s, phase_readout_bandwidth_Hz, instrument_uncertainty
room_temperature_C, enclosure_temperature_C, oscillator_proxy_temperature_C
relative_humidity_percent, dew_point_C, irradiance_W_m2, airflow_state
supply_voltage_V, supply_current_A, vibration_m_s2, GPS_lock_state, servo_state
NTP_or_clock_steering_state, fan_state, event_marker, missing_or_invalid_reason
```

Use stable pseudonymous device IDs when a serial number should not be distributed, but retain the mapping locally with the instrument records. Save analysis code version, command, calibration references, raw-data checksum and all exclusion decisions. Never silently interpolate missing observations through a mode transition or suspected peak.

## Evidence sources and limits

NIST's handbook supplies the standard definitions and interpretation of frequency stability statistics. Walls and Gagnepain document unit-specific static and dynamic thermal sensitivities in quartz oscillators. Recent TCXO work reports thermal hysteresis over controlled cycles. NIST chamber work shows GPSDO output depends on thermal state and disciplining loop. Computer-clock studies observe longer-timescale ambient effects, while audio-clock practitioner traces show fan and warm-up changes in particular devices. Each source is informative for test design and its own oscillator class. None by itself supplies a representative population distribution for the complete set of PC, CB/ATS, IC-7100 and hobbyist GPSDO devices under all requested real-world events.

- [Riley, NIST Handbook of Frequency Stability Analysis](https://doi.org/10.6028/NIST.SP.1065)
- [Dawkins, McFerran and Luiten, counter weighting and frequency stability](https://doi.org/10.1109/TUFFC.2007.337)
- [Piester, Staliuniene and Bauch, counter measurement and traceability, 2024](https://doi.org/10.1088/1361-6501/ad1c4a)
- [Walls and Gagnepain, Environmental Sensitivities of Quartz Oscillators](https://tf.nist.gov/general/pdf/1168.pdf)
- [Wang and Wu, TCXO thermal hysteresis study](https://doi.org/10.3390/s20236812)
- [NIST GPSDO chamber work](https://tsapps.nist.gov/publication/get_pdf.cfm?pub_id=936216)
- [Levine, statistics of computer clocks](https://pmc.ncbi.nlm.nih.gov/articles/PMC9017020/)
- [Sound-card clock drift measurements](https://www.qsl.net/dl4yhf/speclab/frqcalib.htm)
- [IC-7100 technical specifications](https://www.icomjapan.com/lineup/products/IC-7100EUR/#Specifications)
- [ATS Mini V4 manual](https://esp32-si4732.github.io/ats-mini/manual.html)

## Decisions to record after measurement

A recommendation for a default or suggested rate should state the supported hardware identity, independent unit count, tested state and environmental envelope, observation duration, estimator bandwidth and window, observed distribution or bound, uncertainty, pairwise construction, coordinate conversion, existing offset envelope, replay evidence and open conditions. State whether the recommendation is a population estimate, a conservative observed maximum, a manufacturer-supported bound or an engineering stress. Preserve contradictory units, failed events and conditions where an apparently stable device showed transient motion. Keep startup, locked steady operation, holdover, reacquisition, retune, sample-rate change and propagation motion distinct.
