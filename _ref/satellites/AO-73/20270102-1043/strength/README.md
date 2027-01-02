# AO-73 downlink signal • 2 January 2027 UTC

**Fort Worth and Loveland recorded the expected changing tones across the word.** Blumenort heard them strongly early on. Three separate New Mexico segments had considerably stronger narrowband signals, with gaps between them. The analysis uses the [known public message and actual opening](observed-tones.tsv) as a measurement reference. The [station record](../station/README.md) documents playback. Only a separate blind receiver test can establish message recovery or tolerance to added noise.

![AO-73 downlink signal-to-noise ratios, measured frequency residuals and Cedar Park spacecraft elevation](fine/downlink.svg)

The graph uses [10.24 s bins](fine/bins.csv) from the faster of two frequency tracks. Its top panel shows signed-excess SNR wherever the pooled excess was positive, including uncertain noise excursions. A point alone is insufficient evidence of the signal. Its middle panel displays residuals only when the median disagreement between independent tracks is at most 16 Hz. The plotting rule never removes measurements from the SNR tables. New Mexico segments remain separate. Times refer to the [actual DATA start](../station/README.md) at **10:51:28.128**, 2.048 s after the preview. The 224 visits ended at **10:56:14.848**.

## What the receivers measured

Each reference visit lasts 1.28 s. The two independent fits use even and odd visits respectively. Each visit's measurement uses the fit from the opposite group. The 20 Hz and 48 Hz apertures include different amounts of energy when tracking is imperfect. All rows below use the [secondary 2.56 s tracks](fine/pooled.tsv) and include weak intervals, except where the recorder supplied no valid sample. The last column uses the 48 Hz estimate and assumes flat local noise over 2.5 kHz.

| Receiver | Scored visits | SNR in 20 Hz | SNR in 48 Hz | Equivalent in 2.5 kHz |
|---|---:|---:|---:|---:|
| Fort Worth, TX | 224 | +4.28 dB | +1.76 dB | −15.40 dB |
| Loveland, CO | 224 | +2.83 dB | +0.49 dB | −16.68 dB |
| Blumenort, MB | 224 | +3.12 dB | +0.52 dB | −16.65 dB |
| New Mexico 3 | 42 | +14.74 dB | +12.37 dB | −4.80 dB |
| New Mexico 4 | 42 | +16.23 dB | +15.56 dB | −1.61 dB |
| New Mexico 5 | 82 | +14.29 dB | +13.09 dB | −4.07 dB |

* Fort Worth's separate even and odd measurements gave +4.24 and +4.32 dB in 20 Hz. Mean clipped log power ratios for the expected and wrong tones were +0.774 and −0.132. Loveland gave +0.571 and −0.138. The two independent tracks agreed within 12 Hz on 89.1% and 88.2% of their respective valid windows. [Per-visit estimates](fine/visits.csv) include time, station and receiver elevations, symbol, copy, frequency and noise. The [coverage table](fine/coverage.tsv) counts 211 of 224 Fort Worth visits and 198 Loveland visits with positive 48 Hz excess. A nonpositive visit is consistent with noise, fading or tracking loss. These counts do not classify decoded symbols or individually prove transmission of every visit.
* In the first 70 visits Blumenort gave +7.19 dB in 20 Hz. It had no positive pooled excess in the last 96, and only 159 visit midpoints were geometrically above its horizon. See [time slices](fine/intervals.tsv) and [fresh station geometry](../orbit/README.md). The whole-word average includes the post-horizon recording.
* New Mexico yielded 166 distinct measured visits in three disjoint spans covering zero-based visit ranges 4–55, 74–121 and 141–223, with further gaps inside them. The early-packet timing spreads were about 0.94, 1.20 and 0.73 s. Rejecting delayed frames protects the measurement but leaves incomplete coverage. Never concatenate the surviving audio or infer a continuous high margin from it.
* Dallas, Arizona, California, Wisconsin and West Virginia supplied samples but no persuasive match by this measurement. All five had zero valid-window fractions within 12 Hz agreement between the finer fits. Some unrelated narrow tones or fluctuations produced positive local excess. The complete tables preserve those outcomes and their controls. No inference of spacecraft silence follows.

## Drift, elevation and controls

The [fixed-carrier test](FW-fit.txt) failed. The two 90 s fits selected −2,304 and −164 Hz and failed opposite-group validation. The same approach [failed on the earlier Fort Worth positive](old-fw-fit.txt). A frozen 20 Hz aperture can miss a moving signal even after geometric Doppler correction.

The [pre-DATA method](protocol.md) and [source fingerprints](pre-data.sha256) preserve the first tracking rule. In this run, both Loveland and Blumenort climbed about 400 Hz over the first 85 s, often hitting the limit of 40 Hz per 7.68 s. The [primary measurements](pooled.tsv) gave Fort Worth +1.44 dB and Loveland +2.42 dB in 20 Hz. The [secondary method](fine.sh) sets one knot per training visit, 2.56 s apart at the correct parity's actual midpoints. Its limit is 24 Hz per step, with the same per-bin step penalty. The shorter span reduces motion within each fit. The secondary choice followed an early look at this pass and remains exploratory. On the later 154 visits Fort Worth still gave +3.85 dB and Loveland +2.33 dB in 20 Hz. Every measured visit is held out of its own fit. Both paths use observations across the pass. This dependence prevents treating the later interval as an independent repeat experiment.

