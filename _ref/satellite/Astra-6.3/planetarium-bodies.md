# Sun and Moon in the local sky

The [planetarium ephemeris](../../../src/gui/matrix/sky_bodies.hpp) uses
the same display time, WGS-84 site and Greenwich mean sidereal rotation as
the satellite view. It runs locally. The [existing Sun
direction](../../../src/satellite/illumination.cpp) follows the
[US Naval Observatory solar approximation](https://aa.usno.navy.mil/faq/sun_approx).
The Moon uses the short Astronomical Almanac series in David G. Simpson,
[An Alternative Lunar Ephemeris Model, equations 1–4](https://www.davidgsimpson.com/software/slunar.pdf#page=2).
These give ecliptic longitude, latitude and horizontal parallax of date.
The conversion to equatorial and then Earth-fixed coordinates stays in the
frame of date. Subtracting the observing site before computing azimuth
and elevation accounts for nearly a degree of lunar parallax near the horizon.

The [lunar phase](https://aa.usno.navy.mil/faq/moon_phases) comes from
the Sun–Moon–observer angle, with a nominal solar distance of 1 AU.
The separate Sun bearing also gives a direction for the bright limb when
the Sun is below the observer's horizon. This geometric phase excludes
Earth's shadow. UTC approximates the astronomical time scales. The model
omits refraction, local obstructions and eclipse photometry. It provides
visual landmarks from 1900 through 2100, with no role in RF scheduling.

## Independent reference checks

Each bearing pair below is azimuth clockwise from true north, then elevation.
The published eclipse circumstances give an independent check on sky
position at two phases. The Texas Sun bearing also locates the Moon near
the center of totality. The lower California elevation tests parallax.

| Site and UTC | Published | Native calculation |
|---|---|---|
| [Texas, 32.976292° N, 96.582335° W, 156 m](https://aa.usno.navy.mil/calculated/eclipse/solar?eclipse=12024&height=156&label=Sigmund+and+Albert%27s+Observatory%2C+TX&lat=32.976292&lon=-96.582335&submit=Get+Data), 2024-04-08 18:43:12.5 | Sun 188.8°, 64.4° at maximum | Sun 188.76°, 64.38°. Moon 188.44°, 64.51°. Illuminated fraction 0.000003 |
| [San Francisco, 37.76° N, 122.44° W](https://aa.usno.navy.mil/calculated/eclipse/lunar?eclipse=12025&label=San+Francisco%2C+CA&lat=37.76&lon=-122.44&submit=Get+Data&tz=8&tz_sign=-1), 2025-03-14 03:55:42 | Moon 103.3°, 21.1° at penumbral entry | Moon 103.45°, 21.19°. Illuminated fraction 0.999961 |

The Texas source uses UT1. The San Francisco table uses fixed UTC−8 with
decimal minutes. These checks cover specific geometries, without implying
a uniform accuracy bound or sufficient precision to predict eclipse contacts.
