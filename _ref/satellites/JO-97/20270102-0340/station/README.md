# Cedar Park station, JO-97, 2 January 2027 UTC

The operator armed **`ab3pi`** in the ordinary Data Pump GUI. It committed one 245.760 s word at **03:51:58.208 UTC**, or **9:51:58.208 pm CST on January 1**. The GUI verified CI-V PTT and reported playback complete. It explicitly left delivery unconfirmed. The [remote measurements](../analysis/README.md) use separate receivers. The station USB codec's capture interface was stopped during playback.

## Station and live settings

The [initial window](0x2400005.png) and [process record](0x2400005.txt) tie window `0x2400005` to process 1590660, `/dev/ttyUSB0` and the card 2 capture endpoint. The [running executable](during.txt) and [copy for desktop replay](binary.sha256) had SHA-256 `876bbe7efe645111843e75d0dc4246f70935af4f5eeba306ebc9b82ffa68af52`. The [embedded revision](build.txt) is `94826f1ca97c` with a modified working tree. A checkout at that revision alone cannot establish binary identity.

The [station map](035019.png) shows Cedar Park TX, 30.5129° N, 97.8187° W, 286 m MSL, 5 mi uncertainty and no particular RX target. The operator reported an IC-7100, vertical antennas, no external amplifier and local supervision. Actual site within the radius, antenna pattern and RF output were unmeasured.

| Station view | Observation |
|---|---|
| [Reservation](pre-restored.png) | JO-97 U/v, Public Amateur, FEC 0, nominal 435.104 MHz up and 145.871 MHz down, −6000 Hz channel offset |
| [Area and energy](pre-1.png) | Broadcast 50% area reference, Auto, 6 dB reserve. Predicted word margin 9.5 dB, weakest sample 7.0 dB |
| [Timing](pre-6.png) | 225 s target, 245.8 s planned, CI-V PTT, five receiver quiet slots outside the RF window, finish by 03:56:16 UTC |
| [Drive and stepping](pre-9.png) | Auto elevation PEP, 20.3 W nominal opening setting, USB target 58%, Auto courtesy factor 100%, stepped TX with 1531 Hz center |
| [Weakest modeled path](pre-13.png) | 154.0 dB uplink loss, 147.0 dB downlink loss, 3.234 mW carrier EIRP. The limiting word forecast was 28.4 dB-Hz |
| [On air](035209.png) | CI-V PTT verified, one 10-bit word, 0.78125 Hz rate and 62.5 Hz spacing. [The reference](../analysis/observed-tones.tsv) has 192 holds of 1.28 s, six copies, 80 looks |
| [After playback](post-2.png) | Window 03:51:56.160, DATA 03:51:58.208, delay +2.048 s, address **878350546**, Auto RX with six word durations |
| [Later view](after.png) and [identity](after.txt) | At 03:59:25 the same process showed TX quiet, no TX scheduled, an empty draft, no local signals and the retained playback receipt |

[Pane times](pane-times.txt) cover thirteen preflight and eight postflight scroll captures, with [the pane returned to the top](post-restored.png). **Record pass** and **Log TX** were unchecked. The changing postflight path estimates concern the current geometry. The [eighth postflight image](post-8.png) ends before the retained meter readings, which were recovered separately.

## Last TX and meter readings

The same [window and process](last-tx/0x2400005.txt) retained **Last TX · JO-97 U/v** while a later SO-131 reservation was pending. The [binary and devices](last-tx/binary.txt) match the JO-97 station. The [capture times](last-tx/pane-times.txt) span 04:08:16–04:08:20 UTC. Only the **Last TX** section describes the preceding JO-97 transmission. The surrounding IF search, tune and pass settings concern the later preparation.

The [device and opening setting](last-tx/detail-21.png) identify `/dev/ttyUSB0`, `hw:CARD=CODEC,DEV=0` and 20.30 W nominal. The [settings at keying](last-tx/detail-26.png) show RF POWER unavailable, USB MOD 44/255 and both playback channels on at 120/128 (−8 dB, borrowed reference). The [retained peaks and extrema](last-tx/detail-32.png) each had **155 readings**.

| Meter | Raw indication |
|---|---:|
| PO peak | 173/255 |
| ALC peak | 64/255 |
| SWR maximum | 81/255 |
| Vd minimum | 114/255 |

These uncalibrated summaries do not supply a time series, delivered watts, an SWR ratio or a voltage in volts. Both channels showed 105/128 (−23 dB) in the later playback view.

## Prediction and clock

