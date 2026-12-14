# Background radio noise on amateur bands

**Moderately rural baseline · 1.8–420 MHz**  
Technical research report | Revision 2 | 13 December 2026

## 1. Executive summary

This report replaces the earlier pessimistic residential upper envelope with a nominal, moderately rural external noise model for amateur-band link-budget calculations. The intent is to characterize the physical background while a band is usable, not to include reliability, fading or implementation allowances in the background itself. The revised numbers are retained from the preceding analysis; this report audits their physical plausibility and documents the empirical evidence.

**Recommended external noise spectral density (PSD), dBm/Hz.** A less-negative value represents more noise.

| MHz | Band | Region | ITU rural [1] | Recommended | Previous upper | Reduction (dB) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1.8 | 160 m | MF | −113.9 | **−108** | −85 | 23 |
| 3.5 | 80 m | HF | −121.9 | **−118** | −95 | 23 |
| 5.3 | 60 m | HF | −126.9 | **−124** | −100 | 24 |
| 7 | 40 m | HF | −130.2 | **−127** | −105 | 22 |
| 10.1 | 30 m | HF | −134.6 | **−132** | −110 | 22 |
| 14 | 20 m | HF | −138.5 | **−137** | −115 | 22 |
| 18 | 17 m | HF | −141.6 | **−140** | −120 | 20 |
| 21 | 15 m | HF | −143.4 | **−143** | −120 | 23 |
| 24 | 12 m | HF | −145.0 | **−144** | −125 | 19 |
| 28 | 10 m | HF | −146.9 | **−146** | −125 | 21 |
| 50 | 6 m | VHF | −153.9 | **−153** | −135 | 18 |
| 144 | 2 m | VHF | −166.6 | **−165** | −150 | 15 |
| 420 | 70 cm | UHF | — | **−173** | −160 | 13 |

The new baseline is 13–24 dB below the earlier envelope (18–24 dB through 50 MHz). At 1.8 MHz the reduction is 23 dB: −108 dBm/Hz gives −74.2 dBm in 2.4 kHz instead of −51.2 dBm. The old envelope is retained for comparison only, not as a default or as a validated percentile.

**Scope:** reasonably efficient outdoor receiving antenna, moderate rural development, ordinary usable propagation, no dominant interference or nearby severe lightning. Diffuse weak emissions and natural noise are part of the intended background; no separate quantified open-band transmission increment is assumed. Values are nominal engineering selections, not measured medians for all locations or hard upper bounds.

**Reading guide:** Sections 2–3 cover reference planes, ITU models and the peer-reviewed HF campaign; Sections 4–5 provide an explicit physical audit and VHF/UHF evidence; Sections 6–8 cover bandwidth, receiver noise and reliability; Sections 9–10 contain validation, limitations, references and portable data.

## 2. Physical definitions and established models

![Figure 1. Revised rural baseline compared with the previous envelope, ITU rural median, empirical fit and thermal reference.](rural_noise_figures/01_rural_baseline.png)

*Figure 1. Calculated and selected values, not a measured spectrum. Log frequency axis. Model curves stop within their applicable ranges; lines between band points guide the eye.* [1, 2]

### 2.1 Noise factor and reference plane

Available mean noise power per hertz from a matched antenna with effective temperature Tₐ is kTₐ W/Hz. The Boltzmann constant k = 1.380649 × 10⁻²³ J/K and reference temperature T₀ = 290 K give 10 log₁₀(1000kT₀) = −173.98 dBm/Hz (rounded to −174 throughout). External noise factor fₐ = Tₐ/T₀; its logarithmic form Fₐ = 10 log₁₀(fₐ). Thus:

`N = −174 + Fₐ` (dBm/Hz)

`Tₐ = 290 × 10^((N + 174)/10)` (K, rounded reference)

`Ntotal = 10 log₁₀(Σ 10^(Nᵢ/10))` (independent powers in dBm/Hz)

The reference plane is the available noise at the antenna terminals. Noise temperature depends on antenna efficiency, pattern, polarization and sky/ground coupling. The 290 K reference is not an inevitable extra noise component or an absolute lower bound. A cold-sky antenna may have a lower temperature.

