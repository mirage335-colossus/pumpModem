# What two old sets of elements can tell us

**Historical calculation, 17 December 2026.** A pair of orbital solutions can answer whether two operators would tune alike, or whether a proposed correction describes the difference. They can agree and both be wrong. Here the comparison uses actual archived elements, a published pass with a numerical result for cross-checking, and an explicitly hypothetical pair of ground stations. There is no new recording, precise reference orbit or modem trial.

Three experiments address different questions. The [inputs and calculation](calculations/historical_geometry.py) and [complete output](calculations/historical_geometry.txt) travel with this note. The [signal model](signal-model.md) defines the signs and approximations.

## Can the calculation reproduce known scales?

**FO-29, 23 October 2017.** Daniel Estévez published [the recording circumstances, observer coordinates, TLE, frequencies and decoded slots](https://destevez.net/2017/11/first-ft8-test-through-fo-29/). Re-evaluating the 20:26:00–20:42:30 UTC interval at 40.5962° N, 3.6963° W and an approximate 700 m height gives a maximum elevation of 40.95°, peak absolute beacon slew of 35.33 Hz/s at 435.795 MHz and self-return slew of 23.49 Hz/s at nominal 145.990 → 435.810 MHz. This agrees with the report's roughly 40°, above 35 and above 20 Hz/s. These are modeled rates. The comparison tests the sign of the inversion, scale, epoch and approximate geometry. It does not independently validate the orbit or the hardware.

The reported **24 decodes in 33 FT8 transmit periods** were from one recording of a station's own return, using a directional Arrow antenna, separate SDR and variable power. The TLE epoch was after the pass. Even the successfully decoded content was an unintended empty text message. This is unusually valuable evidence of feasibility under motion, with no direct estimate for two stations, omnidirectional antennas, Matrix, a forecast made the previous day, or the effect on neighbors. Later [AMSAT guidance on FO-29's licence](https://www.amsat.org/ans-081-amsat-news-service-bulletins/) explicitly excludes digital emissions on the analog transponder. Treat this as historical evidence only.

## Can one timing correction travel between sites and days?

**LilacSat-1, 9 July 2017.** Use the two published TLEs in [Estévez, *WSJT-X and linear satellites, part II*](https://destevez.net/2017/10/wsjt-x-and-linear-satellites-part-ii/), epochs 2017 days 183.50952476 and 189.87025697. Only the low-orbit geometry is borrowed. We attach a hypothetical 436.5 MHz carrier. This is no claim about an available analog relay on that spacecraft. The later set is a comparator. Neither is truth. This experiment tests the author's useful suggestion to shift the predicted curve in time and share that shift.

Let $d_o$ and $d_n$ denote the old and newer one-way Doppler curves. Find each zero of range rate by bisection. If the old curve crosses at $t_o$ and the newer at $t_n$, evaluate $d_o(t+\delta)$ with $\delta=t_o-t_n$. This sign matters. Shifting the curve does **not** reset UTC, the audio timestamps, or Matrix word addresses.

For the Madrid-area site in the report, 40.6007° N, 3.7080° W, modeled height 700 m, that difference is **−7.3822 s**, reproducing the published magnitude of 7.38 s. Hold that one number fixed. Two additional sites were chosen to test spatial transfer, one displaced mostly east, one north. All statistics below use integer seconds within ±450 s of 03:12 UTC with elevation ≥10° under the later solution. They are maxima of absolute frequency difference.

| Site | Peak elevation | Local shift | Uncorrected | Madrid shift | Local shift applied |
|---|---:|---:|---:|---:|---:|
| Madrid | 75.5° | −7.3822 s | 1,331.67 Hz | 1.61 Hz | 1.61 Hz |
| 40.6° N, 1.3° E | 47.9° | −7.3889 s | 1,035.54 Hz | 4.06 Hz | 3.51 Hz |
| 45.6° N, 3.7° W | 46.0° | −7.3690 s | 1,014.62 Hz | 4.94 Hz | 3.90 Hz |

This is a strong positive result for a reduced search in this example. It also shows why a station should retain frequency and slope uncertainty after fitting time. Even giving each station hindsight about its crossing leaves a shape error. A half-bin on a 160 ms rectangular tone is 3.125 Hz. That is a scale for loss at a fixed template, **not** a decoder limit. Additional frequency hypotheses could absorb part of the residual.

### Reuse on subsequent passes

Continue both sets without updates for 48 h. Use only the Madrid site. Compare the original fixed correction with a fresh zero-crossing fit made separately on each later pass. The latter is a hindsight comparator unavailable to a pure forecast. The [output](calculations/historical_geometry.txt) includes all 12 later intervals. Selected rows show differing geometry and an instructive failure.

| Rise at 10°, UTC | Peak elevation | Fresh shift | Without adjustment | With original −7.3822 s | With fresh shift |
|---|---:|---:|---:|---:|---:|
| Jul 9 04:52 | 17.0° | −7.5774 s | 500.44 Hz | 13.11 Hz | 1.64 Hz |
| Jul 9 09:42 | 53.1° | −8.0657 s | 1,209.57 Hz | 103.20 Hz | 7.19 Hz |
| Jul 10 02:21 | 52.3° | −10.0031 s | 1,504.59 Hz | 395.31 Hz | 7.56 Hz |
| Jul 10 08:49 | 75.1° | −10.8106 s | 1,917.71 Hz | 610.50 Hz | 0.85 Hz |
| Jul 11 03:04 | 35.5° | −13.2752 s | 1,495.20 Hz | 665.23 Hz | 8.17 Hz |

A single old shift still helps substantially here. It cannot be assigned a general lifetime of several hours at a few hertz tolerance. Both solutions age together and their mean motion and drag terms differ. These are **differences between extrapolations**, including on the original pass. The experiment does not establish which is closer to reality, the error of a fresh forecast, the typical behavior of a higher orbit, or the merit of propagating a new state vector. A practical comparison should add the latest available GP set, a fitted time-and-rate update, an independently timed beacon and later held-out observations as described in [orbit forecasts](orbit-forecasts.md).

## What a remote recipient would hear

**RS-44, 30 April to 3 May 2020.** Two checksum-valid pairs for catalog 44909 appear in [an AMSAT-BB message quoting Igor Blinov](https://mail.amsat.org/archives/pipermail/amsat-bb/2020-April/077233.html) and [Joseph Fitzgerald's distribution notice](https://mail.amsat.org/archives/pipermail/amsat-bb/2020-April/077237.html). The posts are dated 14:10 and 16:23 UTC on 30 April. The epochs are days 120.96346743 and 121.19801016 in a leap year, 5.629 hours apart. Both posts predate the 17:00 UTC start used here. Exact provider issue times and tracking data overlap are unknown. The [nominal mapping](spacecraft.md) uses a 145.965 MHz uplink and a 435.640 MHz downlink with inversion. These are center frequencies for arithmetic, without any assertion about permissible traffic or actual oscillator offsets.

Let A be 40° N, 90° W and B be 40° N, 78° W, both fixed at zero ellipsoid height, approximately 1,024 km apart. These sites illustrate a regional link. They are not inferred user locations. Use the later set to define common visibility. Across all 12 common windows at 10° minimum elevation during 72 h, the greatest sampled **two-leg disagreement** between early and late predictions is 0.655 Hz. The largest absolute uncompensated offset is 5.912 kHz. Both can be true. The sets are close in epoch and might share observations and model errors. This one favorable pair cannot calibrate a 72 h uncertainty interval. Comparing its numbers with the low-orbit study as if only altitude changed would also confound age separation, station geometry and satellite properties.

![Calculated shift and slope over one common RS-44 pass. The remote path, self-return and downlink-only curves have different slopes and zero crossings.](calculations/pass.svg)

The plotted window has the greatest absolute through-path slew among the 12 windows. The [figure generator](calculations/pass_figure.py) samples every five seconds. Tables used one-second sampling. At 16:36:13 UTC on 1 May the computed uplink shift at the satellite is −35.1 Hz. At B the downlink shift is +96.1 Hz. The uncompensated inverting path gives **+131.2 Hz**, while the self-return at A gives **−69.6 Hz**, even differing in sign. Over the window the largest error from substituting the self-return curve for the remote one is **1,350.38 Hz**. An echo can help estimate a common translation offset after local calibration. It cannot stand in for B's kinematics.

| Interval | Largest uplink change at A | Largest downlink change at B |
|---|---:|---:|
| 160 ms | 1.89 Hz | 7.88 Hz |
| 5.12 s | 60.40 Hz | 252.25 Hz |
| 15.36 s | 181.12 Hz | 756.22 Hz |
| 60 s | 703.44 Hz | 2,921.29 Hz |

Each is the largest absolute endpoint difference for intervals wholly inside the window, starting on integer seconds. The two columns can attain their extrema at different times. With the transmitter compensating its own leg, the receiver still has to follow the right column locally. Correcting only the smaller *net* through-path rate would plan too little tuning range on that leg.

The peak through-path slew here is 37.48 Hz/s. A common sample-time error of 10, 100 or 1,000 ms applied to both predictions gives peak discrepancies of 0.375, 3.748 and 37.483 Hz respectively. Independent timing errors at A and B require separate propagation. A finite light-time model differs from the simultaneous first-order through prediction by up to 0.161 Hz in this window. That comparison bundles epoch and frequency-factor approximations. It does not include relativity, transmitter group delay or the ionosphere. It argues for measuring the audio timing chain before arguing over sub-hertz numerical precision.

## What a page deadline would mean

Imagine that every eligible second has a working payload, both stations ready, no interference, no coordination delay, no traffic queue and perfect decoding. An isolated page requires an uninterrupted **20 s** of common visibility. It can start at any instant. This is an illustrative reservation, not a measured Matrix message time. A single standard 5.12 s word and two equal quiet intervals would occupy 15.36 s before waiting for the next opening, identification and other overhead. A longer message or a slow profile changes the reservation. No requests compete with one another in this calculation.

For every one of the 259,200 integer request seconds in the 72 h, find the earliest feasible start in an intersection of the two elevation masks. Include the 20 s in the deadline test. Look ahead a further 36 h to avoid censoring the final requests. The wait column excludes those 20 s. Window counts and cumulative minutes are clipped to the original interval.

| Minimum at both sites | Windows | Shared min | Longest start wait | Complete by 1 min | 15 min | 1 h | 6 h | 12 h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 0° | 19 | 308.0 | 8.68 h | 7.28% | 13.44% | 34.21% | 86.54% | 100% |
| 10° | 12 | 147.7 | 12.35 h | 3.51% | 7.40% | 20.88% | 68.45% | 99.51% |
| 25° | 7 | 51.9 | 12.49 h | 1.25% | 3.52% | 11.72% | 54.66% | 98.02% |
| 45° | 3 | 13.3 | 58.62 h | 0.33% | 1.30% | 4.43% | 25.26% | 48.82% |

The deadline arithmetic can also be checked in reverse. For a common interval $[a,b]$ at least 20 s long, the integer request seconds that can finish within $T$ seconds, $T\ge20$, lie in $[\lceil a+20-T\rceil,\lfloor b-20\rfloor]$. Take the union and clip to the request grid. As a cross-check, bracketing each site's crossings separately at 20 s, intersecting the resulting intervals, and counting this union reproduced all 20 displayed percentages. This checks window intersection and counting with the same propagator.

These are finite-grid fractions under an explicit arrival distribution, **not** confidence intervals, a measured availability record, or upper bounds for different locations, orbits, masks or traffic policies. The 45° case includes a long gap extending beyond the 72 h window. A lower mask admits more opportunities, often with worse link margins. A higher mask can select precisely the null of a vertical antenna. Terrain, operating schedules, eclipses, operator rules, quiet-slot reception, endpoint sleep and outages normally reduce the fraction. To compare fleets, merge actual usable time intervals before running the same request clock. Counting satellite passes independently will double-count overlap.

## Reproduce and challenge the calculation

The archived TLE numbers are included in the small script so the comparison needs no live catalog, location service or credential. The calculation uses Python 3.13 with the compiled [sgp4 2.25 distribution](https://pypi.org/project/sgp4/2.25/) and its bundled implementation of [Vallado et al., AIAA 2006-6753, revision 3](https://celestrak.org/publications/AIAA/2006-6753/AIAA-2006-6753-Rev3.pdf). It is a research comparison with a pinned external propagator, separate from the stand-alone [standard-library calculations](calculations/limits.py). It supplies no application runtime or modem DSP. From this directory, with that package available to the interpreter, run

```sh
python3 -B calculations/historical_geometry.py
python3 -B calculations/pass_figure.py > calculations/pass.svg
python3 -I -B calculations/limits.py
```

* WGS-72 constants for SGP4, WGS-84 ellipsoid for sites. Rotate site into the TEME approximation using the package GMST function, include rotational velocity, set UT1 equal to UTC and neglect polar motion. The two reported heights above sea level were used as approximate ellipsoid heights. No terrain, refraction or light-time correction is used for mask crossings. Full Earth-orientation and station datum control are needed for precise residuals.
* Check the five pairs' lengths, IDs and checksums, SGP4 return codes, the two published geometric comparisons, and consistency of range derivative with velocity to 1 m/s on the highlighted pass. The derivative check is a loose unit and frame check. It is insufficient for a sub-hertz accuracy claim. The 10 s and 5 s bracketing grids agree on window count and boundaries within 1 ms after bisection for the RS-44 examples. Neither proves every possible grazing interval is found.
* Frequencies are simultaneous first order except the separate finite-delay comparison. For that, iterate from receive time to satellite event and emission time, using four fixed-point steps on each leg. The analytic coordinate-time ratios are in the [signal model](signal-model.md). Rates are centered one-second differences. Numerical digits identify this run, not measurement precision. Reproducibility checks are designed to catch sign, unit, date and large convention mistakes. They cannot detect a shared bias in both element sets.
* For independent work, compare a second propagator using published verification vectors, a validated TEME transformation with actual Earth orientation, an independent orbit or calibrated beacon, and actual forecast issue times. Their absence here limits the inference to geometry and internal consistency.
