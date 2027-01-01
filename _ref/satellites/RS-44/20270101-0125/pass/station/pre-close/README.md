# RS-44 station GUI before closing

Captured on 31 December 2026 at 20:12–20:13 CST in the same [station process](identity.txt) as [the transmission](../identity.txt). The PID, executable path and SHA-256 match. Both screenshots show the actual station window. It was minimized again after reading the status. No radio, modem, schedule or transmission controls were changed.

- [Window and upper status](window.png) shows Matrix idle, no scheduled TX, no received messages, the saved recording path and the previous IC-7100 reported absent. The send field reads `ab3pi`.
- [Lower status and Last TX](last-tx.png) shows RS-44 V/u on `/dev/ttyUSB0`, `hw:CARD=CODEC,DEV=0`. The opening setting was 32.50 W nominal. RF POWER readback at keying was unavailable. USB MOD was 44/255. The playback mixer showed 120/128 on both channels, enabled at −8.00 dB with a borrowed −8 dB reference.
- The later window contains a “Scheduled TX cancelled” notice with no qualifying timestamp or target. The [19:40:03 CST screen](../014003.png) explicitly recorded “Scheduled TX playback complete · delivery unconfirmed” for the earlier RS-44 transmission. Its [audio observations](../playback-check.txt) and the [independent downlink replay](../../calibrated/pass-ended.png) are preserved separately. The available screenshots do not establish which schedule the later cancellation refers to.

## Raw IC-7100 meter readings

| Meter | Statistic shown | Raw value | Observations |
| --- | --- | ---: | ---: |
| PO | Peak | 221/255 | 370 |
| ALC | Peak | 46/255 | 370 |
| SWR | Maximum | 0/255 | 370 |
| Vd | Minimum | 150/255 | 370 |

These are uncalibrated meter extrema. The GUI reports RF watts unmeasured. A raw SWR reading of zero does not establish a physical SWR. The panel provides no per-second meter trace.

## Station recordings

Both app-created folders contain the original mono 48 kHz float audio, UTC and tuning map, receiver settings and event log. [Byte comparisons and sample counts](verification.txt) match the files in the station's Data Pump directory. Both sessions ended with `capture_failed=1 cancelled=1` and reported input gaps. Their writers reported zero missing blocks, samples or events. Both ended before the transmitter keyed.

| Local recording time, CST | Audio duration | Evidence |
| --- | ---: | --- |
| 19:18:50.953–19:21:19.569 | 148.616 s | [First session](matrix-passes/pass-1798766330957618-0/) |
| 19:31:14.452–19:31:16.100 | 1.648 s | [Second session](matrix-passes/pass-1798767073989831-1/) |

The [pass report](../../RECORDING.md) identifies the remote SDR captures that cover the transmission. Keep these station files with that report while the pass analysis is in use. They are local, private copies of received audio and station metadata.
