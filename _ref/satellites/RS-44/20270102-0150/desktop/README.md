# Normal GUI replay of the 2 January RS-44 pass

The unmodified ordinary `datapump-gui` recovered `ab3pi` at UTC address
`878347131` in all three requested cases. Each GUI displayed **Pass ended · message
complete** and ended with **Message complete at recorded pass end · replay
only**. The Info view explained **Message complete at pass end. No full 10-bit
interval remained. Completion follows from the predicted boundary.**

| Input | Final GUI | Info | Observed outcome |
|---|---|---|---|
| Original Loveland raw capture | [Screenshot](LV-raw-gui.png) | [Explanation](LV-raw-info.png) | `ab3pi`, UTC `878347131`, message complete |
| Tracked measured-response input with +3000 Hz and added noise | [Screenshot](LV-3000-n260q-gui.png) | [Explanation](LV-3000-n260q-info.png) | `ab3pi`, UTC `878347131`, message complete |
| Tracked measured-response input with −2640 Hz projection, near −3 kHz net | [Screenshot](LV--2640-gui.png) | [Explanation](LV--2640-info.png) | `ab3pi`, UTC `878347131`, message complete |

The expected address from independent ALSA evidence was used only to compare
the observed result. Only `capture.tsv` was entered through the GUI file
selector. The transmit draft remained empty. No expected text, DATA opening,
address, receiver-specific trim or fitted timing correction was entered.

## Receiver and isolation

The executable was the private locked copy
`local-evidence/rs44-20270102/bin/datapump-gui`, with SHA-256
`912dde4317e7bbb2ff5abd64362646d89bcd6b49bdf9e0dbf6fd4258f5f7746e`.
No shared build or application source was changed for these checks.

The [final station process](../station/closeout/identity.txt) had the same digest. The Linux executable embeds `local metadata v3 | build revision b8a00390a29b (working tree modified)`. Its GNU build ID is `8f7a7a4695aa5f072af185b8d3c763524ccabf53` and its ELF compiler comment identifies GCC 14.2.0 (Debian 14.2.0-19). The [preceding RS-44 replay](../../20270101-wideif/desktop/README.md) also identifies this binary. The working tree included changes after the named base revision. A clean build at that revision has not been shown to reproduce the executable.

All three runs used the ordinary Satellite Matrix page and **Replay pass** action,
the native file chooser, public Amateur key, FEC 0 and GPU off. The saved-pass
service restored all five public calendars, with DATA durations of 491.520,
245.760, 122.880, 61.440 and 30.720 seconds. Receiver resource settings retained
their ordinary CPU defaults. The application reconstructed its own search and
admission policy. Recorded UTC supplied the receiver clock. The desktop map
showed the host clock at replay opening.

The three fresh desktops used Xvfb displays `:4266`, `:4267` and `:4268`, with numeric
display validation, no preexisting X lock/socket and process-liveness checks
before input. Bubblewrap supplied a new `/dev`, unshared network, private
HOME, data, configuration and cache directories, hidden session buses and a
read-only host filesystem. The only writable application directory belonged
to that private run. Radio and sound devices were inaccessible. The GUI
showed recorded audio and TX disabled. The real station and its display were
untouched. All private applications and displays were closed after their
final evidence was saved. Each launcher then returned 143 from the explicit
SIGTERM cleanup of its completed private application.

## Input identities and constructions

All three inputs contain 42,479,999 mono float samples at 48 ksample/s, covering
885 seconds. The [raw build record](../replay/results/LV-raw.build) identifies
the original `LV2-RS44-1.adpcm` snapshot and packet-derived time mapping.
It reports zero assumed packet latency, zero fitted clock correction and
zero fitted frequency correction. Its observed packet-origin spread was
0.1744999886 seconds. Absolute web-server/audio latency remains unmeasured.

The [second build record](../replay/results/LV-3000-n260q.build) identifies the
tracked measured-response input with +3000 Hz displacement. Gaussian noise
with measured RMS 0.259968754 was added to an input whose RMS was
0.1511709697. The constructed signal and noise received the same 0.25 gain
for audio headroom, preserving their ratio. The final peak was 0.5794989467,
with zero samples outside the unit range. The receiver received the original
prediction metadata, without an added correction for the displacement.

