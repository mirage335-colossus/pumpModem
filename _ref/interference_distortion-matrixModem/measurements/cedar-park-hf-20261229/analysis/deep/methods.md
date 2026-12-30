# AB3PI on 30 metres • receiver test methods

29 December 2026, Cedar Park, Texas. Times are UTC. This investigation used temporary offline test drivers linked to the development build. It left the project sources and the installed application unchanged.

## Separating the measurements

The IC-7100 used the same 10.131200 MHz USB-D dial and 48 ksample/s audio as in the earlier runs. The 16 occupied positions spanned approximately 10.132250–10.132719 MHz. Each run used the native compact 31.25 Hz grid, 20 looks per tone (640 ms), separate public ordinal zero, FEC channel 0 and the shared compression dictionary. The encoder checked that the lowercase string `ab3pi` was exactly one 10-bit word, 1004. A separate Morse AB3PI identification followed 350 ms of silence. TX and RX state were checked through CI-V. The radio's forward meter, RF control percentage and drive amplitude are different quantities. None measures radiated power. A steady reading of zero gives no lower bound on the actual RF leaving the antenna.

The experiment used separate public listeners. W7PUA is in Adair Village, Oregon. KK6PR is in Crooked River Ranch, Oregon. The first recording also included receivers in Amherst, New Hampshire and Uniontown, Pennsylvania. Each station's .be stream contains signed big-endian 16-bit USB audio and its .log supplies sample rate, receipt times, packet progress, gaps and reported ADC overload flags. Receipt timing is approximate. The first timestamps provide a search window. No PC audio, decoded bits or transmitted waveform entered an unknown-word search. No test sent local or remote recordings into a live transmit path.

Three tests answer different questions.

1. The native Matrix receiver used its coherent-symbol option and the normal quiet slot. An outer driver tried 13 half-hertz carrier centers from −3 to +3 Hz, four seconds of acquisition timing, one ordinal, public parameters and both interference settings. One successful carrier trial is sufficient for the recording. The trials on the same recording are correlated. A result applies to the given profile and window, with the original receiver thresholds. This is not an end-to-end qualification of automatic GUI discovery. Additional search trials require joint false-alarm checks.
2. The experimental search made a 1 ksample/s complex recording centered on 1,300 Hz audio. For each of the 16 possible tones and each of 13 offsets, cumulative complex sums give the matched energy of any 640 ms interval by subtraction. The native placement schedule indexes these shared results for all 1,024 words. Each interval is divided by the average over the 16 tones. Ratios saturate at five before centering and scaling with a variance floor. This limits the leverage of a bright event. The search uses 76 starts at 40 ms spacing across three seconds. The acceptance rule requires a top standardized score of at least 6.5, at least 3 on each alternating half and at least 1 unit over the best other word. The physical following interval must have no accepted next ordinal. These are empirical scores. A 6.5 score cannot be interpreted as a Gaussian significance or a certified false-alarm rate. The thresholds were chosen after inspecting the first run. The later radio runs used the frozen rule.
3. The matched SNR diagnostic has the transmitted PCM and chooses the best timing/frequency match over 256 and 1,024 ms coherent blocks. Reported SNR uses a 2.5 kHz reference. Fading, AGC, frequency drift, overload, model mismatch, and trying several alignments bias this proxy. We only quote SNR where separate evidence supports the signal. An unverified peak in noise is not a sensitivity measurement. A full waveform search over 1,024 words is also a diagnostic. Its top rank always exists, including in noise.

## Recorded background with simulated signals

Four 187 s pieces starting 201 s into the two Oregon recordings from the earlier full-power 163.84 s test and this session's first test form the background. The test extracts 1 kHz of analytic audio, normalizes each piece, concatenates it and chooses random starting positions. Noise is reused. Trials share background and measure repeatability under the stated conditions. The experiment assumes a flat noise density for conversion to the 2.5 kHz SNR convention. It does not measure the absolute noise density at either SDR.

