# SO-131 scheduled reception and pass selection

Use [the operating guide](../../../docs/matrix-satellite.md#so-131-scheduled-fsk)
for the settings. These checks use the native Matrix implementation and
stored or synthesized signals. They cannot verify whether the satellite
is enabled, which mode it is in, or the power radiated by either antenna.

## The Arkansas field return

The original automatic receiver returned no DATA for [C](20261229-1652/field/README.md).
The broad IF search remained at its −500 Hz prior. Even with a better
center, the ordinary score did not find the word. The strongest evidence
was a limited sequence of holds after a long fade.

The [recording test](../../../tests/test_matrix_satellite_recordings.cpp)
now reconstructs the received sideband from the original ADPCM packets,
local dial changes and orbit samples. It does not widen the SDR's recorded
bandwidth. The test uses the transmitted public 16-position profile and
the same 150 ms UTC uncertainty as the original replay. It supplies no
per-tone offsets, signal start sample, known payload or measured receive
center. The comparison with the expected ordinal and payload happens
after reception. See [replay commands and results](README.md#replaying-the-receiver).

The 62.5 Hz scout moved to −1454.1 Hz after 15.813 s of the 136.88 s
input and held that estimate. It can apply its correction to the previous
4.096 s in the FIFO. The first DATA decision was at sample 15128 on the
8 kHz input timeline. The score was 9.91018 against 9.65231, followed by
five actual quiet observations including completion. The archived profile
alone and the live Auto bank with both 20.48 and 6.144 s calendars returned
the same decision. Displacing the UTC clock by 60 s returned nothing in
either setup. This recording informed tuning of the IF
and detector. It validates recovery of a real return, with no independent
estimate of a future pass success rate.

## Receiver design and cost

The [IF stage](../../../src/matrix/satellite_if.hpp) looks for a train
spanning the actual grid, checks the estimate across eight time views and
accounts for the half-spacing difference between the grid midpoint and
its nominal reference. Initial views overlap. The tracker charges another
98,304 complex float samples (786,432 bytes) compared with general IF.
A bank uses the wider SO-131 spacing in the set. Only confirmed IF segments
bypass the ordinary audio image filter.

After ordinary scoring and the [transition retry](../../../src/matrix/so131_jumps.hpp)
miss, the [hold detector](../../../src/matrix/so131_tracks.hpp) combines
pairs of consecutive disjoint looks of the same timing phase. It corrects
the sign at odd half-bins and uses a three-bin lobe. One flat track and
four slopes in each direction share the FFT. Rising and falling tracks
are weighted by 0.75 before taking the maximum with the flat track.
Within a 160 ms, ten-look hold the steepest track covers 375 Hz between
32 and 128 ms. This is a template extent, not a guaranteed tolerance.
The seven center hypotheses are separated by one tone spacing, reaching
±187.5 Hz or ±93.75 Hz. Ordinary windows retain full motion coverage.

For each center the detector normalizes over all sixteen positions after
choosing slopes. Mean likelihood for a fresh random keyed position is
one before downward rounding. A 5% uniform component caps the effect of
a missing tone. Seven neighboring stripes in RF order select zero, low
or high weighting without the word or position permutation. The relative
peak is capped at four times the mean. This is useful when strong
evidence occupies only part of a word. A reset clears hold history, and
an unobserved prefix never supplies evidence. Earlier weak and single-tone
controls remain relevant.

Two quantized log-likelihood tables per hold replace repeated logarithms
inside the address search. Seven signed 16-bit scores share one packed
label lookup. The fixed scale is bounded by the maximum log contribution
and placement count. The receiver skips all-word scoring only when even
perfect placements cannot clear the cutoff. All 1,024 labels remain
eligible otherwise. The acquisition allowance charges seven possible
centers plus two jump responses. Neither retry trains a frequency lock.
The hold retry is limited to five through ten looks and at most 512
placements. Shorter schedules keep ordinary and jump processing.

With the same reference settings, the modeled work for the 20.48 s
schedule changed from 0.26564 to 0.31355. The brief calendar costs
0.68144. The added search counts each center in the word score rate and
charges the packed label pass, confidence updates and nonlinear projection
work. These are planning units. MFSK bank workspace in the single-word
test rose from 6,006,924 to 10,073,460 bytes. The brief schedule has
no track ring.

A paired CPU spot check on the Ryzen 5 PRO 5650U (GCC 14.2, Release,
one receiver worker, 16,000-sample pushes, 8 kHz post-IF IQ) included
unsuccessful searches. Two 290.22 s noise-only inputs took 4.81 and
3.93 s with the earlier receiver and 5.44 and 4.88 s with the new one.
The slowest new noise trial still processed 53 times the input rate. Its
longest push took 65 ms for two seconds of IQ. The 17 dB-Hz fitted miss
took 3.20 and 3.47 s respectively. The measured loop includes noise
generation, scoring, follow-on searches and receipt inspection. Builds
were running concurrently. These figures are a bounded cost check, not
an isolated benchmark, a GPU result or a whole-GUI service guarantee.

In a second check the two-calendar Auto bank used two CPU workers and
the same 16,000-sample pushes on the entire 136.88 s field capture. The
timers in `--so131-narrow` include bank construction and all post-IF
pushes. They exclude ADPCM decoding, orbit conversion and IF acquisition.
The correct date took 0.846 s. The one-minute displacement, which kept
both calendars searching without a valid address, took 5.266 s, about
26 times the input rate. Other tests were running. These are individual
observations on this host.

The final native Matrix archive had SHA-256
`5bf558b807a28c0eaeca4bdae5536b221b1fb72fe188f8cf18dcd423914f24f2`.
Using that build, the 82-row [transmitter study](20261229-1652/tx-robustness.tsv)
matched byte for byte. The 61-row changing-response check below matched
all non-timing columns.

## Measured and simulated sweeps

For the uncompensated Arkansas recording at 04:07:06 UTC on 28 December,
the central 96 ms change ranged from **−250.000 Hz to +203.125 Hz**.
These were holds 94 and 23 respectively. The median absolute change was
82.03 Hz. To reproduce this range from the [archived peaks](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/analysis/SO-131-sweeps.tsv),
select attempt 2, site AR, all nine peak-to-median values ≥14 dB and
absolute retune distance ≥125 ms. On the 28 retained rows evaluate
`7.8125 × (bin_128ms − bin_32ms)` in Hz. With a 220 ms guard, 20 rows
remain and the range contracts to −101.5625 through +140.625 Hz.

The [−328 Hz example](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/SO-131-chirps.md#what-moved)
uses **16 to 144 ms** on hold 94, a longer interval. Over the comparable
32 to 128 ms window, the **±320 Hz simulation exceeds both measured
extremes**. It adds a signed sweep within a hold and reverses direction
halfway through DATA. It describes neither a carrier offset nor a measured
upper bound for the spacecraft. Weak tones, interference and retunes
limit what survives the field screen. Trial C's [linear fits](20261229-1652/field/waterfall/README.md#what-is-measurable)
used a different selection method. The large late arc did not follow
the keyed sequence.

## Changing sweep and relaxation

[The earlier experiment](changing/README.md) defines the relay, noise
and signed sweep conventions. The [new table](changing/readiness.tsv)
uses the regularized TX, fitted gain 1.25 and relaxation time 555 ms,
the same C placements and seeds 1131–1134. The sweep reverses at the
midpoint of the word. Its quoted size is the change between 20% and 80%
of a hold. All successful synthetic messages below used ordinary scores.
The track retry mattered on the real, fading return. There were no wrong
words, address errors or input gaps.

| Change in the second half | 19 dB-Hz | 21 dB-Hz |
|---|---:|---:|
| Fitted response throughout | 4/4 | 4/4 |
| Later fit, gain 1.20631 and 545 ms | 4/4 | 4/4 |
| +80 to −80 Hz sweep | 4/4 | 4/4 |
| +160 to −160 Hz sweep | 4/4 | 4/4 |
| +320 to −320 Hz sweep | 0/4 | 4/4 |
| 150 ms relaxation | 1/4 | 4/4 |
| 50 ms relaxation | 0/4 | 0/4 |

The older TX delivered 2/4 in the 150 ms case at 19 dB-Hz and 1/4 for
50 ms at 21 dB-Hz. Faster relaxation changes
the mean frequency as well as the slope. Treat the 50 ms case as a
known failure. In the [transparent-relay comparison](20261229-1652/tx-robustness.md)
the new inverse recovered all six paired 21 dB-Hz cases that previously
failed. One additional fitted 18 dB-Hz case failed. None of the small
paired brackets measures an exact sensitivity threshold.

Rebuild the [native measurement driver](changing/measure.cpp) as in
[the reproduction instructions](changing/README.md#reproduction).
From this SO-131 directory call it with the first four columns in the
table, then `1 --service`. It appends track decisions, received sample
count, elapsed seconds and MFSK workspace bytes to the original columns.
For example, use `1 320 21 1131 1 --service`. The noise control uses
`1 noise 19 1131 1 --service`. To compare the compact table in its
original order, keep the same `out` directory used to build the driver.
The comparison omits variable elapsed time. It checks the sample count
and bank size in addition to the decisions.

```sh
set -eu
awk 'NR>1 {print $1,$2,$3,$4,1,"--service"}' changing/readiness.tsv |
  xargs -n 6 "$out/measure" > "$out/current-service.tsv"
awk 'BEGIN {OFS="\t"} {print $1,$3,$4,$5,$7,$8,$10,$14,$11,$12,$13,$15,$17}' \
  "$out/current-service.tsv" > "$out/current-decisions.tsv"
tail -n +2 changing/readiness.tsv | cut -f1-12,14 | cmp - "$out/current-decisions.tsv"
```

Preserve the earlier source and tables for the paired comparison. Delete
temporary executables and duplicate outputs after checking them.

## Which passes become usable?

The [placement regression](../../../tests/matrix_so131_placement.hpp)
independently checks the legal opening grid on asymmetric common passes.
Three valid single-opening cases were missed by the coarse search.
The fallback ranks remaining feasible starts and runs the full forecast
before admission. A separate fractional-margin fixture had 13.05 dB
available against 13 dB required. Rounding the link loss had priced it
at 12.42 dB. Both low capture margin and insufficient downlink reserve
remain reasons to reject a pass.

At the default reference and 13 dB reserve the 20.48 s calendar needs
37.565 dB-Hz and the 6.144 s calendar needs 42.564 dB-Hz. Choosing 24 s
at both ends selects twelve copies, four looks per hold and two lanes.
The modeled requirement is 33.796 dB-Hz, a 3.77 dB improvement over
20.48 s. This is a link model comparison, not a measured RF gain. Work
0.09983 would exceed the 1.0 bank limit alongside both default schedules.
A separate UTC address domain (0xc8) distinguishes this sparse calendar
from ordinary SO-131 (0xc5). They use different opening periods.

The [sparse regression](../../../tests/matrix_so131_sparse.hpp) includes
a 35 dB-Hz peak case. The two default calendars reject it. The coordinated
choice fits without lowering reserve. Two additional dB of receiver loss
or a 20 dB margin reject it. Complete native trials use one, two and five
words, carriers through ±250 Hz and a later or deliberately changed relay
response. A wrong calendar and noise alone must produce no DATA.
