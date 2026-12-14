# Coherent nominations in white noise

The calculation covers the Acoustic and EME Console presets with the public
Amateur key. It estimates how often a **full 32-tone window** wins the
coherent search at the **central carrier, zero clock offset** and exceeds
the score cutoff of 20. The paired count then requires the same winner to
pass the receiver's [coherent opening check](../../../src/matrix/coherent_opening.hpp).

| Preset | Seed | Bins | Nominees/day before | 95% lower limit before | Nominees/day after |
| --- | ---: | ---: | ---: | ---: | ---: |
| Acoustic | 963251 | 32 | 4.35748 | 3.79407 | 0.02469 |
| EME | 780372 | 64 | 1.22627 | 1.10109 | 0.00784 |

These are expected **candidate counts** during uninterrupted blind search.
Overlapping onsets can nominate the same event. The receiver can select
another peak, suppress duplicate openings or enter tracking. Other coherent
windows, carrier and clock trials, energy decisions, colored noise and
interference can contribute additional events. These figures do not predict
the number of messages displayed to an operator.

## Reproduce

Use the [Linux Ninja development build](../../../docs/building.md) from the
repository root. The script takes the native libraries from the simulator's
link command. Python only invokes the build tools. The recorded run used
GCC and libstdc++ 14.2. Other standard libraries can generate different
normal deviates from the same `mt19937_64` seeds.

```sh
cmake --build build/dev --target matrix_simulation
mkdir -p /tmp/matrix-preset-tilt
python3 - <<'PY'
import shlex, subprocess
build = "build/dev"
commands = subprocess.check_output(["ninja", "-t", "commands", "matrix_simulation"], cwd=build, text=True)
link = shlex.split(commands.splitlines()[-1])
start = link.index("-o") + 2
libraries = link[start:link.index("&&", start)]
subprocess.run(["c++", "-std=c++20", "-O3", "-ffp-contract=off", "-fno-fast-math",
                "-I../../include", "-I../../src",
                "../../_appraisal/algorithms-matrixModem/coherent-openings/estimate.cpp",
                "-o", "/tmp/matrix-preset-tilt/estimate", *libraries], cwd=build, check=True)
PY
/tmp/matrix-preset-tilt/estimate
/tmp/matrix-preset-tilt/estimate --wanted
/tmp/matrix-preset-tilt/estimate --staggered
```

## Method

Each preset uses 108,000 independent draws stratified by the squared magnitude
of a single normalized, unclipped coherent component. Each draw selects one of
16 consecutive UTC opening schedules beginning at Unix second 1800000000 and
one of the 1,024 coded words uniformly. The link planner selects the geometry.
For EME the external RF translation is 5.8 GHz and the keyed nominal baseband
shift remains zero. Both calendars use the same key derivation for openings
and continuations. The 16 schedules stand in for the longer address sequence.

For independent unit-power circular Gaussian bins, the component along the
selected word's unit template is independent of its perpendicular residual.
Replace just that component using a uniform phase and an exponential power
conditioned on `[a,b)`. Recompute each row's FP32 median normalization and
run the native CPU scorer over all words and dyadic windows. A draw counts
only if the selected word wins on the full window. Weight each stratum's
hit fraction by `exp(-a) - exp(-b)` and sum. Multiplying by 1,024 sums over
the mutually exclusive winning words without assuming independent scores.

Use the mean UTC menu over one aligned key slot at the profile's acquisition
step. Including words, that gives 1,037,318,400,000 Acoustic and
259,459,200,000 EME trials per day. The gate's log charges of 31.13289632
and 30.88443522 include all searched carriers, clocks, windows and both
families. Multiplying the restricted trial counts by `exp(-charge)` gives
ideal unrounded white-noise upper bounds of 0.03127 and 0.01003 verified
nominees/day for this subset.

