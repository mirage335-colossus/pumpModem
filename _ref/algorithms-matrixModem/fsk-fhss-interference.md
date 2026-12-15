# Matrix FHSS interference and optional noise cover

The baseline for sensitivity and RF coexistence is DATA alone, with Helper
and transmitted cover off. Compare any optional emission against that
baseline at the same useful delivery target. A cover signal can also be
injected into a diagnostic capture or local monitoring audio. Only cover
actually coupled into the communication channel consumes its link budget
and can interfere with another receiver. The current Matrix soft receiver
measurements use FHSS off. Its draft FHSS profile adds radio retunes, quiet
edges and a distinct hop calendar. A keyed change of FSK tone positions
within one fixed audio band is a separate behavior.
[Current native measurements](../../_appraisal/algorithms-matrixModem/block-reception/airtime-sensitivity.md) ·
[Draft hop timing](../../_appraisal/matrixModem-FSK.md#hop-edges-and-spectrum)

## Three outcomes with separate measurements

| Outcome | Question and measurement |
| --- | --- |
| Signal detectability or interception | Can the specified observer tell that an emission occurred or that it carried FSK activity? Measure a receiver operating characteristic, with received energy, bandwidth, listening interval, calibration and prior knowledge fixed. Extracting content or a schedule requires a separately stated endpoint. |
| Probability of interference | How often does Matrix cause a specified degradation to an incumbent receiver that has its own wanted signal? Declare the victim, its operating point, the event that counts as degradation, and the population of opportunities over which probability is estimated. |
| Perception of interference | Is the received or locally played sound recognizable or objectionable to a person? Record tone recognizability, annoyance and wanted speech intelligibility separately, at calibrated playback and background levels. |

Use intended-link correct delivery as a separate baseline in every
comparison. An observer may reliably identify an emission that causes no
failure at a particular victim receiver. A victim can be disrupted by
emission it cannot identify. An audio masker may make a tone harder to
recognize while degrading speech or raising the noise floor.
[Observer and receiver distinction](Sol-6.2/observer-and-interference.md#scope-and-definitions) ·
[Receiver degradation handbook](https://www.ntia.gov/files/ntia/publications/degradationhandbook_jsc-cr-06-072.pdf)

## Hopping spreads local exposure

Consider a linear receiver, equal propagation on all frequencies, and
`M` equal, disjoint hop allocations. The transmitter chooses each
allocation uniformly. The victim passes `m` complete allocations and
rejects all the others. The expected fraction of active dwell in its
passband is `q = m/M`. With independent hops, the chance of at least one
overlap in `H` dwell intervals is `1 − (1 − q)^H`. These describe input
overlap, including overlap too weak or brief to affect the wanted signal.
For a real filter use the average of its received energy response over
the actual hop and FSK tone frequencies. For non-independent schedules,
measure the run lengths and overlap probability on those schedules.

For illustration, one passed allocation out of 16 yields 6.25% mean
overlap. With 32 independent hops, as many as fit two 160 ms tones per hop
in the draft 64-tone example, the chance of at least one overlap is
**87.3%**. Rare dwell overlap can still mean frequent encounters over a
long message. In the draft 0.4 s hop, 0.32 s is flat, giving 80% flat
time. If a component also follows the two 20 ms half-cosine voltage
ramps, each ramp has a mean squared gain of 3/8. Its equivalent
full-power duration becomes 0.335 s per hop, or 83.75% duty. Actual
retune settling, guards, pulse shaping and filter ringing determine the
measured transient energy. These allocations are a mathematical example.

At equal average cover energy and common transmit gating, co-hopped
cover with uniform dwell and flat cover distributed over the whole
hop set give the same **mean** cover energy fraction `m/M` at the ideal
victim. The instantaneous effect differs. Co-hopped cover reaches the
passed allocations intermittently at the full cover power during a hit.
Whole-set cover reaches them on each active hop at a lower per-allocation
power. With one victim allocation out of 16, the instantaneous power
during a co-hopped hit is 16 times the whole-set contribution at equal
active cover power. An intermittent hit can break synchronization or
hold down gain into its recovery time. A moderate continuous floor can
instead reduce sensitivity on many successive words. Keep cover out of
specified silent intervals so retunes and physical quiet slots retain
their meaning. A whole-set RF span can exceed the per-transmission 2.8 kHz
budget even when each individual hop fits. Restrict whole-set cover to
eligible geometry or an offline diagnostic. Verify occupied bandwidth,
out-of-band attenuation and retune transients on the aggregate emitted
waveform, with the measurement bandwidth and averaging interval stated.
[Draft Matrix signal and closure rules](../../_appraisal/matrixModem-FSK.md) ·
[CEPT compatibility analysis, ECC Report 37, Annex 1](https://docdb.cept.org/download/300)

CEPT's receiver example has three regimes. Below the degradation
threshold even a co-channel overlap need not do harm. Intermediate
coupling can produce brief service outages on overlapping hops.
At high levels a wide front end may admit the entire hop span and
block continuously. Front-end clipping, desensitization, automatic gain
control and squelch recovery can depend on power outside the narrow HF
channel filter. In C-band digital television experiments, average gated
noise power alone predicted degradation only when the off-time was
shorter than the reciprocal receiver bandwidth. A 2025 Bluetooth
shielded-room study found increasing retransmissions with crowding
despite adaptive hopping. Another experimental study showed that a
victim's error distribution depended on relative carrier offset, received
power and modulation. These are physical counterexamples to assigning
interference probability from occupancy or average power alone. Their
numeric thresholds apply to their receivers and bands.
[NTIA gated-noise experiments](https://its.ntia.gov/publications/details?pub=2459) ·
[Yang, Shin and Kim, 2025](https://doi.org/10.3390/s25185893) ·
[Concurrent-signal receiver experiments](https://arxiv.org/abs/2304.00371)

## Keyed detection can have an advantage

Suppose an observer must sum energy over `M` equal-noise independent
allocations per hop, while the schedule-aware energy detector can sum
over just the active one. In white noise with known variance, for weak
signals and identical observation intervals, the same DATA energy shifts
both means by the same amount. The full-band sum has `sqrt(M)` times
the noise-only standard deviation. This toy model therefore gives a
`5 log10(M)` dB signal-power advantage at the same low-SNR deflection,
or **6.02 dB for 16 allocations**. It assumes known hop timing, a
simple fixed energy statistic on each side, and no uncertainty in
noise, channel or search. The matched decoder's success rate and this
observer's detection probability are separate. The whole-band observer
still receives the total emitted energy. Channelized energy, occupancy
clusters and hop timing can reduce the advantage. Jeon, Choi and Yoon
demonstrated parameter recovery in simulation from partial-band records.
Matrix thresholds remain to be measured.
[Idealized observer scaling](Sol-6.2/observer-and-interference.md#an-ideal-difference-in-observation-time-scaling) ·
[Channelized radiometer analysis](https://www.sciencedirect.com/science/article/abs/pii/S0165168405001192) ·
[Jeon, Choi and Yoon, 2025](https://doi.org/10.1109/IWSSIP66997.2025.11151877)

The [EME Focused first-tone calculation](../../_appraisal/algorithms-matrixModem/observer-screen/README.md#eme-focused-first-tone-detection)
addresses a different regime. At the 53.76 dB-Hz Console preset the
observer can detect the first emission within a fraction of one dwell.
Treating the whole hop bank as a Gaussian signal with independent samples
at the union bandwidth predicted earlier detection as channels were added.
With one occupied tone, the same flat onset and a common search-wide
false-alarm budget, the sufficient time for 90% detection rose from
0.655 ms to 0.875 ms for 75 channels. The much larger difference for
the transmitted schedule comes from the quiet edge and rising envelope.

Adding noise can make **DATA relative to an otherwise identical
cover-only emission** harder to recognize. That observer test answers a
different question from testing any emission against ambient noise. At
fixed total power and waveform time, an independent cover fraction `α`
reduces useful DATA energy by `1−α`; even a hypothetical perfect cover
subtraction cannot restore that power. At fixed DATA power, adding cover
instead increases the total incident energy and can increase the victim
interference risk. With 10% co-hopped cover across 2.2 kHz and a 160 ms
tone, the ideal tone remains **35.0 dB above the cover in a 6.25 Hz
matched bin**, and its power falls 0.46 dB at fixed total power. This
calculation concerns a radio projection in ideal flat noise. Tonal
perception uses an auditory frequency region and time integration that
differ from a 160 ms rectangular FFT bin. Physical PA headroom,
additional airtime or loss of intended-link sensitivity may increase
the effective cost of a cover setting.
[Cover power accounting](fsk-keyed-noise-cover.md#first-order-fixed-power-limit) ·
[Measured covered FHSS-off controls](../../_appraisal/algorithms-matrixModem/detector-ui/soft-cover-check.md)

## Compare representative interference outcomes

1. Start with DATA alone in the fixed band, then FHSS with cover off,
   FHSS with co-hopped cover, and FHSS with a burst-gated whole-set cover
   at the same cover fraction. Use the same payload and recovery deadline
   and count all repeats, guards, refusals and failed messages. Compare
   first at fixed total mean RF power and supported peak envelope, then
   at fixed total energy per correctly delivered payload. Fix the same
   episode for each paired comparison and retain independently sampled
   HF fades, device settings and wanted transmissions across episodes.
2. Measure a narrow digital or CW victim and a wider SSB voice receiver.
   Replay a known wanted signal, noise and interference at their
   calibrated input levels. Sweep co-channel, adjacent and blocking
   conditions. Record bit or message loss, false locks, quiet admissions,
   time without intelligible wanted voice, and recovery after bursts.
   Measure frames that succeed without Matrix and fail with it. Keep
   baseline, incremental loss and confidence bounds by receiver and
   coupling condition. A model of frequencies, geometry and activity
   would be needed to turn those curves into a population probability.
3. Use separate observer tests for any emission and DATA inside a
   continuing emission. Include wideband energy, channelized peaks and
   known cadence, with matched receiver noise and calibrated false
   alarms over an entire listening interval. Treat a public schedule
   as known. Report the power or energy difference at a predeclared
   detection probability, with duration and allowed search stated.
4. For the acoustic path, capture the actual speaker, room and
   microphone chain at matched positions and gains, including clipping,
   room echoes and listening distance. Verify that the intended modem
   delivers the same messages. Run randomized paired listening
   comparisons with separate tone-recognition, annoyance and wanted-speech
   scores. A matched sound-level comparison tests tonality at the same
   loudness. A matched DATA-drive comparison tests the consequence of
   adding noise to an existing speaker setting. Published listening
   experiments find tone annoyance depends on tonal frequency, audibility
   and overall level. A 2024 office field study found that masking
   reduced intelligible-speech distraction while increasing background
   level. The effect on Matrix tone perception remains unmeasured. In a
   dedicated monitoring output, evaluate local playback masking
   separately from acoustic or RF cover that the intended receiver receives.
   [Oliva et al., tonal listening experiment](https://doi.org/10.1016/j.buildenv.2017.07.017) ·
   [Bergefurt et al., 2024 office field study](https://doi.org/10.1016/j.apacoust.2023.109845)

At fixed airtime, lower transmit power reduces delivered interference
energy on a linear path. If lower power requires more repeats, compare
energy, airtime and victim impairment per delivered payload. Hopping
changes which services receive that energy and when. Optional cover is
supported as a diagnostic and a candidate audio treatment. A benefit to
another receiver requires a paired interference result for that receiver.
