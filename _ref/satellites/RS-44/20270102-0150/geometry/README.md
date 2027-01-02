# RS-44 live pass geometry

Native geometry for the 2027-01-02 UTC RS-44 transmission. The GUI reservation was
01:55:22–02:03:33 UTC. Per-second site tables cover 01:41:00–02:20:00 UTC.

`orbit.cpp` parses two public GP OMM inputs with the application's native parser
and `Orbit`, emits one `.orbit` per site, and writes a detailed CSV to stdout.
Run from the repository root:

```sh
study=_ref/satellites/RS-44/20270102-0150
out=local-evidence/rs44-20270102/geometry
mkdir -p "$out"
c++ -std=c++20 -O2 -Iinclude "$study/geometry/orbit.cpp" \
  build/dev/libdatapump_satellite.a build/dev/libdatapump_orbital_files.a \
  -o "$out/orbit"
"$out/orbit" "$study/predictions/44909-OMM.kvn" \
  _ref/satellites/RS-44/20270101-0125/pass/2027-01-01-01_15-OMM.kvn \
  "$out" > "$out/fresh_20270101-1358.csv"
cmp "$out/fresh_20270101-1358.csv" "$study/geometry/fresh_20270101-1358.csv"
```

The current OMM is the RS-44 record at epoch 2027-01-01 13:58:34.695264 UTC,
from both the individual CelesTrak and Amateur group responses. The older comparison OMM is the station cache at epoch 2026-12-31
13:35:04.507296 UTC. The detailed CSV and six `.orbit` files are generated
outputs from these inputs.

The archive `.orbit` schema is preserved: UTC second, beacon center, selected
Matrix data center, elevation in degrees, and range rate in km/s. The RX data
center uses catalog 435.640 MHz, inverted +4 kHz
selection (−4 kHz at downlink), then −2.6 kHz RS-44 trim, all multiplied by
`q = 1 - range_rate/c`. Thus the pre-trim selection is 435.636 MHz. The beacon
uses 435.605 MHz before trim. `435636000 - 435605000 = 31000 Hz` (31 kHz).
This ordering matches `satellite_dials()` in `src/gui/matrix/satellite_link.cpp`.

The sites were Cedar Park CP (30.5129, −97.8187, 286 m); Loveland LV (40.42,
−105.06, 1520 m); NM2 (32.74884, −105.9776, 1234 m); NY and WV from their
capture monitor logs; and NG5P (34.81, −92.21, 100 m assumed). The NG5P
elevation and range use an assumed 100 m site height; the web receivers reported latitude and longitude, and their elevations are approximate.

Pass intervals use `predict_passes(..., min elevation 0°)`. Local Matrix receive
end uses the production rule in `satellite_panel.cpp`: evaluate
`pass_uncertainty(..., minimum 0°, radius 5 miles)`, require an end uncertainty
at most 180 s, and add that uncertainty plus the 3 s guard to predicted set.
These are independent receiver-site windows, not common visibility with Cedar
Park. The maximum old-versus-current RX center difference is evaluated at each
integer UTC second within the scheduled interval, using the current selected
downlink/trim model.

| Site | Visible window UTC | Peak UTC / elevation | Qualified local end UTC | Max RX-center difference from older OMM during TX |
|---|---|---|---|---:|
| CP | 01:49:14.923–02:10:42.896 | 01:59:35.424 / 47.112° | 02:10:49.731 | 0.266 Hz |
| LV | 01:45:54.122–02:07:42.554 | 01:56:22.944 / 71.813° | 02:07:49.285 | 0.376 Hz |
| NM2 | 01:48:09.052–02:10:15.689 | 01:58:47.189 / 78.508° | 02:10:22.397 | 0.342 Hz |
| NY | 01:48:17.536–02:02:37.950 | 01:55:18.198 / 9.358° | 02:02:46.761 | 0.148 Hz |
| WV | 01:47:50.387–02:04:54.388 | 01:56:08.326 / 15.684° | 02:05:02.236 | 0.180 Hz |
| NG5P | 01:48:22.355–02:08:44.579 | 01:58:12.372 / 32.878° | 02:08:51.619 | 0.236 Hz |

The ≤0.376 Hz element-set difference is negligible compared with the multi-kHz
frequency residuals under investigation. This compares orbital frequency
predictions only; it does not measure station oscillator error or signal SNR.