The lower limits invert the one-sided binomial Chernoff bound with a
Bonferroni correction over all 32 pre-check strata across both presets.
The point estimates may miss rare contributions in zero-hit strata. In
particular, the lowest contributing stratum after verification, `[28,30)`,
had 66 Acoustic and 36 EME hits in 10,000 draws each. The limits address
sampling uncertainty within this model only.

## Sensitivity check

`--wanted` adds a constant coherent component with the specified word
E/N₀ to the ordinary, unconditioned Gaussian projection. The paired
counts below are correct full-window winners out of 512 draws at each
level. They exclude energy fallback, competing clock and carrier trials,
propagation effects and tracking. They measure the cost of the extra
check near threshold under ideal alignment.

| Word E/N₀ | Acoustic before → after | EME before → after |
| --- | ---: | ---: |
| 16 dB | 471 → 413 | 485 → 430 |
| 18 dB | 512 → 512 | 512 → 512 |
| 20 dB | 512 → 512 | 512 → 512 |

Using the single reference median and the exponential order-statistic
survival product instead gave 405 and 426 at 16 dB and estimated 0.02450
and 0.00777 noise nominees/day. The receiver instead uses the sum with
the top eighth capped at a common order statistic. This retains more
noise information and needs only one log-ratio evaluation per cell.
The small paired differences do not demonstrate a general advantage in
colored noise or dense interference.

## Overlap check

`--wanted` repeats the same noise projections with a second, independently
keyed, perfectly aligned FSK word 20 dB stronger than the wanted word.
The interferer uses the same UTC opening, test roots filled with 0x5a and
0x93 and successive coded word indices 0 through 511. Each entry counts
correct full-window winners among 512 draws after white-noise verification
and then after the [conditional placement check](../../../_ref/algorithms-matrixModem/fsk-presence-calibration.md#conditional-check-under-strong-interference).

| Nominal word E/N₀ | Acoustic, 32 positions | EME focused, 64 positions |
| --- | ---: | ---: |
| 16 dB | 320 → 270 | 387 → 329 |
| 18 dB | 503 → 501 | 509 → 509 |
| 20 dB | 512 → 512 | 512 → 512 |

Without the interferer the additional decision was inactive throughout
the original wanted controls, preserving all the earlier counts. Under
overlap it applied to every surviving candidate. At 16 dB some genuine
near-threshold nominations were lost. These are central-bin results for
the two Console geometries above. The EME **False Admissions** suite
uses spread None and 32 positions, like the Acoustic column. No clock,
delay or frequency mismatch was injected. This development calculation
does not change the one-replay GUI suites.

## Asynchronous overlap

`--staggered` uses the same centered wanted signals and draws, beginning
the receive aperture either 256 or 320 samples into an unrelated 512-sample
tone. The interference consists of the suffix of that tone followed by the
prefix of the next, wrapping to the first tone at the end of the word.
The two finite Fourier sums preserve the phase at the start of each
fragment. Interference is 10, 13, 16 or 20 dB stronger than the wanted
signal. The two profiles, two offsets, four levels and three wanted
energies give 48 paired comparisons with 512 draws each.

The `previous` column applies placement verification only for recurrent
individual loud bins. The `retained` column adds the
[spectral concentration trigger](../../../_ref/algorithms-matrixModem/fsk-presence-calibration.md#asynchronous-tone-transitions).
All 48 counts agreed, as did all 12 clean and aligned controls in
`--wanted`. The new rule can only remove previous winners. Equal counts
therefore mean equal decisions on the measured candidates. This checks
the incremental cost to sensitivity, with no claim of equivalence for
other geometries or channels.

An earlier trial triggered on two bins exceeding 40% of the row power
in at least one quarter of rows. For a 32-position, 20 dB wanted word
with a 13 dB stronger interferer at 256 samples, it retained just 86
of the previous 443 winners. The retained rule kept all 443. Severe
overlap can still defeat the original receiver. At 64 positions, 18 dB
wanted and 20 dB stronger interference at 256 samples, the original
placement test rejected all 234 white-verified winners. The concentration
change leaves that limitation in place.
