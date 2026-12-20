# What 62.5 Hz, two map dots and an aging TLE mean

20 December 2026. Follow-up to [the Cedar Park reception study](cedar-park-reception.md), [Matrix receiver analysis](matrix-receiver.md) and [direct-beacon fitting](recovery-implementation.md). The observations below use the native code, synthetic audio and bundled elements. The reference revision before this change was `7038457f`. No radio measurements or field delivery rates are implied.

## Read the quantities separately

* The receiver follows predicted line-of-sight velocity. At RF frequency f the leading one-way Doppler term is −f times range rate divided by c, with positive velocity for recession. At 145.95 MHz, 4.922 km/s gives about −2,396 Hz. The dial can follow thousands of hertz of predictable motion while much smaller errors remain.
* In the supplied AO-73 display, **−0.21 Hz/s** is the simulator's instantaneous downlink slope after the predicted dial rate. It is available because the generator has its own trajectory. It excludes the remote uplink, station oscillator, modulation and interference. If that slope stayed constant, the change during a 0.16 s tone would be about 0.034 Hz, during an 81.92 s train about 17 Hz. Neither extrapolation says how much frequency uncertainty was present initially. A pass can also change curvature during the train.
* **±28 Hz** is a geometric bound from the selected station area at one instant. It is neither a measurement of the orbit error nor an error distribution. The Matrix carrier search is a separate receiver budget. Its assumptions include IC-7100-class oscillator uncertainty. The station bound alone can exceed that budget. See [regional uncertainty](regional-simulation.md) and the [operator checks](../../../docs/matrix-satellite.md#work-within-an-area).
* **62.5 Hz** is one possible separation of adjacent Matrix tone centers. A set of N evenly spaced positions spans (N − 1) times the separation. That span excludes pulse skirts and frequency motion. Neither span nor spacing measures occupied bandwidth, simultaneous power in all positions or interference caused to another user. **Bd** is signaling rate. Listen only displays a conditional Matrix forecast. It does not send this waveform or infer these settings from the received FT calls.

[Franke, Somerville and Taylor, QEX 2020, pp. 14–15](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf#page=8) relate fading-channel frequency spread to tone spacing for FT4/FT8. A common predictable slope and multipath Doppler spread have different consequences. Their protocol and test channels do not establish a Matrix spacing. The [2024 ORBCOMM estimation study](https://www.mdpi.com/2079-9292/13/24/4882) motivates correcting predicted chirp before estimating residual frequency, with a structured signal and ephemeris information. It cannot supply the unknown transmitting station's uplink correction. [Henault and Guimond, 2025](https://doi.org/10.1016/j.asr.2024.12.073) obtained single-pass orbit information by combining Doppler with interferometry from two collocated antennas. These extra measurements are absent from one ordinary USB radio. The [earlier measured VHF replay](passive-replay.md) is an important negative control. Its fitted elements alone predicted later observations worse than the original.

## What Auto chose, and why a tighter grid can cost more

Reproduce with [satellite_link](../../../src/gui/matrix/satellite_link.cpp), both endpoints at height zero, Cedar Park (30.5129, −97.8187) and Nearby (27.5129, −97.8187), 40 W, 0 dBi, 13 dB reserve, zero passband offset, UTC addressing, HF best, IC-7100 shift oscillator. Use each bundled Orbit at the indicated Unix second without correction. For a comparison call `plan_link` with the quote's inputs, the same UTC profile and `Waveform::mid_15`. Count one ten-bit raw word through the default closing quiet slot using `satellite_airtime`. These are instantaneous level estimates. A full message needs a shared path for the entire train.

| Relay and UTC second | Choice | Bd | Hz spacing | Positions | Center span Hz | Margin dB | 10b s |
|---|---|---:|---:|---:|---:|---:|---:|
| RS-44 1797778980 | Auto coded MFSK | 6.25 | 62.5 | 32 | 1937.5 | 13.03 | 81.920 |
| Same | Fixed alternative | 0.2441 | 15.625 | 128 | 1984.375 | 13.95 | 262.144 |
| AO-73 1797852318 | Auto | 0.3255 | 15.625 | 32 | 484.375 | 17.04 | 196.608 |
| JO-97 1797828850 | Auto | 0.3255 | 15.625 | 32 | 484.375 | 18.04 | 196.608 |
| JO-97 1797738990 | Auto | 0.4883 | 125 | 4 | 375 | 17.59 | 262.144 |
| Same | Fixed alternative | 0.3255 | 15.625 | 32 | 484.375 | 27.04 | 196.608 |

The [shared planner](../../../src/matrix/link_plan.cpp) tries a short coded MFSK family on eligible ordinary SSB paths. In `prefer_mfsk` it uses a 62.5 Hz lattice for declared spread up to 31.25 Hz and a 125 Hz lattice above that. Capture, clock slip, slew, energy, receiver work and reserve constrain feasibility and rate. The displayed simulated residual is never an input. For RS-44, zeroing the declared slew, removing channel spread or disabling the RF shift oscillator individually left the spacing at 62.5 Hz. The idealized oscillator case did raise the rate to 15.625 Bd. That is a sensitivity test, with no justification for disabling real oscillator allowances. The normal carrier-search radii were 146.2 Hz on this RS-44 quote and about 435 Hz on the three UHF-uplink quotes.

The last JO-97 pair challenges the fallback order in `plan_wide_offset`. A private variant admitted the 48-cell, one-visit candidate alongside the viable 32-cell, two-visit candidate. It chose the former. Estimated work fell from 2.752 to 1.874 and estimated one-lane reference space from 122,932,836 to 114,340,580 bytes. Actual CPU service gave mixed evidence, consistent with earlier geometry dependence in the [Matrix guide](../../../docs/matrix-modem.md).

| Native CPU trial | 125 Hz receiver seconds / capture seconds | 15.625 Hz receiver seconds / capture seconds |
|---|---:|---:|
| Seed 42, arrival 30 s, clock +2.56 s | 14.91 / 325.02 | 31.55 / 232.84 |
| Seed 997, arrival 0.6 s, clock −2.56 s, reversed order | 1.30 / 295.65 | 6.15 / 203.45 |

These two scheduled trials used GCC 14 Release, Ryzen 5 PRO 5650U, four CPU workers, UTC 1797738990, 435110000 Hz and 174 dB equivalent loss. Use the public amateur key, one DATA value 341, `apply_declared_simulation` for each plan and one scored quiet slot. Both recovered the correct DATA and completion ordinals with no input gaps. A separate seeded Gaussian-noise test including aperture fill plus 30.720 s of scored input took 10.00 versus 8.04 wall seconds respectively, neither producing decisions. Capture lengths, fill and stopping differ. These are short discriminators, without replicated uncertainty or sustained capacity qualification. Aurora Worst controls at the same RF/loss and at 30 MHz/153.6 dB rejected the tighter option. The evidence supports exposing the comparison, keeping the existing shared choice and revisiting it with representative long unsuccessful and successful acquisitions if receiver costs change. There may be better waveforms or selection rules.

## Why many decodes yielded few dots

The earlier generator repeatedly used three station offsets. The map kept the latest valid decode in each grid. Twenty-four messages from two decoded grids correctly left two points. [OscarWatch's FT4 pass table](https://www.oscarwatch.org/spots/passes) and the [dated sample](leo-spot-sampling.md) show both sparse and busy groups. For example the North American RS-44 groups at 00:26, 02:18 and 04:13 UTC on 20 December listed 2, 14 and 3 stations heard. Several reporters, repeated calls, one grid shared by multiple operators and a gap-based grouping rule all affect such counts. They cannot calibrate a single omnidirectional receiver's grid distribution, FT8 fraction or empty-pass rate.

The [new generator](../../../src/gui/satellite_traffic.cpp) assigns illustrative stations to the three existing power and tracking classes for RS-44, JO-97 and AO-73. It takes one site per four-character grid from the [offline place list](place-catalog.md), 200–1,600 km from the listener. When available, two selections at 200–700 km alternate with one at 700–1,600 km per class. The deterministic 120 s groups keep the same caller through a burst. Both uplink geometry and the actual encoded CQ use that station. A caller below its own horizon cannot contribute. Synthetic call labels do not describe any real person or location-specific activity. Sparse regions with fewer than three qualifying grids retain the offset examples, as do GEO and historical scenarios. The distance choices, catalog density and activity cycles are scenario assumptions. More remote callers, rural sites and mobile stations are underrepresented.

The receiver uses only the resulting audio. Standard grid fields yield grid-center dots. Free text, reports without a grid, power hits and the scene's caller list do not. A later decode refreshes its grid for 24 hours. The simulation keeps 64 recent grids, the panel up to 256, and the status lists up to six recent grid IDs. Small maps can overlap neighboring markers. Run counters can outlive map points.

## Comparable Cedar Park run

Repeat the prior [reception setup](cedar-park-reception.md#matched-replay) from 1797805200 through 1797852318, or 376,944 native 125 ms steps. All relays enabled, Auto, Listen only, 5 miles, 0 dBi, aging enabled, no input adjustment. The assumed start is 20 December at 22:20 UTC. The supplied screen ends at 11:25:18 UTC on 21 December. Its AO-73 elevation is 25.3° and range 1,111 km. The bundled elements and chosen site give 17.26° and 1,405 km. The actual site, local elements, session start and prior receiver history cannot be reconstructed exactly.

| Observation | Reported screen | Comparable revised replay |
|---|---:|---:|
| RS-44 FT4 decoded / in band | 8 / 65 | 5 / 66 |
| RS-44 FT8 | 1 / 3 | 1 / 2 |
| JO-97 FT4 | 15 / 45 | 20 / 44 |
| Whole bursts in band / on path | 113 / 113 | 112 / 112 |
| Below −20 dB in 2500 Hz | 63 | 56 |
| Power hits | 108 | 139 |
| Distinct grids | 2 | 9 |

The two runs have different caller geometry. A beacon visit also occupies the only receiver. No numerical gain in decoder sensitivity can be inferred. The replay obtained eight RS-44 measurements in one usable group and one FO-29 sample, insufficient to validate a correction. A valid FT4 message is evidence about reception and sometimes a sender's reported area. Unknown sender tuning, uplink Doppler, transponder offset or inversion and competing relays prevent treating it as an absolute satellite carrier.

## Conditional learning from one radio

A normal Listen only survey previously gathered no fit samples. Automatic USB and simulation can now spend a 30 s UTC-aligned dwell on a candidate direct CW reference. At the start of that dwell the predicted range rate 60 s ahead must be negative at elevation ≥10°, with a nonnegative rate 90 s ahead. This uses forecast geometry, leaves closest approach for callers, and can miss a pass if a different relay occupies the radio. Search bands and Follow beacon remain available. The latter can supply longer arcs. A new fit cannot retune the rest of the selected dwell back to FT just by changing the predicted crossing.

[AMSAT lists RS-44's CW reference](https://www.amsat.org/two-way-satellites/rs-44/) at 435.605 MHz and [AO-7's two mode-specific references](https://www.amsat.org/two-way-satellites/ao-7/) at 29.502 and 145.9775 MHz. AO-7 has power and frequency stability limitations. FO-29's 435.795 MHz reference is also eligible when available, subject to the [catalog caveats](compiled-catalog.md). Availability is not assumed in the field. The simulated keyed envelope is illustrative and does not reproduce exact Morse IDs or duty cycles. This estimator excludes AO-73 telemetry sidebands, JO-97's missing reference, intermittent TO-108 and QO-100. Frequency agreement alone does not authenticate a beacon. Local interference, adjacent users and transmitter drift can contaminate samples.

[Recovery](../../../src/satellite/recovery.cpp) uses at least three measurements ≥4 s apart spanning ≥15 s per group. A new group needs a measurement gap greater than the larger of 1,800 s and 0.4 orbital periods. The old 1,200 s split could turn the ends of each of two 21-minute RS-44 passes into four groups. The [regression](../../../tests/test_satellite_recovery.cpp) uses the real pass geometries with synthetic RF at rise +10, +18, +26, +1240, +1248 and +1256 s. Time separation is a conservative grouping heuristic for these LEOs, not a proof of identity or statistical independence.

At least three groups train an affine phase offset and rate. Reserve the last **two** usable groups when a station area is selected, or the last **one** at Exact site. Thus five or four usable groups respectively are needed. Fit a separate constant frequency bias for each trajectory on identical training samples. Freeze the trajectory and its bias for both comparisons. Each later group must separately meet the 15 Hz RMS limit and beat the admissible original prediction and any qualifying current fit. An apparently good pass cannot average away a bad one. The bounded search must also be unambiguous under its comparison rule and meet 12 Hz training RMS. An unbeaten valid fit keeps its original reference time. An adverse later test can retire it. The bias is excluded from the orbit correction. Fit history is bounded to six groups of up to 16 samples. Future windows split when a correction expires seven days after validation. History uses the adjustments available when that map was recorded. Saving retains real measurements and corrections along with the original TLE. Synthetic updates affect simulation only.

Repeated attempts on one validation pass can select a lucky subset of its samples. An uninterrupted session now tries one fit per eligible group. Restoring a complete group that could already have served as a holdout conservatively defers the next attempt to a separated pass. A partial fourth group can still finish. In the restart regression, adding 400 Hz to pass four caused rejection. Previously a restart allowed a retry eight seconds later. Both uninterrupted and restored paths now defer, and pass five can trigger validation.

### Out-of-sample check and a negative control

Use [the native listening test](../../../tests/test_satellite_simulation.cpp), pinned RS-44, 0 dBi and aging on, at 1800138450, 1800145260, 1800183570, 1800190350 and 1800226290 UTC seconds. These are five separated 30 s visits with elements about a month old. Carry measured samples and accepted adjustments only. The table records the **earlier single-validation rule** at both sites. Score the fifth with the fourth visit's frozen result before admitting new measurements. To reproduce the RMS below, at five-second intervals from 60 s before the fifth visit through 210 s after its start, compare predicted versus independently generated geometric range rate times 435605000 / 299792.458. Omit below-horizon samples. This score excludes the receiver oscillator. The synthetic aging law and site are accessible only to the generator and the test oracle.

| Assumed site | Fifth-pass parent RMS | Frozen correction RMS | Later decision |
|---|---:|---:|---|
| Exact coordinates | 81.47 Hz | 0.18 Hz | Earlier fit retained, age unchanged |
| 5 mi disk, actual site about 4 km south | 61.63 Hz | 48.03 Hz | Correction retired on the fifth visit |
| Exact coordinates, longer Follow beacon | 81.47 Hz | 0.80 Hz | Fit updated on the fifth visit |
| 5 mi disk, longer Follow beacon | 61.63 Hz | 68.01 Hz | Worse than parent, retired on the fifth visit |

For the longer arcs, use Follow beacon for 330 s from each start minus 90 s through start plus 240 s. This yielded 16 retained samples per complete group. The first eligible part of the fourth group was enough for the earlier solver to accept a rate of 2.952 s/day at the nominal center. The longer recording actually made the next geometric prediction worse. The earlier decision was withdrawn only after the receiver had already tuned using it.

**Same audio, different site assumption.** Refit the identical 5 mi observations through the first eligible fourth-group comparison, 24 measurements for the short visits and 53 for the long ones. Use the original single-validation solver. Move only the assumed site, holding the physical station and transmitted trajectory fixed. A dash means no accepted fit. Each entry is the inferred rate in seconds per day followed by the fifth-pass geometric RMS in Hz at that hypothesis.

| Site hypothesis | 30 s visits | 330 s visits |
|---|---:|---:|
| Nominal Cedar Park | +3.146 / 48.03 | +2.952 / 68.01 |
| Physical location, 30.47698°, −97.81870° | +0.141 / 2.28 | — |
| North edge, 30.58475° | +9.242 / 149.01 | +8.779 / 206.19 |
| South edge, 30.44105° | −2.863 / 53.89 | −2.847 / 70.65 |
| East edge, −97.73480° | — | +2.513 / 42.31 |
| West edge, −97.90260° | — | +3.483 / 91.29 |

These are diagnostic site perturbations, with the unlisted coordinate unchanged. The reported RF and sample times stay fixed, so moving the assumed site to the actual one need not reproduce a separately tuned Exact site recording. Holding phase constant at its fourth-visit fitted value instead of extrapolating rate would have given 11.03 Hz and 33.19 Hz at the center. This counterfactual still uses the phase from the full fit. It does not qualify a separate phase-only solver. The sign reversal across the disk demonstrates why capping the rate to match an artificial aging law would be poor evidence.

**Revised decision.** With the added second holdout for areas, neither 5 mi case applied the candidate on the fifth visit. Both stayed at the parent 61.63 Hz and declined the update. This sacrifices some potentially helpful short-arc corrections to avoid extrapolating a rate after only one successful check. The Exact site 30 s case still reached 0.18 Hz. In independent synthetic RF controls, shifts of 0.003° north or east within the declared 5 mi area both allowed an update after five groups, each with less than 10 Hz absolute geometric error at the sixth pass start (1800233070). Generate observations at each start plus 0, 8, 16 and 24 s with the aging model and 42 Hz constant offset. An extra 20 Hz on either held-out group alone caused rejection at the center. The [regression tests](../../../tests/test_satellite_recovery.cpp) cover both directions and restoration. Two validations still cannot identify the true location, guarantee seven days of accurate extrapolation or make the outcome independent of the pass sample.

The location mismatch entered the inferred phase rate. The fourth fit estimated 3.146 s/day against about 0.10 s/day in the generator, despite passing its short comparison. A lower full-arc geometric RMS need not pass the much stricter absolute gate on the sampled arc with frozen bias. In a separate fresh-element 5 mi run, none of the first twelve eligible visits produced a usable correction. Use **Exact site** only with accurate coordinates and height. Setting it cannot locate the radio. The original element epoch always ages, including under an active correction. This controlled experiment does not establish monotonic improvement, a safe maximum TLE age, reliable month-old acquisition, a portable orbit or a new set of mean elements. Real measurements with independent ephemerides and reserved future passes are needed to quantify those risks.

## Verification and limits

A second run through the threaded panel reached 11:25:00 UTC with the same nine grids. A 1920 × 900 expanded-map paint returned the expected green RGB (71, 224, 129) at all nine projected centers. These were (20.5, −101), (34.5, −93), (38.5, −91), (29.5, −95), (41.5, −95), (25.5, −101), (32.5, −97), (35.5, −101) and (35.5, −111) in degrees. This checks projection and display for this replay. Two close dots can merge at a smaller scale.

A separate panel check alternated Map only with the first four scheduled listening visits using Exact site. It found a 2.82 s local correction. Reopening the same whole-second history cursor before and after acceptance yielded identical map pixels. A direct comparison of the fractional latest frame to a rounded scrollbar position had differed, as expected for different epochs. Saving to an isolated temporary directory and loading the snapshot preserved the selected exact radius and contained zero synthetic observations and zero synthetic corrections. Switching to Live audio cleared the simulated fit. The snapshot stores an explicit `RADIUS exact` marker. Unrecognized numeric zero remains invalid so an old malformed radius cannot remove uncertainty. Older versions can skip snapshots with this new marker.

An unrelated reserve-boundary check matters when interpreting the 62.5 Hz examples. The shared Matrix replay with zero RF shift, no spread, 164 dB loss, seed 15891, one CPU worker and fresh background noise missed acquisition at 8.302 against an 8.50 cutoff during validation. Seven of eight additional isolated draws recovered the word and completion, one missed at 8.140, none emitted wrong DATA or showed input gaps. This is the 40.96 s unshifted control in [the Matrix tests](../../../tests/test_matrix_simulation_replay.py), with prior similar results in [the Matrix guide](../../../docs/matrix-modem.md). The seed fixes modeled propagation, not fresh receiver noise. No thresholds were changed. These draws do not estimate success through a satellite.
