# Fort Worth and Alamogordo receiving the same AO-73 transmissions

**Alamogordo's measured Matrix signal-to-noise ratio exceeded Fort Worth's by
11.52 dB on 28 December and 12.03 dB on 2 January.** These comparisons use
each pass's own bandwidth and common tone schedule. A persistent difference
between the two receive paths is a much stronger explanation of this gap
than a change affecting only the shared uplink or the relay's total output.
The result also makes the assumed Fort Worth receiving station a leading
place to look for the [January forecast discrepancy](../20270102-1043/margins/README.md).

Both observers received the same signal from the same spacecraft at nearly
the same time. A weak uplink, low common relay gain or the changed Cedar Park
antenna can lower both signals. On their own these do not explain one
receiver repeatedly measuring much better SNR. A different satellite antenna
response in the two directions, polarization, local noise or obstructions,
ground antenna patterns, interference, receiver filtering, gain control and
tracking errors can all produce a difference. These measurements cannot tell
how much arose from an unusually favorable Alamogordo installation, poor
Fort Worth reception, or a combination. They do not establish a hardware fault.

## The same receivers on two passes

| UTC date and selection | Analysis width | Fort Worth | Alamogordo | NM advantage |
|---|---:|---:|---:|---:|
| 2026-12-28, 22:22:15.552, all 96 DATA tones | 100 Hz | +3.62 dB | +15.14 dB | 11.52 dB |
| 2027-01-02, NM3, 42 shared visits | 48 Hz | +2.12 dB | +12.37 dB | 10.26 dB |
| 2027-01-02, NM4, 42 shared visits | 48 Hz | +2.04 dB | +15.56 dB | 13.52 dB |
| 2027-01-02, NM5, 82 shared visits | 48 Hz | +1.59 dB | +13.09 dB | 11.50 dB |
| 2027-01-02, all 166 shared visits | 48 Hz | +1.84 dB | +13.87 dB | 12.03 dB |

Differences use unrounded values. The last four rows describe one pass.
The public receivers were Ham Encounters in Fort Worth and KD5OH in
Alamogordo. See [December acquisition](../../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/captures/SDR-method.md)
and the [January Texas](../20270102-1043/web/texas/README.md) and
[western station records](../20270102-1043/web/west/station-data.tsv).
The receivers supplied PCM and ADPCM respectively, at 48 ksample/s.
A constant scale cancels in each local signal-to-noise ratio. The recordings
retain any time-varying gain, interference and bandwidth limitations. Compare
the two receivers within each row. The short December word and long January
word have different durations, settings, measurement bandwidths and processing.

### December control and measurement

The nominal 35 W opening had corroborating Matrix and Morse patterns at
both sites. The [original Fort Worth receiver log](../../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/analysis/margin-live-1798496535.552-FW-1325.native.log)
fixes the prefix at 27,887,900 samples, first UTC 1798496006.5461, residual
+1,325 Hz and first tested correction +32 ms. The new [offline input patch](dec28-fw.patch)
applies those fixed inputs to the [existing spectrometry method](../../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/comparison/data-method.md).
No offset or power was optimized on these new measurements.

The current Auto calendar produced a different schedule for that historical
waveform. The first control failed at the first tone (−437.5 Hz versus the
archived +625 Hz) and returned −2.82 dB for the known strong NM case. Discard
that comparison. The [historical field profile](../../../../tests/test_matrix_satellite_recordings.cpp)
reproduced all four [original NM summaries](../../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/comparison/data-snr.csv)
and all 384 per-tone measurements byte for byte before measuring Fort Worth.

The [Fort Worth summary](fw-snr.csv) and [96 tone rows](fw-tones.csv)
use the central 28 ms of each 32 ms tone. With alternate ±500 Hz background
bands the gap was 10.87 dB. Moving both analyses 4 ms earlier or later gave
11.71 and 11.40 dB. The four Fort Worth off-time raw contrasts ranged from
−0.67 to +0.21 dB, compared with +5.19 dB on time before noise subtraction.
The [Morse ID](../../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/comparison/cw-sensitivity.md)
also favored NM by about 7.7–8.1 dB, depending on packet-clock estimate.
At DATA opening, [slant ranges](../../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/analysis/margin-live-events.csv)
were 574 km to Fort Worth and 875 km to Alamogordo. Fort Worth saw the spacecraft at
72.7° elevation, where a vertical may have substantial loss.

### January time, bandwidth and geometry checks

