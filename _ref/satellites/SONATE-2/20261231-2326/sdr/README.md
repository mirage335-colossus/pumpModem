# SONATE-2 · Cedar Park · evening of 31 December 2026 UTC

Receive-only public OpenWebRX recordings for comparison against the station GUI, scheduled replies and public gateway observations. All eight streams below showed recent advancing audio byte counts at 23:18:41 UTC. First-packet and stop times are UTC. Stops are planned deadlines. Confirm final coverage from the packet maps, especially after a reconnect.

| Receiver | Prefix | Mode and raw file | First packet | Predicted peak | Planned stop |
|---|---|---|---|---|---|
| Fort Worth TX, Ham Encounters | FW-SNif | Wide USB, s16 | 23:13:58 | 71.0° at 23:29:24 | 23:35:15 |
| Fort Worth TX | FW-SNfm | NFM, s16 | 23:14:04 | 71.0° | 23:34:55 |
| Muenster TX, Nortex RX | NTX-SNif | Wide USB, ADPCM | 23:13:51 | 67.2° at 23:29:12 | 23:35:15 |
| Muenster TX | NTX-SNfm | NFM, ADPCM | 23:14:03 | 67.2° | 23:34:55 |
| Alamogordo NM, KD5OH | alamogordo/NM-SNif | Wide USB, ADPCM | 23:15:31, segment 03 at 23:17:00 | 15.2° at 23:29:42 | 23:34:40 |
| Hyde Park UT, W5SAT | UT-SNif | Wide USB, ADPCM | 23:14:54 | 5.3° at 23:27:27 | 23:31:10 |
| Hyde Park UT | UT-SNfm | NFM, ADPCM | 23:15:54 | 5.3° | 23:30:55 |
| Springville UT, N7RIX | SV2-SNif | Wide USB, ADPCM | 23:18:39 | 5.5° at 23:27:52 | 23:31:35 |

Wide USB requested 48 kHz mono at a nominal dial of 145.813 MHz with a 90–23000 Hz passband to preserve the modulation around 12 kHz. NFM requested 12 kHz mono around nominal 145.825 MHz with a ±6 kHz filter. The Texas and Utah clients use the morning [receive client](../../20261231-1048/remote/receive.cjs), with Springville’s listed idle 2m-lower preset for this run. See the [Springville monitor](SV2-SNif.monitor). Server audio recording permission was checked. FW-SNfm also captures waterfall frames. CelesTrak's [59112 OMM](../orbit/celestrak.kvn) has epoch 2026-12-31 10:43:35.342112. The parser input omm.kvn normalizes line endings and SGP/SGP4. The server configuration records include the published site coordinates where supplied. The evening tables in this directory are the inputs used during the run. The native orbital library produced the 1 s range-rate tables. Their final column is an unused placeholder.

Each numeric suffix is one continuous attempt. Store ADPCM as received with its OpenWebRX synchronization headers. Files ending in s16 are raw signed 16-bit PCM. Each packets.tsv row gives UTC arrival in Unix milliseconds, cumulative bytes and commanded dial Hz. Arrival times do not establish the absolute RF sample time. Actual tuning and packet delivery can lag. Preserve discontinuities and check per-stream audio rates before alignment. The [earlier receiver method](../../20261231-1048/README.md) describes the importance of off-time controls and separate profile verification.

New Mexico's default connection came up on 6 m. The [alternate public profile client](../../../AO-73/20261231-1107/remote/capture.cjs) selected its listed independent 144–148 MHz RTL-SDR when alone. It uses alamogordo/nm39444.tsv.pred as a fixed input filename. Its contents are SONATE-2 (59112) 145.813 MHz site-specific Doppler dial values from NM59112.orbit.tsv, not AO-73. New Mexico packet maps use just .tsv and omit column names. Attempts 01 and 02 dropped before rise. Its companion NFM session did not receive audio. Both Utah sites have low elevation and partial overlap with Cedar Park. At the initial checks, Sherwood AR, Wellsburg WV, Highland NY, Milwaukee WI and Colorado Springs CO were on occupied out-of-band profiles. They provided no audio.

The user services are named dp-59112-2312-*. This is a prepass inventory. An active receiver does not establish that the satellite responded or that a message was decoded. Preserve the original audio and packet timing for the requested pass and replay. Prepass recordings and failed connection records document how the available coverage changed. Zero-byte files are empty stream or frame outputs, never evidence of silence over the air.

At 23:19:22 UTC all 2,400 Alamogordo dial rows exactly matched the nearest-Hz result of applying the 59112 range rate to 145813000 Hz. Across the first 1,462 audio packets of segment 03 the largest absolute difference between the logged dial and the corresponding planned dial at callback time was 20 Hz, consistent with that client's 20 Hz retune threshold. See orbit-inputs.sha256. At 23:19:25 UTC the latest packet at each of the eight active streams was at most 166 ms old, and all eight audio files had grown since 23:18:41 UTC.

