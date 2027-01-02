# SO-131 orbit check for 2027-01-02 UTC

The [AMSAT GP bulletin](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn) identifies SO-131 as UNNE-1B, COSPAR 2026-227CP, NORAD 101101. [CelesTrak's direct GP record](https://celestrak.org/NORAD/elements/gp.php?CATNR=101101&FORMAT=KVN) identifies the same object as UNNE-1B (HADES-E2). Its Alpha-5 TLE number is A1101. The [AMSAT bare TLE feed](https://www.amsat.org/tle/current/nasabare.txt) retrieved at 04:05:48 UTC omitted this satellite. Use the GP bulletin for the AMSAT identity check.

| Source | Host or server time UTC | Epoch UTC |
|---|---|---|
| [CelesTrak, individual](101101-OMM.kvn) | 2027-01-02 04:05:48 | 2027-01-01 04:19:19.454592 |
| [AMSAT GP](AMSAT-GeneralPerturbations.kvn) | 2027-01-02 04:07:30 | 2026-12-31 15:41:02.697216 |
| [Newest 101101 station cache](cached-OMM.kvn) | 2027-01-01 01:15 file | 2026-12-30 23:53:11.029920 |
| [Fallback equivalent](compiled-equivalent.kvn) | 2026-12-31 11:07 file, lines 232–252 | 2026-12-30 11:14:53.076768 |

The two local snapshots came from the station's satellites-predictions directory. Native equality checks confirmed the fallback snapshot matches builtin_elements() and the current direct record matches the [isolated import](isolated/datapump/satellites-predictions/2027-01-02-04_07-OMM.kvn) for every SGP4 input. The latter used the repository updater with an offline file, build/dev/datapump-orbit-update and XDG_DATA_HOME pointed to the isolated subdirectory. The local station cache and running GUI were left untouched. The epoch in memory in the armed GUI was not verified.

The [scheduled-window check](scheduled-check.txt) uses native parse_gp_kvn, Orbit and predict_passes at the assumed Cedar Park site, 30.5129° N, 97.8187° W, 286 m. The pass search starts at Unix 1798861800 UTC and lasts 2400 s. The latest available elements from these sources were 23 h 49 min 47 s old at the start of the planned window. They put the 5° crossings at 04:04:54.913 and 04:13:52.783 UTC with 45.377° peak at 04:09:23.052. The 0° crossings were 04:03:43.896 and 04:15:04.306 UTC.

Compare the model at integer seconds 1798862946 through 1798862969 inclusive (04:09:06–04:09:29 UTC). With q = 1 − range_rate_km_s / 299792.458 the nominal uplink is 145925000 / q Hz, downlink 436888000 × q Hz. Relative to the fresh CelesTrak row the maximum absolute differences were as follows.

| Comparator | Uplink Hz | Downlink Hz | Elevation ° |
|---|---:|---:|---:|
| Newest local cache | 2.722 | 8.149 | 0.0090 |
| AMSAT | 4.217 | 12.625 | 0.0125 |
| Compiled fallback | 2.767 | 8.285 | 0.0094 |

All four predictions place the entire planned interval above 44°. These comparisons exclude actual radio tuning latency, IF placement, station oscillator offsets, transponder errors, satellite status, link power and delivery. The longer 492 s sweeps in orbit-check.txt and orbit-check-second-amsat.txt are independent sensitivity checks extending beyond the horizon. Their second record is the station cache and AMSAT respectively. They do not establish a longer transmission.
