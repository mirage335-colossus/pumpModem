# Sub-9 kHz VLF: antenna efficiency, noise, propagation and worldwide availability

**Technical research report · 12 December 2026**

**Design case:** 8.270 kHz · 10 kW accepted RF input · 200 ft vertical · 50 mW total radiated power

## Executive summary

This report consolidates and audits the preceding discussion about experimental very-low-frequency (VLF) reception over transatlantic, transpacific and near-global paths. It combines electromagnetic estimates, measured atmospheric-noise studies, reported amateur experiments and published ionospheric-disturbance research. All charts are original renderings of cited numerical results or explicitly labelled calculations; none is a new field measurement or a route-specific propagation prediction.

| Design quantity | Working assumption | Evidence status |
|---|---:|---|
| Frequency | 8,270 Hz | Chosen design case |
| TX accepted RF power | 10 kW (+70 dBm) | Assumption, not demonstrated |
| Vertical antenna | 200 ft (60.96 m) | Design geometry |
| TX total radiated power | 50 mW (+16.99 dBm) | Plausible conditional estimate |
| TX system loss | 53.01 dB | Derived from accepted/radiated power |
| RX reference | 200 ft plain vertical, 50 Ω series loss | Assumption, not measured |
| RX efficiency loss | 46.51 dB | Derived under ideal geometry |
| Quiet rural / rural / suburban | −90 / −80 / −70 dBm/Hz | Illustrative matched-input noise presets |
| Atlantic / Pacific nominal loss | 115 / 135 dB | Empirically anchored scenario / extrapolation |
| Atlantic / Pacific severe loss | 140 / 165 dB | Stress tests, not percentiles |
| Worldwide unfavorable loss | 180 dB | Stress test |
| Worldwide severe / extreme loss | 200 / 220 dB | Stress tests, not percentiles |

**Main conclusion.** A 50 mW radiated source is consistent with a theoretical 10 kW, 200 ft short vertical at plausible loss resistance. Transatlantic detection has been demonstrated at substantially lower radiated powers [R1–R3]. The input-noise presets are physically plausible with the specified receiving antenna, but are not validated environmental medians. Severe global attenuation may exceed 200 dB, and no defensible evidence establishes a 95% annual probability of avoiding outages longer than three days at 8.27 kHz.

**Key result:** At 200 dB loss, the received carrier is −183.01 dBm. In the ideal 72-hour coherent limit, noise of −90 dBm/Hz yields SNR ≈ −38.87 dB. Thus this single-source design has a large deficit against the proposed severe worldwide scenario, even before implementation losses.

### Report guide

1. Reference planes and thermal noise; 2. Transmitting antenna; 3. Top loading; 4. External noise research; 5. Receiver environment scenarios; 6. Measured long-distance propagation; 7. Equivalent link loss; 8. Coherent reception; 9. Solar and seasonal variability; 10. Global stress cases; 11. Annual availability; 12. Validation, audit and references.

## 1. Reference planes, units and thermal noise

All power values refer to real power, not peak voltage or apparent power. The link starts at the **total radiated TX power**, with receive-side efficiency included in equivalent loss. Transmitter loss must not be subtracted a second time.

| Reference | Definition |
|---|---|
| P_in | Accepted RF power at the resonant TX system, after any upstream loss |
| P_rad | Total radiated power, integrated over all angles |
| ERP / EIRP | Peak directional power relative to a half-wave dipole / isotropic source |
| L_eq | P_rad(dBm) − P_RX(dBm), including receive antenna and coupling losses |
| N₀ | Input-referred available noise power per Hz at the same matched receiver reference |
| B | Equivalent noise bandwidth (ENBW), not necessarily FFT bin spacing |

For an ideal short vertical on a perfectly conducting plane, directivity is 3 relative to isotropic, so EIRP ≈ 3 P_rad and ERP ≈ 1.83 P_rad. Therefore 50 mW total radiated corresponds to ideal ERP ≈ 91.5 mW and EIRP ≈ 150 mW. Real ground and environmental effects may change this [R4].

At T = 290 K, the available thermal noise density kT is −173.98 dBm/Hz. For a matched receiver with noise figure NF = 10 dB, the total equivalent noise under the reference-temperature source condition is −163.98 dBm/Hz. Its added internal contribution alone is kT(F−1), or −164.44 dBm/Hz, with F = 10^(NF/10). The equivalent RMS voltage across a matched 50 Ω load for −164 dBm/Hz is 1.41 nV/√Hz. The latter is not the open-circuit noise voltage.

Noise powers add linearly: N_total = 10 log₁₀(Σ 10^(N_i/10)) in dBm/Hz. In antenna-connected VLF, external noise can exceed the electronic contribution by tens of decibels. Neither a high impedance probe nor an unmatched voltage amplifier has an intrinsic 50 Ω dBm reading without specifying calibration.

![Figure 1. Integrated noise for four assumed spectral densities.](vlf_figures/01_noise_bandwidth.png)

*Figure 1. Calculated white-noise power, N = N₀ + 10 log₁₀ B. Narrowing bandwidth reduces integrated noise, not its spectral density. The environmental traces are assumptions.*

## 2. Transmitting antenna and radiated power

For an electrically short straight monopole above an ideal conducting ground, the current is approximately triangular without top-loading. Let c = 299,792,458 m/s, λ = c/f = 36,250.60 m, h = 60.96 m, and effective height h_eff ≈ h/2 = 30.48 m. The radiation resistance is [R4, R5]:

**R_rad = 40π²(h/λ)² = 1.1164 mΩ.**

Equivalently, R_rad = 160π²(h_eff/λ)². With uniform vertical current in the limiting ideal top-loaded case, h_eff approaches h and R_rad approaches 4.4656 mΩ. Dissipative resistance R_loss includes ground, conductor, tuning and other losses at the chosen series-equivalent reference. Efficiency η = R_rad/(R_rad + R_loss); P_rad = P_in η. The following is a steady-state linear estimate at 10 kW actually accepted by the system.

