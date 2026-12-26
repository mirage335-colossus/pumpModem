# Bright landmarks for the offline planetarium

The [native star overlay](../../../src/gui/matrix/sky_stars.hpp) uses 50
stars. Its purpose is to help someone align the displayed satellite path
with a few conspicuous patterns in a real sky. The connecting lines are
simple visual guides. They do not mark constellation boundaries.

## Positions and brightness

Credit to the International Astronomical Union, Division C Working Group on
Star Names. The [IAU Catalog of Star Names](https://www.pas.rochester.edu/~emamajek/WGSN/IAU-CSN.txt)
of 4 April 2022 supplies the J2000 equatorial positions and visual
magnitudes for the named stars. See also the [IAU naming overview](https://www.iau.org/public/themes/naming_stars/).
The selection is local and the positions are rounded to 0.001°.
Two other anchors come from [SIMBAD for γ Cassiopeiae](https://simbad.idia.ac.za/simbad/sim-ref?bibcode=1988PASP..100..233Y&simbo=on)
and the [J2000 listing for ζ² Scorpii](https://theskylive.com/sky/stars/zeta2-scorpii-star).
The latter position is converted from hours and sexagesimal degrees.

| Pattern | Star order used by the drawing |
|---|---|
| Orion | Betelgeuse, Bellatrix, Mintaka, Alnilam, Alnitak, Saiph, Rigel |
| Big Dipper | Dubhe, Merak, Phecda, Megrez, Alioth, Mizar, Alkaid |
| Cassiopeia | Caph, Schedar, γ Cas, Ruchbah, Segin |
| Southern Cross | Acrux, Gacrux, Imai, Mimosa |
| Summer Triangle | Vega, Deneb, Altair |
| Scorpius | Dschubba, Antares, Paikauhale, Larawag, Xamidimura, ζ² Sco, Sargas, Shaula, Lesath |
| Individual stars | Polaris, Sirius, Canopus, Arcturus, Rigil Kentaurus, Capella, Procyon, Achernar, Hadar, Aldebaran, Spica, Pollux, Fomalhaut, Regulus, Castor |

The isolated stars are magnitude 2.13 or brighter. The six patterns include
a handful of fainter anchors down to magnitude 3.62 to make their shapes
recognizable. Haze, glare, variable stars and the observer's eyesight all
affect which points actually appear. For unresolved multiples a component's
catalog magnitude can be fainter than the combined light seen by eye.

## Local direction and checks

The renderer uses the station's geodetic latitude, east-positive longitude
and map UTC. The [IAU 1976 precession angles](https://github.com/liberfa/erfa/blob/master/src/prec76.c)
rotate each J2000 direction to the mean equator and equinox of date.
The existing satellite sidereal angle gives mean local hour angle after
adding longitude and subtracting right ascension. The horizontal transform
uses the [US Naval Observatory azimuth and altitude convention](https://aa.usno.navy.mil/faq/alt_az),
with mean rather than apparent coordinates throughout. Azimuth increases
eastward from true north. The visual model covers 1900 through 2100,
approximates UT1 with UTC and omits refraction, proper motion, nutation,
aberration and polar motion. It is independent of all radio predictions.

At 2000-01-01 12:00 UTC the [USNO sidereal formula](https://aa.usno.navy.mil/faq/GAST)
gives Greenwich mean sidereal angle 280.4606°. Pick a longitude such
that the angle plus longitude equals a star's right ascension modulo 360°.
Its meridian elevation is 90° minus the absolute difference of latitude
and declination. At 30° N, 168.33232° E Betelgeuse therefore lies due south
at 67.407°. At 30° S, 93.81106° W Acrux lies due south at 56.901°.
These are geometric checks with the rounded catalog, independent of the
camera orientation and the observer's time zone.
