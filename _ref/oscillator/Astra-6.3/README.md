# Oscillator slew and the usable length of a modem history

**Research synthesis · 12 December 2026 · Matrix Modem and related searches**

**Recommendation.** Keep the present Matrix Indoor HVAC values as the comparison for already warm, continuously operating equipment in a sheltered room. Do not reduce them on the strength of quiet bench measurements. For a free-running **±200 ppm pair**, use **13.33 ppb/s** as the indoor comparison if only uncertainty in initial tuning has grown. Test **26.67 ppb/s** alongside it to represent the existing percentage rule carried to that wider offset. Neither value is a measured percentile. For two individually ±200 ppm endpoints the static problem grows again. A receiver may be unable to capture the offset at all. [Worked choices below](#what-200-ppm-changes).

The best-supported change to the **model under study** is to separate static range, continuous frequency movement, unresolved phase fluctuations and state transitions. Give the continuous component an explicit measurement bandwidth. For GPS-disciplined equipment require evidence about the output, correction loop and lock history **before** using a tight locked preset. For a CB transmitter feeding an ATS receiver, budget the two paths individually. The available studies do not establish that those paths have the same time response.

This review found extensive real measurements, including large PC and on-air samples, controlled transient tests and public time series. The large samples usually measure static error or successfully decoded signals. The measurements that actually resolve a rapid excursion tend to cover a small number of devices. I found no representative joint distribution of peak motion by the named hardware, interval, environment and operating state. A universal worst-case rate for these labels would imply more knowledge than the evidence supports.

## Reading guide

| Question | Evidence and analysis |
|---|---|
| What makes crystals bend, lag, step or retrace? | [Quartz, oscillator electronics and compensation](quartz.md) · foundational measurements through 2025–26 work on history-aware prediction, activity dips and heater feedback |
| What reaches a device in a room, car, sun, shade or a draft? | [Environmental exposures](exposures.md) · storage and operating temperatures, fan cycling, cloud cover, local electronics, humidity and condensation |
| Which clock does an application actually receive? | [Free-running PCs and audio](free-running.md) · hardware timebases, OS steering, loopbacks, USB, resampling and mobile devices |
| What is known for particular SSB radios? | [CB, ATS Mini V4/V4B and IC-7100](radios.md) · regulatory tables, schematics, revisions, fan and transmit observations |
| How do GPSDOs differ in real service? | [XO, TCXO and OCXO discipline](disciplined.md) · controller design, reference outputs, measurement gates, cold starts, holdover and relock |
| How could the receiver use these observations? | [From observations to historical search](history.md) · metrology, interval feasibility, existing native geometry, repeat comparisons, gap prediction and possible refinements |
| Which calculations were actually run? | [Appraisal and reproduction](../../../_appraisal/oscillator/Astra-6.3/README.md) · source hashes, public-data reanalysis, theoretical checks and a C++ geometry study · [prospective measurement design](../../../_appraisal/oscillator/Astra-6.3/protocol.md) |

## What varies and why it matters

A static ±A constrains distance from nominal. A continuous slew S constrains the change in frequency between **any** two instants. An instrument observing average frequencies over a gate g separated by a lag h sees a finite change divided by h. The modem has its own interval for accumulating coherent phase, a word duration and potentially a longer reuse lag. Those five times need not agree. Rates below are fractional-frequency changes in parts per billion per second, abbreviated ppb/s. One ppm is 1,000 ppb. At 30 MHz, 1 ppb/s means 0.03 Hz/s. At a 1,550 Hz audio tone it means 0.00000155 Hz/s.

A 600 Hz movement over fifteen minutes and a 600 Hz retune in one update can look identical in a sparse log. Even a frequency curve that returns exactly to its starting point can destroy coherence in the middle. Observations over seconds, minutes, hours and a full environmental cycle answer different questions. Record duration and repetition count also change the largest value likely to be observed.

For endpoints sharing neither timebase nor enclosure, first-order signed error is the transmitter error minus the receiver error. The sum of two individual magnitudes is a conservative bound if their signs can oppose. It does not require statistical independence. Co-located, correlated units can partly cancel, and opposite thermal responses can reinforce. A single-end maximum is not necessarily a lower bound for a two-end observation. Neither doubling a sample percentile nor multiplying it by √2 gives guaranteed pair coverage. Keep actual simultaneous pair records wherever available.

### Findings that change the decision

* **PC clocks and converter clocks.** [Wouters and Warrington, Fig. 1](https://metrology.asn.au/wp-content/uploads/2025/10/The-Australian-Metrologist-issue-44-2010.pdf#page=7) found about 15% worse than 100 ppm in roughly 200 PCs. [Najafi and Wei](https://www.usenix.org/system/files/nsdi22-paper-najafi_1.pdf) removed apparent multi-ppm second-scale spikes by improving event timing. Both findings can be true. The first describes offset spread and the second a measurement artifact. [Mobile audio tests](free-running.md) show both large effective rate errors and small time-varying skews after warming. A system timer cannot substitute for an audio capture measurement.
* **A CB and an ATS are different ends.** [Timco's Bearcat table, p. 22](https://www.billswebspace.com/Uniden%20Bearcat%20980%20Test%20Report.pdf#page=22) gives a −0.676 ppm/K secant between two settled chamber points. It publishes only the worst of four reads at each temperature. A warm-up story about another set implies 18–25 ppb/s on its own display, with weak metrology. [ATS reports](radios.md) identify calibration, hand proximity and tuning changes as confounds, principally on earlier boards. A measured V4 frequency trajectory is still missing. Do not assign the Bearcat coefficient to the ATS.
* **A good amateur reference still experiences operating events.** The [IC-7100 bench report](https://www.dx.nl/?p=1200) describes about 30 Hz change at 430 MHz in five minutes beginning about five minutes into warm-up, a 0.23 ppb/s secant for one receive path. It misses the earliest start. [An IC-9700 duplex experiment, Table 21](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf#page=45) gives roughly +0.97 and −1.13 ppb/s over separate 15 s intervals. The reference, band and operating conditions differ. That result challenges broad transfer to the amateur-radio class and does not replace the IC-7100 result.
* **Controller settings can dominate the crystal label.** [Beasley et al., Table 3](https://ietresearch.onlinelibrary.wiley.com/doi/10.1049/rsn2.12475) recorded maximum one-second relative offsets of 1.364 and 0.042 ppb for an oven-based pair at 100 and 1,000 s loop settings over 36 h. One is well outside the existing ±0.1 ppb range. Another [NIST chamber test](https://tsapps.nist.gov/publication/get_pdf.cfm?pub_id=936216) found conspicuous PPS movement on one OCXO model while several other devices appeared insensitive in that test. PPS timing does not uniquely identify the RF output.
* **The observation interval can reverse a judgment.** In our [reanalysis of an LBE-1420 versus Mini](../../../_appraisal/oscillator/Astra-6.3/README.md#relative-phase), the largest apparent rate fell from 0.400 to 0.0179 ppb/s when adjacent gates increased from 1 to 10 s. With 1 s gates spaced 10 s apart it was 0.0416. At 50 ms even the same-clock control peaked near 0.60 ppb/s. One cannot select a gate after the fact simply because it makes a limit pass. The omitted phase must still be affordable at the relevant frequencies and integration lengths.
* **Fast changes need not be the most damaging.** For that same pair, the worst ideal sampled ten-second coherent loss without correction was about 0.024 dB scaled to 30 MHz, despite many large one-second differences. At 430 MHz the ten-second result was 6.10 dB. These are calculated phase losses for hypothetical scaling, independent of a radio's own oscillator and a modem's compensating search. Bigger slew and bigger loss are not interchangeable.

## Current numbers and how to use them

The [Matrix guide](../../../docs/matrix-modem.md#carrier-slew-without-a-prescribed-shape), [registered presets](../../../src/tuning_presets.cpp) and [planner](../../../src/matrix/link_plan.cpp) use the following **pairwise** declarations. This conversion makes the implied rates comparable. It does not validate them. The last column omits baseband and IF contributions.

| Preset | ±A (ppm) | Steady (ppb/s) | Indoor HVAC / Auto (ppb/s) | Rapid (ppb/s) | Auto, RF only at 30 MHz (Hz/s) |
|---|---:|---:|---:|---:|---:|
| Free-running | 100 | 3.333 | 13.333 | 66.667 | 0.400 |
| CB SSB / ATS Mini V4 | 40 | 2.667 | 13.333 | 26.667 | 0.400 |
| IC-7100 | 1 | 0.333 | 1.000 | 8.333 | 0.030 |
| Locked GPSDO XO | 0.0001 | 0.00667 | 0.100 | 0.400 | 0.0030 |
| Locked GPSDO TCXO | 0.0001 | 0.00333 | 0.050 | 0.200 | 0.0015 |
| Locked GPSDO OCXO | 0.0001 | 0.00167 | 0.010 | 0.050 | 0.0003 |

The rate is a local limit used throughout the modeled interval. For example, a five-minute percentage does not allow an arbitrary movement of that size within the first second. With an independent amplitude constraint a constant maximum rate can persist for at most 2A/S from one edge to the opposite edge. The locked TCXO Auto combination reaches that span in **4 s**. Multiplying 0.05 ppb/s by 300 s and claiming a 15 ppb excursion would discard the offset constraint. Conversely the offset cap alone cannot rule out repeated jumps within it.

| Situation | Suggested engineering use pending better data | What would invalidate that use |
|---|---|---|
| Warm free-running PC or audio path | Begin with 13.33 as an indoor comparison. Include 3.33 on verified settled segments and 66.67 for startup, load and cooling challenges. Establish each path's offset first. | Resampling steps, buffer corrections, rapid board heating, or an unverified assumption that the ADC follows OS time. |
| Sheltered CB to ATS | Keep 13.33 for comparison only. Stress 26.67 and the steeper conditional cases below. Qualify the receiver using fixed known RF and independently measured audio. | V4 revision changes, tuning steps, separate BFO movement, warm-up or a steeper actual crystal curve. A numerical ATS-specific prescription is unsupported. |
| Warm IC-7100 receive | Compare 1 with 0.333 in stable receive. Use 8.33 as a stress on transmit transitions and cold starts, alongside separate step cases. | The small observed rate averages five minutes. The peak at power-on, after key-up or at fan change is unknown. |
| Hobbyist GPSDO XO | Use the 0.1 indoor case only when the pair demonstrably meets its locked offset and phase contract. Otherwise use measured correction intervals, thresholds and free-running behavior between updates. | A coarse synthesizer deadband can make even the offset contract implausible. A valid GPS fix is insufficient. |
| GPSDO TCXO | For the observed pair, test a 30 s slow component against 0.00333 and 0.05, retaining the **entire** short residual phase. Also challenge 1 s observations with at least the measured 0.40 ppb/s scale and 0.383 ppb offset. | The one-hour trace is a minimum challenge, not a safety factor or a guarantee. Its short-gate offsets also exceed the present range. Increasing slew alone cannot fix this. |
| GPSDO OCXO | Compare 0.01 for a settled, verified long-loop output and 0.05 under thermal forcing. Include both factory and tuned loops, plus independent phase-correction events. | A short-loop outlier, oven warm-up, holdover, a fan or a relock can invalidate the locked range before any slew test. |

These choices define comparison cases, **not changes to application defaults**. GPSDO classes should be assigned by the disciplined output actually used. A loose capture, a raw receiver pulse or an unlocked oscillator needs its own range. When credible bounds do not fit, report the missing coverage. Shorter coherent sections, an alternative waveform or separate reacquisition may be required. An admitted narrow geometry is not evidence for physically narrower motion.

## What ±200 ppm changes

There are two common interpretations. All arithmetic first uses the linear offset convention in Matrix. The two rightmost columns deliberately continue the **percentage heuristic**, scaling 4% or 20% of A over 300 s. They are sensitivity cases.

| Meaning | Pair ±A | Static at 30 MHz | Relative sample slip at 48 kHz | Indoor ppb/s (Hz/s at 30 MHz) | Rapid ppb/s (Hz/s at 30 MHz) |
|---|---:|---:|---:|---:|---:|
| Current free-running preset | 100 ppm | 3 kHz | 4.8 samples/s | 13.33 (0.4) | 66.67 (2) |
| ±200 ppm describes the pair | 200 ppm | 6 kHz | 9.6 samples/s | 26.67 (0.8) | 133.33 (4) |
| ±200 ppm describes each end | 400 ppm | 12 kHz | 19.2 samples/s | 53.33 (1.6) | 266.67 (8) |

At a 1,550 Hz tone the last two static errors are only 0.31 and 0.62 Hz. Yet over 300 s those same sample errors accumulate to 60 and 120 ms. Correcting a single audio frequency cannot repair that time warp. A 6 or 12 kHz shift would already lie beyond the ±4 kHz complex Nyquist interval of an 8 kHz centered capture, before any allowance for signal bandwidth. The current 100 ppm preset is unchanged. The explicit combined rate override does not set ±200 ppm.

For an exact receiver-clock ratio with endpoint errors a and b use (1+a)/(1+b)−1. Opposing ±200 ppm gives an upper 400.080016 ppm. The derivative is a′/(1+b)−(1+a)b′/(1+b)². Use a consistent time coordinate and outward rounding when a hard limit matters. The tiny difference from 400 ppm matters much less here than confusing a per-device limit with a pair limit.

If the wider specification represents unknown initial calibration only, there is **no physical reason to double the rate**. If it describes a more thermally sensitive population, determine the local slope and actual heat history. Compare the fixed-rate and proportionally scaled cases above until that distinction is resolved. The [native geometry experiment](../../../_appraisal/oscillator/Astra-6.3/geometry.md) isolates rate at a fixed ±1,200 Hz radius. It does not admit a ±6 kHz or ±12 kHz static search.

## From a room to an adverse transient

For a local effective slope B in ppb/K and a temperature change v in K/min at the corresponding physical node, a quasi-static contribution is Bv/60 ppb/s per endpoint. For equal magnitudes moving in opposition the pair has 2Bv/60. Here is a **conditional stress map**, not a distribution of consumer devices. The columns are sensitivity examples. The 430 and 676 columns approximate the magnitudes of the Pentium and Bearcat secants with their respective sensors. The other two are round sensitivity tests. Each assumes the local slope stays constant across the interval and ignores dynamic stress, compensation and range clipping.

| Effective ramp magnitude per end | 100 ppb/K | 430 ppb/K | 676 ppb/K | 1,000 ppb/K |
|---|---:|---:|---:|---:|
| 0.04 K/min | 0.13 | 0.57 | 0.90 | 1.33 |
| 0.5 K/min | 1.67 | 7.17 | 11.27 | 16.67 |
| 1.0 K/min | 3.33 | 14.33 | 22.53 | 33.33 |
| 1.6 K/min | 5.33 | 22.93 | 36.05 | 53.33 |
| 4.4 K/min | 14.67 | 63.07 | 99.15 | 146.67 |
| 10 K/min | 33.33 | 143.33 | 225.33 | 333.33 |

[Calculations and assumptions](../../../_appraisal/oscillator/Astra-6.3/bounds.txt). Half the table applies if only one end moves. Two Bearcat-like paths would exhaust 13.33 ppb/s near 0.59 K/min per end and 26.67 near 1.18 K/min. One moving end needs twice these ramps. The test measured offsets after chamber settling, so these inversions are **questions for a dynamic test**. They cannot set an ATS limit.

Three observations guide the choice of challenge conditions.

1. **Local temperature can outrun the room.** In the [Elsts et al. board records](../../../_appraisal/oscillator/Astra-6.3/README.md#board-temperature) the indoor 95th percentile of one-minute absolute changes was about 0.03–0.04 °C/min. Outdoors the corresponding levels were 0.87–1.03, with one-minute cooling up to 4.4 and five-minute cooling up to 1.6 °C/min. The slot scale is inferred. Those are board sensors in particular installations. They inform possible forcing, without transferring their readings unchanged to an unrelated resonator.
2. **The fastest event can be local.** A burst of transmitter heat, a processor changing power or a fan switching changes conduction and convection even when room air is steady. The largest instantaneous thermal gradient may occur as heating starts or stops. A package attenuates short forcing differently from a sustained ramp. Shade affects radiation immediately, while an already hot surface keeps exchanging heat. Parked, driving and just cooled are separate conditions. See [vehicle, room and fan evidence](exposures.md).
3. **Some failure modes have no finite continuous rate.** A compensation word change, tuning jump, lost sample, cycle slip, relock or loss of oscillation can defeat any continuously bounded model. Moisture ingress can also alter electrical behavior on a different timescale. Treat noncondensing humidity, dew-point crossing and malfunction separately. A power-cycle retrace is conditional on the preceding state. A single worst-case number should cover only a defined, functioning, continuous operating envelope.

## Reconciling field evidence and earlier research

The [Sol review](../Sol-6.2/README.md) and [Fable review](../Fable-5.2/README.md) are useful prior investigations. Their shared articles and captures count once. This study independently checked key primary tables and reproduced the one-hour pair statistics with different code. It adds the same-clock comparison, varying lag at fixed gate, ideal coherence on measured phase, reanalysis of board temperature histories, uncertainty tests and the native geometry comparison.

The [prior WSPR census](../../../_appraisal/oscillator/Fable-5.2/wspr-drift/README.md) is especially valuable for scale. Its [14 MHz tables](../../../_appraisal/oscillator/Fable-5.2/wspr-drift/results/summary.md) cover four sampled weeks, about 1.44 million transmissions heard by at least five receivers and 3.64 million receive intervals with at least five transmitters. Median reported drift magnitude reached one unit in 9.33% and 1.18% respectively. One fitted unit means about 0.641 ppb/s at 14.0971 MHz over 110.592 s under the reviewed decoder convention. The earlier analysis uses 0.481 ppb/s as the approximate first reporting threshold given fit rounding and truncation. Decoder families differ. Drift fitting is restricted, some passes report zero, propagation contributes and failed decodes are generally absent. A low observed fraction cannot justify dropping hard cases that the decoder never reported. The asymmetry supports testing transmitter heat and receiver quiet operation separately.

An earlier summary of the one-laptop RTC versus raw system-counter record quoted absolute maxima of 52.06 ppb/s over 60 s fits and 26.05 ppb/s over 300 s fits, with ten pairs at 300 s. The [final generated three-hour record](../../../_appraisal/oscillator/Fable-5.2/host-clock-pair/results/run-2026-12-12.summary.md) reports 65.87 and 26.05 ppb/s, with 178 and 34 pairs respectively. These figures can coexist with a stable server and the quieter notebook audio measurement. The laptop contrast includes an RTC, local temperature changes and a different estimator. It cannot identify either timebase alone. Similarly the [earlier GPSDO comparison](../Fable-5.2/32-gps-disciplined-references.md) gives reasonable challenges by loop type. It cannot turn the observed best loop setting into a necessary hardware threshold. Alternative loop filters, noise sources and exposure histories can change the ranking.

The result is useful beyond Matrix as a way of specifying clocks. Other modem families have distinct operating contracts. The [general oscillator guide](../../../docs/oscillator-models.md) separates phase diffusion from frequency error. No sensitivity, timing, completion or service result transfers automatically to another receiver.

## Search method and limits

This was a bounded interdisciplinary review through 12 December 2026. Searches followed primary references and contrary findings across IEEE frequency control and time metrology, NIST and ION proceedings, computer synchronization, audio and sensor networks, electronics packaging, thermal and building research, vehicle experiments, device manuals and regulatory reports. Product terms included individual models, PCB revisions, oscillator component names and controls, combined with drift, warm-up, fan, keying, hysteresis, holdover, drift rate, slew, phase, sample rate, temperature gradient, humidity and time series. Sources include publisher full texts, abstracts where indicated, institutional copies, public datasets, engineering measurements and specialist operator reports. The chapters link evidence near the claims and distinguish inaccessible originals from directly inspected material.

Priority went to time-resolved measurements on the relevant output, then controlled analogues, static or design evidence, then hypotheses from operator reports. A newer modeling result does not supersede a different experiment. A specification can define an admissible range while saying little about transient response. No pooled meta-analysis is justified across different sensor locations, clocks, units, filters, correction states, window lengths and selection rules. Unindexed technical reports, private logs and inaccessible material could change the picture.

The strongest unresolved questions are synchronized V4 receiver traces, simultaneous CB and IC-7100 heating and recovery measurements, actual application audio clocks across thermal changes, and separately located locked XO/TCXO/OCXO pairs with controller logs. The [prospective protocol](../../../_appraisal/oscillator/Astra-6.3/protocol.md) makes those gaps testable. The [implementation alternatives](history.md) are candidates. Better models and less expensive search methods may still be found.