| R_loss (Ω) | Plain loss (dB) | Plain P_rad (mW) | Ideal top-loaded P_rad (mW) |
|---:|---:|---:|---:|
| 10 | 39.52 | 1116.27 | 4463.60 |
| 20 | 42.53 | 558.17 | 2232.30 |
| 25 | 43.50 | 446.54 | 1785.92 |
| 50 | 46.51 | 223.27 | 893.04 |
| 100 | 49.52 | 111.64 | 446.54 |
| 200 | 52.53 | 55.82 | 223.27 |
| 228 | 53.10 | 48.96 | 195.86 |
| 400 | 55.54 | 27.91 | 111.64 |
| 500 | 56.51 | 22.33 | 89.31 |
| 1000 | 59.52 | 11.16 | 44.66 |
| 2000 | 62.53 | 5.58 | 22.33 |
| 5580 | 66.99 | 2.00 | 8.00 |

**Interpretation:** A plain vertical producing 50 mW from 10 kW implies η = 5×10⁻⁶ (0.0005%) and R_loss ≈ 223 Ω. The original 2 mW assumption implies η = 2×10⁻⁷ (0.00002%) and R_loss ≈ 5,582 Ω, or substantial other losses. These are inverse calculations, not measured impedances.

### Experimental comparison

K7PO reported 228 Ω at resonance at 8.275 kHz for a substantially top-loaded 30 m vertical in 2017 [R6]. DK7FC reported about 400 Ω combined loss at 8.270 kHz, with approximately 300 Ω attributed to the warmed tuning coil and 100 Ω to ground; accepted power was approximately 200 W [R7]. These are operator reports, not a controlled statistical sample. The 228–400 Ω interval maps to roughly 49–28 mW in the *hypothetical* plain 200 ft, 10 kW model; transferring their resistances to this geometry and power is an extrapolation.

![Figure 2. Total radiated power versus dissipative resistance.](vlf_figures/03_radiated_power.png)

*Figure 2. Calculation using the short-monopole formula; constant accepted power. The 2 mW and 50 mW lines mark the original and adopted design assumptions.*

**Practical qualification:** The full 10 kW accepted-power assumption is unverified. A physically small VLF antenna has extreme reactive impedance, and loss may change with temperature, weather, electrical breakdown and corona. The installation is not a construction specification; professional electrical, structural and regulatory assessment is essential. No source reviewed demonstrated this exact 200 ft antenna accepting 10 kW continuously at 8.27 kHz.

## 3. Capacitive top-loading: 10 ft versus 20 ft

The previous discussion assumed a four-spoke horizontal top hat, with 10 ft or 20 ft meaning **diameter**, not spoke length. The illustration is conceptual and the dimensions are shown in proportion.

![Figure 3. Geometric comparison of three antennas.](vlf_figures/02_antenna_geometry.png)

*Figure 3. Geometry only, not a construction drawing.*

The RSGB low-frequency handbook gives approximate capacitances of 6 pF/m for a vertical wire and 5 pF/m for horizontal loading wire [R4]. These were developed for LF installations and are rough estimates, especially for mutually coupled short spokes, a thick mast or nearby conductive objects. Using them for this VLF comparison gives C_V ≈ 366 pF, C_H ≈ 5 pF/m × total spoke length. The first-order effective-height relation is h_eff = h(C_V/2 + C_H)/(C_V + C_H).

| Hat diameter | Added C_H | Total C | h_eff (ft) | R_rad (mΩ) | Gain vs plain |
|---|---:|---:|---:|---:|---:|
| 0 ft | 0.0 pF | 365.8 pF | 100.0 | 1.116 | 0.00 dB |
| 10 ft | 30.5 pF | 396.2 pF | 107.7 | 1.295 | 0.64 dB |
| 20 ft | 61.0 pF | 426.7 pF | 114.3 | 1.458 | 1.16 dB |
| 40 ft | 121.9 pF | 487.7 pF | 125.0 | 1.744 | 1.94 dB |
| Ideal limit | Much greater than C_V | — | 200 | 4.466 | 6.02 dB |

| Loss resistance | Plain | 10 ft diameter | 20 ft diameter | 40 ft diameter |
|---:|---:|---:|---:|---:|
| 50 Ω | 223.3 mW | 258.9 mW | 291.6 mW | 348.9 mW |
| 100 Ω | 111.6 mW | 129.5 mW | 145.8 mW | 174.4 mW |
| 200 Ω | 55.8 mW | 64.7 mW | 72.9 mW | 87.2 mW |
| 228 Ω | 49.0 mW | 56.8 mW | 64.0 mW | 76.5 mW |
| 400 Ω | 27.9 mW | 32.4 mW | 36.5 mW | 43.6 mW |
| 1000 Ω | 11.2 mW | 12.9 mW | 14.6 mW | 17.4 mW |

At fixed dissipative resistance, the 20 ft diameter hat gives only about 0.52 dB more radiated power than the 10 ft diameter hat. The extra capacitance may also reduce tuning losses, but that requires an independent loss model or measurements. The ideal fourfold radiation-resistance increase is not achieved by this modest hat. The adopted 50 mW design point remains a reasonable nominal assumption; it is not a promise that either hat will achieve this output.

## 4. External atmospheric noise: evidence and reference corrections

Atmospheric VLF noise comes predominantly from lightning, with other natural emissions and man-made disturbances superimposed. The noise is often impulsive and not Gaussian. The most meaningful environmental quantity is calibrated electric-field or magnetic-field amplitude spectral density, not unspecified terminal dBm/Hz.

### Fraser-Smith (2007): effective antenna noise factor

Fraser-Smith's Radio Science paper [R8], Table 1, gives the following modified minimum/maximum estimates. The work compares historical short-monopole estimates with worldwide crossed-loop measurements.

