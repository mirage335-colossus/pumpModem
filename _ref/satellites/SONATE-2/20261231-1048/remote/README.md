# SONATE-2 public SDR receive capture, 2026-12-31

Receive-only recordings of the pass near Cedar Park. The four retained audio files below are the pass recordings. Their packet maps store arrival UTC milliseconds, cumulative byte cursors and Doppler-tuned dial values. Their S-meter maps store UTC and receiver meter values. WebSocket arrival timestamps are not RF sample timestamps.

| Site and mode | Audio file | Codec / requested audio rate | Packet map rows | Last mapped packet |
|---|---|---|---:|---|
| NTX, wide USB IF | [`NTX3-SNif-1.adpcm`](NTX3-SNif-1.adpcm) | ADPCM / 48 kHz | 13,378 | 10:55:23.908 UTC |
| NTX, NFM | [`NTX3-SNfm-1.adpcm`](NTX3-SNfm-1.adpcm) | ADPCM / 12 kHz | 7,310 | 10:55:09.955 UTC |
| FW, wide USB IF | [`FW2-SNif-1.s16`](FW2-SNif-1.s16) | signed 16-bit PCM / 48 kHz | 9,273 | 10:55:24.152 UTC |
| FW, NFM | [`FW2-SNfm-1.s16`](FW2-SNfm-1.s16) | signed 16-bit PCM / 12 kHz | 7,286 | 10:55:10.099 UTC |

The two sites are OpenWebRX receivers at `wss://openweb.kwolf.us/ws/` (NTX) and `wss://sdr2.hamencounters.com/ws/` (FW). Both same-band NFM listeners joined the existing IF sessions without a profile change. Server client count was two on each site against a published maximum of 20. Audio callbacks and timestamps continued during the expected pass and the requested tail. No packet decode or successful SONATE-2 transmission is established by these captures alone.

The latest CelesTrak GP JSON was fetched at about 10:37 UTC. Epoch `2026-12-31T00:06:00.120384`, NORAD 59112. `omm.json` and the parser input `omm.kvn` retain the data. Geometry was calculated using the in-tree SGP4 code. Initial session tables used approximate sites, NTX `{33.621,-96.895,0}` and FW `{32.902,-97.040,0}`. Server metadata reported actual receiver GPS coordinates NTX `{33.651711406,-97.376757176,0}` and FW `{32.821796063,-97.319700574,0}`. Current `*59112.orbit.tsv` tables and the new NTX3/FW2 sessions use the corrected coordinates. Their corrected predicted peaks were about 10:52:10 UTC (NTX 81.2°) and 10:51:58 UTC (FW 78.6°). Wide IF used a 90–23000 Hz USB passband about nominal 145.813 MHz. NFM used ±6000 Hz around nominal 145.825 MHz. Both modes were Doppler tracked.

The acquisition sources [geometry.cpp](geometry.cpp) and
[receive.cjs](receive.cjs) describe the original live setup. The
[offline replay](../README.md#offline-replay) uses only the saved data.
Geometry is sampled once a second. The sunlight column is a placeholder
zero. The recorder checked every 200 ms, using the nearest orbit second
to UTC plus 0.42 s and rounding the nominal dial multiplied by
`1 − range_rate_km_s / 299792.458` to the nearest hertz. Changes smaller
than 12 Hz were skipped. The separate 180 ms estimate in the replay maps
audio arrivals to sample time. It does not measure the network latency.

## Interruptions and cleanup

The initial session-bound NTX and FW clients recorded prepass data, then closed at 10:44–10:45 UTC with code 1005, after 6,974,754 NTX ADPCM bytes and 31,607,800 FW signed-16 bytes. The first NTX reconnect could not reopen the earlier filename because the recorder refuses overwrite. A uniquely named NTX2 attempt recorded briefly and closed. Both working IF sessions were relaunched as bounded `systemd-run --user` units at about 10:45 UTC with separate monitor logs. The NFM sessions started at about 10:47 UTC. All four final pass clients completed their planned receive windows and were stopped after capture.

Only the earlier prepass audio and empty FFT files from `FW-SNif-1`, `NTX-SNif-1`, and `NTX2-SNif-1` were removed. Their packet maps, S-meter maps and frame headers remain for provenance. The available monitor logs include `NTX2.monitor` for the final NTX3 IF session. The four audio files in the table above are retained without trimming for replay and analysis.
