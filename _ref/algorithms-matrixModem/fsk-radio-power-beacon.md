# Radio-referenced Matrix FSK cover and Helper beacon

This note extends the fixed-total-power [keyed cover experiment](fsk-keyed-noise-cover.md)
to independently specified FSK, cover and Helper powers. The transmit power
reference is the radio output connector. The observer and receiver each have
their own received power, noise bandwidth and path.

The Helper geometry and guard figures here describe the earlier fixed-split
experiment. Its component-resolved successor is documented in
[Strong Helper pilots and independent auxiliary power](fsk-strong-helper-pilots.md).

## Component power and aperture

Let `P_FSK` be the active-burst mean power of the FSK component alone. The
waveform has one active tone per slot, and its shaping and edge taper enter
the sampled burst mean. Slots without FSK carry zero FSK power while retaining
the configured `P_FSK` reference for cover sizing. `P_cover` is the power
integrated across the complete shaped cover spectrum. Use these definitions
for the three controls.

| Cover control | Resolution |
| --- | --- |
| Absolute | Set `P_cover` directly in W, mW or dBm. `1 nW = 10⁻⁶ mW = −60 dBm`. Zero cover corresponds to `−∞ dBm`. |
| Relative to FSK | Set `P_cover = r P_FSK`. Values of 25%, 50% and 75% of FSK correspond to 20%, 33⅓% and 42.86% of the tone-plus-cover component-power sum. |
| Observer-bin cover goal | Set the desired cover power **above the tone** in the declared aperture. Derive integrated cover power from its effective spectral width and the aperture's equivalent noise bandwidth. |

With cover filter amplitude `G(f)` and unity peak gain, the power-equivalent
spectral width is `Bcover = ∫ |G(f)|² df`. The mean-square gain in a
raised-cosine amplitude skirt is `3/8`. The 160 ms rectangular matched aperture
has 6.25 Hz equivalent noise bandwidth. Writing `N_eq = Bcover / 6.25 Hz`, it
sees approximately `1/N_eq` of the integrated cover in a flat-passband bin.
With a positive goal `GdB` meaning cover above tone in that bin,
`P_cover/P_FSK ≈ N_eq × 10^(GdB/10)`.

| Configuration | Flat width and skirt per side | `Bcover` | `N_eq` | Cover at +10 dB per 1 mW of FSK |
| --- | ---: | ---: | ---: | ---: |
| Helper off | 2,200 Hz + 200 Hz | 2,350 Hz | 376 | 3.76 W |
| Shared Helper, 128 positions | 800 Hz + 50 Hz | 837.5 Hz | 134 | 1.34 W |
| Shared Helper, 64 positions | 400 Hz + 50 Hz | 437.5 Hz | 70 | 0.70 W |
| Shared Helper, 32 positions | 200 Hz + 50 Hz | 237.5 Hz | 38 | 0.38 W |
| Shared Helper, 16 positions | 100 Hz + 50 Hz | 137.5 Hz | 22 | 0.22 W |