| Frequency (kHz) | F_a min (dB) | F_a max (dB) | Equivalent kT₀F_a range (dBm/Hz) |
|---:|---:|---:|---:|
| 1.0 | 142 | 185 | −32 to +11 |
| 1.5 | 133 | 178 | −41 to +4 |
| 2.0 | 128 | 173 | −46 to −1 |
| 3.0 | 125 | 170 | −49 to −4 |
| 4.0 | 125 | 170 | −49 to −4 |
| 8.0 | 130 | 170 | −44 to −4 |
| 10.2 | 130 | 170 | −44 to −4 |
| 32.0 | 108 | 144 | −66 to −30 |

These values describe equivalent lossless-reference noise, not delivered power from a lossy 200 ft receiving antenna. A subtle but important correction to the earlier discussion: the paper derives a **6 dB difference** between its crossed-loop noise-factor definition and the historical CCIR short-monopole definition for the same incident fields. Its Table 1 combines adjusted historical limits and loop measurements; a direct unqualified application of those limits to a vertical is not justified. For a sensitivity comparison, using the 130–170 dB range directly gives −90.5 to −50.5 dBm/Hz after 46.51 dB receive loss; a 6 dB reference adjustment gives −96.5 to −56.5 dBm/Hz. Neither is a statistical prediction or a universal bound. Field calibration below is a more transparent cross-check.

### Independent magnetic-field measurements

Cohen, Inan and Paschal (2010) describe the AWESOME research receiver and report typical natural ELF/VLF magnetic noise of 1–100 fT/√Hz [R9]. This spans frequencies, locations and conditions rather than defining an 8.27 kHz percentile. The approximate relation E ≈ cB is suitable as a first-order far-field conversion; actual waveguide impedance, directionality and near-field coupling can differ.

![Figure 4. Natural magnetic noise range and scenario markers.](vlf_figures/13_natural_noise.png)

*Figure 4. Natural range from [R9]. Markers, left to right, are the approximate 1.55, 4.90 and 15.5 fT/√Hz equivalents of the quiet rural, rural and suburban assumptions using E ≈ cB and the reference RX model.*

## 5. Receiving antenna, rural and suburban noise

For the reference plain receiving antenna (h_eff = 30.48 m, R_rad = 1.1164 mΩ, R_loss = 50 Ω), available noise at an ideal conjugate match is P_N = (E_n h_eff)²/[4(R_loss+R_rad)], with E_n in V/m/√Hz. Radiation efficiency is 0.00223% and loss is 46.51 dB. This is an idealized RMS Thevenin-source model, not a measurement of the proposed LNA.

| Magnetic noise (fT/√Hz) | E-equivalent (µV/m/√Hz) | Available noise (dBm/Hz) |
|---:|---:|---:|
| 1 | 0.300 | -93.79 |
| 2 | 0.600 | -87.77 |
| 3 | 0.899 | -84.25 |
| 5 | 1.499 | -79.81 |
| 10 | 2.998 | -73.79 |
| 20 | 5.996 | -67.77 |
| 50 | 14.990 | -59.81 |
| 100 | 29.979 | -53.79 |

![Figure 5. Field noise to available matched receiver power.](vlf_figures/04_field_noise.png)

*Figure 5. Calculated conversion. Shaded range uses Cohen et al. [R9] with E ≈ cB, not a suburban survey.*

A practical independent rule of thumb is 10 dB relative to 1 µV/m/√Hz at 10 kHz (3.16 µV/m/√Hz), which gives −73.3 dBm/Hz for the reference antenna [R10]. In an amateur 2017 report, an operator estimated 5 fT/√Hz after imperfect noise blanking and anticipated 1–2 fT/√Hz with optimization; these translate to about −79.8 and −93.8 to −87.8 dBm/Hz respectively [R11]. Another report inferred about 4.6 fT from a system noise of 0.46 fT in 1 Hz being 20 dB below blanked natural noise [R12]. These are processed, estimated or anecdotal figures, not raw population medians.

### Environmental assumptions

Raab (2010) measured vertical E and multiple H components at urban and rural Vermont locations, including 10 kHz. At 10 and 30 kHz, atmospheric noise usually predominated, especially in summer; power-line interference was comparatively stronger in electric-field measurements [R13]. VALERIE [R14] models lightning noise at 10–80 kHz using multiyear data; its Atlantic validation and lower frequency limit prevent direct use as a global 8.27 kHz distribution. ITU-R P.372 [R15] defines noise quantities and environmental curves; conventional HF man-made-noise formulas should not be extrapolated uncritically to 8.27 kHz. The latest version listed at report date is P.372-18 (2026); this report does not depend on an extrapolation of any version's man-made noise coefficients.

| Environment | Earlier figure | Adopted N₀ | Equivalent E (µV/m/√Hz) | Equivalent B (fT/√Hz) |
|---|---:|---:|---:|---:|
| Quiet Rural | −90 | -90 | 0.464 | 1.55 |
| Rural | −76 | -80 | 1.467 | 4.89 |
| Suburban | −66 | -70 | 4.640 | 15.48 |
| Strong Interference | — | -50 | 46.399 | 154.77 |

Noise values in the preceding table are dBm/Hz. The suburban B-equivalent is only an illustrative plane-wave conversion; local electric interference need not have that magnetic counterpart. The 10 dB suburban penalty is a design assumption rather than a finding from Raab or ITU. Lightning activity can make a rural site noisier than a quiet suburban one. An interferer occupying the exact signal bin is not well represented by white noise.

![Figure 6. Illustrative receiving noise ranges.](vlf_figures/05_noise_scenarios.png)

*Figure 6. Subjective sensitivity ranges, not confidence intervals: quiet rural −100 to −80; rural −90 to −65; suburban −90 to −50; strong interference −65 to −40 dBm/Hz. Dots are chosen presets.*

### Sensitivity to receive antenna efficiency

