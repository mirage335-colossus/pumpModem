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
It uses a configured block/ordinal, surrogate schedules, a flat-path or
phase-reset fixture with generated complex baseband, FHSS off, and a finite
search. The experimental target opens no audio devices. Production Matrix
operating profiles, unknown-start acquisition, interoperable framing, field
sensitivity and sustained service have separate qualification requirements.

[Detector phase, visibility and service research](../../../_ref/algorithms-matrixModem/fsk-detector-display.md)
· [Prototype source](mockup.cpp) · [Snapshot interface](replay.hpp)

## Run the native mockup

From the repository root, reuse the normal FLTK build. Run `./build.sh` first
if `build/dev/third_party/fltk/FLTKConfig.cmake` and its built library are absent.
For a different built profile, set `-DFLTK_DIR=/path/to/built/third_party/fltk`
at CMake configuration.

```sh
cmake -S _appraisal/algorithms-matrixModem/detector-ui \
  -B /tmp/matrix-detector-ui-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/matrix-detector-ui-build
/tmp/matrix-detector-ui-build/matrix-detector-mockup
```

`--scenario weak|phase-reset|quiet|missing|tx` selects the opening case.
`--size 960x740` opens the minimum layout and `--evidence` opens the per-tone
plane when available. Click a waterfall row to inspect the cell. Use Up and
Down to move through cells while the plot has keyboard focus.

## Replay dropdowns

| Control | Choices | Effect |
| --- | --- | --- |
| **Replay case** | RX weak tones, RX phase resets, RX quiet input, RX missing input, TX local expectation | Run one seeded native reference fixture. TX shows scheduled marks from the locally generated signal and the local detector result. |
| **Detector plane** | FFT bin power, Per-tone evidence | Switch the main plot between captured transform power and the per-tone branch's exact 0–15 evidence codes. The FFT follows the selected branch aperture. The evidence plane uses the per-tone winner's aperture. |
| **Track** | Block decision or TX planned marks, Per-tone maximum, Coherent maximum | Follow the admitted word or inspect either branch's best candidate. An exploratory maximum is dotted and labelled by its cutoff status. Quiet starts with no track. TX opens on its planned marks and can inspect either actual local receiver branch. |
| **Phase reference** | Corrected, Raw projection | Inspect the selected coherent candidate's phase with or without its keyed, timing and carrier corrections. The sum always corresponds to corrected contributions. TX planned marks show the keyed phase offset for the selected cell. |

The evidence plane and coherent track use different statistics and can use
different sample intervals. Picking the coherent track switches the plane to
FFT bin power. Switching to per-tone evidence clears an explicit coherent
track. The decision view suppresses an overlay when the current plane uses
a different branch. In TX, per-tone evidence selects the local per-tone track.
Missing observations disable the three display choices.
Only the replay-case choice runs the scorer.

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
  10.24 s. Label the actual coarse FFT start relative to the nominal public
  block. The time axis is relative to the first aperture shown. Fine coherent
  timing in this fixture is a phase correction of that coarse projection.
- **Color.** FFT pixels are power in dB relative to the same row's in-band
  median power, displayed with fixed endpoints −12 and +18 dB. That median
  is a display reference and can change with interference or band occupancy.
  It does not calibrate absolute level, receiver word confidence or SNR. The
  energy plane uses the scorer's separate normalization and fixed 0–15 codes.
- **Boxes.** The center represents the candidate's scored bin on its row.
  The outline has a minimum visible width on screen. The inspector gives the
  actual selected aperture width and code where applicable. Solid green is
  the admitted track, dotted cyan is a branch alternative, cyan in TX is a
  planned mark, and amber identifies the selected cell. A box identifies
  a contribution to the word hypothesis. A tone need not produce an
  individually resolved peak.
- **Phase beside the plot.** For the current coherent window plot one
  wrapped phase angle per nonzero projection, in cell order. Dot size
  follows magnitude within that window. Select a cell to read its exact
  position, I and Q and display angle. Group the selected window's actual
  complex tree sum with the cells that contributed to it, and show its I/Q,
  magnitude, angle, width and selected corrections. Angles of absent or
  zero-valued projections are unavailable. Small magnitudes can carry little
  phase information. The corrected angle describes the searched fit.
- **Decision.** Show both native branch maxima and their own frozen cutoffs.
  Indicate which branch admitted the word. The per-tone winner has priority
  when both pass. Use **Scored absence** for a completed below-cutoff search
  and **Unscored** for a missing observation. The replay addresses one block
  at a time. The live completion rule requires two consecutive full scored
  absences after the last admitted block. Unscored input breaks that count.

The prototype captures bin power from the FFT already used by the native
search. It also captures actual quantized energy evidence, complex operands,
winning window sums and branch results. Changing either display plane or
overlay does not compute a transform or re-score any observation.

## Controls for an integrated Matrix modem

