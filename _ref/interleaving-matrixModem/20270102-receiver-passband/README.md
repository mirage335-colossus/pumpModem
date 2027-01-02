# Matrix coded FSK with a partly missing receive band

2 January 2027 UTC · Native CPU receiver, Linux Release build. The starting
point was `909aeb7712b6`, including the [JO-97, AO-73 and SO-50 study](../../satellites/20270102-satellite-reception/README.md).
The test here is deliberately independent of those recordings, spacecraft,
time slots and payloads.

Across both sets of fixed-frequency trials, the receiver completed
**72/72** words with a flank or central band removed from both the
signal and the noise, up from **23/72**. The sensitivity change was
within 1 dB of the keyed energy estimate in 58 cases and within 2 dB
in 70. The median difference was −0.26 dB, with a range of −2.57 to
+2.77 dB. None of the 120 fixed-frequency cases completed at 2 dB-Hz.
All 120 completed at 34 dB-Hz. The wide hopping results below show why
these figures cannot be applied to every search.

**Losing half the received signal energy gives a useful 3.01 dB reference.**
The amount of occupied bandwidth lost can give a different answer. The
keyed placements, transitions, actual filter and drift determine the
energy. For each transmitted DATA word we measure

```text
L = 10 log10(sum |unfiltered DATA|² / sum |filtered DATA including tail|²)
excess = filtered input C/N0 at the observed hit − flat hit − L
```

The [noncoherent combining review, sections 4.4–4.5](../Fable-5.2/reviews/review-noncoherent-mfsk-partial-loss-and-combining.md)
explains when the energy comparison is exact. It assumes unchanged
independent noise degrees of freedom for the unknown-loss sum.
A receiver filter usually attenuates noise too. Later noise may hide a
notch. Correlated apertures, wrong words sharing placements, timing,
interleaving depth and the number of distinct surviving observations
affect the actual decision. A filter that removes the distinctions between
two words can make them indistinguishable however loud the surviving
tones are. This study does not change the scheduler's declared margins.

## How to read the measurements

[Paired results](decisions.tsv) contain one row per geometry, trial and
filter. `completed` means the correct word and ordinal followed by a
scored quiet opportunity with no pass-end shortcut. Wrong DATA, duplicate
delivery or completion without DATA fails the test. `retained_cn0` is the
target in dB-Hz. For a filtered case the transmitter level is raised by
the measured L, relative to the same broadband noise density. This is a
controlled comparison of receive sensitivity, not an RF power recommendation.
The word-mean reference includes the hopping schedule's gaps.

The fixed-frequency cases also use input levels of 2 and 34 dB-Hz and six
bisection probes. The recorded miss and hit bound a local transition to
0.5 dB. A single realization need not vary monotonically. Two such endpoints
can contribute up to 0.5 dB of difference error even in the monotone case.
`NA` indicates an unmeasured or unbracketed result. The hopping
cases use separate 34 and 44 dB-Hz probes. Those columns use input C/N0
before the filter. This is neither recorded SNR in a particular noise
bandwidth nor a probability of success.

### Fixed frequency

| Four copies, four trials per filter | Windows | Remaining C/N0 | Before | After | Median excess, four non-flat filters | Largest excess |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Spread, 10 looks, 32 positions | 1 | 17 | 8/20 | 20/20 | +0.04 dB | +0.91 dB |
| Coherent, 4 looks, 64 positions | 1 | 14 | 20/20 | 20/20 | −0.53 dB | +0.24 dB |
| Compact FM alphabet, 4 looks, 16 positions | 1 | 17 | 12/20 | 20/20 | −0.57 dB | +0.41 dB |
| Spread, 4 looks, 32 positions, wide offset search | 6 | 21 | 8/20 | 20/20 | +0.39 dB | +2.77 dB |

