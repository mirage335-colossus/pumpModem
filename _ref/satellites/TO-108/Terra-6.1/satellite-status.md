# TO-108: identity, radio payload and observed behavior

Research snapshot: 2026-12-29 UTC. The live resources below can change, and a
catalog entry is not a measurement during the proposed pass. This is a bounded
source search, not an exhaustive survey of all observations or social media.

## What is known and what it means for the next pass

**TO-108 is CAS-6 on Tianqin-1 (TQ-1), normally cataloged as NORAD 44881,
international designation 2019-093C.** An [earlier identification review](../../../satellite/Astra-6.3/operational-ssb-satellites.md#intermittent-or-unconfirmed-linear-payloads)
records a conflicting historical CelesTrak label at 44879. Match the station's
actual element set and timed radio observations; naming alone is not proof. It is a **linear inverting U/v transponder**, not an FM repeater.
The catalog identity is corroborated by [SatNOGS DB](https://db.satnogs.org/satellite/44881/)
and the designation announcement in [AMSAT's 2020 bulletin](https://www.amsat.org/page/94/?cat=omwfxnzbewlxq).
A successful comparison against another satellite does not establish that the
TO-108 radio payload is available or healthy.

The [AMSAT linear satellites directory](https://www.amsat.org/live-linear-satellites/),
updated October 31, 2026, lists its transponder as intermittent, approximately
**2 seconds on and 5 seconds off**, and both beacon channels as **carrier only**.
This is a strong, specific prior for both the interruption and lack of decodable
telemetry in the user's report. It is **not a fresh, independently verified
measurement of the imminent pass**, an exact clock, or proof that a particular
silence was caused by the satellite. The [individual AMSAT page](https://www.amsat.org/two-way-satellites/to-108/),
last updated April 27, 2025, likewise gives 2/5 seconds and says the root cause
was being investigated. An earlier interval of minutes-on was reported in
2021, so assume neither stationary duration nor continuous periodicity.

| Quantity | Nominal spacecraft-frame value | Meaning and limits |
|---|---:|---|
| Uplink | 435.270–435.290 MHz, LSB/CW | 20 kHz linear passband, not the entire proposed 430–450 MHz sweep |
| Downlink | 145.935–145.915 MHz, USB/CW | Inversion: high uplink maps to low downlink |
| Center pair | 435.280 / 145.925 MHz | Nominal relation, not a measured frequency on this pass |
| CW beacon | 145.910 MHz | AMSAT lists carrier only, not usable CW telemetry currently |
| Digital telemetry | 145.890 MHz, 4.8 kbaud GMSK AX.25 | AMSAT lists carrier only; do not assume data are modulated or decodable |

Sources: [AMSAT directory](https://www.amsat.org/live-linear-satellites/),
[AMSAT-UK launch description](https://amsat-uk.org/2019/12/19/camsat-cas-6-satellite/),
[IARU coordination, 2018, updated 2019](https://iaru.amsat-uk.org/finished_detail.php?serialnum=622),
and [SatNOGS DB](https://db.satnogs.org/satellite/44881/). The 2018
coordination record is a design/coordination record, not a present license,
operating schedule, or measurement of a changed passband.

For the nominal linear relation, spacecraft-frame frequencies obey
`f_down = 581.205 MHz - f_up`; for example, 435.275 MHz maps to
145.930 MHz and 435.285 MHz to 145.920 MHz. This is **derived from nominal
band edges** and assumes the stated inverting mapping; it is not evidence that
581.205 MHz remains the actual onboard translation constant, nor that a user
can hear signals at every edge. The relation must be composed with separate
transmit-to-satellite and satellite-to-receiver Doppler factors. A receiver
at a different ground site generally has a different downlink Doppler.

**Frequency drift/translation anomaly:** targeted searches for TO-108/CAS-6
frequency offset, drift, transponder shifting and recent reports did **not**
locate an independently measured, dated recent change to the transponder's
translation constant. That is a search limitation, not proof no such change
exists. The repository's [28 December frequency review](../../../satellite/Astra-6.3/satellite-frequency-stability.md#to-108)
records **+0.80 kHz as one operator's setting**, citing [7L1ETP's IC-9700 settings](http://blog.livedoor.jp/junta_o/archives/51030746.html).
The indexed text of the original 7L1ETP article itself lists `TO-108: 0.80 kHz` among IC-9700/SATRACK settings; it describes the values as approximate and radio-dependent. The article was published in 2021 and revised through February 2022, but does not date that specific setting. The direct page could not be opened in this review; the indexed original text was accessible. This is a candidate tuning offset rather than a calibrated onboard-oscillator measurement. The positive value is explicit in the table, but the SATRACK offset sign convention and frequency leg have not been independently established and must be checked before direct use; repeatability across passes is not established. The same article's separate northbound/southbound roughly 3 kHz difference concerns **AO-73**, not TO-108, and must not be attributed to TO-108. It is also not a recent demonstrated jump. Tuning outside nominal predictions may result from ordinary Doppler,
receiver tuning/calibration, onboard oscillator variation or operation in a
neighboring satellite's similar band; measure and label the alternatives. Do
not recast a reported failure to copy, or a beacon carrier's frequency, as
proof of a transponder frequency shift: a beacon and transponder need not share
a sufficiently stable reference. See below for how to obtain contemporaneous
observations.

A second [Japanese first-hand report, 21 June 2020](https://yamaoku.seesaa.net/article/475855808.html), accessible here through the search-index text rather than a directly opened page, describes a good CW loop with `OFFSET: -300` and later an SSB loop at `OFFSET: +1500`. It does not establish the units, frequency reference, mode-specific conventions, elapsed interval, or separate oscillator calibrations. These settings establish a historical tuning lead, not a measured 1,800 Hz jump or evidence that the spacecraft frequency changed between them. The report also gives the operator's subjective relay on/off duration estimates and explicitly says they were not precisely measured. Neither old report determines the current pass; rapid changes remain a hypothesis to investigate, not a demonstrated fact or a disproven possibility.

## Chronology with evidence grades

| Date of report/observation | Source and finding | Interpretation |
|---|---|---|
| 2018–19 | [IARU coordination](https://iaru.amsat-uk.org/finished_detail.php?serialnum=622) records 435.280/145.925 MHz centers, separate 145.910 and 145.890 MHz beacons, and 20 kHz linear transponder. | Prelaunch specification, not evidence of present behavior. |
| 2019-12-20 | [AMSAT-UK](https://amsat-uk.org/2019/12/19/camsat-cas-6-satellite/) reports launch; the page gives BJ1SO, design three-axis stabilization and separate quarter-wave VHF and UHF monopoles. | Design and launch data; do not assume current attitude or antenna pattern. |
| 2020-06-20 | A contemporaneous [AMSAT-UK message attributed to CAMSAT’s Alan Kung, BA1DU](https://amsat-uk.org/2020/06/20/cas-6-antenna-deployed/) reports antenna deployment, transponder activation, an onboard-computer problem affecting CW and GMSK data and carrier-only beacons. | CAMSAT operator report relayed by AMSAT-UK; useful primary-attribution evidence of the historical telemetry problem, not diagnosis of today's transponder switching. |
| 2020-06 | [AMSAT bulletin](https://www.amsat.org/page/94/?cat=omwfxnzbewlxq) reports transponder operation in short approximately 2-second intervals, roughly 5 seconds apart, and completed contacts. An [independent operator thread](https://forum.vhfdx.ru/sputniki/cas-6tianqin-1/) from June 20–22 describes short switching with differing interval estimates. | Historical short on/off behavior; durations and interpretation vary and are not guaranteed periodic. |
| 2021-04-12 and report 2021-04-18 | [AMSAT News Service](https://www.amsat.org/ans-108-amsat-news-service-weekly-bulletins-for-april-18-2021/) reports a video and European station tests showing transponder operating for minutes at times while still intermittent. It says transponder operation was observed when the beacon transmitted continuously. | Important counterexample to a rigid 2/5-second model; the beacon correlation is historical and does not prove causation or a present real-time gate. |
| 2022-07-02 22:01 UTC | [DD1US records Michael Hoerenberg’s reception](https://www.dd1us.de/spacesounds%202i.html) of the 145.910 MHz CW beacon, with a linked recording and audio-envelope image. The report says only the first three callsign characters were heard before an apparent reset. | Historical modulation is a counterexample to assuming an uninterrupted carrier-only condition throughout the satellite’s history; the apparent reset is the observer’s interpretation, not an established fault diagnosis or evidence of present behavior. |
| 2025-04-27 | [AMSAT's TO-108 page](https://www.amsat.org/two-way-satellites/to-108/) reports approximately 2 seconds on, 5 seconds off, with investigation ongoing. | Repeated status, but no timestamped measurement on the proposed pass and no established cause. |
| 2026-09-20–25 | [Headwaters Amateur Radio Club](https://harcmt.org/chasing-squirrels/satellites/) reports no TO-108 reports in its covered week, while repeating the AMSAT intermittent description. | An absence of reports in this specific historical week is not evidence of an absent signal on every pass. |
| 2026-10-31 | [AMSAT directory](https://www.amsat.org/live-linear-satellites/) update retains the intermittent and carrier-only notes. | Most relevant maintained directory found; the date is a directory update, not necessarily the date of an underlying TO-108 observation. |
| 2026-12-15 | The earlier [repository survey](../../../satellite/Astra-6.3/operational-ssb-satellites.md#intermittent-or-unconfirmed-linear-payloads) records one negative AMSAT report in its 30-day sample. | One negative report does not establish satellite-wide uptime or the cause of a missed signal. |
| 2026-12-17 | A [third-party status summary](https://orbitalradar.com/amateur-radio-satellites/to-108) search snapshot states TO-108 was heard once in the preceding 24 hours, most recently 08:15 UTC. | Secondary, automatically generated and changeable snapshot; it does not identify the received signal as a transponder contact, independent measurement of drift, or service availability now; the earlier [local survey](../../../satellite/Astra-6.3/operational-ssb-satellites.md#intermittent-or-unconfirmed-linear-payloads) notes the December 17 recording on 145.890 MHz, outside the transponder band. The page returned an older 2026-11-23 snapshot on a separate open, so freshness is uncertain; inspect live reports directly. |
| 2026-12-27 and 28 | The [27 December experiment](../../../satellite/Astra-6.3/measurements/to108-matrix-20261227/README.md) and [28 December field evidence](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md) produced no confirmed word; an apparent KD5OH stripe persisted outside transmissions. | No identification of a translated signal, and no basis to distinguish inactive relay from missed or displaced reception. |
| 2026-12-29 access | [SatNOGS DB](https://db.satnogs.org/satellite/44881/) showed reception status unknown and no decoded data in its displayed 30-day window; its page had a stale 2026-12-25 orbital-element update when inspected and its recent-observer widget was correspondingly stale. | Database snapshots and lack of frames are not proof of radio silence; the page also says no decoder found. Neither the DB's operational designation nor a transmitter record confirms live operation. |

The specific battery explanation in individual operator discussions is a
hypothesis, not an established failure mechanism. The 2020 CAMSAT-attributed
onboard-computer report concerns telemetry; it does not demonstrate that the
current interruption is caused by battery capacity or the same fault. The
spacecraft can still radiate a beacon while its uplink, transponder, or
receiver-to-spacecraft link is unusable; conversely, no beacon decoded does
not demonstrate that there is no retransmission.

## How to seek newer first-hand evidence

1. Inspect the live [AMSAT status page](https://status.amsat.org/) and choose
   TO-108/CAS-6 if listed. Preserve **observation UTC, observer, what was
   received, station, and whether it was a transponder QSO, beacon carrier,
   or telemetry frame**. A report of a satellite being heard is not necessarily
   a report of its relay.
2. [SatNOGS network observations for catalog 44881](https://network.satnogs.org/observations/?norad=44881)
   may provide timestamped waterfalls/audio, station geometry and vetting. Look
   at records immediately preceding the pass, including negatives and the
   monitored mode. A carrier or generic “good” status is not proof of a data
   decode or an independently measured uplink/downlink translation. Check
   raw recording bandwidth and station settings before declaring an absence.
3. For an actual shift, obtain the originating station's UTC, calibrated
   spacecraft-frame uplink and downlink, orbit model, two receiver/transmitter
   oscillator references, sampling rate, and Doppler corrections for both
   separate ground sites. A known uplink alone, or a beacon alone, cannot
   uniquely determine the translation constant. Compare repeats across the
   pass against other known signals or a second calibrated ground receiver.

The online sources surfaced multiple current-looking pages that merely copy
AMSAT's longstanding intermittent note. Their agreement does **not** count as
independent recent observations. Conversely, an “operational” registry flag
may indicate only in-orbit catalog state and can remain unchanged through a
fault. Assess each report's observation date separately from the date its
website was generated, and preserve contradictory reports without averaging
away their context.
