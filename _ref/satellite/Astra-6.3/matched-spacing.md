# Matched Matrix spacing and signaling rates

20 December 2026. Extends [the earlier spacing comparison](spacing-grids-and-corrections.md) without replacing its adverse findings. Native source before this change was `19735c55`. This is a bounded implementation investigation with synthetic receive observations. It does not establish delivery probability on a satellite or qualify radio hardware.

## Why a shorter spacing needs a receiver change

For a rectangular observation lasting T seconds, the inner product of two complex tones separated by Δf is proportional to sinc(Δf T). Distinct tones at integer multiples of 1/T are orthogonal over that observation. Padding an FFT only samples the same finite-window spectrum more finely. It supplies no additional observation time. Thus a 16 ms look with 62.5 Hz orthogonal spacing cannot become a 64-tone orthogonal receiver merely by halving its bin spacing.

[Greenman and Porcino, *An MFSK Mode for HF DX*, TAPR/ARRL DCC 2000](https://web.tapr.org/meetings/DCC_2000/DCC2000-MFSKmodeHF-ZL1BPU-IZ8BLYL.pdf) discusses tone spacing, symbol rate, fading and delay in amateur MFSK. Its HF modem differs from Matrix and a transparent satellite relay. [Franke, Somerville and Taylor, QEX 2020](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) compares FT4/FT8 over AWGN and specified fading channels. It shows that a wider spacing can help when frequency spread overlaps tones. These results motivate checking observation duration and spread separately. They do not calibrate Matrix sensitivity or identify an optimal satellite rate.

The previous fixed 15.625 Hz alternative changed both coding and signaling rate. This investigation instead extends the coded receiver with a 64-position, 31.25 Hz alphabet using 32 ms coherent looks. The existing 62.5 and 125 Hz coded alphabets retain 16 ms looks and their original wire schedules. Both sets occupy approximately the same 2 kHz center span. A Matrix word still carries ten payload bits across 32 symbol equations and the selected number of copies. Changing its physical alphabet does not multiply the payload size.

| Coded family | Positions | Base look | Fastest symbol rate | FFT size | Carrier coverage limit |
|---|---:|---:|---:|---:|---:|
| Existing 62.5 Hz | 32 | 16 ms | 62.5 Bd | 256 | ±593.75 Hz |
| Added 31.25 Hz | 64 | 32 ms | 31.25 Bd | 512 | ±296.875 Hz |
| Existing 125 Hz | 16 | 16 ms | 62.5 Bd before spread/delay checks | 256 | ±593.75 Hz |

These are supported geometries and search limits. They are independent of link reserve, radio passband, oscillator motion, receiver work and the duration of a shared pass. The denser family also supports five 32 ms looks per symbol. This permits a matched 6.25 Bd comparison against ten 16 ms looks at 62.5 Hz.

## Selection and bounded receiver work

Satellite planning explicitly enables the extra candidate through `LinkInputs::allow_dense_mfsk`. Established Console plans retain their earlier automatic family. Automatic dense candidates currently require HF Best or no spread and no RF hopping. The explicit 64-position coded profile also rejects external FHSS. Its 32 ms measurements have no qualified hopping-frequency predictor. The receiver can decode the dense profile directly, but other channel declarations have not received the matched qualification needed to change their defaults. The established family remains in the comparison.

For every admitted candidate the planner applies the same RF oscillator uncertainty, diffuse spread, delay, carrier slew, reserve, emitted energy and calendar constraints. It compares actual DATA word duration and transmit energy within the existing receiver-work and workspace budgets. The finite-look response and overlapping-window covariance use each profile's observation length and FFT spacing. Twice the look length costs more FFT work. The work estimate charges the 512-point transform at 2.25 times the 256-point transform per look, before accounting for the lower look rate. This is a theoretical cost model awaiting broader measured calibration.

The dense path uses separate 64-lane histories, so an established 32-lane receiver keeps its earlier row capacity. Compact placements allow 64 physical positions. The added rows and placements are included in workspace admission. CPU scoring remains native. Vulkan can use separate cached 256-point and 512-point FFT plans. Existing coded-MFSK validation continues to reject unsupported compute routes, including forced CUDA stages. Actual Vulkan parity requires a suitable physical adapter. A compatible build and CPU fallback do not supply that result.

Carrier and spread thresholds are expressed in the selected FFT bin width. For example a 20 Hz carrier radius needs the guarded dense search, while the established 31.25 Hz FFT-bin search can still use its ordinary route. Each automatic candidate obtains its own guarded audio center. An unavailable optional dense candidate cannot discard a viable established candidate. Candidate enumeration also rejects the dense family when the required carrier interval exceeds its full supported bound. It never clips the uncertainty to obtain a shorter calendar.

## Verification scope

The native regression matches 64 ms and 160 ms symbols between the two spacings, at equal received waveform amplitude, payload and noise law. It exercises zero carrier with coherent combination and an unknown 129 Hz offset within a declared 150 Hz bound. Correct DATA and ordinal are checked independently. Completion must follow observed physical quiet. The same noise-only records must produce no DATA or completion. These fixed cases check functional reception and rejection, without estimating rare false alarms or a field sensitivity curve.

Separate native checks compare compact and expanded 64-position schedules, verify every physical position is represented, check the planned reserve and bound the automatic word duration. Receiver construction covers carrier radii of 8, 14, 16, 24, 31, 145 and 290 Hz, with and without an explicit slew declaration, in both families. Broad UHF and Aurora controls retain the wider supported geometries. The Vulkan projection test now compares both 256-point and 512-point transforms to native FFT results at several batch sizes. Its hardware execution status belongs in the current validation record.

An early private archive still contained original object members under their CMake names, so adding replacement objects with different names initially selected the original implementation. A later attempt also read a private archive while it was being replaced. Those preliminary quotes were invalid implementation comparisons. The final tables below use completed fresh libraries, replace the correct original planner member, and check that the reported duration equals the profile's independently evaluated word duration. Header timing changes require rebuilding every dependent Matrix source before combining objects.

The first shared regression exposed stale automatic-geometry expectations in the long diffuse, supplied FHSS-list and 164 dB replay cases. Those findings led to explicit satellite opt-in and the stable-channel/no-FHSS automatic scope. Review also found that fixed 15.625/31.25 Hz spread and guard thresholds failed to cover some dense searches between 16 and 31 Hz. These thresholds now follow each profile, and the actual Receiver-construction checks preserve that boundary. Passing a single Cedar Park quote would have missed this problem.

## Matched Cedar Park link quotes and native reception

Use the bundled RS-44 pass at Unix second 1797778980 and Cedar Park/Nearby geometry from the earlier study. Set the actual Matrix uplink carrier to 145965000 Hz. The updated thermal scenario gives an equivalent planning loss of 194 dB at the 0 dBi setting and 189 dB in the 3 dBi comparison. All rows use 40 W, −174 dBm/Hz reference density, 13 dB reserve, HF Best, an IC-7100 RF reference and UTC addressing. Thermal effects have already entered the equivalent loss. They are not subtracted a second time. The public C/N0 corresponding to each rounded planning bin is 26.0206 and 31.0206 dB Hz respectively.

For the base comparison, compile the original `19735c55` planner against the current native receiver, keeping all receiver fixes and inputs identical. This changes candidate selection without introducing a second operating modem implementation. The temporary object and copied archive are removed after recording the findings.

| Equivalent loss | Planner | Bd | Spacing | Looks/symbol | Copies | DATA seconds | DATA plus closing quiet seconds | Margin dB |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 194 dB | Original candidates | 6.25 | 62.5 Hz | 10 × 16 ms | 27 | 138.240 | 276.480 | 13.0386 |
| 194 dB | Dense candidate enabled | 3.125 | 31.25 Hz | 10 × 32 ms | 13 | 133.120 | 266.240 | 13.1228 |
| 189 dB | Original candidates | 15.625 | 62.5 Hz | 4 × 16 ms | 11 | 22.528 | 45.056 | 13.2433 |
| 189 dB | Dense candidate enabled | 6.25 | 31.25 Hz | 5 × 32 ms | 4 | 20.480 | 40.960 | 13.0212 |

The denser choices shorten complete airtime by about 3.7% and 9.1% in these particular planning bins. They use a lower signaling rate and fewer symbol copies. The higher alphabet alone does not prove that a higher Bd is the best compromise. The five-look option is materially useful in the second row pair. Nearby levels can choose a different rate or retain the original spacing.

At 194 dB, estimated one-worker receiver space falls from 131,864,128 to 127,377,440 bytes and modeled work from 0.144592 to 0.085978. At 189 dB those values are 113,911,944 versus 113,443,208 bytes and 0.251943 versus 0.118038. These estimates include the receiver's declared work and do not measure this computer's sustained service ceiling.

The actual native simulator applies each selected plan's declared diffuse channel and oscillator model at its estimated block E/N0. Send DATA 341, use the public amateur setting, UTC 1797778980, two CPU workers, one physical closing quiet slot and no scope retention. The 194 dB pair used channel seed 42, 1.234 s arrival and +2.56 s capture-clock offset. Both received the correct DATA and subsequent physical completion with zero input gaps. At 189 dB both the same case and a seed-997 holdout with 30 s arrival and −2.56 s clock recovered the correct DATA and completion. The whole receive calendars differ between candidate families, so verify their expected ordinals separately.

On the Ryzen 5 PRO 5650U, GCC 14 Release, the 189 dB trials took 0.305 versus 0.158 wall seconds for seed 42, and 3.481 versus 1.815 s for seed 997, original versus dense. Original ran before dense in each of those pairs. The 194 dB pair took 0.865 versus 0.703 s. Other shared checks were active. These short discriminators include generation and receiver execution, have no replicated timing uncertainty, and do not establish sustained capacity or universal speedups. Background noise is freshly generated, so a fixed channel seed does not fix the received sample record. A longer false-acquisition or low-SNR campaign remains a different qualification question.

## A scheduled pass can differ from the peak

For a fully scheduled synthetic test use the built-in RS-44 elements, start the common-pass search at 1797777780 for 2400 s, and use (30.5129, −97.8187, 0 m) and (27.5129, −97.8187, 0 m). The [common window](../../../src/gui/matrix/satellite_transfer.cpp) at a 5° mask ran from 1797778481.3 through 1797779458.7, peaking at 72.49° at 1797778984.6. Use a five-mile station radius, zero passband offset, Typical noise, 40 W, 13 dB reserve, one ten-bit word and one quiet slot. With channel seed 42, 1.234 s arrival and +2.56 s clock offset, use the profile chosen by `plan_transfer`, `apply_declared_simulation`, then `apply_transfer` and the native receiver with two CPU workers. This exercises a continuously visible window with independently perturbed physical geometry, sampled link levels and the simulator's single midpoint Doppler residual.

| Gain | Start UTC seconds | Elapsed | Measured native receiver result |
|---|---:|---:|---|
| 0 dBi | — | — | No whole-train plan admitted |
| 3 dBi | 1797778964.480 | 40.960 s | 31.25 Hz, DATA 341 at ordinal 877821760, quiet at 877821770 |
| 6 dBi | 1797778976.768 | 16.384 s | 62.5 Hz, DATA 341 at ordinal 877821766, quiet at 877821770 |

Both scheduled captures had zero input gaps and a +7.56 Hz common residual. The 0 dBi instantaneous quote above is insufficient evidence of a usable path. Planning checks the weaker portions of the train and may need longer to maintain reserve, which in turn can move the endpoints farther from the peak. This bounded scheduler did not find a fit here. Its iteration and finite sampling do not establish physical impossibility or global optimality. The simulation still cannot reproduce time-varying residual drift within a Matrix word through the single common-offset setting. A future continuous two-leg phase law should be checked against measured radio time histories.

### One week of opportunities

A separate **planner-only** screen checks whether the example pass was exceptional. Start at Unix second 1797724800 (20 December 2026 at 00:00 UTC). For each built-in mode run `predict_common_passes` for seven days with the same two sites and 5° mask. Submit each window separately to `plan_transfer` with the same start epoch, zero offset, no correction, five-mile radius, Typical noise, 40 W, 13 dB reserve, one payload word and one quiet slot. Count every returned plan before imposing any post-planning simulation residual limit or running the receiver. Each gain applies at both ground stations.

| Mode | Shared windows | Plans at 0 dBi | Plans at 3 dBi | Plans at 6 dBi |
|---|---:|---:|---:|---:|
| RS-44 | 33 | 0 | 9 | 18 |
| JO-97 | 22 | 11 | 17 | 20 |
| QO-100 NB | 0 | 0 | 0 | 0 |
| AO-7 A | 37 | 10 | 13 | 15 |
| AO-7 B | 37 | 2 | 6 | 11 |
| AO-73 | 25 | 12 | 17 | 23 |
| FO-29 | 33 | 3 | 11 | 19 |
| TO-108 | 26 | 0 | 0 | 0 |

RS-44 used the new coded spacing in four of the nine 3 dBi plans and four of the eighteen 6 dBi plans. Its remaining plans used 62.5 Hz coded spacing. The JO-97, AO-7 B and AO-73 plans used other profiles. Their 435 MHz-class carrier uncertainty makes the 64-position comparison ineligible under these oscillator assumptions. A nominally smaller Doppler slope at that moment cannot erase an unknown absolute carrier offset.

These are **conditional scheduling counts**, without radio contention, message overhead beyond a single word, successful decoding or verified transponder availability. Do not sum them as independent chances. AO-7's modes share the spacecraft and the same windows. The 40 W modeling input also exceeds the stated IC-7100 UHF SSB rating. FO-29 is a historical simulation case and TO-108 is unconfirmed. See [the catalog and operating limitations](compiled-catalog.md) and [station setup](../../../docs/matrix-satellite.md#set-up-the-station). Neither the modeled availability schedule nor a returned plan indicates that a particular mode is on or that transmission is permitted. This screen does not qualify an omnidirectional paging service.

## Regression control at the existing sensitivity boundary

The unshifted, non-satellite replay at 164 dB loss initially selected an unintended new profile when the extra candidate was globally enabled. Restricting the automatic comparison restored its established 40.96 s, 32-position, 6.25 Bd, eight-copy plan. One later fresh draw of that restored case missed at 8.46729946 against the 8.5 cutoff. The unchanged replay passed on another draw. The [earlier record](spacing-grids-and-corrections.md) documents comparable misses before this change. The original miss remains a failure. Its particular noise realization was not retained.

To check for a change in scoring, use a fixed screen of 12 fresh captures. Build the Matrix native sources, headers and simulator from `19735c55` as a separate comparison library with the same Release flags and unchanged supporting libraries. Run the current simulator with the exact [stable replay](../../../tests/test_matrix_simulation_replay.py) arguments, one CPU worker, propagation seed 15891, −5.75 s clock offset, 0.168 s arrival, 0.48 s arrival window and the requested reserve consumed. In temporary test builds tap each post-channel IQ chunk immediately before `Receiver::push` and substitute that capture at the identical call in the baseline, retaining the same UTC, chunk boundaries and search declarations. No simulation seed change, production noise override or receiver threshold adjustment is involved.

Both builds reported the same energy maxima to printed precision and the same decisions on all 12 paired records of 660,619 samples. Each recovered DATA and quiet on 11, missed the same one at 8.46198177, and emitted no wrong words or input gaps. The lowest successful maximum was 8.51277828. This bounds the specific regression concern. It cannot certify sensitivity or exclude differences on other inputs. The application and native replay test continue to use fresh backgrounds.

## Remaining alternatives

A common offset shared by all tones can often be estimated or searched more efficiently than independent motion. The current broad energy windows conservatively include the whole declared offset in each look. They consequently overlap many adjacent positions, even when the displayed instantaneous Doppler slope is small. Better offset tracking and a physically justified reduction of residual uncertainty may yield more benefit than reducing spacing alone. Such a change needs independent observations, expiry rules and held-out reception tests. An artificially small search radius can appear fast while missing the signal.

A 15.625 Hz orthogonal alphabet, longer coherent observations, or a joint time/frequency search could improve other regimes. Their receiver cost, oscillator tolerance, fading behavior and false-admission statistics remain unqualified here. None is ruled out by these bounded tests. The added 31.25 Hz path is one usable candidate within the present native receiver, and better implementations may still be found.
