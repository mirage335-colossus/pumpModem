

Matrix Modem is a new standalone modem, attempting to learn from the lessons of Fast Modem, Robust Modem (single carrier), and triple Robust Modem.

**Research status and precedence.** This preserves the original design brief and subsequent clarifications. The [FSK specification](matrixModem-FSK.md) is the current design contract where later requirements refine this brief. In particular, its [processing requirements](matrixModem-FSK.md#processing-limits) govern precision, GPU utilization and memory assignment; the original universal INT4 and near-100% Tensor Core premises below remain design history. The [receiver design review](../_ref/algorithms-matrixModem/fsk-reconciliation.md) retains the measured limitations of four-bit processing, narrow-band fading, codeword recovery, false presence and complete receiver service.

**Subsequent requirements, reconciled November 28, 2026.** FSK acquires its own timing and keyed block ordinal from DATA. Helper is optional frequency and phase assistance and may start before DATA. Preserve an independent DATA scoring path when using Helper. The specification now records [acquisition and Helper](matrixModem-FSK.md#independent-data-acquisition-and-helper-assistance), [component power and optional noise cover](matrixModem-FSK.md#transmit-power-helper-and-cover), [the actual detector display and replay](matrixModem-FSK.md#detector-display-and-native-prototype), and [realistic simulation](matrixModem-FSK.md#realistic-simulation-and-qualification).

Sensitivity with Helper and cover off has priority. The intended envelope includes 2–100 mW through 150 dB or greater loss under spread, including theoretical 2 mW/180 dB cases and hours to multiple days of transmission. Choose configurations using the actual noise, channel, reliability and computational bounds. The original absolute INT4 premises below are retained as design history. Subsequent evidence requires qualified numerical precision that preserves sensitivity and complete receiver service, including higher precision where necessary. [Current priorities](matrixModem-FSK.md#operating-priorities-and-weak-links) · [Precision and receiver requirements](matrixModem-FSK.md#processing-limits)

**Helper-off power control, November 29, 2026.** Set active FSK and integrated transmitted noise independently in W, mW or dBm. Derive the component amplitudes and show the radio PEP and calibrated drive required by the composite waveform. The Helper-off readout applies with cover on or off. [Power specification](matrixModem-FSK.md#peak-envelope-power-with-helper-off) · [Native controls and evidence](algorithms-matrixModem/detector-ui/README.md#helper-off-pep-estimate)

**CPU/GPU assignment and memory bandwidth, November 29, 2026.** Divide work with input reuse, transfers, shared-memory contention and bounded workspace included in the complete receiver cost. Reuse valid immutable data and reduce redundant transfers, allowing alignment, padding or staging where their complete cost is better. Disjoint scoring portions can still share most input rows. Show assignment timings, CPU/GPU utilization and logical byte counts with their measurement boundaries. The Blackwell and Radeon measurements establish different benefits and do not establish DRAM bandwidth saturation or a universally optimal partition. [Assignment requirements](matrixModem-FSK.md#memory-locality-and-assignment-boundaries) · [Processing telemetry](matrixModem-FSK.md#assignment-timings-and-utilization) · [Measured bandwidth findings](algorithms-matrixModem/detector-ui/README.md#bandwidth-and-mapped-memory)

As a standalone modem, Matrix Modem should be clearly seprated in the code, and development of Matrix Modem should not change the code of othe other modems.

- Fast Modem is excellent, achieving very near the Shannon limit of bitrate throughput under such extraordinarily challenging conditions as acoustic echo in a large room over physical speakers and microphone. However, Fast Modem does not seem likely to communicate at such low transmit power the carrier would be much less than the noise floor of the bandwidth which GPS DO cannot narrow - although impressive, Fast Modem was not designed as a weak-signal modem.

- Robust Modem (single carrier) is an older implementation in the history of the repository, since removed from active code. A tone was patterned with cryptographically random phase and amplitude shifts, historical search was used to detect the effect on the noise floor. The usable signal-to-noise ratio achievable was impressive, however, the computational ceiling was uncomfortably close for practical use cases, and usability under deleterious (eg. ionospheric) conditions seemed doubtful.

- The triple Robust Modem was an attempt to improve both the computational ceiling and tolerance for deleterious (eg. ionospheric) conditions, through joint detection between multiple carriers, but although simulations do show communications through moderate deleterious conditions is technically possible, the development process was prohibitively difficult, the transmit time required for the combination of reasonably high path loss and deleterious conditions seems much longer duration than necessary, also nearly prohibitive, and the computation is neither as efficient nor as GPU-compatible as hoped.


The goal of Matrix Modem is a vastly more straightforward implementation, much better GPU compatibility, and tolerance for deleterious (eg. ionospheric conditions). 




The expected trouble with this project is just getting some algorithm that can mostly use the multi-petaflop Tensor Core GPU hardware, which previous development efforts have been unable to use 1% of.

This use case is not concerned with computational or compute power efficiency, rather it is well worth all available computational inefficiency to achieve high utilization of the multi-petaflop matrix arithmetic hardware towards achieving a higher computational ceiling to receive difficult signals with limited received coherence, time, energy, etc.

Previous attempts to receive waveforms using GPU acceleration were abysmal. Not only did these not make good use of matrix hardware, but also other operations were only able to use 1/32 worth of a warp, etc.

In the end, a 32core CPU was able to outperform, at about a dozen TFLOPS, the theoretical maximum capability of a mere few TFLOPS, that a RTX PRO 6000 high-end GPU could do for the arithmetic needed.


INT4 arithmetic precision will suffice.


Prefer design choices, reasonable compromises, tradeoffs, etc, to begin with, to make excellent use of the matrix multiplication hardware.


Computational ceiling mostly due to poor utilization has been the bottleneck of previous implementations.

Worse, slow simulation time has drastically slowed down development.

Both transmitter and receiver must be designed to maximize computational ceiling and maximize simulation speed.


- Based on a Tensor Core compatible matrix multiplication operation with a hypothesis and a null hpothesis (eg. where a correlation is expected, vs where a correlation is not expected).


- Spectrum is quiet except for intended signal, so after baseband (eg. audio) is filtered and direct downconverted, all subsequent processing (including the narrowed and filtered baseband itself) will be INT4, etc, precision (depending on hardware support).

- Higher-precision (eg. FP4, INT8, INT16, FP16, FP32) will NOT be used by the software, as it is preferable to emulate lower precision and keep the code lean to ensure easy development for lower precision arithmetic hardware.

- GPU Compatibility
  - RTX 4090 Laptop
  - RTX 4090
  - RTX 4060 Ti 16GB
  - RTX 5090
  - RTX PRO 6000
  - Radeon Graphics iGPU from AMD Ryzen 5 PRO 5650U
  - Intel Iris Xe Graphics iGPU from Intel i9-13900H and similar era Intel UHD Graphics
  - Newer iGPUs

- Full utilization (near 100% busy, 0% idle) of the 'Tensor Core' GPU hardware, especially for the RTX 4090, RTX 5090, RTX PRO 6000, is a high priority.

- C++ for the application, number crunching, etc.

- Overlapping thread scheduler, with more software threads than hardware threads, parallel processing to prepare next batches of parallel processing while previous batches of parallel processing are ongoing.


- Computational ceiling must be maximized.

- Processing should be split up into parallel operations at a very early opportunity.

- Transmit time needed, transmit energy needed, and SNR after path loss, should all be minimized.



- Low-Probability-of-Intercept, which can also help with Low-Perception-of-Interference, is desirable, but maximizing this is not necessary.

- Observer/receiver time should be determined experimentally from the relative likelihood of transmitted paterns recognizable without the encryption key as not background noise (eg. amplitude rise in the noise floor), occurring in a random noise background, at the receiver side (after any path loss, deleterious conditions, etc). The concern is not for whether the transmitter is observable by a close neighbor, but whether it will be noticeable (eg. as perceived interference) at the receiver location and beyond.



- No bidirectional communication or specified length packet processing. Data Pump reassembles bits that were divided in transist (eg. by a modem), without exact bits from other computers meaningfully processed except displaying messages with strictly limited character sets or saving files. This is to prevent the automatic spread of malware, and such safe transfer of data between computers is the primary purpose of Data Pump software.

- Very slow communications also does not practically afford the time for follow up to request  reconfiguration of the transmitter, so the configuration will be well chosen with sufficient margin for a purpose and not changed until communications are completed.

- It is accepted that key reuse can occur in the case of multiple operators transmitting simultaneously. Bidirectional communication or planning, etc, to coordinate safe absolute prevention of key reuse is prohibitively impractical due to more than days of transmit time in important cases, and the more than minimal processing required for such a protocol would be unsafe for Data Pump software to provide given the primary purpose is integrity, and next after that availability, more so than non-catastrophic confidentiality. Operator discipline is expected to reasonably manage this risk. Occasional leaking of some information about short messages is not expected catastrophic. Operators are expected to use short messages to coordinate not to simultaneously transmit large files. Key reuse should not otherwise occur.



- Encryption will always be used, either with the published (part of the software) amateur zeroed key, or with the loaded encryption keyfile, per the user's choice.

- System clock may be used to generate encryption keystreams.

- AES-256 will be used to generate schedules for what transmitter alphabet is meaningful, etc, FHSS hop schedules, etc.

- An AES-256 + Serpent cascade must be used for the confidentiality encryption, and must be provided with 512bits of entropy, preferably originating from such an independent source of randomness as separate audio transmission.

- Keystreams may use the system clock, a non-transmitted CTR, etc. Encryption must NOT add additional bits to the transmission.



- Keystreams keys should differ by shift frequency rounded to the nearest manually configured multiple of 10Hz, but should not differ by FHSS hop frequency. This is for possible use to filter interference as wrong-key admission.



- Keyfile format, generation, etc, should be shared with the other modems.



- To maximize computational ceiling and maximize sensitivity, FSK tones should have straightforward tolerance to such deleterious conditions as doppler/delay spread, such as using one keyed phase assignment per tone without additional data-dependent phase or amplitude modulation, frequency positions more widely spaced than most typical doppler spread, tones longer duration than most typical delay spread, etc.

- Prefer tolerance for deleterious conditions somewhat worse than 50% failure rate, configuration options should preferably amount to a tolerance of a category of typical conditions, not a threshold set at 50% failure rate, but not necessarily tolerant of an entirely different category of conditions.

- Deleterious conditions tolerance should be configurable, maybe default to something similar to 6.25Hz FSK spacing and 6.25 tones/s FSK tone rate (160ms per tone).



- Helper Carrier is, for this modem, a separate system. The two pilot tones may provide frequency and phase assistance, with similar benefit to GPS DO. Helper may be transmitted before DATA to develop that assistance. The FSK receiver must acquire timing from DATA independently, including with Helper off. A qualified frequency-scale correction may assist baseband stretching/squeezing while preserving independent DATA alignment and scoring. Helper detection alone cannot establish DATA presence, a slot boundary or block ordinal. [Current Helper contract](matrixModem-FSK.md#independent-data-acquisition-and-helper-assistance)



- Total bandwidth should be configurable. A 2.2kHz (450Hz-2650Hz) bandwidth may be preferable, but such a limit is not subject to the 26dB attenuation of the 2.8kHz limit, rather this configurable total bandwidth has more to do with avoiding failure due to typical SSB transceiver built-in frequency filters. 

- The project targets up to 2.8 kHz and requests 26 dB out-of-band attenuation relative to mean in-band power. Treat the 26 dB figure as an engineering target with a specified measurement bandwidth, transmit filter and averaging interval. US Part 97 sets a 2.8 kHz authorized bandwidth for specified emissions on applicable bands. Spectrum containment alone does not qualify the private-key, hopping or one-way profiles for amateur operation. [47 CFR §97.307](https://www.ecfr.gov/current/title-47/section-97.307) · [operating assumptions](../_ref/algorithms-matrixModem/fsk-reconciliation.md#operating-assumptions)



- Data Pump is not yet deployed in the field. Improved implementations should replace existing implementations outright, functionality that will not be used with the newest implementation should be removed.



- HF communications at low transmit power (2mW-100mW), high path loss (>150dB), and typical deleterious (eg. ionospheric) conditions, is an important use case.

- Sub-9kHz may also be an interesting use case, due to not only possible usefulness, but also many of the issues of HF in the very different conditions of lower frequency, less but not completely non-deleterious (eg. ionospheric) conditions, practically limited transmit power. For sub-9kHz, it is suggested to possibly use 25mHz Total Bandwidth, 5mHz FSK Spacing, 0.25mHz FSK Rate , at 2 mW transmitter power (which already includes losses from a 10kW amplifier into an antenna), the usual −164 dBm/Hz thermal noise floor, and 190dB equivalent path loss (this path loss already includes the noise floor being quite higher than usual thermal noise).




- There are some other interesting use cases, but what transmitter power, path loss, deleteritious conditions, are or should be made useful, is much less definitive, and the HF case remains the best example of the combined challenges (eg. transmit power, path loss, deleterious conditions) worse than what any other desirable communications will need to achieve.
  - Sub-9kHz 200ft Antenna
  - Groundwave 1MHz
  - Groundwave 30MHz
  - Skywave 1-30MHz
  - Earth-Moon-Earth



- Some of these configuration options may be relevant, as may be others.

  - FHSS (temporary shift-frequency stays, each potentially containing several FSK tones)

  - Wrong Key Admission Filtering

  - Keyfile
  - Encryption key entry

  - Baseband Oscillator
  - Shift Oscillator
  - Doppler/delay spread
  - Frequency Selective Amplitude Modulation

  - Helper Carrier Power
  - Helper Carrier Ratio Limit
  - Helper Carrier Callsign

  - Transmit noise

  - Simulation
  - Transmit Power
  - Path loss

  - Simulation Deleterious Conditions Difficulty x(eg. 0.1, 0.2, 0.5, 1, 2, 5, 10)

  - Clock sync, Region, Offset, Audio error
  - Oscillator and Spread Search Margin x(eg. 1x, 3x)

  - SNR Path Loss Margin (eg. 3dB, 6dB, 10dB, 13dB, 16dB, 20dB)

  - Shift
  - Doppler

  - FSK spacing (eg. 6.25Hz, 31.25Hz)
  - FSK tone rate (eg. 6.25 tones/s, 31.25 tones/s)

  - Total bandwidth (eg. 2.2kHz)

  - Audio device
  - Live/Duplex


FSK spacing and tone rate should follow the doppler/delay spread requirements. Spacing is the frequency gap between adjacent allowed positions; tone duration is 1/tone rate during the flat interval. A cell lasts 1/spacing seconds, and a tone lasts one or more whole cells. The spacing index `j` is derived from the selected spacing, not a separate setting; the tone rate can be slowed while keeping spacing fixed.





- Please estimate theoretical limits, contemplate whether other approaches, etc, have been fundamentally ruled out, etc, before attempting an experimental implemenation.

- Please regularly make good use of the findings already presented at _ref/ .

- Please regularly continue, cross-check, and reconcile, implementation findings, more research, etc.








All new code, test documentation, etc, for these experiments should be contained under the directory _appraisal/algorithms-matrixModem/ .

All new such research documentation, etc, should be contained under the directory _ref/algorithms-matrixModem/ .

For the development and simulation work discussed on November 28, 2026, prefer RunPod to Linode and use cloud resources when they materially shorten the bounded native experiments. The latest allowance in this discussion was up to 8 hours at up to $20/hour. RunPod GPU with 32 CPUs and Linode 256-CPU instances were available options. Keep transfers to a few minutes where practical and build/cache larger reusable dependencies on inexpensive RunPod persistent storage. This records the scoped experiment authorization and provider preference. Use the current hardware-selection, measured-workload and material-lifecycle contracts for any deployment. [Experiment compute guidance](algorithms-matrixModem/block-reception/README.md#experiment-compute) · [GPU selection](../docs/triad-performance.md#gpu-selection-for-accelerated-development)






