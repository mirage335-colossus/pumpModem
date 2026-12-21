# Offline terrain defaults for the Satellite tab

The [native lookup](../../../../src/satellite/terrain.cpp) estimates the ground elevation above mean sea level at a selected latitude and longitude. The operator can replace this estimate with the antenna's actual elevation. The [station-height calculation](../height-sensitivity.md) quantifies the resulting tuning differences. A point elevation cannot predict blockage by nearby hills or buildings.

## Source and vertical reference

The source is NOAA National Centers for Environmental Information (2022), [ETOPO 2022 15 Arc-Second Global Relief Model](https://doi.org/10.25921/fd45-gt74), specifically the [60 arc-second ice surface GeoTIFF](https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/data/60s/60s_surface_elev_gtif/ETOPO_2022_v1_60s_N90W180_surface.tif), accessed 2026-12-21 UTC. The [NOAA product page](https://www.ncei.noaa.gov/products/etopo-global-relief-model) distinguishes the surface and bedrock versions. This grid includes ice above the bedrock in Greenland and Antarctica. Land heights are relative to EGM2008. The [user guide](https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/docs/1.2%20ETOPO%202022%20User%20Guide.pdf) describes conversion from geoid-referenced height to ellipsoidal height. The orbit code expects WGS84 ellipsoid height, which requires adding the local geoid undulation to an orthometric elevation. That conversion is separate from this table.

[MacFerrin et al. (2025), Earth System Science Data 17, 1835–1849](https://essd.copernicus.org/articles/17/1835/2025/) document the source data, CC0 licensing, validation against ICESat-2 and the limits of comparing a point with an area mean. Their published 7.17 m global RMSE does **not** characterize this coarser product. The input here already averages terrain across a cell about 1.85 km north–south and at most 1.85 km east–west. Resolution varies with latitude. Buildings, antenna mounts, and the heights of individual summits can differ substantially from the cell values.

## What is compiled in

The [generator](build.cpp) emits [constant tables](../../../../src/satellite/terrain_data.inc). The application does no file access, network lookup, interpolation across shores or decompression for this feature.

| Component | Binary data | Purpose |
|---|---:|---|
| Row boundaries | 678,852 bytes | One arc-minute ocean mask, including small islands and water within a coarse block |
| 5,789 fine tiles | 439,964 bytes | Original rounded one arc-minute cells around the 654 [place presets](../../../../include/datapump/satellite/places.hpp) |
| 57,092 additional cells | 342,552 bytes | Preserve steep peaks and valleys where the coarse estimate would be off by at least 700 m |
| Adaptive degree squares | 1,550,111 bytes | Compact ground heights for the rest of the world |

The combined tables take 3,011,479 bytes. An optimized x86-64 GCC object measured 3,012,715 bytes of code and read-only data, about 2.87 MiB. Source text is larger. Linker layout and any separate geoid table affect the installed binary size.

1. The input consists of 21,600 × 10,800 north-to-south cells. Round heights to metres. Traverse connected non-positive elevations from ocean and strait seeds with east–west wrapping. Additional depths below −500 m identify disconnected deep water. Approximate the Caspian surface by limiting depths there to −28 m before traversal. Retain other enclosed depressions where possible. Return zero MSL over the marked ocean.
2. Within each one-degree land-containing square, measure the standard deviation of nonmarine heights. Choose a square block side of 60, 30, 20, 15, 12, 10, 6, 5, 4 or 3 arc-minutes according to the thresholds in `resolution()`. Encode each block's nonmarine mean using an eight-bit value with a local base height and scale. Flat squares can be represented by one mean. Coastline classifications still use the full input resolution.
3. Retain the one arc-minute samples for each preset's 0.1° tile and eight neighbours. This uses the existing place list as a proxy for common selection areas, with no personal coordinates or population database. Elsewhere, store exceptional source cells when coarse averaging and quantization would give an error of at least 700 m.
4. A lookup uses binary searches of the coast, place and exception tables, then a direct block lookup if needed. The longitude seam maps +180° and −180° to the same column. Invalid coordinates return zero. The two polar rows describe cell centres adjacent to the pole.

This is one size/accuracy tradeoff. Small islands, canals, levees and narrow sea passages can be lost by the source grid or the flood fill. Very low land connected to the sea in that grid can appear at zero. Inland lakes other than the Caspian can retain floor elevations or be classified as ocean. Values can jump across block edges. A separate water-surface inventory, finer regional data or a surveyed antenna position can improve individual sites. No terrain height should be mistaken for a local horizon mask.

## Checks and limits

The generator measured errors against all **79,768,544** nonmarine cells of the rounded, water-adjusted input. A second pass through the native lookup at all **233,280,000** cell centres reproduced those figures and returned zero at every one of the **153,511,456** marked marine cells. The weighting is per angular cell. It gives more weight per unit land area near a pole and does not represent the distribution of stations.

| Absolute compression error statistic | Metres |
|---|---:|
| Median | 14 |
| Mean | 38.18 |
| Root mean square | 78.04 |
| 90th percentile | 100 |
| 95th percentile | 168 |
| 99th percentile | 354 |
| Maximum | 699 |

The maximum is a consequence of the exception rule. It **does not bound actual station elevation error**. Before storing the extra 57,092 cells, measured compression error reached 2,940 m. Mean absolute error was 38.77 m and RMS was 81.18 m. The extra 343 kB primarily reduced outliers.

The [native test](../../../../tests/test_satellite_terrain.cpp) checks invalid inputs, poles, the antimeridian, marine surfaces, an inland depression, rough terrain, the place list, and the centre of every degree square. Rounded source values include Cedar Park TX at 286 m, Denver CO at 1,596 m and La Paz at 3,724 m. These are cell means at the catalog coordinates, independent of an individual operator's location.

## Reproduction

The following commands run from the repository root with a local copy of the GeoTIFF. The standalone generator uses a C++20 compiler and libtiff development headers. Neither a TIFF reader nor the original raster is required to build or run Data Pump. Check the input digest before generating.

```sh
sha256sum ETOPO_2022_v1_60s_N90W180_surface.tif
c++ -std=c++20 -O3 -Iinclude _ref/satellite/Astra-6.3/terrain/build.cpp -ltiff -o /tmp/build-terrain
/tmp/build-terrain ETOPO_2022_v1_60s_N90W180_surface.tif > /tmp/terrain_data.inc
sha256sum /tmp/terrain_data.inc
cmp /tmp/terrain_data.inc src/satellite/terrain_data.inc
```

| Input or output | SHA-256 |
|---|---|
| NOAA GeoTIFF, 465,969,062 bytes | `9d27d4b8ea8e76977e2988bca667d7c8fa68b927355feffcddd6b4875a7fd08e` |
| Generated C++ include, 9,035,722 bytes | `7499646fd3cdbbc55eb9d9ad25e22ebc655a5da6ff907b5fd5683c569f4f44ab` |

Changing the preset list or classification rules can change the output hash. Re-evaluate compression and water handling when the source changes.
