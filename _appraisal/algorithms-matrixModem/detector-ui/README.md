# Matrix FSK detector display prototype

Build the handoff around **a runnable C++ prototype in the application's pinned
FLTK toolkit, backed by deterministic snapshots from the native receiver**.
The executable gives an implementation agent the actual layout, coordinate
mapping, control behavior and missing-data states. This guide defines the
numerical meanings, and a screenshot records the appearance at a known size.
A sketch can settle layout quickly. An executable replay also settles
resizing, selection and whether the phase and boxes refer to the same
observation as the receiver's score.

The current source is the [native HF reference experiment](../block-reception/README.md#implementation-status).
The prototype includes configured-calendar comparisons and a bounded unknown-start
simulation. Both use surrogate Matrix schedules, deterministic complex-baseband
fixtures, and FHSS off. The executable opens no audio devices. Interoperable framing,
field sensitivity, and sustained service remain separate qualification requirements.

[Detector phase, visibility and service research](../../../_ref/algorithms-matrixModem/fsk-detector-display.md)
· [Prototype source](mockup.cpp) · [Snapshot interface](replay.hpp)

## Run the native mockup

From the repository root, reuse the normal FLTK build. Run `./build.sh` first
if `build/dev/third_party/fltk/FLTKConfig.cmake` and its built library are absent.
For a different built profile, set `-DFLTK_DIR=/path/to/built/third_party/fltk`
at CMake configuration. The standalone target also requires OpenSSL 3 Crypto.

```sh
cmake -S _appraisal/algorithms-matrixModem/detector-ui \
  -B /tmp/matrix-detector-ui-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/matrix-detector-ui-build
/tmp/matrix-detector-ui-build/matrix-detector-mockup
```

`-DMATRIX_VULKAN=AUTO` builds the Vulkan scorer when the native Linux or
Windows development dependencies are available. Set `ON` to require those
dependencies, or `OFF` to test a CPU-only build. The optional build uses
Vulkan headers, glslang and SPIRV-Tools. The repository's prepared Linux
Vulkan SDK cache is discovered automatically. A build with Vulkan still
needs a compatible physical device, loader and driver at execution time.
[Native GPU requirements](#blind-word-search-on-cpu-and-gpu)

The default opens the RX weak-tone fixture. `--scenario
weak|phase-reset|quiet|missing` selects an RX fixture. `--scenario tx` opens
Transmit preview with Full amplitude output. `--tx-modeled` opens
the Transmit preview with the modeled receiver source. `--simulate` computes
the unknown-arrival experiment on a native background worker, then starts
source-time playback. `--simulate-blind` is an alias. Use `--simulate-configured`
for the configured-calendar comparison.
`--profile flat|moderate|stressed|diffuse-moderate|diffuse-disturbed`
selects its named channel profile. Accelerated Simulation starts with Diffuse
moderate. The TX command-line preview starts with Two-ray moderate.
`--size 960x740` opens the
minimum layout and `--evidence` opens the per-tone plane when available. Click
a waterfall row to inspect the cell. Use Up and Down to move through cells
while the plot has keyboard focus.

## Modes and dropdowns

`Operating mode` selects `Receive fixture`, `Transmit preview`, `Simulation
(fastest)`, or `Simulation (configured calendar)`. Receive fixture runs one
deterministic input and search, selected with the `RX fixture` dropdown.
Transmit preview and the configured-calendar comparison use a bounded
continuous native trace. With two copies it contains two transmitted
10.24 s words followed by scored quiet words. With four or more copies
it emits one longer word. The trace covers the configured delayed path tail
and allows two full scored quiet observations at the same word length. Radio
shaping bounds the trace to 16 constituent blocks. The 64-copy clean setting
allows up to 131 constituent blocks, including padding for delayed tails and
quiet scoring. Simulation computes the bounded, complete trace on
a native worker as fast as the assigned routes finish. Playback speed controls
only its display clock. In normal Simulation, the DATA detector acquires its time and ordinal
from the received waveform. `Helper Off` is the default and uses the wide DATA
allocation. An enabled Helper may begin ahead of DATA and contribute measured
frequency and phase. See [Blind FSK acquisition](#blind-fsk-acquisition).

In Transmit preview, `TX waterfall source` selects `Full amplitude output` or
`Modeled receiver (real time)`. Full amplitude output is the default. Its
receiver view projects the emitted unit-peak rectangular tones together with
the configured virtual receiver noise. The emission is clean. The display
uses the native FFT of the reference AWGN and adds the ideal aligned tone
coefficient at its scheduled bin before taking power. This preserves the
modeled noise beneath full-scale tones. The native receiver scores the
sampled input generated from the same waveform schedule and noise samples.
Select `FFT bin power` to inspect the detector's actual coded FFT after the
receiver receipt. The waterfall reports the selected bin's numeric level
even when its color saturates. Full amplitude output uses a direct path.

Modeled receiver applies the active channel profile to continuous input,
including its declared oscillator offset and drift, arrival and sample-clock
effects, and either deterministic two-ray Doppler separation or diffuse fading.
A native worker
computes the bounded monitor trace, then Transmit preview advances once at 1×
source time. Changing the view or channel reference preserves that clock.
The operator can inspect history or use `Follow` during or after the
preview. Replay transport belongs to Simulation, which uses this
modeled-receiver path, computes its trace unpaced, then plays it for diagnosis.
`Channel profile` is active in both trace modes.
The current named profile values come from the
native `settings_for()` implementation:

| Profile | Block E/N₀ | Complex-sample noise variance | Oscillator offset | Oscillator drift | Arrival offset | Sample-clock error | Delayed ray | Doppler |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Flat | 26 dB | 0.02 | 0 Hz | 0 Hz/s | 0 samples | 0 ppm | 0 ms | 0 Hz |
| Two-ray moderate | 26 dB | 0.05 | +0.015 Hz | +0.0002 Hz/s | +24 samples | +30 ppm | 2.5 ms | 1.5625 Hz separation |
| Two-ray stressed | 20 dB | 0.1 | +0.04 Hz | +0.001 Hz/s | −40 samples | −100 ppm | 6 ms | 6.25 Hz separation |
| Diffuse moderate | 26 dB | 0.02 | 0 Hz | 0 Hz/s | 0 samples | 0 ppm | 1 ms | 0.5 Hz width |
| Diffuse disturbed | 26 dB | 0.02 | 0 Hz | 0 Hz/s | 0 samples | 0 ppm | 2 ms | 1 Hz width |

Arrival is measured in 3,200-sample/s input samples. The deterministic profiles
specify the frequency separation of their rays. Each diffuse profile has two
independently fading Gaussian rays with equal average power. Its Doppler width is
full 2σ for each ray. The gains evolve continuously and apply to FSK, cover and
Helper together. [Diffuse HF model and limits](../../../_ref/algorithms-matrixModem/fsk-diffuse-cover.md)

For Full amplitude output, the selected profile supplies
the configured virtual noise reference. The emitted waveform stays at unit
peak. The monitor projects the known rectangular waveform and the same
seeded noise realization used by the sampled receiver. The detector FFT,
coherent evidence, and decision come from actual receiver processing. The simulation
derives block E/N₀ from that unity waveform and noise variance. Other profile
impairments apply only to Modeled receiver. `Edit...` opens a custom copy of
the selected profile with fields for nominal block E/N₀, receiver-noise
reference in dBFS/bin, oscillator offset and drift, arrival adjustment in ms,
sample-clock error in ppm, delayed-ray excess delay and the profile's
Doppler separation or diffuse width. It also offers `Receiver strategy`
with `Automatic`, `Tone energy`, `Joint (energy first)`, and `Soft combining`
in modeled runs. Joint can admit a word on coherent evidence if the energy
branch stays below cutoff. Soft combining uses actual float FFT observations,
then chooses the available pilot-informed, phase-stable, or bounded statistical
route and retains diagonal energy. Pilot-assisted operation currently assumes
an aligned configured epoch, nominal sample clock and configured two-path
delay. Its phase weighting uses the measured full-band pilot samples.
Automatic uses the soft receiver for the nominal aligned diffuse profiles
on both the clean 352-position band and the 128-position Helper band. It
also uses soft combining for extended words. For the clean 32-copy
Diffuse moderate profile, Automatic compares the energy, nominal
covariance, static arrival covariance and joint clock/arrival covariance
at one calibrated operating point. It searches −32 to +32 ppm in 4 ppm
steps and midpoint arrivals of ±64 samples in quarter-sample steps
across three FFT apertures. The legacy strategies remain selectable on
two-copy words.

`Label copies` offers 2, 4, 8, 16, 32, and 64 for Automatic or Soft combining.
The last three require Helper and cover to be off. The 160 ms tone dwell and
FSK power stay fixed. Four through 64 copies carry one word across 20.48 to
327.68 s with successive keyed ordinals. The receiver
keeps evidence for all 1,024 candidates until the complete scheduled word.
Earlier 10.24 s portions show their input and a pending word, and neither
admit DATA nor count toward closure. Final soft receipts show the actual
projection at their selected aperture. On a phase-combined decision the
inspector shows the applied tone phases from that portion and the sum over
the entire word. On a timing covariance decision, the phases show the
projections corrected for the winning timing hypothesis. The FFT and tone
boxes use the winning aperture. Full amplitude TX retains the selected airtime and shows
the emitted tones over the modeled reference floor. Typed offsets are part
of the receiver experiment's explicit model. They do not imply autonomous
Helper delay acquisition.
[Fixed-power native sensitivity results](../block-reception/airtime-sensitivity.md)
· [Soft-combining research](../../../_ref/algorithms-matrixModem/fsk-soft-combining.md)
· [Unassisted milliwatt HF measurements](unassisted-link-check.md)
Save validates the complete settings snapshot. Invalid values leave it
unchanged. In Full amplitude output, only the noise-reference field is enabled
and used; channel-effect fields remain visible but disabled. The emitted
waveform stays at unit peak. The displayed floor is the configured reference
used for this seeded virtual receiver input, not a measured live noise floor.
Selecting a named profile restores its preset. These settings remain bounded
experimental inputs, not live modem controls.

Simulation defaults to `3 s`, which plays the entire trace including the final
receipt in three seconds after full-speed computation. Its exact speed choices
are `0.20×`, `1×`, `5×`, `3 s`, and `30 s`. The duration choices fit the full
trace to that elapsed playback duration. Changing speed preserves source
position. `Pause` freezes source time, `Play` resumes it, and `Replay` restarts a
finished simulation. The vertical history scrollbar selects rows in source time.
Manual scroll holds the selected history location at row granularity.
`Follow` resumes tracking the current playback tail. TX output marks can
appear when their source samples are available. The modeled-receiver waterfall
plane appears only after the full public block has arrived and the native
receiver has produced its quantized FFT. TX marks and source IQ use their
actual source sample times. Branch scores, phase and decisions appear only
when the corresponding native search receipt is ready. The full simulation
trace is precomputed, but playback does not reveal future samples or decisions
early.

The controls are conditional. `RX fixture` is active only in Receive fixture.
`TX waterfall source` is active only in Transmit preview. `Channel profile`
and `Edit...` are active in Simulation and Transmit preview. Replay speed and
Pause/Play/Replay are Simulation-only, after its trace is ready. `Follow` and
history inspection remain available in either trace mode. Plane, track and
phase choices affect presentation only.

| Control | Choices | Effect |
| --- | --- | --- |
| **RX fixture** | RX weak tones, RX phase resets, RX quiet input, RX missing input | Available in Receive fixture. Run one seeded native reference fixture. TX expectation is selected by entering Transmit preview. |
| **Detector plane** | Receiver detector, FFT bin power, Per-tone evidence | Receiver detector shows the admitted word and can display above-cutoff coherent evidence for that same word. Inspect another coherent maximum or its phase with the Track control. FFT power and the winning energy aperture's exact 0–15 per-tone evidence remain selectable. |
| **Track** | Automatic, Per-tone maximum, Coherent maximum | Automatic follows the admitted decision and can show local TX planned marks. An explicit branch maximum can inspect an alternate hypothesis, dotted and labelled with its cutoff status. Quiet has no track unless a branch maximum is selected. TX permits inspection of both local receiver branches. |
| **Phase reference** | Corrected, Raw projection | Inspect phase with keyed, timing and carrier corrections or inspect the raw projection. The displayed sum always uses corrected contributions. |
| **TX waterfall source** | Full amplitude output, Modeled receiver (real time) | Active in Transmit preview. The default shows the ideal emitted tones against seeded reference noise. Modeled receiver applies the configured effects. Both views advance once at 1×. |
| **Channel profile** | Flat, HF moderate, HF stressed, Custom | Active for Simulation and Transmit preview. Custom appears after Edit saves a validated settings copy. Parameter values appear in the source status and detail tooltip. |
| **TX power…** | FSK only, Beacon only, Beacon + FSK, Beacon + idle FSK. Cover Off, absolute, relative to FSK, or observer-bin target | Simulation only. Set the radio reference, active FSK power and optional transmitted noise. Use W, mW or dBm for FSK and absolute cover. `Power results` becomes available after the first complete replay where results are supported. |
| **Processing…** | Assignments and reference timings | Inspect CPU stages while simulation runs and retain the completed-run report during replay. Live device counters use the host clock. |
| **Replay speed** | 0.20×, 1×, 5×, 3 s, 30 s | Simulation only. The default is `3 s`. Fixed-duration options play the whole trace in that duration, including its final receipt. Speed changes preserve current source position. |

The window provides `Pause`/`Play`/`Replay` only for Simulation, plus `Follow`
and a vertical source-time history scrollbar. Manual scrolling suspends
following until `Follow` is selected. Transmit preview advances once at real
time and has no replay-on-completion behavior. These controls do not change
detector execution.

The evidence plane and coherent track use different statistics and can use
different sample intervals. Picking the coherent track switches the plane to
FFT bin power. Switching to per-tone evidence clears an explicit coherent
track. The decision view suppresses an overlay when the current plane uses
a different branch. In TX, per-tone evidence selects the local per-tone track.
Missing observations disable plane, track and phase choices. Selecting an RX
case or entering a TX/Simulation mode triggers a native search. Display
choices never re-score an observation. Corrected phase requires keyed coherent
operands from a completed native score. Raw projection is the uncorrected phase view. Label it `Exploratory — below
cutoff` when showing below-threshold candidates; it is not an independent
decision or admission measurement. Missing observations disable phase because no signal
projection exists.

## Blind FSK acquisition

The blind simulation gives the receiver a continuous 71.68 s complex-IQ record.
DATA arrives at a hidden fractional time after a noise preroll. Its two 10.24 s
words have distinct payloads and consecutive ordinals. The receiver knows the
provisioned key, the DATA allocation, a menu of eight initial ordinals, and local
search and channel bounds. The source and evaluator retain the actual arrival,
ordinal, payloads, oscillator settings and channel realization. The default
capture search starts after the 40 ms input guard and covers the first 20 s
with an 18.75 Hz carrier radius. Without Helper, the wide allocation is available. With Helper,
the narrow DATA allocation protects the pilots and Auxiliary.

The acquisition search gathers keyed DATA bins from oversampled FFTs, surveys
time in 40 ms steps, and refines the selected time and carrier using the DATA
tones. Full-word proposals downweight persistent spectral energy and limit the
influence of any one FFT row. The native soft receiver checks the result before
admitting it. Later DATA can update the timing estimate. Two
supported quiet DATA slots close a received segment. A recording that begins
during an existing segment can acquire a subsequent complete in-menu word.

Helper lead is adjustable from 0 to 10.24 s and defaults to 0.45 s. The receiver
finds the pilot pair in the same noisy IQ. Its independent frequency estimate
and any available phase prediction supply a second soft-scoring path alongside
the unaided path. DATA timing and ordinal come from DATA evidence. The precision
pilot fit takes about eight seconds. With the default lead, it arrives during
the first DATA word. Phase quality depends on pilot contrast and the two-path
model's conditioning. The detector receives only the composite IQ and public
search settings.

Blind replay shows the estimated DATA onset, ordinal, optional Helper offset,
and native winning FFT/phase evidence at their respective receipt times. Replay
charges filtering, acquisition and fine-scoring work as samples become available. An
unacquired capture can still show the observed spectrum. **Helper lead** is in
the channel editor, and the transmit-power dialog supplies the Helper and cover
controls. The blind experiment uses two label copies and the native soft scorer.
See the [capture checks](blind-fsk-check.md) and [acquisition research](../../../_ref/algorithms-matrixModem/fsk-blind-helper-acquisition.md).

## Radio-referenced transmit power

**TX power…** sets the calibrated single-tone output reference in watts,
the active FSK component in W, mW or dBm, and the optional three-tone Helper
beacon. The linear model treats a calibrated steady tone as the radio's peak
envelope power reference. Helper uses the canonical high and low pilots at
2,800 and 550 Hz, with the low pilot 3 dB below the high one. It sends its native
950 Hz auxiliary timecode with an independent **Auxiliary ceiling** of up to
**+6 dB relative to the active FSK reference**. It applies this ceiling to the
straight-carrier power before modulation and gating. The taper and APSK
metadata lower the burst mean. The allocation also respects the auxiliary's
nominal share of the radio reference, which can be the smaller limit when FSK
is strong. Beacon-only mode retains the configured FSK reference for this cap.

The pilot solver preserves the requested FSK and cover and the auxiliary
allocation. It maximizes the common pilot amplitude under both the standalone
pilot-pair and composite sampled peak envelope. It checks each complex sample
of the burst. If the other components alone exhaust that headroom, the model
reports the over-reference request and supplies no pilots. The report shows
both pilots' mean powers, the auxiliary peak and mean, and the composite
peak and mean. A sampled peak does not measure intersample peaks, gain
compression, or radio output. Digital spectra and radio headroom have
different checks.

The **Keyed noise cover** selector offers these methods in the dialog.

| Method | Presets and interpretation |
| --- | --- |
| Off | Zero integrated cover power. |
| Absolute cover power | `1 nW` is `0.000001 mW` or `−60 dBm`. Enter a custom value in W, mW or dBm. Zero power corresponds to `−∞ dBm`. Hardware audibility and the converter floor depend on the measured chain and bandwidth. |
| Relative to FSK tone | 25%, 50%, or 75% of the configured mean power of one active tone. FSK power stays fixed. Enter a custom percentage if needed. |
| Observer-bin cover target | The signed ratio uses a nominal aligned 160 ms rectangular bin. Presets are −10, −7.5, −5, 0, +5 and +10 dB relative to the tone. Mode entry suggests −10 dB and cover begins Off. The report compares the achieved average projected ratio against the selected goal. |

### Helper-off PEP estimate

In **TX power…**, choose **FSK only**, set the FSK power, then choose **Absolute
cover power** to set the integrated transmit noise. The fields accept W, mW
and dBm independently, with mW selected initially. Changing units converts the
entered value to the same physical power in the selected unit. The **Off** cover
choice gives a tone-only reference. In the absolute noise field, zero in linear
units or `-inf` in dBm also gives zero cover. The **Available radio PEP (W)**
entry supplies the calibrated reference for comparison. The simulator scales
each component to the requested mean power and sums their shaped waveforms.

After the first complete replay, open **Power results** in either Simulation
mode to see the modeled required radio PEP for the generated Helper-off burst
in W, mW and dBm, alongside the original sampled peak and composite mean. With
a calibrated linear radio, set its reference to the reported PEP for full
normalized drive, or use the displayed peak-drive fraction at a higher
calibrated reference. When the entered radio reference is too low, the readout
reports that the requested powers exceed it and the model keeps both requested
powers. Use the displayed values as a reference for setting the radio.

Shaped bursts use 8× FFT reconstruction to estimate peaks between the sample
instants. This includes the blind simulator with cover off. The unshaped,
configured-calendar tone-only control uses its native sampled envelope. The
estimate applies to the finite generated burst. Different cover draws, radio
filtering or a longer transmission can change peak headroom. The radio's power
control and actual output require calibration in the intended mode. [Power and drive calculation](../../../_ref/algorithms-matrixModem/fsk-radio-power-beacon.md#helper-off-power-and-pep)

The local Release build passed all 14 CTest targets and the native `--check-ui`
under Xvfb. The `--check-radio-power` run verified the tone-only peak,
absolute unit conversions, and a two-frequency fixture whose 1 mW peak falls
between samples. The blind 1 mW DATA burst with cover off measured 1.74915 mW
on the original grid and 2.27163 mW after reconstruction. A deterministic
25 mW FSK and 6 mW cover burst preserved both component powers and reported
163.196 mW PEP against a 100 mW reference. The GUI check used the normal blind
replay with 1 mW FSK and 0.5 mW cover. It reported 12.1392 mW modeled PEP,
11.2734 mW on the original sample grid, and 1.102% peak drive at a 100 W
calibrated reference. The tested source was recorded in commit
`2054db52f0fc12d3e2196363bd3dac315b455619`. The Release executable's SHA-256 was
`4069d61e4350d52c62fce80e5fb0dda4c934c13947d28a7abca005c0e55bb2cf`.

### Band selection and receiver results

With Helper off the original 352 positions at 450–2,643.75 Hz remain available.
Helper modes choose the widest of 128, 64, 32 or 16 contiguous positions whose
protected FSK and cover interval passes the geometric separation and the
sampled **DATA stray limit**. It defaults to **−30 dB relative to FSK**, independent
of the total Helper power. The screen uses the full nominal two-block waveform's
complex FFT, integrates power across the protected interval including both cover
skirts, and adds the pilot and auxiliary leakage amplitudes conservatively. It
uses maximum pilot-only power and the separately capped auxiliary. This replaces
the earlier fixed-split Robust placement check for this Matrix fixture. The
report also shows coherent emitted stray for the capped and former −9 dB
auxiliary splits at the same resolved pilot powers. The former split is a stray
comparison. A separate metric propagates only the actual Helper through the
configured channel and DATA FIR and compares its energy with nominal direct-path
FSK energy. The model leaves out phase noise, gain compression and intermodulation.

The shared grids are centered at 1,875 Hz with 6.25 Hz spacing. The
128-position geometry starts at 1,475 Hz,
ends at 2,268.75 Hz, and keeps the cover flat through 2,275 Hz with a 50 Hz
rolloff at each side. The resulting minimum nominal guard is 475 Hz. If none
passes, the 128-position shared geometry is available for the linear experiment
and shows an explicit failed guard. The selected geometry determines cover power
for a dB goal. For 1 mW of FSK and +10 dB, the ideal integrated cover is 3,760 mW
on the wide profile, 1,340 mW with 128 shared positions, and 700 mW with 64.

The narrowed schedules keep all 1,024 word hypotheses. A smaller per-cell map
fits the selected grid. Shared-band runs isolate DATA in complex samples before
signed 4-bit conversion, using a 129-tap centered Blackman-windowed FIR and the
native FFT for bounded linear convolution. Its 64-sample right support is
included in receiver readiness and tail coverage. The waterfall shows the
actual isolated detector input. A matched comparison scores the original
whole-band input using the same detector and schedule. The normal waterfall
and decisions use the observed DATA input with cover intact. Power results show
the selected receiver and a separate coherent-only score, alongside a simulated
cover-off comparison at the same FSK power. The narrowed geometry and diffuse
profiles use the reference detector cutoffs provisionally. A quiet or idle
admission counts as a false admit. Hardware front-end linearity, measured Helper
leakage and cutoffs need independent qualification. Beacon only transmits zero
FSK and retains its reference for sizing the cover and for the FSK-present observer comparison.
Beacon + idle FSK uses a separate fixed fixture schedule with no expected word.

In the configured-calendar experiment, Power results estimate two distinct
direct-path observations, whole-band selected emission against quiet and
activity in the resolved FSK bins against the same
beacon and cover. Both retain the same FSK-referenced gain and compare with
ambient noise on the first 10.24 s.
Each test uses nominal known timing and grid, maxima from 127 calibration draws,
128 holdout nulls and 32 paired active noise draws on a fixed waveform.
Activity can move the energy or tone statistic either way. The seeded model
also uses a separate 16-draw set to estimate its no-FSK center. These are direct
AWGN detection measurements for the declared receiver features. Perceived
interference, measured radio watts, and decoder performance outside the fixture
require hardware and channel evidence.

The modeled capture uses only the native C++ sample-domain path and runs on a
local worker. The calibrated settings apply within accelerated Simulation.
[Native power dialog](radio-power-reference.png) ·
[Strong pilots and the independent auxiliary](../../../_ref/algorithms-matrixModem/fsk-strong-helper-pilots.md) ·
[Earlier fixed-split power and placement study](../../../_ref/algorithms-matrixModem/fsk-radio-power-beacon.md)

## Keyed cover cancellation in the receiver

The normal calibrated simulation uses a fresh temporary cover key and nonce
for generating the transmitted cover and detects FSK directly. The earlier
sparse-channel comparison remains available through `--check-keyed-cover`
and `--confirm-keyed-cover`. In that explicit fixture only, a second native
generation from the same session and the public burst shape supplies the
receiver's unit-power reference. The fixture receiver knows the
configured nominal two-block burst calendar. It estimates delay and complex
scale from the received IQ. The modeled channel parameters, cover power,
transmitted word and actual propagated cover samples are outside the fit.
The experiment keeps the key and nonce in the local session, clears them at
the end of generation, and leaves key distribution and wire-format agreement
for future protocol work.

In Helper modes the same DATA isolation FIR filters the observation and the
local reference before fitting. Acquisition searches ±256 samples around the
public calendar over 2,048-sample groups, screening both absolute correlation
and contrast over competing lags. The two halves of each group must corroborate
an acquired path. The fit uses up to two paths, fractional-delay taps and
changing complex gains. A 512-sample adjacent interval provides a phase-rate
estimate. The coefficient fit uses up to 512 samples on each side of the
64-sample output tile, with an 8-sample gap. The output tile is withheld from
the phase-rate and fine-coefficient fits. Coarse acquisition can use the tile.
Subtraction requires predictive energy reduction on that tile. Unadmitted tiles
keep their original samples. Subtraction precedes signed four-bit DATA input.
There is one deciding receiver input, with cancellation applied where admitted.
This avoids selecting the more favorable native DATA word after scoring a
second bank. The channel-known exact and mismatch comparisons are diagnostics
outside that decision. Scored physical quiet remains responsible for closure.

The replay waits for up to 2,047 samples of fit support, about 0.64 s at 3.2 kHz,
in addition to existing filter support. The replay charges the measured burst
fit time once to the first receiver receipt. Results show admitted and rejected
fit windows, reduction in total receive energy across all searched samples,
and timed native fit work. The simulation also measures true suppression by comparing
the selected trace with the same observation after exact cover subtraction.
The observer measurements still use the emitted waveform and their independent
direct-path noise. This experiment covers a configured calendar and bounded
delay search. Cross-platform sample parity, acquisition without a calendar,
hardware dynamic range and the full detector false-admission rate require
independent qualification. [Channel estimation and suppression budget](../../../_ref/algorithms-matrixModem/fsk-cover-channel-estimation.md)

## Keyed noise cover experiment

The earlier fixed-total comparison remains available through `--check-cover`.
This held total FSK-plus-cover power constant. Its percentages describe shares of
that total. The new radio setting uses percentages of the FSK component instead.
The native experiment generates fresh temporary key and nonce bytes for each
covered run, uses OpenSSL ChaCha20 to generate the Gaussian input, and discards
the key after generation. The same frequency shaping applies to the tones and
cover. Its voltage response is flat through ±1,100 Hz in complex baseband, with a
raised-cosine transition to zero by ±1,300 Hz. The outer 20 ms of each burst edge
is tapered. Mean emitted IQ power is held fixed across the whole two-block burst.
The report includes the crest factor because the higher peak can reduce the
usable mean power in a peak-limited transmitter. The linear model leaves that
peak uncompressed.

The fixed-total comparison uses the covered samples as received through the configured
channel, before any cover subtraction, on the same fixed ambient-noise scale.
The paired **Shaped Off** comparator uses the experiment's identical tone shaping
and taper at full mean power. The ordinary simulation before applying TX power
uses the original rectangular FSK fixture. Native word counts cover two active blocks
per condition with shared ambient noise. The subtraction comparisons are receiver
diagnostics supplied with the actual scaled cover, modeled time and channel. The
fixed 10° phase error illustrates mismatch. Live acquisition would also have to
estimate timing, channel and the effective gain of the cover.

The unkeyed observer gets the first 10.24 s and the nominal 160 ms grid in a
direct complex AWGN path. For longer clean words the digital spectrum
estimate uses the first 20.48 s. The energy test uses whole-band mean power. The tone
test uses the mean across slots of strongest-bin power divided by in-band mean
bin power. Each threshold is the maximum of 127 independently generated quiet
draws, with nominal exchangeable false-alarm probability of 1/128 per statistic.
The report shows an independent 128-draw quiet holdout. Each reported level uses
32 paired noise draws on the same two waveforms, with first-block energy matched
to the displayed block E/N₀. The configured level and a strong 62 dB point give
two model-specific comparisons. They provide limited sampling and describe
presence detection with known timing and noise conditions. Field detection may
also depend on observation duration, uncertainty and other observer algorithms.

The interference proxies are the mean per-slot strongest-bin contrast against the
other in-band bins and the paired mean-floor change after deleting the strongest
bin. Lower contrast can accompany a higher floor. False lock, click and hiss
rates, and wanted-signal impairment require representative victim receivers or
listener measurements.

The baseband spectrum check runs on the emitted two-block waveform using a 2,048
point Hann Welch average at 3.2 kHz, 50% overlap, zero padding at the burst
edges, and a 2.34 Hz equivalent noise bandwidth. It reports equal-tail 99%
occupied width and the largest averaged bin outside ±1,400 Hz relative to mean
in-band bin power within ±1,100 Hz. Passing this defined digital check requires
width ≤2,800 Hz and the out-of-band peak ≤−26 dB. Audio, RF, transmitter clipping,
and regulatory measurements remain separate.
See the [theoretical bounds and literature](../../../_ref/algorithms-matrixModem/fsk-keyed-noise-cover.md).

## Geometry and data meanings

- **Scope above both columns.** Draw the I component of all 512 signed
  quantized input samples in the first nominal aperture. Time is 0–160 ms at
  3,200 complex samples/s. The vertical axis is input code, −7 to +7. Mark
  quantizer erasures and break the line there. Show unavailable input without
  samples. The scope is a baseband diagnostic. Future microphone or ADC
  diagnostics need their own unit and capture provenance.
- **One detector waterfall.** The native 512-point FFT supplies 64 time
  rows, top to bottom, and 352 audio-grid columns. Bin `p` is
  `450 + 6.25p Hz` through 2643.75 Hz. A row is 160 ms and the block lasts
  10.24 s. Label the selected FFT aperture start relative to the nominal
  public block. During trace playback, the vertical axis uses source-time
  coordinates from the beginning of the actual four-to-seven-block trace. The
  Full amplitude monitor projects the ideal emitted tones with the
  direct receiver's seeded AWGN. Its coherent response and decision come
  from the separate sampled receiver. The FFT bin power plane in either
  transmit view comes from the native search's nominal coded FFT
  aperture, using the actual input quantizer step to express its power on the
  configured reference scale. It does not compute an extra receiver FFT for
  display. Fine coherent timing in this fixture is a phase correction of its
  selected coarse projection.
- **Color.** A single-fixture FFT view displays power in dB relative to that
  row's in-band median, with fixed endpoints −12 and +18 dB. This reference can
  move with interference or band occupancy and does not calibrate absolute
  level, word confidence or SNR. Trace FFTs instead use a fixed configured
  virtual mean-noise reference. For unit-peak complex input its normalized
  mean noise-bin power is `σ²/NFFT`, equivalent to `NFFT·σ²` against the
  unnormalized FFT output. The source status shows the equivalent floor in
  dBFS/bin. Full amplitude output shows the noisy monitor FFT relative to this
  reference, so tones can be extremely bright while the noise floor remains
  visible. For trace power planes, use a fixed calibrated color interval from
  12 dB below through 12 dB above the configured mean noise-bin floor. Saturate
  bright tone pixels at the top; show the selected bin's actual numeric level
  in its inspector. Do not rescale individual rows to fit bright marks. The
  Modeled receiver plane is derived from the
  receiver's native quantized FFT using its exact quantizer step and the same
  configured noise reference. The trace palette does not stretch to show
  arbitrarily bright marks: clipping is a presentation limit only, never a
  detector or data limit. The selected candidate bin's value appears
  numerically in the caption.
  The energy plane uses the scorer's own
  normalization and exact 0–15 codes. These simulated references are not
  calibrated live input levels.
- **Boxes.** The center represents the candidate's scored bin on its row.
  The outline has a minimum visible width on screen. The inspector gives the
  actual selected aperture width and code where applicable. Solid green is
  the admitted track, dotted cyan is a branch alternative, cyan in TX is a
  planned mark, and amber identifies the selected cell. A box identifies
  a contribution to the word hypothesis. A tone need not produce an
  individually resolved peak.
- **Receiver detector rail.** The receiver view groups each displayed coherent window
  and shows its native complex-sum power `|Σz|²` at the right edge in projection
  code squared. Its color scale is −10 to +55 dB relative to one code squared.
  Amber widths encode 0–15 contributions when showing the tone-energy track. The rail
  shares the temporal axis with the waterfall and uses its own evidence scale.
- **Phase beside the plot.** For the current coherent window plot one
  wrapped phase angle per nonzero projection, in cell order. Dot size
  follows magnitude within that window. Select a cell to read its exact
  position, I and Q and display angle. Group the selected window's actual
  complex tree sum with the cells that contributed to it, and show its I/Q,
  magnitude, angle, width and selected corrections. Angles of absent or
  zero-valued projections are unavailable. Small magnitudes can carry little
  phase information. The corrected angle describes the searched fit. Include
  source block/ordinal, row time, tone index, selected aperture, carrier cycles
  per block (frequency offset is cycles/block ÷ 10.24 s) and equivalent Hz,
  and explicit validity flags for input, FFT,
  energy, phase and score. Missing input has no valid spectrum or phase; a
  quiet received block has valid observations and a scored below-cutoff result.
  Every box, phase point and score refers to the same observation generation
  and identifies planned TX, received data or an exploratory branch view.
- **Decision.** Show both native branch maxima and their own frozen cutoffs.
  Indicate which branch admitted the word. The per-tone winner has priority
  when both pass. Use **Scored absence** for a completed below-cutoff search
  and **Unscored** for a missing observation. A modeled active slot that
  scores absent identifies the scheduled TX separately. The native
  completion rule requires two consecutive full scored absences after the
  last admitted block. Unscored input breaks that count. A missed word can
  contribute one scored absence.

The prototype captures bin power from the FFT already used by the native
single-block reference search. It also captures actual quantized energy
evidence, complex operands, winning window sums and branch results. In
continuous traces, the ideal TX monitor projects the seeded noise and adds
the scheduled tone coefficient. Detector power reuses the receiver's
nominal coded FFT projection. Changing the display plane or overlay does not
compute another transform or re-score an observation.

## Controls for an integrated Matrix modem

The HF reference experiment supplies seeds, detector cases and stress ideas;
it does not provide a live profile or qualify this modeled channel. The
reference profile is read-only. Its 6.25 Hz spacing, 160 ms cells,
352 positions, 64 tones and no hopping are experimental settings.
Offer product controls when a controller owns the corresponding supported
setting and declares eligibility.

| Proposed dropdown | Options when implemented | Apply boundary |
| --- | --- | --- |
| **Modem** | Matrix FSK alongside the existing modems | Reuse the shared modem radio/control and session lifecycle. |
| **Operating source** | Live audio, Simulation, and an explicit test loopback if supported | Reuse shared Live/Simulation and eligible key/audio input/output radios/settings. Start the service with a new configuration generation. Send and Listen follow ordinary actions. |
| **Profile** | Qualified named waveform profiles with compatible geometry and channel assumptions | Validate the whole setting for both peers before applying. Show spacing, tone hold, occupied band, repeats and hopping as profile facts. |
| **Key** and **Audio input / output** | Validated loaded key choices and enumerated devices | Use existing shared key handling and negotiated device capabilities. |
| **Calendar / link settings** | Qualified configured schedule and sideband choices, with numeric frequency/address where needed | Validate and apply together with profile and key. Preserve a stable public interpretation through the observation window. |
| **Detector plane / Track / Phase reference / History** | The display choices above plus available live history lengths | Presentation state only; changing these must not narrow search hypotheses or alter detection. |

Path loss, simulated transmit power, channel effects and Helper settings
belong to the applicable simulation or research surfaces. Receiver search
grid, cutoffs, worker budget and arithmetic follow the qualified profile and
runtime policy. Profile, key and link/calendar settings apply together at an
explicit session/configuration boundary after whole-profile validation, while
preserving a stable public interpretation through the observation window.
Display plane, track, phase and history apply immediately as presentation-only
state. Neither these controls nor any low-level choice may silently remove
configured detector hypotheses or change detection gates.
In Live mode, reuse shared audio input/output selectors and show supported
devices only. In Simulation, disable physical-device selectors unless an
explicit test loopback needs them; expose simulation channel/seed controls.
Disable key-dependent start actions until a valid key is selected. Apply
calendar/profile changes atomically at a safe session boundary, with the
active configuration generation visible in the inspector.
[Original tentative options](../../matrixModem.md)
· [FSK waveform and receiver specification](../../matrixModem-FSK.md)
· [Application GUI control contract](../../../docs/gui-contract.md)

## Processing assignments and utilization

Open **Processing…** while a simulation computes or during its replay. The
nonmodal window keeps the detector view available. Its assignment table
lists active routes first, then ranks the measured wall times. A
configured-calendar score can combine projection and search in one timed
region, so its fused time belongs to that region.

| Region | Work unit in the blind simulation |
| --- | --- |
| Waveform and channel preparation | Rendered captures |
| Helper | Pilot surveys and fits |
| Input filter | Newly filtered sample positions |
| Coarse projection | 512-sample apertures zero-padded to 1,024 points for FP32 CPU FFT and row power normalization |
| CPU energy gather | Keyed candidate scores across the CPU portion of the searched timing, frequency and ordinal grid |
| Vulkan FP32 gather | Keyed candidate scores across the Vulkan portion of that grid, including host preparation, device completion, readback and CPU max/tie refinement |
| Fine acquisition | Timing refinement and block score calls, including the unaided and eligible aided checks |
| Diagnostic readout | Display preparation passes |

The panel reports completed assignments, work count, last duration, total
wall time, average duration per completed unit and share of elapsed run time.
The total includes time already spent in a running assignment. The last
duration, average and work count cover finished calls. CPU and Vulkan wall
times can overlap. Replay keeps the report on the compute clock at every
playback speed. Run process CPU percentage uses process CPU time divided by
elapsed wall time and effective logical-CPU capacity under affinity and quota.
The current host samples are separate from the run average. Sustained receiver
capacity requires complete-stream service measurements.

The existing native resource sampler polls at about 500 ms. Where available,
GPU device samples identify NVIDIA NVML or AMD Linux `gpu_busy_percent`.
These are whole-device readings. The NVIDIA value describes intervals with
one or more active GPU kernels. The AMD driver reports aggregate activity
from firmware. Individual counters can be unavailable even when a device is
visible. Where the available Vulkan queue supports timestamps, the view also
reports accumulated Matrix command time and its fraction of run elapsed time.
These timestamps bracket receiver commands on the selected queue. They measure
a different interval from the complete Vulkan assignment and the whole-device
busy samples, which can include other applications. An Intel device can
provide Matrix command timestamps even without a live whole-device counter.
[Vulkan timestamp rules](https://docs.vulkan.org/spec/latest/chapters/queries.html#queries-timestamps) · [NVIDIA utilization API](https://docs.nvidia.com/deploy/nvml-api/620/api/structnvmlUtilization__t.html) · [Linux amdgpu counters](https://docs.kernel.org/gpu/amdgpu/thermal.html#busy-percent)

### Blind word search on CPU and GPU

In **Simulation (fastest)** with the blind FSK path active, **Blind FSK
compute** offers **Default (fastest)**, **CPU**, and **Vulkan GPU**. The
choice applies to coarse keyed word scoring. The CPU computes the aperture
FFTs, power scaling, Helper acquisition, fine DATA refinement and physical
quiet-slot decisions. Configured-calendar simulation, transmit previews and
receive fixtures use their own instrumented CPU paths. The separate GPU FFT
and matrix DFT probes below measured synthetic transform workloads.

**Default (fastest)** measures the complete CPU, Vulkan and overlapping
CPU/Vulkan word assignments on repeated search shapes. In a mixed assignment
each route scores a disjoint portion of that group's public timing, ordinal
and frequency hypotheses. Elapsed cost includes Vulkan preparation, work,
synchronization and host refinement. The scheduler updates the split from
observed route rates. It uses the median of three recent complete assignments
for each route and periodically measures a qualified alternative. Small
tracked groups go directly to CPU. The native executor allows `W = 2H` workers,
where `H` is the effective logical-CPU capacity. The GPU submission takes one
lane during overlap. Worker permits and operating-system utilization have
separate denominators.

**CPU** bypasses device initialization. **Vulkan GPU** requires the device
route and reports initialization or execution failure. On first use, Default
starts Vulkan setup in the background and scores available work on the CPU.
It can assign a subsequent group to Vulkan as soon as the device and pipeline
are ready. The process retains one healthy session for subsequent receives,
with an exclusive lease during use and a 64 MiB maximum device workspace.
The processing view distinguishes reported setup time from assignment wall
time and device command time. If device work becomes
unavailable in Default, the CPU completes the affected group before its
decision commits. The search commits in fixed public order, including exact
host tie resolution. The device computes all 1,024 candidates per assigned
hypothesis and returns a conservative mask that includes every possible host
winner. The CPU then uses the ordinary ordered FP32 sums and FP64 uncapped
tie-break. [Score bound and route evidence](../../../_ref/algorithms-matrixModem/fsk-gpu-routing.md)

The prototype uses Data Pump's native Vulkan runtime and a portable FP32
compute shader. It requires Vulkan 1.2, a compute queue, support for at least
256 workgroup invocations, and admissible host-visible coherent memory. A
device runtime needs to expose physical discrete or integrated graphics.
Qualify NVIDIA RTX 4090, RTX 5090 and RTX PRO 6000 and representative Intel
Core i9-13900H Iris Xe or newer and AMD Radeon iGPU systems independently.
Software Vulkan and CPU fallback cannot establish GPU execution. A compatible
build and physical device name establish eligibility. The required-device check
exercises the actual shader and verifies the result against CPU scoring.

```sh
/tmp/matrix-detector-ui-build/matrix-detector-mockup --check-word-search
/tmp/matrix-detector-ui-build/matrix-detector-mockup --require-word-search-gpu
/tmp/matrix-detector-ui-build/matrix-detector-mockup --require-word-search-reception-gpu
```

Use the first command for CPU builds and runtime fallback checks. The second
requires physical GPU scoring and compares exact word maxima and tie masks.
The third also requires physical GPU execution and compares complete same-IQ
receives across routes. It includes DATA and quiet completion with Helper
off, a broad acquisition miss, an initial automatic receive, warm automatic
and forced-GPU receives, and repeat CPU controls.

### Bandwidth and mapped memory

The **Processing…** view attributes capped row bytes, keyed map bytes, and
candidate result bytes to completed Vulkan assignments. The command-line
checks also report mapped upload and readback time, host candidate refinement
time, and buffer memory types and heaps. Repeated groups can reuse an immutable
keyed map bank. Narrow GPU partitions send only the required power rows. These are
application-side payload and timing measurements. Measuring PCIe or device
memory bandwidth requires hardware counters or a separately scoped test.
[Byte counts and route boundaries](../../../_ref/algorithms-matrixModem/fsk-gpu-routing.md#rows-maps-and-readback-bandwidth)

```sh
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-word-search-bandwidth
```

The focused comparison replays the same prepared rows and task geometry with
resident maps and with uploads on every measured assignment. The full
receiver qualification below also includes row generation and ordered decisions.

November 29, 2026, source base `b546dea7` with the mapped-memory change. The
matched Vulkan probe scores 16 starts × 32 ordinals × 13 shifts, with six
three-assignment arms per route in alternating order and exact CPU maxima
and tie masks checked outside the timer. Each assignment writes 1,097,728
row bytes and reads 878,592 result bytes. Map writes go from 4,194,304 to
zero after priming. Medians below use milliseconds per assignment.

| Physical GPU | Assignment wall, reload → resident | Host upload, reload → resident | GPU commands, reload → resident |
| --- | ---: | ---: | ---: |
| RTX PRO 6000 Blackwell Server Edition | 2.444 → 2.303 ms | 0.319 → 0.178 ms | 0.727 → 0.728 ms |
| Ryzen 5 PRO 5650U Radeon | 51.52 → 51.71 ms | 0.892 → 0.172 ms | 39.88 → 40.80 ms |

Blackwell allocated rows and maps in host-visible coherent device-local
memory (type 4, heap 0, flags `0x7`) and results in cached host-local memory
(type 3, heap 1, flags `0xe`). Radeon reported type 3, heap 1 for inputs and
type 5, heap 0 for results, with the same flags on its shared-memory system.
The Blackwell driver was 595.112.07 with 27.2 effective CPU cores on RunPod.
The Radeon driver was RADV Mesa 25.0.7 on the 12-logical-CPU 5650U host.

On Blackwell, each `resident` or `reload` process performed two warmup and 18
timed Vulkan assignments. Before/after `nvidia-smi pci -gCnt` brackets in
resident, reload, reload, resident order reported GPU-wide PCIe RX of 43.969,
147.728, 147.566 and 43.748 decimal MB respectively. TX ranged from 39.831
to 40.078 MB. A separate two-second idle bracket reported 0.098 MB RX and
1.342 MB TX. These are device counters around the complete processes,
including startup and command traffic. The measured RX difference was
about 70%, and the logical map-write difference was exactly 72 MiB.
GPU DRAM traffic and shared Radeon DRAM bandwidth were outside these measurements.
[NVIDIA counter reference](https://docs.nvidia.com/deploy/nvidia-smi/)

On the complete 32-group Blackwell noise miss, forced Vulkan wrote 4 MiB of
maps, down from 128 MiB. Capped rows and result readback covered 33.453 and
26.184 MiB respectively. Paired baseline and updated runs took 0.306–0.309 s
and 0.277–0.287 s through the complete miss, with matching task counts and
decisions. In the final updated run, CPU FFT and normalization took 0.197 s
of the 0.284 s wall time and exact host candidate refinement took 0.042 s.
This workload gives more weight to CPU aperture preparation than to mapped
uploads after reuse.

The paired Radeon complete captures also kept the ordered DATA and quiet
decisions and the noise-only miss. Warm forced Vulkan active time moved from
1.321–1.366 s to 1.103–1.155 s. Noise-only times overlapped
(2.268–2.541 s baseline, 2.303–2.345 s updated). The fixed prepared-input
timings isolate the host-copy reduction. The complete runs include changing
device service, CPU preparation, and process variation.

The Blackwell binary SHA-256 was
`9cae310baf7e893b30671a8af39ef3c55a5545a451cf75e107bff7f2fd6ed2d1`.
The Radeon prepared-input timing used
`4923c4175f04de6da764ee68c86c4677aef67e5c903e42bf410926ebb2b4883f`, before
the alias-identity correction. Its two tagged states were an ordinary immutable
bank and an untagged control. The final Radeon binary
`c7e1405864bf1c7de9227d93a768de06f186eebc8a08c689b639b9fb2383b923` passed the
required-device check including the aliased owner regression and the complete
receivers. RunPod used one temporary pod for 7.61 minutes. Deletion was confirmed
with no volume remaining, at approximately $0.34 before billing adjustments.

### Hardware qualification

The following routing measurements precede the mapped-memory change recorded
[above](#bandwidth-and-mapped-memory). That later change was checked on physical
RTX PRO 6000 Blackwell and Ryzen 5 PRO 5650U Radeon devices. The earlier RTX 4090
and RTX 5090 results qualify the source and binaries described here; the residency
change has not been rerun on those two devices.

November 29, 2026. The two 71.68 s captures use 32 initial ordinal hypotheses
and the receiver's blind timing and frequency search, with Helper off. Active
DATA contains two known words followed by two scored quiet slots. The separate
noise-only capture keeps the broad acquisition search active and must neither
acquire nor close. Each route processes the same IQ. Agreement includes DATA
timing, ordinal, words, score, physical quiet decisions and total word scores
(102,276,096 active, 212,992,000 noise-only). The required-device component
check also covers zero and rounding-sensitive ties, packed bin wrap and
nonzero partition offsets.

| Physical device | Capture | CPU wall | Warm Vulkan wall | Warm automatic wall |
| --- | --- | ---: | ---: | ---: |
| RTX PRO 6000 Blackwell Server Edition | Active | 0.381–0.397 s | 0.268–0.270 s | 0.280–0.283 s |
| RTX PRO 6000 Blackwell Server Edition | Noise only | 0.629–0.717 s | 0.398–0.399 s | 0.410–0.411 s |
| RTX 4090 | Active | 0.734–0.773 s | 0.388 s | 0.475 s |
| RTX 4090 | Noise only | 1.315–1.395 s | 0.602 s | 0.698 s |
| RTX 5090 | Active | 0.421–0.507 s | 0.367 s | 0.372 s |
| RTX 5090 | Noise only | 0.715–0.755 s | 0.530 s | 0.545 s |
| Ryzen 5 PRO 5650U Radeon Graphics | Active | 1.128–1.171 s | 1.133–1.230 s | 1.048–1.265 s |
| Ryzen 5 PRO 5650U Radeon Graphics | Noise only | 2.198–2.302 s | 2.111–2.205 s | 1.937–2.216 s |

The RTX PRO 6000 and Radeon ranges cover two fresh processes, with an initial
and repeat CPU control in each process. Each GeForce check used one fresh process
with two CPU controls. Times are complete receiver wall time with telemetry and
without waveform generation or GUI drawing. The RunPod RTX PRO 6000 allocation
had 97,887 MiB GPU RAM with MIG disabled, driver 595.112.07, and a measured
27.2 CPU quota against a nominal 32 vCPU quote. Its first automatic active
receive took 0.382–0.390 s while preparing Vulkan in the background. The
Blackwell runs used the earlier single-observation calibration with identical
shader, CPU rescoring and session ownership. Its executable SHA-256 was
`4b24e1ad96c3b186ea8ef88a4edafc95284466df93fb5594b1a8254251253a8e`.

The RunPod RTX 4090 reported SM 8.9, 24,564 MiB GPU RAM, driver 595.112.07
and a measured 7.65 CPU quota. It used the current three-observation calibration.
Automatic assigned 77,814,784 active and 158,279,680 noise-only scores to Vulkan.
Its executable SHA-256 was
`3cd102f0a6dc8c4f2fd4cbc12fae759129d320ac2653f0be46e953602518f820`.

The RunPod RTX 5090 used the same executable and NVIDIA driver. It reported
SM 12.0, 32,607 MiB GPU RAM and a measured 12.75 CPU quota. Both GeForce checks
executed the shader, matched the CPU decisions and closed normally.

The local Radeon runs used RADV RENOIR with Mesa 25.0.7 on the 12-logical-CPU
5650U system with the three-observation calibration. First automatic active reception took
1.132–1.205 s. Warm automatic executed both CPU and Vulkan assignments in
every tested capture. The relative time varied on that integrated device,
where CPU and GPU can contend for package and memory resources. The tested
executable SHA-256 was
`302ccd928a28a84d9ee6ce22264dd1b72712691f4ae3474c39c244e840fb3b24`.
The warning-clean rebuild (`dcba45b1b4c603f7b14683c0d0c5bf467d19ce309467f62da3fd1fa773c1a039`)
also passed the required-device and receiver checks locally.

These measurements cover two fixed captures per device and report
implementation agreement and observed service times. Sustained backlog,
receive sensitivity, and a distribution of different channels need separate
qualification.

### Reference strategy timings

The reference table shows retained synthetic stage experiments, measured on a
full NVIDIA RTX PRO 6000 Blackwell Server Edition with CUDA 12.8. The transform
comparison used an AMD EPYC 9355 host with 13 CPU workers. All transform rows
process 1,024 complex samples per aperture, retain 352 bins and finish the
byte-evidence step. The CPU FFT stages evidence on the host and uploads it.
The GPU routes use resident inputs and produce evidence on the device. Times
are milliseconds per completed batch under each recorded boundary.

| Apertures per batch | Concurrent work | FP32 CPU FFT | FP32 GPU FFT | FP16 GPU matrix DFT |
| ---: | --- | ---: | ---: | ---: |
| 4,096 | None | 4.525 | 0.02042 | 0.04240 |
| 32,768 | None | 17.962 | 0.42153 | 0.34797 |
| 32,768 | Direct CUDA word search | 17.998 | 4.522 | 4.414 |

The separate scheduling experiment on an AMD EPYC 9335 host with 13 CPU
workers timed portions of 16 hypotheses with `2^24` candidates each. In its
dwell-heavy case, learned times per decode portion were **40.463 ms CPU
direct**, **2.010 ms CUDA direct**, **3.280 ms GPU FP16 matrix** and **4.903 ms
GPU INT8 matrix**. Route selection counts differed. These archived measurements
describe their synthetic workload sizes and transfer boundaries. The native
mockup has its own acquisition geometry, word count and complete work.
[Benchmark implementation and provenance](../fsk-lattice/README.md#gpu-run) · [Transform batches](../fsk-lattice/results/gpu/chunks.out) · [Concurrent search](../fsk-lattice/results/gpu/contend.out) · [Decode scheduling](../fsk-lattice/results/gpu/schedule.out)

### CPU-only processing baseline

The native blind receiver check uses identical IQ with and without the timing
sink and requires identical DATA, scored absence, sample support and completion
receipts. The GUI check opens Processing before the worker finishes, sees the
completed aperture and word counts, and checks that switching the replay speed
preserves the recorded timings. On the local Release executable with SHA-256
`08b608d04af6728917f171ae86d95198f26646d2d99a1867cc43ff50f7e63049`, the Xvfb
GUI check passed with 1,831 coarse apertures and 6,855,680 keyed scores. Both
tabs were also checked through the normal controls. One displayed AMD DRM
device sample read 27% busy, with zero Matrix GPU assignments.

An abbreviated November 29, 2026 comparison repeated one fixed, 71.68 s flat
capture and one fixed noise-only capture on a Ryzen 5 PRO 5650U with 12 effective
logical CPUs. The flat 26 dB block `E/N₀` fixture used ordinal 3, seed
`0x221318991cabccf7`, and arrival at 6 s plus a quarter sample. Three active and
two noise-only pairs alternated the order of the
instrumented and uninstrumented receives after a warmup. Source generation and
GUI display were outside the timed boundary. All receipts agreed. On the noise
record, the monitored whole receive took 1.54–1.64 s elapsed. The 53,248,000
keyed scores took 1.31–1.40 s, and 8,564 coarse FFT apertures with normalization
took 0.21–0.22 s. Paired process CPU ratios for monitor on/off varied from
1.01–1.14 for active DATA and 0.79–0.95 for noise only. Disjoint background
activity and frequency changes are uncontrolled in these short samples. The
comparison establishes receipt parity and identifies the dominant work, while
leaving a precise instrumentation-overhead estimate open.

## Search service and native handoff

The replay reports elapsed native per-block search time with its snapshot
observer, block duration and receipt time. It does not measure live keep-up.
A completed precomputed simulation has no live backlog verdict. For a live
session, expose the following counters on one observation generation and
monotonic capture clock; distinguish service time from arrival time and
decision latency:

- **Input clock and capture frontier.** Monotonic acquisition time and sample
  index for the end of continuously available input; report capture
  discontinuities/sample drops. Distinguish missing samples from quantizer
  erasures and from observed quiet.
- **Received frontier.** Latest input sample received by the receiver, plus
  captured-but-not-yet-consumed samples and their age.
- **Searchable frontier.** Latest public block whose required right-hand
  support has arrived. Keep this separate from received input because future
  support can delay searchability.
- **Scored/committed frontier.** Latest contiguous ordered public block with a
  completed score/decision receipt. Report received, searchable and scored
  frontiers as block index, source-time coordinate and capture time.
- **Work remaining.** Ready, running and completed-out-of-order block counts;
  oldest uncommitted block age; pending jobs and a bounded remaining-work
  estimate where available. Keep work count separate from elapsed service time.
- **Next deadline and latency.** Next required block/quiet-slot deadline,
  capture-to-searchable delay, search service duration and capture-to-score
  latency. Compare service with arrivals to diagnose receiver keep-up.
- **Display versus receiver drops.** Snapshot sequence, display observation
  time, decision age and coalesced/dropped display frames. Count receiver
  input discontinuities and incomplete searches separately; a dropped GUI
  refresh is not a receiver drop.

Publish bounded immutable snapshots on the shared C++ application path.
Capture the wanted detector plane and candidate operands where the receiver
already owns them. Keep allocation and formatting off the audio callback,
and transfer the selected planes with bounded, discardable ownership.
Use a bounded post-score observer and capped display payloads; coalesce stale
frames when busy. Measure observer overhead against complete difficult
service, including misses and quiet blocks, before enabling telemetry by
default. The renderer has no authority over search, branch calibration,
admission, completion, detector coverage or the worker budget.

Use the existing shared control declarations, presentation state and opaque
bitmap boundary so the FLTK and Rev frontends agree on the observation,
coordinates, units, overlays and text. Keep labels and keyboard selection in
semantic controls at integration time. The standalone mockup draws its
inspector labels directly to demonstrate their placement.
[Shared GUI and snapshot ownership](../../../docs/gui-architecture.md)
· [Receiver work and backlog qualification](../block-reception/README.md#receiver-qualification-requirements)

## Verification

```sh
ctest --test-dir /tmp/matrix-detector-ui-build --output-on-failure
xvfb-run -a /tmp/matrix-detector-ui-build/matrix-detector-mockup --check-ui
```

The [Helper-off power checks](#helper-off-pep-estimate) record the later 14-target
suite and GUI run. The earlier 11-target suite and native GUI probe also passed.
In the 32-copy Automatic view, that probe recovered word 173 at a fitted
+16 ppm and +17.00 midpoint samples from +15 ppm and +12.875 start
samples. The accepted word used the nominal FFT aperture and displayed
its timing-corrected phase.

The new sensitivity measurements exercise the same native soft scorer.
`--check-soft-cover` verifies configured word receipts, pilot availability
and fallback, and quiet closure. The longer `--measure-soft-cover`
comparison independently calibrates the selected branches in whole
beacon-only records and reports the active prototype cutoffs separately.
[Soft receiver with emitted Helper and cover](soft-cover-check.md)
· [Fixed-power sensitivity and matched listening-time calibration](../block-reception/airtime-sensitivity.md)

`--check-unassisted-link` covers clean radio power on the 352-position band,
automatic diffuse dispatch, pending and final receipts, and quiet closure.
`--measure-unassisted-link` runs the fixed physical link matrix with Helper
and cover off. `--measure-long-unassisted` extends the same receiver path
to longer words and includes a compound channel-model mismatch control. Its
256-copy case retains compact word receipts instead of playback frames.
`--measure-quiet-unassisted` compares 64 and 128 copies in quiet diffuse
fading, including an eight-lag control at 128 copies. The wider lag support
applies to clean diffuse models that retain appreciable correlation beyond
eight tones. `--measure-unassisted-sync` isolates the compound mismatch
into carrier, arrival, sample clock and differential-delay model errors.
`--check-unassisted-arrival` checks all quarter-sample phases against direct
sums. `--measure-unassisted-arrival` compares a separately calibrated static
arrival search with the existing detector on held-out fractional arrivals.
`--calibrate-unassisted-arrival` and `--qualify-unassisted-arrival MULTIPLIER`
freeze and verify the combined Automatic rule on disjoint complete records.
`--check-unassisted-clock` checks signed-bin phase with a rate hypothesis.
`--measure-unassisted-clock` compares static arrival with the experimental
three-rate receiver at −30, 0 and +30 ppm. It reports a paired offline cost
and independently calibrated complete-record decisions.
`--screen-unassisted-clock`, `--calibrate-wide-unassisted-clock`, and
`--qualify-wide-unassisted-clock MULTIPLIER` reproduce the resource screen
and frozen holdouts for the operating 17-rate profile.
The clean Flat radio power fixture measures a 2,181 Hz occupied digital
bandwidth and −26.3 dB peak outside the 2.8 kHz band at 1 mW. The estimate
uses the two-word sampled waveform and the documented observer window.
[Test inputs and results](unassisted-link-check.md)
· [Unassisted HF link budget and diffuse observation bound](../../../_ref/algorithms-matrixModem/fsk-unassisted-hf.md)
· [FHSS observer and interference measurements](../../../_ref/algorithms-matrixModem/fsk-fhss-interference.md)

## Long-duration native reception

`--receive-long-fsk` reads little-endian interleaved complex float32 IQ
from a file or `-` for stdin. The input starts 64 real samples before
the first configured physical block. Each block contains 64 tones of
512 samples. Set the first keyed ordinal, blocks per ten-bit word, and
the admission cutoff for the configured observation model. For example,
the 60-minute Moderate experiment uses the following settings.

```sh
/tmp/matrix-detector-ui-build/matrix-detector-mockup --receive-long-fsk capture.iq \
  --first-ordinal 0 --blocks 351 --cutoff 6.5 --dwell-ms 160 \
  --doppler-hz 0.5 --delay-ms 1 --evidence covariance
```

The same native scorer supports 32, 64, 128, 256 and 352 centered tone
positions and a configurable dwell. Match the sample cadence to the dwell
at 512 samples per tone. A 40 ms dwell with 64 positions gives a nominal
1,600 Hz tone grid, while a 160 ms dwell with 256 positions gives the same
nominal width with finer spacing. Choose diagonal energy, bounded
covariance, full-word coherent evidence, or segmented coherent evidence.
`--evidence segmented-coherent --coherent-blocks N` preserves coherent
gain inside each configured segment and accumulates powers for every word
across segments. The default row reference removes common FFT-row scale
bias in white noise. Select `--normalization robust-reference` when the
input contains persistent lines or a colored noise floor. This adds
bounded adaptive whitening and uses a cutoff calibrated with those
disturbances present.
`--apertures 1` chooses the nominal aperture for independently aligned
IQ. The default `--apertures 3` retains all three residual apertures until
the logical receipt.

A supplied capture reference can use `--clock-ppm` and optional fractional
`--clock-phase` to correct the actual sample stream with the native
resampler. This uses 64 additional corrected preroll samples and real
filter lookahead beyond the final right guard. Tune the complex baseband
to the configured carrier, or supply its measured constant offset with
`--frequency-offset-hz`. The receiver retains one
guarded physical block, bounded covariance history and fixed all-word
state, independent of the duration. Physical completion follows two
consecutive scored absences for the configured word length. A word with
missing samples retains its fully observed blocks, and covariance history
restarts after a gap. `--partial-cutoff` can admit DATA from that evidence
using a cutoff calibrated for the observed coverage. Scored absence
requires a fully observed word. The receipt reports the number of observed
blocks, and EOF leaves unfinished words pending. Long records use compact
receipts through this entry point. The graphical replay keeps its bounded
short captures.

[Native long-link methods and measurements](long-link-check.md) ·
[Long-duration channel limits and timing research](../../../_ref/algorithms-matrixModem/fsk-long-duration.md) ·
[Native receiver interface](../block-reception/long-receiver.hpp)

### Direct FSK under diffuse HF fading

`--sweep-diffuse-cover` compares the keyed tone-energy branch, the existing
coherent window search, and the joint rule with tone-energy priority. Each
branch sees the same received samples and searches all 1,024 words at each
configured ordinal. Both DATA slots carry fixture word 173, with a different
keyed schedule at each ordinal. Tone-energy evidence uses local bin-power normalization
and accumulates over the keyed positions. Coherent evidence searches windows
of 2 to 64 tones using the existing keyed phase and timing corrections. Both
receive the intact transmitted cover. Helper pilots and the auxiliary are
emitted and propagate through the diffuse channel. These tests supply the
receiver's calendar and do not exercise synchronization from the pilots.

The six-level sweep fixes nominal FSK block E/N₀ at 26 dB before diffuse
fading and cover. It uses the 128-position grid, 1 mW FSK and a 100 W sampled
radio peak reference. The two equal-mean-power scattered rays use 0.5 Hz
full 2σ width with 1 ms excess delay, and 1 Hz with 2 ms, respectively.
The experiment pairs the native test inputs across levels and profiles.
Each cell uses 39 independent beacon-only first-slot calibration draws,
12 fresh two-word DATA bursts and 12 fresh beacon-only bursts. Strictly
exceeding the largest calibration score gives a marginal predictive budget
of at most 1/40 per branch for that matched first-slot null. The joint
rule can use either branch and has a 2/40 union bound for that null.
Physical quiet and delayed-tail measurements are separate.

| Cover per 6.25 Hz bin | Integrated cover | Tone energy words, moderate / disturbed | Coherent words, moderate / disturbed | Tone energy complete bursts, moderate / disturbed | Observer FSK activity hits, energy / tone |
| --- | ---: | ---: | ---: | ---: | ---: |
| Off | 0 mW | 24/24 · 24/24 | 22/24 · 12/24 | 12/12 · 12/12 | 62/64 · 64/64 |
| −10 dB | 13.4 mW | 24/24 · 24/24 | 19/24 · 5/24 | 11/12 · 12/12 | 41/64 · 51/64 |
| −5 dB | 42.4 mW | 24/24 · 24/24 | 8/24 · 1/24 | 10/12 · 9/12 | 17/64 · 5/64 |
| 0 dB | 134 mW | 7/24 · 4/24 | 2/24 · 0/24 | 1/12 · 0/12 | 1/64 · 1/64 |
| +5 dB | 423.7 mW | 0/24 · 0/24 | 0/24 · 0/24 | 0/12 · 0/12 | 0/64 · 1/64 |
| +10 dB | 1,340 mW | 0/24 · 0/24 | 0/24 · 0/24 | 0/12 · 0/12 | 0/64 · 0/64 |

Complete bursts require both correct words, receiver closure by the second
fully quiet aperture, and no extra admitted word in the tail or quiet
apertures. At −5 dB the energy branch falsely admitted 5/24 and 1/24
beacon-only active apertures, and 2/48 and 4/48 physically quiet apertures,
in moderate and disturbed respectively. The joint rule gained no correct
words and could add false admissions. Peak pilot headroom also fell as cover
increased. The sum of the pilots' burst means was 50.48 W with cover off,
45.01–46.72 W at −5 dB, and 19.03–26.74 W at +10 dB. The auxiliary averaged
2.173 mW.

These historical observer rows combine two fixed transmitted waveforms per level with
32 paired active noise draws and 128 null holdouts per waveform. The direct
AWGN observer knows the timing and grid, and its scores do not use the keyed
schedule. At −5 dB the no-FSK false hit counts were 3/256 and 0/256. Whole
beacon hits were 64/64 for both observer scores at every level. These are
conditional observer results and do not measure perceptual interference or
the probability that a different observer detects activity.

`--confirm-diffuse-cover` repeats the comparison around the viable range
using disjoint seeds. Calibration takes the maximum across **all** apertures
of each of 79 no-DATA bursts, including the partial tail and two fully quiet
apertures. This yields a marginal predictive limit of 1/80 per branch or
2/80 for the joint rule for a new exchangeable no-DATA burst. It does not
bound errors after real DATA or calibrate a future link by itself. Each
cell has 16 fresh two-word DATA bursts and 16 fresh beacon-only bursts.

| Cover per bin | Integrated cover | Tone energy words, moderate / disturbed | Coherent words, moderate / disturbed | Tone energy complete bursts, moderate / disturbed | Observer FSK activity hits, energy / tone |
| --- | ---: | ---: | ---: | ---: | ---: |
| −10 dB | 13.4 mW | 32/32 · 32/32 | 23/32 · 11/32 | 16/16 · 16/16 | 65/96 · 91/96 |
| −7.5 dB | 23.8 mW | 32/32 · 32/32 | 20/32 · 10/32 | 16/16 · 16/16 | 43/96 · 52/96 |
| −5 dB | 42.4 mW | 31/32 · 32/32 | 16/32 · 5/32 | 15/16 · 16/16 | 29/96 · 16/96 |

In every confirmation cell, tone energy admitted no wrong DATA words,
0/16 beacon-only bursts, 0/32 partial-tail apertures and 0/64 fully quiet
apertures. The 0/16 holdout result still permits a one-sided 95% binomial
upper limit of 17.1% for each cell at its fitted cutoff. The paired joint
rule gained no correct DATA words and lost one correct closure per cell
from an extra tail admission. Among the tested levels with full recovery,
−7.5 dB gave fewer observer activity detections than −10 dB. The stronger
−5 dB cover reduced them further and missed one word.

The confirmation observer uses three fresh transmitted waveforms per level.
No-FSK false hits were 9/384 and 0/384 at −10 dB, 5/384 and 0/384 at
−7.5 dB, and 5/384 and 4/384 at −5 dB. Both scores detected the whole beacon
96/96 times at every level. At −7.5 dB, the pilots averaged 46.69–47.83 W
combined under the same 100 W sampled peak reference. The auxiliary
averaged 2.173 mW.

A level stress check held the emitted waveform fixed for seed
`0x8a963b0293dc7115` (the first confirmation observer source) and increased
the direct-path observer's nominal FSK block E/N₀ from 26 to 62 dB. Both
scores detected FSK activity 32/32 times at 62 dB at all three lower cover
settings. At −7.5 dB, the energy and tone activity counts at 26 dB were
10/32 and 14/32, and the corresponding null holdouts at 62 dB were 1/128
and 0/128. These scores know the grid and timing and use a no-FSK feature
center calibrated for that particular emitted background.

The two offline runs took 33.38 s with four cell workers and 36.99 s with six
on a Ryzen 5 PRO 5650U with 12 logical CPUs. They score the native receiver branches under the
matched cutoffs described above. The visual mockup still uses its
provisional reference cutoffs. These experiment times cover independent
trials and do not measure sustained single-stream capacity.

The focused native check also exercises a near-static diffuse control with
0.001 Hz width, zero excess delay, 14 dB nominal block E/N₀ and −10 dB/bin
cover. In its first aperture, tone energy scores 3.85 against 5.48 and
the coherent branch recovers the correct word at 17.35 against 12.97.
Automatic leaves the joint rule available for this custom geometry.
[Channel assumptions and energy bounds](../../../_ref/algorithms-matrixModem/fsk-diffuse-cover.md)

### Keyed cancellation checks

`--check-keyed-cover` compares the same two keyed FSK words, Helper budget and
nominal +10 dB cover target within each paired run. The 128-position FSK grid
uses 1 mW FSK and 1.34 W integrated cover at a 100 W radio peak reference.
Four fixed development seeds per channel select cover sessions and ambient
noise draws. The paired receiver reports decisions with cover intact,
received-sample cancellation, and supplied exact subtraction. The Flat and HF
moderate profiles use 26 dB block E/N₀. HF stressed uses 20 dB and a faster,
longer delayed ray. Each observer sees 32 active and 128 no-FSK exposures per
emitted waveform, with shared direct-path noise draws between paired hypotheses.
The seeded observer draw families repeat across emitted waveform sessions.

The receiver test also exercises a wrong key, a wrong nonce and a calendar
offset outside the keyed lag search. It compares their receiver fallback
decisions, observer counts and emitted spectrum with the matching reference
case. Beacon-only nulls test for wrong native admissions when a correct cover
session is active. The −50 dB DATA stray setting exercises a 64-position grid
with a matching and mismatched cover reference. The final slot still undergoes
a physical scored quiet check in every active run. These fixtures establish
paired behavior for this waveform and configured calendar. Use broader null
and word draws before setting operational thresholds.

| Receiver profile | Cover intact | Received-sample cancellation | Exact subtraction | Measured cover suppression |
| --- | ---: | ---: | ---: | ---: |
| Flat | 0/8 | 8/8 | 8/8 | 31.1–32.6 dB |
| HF moderate | 0/8 | 8/8 | 8/8 | 28.5–29.2 dB |
| HF stressed | 0/8 | 4/8 | 5/8 | 25.6–25.9 dB |

These runs produced zero wrong DATA words. Each Flat and HF moderate observer
group yielded 2/128 activity hits by energy and 1/128 by tone, with 3/512 and
4/512 no-FSK hits respectively. The complete beacon yielded 128/128 hits by
each statistic. HF stressed used a different direct-path signal level and
yielded 1/128 activity hits for each statistic. The mismatched-reference
controls gave the same observer outputs as the matching-reference run. They
admitted no cover fits. Both beacon-only nulls yielded two scored absences,
and the 64-position fixture recovered 2/2 with the correct reference. A local
Release test measured about 0.15–0.38 s of fit compute for one 20.48 s active
burst with quiet tail. This is a bounded prototype measurement.

`--confirm-keyed-cover` used two untouched cover and channel-noise seeds per
profile after the fit was fixed. Flat and HF moderate each recovered 4/4 words
with received-sample cancellation and with exact subtraction. HF stressed
recovered 1/4 with the estimated fit and 0/4 with exact subtraction. All three
profiles recovered 0/4 with cover intact and reported zero wrong words with
the estimated fit. Each group saw 0/64 FSK-activity hits by either statistic
and 64/64 whole-beacon hits by both.

The initial 512-sample acquisition and unrotated fits recovered 1/8 on HF
stressed at about 16 dB suppression. A synthetic narrowband mismatch probe
also found occasional admitted tiles at narrower widths. The longer correlation
screen, competing-lag contrast and per-path phase rate reduced these issues
in the checked cases. Using 512 samples per fine-fit flank reduced the
stressed residual further and recovered four words. Doubling the separate
phase history produced the same recovery and suppression to the reported
precision. The current stressed result has one miss that the exact-subtraction
comparator recovered, plus three misses in that comparator. Channel equalization,
empirical false-admission calibration and hardware tests remain distinct
qualification questions.

The remaining extra stressed miss in the development fixtures moved the
native energy margin from +0.31 with exact subtraction to −0.39 with the fit.
Both coherent margins were below cutoff. The residual at the scheduled bins
was −16.3 dB relative to the exact observation, within the −18.0 to −14.7 dB
range across the stressed development slots. In the separate confirmation,
one stressed word crossed the energy cutoff in the opposite direction,
from −0.40 with exact subtraction to +0.07 with the fit. These are small
native score changes at the admission boundary. Neither outcome identifies a
general cause of the remaining misses.

The historical cancellation run's Release CTest and native GUI checks covered
the +10 dB configuration. The [Power results dialog](keyed-cover-results.png)
records that moderate two-ray run selected through the native 960×740 interface.

### Independent pilot and auxiliary checks

The current Release checks cover the absolute 1 nW request, relative cover,
the observer-bin target, the four waveform modes, default and tighter DATA
stray limits, and over-reference input with no pilot headroom. At a 100 W CW
reference and 1 mW FSK, the default −30 dB DATA limit selected 128 positions.
A −50 dB limit selected 64 positions with a −52.2 dB bound. A −300 dB limit
failed explicitly for every candidate. The comparison keeps the requested
FSK, cover, and capped auxiliary powers.

In the deterministic 26 dB runs with cover off, the simulated 100 W sampled
peak yielded 33.63 W and 16.85 W mean at the high and low pilots. The 950 Hz
auxiliary measured 3.981 mW peak and 2.173 mW mean. DATA stray was −42.2 dB
relative to 1 mW FSK, versus −41.6 dB at the same pilot levels with the earlier
auxiliary allocation. The pilots' burst edges contributed most of the leakage
in this fixture, so the change in auxiliary power had a small effect on total
integrated stray. After propagation and the DATA FIR, Helper alone measured
−42.2 dB on Flat and −41.0 dB on HF moderate, relative to nominal FSK. The
native receiver recovered both words after DATA isolation in each profile.
Feeding the same capture to the full-band quantizer recovered 1/2 and 0/2.

In one Flat +10 dB cover run, the 1.34 W of cover reduced the available pilot
mean to 23.56 W in total under the same peak limit. The receiver recovered
0/2 with cover and 2/2 with model-supplied exact subtraction. Narrowed receiver
cutoffs are provisional. Neither these two-word results nor the sampled stray
screen qualifies pilot acquisition, auxiliary metadata recovery, or the
radio's reciprocal mixing, intermodulation and peak response.

### Earlier calibrated fixed-split and cover checks

The earlier calibrated-power Release build passed all five CTest groups. It covered
the absolute 1 nW request, FSK-relative settings, wide and narrowed dB targets,
all four waveform modes, and the 128, 64, 32 and 16-position placement choices.
A digital isolation test retained both DATA edge tones within 2% amplitude and
rejected the three Helper centers by at least 80 dB on the flat aligned fixture.
The receiver check exercised common sampled input before and after isolation,
bounded filter support, and final scored quiet. A standalone observer check uses a
half-open bin range, with the exact upper-edge test falling outside DATA until
that band is extended by one bin.

In one flat 26 dB run, the 100 W Helper / 1 mW FSK / 1.34 W cover request
produced a 101.34 W mean and 378.2 W sampled peak. The burst passed the defined
digital mask with 2,253 Hz occupied width and about −35 dB peak out of band.
The shared radio budget and all four tested Helper placement layouts failed.
At that resolved 128-position fallback geometry, the measured cover ratio was
10.9 dB in the scheduled bins for the +10 dB nominal setting. The native
receiver got 0/2 words from the covered burst before or after DATA isolation.
After isolation it got 2/2 with cover off, 2/2 with supplied exact subtraction,
and 2/2 with the modeled 10° subtraction error. Each word count is illustrative.
Both whole-band observer statistics detected 32/32 bursts. Both resolved-band
FSK-activity statistics detected 0/32 over the same ongoing beacon and cover,
with holdout counts of 0/128 for energy and 2/128 for the tone statistic.
These are paired thermal draws for one transmit waveform, not a field ROC.

The Release build passed all four CTest groups with the cover experiment. The
cover check validates repeatable explicit fixture keys, different waveforms for
different fixture keys, exact component reconstruction within float rounding,
power matching, observer trial counts, the digital spectrum check and final
scored quiet input. It exercises 25% cover on Flat at 26 dB block E/N₀, 50% on HF
moderate at 26 dB, and 75% on Flat at 20 dB. A native Xvfb check exercised changing
cover in the initial implementation, result availability after replay, and
resetting to Off. The [fixed-total results dialog](cover-results-reference.png)
records an interactive 50% run of that configuration.
The standalone block-reception driver's signed-frequency and timing checks passed
with its ordinary build.

In one 50% headless run, the configured receiver recovered both active words in
all four comparison rows. The digital composite measured 2,320 Hz occupied
width and −96.5 dB peak out of band by the stated Welch check. At 26 dB direct
AWGN, the tone observer went from 32/32 hits on Shaped Off to 6/32 with cover.
The energy observer recorded 6/32 in both conditions. At 62 dB both observed
all 32 active exposures with cover. Strong-path tone contrast went from 43.8 dB
to 25.6 dB, with a 15.1 dB increase in the other-bin floor. Quiet holdout false
alarms were 1/128 for energy and 0/128 for tones. These sample counts are
conditional on one cover realization and one waveform schedule. The 75% run
also recovered both words in its two 20 dB slots. Sensitivity change across
words, channels and cover realizations requires a larger paired trial.

The noise-floor and playback refinement passed all three CTest groups. At
both 0.1 and `1e-30` reference sample variance, the ideal monitor's mean
off-tone bin powers were 1.004, 0.987, 1.010, and 0.995 times the configured
mean floor over its two active and two quiet blocks. The noise texture
and scheduled bright peaks remained visible. Transmit peak, native scores,
words, coherent window sums, and closure matched `eb5fdb9e` in six matched
traces. Xvfb verified that TX's native FFT waits for its receipt, TX hides the
replay controls and cannot restart through their callbacks, and changing
TX source preserves the source clock. The five Simulation options were
present. Deterministic timeline checks covered both duration endpoints and
the final receipt. Native default playback took about 3.04 s including
display refresh.

The Release build passed the five reference replay cases, native simulation,
and source-time playback checks. Simulation checks preserved the unity
source peak, frequency/phase through fractional timing at the center and
both band edges, receipt order, and two full post-tail blocks in a seven-block
custom trace. An isolated-effect probe changed each configured channel
parameter individually and verified that all seven changes affected the
modeled receiver plane. The original `--format-example` and `--timing-checks`
outputs matched `ed0628ae` byte for byte.

The native Xvfb check exercised RX and both TX sources, score availability,
accelerated playback, custom apply and left history controls. The default
replay took about 3.04 s including display refresh. Visual checks covered
1280×850 and 960×740. A native pointer drag scrolled to the opening block
after replay. The channel dialog rejected non-numeric input, accepted Cancel,
and saved a signed custom RF offset of +0.03125 Hz. The final settings line
reported the applied value.

| Modeled profile | Native decisions in public block order |
| --- | --- |
| Flat | 173, 173, absent, absent with closure |
| HF moderate | 173, 173, absent, absent with closure, absent |
| HF stressed | 173, active slot scored absent, absent with closure, absent |

These are deterministic cases on the same configured surrogate schedule
and seeded noise. The stressed trace demonstrates that scored closure
can occur despite an unrecovered word. Its matched earlier linear
interpolation lost both active words. The analytic sampler corrects the
timing model and preserves the frozen native decision rule.
[Timing and detector-display research](../../../_ref/algorithms-matrixModem/fsk-detector-display.md#fractional-timing-and-apparent-fading)

The replay uses the full-precision branch cutoffs 5.4825679756065577 and
12.971312488796894. The original calibration used order statistic 398 of
399 Gaussian quiet blocks with seed `0x962ec1`, giving a nominal aggregate
predictive budget of 1% per block. The application-level specification has
a separate provisional target of 10⁻⁴ per quiet block.
[Original calibration and matched comparison](../block-reception/README.md#coherent-branch-and-protected-per-tone-fallback)

| Replay fixture | Source | Measured outcome |
| --- | --- | --- |
| Weak tones | Seed `0x3ab067`, row 14, ordinal 2, 18 dB block E/N₀ | Word 682 by coherent admission. Per-tone 5.028, coherent 27.332. |
| Phase resets | Seed `0x3ab067`, row 2, ordinal 1, 18 dB | Word 306 by per-tone admission. Per-tone 6.930, coherent 10.652. |
| Quiet input | Gaussian complex noise, seed `0x129e1f`, ordinal 0 | Scored absence. Per-tone 4.574, coherent 10.745. |
| Missing input | No samples | Unscored. |
| Pinned TX replay | Flat local path with seeded noise, seed `0x4d4154524958`, ordinal 0, 40 dB | Planned word 173 and a matching local receiver admission. |

All run on the configured surrogate schedule family `0xaa6218f2`. The two
18 dB cases were selected to demonstrate different branch outcomes. They
are reproducible fixtures and supply no independent reception-rate estimate.

The 1280×850 [RX](reference.png), [TX](transmit-reference.png), and
[scrolled simulation](simulation-reference.png) images record the layout,
noise-floor scale and Simulation replay controls before the cover addition.
The 960×740 layout was also checked under Xvfb.
The replay provides no receiver throughput claim, and the
retained [Matrix calibration](../../../_ref/algorithms-matrixModem/fsk-presence-calibration.md)
depends on its measured input and search bank. The separate
[high-fidelity Robust appraisal](../../highFidelity-triple_Robust_Modem/README.md)
supplies channel stress examples, with its own waveform and scope.