| RX series loss (Ω) | Antenna efficiency (%) | RX efficiency loss (dB) |
|---:|---:|---:|
| 10 | 0.011163 | 39.52 |
| 25 | 0.004465 | 43.50 |
| 50 | 0.002233 | 46.51 |
| 100 | 0.001116 | 49.52 |
| 200 | 0.000558 | 52.53 |
| 400 | 0.000279 | 55.54 |

![Figure 7. Noise sensitivity to receiver coupling.](vlf_figures/06_noise_loss_sensitivity.png)

*Figure 7. External-noise reference transformation. Each additional dB of passive receiving loss reduces both desired signal and external noise by 1 dB, until internal/thermal noise becomes important.*

If the RX has the same 53 dB efficiency loss as the assumed TX system, and the field reference is unchanged, the three noise presets become about −96.5 / −86.5 / −76.5 dBm/Hz; L_eq must increase by the same 6.5 dB. If the original 67 dB loss applied to RX instead, noise would be about −110.5 / −100.5 / −90.5 dBm/Hz, with 20.5 dB additional loss on the signal path. Reciprocity does not mean that separately built TX and RX systems have identical efficiencies. Local coupling and nonlinear overload may violate the simple scaling.

## 6. Empirical propagation: transatlantic anchor

### Published amateur experiments

| Experiment | Frequency | Path distance | Reported power | Reception evidence |
|---|---:|---:|---:|---|
| W4DEX (2014) [R1] | 8.971 kHz | 6,194 km | 150 µW ERP | 12.5 dB SNR in 46 µHz at night |
| VO1NA (2017) [R2] | 8.270 kHz | >3,500 km | 10 µW ERP | 3-character decode in 7 hours |
| VO1NA (2021) [R3] | 8.271 kHz | Atlantic | 10 mW reported radiated | 50-character coherent decode |
| W4DEX (2017) [R16] | Sub-9 kHz | 7,173 km | 100 µW ERP | 3-character message decoded |

These are successful experimental events, not tests of availability. The 2014 receiver combined E and H responses for directional noise suppression. ARRL confirms the distance, ERP, nighttime SNR and bandwidth [R1]. A repost of Nicholson's detailed operator report gives the magnetic amplitudes as approximately 0.05 fT at night and 0.02 fT by day; these were reported to agree with the relative day/night predictions of the Long Wave Propagation Capability (LWPC) model [R17]. The repost is lower-grade evidence than a calibrated raw dataset.

Assuming the ideal ERP conversion, P_rad ≈ 150 µW/1.83 = 81.97 µW = −10.86 dBm. Assuming E ≈ cB, h_eff = 30.48 m and 50 Ω series loss, use the same receive power conversion as Section 5.

| Quantity | Night | Day |
|---|---:|---:|
| B amplitude | 0.05 fT | 0.02 fT |
| E-equivalent | 0.01499 µV/m | 0.005996 µV/m |
| Equivalent matched P_RX | −119.81 dBm | −127.77 dBm |
| Total-radiated-to-LNA L_eq | 108.95 dB | 116.91 dB |
| Difference | — | +7.96 dB |

The approximation transfers an 8.971 kHz measurement to a hypothetical electric-field antenna, not the actual receiver. It assumes RMS-equivalent amplitudes and ideal directivity; an alternative amplitude convention can shift the estimates by several dB. The propagation-only reference component of those numbers is roughly 62.4–70.4 dB after subtracting 46.51 dB of RX efficiency loss. This is an equivalent transfer quantity, not isotropic free-space loss.

### Direction and frequency dependence

Hutchins et al. (2013) used global lightning observations; the following over-water broadband attenuation averages and reported uncertainties are reproduced numerically [R18]. They are not measurements specifically at 8.27 kHz.

| Magnetic propagation direction | Day (dB/1,000 km) | Night (dB/1,000 km) |
|---|---:|---:|
| Eastward | 1.13 ± 0.35 | 0.71 ± 0.68 |
| Westward | 2.98 ± 0.68 | 2.66 ± 0.39 |

![Figure 8. Directional attenuation data from Hutchins et al.](vlf_figures/07_direction.png)

*Figure 8. Published averages and uncertainties [R18]; re-plotted, not a new propagation model.*

Taylor (1960) measured frequency-dependent daytime loss from lightning spectra along 1,000–10,000 km paths [R19]. Figure 7 of that paper shows about 5 dB/1,000 km near 8.27 kHz for the sampled westward path (visual reading, not digitized). The reported averages near 6 kHz are 7–9 dB/1,000 km; above 10 kHz, 1–3 dB/1,000 km. The east–west difference is about 3 dB/1,000 km below 8 kHz. The 2023 broadband waveguide study [R20] independently finds significant dependence on magnetic dip, azimuth, sun elevation and ground conductivity. Differential attenuation between seawater and ice may reach about 12 dB/1,000 km in its model. Do not apply this contrast universally to every segment or to a narrowband carrier without checking the model.

## 7. Equivalent path-loss and end-to-end link budget

The previous nominal scenarios were 115 dB Atlantic (~6,000 km) and 135 dB Pacific (~10,000 km). The first is supported by the order of magnitude of the reconstructed transatlantic experiment; the second is an engineering extrapolation, not an independently verified transpacific measurement. In the table, the loss from radiated power to an ideal receive reference is L_eq − 46.51 dB. It includes geometry, propagation and directivity conventions; it is not a separate universal path-loss model.

| Component | Atlantic | Pacific |
|---|---:|---:|
| Accepted TX power | +70.00 dBm | +70.00 dBm |
| TX system loss | 53.01 dB | 53.01 dB |
| Radiated power | +16.99 dBm | +16.99 dBm |
| Loss to ideal receiving reference | 68.49 dB | 88.49 dB |
| Receive efficiency loss | 46.51 dB | 46.51 dB |
| Equivalent path loss | 115.00 dB | 135.00 dB |
| Full amplifier-to-LNA loss | 168.01 dB | 188.01 dB |
| Received carrier | −98.01 dBm | −118.01 dBm |

