# Matrix FSK sensitivity versus active airtime

This bounded native experiment compares two, four and eight scheduled
label copies at one fixed FSK power per trial. A 10.24 s block contains
64 contiguous 160 ms tone cells and two observations of each of its
32 masked labels. Longer words use consecutive keyed block ordinals with
one common ten-bit payload. Each ordinal defines new labels and placements,
with two copies of its labels within that block. The receiver retains every word's evidence
until the declared duration ends and then makes one decision. The test
uses the same soft-evidence code as the Matrix prototype in the
128-position DATA band. It does not supply fading paths to the receiver.

## Signal and admission controls

The source builds the four-block waveform and noise together. Each
paired comparison has one constant transmit phase and one path
realization through the long burst. The two diffuse profiles use equal
average-power independent Gaussian-scatter rays, at 0.5 Hz full 2σ
width and 1 ms excess delay or 1 Hz and 2 ms. The short transmission is
ended at its designated boundary and retains its own delayed tail.
One arrival hypothesis is exactly aligned. The two-hypothesis
control searches that offset and a 64-sample late aperture using the
same input. There is no Helper, propagated artificial cover, acquisition
or unknown carrier offset in this comparison.

The three scored receiver paths are diagonal tone energy, bounded
channel-statistical covariance and one common-phase coherent sum.
They share the native FFT and its block-level noise-floor estimate.
Energy and covariance add candidate excess and its null variance
across the blocks before standardization. The flat path adds the
corrected complex projections before taking the complete word's
power. The covariance weights use the named channel's width and delay
and retain bounded lags within each native block. They do not use the
simulated path's instantaneous gain or compute inter-block cross-terms.

The three nominal active durations are 10.24, 20.48 and 40.96 s.
The power axis is the nominal **10.24 s reference E/N₀** before fading.
At a given value, the transmitted power and noise density are the same
for all durations. Dividing this reference energy by 10.24 s gives
`C/N₀` in linear hertz, or subtract 10.10 dB for dB-Hz. Four times the
active airtime adds 6.02 dB of FSK energy. The coherent sensitivity
reference gains roughly 3.01 dB per duration doubling. In the weak-tone
limit, independent unknown gains and diagonal energy can approach
1.51 dB per doubling. Observed gain depends on phase, frequency and
time correlation, hypotheses and the required error rate.

Null calibration always observes **40.96 s**. It takes the maximum
over four two-copy, two four-copy or one eight-copy arrival opportunities,
then over all 1,024 word and applicable timing hypotheses for the method.
The cutoff is the largest score in 63 calibration exposures.
Strict exceedance has a marginal predictive bound of 1/64 per method and
designated listen interval, under exchangeability with fresh calibration.
Each cutoff has 96 independent white-noise holdout exposures. Those
checks validate the experimental operating point without certifying a
precise stationary field false-admission rate. The three channels share
their noise draws, so repeated counts do not add independent evidence.
One or two timing hypotheses share their inputs and are calibrated
separately. The receiver methods also have separate thresholds.

The experiment reserves 72 paired active draws per power and incident
path, using a 2 dB grid from 6–16 dB in AWGN and 10–22 dB in diffuse
conditions. The reported 50% and 90% intervals bracket the first
observed grid crossing. They have finite sampling uncertainty and do
not represent fitted detection thresholds. This is a configured-word
test. It leaves previous two-quiet closure, complete throughput,
colored interference and broad synchronization qualification to
their own experiments.

## Reproduce

```sh
g++ -std=c++20 -O3 -Wall -Wextra -Wpedantic -pthread -Isrc -Iinclude \
  _appraisal/algorithms-matrixModem/block-reception/airtime_sensitivity.cpp \
  src/search_fft.cpp -o /tmp/matrix-fsk-airtime-sensitivity
/tmp/matrix-fsk-airtime-sensitivity
```

## Measured sensitivity

The full paired run took 18.59 s with three independent channel
workers on an AMD Ryzen 5 PRO 5650U. A warning-as-error verification
build checked cached and direct accumulation for all 1,024 words,
then reproduced all 54 threshold rows and 360 DATA rows in 20.38 s.
These are experiment runtimes.
The final shared receiver with local PSD estimation and bounded bin
evidence was rerun. All reported brackets, null thresholds and key DATA
counts were unchanged. Seven DATA rows in the flat-phase misuse
control on diffuse paths each changed by one word, with no change in
that control's conclusion.
The following observed power brackets use both timing hypotheses
and the 10.24 s reference dB axis. The third entry in each list
uses four times the first entry's active airtime.

