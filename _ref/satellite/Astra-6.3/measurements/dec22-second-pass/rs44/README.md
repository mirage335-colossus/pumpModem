# RS-44 local FT4 evidence, 22 December 2026

The Cedar Park IC-7100 received five messages across two consecutive FT4
slots while tracking RS-44 in USB-D. The −5 dB and +3 dB estimates describe
**KK7MNC and WM6Y received here**, respectively. Neither estimates AB3PI's
level at another receiver.

| UTC slot | Message | Data Pump ordinary replay audio, Hz | WSJT-X audio, Hz | WSJT-X DT, s | WSJT-X SNR, dB |
|---|---|---:|---:|---:|---:|
| [15:49:30.0](261222_154930.wav) | `CQ KK7MNC CN87` | 645.83 | 648 | −0.1 | −5 |
| 15:49:30.0 | `KT8O KJ5PKU R-09` | 1333.33 | 1332 | +0.6 | 0 |
| [15:49:37.5](261222_154937.wav) | `AB3PI WM6Y DM13` | 1072.92 | 1072 | 0.0 | +3 |
| 15:49:37.5 | `CQ N2YZH FN22` | 906.25 | 908 | −0.1 | −13 |
| 15:49:37.5 | `KJ5PKU KT8O RR73` | 1695.31 | 1695 | +0.2 | −13 |

The native replay recovered the same five messages from the source float
excerpts and the retained WAVs. An independent decoder implementation,
WSJT-X 2.7.0 `jt9`, also recovered all five with an empty working directory
per file. Varying the first clip's start by −100, −50, 0, +50 and +100 ms
on the original capture yielded the same −5 dB and 648 Hz for KK7MNC in
each isolated replay. This tests sensitivity to clipping the one CQ.
Later transmissions can fade or change level.

The live Data Pump satellite detector associated KK7MNC with 15:49:32.902
UTC, 435,613,353.368 Hz dial and 649.499 Hz audio. It supplied no usable
level for that event. The detector associated WM6Y with 15:49:40.439 UTC,
435,613,123.947 Hz dial, 1,069.373 Hz audio and +3.768 dB estimated SNR
in 2,500 Hz. The tracker predicted 35.601° elevation and −31.242 Hz/s
at 15:49:39.202. The live fit refers to the dial at the event midpoint,
while the offline decoder measures the excerpt as recorded during radio
retuning. The offsets need not be identical.

The clips start at zero-based application samples 22,240 and 82,240 and
each spans 60,000 samples at 8 kHz. The 160-sample blocks starting at
22,136 and 82,168 were logged at 15:49:30.00720 and 15:49:37.51096 UTC.
Treating these callback times as block ends puts the two starts at approximately
15:49:30.000 and 15:49:37.500 UTC, subject to receiver and host latency.
See the [local conversion and replay instructions](../jo97/README.md)
for the processing method and commands. No additional frequency correction
was applied during conversion.

| Object | SHA-256 |
|---|---|
| Original float capture, provenance only | `3fec20c968a13be9103832db659eb425b6c9c92e5983473b51f4b0cf9c335032` |
| 15:49:30 little-endian float32 excerpt, provenance only | `a0e58d9a0549ff2149750df90678bf44e5f706048b33b882ba9b415535fb6a25` |
| 15:49:30 retained WAV | `a647fe3ac8b76d479616f63a002543e9b89a197c8de689e337ebbe4a1d4a91dc` |
| 15:49:37.5 little-endian float32 excerpt, provenance only | `2b64d82ae8a9bf686f0452d01f13c3ef1efee85a978510b6150f3873cd9de15f` |
| 15:49:37.5 retained WAV | `66d4817bae95e51c03925d15732dc83cc101dc89b55e176a89c429816cbeb99a` |
