# SONATE-2 orbit snapshot and pass calculation

Generated 2027-01-01 shortly before 10:51 UTC. Data Pump's native `Orbit`
and `predict_passes` implementation was compiled against the existing
`build/dev/libdatapump_satellite.a` and `libdatapump_orbital_files.a`.

The CelesTrak single-object OMM is `59112.celestrak.kvn`, with epoch
2026-12-31T10:43:35.342976 UTC. The SONATE-2 record extracted from the AMSAT feed is
`59112.amsat.kvn`. Its epoch is
2026-12-31T10:43:35.342112 UTC. Both feed records are nearly identical.
`passes-exact-site-celestrak.tsv` and `passes-exact-site-amsat.tsv` each list
Unix UTC start, culmination, end, peak elevation for minimum elevation 0°, 5°,
and 10°, in that order. They use the estimated garage coordinates,
30.510399 N, 97.677470 W, 0 m.

The forecast at this site starts 2027-01-01 11:03:56 UTC (05:03:56 CST), reaches
52.09° at 11:08:24 UTC (05:08:24 CST), and sets at 11:12:55 UTC (05:12:55 CST).
At ≥10° the window is 11:05:49–11:11:00 UTC (05:05:49–05:11:00 CST).
These are geometric predictions without terrain, building, deck or tree masks.

The CelesTrak data was checked against the previous local observations. At the
prior Cedar Park coordinates, that same publication predicts peaks at
10:51:24.9 UTC on Dec 31 morning and 23:29:58.8 UTC in the evening. The
archived GUI peaks were 10:51:25 and 23:29:59 UTC.

`FW59112.orbit.tsv` and `NM59112.orbit.tsv` are one-second native SGP4
position/range-rate tables from 10:50 to 11:20 UTC for the SDR receive helper.
Fort Worth uses 32.82179606253518 N, 97.31970057388764 W. Alamogordo uses
32.74884 N, 105.9776 W. Columns match `receive.cjs` input: Unix UTC, azimuth,
elevation, range, range rate, sunlight fraction. These records are forecasts,
not measurements. The two SDRs have distinct local pass windows and Doppler.

Clock verification at 2027-01-01 10:30:09 UTC: systemd reports system clock
synchronized, NTP active and an active pool server at 74.50.48.56:123. Its
reported offset was −4.119 ms, stratum 2, root distance 43.044 ms, jitter
10.726 ms. No clock adjustment was made.
