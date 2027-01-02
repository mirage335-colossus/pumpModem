# RS-44 NG5P matched whole-recording level check

This folder contains the compact code and result receipts for a native replay of the January 2 Arkansas (NG5P) recording. The production Matrix Modem profile stayed at one calendar, 160 looks, and 491.52 seconds. Clean, -6 dB, and -12 dB amplitude cases all returned the scheduled word and physical `pass_end=1`.

Original recording provenance and the archived clean result are in the [January 2 RS-44 replay study](../../RS-44/20270102-0150/replay/README.md), including [NG5P-raw.log](../../RS-44/20270102-0150/replay/results/NG5P-raw.log). Original harness instructions are in its [harness guide](../../RS-44/20270102-0150/replay/harness.md). `src/matrix/receiver.cpp` is linked at [`normalize`](../../../../src/matrix/receiver.cpp#L175).

## Results

The clean fixture has 45,455,999 samples (947 s) and PCM SHA-256 `5386a3d4d40b74abc36425108fa9e9ddb806fcb827eb812b4400f69746c3f568`, matching the archived builder receipt. Clean replay reproduced the original result with score 14.6417369843, payload 1004 at ordinal 878347131, `complete=1`, `pass_end=1`, `no_room=1`.

The whole-file gains were 0.501187205315 (-6 dB) and 0.251188635826 (-12 dB). The -6 dB case scored 14.6417360306 and the -12 dB case scored 14.6417360306. Both returned the same payload and ordinal with `complete=1`, `pass_end=1`, and `no_room=1`. The receiver score is unitless. The clean and attenuated values differ by less than 1e-6. The -6 dB fixture was removed after its hash and replay result were saved in `fixture-hashes.txt` and `g6dB-replay.log`.

Direct PCM comparison of clean and -12 dB captures covers the keyed 491.52 s DATA interval, sample indices [5,965,824, 29,558,784) (23,592,960 samples). All 1,966 complete, nonoverlapping 250 ms windows shifted by -12.000000253 dB (range -12.000000265 to -12.000000242). The maximum sample-scale residual was 8.1e-9. `capture.tsv` and `session.txt` are byte-identical between those inputs. Full audit values are in `g12dB-pcm-audit.txt`.

## Interpretation

These cases attenuate the entire recorded waveform, including captured noise and interference. They do not attenuate only the satellite signal against a fixed receiver noise floor, so this does **not** establish SNR sensitivity or RF link margin. The receiver divides each FFT spectrum by a median noise-reference estimate in `normalize`, which plausibly explains common-gain invariance. This result must not be interpreted as 12 dB of link-budget headroom. See the [separate added-noise test](noise/README.md) for SNR losses measured on this same recording.


## Reproduction

First use the [original offline replay procedure](../../RS-44/20270102-0150/replay/README.md#reproduce-offline) to build the converter and private harness. Use the Arkansas input instead of the Loveland example. Run the preparation command only once per fresh directory, shared with the [noise check](noise/README.md).

```bash
set -eu
R=_ref/satellites/RS-44/20270102-0150/replay
A=_ref/satellites/20270102-reception-margins/rs44
out=local-evidence/rs44-20270102
bash "$R/prepare.sh" NG5P raw
for tool in scale_capture audit_pair; do
    c++ -std=c++20 -O2 -Wall -Wextra "$A/replay/$tool.cpp" -o "$out/$tool"
done
B="$out/trials/NG5P-raw"
bash "$R/check.sh" NG5P-raw 0 0 0 word
"$out/scale_capture" "$B" "$B-g6dB" 0.5011872336272722
"$out/scale_capture" "$B" "$B-g12dB" 0.251188643150958
"$out/audit_pair" "$B" "$B-g12dB" 5965824 23592960
for gain in 6 12; do
    bash "$R/check.sh" "NG5P-raw-g${gain}dB" 0 0 0 word
done
```

Compare [fixture identities](fixture-hashes.txt), [clean](clean-replay.log),
[−6 dB](g6dB-replay.log) and [−12 dB](g12dB-replay.log) receipts.
Retain generated copies only while checking these results.
