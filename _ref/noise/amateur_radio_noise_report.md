# Background radio noise on amateur bands

**Conservative upper envelopes · 1.8–420 MHz**  
Technical research report | 13 December 2026

## 1. Executive summary

This report estimates the upper end of ordinary ambient radio noise at 13 requested amateur-band frequencies under useful propagation, excluding dominant interfering transmissions, nearby lightning and severe local RFI. The reference scenario is a reasonably efficient outdoor receiving antenna in a residential/suburban setting; the quantity is available mean noise power spectral density (PSD) at its terminals. The figures are deliberately conservative planning values, not hard physical maxima, measured open-band percentiles or limits imposed by a standard.

**Recommended values** — all noise columns in dBm/Hz.

| Frequency (MHz) | Band | Region | ITU median [1] | Selected upper bound |
| ---: | --- | --- | ---: | ---: |
| 1.8 | 160 m | MF | −108.6 | **−85** |
| 3.5 | 80 m | HF | −116.6 | **−95** |
| 5.3 | 60 m | HF | −121.6 | **−100** |
| 7 | 40 m | HF | −124.9 | **−105** |
| 10.1 | 30 m | HF | −129.3 | **−110** |
| 14 | 20 m | HF | −133.2 | **−115** |
| 18 | 17 m | HF | −136.3 | **−120** |
| 21 | 15 m | HF | −138.1 | **−120** |
| 24 | 12 m | HF | −139.7 | **−125** |
| 28 | 10 m | HF | −141.6 | **−125** |
| 50 | 6 m | VHF | −148.6 | **−135** |
| 144 | 2 m | VHF | −161.3 | **−150** |
| 420 | 70 cm | UHF | — | **−160** |

The estimates retain the values from the initial analysis. The ITU baseline is calculated to one decimal place rather than rounded to integers. The 1.8–50 MHz values come from a newer residential regression plus an allowance and upward rounding; 144 and 420 MHz are estimated separately. A value less negative represents a higher noise floor.

**Use:** design a conservative receiver or link-budget case. Use 10–15 dB below the envelope as a preliminary less-noisy scenario, not as a measured median. On the lowest bands a location-specific atmospheric model can exceed the envelope.

## 2. Physical definition and overall visualization

![Figure 1. Selected upper envelope, ITU residential baseline, newer HF fit and thermal reference.](radio_noise_figures/01_noise_envelope.png)

*Figure 1. Calculated curves and engineering estimates; not a measured spectrum. Curves are stopped at their applicable upper frequency. The frequency axis is logarithmic.* [1, 2, 3]

The available noise from a matched antenna with effective noise temperature Tₐ has a spectral density kTₐ W/Hz. At the conventional reference temperature T₀ = 290 K, kT₀ = 4.004 × 10⁻²¹ W/Hz, or −173.98 dBm/Hz (rounded to −174). The external noise factor fₐ = Tₐ/T₀ is linear; Fₐ = 10 log₁₀(fₐ) is in dB relative to kT₀. Therefore:

- N (dBm/Hz) = −174 + Fₐ (dB).
- P (dBm) = N + 10 log₁₀(B), for a flat spectrum in equivalent noise bandwidth B (Hz).
- Ntotal = 10 log₁₀(Σ 10^(Nᵢ/10)), when independent contributions Nᵢ are expressed in dBm/Hz.

The PSD here is not a field strength, an S-meter reading or a receiver sensitivity specification. It depends on antenna directivity, efficiency, polarization and the angular distribution of the noise. A broadband noise floor can contain many weak overlapping emissions; identifiable carriers or a dominant digital signal should be masked or treated as interference, not counted as ambient noise.

The 290 K reference is not a universal lower bound on antenna temperature: a sky-pointed antenna can be colder. Conversely, receiver noise raises the measured system floor. Do not add a separate −174 dBm/Hz term to external noise factors that already include the relevant thermal background.

### Receiver-system reference plane

For a matched, lossless connection, receiver equivalent noise temperature is Tₑ = 290 × (10^(NF/10) − 1) K. Combine Tₐ + Tₑ before calculating total noise. A passive feedline with linear loss L and physical temperature Tₚ makes the antenna-referred system temperature Tsys = Tₐ + (L − 1)Tₚ + LTₑ. Thus UHF receiver NF and feedline loss can dominate a quiet antenna, but should not be silently included in an external noise table. A quiet antenna/system might yield around −174 to −168 dBm/Hz; this is scenario-dependent, not a physical lower bound.

## 3. Model derivation and reproducibility

### 3.1 Established and newer empirical models

