# zLab for Data Pump modem simulations

The developer tool runs the shared native application on managed Linode or
RunPod compute through an SSH relay. Simulation starts on Matrix Modem and
also offers Fast Modem. Legacy uses physical audio. The experimental live
profile retains a separate native audio companion and dated sample transport.
Robust Modem is retired. Its earlier reception and hardware results below
remain historical evidence and do not qualify Matrix or Fast.

At the local deadline, zLab asks before deleting a Linode and requests cleanup
automatically for a RunPod pod. Pending termination checks resume at startup.

All cloud API calls, SSH and credential handling belong to the separate lab
tool. This work does not add networking to Data Pump's modem, GUI, CLI or
socket-free pipe worker. The local lab currently runs from this source tree:
it imports `tools/preview.py` and serves the shared browser host. The worker's
hosted browser assets come from the selected checkout or package, so
copying `_zLab/` alone does not produce an independently distributable package.

## Local controller

On Linux, run the controller from this checkout with Python 3 and its Tk module,
an available graphical display, a web browser and OpenSSH:

On Debian or Ubuntu, install the Tk module for the system Python if needed:

```sh
sudo apt install python3-tk
```

For a custom Python interpreter, install the Tk support matching that
interpreter. Then launch the controller:

```sh
python3 _zLab/app.py
```

### Choose the application to simulate

Leave the portable package directory blank to test the current checkout.
zLab uploads the working source, including uncommitted modem changes under
`src/` and `include/`, and builds the ordinary `datapump-worker` target on
the selected machine. It keeps the browser assets fixed for that session.

To test an exact portable distribution, build with `./build.sh package` on
Linux or extract a current Linux portable release. In **Advanced → Simulation
package**, select the extracted directory containing `manifest.sha256` and
`bin/datapump-worker`. Select a package from a trusted build. zLab checks the
package inventory, transfers the worker and its packaged runtime libraries,
and serves the matching hosted browser assets locally.
The remote machine must support the package's CPU architecture and Linux
runtime. zLab checks for the simulator startup protocol before creating
compute. Rebuild an older package if that check fails. The deployment receipt
identifies what ran. Build a fresh package
to test edits made after packaging, or use the checkout option.

The standalone Wasm page uses the same C++ application and browser renderer.
zLab runs the native worker on the selected host so it can use that host's
threads, RAM and supported GPU backends. When adding a modem, implement its
simulation in the normal application and register its simulation capability
in the shared modem selector. The selector and startup status reach zLab over
the ordinary worker protocol. The experimental live profile uses its dedicated dated audio provider for
the local physical device.

Enter the Linode or RunPod API key in its masked field. zLab stores both
credentials in the gitignored `Cloud_API_Keys/` directory at the checkout
root, as `linode-api-key` and `runpod-api-key`. The directory is private
(`0700`) and each key file is owner-only (`0600`). Existing root-level
keys and the earlier RunPod key locations migrate into this directory when
zLab starts. If you add a missing key file while zLab is open, click
**Refresh compute** to load it into the empty masked field.

Linode state is stored under
`${XDG_STATE_HOME:-$HOME/.local/state}/pumpModem/linode-lab/`; RunPod state is
stored under `${XDG_STATE_HOME:-$HOME/.local/state}/pumpModem/runpod-lab/`.

## Managed compute

