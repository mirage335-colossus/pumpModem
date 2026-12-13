# GPS-disciplined references across lock, temperature and holdover

This chapter assesses GPS/GNSS-disciplined crystal references for oscillator models that need a frequency-change bound over a stated interval. It covers plain XO, TCXO, OCXO and double-oven units, while emphasizing that the label on the crystal does not specify the behavior of the complete GPSDO. The receiver, phase/frequency detector, loop filter, DAC or DDS, output synthesizer, firmware state, and output port all matter. The principal evidence is metrology and academic work, supplemented by product documentation and hobbyist measurements. The available record is not the representative population-wide environmental study sometimes implied in informal discussions. Many results are a few selected units, and thermal tests often observe 1 PPS timing rather than the RF frequency output directly.

## What quantity is measured

Let $y(t)=(f(t)-f_0)/f_0$ be fractional frequency error. For a model evaluated at interval τ, define the finite-difference rate as

$$
R_\tau(t)=\frac{y(t+\tau)-y(t)}{\tau}.
$$

If $y$ is in ppb, $R_\tau$ is ppb/s. This is a rate between two interval-specific frequency estimates, not an instantaneous derivative. A GPSDO's internal phase-control activity may make an RF output's short-window $R_\tau$ depend on counter gate time, loop update interval and whether the output is directly steered or synthesized.

Several frequently reported quantities answer different questions.

| Reported quantity | What it can establish | What it does not establish by itself |
|---|---|---|
| Frequency accuracy or offset in ppm/ppb | Distance from nominal or a reference under the stated conditions | A slope, transient, peak-to-peak stability, or population bound |
| Allan deviation (ADEV/OADEV) at τ | RMS stability of adjacent τ-averaged frequency estimates under its estimator assumptions | A maximum rate, signed drift, rare-event envelope, or deterministic worst case |
| Time deviation (TDEV), time interval error, PPS error | Timing error and its behavior at the reported intervals | Exact RF carrier frequency trajectory unless the time record is sufficiently dense, unwrapped and processed with appropriate filtering |
| Phase noise / jitter | Spectral or bandwidth-dependent short-term phase fluctuation | Slow temperature drift or hour-scale holdover |
| Retrace, warm-up or holdover specification | A bounded performance claim for a named test and state | Behavior outside the stated duration, temperature, time since lock, or output |