ITU-R P.372-17 (2024), Part 6, Eq. 17 and Tables 1–2 [1], gives the outdoor median for man-made broadband noise as Fₐₘ = c − d log₁₀(f), with f in MHz. Thus N = −174 + c − d log₁₀(f). Fockens et al. [2], Table V, propose updated coefficients for 0.3–50 MHz using field-strength observations.

| Environment | ITU c | ITU d | 2019 c | 2019 d |
| --- | ---: | ---: | ---: | ---: |
| City | 76.8 | 27.7 | 89.2 | 32.6 |
| Residential | 72.5 | 27.7 | 83.3 | 33.6 |
| Rural | 67.2 | 27.7 | 74.7 | 34.6 |
| Quiet rural | 53.6 | 28.6 | — | — |
| Galactic | 52.0 | 23.0 | — | — |

ITU city, residential and rural curves apply over 0.3–250 MHz. The historic quiet-rural and galactic fits have more restricted regimes (0.3–30 MHz and 10–150 MHz, respectively, as tabulated in [2]); their physical interpretation is propagation-dependent. They are not extrapolated here.

ITU temporal upper-decile deviations are +11.0 dB (city), +10.6 dB (residential), and +9.2 dB (rural). The corresponding location deviations are 8.4, 5.8 and 6.8 dB. These are separate variability descriptors, not margins to add indiscriminately. An upper decile is exceeded about 10% of the relevant distribution; it is not a hard limit. [1]

### 3.2 Selected planning rule (1.8–50 MHz)

For residential/suburban conditions, set Nfit = −90.7 − 33.6 log₁₀(f). Apply a **+12 dB engineering allowance** and round toward higher noise to the next 5 dB step: Nupper = 5 × ceil((Nfit + 12)/5). The 12 dB allowance is inspired by the ITU temporal upper decile plus a small additional allowance; neither the newer study nor the ITU validates this hybrid rule as a percentile. Rounding adds 0 to just under 5 dB.

| MHz | ITU median | ITU +10.6 dB | 2019 fit | Fit +12 dB | Selected |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1.8 | −108.6 | −98.0 | −99.3 | −87.3 | −85 |
| 3.5 | −116.6 | −106.0 | −109.0 | −97.0 | −95 |
| 5.3 | −121.6 | −111.0 | −115.0 | −103.0 | −100 |
| 7 | −124.9 | −114.3 | −119.1 | −107.1 | −105 |
| 10.1 | −129.3 | −118.7 | −124.4 | −112.4 | −110 |
| 14 | −133.2 | −122.6 | −129.2 | −117.2 | −115 |
| 18 | −136.3 | −125.7 | −132.9 | −120.9 | −120 |
| 21 | −138.1 | −127.5 | −135.1 | −123.1 | −120 |
| 24 | −139.7 | −129.1 | −137.1 | −125.1 | −125 |
| 28 | −141.6 | −131.0 | −139.3 | −127.3 | −125 |
| 50 | −148.6 | −138.0 | −147.8 | −135.8 | −135 |

*All calculated noise values in dBm/Hz. Exact unrounded values are used for the ceiling operation.* For example, at 7 MHz the fit gives −119.1; adding 12 gives −107.1; upward rounding yields −105 dBm/Hz. At 24 MHz the unrounded adjusted value is about −125.07, so the ceiling is −125, not −120.

## 4. HF academic evidence: Netherlands measurements

Fockens, Zwamborn and Leferink [2] measured amateur-band noise across Dutch environments using a calibrated receiver and antennas. Their analyzed sample comprised 3 quiet-rural, 10 rural, 36 residential and 8 city sites (57 sites across environment groups; the campaign description lists 54 amateur premises plus five other sites, with two atypical sites excluded, whereas the conclusion summarizes 54 locations). The study used 500 Hz measurement windows and normalized to 2,700 Hz, targeting Gaussian-like background rather than identified signals. Data were collected during April–October windows chosen to minimize atmospheric noise; therefore these measurements are particularly relevant to local cumulative noise, not a direct sample of upper-tail nighttime open-band noise.

![Figure 2. Reported residential departures and standard deviations compared with fitted model differences.](radio_noise_figures/02_hf_measurements.png)

*Figure 2. Selected bandwise data transcribed from [2], Table III, residential row; fit difference calculated from [1, 2]. Error bars represent reported standard deviations, not confidence intervals or upper limits. The bandwise departure in field-strength dB maps to the same power-ratio dB for fixed frequency and reference antenna.*

