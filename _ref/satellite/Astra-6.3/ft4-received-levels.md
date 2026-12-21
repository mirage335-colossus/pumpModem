# How strong were the Cedar Park FT4 signals?

**21 December 2026 UTC.** The two retained recordings show that a 0 dBi
simulation needs to include **substantially stronger individual calls** at
low elevation than the earlier reference examples. They also show why the
software should keep the weak cases. Changing the noise reference alone
moves the RS-44 result by about 4 dB. Only two of the eight FT4 receptions
are available as audio. Repeated calls, successful decodes and a receiver
tuned to a particular part of a pass are a highly selected sample.

**Relay update.** The [inverse link calculation](relay-gain.md)
distinguishes conditional remote EIRP, the reversed local path and
available shared power. The original 50 and 5 mW planning comparisons
below no longer cap individual carriers.

## What the recordings support

Both slots came from the IC-7100 USB path and vertical antennas in Central
Texas. The [RS-44 record](rs44-live-reception.md) and
[JO-97 record](jo97-live-reception.md) give the element pairs, Doppler
comparisons, radio settings, hashes and independent WSJT-X checks. The
satellite assignments are plausible. Neither message authenticates the
spacecraft, grid or station. The following are **audio signal-to-noise
ratios in dB**, referred to 2,500 Hz of noise. They are different measurements
of the same two signals.

| Quantity | RS-44 candidate | JO-97 candidate |
|---|---:|---:|
| Recorded slot, UTC | 04:48:00 | 03:23:22.5 |
| Decoded CQ | WM6Y DM13 | AI4LL EM97 |
| Approximate receive elevation and slant range | 6.2°, 3,683 km | 9.4°, 1,613 km |
| WSJT-X on time or frequency corrected audio | −1 | −4 |
| Independent estimate supplied in the critique | −2.8 | −6.0 |
| Native Data Pump estimate on the retained slot with Doppler correction | −3.23 | −6.33 |
| Native diagnostic range from nearby noise and short-term scatter | −4.36 to −1.00 | −8.80 to −1.71 |
| Separate symbol projection, adjacent noise, 50% and 75% windows | −2.81, −2.96 | −4.80, −5.24 |
| Same projection, noise before and after the burst | −7.13, −7.26 | −6.80, −6.95 |

The native RS-44 test adds +15 Hz/s to the observed falling tones.
With no correction it gets no FT4 message in this slot. The original
longer native replay recovered three messages with correction and none
without. The JO-97 test supplies a predicted −10.713 Hz/s to the search.
The unassisted native search also decodes that slot and estimates −6.32 dB.
A valid level estimate can coexist with a rejected orbit-tracking fit.
These results do not establish a sensitivity gain in dB from compensation.

The two sides of the JO-97 signal give −6.49 and −2.24 dB separately
with the shorter projection. The corresponding RS-44 values are −2.06
and −3.46 dB. Spectral coloration, other traffic, a changing noise floor
or gain, and waveform mismatch can all matter. The samples do not
identify a particular AGC behavior. The off-burst RS-44 estimate falls
outside the native diagnostic range. Treat that range as a sensitivity
check on the selected neighboring bands. It is **not a confidence interval**
and does not cover choice of method or absolute calibration.

The earlier [traffic study](traffic-power.md) includes weaker examples
and an operator's preferred working levels. A power target reported at a
different station does not bound the maximum signal here. No confirmed
local FT8 sample, measured remote uplink EIRP, calibrated satellite
gain curve or independent reception of AB3PI is supplied by these files.
The [attended transmission log](ic7100-field-log.md) distinguishes actual
keying and playback from the missing RF measurement and return.

## Reconstructing the apparent shortfall

Franke, Somerville and Taylor use a 2,500 Hz noise reference in their
[FT4 and FT8 protocol study](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf).
Use `SNR2500 = C/N0 − 10 log10(2500)` for a density ratio in dB-Hz.
The subtraction is 33.9794 dB. A waterfall bin, post-correlation score,
and the level reported by a decoder measure different quantities.

