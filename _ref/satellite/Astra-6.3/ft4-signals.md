# FT4 and other signals for single-radio passive observation

**Scope.** This chapter concerns reception through an ordinary SSB transceiver and its audio connection to a computer. The IC-7100 is the example. A sound device and accurately dated audio are still needed. The receiver never needs to emit a probing signal. The [search procedure](ft4-search.md), [measurement records](passive-measurements.md) and [recovery workflow](single-radio-recovery.md) connect observations to an orbit fit. These proposed procedures need qualification on the intended radio.

## What a decoded frame tells us

FT4 and FT8 are structured amateur-radio messages, normally used between operators. A valid message can convey callsigns, locators and reports. The message normally does **not** identify a satellite, give its ranging delay or specify the transmitting station's instantaneous RF frequency. A callsign may be a recipient, a hash or a previously cached interpretation. A signal with the same message could arrive directly, via a different satellite, or as a false decode. Preserve all plausible associations.

A direct beacon with a known frequency is often simpler for Doppler fitting. A relayed FT4 signal carries the uplink frequency behavior as well as the downlink motion. Its structured waveform is useful for measuring frequency at the receiver. A one-way Doppler orbit fit requires further assumptions about the uplink. See [the two-leg model](observations.md#measurement-model) and [the signal timing model](signal-model.md).

| Property | FT4 | FT8 |
|---|---|---|
| UTC sequence length | 7.5 s | 15 s |
| Nominal waveform duration | 105 × 0.048 = 5.04 s, including two ramp symbols | 79 × 0.160 = 12.64 s |
| Modulation | Continuous-phase 4-GFSK, spacing 20.8333 Hz, Gaussian BT = 1 | Continuous-phase 8-GFSK, spacing 6.25 Hz, Gaussian BT = 2 |
| Message coding | 77 payload bits, 14 CRC bits and 83 parity bits, LDPC (174,91) | Same code family and lengths |
| Data and sync | 87 two-bit data symbols and 16 sync symbols | 58 three-bit data symbols and 21 sync symbols |
| Nominal bandwidth scale | 4 × 20.8333 ≈ 83.3 Hz | 8 × 6.25 = 50 Hz |
| Practical trade-off | Shorter frame, wider tones, more rapid opportunities | Longer frame, narrower tones and generally better sensitivity in the cited simulation |

The [2020 QEX protocol paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf), especially sections 3–6, specifies the waveforms and discusses decoding. The bandwidth entries are nominal tone-span scales, not hard spectral edges or the complete radio passband requirement. The [current WSJT-X guide](https://wsjt.sourceforge.io/wsjtx-main_en.html) gives the sequence and coding descriptions. The QEX simulations report about a 3 dB FT8 sensitivity advantage over FT4 in AWGN and the studied mid-latitude channels. In a strongly spread channel their relative performance can change. Neither is a measured threshold for a moving amateur transponder. Reported WSJT-X SNR is referenced to 2,500 Hz, not the instantaneous tone bandwidth. The early [2019 FT4 proposal](https://wsjt.sourceforge.io/FT4_Protocol.pdf) describes superseded timing and symbol rates.

### Synchronization and frequency convention

Use zero-based symbol indices and state whether the ramps are counted. In the full 105-symbol FT4 frame the following layout comes from [the protocol paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) and [WSJT-X genft4 at a fixed revision](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/lib/ft4/genft4.f90).

| Indices | Content | Tone indices in increasing audio frequency |
|---|---|---|
| 0 | ramp up | 0 |
| 1–4 | sync 1 | 0, 1, 3, 2 |
| 5–33 | data 0–28 | encoded |
| 34–37 | sync 2 | 1, 0, 2, 3 |
| 38–66 | data 29–57 | encoded |
| 67–70 | sync 3 | 2, 3, 1, 0 |
| 71–99 | data 58–86 | encoded |
| 100–103 | sync 4 | 3, 2, 0, 1 |
| 104 | ramp down | 0 |

The source routine returns 103 sync/data tones and the waveform generator supplies the two ramps. Thus its one-based sync ranges are 1–4, 34–37, 67–70 and 100–103. The data Gray mapping is 00→0, 01→1, 11→2, 10→3. FT4 scrambles the 77 payload bits before CRC and LDPC encoding. Use the paper and source for the exact bit order and scrambler. Do not assume that an FT8 encoder with changed tone count is an FT4 encoder.

FT8's [genft8](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/lib/ft8/genft8.f90) has sync at indices 0–6, 36–42 and 72–78, using 3, 1, 4, 0, 6, 5, 2 each time. Data occupy 7–35 and 43–71. Its edge taper lies within the first and last symbols. For FT4 the [simulator](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/lib/ft4/ft4sim.f90) places the first sync symbol nominally 0.5 s after a slot boundary, with a preceding 48 ms ramp. The [decoder](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/lib/ft4_decode.f90) reports DT relative to that 0.5 s reference. The [FT8 simulator](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/lib/ft8/ft8sim.f90) similarly uses 0.5 s. Treat actual transmitter, audio buffering, propagation and receiver delay as separate offsets. Measure the reference used by the installed decoder. A displayed DT is not an absolute spacecraft range.

For a constant offset $f_0$, the nominal tone frequencies in audio are approximately $f_0+k/T$ where $T$ is the symbol period. Gaussian shaping smooths changes near boundaries. The RF-to-audio sign depends on receiver sideband and any translator. A linear inverting satellite reverses RF tone ordering. Receiving a conventional USB uplink through an inverting transponder may require LSB reception to restore the original audio tone order. Check the actual uplink convention and relay map. A fixed audio frequency offset cannot repair a reversed sequence. Test both allowed senses against known sync and preserve the chosen sign with the recording.

## One conventional radio and audio

The [WSJT-X installation and operating guide](https://wsjt.sourceforge.io/wsjtx-main_en.html) documents ordinary SSB transceiver use, 48 kHz 16-bit audio and clock synchronization. Its general ±1 s clock recommendation is for communications. More accurate measurements are useful for estimating orbit parameters, and FT4's shorter slot can make large time offsets especially damaging. The [WSJT developer discussion](https://www.mail-archive.com/search?f=1&l=wsjt-devel%40lists.sourceforge.net&o=newest&q=date%3A20190503) describes the tighter FT4 DT tolerance in the then-current decoder. Test the installed version's actual search range and behavior.

1. Connect receiver audio or the radio's USB audio device to the computer. Select the input in WSJT-X Settings → Audio and choose FT4 or FT8 in Mode. Configure the OS audio device at 48 kHz 16 bit, disable enhancements and avoid clipping. The decoder may resample internally. Set a sensible wide SSB filter and measure its usable edges and gain. Record the dial, mode, filter and actual audio frequency convention.
2. For receive-only work physically inhibit radio transmission where practical, disconnect transmit audio and disable VOX and automatic transmit features. In WSJT-X choose Rig None if tuning manually. If using CAT, give one program control and verify readback and settling. Keep Enable Tx off. Do not double-click messages while learning the controls because settings can enable transmission. The [WSJT-X radio and audio settings](https://wsjt.sourceforge.io/wsjtx-main_en.html) explain CAT and PTT options. Existing activity on an amateur satellite does not establish permission for any proposed transmission. See [operating boundaries](operating-boundaries.md).
3. Set UTC using a disciplined clock and record offset and uncertainty. A synchronized computer clock does not calibrate RF frequency or the audio sample rate. Record the mapping between sample count and UTC and whether the timestamp denotes first sample, block midpoint or delivery. Save actual dial changes, filter settings, time steps, sample gaps and audio device restarts. The [measurement chapter](passive-measurements.md#date-and-calibrate-the-samples) explains the separate error terms.
4. Set the decoder's frequency search limits and Wide Graph to cover the *measured usable audio* and leave room for all tones and drift. Use a fixed dial for a complete slot where possible. Record the absolute RF corresponding to the lowest tone, not just the audio offset. With manual tuning, log the actual settled dial and exclude transitions. A narrow filter can remove a tone before software sees it.
5. Save audio and original UTC metadata for later examination. WSJT-X Save decoded retains only sequences with a decode, while saving all audio is useful for studying misses if enabled. Its ALL.TXT records displayed activity subject to settings. Consult the [Save and Decode menus](https://wsjt.sourceforge.io/wsjtx-main_en.html#menus). File → Open can process provided sample WAVs as described in the guide. Use filenames and metadata appropriate to the installed version. Offline playback or a copied WAV does not recreate unknown sample timing or dial history.
6. Start with a known sample file from the WSJT-X distribution to verify mode, audio and decoding. Then record a real pass with transmission disabled. Record a noise-only interval and a known local reference where available. Compare Fast, Normal and Deep decoding on the same files. The guide notes that Deep can increase false decodes. Record decoder version, search limits, prior-information settings, text, SNR, DT, audio frequency, UTC, quality and alternatives.

WSJT-X's usual display is a useful detection aid. Its displayed frequency and DT are quantized and decoder-dependent. Neither is a calibrated RF measurement without the dial history and timing chain. Save rejected and undecoded intervals too. A conventional audio input captures only the passband currently tuned. No offline algorithm can recover a signal filtered out by the radio.

## From decoded symbols to a frequency track

One possible estimator uses the known sync symbols to search over start time, audio offset, drift and the two possible spectral senses. Search the finite range compatible with the radio and UTC uncertainty. For each candidate, generate a pulse-shaped template and correlate it with the observed audio. A simple noncoherent alternative sums energy at the predicted tone in each symbol interval. Complex analytic audio can be obtained by a Hilbert transform after filtering. Exclude filter-edge transients, normalize by local noise, and account for correlations between overlapping windows. The [QEX paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) describes WSJT-X's specific detection and decoding methods.

For a trial frequency $f$, rate $g$ and reference time $t_*$, remove the trial carrier phase $2\pi[f(t-t_*)+g(t-t_*)^2/2]$. A known template $s_n$ with trial timing yields the score

$$
Q=\frac{|\sum_n w_n z_n s_n^*|^2}{\sum_n w_n |s_n|^2}.
$$

Here $z_n$ is analytic audio after removing the trial carrier phase, $w_n$ is a declared weight and $s_n$ includes tone modulation and pulse shaping. Under white noise with correct weights this profiles an unknown complex amplitude. The expression with weights is a design score under more complicated noise. Search only the known sync segments until data bits are available. A full waveform template needs the adjacent symbols because Gaussian shaping spans boundaries. Alternatively use central symbol samples or simulate unknown adjacent symbols. Unknown phase across disconnected segments calls for separate complex amplitudes or summed powers. The decoder is a useful way to propose candidates before a bounded finer search.

For a successfully decoded message, reconstruct the **exact transmitted bits** using the matching message type and encoder, then re-encode and compare all symbols. A displayed callsign may have been inferred from a hash, so verify that re-encoding reproduces the candidate codeword and retains any a priori decoding assumptions. Frequency and drift can be refined on the complete waveform. If a pure linear drift is inadequate, use the predicted path phase or a short piecewise model and retain its uncertainty. At low SNR keep competing maxima and a noise-only hypothesis. Compare the selected fit to held-out symbols and independent recordings.

A fine frequency estimate on a short burst is not automatically a precise Doppler observation. Save the fitted frequency at a specified UTC reference, the drift in Hz/s, frequency–drift covariance, symbol timing, residual scores and competing hypotheses. Reconstruct RF using the actual dial and signed audio convention in [the measurement chapter](passive-measurements.md#reconstruct-rf-from-the-actual-chain). Exclude clipping, AGC transients, overlapping signals, incorrect polarity and retune gaps, or model them explicitly. Calibration and model uncertainties can exceed the statistical fit error.

### What drift does to the observation

An illustrative 100 Hz/s slope moves a signal 504 Hz across a 5.04 s FT4 waveform. In one 48 ms symbol the shift is 4.8 Hz, compared with 20.83 Hz tone spacing. A constant-frequency template over the whole frame can lose substantial correlation even if a short-symbol detector still responds. Over a 0.192 s four-symbol sync block, a linear chirp has phase error $\pi g(T/2)^2$ at the block edges relative to a midpoint tangent, about 2.90 radians for this example. Test drift correction before assuming stock decoder performance. A drifting signal also has to stay inside the analog and digital passbands throughout usable samples.

If a known path predicts the drift, track it with occasional radio retunes and continuous audio correction where the filter permits. Keep raw frequency history. For an unknown drift search $g$ with a step chosen from an acceptable phase error over the actual coherent interval. For example requiring edge phase error at most $\epsilon$ gives a half-step $|\Delta g|/2\le4\epsilon/(\pi L^2)$ for a centered coherent interval of length $L$. This bound concerns a linear chirp and a tangent at the midpoint. A noncoherent sum can use shorter intervals with a different loss budget. Confirm thresholds on recordings with realistic fading and interference.

The ideal Doppler time scale is a much weaker observable than RF carrier displacement. With illustrative fractional scale 25 ppm, FT4's 5.04 s duration changes by about 126 microseconds and its 20.8333 Hz tone spacing by about 0.00052 Hz. The effect is comparable to independent transmitter and audio clock errors, and a translator can combine the two path scales. Carrier translation can shift all tones by kilohertz without the same fractional scaling of the recovered audio. Do not infer geometric range rate from the audio carrier or infer absolute range from FT4 slot timing alone. A fitted DT includes sender clock, delay and decoder convention.

## Modeling a relayed signal

For a known uplink site and frequency history, compute uplink and downlink range rates separately and apply the [transponder mapping](observations.md#measurement-model). The transmitted tone spacing is affected by the time transformation on both legs. For a fixed ground uplink, the observed shift includes both legs with the relay's inversion sign. A sender who continuously precompensates to hold a fixed satellite-frame channel can remove much of the uplink Doppler. A sender retuning in steps adds discontinuities. A sender using a constant but unknown dial creates an offset and possible drift. Unknown behavior can imitate orbital errors.

For a single receiver and arbitrary unknown uplink frequency $F_U(t)$, the transponder mapping can absorb a candidate orbit's predicted downlink Doppler by choosing a different $F_U(t)$. The decoded message alone does not constrain that freedom. Fit competing hypotheses such as fixed ground dial, fixed satellite-frame channel and piecewise corrections, with explicit bounds supported by evidence. A successful fit with freely varying per-burst offsets may have almost no orbit information. Seek independent direct beacon measurements or simultaneous calibrated observations at another site. Preserve ambiguities when no source discriminates them.

## Other useful signals

* **CW beacon or carrier.** A stable known beacon gives a simple frequency track. Keyed CW has off periods and edges, and transmitter frequency can differ from nominal. Track multiple stable on-segments and preserve gaps. A narrow carrier gives little or ambiguous delay information. [Oda et al.](passive-evidence.md#amateur-equipment-and-an-existing-tle) used a real amateur CW beacon with a tracking antenna.
* **FT8.** The longer frame and narrow spacing can aid a weak stable signal, while drift and fading over a longer frame can be more damaging. Schedule a continuous interval long enough for the entire frame and settling. If the sender uses alternating slots, revisit the same parity of 15 s slots. Other senders may use the other parity.
* **WSPR.** The [WSPR protocol description by Taylor](https://wsjt.sourceforge.io/EME_Florence_2008.pdf) describes 162 continuous-phase four-tone symbols at about 1.46 baud and 110.6 s duration. It is suited to slowly varying propagation observations where such a signal actually exists. A LEO pass can be too short or too rapidly varying for its narrow tones and long integration. The mode's nominal two-minute timing cannot be transferred to FT4. WSPR activity on a terrestrial band does not imply a satellite relay.
* **Q65.** The [WSJT-X guide](https://wsjt.sourceforge.io/wsjtx-main_en.html) describes selectable sequence lengths and submodes for fading and weak signals. Q65 has 63 coded data symbols and 22 distributed synchronization symbols. Its 15, 30, 60, 120 and 300 s sequence choices and A–E spacing submodes produce very different bandwidth and observation durations. Choose the actual submode's symbol duration, spacing and synchronization pattern before searching. A decoder for FT4 cannot be substituted for Q65. Any availability or permitted relay use must be verified for the specific satellite.

For any mode, a stable direct beacon can be used alongside intermittent structured traffic by time-sharing the one radio. Each switch costs settling and potentially a whole frame. Absence of decodes is weak evidence if no transmission was expected, the signal left the filter, the antenna was obstructed or the decoder was not sensitive enough. Count covered opportunities and failures separately. Several decodes from one burst share noise, clock and association errors and are not independent observations.

## Implementation and source cautions

The source references above identify a WSJT-X revision. The source is GPLv3. Section 9 of the QEX paper describes conditions for implementations using the FT4 and FT8 names, including explicit exclusion of robotic or unattended QSOs. Review the license and protocol conditions before incorporating decoder code into Data Pump. Using the separately installed application for operator-assisted reception is one possible route. A native in-process detector is another, subject to compatibility and independent validation. The paper discusses restrictions on use of the FT4/FT8 names for nonconforming or unattended transmitting systems. Passive analysis still requires applicable terms and local rules to be checked.

A candidate test set should include the official sample WAVs, noise-only data, both spectral senses, weak and strong signals, overlapping signals, frequency ramps, interrupted audio, offsets beyond the filter and deliberate clock errors. Compare with the pinned WSJT-X decoder on identical inputs, recording its settings and decoding limits. Measure probability of detection and false alarms per searched time and frequency volume. Include missed opportunities and wrong associations. The [passive replay](passive-replay.md) tests orbit fitting with already extracted measurements. It does not qualify this audio detector or establish a live satellite link.
