# Data Pump

**Build:** `./build.sh` · **Test:** `./build.sh test contract` ·
**Package:** `./build.sh package`. See the [build guide](docs/building.md) for
profiles, dependencies, tests, and release boundaries. Contributors should read
[AGENTS.md](AGENTS.md).

Browse the [documentation index](docs/README.md) for maintained contracts,
current architecture, Fast and Legacy references, security, interfaces, and
validation evidence. Use dated studies only within their recorded source,
configuration, input, and measurement scope.

Data Pump is a C++20 audio modem application with a command-line interface, a
native desktop console, optional terminal/framebuffer/browser frontends, audio
channel simulation, and bounded in-memory receive handling. Communication uses
PCM or analog audio interfaces. Saves are explicit.

Data Pump is designed for [one-way transfers](docs/security.md#one-way-transfers)
between computers. To limit the spread of malware, Data Pump must never
let incoming data trigger an automatic reply or take control of a send.
Transmission authority comes from the local operator.

## Modem availability

Fast, Matrix and Legacy are available. Ordinary launches open **Screensaver**,
which displays [satellite maps, antenna pointing views](docs/gui-contract.md#satellite-maps-and-antenna-pointing)
and upcoming passes without claiming audio or radio devices. Choose
**LEO Tunnel** to include Tunnel spacecraft alongside the other LEO satellites.
**Simple mode** is off by default
and can hide advanced satellite pages and settings. Choose a modem in the
selector to begin operating.
Robust Modem has been retired. Its historical
[operating guide](docs/indexes/robust.md) and [architecture record](docs/robust-current.md)
remain available for interpreting earlier measurements. See the
[retirement and coverage record](docs/robust-retirement.md) for the shared
components and regression checks retained in the current application.

**Matrix Modem** provides a weak-signal FSK interface and its own simulated and
live receiver. See the [Matrix guide](docs/matrix-modem.md) for settings,
test suites and the scope of its hardware qualification.

## Other modems

**Fast Modem** is an independent QAM/LDPC and APSK text/file-transfer interface.
It has its own transfer formats, audio behavior, coding, and regression scope.
See the [Fast documentation index](docs/indexes/fast.md) for current settings and
measured limits. General audio/radio qualification remains bounded by the linked
evidence.

**Legacy Modem** monitors BPSK31/63/125, QPSK31, [Olivia and Contestia](docs/legacy-mfsk.md),
Morse, FT8 and FT4.
Select a decoded signal on the live waterfall to tune. The offline
[World Map PNT](docs/legacy-world-map.md) plots received grids and QTH reports.
PSK and Olivia support readable signed chat and public-key exchange. See the
[Legacy reference](docs/legacy-modem.md).

## Update satellite predictions

Matrix and Legacy share `~/.local/share/datapump/satellites-predictions`
on Linux by default. Run [the standalone Bash updater](update-satellite-predictions.sh)
yourself from the repository root. Data Pump never invokes it.

```bash
./update-satellite-predictions.sh                 # Refresh every built-in satellite
./update-satellite-predictions.sh --no-rebuild    # Save prediction files only
./update-satellite-predictions.sh one-satellite.tle  # Import one local orbit offline
```

The no-argument command combines the AMSAT bulletin with individual CelesTrak
queries for missing or older orbits in the script's 12-satellite catalog.
Beside a matching `datapump-gui` or `pump` binary, it uses the app's
headless orbital updater. Bash and `curl` are enough, with no compiler or
source checkout required. It saves a complete timestamped `-TLE.tle` and
`-OMM.kvn` pair. In a writable source checkout it also refreshes the
built-in records and runs `./build.sh`. The app is rebuilt in
`build/dev`. The app is not installed or restarted, and local files take
precedence over built-in records. File and stdin imports work offline, even
for one satellite, and leave the built-in catalog unchanged. An older
binary without the headless updater needs a matching `datapump-orbit-update`
helper or a newer build. For both modems, offline
transfer and saved observations, see [reloading and undoing updates](docs/matrix-satellite.md#import-and-save-local-predictions).
[AMSAT](https://orbdata.amsat.org/) recommends one or two downloads a day,
a few minutes after 00:00 or 12:00 UTC. [CelesTrak](https://celestrak.org/usage-policy.php)
limits each GP query to once per two-hour update.

## Build and run

```sh
./build.sh
./build/dev/datapump-gui
./build/dev/pump --version
./build.sh test contract
```

The default native Linux and Windows build includes GPU support and selects
CPU or GPU processing at runtime. Install the
[Vulkan development dependencies](docs/building.md#vulkan-and-opencl-gpu-builds)
before configuring. The default build produces the GUI and CLI. Use `./build.sh --cli` for a
CLI-only build. See the [build guide](docs/building.md) for optional frontends,
test groups, package profiles, and offline installation.

The shared GUI supports Console, transmission drafts, audio selection, and
modem-specific views. See the [GUI contract](docs/gui-contract.md),
[architecture](docs/gui-architecture.md), and [frontend interfaces](docs/frontend-interfaces.md).
Matrix and Fast simulations can be selected in the shared application and
zLab worker. Legacy uses live audio.

## Documentation

- [Topic index](docs/README.md)
- [Matrix Modem research and experimental evidence](docs/README.md#matrix-modem) — proposed modem, findings and open questions
- [Development contract](docs/development.md)
- [Security and received-content rules](docs/security.md)
- [Protocol and codecs](docs/protocol.md)
- [Current validation](docs/validation.md)
- [Manuals](docs/offline-installation.md#manual-pages)
- [Release disclaimer](docs/disclaimer.md)

Application code is dedicated to the public domain under [CC0 1.0 Universal](LICENSE).
Vendored dependencies retain their own notices, included with installations.
