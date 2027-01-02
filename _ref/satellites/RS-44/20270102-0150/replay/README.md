# Decoding the January 2 recordings

The [ordinary GUI replays](../desktop/README.md) test the application. The separate [native test](harness.md) runs just the public 160-look calendar so the same noisy pass can be compared across sites and displacements. All decisions use the compiled receiver. The expected text, ordinal, tone list and measured offsets are absent from the replay input. The test compares decoded DATA against ordinal 878347131 and payload 1004 after acquisition. The [plan](../plan.md) predates transmission.

## Trial index

The [21 native trials](native-trials.tsv) include **13 exact completions**, **seven scored misses** and **one rejection before scoring**. Each row links by filename to its [original log](results/). These trials reuse the same recordings. The counts cannot estimate a delivery rate. The [three ordinary GUI outcomes](../desktop/status.tsv) are a separate check.

The original `word` or `none` assertions disagreed with six scored outcomes. Five `word` runs missed (New York, West Virginia, −3000 Hz added and raw noise at 0.52 and 1.0 RMS). The 0.26 RMS raw run returned the exact word despite its `none` assertion. The raw +6000 Hz mixer rejection has no detector score. `NA` means unavailable or inapplicable.

The table distinguishes a modeled RF displacement before filtering from a first-mixer change at the receiver. Added noise RMS precedes the common gain. The PCM hash identifies the **file** the harness opened. A noise test reusing a clean file adds noise inside the harness. A fixture with a noise suffix already contains the noise, so its log reports zero further addition. `receiver_s` comes from the native summary and `elapsed_s` from the timed command. Peak backlog and gap counts are the original receiver counters.

## Recorded downlink

| Original 435.622 MHz USB recording | Maximum detector score | Result |
|---|---:|---|
| [Loveland](results/LV-raw.log) | 12.7782 | 1004, complete |
| [NG5P, Arkansas](results/NG5P-raw.log) | 14.6417 | 1004, complete |
| [New York](results/NY-raw.log) | 5.2281 | No DATA |
| [West Virginia](results/WV-raw.log) | 5.4061 | No DATA |

The cutoff is 8.850935. Scores are unitless receiver statistics. Every positive trial in this directory returned one correct word at the same ordinal, one completion, `pass_end=1` and `no_room=1`. No detected DATA came from the two low passes in the east. New York set during the word. New Mexico had separate [disconnected segments](../web/README.md). No synthetic fill or concatenation was used.

[prepare.sh](prepare.sh) uses each site's packet map and fresh [geometry](../geometry/README.md). The nominal origin is the first percentile of receipt time less decoded sample duration. The builder assumes zero packet latency, zero clock correction and zero frequency correction. It uses the earlier [native converter](../../20270101-wideif/source/build_raw.cpp) with a [dated boundary](builder.patch). The Loveland prefix ends before Unix second 1798855700. The [result](results/LV-raw.build) spans 01:53:20 to nearly 02:08:05 UTC and contains 42,479,999 real samples at 48 kHz. Its predicted USB center moves from 17.28 to 3.03 kHz. A fixed wide web receiver provides this original recording. The IC-7100 tracking model below serves a different experiment.

The local predicted end includes 5-mile site uncertainty and a 3 s guard. The uncertainty must be at most 180 s. The word finished at 02:03:35.808 UTC. Loveland had 253.477 s left and NG5P had 315.811 s left until their qualified local ends. Neither had room for a second 491.52 s word. Replay continues past those boundaries. EOF alone does not qualify a message. The test reports one stream gap event even for these successes. The dated source resets across the end. Neither this counter nor network packet spacing proves lossless reception.

## Tracked Wide IF

Each displacement is added to the recorded RF **before** the response filter. Predicted Doppler keeps moving the modeled dial. The same dated dial and slew accompany all tracked cases. The receiver has the same ±3000 Hz residual range, zero prior and five calendars in the desktop input. There is no residual-specific retuning or additional historical replay inside any trial. The RF shift applies to the entire recorded spectrum. The actual [IF response measurement](../../../../interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/IF-response.csv) was taken at HF. The 12 kHz IF projection uses this magnitude response with idealized phase-continuous tracked tuning. It cannot measure UHF response, command latency, hardware retune transients, or how much of the recorded error came from the spacecraft.

| Added RF shift | Estimated total residual from minute fits | Score | Decision |
|---:|---:|---:|---|
| [−3000 Hz](results/LV--3000.log) | −3360 to −3336 Hz | 8.1342 | Miss |
| [−2640 Hz](results/LV--2640.log) | −3000 to −2976 Hz | 11.6903 | Complete |
| [−2500 Hz](results/LV--2500.log) | −2860 to −2836 Hz | 11.3511 | Complete |
| [0 Hz](results/LV-0.log) | −360 to −336 Hz | 12.4571 | Complete |
| [+2500 Hz](results/LV-2500.log) | +2140 to +2164 Hz | 10.2792 | Complete |
| [+3000 Hz](results/LV-3000.log) | +2640 to +2664 Hz | 11.5341 | Complete |
| [+3336 Hz](results/LV-3336.log) | +2976 to +3000 Hz | 10.5736 | Complete |

The original −3000 Hz trial failed its positive expectation. The [source fit](../analysis/LV2-fit.txt) showed why the two signs test different distances from zero. The additional −2640 and +3336 Hz trials targeted the two actual edges. For the follow-up cases, only the choice of source displacement used the diagnostic fit. The [negative edge in the desktop GUI](../desktop/LV--2640-gui.png) also completed. The tuning metadata and acquisition logic stayed identical. These observed points do not establish a continuous capture guarantee or statistical detection rate.

