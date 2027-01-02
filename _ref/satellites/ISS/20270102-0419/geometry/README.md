# ISS FM geometry for 2027-01-02 UTC

The [native generator](orbit.cpp) evaluated the 04:32:35 UTC reservation through
04:32:59 UTC inclusive at 1 Hz, covering a planned 20.48 s word and a possible
2.048 s late opening. These times define the prediction comparison. Actual
keying, relay availability, signal strength and decoding require separate
observations.

[The individual CelesTrak OMM](../predictions/25544-OMM.kvn) identifies ISS
(ZARYA), NORAD 25544, epoch 2027-01-01 19:04:00.901632 UTC. The comparison
[station cache](../predictions/cached-OMM.kvn) has epoch 2026-12-31
12:07:17.243616104 UTC. The study uses the application's native parser and
propagator with no fitted orbit correction. The comparison cannot determine
which set the station GUI had loaded.

At the assumed Cedar Park station (30.5129° N, 97.8187° W, 286 m), the fresh
model gives a 5° window of approximately 04:28:51 to 04:36:56, peaking at
32.007° at 04:32:53 UTC. The fresh and older pass times differed by under
0.15 s in an initial native check over 5000 s starting at Unix 1798862450.
The [separate station check](../predictions/scheduled-check.txt) uses a different
pass search interval. Crossing refinements can differ by a few milliseconds.
The fresh versus cached station RF changes over the comparison were at most
4.565 Hz on the uplink and 13.690 Hz on the downlink, rounded up.

## Distinguishing carrier, DATA center and dial

The catalog pair is 145.990 MHz up and 437.800 MHz down. For positive range
rate on recession and zero trim, let `q = 1 − range_rate_km_s / 299792.458`.

* The modeled ground FM-D uplink RF center is `145990000 / q` Hz at the
  transmitter. Its value at the opening is 145989417.79 Hz. Actual hardware
  commands may be rounded or stepped.
* The modeled receiver FM carrier is `437800000 × q` Hz. The ordinary logical
  USB dial is 750 Hz below that carrier and Matrix uses a 1650 Hz audio center.
  This puts the selected first upper sideband DATA center 900 Hz above the
  Doppler-corrected FM carrier. Apply the 900 Hz translation once. The
  frequency of each Matrix tone is its signed offset from this DATA center.
* The ISS WideIF acquisition plan uses zero shift, zero prior, a 500 Hz
  occupied half-span and base search range of ±2500 Hz. The live radius in
  Hz is `min(6000, 2500 + max(0, prediction_hz))`. With no available rate
  bound the live GUI passes a 6000 Hz allowance. The adjacent SO-50 branch
  uses ±6500 Hz and different placement. These are software search bounds.
  Actual capture limits, filtering, sideband strength and interference require
  independent checks.

See `src/gui/matrix/satellite_link.cpp` (`satellite_dials`),
`src/gui/matrix/satellite_panel.cpp` (the tracked WideIF tuning path),
`include/datapump/matrix/fm.hpp`, and
`include/datapump/satellite/if_acquisition.hpp`.

[A native placement check](if_check.cpp) called `matrix_if_plan`,
`pass_uncertainty` and `MatrixIfPlan::tune`. It checked six allowances including
negative, zero and saturated controls, and SO-50 independently. With a 5-mile
radius, fresh orbit, no correction, zero trims and no learned offset, the
[endpoint projections](if_placement.csv) yield a search radius of 2608.526 Hz at
Ntx at the opening and 2650.697 Hz at 04:32:59. At Cedar Park the corresponding
radii are 2632.315 and 2635.415 Hz. These represent a hypothetical tracking
receiver. A replay configured for zero added prediction error uses 2500 Hz.
The opening and ending projections are samples, not a continuous bound.

