# How much FT traffic gets through at Cedar Park?

**Later update.** The [regional caller and beacon study](spacing-grids-and-corrections.md) supersedes the three-location generator for ordinary FT-capable LEO scenes. The comparisons below retain the earlier fixed caller geometry.

20 December 2026. This study separates the number of callers, reception in one USB channel, and the detector's ability to decode that audio. It revisits the [regional replays](region-replay-update.md) using the [reported LEO sample](leo-spot-sampling.md), [power screen](spot-power-check.md) and [link budget](pass-link-budget.md). The [operator guide](../../../docs/matrix-satellite.md#try-a-pass-without-radio-hardware) describes the counters.

The reported run ended at 11:35:16 UTC on 21 December, with two FT4 decodes, no FT8, 31 power hits and 122 complete modeled bursts inside the receiver filter. **There was already substantial simulated traffic.** With no split by mode or strength, that screen could not say how many FT8 opportunities there were or whether the decoder should have recovered any. The last line about pass eligibility describes only the current instant. The ratio of two successful decodes to 122 generated bursts cannot estimate on-air activity.

## Field evidence and counterexamples

* [OscarWatch's FT4 pass table](https://www.oscarwatch.org/spots/passes) on 20 December 2026 included a four-minute RS-44 group at 05:36 UTC with three stations heard by one reporter, then a 22-minute group at 09:19 with 30 stations and eight reporters. JO-97 at 10:32 had eight stations and four reporters over 12 minutes. The service groups activity across reporting stations until a gap longer than 20 minutes. This can combine several local visibility windows. No exposure denominator for empty passes, frequency coverage or antenna gain at Cedar Park is available. The [24-group sample](leo-spot-sampling.md#one-dated-sample-of-activity) documents both sparse and crowded examples. A service collecting FT4 cannot estimate FT8's share.
* For a North American comparison, the same table lists two, 14 and three stations heard on RS-44 at 00:26, 02:18 and 04:13 UTC. Each group's longest reported path ended at WT0DX. The [02:18 group detail](https://www.oscarwatch.org/spots/passes/1336) lists 156 reports, 70 CQ calls, two reporters, a −12 dB median and 12 inferred completed contacts over 18 minutes. The [previous day's 03:53 group](https://oscarwatch.org/spots/passes/1318) lists four stations, one reporter, 37 reports, a −10 dB median and one completed contact. These details came from search-indexed page summaries. The individual pages were intermittently inaccessible. Reporter grid DM79pn is geographically distinct from Cedar Park, and several reports can describe one exchange.
* [A50QO's August 2026 expedition log](https://www.qsl.net/a50qo/operating.html) provides a different observation unit. Two operators with separate stations made 1,564 contacts. Of 487 FT4 contacts, 145 were on low Earth orbit (LEO) satellites and 342 on QO-100. The mode table identifies RS-44 as their LEO FT4 satellite. All 202 FT8 contacts were on QO-100. The operators chose what to transmit and when to listen. This measures neither background occupancy nor the odds for an unattended receiver. QO-100, a geostationary satellite near 26° E, is below the horizon at Cedar Park.
* [An operator's account](https://ericaslab.dev/post/ft4_on_sats/) includes a successful LEO FT8 contact. [ON8NT's equipment-specific records](https://www.pennineham.org.uk/members-blogs-and-reports/on8nt-notes) include FT4 contacts with a vertical. These are useful counterexamples to impossibility. An actual vertical can have a deep elevation null. A nominal 0 dBi setting cannot reconstruct a particular antenna, preamplifier or local noise environment.
* [R3 Radio Research](https://r3radioresearch.com/p/ft4-satellite-operations/) describes working around −12 to −8 dB and sometimes decoding around −15 dB on RS-44. The [selected reports](leo-spot-sampling.md#selected-groups-with-level-information) include medians of −10 to −2 dB on RS-44 and −9 to −8 dB on JO-97. These are conditional on reception. Undetected frames, unknown site gain and multiple reporters make fitting the mean of **all** generated signals to the mean of **successful** reports unsound.

The defensible scenario keeps busy FT4 intervals, quiet passes, concurrent callers, occasional RS-44 FT8 and a separate directional QO-100 example. AO-73 digital remains experimental. FO-29 digital remains a deliberately selected historical case. The [traffic schedule](../../../src/gui/satellite_traffic.cpp) is unchanged in this comparison. Its repeating eight-hour activity regimes, synthetic CQ messages and three fixed sender locations are test inputs. They do not reproduce individual contacts or a measured traffic distribution.

## Matched replay

The operator supplied Cedar Park, TX and current time. Use 20 December 2026 at 22:20:00 UTC as the approximate start and the displayed end time on the following day. The precise start second, settings and locally imported predictions are unknown. This is a **comparable interval**, not a reconstruction of the 122 individual bursts.

For reproduction, initialize [SurveySetup](../../../include/datapump/satellite/simulation.hpp) with (30.5129°, −97.8187°, 0 m), 5 miles, 0 dBi, all catalog modes enabled, Auto, Listen only, aging on, the bundled orbital elements and no adjustments. Start a fresh SurveyScene at Unix 1797805200. Call step() 381,728 times at 125 ms per step to reach 1797852916. Read the run totals and activity in catalog order. Speed only controls how fast the worker requests more steps. The synthetic receiver is displaced half the radius toward the equator. Both ends must see the relay. Clock, oscillator, antenna gain, tuning policy, interference, fades and noise samples stay fixed between comparisons. The baseline is df61ac91.

| Relay and mode | Whole in band | Earlier median / strongest dB | Revised median / strongest dB | Below −20 dB earlier → revised |
| --- | ---: | ---: | ---: | ---: |
| RS-44 FT4 | 70 | −34.05 / −24.84 | −22.93 / −11.84 | 70 → 46 |
| RS-44 FT8 | 3 | −35.82 / −29.37 | −21.40 / −15.02 | 3 → 2 |
| JO-97 FT4 | 46 | −26.44 / −13.12 | −15.26 / −5.67 | 40 → 17 |
| All | 119 | −31.49 / −13.12 | −21.19 / −5.67 | 113 → 65 |

These are isolated modeled burst energies relative to 2,500 Hz of noise, rounded to 0.01 dB for comparison. The first two scenarios used temporary instrumentation at the generator boundary. Start time, relay, mode, sender and concurrent-caller flags matched for all 119 whole bursts, all in band. Only two earlier bursts reached −16 dB. The revised scenario has 36 at or above that level. The three revised FT8 bursts reached −23.02, −15.02 and −21.40 dB. Their average linear frequency slopes were only +0.039, −0.007 and −0.014 Hz/s. **Large residual drift was not the main reason for these particular FT8 misses.**

### Separate the two changes

| Levels | Receiver | FT4 | FT8 | Power hits | Distinct grids retained |
| --- | --- | ---: | ---: | ---: | ---: |
| Earlier | Earlier | 0 | 0 | 32 | 0 |
| Earlier | Revised | 2 | 0 | 32 | 1 |
| Revised | Earlier | 27 | 1 | 126 | 2 |
| Revised | Revised | 29 | 1 | 126 | 2 |

With both changes the receiver recovered **8 of 70 RS-44 FT4, 1 of 3 RS-44 FT8 and 21 of 46 JO-97 FT4**. The level change explains most of the difference here. Increasing caller counts would have obscured the problem. Earlier-level rows use the earlier waveform generator. Revised-level rows use the same scene with the two bounded-drive callers described below. Crossed comparisons exchange only the detector or generated levels, with metadata adapted for counting. Synthetic traffic, gain, station geometry and noise are never given to the decoder as hints.

The complete revised native scene ran 47,716 simulated seconds in 325.7 s of wall time (about 146×) while other local work ran. The earlier run took 211.3 s under different load. These numbers include geometry, audio, spectrum, receiver and grid processing, and exclude UI refresh and hardware. They are not a controlled speed comparison. Extra sync searches cost work on long windows. A 1000× setting is a ceiling and processing all samples takes priority.

Two short cross-checks help interpret the result.

* [Cedar Park at 01:04:00 UTC](../../../tests/test_satellite_simulation.cpp) on 21 December, same setup, 30 seconds. Two in-band FT4 callers were below −20 dB. The one FT8 transmission starting at 01:04:15.500 yielded its correct grid. The regression checks a decoded location, independently of the opportunity counters.
* Austin (30.2672°, −97.7431°), 250 miles, 0 dBi, 20 December from 22:08:30 UTC for 120 s. The earlier [AO-73 example](region-replay-update.md#measured-outcomes) gave 0 FT4 and 19 power hits. The revised level model with stationary candidate refinement alone still gave 0 FT4 and 24 hits. The additional moving search produced three FT4 decodes, three grids and 24 hits from the same four in-band bursts. The fourth remained missed. The short regression covers the first two. In a separate 5-mile Austin RS-44 check at 15:03 UTC for 120 s, the revised receiver gave 8 FT4 and 1 FT8 from ten FT4 and one FT8 in band.

## Signal-level assumptions

The earlier fixed-drive model reduced amplitude for long slant ranges on both links, included a square-root sine elevation factor and multiplied by a time-varying fade. A long path on the relatively high RS-44 orbit could therefore reduce even the strongest example to well below common decoder sensitivities. That is possible for a weak station. Applying it to every caller left no better-driven example. A [recorded FO-29 experiment](https://destevez.net/2017/11/first-ft8-test-through-fo-29/) documents varying uplink power, although it used different hardware and a different spacecraft.

The revised model retains the weaker fixed-drive sender and lets the two better-tracked callers try to sustain a small directional share of the downlink. The following choices are **scenario parameters**, with no measured transponder allocation or ground transmit recommendation implied.

| Relay | Wanted carrier EIRP before loss and fading, callers 0 / 1 | Uplink range to hold it, km |
| --- | ---: | ---: |
| RS-44 | 5 / 10 mW | 2,250 / 3,000 |
| JO-97 and AO-73 | 0.5 / 1 mW | 1,500 / 2,000 |

At equal range, the 146 MHz downlink has about 9.5 dB less free-space loss than the 436 MHz downlink, motivating the 10 dB difference. Under unity spacecraft gain the two stronger RS-44 examples together would require at most 15 mW, 0.3% of the historical 5 W rating. [Published powers and their limits](pass-link-budget.md#what-published-power-figures-mean) include 300 mW PEP on AO-73 and no reliable present linear output for JO-97. Neither a peak rating nor a beacon rating measures an available average share. The [report power check](spot-power-check.md#reproducible-examples) gives about 1.94 mW for a −10 dB report at 1,300 km under its favorable assumptions, rising to 7.76 mW at twice the range. That constrains the scale of the test, without identifying unique powers or how often anyone achieves them.

1. Let P be the tabulated directional watts, R the corresponding reach and r the actual uplink range in km. Use P × min(1, R/r)². This simple drive limit neglects uplink obstructions beyond the visibility check and does not simulate a control loop.
2. The [shared path loss](../../../include/datapump/satellite/path_loss.hpp) is free-space loss plus 3 dB and a low-angle allowance of 6 × max(0, 1 − elevation/30°)² dB. Apply local gain once. Divide received watts by k × 500 K × 2,500 Hz. The temperature is illustrative. The receive-gain menu does not change remote callers' equipment.
3. With noise RMS 0.06 across 4 kHz, the reference noise variance is V = 0.06² × 2,500 / 4,000. For a linear signal to noise ratio S, use peak amplitude A = √(2VS). Retain the existing soft ceiling A / √(1 + (A/0.377)²) and amplitude fade ranging from 0.5 to 1. This limits high-gain cases to approximately +15 dB before fading. It approximates a finite relayed signal quality. A common nonlinear amplifier with shared gain memory, forwarded noise and intermodulation would require more evidence.
4. For a complete N-sample burst, accumulate the squared complex envelope including the shaped ramp and fade. Report 10 log₁₀(sum / (2NV)). This is an isolated **pre-filter** diagnostic. The real detector receives filtered audio, noise and other signals. Tests compare the diagnostic with noise-subtracted audio near filter center. Skirts, filter edges and interference can change the usable level considerably.

The panel's **below −20 dB** bucket is descriptive. It neither discards frames nor awards evidence. Complete in-band counts require every nominal tone to remain in 300–2,700 Hz during uninterrupted tuned visibility. The decoder can sometimes recover partial or edge frames. Accordingly, decoded and complete counts are independent and their ratio is not a formally matched success probability. Power hits can repeat on one carrier. A grid dot requires a decoded standard locator and represents a grid center, not a known antenna position.

## Why residual drift needs a separate test

Franke, Somerville and Taylor's [QEX paper, Table 5](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf#page=5) gives simulated 50% decoding points in white Gaussian noise of −15.3 dB for FT4 and −19.6 dB for FT8 with single-symbol detection and belief propagation. Their block detection plus hybrid ordered-statistics decoder reaches −17.5 and −20.8 dB respectively. The same paper reports worse thresholds on channels with frequency spread. These are useful reference scales. The endpoints depend on the detector, acquisition, channel and definition of success. Random multipath spread and a deterministic, correctable frequency ramp are different impairments.

A 2 Hz/s residual moves about 25.3 Hz over 12.64 s of FT8, roughly four tone intervals. Over 5.04 s of FT4 the same error moves only 10.1 Hz, about half a tone interval. High power can coexist with weak alignment to the expected synchronization tones. Improving the demodulator after a stationary-only search cannot recover an absent search candidate. An early experiment refining stationary candidates alone still missed all 24 FT8 frames at +2 Hz/s. Retrying the old receiver with more iterations also failed on the [wide-radius AO-73 example](region-replay-update.md#measured-outcomes). Giving it the true drift recovered three of four, a diagnostic unavailable during passive reception.

The [satellite detector](../../../src/gui/satellite_detector.cpp) requests an additional bounded search in the existing [native FT receiver](../../../src/legacy/ftx.cpp). Both simulated and live satellite audio use it. Ordinary Legacy calls retain their prior default.

* Keep the normal rolling search and decoder. In addition, align existing half-tone waterfall rows along trial slopes and rescore the known Costas groups for newly complete starts. One half-tone per FT4 group interval corresponds to 6.58 Hz/s. Two or four half-tones per FT8 interval correspond to 1.09 and 2.17 Hz/s. Try both signs. Shift proposals back to the frame midpoint. The existing predicted correction, when present, precedes this residual search.
* Revisit up to six leading stationary proposals and two per trial slope with sync score at least 12, requiring complete retained audio. Cache attempted time and frequency cells and skip already decoded neighbors. A very crowded band or two signals at nearly identical time and frequency can exhaust or share these opportunities.
* Re-mix the original samples, retaining 32 complex values per symbol. Search timing offsets in sixteenths of a symbol over ±10/32. Remove the known sync tones, transform each sync group and sum group powers along fixed and linearly moving frequency hypotheses. There is no phase continuity assumption between sync groups. The center search spans ±½ tone at 1/16-tone spacing. The fit extends to about ±9.86 Hz/s for FT4 and ±2.44 Hz/s for FT8. Those are search bounds, not guaranteed capture ranges.
* Compute matched tone amplitudes and run the ordinary 25-iteration belief-propagation and CRC checks, then the existing message parser and duplicate suppression. No additional known address, callsign or simulated grid is supplied. When initial slope is zero, the two overlapping banks would have identical samples until the first 15-second restart. Reuse that work and start the staggered bank then. For a nonzero initial slope, retain both initial frequency centers.

### Native receiver controls

Use the production 8 kHz shaped baseband for `CQ K1ABC FN42`, real projection with phase φ + 2π(ft + ½d(t − T/2)²) over burst duration T, and white Gaussian noise of RMS 0.06. Normalize by the actual mean squared real signal including ramps, targeting the indicated SNR relative to V above. Feed 1,000-sample chunks to a fresh Detector at Unix 1797778980 for 10 s (FT4) or 18 s (FT8). Report no predicted slope. Require the correct mode, FN42 center, midpoint within 0.25 s and carrier within 15 Hz. These checks measure correct acquisition of an expected example, not live attribution.

For the first experiment use trials j = 0…3, carrier 1249.37 + 1.731j Hz, phase 0.11 + 0.9j radians, starts 3,616 and 4,000 samples respectively. Use C++ mt19937 seeds 1117 + j (+123 for FT4), normal_distribution of float under GCC 14.2/libstdc++. Match each noise realization across slopes and strengths. Counts are out of four per level in order **−4, −8, −12, −15, −18, −21 dB**.

| Mode | Unannounced slope, Hz/s | df61ac91 | Additional search |
| --- | ---: | --- | --- |
| FT4 | 0 | 4, 4, 3, 1, 0, 0 | 4, 4, 4, 3, 0, 0 |
| FT4 | +0.5 | 4, 4, 4, 0, 0, 0 | 4, 4, 4, 3, 0, 0 |
| FT4 | +2 | 4, 4, 3, 0, 0, 0 | 4, 4, 4, 2, 0, 0 |
| FT8 | 0 | 4, 4, 4, 4, 4, 0 | 4, 4, 4, 4, 4, 0 |
| FT8 | +0.5 | 4, 4, 4, 4, 0, 0 | 4, 4, 4, 4, 4, 0 |
| FT8 | +2 | 0, 0, 0, 0, 0, 0 | 4, 4, 4, 4, 4, 0 |

Both versions also recovered all 16 controls at −8 and −12 dB when supplied the true +2 Hz/s. Four 18 s noise-only controls produced no FT events. Across 164 trials per version no unmatched FT detections were observed. Total process CPU time was 22.91 s before and 17.92 s after on a Ryzen 5 PRO 5650U, 12 logical CPUs, about 15 GiB RAM, Release CPU build. These short, frequently reset captures benefit particularly from the duplicate-start optimization. They do not measure continuous accelerated throughput.

A second set changed the start to 2900 + 337j samples, carrier to 541.09 + 255.237j Hz, and seed base to 40203 for j = 0…7. No changes to the detector followed selection of these cases.

| Mode and SNR | Slopes, Hz/s | Earlier counts of 8 | Revised counts of 8 |
| --- | --- | --- | --- |
| FT4, −12 dB | −8.5, −3.2, +5.7, +8.2 | 0, 5, 0, 0 | 8, 8, 8, 7 |
| FT8, −16 dB | −2.2, −1.4, +0.86, +1.74 | 0, 0, 0, 0 | 8, 8, 8, 8 |

No unmatched FT events occurred, including eight additional 18 s noise controls per version. The missed FT4 and the −21 dB failures remain important. These small paired grids cannot estimate a population threshold, a long-run false alarm rate, sensitivity to rapid curvature, behavior in real interference or the reception probability of a particular antenna. Independent recordings and the [detector regression tests](../../../tests/test_satellite_detector.cpp) complement the generated signals. Better acquisition, multi-symbol metrics or a joint fit across a curved trajectory may improve some cases. Compare added hypotheses against false decodes, overlapping traffic and CPU cost before assuming a net benefit.

## Processing cost and validation scope

For a shorter comparison, hold the revised generator fixed and replay Cedar Park from 01:00 to 01:05 UTC on 21 December. Compare the earlier detector source with default refinement off (A) and the revised detector (B), linked against the same current libraries. Both see 15 complete bursts including one FT8. A decoded two FT4 and one FT8, B decoded three FT4 and one FT8. In ABBA then BAAB order, wall times in seconds were 7.37, 5.70, 4.71, 3.82 then 8.94, 4.15, 3.87, 4.82. Across these four repetitions per build the median rose from 4.01 to 5.26 s per 300 s of simulated time. Variable machine speed limits precision. Budget for extra work during sustained listening despite the shorter isolated-frame timings above. No samples were omitted to meet a speed target.

The native GUI built. The Matrix group passed 29 checks and the shared contract group passed 26. A final 38-check selection, overlapping those groups, included the revised [simulation cases](../../../tests/test_satellite_simulation.cpp), [audio levels](../../../tests/test_satellite_traffic.cpp), [detector](../../../tests/test_satellite_detector.cpp), [panel](../../../tests/test_satellite_panel.cpp), live monitor, Legacy FT browser, interface and frontend checks. The detector and traffic cases passed ASan and UBSan with leak detection disabled. Thirteen source-bundle checks and the [offline source guard](../../../cmake/SatelliteOffline.cmake) passed. These local tests used no cloud, USB radio or on-air contact. The application has no new network dependency. The results qualify the listed synthetic and regression cases only.
