# Converting the station elevation to the orbit reference

The **Height m MSL** editor uses metres above approximate mean sea level. The [offline terrain grid](terrain/README.md) estimates ground level. For a better station estimate, enter the antenna elevation, including its mast, then apply the station. A GNSS unit may report either a geoid-referenced or an ellipsoidal height. Check its output datum first. Clearing the editor or entering **Auto** and applying the station requests the ground estimate again.

The [native orbit API](../../../include/datapump/satellite/orbit.hpp) and local prediction files use height above the WGS-84 ellipsoid. The GUI therefore adds an estimated local geoid undulation to each MSL value. Let $H$ denote the approximate orthometric elevation in the editor, $N$ the geoid's height above the ellipsoid, and $h$ the ellipsoid height used for tracking. The [NOAA National Geodetic Survey](https://www.ngs.noaa.gov/GEOID/GPSonBM96/gpsbms.html) gives the convention

$$h \simeq H + N.$$

Both the terrain and conversion here use EGM2008. The older NOAA example illustrates the sign convention. At 30.5° N, 97.5° W our rounded grid gives $N=-27.25$ m. A 300 m MSL antenna thus enters the orbit calculation at 272.75 m. The sea surface is 0 m in the editor. Its ellipsoid height can be positive or negative.

When an older snapshot is read, the GUI displays $h-N$. Reapplying its rounded location preserves the exact stored coordinates and their observation context. A changed height invalidates the earlier site's Doppler fit and beacon observations. A change to the radius alone preserves the center height. A new map point or place selection uses the new location's terrain. The simulated destination uses its own estimate.

## Data and accuracy check

The [NGA EGM2008 grid distributed by PROJ](https://cdn.proj.org/us_nga_egm08_25.tif) is a public-domain 2.5 arcminute GeoTIFF, according to [PROJ's provenance and licence notes](https://cdn.proj.org/us_nga_README.txt). This is the global geoid-undulation model associated with [Pavlis et al. (2012)](https://doi.org/10.1029/2011JB008916). The hash below identifies the specific distributed grid, acquired 21 December 2026 UTC.

The [compiled table](../../../include/datapump/satellite/egm2008.inc) keeps 360 whole-degree longitude samples and 181 latitudes including both poles. Each is a signed 8-bit number of metres rounded to the nearest integer. The table uses **65,160 bytes** before any binary alignment. The [interpolation](../../../include/datapump/satellite/geoid.hpp) is bilinear with periodic longitude. No GeoTIFF reader or data service is needed in the application.

A deterministic check compares the reduced lookup to every sixth node on both axes of the full grid, including the nodes used for encoding. At these 1,038,240 quarter-degree points the absolute differences were 0.220 m at the median, 0.924 m at the 95th percentile and 15.194 m at the largest sampled discrepancy. Nodes are equally weighted by angular index, so polar regions are overrepresented relative to surface area. These statistics quantify reduction error against a model. They do not bound errors between nodes, global geoid errors, local sea-level variations, elevation within a terrain cell, or an antenna's height above the ground. See the separate [Doppler sensitivity calculations](height-sensitivity.md).

## Reproduce the reduction

Use a locally obtained copy of the above GeoTIFF and Python 3 with libtiff. The [generator](tools/geoid-data.py) rejects a different source hash and reads only the fixed grid layout. Some libtiff builds warn about GeoTIFF metadata tags they skip. The generator supplies the pinned registration, orientation and spacing directly.

```sh
python3 _ref/satellite/Astra-6.3/tools/geoid-data.py us_nga_egm08_25.tif /tmp/egm2008.inc
cmp /tmp/egm2008.inc include/datapump/satellite/egm2008.inc
```

| File | SHA-256 |
|---|---|
| us_nga_egm08_25.tif | `4191d471eefebf24091b56dbc604353cb3b8cf8cc70e448bb9ae56a272bef17a` |
| egm2008.inc | `1f0d94ed8b84497927ae3090e4c5a2e4a6c809b58b66424a9f1a416b9521b8f0` |
