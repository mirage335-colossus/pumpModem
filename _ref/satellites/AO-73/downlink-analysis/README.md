# Does a small part of the AO-73 pass explain the Fort Worth gap?

**The gap persisted across the tone grid and away from overhead.**
Even after excluding every January visit at or above 50° at Fort Worth
and every visit with a fitted Fort Worth center within 1 kHz of a line
seen in December, Alamogordo still led by **11.55 dB** on 85 shared visits.
These checks support a difference between the receive paths. They cannot
identify the antenna, receiver, satellite pattern or noise contribution.

## Frequency checks

[All results](groups.tsv) give the Alamogordo minus Fort Worth SNR in dB.
The four groups use nominal downlink tone offsets before Doppler, with the
lower edge included and the upper edge excluded. Each covers eight possible
62.5 Hz positions. The actual word can repeat or omit positions.

| Nominal offset in Hz | 28 Dec visits | 28 Dec gap, 100 Hz | 2 Jan visits | 2 Jan gap, 48 Hz |
|---|---:|---:|---:|---:|
| −1,000 to −500 | 25 | 11.79 | 41 | 11.67 |
| −500 to 0 | 28 | 10.14 | 36 | 12.39 |
| 0 to +500 | 20 | 10.87 | 34 | 11.93 |
| +500 to +1,000 | 23 | 13.75 | 55 | 12.17 |
| All shared visits | 96 | 11.52 | 166 | 12.03 |

To check dependence on those boundaries, omit each possible contiguous
run of eight positions in turn, advancing one position at a time without
wrapping. All 25 omissions left **10.89–12.62 dB** on 28 December and
**11.62–12.36 dB** on 2 January. These overlapping subsets are sensitivity
checks on two transmissions. They do not constitute 50 independent passes.

The [Fort Worth acquisition notes](../../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/captures/SDR-method.md)
identify a local line at 145,962,904 Hz before the December transmission.
For January, add the [fixed USB dial](../20270102-1043/web/texas/README.md)
of 145,947,000 Hz to each valid window's fitted audio center.
[The native estimator](../20270102-1043/strength/drift.inc) already includes
the residual in `expected_audio_hz`. Exclude an entire visit if **any** of
its Fort Worth centers is within the chosen guard. The 48 Hz measurement's
four background bands lie at ±96 and ±192 Hz. Even the 250 Hz guard
extends beyond the outer band edge for a coincident narrow line.

| Minimum separation required | Shared visits | Gap in dB | Visits also below 50° | Gap in dB |
|---|---:|---:|---:|---:|
| No restriction | 166 | 12.03 | 118 | 11.16 |
| Greater than 250 Hz | 154 | 12.20 | 108 | 11.36 |
| Greater than 500 Hz | 142 | 12.25 | 97 | 11.35 |
| Greater than 1,000 Hz | 130 | 12.42 | 85 | 11.55 |

This is a check against a fixed frequency **if the line persisted**.
It does not establish January interference at that frequency. The fitted
center is approximate. Spectral leakage, broadband interference, gain
control or other lines could still affect the observations. A nominal
tone group spans changing receiver frequencies and times. Flat receiver
response cannot be inferred from the table.

## Elevation at the Fort Worth receiver

| 2 Jan elevation | Shared visits | Fort Worth SNR | Alamogordo SNR | Gap |
|---|---:|---:|---:|---:|
| Below 30° | 51 | +1.65 | +13.63 | 11.98 |
| 30° to below 50° | 67 | +1.94 | +12.33 | 10.39 |
| 50° to below 70° | 19 | −0.98 | +14.06 | 15.05 |
| 70° and above | 29 | +3.10 | +15.76 | 12.66 |

All values are dB in 48 Hz, with differences computed before rounding.
Use the Fort Worth midpoint elevation, independently of Cedar Park's
transmit elevation. The largest difference occurred in the smallest
group. Orbit geometry, receive bearing, frequency, time, polarization
and gaps change together. These data do not define an antenna pattern.
The [brief shared near-zenith dip](../20270102-1043/margins/sites/README.md)
can coexist with the much longer relative deficit.

