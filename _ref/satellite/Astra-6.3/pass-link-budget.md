# Satellite link budgets and shared transponder power

**Current implementation.** Read the [per-mode amplifier and carrier calculation](transponder-budget.md) before using the historical scenarios below. The shared ratings, gain assumptions, automatic drive and Matrix pass examples have changed.

## Scope and evidence

A pass prediction gives range and line of sight, not received power. A linear transponder is an active shared relay. Its total rated output is neither the wanted signal's output nor a guaranteed budget for any one station. The [catalog](compiled-catalog.md) contains seven objects and eight frequency plans, with AO-7 A/B mutually exclusive. The [coexistence analysis](link-and-coexistence.md) treats receiver noise, occupancy and impact on other users in detail. The [traffic study](traffic-power.md) separates actual observations from illustrative traffic assumptions.

The numbers below are sensitivity exercises, not predictions, operating permissions, or measured Matrix performance. The lack of public spacecraft gain, receiver temperature, antenna pattern, per-carrier allocation and present operational state prevents a defensible universal link margin. In particular, a successful decode does not prove identification of a particular spacecraft or absence of interference.

## Physical model

Let A transmit and B receive. They can occupy different places, and both must be in the spacecraft footprint at the same time. Define the frequencies \(f_u,f_d\) in Hz and slant distances \(\rho_u,\rho_d\) in metres. The free-space loss in dB is

\[
 L(f,\rho)=20\log_{10}(4\pi f\rho/c).
\]

This is the far-field unobstructed baseline, following [ITU-R P.525-5](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.525-5-202411-I%21%21PDF-E.pdf). With EIRP in dBW, gain/temperature in dB/K, and other losses in dB, the separate thermal ratios in dB-Hz are

\[
 X_u=\mathrm{EIRP}_A-L_u-L_{u,\mathrm{other}}+(G/T)_s+228.60,
\]
\[
 X_d=\mathrm{EIRP}_{s,\mathrm{wanted}\to B}-L_d-L_{d,\mathrm{other}}+(G/T)_B+228.60.
\]

The constant is \(-10\log_{10}k\) for \(k=1.380649\times10^{-23}\) J/K. Here \(G/T=G_{\mathrm{dBi}}-10\log_{10}(T_{\mathrm{sys}}/\mathrm K)\) at a common reference plane. EIRP in the second equation is the **wanted carrier's** directional share, after the payload's gain, loading and antenna pattern. It is unknown without a transfer model or calibrated observations. It cannot be replaced with the total transmitter nameplate power. Account for feed and polarization losses once, and refer receiver noise temperature through the same feeder loss.

For a linear transparent relay with independent additive noises and consistent reference powers, the combined *linear* ratios in Hz obey

\[
 \frac{1}{x_{\mathrm{end}}}=\frac{1}{x_u}+\frac{1}{x_d},
 \qquad x_i=10^{X_i/10}.
\]

