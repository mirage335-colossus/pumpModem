# Intensive FT4 and FT8 reception on retained audio

The clearest result comes from replaying **the same 35.9685 seconds of
RS-44 audio**. The refined ordinary receiver still decoded five FT4
bursts. The intensive receiver added two. One of those had previously
required the separate field detector using the radio's tracking history.
The other was absent from that detector's log. No FT8 signal was
established in this excerpt.

## What is being compared

The [recorded comparison and provenance](rs44-legacy-field.md#reproducing-the-short-comparison)
describe the single IC-7100 capture in Cedar Park and include commands
for replay. The [original slot analysis](rs44-auto-field.md#replaying-the-recorded-slot-times)
records how the older code assigned slots. The following results update
the receiver comparison while retaining those original observations.

The [native comparison](calculations/rs44-tracked-replay.cpp) reads
287,748 samples of previously recorded, 8 kHz mono audio. It compares a
refined ordinary browser and a separate historical browser against the
six FT4 events logged in the field. It matches burst midpoints within
one second and requires the same mode and exact message. A repeated CQ
in a later slot counts as a different burst. Neither browser uses the
field log for acquisition or applies a new radio dial correction.

| Receiver implementation | Ordinary | Additional from history | Overlap with field detector after history | FT8 |
|---|---:|---:|---:|---:|
| Original code in `c270b6dd` | 5 | 1 | 5 of 6 | 0 |
| Expanded trajectory search | 5 | 2 | 6 of 6 | 0 |

The repeatable additions are `N4ZWQ WD0GOL R-10` from the original
historical search and now `N4ZWQ WD0GOL 73` as well. The latter was
already in the field log. Agreement between decoders of the same
recording is useful corroboration. These seven messages do not
constitute seven independent paths, a reliability estimate or an
acknowledgement of a local uplink. The observed gain compares complete
searches. It does not isolate which refinement recovered the 73.

The two CPU replays took 2.88 s and 4.71 s respectively in one run each
on an AMD Ryzen 5 PRO 5650U with 15,677,412 KiB reported host RAM and GCC
14.2 using `-O3 -ffp-contract=off -fno-fast-math`. Each measurement
includes both browsers, input and output. This is an indication of
cost on this excerpt. It does not measure live processing backlog,
parallel Matrix traffic, the GUI or any GPU.

## Transferring the Matrix search to FT signals

The [Matrix history work](../../algorithms-matrixModem/Sol-6.2/received-history-design.md)
and [carrier trajectory search](../../../src/matrix/carrier_trajectory.hpp)
motivate retaining observations, reusing spectral projections across
many plausible frequency tracks and spending more work on surviving
hypotheses. The [native FT browser](../../../src/legacy/ftx.cpp) uses
these techniques for the public FT waveforms, with the same engine
available to both modems. A Matrix keyed tone schedule and a Matrix
message decoder cannot stand in for FT synchronization, symbol mapping
or error correction. The [protocol paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf)
describes the modulation and coding.

1. Keep ordinary decoding first. A separate intensive pass reviews the
   original observations with up to 240 stationary candidates and 50
   belief-propagation iterations per attempt. A successful fit of up to
   two ordinary signals permits one more search on the residual. The
   original samples remain available even if subtraction is imperfect.
2. Re-index one waterfall with half-tone and half-symbol sampling to test
   positive and negative linear drift. Cover the full audio search band
   for newly available frame starts, with overlap across window edges.
   Reuse one scratch plane, independent of the number of slopes. Keep
   up to four Costas proposals per nonzero slope and try the FT decoder
   directly along each proposal.
3. Revisit up to ten stationary and twelve unsuccessful moving proposals
   on the corresponding original or residual samples. Integrate the
   proposed frequency slope as quadratic phase, estimate timing and
   residual drift from the synchronization groups, and test a fixed
   fit and, if needed, a moving fit. Report the frame's start in the
   original sample stream and the carrier at its midpoint.
4. Keep the usual FT parity, CRC and message validation. A synchronization
   peak by itself is insufficient. Preserve ordinary results and suppress
   repeated detections of the same burst in overlapping searches.

For a tone separation of `1/T` and sync-group separation of `L T`,
one coarse step is `1/(2 L T²)` Hz/s. The tested slopes below are
relative to the audio presented to the browser, which may already be
Doppler corrected. They are search settings, not upper bounds on orbital
Doppler or guaranteed acquisition ranges.

| Mode | T | L | Nonzero steps | Outermost coarse slopes |
|---|---:|---:|---:|---:|
| FT4 | 48 ms | 33 | ±1 through ±6 | ±39.46 Hz/s |
| FT8 | 160 ms | 36 | ±1 through ±12 | ±6.51 Hz/s |

A window for one mode therefore adds at most 48 moving searches and
44 fine time-domain attempts including the residual pass. The upper
limit for FT4 moving searches is 24. Each pass keeps at most 64 distinct
decodes. These limits trade search depth for bounded receiver work.
Strong interference, abrupt tuning changes, curved tracks, unresolved
nearby carriers and signals outside the audio passband can still cause
misses. A different search or subtraction strategy may do better.

The [23 December Highland replay](rs44-highland-reception.md) adds
two FT4-only searches on the original audio. Their separate bounds
are six additional stationary fits and four repeat-time fits per FT4
window. The earlier 44-attempt bound above still applies to the original
search including subtraction. With both additions the total is at most
54 fine fits per FT4 window. FT8 is unchanged.

When Legacy requests GPU processing, the [shared Vulkan path](../../../src/legacy/ftx_search.cpp)
scores the ordinary, intensive and residual Costas positions, including
the shifted planes. Sorting, waveform fitting, soft demodulation, LDPC,
CRC checks and subtraction remain on the CPU. An unavailable backend
retries the same search on the CPU and reports fallback. Matrix satellite
uses the CPU for FT search so its own FSK receiver can use the GPU.

## Regression checks

Build the native test before selecting the two CPU checks.

```sh
cmake --build build/dev --target test_legacy_ftx --parallel 2
ctest --test-dir build/dev --output-on-failure -R '^legacy_ftx(_fallback)?$'
```

The [test cases](../../../tests/test_legacy_ftx.cpp) include seeded
off-grid carriers at +26.3 and −31.4 Hz/s for FT4 and −5.97 and +4.83
Hz/s for FT8. Each uses `CQ N1ABC FN42`, a 1287.3 Hz midpoint,
a 4,197-sample start offset, 0.25 amplitude and Gaussian noise with
standard deviation 0.1. The test integrates the carrier independently
of the receiver's slope bank. The ordinary refined browser missed all
four and intensive replay returned exactly one valid message per case,
within half a symbol of the start and half a tone of the midpoint.
These are deliberately difficult drift cases with appreciable signal
strength. They do not establish a weak-signal threshold.

The two overlap tests still recover a weaker caller. Separate 24 s
silence and noise examples produce no decoded text. These short negative
controls do not bound a long-term false alarm rate. The forced fallback
test compares candidate order and decoded events against the CPU,
including a mid-burst change of processor. It requires zero GPU searches.
The separate `test_legacy_ftx --require-gpu` check requires actual
Vulkan dispatch on suitably equipped hardware. CPU fallback provides
no evidence of device throughput.

## Physical device check

The local Release build passed `build/dev/test_legacy_ftx --require-gpu`
on the Ryzen 5 PRO 5650U host. Vulkan reported **AMD Radeon Graphics
(RADV RENOIR)**. The native comparison verified twelve candidate searches
and CPU/device agreement on the two stored WSJT-X examples, including
changing processor during capture. The following are counts of actual
GPU searches, including trajectory proposals, and decoded messages.

| Recording | Ordinary GPU searches | Ordinary messages | Intensive GPU searches | Intensive messages |
|---|---:|---:|---:|---:|
| FT4 `000000_000002` | 15 | 14 | 135 | 16 |
| FT8 `210703_133430` | 71 | 8 | 417 | 8 |

For a field comparison, run the same replay command from the
[short comparison](rs44-legacy-field.md#reproducing-the-short-comparison)
again with `--require-gpu` before the three input files. Both this run
and the CPU run matched all seven D3 burst times and strings as printed,
including the two additional history results. The physical Radeon
performed 210 ordinary and 1,236 intensive GPU searches. The optional
flag fails on CPU fallback when a search window is available.

This checks the Vulkan synchronization work. The FT protocol decoder,
fitting and waveform subtraction still use the CPU. No speedup or
complete-receiver capacity follows from the counts. Matrix Satellite
uses CPU candidates even when GPU processing is enabled for Matrix FSK.
With no exposed physical device, the same binary reported CPU fallback
and zero GPU candidate searches as expected.
