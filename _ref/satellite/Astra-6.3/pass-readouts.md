# Reading raw Doppler uncertainty and controlling an uplink

**Forecast update, 25 December 2026.** The [archive replay](forecast-aging.md)
replaces the universal age scenario below for supported orbits and adds
a separate projected station contribution. The earlier scenario remains
the generic sensitivity comparison.

**Uplink rule history.** The [mode-specific amplifier model](transponder-budget.md#how-automatic-drive-is-chosen) superseded the initial 4 W EIRP at 1,000 km example below. The [22 December mean demand calculation](automatic-demand.md) then replaced the earlier LEO drive targets and common 10 W EIRP cap. Under the [current station policy](ic7100-power.md#station-output-at-the-minimum-setting), values through 4 W specify a ceiling or declare effective output at the first step. **Auto** permits drive up to 100% with a gain-dependent floor. The independent orbital comparisons still apply.

20 December 2026, Cedar Park local date. This implementation note accompanies the [orbital evidence review](orbit-forecasts.md), [whole-window sensitivity checks](pass-deficit.md), [IC-7100 register study](ic7100-power.md) and [station clock](station-time.md). These are provisional models for an offline station. Their numerical precision should not be confused with the accuracy of a physical prediction.

## What the list can say about an uncorrected orbit

A raw two-line element set supplies no orbit covariance. For a particular location, time and nominal satellite downlink frequency, the receive Doppler difference of two forecasts is approximately

```
absolute difference in Hz = downlink Hz × |range rate A − range rate B| / 299792.458
```

Range rates are in km/s, with positive speed indicating recession. The comparison uses the same site at the same UTC. A phase displacement is applied to the orbit with Earth rotation accounted for at the observation time, using the same [native propagator and phase adjustment](../../../src/satellite/recovery.cpp) as the receiver. It is evaluated at the upcoming common culmination, or now for a continuous or already descending common window. If there is no shared path, it uses the next local culmination or now. The **High** countdown can refer to a different, higher pass.

- **Fit** compares the original TLE with a currently supported local direct-reference fit at that instant. It estimates what raw tracking would miss if that fit held. It says nothing about remaining uncertainty after applying the fit. The estimate omits the oscillator intercept. Local FT-derived listening adjustments do not modify this quantity. They cannot be attributed uniquely to orbital phase.
- **Orb ~** is an engineering scenario used when the direct comparison is unavailable or expired. Assume one kilometre along track at epoch plus one kilometre for every absolute day from the TLE epoch. Convert distance to seconds with the orbital period and a circular speed approximation at the predicted radius. Use the larger absolute change in RX Doppler from the two opposite displacements. The [implementation](../../../include/datapump/satellite/orbit_error.hpp) propagates both alternatives. It does not claim to find a worst case between them. The same heuristic is especially uncertain on a near-geostationary orbit where inclination, longitude drift and station keeping can dominate.
- **<1 Hz** means the modeled difference is below the display step. It does not imply sub-hertz reception. Neither comparison includes station radius, remote uplink, oscillator drift, timing error, ionosphere, transponder drift or other orbital dimensions. Location-induced RX and TX changes remain separate in the pass pane. These labels have no effect on synchronization or transmit permission.

The distance growth is a stated reference scenario chosen to expose geometry and age. It is **not** a standard deviation, a measured drift of these spacecraft or a published universal accuracy law. A common phase offset near culmination can move the predicted Doppler much more than the same offset at low elevation. Order-of-magnitude checks for 2 km along track, 7.5 km/s orbital speed and an overhead straight-line pass give a time shift near 0.27 s. At 1,000 km closest range the first derivative of radial speed is about 0.056 km/s². The resulting first-order changes are about 22 Hz at 435 MHz and 7.3 Hz at 146 MHz. The program uses the orbit geometry, not these overhead approximations.

[Riesing's ISS-deployed CubeSat study](https://digitalcommons.usu.edu/smallsat/2015/all2015/58/) reports considerably larger errors in a particular deployment. [Kovář and colleagues](https://doi.org/10.3390/s22082902) found dependence on orbital geometry as well as age in another object. [Constant and colleagues](https://doi.org/10.3389/fspas.2026.1819037) examine severe storm effects on drag and prediction. The [evidence review](orbit-forecasts.md) gives scope and limitations. A better estimator could stratify predictions by satellite, pass geometry and element age and evaluate signed frequency residuals on later independent passes. Only held-out coverage against a suitable time and frequency reference could support percentile labels. No such population calibration is assumed here.

## Legacy pass start and receive Doppler

23 December 2026. The [Legacy lists](../../../src/gui/legacy/satellite_passes.cpp)
estimate the remaining timing and RX frequency uncertainty **around the
trajectory in use**. A large difference between the raw and corrected
orbits can coexist with a small remaining error. The Matrix comparison
above answers a different question.

The [pass calculation](../../../src/satellite/passes.cpp) uses the same
1 km plus 1 km/day scenario for uncalibrated elements. For timing it
perturbs orbital phase in both directions, retaining Earth rotation at
the observation time. It solves for the rising crossing of the selected
elevation under both signs of the [station disk's elevation allowance](../../../src/satellite/region.cpp)
and takes the largest absolute change. A missing bracket, including a
pass that may disappear at the cutoff, gets a dash. A continuous pass
has no rise. A correction can expire during a pass. Each event uses the
trajectory applicable to that part of the forecast.

At culmination, compare the two displaced range rates with the nominal
rate at **the same UTC**. Add the local disk's range-rate allowance for
each alternative, then take the larger result. For LEO the calculation
uses the conservative speed fallback for both raw and time-warped
trajectories so that enabling a fitted rate does not by itself change
the station allowance. For GEO it preserves the low Earth-fixed speed.
Convert to hertz at the receive RF. Auto's combined AO-7 row takes the
larger compatible value. In the absence of a distinct pass peak use
current geometry. Display values round outward to 0.1 s and 1 Hz.

### When beacon evidence can narrow the estimates

The [native recovery calculation](../../../src/satellite/recovery.cpp)
uses the [independent-pass validation procedure](spacing-grids-and-corrections.md).
For a current correction with sufficient direct measurements, linearize
the predicted received frequency in two coordinates, phase at validation
and phase accumulated over the observation span. Both have units of
seconds. The columns of the derivative matrix use symmetric half-second
steps in these coordinates. Subtract each column's mean to project out
a constant frequency offset, following the [passive estimation argument](passive-orbit-estimation.md).
An unknown receiver or spacecraft offset must not masquerade as timing
information.

With centered derivative matrix J and N measurements, use G = JᵀJ/N.
Take E as the largest of the training RMS, the individual later-pass
RMS values using the frozen intercept, and half a 7.8125 Hz bin. Each
axis allowance is E times the square root of the corresponding diagonal
of G⁻¹. Divide the second allowance by the time span to obtain rate
uncertainty. This tests sensitivity to an RMS perturbation of the
observed curves. It gives no independent-sample bonus for dense FFT
peaks on one pass. Reject ill-conditioned geometry and failed later
checks. An unchanged incumbent may be rechecked on newer complete arcs
as older ones leave the six-pass history. Its validation time stays fixed.

At the event, allow the larger of one kilometre converted to phase and
the measured phase allowance, plus elapsed time times the rate allowance
and the 1 km/day growth scenario. Also allow the direct contribution of
rate error to Doppler at the approximate orbital speed. Missing support
falls back to the element-age allowance around the available correction.
Neither the residual ellipse nor the chosen floors have calibrated
coverage probabilities. Unmodeled drag, cross-track errors, maneuvers,
timing, changing oscillators and uplink errors can all exceed these
numbers. A local phase fit leaves the TLE itself unchanged.

The [Legacy regression](../../../tests/test_satellite_legacy.cpp) starts
40 days after the bundled RS-44 epoch, with a five-mile Cedar Park radius.
It supplies moving synthetic RF over five passes with a −2,600 Hz
intercept, a two-second phase shift and a rate of 10⁻⁶ s/s. The next
window changed from ±10.4 s and ±147 Hz to ±5.5 s and ±63 Hz with this
element set. Actual errors against the held-back synthetic trajectory
also decreased. This isolates the observation-to-forecast path. No
receiver noise, missed captures or live RF were involved in this case.
The [geometry checks](../../../tests/test_satellite_passes.cpp) separately
exercise disappearing passes, station radius, expiry and continuous GEO.

## Initial uplink control and its limits

For a linearly operating transmitter, incident power flux at a given range scales approximately as conducted power times net directional gain divided by range squared. The [automatic policy](../../../include/datapump/satellite/uplink.hpp) uses this dependence in the direction that reduces power on closer passes. The illustrative LEO reference is 4 W EIRP at 1,000 km. The EIRP target also has a 10 W ceiling on distant paths. With range in kilometres and net gain in dBi,

```
target EIRP = min(10, 4 × (range / 1000)²) W
target conducted power = min(operator setting, 4 W, target EIRP / 10^(gain / 10))
```

The 4 W conducted ceiling was part of that initial policy. The 1,000 km, 4 W EIRP and 10 W distant cap are engineering choices. They keep a nominal 0 dBi path at 1,000 km ten decibels below the planning model's 40 W example. They are unrelated to the measured linear input threshold of an individual spacecraft. The [FUNcube operator guidance](https://funcube.org.uk/tag/amateur-radio/) gives a maximum of 5 W into a 7 dBi antenna, about 25 W EIRP. That is a useful check on the scale of the LEO ceiling for AO-73 alone. It cannot establish a safe operating point for a weak uplink into another transponder or a crowded pass.

At 500 km the LEO target is 1 W EIRP. A 0 dBi 144 MHz link requests 2% of 50 W. On 430 MHz the largest permitted whole percentage of 35 W is 2%, nominally 0.70 W. A 6 dBi antenna moves the 500 km target below 0.26 W conducted, which is below a 1% setting on either band. Automatic control reports this case and does not round up. A station with a measured attenuator, converter or calibrated lower drive may use Manual dials. Negative net gain can include feed loss, antenna pattern, mismatch or an external attenuator. Under that earlier policy it could not override the operator's lower limit or the 4 W conducted ceiling. Mismatch protection, automatic level control and external amplification can change the actual relationship between a radio setting and EIRP.

QO-100 requires an external microwave chain. Its separate illustrative target is 100 W EIRP at 38,000 km, scaled by range squared. The radio command addresses the exciter's actual IF band when supported. Enter net gain including conversion gain or loss for a meaningful estimate. Saturation and any independent amplifier control remain unknown. [AMSAT-DL operating guidance](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/) requires monitoring and limits downlink strength relative to the reference beacons. A fixed EIRP estimate cannot implement that comparison.

The planner takes the lowest sampled setting over the remaining pass, including refined closest approach, before assigning a train. In automatic live operation a fresh acknowledged TX-band setting is required at start. The nominal value stays fixed through playback, including noise. Frequency tracking can continue without changing power or swapping VFOs while the application is transmitting. Collected FT messages, missed decodes and apparent lack of a return never command a power increase. Receive-only observations of other users cannot establish the linearity of one's own uplink or the available shared headroom.

The required next evidence for a physically calibrated controller would be per-band forward-power measurements at the relevant SSB USB audio levels and percentage steps, with the actual waveform and full transmit chain, followed by independent return-level observations where appropriate. No physical output or overload protection is certified by the native fake-radio checks. The [radio study](ic7100-power.md) separates register readback from metered power.