Each tab-separated `SITE.orbit` covers 04:20:00–04:48:00 UTC inclusive in
1 s steps. Columns are Unix UTC second, FM carrier (Hz), DATA center (Hz),
geometric elevation (degrees) and range rate (km/s). The [detailed CSV](fresh.csv)
uses `rf_Hz` for the carrier, `rx_search_center_Hz` for DATA and adds range,
azimuth, receiver-specific pass boundary and its uncertainty.

For the 437788000 Hz USB dial at Ntx, the predicted DATA center spans about
18.901 to 16.788 kHz audio. A large positive offset can reach the 23 kHz
requested upper edge. The Oregon receivers have comfortable spectral placement
at that dial, but only about 1° geometric elevation. The initial 437788000 Hz
dial would put the IA DATA center near 22.8 kHz, leaving little room for the
tones. A 437798000 Hz dial puts it near 12.8 kHz. Actual dials and coverage
must come from the packet maps. Predictions and shifted-signal experiments
cannot establish the physical passband of a web receiver.

## Local horizons

The [events](events.log) give independent local pass forecasts. The guarded
end uses the 0° set plus the native `pass_uncertainty` end allowance for 5 miles
and another 3 s for propagation and filter support, following
`matrix_receive_pass_end` in `src/gui/matrix/satellite_panel.cpp`. End uncertainty
must be at most 180 s. The evaluation is at 04:32:35 for passes already in
view. BUF rises within the interval, so its estimate is for the visible tail,
evaluated at 04:32:59. NY and CH are below the horizon throughout. Their CSV
boundary fields are blank and the log shows a zero sentinel. The guarded
end alone does not establish intact input, silence or message completion.

Site metadata come from web status reports and the preceding JO-97 and
SO-131 studies. NM and NM2 denote the same KD5OH location. AR and NG5P also
denote one site. Inclusion covers receiver candidates as well as active
recorders. The minimum bound uses native `reception_bound` over a 5-mile
radius with the supported height envelope. It can be very loose below the
horizon. The planning minimum of 5° differs from the geometric horizon and
does not by itself establish link admission.

