# What was audible on this pass

![Time series of relative tone SNR at the two confirmed sites with station and receiver elevations](snr.svg)

The [192-tone reference](observed-tones.tsv) uses the actual opening observed at Cedar Park. This analysis knows the transmitted pattern. The [blind replay](../replay/README.md) has a different purpose and never reads it.

| Observation | Loveland, Colorado | NG5P, Arkansas |
|---|---:|---:|
| Residual after normal prediction and trim | −352 Hz | −992 Hz |
| Accepted minute-scale residuals | −360 to −336 Hz | −996 to −984 Hz |
| Full-word excess SNR in 20 Hz | 10.57 dB | 12.07 dB |
| Full-word excess SNR in 48 Hz | 7.98 dB | 11.28 dB |
| Equivalent 2.5 kHz SNR from the 20 Hz estimate | −10.40 dB | −8.90 dB |
| Late 20 Hz SNR with alignment frozen | 8.06 dB | 11.11 dB |
| Late mean log power ratio, expected / wrong pattern | 1.406 / −0.145 | 1.494 / −0.137 |

The two sites see different residuals. They include receiver frequency errors as well as any spacecraft and station terms. Relative received strength mixes both legs with terrain, antennas, spacecraft gain, SDR filtering, AGC, local interference and noise. The observations cannot assign an absolute path loss to either leg. The bandwidth conversion assumes locally flat noise and the same captured signal energy. The 48 Hz check shows why that is only an approximation, especially for drifting tones.

## Web receiver margins

The two successful web receivers both cleared the **6 dB planning reserve** on a comparison of whole-word energy. Loveland's noise trials suggest less usable decoding margin than this calculation implies.

| Receiver | Estimated whole-word C/N₀ | Margin above modeled requirement | Surplus after 6 dB reserve |
|---|---:|---:|---:|
| Loveland, Colorado | 23.58 dB-Hz | +9.92 dB | **+3.92 dB** |
| NG5P, Arkansas | 25.08 dB-Hz | +11.43 dB | **+5.43 dB** |

