# How much signal reaches the spacecraft and the distant receiver?

**22 December update.** The [mean demand calculation](automatic-demand.md)
replaces the LEO drive targets and common EIRP ceiling used below.
The [RS-44 return pass](rs44-auto-field.md) checks the ground radio's
response without determining the relay's actual gain.

**21 December correction.** The [relay gain study](relay-gain.md)
supersedes the individual cap, the gain calculation from an assumed
share, and the affected high-drive examples below. The old 1% points
explain the origin of five provisional slopes. The current calculation
limits the sum of carrier, other demand and passband noise in all
scenarios. The automatic input targets and weak-input comparisons remain
useful. This page retains the original calculation and supporting sources.

**Spacecraft condition update.** The [illumination, supply, sharing and drift study](spacecraft-health.md) describes the Variable simulation default. Earlier fixed-gain examples and duty cycles are retained under their original assumptions. Simulated hardware condition is independent of TLE age and is never a live service prediction.

20 December 2026 in Cedar Park. This update supersedes the generic carrier scale in the [first pass study](pass-link-budget.md), the original drive rule in [pass diagnostics](pass-readouts.md) and the worked examples in the [receiver shortfall study](pass-deficit.md). Their original assumptions and results remain available for comparison. The implementation is an engineering scenario for an analog frequency-translating repeater. **No satellite in this table has a verified current compression curve in Data Pump.** A catalog entry, predicted path or strong modeled input cannot establish that a relay is operating.

## Power and detection answer different questions

A 3 W ground signal, two propagation losses totaling about 291 dB, and an assumed 123 dB of linear gain to spacecraft EIRP can give a net terminal loss of about 168 dB. Subtracting both free-space losses with no gain would miss almost the entire explanation of how a contact is possible. Giving the entire satellite output to one weak signal makes the opposite error. A weak uplink can produce a correspondingly weak downlink, and a strong downlink can contain substantial amplified uplink noise.

