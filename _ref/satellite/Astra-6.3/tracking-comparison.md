# A reproducible Gpredict cross-check

**Calculated 17 December 2026.** Do a TLE and its numeric representation give the same answer? Does the Gpredict code give the same tuning advice as a separate implementation? These are useful preflight questions for Data Pump. A good answer to either question still leaves actual forecast error, transponder stability, radio timing and reception to be measured.

We compiled the orbit, time, input and observation routines of [Gpredict 2.7](https://github.com/csete/gpredict/releases/tag/v2.7), then compared them with the compiled Vallado implementation in [sgp4 2.25](https://pypi.org/project/sgp4/2.25/). For RS-44 the largest absolute one-leg difference was **0.006124 Hz at the six sampled site-times**. In a deliberately different, almost equatorial synchronous test case the difference reached **6.989260 Hz at 10.48975 GHz** among three samples. Neither number estimates RF error or establishes a universal tolerance. The synchronous fixture is AMC-4. Its results cannot be assigned to QO-100.

## What was compared

* [Two-line input and numeric fields](tle-and-omm.md#one-record-all-the-way-through) use RS2 from [the archived AMSAT-BB post](https://mail.amsat.org/archives/pipermail/amsat-bb/2020-April/077237.html). The [explicit CSV record](calculations/rs44-mean-elements.csv) carries the same values with a full year and declared metadata. Using the reference library's TLE and numeric paths separately, compare identity, classification, designator, counters, orbital fields including derivatives, epoch and propagated states. The initialized epochs agreed to the printed nanosecond. At the three UTC instants the largest position difference was about $1.12\times10^{-7}$ m. The number describes numerical agreement inside one library with the same underlying input. The calculation does not exercise a future Data Pump importer or establish nanosecond clock accuracy.
* [Gpredict input](https://github.com/csete/gpredict/blob/22593781b5fc922aa7064c8665d40ef8b3f98ddb/src/sgpsdp/sgp_in.c) parses the original TLE and selects the branch. The [small driver](calculations/gpredict_point.c) starts a fresh state for each request, calls `SGP4` or `SDP4` with minutes since epoch, then `Convert_Sat_State` and `Calculate_Obs`. This follows the numerical portion of [predict_calc](https://github.com/csete/gpredict/blob/22593781b5fc922aa7064c8665d40ef8b3f98ddb/src/predict-tools.c#L55-L101). The [observation code](https://github.com/csete/gpredict/blob/22593781b5fc922aa7064c8665d40ef8b3f98ddb/src/sgpsdp/sgp_obs.c#L74-L142) returns angles in radians despite comments on the [structure fields](https://github.com/csete/gpredict/blob/22593781b5fc922aa7064c8665d40ef8b3f98ddb/src/sgpsdp/sgp4sdp4.h#L100-L108). The refraction addition is commented out. The driver converts the angles to degrees.
* The [reference geometry](calculations/historical_geometry.py) uses the accelerated WGS-72 SGP4 implementation, split Julian dates for propagation, an Earth-fixed WGS-84 geodetic station transformed with Greenwich mean sidereal time, UTC as an approximation for UT1 and no polar motion. Gpredict uses its own constants, Earth figure, sidereal routine and a single full Julian date here. The experiment compares **two complete numerical paths** including these differences. Both use zero height, east-positive longitude and common-time geometry. Neither includes light-time iteration, radiation through the payload, station error, ionosphere or conversion hardware.
* Compare $d_f=-f\dot\rho/c$, with $c=299792.458$ km/s, for both legs. This is the physical frequency shift on arrival for an uncorrected source. The ground **uplink tuning offset** has the opposite sign. The [Gpredict radio controller](https://github.com/csete/gpredict/blob/22593781b5fc922aa7064c8665d40ef8b3f98ddb/src/gtk-rig-ctrl.c#L294-L318) distinguishes those signs. The table uses the unrounded frequency shifts computed from the returned rates. It does not report what a controller sent over TCP.

## An identity check that geometry misses

In memory only, the script replaced both RS2 catalog fields with the [Space-Track Alpha-5 example](https://www.space-track.org/documentation#/tle-alpha5) `E8493`, then recomputed both check digits. **This is a synthetic parser fixture.** It supplies no information about the orbit of object 148493. The reference parser returned **148493**. The pinned Gpredict 2.7 core accepted the pair, completed the numerical calculation and returned catalog number **0**. Its [numeric conversion](https://github.com/csete/gpredict/blob/22593781b5fc922aa7064c8665d40ef8b3f98ddb/src/sgpsdp/sgp_in.c#L153-L160) explains why a leading letter matters. This is an observed incompatibility in that code path. The experiment bypassed the GUI and database updater. It cannot predict how every release presents or rejects the record.

A future importer needs an independent identity check **before** associating a prediction with a transmitter, even when the state is numerically plausible. The [development snapshot](gpredict-reference.md#element-updates-and-provenance) changed the conversion. Verify that exact build separately. Decimal GP fields remain necessary for IDs above 339999.

## LEO with an inverting linear transponder

Use [RS-44's illustrative band centers](historical-replay.md#what-a-remote-recipient-would-hear) and the same two illustrative sites, A at 40° N 90° W and B at 40° N 78° W. The A rows use 145.965 MHz, the B rows 435.640 MHz. Azimuth is clockwise from north. The time series spans four minutes either side of the central sample on 1 May 2020 UTC. The last column is Gpredict minus reference.

| UTC | Site | Reference az / el (°) | Range (km) | Rate (km/s) | Reference shift (Hz) | Gpredict shift (Hz) | Difference (Hz) |
|---|---|---:|---:|---:|---:|---:|---:|
| 16:32:13 | A | 139.658 / 22.656 | 2374.232 | −4.312341 | +2099.622 | +2099.621 | −0.001275 |
| 16:32:13 | B | 179.959 / 30.226 | 2043.752 | −5.126263 | +7449.170 | +7449.164 | −0.005654 |
| 16:36:13 | A | 88.235 / 39.831 | 1789.904 | +0.072052 | −35.081 | −35.081 | +0.000554 |
| 16:36:13 | B | 112.044 / 82.749 | 1279.372 | −0.066160 | +96.140 | +96.142 | +0.001785 |
| 16:40:13 | A | 36.487 / 24.478 | 2396.489 | +4.334603 | −2110.461 | −2110.459 | +0.001491 |
| 16:40:13 | B | 11.270 / 33.840 | 2018.002 | +5.036416 | −7318.611 | −7318.605 | +0.006124 |

To locate a mismatch, first compare the 16:36:13 reference satellite position in TEME km, $(4976.812873,3179.553265,4847.346490)$, and velocity in km/s, $(-4.397102881,-1.359455759,5.614526632)$. A failure there precedes observer conversion. If those agree, compare station position and velocity, line of sight, range rate and signed shifts in turn. A position-only match cannot test a missing Earth-rotation velocity term.

**Carry that instant into the radio plan.** With first-order compensation A would have to radiate at $145965000+35.081$ Hz to center its signal in the satellite receiver. B then expects $435640000+96.140$ Hz on arrival, assuming perfect translation. With 1,550 Hz audio, LSB at A and USB at B, the ideal suppressed-carrier dials would be 145,966,585.081 and 435,638,546.140 Hz. These are mathematical checks, well beyond the implied precision of a real dial. Without A's compensation B would instead see an offset of $96.140-(-35.081)=131.221$ Hz because of inversion. Test both cases to catch a duplicated uplink correction. The [sample and control design](satellite-integration.md) keeps these moving numbers separate from the Matrix identity.

## A deep-space control

The [Vallado verification family](https://celestrak.org/publications/AIAA/2006-6753/) includes catalog 25954, AMC-4 with 0.0004° inclination. The script selects the first 69 columns of each of its two lines in `SGP4-VER.TLE` distributed with sgp4 2.25. Its epoch is 2004 day 039.68057285. Before comparing programs, it checks the reference implementation at all 26 supplied `tcppver.out` rows for this object, including both epoch rows. All vector norms of differences were below $10^{-6}$ km in position and $10^{-8}$ km/s in velocity. This is a consistency check against the same algorithm family. The tolerances are for the printed test vectors, with no implied navigation accuracy.

Use site A and an **illustrative** 10,489,750,000 Hz to make small differences in range rate visible. It is just a scale factor here. The times use 16:20:00 UTC as the center, approximately 1.49 seconds before the exact epoch. The three rows therefore differ slightly from the exact epoch-relative verification times.

| UTC in 2004 | Position separation (km) | Reference rate (m/s) | Gpredict rate (m/s) | Reference shift (Hz) | Gpredict shift (Hz) |
|---|---:|---:|---:|---:|---:|
| Feb 8 04:20:00 | 4.085 | −0.075275 | −0.070991 | +2.634 | +2.484 |
| Feb 8 16:20:00 | 4.042 | +0.077671 | +0.073915 | −2.718 | −2.586 |
| Feb 9 04:20:00 | 2.499 | −0.083925 | −0.283675 | +2.937 | +9.926 |

The smallest position separation happens to have the largest Doppler discrepancy. A single scalar position tolerance would hide this distinction. The difference is already present at the satellite position stage. Observer conventions alone cannot explain all the disagreement. These three samples do not isolate a specific algorithmic cause or resolve which estimate is closer to the spacecraft. [Vallado et al., 2006](https://celestrak.org/publications/aiaa/2006-6753/AIAA-2006-6753-Rev2.pdf) discuss low-inclination and deep-space implementation differences. If choosing a library, compare full state vectors at matched minutes since epoch, then pass each state through the same observer calculation. Exercise repeated, backward and out-of-order requests as well as cold starts. Check actual Es'hail-2 observations and receiver/converter stability separately before generalizing to its payload.

## Reproduce offline

The [comparison script](calculations/tracking_comparison.py), [C driver](calculations/gpredict_point.c), [CSV](calculations/rs44-mean-elements.csv) and [numerical output](calculations/tracking_comparison.txt) are theoretical research material. No third-party source, compiled program or orbit cache is required in this repository. The commands below assume an already available local copy of the [unmodified sgpsdp directory at revision 22593781](https://github.com/csete/gpredict/tree/22593781b5fc922aa7064c8665d40ef8b3f98ddb/src/sgpsdp), a C compiler, GLib 2 development files, pkg-config, and an isolated interpreter with the compiled sgp4 2.25 wheel including its verification files. Run from [calculations](calculations/) on a Unix-like host. Set `GP` to that external sgpsdp directory and `OUT` to an existing temporary build directory. Use the specified local probe only. The script executes the binary it is given.

```sh
cc -O2 -std=c11 -I"$GP" $(pkg-config --cflags glib-2.0) \
  gpredict_point.c "$GP/sgp4sdp4.c" "$GP/sgp_in.c" "$GP/sgp_math.c" \
  "$GP/sgp_obs.c" "$GP/sgp_time.c" "$GP/solar.c" \
  $(pkg-config --libs glib-2.0) -lm -o "$OUT/gpredict_point"
python3 -B tracking_comparison.py "$OUT/gpredict_point"
```

The executed build used GCC 14.2.0 on Linux x86-64, GLib 2.84.4 headers and runtime, and Python 3.13.5. Explicit include paths and the runtime soname substituted for pkg-config on that host. Rounding of the last printed places can vary. The script needs assertions enabled. It checks the two encodings, vector file, matching IDs for the real records, near/deep branches and finite outputs. The synthetic identity result is printed separately. Compare both sets of numerical rows with the retained output. Differences between the two programs are observations here, so the script does not assert that their Doppler results are identical.

These calculations do not run the Gpredict desktop, its updater, a running controller, device I/O, a full modem or a field trial. The [Hamlib transcript](station-control.md#local-dummy-checks) exercises a separate interface. The [forecast study](orbit-forecasts.md#an-as-issued-validation-protocol) describes the evidence needed to progress from numerical consistency to predictions of actual reception.