### 2.2 ITU-R and modern empirical coefficients

For frequency f in MHz, outdoor median man-made noise is parameterized by `Fₐₘ = c − d log₁₀(f)` [1, Part 6, Eq. 17]. The 2019 study proposes revised coefficients [2, Table V].

| Environment | ITU c | ITU d | 2019 c | 2019 d |
| --- | ---: | ---: | ---: | ---: |
| City | 76.8 | 27.7 | 89.2 | 32.6 |
| Residential | 72.5 | 27.7 | 83.3 | 33.6 |
| Rural | 67.2 | 27.7 | 74.7 | 34.6 |
| Quiet rural | 53.6 | 28.6 | — | — |
| Galactic | 52.0 | 23.0 | — | — |

The ITU city/residential/rural models cover 0.3–250 MHz; the quiet-rural and galactic curves have propagation-dependent, narrower applicability (historically 0.3–30 and 10–150 MHz respectively [2, Table II]). The modern fitted range is 0.3–50 MHz. The rural median is `−106.8 − 27.7 log₁₀(f)`; the modern rural fit is `−99.3 − 34.6 log₁₀(f)`.

## 3. Academic HF evidence: moderately rural sites

Fockens, Zwamborn and Leferink (2019) measured background field strength across the Netherlands, focusing on Gaussian-like floor rather than identifiable signals. The rural category permits up to ten residences within 100 m, at least 100 m outside built-up areas. Quiet rural requires no residences or infrastructure within 1.5 km. The moderate rural case uses the former classification, not wilderness. [2, Section III]

The study analyzed 10 rural, 36 residential, 8 city and 3 quiet-rural sites. Measurements used 500 Hz windows normalized to 2,700 Hz, between April and October and during local daytime periods selected to minimize atmospheric noise. The survey is not a measurement of all nighttime open-band conditions. The 2019 fit is a regression, not a new official ITU coefficient set. [2]

![Figure 2. Rural departures from the ITU model with reported standard deviations.](rural_noise_figures/02_rural_measurements.png)

*Figure 2. Rural measurements from Table III of [2]. Error bars are reported standard deviations across the rural sample, not temporal percentiles or confidence intervals. The dashed line is the difference between fitted models at the requested nominal frequencies.*

| Band | Mean departure (dB) | SD (dB) | ITU PSD | 2019 fit PSD | Selected PSD |
| --- | ---: | ---: | ---: | ---: | ---: |
| 160 m | +6.6 | 2.9 | −113.9 | −108.1 | −108 |
| 80 m | +2.2 | 4.3 | −121.9 | −118.1 | −118 |
| 60 m | +2.4 | 5.5 | −126.9 | −124.4 | −124 |
| 40 m | +3.6 | 7.3 | −130.2 | −128.5 | −127 |
| 30 m | +1.7 | 4.4 | −134.6 | −134.0 | −132 |
| 20 m | +0.7 | 6.1 | −138.5 | −139.0 | −137 |
| 17 m | -1.4 | 6.3 | −141.6 | −142.7 | −140 |
| 15 m | -0.4 | 8.4 | −143.4 | −145.0 | −143 |
| 12 m | -3.2 | 8.4 | −145.0 | −147.1 | −144 |
| 10 m | -6.6 | 4.1 | −146.9 | −149.4 | −146 |
| 6 m | -3.2 | 3.3 | −153.9 | −158.1 | −153 |

*PSD columns: dBm/Hz. Departures are field-strength dB relative to the ITU reference; at fixed frequency and antenna conversion they are equivalent power-ratio dB. The study used actual amateur allocations (e.g. 24.89–24.99 MHz); the fits use the requested nominal points 24 MHz and 18 MHz.*

The 160 m rural mean is 6.6 dB above the legacy model. The 10 and 6 m rural means are below it. The study reports statistically significant rural increases on its two lowest measured bands (635 m and 160 m) and decreases on 10 and 6 m; this is not evidence for a uniform modern noise penalty on every band. [2]

