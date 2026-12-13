# Matrix slew geometry calculation

This is a small native calculation of how a fixed Matrix wide-offset receiver
profile's admitted endpoint-and-section trajectory bank changes with its
declared combined carrier slew. It calls the current production geometry in
`src/matrix/carrier_trajectory.hpp`. It does not modify production code, infer
real equipment rates, measure receiver sensitivity, or time performance.

## Frozen question and inputs

For one deliberately fixed set of geometry, how does the native bank size and
admission decision change as the scalar rate allowance grows? This exposes a
receiver cost of a candidate slew independently of the separate question of
which values real oscillator pairs exhibit.

The C++ program fixes a single-copy, UTC, 8 kHz `mid_15_31` wide-offset
profile, with 96, 192 or 416 cells per tone. It fixes a 1,200 Hz carrier search
radius, a 1,200 Hz maximum carrier wander, and a 100 ppm clock-tolerance input.
The combined carrier slew is varied through 0, 0.03, 0.08, 0.18, 0.4, 0.8,
1.6 and 4 Hz/s. This is a one-profile diagnostic slice. The scalar `S` stands
in for already combined contributions. It does not apply the separate RF and
baseband preset conversion of `link_plan.cpp`.

Cell duration is 512/8000 = 0.064 s. One word is 32 tone apertures, so the
three word durations are 196.608, 393.216 and 851.968 seconds. The production
trajectory code uses a 7.8125 Hz FFT-bin interval (8000/1024). Its reported
residual allowance includes discretization and within-section motion and is
compared against the source-defined response extent of eight **tone spacings** (8 × 15.625 = 125 Hz, or 16 projection bins). The wider the
rate and/or the word, the more hypotheses and section rows are needed until
that response extent rejects the geometry.

## Native result

| Cells per tone | Duration | Highest admitted tested S | Paths / center trials / rows at highest admitted S |
|---:|---:|---:|---:|
| 96 | 196.608 s | 0.8 Hz/s | 43 / 12,825 / 64 |
| 192 | 393.216 s | 0.4 Hz/s | 43 / 12,825 / 64 |
| 416 | 851.968 s | 0.18 Hz/s | 41 / 12,249 / 64 |

These are grid samples, not exact thresholds. At zero rate, every profile has
one stationary path, 309 center trials, and 32 rows. At 0.18 Hz/s, the 96,
192 and 416-cell cases require 11, 21 and 41 paths, respectively. The 416-cell
word rejects the next tested value, 0.4 Hz/s. The 96-cell word admits 0.8 Hz/s
and rejects 1.6 Hz/s. Complete values for all tested rates are retained in
[`geometry.txt`](geometry.txt).

For the 96-cell case at 0.18 Hz/s, the analytic work estimate and materialized
production bank both give 11 paths, 3,369 center trials and 32 rows.
The calculation asserts this correspondence for every admitted row. A program assertion also
checks one stationary path, a growing rate-only slope bank at 0.18 Hz/s, and
rejection at 4 Hz/s. The table demonstrates that a wide declared rate can
become geometrically inadmissible, with the limit depending on word length.
It does not identify the right physical rate, a recommended default, an
expected occurrence frequency, or a qualified link budget.

## Reproduction

Compile and run from the repository root.

```sh
c++ -std=c++20 -O2 -Iinclude -Isrc -Isrc/matrix \
  _appraisal/oscillator/Astra-6.3/geometry.cpp \
  -o _appraisal/oscillator/Astra-6.3/.geometry
_appraisal/oscillator/Astra-6.3/.geometry \
  > _appraisal/oscillator/Astra-6.3/geometry.txt
rm _appraisal/oscillator/Astra-6.3/.geometry
```

The assertions passed with GCC 14.2.0 including a build with warnings treated as errors. The build used the
actual in-tree headers and inline geometry implementation. No full application
build, receiver scoring test, qualification replay, timing benchmark, physical
oscillator measurement or unbounded rate search was run. The binary is removed
after reproduction.

## Interpretation and limits

Matrix's public Auto setting is sourced from its percentage-of-offset
assumptions in `src/matrix/link_plan.cpp`. Those class-specific assumptions
are not derived by this one-profile calculation. Geometry alone cannot establish
sensitivity or successful reception. Search counts omit the effects of
signal, noise, fading, propagation, timing, false trials, and complete service.

The current receiver assumes a continuous Lipschitz rate envelope during the
aperture. Steps, retunes, phase resets, clock discontinuities, and unbounded
events require separate handling. Sparse frequency samples or a temperature
trace cannot establish a continuous rate ceiling without assumptions about
unobserved motion. A practical comparison should retain the current uniform
bound as a baseline and compare any state- or event-conditioned method on
held-out end-to-end cases. Narrow acquisition followed by widening also needs
evidence that it can recover before useful history is lost.

This calculation intentionally freezes the receiver geometry so that it can
be compared against future candidate rates. Other waveform, offset, clock,
channel, profile and backend settings can produce different admission and work.
The counts are exact outputs of the native planner for these inputs, not wall
time or a device-independent cost model.