| Band | Mean departure (dB) | SD (dB) | Band | Mean departure (dB) | SD (dB) |
| --- | ---: | ---: | --- | ---: | ---: |
| 160 m | +8.7 | 5.5 | 17 m | +4.7 | 5.6 |
| 80 m | +9.7 | 6.1 | 15 m | +4.9 | 6.4 |
| 60 m | +7.3 | 5.3 | 12 m | +1.1 | 7.0 |
| 40 m | +5.7 | 5.7 | 10 m | -1.7 | 5.2 |
| 30 m | +4.3 | 5.5 | 6 m | +0.1 | 6.8 |
| 20 m | +5.7 | 5.5 | — | — | — |

The reported increases were statistically significant for the residential and city samples except on the three highest bands (12, 10 and 6 m). The regression smooths across band-level scatter and may be above or below a measured band mean. The paper's Table V describes proposed, not adopted, ITU coefficients; using them outside the Netherlands introduces geographic uncertainty. [2]

Witvliet's 2024 review of ITU's outdoor man-made noise archive found 90,205 records as of 1 October 2024, but geographic coverage was limited to Europe, Japan and the United States. A large record count does not establish a representative global upper tail. [4]

## 5. VHF and UHF evidence (50, 144 and 420 MHz)

50 MHz is VHF and remains at the endpoint of the Netherlands regression; 144 MHz is VHF and 420 MHz is UHF. For the latter two, the HF regression is not extrapolated. NTIA's 2011 report [3] measured two residential and two business locations in the Boulder/Denver area at 112.5, 221.5 and 401 MHz. It acquired 1.16 MHz noise records every ten minutes over 24 hours for each frequency/location. Values below are the report's all-day external antenna noise factor statistics (Tables 3–4), converted using −174 dBm/Hz; they are not direct amateur-band measurements.

| MHz | Residential Fₐₘ (dB) | Residential PSD | Business Fₐₘ (dB) | Business PSD |
| ---: | ---: | ---: | ---: | ---: |
| 112.5 | 16.5 | −157.5 | 27.2 | −146.8 |
| 221.5 | 3.3 | −170.7 | 14.9 | −159.1 |
| 401 | — | — | 3.8 | −170.2 |

*PSD in dBm/Hz. At 401 MHz residential external noise could not be separated reliably from receiver noise; the missing datum is not zero or a measured limit. Business measurements are contextual, not the design target.*

![Figure 3. NTIA VHF/UHF measurements with upper-envelope estimates.](radio_noise_figures/03_vhf_uhf_measurements.png)

*Figure 3. NTIA medians and reported standard deviations from [3], Tables 3–4, the ITU residential baseline [1] and selected estimates. The 401 MHz residential point is omitted.*

**144 MHz:** ITU residential median = −161.3 dBm/Hz. Adding the historical 10.6 dB temporal upper-decile deviation gives −150.7; choose **−150 dBm/Hz**. NTIA's adjacent-frequency observations support the order of magnitude; the figure is not a measured 144 MHz percentile.

**420 MHz:** The outdoor ITU formula ends at 250 MHz. At 401 MHz, the NTIA business median is −170.2 dBm/Hz; the ITU indoor 425 MHz medians are −171 (residential) and −158 (city), with upper-decile increments +1 and +4 dB respectively [1, Table 3]. Indoor conditions are not directly transferable outdoors. **−160 dBm/Hz** is a deliberately high planning allowance, 10.2 dB above the nearby NTIA business median; this is judgment, not a fitted residential estimate. A noisier urban scenario might use −145 at 144 MHz or −155 at 420 MHz, also as judgment.

## 6. Open-band propagation and uncertainty

The target includes diffuse energy from distant thunderstorms, electrical activity and unresolved weak transmissions where propagation makes them audible in aggregate. It excludes a strong interfering station, narrow spectral lines and an unusually severe nearby source. RSGB observations [5] distinguish the persistent floor from episodic local noise and narrowband signals and report a modest reduction when upper HF bands closed. There is no universal numerical open-band correction in the sources reviewed.

| Frequency range | Background contributors and expected variability |
|---|---|
| 1.8–3.5 MHz | Atmospheric static from regional/distant lightning, cumulative electrical noise and nighttime skywave; largest seasonal variability. |
| 5.3–7 MHz | Atmospheric noise and skywave from distributed sources; night and summer can be noisier. |
| 10.1–14 MHz | Declining atmospheric contribution, aggregate human-made noise and galactic background; the mix varies with absorption. |
| 18–28 MHz | Galactic and human-made background; increased skywave reception during openings may change the baseline. |
| 50 MHz | Galactic/terrestrial background plus openings through sporadic E or other propagation mechanisms; antenna pointing matters. |
| 144–420 MHz | Sky and ground temperature, man-made emissions, antenna pattern and receiver noise; exceptional propagation is not modeled. |

