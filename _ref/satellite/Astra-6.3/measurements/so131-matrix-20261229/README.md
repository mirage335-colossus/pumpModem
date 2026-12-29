# SO-131 compensated Matrix FSK from Cedar Park, 29 December 2026 UTC

**One transmission reached NG5P in Arkansas.** The native receiver recovered
`ab3pi` from the recording with automatic frequency acquisition and jump
recovery, then confirmed completion from five scored quiet intervals.
Disabling jump recovery on the same input lost the word. The tones drifted
less than on the [previous pass](../cedar-park-matrix-20261228/SO-131-chirps.md),
although several still swept when the transmitter ran out of correction range.

[Listen to the 29-second USB recording](captures/SO-131-NG5P-034551-UTC.wav)
· [Receiver decisions](analysis/AR-if-j1.txt)
· [Station log](station/first.log)
· [Sensitivity and longer transmissions](sensitivity/README.md)
· [Implementation notes](../../../../satellites/SO-131/README.md)
· [Checksums](SHA256SUMS)

![SO-131 received tone tracks before and after compensation, with a detail of intervals 88 through 99](downlink.png)

## What went on air

The operator supervised an IC-7100 with vertical antennas and no external
amplifier. The station used the approximate Cedar Park site 30.5052° N,
97.8203° W, 240 m. The [AMSAT update](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn)
retrieved at 03:43 UTC supplied [NORAD 101101](orbits/SO-131.kvn), epoch
27 December 18:28:29.477 UTC. [SGP4 visibility](orbits/visibility.txt)
ran from 03:42:27 to 03:53:05 UTC, peaking at 22.74° at 03:47:45.
Cedar Park rose from about 15.7° to 17.5° during DATA, Arkansas from
17.4° to 20.8°. The [clock check](station/clock.log) found NTP active.
Three responding servers put UTC about 58–65 ms ahead of the host.
One timed out. The station and the receiver packet timestamps shared
that host. There was no manual clock step during capture.

