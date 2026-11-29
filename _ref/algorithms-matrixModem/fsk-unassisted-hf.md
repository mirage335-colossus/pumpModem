# Unassisted Matrix FSK on a milliwatt HF link

The first sensitivity target is complete ten-bit reception with Helper and
transmitted cover both off. The total transmitted power is FSK power for this
reference. The normal 352-position detector has all 1,024 candidate words.
Automatic uses channel-statistical soft combining on the two nominal aligned
diffuse presets. It needs the stated calendar and a nominal channel model.
The realized tap gains are latent. Helper and cover remain optional features
for independent measurements.
[Native unassisted measurements](../../_appraisal/algorithms-matrixModem/detector-ui/unassisted-link-check.md) ·
[Previous sensitivity analysis](fsk-weak-link-sensitivity.md)

The native follow-up accumulates hours and days of sampled IQ with bounded
state. Its research extends the conditional bounds to 180 dB and examines
fading, bandwidth, calibrated timing and quiet decisions over those horizons.
[Long-duration receiver and physical limits](fsk-long-duration.md)

## Link conditions and the relevant metric

Use net loss to the input reference plane, including gains and other losses
only once. For 150 dB net loss, 2, 10 and 100 mW give received FSK powers
−146.99, −140 and −130 dBm. In −140 dBm/Hz input noise those give
−6.99, 0 and +10 dB-Hz C/N₀. In −130 dBm/Hz noise they give
−16.99, −10 and 0 dB-Hz. The simulator represents those conditions with
the appropriate received energy relative to its ambient noise.
The profile field expresses energy per 64 tones, adding 10.10 dB to
C/N₀ for 10.24 s. It remains fixed as the word accumulates more tones
at the same received power. Report actual correct delivery, quiet closure,
wrong admissions, false admissions over a stated observation opportunity
and active airtime. Time required to observe two quiet intervals is
additional elapsed time with the transmitter off.
[Link-budget derivation](fsk-weak-link-sensitivity.md#milliwatt-budgets) ·
[ITU-R P.372-18](https://www.itu.int/rec/R-REC-P.372-18-202609-I/en) ·
[HF circuit reliability, ITU-R P.533-14](https://www.itu.int/rec/R-REC-P.533-14-201908-I/en)

Neither noise density represents every HF site. The illustrative 7 MHz
references are plausible quiet-rural and rural values. Atmospheric noise,
the antenna and feedline, receiver noise, other stations, time and
occupancy can change the measured floor. The diffuse tests use independently
fading equal-mean-power rays. Their delays and Doppler widths are 1 ms
and 0.5 Hz, or 2 ms and 1 Hz. The model's taps are stationary through
each record. Field measurements on a 10 MHz link show changing Doppler
statistics across daylight regimes, and recent Alaska soundings show
spread that varies with geometry. Coverage over a long word requires
more than reproducing its median path loss.
[ITU-R F.1487 HF profiles](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf) ·
[Fernandes et al., 2026](https://doi.org/10.3389/fspas.2026.1713968) ·
[Aricoche et al., 2026](https://doi.org/10.3389/fspas.2026.1848834)

## Measured energy and acquisition

With Helper and cover off, the native aligned Moderate run closed 8/8
records at 100 mW with 10.24 s on air per word and 8/8 at 10 mW with
163.84 s. In both cases the input noise was −140 dBm/Hz and net loss was
150 dB. Their word energies were 20.10 and 22.14 dB E/N₀. The 2 mW
Moderate run used 24.19 dB E/N₀ at 1,310.72 s per word and closed 1/6
records under the native admission rule. The independently calibrated
covariance detector closed 4/6 in that small held-out sample. The tested
cases therefore disagree with extrapolating a single message-energy
threshold across received powers and fade conditions.
In the quieter 0.1 Hz/0.5 ms diffuse model, the longer-lag receiver closed
6/8 paired 2 mW records in 655.36 s. The former eight-lag setting closed
0/8 at the same native cutoff. Both independently fitted covariance
branches closed 6/8, with one admission in eight separate silent records
apiece. The comparison supports the change at the native cutoff and
leaves the difference at tightly matched false-admission rates open.
In this linear model, 100 mW at 160 dB net loss and the same ambient
noise density reproduces the 10 mW, 150 dB C/N₀. The result transfers to
that reference only with the same fading, aperture and disturbance law.
[Native link measurements and quiet holdouts](../../_appraisal/algorithms-matrixModem/detector-ui/unassisted-link-check.md)

For a common energy reference, the published WSPR −31 dB in 2,500 Hz
over 110.6 s converts to about 23.4 dB E/N₀. FT8's published 50% decode
points in the Moderate and Disturbed models are near 26.2 and 26.4 dB
E/N₀ over 12.64 s. These measure different payloads, synchronization and
decision criteria. A parity claim would require native decoder runs on
the same ensembles with equivalent payload, deadline, available timing
information and false-admission limits. Q65 illustrates the relevance of
distributed synchronization symbols and soft evidence across transmissions
on difficult paths. A synchronization change needs to charge its own
transmit time, receive search and quiet trials.
[WSJT-X sensitivity and durations](https://wsjt.sourceforge.io/wsjtx-main_en.html#_summary) ·
[FT8 native laboratory results, Table 6](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) ·
[Q65 protocol and synchronization](https://wsjt.sourceforge.io/Q65_Quick_Start.pdf)

The soft estimator removes the aperture's bin-dependent phase. The
actual time of arrival still leaves a linear phase slope across frequency.
On 352 positions spanning 2.19 kHz, even +24 samples at 3,200 samples/s
introduces more than 16 turns of phase across the full band. A clock
error of 30 ppm sweeps about 15.7 samples of arrival during a 163.84 s
word. An intertone covariance template loses the corresponding phase
information, while the diagonal energy terms retain their phase
invariance. Abrupt time boundaries also affect the energy aperture.
In the paired 10 mW Moderate tests, the fixed native rule closed 8/8
nominal and 8/8 carrier-offset records, 2/8 with arrival error alone, 2/8
with clock error alone, and 7/8 with differential-delay model error alone.
The receiver currently requires an independently supplied calendar and
demonstrated sensitivity is conditional on residual timing and phase.
[Native timing model and prior coherent search](../../_appraisal/algorithms-matrixModem/block-reception/timing_experiment.hpp) ·
[Soft detector projection](../../_appraisal/algorithms-matrixModem/block-reception/soft-receiver.hpp)

For a static arrival offset `a` and bin difference `d`, each covariance
cross term needs the common factor `exp(−j 2π d a/512)`. This factor can
be separated from the differential-delay template. Pool the weighted
complex products by signed bin difference and transform the resulting
coefficients to evaluate the arrival grid. Zero-pad to 2,048 points to
resolve quarter-sample hypotheses for each of the three existing FFT
apertures. The score keeps its diagonal term and model variance. The
maximum over all arrival hypotheses requires its own quiet calibration.
On two held-out static fractional offsets the experimental search closed
7/8 and 8/8 records, against 2/8 and 3/8 under Automatic. It admitted zero
of eight distinct silent holdouts shared by the two offset arms. The
search uses an experimental arrival score with independent calibration.
[Static arrival experiment](../../_appraisal/algorithms-matrixModem/detector-ui/unassisted-link-check.md#held-out-static-arrival-search)

The intermediate Automatic rule added the full arrival search on 32-copy
clean Moderate words with a configured 1 ms differential delay. The rule
chooses the greatest normalized score across arrival covariance, nominal
covariance and tone energy. Separate calibration on 63 complete quiet
records froze the cutoff before the qualification data. Nominal recovery
stayed at 12/12. At the two unseen static arrivals, complete records rose
from 1/12 to 11/12 and from 2/12 to 12/12. The combined rule admitted
none of 64 fresh silent records. The rank-based calibration and holdout
apply to the simulated Gaussian noise and the full 655-second opportunity.

Clock error changes the phase with absolute time and needs independent
rate correction or a trajectory search. To stay within half a sample
from a calibrated start, the remaining sample-rate error would be under
about 0.95 ppm for 163.84 s, or 0.24 ppm for 655.36 s. These are timing
tolerances for fixed phase correction rather than measured sensitivity limits.
A clock-rate hypothesis derotates each aperture at its midpoint by the
implied phase ramp across signed FFT bins. The static Fourier bank then
estimates the residual at the logical word midpoint. With joint arrival
fitting, a 1 ppm hypothesis spacing leads to at most about 0.13 sample
of additional error at either edge of a 163.84 s word. Extending this
approach to a wide clock search increases both the work and the number
of searched quiet hypotheses. A pilot's value in that setting includes
any independent clock estimate it supplies, charged against the same
total transmit-energy budget.

The 17-rate experiment uses 4 ppm spacing across −32 to +32 ppm.
The nearest-rate mismatch alone can leave 0.524 sample of displacement
at the word edges. The ±64-sample phase range applies to the word midpoint.
At ±32 ppm the midpoint arrives about 8.39 samples earlier or later
than the start offset. A start near an edge of the static range can
therefore give a midpoint outside the joint search.

With three predeclared hypotheses at −30, 0 and +30 ppm, the receiver
recovered all eight active words in each of two held-out mismatched cases.
Six records in each case closed without additional admissions, compared
with three under separately calibrated static arrival covariance. Both
cases included one transition and one wholly quiet admission after DATA.
The three-rate bank admitted none of the eight shared silent holdouts.
It remains experimental. Its paired offline record cost rose from 1.841 s
to 4.401 s. The coefficient banks occupied 49.43 MiB. A dense ±40 ppm
bank at 1 ppm spacing would occupy about 1.30 GiB of coefficients in the
same layout before other receiver workspace. Dense-search throughput and
field clock distributions remain unmeasured.

The qualified Automatic rule adds the 17-rate bank to the static score
and the energy fallback. At 10 mW it preserved 7/8 nominal closures,
improved the +15 ppm case from 4/8 to 8/8, and improved the two grid
midpoint cases from 3/8 to 6/8 and 7/8. Both policies admitted none of
32 independent silent holdouts. The isolated 655.36 s public receive
record took 22.231 s offline with 311.57 MiB peak process memory on a
Ryzen 5 PRO 5650U. The result applies to the configured 32-copy Moderate
profile. The field noise, free-running epoch acquisition, broader search
geometries and rare false admissions remain open.
[Wider receive-clock measurements](../../_appraisal/algorithms-matrixModem/detector-ui/unassisted-link-check.md#wider-receive-clock-grid)

## A necessary time in the diffuse 2 mW case

At 2 mW, 150 dB net loss and −140 dBm/Hz, a 160 ms tone has
0.032 noise-normalized energy and the 327.68 s word has total energy
about 18.16 dB over noise. Total energy alone overstates usable
information when the per-tone phase is random and unknown.
The following finite-message bound holds even for a receiver with
full complex samples and known timing and statistical channel law.
It uses equiprobable ten-bit words, 90% correct delivery and 1/64
false DATA admission for an entire matched noise opportunity.

Write `ρ=C/N₀` in linear hertz and let `F_s` denote the complex sample rate.
After thermal-noise normalization, a transmitted word under proper
Gaussian fading induces sample covariance `I+(ρ/F_s) R_m`.
The divergence from pure noise is
`tr(A) − log det(I+A)` for `A=(ρ/F_s)R_m`. The scalar inequality
`x−log(1+x) ≤ x²/2` bounds it by `tr(A²)/2`.
The two independent unit-summed-power taps and a unit peak-envelope
waveform imply
`|R_m(i,j)|≤exp(−(π D (i−j)/F_s)²/2)`, where `D` is the full
Gaussian width 2σ. Sum the squared envelope over lags and bound the
decreasing tail by an integral. Over observation support `T`, the
divergence is at most
`T ρ² (1/F_s + 1/(D sqrt(π))) / 2`.
Under independent noise and a uniform given word, the correct-word
event has probability at most `1/(64×1024)`. Applying data processing to
that event requires at least
`d_Bernoulli(0.90 || 1/(64×1024)) ≈ 9.656` nats.
[Finite-energy fading formulation](https://arxiv.org/abs/1507.03843) ·
[Quadratic low-SNR peak-limited fading analysis](https://arxiv.org/abs/cs/0508121)

| Net loss at 2 mW and −140 dBm/Hz | C/N₀ | Necessary time, 0.5 Hz diffuse | Necessary time, 1 Hz diffuse |
| ---: | ---: | ---: | ---: |
| 150 dB | −6.99 dB-Hz | 428 s | 855 s |
| 155 dB | −11.99 dB-Hz | 4,278 s | 8,553 s |
| 160 dB | −16.99 dB-Hz | 42,776 s | 85,529 s |

These are lower bounds on observed support under the specified model.
The delays add milliseconds to emitted support in these examples.
The simulator's finite filtered and interpolated taps approximate the
ideal Gaussian temporal covariance in this derivation.
Real acquisition, channel-law error, and fading variation can require
more time. A path with a stable specular component, reliable measured
phase, or an additional independent receive branch changes the bound's
assumptions. A less stringent false-admission allowance changes the
required divergence. The short finite holdouts in the native experiment
do not certify the bound's 1/64 operating point. The flat-path receive
control consequently establishes a different result from the diffuse
test at the same power and nominal loss.

```sh
python3 _appraisal/algorithms-matrixModem/block-reception/coding_gain.py --unassisted-airtime-bound
```

## Optional emissions

A covered signal that is harder to recognize can still disrupt a
receiver carrying a wanted signal. Actual low probability of interference
requires measuring its wrong words, loss of lock, blocking, AGC recovery,
or audible disturbance at given paths and receive levels. Use an
unassisted-no-cover reference and compare equal payload and delivery
target along with total RF power, transmitted energy and airtime.
Speaker and microphone annoyance is a separate acoustic experiment.
The most useful Helper metric is the improvement obtained for its
actual share of a fixed RF budget. A receiver may benefit from received
pilot phase while the transmitter pays an unfavorable power cost.
[FHSS, victim impairment, and acoustic perception](fsk-fhss-interference.md)