Alamogordo segment 03 ended at 23:20:20 UTC. Segment 04 resumed at 23:20:35. For this site use the matching .tsv and .adpcm segments under alamogordo/, sorted by first packet time. The original capture client makes at most five attempts. A single fallback can run only after that unit exits with an unexpected transport loss on a nonempty fifth recording, no backoff or permission failure and at least 25 s left. It uses the same site, pass table and original stop time. That suffix would be NM-SNif-R-01 and higher, logged in tail.monitor. At 23:21:12 all eight active files had a packet no more than 91 ms old.

## Prepass changes

At 23:23:55 UTC the Muenster public receiver changed to its 131 MHz profile. Both recordings ended before the predicted local transmit interval. Its only advertised 2 m tuner remained occupied. NTX3-SNif waited for the receiver to return to the band or become idle. The same applied to AR2-SNif in Sherwood. An open connection with no advancing audio map is not a recording.

Alamogordo's first RTL stopped supplying audio after segment 05. Its NM-SNif-R fallback connected but recorded zero audio from the selected 2 m profile. Once that process had finished, the public second RTL confirmed the separate 2 m preset and delivered wide audio starting at 23:25:55.593 UTC. It uses the same verified NM59112 table, client settings and stop time. See alamogordo/NM-SNif-S-01.adpcm, its matching .tsv, and rtl2.monitor. At 23:26:08 UTC Fort Worth IF + NFM, Hyde Park IF + NFM, Springville IF and Alamogordo RTL-2 IF had fresh packets.

## Stored streams

The Fort Worth wide recording and waterfall are stored in ordered parts.
[Reassemble them](../README.md#verify-and-reassemble) before opening a single
stream or checking [the original hashes](pass-raw.sha256). [Waterfall part 1](FW-SNfm-1.fft.part00) and [part 2](FW-SNfm-1.fft.part01)
share a map that uses cumulative byte offsets for ADPCM frames in
[FW-SNfm-1.frames.tsv](FW-SNfm-1.frames.tsv). The waterfall is a display
recording, separate from the radio audio. Monitor logs, power readings,
packet maps and the 1 s orbit tables preserve the context for each site.
The saved [projection maps](../web-maps/) describe the original complete
filenames relative to that directory. For the two split files, substitute
the reassembled location. The incident log includes failed and prepass
attempts to prevent mistaking a connection for a successful recording.

## Scheduled recording interval

The public receiver streams in the audit below are the ones with packet callbacks during the 23:26:46–23:33:10 UTC station window. **Fort Worth IF and NFM, and Alamogordo IF segment S-02, cover both ends.** The first RTL-2 segment S-01 ended before that window. S-02 began at 23:26:41.011 UTC. Neither Muenster nor Sherwood returned to 2 m in the window. The three Utah streams recorded only the earlier overlapping portions as planned. Springville restored the original idle profile on exit.

The last column is the longest interval between packet arrivals inside the station window. It can include transport buffering and says nothing definitive about RF sample continuity. A fresh recording or a high detector score alone does not prove delivery. Original recordings and maps for these six streams are covered by pass-raw.sha256.

| Stream | First UTC | Last UTC | Final bytes | All packets | Packets in window | Max interval (ms) |
|---|---|---|---:|---:|---:|---:|
| FW-SNif-1 [1](FW-SNif-1.s16.part00) [2](FW-SNif-1.s16.part01) [3](FW-SNif-1.s16.part02) · [timing](FW-SNif-1.packets.tsv) | 23:13:58.155 | 23:35:15.017 | 122579800 | 20417 | 6144 | 196 |
| [FW-SNfm-1](FW-SNfm-1.s16) · [timing](FW-SNfm-1.packets.tsv) | 23:14:04.812 | 23:34:55.003 | 30005642 | 19976 | 6137 | 190 |
| [NM-SNif-S-02](alamogordo/NM-SNif-S-02.adpcm) · [timing](alamogordo/NM-SNif-S-02.tsv) | 23:26:41.011 | 23:34:40.090 | 11561622 | 6697 | 5781 | 965 |
| [SV2-SNif-1](SV2-SNif-1.adpcm) · [timing](SV2-SNif-1.packets.tsv) | 23:18:39.615 | 23:31:35.014 | 18759186 | 17390 | 6519 | 2147 |
| [UT-SNfm-1](UT-SNfm-1.adpcm) · [timing](UT-SNfm-1.packets.tsv) | 23:15:54.487 | 23:30:55.103 | 5447227 | 14411 | 3986 | 240 |
| [UT-SNif-1](UT-SNif-1.adpcm) · [timing](UT-SNif-1.packets.tsv) | 23:14:54.120 | 23:31:10.008 | 23609650 | 17510 | 4740 | 150 |

All six clients reached their recorded deadlines. All packet arrival times were nondecreasing. All byte cursors increased strictly, and the six final cursors exactly matched the corresponding closed file sizes. The final SHA-256 checks on the raw files and packet maps passed at 23:35:17 UTC.
