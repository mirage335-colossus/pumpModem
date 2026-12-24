# JO-97 Matrix field recordings, 23 December 2026 UTC

These two public OpenWebRX receivers recorded the same
[scheduled attempt and control intervals](../../jo97-matrix-launch.md).
Neither confirmed a DATA word. Use the original audio to compare receivers
under real interference or to revisit alignment with an independent RF
record. The transmitter's exact start and output remain unknown.

| Receiver | Original 12 kHz mono USB audio | Estimated sample zero, UTC | Samples | Packet arrivals | Dial commands | Predicted downlink |
| --- | --- | --- | ---: | --- | --- | --- |
| KD5OH, Alamogordo | [OpenWebRX ADPCM](nm.adpcm) | 16:29:12.225 | 12,927,650 | [nm](nm.tsv) | [nm](nm-dial.tsv) | [nm](nm-predicted.tsv) |
| Fort Worth | [Signed 16-bit little-endian PCM, no header](fw.s16) | 16:31:21.830 | 11,376,650 | [fw](fw.tsv) | [fw](fw-dial.tsv) | [fw](fw-predicted.tsv) |

Run `sha256sum -c SHA256SUMS` in this directory to check all eight
[data files](SHA256SUMS). Each original stream covers the full session.
The audio is demodulated, with no RF IQ or calibrated power scale.
Both sites used a +100 to +4,600 Hz passband. The estimated origins
include an assumed 150 ms audio delay. Network buffering makes absolute
timing uncertain, especially during the two-second gap in packet arrivals
at KD5OH.

## Replay

All three tables per receiver are tab-separated without headers.
Packet rows give Unix arrival milliseconds, cumulative received bytes
and the last requested dial in Hz. Dial rows give Unix command
milliseconds, requested dial in Hz and cumulative bytes at that point.
Prediction rows give Unix seconds and downlink Hz before dial subtraction.

For KD5OH use the [Highland reader's `read_audio`](../../calculations/highland-ft4-audio.cpp)
with the actual input length in place of its fixed capture size. Each
block has an eight-byte SYNC header and up to 1,001 audio bytes, low
nibble first. Decode from the beginning, preserving the previous step
across blocks and reloading the index and predictor at each header.
Start with step zero. The last block is short.

For the two 38 s intervals, use zero-based offsets in decoded samples.

| Start, UTC | KD5OH | Fort Worth |
| --- | ---: | ---: |
| 16:31:40 control | 1,773,300 | 218,040 |
| 16:41:16 launch window | 8,685,300 | 7,130,040 |

Apply dial commands after 120 ms and linearly interpolate the predicted
RF. Begin at zero phase 64 input samples before each interval. Multiply
each real sample by the complex oscillator, then advance its phase by
`2π × (dial − predicted RF) / 12000`. Low-pass with a 96-tap
Blackman-windowed sinc at 1,725 Hz and sample at 8 kHz. For output
index `j`, center the filter at input `1.5j` relative to the interval
start, using offsets −47 to 48 from the integer part. Normalize each
complex interval to unit RMS. For listening, shift up 1,850 Hz, take
the real part, multiply by 4,400 and round to signed PCM16.

The archived inputs reproduced both original 304,000-sample launch
WAVs and both complex receiver inputs byte for byte with GCC 14.2
and `-O2 -ffp-contract=off`. No synthetic injection or interference
reduction was applied. The SHA-256 values for the listening WAVs
with 44-byte headers are given below.

```text
1aa5240416698720bedf6563f11214d476dcb7755cd2fbf9796430a1b510015d  nm-jo97-20261223-164116Z.wav
909d60df6c9f5a6b1ba8085aa3598ebadc726c3631c547036bfc47e7bfa28473  fw-jo97-20261223-164116Z.wav
```
