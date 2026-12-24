# RS-44 Matrix field recording, 23 December 2026 UTC

The [KD5OH OpenWebRX receiver](http://www.kd5oh.net:8073/) in Alamogordo
recorded the [three scheduled openings and later manual attempt](../../rs44-matrix-launch.md).
The full session preserves the earlier control interval and allows
alternative timing and tuning hypotheses for the unresolved manual
attempt. No DATA word was confirmed in the unmodified field audio.
The unknown uplink state precludes a sensitivity or path-loss estimate.

Run `sha256sum -c SHA256SUMS` here to verify the four [data files](SHA256SUMS).

| File | Contents |
| --- | --- |
| [nm.adpcm](nm.adpcm) | Original 12 kHz mono USB audio, OpenWebRX ADPCM, 11,443,400 decoded samples (953.617 s) |
| [nm.tsv](nm.tsv) | Unix arrival time in ms, cumulative audio bytes, last requested USB dial in Hz |
| [nm-dial.tsv](nm-dial.tsv) | Unix command time in ms, requested dial in Hz, bytes received so far |
| [nm-predicted.tsv](nm-predicted.tsv) | Unix seconds and predicted downlink in Hz, including the −2,600 Hz correction |

The tables are tab-separated without headers. The receiver demodulated
the +100 to +4,600 Hz USB passband. Its output has no calibrated power
scale or original RF IQ.

## Replay

Use the [ADPCM and tracking procedure for the same day's JO-97 recording](../jo97-matrix-20261223/README.md#replay)
with this directory's KD5OH tables and the following timing. The first
333 bytes contained 650 samples. Subtract their duration and an assumed
230 ms audio latency from the first packet arrival at 16:09:35.390 UTC.
This gives an estimated sample zero of 16:09:35.105833 UTC. Allow 120 ms
for dial changes. Packet arrival times cannot establish RF continuity.

The 178 s control and the longer listening replay both start at
16:09:36 UTC, decoded sample 10,730 (zero-based). For the longer replay
leave 128 input samples at the end for the filter. After resampling,
the 8 kHz listening WAV contains 7,621,694 samples centered at 1,850 Hz.
There is no injection in this replay.

The archived data reproduced the historical 44-byte-header PCM16 WAV
byte for byte with GCC 14.2, `-O3 -ffast-math` for the mixer and `-O2`
for WAV conversion. Its SHA-256 is
`96454559afe099ef0af1ead9642a9ede7c5b1f3454e79cf8b9c8668edb044e77`.
With `-O2` on both steps, 3,205 samples differed by one PCM count.
The source recording and the archived copy produced identical output
under the same settings.
