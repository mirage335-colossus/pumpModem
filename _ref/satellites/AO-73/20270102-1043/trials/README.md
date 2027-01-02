# AO-73 native replay and added-noise checks

**The Fort Worth web recording delivered the correct word and closed at the predicted local pass end. No tested positive increment of broadband noise delivered that word in this native diagnostic.** Recovery changed with the projected IF response, even when mean measured tone SNR hardly changed.

These checks use the GUI’s saved-pass loader, native `matrix::listen()` and `MessageHistory`, with the public Amateur key and two CPU workers. They isolate the public 80-look, 7-copy, 286.72 s receive calendar from the recorded family of five. The [desktop test](../desktop/README.md) is separate. Nothing here connects to a radio. The expected ordinal 878362836 and ten-bit value 1004 from the operator’s `ab3pi` transmission are assertions on emitted receipts only. Every acquisition uses the site’s predicted time-varying Doppler and the normal AO-73 prior. None uses a measured carrier, delay fit or expected message as a search hint.

See the [plan and amendments](plan.md), [reproduction instructions](REPRODUCE.md), [harness notes](harness/harness.md), [complete table](trials.tsv) and [replay inputs](../fixture/). The table covers 19 calls on related captures, not independent passes. All completed their searches. Every nonzero exit means the expected DATA word was absent. No incorrect DATA was admitted. The detector cutoff for these ordinary decisions was 8.90846. Scores and score differences have no dB interpretation.

## Full recordings

| Input | Maximum score | Result |
| --- | ---: | --- |
| [Fort Worth USB](results/FW-raw.log) | 9.528 | DATA and complete |
| [Same input at 1/8 amplitude](results/FW-raw-gain.log) | 9.528 | DATA and complete |
| [Same samples with UTC displaced +60 s](results/FW-raw-UTC60.log) | 6.001 | No DATA |
| [Loveland USB](results/LV-raw.log) | 7.271 | No DATA |
| [Flat response, tracking IF](results/FW-flat.log) | 10.293 | DATA and complete |
| [Measured response, tracking IF](results/FW-0.log) | 8.807 | No DATA |
| [Measured response, −2 kHz added](results/FW--2000.log) | 9.424 | DATA and complete |
| [Measured response, +2 kHz added](results/FW-2000.log) | 6.953 | No DATA |
| [Measured response, +5 kHz added](results/FW-5000.log) | 7.588 | No DATA |

Each positive full record emitted exactly one correct DATA word with zero missing prefix and suffix. Each then emitted a physical no-room close, recorded by GUI history as completion 4, with no partial or pending episode. Another full word would not fit. The native summary counts one discontinuity on each complete capture. The physical end marker is queued before `break_tuning()` resets the stream in [audio.cpp](../../../../../src/matrix/audio.cpp). The [fixture receipts](../fixture/receipts/) check the original sample continuity independently. The [30 s prepass control](prepass/results/FW-raw.log) produced neither DATA nor closure.

### Frequency and response

The [finer retrospective Fort Worth trajectory](../strength/fine/FW-drift-series.csv) spans approximately +1.87 to +3.19 kHz relative to the predicted downlink among 1,290 eligible windows. The successful raw replay therefore directly exercises a changing multi-kHz error. The program places its broad search around +5.3 kHz. Its reported scout offsets are relative to that placement. An additional −2 kHz moves this particular recording closer to nominal. The positive displacement cases put it farther away, and both missed despite broad coverage. These points support neither symmetric tolerance nor continuous successful decoding over a guaranteed interval.

The [flat replay](snr/FW-flat.log) and [measured replay](snr/FW-0.log) hold the source, timing, Doppler motion, tuning metadata and waveform fixed. With the measured response, pooled 20 Hz SNR changed from +1.439 to +1.420 dB and 48 Hz SNR from −0.173 to −0.180 dB. The tracking decisions also changed. For example, one supported scout position moved from −2,765.625 Hz at sample 1,964,600 to −2,789.0625 Hz at sample 1,954,200. The changed filter affected the end-to-end decision. This comparison does not isolate which tracker or scoring step caused the miss. A simple mean-power loss model misses this behavior. The response was measured on HF, so this comparison cannot qualify a physical VHF IC-7100 receive path. [Further projections](snr/) retain the sign of the added displacement.

## Additional noise

Each stress point uses a fixed Gaussian realization, added to the received 48 kHz mono samples before the receiver’s first conversion. The common amplitude gain of 0.125 leaves headroom. The [zero-noise control](snr/FW-raw-gain.log) verified all 26,687,999 output samples and showed zero SNR change in both apertures. Its detector score, DATA sample bounds and closure match the original. Positive noise changed acquisition and delivery.

| Full Fort Worth input | Measured SNR loss, 20 Hz | Loss, 48 Hz | Maximum score | DATA |
| --- | ---: | ---: | ---: | --- |
| [0.1 dB target](snr/FW-raw-n0.1.log) | 0.112 dB | 0.113 dB | 6.049 | No |
| [0.25 dB target](snr/FW-raw-n0.25.log) | 0.269 dB | 0.269 dB | 8.833 | No |
| [1 dB target](snr/FW-raw-n1.log) | 1.040 dB | 1.034 dB | 5.696 | No |

The scores were nonmonotone. Even a small change in input shifted the time of first supported acquisition. It occurred at sample 1,073,000 for raw, 1,587,400 for the 0.1 dB target and 1,273,400 for the 0.25 dB target. These few correlated outcomes establish no positive spare margin, reliable upper bound, RF power calibration or success probability. They also cannot identify uplink and downlink losses separately.

For a fixed reference across all paired checks, the [coarser opposite-parity track](../strength/FW-drift-series.csv) supplies the same eligible source windows to both sides. The [raw SNR](snr/FW-raw.log) is +1.435 dB in 20 Hz and −0.177 dB in 48 Hz under this convention. The finer track follows motion better and produces different absolute SNRs. The cross-fit is a retrospective known-word measurement only. Its window values are never given to the blind decoder.

## Early capture

The early Fort Worth clip ended 180.19 s before the local pass boundary. Both the [raw](early/results/FW-raw.log) and [−2 kHz projection](early/results/FW--2000.log) recovered the correct word at 8.995 and 10.435 respectively and remained pending on EOF. The [positive displacement](early/results/FW-5000.log) missed at 7.639. [Raw 1 dB](early/snr/FW-raw-n1.log), [raw 3 dB](early/snr/FW-raw-n3.log) and [projected 1 dB](early/snr/FW--2000-n1.log) points all missed at measured 20 Hz penalties of 0.983, 2.969 and 1.007 dB. Their matched 48 Hz penalties were 0.962, 2.921 and 1.020 dB. Keep these distinct from the full recordings. Extending the packet prefix changed the estimated origin by 2.5 ms. No carrier correction, timing trim or synthesized tail was used.