When the same FIR removed signal and input noise, 16 of 48 completed
before and 48 of 48 after. Actual energy loss ranged from 1.51 to 4.06 dB.
Median excess was −0.31 dB, with observed extremes of −2.57 and +2.77 dB.
The flat and signal-only controls each completed 16/16 in both versions.
The signal-only notch had median excess +0.25 dB. Trials 0–1 exposed the
initial defects. Trials 2–3 used additional payloads, onsets, ordinals and
noise draws. All four influenced subsequent validation. These paired cases
reuse noise across filters and levels and do not constitute independent
field trials.

### Additional trials with carrier offsets

The [offset table](offsets.tsv) uses two other payloads, noise draws and
onsets. Trial 0 applies a positive offset and trial 1 its negative.
The displacement is 10 Hz for spread and compact, 0.05 Hz for coherent,
and 117 Hz for the six-window search. The receiver keeps the original
search limits. Rotation precedes filtering, so losses are remeasured.

The original receiver completed 23/40. The first passband-aware bank
completed 38/40 with the receiver settings frozen (`bank` columns).
The two misses were compact at the low cut. Their local hits were both
26.5 dB-Hz, more than 8 dB above the energy estimate. At the known delay
the bank itself scored the correct winner at 10.61 and 9.75 against 8.5.
The full receiver scored no DATA at the target. Bypassing the ordinary
upstream line analysis moved the hits to 18 and 19 dB-Hz. Bypassing
dense lines, sweep tracking, transient limiting or opening treatment
individually left both at 26.5. The first diagnostic used isolated
projections only. It did not establish reception.

The one-sided noise reference below gave hits at 18 and 19.5 dB-Hz.
All 40 completed through the full receiver, including 24/24 with the
input noise and signal filtered. Across these 24 the median excess was
−0.13 dB and the largest +1.25 dB. These results guided a repair and
are now regression cases. They are no longer independent validation
of the final tuning. Both compact runs are in the short test.

### Hopping with a fixed receive filter

| Four looks, 32 positions, two trials per filter | Remaining C/N0 | Before | After | At 34 dB-Hz, before → after | At 44 dB-Hz, before → after |
| --- | ---: | ---: | ---: | ---: | ---: |
| 145 MHz, 6 side bins | 23 | 7/10 | 10/10 | 10 → 10 | 10 → 10 |
| 450 MHz, 16 side bins | 26 | 4/10 | 5/10 | 6 → 8 | 7 → 10 |
| 450 MHz, same radius and five additional local windows | 26 | 10/10 | 10/10 | 10 → 10 | 10 → 10 |

This is dehopped baseband with 1.37 radians of phase change per 400 ms
dwell. It does not qualify RF retuning, a moving RF notch, Doppler tracking,
or arbitrary carrier offsets. The broad single window is the main limit.
One centered tone inside a 33-bin aperture at two-bin spacing contributes
to **17 of 32** possible positions. Increasing the carrier uncertainty
reduces the discrimination of each surviving placement. The existing
six-window option retains a broad trial alongside more selective ones.
This change adds no windows and does not switch that option on.

[Diagnostic scores](aperture.tsv) are from an earlier, instrumented bank
with the known onset plus FIR delay, zero ppm and a blind word choice.
These are diagnostic scores, separate from the complete receiver results.
For the first 450 MHz trial a linear power taper of
`1 − 0.8 × |bin offset| / side` lifted the low-cut centered score from
5.86 to 10.41 at 26 dB-Hz retained, over an 8.5 cutoff. At +390 Hz inside
the ±450.8 Hz search, the flat control fell from 11.74 to 4.17. Even at
44 dB-Hz it fell from 12.61 to 4.38. We rejected that trade. Reconsider
such weighting only with independently supported carrier localization
and checks near both search edges.

## What the receiver does