The signal uses the compiled Matrix waveform, random arrival offsets, carrier errors uniformly within ±2 Hz and two independent native Gaussian fading processes with equal expected powers, 1 ms relative delay and 0.5 Hz full two-sigma Doppler spread. The logged target is nominal before the realized fade. The channel follows the [moderate midlatitude HF case in ITU-R F.1487](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf). One trial in four specifically sends 1004. The others sample the full 10-bit word space. The carrier-aided native comparison gets the nearest half-hertz center using the injected offset, with residual error up to 0.25 Hz. Its input is interpolated to 8 ksample/s. The experimental method searches all 13 offsets. Both receive the same signal and background during DATA. A separate next-ordinal background check follows each experimental success. The control uses the planned slot boundary with a ±1.5 s search. The on-air experimental decoder uses its detected boundary. No wrong completions or input gaps were counted as successes.

The comparisons use the same 24 inputs per SNR and duration. For example, at −35 dB and 327.68 s the new search captured 14 words missed by the carrier-aided native comparison and lost none of its six successes. At −37 dB it captured five more. The limited controls, reuse of background and fixed profile matter. Longer messages, autonomous streaming and field false alarms still require validation.

![Paired receiver results](sensitivity.png)

## Full simulated propagation

The native simulator operated at 2 mW (3.0103 dBm) with an assumed −134 dBm/Hz receiver noise density, close to the rural 10 MHz man-made noise estimate in [ITU-R P.372](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.372-17-202408-I!!PDF-E.pdf). Total net path loss L includes antenna effects. C/N₀ = 137.0103 − L in dB-Hz. Nominal SNR in 2,500 Hz = 103.0309 − L in dB. A 10 dB higher local noise density takes away 10 dB of path-loss allowance.

The tests use the experimental daily oscillator model, free-running baseband, IC-7100 shift, 10.1312 MHz shift, a 10.24 s arrival window with 3.17 s arrival, −5.75 s UTC clock error, zero requested design reserve and no Helper. The long-tone model uses 352 possible positions, 6.25 Hz spacing and 3,200 complex samples per second. The receiver processes a physical quiet interval of the same duration as DATA. Air time ends at the end of DATA. The simulated time to delivery is therefore about twice the tabulated DATA time. Each native result is one trial with fresh noise. Paths, elapsed time, exact options and outcomes are in simulations.txt and the run files. The --no-detector option suppresses the diagnostic trace. The receiver still makes the DATA and quiet decisions. The regular automatic planner without the experimental daily option made different choices. Do not assume these results describe default GUI operation.

## Longer statistical experiments

These deliberately omit sample-by-sample synthesis and physical completion to examine scaling outside the supported profile durations. They retain 128 native placements from the four-visit long-tone Matrix schedule and all 1,024 word candidates. Each hypothesis has a known calendar and placement timing. The model stretches the placement duration without representing the resulting waveform as a supported on-air setting. Each trial loses one random contiguous eighth of its placements and 3 dB of useful signal everywhere else. Complex Gaussian noise is integrated as a gamma power sum, with a shifted normal component for the signal. The noise mean is removed and the variance of the weighted sum sets the score scale. Integrated energy distributions approximate fractional counts and omit front-end nonlinearities, receiver outages, time reacquisition and time-varying spectral noise. A hit requires the right word to win and exceed 6.5. A noise-only run reaching threshold counts as a false detection.

The 640 ms variant uses 1.5625 Hz bins spaced four per 6.25 Hz tone interval, 12 time-of-day buckets and a compact spectral approximation to fading. The receiver matches energy to 24 possible phases of daily oscillator motion. A second version reuses each placement's phase scores to allow slow phase drift in either direction without recalculating spectra. It compares fixed phase against the union of fixed and ten drifting alternatives on the very same observations. Phase changes by a signed 0.735 to 1.153 cycles across a word in this stress model. This models one structured source of oscillator variation. It does not establish that real radios keep a predictable pattern for years.

