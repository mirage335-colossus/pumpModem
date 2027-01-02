# SO-50 tone measurements and noise controls

On the 18:13:46.112 UTC Arkansas return, **the first 14.336 s were
much stronger than the next 3.072 s**. The strongest illustrated second
overstates the strength of the whole word by 5.11 dB. These measurements
refer to recorded web audio. They cannot give calibrated RF power,
receiver sensitivity or a satellite link margin.

## What the recording shows

The [18:07 study](../../20261229-1807/README.md) supplies a fitted
−3187.5 Hz carrier error and +64 ms delay. The [16:29 study](../../20261229-1629/README.md)
supplies −3265.625 and −3093.75 Hz with +56 ms in Arkansas, and −2906.25 Hz
with +96 ms for New York B. These are known-pattern diagnostics only.
The receiver receives the original dates, nominal tuning and public
calendars. The spectral comparisons use the original 640 scheduled
placements for each word.

The table gives the 18:07 A first upper sideband in unshifted Arkansas
USB audio, in a 112.5 Hz aperture. Each ratio pools **linear** power
over its interval. The final column substitutes each of the four
reference bands in turn to show sensitivity to local interference.

| Seconds since DATA | Holds | Excess / local background | Individual flank range |
|---|---:|---:|---:|
| 0–20.480 | 640 | +5.90 dB | +2.03 to +9.07 dB |
| 0–14.336 | 448 | +9.60 dB | +9.09 to +10.00 dB |
| 14.336–17.408 | 96 | Nonpositive | Nonpositive to −9.20 dB |
| 17.408–20.480 | 96 | +1.56 dB | −9.43 to +10.96 dB |
| Selected 7.168–8.192 | 32 | +11.01 dB | +10.30 to +11.95 dB |

Odd placements alone give +6.17 dB. Repeating the full pattern 28 s
later gives −11.41 dB. The 187.5 Hz aperture yields +3.48 dB for the
whole word. The crossing reported in the original study heavily affects
the lower flanks near the end. In the 96-hold fade the total target
power was 4.10 dB **below** the pooled reference. A nonpositive
noise-subtracted estimate cannot establish that no signal was present.

### Carrier and other sidebands

At the fitted carrier, first lower sideband, first upper sideband and
second upper sideband the full-word 112.5 Hz **total** aperture to local
flank ratios were +2.42, +1.88, +6.90 and +2.17 dB. The carrier ratio was
+3.14 dB even on the late control. The single-flank carrier and lower
sideband results vary greatly with interference. The second upper
sideband had about 10.3 dB less excess power than the first upper, with
nonpositive excess in its late control. FM produces additional sidebands
in normal operation. This measurement does not separate FM modulation,
voice filtering, RF distortion, other users, AGC or codec artifacts.

[Web sample checks](web.tsv) cover each 20.48 s word at its historical lag.
All four restored streams had peaks between 0.877 and 0.921 of full scale.
None reached 99% or either signed 16-bit rail. Power in a separate
approximately 5–6 kHz band varied by 0.81–1.17 dB across the 1.024 s
segments of each recording. Neither sample headroom nor that band can
rule out earlier limiting or establish AGC behavior. The one-sided
USB recordings lack the full RF spectrum, a calibrated gain history and
an independent measurement of the uplink. They cannot recover deviation,
transmitter clipping, FM sideband efficiency or total C/N₀.

### Earlier, partially filtered words

The 16:29 pass placed part of the wanted spectrum below the requested
80 Hz USB low cut. The archived constant 2.5 kHz allowance reproduces
the original Arkansas counts of 341 and 446. Following each logged dial
and the predicted slope changes A by 13 near-edge centers. Below, a
usable placement also requires the **entire target and all four flanks**
inside the 80–11500 Hz audio range. Missing tone power is never replaced.

| Word and site | Center in band / 640 | Usable at 112.5 Hz | Excess | Pattern 28 s later |
|---|---:|---:|---:|---:|
| Arkansas A | 354 | 116 | +0.97 dB | −11.08 dB |
| Arkansas B | 446 | 226 | +8.23 dB | Nonpositive |
| New York B | 555 | 323 | −3.33 dB | Nonpositive |

The surviving tones favor higher frequencies. These rows cannot estimate
full-word SNR. The late control applies its own instantaneous band mask.
The cancelled 18:07 B window has no transmitted DATA reference and belongs
to the [native negative checks](../results/trials.tsv).