The NIST uncertainty guide explicitly separates frequency accuracy from stability and defines ADEV from differences of successive τ averages. It shows that disciplined-oscillator stability can have bumps at correction intervals. ADEV is not designed to be interpreted as a peak slew limit. [Lombardi, “Evaluating the Frequency and Time Uncertainty of GPS Disciplined Oscillators and Clocks,” NCSLI Measure, 2016, pp. 33–35, Fig. 7](https://tf.nist.gov/general/pdf/2871.pdf#page=5)

## The control topology is as important as oscillator class

An XO, TCXO or OCXO provides a local frequency source. GPS timing observations compare it with satellite time, then a control law changes the oscillator tuning input, a synthesizer word, or output phase. A direct VCXO/OCXO control path can make frequency evolve continuously at the DAC update scale, possibly with discrete DAC steps. A synthesizer can change output frequency in programmed steps while the crystal continues free-running. A design may instead keep the high-frequency oscillator free-running and insert or remove output phase increments. Thus a 1 PPS interface, a 10 MHz sine output, a CMOS clock output and an SDR's internally synthesized output need separate measurement.

The NIST metrology paper contrasts a VCO steered by control voltage with a DDS output corrected from a free-running local oscillator (Figs. 5–6). Their output behavior cannot be assumed identical. [Lombardi, 2016, pp. 33–34, Figs. 5–6](https://tf.nist.gov/general/pdf/2871.pdf#page=5)

Loop time constant and order shape the temperature response. A short loop reacts quickly to GPS observations, including receiver timing noise and quantization. A long loop filters that noise and lets a stable OCXO contribute more at short and medium times, but responds slowly to actual frequency changes. A type-II loop can track a sustained frequency ramp after a transient. A frequency-only loop can leave residual error during a ramp. Product “time constant” terminology is not standardized enough to compare devices without manuals or measured responses.

For example, suppose an additive free-running fractional-frequency disturbance $d(t)=at$ enters an ideal type-II phase loop whose sensitivity is $s^2/(s^2+2\zeta\omega s+\omega^2)$ in the Laplace domain, with positive damping and natural frequency. Multiplying by $a/s^2$ gives a decaying output frequency residual. Its integral tends to a nonzero time error $a/\omega^2$ while the ramp persists. A first-order sensitivity $s/(s+1/\tau)$ instead leaves frequency error $a\tau$. These are illustrative linear systems. Finite correction range, update intervals, deadbands, outages and phase resets can invalidate both. A corrected PPS can also coexist with a different 10 MHz trajectory.

## Evidence on environmental temperature and output response

### Controlled NIST transient test

[Novick et al., PTTI 2023, pp. 10–13, Figs. 1–4](https://tsapps.nist.gov/publication/get_pdf.cfm?pub_id=936216#page=2) compared 1 PPS against UTC(NIST) every second with GPS L1 available. Temperature monitoring was at five-minute intervals. Several clocks showed little response. One OCXO model's PPS moved roughly −5 → −59 → +105 ns as the chamber went from 22.3 to 33.7 °C in 40 min and down to 6 °C in 80 min. Turning points lagged by about 15 min.

After smaller steps, a return from 29.7 to 22.3 °C produced a roughly 110 ns excursion with two-hour recovery. Doubling adjustable proportional and integral settings roughly halved the peak in a repeat. The authors caution about startup and holdover.

A receiver concerned with 10 MHz phase would need that port recorded too. A PPS shift could be corrected locally, distributed over time or accompanied by a separate synthesizer adjustment. Even an exact peak time error leaves the RF rate unidentified.

### Thermal cycling while GPS is absent

[Novick, Clark and Matsakis, IFCS/EFTF 2023, setup and Figs. 5–7](https://tf.nist.gov/general/pdf/3226.pdf#page=2) cycled three GPS clocks in holdover from +5 to +45 °C. OCXO internal temperatures followed the chamber while remaining 15–25 °C hotter. First differences of PPS error against UTC(NIST) were noisy at 1 s. Averages over 900 s and 12 h exposed different signs and magnitudes of thermal response. The two single ovens showed changes on the scale of several ns/s. The double oven was less sensitive. Possible low-temperature aging trends of 3 and 1 ns/s/day were much less evident at 25 and 45 °C. Internal compensation remained a source of uncertainty.

The experiment cautions against assigning zero thermal sensitivity to an oven. The result concerns three particular systems after steering was disabled. A cold start with a heater far from equilibrium is a separate trajectory.

### Long-run locked performance

NIST also conducted a long comparison of four devices. Four GPSDOs, two OCXO-based and two rubidium-based, were simultaneously measured against UTC(NIST), on a shared antenna, in two separate 60-day campaigns. Both their 1 PPS and 10 MHz outputs were measured. This is unusually long controlled evidence and supports the point that GPSDO performance needs both long- and short-term characterization. It covers four particular units and two environmental/position sequences, not a representative sample of every low-cost GPSDO or oscillator family. [Lombardi, Novick and Zhang, NIST, 2005](https://www.nist.gov/publications/characterizing-performance-gps-disciplined-oscillators-respect-utcnist)

[Beasley et al., IET Radar, Sonar & Navigation, online 2023, issue 2024, Fig. 5](https://ietresearch.onlinelibrary.wiley.com/doi/10.1049/rsn2.12475) found free-running time deviation reached 1 ns around 15 minutes for the Thunderbolt E double oven. The rubidium comparison stayed below 1 ns for over two hours. Initial offset, aging and environment can make actual holdover worse.

[Beasley et al., §3.3.3, Table 3](https://ietresearch.onlinelibrary.wiley.com/doi/10.1049/rsn2.12475) give 36 h statistics for one-second relative frequency estimates from two co-located Thunderbolt E units. At 100 s loop setting the standard deviation and maximum were 0.06064 and 1.3641 ppb. At 1000 s they were 0.00714 and 0.0420 ppb.

The peak changed by a factor of 32 while standard deviation changed by only 8.5. The largest short-loop excursion was over 22 standard deviations. A fixed multiple of RMS would be especially misleading. The table lacks time adjacency for calculating a peak rate. A ranking during rapid local heating could differ.

The NIST all-τ study includes one-day OADEV values for GPSDOs with quartz local oscillators between $0.9\times10^{-13}$ and $4\times10^{-13}$, and shows that the 100–1000 s bumps can reveal correction intervals. But the individual units' listed τ values are not rates or bounds, and it warns that disciplined clocks differ from free-running oscillators. [Lombardi, 2016, Fig. 7 and Table 2](https://tf.nist.gov/general/pdf/2871.pdf#page=5)

### Low-cost TCXO and XO discipline

[Bui, Elango and Landry, Sensors 22, 3135 (2022), §§1 and 4–7](https://www.mdpi.com/1424-8220/22/9/3135) built an FPGA GPSDO with a VC-TCXO. Their abstract reports 1 PPS errors under 80 ns indoors and 356 ns outdoors after 24 h without GPS. The discussion also reports excursions beyond the 1 μs target. Keep the proposed and simulated Kalman improvements separate from the measured hardware. The results cannot establish a population exceedance fraction or a bound on RF slew.

Counting whole cycles over a one-second gate gives a one-count spacing of 100 ppb at 10 MHz or about 37 ppb at 27 MHz. Longer gates, phase interpolation and dithering change the resolution. Consecutive count errors can be dependent. [Bui et al., §5, equations (3)–(6)](https://www.mdpi.com/1424-8220/22/9/3135)

An important practical distinction is between a raw receiver PPS and a GPSDO frequency output. A GNSS receiver may generate 1 PPS from an internal TCXO but offer only a time pulse with nanosecond sawtooth or quantization. A GPSDO can discipline that oscillator, steer an external XO/TCXO/OCXO or synthesize frequency from the receiver’s clock. “GPS locked” can mean valid navigation fixes, phase lock, frequency lock, or simply a valid pulse. The interface's reported state and the observed RF output are necessary to know what behavior is being modeled.

### Why low-cost products need different assumptions

The [QRP Labs ProgRock manual, §6.7](https://www.qrp-labs.com/images/progrock/progrock.pdf#page=19) describes rewriting synthesizer settings based on a threshold referred to its 27 MHz crystal. The default 5 Hz corresponds to 185 ppb at that reference. Setting zero enables updates every second. The threshold is neither a measured output jump nor a guarantee that errors stay inside it. Even idealized threshold control can leave errors orders of magnitude larger than a 0.1 ppb allowance. In contrast the TCXO-based [ProgRock2 manual, calibration settings](https://www.qrp-labs.com/images/progrock2/ProgRock2_1_00b.pdf#page=14) gives an example resolution of 1/3650 Hz around 9,999,999.5 Hz. This is 0.0274 ppb per unit, or 0.137 ppb for five units. Resolution, the configured adjustment and observed RF movement are three distinct quantities. The two products illustrate different transfer mechanisms even within one vendor.

[Boehmer and Bilén, 2021, §§3.2–3.4, Figs. 4, 6 and 9](https://www.mdpi.com/2079-9292/10/6/716) tested a 20 MHz voltage-controlled temperature-compensated design. The authors' three-standard-deviation frequency summaries include 1.15 ppb for a 54 h test with 34 s discipline interval, 1.53 ppb for about 45 h at 1837 s intervals under ambient conditions and 5.98 ppb for a roughly 160 h chamber trial with half-hour-scale discipline and programmed Antarctic temperature histories. They discuss HVAC as a possible ambient contributor. The tests vary discipline and exposure, and the figures describe dispersion under that design's measurement process. They give neither maxima nor a common Gaussian coverage guarantee. They are particularly relevant when “locked” means only occasional correction.

## Startup, interruption and return to lock

Warm-up is an operating state, not random noise around the locked equilibrium. For an OCXO, the oven must heat and settle. The reference's frequency may retrace after power interruption and then be corrected by GPS. A military crystal-oscillator test specification treats warm-up as a timed trajectory and gives type-dependent final-frequency target times of 10, 20 or 60 minutes, with the longest category including OCXO. That is a standardized oscillator test definition, not a guarantee for hobby GPSDOs. [MIL-PRF-55310F, §4.8.8, p. 29](https://landandmaritimeapps.dla.mil/Downloads/MilSpec/Docs/MIL-PRF-55310/prf55310.pdf#page=29)

Product specifications show large differences even among OCXO-based GPSDOs. NI's CDA-2990 gives a warm-up/stabilization time below 5 min to $10^{-8}$ accuracy and specifies unlocked accuracy after three hours at 25 °C. VIAVI's LC-1x1 gives a 3 min OCXO warm-up and less than 9 min to $5\times10^{-9}$ locked accuracy at 25 °C without airflow. Its listed no-GPS frequency stability is a separate specification. These are manufacturer claims under stated conditions, not field distributions. [NI CDA-2990 specifications](https://www.ni.com/docs/en-US/bundle/cda-2990-specs/page/specs.html), [VIAVI LC-1x1 datasheet, p. 2](https://www.viavisolutions.com/en-us/literature/lc-1x1-low-cost-gpsdo-single-oven-oscillator-data-sheets-en.pdf#page=2)

The Trimble Thunderbolt documentation exposes distinct warm-up, frequency-lock, phase-lock, holdover, recovery and control-voltage states. On signal loss it can use learned oscillator stability and temperature/aging prediction. On return, its recovery mode can remove accumulated PPS phase or 10 MHz frequency error with a phase jump, frequency slew, or both. The settings explicitly allow the user to trade fast PPS recovery against maintaining a continuous cycles-per-PPS relation. These are materially different trajectories to a receiver. [Trimble Thunderbolt GPS Disciplined Clock user guide, state/status tables and §5.1.2](https://docs.ampnuts.ru/eevblog.docs/Trimble/Manuals/Old%20Manuals/Thunderbolt.pdf#page=49)

The same manual says the unit attempts to learn oscillator stability during normal operation and that sufficient normal operation, for example 24 hours, can improve holdover correction. Holdover behavior therefore depends on lock history and model learning, in addition to the oscillator's nominal XO/TCXO/OCXO class. [Trimble Thunderbolt guide, §5.1.2](https://docs.ampnuts.ru/eevblog.docs/Trimble/Manuals/Old%20Manuals/Thunderbolt.pdf#page=49)

The [N8UR 2023 comparison](https://febo.com/pages/2023_gpsdo_geotest/) has much longer records than the [49.35 h common subset analyzed in earlier project research](../Fable-5.2/reviews/review-gpsdo-tcxo-xo-pairs-and-thermal.md). The latter is cited here secondhand. The Bodnar Mini synthesizer can show phase walk during frequency discipline. Compare the [Thunderbolt's distinct loop states](https://docs.ampnuts.ru/eevblog.docs/Trimble/Manuals/Old%20Manuals/Thunderbolt.pdf#page=49). Neither constitutes a generic temperature coefficient.

For a direct pair comparison with a different setup, our [LBE-1420 versus Mini analysis and control](../../../_appraisal/oscillator/Astra-6.3/README.md#relative-phase) varies both gate and estimate spacing. On one hour of data a 0.05 ppb/s screen flags 56.65% of overlapping adjacent one-second estimates, and none of the adjacent ten-second estimates. This tests a real pair record against two interpretations of the same scalar. The accompanying same-clock recording exposes large apparent short-gate slew even when the oscillator difference should cancel. No individual unit can be assigned the differential peak.

An independent hobby control-loop test reports an approximately 30-minute warm-up for one GPSDO's OCXO, but the author also notes possible counting, MCU interrupt, PPS and EMC measurement errors. It is an appropriate lead for commissioning and warm-up questions, not a calibrated frequency-slew result. [PA1EJO, “Control loop test of the GPSDO,” 2024](https://pa1ejo.wordpress.com/2024/02/22/control-loop-test-of-the-gpsdo/)

## What can and cannot be generalized

The evidence contradicts several tempting simplifications.

1. **“GPS locked” does not imply a smooth, low-slew RF frequency.** Lock may describe tracking status, phase alignment or long-term discipline. Corrections can be quantized, filtered or applied to PPS only.
2. **“OCXO” does not imply immunity to environmental change.** NIST saw substantial PPS excursions and controller recovery in one OCXO-based model. Another set of tested devices handled rapid chamber changes with no noticeable timing excursion. Device/controller architecture changes the outcome.
3. **ADEV is not a bound on $R_\tau$.** It summarizes RMS stability at τ. Peak envelopes require finite-difference distributions or direct trajectory bounds with rare-event coverage.
4. **Holdover and warm-up are different cases.** Holdover begins from an aged, previously steered state and often retains learned compensation. Startup may begin with oven warm-up, retrace and acquisition. The same unit can have a favorable holdover result and a large startup excursion.
5. **Time output and frequency output need separate treatment.** PPS timing offsets in nanoseconds do not automatically equal 10 MHz frequency deviations. A receiver or controller may repair time with phase steps while leaving RF frequency nearly constant, or vice versa.
6. **Environmental change is not only ambient air.** The crystal can remain hot inside an oven while the GNSS receiver, voltage reference, DAC, counter and enclosure shift with ambient temperature. NIST's OCXO internal temperatures were 15–25 °C above chamber temperature, yet followed it during changes.

The selected tests are informative case studies rather than an exhaustive representative sample of hobby hardware. NIST's 2005 work used four units. The 2023 NIST holdover temperature study used three GPS-disciplined clocks, and its transient behavior study focused on one model after screening several. The 2024 multistatic-radar paper studies two particular GNSSDO technologies and specific low-phase-noise product options. The FPGA study demonstrates one low-cost design. None jointly samples many models, production lots, ages, antenna conditions, room/HVAC and vehicle exposures, cold starts, outages and relocks with synchronized raw RF frequency, PPS phase, internal temperatures and controller state.

## Implications for an oscillator search model

The literature supports modeling disciplined references as a stateful clock-control system rather than assigning one slope based on XO/TCXO/OCXO labels. A minimally useful model should represent (a) intrinsic oscillator frequency and temperature/history response, (b) the disciplining controller's filter and update quantization, (c) output-generation topology, (d) operating state, and (e) an observation interval. At minimum, define separate locked, holdover, startup/warm-up and reacquisition trajectories. Holdover should retain a configurable prior lock duration and thermal history where evidence supports that behavior. Reacquisition should allow explicitly stated phase steps and frequency slews.

For Matrix Modem, the conservative portable abstraction is an interval-conditioned envelope for each relevant output/state, accompanied by a separate probability or robustness treatment for rare correction/lock transitions. A continuous thermal ramp model can cover settled operation but should not be used to hide loop update steps, phase jumps or loss of reference. If only a default receiver model is needed, the amount of conservatism should be tied to the measured hardware actually being modeled and to Matrix's observation/window interval. This review does not establish one universal ppb/s number for a “GPSDO” or justify replacing the current search allowance by a lower one.

Useful direct measurements would record the actual modem-relevant reference output and PPS simultaneously against an independent frequency/time reference, with raw phase or edge timestamps and the instrument gate/filter preserved. Record oscillator and board temperature, GPS fix/lock/discipline state, loop settings, tuning word or control voltage if available, antenna quality, operating hours, time since power-on, duration of prior lock, outage onset, return-to-lock status, fan/load and ambient/radiant conditions. Separate XO, TCXO and OCXO implementations and identify phase-locked, frequency-locked and synthesized outputs. Include settled rooms, HVAC, airflow, temperature ramps and steps, cold and warm starts, holdover after short and long locks, and reacquisition. Analyze overlapping $R_\tau$ for the same τ values used by the search, and retain the maximum, quantiles, autocorrelation and cross-event dependence. This protocol is a proposed evidence path, not an existing qualification result.

## Search and source notes

Searches used NIST/ION/IEEE and peer-reviewed publisher records for GPSDO environmental transient, OCXO/TCXO holdover, oscillator startup and discipline-loop behavior. The review followed citations to NIST conference studies, the ION/NIST GPSDO characterization paper, an open Sensors paper and 2024 IET work, then checked vendor specifications and a documented hobbyist controller/measurement record. Primary scientific papers and first-party specifications were prioritized. The 2023 NIST PTTI and IFCS/EFTF papers are available as PDFs. The 2005 NIST article has a publication page and download link. The 2024 IET article is accessible online. One 2026 clock paper surfaced in search but its full article was inaccessible and it did not provide needed product-class field measurements, so it was not used for a quantitative conclusion.

The associated model research should retain the existing distinction between evidence and calculation. All frequency estimates derived from PPS first differences remain sensitive to timing noise, phase steps and filtering. The chamber studies' few-minute temperature sampling and minute-to-hour thermal response do not support claims about sub-second crystal derivatives. Manufacturer warm-up values and holdover limits are test-condition-specific claims. Hobbyist records vary in counter gate, reference uncertainty, calibration and raw-data availability. These limits prevent a defensible “worst-case GPSDO” rate without defining the device, output, interval, environment and state.

## Key references

- Lombardi, M. A., Novick, A. N., and Zhang, V. (2005). “Characterizing the Performance of GPS Disciplined Oscillators with Respect to UTC(NIST).” [NIST publication record](https://www.nist.gov/publications/characterizing-performance-gps-disciplined-oscillators-respect-utcnist).
- Lombardi, M. A. (2016). “Evaluating the Frequency and Time Uncertainty of GPS Disciplined Oscillators and Clocks.” *NCSLI Measure Journal of Measurement Science*, 11(3–4). [PDF](https://tf.nist.gov/general/pdf/2871.pdf).
- Novick, Lombardi, Matsakis and Clark, PTTI (2023). “Measurement of Transient Environmental Effects in GPS-Disciplined Clocks.” [PDF, DOI 10.33012/2023.18695](https://tsapps.nist.gov/publication/get_pdf.cfm?pub_id=936216).
- Novick, Clark and Matsakis, IEEE IFCS/EFTF (2023). “Environmental Effects and Control Systems for GPS-Disciplined Clocks.” [PDF](https://tf.nist.gov/general/pdf/3226.pdf).
- Bui, Elango and Landry (2022). “FPGA-Based Autonomous GPS-Disciplined Oscillators for Wireless Sensor Network Nodes.” *Sensors* 22(9), 3135. [DOI 10.3390/s22093135](https://www.mdpi.com/1424-8220/22/9/3135).
- Beasley, P., et al. (2024). “Global Navigation Satellite Systems disciplined oscillator synchronisation of multistatic radar.” *IET Radar, Sonar & Navigation*. [DOI 10.1049/rsn2.12475](https://ietresearch.onlinelibrary.wiley.com/doi/10.1049/rsn2.12475).
- MIL-PRF-55310F. “Oscillators, Crystal Controlled, General Specification for.” [DLA PDF](https://landandmaritimeapps.dla.mil/Downloads/MilSpec/Docs/MIL-PRF-55310/prf55310.pdf).
- Trimble. “ThunderBolt GPS Disciplined Clock User Guide.” [Manual](https://docs.ampnuts.ru/eevblog.docs/Trimble/Manuals/Old%20Manuals/Thunderbolt.pdf).
- National Instruments. “CDA-2990 Specifications.” [Product specification](https://www.ni.com/docs/en-US/bundle/cda-2990-specs/page/specs.html).
- VIAVI. “LC-1x1 Low Cost GPSDO, Single Oven Oscillator.” [Data sheet](https://www.viavisolutions.com/en-us/literature/lc-1x1-low-cost-gpsdo-single-oven-oscillator-data-sheets-en.pdf).
