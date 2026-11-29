# Matrix FSK reception through diffuse HF cover

Direct reception uses the key to choose each candidate word's FSK bins. The
receiver can sum normalized tone energies across the word, or use the keyed
transmit phases in short coherent groups. Both operations work on the received
data band with cover present. A cover-subtraction receiver additionally needs a
prediction of how the transmitted reference arrived. The earlier cancellation
experiment used a flat path and two-ray fixtures. It recovered 12/12 words on each
of Flat and Moderate HF and 5/12 on Stressed HF at its +10 dB cover setting.
Those results apply to its configured calendar, path generator and sample-level
model. [Earlier cancellation checks](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#keyed-cancellation-checks) ·
[Cover channel estimation](fsk-cover-channel-estimation.md)

## Diffuse paths and coherent support

The Watterson model represents resolvable ionospheric modes as delayed copies of
the signal with continuous random complex gains. An individual tap can contain
two Doppler-shifted Gaussian scattering components. The simplified single-Gaussian
profile gives each tap its own stationary, zero-mean circular Gaussian process,
so the envelope of each tap is Rayleigh. ITU-R F.1487 describes its use in 3 kHz HF
channels, lists larger-band limitations, and gives reference profiles for
comparative tests. Examples from Annex 3 are midlatitude Moderate at 1 ms and
0.5 Hz, midlatitude Disturbed at 2 ms and 1 Hz, low-latitude Disturbed at 6 ms and
10 Hz, and high-latitude Disturbed at 7 ms and 30 Hz. The delays are differential
and the widths are the per-tap Doppler power spectrum's full `2σ` spread. A common
oscillator offset is a separate variable. A flat channel and deterministic two-ray
case give useful controls for this continuously evolving channel. The stationary
model represents one controlled interval. Field variation merits separate measured
examples. [ITU-R F.1487, Annexes 1–3](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf) ·
[Watterson, Juroshek and Bensema, 1970](https://doi.org/10.1109/TCOM.1970.1090438) ·
[Vogler and Hoffmeyer, NTIA Report 90-255](https://its.ntia.gov/umbraco/surface/download/publication?reportNumber=90-255_ocr.pdf) ·
[Maintained native HF profile](../../docs/channel-models.md#midlatitude-moderate-hf)

For a Gaussian Doppler PSD with RMS width `σ`, the same-frequency normalized
complex tap correlation after time `t` is `exp(−2π²σ²t²)`. Across one 160 ms slot
it is 0.969 at 0.5 Hz full width, 0.881 at 1 Hz, and `3.26×10⁻⁶` at 10 Hz.
Frequency hopping also changes the channel phase. For two independent, equal-power
taps separated by `τ`, the magnitude of the simultaneous normalized complex
frequency correlation is `|cos(πΔfτ)|` for tone separation `Δf`. At 1 ms it reaches
zero at 500 Hz inside the nominal 800 Hz shared DATA allocation. Its square is
the normalized correlation of received powers in this model. A key can undo
transmitted phase choices. Common frequency and timing estimates can undo common
offsets. Useful coherent cross-terms between hopped tones still depend on the
local channel's frequency and time correlation. At wide Doppler spreads there
can also be significant power outside the nominal 6.25 Hz tone bin and variation
inside a single 160 ms projection. These are separate from phase loss across
slots and motivate comparing energy apertures as well as coherent widths.
[Bello's time-varying channel formulation, 1963](https://doi.org/10.1109/TCOM.1963.1088793) ·
[Native selective-path check](../../docs/channel-models.md#midlatitude-moderate-hf) ·
[HF fading bounds and apertures](Sol-6.2/fading-limit-and-mfsk-alternatives.md)

Recent field results qualify the scope of the Gaussian profiles. A 2026 analysis of
one 10 MHz WWV link found different long-term Doppler-residual distributions by
day and night. That statistic follows a received carrier over an extended
record. A 2026 Alaska sounding experiment instead used GPS-disciplined coded
dual-frequency beacons and correlated known sequences to distinguish delays and
Doppler. These are different observations from a modem's per-tap Doppler PSD
over a word and from predicting the complete received cover waveform. Together
they support testing multiple delay and Doppler conditions and keeping claims
about cover reconstruction conditioned on the observed path. Strong known cover
can supply training, as work on superimposed pilots shows. Diffuse propagation
increases the required channel estimation support and prediction accuracy, and
the earlier Matrix fit remains one sparse-path proof of principle.
[Fernandes et al., 2026](https://doi.org/10.3389/fspas.2026.1713968) ·
[Aricoche et al., 2026](https://doi.org/10.3389/fspas.2026.1848834) ·
[Keykhosravi and Bedeer, 2025](https://arxiv.org/abs/2503.17565) ·
[Matrix prediction error bounds](fsk-cover-channel-estimation.md#suppression-budget-from-the-fixture)

## Cover power and available evidence

The power-equivalent bandwidth of the 128-position cover shape is approximately
837.5 Hz. This is its 800 Hz flat region plus two 50 Hz raised-cosine voltage
transitions whose average power gain is `3/8`. A rectangular 160 ms complex
projection has equivalent noise bandwidth `1/T = 6.25 Hz`. For a bin in the flat
region and an aligned tone, local cover power is approximately `P_cover ×
6.25/837.5`. Thus if the control `c` is cover relative to FSK in one nominal bin,
the total cover-to-tone power ratio is about `134 × 10^(c/10)`. At +10 dB that is
1,340 times the FSK power, or 1.34 W of integrated cover for 1 mW of FSK. A raw
power fraction or ratio over the entire band is a different control. A five-bin
energy aperture integrates a wider disturbance bandwidth and may recover spread
signal energy. Measure both effects on the detector's actual weighted apertures.
[Cover geometry and power definitions](fsk-radio-power-beacon.md#component-power-and-aperture) ·
[Sampled cover shape](../../_appraisal/algorithms-matrixModem/detector-ui/noise-cover.cpp)

For comparison, take 64 equal aligned slots, locally flat gain shared by the
tone and cover, and independent Gaussian disturbance in the projections. With
thermal-only block `E/N₀ = 26 dB`, the per-slot thermal-to-tone power ratio is
`64 / 10^(26/10) ≈ 0.161`. The ideal coherent sum has effective block ratio
`64 / (0.161 + 10^(c/10))` with cover. This small model converts a bin-level
setting into an available-energy scale. Actual frequency selectivity, time
evolution, estimator losses and detector search alter the observed result.

| Cover relative to FSK in one bin | Integrated cover at 1 mW FSK | Ideal effective block ratio at 26 dB thermal-only |
| --- | ---: | ---: |
| Off | 0 mW | 26.00 dB |
| −10 dB | 13.4 mW | 23.90 dB |
| −7.5 dB | 23.8 mW | 22.76 dB |
| −5 dB | 42.4 mW | 21.28 dB |
| 0 dB | 134 mW | 17.41 dB |
| +5 dB | 424 mW | 12.85 dB |
| +10 dB | 1,340 mW | 7.99 dB |

In this matched-bin model, +10 dB cover caps the effective block ratio at
8.06 dB even with negligible thermal noise. Compare the earlier 11.68 dB
known-phase AWGN finite-energy converse for ten bits at 1% error. That
comparison explains why raising the desired link level alone may plateau when
uncancelled Gaussian cover grows with it. It applies to the stated independent
matched disturbance and ideal coherent energy budget. Real cover covariance,
receiver-side structure or altered airtime and waveforms change the problem.
[Matrix coding and energy bounds](fsk-coding-gain.md) ·
[Polyanskiy, Poor and Verdú, 2011](https://people.lids.mit.edu/yp/homepage/data/journal_eneff.pdf)

## Two direct receiver branches

For a selected bin with unknown independent circular Gaussian signal gain and
known disturbance variance `v`, the energy `|z|²/v` is a sufficient score input.
For signal variance `a`, the log-likelihood contribution is
`a|z|²/[v(v+a)] − log(1+a/v)`. Equal signal and noise variances across slots
give a monotone summed-energy score. Unequal noise and fades favor normalized
or weighted evidence. At small per-slot ratio `γ`, the separation between
one known pattern and noise grows roughly as `γ√N` over `N` independent
energy contributions, before a word or timing search. Ideal phase-aligned
combining gives `Nγ` output power SNR. At +10 dB cover, `γ ≤ 0.1` in the local
model, so 64 independent energy slots give about 0.8 standard deviations of
mean separation for that single-pattern test. Correlated bins and candidate
positions, quantization and competing words affect the actual score and cutoff.
[Guillén i Fàbregas and Grant, 2007](https://guillen-it.github.io/files/journals/paper_fsk_final.pdf) ·
[Gómez-Vilardebó et al., 2024](https://ieeexplore.ieee.org/abstract/document/10436069) ·
[Prior Matrix codeword comparisons](fsk-coding-gain.md#equal-resource-comparison-on-the-native-hf-codebook)

Partial coherence preserves cross-terms where their phases are useful. For a
zero-mean Gaussian signal with correlated gain, a known-covariance detector
compares the observation covariances `C₀` and `C₁`. Its quadratic term is
`zᴴ(C₀⁻¹ − C₁⁻¹)z` with a log-determinant correction. Diagonal forms reduce
to weighted energy. A rank-one coherent contribution reduces to the squared
magnitude of a weighted complex projection. Grouped complex sums whose powers
are added across independent groups approximate an intermediate case. The
existing native Matrix coherent bank already adds complex bins in widths from
2 to 64 slots after keyed phase and timing/rotation hypotheses, and combines
the energies of those groups. The native energy bank sums normalized selected
one- or five-bin evidence across all slots. Test both complete banks on the same
received samples. Published soft FSK metrics under common Doppler uncertainty
and simulated noncoherent FSK under solar scintillation offer useful tests of
these principles. Their different propagation, codes and rates leave Matrix
performance to its own measurements. [Native receiver source](../../_appraisal/algorithms-matrixModem/block-reception/block_reception.cpp) ·
[Scharf and Friedlander, 1994](https://doi.org/10.1109/78.301849) ·
[Zeqaj et al., 2026, § 5.3](https://doi.org/10.1029/2025RS008358)

## Reading a paired sweep

Hold the FSK power, keyed schedule, channel and disturbance draws paired across
cover levels where possible. Record realized pilot, cover and FSK powers because
the composite peak budget changes available Helper power. Preserve delay tails,
continuous path states and scored quiet slots. Compare banks with the same
complete hypothesis search. Calibrate each bank's maximum after all its word,
aperture, timing and rotation hypotheses. For a joint policy, calibrate its
complete outcome or allocate an aggregate false-admission budget across the
banks. Use independent calibration and holdout data and separate the outcomes
for physical quiet and for Helper plus cover with no FSK. Record live-link questions like
acquisition, track errors and input backlog as independent from fixed-calendar
replay results. [Matrix presence and closure calibration](fsk-presence-calibration.md) ·
[Shared physical completion contract](../../docs/robust-manual-capacity.md#physical-completion-and-security)

Useful measurements pair correct DATA recovery with observer activity scores.
Use Helper plus cover as the matched no-FSK observer background and report
its level, path, elapsed observation, chosen statistics and false-alarm counts.
An observer can see the beacon as a whole even when it rarely recognizes FSK
activity inside it. Energy and tone observers address these particular detection
tasks. A different broadband, cyclostationary or longer-exposure observer can
have different sensitivity. Nearby radio lock, clicks, hiss, AGC changes and
degradation to a wanted signal need explicit interference measurements on
representative receivers. Treat a useful cover level as one that meets both the
intended receiver's reliability requirement and the defined observer or
interference objective under the stated conditions.
[Observer model limitations](Sol-6.2/observer-models-review.md) ·
[Observer and perceived-interference distinctions](fsk-keyed-noise-cover.md#distinct-goals)

The native diffuse comparison found higher recovery with tone energy than
with the current partial-coherent search at the tested levels. Its fresh
whole-burst-calibrated fixtures found −7.5 dB per bin to be a better
reception/activity tradeoff than −10 or −5 dB among the three tested settings,
under their two midlatitude profiles, configured calendar and observer model.
The +10 dB sweep had zero correct words with either branch. The results
support direct reception as the prototype path under these profiles. In a
near-static diffuse control at 0.001 Hz width, zero excess delay and 14 dB
nominal block E/N₀, the short native check recovered a word on the coherent
branch alone. Diffuse propagation by itself does not determine which
combiner is stronger. Channel-informed weighting remains open. A separate
fixed-waveform stress check at 62 dB nominal block E/N₀ gave full activity
detection by both direct-path observer scores at −10, −7.5 and −5 dB/bin.
Reduced detection at 26 dB alone provides little evidence for concealment
from a strong observer.
[Native comparison and test scope](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#direct-fsk-under-diffuse-hf-fading)
· [Sensitivity audit, copy scaling and milliwatt HF link budgets](fsk-weak-link-sensitivity.md)