Use the [production budget](../../../src/gui/satellite_traffic.cpp) with
**Reference** callers, peer 1, 0 dBi station gain, default reference
altitude, no added hardware effects and a controlled remote user at 30°
elevation. Use the receive ranges above. The reference uplinks are
1,500 km for RS-44 and 1,000 km for JO-97. This reproduces the original
comparison independently of changing TLEs.

| Conditional result before fast fading | RS-44 | JO-97 |
|---|---:|---:|
| Original stronger caller, equivalent EIRP | 10 mW | 1 mW |
| Former local Matrix planning share | 50 mW | 5 mW |
| Additional receive loss above free space | 6.78 dB | 5.83 dB |
| Typical modeled ground temperature | 890 K | 1,210 K |
| Uplink C/N0 | 56.40 dB-Hz | 54.49 dB-Hz |
| Downlink C/N0 | 15.77 dB-Hz | 22.06 dB-Hz |
| Combined SNR2500, Quiet | −17.74 dB | −10.84 dB |
| Combined SNR2500, Typical | −18.21 dB | −11.92 dB |
| Combined SNR2500, Noisy | −21.24 dB | −16.97 dB |

The [two-leg model](../../../include/datapump/satellite/noise.hpp)
adds reciprocal *linear* density ratios. The downlink dominates here.
Merely selecting Quiet buys about 0.46 and 1.08 dB. The modeled extra
receive loss is 3 dB plus `6 × max(0, 1 − elevation/30)²` dB. Even
removing that entire illustrative penalty and choosing Quiet leaves
roughly 8 dB of the RS-44 discrepancy with the submitted −2.8 dB estimate.
On JO-97, path assumptions alone could account for much of the difference.
The [thermal study](thermal-model.md) and [external noise appraisal](../../../_appraisal/noise/moderately_rural_radio_noise_report.md)
explain why ground noise alone cannot be inferred from the audio level.

Under unchanged gain, independent noise and unsaturated linear operation,
scaling both the remote drive and its output allowance by a factor
`10^((measured_dB − reference_dB)/10)` scales both leg ratios by that
factor. Applying the critique's numbers to the **pre-fade** row yields
about 347 mW and 3.91 mW in this model. The small difference from 344 mW
is immaterial. Using the native estimates yields about 314 and 3.62 mW.
For a downlink-only inversion at fixed uplink, solve
`1/Rdown = 1/Rcombined − 1/Rup` first. No finite downlink achieves a
target equal to or greater than that uplink ratio. Never count gain or
relayed noise twice.

The more comparable reference is a **whole rendered burst**. The test
uses the reported grid centers as a scenario, giving about 2,026 km
at 34.28° for DM13 and 891 km at 27.09° for EM97. Both are within the
stronger user's power-control range. The test includes changing range
rates, pulse shaping, the fast amplitude fade, receiver filter and
independent noise. The RMS noise is 0.06 in real 8 kHz audio, so its
reference noise power is `0.06² × 2500/4000`. A complex carrier with unit
envelope needs peak real amplitude `sqrt(2 × noise_power × R2500)`.
The factor of two disappears in the real signal's mean-square power.
Subtracting an otherwise identical muted rendering isolates the wanted
waveform including the filter tail. The detector separately sees the
unaltered noisy mixture.

| Synthetic low-elevation FT4 check | RS-44 | JO-97 |
|---|---:|---:|
| Reference, isolated PCM | −20.39 dB | −14.10 dB |
| Strong caller, isolated PCM | −1.36 dB | −3.14 dB |
| Strong caller, detector estimate | −1.01 dB | −3.24 dB |
| Equivalent setting to match the native field estimate in that exact slot | 520 mW | 6.0 mW |

The controlled slot starts at Unix second 1800000007.5. It borrows
geometry from the two field cases and a fixed synthetic CQ, with each
lowest tone near its recorded audio frequency. It does not recreate the
entire historical pass. The fade law `0.75 + 0.25 sin(phase)` acts on
amplitude. Its long-run power ratio is 0.59375, about −2.26 dB. Slot
phase, ramps, blockage and spacecraft pattern losses change that number.
The comparison shows why treating the pre-fade residual as a universal
audio gain is unreliable.