Prefer RunPod for experiments when it offers the hardware the test needs.
RunPod bills pod compute by the second, which can substantially reduce the
cost of a short experiment. zLab selects a RunPod offer by default when
one is listed. RunPod offers with reported stock come first. Single-GPU and CPU
offers with unknown stock are labeled accordingly. With no RunPod offer, zLab
selects the first available Linode. Refreshing preserves an explicit selection
while that placement is available. [RunPod pricing](https://docs.runpod.io/pods/pricing)

The Linode selector lists G8 Compute Optimized plans with up to 2 vCPUs or
more than 32 vCPUs. Its first choice is the available 256-vCPU instance with
the lowest published hourly rate, when that size is offered.
The 256-vCPU shape is Akamai's largest G8 Compute Optimized size, with
512 GiB of memory.

For each size, zLab lists Washington, DC (`us-iad`, falling back to
`us-iad-2`) and Los Angeles (`us-lax`) when available. It also includes the
stocked region closest to Austin, Texas, and the stocked region with the lowest
published hourly rate worldwide for that size. Overlaps appear once, so each
size has at most four choices. Price ties favor a region already on the list.
Distance is measured between city centers. New region IDs can qualify on price
immediately and on distance once their location is added to zLab.
[Region catalog](https://api.linode.com/v4/regions) ·
[Distributed region IDs](https://techdocs.akamai.com/cloud-computing/docs/ip-sharing-distributed) ·
[GeoNames city coordinates](https://www.geonames.org/export/)

Availability and prices depend on the selected region and account.
zLab refreshes the exact type and region before the single
billable confirmation and displays the current hourly quote. If the preferred
shape is unavailable, choose another listed Linode plan or a RunPod option.
[Akamai's G8 plan guide](https://techdocs.akamai.com/cloud-computing/docs/dedicated-cpu-compute-instances)
and [Linode region availability API](https://techdocs.akamai.com/linode-api/reference/get-region-availability)
describe the current plan family and regional stock.

Linode launches use an Ubuntu 24.04 image with cloud-init support in a
metadata-capable region. zLab provisions its own SSH host identity and client
key, verifies the host through the saved fingerprint with strict SSH checking,
and deploys the native CPU worker over SSH. No GPU packages or CUDA runtime
are required for this CPU build. A Linode run can support fast native
compilation, simulation, and appropriately abbreviated performance checks or
calibration. Provisioning support does not demonstrate a speedup or qualify a
receiver-capacity result. Record the instance's actual CPU model, allocation,
memory, runtime and executed arithmetic with its results.
[Akamai's user-data guide](https://techdocs.akamai.com/cloud-computing/docs/add-user-data-when-deploying-a-compute-instance)
describes cloud-init support. The
[create-instance API](https://techdocs.akamai.com/linode-api/reference/post-linode-instance)
charges the account when the instance is created.

The Linode token needs Linodes Read/Write access. The Linode's network and
account firewall rules must permit inbound TCP 22 from the computer running
zLab. RunPod requires Catalog Read and Pods Read/Write for its listed
compute and lifecycle controls.

The default deadline is 36 hours. zLab saves each creation request before
contacting the provider and checks unresolved requests when you reopen the
app. Deadline checks run while zLab is open with the provider key entered.

Closing the simulation browser tab keeps the Linode running. zLab also keeps
it if setup or the simulation fails. The instance, its storage, and its
managed SSH identity remain available for another session.

**End simulation** and the local deadline ask whether to delete the Linode
and its instance storage. When you close zLab, the prompt identifies the
affected Linodes. Choose **Yes** to terminate them and quit, **No** to keep
them and quit, or **Cancel** to stay in zLab.

Akamai rounds partial hours up to whole hours. Keeping the instance lets you
use the rest of its current billed hour. Charges continue if you keep it into
the next billed hour.
The hourly quote covers compute. Outbound transfer and separately enabled
backups can add charges. [Akamai billing guide](https://techdocs.akamai.com/cloud-computing/docs/understanding-how-billing-works)

RunPod remains available for GPU work, including RTX PRO 6000 Blackwell and
RTX 5090. Its existing GPU-capable deployment can use a supported GPU when
present and falls back to the native CPU receiver when selected. RunPod
specific setup, image and GPU behavior are described below.

To begin, enter the key for the provider you want, select a listed compute
option, and click **Start simulation**. Review the refreshed plan, region or
GPU, hourly quote, image and deadline in the one billable confirmation. zLab
waits for the instance and SSH setup, deploys the native worker, then opens
the shared simulation in the browser.

To run a fresh simulation on an existing Linode, select its row and click
**Restart simulation**. zLab reconnects to the same running instance and
opens a fresh browser session. You can use this control during an active
session, after the tab closes, or after reopening zLab with a retained Linode.
If the local deadline has expired, restarting sets the next reminder using
the deadline duration in **Advanced**.

### Use the prepared Linode for CPU development

After setup, choose **Advanced → Copy SSH command**. The command uses the
verified host key and per-instance identity. Native CPU deployments build
`datapump-worker`. To build the shared Matrix diagnostic tool in that same
revision, use

```sh
cd -P /workspace/pump-lab/current
cmake --build build/lab --target matrix_simulation --parallel 2
build/lab/matrix_simulation --help
```

The [Matrix guide](../docs/matrix-modem.md) describes planning, simulation
and performance checks. Retrieve results before terminating the instance.
Remote timings characterize the tested allocation. Local receiver capacity
requires measurement on the target computer.

The main controls keep the selected provider and compute visible while setup
runs. Selecting an existing owned resource lets you retry worker setup.
**Advanced** contains SSH and deployment receipts alongside optional settings.

Use **End simulation** during setup or while the simulation is open.
For RunPod, closing the simulation browser tab also starts pod cleanup.
Reloading starts a fresh
simulation with default settings on the same resource. Loading modem settings
inside a simulation keeps that worker in Simulation. **Audio error** opens
at **Default**, and a loaded explicit allowance retains its value.
**Matrix Processing**, visible in Developer mode, shows stage work and
compute-host CPU, RAM, GPU and VRAM history.
Watch the selected row
change to **Terminating** and the status confirm termination. If termination
fails, select the affected resource and retry with **End simulation**.

Matrix plots and diagnostic text follow its configured waveform. Use
**Replay speed**, **Replay** and the waterfall history controls to inspect a
completed simulation. See the [Matrix GUI guide](../docs/gui-contract.md).
Carrier is absolute physical frequency, including Shift.

The resource list shows active and pending work. zLab keeps the ownership
record when the provider cannot confirm deletion. For Linodes, it saves your
termination approval for the named instance so it can resume an interrupted
request after restart. Older pending requests without approval require your
confirmation before zLab sends a deletion request. Once the provider confirms
termination, zLab retires the managed SSH files and removes the row. If a
cleanup or local connection is still pending when you quit, the window offers
to close with the cleanup record saved.

For RunPod, Secure Cloud is the default. zLab prefers CPU pods with reported stock, at
least 32 vCPUs, and at least 128 GB of RAM. It checks the supported power-of-two
sizes separately and prefers RunPod's faster CPU5 flavors when available. Within
that ranking, larger vCPU counts come first and lower hourly prices break ties.
Actual processor speed depends on the host and workload. The hourly compute
list price covers the entire selected allocation.

This default follows the operator's observation that GPU acceleration usually
added little value for the cost in their zLab experiments with a 32-core CPU.
GPU pods remain selectable, including the RTX PRO 6000 Blackwell Server Edition
and RTX 5090. The standard worker includes GPU support. The
[matched severe-HF trials](../docs/triad-performance.md#choosing-compute-for-hf-sensitivity-trials)
document larger GPU gains for specific receiver paths.

With a saved key, startup selects the available compute before handling older
pod records.
The arrow to the right of the dropdown refreshes stock and prices. Refresh
keeps a manual selection while it is available. If that selection disappears,
choose another option. Choices with confirmed stock precede choices with
unknown stock. Multi-GPU options require stock for the exact count.
Matrix can distribute eligible work across physical GPUs. Stage counters
and completed service time establish what actually ran.

**Start simulation** checks the selected hardware, count, region and plan again when creating an instance. If stock
is **none**, the app stops before confirmation. Otherwise, review the fresh
stock, price, image and deadline in the confirmation dialog. Stock can change
before RunPod places the request. A recognized capacity rejection prompts a
catalog refresh. Billing and field-validation rejections report the provider's
reason when recognized. The final rate can include storage. For full SSH,
the image must support the official RunPod `/start.sh` startup script and a
directly reachable SSH port. The default image supplies this startup.
The RunPod GPU and CPU catalogs load independently.
[GPU catalog](https://docs.runpod.io/api-reference-v2/catalog/list-gpu-types)
and [CPU catalog](https://docs.runpod.io/api-reference-v2/catalog/list-cpu-types).

The interface reports a catalog
HTTP 403 with a prompt to check `catalog:read` and account permissions rather
than treating it as an empty catalog. During one read-only check, a key with
pod read/write permissions but Catalog Read disabled received 403; a new key
with the catalog scope successfully read both catalogs and listed zero pods
and queued requests. No pod was created by that check.

A subsequent live RunPod smoke used a user-created key with Catalog Read and
Pods Read/Write. It created and deleted two test pods; individual lookups then
returned HTTP 404 for both and the inventory showed neither. The first harness
waited for SSH details in a list response that did not include them. After the
test harness fetched the individual pod details, it observed a pod as RUNNING.
Its command preflight received HTTP 403 from `POST /v2/pods/{id}/exec` before
GPU inspection or deployment. The cause of that denial remains unknown. The
GUI uses SSH for both deployment and simulation.

The controller records RunPod pod and queue requests under
`${XDG_STATE_HOME:-$HOME/.local/state}/pumpModem/runpod-lab/jobs.json`.
The controller reconciles requests after a lost response or restart. New pods
default to a 36-hour deadline (2,160 minutes). Set a shorter deadline in
**Advanced**. While open with the API key entered, the lab checks for expiration
and requests termination or queue cancellation. RunPod confirms termination
before the lab removes the row. Pending requests are saved locally
so the controller can check them again after a restart.

The simulation action starts the relay and worker from the exact revision
returned by deployment. Checkout revisions live under
`/workspace/pump-lab/revisions/` and portable selections under
`/workspace/pump-lab-portable/`.
Select the `simulation` worker profile and click **Start simulation**.
New pods receive a unique host key generated locally before creation through
the authenticated RunPod request. The lab also creates a client identity for
that pod and installs its public key. It checks the offered host key against
the saved fingerprint and uses strict SSH verification. Leave the optional
SSH fields blank for this automatic setup. The lab removes its managed SSH
credentials after verified termination.

For older pods, the lab reuses an existing verified host pin or obtains the
fingerprint from the authenticated startup log.
[RunPod pod logs API](https://docs.runpod.io/api-reference-v2/pods/stream-pod-logs)

For an older pod whose log is incomplete, wait for SSH startup and retry. If the API denies
log access, select the same pod in the RunPod console, open **Logs → Container**
and find the entry for `/etc/ssh/ssh_host_ed25519_key.pub`. Paste its
`SHA256:…` fingerprint into **SSH trust (optional)** after selecting that pod
in the lab. The controller checks the offered key against this fingerprint.
Changing the selected pod clears the pasted fingerprint. You can also supply
an independently verified `known_hosts` file for the exact endpoint. A key
mismatch stops the connection. Verify the pod, current endpoint and current
key independently before using a replacement file. The shared GUI sends the
remote draft and test modem key material to the pod. Use a designated lab key.

For an already running RunPod pod, [deploy.py](deploy.py) can upload an allowlisted
source bundle and build the worker. Aim to keep uploads under a few minutes.
If build dependencies would add hundreds of megabytes, fetch them on the pod
and reuse a compatible build cache on a low-cost persistent volume across
planned runs. Include storage charges when comparing the total cost.
The pod needs Python, CMake, a C++ toolchain,
OpenSSL development headers and the relevant native build dependencies on the
pod; CUDA additionally needs a compatible toolkit and driver. The direct SSH port must be accessible and the account
public key must be installed on the pod. Confirm the exact host key through an
independent trusted channel before putting it in `known_hosts`; scanning a key
over the connection alone does not authenticate it. With the verified host and
port substituted below, and an SSH identity supplied explicitly or available
through the SSH agent, deploy the standard worker with:

```sh
python3 _zLab/deploy.py --host POD_HOST --port POD_PORT --user root \
  --known-hosts "$HOME/.ssh/known_hosts"
```

The RunPod GUI uses the same GPU-capable deployment for CPU and GPU pods. The deployer checks whether
CUDA can discover the device inside the worker's socket restrictions. With
compatible CUDA prerequisites and a passing probe, automatic mode
builds CUDA and also prepares Vulkan for Matrix energy scoring. If optional
Vulkan preparation or configuration fails, zLab retains CUDA and records why
Vulkan is unavailable in the deployment receipt. If CUDA is unavailable,
automatic mode builds the native Vulkan worker. Vulkan preparation configures a
private NVIDIA EGL driver manifest for headless operation when the host supplies
an NVIDIA Vulkan ICD. Automatic builds can omit that manifest and discover a
device at runtime. Explicit `--mode vulkan` requires the NVIDIA manifest.
On the supported Ubuntu 24.04 amd64 image the deployer installs missing
Vulkan build dependencies from signed Ubuntu packages. If the main archive
cannot supply its indices, deployment tries the signed Ubuntu security archive.
The native CUDA discovery probe reads device capability, name and runtime
inside the worker's socket restrictions. Matrix CUDA is built with
`DATAPUMP_MATRIX_CUDA=ON`, without LibTorch. Vulkan and VkFFT remain available
for Matrix scoring. The `DATAPUMP_TRIAD_VULKAN` build switch retains its old
name for compatibility with existing caches and build profiles.
The standalone CLI defaults to the same `--mode gpu` build. Older `--mode cpu`
commands also request that build. Use `--mode cuda` to require CUDA or
`--mode vulkan` to build the Vulkan worker
directly, including the Blackwell OpenCL module when its build prerequisites
are present. This lets a CUDA-capable host run the Vulkan/OpenCL route for a
matched comparison. A required CUDA build ends at the discovery check if
the expected device cannot initialize.
The CUDA build can use the Blackwell NVFP4 fine projection when its driver
initializes in that environment. Earlier Robust accelerated-search results are recorded in the
[historical validation guide](../docs/validation.md). They do not establish
Matrix's executed arithmetic or capacity.

For Matrix, **GPU** enables automatic assignment. **Matrix Processing** shows
the active mode, work completed by stage and any fallback. Use
**Matrix Modem → Compute → GPU only** to require Vulkan energy scoring and
send supported projection and coherent scoring work to the GPUs. Host
preparation, reference checks and unsupported trials run on the CPU.
See the [hosted Matrix GPU check](../docs/matrix-modem.md#hosted-matrix-gpu-check)
for a broad-search simulation and its measured workload.

Check the receiver's backend, scored rows and stage counters to see where GPU
work ran. Each checkout deployment has its own revision directory, keyed by
the source archive, builder, build mode and profile. Reopening it verifies
the worker and relay without transmitting the bundle. A matching interrupted
build can reuse its verified archive. Changing source builds a new revision on
the same managed host and can reuse compilation results in the compiler cache.
Linode CPU builds skip APT when the required packages are already installed.
Running sessions keep their pinned executable and relay. If the deployment
directory belongs to another installation, use a fresh instance. A timeout or
lost SSH connection may leave remote work active.
The remote deployment lock prevents two attempts from building concurrently.
When a worker build fails, zLab shows the failed stage and the error or exit
status it received. Double-click the status to copy it. The command-line
deployer also prints recent bounded output. Compiler-option checks can
report unsupported flags during normal configuration.
The receipt distinguishes local archive preparation, transferred bytes and
upload wall time, unpacking, dependency preparation, CMake configuration and
compilation. Reopening a verified worker reports zero transferred bytes and
retains the original build measurements. The reported parallel job count
reflects CPU affinity, quota and available memory.
The helper does not stop the pod. On retained storage, remove superseded
revisions once their sessions, command-line probes and validation work have
finished. Keep the shared compiler cache while compatible builds use it, or
terminate the pod and release its storage when the job ends.

When using the command-line deployment helper, enter the same verified
known-hosts file and, if needed, the same identity path in the GUI to open a
simulation with those credentials. The SSH invocations bypass SSH configuration and
proxies; supply a directly reachable endpoint and either an explicit identity
or an SSH agent. Known-hosts and identity paths cannot contain whitespace,
quotes, backslashes, `%` or `$`.

After deployment, select the owned pod in the controller and open its
simulation. This starts the shared GUI through the lab's loopback browser host
and the pod's anonymous-pipe worker. The simulation bridge keeps the latest
complete browser snapshot when polling falls behind, and preserves queued
error and completion frames. Matrix test suites continue running while
the browser resumes polling within its session lease. The existing frame
and queue limits still apply. In a local Matrix **All Test Suites** startup
check, the old bridge exhausted its 16 MiB queue after about a minute
without browser polling. The updated bridge held one roughly 32 KiB
snapshot through a 75-second pause, resumed, and accepted cancellation.

On a RunPod instance with three full RTX 5090 GPUs and NVIDIA driver
595.112.13, the previous worker segfaulted in `vkCreateDevice` during
Matrix **All Test Suites** startup, even while the browser was polling.
The patched worker shares a renderer device on each card and keeps per-case
buffers and workspace leases. The same 52 cases started in Automatic mode
with the full 162-worker budget, ran for 65 seconds under normal polling,
and acknowledged cancellation. All three cards showed GPU activity. In a
separate 75-second polling pause, the worker sent 38.7 MB of progress
updates and the bridge held one roughly 59 KB snapshot. Polling resumed
and cancellation was acknowledged. These checks cover startup, polling
recovery, and cancellation. The native renderer fixture also passed on
each of the three cards, including concurrent output and lease reuse.
[Matrix suite scheduling](../docs/matrix-modem.md#test-suites)

The worker starts its output stall timer after it attempts to send pending
output. A slow application step can therefore finish and publish a snapshot.
An actual pipe blockage still times out. A matched native worker check with
a 3.25-second delay and a draining reader reproduced the old false timeout
and delivered the next snapshot with the repair.

The simulation SSH relay also drains worker output when its own reader
slows down. It keeps a partly sent frame intact and replaces only entirely
unsent, consecutive UI snapshots. Ordered replies are preserved. Its queue
is bounded to 64 frames and 16 MiB. Live audio keeps its ordered transport.
In a local check with the same native worker, a 4 KiB output pipe, ten
viewport updates and a 3.6-second reader pause, the old relay reported
exit 70 after the worker's output watchdog fired. The revised relay delivered
the last viewport, answered a clock probe and exited normally. In a separate
local check the native worker and relay completed both Acoustic spread
cases, idled with the reader connected for 16 minutes, then acknowledged
navigation back to the Console. This exercises the worker and relay alone.
It does not test a suspended browser or loss of the browser heartbeat.

On a fresh RunPod instance with three full RTX 5090 GPUs and driver 595.112.13,
the watchdog repair completed **All Test Suites** in Automatic mode through
zLab's managed HTTP bridge. All 52 cases passed in 1,074.8 seconds with the
full 184-lane receiver budget available. The bridge stayed active through the
terminal result. The container recorded zero memory or process limit events.

**Advanced → Deployment receipt** includes the last Simulation worker
failure, when it occurred, elapsed session time, and the deployed worker
SHA-256 when available. zLab saves one local receipt before automatic pod
cleanup. It records an allowlisted exit or connection reason and excludes
remote stderr and modem data. New workers distinguish stalled, closed and
failed output pipes, an exhausted output queue and memory allocation
failure. Earlier generic receipts cannot identify which condition occurred.
If a managed simulation disconnects, the browser keeps a read-only copy of
the last Matrix Test Suites report it received on that page. Copy it before
reloading or closing the page. Unfinished rows have no final result.

The opt-in relay fixtures exercise one Matrix DATA word and physically
scored quiet through the same DPW1 worker used by the browser. They also
check scope/waterfall delivery, replay without duplicate messages and clearing
received state. The two fixtures select 62.5 Hz and 6.25 Hz rate/spacing on a
strong no-spread acoustic link. Run either or both after building the worker.

```sh
LAB_RUN_SIMULATION=1 LAB_RUN_LOW_RATE_SIMULATION=1 \
  python3 -B _zLab/test_simulation.py -v
```

Set `LAB_SIMULATION_WORKER` to an absolute worker path when the executable
is outside `build/dev-cli-web`. The checks have a 120-second per-case
deadline. Their actual run status belongs in the current validation record.
They do not establish GPU execution, sensitivity or sustained capacity.

The experimental `live` profile deploys a separate lab worker under
`/workspace/pump-lab-live`; it can coexist with a simulation deployment. The
equivalent command-line deployment uses `--profile live` and an appropriate
`--mode`. The lab's live audio settings under **Advanced** ask for a locally
built native companion, a physical device, explicit capture and playback
limits, and independently established clock uncertainty and drift bounds. Those
values must cover the entire episode, including quiet slots and filter tails;
an exhausted bound fails capture. These components and controls do not by
themselves establish a qualified physical or remote live path.

Build the local companion on Linux from the repository root, with CMake 3.21+,
a C++20 toolchain, OpenSSL 3 development files and the project dependencies
described in the [build guide](../docs/building.md). These commands configure a
separate Release build and compile only the companion target:

```sh
./build.sh configure --cli --web-worker --build-dir build/lab-local -- \
  -DCMAKE_PROJECT_DataPump_INCLUDE="$PWD/_zLab/audio/inject.cmake" \
  -DCMAKE_BUILD_TYPE=Release -DDATAPUMP_PORTABLE=OFF \
  -DOPENSSL_USE_STATIC_LIBS=OFF
cmake --build build/lab-local --target datapump-lab-audio --parallel 2
```

Enter the absolute path to `build/lab-local/datapump-lab-audio` in **Local
companion executable**. Use **Refresh devices** in the controller, or run
`build/lab-local/datapump-lab-audio --list-devices`, to enumerate local devices.
Linux live audio requires the ALSA runtime `libasound.so.2` and a working
device or audio server route. Enumeration does not prove the selected device's
timestamp accuracy, duplex behavior or successful physical transmission.

For local, non-billable component checks:

```sh
python3 -m unittest discover -s _zLab -p 'test_runpod.py' -v
python3 -m unittest discover -s _zLab -p 'test_linode.py' -v
LAB_ISOLATED_X11=1 xvfb-run -a python3 -m unittest discover -s _zLab -p 'test_gui_integration.py' -v
python3 -m unittest discover -s _zLab -p 'test_host_identity.py' -v
python3 -m unittest discover -s _zLab -p 'test_worker_relay.py' -v
python3 -m unittest discover -s _zLab -p 'test_browser_bridge.py' -v
python3 -m unittest discover -s _zLab -p 'test_app.py' -v
python3 -m unittest discover -s _zLab -p 'test_bundle.py' -v
python3 -m unittest discover -s _zLab -p 'test_deploy.py' -v
```

The browser bridge checks require permission to bind a loopback listener. The
native-worker smoke check uses `build/dev-cli-web/datapump-worker` if available;
build it as described below for that coverage. The fake provider and SSH tests
do not contact cloud APIs or establish remote execution.

The controller requires Python Tk. Its dark-themed window rendered locally
under Xvfb using temporary distribution Tk libraries; nine nested-X11 GUI tests
covered masked key entry, status clipboard and catalog error/partial-load
handling, and a real Firefox view was checked. The ordinary Python environment
used for development did not have Tk installed. These GUI checks do not qualify
a physical audio device or a managed cloud session. The source bundle is distinct
from the local controller and its browser assets.

## Historical Robust and transport findings

The following observations predate retirement at source revision
`3493d4fc6c30749ec881cd23db03bbe30159f198`. The source and removed fixtures
can be inspected with `git show REVISION:PATH`. These results retain their
original scope. Current relay reception checks use Matrix, while modem
lifecycle checks use the Matrix, Fast and Legacy fixtures named below.

An earlier CPU build from the extracted worker bundle passed its no-socket
self-check and the complete `tests/test_web_worker.py` suite in Release mode.
An unoptimized build of that closure had timed out after 15 seconds while
waiting for the large escaped-message acknowledgement; the Release result
does not erase that failure. A later refreshed bundle, with manifest SHA-256
`559459ed07cdd3a4ba28a7b56beba01135e8f6af0bca272dde3cd9fbd0820275`, built
the CPU Release lab worker and audio companion. The worker self-check passed
and the companion enumerated local software devices. This is not a source-tree
hash, GPU execution result or physical-device qualification. The temporary
build was removed; test-fixture changes after that build are separate. The
current `CCACHE_DISABLE=1 ./build.sh test gui` run passed 32 of 32 tests in
191.18 seconds; it does not qualify a physical device or a RunPod GPU.
The triad group failed one of 45 tests: `triad_receiver_probe` did not find a
`coarse_prepare` phase before its 32.01-second failure. A serial rerun passed;
the cause of the original failure is unconfirmed. The
[validation record](../docs/validation.md#native-finite-duplex-and-runpod-lab--18-november-2026)
retains the original group failure and rerun separately.

For the finite-audio boundary, the native GUI live test's
`--capture-backpressure`, `--buffered-live` and `--finite-duplex` targeted
checks passed locally. The first finite-duplex fixture had intermittently raced
its synthetic source ahead of scheduling and reported changed quiet rearm;
the targeted test passed after the fixture was corrected. The first integrated
synthetic live run failed after 132 seconds because its zero audio-error
assumption conflicted with nonzero timestamp uncertainty. A second attempt
failed with missing frame type 229; the relay was a strong candidate, but
suppressed child stderr left its cause unconfirmed. A separate older worker hit
a 30-second playback-credit timeout before a future scheduled start; a targeted
repair and a greater-than-30-second lead check followed.

A later real-time, prehistory-free synthetic run passed in 424.725 seconds on
CPU: the native session, relay, transport and fake device companion decoded
`e`, with DATA decisions `001` and two scored QUIET rows after the last DATA
row. The fixture did not check that their slot indices were adjacent, and the
raw rows were not retained, so this observation does not establish consecutive
quiet slots or independently verify physical completion. The worker and
fake-companion SHA-256 values for that run were respectively
`eecbba2d939e14edeb50d16b28571c4783d9f09294006519e0abed6a61d5fd80` and
`5d978283405ea816ec8d4e62a518b416d5221e4ba906957fcef73493313ad7b5`. That run
predates the repair of a false GUI "input ended" status.

A subsequent stricter real-time fake-device CPU holdout passed in 380.327
seconds without injected prehistory. It observed the native GUI decode `e`,
consecutive DATA `0`, `0`, `1` decisions followed by consecutive QUIET,
QUIET decisions, and the session's finite physical-completion drain status.
The worker binary SHA-256 was
`ca77684a472a7281843762c9053de812db86192e212170a6ab654c861c9a9495`; the
fake-companion binary SHA-256 was
`5d978283405ea816ec8d4e62a518b416d5221e4ba906957fcef73493313ad7b5`. These
hashes identify those binaries, not an independent source-tree hash. The test
did not intentionally slow the receiver or establish delayed backlog drain;
the backpressure checks above are separate targeted tests. This one
fake-loopback case does not qualify a physical device, the real network path,
RunPod GPU execution or receiver capacity.

A separate fake-device transport composition withheld capture credit until
capture stopped and then verified the preserved samples and dates during
drain, including early EOF and responsive GUI clock traffic. Three normal/EOF
pairs passed, followed by an independent two-test pass. An earlier timeout had
a likely buffered test-harness read race; the revised fixture passed these
repeats. This is transport-level evidence, not a complete-receiver or physical
backlog-capacity result.

One subsequent local physical test used the Realtek ALC257 analog `plughw`
route and the user-connected headphone-to-microphone loopback cable. A
preflight confirmed available ports and a physically correlated 997 Hz tone.
With 5% transmit volume, the crystal oscillator model, 48 kHz hardware and
6 kHz logical audio, one strict finite-duplex run decoded `e` with contiguous
DATA `0`, `0`, `1`, QUIET, QUIET and finite completion. The roughly 380-second
run recorded actual physical playback drain at 257.092 seconds and capture end
at 378.623 seconds in the transport trace. It recorded 2,220 playback PCM
packets, 187,381 capture packets and empty transport queues at the end. The
relative-clock bound was 50 ms and the local UTC uncertainty was a provisional
200 ms, not a certified clock measurement. The trace output's middle was
truncated: the successful harness exit establishes its checked predicate, and
the retained output showed the stated bit decisions; raw capture was not kept.
The tested worker and native companion SHA-256 values were respectively
`5b1945a37020040219b77a6622f42ef24a5156a245a397465d2f27865b723024` and
`4cfa9fa2310dc13c710783135371886e9a4d3e031147c9e24ae5605f00565195`.

An earlier default/Pulse route reported a discontinuity after contradictory
timing observations. Before a clock-message priority change, an attempt with a
5 ms relative bound reported that the pod/local clock difference exceeded its
declared bound; another with a 50 ms bound failed after 209.9 seconds. The
successful run used the same 50 ms relative bound and a 200 ms UTC bound after
the priority change, but the earlier per-probe round trips were not retained,
so its causal effect remains unconfirmed. One later run was interrupted with
exit 143, which is not a success or a failed reception decision. These findings
apply only to the tested local setup and do not establish physical-route
reliability, sensitivity, receiver capacity, RunPod execution or GPU work.

The remainder of this guide preserves the operating requirements, research
findings and unfinished acceptance checks for the requested complete tool.

### Retired HF experiment findings

| Question | Result to carry forward |
| --- | --- |
| What can be reproduced? | At 2 mW, 180 dB loss and −164 dBm/Hz background, the 3.6 Hz unspread, nonhopping waveform at Target −10 dB-Hz decoded the complete `e` alarm twice on a stable path. Each bit lasted 962.4 s on a 990 s cadence. At 36 Hz, 10× interleaved and hopping, stable reception of both bit values took 1,797.6 s at Target −12.99. |
| What remains open? | Every scored severe 2 mW case erased. At 100 mW, 36 Hz/10× hopping and Target −21, a 12,069.6 s bit decoded on the same realization under both severe path laws. Other realizations erased. A site-specific atmospheric noise distribution, reliable severe alarm delivery and sustained real-time CPU backlog service remain unqualified. |
| How is that different from an SNR threshold? | Target selects a whole-tile duration. Power, path loss and noise determine the physical C/N₀, which was −12.99 dB-Hz at 2 mW and +4 dB-Hz at 100 mW. At fixed 256.8 s the measured stable and severe passing powers differed by 18 dB. At 100 mW, lengthening a bit could increase DATA presence while still leaving its value ambiguous. |
| Which comparison with FT8 was actually made? | In one stable matched-energy test, Robust delivered `e` in 4,964.55 s of input. Standard FT8 repeated the same alarm 228 times with no decoded message in 330 slots. The two decoders ran offline. Severe-channel FT8 superiority and live delivery latency remain open. |

The original 58-row list is available at
`3493d4fc:_tests-RobustModem-HF-simulations-2026-11-18.md`. The
[measured operating points](../docs/indexes/robust.md#low-power-hf-alarm-results)
and [recorded replay method](../docs/validation.md#reproducing-the-stable-alarm-and-severe-bit-tests)
preserve model assumptions, failures, durations and controls. Those retired
probes are no longer commands in the current application.

### Retired RunPod performance findings

One pod with one native receiver is sufficient for one admitted job. The GUI
can run locally without renting a pod during development. Additional pods can
shorten a sweep of independent seeds, models or power levels. Each holds its
own receiver and memory. An individual ordered stream uses the resources on
its pod. Reuse an active compatible pod across a bounded batch.

- The controller matches **RTX PRO 6000**, **RTX 5090**, **RTX 4090** and
  CPU types with **at least 32 vCPUs and 128 GB RAM** against RunPod's catalog. Verify
  the exact GPU edition and full-device allocation. The full Blackwell Server Edition was the measured
  development device. Record what the pod actually exposes, including full
  device or partition, VRAM, host memory limit, effective CPU allocation and
  backend. A matching model name in the dropdown is only a request.
- Preflight the complete receiver workspace and the capture spool. In one
  17,205.6 s hopping trial, 27 effective logical CPUs gave 54 software workers
  and a 204.57 GB host workspace quote. The 188 GB host could admit the matched
  13-CPU, 26-worker experiment at 144.37 GB. Even the smaller quote exceeds
  128 GB. Preserve the automatic twice-effective-CPU worker budget for capacity
  measurements. A stated affinity limit for a sensitivity comparison is a
  different experiment.
- Check the executed stage counters. Eligible matrix contractions can use FP16
  HMMA or INT8 IMMA. The long severe 100 mW success used **1,092,999,648 FP32
  segmented inverse FFTs** and zero credited HMMA/IMMA calls through the
  instrumented lag-matrix paths. Other library kernels' internal Tensor Core
  use was unmeasured. Moving eligible segmented search from CPU to GPU
  accelerated two complete slots by 2.38× and
  3.74×. The tested Tensor Core inverse took 1.87–4.01 times the FP32 cuFFT
  time including packing and reordering on the tested batches. That prototype
  demonstrates Tensor Core compatibility for those inverses. Other
  factorizations, fused kernels, layouts and precision choices remain open
  performance questions. Current CPU routing also leaves bulk numerical
  suboperations available for investigation. On CPU-only hosts, time one
  representative capture and slot before distributing trials.
  [Source, dispatch conditions and counters](../docs/triad-gpu-optimization.md#which-arithmetic-ran-in-a-remote-simulation)
  and [measured CPU/GPU choices](../docs/triad-performance.md#choosing-compute-for-hf-sensitivity-trials).

Future Tensor Core speed and utilization remain research questions. Candidate
techniques suggest experiments, with their feasibility and gains to be assessed
for the proposed implementation. Keep measured results, conditional bounds
and untested possibilities explicit when planning further work.
[How to interpret future performance](../docs/triad-gpu-optimization.md#interpreting-future-performance-and-utilization).

That campaign uploaded about 2 MB of source. Current uploads use the
[neutral native source collector](../tools/native_source_bundle.py) and
[lab bundle builder](bundle.py). Exclude keys, payloads, recordings, build
trees and account records. Cache large compatible dependencies when useful
and record ownership and cleanup of any persistent volume.

The GUI provides a masked, editable RunPod API-key field with private local
file storage. The API key authorizes pod management. SSH
authenticates the job connection, and the modem key selects the on-air waveform.
Keep them separate. The pod executing an encrypted test needs the selected
test's inputs and modem key material. Use an explicit lab key or test fixture
and show what will be sent. The API token and client SSH private key stay local.
The unique server host key travels only in the authenticated creation request
and is removed from the container startup environment before ordinary startup.

The current REST API uses bearer authorization at `https://api.runpod.io/v2`.
The catalog and pod calls use the `catalog:read`, `pods:read` and `pods:write`
scopes. Resolve hardware in `/catalog/gpus` or `/catalog/cpus`. Use
`POST /pods` with a template/image and either `gpu: {id, count}` or
`cpu: {id, vcpuCount}`. For the CPU choice, request a supported power-of-two
count of at least 32 with enough RAM per vCPU to yield at least 128 GB. Check
POD availability at the exact count. For a GPU, distinguish
catalog VRAM from host RAM placement. Poll the individual `GET /pods/{id}`
until running and read `ssh.direct` for the host, username and mapped port.
Full SSH requires the image to run an SSH server, accept the public key and
expose TCP 22. The basic SSH proxy cannot carry SCP/SFTP. Retrieve results
before `DELETE /pods/{id}`.
[API migration](https://docs.runpod.io/api-reference-v2/migrate-from-v1),
[pod creation schema](https://docs.runpod.io/api-reference-v2/pods/create-a-pod),
[pod connection details](https://docs.runpod.io/api-reference-v2/pods/get-a-pod)
and [SSH modes](https://docs.runpod.io/pods/configuration/use-ssh).

The controller persists a unique job name and returned pod or queue ID in
private user state. If creation times out, reconcile that name before retrying.
After a crash, cancellation or transport loss, reopen the owned job, recover
output when possible, and confirm termination. The deadline is enforced only
while the local controller runs with an API key. The controller resumes checks
on startup once the API key is available. The v2 creation schema does not
supply an automatic termination deadline. Report any still-billable resource
and separately owned cache volume. Read current spending authorization before
launch. Closeout receipts of earlier campaigns, with instance counts, elapsed
and summed compute time, charges and deletion confirmations, are kept
privately outside the checkout.

## Shared application and audio boundaries

The ordinary worker hosts the same compiled application and GUI state used
by the native adapters. Matrix's [Console declaration](../src/gui/matrix/screen.cpp)
and [controller](../src/gui/matrix/controller.cpp) define its controls.
Fast and Legacy have their own controllers. The [GUI contract](../docs/gui-contract.md)
defines content restrictions and the supported lifecycle.

The Linux simulation worker uses anonymous DPW1 pipes and a no-socket
sandbox. The lab host owns networking, trusted file selection and managed
compute. Preserve these boundaries when testing drivers and accelerators.

```sh
./build.sh --cli --web-worker
build/dev-cli-web/datapump-worker --self-check
python3 tests/test_web_worker.py build/dev-cli-web/datapump-worker
```

Each deployment receipt binds source, builder, binary, settings and resource
limits. Actual backend use is reported by the modem. An assignment count is
a batch count, and a compatible GPU is availability information. Compare
complete receiver time, work and contention before attributing a speedup.
See [DPW1 framing](../docs/web-protocol.md) and the
[worker build guide](../docs/building.md#browser-application-and-pipe-worker).

The experimental live profile plays and captures on the local native
companion and processes the dated samples in the remote application.
Configure explicit sample/byte limits and credible clock uncertainty for the
whole episode. Network arrival time cannot date audio. Report playback
drain, capture end, gaps, receiver completion and shutdown separately. A
local EOF or cancellation does not establish a decoded message. Matrix's
normal scored-quiet rules and Fast's observed completion rules still apply.
The old Robust-specific finite-capture policy and GPU-required launch flag
have been removed. Lab open frames preserve whether a caller actually
declared a clock model and requested system-clock-following playback.
Their optional trailing flags retain the original encoding when both are
present. Timestamp quality still comes from the physical provider. Ordinary
scheduled playback can report unavailable presentation timing. It acknowledges
the date and fills its bounded PCM prebuffer before entering the provider's
blocking wait. Strict follow-clock requests still require dated timing and
register their date before acknowledging it. Capture always requires dates.

At 48 kHz float32 mono, each audio direction requires 192,000 bytes/s before
framing. Keep transport buffers bounded and preserve missing-sample and
clock metadata. The independent audio transport tests retain delayed-credit,
ordered drain, cancellation and early-EOF coverage. Matrix native duplex,
Fast session and Legacy live tests exercise the surviving modem paths.

- [Matrix audio and duplex](../tests/test_matrix_audio.cpp),
  [Matrix GUI duplex](../tests/test_gui_matrix_duplex.cpp).
- [Fast session](../tests/test_fast_session.cpp) and
  [Fast GUI live](../tests/test_gui_fast_live.cpp).
- [Legacy GUI live](../tests/test_gui_legacy_live.cpp) and
  [host audio](../tests/test_host_audio.cpp).
- [Worker protocol](../tests/test_web_worker.py) and
  [transport tests](audio/test_transport.py).

An opt-in Matrix loopback check uses the actual native lab worker and the
synthetic native companion. Build `datapump-lab-worker`,
`datapump-lab-audio-test`, `datapump-lab-local-test` and
`datapump-lab-audio-fixture` in the injected lab profile. The last target
exists only in a full source checkout and is excluded from remote bundles.

```sh
LAB_AUDIO_WORKER="$PWD/build/lab-local/datapump-lab-worker" \
LAB_FAKE_AUDIO="$PWD/build/lab-local/datapump-lab-audio-fixture" \
LAB_RUN_LIVE_E2E=1 LAB_RUN_LIVE_CANCEL=1 LAB_RUN_LIVE_EOF=1 \
  python3 -B _zLab/audio/test_end_to_end.py
```

The bounded cases exercise an ordinary Matrix ten-bit word, scored quiet,
continued duplex reception, cancellation before DATA and an early input end.
They use real-time synthetic audio and a fixed strong acoustic declaration.
During the retirement check, both native 62.5 Hz and 6.25 Hz relay
simulations passed in 14.0 seconds total. The generic remote and companion
C++ checks passed with both declared and absent clock models. The real-time
Matrix loopback, pre-DATA cancellation and early-EOF cases passed in
21.848 seconds total after the synthetic provider was changed to match native
ordinary playback, with unavailable presentation timing and a schedule call
that blocks until the epoch. An earlier 17.4-second pass used an optimistic
nonblocking synthetic schedule. Both used a 200 ms relative-clock envelope and 1 ms local UTC
uncertainty on one computer with full visible CPU affinity. The inherited
5 ms envelope had failed under load. Cancellation can report an unverified
synthetic output flush, and that test checks that no message is completed.
It does not establish successful device reuse after such a failure.

Only Matrix's real worker loopback is checked here. Legacy transmission has
no dated schedule in this embedding, and Fast's native-rate FSK input requires
a transport recipe that this lab provider does not supply. Their ordinary
native modem checks remain separate. The earlier physical Robust result and
transport component checks do not qualify Matrix/Fast reception over a remote
physical audio route. Such a
claim needs a matched local/remote capture, real device timing and explicit
missing-audio, delayed-processing, EOF and cancellation checks. Ordinary
simulation and package checks remain independently useful.
