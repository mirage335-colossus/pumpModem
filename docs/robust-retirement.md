# Robust Modem retirement

The desktop, terminal, framebuffer, browser and native worker share the modem
selector. **Screensaver** is the ordinary desktop default and displays local
satellite predictions without claiming devices. **Matrix** is the default for
an explicit simulation launch, including zLab simulation. **Legacy** needs a live
audio stream, which can come from a [virtual transceiver](virtual-transceiver.md)
on Linux. It remains disabled in simulation-only sessions.
A saved Robust selector or page cannot start a different modem. The CLI
rejects retired audio commands before it opens files or audio devices.

The last pre-retirement tree is `3493d4fc6c30749ec881cd23db03bbe30159f198`.
Use that revision to inspect the former sources, command examples or test
oracles referenced in the [historical guide](indexes/robust.md). Research,
measured results and earlier unsuccessful experiments keep their original
scope. A Robust result cannot establish sensitivity, capacity or GPU
performance for a different receiver.

The [analytical bounds calculator](../tools/triad_coverage_bounds.py) and its
[numerical reference checks](../tests/test_triad_coverage_bounds.py) remain
available to reproduce the published calculations. They have no modem code
dependency and do not run as a Robust CI job. Historical validation receipts
retain their original paths and hashes.

## Where the regression coverage lives

Each row identifies a former dependency or test responsibility and where to
check it now. Shared primitives keep their own tests. Modem-level tests use
the receiving modem's actual completion rules and controller.

| Former coverage | Surviving checks and behavior |
| --- | --- |
| CLI operation selection | [Fast CLI routing](../tests/test_fast_cli.py) checks rejection of the retired commands before option handling or output creation, then exercises `fast-info`. |
| Live audio and continuous clock | [Audio stream](../tests/test_audio_stream.py), [clock](../tests/test_continuous_clock.cpp), [ALSA](../tests/test_alsa_audio.cpp) and the Windows audio contracts cover bounded copies, clock options, timing and device errors. The device-free bridge retains the mapped-capture frame format. |
| Live session ownership and completion | [Matrix duplex](../tests/test_gui_matrix_duplex.cpp), [Matrix audio](../tests/test_matrix_audio.cpp), [Fast live](../tests/test_gui_fast_live.cpp) and [Legacy live](../tests/test_gui_legacy_live.cpp) exercise their own capture, playback and shutdown paths. [Matrix simulation](../tests/test_matrix_simulation.cpp) checks scored quiet and gaps. [Fast session](../tests/test_fast_session.cpp) checks its own receive and output lifecycle. |
| Helper timing, power, metadata and transmission keys | [Carrier](../tests/test_helper_carrier.cpp) and [metadata](../tests/test_helper_metadata.cpp) stay in the shared contract group. [Matrix GUI](../tests/test_gui_matrix.cpp) and [audio](../tests/test_matrix_audio.cpp) cover the configured key, disposable noise, public callsign and calibrated drive. Shared sample coordinates are in [modem_coordinate.hpp](../src/modem_coordinate.hpp). |
| Channel simulation and coordinates | [Matrix channel process](../tests/test_matrix_channel_process.cpp) checks fixed-time Gaussian variance, scalar and batched knots, signed-coordinate edges and budget rejection. [Helper Carrier](../tests/test_helper_carrier.cpp) checks floor and integer conversion at representable boundaries. |
| Coding, content boundaries and crypto | [Reed–Solomon](../tests/test_stream_codec.cpp) protects the shared codec used by Fast. [Matrix wire vectors](../tests/test_matrix_wire_vectors.cpp) cover short text and exact bits. Crypto, keyring, Serpent, attachment, compression and entropy tests remain separate. |
| Keyfile, drafts, partial rows, viewing policy and stale input | [Native policy](../tests/test_gui_native.cpp) exercises real Matrix drafts, received byte filtering, incomplete history and cross-modem isolation. [Fast GUI](../tests/test_gui_fast.cpp) and [Matrix GUI](../tests/test_gui_matrix.cpp) cover key workflows, including recovery across mode changes. Matrix key services and Fast key generation remain distinct. |
| Planner, overlays, plots and native adapters | [Launch parsing](../tests/test_gui_launch_command.cpp) uses Matrix link arguments. [Layout](../tests/test_gui_layout.cpp), [bitmaps](../tests/test_gui_bitmaps.cpp), [overlays](../tests/test_gui_overlay.cpp) and adapter probes exercise the active screens, generic document widgets, menus, editors, viewport and stale callbacks. Retired numeric identifiers reserve their old values to avoid reassigning an event. |
| GPU workspace and scheduling | [Matrix Vulkan core](../tests/test_matrix_vulkan_core.cpp) separates device-free planning from physical FFT, buffer, queue and cancellation checks. [Matrix assignment](../tests/test_matrix_assignment.cpp) covers actual scheduling policy. On Linux, `matrix_gpu_unavailable` hides devices in a fresh process and checks required-GPU rejection and Automatic DATA plus quiet completion on CPU. |
| Browser and lab | [Bridge](../tests/test_web_bridge.cpp), [worker](../tests/test_web_worker.py), [preview](../tests/test_preview.py), [Wasm](../tests/test_wasm_runtime.mjs) and [zLab replay](../_zLab/test_simulation.py) exercise the supported controllers, file services, simulation-only restrictions and replay. [Browser audio](../tests/test_web_live.mjs) exercises Fast. [Lab audio](../_zLab/audio/test_end_to_end.py) exercises Matrix. [Source bundle](../tests/test_native_source_bundle.py) checks the archive independently of the receiver. |

