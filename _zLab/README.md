# zLab for Data Pump modem simulations

**Implementation status:** the developer tool integrates managed Linode and
RunPod compute, simulation and finite Live/Duplex controls with the native
worker and local audio companion. The shared GUI runs through an SSH relay to
the same native application worker shipped in Linux portable builds. In
Simulation, the application's modem selector offers Fast and Robust. Legacy
uses physical audio and is unavailable in this mode. A short Robust RunPod
simulation decoded `e` on both a
full RTX PRO
6000 Blackwell Server Edition and a full GeForce RTX 5090. Both used Vulkan for
coarse search and the native CPU receiver for fine processing. Local tests
exercised fake-device audio and one physical analog loopback.
**Finite Live/Duplex with physical audio is still experimental and not
qualified.** The live profile uses the native audio and transport components;
the simulation bridge rejects audio frames. A fake-device transport test has
covered capture stopping before a delayed drain, but delayed drain through the
complete receiver, other physical routes and remote transport remain unqualified.
At the local deadline, zLab asks before deleting a Linode and requests cleanup
automatically for a RunPod pod. The controller resumes pending termination
checks at startup.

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
the ordinary worker protocol. Finite Live/Duplex uses its dedicated dated
audio provider for the local physical device.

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

After **Start simulation** finishes preparing a Linode, open **Advanced** and
choose **Copy SSH command**. Paste that command into a terminal while leaving
zLab and the managed session open. The command uses zLab's verified host key
and per-instance SSH identity to open the prepared workspace. The Linode
native-cpu deployment builds `datapump-worker` and
`build/lab/triad_receiver_probe`; it also includes the bounded native
regression and manual-case drivers. The editable `_tests-RobustModem.md` file
is deliberately excluded. You can run a brief relative regression that
generates its own fixed inputs:

```sh
cd -P /workspace/pump-lab/current
cmake --build build/lab --target triad_receiver_probe \
  --parallel "$(python3 -B tools/build_capacity.py)"
build/lab/triad_receiver_probe describe --backend cpu \
  > /tmp/linode-cpu-description.json
python3 tools/triad_abbreviated.py \
  --probe build/lab/triad_receiver_probe --device cpu \
  --benchmark-deadline-ms 60000 --output /tmp/triad-abbreviated.json
```

The unbaselined abbreviated report records observations for a later matched
comparison. Add `--baseline PATH` when repeating it against an applicable
prior native report. It does not test communication sensitivity or establish
complete-receiver capacity. For a selected manual calibration case, transfer
an authorized case-list file over the verified SSH connection, then run:

```sh
python3 tools/triad_manual_cases.py \
  --case-list /path/to/authorized-cases.md --case-index N \
  --probe build/lab/triad_receiver_probe \
  --output /tmp/linode-case-N.json
```

The full case list is still parsed and validated. Follow the [complete-work calibration workflow](../docs/robust-manual-capacity.md)
for its required inputs, measurements, sensitivity trials and interpretation.
Remote Linode results characterize that cloud allocation. Local calibration
and local complete-receiver capacity claims still require measurements on the
target computer. Retrieve results before terminating the instance. When you
are ready to delete it, choose **End simulation** and approve termination.
zLab removes its managed SSH material after Linode confirms deletion.

The main controls keep the selected provider and compute visible while setup
runs. Selecting an existing owned resource lets you retry worker setup.
**Advanced** contains SSH and deployment receipts alongside optional settings.

Use **End simulation** during setup or while the simulation is open.
For RunPod, closing the simulation browser tab also starts pod cleanup.
Reloading starts a fresh
simulation with default settings on the same resource. Loading modem settings
inside a simulation keeps that worker in Simulation. **Audio error** opens
at **Default**, and a loaded explicit allowance retains its value.
**Robust setup** shows compute-host CPU, RAM, GPU and VRAM history.
Watch the selected row
change to **Terminating** and the status confirm termination. If termination
fails, select the affected resource and retry with **End simulation**.

For DATA bits of at least a minute, the Console waterfall uses the first bit's
duration for its time span and scrolls through later receiver samples once full.
The caption shows the modeled-time range and averaging interval per row. The
three-second waveform replay runs at its original pace while the final overview
stays visible. Click the waterfall to see individual spectra every 45 ms across
the latest 7.2 modeled seconds. The caption shows the end time of the displayed
batch. Unavailable input appears blank.

