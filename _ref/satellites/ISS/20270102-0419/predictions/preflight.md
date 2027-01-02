# ISS orbit check for January 2, 2027 UTC

[CelesTrak](https://celestrak.org/NORAD/elements/gp.php?CATNR=25544&FORMAT=KVN) and the [AMSAT GP bulletin](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn) both identify the ISS as ZARYA, 1998-067A, NORAD 25544. The current CelesTrak row was the newest of these sources. Its epoch was about 9 h 29 min before the scheduled start. See the [separate FM status check](iss-status.md).

| Source | Server date or cache filename, UTC | Orbit epoch, UTC |
|---|---|---|
| [CelesTrak individual record](25544-OMM.kvn) | 2027-01-02 04:21:28 | 2027-01-01 19:04:00.901632 |
| [AMSAT bulletin](AMSAT-GeneralPerturbations.kvn) | 2027-01-02 04:21:29 | 2027-01-01 12:52:40.283040 |
| [Newest 25544 cache entry](cached-OMM.kvn) | 2027-01-01-01_15-OMM.kvn | 2026-12-31 12:07:17.243616 |
| [Equivalent to built-in](compiled-equivalent.kvn) | 2026-12-31-11_07-OMM.kvn lines 43–63 | 2026-12-30 12:54:43.558560 |

The offline import via update-satellite-predictions.sh used build/dev/datapump-orbit-update with XDG_DATA_HOME set to this folder's isolated subdirectory. The [resulting OMM](isolated/datapump/satellites-predictions/2027-01-02-04_22-OMM.kvn) exactly matched the direct CelesTrak record for all native parsed SGP4 inputs. A second equality check verified the older cache extract against builtin_elements(). No changes were made to the station or the armed application, and its actual in-memory orbit is unverified.

The [native comparison](scheduled-check.txt) uses parse_gp_kvn, Orbit and predict_passes for 30.5129° N, 97.8187° W at 286 m, the assumed Cedar Park station site. The search spans 12 hours from 04:00 UTC. Fresh predictions place the 0° crossings at 04:27:36.275 and 04:38:11.016, 5° crossings at 04:28:50.985 and 04:36:55.885, with 32.007° peak at 04:32:53.006 UTC. The newest local cache puts the peak 0.138 s earlier.

The scheduled opening at 04:32:35 UTC was evaluated through 04:32:59 UTC inclusive. The comparison includes the expected 20.480 s of audio and a possible 2.048 s delay. The scheduler's displayed second does not establish exact RF onset. For each whole UTC second, with q = 1 − range_rate_km_s / 299792.458, compare nominal downlink 437800000 × q Hz and uplink 145990000 / q Hz. Additional samples at +2.048, +20.480 and +22.528 s bound possible start/end values. The table gives observed maxima on the 1 s grid relative to fresh CelesTrak.

| Model | Maximum uplink difference, Hz | Maximum downlink difference, Hz | Maximum elevation difference, ° |
|---|---:|---:|---:|
| Newest station cache | 4.565 | 13.689 | 0.0078 |
| AMSAT | 1.545 | 4.634 | 0.0049 |
| Built-in | 25.237 | 75.683 | 0.0506 |

The fresh prediction remains above 31.37° throughout this grid. All four sets place this interval well inside the pass. These differences exclude transceiver response, IF placement, Doppler command cadence, site uncertainty, oscillator offsets, repeater errors and radio availability. They do not establish RF output, downlink reception or message delivery.
