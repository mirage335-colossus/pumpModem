# AO-73 pass · operating context and housekeeping

2 January 2027 UTC. The operating schedule and fresh observer reports
supported attempting reception. They did not establish that a particular
uplink was relayed or identify a received message.

## What the spacecraft reported

The [predicted eclipse](../orbit/thermal-events.tsv) ran from 10:42:37
to 11:05:08 UTC. All 11 distinct telemetry frames with ground receipt
times inside the [scheduled interval](../orbit/orbit-check.txt) showed
eclipse, no safe mode and valid power-system, radio and PA data. This
agrees with the shadow prediction. The spacecraft did not supply an
explicit transponder state in this feed.

The table groups unique frames by warehouse receipt time relative to
10:51:26–10:56:13 UTC, using the schedule as a coarse reference. It
excludes the two preliminary observations below. For each group, take
the minimum, median and maximum of the displayed PA forward power and
the median of the PA current. Values follow the website's field mapping
described below.

| Group | First to last receipt, UTC | Frames | Forward power, mW (min / median / max) | Median current, mA |
| --- | --- | ---: | ---: | ---: |
| Before | 10:46:50–10:51:25 | 12 | 39.0 / 43.3 / 206.9 | 41.3 |
| During | 10:51:55–10:55:55 | 11 | 43.2 / 158.5 / 293.7 | 76.2 |
| After | 10:56:20 | 1 | 47.8 / 47.8 / 47.8 | 43.2 |

The largest reading during the window was at 10:53:05 UTC. A large
reading of 206.9 mW already occurred at 10:50:35, 51 seconds before
the scheduled start. The PA amplifies both the beacon and all relayed
users. Even though the median PA current and power increased together
during the window, the observations cannot identify the contributing
stations or measure the power of a particular signal. Do not use the
ratio of these medians as an SNR or a sensitivity margin.

## Sources and limits

