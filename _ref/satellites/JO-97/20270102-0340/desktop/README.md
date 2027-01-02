# Ordinary GUI replay of the January 2 JO-97 pass

The same ordinary `datapump-gui` used for the live transmission recovered
`ab3pi` at UTC address **878350546** in three cases. Each successful run
displayed **Pass ended · message complete** and **Message complete at
recorded pass end · replay only**. The tracked input with the measured
filter response gave no received message. All four runs used the six
public receive calendars supplied by the same saved session manifest.

| Input | Final GUI | Info | Observed result |
|---|---|---|---|
| Original Virginia recording | [Window](VA-raw-gui.png) | [Bits and address](VA-raw-info.png), [boundary explanation](VA-raw-info-bottom.png) | `ab3pi`, complete |
| Original Virginia recording with added noise | [Window](VA-raw-n20-gui.png) | [Bits and address](VA-raw-n20-info.png), [boundary explanation](VA-raw-n20-info-bottom.png) | `ab3pi`, complete |
| Tracked IF with measured response, zero added RF shift | [Window](VA-0-gui.png) | No receipt to inspect | No message |
| Tracked IF with flat response, zero added RF shift | [Window](VA-flat-gui.png) | [Bits](VA-flat-info.png), [complete explanation](VA-flat-info-middle.png), [duration](VA-flat-info-bottom.png) | `ab3pi`, complete |

The failed run finished with **Recorded pass ended without scored message
completion · replay only**. Its received list remained empty. The [status
table](status.tsv) records every outcome and screenshot time. The displayed
address was compared with the station record after reception. Only the
path to `capture.tsv` was entered in the file chooser. The transmit draft
stayed empty. No expected text, address, fitted frequency or timing
correction was given to the GUI receiver.

## Executable and receive settings

The locked executable was `local-evidence/jo97-20270102/bin/datapump-gui`,
SHA-256 `876bbe7efe645111843e75d0dc4246f70935af4f5eeba306ebc9b82ffa68af52`.
It embeds `local metadata v3 | build revision 94826f1ca97c (working tree modified)`.
Its GNU build ID is `1834380f446a588ba82ac09e20c81f3da86753db` and its ELF
compiler comment identifies GCC 14.2.0 (Debian 14.2.0-19). The digest is
the identity of the actual executed file. A clean build at the embedded
base revision has not been shown to reproduce that file.

Every run used the normal Satellite Matrix page, **Replay pass**, native
file chooser, Public Amateur, FEC 0 and GPU off. The saved public menu
contained DATA durations **245.760, 122.880, 61.440, 30.720, 5.120 and
2.560 seconds**. The acquisition band was ±3500 Hz with prior −1700 Hz.
The original input manifest set sample and frequency corrections to zero.
Receiver worker controls retained their normal CPU defaults. No source,
shared build output or application receive setting was edited for these
replays.

All inputs contain 27,263,999 mono float samples at 48 ksample/s, covering
almost 568 seconds from Unix second 1798861840.0000207 through 1798862408.
The successful Info views show the DATA start at about 77.955 s into the
capture and a duration of about 245.785 s. The predicted local boundary
was 1798862392.9643245. The application explained that no full 10-bit
interval remained. It then completed reception at the qualified boundary.

The [Virginia source receipt](../receipts/VA-raw.log) describes the original
145.859 MHz USB recording and packet time map. The [noise receipt](../receipts/VA-raw-n20.log)
shows seed 44909, added Gaussian RMS 0.199996 and a common gain of 0.25.
The final noisy peak was 0.432679, with no samples beyond unit magnitude.
The [input measurement](../if-snr/results/VA-raw-n20.txt) independently
measures the SNR penalty. This one noise realization establishes the
observed GUI success, with no general detection threshold.

