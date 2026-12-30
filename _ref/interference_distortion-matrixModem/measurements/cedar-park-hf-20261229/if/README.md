# IC-7100 passband and interference checks

These [Cedar Park](../README.md) measurements answer two different
questions. A local USB IF recording measures the radio's passband. A
replay of a remote USB audio recording probes the Matrix detector and
its line suppression. Keep the two receive paths separate.

## Local USB IF

The radio supplied real mono signed 16-bit little-endian audio at
48 ksample/s in FM FIL1, with the dial at a nominal 12 kHz IF.
Five randomized sweeps each around 5 and 10 MHz yielded 310 half-second
records. The two carriers faded. Repeated centre visits bracket the
other offsets in the [5 MHz](sweep3-carrier.csv) and
[10 MHz](sweep10-carrier.csv) measurements. Using median background
spectra gave this [relative response](IF-response.csv).

| Criterion | Lower offset | Upper offset | Width |
|---|---:|---:|---:|
| −3 dB relative to centre, contiguous | −7.12 kHz | +3.86 kHz | 10.98 kHz |
| −6 dB relative to centre | −8.54 kHz | +8.46 kHz | 17.00 kHz |
| −10 dB relative to centre | −8.73 kHz | +8.67 kHz | 17.40 kHz |
| −3 dB relative to peak | −5.67 kHz | +2.36 kHz | 8.03 kHz |

![Measured IC-7100 IF response](IF-response.png)

The peak lies about 1.6 dB above centre near −3.1 kHz. Near +6.8 kHz
the loss is about 5 dB and at ±9 kHz it reaches about 17–19 dB.
Allow an edge penalty when budgeting a weak signal across 17 kHz.
Check the operating filter, direction and centre before using this
response on another radio or mode. The upper −3 dB crossings on the
two HF sweeps differed by about 0.4 kHz.

The IF files preserve the original acquisition records, including the
tuning order. In each record, read three space-terminated ASCII integers
(cycle, host Unix milliseconds at readout, signed offset in Hz), then
exactly 48,000 bytes of PCM and a line feed. The dial is the reference
frequency minus the offset. The PCM can contain line feeds.

| File | Reference | Complete records |
|---|---:|---:|
| [sweep3.raw](sweep3.raw) | 5 MHz | 155 |
| [sweep10.raw](sweep10.raw) | 10 MHz | 155 |
| [sweep590000.raw](sweep590000.raw) | 590 kHz | 87 |
| [sweep1300000.raw](sweep1300000.raw) | 1,300 kHz | 69 |

Discard the first 4,800 samples of each record. Average the power
spectra of four consecutive 4,800-sample Hann windows, convert to dB
and subtract the median from 7.5 to just below 16.5 kHz. Take the
median over records at each frequency, smooth with a 31-bin boxcar
on the 10 Hz grid and subtract the mean over ±150 Hz around 12 kHz.
The interval columns resample whole cycles 300 times within the two
bands, five cycles per band with replacement. They exclude systematic
uncertainty in the measurement method and receiver gain.

An independent comparison used simultaneous mirrored AM sidebands,
referenced to the phase of each carrier. Ten-bin pairs with normalized
coherence ≥0.90 yielded [1,768 pairs at 590 kHz](590000-pairs.csv)
and [897 at 1,300 kHz](1300000-pairs.csv). Median absolute residuals
between the measured and predicted power differences were 0.31 and
0.42 dB. The pairs overlap and the final local sweep stopped early.

The 41 s [30 m](if10137500_1798536961615.flac) and
[40 m](if7075500_1798537003214.flac) IF captures produced
[8](ft30.txt) and [14](ft40.txt) FT8 decodes. This checks the receive
path only. The later [30 m audio survey](../local/af10136000_1798545435326.flac)
used audio output and informed site selection.

## Interference added in offline replay

The initial tests held carrier correction fixed at +1 Hz on
[third](../air/third-or2.flac) and +0.5 Hz on
[fourth](../air/fourth-kk.flac), selected from the original successes.
Both needed correct DATA and physical completion. Levels here reference
the captured 2,500 Hz in-band power, which includes background.

- [Extra Gaussian noise](../analysis/initial/stress.txt) gave 7/12
  completions at +1 dB on third and at +2 dB on fourth. Both gave 0/12
  at +6 dB. Site and duration changed together. At 0.11 Hz sinusoidal
  wander, each gave 4/4 at ±0.5 Hz, 3/4 at ±1 Hz and 0/4 at ±2 Hz.
  Removing one quarter of DATA gave 3/4 each. Removing half gave
  0/4 and 1/4. Erasures removed background too.
- On third, [eight on-grid stationary tones](../analysis/initial/guard.txt)
  tested individually defeated the guard at −22, −20, −18 and −15 dB.
  At 0, +10 and +20 dB the guard restored all eight at each level.
  [Turning it off](../analysis/initial/guard-off.txt) lost those strong
  cases. Check for damage below the line detector's activation level.
- An experiment estimated stationary lines in overlapping eight-second
  windows, then moving lines over half a second using slopes of both signs
  from 40 to 160 Hz/s in 10 Hz/s steps. Four swept tones used +83,
  −127, +101.3 and −72.7 Hz/s, resetting every 500 Hz. The
  [original](../analysis/initial/original.txt) and
  [experimental](../analysis/initial/tracked.txt) counts below cover
  four off-grid carriers or four sweeps on each of the two recordings.

| Added line | Original | Experimental |
|---|---:|---:|
| Stationary, −22, −18, −15 and −10 dB pooled | 0/32 | 32/32 |
| Stationary, 0 dB | 8/8 | 7/8 |
| Swept, same four lower levels | 20/32 | 32/32 |
| Swept, 0 dB | 0/8 | 7/8 |

The experimental filter lost one strong-carrier result. Its
[41 controls](../analysis/initial/offair.txt) reused one 172 s
post-message window of fourth at KK6PR, starting at 197 s.
None admitted DATA. A longer wanted tone could itself look like a
stationary line. Recheck that failure mode before extending any filter
to longer holds. See the [independent background test](../analysis/deep/methods.md#added-interference-and-interruption)
for a DATA-only comparison and the [previous day's strong-signal
counterexamples](../../cedar-park-hf-20261228/README.md#receiver-priorities-supported-by-these-recordings).

The field report cites [adaptive interference characterization](https://www.ion.org/publications/abstract.cfm?articleID=19819)
and [parametric coherent cancellation](https://iopscience.iop.org/article/10.1088/1538-3873/ada186)
as background. The performance figures here come from the archived
experiments.
