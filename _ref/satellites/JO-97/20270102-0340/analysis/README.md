# JO-97 received tone measurements

The best uninterrupted evidence came from **Virginia**. The first 90 seconds fixed the early alignment at −1868 Hz on both tone parities. In the independent late interval, 989 windows covering 120 distinct tone indices gave **+6.67 dB SNR in 20 Hz**. The expected pattern's mean log power ratio was +0.657 and a wrong-tone pattern's was −0.163. The two Texas receivers also rejected the pattern in the pre-transmission controls.

The [native tone reference](observed-tones.tsv) uses the station's 03:51:58.208 UTC opening, address 878350546 and public text `ab3pi`. The word ended at 03:56:03.968 UTC on 2 January 2027. This measurement uses known content. Decoder success, exact message recovery and physical completion require the separate receiver replay.

![Recorded JO-97 downlink signal-to-noise estimates with early fit frozen, including the separately measured New Mexico restart](snr.svg)

## Frozen measurements

The table pools signed excess and noise in linear units over all valid windows. Its [full precision inputs and results](summary.tsv) include the equivalent bandwidth and C/N₀ scales. “Tones” counts distinct scheduled indices represented by valid windows. It does not count correct symbol decisions. Late windows are centered strictly after 03:53:30.458 UTC.

| Site and initial residual | Tones | 20 Hz SNR | 48 Hz SNR | Late 20 Hz SNR | Late 48 Hz SNR |
|---|---:|---:|---:|---:|---:|
| [Virginia](VA-fit.txt) · −1868 Hz | 192 | +5.13 dB | +5.13 dB | +6.67 dB | +6.78 dB |
| [Fort Worth](FW-fit.txt) · −1946 Hz | 192 | −1.12 dB | −0.51 dB | Nonpositive excess | −2.15 dB |
| [New Mexico before disconnect](NM2-fit.txt) · −1006 Hz | 124 | +0.76 dB | +3.32 dB | −0.82 dB | +4.07 dB |
| [New Mexico after restart](NM2-restart-fixed.tsv) · same mean correction | 46 | +7.23 dB | +7.52 dB | +7.23 dB | +7.52 dB |

The KD5OH connection broke during DATA. The restart had its own sample clock. Holding the original −1006 Hz residual and 0 s delay fixed gave [378 new windows](NM2-restart-fixed-fit.txt) with mean log ratios +1.984 for the expected pattern and −0.411 for the control. The dashed orange trace shows this separate extrapolation. No interpolation, audio concatenation or pooled whole-word estimate bridges the lost interval.

The initial fit and validation results for all six sites matched the [early run](early/) exactly. [North Texas](Ntx-fit.txt) and [West Virginia](WV-fit.txt) produced inconsistent fits. [Florida](FL-fit.txt) gave nearby estimates of −1928 and −1920 Hz, but an opposite-parity log ratio of 0.127 failed the predeclared threshold of 0.2. Those three sites remain unqualified for a signal strength estimate. The [Fort Worth](FW-control-fit.txt) and [North Texas](Ntx-control-fit.txt) negative controls used the same tone sequence 540 seconds early. The [injection checks](self-test.txt) tested the noise reference and narrowband detector independently.

## Where the fixed measurement lost signal

![Exploratory tone strength using validated opposite-parity minute tracks](snr-tracked.svg)

The Fort Worth estimates moved from −1954 to −1934, −1922 and −1904 Hz at successive one-minute midpoints. Each pair passed the cross-check. A 20 Hz aperture frozen at the initial estimate missed much of the later signal. A fixed narrow trace alone would suggest a long fade.

The [supplemental tracked calculation](tracked.tsv) gave +5.80 dB in 20 Hz at Fort Worth, +7.86 dB in Virginia and +6.99 dB for the first New Mexico segment. For Fort Worth the bandwidth-normalized equivalent is −15.16 dB in 2.5 kHz, under a locally flat-noise assumption. The tracked results reuse later samples to choose frequency corrections. Treat them as diagnostics. The primary table preserves the genuine fixed-frequency misses.

The residuals combine station and spacecraft frequency error with the geometry approximation. Uncalibrated web receivers, filtering, local interference, gain control and propagation affect the measured ratios. These results cannot isolate an uplink or downlink loss, establish transmitted watts, or by themselves prove a receiver's sensitivity threshold.

See the [method and reproducible commands](protocol.md) for sample indexing, pass geometry, selection rules, controls, and the source patches. The per-site series retain every scored window and separate tracked, frozen 20 Hz and frozen 48 Hz columns. Empty logarithmic SNR fields or `nan` in aggregates indicate no positive excess. Invalid windows and rejected alignments must be excluded before interpretation.
