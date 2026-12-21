# Solar illumination of the spacecraft

This note describes the [geometric illumination calculation](../../../src/satellite/illumination.cpp) used for satellite condition scenarios. It supplies a visible fraction of the solar disk from the spacecraft. The fraction is geometric and independent of the spacecraft's measured electrical power. A solar panel can face away from the Sun even in full geometric illumination.

## Coordinates and assumptions

The input is the WGS-84 geodetic subpoint and ellipsoid height in kilometres from the propagated orbit, together with Unix UTC seconds. The [WGS-84 reference constants](https://earth-info.nga.mil/?action=wgs84&dir=wgs84) are 6378.137 km equatorial radius and 1/298.257223563 flattening. Convert the subpoint and height to an Earth-fixed position using the ellipsoid normal.

The [US Naval Observatory approximate solar coordinates](https://aa.usno.navy.mil/faq/sun_approx) give apparent ecliptic longitude, mean obliquity and Sun–Earth distance from days since J2000. The implementation converts these to equatorial coordinates of date and rotates them to Earth-fixed coordinates using the same GMST approximation as the [orbit propagator](../../../src/satellite/orbit.cpp). Subtract the spacecraft position to obtain the topocentric Sun direction and distance. The solar disk radius uses the [IAU nominal solar radius and astronomical unit](https://doi.org/10.3847/0004-6256/152/2/41) of 695700 km and 149597870.7 km respectively.

The USNO gives about one arcminute angular accuracy within two centuries of 2000. Its approximation and the mean sidereal rotation do not include a full nutation, polar motion, Earth-orientation or time-scale solution. The function accepts dates from 1900 through 2100 and positive heights up to 100000 km. Invalid inputs return darkness. Orbital element uncertainty is additional. The result omits atmospheric refraction, absorption, clouds, panel orientation, degradation and spacecraft self-shadowing. Effective solar power can differ greatly from the visible disk fraction.

## Occultation

Let r be the Earth-fixed spacecraft position in units of the equatorial radius. Let A be the diagonal matrix with entries 1, 1, and 1/(1−e²). A ray r + t d intersects the reference ellipsoid when the quadratic t²(dᵀAd) + 2t(rᵀAd) + (rᵀAr−1) = 0 has a positive solution. The limb has zero discriminant.

Choose d0 toward the geocenter and u perpendicular to d0 in the plane containing the Sun center. Write d proportional to d0 + x u. Solving the discriminant for the positive tangent gives the local angular Earth radius atan(x). For ordinary fully lit or dark conditions, bounding spheres avoid this calculation. The solar angular radius is asin(Rsun/distance). The code intersects the apparent solar disk with a circular Earth limb of this local angular radius in the tangent plane. The illuminated fraction is one minus overlap area divided by solar disk area. The circular approximation does not resolve the slight change of Earth limb curvature across the solar disk. The small-angle planar area approximation is most useful for Earth orbit where the solar disk is small.

A uniform solar surface brightness is assumed. Limb darkening and spectral variation are ignored. The calculation describes geometrical eclipse including penumbra, with no sharp binary switch at the solar center. A real panel's current and a battery's response need additional models. Atmospheric attenuation near the limb may change effective eclipse timing, especially for low orbits.

## Checks and limits

The [native regression](../../../tests/test_satellite_illumination.cpp) covers sunward and night-side low orbit, equatorial GEO at the March equinox and June solstice, smooth penumbra, invalid inputs and an independent approximate ray integration. At J2000 noon the independent check uses a subsolar longitude of 0.82°, declination −23.03° and distance 147.1 million km. At latitude 0°, longitude 117° and 600 km height, tracing 400 × 400 equal-area solar disk samples against the WGS-84 ellipsoid gives about 0.473 visible. The tolerance of 0.03 allows for rounded solar coordinates and the local circular-limb approximation. The calculation is a geometric check, not a measurement of a satellite's bus voltage.

For higher fidelity, compare eclipse ingress and egress against an independently validated ephemeris and ray-traced limb at many inclinations, then compare available power to telemetry. Earth shadow and temperature need not have the same time dependence. No numerical error bound for a particular spacecraft's solar array or power supply follows from these checks.