![Figure 9. Nominal Atlantic link budget.](vlf_figures/08_link_waterfall.png)

*Figure 9. Calculation using the stated reference planes. The noise line is the quiet-rural 1 Hz example, not a receiver detection threshold.*

| Path | Favorable | Nominal | Unfavorable | Severe | Extreme |
|---|---:|---:|---:|---:|---:|
| Atlantic | 105 | 115 | 125 | 140 | 150 |
| Pacific | 120 | 135 | 150 | 165 | 180 |
| Near-global | — | — | 170–190 | 200 | 220 |

All losses in dB. These scenarios have no assigned probability. A severe path may not be recoverable merely by allocating a larger numerical margin, because cancellation, receiver overload, interruptions and phase instability are not scalar attenuation alone.

![Figure 10. Scenario range by path class.](vlf_figures/09_path_scenarios.png)

*Figure 10. Illustrative planning values: green to nominal/reference point, ochre to severe point, red to extreme. The global 180 dB point is an unfavorable stress case, not a validated median.*

## 8. Coherent reception and allowable path loss

For a stationary coherent carrier in white noise, P_RX = P_rad − L_eq; C/N₀ = P_RX − N₀ (dB-Hz); SNR = C/N₀ − 10 log₁₀ B. For ideal rectangular coherent integration of duration T seconds, B = 1/T. With required SNR γ and implementation/fade margin M, maximum loss is L_max = P_rad − N₀ − 10 log₁₀ B − γ − M. The examples below use γ = 10 dB and M = 0. A coded message has a separate error-rate, energy-per-bit, synchronization and latency requirement; carrier SNR does not guarantee decoding.

| ENBW | T (approx.) | Quiet rural | Rural | Suburban |
|---|---:|---:|---:|---:|
| 1 Hz | 1 s | 96.99 | 86.99 | 76.99 |
| 100 mHz | 10 s | 106.99 | 96.99 | 86.99 |
| 10 mHz | 100 s | 116.99 | 106.99 | 96.99 |
| 1 mHz | 1000 s | 126.99 | 116.99 | 106.99 |
| 100 µHz | 2.78 h | 136.99 | 126.99 | 116.99 |
| 46 µHz | 6.04 h | 140.36 | 130.36 | 120.36 |
| 10 µHz | 27.78 h | 146.99 | 136.99 | 126.99 |
| 3.858 µHz | 72.00 h | 151.13 | 141.13 | 131.13 |
| 1 µHz | 277.78 h | 156.99 | 146.99 | 136.99 |

![Figure 11. Maximum allowable loss versus ideal integration time.](vlf_figures/12_max_loss.png)

*Figure 11. A 10 dB carrier-SNR target and 50 mW radiated power. Even ideal three-day integration gives at most about 151 dB of loss tolerance in quiet rural noise.*

At 46 µHz (approximately 6.04 h), processing gain relative to 1 Hz is 43.37 dB. At 72 h it is 54.14 dB. These are optimistic limits; impulsive noise, drift, unstable propagation phase, windowing and missed observations reduce useful coherent gain. Narrow bandwidth also constrains information rate.

![Figure 12. Expected coherent SNR at 46 µHz.](vlf_figures/11_snr.png)

*Figure 12. Calculated scenario SNR, not measured message performance. The 10 dB threshold is illustrative.*

| L_eq (dB) | P_RX (dBm) | 46 µHz SNR: quiet / rural / suburban | 72 h SNR: quiet / rural / suburban |
|---:|---:|---:|---:|
| 105 | -88.01 | +45.4 / +35.4 / +25.4 | +56.1 / +46.1 / +36.1 |
| 115 | -98.01 | +35.4 / +25.4 / +15.4 | +46.1 / +36.1 / +26.1 |
| 125 | -108.01 | +25.4 / +15.4 / +5.4 | +36.1 / +26.1 / +16.1 |
| 135 | -118.01 | +15.4 / +5.4 / -4.6 | +26.1 / +16.1 / +6.1 |
| 140 | -123.01 | +10.4 / +0.4 / -9.6 | +21.1 / +11.1 / +1.1 |
| 150 | -133.01 | +0.4 / -9.6 / -19.6 | +11.1 / +1.1 / -8.9 |
| 165 | -148.01 | -14.6 / -24.6 / -34.6 | -3.9 / -13.9 / -23.9 |
| 180 | -163.01 | -29.6 / -39.6 / -49.6 | -18.9 / -28.9 / -38.9 |
| 190 | -173.01 | -39.6 / -49.6 / -59.6 | -28.9 / -38.9 / -48.9 |
| 200 | -183.01 | -49.6 / -59.6 / -69.6 | -38.9 / -48.9 / -58.9 |
| 210 | -193.01 | -59.6 / -69.6 / -79.6 | -48.9 / -58.9 / -68.9 |
| 220 | -203.01 | -69.6 / -79.6 / -89.6 | -58.9 / -68.9 / -78.9 |

For example, at the nominal Atlantic loss, 46 µHz yields +35.36, +25.36 and +15.36 dB respectively. At the nominal Pacific loss, these drop to +15.36, +5.36 and −4.64 dB. At 200 dB, even the quiet-rural 72 h example is −38.87 dB, or 48.87 dB below the illustrative 10 dB threshold. The required loss margin is therefore not available in the specified system. This conclusion is conditional on the illustrative loss and noise cases.

## 9. Daytime, seasonal and space-weather variation

VLF propagation occurs in the waveguide between the Earth's surface and lower ionosphere. The effective reflection conditions vary with solar illumination, geomagnetic orientation, ground conductivity and atmospheric dynamics. Modal interference can cause phase shifts and large amplitude variations; day/night effects are not universally of the same sign.

