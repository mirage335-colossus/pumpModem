# SONATE-2 reception and noise tolerance

The clearest result is the **1 January 2027, 23:43 UTC** pass at the Round Rock Public Library parking deck. The ordinary GUI verified the station's own `ab3pi` echoes through the IC-7100. Across 23 independently reported relays the estimated downlink signal-to-noise ratio in the recorded 6–18 kHz IF was **+5.98 dB pooled**, with a **+7.27 dB median** per field. Individual fields varied substantially. A [native replay with added noise](#noise-tolerance-of-the-local-recording) still verified at a pooled estimate of **−11.17 dB**, a 17.14 dB reduction under this measurement model. The sensitivity to which fields and noise reference are used is quantified below.

These measurements apply to **Satellite Tunnel**. SONATE-2 DP0SNX uses the 145.825 MHz APRS channel in both directions. It accepts an AX.25 packet and regenerates Bell 202 AFSK on a new FM transmission. The regenerated carrier, receiver noise, filtering and deviation differ from the uplink. A received packet establishes a successful uplink but cannot measure the spacecraft's input SNR or the station's uplink margin. The same numbers cannot be assigned to a [linear transponder or a voice repeater carrying Matrix Modem FSK](../../../docs/satellite-tunnel-waveforms.md#the-relay-determines-which-waveform-survives).

## Live station and remote evidence

The [23:43 field record](../SONATE-2/20270101-2343/README.md) shows a predicted 45.38° peak. In the 23:43:38–23:50:02 UTC window the GUI played 64 Rapid fields at four-second opportunities, leaving 32 intentional quiet slots. Each 96-character field carries four protected byte positions. The GUI [verified](../SONATE-2/20270101-2343/station/station-result.png) at 23:46:44.621, with 114 strong Rapid positions by the end, zero strong hits on 128 controls and 150 distinct positions sent. The [station journal](../SONATE-2/20270101-2343/station/pass-1798847014828474-0/events.log) forecast 89 usable positions for a 54-position page. The integrity check of the public unsigned message is the delivery criterion. Confidence counts are informative but can be wrong.

The [gateway comparison](../SONATE-2/20270101-2343/gateway.md) matched all 2,208 information bytes in 23 distinct AB3PI reports via DP0SNX*. That is evidence for at least 23 of 64 played uplinks. Other returns could have escaped the reporting gateway. The 23 keys select a subset for measurement **after** decoding. They do not select the replay input. The local IF dial spanned 145,821,493–145,828,513 Hz. The 29 paired detections were +101.97 to +116.43 Hz from their tracked dials, median +106.95 Hz. This measured residual does not establish multi-kHz tolerance. The [separate web streams](../SONATE-2/20270101-2343/web/README.md) establish coverage only here.

## Measuring the recorded downlink

[Per-key powers](sonate/fields.tsv) use the same **+1.50 to +1.98 s** interval at each of the [96 scheduled keys](../SONATE-2/20270101-2343/field-timeline.tsv). This is the [earlier spectral study's interval](../SONATE-2/20270101-1105/receiver/spectrum.md#comparison-across-the-pass). [Native measurement](sonate/window_power.cpp) anchors each uninterrupted recording run to its first UTC, follows contiguous sample offsets, and rejects missing or multiply covered windows. It uses the [native FFT](../../../src/search_fft.hpp) in 89 overlapping 512-sample periodic Hann segments at 48 kHz, 256 samples apart. The one-sided, window-energy-normalized powers use half weight on the 6 and 18 kHz endpoints. This matches the nominal [12 kHz IF search band](../../../include/datapump/tunnel/sonate_projection.hpp), including the FM carrier and modulation. The decoder's narrower and time-dependent scoring has a different bandwidth.

* **Background.** Of the 32 scheduled quiet keys, [slot 42](../SONATE-2/20270101-2343/PASS.md#unexpected-reply-in-a-quiet-slot) contains a separately verified W0JW-6 packet. It stays in the replay and the measurements but is excluded from the 31 reference windows. Their median full-band mean square was 0.000889605 in sample units. During gateway-reported fields, median band power was 3.42 dB above that quiet median, yet combined 6–8 and 16–18 kHz edge power fell 4.57 dB relative to its own quiet median. A single static floor would miss this change. Gain control could contribute, but no gain trace isolates the cause.
* **Estimate.** For band power `P` and combined simultaneous edge power `E`, estimate in-band noise `N = E × median_quiet(P/E)`. The multiplier was 3.86765. The ratio accounts for the observed noise shape in the IF. The quiet residual `10 log10(P/N)` spanned −0.13 to +0.10 dB from the 10th to 90th percentile. Signal excess is `P − N`. Pool in linear power as `10 log10[Σ(P − N) / ΣN]` over equal durations. Keep negative excess in the sum. A dash in a per-field dB column means nonpositive excess.
* **Selection.** For 23 reported relays, the 10th–90th percentile was +1.12 to +10.51 dB and the median +7.27 dB. Pooling **all 64 played windows**, including silent or unreported replies, gives only **+0.08 dB**. This mixes reception strength with the occurrence of a reply. The full decoder sees all recorded windows, including the quiet keys. It never uses the gateway subset.
* **Uncertainty.** [Alternative noise references](sonate/sensitivity.tsv) using the low side only, high side only or outermost 1 kHz per side gave +5.93 to +6.10 dB pooled on reported relays. Holding the quiet median fixed instead gives +0.32 dB. That discrepancy is larger than the spread among concurrent edge choices. Modulation leakage, other traffic and gain or noise-shape changes can bias the estimate. The middle 80% ranges describe this pass, without an independence assumption or confidence claim.

## Noise tolerance of the local recording

The [impairment](sonate/if_control.cpp) adds one fixed real white Gaussian draw scaled to several strengths. A setting `D` means added variance `mean(x²) × 10^(D/10)` relative to the whole original 48 kHz recording including noise and inactive times. The noise-only control replaces the signal at equal original RMS. Seed 7343, all 10,220,832 samples, the original [map](../SONATE-2/20270101-2343/station/pass-1798847014828474-0/capture.tsv), 67 gaps, tracked tuning and all profile choices remain matched. This is a post-ADC stress test. It cannot recreate the hardware's response to changing RF levels.

Each case ran a fresh [native caller](../SONATE-2/20270101-1105/receiver/compare.cpp) of the GUI's [Auto Replay pass handler](../../../src/gui/tunnel/pass_replay.cpp). Only the audio and map were supplied. We required exactly one Rapid delivery of hex `6162337069`, UTC 1798847014, unsigned, with no other deliveries. Only the clean original was received live. The degraded trials did not drive a GUI window.

The [replay table](sonate/replay.tsv) reports paired changes `10 log10(P_variant/P_clean)` measured directly at each reference quiet key. The pooled SNR change in the [model table](sonate/sensitivity.tsv) adds the actual in-band noise-only power scaled by `10^(D/10)` to the original estimated noise of each reported field. It keeps the original estimated signal excess fixed. This avoids interpreting an accidental cross-term from one noise draw as signal. Median changes on quiet keys and modeled loss during reported replies differ because the baseline background levels differ.

| Added power setting | Measured quiet-band change, median [P10, P90] dB | Estimated pooled SNR loss, dB | Estimated remaining SNR, dB | Strong Rapid | Verified |
|---|---:|---:|---:|---:|---|
| Original | 0 | 0 | +5.98 | 114 | Yes |
| +6 dB | +5.67 [5.51, 5.80] | 8.69 | −2.71 | 115 | Yes |
| +12 dB | +10.69 [10.50, 10.84] | 14.23 | −8.25 | 100 | Yes |
| +15 dB | +13.51 [13.30, 13.66] | 17.14 | −11.17 | 66 | Yes |
| +18 dB | +16.41 [16.19, 16.56] | 20.10 | −14.12 | 7 | No |
| Noise alone | −1.70 [−1.92, −1.54] | — | — | 0 | No |

The +15 dB point was the sole midpoint added after +12 passed and +18 failed. Alternate simultaneous edge estimates put that successful case at 17.11–17.24 dB pooled loss, versus 13.48 dB under a constant quiet background. Including all 64 played windows gave 14.75 dB loss. The [noise-only result](sonate/replay.tsv) had 54 strong **Sensitive** positions without verification. Rapid even gained one strong position at +6. These counts do not vary monotonically with quality. This is a single waveform and a single paired noise realization. A successful point and a failed point do not establish a reliability threshold or a universal reserve.

The float input was left unclipped. Four samples at +15 and 3,169 at +18 exceeded unit magnitude, with peaks 1.081 and 1.537, within the [software projector's input limit](../../../src/gui/tunnel/packet_carrier.cpp). All lower settings stayed below one. A physical ADC at those exact levels could clip. The resulting change in AGC, amplitude, interference and available noise density is unknown.

## What earlier experiments add

The first three times below are approximate UTC peaks. Other times identify the start of a scheduled pass. The fields, receiver revisions and power references changed between experiments.

| UTC, station and source | Actual result and what its dB values mean |
|---|---|
| [29 Dec 2026, 10:16 and 11:47, Cedar Park](../SONATE-2/README.md#what-happened-at-cedar-park) | Twenty 256-byte exchanges yielded no local stripe and a gateway reported 17 sync characters. In a separate [length trial](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/lengths/README.md), 59 exchanges over 11 lengths yielded 25 correct positions after combining sites. No complete page. |
| [29 Dec, 22:55, Cedar Park](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/scheduled96/field.md#noise-added-to-the-recording) | The live receiver recovered 31 new repair bytes over 96 scheduled 96-character fields. It needed the earlier 25 to verify. In post-FM 12 ksample/s replay the ranked continuation verified 3/3 at +9 dB expected **total window power rise**, 1/3 at +10 and 0/3 at each of +11 and +12. Strong-only verified 3/3 at +6 and 0/3 at +9. Earlier positions stayed fixed. This uses added variance `P × (10^(D/10) − 1)`, a different denominator and processing stage. |
| [31 Dec, 10:48, Cedar Park](../SONATE-2/20261231-1048/README.md) | The GUI had 53 correct strong single-byte choices and no delivery. Offline weak choices could complete the page, including in displaced controls. The [Fort Worth and Muenster spectra](../SONATE-2/20261231-1048/combine/energy/README.md) show only 0.98 and 0.03 dB median whole-band decreases during the 14-field gap. Those levels cannot identify the missing relay or a sensitivity threshold. |
| [31 Dec, 23:26, Cedar Park](../SONATE-2/20261231-2326/diagnosis/README.md) | Balanced recovered 25 strong pairs from 62 played fields locally. Adding Alamogordo yielded 54 distinct strong choices for 56 needed. No page verified. Strong-pair FM audio was −31.59 dBFS median, lower than quiet at −27.12 dBFS. FM output RMS includes noise. One full gateway packet agreed with Alamogordo despite a local miss. |
| [1 Jan 2027, 11:05, Round Rock](../SONATE-2/20270101-1105/README.md) | All 64 Rapid fields played. At least 13 uplinks were relayed, each in a covered receive interval. Local FM-D produced no strong Rapid positions or page. Externally demodulated Alamogordo IF gave 98 strong positions and a verified page. Fort Worth gave 47 without verification. Muenster and Hyde Park gave none. The original nominal IF path failed even at Alamogordo. Later [ordinary desktop Wide IF replays](../SONATE-2/20270101-1105/replay/README.md#later-desktop-replays-of-wide-if) independently verified Alamogordo with 118 and Fort Worth with 104. The earlier local recording cannot establish how local Wide IF would have performed. |

Two additional comparisons on the **11:05 Alamogordo** IF should stay separate from the **23:43 local** result.

* The [unified native receiver](../../../docs/validation.md#unified-rapid-if-acquisition) verified 3/3 development draws and 2/4 additional draws at +15 dB added recording-relative noise. It missed both +16 dB draws. The Auto replay handler verified +15 dB seed 7501 with just 24 strong Rapid positions. The [spectral study](../SONATE-2/20270101-1105/receiver/spectrum.md) reported a 38.42 dB median peak-bin contrast in 28 productive fields versus 8.65 dB on quiet keys. Bin contrast relative to a filtered guard differs from integrated SNR.
* [Controlled desktop replay](../../../docs/validation.md#doppler-tracked-wide-if-on-the-round-rock-pass) used the original web IF with modeled Doppler tracking, the actual station listening times and +9 dB recording-relative noise. Both additional +4 and −4 kHz offsets verified with 56 and 97 strong Rapid positions. A +9.5 kHz control failed. The productive line already lay about +1.078 kHz from nominal, so those two successful cases test roughly +5.08 and −2.92 kHz residual error. They cannot isolate the spacecraft's own oscillator.

## Planning interpretation

The [USB-D planning reference](../../../docs/satellite-tunnel.md#sonate-field-profile-and-reply-planning) for Rapid is provisionally 38 dB-Hz. The illustrative 145 dB loss and 0 dBi setting yields about 46 dB-Hz before reserve, roughly 2 dB above that criterion after reserving 6 dB. These are model values. Converting the reported-field IF estimate to a **flat-noise equivalent** by adding `10 log10(12000) = 40.79 dB` gives 46.77 dB-Hz clean and 29.62 dB-Hz on the successful +15 fixture. That conversion assumes uniform effective noise density across a nominal rectangular band. This IF is spectrally shaped, gain appears to change and the 23 reported keys are selected returns. The numerical proximity to the scalar example cannot calibrate the planner, validate a 6 dB reserve, or quantify uplink loss. The +15 case illustrates page recovery below the scalar reference under a particular noise model. It gives no reason to treat every absent field as a weak received reply.

## Reproduction

Use the repository root, Python 3.11 or later, and a configured [native development build](../../../docs/building.md#satellite-tunnel) with the existing Tunnel test libraries. [Run identities and outputs](sonate/run.txt) include the comparison executable hash. The [summary script](sonate/summarize.py) checks input hashes, sample offsets, clocks, profile results and delivery bytes. It reads the gateway labels only after the native runs. The percentile convention is sorted index `round((n−1) × p)` with zero-based indexing. Different standard libraries can change Gaussian draws. Compare the impaired file hashes before comparing results.

```bash
set -euo pipefail
a=_ref/satellites/SONATE-2
p=_ref/satellites/20270102-reception-margins/sonate
f="$a/20270101-2343/station/pass-1798847014828474-0"
w=$(mktemp -d)
python3 "$a/20270101-1105/receiver/build.py" "$w/compare"
c++ -std=c++20 -O2 -ffp-contract=off "$p/if_control.cpp" -o "$w/if_control"
c++ -std=c++20 -O2 -ffp-contract=off -Isrc -Iinclude "$p/window_power.cpp" \
    build/dev/libdatapump_fft.a -o "$w/window_power"
cp "$f"/capture.* "$w/"
for v in clean 12 noise 6 18 15
do
    d="$w"
    if [[ $v != clean ]]; then
        d="$w/$v"
        mkdir "$d"
        cp "$f/capture.tsv" "$d/"
        "$w/if_control" "$f/capture.f32le" "$d/capture.f32le" "$v"
    fi
    "$w/window_power" "$d/capture.tsv" "$d/capture.f32le" > "$w/$v.tsv"
    "$w/compare" replay "$d/capture.tsv" > "$w/$v.log"
done
python3 "$p/summarize.py" "$w" "$w" 6 12 15 18
for table in fields replay sensitivity
do
    diff -u "$p/$table.tsv" "$w/$table.tsv"
done
```

The temporary variants can be discarded after comparison. The unmodified station capture and time map remain the source of record.
