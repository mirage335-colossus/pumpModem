# Replaying the AO-73 field measurements

Run `sha256sum -c SHA256SUMS` in this directory before replay. See the
[pass record](README.md) for radio settings, geometry and limitations. No
radio, network access, personal key or current predictions are needed.

## Reconstructing the receiver input

The [prefix table](analysis/prefixes.tsv) fixes the inputs used while
recording was still underway. **Truncate both the byte stream and packet
timeline to the indicated counts before estimating UTC.** The complete
file can yield a different time estimate. Each row starts from byte zero.
Never join the two NY files or add silence. The [quality log](analysis/stream-quality.txt)
records stream lengths, estimated packet timing and the extracted durations.

1. Use the [field ADPCM reader and FIR coefficients](../../../../../tests/matrix_rs44_replay.cpp)
   as references. Do not use that tool's RS-44 profile, orbit layout or
   missing-lead handling. Fort Worth `.s16` is mono signed little-endian PCM.
   For `.adpcm`, each 1,009-byte block starts with SYNC, index byte 4 and
   signed little-endian predictor bytes 6–7. Decode up to 1,001 data bytes,
   low nibble first. Keep the previous step across headers, initially zero.
   Both formats produce 12,000 samples/s.
2. In `captures/<stream>.tsv`, each row is packet arrival Unix ms, cumulative
   bytes and requested dial Hz. For byte count b the decoded count is b/2
   for PCM or `2 × (1001 × floor(b/1009) + max(0, b mod 1009 − 8))` for
   ADPCM. Sort arrival seconds minus decoded count/12000. Take zero-based
   index floor(rows/100) and subtract 0.100 s for FW or 0.170 s otherwise
   to get t0. Use the separate `-dial.tsv` rows for tuning. They give
   command Unix ms, requested dial Hz and cumulative bytes. Use the last
   dial effective by each sample time, assuming 115 ms command latency.
   Use the first dial until then. Dial commands after a dropout are not
   evidence of reception.
3. Set lo = round((cut_unix_s − t0) × 12000). Use count = min(requested_s
   × 12000, decoded length − lo − 128). Mix samples from lo−64 through
   lo+count+63. Interpolate column two of the site's [track](orbits/)
   linearly at t0 + sample_index/12000. Starting at zero phase, multiply
   the sample divided by 16384 by exp(i × phase), then advance phase by
   `2π × (dial − track − center_correction_hz) / 12000`. Keep phase
   continuous across commands.
4. Low-pass and resample to 8 kHz complex with the 96-tap two-phase
   Blackman-windowed sinc at 1,925 Hz from the linked test. Output j uses
   phase j mod 2 and source indices lo + floor(3j/2) + k for k = −47…48.
   Keep floor(2 × count/3) samples. Normalize the entire excerpt to unit
   complex RMS. For an additional mix m Hz, multiply sample j by
   `exp(−i × 2π × m × j / 8000)` after normalization.
5. Use the [native pass plans](../../../../../src/gui/matrix/satellite_link.cpp)
   for NORAD 39444, nominal carrier 435142000 Hz, fill_pass enabled.
   Select the 3.072 s profile with FEC channel 0 and the Public Amateur key.
   Use the plan's search settings with CPU, two workers, keep_detector off,
   satellite_carrier_tracking on, track_helper off, default ClockSync and
   five quiet slots. Set the [receiver](../../../../../include/datapump/matrix/receiver.hpp)
   capture UTC to **cut_unix_s plus the time correction**. Leave the
   orbital mixing timestamps unchanged. Push consecutive blocks of 16,000
   complex samples and the final remainder. Accept words only from DATA,
   and render text only at COMPLETE. Stop at recorded EOF.

## Native checks

All offsets below are positive downlink corrections. They are pass-specific
replay inputs. A duration limit is an upper bound, never permission to
synthesize the end of a message.

| Prefix row | Center Hz | Additional mix Hz | Time ms | Reference |
|---|---:|---:|---:|---|
| test-NY | 1930 override | 0 | +80 | [Word only](analysis/loud.decode) |
| actual-NY | 2447 | 0 | +80 | [Complete](analysis/actual-NY.decode) |
| actual-NY | 1930 override | 0 | +80 | [Miss, matched duration](analysis/matched-stale.decode) |
| actual-NY | 2447 | 0 | 0 | [Miss, matched duration](analysis/matched-time.decode) |
| replay-NY | 1930 | 0 | +80 | [Miss, longer recording](analysis/replay-NY.decode) |
| blind1 | 2400 | −600 | +80 | [Word only](analysis/timed1--600.decode) |
| blind2 | 2400 | 0 | +80 | [Complete](analysis/timed2-0.decode) |
| actual-NM | 2831 | 0 | +144 | [Miss](analysis/actual-NM.decode) |
| actual-FW | 2600 | 0 | +16 | [Miss](analysis/actual-FW.decode) |

