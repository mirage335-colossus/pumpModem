# From observations to a historical search

[Research overview](README.md) · [Experimental results](../../../_appraisal/oscillator/Astra-6.3/README.md) · [Mathematical checks](../../../_appraisal/oscillator/Astra-6.3/bounds.txt)

The word “history” can mean three different things. The **current word** can be long enough to require a bank of changing carriers. A detector can compare **two received intervals** separated by a lag. A tracker can **predict through a gap** using an older estimate. All three depend on the same oscillator physics but pay different costs. A rate in Hz/s alone does not size all three searches.

## First define what is observable

Write x(t) for unwrapped time error in seconds with positive derivative denoting a fast clock. Then y = dx/dt is fractional frequency error, and F x is phase error in cycles for a perfect multiplier to frequency F. Timestamp conventions can reverse the sign. Compare an acquisition path and a reference at the same stated output and timescale. Include any correction already applied to the data. A useful measurement is a gated frequency and its change over a separately specified lag.

    y_g(t)   = [x(t + g/2) − x(t − g/2)] / g
    r_g,h(t) = [y_g(t + h) − y_g(t)] / h

Multiply either by 10⁹ for ppb or ppb/s respectively. The first line is a rectangular gate. A continuous least-squares fit to phase weights interior frequency more strongly. Counters may also internally average overlapping estimates. Repeating the same displayed gate with different instruments can therefore detect different extremes. [Rubiola et al., 2016, frequency weighting, transfer functions and the Ω counter](https://rubiola.org/pdf-articles/journal/2016-TUFFC--Omega.pdf). An unreported filter or dead time limits quantitative transfer.

Ordinary two-sample Allan variance is half the mean squared difference of adjacent equally averaged frequencies. For the same samples, gates, weights, units and detrending, the RMS of adjacent rate estimates is √2 times the Allan deviation divided by g. This is an identity for that statistic. The maximum depends on record length, dependence, tail shape and transitions. Modified Allan deviation, Hadamard deviation and time deviation apply other operations. None supplies a maximum by a generic three-sigma rule. A deterministic frequency ramp contributes to unremoved Allan variance and can be removed by alternative estimators. Preserve both unaltered and separately identified noise records. See [Riley, NIST SP 1065, stability measures, noise identification and confidence](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication1065.pdf).

Startup is a useful counterexample to stationarity. [Howe et al., PTTI 2011, Fig. 4 and text](https://tf.nist.gov/general/pdf/2590.pdf) analyze 128 repeated short OCXO power-on records, about 3 s at a time with approximately minute-scale cycling. Early cycles behave differently. Compare like ages after switching across runs. Joining separated short records into one apparent continuous trace creates fictitious slopes and hides the history dependence.

### Necessary evidence versus a guaranteed envelope

Suppose the modeled continuous component obeys |y| ≤ A and |y(t)−y(s)| ≤ S|t−s|, with units consistent throughout. Any **identically shifted normalized nonnegative** frequency weighting preserves the latter bound by integrating the pointwise inequality. If two measured averages differ by D in magnitude and each has a bounded error U₁, U₂, then

    S ≥ max(0, D − U₁ − U₂) / h.

Thus a reliable large secant can falsify a proposed ceiling. A small secant can conceal arbitrary faster oscillation inside a gate. Even every exact rectangular average of a sinusoid with period g vanishes. Without an independent physical or bandwidth restriction the instantaneous derivative remains unconstrained. A gated measurement may be used as a point estimate only with a model. For a centered rectangular gate the unknown center differs from its mean by at most S g/4, the average distance to center times S. A causal gate ending at the prediction time needs S g/2 at its trailing edge. A fitted estimator needs its own kernel.

If each measured x has bounded error E, a difference of two box frequencies has worst rate error 4E/(gh). At h=g the shared point has coefficient −2. The bound still holds. Common bias can cancel. Independent white phase errors would instead give standard deviation √6 σₓ/g² for this adjacent case. Neither is justified by an instrument's last digit alone. This is why the [same-source control and the sensitivity table](../../../_appraisal/oscillator/Astra-6.3/README.md#relative-phase) matter. Gaps, aliasing, phase wraps, amplitude-to-phase conversion and lock failures can exceed any assumed E.

### A direct consistency test for uncertain point observations

For a given output or signed pair, each instant tᵢ has a feasible interval [lᵢ,uᵢ] after including measurement error and clipping to [−A,A]. Intersect simultaneous constraints. Empty intervals disqualify that model independently of slew. For distinct sorted times the **smallest compatible** absolute rate is

    S_min = max over i<j of max(0, lᵢ−uⱼ, lⱼ−uᵢ) / (tⱼ−tᵢ).

The maximum for fewer than two points is zero. Necessity follows by separation of each pair. For sufficiency, take the maximum of the lower cones lᵢ − S|t−tᵢ| and the constant −A. Every cone is S-Lipschitz and their maximum is too. At each sample that maximum meets its own lower bound and cannot exceed any applicable upper bound by the pairwise test. It also respects A everywhere. This proves existence of a path. Other much faster paths can generate the very same observations.

For a fixed trial S, propagate the current feasible interval forward by expanding each end by SΔt and intersecting with the next observation. Failure is an empty intersection. The reachable set stays an interval since every endpoint between the extreme continuations is attainable. This linear pass is sufficient for feasibility. A backward pass intersects future constraints when reconstructing a whole history. Checking only **original neighboring intervals** fails on [0,0], [0,10], [10,10] one second apart. Both neighbors touch, yet the minimum rate is 5 per second. The [standalone calculation](../../../_appraisal/oscillator/Astra-6.3/bounds.py) compares the two tests.

For averages these tests apply as written to the sequence of filtered outputs, or as necessary screens with S-dependent expanded point errors. A feasible sequence of centers does not prove that one continuous path realizes all overlapping integrals. An alternative is to fit piecewise-linear frequency on an explicitly chosen time mesh with linear constraints on integrals, amplitude and neighboring increments. This restricts interpolation. To obtain an outer test, relax each integral for off-mesh motion, for example by S times half the maximum cell width for a linear interpolant. Refine near events and report the inner/outer gap. Steps need explicit extra states.

## What Matrix does today

Source inspected at a9e6b166de5ec364c3f62fa7448c3748131fdd3c. This is a map for research. The [maintained Matrix guide](../../../docs/matrix-modem.md#carrier-slew-without-a-prescribed-shape) and source govern behavior.

* [Presets](../../../src/tuning_presets.cpp) declare **pairwise** offsets. The separate phase-noise parameter has different units and semantics. [Link planning](../../../src/matrix/link_plan.cpp) uses reference_motion and carrier_slew_for_profile. Auto selects Indoor HVAC. Percent divided by time is converted once per declared pair. It is not a command to travel that fraction once each interval. The same bound must hold on all subintervals of the modeled continuous curve.
* Using ppb/s, the combined contribution in Hz/s is 10⁻⁹ times the sum of RF magnitude times RF rate and audio magnitude times baseband rate. The RF weight starts as the magnitude of the translation, not automatically the dial frequency. The audio weight is the larger absolute edge frequency of the active position pool. For wide IF, set d to receive audio center minus (grid center 1550 Hz plus nominal shift). Add |d| to the RF weight and max(0,−d) to the audio weight. Even a small audio term can dominate with a well-disciplined RF reference or no RF translation. A shared reference is bounded by the magnitudes. The simulator preserves its correlation.
* For example a 30 MHz translation at 0.05 ppb/s contributes 0.0015 Hz/s. A free-running 3 kHz audio edge at 13.333 ppb/s adds 0.000040 Hz/s. Using 30 MHz for both would wrongly add 0.4 Hz/s. Conversely locking RF leaves sample time uncertain. The integrated sample-rate error moves tone boundaries, time alignment and buffer positions even when carrier phase is corrected. Propagation Doppler and spread remain separate.
* In [link planning](../../../src/matrix/link_plan.cpp), the explicit carrier-slew-hz-per-second option declares a combined 0–1000 Hz/s. It bypasses environmental derivation and selects the guarded search. Zero denotes stationary offset. An absent rate with offset-only permits an ordinary full-offset quote where supported. It cannot supply the rate needed for the standard wide search. The experimental daily carrier is a different model. A slew override cannot enlarge a ppm declaration or restore signal that fell outside the captured band.
* [BoundedOscillatorCurve](../../../src/matrix/simulation.cpp) divides offset headroom and rate 75%/25% between slow and fast seeded excursions on word and tone scales. These are useful changing-direction tests. Their time scales tied to waveform geometry are not empirical thermal time constants. The separate phase process is another reason to avoid fitting total unfiltered phase fluctuations as deterministic thermal rate and charging them again as noise.

### One word of length T

In frequency units let A be carrier radius and S the effective bound. With clock allowance c in ppm, planning expands rate to S/(1−c·10⁻⁶) in nominal sample time. Use that scaled S in the formulas below. For ordinary constant-frequency trials a grid error e at the word midpoint gives e + ST/2 at an edge. The zero trial also gives A. The receiver can take the smaller bound.

For the guarded bank, [carrier_trajectory.hpp](../../../src/matrix/carrier_trajectory.hpp) rounds endpoints to a projection grid of spacing b. It considers signed differences through ceil(min(ST,2A)/b) steps. The center range shrinks for larger endpoint differences. A chord between true endpoints a and z approximates an otherwise arbitrary Lipschitz trajectory at fraction u. Writing its error as the weighted sum of differences from a and z proves

    |f(uT) − [(1−u)a + uz]| ≤ 2 ST u(1−u).

A tent with equal endpoints attains ST/2 in the middle if radius permits. There is no assumption of a small second derivative. The current per-section calculation already uses this u dependence, endpoint and projection rounding, within-section motion and a global cap. The global moving-rate residual uses b + min(ST/2,2A) + S times half the maximum section duration. Stationary geometry needs only b/2. The [native calculation](../../../_appraisal/oscillator/Astra-6.3/geometry.md) shows a 393.216 s word growing from 21 paths, 6,379 centers and 32 rows at 0.18 Hz/s to 43, 12,825 and 64 at 0.4 Hz/s. The same word rejects 0.8 Hz/s. The 851.968 s word rejects 0.4. Admission is not communication performance.

### A possible refinement using endpoint separation

For exact endpoints a,z and t between 0 and T the reachable interval is exactly

    lo(t) = max(−A, a−St, z−S(T−t))
    hi(t) = min( A, a+St, z+S(T−t)).

Any point in the interval can be connected to the endpoints by straight segments meeting the stated bounds. With D=ST>0 and Δ=z−a, feasibility requires |Δ|≤D. Ignoring the radius clip, the upper envelope switches at u=(1+Δ/D)/2. Subtracting the chord there gives the peak upward error. The lower envelope switches at (1−Δ/D)/2 and gives the same magnitude. Therefore a uniform bound conditional on the endpoint difference is

    E(Δ) = (D² − Δ²)/(2D).

For D=0 both true endpoints coincide and the shape error is zero. Equal endpoints preserve the full tent cost. A path that consumes the entire budget getting from one endpoint to the other is forced straight.

For rounded endpoints with errors ≤b/2, the smallest possible |Δ| is at least max(0,|Δ_grid|−b). If that lower bound exceeds D the pair is infeasible. Otherwise evaluate E there and intersect it with the existing u-dependent chord bound. Retain the rounding, radius, clock and section motion terms. Equivalently propagate the two uncertain endpoint intervals directly to each section midpoint and find the greatest distance to its actual projected frequency. Add S times the half-section length to cover the section. This second construction can exploit radius clipping and asymmetric rounding.

| Absolute endpoint difference in projection bins | 0 or 1 | 10 | 18 | 20 | 21 |
|---|---:|---:|---:|---:|---:|
| Conditional maximum shape error, Hz | 78.65 | 62.94 | 22.58 | 8.61 | 1.05 |

[Theory output](../../../_appraisal/oscillator/Astra-6.3/bounds.txt). Here T=393.216 s, unexpanded S=0.4 Hz/s, c=100 ppm and b=7.8125 Hz. These are shape terms before rounding and within-section motion. They do not replace the planner's residual. Keeping a single worst-case width across all paths yields **no improvement** because equal endpoints remain. Grouping paths by width might reduce work or noise on steep chords, but bookkeeping, irregular GPU access, overlap and changed null statistics could erase the gain. Endpoint pruning by measured evidence would additionally require a reliable uncertainty set and recovery strategy. This is a candidate, without a claimed speed or sensitivity gain.

### A received repeat separated by L

Under exact waveform and time alignment, conjugating one received copy removes the common constant frequency from the **frequency difference**, leaving a fixed phase factor. Its magnitude cancels in an ideal coherent correlation. For the continuous component

    δf(t) = f(t+L) − f(t)
    |δf| ≤ min(2A, S|L|)
    |δf(t+h)−δf(t)| ≤ min(2S|h|, 2S|L|, 4A).

The second line sizes a relative-frequency search, the third controls change during a comparison. For a linear ramp δf is constant. For two arbitrarily moving sections it can itself slew at 2S. At 0.4 Hz/s across a 30 s lag the relative interval can reach ±12 Hz even with a much larger static search. Over a 10 s coherent comparison at that lag, a fixed relative bin can still face ±4 Hz motion around its midpoint. A rectangular coherent aperture with **constant** residual q loses power by the factor sinc²(qT), using sinc(v)=sin(πv)/(πv). A spacing 0.5/T gives at most 0.25 cycles of grid error and about 0.91 dB worst loss in that limited model. This grid calculation does not cover a moving residual.

The [earlier Matrix history study](../../algorithms-matrixModem/Sol-6.2/received-history-drift.md) and [Moose's repeated-symbol approach](https://calhoun.nps.edu/bitstream/handle/10945/62145/Moose_Technique_for_Orthogonal_Frequency.pdf?sequence=1) give useful precedents. A raw repeat comparison also multiplies the two noises. Common frequency cancellation cannot undo time dilation, dropped samples, inconsistent reset phases, fading, or an unrelated message. Matching may still require a delay and clock search. A known template can be preferable. A detected relative peak alone does not establish payload, absolute frequency, identity or physical completion.

### Prediction through a gap

From a last reliable point estimate with frequency error e₀, allow e₀+SL after L seconds, intersected with the original radius around nominal. The integrated phase prediction error can grow by e₀L+SL²/2 **cycles** in addition to starting phase error. For e₀=0.01 Hz, S=0.03 Hz/s and L=30 s this is already 13.8 cycles. A reasonably narrow frequency corridor can coexist with complete uncertainty about phase wraps. A known step budget adds to future frequency after the step. A phase reset can destroy coherent history even when the frequency immediately returns to its old value. Grouping isolated fragments noncoherently costs sensitivity but can be preferable to forcing continuity.

## Other implementable hypotheses

1. **Multiscale increments.** Calibrate a maximum change M(h) over physical lag, after separating measurement noise and specifying an observation bandwidth. Always include the independent 2A cap. If valid inequalities hold at all times, splitting h into subintervals gives M(h) ≤ M(h₁)+M(h₂) for a tight supremum. A proposed set of upper bounds can therefore be tightened by the cheapest valid decomposition. For chord error use (1−u)M(uT)+uM((1−u)T). For repeats use M(L) and within-aperture change up to 2M(h). Tabulated quantiles do not automatically satisfy simultaneous hard inequalities. Sparse empirical lags require a defensible interpolation or a residual short-scale bound.
2. **Thermal state and events.** Fit offset versus local temperatures, lag states, direction of travel and power history. Keep switching events explicit. A two-node model might exchange heat between case and resonator while heat input depends on duty and cooling conductance on fan state. A frequency correction proportional to a temperature derivative can shift at an airflow change. Solve from prehistory, not a room-temperature initialization on every word. Sensor access at the remote transmitter is generally unavailable. Use such states to generate challenges or priors, retaining a broader receiver search.
3. **Search by reachable sections.** A time-frequency dynamic program can link adjacent feasible cells, retaining multiple alternatives through fades, or a bounded smoother can rank physical hypotheses. A frequency-only path sum loses phase information. Adding phase, delay and oscillator control states raises cost. A Gaussian filter cannot certify a hard bound under unmodeled relocks. Widening after poor scores spends time, changes false-alarm opportunity and can lose earlier samples. Preserve the full declared hypothesis family until measurements support a narrower contract.
4. **Separate slow frequency and residual phase.** Choose a filter with documented response and delay. Keep the exact residual phase and evaluate its loss on each coherent section and repeat. Check recombination against measured phase, including steps. Filtering may make a rate look small while leaving destructive residuals. The [paired-data counterexample](../../../_appraisal/oscillator/Astra-6.3/README.md#relative-phase) shows the converse as well. Fast apparent rates can cost very little at HF over short integrations.

These alternatives are compatible in part. Simpler methods may outperform them. Qualification would compare complete detection and false decisions per opportunity, timing recovery, noise and overlap charges, work, memory and deadline misses on the same unseen trajectories. Geometry alone does not decide between them. [Proposed test protocol](../../../_appraisal/oscillator/Astra-6.3/protocol.md).
