# JO-97 offline tone measurement

## Independent inputs

The GUI's selected 435.104 MHz carrier gives an audio center of 1775 Hz and a nominal code RF shift of 435102225 Hz. See `src/gui/matrix/satellite_link.cpp`, functions `satellite_audio_hz`, `satellite_inputs` and `satellite_dials`, and the assignment of `profile.rf_shift_hz` in `src/matrix/link_plan.cpp`. The LSB uplink and the inverting relay together preserve the tone offset sign on USB. The site geometry files give the Doppler-shifted 145.871 MHz downlink center in column three. Subtract the recorded 145.859 MHz dial at the receiver and add the individual tone offset.

The reference generator uses the production UTC opening, address, amateur key, message codec, scheduled NORAD 43803 channel and MFSK code. At six copies and 80 looks this gives 192 tones held for 1.28 s each, or 245.76 s. Envelope weights are normalized to one. The offline measurement knows the text and its UTC opening. The blind receiver must receive neither the pattern nor any measured timing or frequency correction.

## Analysis selected before transmission

Use the earliest uninterrupted recording covering DATA for each receiver. Keep packet rows strictly before the indicated receipt cutoff. Discard trailing incomplete ADPCM blocks. Fort Worth alone among the initial sites uses signed little-endian mono PCM, with byte cursors divided by two. All inputs have 48,000 samples/s. A separate pre-pass control shifts the expected pattern back 540 s at both Texas sites. It uses the original schedule's tone order and actual Doppler at the earlier time.

* Estimate sample zero as the first percentile of packet receipt time minus cumulative decoded duration, measured 4–50 s after first receipt. Subtract an assumed 0.17 s stream delay. Reject windows touching saturated samples or packets delayed by more than 0.8 s. An exact raw frame index accompanies every output window.
* Search −4000 through +4000 Hz in 4 Hz steps and −1 through +2 s in 125 ms steps. Fit even and odd tone indices separately in the first 90 s. Sample every fourth analysis frame at least 300 ms inside each tone. Require at least 12 training frames per parity. Maximize mean natural log of the signal-plus-noise to noise ratio, clipped to ratios 0.05–25 before taking logs.
* Require estimates to agree within 12 Hz and 0.5 s, and both opposite-parity mean log ratios to exceed 0.2. A failed fit leaves no qualified SNR for that receiver. An accepted alignment alone does not establish reception of the whole word.
* Score each tone with the opposite parity's frozen alignment. Late windows start strictly after opening +92.25 s, allowing for the largest search delay and FFT support. Compare against a different scheduled tone at least 320 Hz away. Optional minute-scale tracking and its display columns are diagnostics only. No result below depends on tracking.
* Use 250 ms Hann windows every 125 ms, excluding edges crossing tone boundaries. The 20 Hz aperture uses equal noise apertures at ±64, ±88, ±112 and ±136 Hz. A 48 Hz check uses ±96 and ±192 Hz. Pool powers in linear units, including negative excess. Take decibels only if the pooled excess is positive. Overlapping observations are correlated. The 2.5 kHz and C/N₀ conversions assume flat local noise and contained signal power.
* The plot uses accepted 20 Hz frozen measurements only. Its centered 15 s mean uses valid-window counts to weight per-second linear powers. The plotted smoothing crosses the fit boundary. The numerical late results use individual frozen windows entirely outside the fit.

The residual includes the satellite, receiver, ground station and prediction errors. The web sites' gain, filtering, interference and local noise differ. These measurements cannot separate the two path losses or estimate transmitted watts. A missed alignment is an absence of evidence for that receiver, never a zero-power sample.

## Reproduction

Run these commands from the repository root with the matching development libraries, C++20 compiler, FFTW single-precision runtime and Python 3.10 or later. The small source patches target the two existing offline C++ programs in `_ref/satellites/RS-44/20270101-0125/pass`. The diagram uses the existing Jan 2 RS-44 helpers for reading and pooling already measured powers. The build writes only within the chosen output folder.

```sh
# Set study to the directory that contains analysis/, geometry/ and web/.
export JO97_OUT="$PWD/local-evidence/jo97-20270102/regenerated-analysis"
export JO97_WEB="$study/web"
export JO97_GEOMETRY="$study/geometry"
a="$study/analysis"
bash "$a/build.sh"
"$JO97_OUT/work/generate_reference" 1798861918.208569 > "$JO97_OUT/observed-tones.tsv"
bash "$a/run.sh" control 1798861378.208 1798861506
bash "$a/run.sh" early 1798861918.208 1798862019
bash "$a/run.sh" all 1798861918.208 1798862189
bash "$a/late-segment.sh"
```

For the original working directory, set `study=local-evidence/jo97-20270102` and `JO97_WEB="$study"` because the regional folders there are siblings of `analysis`. The control runs can occur after both measurements. The earlier run saves its fit reports under `early/`. The full run replaces the temporary partial series, preserving all those same raw windows in the complete measurement. Compare the early and final alignment fields, excluding the adaptive minute tracks and aggregates that depend on the additional data. Output file paths may differ. The catalog of source controls and evidence should exclude the scratch `work/` folder.

The ALSA trigger at Unix 1798861918.208569 s resolves to the 2.048 s grid opening 1798861918.208 s, ordinal 878350546. The generator prints its double-precision approximation as 1798861918.207999945. This rounding represents under 0.1 µs. Public text `ab3pi` gives one word, payload 1004. The last scheduled tone ends at Unix 1798862163.968 s. The pre-pass controls use the same 192 offsets shifted back exactly 540 s.

Indiana's first recording stopped at 03:50:24 UTC before DATA. The two earliest New Mexico segments also ended before DATA. For New Mexico the selected web source is `NM4-JO97-1` and geometry is `NM2.orbit`, both for KD5OH. A site recording unavailable at the receipt cutoff remains a missing measurement unless there is an explicitly documented shorter interval.

## Supplemental checks

The early Fort Worth residual changed by 20 Hz between the first two one-minute estimates. To test for lost energy from drift, the supplementary tracked table and figure use the original native estimator's opposite-parity minute fits, over ±64 Hz around each original offset at fixed delay. The acceptance checks require both parities to agree within 12 Hz with log ratios over 0.2. Accepted centers are interpolated, held at the ends, or replaced by the initial alignment if none qualify. Both parities influence acceptance. This tracked estimate uses the same observation to choose and report the trajectory. Its late subset is diagnostic. The original frozen table and late wrong-pattern checks remain primary.

The KD5OH feed stopped at 03:54:41.824 UTC. The first segment's cutoff is 03:54:41.800 UTC, excluding its last packet. The second segment's first packet arrived at 03:55:05.562 UTC. The separate `NM2-restart-fixed` files test the original mean residual and mean delay against the resumed audio with its own packet clock. In that diagnostic the estimator's fixed mode always sets `alignment_consistent=1` for supplied coordinates. There was no new alignment test. Neither segment is joined to the other and the second segment is excluded from the primary summary.