## Inputs and interpretation

[compare.py](compare.py) groups existing measurements. It makes no new
frequency or timing search.

* The 28 December 22:22:15.552 UTC opening pairs [Fort Worth](../receiver-comparison/fw-tones.csv)
  and [Alamogordo](../../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/comparison/data-tones.csv)
  by opening, index and offset. Background is the mean of the ±250 Hz
  bands. The [native controls](../receiver-comparison/README.md) explain
  why reconstructing the historical waveform matters.
* For 2 January, use the [observed schedule](../20270102-1043/strength/observed-tones.tsv),
  [site geometry](../20270102-1043/strength/fine/visits.csv) and every valid
  window on each shared visit from [the fine fits](../20270102-1043/strength/fine/).
  NM3, NM4 and NM5 contribute disjoint sets of 42, 42 and 82 visits.
  [visits.tsv](visits.tsv) retains all 96 December and 224 January entries,
  including the 58 gaps. Missing observations have zero windows and
  unavailable powers. They never enter a paired sum.
* Within each group and site, sum linear signal-plus-noise and background
  separately, then take 10 log₁₀ of their difference divided by the
  background sum. Keep signed excesses, including weak and negative ones.
  A nonpositive group excess has no dB value. Raw scales differ by site
  and estimator. The [earlier matched analysis](../receiver-comparison/matched.tsv)
  also compares individual UTC pairs. No signal-to-noise ratio here
  measures spare decoder tolerance or calibrated RF watts.
* In [groups.tsv](groups.tsv), `band_X` keeps the 500 Hz interval starting
  at X and `omit_X` removes it. `el_L_H` uses the half-open range in
  degrees. `clear_G` requires more than G Hz separation. A suffix of
  `el_below_50` adds the elevation cut.

## Independent December 29 diagnostic

[The summary of 17 rank tables](dec29-ranks.tsv) covers the four transmissions and
one pre-call baseline. Each original table contains every word from 0
through 1023 exactly once. For the two messages that completed at the
wide Highland receiver, word 1004 ranked first there, 213th and 41st at
Fort Worth, and 430th and 76th on Highland's narrow receiver. For the
final call Fort Worth actually ranked the word higher than Highland
wide (13th versus 657th). Neither completed. The first call also ranked
first on Highland wide without completing. A diagnostic rank gives no
SNR in dB, reception guarantee or comparable downlink calibration.
Frequency and timing columns retain the original search sign and are
relative to its +2,200 Hz projection and nominal epoch.

The last three columns use linear interpolation of the one-second
[station orbit tables](../../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/captures/)
at each opening. Both Highland receivers use NY geometry. Under equal
directional power and noise, the range-only advantage for a site is
20 log₁₀ of Fort Worth range divided by that site's range. The pre-call
baseline has no such comparison. At 09:58:31.680 Highland was closer
(1,050 versus 1,626 km), worth about 3.80 dB. At 10:00:00.768 it was
**farther** (1,567 versus 1,468 km), a 0.57 dB disadvantage, yet only
Highland wide completed. The latter comparison is consistent with the
repeated Fort Worth deficit even when range favors Fort Worth. Different
clock and filter behavior remain possible explanations. See the
[original captures, clock corrections and replay checks](../../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/evidence/README.md).

## Reproduction

From the repository root with Python 3.11 or later, use a temporary
output directory. The three generated tables should match byte for byte.

```sh
study=_ref/satellites/AO-73/downlink-analysis
out=$(mktemp -d)
python3 -B "$study/compare.py" "$out"
for table in visits.tsv groups.tsv dec29-ranks.tsv; do
    cmp "$out/$table" "$study/$table" || exit 1
done
(cd "$study" && sha256sum --check --quiet SHA256SUMS)
```

Discard the generated table copies after comparison. The separate
[receiver comparison procedure](../receiver-comparison/reproduce.sh)
rebuilds the original paired controls. The [AO-73 index](../README.md)
connects these checks to the full recordings and operating limits.
