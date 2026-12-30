# Radio recording compression and replay

The virtual recording design fixes the writer at **lossless FLAC level 3**
for integer PCM. Other presets, codecs and reduced sample precision appear
here as experimental comparisons. Preserve the samples at the recording
interface. On three IC-7100 recordings with FT8 traffic, FLAC level 5 used **63–68%**
of the original 16-bit PCM space. A lossy codec could preserve total power
to within 0.1 dB while changing which signals decoded.

These are offline measurements on existing captures at `684ad72a`. The
proposed [virtual recording library](../../../docs/development.md#material-lifecycle)
and complete multi-station simulator remain unimplemented. The replay
measurements below cover individual stages and specific combinations.
No capture, derivative audio or library is part of this write-up.

## Lossless storage

All sources here are real mono at 48 ksample/s. Percentages are **encoded
bytes divided by raw sample bytes**. MB means 1,000,000 bytes. Sizes
include codec framing and exclude the proposed library index. Source
checksums were checked against the archives. Every lossless result was
decoded and compared with the input sample by sample.

| Source | Seconds of samples | Codec | Size across files | MB per hour |
|---|---:|---|---:|---:|
| [40 m, 28 December](cedar-park-hf-20261228/replay.md#real-interference-and-weak-word-checks) and [30 m and 40 m, 29 December](cedar-park-hf-20261229/if/README.md#local-usb-if), wide IF | 124 | FLAC 5 | 63.1–68.3% | 218–236 |
| [34 short band checks and sweep files](cedar-park-hf-20261228/recordings.tsv), IF | 46 | FLAC 5 | 56.6–69.4% | 196–240 |
| [Four carrier sweeps](cedar-park-hf-20261229/if/README.md#local-usb-if), IF | 233 | FLAC 5 | 54.5–64.5% | 188–223 |
| [AO-7 local IF observations](../../satellite/Astra-6.3/measurements/ao7-matrix-20261228/station/recordings.tsv), 29 and 145 MHz | 331.625 | FLAC 5 | 63.9–73.1% | 221–253 |
| [AO-7 pre-key checks](../../satellite/Astra-6.3/measurements/ao7-matrix-20261228/replay.md), USB-D audio | 60 | FLAC 5 | 28.7–31.7% | 99–110 |
| [Two 30 m audio surveys](cedar-park-hf-20261229/recordings.tsv), USB audio | 64 | FLAC 5 | 30.0–30.3% | 104–105 |
| [Four time-signal captures](../../../tests/fixtures/legacy/ic7100-time/README.md), USB-D audio | 812 | FLAC 5 | 28.8–31.0% | 99–107 |
| [SONATE-2 local RX streams](../../satellites/SONATE-2/README.md#recording-inventory), USB-D then two FM-D passes | 147, 203, 178 | WavPack | 63.34%, 16.56%, 16.55% | 438, 114, 114 |

The IF and USB audio rows use signed 16-bit PCM (345.6 MB/h raw). The
SONATE-2 streams use IEEE float32 (691.2 MB/h). WavPack 5.8.1 in default lossless
float mode reproduced all 32 bits of each sample. The FM-D and USB-D files
compress very differently. Converting float to 16-bit first loses information
on the USB-D file. Timing gaps, tuning events and source metadata still
need separate preservation. The sweep calculation concatenates the PCM
parts of each source file in order, omitting the ASCII headers. The
wide IF material includes traffic and fading carriers. It does not isolate
atmospheric noise. The [AO-7 observations](../../satellite/Astra-6.3/measurements/ao7-matrix-20261228/README.md)
include receiver backgrounds with no confirmed return. Count only stored
samples for size, including the interrupted `lateB` file.

Using libFLAC 1.5.0 and libsndfile 1.2.2, the 50 IF files together took
66.13% at level 5 and 64.41% at level 8. Zstandard 1.5.7 level 3 on the
same little-endian PCM took 83.12%. The 18 audio files together took 30.24%
with FLAC 5. On the three FT8 captures, independent one-second FLAC 5
streams cost **under 0.15%** more encoded bytes than one stream per capture,
before index entries. WavPack lossless used 64.6–70.1% on those three files.

### Why the noisy signals compress

[FLAC prediction and residual coding](https://www.rfc-editor.org/rfc/rfc9639.html#section-4.3)
benefit from both small sample values and predictable structure. Shuffling
within each second preserves the amplitude histogram but breaks the local
ordering. On the two 29 December IF files, that raised size from 63.1% to
66.9% and 68.3% to 71.8%. On the crowded 28 December file it raised size
from 63.4% to 77.6%. The capture and filter matter as much as the label
“noise”. The narrower audio leaves more structure at this sample rate.

As a control, ten seconds of independent Gaussian draws rounded to signed
16-bit at −36, −24 and −18 dBFS RMS took 69.8%, 82.3% and 88.5% with FLAC 5.
Uniform draws over all 65,536 codes took 100.12%. These were offline random
controls (C++ MT19937, seed 12345), with 32768 as full scale. They do not
model atmospheric events. Generate the extra simulated flat noise at
playback. Budget for PCM size plus FLAC overhead on incompressible blocks.
The format supports [verbatim subframes](https://www.rfc-editor.org/rfc/rfc9639.html#section-9.2.4).

## FLAC replay on the Ryzen 5 PRO 5650U

**A single decoder kept up with 1,440× in short buffered tests at all
three levels.** The existing native tuned receive paths tested below
were much slower. Rates are recorded seconds processed per elapsed second
on one timeline. All levels preserve identical samples. The
[level controls encoder effort](https://xiph.org/flac/api/group__flac__stream__encoder.html)
and the resulting stream can change decoder work.

### Reading and decoding

Use the three 42/41/41 s FT8 IF captures and all eight uninterrupted
[AO-7 IF files](../../satellite/Astra-6.3/measurements/ao7-matrix-20261228/station/recordings.tsv)
above, excluding `lateB`. These 423 s of real 48 kHz mono signed 16-bit
PCM use more space per hour than the earlier set with short sweeps.
Encode each second as an independent native FLAC stream at the specified
libFLAC preset with no extra options. Pack each level sequentially into
one local file and keep offsets and lengths in memory. The measured sizes
include all FLAC headers and exclude the index. Verify the entire decoded
sequence against the source samples separately before timing.

| Level | MB/h | One core, storage reads | One core, cached | Two cores, cached |
|---|---:|---:|---:|---:|
| 3 | 240.8 | 2,252× (2,130–2,326) | 2,341× | 3,807× |
| 5 | 238.3 | 2,136× (1,978–2,218) | 2,104× | 3,779× |
| 8 | 232.4 | 1,913× (1,839–1,940) | 2,014× | 3,443× |

Compared with level 3, levels 5 and 8 saved about 1% and 3.5% of storage
respectively on this workload. Level 8 took about 18% more elapsed time
to replay the same material from storage. The small space saving favors
keeping the extra processing capacity available for reception.

For one level-3 stream, divide the **achieved** acceleration by 2,252
to estimate the fraction of one decoder's time needed for reads and
decoding. At 60× this gives 2.7%, at 75× about 3.3%, and at an actual
1,440× about 64%. These estimates include I/O waits and assume the
measured service rate holds. CPU use under concurrent receiver load
was not measured.

Medians of six passes per configuration, with full range for storage
reads. Rotate level order. Before each storage pass, evict only the test
file from the OS page cache. Confirm zero resident pages with `mincore`
and a full file read via `/proc/self/io`. Immediately repeat from cache.
Small reversals between cached and storage results fall within run
variation. The SSD's internal cache was uncontrolled. On two cores,
decode adjacent seconds concurrently into separate buffers and release
each pair in order, including synchronization in the timing.

Include `pread`, decoder creation, header parsing, frame CRC, per-stream
MD5 verification, conversion to float by dividing by 32768, buffer writes
and decoder teardown. No resampling or sample skipping. In a separate
six-pass cached comparison, one core reached 2,288/2,165/1,943× at levels
3/5/8. Turning off [MD5 verification](https://xiph.org/flac/api/group__flac__stream__decoder.html)
while keeping CRC yielded 3,355/3,026/2,644×. Keeping MD5 and encoding
one continuous stream per recording yielded 2,237/2,054/2,001×. On the
four time-signal recordings (812 s), one-second streams with MD5 yielded
2,405/2,331/2,096×. These comparisons use the same native decoder.

Hardware was a six-core, twelve-thread AMD Ryzen 5 PRO 5650U, 14.95 GiB
OS-visible RAM, WDC PC SN730 NVMe, AC power, boost enabled and
`amd-pstate-epp` with `balance_performance`. The process had CPUs 0–11
and no visible CPU quota. Pin the decoder to logical CPU 4 and the second
decoder, where used, to 6 on a separate physical core. Linux 7.2.6
x86-64, GCC 14.2, C++20 `-O3 -ffp-contract=off -fno-fast-math`,
libFLAC 1.5.0, monotonic wall time. No GPU or performance governor override.

### Buffering at 1,440×

The deadline is 0.694 ms per recorded second. Continuous new input needs
93–96 MB/s of compressed reads here. Individual reads plus decode exceeded
that deadline even when an entire pass was fast enough. Test one decoder
against a paced consumer clock with a bounded ring of float samples.
Start with the file outside the OS page cache, prefill the ring, then
reuse each slot only after its previous second has elapsed. Check each
replacement against its scheduled start. Each run loops the 423 s file
eight times in 2.35 s after prefill, so later loops use the cache.

- With 16 recorded seconds buffered (11.1 ms wall time), one of three
  level-8 runs had 413 late blocks, up to 31.6 ms late. All other runs
  met deadlines. The cause of the delay was not isolated.
- With 128 seconds (88.9 ms, 24.6 MB), prefill took 61–75 ms. All three
  runs per level met deadlines. The trials did not reproduce the same
  transient on demand or demonstrate sustained all-day performance.

### Adding receiver work

Run the existing [IF projector](../../../include/datapump/if_projector.hpp)
on decoded one-second buffers with one USB slice, −1,500 Hz dial offset,
zero slope and zero correction. Preserve its state across seconds. Include
FLAC reads from cache and MD5 checks. For the 8 kHz branch also run the
[native FT8/FT4 browser](../../../include/datapump/legacy/ftx.hpp) with
refinement on and historical search and GPU off, resetting per capture.
All passes matched the same 42, 7 and 14 detections, including message,
frequency and sample offset. Table entries are medians of three passes
on one core. The combined rows divide 124 s by summed elapsed time.

| Work included | Level 3 | Level 5 | Level 8 |
|---|---:|---:|---:|
| Decode and project to 8 kHz, three FT8 files | 232× | 227× | 224× |
| Same plus FT8/FT4 search | 73× | 75× | 74× |
| Same plus search, crowded 42 s file alone | 58× | 62× | 61× |
| Decode and project to 48 kHz, crowded file alone | 50× | 50× | 50× |

Small timing differences downstream do not establish a different codec
ranking. The 48 kHz branch performs the full 481-tap filter at every
input sample. A direct IF consumer may avoid this projection. The trials
exclude mixing multiple stations, added noise, pipe transport, satellite
updates, UI, monitoring and sustained backlog tests. **60× is conditional
on the selected receiver.** A shared clock should slow when a participant
falls behind so every receiver still sees every sample.

## Lossy replay

Use the three FT8 files in the first row, 42, 41 and 41 seconds in that order.
Start each encoder and receiver afresh. libopus 1.5.2 used mono audio mode,
20 ms constant-rate packets and float decoding. Pad the final input with
zeros, remove the reported 312-sample delay and retain the input length.
Sizes count packets only. For the fixed-precision alternatives, round each
16-bit sample to the nearest multiple of 4, 16 or 64 (ties away from zero),
without rescaling or dithering, then store that result with FLAC 5.
The rounding is the lossy step.

| Encoding | Size vs PCM | Passband waveform SNR | Original FT8 detections matched | Weakest Matrix completion in windows 0 and 19 |
|---|---:|---:|---:|---:|
| FLAC 5 | 63.1–68.3% | Exact | 63/63 | −26.25, −29.00 dB |
| 14-bit rounding + FLAC | 50.6–55.8% | 52.9–61.1 dB | 63/63 | −26.50, −29.00 dB |
| 12-bit rounding + FLAC | 38.2–43.3% | 41.6–49.8 dB | 63/63 | −26.25, −29.00 dB |
| 10-bit rounding + FLAC | 26.2–30.9% | 29.5–37.8 dB | 63/63 | −26.50, −29.00 dB |
| Opus 256 kb/s | 33.3% | 15.9–24.2 dB | 63/63 | −26.00, −29.00 dB |
| Opus 128 kb/s | 16.7% | 12.3–21.0 dB | 62/63 | −26.25, −28.75 dB |
| Opus 64 kb/s | 8.3% | 3.0–11.9 dB | 59/63 | −25.75, −28.50 dB |

**Waveform.** Sum spectral power from 3.5 to below 20.5 kHz in consecutive
4,800-sample periodic Hann windows. Report 10 log10 of original power
divided by the power of the aligned sample difference over that same band.
This includes the recorded background in the reference. It measures
reconstruction error, not receiver sensitivity. Even at 256 kb/s Opus
reduced power in the 20–20.5 kHz strip by 10.3–16.1 dB, consistent with
its [20 kHz limit](https://www.rfc-editor.org/rfc/rfc6716.html#section-2).
Fixed rounding also depends on gain. Dividing the original samples by 16
and rounding to 16-bit first reduced the subsequent 12-bit reconstruction
SNR to 17.5–25.7 dB relative to that quieter input.

**Signals already present.** Use [IfProjector<6>](../../../include/datapump/if_projector.hpp)
in USB at −1,500 Hz dial offset, zero correction and one central slice.
Pass the complete 8 kHz output to [FtxBrowser](../../../include/datapump/legacy/ftx.hpp)
with refinement on, historical search and GPU off. Match FT8 text one-to-one
within 0.5 s and 10 Hz of the same run on PCM. Baselines were 42, 7 and 14.
The 30 m archive reports eight under its original search. At 64 kb/s there
was also an unmatched copy of the same text 3.6 kHz away. Counts describe
this receiver and these clips, with repeated messages and overlapping signals.

**Signals mixed in after playback.** Use the [Matrix field replay](../../../tests/test_matrix_hf_recordings.cpp)
and [IF0 and IF19 procedure](cedar-park-hf-20261228/replay.md#real-interference-and-weak-word-checks).
Encode the whole 42 s background before selecting the two overlapping 22 s
windows. Scale the injected word once per window from the original in-band
RMS including traffic, and hold that gain across codecs. Check −21, −24,
−27 and −30 dB, then fill the PCM transition brackets (−24 to −27 and
−27 to −30 respectively) in 0.25 dB steps. Require the correct word and
scored quiet completion. Only the interference-suppressed path succeeded.
With no injection, the receiver reported no Matrix DATA or completion.
The coarse decisions matched across codecs. Finer steps exposed changes
in both directions, including a 0.5 dB
penalty in both windows at 64 kb/s. These are last successful grid points
on reused backgrounds. They give no general margin guarantee for other
gains, equalizers, transients, satellite modes or recordings.
