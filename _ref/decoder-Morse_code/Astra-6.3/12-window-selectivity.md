# Morse window selectivity and correlated noise

This theoretical calculation, dated 18 December 2026, compares the exact
finite Hann shapes used by the native Morse receiver with a proposed
20 ms shape. Both use 8,000 samples per second and a 5 ms hop. It explains
why a longer window can improve separation of nearby stations while making
noise excursions persist across more detector decisions. It does not measure
character accuracy or establish a decoding threshold.

For a window of N samples, define

```text
w[n] = (1 - cos(2*pi*n/(N-1))) / 2
response(f) = |sum(w[n] * exp(i*2*pi*f*n/8000))|^2 / sum(w[n])^2
rho(h) = sum(w[n] * w[n+h]) / sum(w[n]^2)
```

The correlation sum includes only overlapping samples. For independent
proper complex Gaussian input, two overlapping complex tone measurements
have correlation magnitude rho. Their squared magnitudes have correlation
rho squared. A carrier-dependent phase rotates the complex correlation
without changing its magnitude. Real audio away from DC and Nyquist is an
approximation to this proper complex model. The response calculation uses a
steady complex tone and excludes the real signal's opposite-frequency image,
keying transients, filtering, fading and other stations.

| Window | Hop | Power correlation at adjacent hops | Response at 95 Hz offset | Response at 150 Hz offset |
| --- | --- | ---: | ---: | ---: |
| 10 ms, N = 80 | 5 ms | 0.0250777673 | -5.24761952 dB | -14.91147165 dB |
| 20 ms, N = 160 | 5 ms | 0.4298564310 | -32.90732375 dB | -61.97214687 dB |

For the dual-resolution timing trial, both complex tone sums were divided by
their own sample counts N. Under independent unit-variance noise the resulting
variance is `sum(w[n]^2)/N^2`. The 80-sample to 160-sample ratio is
1.9874213836. This normalization is specific to that measurement. Dividing
by the coherent gain `sum(w[n])` instead would change the ratio.

The longer window has a useful selectivity advantage at the approximately
95 Hz spacing present in the Wikimedia recording. It also makes adjacent
noise powers much more correlated. Counting three consecutive threshold
crossings cannot be treated as three independent confirmations. The shortest
24 ms dot in the current 50 WPM fixture remains longer than a 20 ms window,
but partial-window edges and gaps still require measurement.

The receiver currently compares its center power with the mean of two
instantaneous side powers. As an illustrative independent-noise model,
one exponential power X and the mean Z of M independent exponential powers
with the same mean satisfy

```text
Pr(X > r*Z) = (1 + r/M)^(-M)
```

For M = 2 and r = 4 this is 1/9 per decision. Existing peak gates, timing
checks and correlated spectral samples change actual text output, so 1/9
is not the receiver's false-character probability. The calculation shows
why a small random reference denominator deserves attention.

Replacing the mean with an order statistic also changes threshold scale.
For four independent exponential reference powers of mean mu, the expected
second-smallest value is 7*mu/12. Multiplying that lower median by 12/7
restores its mean. The mean of the two middle values has expectation
5*mu/6 and needs a factor of 6/5. This mean normalization does not by itself
calibrate a false-alarm probability. Window overlap, colored noise and
contaminating stations require explicit sampled checks.

## Three coherent observations

A follow-up uses three copies of the short Hann shape, shifted by 0, 40 and
80 samples. Phase-align each complex output to the middle time before
combining with weights 1/4, 1/2 and 1/4. The equivalent length-160 window
in the reproducer scales the weights by two to keep normalization by N.
Relative to the short shape the amplitude response gains a factor
`cos(pi*f*40/8000)^2`, placing double zeros at ±100 Hz. At 95 Hz the
result is −49.46188758 dB and at 150 Hz it is −20.93207156 dB. The
single 20 ms Hann window has much better rejection at 150 Hz. The new
adjacent-hop power correlation is 0.4941901994 under the same Gaussian
assumptions. Selectivity and near-independent noise samples cannot both
be inferred from the 5 ms hop.

For six independent exponential reference powers of unit mean, the third
and fourth smallest have expectations 37/60 and 57/60. Their sum therefore
needs a scale of 60/94 to estimate the mean. The receiver uses 90/94,
adding 50 percent margin. This margin is empirical. Reference-bin overlap,
structured interference and the threshold hold times prevent interpreting
that number as a false-alarm probability.

## Reproduction

The adjacent [standalone calculation](window_selectivity.cpp) uses only the
C++ standard library. It is a theoretical reference, with no operating modem
or persistent receiver state. From the repository root, run

```sh
c++ -std=c++20 -O2 _ref/decoder-Morse_code/Astra-6.3/window_selectivity.cpp -o /tmp/datapump-window-selectivity
/tmp/datapump-window-selectivity
```

## Implications and evidence limits

One bounded candidate uses a 20 ms center measurement with several farther
reference frequencies, a normalized robust reference aggregate and roughly
100 ms smoothing of the noise estimate. It should preserve the 5 ms hop and
the existing duration/edge-offset model. A separate candidate can use the
longer window for frequency admission and a short-window envelope for edge
timing, aligning their center timestamps before comparing them. Either
candidate must retain the existing room, cancellation, 8–50 WPM, final-letter
and message-separation checks. Use exact synthetic two-sender mixtures and
held-out noise seeds to determine improvement. More plausible-looking words
in an untranscribed recording cannot establish correctness.

The [retained receiver design discussion](07-implementation-options.md#what-reaches-the-timing-stage)
already recommends multiple observation scales and warns that overlapping
measurements share noise. The [FLDigi CW manual](https://www.w1hkj.org/FldigiHelp/cw_configuration_page.html)
describes narrow baseband filtering and cautions that impulse noise can excite
ringing. This supports checking impulsive input as well as Gaussian noise.

[Makovetskyi et al., Sensors 2026](https://doi.org/10.3390/s26175543)
compare robust noise estimates and temporal confirmation for sensor events.
Their events last five seconds and their confirmation adds 2.6 seconds of
latency. Section 4.1 explicitly acknowledges correlation in the threshold
excursions. Those scales and thresholds cannot be transferred directly to
Morse dots. The paper is a useful recent warning to match the detection
statistic, reference distribution and confirmation latency to the task.

[Hindman and Cantley, TEMPO 2026](https://doi.org/10.1088/2634-4386/ae84f7)
encode timing as dual-channel spike trains. Their
[published implementation](https://github.com/tessercode/tempo)
does not qualify separation of simultaneous audio carriers. Its measured
human-timing evidence remains relevant to the downstream timing assumptions,
as discussed in the [retained timing audit](10-timing-audit.md).

The current experiment's observed decoder changes and rejected variants
belong in the maintained [Morse reception guide](../../../docs/legacy-morse.md).
This calculation and its assumptions remain research material independently
of which detector is adopted.
