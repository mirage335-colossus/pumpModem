# A single-radio search after 3, 7 and 21 days

[Calculation](calculations/recovery.py) · [complete output](calculations/recovery.txt) · [real-audio decoder experiment with synthetic FT4](ft4-search.md#an-audio-check-with-a-native-ft4-decoder) · [operating procedure](single-radio-recovery.md)

**Main result.** In one simulated 21-day case, an ordinary 40-position sweep covered 16 bursts for one caller schedule and **zero** for two other schedules. Rotating the sweep covered 7–10 for each of the four schedules. Listening near a known channel did better still. With the right source model, ten measurements improved the next two days' predictions substantially. Fitting a fixed-ground sender as if it held its satellite frequency produced errors of thousands of hertz.

These calculations explore mechanisms, including failures. They do **not** estimate how much an amateur TLE normally ages, how often FT4 is transmitted, or what an IC-7100 can actually decode. The [separate audio check](ft4-search.md#an-audio-check-with-a-native-ft4-decoder) handles waveform correction and decoding on a small grid. Here a synthetic observation is supplied for every completely covered test frame. There is no decoder in this orbital calculation. A receiver with fading, competing stations, timing errors and unknown signal identity could do much worse.

## Inputs, clock and geometry

* Use object 44909's [archived 30 April 2020 RS2 mean elements](tle-and-omm.md#one-record-all-the-way-through), made available in [Joseph Fitzgerald's message](https://mail.amsat.org/archives/pipermail/amsat-bb/2020-April/077237.html) that afternoon. Treat 17:00 UTC that day as the last information update. Start listening exactly 3, 7 or 21 days later. The epoch precedes the update by about 12 h 15 min. No later orbit or external pass data go to the receiver.
* The reference is a **constructed alternative orbit**. At the same original epoch add 0.000370 rev/day to mean motion, leaving every other parameter unchanged. The stress case adds 0.003500 rev/day. This is a constant error in an initial mean element propagated by SGP4. It is neither a measured error nor a physical model for a drag event. The leading phase displacements over 21 days alone are 2.7972° and 26.46°, or roughly 52 and 496 seconds at 12.797 rev/day. Exact projections use SGP4 and the full elapsed time.
* As in the [historical study](historical-replay.md#what-a-remote-recipient-would-hear), use a hypothetical sender A at 40° N, 90° W and receiver B at 40° N, 78° W, both at zero WGS-84 ellipsoidal height. The model uses the same [simplified, common-time geometry](passive-replay.md#common-conventions). The ground observer knows its location and has perfect sample UTC. No second receiver at A supplies measurements.
* Start a global slot counter $k=0$ at the beginning of the two-day search, a UTC FT4 boundary. A 5.04 s waveform starts at $7.5k+0.452$ s. Eligible slots require both endpoints at least 10° high at both sites. Group contiguous eligible slots into common arcs. For each possible sender phase $p=0,1,2,3$ let one hypothetical station transmit on $k\bmod4=p$ throughout those opportunities. Each phase is a separate experiment. This very active station is a **test stimulus**, never a proposed transmission schedule. No traffic gives zero recoverable observations in every policy.
* The nominal spectral center is 23,200 Hz below the 435.640 MHz satellite output center, with the corresponding inverted input the same distance above 145.965 MHz. This interior test point leaves room for uplink drift. It is an arbitrary numerical fixture, with no operating recommendation. A transmitter perfectly holding the satellite input gives received offset $d_D(B)$ about that point. With a fixed ground frequency the offset is $d_D(B)-d_U(A)$. Add a constant +81 Hz net frequency bias in either case, including when testing the filter.
* The radio is at a single dial for the whole burst. A 2400 Hz usable filter, 100 Hz signal allowance and 100 Hz guard on each side leave ±1050 Hz about the target center. Test the true path at nine equally spaced instants including the endpoints. This is a sampled coverage approximation. No hidden retune within the frame is allowed. Every between-slot retune is assumed to settle in time, with no extra missed slots. Evaluate real tuning gaps separately using the [dwell budget](ft4-search.md#schedule-time-as-well-as-frequency).

## Six tuning schedules

Write $L_N(k)=1600[(k\bmod N)-(N-1)/2]$ Hz. A rotating sweep substitutes $k+\lfloor k/N\rfloor$ for $k$. Let $d_{\rm old}(k)$ be B's midpoint downlink prediction from the unmodified record, evaluated at the nominal test-channel frequency. Each action uses **one** RF center, expressed here relative to 435.640 MHz. The small variation of the Doppler factor across the output band is neglected in choosing tiles.

| Label | RF center offset | Prior information |
|---|---|---|
| `raw52` | $L_{52}$ | Fixed RF band sweep, no predicted pass gate |
| `raw52R` | Rotating $L_{52}$ | Same, changes recurrence phase on each sweep |
| `track40` | $d_{\rm old}+L_{40}$ | Sweep the predicted translated passband |
| `track40R` | $d_{\rm old}$ plus rotating $L_{40}$ | Same, with phase rotation |
| `narrow7` | $d_{\rm old}-23200+L_7$ | Search around the correct cached channel and a possibly wrong orbit |
| `park` | $d_{\rm old}-23200$ | Follow that channel, updating the radio once per slot |

Schedules run in wall time across all 23,040 slots over two days. For efficiency the calculation evaluates them only where the synthetic transmitter could be heard. The formula uses the original slot index, **never** the index among visible or transmitting slots. No policy receives the true pass boundaries. In practice this costs two days of receiver availability. The shifted 40-tile search cannot guarantee complete actual-band coverage if the frozen prediction is wrong. The wider raw sweep is also a finite band, not all possible RF.

### Which bursts reach the audio?

Each cell lists fully covered bursts in phase order 0, 1, 2, 3 for the **held satellite channel**. The denominator counts hypothetical transmissions. A zero is a genuine scheduling failure in this model. Counts in different columns describe different dates and pass geometries.

| Policy | 3 days | 7 days | 21 days | 21 days, larger error |
|---|---|---|---|---|
| Available | 224 / 225 / 228 / 226 | 228 / 226 / 226 / 226 | 227 / 227 / 228 / 227 | 225 / 223 / 223 / 226 |
| `raw52` | 5 / 3 / 8 / 5 | 7 / 5 / 5 / 9 | 4 / 4 / 7 / 6 | 7 / 3 / 5 / 7 |
| `raw52R` | 4 / 6 / 6 / 4 | 7 / 5 / 5 / 3 | 6 / 4 / 7 / 6 | 5 / 3 / 6 / 4 |
| `track40` | 0 / 22 / 0 / 0 | 2 / 25 / 0 / 0 | 16 / 16 / 0 / 0 | 11 / 2 / 2 / 2 |
| `track40R` | 6 / 5 / 5 / 7 | 9 / 6 / 6 / 5 | 7 / 10 / 10 / 7 | 3 / 5 / 3 / 5 |
| `narrow7` | 33 / 31 / 32 / 32 | 35 / 36 / 35 / 35 | 40 / 42 / 46 / 42 | 17 / 16 / 20 / 17 |
| `park` | 224 / 225 / 228 / 226 | 225 / 223 / 224 / 223 | 146 / 144 / 149 / 147 | 21 / 20 / 22 / 22 |
| Peak old midpoint geometric error | 660.0 Hz | 1086.3 Hz | 2328.8 Hz | 13996.0 Hz |

Knowing the channel was exceptionally valuable. Parking at the wrong channel could just as easily observe nothing. The number captured does not measure geometric diversity. Parking can repeatedly miss the steep, informative part of a pass. Rotating trades peak count for better coverage of unknown phases in the 40-tile example. It does not always increase the count. The output includes per-arc coverage and the corresponding fixed-ground alternative.

## From covered bursts to a new prediction

Use the original `narrow7` schedule, phase 0 and the 21-day gap with the smaller injected change. Supply one center measurement per covered burst, corrupted by independent Gaussian error of 3 Hz standard deviation (NumPy seed 772). This is an **assumed estimator error**, unsupported by a detector calibration. Keep one unknown common bias. A different random sequence or unmodeled steps can change the outcome.

Fit changes in mean argument of latitude and mean motion at the original epoch, fixing inclination, node, eccentricity vector and drag. Use the [prior fitting coordinate convention](passive-orbit-estimation.md#parameterization). In scaled variables $x$ the changes are $0.1x_0$ degrees and $0.0001x_1$ rev/day. Remove the mean measured-minus-predicted difference at each trial. Divide the remaining residuals by 3 Hz, append $x_0/2,x_1/6$ as regularization, and solve from zero with bounds ±10, ±25 and central differences of 0.001 scaled units. Quarantine solutions on a boundary. The model family includes the injected state.

Evaluate every version, including the unchanged orbit, over the **same subsequent 48 hours** after the training window, with 864 common slot midpoints in nine arcs. Each future value below is RMS error of the one-way geometric downlink at the indicated site. No noise, bias or further fit is applied in this test. The receiver did not use future data to choose the earlier schedule.

| Sender and fitted model | Training hours | Samples | Train RMS, Hz | Future B, Hz | Future A, Hz |
|---|---:|---:|---:|---:|---:|
| Original orbit | 0 | 0 | — | 1160.84 | 1164.65 |
| Held channel, one leg | 6 | 0 | — | — | — |
| Held channel, one leg | 12 | 10 | 3.09 | 2.21 | 2.21 |
| Held channel, one leg | 48 | 40 | 3.00 | 1.14 | 1.14 |
| Fixed ground, incorrectly fit as one leg | 12 | 10 | 806.03 | 4581.16 | 4647.12 |
| Fixed ground, known A and two legs | 12 | 10 | 2.08 | 4.47 | 4.47 |
| Fixed ground, incorrectly fit as one leg | 48 | 43 | 1484.85 | 3518.73 | 3553.58 |
| Fixed ground, known A and two legs | 48 | 43 | 3.58 | 1.72 | 1.72 |

The wrong-leg fits hit bounds and must be rejected. Their predictions show the cost of ignoring that warning. The correct 48 h held-channel fit estimates −0.01336° of phase change at the **old epoch**, +0.00037187 rev/day of mean motion and a separate +81.52 Hz bias. The apparent precision reflects a favorable two-parameter inverse problem with correct associations, closely matched dynamics and many usable transmissions. The [real VHF replay](passive-replay.md#measured-vhf-replay) illustrates how clock behavior can change the interpretation.

Three further checks show what is gained or lost.

1. **Change the next listening action.** Freeze the 12 h estimate and its fitted bias. Over the remaining 36 h of the original interval, parking on that forecast would have covered 166 of 166 opportunities. Parking on the original prediction would have covered 107. Keeping the initial search would cover 30. These are counterfactual schedules. The 48 h fit above still uses only the original search observations. It does not benefit from the extra frames.
2. **Lose the link between absolute frequencies of successive bursts.** On the same 40 captured frames, allow an arbitrary constant per burst. Retain only a within-frame frequency difference at ±2 seconds about the midpoint, with independent endpoint errors equivalent to 3 Hz each (difference noise $\sqrt2\,3$ Hz, seed 63). Fit the same two geometric parameters. Future errors rise to **88.75 Hz at B and 88.81 Hz at A**. This sensitivity check holds the original capture set fixed. Actual hopping would change coverage too. A freely varying slope inside each burst would remove even this information.
3. **Attempt a remote prediction.** With the 48 h held-channel orbit, peak downlink errors are 2.35 Hz at B and 2.87 Hz at A. If A and B both applied the recovered solution to their own legs, the inverting A-to-B geometric residual $e_D(B)-e_U(A)$ has 0.77 Hz RMS and 1.65 Hz peak. The first common slot after the cutoff is predicted at 2020-05-23 23:47:07.5 UTC, agreeing at slot resolution with the reference. The old orbit predicts 23:48:00. This uses perfect clocks and a shared orbit. No frequency reference, translator, peer coordination, link margin or Matrix message is verified by this calculation.

### A prior too narrow to recover

In the larger 21-day error case, the same search supplies 17 phase-zero observations. Give the estimator the additional assumption that **only mean motion** has changed and that initial phase is exact. Profile the common bias. Try a complete finite motion grid spaced by 0.000030 rev/day including both endpoints, then refine the best grid point within the interval. The endpoints can require a shorter last step. This is a deliberately favorable one-dimensional test.

| Motion search half-width, rev/day | Starts | Result, rev/day change | Train RMS, Hz | Future B / A, Hz RMS |
|---|---:|---:|---:|---:|
| Original orbit | — | 0 | — | 8159.12 / 8532.73 |
| 0.002500 | 168 | +0.002500000, boundary | 836.44 | 3067.24 / 3096.58 |
| 0.006000 | 401 | +0.003499960, interior | 2.94 | 0.13 / 0.13 |

The tight solution fails despite improving the original orbit. Widening the motion interval worked here because the error was put exactly in this coordinate. In an actual recovery, check frequency offsets, clock steps, sender behavior, neighboring objects, plane and phase displacement and drag. Keep alternative basins and assess them on new passes. A maneuver or a bad association can make both searches inappropriate.

## Reproduce and challenge

Use the [existing pinned environment](passive-replay.md#reproduce-offline) in `calculations/`. No online catalog, archive data download, native modem or radio is needed to run the geometric calculation after the dependencies are available.

```bash
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
python3 -B recovery.py | diff -u recovery.txt -
```

The saved output used CPython 3.13.5, compiled sgp4 2.25, SciPy 1.16.2 and NumPy 2.3.3. Compare numerical values and optimization status if another build rounds differently. The experiment deliberately keeps the search schedules independent of true visibility. When changing the examples, vary transmitter duty, slot phase, start error, orbit error family, clock, loss and filter measurements independently. Preserve every attempted pass. Test wrong-channel and no-transmitter controls. Replace the ideal center measurements with actual detector outputs before estimating service quality. A higher count under one policy or a successful fit on one family does not establish an optimal strategy.
