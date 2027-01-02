# Documentation topic index

Start with maintained contracts and current architecture. Historical findings
remain useful only within their stated source, input, configuration and
measurement limits.

Follow the [material lifecycle](development.md#material-lifecycle): distill
useful findings, keep only evidence with a concrete current purpose, and retire
obsolete code, experiments and generated outputs when that purpose ends.
[Research material](development.md#research-material) in `_ref/` and
`_appraisal/` is not subject to that cleanup. That includes literature reviews,
citations, conclusions and significant
[theoretical calculations](development.md#theoretical-calculations); remove it
only at the user's explicit request.

## Link planning

The [Matrix and Fast Modem link planning guide](../Modem-Link-Planning.md)
is a standalone operator and AI reference. It covers Console and command-line
settings, Auto selection, airtime, channel limits and worked radio examples.

For LEO broadcasts, see [Matrix reception areas](matrix-satellite.md#set-a-reception-area)
and [Satellite Tunnel scheduling](satellite-tunnel.md#automatic-target-schedule).
Both pick a window using the uplink station and can skip a pass that
misses the selected receiver. The [AO-73 recordings and link-planning lessons](../_ref/satellites/AO-73/README.md)
show how the same transmission can give very different margins at different
web receivers.

[Satellite Tunnel](satellite-tunnel.md) covers one-way group messaging through
digital relays, the raw audio receiver, local simulation, operator-approved
simplex tests and [shared offline orbit maintenance](satellite-tunnel.md#offline-prediction-maintenance).
The [waveform and payload findings](satellite-tunnel-waveforms.md) compare
APRS regeneration, tone concentration and matched waveform reception.
The [receiver evidence](satellite-tunnel-reception.md) follows the seven
passes from field observations to controlled FM and IF replays and the
[unified receiver checks](validation.md#unified-rapid-if-acquisition).
The [SONATE-2 recordings and maintenance notes](../_ref/satellites/SONATE-2/README.md)
connect seven live passes to native receiver replays. The 31 December archives
preserve the [10:48 UTC web recordings and GUI decisions](../_ref/satellites/SONATE-2/20261231-1048/README.md)
and the [23:26 UTC IC-7100 audio, six web streams and Balanced reception analysis](../_ref/satellites/SONATE-2/20261231-2326/README.md).
The [1 January 23:43 UTC archive](../_ref/satellites/SONATE-2/20270101-2343/README.md)
preserves the live IC-7100 Wide IF decode, a matching raw replay, the
quiet-slot packet identification and ten web recordings.
The separate [ISS ARISS UHF test on 2 January](../_ref/satellites/ISS/20270102-1102/README.md)
used 50× stripes and USB-D echoes. It yielded no verified relay. Its
Manual IF controls do not test scheduled SONATE-2 pages.
The [11:05 UTC Round Rock Rapid archive](../_ref/satellites/SONATE-2/20270101-1105/README.md)
links the GUI settings, IC-7100 and web recordings, all 96 scheduled slots
and the original FM-D success and IF failure. See the
[later Wide IF desktop results](../_ref/satellites/SONATE-2/20270101-1105/replay/README.md#later-desktop-replays-of-wide-if)
for independent decodes from Alamogordo and Fort Worth. The
[operating guide](satellite-tunnel.md#wide-if-echoes-on-a-scheduled-sonate-2-send),
[Doppler and residual error tests](validation.md#doppler-tracked-wide-if-on-the-round-rock-pass)
and [replay recipes](building.md#reproduce-the-doppler-tracked-wide-if-pass)
explain the receive dial, modeled impairments and remaining hardware limits.
The [1 January RS-44 Cedar Park pass](../_ref/satellites/RS-44/20270101-0125/README.md)
preserves the 15 web-radio recordings, Matrix tone and SNR measurements,
scheduled IC-7100 transmit observations, GUI replay evidence and reception
limits from a near-zenith pass. The [Auto link comparison](../_ref/satellites/RS-44/20270101-link-budget/AUTO.md)
checks the original reservation and each web receiver's measured word.
The [2 January RS-44 pass](../_ref/satellites/RS-44/20270102-0150/README.md)
links the original recordings from five sites, [final IC-7100 readouts](../_ref/satellites/RS-44/20270102-0150/station/closeout/README.md),
[tone SNR graph](../_ref/satellites/RS-44/20270102-0150/analysis/snr.svg)
and three ordinary GUI decodes. The [replay results](../_ref/satellites/RS-44/20270102-0150/replay/README.md)
show where the tracked Wide IF receiver succeeded and missed.
The same night's [JO-97 Virginia](../_ref/satellites/JO-97/20270102-0340/README.md)
and [SO-131 Arkansas](../_ref/satellites/SO-131/20270102-0404/README.md)
studies pair station readouts with independent recordings, per-tone
measurements and ordinary GUI replays. JO-97 shows a miss with a modeled
filter even though the original recording decoded. SO-131 shows a
recovery beyond the initial frequency search.
The [ISS FM study](../_ref/satellites/ISS/20270102-0419/README.md)
preserves the live miss and successful synthetic frequency checks.
The [SO-50 desktop replay](../_ref/satellites/SO-50/20270102-replay/README.md)
recovers the December 29 Arkansas transmission. Compare
[measured SNR and replay outcomes for seven satellites](../_ref/satellites/20270102-reception-margins/README.md)
before interpreting a forecast as spare receive margin.

The [SO-50 airtime study](../_ref/satellites/20270102-so50-airtime/README.md)
explains the **3 dB Matrix satellite and Satellite Tunnel defaults**,
the 24.576 s Auto minimum and the measured limits of the field evidence.
The [Matrix pass study](../_ref/satellites/20270101-matrix-admission/README.md)
compares word energy and instantaneous reserve over a week of passes.
It checks the forecast against recordings from RS-44, JO-97, AO-73,
SO-50 and SO-131 and tests controlled fades in the native receiver.
The [ISS VHF and UHF](../_ref/satellite/Astra-6.3/iss-aging.md) and
[SONATE-2](../_ref/satellite/Astra-6.3/sonate-aging.md) studies check
aging publications against later orbits with no intervening updates.

[Satellite Recovery](satellite-recovery.md) is a Developer-only FT4/FT8
search, beacon fitting and prediction review page. It includes offline
simulation, paired USB receive and explicitly armed single-frame FT4 probes
for catalog targets or a separate operator-selected transmit interval.
[Unknown transponder](satellite-recovery.md#search-without-a-catalog-entry)
fits anonymous LEO tracks from repeated downlinks and displays and saves
later-checked local pass predictions. [TLE export](satellite-recovery.md#export-a-recovered-orbit)
shows checked fits and saves matching TLE and full-precision GP KVN files.
[Offline prediction updates](matrix-satellite.md#import-and-save-local-predictions)
work with either file alone or the pair. The **Satellite Predictions** manager shares file and
maintenance settings across Matrix, Legacy and Satellite Tunnel while preserving each modem’s
operating controls.
Legacy's [receive-only maintenance mode](legacy-modem.md#live-satellite-operation)
surveys all supported LEO satellites, including SONATE-2. Matrix and Satellite
Tunnel retain their independent maintenance.

## Virtual transceiver

Read the [simulation fidelity requirement](virtual-transceiver.md#simulation-fidelity)
before changing simulated radio paths or interpreting simulated reception.

**[Codex as a guest operator](virtual-transceiver.md#codex-as-a-guest-operator)**
preserves the user's exact requirements for realistic Morse and other
virtual practice, including when to stay silent and why Data Pump must
never generate automatic replies.

The [native Linux listening guide](virtual-transceiver.md) describes how
to tune and decode ordinary activity without a radio, antenna or guest.
It covers recorded stations, generated practice and adverse tests.
The [GUI scope](virtual-transceiver.md#gui-scope) limits additions to the
shared transceiver row and a separate recording entry in the Modem dropdown.

The [radio recording compression measurements](../_ref/interference_distortion-matrixModem/measurements/recording-compression.md)
explain the choice of lossless FLAC level 3 for virtual recordings. The
[Ryzen 5 PRO 5650U replay measurements](../_ref/interference_distortion-matrixModem/measurements/recording-compression.md#flac-replay-on-the-ryzen-5-pro-5650u)
separate decoding from tuned audio and FT8/FT4 reception.

The [virtual satellite pass analysis](../_ref/satellite/Astra-6.3/virtual-pass.md)
compares the moving SONATE-2 field test with a stationary shadow and shows
how antenna direction and spacecraft rotation interrupt an RS-44 link.

## Matrix Modem

The [Matrix Modem guide](matrix-modem.md) describes the experimental native
HF profile, GUI and simulator, and distinguishes implemented behavior from
open qualification.

The [Cedar Park HF field recordings](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261228/README.md)
preserve two 30 m Matrix decodes, missed calls, a crowded 40 m IF capture
and paired interference-rejection trials. The [replay procedure](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261228/replay.md)
gives the exact sample windows and distinguishes normal acquisition,
additional timing searches and known-waveform diagnostics.

The [29 December 30 m field record](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/README.md)
links 11 transmissions and 35 remote recordings to the Oregon and
Virginia decodes, failed searches and receiver changes. Start with
the [offline replay](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/replay.md)
for a receiver regression or the [IC-7100 passband and interference tests](../_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/README.md)
for front-end and line-filter work.

The [AO-7 field recordings](../_ref/satellite/Astra-6.3/measurements/ao7-matrix-20261228/README.md)
include 10 m backgrounds for weak-signal HF tests, unsent openings,
six SDR sites and seven clean Matrix reference signals. The
[replay notes](../_ref/satellite/Astra-6.3/measurements/ao7-matrix-20261228/replay.md)
explain why none of the observed candidates establishes delivery.

The [SO-50 field recordings and maintenance checks](../_ref/satellites/SO-50/README.md)
cover three relayed words and a cancelled opening on 29 December 2026.
The archive pairs each SDR stream with its packet timing, dial history
and site prediction. It distinguishes guided decodes, automatic WideIF
replay and the modeled 13 dB link reserve.

The [SO-131 field archive](../_ref/satellites/SO-131/README.md#maintaining-the-field-replays)
maps six transmissions to station logs, recordings, replay controls and
checksum instructions. It covers both 32-position and 16-position passes.
See [receiver and scheduling checks](../_ref/satellites/SO-131/readiness.md)
for the native decode, failure cases, service cost and weak-pass option.

The [satellite Auto TX power evaluation](../_ref/satellite/Astra-6.3/auto-tx-elevation.md)
records the antenna, terrain and pass-geometry reasoning behind the shared
LEO elevation profiles. Auto uses direct station PEP limits with a five-degree
linear-in-watts transition. Antenna gain assumptions and relay output limits
remain uncertain, so the profile is an operating choice rather than a measured
link guarantee.

The [AO-73 field power sweep](../_ref/satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/README.md)
preserves full-pass recordings, native `ab3pi` replays down to a nominal 8.75 W
setting, and an unsuccessful 4.9 W trial at lower elevation. The
[SNR graphs and two-pass comparison](../_ref/satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/comparison/README.md)
show how the antenna model affects inferred loss and why the Auto margin remains
uncertain. The [high-pass procedure](../_ref/satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/comparison/high-pass-protocol.md)
pairs repeated callsigns with straight-tone power sweeps from rise to set.

The [31 December AO-73 field record](../_ref/satellites/AO-73/20261231-1107/README.md)
includes both [web-radio recordings](../_ref/satellites/AO-73/20261231-1107/remote/README.md),
the scheduled IC-7100 transmission, the Fort Worth `ab3pi` receipt in the
ordinary GUI, and [replay instructions and controls](../_ref/satellites/AO-73/20261231-1107/REPRODUCE.md)
for missing audio, a lost signal tail and inconsistent tracking.
The [three-satellite replay study](../_ref/satellites/20270102-satellite-reception/README.md)
compares JO-97 filter correction, AO-73 completion at setting and SO-50
reception with both archived and synthetic inputs.

The [Satellite tab guide](matrix-satellite.md) covers local orbital files,
single-radio tracking, passive searches and satellite Auto power and courtesy.
Legacy uses the shared power menu and elevation breakpoints with a five-degree
ramp that raises power while entering the higher-power region. Tunnel Auto is
a fixed 50 W PEP station limit. GEO Auto is unavailable and starts at a static
100 mW choice. QO-100 is not supported for IC-7100 transmission. For supervised
Matrix tests, see [power decisions during a pass](matrix-satellite.md#power-decisions-during-a-pass)
and the [one-way transfer requirement](security.md#one-way-transfers).

The [human-curated regression suites study](../_ref/algorithms-matrixModem/human-curated-test-suites/README.md)
traces how operator feedback shaped testing during AI-assisted development.
Its [case record](../_ref/algorithms-matrixModem/human-curated-test-suites/case-record.md)
links reported failures to native regression fixtures. The
[methods and data](../_ref/algorithms-matrixModem/human-curated-test-suites/methods.md)
support independent checks of the manuscript tables and figure.

The [Matrix FSK specification](../_appraisal/matrixModem-FSK.md) is the current
design contract where later decisions refine the original brief. It distinguishes
general receiver requirements from scoped reference algorithms and prototype
qualification. See the requirements for
[keyed phases, 50-bit pages and longer Console spans](../_appraisal/matrixModem-FSK.md#keyed-phases-and-interleaving)
and [first-attempt ten-bit delivery](../_appraisal/matrixModem-FSK.md#short-word-airtime).
It also defines [independent DATA timing and optional Helper assistance](../_appraisal/matrixModem-FSK.md#independent-data-acquisition-and-helper-assistance),
[power and noise cover](../_appraisal/matrixModem-FSK.md#transmit-power-helper-and-cover),
and the [native detector display and replay](../_appraisal/matrixModem-FSK.md#detector-display-and-native-prototype).
The [Helper-off power specification](../_appraisal/matrixModem-FSK.md#peak-envelope-power-with-helper-off)
links to the [PEP and drive calculation](../_ref/algorithms-matrixModem/fsk-radio-power-beacon.md#helper-off-power-and-pep)
and [native controls and checks](../_appraisal/algorithms-matrixModem/detector-ui/README.md#helper-off-pep-estimate).
The [realistic simulation requirements](../_appraisal/matrixModem-FSK.md#realistic-simulation-and-qualification)
link to the [bounded blind-capture results](../_appraisal/algorithms-matrixModem/detector-ui/blind-fsk-check.md#local-release-results)
and [long-duration evidence](../_appraisal/algorithms-matrixModem/detector-ui/long-link-check.md).
The [processing view](../_appraisal/algorithms-matrixModem/detector-ui/README.md#processing-assignments-and-utilization)
shows native assignment time and live resource counters. Its reference timings
document the archived CPU and GPU strategy measurements.
The [memory-locality requirements](../_appraisal/matrixModem-FSK.md#memory-locality-and-assignment-boundaries)
cover shared-input reuse, resident maps, bounded workspace and transfer-aware
assignment. The [bandwidth record](../_appraisal/algorithms-matrixModem/detector-ui/README.md#bandwidth-and-mapped-memory)
separates logical bytes and measured PCIe traffic from unmeasured DRAM bandwidth,
with [routing rationale and literature](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#rows-maps-and-readback-bandwidth).
The [runtime rebalancing manuscript](../manuscripts/pdf/matrix-runtime-assignment/matrix-runtime-assignment.pdf)
explains how measurements revise CPU/GPU allocation, numerical strategy, tile
size and host sharing. It leads with the specification's full-stream feedback
loop and compares historical allocation experiments with native receiver replays.
The [receiver design review](../_ref/algorithms-matrixModem/fsk-reconciliation.md)
links decisions to measurements, calculations and known limits. The
[coding-gain and rate study](../_ref/algorithms-matrixModem/fsk-coding-gain.md)
compares the tested short code with theoretical limits and explains the
one-copy and two-copy trade-off.
The [waterfall experiment](../_appraisal/algorithms-matrixModem/block-reception/README.md#reproduce-the-transmit-waterfall)
provides the animated and static illustrations and their native reproduction.
The native experiment guide also records
[receiver qualification](../_appraisal/algorithms-matrixModem/block-reception/README.md#receiver-qualification-requirements)
and [compute guidance](../_appraisal/algorithms-matrixModem/block-reception/README.md#experiment-compute).
The [dated FSK design study](../_ref/algorithms-matrixModem/fsk-design-study.md)
preserves the calculations and alternatives
from the former specification draft.
The [fractional-timing study](../_ref/algorithms-matrixModem/fsk-timing-coverage.md)
separates arrivals matched to a search grid from coverage between its points,
including the cost of a denser search and its finite-window approximation.

Start with the [Matrix research overview](../_ref/algorithms-matrixModem/Sol-6.2/README.md)
for the proposed standalone modem, then use its
[evidence map](../_ref/algorithms-matrixModem/Sol-6.2/research-pass-index.md#evidence-map)
to find channel studies, theoretical calculations, receiver experiments and their limits.
The [original brief](../_appraisal/matrixModem.md) records the requested goals and
constraints. The overview connects the dated research passes and later refinements;
directory names alone do not indicate their chronological order.
The [terminology reconciliation manuscript](../manuscripts/pdf/terminology-reconciliation-study/terminology-reconciliation-study.pdf)
evaluates five model-generated revisions against the request for minimal terminology
correction and preservation of the original brief. Its [retained corpus](../_ref/algorithms-matrixModem/terminology-reconciliation-study/README.md)
preserves the exact source pair, revision patches and complete appropriateness
audit, including disputed judgments and limits of the proposed model comparison.
These studies inform future design; their calculations and isolated experiments
do not qualify a complete Matrix Modem. The current application's operating
contracts and validation remain in the component guides below.

Keep scientific explanations and literature in the relevant Matrix research note.
Keep experiment methods, outcomes and provenance with the experiment. Update the
FSK specification when a finding changes a waveform setting, receiver requirement,
or selected algorithm. Keep implementation status and qualification procedures in
the experiment documentation. [Research and evidence placement guide](../_ref/algorithms-matrixModem/fsk-reconciliation.md#keeping-findings-outside-the-specification)

## Retired Robust modem

Robust Modem has been removed from the application and build. The material
below describes historical revisions and their experimental limits. Commands,
test groups and runtime controls described there are no longer available.
See the [retirement and coverage record](robust-retirement.md) for the
surviving shared components and tests.

Use the [Robust operating guide and experimental lessons](indexes/robust.md)
to connect a situation or configuration choice to its transmission contract,
measured benefits, failures and remaining limits. It also indexes conditional
techniques worth revisiting without restoring retired implementations.

For the 2 mW and 100 mW HF alarm study, start with the
[measured operating points](indexes/robust.md#low-power-hf-alarm-results).
The [editable simulation list](../_tests-RobustModem-HF-simulations-2026-11-18.md)
gives the settings, bit durations and decisions for each case.

For managed Linode CPU and RunPod GPU simulation and development work, start
with the [zLab guide](../_zLab/README.md). It describes the shared simulation
bridge and its limitations, and maps the requested finite Live/Duplex audio
path to the native code. The
[deployment recipe](triad-performance.md#run-a-native-simulation-on-runpod)
and [GPU operation counters](triad-gpu-optimization.md#which-arithmetic-ran-in-a-remote-simulation)
cover the measured compute paths.

To continue moving the receiver pipeline onto the GPU, follow the
[implementation plan](gpu-pipeline-plan.md): ordered phases with commands,
gates, stop rules and rented-GPU checkpoints.

For GPU performance work, start with the
[GPU and Tensor Core strategy playbook](gpu-strategy-playbook.md), whose
[Start here](gpu-strategy-playbook.md#start-here), common mistakes and fact
lookup come first: the eligibility rules and formulas, vendor peaks per target GPU, the status of
every strategy tried or proposed, how to derive a new one and how to test
it. Then use
[current GPU limits and next steps](triad-gpu-optimization.md#current-gpu-limits-and-next-steps):
what automatic selection runs on each build and device, where the time goes
on the qualification slots, and the ranked levers. The
[method](triad-gpu-optimization.md#find-and-qualify-a-gpu-improvement) covers
attribution, route comparison and a bounded device qualification.

**Automatic CPU/GPU choices must prioritize challenging-case receiver capacity
and prevent input backlog.** Start with the
[automatic-mode contract](gpu-precision-controls.md#automatic-mode-prioritizes-computational-ceiling)
before choosing algorithms, arithmetic or scheduling defaults. Easy-case
efficiency and unnecessary precision must not lower that computational ceiling;
explicit precision overrides serve exceptional needs.

For new modem, DSP or intensive numerical work, follow the
[native processing contract](development.md#native-processing-and-integration):
prefer the integrated C++ implementation and compatible native backends; Python
orchestrates tests and analysis rather than the operating signal chain.

The [current architecture and status](robust-current.md) describes the native
C++ Helper/DATA/complete-receiver stack linked into the GUI, with shared buffers
and coordinated in-process workers. Python orchestrates native tests/benchmarks
and analyzes statistics; it does not implement receiver DSP. The default
application needs neither Python nor Torch; optional compiled ATen and Vulkan
backends share production receiver control. The [GUI contract](gui-contract.md) maps the controls
and requires a shared public calendar and keyed ordinal for live operation;
unknown-start acquisition remains outside scope.

See [native migration validation](validation.md#native-codec-and-measurement-migration)
for current checks and limits. The earlier short-profile GUI checkpoint does not
qualify later long-message, audio-frontend or benchmark changes. Historical local
CPU margins, GPU comparisons and process-scheduler measurements retain their
original source and execution mode in the [validation record](validation.md).
They do not qualify native GUI capacity. The
[interactive parallelism report](receiver-parallelism.html) shows that historical
runtime, including its failed exact tracking-task gate and separate post-hoc
comparison. Its measured process-counter timelines are neither the current
in-process scheduler nor proof of full CPU saturation.

Retained [pattern research](triad-patterns.md),
[stochastic channel findings](triad-stochastic.md),
[rate-aware shaping](triad-shaping.md), and
[channel model contract](channel-models.md) provide bounded technique summaries
and evidence limits. New native CPU work needs applicable local phase timing;
source-matched numerical parity alone is not performance calibration.

Computationally intensive Robust checks must follow the hierarchical,
computationally minimal statistical method in [the current testing policy](robust-current.md#testing-computationally-intensive-robust-changes).
The [native regression policy](triad-performance.md) defines checks for
degradation against a matched baseline. The distinct
[manual-case capacity contract](robust-manual-capacity.md) requires complete
receiver work, productive local CPU parallelism and absolute real-time/workspace
margins for the freshly read manual configurations. **Agents using
`_tests-RobustModem.md` must follow the [CPU ceiling workflow](robust-manual-capacity.md#agent-workflow-for-cpu-ceiling-estimates):
assess practical complete-receiver feasibility on this CPU using efficient
algorithms, qualified reduced precision and all available hardware threads.**
The [precision guide](gpu-precision-controls.md) distinguishes current fast
arithmetic from tensor-compatible improvements requiring qualification.
The [representative receiver hardware](triad-performance.md#representative-receiver-hardware)
contract separates Ada desktop/laptop and Ryzen CPU/integrated-graphics targets
from the preferred development GPU and from actual measured devices.
The [local Radeon Vulkan path](triad-performance.md#local-radeon-vulkan-processing)
and [arithmetic ceiling model](triad-performance.md#radeon-arithmetic-ceilings)
keep native GPU results separate from processor peaks and CPU-only evidence.
The former manual suite and regression harness shared efficient
sampling methods. Their pass decisions were different. Earlier partial-stage results do not
qualify complete reception or whole-machine capacity.
For repeat manual checks, start with a GPU workload trace and applicable local
phase calibration. Reuse qualified GPU references and measure missing CPU cost
classes or fresh bounded holdouts locally. Headless measurement commands use the
portable oversubscribed receiver worker budget by default and preserve explicit overrides. The
[CPU allocation contract](development.md#receiver-cpu-allocation) prohibits
reducing that default because of power/thermal limits or minor timing effects. Follow
the [GPU-assisted procedure](triad-performance.md#runpod-gpu-assisted-manual-capacity-forecast).

## Other maintained components

| Topic | Start here |
| --- | --- |
| Product and operation | [Project overview](../README.md), [requirements and limits](requirements.md), [protocol](protocol.md), [manuals](#command-and-interface-manuals) |
| Development and delivery | [Development contract](development.md), [build and test guide](building.md), [release procedures](releases.md), [offline installation](offline-installation.md) |
| Helper Carrier | Matrix uses the shared [Helper Carrier interface](../include/datapump/helper_carrier.hpp); historical Robust measurements retain their original scope |
| Simulation channels | [Doppler, delay spread, selective amplitude and FHSS tails](channel-models.md) |
| GPU hardware and precision | [GPU selection contract](triad-performance.md#gpu-selection-for-accelerated-development): prefer a full RTX PRO 6000 Blackwell or a demonstrably more suitable modern accelerator; [representative receiver targets](triad-performance.md#representative-receiver-hardware) and [precision guidance](gpu-precision-controls.md) define qualification; the [strategy playbook](gpu-strategy-playbook.md) says what to try next and how to test it; the [GPU performance guide](triad-gpu-optimization.md) holds current limits, levers and method |
| Fast Modem | [Fast topic index](indexes/fast.md) |
| Legacy Modem | [Operating guide, signal browser and trust](legacy-modem.md), [World Map PNT](legacy-world-map.md), [calling frequencies and time stations](legacy-frequencies.md), [radio time review](legacy-clock.md), [LowFER](legacy-lowfer.md), [squelch tones](legacy-tones.md), [PSK interoperability](legacy-psk.md), [Morse acoustic and multi-station reception](legacy-morse.md), [Olivia and Contestia profiles](legacy-mfsk.md), [signed transport and FEC measurements](legacy-fec.md) and [independent FT recordings](../tests/fixtures/legacy/ft-fixtures.md) |
| GUI and frontends | [Interfaces index](indexes/interfaces.md), [GUI contract](gui-contract.md), [frontend interfaces](frontend-interfaces.md) |
| Security | [Security index](indexes/security.md) and [receive processing hardening](receive-processing-hardening.md) |
| Current validation | [Validation record](validation.md) and [evidence index](indexes/evidence.md) |

## Command and interface manuals

| Manual | Interface |
| --- | --- |
| [pump(1)](man/pump.1) | Keyfile and audio-device utilities, QR encoding, and Fast commands; Robust audio commands are retired |
| [pump-fast(1)](man/pump-fast.1) | Fast command-line operation |
| [datapump-gui(1)](man/datapump-gui.1) | Native graphical application |
| [datapump-tui(1)](man/datapump-tui.1) | Terminal application |
| [datapump-fb(1)](man/datapump-fb.1) | Framebuffer application |
| [datapump-worker(1)](man/datapump-worker.1) | Pipe worker |

See [reading manuals offline](offline-installation.md#manual-pages) for installed
and source-tree usage. `pump(1)` now documents keyfile, audio-device, QR and
Fast utility commands; Robust audio commands are retired.
