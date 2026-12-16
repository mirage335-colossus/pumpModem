# How long does the HF preset need to stay on one tone?

**Theoretical comparison at `1f439872`.** The planner estimates almost the
same margin for 160 tones of 20.48 s as for 32 tones of 102.4 s. The two
schedules send the same ten bits over 3,276.8 s. This tests whether the
transmitter can change frequency more often while keeping word energy fixed.
At that revision only the 32-tone reference was admitted.

**Implementation update after `29126c19`.** The [rolling planner](../../../docs/matrix-modem.md#shorter-rolling-visits)
now selects 320 tones at 3 dB reserve. At 3.5, 3.9 and 4 dB it selects
160, 64 and 32 tones respectively, retaining the same word energy and UTC
clock. The original table below records the pre-change estimator and
independent prefix calculation. The current reproduction starts before
schedule subdivision and its `observer_s` column now agrees with
`prefix_s`, including 73.08734 s for the 64-tone case. The 800- and
1,600-tone rows remain extrapolations.

## Reference and controls

The [Console HF preset](../../../src/gui/matrix/controller.cpp) with FHSS off
uses 2 mW at 30 MHz, 140 dB loss, −146 dBm/Hz noise, 3 dB requested reserve,
a crystal baseband, IC-7100 RF oscillator and HF Worst. The nominal C/N₀
is 9.0103 dB-Hz. The model has two diffuse paths separated by 7 ms and a
30 Hz full two-standard-deviation Doppler width.
See [channel assumptions](../../../docs/channel-models.md) and
[ITU-R F.1487, Annex 3](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf).

[LongPower](../../../src/matrix/long_power.hpp) adds normalized power from
64 ms FFT cells. A 102.4 s hold combines 1,600 cells. No single phase
reference spans the hold. A faster design could retain these cells and
change the keyed frequency after fewer cells. True coherent addition would
also require a reliable phase estimate across those changes.

The [calculation](hf-tone-duration.cpp) keeps 51,200 cells, 6.5536 J of
transmitted DATA energy, 32 frequency positions, 62.5 Hz spacing, a 2.048 s
timing grid and the original clock and carrier bounds. It repartitions
the cells into equal visits and recomputes the bounded carrier trajectories
and the provisional [power-based margin](../../../src/matrix/link_plan.cpp).
This includes the current multi-visit timing and frequency-overlap
allowances. The last line instead keeps 32 tones and halves the entire
word. Its estimated margin falls below the requested reserve.

## Calculated values

```text
tones seconds_per_tone word_seconds margin_dB work_index observer_s prefix_s
32 102.40000 3276.80000 4.00048 0.03132 57.56973 57.56973
64 51.20000 3276.80000 3.98931 0.07537 102.40000 73.08734
160 20.48000 3276.80000 3.78998 0.29067 143.36000 143.32668
320 10.24000 3276.80000 3.43600 0.92660 850.54718 850.54718
800 4.09600 3276.80000 2.15890 4.90692 850.54718 850.54718
1600 2.04800 3276.80000 -1.50416 18.44927 850.54718 850.54718
Half-time control margin_dB 2.40455
```

The extra visits were arithmetic extrapolations. At the reference revision
the [profile catalogue](../../../include/datapump/matrix/modem.hpp)
and [carrier search](../../../src/matrix/carrier_trajectory.hpp) required
one visit on this grid. The work index extrapolates that search
including carrier restart, which the [receiver](../../../src/matrix/receiver.cpp)
then limited to 64 tones. It measures relative modeled work in units of
the nominal fast-link reference.
Timing uncertainty takes a growing fraction of each short visit as the
count increases. The later bounded receiver checks linked above cover
acquisition, quiet completion and CPU service on specific cases. Error
probabilities remain unmeasured.

## Observer interpretation

Both time columns are sufficient times in seconds under the
[keyless observer assumptions](README.md#observer-estimates-across-matrix-presets).
The observer knows the start, frequency grid and noise density. One
preselected test targets 90% activity detection with at most 1% false alarm.
A public-key observer could also run the decoder.

`observer_s` in this table applies the original estimator. After the first tone, its
tone-power search tests whole-tone endpoints. `prefix_s` also allows
the last tone to contribute part of its sequence of power measurements.
Each tone loses the first 7 ms to delay. The calculation uses the same
equal-duration looks, charges all 32 possibilities for each tone touched,
and selects one endpoint before receiving samples. For 64 tones the bound
tightens from 102.4 s to 73.09 s. From 320 tones onward the table selects
the same 2 kHz radiometer. The large jump reflects detector and bound
choices. It does not establish a gain in actual time to interception.

## Reproduce

From the repository root with the native Ninja dev build and
`test_matrix_simulation` dependencies available, use the target's library
list to link the standalone calculation. Python only invokes the tools.
The executable under `local-evidence` can be removed after comparison.

```sh
mkdir -p local-evidence/rate-question
cd build/dev
python3 - <<'PY'
import shlex, subprocess
args = shlex.split(subprocess.check_output(
    ['ninja', '-t', 'commands', 'test_matrix_simulation'], text=True).splitlines()[-1])
i = args.index('-o')
source = '../../_appraisal/algorithms-matrixModem/observer-screen/hf-tone-duration.cpp'
exe = '../../local-evidence/rate-question/hfmodel'
subprocess.run(['c++', '-std=c++20', '-O2', '-ffp-contract=off', '-I../../include', '-I../../src',
                source, '-o', exe] + args[i+2:args.index('&&', i)], check=True)
subprocess.run([exe], check=True)
PY
```