| Evidence | Observation | Transfer limitation |
|---|---|---|
| W4DEX 2014 [R1, R17] | 7.96 dB day/night difference, 6,194 km | One route, 8.971 kHz |
| Taylor 1960 [R19] | ~3 dB/1,000 km directional difference below 8 kHz | Daytime sampled paths |
| Hutchins 2013 [R18] | ~1.85–1.95 dB/1,000 km directional average difference | Broadband sferics, not single carrier |
| Schneider 2024 [R21] | NAA–NYA quiet daytime extrema −67 to −79 dB (12 dB span) | 24 kHz route; not 8.27 kHz |
| 2023 broadband study [R20] | Ground conductivity and azimuth strongly affect loss | Not an 8.27 kHz seasonal percentile |

Schneider et al. derived quiet seasonal amplitude behavior from multiple VLF paths and identified larger winter variability plus a spring–autumn asymmetry [R21]. The roughly 12 dB span is an observed example, not a universal seasonal penalty. An earlier 5–15 dB daytime, 3–12 dB seasonal, 10–30 dB direction, 0–15 dB ground, and 5–20+ dB modal-interference margin should be read only as broad sensitivity scenarios. They are correlated; do not sum them mechanically or assign probability to them.

### Solar proton events and geomagnetic disturbances

| Source / condition | Documented effect |
|---|---|
| ITU ionosphere handbook §4.2.5 [R22] | Solar flare recovery commonly 0.3–3 h; phase and amplitude effects vary with frequency. |
| ITU handbook [R22] | Major proton-event disturbances can persist 10–20 days on high-latitude transpolar VLF paths. |
| ITU handbook [R22] | Some geomagnetic-storm after-effects persist 10–14 days, peaking after 2–4 days. |
| ITU handbook / CCIR [R22, R23] | Observed Greenland icecap attenuation rates around 1.3 dB/1,000 km night to 22 dB/1,000 km day; up to 30 dB additional absorption over Antarctic ice in an event. |
| Clilverd et al., Nov 2001 [R24] | About 15 dB absorption, ~70 h recovery after peak on studied NPM path. |
| Clilverd et al., Oct–Nov 2003 [R25] | 10–30 dB abrupt absorption on some North American polar routes; much smaller effects on other paths. |

These sources establish that prolonged perturbations are possible. **Disturbance duration is not the same thing as outage duration**: a high-power VLF signal may remain detectable even during attenuation. A flare may increase rather than decrease some amplitudes depending on frequency and mode structure. The solar-event studies generally use higher-frequency VLF transmitters, so +30 dB is a plausible stress penalty, not an established near-worst-case 8.27 kHz quantile. NOAA's space-weather scales characterize events rather than the outage probability of this system [R26].

## 10. Worldwide and near-antipodal propagation

The maximum shortest great-circle distance on Earth is about 20,000 km. Worldwide coverage is not merely an extension of one Atlantic route: polar and equatorial propagation, variable conductivity and the short/long path mode sums matter. Near the antipode, spherical geometry and interference can produce focusing or cancellation. A finite deterministic upper bound on attenuation at every point and time is not supported.

For a transparent **illustrative extrapolation**, anchor equivalent loss at 117 dB at 6,194 km (rounded daytime reconstruction), and apply an assumed incremental attenuation slope a of 4–5 dB/1,000 km:

L_eq(d) = 117 + a(d − 6,194)/1,000 dB, with a separate 30 dB stress offset.

| Distance (km) | 4 dB/Mm | 5 dB/Mm | With +30 dB: low / high |
|---:|---:|---:|---:|
| 6,194 | 117.0 | 117.0 | 147.0 / 147.0 |
| 8,000 | 124.2 | 126.0 | 154.2 / 156.0 |
| 10,000 | 132.2 | 136.0 | 162.2 / 166.0 |
| 12,000 | 140.2 | 146.0 | 170.2 / 176.0 |
| 15,000 | 152.2 | 161.0 | 182.2 / 191.0 |
| 18,000 | 164.2 | 176.0 | 194.2 / 206.0 |
| 19,500 | 170.2 | 183.5 | 200.2 / 213.5 |
| 20,000 | 172.2 | 186.0 | 202.2 / 216.0 |

![Figure 13. Global distance extrapolation.](vlf_figures/10_global_distance.png)

*Figure 13. Engineering stress exercise, informed by [R19, R24, R25]. The original measured path is at left; the entire continuation is extrapolated. No geometric spreading correction or mode interference calculation has been performed.*

This exercise supports testing losses around 180 dB in unfavorable long-path conditions and 200–220 dB in extreme scenarios. It does **not** establish those values as worldwide limits. In particular, Taylor's frequency-dependent rates were measured over much shorter paths; using a constant 4–5 dB/Mm beyond 10,000 km assumes a uniform incremental rate despite changes in propagation direction and ground. Multi-mode solutions can differ radically. ITU-R P.684 provides waveguide methods for frequencies below about 60 kHz [R27], a more appropriate starting point for a site-specific simulation.

## 11. Annual reliability: the requested 95% criterion

Interpret “several consecutive days” as 72 h for illustration. Let D_max(y,x) be the longest outage during year y at receiving location x, using a defined operational message/observation deadline. For simultaneous worldwide service over a specified coverage domain Ω, a precise target is:

**P[max over x in Ω of D_max(y,x) > 72 h] ≤ 0.05.**

This is a joint annual outage-duration criterion, not the same as 95% time availability or a 95th percentile instantaneous path loss. One must define whether it applies to every receiving site simultaneously, any one preselected site, or a percentage of geographic area, and whether it includes receiver and transmitter downtime. This report assumes a single transmitter, an illustrative 72 h threshold and geographic-wide coverage, but no grid or endpoint has been supplied.

| Reliability quantity | Interpretation |
|---|---|
| 95% time availability | 18.26 days of cumulative downtime in a 365.25-day year |
| 99% time availability | 3.65 days of cumulative downtime |
| 95% probability of no >72 h annual outage | At most 5% of years contain any qualifying prolonged outage |
| Poisson illustration | Qualifying-event rate ≤ −ln(0.95) = 0.0513/year; mean interval ≈ 19.5 years |

