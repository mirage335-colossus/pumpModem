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
It uses a configured block/ordinal, surrogate schedules, deterministic
complex-baseband fixtures, FHSS off, and a finite search. The experimental
target opens no audio devices. Production Matrix
operating profiles, unknown-start acquisition, interoperable framing, field
sensitivity and sustained service have separate qualification requirements.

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

The default opens the RX weak-tone fixture. `--scenario
weak|phase-reset|quiet|missing` selects an RX fixture. `--scenario tx` opens
Transmit preview with Full amplitude output. `--tx-modeled` opens
the Transmit preview with the modeled receiver source. `--simulate` computes a
complete modeled trace on a native background worker, then starts source-time
playback. `--profile flat|moderate|stressed` selects its named channel profile.
The default simulation profile is HF moderate. `--size 960x740` opens the
minimum layout and `--evidence` opens the per-tone plane when available. Click
a waterfall row to inspect the cell. Use Up and Down to move through cells
while the plot has keyboard focus.

## Modes and dropdowns

`Operating mode` selects `Receive fixture`, `Transmit preview`, or `Simulation
(fastest)`. Receive fixture runs one deterministic input and search, selected
with the `RX fixture` dropdown. Transmit preview and Simulation use a bounded
continuous native trace. It contains two transmitted 10.24 s blocks followed
by scored quiet blocks. The trace adds enough quiet blocks to include the
configured delayed path tail and two scored quiet observations, within a
four-to-seven-block bound. Simulation computes the bounded, complete trace on
a native worker at full CPU speed. Playback speed controls only its display
clock.

In Transmit preview, `TX waterfall source` selects `Full amplitude output` or
`Modeled receiver (real time)`. Full amplitude output is the default. Its
Joint view projects the emitted unit-peak rectangular tones together with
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
effects, delayed ray and Doppler separation where configured. A native worker
computes the bounded monitor trace, then Transmit preview advances once at 1×
source time. Changing the view or channel reference preserves that clock.
The operator can inspect history or use `Follow` during or after the
preview. Replay transport belongs to Simulation, which uses this
modeled-receiver path, computes its trace unpaced, then plays it for diagnosis.
`Channel profile` is active in both trace modes.
The current named profile values come from the
native `settings_for()` implementation:

| Profile | Block E/N₀ | Complex-sample noise variance | Oscillator offset | Oscillator drift | Arrival offset | Sample-clock error | Delayed ray | Ray Doppler separation |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Flat | 26 dB | 0.02 | 0 Hz | 0 Hz/s | 0 samples | 0 ppm | 0 ms | 0 Hz |
| HF moderate | 26 dB | 0.05 | +0.015 Hz | +0.0002 Hz/s | +24 samples | +30 ppm | 2.5 ms | 1.5625 Hz |
| HF stressed | 20 dB | 0.1 | +0.04 Hz | +0.001 Hz/s | −40 samples | −100 ppm | 6 ms | 6.25 Hz |

Arrival is measured in 3,200-sample/s input samples. The Doppler value is the
two-ray separation in this illustrative model, not RMS spread or a qualified
Watterson profile. For Full amplitude output, the selected profile supplies
the configured virtual noise reference. The emitted waveform stays at unit
peak. The monitor projects the known rectangular waveform and the same
seeded noise realization used by the sampled receiver. The detector FFT,
coherent evidence, and decision come from actual receiver processing. The simulation
derives block E/N₀ from that unity waveform and noise variance. Other profile
impairments apply only to Modeled receiver. `Edit...` opens a custom copy of
the selected profile with fields for nominal block E/N₀, receiver-noise
reference in dBFS/bin, oscillator offset and drift, arrival adjustment in ms,
sample-clock error in ppm, delayed-ray excess delay and ray Doppler separation.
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
| **Detector plane** | Joint detector, FFT bin power, Per-tone evidence | Joint detector follows the native admitted route, showing coherent window evidence when it supports the decision and preserving per-tone fallback when that route decides. FFT power and exact 0–15 per-tone evidence remain selectable diagnostics. Per-tone evidence uses the winning energy aperture. |
| **Track** | Automatic, Per-tone maximum, Coherent maximum | Automatic follows the admitted decision and can show local TX planned marks. An explicit branch maximum can inspect an alternate hypothesis, dotted and labelled with its cutoff status. Quiet has no track unless a branch maximum is selected. TX permits inspection of both local receiver branches. |
| **Phase reference** | Corrected, Raw projection | Inspect phase with keyed, timing and carrier corrections or inspect the raw projection. The displayed sum always uses corrected contributions. |
| **TX waterfall source** | Full amplitude output, Modeled receiver (real time) | Active in Transmit preview. The default shows the ideal emitted tones against seeded reference noise. Modeled receiver applies the configured effects. Both views advance once at 1×. |
| **Channel profile** | Flat, HF moderate, HF stressed, Custom | Active for Simulation and Transmit preview. Custom appears after Edit saves a validated settings copy. Parameter values appear in the source status and detail tooltip. |
| **TX power…** | FSK only, Beacon only, Beacon + FSK, Beacon + idle FSK. Cover Off, absolute, relative to FSK, or observer-bin target | Simulation only. Set the radio reference and the active FSK power. Apply starts an unpaced run. `Power results` becomes available after its first complete replay. |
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

## Radio-referenced transmit power

**TX power…** sets the calibrated single-tone output reference in watts,
the active FSK component in milliwatts, and the optional three-tone Helper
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
| Absolute cover power | `1 nW` is `0.000001 mW`. Enter a custom value in milliwatts. Hardware audibility and the converter floor depend on the measured chain and bandwidth. |
| Relative to FSK tone | 25%, 50%, or 75% of the configured mean power of one active tone. FSK power stays fixed. Enter a custom percentage if needed. |
| Observer-bin cover target | `10 dB above tone` uses a nominal aligned 160 ms rectangular bin. Convert the integrated cover PSD to its contribution in that bin. The report compares the achieved average projected ratio against the selected goal. |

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
whole-band input using the same detector and schedule. When cover is enabled,
the normal waterfall and decisions come from the receive-sample cancellation
path described below. The comparison also reports a DATA input observation with
cover intact. The narrowed geometry and the filtered or fitted input use the
wide-profile cutoffs provisionally. A quiet or idle admission counts as a false
admit. Hardware front-end linearity, measured Helper leakage and cutoffs need
independent qualification. Beacon only transmits zero FSK and retains its
reference for sizing the cover and for the FSK-present observer comparison.
Beacon + idle FSK uses a separate fixed fixture schedule with no expected word.

Power results estimate two distinct direct-path observations, whole-band selected
emission against quiet and activity in the resolved FSK bins against the same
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

The calibrated simulation uses a fresh temporary cover key and nonce per
normal run. A second native generation from that session and the public burst
shape supplies the receiver's unit-power reference. The receiver knows the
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
direct complex AWGN path. The energy test uses whole-band mean power. The tone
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
- **Joint detector rail.** Joint detector view groups each coherent window
  and shows its native complex-sum power `|Σz|²` at the right edge in projection
  code squared. Its color scale is −10 to +55 dB relative to one code squared.
  Amber widths encode 0–15 contributions for the per-tone fallback. The rail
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

The final Release CTest run and the native GUI check covered the +10 dB
configuration. The [Power results dialog](keyed-cover-results.png) records a
moderate-HF run selected through the native 960×740 interface.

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