In the simulation, choose a **Carrier** preset or enter a frequency with
units, such as `1850 Hz`. Presets are calculated for the current **Shift**.
The receiver uses Carrier minus Shift as its audio frequency.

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
The receiver currently uses one GPU per session on a multi-GPU pod.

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
pod; CUDA additionally needs a compatible toolkit, driver and C++11-ABI
CUDA-enabled LibTorch. The direct SSH port must be accessible and the account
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
compatible CUDA and LibTorch prerequisites and a passing probe, automatic mode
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
When NVCC is present, the deployer also supplies OpenCL C headers and the signed
Ubuntu ICD loader if needed. A compatible build embeds the offline Blackwell
NVFP4 program and opens the system loader by absolute path to avoid a conflicting
CUDA toolkit loader. The worker uses a deployment-private NVIDIA ICD and checks
the selected accelerator before any FP4 work.
The standalone CLI defaults to the same `--mode gpu` build. Older `--mode cpu`
commands also request that build. Use `--mode cuda` to require CUDA or
`--mode vulkan` to build the Vulkan worker
directly, including the Blackwell OpenCL module when its build prerequisites
are present. This lets a CUDA-capable host run the Vulkan/OpenCL route for a
matched comparison. A required CUDA build ends at the discovery check if
the expected device cannot initialize.
The CUDA build can use the Blackwell NVFP4 fine projection when its driver
initializes in that environment. The tested stock RTX PRO 6000 worker scores
eligible broad coarse searches with the OpenCL dense FP4 search and keeps
Vulkan for the sessions that search declines. It uses OpenCL for qualified
NVFP4 template projection at every worker allocation. CUDA discovery and Vulkan's
CUDA import extensions fail with the socket filter active on that driver. See the
[matched runtime checks](../docs/validation.md#blackwell-nvfp4-fine-projection--19-november-2026).
For Robust, the worker checks the machine running the receiver for a usable
physical GPU. **GPU** starts off and disabled during discovery, then starts
checked when CUDA or a physical Vulkan device initializes. If discovery fails,
receiver diagnostics give the reason. The relay's `--require-gpu` option selects
Robust and requires its accelerator.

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

The short RunPod fixture covers one
simulation configuration. On a full RTX PRO 6000 Blackwell Server Edition,
automatic deployment installed the missing build dependencies and selected
Vulkan. The remote worker performed 780 GPU coarse-search rows and decoded
`e` through the shared GUI protocol. The run used the selected pod's
console-verified SSH key. A Secure Cloud RTX 5090 with the default image also
completed this fixture with 780 Vulkan search rows, DATA 0, 0, 1 and two
scored QUIET slots. [RTX 5090 validation](../docs/validation.md#rtx-5090-pod-creation-and-simulation--19-november-2026)

Run the bounded 3.6 Hz shared-GUI check through the anonymous-pipe relay.
Set `LAB_SIMULATION_WORKER` to the built native worker if it is outside the
default CLI worker build. On a managed GPU deployment, also set
`LAB_SIMULATION_REQUIRE_GPU=1` to require positive executed GPU search rows.
The fixture checks three DATA slots, two scored QUIET slots and decoded text.

```sh
LAB_RUN_LOW_RATE_SIMULATION=1 python3 -B _zLab/test_simulation.py -v
```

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

One local CPU test exercised the relay and native worker with a strong, simple
link and draft `e`: it observed three DATA decisions, two scored QUIET slots,
and the decoded message. Run this bounded, opt-in fixture with
`LAB_RUN_SIMULATION=1 python3 -m unittest discover -s _zLab -p test_simulation.py -v`.
It is a single functional case with a four-logical-thread affinity cap, not
remote, GPU, sensitivity or capacity qualification. The provider, SSH and
browser tests likewise do not establish actual RunPod hardware identity or
GPU work.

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

## Start from a known experiment

| Question | Result to carry forward |
| --- | --- |
| What can be reproduced? | At 2 mW, 180 dB loss and −164 dBm/Hz background, the 3.6 Hz unspread, nonhopping waveform at Target −10 dB-Hz decoded the complete `e` alarm twice on a stable path. Each bit lasted 962.4 s on a 990 s cadence. At 36 Hz, 10× interleaved and hopping, stable reception of both bit values took 1,797.6 s at Target −12.99. |
| What remains open? | Every scored severe 2 mW case erased. At 100 mW, 36 Hz/10× hopping and Target −21, a 12,069.6 s bit decoded on the same realization under both severe path laws. Other realizations erased. A site-specific atmospheric noise distribution, reliable severe alarm delivery and sustained real-time CPU backlog service remain unqualified. |
| How is that different from an SNR threshold? | Target selects a whole-tile duration. Power, path loss and noise determine the physical C/N₀, which was −12.99 dB-Hz at 2 mW and +4 dB-Hz at 100 mW. At fixed 256.8 s the measured stable and severe passing powers differed by 18 dB. At 100 mW, lengthening a bit could increase DATA presence while still leaving its value ambiguous. |
| Which comparison with FT8 was actually made? | In one stable matched-energy test, Robust delivered `e` in 4,964.55 s of input. Standard FT8 repeated the same alarm 228 times with no decoded message in 330 slots. The two decoders ran offline. Severe-channel FT8 superiority and live delivery latency remain open. |

The [58 editable experiment entries](../_tests-RobustModem-HF-simulations-2026-11-18.md)
include losses, timeouts, controls, bit-pattern and slot durations. Start with
the [measured operating points](../docs/indexes/robust.md#low-power-hf-alarm-results)
and the [native replay command](../docs/validation.md#reproducing-the-stable-alarm-and-severe-bit-tests).
Use `plan` for a cheap geometry check, `admission` for one scored bit or silence,
and `message` for the probe's fixed complete-message fixture. Preserve the
distinction between a physical erasure, a resource refusal and an interrupted job.

## Historical RunPod performance and operating notes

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

Follow the [RunPod deployment recipe](../docs/triad-performance.md#run-a-native-simulation-on-runpod)
for selection, upload, native build, execution, retrieval and teardown. The
campaign uploaded about 2 MB of allowlisted source and built on the pod. The
[bundle builder](../tools/triad_gpu_bundle.py) packages the probe closure.
The separate [lab bundle builder](bundle.py) adds the relay and the worker's
native build closure; it is not the local GUI package. Exclude local keys,
payloads, recordings, build trees and
account records from source uploads. Cache large compatible dependencies on a
network volume when that saves meaningful transfer/build time. Record who owns
that volume and when it can be released.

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

## Shared GUI controls and remaining requirements

Bind controls to the production option IDs and validation. This includes
editable numerical inputs and custom values as well as fixed dropdowns.
The shared [console declaration](../src/gui/screen_console.cpp),
[settings controller](../src/gui/controller.cpp) and [GUI contract](../docs/gui-contract.md#modems-and-current-availability)
are the inventory for current choices and defaults.
The [launch settings parser and formatter](../src/gui/launch_command.hpp)
already handles many preset fields. Keep the draft, local audio choice and
provider job settings separately typed. Send user-entered values as data.

| Controls or view | Implementation detail that matters |
| --- | --- |
| Encryption and key selection, Helper Carrier Callsign, Helper and DATA transmit power, path loss, noise | Preserve key and Helper policies, units and the Helper-off case. Separate simulated noise in dBm/Hz from the live input reference in dBFS/Hz. |
| Clock sync, Region, Offset, audio error, base and shift oscillator, Doppler/delay spread, additional frequency-selective modulation, Margin | Preserve the public calendar, initial keyed ordinal and selected receiver search. Support stable simulation with the severe receiver search unchanged so the comparison is repeatable. |
| Added Symbols, Spreading, FHSS, Symbol_Burst, Rate, Carrier, Shift, Target SNR | Added Symbols Off resolves to one native lane. Interleave selects the spreading factor. The GUI subtracts Shift from Carrier to obtain the DATA IF. For the HF fixture, Carrier is 30.001725 MHz and Shift is 30 MHz, yielding 1,725 Hz. Fake FCC is a baseband dwell schedule. Keep planned duration and slot cadence visible. |
| Message and Binary | Reuse the shared editor for partial-byte raw bits, escaped text and the 16-byte editable binary prefix. Exact raw bits and text follow different native encode paths. Carry the actual draft through the job. [Binary editor](../src/gui/binary_editor.hpp) |
| Signal Browser, Spectrum, Live waveform, Receiver input I/Q, Pattern evidence and Pattern steps | Render bounded observations and ordered score/quiet events from the running receiver. Preserve source, sample coordinates, gaps and admission outcomes. Use existing received-text restrictions in all outputs. [Session snapshots](../include/datapump/live.hpp) and [receive presentation](../docs/security.md#received-content-presentation) |
| Simulation or finite Live/Duplex | Only live device I/O uses the selected audio device, left mono, right mono or stereo, TX volume and exclusive mode. Apply routing and final volume on the local physical device. Show negotiated format, drain and any discontinuity. |

## Reuse the native session and keep networking in the lab

For simulation, the existing Linux `datapump-worker --simulation-only` hosts the
shared C++ application, settings, drafts and UI snapshots. Its permitted modes
use simulated input and output. The live profile
uses a lab-only native worker linked to the same modem and GPU libraries, with
its dated-audio provider. The lab relay starts each with local anonymous pipes
and forwards framed events over SSH. The workers reject terminal, named FIFO
or socket-backed stdio and enforce a no-socket sandbox. Preserve that boundary
when qualifying CUDA. The native probe is the reference for physical
outcomes and backend counters. Its fixed `message` fixture cannot replace
arbitrary GUI drafts, audio capture or diagnostic views.
[Worker build and tests](../docs/building.md#browser-application-and-pipe-worker),
[DPW1 framing](../docs/web-protocol.md) and [shared session API](../include/datapump/live.hpp).

Start on Linux with the commands below from the repository root. The protocol
test launches a local simulation worker, reads its GUI snapshot and exercises
the pipes and shutdown behavior. This gives the lab launcher a working local
peer before any RunPod integration.

```sh
./build.sh --cli --web-worker
build/dev-cli-web/datapump-worker --self-check
python3 tests/test_web_worker.py build/dev-cli-web/datapump-worker
```

For reproducible research jobs record source and binary identities, resolved
settings, seed, channel law, calendar/ordinal, time and memory limits, and
actual backend. The normal GUI simulation generates fresh noise. The probe
supplies explicit seeds. Return bit duration, slot cadence, received or erased
bits, quiet-slot completion, wall time by stage, sample counts and peak
workspace. A dry run can show planning estimates before any paid execution.
[Profile preparation](../include/datapump/robust_profile.hpp) and
[native receiver probe](../tools/triad-receiver-probe.cpp).

### Finite Live/Duplex with physical audio

The pod should generate the transmit waveform and process the captured input.
The local machine plays it through the selected physical output and captures
the physical input. Prebuffer enough playback to meet the device schedule.
Start capture early enough for the public window and filter support. Keep
it running through the two actual quiet slots required for completion. Bound
the pending audio to that one transmitted episode, using the known local TX
plan and explicit sample/byte limits. A remote processing backlog may drain
after capture ends. Report TX drain, capture cutoff and receiver commit as
separate events. Only receiver decisions can complete the message.

Preserve local frame number, sample rate, UTC date and uncertainty, timing
quality and discontinuities alongside each range of PCM. Network arrival time
cannot date a sample. The current DPW1 capture frame contains stream position
and PCM but lacks the provider UTC information required by Robust live RX.
The lab's separate dated-audio boundary carries the required timing fields;
its fake-device integration has been exercised, while physical timing and
remote execution remain unqualified. Reject gaps or represent them as missing
according to native receiver semantics.
Use the existing native real-PCM projection, filter delay and validity
tracking. An EOF, timeout or short capture must leave the result incomplete.
[Native audio API](../include/datapump/audio.hpp), [dated live receiver](../src/live.cpp),
[PCM conversion](../include/datapump/robust_audio_frontend.hpp) and
[bounded device tool](../tools/triad-audio-stream.cpp).

Budget audio separately from the source archive. At 48 kHz one float32 mono
stream uses 192,000 bytes/s, about 953 MB for the 4,964.55 s alarm, per
direction before overhead. The experiment's 6 kHz complex modem rate is a
different quantity. The current DPW1 frame limit is 8 MiB. Keep audio flowing
when plots refresh, spool in bounded chunks and surface overruns. Verify
actual local device behavior separately from simulated or offline replay.
[Audio timeline and flow control](../docs/web-protocol.md#audio-timeline).

## Remaining acceptance checks

1. The local window, fake provider, native-worker simulation and component
   boundaries have the scoped checks recorded above. Complete the comparison
   of resolved settings and enabled choices with the production controller,
   including custom values and partial-byte drafts. Verify independent packaging
   and ordinary Data Pump targets with the lab absent.
2. Beyond the short native `e` simulation already exercised, inspect all six
   views, cancellation during setup and processing, and restart recovery in an
   integrated GUI/provider session. Compare returned samples, settings and
   decisions to a matched native reference. Reserve the long HF replay for a
   question a short fixture cannot answer.
3. The bounded native GPU simulation covers one full Blackwell Server Edition
   and a full RTX 5090. Exercise the CPU choice as a CPU job and run the same
   fixture on an RTX 4090. [Accelerator checks](../docs/gpu-precision-controls.md)
   and [representative receiver hardware](../docs/triad-performance.md#representative-receiver-hardware).
4. For Live/Duplex, the fake-device holdout and bounded transport backlog and
   EOF checks have passed within the scopes above. Still qualify local PCM and
   timestamps on a real device, then capture real playback on a loopback device
   or physical audio path and replay it through the remote native receiver.
   Compare with local decoding of that *same* capture. Qualify missing audio,
   deliberately delayed complete-receiver processing, early EOF and device
   cancellation on the applicable physical and network path. Show both quiet
   slots in order before reporting delivery.
   [Native session tests](../tests/test_gui_robust_live.cpp),
   [worker protocol tests](../tests/test_web_worker.py) and
   [host audio checks](../tests/test_host_audio.cpp).
