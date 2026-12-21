# Satellite receiver noise and two-leg C/N₀

**Spacecraft condition update.** The [illumination, supply, sharing and drift study](spacecraft-health.md) describes the Variable simulation default. Earlier fixed-gain examples and duty cycles are retained under their original assumptions. Simulated hardware condition is independent of TLE age and is never a live service prediction.

**Current implementation.** The [per-mode transponder budget](transponder-budget.md) replaces the original carrier and uplink reference powers used below. The temperature model and independent noise combination still apply.

This December 2026 update accompanies the native `satellite/noise.hpp` model, Matrix satellite planning and transfer levels, and passive traffic audio. It corrects the common 500 K ground temperature, fixed −30 dB/K spacecraft G/T, unrelated audio amplitudes and arbitrary +15 dB relay SNR ceiling previously used in different paths. Preserve the former numerical exercises in [pass-link-budget.md](pass-link-budget.md) and [traffic-power.md](traffic-power.md) as results under their stated assumptions. Their values do not describe the new defaults.

The implementation provides bounded scenarios. Actual antenna patterns, front-end noise figure, payload gain, receiver temperature and loading remain unmeasured for these stations and spacecraft. Better models can be found. The parameters below should be replaced by independently calibrated equipment and observations when available. Neither a high simulated decode count nor agreement between planning and audio calibrates a physical link.

**21 December update.** The [revised relay calculation](relay-gain.md)
supersedes the per-carrier caps and the earlier audio power assumptions
below. It retains the reciprocal noise combination and adds independent
spacecraft temperature variation. The AO-7 G/T discrepancy and the
distinction between passband noise power and noise density are discussed
there. The original comparisons below retain their stated assumptions.

## What the literature supports

[ITU-R P.372-17, August 2024](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.372-17-202408-I%21%21PDF-E.pdf) describes external radio noise and its variability. Its outdoor man-made AWGN curve applies over 0.3–250 MHz for the specified environmental categories. Its simple galactic reference below about 100 MHz assumes a vertical antenna and neglects ionospheric shielding. Extending either reference without qualification to all antenna patterns, UHF, or the spacecraft footprint is unsupported. [ITU-R SM.2212](https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-SM.2212-2011-PDF-E.pdf) provides VHF/UHF amateur weak-signal noise reference values near 144 and 432 MHz. A reference level does not determine a particular antenna's sky-integrated temperature.

