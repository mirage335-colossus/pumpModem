# AO-73 remote SDR recordings — 31 December 2026

The scheduled IC-7100 transmission from Cedar Park sent one Matrix FSK word. The Fort Worth recording yielded **`ab3pi`** in [the native receiver replay](../pass/replay/README.md). North Texas yielded no DATA in the corresponding search.

The [ordinary Data Pump GUI](../pass/desktop-replay/gui-data.png) recovered the same word 1004 and UTC address 878279066 from the tracked Fort Worth audio. [Replay details](../pass/desktop-replay/README.md) distinguish this incoming DATA receipt from the separate text decode at the predicted pass end. The live GUI feed missed the start of the word.

The rebuilt GUI displays [ab3pi after reception is interrupted](../pass/original-gui/return.png) using the same intact tracked audio. In a [separate controlled replay](../pass/af-fade/README.md) the final 8.883 seconds of DATA were replaced with recorded background. The GUI [recovered the bits](../pass/af-fade/word.png) and [retained the text through an audio gap](../pass/af-fade/resumed.png). The [native direct I/Q cutoff test](../pass/interruption/README.md) removed the tail altogether. These are replay results. No live receipt or five-quiet-slot completion was observed.

## Listen

- [25 seconds from Fort Worth](Fort-Worth-111313-UTC-25s.wav) at 11:13:13 UTC, shifted to a 1,775 Hz center with orbital Doppler and a fixed +2,417 Hz correction.
- [Tracked Fort Worth audio](Fort-Worth-111155-UTC-tracked.wav) from 11:11:55 UTC through the end of the capture. This is the native replay's automatically acquired output translated to a 1,775 Hz center, normalized to a peak of 26,000 PCM units. Both listening copies are 8 kHz mono PCM16 and include the received noise.
- [Fort Worth original band](AO73FW-01.wav) and [North Texas original band](AO73NTX-01.wav) are 48 kHz mono PCM16. [Recording details](recordings.md) include the timing estimates and compression limits. The wide recording places the nominal channel around 11 kHz before drift and Doppler.

## Captures

| Receiver | File | Format | First audio, approx. | Last audio, approx. | Notes |
|---|---|---|---|---|---|
| Fort Worth, `sdr2.hamencounters.com` | `AO73FW-01.s16` | OpenWebRX uncompressed signed 16-bit mono | 11:10:01 UTC | 11:20:03 UTC | 146.500 MHz center, 2.048 Msps, recording allowed. |
| North Texas, `openweb.kwolf.us` | `AO73NTX-01.adpcm` | OpenWebRX ADPCM | 11:10:01 UTC | 11:20:20 UTC | 145.000 MHz center, 2.048 Msps, recording allowed. |

The GUI planned 11:12:03–11:16:49 UTC. The radio's USB playback ran approximately 11:12:07–11:16:54 UTC. Both captures cover the entire transmission. They began after the Cedar Park rise and Fort Worth stopped before Cedar Park set. The matching `.tsv` files have packet callback times, cumulative byte cursors and dial frequencies. They cannot date individual RF samples precisely.

Both sessions used USB at a fixed 145.947 MHz dial with a 90–23,000 Hz requested passband. It covers the nominal AO-73 145.950–145.970 MHz transponder range. Doppler and thermal shifts can move signals beyond this band. Orbital correction was applied during analysis.

`AO73NM-01.log` through `AO73NM-05.log` record five bounded attempts to use the New Mexico receiver. Each timed out during WebSocket handshake and received zero bytes. No NM profile was changed.

The [recording wrapper](capture.cjs) and fixed dial tables document the recording setup. Use the per-packet times for coverage. The proposed later window in the stdout files did not describe the observed recording times. `recordings.sha256` covers both original audio files and their timing maps. `wav.sha256` covers the four WAVs. The [archive guide](../REPRODUCE.md) explains the timing maps, checksums and offline verification.
