# Predicted global Matrix FSK range

## Current map model, 21 December 2026

The [message reception area](reception-area.md) is an independent
operator selection. Only the scheduler and pass diagnostics use its
downlink bound. The reference calculation below stays the same.

The [map owner](../../../src/gui/matrix/satellite_panel.cpp) uses orbital
position and altitude at the displayed time, independent of the operator's
current view of the satellite. This fixes a limitation of the first
implementation, which suppressed otherwise useful rings between local
passes. A disabled LEO mode in the selected range retains a
faint outline. [QO-100](qo100-matrix.md) is an attended GEO target and
needs explicit selection before its outline is shown. The separate
[frequency range](qo100-matrix.md#station-frequency-ranges) and equipment
checks apply to either orbit. With automatic USB control both dials must fit
the CI-V command. A [declared output below the nominal first step](ic7100-power.md#station-output-at-the-minimum-setting)
uses the declared watts at 1% throughout the footprint. For ordinary
power selections the illumination limit applies at each reference distance.
A forecast cannot verify that the physical radio accepts the dials or
delivers the estimated watts. Receive-only targets have no Matrix relay budget.

The reference link has two comparable ground stations at the same angular
distance from the subpoint. Each has zero ellipsoid height and the selected
antenna gain. The receiving station uses the selected noise environment.
The transmitter uses the configured power and courtesy policy. Both legs
move outward together. This models a pair of stations near opposite edges
without giving either a favorable overhead path. Under the scalar antenna
model their relative bearing does not enter the budget. The estimate is
conditional on appropriate equipment for the bands, including the external
microwave chain on QO-100. The map uses the applied converter settings.
Held power, Doppler throughout the train and remaining pass duration
belong to actual pass planning.

For each angle $\theta$, use the sphere derived below with $R=6400$ km
and orbital height $h$. Both legs have horizontal component
$(R+h)\sin\theta$ and vertical component $(R+h)\cos\theta-R$. The search
starts at the maximum angle for elevation $e=5^\circ$,

$$
\theta_{\max}=\arccos\!\left(\frac{R\cos e}{R+h}\right)-e.
$$

[Matrix link planning](../../../src/gui/matrix/satellite_link.cpp) tests
both legs, including the transponder, reserve and discrete waveform
choices. Auto power uses the allowed level at the reference distance.
Within a single radio power step, both legs worsen with increasing angle.
At the next step, however, the allowable drive can increase. An unusable
subpoint cannot rule out usable coverage farther out. The bounded search
works inward by power step, separating transitions with 32 bisections and
refining the outermost passing edge within one step with 16 bisections.
For a [configured QO-100 chain](qo100-matrix.md), use the exciter's IF
power steps and separate TX and RX gains. Earlier calculations without
that chain held the drive at the shortest reference distance throughout
the ring because the radio has no native microwave power steps.

Auto courtesy applies the voice-equivalent reduction for a vulnerable
target itself. The reference pair has no chosen geographic location at
which to evaluate overlap with other vulnerable receivers. Actual
transmission planning still checks all relevant overlaps, including
disabled targets. Live and simulated footprints assume nominal operating
health with the selected relay model. Instantaneous spin fades, loading
and supply fluctuations still affect the simulation and transfer checks.
A dashed outline indicates a simulated outage. The list reports the
ground radius using the same angle as the latest map, rounded to the
nearest kilometre, with a separate indication below one kilometre.

The outer edge describes a range estimate. It does not assert a filled
disk of guaranteed service. Automatic power can leave gaps inside it.
The enclosing sphere bounds geometry, but small differences between a
reference range and an actual WGS 84 range can change the allowable power
step. The local pass planner retains the real stations, corrections,
frequency checks, power limits, courtesy and full message timing.

### Reference examples

A native check used each [bundled orbit](../../../src/satellite/elements.cpp)
at its own element epoch, selected 40 W with automatic radio power,
0 dBi gain on each leg, typical noise, 13 dB reserve, Auto courtesy and
nominal operating health. It used the default offset of each mode.
Multiplying the returned angle in radians by 6,371 km gives an approximate
ground radius. These examples use different times and are conditional
software estimates, independent of the user's location.

| Mode | Altitude (km) | Estimated outer radius (km) |
|---|---:|---:|
| RS-44 | 1,278.6 | 2,778 |
| JO-97 | 447.9 | 910 |
| QO-100 NB, earlier 0 dBi / full RF error | 35,790.9 | No fit |
| QO-100 NB, selected with 2 m IFs (12 dB TX net, 35 dBi RX, ±100 Hz, 0.5 Hz/s) | 35,790.9 | 8,485 |
| AO-7 A | 1,443.4 | 3,405 |
| AO-7 B | 1,443.4 | 2,671 |
| AO-73 | 525.7 | 370 |
| FO-29 | 831.2 | 1,551 |
| TO-108 | 620.2 | 387 |

Both AO-7 rows show potential range when that mode operates. They need
not operate together. Neither an outline nor a predicted FSK fit establishes
that a mode is enabled, permitted or active long enough for a transfer.
In the earlier QO-100 case the planner reported that its wide carrier search could
not cover the declared motion within its rolling work budget, even at the
subpoint. A high gain setting alone did not remove that limitation in this
check. This describes the software configuration and does not establish
a limit on the physical transponder or other receiving systems. The
additional row uses an explicitly modeled converted and stabilized
station. It makes no claim about a particular LNB or live radio.

### Missing RS-44 and TO-108 rings

The first global display used the instantaneous simulated hardware state
when a relay was on, then returned to nominal health during an outage.
A deep fade could therefore remove a ring which a total outage restored.
To reproduce the effect, evaluate the two bundled orbits with the settings
above at Unix times 1797850000 + 31 × i seconds, for i from 0 through 239.
Compare the earlier rule with nominal health at the same altitude.

| Mode | Nominal radius (km) | No ring under previous rule, Variable | No ring under previous rule, Stressed | No ring at nominal health |
|---|---:|---:|---:|---:|
| RS-44 | 2,738–2,866 | 0 | 20 | 0 |
| TO-108 | 362–413 | 0 | 52 | 0 |

These are counts from a short deterministic software replay. Adjacent
samples are correlated. They do not measure availability on the air.
The Stressed run included 188 TO-108 samples with the relay off. Those
samples already had dashed rings. The other 52 had no instantaneous fit.

There was also a rendering problem independent of simulated health.
At the equator a radius of 3.5° spans about 4.4 pixels from the centre
on a 545 × 249 inline map with a 225-pixel-high viewport. An opaque
marker background of radius 8 pixels could cover the entire outline.
The [renderer](../../../src/gui/matrix/satellite_map.cpp) now paints
the outline over those backgrounds and scales the evidence symbol inside
small rings. It keeps the angular radius and click target unchanged.
The numeric value remains useful for subpixel ranges and crowded markers.

## Earlier local-uplink calculation

The initial implementation below is retained as a comparison for a
station-specific reach estimate. It was superseded for map display because
it lacked global coverage between local passes.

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

[Link tests](../../../tests/test_satellite_link.cpp) compare the symmetric
edge with WGS 84 observer calculations on multiple bearings using propagated
RS-44 geometry and a fixed drive. Separate angular sweeps check automatic
power steps, including a failing center with a usable outer interval. [Rendering tests](../../../tests/test_satellite_map.cpp) cover
the seam, poles, missing radii and both map sizes.
[Panel tests](../../../tests/test_satellite_panel.cpp) exercise the
power setting, simulation history and the same footprints viewed from
opposite sides of Earth. These are software comparisons,
without a field measurement of a coverage perimeter.

The radial approximation would need reconsideration for measured beam
patterns, geographic noise maps, remote heights or terrain masks. A
bearing-dependent contour or sampled region could then represent gaps and
outlying areas. A complete-message map would additionally need a specified
payload, time budget, peer assumptions and a search over changing geometry.
The [pass scheduler](../../../src/gui/matrix/satellite_transfer.cpp)
already checks the train against a time window for the selected path.
