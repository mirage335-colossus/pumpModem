# RS-44 station GUI before closing

**Matrix idle. No TX scheduled.** The send draft was empty and the local received list showed no signals. The [remote reception evidence](../../desktop/README.md) was collected separately. The simplex station GUI retained its own playback result and did not confirm delivery.

The [window and process record](identity.txt) connects X11 window `0x2600005` to PID 1402263. Its executable digest matches [the live station](../initial.txt) and the [desktop replay binary](../../desktop/inputs.sha256). The running image still had that digest even though the build path had been replaced and the Linux process link showed “(deleted)”. The process start shown by `ps` is local CST on January 1. All capture times below are UTC on January 2, 2027.

| UTC | Original station window | Retained information |
|---|---|---|
| 02:41:28 | [Initial view](current.png) | Idle, no scheduled TX, no local messages, playback result and DATA address |
| 02:42:13.545 | [Last TX](page3.png) | Device, opening setting, USB MOD and PCM |
| 02:42:14.292 | [Drive and meters](page5.png) | Playback reference and all four raw meter values with sample counts |
| 02:42:27.604 | [Bottom of pane](page8.png) | Station time and final satellite IF search state |
| 02:42:28.958 | [Returned to top](restored.png) | Schedule and final status after observation |

Only the read-only **Pass and radio** pane was scrolled. Two successive captures at the bottom were byte-identical. The screenshots overlap, preserving every displayed line. No radio, scheduling, message, prediction or recording controls were changed. The window remained open.

## Transcription

- The GUI reported scheduled TX playback complete and delivery unconfirmed. The window opened at 01:55:22.240 UTC. Audio DATA committed at 01:55:24.288 UTC, delay +2.048 s, address **878347131**.
- Last TX was RS-44 V/u, `/dev/ttyUSB0`, `hw:CARD=CODEC,DEV=0`. The opening RF setting was 30.00 W nominal. RF POWER was unavailable at keying. USB MOD was 44/255. Both PCM channels showed 120/128, −8.00 dB, on, using the borrowed −8 dB reference. The [earlier live evidence](../README.md#clock-and-audio) retains the subsequent mixer restoration.
- The four raw readings each had **307 observations**. PO peaked at 170/255 and ALC at 57/255. SWR maximum was 0/255 and Vd minimum was 110/255. The radio values were uncalibrated. Delivered RF watts were unmeasured.
- At closeout the GUI reported **Previous IC-7100 absent**. This describes the later idle state. It does not date the disconnection. Track Matrix was waiting for a pass. The next local 5° crossing shown was TO-108 at 21:24:34 CST, peak 18.5°, geometry only.
- The satellite IF was searching at 0.000 Hz from search centre with prior 0.000 Hz. No interrupted-search details followed. This was the idle search display, separate from the measured offsets in the [web recordings](../../analysis/README.md).
- Auto target, Auto TX power, 6 dB margin, Typical RX noise, Public Amateur and FEC 0 were visible. Record pass and Log TX were unchecked. The retained summary had no individual meter timeline or exact orbit epoch for the earlier reservation.