| Channel and receiver | 50% at 2, 4 and 8 copies | 90% at 2, 4 and 8 copies | Null admissions at 2, 4 and 8 copies, out of 96 each |
| --- | --- | --- | --- |
| AWGN, flat coherent | (10, 12], (8, 10], ≤6 | (12, 14], (10, 12], (6, 8] | 0, 0, 0 |
| Moderate, energy | (16, 18], (14, 16], (12, 14] | (18, 20], (16, 18], (14, 16] | 0, 0, 3 |
| Moderate, covariance | (14, 16], (12, 14], ≤10 | (16, 18], (14, 16], (10, 12] | 1, 0, 1 |
| Disturbed, energy | (16, 18], (14, 16], (12, 14] | (18, 20], (16, 18], (14, 16] | 0, 0, 3 |
| Disturbed, covariance | (14, 16], (12, 14], (10, 12] | (16, 18], (14, 16], (12, 14] | 2, 0, 3 |

Using one timing hypothesis changes the 90% flat four-copy bracket to
(8, 10] and the 90% moderate energy four-copy bracket to (14, 16].
Both diffuse covariance branches have the same brackets at either search
width. The common-phase route stayed below 50% for both diffuse
channels even at 22 dB on this grid. It is an informative flat control
and gives an unsuitable diffuse receiver by itself.

At 16 dB and two copies the moderate path improved from 31/72
correct with diagonal energy to 61/72 with covariance. The disturbed
path improved from 20/72 to 40/72. At 12 dB and eight copies the same
comparisons were 27/72 to 68/72 and 19/72 to 52/72. The covariance
receiver admitted no wrong words in those four comparisons. Energy
gave one and two wrong words in the eight-copy moderate and disturbed
results. Moderate covariance at 12 dB went from 5/72 at two copies
through 27/72 at four to 68/72 at eight. This demonstrates the benefit
of accumulating weak evidence under both channel laws.

On the tested grid four times the airtime lowered the observed
90% crossing by 6 dB in flat AWGN and moderate diffuse fading, and
4 dB in disturbed fading with covariance. Each endpoint has a
2 dB bracket and 72 DATA draws. The results resolve the trend but
do not establish an exact scaling exponent. Energy alone shifted its
diffuse crossings by 4 dB on this grid. Its result differs from the
asymptotic weak independent-fade calculation because of varying finite
per-tone SNR, correlated fading, paired noise and calibration.

An optimistic AWGN converse uses one known phase and one aligned
slot at a time. If all 1,024 words are equiprobable and aggregate
quiet admission is at most `a = 1/64` for the listen interval, a
correct decision on its selected uniformly random word has probability
at most `a/1024` under noise. The optimal Gaussian projection for that
event requires at least
`(PhiInv(1-a/1024) + PhiInv(0.9))^2 / 2` in linear word E/N₀, or
11.72 dB, at 90% recovery. The observed flat coherent 90% brackets
are 12–14 dB of actual word energy with two and eight copies after
including the eight-copy 6.02 dB airtime offset. This places the
flat result within a few dB of the optimistic limit at this observed
operating point. The calculation does not qualify the fitted threshold
or establish that gap for diffuse conditions.
[Finite-energy Gaussian tests](https://people.lids.mit.edu/yp/homepage/data/journal_eneff.pdf)

## Published scaling reference

The WSJT-X developers report FST4W 50-bit success thresholds at a 2.5 kHz
noise reference. Extending 109.3 s to 286.7 s, 887.5 s and 1792 s gains
4.0, 8.9 and 12.0 dB of sensitivity respectively, compared with
4.19, 9.10 and 12.15 dB of additional energy at fixed power. These
submodes change their symbol rate and aperture along with duration.
They give a useful example of nearly constant energy efficiency for a
family of weak-signal modes. The result does not set a broad-spread
HF target for contiguous 160 ms tones.
[WSJT-X User Guide, Table 7](https://wsjt.sourceforge.io/wsjtx-main_en.html#_summary)

FT8's published 50% decode measurements at 0.5 Hz/1 ms and 1 Hz/2 ms
were −18.8 and −18.6 dB in 2.5 kHz. With 12.64 s of active transmission,
those figures are 26.2 and 26.4 dB message E/N₀, or 7.33 and 7.53 dB per
payload bit. WSPR's −31 dB in the
same reference bandwidth at 110.6 s is 23.4 dB message E/N₀.
Their payload, codebook, synchronization and admission policies differ
from this ten-bit scheduled receiver. A common channel and power
reference informs comparison but does not establish practical parity.
For scale, dividing the tested moderate two-copy covariance 50%
bracket by ten information bits gives 4–6 dB of FSK energy per bit.
The FT8 diffuse and WSPR conversions above are about 7.3–7.5 and
6.4 dB per bit respectively. The prototype result leaves acquisition and metadata
out, so it gives no comparable whole-emission sensitivity.
[Franke, Somerville and Taylor, 2020, Table 6](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) ·
[Weak-link sensitivity and reference planes](../../../_ref/algorithms-matrixModem/fsk-weak-link-sensitivity.md)
