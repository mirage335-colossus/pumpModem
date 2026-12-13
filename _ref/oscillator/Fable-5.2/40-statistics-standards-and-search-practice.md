# Frequency slew depends on its window: statistics, standards and search practice

12 December 2026 · Synthesis of two evidence reviews ([stability statistics and drift search](reviews/review-stability-statistics-and-drift-search.md), [standards and system drift requirements](reviews/review-standards-and-system-drift-requirements.md)), the project's [WSPR drift census](../../../_appraisal/oscillator/Fable-5.2/wspr-drift/README.md) and the reviews' arithmetic outputs ([statistics](../../../_appraisal/oscillator/Fable-5.2/literature-checks/drift_statistics_checks.out.txt), [standards](../../../_appraisal/oscillator/Fable-5.2/literature-checks/standards_drift_rate_conversions.out.txt)). No new web research.

The reviewed literature offers no statistic that yields one maximum slew rate: a secant rate depends on its window, by a factor of **7.7 to 465 between 1 s and 60 s** for noise. Standards state a drift rate in few places and otherwise give a static tolerance, an excursion over a window or a phase mask. Fields that search over drift take their limit from a physical maximum, a quantile or convention, and handle jumps separately. The standards review finds the declared "steady room" allowances conservative for plain crystals, the "indoor HVAC" column untested and the "rapid" figures exceeded beside a keyed power amplifier.

## How to read this note

- **Evidence classes** are the reviews': [P] peer-reviewed; [S] standard, recommendation, regulation or standards-body handbook; [M] manufacturer document or patent; [C] community or institutional documentation, working-group contribution, trade article or source code. **Status** labels are the standards review's: REQ requirement, ASM assumption, SIM simulation parameter, MEAS measurement, DS datasheet guarantee.
- **[review-derived]** marks arithmetic done by a review, checked here against its script output. The statistical values are theoretical, for idealised noise models. **[derived]** marks arithmetic done in this note, shown in place.
- 1 ppb/s = 1×10⁻⁹ s⁻¹ = 1 ns/s². Hz/s is converted at the stated carrier. A ppm tolerance is never presented as a rate.
- Figures describe one oscillator unless marked pairwise. The declared allowances are pairwise; the standards review takes a worst-case opposed pair as twice the single figure.
- y is fractional frequency, ν0 the carrier, τ a window or lag, T an integration length, σy(τ) the Allan deviation. An Allan-type deviation is an RMS of a difference of τ-averages. It is never a maximum slew.

## Findings in brief

Sources, windows and conditions for each number are in the sections that follow.