The Poisson result is illustrative only; storm events cluster, solar activity changes over an approximately 11-year cycle, receiver outages may be correlated, and a worst-site criterion introduces spatial dependence. Even if no qualifying failures were observed, at least 59 independent representative years would be needed to place the one-sided 95% binomial upper bound below 5% (1 − 0.05^(1/59) ≈ 4.95%). Real records need not satisfy independence or stationarity. An empirical loss quantile alone cannot demonstrate this service requirement.

**Finding:** No reviewed source supplies a multidecade, calibrated, globally representative 8.27 kHz dataset that supports the requested probability. Therefore 200 dB is a severe stress case and 220 dB an extreme stress case, not an availability certification. Even 220 dB is not a hard physical bound. The assumed 50 mW system fails the ideal coherent SNR example at these stress levels by a wide margin.

## 12. Validation requirements, audit and limitations

A meaningful engineering assessment would require the following inputs and evidence, which are not available in this report: transmitter location and measured radiated field; calibrated receiving site geometry/impedance and local noise; coverage grid and service definition; time-varying narrowband waveguide modeling including polar disturbances; validated multi-year amplitude, phase and noise records, with outage events evaluated jointly across sites. Any assessment of message reliability also needs the actual waveform, latency requirement, decoder error statistics, synchronization losses and a distinction between unavailable service and merely elevated attenuation.

### Audit of earlier discussion

| Earlier item | Treatment in this report |
|---|---|
| −164 dBm/Hz “thermal” floor | Retained as matched electronics-plus-reference thermal noise with 10 dB NF; actual 290 K thermal is −174 dBm/Hz. |
| −90 / −76 / −66 dBm/Hz | Retained as plausible earlier presets, revised to −90 / −80 / −70; not surveyed medians. |
| Direct use of Fraser-Smith noise factors | Qualified by the paper's 6 dB crossed-loop/monopole reference difference and independent field calculation. |
| 2 mW radiated at 10 kW | Possible but implies ~67 dB efficiency loss; 50 mW adopted by user. |
| 10–20 ft top loading | Diameter assumed; capacitance model crude, ideal 6 dB gain not expected. |
| 190 dB generic transoceanic loss | Not supported as a typical Atlantic loss with this RX reference; plausible extreme global stress scenario. |
| 115 / 135 dB nominal | Atlantic anchored to one experiment; Pacific extrapolated. |
| 140 / 165 dB severe | Stress tests only; no route-specific percentile. |
| 200–220 dB worldwide | Severe/extreme stress tests only; 95% reliability unverified. |
| Earlier report of a precise 2019 noise estimate | Not independently re-established in this review; excluded from the quantitative evidence. |

### Scope and reproducibility

The report uses the actual published results when identifiable and marks self-reported amateur observations, engineering assumptions and derived values. Prior interactive calculators have been replaced by static plots and data tables. These reproduce their mathematical content without assuming interactive controls in a PDF. The companion archive contains the Markdown, all figure PNGs, CSV tables and Python source; the source uses NumPy and Matplotlib. Data are calculated from the specified assumptions unless identified as published measurements. The study did not run LWPC, a full electromagnetic solver, a solar-cycle outage simulation, or a field experiment. Exact site, antenna design and service requirements are unresolved. The RSGB handbook and Stanford PDF page renders were unavailable to the web screenshot tool; accessible text and publisher/repository records were used instead. Taylor's attenuation graph and the ITU handbook disturbance discussion were visually inspected. No new claim of regulatory permission or safe high-voltage implementation is made.

## References

The identifiers below are used in the text. Journal papers and standards are primary evidence; operator reports and amateur-news summaries are supplementary. Links were checked during report preparation where available. No full figures from copyrighted papers are reproduced.