* The first and last Fort Worth bin medians were **+1,890 and +3,167 Hz** after receiver-site geometric correction. Loveland began near +1,830 Hz. The last New Mexico segment reached +4,003 Hz. Residuals include transmitter, propagation-model, translator and local oscillator effects. They cannot be attributed to the satellite alone. This shows why a narrow static alignment can fail. WideIF acquisition must be tested separately on the native receiver.
* At 128.00 s, Cedar Park elevation was 71.33° and Fort Worth, Loveland and Blumenort measured +4.73, +2.59 and +1.76 dB in 48 Hz. At 148.48 s, near 80.94°, all three dipped to −6.63, −4.69 and −5.44 dB. New Mexico 4 fell from +15.51 to +11.40 dB with only five of eight visits sampled in the second bin. The coincident reduction is consistent with a shared uplink or relay change. A vertical antenna's overhead response is one possible contributor. Local gain control, polarization, receiver filtering, fading, geometry and residual tracking error also matter. A single pass cannot isolate losses, transmitter watts, terrain or spacecraft power.
* The fixed [pre-transmission control](fine/pre-observed-fw-drift-fit.txt) used the actual pattern at 10:45:00. Its pooled excess was nonpositive at both widths. The original preview pattern on those same samples gave −14.89 dB in 20 Hz and zero 12 Hz track agreement. Shifting the actual pattern 31 s late gave nonpositive 20 Hz excess, −23.80 dB in 48 Hz and zero track agreement. On the [31 December recording](../../20261231-1107/README.md), the faster rule gave +3.20 dB in 20 Hz and +0.52 dB in 48 Hz. A [±100 ms assumed transport-lag check](fine/lag-sensitivity.tsv) put Fort Worth between +4.23 and +4.35 dB in 20 Hz and Loveland between +2.75 and +2.88 dB. The check uses the same recordings.
* Negative power differences remain in the sums. Blank logarithms or nan indicate no positive excess, or no usable sample when the count is zero. Overlapping Hann frames share samples. Measured analog SNR, decoder headroom and the configured scheduler reserve have distinct meanings. These measurements cannot establish a packet success probability or independently calibrate a pass planner.

## Reproduction

Run at repository root using the normal development libraries from the [build guide](../../../../../docs/building.md). The capture-time revision was `3e9cf724053d778417cc74a46e6eec0848458acc`, with Debian GCC 14.2 and single-precision FFTW 3.3.10. The diagnostic is offline. It neither opens a station device nor supplies the template to the live application.

```sh
a=_ref/satellites/AO-73/20270102-1043/strength
export AO73_OUT="$PWD/local-evidence/ao73-20270102/regenerated-strength"
"$a/reproduce.sh"
python3 "$a/verify.py" "$AO73_OUT"
```

[build.sh](build.sh) applies the archived JO-97 amendments to the RS-44 analog helper and adapts the public profile, dial and geometry to AO-73. The [native self-test](self-test.txt) checks noise subtraction and injected tones. [build-drift.sh](build-drift.sh) reuses that native reader and Hann FFT before the [trajectory calculation](drift.inc). Python only tabulates the produced power statistics and draws the graph. [sites.txt](sites.txt) lists capture paths relative to the pass web directory, station tags, assumed lag and any shorter exclusive receipt cutoff. The default exclusive cutoff for active measurements was 1798887385 UTC seconds. Inputs end on the last complete packet or ADPCM block before the cutoff. The separate constant-carrier comparison retains the previous 170 ms lag assumption at Fort Worth. The drift method uses 100 ms there.

The scripts restore split PCM in order and accept another archive root through `AO73_ARCHIVE`. Use a fresh output directory. [verify.py](verify.py) compares the saved data and graph byte for byte on the reference build, excluding only the leading input pathname in the fit files. FFT libraries and toolchain changes can affect floating-point output. The original capture paths in the fit files identify the measurement session. Preserve the archived measurements to compare future receiver and tracking changes with the same analog observations.

[Input fingerprints](inputs.tsv) cover the exact audio bytes, packet map through the first excluded receipt, and site geometry used here. This allows a later, longer recording to verify against the live measurements. The active capture cutoff was 10:56:25 UTC, about ten seconds beyond DATA. The late control uses additional samples through 10:56:50. Check an archived capture directly without recompiling by running the commands below.

```sh
python3 "$a/prefixes.py" "$a" "$a/../web" "$a/../orbit/stations" | cmp "$a/inputs.tsv" -
(cd "$a" && sha256sum --check pre-data.sha256)
```

The reproduction check used the original capture prefixes including split PCM restoration. It matched 49 complete files and 32 fit logs with the capture pathname excluded. The graph uses the archived bin estimates. Regenerated and scratch copies may be retired after verification. Keep the reference measurements, scripts and raw station recordings together for future acquisition, latency and filter comparisons.
