# SO-131 station evidence, 2 January 2027 UTC

The operator armed **`ab3pi`** in the ordinary Data Pump GUI. It committed a single 20.480 s Matrix word at **04:09:08.352 UTC**, or **10:09:08.352 pm CST on January 1**. CI-V PTT was verified, the USB codec accepted the expected frame count and the GUI reported playback complete. The station explicitly left delivery unconfirmed. The IC-7100 was simplex. Remote reception requires independent evidence.

## Reservation and station

The [window record](0x2400005.txt) and [device and executable check](binary.txt) identify window `0x2400005`, process 1590660, radio port `/dev/ttyUSB0` and the capture side of card 2. Both the running executable and the preserved copy had SHA-256 `876bbe7efe645111843e75d0dc4246f70935af4f5eeba306ebc9b82ffa68af52`. This is the same process and [modified build](../../../JO-97/20270102-0340/station/build.txt) used for JO-97. Its embedded revision `94826f1ca97c` alone does not establish binary identity.

The forecast used the [Cedar Park setup](../../../JO-97/20270102-0340/station/035019.png) from that session, 30.5129° N, 97.8187° W and 286 m MSL with 5 mi uncertainty. The operator reported vertical antennas, no external amplifier and local supervision. No physical survey established antenna gain or the precise location within that radius.

| View | What the station showed |
|---|---|
| [Armed GUI](0x2400005.png) | SO-131 / UNNE-1B, Public Amateur, FEC 0. Uplink 145.925 MHz and downlink 436.888 MHz. Single-user experimental USB-D direct FSK, transparent Mode 1 required. No local pass recording or TX log selected |
| [Reserved path](detail-3.png) | Auto, 6 dB reserve, 50% broadcast area reference, 50 W nominal, estimated word margin 8.4 dB. Vertical station losses include 3 dB installation loss at each end |
| [Word length](detail-6.png) | 10 looks, four copies, 16 positions, 62.5 Hz spacing and 6.25 baud. One word contains 128 tone holds of 0.16 s. The GUI allows five quiet receive slots beyond RF playback |
| [Placement](detail-9.png) | Stepped TX, audio center 1531 Hz, SO-131 correction bounded from −1000 to +937.5 Hz, no active beacon corrections |
| [Instantaneous forecast](detail-12.png) | Capture margin 21.3 dB, assumed 250 mW EIRP on capture, 151.5 dB downlink loss, useful 38.6 dB-Hz, 2 s relay gap estimate. This conditional estimate at the current geometry differs from the reservation's limiting margin |
| [Before keying](040907.png) | GUI preparing TX and CI-V PTT verified. Actual DATA start comes from the playback receipt |
| [Playback](040909.png) and [last TX view](040928.png) | One 10-bit word and a changing uplink reference |
| [Return to receive](040929.png) and [commit receipt](post-1.png) | Window opened at 04:09:06.304. The GUI committed the next opening, 2.048 s later, at address **878351049**. Auto RX listed two word durations |
| [Last observation](041042.png) | Receiving, TX quiet, no scheduled TX, empty draft, no local signals, playback complete and delivery unconfirmed |

