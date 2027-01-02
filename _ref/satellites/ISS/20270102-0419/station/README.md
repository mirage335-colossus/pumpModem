# ISS FM station evidence, 2 January 2027 UTC

## Final window before closing

At 04:44:22 UTC the [same window](closeout/window.txt) and [executable](closeout/identity.txt)
were in [map-only Screensaver mode](closeout/first.png). Auto clock and
automatic file saving were checked. The application's status reported no
audio or radio control. A read-only check of that process found no open
IC-7100 serial, sound or Matrix pass files. The [earlier playback receipt](post-1.png),
[complete meter panel](post-16.png) and [last receive view](043358.png)
were already saved before that mode change. See the operator's
[voice and spectrum observations](field-notes.md). The mode was left untouched.

## Reservation and operating configuration

The operator [armed `ab3pi`](armed.png) for ISS FM in the normal Data Pump GUI. The [window](0x2400005.txt) and [executable check](binary.txt) identify window `0x2400005`, process 1590660, CI-V port `/dev/ttyUSB0` and the card 2 capture endpoint. The running executable and the copy for isolated replay both had SHA-256 `876bbe7efe645111843e75d0dc4246f70935af4f5eeba306ebc9b82ffa68af52`. This is the same process and [modified build](../../../JO-97/20270102-0340/station/build.txt) as the earlier JO-97 and SO-131 passes. Revision `94826f1ca97c` alone cannot establish executable identity.

The [station map](042357.png) shows Cedar Park TX, 30.5129° N, 97.8187° W, altitude 286 m MSL, 5 mi uncertainty and no particular RX target. The operator reported an IC-7100, vertical antennas, no external amplifier and local supervision. The setup gives no independent measurement of antenna gain, precise location within that radius or radiated power.

| Station view | What the GUI showed before TX |
|---|---|
| [Message and channel](armed.png) | Public Amateur, FEC 0, 145.990 MHz up and 437.800 MHz down, no extra channel offset. Both **Record pass** and **Log TX** were unchecked |
| [FM and receive placement](settings-1.png) | FM-D uplink, 67.0 Hz CTCSS, upper sideband receive with a 900 Hz reference, USB dial 750 Hz below the FM carrier, 1650 Hz Matrix audio center and 2.2 kHz SSB |
| [Reserved path](settings-3.png) | Auto power, 50 W nominal, 50% broadcast area reference, 6 dB reserve and 14.0 dB estimated word margin. Station losses 4.4 dB TX and 3.2 dB RX include 3 dB installation loss per vertical |
| [Scheduling and waveform](settings-6.png) | 04:32:35 UTC reservation, expected finish 04:32:55 and deadline 04:33:10. One 20.48 s word, 31.25 baud, 62.5 Hz spacing, 16 positions, 20 copies, two looks. The 640 holds last 32 ms each. Five receiver quiet slots are outside RF playback |
| [TX plan](settings-9.png) | Stepped radio Doppler, 100% USB target, 50 W nominal, no active beacon corrections. Actual FM deviation was unmeasured |
| [Conditional link estimate](settings-12.png) | 22.7 dB opening capture margin. On capture the estimate assumed 5 W EIRP, 156.2 dB downlink loss, 7.2 dB RX allowance, 42.7 dB-Hz for the limiting word and a 1 s relay gap |
| [Radio details](settings-16.png) | IC-7100 USB, CI-V acknowledged, DATA MOD USB, USB MOD 44/255. This is a configuration readout before keying |

The [retained Last TX values before this pass](settings-20.png) belong to SO-131. They must not be assigned to ISS. The [preflight availability check](../predictions/iss-status.md) and nominal relay assumptions cannot establish repeater availability during this word.

## Orbit and time

At 04:25:55 [the GUI](settings-12.png) showed **TLE 1.7 d**. The [panel](../../../../../src/gui/matrix/satellite_panel.cpp) reports age since the selected epoch rounded to one decimal day. The [station cache](../predictions/cached-OMM.kvn) was about 1.68 d old then. The [current CelesTrak record](../predictions/25544-OMM.kvn) was about 0.39 d old and the [AMSAT bulletin](../predictions/preflight.md) about 0.65 d old. Only the cache agrees among those three. The display cannot identify the exact in-memory epoch.

The fresh elements supported the [native check](../predictions/scheduled-check.txt) and [receiver geometry](../geometry/README.md). They place the station peak at 04:32:53 UTC, elevation 32.007°. Relative to the cache, the predicted peak moved 0.138 s later. The maximum nominal carrier differences on the 04:32:35–04:32:59 UTC grid were about 4.57 Hz up and 13.69 Hz down.

The system reported active NTP and synchronization [before](time.txt) and [after](postflight-service.txt) the pass. The service's last packet advanced from [1918, −47.679 ms](clock.txt) to [1919, +21.516 ms](postflight-clock.txt). The independent [time checks](../../../RS-44/20270102-0150/station/timecheck.py) below use server time minus host time. Network delay asymmetry limits their accuracy.

| UTC | Google, ms | Cloudflare, ms | Pool, ms |
|---|---:|---:|---:|
| [04:21:02](ntp.tsv) | +18.943 | +12.077 | +17.758 |
| [04:31:38](recheck-ntp.tsv) | +11.503 | +9.365 | +5.808 |
| [04:33:38](postflight-ntp.tsv) | +5.256 | +6.787 | +9.542 |

## Scheduled transmission