**R1.** ARRL (6 June 2014). [Radio Amateur’s Sub-9 kHz VLF Signal Detected Across the Atlantic](https://www.arrl.org/news/radio-amateur-s-sub-9-khz-vlf-signal-detected-across-the-atlantic). Distance, ERP, SNR, bandwidth and receiver directionality.

**R2.** ARRL (2017). [Tiny LF Signal Makes the Hop from Newfoundland to the UK](https://www.arrl.org/news/tiny-lf-signal-makes-the-hop-from-newfoundland-to-the-uk). 8.27 kHz, 10 µW ERP and seven-hour message.

**R3.** ARRL (11 January 2021). [New Amateur VLF Transatlantic Record Set](https://www.arrl.org/news/view/new-amateur-vlf-transatlantic-record-set). Reported 10 mW radiated, 50-character message at 8.271 kHz.

**R4.** Moritz, J., RSGB Radio Communication Handbook, 11th ed., chapter 10, [Low Frequencies: Below 1 MHz](https://msr.zapto.org/radio/RSGB/Radio_HBK_11th_E/Handbook/10-Low%20Frequencies.pdf), particularly §10.22. Capacitance estimates, effective height, short-vertical radiation resistance and ERP conversion. Mirror of handbook; approximate LF formulas extrapolated to VLF.

**R5.** Trainotti, V., & Dorado, L. A. (2004/2005). [Short Low- and Medium-Frequency Antenna Performance](https://www.researchgate.net/publication/3305445_Short_low-_and_medium-frequency_antenna_performance). IEEE work reprinted in QEX, May/June 2005. Top-loading, input resistance and antenna-current model.

**R6.** K7PO / WH2XXP (September 2017). [Re: VLF: getting on 8.970 kHz](https://klubnl.pl/rsgb_lf_group-archives/cgi-bin/mesg.cgi?a=rsgb_lf_group&i=15ea7c93cb5-c0c-19253%40webjas-vab024.srv.aolmail.net). Amateur mailing-list observation of 228 Ω at 8.275 kHz.

**R7.** DK7FC (February 2017). [Re: VLF: Weekend carrier on 8270.005 Hz](https://klubnl.pl/rsgb_lf_group-archives/html/rsgb_lf_group/2017-02/msg00094.html). Amateur reported coil and ground losses totaling approximately 400 Ω.

**R8.** Fraser-Smith, A. C. (2007). The effective antenna noise figure F_a for a vertical loop antenna and its application to extremely low frequency/very low frequency atmospheric noise. *Radio Science*, 42. [doi:10.1029/2005RS003387](https://doi.org/10.1029/2005RS003387). Table 1 and §2–4.

**R9.** Cohen, M. B., Inan, U. S., & Paschal, E. W. (2010). Sensitive Broadband ELF/VLF Radio Reception With the AWESOME Instrument. *IEEE Transactions on Geoscience and Remote Sensing*, 48(1), 3–17. [Stanford PDF](https://vlf.stanford.edu/wp-content/uploads/2010/07/2010-01.pdf); [accessible article record/text](https://www.researchgate.net/publication/224597293_Sensitive_broadband_ELFVLF_radio_reception_with_the_AWESOME_instrument).

**R10.** Australian Space Academy. [VLF propagation and noise](https://www.spaceacademy.net.au/spacelink/vlf/vlf.htm). Educational field-noise rule of thumb at 10 kHz.

**R11.** Amateur LF group (January 2017). [RE: VLF: Carrier on 8270 Hz](https://klubnl.pl/rsgb_lf_group-archives/html/rsgb_lf_group/2017-01/msg00162.html). Estimated noise following blanking; optimized 1–2 fT/√Hz was anticipated, not confirmed.

**R12.** Nicholson, P. (December 2017). [Re: LF: RE: Todmorden receiver](https://klubnl.pl/rsgb_lf_group-archives/html/rsgb_lf_group/2017-12/msg00058.html). Receiver noise and blanked natural-noise comparison.

**R13.** Raab, F. H. (2010). Noise model for low-frequency through-the-Earth communication. *Radio Science*, 45. [doi:10.1029/2010RS004378](https://doi.org/10.1029/2010RS004378). Vermont field measurements, impulsive noise and man-made interference.

**R14.** A new VLF/LF atmospheric noise model (2007). *Radio Science*. [doi:10.1029/2006RS003513](https://doi.org/10.1029/2006RS003513). VALERIE model, 10–80 kHz, Atlantic-region validation.

**R15.** ITU-R P.372. [Radio noise, version history](https://www.itu.int/rec/R-REC-P.372/en); [P.372-17 (2024)](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.372-17-202408-I%21%21PDF-E.pdf). Reference noise definitions and environmental modeling; no direct 8.27 kHz suburban median asserted here.

**R16.** ARRL (2017). [Radio Amateurs Continue to Plumb the Spectral Depths](https://www.arrl.org/news/radio-amateurs-continue-to-plumb-the-spectral-depths). W4DEX 7,173 km message report.

**R17.** Nicholson, P. (June 2014). Detailed W4DEX reception report, [reposted in the VLF experimental discussion](https://136.su/index.php?topic=6.30). 0.05 fT night, 0.02 fT day; cross-checked against ARRL [R1] for other parameters. Repost rather than original raw observations.

**R18.** Hutchins, M. L., Jacobson, A. R., Holzworth, R. H., & Brundell, J. B. (2013). Azimuthal dependence of VLF propagation. *Journal of Geophysical Research: Space Physics*, 118. [doi:10.1002/jgra.50533](https://doi.org/10.1002/jgra.50533). [Author-hosted PDF](https://wwlln.com/publications/hutchins2013jgra50533.pdf).

**R19.** Taylor, W. L. (1960). Daytime Attenuation Rates in the Very Low Frequency Band Using Atmospherics. *Journal of Research of the National Bureau of Standards-D*, 64D(4), 349–355. [NIST PDF](https://nvlpubs.nist.gov/nistpubs/jres/64D/jresv64Dn4p349_A1b.pdf), particularly Fig. 7, printed p. 353.

**R20.** Empirical Parameterization of Broadband VLF Attenuation in the Earth-Ionosphere Waveguide (2023). *Journal of Geophysical Research: Space Physics*. [doi:10.1029/2022JA030742](https://doi.org/10.1029/2022JA030742).

**R21.** Schneider, H., Wendt, V., Banys, D., Clilverd, M., & Raita, T. (2024). Processing of VLF Amplitude Measurements: Deduction of a Quiet Time Seasonal Variation. *Radio Science*, 59, e2023RS007834. [doi:10.1029/2023RS007834](https://doi.org/10.1029/2023RS007834), §4.

**R22.** ITU. *The Ionosphere and Its Effects on Radiowave Propagation*, §4.2.5, printed p. 39. [Handbook PDF](https://durenberger.com/wp-content/uploads/2019/11/R-HDB-32-1998-PDF-E.pdf#page=53). Polar cap event duration, ice paths and geomagnetic after-effects.

**R23.** CCIR (1990). *Reports of the CCIR, Annex to Volume VI*. [ITU historical PDF](https://search.itu.int/history/HistoryDigitalCollectionDocLibrary/4.283.43.en.1014.pdf#page=45). Historical polar path attenuation observations.

**R24.** Clilverd et al. (2005). Modeling a large solar proton event in the southern polar atmosphere. *Journal of Geophysical Research*. [doi:10.1029/2004JA010922](https://doi.org/10.1029/2004JA010922), §6.

**R25.** Clilverd et al. (2006). Modeling polar ionospheric effects during the October–November 2003 solar proton events. *Radio Science*, 41. [doi:10.1029/2005RS003290](https://doi.org/10.1029/2005RS003290), observations in §3.

**R26.** NOAA Space Weather Prediction Center. [NOAA Space Weather Scales](https://www.swpc.noaa.gov/noaa-scales-explanation). General severity and occurrence information; not a narrowband VLF reliability model.

**R27.** ITU-R P.684-8 (2022). [Prediction of field strength at frequencies below about 150 kHz](https://www.itu.int/rec/R-REC-P.684/en). Waveguide-based prediction methodology for low frequencies.
