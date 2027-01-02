# The on-air station

The operator armed [this GUI](armed.png) with `ab3pi`, Public Amateur, FEC 0, Matrix FSK, Auto power, Auto drive and a 6 dB reserve. The [location view](station-location.png) shows Cedar Park, Texas, 30.5129° N, 97.8187° W, 286 m, 5 mi uncertainty and no specific receiver target. The [process identity](initial.txt), [device check](device.txt) and [during-playback check](during.txt) tie the ordinary executable to the IC-7100 USB CODEC and serial port. No other transmitter was started. Local display time is CST, six hours behind UTC.

| UTC on 2 January 2027 | Observation |
|---|---|
| [01:52:13](015213.png) | The RX frequency field shows 435641164 Hz. The fresh [Cedar Park geometry](../geometry/CP.orbit) gives 435641164.178 Hz. This is one comparison of the displayed RF reference. The hardware IF placement is a separate quantity. |
| [01:55:02](015502.png) | Auto drive lists the −8 dB reference. The scheduled channel uses 145.969 MHz uplink and 435.636 MHz downlink before the −2.6 kHz RS-44 receive correction. |
| [01:55:24](015524.png) | The GUI enters Matrix transmitting. The [01:55:30 view](015530.png), [01:58:15 view](015815.png), [peak vicinity](015928.png) and [descending view](020129.png) show changing TX RF shift and progress. |
| [02:03:35](020335.png) to [02:03:37](020337.png) | Playback finishes and the GUI returns to receive. |
| [02:11:24](post-021124.png) | The GUI reports playback complete, delivery unconfirmed. The window opened at 01:55:22.240, audio DATA was committed at 01:55:24.288, delay +2.048 s, address 878347131. No TX remains scheduled. This distinguishes the window opening from the actual start. |

## Clock and audio

The host was already synchronized. Six [initial NTP samples](../predictions/clock-observations-20270102T0144Z.txt) had median server-minus-host +2.66 ms. At 01:53:41 the [read-only repeat](preflight-ntp.tsv) gave −3.092 and −4.349 ms on the two lower-delay paths and −69.092 ms on a 185.252 ms round trip. The [synchronization service](preflight-timesync.txt) reported +4.467 ms. These estimates are subject to path asymmetry. The GUI's FT4/FT8 agreement indicator measures a separate process. No manual clock adjustment was made.

Run `python3 check.py` here to audit [the playback log](alsa.tsv). ALSA's monotonic trigger mapped to 01:55:24.288392 UTC, within 0.4 ms of the committed instant on the same host clock. The 958 RUNNING observations had increasing hardware pointers. The DRAINING sample shows all 23,592,960 frames submitted and 23,592,480 in the hardware counter. The device was closed by 02:03:35.888. The implied 491.520 s duration ends at 02:03:35.808. [Hardware parameters](playback-params.txt) show 48 kHz stereo S16_LE. See [the checks](playback-check.txt). Sampling cannot rule out every shorter transient. This station was simplex with local recording and TX logging unchecked. Only the remote recordings can test reception of this transmission.

The [Last TX summary](meter2.png) shows a nominal opening RF setting of 30 W with no RF POWER readback at keying and USB MOD 44/255. All 356 running left-channel mixer reads gave 120/128, −8 dB, enabled. The GUI confirmed both channels and restoration to 105/128, −23 dB. The [raw meter summary](last-tx.png) has 307 observations per meter. PO peaked at 170/255 and ALC at 57/255. SWR maximum was 0/255 and minimum Vd 110/255. No calibrated RF watts or physical SWR can be derived from these numbers. The profile says 100% of Auto. There is no per-second hardware power trace.

## Warning during playback

The footer in the TX screenshots says “Satellite control released · Radio state unknown, verify dials and split.” The operator was alerted. The process continued to own both devices and played the complete train. Two independent downlinks recovered the matching public word. The exact event that originally set the warning was not logged.

A retained warning could mask a newly verified radio session in `SatellitePanel::console_notice()`. The live monitor checks the requested split and USB modulation, verifies physical TX, and requires recurring playback heartbeats. A separate display correction gives an active error or verified monitor state priority, with the retained text labeled **Previous handoff**. It preserves the warning when inactive. The archived desktop replays and this pass use the same original GUI binary. The display correction was tested separately with an emulated radio.

Status collection used read-only ALSA counters, mixer queries and snapshots of the Data Pump window. The window was restored when minimized and the status pane was scrolled for Last TX. No message, radio, PTT or schedule controls were operated by the observer. The original observation script is specific to this date, window and device.

## Displayed Doppler during the pass

The [54 RF shift readings](rf-shift.tsv) come from the station window. Fixed-width glyphs in the RF shift field were grouped by their pixel patterns and read as digits, independently of the orbit computation. The table preserves the readings between 01:52:13 and 02:04:09, covering the changes of reference at TX preparation and release. The selected screenshots above illustrate the series. The UTC column gives the integer second when the screenshot command started. It is not the instant of the latest CI-V command.

For comparison use the [Cedar Park range rate](../geometry/CP.orbit) in km/s at that second and set `q = 1 − rate/299792.458`. The predicted receive center is `435633400 × q` Hz, with the ordinary USB dial 1650 Hz lower in the three samples just before TX preparation. The expected stepped LSB dial is `145969000 / q + 1531` Hz. The [uplink placement](../../../../../src/gui/matrix/satellite_transfer.cpp) moves the 1650 Hz reference by −119 Hz to center the asymmetric tone grid. That adjustment had also been verified in the [previous stepped transmission test](../../20270101-wideif/TX.md). Round predictions to the nearest hertz. Reference labels are based on which application quantity the number matches.

The 38 TX-side samples from preparation through playback track within 10 Hz of the integer-second prediction. The displayed value moves from [145968475 Hz](015524.png) at the start of playback to [145972573 Hz](020335.png) at the end, a 4098 Hz change. The other 16 readings are within 9 Hz of their respective receive references. These differences include screenshot timing, display and command cadence, and the command's tracking lead. The comparison checks the GUI's moving references. The screen cannot verify both hardware registers simultaneously or measure RF frequency error.

## Before closing the station window

The [final window record](closeout/README.md) covers the complete **Pass and radio** pane from the same process at 02:41–02:42 UTC. It preserves the final receiver state, remaining schedule, settings at keying and all four meter summaries after the IC-7100 was reported absent. The earlier snapshots above retain the radio and playback restoration details that were no longer visible.
