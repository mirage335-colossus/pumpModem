# RS-44 tone SNR measurement for 1 January 2027 UTC

This native offline tool measures the original public web-radio audio at the production transmitter's expected tone frequencies. It uses the existing `tests/matrix_field_capture.hpp` ADPCM decoder, FFTW's float transform, float spectrum storage and double UTC coordinates and power ratios. It neither changes the modem nor supplies a receiver with a payload. Its known-message alignment is diagnostic evidence and does not establish a blind DATA decode.

## Build and run

Run from the repository root. Use an output prefix inside this directory.

```sh
c++ -std=c++20 -O2 -Wall -Wextra -Itests local-evidence/rs44-20270101/snr/tone_snr.cpp -l:libfftw3f.so.3 -o /tmp/rs44-snr-measure
/tmp/rs44-snr-measure --self-test
/tmp/rs44-snr-measure AUDIO.adpcm PACKETS.tsv SITE.orbit REFERENCE.tsv ACTUAL_DATA_START_UTC OUTPUT_PREFIX fit .17
```

The first four numeric reference columns are tone start seconds, tone end seconds, downlink RF offset Hz relative to 435636000 before the configured −2600 Hz receive correction, and normalized amplitude. Extra columns and header/comment rows are ignored. Read the reference generator's provenance before regenerating it for an observed DATA start. A different keyed UTC ordinal changes the whole expected sequence.

For a faster restricted fit, add four search limits after latency, for example `fit .17 -1 1 -1000 1000`. The timing search steps 125 ms, frequency search 4 Hz. An externally established alignment uses `delta_s residual_hz lag_s` instead of `fit lag_s`. Full ±3000 Hz and −3 to +18 s search is roughly 13 CPU seconds per 51 seconds of pilot data on this host and around 45 CPU seconds for the first 180 seconds. Only one CPU thread executes. A fixed alignment run on 2266 quarter-second windows took about 0.24 seconds.

## Quantities and controls

Original source files were requested as 48 kHz USB audio, fixed dial 435622000 Hz, passband 90–23000 Hz. The compressed byte cursor maps to sample count via 1009-byte ADPCM SYNC blocks, 2002 samples per complete block. Timestamp is the first percentile of arrival minus accumulated sample duration over the first 4–50 seconds, minus an explicit assumed 170 ms source latency. The fit report includes the 99th-to-first percentile spread. This does not calibrate RF arrival time. Separate reconnect files retain separate clocks.

Every 125 ms, a 250 ms Hann window yields a 4 Hz FFT grid and 6 Hz equivalent noise bandwidth. Five interpolated FFT power samples form an approximately 20 Hz signal aperture. Eight equal apertures centered at offsets −136, −112, −88, −64, +64, +88, +112 and +136 Hz give the simultaneous local noise/interference reference. The primary contrast is C/B in linear power, reported as 10 log10(C/B). Excess SNR is 10 log10(C/B−1) only when C>B. The equivalent 2.5 kHz SNR subtracts 10 log10(2500/20). This bandwidth normalization presumes locally white noise and does not correct AGC or filter gain.

`valid` requires no clipping, no delayed-packet interval exceeding 800 ms, complete in-tone window support, finite bands and enough margin inside the requested audio filter. A missing row or blank SNR is not a received zero. Keep valid=0 rows available as evidence but exclude them from aggregation. Windows overlap and are correlated.

The alignment uses only the first 180 recorded DATA seconds. Even tone placements fit one timing/frequency pair and odd placements cross-check it. Odd placements separately fit a pair and even placements cross-check it. Because candidate timing affects parity and knot acceptance looks at both checks, these are cross-checked diagnostics rather than independent untouched evidence. Each measurement uses the other parity's fit. The CSV also preserves the frozen global-fit powers before adaptive drift correction. A diagnostic `alignment_consistent` flag requires the two offsets to agree within 12 Hz, timings within 0.5 seconds, and both held-out mean clipped log ratios above 0.2. These are analysis choices, without false-positive or communication-success qualification. When consistent, 60-second blocks can refine the residual within ±64 Hz using the same cross-fitting. Accepted residual knots interpolate through time. Failed blocks retain the bounding accepted frequency model, while received power remains directly measured. Inspect the knot report, unmodeled drift and weak intervals before interpreting apparent fades.