The [pane timestamps](pane-times.txt) document the scroll sequence. Screenshots retain the distinct observations, including the pane [returned to the top](post-restored.png). Before this transmission the retained **Last TX** section belonged to [JO-97](../../../JO-97/20270102-0340/station/README.md#last-tx-and-meter-readings). The postflight images explicitly identify SO-131.

## Settings and meters

The [last transmission](post-14.png) shows IC-7100 USB playback on `hw:CARD=CODEC,DEV=0`, opening 50.00 W nominal, RF POWER unavailable at keying and USB MOD 44/255. Both PCM channels were on at 120/128 (−8 dB, borrowed reference). The later [playback view](post-12.png) shows both channels at 105/128 (−23 dB).

The [retained raw extrema](post-18.png) came from **11 readings per meter**.

| Meter | Raw indication |
|---|---:|
| PO peak | 207/255 |
| ALC peak | 12/255 |
| SWR maximum | 0/255 |
| Vd minimum | 146/255 |

These indications are uncalibrated. They do not establish radiated power, a voltage, an SWR ratio or an uninterrupted carrier. [The bottom of the pane](post-35.png) retains the meter summary and subsequent receiver search state. With **Log TX** off, the station did not retain a per-reading meter timeline.

## Orbit and clock

Both [04:08:13](detail-15.png) and [04:09:43](post-8.png) show **TLE 2.2 d**. The [GUI](../../../../../src/gui/matrix/satellite_panel.cpp) formats the selected orbit age to one decimal day. At 04:09:43 the [station cache](../predictions/cached-OMM.kvn) was about 2.18 d old. The current [CelesTrak record](../predictions/101101-OMM.kvn) was about 0.99 d old and the [AMSAT GP](../predictions/preflight.md) about 1.52 d old. Only the cached age matches among these three. The rounded value cannot uniquely identify the in-memory epoch. The fresh elements supported the independent check and [receiver geometry](../geometry/README.md). Relative to the cache, the [04:09:06–04:09:29 comparison](../predictions/scheduled-check.txt) found at most 2.722 Hz uplink, 8.149 Hz downlink and about 0.009° elevation difference. All four forecasts covered DATA above 44°.

The system reported active NTP and synchronization [before](time.txt) and [after](postflight-service.txt) the pass. Independent [read-only checks](../../../RS-44/20270102-0150/station/timecheck.py) estimated server-minus-host offsets. Positive means the server was ahead.

| UTC | Google, ms | Cloudflare, ms | Pool, ms |
|---|---:|---:|---:|
| [04:04:56–57](ntp.tsv) | +9.305 | +3.197 | +1.694 |
| [04:08:12](recheck-ntp.tsv) | +8.898 | +49.202 | +8.126 |
| [04:11:14](postflight-ntp.tsv) | +17.247 | +15.895 | +19.848 |

The +49.202 ms reading had the longest round trip, 107 ms. Unknown path asymmetry limits all three estimates. The service [before](clock.txt) and [after](postflight-clock.txt) still showed the same last synchronization packet, count 1918 and offset −47.679 ms. Those are two observations of one older estimate. The host clock was left under its normal service.

## Audio device and timing

The [device snapshot](during.txt) identifies thread 1670231 of process 1590660 as the owner of `pcmC2D0p` on the Burr-Brown USB Audio CODEC. Playback was running and capture stopped. [Parameters](playback-params.txt) show interleaved S16_LE stereo at 48 kHz, 1200-frame period and 4800-frame buffer. The dated [observer](observe.py) sampled [ALSA status and left mixer level](alsa.tsv) without controlling playback.

* First PREPARED sample at 04:08:57.202. The first sampled −8 dB mixer level was at 04:09:06.553. All 21 sampled levels during RUNNING were −8 dB.
* The [first trigger observation](trigger.txt) and [complete audit](playback-check.txt) map the ALSA trigger to **04:09:08.353823**, 1.823 ms after the committed opening on the host clock. The audit uses the median wall-minus-monotonic difference, which spanned 0.0072 ms. Both observations share that clock. They cannot measure USB-to-RF delay or absolute UTC error.
* All 366 RUNNING hardware-pointer samples increased. DRAINING began by 04:09:28.767 with **983,040 frames submitted**, exactly 20.480 s. The scheduled word end was 04:09:28.832. Playback was closed by 04:09:28.878. The left mixer was back at −23 dB by 04:09:29.599.

## Doppler and WideIF

The [fifty RF shift readings](dials.source) follow the [observer times](observation.log). Each digit was matched against the ten fixed-width glyphs in [the same GUI's earlier screenshots](../../../JO-97/20270102-0340/station/dials.source), independently of orbit expectations. The [comparison](dials.tsv) uses the [fresh site range rate](../geometry/fresh.csv) and `q = 1 − range_rate_km_s / 299792.458` at the integer second of each screenshot request. Reference categories describe which GUI quantity the readings match.

Every row has its original 1920 × 1000 station window. Append `.png` to
the six-digit UTC stamp in the first column of `dials.source`. The sequence
includes [early receive tracking](040617.png), [the last seconds of
playback](040928.png) and [the return to the downlink](040932.png).
Use these frames to check the displayed digits and the switch between
references. The screenshot request time has one-second resolution.

| Display reference | Model in Hz | Readings | Mean difference, Hz | Range, Hz |
|---|---|---:|---:|---:|
| [12 kHz IF RX](detail-18.png) before preflight and after TX | `436888000 × q` | 23 | −22.50 | −71.47 to +9.72 |
| [USB receive dial](040842.png) during preflight | `436888000 × q − 1650` | 5 | −36.13 | −56.52 to −5.86 |
| [Stepped USB-D TX](040906.png) including preparation | `145925000 / q − 1531` | 22 | +12.85 | −8.13 to +32.95 |

The [stepped placement](../../../../../src/gui/matrix/satellite_transfer.cpp) shifts the nominal 1650 Hz audio reference to 1531 Hz. The TX field rose from [145922512 Hz](040857.png) during preparation to [145923674 Hz](040928.png) near the end. The IF receive reference resumed at [436887223 Hz](040929.png). Differences include screenshot timing, refresh, radio command cadence and lead, and orbit choice. These readings confirm changing GUI references. They cannot measure actual oscillator error.

At [04:09:43](post-8.png) the physical receiver was shown as 12 kHz IF, with a ±3170 Hz acquisition range, −500 Hz prior, digital center 12000 Hz and a distinct Matrix carrier search of ±291.62 Hz. Those displayed settings establish configuration only. They cannot establish receiver sensitivity, relay activity or frequency-error tolerance without a recorded return.

Run these stored-data checks inside this directory. Neither command accesses a radio.

```sh
python3 check.py | diff -u playback-check.txt -
python3 dials.py | diff -u dials.tsv -
```
