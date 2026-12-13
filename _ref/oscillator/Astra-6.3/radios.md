# SSB radio evidence for CB sets, ATS Mini V4 and IC-7100

This note evaluates what published information says about frequency motion in three very different radio paths. It is a product-focused evidence review for oscillator assumptions in historical searches. A radio's absolute frequency tolerance, a temperature sweep after thermal settling, a receiver's audio-pitch change, and a time-resolved frequency slew are different measurements. A quoted “ppm” value alone cannot determine ppm/s.

## Findings at a glance

| Equipment | Evidence actually located | What it can support | What it cannot support |
|---|---|---|---|
| Uniden Bearcat 980 SSB, representative inexpensive mobile CB | An accredited laboratory's test of one pre-production unit, temperature points after one-hour stabilization and one-minute keyed intervals, with four readings per interval at 15 s spacing | A sampled equilibrium-like frequency-vs-chamber-temperature curve for that specimen | A population distribution, the transition response while chamber temperature changes, continuous peak slew, or all CB SSB designs |
| ATS Mini V4 / V4B, SI4732-A10 receiver | Board and firmware documentation. Qualitative user/developer observations of calibration and touch/antenna-dependent SSB pitch changes, mostly V1/V3 examples | The receiver path is revision- and firmware-sensitive. Apparent audio-pitch changes can be synthesizer/VCO coupling, not crystal thermal drift | A V4 thermal slope, numerical slew distribution, or proof that the ESP32 RTC crystal drives the SI4732 reference |
| Icom IC-7100 | Manufacturer stability limit and service-manual clock tree. One detailed community bench report on one pre-owned radio | A product-specific bound in the stated test domain and a plausible short warm-up / transmit-receive transient in one specimen | A class-wide transient rate, a guaranteed HF-band rate inferred from the 430 MHz limit, or ambient-temperature slew |

I found no evidence that these specific radio paths have been sampled representatively under the full range of exposures. The strongest device-specific sources are a single-unit regulatory report for one CB, a one-unit IC-7100 bench record, and qualitative ATS community diagnostics. This is a search finding, not a claim that no other measurements exist.

## What “slew” should mean for the radio evidence

For a measured output carrier or equivalent demodulated tone, define fractional frequency error as

$$
y(t)=\frac{f(t)-f_0}{f_0},\qquad r_\tau(t)=\frac{y(t+\tau)-y(t)}{\tau}.
$$

Here $y$ is dimensionless. The displayed rate has units of inverse seconds. Multiply by 10⁶ for ppm/s or 10⁹ for ppb/s. Reading spacing and the length of each measurement gate are different. A settled temperature sweep misses the transient between plateaus. Log tuning, PLL settling, transmit transitions and phase discontinuities separately from smooth frequency changes.

For two independently moving radios, a conservative differential-frequency envelope can sum the two per-radio envelopes when signs may oppose. That is a modeling choice, not a property measured in the cited tests. The CB transmitter and ATS receiver have different transfer functions and should not be treated as a matched oscillator pair.

## Low-cost CB SSB radios

### Bearcat 980 SSB regulatory specimen

