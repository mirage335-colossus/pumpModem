# Cross-check for automatic Matrix interference handling

28 December 2026 · research synthesis · update to the Opus 5.6 and Terra 6.1 reviews

This note relates new test-suite work to the evidence in the neighboring
[Opus notes](Opus-5.6/README.md) and [Terra notes](Terra-6.1/README.md).
It does not specify a receiver algorithm or qualify a filter. The existing
research remains the main source for derivations, field-data provenance and
study-specific limitations.

## Findings that hold across the two reviews

1. **A strong, unrelated line can spoil a weak keyed FSK message in exact
   arithmetic.** The recorded JO-97 receiver loss occurred on the FP32 route.
   The low-precision study separately shows that interference can limit range
   and resolution in some future or selected routes. Both mechanisms matter;
   neither explains every observation. Consult the [native receiver and field
   cross-check](Terra-6.1/03-implementation-design.md#1-what-the-existing-receiver-and-field-record-actually-show)
   and [precision review](Opus-5.6/75-low-precision-arithmetic.md).
2. **Do not trust one visual or statistical cue to erase input.** A valid
   FSK position may be held a long time, may be an unusually strong signal,
   or may coincide with a persistent line. A line changes with filtering,
   window length, clock, retune, or reference frame. Brightness, narrow width,
   and persistence alone do not establish irrelevance. Exact co-channel
   overlap can be unidentifiable from one receiver stream.
3. **Doppler is supporting evidence only when frequency frames and uncertainty
   are explicit.** A ground-fixed carrier may move in a satellite-corrected
   frame. A satellite signal can also move away from an ideal track due to
   prediction, radio, relay, and propagation error. A tone attached to an
   audio device can stay fixed in a third frame. Keep these hypotheses
   distinct, and compare residual motion against the combined error budget.
   An HF path has no corresponding satellite Doppler reference.
4. **Every suppressor changes the receiver statistics.** A notch, mask,
   subtraction, blanker or whitening weight changes wanted gain and creates
   dependent or missing observations. It must not silently lower the cutoff,
   label removed observations as quiet, or let them complete message
   termination. Check correct and wrong words, acquisition, and physical quiet
   completion at a controlled false-alarm rate.
5. **Protect the performance objective with a shared stream stage.** An
   expensive detector should receive interference evidence prepared once per
   captured stream. Bound history, filter state, overlap and transfer cost.
   Compare complete broad searches under backlogged operation, not only a
   fixed-alignment transform or an easy decode. Preserve low-precision routes
   where measured end-to-end service warrants them.

The theoretically promising direction is a *causal, past-only* estimate of
structured interference, applied with bounded smooth weights or a constrained
notch, while carrying changed-observation reliability into detection. This is
a hypothesis, not a finding that the whole chain helps. A warm-up bypass,
uncertain classification, matched untouched branch, hysteresis, and explicit
reset on gaps, changed source, retune, and profile changes are candidates to
test. A sustained held wanted tone and an interference line need separate
counterexamples. A full-waveform subtraction method needs adequate phase
coherence. The recorded New Mexico line did not have it. Hard clipping or
blanking a strong carrier is particularly risky. See [the idealized limits](Opus-5.6/70-what-theory-supports.md#what-no-filter-can-do),
[candidate designs](Terra-6.1/03-implementation-design.md#3-places-to-intervene),
and [uncertainty handling](Terra-6.1/03-implementation-design.md#4-a-bounded-candidate-architecture-not-a-chosen-solution).

## Additional academic cross-check

Aygur et al.'s 2025 *IEEE Communications Surveys & Tutorials* review spans
time-frequency narrowband interference in terrestrial and satellite systems,
including classical filter methods and newer machine-learning work. It
motivates a portfolio of time-frequency methods and explicitly leaves spatial
mitigation outside its scope. Its broad survey is not evidence that any one
method handles Matrix's long-held, keyed, possibly interrupted tones. The
[accepted paper](https://cris.unibo.it/retrieve/2fdb0494-eb3e-4d18-9091-fece8e0b4b87/Narrowband_Interference_Mitigation_Techniques_A_Survey.pdf)
is available from the University of Bologna; citation is Aygur, Kandeepan,
Giorgetti, Al-Hourani, Arbon and Bowyer, DOI
[10.1109/COMST.2025.3531428](https://doi.org/10.1109/COMST.2025.3531428).

Parlin and Riihonen experimentally study digitally assisted cancellation of
narrowband periodic interference *before quantization*. Their stated reason
is that a strong in-band source can overload a receiver ahead of digitization,
and their lab experiment finds phase noise limits cancellation. This supports
checking the earliest available signal boundary and oscillator coherence. It
does not show that Data Pump can correct receiver overload from captured audio,
or that a post-digitization notch can restore information lost upstream. See
their [2019 study](https://trepo.tuni.fi/bitstream/handle/10024/215636/Digitally_Assisted_Analog_Mitigation_2019.pdf?isAllowed=y&sequence=1).

The detailed local reviews also cover adaptive prediction and notches,
consecutive-mean excision, covariance estimation, and estimator mismatch.
Those methods assume particular interference structure and known or estimated
statistics. The [2025 survey](https://doi.org/10.1109/COMST.2025.3531428)
is recent, but its breadth cannot substitute for testing those assumptions
against Matrix waveforms and actual runtime costs. The 2024 LED-lamp and 2026
HF measurements in [Terra's measurement note](Terra-6.1/07-measurement-evidence.md)
also do not establish distributions for every installation.

The [noncoherent MFSK interference analysis](https://research.manchester.ac.uk/en/publications/a-unified-framework-for-interference-analysis-of-noncoherent-mfsk/)
considers arbitrary offsets and multiple interfering waveforms. This
supports treating placement and spectral shape as distinct test variables.
Its binary nonorthogonal results do not directly predict error rates for
keyed multi-position Matrix words. Soner, Uzun and Uzun's
[ION ITM 2026 study](https://www2.ion.org/publications/abstract.cfm?articleID=20541)
warns that a badly placed moving notch can do more harm than leaving a
line alone. Their GNSS objective differs from full-message reception here.
Both comparisons refer to the published abstracts.

The [native receiver checks](../../docs/validation.md#matrix-interference-reception)
found a related practical failure. Adding spectral rejection ahead of the
long satellite background estimator made both measured threshold medians
worse. Keeping those IQ samples untouched preserved the original result.
The shorter search benefited on both recordings. This argues for matching
interference treatment to the estimator and testing their combination.

## Implications for controlled Run 8 and Run 9 comparisons

The test labels should not leave “dB interference” ambiguous. A useful
reference is **total added interference power divided by nominal received
DATA power**, measured over the same captured bandwidth and before any
receiver filtering. If an implementation uses a different reference, print
it in the report. For multi-carrier cases, divide a fixed total budget among
the lines so adding carriers does not silently increase the overall level.
Pin the desired waveform, noise, fade, clock, carrier offsets and calendar
between filtered and unfiltered trials. Preserve the signal component,
interference component and mixture separately in simulation.

* **Run 8** can sample random constant carriers, with both integral and
  fractional FFT-bin offsets, a swept in-band location, edge placement and
  one through several tones. Include collision with an otherwise valid held
  wanted position. Random frequency alone does not test drift or transient
  behavior.
* **Run 9** can sample persistent drift, turn-on/off intervals, bursts and
  amplitude variation. For satellite profiles add terrestrial-frame and
  satellite-frame tracks, with documented oscillator and orbit residuals.
  Do not make satellite-specific frequency rejection part of the HF path.

Offer each requested 3, 10, 20, 30 and 40 dB setting for both runs. For each,
report the above reference, carrier count and realization. Pair every noisy
trial with clean and no-message controls. Include short and long tone holds,
missed starts, an internal tone crossing, a retune or gap, and physical quiet
completion. Track sensitivity, wrong admission, loss of correctly transmitted
words, false completion, and complete receiver work. A large carrier removed
from the display is not itself a decode improvement. Tests also cannot
characterize pre-ADC overload unless the simulation explicitly models it or
the input was recorded at a suitable earlier point.

These are research-grounded comparisons, not a claim that Runs 8 and 9 by
themselves establish general interference protection. Keep an untouched path
as a scientific control even if an automatic mode ultimately selects a
filtered path.
