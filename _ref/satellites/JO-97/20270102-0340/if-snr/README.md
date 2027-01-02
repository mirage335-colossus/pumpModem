# SNR at the inputs to JO-97 replay

These are retrospective measurements. The reference pattern, alignments, residuals and SNR estimates enter only this analysis. Neither receiver nor noise generator sees them. A receiver decision requires the separate replay evidence.

## Pairing

The input to each trial is a 48 kHz mono float file. For a noisy trial [noise.sh](noise.sh) builds the [archived generator](../../../RS-44/20270102-0150/replay/noise.cpp), adds zero-mean white Gaussian samples with the specified RMS and seed 44909, then scales the **sum** by one gain to avoid clipping. It requires a new directory, compares both public metadata files byte for byte and reports peaks and hashes. [paired.sh](paired.sh) builds the [native measurement](../../../RS-44/20270102-0150/analysis/if-snr/paired.cpp) with [this adaptation](paired.patch). It independently regenerates every noisy float, checks its range and measures the realized noise and correlation. Gaussian sequences can vary between C++ libraries.

Each 250 ms window is joined by its exact original `raw_window_first_frame` from the [tone analysis](../analysis/). The center at frame +6000 selects the public dial block. Within that block `first_frame` counts from the beginning of the web recording and `sample_offset` (zero-based column 8) indexes the excerpt. This eliminates any need to assume a constant difference between the two packet-clock estimates. There is no extra filter-delay adjustment.

Use the intersection of the two valid frozen apertures. For each tone subtract the adaptive residual from `expected_audio_hz` and restore the early fitted offset trained on the opposite parity. For a tracked projection add the known test displacement plus tracked minus original `applied_audio_center_hz` at that sample. The displacement was applied to the signal **before** filtering. The added noise enters **after** filtering. All paired inputs use identical timing and tuning. The raw target and flank powers are recomputed from the actual GUI excerpt and compared with both sums from the independent web series. A discrepancy reaching 0.001 dB flags a likely input or frame mismatch. This is a bookkeeping guard, independent of any modem acceptance criterion.

A supplemental `adaptive_diagnostic` follows the source study’s accepted minute-scale knots for the opposite tone parity. It uses only the intersection of both frozen masks and the adaptive validity mask and applies the same fitted coordinates to baseline and stressed files. Neither file gets a new fit. Knot selection depends on both parities and neighboring minutes, so this diagnostic can reflect selection bias. It has no independent late-time validation. It is shown separately because even the first Fort Worth fit indicated motion from −1956 toward −1932 Hz, more than the width of the narrowest aperture.

## Interpretation

FFTW uses a single-precision real transform over 12,000 Hann-weighted samples with a 6 Hz equivalent noise bandwidth per bin and 4 Hz bin spacing. Interpolated power sums give a 20 Hz aperture with eight equal-width flanks at ±64, ±88, ±112 and ±136 Hz and a 48 Hz aperture with four flanks at ±96 and ±192 Hz. For each aperture sum signed target-minus-mean-flank power over eligible windows, divide by the sum of mean-flank powers, then take 10 log₁₀. Nonpositive excess has no dB value. The late subset uses the source study’s untouched interval. Overlapping windows and repeated trials on the same recording are correlated.

`noise_rms_equal_flanks` is the amplitude of ideal 48 kHz broadband white noise that would contribute as much power in the aperture as the measured average flanks, assuming a uniform one-sided density to 24 kHz. The actual penalty comes from remeasuring both files. Bandwidth conversion assumes that same density and can be biased by interference or the shape of a filter. The 20 Hz and 48 Hz apertures contain different fractions of a drifting or broadened tone. These estimates cannot establish calibrated flux, pointwise carrier power, end-to-end link margin, hardware IF response at 145 MHz, or an absolute detection threshold.

The offline helpers ran on Debian with GCC and libstdc++ 14.2.0-19 and FFTW 3.3.10-2+b1. They use float samples, Gaussian draws and FFT power bins, double precision for interpolated frequency coordinates and pooled statistics, and integral sample counters. This is an offline evidence check and gives no receiver throughput result. From the repository root verify the two archived source inputs with `sha256sum -c "$D/if-snr/inputs-from-repository.sha256"`, where `D` names the JO-97 study. Compiled tools go to `local-evidence/jo97-20270102/if-snr/work` unless `JO97_IF_WORK` is set.

A short pre-pass software check used injected tones on broadband noise with a +4500 Hz tracking displacement and a 2,879,999-frame excerpt starting partway through its source. Independently recomputed 20 Hz raw and tracked estimates were 15.43 and 15.42 dB. Scoring the wrong displacement sign gave −23.44 dB. With added RMS 0.12 and gain 0.25 the measured 20 Hz penalty was 6.52 dB. On this static dial the raw and tracked metadata happened to match. Substituting the raw file initially escaped metadata-only checks. Reconstructing every added sample caught that substitution and a wrong RMS. A separate pre-pass Fort Worth measurement failed alignment and was refused as a source for the paired estimate.

