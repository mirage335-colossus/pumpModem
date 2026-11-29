# Received-sample cancellation of Matrix FSK cover

At the shared 128-position geometry, 1 mW of FSK with a nominal +10 dB cover
goal in a 160 ms tone bin uses 1.34 W of integrated cover. In a recorded flat
fixture with Helper, the native receiver recovered 0/2 words with this cover
in its input and 2/2 with the modeled received cover removed. Both observer
statistics detected the overall beacon in all 32 draws and detected FSK
activity in zero of 32 draws for that waveform. These outcomes motivate
keeping the emitted waveform and testing a receiver-only improvement. The
observer counts are conditioned on the waveform, direct-path AWGN and the
detectors and exposure used. Nearby receiver lock, clicks, hiss and wanted
signal impairment have their own validation endpoints.
[Earlier matched fixture](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#earlier-calibrated-fixed-split-and-cover-checks) ·
[Helper power and spectrum](fsk-strong-helper-pilots.md) ·
[Cover and interference metrics](fsk-keyed-noise-cover.md)

## The cover as superimposed training

The keyed receiver can regenerate a broadband reference from the cover key,
nonce, waveform shape and configured public calendar. The received signal is
the sum of DATA, filtered and propagated cover, Helper leakage and ambient
noise. Estimate the effective cover response from those received samples,
including the unknown complex amplitude and waveform gain. Model-generated channel
truth and the actual propagated cover remain useful evaluator-only controls.
The public Helper tones can contribute independently measured frequency and
clock proposals. Coverage and uncertainty still matter, since two favorable
pilot frequencies can coexist with a deep null inside DATA.
[Matrix Helper limits](fsk-strong-helper-pilots.md#frequency-guidance-and-its-limits) ·
[Configured receiver boundary](Sol-6.2/receiver-architecture.md#waveform-and-receiver-boundary)

Superimposed training trades dedicated pilot time against interference between
the known sequence and DATA. Piqué Muntané and Fernández-Getino García optimize
LS averaging for a frequency-selective OFDM channel. The relevant inference
for Matrix is to check averaging span against path and Doppler behavior.
Keykhosravi and Bedeer use a time-varying basis expansion with superimposed
pilots in faster-than-Nyquist simulations. They compare a channel estimate
made once with estimates refined during data detection. Li and coauthors
measure joint iterative processing for static 2 GHz, 2×2 MIMO-OFDM with a
separate synchronization sequence. Their orthogonal pilot reference has about
a 1 dB block-error advantage in the reported matched over-the-air setup, and
the superimposed scheme offers 7.7% higher throughput. These different
endpoints motivate testing Matrix recovery, acquisition and complete service
independently. The published modulations, speeds and RF conditions differ
from the 3,200-sample/s Matrix fixture.
[Piqué Muntané and Fernández-Getino García, 2024](https://doi.org/10.1109/TVT.2024.3425573) ·
[Keykhosravi and Bedeer, 2025, author version](https://arxiv.org/abs/2503.17565) ·
[Li et al., 2025, author version §V](https://arxiv.org/html/2507.10074v1#S5)

Start with one complex coefficient on a flat path. Use finite supported
trials of delayed and fractional reference shapes where the path is unknown.
A short FIR or small delay and Doppler basis can represent a reflected ray
and a slowly changing direct path. Time resolution, estimated frequency,
sample clock, delay-state ambiguity and effective rank all affect the result.
Dense consecutive sample delays of a narrow shaped reference can be highly
correlated. Use a numerically stable factorization, a rank check or deliberate
regularization, backed by fixed holdout observations. Contiguous held-out
apertures separated enough for the shared filter response provide a more
demanding prediction check than alternating samples of the same narrowband
waveform. Keep cross-window phase and sample coordinates continuous. Qualify
larger geometries by complete receiver service, including unsuccessful fits,
waiting for sample support, and residual processing.
[HF delay and Doppler measurements and models](Sol-6.2/hf-channels.md) ·
[Native precision and channel isolation](../../docs/gpu-precision-controls.md#stage-boundaries-and-optional-matrix-processing)

## Suppression budget from the fixture

For 64 equal 160 ms tones in white complex noise, 26 dB block energy over
noise gives `26 − 10 log10(64) ≈ 7.94 dB` of tone-to-thermal-noise ratio per
aligned bin. Cover 10 dB above that tone is then 17.94 dB above thermal noise
in the bin. About 18 dB of cover suppression leaves residual cover comparable
to thermal noise and raises the noise floor by about 3 dB. About 23.81 dB of
suppression limits that increase to 1 dB if the residual adds independently,
since its power can be at most `10^(1/10) − 1 ≈ 0.2589` times the thermal
noise. These are flat, aligned power-budget references. Path-specific fades,
correlated residuals and tone-admission statistics require measured results.
The previous synthetic 10° phase-only subtraction error gives
`−10 log10(4 sin²(5°)) ≈ 15.17 dB` suppression. In the same model, a
phase error of around 3.70° meets the 1 dB budget by itself.
[Power and aperture definitions](fsk-radio-power-beacon.md#component-power-and-aperture) ·
[Native simulated receive scaling](../../_appraisal/algorithms-matrixModem/block-reception/block_reception.cpp)

For only a timing mismatch `δ` with the best complex coefficient, the
uncancelled fraction of cover power is `1 − |ρ(δ)|²`, where `ρ` is the
normalized Fourier transform of its power spectrum. Integrating the nominal
800 Hz flat band and 50 Hz raised-cosine voltage shoulders at both edges
gives 837.5 Hz of power-equivalent bandwidth and 241.93 Hz RMS frequency
spread about the band center. For this ideal continuous spectrum the loss
from a quarter-sample mismatch at 3,200 Hz limits suppression to 18.53 dB.
A whole sample limits it to 6.86 dB. The 1 dB budget permits about 0.136
sample or 42.48 µs of timing-only error. These calculations use the stationary
cover shape before burst taper, receive isolation, and propagation. A fit
that cancels only integer coordinate shifts leaves substantial cover under
fractional clock error. A constant gain also averages a rotating echo. Under
the simplified model of a single uniform rotation at 6.25 Hz, its best
constant fit over an aperture `T` leaves `1 − sinc²(6.25 T)` of the echo power.
Making this fraction small by shortening `T` alone gives few independent
reference observations. Use time-dependent coefficients or phase models
when their predictive evidence warrants the cost.
[Reference shape and finite taper](../../_appraisal/algorithms-matrixModem/detector-ui/noise-cover.cpp)

## Protecting DATA and physical quiet

A least-squares fit `Xĥ` to `y = Xh + s + w` on the same samples removes
`P_X s` along with `P_X w`, where `s` is the wanted DATA and `P_X` projects
onto the reference columns. Even an exact interference subspace can absorb
a wanted component. Under an ideal independent isotropic model, its expected
fraction is rank divided by effective observation dimension. Actual Matrix
tones and searched hypotheses can have persistent overlap with particular
reference columns. Record DATA loss and false admits while varying rank.
One alternative is to whiten and project both observations and candidate
templates against the cover subspace, retaining the projected noise model.
Testing the prediction on previously unseen samples can expose overfit or
wrong-key cancellation. It does not certify an unchanged DATA null.
[Scharf and Friedlander, 1994](https://doi.org/10.1109/78.301849) ·
[Native FSK false-admission budget](fsk-presence-calibration.md)

Predeclare trials that compare raw, receiver-estimated and supplied-channel
subtraction on the same samples. Record correct, wrong and absent words,
null admissions with cover only and thermal-only quiet, and actual simulated
cover suppression in the FSK aperture. Include wrong key, wrong nonce,
wrong calendar coordinates and unsupported search spans. Separate estimator
validation scores from oracle-only measurements of true residual cover and
wanted attenuation. A poor estimate can leave ordinary DATA scoring on the
observed signal. Calibrate the complete branch-selection rule before treating
its quiet error rate as established. A failed cover fit does not supply
evidence of physical absence. Continue to score quiet slots after the
actual propagated and receiver-filtered tail. A matched reference and
successful demodulation do not authenticate a message, and the laboratory
session input gives no evidence about live peer provisioning or replay safety.
[Physical completion](../../docs/robust-manual-capacity.md#physical-completion-and-security) ·
[Key and calendar separation](Sol-6.2/stream-keys-and-spectrum.md)

Digital subtraction applies after the radio's physical front end and before
the low-bit DATA input. Full-duplex cancellation studies independently show
that a strong known waveform can consume ADC range, induce clipping and
nonlinear distortion, and leave oscillator phase-noise residuals. Adaptation
in an RF lab reduced some nonlinear residuals in tested hardware. Those
results identify mechanisms to measure in Matrix, including independent
transmit and receive oscillators. A linear simulated cancellation result
supports further work at the sampled receiver boundary. It leaves hardware
range, model mismatch, full-band observer exposure and field interference
effects open.
[Korpi et al., ADC and linearity](https://arxiv.org/abs/1401.3538) ·
[Syrjälä et al., oscillator phase noise](https://arxiv.org/abs/1401.3521) ·
[Erdem et al., SDR and channel-emulator measurements](https://www.sciencedirect.com/science/article/abs/pii/S1874490718306591)