## 4. Natural noise: physical cross-check

Atmospheric lightning noise can be propagated over large distances. Usable nighttime MF/lower-HF conditions can be noisy even when no storm is nearby. ITU P.372 Part 5 provides seasonal/local-time atmospheric models; Part 7 addresses statistical combination. [1] A 2024 literature review also identifies gaps in ambient-noise data, motivating cautious interpretation of generic predictions. [6]

**Audit assumptions (illustrative, not a new ITU atmospheric prediction).** Because the earlier rounded table did not specify exact component values, this report checks it using a transparent trial scenario. At 1 MHz choose 70 dB above kT₀; assume a 35 dB/decade falloff to 50 MHz: `Natm = −104 − 35 log₁₀(f)`. Use ITU rural man-made noise plus galactic noise `Ngal = −122 − 23 log₁₀(f)` for 10.1–144 MHz, leaving it unmodeled below 10 MHz due to ionospheric shielding and fit limits. This simplified lightning law is an author assumption, not a fit to seasonal charts. For the VHF/UHF points use Section 5's ground/sky assumptions instead.

Calculate the physical sum of independent modeled components. Then compare it with the 2019 rural fit, using the larger of the two for a cross-check (not adding both man-made models). This avoids counting the empirically observed background twice. The selected values are unchanged; small discrepancies with the audit reflect prior judgment and rounding, not extra link margin.

| MHz | Man-made | Lightning | Galactic | Ground | Power sum | Audit | Selected |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1.8 | −113.9 | −112.9 | — | — | −110.4 | −108.1 | −108 |
| 3.5 | −121.9 | −123.0 | — | — | −119.4 | −118.1 | −118 |
| 5.3 | −126.9 | −129.3 | — | — | −124.9 | −124.4 | −124 |
| 7 | −130.2 | −133.6 | — | — | −128.6 | −128.5 | −127 |
| 10.1 | −134.6 | −139.2 | −145.1 | — | −133.0 | −133.0 | −132 |
| 14 | −138.5 | −144.1 | −148.4 | — | −137.1 | −137.1 | −137 |
| 18 | −141.6 | −147.9 | −150.9 | — | −140.3 | −140.3 | −140 |
| 21 | −143.4 | −150.3 | −152.4 | — | −142.2 | −142.2 | −143 |
| 24 | −145.0 | −152.3 | −153.7 | — | −143.8 | −143.8 | −144 |
| 28 | −146.9 | −154.7 | −155.3 | — | −145.7 | −145.7 | −146 |
| 50 | −153.9 | −163.5 | −161.1 | — | −152.7 | −152.7 | −153 |
| 144 | −166.6 | — | −171.6 | −177.0 | −165.1 | −165.1 | −165 |
| 420 | −176.1 | — | −181.9 | −177.0 | −173.0 | −173.0 | −173 |

*All numeric noise columns in dBm/Hz. A dash means omitted/unmodeled, not physically zero. Man-made at 420 MHz uses Hagn's rural model [3]; galactic uses the 402.5 MHz proxy. The “audit” column is max(power sum, empirical fit) through 50 MHz, otherwise the power sum.*

![Figure 3. Independent component illustration and nominal baseline.](rural_noise_figures/03_component_audit.png)

*Figure 3. Audit and nominal values agree within 1.6 dB through 50 MHz and 0.2 dB at 144/420 MHz. This is an internal plausibility check, not measured atmospheric data or independent field validation.*

## 5. VHF and UHF evidence (50, 144, 420 MHz)

50 MHz is VHF and the endpoint of the 2019 fit. 144 MHz is VHF; 420 MHz is UHF. Neither point is calculated by extrapolating the HF empirical fit. NTIA TR-02-390 (2001) reports model predictions at nearby frequencies [3, Table 1], including Hagn's rural model for above 200 MHz, `Fₐₘ = 39.3 − 15.8 log₁₀(f)`.

