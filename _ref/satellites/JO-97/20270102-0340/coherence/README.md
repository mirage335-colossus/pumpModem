# Virginia tracking IF phase check

**The early tracked replay retained the original web signal's phase.** The
raw trial decoded at 10.4342 against 8.9462. The zero-displacement tracked
trial missed at 6.0646. In five checked frequency bands, the weakest
raw-to-tracked coherent correlation was 0.99999925 for that projection.
This weighs against a timing slip, reversed frequency translation or loss
of phase at dial changes. The [flat IF controls](flat.md) then recovered the word on both
excerpts with the same moving dial and closed the full recording at the
qualified local pass end. The changes in modeled gain mattered here.
The monitor checks phase consistency of a modeled projection. It cannot
establish physical IC-7100 behavior or identify which receiver decision
caused the difference.

## Reproduce the early excerpt

Use a little-endian host with Clang REPL 19. From the repository root,
set `study` to the directory containing this study's replay, geometry
and coherence files. Supply the paired VA audio and timestamp table.
The command below assumes the original working layout. If using the
archived web recording, change `audio` to its archived path. The
same-stem `.tsv` must be alongside it.

```sh
set -euo pipefail
study=local-evidence/jo97-20270102
audio="$study/east/JO97-20270102-VA-1.adpcm"
export JO97_WORK=local-evidence/jo97-20270102/coherence-reproduction
export JO97_GEOMETRY="$study/geometry"
mkdir -p "$JO97_WORK/replay"
cp "$study"/replay/{prepare.sh,build.sh,builder.patch,session.txt} "$JO97_WORK/replay/"
bash "$JO97_WORK/replay/build.sh"
for shift in raw 0 5350 -1620; do
    bash "$JO97_WORK/replay/prepare.sh" VA "$audio" 1798861840 1798862179 1798862188 "$shift"
done
bash "$study/coherence/check.sh" "$JO97_WORK/trials" | diff -u "$study/coherence/observed.txt" -
```

For the existing early capture directories, only the following is needed.

```sh
bash "$study/coherence/check.sh" "$study/early/trials" | diff -u "$study/coherence/observed.txt" -
```

The check verifies all eight input hashes from the original conversion
receipts first. The native probe assumes exactly those trusted inputs.
Its C++ tokens match the original in-memory calculation, with whitespace
added for readability. [Original measurements](observed.txt) include
all 24 results. Different math libraries may change the last printed
digits. The early cutoff matters. A longer prefix moved the packet
origin estimate by 1.5 ms and the first source frame by 71 samples.

## Interpretation

For each full 2,400-sample row, a periodic Hann window gives one complex
Fourier coefficient X at the raw predicted USB center plus a specified
offset and Y at the tracked center plus that offset and the modeled
displacement. The five offsets span −2,700 to −1,000 Hz about the
predicted return. They probe the translated web audio, including noise.
They are independent of decoded text and never enter the receiver.

The phase difference φ integrates the signed center change plus modeled
displacement at 48 kHz. Initialization includes the 2,048-sample filter
preroll and the 12 kHz carrier at the absolute first source frame. The
reported complex correlation sums Y × conjugate(X) × exp(−iφ) and divides
by the geometric mean of the two summed powers. The output gives its
magnitude and angle, the power ratio in dB, and a count of negative
phase-corrected dot products. The last short row advances the phase
without contributing to the 6,779 full-row correlations.

| Added RF displacement | Minimum correlation across five offsets | Gain at −1,900 Hz | Correlation during dial changes at −1,900 Hz |
| ---: | ---: | ---: | ---: |
| 0 Hz | 0.99999925 | +0.956 dB | 0.99999986 |
| +5,350 Hz | 0.99999631 | −2.497 dB | 0.99999712 |
| −1,620 Hz | 0.99999845 | +1.467 dB | 0.99999845 |

The change subset contains the first full row and each subsequent full
row with a changed translation, totaling 3,896. All 24 aggregate
checks had zero negative dot products. The raw and zero-shift maps
agreed apart from the two frequency columns. Across all 6,780 rows,
the integrated frequency difference matched the rounded site-orbit
dial with zero residual cycles in the metadata audit. The
[paired SNR method](../if-snr/README.md) separately measured +5.126
and +5.144 dB for raw and zero-shift in the 20 Hz apertures on 1,583
windows. These aggregate results allow brief disturbances and do not
imply equivalent detector scores.
