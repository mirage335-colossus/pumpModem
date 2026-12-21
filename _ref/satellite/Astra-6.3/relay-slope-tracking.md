# Learning a listening correction from other stations

**21 December update.** The [new replay and simulation](passive-tuning.md) add
relative RF, competing fixed-uplink and downlink hypotheses and four
sender policies. The original experiment below describes the earlier
slope-only implementation.

20 December 2026. This experiment extends [the previous beacon and spacing study](spacing-grids-and-corrections.md). It addresses a narrower question than [recovering orbital elements](passive-orbit-estimation.md). Can a single, offline USB receiver predict a more useful **downlink frequency trajectory at its own station** after hearing several independent groups of FT signals through the same relay?

## Why burst stability helps and where the inference fails

For carrier frequencies in Hz, write the first-order Doppler of each leg as D = −f v/c, with radial speed positive for recession. For a small interval in a linear passband, differentiation after removing the decoded FT modulation gives approximately

    measured RF slope = D′down + s (D′up + u′) + b′relay + b′local + error

Here s is −1 for an inverting transponder and +1 otherwise. The variable u includes any retuning or software compensation applied by the other station. Signed oscillator contributions are in the b terms. The measured RF slope includes the slope added back from our own virtual dial history. A constant transmit-frequency error drops out. A drifting oscillator, steps through a burst and other operators' tracking errors remain.

| Sender behavior | What the receiver can infer |
|---|---|
| Accurate compensation to a fixed satellite-frame channel | The uplink terms approximately cancel. This is the useful working hypothesis. |
| Fixed ground transmitter with an excellent oscillator | Its entire geometric uplink acceleration remains. At high elevation this can dominate the downlink on an inverting U/V relay. |
| Different uplink predictions, partial or stepped compensation | A mixture of biases, drift, steps and missed decodes. Reject inconsistent fits. |
| Shared bad ephemeris, shared tuning software or tracking another user's downlink | Many calls can support the same erroneous correction. Caller diversity and held-out passes reduce some failures but cannot resolve this ambiguity in general. |

An arbitrary slope per burst can absorb the difference between any two candidate downlink models. With no independent restriction on those slopes this is an identifiability problem even in noiseless audio. A grid alone also leaves the transmitter somewhere within a 2° by 1° cell, possibly elsewhere when portable or misconfigured. We use it only to reject grossly inconsistent geometry. An on-frequency FT message is evidence of reception. It cannot authenticate a relay.