The successful actual-NY input uses exactly **1,222 packet rows and
465,271 bytes** of NYssb-02. Its 29.94125 s excerpt includes every quiet
slot. Both matched controls use that same prefix. The
[timing experiments](analysis/timing.tsv) include all tested post-mix
centers for the NY timing comparison and the NM time sweep. The label
`blind` identifies a grid run with known UTC and waveform. The operator
knew the sent text. No statistical false-positive rate follows from this
single pass. The score cutoff and five-slot requirement were unchanged.

## Wider acquisition and interpretation

The [ranking table](analysis/ranking.tsv) preserves all 1,024 candidates for
each site and opening before native validation. Use the `test-*` and
`verify-*` prefix rows with the listed center corrections and no clock
shift. An apparent −80 ms start in this table corresponds to **adding**
80 ms to the capture UTC. Frequency is relative to the row's correction.
The [first](analysis/test-positions.tsv) and [second](analysis/verify-positions.tsv)
public schedule tables preserve the waveform hypotheses even if the
dictionary or nominal channel changes. Each headerless row contains word
number followed by 96 position indices. For one word use
`tone offset = (position − 16) × 62.5 Hz`. These are nominal positions,
not a recording of RF phase or the adaptive transition trajectory.

* Take 256-sample frames every 128 samples, weight by 0.7 − 0.3 cos(2πj/256)
  and zero-pad to a 512-point FFT. For bins −118…118 take
  min(5, log(1 + power/max(frame median power, 1e−7))). Standardize each
  bin independently in consecutive groups of 96 frames using population
  variance floored at 0.12, clipping the result to [−2.8, 4].
* Round (opening − cut) × 8000/128 to the nearest frame. Search shifts
  −32…32 frames and frequency bins −113…113, zero slope. For interval i
  take frame shifted_start + 2i. Read the 32 levels at trial bin plus
  4 × (position − 16), using zero outside the retained spectrum. Subtract
  their mean. Sum the indicated centered levels for each word and divide by
  the square root of the sum of per-interval population variances. Retain
  each word's maximum and its alignment. This diagnostic score is distinct
  from the receiver cutoff. The near tie in NM illustrates the distinction.
* [Morse checks](analysis/cw.txt) use the blind1, blind2 and verify excerpts.
  Start times in those excerpts were 5.280, 4.944, 5.008 (FW), 4.880 (NM)
  and 4.944 (WV) seconds. Beginning 3.272 s after each start, take 55
  windows spaced 1/15 s apart, 512 samples each, with the same cosine
  weighting scaled to 512 and an 8,192-point FFT. Use bins −1580…1580,
  sum log(1 + power/median) across windows and add the row's center
  correction to the peak. The table also lists peaks above the local
  median by more than 15 dB. Zero such intervals gives no useful CW
  confirmation, even though a numerical maximum always exists.

## Local IF controls

The 12 kHz figure is the **IF center**. Noise extended well beyond the
usual SSB audio band. This is not a calibrated measurement of usable
filter width. The [FT search record](analysis/if-search.txt) covers both
spectral orientations of overlapping 3,900 Hz bands starting at 4,400,
7,700, 11,000, 14,300 and 17,600 Hz. Translate each band center to zero,
low-pass at 1,890 Hz with an 801-tap Blackman-windowed sinc, then project
to real 8 kHz audio centered on 1,950 Hz for the native FT browser. Runs
named lateN or deepN start N seconds into late.pcm, except deep135 starts
at zero and lasts 135 seconds. Deep runs add historical search on the two
positive-orientation bands starting at 7,700 and 11,000 Hz. Each run has
its own decoder history. **No live FT4 or FT8 decoded.** The synthetic
control mixed FT4 into a separate copy of the first 22 s of early.pcm at
1 and 10 s, with first tones 9,345 and 15,785 Hz in opposite senses.
Both decoded. The originals contain no injected control.

The [beacon measurements](analysis/beacon.txt) show a moving candidate
near −300 Hz relative to the predicted 145.935 MHz beacon. For each
quarter-second FFT, retain ±320 bins around the 12 kHz IF center, translate
to zero, inverse-transform at 12 ksample/s, square the complex samples and
apply a Hann window. Sum four power spectra per second. Divide each bin
by the mean of neighbors 10…80 bins away on either side. Squaring doubles
frequency, so one bin represents 2 Hz of RF displacement. Interpolate
these ratios along straight tracks, cap each contribution at eight and
average the first 47 seconds. A search of ±500 Hz and ±3 Hz/s in 1 Hz
and 0.05 Hz/s increments gave −300 Hz at midpoint, +0.90 Hz/s, ratio 3.41.
The same search on early and late controls peaked at 1.35 and 1.31.

Fitting the first 23 and last 24 seconds independently over ±450 Hz and
±3 Hz/s with 0.5 Hz and 0.025 Hz/s steps gave midpoint −299 Hz for both
and slopes +1.00 and +0.825 Hz/s. Cross-half ratios were 3.68 and 2.40.
The separate 1,200 Hz symbol-clock check was inconclusive. No telemetry
frame was decoded. A different narrow feature near 145.9647 MHz in the
rising recording stayed nearly fixed in ground RF as the dial moved.
Keep it as an interference control, without assigning it to AO-73.
