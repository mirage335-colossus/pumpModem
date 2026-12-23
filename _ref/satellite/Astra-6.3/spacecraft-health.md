# Spacecraft condition, shared RF power and frequency stability

**23 December update.** The original tests below required an uninterrupted
relay. [Interruption-aware planning](relay-interruptions.md) now evaluates
finite words through recurring TO-108 gaps and selected rotation fades.
Power loss and mode changes remain separate availability constraints.

20 December 2026, Cedar Park date. The [operating guide](../../../docs/matrix-satellite.md#compare-spacecraft-conditions) describes the three choices. **Variable** is the new simulation default. **Reference** isolates the earlier nominal link budget. **Stressed** challenges the same station and orbit with less favorable hardware. None is a probability distribution, a health report or a guarantee of emergency service. The native application uses only local data.

**21 December update.** The [revised shared-output calculation](relay-gain.md)
removes the individual comparison cap in the examples below. The B
power scale now uses 1.6 W average for sustained planning, with the
8 W PEP example checked separately. At the 4 W equal-geometry test
point B now leads A by 1.19 dB combined. The original reversal below
documents the effect of the old 200 mW limit. The supply and service
history scenarios remain applicable.

## Findings that change the previous model

The former 5,400 s AO-7 mode clock and independent fixed output caps could turn nearly ideal delivery into a scheduling artifact. Conversely, simply subtracting a fixed age penalty from every link would miss the case of a receiver with increased gain and a power amplifier with less available energy. A direct beacon, a working translator, audible activity, an in-band FT decode and a successful Matrix transfer are separate observations.

| Spacecraft | Constraint on the simulation | What remains unidentified |
|---|---|---|
| RS-44 | [AMSAT's account](https://www.amsat.org/two-way-satellites/rs-44/) and [operator observations](health-rs44-qo100.md#rs-44) support rotation fades even high in the sky. Include a downlink pattern null on signals and beacon. | Period, depth, antenna correlation between bands, present capacity and exact gain-control mechanism. |
| JO-97 | [AMSAT reported the relay returning after telemetry stopped](https://www.amsat.org/amsat-news-service-weekly-bulletins-for-may-9-2021/). Leave telemetry off and permit service in sun or shadow while powered. | A reported frequency jump near an apparent restart does not specify a battery failure rate or drift curve. See the [JY1SAT review](health-funcube-cas6.md). |
| QO-100 NB | A [narrowband LO investigation](https://www.pabr.org/radio/qo100lo/qo100lo.en.pdf#page=4) found small variations, including eclipse behavior. Model buffered service with small thermal excursions. The operator has [changed gain deliberately](https://amsat-dl.org/anpassung-der-betriebseinstellungen-des-nb-transponders-von-qo-100/). | Wideband measurements are not narrowband calibration. Ground converters can dominate. See the [comparison](health-rs44-qo100.md). |
| AO-7 A and B | The [2024 engineering account, pp. 34–35 and 42–43](https://www.amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=35) supports a common solar-only bus, daily switching in sustained sunlight, a preference for B on power recovery, and load-sensitive chirp particularly in B. | Timer phase, commands, the outcome of each reset, array orientation, voltage and gain today. A constant-envelope beacon is a different load. |
| AO-73 | [FUNcube](https://funcube.org.uk/overview/) describes a higher passband when cold, potentially by 15 kHz. [Operators](https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/) describe reduced battery capacity. The [October 2026 bulletin](https://www.amsat.org/ans-277-amsat-news-service-weekly-bulletins/) describes an assessment after extended continuous operation. Model relay and maintenance telemetry separately. | Neither the old eclipse-only rule nor a temporary assessment is a perpetual timetable. No calibrated Hz/K, propagation delay or time constant is implied. See [source reconciliation](health-funcube-cas6.md). |
| FO-29 | [JARL's notices](https://www.jarl.org/Japanese/3_Fuji/fuji3-202210.htm) and [March 2026 status diagram](https://www.jarl.org/Japanese/3_Fuji/fo29-status202603.pdf#page=1) distinguish commands, solar input, undervoltage and restoration. Even a sunlit enabled transmitter can run out of supply. | Published command attempts are not successful activations. See [AO-7 and FO-29](health-ao7-fo29.md) for dated qualifications, including the digital-use restriction. Matrix examples here are strictly synthetic. |
| TO-108 | The [AMSAT listing](https://www.amsat.org/live-linear-satellites/) reports roughly two seconds on, five off, and carrier-only beacon behavior. Test the entire train against each interruption. | Attribution, present operation and the cause of this cycle remain uncertain. [The review](health-funcube-cas6.md) separates design, operating reports and continuing uncertainty. |

## Does the Mode A versus B comparison hold?

Yes for the stated **downlink** comparison. The authors' approximate 5 dB observation is an average received-signal comparison under uncontrolled conditions. It does not establish a 5 dB change to either the transponder gain or end-to-end SNR. The [nominal transfer model](transponder-budget.md) already includes a large difference in assumed ground noise. The [thermal calculation](thermal-model.md) estimates about 13,328 K on 29 MHz and 1,209 K on 146 MHz in Typical conditions. Counting another fixed 5 dB would be unjustified.

The [native comparison](../../../tests/test_satellite_health.cpp) uses equal 1,700 km ranges, 60° elevation, 1,450 km reference altitude, 0 dBi ground antennas, identical EIRP, no extra hardware loss, and the original 200 mW per-carrier comparison limit. U and D below refer to uplink and downlink C/N₀ in dB-Hz. The combined result adds the two independent noise contributions in linear units. Differences are B minus A.

| EIRP | Mode | U | D | Combined | Carrier EIRP dBW |
|---:|---|---:|---:|---:|---:|
| 50 mW | A | 42.39 | 30.91 | 30.61 | −27.01 |
| 50 mW | B | 34.87 | 34.75 | 31.80 | −19.68 |
| 1 W | A | 55.40 | 43.92 | 43.62 | −14.00 |
| 1 W | B | 47.88 | 47.44 | 44.65 | −6.99 |
| 4 W | A | 61.42 | 49.94 | 49.64 | −7.98 |
| 4 W | B | 53.90 | 47.44 | 46.56 | −6.99 |

At low drive B gains **3.84 dB on D** but only **1.19 dB combined**. Its weaker uplink matters. At 4 W the B carrier has reached the comparison cap and A leads by **3.08 dB combined**. The reversal depends on the assumed cap. The two modes cannot actually be compared simultaneously on one AO-7 pass. Neither a good match to an anecdote nor a synthetic failure estimates the current transfer curve.

## Illumination, power reserve and thermal memory

The [solar model](solar-geometry.md) computes visible solar disk area from the propagated WGS-84 subpoint and ellipsoid height, accounting for the apparent sizes of the Sun and Earth. A ground station's sunrise is irrelevant. [Coupled thermal and electrical simulations of CubeSat batteries](https://doi.org/10.3390/app11041554) model irradiation, heat transfer, battery behavior and component-level loads. [IDEASSat flight measurements](https://doi.org/10.3390/aerospace9020110) compare model, vacuum-test and actual component temperatures. These support modeling separate forcing and delayed response. They do not supply the parameters of these amateur payloads. A multi-node energy balance, actual panel normals, measured battery chemistry and eclipse-specific operations would be better constrained with telemetry.

The [shared native calculation](../../../src/satellite/health.cpp) uses a simpler normalized state. S is solar visibility, L is background activity and T is relative warmth. The units of array capacity A are mean bus demand. Battery capacity B is hours at that demand. The temperature variable has no kelvin calibration and is independent of the receiver noise temperature used for kT. The 30 s grid is fixed to UTC.

```
q_next = clamp(q + (S A − demand) × 30 / (3600 B), 0, 1)
demand = 0.84 + 0.35 L when powered, 0.24 when off or waiting for an FO-29 command
T_eq   = 0.88 S + 0.12 L when powered, 0.88 S when off
T_next = T_eq + (T − T_eq) exp(−30 / (60 τ))
```

Relay power trips at q ≤ 0.08 and returns after q ≥ 0.43. Hysteresis keeps a single charging step from immediately reversing a shutdown. A charged bus and an operating command are both required. AO-73 assessment telemetry uses full relative load. A waiting FO-29 uses zero RF load. AO-7 has no battery term. The sunlight cutoff for its unbuffered bus is 15% of the visible disk. Battery-backed spacecraft can remain active in eclipse. The integrator interpolates charge and warmth, holds the service decision on the grid, and checks every state boundary spanned by a candidate train. TO-108 uses a separate exact seven-second phase. The displayed illumination and state transition can lag a physical edge by one grid step, in addition to orbital error.

The calculation replays the preceding 12 h from a full battery and cold thermal node for each six-hour UTC block. AO-7 uses 24 h of history to identify recent shadow. A bounded per-thread cache retains one block per spacecraft and recognizes replacements of the underlying orbit. The site and UI frame rate cannot change that history. The finite initialization is a scenario choice. It can lose memory of an earlier abnormal state or produce a seam if a longer mission never reaches a repeatable energy cycle. A 12-day boundary probe across the two dynamic settings found a maximum charge difference of about 0.000004 over 2 ms straddling each six-hour boundary. This is a bounded check, not a guarantee for other elements. An explicit time-tagged state estimate from telemetry would be preferable.

### Scenario parameters

Each pair is **Variable / Stressed**. All are selected engineering assumptions. The first-order time constant τ is in minutes. P is available shared RF power relative to a design reference at healthy charge. G is a small-signal gain change in dB. K scales competing carrier demand. Reference uses nominal transfer and suppresses battery failures, extra loading, gain change, fades and drift. It retains AO-7 sunlight and mode selection and the TO-108 duty cycle. JO-97 has no modeled telemetry carrier even in Reference.

| Payload | A | B hours | τ | P | G dB | K |
|---|---:|---:|---:|---:|---:|---:|
| RS-44 | 2.00 / 1.55 | 1.40 / 0.40 | 15 | .94 / .53 | 0 / −2 | .62 / .96 |
| JO-97 | 1.93 / 1.45 | .86 / .22 | 9 | .82 / .42 | −.6 / −3 | .70 / 1.10 |
| QO-100 | 2.10 / 1.55 | 2.40 / 1.80 | 38 | 1 / .72 | 0 / −3 | .82 / 1.25 |
| AO-7 A | 1 / .78 | none | 18 | .58 / .29 | 0 / −1 | .79 / 1.15 |
| AO-7 B | same bus | none | 18 | .58 / .29 | +1.8 / +4 | .79 / 1.15 |
| AO-73 | 1.87 / 1.42 | .62 / .28 | 12 | .77 / .42 | −.4 / −2 | .74 / 1.05 |
| FO-29 | 1.44 / .70 | .28 / .10 | 17 | .48 / .19 | −1 / −3 | .72 / 1.05 |
| TO-108 | 1.69 / 1.18 | .52 / .14 | 8 | .66 / .29 | −1 / −4 | .82 / 1.20 |

A buffered supply multiplies P by 1 − 0.45 max(0, 1 − q/0.5). AO-7 instead multiplies by visible sunlight, A and an assumed orientation factor 0.89 + 0.11 sin(2πt/48). Below the solar cutoff it is off. Following recent darkness its illustrative reset selects B. During sustained illumination the two modes share one UTC day parity. Phase is unknown and the first transition after the 24 h reset window is a scenario convention. AO-73 illustrates telemetry-only maintenance for the first hour of a seven-day UTC cycle or four hours per day under stress. FO-29 waits for commands for the first hour in twelve or five hours in six. These convenient phase choices are not predictions of operators' commands or probabilities of service.

## Shared output, fading and frequency errors

The following equations describe the earlier capped comparison. For the
current equations and simultaneous carrier accounting, see the
[shared limiter](relay-gain.md#calculation-and-bounds).

The [common budget](../../../include/datapump/satellite/noise.hpp) retains separate satellite input, satellite noise, small-signal gain, wanted-carrier EIRP, ground noise and receive power. The original [transponder study](transponder-budget.md) documents the reference planes and candidate gain curves. Setting receiver sensitivity higher can never remove forwarded uplink noise. Changing simulated condition cannot command a power increase.

Let R be the reference shared power in the same EIRP convention as the carrier. LEO assumes 0 dBi satellite TX gain. For QO-100, R is an illustrative **80 reference carriers** because a calibrated shared NB output in this beam is unknown. This scaling must not be read as a transmitter rating. In linear watts, let W be the wanted carrier after small-signal gain but before applying an individual share cap. N is translated kT noise over the full nominal passband. L takes the values 0, .08, .38, .72 and 1 for illustrative silent, sparse, regular, busy and overlapping busy activity in the [traffic generator](../../../src/gui/satellite_traffic.cpp). Let V be the available shared fraction after energy and orientation effects.

```
relative requested power = K L + (W + N) / R
common reduction in dB  = 10 log10(max(1, relative requested power / V))
wanted output in dBW    = min(reference share dBW, 10 log10 W) − common reduction
```

This is an envelope approximation with a hard knee. The input demand is charged before the individual comparison cap so a strong caller can consume headroom even where its displayed output stops growing. Weak, uncrowded carriers need not lose power merely because the maximum is reduced. The same reduction applies to translated signal and noise, preserving input C/N₀. The background is a scenario for aggregate demand, **not** a sum of measured passband powers or every audible signal. Independent co-channel audio is rendered separately. There is no measured gain-control attack/release curve, intermodulation spectrum, spectral regrowth or exact combined-envelope simulation. A more detailed model could use raw passband recordings and track several carriers through a calibrated common nonlinear amplifier, with a gain-control state identified from held-out bursts.

* **AO-7** uses a 2.4 s smoothly varying envelope as a proxy for keyed loading. Its illustrative coefficient in Hz is (3 or 13) × (0.5 + 0.5 sin(2πt/2.4)), multiplied by .24 in A. Multiply that coefficient by the sum of a background term min(2, KL/max(.02,V)) and a wanted term min(1,W/(R V)). A weak temperature term adds 1.3(1−T) Hz in B, scaled by .24 in A. Increasing drive can increase frequency pulling even at constant background. This captures an electrical effect of the wanted carrier in addition to compression. It does not integrate its true keying current or infer exact terminal voltage. The nominal direct beacon has a separate oscillator path.
* **RS-44** uses an 83 s periodic pattern, with signed downlink change −D (0.5 + 0.5 sin(2πt/83))¹⁸ dB, where D is 12 or 23 dB. Maximum thermal translation is 1.2 or 6 Hz times the cold fraction 1−T. Actual rotation can be irregular. This pattern is a deterministic stress case. No coherent correlation with the uplink antenna pattern is assumed.
* **JO-97** uses 2 or 24 Hz times the cold fraction. Under stress, low normalized charge below .325 adds a 90 Hz step when powered. The existence of a reported jump does not determine this amplitude.
* **QO-100** uses +5 or +10 Hz times warmth T relative to a cold reference, plus an independent 18 min sinusoid of amplitude 1.5 or 4 Hz. This follows the sign of the [heater hypothesis](https://www.pabr.org/radio/qo100lo/qo100lo.en.html). It does not infer heater commands from a sine wave. The [ground-generated CW reference](health-rs44-qo100.md#qo-100-narrowband) has its own Bochum uplink, modeled at the reference-carrier operating point for 38,000 km. It shares the relay's drift, compression and downlink, independent of the other caller's location. A local converter error is a separate term. The keyed envelope and allocated power are illustrative.
* **AO-73** uses +1,800 or +15,000 Hz times the cold fraction. A higher input passband center on an inverting relay shifts the output of a fixed uplink upward. The 15 kHz figure is an outer example from the operator, not a measured excursion on every pass. This is a translation model. It does not predict how the complete input filter shape moves, how a caller trims the uplink or whether a real station was already tuned to a different reference temperature.
* **FO-29** uses 7 or 42 Hz times the cold fraction plus a 3 or 15 Hz term multiplied by activity and low-charge fraction. **TO-108** uses 9 or 60 Hz times the cold fraction and up to 12 Hz from low charge. Their frequency coefficients are hypotheses without present-day calibration. TO-108's unkeyed carrier during modeled on-time cannot identify it conclusively.

The [survey generator](../../../src/satellite/simulation.cpp) uses the state at each 125 ms frame. The incremental wanted-load term depends on that caller's budget. Each translated waveform integrates frequency continuously, with interference and beacon signals handled separately. Thermal drift affects the actual audio before detection. Generated labels, underlying shifts, charge and true orbital errors do not enter the receiver's correction fit. Other users' uplink corrections remain uncertain. An accepted FT track can aid local listening without proving an orbital change. Changing the scenario clears observations, preventing a previous world's learned adjustment from being combined with new samples.

The [Matrix transfer path](../../../src/gui/matrix/satellite_transfer.cpp) tests continuous service and recomputes link quality along the train. If a command or power interruption covers culmination, it retries separate powered portions. An available airtime is conditional on the modeled budget and timing. It does not promise oscillator acquisition. The planner uses the selected simulated duty and gain assumptions but never cancels the generated frequency error by passing the answer to the receiver. The live planner does not use synthetic duty, power, thermal or frequency data. Power selection remains the [open-loop uplink policy](transponder-budget.md#how-automatic-drive-is-chosen).

The emitted Matrix carrier uses at most 1,025 linearly interpolated frequency points at roughly 250 ms spacing on short trains. The [phase primitive](../../../src/matrix/frequency_path.hpp) integrates each segment and holds endpoint frequencies outside the train. The [renderer](../../../src/matrix/simulation.cpp) evaluates each ray at its own emission time, so echoes retain the phase of the earlier signal. It rejects the whole wanted footprint at the capture edge before digital sampling. This avoids an aliased success but can overstate losses at a partially clipped edge. Receiver noise remains. Empty trajectories retain the original render path. Nonempty curves use the native CPU channel renderer. No GPU throughput or full analog filter model is claimed. Common orbital residual still uses the separate midpoint approximation. Large hardware disturbances cannot be folded into that residual to hide them.

The existing gain representation permits 64 intervals. Variable RS-44 trains use half-second intervals where possible and retain the lowest of up to 64 finer samples per interval on longer trains. This conservative approximation can extend fades. A vanishingly short null can still fall between samples. The planner samples 17 points per candidate and can disagree with the denser physical simulation. The bounded forecast is not a global scheduling optimum.

## Native checks and counterexamples

The [illumination tests](../../../tests/test_satellite_illumination.cpp), [spacecraft tests](../../../tests/test_satellite_health.cpp), [pass fixtures](../../../tests/test_satellite_transfer.cpp), [sampled frequency tests](../../../tests/test_matrix_frequency.cpp), [traffic tests](../../../tests/test_satellite_traffic.cpp) and [survey tests](../../../tests/test_satellite_simulation.cpp) cover distinct stages. The energy checks include a partial solar disk at AO-7, a buffered GEO eclipse, FO-29 tripping and restarting while illuminated, JO-97 without telemetry, and an AO-73 telemetry-only interval. The historical shadow examples deliberately extrapolate a bundled orbit to expose the geometry. They are not reconstructions of archived operations. The same UTC budgets at 1× and 1000× preserve observations and spectrum rows in the selected survey check.

For a bounded all-mode comparison, use the `physical_scenarios` geometry in the transfer test. Select UTC midnight 1797724800, add 5,700 s for most modes, use the following day for AO-7 A, 1,800 s for AO-73 and 18,240 s for FO-29. Put both endpoints at the predicted subpoint at that instant, choose zero site radius, and search the surrounding ±330 s. The manual fixture uses 0.1 W, 16 dBi, Typical noise and 8 dB reserve except QO-100 at 0.01 W and 36 dBi. These are equipped-station controls. They are not omnidirectional estimates.

An additional native CPU replay used the same settings, one word 341, no extra lead repeats, one closing slot, the planned waveform and declared oscillators, a flat propagation channel, zero arrival offset and two receiver workers. Each admitted case was attempted once with fresh receiver noise. The table records actual DATA and physical closure, not just predicted fit. There was no wrong DATA. No physical radio, satellite, transverter or network service was used.

| Mode | Reference | Variable | Stressed |
|---|---|---|---|
| RS-44 | Closed, 2.048 s | Closed | Closed |
| JO-97 | Closed, 262.144 s | Closed | Closed |
| QO-100 NB | No supported carrier search | Same | Same |
| AO-7 A | Closed, 2.048 s | Closed | Closed |
| AO-7 B | Closed, 262.144 s | Closed | Closed |
| AO-73 | Closed, 262.144 s | No DATA or closure | Low voltage, no admitted train |
| FO-29, historical synthetic only | Closed, 2.048 s | Closed | Closed |
| TO-108 | No uninterrupted interval | Same | Same |

AO-73 began the Variable train at +1,172 Hz with 43.76 dB-Hz modeled C/N₀. The reference case had 44.15 dB-Hz. A healthy power budget therefore did not ensure a decode. QO-100 had about 31.66 dB-Hz in the nominal instantaneous check but the configured wide carrier search could not cover the assumed radio motion within its work budget. The passive GEO FT exercise uses a different receiver problem and remains supported. An independently characterized converter and a compatible frequency-reference model would be needed for a better Matrix estimate. TO-108's power budget alone could not supply an uninterrupted train. The short successful RS-44 examples do not sample a whole rotation. A separate 85-word transfer fixture exercises the rotational minimum.

This set demonstrates mechanisms and plausible failures. It does not measure failure probabilities. Real validation would require independent UTC-tagged carrier references, identified modes, solar state, telemetry where available, calibrated gain and ground RF/IF references, and simultaneous measurements of background activity. Match independent passes by geometry and season. Include silent opportunities and known non-activations. Hold out entire passes and dates, distinguish a weak signal from a missed tuning window, and compare predicted service transitions, received levels, signed residuals and closure. Multiple sites or matched reference beacons can help separate transmitter, spacecraft and receiver drift. Isolated reports from successful contacts cannot determine either the denominator or real overload headroom.
