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
| [Scheduled grid comparison](#scheduled-grid-comparison) | Original synthetic trials with the two default public schedules, two earlier inverse designs and an uncorrected control. |
| [29 December, 16:52 UTC pass](20261229-1652/field/README.md) | First 16-position field test. The completed short transmission led all 1,024 candidates in the known-opening comparison. The original receiver missed it. The updated receiver completes the message on replay. Includes the [original plan](20261229-1652/README.md), recordings, radio logs and replay tools. |
| [Downlink waterfalls and residual chirp](20261229-1652/field/waterfall/README.md) | The 16-position recording shows a likely downward sweep in tone 87. A larger arc near the end did not track the scheduled tone sequence. |
| [Receiver under changing chirp](changing/README.md) | Mid-message changes in sweep direction and relay response, missing first halves, and fresh field replays with the normal receiver. |
| [Regularized inverse and paired controls](20261229-1652/tx-robustness.md) | Reduced correction when the satellite relaxes less or stops chirping. Includes fitted-boundary losses and longer trains. |
| [Current receiver and scheduling checks](readiness.md) | Native field replay, changing sweeps, CPU service cost, tuning error, weak passes and calendar selection. |

## Maintaining the field replays

Each row below identifies an actual transmission from Cedar Park. Times
are DATA openings in December 2026 UTC. All used the Public Amateur word
`ab3pi` (1004), FEC 0. The links in the first column open the station
logs. The same text at another UTC address has a different tone order.

| UTC | Ordinal | Arkansas evidence and its use |
|---|---:|---|
| [28 · 04:05:46.624](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/station/so131.log) | 878140013 | Uncompensated 32 positions. A pre-existing two-tone signal produced a convincing wrong answer from five selected jumps. Keep this interference control. |
| [28 · 04:07:06.496](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/station/so131-second.log) | 878140052 | Uncompensated. Automatic replay needs jump recovery. Use this for the [measured sweep range](readiness.md#measured-and-simulated-sweeps). |
| [28 · 04:08:07.936](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/station/so131-third.log) | 878140082 | Sparse evidence at the known opening. The operator reported [power dips](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md#po-and-alc-observations). The meter samples cannot establish their depth or duration. |
| [29 · 03:45:51.616](../../satellite/Astra-6.3/measurements/so131-matrix-20261229/station/first.log) | 878181617 | Compensated 32 positions. Keep automatic, fixed-center and other-site controls separate. The fitted −1290 Hz correction belongs to this recording. |
| [29 · 16:54:24.512](20261229-1652/field/station/A.station.log) | 878204719 | Narrow 16 positions, trial A. The recorder changed bands and transmission stopped early. The prefix cannot supply a complete word. |
| [29 · 16:57:37.024](20261229-1652/field/station/C.station.log) | 878204813 | Narrow 16 positions, trial C. The original automatic receiver missed it. The later receiver completes it on replay with both Auto calendars enabled. |

Use the [capture notes](20261229-1652/README.md#capture-provenance) when
changing recorder timing, profile-loss handling or the IC-7100 audio path.
For a new pass, keep the original audio with each site's packet times,
dials, receiver profile and orbit. Keep the station clock, exact transmitted
schedule, drive reference, meter readings and release record alongside it.
Preserve failures and interrupted segments separately. A known-opening
rank, a live station log and an automatic replay answer different questions.
Trial C preceded the [regularized transmitter](20261229-1652/tx-robustness.md).
The coordinated 24 s setting and the longer simulated trains still need
their own field evidence.

### Additional receiver monitoring

The separate 29 December 05:18 UTC monitoring window has **metadata only**.
The [Arkansas monitor](20261229-0518/AR.monitor) reached the UHF profile
on its fifth connection. The [packet table](20261229-0518/AR-05.tsv)
contains 6,275 arrival times, cumulative byte counts and requested dials
through 05:25:28.904 UTC. The last count was 2,371,883 bytes. The matching
ADPCM stream was unavailable when archived. Retain the [dial log](20261229-0518/AR-05.log)
and [predicted Arkansas track](20261229-0518/AR131.orbit) to check tuning
and coverage against packet arrival. The track columns are Unix seconds,
predicted downlink Hz and elevation in degrees. [Fort Worth](20261229-0518/FW.monitor)
found no suitable profile and [New Mexico](20261229-0518/NM.monitor)
received no audio. These records cannot establish a transmission or decode.

### Verifying the recordings

Run from a clean checkout at the repository root. The first archive also
contains other spacecraft. The newer [checksum list](SHA256SUMS) covers
the supplemental monitoring data, local receiver check, pass elements,
rehearsal and the two original narrow-grid manifests. Verify the files
inside each archive too.

```sh
set -eu
measurements=_ref/satellite/Astra-6.3/measurements
so131=_ref/satellites/SO-131
for dir in "$measurements/cedar-park-matrix-20261228" \
           "$measurements/so131-matrix-20261229" \
           "$measurements/so131-matrix-20261229/sensitivity" \
           "$so131" "$so131/20261229-1652/field" \
           "$so131/20261229-1652/field/waterfall"
do
    (cd "$dir" && sha256sum --quiet -c SHA256SUMS)
done
```

## Replaying the receiver

From the repository root with the development build configured, run

```sh
cmake --build build/dev --target test_matrix_satellite_recordings
build/dev/test_matrix_satellite_recordings --so131-if
build/dev/test_matrix_satellite_recordings --so131-compensated
build/dev/test_matrix_satellite_recordings --so131-narrow
```

The [recording test](../../../tests/test_matrix_satellite_recordings.cpp)
operates on files. The first command after the build checks the earlier
Arkansas pass. The second checks all eight comparisons from 29 December.
The receiver uses packet timing and orbital predictions for automatic IF
acquisition. Only the evaluator checks the expected payload and address.
Each successful run must close on five scored quiet intervals.

The last command starts from Arkansas AR-02 ADPCM, dial history, packet
times and orbit samples. It exercises the narrow IF path, all word labels,
automatic onset and the original public UTC calendar. It also runs the
same samples through the two simultaneous calendars selected by Auto.
The receiver at `dc24bae0` returned word 1004 (`ab3pi`), ordinal
878204813, score 9.91018 against
9.65231, and all five quiet observations. Repeating on the same IQ with
UTC displaced by one minute gave no word or completion. The historical
[known-opening analysis](20261229-1652/field/README.md) and the [earlier
receiver comparison](changing/README.md) record what was possible before
these changes. The field data informed development and are not a holdout.

For the compensated Arkansas capture, automatic acquisition succeeded
with [jump recovery](../../../src/matrix/so131_jumps.hpp) enabled. The
fixed nominal center failed both ways. At the post-pass −1290 Hz center
ordinary processing succeeded both ways. The New York and West Virginia
automatic replays yielded no words. A changed control result merits checking
the input, UTC address, payload and completion before updating the baseline.

## Design evidence from the original grid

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

## Scheduled grid comparison

The [implementation](../../../docs/matrix-satellite.md#so-131-scheduled-fsk)
keeps 16 targets and the full −1000 to +937.5 Hz command range. It can
select 31.25 or 62.5 Hz spacing. Both default public schedules selected
62.5 Hz after charging for the complete carrier search, local windows,
motion and interleaving. Restricting the planner to 31.25 Hz left a gap
in the public schedules. Reconsider tighter spacing when those costs fit.
The earlier sensitivity archive predates this profile and used different
keyed placements.

A pilot used four copies, five looks and seven interleaved words on
the 31.25 Hz grid. Over four synthetic nine-word trains (184.32 s),
10.24 s sections reduced time at the drive limits from 13–49% to
less than 0.01%. All four fixed-offset controls also decoded at
26 dB-Hz. That layout did not meet the full public motion and search
budget. Its limiting figures do not describe the selected schedules.

### Earlier inverse used for this comparison

The following calculation and results describe `e397705f`. The
[current inverse](20261229-1652/tx-robustness.md) uses a 1.11 s decay
in its affine forecast and chooses the feasible offset nearest zero.
This limits excess correction on a relay with little or no chirp.

The earlier inverse previewed actual transmitted order, including interleaving,
and chose an offset of at most ±62.5 Hz. A constant target offset
preserves relative frequencies across the word. At each end of a hold,
the approximate required drive for offset `x` is
`b₀ + (f + A/τ + x(1 + t/τ))/g`, where `A` is the accumulated frequency
area in cycles including keyed phase turns. Intersect the allowed
intervals for `x`. Within the intersection, prefer the value that
brings the predicted background back toward zero. This forecast omits
details of the edge glides. The actual inverse follows the smoothed
waveform and updates its state using the command after limiting.

For words longer than the preview limit or with no common feasible offset,
use sections of at most 10.24 s. If a section still cannot fit, center it
as far as the allowed offset permits and retain the hard command limits.
Offset changes have an 8 ms time constant. Always dividing a feasible
20.48 s word in half raised the centered RMS errors on the two
single-word late-fit examples from 10.3 and 10.5 Hz to 19.9 and
43.2 Hz. Prefer one offset when it fits.

### Experiment

The [native measurement driver](scheduled.cpp) uses the production
calendar bank, amateur key, modulator, transmit inverse, limiting relay and
streaming CPU receiver. It selects the calendar closest to 25 s for the
given message. The one-word trials use `ab3pi` (1004), including a new
synthetic schedule at the field opening. Nine and thirty words use
the brief calendar for 55.296 s and 184.320 s respectively. Varied
payloads come from MT19937 seeded with 19490 plus the sequence number.
Biased payloads select the logical word whose mean lies closest to
−111.328125 Hz in the first half, then −236.328125 Hz. The interleaver
determines the actual transmitted order. These stress messages are
deliberately unusual.

All methods use the same narrow grid. Here `adaptive` uses the original scheduled inverse,
`fixed` sets its target shift to zero, `previous` uses the earlier
1.38 and 0.51 s inverse, and `off` sends the unmodified grid through
the same distorting relay. The fitted channel uses gain 1.25 and τ
0.555 s. The late channel uses 1.20631 and 0.545 s for the entire train.
They represent two stationary fits to a single pass. Neither establishes
how the relay will vary after the recorded 20.48 s.

The [results](scheduled.tsv) count adjacent nonzero IQ samples within
0.01 Hz of either command limit. Measure residual frequency over 64
samples at each hold midpoint before adding downlink noise. Remove one
mean per train for the RMS and peak columns only. The decoder receives
the original uncentered return with matched complex Gaussian noise,
150 ms UTC uncertainty, a single scheduled calendar, 16,000-sample
blocks, one CPU worker and room to score physical silence. Require the
exact payload and UTC address sequence, zero wrong decisions and five
quiet observations ending in completion. A partial decode is a miss.

The uplink uses 155 dB-Hz to isolate distortion. There is no ground
residual, loss of capture, traffic, or fading in this comparison.
See [separate blind and moving-carrier tests](../../../docs/validation.md#so-131-scheduled-fsk).

| 184.32 s message | Drive at limit, fixed → adaptive | Late-fit centered RMS, fixed → adaptive | Previous inverse | Off |
| --- | ---: | ---: | ---: | ---: |
| Varied | 23.95% → 0% | 77.26 → 20.50 Hz | 90.71 Hz | 75.36 Hz |
| Biased | 45.84% → 25.79% | 131.31 → 70.26 Hz | 141.72 Hz | 75.65 Hz |

There were 1,474,557 measured steps per long train. Neither zero
limiting nor a small residual guarantees successful reception. At
31 dB-Hz all 48 comparisons completed, including all controls.

At the weaker levels on the late fit (21 dB-Hz for one word and
25 dB-Hz for longer trains), adaptive, fixed and off each reproduced
all eight messages. The previous inverse reproduced six. It missed the
first biased nine-word message and closed after only 28 of 30 decisions
on the long biased message. Twenty of those 28 differed in payload or
address from the expected sequence. The `complete` column records the
receiver's physical completion decision alone. This is why it must be
checked alongside `decoded`, `wrong` and `quiet`. The comparison supports
less distortion on the tested messages. It cannot establish a reception
probability or a sensitivity advantage over the fixed and off controls.

### Reproducing the scheduled comparison

From the repository root at `e397705f` with the native development build
configured on Linux, run the following. Building the driver against a
newer exciter changes the comparison. The normal variates use the host C++
standard library. Compare paired outcomes on the same build. The
retained run used GCC 14.2.0, a Release Ninja build, Ryzen 5 PRO 5650U
and 15,677,412 KiB visible memory. The linked Matrix static library
had SHA-256 `9c96bed7e1481ad5a915cd4717fd42078027d8ef16a73dbeb8fd28f2df3cd5da`.
The results table had SHA-256
`8616489eb2eab9185edf684dee24b32e36ffef3361eb0dfa7e0444989a7cc7b6`.

```sh
cmake --build build/dev --target test_satellite_transfer
out="$PWD/local-evidence/so131-check"
study="$PWD/_ref/satellites/SO-131"
mkdir -p "$out"
(
  cd build/dev || exit 1
  libs=$(ninja -t commands test_satellite_transfer | tail -1 |
    sed -E 's/^.* -o test_satellite_transfer +//;s/ +&&.*$//')
  c++ -std=c++20 -O3 -march=native -pipe -I../../include -I../../src \
    "$study/scheduled.cpp" -o "$out/scheduled" $libs -l:libasound.so.2 -l:libfftw3f.so.3
)
"$out/scheduled" > "$out/scheduled.tsv"
diff -u "$study/scheduled.tsv" "$out/scheduled.tsv"
```
