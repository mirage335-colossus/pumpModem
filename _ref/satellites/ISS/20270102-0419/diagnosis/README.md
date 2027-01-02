# ISS FM, North Texas sensitivity checks

These four **diagnostics** use the original 90 s web excerpt. The actual 20.48 s word starts at 04:32:37.376 UTC (Unix 1798864357.376). The source starts at 04:31:40 and stops at 04:33:10. Each run selects the scheduled two-look calendar in the native application libraries and uses the same public Amateur key, unmodified PCM, Doppler model, decision cutoff and blind search. The expected ordinal and payload are checked after DATA. These are single-calendar offline controls. The public GUI also includes the 5.12 s calendar.

## What changed

The [original replay](../early/results/Ntx-raw.log) selected 0 Hz initially, then +140.625, −328.125 and −468.75 Hz. Relative to the opening these last three updates were reported at approximately +14.55, +16.55 and +20.55 s. Times are based on the reported 8 kHz receiver sample count and the excerpt origin. Reports reflect packet boundaries. The IF tracker has a 2.048 s FIFO and can use later samples when deciding how to mix earlier ones. The final reported change falls outside the word.

The scout is a single digital mixer before decimation in `src/matrix/audio.cpp`, `CaptureConverter::process`. ISS uses the general path. The specific short-tone FM tracking selection in `listen` requires the SO-50 channel. In `src/matrix/satellite_if.hpp`, `SatelliteIf::steer` evaluates full and half-width compact grids, including mirrored sideband evidence. That can move the shared mixer even when an unrelated peak or an incomplete grid dominates. The late reported drift raises a concern because the separate pattern diagnostic found its strongest evidence near +75 Hz in the last quarter. A sampled mixer position does not identify the physical source.

* **No steering** sets the IF search limits to zero in the scratch tuning table. The input retains the predicted moving center and slope. The scout and its look-ahead are bypassed. The ordinary detection search still runs.
* **Adjusted UTC** shifts sample and tuning dates by −46 ms in the native harness, leaving the mapping from samples to dial and Doppler coefficients unchanged. The [measurement](../analysis/Ntx-fit.txt) uses packet origin 1798864139.88808 after its 170 ms latency allowance. The [early fixture](../early/receipts/Ntx-raw.log) uses 1798864140.0590832 directly. Thus the historical diagnostic lag of −125 ms corresponds to an apparent lag of +46.0032 ms in this fixture. The displacement tests receiver sensitivity to this alignment assumption. It is not a recommendation to change the system clock.
* **Fitted frequency** also adds +75 Hz to the digital center, based on the retrospective whole-word fit. It is an assisted diagnostic. No RF is retuned. It tests a single constant offset, without reproducing the estimator's timing, FFT, scoring or frequency sweep. The model dates used by the estimator and the replay differ by 171 ms, which can affect the equivalent residual during fast Doppler.

## Reproduction

Run from the repository root with the same native harness and generated early fixture. Use a new output path. The [runner](diagnose.sh) captures all four return codes even after an unmet positive expectation. The [hashes](pilots/inputs.sha256) bind the inputs, disabled-steering version and executable.

```sh
S=local-evidence/iss-20270102
bash "$S/diagnosis/diagnose.sh" "$S/early/trials/Ntx-raw" "$S/harness" "$S/diagnosis/recheck"
```

## Results

The energy cutoff was 9.01508 for every trial. The maximum retained by `src/matrix/receiver.cpp` is a search statistic across candidates, not a score specifically for the known payload. It has no calibrated dB interpretation.

| Digital acquisition | UTC shift | Maximum | DATA |
|---|---:|---:|---:|
| [Original scout](../early/results/Ntx-raw.log) | 0 | 6.40412 | 0 |
| [Nominal center, no steering](pilots/no-steering-original-clock.log) | 0 | 6.52174 | 0 |
| [Original scout](pilots/scout-corrected-clock.log) | −46 ms | 6.40412 | 0 |
| [Nominal center, no steering](pilots/no-steering-corrected-clock.log) | −46 ms | 6.52174 | 0 |
| [Assisted +75 Hz center, no steering](pilots/fitted-frequency-corrected-clock.log) | −46 ms | 6.04636 | 0 |

All four new trials reached the native assertions, failed the positive expectation and reported no input gap. Neither replacing the coarse mixer with a fixed predicted center, shifting the UTC mapping, nor their combination with a fitted frequency recovered the word. The first two comparisons leave the reported maximum identical for the two clocks. They do not imply all timing hypotheses were identical. No result here qualifies a change to timing, receive trim, scout or admission thresholds.

The [independent estimates](../analysis/summary.tsv) at the fixed historical lag yield −4.20 dB over the first 480 positions and +3.31 dB for the last 160 in a 112.5 Hz aperture. The first quarter has no positive pooled excess. The primary parity check failed. The supplemental 1,024-word comparison fixes the UTC opening and timing ahead of scoring. Its rank-one result is compatible with weak late signal energy, but cannot set an admission threshold across the live receiver's multiple arrival times, calendars, carrier offsets and words. An informative next discriminator would compare receive statistics across the entire public hypothesis set for a controlled late-rising signal and an all-noise control, preserving the original blind search, resource bounds and physical completion requirement. The present evidence does not isolate a unique loss mechanism.