The [measured-response receipt](../receipts/VA-0.log) and [flat-response
receipt](../coherence/flat-export.log) describe the tracked pair. Both
share identical tuning maps and public session manifests. The modeled
dial moves from 145.873826 to 145.868134 MHz, keeping the predicted IF
center within approximately 0.5 Hz of 12 kHz. The filter response changes
the PCM between those two trials. These reconstructed inputs and GUI
results do not measure the physical IC-7100 VHF IF response or retune
transients. Preserve the measured-response miss alongside the flat
success when evaluating Wide IF readiness.

## Isolation, timing and resources

The private displays were `:4370`, `:4371`, `:4372` and `:4374`, each
1600 × 1000 pixels. Bubblewrap supplied a private `/dev`, an unshared
network, hidden session runtime and buses, private HOME and application
directories, and a read-only host filesystem. The only writable
application directory belonged to its private run. The GUI showed
recorded audio and TX disabled. It had no access to the radio, a sound
device or any live web receiver.

| Case | Launch UTC | File-open view UTC | Final screenshot UTC |
|---|---|---|---|
| VA-raw | 04:00:50.663 | 04:01:03.680 | 04:06:06.543 |
| VA-raw-n20 | 04:10:31.995 | 04:10:44.733 | 04:14:09.546 |
| VA-0 | 04:14:29.538 | 04:14:42.219 | 04:18:44.342 |
| VA-flat | 04:19:40.134 | 04:19:52.857 | 04:22:12.709 |

All times are January 2, 2027 UTC. These observed elapsed times include
startup, file selection, inspection intervals and shared host load.
They are upper bounds on when the completed state was observed. They
do not establish live receiver throughput. The four runs were serial.

The [raw](VA-raw-resources.tsv), [noisy](VA-raw-n20-resources.tsv),
[measured-response](VA-0-resources.tsv) and [flat-response](VA-flat-resources.tsv)
tables record sampled process elapsed time, cumulative CPU time, CPU
percentage, RSS in KiB, threads and available disk bytes. The largest
sampled RSS was 228236 KiB in the measured-response run. Sampling did
not locate memory or computation ceilings. The console logs for
[raw](VA-raw.log), [noise](VA-raw-n20.log), [measured response](VA-0.log)
and [flat response](VA-flat.log) retain the diagnostics.
Absent-CODEC ALSA warnings occurred because the replay devices were
isolated. No application exception appeared in any log.

Before the flat run, the display guard rejected an occupied `:4373`
before creating a private run or starting an application. That attempt
executed no receive assertions and left the existing display untouched.
The verified unused `:4374` then hosted the comparison. All four owned
applications and displays were closed and reaped after evidence capture.
Their launchers returned 143 from the deliberate SIGTERM cleanup.

## Reproduce and retain

The [launcher](replay.sh) opens a completed saved pass with the same
visible-control sequence. It requires the locked original executable,
retained locally outside Git. It records all four input identities,
launch and opening times, diagnostics and the opening screenshot.
Final window and Info views were captured separately. After the final
launch, repository-root discovery was made portable to an archived
location. The GUI actions and isolation stayed the same, and shell
syntax was checked.

```sh
JO97_REPLAY_DISPLAY=:4370 bash local-evidence/jo97-20270102/desktop/replay.sh \
  "$PWD/local-evidence/jo97-20270102/trials/VA-raw/capture.tsv" VA-raw
```

Use a fresh unused display and run directory for every input. The flat
case used `local-evidence/jo97-20270102/coherence/VA-flat/capture.tsv`.
Generated PCM, maps and public manifests are reconstructed by the study's
converter and noise tools. A later GUI build can receive those same inputs
through **Replay pass**, recording its own executable digest and comparing
the displayed outcomes with this record. [Input hashes](inputs.sha256)
were checked before and after each reception. [Evidence hashes](evidence.sha256)
cover the retained unmodified screenshots, logs, resource tables, status,
instructions and launcher. Temporary application settings and intermediate
desktop files can be discarded after this evidence is preserved.
