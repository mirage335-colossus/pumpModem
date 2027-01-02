# AO-73 ordinary GUI replay

**Three Fort Worth inputs recovered `ab3pi` and closed at the recorded
pass end.** Each showed bits `1111101100`, opening 878362836 and the
same first unused opening 878362976, 140 public 2.048 s steps later.
The Info explanation says there was no room for another full 10-bit
interval before the predicted boundary. The displayed duration was
approximately 286.749 s. The scheduled DATA duration was 286.720 s.

| Input in the normal GUI | Final screen | Independent check |
|---|---|---|
| Fort Worth, original USB | [Complete](FW-raw-gui.png) | [Bits](FW-raw-info.png) and [boundary](FW-raw-reason.png) |
| Fort Worth, flat tracking IF | [Complete](FW-flat-gui.png) | [Bits](FW-flat-info.png) and [boundary](FW-flat-reason.png) |
| Fort Worth, measured HF response and −2 kHz added | [Complete](FW--2000-gui.png) | [Bits](FW--2000-info.png) and [boundary](FW--2000-reason.png) |
| Fort Worth, measured HF response and zero added shift | [No message](FW-0-gui.png) | Same tuning journal and packet prefix as the flat test |
| Fort Worth, 0.112 dB measured noise penalty | [No message](FW-n010-gui.png) | [Paired 20 and 48 Hz measurements](../trials/snr/FW-raw-n0.1.log) |
| Fort Worth, 0.269 dB measured noise penalty | [No message](FW-n025-gui.png) | [Paired measurements](../trials/snr/FW-raw-n0.25.log) |
| Loveland, original USB | [No message](LV-raw-gui.png) | [Receiver timing](../fixture/receipts/LV-raw.log) |
| Blumenort, original USB | [No message](MB-raw-gui.png) | [Earlier local horizon](../fixture/receipts/MB-raw.log), approximately 75 s of DATA after the guarded boundary |
| Dallas, original USB | [No message](DAL-raw-gui.png) | [Receiver timing](../fixture/receipts/DAL-raw.log), entire word in view |

## What was tested

The [station executable](../station/owner.txt), copied and verified during
the live pass, was used for every desktop run. Its SHA-256 was
`b23a13504df7f83ef7d1031a05455d735a87cac4072b210acb28a20cfad76589`,
GNU build ID `29619da2c0500891296f497029319809db030f79`.
Its internal base was 8a6ca4855e65 with local changes. No current source
checkout alone is claimed to reproduce the exact executable.

Each trial opened Matrix Modem, Satellite, Replay pass and the normal file
picker in a new private desktop. The only typed input was the capture
path. All five public durations were present, with no supplied signal
text, address, measured frequency fit or custom sample correction. See
the [opening view](FW-raw-open.png) and the [conversion checks](../fixture/README.md).
This is offline reception, with the original radio and sound hardware
absent. The operating system supplied a private device tree with no
audio or serial devices, no external network, an isolated home and a
read-only project tree. The CODEC diagnostics in the per-run logs are
expected in that environment. None of these applications keyed a radio.

The [status table](status.tsv) records UTC launch, open and final inspection
times. Each final time is an upper bound on elapsed replay time under
shared load. Several runs overlapped on a Ryzen 5 PRO 5650U with 14 GiB
reported usable RAM. The mode was CPU with the ordinary GUI defaults.
No capacity or live latency claim follows. The launchers were deliberately
closed by terminating their private wrapper only after the final screen,
Info as applicable and input hashes were saved. The resulting status 143
records that cleanup.

## Reproduction

[Inputs](inputs.sha256) use paths relative to the local experiment
directory. Rebuild saved passes from the [web recordings](../fixture/README.md)
and noise trials from the [paired procedure](../trials/REPRODUCE.md).
For the interactive test, open the reconstructed capture.tsv on the
Satellite page of Matrix Modem. Use Info to inspect the recovered bits
and the boundary explanation. The [launcher](replay.sh) automates the
same file selection with Xvfb and Bubblewrap, and verifies the exact
original executable in local scratch. Copy it into a disposable study
directory within this repository before running. The binary copy is
kept outside Git for this build comparison only. Retire it once the
comparison with a successor build is complete. Preserve its hash.
Run a different build manually and record its own identity.

The [one-calendar trials](../trials/README.md) separately expose detector
scores. The additional +2 and +5 kHz perturbations and the gain-only
control were run there. A downconverted and filtered web recording does
not reproduce a physical VHF radio in every respect. Neither site
diversity nor several tests of the same recording give a success
probability for future passes.

A clean reconstruction from the archived web recordings rebuilt all
nine GUI inputs in a new directory. Each session, tuning table and
float audio file matched the pre-launch SHA-256, including the two
seeded noise variants. All 27 input digests and the original local
executable matched [the manifest](inputs.sha256). The nine GUI
observations are correlated tests of a single live transmission.
