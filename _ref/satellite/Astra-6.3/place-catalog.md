# Station and destination presets

20 December 2026 · Local geographic reference for the [Satellite tab](../../../docs/matrix-satellite.md).

**21 December update.** The zero heights and UTC-only clocks described in this original survey have since changed. The preset table still supplies just a horizontal location. The Satellite panel now estimates each endpoint's [ground elevation](terrain/README.md), converts it to [ellipsoid height](geoid.md) for orbit geometry and displays the [station's local time](station-time.md) where available. Check the antenna elevation above mean sea level before using an exact site.

The [compiled table](../../../include/datapump/satellite/places.hpp) has 654 distinct labels in 235 countries and territories, with 517 combinations of country and region. It includes all 50 US states and the District of Columbia, all Canadian provinces and territories and the original ten shortcuts. This is a selection of useful map starting points. It is neither an exhaustive gazetteer nor a ranking of cities by population or technical employment.

## Why these points

* Major population centers give useful endpoints on different continents. Capital and island locations supply coverage where a global population cutoff would leave large gaps.
* Smaller engineering and university communities include Waterloo, Hsinchu, Tsukuba, Cambridge, UK, and Cambridge, Massachusetts. The examples are editorial choices, without a measured occupational threshold.
* Geography matters independently of population. For example, compare Purcellville, Leesburg, Winchester and Harpers Ferry around the Blue Ridge, or try Fairbanks, Utqiaġvik, Longyearbyen, Ushuaia and Dunedin at markedly different latitudes. Nearby presets such as Austin, Cedar Park and Round Rock help compare local geometry. A city on either side of a ridge does not introduce a terrain mask into the propagator.

## Coordinate provenance and limitations

The table combines the ten pre-existing presets, 312 coordinates selected from the locally installed [IANA time-zone database location table](https://data.iana.org/time-zones/tzdb/zone.tab), and 332 manually chosen approximate geographic points. Country names draw on the local [country-code table](https://data.iana.org/time-zones/tzdb/iso3166.tab) with short display names. Region names and the six browse groups are editorial. The groups keep each country or territory together, including cross-continental cases. North America includes Central America and the Caribbean. These navigation choices have no bearing on borders, radio jurisdiction or operating permissions.

The local public-domain files identified themselves as tzdb 2026f. The exact inputs can be distinguished from later revisions by SHA-256.

| File | Digest |
| --- | --- |
| zone.tab | `e2e8e31c4e10f44576c79345e76060591dbb3eef6ce14e006afc8a373caa9593` |
| iso3166.tab | `837c80785080c8433fd9d4ea87e78f161ac7a40389301c5153d4f90198baeb2a` |

The older zone.tab format conveniently associates one country code with each reference point. Split the signed latitude and longitude fields and convert degrees, minutes and optional seconds to signed decimal degrees, east positive. The time-zone ID names a representative location. The point can be coarse, especially on islands. It does not define a city boundary or an antenna position. Decimal digits retained from conversion do not establish precision. No time-zone conversions, system location lookups, local data files or network services are needed at runtime. All clocks still use UTC.

Treat each point as a first approximation at zero height. A latitude error of 0.01° alone is roughly 1.1 km. A point selected for convenience may be farther away than the initial five-mile radius. Refine latitude, longitude and height before using the [regional Doppler bound](regional-simulation.md) or saving an orbit fit. This matters especially near a fast, high pass.

## Lookup behavior

Typing in Quick picks searches the full table. In geographic browsing it searches within the selected country and optional region. Space-separated terms can occur in any order across the city, region and country. The search folds case and common Latin accents in the catalog, including São Paulo, Montréal and Wrocław. It preserves original labels and selection IDs. It does not transliterate arbitrary scripts, resolve aliases or geocode free text. The count excludes Map / coordinates, Nearby and any retained choice outside the filter. The current station and destination remain independent.

[Panel tests](../../../tests/test_satellite_panel.cpp) check unique names and positions, numeric ranges, coverage, the original picks, filtering, no-match handling and endpoint retention. They do not validate every coordinate against a survey.
