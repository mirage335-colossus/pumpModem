# JO-97 preflight orbit check, 2027-01-02 UTC

The operator had already armed a 03:51:56–03:56:01 UTC Matrix reservation in the station GUI. Two public [CelesTrak GP queries](https://celestrak.org/NORAD/documentation/gp-data-formats.php) were made from the station host at 03:41:28 UTC. Neither the radio nor the running application was involved in the queries.

| Request | Original response | Epoch for 43803, UTC |
|---|---|---|
| [NORAD 43803](https://celestrak.org/NORAD/elements/gp.php?CATNR=43803&FORMAT=KVN) | [43803-OMM.kvn](43803-OMM.kvn) | 2026-12-31 15:53:40.262784 |
| [Amateur group](https://celestrak.org/NORAD/elements/gp.php?GROUP=amateur&FORMAT=KVN) | [amateur-OMM.kvn](amateur-OMM.kvn) | 2026-12-31 15:53:40.262784 |
| Newest local 43803 cache, file 2027-01-01-01_15-OMM.kvn | [cached-OMM.kvn](cached-OMM.kvn) | 2026-12-31 03:25:02.851104021 |

Both HTTP responses had status 200 and server date 03:41:28 UTC. The same individual JO-97 record is present byte for byte in the group response. Its epoch was 12 h 28 min 37.412 s later than the cached epoch, yet approximately 35 h 58 min old at the scheduled opening. The epoch of the running GUI's in-memory prediction remains unverified. The cached file is identical to the OMM preserved for the January 1 RS-44 archive.

The [station comparison](orbit-check.txt) used the native GP parser, Orbit and predict_passes with no fitted adjustments. The assumed Cedar Park site was 30.5129° N, 97.8187° W, 286 m. Search start was Unix 1798860600 UTC, duration 2400 s. Fresh elements give 03:49:59.914–03:58:14.083 UTC above 5°, with peak 42.799° at 03:54:05.987 UTC. The geometric 0° pass is longer. Both element sets cover the entire planned transmission above 5°. Their rise, peak and set times differ by less than 0.092 s.

At each integer UTC second from 1798861916 through 1798862162, inclusive, compare the model RF centers using q = 1 − range_rate_km_s / 299792.458, DL = 145871000 × q and UL = 435104000 / q. Maximum absolute differences were 3.471 Hz downlink, 10.353 Hz uplink and 0.0203° elevation rounded upward. These are model differences for the scheduled channel. They exclude IF placement, audio center, radio tuning delays, receiver clock offsets and transponder errors. The public designation is JY1SAT (JO-97), NORAD 43803.