ITU P.372-17, Part 5, provides seasonal and local-time atmospheric-noise maps at 1 MHz and frequency conversion curves. Part 7 gives a statistical combination method for noise sources. [1] For site-specific design, use the location, month, local-time block, antenna and propagation scenario to derive atmospheric noise independently, then combine in linear power. That calculation was not carried out here because no site or time distribution was specified.

### Sensitivity to additional unresolved background

If a second independent background component is weaker than the modeled one by 10 dB, the combined floor rises only 0.41 dB; equal powers add 3.01 dB. A component 10 dB stronger increases the combined level by 10.41 dB. These are mathematical examples, not measured transmission contributions; they illustrate why the 12 dB allowance cannot guarantee coverage in every open-band condition.

| Additional component relative to base | Increase in total PSD |
|---:|---:|
| −20 dB | +0.04 dB |
| −10 dB | +0.41 dB |
| −3 dB | +1.76 dB |
| 0 dB | +3.01 dB |
| +10 dB | +10.41 dB |

### Working uncertainty allowances (engineering judgment)

Allow order-of-magnitude uncertainty around the selected envelope: roughly ±10 dB at 1.8–7 MHz; ±5–10 dB at 10.1–50 MHz; and ±5–10 dB at 144–420 MHz. These are not statistical confidence intervals. Different antenna patterns, neighborhoods, thunderstorms or propagation can move the floor outside this range. A useful band is not necessarily a quiet one: usefulness depends on the desired signal and required SNR.

## 7. Receiver bandwidth conversion

For flat PSD, the equivalent noise bandwidth (ENBW) determines integrated power. A 50 Hz filter adds 16.99 dB; 500 Hz adds 26.99 dB; 2,400 Hz adds 33.80 dB; and 12,500 Hz adds 40.97 dB. Use actual ENBW, not necessarily the nominal channel spacing. Integrating a non-flat spectrum requires integrating its linear PSD over the filter response.

![Figure 4. Integrated noise versus amateur band for three bandwidths.](radio_noise_figures/04_bandwidth_conversion.png)

*Figure 4. Calculated from the selected upper envelope using P = N + 10 log₁₀(B). The band axis is categorical, not logarithmic.*

| MHz | PSD | 50 Hz | 500 Hz | 2,400 Hz | 12,500 Hz |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1.8 | −85 | −68.0 | −58.0 | −51.2 | −44.0 |
| 3.5 | −95 | −78.0 | −68.0 | −61.2 | −54.0 |
| 5.3 | −100 | −83.0 | −73.0 | −66.2 | −59.0 |
| 7 | −105 | −88.0 | −78.0 | −71.2 | −64.0 |
| 10.1 | −110 | −93.0 | −83.0 | −76.2 | −69.0 |
| 14 | −115 | −98.0 | −88.0 | −81.2 | −74.0 |
| 18 | −120 | −103.0 | −93.0 | −86.2 | −79.0 |
| 21 | −120 | −103.0 | −93.0 | −86.2 | −79.0 |
| 24 | −125 | −108.0 | −98.0 | −91.2 | −84.0 |
| 28 | −125 | −108.0 | −98.0 | −91.2 | −84.0 |
| 50 | −135 | −118.0 | −108.0 | −101.2 | −94.0 |
| 144 | −150 | −133.0 | −123.0 | −116.2 | −109.0 |
| 420 | −160 | −143.0 | −133.0 | −126.2 | −119.0 |

*PSD column in dBm/Hz; all bandwidth columns in dBm.* Example: 14 MHz at −115 dBm/Hz gives −81.2 dBm in a 2.4 kHz ENBW. At 420 MHz, −160 dBm/Hz gives −119.0 dBm in a 12.5 kHz ENBW.



## 8. Validation, limitations and bibliography

### Field validation workflow

1. Use a calibrated outdoor antenna and receiver. Record antenna type, orientation, feedline loss, gain, NF, bandwidth and AGC settings; check the receiver floor with a matched termination.
2. Select representative channels during actual openings, mask recognizable signals, avoid overload and log linear power. Estimate the floor using a consistent estimator (calibrated mean in unoccupied bins, or a robust estimator corrected for detector statistics).
3. Repeat across local times, seasons and sites. Report distributions conditional on the defined operating/open-band condition; track distinct storms and local sources separately.
4. Convert to dBm/Hz using ENBW and refer to a stated antenna/receiver plane. Compare observed percentiles and uncertainty to the selected envelope. Follow ITU-R SM.1753-2 [6] for more formal measurement design.