[Matched rows](matched.tsv) use the [archived frequency fits and raw window powers](../20270102-1043/strength/README.md).
The comparison takes every valid observation of a shared visit in each
receiver and uses [the existing pooling calculation](../20270102-1043/strength/pooled.py).
Add signal-plus-noise and local background powers separately in linear
units and compute `10 log10((sum(C) − sum(N)) / sum(N))` for each station.
Individual negative excesses stay in the sums. Sessions NM3, NM4 and NM5
contain disjoint sets of visits within index spans 4–55, 74–121 and 141–223.
Fifty-eight of 224 visits lack a usable New Mexico measurement. Pooling
powers across the measured visits gives no information about those gaps.
No audio was joined or padded, and there is no claim of a full January
message decode or a measured additional decoding margin at Alamogordo.

* At 48 Hz, 152 visits had greater positive signal-to-noise ratio at NM,
  13 at FW and one had nonpositive excess at both. They are correlated
  observations of one word. The measured advantage was 10.78 dB at 20 Hz.
* Restricting each measurement to a unique matching window from the same
  visit within 62.5 ms of estimated time gave 839 pairs over all 166 visits
  and a **12.03 dB** gap. This checks unequal window counts. The receiver
  network latencies remain uncertain.
* Using the earlier, slower frequency fit gave 12.50 dB. Requiring at least
  four windows per site and agreement between the two fine tracks within
  12 Hz on every valid window left 118 visits and 11.53 dB. This restricted
  subset checks sensitivity to tracking and does not replace the full set.
* At all 166 visit midpoints the spacecraft was farther from Alamogordo.
  For constant directional power and noise, averaging inverse squared ranges
  at these midpoints favors **Fort Worth by 4.05 dB**. The [native planner](../20270102-1043/margins/planner/README.md)
  with typical receive noise and assumed verticals favors **Fort Worth by
  1.22 dB**. The [model table](model-visits.tsv) uses five equally spaced midpoint
  samples per 1.28 s visit.
  Averaging them in linear units reproduces all 28 archived Fort Worth
  10.24 s bins within rounding. On the 127 visits where this model favored
  Fort Worth, the recorded advantage still went to NM by **11.24 dB**.
  The comparison is sensitive to actual receive patterns, which are unknown.
* On the same 166 visits, adding `10 log10(48)` to the audio estimates
  gives apparent C/N₀ of 18.66 and 30.68 dB-Hz for FW and NM. Model means
  are 29.24 and 28.02 dB-Hz respectively. The corresponding differences are
  −10.58 and +2.66 dB. These are approximate comparisons of different
  estimators. The earlier 8.5 dB Fort Worth discrepancy used a wider
  measurement and an integrated 224-visit model. It is not an additional
  loss to add to the site difference.

## Other comparisons and the scope of the conclusion

* On [28 December in the morning](../../../satellite/Astra-6.3/measurements/ao73-matrix-20261228/README.md)
  Highland completed the second word after alignment. Fort Worth and
  Alamogordo both missed. On [29 December](../../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/README.md#ao-73)
  Highland's wide receiver completed two words after clock correction.
  Fort Worth and Highland's narrow receiver did not. Geometry, alignment
  and filtering complicate comparisons based on decodes alone.
* In the [28 December evening sweep](../../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/analysis/margin-live-report.md)
  NM completed 35, 17.5 and 8.75 W words. FW had a pattern, a weaker
  candidate and no verified return respectively. Only the first had a
  sufficiently corroborated alignment at both sites for this SNR comparison.
* On [31 December](../20261231-1107/README.md) Fort Worth recovered the
  payload while North Texas did not. NM supplied no comparison. On 2 January
  Fort Worth outperformed Loveland on full-word SNR and [GUI replay](../20270102-1043/desktop/README.md).
  Fort Worth was not the weakest station overall.
* A [brief near-peak fade shared across sites](../20270102-1043/margins/sites/README.md)
  can coexist with this persistent relative difference. The low added-noise
  tolerance remains valid for the Fort Worth recording. Avoid treating its
  shortfall as a universal AO-73 relay or ground TX penalty. No scheduler
  settings, radio controls or application code changed.

## Reproduction

From the repository root with the established `build/dev` satellite libraries
and native audio objects, GCC 14.2, Ninja, zstd, FFTW3f, ALSA and Python 3,
run the following with an unused scratch path.

```sh
d=_ref/satellites/AO-73/receiver-comparison
bash "$d/reproduce.sh" local-evidence/ao73-receivers-check
```

[The offline procedure](reproduce.sh) verifies the source manifests and raw
PCM digest, rebuilds the native probes and checks the retained CSV and TSV
results. [jan2.py](jan2.py) aggregates existing measurements only. It
requires no new predictions or radio. Numerical checks refer to the local
x86-64 Linux build at revision `81ca4c95`. Discard the generated scratch
directory after verification. To check the retained [manifest](SHA256SUMS),
run `(cd "$d" && sha256sum -c --quiet SHA256SUMS)`. Retain these observations alongside the original
archives to qualify future receive-path assumptions.
