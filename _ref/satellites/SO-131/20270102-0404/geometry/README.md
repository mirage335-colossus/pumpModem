# SO-131 geometry for 2027-01-02 UTC

[The native generator](orbit.cpp) forecasts the 04:09:06 UTC reservation over
the interval through 04:09:29, allowing for 20.48 s on air and a possible
2.048 s late opening. Actual timing and receiver performance require observation.
The CelesTrak [individual OMM](../predictions/101101-OMM.kvn) for UNNE-1B
(HADES-E2), NORAD 101101, has epoch 2027-01-01 04:19:19.454592 UTC. The
[station cache](../predictions/cached-OMM.kvn) has epoch 2026-12-30
23:53:11.029920101 UTC. No fitted orbital corrections were applied. The
in-memory element set used by the GUI is a separate provenance question.

## Frequencies and coverage

The catalog and Matrix path use 145.925 MHz uplink and 436.888 MHz downlink.
SO-131 uses direct FSK with an SSB exciter. With positive range rate for recession,
`q = 1 − range_rate_km_s / 299792.458`. With zero trims and channel offset, the
ground TX RF center is `145925000 / q` Hz, while the receiver RF center is
`436888000 × q` Hz. The ordinary USB dial sits 1650 Hz below the RF center.
At Cedar Park (30.5129° N, 97.8187° W, 286 m assumed),
the fresh model yields unstepped USB dials of 145922708 Hz TX and 436888272 Hz RX at
04:09:06 UTC. [Stepped transmission](../station/README.md) uses a 1531 Hz reference,
which gives a 145922827 Hz prediction. WideIF capture has its own IF translation. Its acquisition
model uses zero shift, a −500 Hz prior and ±3000 Hz base search range before
additional prediction uncertainty. The prior does not change the RF center.
See `src/satellite/catalog.cpp`, `src/gui/matrix/satellite_link.cpp`,
`include/datapump/satellite/catalog.hpp` and
`include/datapump/satellite/if_acquisition.hpp`.

The [detailed CSV](fresh.csv) and tab-separated `SITE.orbit` files cover
04:02:00–04:25:00 UTC inclusive at 1 Hz. The five orbit columns are Unix UTC
second, reference RF (Hz), DATA RF (Hz), geometric elevation (degrees) and
range rate (km/s). SO-131 has no separate reference in this model, so both RF
columns are identical. The CSV adds range, azimuth and local end information.
No beacon, transmitter keying, active relay, received signal or decode can be
inferred from a table entry.

AR at Sherwood, Arkansas (NG5P, 34.81° N, 92.21° W, 166 m as reported) has
an expected DATA center from 436895216 down to 436893459 Hz over the comparison
interval. For the 436876000 Hz USB capture that maps to approximately 19.216
through 17.459 kHz, within the requested 90–23000 Hz audio range. At the
opening, a hypothetical +3 kHz offset plus a full 1 kHz upper half-band
would extend about 216 Hz beyond the requested high edge. This is a geometric
headroom check, independent of spectral occupancy, real filtering and any
post-capture WideIF tests.

The [events](events.log) use the native pass predictor with 0° geometric and
5° planning thresholds. Local Matrix receive end is the 0° set time plus
`pass_uncertainty` at the scheduled opening for a 5-mile radius, then 3 s for
propagation and filter support. End uncertainties above 180 s are inadmissible.
This follows the `matrix_receive_pass_end` convention in
`src/gui/matrix/satellite_panel.cpp`. A receiver evaluating this guard at
another DATA time can obtain a slightly different end. All these ends leave
ample room for another DATA interval. Normal observed quiet and receiver state
remain important to completion.

Web site coordinates and heights use the receiver metadata from the preceding
JO-97 study and current status reports. NM and NM2 share KD5OH coordinates,
and AR and NG5P identify one site. The table includes unavailable sites for
comparison. The 5-mile lower elevations use the native `reception_bound` height
envelope. They cover this sampled interval only. Full link admission includes
other conditions beyond a 5° geometric minimum. The largest fresh versus cached
Doppler differences shown are sampled at one-second intervals.

