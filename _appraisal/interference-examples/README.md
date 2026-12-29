# Can a distant receiver detect these repeating HF bursts?

**Timing alone did not give reliable detection.** The [IC-7100 recording](../../_ref/interferece-examples/README.md)
contains 77 broadband events about 100 ms long, spaced **1.548 s** apart.
They repeat clearly in power. A waveform comparison against the first burst
gave nearly the same correlation for other bursts as for background samples.

At **2 mW, 150 dB net loss and −132 dBm/Hz near 10 MHz**, folding received
power at that period gave about **1% detections at a 1% false-alarm target**
through both a flat channel and **HF Worst**. This held from two minutes to
one hour, even when 2 mW was interpreted as the average over a whole cycle.
The local recording alone cannot establish a radiated power or a propagation
path. This study asks about a hypothetical transmitter with the measured timing.

A different source that repeats a *known waveform* and preserves phase could
be found below the noise. With a flat path, exact timing and frequency, and
only one unknown overall phase, the 90% detection point is about **71 minutes**
at 2 mW during bursts or **4.6 minutes** at 2 mW cycle average. Those times
do not apply to the recorded interference or to untracked HF Worst fading.

[Event measurements](events.tsv) · [Flat channel](sensitivity.tsv) ·
[HF Worst](hf-worst.tsv) · [Noise controls](controls.tsv) ·
[Channel checks](channel.tsv) · [Reproduction](#reproduce)

## What the recording shows

The dial was 10.136 MHz. The analysis uses the first real IF channel, with
a nominal 12 kHz IF center. The 4.5–19.5 kHz analysis band covers 15 kHz
of RF. It is a chosen analysis bandwidth, independent of the 10 MHz RF
reference for the link budget. The [capture notes](../../_ref/interferece-examples/README.md)
give device settings, sample counts and file and PCM hashes.

| Measured quantity | Result |
|---|---:|
| First-minute fit, onset in seconds for event index k starting at zero | 0.963526 + 1.547824 k |
| First-minute count, median width, RMS onset residual | 39, 99.35 ms, 2.67 ms |
| Second-minute predictions within 25 ms / within 50 ms | 37 of 38 / 38 of 38 |
| Second-minute RMS and largest absolute timing error | 14.55 ms and 29.18 ms |
| Additional candidate away from the fitted clock | 96.329 s |
| Median burst vs nearby background power, second minute | +7.40 dB |
| Pooled increase across fifteen individual 1 kHz bands | +5.41 to +8.20 dB |
| Median maximum normalized waveform correlation, bursts / controls | 0.0724 / 0.0707 |

[Measurement code](measure.hpp) identifies 5 ms power bins above the
first-minute median by 4.5 dB, bridges gaps up to 10 ms and accepts runs
of 60–150 ms. It locates the most energetic 100 ms within ±50 ms of each
candidate start, then refines each edge within ±10 ms by comparing adjacent
8 ms windows. Least squares fits the first minute only. The second minute
shows the clock falling behind by about 20–25 ms near the end. This error
includes edge measurement uncertainty and possible clock drift.

This was an exploratory consistency check. An earlier edge picker used
4 ms comparisons directly at threshold crossings. It merged some adjacent
spikes, missed one training event under the ±25 ms matching rule and
placed only 29 of 38 second-minute onsets within that tolerance. The edge
picker was revised after inspecting those events. The second minute is
therefore not independent validation of the procedure.

Each measured start anchors a 100 ms window. An equal-duration control
starts 400 ms earlier. For each, compare the 1,500 positive-frequency
10 Hz bins in the analysis band against the first event. Allow arbitrary
phase and maximize normalized absolute circular correlation over ±10 ms
in single-sample steps, including the same search on controls. The largest
second-minute burst correlation was 0.0954. This test found little evidence
for a usable repeated wideband waveform. It could miss repeatable substructure,
frequency-shifted components or a better template. It cannot identify the
emitter. The captured background and receiver gain changes remain in the
measurements. None of that background is treated as transmitted power.

## Link budget

The [project's moderately rural baseline](../noise/moderately_rural_radio_noise_report.md)
uses −132 dBm/Hz at 10.1 MHz. We take that as the effective white receiver-input
density near 10 MHz with negligible extra receiver noise. In 15 kHz it gives
−90.24 dBm. Actual atmospherics, local interference, antenna efficiency,
receiver noise and location can materially change that value.

Two milliwatts is +3.0103 dBm. The 150 dB loss includes all net antenna,
feeder and propagation effects before unit-mean fading, giving −146.99 dBm
on the same power basis. Use 100 ms rectangular bursts and the fitted
period P, a 6.46% duty cycle. The main cases grant the signal all its power
inside the 15 kHz receiver band. If the emission is much wider, the fraction
admitted matters. The tables also test 1% in band, a further 20 dB reduction.

| Meaning of 2 mW | Transmit power during a burst | Mean received burst power before fades | Burst SNR in 15 kHz | Total E/N₀ in 77 bursts |
|---|---:|---:|---:|---:|
| While on | 2.00 mW | −146.99 dBm | −56.75 dB | 0.244 |
| Whole-cycle average | 30.96 mW | −135.09 dBm | −44.85 dB | 3.778 |

For N complete cycles the dimensionless signal energy is
`E/N₀ = 10^((−146.9897 − PSD)/10) × N × (0.100 or P) × admitted fraction`.
The fixed observations include 77, 387 and 2,325 complete cycles. The
simulation also uses −140 dBm/Hz as a quieter sensitivity case and
−134.5 and −129.2 dBm/Hz as effective floors anchored to the rural and
residential man-made medians at 10 MHz from
[ITU-R P.372-17, §6.1.1, equation 17 and Table 1](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.372-17-202408-I%21%21PDF-E.pdf#page=102).
Those component medians are benchmarks, not measurements of total HF noise.
The [ITU catalogue](https://www.itu.int/rec/R-REC-P.372/en) lists a newer
edition. The coefficients here are specifically from the 2024 text.

## Detection probabilities at the nominal floor

Each percentage is the chance of a trigger somewhere in **one observation**
for that detector. The target false-alarm probability is 1% per observation.
Rows and detector columns are separate experiments. The tables do not model
combining their alarms. Values near 1% show no useful discrimination here.

| 2 mW basis | Duration | Timing only, flat | Timing only, HF Worst | Known waveform, flat coherent | Known waveform, HF Worst coherent | Known waveform, HF Worst 20 ms sections |
|---|---:|---:|---:|---:|---:|---:|
| Burst | 2 min | 1.02% | 1.02% | 2.25% | 1.00% | 0.96% |
| Burst | 10 min | 1.03% | 1.03% | 10.85% | 1.00% | 1.01% |
| Burst | 1 h | 0.96% | 0.96% | 82.98% | 0.99% | 1.12% |
| Cycle | 2 min | 1.02% | 1.02% | 45.25% | 1.02% | 1.22% |
| Cycle | 10 min | 1.03% | 1.03% | 99.94% | 1.02% | 1.80% |
| Cycle | 1 h | 0.96% | 0.95% | 100% | 1.00% | 3.97% |

The ideal, fully phase-known flat-path upper reference is only **5.18%**
in two minutes at 2 mW during bursts, or **66.36%** for the cycle average.
It assumes that the entire received waveform is known before looking at the
data. Removing only the overall phase information gives the flat coherent
column above. If phases change independently between otherwise identical
bursts, adding individual matched powers gives just 1.04% or 2.98% in two
minutes. A 10 mHz residual frequency offset alone leaves only 2.29% of the
ideal coherent signal energy at two minutes. The fitted clock errors alone,
under a flat-spectrum sinc autocorrelation model, leave about 0.0046%.
These are separate sensitivity examples.

The noise level can change the result for a *known* signal. With 2 mW
cycle average after one hour, the HF Worst 20 ms receiver reached 88.9%
at −140 dBm/Hz, 9.46% at −134.5, 3.97% at −132 and 2.13% at −129.2.
The timing-only detector stayed near 1% even at the quietest level tested.
At the nominal floor, admitting just 1% of the power reduced even the
flat coherent two-minute cycle-average result from 45.25% to 1.16%.

A way to see the timing-only limit is to grant perfect gates and a known
noise floor. The 77 gates contain 115,500 complex noise samples. The standard
deviation of their total noise energy in N₀ units is about 340, compared with
an expected signal increment of 0.244 or 3.778. Even this favorable comparison
is far from reliable detection. In the weak-signal normal approximation the
cycles for 90% detection are `B τ [(z₀.₉₉ + z₀.₉₀)/(E_burst/N₀)]²`.
That gives roughly 95 years or 145 days respectively. These theoretical
scales illustrate the energy shortfall. No such clock or noise stability is
established, and no multi-day runs were made.

## How the simulation works

[study.cpp](study.cpp) uses sufficient statistics of complex white Gaussian
noise. For K independent complex coordinates, each with mean noise power
one, rotate the signal vector onto one axis. Conditional on its projected
energy e in N₀ units the statistic has the distribution
`|CN(0,1) + sqrt(e)|² + Gamma(K−1,1)`, omitting the gamma term for K = 1.
This samples the same detector output as adding independent noise to all
the coordinates. The channel and signal energies are calculated before
drawing receiver noise. See also the
[matched-filter and pulse-integration example](https://www.mathworks.com/help/phased/ug/detection-of-known-signals-with-coherent-and-non-coherent-receivers.html).

- **Timing only** (`fold_15`) folds power into 15 disjoint bins about 103 ms
  wide per period. The test compares the strongest bin with the mean of
  the other 14. The threshold includes this full epoch search. The period
  is supplied. No blind period or frequency search is credited. The flat
  case uses 256 equally spaced fractional-bin starting phases and the actual
  77 measured onset errors, repeated for longer runs. HF Worst uses 64
  equally spaced phases paired with the 64 channel histories. In either
  case using a fixed sequence of errors beyond two minutes is optimistic.
  `fold_15_slip_1ms` adds 1 ms of timing slip per cycle on the flat path.
- **Template tests** require a known repeatable waveform, exact individual
  starts and exact frequency unless explicitly perturbed. The coherent
  detector squares the magnitude of the sum of the burst responses,
  divided by N. Its threshold is −ln(0.01). The `burst_powers` detector
  sums N separate matched powers. The fully known phase bound is
  `Φ(sqrt(2 E/N₀) − z₀.₉₉)`. The 90% unknown-phase reference uses a Poisson
  mixture of integer-shape gamma tails and requires E/N₀ = 8.7133.
- **HF Worst** uses the [native preset](../../src/tuning_presets.cpp),
  [current Matrix mapping](../../src/matrix/link_plan.cpp) and the same
  [Gaussian ray code](../../src/channel_random_process.hpp) as the
  [sampled channel](../../src/matrix/simulation.cpp). Two independent complex
  rays have equal mean power, delays 0 and 7 ms, each with 30 Hz full 2σ
  Doppler width at 1×. The [renderer](hf_worst.hpp) evaluates
  `(h₀(t)x(t) + h₁(t)x(t−7 ms))/sqrt(2)` at each active sample through the
  full 107 ms support. Absolute time advances through gaps. No individual
  burst or fade is normalized away. Oscillator errors, common shift,
  additional selective modulation and unrelated impulsive noise are off.
  This is the project's severe spread example, not a universal worst case.
  [ITU-R F.1487, Annex 3](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I%21%21PDF-E.pdf#page=13)
  lists these high-latitude disturbed values. Applying the model across
  15 kHz extends beyond the recommendation's roughly 12 kHz scope.
- Each synthetic 100 ms burst has 1,500 unit-magnitude random quadrature
  samples at 15 kcomplex samples/s. A fresh sequence per burst models
  changing broadband interference for the power test. A fixed repeated
  sequence provides a deliberately favorable template test. This discrete
  baseband approximation has no extra guard for spectral spill at its
  Nyquist edges. It does not replay the recording's noise as a transmitter.
- **20 ms sections** use the known direct and 105-sample delayed templates,
  orthogonalized within each of five disjoint blocks, plus one echo-only
  tail. Sum 11N powers with the gains unknown. `off_segments` applies the
  same receiver with no spread. The HF `channel_known` comparison instead
  supplies the entire faded waveform, except one global phase. In the
  2 mW cycle-average case this raises the two-minute result to 44.91%.
  Such knowledge is unavailable to a normal listener.

## Validation and limits

The [channel checks](channel.tsv) use 64 seeds, 710000–710063, with the
same histories extended across durations. At two minutes, total received
energy divided by nominal energy averaged 0.9945 and ranged from 0.9374 to
1.0521. The final 7 ms carried 0.0354 of nominal energy, close to the
expected 0.035. A single coherent template retained only 0.00126 on
average. Per-burst powers retained 0.121, and the segmented projection
retained 0.793 but also collected noise in 847 coordinates. The explicit
spread-off check recovered unit gain and zero tail. The code checks
projection ordering and energy conservation in the flat control.

For each duration there are 100,000 calibration trials, 100,000 independent
noise-only trials and 100,000 signal trials per condition. Signal cases
share noise draws for paired comparison. The seed base is 710010136.
The noise-only trigger rates across detectors and durations were
0.927–1.047%. As a positive control, injecting 16 times one bin's null
energy standard deviation into the train triggered the fold in every
trial with both channel settings. With an added 1 ms/cycle slip the flat
positive control fell to 1.67% at one hour. The coherent detector also
checks against the Poisson series up to E/N₀ = 32.

Approximate 95% Monte Carlo half-widths conditional on the fitted cutoffs
and this finite channel ensemble are 0.062 percentage points near 1% and
at most 0.31 points near 50%, from `1.96 sqrt(p(1−p)/100000)`. Zero misses
in 100,000 trials does not prove certain detection. A simulated 1% cutoff
adds its own sampling uncertainty. The noise draws are not 100,000 independent
HF paths. Site variation, longer clock drift, template acquisition, colored
noise, impulsive backgrounds and actual long-distance propagation remain
outside this experiment. The study detects repeated energy or a known signal.
It makes no claim of modem decoding or an over-the-air link test.

## Reproduce

Run from the repository root on Linux. The reference run used GCC 14.2,
libstdc++ 14, libsndfile 1.2.2 and FFTW 3.3.10 on Debian 13 with the shared
source at `f09a7b5a`. The in-tree calculation is standalone. No audio
device or radio connection is required. The random-number distributions
may differ across C++ standard libraries.

```sh
set -eu
root=$PWD
src=$root/_appraisal/interference-examples
file=$root/_ref/interferece-examples/ic7100-20261229T062929Z-10136000Hz.flac
printf '%s  %s\n' 40cf6cf51c971e037a093dfcf01e0a74380e6e58be69a289f04df2195ad078aa "$file" | sha256sum -c -
mkdir -p local-evidence
run=$(mktemp -d "$root/local-evidence/if-study.XXXXXX")
g++ -std=c++20 -O3 -Wall -Wextra -Wpedantic -pthread -Isrc -Iinclude \
    "$src/study.cpp" src/tuning_presets.cpp -l:libfftw3.so.3 -l:libsndfile.so.1 -o "$run/study"
cd "$run"
./study "$file"
for t in events controls sensitivity channel hf-worst; do
    diff -u "$src/$t.tsv" "$t.tsv"
done
```

Keep the source, compact tables and original FLAC as research evidence.
The scratch executable and regenerated tables can be removed after comparison.
