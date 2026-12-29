# Fixed prediction for the 4.9 W attempt

At **22:24:39.936 UTC** the center band had **+1.20 dB raw contrast**
against its flanks. The largest of four nearby blank contrasts was +0.76 dB.
There is a small excess at the assumed alignment. The recording still lacks
a verified return. These few controls cannot establish significance,
a usable 4.9 W link, a threshold or an upper bound on received power.

This is the one unverified [evening attempt](../analysis/margin-live-events.csv)
using the same −8 dB PCM drive as the four matched bursts. Its 4.9 W nominal
setting and raw peak Po of 51 do not establish radiated power. It remains
outside the [matched DATA analysis](data-method.md). The other 4.9 W
attempt had −12 dB PCM drive.

## Single assumed alignment

Use only the bounding matched openings for the prediction. From 22:23:47.712
to 22:25:13.728 the residual changed from +1,481 to +1,396 Hz. The intermediate
opening was 52.224 s into that 86.016 s interval. Linear interpolation gives
`1481 − 85 × (52.224 / 86.016) = 1429.393 Hz`. Both endpoint clock
corrections were +0.192 s. The [original replay log](../analysis/margin-live-1798496679.936-NM-1424.native.log)
supplies the packet-based first-sample UTC of 1798495904.1306. Its earlier
replay frequency was not used to choose this prediction.

Use the [same estimator](data-snr.cpp) and all 96 expected positions of
word 1004. Keep the interpolated residual fixed, while following the
recorded orbital Doppler and dial changes. The endpoint trend is
−0.99 Hz/s, about −3.04 Hz across the 3.072 s word if sustained. The actual
drift and interpolation error are unknown. No peak search or tuning to
this burst was performed in this check.

The [diagnostic table](data-miss.csv) records only raw
`10 log10(center / mean_flanks)` contrasts from sums over all tones.
The [individual tone rows](data-miss-tones.csv) preserve the five band
powers. The ±500 Hz reference pair gave +0.89 dB. Repeating the fixed
schedule 4 ms early and late with the primary ±250 Hz flanks gave +0.91
and +1.08 dB respectively. The four unkeyed checks used the same schedule
at −2, −1, +3 and +4 word intervals, giving −0.44, +0.42, +0.76 and
−0.19 dB. The primary result is just 0.44 dB above the largest local blank.
No noise-subtracted SNR was assigned.

After the [offline build and replay](data-method.md#reproduce-offline), run
the following in the same shell and directory.

```bash
"$tmp/data-snr" NM-miss "$tmp/data-miss-tones.csv" > "$tmp/data-miss.csv"
diff -u data-miss.csv "$tmp/data-miss.csv"
diff -u data-miss-tones.csv "$tmp/data-miss-tones.csv"
```
