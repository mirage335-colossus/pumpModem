# SO-131 · Residual chirp in the NG5P recording

**The completed trial C shows evidence of some residual chirp.** The clearest
example of downward motion is tone 87, 13.92–14.08 s after the aligned opening.
The linear fit drops 32 Hz over its central 96 ms, about half the 62.5 Hz
spacing. The local spectral peak moves down about 24 Hz over the same interval.
The second half fades, so take the direction more seriously than the precise
size. The signal path and source of the motion are unresolved.

[Original recording and station evidence](../README.md) ·
[Listen to C](../captures/NG5P-C-return.wav) ·
[Listen to the A prefix](../captures/NG5P-A-prefix.wav) ·
[Analysis checksums](SHA256SUMS)

![Raw USB, corrected FSK section, late sweep and earlier prefix](waterfall.png)

Time is in seconds, increasing to the right. Gray vertical guides in the
enlargements are the scheduled 160 ms boundaries. Salmon dashes are modeled
SDR retunes. Gold dots on the final section give the expected frequencies
from the sent sequence, receiver dial, predicted downlink and common offset.
The DATA and CW bars show the schedule. Neither bar certifies reception.

**The much larger arc near 19 s does not follow the tone sequence.** At
18.832 and 19.408 s the strongest USB peaks are 2,346 and 1,273 Hz, while
the expected tones are 619 and 612 Hz. In between, the scheduled tones step
up and then down. Across holds 114–121, all 26 full-band peaks at least
13 dB above the median were 442–1,726 Hz above the prediction. The arc
begins before the 19.711 s modeled retune. Its origin is unknown. Counting
this arc as a series of increasingly distorted FSK tones would require
additional evidence.

![Three measured spectra and signed sweep of all selected C tones](tones.png)

## What is measurable

* [Linear fits](fits.tsv) covered 123 of 128 C tones after excluding retunes.
  Sixteen met the exploratory score threshold, all between indices 69 and
  102 inclusive. Their median absolute fitted motion was 8 Hz over 96 ms,
  15 of 16 moved at most 16 Hz and none moved a full spacing. With the
  threshold raised from 15 to 16 dB, 12 remain, median 8 Hz and maximum
  16 Hz. Tone 87 just passes the first threshold at 15.014 dB.
  The fit advantage for 87 was 3.04 dB over the best constant frequency
  in the same window. That gain measures coherent energy in this fit.
  It cannot quantify receiver sensitivity loss or a change in radiated power.
* [Local peaks](trace.tsv) provide a second measurement from the same samples.
  For tone 87 the residual peak moves from +28.6 to +4.6 Hz at 32 and
  128 ms. The peak close to the expected tone is only 7.75 dB over median
  at 128 ms, when a different frequency wins across the whole passband.
  [Timing checks](checks.tsv) give −36 to −24 Hz as the analysis window
  shifts by ±16 or ±32 ms, and −40 to −32 Hz with 8, 14, 28 or 34 ms removed
  from each end. Several variants drop below threshold.
* Offsetting the same C schedule by −60, −30, +30, +60, +90 and +120 s
  selects 13 of 745 eligible comparisons, eight at +30 s. None of the
  13 gained 3 dB over flat. These backgrounds contain other signals.
  Selection and timing choices were exploratory. The tests are correlated
  and provide no formal false-alarm probability.
* [Injection checks](injections.tsv) use 128 distinct 160 ms backgrounds
  starting 60 s after C, reused across three synthetic sweeps at tone 87's
  fitted frequency and amplitude. For flat injection, the middle 95% of
  fitted sweeps spanned −12 to +8 Hz and the 95th percentile gain was
  0.35 dB. For −32 Hz input the median was −32 Hz with a −44 to −20 Hz
  middle range. For +80 Hz the corresponding numbers were +80 and +64 to
  +92 Hz. These describe constant-amplitude controls only. Small fitted
  slopes can occur from noise. The controls omit actual fading, neighboring
  FSK transitions, and selection of the most conspicuous fit.
* A is a different, interrupted transmission. The first 16 scheduled holds
  were examined separately. Of 13 outside the fit guard, 11 met the
  threshold. Holds 5–11 all measured 0–8 Hz in absolute value. The initial
  part of A has competing traces and a changing center. Its strong section
  cannot supply the missing end of C.

