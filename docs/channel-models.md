# Sampled channel models

The retired Robust channel was the native streaming channel used with the
canonical `IndependentApskV2` waveform. Its public configuration and report are
in [`triad_modem_v3.hpp`](https://github.com/mirage335-colossus/pumpModem/blob/3493d4fc6c30749ec881cd23db03bbe30159f198/include/datapump/triad_modem_v3.hpp); its streaming
implementation is [`triad_simulation_stream.cpp`](https://github.com/mirage335-colossus/pumpModem/blob/3493d4fc6c30749ec881cd23db03bbe30159f198/src/triad_simulation_stream.cpp).
Its GUI session used this same channel between emitted DATA/Helper and
the receiver. The Robust sections below describe that historical revision.
Matrix still uses the [shared Gaussian process](../src/channel_random_process.hpp).
Its [channel checks](../tests/test_matrix_channel_process.cpp) cover covariance,
batched and scalar interpolation inputs, index limits and workspace bounds.
See [Matrix simulation](matrix-modem.md) for the current signal chain. A channel connection or component parity result
does not qualify physical hardware or all receiver configurations; see
[current validation](validation.md#native-gui-integration).

Fast Modem has a separate native sampled channel in
[`fast/simulation.cpp`](../src/fast/simulation.cpp). `ChannelAssumptions` are
the local receiver declarations: they are validated in every mode and help
deterministically resolve Auto, independently of test-effect injection.
Simulation starts from a local Fast transmission and sends its resulting
waveform through the Fast receiver. Transmit power, path loss and
noise controls define the simulated link ratio in normalized receiver-input
units: transmit power and loss set the equivalent received level relative to
independent receiver noise. The samples remain normalized rather than being
scaled to a physical DAC voltage; noise is added after propagation at the
simulated receiver boundary. Common receive gain therefore does not change the
modeled ratio. Other effects include oscillator offset and phase, selected
delay/Doppler spread, and optional selective AM. The Fast channel uses a
[shared Gaussian fading primitive](../src/channel_random_process.hpp) and
assembles its own waveform, channel effects and receiver. It preserves delayed and
filter-decay tails. Receivers that score quiet receive the modeled post-transmit
interval. Continuous-symbol FSK receives its legal-tone terminal through the same
propagation path. Simulation runs entirely in software.

### Matrix receiver interference

The optional [native source](../src/matrix/simulation_interference.hpp)
uses a separate seeded sequence for carrier locations, phases and burst
parameters. Absolute IQ sample indices set the phase and burst position.
The source is added after propagation, including during outages and
physical quiet, before any selected receiver IF filter. Noise generation,
the transmitted waveform, channel draws and receiver settings stay
independent. The renderer includes generation time in its costs.

The reference is unit mean-square nominal received DATA before fading.
The aggregate target is `10^(dB/10)` times that power. Run 8 divides
it equally among one to three carriers, sampling aligned, fractional
and band-edge locations. Run 9 **Mixed** allocates 30% to a fixed tone, 20% to
a slowly wandering tone, 20% to a gated tone, 15% to twelve comb teeth
and 15% to pulsed noise. The burst and gate contributions account for
their duty and edge envelopes. A short observation can see more or less
than the long-time target due to beating, gating and input selectivity.
The other Run 9 choices isolate individual challenges. At 8 kHz IQ
the **Swept whistle** follows a sinusoidal frequency excursion of ±780 Hz
about a random center, with a 1–6 second period. **AM harmonics** puts
54% of the power in two prominent modulated components with a common
35–180 Hz modulation rate, independent phases and 45–75% depth. The
remaining 46% goes to 18 weaker lines. This represents a received
spectrum from nonlinear mixing, without simulating the physical contact.
**Dense comb** uses 24 independently phased, equally spaced tones with
a randomized spacing of about 25–61 Hz.

**Lightning** clusters three damped impulses in each 80–200 ms interval.
Each hit has its own phase and ringing frequency within ±950 Hz, with
a decay constant of 0.35–1.5 ms and a tail cutoff at eight time constants.
**Ignition** produces 0.2–0.8 ms rectangular pulses every 6–20 ms with
±12% timing jitter. The rates and widths are drawn per realization.
The impulse power scales with event energy or duty. Lower sample rates
bound frequencies and set minimum pulse widths. At very low rates these
are discrete stress inputs with limited physical meaning.

The seed recreates the interference, not every random noise draw.
These are controlled stress cases. The mixtures and levels do not
represent a measured distribution of HF or satellite conditions.

The [combined HF receiver trials](../tests/matrix_interference_composite.hpp)
also run multiple sources through the same front end. They set aggregate
interference power over the nominal DATA interval, using the complete
transmitted word as reference even when its beginning is erased. The
sources remain on through quiet. The gain-recovery test references the
whole mixture. The separate overload test fixes its reference from
signal plus noise before adding interference. It applies immediate gain
reduction above four times that RMS amplitude, an 80 ms release and a
radial clip at three times the original RMS amplitude. It counts clipped
samples and repeats the receive test with absent DATA and a different
key. These are synthetic headroom tests. A particular radio's AGC, IF
filters and converter limits can produce different distortion.

The opt-in [long HF tests](../tests/matrix_interference_long.hpp)
also exercise a changing channel. The wanted signal has two paths with
complex gain `0.8 + 0.6 exp(j(2π 0.37 t + 0.5 sin(0.077 t)))` for time
`t` in seconds. The sum of the individual path powers is one. Instantaneous
amplitude ranges from 0.2 to 1.4. This isolates fading and frequency
variation with no differential delay. A seeded Mixed source stops at
40% of nominal page duration and a different one starts at 50%, measured
from capture start. The latter continues through physical quiet. The
receiver has no advance knowledge of the changes. This test leaves the
Run 9 generator and the operator's selected channel profile unchanged.

The [long recorded control](../tests/matrix_interference_terrestrial.hpp)
mixes simulated DATA into four contiguous excerpts from separate USB
recordings. The level uses average recording power divided by the
8 kHz complex sample rate as a nominal density. The direct signal to
recording ratio is more useful for comparison because the background
is coloured and contains actual transmissions. See the
[replay limits](validation.md#long-hf-interference-and-drifting-sub9-lines).

### Measured audio cable budget

In **Sim / live**, select **Simulation** and the **Audio cable · Headphones
95%, Mic 19%** link budget preset to reproduce the measured System default
Realtek ALC257 cable path. It represents Left mono with 100% app transmit
gain and the operating-system volumes in the preset label. The choice
applies to ordinary Simulate and every simulated test-suite case. Its
resolved values and spectrum are recorded in the suite log. **Manual**
restores the editable link budget and spectrum.

The cable calibration uses equivalent link-budget units. A unit PCM
mean-square has a reference of 1 W, so the measured +3.35 dB net gain
is represented by 2.16 W with 0 dB path loss. The broadband component
of the input floor is −124.91 dBFS/Hz, displayed as −94.91 equivalent
dBm/Hz. The floor is anchored in absolute PCM units across waveforms.
An analog wattage or impedance measurement would require additional
instrumentation.

The noise spectrum uses a fresh cryptographic stream passed through
continuous filters fitted to active-silence capture. Three independent
low-frequency components reproduce the observed increase toward DC.
The 44.1 kHz path applies the measured conversion shoulder to the
signal and capture noise. The 48 kHz path is modeled as flat in the
modem band. The front end limits PCM at the measured input rails.
The channel's selected spread and oscillator effects still apply.
The calibration describes this cable and shared sound-card route at
those settings. [Physical and modeled comparisons](validation.md#fast-measured-audio-cable-simulation).

### Measured speakers and microphone budget

In **Sim / live → Simulation**, choose **Speakers / mic · 95% output, 32%
input** from **Link budget**. The preset represents the measured System
default ALC257 built-in speakers and internal microphone in a room, with
Left mono and 100% application TX gain. The preset populates power, loss,
noise density, and spectrum. **Manual** restores the previous custom budget
and allows selecting the **Speakers and microphone** noise shape by itself.

Power and loss use the same equivalent PCM units as the cable model. The
room model uses a measured finite impulse response, including the speaker
and microphone response and stationary reflections. The simulator applies
it after the selected oscillator, Doppler/delay and selective-AM effects,
matching their order in Live loopback. It preserves the measured filter
tail. Converter buffering latency is removed from the response. Changing
the preset never changes device mixer settings. The noise floor is anchored
in capture PCM and produced from fresh cryptographic noise independently
of the room response and **Add Expected SNR noise**.
[Physical and modeled comparisons](validation.md#fast-measured-speakers-and-microphone-simulation).

The [Morse receiver tests](legacy-modem.md#test-the-morse-receiver)
use the same two measured 48 kHz front ends. Their **Custom** choice
keeps the selected front end and its noise spectrum when changing the
power, loss, noise level or spread. See the [Morse signal path](legacy-morse.md#simulated-and-physical-loopback)
for conversion, timing and the effect of room variation.

The Fast test suite can enable **Add Expected SNR noise** for Simulation or
Live loopback. The setting starts off. Manual has no named SNR and receives
no added test noise. Each enabled case uses fresh cryptographic white noise
from the native AES-CTR generator. Its variance is calibrated from the
nominal waveform power, the SNR printed in the Expected label, and that
channel's reference bandwidth. The variance across the real PCM Nyquist
band is the in-band variance multiplied by the Nyquist bandwidth divided by
the reference bandwidth. The named SNR enters this formula before the
Generous profile's allowances. These settings leave the ordinary simulation
link budget independent. With a measured audio budget, this additional
white noise is scaled to nominal received signal power and added at
the software receiver. The calibrated floor and the added test noise
use independent randomness.

Live loopback reserves fixed sample headroom for the bounded uniform noise
and selected playback gain. The same attenuation applies to the signal and
the injected noise. Ambient capture noise, converter filtering, and the
audio path's frequency response can change the resulting measured SNR.
The suite reports the input SNR and added PCM noise level separately. Noise
settings do not carry over to ordinary communications or subsequent runs
with the option off.

Fast channel labels use the compact `label #Hz #ms` format to preserve GUI
space. On both speaker/microphone profiles, Fast's Doppler/delay dropdown shows
**Acoustic worst 0.5Hz 35ms** immediately after **None 0Hz 0ms**. This models
slowly changing long room echoes. Matrix and Morse simulation share
the full list of Fast declarations. Matrix checks the selected values
against its own waveform geometry. Morse can apply any of them to
either audio front end before the untuned browser receives the sound.
The dropdown also lists **HF typical 0.5Hz 1ms**,
**HF common 1Hz 2ms**, then **HF moderate 10Hz 6ms**. Typical and
common are ITU-R F.1487 mid-latitude examples. This dropdown declares expected
diffuse spread and receiver bounds. Fast Simulation uses the selected values
in a native Gaussian two-ray approximation for every nonzero preset. Both rays
use the full configured Doppler width, B = 2σ, with the selected sole nominal
differential delay between them. Receiver admission retains its conservative diffuse
envelope. The approximation does not claim to cover every possible realization
or a universal worst case.
Matrix uses the same declaration convention for simulated captures. Its
two independent Gaussian paths continue to draw innovations across render
chunks. The declared differential delay also applies to the delayed tail.
The fixed-amplitude bounded-ray comparison remains a manual diagnostic.
[Matrix spread and sensitivity](../_ref/algorithms-matrixModem/fsk-long-duration.md#diffuse-bounds-across-spread-declarations)
The published high-latitude-moderate FT8 comparison point at 10 Hz / 3 ms is no
longer a Fast preset. Its Doppler width was B = 2σ and delay was the stated
differential delay. These labels describe example conditions, not a complete
channel distribution or reception guarantee. The IC-7100 SSB default is now
HF common 1Hz 2ms. FT8 is a protocol and waveform, not an atmospheric
condition; its historical measured rows remain comparison evidence in the
[research synthesis](../_ref/algorithms-fastModem/fast-channel-defaults-2026-11.md)
and [diffuse-FSK policy](../_ref/algorithms-fastModem/fast-diffuse-fsk-policy.md).
Recent HF observations also resolve multiple propagation modes and regional
impulse-response variability. They motivate testing distinct measured channel
laws; their delay or timing values do not directly qualify the Fast receiver.
[HamSCI HF multipath study (2026)](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1723511/full),
[Java NVIS impulse-response study (2024)](https://doi.org/10.1029/2023RS007877).

For Fast configuration, use D for maximum differential-delay support and
B = 2σ for diffuse Doppler width; these values alone do not specify an
arbitrary power-delay profile or Doppler spectrum. The numeric CLI supports
time-invariant delay declarations with receiver overlap equalization. The
acoustic GUI offers **Acoustic worst 0.5Hz 35ms** for long room echoes. The
transmitter emits one FFT interval per block. Nonzero Doppler retains diffuse
semantics. Shorter blocks and per-block channel fitting cover the bounded
moving acoustic configurations. Individual propagation trials do not establish
receiver performance for arbitrary power-delay profiles.
[Adaptive acoustic OFDM](fast-acoustic-ofdm.md#timing-selected-by-declared-spread).

At **Acoustic worst 0.5Hz 35ms**, OFDM Auto uses a 500 Hz–18 kHz 4-QAM
waveform on both acoustic profiles at their Tested references, 22 dB Short
and 25 dB Bulk in 17.5 kHz. Short 10 dB Generous selects a 0.5–11 kHz
band using the same symbol rate and delay support. The long-delay receiver admits up to 42 ms
and 0.60 Hz after applying the spread margin. The 1.20× setting reaches both
limits together. The 35 ms is an end-to-end differential-delay declaration.
In Live loopback, the synthetic echoes are added to the physical room path and
their combined delay can exceed that declaration.
[Long-delay geometry](fast-acoustic-ofdm.md#acoustic-worst-long-delay-geometry),
[Native spread tests](validation.md#fast-acoustic-worst-spread),
[GUI loopback with the synthetic overlay](validation.md#fast-acoustic-worst-gui-loopback-with-synthetic-spread).

For a QAM carrier with symbol rate `R`, the specification requires
`5B ≤ R ≤ 1/(2D)` after the spread margin, with `D` in seconds. A margin
applied to both spread dimensions multiplies `DB` by its square. HF Moderate
at 6 ms and 10 Hz requires 50–83.33 symbols/s per carrier. This translates to
576–960 samples per OFDM block at 48 kHz. The 768-sample acoustic geometry
uses 62.5 symbols/s per carrier and spans its protected nonce across three
tiles. Its waveform bounds are 8 ms and 12.5 Hz. The moving equalizer accepts
up to 7.5 ms and 12 Hz with up to 120 ppm relative clock and 0.6°/√s nominal
relative phase diffusion. HF Moderate at 1.20× uses 7.2 ms and 12 Hz, with
16 ms symbols and spacing 5.21 times the diffuse width. At 2× HF Moderate,
or 1× HF Worst (7 ms and 30 Hz) or Aurora Worst (11 ms and 55 Hz), the QAM
interval is empty. [ITU-R F.1487 HF channel examples](https://www.itu.int/rec/R-REC-F.1487-0-200005-I).

In Live audio, the spread declaration selects the waveform and receiver
limits. The transmitter sends the resulting modem audio through the device.
Fast starts with Left mono output. Feeding identical audio through spatially
separated speakers can add frequency-dependent cancellations where the
two paths arrive with opposing phases.
Explicit Live loopback plays the signal with the selected synthetic
impairments through the physical audio path. The microphone then sees both
responses, along with the real input noise. Simulation applies the selected
effects at its modeled input in software. A low actual signal level or room
echo outside the declared end-to-end support can defeat a physical loopback
at the same GUI settings. [Acoustic spread checks](validation.md#fast-acoustic-spread-trend-checks).

### Radio tuning and recovered audio

The IC-7100 SSB and FM profiles process audio delivered by an externally tuned
radio. The GUI uses these default RF tuning assumptions.

| Profile | Frequency | Oscillator model | Default range at 1× |
| --- | ---: | --- | ---: |
| IC-7100 SSB | 54 MHz | IC-7100, ±0.5 ppm/radio | ±54 Hz |
| IC-7100 FM | 450 MHz | IC-7100, ±0.5 ppm/radio | ±450 Hz |

The RF planning range sums the endpoint tolerances and applies the selected
margin. Larger declarations can require external coarse tuning. Captured SSB
audio uses up to 60 Hz of that range for local acquisition. The receiver
searches existing keyed opening observations and uses the proposed carrier
offset to translate one native-rate audio stream. Single-carrier QAM uses
shorter coherent pieces within its existing fit and separate verification
apertures when the declared Doppler spread warrants them. It sums their
projected energies at the same carrier offset. The ordinary receiver
verifies that stream with its full opening and held references, and its
timing servo follows the recovered audio sample clock. The RF Shift field
stores the operator's setting. Console shows the measured audio correction
separately. Fast receives audio from the radio, which controls the RF passband.
Icom specifies a 2.4 kHz SSB filter and 12 kHz FM selectivity in the wider
setting. [Icom IC-7100 specifications](https://www.icomjapan.com/lineup/products/IC-7100EUR/)

SSB simulation and explicit loopback can apply the captured audio offset with
the declared spread and nominal baseband clock. The waveform transmitted in
ordinary Live keeps its fixed, separately addressed ciphertext symbols. For
replay with a public tape mark, the timestamp finder searches the captured
offset with the existing public timestamp code. The recovered UTC then
identifies the ordinary keyed waveform for carrier acquisition and tracking.

FM RF detuning acts before the discriminator. In the native FM fixture it
contributes a constant discriminator term which the receive audio filter
removes. The modem still follows the sample clock in the recovered audio. A
signed RF offset requires observations from the radio, such as its receive
tuning interface. The IC-7100 supports 1 Hz readout with receive-only RIT.
[IC-7100 manual](https://www.icomamerica.com/api/download.php?fl=JTJGdXBsb2FkcyUyRnN1cHBvcnQlMkZtYW51YWwlMkZJQy03MTAwX0VOR19GTV81LnBkZg%3D%3D&post_id=2288#page=99)

A centered audio probe at each named SNR recovered exact authenticated
`fox` text and reached physical completion in every admitted automatic row.
It used a crystal audio reference and deterministic white noise over 2.4 kHz,
with seed 33317 and no injected RF translation. This checks the recovered
audio model. It leaves external tuning and hardware behavior unverified.

| Profile and spread | Admitted and verified | Disabled by admission |
| --- | ---: | --- |
| SSB, HF Common | 8 | 0, −10, −20, −30 dB |
| FM, None | 8 | −20, −30 dB |
| FM, HF Best | 7 | −10, −20, −30 dB |

The probe binary SHA-256 was
`640d165f336445facb72981091f23c9a681581f3960e307fabe05fb0159aa677`.

### IC-7100 FM qualification paths

The FM profile accepts **None 0Hz 0ms** for a direct or line-of-sight
path and **HF best 0.1Hz 0.5ms** for short terrestrial multipath. The
spread describes excess path delay and diffuse Doppler width. A line-of-sight
satellite link can still have a substantial common Doppler shift from orbital
motion. The receiver audio model assumes the radio has already tuned that RF
shift. Different satellite paths can have different Dopplers when reflections
are appreciable. [Two-ray LEO channel analysis](https://www.itu.int/dms_pub/itu-s/opb/jnl/S-JNL-VOL5.ISSUE2-2024-A18-PDF-E.pdf)

The offline `fast_channel_probe --fm-link direct|repeater` fixture sends the
canonical transmitter's PCM through a causal complex-envelope RF model. It uses
bounded FM deviation (2.5 kHz for full-scale PCM by default), a one-pole IF
with a nominal 9 kHz pole, and an ideal amplitude-insensitive phase
discriminator. The transmitted deviation scales with the actual PCM level.
HF Best adds a delayed Gaussian diffuse RF component on the first hop. Its
mean echo power is 20 dB below the direct path by default.
The ordinary two-diffuse-ray audio simulation remains an independent stress
case. An optional constant RF tuning residual is applied on the first hop
with `--fm-rf-offset-hz`. [NTIA limiter and discriminator analysis](https://its.ntia.gov/publications/download/81-87_ocr.pdf#page=10)

The repeater route adds a 300–2700 Hz voice-band response before a second FM
hop. Both routes end with 250–3200 Hz receive-audio shoulders. Optional key-up
mute removes initial recovered PCM and preserves the signal timeline. These
responses are engineering fixtures. The IC-7100 manual distinguishes its AF and
9600 b/s DATA connections and gives separately adjustable USB modulation
levels. An analog repeater may route audio through a flat or voice path. For
example, the Motorola MTR3000 documents a 300–3000 Hz emphasis response and
separate FM hum-and-noise figures. The model does not characterize individual
radio filters, matched or mismatched voice emphasis, squelch logic, or a full
satellite pass. [Icom full manual](https://www.icomjapan.com/support/manual/2288/)
[Motorola MTR3000 specifications](https://www.motorolasolutions.com/content/dam/msi/docs/business/product_lines/mototrbo/repeaters/_documents/_static_files/mototrbo_repeater_brochure_low.pdf#page=11)

`--fm-rf-cn-db` adds complex noise before each discriminator, specified in the
modeled IF's noise-equivalent bandwidth for a unit-power unmodulated carrier.
`--fm-af-snr-db` sets independent
receiver PCM noise after the RF and audio response relative to nominal TX power
in 2.4 kHz. Use `--noise-dbm-hz off` to isolate the RF fixture from additive
audio noise. Omit `--fm-link` for an audio-only measurement. In this latter
case `--fm-frequency-loss` can erase the rounded Generous OFDM carrier budget
explicitly. The 62 dB Tested reference uses the reported audio cable SNR.
The RF fixture supplies simulated evidence and does not claim an on-air SNR
or qualification of an actual transceiver or repeater.
Measurements of commodity land-mobile FM radios show a steep loss of
demodulated SNR below the FM threshold. The separate RF and audio tests here
let that behavior affect the discriminator without treating a calibrated
audio SNR as a fixed RF sensitivity. [Rowe and Bece, 2025](https://arxiv.org/abs/2509.17286)

Offline `--fm-expected` runs support generated attachments up to 5 MiB and
3600 seconds of modeled audio, with optional interior DATA interruptions. A
muted gap through the FM fixture removes modulation for the selected interval
while the modeled RF carrier and configured noise continue.

### Matrix satellite FM and limiting relays

The [Matrix FM controls](matrix-satellite.md#matrix-fm-repeater-experiment)
are an experimental fallback. A recovered symbol must survive the selected
physical path and the ordinary Matrix receiver. Seeing energy near the
expected beat frequency is insufficient.

* **ISS FM and SO-50.** The 48 kHz exciter takes the canonical keyed
  Matrix quadratures at unit amplitude and shifts the compact grid down
  750 Hz. Keeping the low sideband offsets gives the voice channel room
  for harmonics and improves the weakest tones. Each grid has 16 positions
  starting 400 Hz above the FM carrier. The 500 Hz grid uses 31.25 Hz
  spacing and 32 ms looks. The 1 kHz grid uses 62.5 Hz spacing and 16 ms
  looks. Both use the existing FFTs. The downlink
  receiver projects one line per candidate. The 32 keyed visits per
  copy, interleaving, adaptive joins and keyed phases remain in force.
  It interpolates a bounded phase trajectory for each instantaneous tone.
  The [offline design calculation](../_ref/satellite/Astra-6.3/calculations/matrix-fm-sideband.cpp)
  optimizes the in-phase projection on the desired first sideband through
  the linearized IF and voice filters. The [per-tone estimates](../_ref/satellite/Astra-6.3/calculations/matrix-fm-sideband.txt)
  assume a steady, periodic signal. The fit uses up to six harmonics
  through 2750 Hz at the design knots, with interpolation between knots.
  Above 1375 Hz only the phase-compensated fundamental fits the design
  bandwidth. There is no online optimizer or on-air signaling.
* **Drive and transitions.** A two-sided slope limit on phase precedes
  differentiation. It leaves settled phases intact and prevents short
  clipped glides from accumulating phase error. Each callback reconstructs
  the local context from the same keyed waveform. Playback applies its
  amplitude once. At the assumed 2500 Hz full-scale deviation, 84% allows
  2100 Hz for DATA and 400 Hz for 67 Hz access modulation. The model limits
  their sum before adding tuning error. To prevent asymmetric clipping from
  integrating into a phase error, the compact design scales the phase
  trajectory by 0.93 at 400 Hz, rising linearly to unity near 1178 Hz.
  Actual deviation depends on gain and filtering at the station.
* **Sampled relay.** The model adds complex noise, filters the uplink at IF,
  discriminates, filters the audio at 300 and 2750 Hz and remodulates a
  unit-envelope carrier. A 433-tap FIR centered 900 Hz above the FM carrier
  extracts the wanted sideband before decimation to 8 kHz. Its 2.2 kHz
  passband also admits the residual carrier at nominal tuning. A manual
  static offset shifts the filter response. Time-varying propagation and
  oscillator effects are applied downstream. The FM emission itself is
  wider. A confirmed 500 Hz pass schedule budgets 6.50 dB against total
  downlink RF power. The 1 kHz grid and estimates made before a schedule
  is chosen budget 7.25 dB. Both include about 3.7 dB beyond the
  [nominal mean projection loss](validation.md#compact-fm-d-in-a-22-khz-ssb-receiver).
  The simulation restores the budgeted loss once and measures the physical
  loss from IQ. It never normalizes tones to their received strength.
* **SO-131 / UNNE-1B.** The experimental Mode 1 model adds uplink noise,
  limits the direct RF envelope while preserving its phase, and retains
  a 3 dB implementation allowance. The flat 250 mW EIRP forecast is an
  engineering reference. Variable uses a 100 mW transmitter with 3 dB
  loss, orthogonal elements, 24 s rotation and 5 TECU. Stressed uses
  25 mW, 5 dB loss, parallel elements, 120 s rotation and 20 TECU.
  Peak modeled EIRPs are 75 and 12 mW respectively. The actual watts,
  alignment and spin are unknown. Use the same signed field equations
  as SO-50 at SO-131's own frequencies. Both RF legs can reverse the
  sign of the direct signal. Neither the SO-50 access timer
  nor its separate receiver threshold applies here. For
  [scheduled SO-131 FSK](matrix-satellite.md#so-131-scheduled-fsk), the
  transmitter applies the bounded inverse to the keyed IQ before uplink
  noise and gating. The simulated discriminator uses gain 1.25 and a
  first-order high-pass corner of `1/(2π × 0.555 s)`. The transmitter
  continues through a modeled downlink outage. Genuine gaps in its own
  waveform reset the correction. The earlier 32-position replay retains
  its original 1.38 and 0.51 s transmitter parameters. A separate
  [mismatch test](validation.md#so-131-scheduled-fsk) changes the relay
  alone to 1.20631 and 0.545 s.
* **SO-131 interruptions.** A 2 s gap at each UTC minute models uncertain
  squelch renewal. Variable overlays one telemetry collision a minute,
  including the published 3.28 s ephemeris every third minute. Stressed
  models 2.24 s in each 30 s debug slot. The assumed phase, loss of
  service and payload mix are illustrative. Real transmissions may defer.
  A separate native replay tests discriminator AC coupling before
  re-modulation. The direct waveform can fail even with ample energy.
  See [operator sources, timing and antenna assumptions](../_ref/satellite/Astra-6.3/so131-vertical-coverage.md)
  and [complete blind page results](validation.md#so-131-omnidirectional-page-coverage).
* **Access and fading.** The reference assumes the appropriate operating
  mode and access timer are active. The sampled gate requires access, at
  least 53 dB-Hz uplink C/N₀ and at most 3500 Hz residual uplink error.
  These cutoffs approximate acquisition. They are not measured squelch
  specifications. A muted audio interval leaves RF on. A blocked relay
  removes the wanted downlink entirely. Typical and stressed cases add
  synthetic 10-second contention intervals and SO-131 telemetry gaps.
  ISS retains synthetic receive fades reaching up to 8 dB
  in Variable and 20 dB in Stressed. The simulator
  still applies the configured propagation, downlink frequency trajectory,
  receiver noise and physical quiet-slot completion.
* **SO-50 antenna paths.** Reference retains the original 0 dBi spacecraft
  comparison. Variable and Stressed replace its 3 dB polarization loss
  on each leg and the generic fade with a signed field projection.
  Each uses the two actual ground sites, SGP4 slant ranges, azimuths,
  elevations, nominal atmospheric and low-angle losses, system noise and
  any selected receiver building loss. On each ground leg the
  [Matrix LEO gain setting](matrix-satellite.md#antenna-gain-and-station-loss)
  through 5 dBi, including Auto at 0 dBi and negative values, specifies
  broadside gain for a vertical. Apply the 3 dB installation loss once.
  The signed field supplies the full pattern, which can have a deeper
  null than the planner's 12 dB cap. Above 5 dBi use the net gain of an
  antenna tracking the ray with polarization in the elevation plane.
  Retain the spacecraft projection in both cases. Model the two spacecraft
  whips on a common rotating body, with the bottom whip canted 45°.
  Each has assumed directivity 1.5 and 1 dB feed and efficiency loss.
  A fixed rotation axis is a tractable approximation to changing aspect.
  These scenarios have no measured attitude history.
* **SO-50 scenarios.** Variable uses 250 mW transmitter output, a 24 s
  rotation and 5 TECU below the spacecraft. Stressed uses 125 mW, a
  slower 120 s rotation that can keep a null over most of a page, and
  20 TECU. Estimate Faraday rotation with a thin shell and an approximate
  dipole field, separately on VHF and UHF. Treat the published −124 dBm
  receiver sensitivity as a further necessary condition for capture.
  The 600 s timer starts armed in these scenarios. Synthetic contention
  removes wanted RF in 12% or 38% of ten-second slots respectively in
  expectation. It does not synthesize a competing user's audio. Separate
  page trials impose two- and ten-second outages to test recovery.
* **SO-50 rendering.** At about eight samples per second, evaluate the
  changing uplink C/N₀ and signed downlink voltage relative to the
  forecast total RF. Interpolate before the discriminator and SSB filter,
  with abrupt gates for unavailable service. An uplink below capture
  removes the wanted carrier. The downlink field can cross a null and
  reverse sign. The FIR drains through interruptions. Neither an outage nor
  antenna attenuation changes receiver noise. At most 4097 samples cover
  the active timer, with silence held after expiry. See the
  [model derivation and sources](../_ref/satellite/Astra-6.3/so50-vertical-coverage.md)
  and [page trials](validation.md#so-50-omnidirectional-page-coverage).
* **Resource use.** The CPU renders this nonlinear, chronological relay
  once, retaining the resulting IQ for delayed paths. The workspace quote
  includes those samples and processing scratch. The source duration is
  bounded at two hours. The chosen receiver scoring backend remains in
  effect. Transmitter scope rows end with DATA even if the simulated FM
  carrier hangs for another 120 ms.

**Why a single sideband cannot usually carry 80% here.** For a periodic
steady tone, let the instantaneous RF deviation $d(t)=\phi'(t)/(2\pi)$
have zero mean and magnitude at most $D$. Put
$z(t)=\exp(i\phi(t)-2\pi i f t)$ for target offset $f>0$.
Averaging its derivative over a period gives
$\langle d z\rangle=f\langle z\rangle$. Since $D+d$ is nonnegative,
$(D+f)|\langle z\rangle|=|\langle(D+d)z\rangle|\le D$.
Thus the fraction in that line is at most $(D/(D+f))^2$. With
2500 Hz deviation, even an ideal reset would need an offset below 296 Hz
for 80%. The equal-weight ceiling over the 16 positions is 64.02% for
500 Hz and 56.31% for 1 kHz. With 32 positions starting at the same
400 Hz, the respective ceilings are 63.70% and 55.78%. The earlier 32
offsets from 400 to 2337.5 Hz have a 44.74% ceiling.
It does not bound the sum over multiple lines or the success rate of a decoder.
[Johnson et al.](https://arxiv.org/abs/0909.1834) achieved high optical
serrodyne efficiency with a broadband sawtooth drive. A voice repeater
attenuates the harmonics needed for such a fast phase reset.

The fixture omits station-specific equalization, real squelch decoding,
capture against a second modulated carrier, AGC history and a measured
spacecraft transfer function. See the [native replay results](validation.md#matrix-satellite-fm-replays)
for the geometries and interpretation limits.

### Proposed virtual satellite passes

The [pass study](../_ref/satellite/Astra-6.3/virtual-pass.md) separates
site-dependent uplink and downlink attenuation from shared spacecraft
state. It specifies how to apply those changes before demodulation, how
to keep one fixed sensitivity adjustment through a pass and which
frequency errors belong to each service. The offline RS-44 and SONATE-2
calculations test the margin envelopes. They add no virtual radio,
recording path or change to the operating simulators.

### Fast FSK

The shared
finite-window calculation and native FSK detector implement configuration
admission. The single-group catalog is `4-31.25spacing_31.25rate-FSK` and
`2-62.5spacing_31.25rate-FSK`: both run at 31.25 symbols/s, with 31.25 Hz
and 62.5 Hz tone spacing, respectively. The waveform holds constant analytic
power through active training, DATA and adjacent tone changes. All FSK profiles
verify a legal-tone terminal followed by scored quiet. Four-tone FSK for radio
and moving speaker/microphone links uses up to 2 ms differential delay and
1 Hz diffuse Doppler after margin. Binary FSK uses a quadratic terminal fit
through 6 ms and 10 Hz on SSB, FM and moving acoustic profiles. The
single-group acoustic fallback uses a 20 ms quartic fit through 7 ms
and 30 Hz. The wider acoustic
binary mode limits the relative audio clock to 100 ppm after margin.
Acoustic Short uses a Gaussian covariance detector above 30 Hz, through
11 ms and 55 Hz. At Aurora Worst, the fixed binary spacing leaves 7.5 Hz
between the diffuse width and the next tone. Its guarded receive interval
accounts for the spectral broadening within a symbol. Bulk acoustic Auto
considers the 768-sample 4-QAM geometry when the earlier coherent geometries
do not fit.
The wider binary fallback uses 20 dB in 2.4 kHz for radio, and 22 dB for
acoustic Short or 25 dB for acoustic Bulk in 17.5 kHz.
[Acoustic spread trend checks](validation.md#fast-acoustic-spread-trend-checks).

Acoustic Auto prefers supported QAM. Short HF Typical and HF Common use a
lower-band tracked QAM waveform. Short EME Focused, HF Moderate and Aurora
Best select the parallel bank when moving OFDM lacks the room delay reserve.
[Acoustic selection and measurements](validation.md#fast-short-acoustic-hf-typical-and-hf-moderate-retest).
The parallel detector uses
32 pairs on a 343.75 Hz group grid and scans a shared 32 ms observation
inside each 64 ms symbol. Adjacent groups leave 218.75 Hz between their
closest tones. It supports up to 13.2 ms differential delay and 66 Hz
Doppler width after margin, with native 48 kHz input and the specified
clock and phase bounds. Short requires 14 dB per surviving group over the
312.5 Hz decision band. Its bank synchronizer and coded mappings allow
Short Generous to budget seven missing groups. Bulk retains its 22 dB floor
in 17.5 kHz. [Current Aurora validation](validation.md#aurora-worst-parallel-fsk-with-missing-tone-groups).

The previous OFF-aperture finite-window projection used causal multipath trim and
symmetric clock, both converter supports, ramps and rounding. Its `R` is the
lower bound on wanted-tone projected energy; `C` is the upper bound for the
strongest individual competing tone. Competing-tone bounds are not summed.
Four-tone admission requires `R − C ≥ 0.375` and `R ≥ 0.75`; two-tone admission
requires at least 3:1 against the strongest competitor and `R ≥ 0.75`. These
are conservative finite-window engineering conditions; the work cap can
further restrict admitted cases. They do not predict uncoded BER, coded
transfer success or sensitivity. The current FSK numeric engineering floor is
40.5 dB-Hz, equivalent to +6.698 dB in the 2.4 kHz SSB/FM reference bands and
−1.930 dB in the 17.5 kHz short-acoustic reference band. A standalone
short-acoustic input of 0 dB can pass the FSK floor, and a known −6 dB request
falls below it. The GUI uses the channel's fixed Auto Expected SNR for admission
even when the waveform is manually configured. Actual live C/N0 requires a
measurement. The named SSB QPSK physical proof is scoped to 125/250
symbols/s under the 20 dB SSB reference condition; lower-level and broader
diffuse transfers remain in progress. Existing FSK holdouts cover their named
Gaussian simulation strata, not certification or a broad service claim.
The paired historical calculations admitted four-tone under None, Typical,
Common and Aurora Best. They admitted two-tone under Moderate, Worst and
Aurora Best. The calculations rejected Aurora Worst. The
four-tone HF Common 29/29 holdout used the retired 125 Hz spacing and does not
qualify the active 31.25 Hz geometry. The earlier radio and wire OFF-aperture
service preflight required timing reserve greater than
`D/2 + converter support + 6 s × declared_relative_clock`;
at 100 ppm it rejects two-tone HF Worst even though its pure finite-Gram test
passes. Full native 20 dB trials at that point ended with DATA erasures/RS
failure and no scored quiet. Other receiver support limits and service
outcomes remain under test.

The former radio and wire FSK quiet scorer extended its acquisition window
earlier by `D`. It compared leading and trailing OFF references with different causal
support treatment (the leading interval is trimmed by `D`), projects full-input
tone hypotheses, and checks them against a budgeted Gaussian-white exact
`χ²₂` tail. It rejects color-looking projected references and retains the raw
sample fallback. At an informative change point it uses the midpoint while
freezing already usable quiet coordinates; narrowing the interval without
moving the committed epoch preserves the quiet ledger. These bounded rules
identify limits on absence detection when noise changes. The current receiver
uses independent tone-absence windows after positive termination. Measured
RF scope includes 0.5 Hz and 1 ms cases at 22 dB over the 2.4 kHz reference band.
[Current FSK validation](validation.md#fast-constellation-fsk-termination).
Matched 300–2700 Hz bandpass-Gaussian versus white-noise controls at equal
nominal in-band PSD recovered exact authenticated bytes and six-second quiet
for four-tone at 13 and 20 dB and two-tone at 20 dB. They used exact clock and
zero fading, so they cover these controlled noise comparisons only. The exact
white-noise tail still depends on its covariance assumption; projected
coloration vetoes remain diagnostic. See the
[research reconciliation](../_ref/algorithms-fastModem/fast-diffuse-fsk-policy.md).
[Tracked QPSK and four-tone FSK validation](validation.md#fast-tracked-ssb-qpsk-and-radio-cable-admission--30-november-2026),
[two-tone FSK validation](validation.md#fast-bounded-startup-and-synchronization--30-november-2026).

Fast uses bounded training-based synchronization and tracking for single-carrier
QAM reception. The tracked acoustic and SSB presets estimate changing complex
gain from short addressed timing windows. Other qualified spread configurations
can use FSK. [Declared bounds](fast-snr-presets.md#current-diffuse-channel-rule).

Acquisition training lasts at least 3 seconds for Speakers / mic · short,
20 seconds for other clean profiles, and 40 seconds for FSK or a selected
adverse spread condition. The current FSK schedule sends 750 addressed
settling symbols, a 48-symbol opening, twelve training groups, then 15
nonce groups for 4-FSK or 30 for 2-FSK. Every group has 28 timing symbols
and 16 source or training positions. The first source symbol follows its
group's timing word at 64.448 or 85.568 seconds, respectively. The receiver
verifies a legal-tone terminal before scoring six seconds of physical quiet.
Cancellation, EOF and receiver timeouts supply neither kind of evidence.

The earlier radio calendar used four OFF symbols, eight sync symbols and up
to sixteen DATA symbols per group. Its fixed intervals contained 1,792
symbols (57.344 s) for four tones and 3,584 symbols (114.688 s) for two tones.
An 18-symbol public preamble followed the 40-second settling interval on the
lowest tone. The old scored-quiet completion guard used a longer transmitter
tail with one quarantine group, two OFF-reference rebuild groups, four
two-group units for minimum quiet, and six additional two-group units for
interrupted scoring. At 28 symbols per group and 31.25 symbols/s, that is
`(3 + 2*(4+6))*28/31.25 = 20.608 s` before clock and support guards. Earlier
four-unit and intermediate six-unit estimates were 9.856 and 13.44 seconds.

Prior-format 0.5 Hz / 1 ms and 1 Hz / 2 ms simulated holdouts used 48 kHz SSB audio,
two-tone FSK, 20 dB Expected SNR in the 2.4 kHz reference band, 100 ppm nominal
crystal error and zero RF shift. Each recovered exact authenticated content
and scored physical quiet in 29 of 29 trials. The separate one-sided 95%
exact-binomial lower bound for each is 90.19%. These are simulated holdouts,
not certification. Separately, scoped physical proof covers tracked SSB QPSK
at 125/250 symbols/s under the 20 dB SSB reference setting. At the same symbol
rates, tracked 16-QAM passed [simulated holdouts at 26 dB](validation.md#fast-ssb-higher-snr-and-tracked-16-qam).
Actual sensitivity,
broader physical-device performance and service remain unqualified. The
paired finite-Gram test admits two-tone HF Worst, but the shared timing-reserve
gate rejects it; full native 20 dB trials failed DATA/RS and scored no quiet.
See the [30 November validation record](validation.md#fast-bounded-startup-and-synchronization--30-november-2026).
See [Fast operating bounds](fast-mode.md#current-bounded-operating-policy).

Fast's intended scope is bounded synchronous operation, not historical search
or extremely weak reception. A passing component gate or simulated trial does
not establish reception probability, physical-device behavior or complete
service. The failed −10 dB unknown-input point remains unsupported, not an
ongoing campaign. No expanded search campaign or experimental production
dispatch follows from the component calculations.

### Historical FSK geometries and measurements

The following reports preserve their original scope and are not current catalog
or current-mode qualification. The former catalog used seven 6.25-baud modes:
256, 64, 16 or 4 tones at 6.25 Hz spacing, and 64, 16 or 4 tones at 62.5 Hz
spacing. The wider 64-tone choice spanned 3937.5 Hz between tone centers and
could not fit a 2.4 kHz SSB channel. See the original
[diffuse-FSK policy](../_ref/algorithms-fastModem/fast-diffuse-fsk-policy.md).
The earlier four-OFF calendar passed clean fixed-interval real-PCM roundtrips
for those seven modes through both receiver APIs, three strict clean timing
controls, and public/keyed source-codec controls. Seed-461 stationary, interior
white/colored, and terminal-noise-rise controls also completed on actual quiet;
weak sections retained errors/erasures. These are scoped component results.

Two earlier simulated FSK trials recovered exact text and physical quiet at RF
0 and 30 MHz under 10 Hz / 3 ms, using prior 16-wide geometry; the 30 MHz case
incurred a 76.944-second receiver push and was not real-time. The RF30 4-wide
bounded service check failed the one-second push budget (1.874422377 s maximum
push; 1.958 s total receiver work). A normal 7.074 MHz, 20 dB Auto 4-wide
simulated point passed one bounded service case under that former geometry.
None qualifies a current catalog mode, broader diffuse channel or physical
hardware. These results and limits remain in the
[validation record](validation.md#fast-channel-defaults-and-receiver-consolidation--29-november-2026).

An additional −10 dB coded source set passed at zero prefix. A fresh
137-sample-prefix 16-wide case first missed timing by 343 samples because its
local search window omitted the true origin; the matched union-window repair
passed that case at 17 samples, with clean-zero and noisy 7679-sample-prefix
controls also within the 31-sample bound. This does not qualify clock error or
the full admitted CFO range. Exact source/executable provenance and the
original failure are retained in the
[native compatibility record](../_ref/algorithms-fastModem/fast-fsk-compatibility.md).
Only qualified Fast geometries may be used with declared spread. The
acoustic OFDM geometries and tracked QAM profiles each have their own
limits. The Slow 0.1Hz and Fast 1Hz selective-AM
diagnostics use the native three-band finite delayed filter with sinusoidal
coefficients. Its branches are centered on the active occupied-band center,
spaced by `max(occupied_bandwidth_hz/3, 10Hz)`, and use independent seeded
phases. Each applies both diagnostics. The filter runs before oscillator and
noise processing and drains its own delayed tail. Selective AM applies only
in manual Simulation and explicitly started loopback tests. The receiver
uses its separate Doppler/delay declaration for bounds and Auto selection.
The initial SSB
selective-AM value is None.

Historical finite-window and sample-rate checks for the seven former FSK modes
are preserved in the dated research and local-evidence records; they are not
admission values for today's two-mode catalog. The current known-C/N0 gate and
work checks are described in [Fast mode](fast-mode.md). Current-mode performance is
not established by those earlier raw-clock or calendar results.

The former calendar, rate and guard calculations are retained as dated
implementation evidence only. Its fixed-interval counts were 448, 606, 896
and 1792 symbols. Relative to its predecessor, nominal throughput was 25/28
(about 10.7%) lower. The change addressed an EOF-noise transition that could
not rebuild K=8 references before the anchor aged out under the former
four-second cadence. Quarantining one group, requiring two reference groups
and then two quiet groups took 22.4 seconds; the next anchor at 24.96 seconds
left 7.04 seconds inside the then-used 32-second physical guard. Alarm
dimensions were N=3220 for normal modes and N=5004 for M=64. These are
design/implementation figures, not current alarm or completion guards.

**Live loopback test** uses physical audio capture and playback with the Fast
receiver. Transmit power, path loss and modeled receiver noise are Simulation
assumptions: in Live loopback they are disabled and retained and do not alter the
playback signal or captured input. Only an explicitly started test copies the
declared oscillator, delay/Doppler-spread and selective-AM effects into the
waveform before the DAC as synthetic stress; the copied search margin is one
because margin affects receiver bounds only. Idle loopback monitoring and
ordinary Live use clean input. Playback uses the selected TX
volume and does not change the system mixer or apply an automatic gain change.
The selected nonempty Console text or file is preflighted before audio opens;
it is neither truncated nor replaced by a fixture. Capture must start within
5 seconds. Loopback preflights the exact compressed source asynchronously and
cancellably before opening audio. All formats use a 1,200-second hard cap. The
audio budget is derived from the prepared source plus capture preroll, clock
correction, channel and filter tails, and completion grace. Its wall budget
includes source preparation. After the full emitted source and canonical quiet tail, at
most 2 seconds of captured samples are allowed for receiver completion. This
grace can only report failure; it cannot synthesize physical completion.
Silence is maintained during this wait to avoid waiting indefinitely for audio
server playback drain. Progress distinguishes audio samples queued for playback
from samples captured at the receiver. The queued count includes silence and
does not confirm speaker output. A verified result becomes an ordinary Signals
or Files record with LOOPBACK TEST provenance only after physical completion,
integrity checks and exact comparison with the selected source. Public checksums
do not authenticate a sender; encrypted mode requires authentication. Live
loopback's synthetic effects describe a modeled stress overlaid on an acoustic
path, not RF propagation performance.

Acoustic FSK can score six seconds of valid-symbol absence during the active
terminal noise. Simulation and the loopback evaluator check the separate
modeled end of DATA influence, including the selected converter and modeled
propagation support. The source receipt can reject an early test result. The
receiver still scores completion independently from its captured samples.

While Live loopback mode is selected and idle, the GUI runs ordinary receive-only
monitoring. Before a test, that session closes so the bounded duplex test can
own the device; monitoring restarts afterward. Tab switches do not stop it, and
switching to another modem releases an idle Fast capture for the shared audio
handoff. Ordinary **Live audio** also uses the selected device without the
synthetic propagation or noise model. Realized channel reports never select
receiver geometry or establish physical completion; declared assumptions can
select the deterministic local Auto profile. Profile and waveform changes
revalidate the declarations. An invalid receiver declaration reports the
required frequency range, available sampled band and oscillator/channel
allowances, and blocks listening and transmission in every mode while leaving
fields editable. Invalid injected test effects disable Simulation and explicit
loopback, but not ordinary Live. Earlier 231-baud and 1,000-baud acoustic QAM
Gaussian-ray trials, including their passes and failures, are historical.
Current spread-QPSK admission applies to the tracked narrow SSB geometry.
The original acoustic geometries and limits remain in the
[scoped acoustic results](fast-acoustic-short.md#earlier-validation-evidence)
and [validation record](validation.md).
See [Fast mode](fast-mode.md#fast-simulation) for the test workflow and limits.

## Robust simulator boundary

Robust prepares the shared transmit waveform and public receiver bounds from
local settings before drawing the simulation's oscillator errors and arrival
offset. The sampled channel draws the echo delay after it receives the
transmitter's source. It applies delay, Doppler and the other selected effects
to that source on its way to the receiver. The transmit calendar and DATA
samples use only the agreed profile. The configured simulation gives the
receiver the agreed calendar and the expected noise variance from the link
budget. Exact simulated arrival and sample-clock values also position the
display replay. [Profile preparation](https://github.com/mirage335-colossus/pumpModem/blob/3493d4fc6c30749ec881cd23db03bbe30159f198/src/robust_profile.cpp)
· [Simulation and replay](https://github.com/mirage335-colossus/pumpModem/blob/3493d4fc6c30749ec881cd23db03bbe30159f198/src/live.cpp)

A native regression uses the 6 kHz, 3.6 Hz Helper-off profile with HF Worst,
Each 65%, 30 MHz shift and GPSDO XO. Two seeds vary both endpoint clocks, the
arrival and the realized echo delay. With the thermal noise seed held fixed,
the receiver I/Q differs. Both simulations agree with live preparation on
the first two transmit slot coordinates and all 192,000 checked pre-channel
samples through the first DATA onset. The check covers waveform provenance
and uses no receiver scoring. [Native regression](https://github.com/mirage335-colossus/pumpModem/blob/3493d4fc6c30749ec881cd23db03bbe30159f198/tests/test_gui_robust_live.cpp)
· [Cause of the inter-bit gap](symbol-burst.md#baseline-timing-with-helper-off)

## Baseline and channel stages

`StreamChannelConfig::effects` selects the shared synthetic impairments.
Zero-valued spread and perturbation settings with noise disabled are an
explicit channel baseline. Defaults are simulation settings, not calibrated
field conditions. Keep the complete emitted waveform as input: channel
propagation acts on the sum and does not identify or decode carrier streams.

The channel may model transmitter and receiver oscillator error, sampled
two-ray excess delay and Doppler separation, frequency-selective perturbation,
receiver noise, optional physical-path evolution, sampled frontends, and
observation erasures. Their parameters and independent seed roots are declared
in `SimulationConfig`, `PathEvolutionConfig`, `SelectiveModelConfig`, and
`SampledFrontendConfig`. The models are explicit synthetic assumptions, not
measurements of a named device or propagation path. Record the full config,
waveform format, seed roots, and source revision with results.

`StreamingChannel::read` preserves state across chunks. Noise, path, and
frontend states advance through actual channel processing even when an
observation is marked erased. The stream preserves delayed echoes and filter
decay tails; do not truncate at the emitted source endpoint. Its report
separates source length, complete output, tail, observation padding, erased
samples, converter clipping, and model diagnostics.

## Stream evaluation, workers and capture identity

A capture is identified by the SHA-256 of its samples and validity mask, and
validation records cite those hashes. The channel and the pattern source
therefore keep every floating-point operation and its order. Reordering one
sum, or replacing a library call by an identity, changes the low bits of the
samples and makes every earlier capture a different input. The changes below
left the arithmetic alone and changed where and how often it runs.
[Measurements and checks](validation.md#simulator-throughput-and-capture-identity--20-november-2026).

`StreamingChannel::read` prepares its rows in blocks of at most 128, or 1,024
with workers. For each block it generates the source history that the last
row needs, evaluates the terms that depend on a row's index alone, and then
advances the sequential states row by row in the original order. A read still
consumes the emitted source exactly as far as its own rows need, which the
GUI session relies on when it reports transmit progress after each read.

- **Independent rows.** The two sixteen-tap source interpolations and the
  fixed-time ray and selective coefficients of a row read only its index and
  the generated history, so rows can be evaluated in any order. The
  interpolations were 31–48% of the simulator's time on the matched captures
  and the selective coefficients 13% of the severe one.
- **Silence.** An interpolation whose sixteen history samples are all zero
  returns zero without evaluating its 48 sines and cosines. Every product is
  a zero, the sum starts at and stays positive zero, and the coefficient sum
  is within 1.3e-4 of one, so the quotient is that same zero.
- **Repeated values.** Coordinates and rotations that are the same for every
  row are computed once with their original operand order. A bounded curve
  keeps its two knot values for the interval it is in, and the pattern source
  keeps the coefficients of the sixteen or seventeen cells under its pulse,
  which change once in 10,000 samples at 3.6 Hz.
- **Rounding.** Floors, ceilings and integer conversions of `long double`
  coordinates use forms that return the standard values without switching
  the x87 rounding mode. Those switches are the likely explanation of the
  40% difference between binaries with equal simulator objects.
  [Mechanism and guidance](triad-performance.md#code-placement-and-x87-rounding-mode-switches).
- **Unread work.** The delayed interpolation runs only when a two-ray or
  bounded law reads it, which removes 48 of the 96 sines and cosines of a
  row on the unspread stable and five-slot message captures. Rows carry their
  echo delay into the sequential pass instead of evaluating the path again;
  a row whose coordinates failed is evaluated again, so the failure is
  reported at the same row. The selective filter updates and renormalizes
  its phases only for the sinusoidal law. Without FHSS the transmit dwell
  index is skipped when a bound found at construction proves that every
  transmit calendar coordinate converts.

`StreamChannelConfig::lanes` lends a channel the caller's workers. Up to
sixteen pool jobs claim a block's rows in shrinking runs from one counter,
then fixed chunks of the staged chains below, so a job that starts late,
such as the one after the pass, takes only what is left. Rows can be
prepared in any order and by any reader copy; runs are claimed in order, so
every row before a recorded failure is prepared. One further job each
advances the two bounded path trajectories through the block. None of these
states reads the signal, so their values depend on the row alone.

The receiver oscillator, the thermal noise and, on the split path below,
the transmit oscillator are staged. Each draws its standard normals from one
`std::mt19937_64` through `std::normal_distribution`, which libstdc++
evaluates by the polar method in pairs. Only the acceptance loop over the
engine's canonical uniforms depends on earlier draws. A pair's two values,
`y*m` and `x*m` with `m = sqrt(-2 log r2 / r2)`, depend on that pair alone.
[`GaussianStream`](https://github.com/mirage335-colossus/pumpModem/blob/3493d4fc6c30749ec881cd23db03bbe30159f198/src/triad_gaussian_stream.hpp) runs the loop in order
and forms accepted pairs anywhere, with the library's operations in its
order. One job per chain accepts the draws, and one job per oscillator runs
its recurrence: the FHSS dwell phase, the white, random-walk and flicker
frequency, the Wiener step and the `remainder` of the phase, then the white
PM draw. The pool jobs form the draws and the rotations. Every stage reads
what the blocks before left: a block's jobs form the rotations of its own
items, carry the recurrence one block further, and form and accept draws two
and three blocks ahead, in rings charged to `channel_workspace_bytes`. A
chain that is behind catches up on the reader first. An oscillator item that
fails in its recurrence is recorded and reported where the unbatched reader
meets it. Draw for draw, the stream equals the distribution: the channel test
checks about 400,000 draws on each of four seeds with pairs formed out of
order, and a one-off check matched 10^8 draws on each of seven seeds. The
split is used only with libstdc++, and only after the first 1,024 draws of
three seeds, formed this way, equal the compiled distribution's at first use;
the channel test fails if a libstdc++ build no longer selects it. Otherwise,
as with other standard libraries, the acceptance job runs the distribution
whole, which stays exact but sequential.

The next block's source history is generated on one of two paths:

- **Split.** When the source offers `EmittedSource::readers` and neither a
  converter nor diagnostic I/Q noise reads source values, or when the signal
  is disabled, the transmit oscillator is staged. Its rotations,
  `signal_gain * polar(phase + white_pm)`, have the same operations and
  random-number order. Up to eight readers evaluate disjoint
  parts of the source range at once. The owner then accounts the samples in
  order exactly as `sample_at` would: forward cursor, stop checks every 256
  samples, slot transitions and the DATA and Helper energy sums. The
  earliest failure wins, the oscillator ahead of the source at the same
  index. Each block's sequential pass runs as one more job beside the
  preparation of the read's next block. The read's last block, and a block
  with a recorded failure, is passed alone. A pass that fails inside that
  overlap discards the range evaluated beside it, so the emission report
  equals a lone reader's.
- **Fused.** Without readers, with a converter or diagnostic noise, or with
  a lone reader, one job generates the source and transmit oscillator chain
  of the next block in the original order.

`Emission` gives each reader its own DATA `PatternSource` for each slot and
its own Helper `Generator`, and the probe's composite source forwards to
every component's readers, including the interferer. `EmissionOptions::lanes`
evaluates the 32,768-node DATA power reference, the sixteen-tile
`bounded_tile_power` and the Helper reference norms in parts, each with its
own source and per-part copies bounded to 32 MiB; the sums keep node and tile
order. The receiver's `data_power_reference` stays sequential.

The reader applies the prepared terms in order with the selective filter,
front end, gain control and report sums. Samples, masks and reports are
identical for every worker count. Two things differ from a lone reader: the
source, its readers and the sequential pass can run on a worker, and a read
that fails ends the channel. The probe lends the receiver's executor, whose
workers are idle while the capture is generated. It charges their stacks to
its memory limit before it sizes its two read buffers, which start at 4,096
rows and grow to at most 65,536, so a larger read never removes a simulator
worker. Its SHA-256, copy and spool append run in 4,096-row pieces, one
piece as an extra job of each lent preparation. The workspace grows with
workers: at 16 workers `channel_workspace_bytes` rose from 314,897 to
1,640,313 on the stable capture and from 3,281,961 to 26,279,953 on the FHSS
capture, whose readers copy the pattern-source caches, all inside the 65 MiB
channel bound. The staged chains' rings take about
`lead × (56 × draws + 120)` bytes per oscillator chain and
`lead × 2 × 56` bytes for the thermal noise, where `draws` is four plus the
oscillator's flicker bands and `lead` is the block of up to 1,024 rows, or
the 2,064-row transmit lookahead on the split path. On the matched captures
that added about 1.1 MB at 12 workers: 1,639,865 → 2,759,425 bytes on the
stable capture and 26,241,105 → 27,360,665 on the FHSS capture. With 64
flicker bands on both oscillators and the split transmit path it is about
12 MB, so a large selective or FHSS-reader channel that no longer fits in
the 65 MiB bound drops its source readers, then its lanes, with the same
values. A lone reader carries 8,176 more bytes, the idle chain objects.
Finite GUI and lab simulations can stage channel preparation with the same
native receiver executor. A wave borrows helpers only while no receive slot
is ready or in flight. Once a slot is ready, the simulation controller
prepares its samples serially and the full receiver worker budget is available.
The staged channel and started worker stacks are accounted in the receiver's
memory admission. Before allocating the staged channel, the simulator quotes
each public receive window through the second quiet slot at full worker width.
It checks the endpoints first to catch clock growth quickly, then checks the
interior because the DSP plan can change discretely. The startup planning
budget is 100 ms, checked between quotes. A tight memory limit, cancellation or
an unfinished scan keeps the lone reader. This protects the first preview on
long messages. Reconsider the startup budget using complete simulation time
if these planning calls regularly prevent a useful staging gain. Paced
open-ended noise uses the lone reader.

`triad_receiver_probe --capture-cache DIR` skips the simulator on repeated
receiver runs of one probe binary, such as backend, precision or worker
comparisons on the same capture. The first run stores each capture as
`DIR/<key>.capture`, created privately on POSIX systems (on Windows it
inherits the directory's access control) and renamed into place when
complete. The key is the SHA-256 of the executable's own SHA-256, on Linux
the glibc version and the SHA-256 of each loaded C, math, C++ and GCC
runtime library and the dynamic loader, the CPU features and
`GLIBC_TUNABLES` value that select glibc's math variants (on x86, FMA, FMA4
and AVX2; receipt `key_math_dispatch`), the command, every given option
except those that select receiver arithmetic, backends, allocation, budgets
or deadlines, and the generating call's extent, episodes and interferer.
Receipts name the covered libraries under `key_runtime_libraries`; on other
systems `key_binds` says only the executable is covered, so remove `DIR`
after any runtime library update there. A later run with the same key reads
the file instead of simulating. Before any receiver work it checks the
magic, version and header size, the header's own SHA-256 (taken with that
field zeroed, so it covers the capture SHA-256 and every report field), the
canonical encoding, key, extent, exact length, each validity byte and the
rows' SHA-256, and it fails on any difference. The capture keeps the same
budgets, memory preflight and spool path; the file is charged to the spool
budget for a spooled capture and to the sample budget for one held in RAM.
Reports say `"source": "reused"` under `observation.capture_cache`, keep
`observation.input_sha256`, report `observation.channel_workspace_bytes` as
null because no channel ran, and replace the `simulator` phase by
`capture_reuse`, which keeps the generating run's workspace as
`stored_channel_workspace_bytes`. A rebuilt probe has another key and never
reuses a capture. The file proves integrity, not provenance, so keep `DIR`
private, for example under ignored `local-evidence/`, and remove it when its
comparison ends. A killed run can leave a `<key>.capture.tmp-*` file, which
no run reads; delete those when no probe is writing. On the 5650U the severe
capture's 20.7 MB file was read and verified in 0.03 s and the five-slot
message's 106 MB in 0.27 s, and the receiver receipts equaled those of the
run that generated them apart from timings and run-dependent memory fields.

With lanes, prepared rows also carry their physical time into the pass,
which reads the receiver's dwell index from its staged recurrence. When the
selective filter's shortest lag reaches back past two blocks, which holds
for the matched captures (2,666 rows at 0.75 Hz spacing and 6 kHz against two
1,024-row blocks), the pool also evaluates its two delayed branches, an
eight-tap FIR over rows that earlier passes filtered, with the filter's
operations in their order. The pass keeps the branch combine, the report
sums and every recurrence: the Gaussian FIR path law, the
Ornstein–Uhlenbeck ray gains, the sinusoidal selective phases, the bounded
path trajectories' diagnostics and the sampled front end.

Before the staged chains, with twelve workers on the Ryzen 5 PRO 5650U the
severe slot took 0.56–0.63 s against 1.06 s before the readers and the
overlapped pass, and twenty-four workers were no faster
([measurements](validation.md#exact-receiver-and-simulator-speedups--20-november-2026)).
A section-timed copy then showed that the receiver oscillator chain bounded
the stable and five-slot message captures, 212 µs of each 244–247 µs block,
and that on the severe capture the busiest lane ran the 276 µs pass and then
a 237 µs rows job. Larger blocks did not help. The staged chains and the
pool remove those dependencies without changing a sample. On the 5650U with
no other agents running, three alternated pairs per cell, the `simulator`
phase fell by about 10% on the severe capture at twelve workers
(0.579–0.587 s to 0.522–0.531 s) and 7% on the quiet capture at
twenty-four, in every pair, and by 2–19% (median 8%) on the severe capture at
twenty-four. The stable capture, which the receiver chain bounds, gained
1–5% at twelve workers, below the predeclared 3% median threshold, and ran
2–13% slower at twenty-four. Those two twenty-four-worker cells had up to
one CPU of other load in some runs, so they are indicative. Four workers were
unchanged
([measurements](validation.md#gpu-offload-survey-and-gated-device-routes--20-november-2026)).
The Blackwell host's EPYC is not yet measured. On the severe capture the
pass and the two bounded path trajectory jobs, about 150 µs each, are the
likely next bound; moving the pre-selective products out of the pass would
need those trajectories staged a block ahead too.

Proposals that change sample values, measured and not adopted:

| Proposal | What changes | Measured or estimated gain |
| --- | --- | --- |
| Interpolation coefficients from one sine and one sine/cosine pair per coordinate, with angle sums for the sixteen taps | Coefficients differ by at most 3.3e-16 and their sum by 1.1e-15, so every sample with signal changes in its last bits | Measured on the 5650U: the severe slot from 2.70–2.73 s to 1.78–1.79 s with one worker and from 1.05–1.06 s to 0.89–0.90 s with twelve; the stable slot from 2.04–2.14 s to 1.15–1.16 s with one worker |
| Gaussian draws from a table method in place of the standard library's polar method | Every noise and oscillator draw, so each capture becomes another realization of the same laws | Estimated: ten draws per sample cost about 24 ns each. They are about a tenth of a lone reader's severe slot and most of the oscillator and noise jobs. Not implemented |
| A tabulated polyphase interpolation kernel | Coefficients to the table's accuracy | Not measured. It removes the remaining interpolation arithmetic, which workers already absorb |

Adopting any of them needs new capture hashes for every record that cites
one, so it belongs with a change that already invalidates them.

A change to this code is checked against the build before it, not against a
description. Run both on every path law, with and without workers and with
small and large reads, and compare samples, masks and reports bit for bit.
[`test_triad_v3_channel`](https://github.com/mirage335-colossus/pumpModem/blob/3493d4fc6c30749ec881cd23db03bbe30159f198/tests/test_triad_v3_channel.cpp) keeps the parts
that need no second build: workers against the lone reader, blocks against
single rows, a source failure in the middle of a block, and the rounding
forms against the standard ones. The validation record lists the configurations that the current
code was compared on.

## Robust GUI changing-channel realization

The Robust GUI now treats the selected spread as support for a changing
synthetic realization. `HF Worst` declares 7 ms excess-delay support and
30 Hz differential Doppler before the configured margin. One echo delay is
drawn inside that support. The receiver does not use the realized delay; it
scores separately declared bounded delay bases.
Its echo/direct amplitude ratio varies smoothly between zero and one, and
its instantaneous frequency varies within the signed Doppler support.
The two path powers sum to one before their interference and selective
filtering; the direct path stays present. Effective delay spread changes with
the echo power. This is not rapid physical motion of a millisecond-delay path.

The selected spread Doppler also supplies a common atmospheric excursion
allowance; the magnitude in the explicit Doppler field adds to it. Thus
HF Worst still permits common frequency motion with exact oscillators and
the explicit Doppler at zero. The explicit field no longer selects one
constant simulated offset. Echo
and common frequency are integrated into continuous phase, with independent
seed domains and no resets across reads and public slots throughout one emitted
source. A separate simulation creates fresh channel state. Common wander and
relative echo Doppler add: at HF Worst with 3× margin and explicit Doppler zero,
the direct path can reach ±90 Hz and the echo ±180 Hz absolute shift. Capture
allowances account for this sum. Common wander, echo strength and echo frequency
use smooth independently drawn knots at `max(1, 1/max(bound, 1/3600))`
seconds. These are reproducible synthetic timescales, not a calibrated HF
law. The report distinguishes configured bounds from extrema actually visited;
a short realization need not visit the extremes.

Selected amplitude perturbations use the existing bounded Gaussian-erf
coefficient law. Slow and fast depths remain separate (Each 65% sets both to
0.65); they do not promise a total ±65% waveform envelope. The underlying fast
spectral width is one tenth of the existing selected modulation allowance,
with slow width another factor of ten smaller. This matches the channel's
ten-width-per-edge capture convention without enlarging the GUI's declared
audio passband. That convention is an allowance for spectral tails, not a
hard bandlimit. Off retains exact bypass.

Robust Setup's minimum DATA carrier spacing changes where the waveform samples
this response in frequency. The GUI's synthetic selective correlation scale
continues to follow the nominal single-carrier pulse width, so changing the
minimum alone does not retune the filter taps. Receiver delay hypotheses and
capture tail bounds use the same pulse-derived scale.

Low-level `StreamingChannel` defaults retain the fixed two-ray diagnostic
control; `PathEvolutionConfig` explicitly enables bounded echo variation and
common wander. A single channel instance processes the entire emitted composite,
including Helper, silence, delayed tails and erased observations. The waveform
generator and real playback remain clean. **Simulation = No** bypasses synthetic
effects in both duplex states; **Live/Duplex** changes capture ownership.

The default two-path realization does not cover direct-path disappearance, arbitrary
diffuse scattering, all independent carrier fades or arbitrary variation rates.
Other native path laws remain available as independent stresses. Simulation
support and a receiver parameter are not themselves a reception guarantee.
See [research reconciliation](triad-stochastic.md#nonstationary-channel-research-reconciliation)
for the distinctions and contrary findings that guide qualification.

The native bounded-ray simulator also supports an explicit fixed direct-power
fraction for independent qualification. It replaces only the normalized ray
amplitudes with `sqrt(p)` and `sqrt(1-p)`, retaining the same delay, integrated
common/relative frequency, selective filtering, noise and advancing random
state. It is available only with the bounded-ray law; the default GUI law and
its arithmetic remain unchanged. Reports identify fixed direct/delayed powers
and actual echo/direct amplitude ratio, with a null ratio at zero direct
power. Both endpoint histories and tails remain present in the simulation's
support accounting. Bounded-ray reports also record simultaneous common-plus-
relative Doppler extrema in physical Hz over the full processed history,
including preroll and silence. These exclude static Doppler, oscillator,
diurnal and selective terms and precede receiver-clock scaling; a zero-power
ray still has a reported trajectory. They are not selected-bit or measured
received-carrier extrema. This enables delayed-dominant or missing-direct stress
without claiming that a selected power ratio, seeded delay or motion law is a
calibrated channel replay. See the
[measured motivation and limits](../_appraisal/highFidelity-triple_Robust_Modem/research-reconciliation.md#persistent-path-ordering-clock-age-and-noise).

### Midlatitude moderate HF

The Robust spread preset **HF typical 0.5Hz 1ms**
(`hf-midlatitude-moderate`) uses two independent, equal-mean-power Gaussian
fading paths at 0 and 1 ms. Each path has a 0.5 Hz full 2σ Doppler
power-spectrum width. This is the midlatitude moderate test law in
[ITU-R F.1487 Annex 3](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf).
The separate **HF moderate 10Hz 6ms** preset retains its bounded echo and
common wander. HF typical starts with selective amplitude perturbation
Off. An explicit selection still applies, as does any explicit Doppler.

At Off, the two delayed copies still add coherently. The relative phase
changes by `2π Δf τ` across a frequency separation `Δf`. The 1 ms delay
therefore makes different frequency components reinforce or cancel at the
same instant. The 0.5 Hz Doppler width governs how the path gains evolve
over time. For equal, independent Gaussian paths the ideal received-power
correlation is `cos²(π Δf τ)`. At 265 Hz DATA carrier spacing it is about
0.45 between neighbors and 0.009 across the 530 Hz outer span. At 7.5 Hz
natural spacing it is about 0.998 across the 15 Hz outer span.

A bounded native check replayed individual tones with the same path
seed and both added perturbation and receiver noise off. The complex
gains at ±265 Hz matched the 1 ms two-path response within 1e−12.
The zero-delay control produced equal complex gains at the two frequencies
within 1e−15. These are channel-mechanism checks. The five-seed message
test used 7.5 Hz spacing. The separate 265 Hz message check used one seed.
Keep the compact `local-evidence/hf-typical-selectivity-u84gtfpl` receipt
until a superseding native channel check records the same comparison.
[Receiver test coverage](../_appraisal/highFidelity-triple_Robust_Modem/hf-validation.md#moderate-continental-and-atlantic-hf)

The extra control applies a separate time-varying dispersive filter.
Its coefficients and frequency scale are synthetic stress settings.
Watterson's selected Illinois–Colorado measurements contained three or
four unequal propagation modes and 20–100 µs of delay smear within a mode.
Additional, weaker or moving paths can change the frequency correlation
predicted by the two-ray preset. Those measurements give no additional-AM
percentage for this control. [Measured path summaries](https://its.ntia.gov/publications/download/87-221_ocr.pdf)

The receiver scores the nominal 1 ms path spacing with time-varying gain.
Search Margin expands the public delay support and spectral allowance
while preserving the two physical ray delays and their fading widths.
At the GUI's default Margin 3 the receiver reserves 3 ms of excess delay,
an additional ±3 Hz for the search center and 4.5 Hz of total atmospheric
allowance per band edge before oscillator, explicit Doppler and optional
selective-modulation terms. The receiver can use up to 0.25 Hz of the
existing center allowance for a linear-drift fallback. Margin 1 supplies no
extra drift allowance. The Gaussian simulator remains centered unless
explicit Doppler is set. A different actual tap spacing can require its
own channel calibration. The Doppler width describes the model's power
spectrum, and 1 ms is its nominal path spacing. The search allowance has
no associated percentile of ionospheric conditions or message delivery rate.

The high-fidelity appraisal also provides continental models derived from
measured delay/Doppler summaries and eastbound and westbound Atlantic
engineering cases with independent realizations. The Atlantic cases
assume a usable 12 MHz path and share a reciprocal multipath model.
[Regional HF validation](../_appraisal/highFidelity-triple_Robust_Modem/hf-validation.md#moderate-continental-and-atlantic-hf)

### Distinguish HF stress profiles

GUI **HF Worst** and appraisal `hf-disturbed` share nominal 7 ms / 30 Hz
labels, but are different channel laws. GUI values are pre-margin support;
Margin 3 declares 21 ms / 90 Hz, and the changing realization includes common
frequency wander as well as relative echo motion (the direct ray can reach
±90 Hz and the echo ±180 Hz). The standard `hf-disturbed` case is the existing
fixed-grid Gaussian comparison: two independent zero-mean proper-complex taps
at 0 and 7 ms, each with 30 Hz full 2σ power-spectrum width. It does not add the
GUI's common-wander mechanism or define a new channel law; see the [HF model
catalog](../_appraisal/highFidelity-triple_Robust_Modem/models.md#hf-standard-and-nonstationary-controls).
ITU-R F.1487 Annex 3 calls 2σ the frequency-spread convention and lists
high-latitude disturbed at 7 ms / 30 Hz, while disturbed NVIS is 7 ms / 1 Hz
with a groundwave component added only if required [F.1487 Annex 3](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf).

A separate moving-plasma two-hop realization produced about 0.17 Hz frequency
excursion and 0.325 ms delay with zero declared GUI spread and a 5 Hz receiver
allowance. Its small delay/Doppler spread does not remove its deep cancellation
or weak-reception failures, but it is not a severe-spread qualification.
Keep the channel's realized spectrum distinct from its declared
search/capture allowance: test calm realizations inside broad public bounds as
well as separate severe statistical and moving-plasma cases. Neither profile
guarantees a fixed transmission time, energy, or reception outcome relative to
AWGN.

### Noise and frequency assumptions in the 2 mW HF tests

The November 2026 HF comparisons kept the same broad receiver search for
all three physical channels. Stable controls disabled simulated path motion,
delay spread and selective modulation while retaining oscillator errors and
receiver noise. The Gaussian comparison replaced the GUI path evolution with
the independent 0/7 ms fading taps described above and retained Each 65%
modulation on the signal. The two hobbyist GPSDO XO presets provided
illustrative 0.0001 ppm accuracy and 0.5°/√s phase-diffusion parameters.
The 30 MHz translation and 1,725 Hz upper-sideband tone implied a nominal
30.001725 MHz carrier coordinate. Fake FCC applied its dwell envelope in
baseband. [Oscillator conventions](oscillator-models.md#independent-physical-quantities)
and [editable HF trials](../_tests-RobustModem-HF-simulations-2026-11-18.md).

The assumed −164 dBm/Hz equivalent receiver-input background was realized as
proper-complex Gaussian white noise. At 2 mW and 180 dB loss, the nominal
C/N₀ was −12.9897 dB-Hz. The native 6,000 Hz complex stream therefore used
normalized variance `6000 / 10^(-12.9897/10) ≈ 119432`. A site estimate
requires the actual RF band, latitude, longitude, month, hour and local noise
environment. Relating that estimate to the receiver input requires the
antenna and feeder response, bandwidth and receiver noise. Qualifying
lightning impulses, local interference or front-end overload additionally
requires a measured episode or declared amplitude, timing and equipment
model, with a stated severity percentile or other selection rule.
These effects remain unmeasured in the HF trials.
[ITU-R P.372 radio noise](https://www.itu.int/rec/R-REC-P.372-18-202609-I/en)
and [ITU-R Study Group 3 calculation inputs](https://github.com/ITU-R-Study-Group-3/ITU-R-HF/blob/master/P372/Src/AtmosPlots/README.txt).

The separate `noise-bursts` appraisal fixes its colored and impulse terms
to the white variance at +32 dB-Hz. Their combined mean power is about 1.25
times that reference variance. Within that fixture, entering −12.9897 dB-Hz
for the white term would put their combined mean about 44.02 dB below it
(`10 log10(1.25) − 12.9897 − 32`). That calculation describes the fixture's
scaling. Receiver errors still depend on burst peaks and correlation. At the
original +32 reference the five-slot noise-only trial produced five false
DATA decisions. On that same capture a diagnostic 128.735× receiver variance
gave five quiet decisions and recovered the wanted message on the paired
capture. This calibration applied to that constructed noise process.
A site-matched impulsive-noise comparison would need wanted
and silent episodes covering the same physical quiet slots.
[Noise fixture definition](../_appraisal/highFidelity-triple_Robust_Modem/models.md#noise-and-equipment-controls)
and [quiet-slot outcomes](validation.md#persistent-channel-and-calendar-age-follow-through--17-november-2026).

## Interpretation limits

- The fixed two-ray control has equal-power direct and delayed rays; the GUI
  changing realization varies their ratio. Neither is a measured delay or
  scattering spectrum. Static separation and selected
  stochastic ray evolution are distinct assumptions.
- Selective perturbation is a synthetic signal-level stress model. It is not a
  calibrated per-carrier fading prediction, and its diagnostic energy reports
  are not receiver estimates.
- Gaussian and OU path models have their stated finite implementations and
  capture assumptions. A spectral allowance is not a hard bandlimit or proof
  that a narrow sample rate captures all useful energy.
- Narrow complex-I/Q diagnostic noise is not full-rate audio/DAC noise; the
  two have different bandwidths and cannot be equated by variance alone.
- Simulation results show behavior under the recorded model and inputs. They
  do not substitute for field measurements, physical-device checks, or
  receiver-system qualification.

For concise retained experimental findings and their dated evidence, see the
[triad channel technique summaries](triad-stochastic.md) and
[validation record](validation.md#historical-provenance). The abbreviated
performance method is documented in
[`triad-performance.md`](triad-performance.md); no full or sustained campaign
is a fallback for it.
