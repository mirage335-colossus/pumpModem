# Interpreting the HF measurements

These are historical measurements from the [29 December field session](../README.md).
The [replay procedure](../replay.md) uses the maintained native receiver.
The research tables retain the names used in the original experiments.
In grouped text files, bracketed filenames mark the original records.
A score, a known-waveform fit and a completed message answer different
questions. Never add their counts together.

## Initial duration sweep

The [12-recording table](initial/recordings.csv) links each stream to
its original short-look result, coherent-symbol result and top-ranked
word in a separate offline search. The [ranker](initial/rank.txt)
used 1.024 s coherent blocks, 13 carrier centres and ±1.5 s at 1 ms
steps. Five recordings ranked 1004 first. The ranker always picks a
winner and lacks a quiet check. Only two recordings completed natively.
Their best filtered scores were 10.48 at +1 Hz on third and 12.58 at
+0.5 Hz on fourth. Both also delivered at zero correction.

[Known-waveform comparisons](initial/matched.txt) suggested roughly
−30 to −32 dB in 2,500 Hz on those successes. The estimates use decoded
identity, chosen delays and reference samples. They are unsuitable as
blind detector inputs. See [noise and line trials](../if/README.md)
for the [perturbation results](initial/replay-results.png).

## Reduced drive and longer holds

The [eight-recording table](deep/manifest.csv) and [methods](deep/methods.md)
connect the Oregon trials to the experiments using their backgrounds.
The 10:28 UTC reception at W7PUA survived 16/16 additions at +1 dB noise,
14/16 at +2 dB, 4/16 at +3 dB and 0/16 at +4 dB with one fixed tuning
correction. See [measured margins](deep/margins.txt). The weaker KK6PR
recording completed only experimentally. Its estimated −35 dB SNR
does not establish a calibrated 138 dB path at 2 mW.

On that pair the mean W7PUA fit of −0.484375 Hz let the experimental
receiver complete at KK6PR with one centre. Zero failed and the full
bank also succeeded. [The reverse transfer and a cross-region estimate](deep/recheck-air.txt)
lacked consistent fits. Review the [disjoint channel fits](deep/recheck-channel.txt)
and [background controls](deep/recheck-controls.txt) before using an
oscillator prior. No GPS-disciplined field comparison was made.

The [paired counts](deep/sensitivity.csv) used simulated signals and
recorded backgrounds. At 327.68 s and −35 dB, the experimental energy
search completed 20/24 and the carrier-aided native comparison 6/24.
The [pooled variant](deep/pooled5.csv) reached 21/24 on reused inputs
with DATA decisions only. In these filenames, 4 and 5 refer to 163.84 s
and 327.68 s. Keep the [recorded-background experiment](deep/methods.md#recorded-background-with-simulated-signals)
separate from the [native simulations](deep/native-trials.csv) and the
[reduced drift model](deep/drift.csv). The latter omits full waveform
reception and physical closure.

At the assumed 2 mW and −134 dBm/Hz, nominal SNR in 2,500 Hz is about
103.03 dB minus net loss in dB. At 146 and 150 dB the native simulated
receiver completed one case each using an experimental daily drift
search. The fixed-frequency scores were below threshold. A later
session simulation with disciplined RF and baseband reported 7.389
against 7.351 for 18.2 hours of DATA at 150 dB with a 68-minute
blackout. This single marginal result came from the session report,
outside the native trial table. The [reference and propagation study](../../../../../_appraisal/algorithms-matrixModem/detector-ui/long-link-check.md#gpsdo-and-a-shared-shift-reference)
also records failure from a common propagation offset. Simulated
duration or link loss is not a field performance limit.

## Fixed DATA duration, different tone lengths

The [15-recording table](paired/trials.csv) uses `-` for no completion
and blank cells for inapplicable cases. `-inf` denotes no positive
estimated excess. A and A2 already have 640 ms tones. B and B2 have
2.56 s tones. The historical native test tried ±3 Hz in 0.5 Hz steps
on A and 0.125 Hz on B with residual radii of 0.49 and 0.09 Hz.
Reusing a recording at several carrier offsets still yields at most
one field reception.

The experimental decoder tested every word over ±1.5 s in 40 ms steps,
normalized powers against the 16 positions and clipped ratios at five.
The [first search](paired/search.txt) required a score of 6.5, both
alternating halves at least 3, a lead of 1 over another word and no
accepted next ordinal in the physical quiet tail. The [matched test](paired/matched.txt)
added after B gave both integration lengths the same B grid and raised
the score cutoff to 8.5. The four shorter sections still recovered both
B recordings. Moving the declared opening by 30 s gave
[no completions](paired/shifted.txt). This overlaps real DATA.

The [noise trials](paired/noise.csv) reuse the two other Virginia tails
in cyclic order. For each tail take 169.5 s beginning 172.5 s after
nominal playback. Match the quiet power in a 1 kHz band and scale each
added background by `sqrt(10^(increase_dB/10) - 1)`. The original already
contains noise. See the [individual decisions](paired/mixtures.txt).
The initial four-section search completed B and B2 at +3 dB. At the
stricter cutoff only B2 survived that increase. The full-tone experiment
on A2 reached +6 dB at the original cutoff and +3 dB at the stricter
one. Native A2 reached +3 dB. Background alone never completed.
These mixtures differ from the [later single-envelope stress replay](../../../../../docs/validation.md#coherent-sections-on-30-m).

Only B2 passed the prespecified Virginia [split-fit check](paired/channel.txt).
Alternating 10.24 s groups estimated 109 and 106 ms, −1.5625 and
−1.59375 Hz. Evaluate each subset using the other subset's fit. Reject
disagreement above 3 ms or 0.4 Hz, fits at the bounds or nonpositive
excess in either subset. B disagreed by 111 ms. A2 frequencies differed
by more than 1 Hz. The [B2 estimate applied to A2](paired/prior.txt)
scored 12.43, compared with 12.05 at zero and 13.93 after search.

B2 gained 4.33 dB of contrast per block at 2.56 s compared with 640 ms,
with one quarter as many blocks. Its respective 2,500 Hz SNR proxies
were −31.6 and −29.9 dB. The separate [seven-bin estimator](paired/power.txt)
used a 140 ms delay, seven centred bins per 640 ms tone and the mean
of 18 guard bins at ±6 through ±14 spacings. Subtract seven times this
mean and divide the excess by one-bin noise and by 1,600. Check −20
and +300 ms and a quiet window 172 s later. The exploratory estimates
were −28.8, −28.7 and −27.2 dB for B, B2 and A2. The last corresponds
to approximately −33.2 dB with +6 dB added noise. Time selection,
fading, AGC, interference, fractional rates and energy outside the
chosen bins all limit these estimates.

The trial design cites [ITU-R F.1487](https://www.itu.int/rec/R-REC-F.1487/en)
for channel models and [NIST on disciplined oscillators](https://tf.nist.gov/general/pdf/2871.pdf)
for clock context. The site and receiver results come from the files above.
