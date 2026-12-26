# Five moving landmarks for the offline sky

The [planet overlay](../../../src/gui/matrix/sky_planets.hpp) estimates
geometric azimuth and elevation at map UTC for the five classical naked-eye
planets. Its calculations are local to the display. They never influence
radio tuning, clock adjustments or satellite predictions.

## Position and brightness

The orbital elements and rates come from tables 2a and 2b in
[JPL’s Approximate Positions of the Planets](https://ssd.jpl.nasa.gov/planets/approx_pos.html).
This fit covers the entire 1900–2100 display interval without switching
models in 2050. Jupiter and Saturn include the extra slow anomaly terms.
Subtracting the Earth–Moon barycenter from each heliocentric position
gives the approximate line of sight, including the apparent retrograde
motion of planets as Earth overtakes them. A rotation by the J2000
obliquity gives equatorial vectors for the [star overlay’s precession
and local horizon convention](planetarium-stars.md#local-direction-and-checks).

The magnitude estimates use the phase angle at the planet and the
Sun–planet and Earth–planet distances in AU, following
[Paul Schlyter’s visual magnitude approximations, section 15](https://stjarnhimlen.se/comp/ppcomp.html#15).
Saturn’s ring opening uses a fixed pole in the J2000 frame. These are
relative brightness cues. Twilight, buildings, haze, local light pollution
and glare can hide a planet even when it is above the geometric horizon.

For this visual scale UTC approximates ephemeris time and UT1. The
calculation omits planetary light time, the observer’s parallax, nutation,
aberration and atmospheric refraction. JPL’s tabulated nominal errors
describe heliocentric quantities. They do not bound the apparent angle
from a given station. These landmarks are unsuitable for precision
astrometry or predicting contacts during a transit.

## Independent checks

For 2025-01-01 00:00 UTC, the [January ephemeris at 0h UT](https://swissephemeris.com/ephemeris/2025/january)
lists Greenwich sidereal time 06h43m36s. At 51.5° N, 0° E, converting
the rounded equatorial coordinates by the [US Naval Observatory’s
horizontal transform](https://aa.usno.navy.mil/faq/alt_az) gives these
reference directions. The last column is the angular separation between
the reference and the native calculation, rounded to 0.01°.

| Object | Right ascension | Declination | Azimuth | Elevation | Separation |
|---|---|---|---:|---:|---:|
| Mercury | 17h16m | −21°56′ | 38.11° | −55.91° | 0.07° |
| Venus | 22h02m | −13°35′ | 295.11° | −35.17° | 0.09° |
| Mars | 08h21m | +23°33′ | 136.97° | +56.37° | 0.14° |
| Jupiter | 04h48m | +21°47′ | 227.92° | +52.80° | 0.13° |
| Saturn | 23h06m | −07°55′ | 284.57° | −21.25° | 0.04° |

The ephemeris rounds right ascension to one minute of time (0.25° per
minute), so this check can only resolve gross position or frame errors.
Three close approaches also test that the planets move with the date.
At the same site the [display Sun](planetarium-bodies.md) and
[Mercury](https://eclipse.gsfc.nasa.gov/transit/catalog/MercuryCatalog.html)
were 0.025° apart at 2019-11-11 15:20 UTC, versus 0.021° in the NASA
catalog. For [Venus](https://eclipse.gsfc.nasa.gov/transit/catalog/VenusCatalog.html)
at 2012-06-06 01:29 UTC the figures were 0.152° and 0.154°.
At the [Jupiter–Saturn conjunction](https://www.timeanddate.com/astronomy/planets/great-conjunction)
on 2020-12-21 at 18:20 UTC the calculated separation was 0.113°,
close to the reported 0.1°. These examples check the geometry before
horizon and glare filtering. They do not imply local visibility.