See [ITU Handbook on Satellite Communications, §2.3.4](https://www.itu.int/dms_pub/itu-r/opb/hdb/R-HDB-42-2002-PDF-E.pdf#page=105) and the [University of Toronto satellite-link notes, pp. 2–4](https://www.waves.utoronto.ca/prof/svhum/ece422/notes/23-satellite.pdf). Equal leg ratios give a 3.01 dB loss. If the ground measurement already includes forwarded satellite noise, do not add it again. Interference, clipping, nonlinearity, gain memory and frequency-dependent transfer can violate this simple model. Model those separately rather than treating every impairment as white noise.

At a flat noise density, \((C/N)_{\mathrm{dB}}=X_{\mathrm{dBHz}}-10\log_{10}(B/\mathrm{Hz})\). For active duration \(T\), \(E/N_0\) in dB is \(X_{\mathrm{dBHz}}+10\log_{10}(T/\mathrm{s})\). Use the actual waveform's active energy, time and detector losses. Neither quantity is a link margin until a measured receiver threshold for the specific signal, acquisition, fading, interference and desired success probability is subtracted. A ten-bit message includes the real framing, coding, synchronization, ID and possible retry durations. Avoid interpreting ten uncoded bits as ten transmitted symbols.

## What published power figures mean

| Plan | Public evidence | Limits for a budget |
|---|---|---|
| RS-44 V/u | [Radio Amateurs of Canada, 2023](https://www.rac.ca/mivahih/2023/10/November2023TCA-medium.pdf#page=26) reports 5 W downlink output. [AMSAT](https://www.amsat.org/two-way-satellites/rs-44/) describes the comparatively strong 60 kHz transponder. | Reported total output, not a guarantee of current average power or a per-user allocation. |
| JO-97 U/v | [AMSAT](https://www.amsat.org/two-way-satellites/jo-97/) documents 20 kHz and modes. | No calibrated usable current transponder output or G/T verified here. Do not substitute beacon power. |
| QO-100 NB | [AMSAT-DL guidelines](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/) specify band segments and relative operating levels. [AMSAT-DL station hardware](https://wiki.amsat-dl.org/doku.php?id=en:downconverter:overview) describes LNB and reference requirements. | Beam gain varies geographically. The beacon-relative limit is not an absolute EIRP measurement. A center frequency may be a reserved beacon segment. |
| AO-7 A | [AMSAT-DL](https://amsat-dl.org/amsat-oscar-7/) lists 1.3 W PEP, while [AMSAT's historical engineering account](https://www.amsat.org/wordpress/wp-content/uploads/2024/11/The-History-of-AMSAT-AO-7-Launched-November-15-2024_Journal.pdf#page=5) reports about 2 W PEP. | Preserve the discrepancy. Design-era PEP does not establish present continuous output; solar supply, health and loading matter. |
| AO-7 B | [AMSAT](https://www.amsat.org/two-way-satellites/ao-7/) and [AMSAT-DL](https://amsat-dl.org/amsat-oscar-7/) give 8 W PEP for the original HELAPS design. | A and B operate separately. Eclipse and power constraints can change service and gain. |
| AO-73 U/v | [AMSAT](https://www.amsat.org/two-way-satellites/ao-73-funcube-1/) gives 300 mW PEP for the eclipse transponder, and separately 30/300 mW telemetry beacon power. [AMSAT-UK](https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/) reports spin and temperature-related tuning effects. | A beacon is not proof the transponder is on. PEP is a peak envelope rating, not mean available continuous power. |
| FO-29 V/u | [AMSAT, 2022](https://www.amsat.org/ans-037-amsat-news-service-weekly-bulletins-for-feb-6/) reports 1 W downlink and an 801–1320 km orbit. | The [licensing notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/) restricts permitted modes. Do not recommend digital operation on technical feasibility alone. |
| TO-108 U/v | [AMSAT](https://www.amsat.org/two-way-satellites/to-108/) describes intermittent activity. | No verified present output or continuous availability here. A two-second on interval need not support a complete message. |

PEP is not a per-carrier RMS output, and no fixed percentage of it is an entitlement. When a total-power limit is applicable, write the wanted power as a fraction of **actual** output in the operating state and use the directional gain. The share depends on input power, gain, noise, other users and output backoff. An assumed 1% share costs 20 dB relative to that total, 0.1% costs 30 dB, and 10% costs 10 dB. These are arithmetic examples, not safe loading limits.

## Reproducible sensitivity examples

For a circular spherical-Earth scenario take Earth radius 6371 km and altitude \(h\). For elevation \(e\), slant range in km is

\[
 \rho=\sqrt{(R+h)^2-(R\cos e)^2}-R\sin e.
\]

For actual predictions use the SGP4 topocentric geometry and station height instead of this approximation. Equal A/B elevations in the following artificial self-return calculation are a convenience and do not establish contact between two locations. Representative altitudes are rounded assumptions. Assume 40 W ground TX and 0 dBi directional gain, 3 dB other loss per leg, spacecraft receive \(G/T=-30\) dB/K, ground receive 0 dBi with \(T_{\mathrm{sys}}=500\) K, giving \(G/T=-26.99\) dB/K. Assume an **achieved** directional wanted EIRP of −20 dBW for every LEO case. That last assumption is intentionally independent of the uplink and is not a claim that every relay can produce it. For QO-100 use 5 W into an assumed 0.6 m, 55%-efficient 2.4 GHz dish (about 21 dBi) and −10 dBW achieved directional satellite EIRP. The QO-100 receive omni is a mathematical comparison, not a recommendation or a claim of practical microwave sensitivity.

| Plan | Assumed h km | Elevation | Range km | Uplink dB-Hz | Downlink dB-Hz | Combined dB-Hz |
|---|---:|---:|---:|---:|---:|---:|
| RS-44 | 1300 | 90° | 1300 | 73.6 | 31.1 | 31.1 |
| RS-44 | 1300 | 10° | 3307 | 65.5 | 23.0 | 23.0 |
| JO-97 | 600 | 90° | 600 | 70.8 | 47.3 | 47.3 |
| JO-97 | 600 | 10° | 1932 | 60.7 | 37.2 | 37.1 |
| AO-7 A | 1450 | 90° | 1450 | 72.7 | 53.6 | 53.5 |
| AO-7 A | 1450 | 10° | 3563 | 64.9 | 45.7 | 45.7 |
| AO-7 B | 1450 | 90° | 1450 | 63.2 | 39.7 | 39.6 |
| AO-7 B | 1450 | 10° | 3563 | 55.4 | 31.8 | 31.8 |
| AO-73 | 630 | 90° | 630 | 70.4 | 46.9 | 46.9 |
| AO-73 | 630 | 10° | 2000 | 60.4 | 36.9 | 36.8 |
| FO-29 | 1000 | 90° | 1000 | 75.9 | 33.4 | 33.4 |
| FO-29 | 1000 | 10° | 2762 | 67.1 | 24.6 | 24.6 |
| TO-108 | 600 | 90° | 600 | 70.8 | 47.3 | 47.3 |
| TO-108 | 600 | 10° | 1932 | 60.7 | 37.2 | 37.1 |
| QO-100 NB | 35786 | 30° | 38609 | 31.8 | −16.0 | −16.0 |
| QO-100 NB | 35786 | 5° | 41121 | 31.2 | −16.5 | −16.5 |

Calculation uses the [catalog](compiled-catalog.md) centers and \(L=32.4478+20\log_{10}(f_{\mathrm{MHz}}\rho_{\mathrm{km}})\). For an aperture, \(G=\eta(\pi D/\lambda)^2\) in linear units. These illustrative outputs are rounded to 0.1 dB, much finer than the uncertainty in the assumptions. They are not measurements of any plan's actual gain. QO-100 center frequencies here are for arithmetic only, and the [band plan](compiled-catalog.md) must be checked before any use.

A 0.9 m 55%-efficient dish at 10.49 GHz has roughly 37 dBi idealized realized aperture gain. Assuming 200 K system temperature gives about +14 dB/K, approximately 41 dB more \(G/T\) than the synthetic omni. With all other assumptions unchanged, the QO-100 downlink rises to about 25 dB-Hz at 30°, and the uplink then matters. Converter loss, pointing and receiver temperature must be measured. A 5 W 0 dBi ground uplink instead of 40 W loses 9.03 dB in \(X_u\) **if** gain and output are unchanged. In a real linear payload reduced drive can reduce wanted output too. A 40 W transceiver connected to a nominal omni cannot directly supply the 2.4 GHz uplink or receive 10.49 GHz without appropriate converters and antennas.

The equations show why a fixed displayed 69.8 dB estimate is not a usable general result. A change in range by a factor of two adds 6.02 dB free-space loss per leg, and independent gain or noise changes can dominate. If both ranges increase, the combined loss is not obtained by blindly adding 12 dB. The bottleneck and gain control determine the result.

## A finite-transfer simulation scenario

The preceding table fixes the achieved output independently of input. A different, useful simulator scenario lets the signal output follow the uplink until an assumed ceiling. Define \(E_{\mathrm{ref}}\) as the hypothetical wanted directional EIRP at a reference station EIRP, range, antenna direction and payload operating point. In dB units, for unchanged frequency, spacecraft gain and other reference conditions,

\[
 E_{\mathrm{want}}=
 \min\big(E_{\mathrm{cap}},\ E_{\mathrm{ref}}+
 (\mathrm{EIRP}_A-\mathrm{EIRP}_{A,\mathrm{ref}})
 -20\log_{10}(\rho_u/\rho_{u,\mathrm{ref}})
 -(L_{u,\mathrm{other}}-L_{u,\mathrm{other,ref}})
 \big).
\]

For example, a trial LEO reference might be 40 W, 0 dBi, 1000 km, with \(E_{\mathrm{ref}}=-30\) dBW and an assumed wanted-signal cap of \(-20\) dBW. For QO-100 use its own reference, such as 5 W into the example 0.6 m dish at 38,000 km and a separately assumed reference and cap. These are arbitrary parameters for testing sensitivity. A different plausible gain or cap can reverse the apparent bottleneck. The hard minimum is a convenient bound and does not model real amplifier compression, collective loading, intermodulation or payload shutdown. Use a measured gain curve and shared output constraints where available.

At 2000 km with otherwise unchanged LEO conditions, the example gives \(-36.02\) dBW, versus \(-30\) dBW at 1000 km. At 500 km it gives \(-23.98\) dBW. At 250 km the unconstrained value is \(-17.96\) dBW and the illustrative cap yields \(-20\) dBW. A physical low orbit is not implied by the 250 km test. Reduce transmit power by 10 dB and the unsaturated output also falls 10 dB. These are useful unit-test expectations, not acceptance thresholds.

Represent a separately assumed elevation loss as a sensitivity scenario, for example an additional 0–6 dB as elevation falls from 30° toward 0°. There is no universal empirical law supporting that particular curve. Real obstructions and pattern nulls may exceed it or eliminate the path. Apply such a term only once per leg and retain a blocked-path case. In all cases compute both legs and the combined ratio. If a satellite is below the usable horizon, off, outside the passband, or lacks common visibility for A and B, this model cannot establish service.

## Bounding uncertainty and evaluating a real station

Use a parameter record for each plan and ground station, with units, direction, source, date, and provenance marked measured, published, assumed or unknown. Necessary fields include TX power at the antenna, directional realized gains and polarization, receive noise temperature, feed losses, satellite receive \(G/T\), transfer gain or measured wanted EIRP, payload state, occupied bandwidth, beacon reference and uncertainty. Unknowns should produce a range or an unavailable estimate. Do not label an assumed dB value as a measured margin. Make an explicit distinction between output cap and actual output. If only a cap is known it supplies an upper bound, not a prediction.

At 29 MHz, man-made and sky noise and propagation can dominate a nominal 500 K assumption. [ITU-R P.372](https://www.itu.int/rec/R-REC-P.372/en) describes external radio noise and its variability. The [ITU-R P.618](https://www.itu.int/rec/R-REC-P.618/en) Earth-space propagation methods cover frequency- and elevation-dependent effects, particularly relevant to the QO-100 microwave case. Neither predicts a specific receiver's local noise without site data. Terrain, polarization mismatch, spacecraft attitude, body shadowing, antenna nulls, feeder loss and low-elevation clutter can remove an otherwise geometrically visible path. At VHF/UHF, ionospheric effects and Faraday rotation can matter. Do not extrapolate a free-space estimate through an obstruction or null.

A calibrated pass study would record raw or calibrated relative power, receiver gain/AGC, audio bandwidth, time, station coordinates, satellite ephemeris, antenna orientation and the actual tracked frequency. Compare clean adjacent reference channels with filter-response corrections and enough averaging to quantify the uncertainty. A rise in spectrum power alone can be terrestrial interference. Doppler-consistent repeated tracks and identified decodes provide stronger evidence. Beacon levels may differ from the transponder signal path. Noise pedestal comparisons need linear power subtraction and matched settings. No observable pedestal is an upper bound on the measurement, not proof of zero forwarded noise.

To validate a simulator, use independent tests of the two legs, transponder operating point, and complete decoded delivery. Replay identical traffic and fading across candidate settings. Include a no-path case, low-elevation loss, nulls, noisy uplink, saturated payload, sparse traffic, an occupied passband, a disabled mode and a receiver with poor ground \(G/T\). Compare observed decode probability and duration to held-out captures, not just internally calculated SNR. Report assumptions and confidence, and do not invent success from geometric visibility alone. Link estimation can inform the operator without blocking a transmission. The [operating boundaries](operating-boundaries.md) and current payload rules remain applicable.

## Shared power and traffic

A transponder's total load includes forwarded noise and interference plus all wanted carriers. Gain compression can affect users far away in frequency. The [QO-100 WB measurement](https://destevez.net/2023/04/measuring-the-qo-100-wb-transponder-power-budget/) illustrates load-dependent beacon variation in a different, wideband payload. It is not a measured coefficient for the QO-100 NB or LEO spacecraft. The [coexistence analysis](link-and-coexistence.md) explains why low average spectral density does not prove negligible impact in a narrow victim filter. The [traffic study](traffic-power.md) provides observed examples and distinguishes actual reports from assumed arrival rates. Present simulation traffic as a scenario until a measured distribution of pass occupancy, signal levels, duty and frequency drift is available.

A research alternative is to infer transfer gain from permitted ordinary signals and calibrated passive reception, while explicitly modeling unknown transmitted power. Such observations usually identify only a product of path and equipment gains. They cannot determine absolute spacecraft EIRP, satellite receive noise or every station's load separately. Treat stronger constraints, better receive antennas, alternative coding, timing and pass selection as candidates to test. A better model may emerge as independent measurements become available.