| Site | 0° window UTC | Guarded end UTC | Min elevation point / 5-mile bound | DATA start → end (Hz) | Max RF difference vs cache |
|---|---|---|---:|---:|---:|
| CP | 04:27:36.272–04:38:11.013 | 04:38:18.733 | 31.376° / 29.959° | 437802646 → 437800299 | 13.689 Hz |
| LV | 04:28:21.170–04:38:44.656 | 04:38:52.391 | 24.389° / 23.310° | 437805618 → 437803843 | 11.362 Hz |
| NM (NM2) | 04:26:30.858–04:37:22.815 | 04:37:30.357 | 40.053° / 38.253° | 437795335 → 437793461 | 14.396 Hz |
| NY | 04:33:40.477–04:44:10.346 | — | -3.579° / -27.321° | 437810560 → 437810527 | 0.366 Hz |
| WV | 04:32:14.451–04:42:50.553 | 04:42:58.271 | 1.259° / 0.902° | 437810515 → 437810436 | 0.722 Hz |
| AR (NG5P) | 04:29:18.357–04:39:56.603 | 04:40:04.304 | 17.634° / 16.823° | 437808874 → 437808118 | 5.778 Hz |
| WI | 04:31:09.132–04:42:04.675 | 04:42:12.212 | 6.232° / 5.741° | 437810913 → 437810863 | 0.477 Hz |
| FL | 04:32:20.323–04:38:21.894 | 04:38:33.573 | 0.466° / 0.119° | 437805840 → 437805276 | 3.509 Hz |
| VA | 04:32:24.542–04:42:27.662 | 04:42:35.679 | 0.592° / 0.258° | 437809926 → 437809770 | 1.226 Hz |
| IN | 04:30:45.118–04:41:29.379 | 04:41:37.032 | 8.069° / 7.542° | 437810371 → 437810193 | 1.513 Hz |
| FW | 04:28:00.872–04:38:45.942 | 04:38:53.575 | 34.738° / 33.173° | 437805919 → 437803646 | 15.412 Hz |
| Ntx | 04:28:07.459–04:38:55.653 | 04:39:03.264 | 35.643° / 34.054° | 437806901 → 437804788 | 15.198 Hz |
| CA | 04:25:35.338–04:35:15.117 | 04:35:23.213 | 8.578° / 8.041° | 437794392 → 437793748 | 4.689 Hz |
| AZ | 04:25:54.623–04:36:24.267 | 04:36:31.961 | 18.510° / 17.669° | 437794271 → 437793349 | 6.943 Hz |
| OR | 04:30:20.600–04:34:10.982 | 04:34:27.347 | 1.126° / 0.758° | 437800236 → 437799470 | 4.775 Hz |
| OR2 | 04:30:31.856–04:34:17.991 | 04:34:34.635 | 1.150° / 0.780° | 437800532 → 437799762 | 4.770 Hz |
| UT | 04:27:46.629–04:37:23.707 | 04:37:31.813 | 16.104° / 15.380° | 437800853 → 437799343 | 9.156 Hz |
| BUF | 04:32:47.719–04:43:35.723 | 04:43:43.346 | -0.762° / -6.515° | 437810795 → 437810772 | 0.310 Hz |
| CH | 04:33:07.167–04:42:45.109 | — | -1.669° / -12.432° | 437809747 → 437809599 | 1.135 Hz |
| IA | 04:30:33.795–04:41:29.148 | 04:41:36.684 | 9.603° / 9.022° | 437810833 → 437810740 | 0.790 Hz |
| NI5F | 04:30:41.022–04:39:51.533 | 04:40:00.079 | 6.114° / 5.636° | 437807338 → 437806713 | 4.191 Hz |
| PA | 04:32:20.044–04:42:59.501 | 04:43:07.195 | 0.915° / 0.562° | 437810595 → 437810531 | 0.614 Hz |
| WM9D | 04:31:08.948–04:41:58.905 | 04:42:06.504 | 6.114° / 5.634° | 437810683 → 437810590 | 0.865 Hz |
| WVD | 04:31:48.708–04:42:19.265 | 04:42:27.041 | 2.907° / 2.509° | 437810298 → 437810169 | 1.090 Hz |
| CO | 04:28:02.008–04:38:35.776 | 04:38:43.431 | 31.201° / 29.847° | 437805157 → 437802925 | 14.279 Hz |

The [western coverage check](western-coverage.csv) used approximate city
coordinates at sea level to prioritize the station search. To reproduce those
endpoint estimates, substitute the listed coordinates in the site's input
array in the scratch copy of the generator and read UTC 1798864355 and
1798864379 from the resulting data. These reference points are independent
of the actual receiver coordinates above.

## Reproduction

Set `study` to the directory containing `geometry` and `predictions` and
run from the repository root with the existing development libraries.

```sh
study=local-evidence/iss-20270102
out="$(mktemp -d)"
c++ -std=c++20 -O1 -Iinclude "$study/geometry/orbit.cpp" \
  build/dev/libdatapump_satellite.a build/dev/libdatapump_orbital_files.a \
  -o "$out/orbit"
c++ -std=c++20 -O1 -Iinclude -Isrc "$study/geometry/if_check.cpp" \
  build/dev/libdatapump_satellite.a build/dev/libdatapump_orbital_files.a \
  -o "$out/if_check"
"$out/if_check" "$study/predictions/25544-OMM.kvn" >"$out/if_placement.csv"
"$out/orbit" "$study/predictions/25544-OMM.kvn" \
  "$study/predictions/cached-OMM.kvn" "$out" \
  >"$out/fresh.csv" 2>"$out/events.log"
for file in "$out"/*.orbit "$out/fresh.csv" "$out/events.log" "$out/if_placement.csv"; do
  cmp "$file" "$study/geometry/${file##*/}" || exit 1
done
```