At 03:56:28 [the display](post-8.png) reports **TLE 2.0 d**. The [panel](../../../../../src/gui/matrix/satellite_panel.cpp) calculates age from the selected orbit epoch and rounds to one decimal day. The [previous cached epoch](../predictions/cached-OMM.kvn) was 2.0218 d old, consistent with the display. The [new GP record](../predictions/43803-OMM.kvn) was 1.5019 d old and would display 1.5 d. The precise in-memory epoch remains unidentified. The new elements supported the [preflight comparison](../predictions/preflight.md) and [receiver geometry](../geometry/README.md). The two predictions differed by at most 0.092 s at the station pass events and by 3.471 Hz down and 10.353 Hz up on the [scheduled comparison grid](../predictions/orbit-check.txt). The [cache update](../predictions/publication.txt) occurred after the pass at 04:00:08.

The host reported active NTP and synchronization [before](timedatectl.txt) and [after](postflight-service.txt) the pass. Three [read-only queries](../../../RS-44/20270102-0150/station/timecheck.py) per check estimated the following server-minus-host differences. A negative sign means the host ran ahead.

| UTC | Google, ms | Cloudflare, ms | Pool, ms | Last time service offset, ms |
|---|---:|---:|---:|---:|
| [03:43:00](preflight-ntp.tsv) | −48.716 | −40.072 | −41.802 | [−37.544](clock.txt) |
| [03:50:15](recheck-ntp.tsv) | −23.800 | −37.085 | −26.505 | [−47.679](recheck-service.txt) |
| [03:58:40](postflight-ntp.tsv) | −8.470 | −0.241 | −5.594 | [−47.679](postflight-clock.txt) |

The last two service reports refer to the same NTP packet count. The independent estimates include network asymmetry. The station clock was left under its normal service. The GUI and local audio observations share that clock.

## Playback and return to receive

The [device snapshot](during.txt) identifies thread 1627335 in `datapump-gui` as owner of `pcmC2D0p`, the Burr-Brown USB Audio CODEC. [Playback parameters](playback-params.txt) show interleaved S16_LE stereo, 48 kHz, 1200-frame period and 4800-frame buffer. The [observer](observe.py) read [ALSA and the left PCM mixer](alsa.tsv) independently of the application.

* The first PREPARED sample was at 03:51:47.076. The first sampled −8 dB left mixer level occurred at 03:51:56.217. All 182 sampled levels during RUNNING were −8 dB.
* The [audit](playback-check.txt) maps ALSA's monotonic trigger to 03:51:58.208569 using the median wall-minus-monotonic difference. That is 0.569 ms after the committed opening **on the host clock**. The UTC mapping range was 0.0162 ms. USB buffering, RF onset and true UTC error remain separate uncertainties.
* All 611 RUNNING hardware-pointer samples increased. At 03:56:03.937 the device was draining with **11,796,480 frames submitted**, exactly 245.760 s. The calculated word end is 03:56:03.968. Playback was closed by 03:56:04.032 and the first sampled restored left level, −23 dB, was at 03:56:04.510. Compare the [last TX view](035604.png) with [the return to receive](035609.png).

The samples constrain timing, duration and device ownership. They cannot certify uninterrupted RF, correct audio at every sample, delivered watts or reception.

## Displayed Doppler

[All 63 screenshot times](observation.log) are represented in [display.tsv](display.tsv). Fifty-eight showed numeric RF shift, including 28 uplink readings during preparation and playback. Five [map](035019.png) views have no field. The transcribed digits were cross-checked against ten distinct fixed-width glyphs. [Eleven selected TX views](dials.source) also have a [direct comparison](dials.tsv) to the predicted uplink carrier.

The original 1920 × 1000 station window is preserved for every row of the
observer log. Append `.png` to its six-digit UTC stamp to check a transcription,
the visible mode and the progress of the waterfall. For example, compare
[earlier receive tracking](034300.png), [playback at 8%](035219.png) and
[later receive tracking](035719.png). The stamp identifies the screenshot
request to the second. Use the separate playback record for finer timing.

The RF shift moved from [435096564 Hz](035158.png) to [435114215 Hz](035601.png) over those eleven views, a rise of 17,651 Hz. For each screenshot's integer UTC second, let `q = 1 − range_rate_km_s / 299792.458` from the [Cedar Park calculation](../geometry/fresh.csv). The nominal ground carrier is `435104000 / q`. The [stepped LSB placement](../../../../../src/gui/matrix/satellite_transfer.cpp) adds 1531 Hz to that carrier for the dial. This differs from the 1775 Hz nominal audio reference used in the [receive profile](../analysis/protocol.md).

Across the eleven views, displayed shift minus ground carrier averaged +1556.68 Hz, median +1541.02 Hz. Across **all 28** uplink readings, displayed shift minus the predicted **dial** averaged +15.12 Hz, median +9.38 Hz, range −4.23 to +97.57 Hz. These equally weighted observations include display refresh, command cadence, tracking lead, screenshot timing and model differences. The screen establishes changing references. It cannot measure the actual emitted frequency or isolate spacecraft oscillator error.

From this directory, rerun the stored-data checks without accessing a radio.

```sh
python3 check.py | diff -u playback-check.txt -
python3 dials.py | diff -u dials.tsv -
```
