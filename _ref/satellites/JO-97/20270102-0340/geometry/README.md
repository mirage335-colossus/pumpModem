# JO-97 pass geometry, 2027-01-02 UTC

The station reservation opened at 03:51:56 UTC. The comparison samples integer
seconds through 03:56:02, rounding out the expected 245.76 s on-air interval.
Playback, RF output, reception, clock offset and identification of the element set
actually loaded by the station require separate observations.

The native GP parser, Orbit and prediction functions consumed the individual
[CelesTrak record](../predictions/43803-OMM.kvn) for JY1SAT, NORAD 43803, epoch
2026-12-31 15:53:40.262784 UTC. The [preflight record](../predictions/preflight.md)
describes acquisition and comparison with the [older local elements](../predictions/cached-OMM.kvn)
at 2026-12-31 03:25:02.851104021 UTC. The same fresh elements are used for all
receiver sites, without a fitted orbital adjustment.

## Signal and timing

The catalog assigns the inverting relay 435.110 MHz up and 145.865 MHz down.
The Matrix channel offset is −6 kHz on the uplink, yielding 435.104 MHz up and
145.871 MHz down, assuming the default zero trims. With positive range rate for
recession, use `q = 1 − range_rate_km_s / 299792.458`. The estimated receiver RF
center is `145871000 × q` Hz. The estimated ground uplink RF center uses
`435104000 / q` Hz at Cedar Park. The usual USB RX dial places the model 1775 Hz
above it. At 03:40:58 UTC the fresh prediction gives 145874248.84 Hz and a
rounded 145872474 Hz dial consistent with the station display. Element agreement
at this scale cannot identify the station's in-memory orbit.

Each tab-separated `SITE.orbit` contains Unix UTC seconds, the historical
145.840 MHz BPSK reference in Hz after Doppler, the selected DATA center in Hz
after Doppler, elevation in degrees and range rate in km/s. The historical
reference is outside the 145.859 MHz USB web recording band. Its presence in
the table makes no claim about telemetry activity. The detailed [CSV](fresh.csv)
adds slant range, azimuth and the local receiver boundary in columns 9–10.
The RF and search-center columns coincide. The JO-97 WideIF default uses
zero shift, a −1700 Hz initial search prior and ±3500 Hz base range before
extra prediction uncertainty. The prior does not translate the recorded signal.
See `src/satellite/catalog.cpp`, `src/gui/matrix/satellite_link.cpp` and
`include/datapump/satellite/if_acquisition.hpp`.

Coverage runs from 03:38:00 to 04:12:00 UTC inclusive at 1 Hz. The [event log](events.log)
records the local 0° geometric and 5° planning crossings. For a receiver whose
pass covers the scheduled start, the geometric end is extended by the native
`pass_uncertainty` end bound evaluated at 03:51:56 for a 5-mile radius, then
3 s for propagation and filter support. Bounds over 180 s are ineligible.
NY had yet to rise at the opening. Its end applies to the visible tail only
and was evaluated at 03:56:02. This follows the local boundary convention in
`matrix_receive_pass_end` in `src/gui/matrix/satellite_panel.cpp`. The actual
receiver can evaluate its uncertainty at a different DATA time.

The following are independent local geometric forecasts. CP uses the assumed
Cedar Park station (30.5129° N, 97.8187° W, 286 m). Web sites use reported
coordinates and ASL metadata as supplied, with no independent altitude survey.
The exact inputs are listed in [the generator](orbit.cpp). AR and NG5P refer to
one site. NM2 uses the KD5OH location. Inclusion in this table does not imply a
recording was available.

