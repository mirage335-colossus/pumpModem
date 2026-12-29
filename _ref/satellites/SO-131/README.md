# SO-131 implementation evidence

SO-131 (UNNE-1B, NORAD 101101) was tested on the 145.925 MHz uplink and
436.888 MHz downlink. The observations support a frequency-dependent
relay response. No onboard telemetry confirmed the operating mode.
See the [mode and link assumptions](../../satellite/Astra-6.3/so131-vertical-coverage.md)
and [Matrix satellite guide](../../../docs/matrix-satellite.md).

| Evidence, UTC | What it tests |
|---|---|
| [28 December, uncompensated](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/SO-131-chirps.md) | Strong sweeps within a tone. Changes between adjacent tones retained information. Five selected jumps also gave a wrong word a high correlation. |
| [29 December, compensated](../../satellite/Astra-6.3/measurements/so131-matrix-20261229/README.md) | Original SDR audio from three sites, on-air settings, timing, oscillator corrections, meter readings and full receiver outcomes. Arkansas returned one complete message. |
| [29 December, sensitivity study](../../satellite/Astra-6.3/measurements/so131-matrix-20261229/sensitivity/README.md) | Model fit with a chronological holdout, paired noise trials, candidate shifts and sustained 61 and 184 second simulations. Only 20.48 seconds of DATA were on air. |

## Replaying the receiver

From the repository root with the development build configured, run

```sh
cmake --build build/dev --target test_matrix_satellite_recordings
build/dev/test_matrix_satellite_recordings --so131-if
build/dev/test_matrix_satellite_recordings --so131-compensated
```

The [recording test](../../../tests/test_matrix_satellite_recordings.cpp)
operates on files. The first command after the build checks the earlier
Arkansas pass. The second checks all eight comparisons from 29 December.
The receiver uses packet timing and orbital predictions for automatic IF
acquisition. Only the evaluator checks the expected payload and address.
Each successful run must close on five scored quiet intervals.

For the compensated Arkansas capture, automatic acquisition succeeded
with [jump recovery](../../../src/matrix/so131_jumps.hpp) enabled. The
fixed nominal center failed both ways. At the post-pass −1290 Hz center
ordinary processing succeeded both ways. The New York and West Virginia
automatic replays yielded no words. A changed control result merits checking
the input, UTC address, payload and completion before updating the baseline.

## Implications for the next implementation

The [exact inverse bound and narrower tone trials](../../satellite/Astra-6.3/measurements/so131-matrix-20261229/sensitivity/README.md#narrower-tones-for-so-131-only)
support testing **16 positions spaced 31.25 Hz apart for SO-131 only**.
Keep the full command range for compensation. The matched receiver
needs the same keyed alphabet and benefits from local frequency windows.
All four short schedules fit in the model, but none of the 184 s
schedules did. This is an offline candidate. Leave other satellites,
ordinary Matrix FSK and FM-D unchanged.

1. Keep [transmit correction](../../../src/matrix/so131_exciter.hpp)
   separate from ground Doppler and receiver tuning. The [bounded inverse](../../../include/datapump/satellite/so131.hpp)
   must advance with the drive actually emitted across glides, interleaved
   words and block boundaries. A long string of low targets can exhaust
   its range. A nearly stationary received peak can still be many tones
   away from its target.
2. Evaluate a common target shift **before** inversion using the actual
   ordered, keyed tones. Keep the original drive limits. The offline
   [screen](../../satellite/Astra-6.3/measurements/so131-matrix-20261229/sensitivity/screen.tsv)
   favored +125 Hz for the recorded order and 0 or +31.25 Hz for the
   longer varied messages. A fixed +125 Hz hurt the longer controls.
   Retuning only gain and relaxation time had little effect on sensitivity.
   The +125 Hz candidate traded more early clipping for less late clipping.
3. Compare with the deployed correction and with no correction through the
   [native relay](../../../src/matrix/fm_relay.hpp) and
   [complete receiver](../../../src/matrix/receiver.cpp). Keep equal total
   power and matched noise. A fit, a smaller sweep or a strong jump score
   alone cannot establish improved decoding. Retain the independent
   automatic acquisition checks even when centered sensitivity improves.

The estimated loss after centering was about 2 dB on the recorded word.
The nine-word simulations lost about 1 dB on varied words and 4–5 dB on
deliberately biased words. The latter stress case lost about 1 dB with
the adjusted inverse and shift. The recording supports increasing
saturation and a small center change. It does not establish a worsening
relay time constant. The study leaves late acquisition, other passes and
hardware behavior with the new settings unmeasured.
