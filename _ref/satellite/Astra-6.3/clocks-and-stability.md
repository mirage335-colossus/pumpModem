# Clocks, frequency references and measurement uncertainty

This note separates errors in the time used to evaluate an orbit from errors in
the RF carrier and the audio sample clock. They can be correlated in a station,
but their effects have different scales. The examples are calculations, not
measurements of an IC-7100 or of the proposed link. The companion radio study
addresses the transceiver and the observation study addresses satellite
frequency estimates.

## What is being measured

Let $x(t)$ be the local clock reading minus reference time, in seconds.
Its fractional rate error is $y(t)=dx/dt$, dimensionless, with positive
values indicating a fast clock. An oscillator with nominal frequency $f_0$
has $f(t)=f_0[1+y(t)]$ if its fractional frequency error is defined
relative to that reference. Time offset, frequency offset, drift and noise
are separate measurements. A perfectly stable oscillator can be consistently
wrong in frequency. An accurate UTC timestamp can coexist with a poorly
calibrated RF oscillator.

For an elapsed interval $T$, the time error is

$$
x(t+T)=x(t)+\int_t^{t+T}y(u)\,du.
$$

With a local linear frequency drift $D$ in s$^{-1}$, an illustrative
holdover approximation is $x_0+y_0T+DT^2/2$. If independently
justified hard bounds on the three terms are available, their absolute
contributions can be added. The approximation excludes unbounded temperature
changes, resets and other discontinuities. A frequency stability figure alone
does not provide all three bounds. The distinctions and measurement methods
are developed in [Riley and Howe, NIST SP 1065](https://www.nist.gov/publications/handbook-frequency-stability-analysis)
and [Lombardi, 2017, §§4–6](https://tf.nist.gov/general/pdf/2871.pdf).

At 435.1 MHz, 0.5 ppm corresponds to 217.55 Hz, and at 145.9 MHz it
corresponds to 72.95 Hz. These are scale conversions and do not establish
the actual radio error. An assumed 10 ppm free-running clock accumulates
0.864 s in 24 h, 6.048 s in a week. A 100 ppm clock accumulates 8.64 s
per day. Initial offset is additional. A 0.1 s timestamp error at a
predicted rate of 159 Hz/s gives about 15.9 Hz error on that hop. The
rate depends strongly on geometry and the approximation is local.

## Separate the station reference chains

An RF synthesizer, sound interface, computer clock and GNSS receiver need
not share a reference. The radio may share one reference between transmit
and receive, while an independent audio device uses a separate crystal.
Even when the same reference drives several stages, a tuning step or
temperature response can add stage-specific errors. The [Analog Devices
AD9361 tuning note](https://developer.analog.com/docs/system-level/solutions/reference-designs/fmcomms2/hardware/tuning/)
explicitly models the oscillator feeding both LO and ADC in that SDR.
It is an example of a shared clock tree and does not establish the
architecture of every SDR or of the IC-7100.

Consider a simple ideal complex receiver with nominal LO $f_L$, actual
LO $f_L(1+y_R)$ and sampling rate $F_s(1+y_A)$. Its digital
frequency label, expressed using nominal $F_s$, is

$$
\widehat f_b=\frac{f_{RF}-f_L(1+y_R)}{1+y_A}.
$$

For small errors this is approximately $f_b-f_Ly_R-f_by_A$, where
$f_b=f_{RF}-f_L$. In an SSB radio the sideband and conversion signs
must be carried through the actual chain. With an upper-sideband audio
generator, a nominal audio tone $f_a$ played by a DAC at fractional
rate error $y_D$ has physical frequency $f_a(1+y_D)$. The RF
error from that term is about $f_a y_D$, with the sign reversed for
lower sideband. A 100 ppm sample-rate error at 1,850 Hz gives 0.185 Hz
and a 160 ms tone lasts approximately 16 microseconds less when the
DAC runs fast. Over 5.12 s the duration change is approximately 0.512 ms.
Those values do not include a potentially much larger RF LO error.

The same 100 ppm could affect symbol boundaries, audio center and the
mapping of samples to UTC. Tracking only an additive frequency offset
cannot in general correct time scaling. Conversely, a radio frequency
correction does not change the sound clock. Resampling can address a
measured sample-rate error if the observation and correction are reliable.
The sign and scale must be checked for each path. A common RF reference
may cause cancellation or reinforcement across the two hops depending on
the transponder mapping and the stations involved. Treat correlation
explicitly when propagating errors.

For a linearized residual $r=\mathbf{a}^{T}\mathbf{e}$, with
error vector $\mathbf{e}$ and covariance $\Sigma$, its variance
is $\mathbf{a}^{T}\Sigma\mathbf{a}$. For two equal-scale errors
that enter with opposite signs, this becomes
$\sigma_1^2+\sigma_2^2-2\operatorname{cov}(e_1,e_2)$.
The covariance must be justified by the clock tree or measurements.
If the only evidence is bounded magnitudes, a conservative bound is
$\sum_i |a_i|b_i$ for $|e_i|\le b_i$. These two calculations
answer different questions. For example, two 100 Hz errors with a common
source can cancel in a difference, while independent 100 Hz standard
deviations give about 141 Hz combined standard deviation. A shared
source alone does not prove equal coupling or complete cancellation.

## Stability over the relevant intervals

The non-overlapping Allan deviation of $M$ successive fractional
frequency averages over interval $\tau$ is

$$
\sigma_y(\tau)=\sqrt{\frac{1}{2(M-1)}
\sum_{i=1}^{M-1}(\bar y_{i+1}-\bar y_i)^2}.
$$

It removes a constant frequency offset. Report that offset separately,
along with the averaging interval, measurement bandwidth, reference,
dead time, sample count, confidence and treatment of drift and gaps.
For overlapping estimates the samples are correlated and the number of
terms is not the number of independent observations. Use time deviation,
phase noise spectra or a time-error envelope when those better represent
the actual decision. An Allan deviation at one day is not a bound on
instantaneous frequency or on a short tone. Nor does it alone specify
the tails of a rare outage distribution.

[Lombardi, Table 2 and §5](https://tf.nist.gov/general/pdf/2871.pdf)
reports ten GPS disciplined oscillators from ten manufacturers compared
with UTC(NIST). All reached Allan deviation of 1e-11 or better at one
minute, while short-period performance varied. This is a small selected
set of laboratory instruments, not a bound for consumer receivers.
The paper explains that the local oscillator dominates below the
disciplining interval and that the loop design matters at intermediate
times. GPS lock does not mean the radio or audio hardware is connected
to the disciplined output.

Temperature changes can produce lag, hysteresis and drift during warm-up
or changes in transmit duty cycle. The [Renesas network oscillator
application note, §2.1](https://www.renesas.com/ja/document/apn/807-recommended-crystal-oscillators-network-synchronization)
discusses airflow and thermal gradients even for compensated designs.
Its recommendations describe oscillator design practice, not measured
IC-7100 performance. A single temperature sensor may lag the crystal,
and identical temperatures can correspond to different frequencies on
heating and cooling. Supply changes, aging and a change of orientation
are additional candidates to measure rather than fixed allowances.

Vibration can modulate phase and create sidebands. The acceleration
sensitivity is a vector and depends on frequency and mounting. In a
[NIST experiment by Howe et al.](https://tf.nist.gov/general/pdf/2103.pdf)
one low-sensitivity 10 MHz oven-controlled quartz oscillator was shaken
along three axes. At tested sine frequencies from 20 to 2,000 Hz the
reported sensitivity was below 5e-11 per g, sometimes below 5e-12 per g.
The experiment also measured correlations between phase and accelerometer
signals. It provides no bound for ordinary radio crystals, road vibration,
or a satellite oscillator. The authors caution that low static g-sensitivity
does not establish low vibration-induced phase noise. For comparison,
a hypothetical 1e-9 per g sensitivity at 435.1 MHz is 0.435 Hz per g
in the aligned direction. The resulting modulation spectrum depends
on the acceleration spectrum.

## UTC, PPS and holdover

Network time can be adequate for some geometry budgets, but timestamp
resolution is not accuracy. For a four-timestamp exchange, unequal
forward and reverse delays introduce an offset error of half their
difference under the usual symmetric-delay estimate. [Novick and
Lombardi, 2015](https://doi.org/10.1109/FCS.2015.7138909) describe
wide-area NTP transfer uncertainty commonly around 1 ms and experiments
with three LAN arrangements using a common reference. Even a direct
connection retained server, client and interface effects. This result
does not guarantee a particular Internet connection. Measure offset,
dispersion, source health and steps on the station itself.

A GNSS PPS signal marks a second boundary. A time message must identify
the corresponding second, and receiver validity and cable delay matter.
GPS time does not insert UTC leap seconds, so use the broadcast UTC
correction and explicit time-scale handling. [NIST's time-scale
explanation](https://www.nist.gov/pml/time-and-frequency-division/how-utcnist-related-coordinated-universal-time-utc-international)
describes the distinction. A pulse alone cannot identify the UTC date.
A PPS-disciplined computer clock and a disciplined 10 MHz reference are
different interfaces. The latter improves the RF chain only where the
hardware accepts and uses it. An unconnected sound card remains free-running.

Holdover must be assessed with the reference lost. Log the last good
time and frequency estimates, disciplining status, temperature and elapsed
holdover. For a constant assumed fractional frequency error of 1 ppm,
the phase accumulation is 3.6 ms per hour or 86.4 ms per day. That is
an example, not a GPSDO specification. A temperature excursion can make
the constant-rate extrapolation invalid. The NIST GPSDO paper discusses
the loop bandwidth and time-dependent uncertainty. A [Furuno product
description](https://www.furuno.com/en/gnss/technology/gnssdo/index.html)
describes one approach that learns oscillator temperature and aging
during lock, with no universal holdover guarantee for this station.

## Dating audio samples

The relevant instant is when a sample was captured or emitted, with
the radio's group delay and buffers accounted for. Callback invocation,
host arrival, DAC output and RF emission are different events.
The [PortAudio callback timestamp definitions](https://files.portaudio.com/docs/v19-doxydocs/structPaStreamCallbackTimeInfo.html)
distinguish ADC, DAC and callback times in a stream time base. Its
[buffering guidelines](https://github.com/PortAudio/portaudio/wiki/BufferingLatencyAndTimingImplementationGuidelines)
explain idealized latency and callback jitter. These definitions provide
a useful comparison, but do not establish that every backend supplies
calibrated physical timestamps.

The repository's [UTC timing types](../../../include/datapump/utc_timing.hpp)
distinguish unavailable, estimated and bounded timing and explicitly
separate declared sample-rate and system-clock uncertainties. The
[Matrix audio path](../../../src/matrix/audio.cpp) uses provider dates
where available and has an ingress-based estimate when they are absent.
The latter leaves unknown device buffering. The
[Windows timing helper](../../../src/wasapi_timing.hpp) brackets clock
reads and includes a slew allowance, while the
[PipeWire playback path](../../../src/pulse_playback.hpp) tracks
queued and buffered data. These are source-derived descriptions of
software behavior. No end-to-end RF timestamp was measured here.

A proposed integration should maintain a continuous sample index and a
mapping to monotonic time and UTC with a stated uncertainty. Bracket
cross-clock reads, record discontinuities, stream restarts, overruns,
underruns and any resampling. If the device rate is $F_s(1+y_A)$,
then $N$ samples span $N/[F_s(1+y_A)]$ seconds. A stable sample
counter paired with independently dated observations can estimate the
average rate over the interval. Timestamp quantization, buffering,
clock slew and correlated errors limit the estimate. A nominal rate
reported by a driver is insufficient to establish the physical rate.
Longer observations reduce some measurement noise and can conceal
changes within the interval.

## Distinguishing errors in a satellite pass

An observed carrier residual combines predicted geometry error, RF
reference error, transponder translation error, propagation phase rate
and measurement noise. Its exact signs depend on the frequency plan.
For a small timing error $\delta t$, the predicted Doppler error
is approximately $\dot f_D\delta t$. A constant RF offset can
imitate it over a short arc with nearly constant $\dot f_D$.
An offset in the host clock affects the evaluation time, while an RF
reference offset scales with RF frequency. Neither distinction by itself
identifies the source from one carrier observation.

Record independent frequency and time references where available. A
locally referenced test source can characterize receiver offset without
orbital motion. An independent RF measurement can characterize transmit
frequency and tuning transients. Compare simultaneous beacon and
transponder measurements only after verifying their reference relationship.
A second station can help separate common spacecraft drift from local
effects if its own timing and frequency uncertainty are known. A common
reference can hide common-mode errors, so retain an independent check.
The [FO-29 recording analysis](https://destevez.net/2017/11/first-ft8-test-through-fo-29/)
reported similar scaled beacon and transponder drift in one pass and
explicitly lacked a verified spacecraft block diagram. It cannot establish
that all beacons share the translator reference.

| Situation | Observable concern | Candidate response |
| --- | --- | --- |
| Warm, fixed station with stable network time | Constant RF offset can dominate a small geometric residual | Calibrate the RF path and estimate remaining offset separately |
| Cold start or repeated transmit bursts | Thermal drift and supply transients can follow the transmission schedule | Record warm-up and duty cycle, allow time-varying residuals |
| Mobile or vibrating installation | Geometry changes, vibration sidebands and clock movement can coexist | Update station state, characterize the installation and reduce unsupported confidence |
| Network or GNSS loss | UTC phase and frequency uncertainty grow differently | Propagate holdover uncertainty, flag stale calibration and stop relying on a narrow prediction when unsupported |
| Device reset or audio dropout | Sample index can jump while wall time remains plausible | Start a new timing segment and reacquire rather than joining across the gap |
| Combined severe disturbance | Orbit error, weak signal and oscillator change can be inseparable | Retain multiple hypotheses or report insufficient evidence |

## Validation without assuming a universal clock specification

Collect a cold start, stable operation, transmit duty cycles, ambient
changes and a controlled loss of reference, recording exact device,
firmware, temperature, reference and sample timestamps. Repeat on
different units before generalizing. Measure at the RF output through
appropriate isolated laboratory equipment and use a separately calibrated
reference. Do not infer absolute accuracy from a loopback sharing the
same clock. Include repeated runs and hold out entire sessions to test
whether a fitted thermal or drift correction predicts new conditions.

For each relevant tone and word duration, compare uncorrected and corrected
frequency, slope, sample timing and residual phase. Keep absolute bias,
stability and worst observed excursions separate. Report uncertainty from
the reference and measurement chain. Use the same distinction between
bounded assumptions and measured performance in the pass prediction.
Replay the captured timing disturbances into the native receiver to
determine acquisition and decoding impact. The results would qualify the
measured setup and conditions only. No such hardware measurements or
end-to-end tests were performed in this research note.

## Terrestrial FT carrier changes after a short stationary interval

The [Community GNSS motion experiment](../../../docs/legacy-world-map.md#parked-reference-and-motion)
uses carrier differences only in a continuous terrestrial receive segment.
The [WSJT-X operating guide](https://wsjt.sourceforge.io/wsjtx-main_en.html)
describes how operators can change or hold their transmit audio frequency.
A calling dial therefore supplies no absolute RF reference. An operator
retuning between frames can imitate a velocity change. A stationary
recording can bound changes already seen, but it cannot predict a future
retune, fade or path change.

[Velocity estimation with Doppler and carrier phase, section 2](https://www.mdpi.com/1999-4893/17/1/2)
describes fitting receiver velocity together with clock drift in GNSS.
The clocks, orbits and geometry available in that setting are substantially
better known than for FT contacts. Here the hypotheses are fixed terrestrial
transmitters, unchanged transmit tones and approximately horizontal arrival
along the initial great-circle bearing to each sender's grid. A relayed FT
signal arrives from the spacecraft, independent of the sender's claimed
grid. HF propagation also makes the grid an unreliable arrival direction.
Neither contributes a velocity row. The previous
[local channel analysis](antennas-and-local-channel.md) describes why a
single bearing can fail in a moving vehicle.

For an upper-sideband receiver let `a_i` be the parked audio frequency,
`d` the dial and `a'_i` the subsequent measurement. The first-order model is

```text
r_i = c (a'_i - a_i) / (d + a_i)
r_i = east sin(bearing_i) + north cos(bearing_i) + common + residual_i
```

The positive sign is for approach. At 144.174 MHz, 1 Hz is about 2.08 m/s
of radial speed. A fractional shift of 0.5 ppm is about 149.9 m/s regardless
of frequency. Treating that oscillator specification as a minimum speed
would discard ordinary road speeds. Subtracting the row means removes the
common term. At least five callers in four cells are required here so a
two-component fit plus an intercept has residual checks. The smaller
eigenvalue of the centered bearing Gram matrix divided by the number of
rows must reach 0.12. A cluster of nearly parallel paths fails this test.

The stationary reference takes at least three frames per retained station
spanning at least 30 s, with a common final slot. The full acquisition
budget is 180 s of monotonic time including tuning, decoder latency and
gaps. A typical station alternating FT8 slots can contribute once in 30 s
and would take at least 60 s from first to third frame. Frame midpoints
and fitted drift over each burst bound the parked frequency excursion.
Use the largest resulting radial excursion across accepted sources.
Clocks and sites are held fixed for the fit. The audio-clock allowance
covers oppositely signed endpoint errors, and the RF clock term is checked
against the declared oscillator range. A change of capture invalidates
comparison across the gap.

The velocity allowance uses the Euclidean norm of per-row allowances
divided by the square root of the smaller eigenvalue. It includes the two
carrier fits, audio clock, within-burst change and a direction perturbation
of `2 speed sin(angle_error / 2)`. The latter uses the fitted speed and
estimated site and cell extents, so this is a screening approximation.
It cannot guarantee a statistical confidence level. For each caller
extrapolate the absolute first-to-last parked slope from the last parked
frame to the new frame. The speed after the fitting allowance must exceed
2.25 times the greater of the maximum parked excursion and the maximum
projected change. This approximation protects against an already visible
steady drift. Oscillator changes that begin after departure can still
escape it. The 30–180 s limits
and the 2.25 factor are operating requirements. The other thresholds are
engineering choices. Two consistent later epochs separated by 5–40 s
are required. The 70 m/s road-speed ceiling also bounds possible travel
from the starting site for up to five minutes.

The [native regression](../../../tests/test_gui_legacy_ft_motion.cpp)
mixes six simultaneous, separated FT carriers in continuous synthetic
audio for each mode, with a 3 m/s common term and a prescribed 21 m/s
east and 10 m/s south vector after the parked slots. Both modes recovered
each component within the fixture's 0.5 m/s tolerance. This checks the
sign, decoder, fit budget and state transitions with favorable geometry.
It does not demonstrate traffic availability, ground accuracy or integrity.
In particular, most nearby four-character cells subtend too large an angle,
and a quiet channel may never supply five identifiable callers on the
same slot parity. Held-out field measurements with an independent velocity
reference would be needed to assess those limitations.


A stationary counterexample in the same regression uses six senders
with frequency slopes proportional to the east component of their
bearings. The equivalent acceleration is 0.12 m/s², or up to about
0.058 Hz/s near 144.174 MHz. With a 30 s parked reference, the original
fixed excursion test and two-slot confirmation eventually reported
23.4 m/s at 225 s and 32.4 m/s at 300 s. Extrapolating the observed
trend withheld the vector throughout the 300 s fixture. The companion
case uses a smaller drift and a step to 24 m/s east to check that clear
motion can still qualify. Both are constructed discriminators. Their
outcomes say nothing about the prevalence of correlated sender drift.