[Timco Engineering, report 26AUT12, pp. 3–4 and 22](https://www.billswebspace.com/Uniden%20Bearcat%20980%20Test%20Report.pdf#page=22) tested a pre-production Uniden Bearcat 980 SSB, FCC ID AMWUT561, at 27.185023 MHz. After an hour at each chamber point it keyed the transmitter for a minute and kept the worst of four readings spaced 15 s apart. The sequence started at 25 °C, went to −30 °C then rose in 10 °C increments to +50 °C. A separate ±15% supply test around 13.8 V changed the offset by less than 0.2 ppm across the range.

The offsets of +3.11 ppm at +20 °C and −3.65 ppm at +30 °C give a settled secant of −0.676 ppm/K. The largest reported magnitude was 19.61 ppm at −20 °C. The text uses a 50 ppm limit. The [owner's manual, p. E-20](https://www.uniden.info/download/ompdf/BEARCAT%20980SSBom.pdf#page=19) gives ±0.002% or 20 ppm. This specimen falls inside both.

Suppose the effective radio temperature followed a 0.5 K/min ramp along that same chord with negligible dynamic error. Multiplying by the secant and converting units gives −5.63 ppb/s. At 1 K/min the magnitude doubles to 11.3. Opposing ends double the differential again. These are scenarios. The retained worst reading cannot recover either the spread within the minute or the trajectory while temperature changed.

This distinction is consistent with the regulatory method. FCC §2.1055 calls for enough time to stabilize oscillator circuitry at each temperature before a frequency measurement. That procedure tests frequency stability across environmental endpoints, while not specifying a continuously recorded thermal-ramp slew. Compliance testing may be rigorous and repeatable while leaving the transient trajectory needed for a modem search assumption unknown. [47 CFR §2.1055](https://www.govinfo.gov/content/pkg/CFR-2025-title47-vol1/pdf/CFR-2025-title47-vol1-part2-subpartJ.pdf#page=34)

### Other CB sets and transfer limits

Community reviews and comparison pieces discuss perceived SSB pitch drift in Galaxy DX-959, Cobra 148 GTL, and related legacy CB radios, but the located material does not provide synchronized carrier-frequency, internal-temperature, and elapsed-time data suitable for deriving a rate. A technician's modified/heated-crystal example is a modified specimen. A QRP Labs QDX report gives useful oscillator behavior for that QRP transceiver, but it is a different topology, frequency, thermal geometry, and duty cycle. These sources are useful leads for selecting specimens and warm-up regimes, not numerical class samples. [CB Radio Magazine DX-959 review](https://cbradiomagazine.com/galaxy-dx-959-am-ssb-cb-radio-review/), [QDX manual, oscillator measurement](https://qrp-labs.com/images/qdx/manual_1_22.pdf#page=47)

An instructive low-confidence counterexample comes through the [earlier project source review](../Fable-5.2/reviews/review-radio-frequency-time-traces.md), which transcribes a [2021 Ranger RCI-6300F150 report](https://www.worldwidedx.com/threads/rci-6300f150-freq-counter.262412/). Its own display reportedly moved from 27.1653 to 27.1647 MHz over 15–20 minutes. The 600 Hz difference implies about 18.4–24.5 ppb/s in magnitude. Even ignoring time uncertainty, two readings rounded to 100 Hz could change the numerator by 100 Hz. The display shares the warming chassis, an independent RF check is missing and the original thread was not recoverable for independent verification here. This warrants challenging the indoor 13.33 ppb/s comparator on cold starts. It provides no lower bound on what an external receiver would see.

An amateur-radio construction article describes frequency drift as involving both internal warm-up heating and ambient change, and advocates counter measurements with an environmental chamber rather than treating an oscillator topology label as a stability measurement. It is useful methodological context, though its specific home-built VFO results do not characterize modern synthesized CB radios. [Wes Hayward, “Measuring and compensating oscillator frequency drift,” QST, December 1993](https://www.robkalmeijer.nl/techniek/electronica/radiotechniek/hambladen/qst/1993/12/page37/)

The Bearcat's PLL and a classic discrete VFO should not be assumed to share the same short-term behavior. Enclosure temperature, crystal placement, PLL reference architecture, transmitter duty, RF power, microphone/audio chain, and supply regulation can all change which component dominates. Available evidence supports a warm-up stratum and an ambient-temperature stratum for the CB class. It does not establish a shared upper slew bound for “cheap SSB radio crystals.”

## ATS Mini V4 and V4B

ATS Mini is a receiver built around a Silicon Labs SI4732-family radio IC and ESP32-S3 controller. Official/community documentation identifies currently sold boards as V4B batch while retaining a V4 silk-screen designation. The hardware notes state that schematics are available for an original design but not for every currently sold PCB version. Therefore “ATS Mini V4” does not identify a unique BOM, processor module, firmware or oscillator circuit. [ATS Mini official project site, 2026 notes](https://atsmini.github.io/), [ATS Mini hardware notes, schematics](https://esp32-si4732.github.io/ats-mini/hardware.html#schematics)

A [hardware design listing](https://xtronic.org/circuit/rf/radio-receiver/esp32-s3-si4732-multiband-receiver/) shows a 32.768 kHz reference on one ATS design. [SI4732 discussion #73](https://github.com/esp32-si4732/ats-mini/discussions/73) addresses the radio reference and SSB pitch. Check the actual V4B routing. The ESP32 RTC, CPU and SI4732 need not share a clock.

In [discussion #73, May–June 2025](https://github.com/esp32-si4732/ats-mini/discussions/73), V1 and V3 users reported pitch changes when touching near the antenna. A developer suspected VCO coupling and reported that using an external reference did not eliminate the effect. These qualitative accounts suggest controlling the input impedance, hand proximity and synthesizer state in a V4 test. They do not identify a thermal rate.

Firmware documentation confirms that users can enable LSB/USB modes and fine tune. The firmware's supported behavior and SI4732 patch state therefore form part of the observed radio. The official project also warns that counterfeit or lower-quality hardware may use different modules and may not support the same firmware. A V4 calibration can be static, per-band correction and does not by itself show whether the corrected oscillator drifts smoothly, exhibits an abrupt retune transient, or changes with temperature. [ATS Mini manual, SSB and tuning controls](https://esp32-si4732.github.io/ats-mini/manual.html), [official project hardware/version note](https://atsmini.github.io/)

For Matrix-style reception the ATS Mini is not a transmitter reference paired to the CB transmitter. It is an audio-output receiver whose error may include RF synthesizer error, BFO/SSB demodulation correction, sampling/audio-clock error and firmware tuning. A reference-tone test should measure a fixed RF input against a stable source while recording audio samples or instantaneous tone estimates, with antenna/input configuration fixed. Temperature at the radio board and near the SI4732 reference should be measured. This design is a proposed measurement, not a claim that such a V4 study has been completed.

## Icom IC-7100 and modern amateur-radio comparison

Icom specifies frequency stability of less than ±0.5 ppm at 430 MHz from 0 to +50 °C. The service manual identifies X2001 as a 41.344 MHz TCXO reference and routes it through buffers and frequency multiplication/division/DDS stages. The 430 MHz figure therefore reflects the complete specified radio path under those conditions. It is not a direct TCXO slope in ppm/°C and gives no time-resolved slew. Nor should its fractional error automatically be transferred to HF without verifying the associated LO and signal path. [Icom IC-7100 specifications](https://www.icomjapan.com/lineup/products/IC-7100EUR/#Specifications), [IC-7100 service manual, oscillator description and parts list](https://xlx508.hb9gfx.ch/downloads/Icom/IC-7100/icom_ic-7100_sm.pdf#page=18)

[PA2S, IC-7100 bench report and April 2020 updates](https://www.dx.nl/?p=1200) observed a pre-owned unit via USB using Spectrum Lab. The receive reference at 430 MHz was the 43rd harmonic of a 10 MHz LPRO-101 rubidium source. Starting roughly five minutes after power-on, a 30 Hz change in the next five minutes corresponds to 0.070 ppm or 0.233 ppb/s. During alternating transmit and receive the author reports continued movement after transmission, bends associated with fan changes and less movement with the case open. A separate LimeSDR Mini comparison against the rubidium harmonic during transmission into a dummy load showed more than 3 Hz drift.

The receive series has blind spots during transmit. Changing the enclosure also alters the thermal boundary. These observations motivate monitoring both output paths through transitions. They cannot isolate the fan coefficient, establish drift during the earliest warm-up or provide a rate for the transmit observation without its matching duration.

[Farson, IC-9700, firmware 1.10, Table 21](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf#page=45) tested a different design with a firmware-corrected 49.152 MHz VCXO. During 75 W RTTY at 432.1 MHz he measured a 1 kHz beat on 1241.1 MHz USB with a 0.1 Hz counter. Radio and counter used GPS-derived 10 MHz. One fan start coincided with a −0.6 to +1.7 Hz change. Another run gave +2, +20, +30, +30 and +9 Hz at 15 s spacing.

The apparent jump is 1.85 ppb with unknown rise time. Dividing the first and last increments of the second run by 15 s and 1241.1 MHz gives +0.967 and −1.128 ppb/s. This tests the plausibility of a generic 1 ppb/s class limit, without establishing an IC-7100 failure.

The IC-7100 is a reasonable example of a quality amateur transceiver with a TCXO-based reference chain. The evidence reviewed supports lower observed short warm-up movement than the compliance envelope might suggest for that single unit. But evidence does not establish the class-wide slew under internal heating, rapid ambient changes, airflow, voltage transient, aging, or repetitive transmit duty. Product documentation and one community trace are complementary sources, not a representative cross-section.

## Interpreting the evidence for search-boundary use

1. **Do not convert ppm tolerance into a slew rate.** Bearcat ±20 ppm and IC-7100 ±0.5 ppm describe different absolute accuracy/stability conditions. Neither is a derivative.
2. **Use temperature curves only with an explicit thermal-rate assumption.** The Bearcat's adjacent settled points provide a local secant per °C. Multiplication by °C/s is a modeled scenario, conditional on crystal temperature tracking the assumed temperature and no transient terms.
3. **Preserve power-up and mode transitions.** One IC-7100 trace indicates continued movement after TX-to-RX. ATS Mini SSB pitch can respond to tuning, PLL/VCO coupling and antenna loading. A smooth slope alone cannot represent every transition.
4. **Keep the receive and transmit chains distinct.** CB transmitter carrier-frequency change and ATS receiver's RF-to-audio change are separate contributions. The latter should be measured by a calibrated fixed input and audio sample analysis.
5. **Treat individual examples as case studies.** Regulatory test results for one Bearcat and a community test on one IC-7100 lack enough units and environmental trajectories to characterize manufacturing spread or tails.
6. **No product-specific academic distribution was found in the bounded search.** Academic quartz, TCXO and oscillator studies can inform mechanism and instrument design, but they do not directly establish the field slew distribution of these assembled radio products.

The directly supported numerical Bearcat curve is broad-temperature behavior measured after long settling. The IC-7100 evidence gives one small finite warm-up secant and qualitative state-transition behavior. ATS Mini's numerical drift remains unresolved. Thus this radio evidence alone cannot justify a universal default slew for the search boundary. It can justify modeling separate oscillator classes, explicit warm-up/state transitions, and an uncertainty margin until repeated fixed-frequency time-series tests exist. “Worst case” needs an environmental and operating envelope. The sources here do not define one for a representative radio population.

## Search record and evidence limits

Searches in December 2026 covered product terms and frequency-stability phrases for Bearcat 980/CB SSB, ATS Mini V4/V4B/SI4732, and IC-7100, including manufacturer manuals/service manuals, FCC/IC test-report mirrors, enthusiast reviews, project documentation and discussions. Academic searches surfaced broader quartz-clock and oscillator literature but no peer-reviewed comparative field study of these named radios. The specific sources opened here are linked inline. The PA2S quantities come from the indexed article text and April 2020 updates. The direct page did not parse. No figures were digitized. The Timco PDF is directly inspectable and supplies its full method and table. The ATS evidence is openly accessible project documentation and community troubleshooting, with mechanisms explicitly attributed as hypotheses where the authors do so.

This search was product-directed, not an exhaustive systematic review of all radio service literature, private amateur measurements, national certification databases, archived forums or every ATS PCB revision. No number here represents a statistical estimate for a class. Further work that would change this conclusion requires matched, calibrated time series across multiple units, with identified hardware/firmware, stable RF references, chamber or logged internal temperature, fixed load/antenna, power-up and TX/RX protocols, and a sampling/estimator interval suited to the modem's search horizon.
