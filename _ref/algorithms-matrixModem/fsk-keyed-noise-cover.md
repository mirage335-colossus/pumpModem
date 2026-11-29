# Keyed noise cover for Matrix FSK

The later operating requirement receives DATA with cover present in the noisy
composite, using tone energy, statistical combining and coherent evidence where
supported. Exact or estimated cover subtraction below remains a diagnostic
comparison with its stated channel-information assumptions. Optional cover serves
diagnostics and Low-Perception-of-Interference, with successful unassisted DATA
reception taking priority over any requested cover level. Absolute power, ratios
to FSK and observer-bin goals now have separate controls. The original
total-power fraction `α` below retains its stated denominator. [Current cover
requirements](../../_appraisal/matrixModem-FSK.md#optional-transmitted-noise)
· [Power-control definitions](fsk-radio-power-beacon.md#component-power-and-aperture)
· [Diffuse direct reception](fsk-diffuse-cover.md)

The bounded C++ simulation and its verification are described in the
[detector prototype](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#keyed-noise-cover-experiment).
This note evaluates the new idea of transmitting a cryptographically keyed, noise-like
cover signal across the FSK band while retaining keyed recovery of the data tones. It
reconciles that idea with the earlier observer and visible-signal studies. Findings
below are conditional on the stated model. An observer's ROC and an adjacent
receiver's response require measurements on matched waveforms.

## Distinct goals

- **Low probability of intercept (LPI)** asks whether an observer can decide that a
  transmission is present. Report detection probability `P_D` against false-alarm
  probability `P_FA`, under a stated band, observation horizon, propagation path,
  noise/background model, receiver model, and knowledge of schedule and key. The
  conventional detection-error measure is `P_FA + P_MD`, with
  `P_MD = 1 - P_D`. Each result applies to the detector and operating point measured.
- **Low perception of interference (LPII)** asks whether other receivers or listeners
  experience objectionable effects. Measure false lock, squelch/keying, decoded false
  activity, audible clicks/hiss, and interference to wanted signals at the intended
  receiver and representative nearby receivers. A spectrum plot measures signal
  features. Audio output and receiver behavior need their own observations.
- **Keyed message delivery** asks whether the intended Matrix receiver recovers the
  correct word, rejects wrong words and meets its quiet false-admission target. This
  remains a separate endpoint from both observer detection and perceived interference.

Matrix's earlier observer calculations assume an idealized energy observer with a
specified false-alarm rate and listening interval. The subsequent same-sample
waterfall study measures visibility and decoding. Both establish baselines for
their uncovered waveforms under the recorded observer assumptions. [Existing concealment calculation](fsk-design-study.md#11-concealment) ·
[Visible-signal recovery](fsk-visible-signal-recovery.md) ·
[Observer-screen assumptions](../../_appraisal/algorithms-matrixModem/observer-screen/README.md)

## First-order fixed-power limit

Let `P` be total in-band transmit power during the active interval, `α` the fraction
assigned to independent noise-like cover, `1−α` the fraction assigned to the active
tone, `B` the flat cover bandwidth in hertz, and `T` the rectangular tone observation
time in seconds. Under an ideal white cover with flat PSD `αP/B`, a coherent tone
observed in its matched `1/T` bin has approximate tone-to-cover power ratio

```text
S_tone / S_cover-bin = ((1 - α) P) / (α P / (B T)) = ((1 - α) / α) B T.
```

This is a single-bin ratio, before adding receiver/ambient noise, window loss,
frequency error, channel spread, spectral leakage, and detector search penalties. For
the current HF reference `T = 0.160 s`, `B = 2,200 Hz`, and `α = 0.5`, `BT = 352`
and the ideal tone is **25.46 dB above the cover in its matched bin**. At `B =
2,800 Hz`, `BT = 448` and it is **26.51 dB above cover**. An aligned tone stays prominent
at the modem's resolution. Observer `P_D` depends on the detector, noise and geometry. Increasing `α` lowers this
peak, but also lowers data-tone power. Longer coherent tones increase `BT` and can
make the peak easier for an observer to integrate.

With total in-band power held fixed, tone energy falls by factor `1−α`. At `α=0.5`
the ideal keyed detector pays **3.01 dB** in tone energy even if it can remove the
cover perfectly. With tone power held equal to the no-cover baseline, adding
cover raises radiated power by `1/(1−α)`. At `α=0.5` this is a 3.01 dB
increase. State which comparison is used. At the receiver, thermal/background noise
also contributes to the matched-bin denominator, so plot and report cover PSD,
ambient-plus-receiver noise PSD, and tone-bin power separately.

## Keyed subtraction

If transmitted samples are `x = s + n_k`, the receiver sees `y = H(s+n_k)+w`,
where `H` includes the propagation/channel and front-end response, `n_k` is the keyed
cover, and `w` is ambient and receiver noise. A receiver that knows `k` can subtract
`H n_k` only to the extent it knows or estimates the channel, timing, carrier offset,
filter response, and sample clock. Ideal exact cancellation leaves `H s + w` with
the reduced payload power from the fixed-power split. Model mismatch
leaves a residual, which can be colored and correlated with the data statistic.
Multipath, drift, fading, clipping, quantization, and a band-edge response can all
make cancellation imperfect. Propagate the regenerated cover through the receive
path before subtracting it.

A pseudorandom generator with a secret seed can make cover reproducible to the keyed
receiver. Computational indistinguishability depends on the generator, seed secrecy,
freshness, and an observer's computational model. Use a fresh temporary lab key
independent of the payload and waveform keys. Reserve deterministic experiment
seeds for controlled fixtures. A keyed cover can itself provide a correlation feature to an observer who
learns or reuses its seed.

Exact subtraction in the prototype is supplied the actual additive component,
including the joint gain from its finite-burst power normalization. The key and
public shaping specify the cover sequence, while that joint gain also depends on
the tone–cover cross term. An operational receiver would need an estimate of the
effective cover gain. A flat 10° phase estimation error leaves
`4 sin²(5°) ≈ 0.0304` of its power, or roughly −15.2 dB relative to the cover,
before residual effects from time, frequency or path-selective mismatch.

## Observer implications and literature

The classic AWGN square-root law bounds covert information in a specific asymptotic
model with a passive warden and fixed noise assumptions. Matrix uses finite
blocks and a distinct signal family. [Bash, Goeckel & Towsley, “Square Root Law for Communication with Low
Probability of Detection on AWGN Channels” (ISIT 2012)](https://doi.org/10.1109/ISIT.2012.6284228) ·
[Zhang, Bloch, Bakshi & Jaggi, “Undetectable Radios: Covert Communication under Spectral Mask
Constraints”](https://arxiv.org/abs/2001.01201)

Gaussian signaling is optimal for one commonly used KL-divergence covertness
constraint, while the result changes for the reverse KL constraint. This motivates testing
Gaussian-like cover for the chosen observer and interference objectives.
[Yan et al., “Gaussian Signalling for Covert Communications” (2019)](https://doi.org/10.1109/TWC.2019.2915305)

A peak-amplitude constraint changes the signaling problem. A 2024 analysis
derives an optimum discrete in amplitude for its model with bounded magnitude.
The Matrix comparison fixes mean composite power in a linear model. Its crest
factor matters if a physical transmitter needs backoff to preserve the spectrum.
[“Optimal Signaling for Covert Communications Under Peak Power Constraint” (2024)](https://ieeexplore.ieee.org/abstract/document/10510334)

Energy-detection gains attributed to noise-power uncertainty need careful treatment.
Noise uncertainty can create an SNR wall for a radiometer. A 2024 analysis shows
that a correlation detector for a multi-antenna
warden recovers the square-root scaling despite noise uncertainty. For Matrix,
frequency-bin peaks, time-frequency sparsity, the coded schedule, cyclostationary or
transient features, known public timing, and multiple antennas are additional
observer hypotheses. Evaluate them at matched `P_FA` and fresh noise/background
holdouts under the same false-alarm budget.
[Tandra & Sahai, “SNR Walls for Signal Detection” (2008)](https://doi.org/10.1109/JSTSP.2007.914879) ·
[Chen et al., “Covert Communication Based on Noise Uncertainty Against
Multi-Antenna Detection” (2024)](https://doi.org/10.1109/LWC.2023.3323764)

At fixed transmit power, a broad radiometer sees nearly equal expected power
from uncovered and covered active bursts. Both can be distinguished from the
inactive background. A frequency-selective observer can use the surviving peaks. Unknown ambient PSD and
fading alter these outcomes. Compare at least: known/public schedule, unknown
schedule with known waveform family, and key-unknown observers using energy,
peak/feature, and a calibrated likelihood or strong benchmark. Report each ROC and
the best supported observer, with its scope.

## Band shape, emissions, and interference

Use a flat in-band target only across the declared FSK tones, with a smoothly rolled
off skirt. Generate and measure the combined tone-plus-cover waveform after the same
windowing, modulation, DAC/audio path, and channel model used by the modem. The FSK
draft's 2.8 kHz and 26 dB out-of-band target has a separate measurement-bandwidth,
reference-power, and averaging definition. Include the noise skirt in that test.
Measure occupied bandwidth and the pointwise limit independently of the
nominal tone-grid width. [FSK bandwidth and mask reconciliation](fsk-reconciliation.md#operating-assumptions) ·
[FSK hop and attenuation target](../../_appraisal/matrixModem-FSK.md#reading-the-transmit-format)

Cover may reduce contrast of data tones for a receiver that uses an unkeyed
peak/lock detector, but it raises the energy floor and is additional in-band
interference to every receiver that does not know the key. Whether this avoids
false-lock transients or instead causes squelch changes, clicks, AGC movement, or
audible hiss depends on the receiver and the onset/offset envelope. Measure
continuous captured samples through representative receivers, including silent
baseline, ordinary FSK, cover-only, and combined cover-plus-FSK conditions at matched
received power. Include frequency and level sweeps, start/stop behavior, realistic
backgrounds, neighboring wanted signals, false locks, and auditory assessment. Use the measured receiver and listener outcomes to assess whether the cover
makes interference less objectionable.

## Minimum qualification for the experimental control

Expose a clear **Off / keyed noise cover** setting and the cover-power fraction
`α`. Label numeric bounds with their measurement conditions. Keep the requested
transmission-path source spectrum visible beside the actual receiver FFT/DFT view.
For each replay, show the cover PSD/noise floor, the active tone, the keyed receiver's
tone and coherent scores, estimated cancellation residual, and the channel/clock/noise
configuration used. During real-time transmission, show the transmitted composite
signal and the receiver's expected response. Accelerated simulation uses the same
native receiver and replays the captured detector output. Keep its key in protected
test state. The waterfall scale uses a fixed ambient noise reference.

Use paired random realizations and frozen settings to compare no-cover and cover at
the same total power. Separately run equal tone-power tests to expose the cost of
added radiated power. Record:

1. Correct, wrong, and missed words, quiet false admissions, cancellation residual,
   and complete receiver throughput and workspace on representative drift, spread,
   clock, band-edge, fading, and noise cases.
2. Observer ROCs over declared observation horizons and receiver assumptions, with
   fresh null/active holdouts, plus the exact band and key/schedule knowledge given
   to each observer.
3. Nearby/target receiver false-lock, click, hiss, and wanted-signal degradation
   results. Treat these as separate physical/perception outcomes.

The native coded word is the delivery endpoint. Report observer presence alarms
and recovered words independently. Match and identify the key, seed, waveform,
detector and noise inputs across simulation comparisons. Maintain the existing receiver's noise, interference, false-admission,
and complete-work constraints. Existing research shows that frequency structure
and the receiver's full admission rule can dominate a simple peak view. Include
those adverse cases in qualification. [Receiver presence calibration](fsk-presence-calibration.md) ·
[Interference and search findings](fsk-visible-signal-recovery.md)
