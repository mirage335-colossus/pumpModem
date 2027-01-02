# OpenWebRX captures

These originals retain the audio needed for an independent decoder replay, for diagnosing missed messages, and for the expected-tone measurements. Retain the compressed samples and cursor maps together. The large float replay projections are reproducible. No network access or extra radio session is needed for reproduction.

The receiver clients checked `allow_audio_recording=true` and requested 48 kHz mono USB at 435,622,000 Hz with 90–23,000 Hz cuts. The audio is the returned OpenWebRX ADPCM, including its native reset headers. The three tab-separated columns for each audio file are receipt time in Unix milliseconds, cumulative ADPCM byte cursor and dial in Hz. [Packet inventory](packets.tsv) gives each nonempty segment, coverage, maximum packet spacing and inferred timing spread. Recompute with `python3 inventory.py`. Packet spacing measures network delivery, not necessarily sample loss. A continuous file alone cannot exclude upstream losses.

| Site | Record and availability |
|---|---|
| Loveland, Colorado | [LV2 audio](west/LV2-RS44-1.adpcm) and [timing](west/LV2-RS44-1.tsv) cover 01:48:38–02:09:02 UTC. A [profile change](west/LV2.monitor) ended collection after the qualified boundary. The earlier [LV connection](west/LV.monitor) ended before TX after a tuning change. The two files are never joined. |
| NG5P, Arkansas | [AR audio](central/AR-RS44-20270102-1.adpcm) and [timing](central/AR-RS44-20270102-1.tsv) cover 01:45:50–02:18:27 on a separate 70 cm satellite SDR. The [operator-side log](central/receiver.log) records the profile, permission and local stop. |
| New York | [NY audio](east/RS44-20270102-NY-1.adpcm), [timing](east/RS44-20270102-NY-1.tsv) and [log](east/NY.log) span the transmission. The local geometric set occurs before the transmitter finishes. |
| West Virginia | [WV audio](east/RS44-20270102-WV-1.adpcm), [timing](east/RS44-20270102-WV-1.tsv) and [log](east/WV.log) span the transmission. Both eastern captures show their local timed end at 02:15 UTC before the WebSocket closes. |
| New Mexico | [First attempts](west/NM.monitor) and [later connections](west/NM3.monitor) suffered repeated disconnects and variable latency. The TX overlaps NM3 segments 3, 4 and 5 with two gaps between files. No concatenated replay was attempted. Segment 7 provided no audio. |

A second Colorado receiver [was busy](west/CO2.monitor). No band change was made for that attempt. The available Idaho 70 cm profile was centered near 444.275 MHz with 2.048 MHz sampling and could not see this downlink. Other candidates with no usable audio are excluded from signal statistics. The dated capture clients in this directory are provenance only. Use the saved files for analysis.