[Beumer and colleagues, AMSAT Journal, May/June 2020, pp. 19–20](https://edge.flexradio.com/www/uploads/20200818232601/The-AMSAT-Journal-May-June-2020-FT4.pdf) describe active uplink and downlink compensation, fast tuning updates, pass-scale errors and successful FT4 contacts. A full pass excursion is a different statistic from drift within one burst. [Estévez's two-leg analysis](https://destevez.net/2017/10/wsjt-x-and-linear-satellites-part-ii/) gives a practical comparison with a restricted time shift. The [FT protocol study](ft4-signals.md) and [single-radio measurements](passive-measurements.md) discuss the known waveform and timing assumptions. Neither published contacts nor the successful decodes selected by a receiver estimate the proportion of all transmissions with a given compensation policy.

There is a substantial difference between this observation and other published orbit estimators. [Deng et al. (2024)](https://doi.org/10.3390/rs16050912) combine an initial search with multi-pass association and dynamical fitting of signals from spacecraft. Their single-site work supports investigating phases and using observations across passes. [Henault and Guimond (2025)](https://doi.org/10.1016/j.asr.2024.12.073) add interferometry from two antennas. A [September 2026 Iridium NEXT study](https://doi.org/10.3390/s26185932) uses several receiving sites, TLE priors and a dynamics-constrained fit with adaptive weights. Its ground-positioning RMSE is neither an orbital accuracy bound nor a prediction for relayed amateur FT audio. Those priors, spatial measurements and transmitter properties cannot be imported into this one-radio experiment. The [earlier offline VHF replay](passive-replay.md) supplies a useful counterexample to trusting a fit on its own data.

## What runs

The [detector](../../../src/gui/satellite_detector.cpp) estimates the frequency trajectory from the actual decoded waveform, including the signs of its internal drift corrections. See [burst measurement](ft-slope.md) for the estimator checks. No synthetic symbol, sender identity, pass error, generated power or truth position enters the estimator. A standard decoded sender becomes a bounded numerical identifier for grouping. A decode can still count, and can still put a grid on the map, when no usable track survives.

The [monitor](../../../src/satellite/monitor.cpp) combines the measured **virtual** audio slope with the virtual dial's chord from the recorded tuning history. Use the central four seconds of FT4 or ten seconds of FT8. A dial slope sampled when the decoder returns could belong to a different part of the pass. A constant operator-assumed dial has no acknowledged history. Live training requires automatic USB control. Continuous tuning in [the simulation](../../../src/satellite/simulation.cpp) supplies the corresponding scheduled dial at the two times. The chord approximates a weighted fitted slope, with additional error on highly curved tracks, especially near closest approach. Analog filter group delay, USB timing, discrete tuning transients and capture clock accuracy still require radio tests.

[RelayTracking](../../../src/satellite/relay_tracking.cpp) is local to a station, mode and parent orbit. Its gates are engineering hypotheses, without a calibrated false-acceptance probability.

1. Use Listen only. Keep direct beacon visits separate. Exclude GEO, station radii over 5 miles, unknown senders, nonfinite inputs, and slope errors estimated above 0.20 Hz/s. Reject reported sender centers below −5° and require receiver elevation of at least 5° throughout the sampled phase hypotheses. This assumes a known approximate orbit, a stationary site and reasonable UTC.
2. Evaluate predicted downlink drift for a single phase displacement at −12 to +12 s every 3 s. Preserve Earth orientation as in the beacon solver. Discard flat or turning arcs, including a change below 0.12 Hz/s between shifts −3 and +3 s. Reject measurements more than 1 Hz/s outside the predicted range. Use quadratic interpolation for a quarter-second search. The grid increment is not the achieved accuracy.
3. Retain up to four measurements per caller and 32 per pass. Separate passes by a gap longer than the greater of 1,800 s and 40% of an orbital period. Require at least two callers per complete group. Keep up to eight groups from seven days. Changes in received power or the number of repeated calls cannot make one caller count as several independent stations.
4. Reserve the two most recent complete groups. Use at least three earlier groups with at least three different callers and at least two callers on each sign of phase sensitivity. For each candidate cap absolute error at 1 Hz/s, take the median per caller, then the median across callers in a group, then average across training groups. Compare with unchanged predictions and a constant-slope bias learned on training only. Exclude shifts below half a second or at the search boundary. Require training error under 0.30 Hz/s and improvement over both baselines exceeding 0.035 Hz/s.
5. Freeze the candidate. Each validation group separately needs error under 0.30 Hz/s, an improvement exceeding 0.035 Hz/s and over 25% against the better baseline. Require support from a caller absent from training. A later adverse group can retire the local correction. Confirmation leaves its original age intact. These are sequential checks. Repeated rolling trials across many passes still carry selection risk.
6. Apply a constant phase to automatic listening for at most 24 hours after the last validating observation, with priority to any current direct-beacon correction. The limit bounds extrapolation. It does not establish a 24-hour accuracy guarantee. The FT estimate never changes the map, visibility or transmit schedule, the Matrix carrier allowance, uplink, beacon fit or stored TLE. In the 20 December implementation the history was volatile. The [21 December update](implementation-evidence.md#field-recordings-in-the-application) adds bounded snapshot records with complete replay of the validation logic. Only live observations enter the file. Simulation remains isolated. There is no cross-station transfer of this fit.

## Controls

The native [recovery regression](../../../tests/test_satellite_recovery.cpp) uses the six bundled JO-97 passes near Unix seconds 1800031720, 1800074765, 1800115950, 1800159000, 1800205740 and 1800243240 at Cedar Park. These are **measurement-level** fixtures. Both +5 s and −5 s phase injections have moving receiver dials and repeated calls from one biased participant. A separate sixth group with an accurate parent tests retirement. Counterexamples cover the same caller repeated, no unseen callers, common drift, one side of the pass, an incorrect fourth or fifth group, missing or uncertain fits and larger station areas. Earlier testing with all independent stations on one side correctly failed the diversity gate. Interleaving the repeated and independent sources supplies the intended geometry.

The [monitor regression](../../../tests/test_satellite_monitor.cpp) exercises the same [dial history lookup](../../../src/satellite/dial_history.hpp) as the live receiver. A virtual dial moves at +2, +6 and −4 Hz/s before another step after the burst. The four-second chord at second 106 gives +5 Hz/s and the ten-second chord gives +1.4 Hz/s. Reversing all rates reverses both signs. A decoded −0.25 Hz/s residual is added once. A physical dial 7 Hz away at the midpoint checks the separate audio-frequency transformation. Missing early history, missing later audio, an empty history after failure and a manually assumed dial cannot supply a training slope. This verifies association logic without qualifying CI-V latency or the timing of a physical radio.

## Native audio replay at Cedar Park

This is a fixed synthetic stress example selected for high-elevation encounters, **not** a blind estimate of real traffic, false corrections or the fraction of passes that help. The JO-97 catalog entry (NORAD 43803, TLE epoch 26353.44386683) has no direct reference. Use the local Release build with the [shared noise model](thermal-model.md), [native simulation](../../../src/satellite/simulation.cpp), production decoder and 8 kHz synthetic audio. The TLE is about 27–34 days old on these dates in simulated January 2027. The illustrative aging function and a caller population with some uplink compensation favor a common phase model. Real drag errors, site errors and operator practice need not do so.

To reproduce, initialize a fresh `SurveySetup` with JO-97 alone enabled and pinned, `operation="listen"`, Typical noise, the built-in orbit and 30.5129° N, 97.8187° W, zero height. At each Unix UTC start below construct a new `SurveyScene`, execute 2,400 steps of 125 ms, copy only its `relay_tracks` to the next setup and call `advance(start + 3300)` on the JO-97 tracker. This gives five minutes of observations followed by at least 50 minutes of silence. There are no observations between these visits. The estimator is never given a pass maximum, orbit error, simulated station position, scheduled traffic or sender identity from the generator.

    1800031560 1800074610 1800115800 1800158850 1800205590
    1800243090 1800289800 1800332850 1800379590 1800417090
    1800463830 1800506880 1800548070 1800591090

For **evaluation only**, record the dial after the first step of each simulated second at its starting UTC. Use the ideal downlink dial at the displaced receiver under the synthetic orbit error as the target, given by `listening_center_hz(mode) × (1 − radial_speed_km_s / 299792.458) − 1550`. Score the error of the parent dial at the nominal station and of the actual listening dial against that same target. This isolates geometric centering over the entire window, including seconds without traffic. The target excludes local oscillator error, relay translation and the other station's tuning.

| Assumed gain | Area | Synthetic orbit aging | Decodes / complete visible bursts over all visits | Result |
|---|---|---|---:|---|
| 0 dBi | 5 mi | Enabled | 149 / 202 | Two visits began with a validated FT shift |
| 9 dBi | 5 mi | Enabled | 194 / 202 | Three visits began with a validated FT shift |
| 0 dBi | 5 mi | Disabled | 152 / 202 | No shift accepted even with a displaced station |
| 0 dBi | Exact | Disabled | 149 / 202 | No shift accepted, zero geometric error |

Two visits contained no complete visible burst. At 0 dBi the first five usable groups gave an unsuccessful fit. After six groups with 62 retained measurements the candidate was +7.50 s. The next visit was outside training and validation. At its end the slope test rejected continued use despite the better geometric centering. Later a new +8.25 s fit passed. The table reports all visits entered with a correction. The denominator here counts complete bursts on a visible two-ended path. It does not condition on successful decoding.

| UTC start | Gain dBi | Applied s | Parent RMS Hz | Corrected RMS Hz | Corrected peak absolute Hz | Decodes / visible | Decision after visit |
|---:|---:|---:|---:|---:|---:|---:|---|
| 1800332850 | 0 | 7.50 | 226.9 | 40.6 | 72.7 | 9 / 13 | Retire |
| 1800591090 | 0 | 8.25 | 276.0 | 39.0 | 80.0 | 11 / 13 | Retain |
| 1800332850 | 9 | 7.50 | 226.9 | 40.6 | 72.7 | 13 / 13 | Retain |
| 1800463830 | 9 | 7.50 | 236.9 | 22.4 | 45.7 | 17 / 17 | Retire |
| 1800591090 | 9 | 8.50 | 276.0 | 31.8 | 65.2 | 13 / 13 | Retire |

Repeating the two 0 dBi visits with empty tracking state at each start gave **10 / 13 and 11 / 13**. Thus centering improved substantially, while the decode count fell by one in the first comparison and tied in the second. Reducing a few hundred hertz of offset inside an already usable filter does not necessarily improve a blind FT decoder. The receiver can also lose a good solution when it demands further slope improvements. These are real weaknesses of a short-lived, conservative rule. The cases do not support narrowing a Matrix carrier window on the strength of an FT fit.

### What might improve the estimate

Record bursts with UTC, actual dial readback and independent contemporaneous beacon or orbit references across several stations and seasons. Preserve pass intervals with no successful messages. Separate error on the next unseen pass from in-sample error, geographic transfer and the next day's error. Include an accurate parent, common wrong ephemeris, inconsistent compensation, stepped transmitters, drifting relay translation, time errors, weak signal selection and independent station motion. Compare unchanged predictions, robust phase alone, a joint phase/rate fit and a mixture of uplink behaviors. To distinguish a transmitter fixed at its ground frequency from a partially compensated one, propagate the whole reported grid on the uplink and marginalize its possible slopes with the transponder's inversion sign. Test that model on new callers before trusting the extra degrees of freedom. More parameters may fit every burst and remove the information needed to identify the satellite. A stable, independently identified direct reference remains valuable.
