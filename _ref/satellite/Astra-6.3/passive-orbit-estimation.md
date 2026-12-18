# Determining orbital elements by passive listening

**What can be recovered?** A time series of received frequencies from an identifiable spacecraft at a known station can support a local orbit estimate. UTC attaches each measurement to the moving geometry. One frequency and the time on a watch do not determine an orbit. Even a long series of arbitrary SSB audio pitches can leave the orbit indeterminate. The easiest useful result may be a correction to tomorrow's listening frequency without any change to the TLE.

Here **passive** means receiving signals already present. Everything below can be attempted offline. No ranging transmission, return through the satellite or contact with the transmitter is required. An orbit fit cannot tell whether a transponder is enabled, where its passband edges have moved or whether a mode is permitted. The [SSB survey](operational-ssb-satellites.md) and [spacecraft notes](spacecraft.md) cover those questions.

| Starting point | First experiment | Defensible output if successful |
|---|---|---|
| Known object and usable elements | Predict at every sample time. Fit frequency offset, then a time displacement. Compare with an orbital phase change. | Station correction, or a restricted element update after validation |
| Stale or disputed elements | Search phase, mean motion and plausible identities before local refinement. Fit several separated passes with different ground tracks. | Ranked candidate orbits, possibly one supported local solution |
| No usable elements, identifiable repeating downlink | Specify physical orbit bounds, collect multiple time-tagged arcs, search both travel directions and orbital periods, then refine. | Candidate mean elements conditional on the search and associations |
| Unknown drifting carrier or other users through a translator | Seek a direct pilot, calibrated additional receiving sites, known modulation or independent angular information. | Sometimes differential observables only. Otherwise keep the recording unassigned. |
| Insufficient timing, tuning or site information | Recover logged settings and calibration or bound the missing quantities. | A residual relative to a stated prediction, or no orbit solution |

Four companion chapters supply the [measurement recipe and record format](passive-measurements.md), [operator instructions with STRF](passive-tools.md), [observational literature and its limits](passive-evidence.md) and [three reproducible calculations](passive-replay.md). The calculations include a restricted example **without an input TLE** and a measured one-station VHF replay. The methods here are options for testing. No live Matrix or IC-7100 orbit acquisition has been demonstrated.

For the preceding discovery problem, follow [one-radio recovery after days or weeks without observations](single-radio-recovery.md). It covers ordinary SSB audio, unknown FT4 callers, bounded scan coverage and the distinction between a portable orbit and an improved local reception forecast.

## Start at the receiver

