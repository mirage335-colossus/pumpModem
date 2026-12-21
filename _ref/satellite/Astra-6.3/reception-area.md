# Scheduling one transmission for a reception area

21 December 2026. This is a model and a set of native regression cases.
No field reception probability follows from them.

## Which question the map answers

The [satellite footprint](matrix-coverage.md) compares two equally placed
reference stations. An operator choosing a reception area asks whether
one particular station can reach **all** the specified ground locations
through the same relay during one message. The transmitter may be much
closer to the subpoint than the receivers, or much farther away. Intersecting
the violet circle with the nominal footprint would not answer this question.

The [panel](../../../src/gui/matrix/satellite_panel.cpp) supplies a destination
and radius to both the common-pass predictor and the transfer planner.
With an explicit point, it uses the selected city's or map position's
estimated ground height. Without a target, live planning retains local
return geometry and simulation retains its nearby peer. Local listening,
frequency tracking, the transmitter's position uncertainty and the map's
reference radii remain distinct from the destination. The RX overlay is
the current scheduling selection even when reviewing a historical track.

## Spatial bound

The [native implementation](../../../src/satellite/region.cpp) uses the
same circle as the overlay. Define angular radius $a$ on the unit sphere
of geodetic normals as miles times 1.609344 divided by 6371.0088 km.
Let $d$ be the angle from the selected center to the satellite subpoint.
Every receiver in the circle has separation at most
$\theta=\min(\pi,d+a)$. The code uses wrapped longitude in the haversine
calculation. The radius is a map distance, with small differences from
the length of an ellipsoidal geodesic.

The following conservative extension of the
[zero-height derivation](matrix-coverage.md#why-a-slightly-smaller-circle-works)
allows receiver ellipsoid heights $g$ between −1 and +10 km.
For [WGS 84](https://epsg.io/7030-ellipsoid), the greatest principal
radius of curvature is less than $R=6400$ km. The local up vector is
the ellipsoid normal, and the sine of elevation is the projection of the
unit line of sight onto that normal, as in
[ESA's coordinate transformation](https://gssc.esa.int/navipedia/index.php/Transformations_between_ECEF_and_ENU_coordinates).

For satellite ellipsoid height $h$ in km, put $D=h+1$ and $B=R+10$.
The upper slant range $L$ and lower vertical projection $U$ used in the
forecast satisfy

$$
L^2=D^2+(B\theta)^2+2DB(1-\cos\theta),\qquad
U=(R+h)\cos\theta-R-10.
$$

To see the range bound, follow the shorter great circle of normals from
the receiver to the subpoint on the surface at height $g$. The speed of
this surface curve per radian of normal rotation is at most $R+g$.
Its displacement has norm at most $B\theta$. The component along the
final normal is at most the integral of $B\sin u$ over the intervening
angle, since the curve tangent is perpendicular to its own normal.
Add $(h-g)$ times the final normal and expand the squared distance.
The zero-height projection bound loses at most another 10 km at the
receiver. Where $U$ is positive the elevation is at least
$\arcsin(U/L)$. A negative projection cannot pass the 5° test.
For smooth peak searches below the horizon, the code instead divides a
negative $U$ by the lower distance bound $h-10$, clipping the sine to −1.

The two extrema need not coincide. Combining them can exclude workable
passes, particularly for small circles in known flat terrain. This
calculation avoids relying on a few sampled bearings. It does not model
terrain screening or buildings. Local horizon masks or known receiver
heights could tighten a future estimate.

## Admission and limitations

At each epoch the [two-leg model](transponder-budget.md) computes the
uplink from the actual configured station. Its illumination target, radio
steps, courtesy, spacecraft noise, gain and shared output apply to one
carrier. More listeners do not consume additional transponder power.
The [downlink loss](../../../include/datapump/satellite/path_loss.hpp)
increases with range and never improves at lower elevation. In the current
[thermal model](../../../include/datapump/satellite/noise.hpp) the ground
noise is independent of elevation below 2 GHz. Above it the modeled sky is
colder than the atmosphere, so a longer air path increases both noise and
attenuation. The pessimistic range and elevation thus give a lower bound
on combined carrier-to-noise density under these assumptions. The argument
would need revision for spatial noise maps or directional antenna nulls.

The [pass finder](../../../src/satellite/passes.cpp) refines the rise,
peak and set of the lower of the TX elevation and the area elevation
bound. For each candidate in this window the
[planner](../../../src/gui/matrix/satellite_transfer.cpp) checks the
configured reserve, a single supported waveform, automatic power held
across the train, and the actual UTC-aligned duration including closure.
For a nonzero area it samples both temporal endpoints and at least 15
interior points, targeting at most five seconds per interval up to 2,048
intervals. The live allowance adds 15 or 60 seconds. If a peak-centered
LEO plan fails, it tries eight start times across the remaining window.
The live handoff verifies the target, correction, visibility and frozen
link again. GEO remains an attended current-window operation.

A grazing interval, short fade or possible start can fall between samples.
Nominal common visibility cannot establish actual relay operation.
The forecast assumes comparable RX chains and independent Doppler tuning
at each receiving location. One shared receive dial across a wide area
could have large frequency errors. The simulation renders one physical
receiver at the center with its own delay, orbit error and fading, after
admission for the disk. A successful decode there is evidence about that
simulated receiver alone.

## Reproducible margin comparison

The [transfer test](../../../tests/test_satellite_transfer.cpp) uses the
[RS-44 fixture](../../../tests/satellite_fixture_elements.cpp), beginning
at Unix second 1797777780, station 30.5129° N 97.8187° W, destination
three degrees south, zero ellipsoid heights, 2.5 W fixed, 0 dBi, typical
noise, full average power, one word, one closing slot and a 15-second
conditional live allowance. These values describe a numerical fixture.

| Destination | Peak of shared elevation bound | Reserve | Outcome |
|---|---:|---:|---|
| Point | 72.49° | 13 dB | Fits |
| 1,000 mi radius | 21.65° | 13 dB | 1.75 dB downlink sensitivity deficit |
| Same area | 21.65° | 10 dB | Fits |

The [deficit](pass-deficit.md) uses quarter-dB steps and recombines
uplink noise. Neither a higher TX setting nor a guaranteed gain from
receiver replacement follows from this result. Separate
[geometry](../../../tests/test_satellite_region.cpp) and
[pass](../../../tests/test_satellite_passes.cpp) tests cover polar and
date-line cases, heights, boundary and interior bearings, clipped
corrections and point equivalence. The
[live fixture](../../../tests/test_satellite_live.cpp) uses an in-memory
radio and exercises waiting and start validation without RF.
