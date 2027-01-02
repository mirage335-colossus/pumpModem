# SO-131 received tone evidence

The Arkansas recording strongly supports the scheduled pattern. **The primary alignment check failed**, even there. The first 96 positions gave similar frequencies but different delays. A second test at the historical timing ranked the correct payload first among 1,024 words on both the opening portion and the held-out end. This study uses the known opening and message. Only a separate receiver replay can establish blind recovery and physical completion.

![Arkansas tone SNR by scheduled position with a separate final 32-position interval](snr.svg)

## What was measured

The station trigger at Unix 1798862948.353823 resolved to 04:09:08.352 UTC, ordinal 878351049 on 2 January 2027. [The native reference](reference.cpp) calls the GUI's public `pass_receive_plans`, selects its 20.48 s calendar, uses scheduled 101101, FEC 0 and public amateur text `ab3pi` (1004). The RF key is 145923350 Hz, with a 1650 Hz audio center. There are four copies, ten looks and 128 placements of 160 ms each. [The table](tones.tsv) separates the intended 16-position grid from the central-half mean of the precompensated native IQ command. The latter is a reconstruction, not an RF measurement.

[AMSAT-EA's description, pages 1–2](https://www.amsat-ea.org/app/download/14192756/AMSAT%2BEA%2B-%2BTransmissions%2Boverview%2Bfor%2BUNNE-1B.pdf) distinguishes the level-triggered FM/FSK Mode 1 relay from regenerated Mode 2 data. The experiment relies on non-regenerative operation with a compatible response. The downlink can distort and sweep sustained commands. These data provide no independent telemetry confirmation of the active mode.

The [native estimator](measure.cpp) reads each original 48 kHz ADPCM capture up to its receipt cutoff. It takes the first percentile of packet arrival minus decoded duration from seconds 4 to 50, subtracting 170 ms for streaming delay. It excludes saturated windows and packets delayed over 800 ms. Site predictions give 436.888 MHz with geometric Doppler. The 436.876 MHz USB dial leaves the tone at the predicted audio center plus a multiple of 62.5 Hz and a residual offset.

Each 80 ms Hann spectrum has 12.5 Hz bins, 18.75 Hz equivalent noise bandwidth and a 20 ms step. A 62.5 Hz aperture pools five bins. The wider 187.5 Hz comparison pools fifteen. Equal noise apertures at ±300 and ±600 Hz estimate background. Wrong-tone controls shift to the opposite half of the grid by 500 Hz. Scores are natural logs of the 62.5 Hz signal-plus-noise to noise ratio clipped to 0.05–25 before taking logs. Power summaries pool signed excess in linear units, including negative values. A nonpositive excess has no finite dB value. Overlapping measurements are correlated.

## Two distinct tests

1. **Primary alignment.** Search ±3000 Hz by 12.5 Hz and ±320 ms by 20 ms. Fit the even and odd indices of the first 96 tones separately using hold midpoints, require ≥32 valid observations each, opposite-parity scores above 0.2, and agreement within 37.5 Hz and 60 ms. [Arkansas](AR-fit.txt) gave −1312.5 and −1287.5 Hz, cross-scores 1.451 and 1.265, but −180 and −40 ms delays. The 140 ms discrepancy fails. Opposite-parity scoring gave +7.19 dB overall and +1.38 dB in windows after 04:09:24.112 UTC, both unqualified. [West Virginia](WV-fit.txt), [Florida](FL-fit.txt) and all six time controls failed too. The `*-series.tsv` files retain these failed diagnostics.
2. **Historical timing, supplemental.** After seeing the timing disagreement, use the [29 December alignment](../../20261229-1652/field/README.md) of −125 ms. Score three spectra per hold at its shifted midpoint and ±20 ms. Use all complete frequency trials within ±3 kHz for every possible payload, with a common offset per word. Each candidate selects its offset on positions 0–95 and keeps it fixed for positions 96–127. The two portions have disjoint physical input windows. A separate all-position ranking fits all 128. This test was chosen after the primary result and is descriptive. Its numeric ranks have no calibrated false-alarm threshold.

| Arkansas selection | Rank of 1004 | Mean log ratio | Best alternative |
|---|---:|---:|---:|
| All positions | 1 | 1.290 | 0.287 |
| First 96 | 1 | 1.461 | 0.325 |
| Last 32, offset frozen | 1 | 0.775 | 0.557 |

The [35 s early control](AR-before-fit.txt) also ranked 1004 first on the full interval, at only 0.120 versus 0.111. Its separate ranks were 42 and 16. This control had 410 usable offsets versus 481 during DATA. The [35 s late control](AR-after-fit.txt) ranked 679 overall, West Virginia 191 and Florida 420. A rank alone is insufficient evidence.

## Signal and noise

[Per-tone powers](AR-tones.tsv) use the first-96 frequency fit of −1312.5 Hz throughout. Arkansas quarter-word SNR in 62.5 Hz was +9.68, +19.81, +19.24 and +3.81 dB. The [whole-word estimate](summary.tsv) was +14.28 dB. Using each individual noise flank instead of their mean spans +12.24 to +15.95 dB. The corresponding final-quarter range is +1.23 to +5.61 dB. These ranges describe sensitivity to background choice. They do not provide statistical confidence limits. The 187.5 Hz comparison gave +13.38 dB overall and +4.43 dB in the last quarter. Mixing distinct bandwidths into one link margin would hide this dependence on the aperture.

### Exact paired GUI inputs

| Materialized input | 62.5 Hz clean → stressed | Change | Last 32 clean → stressed | 187.5 Hz clean → stressed |
|---|---:|---:|---:|---:|
| [Raw Arkansas](AR-paired.txt) | +14.28 → +11.35 dB | −2.93 dB | +3.81 → +2.35 dB | +13.38 → +10.33 dB |
| [Tracked IF, added −1100 Hz](AR-tracked-paired.txt) | +14.31 → +11.83 dB | −2.48 dB | +3.73 → +2.14 dB | +13.38 → +10.93 dB |

[The paired check](paired.cpp) verifies 8,879,999 source samples against the radio file from frame 4,890,284, the contiguous frame maps, equal metadata within each pair and every noisy sample with seed 44909, requested RMS 0.32 and gain 0.25 on the sum. Measured additive RMS was 0.319913. Peaks after gain were 0.5443 raw and 0.5522 tracked. The tracked baseline is identified by its recorded builder digest. At each FFT midpoint the tracked coordinate adds the displacement and the tracked minus raw `applied_audio_center_hz`. Pooled bin energies are interpolated for fractional positions. The estimated total shift is approximately −2412.5 Hz. Varying the assumed fit by ±12.5 Hz moved tracked stressed SNR to +11.70 through +12.00 dB overall and +0.84 through +3.49 dB in the final quarter. These comparisons measure the supplied fixtures. They do not calibrate a physical UHF receiver, radiated power or receiver sensitivity threshold.

## Reproduce

From the repository root, set `study` to the parent of this directory. Use matching development libraries and FFTW single precision. First regenerate the raw and tracked GUI fixtures and their noise pairs as described by the study. Set `SO131_TRIALS` to their parent directory. In the original unarchived workspace the web root is the study directory itself.

```sh
export SO131_OUT="$PWD/local-evidence/so131-20270102/regenerated"
export SO131_WEB="$study/web" SO131_GEOMETRY="$study/geometry"
a="$study/analysis"
bash "$a/build-reference.sh"
bash "$a/run.sh"
python3 "$a/plot.py" "$SO131_OUT"
bash "$a/paired.sh"
```

The two preflight compilation issues were an optional audio-center value that needed unwrapping and a name collision with `std::ratio`. A later paired-map refactor initially omitted a local string declaration. These were setup failures before measurements. All study tables and paired reports reproduced byte for byte with a separate local build. Scratch executables and the regenerated alphabet under `work/` are unnecessary for the archive.