The [published pair](https://www.amsat.org/live-fm-satellites/) was
145.925 MHz up and 436.888 MHz down. The intended path was the
[non-regenerative relay](https://www.nebrija.com/unne1b/en/index.html).
There was no independent telemetry confirmation of the onboard mode.
The radio used USB-D split, no access tone, 100% RF control (255/255,
nominal 50 W on 2 m), USB MOD 44 and playback at −8 dB. It used the
paired USB codec and passed a [five-second downlink check](station/so1311798515951-before.pcm)
before keying. The check is mono signed little-endian 16-bit audio at
48 ksample/s. No separate noise signal or second transmission was sent.

* At **03:45:51.616 UTC** (21:45:51.616 CST on 28 December), the scheduled
  Public Amateur message `ab3pi` was one 10-bit word, **1004**, FEC 0,
  ordinal **878181617**. The 20.480 s waveform had four copies, 128
  intervals at 6.25 Bd, 32 positions spaced 62.5 Hz and adaptive transitions.
  A short Morse AB3PI identifier followed 200 ms after DATA.
* The [native exciter](../../../../../src/matrix/so131_exciter.hpp) used
  [gain 1.38 and time constant 0.51 s](../../../../../include/datapump/satellite/so131.hpp)
  before Doppler correction. The audio reference was 1531.25 Hz. With
  q = 1 − range rate / 299792.458 in km/s, the USB dial tracked
  145925000 / q − 1531.25 Hz at approximately 0.2 s intervals. The
  mono render used 48 ksample/s and 32500 peak scaling for DATA.
* All 24 sampled DATA forward-meter readings were nonzero, from 200 to
  217 with median 212 on the radio scale. ALC ranged from 17 to 69.
  Meter sampling cannot resolve 160 ms dips or measure radiated watts.
  The log maps missing meter reads to zero. Its two zeros occur after
  DATA. The radio confirmed receive at 03:46:16.192 and restoration at
  03:46:17.079 UTC. A [separate check](station/release.log) found no radio
  or codec user and both PCM channels restored to −23 dB.

## Receiver comparison

The same band-limited Arkansas input and public calendar were used for
each pair. The automatic path received the first logged dial and the
orbit, with no measured carrier correction, beacon, sent word or specific
opening supplied to the decoder. An offline driver used the native
[recording conversion and IF acquisition](../../../../../tests/test_matrix_satellite_recordings.cpp).
The controlled start of the replay near DATA and the chosen 20.48 s
profile limit the result. This was an offline decode of a real downlink.
It did not test a full-duplex radio or live GUI reception.

| Arkansas replay | Jump recovery off | Jump recovery on |
|---|---|---|
| Automatic SO-131 IF search | [No word](analysis/AR-if-j0.txt) | [Complete via jumps](analysis/AR-if-j1.txt), 10.519 vs 9.470 |
| Fixed nominal center | [No word](analysis/AR-0-j0.txt) | [No word](analysis/AR-0-j1.txt) |
| Fixed −1290 Hz after inspection | [Complete](analysis/AR--1290-j0.txt), 10.330 vs 9.057 | [Complete via ordinary scoring](analysis/AR--1290-j1.txt) |

The −1290 Hz correction came from a separate wide search of the known
opening over 1,024 words. It placed 1004 first at −1289.06 Hz. It is
specific to the receiver and pass. It also brings the low side of the
measurement close to zero USB audio. Neither [West Virginia](analysis/WV-if-j1.txt)
nor [New York](analysis/NY-if-j1.txt) yielded a word in automatic replay.
Their elevations were only about 8–10° and 3–4° during DATA. The
[previous Arkansas control](analysis/previous-if.txt) also needed jumps
with automatic acquisition. A higher score on that earlier recording
does not measure greater or lesser distortion.

## Did the tones hold their frequency?

Measure absolute peak movement between 32 and 128 ms into each tone,
using the [previous Arkansas procedure](../cedar-park-matrix-20261228/SO-131-chirps.md#reproducing-the-measurements).
Require at least 14 dB peak over median in all nine 24 ms windows and
keep the midpoint at least 125 ms from the nearest modeled SDR retune.
One tone spacing is 62.5 Hz. Distinct UTC addresses gave different tone
orders. These are descriptive comparisons of two passes with different
fading and SDR hardware (v4 then v3), not a controlled effect size.

| Recording and measurement band | Retained tones | Median movement | At least one spacing |
|---|---:|---:|---:|
| [28 Dec, Arkansas attempt 2](../cedar-park-matrix-20261228/analysis/SO-131-sweeps.tsv), full analysis band | 28 | 82.03 Hz | 19 |
| [29 Dec, compensated](analysis/all-peaks.tsv), full analysis band | 108 | 11.72 Hz | 19 |
| [29 Dec, excluding the low-side image](analysis/drift.tsv) | 108 | 7.81 Hz | 15 |
| Same, command clear of both limits | 77 | 7.81 Hz | 2 |
| Same, command reached either limit | 31 | 46.88 Hz | 13 |

The [command table](analysis/command.tsv) reconstructs the native
transmit phase and records the fraction of the central 96 ms within
0.01 Hz of −1000 or +937.5 Hz. The regenerated DATA PCM matched the
preflight render over all 983,040 samples. This does not measure the
analog output. In intervals 93–96, the four targets differed but all
four reached the lower bound. Interval 94 stayed there for the entire
central window while the received peak moved about 86 Hz. The result
supports a useful correction with residual distortion near the bounds.
It gives no reason to disable the jump fallback or to widen the uplink
beyond the published grid.

For [sensitivity checks](analysis/sensitivity.tsv), each 8 ksample/s
complex window has 192 samples weighted by 0.7 − 0.3 cos(2πj/192)
and zero-padded to 1024. The median uses bins −225 through 225.
The peak search starts at bin −225 in the full comparison. For the
image check it starts at −128 (−1000 Hz) because the received audio
center is near 1110 Hz and the USB low cut was 90 Hz. This excludes
the conjugate image of real audio and can also exclude an actual
outlying tone. The shaded part of the plot uses the same exclusion.
The 7.8125 Hz grid is finer than the independent resolving power.
Varying this pass's alignment from −150 to −100 ms at the original gate
and guard kept the full-band median between 7.8 and 11.8 Hz.

## Replaying the observations

The [raw recordings](captures/) are original OpenWebRX 12 ksample/s
IMA ADPCM prefixes through 03:48:50 UTC or the last earlier packet.
ARc is NG5P, Arkansas (34.81, −92.21, 95 m), NYc is W2NDG, New York
(41.74309, −74.02873, 200 m) and WVc is Wellsburg, West Virginia
(40.277594, −80.54065, 400 m). These positions are approximate.
The WV tuner changed band at the end of its recording. Its replay
contains 179.896 s of actual samples. The listening excerpt is the
decoded Arkansas audio from sample 624000 for 29 s without retuning.
The original streams preserve both negative controls and the quiet
intervals needed for independent tests of acquisition and completion.

1. For each site, read the three-column packet table (arrival Unix ms,
   cumulative bytes, requested dial Hz) and the dial table (command Unix
   ms, dial Hz, cumulative bytes). Apply the 115 ms dial delay in
   [matrix_field_capture.hpp](../../../../../tests/matrix_field_capture.hpp).
   The [orbit tables](orbits/) contain Unix seconds, predicted 436888000 × q
   in Hz and elevation in degrees. USB was 90–4800 Hz with a nominal
   2400 Hz audio center. The IF reconstruction cannot recover missing
   spectrum or validate the RF filter of the IC-7100.
2. Use `Excerpt{siteStem, orbitFile, 0, 0, 1798515946., 180, 0, .170}`
   for `convert` with all recorded packets. Use the automatic center
   and `acquire(capture,101101)` for the IF trials. For the fixed centers
   pass 0 or −1290 Hz directly to `convert` and skip `acquire`.
   Use `field_plan(145925000.,436888000.,4,10,7)`, the Public Amateur
   key, CPU and 150 ms capture uncertainty. Toggle
   `search.so131_jump_recovery`. Push 16,000-sample blocks in order and
   decode the returned payload only on physical completion.
3. For the compensated waterfall and sweep table, use the first 36 s of
   the same cut normalized separately with a −1290 Hz center, input index
   588050. Start the analysis 125 ms before the scheduled opening, using
   the observed decoder alignment. The previous panel uses the archived
   33 s AR2 conversion and its −100 ms alignment. The waterfall and detail
   show bins relative to their respective centers with identical colors
   for power relative to each window's median.
4. The station used development libraries with checkout `35180d79` and
   concurrent GUI and planner work. [Provenance](station/provenance.txt)
   records the hashes observed during this test. The shared GUI library
   was rebuilt afterwards. No exact clean-build identity is inferred.
   Run the [eight receiver checks](../../../../satellites/SO-131/README.md#replaying-the-receiver)
   from the repository root. To verify the whole archive from this directory, run
   `sha256sum -c SHA256SUMS && (cd sensitivity && sha256sum -c SHA256SUMS)`.

## Reference files for implementation

The three ADPCM streams and the five-second station check are the original
recordings. Use the following derived files for repeatable comparisons.

* [Arkansas IQ](analysis/matched.cf32) contains the separately normalized
  36 s cut from step 3, with 288,000 little-endian float32 pairs, I then Q,
  at 8 ksample/s. Regeneration from the archived stream matched the original
  `matched.cf32` SHA-256 in [provenance](station/provenance.txt). Use the
  longer conversion in step 2 for receiver completion and noise measurements.
* [Reconstructed transmit DATA](station/DATA-reconstructed.s16) contains
  983,040 mono signed little-endian 16-bit samples at 48 ksample/s. It
  covers only the 20.480 s Matrix signal. The native exciter used a 1650 Hz
  profile center, a −118.75 Hz shift, continuous state across 1024-sample
  blocks and rounding after multiplication by 32500 in single precision.
  Each of the 128 mean-square levels agrees with [the field table](analysis/command.tsv)
  within 0.000005 dB, its rounding precision.

The original full playback file `tx1798515951.s16` was unavailable during
archiving. Its original hash remains in the provenance record. A later
render including an assumed Morse tail did **not** reproduce that hash.
The earlier DATA comparison above was made during the experiment. The new
per-tone check cannot independently establish sample identity with the
original playback, or measure the transmitted RF. The listening WAV retains
the received identifier. The [offline reference check](sensitivity/README.md#checking-the-archive)
rebuilds the IQ and DATA and compares the WAV with the raw recording.