The earlier 3.52 W example uses an ideal flat 2,200 Hz rectangular spectrum.
Putting 10 dB more *integrated* power into the cover leaves the resolved tone
about 15.75 dB above cover in the wide setting or 11.27 dB above in the narrow
setting. At 25%, 50% and 75% of FSK, the ideal matched-bin tone stands 31.77,
28.76 and 27.00 dB above cover in the wide setting and 27.29, 24.28 and
22.52 dB above in the narrow setting. These approximations use the local PSD
across the aperture response. A band-edge bin, a different window or an
off-bin tone requires integrating the aperture response against the actual
cover PSD and using the measured tone projection. The observer-bin goal
characterizes a power ratio under specified conditions. Ambient noise,
observer detection probability and perceived
interference are distinct measured outcomes.
[Prototype filter](../../_appraisal/algorithms-matrixModem/detector-ui/noise-cover.cpp) · [Prior normalization and receiver limits](fsk-keyed-noise-cover.md#first-order-fixed-power-limit)

An ideal 64-tone coherent sum adds `10 log10(64) ≈ 18.06 dB` relative to one
equal-power slot with independent projected noise. With cover 10 dB above the
tone in each slot, that simple sum gives about 8.06 dB signal-to-cover power.
The actual receiver selects among codewords, timing, phase and coherence
windows, with a calibrated false-admission criterion and a per-tone fallback.
Fading, phase error, unequal slots and search can make the ideal sum optimistic.
Prioritize measured correct, wrong and absent outcomes from the native detector,
including its performance with supplied subtraction and with channel mismatch.
[Receiver calibration](fsk-presence-calibration.md) · [Coherence limits](Sol-6.2/fading-limit-and-mfsk-alternatives.md)

## Radio reference, peaks and the converter floor

Calibrate a single-tone reference at the output connector with the intended
radio mode, filter, gain, drive and load. In a linear, flat example, a
unit-magnitude analytic sample represents a single-tone output of `P_ref`, and
the modeled peak envelope power is `P_ref max |x[n]|²`. Report the average
and peak of the **summed** waveform. Its finite-duration mean also contains
component cross terms, so the sum of component means is a planning budget.
Retain output headroom for peaks between samples and for the RF chain's
response. Mean power and peak envelope power use different averaging
intervals. A constant single carrier has equal mean power and PEP. Multiple
carriers and noise can raise peaks materially. [ITU Radio Regulations, 2024, arts. 1.156–1.159](https://search.itu.int/history/HistoryDigitalCollectionDocLibrary/1.49.48.en.101.pdf)

On one shared radio, setting Helper's mean power to the full single-tone
reference already consumes the whole nominal mean budget. Any simultaneous
positive FSK or cover allocation raises the nominal mean above it. Helper
alone also has an envelope peak above its mean when its tones add
constructively. Using the canonical steady relative powers `0/−3/−9 dB`, the
three-tone fully constructive ungated peak is 4.17 dB above their component
sum. Metadata and amplitude gates change the actual peak and mean, which
should be measured from the generated samples. Preserve the requested powers
and flag an unsupported output budget. Backoff, scheduling in separate time
slots, or a separately calibrated transmitter require explicit configuration
because they alter the power or waveform. [Native Helper power definitions](../../include/datapump/helper_carrier.hpp) · [Peak-power signaling analysis, 2024](https://ieeexplore.ieee.org/abstract/document/10510334)

At a 100 W reference, a 1 nW target is −110 dBc integrated across the cover,
so the requested RMS voltage ratio is about `3.16 × 10⁻⁶`. As an illustration,
an ideal 16-bit full-scale sine with white quantization error across the
24 kHz Nyquist band of a 48 kHz real DAC has about 98.1 dB integrated SQNR.
Restricting white error to 2,350 Hz gives about 108.2 dB of SQNR, placing the
illustrative error above 1 nW at a 100 W reference. At 837.5 Hz it gives about
112.7 dB and the illustrative error is below 1 nW.
An actual converter can have nonwhite quantization error, analog noise, dither
and frequency-dependent spurs. Full-output Helper can also change the radio's
gain, compression and intermodulation. To determine whether the 1 nW setting is
swamped, measure output PSD with cover toggled and the same Helper, gain,
drive and load. Use the declared noise bandwidth and measure spurs separately.
[Analog Devices converter quantization and DAC SFDR](https://www.analog.com/en/resources/analog-dialogue/articles/mixed-signal-components-for-digital-communications-systems-part-v.html)

### Helper-off power and PEP

With Helper off, both requested component powers are independent of the
available radio reference. Use `P_mW = 1000 P_W = 10^(P_dBm/10)` for a positive
power. Let `s[n]` and `v[n]` be the shaped FSK and transmitted noise with unit
mean power over the active burst. Construct the composite at the radio output
reference plane in units of `√mW`.

```text
x[n] = sqrt(P_FSK) s[n] + sqrt(P_cover) v[n]
PEP_model = max |x_reconstructed|²
unit_peak_drive[n] = x[n] / sqrt(PEP_model)
peak_drive_at_P_ref = sqrt(PEP_model / P_ref)
```

For example, 2 mW FSK and 0.5 mW integrated noise require half the FSK RMS
amplitude in the noise component. Their PEP still depends on the peak of the
sum. Instantaneous constructive addition and the crest factor of the generated
noise make the component mean-power sum insufficient for a PEP calculation.

The unshaped configured tone-only control uses the native sampled envelope.
The prototype estimates the peaks of shaped bursts, with or without cover,
on an eight-times denser grid using FFT interpolation of the finite composite.
This evaluates a periodic bandlimited reconstruction over the modeled burst
and retains its original sample peak as a floor for the estimate. In a shaped
1 mW FSK burst with cover off, the original grid reported 1.74915 mW and the
denser grid found 2.27163 mW, a 1.135 dB difference on identical IQ. Cover
realizations and burst duration can change the peak. The digital estimate leaves actual reconstruction
filters, automatic level control and compression to radio qualification.
Oversampling to estimate peaks between original samples is also used in
the ITU's audio measurement method. The complex Matrix model has its own
reconstruction and calibration. [ITU-R BS.1770-5, Annex 2](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I%21%21PDF-E.pdf)

If the radio is calibrated to deliver `PEP_model` for unit input amplitude,
then the modeled unit-peak drive produces the requested absolute component
powers. With a larger fixed calibrated `P_ref`, scale the drive by the
calculated fractional peak at that reference. A fraction above one exceeds
the entered reference. This calculation assumes a linear, flat radio response.
The actual radio's front-panel power control can impose a limit or engage
automatic level control. Calibrate and measure the output in the intended
mode and passband. [Radio reference and PEP definition](#radio-reference-peaks-and-the-converter-floor)
· [Native power controls and readout](../../_appraisal/algorithms-matrixModem/detector-ui/README.md#helper-off-pep-estimate)

## Automatic narrowing with Helper active

The native Helper contains a raised high pilot, a fixed low pilot at 550 Hz,
and a distinct auxiliary metadata carrier at 950 Hz. The metadata generator
can include time phase and a callsign. The HF Matrix reference uses
450–2,643.75 Hz FSK tone centers with Helper off. Both fixed Helper
frequencies would fall inside that DATA band. The shared-band prototype starts
with 128 DATA centers from 1,475 through 2,268.75 Hz with 6.25 Hz spacing and the
same 160 ms tone duration. Its cover is flat from 1,475 through 2,275 Hz and
rolls off by 1,425 and 2,325 Hz. With the high pilot at 2,800 Hz, the nearest
auxiliary and high-pilot center is 475 Hz past each cover skirt. The previous
256-symbol map would require a 1,600 Hz allocation at that spacing. The
narrow fixture uses a 7-bit per-slot map while still searching the 1,024
word hypotheses across slots. At higher ratios, it uses the widest of the
smaller 64, 32 and 16-position grids that passes the canonical guard. These use
6, 5 and 4 bits per slot, the same 1,875 Hz band center, and the same tone grid
spacing and slot duration. If all four layouts fail, the wider shared waveform
remains available only as an unqualified linear example. Decision calibration
from the full-width map needs independent checks on each narrowed geometry and
filtered DATA noise. [Matrix HF reference and shared test](../../_appraisal/algorithms-matrixModem/detector-ui/README.md) · [Original Matrix Helper separation](../../_appraisal/matrixModem.md)

The maintained Robust placement path first requires a 450 Hz geometric guard
and then checks the **power-dependent** leakage limit of −30 dB relative to
DATA using the Helper transition bound. The geometric guard alone allows
DATA only above 1,400 Hz and below 2,350 Hz if the high pilot is 2,800 Hz.
For the stated 800 Hz DATA interval, substituting the fixed pilot frequencies,
the existing steady powers and the periodic transition bound into the source
formula gives a permitted ratio of approximately 23.9 dB at the fixed high
pilot. Treating the 900 Hz cover-plus-DATA support as the protected interval
gives approximately 20.6 dB. These are conservative digital placement
calculations for the stated geometry without an extra finite-transition
multiplier. A 100 W Helper with 1 mW DATA gives 50 dB. That ratio lies outside
the conservative bound even though the nominal frequencies fit. Report a
failed or unavailable leakage qualification explicitly, and include the
entire multi-tone beacon in the composite spectrum and peak checks. A real
setup also needs a calibrated SSB passband and a sufficiently isolated DATA
path. [Native Helper placement and leakage rule](../../src/helper_carrier.cpp)

Known pilot powers support checks of relative gain, frequency reference and
sample-clock stretch. Watts at the transmitter require transmitter calibration.
Estimating the full complex transfer function across the DATA band requires
observations sensitive to its frequency variation. For a two-ray channel with fixed coefficients and
relative delay `τ`, the response referred to the direct arrival repeats every
`1/τ`. At 2.5 ms, responses measured 400 Hz
apart can be identical while the midpoint is in a deep fade. The auxiliary
carrier's metadata and amplitude gates also distinguish it from a continuous
pilot. Recent HF channel estimation uses sequences to resolve time- and
frequency-selective paths. The 2026 Alaska field beacon used dual-frequency
PRN sounding and GPS-disciplined sources to measure amplitudes, delays and
Doppler. Its RF frequency separation and acquisition conditions differ from
Matrix's audio-band spacing. [ITU-R F.1487](https://www.itu.int/rec/R-REC-F.1487/en) · [Keykhosravi and Bedeer, 2024](https://arxiv.org/abs/2402.16618) · [Aricoche et al., 2026](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1848834/full)

With a 50 dB Helper-to-FSK power ratio, the corresponding RMS amplitude
ratio is about 316. A receiver using shared gain or coarse quantization before
selecting the DATA band may lose the weak component even when a later FFT
selects widely separated bins. Include gain, quantization or overload effects,
as well as in-band leakage, when assessing this setup. Compare against a path
that separates the bands ahead of any reduced-precision DATA stage where the
existing front end permits it. [Independent Helper guidance and receive ordering](Sol-6.2/receiver-architecture.md)

## Beacon presence, FSK activity and keyed delivery

| Comparison | Quiet or no-data hypothesis | Active hypothesis |
| --- | --- | --- |
| Beacon presence | Background only | Helper, cover and the selected optional FSK |
| FSK activity within a beacon | The continuing Helper and cover plus background | The same Helper, cover and background plus FSK |
| Keyed delivery | Scored no-word observations | Native correct, wrong and absent outcomes on active words |

Use the same power, shared linear path and paired background across conditions
where appropriate. Hold out independent backgrounds and choose the detector's
false-alarm rate for each comparison. A public beacon gives observers useful
time and frequency references and can be easy to detect even when activity in
its DATA band is hard to distinguish. The prototype has a beacon-only state,
a state with an active data word, and a state with idle FSK under an independent
fixture schedule. Idle FSK uses the FSK power budget and contributes to
observer detections. Its admission by the keyed data detector is a false word.
Physical channel or hardware tests should also check unwanted lock, clicks,
squelch, AGC, and wanted-signal impairment. [Matrix observer design](Sol-6.2/observer-models-review.md) · [Perceived interference and beacon detectability](Sol-6.2/observer-and-interference.md)
