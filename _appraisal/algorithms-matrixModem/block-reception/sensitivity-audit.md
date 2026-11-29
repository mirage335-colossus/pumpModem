# Fixed-calendar Matrix FSK sensitivity audit

Compare the native per-tone and coherent-window scores with controlled
receiver references on identical input. The fixture uses the narrowed
128-position geometry beginning at 1,475 Hz, eight keyed schedules, 1,024
possible 10-bit words, and 64 rectangular 160 ms tone cells in 10.24 s.
A phase and word are independently drawn on each trial. The 32 keyed
labels each occupy two cells at different positions in the schedule.
The 64 cells are 64 observations of a candidate word and do not represent
64 independently fading or phase-aligned copies.

The three paths are a unit-gain flat reference and the native equal-mean
two-ray Gaussian-scatter generator at 0.5 Hz full 2σ width and 1 ms excess
delay, and 1 Hz and 2 ms. The source uses the native integer and exact
fractional rectangular-tone generators. The known calendar is aligned to
the sample grid. There is no oscillator offset or drift. Unit-variance
complex white noise adds at the receiver. Nominal block E/N₀ before
fading is 8, 14, 18 or 22 dB. The paired inputs share noise and tap histories
across levels. This removes the cover covariance, Helper interference,
receive filter and unknown-epoch acquisition from the earlier
[complete cover demonstration](../detector-ui/README.md#direct-fsk-under-diffuse-hf-fading).
At this geometry the ideal 26 dB thermal-only block example with +10 dB
cover per tone bin converts to about 8 dB effective block E/N₀. This is
an energy-scale reference for the 8 dB row. The real propagated cover
need not have the controlled white noise's covariance.
[Diffuse cover energy model](../../../_ref/algorithms-matrixModem/fsk-diffuse-cover.md#cover-power-and-available-evidence)

## Comparison methods

- **Native energy** retains signed 4-bit IQ, column and row median scaling,
  clipped and rounded 0–15 energy codes, 1- and 5-bin apertures, all
  three coarse arrival offsets, and word standardization.
- **Native coherent** retains coded IQ and coded FFT I/Q, the existing
  time and common frequency hypotheses, 2–64-cell coherent windows, and
  candidate-score standardization.
- **Soft energy, coded IQ** removes only rounding and clipping of the
  normalized energy evidence. **Soft energy, float IQ** additionally
  bypasses the input IQ coder. Both retain the native median scaling,
  apertures, timing hypotheses and word standardization.
- **White-floor energy** sums unquantized selected 1-bin FFT power on
  a known unit white noise floor. Its searched variant uses all three
  native coarse offsets. Its aligned variant uses the exact offset and
  incurs a smaller hypothesis search. The raw comparison also changes
  the 5-bin aperture and word standardization, so its difference from the
  native bank does not isolate the medians. At known alignment this is
  the energy-likelihood ranking for independent equal-mean Gaussian
  gains in the selected bins. The actual simulated two-ray channel is correlated.
- **Known-channel coherent** scores the real AWGN log-likelihood
  `2 Re(sᴴy) − sᴴs` for all candidate waveforms, using the supplied exact
  time, transmit phase and amplitude and both per-sample complex ray
  histories. The scoring cost and information available differ from the
  native search. The reference forms tap-weighted FFT correlations and
  charges both the same-cell and neighboring-cell overlaps in template
  energies. Before sampling, the test compares these scores with direct
  time-domain templates for the transmitted word and two competing
  words in each geometry, with absolute error at most 2×10⁻⁴ log-likelihood
  units. A practical receiver must estimate the channel without this
  information.

Each detector is a distinct hypothesis family with its own cutoff.
Choose the maximum of 119 independent absent-block maxima, then admit
only strict exceedances. The marginal predictive false admission bound
per detector is 1/120 under the matched null and fresh calibration.
At the fixed cutoff, directly count admissions on 120 disjoint null
holdouts. Compare all detectors on 96 separately seeded DATA blocks per
energy and path. This bounded diagnostic does not certify a 1% rate or a
joint operating policy. The same white-noise draws are reused across
geometries. Their common null counts must not be treated as independent
replicates. No message closure or complete receiver throughput is
measured in this one-block test.

## Reproduce

```sh
g++ -std=c++20 -O3 -Wall -Wextra -Wpedantic -pthread -Isrc -Iinclude \
  _appraisal/algorithms-matrixModem/block-reception/sensitivity_audit.cpp \
  src/search_fft.cpp -o /tmp/matrix-fsk-sensitivity-audit
/tmp/matrix-fsk-sensitivity-audit
```

## Results

DATA cells show correct, wrong and absent counts out of 96. All results use the
fixed cutoffs fitted independently from the holdouts.

| Channel | Block E/N₀ (dB) | Native energy | Native coherent | Soft coded IQ | Soft float IQ | White floor, searched | White floor, aligned | Known channel |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| AWGN | 8 | 0/0/96 | 4/3/89 | 0/1/95 | 0/0/96 | 0/1/95 | 0/1/95 | 5/0/91 |
| AWGN | 14 | 4/1/91 | 88/0/8 | 4/1/91 | 3/0/93 | 4/1/91 | 3/1/92 | 93/0/3 |
| AWGN | 18 | 71/1/24 | 96/0/0 | 71/1/24 | 71/0/25 | 83/0/13 | 82/0/14 | 96/0/0 |
| AWGN | 22 | 96/0/0 | 96/0/0 | 96/0/0 | 96/0/0 | 96/0/0 | 96/0/0 | 96/0/0 |
| 0.5 Hz/1 ms | 8 | 0/1/95 | 0/3/93 | 0/1/95 | 0/0/96 | 0/1/95 | 0/1/95 | 23/0/73 |
| 0.5 Hz/1 ms | 14 | 5/0/91 | 0/2/94 | 4/1/91 | 5/0/91 | 8/1/87 | 6/1/89 | 92/0/4 |
| 0.5 Hz/1 ms | 18 | 62/0/34 | 30/1/65 | 62/0/34 | 63/0/33 | 70/0/26 | 70/0/26 | 96/0/0 |
| 0.5 Hz/1 ms | 22 | 93/0/3 | 83/0/13 | 93/0/3 | 95/0/1 | 96/0/0 | 96/0/0 | 96/0/0 |
| 1 Hz/2 ms | 8 | 0/0/96 | 0/3/93 | 0/1/95 | 0/0/96 | 0/1/95 | 0/1/95 | 12/0/84 |
| 1 Hz/2 ms | 14 | 3/0/93 | 0/2/94 | 3/1/92 | 2/0/94 | 4/1/91 | 3/1/92 | 93/0/3 |
| 1 Hz/2 ms | 18 | 66/0/30 | 4/3/89 | 67/0/29 | 68/0/28 | 74/1/21 | 74/1/21 | 96/0/0 |
| 1 Hz/2 ms | 22 | 96/0/0 | 70/1/25 | 96/0/0 | 96/0/0 | 96/0/0 | 96/0/0 | 96/0/0 |

Quiet admissions and thresholds for each method (holdout has 120 draws).

| Detector and path | Cutoff at 8 / 14 / 18 / 22 dB | Quiet admissions at 8 / 14 / 18 / 22 dB |
| --- | --- | --- |
| Native energy | 5.5923967 / 5.5923967 / 5.5923967 / 5.5923967 | 1 / 1 / 1 / 1 |
| Native coherent | 12.698179 / 12.698179 / 12.698179 / 12.698179 | 0 / 0 / 0 / 0 |
| Soft energy, coded IQ | 5.8097971 / 5.8097971 / 5.8097971 / 5.8097971 | 0 / 0 / 0 / 0 |
| Soft energy, float IQ | 5.9667615 / 5.9667615 / 5.9667615 / 5.9667615 | 0 / 0 / 0 / 0 |
| Searched white-floor energy | 111.20759 / 111.20759 / 111.20759 / 111.20759 | 0 / 0 / 0 / 0 |
| Aligned white-floor energy | 111.20759 / 111.20759 / 111.20759 / 111.20759 | 0 / 0 / 0 / 0 |
| Known-channel coherent, AWGN | 12.267293 / 11.946857 / -4.3505251 / -65.384437 | 0 / 0 / 0 / 0 |
| Known-channel coherent, 0.5 Hz/1 ms | 8.1677113 / 5.2620107 / -6.2845158 / -38.668286 | 5 / 5 / 5 / 4 |
| Known-channel coherent, 1 Hz/2 ms | 10.586093 / 9.1351936 / -7.5119929 / -46.501241 | 0 / 0 / 0 / 0 |

The 0/120 cells alone permit a one-sided 95% upper limit of 2.47% at a
fixed cutoff. In particular, 5/120 quiet admissions by the known-channel
reference on the moderate diffuse path at 14 and 18 dB can make that
particular comparison more favorable to it. The disturbed diffuse path
had 0/120 for both coherent methods at all energies, providing a clean
observed comparison in the same direction.

At 18 dB the white-floor search adds 12 correct words and loses none
against the native energy detector in flat AWGN. In moderate and
disturbed diffuse it gains 11 and 9 correct words and loses 3 and 1.
The centered white-floor branch has the same number correct at 18 dB on
both diffuse paths. The white-floor reference changes scoring, noise
assumptions and available apertures. It does not directly measure the
effect of removing one median estimator in a narrow colored or
interfered band. Removing energy quantization alone and then signed-IQ
quantization, while retaining the same scoring, leaves the 18 dB
diffuse totals within two words of the native score. The 18 dB
moderate soft-float comparison has five gains and four losses;
the disturbed comparison has two gains and no losses. These comparisons
show a modest white-floor scoring opportunity and little measured cost
from the two quantizers in this specific noise condition.

At 14 dB on the 1 Hz/2 ms path, the exact channel-informed receiver
recovers 93/96 words compared with 3/96 for native tone energy and
0/96 for the grouped coherent bank. This gap is feasible in the presence
of precise channel information. It does not estimate how much sensitivity
a practical receiver can recover from its two Helper pilots. The flat
reference has a much smaller coherent gap at the same E/N₀, 88/96
versus 93/96, with 0/120 quiet hits for both. This isolates a diffuse
channel mismatch beyond the flat receiver's processing losses. At
8 dB effective block E/N₀ even the reference recovers only 5/96 in flat
AWGN, 23/96 on moderate diffuse and 12/96 on disturbed diffuse.
The moderate result includes a higher empirical false-admission count.
A broad reliable 10-bit link at that block energy would require more
energy, a different waveform or a different recovery target.

The 64-cell geometry integrates for 10.24 s. In 800 Hz of white noise,
18 dB block E/N₀ corresponds to about −21.1 dB signal power relative to
the integrated noise, and to −0.06 dB relative to white noise in a
6.25 Hz tone bin. Earlier active-word calculations found that two copies
instead of one improve the ideal coherent sensitivity by 3.01 dB at the
same tone duration and double the airtime. At equal block energy their
ideal known-phase AWGN inner products are the same. Fading can add
diversity, conditioned on how the copies sample it. This experiment only
measures the two-copy geometry. [Copy count and ideal energy bounds](../../../_ref/algorithms-matrixModem/fsk-coding-gain.md#one-copy-versus-two-at-the-same-tone-duration)

The final run took 14.18 s on a Ryzen 5 PRO 5650U with 12 visible logical
CPUs and three independent channel workers. The underlying receiver source
was revision `4149d06e`. Warning-enabled compilation and the sample-level
likelihood controls passed. Equal-level columns and identical draws are
paired. This timing is experiment turnaround and provides no estimate
of real-time receiver service.