## Matched noise on the complete return

[The original study](../../20261229-1807/sensitivity/README.md) used two
calendars and three paired noise seeds. Here the [same code](../../20261229-1807/sensitivity/noise.inc)
runs once per level on the 24 s lead tracked IF with seed 27607, before
four-calendar automatic replay. We keep the common 1/8 gain even in
the zero-added-noise control. The [floor checks and hashes](noise.txt)
show −54.706, −54.108 and −53.460 dB/Hz before, during and after DATA.
The smallest estimate sets the nominal rise using the archived
32 ms median-power method. Added noise covers all 152 s.

| Trial | Nominal floor rise | Measured flank rise in 112.5 Hz | Excess in 112.5 Hz | First 448 excess | Excess in 187.5 Hz |
|---|---:|---:|---:|---:|---:|
| AR24-n0 | 0 dB | 0 dB | +5.97 dB | +9.64 dB | +3.53 dB |
| AR24-n1 | 1 dB | 0.56 dB | +5.37 dB | +8.65 dB | +2.95 dB |
| AR24-n3 | 3 dB | 1.88 dB | +4.02 dB | +6.65 dB | +1.61 dB |

The [sample-difference check](check.txt) isolates added noise from the
matched control. Its mean flank power was within 1.1% of white-noise
expectation at both widths. The unpadded tracked input has the same
contrast as AR24-n0. The real-audio projection and nearest-bin placement
account for small differences from unshifted USB. Full-word excess fell
by 0.59 and 1.95 dB, compared with 0.99 and 2.99 dB in the first 448
holds. The existing interference contributes to the denominator.

The [current four-calendar runs](../results/trials.tsv) recovered word
1004 at ordinal 878207044 and completed five quiet slots at n0 and n1.
Their detector scores were 11.0125 and 9.8392 against 9.0151. At n3
the maximum statistic was 6.6295, with zero DATA and zero input gaps.
Thus this one recording tolerated the tested 0.59 dB loss in pooled
112.5 Hz excess. It failed with the tested 1.95 dB loss. Automatic
acquisition, time alignment and the structured fading all matter.
The two levels cannot locate a monotonic threshold or predict a success
rate. A 1 dB nominal disturbance also cannot establish 1 dB of RF reserve.

## Data and reproduction

[The native comparison](tones.cpp) uses the [same aperture functions](../../../ISS/20270102-0419/analysis/measure.cpp)
as the ISS measurements. A centered 28 ms Hann window in each 32 ms hold
is zero-padded to 3840 samples. FFTW uses single precision at 48 kHz.
The carrier is the supplied audio center plus 100 Hz, the local slope
and the dated residual. This undoes the SO-50 search center's +900 Hz FM
sideband and −1000 Hz placement. Round each target to the nearest 12.5 Hz
bin. Average equal-width flanks at ±187.5 and ±312.5 Hz. The wider flanks
partly overlap. Excess dB is 10 log10((target − flank) / flank). The
separate total ratio includes background in the numerator. A missing or
nonpositive excess is `nan`.

[Summary](summary.tsv) includes both widths, parity, twenty successive
32-hold groups `s0`–`s19`, the historical fade and the selected second.
The same interval names on other recordings indicate time indices only.
`-late` means +28 s, `-delta` is noisy minus n0 audio. [Placement powers](series.tsv.gz)
give the usable first upper sideband windows on the exact replay inputs.
Each sample index is the window start relative to its input. These are
mean-square values on the recording's own scale.

From the repository root, first follow [the replay instructions](../replay/REPRODUCE.md)
to produce a fresh `TRIALS` directory. Run these commands once there.
All executables and reconstructed samples remain in temporary storage.

```sh
set -eu
d=_ref/satellites/SO-50/20270102-replay/analysis
out=$(mktemp -d "$PWD/local-evidence/so50-measure.XXXXXXXX")
bash "$d/noise.sh" "$TRIALS" "$out"
bash "$d/run.sh" "$TRIALS" "$out"
python3 "$d/check.py" "$out" > "$out/check.txt"
for f in noise.txt check.txt summary.tsv web.tsv series.tsv.gz; do
    cmp "$out/$f" "$d/$f"
done
```

The five outputs matched byte for byte in a second local run. FFT and
random distribution implementations may change across environments.