1. **Choose an observable.** Find a direct beacon, transmitted pilot or repeatable modulation feature. Record why it belongs to this spacecraft, how often it appears, how stable it is within each burst, and whether the beacon has its own frequency reference. Decoded identification or an independently observed pass can help. Record competing objects, including co-launched ones. A transmitter database entry supplies a nominal frequency.
2. **Define the observing station.** Record geodetic latitude, east longitude, ellipsoidal height, datum, antenna site, motion and uncertainties. Map sample number to UTC at the antenna, with sign and bounds for filtering and buffering. Log RF and sample reference behavior separately. Synchronizing the computer display says little about USB latency. An unknown site adds another inverse problem. Start with a surveyed fixed receiver.
3. **Observe both shoulders and the steep part of the pass.** Keep acceptable snippets through approach and recession, gaps, retunes and rejected tracks. Seek additional passes on differing sides of the station and at different elevations. Keep a later pass untouched. A new receiver elsewhere with separate calibration is especially valuable. Overlapping windows at one moment add little geometric diversity.
4. **Recover frequency at the antenna.** For simple USB add the calibrated audio tone to the effective suppressed-carrier dial. For LSB subtract it. Include sign changes in converters, receiver pitch offsets, actual VFO changes, digital mixing, AFC and any previously removed prediction. Wide fixed-frequency IQ can simplify this step. With [IC-7100 audio](ic-7100.md), record each applied dial and exclude uncertain transitions. A narrow filter may lose the signal entirely. Reconstructing a missing track from the prediction and fitting that track would simply return the model.
5. **Preserve the observations before fitting.** Record interval bounds, UTC convention, estimator, nominal frequency, Hz value and uncertainty, the full correction history, hardware state, site, signal and pass identifiers. [Example JSON](passive-measurements.md#proposed-observation-record) and [STRF columns](passive-tools.md#prepare-an-observation-file) serve different purposes. Retain the richer record even when exporting four columns for an operator.
6. **Separate training, choice and verification.** Date the last observation and the last orbit input allowed in the fit. Choose the model and tune thresholds using earlier data. Keep subsequent opportunities, misses and failures for a blind test. With very little data, report an exploratory comparison and reserve future observations for confirmation.

[Oda et al.](https://doi.org/10.2322/stj.7.33) give a real example using a tracked amateur CW beacon. [Deng et al.](https://www.mdpi.com/2072-4292/16/5/912) use multiple passes, a stable pilot and orbit restrictions. [Khairallah and Kassas](https://doi.org/10.1109/TAES.2023.3325797) demonstrate phase-aided tracking with an independent onboard reference. Their clocks, observables and validation targets differ. The [evidence review](passive-evidence.md) explains why none supplies a generic required number of minutes, passes or hertz.

## A calculation an operator can do first

Use an existing orbit or several competing ones. Export predicted direct-carrier shifts $D(t_i)$ in Hz. In a spreadsheet put UTC, observed RF minus nominal, predicted shift, residual $r_i=y_i-D(t_i)$ and local slope $g_i=[D(t_i+h)-D(t_i-h)]/(2h)$ in successive columns. Use seconds for $h$, for example 0.5 s, then halve it to check stability. Use unrounded predictions. For a small shift $\delta$, positive when evaluating the model **later**, fit

$$
r_i \simeq b + g_i\delta,\qquad
\hat\delta=\frac{\sum_i w_i(g_i-\bar g)(r_i-\bar r)}
                  {\sum_i w_i(g_i-\bar g)^2},\qquad
\hat b=\bar r-\hat\delta\bar g.
$$

Bars denote weighted means. Equal quality independent points can use $w_i=1$. For unequal independent errors use inverse variance. A nearly zero denominator means the curve is locally too straight to separate time from offset. Shared errors require the covariance treatment below. This fit uses many slopes and remains usable when an individual slope vanishes.

For illustration, three slopes of −10, −50 and −20 Hz/s with corresponding residuals +8, 0 and +6 Hz give $\delta=+0.20$ s and $b=+10$ Hz. Evaluating the original prediction 0.20 s later and adding 10 Hz fits all three linearized points. A fourth slope of −30 Hz/s predicts a +4 Hz residual. Compare with the actual fourth measurement and with the full nonlinear $D(t+\delta)$ before accepting. For larger shifts scan a bounded interval, remove the weighted mean residual at each trial and refine each plausible minimum.

At mean motion $n$ rev/day the **phase scale** is $360n\delta/86400$ degrees, about +0.01067° for 12.8 rev/day and +0.20 s. This is a starting perturbation to mean anomaly at fixed epoch. Changing mean anomaly moves the spacecraft, while changing the observation time also moves the station and advances all dynamics. Advancing the element epoch with angles unchanged even has the opposite leading effect on phase at fixed UTC. Test the alternatives separately. Do not enter a measured time offset in the TLE epoch field.

## Predict the observable

Use SI here. In the [calculations](calculations/passive_fit.py) position and speed are km and km/s, including $c=299792.458$ km/s. A unit mismatch causes a factor of 1,000. Use two-part times or seconds relative to a nearby epoch. UTC time tags, elapsed SI seconds, the SGP4 epoch convention and UT1 for Earth rotation each need an explicit conversion, especially around leap seconds. Follow the [frame and station recipe](satellite-integration.md). Convert SGP4 TEME states and ground states to a common compatible frame, transforming velocities as well as positions. Include Earth rotation, station motion and Earth orientation to the required accuracy.

For a direct downlink let $t$ denote true reception time, related to the recorded tag by $t=t_{\rm tag}+\tau_0+\dot\tau(t_{\rm tag}-t_*)$ within a calibrated segment. A positive $\tau_0$ means an early tag. For a quick same-time prediction put

$$
\mathbf d=\mathbf r_s-\mathbf r_g,\quad
\rho=\|\mathbf d\|,\quad \mathbf u=\mathbf d/\rho,\quad
\mathbf v=\mathbf v_s-\mathbf v_g,\quad
D=-\frac{F_0}{c}\mathbf u^\mathsf T\mathbf v .
$$

Approach gives positive received shift. For example at 435.605 MHz, recession at 1,000 m/s gives about −1,453 Hz. One hertz corresponds to about 0.688 m/s of radial speed if all the error is geometric. The instantaneous first variation of range rate is

$$
\delta\dot\rho=\mathbf u^\mathsf T\delta\mathbf v+
  \frac{\mathbf v^\mathsf T(I-\mathbf u\mathbf u^\mathsf T)}{\rho}\,\delta\mathbf d .
$$

One observation supplies a scalar combination of position and velocity. A radial displacement along the current ray has no direct first-order effect at fixed relative velocity. Integrating an ideal known Doppler curve yields **range change**, leaving an integration constant. A constant carrier error also creates a spurious range ramp. Orbital dynamics, changed viewpoints and independent measurements provide the additional constraints.

For better precision, solve the light-time equation $t_e=t-\|\mathbf r_g(t)-\mathbf r_s(t_e)\|/c$ by iterating the delay from a same-time guess. Require convergence in the predicted observable. Bring the two states to common inertial axes before differencing positions at different times. With $\mathbf l$ a unit vector **from emitter to receiver**, differentiating gives the vacuum coordinate-time factor

$$
K=\frac{dt_e}{dt}=\frac{1-\mathbf l^\mathsf T\mathbf v_g(t)/c}
                         {1-\mathbf l^\mathsf T\mathbf v_s(t_e)/c},\qquad
y=(F_0+b_s(t_e))K-F_0+b_g(t)+p(t)+\epsilon.
$$

Here $y$ is reconstructed RF minus nominal $F_0$, $b_s$ is transmitter offset, $b_g$ signed receiver reading error, and $p$ is the frequency effect of excess phase along the path. Model propagation delay consistently if it is in the time equation. Do not add its derivative again. Proper-time clock effects require a stated frequency reference. Compare this model with [the complete event model](signal-model.md#keep-the-three-events-separate) at the desired precision.

A phase count over $[t_0,t_1)$ measures a finite interval. With constant $F_0$, delay $L(t)=t-t_e$ and true elapsed time $T$, the geometric shift is $-F_0[L(t_1)-L(t_0)]/T$. Difference small delays directly. Add the integral of $b_s$ over the corresponding emission interval divided by $T$ and the receive-side phase increments in cycles divided by $T$. Account for any difference between indicated and actual gate lengths. For an FFT, chirp fit or weighted phase slope predict the same estimator's response or bound its difference from a midpoint sample. Store holes as holes. Phase continuity can reduce noise until a cycle slip, retune or transmitter reset. Unknown integer turns between bursts are additional hypotheses.

### Which signals can constrain an orbit?

* **Stable but unknown carrier.** If receiver calibration is known and one constant emission frequency is plausible, fit the column $K_i$ multiplying that frequency. With only a small offset and moderate precision, using one additive Hz bias can suffice. Check the omitted product $b_s(K-1)$ against the error budget. Separate transmitter and receiver biases can be almost indistinguishable. Use an external reference, pick an explicit gauge, or estimate a combined bias.
* **Other people's SSB.** For an unconstrained satellite output $F(t_e)$ and any candidate with nonzero $K$, setting $F(t_e)=(f_{\rm observed}(t)-b_g-p)/K$ reproduces the received track. In a translator the unknown uplink, operator tuning, modulation and translator can supply that freedom. No optimizer removes this ambiguity. If a known source and tuning log exist, model both legs, light times and inversion using the [two-leg equations](observations.md#measurement-model).
* **Two or more listening stations.** Align the same transmitted waveform at the same emission epoch. In the ideal calibrated case the received frequency ratio is $K_B/K_A$. With suitable bandwidth, differential delay adds a range difference. [TDOA and FDOA](passive-measurements.md#common-signals-at-two-receivers) explains signs, ambiguities and clock requirements. With a common reference station, difference errors are correlated. For a differencing matrix $D_m$, propagate covariance as $D_m R D_m^\mathsf T$. Avoid counting all pairs as independent. Nearly collocated sites offer little parallax unless also measuring interferometric phase or bearing.
* **Weak geometry.** A near-geostationary carrier may scarcely move relative to oscillator drift. Similar passes, a repeated narrow section of the curve, a mobile observer with unrecorded motion, severe [ionospheric effects](ionosphere.md) or thermal drift correlated with eclipse can defeat a plausible fit. Seek a longer arc, angles, other sites or an operator ephemeris. Do not infer an orbit from silence outside the receiving window.

## Initialize a search

### Known or stale elements

Validate the [input record](tle-and-omm.md), object, transmitter and epoch. Save the original. Start with unchanged elements and simple corrections. Search progressively wider **time or phase** offsets if the pass is displaced. For separated passes consider joint changes in phase and mean motion. To first order the phase change at elapsed days $d$ is $\Delta u_0+360d\,\Delta n$. If the inferred phase displacements from two passes are $a_1,a_2$ in degrees, each plausible integer $k$ gives a trial $\Delta n=(a_2-a_1+360k)/(360(d_2-d_1))$ in rev/day. These are seeds. Nodal precession, Earth rotation and eccentricity mean that equal-looking passes need not occur an integer number of revolutions apart.

Search competing satellites and epochs independently. Freeze any prior covariance and bounds before evaluating the test data. If the prior may be wrong by many revolutions, a single local optimizer and a tight prior can return a precise-looking answer in the wrong basin. Check neighboring integer choices and widen the search as a sensitivity test. A maneuver can invalidate any smooth bridge between arcs.

### No usable element set

One implementable approach is to search **mean elements directly**. The [worked initial search](calculations/passive_initial.py) uses a constrained, nearly circular, inclined LEO family. Its known inputs include station, time, signal association, plausible inclination and mean-motion ranges. No archived orbit enters this search.

1. Choose an epoch inside the first observed arc. Transform the site to geocentric latitude $\phi$ and inertial longitude $\lambda$ at that instant. For each trial inclination $i$, a circular orbit overhead would satisfy $\sin u=\sin\phi/\sin i$, where here $u$ approximates mean argument of latitude. Try both branches $u$ and $\pi-u$ with $\Omega=\lambda-\operatorname{atan2}(\cos i\sin u,\cos u)$. This approximation proposes two travel directions. A site poleward of the orbit can still hear it. In that case seed around the latitude extrema or search a wider node grid.
2. Vary the node for off-center passes. With the unit ascending-node vector $\mathbf P=(\cos\Omega,\sin\Omega,0)$ and in-plane transverse vector $\mathbf Q=(-\sin\Omega\cos i,\cos\Omega\cos i,\sin i)$, project the station onto that plane. Try phases near $\operatorname{atan2}(\mathbf r_g\cdot\mathbf Q,\mathbf r_g\cdot\mathbf P)$ and vary the phase for a partly observed pass. If reception may have been near a limb, broaden this grid substantially.
3. Grid period or mean motion and plausible eccentricity components. Use $n\simeq(86400/2\pi)\sqrt{\mu/a^3}$ only to translate a physical semimajor-axis range to rough search bounds. A step $\Delta n$ changes phase by about $360\Delta n\,d$ degrees after $d$ days. Choose resolution and overlapping local search radii accordingly. Propagate trial means with SGP4 at actual timestamps. Score sparse points across *all training arcs* after fitting justified nuisance terms. Keep many distinct minima including alternative revolution counts. Recheck with denser or shifted grids.
4. Refine each start using all accepted training points and the estimator below. Check the horizon, orbital feasibility, station masks, remaining aliases and the next predicted pass. Preserve alternatives that cannot yet be separated. The highest-ranked coarse grid point failed in the [worked case](passive-replay.md#an-initial-orbit-without-an-input-tle). A single starting point would have lost the solution.

For a wider family, another option starts in **Cartesian state space**. At one anchor and a trial emission frequency plus receiver correction, derive a first-order radial rate $v_r=-c\,y_{\rm corrected}/F_0$. Sample azimuth, elevation and positive range. Rotate the local ray $\mathbf u$ and two perpendicular unit vectors $\mathbf e_1,\mathbf e_2$ into inertial axes. Sample two transverse speed components $s_1,s_2$ and construct

$$
\mathbf r=\mathbf r_g+\rho\mathbf u,\qquad
\mathbf v=\mathbf v_g+v_r\mathbf u+s_1\mathbf e_1+s_2\mathbf e_2 .
$$

This is a same-time initializer. Sample uncertainty in radial rate and clock too. For a bound Earth satellite require specific energy $E=v^2/2-\mu/r<0$, compute $a=-\mu/(2E)$, $\mathbf H=\mathbf r\times\mathbf v$ and $e=\sqrt{1+2E\|\mathbf H\|^2/\mu^2}$. Exclude impossible perigees $a(1-e)$ and apply independently justified inclination, apogee and visibility bounds. Handle rounding near zero and invalid or nearly radial trajectories. Convert survivors to approximate SGP4 mean elements as described [below](#export-and-verify). Rank with the same frequency likelihood. Approximate two-body screening can discard the right solution if gates ignore perturbations or station uncertainty.

This higher-dimensional search can be expensive. Use several resolutions, stratified samples or a population search with disclosed coverage, and test recovery of injected orbits **outside** the nominal family. If no physically justified bounds exist, report the explored families and unresolved alternatives. A known coarse bearing, simultaneous second site or precise ephemeris can be more valuable than more optimization. [Deng's restricted search](https://www.mdpi.com/2072-4292/16/5/912) and [STRF's templates](passive-tools.md#starting-without-a-usable-seed) are other approaches. Neither establishes unconstrained global uniqueness.

## Differential correction in software

[Kelso's explanation](https://celestrak.org/columns/v01n06/) introduces differential correction. [Vallado and Crawford, AIAA 2008-6770](https://www.agi.com/getmedia/39407050-3825-45bc-b794-23e09397a8ad/SGP4-Orbit-Determination.pdf?ext=.pdf) discuss SGP4 orbit determination, data types, conditioning and fitting ephemerides. [Paulet and Cazabonne, 2021](https://conference.sdo.esoc.esa.int/proceedings/sdc8/paper/10/SDC8-paper10.pdf) describe TLE-based estimation in Orekit. These provide methods. The radio observation model, selection effects and clock constraints still have to be supplied.

### Parameterization

Fix one epoch $t_0$ for an optimization. With a recent prior the original epoch often avoids an initial conversion. For a fresh fit a central epoch often reduces the correlation of phase with mean motion. Use unwrapped local variables and normalize only at the propagator boundary. For an inclined, nearly circular LEO a possible six-vector is

$$
q=(u_0,n,i,\Omega,h,k),\qquad
u_0=M+\omega,\quad h=e\cos\omega,\quad k=e\sin\omega.
$$

Recover $e=\operatorname{hypot}(h,k)$, $\omega=\operatorname{atan2}(k,h)$ and $M=u_0-\omega$ modulo one turn. At exact circularity choose a documented reference perigee and preserve the sum. Near an equatorial orbit the node is also ill-defined. Use a nonsingular longitude and inclination-vector chart, modified equinoctial elements with an appropriate prograde or retrograde convention, or a Cartesian fit with a separate mean-element conversion. Inspect the propagator around small eccentricity, near its regime boundaries and near decay. Do not extrapolate the LEO test programs to deep-space objects.

Fit $q=q_0+S z$ with diagonal physical scales $S$ or a full prior factor. The example uses degrees for $u_0,i,\Omega$, rev/day for $n$ and dimensionless $h,k$. Trigonometric functions and SGP4 initialization use radians. The ordinary TLE mean motion in rad/min is $n\pi/720$. Reinitialize the entire propagator for every trial, including changes to drag. Keep gravity constants, operation mode, conversion routines and time inputs identical across comparisons. A TLE has no supplied covariance. A diagonal regularizer is an assumption unless independently estimated.

Try nested models on training/selection data. Include the unchanged orbit, constant frequency offset, offset plus clock displacement, displacement with drift, phase, phase with mean motion, then larger subsets. Add plane and eccentricity changes only where geometry supports them. A prior held exact on some elements can force their errors into others. Check sensitivity by allowing those elements to move. Estimate $B^*$ only with enough arc length and independently validated predictive benefit, ideally across changing drag conditions. Mean motion, clock rate, drag and a small maneuver can imitate one another on short arcs. Do not fit the two printed mean-motion derivative fields to change ordinary SGP4 predictions. See [field conventions](tle-and-omm.md#one-record-all-the-way-through).

### Objective and nuisance terms

Let $y$ contain the measurements, $d(z,\theta)$ the predicted geometric and known corrections, $\theta$ any nonlinear clock or other state, and $A(z,\theta)\beta$ the linear nuisance model. A single receiver on one stable channel might have an intercept and a slope centered on the pass, another experiment a shared calibrated reference plus a satellite-specific offset. A freely varying offset per sample removes all frequency information. Independent slopes per short burst can have almost the same effect. Include clock priors from calibration and avoid simultaneously fixing a quantity and counting its uncertainty twice.

A possible Gaussian objective, with $R=LL^\mathsf T$ the observation covariance and $x=(z,\theta,\beta)$, is

$$
\left\|L^{-1}\{y-d-A\beta\}\right\|^2+
\left\|P^{-1/2}(x-x_{\rm prior})\right\|^2 .
$$

Use triangular solves, with prior rows only for constrained directions. The first term can include correlations from a shared oscillator and overlapping samples. A calibration offset explicitly in $x$ should not also enter $R$ as an independent full variance on every point. For observation noise plus uncertain timing, a scalar linearized variance contribution is $\dot D_i^2\sigma_t^2$ for independent jitter. A common timing error instead contributes the matrix $\sigma_t^2\mathbf g\mathbf g^\mathsf T$ with $g_i=\dot D_i$. A measured constant offset can be a state with a prior.

For fixed nonlinear variables, whiten the design and right-hand side together. Include any prior rows involving $\beta$ in this inner solve. With full rank $L^{-1}A=QR$ (here $R$ in the QR factorization is triangular), $v=L^{-1}(y-d)$ and no nuisance prior, solve $R\hat\beta=Q^\mathsf Tv$. The residual for the outer fit is $v-Q(Q^\mathsf Tv)$ plus nonlinear prior rows. Use pivoting or SVD if rank is doubtful. This is the linear elimination in [Golub and Pereyra's variable projection method](https://doi.org/10.1137/0710036). Recompute the design, projection and nuisance solution at each perturbation if the columns depend on the orbit. A frequency times $K$ is one example.

One possible implementation outline follows.

```text
split observations by cutoff and keep associations and calibration versions
for each allowed object, direction, cycle count and initial orbit:
    for each supported parameter subset:
        at each trial, including both sides of each derivative:
            construct fresh mean elements and propagate at actual sample times
            reject invalid states, incoherent frame or wrong signal geometry
            predict each interval and its calibrated nuisance design in Hz
            whiten within continuous segments, profile the linear terms
            return projected data residual and separately labeled prior residual
        take bounded trust-region steps, recompute residuals on accepted trials
        record status, bound hits, data singular vectors, competing minima
        check orbit plausibility, sensitivity to outliers, priors and arc deletion
retain viable alternatives based on training and separate model-selection data
freeze all parameters, nuisance forecasts, criteria and input issue times
propagate serialized candidates, score future passes and each baseline identically
report a local correction, candidate elements with limits, or no solution
```

A central difference column for the whitened residual $r$ is $[r(z+\eta e_j)-r(z-\eta e_j)]/(2\eta)$. Compare step sizes and each column's scale. Use one-sided derivatives or another chart at bounds. Never round through text during differencing. Use a QR/SVD or trust-region solver, scale step and gradient tolerances, set evaluation limits and log the actual termination reason. An invalid state is not a zero residual. Check propagation status, finite values, physical bounds, coverage and convergence after every fit. Isolated bad points may justify robust losses or an iterated reweighted fit. Recompute the inner weighted fit as weights change. Keep and inspect original residuals, associations, exclusions and failure rates. A wrong spacecraft or a clock step can be internally consistent across a whole arc.

### Observability and uncertainty

Inspect the singular values and right singular vectors of the **whitened data Jacobian after nuisance projection**, with units and scaling recorded. Include free clock directions or project their local derivatives too. Inspect it separately from the prior-augmented matrix. A prior can fill a null space. A very small singular value indicates a combination to which the data respond weakly at those scales. Estimate how many independent measurements the frequency bins actually support. Test alternative identities, global minima, receiver offsets and cycle counts even when every local singular value is large.

For one well-constrained mode with a defensible local noise model, a linearized covariance in the full free coordinates is approximately $(J^\mathsf TJ+P^{-1})^{-1}$ for whitened data Jacobian $J$. Compute using factors. Marginalize the nuisance coordinates, or recover their correlations from the joint system. Do not label zeroed inverse singular values as zero uncertainty in discarded directions. For future frequency, timing, elevation or station visibility, push the joint covariance through the corresponding derivative, add independent forecast and process errors, and check by nonlinear propagation of plausible samples. Retain distinct modes separately. A conditional covariance omits wrong associations and model error.

Check correlation and coverage by whole pass, station and day. Bootstrap independent blocks only where there are enough such blocks. Try leave-one-pass-out, calibration changes, a clock reset, a different orbit family and a deliberately wrong satellite. Vary time horizon, masks, drag, maneuvers, terrain, multipath and oscillator drift. Inspect residuals versus UTC, elevation, Doppler slope, oscillator temperature and retune time. A discontinuity can justify splitting an arc, with an explicit reason. Quiet intervals and logged missed opportunities belong in the availability assessment. With too little evidence for a calibrated interval, report sensitivity and competing predictions instead of a confidence percentage.

## Export and verify

1. **Choose the product.** A local $b,\delta,\dot\delta$ record needs station, signal, receiver, sign, reference time, original element hash and expiry. Never convert a fitted station frequency into orbital motion by convention. A local mean-element candidate additionally needs the epoch, parameter chart and units, covariance or supported directions, prior, free and fixed fields, propagator version, identity confidence and every observation/calibration revision.
2. **Convert a state when necessary.** A state at an epoch includes short-period terms. For an external state estimate transform position and velocity to the expected frame and time first. Use a tested inverse SGP4 mean-element method, or solve for $q$ minimizing the weighted differences of SGP4 position and velocity from the state at that epoch. One initialization converts the state to two-body elements, treats them only as a trial, and iterates the six mean coordinates until repropagation reproduces the state to a stated tolerance. Check equivalent angle branches, units, convergence, uniqueness and the wider trajectory. A single state cannot independently determine drag. For a state history, sample the useful arc, fit weighted position and velocity differences across it, account for correlations and inspect departures from SGP4. Refine against the actual radio measurements once initialized. Avoid counting a derived state and the same observations as independent evidence.
3. **If changing epoch**, propagate the old candidate to the new date, invert or fit a short sampled trajectory there, then refit against the original observations at their unmodified dates. Evaluate the change over the entire fit and forecast interval. Editing only epoch changes the motion seen at a fixed time. Keeping the original epoch for a restricted update can avoid this conversion.
4. **Serialize separately.** Use the [field table, angles, exponent conventions and checksums](tle-and-omm.md#one-record-all-the-way-through). Keep full precision internally. Normalize angles including any printed 360° carry, day and year rounding. Use supported identifiers only. Doppler cannot supply a catalog number, international designator, classification, absolute revolution count or official element-set sequence. For an unidentified object keep a separate local identifier and numeric candidate. Use an explicitly private template only when a library requires it. Do not masquerade as an issued product. Keep fitted clock and frequency states in the accompanying record. Keep the provider data immutable.
5. **Read back the actual bytes.** Independently validate 69-column framing, both IDs, checksum, year, derivative scaling, $B^*$, angular ranges and orbital feasibility. Reinitialize from the printed record. Compare signed shifts, pass times, look angles, position and velocity against full precision at epoch, observation times and forecast horizon. Test a second propagator and frame path where possible. The [existing Gpredict comparison](tracking-comparison.md) covers particular published inputs. The new fits have only a same-library round trip. Quantify serialization loss separately from measurement residuals and prediction errors.
6. **Issue a bounded finding.** Keep training and holdout metrics, opportunity count, correction scope, allowed prediction age and rollback path. A file that parses is a transport test. Require evidence for each intended use before adopting a fit.

## Deciding whether Data Pump could use it

For each evaluation cutoff freeze the input data then compare an unchanged TLE, a calibrated local correction, constrained updates, a full fit and any better orbit product **available by that cutoff**. Score every candidate on identical future observations without refitting bias on the test pass. Report signed bias, median and high-quantile absolute error, peak, residual slope, pass timing and fraction of required time inside the usable filter. Break out 1, 6, 24, 48 and 72 hour forecasts where data permit. State empty bins and sensitivity to selection. Scores after measuring a new pass offset answer a different acquisition question. For a transferable orbit claim use another site or independently timed position/velocity truth and a second signal where possible.

At a time sample let $B$ be the validated flat receiver width, $W$ the required signal width, $G$ a per-edge guard and $C$ the remaining acquisition range in Hz. For a centered allocation the available two-sided residual magnitude is at most $\min(C,(B-W)/2-G)$. Include off-center placement, drift within the word, retune settling and uncertainty on **both** legs for a relayed page. A negative margin cannot be repaired by a better estimate of center. See [filter containment](satellite-tab.md#when-could-fixed-dials-and-moving-audio-suffice) and [Matrix receiver limits](matrix-receiver.md). Verify actual reception and completion separately. A one-way beacon RMS cannot certify a relayed link.

A possible satellite tab could show issued elements and a **local candidate** side by side, color separate predicted tracks by source, show the valid time interval, station, timing and oscillator corrections, locked fields and next discriminating pass. Keep an unmodified fallback. Quarantine ambiguous, out-of-family or expired fits. A user preview should show the change to future tracking before any selection. Keep radio transmission disabled in observation mode. A future implementation could use a native batch solver behind the [existing Data Pump interfaces](satellite-integration.md#existing-data-pump-boundaries), an external offline tool with a reviewed import, or just better catalog inputs. A sequential filter may help as valid new observations arrive, provided it carries state and process covariance, gates innovations, handles gaps and restarts after invalidation. It cannot represent widely separated aliases with one Gaussian. Compare these choices on identical held-out passes and complete receiver workload before choosing one.
