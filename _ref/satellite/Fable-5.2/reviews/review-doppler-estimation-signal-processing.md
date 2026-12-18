# Review: Doppler estimation and signal processing for weak narrowband signals under large, time-varying Doppler

17 December 2026 · Scope: estimation limits for frequency and frequency rate, search and acquisition structures, long coherent integration under dynamics, non-coherent M-FSK under residual offset and drift, and the parameterisation of the residual left by an orbit-based prediction, for LEO-scale dynamics. · Method: 25 web searches (six more were refused when the search budget shared with the other reviews ran out, so several sub-topics are thin; see "What this review could not establish"), record look-ups on the NASA report server, about 45 documents fetched and about 32 read in the relevant part from locally extracted text. Every DOI and arXiv identifier below was confirmed against its Crossref or arXiv record on 17 December 2026. One standard-library script reproduces every number marked `[derived]` with "script": [`scripts/review-doppler-estimation-signal-processing-bounds.py`](scripts/review-doppler-estimation-signal-processing-bounds.py) and its [output](scripts/review-doppler-estimation-signal-processing-bounds.out.txt). Those values are theoretical.

Source keys such as (Satorius 2003) point to the entries under [Sources](#sources).

## Summary

1. **The closest documented precedent is the Mars entry, descent and landing "semaphore" link.** It sent one of 256 tones for 10 s, at a minimum expected total-power ratio of 22 dB-Hz before lander separation and less on the bridle, under an unknown Doppler rate of up to 700 to 1200 Hz/s and a second derivative of −25 to +40 Hz/s² at 8.4 GHz `[documentation]` (Satorius 2003). Its receiver removed a grid of hypothesised rates, took short FFTs, averaged their powers over 1 s, and picked the peak. Ground tests put the carrier-tracking limit near 19.5 dB-Hz total power (about 16 dB-Hz in the carrier) with 1.1 to 1.5 dB implementation loss `[measured, ground test facility, simulated dynamics]`. All entry and descent tones were received in real time at both 2004 landings `[measured, two flights]` (Taylor 2005). That link needed a residual carrier for tracking; the modem studied here has none.
2. **The search threshold, not the Cramér–Rao bound, is what limits a weak-signal receiver.** Picking the largest of 10⁴ to 10⁸ independent cells needs 13.6 to 15.6 dB of energy-to-noise-density ratio in one coherent cell for a 1 % chance that noise wins `[derived, script table B1]`. The script reproduces two numbers printed in the JPL report (7 % missed acquisitions; 99 % tone detection). The threshold rises by only about 0.5 dB per tenfold increase in cells.
3. **Grid spacing for a coherent window of length T.** A frequency step of 0.52/T and a rate step of 4.1/T² keep the worst-case loss at 1 dB each; the loss from a rate error is about 0.24·(δr·T²)² dB while small `[derived, script table C2]`. A rate error only starts to cost when the frequency sweeps more than about one bin across the window.
4. **Residual frequency uncertainty is paid for in non-coherent combining loss.** The Mars tone detector used 10 Hz bins over a 10 s tone because the carrier estimate was only good to 5 to 10 Hz. That is 200 non-coherently summed cells and about 7 dB more energy than one coherent cell would need `[derived from the report's parameters, script table B2]`.
5. **Fast chirp transforms trade threshold for speed.** Published simulations put the threshold of the cubic phase function near −2 to +2 dB per sample at 129 to 257 samples, and of the high-order ambiguity function near 6 dB `[modelled]` (Wang 2010, Wang 2008). In integrated terms that is roughly 8 dB (cubic phase function) to 13 dB (ambiguity function) worse than an exhaustive dechirp-and-FFT search `[review inference]`. The radar Radon–Fourier transform is that exhaustive search under another name. The keystone transform solves a problem (envelope migration) that is small for this modem.
6. **Non-coherent M-FSK tolerates an offset of about 0.2 of the symbol rate for under 1 dB.** With tones spaced at the symbol rate, an offset of 0.3/T costs 2.2 to 2.9 dB and 0.4/T costs 7.6 to 8.3 dB. With tones spaced at twice the symbol rate, 0.4/T costs 2.6 to 2.8 dB `[derived, script table D; model of Hinedi 1995]`. A sweep of one symbol-rate bin inside a symbol costs 0.24 to 0.40 dB; four bins cost 4.7 to 14 dB.
7. **Amateur weak-signal practice assumes near-stationary frequency.** The WSPR decoder searches a linear drift of ±4 Hz across a 110.6 s transmission in 1 Hz steps `[documentation, source code]`. Q65 compensates a linear drift of up to symbol rate × "Max Drift" per transmission, for example 267 Hz in a 15 s submode `[documentation]`. FST4 requires drift and Doppler below one tone spacing over the whole sequence `[documentation]`. None of these was designed for LEO rates.
8. **LEO IoT systems either tolerate Doppler by bandwidth or remove it by prediction.** LoRa is stated to tolerate a static offset of ±25 % of bandwidth and a frequency change over the packet of one third of a bin (16 times that with low-data-rate optimisation) `[documentation, second-hand]` (Asad Ullah 2024). NB-IoT over satellite pre-compensates Doppler and delay from GNSS position and broadcast ephemeris `[documentation]` (Liberg 2020). LR-FHSS receiver designs assume up to 400 Hz/s `[modelled]` (Jung 2024).
9. **The dominant residual after an orbit prediction is one number.** Satellite laser ranging distributes a per-satellite "time bias" for each prediction set `[documentation]` (Wood & Gurtner). LEO navigation work reports that two-line-element error lies mostly along the track `[modelled; one-satellite experiment]` (Khairallah & Kassas 2024). For a 500 km overhead pass at 435.5 MHz one-way, each kilometre of along-track error leaves a residual of about 20 Hz at closest approach, and that residual changes by up to 3.3 Hz inside a 13 s word `[derived, script table E2]`.
10. **Time-scale Doppler is small but not nil.** The delay changes by up to 24 µs per second one-way (Liberg 2020 `[documentation]`; script table E5 `[derived]`). Over a 13 s word that is 0.2 % of a 160 ms tone. Across a whole pass the delay swings by 6 to 10 ms one-way, which is comparable to a 16 ms tone and is predictable from the same orbit data `[derived]`.

## 1. The dynamics in question

The numbers below fix the scale for the rest of the review. They come from a circular orbit over a spherical, non-rotating Earth, for one leg of the path, and are theoretical `[derived, script table E1]`. Earth rotation changes them by a few per cent. A linear transponder carries the uplink Doppler onto the downlink, with its sign reversed if the transponder inverts. When both legs see the same geometry, the two-leg figures for a 435/145 MHz pair are therefore about 1.34 times the 435.5 MHz column for a non-inverting transponder and about 0.66 times for an inverting one `[derived: (435.5 ± 145.9) / 435.5]`.

| Case (one-way, 435.5 MHz) | Peak Doppler | Peak rate | Peak second derivative | Delay swing, horizon to closest approach |
|---|---|---|---|---|
| Moderate: 800 km, 30° maximum elevation | 8.95 kHz | 50.7 Hz/s | 0.22 Hz/s² | 6.3 ms |
| Severe: 500 km, overhead | 10.26 kHz | 156 Hz/s | 1.97 Hz/s² | 6.9 ms |
| Worst tabulated: 400 km, overhead | 10.49 kHz | 201 Hz/s | 3.22 Hz/s² | 6.3 ms |
| Low pass: 500 km, 10° maximum elevation | 7.81 kHz | 44.7 Hz/s | 0.17 Hz/s² | 2.9 ms |

At 145.9 MHz the same passes give one third of these values `[derived]`. Published values agree: 144 Hz/s at 436.7 MHz and 560 km `[modelled]` (Asad Ullah 2024), and −101 Hz/s at 30° to −594 Hz/s at 90° elevation at 2 GHz `[modelled]` (Chougrani 2021).

In fractional terms the 500 km overhead pass reaches 359 parts per billion per second, against 83 to 143 parts per billion per second for the Mars rover entry (700 to 1200 Hz/s at 8.4 GHz) `[derived from Satorius 2003]`. The line-of-sight acceleration of a LEO pass is larger; the Mars link was harder because the rate was unknown, not because it was larger.

## 2. Estimation bounds and thresholds

### 2.1 Cramér–Rao bounds

The standard model is a constant-amplitude complex tone with polynomial phase in white Gaussian noise. Rife & Boorstyn (1974) gave the bounds and maximum-likelihood estimator for a single tone `[abstract only]`. Peleg & Porat (1991) gave the bounds for any polynomial order, with an approximation that avoids inverting an ill-conditioned matrix `[abstract only]`. Ristic & Boashash (1998) commented that the expressions depend on where the time origin is placed and that centring the observation is the best choice `[second-hand, search summary of the abstract]`. Djurić & Kay (1990) and Abatzoglou (1986) treat chirp estimation `[abstract only]`. The appendix of JPL Publication 88-21 derives the frequency and frequency-rate bounds in full and was read (Vilnrotter 1988) `[documentation]`.

For an observation of length T centred on t = 0, with E/N0 = (C/N0)·T, the bounds are `[derived, script section A; closed forms agree with the cited model]`:

- frequency at mid-interval: σ_f ≥ 0.390 / (T·√(E/N0)), with or without an unknown rate;
- frequency rate: σ_r ≥ 3.02 / (T²·√(E/N0));
- second derivative ("jerk"): σ_j ≥ 35.7 / (T³·√(E/N0));
- if the jerk is also unknown, the mid-interval frequency bound grows 2.5 times to 0.975 / (T·√(E/N0)).

| C/N0 | T | E/N0 | σ_f | σ_r | Attainable? |
|---|---|---|---|---|---|
| 14 dB-Hz | 1 s | 14 dB | 0.078 Hz | 0.60 Hz/s | no, at or below threshold |
| 14 dB-Hz | 5 s | 21 dB | 7.0 mHz | 11 mHz/s | above threshold if the search is affordable |
| 14 dB-Hz | 13 s | 25 dB | 1.7 mHz | 1.0 mHz/s | as above |
| 20 dB-Hz | 1 s | 20 dB | 39 mHz | 0.30 Hz/s | yes |
| 20 dB-Hz | 5 s | 27 dB | 3.5 mHz | 5.4 mHz/s | yes |
| 30 dB-Hz | 0.16 s | 22 dB | 0.19 Hz | 9.3 Hz/s | yes |

`[derived, script table A1]`. These bounds assume a known, unmodulated, phase-continuous signal. A data-bearing M-FSK signal with unknown tones does not offer them directly.

### 2.2 Thresholds

Below a critical signal-to-noise ratio the estimator picks a noise peak ("outlier") and the error leaves the bound abruptly. JPL Publication 88-21 describes the mechanism and shows that the outlier probability depends only on the energy ratio and on the number of independent cells searched, so a smaller search volume lowers the threshold `[documentation]` (Vilnrotter 1988).

The script computes the probability that the largest of N noise-only cells exceeds the signal cell `[derived, script table B1]`:

| Independent cells N | E/N0 for 10 % | for 1 % | for 0.1 % |
|---|---|---|---|
| 256 | 10.5 dB | 12.4 dB | 13.5 dB |
| 10⁴ | 12.0 dB | 13.6 dB | 14.6 dB |
| 10⁶ | 13.4 dB | 14.7 dB | 15.6 dB |
| 10⁸ | 14.4 dB | 15.6 dB | 16.3 dB |

Published results are consistent with this table:

- The approximate maximum-likelihood estimator of JPL Publication 88-21 used 100 ms observations and lost lock 10 % of the time at 23 dB-Hz, that is at E/N0 = 13 dB, while tracking 100 g/s jerk pulses at 1.575 GHz `[modelled]`. The same study put an extended Kalman filter at about 24 dB-Hz, a cross-product frequency loop at 24.5 dB-Hz, and a digital phase-locked loop at about 26 dB-Hz `[modelled]`.
- The Mars rover analysis gives about 7 % missed carrier acquisitions at a carrier C/N0 of 15.5 dB-Hz with ten 0.1 s FFTs averaged over 1 s and 570,000 cells `[modelled]` (Satorius 2003). The script gives 7.3 % for the same inputs `[derived]`.
- Abatzoglou's joint frequency and rate estimator is reported close to the bound above about 15 dB `[abstract only; the abstract does not say whether this is per-sample or integrated signal-to-noise ratio]`.

Splitting the same energy over K non-coherently summed cells raises the requirement: 2.1 dB at K = 10, 4.3 dB at K = 50, and 6.7 dB at K = 200, for 10⁴ cells and 1 % `[derived, script table B2]`.

### 2.3 Cost of the maximum-likelihood search

For a tone with unknown frequency and rate, the maximum-likelihood estimate is the peak of the Fourier transform of the data after multiplication by each hypothesised chirp. The JPL reports state this directly and implement it with FFTs (Vilnrotter 1988; Satorius 2003) `[documentation]`. Abatzoglou (1986) uses a coarse grid followed by Newton iterations, with the grid cells sized by the convergence region `[abstract only]`.

Grid spacing follows from the mismatch loss of a rectangular window `[derived, script tables C1 to C3]`:

| Worst-case loss per dimension | Frequency step × T | Rate step × T² |
|---|---|---|
| 0.1 dB | 0.17 | 1.3 |
| 0.5 dB | 0.37 | 2.9 |
| 1 dB | 0.52 | 4.1 |
| 3 dB | 0.88 | 6.9 |

A jerk mismatch δj costs under 0.4 dB up to δj·T³ = 6 when the frequency is held fixed and under 0.1 dB when the frequency is allowed to re-centre `[derived]`. A jerk error therefore shows up mainly as a frequency bias. JPL Publication 88-21 reports the same behaviour: acceleration errors lower the peak; jerk errors shift it `[documentation]`.

A blind search over ±3 kHz and ±300 Hz/s at 1 dB spacing has these sizes `[derived, script table C3]`:

| Coherent window T | Frequency step | Rate step | Cells | E/N0 for 1 % outliers |
|---|---|---|---|---|
| 0.16 s | 3.3 Hz | 159 Hz/s | 7.3 × 10³ | 13.5 dB |
| 1 s | 0.52 Hz | 4.1 Hz/s | 1.7 × 10⁶ | 14.8 dB |
| 5 s | 0.10 Hz | 0.16 Hz/s | 2.1 × 10⁸ | 15.7 dB |
| 13 s | 0.040 Hz | 0.024 Hz/s | 3.7 × 10⁹ | 16.1 dB |

The cell count grows as T³. The threshold grows slowly. The grid loss of up to 2 dB adds to the last column.

### 2.4 What this means at 14 to 20 dB-Hz

A receiver that must find frequency and rate anew every second needs roughly 15 dB-Hz or more before implementation loss `[derived, script table C3]`. The Mars work put tracking at about 16 dB-Hz in the carrier (ground tests) and 99 % acquisition at about 17.5 dB-Hz in the carrier (analysis) `[derived from Satorius 2003: 19.5 dB-Hz total power at a 48° modulation index and 20.5 dB-Hz at 45°]`. A receiver whose unknowns stay constant for many seconds can integrate longer and work at lower C/N0, at a computing cost that grows steeply with window length `[review inference]`.

## 3. Fast transforms and radar long-time integration

### 3.1 Chirp transforms

The discrete chirp-Fourier transform matches frequency and chirp rate jointly on a discrete grid; for prime length N a quadratic chirp gives a main lobe of √N and side lobes of 1 `[abstract only]` (Xia 2000). The fractional Fourier transform and the Radon–Wigner or Hough transform concentrate a linear chirp in a similar way; no source on them was opened for this review, so no performance figure is given here.

### 3.2 Product-type estimators

The cubic phase function (O'Shea 2004) and the high-order ambiguity function or discrete polynomial-phase transform (Peleg & Friedlander 1995) reduce the multi-dimensional search to one-dimensional searches by multiplying shifted copies of the signal `[abstract only]`. The multiplication raises the threshold:

- For a quadratic-FM signal the cubic phase function is reported to have a threshold of −2 dB per sample at 257 samples `[second-hand: Wang 2008 citing O'Shea]`.
- In one simulation at 129 samples the second-order phase function met the bound above about 1 dB and broke down near 2 dB, while the fourth-order function and the high-order ambiguity function broke down near 6 dB `[modelled]` (Wang 2010).

Converted to integrated signal-to-noise ratio these are 22 to 23 dB for the cubic phase function and 27 dB for the ambiguity function. An exhaustive search over N² cells of the same data needs about 14 dB for 1 % outliers `[derived, script table B1]`. The gap is of the order of 8 dB and 13 dB `[review inference; the threshold definitions in the two cases are not identical]`. At 14 to 20 dB-Hz and windows of a few seconds the integrated ratio is 15 to 30 dB, so the product-type estimators are at or below their threshold over much of the range of interest.

### 3.3 Radar long-time coherent integration

Radar faces two migrations during a long dwell: the echo envelope moves across range cells, and the Doppler frequency moves across Doppler cells (Zheng 2021) `[documentation]`.

- **Keystone transform** (Perry 1999 `[abstract only]`): rescales the pulse-to-pulse time axis separately for each signal frequency, which removes linear range migration for all velocities at once. It can suffer from velocity ambiguity effects and Doppler-spectrum coupling `[documentation]` (Zheng 2021).
- **Radon–Fourier transform** (Xu 2011 `[abstract only]`) and its generalised form: a joint search over motion parameters with coherent summation along each hypothesised trajectory. Zheng 2021 classes it with maximum-likelihood estimation: statistically optimal and computationally expensive `[documentation]`.
- **Incoherent methods** such as the Hough transform: simpler, with a poorer signal-to-noise improvement and a threshold `[documentation]` (Zheng 2021).
- **Dual-scale search** (Li 2024): envelope migration and phase migration need different grid steps; using one grid for both is redundant, so a coarse grid handles the envelope and a fine grid the phase `[modelled]`.

What maps onto this modem `[review inference from the derived values in section 8]`:

- The radar range cell corresponds to the tone slot. Its migration is the delay slip, at most 24 µs/s one-way. Over a 13 s word that is 0.2 % of a 160 ms tone and 2 % of a 16 ms tone. Envelope migration within a word is negligible; across a pass it is not, but it is deterministic.
- The keystone rescaling corrects the fact that each frequency component has a Doppler proportional to its own frequency. For audio tones 2.5 kHz apart that difference is 0.06 Hz. It matters only for coherent combining across widely spaced tones over several seconds.
- Doppler-frequency migration is the binding effect. The radar answer to it is the hypothesis search with coherent summation along the trajectory, which is the structure the brief describes (a transform across gathered tone values).
- The dual-scale observation carries over: timing hypotheses can be spaced at a fraction of a tone, while frequency and drift hypotheses are spaced at a fraction of the reciprocal of the combining window.

### 3.4 Incoherent alignment along drift lines

Two opened sources sum power along hypothesised drift lines after the FFT instead of dechirping before it.

- Lanyi & Kahn (1997) analysed a detector for a very weak beacon tone: 1 s FFTs, 1000 of them averaged, with the spectra shifted along 100 hypothesised linear drift rates within ±0.05 Hz/s so that the accumulated error stays within half a bin `[documentation]`. They hold the drift inside one FFT to a quarter of a bin and estimate 0.45 dB of drift-related loss. Theory gave −5 dB-Hz for one tone in 1000 s; a test with a spare flight oscillator showed 1 dB loss against theory over 50 s; the stated requirement after all allowances was −1 dB-Hz `[modelled, with one ground test]`. They note that dechirping before the FFT removes the modelled drift exactly but requires a new set of FFTs for every hypothesis.
- The WSPR decoder sums synchronisation-symbol power along linear drift lines (section 6.4).

## 4. High-dynamics precedent in deep space and navigation

### 4.1 High-dynamic GPS

A JPL hardware demonstration estimated code delay and Doppler by maximum likelihood over short intervals and tracked 50 g with 40 g/s jerk at 1.2 m rms pseudorange error at 31 dB-Hz, with loss of lock at 28 dB-Hz `[measured, laboratory demonstration with simulated signals]` (Hurd 1985). The follow-on comparison (Vilnrotter 1988; journal version Vilnrotter 1989 `[abstract only]`) removed the data and compared four estimators on a common trajectory of 100 g/s jerk pulses lasting 0.5 s with ±25 g acceleration. Its maximum-likelihood estimator used 50 samples at 2 ms, a 13-point acceleration grid in 2.5 g steps (about 129 Hz/s at L1 `[derived]`), and ignored jerk, because a jerk error of 100 g/s (about 5000 Hz/s²) only slightly reduced and shifted the peak over 100 ms `[modelled]`. Thresholds are in section 2.2. Kumar (1988) reports a related multistage scheme working at 23 to 24 dB-Hz with 50 to 100 g acceleration `[modelled]`.

Two lessons recur in these reports `[documentation]`: the observation interval is limited by the highest derivative that is not modelled, and the threshold falls when the search volume is kept small.

### 4.2 Mars Pathfinder, 1997

Pathfinder signalled events by switching between two subcarrier frequencies and, after landing, by keying the carrier (Wood 1997) `[documentation]`. The total-power ratio fell at times well below 16 dB-Hz, which was the estimated limit for real-time visibility, and the received frequency rose by more than 200 kHz in five minutes `[measured, one flight]`. The recorder's tone channels were steered by a frequency model integrated every millisecond, so any detected frequency was the residual between observation and prediction `[documentation]`. This is an open-loop prediction with a residual search in a flight system.

### 4.3 Mars Exploration Rovers, 2003 to 2004

**Signal.** One of 256 subcarrier frequencies, held for 10 s (20 s considered for the bridle phase), phase-modulated onto an 8.4 GHz carrier with a modulation index near 48°, which puts about equal power in the residual carrier and in the pair of first data sidebands `[documentation]` (Satorius 2003). The subcarrier offset was up to about 15 kHz.

**Conditions.** Doppler range about 90 kHz with about 50 kHz two-sided uncertainty; rate maxima of 700 to 1200 Hz/s depending on entry angle, with the uncertainty as large as the value; second derivative −25 to +40 Hz/s² during hypersonic entry; minimum expected total-power ratio 22 dB-Hz before lander separation and 5 to 30 dB-Hz while swinging on the bridle `[documentation]`.

**Why not a phase-locked loop.** A third-order loop would need about 13 Hz bandwidth and 22 dB-Hz in the carrier, 3 dB more than was available with half the power in the carrier `[modelled]`.

**Detector structure** `[documentation]`:

1. Multiply a segment of length T by each hypothesised rate (and, in tracking only, each hypothesised second derivative).
2. Split the segment into M sub-segments, FFT each, and average the squared magnitudes.
3. Take the largest cell over frequency and rate. No detection threshold is applied in acquisition, because a threshold discards more correct peaks than it saves in wasted processing.
4. In tracking, repeat on windows overlapped by 50 to 75 %, with a much smaller search centred on the previous estimate.
5. Remove the tracked carrier, fold the two sidebands, and pick the largest of the 256 tone cells over the full symbol.
6. Process recorded data non-causally: reacquire after an outage and track backwards in time.

**Nominal parameters** (their Table 1, 100 kHz sampling) `[documentation]`:

| Stage | FFT resolution | Detection interval T | Rate step, tracking / acquisition | Rate range, tracking / acquisition | Frequency range, tracking / acquisition |
|---|---|---|---|---|---|
| Cruise | 5 to 10 Hz | 2 s | 1.25 / 10 Hz/s | ±7.5 / ±100 Hz/s | ±200 Hz / ±25 kHz |
| Entry | 20 Hz | 1 s | 5 / 80 Hz/s | ±20 / ±800 Hz/s | ±200 Hz / 100 kHz |
| Parachute | 10 Hz | 1.5 s | 3.33 / 30 Hz/s | ±13.3 / ±300 Hz/s | ±200 Hz / 100 kHz |
| Bridle | 20 Hz | 1 s | 5 / 10 Hz/s | ±20 / ±100 Hz/s | ±200 Hz / ±15 kHz |
| Landed | 1 Hz | 15 s | 0.02 Hz/s | ±0.02 Hz/s | ±50 Hz / ±5 kHz |

Tone detection used 10 Hz bins over 10 s in the dynamic stages and 1 Hz bins over 10 to 30 s after landing. The tracking rate step moves the tone by a quarter of an FFT bin across the detection interval (5 Hz/s × 1 s against 20 Hz) `[derived]`, the same rule Lanyi & Kahn used.

**Performance.**

| Quantity | Value | Evidence |
|---|---|---|
| Missed acquisition, carrier 15.5 dB-Hz, 570,000 cells, no data tones | about 7 % | `[modelled]` |
| Total power for 99 % acquisition with data tones present, 5.6 × 10⁶ cells | 20.5 dB-Hz at 45°, 22.5 dB-Hz at 48° | `[modelled]` |
| Total power for 99 % tone detection, 10 s, 10 Hz bins | about 13 dB-Hz | `[modelled]` |
| Simulated tracking through peak dynamics at 19.4 dB-Hz total, T = 0.7 s, 10 Hz bins | rms frequency error about 1.5 Hz | `[modelled]` |
| Acquisition errors over 2500 one-second trials at 21.7 dB-Hz with a 20 Hz/s² profile | 4.5 % against 2.2 % predicted: about 1 dB loss, of which 0.5 to 1 dB from dynamics | `[measured, ground test facility]` |
| Tracking limit (1 % errors, extrapolated) | 19.5 dB-Hz total at 48°; 18.5 dB-Hz at 40° | `[measured, ground test facility]` |
| Tracking implementation loss | 1.1 to 1.5 dB | `[measured, ground test facility]` |
| Tone-detection implementation loss at 9 to 11 dB-Hz, low dynamics | 1.1 to 2.2 dB | `[measured, ground test facility]` |
| Advantage over a phase-locked loop | about 6 dB | `[modelled]` |
| Flight result | carrier and all entry and descent tones received in real time, both landings; a post-landing outage of over 15 min (Spirit) and about 1 min (Opportunity) | `[measured, two flights]` (Taylor 2005) |

The acquisition threshold was set largely by data tones being mistaken for the carrier, and it moved little with the number of cells: a tenfold change in cells moved the requirement by about 0.5 dB without data tones and hardly at all with them `[modelled]`. Tracking was 1 to 3 dB better than acquisition because of the smaller search `[documentation]`.

The 13 dB-Hz tone-detection figure corresponds to a symbol energy ratio of 19.5 dB in the two sidebands. One coherent cell would need 12.4 dB for the same 1 % error among 256 tones. The 7 dB difference is the cost of 200 non-coherently summed cells, which were needed because the carrier estimate left 5 to 10 Hz of uncertainty `[derived from the report's parameters, script check 2 and table B2]`.

### 4.4 Later missions

- Mars Science Laboratory reused the scheme: 256 tones, at most one every 10 s, 0.8 bit/s, with the same detection software and "parallel frequency tracking with prediction" `[documentation]` (Makovsky 2009, written before the flight). A design simulation at 18 dB-Hz with 5 Hz FFTs, a 1 s interval and a ±40 Hz/s rate search missed isolated tones at high-Doppler events `[modelled]`. The post-flight paper (Soriano 2013) was seen as an abstract only: the detector uses lock states with configurable FFTs.
- Juno used the same tone detection at orbit insertion, with a predicted 12 to 15 dB-Hz `[abstract only]` (Soriano 2012); the Juno telecom summary confirms tones through a low-gain antenna to a 70 m station during main-engine burns `[documentation]` (Mukai 2012).
- Mars 2020 again sent M-FSK tones direct to Earth at X-band `[abstract only]` (Gladden 2022).

### 4.5 What transfers to a LEO M-FSK link, and what does not

Transfers `[review inference]`:

- the structure (hypothesise dynamics, transform, pick the peak, track with a reduced search, process recorded data in both time directions);
- the grid rule (a quarter to a half of a bin of walk across the combining interval);
- the observation that hypothesis count moves the threshold by tenths of a decibel per decade;
- the size of implementation losses (1 to 2 dB) to expect beyond theory.

Does not transfer without qualification:

- The Mars link tracked a residual carrier carrying about half the power. The modem has one tone at a time and no carrier. Its synchronisation energy must come from known tones or from the data tones themselves.
- The Mars detector worked at 8.4 GHz with 10 to 20 Hz bins and 10 s tones at 13 to 22 dB-Hz. The modem's tones are 16 to 160 ms with 6.25 to 62.5 Hz spacing. The per-tone energy is 18 to 28 dB lower at the same C/N0 `[derived: 10·log10(10 s / 0.16 s) = 18 dB; 10·log10(10 s / 0.016 s) = 28 dB]`.
- The Mars dynamics were unknown. LEO dynamics are mostly known, which changes the problem from tracking to fitting a small residual (section 7).

## 5. LEO narrowband IoT literature

**NB-IoT over non-terrestrial networks.** For a 600 km orbit and a 10° elevation limit the Doppler reaches 24 ppm and the delay changes at up to 24 µs/s; the round-trip time is 8 to 25.8 ms for a bent-pipe satellite `[documentation]` (Liberg 2020). The approach adopted in standardisation is that a device with GNSS computes and pre-compensates delay and Doppler from its own position and the satellite ephemeris before it transmits `[documentation]`. Chougrani (2021) studies the case without that capability: ±41 kHz and −101 to −594 Hz/s at 2 GHz, a residual of ±1.3 to ±3.9 ppm after pre-compensation to the beam centre, and a receiver that estimates the Doppler rate of each user `[modelled]`. Kodheli (2021) schedules users so that the differential Doppler among them stays within what the waveform supports `[modelled]`. Papers by Conti et al. and Cioni et al. were not opened.

**LoRa.** Asad Ullah (2024) collects the vendor rules and the flight evidence `[documentation, second-hand for the vendor rules]`:

- static tolerance ±25 % of the bandwidth without sensitivity loss;
- the carrier may change over the packet by at most B / (3 × 2^SF), or 16 times that with low-data-rate optimisation; the authors note that the vendor gives no derivation;
- for SF12 at 125 kHz the bin is 30.5 Hz, so the limits are 10.2 Hz and 163 Hz `[derived]`;
- at 436.7 MHz and 560 km the peak rate is 144 Hz/s, so a 548 ms SF7 packet moves by 79 Hz, far inside the limit `[modelled]`; a 2.63 s SF12 packet (125 kHz, 55 bytes) can move by up to 378 Hz `[derived: 144 Hz/s × 2.63 s]`, above the 163 Hz limit;
- in the paper's model at 436.7 MHz, SF7 and SF10 with optimisation succeed at all elevations at 62.5 and 125 kHz, SF12 fails above roughly 45 to 50° at 125 kHz and above roughly 25° at 62.5 kHz (the text and the summary table of the paper differ by a few degrees), and at 31.25 kHz the static offset blocks reception below 40° `[modelled]`;
- an SF10 packet of 59 bytes without the optimisation loses packets at 47° elevation and above `[modelled]`.

A first laboratory and outdoor study reported very high immunity above 550 km and loss of the link at SF12 in lower orbits `[abstract only]` (Doroshkin 2019). A flight test on one 560 km CubeSat confirmed immunity for SF ≤ 11 and bandwidths above 31.25 kHz `[measured, one satellite; second-hand through Asad Ullah 2024 and the abstract]` (Zadorozhny 2022). Farhat (2025) compares four estimate-and-compensate schemes for LoRa frames: offset only, offset plus linear rate, and each refined at a midamble `[modelled]`. The static problem dominates at low elevation and the rate problem at high elevation `[modelled]` (Asad Ullah 2024).

**LR-FHSS.** The physical layer hops a 488 Hz-wide signal. Receiver designs for direct-to-satellite use are specified for a carrier offset up to 5/6 of the symbol rate, a Doppler rate up to 400 Hz/s and a sampling offset of 80 ppm `[modelled]` (Jung 2024). One simulation shows about 1.5 dB of header-detection loss as the rate goes from 0 to 400 Hz/s for one search setting `[modelled]` (Jung 2023). The overview by Boquet et al. was not opened.

**Ultra-narrowband, Argos and Kinéis.** The papers by Anteur et al. and any description of how the Argos or Kinéis satellite receiver acquires across the Doppler range were not reached before the search budget ran out. Nothing is asserted about them here.

**Reading across** `[review inference]`: every system above with symbols or packets long enough for the rate to matter either predicts and removes the Doppler at the terminal, or widens the bin. The LoRa one-third-of-a-bin rule for an untracked packet is close to the offset at which non-coherent M-FSK starts to lose more than about 3 dB (section 6.2).

## 6. Non-coherent M-FSK under frequency error and drift

### 6.1 The analytical result

Hinedi, Simon & Raphaeli derive exact symbol and bit error probabilities for non-coherent orthogonal M-FSK with a frequency error, a timing error, and both (Hinedi 1995; the preprint read is dated 1993 in the NASA record) `[documentation]`. With ρ the frequency error times the symbol time:

- the matched detector's signal power falls by sinc²(ρ);
- a detector k tone spacings away picks up sinc²(k + ρ) of the signal, so the other detectors become Rician and orthogonality is lost;
- errors are no longer equally likely, so the bit error rate depends on the tone-to-bit mapping, and a Gray mapping is appropriate;
- at a given fractional offset the link is more sensitive to timing error than to frequency error;
- combined timing and frequency errors cost more than the sum of the separate losses;
- timing error hurts discontinuous-phase M-FSK much more than continuous-phase M-FSK.

The paper's numerical curves are figures that were not recoverable from the text, so the numbers below are recomputed from its equations.

### 6.2 Recomputed loss tables

Assumptions: rectangular matched filters, perfect timing, an interior tone with both neighbours in use, uncoded hard symbol decisions, a target symbol error rate of 10⁻² `[derived, script table D]`. The drift rows extend the same detector to a symbol whose frequency sweeps linearly; that extension is this review's, not the paper's.

Degradation in decibels for an offset ρ (fraction of the symbol rate):

| ρ | Own-cell loss | M = 16, spacing 1/T | M = 64, spacing 1/T | M = 16, spacing 2/T | M = 64, spacing 2/T |
|---|---|---|---|---|---|
| 0.1 | 0.14 | 0.22 | 0.17 | 0.16 | 0.15 |
| 0.2 | 0.58 | 0.96 | 0.72 | 0.65 | 0.60 |
| 0.25 | 0.91 | 1.67 | 1.26 | 1.03 | 0.95 |
| 0.3 | 1.33 | 2.88 | 2.24 | 1.51 | 1.39 |
| 0.4 | 2.42 | 8.33 | 7.58 | 2.80 | 2.57 |
| 0.5 | 3.92 | error floor | error floor | 4.68 | 4.27 |

Degradation for a linear sweep of β symbol-rate bins inside one symbol (no mean offset):

| β | Own-cell loss | M = 16, spacing 1/T | M = 64, spacing 1/T | M = 16, spacing 2/T | M = 64, spacing 2/T |
|---|---|---|---|---|---|
| 0.5 | 0.06 | 0.09 | 0.07 | 0.06 | 0.06 |
| 1 | 0.24 | 0.40 | 0.29 | 0.25 | 0.24 |
| 2 | 0.97 | 2.02 | 1.51 | 1.02 | 0.98 |
| 3 | 2.22 | 6.05 | 5.30 | 2.47 | 2.31 |
| 4 | 4.04 | 14.29 | 13.53 | 5.28 | 4.71 |

Spacing the tones at twice the symbol rate removes most of the leakage penalty; what remains is close to the own-cell loss. Coding and soft decisions change the absolute requirement but the own-cell loss applies regardless `[review inference]`.

Applied to an uncompensated 500 km overhead pass at 435.5 MHz one-way (156 Hz/s) `[derived]`:

| Tone length | Tone spacing | Sweep inside one tone β | Effect |
|---|---|---|---|
| 160 ms | 6.25 Hz | 4.0 | 14 dB at spacing 1/T |
| 64 ms | 15.625 Hz | 0.64 | about 0.15 dB |
| 16 ms | 62.5 Hz | 0.04 | negligible in the tone, but the signal crosses 32 tone spacings in 13 s |

After a prediction that is wrong by 1 s along the track the residual rate is at most 2 Hz/s (section 7.3), so β is 0.05 for a 160 ms tone and the in-tone sweep is negligible `[derived]`. The remaining issue is the slow walk of the residual across tone cells during a word.

### 6.3 Low-rate MFSK for planetary probes

Chadwick & Springett (1970) designed a low-rate MFSK system on the argument that coherent links become inefficient below roughly 5 bit/s; the paper treats time and frequency synchronisation and reports laboratory tests `[abstract only]`. The full text was not obtained, so its handling of frequency uncertainty cannot be reported. Hinedi 1995 cites an earlier JPL note by Chadwick on time synchronisation in an MFSK receiver `[second-hand]`.

### 6.4 The WSJT family

| Mode | Documented treatment of drift or spread | Evidence |
|---|---|---|
| WSPR | Decoder passes 1 and 2 search a linear drift of −4 to +4 Hz in 1 Hz steps, defined as ±drift/2 across the 162 symbols and zero at the centre, together with ±2 frequency bins and a time search of about ±5.4 s. Pass 3 sets the drift search to zero to reduce frequency-estimate variance. | `[documentation, source code mirror fetched 17 December 2026]` |
| WSPR, derived | 4 Hz over 110.6 s is 0.036 Hz/s, or 2.7 tone spacings of 1.465 Hz across the transmission. | `[derived]` |
| Q65 | A "Max Drift" control enables compensation of linear drift up to symbol rate × Max Drift per transmission: 25 Hz for Q65-60 at Max Drift 15; 267 Hz for Q65-15 at Max Drift 40, intended for 10 GHz aircraft scatter. The guide advises leaving it at 0 unless needed. | `[documentation]` (WSJT-X 2.5.0 quick start) |
| Q65, derived | 267 Hz across a 12.75 s Q65-15 transmission is about 21 Hz/s. | `[derived]` |
| Q65 | Decoding is described as effective at Doppler spreads up to ten times the tone spacing. | `[documentation]` (Q65 quick start, April 2021) |
| FST4, FST4W | Oscillator drift and path Doppler must stay below the tone spacing over the full sequence; FST4-1800 needs better than 0.089 Hz over 1800 s. Decoding needs Doppler spread below the tone spacing; sensitivity is best below one eighth of it. | `[documentation]` (FST4 quick start; WSJT-X 2.7.0 guide) |
| JT4, JT9, JT65 | Wider-spacing submodes are provided for Doppler spread. Decoded lines can report a drift value. The guide does not state a drift search range. | `[documentation]` |
| Moon-bounce operation | The program steers the radio by computer control using computed Doppler, in 1 Hz steps where the radio allows; if the radio cannot retune while transmitting, one correction computed for the middle of the transmission is applied. | `[documentation]` |

An operator's explanation of the Q65 control gives its range as up to 50 `[operator report]` (Atkins). The largest documented drift compensation in this family, about 21 Hz/s, is an order of magnitude below a LEO pass at 435 MHz and comparable to a high pass at 145 MHz `[review inference]`.

## 7. Parameterising the residual after an orbit-based prediction

### 7.1 The model

If the prediction places the satellite on the right path at the wrong time by δt, the one-way residual is

residual(t) = f_D(t + δt) − f_D(t) + f₀ ≈ δt × (Doppler rate at t + δt/2) + f₀,

where f₀ collects constant oscillator and transponder offsets. Cross-track and radial errors add smaller terms with a different shape. With the rate taken at the mid-point t + δt/2, the linear form is accurate to 0.004 Hz for δt = 1 s and 0.11 Hz for δt = 3 s on a 500 km overhead pass at 435.5 MHz `[derived, script table E2]`. With the rate taken at t it is off by up to δt²·f̈/2, about 1 Hz for δt = 1 s on the same pass `[derived]`.

### 7.2 What the literature uses

- **Satellite laser ranging.** Drag is essentially an along-track force, so the prediction error appears along the track and is characterised as a time bias (Wood & Gurtner) `[documentation]`. A service computed a time-bias function for every satellite and prediction set from the network's recent observations, refreshed every 15 minutes, and served the value current at the time of the request. One listing dated 20 September 2002 shows values from −1 ms to 28 ms for a geodetic satellite depending on the prediction set, 2371 ms for an old prediction of another satellite, and −115 ms of drag correction for a low satellite `[documentation, one listing]`. The same source notes that after a manoeuvre an old prediction can still be used with a large time bias once one station has observed the satellite.
- **LEO signals of opportunity.** Khairallah & Kassas (2024) track the satellite's full position and velocity state and the clock terms in an extended Kalman filter, using pseudorange, Doppler, or both `[modelled]`. They report that two-line-element error is mostly along-track; that with an along-track lead or lag the range residual changes sign near zenith while the range-rate residual keeps one sign through the pass; and that the cross-track direction is poorly observable from one receiver `[modelled]`. In one experiment an initial error of over 7.1 km and 7.3 m/s for one Orbcomm satellite fell to 699 m and 1.8 m/s after about six minutes of carrier-phase tracking; the authors call that initial error unusual and possibly due to a manoeuvre `[measured, one satellite, one pass]`. They cite typical element errors of about 1 km at epoch and 1 to 3 km at any time `[second-hand]`.
- **Doppler navigation.** Psiaki (2021) shows by analysis that eight or more Doppler measurements determine position, velocity, clock offset and clock rate, and that clock offset is observable from Doppler alone to 0.1 to 1 ms if range rate is measured to 0.01 m/s `[modelled]`. At 435 MHz that precision is 0.015 Hz `[derived]`.
- **Argos.** The operational location algorithm assimilates successive frequency measurements in a bank of Kalman filters (Lopez 2014, 2015) `[abstract only]`. Cospas-Sarsat Doppler location was not reached.
- **Amateur and space-surveillance practice.** The strf toolkit identifies satellites and determines orbits from Doppler curves in radio observations `[documentation]` (Bassa).
- **Deep-space receivers.** The Pathfinder recorder and the later detection software steer by a predicted frequency and search the residual (sections 4.2, 4.4) `[documentation]`.
- **Packet level.** LoRa work compares an offset-only model with an offset-plus-rate model and with piecewise versions (Farhat 2025) `[modelled]`.

No opened source fits exactly the two-parameter form "time bias times rate curve plus constant" to a communications signal. The laser-ranging time bias is the nearest established practice; the navigation literature estimates the full orbital state instead `[review inference]`.

### 7.3 Magnitudes

One-way, 435.5 MHz `[derived, script table E2]`:

| Along-track error | δt | Peak residual, 500 km overhead | Largest change within a 13 s word | Peak residual, 800 km at 30° |
|---|---|---|---|---|
| 0.15 km | 0.02 s | 3.1 Hz | 0.5 Hz | 1.0 Hz |
| 1 km | 0.13 s | 20 Hz | 3.3 Hz | 6.6 Hz |
| 3 km | 0.4 s | 63 Hz | 10 Hz | 20 Hz |
| 7.6 km | 1 s | 156 Hz | 25 Hz | 51 Hz |
| 23 km | 3 s | 469 Hz | 76 Hz | 152 Hz |

With 6.25 Hz tone spacing, a 1 km error moves the signal by half a tone spacing within one word near closest approach, and a 3 km error by 1.6 spacings. Away from closest approach, and on lower passes, the effect is several times smaller.

How well can δt be recovered from the signal itself? Two bounds `[derived, script tables E3 and E4]`:

- If the only measurements are one frequency estimate per 13 s word, each good to σ_w, fitted to δt × rate + f₀ on a 500 km overhead pass:

| Arc around closest approach | Words | σ_w = 0.1 Hz | σ_w = 0.5 Hz | σ_w = 2 Hz |
|---|---|---|---|---|
| 60 s | 4 | 5.6 ms | 28 ms | 112 ms |
| 120 s | 9 | 1.2 ms | 5.9 ms | 24 ms |
| 240 s | 18 | 0.5 ms | 2.6 ms | 10 ms |
| 600 s | 46 | 0.3 ms | 1.6 ms | 6.4 ms |

- δt and f₀ are almost perfectly correlated over a short arc (correlation above 0.999 for 60 s), because near closest approach the Doppler curve is nearly a straight line and a time shift looks like a constant offset. They separate only when the arc includes the curved parts of the S-shaped Doppler curve. This is the same observability condition that Doppler location systems rely on `[review inference]`.

A fully coherent bound (known carrier, phase-continuous over the arc, all else perfect) gives microsecond values and is in the script output for completeness. It is not attainable for a data-bearing M-FSK signal and assumes away the cross-track and radial terms.

### 7.4 Hypothesis counts

An illustration with stated inputs `[derived]`: 160 ms tones at 6.25 Hz spacing, a 13 s word, tolerance ±1 Hz (ρ about 0.16, under 0.7 dB), 435.5 MHz one-way, 500 km overhead.

- **Blind search per word.** Frequency ±3 kHz in 2 Hz steps is 3000. Rate ±300 Hz/s in steps of 2 Hz / 13 s = 0.15 Hz/s is 4000. Near closest approach the curve departs from a straight line by f̈·T²/8 = 1.97 × 169 / 8 = 42 Hz, so a third dimension of ±3 Hz/s² in steps of 0.095 Hz/s² adds 63. Total about 7.6 × 10⁸ per timing hypothesis.
- **Prediction plus residual.** δt within ±0.4 s; the in-word change is 25.4 Hz per second of δt, so a step of 2 / 25.4 = 0.08 s gives 11 values. f₀ within ±500 Hz in 2 Hz steps gives 501. Total about 5.5 × 10³, and the same pair of values applies to every word of the pass.

If each hypothesis is treated as one independent coherent cell, script table B1 puts the difference in threshold between these two counts at about 2.5 dB; neighbouring hypotheses of a combined word are not independent, so this is an upper estimate. The larger benefits are five orders of magnitude in computation and the persistence of the two parameters across the pass, which permits combining over many words `[review inference]`.

## 8. Time-scale Doppler

Doppler is a compression or stretching of the time axis by η = (1 + ṙ/c) / (1 − ṙ/c); treating it as a frequency shift is the narrowband approximation, stated as adequate when the ratio of centre frequency to bandwidth is large (at least about 5) and ṙ/c is small `[documentation]` (Hague & Tidwell 2021, a sonar paper). The difference between the two models is governed by the product of duration, bandwidth and velocity `[second-hand, search summary]`. A working form is that the delay slip over the signal, (ṙ/c)·T, should be small against the reciprocal of the bandwidth, i.e. B·T·(ṙ/c) ≪ 1 `[review inference; no opened source states this constant]`.

For LEO one-way `[derived, script table E5]`:

| Quantity | 400 km overhead | 800 km overhead |
|---|---|---|
| Largest ṙ/c | 2.41 × 10⁻⁵ (24.1 µs/s) | 2.21 × 10⁻⁵ (22.1 µs/s) |
| Slip over one 160 ms tone | 3.9 µs | 3.5 µs |
| Slip over a 13 s word | 313 µs (0.2 % of 160 ms; 2.0 % of 16 ms) | 287 µs |
| Slip over a 60 s hold | 1.44 ms (9 % of 16 ms) | 1.33 ms |
| Delay swing, horizon to closest approach | 6.3 ms | 8.3 ms |
| Differential Doppler across 2.5 kHz of audio | 0.060 Hz | 0.055 Hz |
| B·T·(ṙ/c) for 2.5 kHz and 13 s | 0.78 | 0.72 |
| B·T·(ṙ/c) for 100 Hz and 13 s | 0.031 | 0.029 |

The 24 µs/s figure matches the value given for NB-IoT at 600 km `[documentation]` (Liberg 2020).

Reading `[review inference]`:

- Within a word the symbol clock slip is negligible for 64 to 160 ms tones and small for 16 ms tones.
- Between the horizon and closest approach the delay changes by 6 to 10 ms one-way on an overhead pass (about 3 ms on a 10° pass), and up to about twice that through a transponder when both legs change together. That is 4 to 12 % of a 160 ms tone and 40 to 120 % of a 16 ms tone. Timing hypotheses carried across a pass need the predicted delay; the same orbit data that predicts the Doppler provides it.
- An along-track error of 1 s changes the predicted delay by at most 24 µs, so timing is far less sensitive to orbit error than frequency is.
- The differential Doppler across the audio band (0.06 Hz over 2.5 kHz) is far below any tone spacing. It becomes relevant only if tones several hundred hertz apart are combined coherently over many seconds: B·T·(ṙ/c) reaches 0.78 for 2.5 kHz and 13 s.
- With a single correction applied at one reference frequency, a tone at audio offset f_a keeps a residual of (ṙ/c)·f_a. This is the communications counterpart of what the keystone transform corrects in radar.

## Implications for the four compensation routes

These are constraints and options drawn from the literature and the derived tables. None is a recommendation, and each inherits the limits stated above.

**1. Open-loop prediction from location and orbit data.**

- Flight receivers (Pathfinder, the Mars rovers), NB-IoT over satellite, laser ranging and amateur moon-bounce software all steer by prediction and handle a residual. The route has broad precedent.
- The literature supports a residual dominated by an along-track time bias plus constant offsets. Typical element errors of 1 to 3 km (a second-hand figure) would leave 20 to 63 Hz at closest approach on a 500 km overhead pass at 435.5 MHz one-way, changing by 3 to 10 Hz within a 13 s word. That exceeds what non-coherent detection at 6.25 Hz spacing tolerates without a search over δt, and is within what a small (δt, f₀) search covers.
- The dependence of the threshold on hypothesis count is weak, so adding δt as a search dimension costs little sensitivity. Computation and false-alarm control across timing and address hypotheses are separate matters this review did not study.
- Unknowns: the size of cross-track and radial terms for real element sets, the transponder's own oscillator offset and drift, and behaviour after manoeuvres (one source saw 7 km).

**2. Measured beacon Doppler.**

- A beacon is the unmodulated known signal for which the bounds of section 2.1 apply. At 20 dB-Hz a 5 s window gives a frequency bound of a few millihertz, far finer than needed.
- A time bias can be fitted from per-interval frequency estimates: 0.5 Hz estimates over 120 s around closest approach bound δt to about 6 ms. A short arc near closest approach cannot separate δt from a constant offset.
- The beacon shares the satellite's path with the downlink but not the uplink leg, the transponder's translation oscillator, or the stations' own oscillator offsets. The beacon therefore constrains δt, not f₀. No opened source quantifies this for amateur transponders.

**3. Radar-like transmission through the transponder.**

- The radar literature shows that long coherent integration under motion is a joint search with coherent summation, which is the same operation as the modem's hypothesis transform. No special radar transform appears necessary at these delay slips.
- A known probe gives both legs and the transponder offset as seen from one station. It gives f₀ for that station pair of legs, and δt if the probe spans enough of the pass.
- The laser-ranging time-bias service is a working model of the user's idea of updating the prediction for others: one scalar per satellite and prediction set, refreshed from whichever station observed most recently.
- Short probes near closest approach are the least informative for separating δt from f₀, and the most informative for f₀ alone if δt is already known.

**4. Other users' transmissions.**

- Signals-of-opportunity work shows that Doppler from uncooperative emitters can refine an ephemeris, but there the emitter is on the satellite. A transponded signal from another ground station carries that station's unknown uplink Doppler and any correction its operator applied.
- No opened source treats ephemeris refinement from third-party signals relayed by a linear transponder. The shape argument of section 7.3 suggests that a common δt would appear in all relayed signals while each has its own offset and uplink curve; that is an inference, not a finding.

Across all four routes: the estimation bounds are rarely the limit. The limits are the search threshold at low energy per tone, the loss from non-coherent combining when the residual is not pinned down, and the observability of δt on short arcs.

## What this review could not establish

- **Argos and Kinéis receiver acquisition, Cospas-Sarsat Doppler location, and ultra-narrowband (Sigfox-like) signals under Doppler rate.** The searches for these were refused when the shared budget ran out. The Argos location papers were seen only as abstracts.
- **The content of Chadwick & Springett (1970)** beyond its abstract, including its frequency-uncertainty design rules.
- **Numerical curves of Hinedi, Simon & Raphaeli.** The figures did not survive text extraction; the tables in section 6.2 are recomputed from the paper's equations and were not checked against its plotted values. The timing-error and combined-error cases were not recomputed.
- **Primary texts of the estimation classics** (Rife & Boorstyn, Peleg & Porat, Ristic & Boashash, Djurić & Kay, Abatzoglou, Xia, O'Shea, Xu et al., Perry et al.). Their statements here come from abstracts, from secondary sources that were opened, and from an independent derivation. Abatzoglou's threshold definition is unknown.
- **Fractional Fourier, Radon–Wigner and Hough methods**: no source opened.
- **Flight performance of the later tone links** (Mars Science Laboratory, Mars 2020, Juno, Phoenix) and the Deep Space 1 beacon experiment: abstracts or pre-flight design documents only.
- **GNSS acquisition under Doppler rate and code Doppler** beyond the JPL high-dynamic work: not searched.
- **Drift handling in JT65, JT9, FT8 and FT4 decoders**: the user guide does not state search ranges, and the source code for those decoders was not read.
- **A direct comparison of threshold definitions** between the product-type estimators and exhaustive search. The 8 and 13 dB gaps are approximate.
- **Residual models for a linear transponder with two Doppler legs.** No signal-processing source was found that treats a bent-pipe amateur transponder; NB-IoT work on transparent payloads is the nearest and was read only for its Doppler figures.
- **Real distributions of along-track, cross-track and radial error** for amateur satellites and current element formats. This review took one second-hand figure and one experiment; the orbit-accuracy review covers that question.
- **Whether δt and f₀ suffice in practice.** The linear model is accurate for a pure time shift. How much residual the cross-track and radial terms leave was not computed.
- **Earth rotation, station motion and ionospheric effects** are absent from the derived tables.

## Sources

Marks: **opened** (the relevant part was read), **abstract only**, **second-hand** (through another source, named).

### Deep-space and high-dynamics reports

- Satorius, Estabrook, Wilson, Fort, "Direct-to-Earth Communications and Signal Processing for Mars Exploration Rover Entry, Descent, and Landing", IPN Progress Report 42-153, 15 May 2003. <https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf> — **opened**. Cited as (Satorius 2003).
- Taylor, Makovsky, Barbieri, Tung, Estabrook, Thomas, "Mars Exploration Rover Telecommunications", DESCANSO Design and Performance Summary Series, Article 10, October 2005. <https://descanso.jpl.nasa.gov/DPSummary/MER_article_cmp20051028.pdf> — **opened** (landing results). Cited as (Taylor 2005).
- Wood, Asmar, Rebold, Lee, "Mars Pathfinder Entry, Descent, and Landing Communications", TDA Progress Report 42-131, 15 November 1997. <https://ipnpr.jpl.nasa.gov/progress_report/42-131/131I.pdf> — **opened**. Cited as (Wood 1997).
- Lanyi, Kahn, "Tone Detection Via Incoherent Averaging of Fourier Transforms to Support the Automated Spacecraft-Monitoring Concept", TDA Progress Report 42-129, 15 May 1997. <https://ipnpr.jpl.nasa.gov/progress_report/42-129/129E.pdf> — **opened**.
- Vilnrotter, Hinedi, Kumar, "A Comparison of Frequency Estimation Techniques for High-Dynamic Trajectories", JPL Publication 88-21, 15 September 1988. <https://ntrs.nasa.gov/citations/19890011016> — **opened**. Cited as (Vilnrotter 1988).
- Vilnrotter, Hinedi, Kumar, "Frequency estimation techniques for high dynamic trajectories", IEEE Trans. Aerospace and Electronic Systems 25(4), 559–577, 1989. <https://doi.org/10.1109/7.32088> — **abstract only** (the report version above was read). Cited as (Vilnrotter 1989).
- Kumar, "Efficient Detection and Signal Parameter Estimation With Applications to High Dynamic GPS Receivers", JPL Publication 88-42, 15 December 1988. <https://ntrs.nasa.gov/citations/19890010991> — **opened** (summary and conclusions). Cited as (Kumar 1988).
- Hurd, Statman, Vilnrotter, "High Dynamic GPS Receiver Validation Demonstration", JPL, 31 October 1985. <https://ntrs.nasa.gov/citations/19860009835> — **opened** (summary). Cited as (Hurd 1985).
- Hurd, Statman, Vilnrotter, "High Dynamic GPS Receiver Using Maximum Likelihood Estimation and Frequency Tracking", IEEE Trans. Aerospace and Electronic Systems AES-23(4), 425–437, 1987. <https://doi.org/10.1109/TAES.1987.310876> — **second-hand** (through Vilnrotter 1988).
- Makovsky, Ilott, Taylor, "Mars Science Laboratory Telecommunications System Design", DESCANSO Article 14, November 2009. <https://descanso.jpl.nasa.gov/DPSummary/Descanso14_MSL_Telecom.pdf> — **opened** (tone sections; pre-flight). Cited as (Makovsky 2009).
- Mukai, Hansen, Mittskus, Taylor, Danos, "Juno Telecommunications", DESCANSO Article 16, 2012. <https://descanso.jpl.nasa.gov/DPSummary/Juno_DESCANSO_Post121106H--Compact.pdf> — **opened** (tone passages). Cited as (Mukai 2012).
- Soriano et al., "Direct-to-Earth communications with Mars Science Laboratory during Entry, Descent, and Landing", IEEE Aerospace Conference 2013. <https://doi.org/10.1109/AERO.2013.6496816>; record <https://ntrs.nasa.gov/citations/20150007495> — **abstract only**. Cited as (Soriano 2013).
- Soriano et al., "Spacecraft-to-Earth communications for Juno and Mars Science Laboratory critical events", IEEE Aerospace Conference 2012. <https://doi.org/10.1109/AERO.2012.6187098> — **abstract only**. Cited as (Soriano 2012).
- Gladden et al., "Mars 2020 Entry, Descent, and Landing as Observed by Radio Science Techniques at UHF and X-band Frequencies", 2022. <https://ntrs.nasa.gov/citations/20230006964> — **abstract only**. Cited as (Gladden 2022).

### Estimation theory and transforms

- Rife, Boorstyn, "Single tone parameter estimation from discrete-time observations", IEEE Trans. Information Theory 20(5), 591–598, 1974. <https://doi.org/10.1109/TIT.1974.1055282> — **abstract only**; its bound and outlier analysis are used **second-hand** through Vilnrotter 1988.
- Peleg, Porat, "The Cramer-Rao lower bound for signals with constant amplitude and polynomial phase", IEEE Trans. Signal Processing 39(3), 749–752, 1991. <https://doi.org/10.1109/78.80864> — **abstract only**.
- Ristic, Boashash, comments on the above, IEEE Trans. Signal Processing 46(6), 1708–1709, 1998. <https://doi.org/10.1109/78.678501> — **second-hand** (search summary).
- Djurić, Kay, "Parameter estimation of chirp signals", IEEE Trans. Acoustics, Speech, and Signal Processing 38(12), 2118–2126, 1990. <https://doi.org/10.1109/29.61538> — **abstract only** (title and record).
- Abatzoglou, "Fast Maximum Likelihood Joint Estimation of Frequency and Frequency Rate", IEEE Trans. Aerospace and Electronic Systems AES-22(6), 708–715, 1986. <https://doi.org/10.1109/TAES.1986.310805> — **abstract only**.
- Xia, "Discrete chirp-Fourier transform and its application to chirp rate estimation", IEEE Trans. Signal Processing 48(11), 3122–3133, 2000. <https://doi.org/10.1109/78.875469> — **abstract only**.
- O'Shea, "A Fast Algorithm for Estimating the Parameters of a Quadratic FM Signal", IEEE Trans. Signal Processing 52(2), 385–393, 2004. <https://doi.org/10.1109/TSP.2003.821097> — **abstract only**; threshold **second-hand** through Wang 2008.
- Peleg, Friedlander, "The discrete polynomial-phase transform", IEEE Trans. Signal Processing 43(8), 1901–1914, 1995. <https://doi.org/10.1109/78.403349> — **second-hand** (through Wang 2008).
- Wang, Li, Djurović, Himed, "Performance of Instantaneous Frequency Rate Estimation Using High-Order Phase Function", IEEE Trans. Signal Processing 58(4), 2415–2421, 2010. <https://doi.org/10.1109/TSP.2009.2034939>; author copy <https://personal.stevens.edu/~hli/papers/WangLi10b.pdf> — **opened**. Cited as (Wang 2010).
- Wang, Djurović, Yang, "Generalized High-Order Phase Function for Parameter Estimation of Polynomial Phase Signal", IEEE Trans. Signal Processing 56(7), 3023–3028, 2008. <https://doi.org/10.1109/TSP.2007.916144>; copy <https://tfsa.ucg.ac.me/pap/13_5.pdf> — **opened** (introduction). Cited as (Wang 2008).
- Zheng, Zhu, Niu, Liu, Liu, "Generalized Dechirp-Keystone Transform for Radar High-Speed Maneuvering Target Detection and Localization", Remote Sensing 13(17), 3367, 2021. <https://doi.org/10.3390/rs13173367> — **opened** (introduction and method survey). Cited as (Zheng 2021).
- Li, Wang, Wang, Battistelli, Chisci, Cui, "Efficient dual-scale generalized Radon-Fourier transform detector family for long time coherent integration", arXiv:2403.06788, 2024. <https://arxiv.org/abs/2403.06788> — **opened** (abstract and introduction). Cited as (Li 2024).
- Xu, Yu, Peng, Xia, "Radon-Fourier Transform for Radar Target Detection, I: Generalized Doppler Filter Bank", IEEE Trans. Aerospace and Electronic Systems 47(2), 1186–1202, 2011. <https://doi.org/10.1109/TAES.2011.5751251> — **second-hand** (through Zheng 2021 and Li 2024). Cited as (Xu 2011).
- Perry, DiPietro, Fante, "SAR imaging of moving targets", IEEE Trans. Aerospace and Electronic Systems 35(1), 188–200, 1999. <https://doi.org/10.1109/7.745691> — **second-hand** (through Zheng 2021). Cited as (Perry 1999).
- Hague, Tidwell, "Exploring the Interdependencies Between Transmit Waveform Ambiguity Function Shape and Off-Axis Bearing Estimation", arXiv:2107.12827, 2021. <https://arxiv.org/abs/2107.12827> — **opened** (Doppler-scaling definitions). Cited as (Hague & Tidwell 2021).
- "Ambiguity function", Wikipedia, fetched 17 December 2026. <https://en.wikipedia.org/wiki/Ambiguity_function> — **opened** (wideband definition only; tertiary source).

### M-FSK and amateur weak-signal modes

- Hinedi, Simon, Raphaeli, "The performance of noncoherent orthogonal M-FSK in the presence of timing and frequency errors", IEEE Trans. Communications 43(2/3/4), 922–933, 1995. <https://doi.org/10.1109/26.380125>. Preprint record dated September 1993: <https://ntrs.nasa.gov/citations/20060039373>. Preprint text read from an archived copy of <https://corpora.tika.apache.org/base/docs/govdocs1/944/944640.pdf> — **opened** (preprint; figures not recoverable). Cited as (Hinedi 1995). The brief's date of 1993 is the preprint; the journal paper is 1995.
- Chadwick, Springett, "The Design of a Low Data Rate MFSK Communication System", IEEE Trans. Communication Technology (now IEEE Trans. Communications) 18(6), 740–750, 1970. <https://doi.org/10.1109/TCOM.1970.1090433> — **abstract only**.
- WSJT-X 2.7.0 User Guide, fetched 17 December 2026. <https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.html> — **opened**.
- Taylor, Somerville, Franke, Palermo, "Quick-Start Guide to Q65", 3 April 2021. <https://wsjt.sourceforge.io/Q65_Quick_Start.pdf> — **opened**.
- "Quick-Start Guide to FST4 and FST4W". <https://wsjt.sourceforge.io/FST4_Quick_Start.pdf> — **opened**.
- "WSJT-X 2.5.0 and MAP65 3.0 Quick-Start Guide". <https://wsjt.sourceforge.io/WSJTX_2.5.0_MAP65_3.0_Quick_Start.pdf> — **opened**.
- `wsprd.c`, WSPR decoder source by Taylor and Franke, read from a third-party mirror of the WSJT-X source tree, fetched 17 December 2026; the mirror may lag the official repository. <https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/wsprd/wsprd.c> — **opened**.
- Atkins, "Q65 – Step size and Drift compensation", personal web page. <https://bobatkins.com/radio/Q65_step_size_drift_compensation.html> — **opened** (operator report).

### LEO IoT

- Asad Ullah, Pasolini, Mikhaylov, Alves, "Understanding the Limits of LoRa Direct-to-Satellite: The Doppler Perspectives", IEEE Open Journal of the Communications Society 5, 51–63, 2024. <https://doi.org/10.1109/OJCOMS.2023.3337004> — **opened**. Cited as (Asad Ullah 2024).
- Doroshkin, Zadorozhny, Kus, Prokopyev, Prokopyev, "Experimental Study of LoRa Modulation Immunity to Doppler Effect in CubeSat Radio Communications", IEEE Access 7, 75721–75731, 2019. <https://doi.org/10.1109/ACCESS.2019.2919274> — **abstract only**. Cited as (Doroshkin 2019).
- Zadorozhny et al., "First Flight-Testing of LoRa Modulation in Satellite Radio Communications in Low-Earth Orbit", IEEE Access 10, 100006–100023, 2022. <https://doi.org/10.1109/ACCESS.2022.3207762> — **abstract only**, and **second-hand** through Asad Ullah 2024. Cited as (Zadorozhny 2022).
- Farhat, Pasolini, Paolini, Asad Ullah, Souza, "Doppler Estimation and Compensation Techniques in LoRa Direct-to-Satellite Communications", arXiv:2506.20858, 2025. <https://arxiv.org/abs/2506.20858> — **opened** (abstract and introduction). Cited as (Farhat 2025).
- Deng, Benkhelifa, Alouini, "Orthogonality Analysis in LoRa Uplink Satellite Communications Affected by Doppler Effect", arXiv:2502.16179, 2025. <https://arxiv.org/abs/2502.16179> — **opened** (abstract); not relied on for any number.
- Liberg, Löwenmark, Euler, Hofström, Khan, Lin, Sedin, "Narrowband Internet of Things for Non-Terrestrial Networks", IEEE Communications Standards Magazine 4(4), 49–55, 2020. <https://doi.org/10.1109/MCOMSTD.001.2000004>; arXiv:2010.04906 <https://arxiv.org/abs/2010.04906> — **opened**. Cited as (Liberg 2020).
- Chougrani, Kisseleff, Martins, Chatzinotas, "NB-IoT Random Access for Non-Terrestrial Networks: Preamble Detection and Uplink Synchronization", arXiv:2101.08079, 2021. <https://arxiv.org/abs/2101.08079> — **opened**. Cited as (Chougrani 2021).
- Kodheli, Maturo, Chatzinotas, Andrenacci, Zimmer, "NB-IoT via LEO satellites: An efficient resource allocation strategy for uplink data transmission", arXiv:2107.01067, 2021. <https://arxiv.org/abs/2107.01067> — **opened** (abstract and introduction). Cited as (Kodheli 2021).
- Jung, Jeong, Kang, Ryu, Kang, "Transceiver Design and Performance Analysis for LR-FHSS-based Direct-to-Satellite IoT", arXiv:2305.13779, 2023. <https://arxiv.org/abs/2305.13779> — **opened**. Cited as (Jung 2023).
- Jung et al., "LR-FHSS Transceiver for Direct-to-Satellite IoT Communications: Design, Implementation, and Verification", arXiv:2403.14154, 2024. <https://arxiv.org/abs/2403.14154> — **opened** (requirements). Cited as (Jung 2024).

### Residual models and tracking

- Wood, Gurtner, "Herstmonceux/Bern Timebias Service", proceedings of an International Workshop on Laser Ranging hosted on the ILRS site (the file sits in the 13th-workshop directory and its sample listing is dated 20 September 2002). <https://ilrs.gsfc.nasa.gov/lw13/docs/papers/auto_wood_1m.pdf> — **opened**.
- Khairallah, Kassas, "Ephemeris Tracking and Error Propagation Analysis of LEO Satellites With Application to Opportunistic Navigation", IEEE Trans. Aerospace and Electronic Systems 60(2), 1242–1259, 2024. <https://doi.org/10.1109/TAES.2023.3325797>; author copy <https://people.engineering.osu.edu/media/document/2024-04-15/kassas_ephemeris_tracking_and_error_propagation_analysis_of_leo_satellites_with_application_to_opportunistic_navigation.pdf> — **opened**.
- Psiaki, "Navigation using carrier Doppler shift from a LEO constellation: TRANSIT on steroids", NAVIGATION 68(3), 621–641, 2021. <https://doi.org/10.1002/navi.438>; read at <https://navi.ion.org/content/68/3/621> — **opened** (abstract and model description).
- Lopez, Malardé, Royer, Gaspar, "Improving Argos Doppler Location Using Multiple-Model Kalman Filtering", IEEE Trans. Geoscience and Remote Sensing 52(8), 4744–4755, 2014. <https://doi.org/10.1109/TGRS.2013.2284293> — **abstract only**.
- Lopez, Malardé, Danès, Gaspar, "Improving Argos Doppler location using multiple-model smoothing", Animal Biotelemetry 3, 2015. <https://doi.org/10.1186/s40317-015-0073-4> — **abstract only** (the publisher refused the automated fetch).
- Bassa, strf (satellite tracking toolkit for radio observations), README fetched 17 December 2026. <https://github.com/cbassa/strf> — **opened**.

### Not opened

- Anteur, Deslandes, Thomas, Beylot, "Ultra narrow band technique for low power wide area communications" (and successors): not found before the search budget ran out.
- Conti et al., "Doppler Impact Analysis for NB-IoT and Satellite Systems Integration" (ICC 2020); Cioni et al. on satellite massive machine-type communications: not located. Conti's doctoral thesis (<https://amsdottorato.unibo.it/id/eprint/9879/1/phd_thesis_final.pdf>) was fetched and skimmed for definitions only.
- Boquet, Tuset-Peiró, Adelantado, Watteyne, Vilajosana, "LR-FHSS: Overview and Performance Analysis", arXiv:2010.00491 (<https://arxiv.org/abs/2010.00491>): identified, not read.
- Colavolpe et al., "Reception of LoRa Signals From LEO Satellites": not found by the search.
- Mauger et al., "Direct to Earth Communications Using MFSK Tones during M2020 Entry, Descent, and Landing", IEEE Aerospace Conference 2022 (<https://doi.org/10.1109/AERO53065.2022.9843672>); Buccino et al., "Detecting Juno's 'Heartbeat'", IEEE Aerospace Conference 2020 (<https://doi.org/10.1109/AERO47225.2020.9172616>): identified on Crossref, paywalled.
- Pham et al. 2003 and Johnston et al. 2004 on the Mars rover tone-detection equipment (<https://ntrs.nasa.gov/citations/20060043944>, <https://ntrs.nasa.gov/citations/20060043872>): records without full text.
- Sue, Lanyi, Finley, Morabito, "DS1 Tone Detection Experiments: History and Current Status" (<https://ntrs.nasa.gov/citations/20060034296>): record without full text. The Deep Space 1 telecom summary returned an access error.
- Cospas-Sarsat system documents; Argos and Kinéis receiver descriptions; 3GPP TR 38.821: not fetched.
- Perry, DiPietro and Fante's keystone report on the MITRE site: the link returned an error page.
- The Hawkins & Gough paper on temporal Doppler effects in synthetic-aperture sonar: the site refused the fetch.
- The JT65, FT4 and FT8 protocol papers in QEX: not fetched.

## Brief

Objective: a review that lets a designer of a weak-signal M-FSK receiver (one tone at a time, 16–160 ms tones or longer, 6.25–125 Hz spacing, energy and coherent combining, hypotheses over timing, offset and drift evaluated as a transform across gathered tone values) understand what the literature supports for LEO-scale dynamics: offsets of kilohertz, rates up to a few hundred Hz/s, and rate changes of several Hz/s² near closest approach, mostly but not exactly predictable from orbit data.

Key questions:

- Estimation bounds and thresholds: Cramér–Rao bounds for frequency and for frequency rate (chirp) and higher-order phase polynomials at low SNR (Rife & Boorstyn 1974; Peleg & Porat 1991; Djurić & Kay 1990; Abatzoglou 1986 on joint frequency and frequency-rate ML; Ristic & Boashash), threshold SNRs, and the cost of the maximum-likelihood search (dechirp plus FFT; grid spacing in frequency and rate for a given loss).
- Fast transforms for chirp or polynomial-phase search: discrete chirp-Fourier transform (Xia), fractional Fourier transform, cubic phase function (O'Shea), high-order ambiguity function, Radon–Wigner/Hough. Radar long-time coherent integration under range and Doppler migration: keystone transform, Radon–Fourier transform (Xu et al.), generalised versions, and what maps onto a communications receiver where timing slides along with frequency.
- High-dynamics precedent in deep space and GNSS: Vilnrotter, Hinedi & Kumar 1989 on frequency estimation for high-dynamic trajectories; Hurd, Statman & Vilnrotter on high-dynamic GPS; and especially the M-FSK "semaphore tone" direct-to-Earth links used during Mars entry, descent and landing (Mars Exploration Rover, Phoenix, MSL): Satorius, Estabrook, Wilson, Fort and colleagues in JPL IPN/TMO Progress Reports and IEEE Aerospace papers. Those links sent one of 256 tones for seconds at ~20 dB-Hz under hundreds of Hz/s of unknown dynamics, which is close to this problem. Record their detector structure, frequency and rate search grids, integration times, thresholds and measured performance. Also the Juno/Cassini tone schemes and the DS1 beacon monitor if relevant.
- LEO narrowband IoT literature: NB-IoT over NTN Doppler analyses (Kodheli et al.; Conti et al.; Liberg et al.; Chougrani et al.; Cioni et al.), ultra-narrowband (Sigfox-like) signals under Doppler rate (Anteur et al. and successors), LoRa under LEO Doppler (Doroshkin et al. 2019 experimental study; later analyses of static versus dynamic Doppler tolerance by spreading factor), LR-FHSS (Boquet et al.), Argos/Kinéis waveforms and how the satellite receiver acquires across the Doppler range.
- Noncoherent M-FSK under frequency error and drift: loss against offset as a fraction of tone spacing, loss from a linear drift within a symbol, inter-tone leakage; Hinedi, Simon & Raphaeli 1993 on noncoherent orthogonal M-FSK with timing and frequency errors; Chadwick & Springett 1970 on low-rate MFSK system design with frequency uncertainty (the planetary-probe MFSK work); later papers. How WSJT-family modes treat drift (JT65, JT9, WSPR's ±4 Hz drift search, FST4/FST4W, Q65's Doppler-spread model and drift handling), with documented tolerances.
- Parameterising the residual: after subtracting a predicted Doppler curve, the residual from an along-track (timing) error is δt times the Doppler rate curve, plus a constant offset from oscillators, plus smaller cross-track terms. Find literature that fits or tracks such low-dimensional residual models: Cospas-Sarsat and Argos Doppler location (the inverse problem), satellite-laser-ranging "time bias" corrections to predictions (ILRS practice), LEO signals-of-opportunity navigation with ephemeris error states (Kassas and co-workers; Psiaki), passive radar with TLE-predicted Doppler. What residual models and tracker structures do they use, and what accuracy do they reach?
- Time-scale Doppler: when the time compression of the signal (symbol clock slip) must be handled, as a function of bandwidth, duration and velocity (the wideband versus narrowband ambiguity condition), with references.

Constraints: separate proven bounds from simulations and from heuristics; give the SNR, duration and dynamics each result applies to; do not transfer a result across regimes without saying so; do not overstate.