`wrong_tone_contrast_db` repeats a displaced tone schedule as a simultaneous control. The control tone is chosen more than 320 Hz from the expected one. Missing controls stay blank. It is a diagnostic reference, without a multiple-search correction. Compare the true pattern on independent placements, more than one receiver and pre-DATA controls. Avoid interpreting an optimized noise maximum as signal power. An explicit externally supplied alignment marks consistency as supplied and performs no drift fitting. Its source limitations remain recorded. For genuinely untouched later validation, the global fit freezes after a first-180-second search. The later summary starts strictly after `start + 180 + maximum_searched_delta + 0.25` seconds, so even the most delayed searched window cannot overlap the validation set. This summary uses frozen signal, frozen noise and frozen wrong-tone powers with its own validity flag. The CSV carries these quantities and a `measurement_phase` column.

For frozen plots, append `frozen` after bucket width when invoking `aggregate.py`. This uses `frozen_valid`, `frozen_signal_plus_noise_dbfs` and `frozen_noise_20hz_dbfs`. For plots, aggregate linear C and B over the requested time bucket, then calculate their ratio and subtract one. Recover linear C/B from `signal_plus_noise_dbfs` and `noise_20hz_dbfs`. Average dB or only positive SNR values would bias low-SNR results upward. Retain the raw contrast and signed linear excess even when the plotted dB SNR is blank. Per-site AGC, interference and independent downlink fading prevent absolute RF power or direct cross-site calibration. Geometry, commanded PEP, terrain, uplink antenna pattern and satellite rotation remain separate possible contributors.

## Validation and lifecycle

`validation.txt` preserves synthetic estimator checks. With 1024 Gaussian-noise windows per case, injected −3, 0 and +12 dB in the 20 Hz aperture returned −3.24, −0.07 and +12.07 dB. Noise-only contrast was −0.079 dB. A real pre-DATA WV control with a dummy pattern found different training peaks between folds and negative held-out scores. This validates the noise-rejection diagnostic on one baseline, without establishing a general false-positive probability.

The first compile failed because an unqualified `ratio` function name collided with `std::ratio`. It was renamed `power_ratio`, then compiled cleanly. The first runtime timing invocation failed because `/usr/bin/time` is absent. Bash timing provided the measurements. These were setup failures before live data analysis.

Keep this tool and the measurements while the requested pass interpretation and GUI reception remain unresolved. Remove scratch duplicate outputs after the retained recording, final methods and necessary validation evidence have been preserved. The tool is an experimental analysis of this capture geometry and 48 kHz source format.

A review caught selection bias in labeling both-fold drift acceptance as independent holdout evidence. That claim was corrected, fixed alignment now disables drift estimation, and a frozen later interval with a guard covering every searched timing candidate supplies separate untouched evidence. The pre-DATA exact-template control yielded different offset fits and negative cross-checks, with aggregate contrast near zero despite many positive individual noise windows.

## Early field pilot

The actual GUI playback started near 1798767108.082 UTC. The production reference uses the nearest legal DATA opening 1798767108.096 UTC and ordinal 878304252. LV's first 31 seconds identified the expected pattern with both frequency fits at −320 Hz and opposite-parity clipped mean log ratios 2.67 and 2.46. Its aggregate early excess SNR was 11.62 dB in the 20 Hz aperture, equivalent to −9.35 dB in 2.5 kHz. NYB's first 37 seconds yielded +1516 and +1508 Hz, the same +125 ms timing adjustment, and cross-check scores 0.52 and 0.82. Its early aggregate excess was 1.43 dB in 20 Hz, or −19.54 dB in 2.5 kHz. These are identified expected-tone diagnostics at the two sites, without independent GUI DATA acceptance.

`frozen-alignments.tsv` freezes LV at −320 Hz / −125 ms and NYB at +1512 Hz / +125 ms before 01:33:10 UTC. WV and NM2 have no accepted pattern alignment in those pilots. Their optimized noise peaks are retained as failed diagnostic results and are excluded from a received-power interpretation. NM2 reconnects require separate file timelines and explicit gaps. Its C-2 pilot had 1.17 s packet-origin spread, compared with LV's 90 ms and NYB's 120 ms.

## Fixed 48 Hz sensitivity aperture

