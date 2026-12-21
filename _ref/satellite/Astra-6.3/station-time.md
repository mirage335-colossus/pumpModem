# Civil time at the satellite station

20 December 2026. Satellite displays use the station's local civil time after its location is selected. UTC remains the internal time scale for SGP4 propagation, FT4/FT8 slots, measurement timestamps and prediction files. The computer's own timezone can differ from the radio station's timezone.

## Data and interpretation

The native [station clock](../../../include/datapump/satellite/station_time.hpp) combines two offline datasets. [Timezone Boundary Builder 2026f](https://github.com/evansiroky/timezone-boundary-builder/releases/tag/2026f) supplies geographic polygons derived from OpenStreetMap. [IANA tzdata 2026f](https://data.iana.org/time-zones/tzdb-2026f/tz-link.html) supplies offset changes and abbreviations for each named zone. A longitude divided into fifteen-degree bands cannot reproduce civil borders, half-hour offsets or daylight saving.

The included map uses the full 419-zone land dataset, retaining the original IANA identifiers. It subdivides two-degree cells near a boundary to 0.0078125 degrees, about 870 metres north–south. It assigns a zone only when an entire cell is covered by a single source polygon and intersects no competing zone. Shared or overlapping boundary cells and uncovered coastal cells return an explicit unresolved-local-zone UTC display. The lookup therefore sacrifices coverage close to a border instead of claiming a precision the table does not contain. Open ocean is unresolved. The geographic data describes current boundaries. Looking up an old instant at current coordinates does not reconstruct past border changes.

The transition table covers Unix seconds 0 through 4133980799, corresponding to 1 January 1970 through 31 December 2100. Historical transitions come from TZif files. Future transitions follow the rules supplied by that version of tzdata. Future civil-time decisions can invalidate those projections. A bundled offline application cannot discover a new law by itself. Updating the tables is a development or release operation. Dates outside that range have an explicit UTC fallback or unavailable-time indication.

Three named preset coordinates have an exact metadata exception when their map cell is unresolved. Brownsville TX uses `America/Chicago` at (25.900000, −97.500000), supported by [the city-specific standard and daylight time record](https://www.timeanddate.com/worldclock/usa/brownsville). Vatican City uses `Europe/Vatican` at (41.902222, 12.453056), consistent with [its seasonal clock changes](https://www.timeanddate.com/time/zone/vatican-city-state/vatican-city). Ürümqi at (43.800000, 87.583333) deliberately uses `Asia/Shanghai`, the Beijing-time interpretation. [IANA's China notes](https://data.iana.org/time-zones/tzdb-2026f/asia) explain that both Beijing time (UTC+8) and Xinjiang time (UTC+6) are used in Xinjiang, including official contexts. The overlapping source zones cannot select a person's intended convention. This preset therefore makes a documented choice rather than claiming that UTC+8 is the only locally recognized time. All three exceptions match the compiled coordinates within 0.00000005 degrees. They do not assign a zone to neighboring ambiguous coordinates.

The returned clock contains the IANA name, date-specific abbreviation, signed offset in seconds and a resolution status. Formatting includes the numeric offset because abbreviations such as CST are ambiguous worldwide. Current and simulated instants are looked up independently. Chicago can therefore show CST for a December wall clock and CDT for a simulated July without changing the orbital times. The repeated hour when daylight saving ends remains distinguishable by its abbreviation and offset.

## Reproduction

The checked-in native data is sufficient for builds. The application and build do not download timezone data or invoke Python. To regenerate it, obtain the pinned public boundary ZIP and a local IANA 2026f zoneinfo tree, and run the [development generator](tools/station-time-data.py). The Python 3.13 utility uses Shapely 2.1.2 for geometric predicates and the standard-library TZif reader. These tools do not participate in radio or signal processing.

The boundary input is `timezones.geojson.zip` from the 2026f release. Its SHA-256 is `2d160501c844d382233f30b0cd0db2533fe17f93a118a3d38959fe73e3ac20c3`. It contains `combined.json`. Preserve the original polygon ordering and IANA names. For each cell the generator queries intersections against the original geometry and requires full coverage before resolving a zone. Repeated four-child subtrees share one record. It does not simplify boundaries or infer a station from a nearby city.

```sh
python3 -B _ref/satellite/Astra-6.3/tools/station-time-data.py \
  /path/to/timezones.geojson.zip src/satellite/station_time_data.inc \
  --zoneinfo /path/to/zoneinfo-2026f
```

The transition generator first retains explicit TZif transitions. Beyond the last explicit entry it checks each day and refines each detected offset or abbreviation change to one second using the same local IANA rules. Adjacent redundant entries are removed. The source records the data version and input hash. No runtime filesystem access, process launch, local `TZ` mutation or host-timezone lookup is used.

## Checks and limitations

The [native regression](../../../tests/test_satellite_station_time.cpp) covers Cedar Park's standard and daylight time, both sides of the March and November transitions, New York, London, quarter-hour and half-hour offsets, Arizona's summer, Lord Howe's half-hour seasonal change, and Brazil's historical daylight saving versus its current rule. The sampled Chicago/New York shared polygon boundary near 36° N is unresolved at the boundary and resolves differently on its two sides. Ocean coordinates, invalid stations, nonfinite instants and dates outside the transition table retain explicit fallback behavior.

The complete table contains 16,200 top-level entries, 1,425,064 child entries and 36,555 time transitions for 419 zones. The generated include occupies 8,107,759 source bytes. A standalone GCC 14 Release test executable occupied approximately 6.25 MB, predominantly constant table data. A finer map or a more compact encoding could improve the resolution or footprint.

The native regression and its ASan/UBSan build passed. All 654 compiled location presets resolve after the three explicit metadata exceptions. Before those exceptions, 651 resolved and the three listed cities correctly reported unresolved. The preset tests also perturb each coordinate by 0.0000001 degrees and confirm that the surrounding ambiguous cell remains unresolved. Boundary endpoint tests include both poles, both antimeridians and their immediately adjacent floating-point coordinates. Clamping the final tile indices avoids rounding past the last array cell at those endpoints.

Passing these cases establishes the bundled lookup and formatting behavior. It does not establish the legal applicability of every geographic polygon, every historical border or future legislation. Very small islands and stations within an unresolved boundary cell can require a more detailed local lookup in a future implementation. The station-time code is independent of Doppler, radio frequency, FT slot timing and simulation speed.

## Attribution and redistribution

The geographic table is a derived database under [Open Data Commons Open Database License 1.0](station-time-boundary-license.txt), © OpenStreetMap contributors and Timezone Boundary Builder contributors. Retain this attribution, the complete data license, the source links and access to the derived table when distributing it. The [IANA license](station-time-iana-license.txt) places the applicable time-zone data in the public domain. These data terms do not replace the repository's application-source license.
