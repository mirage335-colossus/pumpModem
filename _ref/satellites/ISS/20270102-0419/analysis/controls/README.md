# Tone strength in the synthetic ISS controls

The weaker synthetic success measured **+0.70 dB** over local background
in 112.5 Hz. Its **−15.62 dB** broadband ratio includes the full filtered
FM signal and background across the IF. Those two measurements answer
different questions.

| Trial | Broadband dB | Excess in 112.5 Hz | Excess in 187.5 Hz | Added signal / same-bin background in 112.5 Hz |
|---|---:|---:|---:|---:|
| Center | −7.62 | +8.65 | +6.56 | +8.74 |
| Weaker | −15.62 | +0.70 | −1.31 | +0.74 |
| −2300 Hz | −6.97 | +8.65 | +6.52 | +8.38 |
| +2300 Hz | −8.81 | +8.78 | +6.65 | +8.92 |
| Faint miss | −49.62 | Nonpositive | Nonpositive | −33.26 |
| North Texas live, historical alignment | — | −0.95 | −2.24 | — |

All ratios are dB, pooled in linear power across 640 placements. The
[first four controls decoded](../../injection/README.md). The weaker
trial's successive 5.12 s quarters measured +0.95, −0.08, +1.04 and
+0.78 dB in 112.5 Hz. The [North Texas pattern](../README.md) gave
nonpositive excess, −6.38, −0.15 and +3.31 dB. Its strong finish left the
full word 1.65 dB below the weaker control at that width, or 0.93 dB
below it in 187.5 Hz. The live alignment failed the primary check.
The supplementary alignment uses prior timing and an offset fitted on
the first 480 placements. It cannot establish a native decode, the cause
of a miss or a receiver threshold. The sites, IF filtering, clocks, access
conditions, interference and time profiles differ.

## Paired measurement

[The comparison](compare.cpp) reads the exact padded inputs checked by
SHA-256. The [public generator](../reference.cpp) uses synthetic ordinal
878351611, separate from the live ordinal. At start frame 927743, every
32 ms hold gets a centered 28 ms Hann window with the [same power
estimator](../measure.cpp) used in the field study. The 12 kHz tracked IF
already includes the +900 Hz sideband reference. Each tone adds its
scheduled offset and the trial displacement. The injection's segment
tracking residual stays within 1.38 Hz, so every nearest 12.5 Hz bin
is unchanged. No time or frequency is searched in these controls.

For each aperture, excess is 10 log10((target − flank) / flank). The
flank is the mean of equal apertures at ±187.5 and ±312.5 Hz. Wider
flanks partially overlap. Nonpositive excess is marked `nan` in
[the table](results.tsv). Quarter 0 spans all 640 holds. Quarters
1–4 each span 160 holds. Powers are mean square in the input's own units.
`wrong_ratio_db` measures total power divided by its own local flanks
500 Hz away in the other half of the 16-tone grid. `bg_ratio_db` gives
the target / flank ratio of the padded background alone.

Subtracting half the original Oregon samples from each mixed input
isolates the filtered addition to float rounding. This includes modeled
uplink noise and unwanted sidebands. The full-word added power in the
flanks was at least 26.58 dB below the independent background there in
112.5 Hz, and 18.64 dB below it in 187.5 Hz. Thus self-masking is small
in these controls. The background alone varied from −0.16 to +0.33 dB
in full-word target / flank ratio at 112.5 Hz. Background structure
and signal cross terms remain in the observed excess. Even the faint
miss yielded apparent excess in two quarters. No independent same-time
background exists for the live signal. [Peak and RMS checks](check.txt)
cover all five padded trials. None exceeded 0.556 full scale.

## Reproduction

From the repository root, use the regenerated trials from the
[injection procedure](../../injection/README.md) and its
`ISS_INJECTION_WORK` environment variable.

```sh
a=_ref/satellites/ISS/20270102-0419/analysis
out=$(mktemp -d "$PWD/local-evidence/iss-tone-check.XXXXXXXX")
ISS_OUT="$out" bash "$a/build.sh"
bash "$a/controls/run.sh" "$ISS_INJECTION_WORK/trials" "$out/work/reference" "$out"
cmp "$out/results.tsv" "$a/controls/results.tsv"
cmp "$out/check.txt" "$a/controls/check.txt"
```