The [previous nine-window test](../../../../../satellite/Astra-6.3/measurements/so131-matrix-20261229/README.md#did-the-tones-hold-their-frequency)
retained **zero C tones** with the current pass's time alignment and
center. [All peak bins](peaks.tsv) are included. Nine A tones passed, but
the strongest peak sometimes alternated between the real USB tone and its
negative-frequency image. Large jumps in that table can be image switches.
The earlier 82.03 Hz uncompensated median and this pass's 8 Hz fit median
use different screens and conditions. They do not measure a controlled
improvement factor.

There is no reliable measurement of progressive worsening across C. The
previously reported 39 Hz change in the best common offset between the two
late quarters spans many holds. It is distinct from motion within one hold.
The ordinary receiver did not decode C. These data do not establish an
exact inverse, a full-burst distortion rate, or a sensitivity threshold.

## How to reproduce

Run from the repository root on Linux with C++20, single-precision FFTW 3,
Python 3, Pycairo and Noto Sans. All audio processing is offline in C++.
The plotting script renders tables and intensity rasters. The temporary
directory may be removed after comparison.

```sh
field="$PWD/_ref/satellites/SO-131/20261229-1652/field"
work="$PWD/local-evidence/so131-waterfall"
mkdir -p "$work"
(cd "$field" && sha256sum --quiet -c SHA256SUMS)
(cd "$field/waterfall" && sha256sum --quiet -c SHA256SUMS)
c++ -O3 -std=c++20 -Itests "$field/waterfall/analyze.cpp" -o "$work/analyze" -l:libfftw3f.so.3
(cd "$field" && "$work/analyze" "$work")
python3 "$field/waterfall/plot.py" "$work"
for name in fits peaks trace checks injections; do
    cmp "$work/$name.tsv" "$field/waterfall/$name.tsv" || exit 1
done
```

Different FFT implementations may differ at rounding boundaries. Rendering
depends on fonts and Cairo. Compare the numeric tables first.

* [Analyzer](analyze.cpp) uses the [field conversion](../../../../../../tests/matrix_field_capture.hpp),
  12 ksample/s ADPCM, AR-01 and AR-02 packet prefixes of 3,840 and 2,484
  rows, 170 ms buffering and 115 ms dial delay. Interpolate AR range rate
  at sample times and predict 436.888 MHz times (1 − range rate / c).
  Aligned time zero is 125 ms before each scheduled UTC opening on this
  packet clock. Tone numbering starts at zero. Expected USB frequency is
  prediction minus dial plus the common offset (−1,437.5 Hz C, −1,700 Hz A)
  and the scheduled target. The offset comes from the same pass. The
  [plots](plot.py) use no per-tone flattening. Only the close-ups subtract
  the constant target of each tone in addition to the moving center.
* Intensity uses a 6,144-point FFT of a Hann window, normalized to the
  median power of bins 47–2457 (about 92–4,799 Hz), clipped to 0–24 dB.
  The full panel uses 64 ms, both corrected spans use 48 ms and the
  ending and close-ups use 40 ms. Columns sample uniformly in plotted
  time. Zero padding and interpolation refine the display grid. The
  local trace uses 40 ms windows every 16 ms within each hold and searches
  ±120 Hz around the expected frequency as well as the full USB band.
* The older screen uses 8 ksample/s complex audio. At 16, 32, …, 144 ms
  within each hold, apply a 192-sample 0.7 − 0.3 cos(2πj/192) window and
  search bins −225…225 of a 1,024-point FFT. Require all nine peaks to
  exceed or equal 14 dB over the median and a midpoint at least 125 ms
  from retuning. No peak-motion cut is applied.
* The linear search excludes midpoints less than 205 ms from a modeled
  retune. Mix the raw samples against the expected frequency. Use 22–138 ms
  with 10 ms cosine edge tapers. Search sweeps −200…200 Hz in 4 Hz steps,
  defined as f(128 ms) − f(32 ms), over midpoint shifts of ±44 FFT bins
  (1.953125 Hz per bin). Reject candidates with predicted USB midpoint
  minus 0.55 times the absolute sweep below 90 Hz. Score in dB is ten
  times the base-10 logarithm of peak squared magnitude divided by the
  product of mean input power and sum of squared window weights. Select
  scores ≥15 dB without any stability cut. The fit score and waterfall
  contrast have different normalizations.
* Controls use cosine amplitude twice the fitted peak magnitude divided
  by the sum of taper weights. Scale each background to the original
  segment power less the fitted sinusoid's mean power. Vary carrier phase
  by 0.618034 cycles per trial, then repeat the search. Report ordered
  sweep indices 3, 64, 124 and gain index 121, counting from zero.