The earlier time-domain line suppressor operates before the DATA bank.
Its 2.2 kHz noise sample can be nearly half empty even when much of a
compact alphabet survives. For coded FSK, if the upper quartile exceeds
four times the median, compare the counts of bins below one sixteenth of
that quartile on opposite sides. When their difference reaches half the
one-sided bin count, use a quarter of the upper quartile as a lower bound
on the line detector's noise estimate. This avoids tracking ordinary
noise peaks as persistent lines. It leaves the line confirmation rules,
nominal notch budget and other modems unchanged.

The [passband estimator](../../../src/matrix/interference.cpp) uses
normalized FFT powers before interference weighting or keyed lookup.
It clips contributions at six times the unit-RMS noise scale and trains
on eight disjoint informative base looks. A peak carrying over a quarter
of the look power skips training, including strong off-window carriers
detected in the unpadded bins. Silence or 64 looks without a refresh
clears the estimate. Reset also clears all bank-local state.

For each physical search aperture a deep hole has less than one eighth
of its upper-quartile power reference. A minimum reference of 2% of the
nominal per-bin noise scale avoids reading roundoff as a filter. Four
consecutive missing positions, or four positions' worth of missing width
in partial apertures, are needed to act. These are engineering guards,
not exact filter identification. A broad structured interferer can mimic
a cutoff. The shared spectral guard samples the surviving noise, retaining
its learned competition and occupancy. A change of at least four reference
bins retrains the crash scale. The delayed per-position background also
uses surviving positions to set its clipping scale.

In the [shared DATA bank](../../../src/matrix/coded_mfsk.hpp), a fully
lost position receives the surviving mean, so it contributes zero after
centering. If nominally lost positions have recovered at least half that
mean on the current row, the correction is withheld. A partly covered
power sum receives only the estimated missing noise share. For example,
aperture widths 3, 3, 2, 0 and observed powers 1, 3, 4, 0 imply one unit
per surviving bin. The corrected powers are 1, 3, 5, 3 and centered
contributions are −2, 0, +2, 0. This small arithmetic example starts
after the evidence check. In a very broad aperture, the tone itself
can dominate that estimate. If the aperture spans over half the grid,
there are full holes and the peak exceeds 1.75 times the raw row mean,
only the complete holes are neutralized. The ratio is a heuristic.

The center check uses the corresponding physical center mask. Lost phase
samples contribute zero to a corrected coherent row. Existing adaptive
peak scores already use per-bin standardization. Section and refined
statistics also have different units from bin sums. These do not receive
the missing-width addition. The original physical alphabet remains in
the row moments and conditional false-alarm calculation. No new FFT,
carrier hypothesis, keyed search, acceptance threshold, synthetic quiet
or extra history replay is involved. The added state is fixed per bank,
charged by the bank workspace calculation. Turning interference suppression
off preserves the raw control. Other algorithms such as Sub9 retain their
own reception rules.

## Failures that shaped the checks

* Treating a filtered band as raw zero power penalized correct placements
  after centering. Correcting those placements alone still let dead bins
  dominate the guard's noise estimate. Accounting for that reference gave
  39/40 on the first two fixed trials. The remaining miss crossed a filter
  edge inside a wide aperture. Compensating partial widths gave 40/40.
* Resetting the full guard on a changing mask lost the two-comb test.
  Scattered holes in the synthetic voice and FSK mixture also fooled
  the first estimator. Keeping line history and requiring evidence
  across the band fixed those cases.
* The held two-block satellite IF test produced a spurious 18-position
  hole when a carrier outside the trial dominated normalization. Checking
  exterior unpadded bins restored the displaced page. Clearing every mask
  on every strong look then lost 27 of 80 fixed cases at 34 dB-Hz.
  Skipping these samples with bounded expiry retained true cutoffs.
* The first width correction lost a formerly successful 44 dB-Hz UHF
  high-cut case. Applying the broad-aperture guard recovered it. The
  high-signal results depend on this heuristic. The four-position coverage
  rule and broad-aperture gate were developed using these cases.
