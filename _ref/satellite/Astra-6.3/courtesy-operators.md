# Average power courtesy and operator guidance

**22 December 2026 UTC update.** The [revised envelope](#revised-envelope-and-drive)
and [mean demand study](automatic-demand.md) supersede the original
ripple and fixed-drive interpretation below. The operating evidence
and distinction between ground power and spacecraft loading still apply.

Research reviewed 20 December 2026. This note covers the seven spacecraft and eight modes in the [compiled catalog](compiled-catalog.md). It separates a transmitter setting from each spacecraft's operating guidance. The application remains offline and the operator remains responsible for frequency, emissions, equipment and permissions.

## A voice comparison

The ARRL handbook [RF Exposure and You, Table 5.4](https://www.arrl.org/files/file/Technology/RFsafetyCommittee/RF%20Exposure%20and%20You.pdf#page=55) gives conversational SSB a 20% duty factor without speech processing and 40% with heavy processing. The table assumes continuous transmitting time and includes voice characteristics and syllabic duty. It gives SSB AFSK 100%. These are exposure estimates, not spacecraft power limits. Speech, microphone level, processing and the observation interval all affect the result. The percentage of time an operator talks across a QSO is an additional factor.

For a constant-envelope tone at the same peak envelope power, a 20% average requires an RMS voltage factor of √0.20 = 0.4472. The corresponding average power change is −6.99 dB. A 40% comparison gives 0.6325 and −3.98 dB. Auto uses 20% for a possible exposure of a power-sensitive spacecraft. The comparison describes one kind of voice operation. The same publication even lists 50% for processed voice in [another table](https://www.arrl.org/files/file/Technology/RFsafetyCommittee/RF%20Exposure%20and%20You.pdf#page=137). A payload operator’s specific guidance and an actual return measurement remain necessary.

For the user-selectable 10%, 50% and 100% cases the voltage factors for constant scaling are 0.3162, 0.7071 and 1.0000, corresponding to −10, −3.01 and 0 dB. For a time-varying amplitude envelope the relevant quantity is the time mean of the **squared** amplitude, relative to the original waveform over the same scheduled interval. A smooth nonzero envelope can preserve continuous reception while varying with the scheduled symbols. Count ordinary quiet slots separately and define the averaging interval explicitly. A digital tone can remain nearly constant even when voice would have brief peaks.

Reducing energy at fixed duration and peak power costs sensitivity. In the ideal linear additive-noise case, the losses relative to the original signal equal the power changes above. Longer integration or repetition can recover energy at the cost of airtime, subject to coherence, acquisition, fading and protocol limits. The [two-leg budget](transponder-budget.md) and [shared-power study](spacecraft-health.md) describe additional effects. Lower average RF power can reduce a user's contribution to shared loading, but the effect on battery current, peaks and thermal stress is unknown. Compression, other users and protective circuits can change the outcome. No percentage guarantees protection.

## Which spacecraft trigger Auto?

The [offline classification](../../../include/datapump/satellite/courtesy.hpp) flags **AO-7** (both modes, solar-only and load sensitive), **AO-73** ([reduced battery capacity and eclipse management](https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/)) and **FO-29** ([JARL operation until low-voltage cutoff](https://www.jarl.org/Japanese/3_Fuji/fuji3-202210.htm)). There is positive evidence of a supply constraint for each. One or more potentially illuminated inputs select the same 20%. No matching input selects 100%. The list is an engineering judgment based on the reports below, independent of the simulated health scenario.

RS-44 fading, JO-97 telemetry failure, TO-108 intermittency and QO-100 shared power limits each have operational consequences. None by itself establishes the same supply problem. An unflagged spacecraft still needs ordinary low drive, monitoring, and observance of its operating rules. Revisit the list when there is direct evidence of a power problem, changed service, or a specific operating request.

## Evidence by spacecraft

| Mode | Evidence and limits | Consequence for Auto |
|---|---|---|
| RS-44 V/u | [AMSAT's RS-44 account](https://www.amsat.org/two-way-satellites/rs-44/) describes a sensitive receiver and a relatively strong transmitter. [Early reports](https://www.amsat.org/ans-124-amsat-news-service-weekly-bulletins-for-may-3rd/) describe low-power contacts and periodic fades. A fade is not evidence that additional uplink power is needed. | No quantitative average-duty instruction was found in these accounts. RS-44 alone leaves Auto at 100%. Check for other receivers on the same uplink and retain the peak-drive and monitoring precautions. |
| JO-97 U/v | [FUNcube's JY1Sat launch account](https://funcube.org.uk/2018/11/15/jy1sat/) identifies its linear relay. [AMSAT's status summary](https://www.amsat.org/live-linear-satellites/) reports telemetry inoperative. Relay operation and telemetry availability are separate. | No quantitative average-duty instruction was found in these sources. Do not assume that a failed beacon removes the possibility of a working relay. |
| QO-100 NB | [AMSAT-DL's operating guidelines](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/) describe band segments, full-duplex monitoring, keeping signals below beacon level and reducing uplink power when LEILA flags excessive signals. [The operator's band-plan update](https://amsat-dl.org/en/new-qo-100-band-plan/) describes increased occupancy and interference marking. | Relative downlink level and segment guidance remain essential. There is no universal duty percentage to convert from a beacon level. A lower mean does not excuse an excessive peak or an unsuitable segment. |
| AO-7 A | [King and the Wiesenmeyers' 2024 engineering account](https://amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=35) describes solar-limited service, loading and distortion. It suggests that around 10 W uplink EIRP is likely sufficient for multiple users sharing the transponder. Mode A and B have different RF paths. | The 10 W example is EIRP, not a 10% duty request. Use 20% for potential exposure and check the drive and the actual active mode. |
| AO-7 B | [The same engineering account](https://amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=35) describes chirp from bus voltage changes and saturation when combined demand exceeds solar power. Its reported behavior varies with loading. | One spacecraft has one power bus in the model. Do not infer a specific average-duty threshold from the historical observations. Both modes merit consideration where their uplink passbands overlap the emitted signal. |
| AO-73 U/v | [The FUNcube team](https://funcube.org.uk/working-documents/latest-two-line-elements/) recommends at most 5 W into a 7 dBi antenna. Its [dashboard notes](https://funcube.org.uk/category/groundstation/telemetry-decoding-software/) also describe cold-dependent uplink shifts. The power and antenna example corresponds to about 25 W EIRP before feed losses. | This is a ground uplink recommendation, not a spacecraft output or an average-duty percentage. It cannot be achieved by setting a courtesy percentage alone. |
| FO-29 V/u | [JARL's specifications](https://www.jarl.org/Japanese/3_Fuji/spec/spec.htm) describe the analog relay. [AMSAT's status summary](https://www.amsat.org/live-linear-satellites/) describes scheduled activation and a low-voltage cutoff. [AMSAT's licensing notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/) reports SSB/CW limitations for the original license. | No quantitative average-duty instruction was found in these sources. Digital feasibility and operator permission are separate. A courtesy setting does not grant permission. |
| TO-108 U/v | [The CAMSAT release](https://www.amsat.org/wordpress/wp-content/uploads/2019/12/CAMSAT-News-Release-for-CAS-6-Satellie.pdf) gives design specifications. [AMSAT's status summary](https://www.amsat.org/live-linear-satellites/) describes intermittent service of roughly 2 s on and 5 s off. | A spacecraft on/off service ratio is different from the requested ground transmission average. No quantitative average uplink instruction was found in these sources. Do not assume a precisely recurring schedule or a safe power level. |

The cited sources are a dated evidence set. Absence of a percentage in them does not establish that no operator has ever issued one. A historical design rating or a peak-to-beacon comparison cannot be converted into an average-duty recommendation without measurements of the relevant transfer curve and power supply. A [general AMSAT operating discussion](https://mail.amsat.org/archives/pipermail/amsat-bb/2015-July/054255.html) explains why excessive uplink power affects shared linear transponders. This is community advice and does not replace payload-specific guidance.

## Overlap and scope

The [AMSAT linear list](https://www.amsat.org/live-linear-satellites/) and [compiled catalog](compiled-catalog.md) identify input passbands. RS-44, FO-29 and AO-7 A share parts of 2 m. JO-97, AO-73 and TO-108 occupy distinct portions of 70 cm in the nominal catalog, with gaps. AO-7 B uses a different part of 70 cm. QO-100 NB uses 2.4 GHz. For potential overlap compare actual emitted RF, occupied bandwidth, spacecraft Doppler and prediction uncertainty with each spacecraft's input band. Downlink overlap alone does not establish uplink exposure. A converter can move the actual RF away from the radio dial.

An enabled target does not identify the spacecraft receiving an uplink. Unknown antenna patterns, sidelobes, propagation and spacecraft status limit predictions. Consider potentially illuminated spacecraft even if they are disabled as targets. A low geometric elevation or stale elements add uncertainty. Any horizon or age cutoff is an engineering assumption and should be visible to the operator. A negative overlap result cannot prove safety. The operator can choose any offered setting and must check the applicable guidance and monitor the actual return.

Keep the setting confined to satellite sessions and default other sessions to the existing full-power waveform. Preserve peak limits and the ordinary 100% receive path. A change of tab during a transmission must not change the envelope halfway through the scheduled word. The user can compare power with the same peak reference and scheduled airtime. Measured RF may differ from audio scaling because of radio ALC, drive, external amplifiers and converter behavior. Check mean and peak power with suitable equipment into a load before relying on the modeled reduction.

## Implemented overlap estimate

For predicted outward radial rates \(v_t\) to the target and \(v_i\) to each sensitive input, the nominal received frequency at that input is

\[
f_i=(f_{t,\mathrm{up}}+\Delta f)\frac{1-v_i/c}{1-v_t/c}.
\]

This uses first-order Doppler on each leg and the target's planned uplink at the spacecraft. It excludes a converter's intermediate frequency. An inverting transponder changes the mapping to its downlink. It does not invert this uplink calculation. With a 145.965 MHz RS-44 target, a −15 kHz offset puts the carrier near the 145.950 MHz edge of AO-7 A. A decision using the center of the selected mode alone can miss that exposure.

The selected satellite and each candidate use their own current orbital phase adjustments. A corrected rise or set of a disabled receiver can therefore change another relay's forecast. As in the map, a correction is valid within seven days of its reference epoch. A local observation of transponder frequency bias cannot move the spacecraft on the map. In the Cedar Park regression at Unix time 1797698132, AO-7 is about 0.7° below the horizon on the compiled elements. A deliberately injected −120 s phase adjustment raises it to about 1.2°. On a −24.5 kHz RS-44 offset the decision consequently goes from full to voice and reverts to full after the adjustment expires. This tests use of an adjustment and makes no claim that its value was measured.

The implementation expands the input band by a nominal 1,600 Hz emission half-width plus a 500 Hz tuning allowance and adds a 0 to +15 kHz thermal range for AO-73. The bounds also account for the station area and movement between samples. The geometric horizon is 0° anywhere within the area. The operator's excellent-pass threshold never removes a potentially exposed input. The assumed Earth-fixed speed and acceleration limits are 12.1 km/s and 0.04 km/s². The search uses intervals up to 10 s for windows up to two hours and at most 720 intervals for longer windows, with correspondingly larger allowances. These are finite engineering margins for ordinary tracks. Wide emissions, inaccurate time, stale elements, mistaken manual dial settings, severe frequency errors or unusual propagation can defeat the estimate. Conservative bounds can also report a false overlap.

Live Auto checks the next half second on successive GUI updates, normally at 0.2 s intervals. A missing relevant orbit or an unusable propagation result gives a possible match. Elements older than seven days or dated over a day ahead retain their calculated horizon, with a possible match flagged as uncertain. A manually tuned radio without a tracked uplink leaves the frequency unknown, so every flagged spacecraft in view counts. A manual tracked dial is assumed to follow the displayed plan. Disabled targets, illustrative eclipse states and scheduled outages are never grounds for assuming a receiver is safe to ignore. No network service, telemetry query or transmit probe participates.

## Envelope, energy and checks

### Revised envelope and drive

At revision `2894c3cf`, the [power fraction and peak bound](../../../include/datapump/matrix/session.hpp)
and [waveform generator](../../../src/matrix/power_envelope.hpp) agree
on a **±2% relative power variation** for a settled reduced word.
In the original equation below, replace the coefficient 4 by
\(0.02\times25\sqrt{5}\). The sign still mirrors the envelope.
At 20% the settled instantaneous scaling in power is 19.6–20.4% of
the unshaped tone at the same RF setting. The 100% path bypasses shaping.
For the [8,192-point constant-tone check](../../../tests/test_matrix_frequency.cpp)
the coherent fraction now lies between 0.99995 and 0.99996. This is
roughly 0.0002 dB of additional loss beyond the intended power reduction.
The test covers the ideal envelope. It does not measure receiver sensitivity
or the RF envelope after filtering and amplification.

With direct Auto power, the [planner](../../../src/gui/matrix/satellite_transfer.cpp)
can compensate for a sustained reduction by increasing the nominal RF
command, subject to limits and available steps. It must account for any
return to full drive at a held setting. The resulting mean demand and
electrical load cannot be inferred from the courtesy menu alone. The
[Legacy field trials](jo97-to108-field.md) exercised ordinary FT4 audio.
They provide no on-air test of this Matrix feature.

### Original 20 December calculation

For a scheduled word with normalized sample time \(0\le u<1\), the [transmitter](../../../src/matrix/power_envelope.hpp) uses the following voltage multiplier at a reduced power fraction \(p\).

\[
g(u)=\sqrt{p\left[1+s\,4u^2(1-u)^2(2u-1)\right]}.
\]

The sign \(s\) comes from the low bit of the first already scheduled tone phase quadrant. Identical tags can recur, especially for coded trains. The design consumes no additional schedule draws. The perturbation is odd about the word midpoint, with zero value and slope at both ends. Its maximum magnitude is approximately 0.07155. The mean **squared** multiplier is exactly \(p\) on the complete uniform grid for a constant-envelope word. Composite signals with helper energy, ramps, resampling, partial words and live changes can have different measured ratios. An ordinary 100% waveform bypasses this shaping. A change between 20% and 100% uses a 50 ms smooth amplitude transition. Audio already queued at the OS or radio, long callbacks and delayed GUI polling limit timing accuracy.

The [native envelope check](../../../tests/test_matrix_frequency.cpp) uses 8,192 uniform samples. For an ideal constant tone over one word the coherent power fraction \(\overline g^2/\overline{g^2}\) is approximately 0.999422, or −0.00251 dB **in addition** to the intended reduction. The residual fraction is about −32.38 dB relative to total power. Below one ten-millionth of total power remains outside DC and the first seven positive and negative harmonics in this periodic calculation. This check does not establish an occupied bandwidth, a receiver error rate or compliance of a transmitted RF signal. A simpler fixed multiplier eliminates the ripple and would merit comparison if the schedule-dependent variation proves costly in measured reception.

The [link calculation](../../../src/gui/matrix/satellite_link.cpp) multiplies the ground input watts before solving the uplink noise, limited gain, shared output and downlink. The USB control and calibrated peak preflight retain their full-drive reference. A forecast that spans an overlap reserves margin at 20% for the train. The [physical simulation](../../../src/gui/matrix/satellite_transfer.cpp) restores full drive in clear time intervals, with up to 64 path intervals and roughly half-second sampling for short crossings. An interval straddling an uncertain boundary stays reduced. The received gain removes the change already present in emitted samples, so compression can alter the result without charging the power change twice. A long crossing can have coarser boundaries. This is a mean-power transfer approximation, without a model of instantaneous onboard automatic gain control, current transients or damage probability.

For a nonradiating check, measure the same waveform into a suitable load at 100%, 50% and 10% with unchanged radio settings and peak calibration. Compare time-integrated forward power over whole active words and inspect the envelope, peak level, ALC action and occupied bandwidth. A strong compressor or saturated amplifier can erase much of the intended change. A spacecraft test cannot establish a damage threshold and is unnecessary for this comparison.