The phase bank uses 24 × 128 × 1,024 single-precision scores, about 12 MiB. The final sums can be accumulated as placements close. A real implementation still needs synchronization, bounded rolling storage, live frequency projection, independent false-alarm qualification and a complete receiver test. A changing daily phase is only one possible failure mechanism. For fixed noise power and short coherence, the mean excess energy is proportional to time and the standard deviation of accumulated noise grows approximately as its square root. Thus a 5 dB loss can take about ten times as long to overcome. Sustained phase coherence would have a different scaling law.

## Added interference and interruption

An independent DATA-only test used different recordings (Pennsylvania and New Hampshire, this session and the earlier fourth transmission) and different random signal and path seeds. The 327.68 s signal used exactly the same fixed experimental acceptance rule. Every case had four variants. The baseline had only the two-path channel and recorded noise. A second removed a random contiguous 20% of the signal while retaining the noise. A third added one stationary carrier on a random tone position shifted by the actual carrier offset. The fourth added an ascending sweep traversing 500 Hz every five seconds. Both interferers used about −15 dB relative to 2.5 kHz equivalent background power, 20 dB stronger than a −35 dB signal.

A selective narrow-line filter measured eight-second, 50% overlapping windows. It compares a peak to a local spectral median, requires a 24-fold average excess and an eightfold excess in at least two-thirds of the windows. It removes the peak and four 0.125 Hz bins on either side via sine-window overlap-add. The test masked exactly nine bins in each stationary-carrier case and none in the clean, blackout or sweep cases. The latter cases therefore reuse the same unmodified input. A frequency-varying interferer or a legitimate persistent signal requires separate treatment. This test does not justify using this filter for hours-long held tones.

| Nominal SNR | Clean | 20% missing | Stationary | Sweep | Filtered stationary |
|---|---:|---:|---:|---:|---:|
| −33 dB | 16/16 | 16/16 | 0/16 | 16/16 | 16/16 |
| −35 dB | 16/16 | 11/16 | 0/16 | 12/16 | 15/16 |
| −37 dB | 3/16 | 0/16 | 0/16 | 2/16 | 3/16 |
| No DATA | 0/16 | 0/16 | 0/16 | 0/16 | 0/16 |

The cases above establish correct word decisions. Physical quiet completion was not tested in this separate interference table. There were no accepted wrong words. Numeric results are in interference.csv, challenge.csv and filtered.csv.

## Where the long-duration idea helps

Here the clock's daily phase drifts across the word. Both scorers see the same generated power samples. The drift bank includes the fixed phase case and ten additional drift rates. Results are correct word decisions above the experimental threshold. These trials use a known schedule and timing. They do not synthesize years of IQ or test message closure. The model charges a 3 dB efficiency penalty and one continuous blackout lasting one eighth of DATA.

| Net loss at 2 mW | DATA duration | Fixed daily phase | Additional drift rates |
|---|---:|---:|---:|
| 150 dB | 3.03 days | 0/24 | 1/24 |
| 150 dB | 12.14 days | 0/24 | 22/24 |
| 155 dB | 48.55 days | 0/24 | 8/24 |
| 155 dB | 121.36 days | 0/24 | 24/24 |
| 160 dB | 388.36 days | 0/24 | 7/24 |
| 160 dB | 1,213.63 days | 1/24 | 24/24 |
| 165 dB | 3,883.61 days | 0/24 | 1/24 |
| Noise only | 12.14 days | 0/48 | 0/48 |

No wrong words were accepted in this experiment. Six of the 24 trials at each level were the test callsign. The schedule is held fixed across each group. Results in drift.csv describe this model only. They are a reason to test the method in a full receiver, not operating recommendations. Real clocks, long-term ionospheric propagation and changing interference can violate the model.
