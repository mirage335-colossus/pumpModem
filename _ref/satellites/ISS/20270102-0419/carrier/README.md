# Independent ISS FM carrier survey

**North Texas shows an intermittent ridge following the predicted downlink before, during and after the station word.** This supports an active downlink. A carrier alone cannot identify who accessed the repeater, confirm a particular voice or prove delivery of a Matrix word. No speech was transcribed. The [separate tone study](../analysis/method.md) addresses the expected modulation.

## Fixed-dial observations

The Ntx trial uses Ntx2 on the web, not the earlier recording with a similar name. The [Ntx](Ntx.tsv), [OR](OR.tsv) and [OR2](OR2.tsv) tables use unchanged 48 kHz USB audio on 437.788 MHz. DATA ran from 04:32:37.376 to 04:32:57.856 UTC on January 2, 2027. The North Texas predicted carrier fell from approximately 17.83 to 16.01 kHz above the web dial. The [summary](summary.tsv) compares two equal-width models on the same full-band peaks.

| North Texas interval | Frames | Strong peaks | Best moving 100 Hz | Best fixed 100 Hz | Strong within ±250 Hz of prediction | Median core dB |
|---|---:|---:|---:|---:|---:|---:|
| Prior 20.48 s | 160 | 10 | 9 | 4 | 9 | 0.39 |
| DATA | 160 | 57 | 54 | 8 | 55 | 1.98 |
| Next 20.48 s | 160 | 26 | 19 | 6 | 22 | 0.84 |
| Remaining 96 s | 750 | 116 | 83 | 9 | 109 | 0.83 |

During DATA the median residual over 57 strong peaks was +106.95 Hz. Median absolute deviation from that median was 16.18 Hz, compared with 414.06 Hz for the raw peak frequencies. The first qualifying peak was at +0.448 s. There were 19 strong near-prediction peaks in the first 80 frames and 36 in the last 80. The FM core exceeded its background estimate by 3 dB in 12 then 38 frames. Median flank contrast rose from 0.11 to 0.71 dB. The brief fluctuations and delays of a web receiver cannot establish exactly when the repeater opened or whether another user contended for access.

Three second peaks cleared the same threshold during DATA at +15.680, +16.064 and +19.520 s. Their offsets from the predicted carrier were −1101, +1186 and +804 Hz. All were inside the modulation region. They do not form a sustained competing carrier. An alternate transmitter received through the same repeater could still share that single downlink.

Neither western site had a strong peak within ±250 Hz of the predicted carrier during DATA. OR had only one strong peak during DATA, +4.71 kHz away. The recurring 7.41–7.43 kHz line before and after DATA was roughly fixed relative to the web dial. OR2 had three strong peaks during DATA near 8.33 kHz. These align with intermittent peaks around 8.32–8.35 kHz, typically about 15 s apart before and after DATA. This fixed line approaches the falling prediction later in the capture. A few apparent coincidences there do not establish a moving signal.

## Measurement

* [survey.cpp](survey.cpp) uses fixed, nonoverlapping 128 ms Hann windows and a 12,288-point real FFT on 6,144 samples. The 3.90625 Hz bin spacing includes zero padding. The 1,510 frames start at DATA −56.320 s and stop at +136.960 s. Frame 0 starts at the committed UTC opening on the packet clock. UTC can differ from physical arrival by the receiver and network latency. Each full excerpt had 9,359,999 samples with continuous file offsets, nominal timing and no marked discontinuities.
* The predicted carrier uses column two of the site orbit, the unshifted FM frequency in column seven of the fresh geometry table. Linearly interpolate at the window midpoint, then subtract 437,788,000 Hz. No +900 Hz sideband shift, payload, fitted time or catalog frequency correction enters this test.
* Select the largest bin in 500–22,500 Hz without consulting the prediction. The second peak excludes ±100 Hz around the first. The independent near-peak column restricts the search to ±500 Hz from prediction and is not used to select the full-band peaks. Divide the median power per bin across the broad band by ln(2) as an approximate local-in-time white-noise reference. Peak values are dB over that reference. Core and flank values compare mean per-bin power in ±200 Hz and each of 300–1600 Hz either side of the prediction to the same reference. The skirt summary takes the median of the mean of the two flank dB values. Filtering, other signals, AGC and colored noise bias these contrasts. They are neither calibrated RF power nor modulation SNR.
* [summary.cpp](summary.cpp) selects peaks at least 13 dB above reference, a descriptive screen chosen after inspecting preliminary North Texas samples. It counts the largest set fitting anywhere within 100 Hz on either the received frequency or its residual from predicted Doppler. Both comparisons optimize the interval location. They are exploratory summaries, not significance tests. Counts represent detectable windows, not uninterrupted carrier duration or talk time. Missing medians are shown as nan.

## Reproduction

With the three raw trial folders regenerated using the study's replay instructions, run from repository root. Use a fresh output folder. [Input hashes](inputs.sha256) include the original working paths. The survey needs the FFTW single-precision runtime and a C++20 compiler.

```sh
S=local-evidence/iss-20270102
out=$(mktemp -d)
nice -n 12 bash "$S/carrier/survey.sh" "$S/trials" "$S/geometry" "$out"
for x in Ntx OR OR2 summary; do cmp "$out/$x.tsv" "$S/carrier/$x.tsv"; done
```

The archived survey ran with GCC 14.2, single-precision FFTW and double-precision frequency and power reductions, on the local Ryzen 5 PRO 5650U. The three-site run exited 0. A preliminary 90 s North Texas conversion used a slightly different packet-clock origin. Only final full-excerpt results are tabulated.
