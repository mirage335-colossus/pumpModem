# Matrix FSK coverage from a ground station

**Implementation and theoretical geometry, 21 December 2026.** The map
asks where a comparable receiver could hear a transmission from the selected
station at the displayed instant. This is a conditional planning estimate.
It says nothing about whether another station is listening, whether the
reverse link fits or whether enough of a pass remains to send a message.

## From an uplink to a boundary

The [map owner](../../../src/gui/matrix/satellite_panel.cpp) fixes the
transmitting station, including its height. It uses the corrected orbit at
the displayed time and evaluates each enabled linear mode separately.
The uplink must reach 5° elevation. The selected offset must place the
carrier inside that mode. Live automatic control also checks the radio
bands and any QO-100 conversion. A disabled target can still matter for
[Auto courtesy](courtesy-operators.md) on an overlapping uplink.

Automatic power uses the limit for the remaining local pass, including
the closest approach and applicable radio steps. The remote point cannot
change this drive. A transfer in progress uses its held power. Courtesy
reduces mean uplink power once. Live calculations assume an available
relay. Simulation evaluates the selected [spacecraft state](spacecraft-health.md)
at the displayed time, including outages, and uses its relay settings.
The map estimates possible destinations independently of the particular
simulation destination picked for message scheduling.

The [native link planner](../../../src/gui/matrix/satellite_link.cpp)
evaluates the uplink, [transponder gain and shared power](transponder-budget.md),
downlink and [receiver temperatures](thermal-model.md). The two legs'
noise contributions, whole-dB loss rounding, supported Matrix waveforms and
requested margin all enter the fit decision. A geometric horizon, an
assumed universal receive threshold or the strongest observed FT4 caller
would each omit important terms. In particular, the
[recorded FT4 levels](ft4-received-levels.md) constrain combinations of
parameters and do not measure what this uplink will deliver.

The receiver is at zero ellipsoid height and uses the selected scalar
antenna gain and noise environment. With a fixed uplink, the current model
depends on receiver range and elevation, independent of bearing. If even
the subpoint fails, there is no ring. Otherwise 16 bisections between the
subpoint and the geometric horizon retain the last angle with at least 5°
elevation and a fitting waveform. The numerical interval is less than
0.16 km on the surface. Radio uncertainty and display resolution can be
much larger. Both views draw the stored angle without running the planner
per pixel. Simulation history retains the relevant settings and reconstructs
the geometry at the selected second.

## Why a slightly smaller circle works

This is a geometric bound for the stated reference receiver, derived here.
The [orbit implementation](../../../src/satellite/orbit.cpp) uses the
[WGS 84 ellipsoid, EPSG 7030](https://epsg.io/7030-ellipsoid), with
$a=6378.137$ km, $f=1/298.257223563$ and $b=a(1-f)$. For geodetic
coordinates the angle $\theta$ used by the renderer is the angle between
the two outward unit normals. Choose $R=6400$ km, slightly above
$a^2/b \simeq 6399.594$ km.

Let $x$ be the subpoint and $y$ the receiver on the ellipsoid. Write
$B=\operatorname{diag}(a^{-2},a^{-2},b^{-2})$, $d=x-y$ and
$n_x=Bx/\lVert Bx\rVert$. Since $x^TBx=y^TBy=1$,

$$
2d\cdot n_x=\frac{d^TBd}{\lVert Bx\rVert}
\ \ge\ \frac{b}{a^2}\lVert d\rVert^2
\ \ge\ \frac{\lVert d\rVert^2}{R}.
$$

Thus the whole ellipsoid fits in the ball centered at $x-Rn_x$ of
radius $R$. Exchanging $x$ and $y$ gives the corresponding ball at $y$.
Projecting those bounds onto the opposite normals gives
$d\cdot n_x\le R(1-\cos\theta)$ and
$d\cdot n_y\ge -R(1-\cos\theta)$. For satellite height $h$ the
receiver-to-satellite vector $v=d+h n_x$ therefore satisfies

$$
\lVert v\rVert^2\le h^2+2R(R+h)(1-\cos\theta),\qquad
v\cdot n_y\ge (R+h)\cos\theta-R.
$$

The right sides are the squared range and vertical component for the
chosen sphere. Where the latter is positive, its range is an upper bound
and its elevation a lower bound. This avoids stretching a mean-Earth
horizon to cover a latitude where the reference receiver would miss the
elevation floor. It does not bound unmodeled antenna patterns, terrain,
weather, interference, local noise or errors in the ephemeris.

## Checks and alternatives

[Link tests](../../../tests/test_satellite_link.cpp) compare the edge to
WGS 84 observer calculations on multiple bearings using propagated RS-44
geometry. [Rendering tests](../../../tests/test_satellite_map.cpp) cover
the seam, poles, missing radii and both map sizes.
[Panel tests](../../../tests/test_satellite_panel.cpp) exercise the
power setting and simulation history. These are software comparisons,
without a field measurement of a coverage perimeter.

The radial approximation would need reconsideration for measured beam
patterns, geographic noise maps, remote heights or terrain masks. A
bearing-dependent contour or sampled region could then represent gaps and
outlying areas. A complete-message map would additionally need a specified
payload, time budget, peer assumptions and a search over changing geometry.
The [pass scheduler](../../../src/gui/matrix/satellite_transfer.cpp)
already checks the train against a time window for the selected path.
