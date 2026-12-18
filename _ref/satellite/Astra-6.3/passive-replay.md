# Three tests of passive orbit determination

**Question.** Can a listening station infer new SGP4 mean elements that predict later frequencies? These small calculations show what is possible under selected assumptions and where an apparently convincing fit can mislead. The most telling negative result came from recorded signals. A fitted TLE used **without** its frequency correction gave **34.042 Hz RMS** error on later observations. The original frozen TLE gave **23.812 Hz**. The new TLE plus its accompanying correction gave **3.475 Hz**. The receiving station matters.

| Test | Inputs to the fit | Later reference | What this tests |
|---|---|---|---|
| [Updating a prior](#updating-a-prior) | Synthetic 435.605 MHz Doppler from archived RS-44 geometry, perturbed prior | Known synthetic geometry, seven other passes | Short-arc failure, clock error, observability, rounding |
| [Starting without a TLE](#an-initial-orbit-without-an-input-tle) | Simulated carrier over four arcs, assumed orbit family, site and UTC | Known synthetic geometry, four later arcs | A possible multi-start search and its failed starts |
| [Replaying real observations](#measured-vhf-replay) | Published Orbcomm VHF estimates, one channel, frozen prior, nine pass groups | Twelve subsequent groups of measured frequencies plus a check on five other spacecraft | Prediction with competing timing and orbit explanations |

These are exploratory, reproducible case studies. The two simulations use the same dynamics for generation and estimation. The third has no independent orbit truth. None is an on-air trial of Matrix Modem, an IC-7100 calibration, a measure of availability or a general estimate of TLE accuracy. See the [estimator](passive-orbit-estimation.md), [signal extraction](passive-measurements.md) and [published experiments](passive-evidence.md).

## Common conventions

All three use the compiled SGP4 implementation in [sgp4 2.25](https://pypi.org/project/sgp4/2.25/), WGS-72 dynamics, improved mode for the newly initialized near-Earth orbits, a WGS-84 site and the [historical replay's rotation model](calculations/historical_geometry.py). Earth rotation uses UTC as UT1, with no polar motion. Spacecraft and station positions and velocities are evaluated at the same reception time. A positive frequency shift means approach. The model is $D=-F_0\dot\rho/c$ at the sample epoch. It omits finite light time, detailed estimator averaging, atmosphere, relativistic terms, antenna motion, tracking filters and real receiver timing corrections except where described. For a physical test compare with [the interval model](passive-orbit-estimation.md#predict-the-observable).

Vectors below use $(u,n,i,\Omega,h,k)=(M+\omega,n,i,\Omega,e\cos\omega,e\sin\omega)$, angles in degrees and mean motion in rev/day. [passive_fit.py](calculations/passive_fit.py) fits scaled changes holding the prior epoch, $B^*$, printed derivative terms and metadata fixed. The diagonal scale is $(0.15,0.0004,0.05,0.05,0.0006,0.0006)$ in those units. Each scaled coordinate is bounded at ±4. A unit Gaussian regularization in scaled coordinates is assumed unless specified. These widths are research choices. They are not catalog covariances.

Each iteration reinitializes SGP4 from full-precision means, whitens observations and design, eliminates the linear nuisance terms by reduced QR, then adds prior residuals. [SciPy's bounded trust-region least-squares method](https://docs.scipy.org/doc/scipy-1.16.2/reference/generated/scipy.optimize.least_squares.html) uses central differences with step $10^{-4}$ in scaled coordinates and at most 80 function evaluations under the library's counting rule. The program checks solver success and inactive bounds for the reported prior updates. It compares the projected data Jacobian with a half-step version using relative Frobenius norm below $10^{-4}$. This is a local numerical check, with limited sensitivity to small columns. Singular values in the output exclude the regularizer. RMS values in the tables are unweighted over the indicated individual samples. The initial-orbit search has its own scales and rejection tests.

Both prior updates export candidate lines, check line lengths, matching identifiers and checksums, read them back with the same library and compare later predictions. These are **local arithmetic examples with historical epochs and inherited administrative fields**. They are not issued records. Separate provenance is essential. No independent propagator or civil-time conversion was used to certify these new fits.

## Updating a prior

[Full output including candidate TLE and singular values](calculations/passive_synthetic.txt) · [calculation](calculations/passive_fit.py) · [source elements and station geometry](historical-replay.md)

The [archived RS-44 pair RS2](tle-and-omm.md#one-record-all-the-way-through) for object 44909 supplies synthetic truth. Site B is 40° N, 78° W at zero ellipsoidal height. Use the first 12 computed windows above 10° beginning after 2020-04-30 12:00 UTC, a 60 s bracket and bisection, and an illustrative observation every 10 s from the first integral second of each window. [AMSAT](https://www.amsat.org/two-way-satellites/rs-44/) gives the nominal CW frequency. The calculation assumes the feature can be measured each time. It does not simulate actual keying, interruptions or fades.

Displace the mean coordinates from truth by the diagonal scale times $(0.70,-0.75,0.36,-0.20,0.18,-0.33)$. On training pass $j=0,\ldots,4$ add $90+3j$ Hz plus a slope of 0.012 Hz/s about that pass's mean time. Add stationary Gaussian AR(1) noise of marginal standard deviation 0.45 Hz and lag-one coefficient 0.60, restarted each pass, NumPy random seed 5241. Date every observation 0.20 s early. For each pass the fit estimates an independent constant and slope. Whitening divides the first value by $\sigma$ and subsequent differences $v_i-0.6v_{i-1}$ by $\sigma\sqrt{1-0.6^2}$, applied equally to the design.

Use either 13 central samples over 120 s, all 88 samples of that first pass, or 409 samples across five passes. In each case the comparison is on the **same 547 samples of passes 6–12**, with true times and clean geometric shifts. Future receiver offsets are deliberately excluded. The train column measures residuals after estimating offsets. Their scales need not agree.

| Fit | Train RF RMS, Hz | Future geometry RMS, Hz | Future peak, Hz |
|---|---:|---:|---:|
| Perturbed prior unchanged | — | 39.224 | 118.141 |
| 120 s, phase only | 0.231 | 66.428 | 183.872 |
| 120 s, six elements | 0.198 | 77.347 | 227.016 |
| First pass, six | 0.414 | 68.108 | 201.793 |
| First pass, three times wider prior, same bounds | 0.412 | 64.630 | 193.718 |
| Five passes, phase only | 8.222 | 51.297 | 148.006 |
| Five passes, six, early tags untreated | 0.434 | 6.423 | 16.687 |
| Five passes, six, known timing restored | 0.434 | 2.549 | 7.808 |

Except for the explicitly untreated row, the known timing correction was applied. The short six-element fit has scaled data singular values ranging from 28.57 down to $8.385\times10^{-6}$. The five-pass corrected fit ranges from 762.8 down to 25.09. With the assumed noise and scales, data barely constrain several short-arc directions. The regularizer makes an answer possible even when its forecast is poor. A better fit to those 13 points was worse than using the perturbed prior unchanged.

Knowing the clock changed the forecast while leaving the displayed five-pass residual essentially identical. After serialization the corrected fit gives 2.529 Hz geometric RMS, with a peak change of 0.05382 Hz from its internal prediction. Rounding happened to improve this RMS slightly. Its sign and size depend on the pass and printed values.

## An initial orbit without an input TLE

[Search and input generator](calculations/passive_initial.py) · [all 12 local results](calculations/passive_initial.txt)

This case tests a different question. Can constrained initialization find the six means without reading any prior elements for the object? We assume one known stationary site (as above), UTC with no error, the same identifiable 435.605 MHz signal on all arcs, a nearly circular retrograde orbit with inclination 97–99°, mean motion 14–15.5 rev/day and negligible drag. The code supplies an epoch of 2026-01-01 00:00 UTC and inert placeholder metadata to the propagator. No catalog record is used. The synthetic spacecraft is unrelated to RS-44. The signal frequency is just a scale.

The generator uses $q=(40.95,14.7328,97.63,30.7,-0.0012,-0.00061)$. It samples ±120 s every 10 s about UTC offsets 0, 42,720, 48,540 and 82,200 s. Add constant offsets 130, 152, 123 and 160 Hz respectively and independent Gaussian noise of standard deviation 1.2 Hz, random seed 148. Hold out offsets 88,020, 130,680, 136,500 and 170,160 s with the same window geometry. All windows are chosen to have reception. Knowing that the observations come from the same object and when it is visible supplies substantial information. There are no decoys or false peaks.

The search receives just the training times and measured shifts, plus the declared site, epoch, frequency and family. It uses the [plane projection equations](passive-orbit-estimation.md#no-usable-element-set) around the **middle of the first window**, which must equal the chosen epoch in this implementation. It tests three inclinations, two directions, seven node offsets from −15° to +15° in 5° steps, three phase offsets (−2°, 0°, +2°) and 151 mean motions spaced by 0.01 rev/day, initially $(h,k)=(0.0001,0)$. This gives 19,026 trials. Rank by RMS after removing a separate offset from each sparse arc (every fourth point). Retain up to 12 separated starts using the explicit phase, node and mean-motion tests in the program. The simple separation test is specific to this example, away from coordinate wraps.

Refine all six coordinates on all 100 training observations using scaled central differences and local bounds, without a prior penalty. The scale is $(2,0.01,1,4,0.001,0.001)$, local half-widths in scaled coordinates are $(3,4,2,3,5,5)$ and the inclination and motion bounds also respect the assumed family. Profile each arc's additive offset again. Keep converged interior fits whose predicted satellite is above a simple geocentric horizon at every training point. Select the lowest training RMS **before** evaluating the future points. Production checks would need a geodetic horizon and documented masks. Boundary hits warrant investigation, including widening the family.

| Result | Value |
|---|---|
| Best sparse grid RMS | 225.818 Hz |
| Local fit from that top start | 212.530 Hz, rejected |
| Converged, interior and visible | 3 of 12 starts, each at 1.251 Hz training RMS to printed precision |
| Selected $u,n,i,\Omega$ | 40.9512128°, 14.73279156 rev/day, 97.62929654°, 30.69998289° |
| Selected $h,k$ | −0.00120751139, −0.000609203431 |
| Later geometric error on 100 samples | 3.403 Hz RMS, 5.334 Hz peak |

These are new mean parameters in a constrained simulation. The program deliberately stops short of issuing a catalog identity or fabricating a revolution count. It uses the same inverse chart and SGP4 initialization as the two serialization examples. The starting grid was designed for this family. It offers no guarantee of recovery with wrong bounds, unknown emitters, long gaps, different drag or weak timing. Three converged starts in one designed case are not three independent satellites or a probability of success.

## Measured VHF replay

[Full numerical record](calculations/passive_measured.txt) · [calculation and input hashes](calculations/passive_fit.py)

**Data and attribution.** Antoni Reus-Bergas, Marc Fernández-Temprado, Qi Liu, Xing Liu, Gonzalo Seco-Granados and José A. López-Salcedo, [CORA replication data, DATA3383, version 2](https://doi.org/10.34810/DATA3383), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The [Data in Brief paper](https://doi.org/10.1016/j.dib.2026.113387), particularly [sections 3–4](https://www.sciencedirect.com/science/article/pii/S2352340926009339), describes the instrument, processing, fields and selection. The subsets, fits, modified historical element examples and statistics here are our calculations. The authors did not perform or endorse these tests.

The archive contains 615,738 accepted frequency observations on six Orbcomm spacecraft over approximately 10.5 days, with 123 associated orbit records. The receiving site in Bellaterra, Spain, is 41.5001724° N, 2.1128875° E, GPS ellipsoidal height 198.4602 m in the metadata. This is a VHF signal-of-opportunity dataset with different modulation and hardware from the proposed amateur link.

* A bladeRF receiver used its internal oscillator. Start time came from a host clock, subsequent times from sample count, and the time stamp is the processed block midpoint. The paper reports no independent absolute time characterization or external pulse-per-second synchronization. Six decimal places in UTC do not establish microsecond accuracy.
* Carrier offset was estimated at 2 Hz using a squaring technique, with possible frequency increments of about 2.93 Hz. The released values are measurements of frequency offset. They include oscillator, timing and propagation effects. They are not absolute radial velocities.
* The association used allowed channels, predicted visibility and agreement with TLE-derived Doppler within ±500 Hz. TLEs were refreshed every six hours. Ambiguous or rejected points and individual quality scores are absent. The labels and even the existence of a retained point depend on a prediction. Testing later retained points does not validate first detection or prove satellite identity.

### Exact split and models

Take FM118, object 41183, preserving file order. Reconstruct groups by a gap **greater than 30 minutes** between successive observations on either channel, then select 137,737,500 Hz and keep the first observation of each occupied UTC 10 s bin. Use groups 1–9 for training and 10–21 for testing. Keep even the one-point group 4. These are gap-defined groups, with no guarantee of a fully captured pass. No test observation supplies a new frequency correction.

| Subset | First and last retained UTC, 2026 | Samples | Archive TLE IDs attached to observations |
|---|---|---:|---|
| Training | Mar 28 19:35:19 to Mar 29 22:11:10 | 288 | 2, 16 |
| Later test | Mar 30 12:29:14 to Mar 31 20:12:40 | 633 | 20, 24, 33, 39 |

Use only the first assigned TLE, ID 2, epoch 2026-03-28 04:26:36.018240 UTC, for the frozen-orbit and element-update experiments. Preserve the seed's $B^*$ and epoch. Model a single additive frequency offset across all training samples and carry it forward unchanged. Use an illustrative independent 12 Hz scale in the regularized fit. It sets the relative prior weight and is not a measured noise level. Subsampling does not prove independence. The test samples fall approximately 14 h 18 min to 46 h 02 min after the training cutoff. There is no 72 h qualification.

A separate, exploratory test holds the orbit fixed and evaluates both the station and spacecraft at $t+a+b(t-t_*)/86400$, with $t$ in seconds and $t_*$ halfway between the first and last training times. Fit either $a$ alone or $a,b$ within ±5 seconds and ±2 seconds/day, from zero, with the frequency intercept eliminated at every trial. This was added to investigate the apparent phase change. It was not a pre-registered independent confirmation.

| Predictor | Train RMS, Hz | Offset added, Hz | Future RMS, Hz | Future absolute p95, Hz | Peak, Hz |
|---|---:|---:|---:|---:|---:|
| Original TLE | 24.746 | 0 | 23.812 | 35.704 | 40.127 |
| Original plus intercept | 11.038 | +22.148 | 13.775 | 30.232 | 41.389 |
| Time displacement plus intercept | 2.385 | +36.409 | 6.122 | 12.442 | 20.472 |
| Phase plus intercept | 2.375 | +36.385 | 6.096 | 12.306 | 20.306 |
| Time displacement and rate plus intercept | 2.269 | +36.347 | 4.069 | 7.550 | 19.058 |
| Phase and mean motion plus intercept | 2.256 | +36.324 | 3.984 | 7.346 | 18.824 |
| Six elements plus intercept | 1.914 | +35.993 | 3.481 | 6.563 | 17.490 |
| Same six after TLE serialization plus intercept | — | +35.993 | 3.475 | 6.556 | 17.483 |
| Same printed TLE used alone | — | 0 | 34.042 | 37.819 | 41.147 |

Dashes indicate post-fit comparisons with no additional training fit. The largest change caused by printing and reading the six-element result was 0.02801 Hz on this interval. The printed TLE alone performs poorly because its fit assumed a separate bias. The inferred +35.993 Hz is a net prediction correction for this channel and setup. It cannot be assigned uniquely to the spacecraft oscillator.

The time-only displacement was +1.400238 s. With a rate it was +1.398497 s at the reference time and +0.123328 s/day. The near equality of the timing and phase results gives two plausible explanations for nearly the same curve. As a further retrospective comparison, using the archive TLE assigned to each sample and a common +22.705 Hz intercept learned from the training assignments gives 10.970 Hz later RMS. Those assignments include **future** orbit products. This comparison neither ranks operational providers nor proves that a local TLE is physically better.

### Does the timing adjustment transfer?

Keep FM118's two time coefficients unchanged. For each of the other five spacecraft select the higher of its two channels, use the first assigned orbit in the same training interval, and freeze it. Use the same training and test UTC boundaries as FM118 and the same first-point-per-occupied-10-s-bin rule. Exclude the intervening gap. Estimate only each spacecraft's own constant frequency intercept from its training data, separately for the unshifted and time-adjusted models. No new orbital parameters or timing coefficients are estimated.

| Spacecraft | Frequency, Hz | Initial archive ID | Train / test samples | Original plus own bias, RMS Hz | With transferred time law and own bias, RMS Hz |
|---|---:|---:|---:|---:|---:|
| FM108 | 137712500 | 8 | 154 / 280 | 16.010 | 4.264 |
| FM110 | 137737500 | 1 | 285 / 629 | 14.362 | 4.735 |
| FM112 | 137800000 | 17 | 5 / 178 | 15.615 | 3.214 |
| FM116 | 137800000 | 14 | 82 / 541 | 11.716 | 3.407 |
| FM117 | 137712500 | 9 | 227 / 358 | 12.812 | 2.581 |

All five improved with the same time law at one station. This makes a shared timing or processing effect worth investigating before exporting orbit changes. It does **not** measure the station clock. The spacecraft share a constellation, observing interval, receiver, prediction conventions and selection procedure. A common modeling error could also transfer. FM112 has only five training samples. Independent UTC at the sample epoch and a second station observing the same objects would discriminate these possibilities better. No comparison here provides ground-truth position or a probability of delivery.

## Reproduce offline

Run from this study's `calculations/` directory using an isolated environment outside the repository. Recorded versions were CPython 3.13.5, NumPy 2.3.3, SciPy 1.16.2 and sgp4 2.25 with its compiled extension. These are small research calculations only. They do not introduce Python into the operating receiver.

```sh
python3 -m pip install numpy==2.3.3 scipy==1.16.2 sgp4==2.25
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
python3 -B passive_fit.py
python3 -B passive_initial.py
```

The two simulations need no downloads after package installation. For the measured run use the **original** CSV and JSON files from [CORA DATA3383](https://doi.org/10.34810/DATA3383), including the embedded newlines inside the quoted TLE field. An automatically converted tabular download will not match. Set `UAB` to a new directory outside the repository. The following downloads are optional if the originals are already available.

```sh
UAB="$(mktemp -d)"
origin=https://dataverse.csuc.cat/api/access/datafile
curl -fL "$origin/477221?format=original" -o "$UAB/measurements.csv"
curl -fL "$origin/477222?format=original" -o "$UAB/tles.csv"
curl -fL "$origin/477220?format=original" -o "$UAB/metadata.json"
curl -fL "$origin/525332?format=original" -o "$UAB/Readme.txt"
python3 -B passive_fit.py "$UAB"
```

The program checks SHA-256 on the three machine inputs before fitting. Run with assertions enabled. Compare with [prior-update output](calculations/passive_synthetic.txt), [initial-search output](calculations/passive_initial.txt) and [measured output](calculations/passive_measured.txt). Differences in numerical libraries may change the last digits or local convergence. Inspect the selected minimum, bounds, sample counts and per-pass errors before attributing discrepancies to rounding. The bulk source files remain with the publisher. No raw radio capture is required or supplied.