| Site | Geometric window UTC | Peak UTC / elevation | Guarded end UTC | Minimum elevation point / 5-mile bound | Max RX difference |
|---|---|---|---|---:|---:|
| CP | 04:03:43.896–04:15:04.306 | 04:09:23.051 / 45.377° | 04:15:11.556 | 44.297° / 42.509° | 8.149 Hz |
| LV | 04:06:49.172–04:17:46.675 | 04:12:16.790 / 28.962° | 04:17:54.067 | 10.240° / 9.721° | 1.474 Hz |
| NM (NM2) | 04:05:19.859–04:15:36.206 | 04:10:27.430 / 18.468° | 04:15:43.874 | 15.431° / 14.805° | 3.826 Hz |
| NY | 04:07:42.287–04:15:46.620 | 04:11:43.528 / 6.902° | 04:15:55.868 | 3.416° / 3.018° | 1.989 Hz |
| WV | 04:06:18.839–04:16:24.107 | 04:11:20.042 / 15.453° | 04:16:32.026 | 10.111° / 9.559° | 2.559 Hz |
| AR (NG5P) | 04:04:27.194–04:15:59.987 | 04:10:12.019 / 70.364° | 04:16:07.195 | 42.227° / 40.420° | 6.918 Hz |
| WI | 04:06:36.262–04:17:49.379 | 04:12:11.029 / 33.147° | 04:17:56.751 | 11.727° / 11.102° | 1.354 Hz |
| FL | 04:02:17.855–04:12:55.557 | 04:07:35.539 / 21.391° | 04:13:03.168 | 15.009° / 14.336° | 3.122 Hz |
| VA | 04:05:40.305–04:15:27.463 | 04:10:32.568 / 13.530° | 04:15:35.537 | 11.356° / 10.796° | 3.191 Hz |
| IN | 04:05:27.444–04:16:38.868 | 04:11:01.450 / 32.687° | 04:16:46.250 | 19.906° / 19.047° | 3.193 Hz |
| FW | 04:04:14.486–04:15:40.414 | 04:09:56.216 / 53.571° | 04:15:47.635 | 42.470° / 40.725° | 8.051 Hz |
| Ntx | 04:04:26.944–04:15:53.442 | 04:10:08.914 / 55.002° | 04:16:00.655 | 38.978° / 37.404° | 7.048 Hz |
| CO | 04:06:27.658–04:17:22.124 | 04:11:53.820 / 27.929° | 04:17:29.527 | 12.213° / 11.669° | 1.920 Hz |

The other active receivers checked before the scheduled opening had the same
436876000 Hz USB dial. WV was expected near 17.983 down to 17.225 kHz and FL
near 6.706 down to 5.797 kHz. These are geometric center frequencies in the
web recordings before any subsequent translation.

A separate western availability check used the same routine with approximate
sea-level sites Fullerton (33.8610906, −117.889016) and Danville (37.826,
−122.006). The former was only 0.84° above the horizon at the opening and
busy. The latter was 2.73° below the horizon. Neither contributes a capture.

## Reproduction

Set `study` to the directory containing `geometry` and `predictions` and
run from the repository root with the existing development libraries.

```sh
study=local-evidence/so131-20270102
out="$(mktemp -d)"
c++ -std=c++20 -O1 -Iinclude "$study/geometry/orbit.cpp" \
  build/dev/libdatapump_satellite.a build/dev/libdatapump_orbital_files.a \
  -o "$out/orbit"
"$out/orbit" "$study/predictions/101101-OMM.kvn" \
  "$study/predictions/cached-OMM.kvn" "$out" \
  >"$out/fresh.csv" 2>"$out/events.log"
for file in "$out"/*.orbit "$out/fresh.csv" "$out/events.log"; do
  cmp "$file" "$study/geometry/${file##*/}" || exit 1
done
```
