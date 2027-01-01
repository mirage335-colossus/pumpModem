# What the Alamogordo IF contained

**The strongest spectral line in all 28 previously productive fields fell
1,051–1,094 Hz above the nominal 12 kHz IF.** The median displacement was
+1,077.8 Hz. This was the maximum over **5–19 kHz**, without using a
predicted carrier or decoding any data. The [nominal GUI mixer](../../../../../src/gui/tunnel/packet_carrier.cpp)
would put that line at 1,601–1,644 Hz. Its [USB projection](../../../../../src/tunnel/sonate_projection.cpp)
looks for a carrier at 350–750 Hz and also tries 550 Hz. Both miss this line.
That explains a concrete acquisition mismatch in the original GUI.
The [later raw-IF receiver](../../../../../docs/satellite-tunnel.md#replay-a-recorded-sonate-2-pass)
acquires directly from the recorded band. The [desktop replays](../replay/README.md#later-desktop-replays-of-wide-if)
show the page outcomes. The spectrum by itself cannot establish a decode.

This is a measurement of a web receiver's output. It does not identify
the spacecraft frequency error, the SDR oscillator error, or the delay
between a dial command and its effect. [Original packet times and commands](../web/nm/SONATEdeck-rtl2-01.tsv)
came from the web client. The receiver itself was already following Doppler.

## Comparison across the pass

The [96 rows](spectrum.tsv) use the same 480 ms at 1.50–1.98 s after every
public key and an off-time check at 3.00–3.48 s. The groups come from the
[earlier Alamogordo FM-D result](../field-timeline.tsv), joined after
measurement. A strong field had at least one selected Rapid lane after
fitting. Other played fields include both weak replies and possible absences.
The 32 quiet keys were intentional. This grouping is retrospective and
cannot validate a new receiver on unseen passes.

| Group | Keys | Median line level (dB) | Lower / upper (dB) | Median paired correlation, 480 ms / 80 ms |
| --- | ---: | ---: | ---: | ---: |
| Strong | 28 | 38.42 | 9.41 / 9.19 | 0.220 / 0.414 |
| Other played | 36 | 23.83 | 1.85 / 1.49 | 0.022 / 0.045 |
| Quiet | 32 | 8.65 | 1.05 / 0.80 | 0.003 / −0.005 |

* The line in the table is the maximum at +900 to +1,250 Hz relative to
  IF, an exploratory band chosen after inspecting the recording. On all 28
  strong keys it coincided with the broad maximum. A narrow peak alone is
  ambiguous. In all 32 quiet windows, the broad maximum followed another
  line moving from −958 to +5,795 Hz. Adding the commanded dial and 12 kHz
  to each quiet offset gives 145,827,560 Hz within −27 to +43 Hz. This is
  consistent with a nearly fixed interfering signal or a receiver artifact.
  Its origin is unknown.
* The second line crossed the region of interest during the five-field
  gap. At slot 53 it was +1,011 Hz and at quiet slot 54 it was +1,153 Hz.
  A peak over 20 dB occurred on 28/28 strong, 21/36 other and 1/32 quiet
  keys and 3/96 off-time controls. Requiring 80 ms paired correlation
  above 0.10 as well left 28, 12, 0 and 0 respectively. These illustrative
  cuts were inspected on the same pass. They do not count verified replies
  or establish a reason for the gap.
* On the strong keys, the median paired lower-minus-upper level was +0.18 dB.
  The median fraction of the two measured sidebands falling inside the
  nominal +500 to +2,800 Hz aperture was 29.5%. For example, at slot 67
  the peak was +1,078.9 Hz. Relative to 12 kHz the first-order components
  around it would lie near −1,121, −121, +2,279 and +3,279 Hz. Only one
  nominal tone center lies in that aperture. The raw overlap includes noise
  and ignores filter skirts, conversion, phase and detector weighting.
  It cannot be read as a sensitivity loss in dB.
* The six local peaks spanned 8.1–23.4 Hz per strong key, median 13.6 Hz.
  The median span was 14.3 Hz for the 16 windows with a dial change and
  12.1 Hz for the other 12. Median fixed-line coherence was 0.372.
  The 80 ms correlation exceeded the 480 ms value on 26 of 28 keys.
  This supports checking a time-varying phase reference and both sidebands.
  Finite spectral resolution, modulation, noise and selecting a fresh peak
  in each short window can also affect these statistics. They do not measure
  oscillator stability in isolation.

## What the columns measure

The [native diagnostic](spectrum.cpp) uses the project's FP32 FFT with a
periodic Hann window and 65,536 points. Grid spacing is 0.732 Hz. Independent
resolution is limited by the record length, about 2.08 Hz or 12.5 Hz before
Hann broadening. Powers are accumulated in double. Frequency columns are
offsets from 12 kHz except for the commanded `dial_hz` at window midpoint
and the signed change `dial_delta_hz` from first to last sample. The
[full-window clock](../replay/NM.map.tsv) selects the packet by cumulative
ADPCM cursor, starting at unpacked sample 20,215,892. The sample number is
a timeline estimate. It cannot establish tuning latency.

* `global_hz` and `peak_hz` locate the broad and exploratory maxima.
  `sweep_hz` is the maximum within 100 Hz of the apparent fixed line.
  Levels in dB compare power per bin to mean power per bin 6.8–9.1 kHz on
  either side of the exploratory peak. This guard is subject to web-radio
  filtering. The levels are neither calibrated SNR nor noise-subtracted.
* `lower_db` and `upper_db` span 500–2,800 Hz each side of that peak.
  `tone1200_db` and `tone2200_db` use ±200 Hz about each offset on both
  sides. Exclude any mirrored pair with either bin within 180 Hz of the
  apparent fixed line predicted from the commanded dial. Peak searches
  remain unmasked. `lower_share` and `upper_share` use total power within
  ±4 kHz of the peak with that same exclusion. `rms_width_hz` is the RMS
  frequency offset in that band, including noise. `nominal_share` divides
  the aperture overlap by measured lower plus upper power.
* `first_hz`, `last_hz` and `range_hz` use the first, last and max-minus-min
  of six consecutive 80 ms peaks searched within ±90 Hz of the 480 ms
  peak. `coherence` is squared magnitude of the phase-aligned sum of six
  complex coefficients at the common 480 ms peak, divided by six times
  the sum of six individual peak powers. Alignment accounts only for the
  windows' start indices.
* For small phase modulation, expanding `exp(iφ) ≈ 1 + iφ` gives opposite
  conjugate sidebands after removing the carrier phase. For each mirrored pair
  L, U and peak C, sum `−2 Re[L U exp(−2i arg C)]` and divide by summed
  `|L|² + |U|²`. This signed score favors that symmetry. `anti480` uses the
  full window. `anti80` pools numerators and denominators across the six
  local peaks. It can be smaller under large modulation or low SNR.
  `off_` columns repeat the corresponding diagnostics at the later time.

## Reproduction

From the repository root, follow the [replay preparation](../replay/README.md#reproduce-the-inputs)
through generation of the four GUI input pairs and verification of
[their hashes](../replay/inputs.sha256). Use the same scratch directory.
This run used GCC 14.2.0 on Linux x86-64 and one CPU thread.

```sh
r=_ref/satellites/SONATE-2/20270101-1105
c++ -std=c++20 -O2 -Iinclude -Isrc "$r/receiver/spectrum.cpp" \
  build/dev/libdatapump_fft.a -o "$scratch/spectrum"
"$scratch/spectrum" "$scratch/Alamogordo-IF/capture.f32le" \
  "$r/web/nm/SONATEdeck-rtl2-01.tsv" "$r/field-timeline.tsv" > "$scratch/spectrum.tsv"
cmp "$scratch/spectrum.tsv" "$r/receiver/spectrum.tsv"
```

The table is retained to distinguish frequency and aperture effects from
operational decoding. Its labels, peaks and phase statistics never supply
receiver decisions. Discard generated copies after comparison.