### Important limitations and version control

The in-force ITU-R P.372-18 was approved September 8, 2026 [7]. Its download could not be retrieved for full-text inspection; the verified coefficients, deciles and indoor values in this report are from P.372-17 (2024), not claimed to be unchanged in P.372-18. The Netherlands and Colorado studies differ in methods, dates, antennas and geography. No raw observation dataset, Austin-specific seasonal calculation, or independent aggregate-transmission quantification was used. The +12 dB allowance, 5 dB ceiling rule, 420 MHz selection and uncertainty ranges are report-author choices; the result is a planning envelope rather than a measured joint percentile.

### References

1. International Telecommunication Union, *Recommendation ITU-R P.372-17: Radio noise*, August 2024. Parts 4–7, especially Part 6 Eq. 17, Tables 1–3 and Fig. 39; Part 7 for combined noise. [Recommendation page](https://www.itu.int/rec/R-REC-P.372-17-202408-S/en) · [PDF](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.372-17-202408-I%21%21PDF-E.pdf).
2. T. W. H. Fockens, A. P. M. Zwamborn and F. Leferink, “Measurement Methodology and Results of Measurements of the Man-Made Noise Floor on HF in The Netherlands,” *IEEE Transactions on Electromagnetic Compatibility*, 61(2), 337–343, April 2019. Tables II–V, pp. 340–341. [DOI: 10.1109/TEMC.2018.2830512](https://doi.org/10.1109/TEMC.2018.2830512) · [Full text](https://ris.utwente.nl/ws/portalfiles/portal/88065162/Fockens.pdf).
3. J. A. Wepman and G. A. Sanders, *Wideband Man-Made Radio Noise Measurements in the VHF and Low UHF Bands*, NTIA TR-11-478, July 2011. Section 6.4, Tables 3–4, p. 41. [DOI: 10.70220/wqqjp3tf](https://doi.org/10.70220/wqqjp3tf) · [Full text](https://its.ntia.gov/publications/download/11-478.pdf).
4. B. A. Witvliet, “Gap Analysis of Ambient Electromagnetic Noise Measurements Stored in the ITU Data Banks,” *Sensors*, 24(21), 6832, 24 October 2024. Section 3. [DOI: 10.3390/s24216832](https://doi.org/10.3390/s24216832).
5. Radio Society of Great Britain, *Notes on the RSGB Observations of the HF Ambient Noise Floor*, version 3, March 2003. Sections 2, 4 and 6. [Full text](https://rsgb.org/main/files/2012/12/EMC_RSGB_HF_Ambient_Noise_Floor_2003.pdf).
6. International Telecommunication Union, *Recommendation ITU-R SM.1753-2: Methods for measurements of radio noise*, September 2012. [Recommendation page](https://www.itu.int/rec/R-REC-SM.1753/en).
7. International Telecommunication Union, *Recommendation ITU-R P.372-18: Radio noise*, September 2026, status/date verified; full text not reviewed. [Recommendation page](https://www.itu.int/rec/R-REC-P.372-18-202609-I/en).

## Appendix. Machine-readable data and text-only visualization

The accompanying CSV (`amateur_radio_noise_data.csv`) contains frequencies, baseline, adjusted fits, selected envelope and integrated powers. The table below is a portable subset for copy/paste. Empty values in the full CSV indicate a model is not applicable or not used.

```csv
frequency_mhz,band,upper_noise_dbm_per_hz
1.8,160 m,-85
3.5,80 m,-95
5.3,60 m,-100
7,40 m,-105
10.1,30 m,-110
14,20 m,-115
18,17 m,-120
21,15 m,-120
24,12 m,-125
28,10 m,-125
50,6 m,-135
144,2 m,-150
420,70 cm,-160
```

Text-only visualization, readable without image assets. Each `#` represents approximately 5 dB above −175 dBm/Hz (nearest increment). More characters indicate more noise.

```text
  1.8 MHz   -85  |##################
  3.5 MHz   -95  |################
  5.3 MHz  -100  |###############
    7 MHz  -105  |##############
 10.1 MHz  -110  |#############
   14 MHz  -115  |############
   18 MHz  -120  |###########
   21 MHz  -120  |###########
   24 MHz  -125  |##########
   28 MHz  -125  |##########
   50 MHz  -135  |########
  144 MHz  -150  |#####
  420 MHz  -160  |###
```

**Bottom line:** use the selected values as conservative design inputs for residential/suburban, operational amateur bands; use location- and time-conditioned measurements for an actual exceedance probability.