The [completed reservation](post-1.png) gives **04:32:35.328 UTC** for the opening and **04:32:37.376 UTC** for committed DATA. The GUI used address **878351737**, one 2.048 s step later. The committed 20.480 s word ends at **04:32:57.856**, within the original deadline. The GUI changed from [verifying PTT](043235.png) to [CI-V PTT verified, satellite playback](043237.png). It still showed verified playback at [04:32:57](043257.png) and resumed [receive tracking](043259.png) by 04:32:59. The application explicitly left delivery unconfirmed.

The [device snapshot](during.txt) identifies audio thread 1710561 of the same GUI process, serial port and card 2 playback endpoint. The Burr-Brown USB Audio CODEC showed playback running and capture stopped. [Parameters](playback-params.txt) give interleaved S16_LE stereo at 48 kHz, 1200-frame periods and a 4800-frame buffer. The [observer](observe.py) sampled [ALSA status and the left mixer](alsa.tsv) independently of the GUI.

* First PREPARED observation at 04:32:26.643. The left mixer first showed −12 dB at 04:32:35.607. All 20 sampled RUNNING levels were −12 dB.
* The [first trigger observation](trigger.txt) and the [full audit](playback-check.txt) map the ALSA trigger to **04:32:37.378371**, 2.371 ms after the committed opening on the same host clock. The median mapping used the logged wall-minus-monotonic differences, whose total range was 0.016 ms. Neither the mapping nor the hardware pointer measures USB-to-RF latency or absolute UTC accuracy.
* All 366 RUNNING hardware-pointer observations increased. At 04:32:57.792 DRAINING showed **983,040 frames submitted**, exactly 640 holds × 32 ms × 48 frames/ms. The last observed hardware pointer was 980,400. Playback was closed by 04:32:57.906 and the left mixer was back at −23 dB by 04:32:58.847.

The [ISS keying record](post-12.png) shows both playback channels at 116/128, −12 dB, USB MOD 44/255 and an opening setting of 50 W nominal. RF POWER readback was unavailable. The [ISS meters](post-16.png) report PO maximum 227, ALC maximum 98, SWR maximum 0 and Vd minimum 106. Each statistic covers twelve raw readings on a 0–255 scale. They cannot establish RF watts, SWR in physical units, antenna efficiency or correct modulation. The earlier −8 dB reference and different meter extrema in [the preflight view](settings-20.png) belong to the prior pass.

## Doppler references and WideIF

The [63 timestamped views](observation.log) span 04:23:57–04:33:58. [RF shift digits](dials.source) were read by exact glyph comparison with [the same GUI's earlier screenshots](../../../JO-97/20270102-0340/station/dials.source), independently of the orbit predictions. Two map views lacked this field. The [first](042735.png), [second](042759.png) and [third](042823.png) receive-only survey views showed zero usable arcs and an RF shift 2800 Hz above the USB-D value in the footer. The 145804431 Hz survey reading was a receive reference. These five rows are excluded from the main-channel statistics.

The [comparison table](dials.tsv) uses the [fresh Cedar Park predictions](../geometry/fresh.csv) at the whole UTC second each screenshot request began. With `q = 1 − range_rate_km_s / 299792.458`, differences below are display minus prediction. The receive references follow the [ISS FM placement](../../../../../include/datapump/matrix/fm.hpp) and [satellite link calculation](../../../../../src/gui/matrix/satellite_link.cpp).

| Display reference | Prediction in Hz | Readings | Mean difference, Hz | Range, Hz |
|---|---|---:|---:|---:|
| [USB receive dial](043220.png) | `437800000 × q − 750` | 11 | −12.74 | −58.42 to +0.10 |
| [WideIF receive center](post-8.png) | `437800000 × q + 900` | 25 | −28.49 | −85.24 to −0.46 |
| [FM-D uplink](043237.png) including preparation | `145990000 / q` | 22 | +19.47 | +4.76 to +34.77 |

The displayed TX frequency rose from [145989167 Hz](043226.png) during preparation through [145989486 Hz](043237.png) to [145990155 Hz](043257.png). WideIF resumed at [437800285 Hz](043259.png) and decreased to [437795430 Hz](043358.png). The differences include screenshot timing, GUI refresh, radio command lead and cadence, and orbit choice. They show changing Doppler references without independently measuring the transmitted carrier.

The [04:33:12 panel](post-8.png) showed 12 kHz IF, a ±2649 Hz acquisition interval about a zero prior, digital center 12000 Hz and a separate Matrix carrier search of ±292.10 Hz. Its current 19.3 dB margin and 48.7 dB-Hz estimate described that later geometry. The [preflight plan](settings-12.png) reported 14.0 dB and 42.7 dB-Hz for the limiting word. Both are forecasts. After TX the GUI displayed [tracking at −1078.125 Hz](post-16.png) and [still showed that offset](post-28.png) several seconds later. The [last view](043358.png) showed no received signals and no scheduled TX. A tracking offset alone cannot identify the transmitter or demonstrate a decode. The simplex radio's stopped capture during playback leaves contemporaneous downlink recovery and sensitivity to the external recordings.

The [pane timestamps](pane-times.txt) index all scroll observations, including repeated map and overlapping detail views. This archive retains representative panels, the [restored preflight](settings-restored.png) and [restored postflight](post-restored.png) views, plus every timestamped observer image.

Run the stored-data checks from this directory. Neither command accesses the station.

```sh
python3 check.py | diff -u playback-check.txt -
python3 dials.py | diff -u dials.tsv -
```
