# HF interference families: what automatic rejection can and cannot infer

28 December 2026 · literature follow-up · Matrix Modem FSK

This note supplements the [mitigation survey](Terra-6.1/02-mitigation-literature.md), [physical phenomena](Terra-6.1/01-phenomena.md), and [measurement evidence](Terra-6.1/07-measurement-evidence.md). It focuses on the requested swept whistles, mains-related harmonic/comb interference, lightning, impulsive noise, and ignition pulses. The cited evidence establishes plausible morphologies and some mitigation precedents; it does not qualify an automatic Matrix filter or provide a transferable weak-FSK sensitivity result.

## Evidence and transfer limits

* **HF background is mixed and time varying.** The current [ITU-R P.372-18 (September 2026)](https://www.itu.int/rec/R-REC-P.372-18-202609-I) is the current recommendation and source for environmental radio-noise models. The directly inspectable [P.372-17 text](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.372-17-202408-I%21%21PDF-E.pdf) states that lightning atmospheric noise is generally non-Gaussian and treats its amplitude probability distribution separately from mean power. Its reference antenna, geography/time averaging and bandwidth matter; an average noise curve is not an event waveform or per-capture classifier. Witvliet et al., [“Separation of Ambient Radio Noise and Radio Signals Received via Ionospheric Propagation”](https://research.utwente.nl/en/publications/separation-of-ambient-radio-noise-and-radio-signals-received-via-/), report HF ambient noise comprising impulsive lightning plus a background component resembling AWGN. That supports testing burst clustering and a continuous background separately, not assuming every lightning event is a sparse isolated impulse.
* **Whistles and swept emitters are tracks, not stationary notches.** The operational New Zealand whistler detector study [Collier et al. (2009)](https://agupubs.onlinelibrary.wiley.com/doi/full/10.1029/2008RS003957) describes typical VLF whistlers sweeping downward from roughly 10 kHz toward 1 kHz in about a second, and reports that high man-made noise affected one antenna channel enough that the detector used the other. This is natural VLF evidence, not a model of HF interference or audio-band Matrix whistles. Its useful transfer is methodological: detect a bounded time-frequency trajectory with scale/parameter uncertainty and competing clutter, rather than treating a moving line as a sequence of persistent stationary tones. A separate historical [75-baud HF chirp modem experiment](https://digilib.itb.ac.id/gdl/view_data/a-chirp-modem-incorporating-interference-excision) reports adaptive rejection over a 170 km skywave link. It shows that structured rejection has worked in one deliberately chirp-based modem; its waveform, detector and channel do not establish benefit for keyed multi-tone Matrix FSK.
* **Power-related interference can be comb-like without being an ideal fixed comb.** The [ITU-R SM.2155 HF man-made-noise measurement report](https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-SM.2155-2009-PDF-E.pdf) describes heterogeneous device emissions and measurement/site dependence. Fleming, Stott and Salter's [BBC HF power-line telecommunications field trial](https://downloads.bbc.co.uk/rd/pubs/whp/whp-pdf-files/WHP116.pdf) found substantial reception interference and substantial mitigation from transmitter-side spectrum notches in its tested outdoor setup; the authors also identify constraints that prevented a fully comparable assessment. A power-line-noise study in another band, [Gajda et al.](https://www.sciencedirect.com/science/article/abs/pii/S0926985103000417), found only 20–50% of measured noise energy in the regular mains-harmonic component, with amplitude/frequency variation over 5–10 s. It is not HF evidence, but is a useful counterexample to modeling all mains-associated noise as stable exact harmonics. Harmonic spacing, frequency drift, modulation, bursts and broadband residue should be varied independently. An apparent AM sideband pattern or dense comb is a hypothesis, not proof that every occupied Matrix tone is expendable.
* **Ignition pulses are measured HF interferers, but source labels do not supply a universal pulse model.** Egidi, Galliano and Nano's [1977 HF short-wave ignition study](https://trid.trb.org/View/79691) measured vehicles at relevant elevation angles for a fixed-service receiver scenario. A later [vehicle ignition-pulse study](https://www.hplpb.com.cn/en/article/doi/10.11884/HPLPB202032.190441) measured car and truck spectra and modeled propagation to a 10 m monopole; in that setup the truck emission was 14 dB above the car and raised the low-frequency noise floor by 1–2 dB at 30 m. These are scenario-specific radiated measurements, not baseband samples or a Matrix decoder trial. They justify pulse-train and front-end-blocker cases, including repetition/jitter and recovery tails, while keeping source distance, antenna and receiver linearity explicit.

## Design and test implications

1. Keep a matched untouched branch/control and make candidate handling morphology-specific: drifting-track evidence for swept energy; per-line or grouped evidence for combs; robust time-domain reliability for bursts; and a separate background/noise estimate. A detector may share prepared evidence across hypotheses, but its state, warm-up, expiry, and reset behavior must be causal and bounded.
2. Test mixtures, not only isolated exemplars: each family alone and in combinations, with interference-to-wanted power referenced before receiver filtering; sweep frequency/bin alignment, drift rate, line count/spacing, duty cycle, amplitude, pulse width/repetition, wanted-tone collision, and short/long wanted holds. Include low-SNR wanted FSK with the same noise/fade/clock/calendar in treated and control trials.
3. Measure probability of correct reception, missed valid words, wrong-word admission and false physical completion at controlled thresholds. Removed or downweighted observations are erasures/reduced reliability; they cannot count as quiet evidence. Include transition/gap/retune and clean/no-message controls. A cleaner spectrogram or lower residual power is not a reception result.
4. Separate recoverable post-capture contamination from analog overload, clipping or AGC recovery. Software injection after capture does not validate pre-ADC behavior. Include modeled front-end effects only as explicitly labeled cases, and report when a captured waveform has already lost information.

The combined evidence supports pursuing automatic rejection as a portfolio with uncertainty and damage accounting. It does not support a blanket comb/whistle/impulse classifier that always suppresses, a single pulse distribution, or a sensitivity guarantee. Existing local replay evidence includes both recoveries and regressions; any candidate needs fresh low-SNR, per-family and mixed-family matched trials plus complete-receiver cost measurements.

## Implementation cross-check

[Khan and Aguado, ION GNSS+ 2024](https://www.ion.org/publications/abstract.cfm?articleID=19819)
distinguish periodic interference from moving frequency-modulated interference.
The [multiple-notch study in *Applied Sciences* 11, 1331](https://doi.org/10.3390/app11031331)
also gives a useful comparison for the cost of removing multiple spectral lines.
The navigation waveforms differ from Matrix. These papers motivate separate
measurement intervals and testing for wanted-signal loss. They supply no
Matrix detection thresholds. The [Linrad blanker discussion](https://www.sm5bsz.com/linuxdsp/blanker/fp/fpblank.htm)
identifies keying clicks from blanking strong carriers. This motivated applying
a bounded limiter to residual energy after narrow rejection.

For a locally linear chirp with slope `a` Hz/s, motion during a transform of
duration `T` is `|a|T` Hz, or `|a|T²` bins. For 64 ms, one bin of motion
corresponds to about 244 Hz/s. For 8 ms it is about 15,625 Hz/s. This is
a theoretical scale for localization, independent of SNR. The shorter
transform alone has coarse bins. Phase advance between neighbouring
transforms refines the center, subject to coherent motion and wrapping.
This motivates a short estimator driving a continuous blocker rather than
subtracting an entire predicted frame. A 256 ms stationary view gives
3.90625 Hz bins for closely spaced lines at 8 kHz.

The [receiver trials](../../docs/validation.md#additional-interference-families)
found a non-additive failure. A 50-bit page survived a comb alone and
ignition alone, then failed with both. Removing detected excess from the
next detector inputs alone did not fix it. Correcting the internal filter
states as well recovered the page. The calculation uses the instantaneous
gain of a mixed double blocker. For per-section gain `g` and output mix
`m`, the derivative of its output with respect to the current sample is
`1 + m(g² − 1)`. With coefficients held for this sample, propagate the
estimated excess backwards through the cascade using that factor. Subtract
the corresponding input, first-section and second-section excesses from
the saved histories. This avoids fitting a tick as a lasting change to the
line. It does not reconstruct missing DATA or undo analog front-end damage.

The longer-aperture alternative (512 ms, same confirmation logic) lost
the interrupted AM trial. More frequency resolution alone did not resolve
the timing and near-coincidence trade-off. Revisit it for slower signals
with independent support for neighbouring sidebands. A permissive sweep
trigger also degraded a recorded New Mexico satellite background. Requiring
travel across the predicted error interval restored the earlier result.