## Reproducing the measurements

First recreate the [public replay fixtures](../replay/) using the study’s packet limits and the [tone analysis](../analysis/). These examples start in the repository root. Set `A` to the regenerated analysis directory if the materialized series are elsewhere. Results are printed to standard output, including input hashes.

```sh
D=_ref/satellites/JO-97/20270102-0340
A=$D/analysis
M=$D/if-snr
T=local-evidence/jo97-20270102/trials
sha256sum -c "$M/inputs-from-repository.sha256"
for site in VA FW; do
  bash "$M/paired.sh" "$T/$site-raw" "$T/$site-raw" "$A/$site" 0
done
for shift in 0 -650 4350 -1620 5350; do
  bash "$M/paired.sh" "$T/VA-$shift" "$T/VA-raw" "$A/VA" "$shift"
done
for n in 10 20; do
  bash "$M/noise.sh" "$T/VA-raw" "$T/VA-raw-n$n" ".$n" .25
  bash "$M/paired.sh" "$T/VA-raw" "$T/VA-raw" "$A/VA" 0 "$T/VA-raw-n$n" ".$n" .25
done
```

The Virginia prechecks used shorter files containing the same DATA. Their 1798862188 exclusive packet cutoff and 1798862179 excerpt end produced a 1798861500.4915833 sample-zero estimate, compared with 1798861500.4930832 for the full fixture. The common excerpt start at Unix time 1798861840 therefore gave first frames 16,296,404 and 16,296,333 respectively. Both refer to the **same original frames** in the analysis. The two file starts differ by 71 samples, so an identically seeded noise realization injected from the file start would not be matched at the signal. The [early raw](results/VA-early-raw.txt), [zero](results/VA-early-0.txt), [negative](results/VA-early--1620.txt) and [positive](results/VA-early-5350.txt) measurements used the same commands with those abbreviated inputs. The following comparisons use the full files.

## Results for the full inputs

All entries in the last five columns are dB. Each IF label gives the **added** displacement. The original Virginia residual of about −1868 Hz remains in the audio. SNR uses 1,583 eligible windows in Virginia and 1,486 in Fort Worth, with all 192 tones represented at each site. The late subsets contain 989 and 929 windows. An em dash means mean target power did not exceed the flanks.

| Input | Frozen 20 Hz | Frozen 48 Hz | Late 20 Hz | Late 48 Hz | Minute fit 20 Hz |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Virginia web audio](results/VA-raw.txt) | 5.126 | 5.134 | 6.673 | 6.777 | 7.857 |
| [Virginia with RMS 0.10](results/VA-raw-n10.txt) | 4.518 | 4.520 | 6.074 | 6.182 | 7.256 |
| [Virginia with RMS 0.20](results/VA-raw-n20.txt) | 3.105 | 3.098 | 4.660 | 4.771 | 5.841 |
| [Virginia IF at 0 Hz](results/VA-0.txt) | 5.152 | 5.181 | 6.694 | 6.818 | 7.911 |
| [Virginia IF at −650 Hz](results/VA--650.txt) | 5.196 | 5.189 | 6.747 | 6.832 | 7.904 |
| [Virginia IF at +4350 Hz](results/VA-4350.txt) | 5.196 | 5.209 | 6.744 | 6.846 | 7.933 |
| [Virginia IF at −1620 Hz](results/VA--1620.txt) | 5.129 | 5.095 | 6.680 | 6.743 | 7.798 |
| [Virginia IF at +5350 Hz](results/VA-5350.txt) | 5.203 | 5.230 | 6.748 | 6.864 | 7.963 |
| [Fort Worth web audio](results/FW-raw.txt) | −1.120 | −0.512 | — | −2.145 | 5.805 |

The RMS 0.20 trial lost **2.021 dB** in 20 Hz and **2.036 dB** in 48 Hz. The late subset lost 2.012 and 2.006 dB. The milder RMS 0.10 trial lost 0.608 and 0.614 dB over the whole word. Both used a common gain of 0.25 and the same pseudo-random sequence. All 27,263,999 samples per file matched regeneration. The peaks were 0.433 and 0.322 respectively. These observations measure two degradations of one pass.

Across all five Virginia IF projections the differences from raw SNR were under 0.097 dB in both frozen apertures, despite the different signal levels. All five used identical public manifests and dial maps. A failed acquisition on these inputs requires explanation beyond a gross loss of tone power. Time dependence, interfering signals outside these apertures, phase behavior and the receiver’s selected acquisition hypotheses can still matter. The known-pattern measurement cannot choose among those causes.

In Fort Worth, the minute estimate is 6.925 dB higher than the fixed 20 Hz estimate. Increasing residual frequency during the word carries energy out of a frozen aperture. This limits the interpretation of a low frozen reading as actual fading.