Use the [full-word 20 Hz rows](summary.tsv) with linear power pooled across valid windows. Add `10 log₁₀(20)` to the excess SNR in dB to estimate C/N₀ in dB-Hz. Subtract the [13.651 dB-Hz reference requirement](../../20270101-link-budget/README.md#what-the-operator-saw) for the same 491.52 s RS-44 word, including its 10 s fade allowance. Subtract 6 dB once more for surplus. The table uses unrounded inputs. The [scheduler](../../../20270101-matrix-admission/README.md#calculating-the-word-margin) also considers the distribution of energy across interleaved placements and possible launch times. The table compares the recorded word to the reference requirement without reconstructing those scheduling decisions.

NG5P had **1.50 dB** more estimated C/N₀ than Loveland in 20 Hz. There was no corresponding Arkansas noise sweep. New York and West Virginia yielded no DATA and failed the independent tone checks. The interrupted New Mexico recordings gave no reliable whole-word estimate. A miss alone cannot quantify the shortfall.

### How much additional noise could the receiver tolerate?

| Loveland input | Added noise RMS before gain | SNR decrease | Outcome |
|---|---:|---:|---|
| [Original USB](../replay/results/LV-raw-n260.log) | 0.26 | 2.95 dB estimated | Decoded |
| [Original USB](../replay/results/LV-raw-n520e.log) | 0.52 | 6.89 dB estimated | No DATA |
| [Original USB](../replay/results/LV-raw-n1000e.log) | 1.00 | 11.87 dB estimated | No DATA |
| [Tracked IF, +3000 Hz added](#sensitivity-of-the-desktop-replay) | 0.26 | 3.83 dB measured | GUI decoded |

For the original USB cases the expected decrease is `10 log₁₀(1 + σ² × 20 / (24000 × N))` dB. Here σ is the added white-noise RMS, 24,000 Hz is the one-sided bandwidth at 48 ksample/s and `N = 5.794590389 × 10⁻⁵` is the original mean 20 Hz flank power on the same PCM scale. The two stronger trials applied a common ×0.125 gain to signal and noise. The tracked IF trial has its own filtered baseline. Its measured decrease compares the shifted input with and without noise.

**About 3–7 dB** is a provisional range for Loveland's practical decoding margin on this recording. It spans the last raw success and first raw miss with one noise seed. It gives neither a confidence interval nor a guaranteed threshold. The receiver score and cutoff are unitless. Acquisition, interference and the timing of fades can consume several decibels of the estimated energy margin. This pass supports retaining the 6 dB reserve and checking for optimistic predictions on more recordings before applying a fixed correction to either leg or other satellites.

## SNR and independence checks

The [native estimator](../../20270101-0125/pass/snr/tone_snr.cpp) uses 250 ms Hann windows every 125 ms, excludes tone transitions, clipping and severely late packet regions, and compares each expected 20 Hz aperture with eight equal flank apertures. The 48 Hz variant uses four other bands. Overlapping windows are correlated. A positive individual estimate can arise from noise.

An early check used receipts before Unix second 1798854968, a timing range of −1 to +2 s and a ±3000 Hz search. The first 44 s yielded −360 Hz at [Loveland](LV-early-fit.txt) and approximately −994 Hz in [Arkansas](NG5P-early-fit.txt). For full analysis, [measure.sh](measure.sh) freezes the recordings at 02:04:15 UTC. It uses the estimator's historical 170 ms packet-lag assumption, separate from the zero assumed lag in the blind replay. The [Loveland fit](LV2-fit.txt) searched −3 to +18 s over ±3 kHz. The [Arkansas fit](AR-fit.txt) used −1 to +2 s and −1500 to −500 Hz around the early candidate. The fit uses up to the first 180 seconds, training on alternating tone indices and checking the other parity. Both timing estimates must agree within 0.5 s, frequency within 12 Hz and both held-out mean log ratios must exceed 0.2. These diagnostics do not establish a false-alarm probability. The later check uses no future frequency updates and excludes an additional guard.

[All window and late-only statistics](summary.tsv) use each row's own validity and measurement-phase flags. [summarize.py](summarize.py) pools the target and flank powers before subtracting and converting to dB. [plot.py](plot.py) uses the [Loveland](LV2-1s-frozen20.csv) and [Arkansas](AR-1s-frozen20.csv) one-second tables, with a centered 15-second line weighted by valid windows. Nonpositive excess has no logarithmic value and remains in the linear sums. The one-second time-series files labelled frozen use fixed-frequency powers. Their separate residual field describes the adaptive diagnostic.

[New York](NY-fit.txt) and [West Virginia](WV-fit.txt) failed the holdout check and yielded no DATA. Their diagnostic tables retain the rejected candidates. NY had similar frequency candidates but insufficient holdout evidence. An initial NY command named a nonexistent orbit file and exited before measuring. The corrected command uses the excerpt builder's fixed filename. New Mexico's first overlapping [segment](NM3-3.run) had insufficient valid windows after delay rejection. [The next segment](NM3-4-fit.txt) failed the parity check. Segment 5 begins about 283 s after opening, beyond the training interval. No SNR is attributed to New Mexico. The [packet inventory](../web/packets.tsv) preserves exact segment boundaries.

## Reproduce

Run [measure.sh](measure.sh) with Bash from the repository root for the four continuous sources, then compare the generated series and buckets. The native estimator's [synthetic checks](snr-self-test.txt) cover noise-only and injected tones. To regenerate the expected pattern, use the same C++ options and libraries as the [native harness](../replay/harness.md), replacing its test source with [generate_reference.cpp](../../20270101-0125/pass/reference/generate_reference.cpp) and choosing a separate output executable. Run that executable with argument `1798854924.288`. This reproduced the stored reference byte for byte. Run `python3 summarize.py` and `python3 plot.py` in this directory to reproduce the statistics and figure.

### Early observations and interrupted recordings

The archive audit regenerated the following 1,251 rows from the original early packet prefixes. All five fit reports matched the saved field results except for the input path. These tables show what the approximately 44 s prefix supported before the full recording existed. They overlap later analyses of the same signal. A rejected alignment cannot supply a reception estimate, even if individual windows contain energy.

| Site and recording | Per-window table | Early fit |
|---|---:|---|
| Loveland LV2 | [339 rows](LV-early-series.csv) | [−360 Hz](LV-early-fit.txt), accepted |
| Arkansas NG5P | [336 rows](NG5P-early-series.csv) | [−994 Hz](NG5P-early-fit.txt), accepted |
| New York | [292 rows](NY-early-series.csv) | [Rejected](NY-early-fit.txt) |
| West Virginia | [284 rows](WV-early-series.csv) | [Rejected](WV-early-fit.txt) |
| New Mexico NM3 segment 3 | No series | [Insufficient windows](NM2-early-fit.txt) |

To reproduce the early estimates, use the site-to-recording mapping in [measure.sh](measure.sh), with NM2 mapped to [NM3 segment 3](../web/west/NM3-RS44-3.adpcm). Use [excerpt.py](../replay/excerpt.py) with cutoff `1798854968` for each site. Give the native estimator the resulting audio, map and orbit, the same reference and UTC opening as in the main analysis, and arguments `fit .17 -1 2 -3000 3000`.

For the two longer New Mexico checks, pass each original ADPCM and corresponding TSV directly to the estimator with [NM2.orbit](../geometry/NM2.orbit), the same reference, opening and fit arguments. The rerun reproduced [segment 3's failure](NM3-3.run), [segment 4's rejected fit](NM3-4-fit.txt) and its [diagnostic series](NM3-4-series.csv). The receiver-site name NM2 and the recorder connection prefix NM3 identify different aspects of this observation.

## Sensitivity of the desktop replay

The [native paired evaluator](if-snr/paired.cpp) compares the +3000 Hz tracked input before and after adding noise. The [measurement](if-snr/measurement.txt) contains 3,535 matched windows. With the same time samples and fixed residual, SNR in 20 Hz fell from +10.66 to **+6.83 dB** and in 48 Hz from +8.00 to **+4.17 dB**. The decrease was 3.83 dB in both apertures. The first estimate for the noisy input corresponds to about −14.14 dB in 2.5 kHz if noise is flat and signal energy is conserved. This is a successful single realization. It cannot locate a receiver threshold or show general reliability.

The paired audit reconstructs 0.259969 RMS of added white noise after undoing the common ×0.25 gain. Baseline RMS was 0.151171 and the final composite peaked at 0.579499. For a 20 Hz aperture the white noise contribution after gain is approximately 0.25² × 0.26² × 20 / 24000. Adding this to the scaled baseline flank mean predicts 5.98 × 10⁻⁶, close to the measured 5.95 × 10⁻⁶. The flank powers and excesses include receiver processing.

An initial calculation mistook the original web frame number for the PCM file offset. That shifted the analysis by about 282 s and left only flank-level power. The repaired evaluator uses `sample_offset`, checks paired sample maps, and skips their zero-length terminal marker. It accounts for the approximately 0.1716 s difference between the timestamp origins. It removes the adaptive residual from the original tone column, uses the frozen −352 Hz estimate and translates by the difference between the recorded web and tracked audio centers plus the injected 3000 Hz. Before adding noise the result agrees with the source recording to within 0.1 dB in both apertures. The GUI never consumed these bins.

After [rebuilding the three inputs](../replay/README.md#reproduce-offline), run from the repository root. The output matched the original corrected offline measurement byte for byte.

```sh
D=_ref/satellites/RS-44/20270102-0150
out=local-evidence/rs44-20270102
c++ -std=c++20 -O2 -Wall -Wextra "$D/analysis/if-snr/paired.cpp" \
  -o "$out/paired" -l:libfftw3f.so.3
"$out/paired" "$out/trials/LV-3000" "$out/trials/LV-3000-n260q" \
  "$out/trials/LV-raw" "$D/analysis/LV2-series.csv" > "$out/matched.txt"
cmp "$out/matched.txt" "$D/analysis/if-snr/measurement.txt"
```
