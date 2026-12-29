# SO-131 · First 16-position field test, 29 December 2026

**The Arkansas recording supports a partial relay of `ab3pi`. The standard
receiver did not decode it.** In a separate analysis at the known UTC
opening, the transmitted word ranked first among all 1,024 candidates.
The evidence was strongest in the last 10.24 seconds. This pass did not
establish receiver sensitivity or performance over a longer transmission.

[Listen to the 29-second return](captures/NG5P-C-return.wav) ·
[Station log](station/C.station.log) · [Native receiver](analysis/C-automatic.txt) ·
[All-word comparison](analysis/C-word-rank.tsv) · [Checksums](SHA256SUMS)

## Pass and station

The operator confirmed a clear band, supervised the IC-7100 in Cedar Park
and used vertical antennas without an external amplifier. The
[AMSAT GP feed](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn)
refreshed at [16:41:26 UTC](station/AMSAT-response.txt) returned the same
[SO-131 elements](../SO-131.kvn) as the [rehearsal](../rehearsal.txt).
The [SGP4 prediction](station/live-refresh.log) put the pass at
16:50:59–17:02:31 UTC, peaking at 71.2° at 16:56:46. Times here are UTC.
Subtract six hours for CST. The [station clock](station/live-clock.log)
reported NTP synchronization, +36.52 ms offset and 31.14 ms root distance.
Both trial checks reported synchronization. No clock step was applied.
[Recent reports](station/live-reports.log) came from the
[AMSAT status service](https://status.amsat.org/). Onboard mode was not
independently measured.

The [published frequency pair](https://www.amsat.org/live-fm-satellites/)
was 145.925 MHz up and 436.888 MHz down. The station tracked the predicted
Doppler on both dials in split USB-D without a subtone. It verified RF
255/255 (nominal 50 W), USB MOD 44 and paired codec playback −8 dB.
With q = 1 − range rate in km/s divided by 299792.458, the TX dial was
145925000 / q − 1531.25 Hz and RX was 436888000 × q − 1650 Hz.
The five-second local checks and reference playback files are mono
48 ksample/s signed 16-bit little-endian. Both local checks passed.

Both attempts used Matrix Public Amateur FEC 0, word 1004, four copies,
depth two, ten looks and 128 holds of 160 ms. The SO-131-only grid has
16 positions from −500 to +437.5 Hz at 62.5 Hz spacing. The bounded inverse
used gain 1.25 and time constant 0.555 s. The [reference tables](reference/)
retain the actual keyed order, model frequencies, per-hold limiting,
planned dials and complete source PCM, including a 200 ms gap and CW AB3PI.
The PCM records the intended drive. A ended before the file finished.

| Trial | Scheduled DATA | First ordinal | What happened |
|---|---|---:|---|
| [A](station/A.station.log) | 16:54:24.512 | 878204719 | PTT and playback confirmed. Eight forward samples of 210–221. Arkansas changed profile about 2.7 s into DATA. The stale recording guard unkeyed the radio after about seven seconds. The operator reported identifying locally. |
| [C](station/C.station.log) | 16:57:37.024 | 878204813 | The operator authorized another short test. A fresh Arkansas segment covered DATA, the CW identifier and the full quiet tail. The radio reported RX at 16:58:01.674 and release at 16:58:02.688. |

C used its own UTC placement. It was independent of the [planned](../README.md)
reserve and long trials, neither of which ran. Cedar Park fell from 49.2°
to 38.6° and Arkansas from 22.2° to 18.0° through the end of the identifier.
All 24 forward samples during C DATA were nonzero, range 200–221, median
218 on the IC-7100 scale. ALC ranged from 36 to 59. A zero in the CW
interval occurred after DATA. These samples cannot resolve short dips or
measure radiated watts. After [A](station/live-release.log) and
[C](station/second-release.log) both PCM channels were closed, the mixer
was back at −23 dB and no process held the paired serial or audio devices.

## What the recordings establish

* West Virginia [changed to 433.2 MHz](captures/WV-01.log) before either
  attempt. The [first Arkansas recording](captures/AR-01.log) ended on a
  change to 28 MHz. Keep the [short prefix](captures/NG5P-A-prefix.wav)
  separate. Neither file contains a complete word. The normal estimator
  found [insufficient timing evidence](analysis/A-coverage.txt). At the
  earlier pass's −125 ms timing alignment an exploratory [prefix fit](analysis/A-prefix.txt)
  retained seven stable peaks. Its residual RMS was 57.94 Hz versus
  106.76 Hz for the closest of 111 other contiguous placements in the
  schedule. Additionally excluding the immediate command times removed one
  outlier and gave 9.95 Hz over six peaks. That exclusion was chosen after
  inspection. There is no valid full-message score for A.
* The [second Arkansas recording](captures/AR-02.log) ran to 17:03:20 UTC.
  The [automatic acquisition](analysis/C-automatic.txt) yielded zero
  words without a reported input gap. Fixed centers of
  [−1290](analysis/C-center-minus-1290.txt),
  [−1700](analysis/C-center-minus-1700.txt) and
  [−1460 Hz](analysis/C-center-minus-1460.txt) also missed. These
  respectively test the previous pass, an estimate from A and a post-hoc
  center from C. No scored quiet completion followed. Under the original
  [protocol](../README.md#scoring-and-interpretation), the [noise ladder](analysis/sensitivity.txt)
  stopped at the baseline failure. A [synthetic C control](analysis/synthetic-C.txt)
  with the same schedule, modeled relay, −1250 Hz offset, moving dial,
  added noise, 115 ms retune and 170 ms packet delays recovered the exact
  word and ordinal, then five quiet intervals without jumps or gaps.
* A separate [known-opening measurement](word_rank.cpp) compared all
  1,024 public words at the same UTC address and frequency search limits.
  The primary timing alignment of −125 ms was taken from the
  [earlier pass](../../../../satellite/Astra-6.3/measurements/so131-matrix-20261229/README.md).
  It uses the original 12 ksample/s USB audio. At −32, 0 and +32 ms from
  each hold midpoint, compute a 64 ms Hann spectrum with 3,072 FFT points.
  Omit frames within 125 ms of a modeled retune. Score each predicted bin
  by its power relative to the frame median over bins 24–1228, in dB
  clipped to [0,20]. An out-of-band sample contributes zero. Maximize the
  average separately for every word and block over one common frequency
  offset from −1796.875 to +1796.875 Hz in 7.8125 Hz steps. The scores are
  descriptive measures of agreement, with no calibrated detection threshold.

| Time into C | Rank of 1004 | Score | Best other score | Best offset for 1004 |
|---|---:|---:|---:|---:|
| 0–5.12 s | 737 | 2.424 | 3.114 | −1094 Hz |
| 5.12–10.24 s | 471 | 2.441 | 3.053 | −1438 Hz |
| 10.24–15.36 s | 1 | 5.498 | 3.803 | −1422 Hz |
| 15.36–20.48 s | 1 | 4.325 | 3.838 | −1461 Hz |
| Entire 20.48 s | 1 | 3.170 | 2.570 | −1438 Hz |

The correct word led over the entire slot, the second half and each late
quarter at all five timing choices (−125 ms and ±16/32 ms around it).
At −60, −30 and +30 seconds from the opening with the same word set and
primary lag, it ranked 856th, 526th and 515th. These correlated checks are
not independent success trials. The diagnostic knows the opening and always
returns a ranking. It lacks a null decision and physical completion test.

The [stable USB peaks](analysis/C-usb-holds.tsv) occurred in only seven
holds, 81–102, at this alignment. Require at least three dominant peaks
within 41 ms of the midpoint, each at least 14 dB over the median, sampled
every 16 ms with at most 31.25 Hz spread. Examples include −310.3 Hz versus
−312.5 Hz expected and −244.4 versus −250 Hz. The [quarter scan](analysis/C-scan.txt)
also placed the correct order above all 127 cyclic shifts in both late
quarters. It found no convincing first-half match. The nominal offset
moved about −39 Hz between the late quarters. This comparison cannot
separate fading, local frequency error, retune timing or loss of relay
capture from changes in compensation. C's modeled command never reached
the limits, while A's planned fraction was 0.023804%. Model headroom
alone did not guarantee a decode.

## Implementation lessons

1. Keep the original wide USB signal available for acquisition. All 187
   late-quarter target samples at the measured centers were inside the
   recorded 90–4800 Hz USB passband. Nine fell past the nominal ±1925 Hz
   conversion filter corner. That can attenuate weak tones. Avoid fitting
   a permanent dial correction to these pass-specific offsets. The
   measurement offsets use the nominal positions, while C's modeled
   midpoint includes an extra +62.5 Hz.
2. Use the complete C recording and the three off-time controls when
   evaluating a candidate receiver that can integrate through fades.
   Validate unknown openings and wrong addresses separately. A recovered
   known-slot rank cannot stand in for that validation. No part of this
   test measures a sustained 61-second transmission or a dB sensitivity loss.
3. A shared SDR can change bands mid-burst. Preserve independent recording
   segments and monitor the profile as well as arriving bytes. Here the
   recorder stopped immediately on a profile change, but station polling
   allowed approximately four further seconds. A direct stop notification
   and an independent stable second receiver would reduce that exposure.
4. In the local field helper a small nonblocking read initially
   [timed out](station/live-rx-check.log). Explicitly starting capture
   [passed on the radio](station/live-rx-2.log). For playback,
   [repeated drain calls timed out](station/live-silence.log). Initiating
   [ALSA drain](https://www.alsa-project.org/alsa-doc/alsa-lib/group___p_c_m.html)
   once and observing DRAINING → SETUP delivered
   [48,000 zero samples in 1.004 s](station/live-silence-2.log) without PTT.
   The [fixture](station/second-check.log) also exercised cancellation
   and restoration. The field fixes left the main modem and other
   satellite profiles unchanged.

## Reproduction and retention

The full [recordings](captures/) are irreplaceable inputs for the weak
return, physical quiet, off-time comparisons and interrupted-profile
case. Preserve them with the station checks, reference drive and dial
timing. ADPCM is OpenWebRX mono at 12 ksample/s. Each packet TSV row
gives epoch milliseconds, cumulative bytes and USB dial Hz. The dials
sidecars give epoch milliseconds, dial Hz and bytes. Use 170 ms for the
packet lag and 115 ms for retune lag. The raw orbit columns give Unix
seconds, azimuth, elevation, range, range rate and sunlight fraction.
The [A](station/A-identities.txt) and [C](station/C-identities.txt) hashes
identify the original working tools and renders. Use SHA256SUMS to check
the retained files. Temporary binaries, synthetic streams and duplicate
working copies may be retired once the archive has been verified.

The field tools used the local native libraries at revision `8bcf52ee`
after the initial `e397705f` rehearsal. The retained [replay driver](replay.cpp)
uses the project's normal recording test and the 16-position profile.
Its automatic cut uses 4,105 packet rows, the fixed centers 4,135, and
the [ranking program](word_rank.cpp) freezes the [preview](analysis/C-preview.txt)
clock at 2,484. This fixes the first-percentile packet epoch as the
recording grows. The receiver uses a 136.88 s observation with two seconds
of pre-roll, 150 ms UTC uncertainty and 16,000-sample blocks. Never pad or
join segments to extend it.

With the Linux development build configured and current, run from the
repository root. The two small programs only read files.

```bash
field="$PWD/_ref/satellites/SO-131/20261229-1652/field"
out="$PWD/local-evidence/so131-field-replay"
mkdir -p "$out"
(
  cd build/dev
  libs=$(ninja -t commands test_satellite_transfer | tail -1 | sed -E 's/^.* -o test_satellite_transfer +//;s/ +&&.*$//')
  for tool in replay word_rank; do
    c++ -std=c++20 -O3 -march=native -pipe -I../../include -I../../src -I../../tests "$field/$tool.cpp" -o "$out/$tool" $libs -l:libasound.so.2 -l:libfftw3f.so.3 -pthread
  done
)
cd "$field"
sha256sum -c SHA256SUMS
"$out/word_rank" > "$out/words.tsv"
diff -u analysis/C-word-rank.tsv "$out/words.tsv"
"$out/replay"
"$out/replay" -1290
"$out/replay" -1460
"$out/replay" -1700
```

The four replay commands each returned 1 for a missed field decode.
A setup exception returns 2. The word rankings and control results are
the comparison of interest. Minor numerical differences can arise across builds.
