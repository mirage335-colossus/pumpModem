# Station control with Gpredict and Hamlib

Reviewed 17 December 2026. This note describes the upstream source and protocol and possible Data Pump integrations. No physical radio, rotor, live satellite or RF transmission was tested. The [local dummy procedure](#local-dummy-checks) was exercised with Hamlib 4.6.2. The Gpredict client and any future Data Pump adapter remain separate tests. See [the IC-7100 station study](ic-7100.md) for hardware evidence and [the satellite tab study](satellite-tab.md) for the proposed application behavior.

## The direction of control

Gpredict computes station-relative predictions using its configured observer, orbital elements, transponder information and time. In the radio-control panel it can act as a **TCP client** of a configured radio endpoint. Ordinarily that endpoint is Hamlib's rigctld, which in turn communicates with the radio through its selected backend. The endpoint does not ordinarily supply orbital elements to Gpredict. The rotor path uses rotctld and a separate configured endpoint. The default daemon ports are 4532 and 4533 respectively. The endpoint need not be a physical radio if an application implements the particular protocol subset that Gpredict uses. Both protocol and feature compatibility need checking against the installed version.

The [Gpredict v2.7 radio-controller source](https://github.com/csete/gpredict/blob/22593781b5fc922aa7064c8665d40ef8b3f98ddb/src/gtk-rig-ctrl.c) is the reference for the source observations here. The [development revision](https://github.com/csete/gpredict/blob/91b38e2cb80012f9a88171173b72446f5ce13826/src/gtk-rig-ctrl.c) was also inspected for the frequency routines and command forms. The [Gpredict manual](https://downloads.sourceforge.net/project/gpredict/Gpredict/2.2.1/gpredict-user-manual-2.2.pdf#page=52) covers the older setup workflow. Installed releases and downstream patches can differ. The [pinned rigctld manual](https://github.com/Hamlib/Hamlib/blob/1d0e2cd279ed8ef762e8fa9aa2b9fefb1f925a55/doc/man1/rigctld.1) and [pinned rotctld manual](https://github.com/Hamlib/Hamlib/blob/1d0e2cd279ed8ef762e8fa9aa2b9fefb1f925a55/doc/man1/rotctld.1) document the Hamlib side at the inspected development revision. Check the installed manuals and capabilities before relying on newer commands.

For Data Pump, distinguish three independent uses of these components.

| Arrangement | Data flow | Main question |
|---|---|---|
| Gpredict controls a physical radio through rigctld | Gpredict → rigctld → radio | Can Data Pump observe or share the station without issuing conflicting tuning commands? |
| Gpredict controls a Data Pump-compatible virtual radio | Gpredict → local adapter → Data Pump | What exact frequency and mode semantics are exposed, and how is the controller reconciled with audio correction? |
| Data Pump predicts natively and controls the radio | Data Pump → Hamlib library or rigctld → radio | Can its orbit, timing and radio-control contracts be qualified on the target platforms? |

A local adapter can expose a small Hamlib-compatible endpoint to Gpredict, but implementing a server is a separate engineering choice. The existing Gpredict client does not become a general satellite-state or waveform streaming API merely because it can send tuning commands. An operator can also use Gpredict independently for visual cross-checks with no control connection to Data Pump.

## What the Gpredict source sends

The tagged source's communication worker selects receive, transmit, transceiver, duplex, toggle or dual-radio cycles based on configuration. The receive cycle calculates a target from the satellite downlink frequency plus the downlink Doppler adjustment minus the configured downconverter local oscillator offset. The corresponding uplink calculation uses the uplink Doppler adjustment and the uplink converter offset. With tracking disabled the code omits the Doppler adjustment. The precise RF/IF conversion depends on the converter and its spectral sense. Check the actual converter arrangement before applying a subtraction to another system.

The source sends frequency commands rounded to integer hertz. Its ordinary frequency setter uses `F <Hz>\n` and the getter uses `f\n`. When the optional VFO protocol mode is active, they use `F currVFO <Hz>\n` and `f currVFO\n`. Toggle operation uses `I <Hz>\n` or `I VFOA <Hz>\n` and reads with `i\n` or `i currVFO\n`. Split setup emits forms such as `S 1 VFOB\n` or `S VFOA 1 VFOB\n`. Those examples describe commands in the source, and the correct VFO mapping must be established for the backend. Main and Sub variants also occur.

The source checks for `RPRT 0` after sets and treats `RPRT` at the start of a get reply as an error. It reads back after a write because radios can quantize frequency steps. Several paths wait [5,000 microseconds](https://github.com/csete/gpredict/blob/22593781b5fc922aa7064c8665d40ef8b3f98ddb/src/gtk-rig-ctrl.c#L68-L69) before a read. That does not establish RF settling time. The controller also compares observed dial frequency with the last value and can feed a manual dial change back into its transponder controls. Turning on transponder lock can then adjust the other leg. This is a potential feedback path if a second program independently writes to the radio.

A virtual receiver should accept the numeric padding actually sent by the [2.7 frequency routines](https://github.com/csete/gpredict/blob/22593781b5fc922aa7064c8665d40ef8b3f98ddb/src/gtk-rig-ctrl.c#L2549-L2588). The format reserves at least ten character positions for hertz, so whitespace between arguments can exceed one space. These routines tune frequencies. Do not assume that picking a transponder automatically sets USB, LSB or the radio filter. Read and verify those separately. In manual toggle mode the [spacebar handler](https://github.com/csete/gpredict/blob/22593781b5fc922aa7064c8665d40ef8b3f98ddb/src/gtk-rig-ctrl.c#L2849-L2861) can initiate a PTT change. A prediction-only setup can leave Engage off entirely. A receive-only adapter should have no path to key the transmitter.

The source includes optional event and recording commands such as `AOS`, `LOS` and `U IQRECORD 1`. A generic Hamlib backend need not implement these as Gpredict expects. A minimal Data Pump endpoint can explicitly reject unsupported operations and disable the optional features. Inspect and test the installed client’s initial negotiation, including `\set_vfo_opt 1` and `\chk_vfo`, before claiming compatibility. The source can request VFO mode and query whether it took effect. It can also open two separately configured endpoints for separate radios. Do not assume that every client version, operating mode or device uses the same command subset.

## Hamlib framing and units

The ordinary frequency and mode commands here are ASCII lines terminated by a newline. Hamlib also has single-byte command codes outside that subset. The default protocol returns one `RPRT x` line for a set, with zero indicating backend success. A successful get returns its values on individual lines, while an error returns `RPRT x`. A TCP read can return a partial line or multiple lines. Buffer to a bounded newline and parse the expected number of values for each operation. Reject unexpected fields or truncated replies and apply a deadline to the complete exchange.

These default-format exchanges were reproduced with the Hamlib dummy model in ordinary non-VFO mode. Client and server labels are annotations. Each `\n` denotes a newline.

```text
client  F 145965000\n
server  RPRT 0\n
client  f\n
server  145965000\n
client  M USB 2400\n
server  RPRT 0\n
client  m\n
server  USB\n2400\n
```

The frequency is in Hz and the passband is in Hz. The mode setter accepts `-1` for unchanged passband and `0` for the backend default according to the inspected manual. Supported mode tokens depend on the radio. The manual describes `S` and `s` for split VFO selection and query, `I` and `i` for split transmit frequency, `X` and `x` for split transmit mode and passband, and `V` and `v` for VFO selection and query. VFO mode, enabled with daemon option `-o`, adds a VFO argument to applicable commands. Negotiate and test exact syntax for the installed version. A radio may not support every operation even when Hamlib defines the command.

The Extended Response Protocol prefixes a command with punctuation, commonly `+`. It adds a command header, named values and a final result line. For example, the documented response to `+M USB 2400` is

```text
set_mode: USB 2400
RPRT 0
```

For `+\get_mode` the documented response form is

```text
get_mode:
Mode: USB
Passband: 2400
RPRT 0
```

The backslash is a literal protocol character for a long command. A language string may require escaping it. With `+` the records end in newlines. Other response separators have version-specific rules. Select one framing scheme deliberately and test it against the actual endpoint. The standard Gpredict source routines above use the default command forms. A server must not assume that all clients send extended responses or an extra final status on successful default-format gets.

An `RPRT 0` is the Hamlib operation result. It supplies no independent measurement of actual RF frequency, phase, filter settling or sample time. A readback can itself be cached or reflect the backend’s view of the selected VFO. The Hamlib manual specifically warns about VFO synchronization on Icom rigs. Verify whether front-panel changes are visible on the particular firmware and backend. Handle unsupported operations as explicit errors.

## Rotor control

The [rotctld manual](https://github.com/Hamlib/Hamlib/blob/1d0e2cd279ed8ef762e8fa9aa2b9fefb1f925a55/doc/man1/rotctld.1) defines `P <azimuth> <elevation>` and `p` in degrees. A successful set returns `RPRT 0`. A successful get returns azimuth and elevation on separate lines. Some rotators lack elevation, in which case the manual instructs supplying `0.0` for the set. Examples and error handling should match the particular device.

A map and pass prediction can work without a rotor. If one is added, keep an explicit owner for rotor motion, hardware limits, cable wrap, homing and parking. Handle azimuth wrap and zenith passes, move time, dead zones, obstruction masks and stale commands. Never equate a command acknowledgement with arrival. A manual or stopped state must take priority over automatic tracking. Test a simulator first and obtain operator approval before moving a physical installation.

## Time, tuning and control ownership

A Doppler correction should carry its reference epoch, station, direction and frequency convention. The predicted satellite input frequency, local transmit RF, spacecraft output and local received RF are distinct quantities. The [signal model](signal-model.md) derives both path terms. Gpredict's radio frequency is a moving setpoint in the configured radio/converter coordinate system. It does not identify the Matrix channel or the sample clock. The [satellite tab study](satellite-tab.md#one-matrix-identity-several-physical-frequencies) explains why a stable Matrix identity should survive tuning changes.

An integration can choose one owner for each controlled device and one authority for the prediction. With Gpredict-owned tuning, Data Pump can observe settings through an agreed read-only path if the endpoint supports it, or use a companion’s explicit timestamped predictions. Reading only a changing dial does not reveal whether it contains Doppler, converter, manual or calibration offsets. An adapter can expose the planned RF and actual dial separately. With Data Pump-owned tuning, Gpredict can remain a display and cross-check. Avoid two programs issuing corrections to the same frequency or two separate processes directly opening the same serial port.

Record requested frequency, acknowledgement time, actual readback, mode, VFO, configuration revision and estimated application time separately. Time requests with a monotonic clock, and map observations to UTC with a recorded uncertainty. The USB audio device and radio may have independent clocks. No protocol response establishes the sample at which an RF change occurred. A single worker can serialize commands, enforce timeouts and cap outstanding work. Coalesce superseded **unsent** setpoints and avoid building a queue of stale tuning commands. Rate limits and settling windows should follow measured hardware behavior.

When the operator moves a dial, choose an explicit policy such as relinquish automatic control, or accept the movement as a bounded change in intended channel after confirmation. Avoid interpreting quantization, band changes or stale readback as a new desired target. On timeout, disconnect, invalid mode or unexpected split state, mark the plan degraded and stop automatic changes until the state is reconciled. Never infer transmit authorization from the availability of a control connection. The receive-only path should remain usable independently where the actual hardware permits.

A digital mixer can remove smooth residual frequency change between coarse radio retunes. The sign depends on radio sideband and transponder inversion. Retuning inside a waveform can mute or discontinuously shift phase. The receiver must account for observed gaps and not assume uninterrupted time. A fixed-dial interval can be viable when all occupied tones and uncertainty remain inside the measured passband. The [IC-7100 study](ic-7100.md#audio-paths-and-their-limits) describes relevant measured and specified limits. A dedicated receiver can improve monitoring but needs isolation and independent calibration.

## IC-7100 boundaries

Icom documents split VFO operation and USB CI-V/audio in the [manufacturer manual](https://www.icomjapan.com/support/manual/2288/). The [IC-7100 study](ic-7100.md) records the specific manual and lab evidence. Treat split as transmit/receive switching and qualify the actual behavior of the installed Hamlib backend. Do not assume simultaneous self-monitoring, two independent receivers, phase-continuous retuning or an externally disciplined reference. The station’s VHF/UHF connector and filtering arrangement matter for a second receiver. A control command readback is insufficient to qualify RF timing or waveform quality.

For native integration, an in-process Hamlib backend can avoid daemon framing while coupling distribution to Hamlib and its backend behavior. A loopback rigctld adapter separates process ownership and can accommodate an already-running service. Direct CI-V control may offer a narrow implementation for one radio but requires maintaining protocol and firmware compatibility. Select after checking platform packaging, licensing, device access, actual mode support and latency. [Hamlib upstream](https://github.com/Hamlib/Hamlib) provides its license and source. The project’s existing native modem stack and audio ownership should remain intact under any of these options.

### Native calls and a concrete capability conflict

The tested Debian 4.6.2 utility's offline `rigctl -l` list associates the IC-7100 with model 3070. In code prefer the symbolic [`RIG_MODEL_IC7100`](https://github.com/Hamlib/Hamlib/blob/1d0e2cd279ed8ef762e8fa9aa2b9fefb1f925a55/include/hamlib/riglist.h#L330). The [native header](https://github.com/Hamlib/Hamlib/blob/1d0e2cd279ed8ef762e8fa9aa2b9fefb1f925a55/include/hamlib/rig.h#L3059-L3125) and [split declarations](https://github.com/Hamlib/Hamlib/blob/1d0e2cd279ed8ef762e8fa9aa2b9fefb1f925a55/include/hamlib/rig.h#L3210-L3253) suggest this possible lifecycle for an in-process owner.

1. Allocate a handle with `rig_init`. Resolve supported [configuration tokens](https://github.com/Hamlib/Hamlib/blob/1d0e2cd279ed8ef762e8fa9aa2b9fefb1f925a55/include/hamlib/rig.h#L3319-L3417) with `rig_token_lookup` and apply selected device and serial settings with `rig_set_conf` before `rig_open`. Confirm the intended control port, CI-V address and rate on the actual station. A USB audio device is a separate endpoint.
2. Read frequency and mode with `rig_get_freq` and `rig_get_mode` for the intended VFO. Inspect `rig_get_split_vfo`, split frequency and mode if relevant and supported. Distinguish unsupported from a known disabled state. A read-only observer can stop here without requesting mode or dial changes.
3. Only an authorized controller should make changes. `rig_set_freq` and `rig_set_mode` take a VFO. The split calls carry separate semantics for receive VFO, split status, transmit VFO and its frequency and mode. Compare requested and observed states. Abort the pending sequence on error, reconcile any partial change, then close an open handle with `rig_close` and release it with `rig_cleanup`. Check return codes at each step. These declarations leave firmware-specific behavior to be measured.

**Do not derive the station's hardware limits from a driver table alone.** The inspected [Hamlib IC-7100 backend](https://github.com/Hamlib/Hamlib/blob/1d0e2cd279ed8ef762e8fa9aa2b9fefb1f925a55/rigs/icom/ic7100.c#L297-L332) lists a 1,240–1,320 MHz receive range, an optional 23 cm transmit entry and power figures of 100 W for 2 m and 75 W for 70 cm. [Icom's US specifications](https://www.icomjapan.com/lineup/products/131/?open=3) list receive coverage ending at 470 MHz and maxima of 50 W on 144 MHz and 35 W on 430/440 MHz. There is no US 23 cm capability in that specification. Keep device eligibility tied to the identified hardware, regional version, converter chain and qualified limits. No value here is a satellite power recommendation. The discrepancy concerns the pinned source table. The local model-list check did not exercise that backend or connect to a device.

## A GNU Radio precedent

The archived [wnagele/gr-gpredict-doppler](https://github.com/wnagele/gr-gpredict-doppler) describes a Python GNU Radio block that receives Gpredict’s absolute center frequency and updates a flowgraph variable. Its README describes setting up a dummy radio endpoint, selecting Track and pressing Engage. It recommends capturing enough bandwidth and mixing in software to avoid repeated hardware retuning and possible PLL transients. The repository was archived in 2019. This demonstrates an integration pattern. Compatibility with newer Gpredict and suitability for native Data Pump remain unverified. Inspect the implementation and test modern protocol negotiation before considering any adapter.

## Local dummy checks

The following commands are an optional local check for a developer who already has Hamlib installed. They use Hamlib’s dummy model and a loopback listener only. Confirm model numbers and options using the installed version’s help. Do not replace the dummy model with a physical radio during this check.

In one terminal start the dummy daemon, selecting no PTT device. This check sends no transmit command.

```sh
rigctld -m 1 -P NONE -T 127.0.0.1 -t 14532
```

In a second terminal use Hamlib’s network backend to check the basic settings.

```sh
rigctl -m 2 -r 127.0.0.1:14532
```

At the interactive rigctl prompt, use the commands below. These are dummy frequency and mode changes only.

```text
F 145965000
f
M USB 2400
m
q
```

**Observed results.** With [Debian amd64 libhamlib-utils](https://packages.debian.org/trixie/libhamlib-utils) and its library, both 4.6.2-1+b1, `rigctl -l` identified model 1 as Dummy and 2 as NET rigctl. The client returned frequency 145965000, mode USB and passband 2400. A second, sequential plain TCP client reproduced the default and extended replies shown above, including the headers and final result lines. On repeat, `\chk_vfo` returned 0. No Gpredict client or hardware participated. This establishes the narrow protocol example for that build.

Close client streams and then terminate the daemon. The first test left a client file object open and the four-second termination wait expired after the successful exchanges. The daemon subsequently exited and an immediate bind on 14532 was unavailable. A repeat on free loopback port 14533, with the client stream explicitly closed and a longer wait allowed, reproduced the results and ended with daemon exit status 0. No timeout cause was independently isolated.

**Further compatibility checks.** Gpredict can optionally be pointed at the same loopback port as a separate client test. Avoid simultaneous control clients for the test. Exercise tracking on and off and verify that the configured observer, transponder and sideband produce the expected target changes.

For a future Data Pump adapter test, use a local fake endpoint with scripted replies to cover split TCP packets, multiple replies, timeout, connection reset, unsupported command, quantized readback, stale readback and manual VFO changes. Test default and extended framing separately. Include a non-inverting and an inverting transponder, differing uplink/downlink shifts, converter offsets, clock steps and loss of prediction validity. Check the stable Matrix identity and the audio correction against independent expected values. A dummy backend cannot establish RF phase continuity, command-to-RF latency or reception success.

## Network boundary

The example deliberately uses unauthenticated loopback. The [Debian rigctld manual](https://manpages.debian.org/trixie/libhamlib-utils/rigctld.1.en.html) lists an optional `-A` password mode as well as a general warning against exposing the service. Do not assume password support, client compatibility, confidentiality or equivalent rotator behavior. Bind local services to loopback and use OS access controls. Remote operation requires a separately designed authenticated channel and a considered threat model. Any process able to reach the daemon may be able to change device state. A Data Pump adapter should validate bounded input, expose only the operations it actually supports, and avoid enabling transmitter control by default. Gpredict’s optional features and a generic rigctld endpoint can carry operations beyond simple frequency reads. Keep operator consent and physical station safeguards separate from protocol success.
