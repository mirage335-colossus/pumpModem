# Source-derived oscillator slew geometry check

This small Python standard-library program checks unit conversions and illustrates how Matrix's current declarations map to frequency rate and finite-aperture search geometry. Run it from the repository root with:

```sh
python3 -B _appraisal/oscillator/Sol-6.2/geometry_check.py
```

The output is arithmetic derived from the current source declarations. It is not a measurement of the named hardware, a probability model, or a receiver performance result. The rates are selected engineering allowances, and the result does not qualify them as representative physical bounds.

## Inputs and equations

`src/matrix/link_plan.cpp` defines three pairs of percent-of-offset and interval values for each reference. `src/tuning_presets.cpp` supplies the declared pairwise offset magnitudes. The script calculates

```text
pairwise ppm/s = pairwise offset ppm × (percent / 100) / interval seconds
frequency rate Hz/s = ppm/s × frequency Hz × 10⁻⁶
```

The RF conversion uses a 30 MHz translation. The 1550 Hz audio example is an explicitly selected illustrative tone, not a profile-independent receiver limit. The production planner uses the actual receive profile's largest audio frequency, and adds the magnitudes of RF and baseband motion for coverage. Its simulator preserves a shared reference's correlated trajectory. Equal numerical magnitude in the example follows from equal pairwise ppm/s and positive translation magnitudes. If signs or translations differ, the realized common-reference sum can differ even though a conservative coverage bound adds magnitudes.

The offset example distinguishes one reference's ±200 ppm from the possible 400 ppm difference of two independent references. Neither states how fast frequency changes. Likewise, the 48 ksample/s conversion shows that a 200 ppm sample-rate offset accumulates 9.6 samples per second of timing error, while saying nothing about the rate of change of that offset.

## Slew and aperture geometry

`src/matrix/carrier_trajectory.hpp` bounds the distance from a rate-limited curve to the chord joining its two aperture endpoints by

```text
departure(u) ≤ 2 S T u (1 − u),  0 ≤ u ≤ 1
```

The maximum is `S*T/2` at the midpoint. Thus two equal endpoint frequencies do not establish a stationary interior. The triangular disturbances in the script have equal zero-valued endpoints, yet attain a 1 Hz peak over 5, 30, or 300 seconds. Their required maximum rates are 0.4, 0.0667, and 0.00667 Hz/s respectively. Endpoint-only or long-window average measurements can hide such excursions unless their cadence and filtering resolve them.

This chord bound belongs to Matrix's guarded rate-bounded aperture search. Other paths in the modem include constant-frequency banks and the historical daily harmonic experiment. These are distinct trajectory assumptions. The script does not claim its rate-only demonstration covers all of them or any physical disturbance distribution.

## Current output and limits

The free-running crystal Auto example is 4 ppm per 300 seconds, or 0.0133333 ppm/s. At 30 MHz this is 0.4 Hz/s. The same declaration contributes 0.0000206667 Hz/s at 1550 Hz. The program prints all 18 reference/environment combinations so that the current source table can be checked directly.

The conversion follows production source as inspected on the current checkout. In particular, locked GPSDO rows assume operation inside the declared locked-reference offset envelope. Startup, holdover, steering and reacquisition can have different behavior. A real slew default requires traces tied to a defined observation interval, reference uncertainty, hardware revision, device state and environment. This calculation supplies none of those measurements.