* At 10:47:18 UTC the [FUNcube operating guide](https://funcube.org.uk/overview/)
  described ordinary eclipse operation plus continuous weekend service
  from Friday evening through Sunday evening UTC. This was a Saturday.
  The inverting nominal band maps 435.150–435.130 MHz LSB to
  145.950–145.970 MHz USB. The guide warns that temperature may put the
  passband up to 15 kHz high. This caution does not measure the offset
  in this pass or identify how much spectrum any ground radio captured.
  [AMSAT's 4 October 2026 bulletin](https://www.amsat.org/ans-277-amsat-news-service-weekly-bulletins/)
  documents deviations from the general schedule. It describes nearly
  a year of continuous transponder service, a switch to high-power
  telemetry for World Space Week, and a planned return on 12 October.
  No pass-specific command record was available here.
* At 10:47:19 UTC [AMSAT’s linear list](https://www.amsat.org/live-linear-satellites/)
  confirmed the bands and separate 145.935 MHz BPSK telemetry. Its summary
  mentions eclipse operation. The [AMSAT satellite guide](https://www.amsat.org/two-way-satellites/ao-73-funcube-1/)
  describes nominal 30 mW and 300 mW beacon levels. The
  [FUNcube PA description](https://funcube.org.uk/space-segment/pa-board/)
  lists the shared beacon and transponder PA and sensors. The project
  asks operators to limit the uplink to 5 W into 7 dBi, about 14 dBW
  isotropic before losses. This describes a reference station, not the
  tested station's measured gain, power or antenna pattern.
* Satellite status data: [AMSAT](https://status.amsat.org/).
  [Mode-specific query](https://status.amsat.org/api/v1/sat_info.php?name=AO-73_%5BU%2Fv%5D&hours=48)
  at 10:47:18 UTC returned 23 reports in 48 hours, all marked heard.
  The latest were at 03:40, 07:05 and 08:47:34 UTC on 2 January.
  A [three-hour recheck](https://status.amsat.org/api/v1/sat_info.php?name=AO-73_%5BU%2Fv%5D&hours=3)
  at 10:58:48 included one additional report dated 10:46:00 UTC,
  again marked heard. That reported time precedes the scheduled
  transmission. Reports can appear after their stated observation time.
  [Archived observations](amsat-observations.json) keep the reported
  times and, in the initial query, two-character grid fields. Callsigns
  and precise grids are omitted.
  The query is rolling. The generic identifier AO-73 did not select this
  mode. The newer reports endpoint returned HTTP 404 on this server.
* [FUNcube real-time display](http://data.amsat-uk.org/ui/fc1-fm)
  checked at 10:47:20 UTC references the
  [warehouse JSONP endpoint](http://data.funcube.org.uk/fcdwfuncube1/data/realtime?callback=telemetry).
  Its HTTP transport is unauthenticated. The HTTPS hostname did not
  validate in this environment. The observations here use the public
  HTTP source, with no certificate bypass. We parsed the payload as data
  and did not execute the wrapper.

## Interpreting the files

[Housekeeping samples](housekeeping.jsonl) include host request and
response UTC, HTTP server Date, warehouse ground receipt `createdDate`,
sequence and frame, cumulative packet count and the number of receiving
sites. The two preliminary observations below were read separately,
before starting 25-second sampling. Warehouse times have no explicit zone
in the payload and agree with contemporaneous UTC reception. Do not use
`satelliteTime` for alignment. The spacecraft time in the first poll was
7 January at 18:41:23 while reception was 2 January at 10:46:50.
The [flight format, pages 6–8](https://funcube.org.uk/wp-content/uploads/2010/11/funcube-1-downlink-data-spec_ver1-as_flown.pdf#page=6)
specifies real-time housekeeping once per five-second frame. Polls at
25-second intervals necessarily skip many frames. A query can also
return the previous frame if no newer observation reached the archive.
Sampling gaps do not establish physical packet loss, the coverage of
any local receiver, or a transmitter duty cycle.

All 32 requests from 10:46:55.965 to 10:59:50.968 UTC succeeded. Grouping
by `sequenceNumber` and `frameType` gave 24 unique frames at 24 distinct
ground receipt times, 20 to 35 seconds apart. The last nine responses
all carried sequence 1051479, frame 16, received at 10:56:20. The final
response at 10:59:51.317 was 211 seconds after that receipt. The single
post-window frame cannot establish a sustained return to lower power.

All 24 distinct frames agreed on the five health flags described above.
The EPS reboot count stayed at 1475. The indicated PA temperature fell
from 34.4 to 29.9 °C between the first and last distinct observations.
This temperature sensor alone cannot establish the oscillator's
temperature or convert a thermal trend into frequency drift.

| Ground receipt UTC | Eclipse | Safe | PA valid | Displayed forward / reverse (mW) |
| --- | --- | --- | --- | --- |
| 10:46:05 | yes | no | yes | 42.2 / 6.8 |
| 10:46:30 | yes | no | yes | 41.1 / 6.4 |

The [as-flown data format, page 8](https://funcube.org.uk/wp-content/uploads/2010/11/funcube-1-downlink-data-spec_ver1-as_flown.pdf#page=8)
distinguishes receiver and PA fields, eclipse, safe mode and validity.
The actual JSON responses lacked the display's proposed top-level
`satelliteMode` and `transponderState` fields. Low baseline PA readings
and eclipse are consistent with transponder operation.

The warehouse UI maps **forward** power to `paDTO.txRevPwr` and
**reverse** power to `paDTO.txFwdPwr`, contrary to the JSON names.
Both original fields are preserved. Values described as forward or
reverse here follow the displayed assignment. They are indicators for
the shared PA, not separately calibrated Matrix signal power.
The [FUNcube Dashboard notes](https://download.funcube.org.uk/FUNcube_Dashboard_Notes_Release_1-6.pdf#page=14)
label the radio-board RSSI and Doppler as command receiver readings.
Do not convert them to the Matrix uplink SNR, transponder translation
error, link margin or downlink path loss. Derive those quantities from
the appropriate audio or IQ and timing observations where supported.