At the coordinator's request, the final tool also measures a 48 Hz aperture around the same early frozen centers. It sums twelve midpoint samples at −22, −18, …, +22 Hz on the 4 Hz FFT grid. Four nonoverlapping equal 48 Hz noise bands centered at −192, −96, +96 and +192 Hz supply B. The target and every flank must remain inside the requested USB filter. This provides margin against the observed −320→−312 Hz LV drift without selecting a later frequency. Run `aggregate.py SERIES.csv BUCKETS.csv 1 frozen48` to use it. The explicit `noise_bandwidth_hz` and `measurement_mode` columns distinguish the 20 and 48 Hz data. Primary statistical columns are `signal_plus_noise`, `noise_reference`, `signed_excess`, `contrast_db`, `snr_reference_db` and `snr_2500hz_db`.

The expanded synthetic checks verify both apertures at injected −3, 0 and +12 dB. They also displace the tone by 8 Hz inside the frozen 48 Hz aperture. Measured values differ by at most 0.36 dB, and noise-only raw contrasts stay within 0.08 dB of zero. A positive individual noise realization can still have a finite apparent SNR, so identification and linear power aggregation remain necessary.

Both fixed apertures retain the observed early LV fade and recovery. In 2.5 kHz normalization, the 60–90 s interval was −3.63 dB through 20 Hz and −3.32 dB through 48 Hz. At 120–150 s it was −19.65 and −21.78 dB, then recovered at 150–180 s to −11.25 and −9.69 dB. The wider result bounds the effect of modest detuning on these broad changes. It does not attribute the fade specifically to the uplink antenna, foliage or spacecraft rotation.

The bounded extended WV search over only the first 180 seconds and ±9kHz remained unconfirmed. NM C3's extended early search suggested +2290Hz with timing within its uncertain packet clock, but its already-seen later fixed-template check was adverse (expected mean log ratio −1.284 versus wrong-pattern −0.152). It remains exploratory. `NM-future-confirmation.txt` freezes a still-future interval before inspection to test this candidate once, preserving the original negative result.

## Complete DATA results

The clean serial final batch began after 01:40:15 UTC and finished after the full 491.52-second DATA word was available. `final-summary.csv`, `final-output.json` and `chart-inputs.tsv` identify the returned tables. Every LV and NY fixed trace covers the first and last DATA second. The statistics-only aggregation verified monotone UTC, exact signed C−B arithmetic, preserved nonpositive-excess blanks and empty qualified tables for WV and NM. Raw web recording continued beyond these measurements.

Unmasked complete-word normalized 2.5 kHz SNR was LV −10.14 dB through frozen20Hz, −9.76 dB through frozen48Hz and −10.04 dB for tracked20Hz. NY gave −25.76, −25.69 and −25.53 dB respectively. These aggregate ratios weight high-power windows and should not replace the time trace. The tracked series is a secondary diagnostic because its later drift adjustments use the same data being displayed.

A strong, nearly fixed line near 435.62939 MHz crossed the Colorado analysis band. Its source was not identified. The final sensitivity check in `../analysis/compare.py` excludes windows centered within 170 Hz of 7390 Hz audio for the 20 Hz aperture and 235 Hz for the 48 Hz aperture, including margin around the flanks. The plotted values retain all valid windows. This additional check was chosen after seeing the interference.

The guarded 20 Hz SNR was 17.33, 5.39 and 13.33 dB at 60–90, 120–150 and 150–180 seconds. With 48 Hz it was 13.84, 1.90 and 10.11 dB respectively. Both estimates fall by about 12 dB between the first two intervals. The unguarded 16–18 dB change includes contamination. The checks cannot identify a unique physical cause.

The future NM test did not establish reception. C4 supplied134 valid windows from1798767497.55 through1798767521.17, expected mean clipped log ratio−0.079 versus wrong−0.211, with aggregate raw contrast0.395dB. C5 supplied11 valid windows and gave negative aggregate contrast. D1 had too few packet rows for the configured timing check. The entire NM status remains exploratory/unconfirmed, preserving both earlier adverse checks and the source reconnect gaps. WV also remains unconfirmed after its one bounded expanded early search. Their qualified bucket files deliberately contain no SNR points.

The first final batch was replaced with a clean serial batch because an obsolete waiting driver and its update briefly overlapped. Their DSP inputs and app/device state were unchanged. `final-run-overlap.log` preserves that orchestration failure. The clean final-run.log, final-summary.csv and final-output.json passed integrity checks after the serial rerun.

The auxiliary field `noise_20hz_flank_asymmetry_db` always describes 20 Hz bands, including when the SNR columns use a 48 Hz aperture. It is a separate diagnostic with no weighting in the primary SNR calculation. The final tables use the explicit field name for clarity.
