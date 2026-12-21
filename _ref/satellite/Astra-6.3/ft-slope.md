# Carrier slope from decoded FT4 and FT8 audio

This note records the native data-aided estimator added in December 2026. It
extends the proposed [decoded-symbol measurement](ft4-signals.md#from-decoded-symbols-to-a-frequency-track)
with an implemented audio measurement. The [two-leg observation model](observations.md)
still governs its interpretation. A measured slope includes the sender's tuning,
uplink motion, relay oscillator and downlink motion. Consistent measurements over
many passes can support a receiver correction, subject to those ambiguities.

## Literature and design choices

Taylor, Franke and Somerville's [2020 protocol paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf)
specifies the Gaussian frequency pulses and sync/data layouts. Removing a
reconstructed modulation waveform can expose a residual carrier. Correct pulse
shaping and alignment matter because a wrong template leaves a modulated
residual. Decoder success establishes a candidate message. It does not establish
an accurate carrier trajectory or the emitting satellite.

Djurović and Stanković's [2014 quasi-maximum-likelihood method](https://doi.org/10.1049/iet-spr.2013.0104)
combines short-time frequency estimates with polynomial regression and further
refinement. It provides a useful architecture for bounded estimation. The
implementation below uses a fixed window and a linear regression, with extra
quality checks. Its behavior and statistical error require their own validation.
The paper's noise thresholds do not translate into FT SNR referenced to 2,500 Hz.

Milczarek et al.'s [2021 comparison](https://doi.org/10.3390/s21082840)
examines several instantaneous-frequency estimators on linear and nonlinear
radar waveforms. Window width, waveform curvature and multipath affect the
results. That evidence supports retaining alternatives and explicit model
checks. Its radar tests do not qualify this FT receiver. A joint timing,
frequency and frequency-rate likelihood fit, adaptive window widths, robust
regression, or a piecewise track may improve this implementation. Each needs
matched sensitivity, interference and computational measurements.

JPL's [Autonomous Software-Defined Radio Receivers for Deep Space Applications,
chapter 4](https://descanso.jpl.nasa.gov/monograph/series9/Descanso9_Full_rev2.pdf)
discusses data-aided frequency estimation. The calibrated deep-space observation
chain has stronger known-reference assumptions than a randomly tuned amateur
linear-transponder user. The distinction limits orbital inference even when
audio frequency measurement is precise.

## Implemented measurement

The [detector](../../../src/gui/satellite_detector.cpp) retains the analytic
audio already corrected by each of its two overlapping 30-second banks. Each
bank has an explicit time-dependent carrier correction. A successful decode
with a standard grid and an explicitly represented sender can be fitted using
the native `legacy::ftx_baseband` waveform generator. Free text, hashed or
unresolved senders, unsupported formats and failed template reconstruction do
not produce a track. The ordinary decode remains available.

For a trial template alignment, the estimator multiplies the received analytic
audio by the conjugated decoded Gaussian waveform and removes the decoder's
carrier estimate. It averages groups of 32 samples at 8 kHz. It then estimates
frequency independently in nonoverlapping 320 ms intervals, using 80 averaged
samples and a zero-padded 256-point FFT. The FFT frequency step is
250/256 = 0.9765625 Hz. A three-bin log-power interpolation refines the peak.
The finite residual search is approximately ±31.25 Hz. A successful FT decode
can have a residual beyond that range and therefore yield no qualified track.

The timing search examines nine alignments over ±half a symbol around the
decoder's proposed start and seventeen finer alignments around the best coarse
result. The score sums normalized interval coherence. End symbols are excluded
from fitting. Only the central samples actually used must be present, allowing
an estimate when CRC-valid decoding precedes the final sync/ramp. FT4 ordinarily
contributes 15 intervals with 4.48 seconds between their centers. FT8 contributes
38 intervals spanning 11.84 seconds. No simulated transmitter state, channel
state or orbital truth is supplied to this estimator.

Each interval frequency has the bank correction restored before weighted linear
regression. Weights depend on measured coherence and are capped. A track requires
at least twelve valid intervals and at least 80% of the expected intervals.
It also requires bounded residual scatter, bounded slope uncertainty, and
agreement between regressions on its two disjoint halves. This rejects the
tested abrupt retune and nonlinear drift. These gates cannot exclude every
interference or oscillator bias.

`Detection::track` exposes the measured virtual-USB drift in Hz/s, a conservative
fit standard error, actual time span, a local coherent-SNR diagnostic, and a
stable 32-bit sender identifier. The SNR diagnostic is not calibrated to the
standard 2,500 Hz FT report. The sender identifier is an association convenience
without authentication. Hash collisions, incorrect decodes and spoofed callsigns
remain possible.

The standard-error floors are 0.05 Hz/s for FT4 and 0.01 Hz/s for FT8. Residual
scatter can increase them. These are engineering floors for the tested signals,
without universal coverage guarantees. They exclude systematic UTC, audio clock,
radio tuning, transmitter and relay uncertainties. The accepted timestamp and
frequency use the refined template midpoint. A caller comparing with an RF
prediction must apply actual dial history and preserve the USB/LSB sign and all
virtual frequency corrections. A successful decoded slope is a physical audio
observable and must never be silently treated as a known-frequency beacon.

## Bounded validation and cost

The native [detector checks](../../../tests/test_satellite_detector.cpp)
retain prior independent WSJT-X captures, bank rollover, input-rate conversion,
virtual dial, spectrum, grid parsing and noise checks. Added controls cover
positive and negative shaped FT4 and FT8 drift, large predicted dechirp with
remaining drift, and a virtual dial whose correction changes the apparent
slope. A CRC-valid FT8 burst with a 3 Hz frequency step and a curved FT4 burst
are decoded while their carrier tracks are rejected.

Initial native shaped-waveform measurements, with zero supplied prediction,
gave the following results. FT SNR here is the stimulus's actual real waveform
power relative to noise in 2,500 Hz.

| Mode | Injected slope | Stimulus SNR | Measured slope | Fit standard error |
|---|---|---|---|---|
| FT8 | +2 Hz/s | −12 dB | +1.986 Hz/s | 0.017 Hz/s |
| FT8 | −2 Hz/s | −10 dB | −1.999 Hz/s | 0.010 Hz/s |
| FT4 | +0.5 Hz/s | −13 dB | +0.464 Hz/s | 0.050 Hz/s |

A separate bounded run varied the deterministic noise seed eight times per
mode. All sixteen known-message cases decoded, produced tracks, and had slope
errors below 0.15 Hz/s for FT4 at −13 dB and 0.08 Hz/s for FT8 at −12 dB.
This small sample measures the stated synthetic conditions. It is insufficient
to establish a universal false-track rate or confidence-interval coverage.

On the local Ryzen 5 PRO 5650U, one matched execution of the previous detector
test inventory took 1.370 seconds with the preceding detector and 1.469 seconds
with this estimator. Native C++20 code was compiled with GCC `-O3` and ran on
one DSP owner, while other repository work was active. The roughly 7% difference
is an illustrative cost observation. The complete expanded test took about
2.2 seconds. The implementation replaces a direct frequency-correlation sweep
with a bounded FFT per interval. At most two 30-second analytic banks add about
3.8 MB of audio storage. Real-time IC-7100 captures, severe fading, crowded
passes, analog filtering and audio-clock errors still need qualification.

Research sources and these conclusions are retained. Temporary compilation
wrappers under `/tmp/dp-slope` serve the current validation and can be removed
after integration records the results.