* Overlapping large compilations with the full GUI bank exhausted the
  normal workspace budget in two launches. The controller declined
  admission before reading audio. Run large replays sequentially and
  allow for other jobs. No workspace limit was raised.

## Bounded receiver cost

[Three paired measurements](cost.tsv) on the Ryzen 5 PRO 5650U used the
same single-worker native CPU search with six windows and 135,759 complex
samples per call. Quoted receiver workspace including the worker stack
increased from 116,316,640 to 116,318,200 bytes, a difference of 1,560
bytes. The times below are medians per call. Ratios pair the runs within
each round, so their median can differ from the ratio of the two medians.

| Trial 0, six windows | Previous CPU | Updated CPU | Paired updated / previous range |
| --- | ---: | ---: | ---: |
| Flat noise without DATA | 40.56 ms | 37.46 ms | 0.923–1.009 |
| Flat, 18.5 dB-Hz | 56.13 ms | 53.43 ms | 0.834–0.996 |
| Lower flank removed, noise without DATA | 49.38 ms | 47.95 ms | 0.954–1.016 |

Use the study's `offset` case, trial 0 with no added carrier shift.
For each input, warm once, then time six calls to the fixture's
`receive` function, including input mixing, construction, streaming,
decisions and teardown. Waveform and noise generation and FIR preparation
are outside the timer. The negative level in the table file selects zero
transmitted amplitude. Every weak word completed and noise admitted no
DATA. Use `std::clock` for process CPU time and the steady clock for wall
time. Use `estimate_workspace_bytes` with one worker and the application's
worker stack size. The native driver was compiled once with Debian GCC
14.2, C++20, `-O3 -DNDEBUG -ffp-contract=off -fno-fast-math`, linked
against each library and pinned to logical CPU 2. Pair order was old/new,
new/old, old/new. A preliminary driver mistakenly included other profiles
and stopped on an unexpected warm-up result. Only the stated geometry
entered the three complete pairs.

These short paired checks found no several-fold increase in work.
Concurrent jobs and task placement affect the timings. Neither a speedup
nor a capacity limit can be inferred from three pairs. The one-worker
fixture does not change the application's automatic worker allocation.

## Reproduction

Use the [native test source](../../../tests/matrix_interference_passband.hpp)
and a development build as in the [build guide](../../../docs/building.md).
Run `build/dev/test_matrix_interference --passband-study`,
`build/dev/test_matrix_interference --passband-offsets` and
`build/dev/test_matrix_interference --composite`. The short automated
gate is `matrix_interference_passband`. The study reports every outcome,
including misses, so a successful process exit alone is insufficient.
For a paired historical baseline, build the same test driver against the
Matrix library and headers from `909aeb7712b6` using the same toolchain.
Only the public receiver, link-plan, modulator and unchanged simulation
filter interfaces are required by the study driver. A minimal test main
includes `matrix_interference_passband.hpp` and calls
`hf_trials::passband_checks(true)` or `hf_trials::passband_checks(true,true)`
for the separate offset trials. The original static library had
SHA-256 `3da81b67e82303e6fbaf155a998d3bce149dd0da5392fe664761fd6cc8b44322`.
The updated library used for the comparison had SHA-256
`06f74d605be19380ca1ff4993b361f444d283f63a6ca20a77a4f722c182b292d`.

The fixture translates the native sharp 2400 Hz SSB FIR to remove the low
or high flank, or combines two copies to leave a central gap. A separate
notch affects only the signal. Noise is complex Gaussian with independent
noise added after filtering at −30 dB relative to the broadband input.
All trials use the native modulator, public amateur schedule, one
configured ordinal, a searched onset and a real noise tail. The receiver
does not see the filter setting, onset, signal isolation, energy or expected
payload. Every geometry includes noise-only trials, plus a wrong key on
each central gap. This is a bounded CPU correctness experiment. It does
not measure wide-calendar capacity, GPU performance, false-alarm rates
in service, live propagation or a link budget for any particular station.