| MHz | Rural model Fₐₘ | Rural PSD | Galactic Fₐ | Galactic PSD |
| --- | ---: | ---: | ---: | ---: |
| 137.5 | 8.0 | −166.0 | 2.8 | −171.2 |
| 402.5 | −1.9 | −175.9 | −7.9 | −181.9 |
| 761 | −6.3 | −180.3 | −14.3 | −188.3 |

*These are predictions, not direct rural measurements. F in dB relative to kT₀; PSD in dBm/Hz.* NTIA also cites a previous 137.5 MHz rural measurement of +6.3 dB above kT₀, equivalent to −167.7 dBm/Hz. [3, p. 6]

NTIA TR-11-478 (2011) sampled two residential and two business locations in Colorado at 112.5, 221.5 and 401 MHz. External noise estimates from all-day medians of hourly median mean powers are below. [4, Tables 3–4]

| MHz | Residential PSD | SD | Business PSD | SD |
| --- | ---: | ---: | ---: | ---: |
| 112.5 | −157.5 | 4.6 | −146.8 | 2.2 |
| 221.5 | −170.7 | 4.3 | −159.1 | 4.0 |
| 401 | — | — | −170.2 | 1.5 |

*PSD in dBm/Hz; SD in dB. Residential 401 MHz was not reliably separable from receiver noise. These are not rural measurements or direct observations at the amateur frequencies.*

![Figure 4. NTIA VHF and UHF model/measurement comparisons.](rural_noise_figures/04_vhf_uhf_evidence.png)

*Figure 4. Error bars are reported external-noise SDs; model points and selected totals are not measured statistics.* [3, 4]

**144 MHz:** ITU rural −166.6; galactic −171.6; assume illustrative ground coupling of half of 290 K (−177.0 dBm/Hz); sum −165.1 → **−165**. **420 MHz:** Hagn rural −176.1; 402.5 MHz galactic proxy −181.9; same ground term; sum −173.0 → **−173**. The ground factor is a simplified illustrative antenna assumption, not a universal 50% ground coupling for every pattern. No extra 290 K noise term is added.

## 6. Bandwidth conversion and receiver noise

For a locally flat PSD in equivalent noise bandwidth B (Hz), integrated noise is `P = N + 10 log₁₀(B)` in dBm. Use ENBW, not necessarily the nominal filter or channel width. With non-flat noise, integrate linear power weighted by the filter's squared response.

![Figure 5. Integrated external noise at common receiver bandwidths.](rural_noise_figures/05_bandwidth.png)

*Figure 5. Values calculated from the revised table; band labels are categorical.*

| MHz | PSD (dBm/Hz) | 50 Hz | 500 Hz | 2,400 Hz | 12,500 Hz |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1.8 | −108 | −91.0 | −81.0 | −74.2 | −67.0 |
| 3.5 | −118 | −101.0 | −91.0 | −84.2 | −77.0 |
| 5.3 | −124 | −107.0 | −97.0 | −90.2 | −83.0 |
| 7 | −127 | −110.0 | −100.0 | −93.2 | −86.0 |
| 10.1 | −132 | −115.0 | −105.0 | −98.2 | −91.0 |
| 14 | −137 | −120.0 | −110.0 | −103.2 | −96.0 |
| 18 | −140 | −123.0 | −113.0 | −106.2 | −99.0 |
| 21 | −143 | −126.0 | −116.0 | −109.2 | −102.0 |
| 24 | −144 | −127.0 | −117.0 | −110.2 | −103.0 |
| 28 | −146 | −129.0 | −119.0 | −112.2 | −105.0 |
| 50 | −153 | −136.0 | −126.0 | −119.2 | −112.0 |
| 144 | −165 | −148.0 | −138.0 | −131.2 | −124.0 |
| 420 | −173 | −156.0 | −146.0 | −139.2 | −132.0 |

*Bandwidth columns in dBm. Add 16.99, 26.99, 33.80 or 40.97 dB respectively.*

### 6.1 External versus internal noise

Receiver noise figure NF describes receiver-added noise relative to a matched 290 K source, not a multiplier that should be added directly to an elevated external PSD. Define linear F = 10^(NF/10), and Tₑ = 290(F − 1). At the antenna reference plane with negligible loss:

`Tsys = Tₐ + Tₑ` ; `Nsys = 10 log₁₀(1000 k Tsys)`

With matched feedline power loss L ≥ 1 at physical temperature Tₚ, the antenna-referred system temperature is `Tsys = Tₐ + (L − 1)Tₚ + LTₑ`. Account for the signal reference plane consistently. If Tₐ = T₀ and feedline loss is negligible, the familiar −174 + NF formula follows. Otherwise, use the temperature sum rather than adding NF to the environmental noise PSD.

## 7. System noise and independent design margins

![Figure 6. External noise and example total system noise with a 5 dB noise figure.](rural_noise_figures/06_receiver_noise.png)

*Figure 6. Illustrative receiver with NF = 5 dB, negligible feedline loss. Receiver-added density is −170.65 dBm/Hz; it is combined in linear power, not added as 5 dB to every band.*

| MHz | External PSD | System PSD (NF 5 dB) | Increase (dB) |
| --- | ---: | ---: | ---: |
| 1.8 | −108 | −108.0 | 0.00 |
| 3.5 | −118 | −118.0 | 0.00 |
| 5.3 | −124 | −124.0 | 0.00 |
| 7 | −127 | −127.0 | 0.00 |
| 10.1 | −132 | −132.0 | 0.00 |
| 14 | −137 | −137.0 | 0.00 |
| 18 | −140 | −140.0 | 0.00 |
| 21 | −143 | −143.0 | 0.01 |
| 24 | −144 | −144.0 | 0.01 |
| 28 | −146 | −146.0 | 0.01 |
| 50 | −153 | −152.9 | 0.07 |
| 144 | −165 | −164.0 | 1.05 |
| 420 | −173 | −168.7 | 4.34 |

*PSD in dBm/Hz. The calculation uses the rounded −174 reference. At HF the external environment dominates; at 420 MHz the receiver is comparable to or dominates the antenna contribution.*

**Separate physical conditions from design allowances.** An external-noise baseline is an environmental input, while an availability allowance accounts for departures from the nominal scenario. Do not apply the former pessimistic envelope and then assume a separate reliability allowance covers exactly the same noise variation. ITU-R P.533-14 treats median HF SNR and reliability with distinct signal and noise variability terms. [5, Sections 8–10]

A margin intended solely for signal fading does not automatically cover noise variability. Conversely, if a calculator already includes noise deciles in its reliability model, do not apply the same deciles again. Receiver loss, demodulation requirements, propagation and statistical margins belong to their own inputs; the recommended external PSD table contains none of them.

For conventional RF measurements, make sure PSD, bandwidth and signal power share a reference plane. The tabulated values describe the background only and do not imply a guaranteed communications availability or a particular path performance.

## 8. Open-band conditions, variability and uncertainty

The original request includes distant unresolvable transmissions but excludes strong interfering transmissions. Diffuse signals may raise broadband power when ionospheric propagation improves. The effect depends on the frequency, time, regional activity, antenna pattern and estimator. An open band is not necessarily quiet; neither source reviewed establishes a fixed open-band correction applicable to all amateur bands.

| Frequency range | Principal considerations |
| --- | --- |
| 1.8–3.5 MHz | Distant lightning, cumulative electrical noise, nighttime skywave. Largest atmospheric uncertainty. |
| 5.3–7 MHz | Atmospheric background and aggregate man-made noise. Strong seasonal and diurnal effects. |
| 10.1–14 MHz | Natural and man-made components can be comparable. Propagation and antenna response matter. |
| 18–28 MHz | Galactic and man-made background; weak skywave signals during openings can contribute. |
| 50 MHz | Galactic noise, terrestrial sources, occasional long-distance openings; directivity matters. |
| 144–420 MHz | Sky and ground temperature, terrestrial emissions and antenna pattern; internal receiver noise becomes significant. |

### 8.1 Variability is a separate dimension