The radio, spacecraft receiver, translator and distant receiver have separate reference planes. See the [ITU satellite communications handbook, §2.3.4](https://www.itu.int/dms_pub/itu-r/opb/hdb/R-HDB-42-2002-PDF-E.pdf#page=105) and [University of Toronto microwave systems notes on satellite links](https://www.waves.utoronto.ca/prof/svhum/ece422/notes/23-satellite.pdf) on cascaded carrier-to-noise ratios. This treatment assumes a transparent relay and independent additive noise referred to the same signal bandwidth. Regeneration, coding inside the satellite, correlated interference and nonlinear distortion require other models.

The [propagation helper](../../../include/datapump/satellite/path_loss.hpp) and [two-leg budget](../../../include/datapump/satellite/noise.hpp) use the following equations. Powers in these equations are dBW, gains and losses are dB, ranges are km and frequencies are Hz. Add 30 to convert dBW to dBm.

```
L(f,r,e) = 20 log10(4π f r / 299792.458) + 3 + 6 max(0,1−e/30°)² + Lair(f,e)
Pin       = 10 log10(Wground) + Gground_tx − Lup + Gsat_rx
Glinear   = Ecarrier_at_target − Pin_at_target
Ecarrier  = min(Pin + Glinear, Ecarrier_at_target)
Pground   = Ecarrier − Ldown + Gground_rx
Lnet      = 10 log10(Wground) − Pground

N0(T)     = −228.59917 + 10 log10(T)                dBW/Hz
U         = Pin − N0(Tspacecraft)                    dB-Hz
D         = Pground − N0(Tground)                    dB-Hz
C/N0      = −10 log10(10^(−U/10) + 10^(−D/10))      dB-Hz
```

The elevation penalty, fixed 3 dB polarization loss per leg and dry-air approximation are scenarios. Gains are toward the satellite or receiving station. Matrix currently uses a common net gain at both ground ends. A remote station with a different antenna, feed or receiver requires its own budget. For an external converter, include its actual gain or loss at the relevant reference plane. [Thermal assumptions](thermal-model.md) include the receiver and feeder noise, sky, terrestrial activity and Earth filling fraction. A measured G/T can replace those assumptions if it uses consistent reference planes. Avoid charging a feeder loss twice.

The spacecraft receive sensitivity for a **specified** desired uplink S/N and noise bandwidth B is N0(Tspacecraft) + 10 log10(B) + desired S/N. A linear translator need not decode a message. An input operating point is neither a minimum detectable level nor a measured overload threshold. The pass pane reports the input S/N in 2.5 kHz for comparison. Matrix uses the combined density and its own waveform and repetition model. When U and D are equal the combination costs 3.01 dB relative to either one. With a perfect ground receiver the combined density still approaches U. In particular, the [negative pass number](pass-deficit.md#correction-for-live-availability-and-receiver-sensitivity) improves D alone at every candidate sample.

**Net RF loss** uses actual modeled terminal powers. Internally the [Matrix adapter](../../../src/gui/matrix/satellite_link.cpp) rounds up an equivalent loss given by transmit dBm minus the Matrix reference noise density in dBm/Hz minus combined C/N₀. This expresses both noises once in the existing planner. Do not add satellite gain or receiver temperature again to that equivalent figure.

**21 December 2026 field comparison.** The [new FT4 examples](ft4-received-levels.md)
move the simulated remote caller's drive and operating limit together,
including cases above the small local planning share. They preserve the
gain used here. The two selected recordings do not provide a new measured
gain, local power target or safe single-user ceiling.

## Which numbers are known?

The [mode lookup](../../../include/datapump/satellite/transponder.hpp) keeps reported or design RF output separate from the modeled EIRP of one carrier. Each row gives a distinct operating point. A shared PEP figure and an average single-carrier power are different quantities. A 0 dBi spacecraft TX antenna is assumed for the LEO comparisons. Gain to EIRP includes the TX antenna, so there is no second antenna credit. The table rounds for readability.

| Relay | Published shared output or design evidence | Model input dBm | Model carrier EIRP at target | Gain to EIRP dB |
|---|---|---:|---:|---:|
| RS-44 | 5 W, [RAC account](https://www.rac.ca/mivahih/2023/10/November2023TCA-medium.pdf#page=26) and [JAMSAT mode table](https://www.jamsat.or.jp/wordpress/wp-content/uploads/2021/05/LEO_SAT202105.pdf#page=1) | −106 | 50 mW | 122.99 |
| JO-97 | Up to 0.5 W in the [JY1SAT coordination filing](https://iaru.amsat-uk.org/finished_detail.php?serialnum=554) | −109 | 5 mW | 115.99 |
| AO-73 | 300 mW PEP [FUNcube transponder](https://www.amsat.org/two-way-satellites/ao-73-funcube-1/), separate telemetry | −109 | 3 mW | 113.77 |
| FO-29 | 1 W analog [JARL specifications](https://www.jarl.org/Japanese/3_Fuji/spec/spec.htm), historical digital scenario | −106 | 10 mW | 116.00 |
| TO-108 | 20 dBm or 100 mW in the [CAMSAT design release](https://www.amsat.org/wordpress/wp-content/uploads/2019/12/CAMSAT-News-Release-for-CAS-6-Satellie.pdf#page=1), separate 17 dBm CW, operation unconfirmed | −109 | 1 mW | 109.00 |
| AO-7 A | [AMSAT-DL design figures](https://amsat-dl.org/amsat-oscar-7/) give 1.3 W, [AMSAT history](https://www.amsat.org/two-way-satellites/ao-7/) describes 2 W | −106.99 | 200 mW | 130.00 |
| AO-7 B | Same historical sources, 8 W PEP design | −123.09 | 200 mW | 146.10 |
| QO-100 NB | Beam example from [Sensors 26 (2026), Table 2](https://doi.org/10.3390/s26051515), shared rating unspecified here | −123.45 | 3.85 dBW, about 2.43 W EIRP | 157.30 |

**The first five rows are assumptions beyond the shared ratings.** The provisional point uses 1% of total power with an assumed isotropic payload and a strong input of −106 dBm on VHF or −109 dBm on UHF. These correspond roughly to 60–64 dB-Hz at the modeled receivers, about 26–30 dB in 2.5 kHz. The choice leaves room for other carriers in the model. It gives no entitlement to 1%, does not model simultaneous aggregate loading, and cannot identify what fraction of a real passband is occupied. A common input threshold by band is especially uncertain. A measured transfer curve should supersede it. Changing this share from 1% to 0.1% at fixed input reduces the inferred gain and carrier limit by 10 dB. The gain and cap should also be varied independently when measurements allow.

**AO-7 has a better historical constraint.** [AMSAT's link examples](https://www.amsat.org/two-way-satellites/ao-7/) use 2,000 miles or 3,218.688 km with 3 dB polarization loss. A uses 90 W EIRP for 1 W output at about −100 dBm input. This implies 130 dB gain and lets us solve for effective receive gain. B uses 50 W EIRP for 3 W output. Assuming 0 dBi receive gain for B gives about 146.1 dB. Scaling in the linear region to a 200 mW comparison level gives 18 and 3.33 W EIRP respectively at the reference range, before applying terrestrial ceilings. The historical beacon rating motivates this comparison. It is not a live beacon measurement. The [50th anniversary technical account](https://amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=35) describes solar-limited operation, changes in gain and chirp. Even a conservative historical target can be excessive today.

**QO-100 needs separate beam and converter terms.** The [2026 study's table](https://www.mdpi.com/1424-8220/26/5/1515#table_body_display_sensors-26-01515-t002) gives 38.25 − 0.9 + 10.2 − 191.8 − 0.2 − 3 + 24 = −123.45 dBm at the spacecraft. The assumed 120.3 dB converter gain and 37 dBi transmit beam give +3.85 dBW carrier EIRP. This is a worked example, with assumed internal gains. The table and discussion also differ on LNB gain. We do not import a terminal S/N based on that inconsistency. The operator has previously [changed the transponder gain](https://amsat-dl.org/anpassung-der-betriebseinstellungen-des-nb-transponders-von-qo-100/). Monitor the return under the [current NB guidance](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/). An IC-7100 setting alone says little about the final microwave EIRP.

## How automatic drive is chosen

The [power controller](../../../include/datapump/satellite/uplink.hpp) inverts **only the uplink**. It aims to put a strong signal at the transponder input under the nominal polarization assumption. It makes no attempt to restore a missed decode by increasing drive. In particular the downlink noise setting, remote antenna and ground receiver sensitivity cannot raise the uplink setting.

```
nominal EIRP, dBW = target input dBm − 30 − Gsat_rx + FSPL(up) + 3
radio ceiling W = selected W if selected W <= 4, otherwise exciter full scale W
requested W = min(radio ceiling W, min(EIRP ceiling W, 10^(nominal EIRP/10)) / 10^(Gground_tx/10))
```

A 10 W LEO or 100 W GEO EIRP ceiling is an additional modeling choice. For comparison [FUNcube's RF board guidance](https://funcube.org.uk/space-segment/rf-board/) specifies a maximum of 5 W into 7 dBi, about 25 W EIRP, for that spacecraft. No such comparison guarantees safe levels for another payload. The inverse omits the low-elevation and weather penalties. Increasing power to overcome local obstruction, an antenna null, fading or a weak downlink could overdrive a relay when conditions change. A polarization match better than the assumed 3 dB, inaccurate gain, an external amplifier, oscillator error, satellite AGC, sunlight or a shared transponder already near compression can all defeat a feed-forward estimate.

At 1,000 km the unconstrained targets are 2.73 dBW (1.88 W) for RS-44 and 9.22 dBW (8.36 W) for JO-97. At 0 dBi the former 4 W ceiling gave 1.50 W (3% on 2 m) and 3.85 W (11% on 70 cm). Selecting exactly 4 W still gives those values. With **Auto** (the former 40 W default), the same geometry now gives 1.50 W and 8.05 W (23% on 70 cm). These are instantaneous values before freezing the pass setting. The [IC-7100 control study](ic7100-power.md) explains whole percentages, calibration and readback. A [declared station output below the first step](ic7100-power.md#station-output-at-the-minimum-setting) requests 1% while retaining the declared watts for planning. For such declarations a lower illumination target triggers an advisory. Ordinary selections still require a step within the target. External IF settings require separate verification. A manual estimate can deliberately explore a different power. The model flags exceeding its target but cannot detect actual distortion. Use the minimum effective monitored level consistent with applicable guidance, with independent return monitoring where needed.

A receive-only instantaneous quote can change with range. The [transfer planner](../../../src/gui/matrix/satellite_transfer.cpp) samples 32 intervals of the remaining window and refines closest approach for a fixed setting. Live tracking uses the local pass and the automatic transmit path holds the verified level during playback. A significant change in gain, an unknown antenna orientation or leaving the selected area invalidates the physical estimate. A single radio tracking its own TX cannot infer present headroom from an unrelated caller. [AMSAT describes RS-44 rotation fades](https://www.amsat.org/two-way-satellites/rs-44/). The [AG7NR FT4 experiments](https://www.bester.com/ag7nr/AG7NR%20-%20Experimenting%20with%20Digital%20Mode%20FT4%20via%20Satellite%2020211020.pdf#page=20) include low-power contacts. Neither supplies a current small-signal gain calibration.

## A reproducible pass and a failure sensitivity check

These are deterministic native calculations, not an over-the-air trial. Use the bundled RS-44 elements, Unix second 1797778980, site (30.5129°, −97.8187°, 0 m), peer three degrees south at the same longitude and height, Typical, 0 dBi and 13 dB reserve. The uplink is 1,267.66 km at 71.77°, the downlink 1,258.98 km at 73.28°. Losses are 140.79 and 150.23 dB respectively. The spacecraft system temperature is 834 K and the distant receiver is 890 K. The instantaneous automatic choice is 3 W. The input signal is about 29.4 dB above the spacecraft noise in 2.5 kHz.

| Ground W | Spacecraft dBm | U dB-Hz | Carrier mW EIRP | Ground dBm | D dB-Hz | Combined dB-Hz |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | −110.79 | 58.59 | 16.58 | −138.03 | 31.07 | 31.06 |
| 3 | −106.02 | 63.36 | 49.75 | −133.26 | 35.84 | 35.83 |
| 4 | −104.77 | 64.61 | 50.00 | −133.24 | 35.86 | 35.86 |
| 40, manual comparison only | −94.77 | 74.61 | 50.00 | −133.24 | 35.86 | 35.86 |

Raising drive from 4 to 40 W buys only about 0.005 dB of modeled combined density at this geometry. This plateau is a consequence of the assumed output cap. A real loaded amplifier can yield a **worse** result as intermodulation, AGC or supply limits affect all signals. With 3 W and fixed input, reducing both gain and allowed carrier share by 3, 10 or 20 dB gives 32.84, 25.84 or 15.84 dB-Hz combined. The input remains strong in all four cases. At a separate stress point with both ranges 2,100 km, both elevations 10°, 4 W and default reference altitude, even the original gain gives only 22.93 dB-Hz. These are perturbations to test consequences, without measured probabilities. [Native reference checks](../../../tests/test_satellite_link.cpp) cover the two terminal powers, gain scaling, output cap and forwarded-noise limit. The [Cedar Park transfer regression](../../../tests/test_satellite_transfer.cpp) reproduces all three gain perturbations with the bundled orbit.

The [earlier coexistence study](link-and-coexistence.md) gives a useful cross-check. In the 3 W case, the ratio of forwarded to locally added noise density is 10^((35.842 − 63.365)/10) ≈ 0.00177. With no other signals, the predicted noise increase inside the passband would be only 10 log10(1 + 0.00177) ≈ 0.008 dB. Yet this single signal at the spacecraft exceeds the assumed thermal noise across the entire 60 kHz passband by 63.365 − 10 log10(60000) ≈ 15.6 dB. A silent-looking waterfall gives little evidence of unused amplifier headroom. A small fraction of shared output power also need not sound weak in another user's narrow filter. Neither comparison establishes compression. [Quintana-Díaz et al.](https://doi.org/10.1016/j.asr.2021.10.017) measured spacecraft-side interference in the UHF amateur band, a reason to test departures from thermal noise on other modes without importing that survey as a VHF measurement of RS-44.

**Earlier 4 W comparison.** For a **complete** ten-bit train, start the search 1,200 seconds before the above instant, select the first common window, 5 mi radius, automatic power, one raw word and one closing slot. The nominal simulated planner held 2.5 W on RS-44 through closest approach and found 12.288 s there and 10.24 s on AO-7 A. JO-97 and AO-73 required 0.25 and 1.25 dB of additional receive sensitivity. The historical FO-29 scenario required 19.25 dB. AO-7 B and TO-108 had no admitted train in that simulated window. QO-100 had no shared path. Live admission is conditional on operation and ignores the illustrative relay calendar. These results do not compare actual spacecraft availability.

**Recheck with full automatic range.** The following native comparison
uses `predict_common_passes` and `assess_transfer` from Unix second
1797777780 with the same Cedar Park and peer sites, first shared
window, 5 mi uncertainty, Typical noise, Reference spacecraft, neutral
relay model, full average power, zero offset, one raw word and one
closing slot. It uses the [test elements](../../../tests/satellite_fixture_elements.cpp)
and the simulated service calendar. The frozen exciter setting is
the minimum over the remaining pass. A deficit is the extra receiver
sensitivity that would permit the modeled train. A missing fit can
also reflect timing or the simulated relay state.

| Mode | 4 W selection | Auto (40 W planner input), full range | Whole train or sensitivity deficit |
|---|---:|---:|---|
| RS-44 | 2.5 W | 2.5 W | 12.288 s in both cases |
| JO-97 | 2.10 W | 2.10 W | 0.25 dB short in both |
| AO-7 A | 4 W | 10 W | No admitted train in either |
| AO-7 B | 2.80 W | 2.80 W | 196.608 s in both |
| AO-73 | 2.80 W | 2.80 W | 1.25 dB short in both |
| FO-29, historical digital case | 4 W | 10 W | 19.25 dB short, reduced to 15.25 dB |
| TO-108 | 3.85 W | 9.80 W | No admitted train in either |

AO-7's active mode differs from the earlier example even at the same
4 W limit. The current [illumination and mode model](spacecraft-health.md)
uses a different timer and reset history. A change in mode cannot be
credited to the larger power range. Power alone also cannot activate
an unavailable relay. For a second [RS-44 check](../../../tests/test_satellite_transfer.cpp)
with −6 dBi gain and zero reserve, the simulated and conditional live
forecasts both held 11.5 W across the train with the former 5 W Auto input.
The 4 W selection held 4 W. None of these computations measured RF
or demonstrated a real contact.

The earlier automatic RS-44 estimate of a 12.25 dB deficit used a common 40 W reference and 10 mW carrier scale. The changed result comes from different assumptions and the receiver-only test, **not** new field evidence. The [scheduled panel replay](../../../tests/test_satellite_panel.cpp) starts at 1797778800 and separately sends “Hi” to the nearby peer. It requires two decoded words and scored closure with no hardware request. Synthetic traffic from other callers uses the [same transfer gain](../../../src/gui/satellite_traffic.cpp) with separate drive and allocation scenarios. Scaling their assumed input and output down together preserves the translator gain. Successful reception in either scenario does not validate the assumed traffic rate.

## What would discriminate between models?

Obtain time-tagged, calibrated input EIRP, antenna patterns and polarization, range, mode, power supply state if available, passband occupancy, a simultaneous independently measured carrier return, ground G/T and measurement bandwidth. Subtract both path terms and estimate gain from weak, unclipped intervals. Fit a separate compression or AGC response only where existing observations constrain it. Separate spin, eclipse, interference and mode changes by pass and withhold entire later passes. Compare predictions against gain-independent or measured beacon references with known antenna and frequency differences. Include undetected opportunities as censored observations. Weak-user logs alone confound uplink power, tracking, receiver sensitivity, antenna selection and reporting bias. Passive listening can estimate local downlink noise and relative variability. It cannot generally separate unknown uplink drive from translator gain. Do not sweep a shared satellite into compression to identify the curve.
