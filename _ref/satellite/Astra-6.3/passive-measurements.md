# Passive measurements for orbit estimation

This chapter specifies a possible path from received samples to observations for an orbit fit. It assumes a satellite signal can be associated with a known spacecraft and the station position and clock can be characterized. The [estimator design](passive-orbit-estimation.md) and [evidence review](passive-evidence.md) describe what these measurements can constrain. The [clock study](clocks-and-stability.md) and [radio study](ic-7100.md) describe the station limitations. The illustrative records and calculations below require validation on the intended radio.

## What the receiver measures

A receiver produces samples relative to its oscillator and sample clock. A frequency estimate has an interval, a reference frequency and a sign convention. A nominal beacon frequency alone supplies none of those calibrations. For a known direct beacon, let positive range rate mean recession. At first order the expected received frequency is

$$
f_{\mathrm{rx}}(t)\simeq f_{\mathrm{emit}}(t_e)
\left(1-\frac{\dot\rho(t)}{c}\right)+p(t).
$$

Here $t$ is reception time, $t_e$ is the retarded emission time, $\rho$ is the station to spacecraft range, and $p$ is a modeled propagation contribution in hertz. A frequency reading can include receiver reference error and time-tag error. The [two-event model](signal-model.md#keep-the-three-events-separate) gives a more precise frequency factor and explains the common-time approximation.

A linear transponder carries the uplink frequency and its motion into the received signal. An unknown uplink or intentional retuning can imitate orbital Doppler. The [two-leg model](observations.md#measurement-model) separates the terms. Treat a received relay as a two-leg observation only if the uplink location, frequency history and transponder mapping are known or jointly modeled with justified uncertainty. A direct beacon and a relayed voice signal are different kinds of observations. A downlink beacon oscillator may be independent of the translator.

| Signal | Possible observation | Important limits |
|---|---|---|
| Unmodulated carrier or pilot | Complex phase or frequency over a continuous interval | Confusing adjacent signals, oscillator drift, fades and phase slips can dominate |
| CW beacon | Frequency from keyed on-segments | Key edges and off intervals break the phase model. Verify whether the transmitter is phase continuous |
| FSK | Jointly fit known tones and their symbol sequence, or measure a known pilot | Mark/space switches and unknown symbols bias a spectral centroid. Track symbol timing and tone spacing separately |
| PSK | Remove known modulation with a preamble or a qualified carrier estimator | Phase reversals and slips create large apparent frequency errors. Preserve ambiguity and failed lock intervals |
| SSB voice or unknown relay traffic | Occasionally a stable pilot or well-identified spectral feature | Speech centroid is not carrier frequency. An unknown suppressed carrier, uplink tuning and spectral inversion prevent an automatic absolute frequency reading |

The [ITU satellite monitoring report](https://www.itu.int/en/ITU-R/space/addInformation/R-REP-SM.2424-2018-PDF-E.pdf) discusses differing signal types and reference signals. Its geolocation examples have different geometries and goals. [Sakamoto and Yoneyama](https://www.jstage.jst.go.jp/article/tastj/10/ists28/10_Pf_9/_pdf) provide a real low-cost ground-station Doppler study with explicit filtering and calibration assumptions. Their equipment and retained measurements do not establish the precision of this station.

## Reconstruct RF from the actual chain

For an ordinary SSB path without an external converter, write $\sigma=+1$ for USB and $\sigma=-1$ for LSB. Let $f_d$ be the actual suppressed-carrier dial frequency and $f_a$ the positive physical audio frequency. Then $f_{\mathrm{RF}}=f_d+\sigma f_a$. The effective dial may differ from the commanded one. Where a converter is present, use the documented map $f_{\mathrm{RF}}=f_{\mathrm{LO}}+s f_{\mathrm{IF}}$ with $s=+1$ or $-1$, then compose it with the sideband map. Multiple conversion stages require composition of their signed maps.

If an audio estimator reports $\hat f_a$ using nominal sample rate $F_s$, and the actual rate is $F_s(1+y_s)$, use $f_a=(1+y_s)\hat f_a$. If the dial calibration is expressed as actual minus indicated $b_d$, then the no-converter expression is

$$
\hat f_{\mathrm{RF}}=f_{d,\mathrm{indicated}}+b_d+
\sigma(1+y_s)\hat f_a.
$$

Define the signs of every calibration correction. A receiver LO error may have the opposite sign from a reported RF error. Complex IQ frequency can be signed, while ordinary real audio cannot distinguish the two sides of zero without sideband metadata. Check the conversion with two known unequal tones. For a sampled complex IF with known mixing sign the analogous map is $f_{\mathrm{RF}}=f_{\mathrm{LO,actual}}+s(1+y_s)\hat f_{\mathrm{IF}}$.

For example, an indicated USB dial of 435,639,000 Hz and a measured 1,040 Hz audio tone give 435,640,040 Hz if both calibrations are zero. An LSB dial of 435,641,000 Hz with 960 Hz audio gives the same RF. An actual dial 8 Hz above indicated gives 435,640,048 Hz in both cases. A +20 ppm sample-rate error adds 0.0208 Hz for the USB example and subtracts 0.0192 Hz for the LSB example. These are hypothetical values. Verify actual filter and reference offsets independently.

Retain the original dial, mode, effective LO, conversion sense, sample rate, sample counter and correction history. Record requested and applied retunes separately. A rig command acknowledgement does not date the first settled sample. Exclude the uncertain transition and reacquire the tone. If software already removed a predicted Doppler curve, retain its exact phase or frequency history and sign, then reverse it once when producing the raw observable. If that history is absent, retain a residual-only observation with its model identifier.

## Estimate frequency on a dated interval

For complex samples $z_n$ at times $t_n$ relative to the interval midpoint, a single-tone model is

$$
z_n=A\exp\{i[2\pi(f t_n+\tfrac12\dot f t_n^2)]\}+w_n.
$$

The complex amplitude $A$ includes initial phase. $f$ is frequency at the midpoint and $\dot f$ is local slope in Hz/s. Select a bounded frequency and slope grid from the capture bandwidth and predicted slew. For each candidate form

$$
Q(f,\dot f)=\left|\sum_n w_n^{(a)} z_n
 e^{-i2\pi(f t_n+\dot f t_n^2/2)}\right|^2,
$$

where $w_n^{(a)}$ is a specified taper or weighting. Use a coarse FFT for the zero-slope case, or dechirp over the slope grid before FFT. Refine promising peaks by local search, retaining alternative peaks and the objective shape. With constant noise variance and a rectangular window this is a concentrated likelihood for an unknown complex amplitude. Colored noise needs whitening or an explicit noise covariance. Tapering changes the likelihood and the effective averaging response.

[Rife and Boorstyn, 1974](https://doi.org/10.1109/TIT.1974.1055282) analyze single-tone maximum likelihood and threshold behavior. [Kay, 1989](https://digitalcommons.uri.edu/ele_facpubs/1387/) describes a computationally cheaper estimator for a complex sinusoid in white Gaussian noise, with performance near maximum likelihood at moderately high SNR. Both models require qualification for fading, interference and modulated signals. Zero padding interpolates a spectral grid and supplies no additional observations.

For strong continuous signals an alternative is to unwrap phase $\phi_n$ in radians, remove the predicted phase and fit a weighted line or quadratic. With a line fit, $\hat f=\sum w_n(t_n-\bar t)(\phi_n-\bar\phi)/(2\pi\sum w_n(t_n-\bar t)^2)$, with weighted means. For a quadratic fit, the linear coefficient divided by $2\pi$ is the midpoint frequency and the quadratic coefficient divided by $\pi$ is the slope. Reject or split on phase slips. Adjacent-sample phase differences have an ambiguity modulo the sample rate. A coarse frequency prediction can resolve it only if its error is sufficiently small. At low SNR unwrap can fail by whole cycles. A phase-locked loop can be useful after acquisition, but its loop bandwidth and delays affect the recorded frequency trace.

For the ideal complex sinusoid with independent circular Gaussian noise, per-sample SNR $\gamma=|A|^2/E|w_n|^2$, $N$ uniformly spaced samples, spacing $\Delta$ and unknown phase, a frequency Cramér–Rao bound is

$$
\operatorname{var}(\hat f)\ge
\frac{6}{(2\pi)^2\gamma\Delta^2 N(N^2-1)}.
$$

This bound assumes the correct model and a locally unbiased estimator. It is not a reliable error bar for a low-SNR peak selection, colored noise, drift or unmodeled modulation. Estimating slope changes the information matrix. Check repeated injections with realistic fades, interference and oscillator drift. Compare predicted uncertainties with empirical errors and retained false peaks.

A phase-count observation over $[t_0,t_1)$ is $(\phi(t_1)-\phi(t_0))/(2\pi(t_1-t_0))$ when phase is unambiguous. For a varying frequency it measures the interval average $\bar f=(t_1-t_0)^{-1}\int_{t_0}^{t_1} f(t)\,dt$. A linear ramp averages to the midpoint value. Curvature creates a midpoint discrepancy of approximately $f''(t_m)T^2/24$ for a smooth curve and rectangular interval of length $T$. A fitted phase slope or tapered peak has a different effective weighting. Retain the estimator and window so the orbit model can predict the same observable. [NIST frequency stability guidance](https://tf.nist.gov/phase/Properties/one.htm) explains phase-to-frequency averaging and counter dead time.

Longer windows improve ideal precision while increasing sensitivity to curvature, drift, fading and loss of phase lock. For a linear frequency change $\dot f$, a constant-frequency tone accumulates a phase curvature of $\pi\dot f(T/2)^2$ at a window edge relative to its midpoint tangent. At 100 Hz/s and $T=0.2$ s this is about 3.14 radians. Shorten the window or fit a slope. Use a fine search around the predicted curve and retain the residual search range. Do not interpret a peak that lands on its search boundary as a precise measurement.

## Date and calibrate the samples

Use a sample counter and a mapping from counter to UTC. If $n_0$ has UTC $t_0$ and actual sample rate $F_s(1+y_s)$, the nominal affine map is $t(n)=t_0+(n-n_0)/(F_s(1+y_s))$. Record the uncertainty in $t_0$ and $y_s$, their validity interval and any discontinuities. A USB delivery timestamp includes buffering and operating-system delays. It cannot alone identify the RF sample epoch. Include group delay, timestamp reference plane and converter delays when relevant. Preserve raw timing evidence and distinguish measured calibration from assumed bounds.

A 0.1 s time error at 100 Hz/s contributes 10 Hz of modeled frequency error. A 1 ppm RF reference error at 435.64 MHz contributes about 436 Hz. At 1,040 Hz audio the same fractional sample-rate error contributes about 0.001 Hz. The RF and audio references need separate calibration unless their relationship has been established. A UTC clock step, retune, dropped block or restarted sound device starts a new continuous segment. Report a gap instead of interpolating it into a precise observation.

Overlapping windows share samples. If a frequency estimate is a linear weighted sum of independent phase errors, the covariance of two estimates follows from the products of their weights at shared samples. Real phase and oscillator noise can be correlated over much longer times. Estimate covariance from independent calibration or residual blocks, use nonoverlapping observations or whiten with an appropriate covariance model. Nonoverlapping windows can still share oscillator bias. [NIST guidance on overlapping samples](https://tf.nist.gov/phase/Properties/six.htm) explains why overlap changes the effective statistical information. Preserve systematic calibration uncertainty as a shared nuisance state or covariance, avoiding repeated independent weighting.

Monitor peak-to-background ratio, second-best peak, residual phase, amplitude and continuity. Select thresholds using injected signals and negative recordings. Record the reason for a rejection. A persistent neighboring interferer can produce a smooth but incorrect track. Test alternative associations across passes and retain ambiguity when their likelihoods are comparable. A robust fit can reduce isolated outliers while leaving systematic errors intact.

## Common signals at two receivers

For the same direct emission observed by stations A and B, frequency differencing can reduce a common transmitter offset. The first-order difference is $z_B-z_A\simeq -(f/c)(\dot\rho_B-\dot\rho_A)+(b_{R,B}-b_{R,A})$ plus propagation and residual transmitter terms. Align the same emission epoch. A drifting transmitter evaluated at different emission times does not cancel perfectly. Differences also discard common information. Independent frequency references and a calibrated difference are needed.

A time difference of arrival uses a common identifiable waveform. With reception times $t_A,t_B$ for the same emission, $\Delta t=t_B-t_A\simeq(\rho_B-\rho_A)/c$ plus clock and propagation terms. At high precision solve both retarded paths. Clock offsets and group delays enter directly. If the emitted waveform is unknown, cross-correlate simultaneous complex recordings across trial delay and frequency offset. One convention is

$$
C(\tau,\nu)=\sum_n z_A[n]z_B^*[n+\tau F_s]e^{-i2\pi\nu n/F_s}.
$$

With this convention, if $z_B(t+\tau_0)=z_A(t)e^{i2\pi d t}$, the ideal peak is at $\tau=\tau_0,\nu=-d$ for a waveform with a unique delay peak. Thus a positive B-minus-A frequency offset gives a negative $\nu$ in this formula.

Use interpolation for fractional delays, specify the sign with a synthetic test and apply common sample-rate and frequency conventions. This formula treats delay and frequency offset as constant over the window. For high slew, dechirp or fit a time-varying model. Pure tones have ambiguous delay, periodic signals have repeated peaks and narrow bandwidth limits delay resolution. A relayed signal must be the same emission and same transponder output at both sites. Shared satellite translation errors can cancel partly, while independent receiver errors remain. [Clements et al.](https://radionavlab.ae.utexas.edu/wp-content/uploads/2023/05/clements-direct-geolocation.pdf) describe common-epoch delay and frequency differences and ambiguity functions in a different satellite geolocation geometry. The equations here reverse the unknown and known locations for a satellite orbit fit. Validate the resulting model independently.

## Proposed observation record

The following fields could be serialized as a versioned local record. Preserve raw samples or a permitted reference to them when possible. Fields marked unknown remain unknown. Names are illustrative and do not imply a Data Pump interface exists.

| Field | Meaning |
|---|---|
| `object_id`, `signal_id`, `signal_type` | Catalog identity, specific beacon or relay and association evidence |
| `station_id`, `site_revision` | Position, datum, height, velocity if moving and uncertainty |
| `segment_id`, `sample_start`, `sample_end_exclusive` | Continuous sample interval and clock mapping reference |
| `utc_start`, `utc_end`, `time_uncertainty_s` | Reception interval in UTC and dating uncertainty |
| `observable`, `value`, `units`, `reference_plane` | Absolute RF Hz, residual Hz with model ID, or a differential quantity with station pair |
| `dial_hz`, `sideband`, `lo_hz`, `conversion_sense` | Applied settings and explicit signed map through the chain |
| `calibration_id`, `sample_rate_error`, `rf_correction_hz` | Calibration, sign, validity and uncertainty |
| `estimator`, `window`, `quality`, `sigma_hz` | Fit method, response, diagnostics and statistical uncertainty |
| `covariance_group`, `raw_reference`, `processing_revision` | Correlation, provenance and reproducibility |
| `status`, `reason` | Accepted, ambiguous, rejected or missing with explanation |

A hypothetical row has `object_id=44909`, `signal_id=example-beacon`, `station_id=site-B`, `segment_id=rx-1`, UTC interval 2020-05-01T16:36:13.000Z to 16:36:13.200Z, USB dial 435,639,000 Hz, audio 1,040 Hz, zero assumed calibration, and `observable=absolute_rf_hz` with value 435,640,040. Its midpoint is 16:36:13.100Z. An illustrative 2 Hz standard deviation would be an assumption requiring calibration. The example signal and observation are synthetic. They do not describe RS-44's actual beacon frequency or a measurement made on that date.

One possible JSON encoding of that row follows. Referenced records would carry the station coordinates, reference calibration and sample-counter to UTC mapping. The 2 Hz value is an illustrative statistical standard deviation and does not include shared calibration uncertainty.

```json
{
  "version": 1,
  "object_id": 44909,
  "signal_id": "example-beacon",
  "signal_type": "direct_beacon",
  "station_id": "site-B",
  "site_revision": "site-B-1",
  "segment_id": "rx-1",
  "sample_start": 960000,
  "sample_end_exclusive": 969600,
  "sample_rate_hz": 48000,
  "utc_start": "2020-05-01T16:36:13.000Z",
  "utc_end": "2020-05-01T16:36:13.200Z",
  "time_uncertainty_s": null,
  "observable": "absolute_rf_hz",
  "value": 435640040,
  "units": "Hz",
  "reference_plane": "antenna_rf",
  "dial_hz": 435639000,
  "sideband": "USB",
  "lo_hz": null,
  "conversion_sense": null,
  "audio_hz": 1040,
  "calibration_id": "assumed-zero-example",
  "sample_rate_error": 0,
  "rf_correction_hz": 0,
  "estimator": "midpoint_chirp_fit",
  "window": "rectangular",
  "quality": null,
  "sigma_hz": 2,
  "covariance_group": "example-rx-reference",
  "raw_reference": null,
  "processing_revision": "example-1",
  "status": "synthetic",
  "reason": "Illustration only"
}
```

Here `sample_rate_error` is a dimensionless fractional rate and `rf_correction_hz` is actual minus indicated dial frequency. The example assumes no external converter. The interval spans 9,600 samples at the nominal 48 kHz. An operational importer would require valid calibration and timing references before using a row as an absolute observation. Missing uncertainty remains unknown.

Before fitting, verify identity, time order, interval and units, sample continuity, calibration validity and the uniqueness of the selected signal. Keep source records immutable. Fit the predicted frequency averaged over the actual estimator interval when midpoint error is significant. Compare held-out measurements using the same observation definition. A successful fit can still be dominated by clock or transmitter nuisance terms.