The [negative-side build record](../replay/results/LV--2640.build) identifies
the existing −2640 Hz RF projection. Together with the return's independently
estimated residual, it exercises about −3 kHz net error. This case adds no
extra Gaussian noise. Its capture index, session manifest and PCM were checked
against that build record before launching the GUI, then checked again after
reception. The [verification receipt](LV--2640-input-verification.txt) retains
the three expected identities. Both projected cases have identical prediction
metadata and public manifests. The GUI receives no displacement correction.

The measured-response input is a front-end reconstruction. Its applicability
depends on the response, tuning and noise assumptions recorded with the replay
investigation. These checks do not measure the IC-7100's actual UHF filter or
physical switching transients.

[Input checksums](inputs.sha256) record the locked executable, each capture
index, public manifest and float stream. The raw float stream hash is
`4ecd288920f30608c06977cf89a4791324c0fb08ee9def2524b904be236239db`.
The positive displaced/noisy stream hash is
`1e47dc346028e6ed1da0f939ff93d5c4d968af43e52b3eccb63b3a0b01cb1fe8`.
The negative-side stream hash is
`8fc308d0d589ab5d1548d20ebf4533461755f120e82ce410d2b412235561aa6a`.
The identities were checked after reception against the build records.

## UTC timings and sampled resources

| Case | Launcher started | Opening screenshot recorded | Final GUI screenshot captured |
|---|---|---|---|
| Raw | 02:08:28.369 | 02:08:41.317 | 02:16:48.790 |
| +3000 Hz and noise | 02:16:39.169 | 02:16:52.110 | 02:22:20.462 |
| −2640 Hz projection | 02:26:27.100 | 02:26:39.779 | 02:30:47.752 |

All timestamps are 2 January 2027 UTC. The raw launch began after the requested
readiness checks found `capture.f32le` in the build record and both metadata
files existed. The final screenshots give observed upper bounds on completion
time. They include startup, file selection, inspection intervals and shared
host load. The first two private applications overlapped briefly. These elapsed
times are offline replay observations, with no live-throughput claim.

The [raw resource samples](LV-raw-resources.tsv),
[positive displaced/noisy samples](LV-3000-n260q-resources.tsv) and
[negative-side samples](LV--2640-resources.tsv) record process
elapsed time, cumulative CPU time, CPU percentage, RSS in KiB, thread count
and available disk bytes. The largest sampled RSS values were 306416 KiB
for raw, 328640 KiB for the positive noisy case and 272752 KiB for the negative
case. The last sampled cumulative CPU times were 22m32s, 20m07s and 16m19s
respectively. These totals charge application setup, receiver work and GUI
polling. Process elapsed times also include waiting before inspection.
The smallest sampled free disk value was
6,357,262,336 bytes, about 5.92 GiB.

The [raw console log](LV-raw.log), [positive noisy log](LV-3000-n260q.log) and
[negative-side log](LV--2640.log)
retain the launcher-captured application diagnostics. Absent-device ALSA
warnings occurred before offline replay. No application exception or failed
receive status was observed in any run. [The status record](status.tsv)
preserves each observed result and its UTC screenshot timing.

## Reproduction and evidence retention

These offline study replays were explicitly authorized in the session. The
archived [launcher](replay.sh) was executed for the negative-side case. The
first two cases used the same visible-control sequence and isolation from a
local launcher copy. Its shell syntax was checked. It reuses the
[existing X11 input helper](../../20270101-wideif/desktop/operate.py).

After the three GUI checks, launcher cleanup was adjusted to wait for its
owned Xvfb child to exit. The earlier asynchronous shutdown had left stale
lock/socket files after the display PIDs were gone. Only those six files from
the three private study displays were removed. The actual cleanup function
was checked with two disposable shell children and reaped both. No additional
GUI session was started for this check.

```sh
RS44_REPLAY_DISPLAY=:4266 bash \
  _ref/satellites/RS-44/20270102-0150/desktop/replay.sh \
  "$PWD/local-evidence/rs44-20270102/trials/LV-raw/capture.tsv"
```

Use a fresh private run for each input. The launcher requires the original
hash-matched executable, retained locally outside Git. It opens the file,
saves the opening view and waits for the application to exit. The final
GUI and Info views were captured separately. A different build can use
**Replay pass** with the same regenerated `capture.tsv`. Record that
build's digest and compare its results with [the original cases](status.tsv).
The [input reconstruction](../replay/README.md#what-the-repository-reproduces)
works without the original executable.
Temporary desktop settings, intermediate screenshots and private runtime files
were removed after the results were retained here. The six final screenshots
remain unmodified. [Evidence checksums](evidence.sha256) identify the retained
screenshots, status and resource records.