## How the simulator uses the evidence

Only the stronger controlled **FT4** class on these two relays gets new
operating points. The original implementation moved the remote drive and its carrier
limit together. The revised model selects the equivalent remote drive
at reference gain and then lets all carriers compete for shared output. The observations do not uniquely select this
explanation over antenna pattern, polarization, different losses, reduced
noise or different gain. The upper values are deliberately round scenario
values near the strong end of the recorded examples, not statistical
limits, target powers for operators or measurements of either satellite.

| Scenario input, equivalent carrier EIRP at reference geometry | RS-44 | JO-97 |
|---|---:|---:|
| Original stronger caller | 10 mW | 1 mW |
| Lower field example | 200 mW | 5 mW |
| Earlier geometric midpoint, superseded | 400 mW | 7.91 mW |
| Field example in the current simulator | 520 mW | 6 mW |
| Upper field example | 800 mW | 12.5 mW |
| Published shared power used for scale | [5 W, RAC](https://www.rac.ca/mivahih/2023/10/November2023TCA-medium.pdf#page=26) | [Up to 0.5 W, IARU coordination](https://iaru.amsat-uk.org/finished_detail.php?serialnum=554) |

The highest points correspond to 16% and 2.5% of the shared figures
**if** spacecraft transmit gain is 0 dBi. The figures do not tell us
instantaneous available power or allocation. The [power screen](spot-power-check.md)
explains why an apparent excess alone cannot disprove a report.
[Spacecraft health](spacecraft-health.md) still controls service, pattern
fades, small-signal gain, loading and compression. Background demand
represents other users statistically. The generator does not reconstruct
a simultaneous, power-conserving RF spectrum of the whole transponder.

* **Mixed callers** is the default. A deterministic hash of each eligible
  synthetic station ID selects one of the four current levels. The field
  example replaces the geometric midpoint.
  Equal-sized hash buckets provide test coverage. They imply no measured
  frequencies of occurrence. The fixed fallback station with no catalog
  identity keeps its original level.
* **Reference** reproduces the prior example. **Field example** uses the
  level matched to the retained slot. **Strong caller** uses the
  upper example for that class, including a fallback station. The other
  controlled class and the weak fixed-drive class stay unchanged.
* Traffic opportunities, visibility, tuning, service interruptions, FT8,
  voice, CW, beacons and all other satellites keep their prior assumptions.
  The same [native survey](../../../src/satellite/simulation.cpp) generates
  and decodes the samples. A generated event cannot add a map dot.
* Matrix keeps its [separate local operating points](transponder-budget.md),
  courtesy controls and radio ceilings. No received-level correction goes
  into transmit power, path selection, scheduling, orbital corrections or
  the receiver's decision threshold. A different audible population can
  naturally yield different decoded observations.

## Estimating SNR in Data Pump

The [detector](../../../src/gui/satellite_detector.cpp) reconstructs a
successfully decoded FT4 or FT8 waveform, refines timing and removes
modulation and fitted frequency evolution. It uses whole 128 ms Hann
windows covering at least 90% of the interior after removing one symbol
at each end. It never pads a missing tail to qualify the level. The
1024-point FFT runs on analytic 8 kHz audio. Thirteen bins around zero
span approximately 102 Hz. Local noise is subtracted from this integral
before division by the equivalent noise power in 2,500 Hz.

Four adjacent bands cover 100–325 and 325–550 Hz on both sides after
demodulation. Each estimate trims one fifth of the bins from each end
of the sorted powers. The two central band estimates give the nominal
density. The extremes give alternate noise subtractions and denominators.
A sampling allowance based on variations between windows has a 0.75 dB
floor. These choices are engineering guards. They require more diverse
recordings to validate. Correlated fading, passband coloration and
preferred selection of decodable frames can all bias the result.

The estimator can decline a level while keeping a valid decode. Checks
include a poorly constrained fit, limited physical audio bandwidth, strong
adjacent interference, more than 6 dB disagreement among noise bands, or
a large mismatch with independent 64 ms coherent sums over the same
samples. The band check uses the actual input tone before virtual retuning.
The software keeps the stricter drift and sender requirements for learning
a frequency track. Neither the peak-bin power indication nor the coherent
tracking score is presented as a 2,500 Hz SNR.

## Independent check and reproducibility

[The research calculator](calculations/ft-audio-level.cpp) shares the
native FT waveform definition but uses a separate time-domain measurement.
It locally refines the supplied timing, lowest frequency and drift. It
projects the interior 50% or 75% of each of 103 symbols with a Hann
window. For real samples and window weights w, the estimated sinusoid
power is `2 |sum(w x exp(−iφ))|² / sum(w)²`. Subtract the estimated
one-sided density times `Fs sum(w²) / sum(w)²` for noise bias. The
equivalent noise bandwidths are 62.5 and 41.67 Hz. Six simultaneous
offsets at ±250, ±375 and ±500 Hz and pre/post-burst windows at the
nominal tones test sensitivity to the reference. Fitting the signal and
scoring it on the same waveform introduces selection bias.

From the repository root after building the native Matrix tests, run

```sh
dir=_ref/satellite/Astra-6.3
c++ -std=c++20 -O2 -Iinclude "$dir/calculations/ft-audio-level.cpp" \
  -Lbuild/dev -Wl,--start-group -ldatapump_legacy -ldatapump_legacy_ftx \
  -ldatapump_legacy_sqi -Wl,--end-group -o /tmp/ft-audio-level
/tmp/ft-audio-level --calibrate
/tmp/ft-audio-level "$dir/measurements/261221_044800.wav" 'CQ WM6Y DM13' .46 1024 -15
/tmp/ft-audio-level "$dir/measurements/261221_032322.wav" 'CQ AI4LL EM97' 1.315 2115.5 -9.4
ctest --test-dir build/dev -V -R '^satellite_(detector|traffic|simulation|panel)$'
```

The deterministic white-noise check gave −8.43 dB for a nominal −8.75 dB
on this Linux build. It checks scale using a matched signal. The two raw
files are each 180,044 bytes of mono 12 kHz PCM including a 44-byte
header. The local projection fits were 0.466 s, 1,023.5 Hz, −15.5 Hz/s
and 1.315 s, 2,115.5 Hz, −9.4 Hz/s respectively. Neither local optimization
is an independent orbit fit. The [detector tests](../../../tests/test_satellite_detector.cpp)
also check known-power FT4/FT8, interference, translated passband edges,
field replay and the negative RS-44 control. The [traffic test](../../../tests/test_satellite_traffic.cpp)
compares budgets with PCM. The [survey test](../../../tests/test_satellite_simulation.cpp)
compares like-for-like slots using fixed elements, including unchanged AO-73.

## What would narrow the uncertainty?

Several recent studies illustrate why attribution is difficult. The
[2026 VHF/UHF Cross-Yagi study](https://doi.org/10.3390/telecom7030068)
distinguishes simulated radiation characteristics from impedance measurements
and received telemetry. Decoding alone cannot recover the vertical's pattern
toward a particular spacecraft. [LUME-1 in-orbit measurements](https://doi.org/10.3390/rs13163252)
show intermittent UHF interference at the spacecraft. This is relevant to a
UHF uplink such as JO-97 and cannot quantify RS-44's VHF uplink. A
[2026 QO-100 calibration study](https://doi.org/10.3390/s26051515) uses
a known signal and station setup for a GEO path. Those measurements do not
supply gains or fade statistics for these moving LEO relays.

A better design would stratify whole observed passes by antenna, azimuth,
elevation, radio bandwidth and gain state, keep the undetected intervals,
and hold out entire days and senders. Compare time-aligned beacon power
where the beacon is actually present, with due allowance for its separate
radiation pattern and power chain. Compare two stations receiving the
same carrier with known gain and noise. An independently reported return
at measured ground RF output would add the missing uplink evidence.
Until then neither an observation frequency, a fitted satellite EIRP
distribution, a minimum local TX power nor delivery reliability follows
from the two retained successes.