## What retired

The three-carrier waveform, receiver, live session, dedicated GPU kernels,
planner, dedicated visualizations and capacity tools were specific to Robust.
Their numerical references, timing forecasts, fixture generators and CI jobs
retired together. A fixed Robust calendar, its Helper acquisition thresholds
and its two-slot completion oracle have no role in deciding whether another
modem passed.

Matrix still uses the shared Vulkan runtime. Existing build profiles can
continue to use `DATAPUMP_TRIAD_VULKAN` and
`DATAPUMP_TRIAD_VULKAN_REQUIRE_DEVICE`. The [manual Matrix GPU workflow](../.github/workflows/matrix-vulkan.yml)
runs the plan check on a hosted CPU and gates physical checks on explicit
dispatch to a provisioned GPU. The device checks require real execution.
A build or planning pass alone gives no evidence about GPU arithmetic.

## Verification

See the [test stages](building.md#testing-stages). Run the affected groups
with `./build.sh test GROUP`. Shared contracts, Matrix, Fast, Legacy, GUI,
frontends, web and build checks have separate groups. Native display tests
use `native` with the selected GUI backend and a display. Run the web checks
again with a prepared Wasm SDK when changing browser control bindings.
The [zLab guide](../_zLab/README.md) describes the separate worker harness.

## Local retirement checks

The Linux builds used GCC with Matrix Vulkan enabled and FLTK, Clang with
Vulkan disabled and Rev, and a separate WebAssembly build.

| Scope | Observed results |
| --- | --- |
| Matrix | Simulation, audio, duplex, GUI, assignment and wire tests passed. |
| Fast | Modem, session, simulation and GUI tests passed, including live audio, device reconfiguration and staged key generation. All ten retired CLI spellings failed before creating the requested WAV. The same executable returned a Fast capacity estimate. |
| Legacy | PSK, Olivia, session, simulation, GUI, live and polling checks passed. |
| Shared | Contract, terminal and framebuffer checks passed. Both native adapters passed under Xvfb. Rev completed 914 painted frames. |
| Channel mathematics | The transferred Gaussian and coordinate checks passed under GCC and Clang. The standalone analytical reference suite passed all 16 checks. |
| Build | Focused CI and release wiring checks and both source bundle suites passed. |

The zLab worker passed Matrix and Fast simulation through the relay. Matrix
also passed the native synthetic playback and capture tests for a word
followed by scored quiet, cancellation before DATA and early input loss.
The first fake provider had reported an audio timestamp quality unavailable
on the real ordinary playback path. The revised fixture blocks until the
scheduled epoch and reports the ordinary provider's actual timing quality.
The cancellation test excludes delivery of a completed message. It does not
qualify reuse after an unverified hardware flush.

Early Fast GUI and WebAssembly runtime runs missed internal deadlines while
other tests were active. Both passed separately with their deadlines intact.
A first fallback fixture supplied zero-valued IQ, which left the phase search
undecided. With a deterministic noise-only interval the automatic receiver
recovered DATA and scored quiet with no GPU work. The required-GPU mode
reported that no accelerator was available.

The browser live fixture previously looked for an obsolete Fast SNR control
and a single combined message cell. It also assumed that the sender appended
six seconds of silence. The default short acoustic profile uses a verified
terminal and reserves three 8,192-sample tiles at 48 kHz for drain. The
fixture now checks the default profile at both endpoints, independently
calibrates the physical link to 22 dB, verifies the drain and requires the
correct checksum and exact text on the pending row. The isolated native
worker run measured 512 ms of drain at 48 kHz and 511 ms at 44.1 kHz.
The isolated WebAssembly run passed after 180 seconds of uninterrupted
listening at each rate. Each of the four cases received the two-byte
message after two delayed capture bursts. Measured input SNR ranged from
21.94 to 22.10 dB. Both runtimes used synthetic browser audio devices.
This fixture does not qualify the missing-terminal timeout.

### Repeating focused checks

With tests and the native worker enabled in the corresponding build trees,
the focused commands below cover the transferred contracts. The WebAssembly
build uses the pinned SDK. Run the live checks separately from CPU-heavy
builds and simulations so their event-loop deadlines remain meaningful.

```sh
ctest --test-dir build/dev-web --output-on-failure --no-tests=error \
  -R '^(matrix_channel_process|helper_carrier|gui_launch_command|matrix_gpu_unavailable|gui_native_policy)$'
python3 -B tests/test_fast_cli.py build/dev-web/pump CommandRouting
python3 -B -m unittest discover -s tests -p test_triad_coverage_bounds.py
python3 -B tests/test_native_source_bundle.py
python3 -B _zLab/test_bundle.py
ctest --test-dir build/dev-web --output-on-failure --no-tests=error -R '^web_live$'
ctest --test-dir build/wasm --output-on-failure --no-tests=error -R '^wasm_live$'
```

These are local checks of the retirement change. They do not certify Windows,
a physical radio or sound card, actual GPU execution, a hosted workflow or a
release archive.
