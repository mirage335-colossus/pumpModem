# SONATE-2 orbit snapshot and pass calculation

The original local file times place the station forecasts and the first
two receiver tables at 10:30–10:31 UTC on 1 January 2027. The Muenster
and Hyde Park tables followed at 10:56 UTC. Data Pump's native `Orbit`
and `predict_passes` implementation was compiled against the existing
`build/dev/libdatapump_satellite.a` and `libdatapump_orbital_files.a`.

The CelesTrak single-object OMM is `59112.celestrak.kvn`, with epoch
2026-12-31T10:43:35.342976 UTC. The SONATE-2 record extracted from the AMSAT feed is
`59112.amsat.kvn`. Its epoch is
2026-12-31T10:43:35.342112 UTC. The [station journal](../station/pass-1798801510807815-0/events.log)
records that AMSAT epoch in its window row. The four web-radio forecasts
used CelesTrak. The retained AMSAT record is the 648-byte slice starting
at zero-based byte 36181 in the 60133-byte multi-object download, SHA-256
`2aabc97f300921dfd99021e9936b88efdd00f826a58d4a07d2a74bcae8a0688b`.
The archive omits the other satellites.
`passes-exact-site-celestrak.tsv` and `passes-exact-site-amsat.tsv` each list
Unix UTC start, culmination, end, peak elevation for minimum elevation 0°, 5°,
and 10°, in that order. They use the estimated garage coordinates,
30.510399 N, 97.677470 W, 0 m.

The forecast at this site starts 2027-01-01 11:03:56 UTC (05:03:56 CST), reaches
52.09° at 11:08:24 UTC (05:08:24 CST), and sets at 11:12:55 UTC (05:12:55 CST).
At ≥10° the window is 11:05:50–11:11:00 UTC (05:05:50–05:11:00 CST),
rounded to the nearest second. An earlier approximate Round Rock site
gave 52.0812° at peak. Use the two exact-site tables for the garage.
These are geometric predictions without terrain, building, deck or tree masks.

The CelesTrak data was checked against the previous local observations. At the
prior Cedar Park coordinates, that same publication predicts peaks at
10:51:24.9 UTC on Dec 31 morning and 23:29:58.8 UTC in the evening. The
archived GUI peaks were 10:51:25 and 23:29:59 UTC.

`FW59112.orbit.tsv` and `NM59112.orbit.tsv` are one-second native SGP4
position/range-rate tables from 10:50 to 11:20 UTC for the SDR receive helper.
Fort Worth uses 32.82179606253518 N, 97.31970057388764 W. Alamogordo uses
32.74884 N, 105.9776 W. [Muenster](../web/extra/NTX59112.orbit.tsv)
used 33.651711406 N, 97.376757176 W and [Hyde Park](../web/extra/UT59112.orbit.tsv)
used 41.8009 N, 111.8252 W. Model height was 0 m. The columns give Unix
UTC, azimuth and elevation in degrees, range in km and range rate in km/s.
The final `sunlight_fraction` column contains zero placeholders throughout.
It provides no illumination information. See the [site comparison](../web/README.md#receiver-geometry-and-tuning)
for the distinct predicted pass windows and commanded frequencies.

Clock verification at 2027-01-01 10:30:09 UTC: systemd reports system clock
synchronized, NTP active and an active pool server at 74.50.48.56:123. Its
reported offset was −4.119 ms, stratum 2, root distance 43.044 ms, jitter
10.726 ms. No clock adjustment was made. A later station setup note
reported −4.325 ms without a separate timestamp or retained NTP trace.
Neither value establishes the audio clock at a remote SDR.
