# Build and maintenance guide

The [documentation topic index](README.md) also covers modem internals,
computational performance, weak-signal research, interfaces, security and evidence.

From a checkout with its native development dependencies installed:

```sh
./build.sh
./build/dev/datapump-gui
./build/dev/pump --version
./build.sh test contract
```

`build.sh` supports Dash and traditional SVR4 Bourne shell. See the
[shell script inventory](shell-scripts.md) for maintained/generated entry points,
interpreter requirements and compatibility checks. It selects an explicit CMake
preset, reuses its output directory and
prints the application paths. CMake 3.21+, a C++20 compiler and OpenSSL 3
development files are required. The normal FLTK GUI also needs X11/Xft and font
development packages on Linux. FLTK, XZ/liblzma, QR and LDPC sources are vendored.
Python is optional for CLI/build-tool tests, and required only by the opt-in Rev
resource builder or optional dependency preparation helper. Python is not part
of the installed application. The Matrix and Fast modem implementations link into the GUI binary. The
shared Helper Carrier and Vulkan infrastructure remain available to Matrix.
The default build has no Torch dependency. The browser
profile additionally uses Python to
assemble its self-contained static page; it is not a browser runtime dependency.

Linux and Windows native builds also need the
[Vulkan development dependencies](#vulkan-and-opencl-gpu-builds).
On Fedora/RHEL-family systems, the corresponding development packages include
`gcc-c++`, `cmake`, `openssl-devel`, `libX11-devel`, `libXft-devel`,
`libXext-devel`, `libXrender-devel`, `libXcursor-devel`, `libXfixes-devel`,
`libXinerama-devel` and their font dependencies. Optional static OpenSSL package
availability varies by distribution; ordinary development uses shared OpenSSL,
while the release preset requests static OpenSSL. Supply an appropriate native
toolchain/prefix when building a portable release. There is no automatic package
installation. A missing dependency should be installed or explicitly supplied,
not recovered from an old application bundle.

For restricted Debian development hosts, the optional
[verified native dependency supplement](../third_party/build-support/README.md#native-debian-13-dependency-supplement) prepares
headers and linker aliases in a persistent ignored cache. The helper retains
archive hashes and checks installed runtime versions. The default prepared cache
is detected automatically; no build relies on `/tmp` symlinks. An explicit
`DATAPUMP_DEPENDENCY_PREFIX` overrides it.

For an isolated Bookworm-compatible target toolchain, use the separate
[source SDK](../third_party/build-support/README.md#source-sdk-for-the-bookworm-abi-baseline).
It builds pinned upstream sources rather than extracting distribution packages.
The Git repository retains the recipe; release storage holds a compiled SDK and
its complete source archive. Every new binary release retains its required
reusable dependency archives, sources and per-recipe checksums in its own
checksummed inventory. A surviving release can therefore bootstrap
those dependencies after an older release is deleted; see
[recovery from a binary release](releases.md#bootstrap-from-a-surviving-binary-release).
Download or build the SDK once, explicitly install it
with `tools/build-sdk.py install`, then pass `--sdk /absolute/path` to the same
build wrapper. Using a prepared SDK requires no container, chroot or root access.
It includes private C++ runtime libraries for CMake, Ninja and GCC helpers,
supplied by the SDK's own compiler build. Those host tools still require their
documented glibc baseline; release SDKs are built in Bookworm and audited after
relocation. The default native build remains available.

Manual releases with version/date tags, an experiment checkbox and six portable
application downloads are documented in [manual portable releases](releases.md).
Windows release and full CI jobs reuse a checksummed dependency bundle from the
durable `base` release: static OpenSSL, GLEW, FreeType and SDL2. The terminal host
uses the Windows console API and needs no curses library.
Schema-6 certification uses the target binary release's retained copy, verified
against its pinned inventory; older schemas keep the base lookup. The runner
supplies MSVC and the Windows SDK separately.
The [toolchain selector](../tools/select-windows-toolchain.ps1) prefers an
installed Visual Studio 2022, or uses Visual Studio 2026 with its installed
v143 tools. The current larger Windows images have VS2026 and v143 14.44;
the default `windows-2022` image retains VS2022. The selector sets the matching
CMake generator and pins v143 instead of adopting VS2026's default toolset.
VS2026 requires CMake 4.2 or newer. This host selection does not change the
dependency recipe or rebuild the existing base.
An absent matching recipe requires explicit
[Windows base maintenance](releases.md#windows-dependency-base); routine jobs
never start a cold dependency build. Reuse includes relocation and a check
that the consuming linker is at least as new as the recorded builder. Keep
the compiler at least as new too, within v143; the bundle contains no LTO
objects. This dependency handoff uses neither Actions cache nor artifacts.

The independent `--tui` and `--fb` options add `datapump-tui` (ncurses on POSIX,
native console on Windows) and
`datapump-fb` (SDL2 software framebuffer). Combine with `--cli` for no native GUI.
`./build.sh test frontends --cli --tui --fb` runs their focused integration group;
normal full regression requirements still apply. The TUI and framebuffer have
separate presentation/interaction implementations behind the common application.
See [frontend interfaces](frontend-interfaces.md) for dependencies and the small
single-framebuffer engine API.

Native application builds also place `datapump-audio-entropy` beside their
executables. On supported platforms, keyfile generation uses this private helper
when it needs to open a fresh audio input, so a blocked device driver can be
stopped. Where isolated capture is unsupported, it can still borrow a suitable
active capture or proceed with the warned operating-system-only fallback. Native
portable packages include and verify the helper. An application embedding the framebuffer or
terminal library must place the helper beside its own executable; if it is
unavailable, keyfile generation can continue with operating-system randomness
and displays a warning. The browser worker and WebAssembly compositions use
their host audio provider and do not launch this native helper.

Portable native Linux producers explicitly run `python3 tools/prepare-native-sdl.py
/absolute/new/preparation-directory --jobs N`, then configure with
`-DDATAPUMP_NATIVE_SDL_ROOT=/absolute/new/preparation-directory/install` (or that
environment variable). This verifies and builds the pinned SDL source with only
the CPU presentation dependencies, retaining its source, license and build
provenance in the package. Ordinary development may use system SDL; Linux SDK
and Windows builds continue to use their prepared bases. The SDL2 software host
uses X11, including XWayland on Wayland desktops; native Wayland software surfaces
require a future host adapter.
New release producers enable both frontends in Linux SDK and Windows archives,
which also supplies them to the Debian, Arch and Gentoo package pipelines.
Their `frontends` regression group runs in separate CI jobs parallel to existing
regressions. New dependency recipe IDs require explicit base maintenance; routine
release jobs never rebuild missing dependencies implicitly.


## Browser application and pipe worker

The optional `datapump-worker` and `datapump-wasm` compositions reuse the common
C++ application with browser audio. The worker has no HTTP server or socket
transport. An existing embedding application supplies actual inherited anonymous
pipes and owns all network connections. The worker closes unrelated inherited
descriptors and installs a no-socket boundary before starting the application.
Unsupported enforcement platforms fail closed. The initial worker implementation
is Linux-specific; Windows/macOS worker qualification is not implied by a
successful build of their existing native frontends.

```sh
./build.sh --cli --web-worker
./build.sh test web --cli
./build/dev-cli-web/datapump-worker --self-check
# Prepared Linux source SDK remains a separate choice for native binaries:
./build.sh package --cli --web-worker --sdk /absolute/prepared/linux-sdk
```

The ordinary Linux GUI portable package (`./build.sh package`) includes
`bin/datapump-worker` and hosted browser assets under `share/datapump/web/hosted`.
The `--web-worker` option also selects them in development or CLI profiles.
The worker shares the application, modem controllers and simulation code with
the desktop GUI. zLab can run this exact packaged worker and renderer, or
compile the same target from the current checkout. [zLab build selection](../_zLab/README.md#choose-the-application-to-simulate)
Existing coinstallable native package ownership is retained: Debian commands are
`datapump-worker` for the FLTK-owned package and `datapump-worker-rev` for the
Rev-owned package, each pointing into its own `/opt/datapump/<backend>/bin`.
The worker itself links neither toolkit nor a native audio provider. There is no
service installer, listener or CGI socket helper. Direct interactive terminal
input is not a worker transport; use the embedding application's pipe launcher.
Host file selection is a separate explicit inherited-pipe capability.

For repository experiments, [COMPILE-web](../COMPILE-web) is the short build,
test and run reference. After building, `python3 tools/preview.py worker` opens
a temporary loopback host for the native worker; `python3 tools/preview.py wasm`
serves the built static page. Open the printed URL and stop with Ctrl-C. Python's
standard library is sufficient; neither mode installs a service or builds for you.
Use `--build-dir PATH` for custom builds and `--port N` for a fixed port.

Worker mode optionally accepts `--simulation` and `--files DIR`. File choices
are relative to that explicitly permitted directory, individual files only,
at most 256 MiB; symlinks and overwrites are rejected. One tab owns one worker;
closing it or losing its heartbeat stops the child. The preview's authenticated
HTTP relay belongs to this development tool, outside the no-socket worker and
isolated renderer. It is loopback-only and is not included in application packages.

The browser-only product requires an independently prepared
[Wasm SDK recipe](../third_party/build-support/wasm-sdk/README.md). Preparation
pins official Emscripten inputs and cross-builds static OpenSSL with socket,
dynamic loading and thread support disabled. It preserves inputs and checksums;
ordinary application builds run offline with a frozen compiler cache.
The SDK entropy adapter uses browser WebCrypto through Emscripten `getentropy`,
including subsequent OpenSSL reseeds. Preparation tests real random generation,
repeated reseeding, and failure when secure browser entropy is unavailable.
SDKs prepared before this adapter must be rebuilt into a new directory from
the retained inputs; use a fresh application build tree with the new SDK.

```sh
python3 tools/build-wasm-sdk.py fetch --download --sources /absolute/wasm-inputs
python3 tools/build-wasm-sdk.py prepare --sources /absolute/wasm-inputs \
  --destination /absolute/new/wasm-sdk --jobs 4
./build.sh --wasm-sdk /absolute/new/wasm-sdk
./build.sh test web --wasm-sdk /absolute/new/wasm-sdk
./build.sh package --wasm-sdk /absolute/new/wasm-sdk
```

The Wasm profile creates `build/wasm/web/datapump-wasm.html`, an ordinary static
page with preloaded compiled C++, browser adapters and AudioWorklet bytes. Its
adjacent `web-manifest.json` records the exact input hashes and Wasm imports;
`manifest.sha256` covers those generated page artifacts. Static packages install
these files under `share/datapump/web/wasm`, with no native executable or desktop
launcher. Keep Wasm and native output trees separate. Compiler-host support is
Linux x86_64; the generated browser page is portable to Windows and Linux.
The reusable [Wasm SDK](../third_party/build-support/wasm-sdk/README.md) has its
own immutable `base` recipe, source archive and checksums. Ordinary CI and release
jobs fetch and relocate that prepared SDK; they never prepare missing dependencies.
Use explicit `sdk-base.yml` maintenance with `platform=wasm` (or `all`) when a
new Wasm recipe needs publishing.

Native CI runs focused core, modem, frontend, native, package and web scopes.
Wasm package and regression jobs run independently as well.
The `web` label is excluded from `ci-core` in both its build prerequisites and
test selection. SDK and release certification use the same separation; native
and Wasm live tests therefore never compete on one runner. Automatic push/PR
checks remain lightweight and include changes under `web/`.

Release producers build native archives and the browser archive pair in parallel.
The finalizer checks the browser source commit, prepared SDK recipe, notices and
file hashes, then adds the identical browser payload to all six native bundles.
Linux bundles also include the pipe worker and hosted adapters. The Windows
bundle includes the standalone page; it does not advertise an unsupported native
pipe worker. Debian/APT, pacman/Arch and Gentoo packages retain those same files.
Their `datapump-html` and `datapump-html-rev` commands open the coinstalled page
with the user's browser; the desktop menu also provides an HTML entry.

The page uses a single Worker and cooperative execution, without pthreads,
SharedArrayBuffer or cross-origin isolation headers. Its CSP forbids connections;
module and worklet bytes are supplied locally after page loading. HTTPS static
hosting, including GitHub Pages, can provide the browser secure context needed
for audio. A user action and the browser's ordinary microphone permission remain
required. Frame embedding also depends on the host's permission policy. Browser
files use explicit import and download; host file access belongs to the pipe
worker case. See [web frontend contracts](web-frontends.md) for the integration
boundary and remaining browser/device qualification.

The native `web` CTest group covers execution, host audio, the C++ bridge, protocol worker,
renderer, preview lifecycle/file transfers and SDK/package tools. With
`--wasm-sdk`, the same group builds the actual
module and exercises its application frames through an isolated Node VM using
preloaded assets and denied network globals. It also runs the cooperative fiber
lifecycle/stack-alignment and secure-entropy tests compiled for Wasm. Both web
profiles also drive production browser audio and actual C++ Fast live RX/TX/RX
at 44.1 and 48 kHz with a simulated physical device. The native fixture caps its
anonymous-pipe relay at 10 Mbit/s to exercise backpressure and concurrent edits.
It carries fractional-byte pacing across fragments and waits for the actual
replay/absence duration plus bounded processing allowance; the two-rate outer
envelope is 900 seconds. The current native 48 kHz fixture still exposes a
shared-pipe snapshot/PCM bandwidth underrun at that relay rate. This is a
remaining qualification failure, not a reason to raise audio credit or weaken
completion assertions; see the [recorded checks and diagnosis](validation.md#reversible-wrong-key-admission-history--15-november-2026).
These wall-clock tests run serially; do not overlap native and Wasm live suites
on the same host. They check every emitted sample and physical-drain acknowledgment. They supplement the normal contract/general
regressions. Successful C++ compilation, Node tests and static import checks do
not certify microphone, playback timing or file-download behavior in a real
browser; those require the actual browser/device matrix.

## Commands and profiles

| Command | Output/configuration | Work performed |
| --- | --- | --- |
| `./build.sh` | `build/dev`, FLTK Release, system runtime linkage | Application targets only; test cases remain available |
| `./build.sh --cli` | `build/dev-cli` | CLI without the native GUI toolkit |
| `./build.sh --cli --web-worker` | `build/dev-cli-web` | Native pipe worker plus CLI, without a GUI toolkit |
| `./build.sh --wasm-sdk PATH` | `build/wasm` | Compiled C++ and self-contained static browser page using a prepared Wasm SDK |
| `./build.sh test GROUP` | `build/dev` normally | Builds the group's prerequisites, then runs CTest |
| `./build.sh sanitize GROUP` | `build/sanitize`, Debug + ASan/UBSan, headless | Instrumented tests; default group is `contract` |
| `./build.sh package` | `build/release`, portable Release, tests disabled | Creates TGZ/ZIP and verifies both archives and relocation |
| `./build.sh --sdk PATH` | `build/dev-sdk` | Uses the prepared SDK's compiler, build tools and isolated target dependencies |
| `./build.sh package --sdk PATH` | `build/release-sdk` | Collects SDK runtime libraries/notices and enforces its glibc ceiling |
| `./build.sh test packaging` | `build/package-tests`, portable Release | Packaging fixtures and application relocation |
| `CC=clang-19 CXX=clang++-19 ./build.sh --backend rev` | `build/rev` | Optional C++23/Rev build with its extra dependencies |

Native sanitizer/CLI/Rev combinations use distinct directories. By default,
compilation uses **one fewer than the available logical CPUs**, at least one job,
subject to a RAM budget. Tests still default to two jobs. Explicit `--jobs N`,
`DATAPUMP_JOBS`, or `CMAKE_BUILD_PARALLEL_LEVEL` keep their existing meaning: they
set both build and test concurrency. `--build-jobs N` overrides compilation only,
regardless of option order. Explicit limits take precedence over automatic detection.

```sh
./build.sh test gui
./build.sh test gui --build-jobs 8 --jobs 2
```

The optional [capacity selector](../tools/build_capacity.py) uses only Python's
standard library. It accounts for Linux CPU affinity and visible cgroup quotas,
and uses available physical memory (including remaining cgroup headroom), not
total installed RAM. It budgets 768 MiB per simultaneous job after reserving the
larger of 256 MiB or 10% of available memory. Thus 2 GiB available permits up to
two jobs; a two-CPU machine uses one. This is a conservative scheduling estimate,
not an enforced memory ceiling: large compiler/linker tasks or concurrent builds
may need an explicit lower limit. No compiler flags or optimization levels change.

Detection is best-effort: no downloads, third-party Python packages, or new
required system utilities. Unknown memory caps the automatic count at two;
unsupported or failed probes fall back conservatively, and the wrapper uses one
job if Python is unavailable. macOS memory availability is an estimate from
`vm_stat`; Windows uses the built-in system memory API. No oversubscription is
assumed from idle time or compiler-cache hits.

The dedicated [zLab worker deployer](../_zLab/deploy.py) uses the same
CPU and memory detection with its own build budget. It can use all visible
logical CPUs within the container's quota. It budgets 1.5 GiB per native
CPU or Vulkan job, or 3 GiB per CUDA job, after setting aside the larger
of 1 GiB or 10% of available memory for the linker and other processes.
Inconclusive resource detection falls back to a serial build. A fresh
worker build uses Ninja when installed and Unix Makefiles otherwise.
Retries keep their existing generator. Setup shows the job count while
compiling. The deployment receipt includes configure and build wall time,
child CPU time, largest child RSS, and the detected compiler and launcher.
The managed Linode route uses this CPU-only profile. The managed RunPod route
retains its GPU-capable worker build.

For direct CMake or maintenance recipe invocations, pass the selector explicitly:

```sh
cmake --build build/dev --parallel "$(python3 -B tools/build_capacity.py)"
python3 tools/build-sdk.py build --jobs "$(python3 -B tools/build_capacity.py)"
```

The immutable Linux/Wasm SDK recipe builders retain their historical standalone
defaults to preserve existing recipe identities; base-maintenance workflows pass
the automatic count explicitly. Normal application builds continue reusing the
prepared SDK. No base rebuild is required for this scheduling change.

Use `--stop-on-failure` with `test` or `sanitize` for early CI feedback after a
failure; successful runs still execute the entire selected group.
Native GUI tests must have a display, preferably an
isolated Xvfb session; `./build.sh test native` builds and runs them explicitly.
With Mesa software rendering, set `LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2`
for H-sized hosts, or `LP_NUM_THREADS=1` as used on standard CI runners, so
drawing leaves CPU time for sampled processing and GUI polling.
Run native workflow checks separately from other heavy test/build processes:
their measured replay cadence is sensitive to CPU contention. Rev cadence
misses are advisory warnings; correctness checks still fail normally.
The wrapper does not open or control a user's desktop.

Use `--build-dir PATH` for a different compiler/toolchain. Never switch compilers
inside one configured tree. For new trees Ninja is preferred when available;
Unix Makefiles is the fallback. Existing generators are retained. Paths with
spaces and additional CMake arguments are supported:

```sh
./build.sh --build-dir 'build/custom compiler' --jobs 3 -- \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/toolchain.cmake
./build.sh -- -DDATAPUMP_DEPENDENCY_PREFIX=/persistent/native-sdk/usr
```

The SDK itself must be installed at a path without spaces because its upstream
relocation machinery has that restriction. `--sdk` owns compiler and target
dependency selection: unset `CC`, `CXX` and compiler include/library environment
overrides instead of combining them with it. SDK changes or relocation require a
fresh application build tree. For the optional Rev frontend, the source SDK
supplies its newer GCC/CMake requirements:

```sh
./build.sh --backend rev --sdk /persistent/datapump-sdk
./build.sh test build --sdk /persistent/datapump-sdk
```

SDK development and test executables also use the SDK's static OpenSSL,
`libstdc++` and `libgcc`, so they do not require the host's newer C++ or OpenSSL
runtime. Needed target shared libraries are copied into an adjacent
`sdk-runtime/` directory and found relative to the executable. Keep that
directory with development executables; use `package` to distribute a complete
bundle with notices and manifests. The destination still supplies glibc and
graphics drivers.

The initial source SDK does not include ASan/UBSan runtimes. Running `sanitize`
with that SDK fails with an explanation rather than taking those libraries from
the host. Use `./build.sh sanitize GROUP` with the native development toolchain,
or prepare an SDK that supplies the target sanitizer runtimes explicitly.

### Local output retention

Do not run simultaneous configure/build operations against the same directory.
Concurrent contributors should use separate output directories under `build/`,
keep source inputs stable during checks, and coordinate access to timing-sensitive
tests and devices. Serialize shared Git mutations and final integration. Old
top-level `build-native`, `build-agent-*` and similar directories are historical,
not current presets. For sequential work, use the standard `build/` profile and
let it rebuild incrementally across source revisions while the compiler,
generator, configuration and SDK stay compatible. Avoid date-, revision- or
session-named build copies. Use separate output under `build/` for a concurrent
comparison; after its process exits, save only useful source, input,
configuration and compact result evidence, then remove its compiled outputs. A
failed run alone is not a reason to retain its whole build tree.
Retire abandoned profiles, stale target trees and experiment-only outputs once
their active comparison or diagnosis is complete; reuse compatible incremental
outputs and caches that current work still uses. Do not purge caches wholesale
or keep dated build copies as an informal archive.

Keep only compatible local SDK/dependency caches that current work uses, plus
downloaded inputs needed for offline rebuilding. Native and Wasm SDK caches are
separate families. Before removing a superseded local SDK installation, build
work tree or archive, close processes using it and migrate or reconfigure its
dependents. Use explicit bounded paths; do not use broad cleanup globs or
automatic age-based deletion. Preserve immutable published assets under the
release contract. Keep original failure reports while required for certification
or an unresolved diagnosis; record the reason and retirement condition. Otherwise
retain the concise conclusion and provenance, then remove redundant raw outputs
when the work closes.

Workspace contents have separate purposes:

- `build/`: reusable configure, compile and package outputs for compatible
  profiles. Its `build-info.txt` records the configured source and toolchain
  context; reconfigure through `build.sh` when building newer source. Keep
  historical binary output only while a concrete comparison or diagnosis needs
  it. Prepared SDK/dependency caches remain useful only while compatible with
  current work or needed for offline rebuilding; follow their recipe, checksum
  and provenance requirements.
- `local-evidence/` (ignored): temporary, compact source-bound results,
  essential reproduction inputs and patches for active unfinished work. Each
  item needs a stated current purpose and cleanup trigger. It is not a
  general evidence or binary archive, or a session, ownership or task registry,
  and is not routine startup reading. Promote concise useful conclusions,
  including negative findings and assumptions, to maintained docs. Before
  cleanup, [preserve useful test and research recordings in Git](development.md#material-lifecycle).
  Keep virtual transceiver recordings (`.dpvtr`) out of Git history.
  Remove redundant copies and superseded reports when their purpose ends.
- `docs/`: current contracts, concise validation status and unfinished plans
  with a concrete next action and review/retirement condition. Git history
  retains superseded tracked narratives; do not append session diaries or keep
  obsolete implementation guides as historical documentation.

Every configuration writes `build-info.txt` with source revision, compiler,
backend and build flags; packaging includes it. This is configure-time
provenance, not a claim of byte-for-byte reproducibility or an uncommitted diff
archive. `./build.sh` reconfigures before building to refresh it. The application
display version is `001_00`, reported by the CLI and GUI `--version` commands.
CMake and distribution packaging use the numeric equivalent `1.0.0`; build
information records both identities. See [release versioning](releases.md).

The virtual station's **Bug** report uses a separate short revision
refreshed when the native application library builds, including incremental
builds without reconfiguration. Only the reporting source includes that
generated header. A modified-tree flag cannot distinguish two sets of
changes on the same commit. A running application keeps its original stamp.

Configuration also compiles the receive-hardening header's capability probes and
records index/barrier support, or an explicit unsupported status, in the build
information. These compile-only probes support cross-compilation; they do not
execute on or assess the target CPU. The status covers selected receive accesses
and validation boundaries, not whole-program, firmware or OS protection. See
[receive processing hardening](receive-processing-hardening.md) for architecture
coverage and the `speculation` / `build_speculation_codegen` checks.
Ninja/Make profiles also export `compile_commands.json` for editors and code
analysis, avoiding guesswork about include paths and compiler options.

## Virtual radio on native Linux

The [virtual transceiver](virtual-transceiver.md) is part of the normal
desktop build. Guests require Linux process handles and safe descriptor
closure at spawn (glibc 2.34 or later). The host needs no library to
generate FT practice. To replay or record a `.dpvtr` library, install the
native libFLAC runtime (`libFLAC.so.14`, `libFLAC.so.12` or `libFLAC.so`).
The application loads it in process. The [starter importer](virtual-starter.md)
is a separate, explicitly built tool. Neither the GUI build nor packaging
should create a library, fetch recordings or publish them.

The GUI test group includes `virtual_*` checks for process lifecycle, tuned
audio, real FT decode, recording consent, archive validation and propagation.
The [practice checks](validation.md#virtual-legacy-practice-levels) include
`virtual_practice` for live HF and RS-44, `virtual_replay` for generated
callers and recorded levels, and `virtual_legacy` for pipe-connected PSK31,
FT8 and FT4. `virtual_psk_gui` checks the guest's waterfall labels.
`virtual_matrix_acoustic` and `virtual_matrix_acoustic_noise` exercise
both applications with the live Acoustic preset.

For a manual survey, run `build/dev/virtual-tests/practice/test_virtual_practice --sweep`
without a recording. For the recorded comparison, copy that executable
and `build/dev/virtual-tests/legacy/test_virtual_legacy` into a private
temporary directory alongside a copy of the operator's `datapump.dpvtr`.
Run `./test_virtual_practice --sweep-archive` and
`DATAPUMP_TEST_LEGACY_ARCHIVE=1 ./test_virtual_legacy` there. These assume
no coverage at 1.853500 MHz and recorded spectrum at 7.070, 7.074, 10.140
and 10.142 MHz. Check each guest result including the added-noise cases.
Remove the temporary copies after the comparison.

The native virtual GUI test sets a private ALSA configuration with only
a null output. It checks monitor switching without using a real speaker.
The test executables have separate directories to avoid opening an
operator's library beside the GUI. No physical radio is needed.

## Test selection without stale executables

Tests are excluded from the default application build. Build a group's
prerequisites before invoking CTest; CTest by itself does not rebuild. Use `./build.sh --help` for the current group list and group contracts maintained
by the build. Shared GUI changes require affected frontend checks.
Python-dependent tests are registered only when Python is available.

`contract`, `regular`, `fast`, `legacy`, `matrix`, `gui`, `frontends`, `web`,
`native`, `packaging`, `build` and `all` select the corresponding groups.
Group membership depends on the configured targets.

Direct CMake remains supported, including on Windows:

```sh
cmake --preset dev
cmake --build --preset dev --parallel 2
cmake --build build/dev --target datapump-tests-contract --parallel 2
ctest --test-dir build/dev --output-on-failure -L '^contract$' -j 2
```

Other aggregate targets are `datapump-apps`, `datapump-tests`, and
`datapump-tests-GROUP`. For a Visual Studio/multi-configuration generator, add
`--config Release` to builds and `-C Release` to CTest. CMake test presets select
tests but do not compile them. For individual work, build the corresponding
`test_NAME` target first.

## Testing stages

### Shared and Matrix checks

Robust Modem is retired. Run the shared contract checks and the affected
modem group after changing shared code. Matrix uses the native Helper Carrier,
FFT and Vulkan infrastructure, and has its own CUDA support. Its CPU and GPU
checks remain separate from the retired Robust receiver tests.

```sh
./build.sh test contract
./build.sh test matrix
```

For changes to GUI, audio or packaging, run the relevant frontend and
component checks described below. The [retirement record](robust-retirement.md)
maps surviving test coverage. Historical Robust results retain their original
source and device scope.

#### Virtual Matrix satellite checks

The Linux `virtual_matrix_gui` and `virtual_matrix_gui_noise` cases run a
native Matrix Satellite host and a separate guest on a dated RS-44 pass.
They need the FLAC runtime and use a null speaker. Each run creates a
temporary synthetic range archive beside the isolated test executable
and refuses to overwrite an existing archive. The normal case requires
exact guest text and bits. The high-noise case requires scoring without
message closure. Both require host playback through the modeled RF path.
For a focused run, build `test_virtual_matrix_gui` and run
`ctest --test-dir build/dev --output-on-failure -R '^virtual_matrix_gui'`.
To exercise the longer Auto calendar with both antennas left on Auto,
run `DATAPUMP_TEST_MATRIX_AUTO=1 ctest --test-dir build/dev -V -R '^virtual_matrix_gui$'`
separately. Allow several minutes. The test waits for the geometric pass
boundary, opens Info and checks the exact bits and the no-room decision.
See the [scope of the exchange](validation.md#virtual-matrix-satellite-exchange).

### Satellite Tunnel

Use `./build.sh test tunnel` for native payload, receiver, security, interrupted
stream, planning, simulated radio, observation and GUI tests. The group
includes recorded WWV replay, probe gating, narrow and wide Doppler
measurements and [offline endurance checks](satellite-tunnel.md#offline-maintenance-checks).
Run `build/dev/test_tunnel_offline` after that build for the
[ISS VHF and UHF](../_ref/satellite/Astra-6.3/iss-aging.md) and
[SONATE-2 tables](../_ref/satellite/Astra-6.3/sonate-aging.md). It reads
three frozen public TLE archives, runs the single-publication planner and
scores against a later publication. It needs no radio or network access.
On Linux, `virtual_satellite` checks the host's separate flight path and
`virtual_scene` tests ISS packet capture on each band, including missed
uplinks in aged windows.

On Linux, `virtual_tunnel` launches the same native test executable as
a separate pipe guest with an isolated catalog and a simulated radio.
It requires an ordinary guest decode on FM-D after an armed skip, plus
rejection of a keyed interruption and a replacement station.
It also checks the controller with no listener. A full local send releases
the draft. An incomplete send can be replaced by editing the message.
`virtual_tunnel_aged` first requires Virtual Auto to decline the first
rise after day nine or offer a later pass. Explicit Page then exercises
the same adverse orbit. It must yield some strong positions without
delivery. `virtual_tunnel_gui` runs two native applications with a null
speaker, isolated data and the original unedited Self fields. It uses
the Transmit, Skip and 2× controls on the 31 December reference pass.
The check takes several minutes and requires both the guest's displayed
message and the sender's cleared draft. To exercise normal speed, run
`DATAPUMP_TEST_GUI_TUNNEL_1X=1 ctest --test-dir build/dev -V -R '^virtual_tunnel_gui$'`.
The guest uses a paced software sink asking for 2,400 samples every 50 ms
and checks the monitor counters when the page reaches the inbox. The test
prints that guest's local metadata. Run timing checks separately from heavy
jobs when comparing performance. The separate
IF exercise uses `DATAPUMP_TEST_TUNNEL_IF=1 XDG_DATA_HOME="$PWD/build/dev/virtual-tests/tunnel/if-data" build/dev/virtual-tests/tunnel/test_virtual_tunnel`.
For the separate Wide IF echo case, run
`DATAPUMP_TEST_TUNNEL_ECHO=1 XDG_DATA_HOME="$PWD/build/dev/virtual-tests/tunnel/echo-data" build/dev/virtual-tests/tunnel/test_virtual_tunnel`.
The host keeps FM-D as its passive preset. It must play 64 Rapid fields,
capture raw IF after PTT and independently verify the simulated relay's
reply. The guest listens normally. Each recording must close without
missing rows and verify once in fresh GUI Auto replay. This test uses
the virtual clock and cannot qualify physical turnaround. Set
`DATAPUMP_TEST_TUNNEL_ECHO=1x` instead of `1` for normal virtual speed.

Add `DATAPUMP_TEST_TUNNEL_DATED=1` to the separate
`DATAPUMP_TEST_TUNNEL_IF=1` command to measure Auto at
the reference site on the pass around 31 December 2026 10:51:37 UTC.
This optional diagnostic requires a catalog covering that pass. It prints
both local metadata reports. Check the guest's explicit decode or
incomplete outcome and any process errors. A host exit alone cannot
establish delivery. See the [dated result](validation.md#virtual-pass-diagnostics).
These fixtures do not key hardware. The `tunnel_packet_carrier` checks
exercise displaced scheduled fields in both IF orientations, and
`tunnel_gui` compares the same pass under different receiver limits.

For SONATE-2, `build/dev/test_tunnel_sonate --survey` reports coverage by
elevation and complete-page feasibility. The [study](../_ref/satellite/Astra-6.3/sonate-vertical-coverage.md)
gives individual USB-D waveform replay commands and their distinct limits.

After building the Tunnel tests, `ctest --test-dir build/dev -R '^tunnel_regenerated$' --output-on-failure`
checks actual repeated-frame encoding, both NRZI polarities, IF acquisition,
candidate scoring and clean and noise-only page outcomes. For the
[regenerated Rapid comparison](validation.md#rapid-regeneration-and-sideband-concentration)
run these bounded native diagnostics separately. They use only local samples.

```sh
build/dev/test_tunnel_regenerated --screen
build/dev/test_tunnel_regenerated --pages
build/dev/test_tunnel_regenerated --edge
build/dev/test_tunnel_regenerated --inverse
build/dev/test_tunnel_regenerated --inverse-pages
build/dev/test_tunnel_regenerated --inverse-offsets
build/dev/test_tunnel_regenerated --inverse-templates
build/dev/test_tunnel_regenerated --inverse-edge
build/dev/test_tunnel_regenerated --comb
build/dev/test_tunnel_regenerated --comb-pages
build/dev/test_tunnel_regenerated --comb-edge
build/dev/test_tunnel_regenerated --comb-sides
build/dev/test_tunnel_regenerated --comb-wide
build/dev/test_tunnel_regenerated --comb-cost
build/dev/test_tunnel_regenerated --clock
build/dev/test_tunnel_regenerated --gui-retry
build/dev/test_tunnel_regenerated --sensitivity
build/dev/test_tunnel_regenerated --energy-reference
build/dev/test_tunnel_regenerated --filtered-reference
build/dev/test_tunnel_regenerated --energy-pages
```

`--screen` ranks 7,744 transition maps on four lane contrasts, then measures
seven maps on fresh complete frames. `--pages` compares the same seven on
18 scheduled replies at six signal levels. `--edge` extends the 29 dB-Hz
case to 26 replies for five maps and three noise draws. A printed map
gives characters for sign transitions 00, 01, 10, 11. The three correct
counts cover character, half-lane and whole-lane rankings on admitted
replies. Only `verified` counts an actual page. These diagnostics leave
the GUI and its transmitter configuration untouched.

For [whole-word synthesis](validation.md#inverse-synthesis-of-printable-fsk-words),
`--inverse` bounds single-line power, screens seven grids with two objectives
and exercises all byte joins on the 1,700 Hz grid. `--inverse-pages` uses
blind acquisition with the original Rapid matcher and two experimental
16-tone alphabets. The latter report upper, lower and summed line powers.
`--inverse-offsets` repeats the two tone receivers with five residual
carrier hypotheses shared across both nibbles and both sidebands.
`--inverse-templates` scores the same new words using whole-symbol, split-symbol
and coherent byte templates. `--inverse-edge` compares the 1,700 Hz word
design with the standard map on three longer weak passes. The three
`banks` digits report separate verification results in each scorer's order.
`--clock` compares the isolated standard matcher with the integrated Rapid
receiver on weak IF and includes a noise-only pass. The printed pilot
counts identify the selected geometry for the single detailed search.
Earlier verification or missing pilot support can leave all three at zero.

For [Rapid sensitivity and payload energy](validation.md#rapid-wide-if-sensitivity-and-payload-energy),
the historical command name `--gui-retry` checks the isolated long
reference, then records the unified receiver's 28 dB-Hz draw 9833 and
reopens the weak IF in the GUI's Auto replay path. The ordinary test
includes this case.
`--sensitivity` exercises complete Rapid reception at 26 and 27 dB-Hz,
two protected messages and a noise-only control. `--energy-reference`
compares four payloads with known timing in white complex noise.
`--filtered-reference` passes Rapid through the native RF and IF filters
and compares zero carrier error with ±2 Hz. The known-parameter references
are confined to these synchronized byte tests. `--energy-pages` compares
the extended waveform trial on three payloads from scheduled, noisy
replies with blind acquisition. It prints total serialized frame bits,
including flags, FCS and stuffing, and tests displaced rankings separately.

For the [coherent line comparison](validation.md#coherent-groups-of-fsk-lines),
`--comb` measures RF energy, distinct bins and clean byte joins on the
1,700 Hz word grid and a second alphabet made of repeated character pairs.
`--comb-pages` and `--comb-edge` use the same RF draws as the corresponding
inverse tests. The three counts and verification digits on `comb` and
`shared` rows represent 4, 12 and 32 frequency pairs. `--comb-sides`
holds the 32 pairs fixed and scores the upper side, lower side and coherent
sum in that order. It also tests a second protected message. `--comb-wide`
tests 48, 64 and 96 pairs on earlier misses and fresh draws.
`--comb-cost` reports setup and median isolated scores in milliseconds
for an aligned four-lane field. Run it without competing heavy jobs.
The line and time-domain references each calculate three rankings.
Single-budget runs calculate just the requested ranking. None of these
commands operates a radio or selects a new format in the GUI.

The [SONATE-2 field fixture](../_ref/satellites/SONATE-2/README.md#replay-from-the-repository)
replays the IC-7100 FM-D audio and verifies the two-pass continuation.
To rerun only this check after building the group, use
`ctest --test-dir build/dev -R '^tunnel_sonate_recording$' --output-on-failure`.
The `tunnel_sonate_live`, `tunnel_sonate_page` and `tunnel_sonate_schedule`
tests cover the integrated sample receiver, the five fixed page sizes and
bounded UTC pass planning. `tunnel_short_page` keeps the historical sensitivity
and USB projection measurements on adapters to the production detector. To run
the relevant SONATE-2 native checks together, use
`ctest --test-dir build/dev --output-on-failure -R '^tunnel_(sonate_live|sonate_page|sonate_schedule|sonate_recording|short_page|gui|pass_replay|radio)$'`.

To guard the [successful 23:43 UTC SONATE-2 pass](../_ref/satellites/SONATE-2/20270101-2343/README.md#replay-the-local-if),
run `ctest --test-dir build/dev -V -R '^tunnel_sonate_echo_replay$'`.
This case is also in the Tunnel and GUI groups. It copies only the
station IF and index into a temporary directory and exercises the shared
GUI's **Replay pass** action without a radio. It requires 67 gaps, IF
carrier tracking, one Rapid verification and the original read-only
unsigned row with its timestamp. The observed 114 strong candidates are
diagnostic. They cannot substitute for a verified message. This is a
different input from the 11:05 web recordings with modeled station gaps.

Run `ctest --test-dir build/dev -V -R '^tunnel_sonate_archive_tx$'` to
check both Round Rock transmit plans. The evening case checks the 96 UTC
slots and their byte positions against the station timeline at both the
archived 6 dB and current default 3 dB margins. Both offline cases also
check generated AX.25 audio, transmit tuning and gateway information
fields. The evening comparison uses 23 reports and the earlier one 13.
Only the transmit comparison needs a recovered record to reproduce
the original nonce.

The page test covers noisy USB-D at the Balanced and Rapid planning
references and generated Rapid FM audio with the 25 unevenly spaced
reply opportunities from 31 December. The pass replay test feeds recorded
PCM to the GUI receiver with 14 and 13 complete Rapid replies. No decision
log or radio is required. Run `DATAPUMP_TEST_SONATE_NOISY=1 build/dev/test_tunnel_sonate_page`
directly for the longer reference, lower-signal and half-reply comparisons.
The page, schedule and field-recording tests also cover the explicit paired
profiles and absolute active/quiet calendar. The normal `tunnel` group builds
these tests and `datapump-gui`; after a source change, rebuild the group before
running its CTest selection. The default `virtual_tunnel_gui` test exercises
the two-process Auto offer and independent listener on the dated pass.
Two additional Linux runs exercise explicitly selected Balanced.
The first uses the shared controller, records both ends of the virtual FM-D
exchange, reopens the guest recording in a fresh Auto receiver and checks
that a locally played page can remain pending for fresh approval.
The second selects Balanced through the full application on the
dated pass, starting with the default IF receiver.

```sh
DATAPUMP_TEST_TUNNEL_PAIRED=1 XDG_DATA_HOME="$PWD/build/dev/virtual-tests/tunnel/paired-data" \
  build/dev/virtual-tests/tunnel/test_virtual_tunnel
DATAPUMP_TEST_GUI_TUNNEL=1 DATAPUMP_TEST_TUNNEL_PAIRED=1 \
  XDG_DATA_HOME="$PWD/build/dev/virtual-tests/gui/paired-data" \
  build/dev/virtual-tests/gui/test_virtual_gui
```

The `tunnel_pass_replay` test reopens native recordings through the shared
reader, including tracked USB, both IF orientations, acquisition timestamp
jitter, gaps, malformed input and cancellation. The `tunnel_gui` test also
uses the Simulation file chooser and verifies read-only delivery of a page
from a generated 48 kHz FM recording. The normal GUI entry point is
[Replay pass…](satellite-tunnel.md#replay-a-recorded-sonate-2-pass).

The `tunnel_sonate_if_recording` test writes temporary `capture.f32le` and
`capture.tsv` pairs from the committed 1 January web-radio captures, then
replays them through the GUI's normal `replay_pass` entry point and native
scheduled receiver. The default run checks both stations and repeats
Alamogordo with its carrier band suppressed and separately with +14 dB
added noise (seeds 7112 and 7501) and +15 dB (7501). These trials supply
all 384 seconds. The additional `echo-geometry` case keeps only 213.12 s
from that same timeline, with gaps for the modeled transmitting station.
The separate `echo-service` timing check feeds the same intervals to the
Rapid receiver in up to 20 ms blocks, clean and with +15 dB added noise
(seed 7501). It fails on a missed preparation deadline. Run it separately
from heavy jobs. It measures native DSP without the radio, USB or GUI.
The input has no stored decisions, page bytes or externally
demodulated waveform. No radio or transmit path is involved. After building
the `tunnel` group, use these commands to run individual cases.

```sh
build/dev/test_tunnel_sonate_if_recording nm
build/dev/test_tunnel_sonate_if_recording echo-geometry
build/dev/test_tunnel_sonate_if_recording echo-service
build/dev/test_tunnel_sonate_if_recording fw
build/dev/test_tunnel_sonate_if_recording nm-cut
build/dev/test_tunnel_sonate_if_recording nm9
build/dev/test_tunnel_sonate_if_recording nm14
build/dev/test_tunnel_sonate_if_recording nm14 7501
build/dev/test_tunnel_sonate_if_recording nm15
build/dev/test_tunnel_sonate_if_recording nm-late
build/dev/test_tunnel_sonate_if_recording split
build/dev/test_tunnel_sonate_if_recording cost
build/dev/test_tunnel_sonate_if_recording cost-weak
build/dev/test_tunnel_sonate_if_recording boundaries
```

`nm9` adds one deterministic Gaussian perturbation at +9 dB relative
to whole-recording mean square. `nm14` uses +14 dB and accepts an
optional seed after the mode. `nm15` uses +15 dB and defaults to 7501.
Each positive GUI case requires exactly one correct delivery.
These are replay conditions only.
`nm-late` shifts the capture time by 1.10 seconds as a negative control and
expects no page.
The default test also runs the three isolated waveform comparisons on Alamogordo
and checks continuation separately for each. The `split` check replays two disjoint
18-key stretches with 12 active fields each and checks expiry and clock
rewind using the same timed samples. Each stretch alone has fewer than
the required 54 positions.

Run `boundaries` separately on an otherwise idle host. It measures real
native Auto processing in a model of 1× input arrivals over consecutive
96-key segments and a nine-key tail. Check peak and final queue duration,
pressure, explicit finish, and the verified count together. The test
cannot measure driver buffering, virtual scene pacing or GUI redraws.

Use `cost` and `cost-weak` separately on an otherwise idle machine.
They time main-window IF projection, carrier-only Rapid, each native
profile, and Auto on zero-based Alamogordo keys 30–41, including the
receivers' segment-end work. Each key supplies the three seconds starting
one second after the key in 960-sample blocks. Auto must match the
individual profiles' final strong counts. The weak variant adds +14 dB
noise, seed 7112. Input preparation is outside the timers. Process CPU
time includes workers. These bounded diagnostics do not time the GUI or
determine sustained capacity.


For a paired diagnostic, supply `compare SITE ADDED_DB SEED`. Each run
uses separate native Rapid receivers for carrier, sideband power and
coherently combined acquisition. `-inf` disables added noise. `cut` applies the
same test-only notch as `nm-cut` before adding noise. `late` shifts
that notched waveform 1.10 seconds relative to both calendars. `noise`
replaces the signal entirely. The last two cases reject any delivery.
`half` and `quarter` restore 50% and 25% of the removed band's
**amplitude**. `intermittent` restores that band on alternating 80 ms
intervals with 10 ms raised-cosine transitions. `whole` applies this
envelope to the entire recording, including its noise. It models a
recording dropout and requires `-inf`. Positive diagnostics check every
delivered message while allowing acquisition failures. Only after all
receivers finish does the test open the archived position table to count
wrong choices. The fit columns describe the sideband and coherent trials.

```sh
t=build/dev/test_tunnel_sonate_if_recording
"$t" compare nm -inf 7201
"$t" compare fw -inf 7201
"$t" compare cut -inf 7101
"$t" compare cut 0 7201
"$t" compare half 0 7201
"$t" compare quarter -inf 7201
"$t" compare quarter 0 7201
"$t" compare intermittent -inf 7201
"$t" compare whole -inf 7201
"$t" compare nm 9 7101
"$t" compare nm 12 7111
"$t" compare nm 13 7112
"$t" compare nm 14 7112
"$t" compare nm 13 7302
"$t" compare nm 14 7302
"$t" compare nm 14 7301
"$t" compare nm 14 7501
"$t" compare late -inf 7201
"$t" compare noise 0 7201
```

Use `match` in place of `compare` to isolate the three direct waveform
orderings. This mode keeps the normal carrier acquisition and clock fit
but withholds earlier page attempts. It exercises each ordering even
when another verifies. It also scores the displaced audio at the same
fitted time plus 1.32 s using the same center, tone and template grids,
without requiring a pilot on the displaced recording. Any verified
off-time prefix fails the check. The extra control comparisons are
diagnostic work and are included in the reported finish time.

Use `extended` in place of `match` for the 481-sample pilot reference
and fine RF grid. Use `adaptive` to isolate the tapered pilot reference,
pilot coherence weighting and five Bell offsets. Use `integrated` for
the normal Rapid receiver with automatic clock selection. Only one set
of detailed waveform rankings can run in a segment.
For example, `"$t" integrated nm 15 7501` reports the acquisition counts
and actual delivery on a difficult noise draw. This exercises one Rapid
receiver. The GUI Auto replay above runs all enabled profiles.

```sh
t=build/dev/test_tunnel_sonate_if_recording
for mode in adaptive integrated; do
    for seed in 7112 7501 8087 7301 7302 8039 9157; do
        "$t" "$mode" nm 15 "$seed"
    done
    "$t" "$mode" noise 0 7201
    "$t" "$mode" late -inf 7201
done
for seed in 7112 7501 8087; do "$t" integrated nm 14.5 "$seed"; done
for seed in 7112 7501; do "$t" integrated nm 16 "$seed"; done
```

```sh
for trial in 'nm -inf 7201' 'fw -inf 7201' 'nm 13 7112' 'nm 14 7112' \
             'nm 13 7301' 'nm 14 7301' 'nm 13 7302' 'nm 14 7302' \
             'nm 14 7501' 'cut -inf 7101' 'intermittent -inf 7201' \
             'noise 0 7201' 'late -inf 7201'
do
    "$t" match $trial || exit 1
done
```

For real-time validation use the [recording monitor build and preparation](../_ref/satellites/SONATE-2/20270101-1105/replay/README.md#reproduce-the-inputs).
To exercise the application controls and inbox on the prepared IF, run
`build/dev/test_tunnel_gui --sonate-if "$scratch/prepass-IF/capture.tsv"`.
It checks the file chooser, cancellation, delivery, restricted read-only
row, draft preservation and clearing through the native GUI controller.
For an isolated queue measurement, stop other intensive checks and run
`timeout 415 "$scratch/monitor" pre-if "$scratch/prepass-IF/capture.f32le" --expect 1798801510 0 6162337069`.
It checks full sample consumption, a single matching unsigned delivery and
queue occupancy below four seconds. See [measured outcomes](validation.md#scheduled-sonate-2-if-reception-1-january-2027)
and the [receiver guide](satellite-tunnel.md#replay-a-recorded-sonate-2-pass).

For the harder queue check, include another eight seconds from the
same recording. Manual monitoring then crosses the 96-key boundary
while samples continue to arrive. This exercises the buffered search
without treating shutdown as reception. The preparation uses the same
noise generator, +14 dB and seed 7112, and applies a uniform gain of
1/16 to simulate an unclipped audio input. The current receiver should
deliver the original unsigned message once at rollover.
The pre-change tapered-reference build required `--expect-none` for
this same input.

```sh
nm=_ref/satellites/SONATE-2/20270101-1105/web/nm/SONATEdeck-rtl2-01.adpcm
"$scratch/monitor" prepare weak-if "$nm" "$scratch/weak"
timeout 420 "$scratch/monitor" weak-if "$scratch/weak/capture.f32le" --expect 1798801510 0 6162337069
```

The `tunnel_sonate_recording` test uses 29 December station PCM and
31 December 10:48 UTC station decisions and web replay logs. That morning
pass has no local PCM. Use the [morning archive replay](../_ref/satellites/SONATE-2/20261231-1048/README.md#offline-replay)
to process its four original web streams again. The same test also runs the
[23:26 UTC GUI replay](../_ref/satellites/SONATE-2/20261231-2326/README.md#open-a-recorded-pass)
with the original IC-7100 audio and index. Expect 50 strong Balanced
positions, 63 gaps and zero verified pages at the recorded revision.
[Check the archived streams](../_ref/satellites/SONATE-2/20261231-2326/README.md#verify-and-reassemble)
before comparing the evening web recordings. A single pass cannot qualify
all profiles on real RF. Live recording captures are created under the normal
application data directory in `tunnel-passes/`; treat raw audio and event logs
as potentially sensitive and remove them after their current analysis purpose
ends. Check the GUI's final recording status for missing blocks/events or write
errors before relying on any capture. No result is asserted here for commands
that have not yet been run against the current source.
The optional measurement
`build/dev/test_tunnel_sonate_recording _ref/satellites/SONATE-2/20261229-2255 9 731`
adds noise for a 9 dB expected rise in total window power with seed 731.
The measurement reports failures without requiring a delivery. It is a
post-FM recording perturbation, not calibrated RF C/N₀ or a receiver
qualification at a claimed satellite link margin.

Use `build/dev/test_tunnel_short_page --scheduled96-capture 15.8 4067 regular`
for a synthetic post-FM UTC replay. It prints the positions, the first
verified opportunity with 25 prior positions and a separate common fit.
Use `15 3403 patchy` for the sparse mask and `-17 3403 regular` for the
negative control. The distinct
`build/dev/test_tunnel_sonate_live --rf 24 1453 15` runs the full simulated
USB-D session with 15% blocked at each end and no prior positions. Inspect
the reported delivery for these measurement modes. The seed controls the
channel and the page is freshly sealed. See the
[results and assumptions](validation.md#scheduled-sonate-2-pages-30-december-2026-utc).

The Matrix group also covers the shared catalog, GP precision, mixed-frequency
fitting, and exchange of checked trajectories between modems. To run just
those checks after building their test targets, use
`ctest --test-dir build/dev -R '^satellite_(catalog|gp|multiband|exchange|observed|storage)$' --output-on-failure`.
See the
[Satellite Tunnel guide](satellite-tunnel.md#simulation-and-evidence) for the
additional developer grid and equal-airtime comparison.

#### Reproduce the Doppler-tracked Wide IF pass

Use a Linux development build with the native GUI and the
[Tunnel test binaries](#satellite-tunnel). From the repository root,
check the [station and web archive](../_ref/satellites/SONATE-2/20270101-1105/README.md)
before preparing fresh capture directories. These commands exercise
the source changes recorded in `928dc146c852`.
`tracked` restores each web radio's predicted dial motion and models a
separate receive dial at the predicted Rapid reply midpoint. The radio
filter runs before the archived Round Rock PTT gaps are applied. The
arguments after the site are additional frequency error in Hz, noise
power in dB relative to the original recording (`-inf` for none) and seed.
The optional last argument exports a new GUI capture pair.
`tracked-negative` requires zero deliveries on an out-of-band control. The
[tracked results](validation.md#doppler-tracked-wide-if-on-the-round-rock-pass)
separate this model from the original station recording.

```sh
archive=_ref/satellites/SONATE-2/20270101-1105
(cd "$archive" && sha256sum --quiet -c SHA256SUMS) || exit 1
t=build/dev/test_tunnel_sonate_if_recording
build/dev/test_tunnel_sonate_archive_tx
mkdir -p local-evidence
scratch=$(mktemp -d "$PWD/local-evidence/sonate-tracked-XXXXXX")
"$t" tracked nm 4000 9 8473 "$scratch/plus"
"$t" tracked nm -4000 9 8473 "$scratch/minus"
"$t" tracked-negative nm 9500 9 8473
"$t" tracked nm 4422 -inf 8473
"$t" tracked nm -6578 -inf 8473
"$t" tracked nm 0 -inf 8473
"$t" tracked fw 0 -inf 8473
build/dev/test_tunnel_gui --sonate-station-if "$scratch/plus/capture.tsv"
"$t" tracked-service
HOME="$scratch" XDG_DATA_HOME="$scratch" DATAPUMP_TEST_TUNNEL_ECHO=1 \
  build/dev/virtual-tests/tunnel/test_virtual_tunnel
DATAPUMP_TEST_GUI_TUNNEL=1 DATAPUMP_TEST_GUI_TUNNEL_DECK=1 \
  build/dev/virtual-tests/gui/test_virtual_gui
```

In `datapump-gui`, select **Satellite Tunnel → Source → Simulation**.
Use Channel 0, AMATEUR zeros and Auto. Open `plus/capture.tsv` via
**Replay pass**, clear the test inbox, then open `minus/capture.tsv`.
Both should show 63 gaps and one verified Rapid `ab3pi` at 11:05:10
UTC. See the [desktop screenshots](../_ref/satellites/SONATE-2/20270101-1105/replay/README.md#later-desktop-replays-of-wide-if)
for the source-specific counts. The separate TX preview describes
the current draft. The negative control must deliver no page on any
profile. A nonzero candidate count on its own is not a delivery.

`tracked-service` times Rapid DSP against a 1× input timeline using
nominal listening intervals. It does not include the GUI or radio I/O.
The virtual echo test selects 60× and checks both stations' recordings.
The deck test selects Rapid explicitly and uses 2× after the skip.
For the physical Auto schedule comparison use the archive test at the
start of the recipe. None of these tests requires a connected radio.
Discard the generated capture pairs and temporary station data after
checking the results. Keep the original archive intact.

#### Reproduce the fixed Wide IF pass

After building the Tunnel tests, run the independent Auto planner and
waveform comparison, one Auto replay and both GUI checks. Use an unused
directory for the exported capture. The desktop check opens the same
`capture.tsv` under **Satellite Tunnel → Source → Simulation → Replay pass**,
with Channel 0, AMATEUR zeros and Auto. The virtual test creates two native
application instances, uses a private data directory and the null speaker,
and needs both the guest delivery and host completion messages. The archived
physical Auto proposal and the explicitly selected virtual Rapid run
exercise different planners.

```sh
t=build/dev/test_tunnel_sonate_if_recording
build/dev/test_tunnel_sonate_archive_tx
mkdir -p local-evidence
scratch=$(mktemp -d "$PWD/local-evidence/sonate-replay-XXXXXX")
"$t" fixed nm raw full 0 -inf 7501 "$scratch/alamogordo"
"$t" fixed fw raw full 0 -inf 7501 "$scratch/fort-worth"
"$t" fixed nm shift station 4422 9 8473 "$scratch/edge"
"$t" fixed nm orbit station 5500 -inf 8473 "$scratch/moving"
build/dev/test_tunnel_gui --sonate-if "$scratch/alamogordo/capture.tsv"
build/dev/test_tunnel_gui --sonate-station-if "$scratch/edge/capture.tsv"
DATAPUMP_TEST_GUI_TUNNEL=1 DATAPUMP_TEST_GUI_TUNNEL_DECK=1 \
  build/dev/virtual-tests/gui/test_virtual_gui
```

For the [recorded comparison](validation.md#fixed-wide-if-on-the-round-rock-pass),
`nm` means Alamogordo and `fw` means Fort Worth. `orbit` restores predicted
Doppler and adds the specified Hz. `shift` adds only that offset. Both
apply a modeled IF filter. `raw` requires zero shift and preserves the
original tuning. `station` applies the recorded Round Rock gaps while
`full` keeps the entire 384 s. Noise is in dB relative to the original
recording power. Omit the final directory for automatic cleanup. A missing
page fails a positive replay, including the known Fort Worth misses at
+6 and +9 dB. No external recorder or device is needed.

```sh
for hz in 0 -3000 3000 -5500 5500; do
  "$t" fixed nm orbit station "$hz" -inf 8473 || exit 1
done
for hz in 4422 -6578; do
  "$t" fixed nm shift station "$hz" -inf 7501 || exit 1
  "$t" fixed nm shift station "$hz" 9 8473 || exit 1
done
"$t" fixed nm orbit station 0 9 8473
"$t" fixed fw orbit station 0 -inf 7501
"$t" fixed fw orbit station 0 3 8473
"$t" integrated noise 0 8473
"$t" nm-late
"$t" fixed-service
```

Run `fixed-service` without other heavy jobs. It checks native Rapid
delivery and preparation deadlines on nominal half-duplex windows, first
with restored motion and +5500 Hz, then with a static +4422 Hz translation
and +9 dB noise. Neither case times the hardware. CTest
`tunnel_sonate_fixed_if` covers restored motion plus 5500 Hz using
the station windows. Remove exported capture pairs and temporary logs
after comparing the GUI and receiver. The original recordings, orbits,
journal and timing maps stay in the [pass archive](../_ref/satellites/SONATE-2/20270101-1105/README.md).

### Fast modem

Normal Fast tests assure functionality across supported configurations, using
explicit fixtures where needed. Maintained checks are sourced from `tests/` and
run through the normal group:

```sh
./build.sh test fast
```

Scientific calculations, receiver appraisals, and compatibility sweeps are kept
in `_appraisal/algorithms-fastModem/`. They are configured separately against
the canonical native libraries, so the normal application and test configuration
does not require either research directory. Use the appraisal entry point to
configure its dedicated build tree or build a selected target:

```sh
./_appraisal/algorithms-fastModem/build.sh configure
./_appraisal/algorithms-fastModem/build.sh build test_fast_resampler_certificate
```

Set `FAST_APPRAISAL_BUILD_DIR` to select another dedicated output directory.
The `fast_quiet_joint_rank` and `fast_weak_direction_body` calculators need
CMake 3.22 or newer and LAPACK with 32-bit integer arguments. The other
appraisal targets have no LAPACK dependency.
The FSK compatibility matrix is a research appraisal, not a routine CTest case.
Build and run it only after an explicit request. Former appraisal CTest checks
can be selected after building their target, for example with
`ctest --test-dir build/fast-appraisal -R '^fast_fsk_timing_interval$'`.
The former `test_fast_fsk_compatibility` matrix and related probes describe the
seven-mode, 6.25-symbol/s catalog. To reproduce that historical matrix, use its
original catalogue revision, `b64fb966`. Its mode results do not qualify the
current two-mode, 31.25-symbol/s catalog. Use current native contract tests for
current-mode checks; do not interpret a historical matrix failure against the
reduced catalog as a current-waveform failure.
Performance testing for Doppler/delay spread, selective AM, modulation versus
spread, or high-fidelity channel qualification also requires an explicit user
request.

### CI package downloads

Container jobs use [`tools/ci-apt.sh`](../tools/ci-apt.sh) for their Debian/Ubuntu
prerequisites. Containers have their own APT sources; the hosted runner's mirror
configuration does not carry into them. The helper prefers Azure for recognized
Ubuntu archive/security sources on supported architectures and retains alternate
official mirrors. Debian uses its own archive and security mirrors. Ubuntu ports
sources remain separate, including containers that still use ports for newer ARM
releases; those sources receive the bounded acquisition and index-refresh retries.
The helper never substitutes a different distribution, suite or architecture.
Source signing keys, components, requested versions and package verification
remain unchanged.

APT file downloads have explicit retry and timeout limits. A failed fetch can
also trigger a bounded fresh index update and installation attempt, so a package
404 does not keep requesting an obsolete version indefinitely. Index updates
fail on partial errors; authentication, dependency and package-configuration
errors are not converted into successful or skipped installations. Exhausted
retries fail the job and retain the diagnostic output.

For containers without Git, a separate checkout first obtains the current
workflow's helper using the checkout action's archive fallback. The helper is
copied to the runner's temporary directory before installing prerequisites.
The ordinary Git checkout then runs, preserving source revision provenance.
Certification still checks out the published application's exact source and
tests its original binary hashes. Preparing host tools does not certify or
repair an older published binary.

The offline regression `python3 tests/test_ci_apt.py` exercises mirror selection,
fetch recovery and fatal errors without changing the machine's package sources.
It is also included in `./build.sh test build` and automatic helper checks.

## Test selection and candidate validation

Tests are excluded from the default application build. Build a group's
prerequisites before invoking CTest; CTest by itself does not rebuild. Use
`./build.sh --help` for the current group list and `./build.sh test GROUP` to
build and run the selected scope. For individual work, build the matching test
target first. Shared GUI changes need affected frontend checks; Python-dependent
tests are registered only when Python is available.

Start with the smallest deterministic check that covers the changed behavior.
After the change is complete, run applicable groups for shared codecs, security,
audio, GUI, Fast, Legacy, packaging, and frontends. Reuse results only when
source, configuration, and relevant inputs match. Keep failed, skipped, and
incomplete coverage visible; a focused pass does not qualify unrelated behavior
or a release.

### Retired Robust computational checks

The former `triad` group, native receiver probe and abbreviated Robust
workflows have been retired. Their recorded results and methods remain in
[the historical regression guide](triad-performance.md) and
[the historical capacity contract](robust-manual-capacity.md).
The current build uses `contract`, `matrix`, `fast` and `legacy`
for their respective scopes. Build the affected targets before running CTest.

### CI, sanitizers, and release validation

Automatic CI is fast feedback for its selected source scope and does not by
itself certify a release. The native Linux and Windows manual matrices
include the `matrix` group and its `datapump-tests-matrix` build target.

The [Matrix Vulkan workflow](../.github/workflows/matrix-vulkan.yml) builds
and checks the workspace plan on a hosted Linux runner. Dispatch with
`run_gpu` to also run the physical device tests on a provisioned self-hosted
Linux x64 runner labeled `matrix-vulkan`. This requires a working Vulkan GPU,
driver and development tools. For the same local device checks, configure with
`-DDATAPUMP_TRIAD_VULKAN=ON -DDATAPUMP_TRIAD_VULKAN_REQUIRE_DEVICE=ON`,
build `test_matrix_vulkan_core`, `test_matrix_vulkan_coherent` and
`test_matrix_simulation_vulkan`, then run CTest with
`-L '^matrix_gpu$' --no-tests=error`. Device-free planning and CPU fallback
checks do not qualify hardware execution.

Use the current workflows in `.github/workflows/` for
platform, SDK, package, and published-archive checks. Use
`./build.sh sanitize GROUP` for the selected instrumented tests. Report the exact
scope and any declared exclusions; sanitizers cover only executed instrumented
paths. Follow [release validation](releases.md#diagnose-a-branch-before-full-validation)
when release assurance is in scope. Publication, certification, and promotion
remain separate operations.

Documentation-only edits need proportionate link and consistency checks, not
modem benchmarks. Keep maintained outcomes concise in
[validation.md](validation.md). Keep research only when a concise finding informs
current work or a specific raw record is required to interpret it; record its
provenance, limitations and cleanup reason. Do not accumulate historical runs.

### Matrix coded FSK passband checks

The regular `matrix_interference_passband` case checks loss of either
flank, an interior notch and a signal-only notch at matched remaining
energy. It includes noise-only and wrong-key inputs. For the paired
[sensitivity study](../_ref/interleaving-matrixModem/20270102-receiver-passband/README.md)
and the strong interference controls, run

```bash
cmake --build build/dev --target test_matrix_interference
ctest --test-dir build/dev -R '^matrix_interference_passband$' --output-on-failure
build/dev/test_matrix_interference --passband-study
build/dev/test_matrix_interference --passband-offsets
build/dev/test_matrix_interference --composite
```

The offsets check moves DATA within each configured search radius
before filtering. The study prints individual results, including the very wide
single-window misses. Check the completed counts and local miss/hit
brackets. A zero exit code alone does not imply universal recovery.

### Matrix HF recording checks

With `BUILD_TESTING=ON`, CMake offers a separate offline replay target
when it can locate libsndfile and double-precision FFTW3. Only this
test links those libraries. The test selects the tracked [28 December](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261228/replay.md)
or [29 December](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/replay.md)
fixtures by mode. To use a separate copy, supply `--archive PATH` before the mode.

```sh
cmake --build build/dev --target test_matrix_hf_recordings test_matrix_interference
build/dev/test_matrix_hf_recordings --all
build/dev/test_matrix_hf_recordings --early
build/dev/test_matrix_hf_recordings --sections
build/dev/test_matrix_hf_recordings --sections-all
build/dev/test_matrix_interference --section-sensitivity
build/dev/test_matrix_interference --long-continuous
build/dev/test_matrix_interference --long-continuous-hours
```

Use `--air` for the 25 captured calls, `--if` for strong through weak
injections into two recorded backgrounds, or `--margin` for the short
Maryland call and its noise and traffic mixtures. `--all` includes
negative controls and measurements beyond the required reception range.
The last line separates deliveries from failed checks. The long synthetic
tests exercise a blocked opening and a change of interference source.
The hours case synthesizes 13,223 seconds of input and can take several
minutes to generate. These tests do not open audio devices or transmit.

The [coherent section comparison](validation.md#coherent-sections-on-30-m)
uses the same generated samples and interference filters in both runs.
`--section-sensitivity` also checks stable longer integration, a guarded
five-word UTC page, a single UTC word at the grid boundary and noise-only
controls. The ordinary interference test covers section limits, reversals,
missing input, reset, chunking, long rolling sums and the exact-start
[scheduled phase retry](validation.md#scheduled-hf-receiver-checks).

For 29 December, `--early` checks 20 recordings with the original
full-tone detector at zero carrier correction. `--sections` pairs
short and sectioned integration on three Virginia recordings.
`--sections-all` includes them and the twelve other complete recordings
in the final series. These modes run separately from the 28 December
`--all`. See the [field procedure](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/replay.md)
for checksums, expected outcomes, original big-endian archive support
and why the RF dial and the keyed audio address must remain separate.

### Matrix Modem accelerators

Matrix uses the native Vulkan/VkFFT build dependencies below. The independent
`DATAPUMP_MATRIX_CUDA` CMake setting defaults to `AUTO`, which enables Matrix
fine-search matrix operations when CUDA Toolkit 12 or newer is available. Use
`ON` to require the toolkit at configuration or `OFF` to omit CUDA. With a CUDA
C++20 compiler, the Matrix target also builds its native coherent epilogue.
When cuFFT is installed, that build also includes full-grid cuFFT and two
matrix DFT projection routes. `--projection matrix-dft` uses an FP32 prefix
and compensated FP16/FP32 products. `--projection bounded-dft` uses an FP64
prefix and INT8/INT32 Tensor Core leaves. The routes use selected-bin
readback and a cuFFT fallback for ill-conditioned rows. Bounded DFT can
certify negative observations. The receiver reruns other observations with
reference projections and scores. Toolkit-only builds without a CUDA compiler retain cuBLAS
fine search with host reduction. Set
`CMAKE_CUDA_ARCHITECTURES` for the desired device when building CUDA kernels.
No LibTorch is required for Matrix. The running application needs a compatible
driver for the CUDA or Vulkan route it uses. Check actual routing with the
[native Matrix simulator](matrix-modem.md#evidence-and-limits). These available
routes are not throughput qualification; see the historic scope and current
gates in [Matrix evidence and limits](matrix-modem.md#evidence-and-limits).

For an actual-device comparison, build and run the explicit test target from
a CUDA-enabled native build with `BUILD_TESTING=ON`.

```sh
cmake --build build/dev --target test_matrix_cuda_projection
./build/dev/test_matrix_cuda_projection
```

The test requires Tensor Core CUDA hardware and checks selected-bin output
directly as well as the receiver through quiet-slot completion and blocker
fallback. The normal Matrix test group also runs on hosts without CUDA.

On a Vulkan build with a physical GPU, the explicit coarse scorer check
compares hop-local phase, the final partial exposure, tie order and a flat
fixture against the CPU scorer.

```sh
cmake --build build/dev --target test_matrix_vulkan_coherent
./build/dev/test_matrix_vulkan_coherent
./build/dev/test_matrix_vulkan_coherent --mfsk
```

The MFSK check compares short-look FFTs and complete receiver decisions
with the native CPU on the same IQ. It covers Helper off and 40 W, with
and without Fake FCC hopping, and requires actual GPU projection work.

To test coded MFSK word scoring separately from projection, then check
the long HF path with split audio callbacks on a physical Vulkan device,
run the following commands.

```sh
cmake --build build/dev --target test_matrix_interleave test_matrix_simulation
./build/dev/test_matrix_interleave --check-gpu
./build/dev/test_matrix_simulation --rolling-live-gpu
```

The Matrix group includes `test_matrix_observer`. It compares public
frequency projections on rendered keyed DATA with a test-only common
phase control, measures false alarms and detections in Gaussian noise,
and checks the first-tone envelope and delayed-path calculation.
Use `test_matrix_wire_vectors` for preset and dwell choices and
`test_gui_matrix --link-presets` for the corresponding Console displays.

For the bounded CPU interruption sweep, run
`./build/dev/test_matrix_interleave --fade-sweep`. This checks DATA and
physical closure with known opening time. The default interleaver test
separately checks blind acquisition, restart and placement bounds.

The Matrix group includes `test_matrix_interleave --late-page` for
blind UTC starts inside a five-word train, immediate reacquisition and
the Auto planner sweep. The separate native checks below cover paired
energy levels, six guarded satellite frequency windows with UTC error,
the 202 dB and extended 203 dB HF links, three consecutive groups on the
202 dB path and actual GPU scoring. Run timing checks on an idle host.

```sh
./build/dev/test_matrix_interleave --late-margin
./build/dev/test_matrix_interleave --late-pass
./build/dev/test_matrix_interleave --late-link
./build/dev/test_matrix_interleave --late-deep
./build/dev/test_matrix_interleave --late-train
./build/dev/test_matrix_interleave --late-gpu
```

For Matrix Satellite, run the following checks separately from other
receiver timing experiments.

```sh
cmake --build build/dev --target test_matrix_interleave test_satellite_transfer test_satellite_interruptions
./build/dev/test_matrix_interleave --pass-fades
./build/dev/test_satellite_transfer --pass-replay
./build/dev/test_satellite_transfer --timing-pass
./build/dev/test_satellite_interruptions --continuous-replay
```

The first holds the one-word waveform and noise fixed while varying
the interruption. The second independently builds the sender's pass plan
and the listener's public waveform choices, then streams dated IQ until
the receiver scores physical closure. The third uses noise on the largest
estimated default search and reports each calendar's progress over initial
fill and five 1.024-second intervals. Record the actual device work and
elapsed time. An enabled GPU switch alone cannot establish device use.
The last command runs the relay phase controls with unrestricted blind
acquisition. The regular test searches the first second for the flat
controls whose arrival is zero. Both versions run the scheduled orbital
replay without an acquisition window.

For [wide IF reception](matrix-satellite.md#checking-the-wide-receiver),
the regular Matrix group includes `matrix_satellite_if` and `matrix_so131`.
SO-50 also has `matrix_so50_activation` for simulated CI-V keying,
`matrix_so50_brief_if`, `matrix_so50_standard_if` and `matrix_so50_long_if` for four-calendar IF
acquisition through physical closure, and `satellite_so50_sparse` for
five-word FM replay. The [archived pass check](validation.md#so-50-automatic-sensitivity)
uses the same scheduler with a fixed element set. The separate
[SO-50 field replay](../_ref/satellites/SO-50/README.md#offline-verification)
uses the versioned OpenWebRX recordings and single-precision FFTW.
The [two-opening comparison](../_ref/satellites/20270102-so50-airtime/README.md)
includes a matched noise control, the historical four-profile replay and
the conditional one-week planner sweep.
The optional contrast counts displacement estimates at the public
calendars' fine-search radii. The longer AO-7 A check streams one
573.44 s word and five quiet slots. The archive replay uses local
recordings in `_ref/`. None of these checks needs a connected radio.

#### RS-44 recorded receive checks

For the **2 January 2027 UTC** pass, use the [dated replay instructions](../_ref/satellites/RS-44/20270102-0150/replay/README.md#reproduce-offline)
and [desktop evidence](../_ref/satellites/RS-44/20270102-0150/desktop/README.md).
The [study harness](../_ref/satellites/RS-44/20270102-0150/replay/harness.md)
checks DATA at address 878347131. Its `word` assertion checks payload,
address and cutoff. Verify `complete=1 pass_end=1 no_room=1` separately
in each positive result. The commands below use the **1 January** address
and a different capture.

The regular Matrix group checks the capture reader, replay transport,
GUI file service, recorder end reasons, TX logging and receiver tracking.
It includes `matrix_gui_so50_replay`, which records synthetic two-opening
SO-50 DATA and five quiet slots, reopens the four public calendars and
checks the result through the GUI controller. Run it alone with
`ctest --test-dir build/dev -R '^matrix_gui_so50_replay$' --output-on-failure`
after building `test_matrix_gui_replay`. For the optional JO-97 filter,
AO-73 pass-end and early EOF cases, use the
[recording recipes](../_ref/satellites/20270102-satellite-reception/README.md).

For the [archived Colorado field recording](../_ref/satellites/RS-44/20270101-0125/README.md),
run the following optional checks from the repository root. Keep the
four PCM parts in place. The first replay uses the GUI controller and
the recorded public calendars. The remaining checks exercise the native
receiver with fixed test resources and public RS-44 geometry.

```sh
cmake --build build/dev --target test_matrix_gui_replay test_matrix_capture_replay
capture=_ref/satellites/RS-44/20270101-0125/pass/calibrated/data/datapump/matrix-passes/pass-1798767015372717-0
build/dev/test_matrix_gui_replay --recorded "$capture/capture.tsv"
build/dev/test_matrix_capture_replay --rs44 "$capture"
build/dev/test_matrix_capture_replay --rs44 "$capture" 320
build/dev/test_matrix_capture_replay --rs44 "$capture" 320 60
build/dev/test_matrix_capture_replay --rs44-auto "$capture" 320
```

The second argument after `--rs44` adds Hz to the recorded first-mixer
offset. The third moves the capture and its tuning deadlines by seconds.
The optional fourth adds deterministic Gaussian noise of the specified
RMS to normalized PCM before conversion. The fifth, `word` or `none`,
asserts an exact DATA recovery with pass-end closure or no DATA.
The 60 s wrong-UTC control must produce no DATA. The positive controls
require the expected word and address followed by a qualified pass end
with no room for another 491.52 s word. The GUI test also opens a short
empty recording and checks that the earlier completion does not carry
over. The last command uses the five public Auto calendars from the station record
in place of the single recorded 160-look calendar.
See [the evidence and limits](validation.md#rs-44-receive-and-transmit-evidence-1-january-2027-utc).

For the [original fixed USB recording](../_ref/satellites/RS-44/20270101-wideif/source/README.md),
build the temporary sources below. Use the full real path in **Satellite
Matrix → Replay pass**. Select `raw/capture.tsv` for the unchanged Loveland
audio. The `tracked` source follows the predicted downlink with the
current Matrix IF planner. The historical `held` and `measured` cases
reproduce the earlier fixed-placement comparison. Both measured-response
models use the 29 December FM FIL1 curve. An injected RF displacement
acts before IF filtering and is withheld from the tracking model.
The [private desktop procedure](../_ref/satellites/RS-44/20270101-wideif/desktop/README.md)
uses the normal executable. The Linux TX regression uses the production
GUI controller with a private clock and memory-only radio and PCM providers.

```sh
cmake --build build/dev --target datapump-gui test_satellite_monitor test_satellite_live \
    test_matrix_capture_replay test_matrix_gui_replay test_matrix_audio test_satellite_transfer
build/dev/test_satellite_monitor --matrix-if-track
build/dev/test_satellite_transfer --pass-bank
build/dev/test_matrix_audio --interrupted-satellite-data
build/dev/test_satellite_live --rs44-archive
w=local-evidence/wide-source
pass=_ref/satellites/RS-44/20270101-0125/pass
mkdir -p "$w"
c++ -std=c++20 -O3 -Itests -Iinclude -Isrc \
    _ref/satellites/RS-44/20270101-wideif/source/build_raw.cpp src/search_fft.cpp -o "$w/build_raw"
"$w/build_raw" "$pass" "$w/raw"
"$w/build_raw" --held-if "$pass" "$w/held"
build/dev/test_matrix_gui_replay --recorded "$w/raw/capture.tsv"
build/dev/test_matrix_capture_replay --rs44 "$w/held" 0 0 0 word
curve=_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/IF-response.csv
for shift in 0 -2500 2500 -3000 3000; do
    "$w/build_raw" --tracking-if "$curve" "$shift" "$pass" "$w/tracked-$shift"
    build/dev/test_matrix_capture_replay --rs44 "$w/tracked-$shift" 0 0 0 word
done
build/dev/test_matrix_capture_replay --rs44 "$w/tracked-0" 6000 0 0 none
build/dev/test_matrix_gui_replay --recorded "$w/tracked-0/capture.tsv"
for shift in -2500 0 2500; do
    case "$shift" in
        -2500) out=measured-minus2500 ;;
        0) out=measured ;;
        2500) out=measured-plus2500 ;;
    esac
    "$w/build_raw" --measured-if "$curve" "$shift" "$pass" "$w/$out"
    build/dev/test_matrix_capture_replay --rs44 "$w/$out" 0 0 0 word
done
build/dev/test_matrix_gui_replay --recorded "$w/measured/capture.tsv"
build/dev/test_matrix_gui_replay --recorded "$w/measured-minus2500/capture.tsv"
capture="$pass/calibrated/data/datapump/matrix-passes/pass-1798767015372717-0"
for shift in -3000 0 3000; do
    build/dev/test_matrix_capture_replay --rs44 "$capture" "$shift" 0 0.065 word
done
build/dev/test_matrix_capture_replay --rs44 "$capture" 6000 0 0 none
build/dev/test_matrix_capture_replay --rs44 "$capture" 0 0 0.26 none
```

Use `--rs44-auto` in place of `--rs44` for all five calendars. Allow
several minutes for a complete Auto replay. Run timing-sensitive live
fixtures separately. The source builder requires fresh output directories.
Retire the generated audio when the comparison is complete. The archived
recording, builder and [measurement results](../_ref/satellites/RS-44/20270101-wideif/README.md)
are the durable evidence.

#### AO-73 recorded receive checks

For the [31 December AO-73 capture](../_ref/satellites/AO-73/20261231-1107/README.md)
use the opt-in native checks below. They need the archived Fort Worth
audio, timing map and orbit. They open no radio.

```sh
cmake --build build/dev --target test_matrix_audio test_matrix_satellite_recordings
build/dev/test_matrix_audio --scheduled-start
build/dev/test_matrix_audio --capture-timing
build/dev/test_matrix_audio --interrupted-satellite-data
build/dev/test_matrix_satellite_recordings --ao73-20261231
build/dev/test_matrix_audio --ao73-moving-if
```

The recording test recomputes Doppler from the original elements. The
moving-IF test uses the saved one-second orbit and the real receiver with
a modeled dial. Select a single case with `fixed`, `stepped`, `late-ack`
or `wrong-utc` after `--ao73-moving-if`. These checks use the public
286.72 s calendar. The desktop Auto receiver also compares other calendars.

For the extra audio conversion, follow the
[reconstruction procedure](../_ref/satellites/AO-73/20261231-1107/REPRODUCE.md)
in scratch storage. Stop after translating the independently cut
`interruption/FW.iq` to `af-cut/receiver.s16`, before appending resumed
audio. Verify 27,840,000 bytes with SHA-256
`e4cabda5e57519f00c0eacfe19f911ff6d660c7870d6a624ee4acbe8eef35ed2`.
Pass that file to `build/dev/test_matrix_audio --ao73-af-cut FILE`.
For the same input through all five competing public calendars use
`build/dev/test_matrix_audio --ao73-auto-af-cut FILE`. The latter uses
four CPU workers and a 3,900 MiB workspace limit. These finite-source
checks use the native audio receiver with bounded timestamps. A desktop
audio device can introduce additional timing boundaries.
See the [desktop comparison](validation.md#recorded-receiver-controls)
for the actual ALSA overrun, timestamp source and recorded sample check.

#### Additional Matrix device checks

The [blind receiver measurements](matrix-modem.md#coded-mfsk-device-scoring)
describe the optional CPU, Automatic and forced GPU timing comparisons.

For Matrix long diffuse projection and wide simulation coordinates, run the
hardware checks below. These use bounded checkpoints and render windows,
including windows beyond 4,294,967,295 samples, to test the production device
paths without simulating an entire weak-signal hold.

```sh
cmake --build build/dev --target test_matrix_vulkan_coherent test_matrix_simulation_vulkan
./build/dev/test_matrix_vulkan_coherent --long-diffuse
./build/dev/test_matrix_simulation_vulkan
```

### Vulkan and OpenCL GPU builds

Native Linux and Windows builds include the Matrix Vulkan/VkFFT receiver
backend by default. Portable builds on these platforms require this backend.
VkFFT is pinned in [third_party/vkfft](../third_party/vkfft/README.datapump.md).
The build uses Vulkan headers and glslang/SPIR-V shader compiler libraries.
A CPU session can run without a Vulkan loader or graphics driver. On Debian
the build packages are `libvulkan-dev`, `glslang-dev`, `glslang-tools`
and `spirv-tools`. Configure and build do not install packages or drivers.

The existing `DATAPUMP_TRIAD_VULKAN` option name remains for build
compatibility and controls Matrix Vulkan support. For a CPU-only development
build, set `DATAPUMP_PORTABLE=OFF`, `DATAPUMP_TRIAD_VULKAN=OFF` and
`DATAPUMP_MATRIX_CUDA=OFF`.
The GPU checkbox selects runtime processing. A compatible device alone does
not establish that the receiver executed GPU work. Check the Matrix reports
and the actual-device tests below.

```sh
./build.sh configure --cli --build-dir build/dev-vulkan --jobs 2 -- \
  -DDATAPUMP_TRIAD_VULKAN=ON -DDATAPUMP_TRIAD_VULKAN_REQUIRE_DEVICE=ON
cmake --build build/dev-vulkan --target test_matrix_vulkan_core --parallel 2
ctest --test-dir build/dev-vulkan --output-on-failure \
  -R '^matrix_vulkan_core$' --no-tests=error
```

Request actual-device checks only on a host with a compatible physical GPU.
Software Vulkan does not establish device execution. Matrix also supports
the independent `DATAPUMP_MATRIX_CUDA` setting described in
[Matrix Modem accelerators](#matrix-modem-accelerators). The old Robust
ATen, OpenCL and Tensor Core workflows are historical and no longer build.
See [retirement and coverage](robust-retirement.md).

## Compile-time policy

GNU/Clang builds disable implicit fused multiply/add contraction in the modem
library and its consumers. This preserves exact scalar, cached and batched
receiver equivalence on ARM64 as well as generic x86-64; the independent
reference assertions remain unchanged.

When available, ccache is enabled through CMake's compiler launchers. Existing
explicit launchers take precedence. Disable auto-detection with
`-DDATAPUMP_COMPILER_CACHE=OFF`. Its persistent cache is managed by ccache; this
build does not redirect it into `/tmp` or check it into the repository. There is
no required cache package and no correctness-relaxing ccache configuration.

Both frontends reuse compiled libraries; shared GUI model/render sources are
also reused by their tests. Native adapter probes are compiled only when
requested. Vendored toolkit examples, tools and unused codec libraries stay out
of the application build. Separate modem engines, platform-stub compilations
and the two GUI boundary canaries remain separate because their behavior and
test purposes differ.

Measure cold/warm application builds, test compilation, and a representative
source/header edit separately before changing optimization or adding precompiled
headers/unity builds. Retain compiler identity, job count, memory conditions and
cache statistics. Build artifacts from different compilers or sanitizer modes
are not interchangeable. No machine-specific CPU flags are added to releases.

## Portable releases

The portable product is one relocatable directory containing CLI and GUI
executables, required application libraries and notices. It is not a single ELF
for every UNIX, CPU architecture or libc. Native Linux packages retain the
glibc/loader requirement of their build environment. SDK packages use their
selected target ABI; building on a newer host does not raise it. The initial
source SDK targets x86_64 glibc 2.36, suitable for Debian Bookworm and compatible
newer glibc-based distributions. Packaging refuses to collect target libraries
from outside that sysroot and obtains notices from the SDK's own license
inventory. It does not copy the host's glibc or graphics drivers.

Use `./build.sh package --sdk /path/to/installed-sdk` for this path. The separate
[SDK workflow](../.github/workflows/sdk.yml) qualifies the SDK's host tools and
copied FLTK/Rev bundles on Bookworm and Ubuntu 24.04. It downloads the exact
recipe from the durable `base` release without rebuilding the toolchain.
[Base maintenance](../.github/workflows/sdk-base.yml) explicitly builds/reuses
and preserves SDKs and complete source archives; see
[SDK maintenance](../third_party/build-support/README.md#ci-publication-and-upgrades).
New schema-6 binary releases also retain the exact Windows dependency binary,
complete source archive and recipe checksum file; `bookworm-sdk` releases retain
the Linux SDK triplet as well. Their global `SHA256SUMS.txt` covers all these
copies. Repackaging preserves the dependencies used by the original binaries,
even when the packaging checkout uses a newer recipe. Missing assets require
explicit maintenance. The runner's MSVC and Windows SDK remain separate and are
not redistributed. This policy does not backfill older releases.

Application publication and extensive qualification are separate:
[manual portable releases](releases.md) publishes after packaging checks, then
[certification](../.github/workflows/certify.yml) attaches source/test outcomes
and the exact published binary hashes to that release. For schema 6, source
certification restores its Linux SDK and Windows dependencies from that release's
own assets, so deleting `base` does not block it. Older schemas retain the base
fallback. The current `tools/release-dependencies.py fetch` helper retrieves a
full verified archive pair by default; use `--binary-only` when sources are not
needed. Package verification checks the selected binaries, notices, checksums and
relocation. Modem integration, complete-receiver capacity and
physical-device qualification remain separate scopes; package verification
alone establishes none of those operating results.

The [signed Debian repository](releases.md#debian-installation-from-github-releases)
is generated entirely as GitHub Release assets. `datapump-fltk` and
`datapump-rev` wrap those same Linux portable directories under separate
`/opt/datapump/` backend paths, with GUI/CLI wrappers in `/usr/bin`; they can
coexist. No SDK is needed on the user's machine. The regular source file follows
GitHub's Latest download URL after full certification, while an experiment's
source file pins its own tag. Signing setup and installation commands are in the
release guide. Generated `.deb` files, indexes and private keys stay out of Git.

The existing native CI still uses Ubuntu 22.04 and audits a glibc 2.35 ceiling,
then tests copied artifacts on Ubuntu 22.04 and 24.04. A 2.36 SDK does not imply
compatibility with those older 2.35 systems. Do not merge the two promises.

`DATAPUMP_MAX_GLIBC=2.35 ./build.sh package` enforces that ceiling; it does not
make a newer host's binary compatible. The ordinary command audits the observed
ABI without inventing a compatibility claim. Use the corresponding baseline
builder or SDK for a release with that guarantee. Native display checks and
hardware qualification remain distinct from headless package verification.
An unchanged bundle can run across compatible distributions; another CPU
architecture, musl libc, absent X11/XWayland or inadequate OpenGL support for Rev
is outside that guarantee. ALSA plugins/configuration and hardware drivers remain
host integration boundaries.

Selected `docs/validation-data` research is omitted from normal binary bundles
(about 57 MiB at this change). Keep an offline capture only when it supports a
documented current finding or an active reproducible question, and retire
redundant raw data when that purpose ends. Set
`-DDATAPUMP_INSTALL_VALIDATION_DATA=ON` when a needed offline evidence bundle is
wanted. Dependency provenance, all required notices and ordinary documentation
remain installed. See
[offline installation](offline-installation.md) for platform limits and checks.

## Where to make a change

| Concern | Start here | First focused group |
| --- | --- | --- |
| Wire format, short bits, physical completion, pending rows | [development contract](development.md), `src/matrix/message.cpp`, `src/fast/codec.cpp`, `src/stream_codec.cpp` | `contract`, `matrix`, `fast` |
| Robust modem (retired) | [Retirement and coverage](robust-retirement.md) | `contract`, then affected surviving modem groups |
| Independent Fast/Legacy modem | [Fast topics](indexes/fast.md), [Legacy reference](legacy-modem.md), `src/fast/`, `src/legacy/` and matching public headers | `fast` / `legacy` |
| Shared GUI behavior | [GUI architecture](gui-architecture.md), `src/gui/application.cpp`, `src/gui/controller.cpp` | `gui`, then affected native backends |
| Native widgets/platform services | `src/gui/backend_fltk*`, `src/gui/backend_rev*` | `gui`, `native` |
| Build/dependencies/packaging | `CMakeLists.txt`, `cmake/`, `build.sh`, `third_party/README.md` | `build`, `packaging` |

When locating implementation, search maintained `src/`, `include/`, `tests/`
and `cmake/` first. Vendored trees and `docs/validation-data` are reference
material; old plans and recorded build commands are history, not current
instructions. Keep independent reference fixtures even if they resemble
production algorithms.