1. **Allan deviation to rate.** The RMS change between adjacent τ-averages is exactly √2·σy(τ); the RMS secant rate is √2·σy(τ)/τ. Neither is a maximum.
2. **Window dependence.** The RMS secant rate at 1 s exceeds that at 60 s by 465 (white FM), 60 (flicker FM), 7.7 (random-walk FM) or 1 (linear drift).
3. **Quantiles.** For Gaussian stationary noise the τ-averaged step stays within 5.5·σy(τ) over 100 windows and 6.3·σy(τ) over 1000, at 99 %. A measured 99 % point needs 299 independent windows for 95 % confidence.
4. **Hard bounds.** No power-law noise model has a Lipschitz constant. Telecom peak measures are percentiles, and MTIE is unbounded under linear drift.
5. **Stated rate limits.** 1.16×10⁻⁶ to 5.8×10⁻³ ppb/s (ITU-T holdover, constant temperature); 2.78 ppb/s (MPEG-2); 22.6 and 27.9 ppb/s (PAL, NTSC); 34.6 ppb/s for 320 ms and 22.2 ppb/s for 1.76 s (Sigfox); 1000 and 3000 ppb/s (60802 drafts); 3 ppb/s (one GPSDO's steering ceiling, from a secondary source; the later GPS-disciplined review judges it unsupported and the one primary limit found is 30 ppb/s in another receiver family); 0.02 to 0.08 ppb/s at 0.5 °C/min (one MEMS TCXO family).
6. **Budget against measurement.** Against 60802's 1000 to 3000 ppb/s: 0.2 ppb/s on one router crystal in a laboratory, and 560 to 620 ppb/s modelled from a measured crystal ramped at 25 °C/min.
7. **Slope times ramp.** Slopes are 0.3 to 1.5 ppm/°C (plain AT-cut, depending on temperature; measured room-temperature slopes run lower, 0.1–0.3 ppm/°C, per [note 10](10-mechanisms-how-frequency-moves.md)) and 2 to 100 ppb/°C (TCXO). The only standardised ramp, 0.5 °C/min, gives 2.6 ppb/s for an AT-cut crystal near room temperature.
8. **Fastest documented crystal drift in the standards review, outside thermal-chamber models.** 21.9 to 87.4 ppb/s in the first 2 s beside a +15 dBm power amplifier, a vendor's bench measurement read from graphs. Later reviews add patent figures of about 125–150 ppb/s in the first second at about 22 dBm.
9. **Search limits elsewhere.** SETI 200 ppb/s (physical maximum) against 53 or 0.44 ppb/s (99 % quantiles); Mars entry 95 ppb/s; WSPR ±4 Hz in 110.6 s, 2.6 ppb/s at 14.1 MHz; FST4W-1800 has no search and requires under 0.089 Hz in 1800 s.
10. **Integration loss.** B bins of linear drift in a coherent sum: 0.24 dB (1), 0.97 dB (2), 4.0 dB (4). Fixed-bin non-coherent sum: 1.1, 3.5, 6.2 dB. Random-walk FM with a frequency search: 0.14 dB at 2 rad, 1.6 dB at 8 rad.
11. **Jumps.** No rate bound covers a step, and no source gives jump statistics for the oscillator classes in question.
12. **WSPR network data.** 98.8 % of 14 MHz receive intervals sit below 0.48 ppb/s; nothing above 2.9 ppb/s is visible on that band.

## Definitions: six descriptions of slew and how they convert

ITU-T G.810 §4.5.4 defines frequency drift as the rate of change of fractional frequency deviation caused by ageing and external effects, requires the external factors to be stated, and includes higher-order drift [S] ([ITU-T G.810](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.810-199608-I!!PDF-E&type=items)). "Slew" here means any change of carrier frequency with time.

| Description | Definition | What it fixes | What it does not fix |
| --- | --- | --- | --- |
| Maximum rate (Lipschitz bound S) | Frequency changes by at most S·Δt over every interval, reversal allowed at any time. The present allowance form. | Every trajectory with slope under S. | Not derivable from any power-law noise model. Needs an aperture for noisy data. Violated by any step. |
| Secant rate over a window τ | Change between adjacent τ-averages, divided by τ. | The mean rate over that window. | The rate over a shorter window, unless the path is a straight line. |
| Excursion-versus-window mask E(τ) | Largest allowed frequency change over each lag τ. | The change over every lag a search uses. E = S·τ is the Lipschitz bound; the long-lag limit is a total-excursion cap. | A peak mask grows with record length under drift. No standard defines a peak two-sample frequency step. |
| Allan-type deviation | σy²(τ) = ½⟨(ȳk+1 − ȳk)²⟩ for adjacent τ-averages, on residuals after systematic effects are removed. | The RMS of a difference of τ-averages, for stationary noise. | Any maximum, instantaneous rate, or deterministic or environmental variation. |
| MTIE, MAFE, TDEV masks | MTIE(τ): a stated percentile of the largest peak-to-peak time error in any window τ. MAFE: the same idea for averaged frequency error. TDEV = σx(τ). | A percentile peak or an RMS at each window length. | MTIE is unbounded where linear drift dominates; its relation to Allan statistics is "not completely defined". |
| Quantile | Level not exceeded in a stated fraction of windows or cases. | Coverage for the sampled population, conditions and aperture. | Other units, other apertures, and the tail where thermal events and jumps sit. |

Sources, all [S] except the last: [ITU-R TF.538-4](https://www.itu.int/dms_pubrec/itu-r/rec/tf/R-REC-TF.538-4-201707-I!!PDF-E.pdf) Eq. (7); [ITU-T G.810](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.810-199608-I!!PDF-E&type=items) Appendix II.5; [ITU-T G.8260 (03/2020)](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8260-202003-S!!PDF-E&type=items) Appendix I, superseded text; [NIST SP 1065](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf) §5.2.17; the statistics review's comparison table for rows one, three and six.

### Conversions the statistics review verified

All are [review-derived] unless a source is named, and assume stationary noise with systematic effects removed.

- **RMS two-sample step:** √2·σy(τ), for any noise type (TF.538-4 Eq. (7) rearranged).
- **RMS secant rate at window τ:** √2·σy(τ)/τ.
- **Linear drift D:** σy(τ) = D·τ/√2, so the secant rate is D at every window. This matches the normalisation σy² = ½·D²·τ² in [Rubiola and Vernotte 2023](https://arxiv.org/abs/2201.07109) [P].
- **Scaling:** the RMS secant rate goes as τ^(−3/2) (white FM), τ^(−1) (flicker FM), τ^(−1/2) (random-walk FM). Ratio of the rate at the short window to the rate at the long window:

  | Windows | White FM | Flicker FM | Random-walk FM | Linear drift |
  | --- | ---: | ---: | ---: | ---: |
  | 1 s against 10 s | 31.6 | 10.0 | 3.16 | 1 |
  | 1 s against 60 s | 465 | 60.0 | 7.75 | 1 |
  | 1 s against 600 s | 14 700 | 600 | 24.5 | 1 |
  | 10 s against 3600 s | 6830 | 360 | 19.0 | 1 |

- **Second difference:** the Hadamard deviation, which Rubiola and Vernotte describe as blind to linear drift, fixes the RMS second difference of τ-averages at √6·Hσy(τ).
- **Lagged difference y(t+τ) − y(t):** standard deviation √3·σy(τ) for random-walk FM. For flicker FM with cut-off fh it is about 2.6·σy(τ) at fh·τ = 10 and 3.7·σy(τ) at fh·τ = 1000, growing without limit with bandwidth. For white FM it is set entirely by bandwidth.
- **Gaussian quantile multiplier:** P(max over n windows > k·√2·σy(τ)) ≤ n·erfc(k/√2), whatever the dependence between windows. Gaussianity, stationarity and the absence of jumps and thermal transients are assumptions.

  | Windows n | 1 | 10 | 100 | 1000 | 10⁴ | 10⁶ |
  | --- | ---: | ---: | ---: | ---: | ---: | ---: |
  | k at 1 % exceedance | 2.58 | 3.29 | 3.89 | 4.42 | 4.89 | 5.73 |
  | Bound on the τ-averaged step, in σy(τ) | 3.64 | 4.65 | 5.50 | 6.25 | 6.92 | 8.10 |

- **Simulated maxima, pure random-walk FM:** the largest lagged change in a record of length T, in units of √3·σy(τ), has median 2.46, 3.32 and 3.96 and 99 % point 3.74, 4.46 and 4.91 for T/τ = 10, 100 and 1000 (4000, 2000 and 1000 trials). In σy(τ) the 99 % points are 6.5, 7.7 and 8.5 [derived: × √3 = 1.732].
- **Range within one window:** SP 1065 gives MTIE(τ, β) = kβ·√2·σy(τ)·τ for white FM with kβ = 1.77 (95 %), 1.59 (90 %), 1.39 (80 %) [S] ([NIST SP 1065](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf)). Carried over to random-walk FM, the peak-to-peak frequency range in one window is kβ·√6·σy(τ): 4.3, 3.9 and 3.4·σy(τ).
- **Linear drift against phase masks:** time error is ½·D·τ², so D ≤ 2·MTIE/τ², and TDEV of a linear drift is D·τ²/√6, assuming no other error (standards review).
- **Empirical quantiles:** from G.810's order-statistic formula, β^M ≤ 0.05 needs M ≥ 299 independent windows for β = 0.99 and 2995 for β = 0.999. Windows from one unit, day or thermal episode are not independent.
- **Rare events:** one step J among M adjacent pairs adds about J²/(2M) to the Allan variance and J in full to the maximum (heuristic).
- **Slope times ramp:** ppb/s = slope in ppb/°C × ramp in °C/min ÷ 60 (standards review).

### Conversions that do not exist

- **Allan deviation to a maximum.** It needs a distribution and a window count; SP 1065 says a peak statistic must carry a probability level.
- **Allan deviation to instantaneous df/dt.** The second spectral moment in Rice's formula scales as fh³, fh² and fh for white, flicker and random-walk FM, and a Wiener path has no derivative [review-derived, from [C] summaries] ([Rice's formula](https://en.wikipedia.org/wiki/Rice%27s_formula), [Wiener process](https://en.wikipedia.org/wiki/Wiener_process)).
- **A minute-scale secant to a second-scale rate,** unless the path between is a straight line.
- **A quantile at one aperture to another aperture.**
- **A static tolerance to a rate,** and a total-excursion limit to a rate except as a mean rate that assumes linear drift.
- **A noise statistic to environmental wander.** TF.538-4 excludes deterministic variations and requires environmental sensitivities to be stated separately [S].

### Hard bounds and quantile bounds in the literature

**Noise-like wander is bounded by percentiles.** The maximum of a Gaussian process is unbounded in principle, which is why ITU-T redefined MTIE as a level not exceeded in, say, 99 % of cases [P] ([Bregni and Tavella 1997](https://bregni.faculty.polimi.it/papers/icc97_44_6.pdf)). No opened source defines a percentile maximum of the two-sample frequency step, the quantity a guarded rolling search constrains; the statistics review offers it as its own proposal.

**Thermal wander gets hard numbers only under declared conditions.** G.813 pairs a constant-temperature mask and drift limit with a separate temperature allowance and a separate phase-jump allowance [S] ([ITU-T G.813](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items)). The 60802 group simulates a random position on a thermal cycle, and its participants disputed the ramp: 1 °C/s against at most 3.6 °C/min, a factor of about 17 [C] ([McCall and Stanton 2022](https://grouper.ieee.org/groups/802/1/files/public/docs2022/60802-McCall-Stanton-Time-Sync-Error-Model-and-Analysis-0322-v01.pdf), [Hantel 2021](https://grouper.ieee.org/groups/802/1/files/public/docs2021/60802-Hantel-Sync-Temperature-Rates-0721-v01.pdf)).

The statistics review infers that no reviewed field uses a single hard rate limit, valid in all environments, for a quantity driven by noise and temperature. A Lipschitz limit is a legitimate conservative envelope for the thermal part if its temperature coefficient and temperature rate are declared. A statistical bound needs a stated coverage, population and plan for the excluded tail.

## What standards and specifications require

### Explicit rate requirements

Conversions are [review-derived] by the standards review. "Fractional" means the source states a fractional rate.

| Standard or specification | Figure as stated | ppb/s | Carrier | Window and conditions | Class, status, source |
| --- | --- | ---: | --- | --- | --- |
| MPEG-2 Systems, clauses 2.4.2.1 and 2.5.2.1 | "rate of change of system_clock_frequency with time ≤ 75 × 10⁻³ Hz/s" | 2.78 (10.0 ppm/h) | 27 MHz | None stated; encoder clock | [S] REQ. [ITU-T H.222.0](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-H.222.0-201703-S!!PDF-E&type=items) |
| NTSC and PAL colour subcarriers | Maximum drift 0.1 Hz/s | 27.9; 22.6 | 3.579545 MHz; 4.43361875 MHz | None stated. SMPTE 318M has the same 0.1 Hz/s; no carrier given. | [S] REQ, restated in a survey. [Garner 2005](https://www.ieee802.org/3/re_study/public/200505/garner_1_rev1_0505.pdf) |
| ITU-T G.813 Option 2 holdover | "Any drift in frequency shall be less than 5.8 × 10⁻⁶ ppm/s" | 0.0058 (0.50 ppm/day) | Fractional | "at constant temperature" | [S] REQ. [ITU-T G.813](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items) |
| ITU-T holdover ageing terms b and d, in ns/s² | 1.16×10⁻⁴ (G.813 Option 1, G.8262 Option 1, G.8262.1); 4.63×10⁻⁴ (G.8262 Option 2, G.812 Type IV); G.812 Type I 2.3×10⁻⁶, Type II 1.16×10⁻⁶ after the first day, Types III and V 1.16×10⁻⁵, Type VI 2.3×10⁻⁴ | Same numbers; 1.16×10⁻⁴ is 1×10⁻⁸ per day | Fractional | Constant temperature. "It is not intended to measure this value on a per day basis as the temperature effect will dominate" | [S] REQ. [ITU-T G.813](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items), [ITU-T G.8262](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8262-202410-I!!PDF-E&type=items), [ITU-T G.8262.1 (11/2022)](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8262.1-202211-S!!PDF-E&type=items), [ITU-T G.812](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.812-200406-S!!PDF-E&type=items) |
| IEC/IEEE 60802 drafts | Draft 1.1: "Maximum rate of change of fractional frequency offset: 3 ppm/s". Proposed text: ClockTarget ≤ 3 ppm/s, LocalClock ≤ 1 ppm/s. Draft 2.1 test ramp: "1 ppm/s (i.e., over 200 s)". | 3000; 1000 | Fractional | Per second; "60802 does not state a temperature range" | [S] REQ and SIM, from contributions. [Garner, January 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-garner-comparison-of-802-1AS-AnnexB-and-P60802-clock-stability-0120-v02.pdf), [Steindl 2021](https://grouper.ieee.org/groups/802/1/files/public/docs2021/60802-Steindl-ClockTarget-and-ClockSource-1121-v05.pdf), [Garner, January 2024](https://grouper.ieee.org/groups/802/1/files/public/docs2024/60802-garner-error-generation-time-series-simulation-results--0124-v01.pdf) |
| IEC/IEEE 60802 Monte Carlo analysis | A 1 °C/s ramp taken as ±1.5 ppm/s, raised from ±0.6 ppm/s | 1500; 600 [derived: × 1000] | Fractional | Compensation assumes drift linear over about 1 s | [C] in the statistics review. [McCall and Stanton 2022](https://grouper.ieee.org/groups/802/1/files/public/docs2022/60802-McCall-Stanton-Time-Sync-Error-Model-and-Analysis-0322-v01.pdf) |
| IEEE 802.1AS, "assumption 9 of Annex Z" | 4 ppm/s or 1 ppm/s | 4000 or 1000 | Fractional | As reported in 2009, which calls it "extremely conservative" | [S] ASM. [Cosart and Garner 2009](https://www.ieee802.org/1/files/public/docs2009/as-cosart-wander-tdev-measurements-1109-v01.pdf) |
| Sigfox certification | 30 Hz/s (RC1, RC3, RC5, transient); 20 Hz/s (RC2, RC4, established) | 34.6; 22.2 | 868.13 MHz; 902.2 MHz, both assumed by the review | "during 320 ms"; "during 1.76 s" | [M] restating a certification requirement, REQ. [ST AN5646](https://www.st.com/resource/en/application_note/an5646-how-to-select-a-32-mhz-hse-oscillator-for-stm32wl5xex-mcus-stmicroelectronics.pdf) |
| GSM cordless fixed part | Correction "slope of 0,1 ppm for 936 TDMA frames, i.e. 4,320 seconds" | 23.1 | Fractional | 4.32 s; a deliberate correction slew, not thermal drift | [S] REQ. [ETSI TS 145 010](https://www.etsi.org/deliver/etsi_ts/145000_145099/145010/13.00.00_60/ts_145010v130000p.pdf) |
| Septentrio mosaic-T disciplined clock | "the frequency will be changed by no more than 3ppb per second" | 3 | Fractional | Steering ceiling in pull-in and ramping, not steady lock | [C] restating a manual, REQ on the loop. [SparkFun GNSSDO documentation](https://docs.sparkfun.com/SparkFun_GNSSDO/oscillator/) |
| SiTime SiT5357 MEMS TCXO, "Dynamic Frequency Change during Temperature Ramp" | ±0.02 maximum (±0.1 ppm grade, −20 to 85 °C; ±0.035 below −20 °C); ±0.08 maximum (±0.2 to ±0.25 ppm grade) | 0.02 to 0.08 | Fractional | At a 0.5 °C/min ramp | [M] DS. [SiT5357](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/7159/SiT5357-datasheet.pdf) |
| Bluetooth LE; DECT | "The drift rate shall be less than 400 Hz/µs."; "shall not exceed 15 kHz per slot" | 1.6×10⁸; 1.9×10⁷ | 2.44 GHz; 1.89 GHz | Per µs; per 416.7 µs slot. Synthesiser pulling, not crystal drift. | [S] REQ. [Bluetooth Core 5.4](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-54/out/en/low-energy-controller/physical-layer-specification.html), [ETSI EN 300 175-2](https://www.etsi.org/deliver/etsi_en/300100_300199/30017502/01.04.02_30/en_30017502v010402v.pdf) |

The standards review's reading: the ITU-T terms are ageing rates, three to six orders of magnitude below any thermally driven figure and useful only as a floor; temperature enters those standards as a static offset or an extra wander allowance. The 60802 limits are a safety budget and should not be cited as what crystals do. The Bluetooth and DECT limits are 10⁵ to 10⁷ times larger than any crystal figure and are not drift evidence.

### Excursion and mask requirements re-expressed as rates

None of these states a rate. Each equivalent is [review-derived] and assumes sustained linear drift with no other error.

| Requirement | As stated | Equivalent ppb/s (window, carrier) | Class, status, source |
| --- | --- | --- | --- |
| LoRa demodulator (pairwise) | Freq_drift_max = BW/(3·2^SF) over the packet, 16 times that with low-data-rate optimisation: ±40.69 Hz after 400 and 700 ms, ±162.76 Hz after 2 and 2.8 s | 111 (0.4 s, 915 MHz); 67 (0.7 s, 868 MHz); 94 (2.0 s); 67 (2.8 s) | [M] REQ on the receiver, restated. [Semtech AN1200.37](https://cdn.sparkfun.com/assets/f/f/b/4/2/SX1262_AN-Recommendations_for_Best_Performance.pdf), [ST AN5646](https://www.st.com/resource/en/application_note/an5646-how-to-select-a-32-mhz-hse-oscillator-for-stm32wl5xex-mcus-stmicroelectronics.pdf) |
| FST4 and FST4W (pairwise, oscillator plus path) | Drift and Doppler shift "must be less than the tone spacing, over the full sequence length": 1.46 Hz in 120 s, 0.56 Hz in 300 s, 0.180 Hz in 900 s, 0.089 Hz in 1800 s | At 14.1 MHz, 475 kHz, 137 kHz: 0.86, 25.6, 88.8 (120 s); 0.13, 3.9, 13.6 (300 s); 0.014, 0.42, 1.46 (900 s); 0.0035, 0.104, 0.36 (1800 s) | [C] REQ on the station. [FST4 Quick-Start Guide](https://wsjt.sourceforge.io/FST4_Quick_Start.pdf), [WSJT-X 2.7.0 User Guide](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.pdf) |
| NB-IoT and eMTC uplink | 256 ms of transmission, then a 40 ms gap; no drift number. A patent cites a "very low frequency error target of ±0.1 ppm" and amplifier self-heating. | At most 390 if the whole 0.1 ppm drifted linearly in one burst; a conditional inference, not a 3GPP assumption | [S] REQ, structural; [M, patent] ASM. [ETSI TS 136 211](https://www.etsi.org/deliver/etsi_ts/136200_136299/136211/14.02.00_60/ts_136211v140200p.pdf), [Sony US10999043B2](https://patents.google.com/patent/US10999043B2/en) |
| IEEE 802.1AS Annex B wander | TDEV ≤ 5.0·τ ns for 0.05 ≤ τ ≤ 10 s | 245 (0.05 s); 12 (1 s); 1.2 (10 s) | [S] REQ. [Garner, January 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-garner-comparison-of-802-1AS-AnnexB-and-P60802-clock-stability-0120-v02.pdf) |
| ITU-T G.8272 GNSS-locked time references | PRTC-A: MTIE 0.275×10⁻³·τ + 0.025 µs to 273 s, 0.10 µs beyond. PRTC-B: 0.04 µs beyond 54.5 s. | PRTC-A: 0.56 (10 s); 0.0105 (100 s); 0.0027 (273 s); 0.0002 (1000 s). PRTC-B: 0.027 (54.5 s); 0.008 (100 s) | [S] REQ. [ITU-T G.8272](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8272-201811-S!!PDF-E&type=items) |
| G.813 Option 1 temperature allowance, locked clock | Extra MTIE of 0.5·τ ns to 100 s and 50 ns beyond; no ramp rate attached | 1 (1 s); 0.1 (10 s); 0.01 (100 s) | [S] REQ. [ITU-T G.813](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items) |

The G.8272 and G.813 equivalents bound the output of a telecom-grade locked clock, not the oscillator inside it and not a hobby GPSDO.

### Slope specifications and slope-times-ramp products

Rates are [review-derived], for one oscillator. The 0.5 °C/min ramp is a test convention of datasheets and of ITU-T, whose only example condition is a 20 °C excursion at 0.5 °C/min [S] ASM ([ITU-T G.8273 (03/2018), Appendix I](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8273-201803-S!!PDF-E&type=items)). It is not a claim about real environments.

| Part or model | Slope as stated | ppb/s at 0.5 °C/min | at 1 °C/min | at 25 °C/min | Class, status, source |
| --- | --- | ---: | ---: | ---: | --- |
| SiT5357 MEMS TCXO, ±0.1 ppm | ±2 ppb/°C maximum | 0.017 | 0.033 | 0.83 | [M] DS. [SiT5357](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/7159/SiT5357-datasheet.pdf) |
| SiT5155 GNSS MEMS TCXO, ±0.5 ppm | ±15 ppb/°C at a 0.5 °C/min ramp | 0.125 | 0.25 | 6.25 | [M] DS. [SiT5155](https://www.sitime.com/products/ultrastable-mhz-super-tcxos/super-tcxos/sit5155) |
| TXC quartz Stratum-3 TCXO, ±0.25 ppm | ±0.1 ppm/°C maximum | 0.83 | 1.67 | 41.7 | [M] DS. [TXC 7N19471003](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/5039/7N19471003.pdf) |
| PC clock, chrony example | 0.183 ppm/°C | 1.5 | 3.1 | 76 | [C] ASM. [chrony.conf](https://chrony-project.org/doc/4.5/chrony.conf.html) |
| AT-cut crystal near 25 to 28 °C, 60802 cubic of one measured crystal | −0.31 ppm/°C | 2.6 | 5.2 | 128 | [S] SIM. [McCall, June 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Time-Sync-Simulation-Configuration-NRR-RR-Algorithms-0623-v03.pdf) |
| "Typical quartz" PC clock | About 1 ppm per °C | 8.3 | 16.7 | 417 | [C] anecdotal MEAS. [NTP FAQ](http://www.ntp.org/ntpfaq/NTP-s-sw-clocks-quality/) |
| Same cubic at −40 °C | +1.35 ppm/°C | 11.2 | 22.5 | 562 | [S] SIM. [McCall, June 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Time-Sync-Simulation-Configuration-NRR-RR-Algorithms-0623-v03.pdf) |

Also: about 1.5 ppm/°C at −40 °C for a ±20 ppm AT-cut crystal measured at 5 °C/min, 125 ppb/s at that ramp [S] ([McCormick 2021](https://www.ieee802.org/1/files/public/docs2021/60802-McCormick-Osc-Stability-0221-v01.pdf)); an OCXO-class part at ±0.02 ppb/°C, 0.00017 ppb/s at 0.5 °C/min [M] ([SiTime Epoch FAQ](https://www.sitime.com/sites/default/files/pdfs/Epoch-Platform-FAQ.pdf)); a quartz OCXO rising from 3 to 30 ppb/°C once 4 to 8 °C past its rated range, 0.025 to 0.25 ppb/s at 0.5 °C/min [M] ([SiTime AN10063](https://www.sitime.com/node/25261)). One cross-check between the reviews: the 3.6 °C/min ramp proposed in the 60802 discussion, applied to the room-temperature cubic slope, gives 18.7 ppb/s for one crystal [derived: 311 ppb/°C × 3.6 °C/min ÷ 60].

### Measurements and models quoted beside the requirements

| Figure as stated | ppb/s | Conditions and window | Class, status, source |
| --- | --- | --- | --- |
| "on the order of 1.2×10⁻⁸ /1 min" maximum | 0.2 | One consumer router crystal against caesium, 6 and 14 days, laboratory varying by at most 3 to 4 °C; minute-scale slope | [S] MEAS. [Cosart and Garner 2009](https://www.ieee802.org/1/files/public/docs2009/as-cosart-wander-tdev-measurements-1109-v01.pdf) |
| 0.56 ppm/s maximum; 0.62 with 10 % margin | 560 to 620 | Measured cubic of one AT-cut crystal at 25 °C/min over −40 to +85 °C; zero for half of each cycle; peak at −40 °C | [S] SIM from measured f–T. [Garner, March 2021](https://www.ieee802.org/1/files/public/docs2021/60802-garner-temp-freqoffset-plots-based-on-new-freq-stabil-data-0321-v00.pdf) |
| +2.12 and −1.35 ppm/s; ±0.76 ppm/s | 760 to 2120 | Cubic model, −40 to +85 °C in 125 s (up to 1.57 °C/s), quarter- and half-sinusoid ramps | [S] SIM. [McCall, July 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Monte-Carlo-Sim-with-RR-NRR-Drift-Tracking-Comp-Results-Part-2-0723-v02.pdf) |
| 20 to 80 Hz/s; 10 to 30 Hz/s isolated; below 20 Hz/s with a TCXO | 21.9 to 87.4; 10.9 to 32.8; below 21.9 | Crystal beside a +15 dBm power amplifier, 915 MHz, 25 °C, first 2 s; a second-hand reading of Semtech's graphs; the TCXO figure is an upper reading only | [P, preprint] MEAS. [Hofmann et al. 2021](https://arxiv.org/abs/2101.06016), from [Semtech AN1200.37](https://cdn.sparkfun.com/assets/f/f/b/4/2/SX1262_AN-Recommendations_for_Best_Performance.pdf) |
| 0.75 Hz shift "returning toward the pre-transmit value with a time constant of about 230 s" | Initial recovery 0.24 (if 10 MHz) or 0.17 (if 14.1 MHz) | One QDX TCXO transceiver after two FST4W-300 transmit cycles; carrier not stated | [C] MEAS. [Griffiths et al. 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf) |
| Phase jumps in multiples of 100 ns; return "over several hours"; holdover ageing 3 and 1 ns/s per day | No locked rate given; holdover 3.5×10⁻⁵ and 1.2×10⁻⁵ | Three commercial GPS-disciplined clocks under ±20 °C chamber steps | [P] MEAS. [Novick, Clark and Matsakis 2023](https://tf.nist.gov/general/pdf/3226.pdf) |

The LPWAN figures describe a 2.0 × 1.6 mm crystal a few millimetres from a 30 to 160 mW amplifier in the first 0.3 to 2 s after key-down. The standards review treats them as an analogue only for a desk-top transceiver or PC.

### Where standards give a static tolerance only, or nothing

- **3GPP.** Base-station error ±0.05 to ±0.25 ppm over a 1 ms subframe; no opened text gives an oscillator rate [S] ([ETSI TS 136 104 V13.7.0, clause 6.5.1](https://www.etsi.org/deliver/etsi_ts/136100_136199/136104/13.07.00_60/ts_136104v130700p.pdf)).
- **Sigfox system description.** No "significant frequency drift within an uplink packet"; no number [S] ([IETF draft-zuniga-lpwan-sigfox-system-description-04, section 5.1.1](https://datatracker.ietf.org/doc/html/draft-zuniga-lpwan-sigfox-system-description-04)).
- **GNSS receivers.** u-blox defines the stress as Δf/Δt and warns of "losing phase lock"; no limit value [M] ([u-blox UBX-21003407 R03 (2021), section 2.2](https://content.u-blox.com/sites/default/files/NEO-TCXO-to-Crystal-MigrationGuide_AppNote_UBX-21003407.pdf)).
- **Ordinary TCXO datasheets.** Static band only [M] ([Kyocera KT2520](https://mouser.com/datasheet/2/40/KYOCERA_kt2520_e-3181468.pdf), [CTS 579](https://www.ctscorp.com/wp-content/uploads/579.pdf), [Microchip TX-552](https://www.rfmw.com/datasheets/microchip/TX-552.pdf)).
- **ITU-T.** G.811 has no drift term [S] ([ITU-T G.811 (09/1997), clauses 5 and 6](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.811-199709-I!!PDF-E&type=items)). G.812 Type I leaves the variable-temperature "limits and rate of change" to be defined, and G.8262 leaves TDEV with temperature effects "for further study".
- **Video.** HDTV interfaces: "No requirement on frequency drift rate" [S], restated ([Garner 2005](https://www.ieee802.org/3/re_study/public/200505/garner_1_rev1_0505.pdf)).
- **Computing and audio.** NTP has a 15 ppm tolerance and a 500 ppm maximum offset, and no drift-rate constant [S] ([RFC 5905](https://www.rfc-editor.org/rfc/rfc5905.txt)). chrony assumes a 1 ppm clock error [C] ([chrony.conf](https://chrony-project.org/doc/4.5/chrony.conf.html)). The AES/EBU interface limits jitter only [S] ([EBU Tech 3250](https://tech.ebu.ch/docs/tech/tech3250.pdf)).
- **Radio regulation.** ITU-R tolerances are static [S] ([Rec. ITU-R SM.1045-1 (07/1997)](https://www.itu.int/dms_pubrec/itu-r/rec/sm/R-REC-SM.1045-1-199707-I!!PDF-E.pdf)). The FCC test stabilises at each temperature step, which removes ramp effects by construction [S] ([47 CFR 2.1055](https://www.law.cornell.edu/cfr/text/47/2.1055)).
- **Oscillator procurement.** MIL-PRF-55310, IEC 60679-1, IEEE 1193 and AEC-Q200 could not be opened; nothing is claimed from them. A crystal-industry contribution states df/dt is "Never specified for frequency control products" [S] ([McCormick 2021](https://www.ieee802.org/1/files/public/docs2021/60802-McCormick-Osc-Stability-0221-v01.pdf)), and another found "no specifications for drift over time except for aging" [S] ([Woods 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-woods-ClockModel-1220-v03.pdf)).
- **Amateur protocols.** The WSJT-X protocol documentation gives no drift limits for WSPR, FST4, FST4W, Q65, JT9, JT65, FT8 or FT4 [C] ([WSJT-X protocols.adoc](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/doc/user_guide/en/protocols.adoc)).

## How other fields choose drift-search limits

The statistics review finds three ways of choosing the bound: a physical maximum where dynamics are predictable, a quantile where the physical maximum is too costly, and convention or compute budget in the rest.

| Field and system | What is searched | Limit and how it was chosen | ppb/s | Cost or loss reported | Class, source |
| --- | --- | --- | --- | --- | --- |
| Amateur, WSPR | Linear drift, integer trials −4 to +4 Hz across 110.6 s, then ±0.5; none in the third pass | ±4 Hz = ±0.036 Hz/s = ±2.7 tone spacings; hard-coded (`maxdrift = 4`) | 76 (475 kHz); 19.7 (1.84 MHz); 5.1 (7.04 MHz); 2.6 (14.1 MHz); 1.3 (28.1 MHz) [review-derived] | Third pass drops drift for smaller frequency-estimator variance | [C] ASM in code. [wsprd.c](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/wsprd/wsprd.c) (mirror), [wsprd.c, WSJT-X source](https://sourceforge.net/p/wsjt/wsjtx/ci/master/tree/lib/wsprd/wsprd.c?format=raw) |
| Amateur, FST4 and FST4W | No drift model; constant-frequency candidates | A stability requirement in place of a search (excursion table); no drift statistic or oscillator class attached | See excursion table | Best sensitivity needs spread within 1/8 of the tone spacing | [C]. [fst4_decode.f90](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/fst4_decode.f90), [FST4 Quick-Start Guide](https://wsjt.sourceforge.io/FST4_Quick_Start.pdf) |
| Amateur, Q65 | Linear drift trials from −max_drift to +max_drift in one-bin steps | User-selectable; added in version 2.5.0 (2021) after release; unit of "Max Drift = 50" not explained in the text read | Not convertible | Tolerates Doppler spread to ten times the tone spacing by design | [C]. [q65.f90](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/qra/q65/q65.f90), [WSJT-X Release Notes](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/Release_Notes.txt), [Q65 Quick-Start Guide](https://wsjt.sourceforge.io/Q65_Quick_Start.pdf) |
| SETI, physical maximum | Linear drift over minutes | 200 nHz (200 Hz/s at 1 GHz) from rotational and orbital accelerations; earlier maxima were chosen somewhat arbitrarily | 200 [derived: 2×10⁻⁷ s⁻¹ ÷ 10⁻⁹] | Cost linear in maximum drift; smearing begins at one frequency bin per time bin | [P]. [Sheikh et al. 2019](https://arxiv.org/abs/1910.01148) |
| SETI, quantile | Same | 99 % within ±53 nHz (5286 confirmed exoplanets) or ±0.44 nHz (simulated population); stated as not a physical limit; one simulated system reached about 10⁴ nHz | 53; 0.44 [derived, same unit change] | 200 nHz captures under 1 % more at about four times the cost | [P]. [Li et al. 2023](https://arxiv.org/abs/2311.01427) |
| SETI, searches as run | Incoherent dechirping | ±8.86 Hz/s in 1023 steps, from time-frequency resolution; ±4 Hz/s for consistency with past searches | Carrier not given | Efficiency 72.4 % mean; a coarser pipeline loses nothing only to 0.15 Hz/s and recovers about 4 % per channel at 4 Hz/s; a nominal S/N of 10 was really about 33 | [P]. [Margot et al. 2021](https://arxiv.org/abs/2011.05265), [Choza et al. 2024](https://arxiv.org/abs/2312.03943) |
| Continuous gravitational waves, hidden-Markov tracking | Frequency random walk, at most one bin of 1/(2·T_drift) per coherent step | T_drift from astrophysics (weeks for isolated pulsars, about 10 days for Sco X-1); glitches get a separate per-step probability | — | Sensitivity grows as (T_obs/T_drift)^(1/4) | [P]. [Suvorova et al. 2016](https://arxiv.org/abs/1606.02412) |
| Continuous gravitational waves, other searches | First derivative −10⁻⁸ to +10⁻⁹ Hz/s over 10 to 2048 Hz (all-sky); later trackers follow spin-down, unknown evolution, or phase and frequency jointly | No justification in the abstract | 1 at 10 Hz, 0.0049 at 2048 Hz [derived: 10⁻⁸ ÷ 10; 10⁻⁸ ÷ 2048] | Joint phase–frequency tracking: 1.5 times the sensitivity | [P], abstracts only. [Abbott et al. 2022](https://arxiv.org/abs/2201.00697), [Sun et al. 2018](https://arxiv.org/abs/1710.00460), [Bayley et al. 2019](https://arxiv.org/abs/1903.12614), [Melatos et al. 2021](https://arxiv.org/abs/2107.12822) |
| Pulsars | Constant acceleration, extended to constant jerk | Jerk helps when the observation spans 5 to 15 % of the orbit | — | Significantly longer run time | [P], abstracts only. [Andersen and Ransom 2018](https://arxiv.org/abs/1807.07900), [Ransom et al. 2002](https://arxiv.org/abs/astro-ph/0204349) |
| Deep space, Mars rover entry at 8.4 GHz | Open-loop search over frequency and rate | Per mission phase from predicted dynamics: ±100, ±800, ±300, ±100 Hz/s (cruise, entry, parachute, bridle); ±0.02 Hz/s landed; tracking ±7.5 to ±20 Hz/s | 11.9, 95, 35.7, 11.9; 0.0024; 0.89 to 2.4 [derived: Hz/s ÷ 8.4×10⁹ Hz] | Narrowing to tracking lowers the threshold by about 2 to 3 dB (elsewhere 1 to 2 dB) | [C]. [Satorius et al. 2003](https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf) |
| Satellite IoT links | Doppler-shift variation, handled by device pre-compensation | Set by orbit: GEO, LEO 600 km, LEO 1200 km | 0.045; 270; 130 | — | [S] SIM, Doppler not oscillator. [Draft 3GPP TR 36.763](https://www.3gpp.org/ftp/tsg_ran/WG1_RL1/TSGR1_104-e/Inbox/drafts/8.15/Draft%20TR%2036.763%20V0.0.2/DRAFT-For%20RAN1-104e-R1-2102256-TR%2036.763%20IoT%20NTN-v002-RAN1-RAN2.doc) |

Radar was not reviewed. GNSS and VLBI appear in the next section because they limit integration time and do not search over drift.

The statistics review draws three lessons. SETI moved from a physical maximum to a quantile for cost, and published the coverage it accepted. A nominal range is not a sensitivity claim until smearing and thresholds are measured. The hidden-Markov "one bin per step" rule is the nearest published analogue of a guarded rolling search, and its bound comes from a physical wander timescale with jumps handled apart.

### What the WSPR decoder does, and what the network data show

The census read the decoder in the [official repository](https://sourceforge.net/p/wsjt/wsjtx/ci/master/tree/lib/wsprd/wsprd.c).

- **Model and unit.** A linear change from −drift/2 at the first symbol to +drift/2 at the last, over 162 × 8192/12000 = 110.592 s. One drift unit is 1 Hz across that span, 9.04 mHz/s. User guides label the column Hz per minute; by the source reading one unit is 0.54 Hz/min.
- **Reporting.** Values are truncated toward zero. A reported magnitude of k means a true change of roughly k − 0.25 Hz or more. A signal found only in the third pass reports zero.
- **Censoring.** A change of more than about 4.5 Hz in 110.6 s, or far from linear, is usually not decoded. That edge is 40.7 mHz/s [derived: 4.5 ÷ 110.592]: 11.4 ppb/s on 3.5 MHz, 2.9 ppb/s on 14 MHz, 1.45 ppb/s on 28 MHz.

The census covers 176 million spots from four pre-chosen weeks of 2026. The transmitter's drift is the median across at least five receivers, and the receiver's is the median across at least five transmitters in one interval. Rates are carrier-referred.

| Band | Nonzero threshold | Transmitter side nonzero | Receiver side nonzero | Transmitter side, top bin |
| --- | ---: | ---: | ---: | ---: |
| 3.5 MHz | 1.9 ppb/s | 1.69 % | 0.066 % | 0.216 % at 9.5 ppb/s or more |
| 14 MHz | 0.48 ppb/s | 9.33 % | 1.18 % | 0.677 % at 2.4 ppb/s or more |
| 28 MHz | 0.24 ppb/s | 15.35 % | 2.62 % | 0.895 % at 1.2 ppb/s or more |

Transmitting moves the frequency five to twenty-five times more often than receiving. On 14 MHz, 98.8 % of receive intervals were below 0.48 ppb/s and 0.013 % reached 2.4 ppb/s. The data are censored above the search limit, survivorship-biased, a linear fit over 110.6 s that says nothing about shorter windows, and unlabelled by equipment, so no row maps to an oscillator class. The standards review reaches the same conclusion from the source alone: the WSPR range is a decoder choice and cannot bound real drift.

## What integration loses to uncorrected drift and wander

All figures are [review-derived] by the statistics review for idealised cases, not for the modem's detector.

### Linear drift

B = ḟ·T² is the frequency change over a coherent integration T in units of 1/T (rectangular window, best constant-frequency trial). W is the number of bins of width 1/Tc a tone walks across while short coherent segments are summed non-coherently in one fixed bin.

| Bins drifted | 0.25 | 0.5 | 1 | 1.5 | 2 | 3 | 4 | 6 | 8 | 16 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Coherent sum, loss in dB (B) | 0.015 | 0.06 | 0.24 | 0.54 | 0.97 | 2.2 | 4.0 | 5.8 | 7.6 | 10.5 |
| Non-coherent fixed-bin sum, loss in dB (W) | 0.07 | 0.29 | 1.1 | — | 3.5 | — | 6.2 | — | 9.1 | 12.1 |

For small B the coherent power loss is π²·B²/180. The non-coherent figure is mean retained signal power; its effect on detection SNR depends on the combining law. In incoherent dechirping, no loss occurs up to ḟ = Δf/ΔT, and beyond it efficiency falls roughly as the inverse of the excess [P] ([Margot et al. 2021](https://arxiv.org/abs/2011.05265)).

### Random frequency wander

u = 2π·ν0·T·σy(T) in radians. Monte Carlo rows use 400 trials per point; the bracket is the 10 % quantile loss.

| u, rad | 0.5 | 1 | 2 | 4 | 8 |
| --- | ---: | ---: | ---: | ---: | ---: |
| White FM, no frequency re-fit, dB | 0.18 | 0.69 | 2.46 | 6.6 | — |
| White FM, best constant-frequency trial, dB | 0.09 (0.15) | 0.30 (0.51) | 1.1 (2.1) | 3.6 (5.4) | — |
| Random-walk FM, best constant-frequency trial, dB | 0.03 (0.05) | 0.05 (0.10) | 0.14 (0.31) | 0.44 (1.0) | 1.6 (4.4) |

- **White FM closed form:** ⟨C²⟩ = 2·(e^(−x) + x − 1)/x² with x = u²/2. It follows from the VLBI coherence function ⟨C²(T)⟩ = (2/T)·∫₀ᵀ (1 − τ/T)·exp{−π²·ν0²·τ²·[σy²(τ) + σy²(2τ) + σy²(4τ) + …]} dτ, reproduced second-hand in [Doeleman et al. 2011](https://arxiv.org/abs/1106.0021) and [Chen et al. 2026](https://arxiv.org/abs/2609.09886) [P]. The latter reports clock-limited coherence of 0.96 at 10 s and 0.85 at 20 s at 685 GHz.
- **Random frequency walk costs little once frequency is searched.** The unfitted curvature costs, not the total phase wander. The one-radian rule u ≈ 1 is recalled by the reviewer and stated by no opened source; it stays roughly right for white FM.
- **Field check.** A GNSS prototype with 10 s coherent integration states a conservative bound of an Allan figure much smaller than 3.2×10⁻¹¹ at 10 s (u = π at 1575.42 MHz), uses an OCXO near 10⁻¹¹ (u ≈ 1) and measures losses "well below 1 dB" [C] ([Pany et al. 2009](https://www.insidegnss.com/auto/novdec09-wp.pdf)).
- **Chord model.** With exact end frequencies and a straight line between, pure random-walk FM leaves an RMS end-of-segment phase error of π·ν0·L·σy(L) rad over a segment of length L.
- **Search size.** The only opened threshold cost is 1 to 3 dB between a wide acquisition search and a narrow tracking search [C] ([Satorius et al. 2003](https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf)). Smearing at the edge of a coarse rate grid can be far larger.

Not simulated: flicker FM, drift combined with noise, and the loss under a best linear-drift trial.

## Why the rate depends on the window, and what that means for a single rate limit

1. **Noise has no single rate.** The RMS secant rate √2·σy(τ)/τ changes by 7.7 to 465 between 1 s and 60 s. Only a straight-line drift has one rate.
2. **An instantaneous slope does not exist for the standard noise models.** A hard bound on df/dt can describe only a band-limited or deterministic component, or a secant at a declared aperture with a stated exceedance probability.
3. **Peak statistics grow with the record.** MTIE is not theoretically bounded under linear drift [S] ([ITU-T G.810](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.810-199608-I!!PDF-E&type=items)), and the simulated random-walk maximum grows roughly as √(2·ln(T/τ)).
4. **Thermal rate and thermal excursion have different causes.** Rate is slope times temperature ramp; excursion is set by the temperature range. The measured cubic gives zero drift for half of a ramp-and-hold cycle and its highest rate at the temperature extremes. The standards review notes that a single rate hides both facts.
5. **A saturating thermal response is steepest at onset,** so a secant over a time near the thermal time constant understates the onset rate. The statistics review marks this as a generic property, not a finding from an opened source.
6. **The static band stops a sustained rate.** Two ±0.5 ppm TCXOs slewing oppositely leave their band after about 241 s at 8.3 ppb/s and 2000 s at 1.0 ppb/s [review-derived]. The standards review concludes that over longer integrations the static band, not the rate, is the binding constraint.

The standards tables show the same pattern, on this note's reading: where drift is constrained at all it is usually as an excursion over a window, and the equivalent rate falls as the window lengthens (PRTC-A 0.56 ppb/s over 10 s against 0.0027 over 273 s; Sigfox 34.6 ppb/s for 320 ms against 22.2 for 1.76 s).

The statistics review's conclusions on the present scheme:

- **A single Lipschitz rate per class and environment can only be justified thermally.** It ties rate to static tolerance although different things set them. A class with a wide tolerance and a small local temperature coefficient is over-bounded, and the reverse case under-bounded.
- **An excursion mask over lag fits a guarded rolling search more directly than a single rate,** because the search constrains the change across each segment. One shape consistent with the sources is the smaller of a rate-limited term and a saturating thermal term, plus a noise term at the same lag with stated coverage. This is the review's construction and has no published validation.
- **The noise term** can use 5.5 to 6.3 times σy(τ) until measured quantiles exist, labelled as theoretical. A quantile needs its coverage, aperture, bandwidth, population and the receiver's action in the excluded tail, and a search range needs the retained signal fraction at its edge.
- **The mask has costs:** more parameters, no theoretical bound under drift, and a statistic no standard defines.
- **No definition is validated.** None of the review's six candidates has been tested against field data for these oscillator classes, and the literature supports no single one for all classes. Still open: which statistic carries the bound, what coverage suits a default, how two oscillators combine, and which noise type dominates at the search's apertures.

One observation from the declared figures [derived]. A Lipschitz bound is the mask E(τ) = S·τ with no ceiling: the TCXO "rapid" 8.3 ppb/s admits 8.3 × 600 = 4980 ppb over ten minutes, 2.5 times the 2000 ppb full pairwise span of two ±0.5 ppm parts. The GPS-disciplined classes already carry a ceiling, the ±0.1 ppb locked envelope. Taken as a 0.2 ppb full span on the pairwise offset (this note's assumption), it makes the rate limit bind only for lags under 0.2 ppb ÷ S: 30 s at 0.0067 ppb/s and 0.5 s at 0.4 ppb/s.

## Steps and jumps lie outside any rate limit

A step has unbounded slew. Every treatment the statistics review found uses a separate mechanism.

- **Metrology partitions the record.** SP 1065 treats frequency jumps as non-stationarity, splits the data and flags outliers by median absolute deviation [S] ([NIST SP 1065](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf)).
- **Clock models add jumps explicitly,** at deterministic epochs; random epochs are left for future study [P] ([Zucca and Tavella 2015](https://arxiv.org/abs/1506.01080)).
- **Trackers add a jump probability** with a maximum size, separate from the wander bound [P] ([Suvorova et al. 2016](https://arxiv.org/abs/1606.02412)).
- **Deep-space reception reacquires** and runs the tracker backwards over recorded data [C] ([Satorius et al. 2003](https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf)).
- **Telecom masks carry a separate phase-jump constant:** 120 ns in G.813 Option 1 holdover, 1000 ns in G.8262 Option 2 [S].

A variance dilutes a rare step (J²/(2M)) and a maximum does not. GPS-disciplined clocks step by multiples of 100 ns under ±20 °C chamber steps and take hours to return, and one design steers at up to 3 ppb/s; the standards review notes that the declared GPSDO ranges do not cover pull-in, re-lock or loop ramping. Drift rate itself can step: "clock drift is more likely to suddenly increase in magnitude (due to a sudden change in ambient temperature causing a ramp in crystal temperature)" than to stop suddenly [S] ASM ([McCall, April 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Clocks-Normative-Requirements-Testing-0423-v04.pdf)). No opened source gives jump rates, jump sizes or micro-jump specifications for crystal oscillators, and no opened model combines noise, thermal transients and jumps.

## How the standards review judges the declared allowances

Allowances are pairwise, in ppb/s, for steady room / indoor HVAC / rapid thermal change. Comparisons are [review-derived]; sources are in the tables above. The review calls these tests of the allowances, not a defence of them. The statistics review judges the form of the allowance (a single rate), not its figures; its verdict is in the window section above. The overall choice of allowances is left to a later note.

| Allowance | Verdict | Evidence |
| --- | --- | --- |
| Free-running ±200 ppm crystal, steady 3.3 | Not contradicted, probably conservative | The one room measurement is 0.2 at most (0.4 for an opposed pair), about 8 times lower. MPEG-2 requires 2.78 of one clock. Support is one router in one laboratory. |
| Same, HVAC 13 | Adequate for an AT-cut near room temperature at telecom-style ramps; untested | Equals 1.25 °C/min at each of two 0.31 ppm/°C crystals. At 0.5 °C/min an opposed pair gives 5.2 (0.31 ppm/°C) or 16.7 (1 ppm/°C, about 30 % over). No opened source measures crystal temperature ramps under HVAC cycling. |
| Same, rapid 67 | A reasonable ceiling for a PC or sound card with no keyed heat source; not a ceiling near a transmitter amplifier or for equipment moved between environments | Equals 6.5 °C/min at each crystal, thirteen times the telecom example ramp. Exceeded by 87 (beside an amplifier, first 2 s) and by 128 and 560 (25 °C/min chamber ramp at room temperature and at −40 °C). |
| Cheap SSB radio crystal, 2.7 / 13 / 27 | Plausible in scale, unverified in substance | No source gives a rate for such a radio. LoRa-module analogue, one-sided, first 2 s at 30 mW: 11 to 33 isolated, 22 to 87 not. WSPR decodes only within 5.1 (7 MHz) or 1.3 (28 MHz), which does not show the allowances are too large because faster drifters are discarded. Missing: a measured key-down drift curve. |
| ±0.5 ppm TCXO transceiver, steady 0.33 | Marginal immediately after a long transmission, otherwise not contradicted | One TCXO transceiver recovered at 0.17 to 0.24 initially, single-ended. |
| Same, HVAC 1.0 | Depends on the unspecified slope of the radio's TCXO | A 100 ppb/°C quartz TCXO gives 1.67 for an opposed pair at 0.5 °C/min; the allowance equals 0.3 °C/min at each. A 15 ppb/°C MEMS part gives 0.25. Taking 100 ppb/°C for a ±0.5 ppm quartz part is an assumption by analogy. |
| Same, rapid 8.3 | Not demonstrated safe for a compact keyed radio | Equals 2.5 °C/min at each of two 100 ppb/°C parts. The only self-heating evidence is an upper reading of below 21.9. |
| GPS-disciplined XO 0.0067 / 0.1 / 0.4; TCXO 0.0033 / 0.05 / 0.2; OCXO 0.0017 / 0.01 / 0.05, inside ±0.1 ppb | The ranges bracket the telecom requirement and look reasonable for steady lock; they do not cover pull-in, re-lock or loop ramping, and are untested against a thermal step on a hobby-grade GPSDO | Low ends are of the order of PRTC-A over 100 to 273 s (0.0105 to 0.0027). High ends are 5 to 150 times looser than that, and 7.5, 15 and 60 times below the 3 ppb/s steering ceiling. Chamber steps disturb locked units for hours. |

The review adds that the three columns are in effect three assumed ramp rates, and that the evidence to test them is a temperature-at-the-crystal measurement no opened standard supplies. Requirements are limits placed on equipment, not measurements of typical behaviour. Every correction since 2009 for ordinary crystals in ordinary rooms points the same way, to real rates far below standard budgets; the corrections in the other direction concern self-heating in small transmitters and disciplined clocks under temperature steps.

## Where sources disagree

- **A tenfold misprint of the MPEG-2 figure.** The 2005 survey slide prints "0.000278 ppm/s"; 75×10⁻³ Hz/s at 27 MHz is 0.00278 ppm/s. The NTSC and PAL conversions on the same slide are correct ([Garner 2005](https://www.ieee802.org/3/re_study/public/200505/garner_1_rev1_0505.pdf)).
- **60802 requirement against its own group's evidence.** 1 to 3 ppm/s required; 0.0002 ppm/s measured in a laboratory; the budget called "conservative" by the crystal industry and "inconsistent with this contributor's experience in real systems" by a timing-chip engineer. A clock at the 60802 limit exceeds the 802.1AS Annex B mask by about 10 at 0.05 s and more than 1000 at 10 s.
- **Model against model at 25 °C/min.** A parabolic model gives about 2.7 ppm/s and a measured cubic 0.56 ppm/s; the factor of five comes from the assumed curve at −40 °C ([Garner, December 2020](https://www.ieee802.org/1/files/public/docs2020/60802-garner-temp-freqoffset-freqdrift-plots-1220-v00.pdf)).
- **A simulation below its own requirement.** With a half-sinusoid ramp the 60802 profile gives 0.76 ppm/s, under the 1 ppm/s it is meant to exercise.
- **The reviews describe the 60802 profile differently.** The statistics review reads the June 2023 contribution as −20 to +85 °C (peak 1.32 °C/s); the standards review reads the July 2023 contribution as −40 to +85 °C (peak 1.57 °C/s). The inputs do not say whether the documents differ.
- **LoRa tolerance.** One bench test found "only 2 Hz/s were tolerable" against 4.5 Hz/s predicted (2.4 against 5.4 ppb/s at 830 MHz). An unopened study reported 4.94 and 0.33 ppm/s at 434 MHz, which the first "couldn't" confirm ([Hofmann et al. 2021](https://arxiv.org/abs/2101.06016)).
- **"Never specified" against one datasheet.** The 2021 industry statement and the SiT5357 dynamic-rate rows differ at the margin: a ppb/s parameter exists for one class of MEMS TCXO at one slow ramp.
- **A stability figure with a rate unit.** The TXC datasheet prints "Short Term Frequency Stability Tau=1 sec 0.1 ppb/s"; the standards review does not use it as a drift rate.
- **Sigfox wording.** ST writes that certification "requests a drift minimum"; the review reads this as a maximum.
- **WSPR unit and range.** Hz per minute in user guides against Hz per 110.592 s in the source. The statistics review left this open; the census adopts the source reading. The reviews quote ±4 Hz and the census an edge near 4.5 Hz (2.6 against 2.9 ppb/s at 14 MHz).
- **The one-radian rule against field results.** With frequency re-fit and red FM noise the usable coherent time is longer than the rule gives.
- **SETI maximum against SETI quantile,** and nominal range against measured sensitivity (a threshold understated by a factor of about 3.3).
- **Evidence class.** The 60802 contributions are [C] in the statistics review and [S] in the standards review.

## Later evidence, and smaller inconsistencies left in the reviews

This section was added after the note was written, from the gap-closing
[recent-literature review](reviews/review-recent-literature-thermal-dynamics-and-device-drift.md)
and from the writer's own list of inconsistencies.

- **The recalled cellular-IoT figure is now traced.** 3GPP TR 45.820 V13.1.0,
  Annex C, Table C.1 gives `F_drift_active` 0.025 ppm/s during uplink
  (22.5 Hz/s at 900 MHz, 25 ppb/s) and `F_drift_inactive` 0.010 ppm/s when
  idle (9 Hz/s, 10 ppb/s). It is a simulation assumption and the report cites
  no measurement behind it. The entry under "Limits" that calls it unverified
  is superseded on the figure and stands on its evidential weight.
- **The LoRa study that had not been opened has been read.** Doroshkin et al.
  2019 measured receiver tolerance to a frequency ramp, not oscillator drift:
  0.33 ppm/s at SF12/125 kHz, 4.94 ppm/s at SF11/250 kHz, 2.1 ppm/s at SF7
  with low-data-rate optimisation off and about 150 ppm/s with it on, on one
  434 MHz chip. That is 1.5 to 8.2 times the manufacturer's formula and 137
  times the 2.4 ppb/s another bench test found tolerable. Chips, settings and
  pass criteria differ, and the disagreement is unresolved.
- **A reason for the 1 to 3 ppm/s industrial-network limits.** A telecom
  requirement of ±0.1 ppm held during temperature ramps of 1 °C/s is quoted in
  a 2016 circuits-conference paper. Nothing measured in the gap-closing review
  comes within a factor of six of 1 ppm/s.
- **A primary steering limit.** The gap-closing
  [GPSDO review](reviews/review-gpsdo-tcxo-xo-pairs-and-thermal.md) found one
  receiver family's own documentation allowing up to 30 ppb/s of deliberate
  frequency steering, with 80–100 ppb of deliberate offset during a phase
  correction. The 3 ppb/s steering limit quoted in this note for another
  receiver (the Septentrio mosaic-T, via SparkFun's restatement of its
  manual) remains a secondary-source figure. The GPSDO review found no
  primary document for it, suggests it may be a transcription of 30 ppb/s,
  and judges it unsupported. This note keeps it, labelled secondary, because
  the 30 ppb/s figure belongs to a different receiver family and the mosaic-T
  manual was not opened, so neither reading is confirmed.
- **Faster transmit self-heating figures.** The
  [recent-literature review](reviews/review-recent-literature-thermal-dynamics-and-device-drift.md)
  carries patent figures of about 125 and 150 ppb/s in the first second for a
  crystal near an amplifier at about 22 dBm, above the 21.9–87.4 ppb/s
  vendor measurement at +15 dBm. They are design figures, not measurements.
- **No field statistics were found** in the second round either: no
  distribution, quantile or HVAC-related bump in a stability curve for a
  crystal reference.
- **Smaller inconsistencies inside the reviews**, left as the reviews have
  them:
  - The standards review's takeaway gives the LoRa mean tolerance as "about
    60 to 110 ppb/s"; its body and script give 67 to 111.
  - An AT-cut crystal at 25 °C/min is 128 ppb/s in the standards review's
    table (slope at 25 °C) and 130 in its script (slope at 27.9 °C).
  - The statistics review lists ITU-T G.811, G.812 and G.8262 as not opened;
    the standards review opened them. The standards review's gap "no source
    giving the distribution of WSPR drift values" is superseded by the census.
  - The statistics review's takeaway attributes a ±4 Hz/s search range to
    "Breakthrough Listen"; its cited finding attributes it to Choza et al.
    without that name.
  - One Mars-rover report gives a threshold cost of "2–3 dB (elsewhere
    1–2 dB)"; the review summarises it as 1 to 3 dB.
  - The standards review's conversion script uses a ±50 ppm thermal span for
    the free-running class, not its ±200 ppm label, and calls the SSB class
    ±20 ppm.
  - The Sigfox carriers (868.13 and 902.2 MHz) are the review's assumption.
    The small TCXO transceiver's test carrier is not stated in its source, so
    its recovery rate after transmitting is 0.24 or 0.17 ppb/s.
  - Neither review judges the ±0.1 ppb locked envelope of the disciplined
    classes. The planner's registry holds it as a pairwise figure; the
    [GPS-disciplined references note](32-gps-disciplined-references.md) and
    the [allowances note](50-allowances-against-the-evidence.md) judge it.

## What was not found

- An explicit 3GPP oscillator drift-rate assumption, any chipset vendor's numeric limit on reference drift rate, or any regulatory drift-rate limit for HF transmitters.
- A drift-rate figure or key-down drift curve for a crystal-referenced SSB transceiver.
- A measured drift-rate distribution for PC or sound-card clocks under indoor temperature cycling, or any 2018 to 2026 peer-reviewed campaign on crystals or TCXOs under such cycling. The standards review calls this the evidence most relevant to the "indoor HVAC" column.
- A locked-GPSDO frequency-rate figure under thermal disturbance.
- A quantified thermal-transient (dT/dt) effect in AT-cut resonators. If it is significant, slope-times-ramp products understate drift during fast ramps.
- The origin of the MPEG-2 limit.
- Tabulated quantiles of the maximum frequency change over N windows for flicker or random-walk FM oscillators; the flicker case was not simulated either.
- A standard that defines a percentile maximum of the two-sample frequency step.
- A source that quantifies how much a minute-scale secant understates second-scale peak rates for a specific oscillator class.
- Jump rates or size distributions for the oscillator classes in question.
- A comparison of a hard-bound search with a quantile-bound search, or of the six candidate definitions, on common data.
- Anything on radar coherent processing, GNSS Doppler-rate acquisition or track-before-detect; these could not be searched and nothing is claimed.
- From the census: any class-resolved figure, any worst case, any rate over a window shorter than 110.6 s.

## Limits of this note

- **Inputs only.** No source was reopened and no identifier rechecked. URLs are copied from the inputs; DOIs and read status are in the reviews' registers.
- **The web-search allowance ran out during both reviews.** The statistics review completed sixteen searches and had three more refused. The standards review records the shared budget of 200 searches exhausted during its third round. Later evidence came from addresses already known, which biases coverage towards metrology, telecom timing, SETI, continuous waves and WSJT-X and away from GNSS acquisition, radar, track-before-detect, LPWAN and cellular.
- **Not reached by the statistics review** (full list in its last section, "Source register, identifier verification and not-accessed list"): IEEE Std 1139; the Thompson, Moran and Swenson chapter and Rogers and Moran 1981; extreme-value theory for Gaussian processes and Wiener increments; dynamic Allan variance and jump-detection papers; power-law noise generators; GNSS long-coherent-integration papers; frequency-line trackers; EbNaut documentation and the WSPR 2.0 user guide; radar texts.
- **Not reached by the standards review** (full table in its section 8, "Gaps"): 3GPP TR 45.820, TS 36.101 and the contributions behind the uplink gap; the Sigfox radio specification; Semtech datasheets; Telcordia GR-1244-CORE and GR-253-CORE; IEEE 802.1AS-2020 and the published IEC/IEEE 60802; MIL-PRF-55310, IEC 60679-1, IEEE 1193 and AEC-Q200; Vig's quartz tutorial; the Septentrio manual; GNSS chipset manuals; AES, SMPTE, USB, IEEE 802.3 and 802.11 texts; TETRA, DMR, P25, Weightless and DASH7.
- **Second-hand figures.** The Sigfox limits, the 3 ppb/s steering limit, the 60802 limits (from contributions quoting drafts 1.1 and 2.1), the Semtech drift curves, the analogue-video limits and the coherence integral are restatements. Whether the published 60802 text kept 1 ppm/s was not verified.
- **Recollections are not evidence.** The one-radian rule and a recalled TR 45.820 drift assumption of the order of ±22.5 Hz/s are unverified.
- **Reading method.** Several PDFs were read through text extraction that drops equation symbols. The statistics review read WSJT-X source through a summarising tool from an unpinned unofficial mirror; line-level detail needs rechecking before use.
- **Theoretical values.** Every [review-derived] statistical figure is for an idealised model, from 400 to 4000 Monte Carlo trials where simulated.
- **No class-resolved hardware evidence.** The statistics review measured no hardware, the standards review's measurements are single units or analogues, and the census cannot separate classes. Companion reviews in `reviews/` were not read for this note.

## Sources by kind

**Standards, recommendations and regulations** [S]

- ITU-R: [ITU-R TF.538-4](https://www.itu.int/dms_pubrec/itu-r/rec/tf/R-REC-TF.538-4-201707-I!!PDF-E.pdf); [Rec. ITU-R SM.1045-1 (07/1997)](https://www.itu.int/dms_pubrec/itu-r/rec/sm/R-REC-SM.1045-1-199707-I!!PDF-E.pdf).
- ITU-T: [ITU-T G.810](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.810-199608-I!!PDF-E&type=items); [ITU-T G.811 (09/1997), clauses 5 and 6](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.811-199709-I!!PDF-E&type=items); [ITU-T G.812](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.812-200406-S!!PDF-E&type=items); [ITU-T G.813](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items); [ITU-T G.8260 (03/2020)](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8260-202003-S!!PDF-E&type=items); [ITU-T G.8262](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8262-202410-I!!PDF-E&type=items); [ITU-T G.8262.1 (11/2022)](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8262.1-202211-S!!PDF-E&type=items); [ITU-T G.8272](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8272-201811-S!!PDF-E&type=items); [ITU-T G.8273 (03/2018), Appendix I](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8273-201803-S!!PDF-E&type=items); [ITU-T H.222.0](https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-H.222.0-201703-S!!PDF-E&type=items).
- ETSI and 3GPP: [ETSI TS 136 211](https://www.etsi.org/deliver/etsi_ts/136200_136299/136211/14.02.00_60/ts_136211v140200p.pdf); [ETSI TS 136 104 V13.7.0, clause 6.5.1](https://www.etsi.org/deliver/etsi_ts/136100_136199/136104/13.07.00_60/ts_136104v130700p.pdf); [ETSI TS 145 010](https://www.etsi.org/deliver/etsi_ts/145000_145099/145010/13.00.00_60/ts_145010v130000p.pdf); [ETSI EN 300 175-2](https://www.etsi.org/deliver/etsi_en/300100_300199/30017502/01.04.02_30/en_30017502v010402v.pdf); [Draft 3GPP TR 36.763](https://www.3gpp.org/ftp/tsg_ran/WG1_RL1/TSGR1_104-e/Inbox/drafts/8.15/Draft%20TR%2036.763%20V0.0.2/DRAFT-For%20RAN1-104e-R1-2102256-TR%2036.763%20IoT%20NTN-v002-RAN1-RAN2.doc).
- Other: [Bluetooth Core 5.4](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-54/out/en/low-energy-controller/physical-layer-specification.html); [RFC 5905](https://www.rfc-editor.org/rfc/rfc5905.txt); [IETF draft-zuniga-lpwan-sigfox-system-description-04, section 5.1.1](https://datatracker.ietf.org/doc/html/draft-zuniga-lpwan-sigfox-system-description-04); [EBU Tech 3250](https://tech.ebu.ch/docs/tech/tech3250.pdf); [47 CFR 2.1055](https://www.law.cornell.edu/cfr/text/47/2.1055); [NIST SP 1065](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf) (handbook).

**Standards-body working-group contributions** ([S] in the standards review, [C] in the statistics review)

- IEEE 802.1 and IEC/IEEE 60802: [Cosart and Garner 2009](https://www.ieee802.org/1/files/public/docs2009/as-cosart-wander-tdev-measurements-1109-v01.pdf); [Garner, January 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-garner-comparison-of-802-1AS-AnnexB-and-P60802-clock-stability-0120-v02.pdf); [Woods 2020](https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-woods-ClockModel-1220-v03.pdf); [Garner, December 2020](https://www.ieee802.org/1/files/public/docs2020/60802-garner-temp-freqoffset-freqdrift-plots-1220-v00.pdf); [McCormick 2021](https://www.ieee802.org/1/files/public/docs2021/60802-McCormick-Osc-Stability-0221-v01.pdf); [Garner, March 2021](https://www.ieee802.org/1/files/public/docs2021/60802-garner-temp-freqoffset-plots-based-on-new-freq-stabil-data-0321-v00.pdf); [Hantel 2021](https://grouper.ieee.org/groups/802/1/files/public/docs2021/60802-Hantel-Sync-Temperature-Rates-0721-v01.pdf); [Steindl 2021](https://grouper.ieee.org/groups/802/1/files/public/docs2021/60802-Steindl-ClockTarget-and-ClockSource-1121-v05.pdf); [McCall and Stanton 2022](https://grouper.ieee.org/groups/802/1/files/public/docs2022/60802-McCall-Stanton-Time-Sync-Error-Model-and-Analysis-0322-v01.pdf); [McCall, April 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Clocks-Normative-Requirements-Testing-0423-v04.pdf); [McCall, June 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Time-Sync-Simulation-Configuration-NRR-RR-Algorithms-0623-v03.pdf); [McCall, July 2023](https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Monte-Carlo-Sim-with-RR-NRR-Drift-Tracking-Comp-Results-Part-2-0723-v02.pdf); [Garner, January 2024](https://grouper.ieee.org/groups/802/1/files/public/docs2024/60802-garner-error-generation-time-series-simulation-results--0124-v01.pdf).
- IEEE 802.3 Residential Ethernet study group: [Garner 2005](https://www.ieee802.org/3/re_study/public/200505/garner_1_rev1_0505.pdf).

**Peer-reviewed papers and preprints** [P]

- Stability statistics and clock models: [Rubiola and Vernotte 2023](https://arxiv.org/abs/2201.07109); [Bregni and Tavella 1997](https://bregni.faculty.polimi.it/papers/icc97_44_6.pdf); [Zucca and Tavella 2015](https://arxiv.org/abs/1506.01080).
- Coherence and timing measurements: [Doeleman et al. 2011](https://arxiv.org/abs/1106.0021); [Chen et al. 2026](https://arxiv.org/abs/2609.09886); [Novick, Clark and Matsakis 2023](https://tf.nist.gov/general/pdf/3226.pdf).
- SETI: [Sheikh et al. 2019](https://arxiv.org/abs/1910.01148); [Li et al. 2023](https://arxiv.org/abs/2311.01427); [Margot et al. 2021](https://arxiv.org/abs/2011.05265); [Choza et al. 2024](https://arxiv.org/abs/2312.03943).
- Continuous gravitational waves and pulsars: [Suvorova et al. 2016](https://arxiv.org/abs/1606.02412); abstracts only: [Sun et al. 2018](https://arxiv.org/abs/1710.00460), [Bayley et al. 2019](https://arxiv.org/abs/1903.12614), [Melatos et al. 2021](https://arxiv.org/abs/2107.12822), [Abbott et al. 2022](https://arxiv.org/abs/2201.00697), [Andersen and Ransom 2018](https://arxiv.org/abs/1807.07900), [Ransom et al. 2002](https://arxiv.org/abs/astro-ph/0204349).
- LPWAN: [Hofmann et al. 2021](https://arxiv.org/abs/2101.06016) (preprint).

**Manufacturer datasheets, application notes and patents** [M]

- [Semtech AN1200.37](https://cdn.sparkfun.com/assets/f/f/b/4/2/SX1262_AN-Recommendations_for_Best_Performance.pdf); [ST AN5646](https://www.st.com/resource/en/application_note/an5646-how-to-select-a-32-mhz-hse-oscillator-for-stm32wl5xex-mcus-stmicroelectronics.pdf); [u-blox UBX-21003407 R03 (2021), section 2.2](https://content.u-blox.com/sites/default/files/NEO-TCXO-to-Crystal-MigrationGuide_AppNote_UBX-21003407.pdf).
- [SiT5357](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/7159/SiT5357-datasheet.pdf); [SiT5155](https://www.sitime.com/products/ultrastable-mhz-super-tcxos/super-tcxos/sit5155); [TXC 7N19471003](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/5039/7N19471003.pdf); [SiTime AN10063](https://www.sitime.com/node/25261); [SiTime Epoch FAQ](https://www.sitime.com/sites/default/files/pdfs/Epoch-Platform-FAQ.pdf); [Kyocera KT2520](https://mouser.com/datasheet/2/40/KYOCERA_kt2520_e-3181468.pdf); [CTS 579](https://www.ctscorp.com/wp-content/uploads/579.pdf); [Microchip TX-552](https://www.rfmw.com/datasheets/microchip/TX-552.pdf).
- Patent: [Sony US10999043B2](https://patents.google.com/patent/US10999043B2/en).

**Community and institutional documentation, technical reports and source code** [C]

- WSJT-X: [FST4 Quick-Start Guide](https://wsjt.sourceforge.io/FST4_Quick_Start.pdf); [Q65 Quick-Start Guide](https://wsjt.sourceforge.io/Q65_Quick_Start.pdf); [WSJT-X 2.7.0 User Guide](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.pdf); [wsprd.c, WSJT-X source](https://sourceforge.net/p/wsjt/wsjtx/ci/master/tree/lib/wsprd/wsprd.c?format=raw); unofficial mirror: [wsprd.c](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/wsprd/wsprd.c), [fst4_decode.f90](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/fst4_decode.f90), [q65.f90](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/qra/q65/q65.f90), [WSJT-X Release Notes](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/Release_Notes.txt), [WSJT-X protocols.adoc](https://raw.githubusercontent.com/saitohirga/WSJT-X/master/doc/user_guide/en/protocols.adoc).
- Reports and articles: [Satorius et al. 2003](https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf); [Pany et al. 2009](https://www.insidegnss.com/auto/novdec09-wp.pdf); [Griffiths et al. 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf).
- Product and software documentation: [SparkFun GNSSDO documentation](https://docs.sparkfun.com/SparkFun_GNSSDO/oscillator/); [NTP FAQ](http://www.ntp.org/ntpfaq/NTP-s-sw-clocks-quality/); [chrony.conf](https://chrony-project.org/doc/4.5/chrony.conf.html).
- Encyclopaedia summaries: [Rice's formula](https://en.wikipedia.org/wiki/Rice%27s_formula); [Wiener process](https://en.wikipedia.org/wiki/Wiener_process).

**Project material**

- [Statistics review](reviews/review-stability-statistics-and-drift-search.md) and its script output [drift_statistics_checks.out.txt](../../../_appraisal/oscillator/Fable-5.2/literature-checks/drift_statistics_checks.out.txt).
- [Standards review](reviews/review-standards-and-system-drift-requirements.md) and its script output [standards_drift_rate_conversions.out.txt](../../../_appraisal/oscillator/Fable-5.2/literature-checks/standards_drift_rate_conversions.out.txt).
- [WSPR drift census](../../../_appraisal/oscillator/Fable-5.2/wspr-drift/README.md), which reads the decoder in the [official repository](https://sourceforge.net/p/wsjt/wsjtx/ci/master/tree/lib/wsprd/wsprd.c) and queries the public database at [wspr.live](https://wspr.live/).