The ITU legacy outdoor noise model reports upper/lower decile deviations with time and location. [1, Table 2] These are not design margins or hard physical limits. The temporal upper decile of the modeled rural man-made component is +9.2 dB, but that statistic does not establish a +9.2 dB upper percentile for the combined total.

| Environment | Time upper | Time lower | Location deviation |
| --- | ---: | ---: | ---: |
| City | 11.0 | 6.7 | 8.4 |
| Residential | 10.6 | 5.3 | 5.8 |
| Rural | 9.2 | 4.6 | 6.8 |

*All deviations in dB. Time/location describe distinct distributions. A lower decile is the stated magnitude below the median; upper is above.* No such increment is applied to the recommended table.

The effect of extra independent unresolved background is calculable if its PSD is known: `increase = 10 log₁₀(1 + 10^(Δ/10))`, where Δ is its level relative to the original noise. These examples are not measured open-band additions.

| Relative extra component (dB) | Combined increase (dB) |
| --- | ---: |
| -20 | 0.04 |
| -10 | 0.41 |
| -3 | 1.76 |
| 0 | 3.01 |
| 10 | 10.41 |

**Uncertainty:** A working sensitivity of ±10 dB on MF/lower HF and ±5–10 dB elsewhere is reasonable as an engineering exploration, not a confidence interval or an embedded margin. Distant storms can make 160 m much noisier than nominal, including −100 to −95 dBm/Hz in adverse conditions. These are illustrative high-noise scenarios, not verified regional percentiles. Use local seasonal distributions for a reliability target; no fixed table guarantees a worst case.

## 9. Measurement validation and limitations

A site-specific validation is needed before treating the generic baseline as a measured environmental statistic. The most useful test is calibrated, repeated external background measurement at representative sites and operating times. ITU-R SM.1753 provides formal radio-noise measurement methods. [7]

1. Record antenna pattern, polarization, efficiency, reference plane, feedline loss, receiver gain/NF, ENBW, detector and AGC settings. Check calibration and internal receiver noise using a matched reference and suitable noise measurement technique.
2. Identify typical signal-free intervals during usable conditions, exclude dominant transmissions and identifiable local interference. Log calibrated linear noise powers over known bandwidths; use a consistent estimator. A median spectral-bin reading is not automatically the mean noise power; detector statistics and filter weighting matter.
3. Repeat across relevant local times, seasons and sites. Record nearby lightning, occupancy and changes in local electrical conditions. Avoid treating a single observation or a daytime survey as an open-band nighttime percentile.
4. Refer results to the antenna terminals, subtract receiver-added noise only in linear units where calibration supports it, and report physical PSD and conditional distributions separately. When receiver noise masks the external floor, report a detection limit rather than a fictitious reading.

### Limitations and version control

- The baseline retains the earlier revised table exactly. It is an engineering selection, neither a measured rural median nor a guaranteed upper bound. The earlier residential table is no longer recommended as the nominal environment.
- The illustrative atmospheric law and ground coupling are explicitly authored assumptions. They are not results of a geographic/time-specific P.372 calculation. The cross-check is independently reproducible but not independent field validation.
- The 2019 Netherlands survey is small for rural sites and chosen for low atmospheric contribution. Field strengths and antenna reference models may not transfer exactly to different antennas, landscapes or regional RF environments. Unresolved transmissions are not independently quantified; the report contains no raw field captures.
- The 2001/2011 NTIA studies have different measurement methods and nearby frequencies, not matched samples at 144/420 MHz in moderately rural locations. At UHF the noise floor is often difficult to resolve from receiver noise; ground and sky coupling may differ considerably.
- ITU-R P.372-18 was approved 8 September 2026 and is in force [8]. Its full text could not be retrieved for review. P.372-17 (2024) indexed portions were available and the same legacy coefficients were confirmed in the 2019 study and NTIA literature. No claim is made that P.372-18 retains these exact parameters.

### Overall recommendation

Use the recommended external PSDs as a nominal moderately rural scenario for environmental modeling. Keep physical noise variability separate from other calculator allowances, and do not count two versions of the same source model as independent noise terms. Where high confidence matters, replace the generic inputs with measurements or a documented site-specific model. The margin-free baseline does not eliminate atmospheric variability or interference; it prevents those adverse allowances from being silently counted twice.