The reference profile is read-only. Its 6.25 Hz spacing, 160 ms cells,
352 positions, 64 tones and no hopping are experimental settings.
Offer product controls when a controller owns the corresponding supported
setting and declares eligibility.

| Proposed dropdown | Options when implemented | Apply boundary |
| --- | --- | --- |
| **Modem** | Matrix FSK alongside the existing modems | Shared application mode switch and session lifecycle. |
| **Operating source** | Live audio, Simulation, and an explicit test loopback if supported | Start the selected service with a new configuration generation. Send and Listen follow ordinary actions. |
| **Profile** | Qualified named waveform profiles with compatible geometry and channel assumptions | Validate the whole setting for both peers before applying. Show spacing, tone hold, occupied band, repeats and hopping as profile facts. |
| **Key** and **Audio input / output** | Validated loaded key choices and enumerated devices | Use existing shared key handling and negotiated device capabilities. |
| **Calendar / link settings** | Qualified configured schedule and sideband choices, with numeric frequency/address where needed | Validate and apply together with profile and key. Preserve a stable public interpretation through the observation window. |
| **Detector plane / Track / Phase reference / History** | The display choices above plus available live history lengths | Presentation state only. |

Path loss, simulated transmit power, channel effects and Helper settings
belong to the applicable simulation or research surfaces. Receiver search
grid, cutoffs, worker budget and arithmetic follow the qualified profile and
runtime policy. Display choices leave all configured hypotheses active.
[Original tentative options](../../matrixModem.md)
· [FSK waveform and receiver specification](../../matrixModem-FSK.md)
· [Application GUI control contract](../../../docs/gui-contract.md)

## Search service and native handoff

The replay reports elapsed time for one native search with its snapshot
observer and the duration of that input block. Live backlog is unavailable.
For live keep-up diagnosis, export these quantities from the session using
one observation generation and capture clock.

- **Capture frontier.** End of the latest continuously available input,
  capture time and any discontinuity. Distinguish sample loss from quantizer
  erasures and from an observed quiet interval.
- **Ready frontier.** End of the newest public block for which required
  right-hand sample support has arrived. Measure ready, running and ordered
  commit progress independently when workers can finish out of order.
- **Ready backlog.** Public time between the ready and contiguous scored
  frontiers, with ready/running counts and age of the oldest unfinished
  block. Show captured but not yet ready input separately. Use capture and
  decision timestamps to diagnose service rate and latency against arrivals.
- **Display receipt.** Observation time, decision age, snapshot sequence
  and coalesced display frames. A missing display update has its own
  indication, independent of receive input drops or incomplete search.

Publish bounded immutable snapshots on the shared C++ application path.
Capture the wanted detector plane and candidate operands where the receiver
already owns them. Keep allocation and formatting off the audio callback,
and transfer the selected planes with bounded, discardable ownership.
Coalesce stale display frames when busy. Measure observer overhead against
complete difficult service, including misses and quiet blocks, before
enabling such telemetry by default. The renderer has no authority over
search, branch calibration, admission, completion or the worker budget.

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

Use the headless replay test for the weak coherent admission, phase-reset
per-tone admission, scored quiet, missing input and TX expectation. The native
widget smoke checks dropdown transitions, phase availability, resizing and
score immutability across display changes. Inspect the default and 960×740
layouts with a native display. Capture the window named
`Matrix FSK detector mockup` at 1280×850 for the [reference image](reference.png).
An X11 capture command is `import -window 'Matrix FSK detector mockup' /tmp/matrix-detector.png`.
The timing readout varies by run and host.

The Release build passed all five replay cases, exact coherent tree-sum
checks, selected energy-plane checks, and alignment of all 64 local TX
FFT peaks. A separate bounded probe matched both branch scores, winning
words and the joint decision with and without the observer. The existing
`--format-example` and `--timing-checks` outputs matched baseline
`1cafffd3` byte for byte. Native Xvfb checks passed at 1280×850 and
960×740, including selection of the local TX coherent maximum.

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
| TX local expectation | Flat local path with seeded noise, seed `0x4d4154524958`, ordinal 0, 40 dB | Planned word 173 and a matching local receiver admission. |

All run on the configured surrogate schedule family `0xaa6218f2`. The two
18 dB cases were selected to demonstrate different branch outcomes. They
are reproducible fixtures and supply no independent reception-rate estimate.

The [RX reference image](reference.png) and [TX reference image](transmit-reference.png)
serve as layout targets while this prototype remains the native integration
handoff. Refresh them when the agreed layout or data meaning changes.
The replay provides no receiver throughput claim, and the
retained [Matrix calibration](../../../_ref/algorithms-matrixModem/fsk-presence-calibration.md)
depends on its measured input and search bank. The separate
[high-fidelity Robust appraisal](../../highFidelity-triple_Robust_Modem/README.md)
supplies channel stress examples, with its own waveform and scope.