| Site | 0° window UTC | 5° window UTC | Peak UTC / elevation | Guarded end UTC | Min elevation point / 5-mile bound | Max RX difference vs older elements |
|---|---|---|---|---|---:|---:|
| CP | 03:48:50.283–03:59:24.414 | 03:49:59.915–03:58:14.078 | 03:54:05.986 / 42.799° | 03:59:33.357 | 18.052° / 17.194° | 3.471 Hz |
| LV | 03:51:53.558–04:02:04.239 | 03:53:06.701–04:00:50.302 | 03:56:57.532 / 26.331° | 04:02:13.406 | 0.151° / -1.015° | 1.880 Hz |
| NM2 | 03:50:26.466–03:59:54.045 | 03:51:47.405–03:58:32.531 | 03:55:09.449 / 16.344° | 04:00:03.690 | 5.577° / 5.134° | 1.766 Hz |
| NY | 03:52:58.391–03:59:55.085 | 03:55:47.436–03:57:04.480 | 03:56:25.929 / 5.232° | 04:00:07.826 | -2.537° / -18.199° | 1.076 Hz |
| WV | 03:51:28.164–04:00:39.521 | 03:52:55.914–03:59:10.417 | 03:56:02.378 / 13.162° | 04:00:49.641 | 1.529° / 1.134° | 1.549 Hz |
| NG5P (AR) | 03:49:33.330–04:00:19.514 | 03:50:41.688–03:59:10.198 | 03:54:54.558 / 67.053° | 04:00:28.386 | 12.597° / 11.884° | 4.538 Hz |
| WI | 03:51:41.888–04:02:06.819 | 03:52:54.332–04:00:53.170 | 03:56:52.380 / 29.735° | 04:02:15.983 | 0.892° / 0.499° | 1.977 Hz |
| FL | 03:47:28.831–03:57:14.624 | 03:48:47.716–03:55:54.732 | 03:52:20.425 / 18.523° | 03:57:24.202 | 4.508° / 4.059° | 1.943 Hz |
| VA | 03:50:51.182–03:59:42.553 | 03:52:24.086–03:58:08.287 | 03:55:15.544 / 11.359° | 03:59:52.964 | 3.462° / 3.035° | 1.449 Hz |
| IN | 03:50:34.091–04:00:57.003 | 03:51:46.645–03:59:43.278 | 03:55:43.651 / 29.226° | 04:01:06.170 | 5.735° / 5.223° | 2.592 Hz |
| FW | 03:49:20.421–04:00:00.212 | 03:50:29.333–03:58:50.519 | 03:54:38.771 / 51.289° | 04:00:09.112 | 14.052° / 13.304° | 3.908 Hz |
| Ntx | 03:49:32.714–04:00:13.101 | 03:50:41.531–03:59:03.483 | 03:54:51.318 / 52.782° | 04:00:21.993 | 12.496° / 11.807° | 3.977 Hz |
| CO | 03:51:32.394–04:01:39.899 | 03:52:45.968–04:00:25.558 | 03:56:34.836 / 25.342° | 04:01:49.100 | 1.493° / 1.145° | 2.167 Hz |

The 5-mile values are lower bounds from `reception_bound`, which accounts for
an observer height envelope, including a deliberately loose lower bound below
the horizon. They describe the sampled TX interval only. Matrix planning tests
at least 5° on both legs over the full train including launch slack, and
separately checks estimated link margin and operating state. FW, Ntx, NM2, IN
and NG5P clear this sampled geometric condition. FL falls below 5° at the end,
VA begins below 5°, and both stay above 0° throughout. NY misses the first
62 s even at the geometric horizon. WV, WI, LV and CO begin below 5°. Terrain,
building obstruction, oscillator offset, actual SNR, and successful decoding
do not follow from these predictions.

At exactly 03:51:56 UTC, two back-to-back 245.76 s intervals would end at
04:00:07.520 UTC. FW's guarded end is only 1.592 s later. Boundary classification
must use the actual observed calendar, integrity and quiet state. Local pass
end alone cannot confirm a message.

## Reproduction

Set `study` to the directory containing `geometry` and `predictions`. From
the repository root, use the existing development-build native libraries.

```sh
study=_ref/satellites/JO-97/20270102-0340
out="$(mktemp -d)"
c++ -std=c++20 -O2 -Iinclude "$study/geometry/orbit.cpp" \
  build/dev/libdatapump_satellite.a build/dev/libdatapump_orbital_files.a \
  -o "$out/orbit"
"$out/orbit" "$study/predictions/43803-OMM.kvn" \
  "$study/predictions/cached-OMM.kvn" "$out" \
  >"$out/fresh.csv" 2>"$out/events.log"
for file in "$out"/*.orbit "$out/fresh.csv" "$out/events.log"; do
  cmp "$file" "$study/geometry/${file##*/}" || exit 1
done
```

The native rerun checks 14 files of 2,041 samples each, including the AR
alias, against the corresponding 28,574 detailed CSV rows and event log.