The accompanying CSV includes baseline, legacy and modern regressions, published departures, component audit and conversions. Empty fields mark unavailable or inapplicable quantities, not zeros. The complete Markdown bundle contains all the figure files and data; the Markdown itself contains no HTML or embedded scripts.

## 10. References and portable dataset

[1] International Telecommunication Union. *Recommendation ITU-R P.372-17: Radio noise*. August 2024. Parts 4–7; Part 6 Eq. 17 and Tables 1–2. [Recommendation index](https://www.itu.int/rec/R-REC-P.372/en) · [2024 PDF](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.372-17-202408-I%21%21PDF-E.pdf). Relevant indexed passages reviewed; full download inaccessible during this revision.

[2] T. W. H. Fockens, A. P. M. Zwamborn and F. Leferink. “Measurement Methodology and Results of Measurements of the Man-Made Noise Floor on HF in The Netherlands.” *IEEE Transactions on Electromagnetic Compatibility*, 61(2), 337–343, April 2019. Tables I–V, especially pp. 339–341. [DOI 10.1109/TEMC.2018.2830512](https://doi.org/10.1109/TEMC.2018.2830512) · [Full text](https://ris.utwente.nl/ws/portalfiles/portal/88065162/Fockens.pdf).

[3] R. J. Achatz and R. A. Dalke. *Man-Made Noise Power Measurements at VHF and UHF Frequencies*. NTIA TR-02-390, December 2001. Section 1.2, Table 1, p. 6. [DOI 10.70220/gxnlvbx1](https://doi.org/10.70220/gxnlvbx1) · [Full text](https://its.ntia.gov/publications/download/tr-02-390.pdf).

[4] J. A. Wepman and G. A. Sanders. *Wideband Man-Made Radio Noise Measurements in the VHF and Low UHF Bands*. NTIA TR-11-478, July 2011. Section 6.4, Tables 3–4, p. 41. [DOI 10.70220/wqqjp3tf](https://doi.org/10.70220/wqqjp3tf) · [Full text](https://its.ntia.gov/publications/download/11-478.pdf).

[5] International Telecommunication Union. *Recommendation ITU-R P.533-14: Method for the prediction of the performance of HF circuits*. August 2019, Sections 8–10. [Recommendation index](https://www.itu.int/rec/R-REC-P.533/en).

[6] B. A. Witvliet. “Gap Analysis of Ambient Electromagnetic Noise Measurements Stored in the ITU Data Banks.” *Sensors*, 24(21), 6832, October 2024. [DOI 10.3390/s24216832](https://doi.org/10.3390/s24216832).

[7] International Telecommunication Union. *Recommendation ITU-R SM.1753: Methods for measurements of radio noise*. [Recommendation index](https://www.itu.int/rec/R-REC-SM.1753/en).

[8] International Telecommunication Union. *Recommendation ITU-R P.372-18: Radio noise*. September 2026. Status/date verified; full text not inspected. [Recommendation page](https://www.itu.int/rec/R-REC-P.372-18-202609-I/en).

### Appendix A. Nominal external noise CSV

```csv
frequency_mhz,external_noise_dbm_per_hz
1.8,-108
3.5,-118
5.3,-124
7,-127
10.1,-132
14,-137
18,-140
21,-143
24,-144
28,-146
50,-153
144,-165
420,-173
```

Text-only visualization (one `#` approximately 5 dB above −174 dBm/Hz):

```text
160 m  -108  #############
 80 m  -118  ###########
 60 m  -124  ##########
 40 m  -127  #########
 30 m  -132  ########
 20 m  -137  #######
 17 m  -140  #######
 15 m  -143  ######
 12 m  -144  ######
 10 m  -146  ######
  6 m  -153  ####
  2 m  -165  ##
70 cm  -173  
```

All six charts are original plots of the data and equations in this report. Sources were checked on 13 December 2026. No measured field data were generated for this report.
