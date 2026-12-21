# Traffic power and passive satellite evidence

**21 December 2026 update.** The [Cedar Park recordings and level checks](ft4-received-levels.md)
now support additional FT4 cases for RS-44 and JO-97. Earlier traffic
levels remain available under Reference. The post-decode audio SNR is
separate from the spectral power indicator discussed below.

**21 December update.** [Recorded FT4 frame levels](ft4-received-levels.md)
and the [shared power calculation](relay-gain.md) supersede earlier
caps and operating points. They do not establish activity probabilities.

## Scope and strength of evidence

This note supports the satellite simulator and passive receiver. It does not establish a universal traffic distribution or a calibrated signal level for any satellite. See [operational status](operational-ssb-satellites.md), [FT4 evidence](ft4-satellite-evidence.md), [signal model](signal-model.md), and [link and coexistence](link-and-coexistence.md). Operational availability, legality of a mode, and evidence that it was actually heard are separate questions. The simulator should distinguish a reported waveform from a hypothetical scenario.

The following sources support different parts of the model.

* Franke, Somerville and Taylor, [The FT4 and FT8 Communication Protocols, QEX 2020](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf), describe waveform construction, timing and simulation sensitivity on AWGN and standard HF channels. FT4 trades approximately 3.2 dB sensitivity for twice the sequence rate relative to FT8 under their test conditions. These are protocol measurements and do not measure satellite traffic or promise equivalent reception with Doppler and a particular radio.
* [Daniel Estévez's 2017 FO-29 FT8 experiment](https://destevez.net/2017/11/first-ft8-test-through-fo-29/) records 24 decodes from 33 even FT8 periods on one pass. The operator adjusted uplink power, and the receiver used a directional antenna. The analysis reports rapidly changing Doppler and different frequency offsets for the FT8 signal and beacon. It is evidence of feasibility on that date, not a random sample of activity, proof of omnidirectional performance, or permission to use FT8 under a later operating restriction. The recorded integrated FT8 and beacon powers were comparable for that recording under the author's processing normalization.
* [R3 Radio Research's RS-44 FT4 operating account](https://r3radioresearch.com/p/ft4-satellite-operations/) describes aiming for roughly −12 to −8 dB in the WSJT-X 2500 Hz reference bandwidth, with approximately −15 dB sometimes decoded at low elevation in that setup. The author describes around five to seven QSOs on a good weekend pass. This is an operator report, not an unbiased occupancy or amplitude survey. The stated SNR is not a guaranteed threshold.
* [AMSAT's Linear Transponder Module](https://www.amsat.org/amsat-linear-transponder-module/) describes an inverting 30 kHz transponder, BPSK telemetry and typical directional uplinks of 5–10 W. Its guidance limits downlink strength relative to the beacon. The recommendation is an operating practice, not a fixed transponder gain or a universal calibrated received power.
* [AMSAT-UK's 2024 Newfoundland QO-100 report](https://amsat-uk.org/2024/05/12/newfoundland-qo-100-contact-successful-more-planned/) documents an FT8 contact at very low elevation, considerable fading and a signal too weak for SSB in that setup. The report also describes FT4-capable equipment for subsequent planned activity. Equipment capability alone does not prove FT4 traffic.
* [Estévez's QO-100 wideband power-budget measurements](https://destevez.net/2023/04/measuring-the-qo-100-wb-transponder-power-budget/) use weeks of waterfall data and relative calibration against receiver noise. Transponder transfer and station G/T were assumed sufficiently stable, with caveats. This is the wideband GEO transponder, not a direct measurement of narrowband LEO gain or traffic. It demonstrates why changing load and gain deserve separate treatment.
* Quintana-Díaz and colleagues, [Remote Sensing 13, 3252 (2021)](https://doi.org/10.3390/rs13163252), report spatially and temporally variable UHF interference measured by LUME-1. Their examples include short pulses and band-limited interference. The satellite, frequencies and measurement geometry differ from the amateur downlinks here. A stationary Gaussian noise model alone cannot reproduce those observations.

For current mode permissions and evidence per spacecraft consult the status and evidence notes. A reported historical FT8 contact is not proof of present use. For QO-100 apply the [AMSAT-DL narrowband band plan](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/) to the relevant segment. For FO-29 consult the [2026 AMSAT operational notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/) before interpreting old digital experiments as current operating guidance.

The [regional replay](regional-simulation.md) applies one scenario to the compiled receiver. It does not implement the full range of alternatives below. See also the [automatic reports and their selection effects](automatic-traffic-reports.md).

## What to simulate

A linear transponder relays the sum of signals arriving in its usable uplink passband. User traffic can consist of short digital bursts, speech, keyed CW, and noise relayed through the satellite. A beacon may be generated separately and may have a different frequency reference or power path. On QO-100, uplink and downlink propagation and a ground-originated beacon have distinct roles. A single observed signal does not give the aggregate transponder power.

* Generate FT8 and FT4 only as reported or explicitly hypothetical modes. Their 15 s and 7.5 s sequence grids do not imply continuous transmission. A station commonly alternates transmit and receive sequences, with gaps and aborted contacts. Use protocol-valid waveform generation if a decoder is meant to succeed. A synthetic tonal burst can exercise a power detector but is insufficient to claim a successful FT decode.
* Model CW as keyed carriers with finite rise and fall and variable message timing. Speech SSB has irregular envelope, silence and a distributed spectrum. Band-limited noise with speech-like envelope is a useful detector stimulus, but is not intelligible speech. Beacon modulation and bandwidth must follow the individual satellite's documentation. Do not insert a beacon where none is known.
* Include passes with no users, intermittent activity, several overlapping signals, independent source frequencies and strong interfering stations. No surveyed distribution of user counts or on-air duty cycles is established here. Suggested counts of 0, 1, 3 and 8 are scenario choices, not measured frequencies. Constrain occupied frequencies to plausible translated passband positions and avoid treating a band-plan ceiling as typical power.
* Model slant range, receive antenna pattern, polarization mismatch, local obstruction and time-correlated fading separately. A nominal 0 dBi gain is a chosen reference and does not guarantee uniform gain over the sky. Distinguish uplink fading, downlink fading and transponder compression. Strong carriers can change the gain available to other signals. Nearby terrestrial interference and receiver AGC may dominate the measured audio.
* Use scenario losses such as 0, 6, 15 and 30 dB as sensitivity probes, not an empirical fading distribution. Test both smooth and abrupt correlated changes, and vary the time scale. Do not assign success probabilities without measurements.

A useful free-space reference is FSPL = 20 log10(4πrf/c), with range r in metres and frequency f in Hz. At 435.640 MHz, increasing range from 500 to 1350 km adds 20 log10(1350/500) = 8.63 dB loss. At 145.960 MHz the same range change has the same differential loss. The estimate excludes antenna, atmospheric, polarization and ground effects, and the range must come from geometry. See [ITU-R P.525](https://www.itu.int/rec/R-REC-P.525/en).

## Normalize power before comparing modes

Define C as signal-only power at a declared reference plane, N0 as input-referred noise power density in W/Hz, and B as equivalent noise bandwidth in Hz. Then

    C/N [dB] = C/N0 [dB Hz] − 10 log10(B / 1 Hz)
    C/N0 [dB Hz] = (C/N in 2500 Hz) [dB] + 33.98

The last relation assumes the reported signal power and the noise convention match the chosen reference plane. WSJT-X reports SNR relative to 2500 Hz. It does not report SNR in a single FFT bin. A −12 dB report corresponds to about 21.98 dB Hz, −8 dB to 25.98 dB Hz, and −15 dB to 18.98 dB Hz. These are approximate conversions of reported estimates, not independent calibrated measurements.

For an illustrative input-referred system temperature of 500 K, kT gives N0 ≈ −171.61 dBm/Hz. A 21.98 dB Hz signal would then have C ≈ −149.63 dBm. Changing the assumed system temperature changes absolute C and N0. This is a teaching example, not an IC-7100 sensitivity measurement. Temperature here includes antenna and receiver noise referred to the same plane. For a normalized simulator one may set N0 to a convenient unit and use C/N0 = 10^(X/10) Hz for X in dB Hz.

For a complex baseband noise model with two-sided PSD N0 over sample rate Fs, complex noise variance is N0 Fs. For real audio with one-sided PSD N0 over 0 to Fs/2, variance is N0 Fs/2. A consistent real projection of a complex envelope uses sqrt(2) times the real part when preserving the complex signal's average power. Audio filtering changes the effective bandwidth. Avoid applying a second factor of two when the existing channel model already defines its convention. For independent signals sum powers in linear units, while coherent waveforms must be summed as amplitudes. Apply activity duty cycle to long-time average power only once. In a burst with active power C and duty d, average signal power is dC.

Illustrative active digital scenarios can span −25 to +5 dB in 2500 Hz, or about 9 to 39 dB Hz. The wider endpoints are stress cases, not measurements. The −15 to −8 dB operator example is a useful narrower set for a specific reported situation. Include no signal and stronger interferers separately. A decoder's threshold depends on waveform, integration, frequency error, fading and implementation; do not assign green confirmation solely from injected power.

## What a power detector can establish

The current [satellite detector](../../../src/gui/satellite_detector.cpp) uses 8 kHz audio, a 1024-point Hann FFT and local median power. Its bin spacing is 7.8125 Hz and its equivalent noise bandwidth is approximately 11.73 Hz for the symmetric window (1.5 × 8,000 / 1,023). The threshold and continuity checks are heuristics. They measure local spectral contrast, not calibrated absolute power or satellite identity. Local peak selection, window leakage, correlated bins, noise variation and interference change the false-alarm rate.

For a stationary, exactly bin-centred tone and white noise, expected bin power divided by mean noise power is approximately

    1 + (C/N0 in Hz) / 11.73 Hz.

At 18.98, 21.98 and 25.98 dB Hz this gives roughly 7.8, 14.5 and 34.8, or 8.9, 11.6 and 15.4 dB. A noise-only exponential bin-power distribution has median ln(2) times its mean, so dividing by an ideal median increases the ratio of expectations by about 1.59 dB. This approximation is not a detection probability. FFT bins are correlated under Hann windowing, and the actual local median can contain other signals. A tone off a bin centre loses peak response. FT8 and FT4 switch tones, so a single-bin stationary calculation cannot predict their peak statistics. Test actual waveforms through the actual filter and detector.

A broad SSB signal may raise much of the local median and leave no conspicuous peak. A completely occupied audio passband can make a median-normalized power detector insensitive to the overall rise. Conversely an unrelated carrier can satisfy a peak-and-slope test. Receiver AGC can suppress absolute amplitude changes. Use an independently estimated noise floor or calibrated off-signal reference where available, track filter and gain changes, and mark absent or uncertain evidence as such.

Power can suggest an occupied frequency region and a Doppler-compatible trajectory. It cannot generally distinguish overlapping satellites, identify an unknown transmitter location or establish an orbit. For first-order one-way Doppler, with positive radial velocity defined as recession, frequency shift is −f v_r/c. A relayed signal includes uplink and downlink terms and possible spectral inversion, oscillator offsets and sender precompensation. An observed user carrier therefore need not follow a direct downlink beacon's track. A fixed terrestrial interferer, a changing user frequency, or another satellite may fit a short arc. The wide transponder passband also does not imply that any signal occupies every frequency.

## Passive scoring and validation

1. Record time, tuned RF frequency, sideband, sample rate, filter width, gain/AGC state when available, and frequency uncertainty. A single narrow audio channel samples only the tuned portion of a transponder. Sequential retuning produces gaps and a biased view of traffic.
2. Compare power to the predicted observable frequency and slope over time, allowing separate nuisance offsets for each user and radio. Use a competing stationary/interference hypothesis and account for multiple searched tracks. Score gaps as unobserved unless a calibrated sensitivity model establishes otherwise. A beacon or successful FT decode is stronger evidence, but neither alone proves the orbit.
3. Test with independent passes and real recorded audio where available, including no-satellite intervals, busy overlapping passes, weak signals and oscillator drift. Report false associations, missed detections and held-out frequency residuals. Correlated measurements in one burst are not independent trials. Avoid treating simulation-generated truth as field validation.
4. Distinguish red (no confirmation), yellow (compatible power evidence), and green (valid decoded FT message) as user-interface evidence levels. Report the observation time and do not imply permanent confirmation. A valid decode can come from another overlapping satellite or local station, so attribution may remain ambiguous.

For accelerated simulation, progress orbital and traffic time together. FT symbol periods and slot boundaries should remain correct in simulated time. If audio is played faster in real time, ordinary decoders will see altered symbol rates and frequencies. Prefer processing native-rate simulated segments with explicit simulated timestamps and bounded work. A requested 1000× clock rate is not evidence that the machine can decode 1000× more audio. Display or report backlog and dropped simulated intervals rather than claiming full real-time coverage.

No local observation in this note establishes that low-power omnidirectional Matrix transmissions are always feasible or undetectable to other users. Validate link budgets and traffic models against authorized measurements before making operational claims. Passive diagnosis does not confer authorization to transmit.