Carter et al., [B-GSM validation, 2025](https://arxiv.org/abs/2501.01417), evaluate a calibrated probabilistic sky model against synthetic data with calibration uncertainty. Their subsequent [calibrated sky model, 2025](https://arxiv.org/abs/2504.04503), combines 45–408 MHz diffuse maps with 40–200 MHz absolute measurements. It requires scale and zero-level corrections and retains position-dependent discrepancies. This supports convolution of calibrated sky maps with a measured antenna pattern, uncertainty propagation and sidereal-time variation as better future approaches. Its frequency range excludes the 435 MHz and microwave cases and does not directly calibrate this simulator.

[Breton et al., 2019](https://doi.org/10.1029/2019RS006893), measured street-scale VHF/UHF noise. Their geometry and bandwidth differ from satellite reception. The more recent [Meyer et al., 2024](https://doi.org/10.1029/2023RS007909), finds spatial structure consistent with a statistical point-source model for the studied Boston 25 MHz data. These measurements motivate retaining geography and spatial correlation. They do not provide a universal Cedar Park correction, and a location uncertainty circle does not imply a uniform noise environment throughout it.

[Quintana-Díaz et al., 2021](https://doi.org/10.3390/rs13163252), reports different interference behaviours in LUME-1's 435 MHz measurements. The [2023 follow-up](https://doi.org/10.1016/j.actaastro.2023.08.010) examines 437.28 MHz observations from 2022–2023 and finds substantial differences over a small frequency separation, including stronger interference and different occupied widths. Its public [author manuscript](https://rogerbi.folk.ntnu.no/publ/2024_Acta_A_LUME-1_UHF-measurements.pdf) has “2024” in the filename, while the paper itself was published in 2023. This spacecraft is a separate measurement platform. Its results support preserving non-Gaussian interference cases and reject an assumption that a single white-noise temperature describes all amateur satellite channels.

The [ITU Earth-space propagation handbook](https://www.itu.int/dms_pub/itu-r/opb/hdb/R-HDB-27-1996-PDF-E.pdf) explains antenna noise contributions and Earth filling a spacecraft antenna beam. A broad antenna and an Earth-pointing narrow beam have different integrated temperatures. The [satellite communications handbook](https://www.itu.int/dms_pub/itu-r/opb/hdb/R-HDB-42-2002-PDF-E.pdf) supports adding the independent noise-to-carrier ratios of a transparent two-leg link. Refer every contribution to a common signal plane.

## Equations and reference planes

For receiver noise factor F, feeder linear loss L, feeder physical temperature Tf and standard reference temperature T₀ = 290 K, the equivalent electronics contribution referred to the antenna terminals is

\[
T_{electronics}=(L-1)T_f+L T_0(F-1).
\]

The wanted received carrier is also referred to those terminals. Do not subtract the feeder signal loss a second time after using this formula with antenna-terminal signal power. Antenna temperature adds in linear kelvins. Noise factor in dB and separate noise temperatures cannot be added directly.

For each leg, using carrier power C in dBW and its own receiving system temperature,

\[
(C/N_0)_{dBHz}=C-10\log_{10}(T_{sys})+228.599167.
\]

The implementation assumes 0 dBi spacecraft receive gain for the LEO arithmetic. Actual spacecraft G/T needs both gain and noise temperature. For independent transparent-relay noises, in linear units,

\[
(C/N_0)_{end}^{-1}=(C/N_0)_u^{-1}+(C/N_0)_d^{-1}.
\]

Equal leg ratios incur 3.0103 dB combination loss. In the limit of high ground receive gain, forwarded spacecraft noise bounds the end-to-end ratio by the uplink ratio. Increasing the ground receive gain can therefore help by much more than the former +15 dB artificial ceiling allowed, until this physical limit matters. Interference and gain compression require additional models.

The assumed wanted carrier EIRP follows uplink drive one-for-one below its reference operating point and is capped at an explicitly assumed share above it. Noise temperature does not change that transfer gain or cap. The planning reference retains 10 mW wanted LEO EIRP at a 40 W isotropic 1000 km uplink and 100 mW wanted GEO EIRP at the existing equipped-station reference. These values are sensitivity assumptions, with no claim of entitlement or measured per-user allocation. Current spacecraft state can invalidate the entire assumed operating point.

## Implemented scenario parameters

The ground electronics use 4 dB receiver NF, 1 dB feeder loss and 290 K physical feeder temperature, giving 627.061 K referred to the antenna terminals. These are equipment assumptions. IC-7100 oscillator stability does not establish its receive NF. A preamplifier at the antenna and a known feeder may produce a substantially different effective temperature. A microwave downconverter/LNB needs its own measured cascaded noise model.

The broad ground antenna sees half warm Earth and half modeled sky, independently of the selected directional signal gain. The sky reference is logarithmically interpolated between 29 MHz, 100 MHz, 144 MHz, 435 MHz, 1 GHz and 10 GHz. Its respective temperatures are approximately 20,000 K, 1154.5 K, 290 K, 36.5 K, 6 K and 2.73 K. This interpolation reconciles the chosen reference anchors. It does not implement a full sky map, solar event, ionospheric transfer or antenna integration.

The Typical preset adds assumed broadband terrestrial temperatures of 3000, 800, 300, 100, 30 and 10 K at those same frequencies. Quiet multiplies that addition by 0.1 and Noisy by 10. These labels are scenarios, separate from ITU environmental classifications. They are not confidence bounds or a worst-case envelope. A residential P.372 curve at 145 MHz can exceed 5000 K before other contributions. Strong indoor electronics, thunderstorms, a nearby transmitter, solar bursts or receiver overload can exceed even Noisy by a wide margin. Narrowband and impulsive interference cannot be represented faithfully just by raising this white-noise setting.

The unmeasured spacecraft electronics use 4 dB NF at HF/VHF/UHF, 3 dB at microwave, 0.5 dB feed loss and 290 K feeder temperature. The LEO antenna uses isotropic Earth filling. For Earth radius R and satellite altitude h, the Earth fraction of 4π steradians is

\[
q_E=\frac{1-\sqrt{1-(R/(R+h))^2}}2.
\]

For the GEO payload, the scenario assumes an Earth-pointing beam filled by Earth. Earth brightness is 290 K plus assumed footprint-average terrestrial additions at the uplink frequency. This average is independent of the listener's selected local noise. It has no inference from that one station's environment. Actual antenna lobes, attitude and spatially concentrated uplink interference may dominate the error.

Unknown altitude uses a documented rounded altitude per catalog object. Survey geometry supplies actual propagated altitude. At microwave, an assumed dry zenith opacity of 0.008 contributes both signal attenuation and atmospheric thermal emission using a bounded plane-parallel slant factor. This is a simple sensitivity case, not a substitute for P.618 weather and propagation modeling.

| Reference mode | Typical ground Tsys K | Spacecraft Tsys K | Quiet / Noisy ground K |
|---|---:|---:|---:|
| RS-44, 1300 km altitude | 890.040 | 833.494 | 800.231 / 1788.128 |
| JO-97, 600 km | 1209.792 | 648.031 | 943.223 / 3875.486 |
| AO-7 A, 1450 km | 13327.574 | 832.471 | 10671.603 / 39887.283 |
| AO-73, 630 km | 1209.428 | 646.793 | 943.031 / 3873.397 |
| FO-29, 1000 km | 889.951 | 836.397 | 800.205 / 1787.414 |
| QO-100, 35786 km, 45° elevation | 784.957 | 655.556 | 775.957 / 874.957 |

These are theoretical software reference values. Extra digits permit reproducibility and do not express physical accuracy. At RS-44's 1000 km two-leg 45° reference, the default planning C/N₀ changes from 33.38 to 30.87462 dB-Hz. The difference affects supported calendar, rate and pass eligibility. At AO-7's HF downlink, the changed noise assumption is much more consequential than at UHF. This must not be hidden by changing output power to restore a previous decode count.

## Traffic audio and validation

The same `relay_budget` calculation produces traffic C/N₀. Conversion to the 2500 Hz FT convention subtracts 10 log₁₀(2500). The normalized audio noise remains at 0.06 RMS over 0–4000 Hz, and signal amplitude changes to obtain that ratio. Thus automatic audio display gain does not create a physical SNR improvement. Burst instrumentation averages the isolated waveform energy before USB filtering and other callers. Decoder success still depends on the real waveform, motion, filter response, fading and concurrent interference.

The two illustrative controlled LEO digital callers retain 5/10 mW RS-44 and 0.5/1 mW JO-97/AO-73 carrier caps. Their bounded uplink power control compensates geometric loss until the assumed available EIRP runs out. The weak fixed-drive class and analog traffic use lower carrier shares. QO-100 traffic uses a separate illustrative 1 W wanted EIRP and equipped uplink. It does not describe an IC-7100 operating directly at 2.4/10 GHz. Distinct caller assumptions explain a difference from Matrix's default carrier allocation.

Normalizing each isolated carrier to its own two-leg C/N₀ does not simulate a complete common payload noise pedestal, shared AGC, intermodulation or gain memory for many simultaneous users. The auxiliary caller remains an interference scenario, without a second artificial independent receiver floor. Full payload gain/noise state and measured loading are worthwhile future improvements. Direct beacons retain their former illustrative amplitude reference, corrected by the ground system-temperature ratio. They bypass the uplink noise calculation, and their absolute EIRP remains uncalibrated.

Native regressions check the feeder reference-plane equation, equal-leg combination, the spacecraft-noise high-gain limit, local environment independence from spacecraft noise, altitude filling and HF/VHF/UHF differences. They also compare actual generated FT audio energy with burst SNR, verify the selected noise environment changes that energy, preserve inverse-square range and bounded uplink-control behaviour, and recover real FT4/FT8 payloads through the production detector. The RS-44 isolated 5 mW scenario at 1000 km yields about −8.484 dB in 2500 Hz after the specified deterministic fading. A former CW diagnostic at 0 dBi no longer exceeded its evidence threshold, so the positive CW fixture now specifies 6 dBi receive gain. The receiver threshold was retained.

Calibration should measure terminated-input noise, feeder loss, preamplifier configuration, antenna pattern, local broadband floor, narrowband interference, RF gain/AGC and filter equivalent noise bandwidth. Passive satellite measurements should retain quiet passes and outages. A fit to successful decoded contacts is selection-biased and cannot separately identify every station's transmit EIRP, satellite transfer gain and receive temperature. Where these inputs remain unknown, report the assumptions and compare plausible sensitivity ranges instead of treating a point estimate as a guarantee.

### Consequences for direct references

At the [five fixed RS-44 beacon visits](../../../tests/test_satellite_simulation.cpp) over Cedar Park with the exact station, the new 0 dBi Typical scenario retained only 23 measurements across three usable passes. It did not authorize an update. Five 30-second visits are not necessarily five usable groups. A 2.5 dBi comparison approximately compensates the 500 K to 890 K change in the receiver floor. It restores a fourth-pass validation at the exact site and retains that fit on the fifth pass. With the simulated receiver displaced within a five-mile area, the same gain still produces a rejection on the fifth pass. These are matched signal-level checks, without a new measurement of beacon power.