## Noise and negative controls

Noise uses seed 44909, one realization per setting. RMS is on the original float scale. Scaling the entire noisy signal by the same factor keeps the component ratio. The per-trial log specifies whether noise entered the harness directly or the already materialized files. These are paired sensitivity checks on one pass.

| Input | RMS added | Score | Result |
|---|---:|---:|---|
| [Original](results/LV-raw-n032.log) | 0.032 | 12.8318 | Complete |
| [Original](results/LV-raw-n065.log) | 0.065 | 12.5861 | Complete |
| [Original](results/LV-raw-n260.log) | 0.26 | 11.9797 | Complete, failed the predicted negative control |
| [Original, ×0.125](results/LV-raw-n520e.log) | 0.52 | 6.0725 | No DATA |
| [Original, ×0.125](results/LV-raw-n1000e.log) | 1.0 | 5.5089 | No DATA |
| [+3000 Hz](results/LV-3000-n065.log) | 0.065 | 11.5712 | Complete |
| [+3000 Hz, float](results/LV-3000-n260.log) | 0.26 | 11.7531 | Complete |
| [+3000 Hz, ×0.25](../desktop/LV-3000-n260q-gui.png) | 0.26 | GUI | `ab3pi`, complete |

For the [unscaled +3000 Hz float case](results/LV-3000-n260.build) 44,281 samples exceeded unit magnitude. [Half scale](results/LV-3000-n260half.build) still left two. The GUI used [quarter scale](results/LV-3000-n260q.build) with peak 0.579499 and no clipping. The [paired input measurement](../analysis/README.md#sensitivity-of-the-desktop-replay) found a 3.83 dB loss of tone SNR in both apertures. The [60 s clock error](results/LV-raw-clock.log) gave 6.0861 and no DATA. The [raw +6000 Hz first-mixer control](results/LV-raw-mixer.log) failed the physical band-edge guard before scoring. With a [centered tracked input](results/LV-0-mixer.log) the same mixer control reached the detector and scored 5.1936 with no DATA.

## What the repository reproduces

An offline check used a clean Git export from `554b829dabf07c90eb4d2bb0cf51d22284c10235` containing the original archive and closeout. The [repository input hashes](inputs-from-repository.sha256) cover the earlier recording tools, IF measurement, patches' base sources, local builder headers and related inputs outside this study directory. Check them from the repository root with `sha256sum -c _ref/satellites/RS-44/20270102-0150/replay/inputs-from-repository.sha256`. If a dependency later changes, the cited revision identifies its bytes. These are source and data identities, separate from the historical [built tools](tools.sha256).

Using the exported files and local C++ compiler, FFTW and Python, the check reproduced the packet inventory, ALSA report, all 13 analysis CSVs present at that revision, SNR summary, graph and matched IF report byte for byte. The audit also recovered [four early diagnostic series](../analysis/README.md#early-observations-and-interrupted-recordings). The three desktop cases matched all nine recorded hashes for the PCM files, tuning maps and public manifests. Both source patches yielded the recorded C++ source hashes. This checked the reconstruction from the saved orbit tables and keyed reference. It did not repeat the on-air event, rebuild the historical GUI or rerun the receiver decisions. The [desktop record](../desktop/README.md#receiver-and-isolation) explains the original executable requirement.

## Reproduce offline

Start at the repository root with an unused output area and the same compiler and libraries where possible. [Tool hashes](tools.sha256) and individual `.build` receipts identify the original artifacts. The harness build is in [harness.md](harness.md). The following is the Loveland example.

```sh
D=_ref/satellites/RS-44/20270102-0150
R=$D/replay
out=local-evidence/rs44-20270102
mkdir -p "$out"/{bin,replay}
patch -o "$out/replay/build_raw_live.cpp" \
  _ref/satellites/RS-44/20270101-wideif/source/build_raw.cpp < "$R/builder.patch"
c++ -std=c++20 -O3 -Wall -Wextra -Wpedantic -Itests -Iinclude -Isrc \
  "$out/replay/build_raw_live.cpp" src/search_fft.cpp -o "$out/replay/build_raw_live"
c++ -std=c++20 -O3 -ffp-contract=off -fno-fast-math "$R/noise.cpp" -o "$out/bin/noise"
for variant in raw 3000 -2640; do bash "$R/prepare.sh" LV "$variant"; done
"$out/bin/noise" "$out/trials/LV-3000" "$out/trials/LV-3000-n260q" .26 .25
bash "$R/check.sh" LV-raw 0 0 0 word
bash "$R/check.sh" LV-raw 0 60 0 none
```

The other sites are `NG5P`, `NY` and `WV`. The last four test arguments are mixer shift in Hz, timestamp shift in seconds, added RMS and expected decision. Use the logged expectation to reproduce the two failed predictions. For `n520e` and `n1000e`, apply [noise.cpp](noise.cpp) to the raw directory at gain 0.125 before checking with harness noise set to zero. Each output directory must be new. The `capture.tsv` and `session.txt` hashes should agree across all tracked displacements. PCM hashes and the desktop inputs are [recorded separately](../desktop/inputs.sha256). Gaussian samples can vary between C++ standard library implementations. Timings reflect simultaneous local work and do not qualify a real-time capacity ceiling.
