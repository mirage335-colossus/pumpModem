# Independent ISS FM tone measurement

This is a known-pattern check on the web recordings. It cannot establish a receiver decision, physical quiet completion, FM service availability or calibrated signal strength. All timing and frequency fits stay here. The separate replay uses the original public calendar and predicted motion.

## Source and placement

[The reference generator](reference.cpp) calls the GUI's `pass_receive_plans` for NORAD 25544. The 20.48 s calendar uses the public amateur key, FEC 0 and `ab3pi` (one ten-bit word, 1004). It has 20 copies, two looks, maximum interleaving depth five and 640 placements held 32 ms each. The other automatic calendar lasts 5.12 s. The first legal UTC opening nearest the station trigger determines the word and tone order. The nominal RF key is 145988350 Hz, computed as 145990000 minus 1650.

The upper-sideband reference is 1650 − 750 = 900 Hz above the predicted FM carrier. With the 16-position grid at 62.5 Hz spacing the wanted tones run from +400 through +1337.5 Hz relative to that carrier. Each station's orbit column three already includes +900 Hz. Subtract the recording's own USB dial and add the scheduled offsets, −500 through +437.5 Hz. The 67 Hz radio access signal is separate. The [reference table](tones.tsv) records equal scoring weights and RMS per 1,536-sample block from the native FM-D exciter at nominal playback amplitude. Actual modulation and the repeater determine how much energy reaches the desired sideband.

## Primary test declared before the opening

* Keep whole packets received strictly before the specified cutoff. Read complete 1,009-byte ADPCM blocks. Take the first percentile of packet UTC minus cumulative decoded duration over seconds 4–50 after the first packet, then subtract 170 ms assumed stream delay. Reject saturated windows and windows intersecting packets delayed by over 800 ms. Each row retains its first 48 kHz frame index in the original recording.
* Use 1,344-sample (28 ms) Hann windows every 192 samples (4 ms). A 3,840-point zero-padded real FFT samples the spectrum at 12.5 Hz. The Hann equivalent noise bandwidth is about 53.57 Hz. The primary nine-bin aperture spans 112.5 Hz. A 15-bin check spans 187.5 Hz. Four equal apertures centered ±187.5 and ±312.5 Hz away estimate background. The wider flanks overlap and can include part of the FM carrier. Local interference and other sidebands can bias both estimates.
* Score the closest frame to each hold midpoint by the natural log of the signal-plus-noise to background ratio, clipping ratios to [0.05, 25]. Search ±2,500 Hz by 12.5 Hz and ±320 ms by 4 ms. Fit the first 480 positions separately by parity with at least 160 valid observations per parity. Require agreement within 37.5 Hz and 8 ms, and both opposite-parity mean log scores above 0.2.
* Freeze the opposite parity's fit for each observation. The strict late interval starts after opening +15.708 s, allowing the full timing search and FFT support. A second control uses the other half of the 16-position grid, displaced by 500 Hz. Repeat the analysis with the same schedule shifted 35 s earlier and 35 s later. The [estimator](measure.cpp) reports unqualified candidate scores even on failed fits. These are retained to show the failure.

## Supplemental ranking and power

For each of 1,024 public words at this opening, apply the [earlier −125 ms web timing assumption](../../../SO-131/20270102-0404/analysis/README.md). At that fixed lag, maximize the same score independently over one common frequency offset for each candidate. The whole-word and first-480 rankings fit their respective intervals. The final 160 positions use the first-480 frequency for that candidate unchanged. The two portions have disjoint physical FFT windows. These rankings measure agreement with an assumed schedule. They always return a winner and have no calibrated detection threshold.

The [summary table](summary.tsv) includes both primary and historical estimates and the controls. `series` refers to the opposite-parity primary fit. `historical` refers to the fixed lag and each candidate's first-480 offset. Signal and noise powers pool in linear units including negative excess. A nonpositive excess has no finite logarithmic SNR. The low and high values recompute the ratio with each individual flank. They measure sensitivity to background choice, not a confidence interval. The [figure](contrast.svg) shows signal-plus-noise contrast so that noise-only intervals remain visible. It uses primary fits only where accepted and labels fallback historical traces as unqualified.

The [instrument check](calibrate.cpp) synthesizes a prescribed direct upper sideband at +7 dB in 112.5 Hz on white noise, shifted +325 Hz with −125 ms timing. This is a test of the meter only. It does not simulate an FM transponder or a decoder. The [preflight](calibration.txt) uses the actual public sequence.

## Reproduction

Run in the repository root with matching native development libraries, C++20, FFTW single precision and Python 3. Set `study` to the folder containing `analysis`, `geometry` and `web`. In the original working directory the regional web folders were directly under the study root.

```sh
export ISS_OUT="$PWD/local-evidence/iss-20270102/regenerated"
export ISS_WEB="$study/web" ISS_GEOMETRY="$study/geometry"
a="$study/analysis"
bash "$a/build.sh"
bash "$a/run.sh" reference "$(sed -n '1s/^# observed=\([^ ]*\) .*/\1/p' "$a/tones.tsv")"
bash "$a/calibrate.sh"
bash "$a/run.sh" data
bash "$a/run.sh" controls
python3 "$a/summarize.py" "$ISS_OUT"
python3 "$a/plot.py" "$ISS_OUT"
```

[Source list](sites.tsv). The DATA and earlier windows use receipt times strictly before the integer opening second plus 25 s. The later window uses plus 60 s. All fit reports identify the observed dial, cutoff, decoded prefix size and sample origin. Exclude the reproducible `work/` scratch directory from the archive.

Use `python3 "$a/check.py" "$ISS_OUT"` to check all nine sets of ranks, frame times, fit flags and disjoint historical training and test windows. To check the early raw input, first regenerate the North Texas raw replay from the same recording with UTC limits 1798864300 and 1798864390 and exclusive receipt cutoff 1798864400. Set `ISS_EARLY` to that fixture's directory and run `bash "$a/verify_raw.sh"`. [The native audit](verify_raw.cpp) compares each sample and every exported measurement window without reading receiver results.
