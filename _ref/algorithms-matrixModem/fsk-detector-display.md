# Matrix FSK detector display

The original fixture described below remains the reference for its numerical
examples. The later native prototype also includes independent DATA timing and
ordinal acquisition, and ordinary Simulation now uses that path with Helper off
by default. Its optional Helper provides frequency and phase assistance. The
current display requirements and final bounded checks are linked from the
[FSK specification](../../_appraisal/matrixModem-FSK.md#detector-display-and-native-prototype)
and [blind simulation guide](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#blind-fsk-acquisition).

This note defines what a Matrix receiver display can claim and what a native
prototype should expose. The retained native FSK implementation is a bounded
research receiver. Its original
HF fixture has a configured public calendar and ordinal, no hopping, eight
surrogate schedules, a floating-point 512-point FFT, and a finite search. It
does not qualify unknown-start acquisition, field sensitivity, interoperability,
or sustained service. A prototype must show that provenance beside every
replayed result. [Native block-reception scope](../../_appraisal/algorithms-matrixModem/block-reception/README.md#implementation-status)

## Detector observations and decisions

The display should consume the receiver's existing observations and search
receipts. In the reference geometry, one native 512-sample rectangular FFT row
spans 160 ms at 3,200 complex samples/s. Its 352 positions are labelled
`450 + 6.25p Hz`, for `p = 0…351`. Preserve that transform, input quantization,
aperture boundaries and indexing in the displayed plane. Label its pixel values
as FFT-bin power after input quantization, with the actual normalization and reference. Overlay the
receiver's used bins or frequency apertures and actual winning word positions.
Expose the scored per-tone evidence numerically alongside the raw FFT plane,
since normalization and spread apertures can make it a different quantity.
Identify the chosen timing, frequency, drift, spread and orientation hypotheses
that produced the decision. A box means “this position or aperture contributed
to this scored candidate.” A weak contribution can fall below individual-tone visibility.
If the winning scorer used an offset aperture, draw that exact aperture and its
sample interval. A centered FFT row cannot stand in for a different search
alignment just because it uses the same nominal frequency grid.

The block receiver has two evidence families. Per-tone scoring accumulates
energy before word selection. Coherent scoring removes keyed phase and applies
the selected timing and carrier corrections before adding complex projections
within windows of 2, 4, 8, 16, 32 or 64 tones. It squares each window sum and adds
the window powers. These quantities are different views of the same sampled
signal. For corrected projections `zₜ`, show both each complex `zₜ` and each
actual winning-window sum `Sᵥ = Σₜ∈v zₜ`, including its magnitude and angle.
Also show the fitted correction and reference interval. A useful descriptive
coherence ratio for a single window is

```text
ρᵥ = |Σₜ∈v zₜ|² / (|v| Σₜ∈v |zₜ|²),   0 ≤ ρᵥ ≤ 1.
```

It describes alignment among the values selected by that candidate. Admission
uses the branch score and its calibrated cutoff. Render low-magnitude phase as poorly
determined. At zero magnitude the angle is undefined. Near zero, circular
complex noise can make the angle almost uniform. The same search selects
the candidate and its phase corrections, so apparent alignment describes that
fit. Include the raw projection phase,
the applied correction, and the corrected phase together so the fit remains
visible. The classic single-tone maximum-likelihood formulation treats phase
as an estimated nuisance parameter. Recent phase-estimation analysis likewise
finds a low-SNR regime in which phase approaches a random guess. High-SNR local
variance formulas do not describe the outlier/threshold region. [Rife and
Boorstyn (1974)](https://doi.org/10.1109/TIT.1974.1055282), [Gudbjartsson and
Patz (1995), Eq. 5](https://pmc.ncbi.nlm.nih.gov/articles/PMC2254141/),
[Dervieux et al. (2024)](https://icube-publis.unistra.fr/docs/18638/116.20240042%20%281%29.pdf)

Report the actual per-tone maximum, coherent maximum, their separate calibrated
cutoffs, branch availability, selected word, admission/absence/unscored result,
and the final joint rule. Search maxima have already selected across words and
other hypotheses. A displayed maximum or an attractive individual bin cannot
be interpreted with a single-hypothesis threshold. Search families can be
correlated, but maximizing over them still changes the null distribution and
requires calibration of the complete statistic. The Matrix protocol reserves
false-admission budget per family and calibrates each family maximum separately.
Preserve that provenance and the fact that existing 30,000-block evidence had
one false per-tone admission, zero coherent false admissions, and a combined
one-sided 95% upper bound of `1.58 × 10⁻⁴`, which did not establish its
`10⁻⁴` target. Broader channel and wrong-schedule nulls remain distinct.
[Matrix presence calibration](fsk-presence-calibration.md#how-often-an-operator-sees-a-false-word), [Gross and Vitells (2010)](https://arxiv.org/abs/1005.1891)

## Findings that constrain interpretation

The schedule-blind waterfall experiment directly falsifies treating a visible
ridge as a decode indicator. On the same simulated received blocks at 16.5 dB
block E/N₀, the ordinary receiver recovered 157 of 160 words while the ordinary
waterfall statistic crossed its fixed cutoff on 0 of 160. At 24 dB, the
receiver recovered 160 of 160, while the statistic flagged 104 of 160. These
paired results use a stable single path, known calendar/ordinal, finite timing
and carrier hypotheses, no sample-clock drift, and no multipath. They are not a
human-operator study or a universal display sensitivity curve. Still, they show
that a raw spectrum pane can hide successfully accumulated weak evidence, and
that visible energy alone cannot establish a word. The original plot's
strongest-bin/median rule therefore has no decision authority.
[Pointing-loss and visibility experiment](../../_appraisal/algorithms-matrixModem/block-reception/pointing-loss.md)

The opposite limitation is structural. The retained information analysis
constructs a visible common carrier with message-bearing FSK energy fraction
`η`. With the same 64 cells and a 16-row, four-cell-integrated frequency plot,
at `η = 0.001` the sufficient waterfall visibility energy is about 17.596 dB,
while the stated Fano converse requires about 37.718 dB for 90% correct
recovery by an ideal receiver. At `η = 0`, all 1,024 payloads induce the same
observation law, so correct admission is only `1/1024` of any admission. This
uses a deliberate transmitter-fault construction with a common component.
Its general lesson is that no detector view can recover information
that is absent from the received samples. More gain on an unmodulated line is
not more payload evidence. The code-identifiability study makes the same
separation from another direction: distinct noiseless codewords can be
guaranteed only for the specified schedule and erasure footprint. Partial
weakness and noisy decisions need receiver trials of their own.
[Visible carrier converse and limits](fsk-visible-signal-recovery.md#a-visible-line-with-too-little-message-dependent-energy), [code identifiability](fsk-code-identifiability.md)

Coherent accumulation can also erase surviving signal. If two corrected
projections are `+a` and `−a`, their complex sum is zero while their individual
energies sum to `2|a|²`. The Matrix receiver therefore retains and calibrates
the per-tone branch alongside coherent windows. Its constructed phase-reset
fixture at 18 dB recovered 91 of 120 with the joint rule. The coherent branch
alone recovered one. These counts describe the selected synthetic stress case
and make the per-tone fallback's role concrete. A display that
shows only the coherent resultant would hide this evidence.
[Joint branch experiment](../../_appraisal/algorithms-matrixModem/block-reception/README.md#coherent-branch-and-protected-per-tone-fallback), [receiver search](../../_appraisal/matrixModem-FSK.md#receiver-search)

Phase coherence is conditional on path and frequency. The FSK study uses a
two-ray counterexample and finds that a delayed ray shifted by two FFT bins
causes a large primary loss at 18 dB for the original aperture bank. Its
follow-up adds opposite-sign apertures and separately calibrates the larger
search. ITU-R F.1487 describes HF ionospheric channel models with delayed paths
and Doppler-shifted fading components. The Matrix two-ray fixture is deliberately
not claimed to be a measured or Gaussian-spread HF channel. Recent weak-GNSS
work on frequency-estimation bounds also emphasizes threshold/outlier behavior
at very low SNR, beyond what local Cramér–Rao variance describes. Its navigation
signal and priors limit the applicability of its numerical results to Matrix.
The Robust phase-refinement appraisal likewise finds that selecting phase cells
spends prior/search budget. Report a fitted trajectory with evidence calibrated
for the actual search that produced it.
[Matrix two-ray comparison](../../_appraisal/algorithms-matrixModem/block-reception/README.md#coherent-branch-and-protected-per-tone-fallback), [ITU-R F.1487](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I%21%21PDF-E.pdf), [very-weak frequency-estimation bound (2024)](https://doi.org/10.33012/navi.654), [Robust phase-refinement limits](../../_appraisal/highFidelity-triple_Robust_Modem/hf-phase-refinement.md)

Ma et al. used independent inter-frequency Doppler assistance to support longer
coherent integration in a BeiDou pilot channel. They used shorter integration
and noncoherent combination for the data channel with navigation transitions.
For Matrix, this motivates exposing whether frequency bounds came from a
qualified independent aid or the same winning word fit. A narrow assisted view
can obscure wrong or late aid. The BeiDou frequency relationship and pilot
availability do not transfer to an unaided HF Matrix waveform. Preserve the
full configured Matrix search if aid is missing or unqualified, and compare
assisted and unaided service including failed acquisition. [Ma et al. (2025),
sections 2.2, 3.2–3.3](https://www.mdpi.com/2226-4310/12/7/629)

## Transmit preview, receiver simulation, and replay

Keep three observations distinct in the operator view. The emitted waveform
preview shows the complete configured transmitter output. A receiver simulation
feeds that waveform through the selected channel, oscillator, timing, and noise
assumptions, then runs the ordinary receiver. Live reception shows measured
input samples and the receiver's actual decision. In the transmit view, a
detector response driven by a modeled path is a prediction. Identify its
profile and seed separately from measured receiver input.

For output power, calibrate FFT-bin values to a fixed reference and preserve the
full configured digital transmit amplitude. Put a configured receiver-noise
reference or calibrated input noise on that same power axis, with its source,
bandwidth, and reference gain shown. A configured noise floor supports an
estimated output-to-noise margin. A receiver measurement supports a measured
margin only at that input, gain, and time. When none is available, label the
noise level as unspecified. The earlier native plot scales each row by its own
median noise-bin power. That helps find marks. Row-by-row scaling removes
changes in absolute received level, so it cannot compare full transmitter
amplitude with a stable floor. FFT-bin power, total signal power,
and a noise density also have different bandwidths. Define the equivalent
noise bandwidth or the reference used to convert between them.

In the experimental full-amplitude monitor, the generated transmitter samples
remain clean at unit peak. The monitor FFT projects the direct receiver's
seeded AWGN at unit variance and scales it to the configured sample variance.
It then adds the ideal rectangular carrier coefficient at its exact scheduled
bin using the emitted aperture-start complex sample times the FFT size.
The complex sum precedes the magnitude square, preserving the cross term
at the carrier bin. Both views share the waveform schedule and noise
realization. The detector FFT, coherent evidence and decision still come
from the actual sampled and quantized receiver input. The ideal monitor's
power describes the calibrated source model. Actual detector arithmetic is
available in the native FFT plane after its receipt.

The first monitor implementation instead transformed the stored
single-precision sum of signal and noise. In two deterministic active blocks
at noise variance `0.02`, the mean off-tone powers were 1.004 and 0.987
times the expected noise-bin power. At `1e-16` they rose to 62.96 and
61.07, with about 14% of off-tone bins above +12 dB. At `1e-30` they
rose to about `6e15`, with about 17% of bins above +12 dB. The two quiet
blocks remained near the expected floor at all three levels. The
failure comes from representing and transforming the dominant waveform
alongside tiny noise in finite precision. The ideal projection avoids
that limitation in the monitor. The actual native FFT remains available
to show the receiver's numerical behavior.
[FFTW authors' FFT accuracy discussion](https://fftw.org/accuracy/comments.html)

The fixed palette spans −12 to +12 dB around the virtual mean FFT
noise-bin power. A bright tone can saturate the palette and retains its
numeric level. This scale affects only the display.
[Reference waterfall geometry and normalization](../../_appraisal/algorithms-matrixModem/block-reception/README.md#reproduce-the-transmit-waterfall)

“Full amplitude” should identify the generated digital waveform's configured
peak and average power. The sound device, mixer, transmitter gain, feed line,
and antenna affect analog output and radiated power. State those only from a
calibrated output monitor. Likewise, an output waveform over a reference
receiver noise density predicts a link comparison under that reference. It
does not measure the remote receiver's local noise floor.

The detector response must report the receiver's calibrated search result on
the same modeled or captured samples. “Strongest strategy” means the full
qualified decision rule, including its hypothesis search and fallback paths.
The two-family reference calibrates branch maxima separately, then prioritizes
an admitted per-tone word when both branches pass. Raw branch scores cannot be
compared as if they were a common SNR scale. A display may emphasize coherent
evidence that passes for the same admitted word, while identifying whether
the per-tone or coherent branch actually admitted it. When neither admits a
word, display the searched candidate and both cutoff comparisons as diagnostic
evidence. The later blind soft receiver has its own energy, covariance and
Helper-aided selection and calibration; the two-family thresholds and priority
do not describe that algorithm. [Soft receiver rules](fsk-soft-combining.md) ·
[Blind receiver scope](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#blind-fsk-acquisition)

The native display labels an admitted track, coherent support for that same
word, an alternate passing candidate, and a below-cutoff candidate distinctly.
Each track retains its own aperture and correction. Inspecting a track does
not change the receiver decision or its receipt time. This distinction lets
the operator diagnose coherence without promoting a display choice into a new,
uncalibrated detector. [Track selection and labels](../../_appraisal/algorithms-matrixModem/detector-ui/mockup.cpp)

A coherent sum combines complex projections from the selected candidate's
frequency bins over a time window. Its value is candidate-specific accumulated
evidence, while the FFT plane represents input power. Map the receiver
conclusion to the candidate's contributing cells, and show the actual complex
window sum and its branch score as a linked time-window receipt. Label its
hypothesis, correction, interval, and units. Keep the integrated statistic
visually distinct from the input-power color scale so it cannot be read as a
new transmitter tone amplitude. This preserves one waterfall while giving the
detector result the same time/frequency context as its source cells.
The receipt belongs to the decision's completion time even when it references
an earlier source interval. If the receiver only exposes a completed block
result, do not animate that result as though each earlier cell had already been
decided; show the pending interval until the complete search is ready.

Keep actual transmission and accelerated simulation as distinct schedules.
Actual transmission advances the emitted samples and receiver at real time for
one pass. It has no replay after completion. History inspection and `Follow`
can remain available during transmission. Do not describe the current monitor
as an integrated on-air prediction unless it actually advances channel state
and processing with transmission. **Simulation (fastest)** computes its full
modeled trace unpaced, then plays it for diagnosis. The replay choices are
`0.20×`, `1×`, `5×`, `3 s`, and `30 s`. The default is `3 s`. Either
fixed-duration choice fits the entire simulation, including its final receipt, into
that elapsed duration. Changing speed preserves the current source position.
Report simulation computation time separately from playback duration. Preserve
source timestamps and acquisition order during time compression. Reveal each
cell only after its samples exist and show a block decision only after all
samples and processing required by its search are ready. Simulating future
outcomes early must not expose them before their source interval reaches
playback.

The left scrollbar selects the displayed history interval after samples become
available. Following playback advances the viewport with the newly ready
frontier. Scrolling to older time holds the selected interval and suspends
following until the operator resumes it. Mark missing samples, unscored blocks,
and pending work separately from scored quiet. End-of-message still requires
two consecutive scored quiet blocks. Preserve source time in the axis and
timestamp selected candidates. These playback choices do not shorten the
receiver search or alter branch thresholds.

Channel controls should distinguish physical effects that can look similar in
a picture. Relative transmitter/receiver oscillator frequency offset rotates
phase and moves the carrier. A time-varying Doppler channel changes path phase
and frequency over time and can blur projections across a spread spectrum.
Sample-clock or symbol-clock rate error moves aperture and tone boundaries.
Arrival-time error shifts the beginning of the waveform. Delayed paths add
frequency-selective phase and amplitude, while thermal or measured noise sets
the comparison floor. Keep these settings separately named, with explicit
units, defaults and seed. In a live observation, net phase/frequency evolution
alone may not identify whether oscillator error or channel Doppler caused it;
the simulation can report injected causes because it controls them, while live
diagnostics should report estimates and their ambiguity. A simplified
oscillator ramp is not a sampled Watterson fading path. ITU-R F.1487's
Gaussian-scatter model sums delayed paths with time-varying complex tap gains,
Doppler shifts, and spread. The current Matrix single-delay/two-ray fixture and
any compact replay profile have narrower coverage. Label a preview with its
configured scenario; HF link qualification needs representative channel
evidence. [ITU-R F.1487, sections 2–3](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I%21%21PDF-E.pdf)

### Fractional timing and apparent fading

Two-point interpolation at a half-sample delay has gain
`|cos(π f/Fs)|` for a complex tone at frequency `f`. At the HF reference
band edge of −1,100 Hz with `Fs = 3,200 Hz`, that is −6.53 dB, while the
center retains 0 dB. A start-time adjustment or clock-rate error could
therefore introduce artificial frequency-selective attenuation. The
preview evaluates its generated rectangular tone at the actual fractional
coordinate using the signed bin and keyed cell phase. Integer coordinates
retain the original samples. A faster receive clock at fractional error
`ε` advances the source coordinate by `1/(1+ε)` samples per receive
sample. A band-limited device waveform or recorded input would require a
sampled resampler with a qualified passband and delay response.
[Smith, Fractional Delay Filtering by Linear Interpolation](https://www.dsprelated.com/freebooks/pasp/Fractional_Delay_Filtering_Linear.html)
· [Existing native channel implementation](../../docs/channel-models.md)

The deterministic check exercises the center and both signed edges,
half-sample arrival, a clock-rate offset, keyed transitions and the end of
emitted support. The corrected stressed profile accepts the first word,
misses the second and closes after the next scored absence. The earlier
linear model missed both words on these same settings and noise. The change
corrects the modeled evidence and leaves the receiver's threshold and
completion rule in force. Two scored absences can include a missed active
block. The simulation labels the scheduled emission separately in that case.
[Prototype results and channel settings](../../_appraisal/algorithms-matrixModem/detector-ui/README.md)

Recent BeiDou acquisition results show how extra independently measured
frequency assistance can support longer coherent integration. That gain
depends on an available pilot channel and a useful cross-frequency Doppler
relation. Matrix cannot claim the same bound from a phase fit selected out of
the same unknown message. Show whether a correction is configured, measured
by an independent aid, or jointly searched from this candidate.
[Ma et al. (2025)](https://www.mdpi.com/2226-4310/12/7/629)

Evaluate real-time service using the receiver's actual work and input clocks.
Label sample time, processing-completion time, oldest queued observation, current
search interval, and queue/backlog duration from the actual receiver. Report
completed receiver decisions per wall-clock time over an explicit interval.
Startup, fill and drain should be identifiable separately from sustained
backlog service. A replay screen can show its offline processing time, but has
no live backlog to report. The FSK complete-service contract includes
preparation, unsuccessful searches, decisions, and two scored quiet blocks.
[Complete-work and backlog evidence](../../_appraisal/algorithms-matrixModem/block-reception/README.md#receiver-qualification-requirements)

Timing by backend makes it possible to identify which stage benefits from an
assignment change. Record work at the same geometry and through completion,
including transfers when the stage needs them. In the retained synthetic
transform benchmark, the relative cost of cuFFT and matrix DFT changes with
batch size and concurrent search. Device busy time can include any workload
on the device, while Matrix assignment time identifies work performed for the
receiver. NVML and amdgpu also define device busy differently. Display the
counter source and the receiver's completed work beside its actual wall
time. The native Processing view retains computed assignments during replay
and keeps live device samples on the host clock. [Reference measurements and interpretation](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#processing-assignments-and-utilization) · [NVIDIA utilization definition](https://docs.nvidia.com/deploy/nvml-api/620/api/structnvmlUtilization__t.html) · [Linux amdgpu utilization definition](https://docs.kernel.org/gpu/amdgpu/thermal.html#busy-percent)

## Prototype controls and layout

The implementation target should be an executable native FLTK view fed by
immutable replay snapshots from the native reference experiment. FLTK is the
default desktop backend and its source is already in the repository. The
existing application architecture shares controls and plot snapshots between
frontends, but Matrix has no production controller or detector telemetry yet.
Start with the experiment's real FFT, per-tone plane, coherent projections,
branch maxima and final result. Pass these to the view without recomputing an
FFT or rescoring. Keep the experiment's test executable and APIs inside
`_appraisal/algorithms-matrixModem/`. A later production integration should
export the same kind of immutable, provenance-complete snapshot from the
production C++ receiver.
[GUI architecture](../../docs/gui-architecture.md), [development contract](../../docs/development.md#native-processing-and-integration)

Use one full-width oscilloscope row beside or above the waterfall. For replay,
plot the actual captured complex input's I component with sample rate, time
span, scale and clipping/invalid markers. The waterfall and scope should
identify their respective subintervals of the same input block. A transmit expectation
may be overlaid only for a locally generated waveform actually fed into the
replay. Label the expected keyed schedule separately from received and scored
observations. Do not use transmitter truth as the receive decision.

The first replay choices can be **Coherent weak reception**, **Phase-reset
per-tone reception**, **Scored quiet**, **Unscored input**, and **Local transmit
through detector**. Show the matching fixed seeds, received block E/N₀ and
reference geometry. Keep the reference profile read-only and labelled
experimental. Existing appraisal work names candidate operating controls,
including tone spacing, tone duration/rate, tone-grid origin/count, repetition
count, hopping and nominal frequency/key address, but these are proposed
protocol parameters that still need production qualification. The
original brief's path loss, Doppler spread, helper power ratio, false-alarm
budget and search margins belong to simulation or qualification. A receiver-internal search selector
must not silently remove hypotheses from the actual decision.
[FSK design parameters](../../_appraisal/matrixModem-FSK.md#waveform-profiles), [original tentative settings](../../_appraisal/matrixModem.md), [GUI truth constraints](../../docs/gui-architecture.md#native-robust-session)

For live operation, the eventually supported controls are the application mode,
validated profile, audio input/output device, key/address, and any explicitly
qualified link-specific frequency or schedule setting. Diagnostic selectors
can choose the displayed branch, candidate and history interval, while leaving
the receiver's full configured search running. Reserve dropdown entries for
options that the modem actually implements and validates. At present, the
reference experiment supports deterministic replay of its fixed HF profile,
not live audio operation or interoperability.

## Bounded instrument follow-up

The next useful experiment, if visibility and phase semantics remain disputed,
is a paired replay of the existing fixed `pointing-loss` samples at 16.5 dB and
the existing `phase-reset` samples at 18 dB. For each identical IQ buffer record
the native FFT/per-tone plane, raw complex projections, the exact winning
coherent correction and window sums, both branch maxima and cutoffs, and the
joint result. Freeze these cases before rendering. Check that the reconstructed
display's values agree with the native scorer's receipts and that phase is
displayed as low-confidence when its corrected projection magnitude is near
the null level. Do not use these repeated records as new independent trials or
as new sensitivity/false-alarm qualification. No rented compute is needed for
this display integration check.

The [native FLTK prototype and implementation handoff](../../_appraisal/algorithms-matrixModem/detector-ui/README.md)
give the actual replay geometry, controls and verification results.
