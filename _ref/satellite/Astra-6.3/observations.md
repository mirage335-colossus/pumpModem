# What measurements can tell us about the orbit and the frequency plan

This chapter considers the beacon, a returned signal and other users as sources of information. It separates the ability to predict a frequency at one station from the ability to recover a satellite orbit that predicts for other stations and later passes. Those are different claims. The equations below are first-order engineering models, and the numerical examples are calculations unless identified as measurements. No satellite observation or transmission was performed for this study.

For a receive-only path from frequency measurements to candidate orbital elements, see [passive orbit estimation](passive-orbit-estimation.md). The [measured replay](passive-replay.md#measured-vhf-replay) uses published observations collected by another team.

## Measurement model

Let $c=299\,792\,458\ \mathrm{m/s}$, let $\rho_j$ be the geometric distance from station $j$ to the satellite, and let $\dot\rho_j>0$ mean recession. The one-way geometric frequency change at frequency $f$ is approximately $-f\dot\rho_j/c$. In a common frame, $\dot\rho_j=\hat{\boldsymbol\rho}_j\cdot(\mathbf v_s-\mathbf v_j)$. A rotating ground station has nonzero inertial velocity. Use consistent epochs and light-time conventions when the required precision warrants it.

A measured beacon carrier at station $j$ can be written

$$
z_{B,j}(t)=f_B-\frac{f_B}{c}\dot\rho_j(t)
+b_B(t)+b_{R,j}(t)+p_{B,j}(t)+\epsilon_j(t).
$$

Here $f_B$ is nominal, $b_B$ is spacecraft transmitter frequency error in Hz, $b_{R,j}$ is the receiver's signed frequency-reading error in Hz, $p$ collects propagation and other modeled frequency effects, and $\epsilon$ is measurement error. This sign convention defines $b_R$ as the error in reported RF frequency, which may have the opposite sign to the receiver local oscillator error. If the radio is retuned, reconstruct RF from the actual dial/LO, sideband and audio offset at the sample epoch. A command timestamp is not necessarily the tuning epoch. A frequency estimate measured over a window represents an average or fit over that window, not necessarily the instantaneous value at its start.

For a frequency-translating linear transponder, let $f_U,f_D$ be nominal uplink and downlink centers, $s=+1$ for noninverting translation and $s=-1$ for inversion. Write its satellite-frame mapping as

$$
f_{D,\mathrm{sat}}=f_D+s(f_{U,\mathrm{sat}}-f_U)+b_T.
$$

If transmitter $A$ sends nominal $f_U+x$ with actual error $b_{T,A}$, and station $B$ receives, the first-order frequency, omitting products of small errors, is

$$
z_{A\to B}\simeq f_D+s x
-\frac{s f_U}{c}\dot\rho_A
-\frac{f_D}{c}\dot\rho_B
+s b_{T,A}+b_T+b_{R,B}+p_{A\to B}+\epsilon.
$$

The uplink and downlink rates refer to their respective legs at the relevant events. $b_T$ is the net translation error in Hz. A separate beacon does not in general measure $b_T$. A known coherent relationship, common reference and appropriate calibration would be needed to use it that way. A frequency-translating bent pipe has unit magnitude spectral slope in this model, whereas a coherent turnaround system can have a different frequency ratio. Verify the actual spacecraft architecture before applying either model.

For a same-station return, with approximately equal leg rates, the geometric term becomes $-[s f_U+f_D]\dot\rho/c$. With inversion and $f_D>f_U$, it is $-(f_D-f_U)\dot\rho/c$. For separated stations, their rates do not cancel this way. The measured self-return also contains transmitter, receiver and translator error. Even a perfect self-return fit does not identify the frequency error at a distant recipient. The [ECSS ranging standard](https://ecss.nl/wp-content/uploads/standards/ecss-e/ECSS-E-ST-50-02C31July2008.pdf), Annex C, explains coherent integrated Doppler for a different architecture. The [NASA DSN Doppler description](https://pds-geosciences.wustl.edu/radiosciencedocs/urn-nasa-pds-radiosci_documentation/dsn_810-005/dsn_810-005.2019-07-17.pdf#page=368) distinguishes one-, two- and three-way tracking and coherent turnaround. Neither establishes that a particular amateur transponder has a coherent ranging channel.

## Observability and the distinction between corrections

A single frequency observation constrains one scalar combination. At one instant, it cannot determine six orbital state components plus transmitter, receiver and translation errors. For a short arc, a time shift can be almost indistinguishable from a constant frequency offset. Define the timing correction $\delta t$ so the true geometric frequency curve is approximately $d(t+\delta t)$. Then the residual model is

$$
r(t)\simeq b_0+b_1(t-t_0)+\dot d(t)\delta t+\epsilon(t).
$$

The columns of the design matrix are $1,t-t_0,\dot d(t)$. If $\dot d$ is nearly constant on the observed arc, the timing and offset columns are nearly collinear. If it is nearly linear, adding $b_1$ can absorb much of the timing signature as well. More samples of the same short arc do not supply missing geometric diversity. A longer arc, another station, another pass, an independent reference or an informative prior can help. None guarantees identifiability in every geometry.

For a general orbit correction $\delta\mathbf x_0$, propagate the state transition matrix $\Phi(t,t_0)$ and linearize the predicted observation as

$$
r_k\simeq H_{x,k}\Phi(t_k,t_0)\delta\mathbf x_0+
H_{b,k}\delta\mathbf b+\epsilon_k.
$$

The frequency Jacobian includes line-of-sight changes from position error as well as velocity error. Along-track error often looks like a time shift locally, but radial and cross-track errors, force-model error, maneuvers and observation bias need not. A one-number correction fitted to a pass should be labeled a local curve correction until independently validated as an orbital correction. Its uncertainty should be propagated beyond the fitted arc, allowing for model mismatch. Inspect the whitened Jacobian's singular values, parameter correlations and predicted frequency uncertainty. Regularize with defensible priors, use QR or SVD for weak directions, and report what remains prior-dominated. An apparently precise least-squares solution can be an artifact of assumptions about clocks or process noise.

For a numerical scale, at 435 MHz a 1 Hz one-way error corresponds to about 0.689 m/s in radial velocity. A 1 ppm frequency-reference error is 435 Hz. If the local geometric curve changes at 160 Hz/s, a 0.1 s time error produces about 16 Hz residual. These are conversion examples and do not imply that an observed residual came from the orbit. At closest approach the curvature can help distinguish time shift from offset, but the two signatures may remain strongly correlated over a short word.

## Evidence from published work

The following studies give different levels of support. Their reported accuracy metrics are not interchangeable.

| Study and access | What was tested | Result and limits |
| --- | --- | --- |
| [Sakamoto and Yoneyama, 2012, original paper](https://www.jstage.jst.go.jp/article/tastj/10/ists28/10_Pf_9/_pdf), full text | CUTE-1 at 436.8375 MHz, eight passes over seven days in December 2010 at Tohoku University, 2,300 retained points. A 10-element Yagi, IC-910D and external 10 MHz OCXO were used. Weak and low-elevation data and points more than 10 Hz from a local fit were removed. A separate SPRITE-SAT experiment used a 2.4 m dish at 2.285 GHz, six passes over roughly five days and 457 retained observations. | For CUTE-1, the overlap analysis reports maximum azimuth difference 4.42 degrees for two-pass fits and 0.26 degrees for five-pass fits, with maximum position difference 188 km and 3.9 km respectively in Fig. 4. These are comparisons among overlapping fitted solutions, with shared observations, and are not independent absolute orbit errors. The study reports a maximum 37 km for the S-band experiment. Different targets, geometry and data retention prevent attributing the difference to frequency alone. The carrier was estimated per pass, averaging −1,676 Hz from nominal for CUTE-1 with 17.6 Hz standard deviation. This is not an IC-7100 accuracy guarantee. |
| [Gunther, Moon and Swenson, AMOS 2022](https://amostech.com/TechnicalPapers/2022/Poster/Gunther.pdf), full conference paper | SGP4/TLE parameters fitted to a Doppler-related signal metric, using simulated truth from a randomly selected public TLE and uniform perturbations. Tested 1, 3, 5 and 7 ground sites with 1, 3 and 5 passes, 30 trials. | The authors report substantial simulated improvements with geometric or temporal diversity, approaching zero range error with five sites or passes in their setup. The truth and estimator share SGP4, and the paper's metric is range error. This is evidence for a mechanism under a matched model, not a field demonstration of a new orbit or a universal five-station requirement. A low Doppler residual alone does not prove correct six-dimensional state. |
| [Deng et al., Remote Sensing 2024](https://www.mdpi.com/2072-4292/16/5/912), full text | Single station at Beihang University, two Iridium NEXT satellites 42807 and 43927. Coarse search uses public design constraints, then multi-pass Doppler association and least squares with a constant relative frequency offset. | The paper reports orbit differences within 1 km and 1 m/s relative to TLE-derived states. The authors explicitly state that the high-precision Iridium orbit was not public, so these are not independent truth errors. Two positioning experiments used subsequent-pass observations. A stable ground clock and approximately constant frequency offset were assumed. This does not establish a day-ahead amateur-transponder frequency bound. |
| [Lei et al., Sensors 2026, Adaptive Weighting-Based Multi-Station Doppler Orbit Determination](https://www.mdpi.com/1424-8220/26/18/5932), full text | Three reference stations in the Beijing region, about 39–55 km apart, plus a user station. Of 92 passes for 42 repeatedly observed Iridium NEXT satellites, 84 were retained. Mean arc 11.43 min, sampling interval 4.32 s, mean observation-to-TLE age 13.83 h. | In 500 overlapping 10 min user-position trials, 2D RMSE was 115.51 m with TLE, 54.80 m with equal weighting, 49.20 m with prior weighting and 41.30 m with adaptive weighting. Subsequent user-station Doppler residual RMS was 3.19, 2.70 and 2.27 Hz for the three fitted methods. User observations were excluded from OD, but trials overlapped by 33.8% on average. The paper did not validate absolute orbit against independent precise truth. Regional network, Iridium signal and consecutive passes limit transfer to a different satellite or long forecast. |
| [VO-52 amateur observation, 2012](https://www.qsl.net/kp4md/doppler.htm), operator report | One near-overhead pass in California, 9 September 2012. A transverter and SDR recorded a beacon at three quoted epochs with switched antennas. | Reported 145,864,400 Hz at 25 degrees, 145,861,450 Hz near 89 degrees and 145,858,100 Hz at the horizon. The author assumed near closest approach represented the true beacon frequency. This illustrates a measurable curve and antenna sensitivity changes, but supplies no calibrated frequency reference, independent orbit truth or uncertainty distribution. |

The CUTE-1 study is especially relevant to the proposed station because its UHF measurements used an amateur transceiver and sound card. Its external reference, antenna gain, filtering and multi-pass processing are material differences from a bare omnidirectional IC-7100. The observed frequency offset in that study is a reminder to fit nuisance terms. The comparison also shows why residuals from adjacent overlapping fits should not be described as absolute orbit accuracy.

The multi-station studies are complementary. The AMOS simulation permits known model truth and controlled diversity. The Iridium experiment has real measurements and an independent user-station observation stream, yet no independent precise orbit. Their results support testing diversity and nuisance-state estimation. They do not establish that a volunteer network can furnish a 2 Hz amateur beacon correction, nor that an orbit fit will improve the next pass under space-weather disturbances.

## Route 2 — receive a beacon

A beacon is passive at the user station and can support identification, clock checks and a local frequency correction if its carrier, availability and reference are known. First verify whether it is continuous wave, modulation with recoverable carrier, or a frequency-hopping or frequency-unstable signal. A telemetry tone or narrowband spectral peak may be offset by data and filtering. Decode a known identity if possible, and preserve timestamps, integration interval, RF tuning history, signal quality and uncertainty.

A predicted beacon curve subtracted from the observation yields a mixture of geometric error, beacon oscillator error, receiver error and propagation. A constant residual alone cannot distinguish them. A beacon and transponder may share a reference, have separate oscillators or have different temperature coefficients. A beacon measurement must not be assumed to identify the transponder offset. A measured relationship can be modeled conditionally using simultaneous observations of known downlink carriers and a calibrated receiver. Recheck over thermal cycles, eclipse transitions, frequency modes and after resets.

Possible estimators include a robust constant offset over a short interval, offset plus slope, a constrained time shift with offset, or an orbit correction with nuisance clocks. Compare their held-out frequency errors and future prediction errors. Disable correction if the beacon is absent, misidentified or inconsistent. If a beacon is only receivable near the middle of a pass, extrapolation into the low-elevation ends can be particularly uncertain. More elaborate dynamics may be useful with multiple well-separated arcs and calibrated references.

## Sharing observations

A historical precedent for sharing a compact correction comes from satellite laser ranging. The [14th International Laser Ranging Workshop proceedings](https://ilrs.dgfi.tum.de/lw14/docs/lw14_full.pdf#page=559), printed p. 543 and following, describe exchanging tracking status and an apparent time bias among up to about ten mostly European stations. The time bias assumed an along-track error. Laser ranging directly measures range, with a different instrument and error model from one-way RF Doppler. The precedent supports the utility of a compact shared correction for acquisition, while leaving its RF accuracy and transfer distance unproven. A later [ILRS research resources review](https://pmc.ncbi.nlm.nih.gov/articles/PMC6999755/) reports that the introduction of consolidated prediction format displaced earlier time-bias and drag-function products. Only the indexed abstract or search excerpt was accessible for that review in this study.

For simultaneous beacon observations referred to the same satellite emission epoch, differencing stations gives approximately

$$
z_{B,i}-z_{B,j}\simeq-\frac{f_B}{c}(\dot\rho_i-\dot\rho_j)
+b_{R,i}-b_{R,j}+p_{B,i}-p_{B,j}+\epsilon_i-\epsilon_j.
$$

The common transmitter error cancels under the stated alignment. Receiver errors do not. Aligning only by receive time can leave a residual if the signal changes rapidly or if propagation delays differ. Nearby stations have similar lines of sight, so differencing can suppress much of the geometric signal as well. Independent station clocks and sufficiently different viewing geometry matter. Compare the noise covariance before and after differencing, especially when all differences share a reference station.

The [QO-100 oscillator measurement by Estévez, 2020](https://destevez.net/2020/04/wiggles-in-the-qo-100-local-oscillator/) used a GPS-disciplined reference and a known uplinked BPSK beacon, and reported oscillations attributed to the transponder LO. This is a single operator's measurement of a geostationary transponder with a ground-origin beacon. It illustrates why an uplinked reference that actually traverses the transponder differs from an independent onboard beacon. It does not establish the same behavior on a low-orbit spacecraft.

A cooperative report can carry raw observations or a fitted correction. Raw observations preserve the ability to refit with a different orbit model and clock assumptions, at the cost of more data and calibration metadata. A scalar time bias is compact but only transferable when the along-track approximation is adequate. A full state correction needs a covariance and frame, and may be underdetermined. Compare the three on held-out stations. Do not assume a local frequency offset transfers to another station.

## Route 3 — observe a returned transmission

A returned signal through a linear transponder is a three-way Doppler observation in the tracking convention when different ground stations transmit and receive. It still has two radio propagation legs. A same-station two-leg observation combines both propagation legs, the translation error and local radio errors. A narrow carrier estimates frequency, and a suitably timed known waveform can in principle estimate delay. Neither automatically produces range to the spacecraft.

A pure carrier phase has an unknown cycle count and oscillator phase. The integral of frequency residual gives phase change, which measures changes in path only if phase continuity and references are controlled. A wideband timed signal can estimate total delay, with resolution of order $1/B$ seconds for bandwidth $B$, subject to waveform ambiguity and signal-to-noise ratio. For a calibrated same-station round trip in vacuum, range resolution is of order $c/(2B)$. A 2.4 kHz example gives roughly 62 km resolution by this scale. Sub-resolution estimation is possible at high SNR with known waveforms, while absolute accuracy is limited by clock offsets, equipment delay, transponder group delay and multipath. A periodic FSK sequence can have severe delay ambiguities. This estimate is a bandwidth scale, not a claim that the modem performs ranging.

A conventional amateur linear transponder is not necessarily a phase-coherent turnaround device with a known transponder delay. The IC-7100 is half duplex, and a short LEO echo can arrive while it is still transmitting or recovering. A separate receiver or suitable simultaneous receive chain would be needed for ordinary self-monitoring. Verify isolation, time references, receiver protection and actual latency before considering any experiment. Transmission requires appropriate authorization, operator rules and coordination. A probe consumes shared power and bandwidth. No sounding experiment is necessary to assess passive prediction first.

A self-return can be useful as a local loop calibration of the combined path, especially if the transmitted frequency and receiving reference are independently known. It can estimate a transponder residual after subtracting both modeled legs, but only under those assumptions. For a distant recipient use its own predicted downlink geometry. A single self-return cannot separate all errors. If a second receiving station measures the same transmission, differencing can remove common transmitter and translator terms to first order, provided the samples refer to the same transmission and satellite state. Receiver reference differences and distinct downlink propagation remain. Time synchronization and signal association are essential.

### When would another observation actually be worth its airtime?

A possible strategy is to test the **change in uncertainty of a later prediction** before considering any extra emission. For an explanatory scalar case let $Y$ be a future frequency residual at the intended remote station, $Z$ a possible return measurement, both centered under the current forecast. The best linear adjustment from a single observation is $\mathrm{Cov}(Y,Z)Z/\mathrm{Var}(Z)$. Expanding the mean-square error after that adjustment gives

$$
\mathrm{Var}(Y\!-\!\widehat Y)=\mathrm{Var}(Y)(1-\rho_{YZ}^2).
$$

Here the variance of $Z$ includes local clocks, measurement noise, unshared propagation and translation uncertainty. The formula is an algebraic projection with a specified joint second moment, with no guaranteed distribution or knowledge of the true correlation. At a prior standard deviation of 30 Hz, correlations 0.2 and 0.9 give about 29.4 and 13.1 Hz respectively. A perfectly clear return can still be of little value at a distant station tomorrow. A measurement common to two hypotheses can leave an important ambiguity unresolved.

Estimate the covariance by perturbing the shared orbit, station clocks and spacecraft model together, propagating to both epochs, then checking calibration on later passes. Condition on existing information before valuing a second observation. Nearly redundant adjacent measurements can add little. For each proposed interval, compare no update, passive beacon, fresh elements, reusing a permitted ordinary signal, and a separately authorized return. Include probability of actually measuring it, false associations and sustained model errors. A useful criterion is a material increase in the probability of keeping the **whole** upcoming word inside the radio and acquisition bounds, per added second of occupancy, with hard operating and interference limits. If the current forecast already covers it, or unshared errors dominate, the comparison can favor silence. No fixed sounding cadence follows.

After an observation, first update the smallest identifiable quantity, such as a local bias. For a genuine motion update, estimate the state and nuisance terms jointly over diverse arcs, preserve the original elements, propagate the updated uncertainties and evaluate an unseen pass. A drop in the current pass residual alone never justifies replacing future orbit data. Reset or widen the prediction after a mode change or unexplained innovation. The [historical time-shift test](historical-replay.md#reuse-on-subsequent-passes) quantifies the risk of indefinite reuse.

## Route 4 — listen to other users

Other users may transmit at unknown frequencies, change their dial settings, correct Doppler in different ways, or use signals with modulation and suppressed carriers. A spectral ridge can follow the sum of uplink Doppler, translator drift and downlink Doppler. Its unknown uplink frequency adds another constant. A change in that ridge could be a user retune, a moving oscillator, a wrong association or a genuine orbit discrepancy.

A stable, identifiable carrier with a documented frequency and transmit plan could provide a useful observation. Several users might reveal a common downlink drift, but the decomposition into satellite translation and station effects is still ambiguous. Taking differences between simultaneous carriers can suppress common translation and much of the downlink geometry while retaining their differing uplink motions and frequency changes. It can also remove the very common-mode information sought. Reject untracked jumps and separate quality from confidence in the signal's identity. Listening imposes no additional transmission, but recording or sharing third-party content raises privacy, regulatory and operational issues. Store only necessary frequency metadata when permitted.

No published evidence reviewed here establishes that arbitrary amateur SSB users provide a reliable absolute reference. A cooperative pilot with explicit identity, calibrated transmit frequency and timestamp would be a different information source. It also requires coordination and consumes resources. Compare that option with a known beacon or simply using fresh orbital elements and a bounded receiver search.

### One listener, many stations, or many listeners?

For several unrelated users heard at one site, a local first-order residual model is $y_i(t)=c(t)+a_i(t)+n_i(t)$. Here $c$ is the common downlink and translation term in a sufficiently narrow band. Each $a_i$ includes an unknown uplink, tuning policy and modulation bias. Replacing $c$ by $c+h$ and each $a_i$ by $a_i-h$ preserves every observation for any function $h$ allowed by those policies. A median can suppress a few outliers but cannot repair this ambiguity. If many users share a tracking program or retune in response to the same perceived drift, the assumed independent residuals can be highly correlated. A speech centroid can move with phonetics while the radio is stationary. A CW mark can be measured during key-down yet be at a deliberate offset. A narrow digital signal can include deliberate tone changes. Test association and modulation before using any as a reference.

A distinct passive possibility uses **the same satellite output waveform at two receivers**, where permitted. The common transmitted signal, including its unknown modulation, can be compared at the same satellite emission epoch. For complex recordings $u,v$ a simplified cross-ambiguity statistic is

$$
A(\tau,\nu)=\left|\int w(t)\,u(t)\,v^*(t-\tau)\exp(-j2\pi\nu t)\,dt\right| .
$$

The maximum estimates relative delay and frequency under a constant-shift model, up to the chosen argument signs and waveform ambiguities. Predict coarse delays and phase trajectories before combining long records. Relative sample scale, oscillator wander and atmospheric phase can require more parameters. A pure sinusoid has no unique envelope-delay peak. A 2.4 kHz occupied span gives a delay-lobe scale around 417 µs even before channel and noise effects. At 435.64 MHz, a 0.02 ppm relative RF bias means 8.7 Hz, comparable to or larger than some desired residuals. The result can constrain **differential downlink geometry** with calibrated stations. The canceled common terms include the unknown uplink and converter drift, so this does not calibrate the absolute transponder center.

[Weiss, *Aerospace* 13, 944 (2026)](https://www.mdpi.com/2226-4310/13/10/944) develops common-epoch observables and identifiability for two receivers, including an illustrative semi-synthetic replay. Its reduction in dimension assumes a relationship between sampling and RF references that must be checked on a sound-card station. The paper addresses relative receiver synchronization. Reversing the inference to estimate an orbit with uncertain receivers needs additional information. [Ouyang et al., *Electronics* 12, 2151 (2023)](https://www.mdpi.com/2079-9292/12/9/2151) analyze delay and frequency estimation across multiple bands. Their simulations improve delay estimation in the studied case, with little frequency improvement when the temporal span is unchanged. Large occupied span can introduce ambiguous subsidiary peaks. Neither result demonstrates performance on weak SSB traffic through a tumbling amateur spacecraft.

Compare first with a common known beacon, host-generated offline waveform and independent negative recordings. Test whether relative delay or frequency agrees with calibrated reference equipment. Minimize retained content and prefer permitted cooperative signals. A validated pair of sites may be more informative than dozens of uncalibrated voices at one station. The costs are a second station, synchronized overlap, shared data and calibration. They can exceed the cost of simply acquiring over a wider local uncertainty range.

## Candidate update strategies

| Approach | Useful when | Failure or limitation | Discriminator |
| --- | --- | --- | --- |
| Leave the published orbit fixed and estimate local offset | A known carrier is present and the residual is slowly varying | Does not correct a wrong slope or later pass | Held-out residual within and after the observed interval |
| Fit offset, slope and constrained time shift | A sufficiently curved pass arc is available | Strong parameter correlation and extrapolation risk | Singular values, parameter covariance and prediction on an excluded segment |
| Fit orbit and clock nuisance states | Multiple well-calibrated passes or sites exist | Dynamics, prior errors and clock degeneracy can dominate | Independent station and future-pass residuals against the unchanged orbit |
| Update only frequency-plan translation | The transponder is known to be in the same mode and a calibrated reference traverses it | Translation drift may be confused with receiver or uplink error | Simultaneous measurements with independently calibrated references |
| Maintain several hypotheses or reject updates | Steps, maneuvers or incorrect associations occur | False associations and overconfident models can still mislead | Injected step tests, withheld passes and explicit fallback to published elements |
| Obtain better external ephemerides | An operator provides a timely, compatible product | Access, provenance, frame and propagation assumptions matter | Compare as-issued prediction errors at the actual operating horizon |

For a production design, keep raw measurements and provenance separate from estimated states. Record satellite identity, station location and clock source, received RF, nominal reference, frequency units, sideband, mode, timestamps and intervals, uncertainty, retune events and any calibration. A local correction should carry an epoch, valid interval, covariance or conservative envelope and expiry. A proposed orbit correction additionally needs its frame, time scale, model, epoch and reproducible fitting history. Do not silently rewrite a public TLE with a local frequency offset.

## Validation without confusing fit and prediction

Start with passive recorded data and published elements as available at the time of prediction. Freeze an evaluation schedule before fitting. Compare unmodified SGP4, offset-only, offset and slope, constrained time shift and a physically propagated state correction on the same observations. Use chronological held-out arc segments, later passes and, when possible, an independent station. Preserve failures and missing observations, including low-elevation fades and unavailable beacons. Never use future element sets as if they were available when the prediction was issued.

Report frequency residual bias, RMS, quantiles, maximum over a specified interval, drift in Hz/s, covariance coverage and the time to reacquire after a discontinuity. Break results down by pass elevation, age of elements, station clock, band, spacecraft mode and signal quality. Distinguish in-sample fit from future prediction and from message decoding. A receiver trial must separately measure acquisition, false alarms and complete-message success at the residual trajectories actually observed. Independent RF reference or operator ephemeris is needed to claim absolute orbit accuracy. A successful local curve fit alone supports only the local frequency correction.

A robust fit should gate implausible changes, track residual autocorrelation and avoid treating densely sampled estimates as independent. Compare sensitivity to prior strength, window length and outlier handling. Preserve the original plan if a new estimate has poor conditioning or contradicts independent observations. For multi-station updates, validate time and frequency references, station coordinates and satellite identity, and reject conflicting or stale reports. An unknown transponder mode should make the translation correction unavailable until confirmed. None of these methods has been qualified for Matrix Modem in this study.
