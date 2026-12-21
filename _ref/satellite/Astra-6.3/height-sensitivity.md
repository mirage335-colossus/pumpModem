# How station height changes satellite tuning

**A default terrain estimate is useful. Leave the antenna elevation editable.** At the public Cedar Park preset, changing the assumed station height by 250 m moved the JO-97 downlink prediction by as much as 0.78 Hz and the uplink setting by 2.33 Hz during the modeled week. A 3 km difference gave 9.41 and 28.08 Hz. A coarse default can remove much of the error of assuming zero height at a mountain station. A ridge, valley, high-rise or tower can still require a local correction.

These are theoretical changes in the [native orbit calculation](../../../src/satellite/orbit.cpp) with only height varied. They do not measure the altitude of a specific antenna, actual spacecraft availability, orbit accuracy or the probability of decoding a signal.

## Which height to enter

The [orbit interface](../../../include/datapump/satellite/orbit.hpp) uses geodetic latitude, east-positive longitude and height **above the WGS‑84 ellipsoid**. The terrain estimate and most topographic maps give a height above approximately mean sea level (MSL). Use the antenna's height above MSL, including the mast above local ground. Convert only once. With orthometric height $H$, geoid undulation $N$ and ellipsoid height $h$,

$$ h = H + N. $$

[NOAA National Geodetic Survey](https://www.ngs.noaa.gov/PUBS_LIB/gislis96.html) explains the sign and datum dependence. [NOAA's ETOPO 2022 guide, pp. 2–3](https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/docs/1.2%20ETOPO%202022%20User%20Guide.pdf#page=2) specifies EGM2008 as its vertical reference. A coarse [geoid lookup](../../../include/datapump/satellite/geoid.hpp) is approximate. If the geoid model differs from the terrain reference, their difference contributes to the height error along with grid interpolation, terrain approximation, tides and any unmodeled antenna height. A GNSS receiver can report either reference. Verify which one before entering its number. Over the sea the **surface** default is 0 m MSL, while the antenna may be above deck and the corresponding ellipsoid height can have either sign.

A one-mile horizontal cell width conveys no particular vertical accuracy. Nearly level ground can span many miles with little change. A single cell in steep terrain may contain hundreds of metres of relief. A compact estimate plus an explicit override is a plausible compromise. Neither an exact antenna elevation nor a single terrain value predicts blockage by mountains, buildings or vegetation. That would need an azimuth-dependent horizon or path profile and separate treatment of diffraction and refraction.

## Why the largest frequency and rate changes occur at different times

Use the [one-leg frequency conventions](signal-model.md) and a stationary site in an Earth-fixed frame. Let $r$ be the spacecraft position relative to the station, $R=|r|$, $n=r/R$, $v$ the Earth-fixed spacecraft velocity and $u$ the local geodetic up unit vector. For a height change $d$ at fixed geodetic latitude and longitude, replace $r$ by $r-du$. Positive range rate indicates recession. With consistent distance units,

$$
\dot R=n\cdot v,\qquad
\frac{\partial\dot R}{\partial h}
=-\frac{v\cdot u-(n\cdot v)(n\cdot u)}{R}.
$$

This follows by differentiating the normalized line of sight. [Guo et al., *Satellite Navigation* 4, 9 (2023), equations 1–3](https://doi.org/10.1186/s43020-023-00098-2) give the underlying relative-velocity projection and account for other measurement errors. Their navigation constellation and precision claims do not characterize amateur relays. The calculation below isolates the geometric term of the application's common-time model. It uses the same SGP4 orbit for both heights, including Earth rotation in the Earth-fixed velocity. See [Vallado et al., AIAA 2006-6753](https://celestrak.org/publications/AIAA/2006-6753/) for the propagator lineage.

At exact zenith, $n=u$ and changing the station height leaves the instantaneous direction unchanged. The frequency difference then vanishes. The direction **rate** can differ substantially. At that instant the change in range acceleration is $|v_\perp|^2[1/(R-d)-1/R]$, where $v_\perp$ is transverse velocity. At 500 km range, 7.8 km/s transverse velocity and 435.64 MHz, a 1 km height change gives about 0.35 Hz/s of additional slope in magnitude. Near the geometric horizon the range is usually much larger. Intermediate pass segments can give larger absolute frequency errors than either extreme.

For $|d|<R$, the sight direction lies within an angle $\arcsin(|d|/R)$ of the original. Thus a conservative one-way downlink bound is

$$
|\Delta f_D|\le \frac{D}{c}|v|\,2\sin\!\left(\tfrac12\arcsin(|d|/R)\right).
$$

The [regional displacement derivation](regional-simulation.md#what-the-radius-can-cover) gives the same construction. At 8 km/s, 500 km and 435.64 MHz this upper bound is 2.33 Hz for 100 m in any direction. The existing 5-mile **horizontal** region gives about 187 Hz with the same assumptions. The latter is a conservative geometric allowance, independent of the measured tuning quality. The [regional model](../../../include/datapump/satellite/region.hpp) assumes common ellipsoid height throughout the disk. Correcting the center does not include a ridge elsewhere in that area. If a separate height uncertainty $b$ in km is known, one conservative extension is to use $1.002\,a+b$ for the displacement in the sight-angle bound, where $a$ is the horizontal surface radius in km. Keep the normal-rotation term tied to the horizontal arc. This proposed addition can overestimate the effect. The small-angle limit and all numerical examples assume a stationary antenna.

## Seven-day comparison

The [program](calculations/height-sensitivity.cpp) evaluates the [fixed TLE snapshot](calculations/height-sensitivity.tle) at the [catalog](compiled-catalog.md) centers for 21–27 December 2026 UTC. These are the seven AMSAT orbital records with epoch day 354 of 2026 that were compiled into Data Pump during this experiment. A second run using the built-in records gave byte-identical [results](calculations/height-sensitivity.csv). The dated input preserves the experiment across future updates. Later days can have larger orbit errors in reality.

- All LEO modes use the [Cedar Park TX city preset](../../../include/datapump/satellite/places.hpp), 30.512900° N, 97.818700° W, every second. QO-100 uses the London preset, 51.507° N, 0.128° W, every minute, because Cedar Park is outside its useful footprint.
- The reference is zero **ellipsoid** height. The comparison adds 30, 100, 250, 1,000 or 3,000 m at identical coordinates and UTC. These are perturbations, independent of any terrain lookup. Samples use the reference elevation at or above 0°, even if the raised geometry would just cross below the cutoff.
- Write $q=1-\dot R/c$ with $c=299792.458$ km/s. The ideal receive setting changes by $D(q_1-q_0)$ and the transmit setting by $U(1/q_1-1/q_0)$, where $D$ and $U$ are nominal downlink and uplink RF. Fixed audio offsets and fixed converter offsets cancel. Evaluate differences before the final whole-hertz rounding. The slope is the change in the error from half a second before to half a second after each sample, divided by 1 s. The program checks the range-rate envelope above for every comparison, including the slope endpoints.
- Each reported maximum is independent. Maxima need not be simultaneous. The model sweeps all geometrically visible samples without assuming the payload is on, that an emission is permissible, or that the site's receiver has the necessary converters. These are separate one-station tuning errors. To predict a relayed signal, apply the two stations' signed errors and transponder inversion as in the [two-leg derivation](signal-model.md#keep-the-three-events-separate).

**Maximum absolute setting and slope changes for a 1,000 m height difference**

| Mode | Peak elevation | RX Hz | TX Hz | RX Hz/s | TX Hz/s |
|---|---:|---:|---:|---:|---:|
| RS-44 | 84.67° | 3.869 | 1.296 | 0.0531 | 0.0178 |
| JO-97 | 74.07° | 3.133 | 9.345 | 0.1263 | 0.3768 |
| QO-100 | 26.31° | 0.00220 | 0.00050 | <0.000001 | <0.000001 |
| AO-7 A | 79.75° | 0.216 | 1.071 | 0.0024 | 0.0119 |
| AO-7 B | 79.75° | 1.071 | 3.172 | 0.0119 | 0.0353 |
| AO-73 | 80.46° | 2.735 | 8.153 | 0.0917 | 0.2733 |
| FO-29 | 81.69° | 4.858 | 1.627 | 0.0809 | 0.0271 |
| TO-108 | 89.66° | 2.474 | 7.379 | 0.0739 | 0.2203 |

For TO-108 the 1 km height change gave maximum TX errors of 1.96 Hz below 5°, 7.38 Hz from 5° to below 75°, and 4.33 Hz at 75° or higher. The corresponding maxima in slope were 0.0067, 0.1972 and 0.2203 Hz/s. QO-100's small effect follows from low Earth-fixed speed and long range despite its microwave frequencies. An oscillator or converter can easily dominate that term.

**JO-97 height sweep across the same 15,215 visible samples**

| Difference | RX Hz | TX Hz | RX Hz/s | TX Hz/s |
|---:|---:|---:|---:|---:|
| 30 m | 0.094 | 0.280 | 0.0038 | 0.0113 |
| 100 m | 0.313 | 0.934 | 0.0126 | 0.0376 |
| 250 m | 0.783 | 2.335 | 0.0315 | 0.0941 |
| 1,000 m | 3.133 | 9.345 | 0.1263 | 0.3768 |
| 3,000 m | 9.414 | 28.084 | 0.3805 | 1.1350 |

These values matter for narrow residual searches and precision fits. A static frequency error smaller than a tone spacing can still hurt long coherent integrations. An acquisition search or tracking loop may remove much of it. The comparison does not impose a minimum FSK spacing or establish that a particular decoder will fail. The [spacing study](spacing-grids-and-corrections.md) discusses other constraints. A single-pass slope discrepancy could also come from the sender or the oscillator. Keep the assumed station geometry with any fitted orbital correction.

## Reproduction

From the repository root, with the native release library already built in `build/dev`, run

```sh
dir=_ref/satellite/Astra-6.3/calculations
g++ -std=c++20 -O2 -Wall -Wextra -Werror -Iinclude \
  "$dir/height-sensitivity.cpp" build/dev/libdatapump_satellite.a \
  -o /tmp/dp-height-effects
/tmp/dp-height-effects "$dir/height-sensitivity.tle" > /tmp/dp-height-check.csv
diff -u "$dir/height-sensitivity.csv" /tmp/dp-height-check.csv
```

Omit the final TLE argument to compare against the then-current compiled records. The fixed input SHA-256 is `e6b3ce5294bfb408bed979b85bbc26363366a90527916ae10a91a6a7dddff4ad`. The CSV retains extra decimal places for small GEO differences and numerical comparisons. Floating-point library versions and future geometry revisions can affect the last digits. Empty elevation bins are omitted. The dates, mode frequencies and public preset coordinates above identify the scope of this result.
