# AO-73 passive downlink recordings, 2026-12-31

Both files contain receiver audio captured from independent remote OpenWebRX sites, before, during and after the Cedar Park Data Pump transmission window. Each WAV is PCM signed 16-bit little-endian, mono, 48,000 samples/s. Receivers stayed on a fixed 145.947 MHz dial. The AO-73 nominal transponder downlink is 145.958 MHz USB, so it enters the recording at about 11 kHz audio offset, with the expected Doppler motion. Receiver mode was USB, low cut 90 Hz, high cut 23 kHz.

| Site | WAV | Capture UTC estimate | Samples | Duration | Source | Notes |
| --- | --- | --- | ---: | ---: | --- | --- |
| Fort Worth, TX | `AO73FW-01.wav` | 11:10:01.292–11:20:02.727 | 28,868,900 | 601.435 s | `AO73FW-01.s16` | Raw PCM source; last recorded packet timestamp is about 11:20:02. |
| North Texas | `AO73NTX-01.wav` | 11:10:00.563–11:20:19.936 | 29,729,900 | 619.373 s | `AO73NTX-01.adpcm` | Receiver’s ADPCM source decoded to PCM. The WAV preserves the decoded samples, while the source capture had already undergone lossy ADPCM compression. |

UTC bounds are packet-clock estimates. For each packet, estimate source time as packet arrival minus cumulative decoded samples / 48,000, then use the 1st percentile and subtract an assumed site-specific transport offset (100 ms for FW and 170 ms for NTX). Arrival jitter limits their precision. The Data Pump host clock was synchronized by NTP with an observed offset of about −3.4 ms during setup.

The site pass geometry was computed from the CelesTrak/AMSAT orbital elements fetched at 11:07 UTC. FW’s AO-73 pass was predicted for 11:07:58–11:19:45 UTC with a 50.75° peak. NTX’s pass was 11:07:45–11:19:34 UTC with a 52.95° peak. The Cedar Park scheduled transmission was 11:12:03–11:16:49 UTC. The receiver logs show continued audio during that interval. This establishes recording coverage and timing, not a confirmed Matrix decode or proof that AO-73’s transponder was active.

The FW WAV was copied sample-for-sample from its `.s16` source. The NTX WAV was decoded with the existing `matrix_field::read_adpcm` function in `tests/matrix_field_capture.hpp`. Both WAV headers were checked with `file` and report mono 48 kHz 16-bit PCM. No waveform decoding claim is made here.
